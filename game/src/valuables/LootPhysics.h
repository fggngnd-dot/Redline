#pragma once
// The physics of loose valuables: gems a few millimetres across, coins 3 mm
// thick, banknotes a tenth of a millimetre, chains that drape, bars that
// thud.
//
// Things that small are below the slack the game's own physics world allows
// between touching bodies (centimetres), so, like the dice, they get a world
// of their own: everything in it is kScale times life size, with gravity and
// speeds scaled to match, so it behaves exactly like the real thing at real
// size. Unlike the dice it isn't a made-up pit: it copies the real world's
// solid shapes (floors, shelves, counters, the ground, lift cars and doors
// that move) from the game's physics world around wherever loot is lying,
// sharing the shapes themselves, scaled. So a ring rolls under the real
// counter and a gold bar slides off the real shelf.
//
// Positions in and out are in world metres. Real masses (kg).

#include "valuables/Valuables.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox::valuables {

constexpr float kLootScale = 10.0f;

struct Pose {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};

// Something loose hit something hard enough to hear (for the sound).
struct Clink {
    glm::vec3 position{0.0f};
    float speed = 0.0f; // m/s into the surface
    Family family = Family::Gem;
    Shape shape = Shape::Box;
    float mass = 0.0f;
    bool onLoot = false; // hit another loose valuable (coin on coin)
};

class LootPhysics {
public:
    LootPhysics();
    ~LootPhysics();
    LootPhysics(const LootPhysics&) = delete;
    LootPhysics& operator=(const LootPhysics&) = delete;

    // The real world to copy solid shapes from (nullptr = only `addFloor`s).
    void setWorld(redline::physics::PhysicsWorld* world) { m_world = world; }
    // A flat floor of its own (for the checks, or where the real world has none).
    void addFloor(const glm::vec3& centre, const glm::vec3& half);

    // Adds a body for a thing of kind `kind`. Chains get links: `pose` is the
    // first link's, the rest trail along its z. Returns a handle (>= 0).
    // `hull`: points of its outline (centred, real metres) for Shape::Hull.
    int add(const Kind& kind, const Pose& pose, const std::vector<glm::vec3>& hull = {},
            const glm::vec3& velocity = glm::vec3(0.0f), const glm::vec3& spin = glm::vec3(0.0f), bool asleep = false);
    void remove(int handle);
    bool alive(int handle) const;

    // The thing's pose (chains: the first link's), and every link's for chains.
    Pose pose(int handle) const;
    void links(int handle, std::vector<Pose>& out) const;
    bool sleeping(int handle) const;
    glm::vec3 velocity(int handle) const;
    void push(int handle, const glm::vec3& impulse); // kg m/s, world

    // The walking player (or anyone): a capsule from `feet` up that shoves loot.
    void setPusher(const glm::vec3& feet, float radius, float height);

    // Moves on by `dt` (the game's frame). Copies the real world's shapes near
    // every awake body first.
    void step(float dt);
    std::vector<Clink> takeClinks();

    int bodyCount() const;   // loot bodies (links count one each)
    int mirroredCount() const; // the real world's shapes copied in
    int awakeCount() const;

private:
    struct World;
    struct Body;
    void refreshMirrors();
    glm::vec3 toLocal(const glm::vec3& w) const { return (w - m_origin) * kLootScale; }
    glm::vec3 toWorld(const glm::vec3& l) const { return l / kLootScale + m_origin; }
    void recentre(const glm::vec3& near);

    std::unique_ptr<World> m_world_;
    redline::physics::PhysicsWorld* m_world = nullptr;
    glm::vec3 m_origin{0.0f};
    bool m_haveOrigin = false;
    float m_mirrorClock = 1e9f;
    bool m_mirrorsDirty = true; // something new is loose: copy the world round it before it falls
};

} // namespace sandbox::valuables
