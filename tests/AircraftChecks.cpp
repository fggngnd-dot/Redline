// Aircraft (fleet A1): the Kestren Solstice, a four-engine wide-body airliner.
// Parked with its brake set it stands still on its five gear legs, level, at
// its own height; let off the brake at idle it creeps like a real jet; full
// thrust with flaps 20 gets it rolling, rotating near 150 kt and off the
// ground inside a 3.25 km runway (Kaskaw International 09L); it climbs; at
// cruise, trimmed and hands off, it holds its height without diverging (a
// slow phugoid is fine); full aileron rolls it at a real airliner's rate;
// the rudder yaws it the way it's pushed; pulled hard at low speed it stalls
// and drops its nose; on the ground the brakes stop it and the nosewheel
// tiller turns it; and every run is the same. Its engines sound like a real
// jet's: quiet parked, roaring at take-off thrust, the cabin by phase.
//
// Run RedlineAircraftChecks; non-zero exit if any check failed. Skips (exit 0)
// when the aircraft packs aren't in this build (a clone without pack access).

#include "aircraft/Aircraft.h"
#include "aircraft/AircraftAudio.h"
#include "aircraft/AircraftPacks.h"
#include "aircraft/FlightModel.h"
#include "Simulation.h"
#include "World.h"

#include <redline/Audio.h>
#include <redline/SoundBank.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>

using namespace sandbox::aircraft;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

constexpr float kDt = 1.0f / 60.0f;
constexpr float kKt = 0.514444f; // m/s per knot

struct Field {
    redline::physics::PhysicsWorld physics;
    AircraftSystem air{physics};
    float time = 0.0f;
    Field()
    {
        // A runway's worth of flat concrete and then some.
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(4000.0f, 1.0f, 4000.0f));
        physics.addStatic(floor.GetPtr(), {0.0f, -1.0f, 0.0f});
        physics.optimizeBroadPhase();
        air.groundHeight = [](float, float) { return 0.0f; };
    }
    // Runs `seconds`, calling `pilot` before each step.
    void run(float seconds, const std::function<void(Aircraft&, FlightInput&)>& pilot = {})
    {
        const int steps = int(seconds / kDt + 0.5f);
        for (int i = 0; i < steps; ++i) {
            for (const auto& a : air.aircraft()) {
                a->piloted = true; // someone at the controls (left alone, an aircraft shuts down)
                FlightInput in = a->input;
                // Presses last one step.
                in.parkingBrake = in.gear = in.spoilers = false;
                in.flaps = 0;
                if (pilot)
                    pilot(*a, in);
                a->input = in;
            }
            air.beforePhysics(kDt, time);
            physics.step(kDt);
            air.afterPhysics(kDt);
            time += kDt;
        }
    }
};

float pitchOf(const Aircraft& a) { return std::asin(std::clamp((a.rotation * glm::vec3(0, 0, 1)).y, -1.0f, 1.0f)); }
float bankOf(const Aircraft& a) { return std::asin(std::clamp(-(a.rotation * glm::vec3(-1, 0, 0)).y, -1.0f, 1.0f)); }
// Heading, + to the right (clockwise seen from above; the aircraft frame's +X is its left).
float headingOf(const Aircraft& a)
{
    const glm::vec3 f = a.rotation * glm::vec3(0, 0, 1);
    return -std::atan2(f.x, f.z);
}
float wrap(float x)
{
    while (x > 3.14159265f)
        x -= 6.2831853f;
    while (x < -3.14159265f)
        x += 6.2831853f;
    return x;
}

// A simple pilot: holds a pitch attitude and wings level with the yoke.
void hold(const Aircraft& a, FlightInput& in, float pitch, float bank = 0.0f, float gain = 6.0f)
{
    const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity; // aircraft frame
    const float q = -w.x;                                             // pitch rate, + nose up
    const float p = w.z;                                              // roll rate, + right
    in.pitch = std::clamp(gain * (pitch - pitchOf(a)) - 3.0f * q, -1.0f, 1.0f);
    in.roll = std::clamp(2.0f * (bank - bankOf(a)) - 1.0f * p, -1.0f, 1.0f);
}

// In the game: up from the captain's seat in the air, Teo stands in the cockpit and is carried along with
// the aircraft as it flies; he walks back along the upper deck into the lounge and stays inside; a seat
// there takes him; and from it he stands again.
void gameChecks(int model)
{
    using namespace sandbox;
    std::printf("Walking through it in flight\n");
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sandbox::SimInput idle;
    auto run = [&](const SimInput& in, float seconds) {
        for (int i = 0; i < int(seconds * 60.0f + 0.5f); ++i) {
            sim.update(in, sandbox::Simulation::kStep);
            sim.takeMessages();
        }
    };
    Aircraft* a = sim.aircraft().spawnFlying(model, {850.0f, 900.0f, -400.0f}, 1.5708f, 130.0f);
    check(a != nullptr, "in the air over the city", 1.0);
    if (!a)
        return;
    a->state.throttleLever = 0.6f;
    a->state.n1.fill(0.6f);
    sim.putPlayerInCockpit(*a);
    for (int k = 0; k < 3 && std::getenv("REDLINE_AIR_TRACE"); ++k) {
        std::printf("    step %d: state %d pilot %d seat %d cabin %d feet local %.2f %.2f %.2f\n", k, int(sim.player().state()),
                    sim.playerAircraft() != nullptr, sim.seatAircraft() != nullptr, sim.cabinAircraft() != nullptr,
                    a->toLocal(sim.player().feet()).x, a->toLocal(sim.player().feet()).y, a->toLocal(sim.player().feet()).z);
        run(idle, sandbox::Simulation::kStep);
    }
    run(idle, 1.0f);
    check(sim.playerAircraft() == a, "at the controls", 1.0);
    const glm::vec3 start = a->position;
    sandbox::SimInput f;
    f.enterExit = true;
    run(f, sandbox::Simulation::kStep);
    for (int k = 0; k < 120 && std::getenv("REDLINE_AIR_TRACE"); ++k) {
        if (k % 8 == 0) std::printf("    up %d: ias %.0f pitch %.1f alpha %.1f thr %.2f gear %.2f flaps %.0f | ground cabin %u hull %d v %.2f %.2f %.2f state %d pilot %d seat %d cabin %d feet local %.2f %.2f %.2f\n", k,
                    a->state.airspeed, glm::degrees(pitchOf(*a)), glm::degrees(a->state.alpha), a->state.throttleLever, a->state.gear, a->state.flapDegrees,
                    sim.aircraft().cabinOf(sim.player().groundBody()), int(sim.aircraft().isHull(sim.player().groundBody())),
                    sim.player().velocity().x - a->velocity.x, sim.player().velocity().y - a->velocity.y, sim.player().velocity().z - a->velocity.z,
                    int(sim.player().state()),
                    sim.playerAircraft() != nullptr, sim.seatAircraft() != nullptr, sim.cabinAircraft() != nullptr,
                    a->toLocal(sim.player().feet()).x, a->toLocal(sim.player().feet()).y, a->toLocal(sim.player().feet()).z);
        run(idle, sandbox::Simulation::kStep);
    }
    run(idle, 2.0f);
    check(sim.playerAircraft() == nullptr && sim.cabinAircraft() == a && sim.player().state() == sandbox::Player::State::OnFoot,
          "F in the air: up out of the seat, standing in the cockpit", int(sim.player().state()));
    auto local = [&]() { return a->toLocal(sim.player().feet()); };
    const glm::vec3 l0 = local();
    run(idle, 5.0f);
    const glm::vec3 l1 = local();
    const float flown = glm::length(a->position - start);
    check(flown > 700.0f, "the aircraft flew on meanwhile (m)", flown);
    check(glm::length(l1 - l0) < 0.6f, "carried along: he stands where he stood, in its frame (m)", glm::length(l1 - l0));
    check(l1.y > 1.9f && l1.y < 2.8f, "on the flight deck's floor (m above the origin)", l1.y);
    // Back along the deck toward the lounge (camera yaw: 0 looks -Z, pi/2 looks +X).
    const glm::vec3 aft = a->rotation * glm::vec3(0, 0, -1);
    sandbox::SimInput walk;
    walk.move = {0.0f, 1.0f};
    walk.walk = true;
    float worstOut = 0.0f;
    for (int i = 0; i < 6 * 60; ++i) {
        const glm::vec3 back = a->rotation * glm::vec3(0, 0, -1);
        walk.cameraYaw = std::atan2(back.x, -back.z);
        sim.update(walk, sandbox::Simulation::kStep);
        sim.takeMessages();
        worstOut = std::max(worstOut, std::abs(local().x) - 2.4f);
        if (std::getenv("REDLINE_AIR_TRACE") && i % 20 == 0)
            std::printf("    walk %d: local %.2f %.2f %.2f ground cabin %u state %d\n", i, local().x, local().y, local().z,
                        sim.aircraft().cabinOf(sim.player().groundBody()), int(sim.player().state()));
    }
    (void)aft;
    const glm::vec3 l2 = local();
    check(l2.z < l1.z - 3.0f, "walks aft along the upper deck (m)", l1.z - l2.z);
    check(sim.cabinAircraft() == a && worstOut <= 0.0f && l2.y > 1.9f && l2.y < 2.8f, "and stays inside the cabin (m past the wall)",
          worstOut);
    // A seat in the lounge.
    sim.seatPlayerInAircraft(*a, "seat_lounge");
    run(idle, 1.0f);
    check(sim.seatAircraft() == a && sim.aircraftSeat() == "seat_lounge", "sat in the lounge", 1.0);
    run(f, sandbox::Simulation::kStep);
    run(idle, 2.0f);
    check(sim.seatAircraft() == nullptr && sim.cabinAircraft() == a && sim.player().state() == sandbox::Player::State::OnFoot,
          "and up again, still aboard", int(sim.player().state()));
}

// The engine sounds: real recordings, mixed by phase; heard from where you are.
void audioChecks(int model)
{
    std::printf("Engine sounds\n");
    redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
    for (const char* s : {"aircraft/jet_idle", "aircraft/jet_roar", "aircraft/cabin_taxi", "aircraft/cabin_thrust",
                          "aircraft/cabin_climb", "aircraft/cabin_cruise", "aircraft/touchdown"}) {
        const redline::audio::ClipPtr c = bank.get(s);
        check(c && c->seconds() > 3.0f, std::string("a real recording: ") + s + " (s)", c ? double(c->seconds()) : 0.0);
    }
    using Mix = AircraftAudio::CabinMix;
    const Mix taxi = AircraftAudio::cabinMix(0.1f, true, 0.0f, 8.0f, 0.0f);
    check(taxi.taxi > 0.8f && taxi.thrust < 0.05f, "taxiing at idle: the cabin hums along (taxi share)", taxi.taxi);
    const Mix roll = AircraftAudio::cabinMix(0.95f, true, 0.0f, 40.0f, 0.0f);
    check(roll.thrust > 0.95f && roll.taxi < 0.05f, "take-off thrust on the runway: the roar (thrust share)", roll.thrust);
    const Mix up = AircraftAudio::cabinMix(0.9f, false, 60.0f, 120.0f, 0.0f);
    check(up.climb > 0.9f && up.thrust < 0.05f, "a minute into the climb: climb thrust (climb share)", up.climb);
    const Mix cruise = AircraftAudio::cabinMix(0.55f, false, 600.0f, 240.0f, 0.0f);
    check(cruise.cruise > 0.6f && cruise.climb < 0.4f, "thrust back in the air: cruise (cruise share)", cruise.cruise);
    const Mix rev = AircraftAudio::cabinMix(0.6f, true, 0.0f, 60.0f, 1.0f);
    check(rev.thrust > 0.7f, "reversers roaring on the rollout (thrust share)", rev.thrust);
    check(AircraftAudio::roarShare(0.05f) < 0.01f && AircraftAudio::roarShare(1.0f) > 0.99f,
          "outside: the whine at idle, the roar at take-off thrust", AircraftAudio::roarShare(1.0f));
    check(AircraftAudio::doppler(130.0f) > 1.4f && AircraftAudio::doppler(-130.0f) < 0.75f,
          "Doppler: higher coming, lower going (factor at 250 kt closing)", AircraftAudio::doppler(130.0f));

    redline::audio::AudioDevice mixer(false);
    AircraftAudio audio(mixer);
    Field f;
    Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
    f.air.ensureCabin(*a);
    const glm::vec3 right(-1.0f, 0.0f, 0.0f);
    const glm::vec3 beside = a->toWorld(glm::vec3(40.0f, 3.0f, 0.0f));
    audio.update(f.air, 0, beside, right, false);
    check(audio.outsidePlaying() == 0, "parked with nobody aboard: quiet", audio.outsidePlaying());
    // Someone at the controls, the levers up: heard outside, and loud.
    f.run(1.0f / 60.0f, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
    f.run(8.0f, [](Aircraft&, FlightInput& in) { in.throttleFull = true; in.brakes = 1.0f; });
    audio.update(f.air, 0, beside, right, false);
    check(audio.outsidePlaying() == 1, "at take-off thrust it's heard outside", audio.outsidePlaying());
    check(audio.cabinGain() == 0.0f, "and the cabin's sound isn't (standing outside)", audio.cabinGain());
    // From the lounge: the cabin plays, the roar inside it.
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const glm::vec3* lounge = info ? info->point("seat_lounge") : nullptr;
    const glm::vec3 seat = a->toWorld(lounge ? *lounge : glm::vec3(0.0f, 3.5f, 10.0f));
    audio.update(f.air, a->id, seat, right, false);
    check(audio.cabinGain() > 0.5f && audio.lastMix().thrust > 0.9f, "inside at take-off thrust: the cabin roars",
          audio.lastMix().thrust);
    // 4.5 km off it fades to almost nothing.
    audio.update(f.air, 0, a->position + glm::vec3(0.0f, 0.0f, 4500.0f), right, false);
    check(audio.outsidePlaying() == 0, "4.5 km off it's lost in the distance", audio.outsidePlaying());
    audio.update(f.air, a->id, seat, right, true);
    check(audio.cabinGain() == 0.0f, "paused: silent", audio.cabinGain());
}

} // namespace

int main()
{
    const int model = findAircraft("kestren-solstice");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Solstice pack not in this build: aircraft checks skipped\n");
        return 0;
    }
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;

    std::printf("Parked\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "the Solstice parks", 1.0);
        if (!a)
            return 1;
        f.run(3.0f); // settling onto its oleos
        const glm::vec3 start = a->position;
        f.run(10.0f);
        const float moved = glm::length(glm::vec2(a->position.x - start.x, a->position.z - start.z));
        check(moved < 0.05f, "brake set: it stays put (m)", moved);
        const float height = a->position.y;
        check(std::abs(height - (info->originAboveGround() - 0.22f)) < 0.12f, "it stands at its own height, legs squashed (m)",
              height);
        check(std::abs(glm::degrees(pitchOf(*a))) < 1.0f, "level, nose to tail (deg)", glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level, wing to wing (deg)", glm::degrees(bankOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == int(a->legs.size()), "every leg on the ground", touching);
        check(glm::length(a->velocity) < 0.02f, "settled (m/s)", glm::length(a->velocity));

        // Brake off at idle: a jet creeps (idle thrust is a few percent).
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(20.0f);
        const float creep = a->speed();
        check(creep > 0.3f && creep < 6.0f, "brake off at idle: it creeps forward (m/s)", creep);
        check((a->rotation * glm::vec3(0, 0, 1)).z > 0.99f && a->position.z > start.z, "the way its nose points", a->position.z);
        // Toe brakes stop it.
        f.run(6.0f, [](Aircraft&, FlightInput& in) { in.brakes = 1.0f; });
        check(a->speed() < 0.1f, "the brakes stop it (m/s)", a->speed());
    }

    std::printf("Taxi\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        // A little thrust to about 8 m/s (15 kt), then the tiller hard right.
        f.run(40.0f, [](Aircraft& a, FlightInput& in) {
            in.throttle = a.speed() < 8.0f ? 0.25f : -0.25f;
            in.throttle = std::clamp(in.throttle, -1.0f, 1.0f);
            if (a.state.throttleLever > 0.3f)
                in.throttle = -1.0f;
        });
        const float h0 = headingOf(*a);
        const float speed = a->speed();
        check(speed > 4.0f && speed < 14.0f, "taxiing at a walking-to-jogging 8-27 kt (m/s)", speed);
        f.run(12.0f, [](Aircraft& a, FlightInput& in) {
            in.tiller = 1.0f;
            in.throttle = a.speed() < 6.0f ? 0.2f : -0.3f;
            if (a.state.throttleLever > 0.3f)
                in.throttle = -1.0f;
        });
        const float turned = glm::degrees(wrap(headingOf(*a) - h0));
        check(turned > 25.0f, "tiller right: it turns right, nose wheel steering (deg)", turned);
        check(std::abs(glm::degrees(bankOf(*a))) < 3.0f, "turning on the ground it doesn't tip (deg)", glm::degrees(bankOf(*a)));
    }

    std::printf("Take-off\n");
    float liftoffAt = 0.0f, liftoffSpeed = 0.0f, climbRate = 0.0f;
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        for (int k = 0; k < 4; ++k) { // flaps 1 -> 5 -> 10 -> 20, a press each
            f.run(kDt, [](Aircraft&, FlightInput& in) { in.flaps = 1; });
            f.run(0.2f);
        }
        f.run(40.0f); // flaps out
        check(a->state.flapDegrees > 19.0f, "flaps 20 set (deg)", a->state.flapDegrees);
        const float startZ = a->position.z;
        bool rotated = false, off = false, tailStrike = false;
        float vr = 0.0f;
        f.run(90.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            const float ias = a.state.airspeed;
            if (!rotated && ias > 77.0f) {
                rotated = true;
                vr = ias;
            }
            // Rotate firmly toward 8 deg on the runway (clear of a tail strike), 12 once flying; wings level, on
            // the centreline with the rudder while rolling.
            if (rotated)
                hold(a, in, glm::radians(a.state.onGround ? 8.0f : 12.0f), 0.0f, a.state.onGround ? 14.0f : 6.0f);
            else
                in.roll = std::clamp(-2.0f * bankOf(a), -1.0f, 1.0f);
            if (a.state.onGround)
                in.yaw = std::clamp(0.06f * a.position.x - 2.0f * wrap(headingOf(a)), -1.0f, 1.0f);
            if (!off && !a.state.onGround && a.position.y > info->originAboveGround() + 1.0f) {
                off = true;
                liftoffAt = a.position.z - startZ;
                liftoffSpeed = ias;
            }
            if (a.position.y < 60.0f && a.toWorld(glm::vec3(0.0f, -0.6f, -30.0f)).y < 0.3f)
                tailStrike = true;
            if (off && a.position.y > 150.0f && a.state.gearLeverDown)
                in.gear = true;
            if (trace && int(f.time * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  x %6.0f  ias %5.1f kt  pitch %5.1f  alpha %5.1f  vy %5.1f  ground %d  thrust %4.0f kN  elev %5.2f\n", f.time,
                            a.position.z - startZ, ias / kKt, glm::degrees(pitchOf(a)), glm::degrees(a.state.alpha), a.velocity.y,
                            int(a.state.onGround), totalThrust(*aircraftCatalogue()[size_t(a.model)].flight, a.state, ias, a.position.y) / 1000.0f,
                            a.state.elevator);
        });
        check(rotated, "rotates near 150 kt (kt)", vr / kKt);
        check(off && liftoffAt < 3000.0f, "off the ground inside 3 km of runway (m)", liftoffAt);
        check(liftoffSpeed > 72.0f && liftoffSpeed < 92.0f, "lifts off at 140-180 kt (kt)", liftoffSpeed / kKt);
        climbRate = a->velocity.y;
        check(a->position.y > 400.0f, "climbing after 90 s (m)", a->position.y);
        check(climbRate > 5.0f, "climbing at more than 1000 ft/min (m/s)", climbRate);
        check(!a->state.gearLeverDown && a->state.gear < 0.05f, "gear up", a->state.gear);
        check(!a->state.stalled, "never stalled", 0.0);
        check(!tailStrike, "no tail strike", 0.0);
    }

    std::printf("Cruise, trimmed, hands off\n");
    (void)liftoffAt;
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 3000.0f, 0.0f}, 0.0f, 200.0f);
        check(a != nullptr, "spawns in the air", 1.0);
        a->state.throttleLever = 0.62f;
        a->state.n1.fill(0.62f);
        float lo = 1e9f, hi = -1e9f, worstBank = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput&) {
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            worstBank = std::max(worstBank, std::abs(bankOf(a)));
        });
        check(hi - lo < 300.0f, "holds its height within 300 m for a minute, hands off (m)", hi - lo);
        check(glm::degrees(worstBank) < 5.0f, "wings stay level (deg)", glm::degrees(worstBank));
        check(std::abs(a->state.airspeed - 200.0f * std::sqrt(airDensity(3000.0f) / 1.225f) / std::sqrt(airDensity(a->position.y) / 1.225f)) < 40.0f,
              "speed stays near where it was (m/s)", a->state.airspeed);

        // Full right aileron for 3 s: a 747 rolls about 10-15 deg/s.
        const float b0 = bankOf(*a);
        f.run(3.0f, [](Aircraft&, FlightInput& in) { in.roll = 1.0f; });
        const float rate = glm::degrees(bankOf(*a) - b0) / 3.0f;
        check(rate > 6.0f && rate < 25.0f, "full aileron right: rolls right at an airliner's rate (deg/s)", rate);
        f.run(15.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.02f); });
        check(std::abs(glm::degrees(bankOf(*a))) < 5.0f, "and back level again (deg)", glm::degrees(bankOf(*a)));

        // Right rudder: the nose yaws right.
        const float h0 = headingOf(*a);
        f.run(4.0f, [](Aircraft& a, FlightInput& in) {
            hold(a, in, 0.02f);
            in.yaw = 1.0f;
        });
        check(wrap(headingOf(*a) - h0) > glm::radians(1.0f), "right rudder: the nose goes right (deg)", glm::degrees(wrap(headingOf(*a) - h0)));

        // Pull: the nose comes up.
        f.run(10.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.02f); });
        const float p0 = pitchOf(*a);
        f.run(2.0f, [](Aircraft&, FlightInput& in) { in.pitch = 0.6f; });
        check(pitchOf(*a) > p0 + glm::radians(2.0f), "pull: the nose comes up (deg)", glm::degrees(pitchOf(*a) - p0));
    }

    std::printf("Stall\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 3000.0f, 0.0f}, 0.0f, 110.0f);
        a->state.throttleLever = 0.0f;
        a->state.n1.fill(0.0f);
        bool stalled = false;
        float lowest = 1e9f, stallSpeed = 0.0f;
        // Holding its height at idle while the speed bleeds away (about 1 g), until the wing lets go.
        f.run(60.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleIdle = true;
            const float ias = a.state.airspeed * std::sqrt(airDensity(a.position.y) / airDensity(0.0f));
            if (!stalled)
                hold(a, in, std::clamp(0.004f * (3000.0f - a.position.y) - 0.02f * a.velocity.y, -0.1f, 0.4f));
            if (!stalled && a.state.stalled) {
                stalled = true;
                stallSpeed = ias;
            }
            lowest = std::min(lowest, ias);
        });
        check(stalled, "held level at idle it slows and stalls", lowest / kKt);
        check(stallSpeed > 55.0f && stallSpeed < 85.0f, "at a real clean 1 g stall speed, 105-165 kt (kt)", stallSpeed / kKt);
        check(pitchOf(*a) < glm::radians(5.0f), "and the nose drops (deg)", glm::degrees(pitchOf(*a)));
    }

    std::printf("Same every run\n");
    {
        glm::vec3 p[2];
        for (int r = 0; r < 2; ++r) {
            Field f;
            Aircraft* a = f.air.spawnFlying(model, {0.0f, 2000.0f, 0.0f}, 0.3f, 150.0f);
            a->state.throttleLever = 0.6f;
            a->state.n1.fill(0.6f);
            f.run(20.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.05f, 0.3f); });
            p[r] = a->position;
        }
        check(glm::length(p[0] - p[1]) < 1e-3f, "two runs end in the same place (m)", glm::length(p[0] - p[1]));
    }

    audioChecks(model);
    gameChecks(model);

    std::printf(g_failures ? "%d aircraft check(s) failed\n" : "All aircraft checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
