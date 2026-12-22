#pragma once
// A squad's coordinator: one level above each fighter's own brain, handing out
// roles so a group fights like a team instead of N people who happen to be in
// the same place.
//
// Where it comes from (research doc, part 3):
//  - The Last of Us' combat coordinator: roles with caps (one or two flankers,
//    the rest hold), the "combat vector" (the mean direction from the threat to
//    the squad) and its flank rule: a flanker counts as round the side only once
//    its bearing from the threat is more than ~60 degrees off that vector, and it
//    holds its fire until it gets there so the player doesn't see it coming.
//  - F.E.A.R.'s squad behaviours: suppress + advance, the suppressors keeping
//    the threat's head down at its last known spot while someone moves.
//  - Military bounding overwatch (army squads): half the squad moves while the
//    other half covers, then they swap.
// It only decides; CombatBrain reads the roles when it picks cover and peeks.

#include <cstdint>
#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::ai {

enum class Role : uint8_t {
    Assault,   // the default: fight from cover, move up now and then
    Suppress,  // stay up longer, fire at where the threat was even when it's ducked
    Flank,     // go round the side (cover far off the combat vector), don't fire till there
    Overwatch, // army: hold and cover while the other half moves
    Bound,     // army: this half moves up now
};
const char* toString(Role r);

// One squad member as the coordinator sees it.
struct SquadMember {
    uint32_t id = 0;
    glm::vec2 at{0.0f};
    bool inCover = false;      // in its cover (hiding or peeking), not on the way
    bool moving = false;       // running to cover
    bool hasLineOfFire = false;
    float hurt = 0.0f;
    Role role = Role::Assault; // in: last role; out: new role
};

struct SquadSettings {
    float rethink = 0.5f;          // seconds between role passes
    float flankAngle = 60.0f;      // degrees off the combat vector that counts as round the side
    float flankCooldown = 12.0f;   // seconds after a flank (made or failed) before the next
    float flankTimeout = 25.0f;    // a flank that hasn't got there by now is called off
    float engagedBeforeFlank = 6.0f; // seconds of fighting before anyone goes round
    int flankersPer = 3;           // one flanker per this many fighters (cap 2)
    int maxSuppressors = 2;
};

// What came of a role pass, for radio lines and checks.
struct SquadEvent {
    enum class Kind : uint8_t { FlankStarted, FlankMade, FlankCalledOff, Suppressing, Bounding } kind;
    uint32_t id = 0;
    int side = 0; // flank: -1 = their left, +1 = their right (as seen from the threat)
};

class SquadCoordinator {
public:
    explicit SquadCoordinator(bool bounding = false, SquadSettings s = {}) : m_bounding(bounding), m_settings(s) {}

    // A role pass (does nothing until `rethink` has passed): `threat` = where the
    // squad believes the threat is, `seen` = someone has eyes on it right now.
    // Roles are written back into `members`. Returns true if it ran.
    bool update(std::vector<SquadMember>& members, glm::vec2 threat, bool seen, float time);

    // Unit vector from the threat out to the squad (zero until the first pass).
    glm::vec2 combatVector() const { return m_vector; }
    // Where a flanker should go: unit vector from the threat (zero if no flanker).
    glm::vec2 flankDirection() const { return m_flankDir; }
    uint32_t flanker() const { return m_flanker; }
    // Army: which half moves (members are split by id parity).
    int boundingHalf() const { return m_half; }

    std::vector<SquadEvent> takeEvents() { return std::move(m_events); }

    struct Stats {
        int flanksStarted = 0, flanksMade = 0, flanksCalledOff = 0, bounds = 0;
        float bestFlankAngle = 0.0f; // degrees, of any flanker in its cover
    };
    const Stats& stats() const { return m_stats; }

private:
    bool m_bounding;
    SquadSettings m_settings;
    float m_last = -1e9f;
    float m_engagedSince = -1.0f;
    float m_flankStarted = 0.0f, m_flankCooldownUntil = 0.0f;
    uint32_t m_flanker = 0;
    int m_flankSide = 0;
    glm::vec2 m_vector{0.0f}, m_flankDir{0.0f};
    int m_half = 0;
    float m_halfSince = 0.0f;
    std::vector<SquadEvent> m_events;
    Stats m_stats;
};

// Degrees between two directions on the ground.
float angleBetween(glm::vec2 a, glm::vec2 b);

} // namespace sandbox::ai
