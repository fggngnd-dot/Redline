#pragma once
// The game's simulation: physics, the player and the props, stepped at a
// fixed 60 times a second. It never touches the renderer, so the same code
// can later run on an online server (with no window at all) and on every
// player's machine.

#include "Cars.h"
#include "Player.h"
#include "Props.h"
#include "World.h"
#include "combat/Combat.h"

#include <redline/physics/CollisionStreamer.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <memory>
#include <vector>

namespace sandbox {

struct SimInput : PlayerInput {
    bool dropProp = false; // drop something in front of the player
    bool blast = false;    // a shock wave a few metres ahead (for testing ragdolls)
    bool enterExit = false; // get into the nearest car, or out of this one
    redline::physics::DriverInput drive; // pedals and steering, while in a car
    combat::CombatInput combat;          // weapons: aim, fire, reload, switch
};

// Something to draw that moved this step: where it was and where it is now.
struct Moving {
    redline::physics::BoneTransform previous, current;
    redline::physics::BoneTransform at(float t) const;
};

class Simulation {
public:
    static constexpr float kStep = 1.0f / 60.0f;

    explicit Simulation(std::shared_ptr<const World> world);
    ~Simulation();

    // Runs as many fixed steps as `frameSeconds` covers.
    void update(const SimInput& input, float frameSeconds);
    // How far between the last two steps the frame is (0..1), for smooth drawing.
    float blend() const { return m_accumulator / kStep; }

    // A new world (e.g. a new seed): everything is dropped and the player
    // starts again at the world's spawn.
    void setWorld(std::shared_ptr<const World> world);
    void spawnPlayer(const glm::vec3& feet, float yaw);
    // Puts the player on the ground under (x, z), loading collision first.
    void dropPlayerAt(float x, float z, float yaw);
    void spawnProp(PropKind kind, const glm::vec3& position, float yaw, const glm::vec3& velocity = glm::vec3(0.0f));
    void spawnPlayground(); // a few props next to the player

    Player& player() { return *m_player; }
    const Player& player() const { return *m_player; }
    const std::array<Moving, redline::physics::BoneCount>& playerBones() const { return m_playerBones; }

    struct Prop {
        PropKind kind;
        JPH::BodyID body;
        Moving motion;
    };
    const std::vector<Prop>& props() const { return m_props; }

    // Cars: every model (meshes and handling), the cars in the world, and the player's.
    const std::vector<CarModelData>& carModels() const { return m_carModels; }
    CarSystem& cars() { return *m_cars; }
    const CarSystem& cars() const { return *m_cars; }
    const Car* playerCar() const { return m_playerCar; }
    // Puts the player at the wheel of a new car here (for testing).
    void spawnPlayerInCar(int model, const glm::vec3& position, float yaw);
    void setNight(bool night) { m_cars->setNightLights(night); }
    // Where the driver's hips are in this car (world).
    glm::vec3 seatPosition(const Car& car) const;

    // Weapons and fighting. noise() is what pedestrian AI can read
    // (weapon drawn, aiming, shots fired and where).
    combat::Combat& combat() { return *m_combat; }
    const combat::Combat& combat() const { return *m_combat; }
    const combat::CombatNoise& noise() const { return m_combat->noise(); }
    double time() const { return m_time; }

    redline::physics::PhysicsWorld& physics() { return *m_physics; }
    redline::physics::CollisionStats collisionStats() const { return m_collision->stats(); }
    const redline::physics::HumanoidRig& rig() const { return m_rig; }

private:
    void step(const SimInput& input);
    void blastAt(const glm::vec3& centre, float radius, float strength);
    void getInOrOut();

    std::shared_ptr<const World> m_world;
    redline::physics::HumanoidRig m_rig;
    std::unique_ptr<redline::physics::PhysicsWorld> m_physics;
    std::unique_ptr<redline::physics::CollisionStreamer> m_collision;
    JPH::BodyID m_safetyFloor;
    std::unique_ptr<Player> m_player;
    std::vector<CarModelData> m_carModels;
    std::unique_ptr<CarSystem> m_cars;
    Car* m_playerCar = nullptr;
    std::unique_ptr<combat::Combat> m_combat;
    double m_time = 0.0; // simulated seconds
    glm::vec3 m_playerCarVelocity{0.0f}; // last step's, to feel sudden stops
    std::array<Moving, redline::physics::BoneCount> m_playerBones{};
    std::vector<Prop> m_props;
    SimInput m_pending;      // button presses waiting for the next step
    float m_accumulator = 0.0f;
    uint32_t m_propCounter = 0;
};

} // namespace sandbox
