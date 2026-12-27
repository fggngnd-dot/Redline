#include "vehicles/Occupants.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <glm/gtc/quaternion.hpp>

#include <redline/anim/PoseBlend.h>

#include "CarModels.h"
#include "Cars.h"
#include "Pedestrians.h"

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
    bool found = false;
    for (const PiecePart& p : m.parts)
        if (p.name == "steering")
            pivot = p.pivot, axis = p.axis, degrees = p.degrees, found = true;
    for (const PieceHinge& h : m.hinges)
        if (h.piece == "steering")
            pivot = h.pivot, axis = h.axis, degrees = h.degrees, found = true;
    if (!found || glm::dot(axis, axis) < 1e-6f)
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
    const float turn = std::clamp(steer * std::max(degrees, 90.0f), -45.0f, 45.0f);
    const glm::vec3 feet = hips - rig.restJoint(Pelvis);
    const glm::quat facing(1.0f, 0.0f, 0.0f, 0.0f);
    auto reach = [&](HumanoidPose& p) {
        std::array<BoneTransform, BoneCount> world{};
        rig.poseToWorld(p, feet, facing, world);
        float worst = 0.0f;
        for (int side = 0; side < 2; ++side) {
            // Ten to two: 60 degrees either side of the top, turned with the wheel (steer + = right: clockwise to him).
            const float clock = glm::radians((side == 0 ? -60.0f : 60.0f) + turn);
            const glm::vec3 grip = pivot + (up * std::cos(clock) + right * std::sin(clock)) * radius + a * 0.015f;
            // The wrist sits a palm short of the grip, back along the forearm's line from the shoulder.
            const glm::vec3 shoulder = world[size_t(side == 0 ? UpperArmL : UpperArmR)].position;
            const glm::vec3 wrist = grip - glm::normalize(grip - shoulder) * 0.075f * rig.height() / 1.78f;
            const glm::vec3 out = side == 0 ? -right : right;
            const glm::vec3 elbow = shoulder + glm::vec3(0.0f, -0.3f, 0.0f) + out * 0.25f;
            worst = std::max(worst, redline::anim::solveArmIK(rig, p, feet, facing,
                                                              side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right, wrist, elbow, 1.0f));
        }
        return worst;
    };
    // A wheel set far off (a small car's, a loader's), he leans in to it, a few degrees at a time, rather than
    // leaving a hand short of the rim.
    HumanoidPose tried = pose;
    float worst = reach(tried);
    for (int lean = 1; lean <= 3 && worst > 0.005f; ++lean) {
        HumanoidPose p = pose;
        p.local[Spine] = glm::angleAxis(glm::radians(5.0f * float(lean)), glm::vec3(1, 0, 0)) * p.local[Spine];
        const float w = reach(p);
        if (w < worst)
            tried = p, worst = w;
    }
    pose = tried;
    return worst;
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
            const HumanoidPose pose = s == 0 ? driving(steer, ride.look)
                                             : riding(pseed, 0.5f * ride.look + 0.6f * (unit(pseed ^ 0x51) - 0.5f));
            HumanoidPose held = pose;
            if (s == 0)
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
