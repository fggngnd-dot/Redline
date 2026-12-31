// Semis, the way a driver uses them: every tractor backed under every trailer standing on its landing
// gear, the jaws locking on the kingpin, then driven away with it. And the pedals with the engine off:
// nothing drives the car either way (vvslov's 12-26 playtest: it backed up before the engine caught).
//
// Run RedlineCouplingChecks; it returns non-zero if any check failed. REDLINE_CAR=text tries only the
// tractors and trailers whose name contains it.

#include "../game/src/CarModels.h"
#include "../game/src/Cars.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace redline::physics;
using namespace sandbox;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

const std::vector<CarModelData>& models()
{
    static const std::vector<CarModelData> all = [] {
        std::vector<CarModelData> m;
        for (const CarDesign& d : carCatalogue())
            m.push_back(buildCarModel(d));
        return m;
    }();
    return all;
}

// A flat yard.
struct Yard {
    PhysicsWorld world;
    std::unique_ptr<CarSystem> cars;
    Yard()
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(3000, 1, 3000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        cars = std::make_unique<CarSystem>(world, models());
    }
    ~Yard() { cars->clear(); }
    void step(Car* driven, const DriverInput& in)
    {
        cars->beforePhysics(driven, in, kStep);
        world.step(kStep);
        cars->afterPhysics(kStep);
    }
};

glm::vec3 worldPoint(const Car& c, const glm::vec3& local) { return c.current.position + c.current.rotation * local; }

} // namespace

int main()
{
    const char* only = std::getenv("REDLINE_CAR");
    const auto& cat = carCatalogue();
    const auto& md = models();
    auto named = [&](size_t m) { return cat[m].make + " " + cat[m].model; };
    std::vector<size_t> tractors, trailers;
    for (size_t m = 0; m < cat.size(); ++m) {
        // (The airport's tug and its power cart couple by a drawbar's pin, not a fifth wheel: not semis.)
        if (cat[m].slug == "reserved" || md[m].coupling.z == 0.0f || md[m].drawbar)
            continue;
        (md[m].physics.trailer ? trailers : tractors).push_back(m);
    }
    std::printf("%zu tractors, %zu trailers\n", tractors.size(), trailers.size());
    check(!tractors.empty() && !trailers.empty(), "there are tractors and trailers to couple", double(tractors.size() + trailers.size()));

    // --- The pedals with the engine off ---
    std::printf("\nEngine off: no drive either way\n");
    {
        Yard yard;
        Car* car = yard.cars->spawn(0, 1, {0.0f, 0.05f, 0.0f}, 0.0f);
        DriverInput in;
        for (int i = 0; i < 60; ++i)
            yard.step(car, in);
        in.brake = 1.0f;
        in.noPower = true;
        for (int i = 0; i < 60 * 4; ++i)
            yard.step(car, in);
        check(std::abs(car->vehicle->state().forwardSpeed) < 0.2f, "the brake key holds a car with its engine off still (m/s)",
              car->vehicle->state().forwardSpeed);
        in = {};
        in.throttle = 1.0f;
        in.noPower = true;
        for (int i = 0; i < 60 * 3; ++i)
            yard.step(car, in);
        check(std::abs(car->vehicle->state().forwardSpeed) < 0.2f, "and the throttle doesn't move it either (m/s)",
              car->vehicle->state().forwardSpeed);
        in = {};
        in.brake = 1.0f; // the engine running: the brake key backs up, as always
        car->controls.setRunning(true);
        for (int i = 0; i < 60 * 3; ++i)
            yard.step(car, in);
        check(car->vehicle->state().forwardSpeed < -1.0f, "with it running, the brake key backs up (m/s)", car->vehicle->state().forwardSpeed);
    }

    // --- Real pull and top speed: bobtail and at 80,000 lb ---
    std::printf("\nTractors on their own and loaded\n");
    for (size_t t : tractors) {
        if (only && named(t).find(only) == std::string::npos)
            continue;
        for (int loaded = 0; loaded < 2; ++loaded) {
            Yard yard;
            Car* tractor = loaded ? yard.cars->spawnRig(int(t), int(trailers[0]), 1, {-2800.0f, 0.05f, 0.0f}, 1.5707963f)
                                  : yard.cars->spawn(int(t), 1, {-2800.0f, 0.05f, 0.0f}, 1.5707963f);
            tractor->controls.setRunning(true);
            DriverInput in;
            for (int i = 0; i < 60; ++i)
                yard.step(tractor, in);
            in.throttle = 1.0f;
            float to80 = -1.0f, top = 0.0f;
            for (int i = 0; i < 60 * 90; ++i) {
                yard.step(tractor, in);
                const float kmh = tractor->vehicle->state().forwardSpeed * 3.6f;
                top = std::max(top, kmh);
                if (to80 < 0.0f && kmh >= 80.0f)
                    to80 = float(i) * kStep;
            }
            const std::string name = named(t) + (loaded ? " + " + named(trailers[0]) : " bobtail");
            std::printf("    %s: 0-80 km/h %.1f s, %.0f km/h after 90 s\n", name.c_str(), double(to80), double(top));
            // A 500 hp, 1,850 lb-ft truck: bobtail it gets to 80 in well under half a minute; loaded to 80,000 lb
            // it takes about a minute on the flat, and both run at the fleet governor (100-115 km/h).
            check(to80 > 0.0f && to80 < (loaded ? 75.0f : 30.0f), name + ": 0-80 km/h (s)", to80);
            check(top > (loaded ? 95.0f : 100.0f) && top < 118.0f, name + ": cruises at the governor (km/h)", top);
        }
    }

    // --- Every tractor under every trailer ---
    std::printf("\nBacking under and pulling away\n");
    for (size_t r : trailers)
        for (size_t t : tractors) {
            const std::string name = named(t) + " + " + named(r);
            if (only && name.find(only) == std::string::npos)
                continue;
            std::printf("%s\n", name.c_str());
            Yard yard;
            const CarModelData& tm = md[t];
            const CarModelData& rm = md[r];
            // The trailer standing on its legs, nose +z; the tractor lined up in front, its plate 5 m short of the kingpin.
            Car* trailer = yard.cars->spawn(int(r), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
            const float plateAt = rm.coupling.z + 5.0f;
            Car* tractor = yard.cars->spawn(int(t), 2, {0.0f, 0.05f, plateAt - tm.coupling.z}, 0.0f);
            tractor->controls.setRunning(true);
            DriverInput in;
            for (int i = 0; i < 90; ++i)
                yard.step(tractor, in);
            const float kingpinY = worldPoint(*trailer, rm.coupling).y;
            const float plateY = worldPoint(*tractor, tm.coupling).y;
            std::printf("    standing: kingpin plate %.3f m up, fifth wheel %.3f m (gear down %d)\n", double(kingpinY), double(plateY),
                        int(trailer->vehicle->landingGearDown()));
            check(kingpinY - plateY > -0.05f && kingpinY - plateY < 0.2f,
                  name + ": standing, the kingpin waits at the fifth wheel's height or a little over (m)", kingpinY - plateY);
            // Back up slowly, straight, until the jaws lock (or 30 s).
            bool coupled = false;
            float worstTilt = 0.0f;
            for (int i = 0; i < 60 * 30 && !coupled; ++i) {
                in = {};
                in.brake = tractor->vehicle->state().forwardSpeed < -1.2f ? 0.0f : 0.35f;
                yard.step(tractor, in);
                coupled = tractor->hitch && tractor->hitch->coupled() && yard.cars->coupledTo(*tractor) == trailer;
                const glm::vec3 up = trailer->current.rotation * glm::vec3(0, 1, 0);
                worstTilt = std::max(worstTilt, glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))));
            }
            check(coupled, name + ": backed under, the kingpin locks in the fifth wheel", coupled ? 1.0 : 0.0);
            check(worstTilt < 4.0f, name + ": the trailer isn't shoved or lifted backing under (degrees)", worstTilt);
            if (!coupled)
                continue;
            // Settle, then pull away for 25 s.
            in = {};
            for (int i = 0; i < 60 * 3; ++i)
                yard.step(tractor, in);
            check(!trailer->vehicle->landingGearDown(), name + ": the landing gear winds up", trailer->vehicle->landingGearDown() ? 1.0 : 0.0);
            const glm::vec3 from = trailer->current.position;
            in.throttle = 0.7f;
            for (int i = 0; i < 60 * 25; ++i)
                yard.step(tractor, in);
            const float moved = glm::length(trailer->current.position - from);
            const float gap = glm::length(worldPoint(*tractor, tm.coupling) - worldPoint(*trailer, rm.coupling));
            const float noseOff = worldPoint(*trailer, rm.coupling).y - worldPoint(*tractor, tm.coupling).y;
            std::printf("    pulled %.0f m at %.0f km/h, kingpin %.3f m off the plate (%.3f up)\n", double(moved),
                        double(tractor->vehicle->state().forwardSpeed * 3.6f), double(gap), double(noseOff));
            check(moved > 40.0f, name + ": the trailer comes along (m in 25 s)", moved);
            check(std::abs(noseOff) < 0.15f, name + ": its nose rides on the plate (m off)", noseOff);
            check(gap < 0.12f, name + ": the kingpin sits in the plate's jaws (m off its middle)", gap);
            check(trailer->vehicle->state().wheelsOnGround == 4, name + ": on all its wheels", trailer->vehicle->state().wheelsOnGround);
        }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
