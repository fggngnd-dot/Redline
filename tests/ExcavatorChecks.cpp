// Headless checks of the excavators anyone can drive (city/Excavators.cpp, ExcavatorRide.cpp),
// against vvslov's reference footage (the "Excavator" section of the footage study):
//
//   * a parked machine rests its bucket on the ground;
//   * at its cab door F climbs in: about 2 s, the door (hinged at its back edge) swings out
//     and is shut again by the time he's sitting;
//   * the arm goes from folded to near vertical in about 3 s at 25-30 degrees a second, smoothly
//     and without overshooting, the stick and bucket riding along as one chain;
//   * the house slews on the tracks, the tracks drive, the bucket digs and dumps a heap;
//   * F climbs out in about 0.8 s, down onto the ground beside it;
//   * the arm keeps its exact pose after he leaves, and when he climbs back in;
//   * the machine is solid.
//
// Run RedlineExcavatorChecks; non-zero exit if any check failed.

#include "Player.h"
#include "Simulation.h"
#include "World.h"

#include "city/CityAudio.h"
#include "city/CityServices.h"

#include <redline/Audio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

using namespace sandbox;
using namespace sandbox::city;

namespace {

int g_failures = 0;
CityAudio* g_audio = nullptr;
float g_engineHeard = 0.0f, g_tracksHeard = 0.0f, g_digHeard = 0.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// Steps until `done` (checked every step) or `seconds`; returns seconds run.
float run(Simulation& sim, float seconds, const SimInput& input = {}, const std::function<bool()>& done = {},
          const std::function<void()>& each = {})
{
    const float start = sim.time();
    const int steps = std::max(1, int(std::lround(seconds * 60.0f)));
    for (int i = 0; i < steps; ++i) {
        sim.update(input, Simulation::kStep);
        if (g_audio) {
            // Listening from where the operator's camera is: behind the cab and up.
            g_audio->update(sim, sim.player().feet() + glm::vec3(0, 6.0f, 0), glm::vec3(1, 0, 0), false, Simulation::kStep);
            g_engineHeard = std::max(g_engineHeard, g_audio->excavatorEngineGain());
            g_tracksHeard = std::max(g_tracksHeard, g_audio->excavatorTracksGain());
            g_digHeard = std::max(g_digHeard, g_audio->excavatorDigGain());
        }
        if (each)
            each();
        if (done && done())
            break;
    }
    return sim.time() - start;
}

void press(Simulation& sim)
{
    SimInput in;
    in.enterExit = true;
    sim.update(in, Simulation::kStep);
}

float teethDepth(const World& w, const Excavator& e)
{
    glm::vec3 foot, boomTip, stickTip, teeth;
    excavatorJoints(ExcavatorShape{}, e, foot, boomTip, stickTip, teeth);
    const glm::vec3 p = CityServices::excavatorBase(e) + glm::angleAxis(e.yaw, glm::vec3(0, 1, 0)) * teeth;
    return w.groundHeight({p.x, p.z}) - p.y;
}

// Stands him on the ground a step out from the cab door.
void standAtDoor(Simulation& sim, const Excavator& e)
{
    const glm::quat house = CityServices::excavatorHouse(e);
    const glm::vec3 at = CityServices::excavatorBase(e) + house * glm::vec3(2.2f, 0.0f, 0.75f);
    const glm::vec3 toward = house * glm::vec3(-1.0f, 0.0f, 0.0f);
    sim.dropPlayerAt(at.x, at.z, std::atan2(toward.x, toward.z), e.ground + 2.5f); // (on the street, not a roof)
    run(sim, 0.5f);
}

} // namespace

int main()
{
    const auto t0 = std::chrono::steady_clock::now();
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    redline::audio::AudioDevice mixer(false);
    CityAudio cityAudio(mixer);
    g_audio = &cityAudio;
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.city().scheduledRuns = false;
    run(sim, 3.0f);
    CityServices& city = sim.city();
    const ExcavatorLimits L = city.excavatorLimits();
    {
        const glm::vec3 f = sim.player().feet();
        std::printf("  (he stands at %.1f %.2f %.1f, ground there %.2f)\n", f.x, f.y, f.z, w.groundHeight({f.x, f.z}));
    }

    std::printf("A parked excavator:\n");
    const uint32_t id = sim.parkExcavatorAhead(7.0f);
    const uint32_t second = sim.parkExcavatorAhead(16.0f);
    run(sim, 1.0f);
    {
        const Excavator* e = city.excavator(id);
        const Excavator* e2 = city.excavator(second);
        check(e && std::abs(teethDepth(w, *e)) < 0.25f, "its bucket rests on the ground", e ? teethDepth(w, *e) : 99.0);
        check(e2 && std::abs(teethDepth(w, *e2)) < 0.25f, "so does the second one's", e2 ? teethDepth(w, *e2) : 99.0);
        // Solid: a ray at waist height across the tracks stops on it. It starts
        // just past the tracks (the machine is 3.2 m wide), so a drink machine
        // on the sidewalk where it parked doesn't stop the ray first.
        const glm::vec3 base = CityServices::excavatorBase(*e);
        const glm::vec3 across = glm::angleAxis(e->yaw, glm::vec3(0, 1, 0)) * glm::vec3(1, 0, 0);
        const auto hit = sim.physics().castRay(base + across * 1.9f + glm::vec3(0, 0.6f, 0), base - across * 1.9f + glm::vec3(0, 0.6f, 0), false);
        const float d = hit.hit ? glm::length(glm::vec2(hit.point.x - base.x, hit.point.z - base.z)) : 99.0f;
        std::printf("    (ray hit at %.2f m from its middle, %.2f m up)\n", d, hit.hit ? hit.point.y - base.y : 0.0f);
        check(hit.hit && d < 1.75f, "it's solid (you can't walk through the tracks)", d);
    }

    std::printf("Climbing in:\n");
    {
        standAtDoor(sim, *city.excavator(id));
        check(!sim.excavatorPrompt().empty(), "at the cab door there's a prompt: " + sim.excavatorPrompt(), 1);
        press(sim);
        check(sim.excavatorRide().phase == ExcavatorRide::Phase::ClimbIn, "F starts him climbing in", int(sim.excavatorRide().phase));
        float doorMax = 0.0f, maxRise = 0.0f;
        const float ground = city.excavator(id)->ground;
        const float took = run(sim, 4.0f, {}, [&] { return sim.excavatorRide().phase == ExcavatorRide::Phase::Seated; }, [&] {
            doorMax = std::max(doorMax, city.excavator(id)->door);
            maxRise = std::max(maxRise, sim.player().bones()[redline::physics::Pelvis].position.y - ground);
        });
        check(took > 1.8f && took < 2.3f, "about two seconds to climb in", took);
        check(doorMax > 0.95f, "the cab door swung right out", doorMax);
        check(city.excavator(id)->door < 0.08f, "and it's shut by the time he's sat down", city.excavator(id)->door);
        const glm::vec3 hips = sim.player().bones()[redline::physics::Pelvis].position;
        check(hips.y - ground > 2.1f && hips.y - ground < 2.8f, "he's up in the seat", hips.y - ground);
        check(city.excavator(id)->operated, "at the levers", 1);
    }

    std::printf("The arm: folded to near vertical:\n");
    {
        Excavator& e = *city.excavator(id);
        e.boom = 0.0f;
        e.stick = -2.6f;
        e.bucket = 0.1f;
        const float stickRel = e.stick - e.boom, bucketRel = e.bucket - e.stick;
        SimInput in;
        in.excavator.boom = 1.0f;
        float maxRate = 0.0f, peak = -9.0f, worstChain = 0.0f, worstJerk = 0.0f, lastRate = 0.0f;
        const float took = run(sim, 6.0f, in, [&] { return e.boom >= L.boomMax - 0.005f; }, [&] {
            maxRate = std::max(maxRate, e.boomRate);
            peak = std::max(peak, e.boom);
            worstChain = std::max({worstChain, std::abs((e.stick - e.boom) - stickRel), std::abs((e.bucket - e.stick) - bucketRel)});
            worstJerk = std::max(worstJerk, std::abs(e.boomRate - lastRate));
            lastRate = e.boomRate;
        });
        check(took > 2.6f && took < 3.4f, "about three seconds from folded to near vertical", took);
        check(maxRate > glm::radians(25.0f) && maxRate < glm::radians(30.0f), "at 25-30 degrees a second", glm::degrees(maxRate));
        check(worstJerk < 2.2f * Simulation::kStep * 1.01f, "smoothly (the spool opens, no jump in speed)", worstJerk / Simulation::kStep);
        check(worstChain < 1e-4f, "the stick and bucket ride up with it as one chain", worstChain);
        run(sim, 1.0f, in, {}, [&] { peak = std::max(peak, e.boom); });
        check(peak <= L.boomMax + 1e-4f, "no overshoot past the top", glm::degrees(peak));
        check(glm::degrees(e.boom) > 70.0f, "near vertical", glm::degrees(e.boom));
        run(sim, 0.6f);
        check(std::abs(e.boomRate) < 1e-3f, "let go of the lever, it stops", e.boomRate);
    }

    std::printf("Slewing, the bucket, the stick:\n");
    {
        Excavator& e = *city.excavator(id);
        const float yaw0 = e.yaw, swing0 = e.swing;
        SimInput in;
        in.excavator.slew = 1.0f;
        run(sim, 2.0f, in);
        check(std::abs(e.swing - swing0) > 1.0f, "the left lever sideways slews the cab round", e.swing - swing0);
        check(std::abs(e.yaw - yaw0) < 1e-4f, "on its tracks (they stay put)", e.yaw - yaw0);
        in = {};
        in.excavator.slew = -1.0f;
        run(sim, 2.0f, in);
        run(sim, 0.6f);
        const float b0 = e.bucket - e.stick;
        in = {};
        in.excavator.bucket = 1.0f;
        run(sim, 1.0f, in);
        check(e.bucket - e.stick > b0 + 0.3f || e.bucket - e.stick > L.bucketMax - 0.01f, "RB curls the bucket in", e.bucket - e.stick - b0);
        in = {};
        in.excavator.stick = 1.0f;
        const float s0 = e.stick - e.boom;
        run(sim, 1.0f, in);
        check(e.stick - e.boom > s0 + 0.2f, "the stick reaches out", e.stick - e.boom - s0);
    }

    std::printf("Digging and dumping:\n");
    {
        Excavator& e = *city.excavator(id);
        SimInput in;
        in.excavator.bucket = -1.0f; // open it, then reach down into the ground
        run(sim, 2.5f, in);
        in = {};
        in.excavator.boom = -1.0f;
        in.excavator.stick = 1.0f;
        float deepest = -9.0f;
        run(sim, 5.0f, in, {}, [&] { deepest = std::max(deepest, teethDepth(w, e)); });
        check(deepest > 0.05f, "the teeth go into the ground", deepest);
        check(deepest < 0.85f, "a bite, no deeper (the arm stalls on hard ground)", deepest);
        in = {};
        in.excavator.bucket = 1.0f;
        in.excavator.stick = -0.6f;
        float bite = 0.0f;
        run(sim, 3.0f, in, {}, [&] { bite = std::max(bite, teethDepth(w, e)); });
        std::printf("    (the teeth went %.2f m in while it curled)\n", bite);
        check(e.load > 0.3f, "curling it in the dirt fills the bucket", e.load);
        in = {};
        in.excavator.boom = 1.0f;
        run(sim, 2.0f, in);
        in = {};
        in.excavator.slew = 1.0f;
        run(sim, 1.2f, in);
        const float before = e.load;
        in = {};
        in.excavator.bucket = -1.0f;
        run(sim, 3.0f, in);
        check(e.load < before * 0.3f, "opening it dumps the earth", e.load);
        float heaped = 0.0f;
        for (const SpoilHeap& h : city.spoilHeaps())
            heaped += h.size;
        check(!city.spoilHeaps().empty() && heaped > 0.2f, "in a heap on the ground", heaped);
    }

    std::printf("The tracks:\n");
    {
        Excavator& e = *city.excavator(id);
        const glm::vec2 p0 = e.position;
        const glm::vec2 fwd(std::sin(e.yaw), std::cos(e.yaw));
        SimInput in;
        in.excavator.tracks = 1.0f;
        float top = 0.0f;
        bool stopped = false;
        run(sim, 4.0f, in, {}, [&] {
            stopped = stopped || (top > 0.5f && e.speed == 0.0f);
            top = std::max(top, e.speed);
        });
        const float moved = glm::dot(e.position - p0, fwd);
        std::printf("    (moved %.2f m%s)\n", moved, stopped ? ", then something solid in the way stopped it" : "");
        check(moved > 3.0f || (stopped && moved > 0.3f), "they drive it forward (until something solid is in the way)", moved);
        check(top <= L.trackSpeed + 1e-4f, "no faster than a walk (5.6 km/h)", top * 3.6f);
        const float yaw0 = e.yaw;
        in = {};
        in.excavator.turn = 1.0f;
        run(sim, 2.0f, in);
        check(std::abs(e.yaw - yaw0) > 0.3f, "and turn it, counter-rotating", e.yaw - yaw0);
        run(sim, 2.0f);
        check(std::abs(e.speed) < 1e-3f && std::abs(e.turn) < 1e-3f, "let go, it stops", e.speed);
    }

    std::printf("Climbing out, and back in:\n");
    {
        Excavator& e = *city.excavator(id);
        // Leave the arm somewhere odd, to see it kept.
        SimInput in;
        in.excavator.boom = 1.0f;
        in.excavator.slew = 0.4f;
        run(sim, 0.8f, in);
        run(sim, 0.6f);
        const float boom = e.boom, stick = e.stick, bucket = e.bucket, swing = e.swing;
        const glm::vec2 at = e.position;
        press(sim);
        check(sim.excavatorRide().phase == ExcavatorRide::Phase::ClimbOut, "F climbs out", int(sim.excavatorRide().phase));
        float doorMax = 0.0f;
        const float took = run(sim, 3.0f, {}, [&] { return !sim.inExcavator(); }, [&] { doorMax = std::max(doorMax, e.door); });
        check(took > 0.7f && took < 1.0f, "in about 0.8 s", took);
        check(doorMax > 0.5f, "out through the door", doorMax);
        check(sim.player().state() == Player::State::OnFoot, "he's on his feet", int(sim.player().state()));
        const glm::vec3 feet = sim.player().feet();
        check(std::abs(feet.y - w.groundHeight({feet.x, feet.z})) < 0.6f, "on the ground", feet.y - w.groundHeight({feet.x, feet.z}));
        check(glm::length(glm::vec2(feet.x, feet.z) - at) < 3.5f, "beside the machine", glm::length(glm::vec2(feet.x, feet.z) - at));
        run(sim, 30.0f);
        check(e.boom == boom && e.stick == stick && e.bucket == bucket && e.swing == swing, "half a minute later the arm is exactly as he left it",
              double(std::abs(e.boom - boom) + std::abs(e.stick - stick) + std::abs(e.bucket - bucket) + std::abs(e.swing - swing)));
        check(e.door < 0.05f, "and the door's shut", e.door);
        standAtDoor(sim, e);
        press(sim);
        run(sim, 4.0f, {}, [&] { return sim.excavatorRide().phase == ExcavatorRide::Phase::Seated; });
        check(sim.excavatorRide().phase == ExcavatorRide::Phase::Seated, "he climbs back in", int(sim.excavatorRide().phase));
        check(e.boom == boom && e.stick == stick && e.bucket == bucket && e.swing == swing, "and it's still exactly as he left it",
              double(std::abs(e.boom - boom) + std::abs(e.stick - stick) + std::abs(e.bucket - bucket) + std::abs(e.swing - swing)));
        press(sim);
        run(sim, 2.0f);
    }

    std::printf("What you hear:\n");
    check(g_engineHeard > 0.3f, "the diesel working (a real excavator's)", g_engineHeard);
    check(g_tracksHeard > 0.2f, "the tracks clanking round", g_tracksHeard);
    check(g_digHeard > 0.2f, "the bucket in the dirt", g_digHeard);
    check(cityAudio.cabDoorsHeard() >= 4, "the cab door's latch and bang, in and out", cityAudio.cabDoorsHeard());

    std::printf("A reset with him in the cab:\n");
    {
        standAtDoor(sim, *city.excavator(id));
        press(sim);
        run(sim, 1.0f);
        sim.resetAfterStressTest();
        run(sim, 1.0f);
        check(!sim.inExcavator() && sim.player().state() == Player::State::OnFoot, "he's out and on his feet", int(sim.player().state()));
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf(g_failures ? "\nSOME CHECKS FAILED (%.0f s)\n" : "\nAll excavator checks passed (%.0f s)\n", secs);
    return g_failures ? 1 : 0;
}
