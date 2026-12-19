// Headless driving tests: every car model on a big flat test track, no
// window needed. Measures what a car magazine would (0-100 km/h, top speed,
// braking distance, cornering grip) and checks the numbers are believable,
// that the cars sit on their wheels, handbrake turns slide the back out,
// and that crashes are reported (for dents and sounds).
//
// Run RedlineDrivingChecks; it prints a table and returns non-zero if any
// check failed.

#include "../game/src/CarModels.h"
#include "../game/src/vehicles/Handling.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <fstream>
#include <memory>
#include <sstream>

using namespace redline::physics;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct Track {
    PhysicsWorld world;
    Track()
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(3000, 1, 3000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        // A concrete wall to crash into, far down the +X side.
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(1, 2, 20));
        world.addStatic(wall.GetPtr(), {400, 2, 0});
        // A 15 cm kerb running along Z far down the -X side (its face at x = -199).
        JPH::RefConst<JPH::Shape> kerb = new JPH::BoxShape(JPH::Vec3(1, 0.075f, 80));
        world.addStatic(kerb.GetPtr(), {-200, 0.075f, 0});
    }
};

struct Run {
    std::unique_ptr<Track> track = std::make_unique<Track>();
    std::unique_ptr<Vehicle> car;
    Run(const VehicleSettings& s, const glm::vec3& at = {0, 0.05f, 0}, float yaw = 0.0f)
    {
        car = std::make_unique<Vehicle>(track->world, s, at, glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
    }
    void step(const DriverInput& in)
    {
        car->drive(in, kStep);
        track->world.step(kStep);
        car->afterPhysics();
    }
    void park(int steps)
    {
        for (int i = 0; i < steps; ++i) {
            car->park();
            track->world.step(kStep);
            car->afterPhysics();
        }
    }
    float kmh() const { return car->state().forwardSpeed * 3.6f; }
};

} // namespace

int main()
{
    // REDLINE_CAR=text: only the models whose name contains it.
    const char* only = std::getenv("REDLINE_CAR");
    // The cars as the game has them: built-in values, their tyres, then the handling file.
    std::vector<sandbox::CarModelData> models;
    for (const sandbox::CarDesign& d : sandbox::carCatalogue())
        models.push_back(sandbox::buildCarModel(d));
    sandbox::fitBuiltInTyres(models);
    const std::vector<sandbox::CarModelData> builtIn = models;
    std::string handlingText;
    if (const std::string path = sandbox::handlingPath(); !path.empty()) {
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        handlingText = ss.str();
        std::string report;
        const bool read = sandbox::applyHandling(handlingText, models, &report);
        std::printf("Handling file %s%s\n%s", path.c_str(), read ? "" : " (unreadable)", report.c_str());
        check(read && report.empty(), "the handling file reads with no problems", double(report.size()));
    }
    std::printf("%-26s %8s %8s %8s %9s %8s %8s\n", "car", "0-100 s", "top km/h", "100-0 m", "corner g", "drift deg", "ride cm");
    for (size_t mi = 0; mi < models.size(); ++mi) {
        const sandbox::CarDesign& d = sandbox::carCatalogue()[mi];
        const sandbox::CarModelData& model = models[mi];
        const VehicleSettings& s = model.physics;
        const std::string name = d.make + " " + d.model;
        if (only && name.find(only) == std::string::npos)
            continue;
        // Ambulances, fire engines and the city's trucks: slower, and they don't corner like cars.
        const bool truck = sandbox::heavyLivery(d.livery);

        // Sits on its wheels: body at its design height, wheels inside the arches.
        float ride = 0.0f;
        {
            Run r(s);
            r.park(150);
            ride = r.car->state().position.y;
            const auto& w = r.car->wheels()[0];
            const glm::vec3 local = glm::inverse(r.car->state().rotation) * (w.position - r.car->state().position);
            check(std::abs(ride) < 0.06f, name + ": parked at ride height", ride);
            check(std::abs(local.y - d.wheelRadius) < 0.06f, name + ": wheel sits in its arch", local.y - d.wheelRadius);
            check(r.car->state().wheelsOnGround == 4, name + ": all four wheels down", r.car->state().wheelsOnGround);
        }
        // Full throttle: 0-100 and top speed.
        float zeroTo100 = -1.0f, top = 0.0f;
        {
            Run r(s);
            r.park(60);
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 45; ++i) {
                r.step(in);
                if (zeroTo100 < 0.0f && r.kmh() >= 100.0f)
                    zeroTo100 = float(i) * kStep;
                if (std::getenv("REDLINE_TRACE") && i % 60 == 0)
                    std::printf("    t=%ds %.1f km/h gear %d rpm %.0f wheels %d y %.2f\n", i / 60, double(r.kmh()), r.car->state().gear,
                                double(r.car->state().rpm), r.car->state().wheelsOnGround, double(r.car->state().position.y));
                top = std::max(top, r.kmh());
            }
            if (truck) {
                check(zeroTo100 > 8.0f && zeroTo100 < 45.0f, name + ": 0-100 km/h in a believable time (a truck)", zeroTo100);
                check(top > 100.0f && top < 200.0f, name + ": believable top speed (a truck or van)", top);
            } else {
                check(zeroTo100 > 2.5f && zeroTo100 < 14.0f, name + ": 0-100 km/h in a believable time", zeroTo100);
                check(top > 150.0f && top < 340.0f, name + ": believable top speed", top);
            }
        }
        // Brakes from 100 km/h.
        float stopping = 0.0f;
        {
            Run r(s);
            r.park(30);
            DriverInput in;
            in.throttle = 1.0f;
            while (r.kmh() < 100.0f && r.car->state().position.z < 2000.0f)
                r.step(in);
            const glm::vec3 from = r.car->state().position;
            in = {};
            in.brake = 1.0f;
            for (int i = 0; i < 60 * 10 && r.kmh() > 0.5f; ++i)
                r.step(in);
            stopping = glm::length(r.car->state().position - from);
            check(stopping > 25.0f && stopping < (truck ? 75.0f : 48.0f), name + ": stops from 100 km/h in a real distance", stopping);
        }
        // Steady cornering at ~60 km/h: grip, and it doesn't roll over.
        float cornerG = 0.0f;
        {
            Run r(s);
            r.park(30);
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 60 && r.kmh() < 60.0f; ++i)
                r.step(in);
            in.throttle = 0.35f;
            in.steer = 0.7f;
            int minWheels = 4;
            for (int i = 0; i < 60 * 4; ++i) {
                r.step(in);
                if (i > 60) {
                    const glm::vec3 v = r.car->state().velocity;
                    const glm::vec3 fwd = r.car->state().rotation * glm::vec3(0, 0, 1);
                    (void)fwd;
                    minWheels = std::min(minWheels, r.car->state().wheelsOnGround);
                }
            }
            // Lateral acceleration from the turning circle: v² / r, measured over the last second.
            const glm::vec3 v0 = r.car->state().velocity;
            const glm::vec3 p0 = r.car->state().position;
            for (int i = 0; i < 60; ++i)
                r.step(in);
            const glm::vec3 v1 = r.car->state().velocity;
            const float turned = std::acos(std::clamp(glm::dot(glm::normalize(v0), glm::normalize(v1)), -1.0f, 1.0f));
            const float speed = glm::length(v1);
            cornerG = speed * turned / 9.81f; // a = v * dθ/dt, over 1 s
            (void)p0;
            check(minWheels >= 3, name + ": corners without lifting off", minWheels);
            check(cornerG > (truck ? 0.25f : 0.35f) && cornerG < 1.3f, name + ": cornering grip (g)", cornerG);
        }
        // Handbrake turn at 60 km/h: the back steps out.
        float drift = 0.0f;
        {
            Run r(s);
            r.park(30);
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 60 && r.kmh() < 60.0f; ++i)
                r.step(in);
            const glm::quat start = r.car->state().rotation;
            in = {};
            in.steer = 1.0f;
            in.handbrake = true;
            for (int i = 0; i < 70; ++i)
                r.step(in);
            const glm::vec3 a = start * glm::vec3(0, 0, 1), b = r.car->state().rotation * glm::vec3(0, 0, 1);
            drift = glm::degrees(std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f)));
            if (!truck)
                check(drift > 45.0f, name + ": handbrake turn swings the car round", drift);
            check(r.car->state().wheelsOnGround >= 3, name + ": stays on its wheels in a handbrake turn",
                  r.car->state().wheelsOnGround);
        }
        std::printf("%-26s %8.1f %8.0f %8.1f %9.2f %8.0f %8.1f\n", name.c_str(), double(zeroTo100), double(top),
                    double(stopping), double(cornerG), double(drift), double(ride * 100.0f));
    }

    // Crash into a wall at 60 km/h: the hit is reported, hard enough for dents and a crash sound.
    {
        const sandbox::CarModelData model = sandbox::buildCarModel(sandbox::carCatalogue()[0]);
        Run r(model.physics, {300, 0.05f, 0}, 1.5707963f);
        r.park(30);
        r.track->world.takeImpacts();
        DriverInput in;
        in.throttle = 1.0f;
        float before = 0.0f, worst = 0.0f;
        int hits = 0;
        for (int i = 0; i < 60 * 15 && r.car->state().position.x < 398.0f; ++i) {
            before = r.kmh();
            r.step(in);
            for (const Impact& hit : r.track->world.takeImpacts()) {
                ++hits;
                worst = std::max(worst, hit.speed);
            }
            if (hits > 0 && i > 0)
                break;
        }
        std::printf("Crash: hit the wall at %.0f km/h, %d impact(s), closing speed %.1f m/s\n", double(before), hits,
                    double(worst));
        check(hits > 0 && worst > 8.0f, "crash into a wall is reported", worst);
    }


    // --- Tyres (V1): a bullet lets the air out, a flat run fast shreds, the car ends up on its rim ---
    std::printf("\nTyres and rollovers\n");
    const sandbox::CarModelData sedan = sandbox::buildCarModel(sandbox::carCatalogue()[0]);
    auto rollOf = [](const Vehicle& v) {
        const glm::vec3 up = v.state().rotation * glm::vec3(0, 1, 0);
        return glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f)));
    };
    auto cruise = [](Run& r, float kmh) {
        DriverInput in;
        in.throttle = 1.0f;
        for (int i = 0; i < 60 * 60 && r.kmh() < kmh; ++i)
            r.step(in);
    };
    // Holds a speed with the throttle, steering straight.
    auto hold = [](Run& r, float kmh, float steer = 0.0f) {
        DriverInput in;
        in.steer = steer;
        in.throttle = r.kmh() < kmh ? 1.0f : 0.15f;
        r.step(in);
    };
    {
        Run r(sedan.physics);
        r.park(30);
        cruise(r, 50.0f);
        const glm::vec3 fwd0 = r.car->state().rotation * glm::vec3(0, 0, 1);
        r.car->shootTyre(0); // front left, at 50 km/h: a hole, not a burst
        const bool leaking = r.car->tyre(0).condition == TyreCondition::Leaking;
        float flatAt = -1.0f;
        for (int i = 0; i < 60 * 3; ++i) {
            hold(r, 50.0f);
            if (flatAt < 0.0f && r.car->tyre(0).condition == TyreCondition::Flat)
                flatAt = float(i) / 60.0f;
        }
        const glm::vec3 fwd1 = r.car->state().rotation * glm::vec3(0, 0, 1);
        const glm::vec3 fwd0r = glm::vec3(fwd0.z, 0.0f, -fwd0.x); // fwd0 turned 90 degrees toward the car's left
        const float pull = glm::degrees(std::asin(std::clamp(glm::dot(fwd1, fwd0r), -1.0f, 1.0f)));
        check(leaking, "a bullet at 50 km/h holes the tyre (it leaks, no burst)", leaking ? 1 : 0);
        check(flatAt > 0.8f && flatAt < 3.0f, "the holed tyre is flat within a few seconds (s)", flatAt);
        check(r.car->wheels()[0].radius < sedan.physics.wheelRadius - 0.04f, "the flat corner sits lower (wheel radius m)",
              r.car->wheels()[0].radius);
        check(pull > 1.0f, "steering straight, the car pulls toward the flat front-left (degrees off course)", pull);

        // Keep it at motorway speed on the flat: it heats, shreds, then it's on the rim.
        int sheds = 0, rimDown = 0;
        float rimAt = -1.0f;
        bool sparked = false;
        r.car->takeTyreEvents();
        for (int i = 0; i < 60 * 40 && rimAt < 0.0f; ++i) {
            hold(r, 100.0f);
            for (const TyreEvent& e : r.car->takeTyreEvents()) {
                sheds += e.kind == TyreEventKind::Shed ? 1 : 0;
                rimDown += e.kind == TyreEventKind::RimDown ? 1 : 0;
            }
            if (r.car->tyre(0).condition == TyreCondition::Rim)
                rimAt = float(i) / 60.0f;
        }
        for (int i = 0; i < 30; ++i) {
            hold(r, 100.0f);
            sparked = sparked || r.car->tyre(0).sparking;
        }
        check(rimAt > 3.0f && rimAt < 30.0f, "driven fast on the flat it shreds down to the rim (s)", rimAt);
        check(sheds >= 3 && rimDown == 1, "strips of tread fly off as it shreds", sheds);
        check(sparked, "the bare rim throws sparks", sparked ? 1 : 0);
        check(r.car->wheels()[0].radius < sedan.physics.rimRadius + 0.01f, "on the rim the corner sits on the metal (m)",
              r.car->wheels()[0].radius);
    }
    {
        // Fast, a bullet bursts the tyre: a bang and a tug toward that corner.
        Run r(sedan.physics);
        r.park(30);
        cruise(r, 110.0f);
        r.car->takeTyreEvents();
        const float yaw0 = glm::eulerAngles(r.car->state().rotation).y;
        r.car->shootTyre(3); // rear right
        bool burst = false;
        for (const TyreEvent& e : r.car->takeTyreEvents())
            burst = burst || e.kind == TyreEventKind::Burst;
        float worstYaw = 0.0f;
        for (int i = 0; i < 60; ++i) {
            hold(r, 110.0f);
            worstYaw = std::max(worstYaw, std::abs(glm::degrees(glm::eulerAngles(r.car->state().rotation).y - yaw0)));
        }
        check(burst && r.car->tyre(3).condition == TyreCondition::Flat, "a bullet at 110 km/h bursts the tyre at once", burst ? 1 : 0);
        check(worstYaw > 0.5f && rollOf(*r.car) < 30.0f, "the burst kicks the car off line but it stays on its wheels (yaw degrees)",
              worstYaw);
    }
    {
        // Spike quills: flat, without a bang. Bulletproof run-flats shrug off bullets.
        Run r(sedan.physics);
        r.park(10);
        r.car->deflate(1);
        bool bang = false;
        for (const TyreEvent& e : r.car->takeTyreEvents())
            bang = bang || e.kind == TyreEventKind::Burst;
        check(r.car->flat(1) && !bang, "spike strips let a tyre down without a bang", r.car->flat(1) ? 1 : 0);
        r.car->setBulletproofTyres(true);
        r.car->shootTyre(0);
        check(!r.car->flat(0) && r.car->tyre(0).condition == TyreCondition::Inflated, "bulletproof tyres ignore bullets", 1);
    }
    // Tripped rollovers: sliding sideways into a kerb. Slow, it bumps; fast, over it goes.
    auto slideIntoKerb = [&](float kmh) {
        Run r(sedan.physics, {-195.5f, 0.05f, 0.0f}, 0.0f); // facing +Z, its left side toward the kerb at x = -199
        r.park(40);
        r.track->world.bodies().SetLinearVelocity(r.car->body(), JPH::Vec3(-kmh / 3.6f, 0.0f, 0.0f));
        float worst = 0.0f;
        int trips = 0;
        for (int i = 0; i < 60 * 4; ++i) {
            r.step(DriverInput{});
            worst = std::max(worst, rollOf(*r.car));
            for (const TyreEvent& e : r.car->takeTyreEvents())
                trips += e.kind == TyreEventKind::KerbTrip ? 1 : 0;
        }
        return std::make_pair(worst, trips);
    };
    {
        const auto slow = slideIntoKerb(12.0f);
        const auto fast = slideIntoKerb(55.0f);
        check(slow.first < 35.0f, "sliding sideways into a kerb at 12 km/h it stays upright (worst roll, degrees)", slow.first);
        check(fast.second > 0 && fast.first > 90.0f, "sliding sideways into a kerb at 55 km/h trips it into a roll (worst roll, degrees)",
              fast.first);
    }
    {
        // Untripped: a hard turn on flat road at speed slides; it doesn't roll.
        Run r(sedan.physics);
        r.park(30);
        cruise(r, 100.0f);
        float worst = 0.0f;
        for (int i = 0; i < 60 * 3; ++i) {
            hold(r, 100.0f, -1.0f);
            worst = std::max(worst, rollOf(*r.car));
        }
        check(worst < 20.0f, "a car flung into a hard turn on flat road slides rather than rolls (worst roll, degrees)", worst);
        // The same turn on a bare front rim: the rim's edge digs in and leans the car over far more.
        Run rim(sedan.physics);
        rim.park(30);
        cruise(rim, 100.0f);
        rim.car->puncture(1); // front right: the outside wheel of a left turn
        for (int i = 0; i < 60 * 40 && rim.car->tyre(1).condition != TyreCondition::Rim; ++i)
            hold(rim, 100.0f);
        float rimWorst = 0.0f;
        int digging = 0;
        cruise(rim, 90.0f);
        for (int i = 0; i < 60 * 3; ++i) {
            hold(rim, 100.0f, -1.0f);
            rimWorst = std::max(rimWorst, rollOf(*rim.car));
            digging += rim.car->tyre(1).digging ? 1 : 0;
        }
        std::printf("  hard turn at 100 km/h: worst roll %.1f deg on good tyres, %.1f deg on a bare rim (%d steps digging)\n",
                    double(worst), double(rimWorst), digging);
        check(digging > 0 && rimWorst > worst + 3.0f, "on a bare rim the hard turn digs the rim in and leans the car over further",
              rimWorst);
    }

    // The handling file: writing the built-in values and reading them back changes nothing.
    {
        std::vector<sandbox::CarModelData> copy = builtIn;
        std::string report;
        const bool read = sandbox::applyHandling(sandbox::writeHandling(builtIn), copy, &report);
        int differences = 0;
        for (size_t i = 0; i < copy.size(); ++i) {
            const VehicleSettings &a = copy[i].physics, &b = builtIn[i].physics;
            differences += std::abs(a.engineTorque - b.engineTorque) > 1e-3f || std::abs(a.mass - b.mass) > 1e-2f ||
                           a.gearRatios != b.gearRatios || std::abs(a.finalDrive - b.finalDrive) > 1e-4f ||
                           std::abs(a.frontSpringHz - b.frontSpringHz) > 1e-4f || a.drive != b.drive ||
                           a.lateralGrip != b.lateralGrip || a.longitudinalGrip != b.longitudinalGrip ||
                           copy[i].tyre != builtIn[i].tyre;
        }
        check(read && report.empty() && differences == 0, "handling file round trip keeps every car the same", differences);
        // Mistakes are reported, not fatal; good lines still apply.
        std::vector<sandbox::CarModelData> bad = builtIn;
        const std::string first = "[car " + sandbox::carCatalogue()[0].make + " " + sandbox::carCatalogue()[0].model + "]";
        sandbox::applyHandling(first + "\nengine_torque = 999\nwheels = 6\nmass = heavy\ntyre = slicks\n[car Nope]\n", bad, &report);
        int lines = 0;
        for (char c : report)
            lines += c == '\n';
        check(lines == 4 && bad[0].physics.engineTorque == 999.0f, "handling file mistakes are reported (4) and good lines kept",
              lines);
    }

    // Retuning a live car: with a third of the torque it pulls far less (full torque spins the front tyres).
    {
        auto pull = [&](float torqueScale) {
            sandbox::CarModelData m = builtIn[0];
            Run r(m.physics);
            r.park(60);
            VehicleSettings s = m.physics;
            s.engineTorque *= torqueScale;
            r.car->retune(s);
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 120; ++i)
                r.step(in);
            return r.kmh();
        };
        const float normal = pull(1.0f), weaker = pull(0.33f);
        std::printf("Retune: %.1f km/h after 2 s as built, %.1f km/h with a third of the torque\n", double(normal), double(weaker));
        check(normal > weaker * 1.25f, "retune: less engine torque on a live car accelerates more slowly", normal - weaker);
    }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
