#pragma once
// A gunfighter's brain: find cover, get there without running across the
// line of fire, crouch, peek and shoot, duck back, move up or fall back.
//
// It decides, it doesn't move anyone: each step it hands back orders (where
// to go, how fast, crouched or not, whether the gun is up and may fire) and
// the owner (the police in services/, later soldiers and gangs) turns them
// into a person's orders and real shots. Its picture of the enemy is a
// Belief, so it fights where it thinks the threat is.
//
// Phases, after F.E.A.R.'s "seven layer dip" kept small:
//   Seek     no cover yet: look for some (on the scheduler's budget);
//   Move     running to the chosen cover, round any car or building in the way;
//   Hide     in cover, gun down, reloading, waiting to come up;
//   Peek     up over it (low cover) or stepped out past the corner, firing;
//   Exposed  no cover anywhere near: fight from the open at range (the old way).
// Between Hide and Peek it counts peeks; after a few it moves up to closer
// cover (aggression), and once it's hurt it falls back. Cover that the threat
// has got round (flanked) is dropped at once, out of budget if need be.

#include "AiScheduler.h"
#include "CoverPoints.h"
#include "Squad.h"
#include "TacticalQuery.h"
#include "ThreatMemory.h"

#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sandbox::ai {

// How a kind of fighter likes to fight (The Division calls these archetypes).
struct FighterStyle {
    float minRange = 6.0f, maxRange = 45.0f;
    float preferredMin = 12.0f, preferredMax = 26.0f;
    float searchRadius = 28.0f;   // how far they'll run for cover
    float runSpeed = 4.6f;
    float hideMin = 1.1f, hideMax = 2.6f;   // seconds down between peeks
    float peekMin = 1.4f, peekMax = 3.0f;   // seconds up, firing
    float aggression = 0.5f;      // 0 holds its cover .. 1 moves up after every peek or two
    int magazine = 15;            // rounds before a reload behind cover
    float reload = 2.2f;          // seconds
};
FighterStyle policeStyle();
FighterStyle soldierStyle();

enum class FightPhase : uint8_t { Seek, Move, Hide, Peek, Exposed };
const char* toString(FightPhase p);

struct Fighter {
    uint32_t id = 0;
    FightPhase phase = FightPhase::Seek;
    float phaseTime = 0.0f;
    float phaseLength = 0.0f;  // Hide / Peek: how long this one lasts
    bool hasCover = false;
    CoverPoint cover;
    bool lineOfFire = false;   // the cover's peek spot can hit the threat (when picked)
    int peeks = 0;             // since taking this cover
    int rounds = 15;           // left in the magazine
    float reloading = 0.0f;    // seconds of reload left
    float lastQuery = -1e9f;
    float queryAfter = 0.0f;   // game time before asking again (after a failed search)
    bool fallenBack = false;
    int misses = 0;                // cover searches in a row that found nothing: look further each time
    uint8_t squad = 0;             // whose side (each squad has its own coordinator)
    Role role = Role::Assault;     // handed out by the squad's coordinator
    bool flankCover = false;       // the cover it holds was picked to flank
    glm::vec3 feet{0.0f};
    bool seesNow = false;
    float hurt = 0.0f;
    int quietMoves = 0;            // flank moves made without firing (for the checks)
    int shotsWhileFlanking = 0;
    Belief belief;
    // What was asked for last time (kept between thoughts on slow tiers).
    glm::vec2 goal{0.0f};
    int covers = 0;            // covers taken this fight (for the checks)
    float exposedTime = 0.0f;  // seconds spent standing in the open while the threat could see them
};

// What the owner should make the person do this step.
struct FightOrders {
    bool move = false;
    glm::vec2 goal{0.0f};
    float speed = 0.0f;
    float arriveWithin = 0.5f;
    bool crouch = false;
    bool gunUp = false;     // aiming (otherwise low ready)
    bool mayFire = false;   // the owner may fire this step if it has a shot
    glm::vec3 face{0.0f};   // look and aim at this
    bool reloading = false;
    bool blindFire = false; // may fire at `face` though nobody sees the threat (suppressing fire)
    Role role = Role::Assault;
};

// What the brain needs to know about the one it's thinking for.
struct FighterView {
    uint32_t id = 0;
    glm::vec3 feet{0.0f};
    bool seesThreat = false;     // the owner's own eyes (detection) on the threat this step
    glm::vec3 threatFeet{0.0f};  // where the threat really is (only read when seesThreat)
    glm::vec3 threatVelocity{0.0f};
    float hurt = 0.0f;           // 0 fine .. 1 badly hurt
    std::vector<glm::vec2> mates;  // teammates' positions
    uint8_t squad = 0;           // 0 police, 1 army (bounding overwatch); squads coordinate apart
};

class CombatBrain {
public:
    CombatBrain(std::function<float(glm::vec2)> groundAt) : m_cover(std::move(groundAt)) {}

    CoverField& cover() { return m_cover; }
    AiScheduler& scheduler() { return m_scheduler; }
    const AiScheduler& scheduler() const { return m_scheduler; }

    // Start of a simulation step: `viewer` = the player (for tiers), the cars
    // that can be cover this step.
    void beginStep(uint64_t step, const glm::vec3& viewer, std::vector<CoverCar> cars);

    // One fighter's step. `shared`: what their side knows (the radio), passed
    // to them if it's newer than their own. Returns their orders.
    FightOrders think(const World& world, const redline::physics::PhysicsWorld& physics, const FighterView& v, const FighterStyle& style,
                      const Belief& shared, float time, float dt);
    // The owner fired a round for them (counts down the magazine).
    void fired(uint32_t id);
    // A shot came close (cracked past or hit near them): stay down until game time `until`.
    void suppress(uint32_t id, float until);
    // They're out of the fight (cuffed the suspect, down, gone): forget them.
    void release(uint32_t id);
    void clear();

    const Fighter* find(uint32_t id) const;
    const std::unordered_map<uint32_t, Fighter>& fighters() const { return m_fighters; }

    struct Stats {
        int queries = 0, found = 0, flanked = 0, advanced = 0, fellBack = 0, flanks = 0; // flanks: flank covers taken
    };
    const Stats& stats() const { return m_stats; }

    // A squad's coordinator (null until that squad has fought).
    const SquadCoordinator* squad(uint8_t id) const;
    // Role changes since last asked, for radio lines: (squad, event).
    std::vector<std::pair<uint8_t, SquadEvent>> takeSquadEvents();

private:
    void coordinate(uint8_t squad, float time);
    bool pickCover(const World& world, const redline::physics::PhysicsWorld& physics, Fighter& f, const FighterView& v, const FighterStyle& style,
                   CoverQuery::Intent intent, bool urgent, float time);
    glm::vec2 routeTo(const World& world, const Fighter& f, glm::vec2 from, glm::vec2 to);

    CoverField m_cover;
    AiScheduler m_scheduler;
    glm::vec3 m_viewer{0.0f};
    std::unordered_map<uint32_t, Fighter> m_fighters;
    std::unordered_map<uint32_t, float> m_suppressed; // id -> until (game time)
    std::unordered_map<uint8_t, SquadCoordinator> m_squads;
    std::vector<std::pair<uint8_t, SquadEvent>> m_squadEvents;
    Stats m_stats;
};

} // namespace sandbox::ai
