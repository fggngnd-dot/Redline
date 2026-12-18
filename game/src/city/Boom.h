#pragma once
// A line truck's aerial device (an articulating boom, like the ones utility
// crews work power lines from): a turret on a pedestal at the back of the
// truck, a lower boom, an upper boom and the bucket hanging level at its tip.
// Shared by the simulation (where the lineman stands) and the view (where
// the booms are drawn).
//
// Truck-local frame: +Z forward, +Y up, origin on the ground under the
// truck's middle (as CarModels).

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::city {

struct BoomPose {
    float yaw = 0.0f;   // turret, about +Y (0: booms pointing forward, folded over the cab)
    float lower = 0.0f; // lower boom's rise above level (radians)
    float elbow = 0.0f; // opening at the knuckle (0: folded back flat on the lower boom; a little below 0 lifts its tip)
};

struct BoomShape {
    float turretZ = -3.05f;   // the turret's centre (from the truck's middle)
    float turretY = 2.75f;    // the lower boom's pivot height
    float lowerLength = 5.8f, upperLength = 6.3f;
    float bucketDrop = 1.05f; // the bucket's floor below the upper boom's tip
    float bucketSide = 0.85f; // ... and out to the boom's right (it hangs beside the boom)
};

inline glm::vec3 boomTurret(const BoomShape& s) { return {0.0f, s.turretY, s.turretZ}; }

// Stowed: the lower boom flat forward over the cab, the upper folded back on it.
inline BoomPose boomStowed() { return {0.0f, 0.10f, -0.14f}; }

// Where the knuckle and the boom tip are (truck-local).
inline void boomJoints(const BoomShape& s, const BoomPose& p, glm::vec3& knuckle, glm::vec3& tip)
{
    const glm::vec3 t = boomTurret(s);
    const float sy = std::sin(p.yaw), cy = std::cos(p.yaw);
    auto inPlane = [&](float angle, float len) {
        // `angle` above level, in the vertical plane the turret faces.
        const float h = std::cos(angle) * len, v = std::sin(angle) * len;
        return glm::vec3(sy * h, v, cy * h);
    };
    knuckle = t + inPlane(p.lower, s.lowerLength);
    tip = knuckle + inPlane(p.lower + 3.14159265f + p.elbow, s.upperLength);
}

// The boom's right, level (the bucket hangs out this side).
inline glm::vec3 boomSide(const BoomPose& p) { return {std::cos(p.yaw), 0.0f, -std::sin(p.yaw)}; }

inline glm::vec3 boomBucketFloor(const BoomShape& s, const BoomPose& p)
{
    glm::vec3 k, tip;
    boomJoints(s, p, k, tip);
    return tip + boomSide(p) * s.bucketSide - glm::vec3(0.0f, s.bucketDrop, 0.0f);
}

// The pose that puts the bucket floor at `floor` (truck-local), knuckle up. Out of reach:
// as far toward it as the booms go.
inline BoomPose boomReach(const BoomShape& s, glm::vec3 floor)
{
    const glm::vec3 t = boomTurret(s);
    BoomPose p;
    glm::vec3 want = floor + glm::vec3(0.0f, s.bucketDrop, 0.0f) - t;
    for (int pass = 0; pass < 3; ++pass) {
        // (The bucket hangs beside the tip, which way depends on the turret: settle it.)
        p.yaw = std::atan2(want.x, want.z);
        want = floor + glm::vec3(0.0f, s.bucketDrop, 0.0f) - boomSide(p) * s.bucketSide - t;
    }
    p.yaw = std::atan2(want.x, want.z);
    const float h = std::sqrt(want.x * want.x + want.z * want.z), v = want.y;
    const float a = s.lowerLength, b = s.upperLength;
    const float c = std::clamp(std::sqrt(h * h + v * v), std::abs(a - b) + 0.05f, a + b - 0.05f);
    const float knuckle = std::acos(std::clamp((a * a + b * b - c * c) / (2.0f * a * b), -1.0f, 1.0f));
    const float atBase = std::acos(std::clamp((a * a + c * c - b * b) / (2.0f * a * c), -1.0f, 1.0f));
    p.lower = std::atan2(v, h) + atBase;
    p.elbow = knuckle;
    return p;
}

// Partway up: the turret swings round first, then both booms open together.
inline BoomPose boomBetween(const BoomPose& stowed, const BoomPose& up, float lift)
{
    auto smooth = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    const float turn = smooth(lift * 3.0f), open = smooth((lift - 0.2f) / 0.8f);
    BoomPose p;
    // (The short way round.)
    float dy = up.yaw - stowed.yaw;
    while (dy > 3.14159265f)
        dy -= 6.2831853f;
    while (dy < -3.14159265f)
        dy += 6.2831853f;
    p.yaw = stowed.yaw + dy * turn;
    p.lower = stowed.lower + (up.lower - stowed.lower) * open;
    p.elbow = stowed.elbow + (up.elbow - stowed.elbow) * open;
    return p;
}

} // namespace sandbox::city
