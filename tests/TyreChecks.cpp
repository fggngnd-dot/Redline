// Every tyre a real tyre that carries weight (vvslov's 01-02 crash list): a semi's tandem drive axles and its trailer's
// tandem, with twin tyres on each end, each one shootable on its own; a tandem's axles sharing the load; a tyre pushed
// far past what it's rated for heating up and bursting, and an everyday car driven hard never doing so.
//
// Run RedlineTyreChecks; it returns non-zero if any check failed. REDLINE_CAR=text tries only the tractors whose name
// contains it.

#include "../game/src/CarModels.h"
#include "../game/src/Cars.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

struct Yard {
    PhysicsWorld world;
    std::unique_ptr<CarSystem> cars;
    explicit Yard(const std::vector<CarModelData>& from = models())
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(3000, 1, 3000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        cars = std::make_unique<CarSystem>(world, from);
    }
    ~Yard() { cars->clear(); }
    void step(Car* driven, const DriverInput& in)
    {
        cars->beforePhysics(driven, in, kStep);
        world.step(kStep);
        cars->afterPhysics(kStep);
    }
};

int tyresOf(const Vehicle& v)
{
    int n = 0;
    for (int i = 0; i < v.wheelCount(); ++i)
        n += v.dualWheel(i) ? 2 : 1;
    return n;
}

bool anyBurst(const Vehicle& v)
{
    for (int i = 0; i < v.wheelCount(); ++i)
        for (int inner = 0; inner < (v.dualWheel(i) ? 2 : 1); ++inner)
            if (v.tyre(i, inner != 0).condition != TyreCondition::Inflated)
                return true;
    return false;
}

} // namespace

int main()
{
    const char* only = std::getenv("REDLINE_CAR");
    const auto& cat = carCatalogue();
    const auto& md = models();
    auto named = [&](size_t m) { return cat[m].make + " " + cat[m].model; };
    std::vector<size_t> tractors, trailers;
    for (size_t m = 0; m < cat.size(); ++m) {
        if (cat[m].slug == "reserved" || md[m].coupling.z == 0.0f || cat[m].hidden || md[m].drawbar || md[m].hitch)
            continue;
        (md[m].physics.trailer ? trailers : tractors).push_back(m);
    }
    std::printf("%zu tractors, %zu trailers\n", tractors.size(), trailers.size());
    check(!tractors.empty() && !trailers.empty(), "there are tractors and trailers", double(tractors.size() + trailers.size()));

    // --- An everyday car: four single tyres, and cornering as hard as it can never bursts one ---
    std::printf("\nAn everyday car\n");
    {
        Yard yard;
        Car* car = yard.cars->spawn(0, 1, {0.0f, 0.05f, 0.0f}, 0.0f);
        car->controls.setRunning(true);
        const Vehicle& v = *car->vehicle;
        check(v.wheelCount() == 4 && tyresOf(v) == 4, named(0) + ": four wheels, four tyres", double(tyresOf(v)));
        DriverInput in;
        in.throttle = 1.0f;
        for (int i = 0; i < 60 * 8 && v.state().forwardSpeed < 90.0f / 3.6f; ++i)
            yard.step(car, in);
        in.steer = 1.0f;
        in.throttle = 0.6f;
        for (int i = 0; i < 60 * 10; ++i)
            yard.step(car, in);
        check(!anyBurst(v), named(0) + ": ten seconds on full lock from 90 km/h bursts no tyre", anyBurst(v) ? 1.0 : 0.0);
    }

    // --- The same car on tyres rated for a third of what it weighs: they heat up and burst once it's moving ---
    {
        std::vector<CarModelData> under(md.begin(), md.begin() + 1);
        under[0].physics.tyreRatedLoad = under[0].physics.mass / 4.0f / 3.0f;
        Yard yard(under);
        Car* car = yard.cars->spawn(0, 1, {0.0f, 0.05f, 0.0f}, 0.0f);
        car->controls.setRunning(true);
        DriverInput in;
        in.throttle = 0.5f;
        float at = -1.0f;
        for (int i = 0; i < 60 * 30 && at < 0.0f; ++i) {
            yard.step(car, in);
            if (anyBurst(*car->vehicle))
                at = float(i) * kStep;
        }
        check(at > 1.0f && at < 30.0f, named(0) + " on tyres rated for a third of its weight: one bursts once it's rolling (s)", at);
    }

    for (size_t t : tractors) {
        if (only && named(t).find(only) == std::string::npos)
            continue;
        const std::string name = named(t) + " + " + named(trailers[0]);
        std::printf("\n%s\n", name.c_str());
        Yard yard;
        Car* tractor = yard.cars->spawnRig(int(t), int(trailers[0]), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
        Car* trailer = yard.cars->coupledTo(*tractor);
        check(trailer != nullptr, name + ": spawned coupled", trailer ? 1.0 : 0.0);
        if (!trailer)
            continue;
        tractor->controls.setRunning(true);
        DriverInput in;
        for (int i = 0; i < 60 * 3; ++i)
            yard.step(tractor, in);
        const Vehicle& tv = *tractor->vehicle;
        const Vehicle& rv = *trailer->vehicle;
        const int tyres = tyresOf(tv) + tyresOf(rv);
        std::printf("    tractor %d wheels %d tyres, trailer %d wheels %d tyres\n", tv.wheelCount(), tyresOf(tv), rv.wheelCount(),
                    tyresOf(rv));
        // A tandem-drive tractor (6x4, duals on both drive axles) and a tandem trailer with duals: 18 wheels.
        if (md[t].tandemSpread > 0.0f && md[t].duals)
            check(tv.wheelCount() == 6 && tyresOf(tv) == 10, name + ": tractor stands on 10 tyres (6x4, duals)", double(tyresOf(tv)));
        if (md[trailers[0]].duals)
            check(tyres == 18, name + ": an eighteen-wheeler", double(tyres));

        // The tandem's axles share the load: neither carries more than 60% of the pair's.
        for (const Vehicle* v : {&tv, &rv}) {
            if (v->wheelCount() < 6)
                continue;
            for (int side = 0; side < 2; ++side) {
                const float a = v->wheels()[size_t(2 + side)].load, b = v->wheels()[size_t(4 + side)].load;
                const float share = std::max(a, b) / std::max(a + b, 1.0f);
                check(share < 0.6f, name + (v == &tv ? ": tractor" : ": trailer") + " tandem shares the load, " + (side ? "right" : "left") +
                                        " (bigger share)",
                      share);
            }
        }
        // And no tyre of the loaded rig stands past its rating.
        float worst = 0.0f;
        for (const Vehicle* v : {&tv, &rv})
            for (int i = 0; i < v->wheelCount(); ++i)
                worst = std::max(worst, v->wheels()[size_t(i)].load / (v->tyreRating(i) * (v->dualWheel(i) ? 2.0f : 1.0f)));
        check(worst < 1.1f, name + ": standing loaded, no tyre past its rating (load / rating)", worst);

        // One shot through the inner tyre of the trailer's back right pair: that one goes, its partner holds the
        // wheel up (the wheel isn't down), the rest stay up.
        const int back = rv.wheelCount() - 1;
        trailer->vehicle->shootTyre(back, true);
        for (int i = 0; i < 60 * 6; ++i)
            yard.step(tractor, in);
        check(rv.tyre(back, true).condition != TyreCondition::Inflated, name + ": the shot inner tyre went down", 1.0);
        check(!rv.dualWheel(back) || (!rv.flat(back) && rv.tyre(back).condition == TyreCondition::Inflated),
              name + ": its partner still holds the wheel up", rv.flat(back) ? 1.0 : 0.0);
        // Its partner now carries the pair's load alone: more than before.
        const float partner = rv.wheels()[size_t(back)].load / rv.tyreRating(back);
        std::printf("    partner at %.2f of its rating\n", double(partner));

        // Drive off on it: the rig still pulls away and runs straight on 17 tyres.
        in.throttle = 1.0f;
        for (int i = 0; i < 60 * 30; ++i)
            yard.step(tractor, in);
        const float kmh = tv.state().forwardSpeed * 3.6f;
        check(kmh > 40.0f, name + ": pulls away on 17 tyres (km/h after 30 s)", kmh);
        const float drift = std::abs(tractor->current.position.x);
        check(drift < 8.0f, name + ": and runs straight (m off the line)", drift);
    }

    if (g_failures)
        std::printf("\nFAILED: %d check(s) failed\n", g_failures);
    else
        std::printf("\nAll tyre checks passed\n");
    return g_failures ? 1 : 0;
}
