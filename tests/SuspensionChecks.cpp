// Suspension and drivetrain that behave like a real car's (vvslov 01-02: "real bouncing with bumps, the drivetrain
// turning with how fast the car is moving"). A plain car (VehicleSettings as they come) on a flat floor:
//  - let go a few centimetres above its ride height, the body swings through it on its springs and the dampers
//    settle it (it neither stops dead nor keeps going), at about the springs' own frequency;
//  - driven off a step at speed, its wheels have weight (VehicleSettings::wheelHop): they leave the road for a
//    moment and come back down onto it, where weightless ones were on the lower road the very next step;
//  - the wheels turn at the speed the car goes (WheelState::spinRate = speed / radius), which is what the game's
//    prop shafts and half shafts turn with (Cars.cpp stepWork).
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace redline::physics;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A floor, and far out along +Z a plateau `ledge` metres high that ends at z = 200 (the road steps down there).
struct Ground {
    PhysicsWorld world;
    explicit Ground(float ledge)
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(2000, 1, 2000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        if (ledge > 0.0f) {
            JPH::RefConst<JPH::Shape> top = new JPH::BoxShape(JPH::Vec3(20, ledge * 0.5f, 200));
            world.addStatic(top.GetPtr(), {0, ledge * 0.5f, 0});
        }
    }
};

// How long (s) the front wheels were off the road after the car went over the step, driven at `speed` on top.
float airborneOffStep(bool hop, float ledge, float speed, float& landedBy)
{
    Ground g(ledge);
    VehicleSettings s;
    s.wheelHop = hop;
    Vehicle car(g.world, s, {0, ledge + 0.05f, 150}, glm::quat(1, 0, 0, 0));
    for (int k = 0; k < 90; ++k) {
        car.park();
        g.world.step(kStep);
        car.afterPhysics();
    }
    DriverInput in;
    float air = 0.0f;
    landedBy = 0.0f;
    bool over = false;
    for (int k = 0; k < 60 * 8; ++k) {
        // Held at the speed asked for (a cruise control: throttle on below it, nothing above).
        in.throttle = car.state().forwardSpeed < speed ? 1.0f : 0.0f;
        car.drive(in, kStep);
        // (the body pushed along at the speed: the check is about the wheels, not the engine)
        g.world.bodies().SetLinearVelocity(car.body(), JPH::Vec3(0, g.world.bodies().GetLinearVelocity(car.body()).GetY(), std::max(speed, car.state().forwardSpeed)));
        g.world.step(kStep);
        car.afterPhysics();
        const auto& w = car.wheels();
        const float zf = w[0].position.z;
        if (!over && zf > 200.3f)
            over = true;
        if (over && zf < 200.0f + speed * 1.0f) {
            if (!w[0].onGround || !w[1].onGround)
                air += kStep;
            else if (air > 0.0f && landedBy == 0.0f)
                landedBy = (zf - 200.0f) / speed;
        }
        if (zf > 200.0f + speed * 1.2f)
            break;
    }
    return air;
}

} // namespace

int main()
{
    std::printf("Suspension and drivetrain checks\n");
    // 1. The bounce: dropped from 6 cm above its ride height onto a flat floor.
    {
        Ground g(0.0f);
        VehicleSettings s;
        Vehicle car(g.world, s, {0, 0.05f, 0}, glm::quat(1, 0, 0, 0));
        for (int k = 0; k < 180; ++k) {
            car.park();
            g.world.step(kStep);
            car.afterPhysics();
        }
        const float rest = car.state().position.y;
        car.teleport({0, rest + 0.06f, 0}, glm::quat(1, 0, 0, 0));
        std::vector<float> y;
        for (int k = 0; k < 60 * 4; ++k) {
            car.park();
            g.world.step(kStep);
            car.afterPhysics();
            y.push_back(car.state().position.y - rest);
        }
        if (std::getenv("REDLINE_TRACE"))
            for (size_t k = 0; k < y.size(); k += 3)
                std::printf("    %.2f s  %+.1f mm  susp %.2f %.2f ground %d\n", double(float(k) * kStep), double(y[k] * 1000), 0.0, 0.0, 0);
        // Its lowest point (the springs squeezed), then the first rise back above rest (the rebound) and when.
        size_t low = 0;
        for (size_t k = 0; k < y.size() / 2; ++k)
            if (y[k] < y[low])
                low = k;
        size_t high = low;
        for (size_t k = low; k < y.size() && k < low + 60; ++k)
            if (y[k] > y[high])
                high = k;
        const float squeeze = -y[low], rebound = y[high];
        float late = 0.0f;
        for (size_t k = y.size() - 60; k < y.size(); ++k)
            late = std::max(late, std::abs(y[k]));
        std::printf("  dropped 6 cm: down %.1f mm, back up %.1f mm after %.2f s, left after 3 s %.1f mm\n", double(squeeze * 1000), double(rebound * 1000),
                    double(float(high - low) * kStep), double(late * 1000));
        // Let go 6 cm above its ride height, a car damped at ~0.4 of critical swings through it by a fifth or so of
        // that (dead: nothing; undamped: all 6 cm), and comes back up above it again, by less.
        check(squeeze > 0.06f * 0.08f && squeeze < 0.06f * 0.45f, "let go 6 cm high, it swings down through its ride height by a share of that (damped, not dead)", double(squeeze / 0.06f));
        check(rebound > 0.0002f && rebound < squeeze * 0.8f, "and back up above it, less far", double(rebound / std::max(squeeze, 1e-4f)));
        const float half = float(high - low) * kStep, expect = 0.5f / s.frontSpringHz;
        check(half > expect * 0.5f && half < expect * 1.8f, "down to up in about half a bounce of its springs", double(half));
        check(late < 0.003f, "settled within 3 s", double(late));
    }
    // 2. Off a 7 cm step at 90 km/h: wheels with weight leave the road for a moment; weightless ones never do.
    {
        float landedHop = 0.0f, landedNone = 0.0f;
        const float hop = airborneOffStep(true, 0.07f, 25.0f, landedHop);
        const float none = airborneOffStep(false, 0.07f, 25.0f, landedNone);
        std::printf("  off a 7 cm step at 90 km/h: front wheels off the road %.3f s (weightless wheels %.3f s)\n", double(hop), double(none));
        check(hop >= 2 * kStep, "with their own weight the front wheels leave the road off the step", double(hop));
        check(hop > none, "longer in the air than weightless wheels", double(hop - none));
        check(hop < 0.35f, "and back on the road within a third of a second", double(hop));
    }
    // 3. The wheels (and so the shafts geared to them) turn at the speed the car goes.
    {
        Ground g(0.0f);
        VehicleSettings s;
        Vehicle car(g.world, s, {0, 0.05f, 0}, glm::quat(1, 0, 0, 0));
        DriverInput in;
        in.throttle = 0.6f;
        for (int k = 0; k < 60 * 6; ++k) {
            car.drive(in, kStep);
            g.world.step(kStep);
            car.afterPhysics();
        }
        in.throttle = 0.0f;
        for (int k = 0; k < 20; ++k) { // (coasting: no wheelspin)
            car.drive(in, kStep);
            g.world.step(kStep);
            car.afterPhysics();
        }
        const float v = car.state().forwardSpeed;
        const float rolled = v / s.wheelRadius;
        float worst = 0.0f;
        for (const auto& w : car.wheels())
            worst = std::max(worst, std::abs(w.spinRate - rolled) / std::max(rolled, 1.0f));
        std::printf("  at %.1f km/h: wheels %.1f rad/s, rolling says %.1f (prop shaft %.0f rpm at final drive %.2f)\n", double(v * 3.6f),
                    double(car.wheels()[2].spinRate), double(rolled), double(car.wheels()[2].spinRate * s.finalDrive * 60 / 6.2832f), double(s.finalDrive));
        check(v > 5.0f, "it drives off", double(v));
        check(worst < 0.06f, "each wheel turns at the car's speed over its radius, forward (within 6%)", double(worst));
    }
    // 4. Up a kerb (the city's sidewalks stand 18 cm): the front wheels ride up into the arches, the nose pitches up
    // and the body bobs, then it settles on top; the suspension shows it (the arms and springs follow the wheels).
    {
        const float kerb = 0.18f;
        Ground g(kerb); // (the ledge covers z -200 .. 200)
        VehicleSettings s;
        Vehicle car(g.world, s, {0, 0.05f, -206.0f}, glm::quat(1, 0, 0, 0));
        for (int k = 0; k < 90; ++k) {
            car.park();
            g.world.step(kStep);
            car.afterPhysics();
        }
        float restSusp = car.wheels()[0].suspension;
        float leastSusp = restSusp, pitch = 0.0f;
        std::vector<float> y;
        DriverInput in;
        for (int k = 0; k < 60 * 6; ++k) {
            in.throttle = car.state().forwardSpeed < 3.5f ? 0.8f : 0.0f; // (a walking-pace climb, 12 km/h)
            car.drive(in, kStep);
            g.world.step(kStep);
            car.afterPhysics();
            leastSusp = std::min(leastSusp, std::min(car.wheels()[0].suspension, car.wheels()[1].suspension));
            const glm::vec3 fwd = car.state().rotation * glm::vec3(0, 0, 1);
            pitch = std::max(pitch, glm::degrees(std::asin(std::clamp(fwd.y, -1.0f, 1.0f))));
            y.push_back(car.state().position.y);
        }
        // (the last second on top: how much the body still moves)
        float lo = 1e9f, hi = -1e9f;
        for (size_t k = y.size() - 60; k < y.size(); ++k)
            lo = std::min(lo, y[k]), hi = std::max(hi, y[k]);
        std::printf("  up an 18 cm kerb at 12 km/h: front suspension %.2f at rest, %.2f at most squeezed; nose up %.1f deg; on top %.2f m\n",
                    double(restSusp), double(leastSusp), double(pitch), double(car.wheels()[0].position.y - car.wheels()[0].radius));
        check(car.wheels()[0].position.z > -199.0f && car.wheels()[2].position.z > -199.0f && car.wheels()[2].position.y > kerb,
              "it climbs the kerb, all four wheels up on top", double(car.wheels()[2].position.y));
        check(restSusp - leastSusp > 0.15f, "the front wheels ride up into their arches on the way (a share of their travel)", double(restSusp - leastSusp));
        check(pitch > 2.0f, "and the nose pitches up over it (degrees)", double(pitch));
        check(hi - lo < 0.01f, "settled on top a few seconds later (m of body movement in the last second)", double(hi - lo));
    }
    std::printf("%s (%d failed)\n", g_failures ? "FAILED" : "all passed", g_failures);
    return g_failures ? 1 : 0;
}
