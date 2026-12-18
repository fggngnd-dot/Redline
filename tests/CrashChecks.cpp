// Soft-body crash tests: every car model into a concrete wall, a lamp post,
// another car and onto its roof, with numbers a crash-test lab would look at:
// how far the front folds, whether the cabin holds, what happens to the
// engine, the wheels, the doors and the hood, and how much it all costs.
//
// Run RedlineCrashChecks; it prints a table and returns non-zero if any
// check failed. REDLINE_CAR=text runs only the models whose name contains it.

#include "../game/src/CarModels.h"
#include "../game/src/Cars.h"
#include "../game/src/vehicles/softbody/CrashSystem.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>

using namespace redline::physics;
using namespace sandbox;
using namespace sandbox::softbody;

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
    static std::vector<CarModelData> all = [] {
        std::vector<CarModelData> m;
        for (const CarDesign& d : carCatalogue())
            m.push_back(buildCarModel(d));
        return m;
    }();
    return all;
}

// A flat test site with a concrete wall (its face at x = 0, facing -X) and a lamp post.
struct Site {
    PhysicsWorld world;
    std::unique_ptr<CarSystem> cars;
    Site()
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(500, 1, 500));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(1, 2, 20));
        world.addStatic(wall.GetPtr(), {1, 2, 0});
        JPH::RefConst<JPH::Shape> post = new JPH::BoxShape(JPH::Vec3(0.09f, 4, 0.09f));
        world.addStatic(post.GetPtr(), {-100, 4, 0});
        cars = std::make_unique<CarSystem>(world, models());
    }
    void step(Car* driven)
    {
        cars->beforePhysics(driven, DriverInput{}, kStep);
        world.step(kStep);
        cars->afterPhysics(kStep);
    }
    void steps(Car* driven, int n)
    {
        for (int i = 0; i < n; ++i)
            step(driven);
    }
    void launch(Car* car, const glm::vec3& velocity)
    {
        world.bodies().SetLinearVelocity(car->vehicle->body(), toJolt(velocity));
    }
    ~Site()
    {
        cars->clear();
    }
};

// Mean movement of a ring's nodes along z (the nose is the last ring).
float noseCrush(const CarCrash& c)
{
    const CarStructure& st = c.structure();
    const auto& v = c.view();
    float z = 0.0f;
    int n = 0;
    for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
        const Node& node = st.lattice.nodes[i];
        if (node.part >= 0 || node.rest.z < st.zNose - 0.2f)
            continue;
        z += node.rest.z - v.pos[i].z;
        ++n;
    }
    return n ? z / float(n) : 0.0f;
}

// How far the cabin floor moved out of its shape.
float cabinDistortion(const CarCrash& c)
{
    const CarStructure& st = c.structure();
    float worst = 0.0f;
    for (uint16_t i : st.core)
        worst = std::max(worst, glm::length(c.view().pos[i] - st.lattice.nodes[i].rest));
    return worst;
}

uint64_t hashOf(const CarCrash& c)
{
    uint64_t h = 1469598103934665603ull;
    for (const glm::vec3& p : c.view().pos)
        for (int k = 0; k < 3; ++k) {
            uint32_t bits;
            std::memcpy(&bits, &p[k], 4);
            h = (h ^ bits) * 1099511628211ull;
        }
    return h;
}

int partsIn(const CarCrash& c, PartState s)
{
    int n = 0;
    for (PartState p : c.view().parts)
        n += p == s ? 1 : 0;
    return n;
}

// Into the wall, nose first, at `kmh`. Returns the car (still in the site).
Car* wallCrash(Site& site, int model, float kmh)
{
    // Facing +X (yaw 90 degrees), nose ~2 m from the wall.
    const float half = carCatalogue()[size_t(model)].length * 0.5f;
    Car* car = site.cars->spawn(model, 1, {-2.0f - half, 0.05f, 0.0f}, 1.5707963f);
    site.steps(car, 20);
    site.launch(car, {kmh / 3.6f, 0.0f, 0.0f});
    site.steps(car, 50);
    return car;
}

} // namespace

int main()
{
    const char* only = std::getenv("REDLINE_CAR");
    std::printf("%-26s %9s %9s %8s %8s %6s %6s %9s %8s\n", "car (56 km/h wall)", "crush cm", "cabin cm", "engine", "wheels",
                "loose", "off", "job ms", "substeps");
    const auto& cat = carCatalogue();
    for (size_t m = 0; m < cat.size(); ++m) {
        const std::string name = cat[m].make + " " + cat[m].model;
        if (only && name.find(only) == std::string::npos)
            continue;
        Site site;
        Car* car = wallCrash(site, int(m), 56.0f);
        site.cars->finishCrashes();
        if (!car->crash) {
            check(false, name + ": the crash made a soft body", 0);
            continue;
        }
        const CarCrash& c = *car->crash;
        const float crush = noseCrush(c), cabin = cabinDistortion(c);
        if (std::getenv("REDLINE_CRASH_DEBUG"))
            for (size_t i = 0; i < c.structure().lattice.nodes.size(); ++i) {
                const Node& n = c.structure().lattice.nodes[i];
                const glm::vec3 p = c.view().pos[i];
                std::printf("node %3zu part %2d rest (%5.2f %5.2f %5.2f) now (%5.2f %5.2f %5.2f)\n", i, int(n.part), n.rest.x,
                            n.rest.y, n.rest.z, p.x, p.y, p.z);
            }
        int wheelsOn = 0;
        for (int w = 0; w < 4; ++w)
            wheelsOn += car->vehicle->wheelDetached(w) ? 0 : 1;
        std::printf("%-26s %9.1f %9.1f %8.2f %8d %6d %6d %9.2f %8d\n", name.c_str(), double(crush * 100.0f),
                    double(cabin * 100.0f), double(c.engineHealth), wheelsOn, partsIn(c, PartState::Loose),
                    partsIn(c, PartState::Gone), double(c.lastJobMs), c.lastSubsteps);
        const bool heavy = cat[m].livery == Livery::Ambulance || cat[m].livery == Livery::FireEngine;
        if (heavy) {
            check(crush > 0.1f && crush < 1.6f, name + ": 56 km/h into a wall folds the front (heavy truck)", crush);
            check(cabin < 0.3f, name + ": the cab mostly holds", cabin);
        } else {
            check(crush > 0.3f && crush < 0.95f, name + ": 56 km/h into a wall folds the front 30-95 cm", crush);
            check(cabin < 0.12f, name + ": the cabin holds its shape", cabin);
        }
        check(c.engineHealth < 0.95f, name + ": the engine is hurt", c.engineHealth);
        check(car->damage > 0.2f, name + ": the car counts as damaged", car->damage);
    }

    std::printf("\nOther crashes (Toyoyo-class sedan unless said):\n");
    // A nudge: barely a mark.
    {
        Site site;
        Car* car = wallCrash(site, 0, 14.0f);
        site.cars->finishCrashes();
        const float crush = car->crash ? noseCrush(*car->crash) : 0.0f;
        check(crush < 0.08f, "14 km/h into a wall: a few cm at most", crush);
        check(!car->crash || partsIn(*car->crash, PartState::Gone) == 0, "14 km/h: nothing falls off", 0);
    }
    // Determinism: the same crash twice gives the same lattice, bit for bit.
    {
        uint64_t h[2];
        for (int k = 0; k < 2; ++k) {
            Site site;
            Car* car = wallCrash(site, 0, 56.0f);
            site.cars->finishCrashes();
            h[k] = car->crash ? hashOf(*car->crash) : 0;
        }
        check(h[0] == h[1] && h[0] != 0, "the same crash twice: identical result", double(h[0] == h[1]));
    }
    // Motorway speed: the engine dies, it catches fire, the hood pops.
    {
        Site site;
        Car* car = wallCrash(site, 0, 110.0f);
        site.cars->finishCrashes();
        const CarCrash& c = *car->crash;
        const auto ignitions = site.cars->crashes().takeIgnitions();
        std::printf("  110 km/h: crush %.0f cm, cabin %.0f cm, engine %.2f, loose %d, off %d, fire %d\n",
                    double(noseCrush(c) * 100), double(cabinDistortion(c) * 100), double(c.engineHealth),
                    partsIn(c, PartState::Loose), partsIn(c, PartState::Gone), int(ignitions.size()));
        check(c.engineHealth < 0.2f, "110 km/h: the engine is wrecked", c.engineHealth);
        check(car->vehicle->enginePower() < 0.45f, "110 km/h: it has lost most of its power", car->vehicle->enginePower());
        check(!ignitions.empty(), "110 km/h: a wrecked engine catches fire", double(ignitions.size()));
        check(partsIn(c, PartState::Loose) + partsIn(c, PartState::Gone) >= 1, "110 km/h: a panel pops or comes off",
              partsIn(c, PartState::Loose) + partsIn(c, PartState::Gone));
    }
    // Side into a lamp post at 32 km/h (the classic side-pole test): it wraps round the post.
    {
        Site site;
        // Facing +Z, its left side (+X) toward the post at x = -100.
        Car* car = site.cars->spawn(0, 1, {-100.0f - 1.6f, 0.05f, 0.0f}, 0.0f);
        site.steps(car, 20);
        site.launch(car, {32.0f / 3.6f, 0.0f, 0.0f});
        site.steps(car, 50);
        site.cars->finishCrashes();
        float intrusion = 0.0f, far = 0.0f;
        if (car->crash) {
            const CarCrash& c = *car->crash;
            const CarStructure& st = c.structure();
            for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
                const Node& n = st.lattice.nodes[i];
                if (n.part >= 0 || n.rest.x < 0.3f)
                    continue;
                const float in = n.rest.x - c.view().pos[i].x;
                if (std::abs(n.rest.z) < 0.6f)
                    intrusion = std::max(intrusion, in);
                else if (std::abs(n.rest.z) > 1.6f)
                    far = std::max(far, in);
            }
        }
        if (car->crash)
            for (size_t p = 0; p < car->crash->view().parts.size(); ++p)
                std::printf("    %s: %d\n", partName(car->crash->structure().parts[p].kind), int(car->crash->view().parts[p]));
        std::printf("  side pole: intrusion %.0f cm at the post, %.0f cm at the ends\n", double(intrusion * 100), double(far * 100));
        check(intrusion > 0.15f && intrusion < 0.8f, "side pole at 32 km/h: 15-80 cm into the side", intrusion);
        check(far < intrusion * 0.7f, "side pole: deepest at the post (it wraps)", far);
    }
    // Car into car, head on, 50 km/h each.
    {
        Site site;
        Car* a = site.cars->spawn(0, 1, {-40.0f, 0.05f, 20.0f}, 1.5707963f);
        Car* b = site.cars->spawn(3, 2, {-40.0f + 6.5f, 0.05f, 20.0f}, -1.5707963f);
        site.steps(a, 20);
        site.launch(a, {50.0f / 3.6f, 0, 0});
        site.launch(b, {-50.0f / 3.6f, 0, 0});
        site.steps(a, 50);
        site.cars->finishCrashes();
        const float ca = a->crash ? noseCrush(*a->crash) : 0.0f, cb = b->crash ? noseCrush(*b->crash) : 0.0f;
        std::printf("  head-on at 50 + 50 km/h: %s %.0f cm, %s %.0f cm\n", cat[0].model.c_str(), double(ca * 100),
                    cat[3].model.c_str(), double(cb * 100));
        check(ca > 0.25f && cb > 0.15f, "head-on: both fronts fold", std::min(ca, cb));
    }
    // Upside down from 1.6 m: the roof caves in.
    {
        Site site;
        Car* car = site.cars->spawn(0, 1, {-200.0f, 1.6f + cat[0].roofHeight, 0.0f}, 0.0f);
        car->vehicle->teleport({-200.0f, 1.6f + cat[0].roofHeight, 0.0f}, glm::angleAxis(3.14159265f, glm::vec3(0, 0, 1)));
        site.steps(car, 90);
        site.cars->finishCrashes();
        float roof = 0.0f;
        if (car->crash) {
            const CarCrash& c = *car->crash;
            const CarStructure& st = c.structure();
            for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
                const Node& n = st.lattice.nodes[i];
                if (n.part < 0 && n.rest.y > cat[0].roofHeight - 0.15f)
                    roof = std::max(roof, n.rest.y - c.view().pos[i].y);
            }
        }
        std::printf("  dropped on its roof from 1.6 m: roof down %.0f cm\n", double(roof * 100));
        check(roof > 0.04f && roof < 0.5f, "roof landing: the roof is crushed, not flattened", roof);
    }
    // Clipping a front wheel at 70 km/h: the wheel is knocked out of line or torn off, and the car pulls.
    {
        Site site;
        const float half = cat[0].length * 0.5f;
        // Offset so only the left front corner meets the wall's end (the wall spans z = -20..20).
        Car* car = site.cars->spawn(0, 1, {-2.5f - half, 0.05f, 20.0f + 0.55f}, 1.5707963f);
        site.steps(car, 20);
        site.launch(car, {70.0f / 3.6f, 0, 0});
        site.steps(car, 60);
        site.cars->finishCrashes();
        float worstToe = 0.0f, worstMove = 0.0f;
        int off = 0;
        if (car->crash && std::getenv("REDLINE_CRASH_DEBUG"))
            for (int w = 0; w < 4; ++w) {
                const WheelDef& wd = car->crash->structure().wheels[size_t(w)];
                const auto& n = car->crash->structure().lattice.nodes;
                std::printf("    wheel %d hub rest (%.2f %.2f %.2f) now (%.2f %.2f %.2f) knuckle now (%.2f %.2f %.2f)\n", w,
                            n[wd.hub].rest.x, n[wd.hub].rest.y, n[wd.hub].rest.z, car->crash->view().pos[wd.hub].x,
                            car->crash->view().pos[wd.hub].y, car->crash->view().pos[wd.hub].z,
                            car->crash->view().pos[wd.knuckle].x, car->crash->view().pos[wd.knuckle].y,
                            car->crash->view().pos[wd.knuckle].z);
            }
        if (car->crash)
            for (int w = 0; w < 4; ++w) {
                const WheelDamage& wd = car->crash->view().wheels[size_t(w)];
                off += wd.off ? 1 : 0;
                worstToe = std::max(worstToe, glm::degrees(glm::angle(wd.tilt)));
                worstMove = std::max(worstMove, glm::length(wd.offset));
            }
        std::printf("  front corner at 70 km/h: %d wheel(s) off, worst tilt %.1f deg, worst shift %.0f cm\n", off,
                    double(worstToe), double(worstMove * 100));
        check(off > 0 || worstToe > 2.0f || worstMove > 0.04f, "corner hit: a wheel knocked out of line or off",
              double(off) + worstToe);
        // Drive it straight on: a bent wheel pulls the car.
        // The same drive on an undamaged car, for comparison.
        float baseline = 0.0f;
        {
            Car* fresh = site.cars->spawn(0, 1, {-200.0f, 0.05f, 250.0f}, 1.5707963f);
            DriverInput in;
            in.throttle = 0.5f;
            const float z0 = fresh->current.position.z;
            for (int i = 0; i < 240; ++i) {
                site.cars->beforePhysics(fresh, in, kStep);
                site.world.step(kStep);
                site.cars->afterPhysics(kStep);
            }
            baseline = std::abs(fresh->current.position.z - z0);
            std::printf("  an undamaged car driven straight for 4 s: %.2f m off line\n", double(baseline));
        }
        if (off == 0 && worstToe > 1.0f) {
            car->vehicle->teleport({-200.0f, 0.05f, 150.0f}, glm::angleAxis(1.5707963f, glm::vec3(0, 1, 0)));
            DriverInput in;
            in.throttle = 0.5f;
            site.step(car);
            const float z0 = car->current.position.z;
            for (int i = 0; i < 240; ++i) {
                site.cars->beforePhysics(car, in, kStep);
                site.world.step(kStep);
                site.cars->afterPhysics(kStep);
                if (std::getenv("REDLINE_CRASH_DEBUG") && i % 30 == 0)
                    std::printf("    t %.1f pos (%.1f %.1f %.1f) v (%.1f %.1f %.1f) wheels on ground %d\n", i / 60.0,
                                car->current.position.x, car->current.position.y, car->current.position.z,
                                car->vehicle->state().velocity.x, car->vehicle->state().velocity.y,
                                car->vehicle->state().velocity.z, car->vehicle->state().wheelsOnGround);
            }
            const float drift = std::abs(car->current.position.z - z0);
            std::printf("  driven straight for 4 s afterwards: %.1f m off line\n", double(drift));
            check(drift > baseline + 0.1f, "a bent wheel makes it pull to one side", drift);
        }
    }
    // A loose hood at 100 km/h: the wind flips it up.
    {
        Site site;
        Car* car = wallCrash(site, 0, 70.0f);
        site.cars->finishCrashes();
        CarCrash& c = *car->crash;
        int hood = -1;
        for (size_t p = 0; p < c.structure().parts.size(); ++p)
            if (c.structure().parts[p].kind == PartKind::Hood)
                hood = int(p);
        std::printf("  70 km/h: hood %s\n", c.view().parts[size_t(hood)] == PartState::Shut ? "still shut" :
                                             c.view().parts[size_t(hood)] == PartState::Loose ? "popped" : "off");
        if (c.view().parts[size_t(hood)] == PartState::Loose) {
            car->vehicle->teleport({-300.0f, 0.3f, -200.0f}, glm::angleAxis(0.0f, glm::vec3(0, 1, 0)));
            site.steps(car, 2);
            for (int i = 0; i < 90; ++i) {
                site.launch(car, car->current.rotation * glm::vec3(0, 0, 100.0f / 3.6f));
                site.step(car);
            }
            site.cars->finishCrashes();
            const glm::mat3 r = c.view().partRot[size_t(hood)];
            const float angle = glm::degrees(std::acos(std::clamp(r[1][1], -1.0f, 1.0f)));
            const bool gone = c.view().parts[size_t(hood)] == PartState::Gone;
            std::printf("  ...then 1.5 s at 100 km/h: hood %s, open %.0f deg\n", gone ? "blown off" : "on", double(angle));
            check(gone || angle > 25.0f, "a popped hood flies up at speed", gone ? 90.0 : angle);
        }
    }
    // The car's own fuel tank and engine going up.
    {
        Site site;
        Car* car = site.cars->spawn(0, 1, {-250.0f, 0.05f, 80.0f}, 0.0f);
        site.steps(car, 20);
        site.cars->crashes().blast(*car, car->current.position, 9.0f, 16.0f, true);
        site.steps(car, 30);
        site.cars->finishCrashes();
        const int gone = car->crash ? partsIn(*car->crash, PartState::Gone) : 0;
        std::printf("  exploded: %d panels blown off, %zu pieces on the ground\n", gone, site.cars->crashes().debris().size());
        check(gone >= 3, "an exploding car blows its panels off", gone);
    }
    // Bullets into the tank: it leaks.
    {
        Site site;
        Car* car = site.cars->spawn(0, 1, {-150.0f, 0.05f, -80.0f}, 0.0f);
        site.steps(car, 20);
        const CarStructure& st = site.cars->crashes().structure(0);
        site.cars->bulletHit(*car, st.lattice.nodes[st.tank].rest + glm::vec3(0.2f, 0.0f, 0.0f));
        site.steps(car, 120);
        check(car->crash && car->crash->leaking() && !car->crash->puddles.empty(), "a shot tank leaks fuel onto the road",
              car->crash ? double(car->crash->puddles.size()) : 0.0);
    }
    // Cost: twenty cars crashing in the same step, and a step with loose panels swinging.
    {
        Site site;
        std::vector<Car*> cars;
        for (int i = 0; i < 20; ++i) {
            Car* c = site.cars->spawn(i % int(cat.size()), uint32_t(i), {-12.0f - cat[size_t(i % int(cat.size()))].length,
                                                                         0.05f, -19.0f + float(i) * 1.95f}, 1.5707963f);
            c->aiDriving = true; // coasting, no handbrake
            cars.push_back(c);
        }
        site.steps(nullptr, 20);
        for (Car* c : cars)
            site.launch(c, {60.0f / 3.6f, 0, 0});
        float worstStep = 0.0f, sum = 0.0f;
        int crashedSteps = 0;
        double mainMs = 0.0;
        for (int i = 0; i < 90; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            site.step(nullptr);
            mainMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const float w = site.cars->crashes().lastStepWorkMs();
            worstStep = std::max(worstStep, w);
            if (w > 0.0f) {
                sum += w;
                ++crashedSteps;
            }
        }
        std::printf("  20 cars into the wall at 60 km/h: %d crashes solved, worst step %.1f ms of worker time, %.1f ms total;\n"
                    "  whole step (physics + crash jobs, %d worker threads) averaged %.2f ms\n",
                    site.cars->crashes().crashesSolved(), double(worstStep), double(sum),
                    WorkerPool::shared().threads(), mainMs / 90.0);
        check(site.cars->crashes().crashesSolved() >= 20, "every car's crash was solved", site.cars->crashes().crashesSolved());
    }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
