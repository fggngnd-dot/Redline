#include "vehicles/Occupants.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <glm/gtc/quaternion.hpp>

#include <redline/anim/PoseBlend.h>

#include "CarModels.h"
#include "Cars.h"
#include "Pedestrians.h"
#include "vehicles/SeatFit.h"
#include "vehicles/softbody/CrashSystem.h"

using namespace redline::physics;

namespace sandbox {
namespace {

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}
float unit(uint64_t x) { return float(mix(x) >> 40) * (1.0f / 16777216.0f); }

} // namespace

HumanoidPose Occupants::driving(float steer, float look)
{
    HumanoidPose p = seatedPose();
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    // Hands at ten to two turning with the rim (steer + = right: the left hand rises, the
    // right drops; a quarter turn each way before they'd shuffle).
    const float t = std::clamp(steer, -1.0f, 1.0f) * glm::radians(24.0f);
    p.local[UpperArmL] = glm::angleAxis(-t, X) * p.local[UpperArmL];
    p.local[UpperArmR] = glm::angleAxis(t, X) * p.local[UpperArmR];
    p.local[Chest] = glm::angleAxis(-steer * glm::radians(4.0f), Y) * p.local[Chest];
    p.local[Head] = glm::angleAxis(std::clamp(look, -0.8f, 0.8f), Y) * p.local[Head];
    (void)Z;
    return p;
}

float Occupants::gripWheel(const HumanoidRig& rig, HumanoidPose& pose, const CarModelData& m, const glm::vec3& hips, float steer)
{
    static const bool off = std::getenv("REDLINE_OLD_WHEEL_HANDS") != nullptr; // (as it was: for comparing)
    if (off)
        return 0.0f;
    glm::vec3 pivot{0.0f}, axis{0.0f};
    float degrees = 0.0f;
    if (!steeringOf(m, pivot, axis, degrees))
        return 0.0f;
    // The column, pointing out of the wheel's face toward the driver.
    glm::vec3 a = glm::normalize(axis);
    if (glm::dot(hips - pivot, a) < 0.0f)
        a = -a;
    // Up and across the wheel's face (up: the car's up, laid on the face; across: to the driver's right).
    glm::vec3 up = glm::vec3(0, 1, 0) - a * a.y;
    if (glm::dot(up, up) < 1e-4f)
        up = glm::vec3(0, 0, 1) - a * a.z;
    up = glm::normalize(up);
    const glm::vec3 across = glm::normalize(glm::cross(up, a));
    const glm::vec3 right = glm::dot(across, glm::vec3(-1, 0, 0)) >= 0.0f ? across : -across; // car frame: +x is the left
    // The rim's size: a car's about 37 cm across, a big truck's or a bus's wider. A wheel turned past what the hands
    // follow, they let the rim slide under them (a shuffle the pose doesn't do).
    const float radius = m.tractor || m.driverSeat.y > 1.3f ? 0.215f : 0.185f;
    const float follow = 45.0f - 20.0f * std::clamp((std::abs(a.y) - 0.6f) / 0.3f, 0.0f, 1.0f); // (less on a flat bus wheel)
    float turn = std::clamp(steer * std::max(degrees, 90.0f), -follow, follow);
    const glm::vec3 feet = hips - rig.restJoint(Pelvis);
    const glm::quat facing(1.0f, 0.0f, 0.0f, 0.0f);
    // slack: aim the wrist that much past its grip (a check that the arm reaches with its elbow still a little bent).
    auto reach = [&](HumanoidPose& p, float slack) {
        std::array<BoneTransform, BoneCount> world{};
        rig.poseToWorld(p, feet, facing, world);
        float worst = 0.0f;
        for (int side = 0; side < 2; ++side) {
            // Ten to two: 60 degrees either side of the top, turned with the wheel (steer + = right: clockwise to him); on a
            // wheel lying nearly flat (a bus's, a cab-over truck's) its top is its far side: there at quarter to three.
            const float apart = 60.0f + 30.0f * std::clamp((std::abs(a.y) - 0.6f) / 0.3f, 0.0f, 1.0f);
            const float clock = glm::radians((side == 0 ? -apart : apart) + turn);
            const glm::vec3 grip = pivot + (up * std::cos(clock) + right * std::sin(clock)) * radius + a * 0.015f;
            // The wrist sits a palm short of the grip, back along the forearm's line from the shoulder.
            const glm::vec3 shoulder = world[size_t(side == 0 ? UpperArmL : UpperArmR)].position;
            const glm::vec3 wrist = grip - glm::normalize(grip - shoulder) * (0.075f * rig.height() / 1.78f - slack);
            const glm::vec3 out = side == 0 ? -right : right;
            const glm::vec3 elbow = shoulder + glm::vec3(0.0f, -0.3f, 0.0f) + out * 0.25f;
            worst = std::max(worst, redline::anim::solveArmIK(rig, p, feet, facing,
                                                              side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right, wrist, elbow, 1.0f));
        }
        return worst;
    };
    // His back on the seat while the rim is in reach; set further off, he leans in from the hips (the shoulders off the
    // backrest, 15 cm at most, a degree at a time; the head turned back by as much, eyes on the road) until he holds it
    // with the elbows still a little bent. As the cars' seats move nearer their wheels the lean shrinks by itself.
    const float s = rig.height() / 1.78f;
    auto bladeZ = [&](const HumanoidPose& p) {
        std::array<BoneTransform, BoneCount> w{};
        rig.poseToWorld(p, feet, facing, w);
        return (w[size_t(Chest)].position + w[size_t(Chest)].rotation * glm::vec3(0.0f, 0.17f, -0.085f) * s).z;
    };
    const float restBlade = bladeZ(pose);
    // (Not up into the roof: leaning in from a laid-back seat lifts the head; it stops where the head would meet the
    // lining, or go further into it than he sat.)
    const SeatFit& fit = seatFitOf(m, 0);
    auto headOver = [&](const HumanoidPose& p) {
        if (!fit.measured)
            return -1.0f;
        std::array<BoneTransform, BoneCount> w{};
        rig.poseToWorld(p, feet, facing, w);
        const glm::vec3 top = w[size_t(Head)].position + w[size_t(Head)].rotation * glm::vec3(0.0f, 0.27f * s, 0.01f * s);
        const float lining = fit.liningAt(top.z - hips.z);
        return lining > 0.0f ? (top.y - hips.y) - (lining - 0.012f) : -1.0f;
    };
    const float roomAt = std::max(headOver(pose), 0.0f);
    HumanoidPose leaned = pose;
    float chin = 0.0f; // (degrees the head has been let to dip with the lean, 10 at most)
    // Each step either leans him in from the hips, or (where that would lift his head into a low roof) rounds his
    // shoulders forward over a back laid a little further down: the shoulders come forward, the head no higher.
    for (int k = 0; k < 60; ++k) {
        HumanoidPose test = leaned;
        const float now = reach(test, 0.04f * s);
        if (now <= 0.003f)
            break;
        HumanoidPose best;
        int bestWay = 0;
        float bestMiss = now;
        bool found = false;
        for (int way = 0; way < 3; ++way) {
            HumanoidPose p = leaned;
            const glm::vec3 X(1, 0, 0);
            if (way == 2) { // (the lean and the chin down a little: the head's top forward under the roof, not up into it)
                if (chin >= 10.0f)
                    continue;
                p.local[Spine] = glm::angleAxis(glm::radians(1.0f), X) * p.local[Spine];
            } else if (way == 0) {
                p.local[Spine] = glm::angleAxis(glm::radians(1.0f), X) * p.local[Spine];
                p.local[Head] = p.local[Head] * glm::angleAxis(glm::radians(-1.0f), X);
            } else {
                p.local[Spine] = glm::angleAxis(glm::radians(-1.0f), X) * p.local[Spine];
                p.local[Chest] = glm::angleAxis(glm::radians(2.5f), X) * p.local[Chest];
                p.local[Head] = p.local[Head] * glm::angleAxis(glm::radians(-1.5f), X);
            }
            const bool blocked = bladeZ(p) - restBlade > 0.15f * s || headOver(p) > roomAt + 0.01f;
            HumanoidPose t = p;
            const float miss = reach(t, 0.04f * s);
            if (blocked)
                continue;
            if (miss < bestMiss - 0.0005f)
                best = p, bestMiss = miss, found = true, bestWay = way;
        }
        if (!found)
            break;
        if (bestWay == 2)
            chin += 1.0f;
        leaned = best;
    }
    HumanoidPose tried = leaned;
    float worst = reach(tried, 0.0f);
    const float firstWorst = worst;
    // A turned wheel takes one hand further off; past what he reaches, the rim slides under that hand (it follows less).
    for (int k = 1; k <= 3 && worst > 0.01f && turn != 0.0f; ++k) {
        const float was = turn;
        turn = k < 3 ? was * 0.5f : 0.0f;
        HumanoidPose p = leaned;
        const float w = reach(p, 0.0f);
        if (w < worst)
            tried = p, worst = w;
        else
            turn = was;
    }
    if (std::getenv("SEAT_DEBUG")) {
        static int n = 0;
        if (n++ % 10 == 0) {
            std::array<BoneTransform, BoneCount> w{};
            rig.poseToWorld(tried, feet, facing, w);
            std::printf("grip: first %.3f worst %.3f, pivot %.2f %.2f %.2f radius %.3f, head %.3f %.3f chest %.3f %.3f (hips %.3f %.3f) offset z %.3f\n", double(firstWorst), double(worst),
                        double(pivot.x), double(pivot.y), double(pivot.z), double(radius), double(w[Head].position.y), double(w[Head].position.z),
                        double(w[Chest].position.y), double(w[Chest].position.z), double(hips.y), double(hips.z), double(tried.pelvisOffset.z));
        }
    }
    pose = tried;
    return worst;
}

bool Occupants::steeringOf(const CarModelData& m, glm::vec3& pivot, glm::vec3& axis, float& degrees)
{
    bool found = false;
    // The one-offs' wheel is the "steering" piece; vvslov's handed-over cars name theirs "steering_wheel" and drive
    // it by the steering (the hands used to miss those, hovering over the rim).
    for (const PiecePart& p : m.parts)
        if (p.name == "steering" || p.name == "steering_wheel" || (!found && p.driver == PieceDriver::Steer))
            pivot = p.pivot, axis = p.axis, degrees = p.degrees, found = true;
    for (const PieceHinge& h : m.hinges)
        if (h.piece == "steering")
            pivot = h.pivot, axis = h.axis, degrees = h.degrees, found = true;
    return found && glm::dot(axis, axis) > 1e-6f;
}

thread_local Occupants::SeatFitReport Occupants::lastSeatFit{};

float Occupants::fitSeat(const HumanoidRig& rig, HumanoidPose& pose, const CarModelData& m, int seat)
{
    static const bool off = std::getenv("REDLINE_OLD_SEAT_POSE") != nullptr; // (as it was: bolt upright)
    if (off || m.seats.empty())
        return 0.0f;
    const SeatFit& fit = seatFitOf(m, seat);
    const glm::vec3 hips = m.seats[size_t(std::clamp(seat, 0, int(m.seats.size()) - 1))];
    const glm::vec3 feet = hips - rig.restJoint(Pelvis);
    const glm::quat facing(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 X{1, 0, 0};
    const float scale = rig.height() / 1.78f;
    std::array<BoneTransform, BoneCount> world{};
    // Recline: the seated poses lean back 8 degrees (spine back 12, chest forward 4); lay the torso back with the
    // seat's back, the head turned forward again by as much (level: eyes on the road).
    auto recline = [&](float degrees) {
        pose.local[Spine] = glm::angleAxis(glm::radians(-degrees), X) * pose.local[Spine];
        pose.local[Head] = pose.local[Head] * glm::angleAxis(glm::radians(degrees), X);
    };
    recline(fit.backDegrees - 8.0f);
    // Hips into the crease: the back of the pelvis (a body's depth behind its joint) slid back until it meets the seat's
    // face low down, where cushion and backrest join (or forward, off a seat that would be inside him). Only the hips:
    // the shoulders come back onto the backrest by the torso's own angle (below), never by pulling the hips off the
    // cushion. Only against a measured back: a stand-in's face is a guess.
    auto seatHips = [&]() {
        if (!fit.measured)
            return;
        rig.poseToWorld(pose, feet, facing, world);
        const BoneTransform& b = world[size_t(Pelvis)];
        const glm::vec3 at = b.position + b.rotation * glm::vec3(0.0f, 0.02f, -0.10f) * scale; // (the foam gives a little)
        const float need = fit.backAt(std::max(at.y - hips.y, 0.0f)) - (at.z - hips.z);
        pose.pelvisOffset.z = std::clamp(pose.pelvisOffset.z + need, -0.4f, 0.15f);
    };
    // His shoulder blades' distance off the backrest (+: a gap; -: into the foam).
    auto bladeGap = [&]() {
        rig.poseToWorld(pose, feet, facing, world);
        const BoneTransform& c = world[size_t(Chest)];
        const glm::vec3 blade = c.position + c.rotation * glm::vec3(0.0f, 0.17f, -0.085f) * scale;
        return (blade.z - hips.z) - fit.backAt(blade.y - hips.y);
    };
    // Shoulders onto the backrest: the whole torso turned about the small of the back, a degree at a time, until the
    // blades rest on it (the head turned the other way by as much: eyes on the road).
    auto shouldersBack = [&](bool hipsToo) {
        for (int k = 0; k < 40 && fit.measured; ++k) {
            const float gap = bladeGap();
            if (gap > 0.012f)
                recline(1.0f);
            else if (gap < -0.012f)
                recline(-1.0f);
            else
                break;
            if (hipsToo)
                seatHips();
        }
    };
    // On the cushion, not in it: the hip joints a buttock's depth over the cushion's top where the hips are (a seat whose
    // hip point lies down in the cushion, or in the crease at the back, would sink the thighs into it). Up first, then
    // back into the crease (a back that leans moves away as he rises).
    const float buttock = 0.08f * scale;
    auto lift = [&](float need) {
        if (need > 0.0f)
            pose.pelvisOffset.y += std::min(need, 0.12f - pose.pelvisOffset.y);
    };
    // (Set again where the hips came to rest: slid into the crease, they may have left a higher spot behind them; a
    // seat whose back's foot stands over the hip point lifted the Metro Cab's driver 4 cm over its cushion.
    // REDLINE_OLD_SEAT_TOP=1: only ever up.)
    static const bool onlyUp = std::getenv("REDLINE_OLD_SEAT_TOP") != nullptr;
    const float restY = pose.pelvisOffset.y;
    for (int pass = 0; pass < 2; ++pass) {
        if (fit.measured) {
            const float want = fit.seatTopAt(pose.pelvisOffset.z) + buttock;
            if (pass > 0 && !onlyUp)
                pose.pelvisOffset.y = std::clamp(want, restY, 0.12f);
            else
                lift(want - pose.pelvisOffset.y);
        }
        seatHips();
        shouldersBack(true);
    }
    // The head under the lining: the top of the head (hair and all) over the hips, against the roof above it.
    auto overLining = [&]() {
        if (!fit.measured)
            return 0.0f;
        rig.poseToWorld(pose, feet, facing, world);
        const BoneTransform& h = world[size_t(Head)];
        const glm::vec3 top = h.position + h.rotation * glm::vec3(0.0f, 0.27f * scale, 0.01f * scale); // (his hair's top)
        const float lining = fit.liningAt(top.z - hips.z);
        return lining > 0.0f ? (top.y - hips.y) - (lining - 0.012f) : 0.0f;
    };
    // How far the torso lies back from upright (hips to the base of the neck).
    auto torsoDegrees = [&]() {
        rig.poseToWorld(pose, feet, facing, world);
        const glm::vec3 d = world[size_t(Head)].position - world[size_t(Pelvis)].position;
        return glm::degrees(std::atan2(-d.z, d.y));
    };
    float over = overLining();
    const glm::vec3 restedAt = pose.pelvisOffset;
    const float overAtFirst = over;
    // Short of room: down into the cushion, then the hips forward on it a little, the shoulders kept on the backrest
    // (a slouch: the back lies at the seat's own angle, never through it into a bulkhead behind), then the chin down.
    // What's left is the seat's to give (lower: the boarding checks list it).
    if (over > 0.0f) {
        const float sink = std::min(over, 0.04f); // (a supercar's foam gives 4 cm under him)
        pose.pelvisOffset.y -= sink;
        over -= sink;
    }
    // (Each step kept only if it gives room.)
    const float crease = pose.pelvisOffset.z;
    float slid = 0.0f;
    if (over > 0.0f && fit.measured) { // (the best of 1 to 8 cm forward, if any gives room: a slouch, not lying down)
        const HumanoidPose start = pose;
        HumanoidPose best = pose;
        float bestOver = over;
        for (int k = 1; k <= 8; ++k) {
            pose = start;
            pose.pelvisOffset.z += 0.01f * float(k) * scale;
            shouldersBack(false);
            const float now = overLining();
            if (now < bestOver - 0.002f)
                best = pose, bestOver = now, slid = 0.01f * float(k) * scale;
        }
        pose = best;
        over = bestOver;
    }
    // Still short: the head laid back with the seat onto its headrest, as a tall driver sits in a low car (the eyes still
    // on the road over the dash), up to half the seat's own angle, a few degrees at a time, kept only while it gives room.
    for (int k = 0; k < 6 && over > 0.0f && fit.measured && 3.0f * float(k + 1) <= 0.5f * fit.backDegrees; ++k) {
        const glm::quat was = pose.local[Head];
        pose.local[Head] = pose.local[Head] * glm::angleAxis(glm::radians(-3.0f), X);
        const float now = overLining();
        if (now >= over - 0.001f) {
            pose.local[Head] = was;
            break;
        }
        over = now;
    }
    for (int k = 0; k < 3 && over > 0.0f; ++k) { // (the chin down up to 12 degrees: still looking at the road)
        pose.local[Head] = pose.local[Head] * glm::angleAxis(glm::radians(4.0f), X);
        over = overLining();
    }
    // The driver's feet: the right on the throttle's pad, the left beside the brake (on the floor by it), the knees
    // up and a little out. (The ankle stands a little above and behind the ball of the foot.)
    auto thighsClear = [&]() {
        if (!fit.measured)
            return;
        // The thighs over the cushion's front: their middles a thigh's half-thickness over it.
        rig.poseToWorld(pose, feet, facing, world);
        float need = 0.0f;
        for (Bone b : {ThighL, ThighR}) {
            const BoneTransform& t = world[size_t(b)];
            const glm::vec3 mid = t.position + t.rotation * glm::vec3(0.0f, -0.2f * scale, 0.0f);
            need = std::max(need, fit.seatTopAt(mid.z - hips.z) + 0.05f * scale - (mid.y - hips.y));
        }
        if (need > 0.002f) {
            lift(need);
            seatHips();
            pose.pelvisOffset.z += slid;
            shouldersBack(false); // (risen, the backrest is further behind his shoulders)
        }
    };
    thighsClear();
    auto pedalFeet = [&]() {
        if (seat == 0 && fit.pedals) {
            // The right foot's ball on the throttle's pad, the sole along its face (toes up 35 degrees: the ankle behind
            // and a little under the pad); the left beside the brake on the floor, toes up a little. (Left to the shin,
            // a reclined driver's feet pointed down through the pedals into the footwell.)
            rig.poseToWorld(pose, feet, facing, world);
            const glm::vec3 right = fit.throttle + glm::vec3(0.0f, 0.03f, -0.15f) * scale;
            const glm::vec3 left = glm::vec3(fit.brake.x + 0.16f, fit.brake.y + 0.045f * scale, fit.brake.z - 0.18f * scale);
            for (int side = 0; side < 2; ++side) {
                const glm::vec3 hip = world[size_t(side == 0 ? ThighL : ThighR)].position;
                const glm::vec3 target = side == 0 ? left : right;
                const glm::vec3 knee = 0.5f * (hip + target) + glm::vec3(side == 0 ? 0.08f : -0.08f, 0.22f, 0.0f);
                redline::anim::solveLegIK(rig, pose, feet, facing, side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right, target, knee, 1.0f);
            }
            rig.poseToWorld(pose, feet, facing, world);
            for (int side = 0; side < 2; ++side) {
                const Bone foot = side == 0 ? FootL : FootR, shin = side == 0 ? ShinL : ShinR;
                const glm::quat want = glm::angleAxis(glm::radians(side == 0 ? -20.0f : -35.0f), X); // (toes up)
                pose.local[size_t(foot)] = glm::normalize(glm::inverse(world[size_t(shin)].rotation) * want);
            }
        }
    };
    pedalFeet();
    const float before = pose.pelvisOffset.y;
    thighsClear();
    if (pose.pelvisOffset.y > before + 0.002f)
        pedalFeet(); // (from the hips' new height)
    lastSeatFit = {fit.measured, torsoDegrees(), fit.backDegrees, fit.measured ? bladeGap() : 0.0f, std::max(over, 0.0f), -pose.pelvisOffset.z, slid};
    if (std::getenv("SEAT_DEBUG")) {
        static std::unordered_map<const CarModelData*, int> said;
        if ((said[&m] & (1 << int(fit.measured))) == 0) {
            said[&m] |= 1 << int(fit.measured);
            rig.poseToWorld(pose, feet, facing, world);
            const glm::vec3 head = world[size_t(Head)].position - hips;
            std::printf("seat %d: rested at z %.3f, over %.3f first; measured %d back %.1f deg at z %.3f, cushion %.3f, lining %.2f %.2f %.2f %.2f %.2f %.2f %.2f; pelvis offset %.3f %.3f %.3f, "
                        "head joint %.3f %.3f, over %.3f, pedals %d, seat top %.3f %.3f %.3f %.3f\n",
                        seat, double(restedAt.z), double(overAtFirst), int(fit.measured), double(fit.backDegrees), double(fit.backZ), double(fit.cushion), double(fit.lining[0]), double(fit.lining[1]),
                        double(fit.lining[2]), double(fit.lining[3]), double(fit.lining[4]), double(fit.lining[5]), double(fit.lining[6]),
                        double(pose.pelvisOffset.x), double(pose.pelvisOffset.y), double(pose.pelvisOffset.z), double(head.y), double(head.z), double(over),
                        int(fit.pedals), double(fit.seatTop[0]), double(fit.seatTop[1]), double(fit.seatTop[2]), double(fit.seatTop[3]));
        }
    }
    return std::max(over, 0.0f);
}

HumanoidPose Occupants::deadInSeat(uint64_t seed)
{
    HumanoidPose p = seatedPose();
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    // Dead weight in the seat: the back against it, the chest and head fallen forward and to one side (chin on the
    // chest), the arms hanging, the hands down by the thighs or the seat.
    const float side = unit(seed ^ 0xDEAD) < 0.5f ? -1.0f : 1.0f;
    p.local[Spine] = glm::angleAxis(glm::radians(-6.0f), X) * glm::angleAxis(glm::radians(5.0f * side), Z);
    p.local[Chest] = glm::angleAxis(glm::radians(14.0f + 8.0f * unit(seed ^ 0x11)), X) * glm::angleAxis(glm::radians(6.0f * side), Z);
    p.local[Head] = glm::angleAxis(glm::radians(38.0f + 12.0f * unit(seed ^ 0x22)), X) * glm::angleAxis(glm::radians(24.0f * side), Z);
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-6.0f), X) * glm::angleAxis(glm::radians(-4.0f), Z);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-6.0f), X) * glm::angleAxis(glm::radians(4.0f), Z);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-28.0f), X) * glm::angleAxis(glm::radians(-6.0f), Z);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-28.0f), X) * glm::angleAxis(glm::radians(6.0f), Z);
    return p;
}

HumanoidPose Occupants::riding(uint64_t seed, float look)
{
    HumanoidPose p = seatedPose();
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    // Hands in the lap (or one up on the door), slumped a little, looking out of the window now and then.
    const float slump = 4.0f + 6.0f * unit(seed);
    p.local[Spine] = glm::angleAxis(glm::radians(-12.0f - slump), X);
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-18.0f), X) * glm::angleAxis(glm::radians(-8.0f), Z);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-18.0f), X) * glm::angleAxis(glm::radians(8.0f), Z);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-62.0f), X) * glm::angleAxis(glm::radians(-10.0f), Z);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-62.0f), X) * glm::angleAxis(glm::radians(10.0f), Z);
    if (unit(seed ^ 0x77) < 0.35f) { // an elbow up on the window sill
        p.local[UpperArmL] = glm::angleAxis(glm::radians(-30.0f), X) * glm::angleAxis(glm::radians(-38.0f), Z);
        p.local[ForeArmL] = glm::angleAxis(glm::radians(-95.0f), X);
    }
    p.local[Head] = glm::angleAxis(std::clamp(look, -1.0f, 1.0f), Y) * glm::angleAxis(glm::radians(6.0f), X);
    return p;
}

bool Occupants::wants(const Car& c, uint32_t playerCar, const glm::vec3& centre) const
{
    if (!enabled || c.id == playerCar || !((c.traffic && c.driven) || c.someoneIn) || c.isTrailer() || !c.vehicle)
        return false;
    // The emergency services' and the city's trucks bring their own crews (city/, services/).
    if (c.model >= 0 && size_t(c.model) < carCatalogue().size() && carCatalogue()[size_t(c.model)].livery != Livery::None &&
        carCatalogue()[size_t(c.model)].livery != Livery::SemiTractor)
        return false;
    const glm::vec3 d = c.current.position - centre;
    return glm::dot(d, d) < range * range;
}

void Occupants::update(CarSystem& cars, PedestrianSystem& people, const std::vector<CarModelData>& models,
                       const glm::vec3& centre, uint32_t playerCar)
{
    // Who goes: their car left range, was taken, parked, crashed out of traffic or is gone.
    for (auto it = m_rides.begin(); it != m_rides.end();) {
        const Car* c = cars.byId(it->first);
        if (c && wants(*c, playerCar, centre)) {
            ++it;
            continue;
        }
        for (uint32_t id : it->second.who)
            if (id)
                if (const Pedestrian* p = people.find(id); p && p->seatedIn == it->first)
                    people.remove(id);
        it = m_rides.erase(it);
    }
    int count = int(seated());
    // Nearest cars first, so the cap fills from the player outward.
    std::vector<std::pair<float, Car*>> near;
    for (const auto& cp : cars.cars()) {
        Car& c = *cp;
        if (!wants(c, playerCar, centre) || size_t(c.model) >= models.size() || models[size_t(c.model)].seats.empty())
            continue;
        near.push_back({glm::length(c.current.position - centre), &c});
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [dist, cp] : near) {
        Car& c = *cp;
        const CarModelData& m = models[size_t(c.model)];
        auto found = m_rides.find(c.id);
        if (found == m_rides.end()) {
            if (count >= maxSeated)
                continue;
            Ride ride;
            // Who's in it: always a driver; a passenger in about a third of cars, the back seat now and then.
            const uint64_t seed = mix(uint64_t(c.id) * 0x9E3779B97F4A7C15ull);
            const int seats = int(std::min<size_t>(m.seats.size(), 4));
            const uint32_t taken = whoRides(c.id, seats);
            for (int s = 0; s < seats && count < maxSeated; ++s) {
                if (!(taken & (1u << s)))
                    continue;
                const int look = int(mix(seed + uint64_t(s) * 7) % uint64_t(kCivilianLooks));
                HumanoidPose pose = s == 0 ? driving(0.0f, 0.0f) : riding(seed + uint64_t(s), 0.0f);
                const glm::vec3 hips = c.current.position + c.current.rotation * m.seats[size_t(s)];
                if (Pedestrian* p = people.spawnSeated(look, c.id, s, hips, c.current.rotation, pose)) {
                    ride.who[size_t(s)] = p->id;
                    ++count;
                }
            }
            found = m_rides.emplace(c.id, ride).first;
        }
        // In their seats as the car moves: the driver works the wheel and looks into the turn.
        Ride& ride = found->second;
        const float steer = c.vehicle->steerAngleSmoothed();
        const glm::vec3 v = c.vehicle->state().velocity;
        const glm::vec3 side = c.current.rotation * glm::vec3(1, 0, 0);
        const float sway = std::clamp(glm::dot(v, side) * 0.04f, -0.2f, 0.2f);
        ride.look += (-steer * 0.9f + sway - ride.look) * 0.08f; // (steer + = right; look + = left)
        for (int s = 0; s < 4; ++s) {
            const uint32_t id = ride.who[size_t(s)];
            if (!id)
                continue;
            Pedestrian* p = people.find(id);
            if (!p || p->seatedIn != c.id) {
                ride.who[size_t(s)] = 0;
                continue;
            }
            const uint64_t pseed = mix(uint64_t(c.id) * 0x9E3779B97F4A7C15ull) + uint64_t(s);
            // The car blown up round them: dead where they sit, slumped, hands fallen off the wheel (New Year playtest:
            // the driver of a burning wreck sat up, hands together on the wheel, as if nothing had happened).
            // REDLINE_OLD_SEATED_DEAD=1: as they were.
            static const bool oldDead = std::getenv("REDLINE_OLD_SEATED_DEAD") != nullptr;
            const bool killed = !oldDead && c.crash && c.crash->exploded;
            if (killed && !p->wounds.dead)
                p->wounds.dead = true;
            const HumanoidPose pose = killed ? deadInSeat(pseed)
                                    : s == 0 ? driving(steer, ride.look)
                                             : riding(pseed, 0.5f * ride.look + 0.6f * (unit(pseed ^ 0x51) - 0.5f));
            HumanoidPose held = pose;
            fitSeat(people.rigOf(*p), held, m, s);
            if (s == 0 && !killed)
                gripWheel(people.rigOf(*p), held, m, m.seats[0], steer);
            people.seat(*p, c.current.position + c.current.rotation * m.seats[size_t(s)], c.current.rotation, held);
        }
    }
}

void Occupants::clear(PedestrianSystem& people)
{
    for (const auto& [car, ride] : m_rides)
        for (uint32_t id : ride.who)
            if (id)
                people.remove(id);
    m_rides.clear();
}

uint32_t Occupants::whoRides(uint32_t carId, int seats)
{
    const uint64_t seed = mix(uint64_t(carId) * 0x9E3779B97F4A7C15ull + 0x0CC);
    uint32_t taken = 1u; // the driver
    for (int s = 1; s < std::min(seats, 4); ++s)
        if (unit(seed + uint64_t(s) * 0x2545F4914F6CDD1Dull) < (s == 1 ? 0.35f : 0.1f))
            taken |= 1u << s;
    return taken;
}

size_t Occupants::seated() const
{
    size_t n = 0;
    for (const auto& [car, ride] : m_rides)
        for (uint32_t id : ride.who)
            n += id ? 1 : 0;
    return n;
}

} // namespace sandbox

