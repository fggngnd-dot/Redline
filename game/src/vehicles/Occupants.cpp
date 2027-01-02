#include "vehicles/Occupants.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <glm/gtc/quaternion.hpp>

#include <redline/anim/PoseBlend.h>
#include <redline/anim/Skeleton.h>

#include "CarModels.h"
#include "Cars.h"
#include "Pedestrians.h"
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

float Occupants::gripWheel(const HumanoidRig& rig, HumanoidPose& pose, const CarModelData& m, const glm::vec3& hips, float steer)
{
    static const bool off = std::getenv("REDLINE_OLD_WHEEL_HANDS") != nullptr; // (as it was: for comparing)
    if (off)
        return 0.0f;
    glm::vec3 pivot{0.0f}, axis{0.0f};
    float degrees = 0.0f;
    bool found = false;
    // The one-offs' wheel is the "steering" piece; vvslov's handed-over cars name theirs "steering_wheel" and drive
    // it by the steering (their drivers' hands met at the top of the rim, first person showed it).
    for (const PiecePart& p : m.parts)
        if (p.name == "steering" || p.name == "steering_wheel" || (!found && p.driver == PieceDriver::Steer))
            pivot = p.pivot, axis = p.axis, degrees = p.degrees, found = true;
    for (const PieceHinge& h : m.hinges)
        if (h.piece == "steering")
            pivot = h.pivot, axis = h.axis, degrees = h.degrees, found = true;
    if (!found || glm::dot(axis, axis) < 1e-6f)
        return 0.0f;
    static const bool oldRim = std::getenv("REDLINE_OLD_WHEEL_RIM") != nullptr; // (the guess alone)
    const float radius = m.steeringRim > 0.0f && !oldRim ? m.steeringRim : m.tractor || m.driverSeat.y > 1.3f ? 0.215f : 0.185f;
    return gripRim(rig, pose, pivot, axis, degrees, radius, hips, steer);
}

float Occupants::gripRim(const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& pivot, const glm::vec3& axis, float degrees,
                         float radius, const glm::vec3& hips, float steer)
{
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
    const float follow = 45.0f - 20.0f * std::clamp((std::abs(a.y) - 0.6f) / 0.3f, 0.0f, 1.0f); // (less on a flat bus wheel)
    const float turned = std::clamp(steer * std::max(degrees, 90.0f), -follow, follow);
    const glm::vec3 feet = hips - rig.restJoint(Pelvis);
    const glm::quat facing(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 nudge[2] = {glm::vec3(0.0f), glm::vec3(0.0f)}; // (the wrist moved so the fist's middle, not it, is on the rim)
    auto reach = [&](HumanoidPose& p, float turn) {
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
            const glm::vec3 wrist = grip - glm::normalize(grip - shoulder) * 0.075f * rig.height() / 1.78f + nudge[side];
            const glm::vec3 out = side == 0 ? -right : right;
            const glm::vec3 elbow = shoulder + glm::vec3(0.0f, -0.3f, 0.0f) + out * 0.25f;
            worst = std::max(worst, redline::anim::solveArmIK(rig, p, feet, facing,
                                                              side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right, wrist, elbow, 1.0f));
        }
        return worst;
    };
    // A wheel set far off (a small car's, a loader's), he leans in to it, a few degrees at a time, rather than
    // leaving a hand short of the rim.
    // The head is turned back by the lean, so he still looks out of the windscreen. Still short with the wheel turned
    // (the far hand down round the bottom), the rim slides under his hands: half the turn, then none.
    static const bool oldReach = std::getenv("REDLINE_OLD_WHEEL_REACH") != nullptr; // (3 leans, the whole turn)
    HumanoidPose tried = pose;
    float worst = reach(tried, turned), usedTurn = turned;
    for (const float turn : {turned, turned * 0.5f, 0.0f}) {
        for (int lean = turn == turned ? 1 : 0; lean <= (oldReach ? 3 : 6) && worst > 0.005f; ++lean) {
            HumanoidPose p = pose;
            const float deg = 5.0f * float(lean);
            p.local[Spine] = glm::angleAxis(glm::radians(deg), glm::vec3(1, 0, 0)) * p.local[Spine];
            if (!oldReach)
                p.local[Head] = glm::angleAxis(glm::radians(-deg), glm::vec3(1, 0, 0)) * p.local[Head];
            const float w = reach(p, turn);
            if (w < worst - 1e-4f)
                tried = p, worst = w, usedTurn = turn;
        }
        if (oldReach || worst <= 0.005f)
            break;
    }
    // Each fist turned round the rim: the forearm rolls about the elbow-to-hand line (the hand stays put) until the
    // closed hand's knuckle line runs along the rim, index toward the top. (First person showed the hands palm down
    // over the wheel, fingers curled round nothing.) REDLINE_OLD_HAND_ROLL=1: as before.
    static const bool oldRoll = std::getenv("REDLINE_OLD_HAND_ROLL") != nullptr;
    if (!oldRoll) {
        using namespace redline::anim;
        static const DetailPose fists = [] {
            DetailPose d;
            d.left = gripPose(Grip::Handle, Side::Left);
            d.right = gripPose(Grip::Handle, Side::Right);
            return d;
        }();
        const float apart = 60.0f + 30.0f * std::clamp((std::abs(a.y) - 0.6f) / 0.3f, 0.0f, 1.0f);
        // Rolled, the fist's middle sits a little off the rim: the wrist is moved by that and the arm solved again,
        // a few times over, until the fist itself is on the rim.
        for (int pass = 0; pass < 4; ++pass) {
        glm::vec3 miss[2] = {glm::vec3(0.0f), glm::vec3(0.0f)};
        for (int side = 0; side < 2; ++side) {
            std::array<BoneTransform, BoneCount> world{};
            rig.poseToWorld(tried, feet, facing, world);
            std::array<BoneTransform, DetailCount> detail{};
            detailTransforms(world, fists, defaultDetailRig(), detail);
            const Side sd = side == 0 ? Side::Left : Side::Right;
            const int upper = side == 0 ? UpperArmL : UpperArmR, fore = side == 0 ? ForeArmL : ForeArmR;
            const glm::vec3 hand = gripSocket(detail, sd).position;
            const glm::vec3 line = glm::normalize(hand - world[size_t(fore)].position);
            const float clock = glm::radians((side == 0 ? -apart : apart) + usedTurn);
            const glm::vec3 along = -up * std::sin(clock) + right * std::cos(clock); // clockwise round the rim, to him
            glm::vec3 want = side == 0 ? along : -along;                           // toward the top
            glm::vec3 now = detail[size_t(side == 0 ? IndexL1 : IndexR1)].position - detail[size_t(side == 0 ? PinkyL1 : PinkyR1)].position;
            now -= line * glm::dot(now, line);
            want -= line * glm::dot(want, line);
            if (glm::length(now) < 1e-4f || glm::length(want) < 1e-4f)
                continue;
            now = glm::normalize(now);
            want = glm::normalize(want);
            const float roll = std::clamp(std::atan2(glm::dot(glm::cross(now, want), line), glm::dot(now, want)), -1.5f, 1.5f);
            const glm::quat turnedFore = glm::normalize(glm::angleAxis(roll, line) * world[size_t(fore)].rotation);
            tried.local[size_t(fore)] = glm::normalize(glm::inverse(world[size_t(upper)].rotation) * turnedFore);
            const glm::vec3 onRim = pivot + (up * std::cos(clock) + right * std::sin(clock)) * radius + a * 0.015f;
            miss[side] = onRim - hand;
        }
        if (pass == 3 || std::max(glm::length(miss[0]), glm::length(miss[1])) < 0.005f)
            break;
        nudge[0] += miss[0];
        nudge[1] += miss[1];
        worst = reach(tried, usedTurn);
        }
    }
    pose = tried;
    return worst;
}

float Occupants::gripTiller(const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& grip, const glm::vec3& handle,
                            const glm::vec3& hips, bool leftHand)
{
    static const bool off = std::getenv("REDLINE_OLD_WHEEL_HANDS") != nullptr;
    if (off)
        return 0.0f;
    using namespace redline::anim;
    const glm::vec3 feet = hips - rig.restJoint(Pelvis);
    const glm::quat facing(1.0f, 0.0f, 0.0f, 0.0f);
    const Side sd = leftHand ? Side::Left : Side::Right;
    const int upper = leftHand ? UpperArmL : UpperArmR, fore = leftHand ? ForeArmL : ForeArmR;
    static const DetailPose fists = [] {
        DetailPose d;
        d.left = gripPose(Grip::Handle, Side::Left);
        d.right = gripPose(Grip::Handle, Side::Right);
        return d;
    }();
    // A tiller behind his hip (an outboard's, he sits just ahead of it): he turns his shoulders toward it, as far as
    // it takes, a few degrees at a time.
    {
        std::array<BoneTransform, BoneCount> world{};
        rig.poseToWorld(pose, feet, facing, world);
        const glm::vec3 fromShoulder = grip - world[size_t(upper)].position;
        if (fromShoulder.z < 0.0f) {
            const float twist = std::clamp(-fromShoulder.z / 0.4f, 0.0f, 1.0f) * glm::radians(28.0f) * (leftHand ? 1.0f : -1.0f);
            pose.local[Spine] = glm::angleAxis(twist * 0.45f, glm::vec3(0, 1, 0)) * pose.local[Spine];
            pose.local[Chest] = glm::angleAxis(twist * 0.55f, glm::vec3(0, 1, 0)) * pose.local[Chest];
            pose.local[Head] = glm::angleAxis(-twist, glm::vec3(0, 1, 0)) * pose.local[Head]; // (still looking ahead)
        }
    }
    glm::vec3 nudge(0.0f);
    float miss = 0.0f;
    for (int pass = 0; pass < 4; ++pass) {
        std::array<BoneTransform, BoneCount> world{};
        rig.poseToWorld(pose, feet, facing, world);
        const glm::vec3 shoulder = world[size_t(upper)].position;
        const glm::vec3 wrist = grip - glm::normalize(grip - shoulder) * 0.075f * rig.height() / 1.78f + nudge;
        // (The elbow out to the side, and back when the grip is behind him.)
        const glm::vec3 elbow = shoulder + glm::vec3(leftHand ? 0.25f : -0.25f, -0.3f, std::min(0.0f, (grip - shoulder).z) * 0.5f);
        miss = solveArmIK(rig, pose, feet, facing, sd, wrist, elbow, 1.0f);
        // The fist rolled round the grip (as round a wheel's rim), then the wrist moved until the fist is on it.
        rig.poseToWorld(pose, feet, facing, world);
        std::array<BoneTransform, DetailCount> detail{};
        detailTransforms(world, fists, defaultDetailRig(), detail);
        glm::vec3 hand = gripSocket(detail, sd).position;
        const glm::vec3 line = glm::normalize(hand - world[size_t(fore)].position);
        glm::vec3 now = detail[size_t(leftHand ? IndexL1 : IndexR1)].position - detail[size_t(leftHand ? PinkyL1 : PinkyR1)].position;
        glm::vec3 want = handle;
        now -= line * glm::dot(now, line);
        want -= line * glm::dot(want, line);
        if (glm::length(now) > 1e-4f && glm::length(want) > 1e-4f) {
            now = glm::normalize(now);
            want = glm::normalize(want);
            const float roll = std::clamp(std::atan2(glm::dot(glm::cross(now, want), line), glm::dot(now, want)), -1.5f, 1.5f);
            pose.local[size_t(fore)] = glm::normalize(glm::inverse(world[size_t(upper)].rotation) *
                                                      glm::angleAxis(roll, line) * world[size_t(fore)].rotation);
            rig.poseToWorld(pose, feet, facing, world);
            detailTransforms(world, fists, defaultDetailRig(), detail);
            hand = gripSocket(detail, sd).position;
        }
        const glm::vec3 off = grip - hand;
        if (glm::length(off) < 0.005f)
            break;
        nudge += off;
        miss = std::max(miss, glm::length(off));
    }
    return miss;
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
                const HumanoidPose pose = s == 0 ? driving(0.0f, 0.0f) : riding(seed + uint64_t(s), 0.0f);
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
