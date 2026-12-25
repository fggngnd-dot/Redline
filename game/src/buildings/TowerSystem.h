#pragma once
// Sentinel Tower in play: its lift banks running (buildings/Elevator.h),
// each car a moving physics body you stand in (it carries you up), its doors
// and the landing doors on every floor it serves sliding open and shut, the
// call buttons, the floor buttons inside, and holding E to skip a long ride.
//
//   Outside a lift on a floor it serves:  E calls it.
//   Inside a car (doors open or shut):     N / M pick a floor, E goes.
//   Riding:                                hold E to skip to the floor.
//
// The world's chunks hold the tower's walls and floors (WheeliesTower.h);
// this holds only what moves. Untested on Windows until vvslov plays it.

#include "buildings/Elevator.h"
#include "buildings/WheeliesTower.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace redline::physics { class PhysicsWorld; }

namespace sandbox {
class World;
class Simulation;
class Player;
}

namespace sandbox::buildings {

struct TowerInput {
    bool interact = false;     // E pressed this frame
    bool interactHeld = false; // E held
    int browse = 0;            // -1 / +1 (N / M)
};

// One shaft's moving parts, for drawing.
struct CabPose {
    glm::vec3 floor{0.0f};    // world point: middle of the car's floor
    float doorSide = 1.0f;    // the doors face +Z (1) or -Z (-1)
    float door = 0.0f;        // 0 shut .. 1 open (the car's doors)
    int bank = 0, car = 0;
};

class TowerSystem {
public:
    // `layout`: the building's lifts and rooms (e.g. &wheeliesLayout(world)); null or no lifts = inactive.
    TowerSystem(const World& world, redline::physics::PhysicsWorld& physics, const TowerLayout* layout);
    ~TowerSystem();
    TowerSystem(const TowerSystem&) = delete;
    TowerSystem& operator=(const TowerSystem&) = delete;

    bool present() const { return m_layout != nullptr; }
    const World& world() const { return m_world; }
    const TowerLayout& layout() const { return *m_layout; }

    // One fixed simulation step, before physics: the cars move, their bodies follow.
    void step(float dt);
    // Once a frame after the simulation: prompts, buttons, the skip.
    void update(Player& player, const TowerInput& in, float dt);

    // Drawing.
    int shaftCount() const { return int(m_shafts.size()); }
    CabPose cab(int shaft) const;
    // How open a shaft's landing doors are at one of its stops (0 shut .. 1 open).
    float landingDoor(int shaft, int stop) const;
    const ElevatorBank& bank(int b) const { return m_banks[size_t(b)]; }
    int bankCount() const { return int(m_banks.size()); }

    // HUD.
    bool keysTaken() const { return !m_prompt.empty() || m_riding >= 0; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& status() const { return m_status; } // the car's display while you ride
    float progress() const { return m_progress; }           // the hold-to-skip bar (-1: none)
    int riding() const { return m_riding; }                 // shaft the player is in (-1: none)

    // Rooms with their lights on near a point (nearest first), for the renderer.
    // `colours` (if given) gets each room's own light, in step with `out`.
    // Is p inside one of the layout's rooms (a floor you can walk)?
    bool inRoom(const glm::vec3& p) const;
    void litRooms(const glm::vec3& near, float reach, std::vector<redline::Bounds>& out, std::vector<glm::vec3>* colours = nullptr) const;

    // The layout's visitors: in their places while the player is within ~70 m, gone past ~110 m.
    void updateVisitors(Simulation& sim);

    // Tests and dev: put the player in a shaft's car at a stop, doors open.
    void placeCarAt(int shaft, int stop);
    int shaftOf(int bank, int car) const;

private:
    struct Shaft {
        ShaftSpec spec;
        JPH::BodyID cab, leafL, leafR;
        std::vector<std::pair<JPH::BodyID, JPH::BodyID>> landings; // per stop of its bank
    };
    void moveBodies(float dt);
    glm::vec3 cabFloor(const Shaft& s) const;

    const World& m_world;
    redline::physics::PhysicsWorld& m_physics;
    const TowerLayout* m_layout = nullptr;
    std::vector<uint32_t> m_visitorIds;
    bool m_visitorsHere = false;
    std::vector<ElevatorBank> m_banks;
    std::vector<Shaft> m_shafts;

    int m_riding = -1;
    int m_choice = -1;   // the stop picked on the car's panel
    float m_skipHeld = 0.0f;
    float m_progress = -1.0f;
    std::string m_prompt, m_status;
};

} // namespace sandbox::buildings
