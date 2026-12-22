#pragma once
// Picking a spot: generate candidates, throw out the bad ones cheaply, score
// the rest, and only then pay for ray casts on the few best.
//
// This is the shape of every tactical position system that shipped:
// Killzone's weighted waypoint scoring (proximity 20, line of fire 40 / 20,
// cover from other threats 20, preferred range 10), The Last of Us' "20
// nearest cover points, four rays each, scored by type, reachability and
// whether the path crosses in front of the player", Crysis' Tactical Point
// System and Unreal's EQS (generate, conditions cheap-first, weights). The
// order of the tests is the whole performance story: dot products cost
// nothing, rays cost a lot, so rays run on a handful of finalists and only
// within the scheduler's ray budget.

#include "AiScheduler.h"
#include "CoverPoints.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox::ai {

struct CoverQuery {
    glm::vec2 agent{0.0f};      // where the one looking for cover is now
    glm::vec3 threat{0.0f};     // where they believe the threat is (feet)
    float threatEye = 1.5f;     // the threat's eye above its feet
    float searchRadius = 28.0f; // how far they'd run for cover
    float minRange = 6.0f, maxRange = 45.0f;            // from the threat
    float preferredMin = 12.0f, preferredMax = 26.0f;   // where they like to fight from
    // Moving up (closer than `current` by a few metres) or falling back (further).
    enum class Intent : uint8_t { Any, Advance, FallBack, Flank } intent = Intent::Any;
    glm::vec2 flankDir{0.0f};   // Flank: unit vector from the threat out to where they should end up
    float currentRange = 0.0f;  // their range to the threat now (for Advance / FallBack)
    std::vector<glm::vec2> taken;   // spots teammates hold or are heading for
    std::vector<glm::vec2> mates;   // where teammates are
    bool needLineOfFire = true;     // score spots they can shoot from
    bool urgent = false;            // cover just got flanked: may go past the budget once
    int finalists = 4;              // candidates that get rays
};

struct CoverChoice {
    bool found = false;
    CoverPoint point;
    float score = 0.0f;
    bool lineOfFire = false;  // they can hit the threat from the peek spot
    int candidates = 0, passed = 0, rayTested = 0;
    bool deferred = false;    // out of budget: ask again next step
};

// Where to look from and shoot from, at a cover point.
glm::vec3 hideEye(const CoverPoint& p);
glm::vec3 peekEye(const CoverPoint& p);
glm::vec2 peekSpot(const CoverPoint& p);

// Is a point at `target` hidden from an eye at `from` by something solid
// close to the target? (A wall 40 m off doesn't count as cover.)
// Metres short of target where the first thing in the way stops a ray from eye (-1 = clear view).
float shieldGap(const redline::physics::PhysicsWorld& physics, const glm::vec3& from, const glm::vec3& target);
bool shielded(const redline::physics::PhysicsWorld& physics, const glm::vec3& from, const glm::vec3& target, float within = 3.0f);
// Can an eye at `from` see `to`? (Nothing solid more than a metre short of it.)
bool clearShot(const redline::physics::PhysicsWorld& physics, const glm::vec3& from, const glm::vec3& to);

CoverChoice findCover(const World& world, const redline::physics::PhysicsWorld& physics, CoverField& field, AiScheduler& scheduler,
                      const CoverQuery& q);

// A way round a box (a car, a building) that's in the straight line from `a`
// to `b`: the corner of the box (grown by `margin`) that makes the shortest
// two-leg path. Returns false if the straight line is clear.
bool detour(glm::vec2 a, glm::vec2 b, glm::vec2 centre, glm::vec2 axisX, glm::vec2 half, float margin, glm::vec2& via);

} // namespace sandbox::ai
