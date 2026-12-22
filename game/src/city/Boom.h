#pragma once
// A line truck's aerial device (an articulating boom, like the ones utility
// crews work power lines from): a turret on a pedestal at the back of the
// truck, a lower boom, an upper boom and the bucket hanging level at its tip.
// Shared by the simulation (where the lineman stands) and the view (where
// the booms are drawn).
//
// Truck-local frame: +Z forward, +Y up, origin on the ground under the
// truck's middle (as CarModels).

#include "../CarModels.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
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
    float back = 0.0f;        // the lower boom's pivot this far ahead of the turret's centre (behind: below 0)
    // An over-centre boom: the upper boom lies on top of the lower one and unfolds up and over it (its
    // elbow runs below 0), so the turret turns its back on the work. Otherwise it folds underneath.
    bool over = false;
    BoomPose stowed{0.0f, 0.10f, -0.14f}; // the lower boom flat forward over the cab, the upper folded back on it
};

// The shape of a modelled truck's boom, or the plain one drawn from boxes.
inline BoomShape boomShapeOf(const BoomFit& f)
{
    BoomShape s;
    if (!f.fitted)
        return s;
    const glm::vec3 lower = f.upper - f.lower, upper = f.bucket - f.upper;
    s.turretZ = f.turret.z;
    s.turretY = f.lower.y;
    s.back = f.lower.z - f.turret.z;
    s.lowerLength = glm::length(glm::vec2(lower.y, lower.z));
    s.upperLength = glm::length(glm::vec2(upper.y, upper.z));
    s.bucketDrop = f.bucket.y - f.floor.y;
    s.bucketSide = f.floor.x;
    s.over = true;
    s.stowed.lower = std::atan2(lower.y, lower.z);
    s.stowed.elbow = std::remainder(std::atan2(upper.y, upper.z) - 3.14159265f - s.stowed.lower, 6.2831853f);
    return s;
}

inline glm::vec3 boomTurret(const BoomShape& s) { return {0.0f, s.turretY, s.turretZ}; }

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
    knuckle = t + inPlane(0.0f, s.back) + inPlane(p.lower, s.lowerLength);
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
    const float away = s.over ? 3.14159265f : 0.0f;
    glm::vec3 want = floor + glm::vec3(0.0f, s.bucketDrop, 0.0f) - t;
    for (int pass = 0; pass < 3; ++pass) {
        // (The bucket hangs beside the tip, which way depends on the turret: settle it.)
        p.yaw = std::atan2(want.x, want.z) + away;
        want = floor + glm::vec3(0.0f, s.bucketDrop, 0.0f) - boomSide(p) * s.bucketSide - t;
    }
    p.yaw = std::atan2(want.x, want.z) + away;
    // (How far out, the way the turret faces: behind it for an over-centre boom.)
    const float h = std::sqrt(want.x * want.x + want.z * want.z) * (s.over ? -1.0f : 1.0f) - s.back, v = want.y;
    const float a = s.lowerLength, b = s.upperLength;
    const float c = std::clamp(std::sqrt(h * h + v * v), std::abs(a - b) + 0.05f, a + b - 0.05f);
    const float knuckle = std::acos(std::clamp((a * a + b * b - c * c) / (2.0f * a * b), -1.0f, 1.0f));
    const float atBase = std::acos(std::clamp((a * a + c * c - b * b) / (2.0f * a * c), -1.0f, 1.0f));
    p.lower = std::atan2(v, h) + (s.over ? -atBase : atBase);
    p.elbow = s.over ? -knuckle : knuckle;
    return p;
}

// Partway up: the turret swings round first, then both booms open together.
inline BoomPose boomBetween(const BoomShape& s, const BoomPose& up, float lift)
{
    const BoomPose& stowed = s.stowed;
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
    if (s.over) // up off its rest behind the cab before the turret turns
        p.lower = std::max(p.lower, stowed.lower + std::min(0.16f, std::max(0.0f, up.lower - stowed.lower)) * smooth(lift * 8.0f));
    return p;
}

// Where each piece of a modelled boom goes, in the truck's frame: v -> turn * v + move, from how it stands stowed.
struct BoomPlace {
    glm::mat3 turn{1.0f};
    glm::vec3 move{0.0f};
};

inline std::array<BoomPlace, size_t(BoomPiece::Count)> boomPlaces(const BoomFit& f, const BoomPose& p, float legsOut)
{
    const BoomShape s = boomShapeOf(f);
    auto about = [](const glm::vec3& pivot, float angle, const glm::vec3& axis) {
        const glm::mat3 m(glm::rotate(glm::mat4(1.0f), angle, axis));
        return BoomPlace{m, pivot - m * pivot};
    };
    auto after = [](const BoomPlace& b, const BoomPlace& a) { return BoomPlace{b.turn * a.turn, b.turn * a.move + b.move}; }; // a, then b
    auto put = [](const BoomPlace& a, const glm::vec3& v) { return a.turn * v + a.move; };
    const glm::vec3 lift(-1.0f, 0.0f, 0.0f); // (turning about -X raises what's ahead of the hinge)
    const float up = p.lower - s.stowed.lower, unfold = p.elbow - s.stowed.elbow;
    const BoomPlace turret = about(f.turret, p.yaw, {0.0f, 1.0f, 0.0f});
    const BoomPlace lower = about(f.lower, up, lift);
    const BoomPlace upper = after(lower, about(f.upper, unfold, lift));
    std::array<BoomPlace, size_t(BoomPiece::Count)> out;
    auto set = [&](BoomPiece k, const BoomPlace& a) { out[size_t(k)] = after(turret, a); };
    set(BoomPiece::Turret, {});
    set(BoomPiece::Lower, lower);
    set(BoomPiece::Upper, upper);
    set(BoomPiece::Bucket, {glm::mat3(1.0f), put(upper, f.bucket) - f.bucket}); // it hangs level
    // The lift ram's two halves point at each other.
    const glm::vec3 rod = put(lower, f.rod), was = f.rod - f.barrel, now = rod - f.barrel;
    const float swing = std::remainder(std::atan2(now.y, now.z) - std::atan2(was.y, was.z), 6.2831853f);
    const BoomPlace barrel = about(f.barrel, swing, lift);
    set(BoomPiece::Barrel, barrel);
    set(BoomPiece::Rod, {barrel.turn, rod - barrel.turn * f.rod});
    // The upper boom's pair, along the lower one: one slides out as the other slides in.
    const glm::vec3 along = glm::normalize(f.upper - f.lower) * (f.foldRams * std::abs(unfold));
    set(BoomPiece::RamOut, after(lower, {glm::mat3(1.0f), along}));
    set(BoomPiece::RamIn, after(lower, {glm::mat3(1.0f), -along}));
    const glm::vec3 leg = f.legAxis * (f.legSlide * legsOut);
    out[size_t(BoomPiece::LegsLeft)] = {glm::mat3(1.0f), leg};
    out[size_t(BoomPiece::LegsRight)] = {glm::mat3(1.0f), {-leg.x, leg.y, leg.z}};
    return out;
}

} // namespace sandbox::city
