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
#include "airport/Airport.h"
#include "aircraft/Airship.h"
#include "aircraft/Rotorcraft.h"
#include "aircraft/AircraftAudio.h"
#include "aircraft/AircraftPacks.h"
#include "aircraft/AircraftView.h"
#include "aircraft/FlightModel.h"
#include "services/HeliDamage.h"
#include "services/HelicopterModel.h"
#include "Simulation.h"
#include "World.h"

#include <map>
#include <redline/Audio.h>
#include <redline/Mesh.h>
#include <redline/SoundBank.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <thread>
#include <vector>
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
    bool hands = true; // someone at the controls (false: the crew's pilot, or nobody)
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
                a->piloted = hands; // someone at the controls (left alone, an aircraft shuts down)
                if (!hands)
                    continue;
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
glm::vec2 xzOf(const glm::vec3& v) { return {v.x, v.z}; }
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
// Walking through a walkable airliner in flight: up from the captain's seat, aft along its floor (floorLo..floorHi
// above the origin, the walls `halfWidth` out), into a seat and up again.
void gameChecks(int model, float floorLo = 1.9f, float floorHi = 2.8f, float halfWidth = 2.4f, const char* seat = "seat_lounge",
                const char* deck = "the flight deck's floor", const char* along = "walks aft along the upper deck")
{
    using namespace sandbox;
    std::printf("Walking through it in flight\n");
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sandbox::SimInput idle;
    Aircraft* a = nullptr;
    auto run = [&](const SimInput& in, float seconds) {
        for (int i = 0; i < int(seconds * 60.0f + 0.5f); ++i) {
            sim.update(in, sandbox::Simulation::kStep);
            sim.takeMessages();
            if (a && std::getenv("REDLINE_AIR_TRACE") && i % 30 == 0)
                std::printf("      run: st %d ly %.2f gentle %d wind %.1f %.1f %.1f ias %.1f pitch %.1f bank %.1f vs %.1f lever %.2f alpha %.1f %s\n", int(sim.player().state()), a->toLocal(sim.player().feet()).y, int(a->pilot.gentle), sim.aircraft().windAt(a->position).x, sim.aircraft().windAt(a->position).y, sim.aircraft().windAt(a->position).z, a->state.airspeed,
                            glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), a->velocity.y, a->state.throttleLever,
                            glm::degrees(a->state.alpha), pilotPhaseName(a->pilot.phase()));
        }
    };
    a = sim.aircraft().spawnFlying(model, {850.0f, 900.0f, -400.0f}, 1.5708f, 130.0f);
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
    check(a->pilot.flying() && !a->piloted, "and the crew's pilot has the aircraft", int(a->pilot.phase()));
    auto local = [&]() { return a->toLocal(sim.player().feet()); };
    const glm::vec3 l0 = local();
    run(idle, 5.0f);
    const glm::vec3 l1 = local();
    const float flown = glm::length(a->position - start);
    check(flown > 700.0f, "the aircraft flew on meanwhile (m)", flown);
    check(glm::length(l1 - l0) < 0.6f, "carried along: he stands where he stood, in its frame (m)", glm::length(l1 - l0));
    check(l1.y > floorLo && l1.y < floorHi, (std::string("on ") + deck + " (m above the origin)").c_str(), l1.y);
    // Back along the deck toward the lounge (camera yaw: 0 looks -Z, pi/2 looks +X).
    const glm::vec3 aft = a->rotation * glm::vec3(0, 0, -1);
    sandbox::SimInput walk;
    walk.move = {0.0f, 1.0f};
    walk.walk = true;
    float worstOut = 0.0f;
    int roseAt = -1; // the first frame his feet were up off the deck (a step, a cargo lock): where, for a failure
    glm::vec3 roseWhere(0.0f);
    for (int i = 0; i < 6 * 60; ++i) {
        const glm::vec3 back = a->rotation * glm::vec3(0, 0, -1);
        walk.cameraYaw = std::atan2(back.x, -back.z);
        sim.update(walk, sandbox::Simulation::kStep);
        sim.takeMessages();
        worstOut = std::max(worstOut, std::abs(local().x) - halfWidth);
        if (roseAt < 0 && local().y > l1.y + 0.2f)
            roseAt = i, roseWhere = local();
        if (std::getenv("REDLINE_AIR_TRACE") && i % 20 == 0)
            std::printf("    walk %d: local %.2f %.2f %.2f ground cabin %u hull %d body %u state %d pitch %.1f bank %.1f vs %.1f\n", i, local().x, local().y, local().z,
                        sim.aircraft().cabinOf(sim.player().groundBody()), int(sim.aircraft().isHull(sim.player().groundBody())),
                        sim.player().groundBody().GetIndexAndSequenceNumber(), int(sim.player().state()), glm::degrees(pitchOf(*a)),
                        glm::degrees(bankOf(*a)), a->velocity.y), std::printf("      ias %.1f lever %.2f n1 %.2f alpha %.1f phase %s\n", a->state.airspeed, a->state.throttleLever, a->state.n1[0], glm::degrees(a->state.alpha), pilotPhaseName(a->pilot.phase()));
    }
    (void)aft;
    const glm::vec3 l2 = local();
    check(l2.z < l1.z - 3.0f, (std::string(along) + " (m)").c_str(), l1.z - l2.z);
    // On the deck, or up a step off it (Windows once had him 0.44 m up on something 8 m aft in the Cloudbreak):
    // not through the floor, not out through the roof.
    const bool aboard = sim.cabinAircraft() == a && worstOut <= 0.0f && l2.y > floorLo && l2.y < floorHi + 0.5f;
    if (!aboard || l2.y >= floorHi)
        std::printf("    (in its cabin %d, state %d, feet local %.2f %.2f %.2f, deck %.2f..%.2f, worst past the wall %.2f; up off the deck from frame %d at %.2f %.2f %.2f)\n",
                    int(sim.cabinAircraft() == a), int(sim.player().state()), l2.x, l2.y, l2.z, floorLo, floorHi, worstOut, roseAt,
                    roseWhere.x, roseWhere.y, roseWhere.z);
    check(aboard, "and stays inside the cabin (m past the wall)", worstOut);
    // A seat in the cabin.
    sim.seatPlayerInAircraft(*a, seat);
    run(idle, 1.0f);
    check(sim.seatAircraft() == a && sim.aircraftSeat() == seat, (std::string("sat in ") + seat).c_str(), 1.0);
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

    // How loud it really plays: the mix rendered as the speakers get it (master volume, soft limiter).
    // dB below full scale (RMS), and the loudest sample before the limiter (1 = where it starts squashing).
    struct Level {
        float rmsDb, peak;
    };
    auto listen = [&](uint32_t aboard, const glm::vec3& at) {
        audio.update(f.air, aboard, at, right, false);
        std::vector<float> buf(size_t(48000) * 2);
        mixer.mix(buf.data(), 9600); // let the gains settle
        mixer.mix(buf.data(), 48000);
        double e = 0.0;
        float peak = 0.0f;
        for (float v : buf) {
            e += double(v) * v;
            peak = std::max(peak, std::fabs(v));
        }
        const float in = std::atanh(std::min(peak, 0.9999f)) / mixer.masterVolume.load();
        return Level{float(10.0 * std::log10(e / double(buf.size()) + 1e-12)), in};
    };
    const bool airliner = aircraftCatalogue()[size_t(model)].kind == AircraftKind::Airliner;
    const glm::vec3 behind = a->toWorld(glm::vec3(0.0f, 2.0f, -60.0f)), ahead = a->toWorld(glm::vec3(0.0f, 2.0f, 60.0f));
    std::printf("    N1 %.2f\n", AircraftAudio::meanN1(*a));
    const Level loudBehind = listen(0, behind), loudAhead = listen(0, ahead), loudBeside = listen(0, beside);
    const Level loudCabin = listen(a->id, seat);
    const Level loudFar = listen(0, a->toWorld(glm::vec3(0.0f, 2.0f, -1000.0f)));
    std::printf("    levels at take-off thrust: 60 m behind %.1f dB (peak %.2f), ahead %.1f, beside %.1f, cabin %.1f "
                "(peak %.2f), 1 km behind %.1f\n",
                loudBehind.rmsDb, loudBehind.peak, loudAhead.rmsDb, loudBeside.rmsDb, loudCabin.rmsDb, loudCabin.peak,
                loudFar.rmsDb);
    check(loudBehind.rmsDb > (airliner ? -14.5f : -19.0f),
          airliner ? "four engines at take-off thrust, 60 m behind: a real roar (dBFS)"
                   : "at take-off thrust, 60 m behind: loud (dBFS)",
          loudBehind.rmsDb);
    check(loudBehind.peak < 1.25f, "and it doesn't clip: the limiter barely touches it (peak before it)", loudBehind.peak);
    check(loudBehind.rmsDb > loudAhead.rmsDb + 2.5f, "louder behind the engines than ahead of them (dB)",
          loudBehind.rmsDb - loudAhead.rmsDb);
    check(loudCabin.rmsDb > -19.0f && loudCabin.peak < 1.25f, "in the cabin at take-off thrust: a deep, big roar, unclipped (dBFS)",
          loudCabin.rmsDb);
    check(loudFar.rmsDb > -40.0f && loudFar.rmsDb < loudBehind.rmsDb - 10.0f, "a kilometre off: still heard, far quieter (dBFS)",
          loudFar.rmsDb);
    // Back to idle: the spool down is plain to hear.
    f.run(25.0f, [](Aircraft&, FlightInput& in) {
        in.throttleFull = false;
        in.throttleIdle = true;
        in.brakes = 1.0f;
    });
    const Level idleBehind = listen(0, a->toWorld(glm::vec3(0.0f, 2.0f, -60.0f)));
    std::printf("    at idle 60 m behind %.1f dB (N1 %.2f)\n", idleBehind.rmsDb, AircraftAudio::meanN1(*a));
    check(loudBehind.rmsDb > idleBehind.rmsDb + 8.0f, "take-off thrust is far louder than idle (dB)", loudBehind.rmsDb - idleBehind.rmsDb);
}

// The crew's pilot: a whole flight from a runway's end, round a route and back down onto the runway, stopped
// on it; with the controls taken from it in flight and handed back.
void pilotChecks(int model)
{
    std::printf("The crew's pilot\n");
    const FlightSpec& spec = *aircraftCatalogue()[size_t(model)].flight;
    const float vapp = Pilot::approachSpeed(spec);
    const AircraftKind kind = aircraftCatalogue()[size_t(model)].kind;
    if (kind == AircraftKind::Airliner && spec.propPower > 0.0f)
        check(vapp > 48.0f && vapp < 62.0f, "approach speed with landing flaps: a turboprop commuter's 95-120 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::Airliner && spec.mass < 45000.0f)
        check(vapp > 59.0f && vapp < 72.0f, "approach speed with landing flaps: a regional jet's 115-140 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::Airliner)
        check(vapp > 70.0f && vapp < 85.0f, "approach speed with landing flaps: an airliner's 135-165 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.tailwheel && spec.mass < 1400.0f)
        check(vapp > 33.0f && vapp < 44.0f, "approach speed: an aerobatic two-seater's 65-85 kt, no flaps (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.rocketBurn > 0.0f)
        check(vapp > 41.0f && vapp < 72.0f, "approach speed: a rocket plane's glide in, 80-140 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.mass > 60000.0f)
        check(vapp > 57.0f && vapp < 85.0f, "approach speed: a heavy freighter's 110-165 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.mass > 4000.0f)
        check(vapp > 46.0f && vapp < 70.0f, "approach speed: a heavy turboprop's 90-135 kt, on short wings (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.mass < 400.0f)
        check(vapp > 7.0f && vapp < 18.0f, "approach speed: an ultralight's or the 1903 flyer's 14-35 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.mass < 800.0f && spec.fixedGear == false)
        check(vapp > 20.0f && vapp < 33.0f, "approach speed with landing flaps: a light sport aircraft's 40-65 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane && spec.mass > 1400.0f)
        check(vapp > 31.0f && vapp < 52.0f, "approach speed with landing flaps: a light twin's or trainer's 60-100 kt (kt)", vapp / kKt);
    else if (kind == AircraftKind::LightPlane)
        check(vapp > 25.0f && vapp < 36.0f, "approach speed with landing flaps: a light single's 50-70 kt (kt)", vapp / kKt);
    else
        check(vapp > 57.0f && vapp < 72.0f, "approach speed with landing flaps: a business jet's 110-140 kt (kt)", vapp / kKt);
    Field f;
    f.hands = false;
    Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
    f.run(2.0f);
    const float wheels = airPackInfo(aircraftCatalogue()[size_t(model)].slug)->originAboveGround(); // origin over the wheels
    FlightPlan plan;
    plan.hasDeparture = plan.hasArrival = true;
    plan.departure.name = plan.arrival.name = "36";
    plan.departure.start = plan.arrival.start = {0.0f, 0.0f, -3000.0f};
    plan.departure.end = plan.arrival.end = {0.0f, 0.0f, 600.0f};
    // (A light aircraft's route at its own speeds, a third the size.)
    const float k = kind == AircraftKind::LightPlane ? 0.35f : 1.0f, v = std::min(115.0f, spec.cruiseSpeed);
    plan.route = {{{0.0f, 12000.0f * k}, 600.0f, v, "north"},
                  {{-10000.0f * k, 4000.0f * k}, 900.0f, v + 10.0f * k, "west"},
                  {{-6000.0f * k, -20000.0f * k}, 700.0f, v, "south"}};
    a->pilot.fly(*a, plan);
    check(a->pilot.phase() == PilotPhase::LineUp, "lined up on the runway, it gets ready", int(a->pilot.phase()));
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    int reached = 0, order = 0;
    bool inOrder = true, stalled = false, airborne = false, handed = false, tookBack = false;
    float liftoffZ = 0.0f, worstBank = 0.0f, lowestEnRoute = 1e9f, touchZ = 0.0f, touchX = 0.0f, sink = 0.0f;
    float gsErr = 0.0f, locErr = 0.0f;
    bool sawFinal = false, touched = false;
    PilotPhase last = a->pilot.phase();
    float handedAt = -1.0f;
    for (int i = 0; i < 60 * 1500 && !(a->pilot.phase() == PilotPhase::Parked && a->speed() < 0.3f); ++i) {
        f.run(kDt);
        const PilotPhase ph = a->pilot.phase();
        const int r = a->pilot.takeReached();
        if (r >= 0) {
            ++reached;
            inOrder = inOrder && r == order;
            order = r + 1;
        }
        if (!airborne && !a->state.onGround && a->sinceGround > 1.0f) { // (flying: not a hop off a bump in the roll)
            airborne = true;
            liftoffZ = a->position.z - glm::dot(a->velocity, glm::vec3(0, 0, 1)) * a->sinceGround + 3000.0f;
        }
        // (In the air: a taildragger sat on its tail wheel has its wing past the stall, as the real ones do.)
        const bool stallNow = a->state.stalled && !a->state.onGround;
        if (trace && stallNow && !stalled)
            std::printf("    STALLED t %.1f %s ias %.1f alpha %.1f ground %d\n", f.time, pilotPhaseName(ph), a->state.airspeed,
                        glm::degrees(a->state.alpha), int(a->state.onGround));
        stalled = stalled || stallNow;
        if (ph == PilotPhase::Route && handedAt > 0.0f && f.time > handedAt + 90.0f) {
            worstBank = std::max(worstBank, std::abs(std::asin(std::clamp(-(a->rotation * glm::vec3(-1, 0, 0)).y, -1.0f, 1.0f))));
            lowestEnRoute = std::min(lowestEnRoute, a->position.y);
        }
        // Teo takes the controls for half a minute over the first leg's end, then hands them back.
        if (!handed && reached == 1) {
            handed = true;
            a->pilot.standDown();
            f.hands = true;
            const float held = std::asin(std::clamp((a->rotation * glm::vec3(0, 0, 1)).y, -1.0f, 1.0f));
            f.run(30.0f, [held](Aircraft& a, FlightInput& in) { hold(a, in, held, 0.0f); });
            f.hands = false;
            a->pilot.resume(*a);
            tookBack = a->pilot.phase() == PilotPhase::Route;
            handedAt = f.time;
        }
        // On final 2 km out: on the centreline and the glide path.
        const float out = -(a->position.z - (-3000.0f + 300.0f));
        if (ph == PilotPhase::Approach && !sawFinal && out < 2000.0f && out > 0.0f) {
            sawFinal = true;
            locErr = std::abs(a->position.x);
            gsErr = std::abs(a->position.y - (wheels + out * 0.0524f));
        }
        if (!touched && airborne && a->state.onGround) {
            touched = true;
            touchZ = a->position.z + 3000.0f;
            touchX = a->position.x;
            sink = a->touchdownSink;
        }
        if (trace && (ph != last || i % 600 == 0))
            std::printf("    t %6.0f %-14s x %7.0f z %7.0f y %6.0f ias %5.1f vs %5.1f bank %5.1f flaps %.0f gear %.2f lever %.2f leg %d\n",
                        f.time, pilotPhaseName(ph), a->position.x, a->position.z, a->position.y, a->state.airspeed, a->velocity.y,
                        glm::degrees(std::asin(std::clamp(-(a->rotation * glm::vec3(-1, 0, 0)).y, -1.0f, 1.0f))),
                        a->state.flapDegrees, a->state.gear, a->state.throttleLever, a->pilot.leg());
        if (trace && ph == PilotPhase::Approach && i % 120 == 0)
            std::printf("      appr hdg %6.2f beta %5.2f yaw %5.2f roll %5.2f rud %5.3f ail %5.3f\n", glm::degrees(headingOf(*a)), glm::degrees(a->state.beta),
                        a->input.yaw, a->input.roll, a->state.rudder, a->state.aileronL);
        if (trace && ph == PilotPhase::Flare && i % 10 == 0)
            std::printf("      flare t %6.1f agl %5.2f vs %5.2f pitch %5.2f ias %5.1f lever %.2f alpha %5.1f gnd %d\n", f.time,
                        a->position.y - wheels, a->velocity.y, glm::degrees(pitchOf(*a)), a->state.airspeed, a->state.throttleLever,
                        glm::degrees(a->state.alpha), int(a->state.onGround));
        if (trace && (ph == PilotPhase::Rollout || ph == PilotPhase::Parked) && i % 30 == 0) {
            const glm::vec3 fw = a->rotation * glm::vec3(0, 0, 1);
            std::printf("      roll t %6.1f x %6.2f vx %6.2f hdg %6.2f nw %6.3f yaw %5.2f rud %5.2f brakes %.2f rev %.2f wy %.3f\n", f.time, a->position.x,
                        a->velocity.x, glm::degrees(-std::atan2(fw.x, fw.z)), a->state.nosewheel, a->input.yaw, a->state.rudder,
                        a->state.brakes, a->state.reverse, a->angularVelocity.y);
        }
        last = ph;
    }
    check(airborne && liftoffZ < 3000.0f, "takes off inside 3 km of runway (m)", liftoffZ);
    if (spec.mass / spec.wingArea < 8.0f) {
        // The 1903 flyer: a hop down the runway in ground effect (its longest flight was 260 m in 59 s), down on
        // its skids, stopped.
        check(touched && touchZ - liftoffZ > 200.0f, "flies a hop down the runway, a few metres up (m in the air)", touchZ - liftoffZ);
        check(!stalled, "never stalls", 0.0);
        check(touched && sink < 3.0f, "a firm, safe touchdown on its skids (m/s sink)", sink);
        check(touched && std::abs(touchX) < 8.0f, "on the centreline (m off)", touchX);
        check(a->pilot.phase() == PilotPhase::Parked && a->speed() < 0.5f, "slides to a stop", a->speed());
        check(a->position.z < 600.0f && std::abs(a->position.x) < 25.0f, "on the runway still (m from its far end)", 600.0f - a->position.z);
        f.run(3.0f);
        check(a->state.parkingBrake, "parking brake set", 0.0);
        return;
    }
    check(reached == 3 && inOrder, "flies the route, every waypoint in order (reached)", reached);
    check(tookBack, "Teo takes the controls in flight and hands them back: the pilot flies on", 0.0);
    check(glm::degrees(worstBank) < 32.0f, "banks like an airliner, 25-30 deg at most (deg)", glm::degrees(worstBank));
    check(lowestEnRoute > 450.0f, "stays up at the route's heights (lowest m, from 90 s after the hand-back)", lowestEnRoute);
    check(!stalled, "never stalls", 0.0);
    // (A light aircraft turns onto its short final only a few km out, still settling onto the line.)
    check(sawFinal && locErr < (kind == AircraftKind::LightPlane ? 40.0f : 25.0f), "2 km out: on the centreline (m off)", locErr);
    check(sawFinal && gsErr < 40.0f, "and on the 3 deg glide path (m off)", gsErr);
    check(touched && touchZ > 0.0f && touchZ < 1500.0f, "touches down in the touchdown zone (m past the threshold)", touchZ);
    check(touched && std::abs(touchX) < 8.0f, "on the centreline (m off)", touchX);
    check(touched && sink < 3.0f, "a firm, safe touchdown (m/s sink)", sink);
    check(a->pilot.phase() == PilotPhase::Parked && a->speed() < 0.5f, "rolls out and stops", a->speed());
    check(a->position.z < 600.0f && std::abs(a->position.x) < 25.0f, "on the runway still (m from its far end)", 600.0f - a->position.z);
    f.run(3.0f);
    check(a->state.parkingBrake, "parking brake set", 0.0);
}

} // namespace

// The aircraft loader (AircraftView) never frees a mesh it handed out for this frame's draw list: a pack read a
// second time while the first was still going onto the card a few meshes a frame put every mesh up again and freed
// the ones drawn (the same bug crashed the showroom's boats on vvslov's PC, 12-26). One mesh onto a stand-in "card"
// a frame, the Solstice drawn close every frame, every mesh drawn still alive after each update.
struct StandInGpu final : redline::GpuMesh {
    void updateVertices(const redline::Vertex*, size_t) override {}
};
struct StandInUploader final : redline::MeshUploader {
    std::unique_ptr<redline::GpuMesh> upload(const redline::MeshData&, redline::MeshUsage) override { return std::make_unique<StandInGpu>(); }
};

void loaderChecks(int model)
{
    std::printf("Loader: no mesh freed while drawn\n");
    StandInUploader uploader;
    redline::setMeshUploader(&uploader);
    int freedWhileDrawn = 0, frames = 0;
    bool ready = false;
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        AircraftView view;
        std::vector<redline::MeshInstance> out;
        const auto start = std::chrono::steady_clock::now();
        while (a && !view.fullModelReady(model) && std::chrono::steady_clock::now() - start < std::chrono::seconds(240)) {
            out.clear();
            view.draw(out, f.air, *a, 15.0f, false, float(frames) / 60.0f);
            view.update(1.0f / 60.0f, 1.0e-9); // one mesh a frame: the upload spans many frames
            for (const redline::MeshInstance& i : out)
                freedWhileDrawn += (i.mesh && !redline::meshAlive(i.mesh)) || (i.shadowMesh && !redline::meshAlive(i.shadowMesh));
            ++frames;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ready = view.fullModelReady(model);
    }
    check(ready, "the full model comes in a mesh a frame (frames)", frames);
    check(freedWhileDrawn == 0, "no mesh drawn was freed that frame", freedWhileDrawn);
    redline::setMeshUploader(nullptr);
}

// The way a person walks from the door to the controls in the aircraft boarded up their own ladders (aircraft
// frame: points on the floors and stairs, in order).
struct LadderRoute {
    const char* way = "";
    struct Point {
        glm::vec3 at;
    };
    std::vector<Point> toSeat;
};
const LadderRoute& ladderRoute(const std::string& slug)
{
    static const std::map<std::string, LadderRoute> routes = {
        {"kestren-overcast",
         {"across the hold, up the stair to the crew rest, forward through the doorway",
          {{{1.9f, -2.85f, 26.2f}}, {{0.85f, -2.85f, 25.8f}}, {{0.85f, 1.70f, 20.7f}}, {{0.0f, 1.70f, 20.7f}}, {{0.0f, 1.70f, 24.0f}},
           {{0.45f, 1.70f, 26.6f}}}}},
        {"kestren-permafrost",
         {"up the steps across the entry onto the flight deck",
          {{{1.3f, -1.92f, 9.6f}}, {{-0.17f, -0.38f, 9.6f}}, {{-0.1f, -0.38f, 10.35f}}, {{0.7f, -0.38f, 10.45f}},
           {{0.75f, -0.38f, 11.3f}}}}},
        {"kestren-downburst",
         {"down the steps into the hatch well and up again, forward to the navigators' console",
          {{{0.0f, -1.28f, 14.55f}}, {{0.0f, -0.48f, 16.2f}}, {{0.0f, -0.48f, 17.95f}}}}},
    };
    static const LadderRoute none;
    const auto it = routes.find(slug);
    return it == routes.end() ? none : it->second;
}

// In the game: its cabin is too low to stand in, so Teo climbs aboard at the door into the pilot's seat, goes back
// to a cabin seat in the air (the crew's pilot flies), comes forward again, and climbs out once it's parked.
void zephyrineGameChecks(int model, const char* name = "Zephyrine", float flySpeed = 120.0f, float flyLever = 0.6f, bool inAir = true)
{
    using namespace sandbox;
    std::printf("%s: aboard in the game\n", name);
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sandbox::SimInput idle, f;
    f.enterExit = true;
    auto run = [&](const SimInput& in, float seconds) {
        for (int i = 0; i < std::max(1, int(seconds * 60.0f + 0.5f)); ++i) {
            sim.update(in, sandbox::Simulation::kStep);
            sim.takeMessages();
        }
    };
    sim.dropPlayerAt(850.0f, -615.2f, 1.5708f);
    run(idle, 1.0f);
    Aircraft* a = sim.parkAircraft(model, {850.0f, -640.0f}, 1.5708f);
    check(a != nullptr, "parked by the road", 1.0);
    if (!a)
        return;
    run(idle, 2.0f);
    // A blimp needs room: an open spot where it sits on its wheel, level (the first one found of a few).
    const AircraftKind kind = sim.aircraft().design(*a).kind;
    if (kind == AircraftKind::Airship || kind == AircraftKind::LightPlane || kind == AircraftKind::Helicopter) {
        // (And for a big one, 73 m of wing: Kaskaw International's runway 09C.)
        const glm::vec2 tries[] = {{300.0f, 2600.0f}, {-2600.0f, 300.0f}, {1800.0f, 2200.0f}, {-1500.0f, -1500.0f}, {2300.0f, 4380.0f}};
        for (const glm::vec2& t : tries) {
            // (On the ground itself: not sat level on something by the road, a shelter's roof or the like.)
            // (Measured from its wheels' bottoms: the big ones' origin stands higher, the Overcast's 5.5 m.)
            float wheelsDown = 0.0f;
            for (const auto& leg : sim.aircraft().design(*a).legs)
                wheelsDown = std::max(wheelsDown, -(leg.axle.y - leg.radius));
            const float onLand = a->position.y - world->groundHeight({a->position.x, a->position.z}) - std::max(0.0f, wheelsDown - 1.25f);
            if (a->state.onGround && a->position.y > -0.3f && onLand < 2.5f && a->speed() < 0.2f && std::abs(glm::degrees(bankOf(*a))) < 3.0f &&
                std::abs(glm::degrees(pitchOf(*a) - sim.aircraft().design(*a).flight->restPitch)) < 6.0f)
                break;
            sim.aircraft().remove(a->id);
            sim.dropPlayerAt(t.x, t.y + 40.0f, 0.0f);
            run(idle, 0.5f);
            a = sim.parkAircraft(model, t, 0.0f);
            run(idle, 4.0f);
            if (std::getenv("REDLINE_AIR_TRACE"))
                std::printf("    tried %.0f %.0f: y %.2f pitch %.1f bank %.1f speed %.2f on ground %d\n", t.x, t.y, a->position.y,
                            glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), a->speed(), int(a->state.onGround));
        }
        if (std::getenv("REDLINE_AIR_TRACE"))
            std::printf("    moored at %.0f %.0f: y %.2f pitch %.1f bank %.1f on ground %d\n", a->position.x, a->position.z, a->position.y,
                        glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), int(a->state.onGround));
        check(a->state.onGround && std::abs(glm::degrees(bankOf(*a))) < 3.0f, "parked on open ground, level on its wheels", 1.0);
    }
    const glm::vec3 spot = a->toWorld(sim.aircraft().design(*a).doorOutside);
    sim.dropPlayerAt(spot.x, spot.z, 0.0f, spot.y + 2.5f);
    run(idle, 2.0f); // (a helicopter's door takes a moment to swing open)
    check(sim.aircraftPrompt().find("climb aboard") != std::string::npos, "at its door: \"F: climb aboard\"", 1.0);
    if (std::getenv("REDLINE_AIR_TRACE"))
        std::printf("    prompt '%s' feet %.2f %.2f %.2f spot %.2f %.2f %.2f door %.2f\n", sim.aircraftPrompt().c_str(),
                    sim.player().feet().x, sim.player().feet().y, sim.player().feet().z, spot.x, spot.y, spot.z, a->door);
    run(f, sandbox::Simulation::kStep);
    run(idle, 1.0f);
    if (sim.aircraft().design(*a).ladder) {
        // A cabin you walk in, boarded up its own ladder: up onto the sill, then on foot to the controls by the
        // way a person goes (its stairs and steps), sat in the captain's seat, and back to the door and down.
        check(sim.cabinAircraft() == a && sim.player().state() == Player::State::OnFoot && !sim.seatAircraft(),
              "F: up its ladder, standing inside the door", int(sim.player().state()));
        const auto& route = ladderRoute(sim.aircraft().design(*a).slug);
        auto local = [&]() { return a->toLocal(sim.player().feet()); };
        auto walkTo = [&](const glm::vec3& goal, float seconds) {
            sandbox::SimInput walk;
            walk.move = {0.0f, 1.0f};
            walk.walk = true;
            float best = 1e9f;
            if (std::getenv("REDLINE_AIR_TRACE"))
                std::printf("    walk to %.2f %.2f %.2f from %.2f %.2f %.2f\n", goal.x, goal.y, goal.z, local().x, local().y, local().z);
            for (int i = 0; i < int(seconds * 60.0f); ++i) {
                const glm::vec3 l = local();
                const float d = glm::length(glm::vec2(goal.x - l.x, goal.z - l.z));
                best = std::min(best, d);
                if (d < 0.25f && std::abs(l.y - goal.y) < 0.5f)
                    break;
                const glm::vec3 to = a->rotation * glm::normalize(glm::vec3(goal.x - l.x, 0.0f, goal.z - l.z));
                walk.cameraYaw = std::atan2(to.x, -to.z);
                sim.update(walk, sandbox::Simulation::kStep);
                sim.takeMessages();
                if (std::getenv("REDLINE_AIR_TRACE") && i % 30 == 0)
                    std::printf("    to %.2f %.2f %.2f: at %.2f %.2f %.2f state %d cabin %d\n", goal.x, goal.y, goal.z, l.x, l.y, l.z,
                                int(sim.player().state()), sim.cabinAircraft() == a);
            }
            run(idle, 0.3f);
            const glm::vec3 l = local();
            return glm::length(glm::vec2(goal.x - l.x, goal.z - l.z)) < 0.45f && std::abs(l.y - goal.y) < 0.5f &&
                   sim.cabinAircraft() == a && sim.player().state() == Player::State::OnFoot;
        };
        bool ok = true;
        size_t reached = 0;
        for (const auto& w : route.toSeat) {
            if (!(ok = walkTo(w.at, 12.0f)))
                break;
            ++reached;
        }
        check(ok, (std::string("walks from the door to the controls: ") + route.way + " (points reached)").c_str(), double(reached));
        run(f, sandbox::Simulation::kStep);
        run(idle, 1.0f);
        check(sim.playerAircraft() == a, "F by it: in the captain's seat", sim.playerAircraft() == a);
        run(f, sandbox::Simulation::kStep);
        run(idle, 1.5f);
        check(sim.cabinAircraft() == a && sim.player().state() == Player::State::OnFoot && !sim.seatAircraft(),
              "F: up out of the seat, still aboard", int(sim.player().state()));
        ok = true;
        reached = 0;
        for (auto it = route.toSeat.rbegin(); it != route.toSeat.rend(); ++it) {
            if (!(ok = walkTo(it->at, 12.0f)))
                break;
            ++reached;
        }
        ok = ok && walkTo(sim.aircraft().design(*a).doorSill, 8.0f);
        check(ok, "and back to the door the same way (points reached)", double(reached));
        check(sim.aircraftPrompt() == "F: climb down", "by the door: \"F: climb down\"", 1.0);
        run(f, sandbox::Simulation::kStep);
        run(idle, 1.5f);
        check(sim.player().state() == Player::State::OnFoot && !sim.cabinAircraft(), "F: down its ladder, out", int(sim.player().state()));
        const float awayL = glm::length(glm::vec2(sim.player().feet().x - spot.x, sim.player().feet().z - spot.z));
        check(awayL < 1.5f, "and stands by its door (m)", awayL);
    } else {
    check(sim.playerAircraft() == a, "F: in the pilot's seat", sim.playerAircraft() == a);
    if (kind == AircraftKind::Airship) {
        // Off its mast at the controls, the wind rocks a blimp on its wheel and drifts it along: caught bobbing
        // just off the wheel at walking pace, F still climbs out (it took him to the other seat: Windows CI 01-02).
        sim.physics().bodies().SetLinearVelocity(a->body, JPH::Vec3(1.2f, 0.5f, 0.4f));
        { JPH::BodyInterface& bi = sim.physics().bodies(); bi.SetPosition(a->body, bi.GetPosition(a->body) + JPH::Vec3(0.0f, 0.6f, 0.0f), JPH::EActivation::Activate); }
        sim.update(idle, sandbox::Simulation::kStep);
        sim.takeMessages();
        if (std::getenv("REDLINE_AIR_TRACE"))
            std::printf("    nudged: on ground %d speed %.2f\n", int(a->state.onGround), a->speed());
    }
    run(f, sandbox::Simulation::kStep);
    run(idle, 1.5f);
    check(sim.player().state() == Player::State::OnFoot && !sim.seatAircraft(), "F on the ground: climbs out", int(sim.player().state()));
    const float away = glm::length(glm::vec2(sim.player().feet().x - spot.x, sim.player().feet().z - spot.z));
    check(away < 1.5f, "and stands by its door (m)", away);
    }
    if (!inAir)
        return;

    Aircraft* b = sim.aircraft().spawnFlying(model, {850.0f, 900.0f, -400.0f}, 1.5708f, flySpeed);
    b->state.throttleLever = flyLever;
    b->state.n1.fill(flyLever);
    sim.putPlayerInCockpit(*b);
    run(idle, 1.0f);
    run(f, sandbox::Simulation::kStep);
    run(idle, 1.0f);
    const AircraftDesign& d = sim.aircraft().design(*b);
    if (sim.aircraft().walkable(*b)) { // (one you walk in: up out of the seat, the crew's pilot flies)
        check(sim.cabinAircraft() == b && sim.player().state() == Player::State::OnFoot && b->pilot.engaged(),
              "F in the air: up out of the seat, standing aboard, the pilot flies", int(sim.player().state()));
        run(idle, 10.0f);
        check(b->position.y > 700.0f && !b->state.stalled, "and it flies on (m)", b->position.y);
        return;
    }
    if (sim.aircraft().passengerSeat(*b) == d.captainSeat) { // (a one-seater: no cabin to go back to)
        check(sim.playerAircraft() == b && !b->pilot.engaged(), "F in the air in a one-seater: still at the controls",
              sim.playerAircraft() == b);
        return;
    }
    check(sim.seatAircraft() == b && !sim.playerAircraft() && b->pilot.engaged(), "F in the air: back to a cabin seat, the pilot flies",
          b->pilot.engaged());
    run(idle, 20.0f);
    // (Handed over at 900 m it heads down for the tour's 600 m over the towns, a light plane through the gusts
    // that come with height: flying on, not falling.)
    check(b->position.y > 450.0f && !b->state.stalled, "and it flies on (m)", b->position.y);
    run(f, sandbox::Simulation::kStep);
    run(idle, 1.0f);
    check(sim.playerAircraft() == b && !b->pilot.engaged(), "F again: up front with the controls", sim.playerAircraft() == b);
}

// The Zephyrine (business jet, Learjet 45 class): parks on its own three legs, taxis, takes off on flaps 8 at a
// small jet's speeds, rolls like one, stalls where one does, and the crew's pilot flies it round and lands.
// The Leeward: the normal-size airliner (Terminal 1's gates), walked through from the flight deck to the rear galley.
// A scheduled flight from one gate to another (the airport's boarding, Terminal 1): parked with the nose wheel
// on the stand's mark, its door where the jet bridge goes, pushed back by the tug, taxied out, flown, landed,
// taxied in onto the other gate's mark, and told as arrived.
void gateToGateChecks(int model)
{
    std::printf("Gate to gate\n");
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    Field f;
    f.hands = false;
    // The departure gate east of the runway (36, from z -3000 north), the nose pointing east at the pier.
    const glm::vec2 standA(260.0f, -3150.0f), facingA(1.0f, 0.0f);
    const glm::vec2 originA = f.air.originForNoseWheel(model, standA, facingA);
    Aircraft* a = f.air.spawnParked(model, {originA.x, 0.0f, originA.y}, std::atan2(facingA.x, facingA.y));
    if (!a)
        return;
    f.run(3.0f);
    glm::vec3 axle(0.0f);
    for (const auto& l : d.legs)
        if (l.steers && l.axle.z > 0.0f)
            axle = l.axle;
    auto noseWheel = [&] { const glm::vec3 w = a->toWorld(axle); return glm::vec2(w.x, w.z); };
    check(glm::length(noseWheel() - standA) < 0.3f, "parked with its nose wheel on the stand's mark (m off)",
          glm::length(noseWheel() - standA));
    const AircraftSystem::DoorAt door = f.air.doorWorld(*a);
    // (The Leeward's L1: 0.99 m behind the nose wheel, 1.80 m left, its sill 2.56 m over the apron.)
    const glm::vec2 rel = glm::vec2(door.sill.x, door.sill.z) - standA;
    check(std::abs(glm::dot(rel, facingA) + 0.99f) < 0.15f, "door L1 0.99 m behind the nose wheel (m)", -glm::dot(rel, facingA));
    check(std::abs(glm::dot(rel, glm::vec2(facingA.y, -facingA.x)) - 1.80f) < 0.1f, "and 1.80 m left of the centreline (m)",
          glm::dot(rel, glm::vec2(facingA.y, -facingA.x)));
    check(std::abs(door.sill.y - 2.56f) < 0.12f, "its sill 2.56 m over the apron (m)", door.sill.y);
    check(std::abs(door.sillAboveGround - door.sill.y) < 0.12f, "as doorWorld says (m)", door.sillAboveGround);
    check(glm::dot(door.outward, glm::vec3(0.0f, 0.0f, -1.0f)) > 0.99f, "the door opens to the left (north here)",
          glm::dot(door.outward, glm::vec3(0.0f, 0.0f, -1.0f)));

    FlightPlan plan;
    plan.hasDeparture = plan.hasArrival = true;
    plan.departure.name = plan.arrival.name = "36";
    plan.departure.start = plan.arrival.start = {0.0f, 0.0f, -3000.0f};
    plan.departure.end = plan.arrival.end = {0.0f, 0.0f, 600.0f};
    plan.route = {{{0.0f, 12000.0f}, 600.0f, 110.0f, "north"},
                  {{-10000.0f, 4000.0f}, 900.0f, 115.0f, "west"},
                  {{-6000.0f, -20000.0f}, 700.0f, 110.0f, "south"}};
    // Pushed straight back 45 m, then the tail swung north so the nose points south down the taxiway.
    plan.pushback = {originA - facingA * 45.0f, originA - facingA * 75.0f + glm::vec2(0.0f, -25.0f)};
    plan.taxiOut = {{90.0f, -3120.0f}};
    // In: off the runway's east side to the arrival gate, nose east (the same lead-in as Simulation::startFlight).
    const glm::vec2 standB(260.0f, -700.0f), facingB(1.0f, 0.0f);
    plan.arrivalStand = "E3";
    plan.taxiIn = {{60.0f, -700.0f}};
    const glm::vec2 originB = f.air.originForNoseWheel(model, standB, facingB);
    plan.taxiIn.push_back(originB - facingB * 60.0f);
    plan.taxiIn.push_back(originB);
    a->pilot.fly(*a, plan);
    check(a->pilot.phase() == PilotPhase::Pushback, "at the gate it starts with the pushback", int(a->pilot.phase()));
    bool backwards = true, pushed = false, taxiedOut = false, airborne = false, arrived = false;
    float pushMoved = 0.0f, worstPushSpeed = 0.0f;
    std::string arrivedAt;
    PilotPhase last = a->pilot.phase();
    for (int i = 0; i < 60 * 1800 && !arrived; ++i) {
        f.run(kDt);
        const PilotPhase ph = a->pilot.phase();
        if (ph == PilotPhase::Pushback) {
            const glm::vec3 n = a->rotation * glm::vec3(0.0f, 0.0f, 1.0f);
            if (a->speed() > 0.3f)
                backwards = backwards && glm::dot(a->velocity, n) < 0.1f;
            pushMoved = glm::length(glm::vec2(a->position.x, a->position.z) - originA);
            worstPushSpeed = std::max(worstPushSpeed, a->speed());
        }
        if (ph != last) {
            if (trace)
                std::printf("    t %.0f %s -> %s at %.0f %.0f heading %.0f\n", f.time, pilotPhaseName(last), pilotPhaseName(ph),
                            a->position.x, a->position.z, glm::degrees(headingOf(*a)));
            if (last == PilotPhase::Pushback)
                pushed = true;
            if (last == PilotPhase::TaxiOut)
                taxiedOut = true;
            last = ph;
        }
        airborne = airborne || !a->state.onGround;
        for (const auto& arr : f.air.takeArrivals())
            if (arr.aircraft == a->id) {
                arrived = true;
                arrivedAt = arr.stand;
            }
    }
    check(pushed && backwards, "the tug pushes it back tail first", int(pushed) + int(backwards));
    check(pushMoved > 60.0f, "clear of the gate (m)", pushMoved);
    check(worstPushSpeed < 2.2f, "at a walking pace (m/s)", worstPushSpeed);
    check(taxiedOut, "then it taxis out to the runway on its own engines", int(taxiedOut));
    check(airborne, "takes off, flies the route and lands", int(airborne));
    check(arrived && arrivedAt == "E3", "taxies in and is told as arrived at gate E3", int(arrived));
    check(a->arrivedAt == "E3", "and remembers it", int(a->arrivedAt == "E3"));
    f.run(5.0f);
    check(glm::length(noseWheel() - standB) < 1.5f, "nose wheel stopped on the gate's mark (m off)", glm::length(noseWheel() - standB));
    check(std::abs(glm::degrees(std::acos(std::clamp(glm::dot(glm::vec2(glm::vec3(a->rotation * glm::vec3(0, 0, 1)).x,
                                                                         glm::vec3(a->rotation * glm::vec3(0, 0, 1)).z), facingB), -1.0f, 1.0f)))) < 4.0f,
          "lined up with the gate (deg off)", glm::degrees(std::acos(std::clamp(glm::dot(glm::vec2((a->rotation * glm::vec3(0, 0, 1)).x,
                                                                                                (a->rotation * glm::vec3(0, 0, 1)).z), facingB), -1.0f, 1.0f))));
    check(a->speed() < 0.3f && a->state.parkingBrake, "stopped, parking brake set", a->speed());
}

// What an airliner is held to: its class's numbers (from the real types its size).
struct AirlinerExpect {
    const char* slug;
    const char* label;        // "Leeward"
    const char* likeA;        // "a 737's"
    float sillLo, sillHi;     // door L1's sill over the apron (m)
    int takeoffDetent;        // flap lever notches for take-off
    float takeoffFlaps;       // their degrees
    float liftoffLo, liftoffHi; // m/s
    float takeoffRun;         // m
    float climb;              // m/s after lift-off
    float stallLo, stallHi;   // clean 1 g stall (m/s)
    glm::vec3 tailPoint;      // the tail's lowest point (aircraft frame): the tail strike check
    float halfWidth;          // the cabin's (walking checks)
    float cruise = 130.0f, cruiseLever = 0.55f; // the hands-off minute: its speed (m/s) and thrust levers
    float stallFrom = 110.0f; // where the stall check starts (m/s)
    const char* seat = "seat_window";          // the seat the walking check sits in
    const char* deck = "the cabin floor";
    const char* along = "walks aft along the aisle";
};

void airlinerChecks(const AirlinerExpect& e)
{
    const int model = findAircraft(e.slug);
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("%s pack not in this build: its checks skipped\n", e.label);
        return;
    }
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const FlightSpec& spec = *aircraftCatalogue()[size_t(model)].flight;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    std::printf("%s: parked\n", e.label);
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "it parks", 1.0);
        if (!a)
            return;
        check(a->door > 0.99f, "door L1 open, parked", a->door);
        f.run(3.0f);
        const glm::vec3 start = a->position;
        f.run(8.0f);
        check(glm::length(glm::vec2(a->position.x - start.x, a->position.z - start.z)) < 0.05f, "brake set: it stays put (m)",
              glm::length(a->position - start));
        check(std::abs(a->position.y - (info->originAboveGround() - 0.22f)) < 0.12f, "it stands at its own height (m)", a->position.y);
        check(std::abs(glm::degrees(pitchOf(*a))) < 1.0f, "level, nose to tail (deg)", glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level, wing to wing (deg)", glm::degrees(bankOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == 3, "nose and both main legs on the ground", touching);
        const glm::vec3 sill = a->toWorld(aircraftCatalogue()[size_t(model)].doorSill);
        check(sill.y > e.sillLo && sill.y < e.sillHi, (std::string("the boarding door's sill over the apron, as ") + e.likeA + " (m)").c_str(), sill.y);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(15.0f);
        check(a->speed() > 0.2f && a->speed() < 6.0f, "brake off at idle: it creeps forward (m/s)", a->speed());
        f.run(8.0f, [](Aircraft&, FlightInput& in) { in.brakes = 1.0f; });
        check(a->speed() < 0.1f, "the brakes stop it (m/s)", a->speed());
    }
    std::printf("%s: take-off (flaps %.0f)\n", e.label, e.takeoffFlaps);
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        for (int k = 0; k < e.takeoffDetent; ++k) {
            f.run(kDt, [](Aircraft&, FlightInput& in) { in.flaps = 1; });
            f.run(0.3f);
        }
        f.run(10.0f + 0.5f * e.takeoffFlaps); // (the flaps run out at their own pace)
        check(std::abs(a->state.flapDegrees - e.takeoffFlaps) < 0.5f, "take-off flaps set (deg)", a->state.flapDegrees);
        const float startZ = a->position.z;
        const float vs5 = Pilot::stallSpeed(spec, e.takeoffDetent, 0.0f);
        bool rotated = false, off = false, tailStrike = false;
        float vr = 0.0f, offAt = 0.0f, offSpeed = 0.0f, worstPitch = 0.0f;
        f.run(70.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            const float ias = a.state.airspeed;
            if (!rotated && ias > 1.12f * vs5) {
                rotated = true;
                vr = ias;
            }
            if (rotated)
                hold(a, in, glm::radians(a.state.onGround ? 8.0f : 15.0f), 0.0f, a.state.onGround ? 8.0f : 2.0f);
            else
                in.roll = std::clamp(-2.0f * bankOf(a), -1.0f, 1.0f);
            if (a.state.onGround) {
                in.yaw = std::clamp(0.2f * a.position.x - 2.0f * wrap(headingOf(a)), -1.0f, 1.0f);
                worstPitch = std::max(worstPitch, pitchOf(a));
            }
            if (!off && !a.state.onGround && a.position.y > info->originAboveGround() + 1.0f) {
                off = true;
                offAt = a.position.z - startZ;
                offSpeed = ias;
            }
            if (a.position.y < 30.0f && a.toWorld(e.tailPoint).y < 0.05f)
                tailStrike = true;
            if (off && a.position.y > 60.0f && a.state.gearLeverDown)
                in.gear = true;
            if (trace && int(f.time * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  x %6.0f  ias %5.1f kt  pitch %5.1f  alpha %5.1f  vy %5.1f  ground %d\n", f.time,
                            a.position.z - startZ, ias / kKt, glm::degrees(pitchOf(a)), glm::degrees(a.state.alpha), a.velocity.y,
                            int(a.state.onGround));
        });
        check(rotated, "rotates (kt)", vr / kKt);
        check(off && offAt < e.takeoffRun, "off the ground inside its runway length at this weight (m)", offAt);
        check(offSpeed > e.liftoffLo && offSpeed < e.liftoffHi, "lifts off at its class's speed (kt)", offSpeed / kKt);
        check(a->velocity.y > e.climb, "climbs out (m/s)", a->velocity.y);
        check(!a->state.gearLeverDown && a->state.gear < 0.05f, "gear up", a->state.gear);
        check(!a->state.stalled, "never stalled", 0.0);
        check(!tailStrike, "no tail strike", glm::degrees(worstPitch));
    }
    std::printf("%s: in the air\n", e.label);
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 3000.0f, 0.0f}, 0.0f, e.cruise);
        a->state.throttleLever = e.cruiseLever;
        a->state.n1.fill(e.cruiseLever);
        float lo = 1e9f, hi = -1e9f, worstBank = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput&) {
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            worstBank = std::max(worstBank, std::abs(bankOf(a)));
        });
        check(hi - lo < 300.0f, "holds its height within 300 m for a minute, hands off (m)", hi - lo);
        check(glm::degrees(worstBank) < 5.0f, "wings stay level (deg)", glm::degrees(worstBank));
        const float b0 = bankOf(*a);
        f.run(1.0f, [](Aircraft&, FlightInput& in) { in.roll = 1.0f; });
        const float rate = glm::degrees(bankOf(*a) - b0);
        check(rate > 8.0f && rate < 35.0f, "full wheel right: rolls like an airliner, 8-35 deg in the first second (deg)", rate);
        f.run(15.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.03f, 0.0f, 3.0f); });
        check(std::abs(glm::degrees(bankOf(*a))) < 5.0f, "and back level again (deg)", glm::degrees(bankOf(*a)));
    }
    std::printf("%s: stall\n", e.label);
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 3000.0f, 0.0f}, 0.0f, e.stallFrom);
        a->state.throttleLever = 0.0f;
        a->state.n1.fill(0.0f);
        bool stalled = false;
        float stallSpeed = 0.0f;
        f.run(150.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleIdle = true;
            const float ias = a.state.airspeed * std::sqrt(airDensity(a.position.y) / airDensity(0.0f));
            if (!stalled)
                hold(a, in, std::clamp(0.004f * (3000.0f - a.position.y) - 0.02f * a.velocity.y, -0.1f, 0.4f), 0.0f, 3.0f);
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  ias %5.1f kt  y %6.0f  alpha %5.1f  stalled %d\n", f.time, ias / kKt, a.position.y,
                            glm::degrees(a.state.alpha), int(a.state.stalled));
            if (!stalled && a.state.stalled) {
                stalled = true;
                stallSpeed = ias;
            }
        });
        check(stalled, "held level at idle it slows and stalls", stallSpeed / kKt);
        check(stallSpeed > e.stallLo && stallSpeed < e.stallHi, (std::string("clean 1 g stall at ") + e.likeA + " speed at this weight (kt)").c_str(), stallSpeed / kKt);
    }
    pilotChecks(model);
    gameChecks(model, -1.2f, -0.6f, e.halfWidth, e.seat, e.deck, e.along);
}

// The single-aisle (a 737-800's numbers) and the regional jet (an E175's).
void leewardChecks()
{
    airlinerChecks({"kestren-leeward", "Leeward", "a 737's", 2.3f, 2.9f, 3, 5.0f, 70.0f, 88.0f, 2400.0f, 9.0f, 65.0f, 82.0f,
                    {0.0f, -0.83f, -15.0f}, 1.9f});
}

// The twin turboprop (an ATR 42's numbers): boarded by its rear door.
void bramblingChecks()
{
    AirlinerExpect e{"kestren-brambling", "Brambling", "an ATR 42's", 1.0f, 1.7f, 1, 15.0f, 48.0f, 62.0f, 1300.0f, 5.0f, 47.0f, 60.0f,
                     {0.0f, -1.1f, -8.0f}, 1.4f};
    e.cruise = 100.0f;
    e.cruiseLever = 0.6f;
    e.stallFrom = 80.0f;
    airlinerChecks(e);
}

// The wide-body freighter (a 767-300F's numbers): walked from the flight deck onto the main deck.
void cloudbreakChecks()
{
    AirlinerExpect e{"kestren-cloudbreak", "Cloudbreak", "a 767 freighter's", 3.9f, 4.7f, 3, 15.0f, 70.0f, 86.0f, 2600.0f, 7.0f,
                     66.0f, 82.0f, {0.0f, -1.9f, -18.0f}, 2.45f};
    e.seat = "seat_crew_area";
    e.deck = "the main deck";
    e.along = "walks aft down the main deck's lane";
    airlinerChecks(e);
}

void flurryChecks()
{
    airlinerChecks({"kestren-flurry", "Flurry", "an E175's", 2.0f, 2.6f, 4, 20.0f, 62.0f, 78.0f, 1800.0f, 8.0f, 55.0f, 72.0f,
                    {0.0f, -1.5f, -10.0f}, 1.5f});
}

void zephyrineChecks()
{
    const int model = findAircraft("kestren-zephyrine");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Zephyrine pack not in this build: its checks skipped\n");
        return;
    }
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    std::printf("Zephyrine: parked\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "the Zephyrine parks", 1.0);
        if (!a)
            return;
        check(a->door > 0.99f && a->stairsAt == 0.0f, "its door open on its own steps, no stair truck", a->door);
        f.run(3.0f);
        const glm::vec3 start = a->position;
        f.run(8.0f);
        check(glm::length(glm::vec2(a->position.x - start.x, a->position.z - start.z)) < 0.05f, "brake set: it stays put (m)",
              glm::length(a->position - start));
        check(std::abs(a->position.y - (info->originAboveGround() - 0.22f)) < 0.12f, "it stands at its own height (m)", a->position.y);
        check(std::abs(glm::degrees(pitchOf(*a))) < 1.5f, "level, nose to tail (deg)", glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level, wing to wing (deg)", glm::degrees(bankOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == 3, "nose and both main legs on the ground", touching);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(15.0f);
        check(a->speed() > 0.3f && a->speed() < 6.0f, "brake off at idle: it creeps forward (m/s)", a->speed());
        f.run(5.0f, [](Aircraft&, FlightInput& in) { in.brakes = 1.0f; });
        check(a->speed() < 0.1f, "the brakes stop it (m/s)", a->speed());
        check(a->door < 0.9f, "and its door shuts once it's under way", a->door);
    }
    std::printf("Zephyrine: take-off\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.flaps = 1; });
        f.run(10.0f);
        check(a->state.flapDegrees > 7.5f, "flaps 8 set (deg)", a->state.flapDegrees);
        const float startZ = a->position.z;
        const float vs8 = Pilot::stallSpeed(*aircraftCatalogue()[size_t(model)].flight, 1, 0.0f);
        bool rotated = false, off = false, tailStrike = false;
        float vr = 0.0f, offAt = 0.0f, offSpeed = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            const float ias = a.state.airspeed;
            if (!rotated && ias > 1.15f * vs8) {
                rotated = true;
                vr = ias;
            }
            if (rotated)
                hold(a, in, glm::radians(a.state.onGround ? 9.0f : 12.0f), 0.0f, a.state.onGround ? 6.0f : 3.0f);
            else
                in.roll = std::clamp(-2.0f * bankOf(a), -1.0f, 1.0f);
            if (a.state.onGround)
                in.yaw = std::clamp(0.2f * a.position.x - 2.0f * wrap(headingOf(a)), -1.0f, 1.0f);
            if (!off && !a.state.onGround && a.position.y > info->originAboveGround() + 1.0f) {
                off = true;
                offAt = a.position.z - startZ;
                offSpeed = ias;
            }
            if (a.position.y < 30.0f && a.toWorld(glm::vec3(0.0f, -0.2f, -9.0f)).y < 0.2f)
                tailStrike = true;
            if (off && a.position.y > 60.0f && a.state.gearLeverDown)
                in.gear = true;
            if (trace && int(f.time * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  x %6.0f  ias %5.1f kt  pitch %5.1f  alpha %5.1f  vy %5.1f  ground %d\n", f.time,
                            a.position.z - startZ, ias / kKt, glm::degrees(pitchOf(a)), glm::degrees(a.state.alpha), a.velocity.y,
                            int(a.state.onGround));
        });
        check(rotated, "rotates near 115-135 kt (kt)", vr / kKt);
        check(off && offAt < 1500.0f, "off the ground inside 1.5 km (m)", offAt);
        check(offSpeed > 55.0f && offSpeed < 75.0f, "lifts off at 105-145 kt (kt)", offSpeed / kKt);
        check(a->velocity.y > 10.0f, "climbs at more than 2000 ft/min (m/s)", a->velocity.y);
        check(!a->state.gearLeverDown && a->state.gear < 0.05f, "gear up", a->state.gear);
        check(!a->state.stalled, "never stalled", 0.0);
        check(!tailStrike, "no tail strike", 0.0);
    }
    std::printf("Zephyrine: in the air\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 3000.0f, 0.0f}, 0.0f, 180.0f);
        a->state.throttleLever = 0.7f;
        a->state.n1.fill(0.7f);
        float lo = 1e9f, hi = -1e9f, worstBank = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput&) {
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            worstBank = std::max(worstBank, std::abs(bankOf(a)));
        });
        check(hi - lo < 300.0f, "holds its height within 300 m for a minute, hands off (m)", hi - lo);
        check(glm::degrees(worstBank) < 5.0f, "wings stay level (deg)", glm::degrees(worstBank));
        const float b0 = bankOf(*a);
        f.run(1.0f, [](Aircraft&, FlightInput& in) { in.roll = 1.0f; });
        const float rate = glm::degrees(bankOf(*a) - b0);
        check(rate > 30.0f && rate < 100.0f, "full aileron right: rolls like a small jet, 30-100 deg/s (deg in 1 s)", rate);
        f.run(15.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.02f, 0.0f, 3.0f); });
        check(std::abs(glm::degrees(bankOf(*a))) < 5.0f, "and back level again (deg)", glm::degrees(bankOf(*a)));
    }
    std::printf("Zephyrine: stall\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 3000.0f, 0.0f}, 0.0f, 100.0f);
        a->state.throttleLever = 0.0f;
        a->state.n1.fill(0.0f);
        bool stalled = false;
        float stallSpeed = 0.0f;
        f.run(150.0f, [&](Aircraft& a, FlightInput& in) { // (a clean small jet slows slowly at idle)
            in.throttleIdle = true;
            const float ias = a.state.airspeed * std::sqrt(airDensity(a.position.y) / airDensity(0.0f));
            if (!stalled)
                hold(a, in, std::clamp(0.004f * (3000.0f - a.position.y) - 0.02f * a.velocity.y, -0.1f, 0.4f), 0.0f, 3.0f);
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  ias %5.1f kt  y %6.0f  alpha %5.1f  stalled %d\n", f.time, ias / kKt, a.position.y,
                            glm::degrees(a.state.alpha), int(a.state.stalled));
            if (!stalled && a.state.stalled) {
                stalled = true;
                stallSpeed = ias;
            }
        });
        check(stalled, "held level at idle it slows and stalls", stallSpeed / kKt);
        check(stallSpeed > 50.0f && stallSpeed < 72.0f, "clean 1 g stall at a Learjet's 100-140 kt (kt)", stallSpeed / kKt);
    }
    pilotChecks(model);
    zephyrineGameChecks(model);
}

// The Whinchat (light single, Cessna 172 class): parks on its fixed legs, taxis, takes off on flaps 10 at a light
// aircraft's speeds in a few hundred metres, climbs like one, rolls like one, stalls where one does, and the crew's
// pilot flies it round and lands.
void whinchatChecks()
{
    const int model = findAircraft("vvslov-whinchat");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Whinchat pack not in this build: its checks skipped\n");
        return;
    }
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    std::printf("Whinchat: parked\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "the Whinchat parks", 1.0);
        if (!a)
            return;
        check(a->door > 0.99f && a->stairsAt == 0.0f, "its door open, no stair truck", a->door);
        f.run(3.0f);
        const glm::vec3 start = a->position;
        f.run(8.0f);
        check(glm::length(glm::vec2(a->position.x - start.x, a->position.z - start.z)) < 0.05f, "brake set: it stays put (m)",
              glm::length(a->position - start));
        check(std::abs(a->position.y - (info->originAboveGround() - 0.22f)) < 0.12f, "it stands at its own height (m)", a->position.y);
        check(std::abs(glm::degrees(pitchOf(*a))) < 2.0f, "level, nose to tail (deg)", glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level, wing to wing (deg)", glm::degrees(bankOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == 3, "nose and both main wheels on the ground", touching);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(15.0f);
        check(a->speed() > 0.3f && a->speed() < 6.0f, "brake off at idle: it creeps forward (m/s)", a->speed());
        f.run(5.0f, [](Aircraft&, FlightInput& in) { in.brakes = 1.0f; });
        check(a->speed() < 0.1f, "the brakes stop it (m/s)", a->speed());
        check(a->door < 0.9f, "and its door shuts once it's under way", a->door);
    }
    std::printf("Whinchat: take-off\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.flaps = 1; });
        f.run(10.0f);
        check(a->state.flapDegrees > 9.5f, "flaps 10 set (deg)", a->state.flapDegrees);
        const float startZ = a->position.z;
        const float vs8 = Pilot::stallSpeed(*aircraftCatalogue()[size_t(model)].flight, 1, 0.0f);
        bool rotated = false, off = false, tailStrike = false;
        float vr = 0.0f, offAt = 0.0f, offSpeed = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            const float ias = a.state.airspeed;
            if (!rotated && ias > 1.15f * vs8) {
                rotated = true;
                vr = ias;
            }
            if (rotated)
                hold(a, in, glm::radians(a.state.onGround ? 8.0f : 9.0f), 0.0f, a.state.onGround ? 14.0f : 8.0f);
            else
                in.roll = std::clamp(-2.0f * bankOf(a), -1.0f, 1.0f);
            if (a.state.onGround)
                in.yaw = std::clamp(0.2f * a.position.x - 2.0f * wrap(headingOf(a)), -1.0f, 1.0f);
            if (!off && !a.state.onGround && a.position.y > info->originAboveGround() + 1.0f) {
                off = true;
                offAt = a.position.z - startZ;
                offSpeed = ias;
            }
            if (a.position.y < 30.0f && a.toWorld(glm::vec3(0.0f, -0.2f, -5.2f)).y < 0.05f)
                tailStrike = true;
            if (trace && int(f.time * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  x %6.0f  ias %5.1f kt  pitch %5.1f  alpha %5.1f  vy %5.1f  ground %d\n", f.time,
                            a.position.z - startZ, ias / kKt, glm::degrees(pitchOf(a)), glm::degrees(a.state.alpha), a.velocity.y,
                            int(a.state.onGround));
        });
        check(rotated, "rotates near 55 kt (kt)", vr / kKt);
        check(off && offAt < 500.0f, "off the ground inside 500 m (a 172's ~300 m roll; m)", offAt);
        check(offSpeed > 24.0f && offSpeed < 34.0f, "lifts off at 47-66 kt (kt)", offSpeed / kKt);
        check(a->velocity.y > 2.5f && a->velocity.y < 6.5f, "climbs at a light single's 500-1300 ft/min (m/s)", a->velocity.y);
        check(a->state.gear > 0.99f, "its fixed wheels stay down", a->state.gear);
        check(!a->state.stalled, "never stalled", 0.0);
        check(!tailStrike, "no tail strike", 0.0);
    }
    std::printf("Whinchat: in the air\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, 55.0f);
        a->state.throttleLever = 0.7f;
        a->state.n1.fill(0.7f);
        float lo = 1e9f, hi = -1e9f, worstBank = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput&) {
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            worstBank = std::max(worstBank, std::abs(bankOf(a)));
        });
        check(hi - lo < 150.0f, "holds its height within 150 m for a minute, hands off (m)", hi - lo);
        check(glm::degrees(worstBank) < 5.0f, "wings stay level (deg)", glm::degrees(worstBank));
        const float b0 = bankOf(*a);
        f.run(1.0f, [](Aircraft&, FlightInput& in) { in.roll = 1.0f; });
        const float rate = glm::degrees(bankOf(*a) - b0);
        check(rate > 20.0f && rate < 80.0f, "full aileron right: rolls like a light single, 20-80 deg/s (deg in 1 s)", rate);
        f.run(15.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.02f, 0.0f, 3.0f); });
        check(std::abs(glm::degrees(bankOf(*a))) < 5.0f, "and back level again (deg)", glm::degrees(bankOf(*a)));
        redline::audio::AudioDevice mixer(false);
        AircraftAudio audio(mixer);
        const glm::vec3 right(-1.0f, 0.0f, 0.0f);
        audio.update(f.air, 0, a->toWorld(glm::vec3(30.0f, 2.0f, 0.0f)), right, false);
        check(audio.outsidePlaying() == 1, "its engine heard from beside it (a real recorded flat-six)", audio.outsidePlaying());
        audio.update(f.air, a->id, a->toWorld(glm::vec3(0.3f, 0.4f, -0.3f)), right, false);
        check(audio.cabinGain() > 0.5f, "and in the cabin, a light aircraft's cabin in flight", audio.cabinGain());
    }
    std::printf("Whinchat: stall\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, 45.0f);
        a->state.throttleLever = 0.0f;
        a->state.n1.fill(0.0f);
        bool stalled = false;
        float stallSpeed = 0.0f;
        f.run(90.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleIdle = true;
            const float ias = a.state.airspeed * std::sqrt(airDensity(a.position.y) / airDensity(0.0f));
            if (!stalled)
                hold(a, in, std::clamp(0.004f * (1500.0f - a.position.y) - 0.02f * a.velocity.y, -0.1f, 0.4f), 0.0f, 3.0f);
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  ias %5.1f kt  y %6.0f  alpha %5.1f  stalled %d\n", f.time, ias / kKt, a.position.y,
                            glm::degrees(a.state.alpha), int(a.state.stalled));
            if (!stalled && a.state.stalled) {
                stalled = true;
                stallSpeed = ias;
            }
        });
        check(stalled, "held level at idle it slows and stalls", stallSpeed / kKt);
        check(stallSpeed > 21.5f && stallSpeed < 30.0f, "clean 1 g stall at a 172's ~48 kt (kt)", stallSpeed / kKt);
    }
    pilotChecks(model);
    zephyrineGameChecks(model, "Whinchat", 55.0f, 0.7f);
}

// The Goldcrest (aerobatic two-seater, Extra 300L class): sits nose up on its tail wheel, takes off tail up in a few
// hundred metres, climbs hard, rolls at an aerobatic aircraft's rate, pulls through a loop, stalls where one does,
// and the crew's pilot flies it round and three-points it back on.
void goldcrestChecks()
{
    const int model = findAircraft("vvslov-goldcrest");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Goldcrest pack not in this build: its checks skipped\n");
        return;
    }
    const FlightSpec& spec = *aircraftCatalogue()[size_t(model)].flight;
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    std::printf("Goldcrest: parked\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "the Goldcrest parks", 1.0);
        if (!a)
            return;
        check(a->door > 0.99f && a->stairsAt == 0.0f, "its canopy open, no stair truck", a->door);
        f.run(3.0f);
        const glm::vec3 start = a->position;
        f.run(8.0f);
        check(glm::length(glm::vec2(a->position.x - start.x, a->position.z - start.z)) < 0.05f, "brake set: it stays put (m)",
              glm::length(a->position - start));
        check(std::abs(glm::degrees(pitchOf(*a)) - 8.4f) < 1.5f, "sits nose up on its tail wheel, 8.4 deg (deg)", glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level, wing to wing (deg)", glm::degrees(bankOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == 3, "both main wheels and the tail wheel on the ground", touching);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(15.0f);
        check(a->speed() > 0.3f && a->speed() < 6.0f, "brake off at idle: it creeps forward (m/s)", a->speed());
        const float h0 = headingOf(*a);
        f.run(4.0f, [](Aircraft&, FlightInput& in) { in.tiller = 1.0f; });
        check(wrap(headingOf(*a) - h0) > 0.05f, "D on the tail wheel: it turns right (deg)", glm::degrees(wrap(headingOf(*a) - h0)));
        f.run(6.0f, [](Aircraft&, FlightInput& in) { in.brakes = 1.0f; });
        check(a->speed() < 0.1f, "the brakes stop it (m/s)", a->speed());
        check(glm::degrees(pitchOf(*a)) > 4.0f, "without standing it on its nose (deg)", glm::degrees(pitchOf(*a)));
        check(a->door < 0.9f, "and its canopy shuts once it's under way", a->door);
    }
    std::printf("Goldcrest: take-off\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(3.0f);
        const float startZ = a->position.z;
        const float vs = Pilot::stallSpeed(spec, 0, 0.0f);
        bool tailUp = false, off = false, propStrike = false;
        float offAt = 0.0f, offSpeed = 0.0f, worstSwing = 0.0f;
        f.run(40.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            const float ias = a.state.airspeed;
            // Stick forward to lift the tail, then fly it off.
            if (ias > 0.45f * vs && a.state.onGround)
                hold(a, in, glm::radians(ias > 1.1f * vs ? 9.0f : 1.5f), 0.0f, 10.0f);
            else if (!a.state.onGround)
                hold(a, in, glm::radians(10.0f), 0.0f, 6.0f);
            else
                in.roll = std::clamp(-2.0f * bankOf(a), -1.0f, 1.0f);
            if (a.state.onGround) {
                in.yaw = std::clamp(0.15f * a.position.x - 2.5f * wrap(headingOf(a)) + 1.5f * a.angularVelocity.y, -1.0f, 1.0f);
                worstSwing = std::max(worstSwing, std::abs(wrap(headingOf(a))));
            }
            if (a.state.onGround && a.legs.size() == 3 && !a.legs[2].touching && ias < 1.1f * vs)
                tailUp = true;
            if (!off && !a.state.onGround && a.position.y > info->originAboveGround() + 1.0f) {
                off = true;
                offAt = a.position.z - startZ;
                offSpeed = ias;
            }
            if (a.toWorld(glm::vec3(0.0f, -1.0f, 2.1f)).y < 0.02f)
                propStrike = true;
            if (trace && int(f.time * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  x %6.0f  ias %5.1f kt  pitch %5.1f  vy %5.1f  ground %d tail %d\n", f.time, a.position.z - startZ,
                            ias / kKt, glm::degrees(pitchOf(a)), a.velocity.y, int(a.state.onGround), int(a.legs[2].touching));
        });
        check(tailUp, "the tail comes up on the roll", 0.0);
        check(!propStrike, "without the propeller touching the runway", 0.0);
        check(glm::degrees(worstSwing) < 8.0f, "straight down the runway, no ground loop (deg of swing)", glm::degrees(worstSwing));
        check(off && offAt < 400.0f, "off the ground inside 400 m (m)", offAt);
        check(offSpeed > 26.0f && offSpeed < 44.0f, "lifts off at 50-85 kt, a metre up (kt)", offSpeed / kKt);
        check(a->velocity.y > 8.0f && a->velocity.y < 19.0f, "climbs at an aerobatic two-seater's 1,600-3,700 ft/min (m/s)", a->velocity.y);
        check(!a->state.stalled, "never stalled", 0.0);
    }
    std::printf("Goldcrest: in the air\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, 75.0f);
        a->state.throttleLever = 0.7f;
        a->state.n1.fill(0.7f);
        float lo = 1e9f, hi = -1e9f, worstBank = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput&) {
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            worstBank = std::max(worstBank, std::abs(bankOf(a)));
        });
        if (trace)
            std::printf("    hands off: y %.0f..%.0f ias %.1f pitch %.1f\n", lo, hi, a->state.airspeed, glm::degrees(pitchOf(*a)));
        check(hi - lo < 200.0f, "holds its height within 200 m for a minute, hands off (m)", hi - lo);
        check(glm::degrees(worstBank) < 10.0f, "wings stay near level (deg)", glm::degrees(worstBank));
        check(a->state.airspeed > 60.0f && a->state.airspeed < 90.0f, "cruising at 120-175 kt on 70% power (kt)", a->state.airspeed / kKt);
        const glm::vec3 r0 = a->rotation * glm::vec3(-1, 0, 0);
        float rolled = 0.0f;
        f.run(0.5f, [&](Aircraft& a, FlightInput& in) {
            in.roll = 1.0f;
            rolled += std::abs(glm::dot(a.angularVelocity, a.rotation * glm::vec3(0, 0, 1))) * kDt;
        });
        (void)r0;
        check(glm::degrees(rolled) > 100.0f && glm::degrees(rolled) < 210.0f,
              "full aileron: rolls at an aerobatic aircraft's 250-400 deg/s (deg in 0.5 s)", glm::degrees(rolled));
        f.run(1.0f, [&](Aircraft& a, FlightInput& in) {
            in.roll = 1.0f;
            rolled += std::abs(glm::dot(a.angularVelocity, a.rotation * glm::vec3(0, 0, 1))) * kDt;
        });
        check(glm::degrees(rolled) > 360.0f, "a whole roll inside 1.5 s (deg)", glm::degrees(rolled));
        f.run(20.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.02f, 0.0f, 3.0f); });
        check(std::abs(glm::degrees(bankOf(*a))) < 8.0f, "and back level again (deg)", glm::degrees(bankOf(*a)));
        redline::audio::AudioDevice mixer(false);
        AircraftAudio audio(mixer);
        const glm::vec3 right(-1.0f, 0.0f, 0.0f);
        audio.update(f.air, 0, a->toWorld(glm::vec3(30.0f, 2.0f, 0.0f)), right, false);
        check(audio.outsidePlaying() == 1, "its engine heard from beside it (a real recorded light aircraft)", audio.outsidePlaying());
        audio.update(f.air, a->id, a->toWorld(glm::vec3(0.0f, 0.4f, -1.2f)), right, false);
        check(audio.cabinGain() > 0.5f, "and in the cockpit", audio.cabinGain());
    }
    std::printf("Goldcrest: a loop\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, 80.0f);
        a->state.throttleLever = 1.0f;
        a->state.n1.fill(1.0f);
        float turned = 0.0f, topG = 0.0f, lowest = 1e9f;
        bool stalled = false;
        f.run(20.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            if (turned < 6.2f) {
                // Stick back, eased off as the wing nears its stall over the top.
                in.pitch = std::clamp(std::min(0.75f, f.time * 0.5f) - 12.0f * std::max(0.0f, a.state.alpha - 0.12f), -0.3f, 0.75f);
            } else {
                hold(a, in, 0.0f, 0.0f, 3.0f);
            }
            turned += glm::dot(a.angularVelocity, a.rotation * glm::vec3(1, 0, 0)) * -kDt;
            topG = std::max(topG, a.state.lift / (spec.mass * 9.81f));
            lowest = std::min(lowest, a.position.y);
            if (trace && a.state.stalled && !stalled)
                std::printf("    STALLED t %.2f turned %.0f alpha %.1f ias %.1f\n", f.time, glm::degrees(turned), glm::degrees(a.state.alpha), a.state.airspeed);
            stalled = stalled || a.state.stalled;
            if (trace && int(f.time * 60.0f + 0.5f) % 30 == 0)
                std::printf("    t %5.1f  turned %5.0f  y %6.0f  ias %5.1f  g %4.1f  alpha %5.1f\n", f.time, glm::degrees(turned),
                            a.position.y, a.state.airspeed, a.state.lift / (spec.mass * 9.81f), glm::degrees(a.state.alpha));
        });
        check(turned > 6.2f, "stick back at full power: it pulls right round a loop (deg)", glm::degrees(turned));
        check(topG > 3.0f && topG < 7.5f, "at 3-7 g in the pull (g)", topG);
        check(lowest > 1400.0f, "without falling out of it (lowest m, from 1,500)", lowest);
        check(!stalled, "and without stalling over the top", 0.0);
    }
    std::printf("Goldcrest: stall\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, 50.0f);
        a->state.throttleLever = 0.0f;
        a->state.n1.fill(0.0f);
        bool stalled = false;
        float stallSpeed = 0.0f;
        f.run(90.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleIdle = true;
            const float ias = a.state.airspeed * std::sqrt(airDensity(a.position.y) / airDensity(0.0f));
            if (!stalled)
                hold(a, in, std::clamp(0.004f * (1500.0f - a.position.y) - 0.02f * a.velocity.y, -0.1f, 0.4f), 0.0f, 3.0f);
            if (!stalled && a.state.stalled) {
                stalled = true;
                stallSpeed = ias;
            }
        });
        check(stalled, "held level at idle it slows and stalls", stallSpeed / kKt);
        check(stallSpeed > 26.0f && stallSpeed < 32.5f, "clean 1 g stall at an Extra 300's ~55 kt (kt)", stallSpeed / kKt);
    }
    pilotChecks(model);
    zephyrineGameChecks(model, "Goldcrest", 75.0f, 0.7f);
}

// The Lacewing (luxury twin helicopter, AW109 class): parks on its wheels, starts its rotor, hovers, flies forward
// at a helicopter's speeds, and the crew's pilot lifts off, flies a route and settles back on its spot.
void lacewingChecks()
{
    const int model = findAircraft("orlo-lacewing");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Lacewing pack not in this build: its checks skipped\n");
        return;
    }
    const FlightSpec& spec = *aircraftCatalogue()[size_t(model)].flight;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    float pitchInt = 0.0f;
    auto heliHold = [&pitchInt](const Aircraft& a, FlightInput& in, float pitch, float bank) {
        const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
        in.throttleIdle = false;
        pitchInt = std::clamp(pitchInt + 1.5f * (pitch - pitchOf(a)) * kDt, -0.7f, 0.7f);
        in.pitch = std::clamp(4.0f * (pitch - pitchOf(a)) + 1.2f * w.x + pitchInt, -1.0f, 1.0f);
        in.roll = std::clamp(3.0f * (bank - bankOf(a)) - 0.6f * w.z, -1.0f, 1.0f);
        in.yaw = std::clamp(1.5f * w.y, -1.0f, 1.0f);
    };
    std::printf("Lacewing: parked and starting\n");
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "the Lacewing parks", 1.0);
        if (!a)
            return;
        f.hands = false; // (nobody aboard yet)
        f.run(4.0f);
        f.hands = true;
        const glm::vec3 start = a->position;
        check(std::abs(glm::degrees(pitchOf(*a))) < 1.5f && std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level on its wheels (deg)",
              glm::degrees(pitchOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == 3, "nose and both main wheels down", touching);
        check(a->state.rotorSpeed < 0.01f, "rotor still, parked", a->state.rotorSpeed);
        redline::audio::AudioDevice mixer(false);
        AircraftAudio audio(mixer);
        const glm::vec3 beside = a->toWorld(glm::vec3(25.0f, 2.0f, 0.0f)), right(-1.0f, 0.0f, 0.0f);
        audio.update(f.air, 0, beside, right, false);
        check(audio.outsidePlaying() == 0, "parked, rotor still: quiet", audio.outsidePlaying());
        const redline::audio::ClipPtr clip = redline::audio::SoundBank::shared().get("cars/helicopter");
        check(clip && clip->seconds() > 3.0f, "the rotor's sound is a real recorded helicopter (s)",
              clip ? double(clip->seconds()) : 0.0);
        f.run(30.0f, [](Aircraft&, FlightInput& in) { in.throttleIdle = true; });
        check(a->state.rotorSpeed > 0.98f, "someone at the controls: the rotor comes up to speed in under half a minute", a->state.rotorSpeed);
        audio.update(f.air, 0, beside, right, false);
        check(audio.outsidePlaying() == 1, "rotor turning: heard from beside it", audio.outsidePlaying());
        audio.update(f.air, 0, a->position + glm::vec3(0.0f, 0.0f, 4500.0f), right, false);
        check(audio.outsidePlaying() == 0, "4.5 km off: lost in the distance", audio.outsidePlaying());
        check(a->state.onGround && glm::length(a->position - start) < 0.3f, "collective down: it stays on the ground (m)",
              glm::length(a->position - start));
        // Collective up: it lifts off.
        float lifted = 0.0f;
        f.run(12.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttle = a.state.collective < hoverCollective(spec, 0.0f) * 1.12f ? 1.0f : 0.0f;
            heliHold(a, in, 0.0f, 0.0f);
            lifted = std::max(lifted, a.position.y - start.y);
        });
        check(lifted > 3.0f, "collective up: it lifts off (m)", lifted);
    }
    std::printf("Lacewing: hover and forward flight\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 300.0f, 0.0f}, 0.0f, 0.0f);
        float lo = 1e9f, hi = -1e9f, drift = 0.0f;
        pitchInt = 0.0f;
        f.run(20.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, 0.0f, 0.0f);
            in.throttle = std::clamp(0.3f * -a.velocity.y, -1.0f, 1.0f);
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            drift = glm::length(glm::vec2(a.position.x, a.position.z));
        });
        check(hi - lo < 15.0f, "hovers: holds its height within 15 m for 20 s (m)", hi - lo);
        check(drift < 30.0f, "and stays over its spot, cyclic level (m)", drift);
        // Nose down 10 deg, holding height: it gathers speed to a helicopter's cruise.
        float vmax = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, -0.17f, 0.0f);
            in.throttle = std::clamp(0.3f * (300.0f - a.position.y) * 0.1f - 0.3f * a.velocity.y, -1.0f, 1.0f);
            vmax = std::max(vmax, a.state.airspeed);
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  v %5.1f  y %6.1f  pitch %5.1f  coll %.2f  disc %.3f\n", f.time, a.state.airspeed, a.position.y,
                            glm::degrees(pitchOf(a)), a.state.collective, a.state.discForward);
        });
        check(vmax > 45.0f && vmax < 95.0f, "nose down: it flies forward at 90-185 kt (m/s)", vmax);
        // Right cyclic: it rolls right.
        const float b0 = bankOf(*a);
        f.run(1.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, -0.17f, 0.0f);
            in.roll = 1.0f;
        });
        const float rate = glm::degrees(bankOf(*a) - b0);
        check(rate > 15.0f && rate < 80.0f, "right cyclic: rolls right (deg in 1 s)", rate);
        // Right pedal in a hover: the nose goes right.
        Field g;
        Aircraft* b = g.air.spawnFlying(model, {0.0f, 300.0f, 0.0f}, 0.0f, 0.0f);
        const float h0 = headingOf(*b);
        g.run(2.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, 0.0f, 0.0f);
            in.yaw = 1.0f;
        });
        check(glm::degrees(wrap(headingOf(*b) - h0)) > 20.0f, "right pedal: the nose swings right (deg in 2 s)",
              glm::degrees(wrap(headingOf(*b) - h0)));
    }
    std::printf("Lacewing: the crew's pilot\n");
    {
        Field f;
        f.hands = false;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        f.run(2.0f);
        FlightPlan plan;
        plan.hasArrival = true;
        plan.arrival.name = "pad";
        plan.arrival.start = {0.0f, 0.0f, 0.0f};
        plan.arrival.end = {0.0f, 0.0f, 30.0f};
        plan.route = {{{0.0f, 3000.0f}, 200.0f, 60.0f, "north"}, {{-2500.0f, 1500.0f}, 250.0f, 65.0f, "west"}};
        a->pilot.fly(*a, plan);
        check(a->pilot.phase() == PilotPhase::LineUp, "it gets ready where it stands (rotor up first)", int(a->pilot.phase()));
        int reached = 0, order = 0;
        bool inOrder = true, off = false;
        float worstBank = 0.0f, sink = 0.0f;
        for (int i = 0; i < int(600.0f / kDt) && a->pilot.phase() != PilotPhase::Parked; ++i) {
            f.run(kDt);
            if (!a->state.onGround && a->position.y > 5.0f)
                off = true;
            const int r = a->pilot.takeReached();
            if (r >= 0) {
                inOrder = inOrder && r == order;
                ++order;
                ++reached;
            }
            if (!a->state.onGround && a->position.y > 20.0f)
                worstBank = std::max(worstBank, std::abs(bankOf(*a)));
            if (a->state.onGround && off)
                sink = std::max(sink, a->touchdownSink);
            if (trace && i % 600 == 0)
                std::printf("    t %5.0f %-12s x %7.1f z %7.1f y %6.1f v %5.1f vs %5.1f pitch %5.1f bank %5.1f coll %.2f rotor %.2f\n", f.time,
                            pilotPhaseName(a->pilot.phase()), a->position.x, a->position.z, a->position.y, glm::length(xzOf(a->velocity)),
                            a->velocity.y, glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), a->state.collective, a->state.rotorSpeed);
        }
        check(off, "lifts off where it stood", 1.0);
        check(reached == 2 && inOrder, "flies the route, both waypoints in order", reached);
        check(glm::degrees(worstBank) < 32.0f, "turns at a helicopter's 25-30 deg of bank at most (deg)", glm::degrees(worstBank));
        check(a->pilot.phase() == PilotPhase::Parked, "and comes back down", int(a->pilot.phase()));
        const float miss = glm::length(glm::vec2(a->position.x, a->position.z));
        check(miss < 6.0f, "onto its spot (m off)", miss);
        check(sink < 2.0f, "gently (m/s sink)", sink);
        f.run(60.0f);
        check(a->state.rotorSpeed < 0.6f, "then shuts down, the rotor running down", a->state.rotorSpeed);
    }
}

// Each of the Helicopters-01 set, the same way as the Lacewing: parked level on its wheels or skids, the rotor
// run up, held down, lifted off on the collective; a hover over its spot; nose down into forward flight at its
// own type's speed; rolling and yawing the right way; the crew's pilot taking off, flying a route and putting
// it back down on its spot; and climbing aboard by its door into the pilot's seat.
void helicopterChecks(const char* slug)
{
    const int model = findAircraft(slug);
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("%s pack not in this build: its checks skipped\n", slug);
        return;
    }
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const FlightSpec& spec = *d.flight;
    const char* name = d.model.c_str();
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    char what[200];
    auto say = [&](const char* fmt) {
        std::snprintf(what, sizeof what, fmt, name);
        return what;
    };
    float pitchInt = 0.0f;
    auto heliHold = [&pitchInt](const Aircraft& a, FlightInput& in, float pitch, float bank) {
        const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
        in.throttleIdle = false;
        pitchInt = std::clamp(pitchInt + 1.5f * (pitch - pitchOf(a)) * kDt, -0.7f, 0.7f);
        in.pitch = std::clamp(4.0f * (pitch - pitchOf(a)) + 1.2f * w.x + pitchInt, -1.0f, 1.0f);
        in.roll = std::clamp(3.0f * (bank - bankOf(a)) - 0.6f * w.z, -1.0f, 1.0f);
        in.yaw = std::clamp(1.5f * w.y, -1.0f, 1.0f);
    };
    std::printf("%s (%s): parked and starting\n", name, d.name.c_str());
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, say("the %s parks"), 1.0);
        if (!a)
            return;
        f.hands = false;
        f.run(4.0f);
        f.hands = true;
        const glm::vec3 start = a->position;
        check(std::abs(glm::degrees(pitchOf(*a))) < 2.0f, "level on its gear, nose to tail (deg)", glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "and side to side (deg)", glm::degrees(bankOf(*a)));
        int touching = 0;
        for (const auto& l : a->legs)
            touching += l.touching ? 1 : 0;
        check(touching == int(d.legs.size()), d.legs[0].skid ? "both skids down, front and back" : "every wheel down", touching);
        // The gear's lowest point on the ground: the wheels or skids stand on it, not in it or above it.
        float lowest = 1e9f;
        for (const auto& leg : d.legs)
            lowest = std::min(lowest, a->toWorld(leg.axle).y - leg.radius);
        check(std::abs(lowest + (d.legs[0].skid ? 0.109f : 0.165f)) < 0.06f, "standing on its gear, not sunk into the ground (m)", lowest);
        check(a->state.rotorSpeed < 0.01f, "rotor still, parked", a->state.rotorSpeed);
        f.run(spec.rotor.spinUp * 1.4f, [](Aircraft&, FlightInput& in) { in.throttleIdle = true; });
        check(a->state.rotorSpeed > 0.97f, "someone at the controls: the rotor comes up to speed", a->state.rotorSpeed);
        check(a->state.onGround && glm::length(a->position - start) < 0.3f, "collective down: it stays on the ground (m)",
              glm::length(a->position - start));
        float lifted = 0.0f;
        f.run(14.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttle = a.state.collective < hoverCollective(spec, 0.0f) * 1.12f ? 1.0f : 0.0f;
            heliHold(a, in, 0.0f, 0.0f);
            lifted = std::max(lifted, a.position.y - start.y);
        });
        check(lifted > 3.0f, "collective up: it lifts off (m)", lifted);
    }
    std::printf("%s: hover and forward flight\n", name);
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 300.0f, 0.0f}, 0.0f, 0.0f);
        float lo = 1e9f, hi = -1e9f, drift = 0.0f;
        pitchInt = 0.0f;
        f.run(20.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, 0.0f, 0.0f);
            in.throttle = std::clamp(0.3f * -a.velocity.y, -1.0f, 1.0f);
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            drift = glm::length(glm::vec2(a.position.x, a.position.z));
        });
        check(hi - lo < 15.0f, "hovers: holds its height within 15 m for 20 s (m)", hi - lo);
        check(drift < 30.0f, "and stays over its spot, cyclic level (m)", drift);
        float vmax = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, -0.17f, 0.0f);
            in.throttle = std::clamp(0.03f * (300.0f - a.position.y) - 0.3f * a.velocity.y, -1.0f, 1.0f);
            vmax = std::max(vmax, a.state.airspeed);
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  v %5.1f  y %6.1f  pitch %5.1f  coll %.2f\n", f.time, a.state.airspeed, a.position.y,
                            glm::degrees(pitchOf(a)), a.state.collective);
        });
        std::snprintf(what, sizeof what, "nose down 10 deg: it flies at its type's speed (%.0f km/h top) (km/h)", spec.cruiseSpeed / 0.8f * 3.6f);
        const float cruise = 0.85f * spec.cruiseSpeed / 0.8f;
        check(vmax > 0.7f * cruise && vmax < 1.3f * cruise, what, vmax * 3.6f);
        const float b0 = bankOf(*a);
        f.run(1.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, -0.17f, 0.0f);
            in.roll = 1.0f;
        });
        const float rate = glm::degrees(bankOf(*a) - b0);
        check(rate > 4.0f && rate < 80.0f, "right cyclic: rolls right (deg in 1 s)", rate);
        Field g;
        Aircraft* b = g.air.spawnFlying(model, {0.0f, 300.0f, 0.0f}, 0.0f, 0.0f);
        const float h0 = headingOf(*b);
        g.run(2.0f, [&](Aircraft& a, FlightInput& in) {
            heliHold(a, in, 0.0f, 0.0f);
            in.yaw = 1.0f;
        });
        check(glm::degrees(wrap(headingOf(*b) - h0)) > 10.0f, "right pedal: the nose swings right (deg in 2 s)",
              glm::degrees(wrap(headingOf(*b) - h0)));
    }
    std::printf("%s: the crew's pilot\n", name);
    {
        Field f;
        f.hands = false;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        f.run(2.0f);
        FlightPlan plan;
        plan.hasArrival = true;
        plan.arrival.name = "pad";
        plan.arrival.start = {0.0f, 0.0f, 0.0f};
        plan.arrival.end = {0.0f, 0.0f, 30.0f};
        const float v = std::min(60.0f, spec.cruiseSpeed);
        plan.route = {{{0.0f, 2000.0f}, 200.0f, v, "north"}, {{-1500.0f, 1000.0f}, 200.0f, v, "west"}};
        a->pilot.fly(*a, plan);
        int reached = 0, order = 0;
        bool inOrder = true, off = false;
        float worstBank = 0.0f, sink = 0.0f;
        for (int i = 0; i < int(700.0f / kDt) && a->pilot.phase() != PilotPhase::Parked; ++i) {
            f.run(kDt);
            if (!a->state.onGround && a->position.y > 5.0f)
                off = true;
            const int r = a->pilot.takeReached();
            if (r >= 0) {
                inOrder = inOrder && r == order;
                ++order;
                ++reached;
            }
            if (!a->state.onGround && a->position.y > 20.0f)
                worstBank = std::max(worstBank, std::abs(bankOf(*a)));
            if (a->state.onGround && off)
                sink = std::max(sink, a->touchdownSink);
            if (trace && i % 600 == 0)
                std::printf("    t %5.0f %-12s x %7.1f z %7.1f y %6.1f v %5.1f vs %5.1f pitch %5.1f bank %5.1f coll %.2f rotor %.2f\n", f.time,
                            pilotPhaseName(a->pilot.phase()), a->position.x, a->position.z, a->position.y, glm::length(xzOf(a->velocity)),
                            a->velocity.y, glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), a->state.collective, a->state.rotorSpeed);
        }
        check(off, "lifts off where it stood", 1.0);
        check(reached == 2 && inOrder, "flies the route, both waypoints in order", reached);
        check(glm::degrees(worstBank) < 32.0f, "turns at a helicopter's 25-30 deg of bank at most (deg)", glm::degrees(worstBank));
        check(a->pilot.phase() == PilotPhase::Parked, "and comes back down", int(a->pilot.phase()));
        const float miss = glm::length(glm::vec2(a->position.x, a->position.z));
        check(miss < 8.0f, "onto its spot (m off)", miss);
        check(sink < 2.0f, "gently (m/s sink)", sink);
    }
    zephyrineGameChecks(model, name, 0.0f, 0.0f, false);
}

const char* const kHelicopters01[] = {"kestren-shoebill", "orlo-deathwatch", "orlo-ladybird", "orlo-stonefly", "orlo-midge",
                                      "orlo-goliath-beetle", "orlo-katydid", "orlo-cranefly", "orlo-hawkmoth", "orlo-june-bug",
                                      "orlo-luna-moth", "kestren-wryneck", "kestren-dipper", "kestren-phalarope", "orlo-bumblebee",
                                      "orlo-carpenter-bee", "orlo-titan-beetle"};

// The Planes-01 set (propeller aeroplanes sized by planeFlight from their own types' tables): each one parks level
// on its wheels, takes off, climbs, holds its height hands off, rolls, stalls about where its numbers say, and the
// crew's pilot flies it round and lands it; Teo boards it and sits in each seat the way the seat faces.
const char* const kPlanes01[] = {"kestren-wheatear", "kestren-whimbrel", "kestren-stonechat", "kestren-turnstone",
                                 "kestren-redstart", "kestren-sanderling", "kestren-godwit", "kestren-dabchick",
                                 "kestren-treecreeper", "kestren-hoopoe", "kestren-whitethroat", "marrable-no1",
                                 "kestren-graupel", "kestren-foehn", "kestren-hoarfrost",
                                 "kestren-afterglow", "kestren-overcast",
                                 "kestren-permafrost", "kestren-downburst"};

void planeChecks(const char* slug)
{
    const int model = findAircraft(slug);
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("%s pack not in this build: its checks skipped\n", slug);
        return;
    }
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const FlightSpec& spec = *d.flight;
    const char* name = d.model.c_str();
    const AirPackInfo* info = airPackInfo(d.slug);
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    const float vs = Pilot::stallSpeed(spec, 0, 0.0f);
    std::printf("%s (%s): parked (clean stall %.0f kt, cruise %.0f kt)\n", name, d.name.c_str(), vs / kKt, spec.cruiseSpeed / kKt);
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "it parks", 1.0);
        if (!a)
            return;
        f.run(6.0f);
        const glm::vec3 start = a->position;
        f.run(6.0f);
        check(glm::length(glm::vec2(a->position.x - start.x, a->position.z - start.z)) < 0.05f, "brake set: it stays put (m)",
              glm::length(a->position - start));
        // (A taildragger's sits tipped back about its main wheels, which are ahead of it.)
        const float tip = spec.tailwheel ? spec.restPitch : 0.0f;
        const float standY = (info->originAboveGround() - 0.22f) * std::cos(tip) - d.legs[0].axle.z * std::sin(tip);
        check(std::abs(a->position.y - standY) < 0.15f, "it stands at its own height (m)", a->position.y);
        check(std::abs(glm::degrees(pitchOf(*a)) - glm::degrees(spec.restPitch)) < 2.0f, "at its own attitude, nose to tail (deg)",
              glm::degrees(pitchOf(*a)));
        check(std::abs(glm::degrees(bankOf(*a))) < 0.5f, "level, wing to wing (deg)", glm::degrees(bankOf(*a)));
        // (Every wheel: not the skids it lands on once it's let its trolley go.)
        int touching = 0, wheels = 0;
        for (size_t k = 0; k < a->legs.size(); ++k) {
            const bool landingSkid = d.legs[k].skid && d.legs[k].stays;
            wheels += landingSkid ? 0 : 1;
            touching += a->legs[k].touching && !landingSkid ? 1 : 0;
        }
        check(touching == wheels, "every wheel on the ground", touching);
    }
    std::printf("%s: take-off\n", name);
    {
        Field f;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, -3000.0f}, 0.0f);
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.parkingBrake = true; });
        f.run(kDt, [](Aircraft&, FlightInput& in) { in.flaps = 1; });
        f.run(10.0f);
        const float startZ = a->position.z;
        const float vs1 = Pilot::stallSpeed(spec, 1, 0.0f);
        const bool flyer = spec.mass < 400.0f && spec.wingArea > 30.0f;
        bool rotated = false, off = false, gearUp = false;
        float offAt = 0.0f, offSpeed = 0.0f;
        f.run(70.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            const float ias = a.state.airspeed;
            if (!rotated && ias > 1.15f * vs1)
                rotated = true;
            if (rotated)
                // (The 1903 flyer climbs only a little faster than it flies: nose barely up, gathering speed.)
                hold(a, in, glm::radians(a.state.onGround ? 7.0f : flyer ? std::clamp(3.0f + 1.5f * (ias - 12.0f), 1.0f, 9.0f) : 8.0f), 0.0f, a.state.onGround ? 14.0f : 8.0f);
            else
                in.roll = std::clamp(-2.0f * bankOf(a), -1.0f, 1.0f);
            if (a.state.onGround)
                in.yaw = std::clamp(0.2f * a.position.x - 2.0f * wrap(headingOf(a)), -1.0f, 1.0f);
            if (!off && !a.state.onGround && a.position.y > info->originAboveGround() + 1.0f) {
                off = true;
                offAt = a.position.z - startZ;
                offSpeed = ias;
            }
            if (!gearUp && !spec.fixedGear && ((off && a.position.y > 30.0f) || (spec.dropsGear && a.sinceGround > 1.0f && !a.state.onGround))) {
                in.gear = true;
                gearUp = true;
            }
            if (trace && int(f.time * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  x %6.0f  ias %5.1f kt  pitch %5.1f  vy %5.1f  ground %d\n", f.time, a.position.z - startZ,
                            ias / kKt, glm::degrees(pitchOf(a)), a.velocity.y, int(a.state.onGround));
        });
        // (A heavy freighter needs most of a long runway: the An-124's 3,000 m at its heaviest.)
        const float runLimit = spec.mass > 60000.0f ? 3000.0f : 1100.0f;
        check(off && offAt < runLimit, "off the ground inside 1,100 m (a heavy freighter 3,000) (m)", offAt);
        check(offSpeed > 1.05f * vs1 && offSpeed < (flyer ? 1.8f : 1.6f) * vs1, "lifts off a little over its flaps-1 stall (kt; the 1903 flyer gathers speed low first)", offSpeed / kKt);
        // (The 1903 flyer barely: it flew a few feet up. A rocket plane goes up like one; a jet fighter, the MiG-15's
        // class, at up to 50.)
        const float climbLo = flyer ? 0.05f : 2.5f, climbHi = spec.rocketBurn > 0.0f ? 90.0f : spec.propPower <= 0.0f ? 55.0f : 30.0f;
        check(a->velocity.y > climbLo && a->velocity.y < climbHi, "climbs (m/s; a racing Bearcat's 26, a jet fighter's 50, a rocket plane's 80)", a->velocity.y);
        check(!a->state.stalled, "never stalled", 0.0);
        if (!spec.fixedGear)
            check(a->state.gear < 0.05f, "its wheels fold away", a->state.gear);
    }
    std::printf("%s: in the air\n", name);
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, spec.cruiseSpeed);
        // (A rocket's thrust doesn't fall off with speed: left at the share that holds its cruise.)
        float lever = 0.75f;
        if (spec.rocketBurn > 0.0f) {
            const float q = 0.5f * airDensity(1500.0f) * spec.cruiseSpeed * spec.cruiseSpeed;
            const float cl = spec.mass * 9.81f / (q * spec.wingArea);
            lever = std::clamp(q * spec.wingArea * (spec.CD0 + spec.inducedK * cl * cl + spec.gearCD * 0.0f) / spec.thrust, 0.1f, 1.0f);
        } else if (spec.propPower <= 0.0f) {
            // (A jet's too: three quarters of a fighter's thrust at its touring speed climbs at 50 m/s. The lever
            // whose thrust, as totalThrust gives it, matches the drag there.)
            const float q = 0.5f * airDensity(1500.0f) * spec.cruiseSpeed * spec.cruiseSpeed;
            const float cl = spec.mass * 9.81f / (q * spec.wingArea);
            const float drag = q * spec.wingArea * (spec.CD0 + spec.inducedK * cl * cl);
            FlightState probe;
            float lo = 0.0f, hi = 1.0f;
            for (int i = 0; i < 30; ++i) {
                probe.n1.fill(0.5f * (lo + hi));
                (totalThrust(spec, probe, spec.cruiseSpeed, 1500.0f) < drag ? lo : hi) = 0.5f * (lo + hi);
            }
            lever = std::clamp(0.5f * (lo + hi), 0.1f, 1.0f);
        }
        a->state.throttleLever = lever;
        a->state.n1.fill(lever);
        float lo = 1e9f, hi = -1e9f, worstBank = 0.0f;
        f.run(60.0f, [&](Aircraft& a, FlightInput&) {
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  ias %5.1f kt  y %6.0f  alpha %5.1f  pitch %5.1f\n", f.time, a.state.airspeed / kKt, a.position.y,
                            glm::degrees(a.state.alpha), glm::degrees(pitchOf(a)));
            lo = std::min(lo, a.position.y);
            hi = std::max(hi, a.position.y);
            worstBank = std::max(worstBank, std::abs(bankOf(a)));
        });
        // (Not trimmed for the 75% power it's left at: the speed it gains goes into height, as the square of its
        // speed, so a racer's swing is bigger.)
        const float swing = 200.0f * std::max(1.0f, (spec.cruiseSpeed / 100.0f) * (spec.cruiseSpeed / 100.0f));
        check(hi - lo < swing, "holds its height within 200 m (more for a racer) for a minute, hands off (m)", hi - lo);
        check(glm::degrees(worstBank) < 6.0f, "wings stay level (deg)", glm::degrees(worstBank));
        // (Rolled about its own nose: a fast-rolling trainer goes past 90 deg inside the second, where the bank
        // angle folds back.)
        float rolled = 0.0f;
        f.run(1.0f, [&rolled](Aircraft& a, FlightInput& in) {
            in.roll = 1.0f;
            rolled += std::abs(glm::dot(a.angularVelocity, a.rotation * glm::vec3(0.0f, 0.0f, 1.0f))) * kDt;
        });
        const float rate = glm::degrees(rolled);
        // (Wing warping on the 1903 flyer: a few degrees a second.)
        const float rollLo = spec.mass < 400.0f && spec.wingArea > 30.0f ? 4.0f : spec.mass > 60000.0f ? 5.0f : 15.0f; // (a freighter's 5-15)
        check(rate > rollLo && rate < 330.0f, "full aileron: rolls 15-330 deg/s (deg in 1 s; the 1903 flyer's warping 4)", rate);
        f.run(15.0f, [](Aircraft& a, FlightInput& in) { hold(a, in, 0.02f, 0.0f, 3.0f); });
        check(std::abs(glm::degrees(bankOf(*a))) < 5.0f, "and back level again (deg)", glm::degrees(bankOf(*a)));
        f.run(40.0f, [](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            hold(a, in, 0.03f, 0.0f, 3.0f);
        });
        // (Its top speed is at sea level; at 1,500 m the thinner air takes some of the engines' power.)
        check(a->state.airspeed > 0.72f * spec.cruiseSpeed / 0.78f, "full power, level at 1,500 m: near its top speed (kt)",
              a->state.airspeed / kKt);
    }
    std::printf("%s: stall\n", name);
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, 1.4f * vs);
        a->state.throttleLever = 0.0f;
        a->state.n1.fill(0.0f);
        bool stalled = false;
        float stallSpeed = 0.0f;
        f.run(150.0f, [&](Aircraft& a, FlightInput& in) { // (a clean racer slows slowly at idle)
            in.throttleIdle = true;
            const float ias = a.state.airspeed * std::sqrt(airDensity(a.position.y) / airDensity(0.0f));
            if (!stalled)
                hold(a, in, std::clamp(0.004f * (1500.0f - a.position.y) - 0.02f * a.velocity.y, -0.1f, 0.4f), 0.0f, 3.0f);
            if (trace && int(f.time * 60.0f + 0.5f) % 300 == 0)
                std::printf("    t %5.1f  ias %5.1f kt  y %6.0f  alpha %5.1f  pitch %5.1f  elev %5.2f\n", f.time, ias / kKt, a.position.y,
                            glm::degrees(a.state.alpha), glm::degrees(pitchOf(a)), in.pitch);
            if (!stalled && a.state.stalled) {
                stalled = true;
                stallSpeed = ias;
            }
        });
        check(stalled, "held level at idle it slows and stalls", stallSpeed / kKt);
        check(stallSpeed > 0.85f * vs && stallSpeed < 1.2f * vs, "near its clean stall speed (kt)", stallSpeed / kKt);
    }
    pilotChecks(model);
    zephyrineGameChecks(model, name, spec.cruiseSpeed * 0.8f, 0.7f);
}

// The Cumulus blimp: on its mast, floating, its hull, fins, engines and the crew's pilot.
void cumulusChecks()
{
    const int model = findAircraft("kestren-cumulus");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Cumulus pack not in this build: its checks skipped\n");
        return;
    }
    const FlightSpec& spec = *aircraftCatalogue()[size_t(model)].flight;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    auto headingDeg = [](const Aircraft& a) {
        const glm::vec3 n = a.rotation * glm::vec3(0, 0, 1);
        return glm::degrees(-std::atan2(n.x, n.z));
    };
    std::printf("Cumulus: on its mast\n");
    {
        Field f;
        f.hands = false;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        check(a != nullptr, "the Cumulus moors", 1.0);
        if (!a)
            return;
        const glm::vec3 mast = a->mast;
        f.run(20.0f);
        check(a->moored && a->state.onGround, "on its mast and its wheel", a->moored ? 1.0 : 0.0);
        const glm::vec3 nosePt = a->toWorld(spec.envelope.nose);
        check(glm::length(nosePt - mast) < 1.0f, "nose in the mast's cup (m off)", glm::length(nosePt - mast));
        check(std::abs(glm::degrees(pitchOf(*a))) < 6.0f && std::abs(glm::degrees(bankOf(*a))) < 1.0f,
              "hanging level under its gas (pitch deg)", glm::degrees(pitchOf(*a)));
        redline::audio::AudioDevice mixer(false);
        AircraftAudio audio(mixer);
        audio.update(f.air, 0, a->toWorld(glm::vec3(30.0f, 3.0f, 0.0f)), glm::vec3(-1.0f, 0.0f, 0.0f), false);
        check(audio.outsidePlaying() == 0, "moored with nobody aboard: quiet", audio.outsidePlaying());
        // A breeze across it: it swings round the mast until its nose points into the wind.
        f.air.windAt = [](const glm::vec3&) { return glm::vec3(6.0f, 0.0f, 0.0f); }; // blowing toward +X
        f.run(240.0f);
        const float into = headingDeg(*a); // into a wind from -X: nose toward -X, heading +90 (right)
        check(std::abs(into - 90.0f) < 25.0f, "a breeze swings it round its mast, nose into the wind (heading deg)", into);
        check(glm::length(a->toWorld(spec.envelope.nose) - mast) < 1.5f, "still held at the nose (m)",
              glm::length(a->toWorld(spec.envelope.nose) - mast));
    }
    std::printf("Cumulus: floating\n");
    {
        check(airshipStaticLift(spec, 0.0f) == airshipStaticLift(spec, 2000.0f), "the gas lifts the same up to its pressure height", 1.0);
        check(airshipStaticLift(spec, 3500.0f) < 0.9f * airshipStaticLift(spec, 1000.0f), "above it the lift falls away",
              airshipStaticLift(spec, 3500.0f) / airshipStaticLift(spec, 1000.0f));
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 300.0f, 0.0f}, 0.0f, 0.0f);
        f.run(60.0f, [](Aircraft&, FlightInput& in) { in.throttleIdle = true; in.throttle = 0.0f; });
        check(a->velocity.y < -0.2f && a->velocity.y > -3.5f, "engines idle and stopped: it sinks slowly, flown heavy (m/s)", a->velocity.y);
        check(std::abs(glm::degrees(pitchOf(*a))) < 6.0f && std::abs(glm::degrees(bankOf(*a))) < 1.0f, "and hangs level (deg)",
              glm::degrees(pitchOf(*a)));
    }
    float pitchInt = 0.0f;
    auto holdPitch = [&pitchInt](const Aircraft& a, FlightInput& in, float want) {
        const glm::vec3 w = glm::inverse(a.rotation) * a.angularVelocity;
        pitchInt = std::clamp(pitchInt + 0.3f * (want - pitchOf(a)) * kDt, -0.6f, 0.6f);
        in.pitch = std::clamp(4.0f * (want - pitchOf(a)) + 8.0f * w.x + pitchInt, -1.0f, 1.0f);
        in.yaw = std::clamp(10.0f * w.y, -1.0f, 1.0f);
    };
    std::printf("Cumulus: flying\n");
    {
        Field f;
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 300.0f, 0.0f}, 0.0f, 10.0f);
        pitchInt = 0.0f;
        float top = 0.0f;
        f.run(180.0f, [&](Aircraft& a, FlightInput& in) {
            in.throttleFull = true;
            holdPitch(a, in, 0.06f);
            top = std::max(top, a.state.airspeed);
        });
        check(top > 18.0f && top < 26.0f, "flat out: about 80 km/h (m/s)", top);
        {
            redline::audio::AudioDevice mixer(false);
            AircraftAudio audio(mixer);
            const glm::vec3 right(-1.0f, 0.0f, 0.0f);
            audio.update(f.air, 0, a->toWorld(glm::vec3(40.0f, 3.0f, 0.0f)), right, false);
            check(audio.outsidePlaying() == 1, "its engines heard from beside it", audio.outsidePlaying());
            const AirPackInfo* info = airPackInfo("kestren-cumulus");
            const glm::vec3* seat = info ? info->point("seat_passenger") : nullptr;
            audio.update(f.air, a->id, a->toWorld(seat ? *seat + glm::vec3(0.0f, 0.6f, 0.0f) : glm::vec3(0.0f, 2.5f, 0.0f)), right, false);
            check(audio.cabinGain() > 0.5f, "and in the gondola, its cabin (real recordings, s)",
                  redline::audio::SoundBank::shared().get("aircraft/gondola_cruise") ? double(redline::audio::SoundBank::shared().get("aircraft/gondola_cruise")->seconds()) : 0.0);
        }
        const float y0 = a->position.y;
        f.run(20.0f, [&](Aircraft&, FlightInput& in) { in.throttleFull = true; in.pitch = 1.0f; in.yaw = 0.0f; });
        check(glm::degrees(pitchOf(*a)) > 8.0f && a->velocity.y > 1.0f, "elevator wheel back: nose up and climbing (deg)",
              glm::degrees(pitchOf(*a)));
        check(a->position.y > y0 + 10.0f, "and gains height (m)", a->position.y - y0);
        pitchInt = 0.0f;
        f.run(40.0f, [&](Aircraft& a, FlightInput& in) { holdPitch(a, in, 0.04f); });
        const float h0 = headingDeg(*a);
        float fastest = 0.0f;
        f.run(20.0f, [&](Aircraft& a, FlightInput& in) {
            holdPitch(a, in, 0.04f);
            in.yaw = 1.0f;
            fastest = std::max(fastest, std::abs(glm::degrees(a.angularVelocity.y)));
        });
        if (trace)
            std::printf("    after the turn: v %.1f pitch %.1f bank %.1f heading %.1f (from %.1f)\n", a->state.airspeed,
                        glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), headingDeg(*a), h0);
        float turned = headingDeg(*a) - h0;
        if (turned < -180.0f)
            turned += 360.0f;
        check(turned > 45.0f, "full right rudder: it turns right (deg in 20 s)", turned);
        check(fastest < 15.0f, "slowly, as a blimp does (deg/s at most)", fastest);
        // Reversed propellers in the air: it stops.
        float slowest = 1e9f;
        f.run(75.0f, [&](Aircraft& a, FlightInput& in) {
            holdPitch(a, in, 0.0f);
            in.throttleFull = false;
            in.throttleIdle = true;
            in.reverse = true;
            slowest = std::min(slowest, a.state.airspeed);
        });
        if (trace)
            std::printf("    reversed: v %.1f pitch %.1f thrust %.0f reverse %.2f n1 %.2f\n", a->state.airspeed, glm::degrees(pitchOf(*a)),
                        a->state.thrust, a->state.reverse, a->state.n1[0]);
        check(slowest < 2.5f, "propellers reversed: it comes to a stop in the air (m/s)", slowest);
        check((glm::inverse(a->rotation) * a->velocity).z < -2.0f, "and then backs up", (glm::inverse(a->rotation) * a->velocity).z);
    }
    std::printf("Cumulus: the crew's pilot (a blimp ride)\n");
    {
        Field f;
        f.hands = false;
        Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
        f.run(2.0f);
        FlightPlan plan;
        plan.hasArrival = true;
        plan.arrival.name = "mast";
        plan.arrival.start = {0.0f, 0.0f, 0.0f};
        plan.arrival.end = {0.0f, 0.0f, 30.0f};
        plan.route = {{{0.0f, 1500.0f}, 200.0f, 13.5f, "north"}, {{-1200.0f, 800.0f}, 220.0f, 13.5f, "west"}};
        a->pilot.fly(*a, plan);
        check(a->pilot.phase() == PilotPhase::LineUp, "casting off where it's moored", int(a->pilot.phase()));
        int reached = 0, order = 0;
        bool inOrder = true, off = false;
        float worstBank = 0.0f, sink = 0.0f, highest = 0.0f;
        bool castOff = false;
        for (int i = 0; i < int(1500.0f / kDt) && a->pilot.phase() != PilotPhase::Parked; ++i) {
            f.run(kDt);
            if (!a->state.onGround && a->position.y > 5.0f)
                off = true;
            castOff = castOff || !a->moored;
            highest = std::max(highest, a->position.y);
            const int r = a->pilot.takeReached();
            if (r >= 0) {
                inOrder = inOrder && r == order;
                ++order;
                ++reached;
            }
            if (!a->state.onGround)
                worstBank = std::max(worstBank, std::abs(bankOf(*a)));
            if (a->state.onGround && off)
                sink = std::max(sink, a->touchdownSink);
            if (trace && i % 600 == 0)
                std::printf("    t %5.0f %-12s x %7.1f z %7.1f y %6.1f v %5.1f vs %5.1f pitch %5.1f hdg %6.1f lever %.2f\n", f.time,
                            pilotPhaseName(a->pilot.phase()), a->position.x, a->position.z, a->position.y, a->state.airspeed,
                            a->velocity.y, glm::degrees(pitchOf(*a)), headingDeg(*a), a->state.throttleLever);
        }
        check(off && castOff, "casts off and rises", highest);
        check(highest > 150.0f, "up to its cruising height (m)", highest);
        check(reached == 2 && inOrder, "flies the route, both waypoints in order", reached);
        check(glm::degrees(worstBank) < 12.0f, "level all the way (deg of bank at most)", glm::degrees(worstBank));
        check(a->pilot.phase() == PilotPhase::Parked, "and comes back down", int(a->pilot.phase()));
        const float miss = glm::length(glm::vec2(a->position.x, a->position.z));
        check(miss < 25.0f, "by its spot (m off)", miss);
        check(sink < 2.5f, "gently onto its wheel (m/s sink)", sink);
        // (Parked, it may still be settling off a bounce in the wind: the ground crew takes it when it's down.)
        for (int k = 0; k < 30 && !a->moored; ++k)
            f.run(1.0f);
        if (!a->moored)
            std::printf("    not moored: on the ground %d (off %.1f s), y %.2f, velocity %.2f %.2f %.2f, pilot %s\n", int(a->state.onGround),
                        a->sinceGround, a->position.y, a->velocity.x, a->velocity.y, a->velocity.z, pilotPhaseName(a->pilot.phase()));
        check(a->moored, "and back on a mast", a->moored ? 1.0 : 0.0);
    }
    zephyrineGameChecks(model, "Cumulus", 13.5f, 0.4f);
}

// The dev menu's "Fly it from here": the aircraft appears 600 m over a street with Teo in the captain's seat,
// and his stick and yoke fly it (12-26: on the PC the path looked the same each flight, so prove the controls
// reach it).
void byHandChecks(int model)
{
    using namespace sandbox;
    std::printf("Flying it by hand from the take-over (%s)\n", aircraftCatalogue()[size_t(model)].slug.c_str());
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    Aircraft* a = sim.aircraft().spawnFlying(model, {900.0f, 640.0f, -480.0f}, 0.0f, 130.0f);
    check(a != nullptr, "in the air over a street", 1.0);
    if (!a)
        return;
    a->state.throttleLever = 0.6f;
    a->state.n1.fill(0.6f);
    sim.putPlayerInCockpit(*a);
    auto run = [&](const SimInput& in, float seconds) {
        for (int i = 0; i < int(seconds * 60.0f + 0.5f); ++i) {
            sim.update(in, sandbox::Simulation::kStep);
            sim.takeMessages();
        }
    };
    SimInput level;
    run(level, 1.0f);
    check(sim.playerAircraft() == a && sim.aircraftSeat() == sim.aircraft().design(*a).captainSeat && !a->pilot.engaged(),
          "in the captain's seat, the controls his (no pilot flying)", 1.0);
    const float h0 = headingOf(*a);
    SimInput right;
    right.flight.roll = 1.0f;
    run(right, 4.0f);
    const float bank = glm::degrees(bankOf(*a));
    run(level, 6.0f);
    const float turned = glm::degrees(wrap(headingOf(*a) - h0));
    check(bank > 15.0f, "full right aileron: it rolls right (deg of bank in 4 s)", bank);
    check(std::abs(turned) > 5.0f, "and turns (deg of heading)", turned);
    const float p0 = glm::degrees(pitchOf(*a));
    SimInput back;
    back.flight.pitch = 1.0f;
    // (With the flight assist on, the yoke asks for a climb a few degrees a second, as fly-by-wire does: give it 3 s.)
    run(back, 3.0f);
    check(glm::degrees(pitchOf(*a)) > p0 + 2.0f, "the yoke back: the nose comes up (deg)", glm::degrees(pitchOf(*a)) - p0);
}

// Flown by hand into the lake, nose down at full power (the PC's 12-26 by-hand run dived the Solstice in at
// ~900 km/h and Teo's health stayed full): the aircraft is wrecked and he doesn't live through it. And a hard
// landing on the runway, or a parked one bumped, wrecks nothing.
void crashChecks(int model)
{
    using namespace sandbox;
    std::printf("Crashing it (%s)\n", aircraftCatalogue()[size_t(model)].slug.c_str());
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    // Open water east of the city: the first point 2 km out with the lake under it.
    glm::vec2 lake{0.0f};
    for (float x = 1700.0f; x < 6000.0f && lake.x == 0.0f; x += 50.0f)
        if (world->groundHeight({x, -800.0f}) < kWaterLevel - 5.0f && world->groundHeight({x + 600.0f, -800.0f}) < kWaterLevel - 5.0f)
            lake = {x + 600.0f, -800.0f};
    check(lake.x != 0.0f, "found open lake east of the city", lake.x);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    // 500 m up, 1.2 km short of the spot, flying at it (east is +x: yaw 90 deg).
    Aircraft* a = sim.aircraft().spawnFlying(model, {lake.x - 1200.0f, 500.0f, lake.y}, 1.5707963f, 150.0f);
    if (!a)
        return;
    a->state.throttleLever = 1.0f;
    a->state.n1.fill(1.0f);
    sim.putPlayerInCockpit(*a);
    SimInput dive;
    dive.flight.pitch = -1.0f;
    dive.flight.throttle = 1.0f;
    float fastest = 0.0f;
    int t = 0;
    for (; t < 60 * 60 && !a->wrecked; ++t) {
        sim.update(dive, sandbox::Simulation::kStep);
        sim.takeMessages();
        fastest = std::max(fastest, glm::length(a->velocity));
        if (std::getenv("REDLINE_AIR_TRACE") && (t % 30 == 0 || a->position.y < 60.0f))
            std::printf("    t %5.1f alt %6.1f v %5.1f seat %d state %d\n", t / 60.0f, a->position.y, glm::length(a->velocity), sim.seatAircraft() == a,
                        int(sim.player().state()));
    }
    for (int i = 0; i < 120; ++i) {
        sim.update(SimInput{}, sandbox::Simulation::kStep);
        sim.takeMessages();
    }
    check(a->wrecked, "nose down into the lake at full power: wrecked (km/h at the end)", fastest * 3.6f);
    check(sim.wasted() && sim.health() <= 0.0f, "and Teo at the controls is wasted (health)", sim.health());
    check(!sim.playerAircraft() && !sim.seatAircraft(), "out of the seat (thrown clear of it)", 1.0);
}

// The dev menu's "Pilot flies you round Kaskaw" as played on the PC (12-26): the aircraft appears 600 m over a
// street with Teo in a cabin seat and the crew's pilot flying; he gets up and stands in the cabin while it flies
// the tour, round the circuit and down onto the runway. He stays aboard, on its floor, the whole way.
void tourChecks(int model, float floorLo, float floorHi)
{
    using namespace sandbox;
    const std::string slug = aircraftCatalogue()[size_t(model)].slug;
    std::printf("Standing in the cabin through a pilot's tour (%s)\n", slug.c_str());
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sandbox::SimInput idle;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    Aircraft* a = sim.aircraft().spawnFlying(model, {900.0f, 640.0f, -480.0f}, 0.0f, 130.0f);
    check(a != nullptr, "in the air over a street", 1.0);
    if (!a)
        return;
    a->state.throttleLever = 0.6f;
    a->state.n1.fill(0.6f);
    sim.askPilot(*a);
    const AirPackInfo* info = sim.aircraft().info(*a);
    const std::string seat = info && info->point("seat_first") ? "seat_first" : info && info->point("seat_lounge") ? "seat_lounge"
                                                                                                                 : sim.aircraft().passengerSeat(*a);
    sim.seatPlayerInAircraft(*a, seat);
    auto run = [&](float seconds) {
        for (int i = 0; i < int(seconds * 60.0f + 0.5f); ++i) {
            sim.update(idle, sandbox::Simulation::kStep);
            sim.takeMessages();
        }
    };
    run(3.0f);
    check(sim.seatAircraft() == a && a->pilot.flying(), (std::string("in ") + seat + ", the crew's pilot flying").c_str(), 1.0);
    sandbox::SimInput f;
    f.enterExit = true;
    sim.update(f, sandbox::Simulation::kStep);
    run(2.0f);
    auto local = [&]() { return a->toLocal(sim.player().feet()); };
    const glm::vec3 l0 = local();
    check(sim.cabinAircraft() == a && sim.player().state() == sandbox::Player::State::OnFoot, "F: up out of the seat, standing in the cabin",
          int(sim.player().state()));
    check(l0.y > floorLo && l0.y < floorHi, "on the cabin's floor, not up through its roof (m above the origin)", l0.y);
    // The tour's first three stops (a lap of the island is 40 minutes): aboard all the way, on the floor, through
    // its turns. (No landing yet: the tour's runway comes with Kaskaw International.)
    const int stops = std::min(3, int(a->pilot.plan().route.size()));
    int reached = 0, leg = a->pilot.leg();
    bool aboard = true;
    float lostAt = -1.0f;
    const float limit = std::getenv("REDLINE_TOUR_SECONDS") ? std::strtof(std::getenv("REDLINE_TOUR_SECONDS"), nullptr) : 1500.0f;
    float t = 0.0f, lowest = 1e9f;
    for (; t < limit && reached < stops; t += 1.0f) {
        run(1.0f);
        if (a->pilot.leg() != leg) { // (the game takes the pilot's "reached" for its own messages)
            leg = a->pilot.leg();
            ++reached;
        }
        const glm::vec3 l = local();
        const float off = std::max(floorLo - l.y, l.y - floorHi);
        if (aboard && (sim.cabinAircraft() != a || off > 0.0f)) {
            aboard = false;
            lostAt = t;
            std::printf("    lost him at %.0f s (%s): cabin %d state %d local %.2f %.2f %.2f, world y %.1f, aircraft y %.1f pitch %.1f bank %.1f\n",
                        t, pilotPhaseName(a->pilot.phase()), sim.cabinAircraft() == a, int(sim.player().state()), l.x, l.y, l.z,
                        sim.player().feet().y, a->position.y, glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)));
        }
        lowest = std::min(lowest, a->position.y);
        if (trace && (int(t) % 10 == 0 || (std::getenv("REDLINE_TOUR_FINE") && t > std::strtof(std::getenv("REDLINE_TOUR_FINE"), nullptr))))
            std::printf("    t %4.0f %-14s alt %6.0f want %6.0f ias %5.1f lever %.2f pitch %5.1f bank %5.1f vs %5.1f local %6.2f %6.2f %6.2f cabin %d state %d\n", t, pilotPhaseName(a->pilot.phase()),
                        a->position.y, a->pilot.nextWaypoint() ? a->pilot.nextWaypoint()->altitude : -1.0f, a->state.airspeed, a->state.throttleLever,
                        glm::degrees(pitchOf(*a)), glm::degrees(bankOf(*a)), a->velocity.y, l.x, l.y, l.z, sim.cabinAircraft() == a, int(sim.player().state()));
    }
    check(reached >= stops, "flies the tour on, three stops round the island (stops reached)", reached);
    check(aboard, "he stays aboard, on the cabin floor, all the way (s when lost)", lostAt);
    float tourLow = 1e9f;
    for (const auto& w : a->pilot.plan().route)
        tourLow = std::min(tourLow, w.altitude);
    check(lowest > tourLow - 60.0f, "and the pilot holds the tour's height with him walking about (m under its lowest; it sank into the lake before)",
          tourLow - lowest);
}

// A whole pilot's tour, as asked for in the cabin (12-27): once round the island, then down at Kaskaw
// International. It comes back, lines up, lands, stops, taxis clear of the runway and parks, with Teo alive
// aboard and the aircraft whole; then he walks off.
// The PC check's hidden runs (flightpc A, B, C) in the real world: its weather and wind, Teo at the controls,
// the keys as main.cpp turns them into the controls, a [flight] line a second. REDLINE_AIR_ONLY=keys:A|B|C.
struct KeyHold {
    long from, to;
    const char* keys;
};
struct KeyRun {
    float lowestBank = 0.0f, highestBank = 0.0f, headingStart = 0.0f, betaWorstEarly = 0.0f, heightStart = 0.0f, heightEnd = 0.0f,
          heightLow = 1e9f, heightHigh = -1e9f, bankAtEnd = 0.0f, headingAt120 = 0.0f, headingEnd = 0.0f, maxRate = 0.0f;
    bool stalledEver = false, stalledBeforeRudder = false;
    float pitchSwingEarly = 0.0f;
    float alphaLowLate = 0.0f, heightAtRecover = 0.0f, heightAtOut = -1.0f, bankPastLevel = 0.0f;
};
KeyRun keyFlight(const char* slug, float alt, float speed, float lever, const std::vector<KeyHold>& holds, long frames, long rudderFrom = -1,
                 long recoverFrom = -1, long releasedAt = -1)
{
    using namespace sandbox;
    KeyRun out;
    const int model = findAircraft(slug);
    if (model < 0 || !aircraftAvailable(model))
        return out;
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sim.bodyEnabled = false;
    sim.dropPlayerAt(3020.0f, 3790.0f, 0.0f);
    const glm::vec3 me = sim.player().feet();
    const float yaw = std::atan2(std::sin(sim.player().yaw()), std::cos(sim.player().yaw()));
    Aircraft* a = sim.aircraft().spawnFlying(model, me + glm::vec3(0.0f, alt, 0.0f), yaw, speed);
    if (!a)
        return out;
    sim.putPlayerInCockpit(*a);
    if (lever >= 0.0f) {
        a->state.throttleLever = lever;
        a->state.n1.fill(lever);
    }
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    const auto hdg = [&] {
        const glm::vec3 fw = a->rotation * glm::vec3(0, 0, 1);
        return glm::degrees(-std::atan2(fw.x, fw.z));
    };
    out.headingStart = hdg();
    out.heightStart = a->position.y;
    float lastH = out.headingStart;
    for (long frame = 0; frame < frames; ++frame) {
        SimInput in;
        FlightInput& f = in.flight;
        for (const KeyHold& k : holds)
            if (frame >= k.from && frame < k.to)
                for (const char* c = k.keys; *c; ++c) {
                    f.pitch += float(*c == 'S') - float(*c == 'W');
                    f.roll += float(*c == 'D') - float(*c == 'A');
                    f.yaw += float(*c == 'E') - float(*c == 'Q');
                    if (*c == 'K' && frame == k.from)
                        f.assistToggle = true;
                }
        f.pitch = std::clamp(f.pitch, -1.0f, 1.0f);
        f.roll = std::clamp(f.roll, -1.0f, 1.0f);
        f.yaw = std::clamp(f.yaw, -1.0f, 1.0f);
        f.tiller = f.roll;
        sim.update(in, sandbox::Simulation::kStep);
        sim.takeMessages();
        const float bank = glm::degrees(bankOf(*a)), h = hdg();
        float dh = h - lastH;
        dh -= 360.0f * std::round(dh / 360.0f);
        lastH = h;
        out.maxRate = std::max(out.maxRate, std::abs(dh) * 60.0f);
        out.lowestBank = std::min(out.lowestBank, bank);
        out.highestBank = std::max(out.highestBank, bank);
        out.heightLow = std::min(out.heightLow, a->position.y);
        out.heightHigh = std::max(out.heightHigh, a->position.y);
        if (frame < 120)
            out.betaWorstEarly = std::max(out.betaWorstEarly, std::abs(glm::degrees(a->state.beta)));
        if (frame == 120)
            out.headingAt120 = h;
        if (a->state.stalled) {
            out.stalledEver = true;
            if (rudderFrom >= 0 && frame < rudderFrom)
                out.stalledBeforeRudder = true;
        }
        if (recoverFrom >= 0 && frame == recoverFrom)
            out.heightAtRecover = a->position.y;
        if (recoverFrom >= 0 && frame >= recoverFrom) {
            out.alphaLowLate = std::min(out.alphaLowLate, glm::degrees(a->state.alpha));
            if (out.heightAtOut < 0.0f && frame > recoverFrom + 60 && !a->state.stalled && pitchOf(*a) > glm::radians(-5.0f) &&
                std::abs(a->state.beta) < glm::radians(10.0f) && a->velocity.y > -3.0f)
                out.heightAtOut = a->position.y;
        }
        // (How far it rolls past level after the key is let go, the other way from the bank it held.)
        if (releasedAt >= 0 && frame >= releasedAt)
            out.bankPastLevel = std::max(out.bankPastLevel, -bank);
        if (rudderFrom >= 0 && frame < rudderFrom && frame > 60)
            out.pitchSwingEarly = std::max(out.pitchSwingEarly, std::abs(glm::degrees(pitchOf(*a))));
        if (trace && frame % 60 == 0)
            std::printf("    [flight] frame %ld wind %.1f %.1f %.1f heading %.1f bank %.1f pitch %.1f height %.0f speed %.1f alpha %.1f beta %.1f stalled %d assist %s\n", frame,
                        sim.aircraft().windAt(a->position).x, sim.aircraft().windAt(a->position).y, sim.aircraft().windAt(a->position).z, h, bank, glm::degrees(pitchOf(*a)), a->position.y, a->state.airspeed, glm::degrees(a->state.alpha),
                        glm::degrees(a->state.beta), int(a->state.stalled), a->assist.on ? "on" : "off");
    }
    out.heightEnd = a->position.y;
    out.bankAtEnd = glm::degrees(bankOf(*a));
    out.headingEnd = lastH;
    return out;
}

void keyRunChecks(const std::string& which)
{
    if (which.empty() || which == "A") {
        std::printf("flightpc A: assist on, the Solstice, D held 5 s then let go\n");
        const KeyRun r = keyFlight("kestren-solstice", 900.0f, 120.0f, -1.0f, {{120, 420, "D"}}, 1500, -1, -1, 420);
        check(r.betaWorstEarly < 1.5f, "no sideslip before any key (deg)", r.betaWorstEarly);
        check(std::abs(r.headingAt120 - r.headingStart) < 2.0f, "no heading drift before any key (deg)", r.headingAt120 - r.headingStart);
        check(r.highestBank < 69.0f, "the bank stops at the assist's limit (deg)", r.highestBank);
        check(std::abs(r.bankAtEnd) < 2.0f, "let go, it rolls back to wings level (deg)", r.bankAtEnd);
        check(r.bankPastLevel < 3.0f, "without rolling far past level (deg)", r.bankPastLevel);
        check(r.heightLow > r.heightStart - 60.0f, "and holds its height (m lost)", r.heightStart - r.heightLow);
        check(!r.stalledEver, "never stalls", r.stalledEver);
    }
    if (which.empty() || which == "B") {
        std::printf("flightpc B: assist off, the Solstice, D 1.5 s then hands off\n");
        const KeyRun r = keyFlight("kestren-solstice", 900.0f, 120.0f, -1.0f, {{60, 61, "K"}, {120, 210, "D"}}, 1500);
        check(r.betaWorstEarly < 1.5f, "no sideslip before any key (deg)", r.betaWorstEarly);
        check(r.heightEnd < r.heightStart - 30.0f, "a bank let go, nothing levels it: it spirals down (m)", r.heightEnd - r.heightStart);
    }
    if (which.empty() || which == "C") {
        std::printf("flightpc C: assist off, the Goldcrest at idle, S held, then E (spin), then Q+W 1 s, then hands off\n");
        const KeyRun r = keyFlight("vvslov-goldcrest", 1500.0f, 50.0f, 0.0f, {{60, 61, "K"}, {60, 1500, "S"}, {900, 1500, "E"}, {1500, 1560, "QW"}},
                                   2400, 900, 1500);
        check(r.betaWorstEarly < 3.0f, "no sideslip before any key (deg)", r.betaWorstEarly);
        check(r.stalledEver, "it stalls", r.stalledEver);
        check(r.pitchSwingEarly < 35.0f, "stalled with the stick back, before any rudder: it pitches, it doesn't tumble (deg)", r.pitchSwingEarly);
        check(r.alphaLowLate > -30.0f, "Q+W out of the spin: it dives out, it doesn't tuck under (lowest angle of attack, deg)", r.alphaLowLate);
        check(r.heightAtOut > 0.0f && r.heightAtRecover - r.heightAtOut < 550.0f, "and hands off it pulls out of the dive within 550 m (m lost)",
              r.heightAtOut > 0.0f ? r.heightAtRecover - r.heightAtOut : 9999.0f);
    }
}

void tourLandingChecks(int model, bool standing, bool fullTour = true)
{
    using namespace sandbox;
    const std::string slug = aircraftCatalogue()[size_t(model)].slug;
    std::printf(fullTour ? "A whole pilot's tour, down at Kaskaw International (%s)\n" : "A short ride with the pilot, down at Kaskaw International (%s)\n", slug.c_str());
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    // (An hour aboard without a meal would starve him by the body's clock: that's the body's business, not the
    // tour's. Here he has eaten.)
    sim.bodyEnabled = false;
    sandbox::SimInput idle;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    const bool rotor = aircraftCatalogue()[size_t(model)].flight->rotor.present || aircraftCatalogue()[size_t(model)].flight->envelope.present;
    const FlightSpec& spec = *aircraftCatalogue()[size_t(model)].flight;
    Aircraft* a = sim.aircraft().spawnFlying(model, {900.0f, rotor ? 300.0f : 640.0f, -480.0f}, 0.0f,
                                             rotor ? spec.cruiseSpeed : std::max(90.0f, spec.cruiseSpeed * 0.8f));
    check(a != nullptr, "in the air over a street", 1.0);
    if (!a)
        return;
    a->state.throttleLever = 0.6f;
    a->state.n1.fill(0.6f);
    sim.askPilot(*a, fullTour);
    const FlightPlan& plan = a->pilot.plan();
    if (!fullTour)
        check(plan.route.size() >= 1 && plan.route.size() <= 3, "a short ride: one to three stops", double(plan.route.size()));
    check(plan.hasArrival && !plan.repeat, ("the tour ends at " + plan.arrival.name).c_str(), plan.hasArrival);
    std::printf("    the tour: %d stops, then %s (%s)\n", int(plan.route.size()), plan.arrival.name.c_str(), pilotPhaseName(a->pilot.phase()));
    if (trace) {
        const glm::vec3 w = sim.aircraft().windAt ? sim.aircraft().windAt(a->position) : glm::vec3(0.0f);
        std::printf("      wind at the start %.1f %.1f %.1f, velocity %.1f %.1f %.1f\n", w.x, w.y, w.z, a->velocity.x, a->velocity.y, a->velocity.z);
        for (const auto& wp : plan.route)
            std::printf("      stop %s at %.0f %.0f\n", wp.name.c_str(), wp.at.x, wp.at.y);
    }
    sim.seatPlayerInAircraft(*a, sim.aircraft().passengerSeat(*a));
    if (trace)
        std::printf("      seated in %s: player state %d, seat %d\n", sim.aircraft().passengerSeat(*a).c_str(), int(sim.player().state()),
                    int(sim.seatAircraft() != nullptr));
    float stepT = 0.0f, lastVy = 0.0f, touchSink = -1.0f;
    bool wasDown = false;
    const float stepFrom = std::getenv("REDLINE_STEP_FROM") ? std::strtof(std::getenv("REDLINE_STEP_FROM"), nullptr) : -1.0f;
    auto run = [&](float seconds) {
        for (int i = 0; i < int(seconds * 60.0f + 0.5f); ++i) {
            sim.update(idle, sandbox::Simulation::kStep);
            for (const auto& m : sim.takeMessages())
                if (trace)
                    std::printf("    [%.0f s, health %.0f] %s\n", stepT, sim.health(), m.c_str());
            stepT += sandbox::Simulation::kStep;
            if (a->state.onGround && !wasDown && touchSink < 0.0f)
                touchSink = -lastVy;
            wasDown = a->state.onGround;
            lastVy = a->velocity.y;
            if (stepFrom > 0.0f && stepT > stepFrom && stepT < stepFrom + 1.5f) {
                const glm::vec3 l = a->toLocal(sim.player().feet());
                std::printf("      step %.3f cabin %d state %d ground %d local %.3f %.3f %.3f vel %.2f %.2f %.2f acc-y %.2f\n", stepT,
                            sim.cabinAircraft() == a, int(sim.player().state()), int(sim.player().onGround()), l.x, l.y, l.z,
                            sim.player().velocity().x - a->velocity.x, sim.player().velocity().y - a->velocity.y,
                            sim.player().velocity().z - a->velocity.z, a->velocity.y);
            }
        }
    };
    run(3.0f);
    if (standing && sim.aircraft().walkable(*a)) {
        sandbox::SimInput f;
        f.enterExit = true;
        sim.update(f, sandbox::Simulation::kStep);
        run(2.0f);
    }
    float t = 0.0f, sink = 0.0f, firstGround = -1.0f;
    // (About an hour round the island at an airliner's 115 m/s; a light plane or the blimp takes longer.)
    const float limit = std::getenv("REDLINE_TOUR_SECONDS") ? std::strtof(std::getenv("REDLINE_TOUR_SECONDS"), nullptr)
                                                            : 4500.0f * std::max(1.0f, 115.0f / std::max(spec.cruiseSpeed, 10.0f));
    PilotPhase was = a->pilot.phase();
    bool lostSaid = false;
    for (; t < limit && !(a->pilot.phase() == PilotPhase::Parked && a->speed() < 0.3f); t += 1.0f) {
        const float vyBefore = a->velocity.y;
        run(1.0f);
        if (firstGround < 0.0f && a->state.onGround) {
            firstGround = t;
            sink = -std::min(vyBefore, a->velocity.y);
        }
        if (a->wrecked)
            break;
        if (sim.wasted() && !lostSaid) {
            lostSaid = true;
            std::printf("    Teo wasted at %.0f s (%s): cabin %d seat %d, feet %.1f %.1f %.1f, aircraft %.0f %.0f %.0f\n", t,
                        pilotPhaseName(a->pilot.phase()), sim.cabinAircraft() == a, sim.seatAircraft() == a, sim.player().feet().x,
                        sim.player().feet().y, sim.player().feet().z, a->position.x, a->position.y, a->position.z);
        }
        if (trace && std::getenv("REDLINE_TRACE_FROM") && t >= std::strtof(std::getenv("REDLINE_TRACE_FROM"), nullptr) && t < std::strtof(std::getenv("REDLINE_TRACE_FROM"), nullptr) + 40.0f)
            std::printf("    t %5.0f %-12s x %.0f y %.1f z %.0f ground %.1f bank %5.1f pitch %5.1f vs %5.1f ias %5.1f cabin %d seat %d state %d local %.2f %.2f %.2f gnd %d lever %.2f brk %.2f pb %d wreck %d\n", t,
                        pilotPhaseName(a->pilot.phase()), a->position.x, a->position.y, a->position.z, world->groundHeight({a->position.x, a->position.z}),
                        glm::degrees(bankOf(*a)), glm::degrees(pitchOf(*a)), a->velocity.y, a->state.airspeed,
                        sim.cabinAircraft() == a, sim.seatAircraft() == a, int(sim.player().state()), a->toLocal(sim.player().feet()).x,
                        a->toLocal(sim.player().feet()).y, a->toLocal(sim.player().feet()).z, int(a->state.onGround),
                        a->state.throttleLever, a->input.brakes, int(a->state.parkingBrake), int(a->wrecked));
        else if (trace && (int(t) % 30 == 0 || a->pilot.phase() != was))
            std::printf("    t %5.0f %-14s pos %7.0f %6.0f %7.0f ias %5.1f vs %5.1f bank %5.1f gentle %d player %d seat %d cabin %d\n", t,
                        pilotPhaseName(a->pilot.phase()), a->position.x, a->position.y, a->position.z, a->state.airspeed, a->velocity.y,
                        glm::degrees(bankOf(*a)), int(a->pilot.gentle), int(sim.player().state()), int(sim.seatAircraft() != nullptr),
                        int(sim.cabinAircraft() != nullptr));
        was = a->pilot.phase();
    }
    const glm::vec2 at(a->position.x, a->position.z);
    std::printf("    stopped after %.0f s at %.0f %.0f (%s)\n", t, at.x, at.y, pilotPhaseName(a->pilot.phase()));
    check(!a->wrecked, ("the aircraft comes through whole" + (a->wrecked ? " (" + a->wreckedBy + ")" : std::string())).c_str(), a->wrecked);
    check(!sim.wasted(), "Teo is alive", sim.wasted());
    check(a->pilot.phase() == PilotPhase::Parked && a->state.onGround && a->speed() < 0.3f, "down, stopped and parked (s)", t);
    if (!fullTour)
        check(t < (spec.envelope.present ? 1500.0f : 900.0f), // (the blimp: 13.5 m/s, and the wind)
              spec.envelope.present ? "the short ride is down and parked inside 25 minutes (s)"
                                    : "the short ride is down and parked inside a quarter of an hour (s)",
              t);
    (void)sink;
    check(touchSink >= 0.0f && touchSink < 3.0f, "a gentle touchdown (m/s of sink as the wheels meet the runway)", touchSink);
    const float offSpot = glm::length(at - glm::vec2(plan.arrival.start.x, plan.arrival.start.z));
    if (aircraftCatalogue()[size_t(model)].flight->envelope.present) {
        // (The airship in this game's wind, which grows with height to 20-30 m/s at its cruising height and beats
        // its 13 m/s: down on the airfield's open grass, near its spot or where the wind lets it come down. 12-31:
        // 158 m off once it started with its speed through the air instead of over the ground; still on the grass.)
        check(airport::Airport::inside(at) && offSpot < 250.0f, "on the airfield, by its spot (m off)", offSpot);
    } else if (rotor) {
        check(offSpot < 40.0f, "on its spot (m off)", offSpot);
    } else {
        check(airport::Airport::inside(at), "at Kaskaw International", 1.0);
        float offRunway = 1e9f;
        for (const auto& r : world->airport().runways())
            if (at.x > r.west.x - 100.0f && at.x < r.east.x + 100.0f)
                offRunway = std::min(offRunway, std::abs(at.y - r.west.y));
        check(offRunway > 90.0f, "taxied clear of the runway (m from its centre line)", offRunway);
    }
    // And Teo gets off: up from his seat, to the door and down the airstairs the crew bring (a small plane: F
    // climbs out by its door).
    run(8.0f);
    sandbox::SimInput f;
    f.enterExit = true;
    auto sayState = [&](const char* when) {
        if (trace)
            std::printf("    %s: aircraft speed %.2f turning %.2f rad/s on the ground %d moored %d; Teo state %d at %.1f %.1f %.1f seat %d cabin %d\n", when,
                        a->speed(), glm::length(a->angularVelocity), int(a->state.onGround), int(a->moored), int(sim.player().state()),
                        sim.player().feet().x, sim.player().feet().y, sim.player().feet().z, int(sim.seatAircraft() == a), int(sim.cabinAircraft() == a));
    };
    sayState("before getting up");
    if (sim.seatAircraft() == a) {
        sim.update(f, sandbox::Simulation::kStep);
        sayState("getting up");
        for (int k = 0; k < 4; ++k) {
            run(0.5f);
            sayState("after");
        }
    }
    if (sim.cabinAircraft() == a) {
        const AircraftDesign& d = sim.aircraft().design(*a);
        const float side = d.doorSill.x > 0.0f ? 1.0f : -1.0f;
        sim.standPlayerInAircraft(*a, d.doorSill + glm::vec3(-0.5f * side, 0.2f, 0.0f), 0.0f);
        run(0.5f);
        // Out through the door onto the stairs' platform, then down the flight (square off the side, then aft).
        auto walkTo = [&](glm::vec3 localTarget, float seconds) {
            sandbox::SimInput walk;
            walk.move = {0.0f, 1.0f};
            for (int i = 0; i < int(seconds * 60.0f); ++i) {
                const glm::vec3 to = a->toWorld(localTarget) - sim.player().feet();
                if (glm::length(glm::vec2(to.x, to.z)) < 0.4f)
                    break;
                walk.cameraYaw = std::atan2(to.x, -to.z);
                sim.update(walk, sandbox::Simulation::kStep);
                sim.takeMessages();
            }
        };
        if (trace)
            std::printf("    at the door: local %.2f %.2f %.2f, door %.2f, stairs %.2f\n", a->toLocal(sim.player().feet()).x,
                        a->toLocal(sim.player().feet()).y, a->toLocal(sim.player().feet()).z, a->door, a->stairsAt);
        walkTo(d.doorOutside + glm::vec3(side * 1.0f, 0.0f, 0.0f), 6.0f);
        if (trace)
            std::printf("    out the door: local %.2f %.2f %.2f\n", a->toLocal(sim.player().feet()).x, a->toLocal(sim.player().feet()).y,
                        a->toLocal(sim.player().feet()).z);
        walkTo(d.doorOutside + glm::vec3(side * 12.0f, -d.doorOutside.y, 0.0f), 20.0f);
        run(1.0f);
        if (sim.cabinAircraft() == a || sim.player().feet().y - world->groundHeight({sim.player().feet().x, sim.player().feet().z}) > 1.0f) {
            // (No stair truck at this one, or he couldn't get through: F by the door, down its own steps.)
            sim.standPlayerInAircraft(*a, d.doorSill + glm::vec3(-0.5f * side, 0.2f, 0.0f), 0.0f);
            run(0.5f);
            if (trace)
                std::printf("    by the door: \"%s\" (local %.2f %.2f %.2f, sill %.2f %.2f %.2f, door %.2f)\n", sim.aircraftPrompt().c_str(),
                            a->toLocal(sim.player().feet()).x, a->toLocal(sim.player().feet()).y, a->toLocal(sim.player().feet()).z,
                            d.doorSill.x, d.doorSill.y, d.doorSill.z, a->door);
            sim.update(f, sandbox::Simulation::kStep);
            run(2.0f);
        }
    }
    const float groundY = world->groundHeight({sim.player().feet().x, sim.player().feet().z});
    std::printf("    he ends at %.1f %.1f %.1f (ground %.1f)\n", sim.player().feet().x, sim.player().feet().y, sim.player().feet().z, groundY);
    check(sim.seatAircraft() != a && sim.cabinAircraft() != a && sim.player().state() == sandbox::Player::State::OnFoot &&
              std::abs(sim.player().feet().y - groundY) < 1.0f && !sim.wasted(),
          "and he walks off it, down onto the ground (m above it)", sim.player().feet().y - groundY);
}

// Blasts and bullets: blades and propellers torn off, helicopters brought down, airliners shrugging off a car's
// blast, and anything at full damage going up.
// The code-drawn helicopters (Air One, Guard Six, the news helicopter): services/HeliDamage.h.
void serviceHeliDamageChecks()
{
    using namespace sandbox;
    const glm::vec3 at(0.0f, 300.0f, 0.0f), cruise(0.0f, 0.0f, 30.0f);
    const float dt = 1.0f / 60.0f;
    // Falls until it's down (or 60 s): the time it took, the fastest it fell and the fastest it spun.
    struct Fall { float time = 0.0f, sink = 0.0f, spin = 0.0f; bool wrecked = false, boom = false; };
    const auto fall = [&](heli::Hurt& h, glm::vec3 pos, glm::vec3 vel, heli::Debris& debris) {
        Fall f;
        float yaw = 0.0f, pitch = 0.0f, roll = 0.0f, rotor = 1.0f;
        for (int k = 0; k < 60 * 60 && !h.wrecked; ++k) {
            const float y0 = yaw;
            heli::stepDown(h, pos, vel, yaw, pitch, roll, rotor, 0.0f, false, dt, 10.0f + f.time, debris);
            f.time += dt;
            f.sink = std::min(f.sink, vel.y);
            f.spin = std::max(f.spin, std::abs(yaw - y0) / dt);
        }
        f.wrecked = h.wrecked;
        f.boom = h.boom;
        return f;
    };
    {
        std::printf("Damage: Air One's tail rotor under rifle fire\n");
        heli::Hurt h;
        heli::Debris debris;
        const glm::mat3 r = heli::frame(0.0f, 0.0f, 0.0f);
        const glm::vec3 tail = at + r * heli::kTail;
        int shots = 0;
        while (h.tailOn && shots < 40)
            heli::bulletHit(h, at, r, cruise, 1.0f, tail + glm::vec3(60.0f, 0.0f, 0.3f), tail - glm::vec3(60.0f, 0.0f, -0.3f), 28.0f, 10.0f, debris,
                            uint32_t(++shots));
        check(!h.tailOn && shots <= 8, "the tail rotor shot off (rifle hits)", shots);
        check(debris.pieces.size() == 1 && debris.pieces[0].tail, "and it flies off on its own (pieces)", double(debris.pieces.size()));
        check(h.down && h.bladeCount() == 3, "the main rotor still turning, out of control", h.bladeCount());
        const Fall f = fall(h, at, cruise, debris);
        check(f.spin > 1.5f, "it spins round its mast going down (deg/s)", glm::degrees(f.spin));
        check(f.time > 8.0f, "the rotor still holds it up some: a long way down (s)", f.time);
        check(f.wrecked && f.boom, "hits the ground and explodes", f.time);
    }
    {
        std::printf("Damage: rounds through the news helicopter's rotor\n");
        heli::Hurt h;
        heli::Debris debris;
        const glm::mat3 r = heli::frame(0.7f, 0.05f, 0.1f);
        const glm::vec3 hub = at + r * heli::kHub;
        int shots = 0;
        while (h.blades == 7u && shots < 60) {
            // From below and off to the side, up through the disc 3 m from the mast.
            const glm::vec3 through = hub + r * glm::vec3(3.0f, 0.0f, 0.0f);
            heli::bulletHit(h, at, r, cruise, 1.0f, through + glm::vec3(-40.0f, -80.0f, 10.0f), through + glm::vec3(40.0f, 80.0f, -10.0f), 28.0f, 10.0f,
                            debris, uint32_t(++shots));
        }
        check(h.bladeCount() == 2 && shots >= 6 && shots <= 30, "a blade lets go after enough hits (rifle hits)", shots);
        const glm::vec3 v = debris.pieces.empty() ? glm::vec3(0.0f) : debris.pieces[0].velocity - cruise;
        check(glm::length(v) > 60.0f, "and leaves at the speed it was turning (m/s)", glm::length(v));
        const Fall f = fall(h, at, cruise, debris);
        check(f.sink < -40.0f, "a blade gone: nothing holds it up (m/s)", f.sink);
        check(f.wrecked && f.boom, "hits the ground and explodes", f.time);
        check(debris.pieces.size() == 3, "the other two blades break off as it hits (pieces)", double(debris.pieces.size()));
        for (int k = 0; k < 30 * 60; ++k)
            debris.step(dt, 20.0f + float(k) * dt, [](float, float) { return 0.0f; });
        bool lying = !debris.pieces.empty();
        for (const heli::Piece& p : debris.pieces)
            lying = lying && p.lying && p.position.y < 0.2f;
        check(lying, "and lie where they fell", double(debris.pieces.size()));
    }
    {
        std::printf("Damage: Guard Six's airframe under fire, and a blast beside it\n");
        heli::Hurt h;
        heli::Debris debris;
        const glm::mat3 r = heli::frame(0.0f, 0.0f, 0.0f);
        int shots = 0;
        while (h.airframe < 1.0f && shots < 60)
            heli::bulletHit(h, at, r, cruise, 1.0f, at + glm::vec3(50.0f, 0.2f, 0.5f), at + glm::vec3(-50.0f, 0.0f, 0.0f), 28.0f, 10.0f, debris,
                            uint32_t(++shots));
        check(shots >= 8 && shots <= 16, "rounds through the cabin before its fuel goes up (rifle hits; a car takes a few)", shots);
        check(h.boom && h.bladeCount() == 0 && !h.tailOn, "it goes up in the air, every blade and the tail rotor torn off", double(debris.pieces.size()));
        heli::Hurt own;
        check(!heli::bulletHit(own, at, r, cruise, 1.0f, at + glm::vec3(1.2f, -0.5f, 0.5f), at + glm::vec3(-40.0f, -200.0f, 0.0f), 28.0f, 10.0f, debris, 1u),
              "its own door gunner's rounds don't hit it", double(own.airframe));
        heli::Hurt near, far;
        heli::blast(far, at, r, cruise, 1.0f, at + glm::vec3(40.0f, 0.0f, 0.0f), 9.0f, 16.0f, 10.0f, debris, 7u);
        check(far.flying() && far.airframe == 0.0f, "a car going up 40 m off does nothing to it", double(far.airframe));
        heli::blast(near, at, r, cruise, 1.0f, at + glm::vec3(2.5f, -1.0f, 0.0f), 9.0f, 16.0f, 10.0f, debris, 7u);
        check(near.down && near.bladeCount() < 3, "one going up right under it tears blades off and brings it down", near.bladeCount());
    }
}

void damageChecks()
{
    const auto count = [](const Aircraft& a, const char* prefix) {
        int n = 0;
        for (const std::string& l : a.lost)
            n += l.rfind(prefix, 0) == 0;
        return n;
    };
    if (const int heli = findAircraft("orlo-ladybird"); heli >= 0 && aircraftAvailable(heli)) {
        std::printf("Damage: a rocket by a light helicopter's rotor\n");
        Field f;
        Aircraft* a = f.air.spawnFlying(heli, {0.0f, 300.0f, 0.0f}, 0.0f, 30.0f);
        a->state.rotorSpeed = 1.0f;
        a->state.n1.fill(1.0f);
        a->state.throttleLever = 1.0f;
        f.run(0.5f, [](Aircraft&, FlightInput& in) { in.pitch = 0.0f; });
        const glm::vec3 hub = a->toWorld(aircraftCatalogue()[size_t(heli)].flight->rotor.hub);
        f.air.blast(hub + glm::vec3(2.0f, 0.5f, 0.0f), 7.0f, 14.0f);
        check(count(*a, "main_blade_") > 0, "blades torn off (of its two)", count(*a, "main_blade_"));
        check(!f.air.debris().empty(), "flying off on their own (pieces)", double(f.air.debris().size()));
        const glm::vec3 d0 = f.air.debris().empty() ? glm::vec3(0.0f) : f.air.debris().front().velocity - a->velocity;
        check(glm::length(d0) > 40.0f, "a blade leaves at the rotor's speed (m/s)", glm::length(d0));
        const bool goneUp = a->wrecked;
        float fall = 0.0f;
        for (int k = 0; k < 40 * 60 && !a->wrecked; ++k) {
            f.run(1.0f / 60.0f, [](Aircraft&, FlightInput& in) { in.pitch = 0.0f; });
            fall = std::min(fall, a->velocity.y);
        }
        check(goneUp || fall < -15.0f, "no lift: it falls (m/s)", fall);
        check(a->wrecked, "hits the ground and goes up", double(a->position.y));
        const auto booms = f.air.takeBooms();
        check(!booms.empty() && booms.front().radius >= 10.0f, "a fireball bigger than a car's (m across)", booms.empty() ? 0.0 : booms.front().radius);
        f.run(20.0f);
        bool lying = !f.air.debris().empty();
        for (const auto& db : f.air.debris())
            lying = lying && db.lying;
        check(lying, "the blades come down and lie where they fell", double(f.air.debris().size()));
    }
    if (const int heli = findAircraft("orlo-ladybird"); heli >= 0 && aircraftAvailable(heli)) {
        std::printf("Damage: a rifle at a helicopter's tail rotor\n");
        Field f;
        Aircraft* a = f.air.spawnFlying(heli, {0.0f, 300.0f, 0.0f}, 0.0f, 20.0f);
        a->state.rotorSpeed = 1.0f;
        a->state.n1.fill(1.0f);
        a->state.throttleLever = 1.0f;
        a->state.collective = 0.6f;
        const AirPackInfo* info = f.air.info(*a);
        glm::vec3 tail(0.0f);
        if (const int t = info ? info->piece("tail_rotor") : -1; t >= 0)
            tail = info->pieces[size_t(t)].pivot;
        int shots = 0;
        while (count(*a, "tail_rotor") == 0 && shots < 40) {
            f.air.bulletHit(a->toWorld(tail + glm::vec3(0.05f, 0.0f, 0.0f)), 28.0f);
            f.run(0.1f);
            ++shots;
        }
        check(count(*a, "tail_rotor") > 0 && shots < 10, "the tail rotor shot off (rifle hits)", shots);
        check(!a->wrecked, "and the helicopter's still flying (for now)", double(a->damage));
        float yawRate = 0.0f;
        f.run(4.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            yawRate = std::max(yawRate, std::abs((glm::inverse(ac.rotation) * ac.angularVelocity).y));
        });
        check(glm::degrees(yawRate) > 40.0f, "nothing holds the yaw: it spins (deg/s)", glm::degrees(yawRate));
    }
    if (const int sol = findAircraft("kestren-solstice"); sol >= 0 && aircraftAvailable(sol)) {
        std::printf("Damage: a car going up under a parked airliner\n");
        Field f;
        Aircraft* a = f.air.spawnParked(sol, {0.0f, 0.0f, 0.0f}, 0.0f);
        f.hands = false;
        f.run(0.5f);
        f.air.blast(a->toWorld({0.0f, -3.0f, 10.0f}), 9.0f, 16.0f);
        check(!a->wrecked && a->damage < 0.25f, "an airliner takes a car's blast (damage, of 1)", double(a->damage));
        for (int k = 0; k < 30 && !a->wrecked; ++k)
            f.air.blast(a->toWorld({0.0f, -3.0f, 10.0f}), 9.0f, 16.0f);
        check(a->wrecked, "but not thirty of them: it goes up", double(a->damage));
        const auto booms = f.air.takeBooms();
        check(!booms.empty() && booms.front().radius >= 30.0f, "a fireball as big as an airliner (m)", booms.empty() ? 0.0 : booms.front().radius);
        f.run(1.5f);
        check(f.air.takeBooms().size() >= 2, "then the wing tanks", 0.0);
    }
    if (const int prop = findAircraft("kestren-wheatear"); prop >= 0 && aircraftAvailable(prop)) {
        std::printf("Damage: a light aircraft's propeller shot through\n");
        Field f;
        Aircraft* a = f.air.spawnFlying(prop, {0.0f, 800.0f, 0.0f}, 0.0f, 60.0f);
        a->state.throttleLever = 1.0f;
        a->state.n1.fill(1.0f);
        const AirPackInfo* info = f.air.info(*a);
        glm::vec3 hub(0.0f, 0.0f, 3.0f);
        if (info)
            for (const AirPiece& p : info->pieces)
                if (AircraftSystem::tearsOff(p.name)) {
                    hub = p.pivot;
                    break;
                }
        int shots = 0;
        while (a->state.thrustLeft > 0.75f && shots < 40) {
            f.air.bulletHit(a->toWorld(hub), 28.0f);
            f.run(0.1f);
            ++shots;
        }
        check(a->state.thrustLeft < 0.75f && shots < 10, "a propeller shot off (rifle hits)", shots);
        check(!a->wrecked, "and it flies on, on the other engine", double(a->damage));
        check(!f.air.debris().empty(), "and it flies off", double(f.air.debris().size()));
    }
    serviceHeliDamageChecks();
}

// Where each seat's hips land against its cushion and backrest (rays through the near model's triangles).
void seatFitProbe(int model)
{
    Field f;
    Aircraft* a = f.air.spawnParked(model, {0.0f, 0.0f, 0.0f}, 0.0f);
    f.hands = false;
    f.run(0.5f);
    const AirPackInfo* info = f.air.info(*a);
    if (!info)
        return;
    std::vector<glm::vec3> tri;
    for (const auto& [n, m] : readAirPack(info->slug, true))
        for (size_t k = 0; k + 2 < m.indices.size(); k += 3)
            for (int c = 0; c < 3; ++c)
                tri.push_back(m.vertices[m.indices[k + size_t(c)]].position + m.origin);
    const auto ray = [&](glm::vec3 o, glm::vec3 d) {
        float best = 9.0f;
        for (size_t k = 0; k + 2 < tri.size(); k += 3) {
            const glm::vec3 e1 = tri[k + 1] - tri[k], e2 = tri[k + 2] - tri[k], pv = glm::cross(d, e2);
            const float det = glm::dot(e1, pv);
            if (std::abs(det) < 1e-9f)
                continue;
            const glm::vec3 tv = o - tri[k];
            const float u = glm::dot(tv, pv) / det;
            if (u < 0 || u > 1)
                continue;
            const glm::vec3 qv = glm::cross(tv, e1);
            const float v = glm::dot(d, qv) / det;
            if (v < 0 || u + v > 1)
                continue;
            const float t = glm::dot(e2, qv) / det;
            if (t > 0 && t < best)
                best = t;
        }
        return best;
    };
    std::printf("    %zu triangles\n", tri.size() / 3);
    for (const auto& [name, p] : info->points) {
        if (name.rfind("seat_", 0) != 0)
            continue;
        const glm::vec3 hips = a->toLocal(f.air.seatHips(*a, name));
        const glm::vec3 fwd = glm::inverse(a->rotation) * (f.air.seatRotation(*a, name) * glm::vec3(0, 0, 1)), up(0, 1, 0);
        const float cushion = ray(hips + up * 0.3f, -up) - 0.3f;
        const float back = ray(hips + up * 0.15f + fwd * 0.3f, -fwd) - 0.3f;
        const float blades = ray(hips + up * 0.45f + fwd * 0.3f, -fwd) - 0.3f;
        const float floor = ray(hips + fwd * 0.45f, -up);
        if (std::getenv("SEAT_PROFILE")) {
            const glm::vec3 side = glm::normalize(glm::cross(fwd, up));
            for (float dz = -0.8f; dz <= 0.81f; dz += 0.1f) {
                std::printf("      along %+.1f: top", dz);
                for (float dx = -0.3f; dx <= 0.31f; dx += 0.3f)
                    std::printf(" %5.2f", 0.7f - ray(hips + up * 0.7f + fwd * dz + side * dx, -up));
                std::printf("   chest-height ahead %5.2f\n", ray(hips + up * 0.35f + fwd * dz, fwd));
            }
        }
        {
            // The cushion's top under the seat's middle, and the backrest: going back from the hips, where the middle
            // line first rises 0.25 m over the cushion.
            std::vector<float> c;
            for (float dz = -0.2f; dz <= 0.11f; dz += 0.1f)
                for (float dx = -0.1f; dx <= 0.11f; dx += 0.1f) {
                    const glm::vec3 side = glm::normalize(glm::cross(fwd, up));
                    const float t = 0.7f - ray(hips + up * 0.7f + fwd * dz + side * dx, -up);
                    if (t > -0.75f && t < 0.3f)
                        c.push_back(t);
                }
            if (!c.empty()) {
                std::sort(c.begin(), c.end());
                const float top = c[c.size() / 2];
                float rest = 9.0f;
                for (float dz = 0.1f; dz >= -0.9f; dz -= 0.02f)
                    if (0.7f - ray(hips + up * 0.7f + fwd * dz, -up) > top + 0.25f) {
                        rest = dz;
                        break;
                    }
                const glm::vec3 mark = p;
                std::printf("    SUGGEST %s %s drop %.2f back %.2f (cushion %.2f under the hips now, backrest %.2f behind)\n", info->slug.c_str(), name.c_str(),
                            mark.y - (hips.y + top + 0.10f) + 0.10f, rest < 8.0f ? -(rest + 0.14f) : 0.0f, -top, -rest);
            }
        }
        std::printf("    %-28s hips %.2f %.2f %.2f  over cushion %5.2f  backrest behind hips %5.2f  behind blades %5.2f  floor below knees %5.2f\n", name.c_str(),
                    hips.x, hips.y, hips.z, cushion, back, blades, floor);
    }
}

// Keyboard flying (full keys or none), through the flight assist the player's keys go through.
// The same keys with the flight assist off (K): the controls straight onto the airframe, and the turn, the
// slowing, the stall and the spin all come out of the flight model's own aerodynamics, nothing scripted.
void rawFlightChecks(int model)
{
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const FlightSpec& spec = *d.flight;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    if (spec.rotor.present || spec.envelope.present || spec.mass / spec.wingArea < 8.0f)
        return;
    std::printf("%s: flying with the flight assist off\n", d.name.c_str());
    const float vs = Pilot::stallSpeed(spec, 0, 1500.0f);
    const float v = std::clamp(spec.cruiseSpeed * 0.8f, 1.6f * vs, 220.0f);
    const auto start = [&](Field& f, float lever) {
        Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, v);
        a->assist.on = false;
        a->state.throttleLever = lever;
        a->state.n1.fill(lever);
        return a;
    };
    const auto pathOf = [](const Aircraft& a) { return std::asin(std::clamp(a.velocity.y / std::max(glm::length(a.velocity), 1.0f), -1.0f, 1.0f)); };
    // A pilot's hand on the yoke that holds a height: the flight path aimed back at it, gently, with what it
    // has learnt it takes kept (the integral, like trim). Only the elevator: the rest is the test's.
    struct Level {
        float y0 = 0.0f, i = 0.0f;
        float operator()(const Aircraft& a, float dt, float path)
        {
            const float q = -(glm::inverse(a.rotation) * a.angularVelocity).x;
            const float err = std::clamp(-0.004f * (a.position.y - y0), -0.06f, 0.06f) - path;
            i = std::clamp(i + 0.6f * err * dt, -1.0f, 1.0f);
            return std::clamp(i + 2.5f * err - 1.5f * q, -1.0f, 1.0f);
        }
    };
    // The lever that holds this speed level (found by flying it).
    float lever = 0.6f;
    {
        Field f;
        Aircraft* a = start(f, lever);
        Level lv{a->position.y};
        f.run(40.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            in.pitch = lv(ac, kDt, pathOf(ac));
            lever = std::clamp(lever + 0.03f * (v - ac.state.airspeed) * kDt, 0.05f, 1.0f);
            ac.state.throttleLever = lever;
        });
        (void)a;
    }
    // 1. Aileron alone: the down-going aileron's extra drag yaws the nose away from the roll at first.
    {
        Field f;
        Aircraft* a = start(f, lever);
        Level lv{a->position.y};
        f.run(2.0f, [&](Aircraft& ac, FlightInput& in) { in = {}; in.pitch = lv(ac, kDt, pathOf(ac)); });
        float worstBeta = 0.0f;
        const float h0 = headingOf(*a);
        f.run(1.5f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            in.roll = 1.0f;
            worstBeta = std::max(worstBeta, ac.state.beta);
        });
        float dh = glm::degrees(headingOf(*a) - h0);
        if (trace)
            std::printf("    adverse yaw: beta up to %.2f deg, heading %.2f deg, bank %.1f\n", glm::degrees(worstBeta), dh, glm::degrees(bankOf(*a)));
        check(worstBeta > glm::radians(0.2f), "aileron alone: the nose swings out of the roll at first, a sideslip (adverse yaw, deg)",
              glm::degrees(worstBeta));
    }
    // 2. Rolled to 30 deg and the stick let go: nothing pulls round the turn, the nose drops, it spirals down.
    {
        Field f;
        Aircraft* a = start(f, lever);
        Level lv{a->position.y};
        // Trimmed level first: the elevator it takes is kept on the trim, then the stick is left alone.
        float held = 0.0f;
        int n = 0;
        f.run(40.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            in.pitch = lv(ac, kDt, pathOf(ac));
            if (f.time > 25.0f) {
                held += in.pitch;
                ++n;
            }
        });
        held /= float(std::max(n, 1));
        f.run(4.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            in.pitch = held;
            in.roll = std::clamp(2.0f * (glm::radians(30.0f) - bankOf(ac)), -1.0f, 1.0f);
        });
        const float y0 = a->position.y;
        const float v0 = a->state.airspeed;
        const float hd0 = headingOf(*a);
        f.run(15.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            in.pitch = held;
            if (trace && std::fmod(f.time, 3.0f) < kDt)
                std::printf("      let go t %.0f heading %+.1f bank %.1f beta %.2f\n", f.time, glm::degrees(wrap(headingOf(ac) - hd0)), glm::degrees(bankOf(ac)),
                            glm::degrees(ac.state.beta));
        });
        check(wrap(headingOf(*a) - hd0) > glm::radians(10.0f), "and the bank still turns it, the way it leans (deg)", glm::degrees(wrap(headingOf(*a) - hd0)));
        if (trace)
            std::printf("    hands off in the bank: height %.0f m, speed %.1f -> %.1f, bank %.1f\n", a->position.y - y0, v0, a->state.airspeed, glm::degrees(bankOf(*a)));
        check(a->position.y < y0 - 20.0f, "hands off in a bank: no back pressure, it loses height (m in 15 s)", a->position.y - y0);
    }
    // 3. Held at 30 deg with back pressure to keep the height, the levers left alone: the lift tilted with the
    // wing turns it at the coordinated rate, and the extra lift's drag bleeds the speed off.
    {
        Field f;
        Aircraft* a = start(f, lever);
        Level lv{a->position.y};
        f.run(3.0f, [&](Aircraft& ac, FlightInput& in) { in = {}; in.pitch = lv(ac, kDt, pathOf(ac)); });
        const float v0 = a->state.airspeed, y0 = a->position.y;
        float turned = 0.0f, rate = 0.0f;
        float lo = y0, hi = y0;
        float hk = headingOf(*a);
        int n = 0;
        f.run(25.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            const float bank = bankOf(ac);
            in.roll = std::clamp(2.5f * (glm::radians(30.0f) - bank) - 0.6f * (glm::inverse(ac.rotation) * ac.angularVelocity).z, -1.0f, 1.0f);
            in.pitch = lv(ac, kDt, pathOf(ac));
            in.yaw = std::clamp(3.0f * ac.state.beta, -1.0f, 1.0f); // feet on the ball
            float dh = headingOf(ac) - hk;
            dh -= 6.2831853f * std::round(dh / 6.2831853f);
            hk = headingOf(ac);
            if (f.time > 0.0f && bank > glm::radians(25.0f)) {
                turned += dh;
                rate += 9.81f * std::tan(bank) / std::max(ac.state.airspeed, 1.0f) * kDt;
                ++n;
            }
            lo = std::min(lo, ac.position.y);
            hi = std::max(hi, ac.position.y);
            if (trace && std::fmod(f.time, 2.0f) < kDt)
                std::printf("      t %.0f bank %.1f beta %.2f pitch-in %.2f alpha %.1f vy %.1f dy %.0f v %.1f\n", f.time, glm::degrees(bank),
                            glm::degrees(ac.state.beta), in.pitch, glm::degrees(ac.state.alpha), ac.velocity.y, ac.position.y - y0, ac.state.airspeed);
        });
        if (trace)
            std::printf("    held 30 deg: turned %.1f deg vs %.1f coordinated, speed %.1f -> %.1f, height %.0f..%.0f\n", glm::degrees(turned),
                        glm::degrees(rate), v0, a->state.airspeed, lo - y0, hi - y0);
        check(turned > 0.75f * rate && turned < 1.3f * rate, "held at 30 deg: the lift turns it at g tan(bank) / V (share of that rate)",
              rate > 0.0f ? turned / rate : 0.0);
        check(hi - y0 < 80.0f && y0 - lo < 80.0f, "and the pull keeps its height (m)", std::max(hi - y0, y0 - lo));
        // The same 25 s flown straight and level, for the speed it would have had.
        Field g;
        Aircraft* b = start(g, lever);
        Level lb{b->position.y};
        g.run(28.0f, [&](Aircraft& ac, FlightInput& in) { in = {}; in.pitch = lb(ac, kDt, pathOf(ac)); });
        if (trace)
            std::printf("    straight: %.1f m/s, turning: %.1f\n", b->state.airspeed, a->state.airspeed);
        check(a->state.airspeed < b->state.airspeed - 0.01f * b->state.airspeed,
              "the turn costs speed against the same time flown straight, levers alone (m/s lost)", b->state.airspeed - a->state.airspeed);
    }
    // 4. Idle and the nose held up: it slows, stalls, and the nose drops through.
    {
        Field f;
        Aircraft* a = start(f, 0.0f);
        Level lv{a->position.y};
        bool stalled = false;
        float stallAt = 0.0f, lost = 0.0f;
        float y0 = a->position.y;
        f.run(90.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            ac.state.throttleLever = 0.0f;
            if (!stalled) {
                in.pitch = lv(ac, kDt, pathOf(ac));
                if (ac.state.stalled) {
                    stalled = true;
                    stallAt = f.time;
                    y0 = ac.position.y;
                }
            } else {
                in.pitch = 1.0f; // and held there
                lost = std::max(lost, y0 - ac.position.y);
            }
        });
        if (trace)
            std::printf("    stall at %.1f s, lost %.0f m after\n", stallAt, lost);
        check(stalled, "idle, the nose held up: it slows until the wing stalls", stallAt);
        check(lost > 40.0f, "stalled, the stick still back: it drops (m)", lost);
    }
    // 5. Stalled with full rudder (the light ones): one wing drops and it spins, autorotating down.
    if (spec.mass < 9000.0f) {
        Field f;
        Aircraft* a = start(f, 0.0f);
        Level lv{a->position.y};
        bool stalled = false;
        float maxYaw = 0.0f, y0 = 0.0f, sink = 0.0f;
        f.run(60.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            ac.state.throttleLever = 0.0f;
            if (!stalled) {
                in.pitch = lv(ac, kDt, pathOf(ac));
                if (ac.state.stalled) {
                    stalled = true;
                    y0 = ac.position.y;
                }
                return;
            }
            in.pitch = 1.0f;
            in.yaw = 1.0f;
            maxYaw = std::max(maxYaw, std::abs(ac.angularVelocity.y));
            if (trace && std::fmod(f.time, 1.0f) < kDt) {
                const glm::vec3 w = glm::inverse(ac.rotation) * ac.angularVelocity;
                std::printf("      spin t %.0f alpha %.1f beta %.1f p %.0f q %.0f r %.0f bank %.0f pitch %.0f v %.1f\n", f.time, glm::degrees(ac.state.alpha),
                            glm::degrees(ac.state.beta), glm::degrees(w.z), glm::degrees(-w.x), glm::degrees(-w.y), glm::degrees(bankOf(ac)),
                            glm::degrees(pitchOf(ac)), ac.state.airspeed);
            }
            sink = std::min(sink, ac.velocity.y);
        });
        if (trace)
            std::printf("    spin: yaw rate up to %.0f deg/s, sink %.1f m/s, lost %.0f m\n", glm::degrees(maxYaw), sink, y0 - a->position.y);
        check(glm::degrees(maxYaw) > 90.0f, "stalled with full rudder: it spins (deg/s round)", glm::degrees(maxYaw));
        check(sink < -15.0f, "and comes down spinning (m/s)", sink);
        // And the way out (PARE): throttle idle, opposite rudder, the stick forward, then level the wings and
        // ease out of the dive.
        Field h;
        Aircraft* c = start(h, 0.0f);
        bool st = false;
        float spunFor = 0.0f, outAt = -1.0f, lowest = c->position.y, calm = 0.0f, spinSign = 1.0f;
        h.run(70.0f, [&](Aircraft& ac, FlightInput& in) {
            in = {};
            ac.state.throttleLever = 0.0f;
            const glm::vec3 w = glm::inverse(ac.rotation) * ac.angularVelocity;
            lowest = std::min(lowest, ac.position.y);
            if (!st) {
                in.pitch = 1.0f;
                in.yaw = 1.0f;
                st = ac.state.stalled && h.time > 5.0f;
                return;
            }
            spunFor += kDt;
            if (spunFor < 8.0f) { // spinning
                in.pitch = 1.0f;
                in.yaw = 1.0f;
                spinSign = ac.angularVelocity.y > 0.0f ? 1.0f : -1.0f;
            } else if (outAt < 0.0f) { // breaking it: rudder against the turn until it stops, stick forward until it flies
                in.yaw = ac.angularVelocity.y * spinSign > glm::radians(15.0f) ? -1.0f : 0.0f; // (it went in on right rudder; off once it stops)
                in.pitch = ac.state.stalled ? -0.6f : 0.0f;
                in.roll = ac.state.stalled ? 0.0f : std::clamp(-2.0f * bankOf(ac) - 0.5f * w.z, -1.0f, 1.0f);
                if (trace && std::fmod(spunFor, 1.0f) < kDt)
                    std::printf("      out %.0f alpha %.1f beta %.1f p %.0f r %.0f yaw %.0f bank %.0f pitch %.0f v %.1f y %.0f in %.1f %.1f %.1f\n", spunFor,
                                glm::degrees(ac.state.alpha), glm::degrees(ac.state.beta), glm::degrees(w.z), glm::degrees(-w.y),
                                glm::degrees(ac.angularVelocity.y), glm::degrees(bankOf(ac)), glm::degrees(pitchOf(ac)), ac.state.airspeed, ac.position.y,
                                in.pitch, in.roll, in.yaw);
                calm = !ac.state.stalled && std::abs(ac.angularVelocity.y) < glm::radians(15.0f) ? calm + kDt : 0.0f;
                if (calm > 1.5f)
                    outAt = spunFor - 1.5f;
            } else { // ease out of the dive
                in.roll = std::clamp(-2.0f * bankOf(ac) - 0.5f * w.z, -1.0f, 1.0f);
                in.pitch = std::clamp(4.0f * (glm::radians(-5.0f) - pitchOf(ac)) + 1.5f * w.x, -1.0f, 0.5f);
            }
        });
        if (trace)
            std::printf("    recovery: out %.1f s after the controls, %.0f m lost, now pitch %.0f stalled %d\n", outAt - 8.0f, 1500.0f - lowest,
                        glm::degrees(pitchOf(*c)), int(c->state.stalled));
        check(outAt > 0.0f && outAt - 8.0f < 12.0f, "and opposite rudder + the stick forward stops the spin (s)", outAt - 8.0f);
        check(!c->state.stalled && std::abs(c->angularVelocity.y) < glm::radians(20.0f), "and it flies out of the dive", glm::degrees(pitchOf(*c)));
    }
    // 6. A crosswind: the air moves it sideways, pointing one way and going another.
    {
        Field f;
        f.air.windAt = [](const glm::vec3&) { return glm::vec3(15.0f, 0.0f, 0.0f); };
        Aircraft* a = start(f, lever);
        Level lv{a->position.y};
        // Placed flying, its speed is through the air: no sideslip to swing it round at the start (12-31: the
        // Solstice's nose swung 10 deg into the wind in the first seconds, before a bank could turn it).
        {
            const float h0 = headingOf(*a);
            float worst = 0.0f;
            f.run(6.0f, [&](Aircraft& ac, FlightInput& in) {
                in = {};
                in.pitch = lv(ac, kDt, pathOf(ac));
                worst = std::max(worst, std::abs(ac.state.beta));
            });
            check(glm::degrees(worst) < 1.0f && std::abs(glm::degrees(wrap(headingOf(*a) - h0))) < 2.0f,
                  "placed flying in a crosswind: no sideslip, the nose stays put (deg)", glm::degrees(wrap(headingOf(*a) - h0)));
        }
        f.run(20.0f, [&](Aircraft& ac, FlightInput& in) { in = {}; in.pitch = lv(ac, kDt, pathOf(ac)); });
        const glm::vec3 fwd = a->rotation * glm::vec3(0, 0, 1);
        const float crab = std::atan2(a->velocity.x, a->velocity.z) - std::atan2(fwd.x, fwd.z);
        check(std::abs(glm::degrees(crab)) > 0.5f * glm::degrees(std::atan2(15.0f, v)), "a 15 m/s crosswind: it drifts off its heading (deg)",
              glm::degrees(crab));
    }
}

void turnChecks(int model)
{
    const AircraftDesign& d = aircraftCatalogue()[size_t(model)];
    const FlightSpec& spec = *d.flight;
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    if (spec.rotor.present || spec.envelope.present || spec.mass / spec.wingArea < 8.0f)
        return; // (helicopters and airships fly by their own keys, the 1903 flyer raw)
    std::printf("%s: keyboard flying with the flight assist\n", d.name.c_str());
    Field f;
    const float v = std::clamp(spec.cruiseSpeed * 0.9f, 1.5f * Pilot::stallSpeed(spec, 0, 1500.0f), 240.0f);
    Aircraft* a = f.air.spawnFlying(model, {0.0f, 1500.0f, 0.0f}, 0.0f, v);
    // (The cruise lever: what holds this speed level, found by the crew's pilot's own speed hold.)
    a->state.throttleLever = 0.7f;
    a->state.n1.fill(0.7f);
    FlightInput keys;
    float lever = 0.7f;
    const auto fly = [&](float seconds, float roll, float pitch) {
        const float t0 = f.time;
        f.run(seconds, [&](Aircraft& ac, FlightInput& in) {
            keys = {};
            keys.roll = f.time - t0 < roll ? (roll > 0 ? 1.0f : 0.0f) : 0.0f;
            if (roll < 0 && f.time - t0 < -roll)
                keys.roll = -1.0f;
            keys.pitch = f.time - t0 < std::abs(pitch) ? (pitch > 0 ? 1.0f : -1.0f) : 0.0f;
            // (Thrust: held near the speed it started at, as a pilot would on the levers.)
            lever = std::clamp(lever + 0.02f * (v - ac.state.airspeed) * kDt, 0.0f, 1.0f);
            ac.state.throttleLever = lever;
            in = ac.assist.apply(ac, spec, keys, kDt);
            in.throttle = 0.0f;
            if (trace && int((f.time - t0) * 60.0f + 0.5f) % 60 == 0)
                std::printf("    t %5.1f  hdg %7.1f  bank %6.1f (held %5.1f)  path %5.1f  y %6.0f  ias %5.1f  alpha %5.1f  beta %5.2f  roll %5.2f pitch %5.2f yaw %5.2f\n", f.time,
                            glm::degrees(headingOf(ac)), glm::degrees(bankOf(ac)), glm::degrees(ac.assist.bankHeld()),
                            glm::degrees(std::asin(std::clamp(ac.velocity.y / glm::length(ac.velocity), -1.0f, 1.0f))), ac.position.y, ac.state.airspeed,
                            glm::degrees(ac.state.alpha), glm::degrees(ac.state.beta), in.roll, in.pitch, in.yaw);
        });
    };
    fly(5.0f, 0.0f, 0.0f);
    const float h0 = headingOf(*a), y0 = a->position.y;
    // D held long enough for about 25 deg (a second and a half in an airliner), then let go.
    const float tap = std::clamp(glm::radians(25.0f) / FlightAssist::rollRate(spec), 0.3f, 1.5f);
    fly(tap, tap, 0.0f);
    fly(1.0f, 0.0f, 0.0f);
    const float bank1 = bankOf(*a);
    check(glm::degrees(bank1) > 10.0f, "D held: it rolls right, and stops when let go (deg)", glm::degrees(bank1));
    float lo = a->position.y, hi = lo;
    float worstBankSlip = 0.0f;
    f.run(0.0f);
    float turned = 0.0f;
    for (int k = 0; k < 30; ++k) {
        const float hk = headingOf(*a);
        fly(1.0f, 0.0f, 0.0f);
        float dh = glm::degrees(headingOf(*a) - hk);
        dh -= 360.0f * std::round(dh / 360.0f);
        turned += dh;
        lo = std::min(lo, a->position.y);
        hi = std::max(hi, a->position.y);
        worstBankSlip = std::max(worstBankSlip, std::abs(bankOf(*a) - bank1));
    }
    (void)h0;
    check(worstBankSlip < glm::radians(6.0f), "let go: the bank stays where it was put (deg off)", glm::degrees(worstBankSlip));
    const float rateWanted = glm::degrees(9.81f * std::tan(bank1) / v) * 30.0f;
    check(turned > 0.7f * rateWanted, "and it turns right, as fast as that bank turns at its speed (deg in 30 s)", turned);
    check(hi - y0 < 60.0f && y0 - lo < 60.0f, "without losing or gaining height (m)", std::max(hi - y0, y0 - lo));
    check(std::abs(glm::degrees(a->state.beta)) < 3.0f, "coordinated: no sideslip to speak of (deg)", glm::degrees(a->state.beta));
    // A held as long: level again.
    fly(tap, -tap, 0.0f);
    fly(10.0f, 0.0f, 0.0f);
    check(std::abs(glm::degrees(bankOf(*a))) < 5.0f, "A as long: wings level again (deg)", glm::degrees(bankOf(*a)));
    // S held two seconds: the nose up into a climb, held once let go.
    const float yc = a->position.y;
    fly(2.0f, 0.0f, 2.0f);
    fly(15.0f, 0.0f, 0.0f);
    check(a->position.y - yc > 15.0f && a->velocity.y > 0.3f, "S held 2 s: it climbs and keeps climbing (m in 17 s)", a->position.y - yc);
    // Full right and held: no further than 67 deg, and let go it eases back to 33.
    fly(8.0f, 8.0f, 0.0f);
    check(glm::degrees(bankOf(*a)) < 70.0f, "D held: no steeper than 67 deg (deg)", glm::degrees(bankOf(*a)));
    fly(15.0f, 0.0f, 0.0f);
    check(std::abs(glm::degrees(bankOf(*a)) - 33.0f) < 5.0f, "let go: it eases back to 33 deg (deg)", glm::degrees(bankOf(*a)));
    check(!a->state.stalled, "never stalled", 0.0);
}

int main()
{
    const int model = findAircraft("kestren-solstice");
    if (model < 0 || !aircraftAvailable(model)) {
        std::printf("Solstice pack not in this build: aircraft checks skipped\n");
        return 0;
    }
    const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(model)].slug);
    const bool trace = std::getenv("REDLINE_AIR_TRACE") != nullptr;
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("tour:", 0) == 0) { // tour:SLUG
        if (const int m = findAircraft(std::string(only).substr(5)); m >= 0 && aircraftAvailable(m))
            tourChecks(m, -3.0f, 3.0f);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "tour") {
        byHandChecks(model);
        tourChecks(model, -0.6f, 0.6f);
        crashChecks(model);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "crash") {
        crashChecks(model);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("land", 0) == 0) {
        // land (the Solstice), or land:SLUG
        const std::string o(only);
        const int m = o.size() > 5 ? findAircraft(o.substr(5).c_str()) : model;
        if (m >= 0 && aircraftAvailable(m))
            tourLandingChecks(m, true);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("keys", 0) == 0) { // keys, keys:A
        const std::string o(only);
        keyRunChecks(o.size() > 5 ? o.substr(5) : std::string());
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "cumulus") {
        cumulusChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "damage") {
        damageChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("seatfit", 0) == 0) {
        const std::string o(only);
        const int m = o.size() > 8 ? findAircraft(o.substr(8).c_str()) : model;
        if (m >= 0 && aircraftAvailable(m))
            seatFitProbe(m);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("raw", 0) == 0) { // raw:SLUG
        const std::string o(only);
        const int m = o.size() > 4 ? findAircraft(o.substr(4).c_str()) : model;
        if (m >= 0 && aircraftAvailable(m))
            rawFlightChecks(m);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("turn", 0) == 0) {
        const std::string o(only);
        const int m = o.size() > 5 ? findAircraft(o.substr(5).c_str()) : model;
        if (m >= 0 && aircraftAvailable(m))
            turnChecks(m);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("ride", 0) == 0) {
        // ride (the Solstice), or ride:SLUG: the short ride Y gives
        const std::string o(only);
        const int m = o.size() > 5 ? findAircraft(o.substr(5).c_str()) : model;
        if (m >= 0 && aircraftAvailable(m))
            tourLandingChecks(m, false, false);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "pilot") { // (tuning)
        pilotChecks(model);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "gate") {
        if (const int m = findAircraft("kestren-leeward"); m >= 0 && aircraftAvailable(m))
            gateToGateChecks(m);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "cloudbreak") {
        cloudbreakChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "brambling") {
        bramblingChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "flurry") {
        flurryChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "leeward") {
        leewardChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "audio") { // (tuning)
        audioChecks(model);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "planes") {
        for (const char* p : kPlanes01)
            planeChecks(p);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only) {
        for (const char* p : kPlanes01)
            if (std::string(only) == p) {
                planeChecks(only);
                return g_failures ? 1 : 0;
            }
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "helis") {
        for (const char* h : kHelicopters01)
            helicopterChecks(h);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("orlo-", 0) == 0) {
        helicopterChecks(only);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only).rfind("kestren-", 0) == 0) {
        helicopterChecks(only);
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "lacewing") {
        lacewingChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "goldcrest") {
        goldcrestChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "whinchat") {
        whinchatChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "cumulus") {
        cumulusChecks();
        return g_failures ? 1 : 0;
    }
    if (const char* only = std::getenv("REDLINE_AIR_ONLY"); only && std::string(only) == "zephyrine") {
        zephyrineChecks();
        return g_failures ? 1 : 0;
    }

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

    // With the flight assist off (K): the airliner and a light single, on their own aerodynamics.
    rawFlightChecks(model);
    if (const int g = findAircraft("vvslov-goldcrest"); g >= 0 && aircraftAvailable(g))
        rawFlightChecks(g);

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
        float lowest = 1e9f, stallSpeed = 0.0f, lowPitch = 10.0f;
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
            if (stalled)
                lowPitch = std::min(lowPitch, pitchOf(a));
            lowest = std::min(lowest, ias);
        });
        check(stalled, "held level at idle it slows and stalls", lowest / kKt);
        check(stallSpeed > 55.0f && stallSpeed < 85.0f, "at a real clean 1 g stall speed, 105-165 kt (kt)", stallSpeed / kKt);
        // (The lowest after the break: by the minute's end it can be back up, gaining speed in the dive.)
        check(lowPitch < glm::radians(5.0f), "and the nose drops (deg)", glm::degrees(lowPitch));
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

    loaderChecks(model);
    audioChecks(model);
    pilotChecks(model);
    gameChecks(model);
    byHandChecks(model);
    tourChecks(model, -0.6f, 0.6f);
    tourLandingChecks(model, true);
    tourLandingChecks(model, false, false); // (Y's short ride)
    crashChecks(model);
    if (const int m = findAircraft("kestren-leeward"); m >= 0 && aircraftAvailable(m))
        tourChecks(m, -0.8f, 0.4f); // (the single-aisle cabin: he crept out through its wall in a turn)
    if (const int m = findAircraft("kestren-brambling"); m >= 0 && aircraftAvailable(m))
        tourChecks(m, -1.4f, 0.4f); // (standing on a floor seam, his fall speed built up and knocked him down)
    zephyrineChecks();
    lacewingChecks();
    for (const char* h : kHelicopters01)
        helicopterChecks(h);
    cumulusChecks();
    leewardChecks();
    flurryChecks();
    bramblingChecks();
    cloudbreakChecks();
    if (const int m = findAircraft("kestren-leeward"); m >= 0 && aircraftAvailable(m))
        gateToGateChecks(m);
    whinchatChecks();
    goldcrestChecks();

    std::printf(g_failures ? "%d aircraft check(s) failed\n" : "All aircraft checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
