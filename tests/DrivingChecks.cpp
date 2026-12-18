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
        // Ambulances and fire engines are trucks: slower, and they don't corner like cars.
        const bool truck = d.livery == sandbox::Livery::Ambulance || d.livery == sandbox::Livery::FireEngine;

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
