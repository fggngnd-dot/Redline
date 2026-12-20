// Bikes (fleet F1): every bicycle stands on its wheels; pedalled on the flat
// each settles at the speed a real rider's power gives it (a heavy share bike
// near 24 km/h, a road bike past 30); sprinting is faster; the e-bike's motor
// helps up to its 32 km/h cut-off and no further; a steady turn leans the
// bike to tan(lean) = v^2 / (g r); hard braking stops a town bike at a real
// rate and lifts the rear wheel of a road bike (a stoppie); a bike let go
// rolls on and falls over; one parked on its stand stays put until knocked;
// riding into a wall throws the rider; a BMX hops; every run is the same; and
// the sounds are real recordings that follow the wheels and the pedals.
//
// Run RedlineBikeChecks; non-zero exit if any check failed.

#include "bikes/BikeAudio.h"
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

} // namespace

int main()
{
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
        check(divvy > 18.0f && divvy < 27.0f, "Divvy-Up pedalled steadily on the flat settles at 18-27 km/h", double(divvy));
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
        check(decel > 0.3f && decel < 0.75f, "Divvy-Up full brakes from cruising: 0.3-0.75 g", double(decel));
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

    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "passed", g_failures);
    return g_failures ? 1 : 0;
}
