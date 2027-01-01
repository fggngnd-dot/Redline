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
    std::vector<size_t> tractors, trailers, caravans;
    for (size_t m = 0; m < cat.size(); ++m) {
        // (The airport's tug and its power cart couple by a drawbar's pin, not a fifth wheel: not semis.)
        if (cat[m].slug == "reserved" || md[m].coupling.z == 0.0f || cat[m].hidden || md[m].drawbar)
            continue;
        (md[m].hitch ? caravans : md[m].physics.trailer ? trailers : tractors).push_back(m);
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
            const float governed = models()[t].physics.governedSpeed * 3.6f;
            std::printf("    %s: 0-80 km/h %.1f s, %.0f km/h after 90 s (governed at %.0f)\n", name.c_str(), double(to80), double(top),
                        double(governed));
            if (governed >= 100.0f && governed <= 115.0f) {
                // A 500 hp, 1,850 lb-ft fleet truck: bobtail it gets to 80 in well under half a minute; loaded to
                // 80,000 lb it takes about a minute on the flat, and both run at the fleet governor (100-115 km/h).
                check(to80 > 0.0f && to80 < (loaded ? 75.0f : 30.0f), name + ": 0-80 km/h (s)", to80);
                check(top > std::min(loaded ? 95.0f : 100.0f, governed - 3.0f) && top < 118.0f, name + ": cruises at the governor (km/h)", top);
            } else if (governed > 0.0f) {
                // One of its own (a 1939 cab-over, a yard shunter, a show truck): bobtail it runs up to its own governor
                // and no faster; loaded it still pulls 80,000 lb at road speed, or at a yard tractor's own pace.
                if (!loaded)
                    check(top > 0.9f * governed && top < governed + 6.0f, name + ": runs up to its own governor (km/h)", top);
                else
                    check(top > std::min(45.0f, 0.9f * governed) && top < governed + 6.0f, name + ": pulls the full load at road speed (km/h)", top);
            } else {
                check(top > (loaded ? 45.0f : 60.0f), name + ": gets going (km/h, no governor: a 1950s truck tops out ~65)", top);
            }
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
                // (Walking pace, as a driver feathers it: a hot rod's reverse ran it back at 3.5 m/s on the same
                // pedal, past the kingpin before the jaws could close. Over pace, the throttle brakes it.)
                const float v = tractor->vehicle->state().forwardSpeed;
                in.brake = v < -1.0f ? 0.0f : 0.35f;
                in.throttle = v < -1.5f ? 0.4f : 0.0f;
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

    // --- Caravans and campers behind their pickup: on the ball, or the fifth wheel in its bed ---
    std::printf("\nCaravans behind a pickup\n");
    check(!caravans.empty(), "there are caravans to tow", double(caravans.size()));
    for (size_t r : caravans) {
        const int t = towPartner(int(r));
        check(t >= 0, named(r) + ": has a pickup to tow it", t);
        if (t < 0)
            continue;
        const std::string name = named(size_t(t)) + " + " + named(r);
        if (only && name.find(only) == std::string::npos)
            continue;
        std::printf("%s (%s, %.0f kg)\n", name.c_str(), md[r].hitch == 2 ? "fifth wheel" : "ball", double(md[r].physics.mass));
        const CarModelData& tm = md[size_t(t)];
        const CarModelData& rm = md[r];
        const glm::vec3 ball = towPoint(tm, rm);
        {
            const auto& ps = rm.physics;
            float lo = 9.0f;
            for (const glm::vec3& q : ps.hullPoints)
                lo = std::min(lo, q.y);
            std::printf("    caravan: wheelbase %.2f axles at %.2f, wheel %.3f, travel %.2f, springs %.0f/%.0f kg a wheel, com %.2f up %.2f fwd, "
                        "hull floor %.2f, coupler %.2f %.2f, %zu hull points; ball %.2f %.2f\n",
                        double(ps.wheelbase), double(ps.axleCenter), double(ps.wheelRadius), double(ps.suspensionTravel),
                        double(ps.frontWheelLoad), double(ps.rearWheelLoad), double(ps.centerOfMassHeight), double(ps.centerOfMassForward),
                        double(lo), double(rm.coupling.y), double(rm.coupling.z), ps.hullPoints.size(), double(ball.y), double(ball.z));
        }
        {
            // Hitched up at the kerb, standing: both on all their wheels, the pickup's nose not lifted by the weight on its
            // ball (a real one squats 3-6 cm at the back under a caravan's 10-15% on the hitch).
            Yard yard;
            Car* pickup = yard.cars->spawnRig(t, int(r), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
            Car* caravan = pickup ? yard.cars->coupledTo(*pickup) : nullptr;
            check(caravan != nullptr, name + ": spawned hitched up", caravan ? 1.0 : 0.0);
            if (!caravan)
                continue;
            pickup->controls.setRunning(true);
            DriverInput in;
            for (int i = 0; i < 60 * 3; ++i)
                yard.step(pickup, in);
            const glm::vec3 fwd = pickup->current.rotation * glm::vec3(0, 0, 1);
            const float pitch = glm::degrees(std::asin(std::clamp(fwd.y, -1.0f, 1.0f)));
            std::printf("    standing: pickup %d wheels down, nose %.2f deg up; caravan %d wheels down, ball %.3f m off\n",
                        pickup->vehicle->state().wheelsOnGround, double(pitch), caravan->vehicle->state().wheelsOnGround,
                        double(glm::length(worldPoint(*pickup, ball) - worldPoint(*caravan, rm.coupling))));
            check(pickup->vehicle->state().wheelsOnGround == 4, name + ": standing, the pickup is on all four wheels",
                  pickup->vehicle->state().wheelsOnGround);
            check(caravan->vehicle->state().wheelsOnGround == 4, name + ": and the caravan on its own",
                  caravan->vehicle->state().wheelsOnGround);
            check(pitch < 2.5f && pitch > -0.5f, name + ": the pickup squats a little at the back, no more (nose up, degrees)", pitch);
            // Pull away: 0-80 km/h, then brake to a stop, then a full-lock turn at walking pace.
            in.throttle = 1.0f;
            float to80 = -1.0f;
            for (int i = 0; i < 60 * 60 && to80 < 0.0f; ++i) {
                yard.step(pickup, in);
                if (pickup->vehicle->state().forwardSpeed * 3.6f >= 80.0f)
                    to80 = float(i) * kStep;
            }
            std::printf("    0-80 km/h in %.1f s\n", double(to80));
            // (A half-ton pickup with 2-6 t behind it: 15-40 s to 80 on the flat.)
            check(to80 > 0.0f && to80 < 45.0f, name + ": gets to 80 km/h towing it (s)", to80);
            in = {};
            in.brake = 1.0f;
            const glm::vec3 from = pickup->current.position;
            for (int i = 0; i < 60 * 12 && pickup->vehicle->state().forwardSpeed > 0.3f; ++i)
                yard.step(pickup, in);
            const float stop = glm::length(pickup->current.position - from);
            const glm::vec3 rf = caravan->current.rotation * glm::vec3(0, 0, 1), pf = pickup->current.rotation * glm::vec3(0, 0, 1);
            const float bend = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(glm::vec2(rf.x, rf.z)), glm::normalize(glm::vec2(pf.x, pf.z))), -1.0f, 1.0f)));
            std::printf("    stopped from 80 in %.1f m, bent %.1f deg\n", double(stop), double(bend));
            // (With the trailer's own brakes: about 25-45 m from 80 km/h; it stays straight behind.)
            check(stop > 18.0f && stop < 75.0f, name + ": stops from 80 km/h (m)", stop);
            check(bend < 5.0f, name + ": stays straight behind under hard braking (degrees)", bend);
            in = {};
            in.throttle = 0.25f;
            in.steer = 1.0f;
            int fewest = 4;
            float worstRoll = 0.0f;
            for (int i = 0; i < 60 * 15; ++i) {
                in.throttle = pickup->vehicle->state().forwardSpeed * 3.6f > 15.0f ? 0.0f : 0.3f;
                yard.step(pickup, in);
                if (i > 60) {
                    fewest = std::min(fewest, caravan->vehicle->state().wheelsOnGround);
                    const glm::vec3 up = caravan->current.rotation * glm::vec3(0, 1, 0);
                    worstRoll = std::max(worstRoll, glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))));
                }
            }
            const float gap = glm::length(worldPoint(*pickup, ball) - worldPoint(*caravan, rm.coupling));
            std::printf("    full lock at 15 km/h: caravan at least %d wheels down, leaned %.1f deg, coupler %.3f m off the ball\n",
                        fewest, double(worstRoll), double(gap));
            check(fewest == 4, name + ": round a full-lock turn, the caravan keeps its wheels down", fewest);
            check(worstRoll < 6.0f, name + ": and doesn't lean over (degrees)", worstRoll);
            check(gap < 0.1f, name + ": its coupler stays on the ball (m)", gap);
        }
        {
            // Unhitched on its jack, and the pickup backed onto it: the coupler drops onto the ball.
            Yard yard;
            Car* caravan = yard.cars->spawn(int(r), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
            Car* pickup = yard.cars->spawn(t, 2, {0.0f, 0.05f, rm.coupling.z + 4.0f - ball.z}, 0.0f);
            pickup->controls.setRunning(true);
            DriverInput in;
            for (int i = 0; i < 90; ++i)
                yard.step(pickup, in);
            bool coupled = false;
            for (int i = 0; i < 60 * 30 && !coupled; ++i) {
                in = {};
                in.brake = pickup->vehicle->state().forwardSpeed < -1.0f ? 0.0f : 0.3f;
                yard.step(pickup, in);
                coupled = pickup->hitch && pickup->hitch->coupled() && yard.cars->coupledTo(*pickup) == caravan;
            }
            check(coupled, name + ": backed up to it, the coupler goes on the ball", coupled ? 1.0 : 0.0);
        }
    }

    // --- A tug's train of baggage carts: each cart's drawbar on the pin at the tail of the one ahead ---
    std::printf("\nA baggage train\n");
    for (size_t r = 0; r < md.size(); ++r) {
        if (!md[r].drawbar || !md[r].physics.trailer || md[r].train < 2 || cat[r].hidden)
            continue;
        const int t = drawbarPartner(int(r));
        const std::string name = (t >= 0 ? named(size_t(t)) : std::string("?")) + " + " + std::to_string(md[r].train) + " x " + named(r);
        if (only && name.find(only) == std::string::npos)
            continue;
        std::printf("%s\n", name.c_str());
        check(t >= 0, name + ": has a tug to pull it", t);
        if (t < 0)
            continue;
        Yard yard;
        Car* tug = yard.cars->spawnRig(t, int(r), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
        std::vector<Car*> carts;
        for (Car* c = tug ? yard.cars->coupledTo(*tug) : nullptr; c; c = c->towing && c->towing->coupled() ? yard.cars->byId(c->towing->trailer) : nullptr)
            carts.push_back(c);
        check(int(carts.size()) == md[r].train, name + ": spawned with the whole train on", double(carts.size()));
        if (carts.empty())
            continue;
        tug->controls.setRunning(true);
        DriverInput in;
        for (int i = 0; i < 60 * 2; ++i)
            yard.step(tug, in);
        auto worstGap = [&]() {
            float g = 0.0f;
            const Car* ahead = tug;
            for (const Car* c : carts) {
                const CarModelData& am = md[size_t(ahead->model)];
                g = std::max(g, glm::length(worldPoint(*ahead, towPoint(am, md[r])) - worldPoint(*c, md[r].coupling)));
                ahead = c;
            }
            return g;
        };
        int fewest = 4;
        float gap = worstGap(), roll = 0.0f;
        // Pull off to its governed pace in a straight line, then round on full lock at walking pace.
        for (int i = 0; i < 60 * 12; ++i) {
            in = {};
            in.throttle = tug->vehicle->state().forwardSpeed * 3.6f < 14.0f ? 1.0f : 0.1f;
            yard.step(tug, in);
            gap = std::max(gap, worstGap());
        }
        const float straightKmh = carts.back()->vehicle->state().forwardSpeed * 3.6f;
        float bendOut = 0.0f;
        for (const Car* c : carts) {
            const glm::vec3 a = tug->current.rotation * glm::vec3(0, 0, 1), b = c->current.rotation * glm::vec3(0, 0, 1);
            bendOut = std::max(bendOut, glm::degrees(std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f))));
        }
        for (int i = 0; i < 60 * 16; ++i) {
            in = {};
            in.steer = 1.0f;
            in.throttle = tug->vehicle->state().forwardSpeed * 3.6f < 7.0f ? 0.6f : 0.0f;
            yard.step(tug, in);
            gap = std::max(gap, worstGap());
            if (i > 60)
                for (const Car* c : carts) {
                    fewest = std::min(fewest, c->vehicle->state().wheelsOnGround);
                    const glm::vec3 up = c->current.rotation * glm::vec3(0, 1, 0);
                    roll = std::max(roll, glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))));
                }
        }
        bool all = true;
        for (const Car* c : carts)
            all = all && c->hitch && c->hitch->coupled();
        std::printf("    straight: last cart %.1f km/h, worst bend %.1f deg; full lock: %d wheels down at least, leaned %.1f deg; worst pin gap %.3f m\n",
                    double(straightKmh), double(bendOut), fewest, double(roll), double(gap));
        check(straightKmh > 9.0f, name + ": the tug gets the whole train rolling (last cart, km/h)", straightKmh);
        check(bendOut < 4.0f, name + ": straight on, the carts run in line (degrees)", bendOut);
        check(fewest == 4 && roll < 5.0f, name + ": round on full lock every cart keeps its wheels down and stays upright (degrees)", roll);
        check(gap < 0.1f && all, name + ": every drawbar holds on its pin (worst gap, m)", gap);
    }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
