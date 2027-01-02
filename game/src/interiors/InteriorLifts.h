#pragma once
#include <cstdlib>
// The generated buildings' lifts, working (lifts that work): each lift shaft
// in a plan (offices, hotels, high-rise flats, lofts) gets a car that rides
// it, its own sliding doors and a pair of landing doors on every floor, run
// by the same lift machine as Wheelie's Tower (buildings/Elevator.h: hall
// calls, car calls, jerk-limited rides). The car's floor is a kinematic body
// that carries you; the landing doors are solid until the car is level and
// open, so the shaft is never an open drop.
//
//   At a landing:   E calls it.
//   In the car:     N / M pick a floor, E goes.
//
// Only the lifts of the buildings round the player exist; one that goes and
// comes back starts parked at the ground floor again.

#include "buildings/Elevator.h"
#include "interiors/Interiors.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <map>
#include <memory>
#include <string>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox::interiors {

struct LiftInput {
    bool interact = false; // E pressed this frame
    int browse = 0;        // -1 / +1 (N / M)
};

// Something of a lift to draw: the car (its floor, walls, ceiling and panel, built
// round its floor's middle) or one sliding door panel (built round its middle).
struct LiftPart {
    enum class Kind : uint8_t { Car, Door } kind = Kind::Door;
    glm::vec3 size{1.0f};   // car: width, height, depth inside; door: width, height, thickness
    float doorOffset = 0.0f;// car: its doorway's middle, along its width from the car's middle
    float doorWidth = 0.0f; // car: the doorway's width
    float doorHeight = 2.1f;
    glm::mat3 basis{1.0f};  // x across, y up, z out through its doors
    glm::vec3 position{0.0f};
    uint64_t key = 0;       // the same shape every time (mesh cache)
};
redline::MeshData liftPartMesh(const LiftPart& part);

class LiftSet {
public:
    LiftSet() = default;
    ~LiftSet();
    LiftSet(const LiftSet&) = delete;
    LiftSet& operator=(const LiftSet&) = delete;

    void setPhysics(redline::physics::PhysicsWorld* physics);
    // The buildings round the player (InteriorSystem's): lifts of buildings that are
    // still here keep running as they were; the rest go.
    void sync(const std::vector<const PlacedPlan*>& buildings);
    // One fixed step, before physics: the cars move, their bodies follow (the
    // bodies exist only within `solidReach` of the player).
    void step(float dt, const glm::vec3& feet);
    // Once a frame: the buttons.
    void update(const glm::vec3& feet, const LiftInput& in);

    int count() const { return int(m_lifts.size()); }
    // Every lift here is called to its `stop` (`hold`: it's there now, doors held wide; screenshots).
    void callAll(int stop, bool hold);
    const std::string& prompt() const { return m_prompt; }
    bool riding() const { return m_riding >= 0; }
    // What to draw within `reach` of the eye.
    void parts(const glm::vec3& eye, float reach, std::vector<LiftPart>& out) const;
    // The cars near a point, lit like rooms (a warm ceiling panel).
    void litCars(const glm::vec3& near, float reach, std::vector<redline::Bounds>& out) const;
    int bodyCount() const;

    // Tests: lift i's car floor (world y), the stop it's at, its stops' floor heights,
    // and where to stand to call it from stop k (just outside its landing doors).
    float carY(int i) const;
    int carStop(int i) const;
    int stopCount(int i) const;
    glm::vec3 landingSpot(int i, int stop) const;
    glm::vec3 carMiddle(int i) const;
    float landingDoor(int i, int stop) const;

    static constexpr float kSolidReach = 30.0f;
    // Portals P3: banks further than this from the player stand still (paused where they
    // are, nobody near to ride or see them move) and pick up where they left off.
    static constexpr float kLiveReach = 80.0f;

private:
    struct Landing {
        glm::vec3 centre{0.0f}; // middle of the doorway at its floor (world, on the wall line)
        float width = 1.0f, height = 2.1f;
        uint32_t left = 0, right = 0; // door panel bodies (JPH::BodyID values; 0: none)
        bool hasBodies = false;
    };
    struct Lift {
        uint64_t key = 0;
        std::unique_ptr<buildings::ElevatorBank> bank;
        glm::vec3 x{1, 0, 0}, z{0, 0, 1}; // across the car, out through its doors (world, flat)
        glm::vec2 middle{0.0f};           // the car's middle (world x/z)
        float width = 1.6f, depth = 1.6f, height = 2.4f;
        float doorOffset = 0.0f, doorWidth = 0.9f, doorHeight = 2.1f;
        std::vector<Landing> landings;
        uint32_t floorBody = 0;
        bool hasBody = false;
        bool seen = false;
    };
    void dropBodies(Lift& l);
    void moveBodies(Lift& l, float dt, bool solid);
    float landingOpen(const Lift& l, int stop) const;

    redline::physics::PhysicsWorld* m_physics = nullptr;
    std::vector<std::unique_ptr<Lift>> m_lifts;
    std::string m_prompt;
    int m_riding = -1, m_choice = -1;
    bool m_allLive = std::getenv("REDLINE_ALL_LIFTS_LIVE") != nullptr; // (every bank runs, to compare)
};

} // namespace sandbox::interiors
