#include "vehicles/Occupants.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <glm/gtc/quaternion.hpp>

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
    // A crash that stops the car dead: nobody in the traffic wears a belt here, so they go on with what the car was
    // doing, the front seats out through the windscreen, as the player is (Simulation, "thrown out through the
    // windscreen"; vvslov 01-02: "everything flys forward, like teo flying out of the car").
    for (auto& [carId, ride] : m_rides) {
        const Car* c = cars.byId(carId);
        if (!c || !c->vehicle)
            continue;
        const glm::vec3 v = c->vehicle->state().velocity;
        const glm::vec3 before = ride.lastV;
        const bool had = ride.hasV;
        ride.lastV = v;
        ride.hasV = true;
        const float hit = glm::length(before - v);
        if (!had || hit < 17.0f || glm::length(before) < 18.0f || size_t(c->model) >= models.size() ||
            size_t(c->model) >= carCatalogue().size())
            continue;
        const CarModelData& m = models[size_t(c->model)];
        const CarDesign& d = carCatalogue()[size_t(c->model)];
        const glm::quat rot = c->current.rotation;
        const glm::vec3 side = rot * glm::vec3(1, 0, 0);
        const uint64_t seed = mix(uint64_t(carId) * 0x9E3779B97F4A7C15ull + 0xE7EC);
        for (int s = 0; s < 4; ++s) {
            const uint32_t id = ride.who[size_t(s)];
            Pedestrian* p = id ? people.find(id) : nullptr;
            if (!p || p->seatedIn != carId || size_t(s) >= m.seats.size())
                continue;
            const glm::vec3 seatAt = c->current.position + rot * m.seats[size_t(s)];
            // The front seats over the dash and out through the glass; the back seats into the seat backs and up.
            const bool front = s < 2;
            const glm::vec3 cowl = c->current.position +
                                   rot * glm::vec3(m.seats[size_t(s)].x, d.roofHeight + 0.35f, d.length * 0.5f - d.windshieldBase + 0.2f);
            const glm::vec3 hips = front ? cowl : seatAt + rot * glm::vec3(0.0f, 0.35f, 0.3f);
            const float keep = front ? 0.8f : 0.55f;
            const glm::vec3 throwV = before * keep + glm::vec3(0.0f, 2.5f, 0.0f) + side * ((unit(seed + uint64_t(s)) - 0.5f) * 2.0f);
            const HumanoidPose pose = s == 0 ? driving(0.0f, 0.0f) : riding(seed + uint64_t(s), 0.0f);
            people.throwFromSeat(*p, hips, rot, pose, throwV, std::clamp((hit - 9.0f) / 20.0f, 0.3f, 1.0f));
            ride.who[size_t(s)] = 0;
        }
    }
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
            people.seat(*p, c.current.position + c.current.rotation * m.seats[size_t(s)], c.current.rotation, pose);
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
