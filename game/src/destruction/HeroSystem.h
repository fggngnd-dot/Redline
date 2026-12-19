#pragma once
// The hero structures in the world and their baked collapses being played
// (HeroModels.h, HeroBake.h): Kaskaw Point's two cooling towers and vent
// stack, and the old smokestacks and water towers of the industrial
// districts.
//
// A hero takes damage from blasts near its base (charges, car bombs, a gas
// station going up next to it). Past what it can take it comes down, falling
// away from the blast: the bake is turned that way and played. While it
// falls its biggest pieces are moving bodies (cars get shoved and crushed)
// and anyone a fast piece reaches is hurt; dust, cracks and thuds come out as
// DestructionEvents (the same dust and real collapse sounds as buildings).
// Once everything is down the pieces become one static heap of rubble: saved
// in one line ("hero id down yaw"), and cleared and rebuilt by construction/.

#include "destruction/DestructionSystem.h"
#include "destruction/HeroBake.h"
#include "destruction/HeroModels.h"

#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <iosfwd>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {
class World;
class PedestrianSystem;
} // namespace sandbox

namespace sandbox::destruction {

struct HeroSite {
    uint64_t id = 0;            // also its key in setLotRemoved() while it's down
    HeroKind kind = HeroKind::Smokestack;
    std::string name;           // "Kaskaw Point cooling tower 1", "smokestack on ..."
    glm::vec3 base{0.0f};       // middle of its foot, on the ground
    bool cityBaked = false;     // drawn and collided as part of the city (the plant), not by HeroView
    enum class State : uint8_t { Standing, Falling, Down, Cleared } state = State::Standing;
    float damage = 0.0f;        // 0..1 of what brings it down
    float yaw = 0.0f;           // which way it falls (radians: the bake's +X turned by this about +Y)
    float t = 0.0f;             // seconds into the collapse
    size_t nextEvent = 0;
    uint32_t version = 1;       // bumps when what's drawn changes (fell, settled, cleared, rebuilt)
    JPH::BodyID intact, ruin;   // static colliders: standing (game-drawn kinds) / the rubble heap
    std::vector<int> movers;    // pieces that are moving bodies while it falls
    std::vector<JPH::BodyID> moverBodies;
    glm::vec3 toWorld(const glm::vec3& model) const;
    glm::quat rotation() const;
};

class HeroSystem {
public:
    HeroSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world);
    ~HeroSystem();

    const std::vector<HeroSite>& sites() const { return m_sites; }
    // The site whose foot is nearest p (any state), or null if there are none.
    const HeroSite* nearestSite(const glm::vec3& p) const;
    const HeroSite* site(uint64_t id) const;
    // The bake for a kind (loaded from assets/ the first time; null if missing).
    const HeroBake* bake(HeroKind k) const;

    // A blast: damages heroes whose base it reaches. Returns how many it brought down.
    int blast(const glm::vec3& centre, float radius, float strength);
    // Dev / missions / tests: bring it down now, falling toward `toward` (or away from nothing: its own way).
    bool bringDown(uint64_t id, const glm::vec3* toward = nullptr);
    // The nearest standing hero within `reach` m of `p` (0 if none).
    uint64_t nearest(const glm::vec3& p, float reach) const;

    // Plays the collapses on. people/playerPos: who falling pieces can hit (like DestructionSystem::step).
    void step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush);
    std::vector<DestructionEvent> takeEvents() { return std::exchange(m_events, {}); }
    // City chunks to build again (a cooling tower left the plant's meshes).
    std::vector<redline::ChunkCoord> takeChunkRebuilds() { return std::exchange(m_rebuilds, {}); }

    // Construction: the heap hauled away (Cleared), then standing again (restore).
    void clearRuin(uint64_t id);
    void restore(uint64_t id);

    // Saves: one line per hero that isn't standing: "hero <id hex> <state> <yaw>".
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear(); // every hero standing again

    // How long each kind takes to settle, for the checks.
    static constexpr int kMaxMovers = 48; // pieces that push cars around while falling

private:
    void start(HeroSite& s, float yaw);
    void settle(HeroSite& s);
    void buildIntact(HeroSite& s);
    void requestRebuild(const HeroSite& s);
    void dropBody(JPH::BodyID& id);

    redline::physics::PhysicsWorld& m_physics;
    std::shared_ptr<const World> m_world;
    std::vector<HeroSite> m_sites;
    mutable std::array<std::unique_ptr<HeroBake>, size_t(HeroKind::Count)> m_bakes;
    mutable std::array<bool, size_t(HeroKind::Count)> m_bakeTried{};
    std::vector<DestructionEvent> m_events;
    std::vector<redline::ChunkCoord> m_rebuilds;
    std::array<std::vector<JPH::Ref<JPH::Shape>>, size_t(HeroKind::Count)> m_hulls;
};

// Where the heroes stand in this world (the plant's three, then the industrial districts').
std::vector<HeroSite> heroSites(const World& world);

} // namespace sandbox::destruction
