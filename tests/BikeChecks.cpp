// Bikes (fleet F1): every bicycle stands on its wheels; pedalled on the flat
// each settles at the speed a real rider's power gives it (a heavy share bike
// near 24 km/h, a road bike past 30); sprinting is faster; the e-bike's motor
// helps up to its 32 km/h cut-off and no further; a steady turn leans the
// bike to tan(lean) = v^2 / (g r); hard braking stops a town bike at a real
// rate and lifts the rear wheel of a road bike (a stoppie); a bike let go
// rolls on and falls over; one parked on its stand stays put until knocked;
// riding into a wall throws the rider; a BMX hops; every run is the same; and
// the sounds are real recordings that follow the wheels and the pedals.
// Fleet F2: the rental e-scooters are held to the city's 15 mph and need a
// kick before their motors will run; the commuter has its D and sport modes;
// the dual-motor one launches hard without looping; a kick scooter is kicked
// along at a brisk run; riders lean scooters a shallow 10-15 degrees; the
// throttle e-bike tops out at its class 2 cut-off; and the motors whine.
//
// Run RedlineBikeChecks; non-zero exit if any check failed.

#include "bikes/BikeAudio.h"
#include "bikes/BikeMeshes.h"
#include "CarAudio.h"
#include "bikes/BikePacks.h"
#include "bikes/Bikes.h"

#include <redline/Audio.h>

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace sandbox::bikes;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

constexpr float kDt = 1.0f / 60.0f;
constexpr float kPi = 3.14159265f;

struct Yard {
    redline::physics::PhysicsWorld physics;
    BikeSystem bikes{physics};
    Yard()
    {
        // A big flat car park, and a wall across it 200 m north (for the crash check).
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(2000.0f, 1.0f, 2000.0f));
        physics.addStatic(floor.GetPtr(), {0.0f, -1.0f, 0.0f});
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(30.0f, 3.0f, 0.5f));
        physics.addStatic(wall.GetPtr(), {-500.0f, 3.0f, 200.0f});
        physics.optimizeBroadPhase();
    }
    void run(float seconds)
    {
        const int steps = int(seconds / kDt + 0.5f);
        for (int i = 0; i < steps; ++i) {
            bikes.beforePhysics(kDt);
            physics.step(kDt);
            bikes.afterPhysics(kDt);
        }
    }
};

const char* nameOf(int m) { return bikeCatalogue()[size_t(m)].name.c_str(); }

// Ridden, pedalling steadily on the flat: the speed it settles at (km/h).
float steadySpeed(int model, float pedal, bool sprint, float seconds = 50.0f)
{
    Yard y;
    Bike* b = y.bikes.spawn(model, {0.0f, 0.0f, 0.0f}, 0.0f);
    y.bikes.take(*b);
    b->controls.pedal = pedal;
    b->controls.sprint = sprint;
    if (std::getenv("BIKE_DEBUG"))
        for (int i = 0; i < int(seconds); ++i) {
            y.run(1.0f);
            std::printf("    t%d v=%.2f pow=%.0f as=%.0f cad=%.0f gear=%d rear=%d slip=%.2f lean=%.3f\n", i, double(y.bikes.speed(*b)),
                        double(b->power), double(b->assist), double(b->cadence), b->gear, int(b->wheels[1].onGround),
                        double(b->wheels[1].slip), double(b->lean));
        }
    else
        y.run(seconds);
    return y.bikes.speed(*b) * 3.6f;
}

// Flat out from a standstill on the flat (fleet F3): the times to 60 and 100 km/h, the speed it tops out at,
// how many gear changes, the highest the front came up, and whether the rider stayed on.
struct FlatOut {
    float t50 = -1.0f, t60 = -1.0f, t100 = -1.0f, top = 0.0f, maxPitch = 0.0f, rpmAt40 = 0.0f;
    int shifts = 0, limiter = 0;
    bool thrown = false;
};
FlatOut flatOut(int model, float seconds, float shift = 0.0f, bool tuck = true)
{
    Yard y;
    Bike* b = y.bikes.spawn(model, {-900.0f, 0.0f, -1900.0f}, 0.0f);
    y.bikes.take(*b);
    y.run(0.5f);
    (void)y.bikes.takeEvents();
    b->controls.pedal = 1.0f;
    b->controls.shift = shift;
    b->controls.sprint = tuck;
    FlatOut r;
    const bool dbg = std::getenv("BIKE_DEBUG") != nullptr;
    for (int i = 0; i < int(seconds / kDt) && b->current.position.z < 1950.0f; ++i) { // (the car park is 4 km long)
        y.run(kDt);
        const float t = float(i + 1) * kDt, kmh = y.bikes.speed(*b) * 3.6f;
        if (r.t50 < 0.0f && kmh >= 50.0f)
            r.t50 = t;
        if (r.t60 < 0.0f && kmh >= 60.0f)
            r.t60 = t;
        if (r.t100 < 0.0f && kmh >= 100.0f)
            r.t100 = t;
        if (r.rpmAt40 == 0.0f && kmh >= 40.0f)
            r.rpmAt40 = b->rpm;
        r.top = std::max(r.top, kmh);
        r.maxPitch = std::max(r.maxPitch, b->pitch);
        for (const BikeEvent& e : y.bikes.takeEvents()) {
            r.shifts += e.kind == BikeEventKind::Shift ? 1 : 0;
            r.limiter += e.kind == BikeEventKind::Limiter ? 1 : 0;
            r.thrown |= e.kind == BikeEventKind::Thrown;
        }
        if (dbg && i % 30 == 0)
            std::printf("    t%.1f %.1f km/h gear %d rpm %.0f clutch %.2f drive %.0f N pitch %.1f thr %.2f\n", double(t), double(kmh), b->gear + 1,
                        double(b->rpm), double(b->clutch), double(b->drive), double(b->pitch * 57.3f), double(b->throttle));
    }
    return r;
}

} // namespace

int main()
{
    if (const char* m = std::getenv("BIKE_OBJ")) { // write one model's meshes (at rest) as a coloured OBJ (looking at the models)
        const int model = std::atoi(m);
        const sandbox::bikes::BikeMeshes bm = sandbox::bikes::bikeMeshes(model);
        const sandbox::bikes::BikeDesign& d = sandbox::bikes::bikeCatalogue()[size_t(model)];
        const glm::vec3 paint = glm::pow(d.frameColour, glm::vec3(2.2f));
        std::FILE* f = std::fopen("/tmp/bike.obj", "w");
        size_t base = 1;
        auto put = [&](const redline::MeshData& md, const glm::vec3& at) {
            for (const redline::Vertex& v : md.vertices) {
                glm::vec3 c = v.color;
                if (int(v.material) == int(redline::Material::Paint))
                    c *= paint;
                std::fprintf(f, "v %f %f %f %f %f %f %d\n", v.position.x + at.x, v.position.y + at.y, v.position.z + at.z, c.r, c.g, c.b, int(v.material));
            }
            for (size_t i = 0; i + 2 < md.indices.size(); i += 3)
                std::fprintf(f, "f %zu %zu %zu\n", base + md.indices[i], base + md.indices[i + 1], base + md.indices[i + 2]);
            base += md.vertices.size();
        };
        put(bm.frame, glm::vec3(0.0f));
        put(bm.front, glm::vec3(0.0f));
        put(bm.rear, glm::vec3(0.0f));
        put(bm.beaconA, glm::vec3(0.0f));
        put(bm.beaconB, glm::vec3(0.0f));
        put(bm.wheelFront, glm::vec3(0.0f, d.frontRadius, 0.5f * d.wheelbase));
        put(bm.wheelRear, glm::vec3(0.0f, d.rearRadius, -0.5f * d.wheelbase));
        std::fclose(f);
        std::printf("wrote /tmp/bike.obj (%zu vertices)\n", base - 1);
        return 0;
    }
    if (const char* m = std::getenv("BIKE_FLATOUT")) { // a single flat-out run, printed (tuning)
        const FlatOut r = flatOut(std::atoi(m), 40.0f, std::getenv("BIKE_SHIFT") ? float(std::atof(std::getenv("BIKE_SHIFT"))) : 0.0f);
        std::printf("0-50 %.2f 0-60 %.2f 0-100 %.2f top %.1f shifts %d limiter %d pitch %.1f thrown %d\n", double(r.t50), double(r.t60),
                    double(r.t100), double(r.top), r.shifts, r.limiter, double(r.maxPitch * 57.3f), int(r.thrown));
        return 0;
    }
    std::printf("Bikes: %zu in the catalogue\n", bikeCatalogue().size());
    const int n = int(BikeModel::Count);
    check(int(bikeCatalogue().size()) == n, "the catalogue matches the BikeModel list", double(bikeCatalogue().size()));

    // --- Stands on its wheels ---
    for (int m = 0; m < n; ++m) {
        Yard y;
        Bike* b = y.bikes.spawn(m, {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        y.run(3.0f);
        const float lean = std::abs(b->lean) * 180.0f / kPi;
        check(b->wheels[0].onGround && b->wheels[1].onGround && lean < 3.0f,
              std::string(nameOf(m)) + ": ridden at a standstill it stands on both wheels, upright (lean deg)", double(lean));
        const float h = b->current.position.y;
        check(std::abs(h) < 0.06f, std::string(nameOf(m)) + ": sits at its ride height (frame origin m off the ground)", double(h));
    }

    // --- Pedalling speeds ---
    {
        const float divvy = steadySpeed(int(BikeModel::DivvyUp), 1.0f, false);
        check(divvy > 18.0f && divvy < 27.0f, "Lake Cycle pedalled steadily on the flat settles at 18-27 km/h", double(divvy));
        const float road = steadySpeed(int(BikeModel::VelocitronAero), 1.0f, false);
        check(road > 29.0f && road < 38.0f, "Velocitron Aero road bike at 200 W: 29-38 km/h", double(road));
        const float roadSprint = steadySpeed(int(BikeModel::VelocitronAero), 1.0f, true, 22.0f);
        check(roadSprint > road * 1.15f, "sprinting out of the saddle is clearly faster", double(roadSprint));
        const float mtb = steadySpeed(int(BikeModel::SwitchrockTrail), 1.0f, false);
        check(mtb < road && mtb > 18.0f, "knobbly mountain bike tyres: slower than the road bike on tarmac", double(mtb));
        const float ebike = steadySpeed(int(BikeModel::DivvyUpE), 1.0f, false);
        check(ebike > divvy + 3.0f && ebike < 33.5f, "the e-bike's motor helps, up to its 32 km/h cut-off and no further", double(ebike));
        const float easy = steadySpeed(int(BikeModel::DivvyUp), 0.4f, false);
        check(easy < divvy - 3.0f && easy > 8.0f, "pedalling gently is slower", double(easy));
    }

    // --- Gears ---
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::PedaltonCommuter), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(1.0f);
        const int low = b->gear;
        y.run(30.0f);
        check(b->gear > low, "it shifts up through the gears as it speeds up", double(b->gear));
        check(b->cadence > 60.0f && b->cadence < 105.0f, "and holds a real cadence (rpm)", double(b->cadence));
        check(b->crank > 50.0f, "the cranks turn (radians)", double(b->crank));
    }

    // --- Lean in a steady turn ---
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::PedaltonCommuter), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 0.8f;
        y.run(14.0f);
        b->controls.steer = 0.15f;
        y.run(4.0f);
        float leanSum = 0.0f, wantSum = 0.0f;
        int samples = 0;
        for (int i = 0; i < 120; ++i) {
            y.run(kDt);
            const float v = glm::length(glm::vec2(b->velocity.x, b->velocity.z));
            const float yawRate = std::abs(b->angularVelocity.y);
            if (yawRate < 0.02f)
                continue;
            const float r = v / yawRate;
            wantSum += std::atan(v * v / (9.81f * r));
            if (std::getenv("BIKE_DEBUG") && i % 10 == 0)
                std::printf("    v=%.2f yawrate=%.3f r=%.1f lean=%.3f want=%.3f steer=%.3f\n", double(v), double(yawRate), double(r),
                            double(b->lean), double(std::atan(v * v / (9.81f * r))), double(b->wheels[0].steer));
            leanSum += std::abs(b->lean);
            ++samples;
        }
        const float lean = samples ? leanSum / float(samples) : 0.0f;
        const float want = samples ? wantSum / float(samples) : 1.0f;
        check(samples > 60 && lean > 0.05f, "steering into a turn leans the bike (deg)", double(lean * 180.0f / kPi));
        check(std::abs(lean - want) < 0.2f * want + 0.02f, "lean matches tan(lean) = v^2 / g r within 20% (balance, deg)",
              double(want * 180.0f / kPi));
        check(b->ridden, "the rider stays aboard through the turn", double(b->ridden));
    }

    // --- Braking ---
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::DivvyUp), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(30.0f);
        const float v0 = y.bikes.speed(*b);
        b->controls.pedal = 0.0f;
        b->controls.brake = 1.0f;
        float t = 0.0f;
        bool rearUp = false;
        while (y.bikes.speed(*b) > 0.3f && t < 10.0f) {
            y.run(kDt);
            t += kDt;
            rearUp |= !b->wheels[1].onGround;
        }
        const float decel = v0 / std::max(t, 0.01f) / 9.81f;
        check(decel > 0.3f && decel < 0.75f, "Lake Cycle full brakes from cruising: 0.3-0.75 g", double(decel));
        check(b->ridden && !rearUp, "and stays on both wheels with the rider aboard", double(rearUp));
    }
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::VelocitronAero), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(30.0f);
        b->controls.pedal = 0.0f;
        b->controls.brake = 1.0f;
        float maxPitch = 0.0f;
        for (int i = 0; i < 180 && y.bikes.speed(*b) > 0.5f; ++i) {
            y.run(kDt);
            maxPitch = std::min(maxPitch, b->pitch);
        }
        check(maxPitch > -0.35f && b->ridden, "a hard stop on the road bike: the rider eases the front, no somersault (pitch deg)",
              double(maxPitch * 180.0f / kPi));
    }
    {
        // Weight forward and the front lever squeezed hard on purpose: a stoppie.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::VelocitronAero), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(25.0f);
        b->controls.pedal = 0.0f;
        b->controls.brake = 1.0f;
        b->controls.shift = 1.0f;
        bool rearUp = false;
        float t = 0.0f;
        const float v0 = y.bikes.speed(*b);
        while (y.bikes.speed(*b) > 0.5f && t < 6.0f && b->ridden) {
            y.run(kDt);
            t += kDt;
            rearUp |= !b->wheels[1].onGround;
        }
        check(rearUp, "weight over the bars and the front brake grabbed: the rear wheel lifts (a stoppie)", double(rearUp));
        check(v0 / std::max(t, 0.01f) / 9.81f > 0.45f, "and it stops hard (g)", double(v0 / std::max(t, 0.01f) / 9.81f));
    }
    {
        // Rear brake alone: a skid, and a long stop.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::StreetfangBmx), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(20.0f);
        b->controls.pedal = 0.0f;
        b->controls.rearBrake = 1.0f;
        bool skid = false;
        for (int i = 0; i < 60; ++i) {
            y.run(kDt);
            skid |= b->skidding[1];
        }
        check(skid, "the BMX's rear brake locks the back wheel into a skid", double(skid));
    }

    // --- Let go ---
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::PedaltonCommuter), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(8.0f);
        y.bikes.leave(*b);
        for (int i = 0; i < 12; ++i) {
            y.run(0.5f);
            if (std::getenv("BIKE_DEBUG"))
                std::printf("    let go t=%.1f lean=%.3f v=%.2f parked=%d rollrate=%.3f f=%d r=%d\n", 0.5 * (i + 1), double(b->lean),
                            double(y.bikes.speed(*b)), int(b->parked), double(glm::dot(b->angularVelocity, b->current.rotation * glm::vec3(0, 0, 1))),
                            int(b->wheels[0].onGround), int(b->wheels[1].onGround));
        }
        check(std::abs(b->lean) > 1.0f, "a bike let go while moving rolls on and falls over (lean deg)",
              double(std::abs(b->lean) * 180.0f / kPi));
        y.bikes.take(*b);
        y.run(2.0f);
        check(b->ridden && std::abs(b->lean) < 0.1f, "picked up and ridden again", double(b->lean));
    }
    {
        Yard y;
        Bike* b = y.bikes.spawnParked(int(BikeModel::DivvyUp), {0.0f, 0.0f, 0.0f}, 0.5f, true);
        Bike* k = y.bikes.spawnParked(int(BikeModel::PedaltonCommuter), {4.0f, 0.0f, 0.0f}, 0.5f);
        const glm::vec3 at = b->current.position;
        y.run(10.0f);
        check(glm::length(b->current.position - at) < 0.01f && b->parked, "a share bike in its dock stays put", double(glm::length(b->current.position - at)));
        check(std::abs(k->lean + 0.13f) < 0.02f, "a parked bike leans on its kickstand", double(k->lean));
        y.bikes.knock(*k, glm::vec3(-30.0f, 0.0f, 0.0f));
        y.run(4.0f);
        check(std::abs(k->lean) > 1.0f, "knocked, it falls over", double(k->lean));
    }

    // --- Crash ---
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::VelocitronAero), {-500.0f, 0.0f, 120.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        b->controls.sprint = true;
        bool thrown = false;
        float speedThen = 0.0f;
        for (int i = 0; i < 60 * 40 && !thrown; ++i) {
            const float s = y.bikes.speed(*b);
            y.run(kDt);
            for (const BikeEvent& e : y.bikes.takeEvents())
                if (e.kind == BikeEventKind::Thrown) {
                    thrown = true;
                    speedThen = s;
                }
        }
        check(thrown && speedThen > 6.0f, "riding into a wall throws the rider (speed m/s)", double(speedThen));
        check(!b->ridden, "and leaves the bike riderless", double(b->ridden));
    }

    // --- Hop ---
    {
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::StreetfangBmx), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(6.0f);
        b->controls.hop = true;
        float best = 0.0f;
        bool air = false;
        for (int i = 0; i < 60; ++i) {
            y.run(kDt);
            best = std::max(best, b->current.position.y);
            air |= !b->wheels[0].onGround && !b->wheels[1].onGround;
        }
        check(air && best > 0.12f, "a BMX bunny hop leaves the ground (m)", double(best));
        y.run(2.0f);
        check(b->ridden, "and lands with the rider still aboard", double(b->ridden));
    }

    // --- Same every run ---
    {
        glm::vec3 ends[2];
        for (int r = 0; r < 2; ++r) {
            Yard y;
            Bike* b = y.bikes.spawn(int(BikeModel::SwitchrockTrail), {0.0f, 0.0f, 0.0f}, 0.3f);
            y.bikes.take(*b);
            b->controls.pedal = 1.0f;
            y.run(5.0f);
            b->controls.steer = -0.3f;
            y.run(5.0f);
            ends[r] = b->current.position;
        }
        check(glm::length(ends[0] - ends[1]) < 1e-4f, "two runs end in the same place", double(glm::length(ends[0] - ends[1])));
    }

    // --- Scooters and e-bikes (F2) ---
    {
        const float burd = steadySpeed(int(BikeModel::BurdOne), 1.0f, false, 25.0f);
        check(burd > 22.0f && burd < 24.4f, "Skip One rental on full throttle: held to Shy Town's 15 mph (24.1 km/h)", double(burd));
        const float lame = steadySpeed(int(BikeModel::LameGen4), 1.0f, true, 25.0f);
        check(lame > 22.0f && lame < 24.4f, "Verde Gen 4: the same cap, no sport mode on a rental (km/h)", double(lame));
        const float maxD = steadySpeed(int(BikeModel::NinenotMax), 1.0f, false, 25.0f);
        const float maxS = steadySpeed(int(BikeModel::NinenotMax), 1.0f, true, 25.0f);
        check(maxD > 18.0f && maxD < 20.5f, "Ferro Max in D mode: 20 km/h", double(maxD));
        check(maxS > 28.0f && maxS < 30.5f, "Ferro Max in sport: 30 km/h on 350 W rated / 700 W peak", double(maxS));
        const float kick = steadySpeed(int(BikeModel::RazzleKick), 1.0f, false, 40.0f);
        check(kick > 11.0f && kick < 19.0f, "Kickline kick scooter, kicking steadily: a brisk 11-19 km/h", double(kick));
        const float plod = steadySpeed(int(BikeModel::Hauler20), 1.0f, false, 40.0f);
        check(plod > 29.0f && plod < 33.0f, "Hauler 20 on the throttle: up to the class 2 cut-off, 20 mph (km/h)", double(plod));
        const float trail = steadySpeed(int(BikeModel::SwitchrockTrail), 1.0f, false);
        const float turbo = steadySpeed(int(BikeModel::TurboLethargo), 1.0f, false);
        check(turbo > trail + 4.0f && turbo < 33.0f, "Trail E e-MTB: clearly quicker than the plain trail bike, cut off at 20 mph", double(turbo));
    }
    {
        // A rental will not start its motor from a standstill: the rider kicks it to walking pace first.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::BurdOne), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        y.run(1.0f);
        b->controls.pedal = 1.0f;
        int kicks = 0;
        float motorAtStart = 0.0f;
        for (int i = 0; i < 30; ++i) {
            y.run(kDt);
            motorAtStart = std::max(motorAtStart, b->motor);
            for (const BikeEvent& e : y.bikes.takeEvents())
                kicks += e.kind == BikeEventKind::Kick;
        }
        check(motorAtStart == 0.0f && b->kick >= 0.0f, "pulling away from a stop on a rental: no motor, a kick off the ground first", double(b->kick));
        y.run(3.0f);
        for (const BikeEvent& e : y.bikes.takeEvents())
            kicks += e.kind == BikeEventKind::Kick;
        check(kicks >= 1 && kicks <= 3 && b->motor > 50.0f, "a kick or two, then the motor takes over (W)", double(b->motor));
        check(b->pullAway > 0.0f, "the pull-away is timed (the rider's free arm goes out)", double(b->pullAway));
        y.run(8.0f);
        b->controls.pedal = 0.0f;
        b->controls.brake = 1.0f;
        const float v0 = y.bikes.speed(*b);
        float t = 0.0f;
        while (y.bikes.speed(*b) > 0.3f && t < 10.0f) {
            y.run(kDt);
            t += kDt;
        }
        const float decel = v0 / std::max(t, 0.01f) / 9.81f;
        check(decel > 0.25f && decel < 0.6f && b->ridden, "both brakes from 24 km/h: 0.25-0.6 g, rider still aboard", double(decel));
    }
    {
        // The dual-motor one in sport mode: savage, but the rider keeps the front down.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::Twinbolt), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        y.run(1.0f);
        b->controls.pedal = 1.0f;
        b->controls.sprint = true;
        float t = 0.0f, maxPitch = 0.0f;
        while (y.bikes.speed(*b) < 40.0f / 3.6f && t < 10.0f) {
            y.run(kDt);
            t += kDt;
            maxPitch = std::max(maxPitch, b->pitch);
        }
        check(t < 5.0f, "Twinbolt 0-40 km/h in sport (s)", double(t));
        check(maxPitch < 0.35f && b->ridden, "and the front stays down, the rider aboard (pitch deg)", double(maxPitch * 180.0f / kPi));
        y.run(25.0f);
        const float top = y.bikes.speed(*b) * 3.6f;
        check(top > 58.0f && top < 65.5f, "flat out: 60-65 km/h", double(top));
        check(b->ridden, "and it is stable there", double(b->ridden));
    }
    {
        // A rental leaned through a steady turn at its cap: 10-15 degrees, like the real ones.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::LameGen4), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(12.0f);
        b->controls.steer = 0.2f;
        y.run(3.0f);
        float leanSum = 0.0f;
        for (int i = 0; i < 60; ++i) {
            y.run(kDt);
            leanSum += std::abs(b->lean);
        }
        const float lean = leanSum / 60.0f * 180.0f / kPi;
        check(lean > 9.0f && lean < 17.0f && b->ridden, "a share scooter carving at 24 km/h leans 10-15 deg, like the real ones (deg)", double(lean));
        b->controls.steer = 1.0f;
        y.run(3.0f);
        check(b->ridden, "a full stab of the bars at speed: the rider only turns as far as the lean allows, no crash", double(b->ridden));
    }
    {
        // The battery: ten minutes flat out on the Ferro uses a sliver of its 551 Wh.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::NinenotMax), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        b->controls.sprint = true;
        y.run(600.0f);
        check(b->battery > 0.8f && b->battery < 0.97f, "ten minutes in sport mode drains 3-20% of the pack (state of charge)", double(b->battery));
    }
    {
        const float pull = scooterDrive(bikeCatalogue()[size_t(BikeModel::NinenotMax)], 1.0f, 1.0f, false);
        const float atCap = scooterDrive(bikeCatalogue()[size_t(BikeModel::NinenotMax)], 1.0f, 30.0f / 3.6f, true);
        check(pull > 200.0f && atCap < 1.0f, "the motor pulls hard from low speed and nothing at the governor (N)", double(pull));
        check(displayName(bikeCatalogue()[size_t(BikeModel::BurdOne)]) == "Skip One" &&
                  displayName(bikeCatalogue()[size_t(BikeModel::DivvyUp)]) == "Lake Cycle",
              "riders call them by maker and model (\"Skip One\", \"Lake Cycle\")", 1.0);
    }

    // --- vvslov's Round 1 motorbikes: each one flat out against its real class's figures ---
    {
        std::printf("Round 1 motorbikes\n");
        struct Want {
            BikeModel m;
            float t100Lo, t100Hi; // 0-100 km/h, s (0 = not checked)
            float topLo, topHi;   // km/h
        };
        const Want wants[] = {
            {BikeModel::NightjarV4, 2.8f, 3.8f, 262.0f, 272.0f},  {BikeModel::Nightjar900, 3.4f, 4.9f, 190.0f, 228.0f},
            {BikeModel::PeregrineV4R, 2.7f, 3.6f, 288.0f, 300.0f}, {BikeModel::Rondine150, 0.0f, 0.0f, 86.0f, 106.0f},
            {BikeModel::Arashi750, 4.5f, 6.6f, 175.0f, 200.0f},   {BikeModel::Arashi750Cafe, 4.4f, 6.4f, 180.0f, 207.0f},
            {BikeModel::Arashi1000R, 2.8f, 3.8f, 285.0f, 300.0f}, {BikeModel::ArashiE, 2.9f, 4.1f, 195.0f, 201.0f},
            {BikeModel::Tsubame1350, 2.7f, 3.8f, 285.0f, 300.0f}, {BikeModel::Reise750, 6.0f, 9.5f, 155.0f, 182.0f},
            {BikeModel::Reise1300X, 3.0f, 4.3f, 210.0f, 235.0f},  {BikeModel::SM700, 3.6f, 5.3f, 180.0f, 210.0f},
            {BikeModel::MX250, 4.0f, 8.0f, 105.0f, 140.0f},       {BikeModel::MX450, 3.8f, 6.5f, 130.0f, 182.0f},
            {BikeModel::Drifter, 6.5f, 11.5f, 135.0f, 162.0f},    {BikeModel::Longhorn, 6.5f, 11.5f, 135.0f, 165.0f},
            {BikeModel::Highwayman, 7.0f, 12.5f, 135.0f, 160.0f}, {BikeModel::HighwaymanST, 3.9f, 5.6f, 175.0f, 200.0f},
            {BikeModel::Nightfall1250, 3.3f, 4.7f, 190.0f, 215.0f},
            // Motorcycles-01
            {BikeModel::MerloRC, 2.8f, 3.9f, 265.0f, 298.0f},       {BikeModel::Nottola1200, 2.6f, 3.9f, 245.0f, 272.0f},
            {BikeModel::Perno985, 2.8f, 3.9f, 250.0f, 285.0f},      {BikeModel::Sentiero800, 3.5f, 5.2f, 180.0f, 212.0f},
            {BikeModel::RondinePostino, 0.0f, 0.0f, 85.0f, 102.0f}, {BikeModel::Arashi1000R2009, 2.8f, 3.8f, 280.0f, 300.0f},
            {BikeModel::Arashi1000N, 2.9f, 4.2f, 218.0f, 252.0f},   {BikeModel::Arashi600, 3.3f, 4.9f, 200.0f, 232.0f},
            {BikeModel::Sabaku650, 5.0f, 8.5f, 130.0f, 160.0f},     {BikeModel::Halfmile1200, 3.6f, 5.2f, 180.0f, 205.0f},
            {BikeModel::DrifterII, 4.0f, 6.5f, 160.0f, 190.0f},     {BikeModel::Stub1200, 4.2f, 6.8f, 155.0f, 185.0f},
            {BikeModel::Girder132, 2.9f, 4.6f, 190.0f, 230.0f},     {BikeModel::StillwaterE, 2.8f, 4.0f, 172.0f, 180.0f},
            {BikeModel::Barnacle, 5.5f, 10.0f, 140.0f, 172.0f},     {BikeModel::Longbow, 3.0f, 4.6f, 195.0f, 228.0f},
            {BikeModel::Kiir, 2.5f, 3.8f, 234.0f, 242.0f},          {BikeModel::TigerBeetle, 2.4f, 3.8f, 295.0f, 345.0f},
        };
        for (const Want& w : wants) {
            const BikeDesign& d = bikeCatalogue()[size_t(w.m)];
            const std::string n = displayName(d);
            if (const BikePackInfo* p = bikePackInfo(d)) {
                // The pack is here: the physics rides on the model's own sizes.
                check(std::abs(d.wheelbase - p->wheelbase) < 0.002f && std::abs(d.frontRadius - p->wheelRadius[0]) < 0.002f &&
                          std::abs(d.rearRadius - p->wheelRadius[1]) < 0.002f,
                      n + ": rides on its model's wheelbase and wheels (m)", double(d.wheelbase));
                check(d.saddle.y > 0.6f && d.saddle.y < 1.15f && d.grips.y > 0.75f && d.grips.y < 1.6f && d.barWidth > 0.5f && d.barWidth < 1.0f,
                      n + ": seat and bars where the model has them (m)", double(d.saddle.y));
            }
            const FlatOut r = flatOut(int(w.m), 75.0f);
            if (w.t100Hi > 0.0f)
                check(r.t100 >= w.t100Lo && r.t100 <= w.t100Hi, n + ": 0-100 km/h flat out (s)", double(r.t100));
            check(r.top >= w.topLo && r.top <= w.topHi, n + ": tops out where the real one does (km/h)", double(r.top));
            check(!r.thrown, n + ": and the rider stays on", double(r.maxPitch * 57.3f));
            // (a cruiser's tall top gears are overdrives: the air stops it a gear or two short of them)
            if (d.gearRatios.size() > 1)
                check(r.shifts >= int(d.gearRatios.size()) - (d.frame == FrameStyle::Cruiser ? 3 : 2), n + ": up through the gears", double(r.shifts));
        }
    }
    // --- vvslov's bikes replace nine older drawn ones (vvslov 12-25, coordinator 12-26): the old numbers give the new bikes ---
    {
        const std::pair<BikeModel, BikeModel> swaps[] = {
            {BikeModel::WaspaPrimadonna, BikeModel::Rondine150}, {BikeModel::RoninRWan, BikeModel::Arashi1000R},
            {BikeModel::BologneseMonstrosity, BikeModel::Nightjar900}, {BikeModel::HogwashRoadBaron, BikeModel::HighwaymanST},
            {BikeModel::BavariaRT, BikeModel::Reise1300X}, {BikeModel::DirtsuCRUgh, BikeModel::MX450},
            {BikeModel::ZerroVolt, BikeModel::ArashiE}, {BikeModel::KaboomiZinja, BikeModel::MerloRC},
            {BikeModel::KtnExcess, BikeModel::Sabaku650}};
        for (const auto& [old, now] : swaps) {
            const std::string n = displayName(bikeCatalogue()[size_t(old)]);
            const bool here = bikeAvailable(bikeCatalogue()[size_t(now)]);
            check(currentBike(int(old)) == (here ? int(now) : int(old)) && replacedBike(int(old)) == here,
                  n + ": its number gives " + displayName(bikeCatalogue()[size_t(now)]) + " (or itself without the packs)",
                  double(currentBike(int(old))));
        }
        // The rest are untouched (the police bike, the mini bike, the new ones).
        for (BikeModel m : {BikeModel::BavariaRTPolice, BikeModel::DirtsuGromish,
                            BikeModel::Arashi1000R, BikeModel::DivvyUp})
            check(currentBike(int(m)) == int(m) && !replacedBike(int(m)), displayName(bikeCatalogue()[size_t(m)]) + ": keeps its own number",
                  double(currentBike(int(m))));
    }
    if (std::getenv("BIKE_ROUND1")) { // (only the section above: tuning)
        std::printf("%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
        return g_failures ? 1 : 0;
    }

    // --- Engines (F3): flat-out runs against each class's real figures ---
    {
        std::printf("Engines\n");
        struct Want {
            BikeModel m;
            float t100Lo, t100Hi; // 0-100 km/h, s (0 = not checked)
            float topLo, topHi;   // km/h
        };
        const Want wants[] = {
            {BikeModel::RoninRWan, 2.8f, 3.8f, 285.0f, 300.0f},
            {BikeModel::KaboomiZinja, 4.4f, 6.2f, 172.0f, 198.0f},
            {BikeModel::BologneseMonstrosity, 3.1f, 4.3f, 225.0f, 252.0f},
            {BikeModel::HogwashRoadBaron, 3.9f, 5.6f, 165.0f, 195.0f},
            {BikeModel::BavariaRT, 3.3f, 4.6f, 205.0f, 240.0f},
            {BikeModel::DirtsuCRUgh, 4.5f, 6.5f, 128.0f, 165.0f}, // knobblies on tarmac: it spins up and wheelies
            {BikeModel::KtnExcess, 4.5f, 6.5f, 120.0f, 165.0f},
            {BikeModel::ZerroVolt, 2.9f, 4.1f, 195.0f, 201.0f},
        };
        for (const Want& w : wants) {
            const FlatOut r = flatOut(int(w.m), 90.0f);
            const std::string n = displayName(bikeCatalogue()[size_t(w.m)]);
            check(r.t100 >= w.t100Lo && r.t100 <= w.t100Hi, n + ": 0-100 km/h flat out (s)", double(r.t100));
            check(r.top >= w.topLo && r.top <= w.topHi, n + ": tops out where the real one does (km/h)", double(r.top));
            check(!r.thrown, n + ": and the rider stays on", double(r.maxPitch * 57.3f));
            if (hasEngine(bikeCatalogue()[size_t(w.m)]) && bikeCatalogue()[size_t(w.m)].gearRatios.size() > 1)
                check(r.shifts >= int(bikeCatalogue()[size_t(w.m)].gearRatios.size()) - 2, n + ": up through the gears", double(r.shifts));
        }
        const FlatOut grom = flatOut(int(BikeModel::DirtsuGromish), 60.0f);
        check(grom.t60 > 4.5f && grom.t60 < 7.5f, "Takara Pup 125: 0-60 km/h in 4.5-7.5 s", double(grom.t60));
        check(grom.top > 85.0f && grom.top < 102.0f, "Takara Pup 125: tops out at 85-102 km/h", double(grom.top));
        const FlatOut waspa = flatOut(int(BikeModel::WaspaPrimadonna), 60.0f, 0.0f, false);
        check(waspa.t50 > 3.8f && waspa.t50 < 7.0f, "Aurelia Lucca 125: 0-50 km/h in 3.8-7 s (twist and go)", double(waspa.t50));
        check(waspa.top > 80.0f && waspa.top < 99.0f, "Aurelia Lucca 125: tops out at 80-99 km/h", double(waspa.top));
        check(waspa.rpmAt40 > 6300.0f && waspa.rpmAt40 < 8200.0f, "the CVT holds the engine near its best revs pulling away (rpm at 40 km/h)",
              double(waspa.rpmAt40));
    }

    {
        // Weight back (Q) in first, flat out: the superbike's front comes up. Sat normally, the electronics and
        // the rider keep it skimming the road.
        const FlatOut wheelie = flatOut(int(BikeModel::RoninRWan), 5.0f, -1.0f, false);
        const FlatOut flat = flatOut(int(BikeModel::RoninRWan), 5.0f, 0.0f, true);
        check(wheelie.maxPitch * 57.3f > 12.0f, "weight back, flat out in first: a wheelie (deg)", double(wheelie.maxPitch * 57.3f));
        check(flat.maxPitch * 57.3f < 8.0f, "sat forward: the front stays down (deg)", double(flat.maxPitch * 57.3f));
    }
    {
        // Hard on the brakes from 100 km/h: ABS lets a sportbike pull ~1 g without locking or flipping; the
        // heavy cruiser stops a little shorter of that.
        auto stop = [](BikeModel m, float& g, bool& abs, bool& stayed) {
            Yard y;
            Bike* b = y.bikes.spawn(int(m), {-900.0f, 0.0f, -1900.0f}, 0.0f);
            y.bikes.take(*b);
            b->controls.pedal = 1.0f;
            while (y.bikes.speed(*b) < 100.0f / 3.6f)
                y.run(kDt);
            b->controls.pedal = 0.0f;
            b->controls.brake = 1.0f;
            const float v0 = y.bikes.speed(*b);
            float t = 0.0f;
            abs = false;
            while (y.bikes.speed(*b) > 0.5f && t < 10.0f) {
                y.run(kDt);
                t += kDt;
                abs |= b->absActive;
                if (std::getenv("BIKE_DEBUG"))
                    std::printf("    stop t%.2f v %.2f drive %.0f gear %d rpm %.0f slip %.2f/%.2f pitch %.1f front %d rear %d abs %d\n", double(t), double(y.bikes.speed(*b)), double(b->drive), b->gear, double(b->rpm), double(b->wheels[0].slip), double(b->wheels[1].slip),
                                double(b->pitch * 57.3f), int(b->wheels[0].onGround), int(b->wheels[1].onGround), int(b->absActive));
            }
            g = v0 / std::max(t, 0.01f) / 9.81f;
            stayed = b->ridden;
        };
        float g = 0.0f;
        bool abs = false, stayed = false;
        stop(BikeModel::RoninRWan, g, abs, stayed);
        check(g > 0.85f && g < 1.2f, "Takara Raiden 1000 full brakes from 100 km/h: 0.85-1.2 g", double(g));
        check(stayed, "and the rider stays aboard", double(stayed));
        stop(BikeModel::HogwashRoadBaron, g, abs, stayed);
        check(g > 0.7f && g < 1.05f && stayed, "Bancroft Prairie 1868: 0.7-1.05 g", double(g));
    }
    {
        // Rolling off the throttle at 100 km/h: engine braking slows a big twin noticeably; the electric one's
        // regen puts charge back in its pack.
        auto coast = [](BikeModel m, float& g, float& charge) {
            Yard y;
            Bike* b = y.bikes.spawn(int(m), {-900.0f, 0.0f, -1900.0f}, 0.0f);
            y.bikes.take(*b);
            b->controls.pedal = 0.6f;
            while (y.bikes.speed(*b) < 100.0f / 3.6f)
                y.run(kDt);
            b->controls.pedal = 0.0f;
            y.run(0.3f);
            const float v0 = y.bikes.speed(*b), before = b->battery;
            y.run(2.0f);
            g = (v0 - y.bikes.speed(*b)) / 2.0f / 9.81f;
            charge = b->battery - before;
        };
        float g = 0.0f, charge = 0.0f;
        coast(BikeModel::BologneseMonstrosity, g, charge);
        check(g > 0.08f && g < 0.35f, "Monstrosity rolled off at 100 km/h: engine braking + drag 0.08-0.35 g", double(g));
        coast(BikeModel::ZerroVolt, g, charge);
        check(charge > 0.0f, "the electric bike's regen charges its pack coasting (state of charge gained)", double(charge * 1e4f));
        const BikeDesign& r1 = bikeCatalogue()[size_t(BikeModel::RoninRWan)];
        check(engineTorque(r1, 11500.0f) > 110.0f && engineTorque(r1, 1250.0f) < 50.0f, "the superbike's torque peaks high (Nm at 11,500)",
              double(engineTorque(r1, 11500.0f)));
    }
    {
        // A steady turn at 60 km/h on full lock: the rider leans the motorbike in (but not past its limit) and stays on.
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::KaboomiZinja), {-900.0f, 0.0f, -1900.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 0.5f;
        while (y.bikes.speed(*b) < 60.0f / 3.6f)
            y.run(kDt);
        b->controls.pedal = 0.25f;
        b->controls.steer = 1.0f;
        float lean = 0.0f;
        for (int i = 0; i < 240; ++i) {
            y.run(kDt);
            lean = std::max(lean, std::abs(b->lean));
        }
        check(b->ridden && lean * 57.3f > 20.0f && lean * 57.3f < 52.0f, "Zinja 400 cranked over at 60 km/h: leans 20-52 deg and stays up",
              double(lean * 57.3f));
    }

    {
        // Cornering at speed: full bars at 100 km/h the rider leans hard over and the bike really turns
        // (a sportbike at ~45 deg of lean holds ~90-110 m; anything much wider is the bike refusing to turn).
        auto corner = [](BikeModel m, float kmh, float& radius, float& lean, bool& stayed) {
            Yard y;
            Bike* b = y.bikes.spawn(int(m), {-900.0f, 0.0f, -1900.0f}, 0.0f);
            y.bikes.take(*b);
            b->controls.pedal = 1.0f;
            float t = 0.0f;
            while (y.bikes.speed(*b) < kmh / 3.6f && t < 30.0f) {
                y.run(kDt);
                t += kDt;
            }
            b->controls.pedal = 0.45f;
            b->controls.steer = 1.0f;
            y.run(1.5f); // settle into the lean
            const glm::vec3 f0 = b->current.rotation * glm::vec3(0, 0, 1);
            const float h0 = std::atan2(f0.x, f0.z);
            float turned = 0.0f, prev = h0, dist = 0.0f;
            lean = 0.0f;
            for (int i = 0; i < 120; ++i) {
                y.run(kDt);
                const glm::vec3 f = b->current.rotation * glm::vec3(0, 0, 1);
                const float h = std::atan2(f.x, f.z);
                float d = h - prev;
                if (d > kPi) d -= 2.0f * kPi;
                if (d < -kPi) d += 2.0f * kPi;
                turned += d;
                prev = h;
                dist += y.bikes.speed(*b) * kDt;
                lean = std::max(lean, std::abs(b->lean));
                if (std::getenv("BIKE_PATH") && i % 4 == 0)
                    std::printf("PATH %s %.0f %.2f %.2f\n", nameOf(int(m)), double(kmh), double(b->current.position.x), double(b->current.position.z));
            }
            radius = dist / std::max(std::abs(turned), 1e-4f);
            stayed = b->ridden;
            if (std::getenv("BIKE_DEBUG"))
                std::printf("    corner %s %.0f km/h: radius %.1f m lean %.1f deg speed now %.1f km/h\n", nameOf(int(m)), double(kmh),
                            double(radius), double(lean * 57.3f), double(y.bikes.speed(*b) * 3.6f));
        };
        float radius = 0.0f, lean = 0.0f;
        bool stayed = false;
        corner(BikeModel::RoninRWan, 100.0f, radius, lean, stayed);
        check(stayed && radius < 130.0f, "Takara Raiden 1000 full bars at 100 km/h: turns tighter than 130 m and stays up (m)", double(radius));
        corner(BikeModel::KaboomiZinja, 100.0f, radius, lean, stayed);
        check(stayed && radius < 140.0f, "Tora 400 full bars at 100 km/h: turns tighter than 140 m (m)", double(radius));
        // (and the handed-over bikes that stand in for those two in the street)
        corner(BikeModel::Arashi1000R, 100.0f, radius, lean, stayed);
        check(stayed && radius < 130.0f, "Kazehara Arashi 1000R full bars at 100 km/h: tighter than 130 m (m)", double(radius));
        corner(BikeModel::MerloRC, 100.0f, radius, lean, stayed);
        check(stayed && radius < 140.0f, "Montresca Merlo RC full bars at 100 km/h: tighter than 140 m (m)", double(radius));
        corner(BikeModel::RoninRWan, 150.0f, radius, lean, stayed);
        check(stayed && radius < 250.0f, "Takara Raiden 1000 full bars at 150 km/h: turns tighter than 250 m (m)", double(radius));
    }

    // --- Sounds: real recordings, following the wheels and the pedals ---
    {
        std::printf("Bike sounds\n");
        redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
        for (const char* s : {"bikes/freewheel", "bikes/chain", "bikes/roll"}) {
            const redline::audio::ClipPtr c = bank.get(s);
            check(c && c->seconds() > 1.5f, std::string("a real recording: ") + s + " (s)", c ? double(c->seconds()) : 0.0);
        }
        for (const char* s : {"bikes/skid", "bikes/bell", "bikes/kickstand", "bikes/kickstand_up", "bikes/crash"})
            check(!bank.takes(s).empty(), std::string("takes of ") + s, double(bank.takes(s).size()));
        check(BikeAudio::freewheelPitch(4.0f) > BikeAudio::freewheelPitch(1.0f) * 2.0f, "the freewheel ticks faster as the wheel spins faster",
              double(BikeAudio::freewheelPitch(4.0f)));
        redline::audio::AudioDevice mixer(false);
        BikeAudio audio(mixer);
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::VelocitronAero), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        b->controls.pedal = 1.0f;
        y.run(8.0f);
        const glm::vec3 ear = b->current.position + glm::vec3(0.0f, 2.0f, -4.0f), right(-1.0f, 0.0f, 0.0f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), ear, right, false);
        check(audio.chainGain() > 0.2f && audio.freewheelGain() < 0.05f, "pedalling: the chain, and the freewheel silent (chain gain)",
              double(audio.chainGain()));
        check(audio.rollGain() > 0.3f, "and the tyres on the road", double(audio.rollGain()));
        b->controls.pedal = 0.0f;
        y.run(1.0f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), ear, right, false);
        check(audio.freewheelGain() > 0.2f && audio.chainGain() < 0.05f, "coasting: the freewheel ticks (gain)", double(audio.freewheelGain()));
        const int before = audio.oneShotsPlayed();
        y.bikes.ringBell(*b);
        audio.update(y.bikes, b, y.bikes.takeEvents(), ear, right, false);
        check(audio.oneShotsPlayed() == before + 1, "the bell rings", double(audio.oneShotsPlayed() - before));
    }
    {
        // Scooters: the hub motor's whine climbs with the wheel and swells pulling hard; kicks scuff the road.
        redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
        for (const char* s : {"scooters/motor", "bikes/ebike_motor"}) {
            const redline::audio::ClipPtr c = bank.get(s);
            check(c && c->seconds() > 2.0f, std::string("a real recording: ") + s + " (s)", c ? double(c->seconds()) : 0.0);
        }
        for (const char* s : {"scooters/kick", "scooters/unlock"})
            check(!bank.takes(s).empty(), std::string("takes of ") + s, double(bank.takes(s).size()));
        check(BikeAudio::scooterMotorPitch(8.0f) > BikeAudio::scooterMotorPitch(3.0f) * 2.0f, "the motor whine rises with the wheel",
              double(BikeAudio::scooterMotorPitch(8.0f)));
        redline::audio::AudioDevice mixer(false);
        BikeAudio audio(mixer);
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::LameGen4), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        y.run(0.5f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position, glm::vec3(-1, 0, 0), false);
        b->controls.pedal = 1.0f;
        const int before = audio.oneShotsPlayed();
        y.run(0.6f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        check(audio.oneShotsPlayed() > before, "kicking off: the foot scuffs the road", double(audio.oneShotsPlayed() - before));
        y.run(3.0f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        const float pulling = audio.motorGain();
        check(pulling > 0.25f && audio.freewheelGain() == 0.0f && audio.chainGain() == 0.0f,
              "pulling away the motor whines (no chain or freewheel on a scooter)", double(pulling));
        b->controls.pedal = 0.0f;
        y.run(0.5f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        check(audio.motorGain() < pulling * 0.5f, "off the throttle it fades to a whisper", double(audio.motorGain()));
    }

    {
        std::printf("-- Motorbike sound (F3)\n");
        redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
        for (int m = 0; m < int(BikeModel::Count); ++m) {
            const BikeDesign& d = bikeCatalogue()[size_t(m)];
            if (!hasEngine(d))
                continue;
            const auto table = sandbox::engineTable(std::string(BikeAudio::engineTableFor(d)));
            check(table->valid() || table->idle, d.name + ": its engine recordings load (" + BikeAudio::engineTableFor(d) + ")",
                  double(table->onLoad.size() + table->offLoad.size()));
        }
        for (const char* s : {"motos/start", "motos/stop", "motos/horn", "motos/backfire"})
            check(!bank.takes(s).empty(), std::string("takes of ") + s, double(bank.takes(s).size()));
        redline::audio::AudioDevice mixer(false);
        BikeAudio audio(mixer);
        Yard y;
        Bike* b = y.bikes.spawn(int(BikeModel::KaboomiZinja), {0.0f, 0.0f, 0.0f}, 0.0f);
        y.bikes.take(*b);
        const int before = audio.oneShotsPlayed();
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        check(audio.oneShotsPlayed() > before, "getting on: the starter turns it over", double(audio.oneShotsPlayed() - before));
        y.run(1.0f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        const float idle = audio.engineGain();
        check(idle > 0.1f, "it idles out loud", double(idle));
        b->controls.pedal = 1.0f;
        y.run(2.0f);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        check(audio.engineGain() > idle * 1.15f, "opened up it gets louder", double(audio.engineGain()));
        const int horns = audio.oneShotsPlayed();
        y.bikes.ringBell(*b);
        audio.update(y.bikes, b, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        check(audio.oneShotsPlayed() > horns, "H sounds its horn", double(audio.oneShotsPlayed() - horns));
        y.bikes.leave(*b);
        audio.update(y.bikes, nullptr, y.bikes.takeEvents(), b->current.position + glm::vec3(0, 1.5f, -3.0f), glm::vec3(-1, 0, 0), false);
        check(audio.engineGain() == 0.0f, "off the bike the engine is quiet", double(audio.engineGain()));
    }

    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "passed", g_failures);
    return g_failures ? 1 : 0;
}
