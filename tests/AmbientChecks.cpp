// Headless checks of everyday street life (game/src/Ambient.cpp) on the real
// island, downtown in Shy Town and in a park:
//
//   * every activity's motion capture clips load, mirroring is its own
//     inverse, layering only moves the arms and head, seats lift the pelvis;
//   * the streets fill with things going on: people busy with phones,
//     coffee, smokes, sitting on benches, chatting in groups, walking in
//     pairs, walking dogs, carrying bags;
//   * the hour changes the mix (coffee in the morning, beers at night);
//   * every kind of scene can be set up (benches, groups, workers, buskers,
//     arguments, park games, people on the grass, window washers);
//   * arguments can turn into a shove, and the one shoved staggers;
//   * a shot sends everyone running: they stop what they're doing, get up off
//     the benches and drop what they hold;
//   * friends walking together stay side by side;
//   * the cost per game second stays small;
//   * the population table (Population.h) reads back what it writes, blends
//     between hours, picks office looks downtown in the morning and older
//     people in the neighbourhoods, and empties the streets at night;
//   * scenario points (ScenarioPoints.h) sit on the sidewalks, open by the
//     hour, and people walking by stop to use them;
//   * shocking events (ShockingEvents.h): a crash or someone hurt makes
//     people look, stop and stare, film, remark, walk over or back off;
//     greeting someone gets a hello back, needling a hothead twice starts a
//     fight and a timid person walks off.
//
// Run RedlineAmbientChecks; it returns non-zero if any check failed.

#include "Population.h"
#include "ScenarioPoints.h"
#include "Simulation.h"
#include "fight/FightSystem.h"
#include "World.h"
#include "motion/Activities.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

using namespace sandbox;
using motion::Activity;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void run(Simulation& sim, float seconds)
{
    SimInput idle;
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i)
        sim.update(idle, Simulation::kStep);
}

int count(const Simulation& sim, Activity a)
{
    int n = 0;
    for (const auto& p : sim.pedestrians().people())
        if (p->activity == a)
            ++n;
    return n;
}

} // namespace

int main()
{
    std::printf("Clips:\n");
    int missing = 0, clips = 0;
    for (int a = 1; a < int(Activity::Count); ++a) {
        const auto& info = motion::activityInfo(Activity(a));
        for (const char* c : info.clips) {
            if (!c)
                break;
            ++clips;
            if (!motion::clip(c)) {
                std::printf("    missing clip %s (%s)\n", c, info.name);
                ++missing;
            }
        }
    }
    check(missing == 0, "every activity's clips load (" + std::to_string(clips) + " clips)", missing);
    check(motion::library().clips().size() >= 85, "clips in the library", double(motion::library().clips().size()));
    {
        redline::physics::HumanoidPose p;
        motion::activityPose(Activity::Coffee, 2.3f, 7u, p);
        redline::physics::HumanoidPose m = p;
        motion::mirrorPose(m);
        motion::mirrorPose(m);
        float err = 0.0f;
        for (int b = 0; b < redline::physics::BoneCount; ++b)
            err += 1.0f - std::abs(glm::dot(p.local[size_t(b)], m.local[size_t(b)]));
        check(err < 1e-4f, "mirroring twice gives the same pose", err);
        redline::physics::HumanoidPose walk, layered;
        motion::locomotion(motion::Gait::Normal, 1.3f, 0.3f, 0.0f, 1u, walk);
        layered = walk;
        motion::layerActivity(Activity::PhoneText, 1.0f, 3u, layered, 1.0f);
        float legs = 0.0f, arms = 0.0f;
        using namespace redline::physics;
        for (int b : {ThighL, ShinL, ThighR, ShinR, Pelvis, Spine})
            legs += 1.0f - std::abs(glm::dot(walk.local[size_t(b)], layered.local[size_t(b)]));
        for (int b : {UpperArmR, ForeArmR, UpperArmL, ForeArmL})
            arms += 1.0f - std::abs(glm::dot(walk.local[size_t(b)], layered.local[size_t(b)]));
        check(legs < 1e-5f && arms > 1e-3f, "texting while walking moves only the arms and head", arms);
        HumanoidPose seat;
        motion::activityPose(Activity::Sit, 1.0f, 5u, seat);
        motion::sitAt(Activity::Sit, 5u, 0.46f, 1.0f, seat);
        const float hips = 0.955f + seat.pelvisOffset.y;
        check(hips > 0.47f && hips < 0.62f, "sitting on a bench: hips just above the seat", hips);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);

    std::printf("Downtown at noon, 60 s:\n");
    Simulation sim(world);
    sim.pedestrians().hour = 12.5f;
    const auto t0 = std::chrono::steady_clock::now();
    PedestrianSystem::AmbientStats best;
    int maxPeople = 0;
    float pairGapMax = 0.0f;
    int pairSamples = 0;
    SimInput idle;
    for (int i = 0; i < 60 * 60; ++i) {
        sim.update(idle, Simulation::kStep);
        if (i % 30 == 0) {
            const auto s = sim.pedestrians().ambientStats();
            best.scenes = std::max(best.scenes, s.scenes);
            best.busy = std::max(best.busy, s.busy);
            best.sitting = std::max(best.sitting, s.sitting);
            best.withProps = std::max(best.withProps, s.withProps);
            best.pairs = std::max(best.pairs, s.pairs);
            best.dogs = std::max(best.dogs, s.dogs);
            best.groups = std::max(best.groups, s.groups);
            maxPeople = std::max(maxPeople, sim.pedestrians().stats().total);
            // Friends walking: never far apart.
            for (const auto& p : sim.pedestrians().people())
                if (p->follow && p->state == Pedestrian::State::Walking && p->stateTime > 3.0f)
                    if (const Pedestrian* l = sim.pedestrians().find(p->follow)) {
                        pairGapMax = std::max(pairGapMax, glm::length(p->position - l->position));
                        ++pairSamples;
                    }
        }
    }
    const double cost = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 60.0;
    std::printf("    up to %d people; %d scenes, %d busy, %d sitting, %d holding something, %d walking with a friend, %d dogs, %d groups\n",
                maxPeople, best.scenes, best.busy, best.sitting, best.withProps, best.pairs, best.dogs, best.groups);
    check(best.scenes >= 6, "scenes going on around the player", best.scenes);
    check(best.busy >= 20, "people busy with something", best.busy);
    check(best.sitting >= 1, "people sitting", best.sitting);
    check(best.withProps >= 15, "people holding something", best.withProps);
    check(best.pairs >= 2, "friends walking together", best.pairs);
    check(best.groups >= 1, "groups chatting", best.groups);
    check(pairSamples == 0 || pairGapMax < 2.5f, "friends stay side by side (largest gap, m)", pairGapMax);
    check(cost < 0.5, "simulation cost: seconds per game second", cost);

    {
        // How the walking looks: the foot carrying the weight should stay put on
        // the ground (no skating), and no bone should snap from one step to the next.
        std::printf("Walking quality, 20 s:\n");
        using namespace redline::physics;
        struct Track {
            BoneTransform feet[2], shownFeet[2], pelvis, bones[BoneCount], shown[BoneCount];
            float yaw = 0.0f;
            bool have = false;
            int state = -1;
            float sinceChange = 99.0f;
            int fromState = -1;
        };
        // Snaps as drawn, in every state (starting, stopping, sitting down, getting up...): the largest turn
        // of any bone (relative to the pelvis) from one step to the next, kept by what they were doing.
        std::map<std::string, int> snapsBy;
        std::map<std::string, float> worstBy;
        int drawnSamples = 0, drawnSnaps = 0, drawnBigSnaps = 0;
        // Feet as drawn, up close, by speed: standing (under 5 cm/s), setting off or stopping (to 0.6 m/s), walking.
        double bandSlip[3] = {}, bandTravel[3] = {}, bandTime[3] = {};
        int jumps[3] = {};
        std::map<uint32_t, Track> tracks;
        double shownSlip = 0.0, slip = 0.0, travel = 0.0, turnSlip = 0, turnTravel = 0, straightSlip = 0, straightTravel = 0;
        double gaitSlip[int(motion::Gait::Count)] = {}, gaitTravel[int(motion::Gait::Count)] = {};
        int samples = 0, pops = 0, poseSamples = 0;
        float worstPop = 0.0f;
        std::string worstWho;
        int pairs = 0, inStep = 0; // people walking side by side, and how many of them step as one
        for (int i = 0; i < 20 * 60; ++i) {
            sim.update(idle, Simulation::kStep);
            if (i % 15 == 0) {
                const auto& all = sim.pedestrians().people();
                for (size_t a = 0; a < all.size(); ++a)
                    for (size_t b = a + 1; b < all.size(); ++b) {
                        const Pedestrian& pa = *all[a];
                        const Pedestrian& pb = *all[b];
                        if (pa.state != Pedestrian::State::Walking || pb.state != Pedestrian::State::Walking ||
                            pa.loco.speed < 0.6f || pb.loco.speed < 0.6f)
                            continue;
                        const glm::vec3 d = pa.position - pb.position;
                        if (glm::dot(d, d) > 2.5f * 2.5f || std::cos(pa.yaw - pb.yaw) < 0.85f)
                            continue;
                        ++pairs;
                        const float dp = std::remainder(pa.loco.phase - pb.loco.phase, 6.2831853f);
                        inStep += std::abs(dp) < 0.3f;
                    }
            }
            for (const auto& pp : sim.pedestrians().people()) {
                const Pedestrian& p = *pp;
                Track& t = tracks[p.id];
                const bool walking = p.state == Pedestrian::State::Walking && p.loco.speed > 0.6f && p.stagger <= 0.0f;
                if (t.have && walking) {
                    // The foot moving least (the one carrying the weight; both, in double support).
                    auto moved = [&](int f, int k) {
                        const glm::vec3 d = p.bones[size_t(f)].position - t.feet[k].position;
                        return glm::length(glm::vec2(d.x, d.z));
                    };
                    const double s1 = std::min(moved(FootL, 0), moved(FootR, 1));
                    slip += s1;
                    // What's drawn (foot locks and kerb IK on top): the same measure.
                    auto shownMoved = [&](int f, int k) {
                        const glm::vec3 d = p.drawBones()[size_t(f)].position - t.shownFeet[k].position;
                        return glm::length(glm::vec2(d.x, d.z));
                    };
                    const double ss = std::min(shownMoved(FootL, 0), shownMoved(FootR, 1));
                    shownSlip += ss;
                    gaitSlip[int(p.loco.gait)] += s1;
                    gaitTravel[int(p.loco.gait)] += p.loco.speed * Simulation::kStep;
                    const float turn = std::abs(p.yaw - t.yaw);
                    (turn > 0.01f ? turnSlip : straightSlip) += s1;
                    (turn > 0.01f ? turnTravel : straightTravel) += p.loco.speed * Simulation::kStep;
                    travel += p.loco.speed * Simulation::kStep;
                    ++samples;
                    const glm::quat inv = glm::inverse(p.bones[Pelvis].rotation), invWas = glm::inverse(t.pelvis.rotation);
                    for (int b = 1; b < BoneCount; ++b) {
                        const glm::quat a = invWas * t.bones[b].rotation, c = inv * p.bones[size_t(b)].rotation;
                        const float d = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(a, c))));
                        ++poseSamples;
                        if (d > 0.3f)
                            ++pops;
                        if (d > worstPop) {
                            worstPop = d;
                            worstWho = std::to_string(p.id) + " bone " + std::to_string(b) + " gait " + std::to_string(int(p.loco.gait)) +
                                       " speed " + std::to_string(p.loco.speed);
                        }
                    }
                }
                if (t.have && p.hasShown && p.stagger <= 0.0f && !p.ragdoll &&
                    (p.state == Pedestrian::State::Walking || p.state == Pedestrian::State::Idle ||
                     p.state == Pedestrian::State::WaitingToCross || p.state == Pedestrian::State::Crossing)) {
                    auto shownMoved = [&](int f, int k) {
                        const glm::vec3 d = p.drawBones()[size_t(f)].position - t.shownFeet[k].position;
                        return glm::length(glm::vec2(d.x, d.z));
                    };
                    double ss = std::min(shownMoved(FootL, 0), shownMoved(FootR, 1));
                    const int band = p.loco.speed < 0.05f ? 0 : p.loco.speed < 0.6f ? 1 : 2;
                    if (ss > 0.1) { ++jumps[band]; if (std::getenv("STOP_JUMPS")) std::printf("    jump %.2f person %u st %d speed %.2f act %d\n", ss, p.id, int(p.state), p.loco.speed, int(p.activity)); ss = 0.0; }
                    bandSlip[band] += ss;
                    if (std::getenv("SIT_DEBUG") && p.seatHeight > 0.05f) {
                        static double sitSlip[3], sitTime[3];
                        const int k = p.rising > 0.0f ? 2 : p.sitBlend < 1.0f ? 1 : 0;
                        sitSlip[k] += ss, sitTime[k] += Simulation::kStep;
                        static int n = 0;
                        if (++n % 100 == 0)
                            std::printf("    sit slip: seated %.3f m/s (%.0f s), sitting down %.3f (%.0f s), getting up %.3f (%.0f s)\n", sitSlip[0] / std::max(sitTime[0], 1e-6), sitTime[0],
                                        sitSlip[1] / std::max(sitTime[1], 1e-6), sitTime[1], sitSlip[2] / std::max(sitTime[2], 1e-6), sitTime[2]);
                    }
                    static int traced = 0;
                    static uint32_t who = 0;
                    if (std::getenv("STOP_TRACE") && band == 1 && who == 0 && traced < 1) who = p.id, ++traced;
                    if (who == p.id)
                        std::printf("    trace %u st %d speed %.2f phase %.2f L %.3f R %.3f lockL %d %.2f lockR %d %.2f yaw %.3f\n", p.id, int(p.state),
                                    p.loco.speed, p.loco.phase, shownMoved(FootL, 0), shownMoved(FootR, 1), int(p.footLock[0].on),
                                    p.footLock[0].weight, int(p.footLock[1].on), p.footLock[1].weight, p.yaw);
                    bandTravel[band] += p.loco.speed * Simulation::kStep;
                    bandTime[band] += Simulation::kStep;
                }
                const int st = int(p.state);
                if (t.have && st != t.state) {
                    t.fromState = t.state;
                    t.sinceChange = 0.0f;
                }
                const bool physical = p.state == Pedestrian::State::Ragdoll || p.state == Pedestrian::State::Seated ||
                                      p.state == Pedestrian::State::Carried || p.ragdoll != nullptr;
                if (t.have && !physical && st == t.state) {
                    const auto& db = p.drawBones();
                    const glm::quat inv = glm::inverse(db[Pelvis].rotation), invWas = glm::inverse(t.shown[Pelvis].rotation);
                    float worst = 0.0f;
                    int worstBone = 0;
                    for (int b = 1; b < BoneCount; ++b) {
                        const glm::quat a = invWas * t.shown[b].rotation, c = inv * db[size_t(b)].rotation;
                        const float d = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(a, c))));
                        if (d > worst)
                            worst = d, worstBone = b;
                    }
                    // The pelvis itself turning on the spot (a body spinning round in one step).
                    const float dp = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(db[Pelvis].rotation, t.shown[Pelvis].rotation))));
                    if (dp > worst)
                        worst = dp, worstBone = 0;
                    if (const char* tr = std::getenv("SNAP_TRACE"); tr && p.id == uint32_t(std::atoi(tr)))
                        std::printf("    trace %u at %.3f: worst %.2f bone %d act %d blend %.2f sit %.2f rise %.2f recover %.2f state %d\n", p.id, p.activityTime, worst, worstBone,
                                    int(p.activity), p.activityBlend, p.sitBlend, p.rising, p.recoverBlend, int(p.state));
                    ++drawnSamples;
                    const std::string key = (t.sinceChange < 0.6f ? std::to_string(t.fromState) + ">" : std::string()) + std::to_string(st);
                    drawnBigSnaps += worst > 0.6f ? 1 : 0;
                    if (worst > 0.3f) {
                        ++drawnSnaps;
                        ++snapsBy[key];
                    }
                    if (worst > worstBy[key] || (std::getenv("SNAP_ALL") && worst > 0.6f)) {
                        worstBy[key] = std::max(worstBy[key], worst);
                        if (std::getenv("SNAP_DEBUG") && worst > 0.3f)
                            std::printf("    snap %.2f: person %u state %s bone %d act %d t %.2f seat %.2f speed %.2f action %d\n", worst, p.id, key.c_str(), worstBone, int(p.activity), p.activityTime, p.seatHeight,
                                        p.loco.speed, int(p.orders.action));
                    }
                }
                t.sinceChange += Simulation::kStep;
                t.state = st;
                for (int b = 0; b < BoneCount; ++b)
                    t.shown[b] = p.drawBones()[size_t(b)];
                t.feet[0] = p.bones[FootL];
                t.feet[1] = p.bones[FootR];
                t.shownFeet[0] = p.drawBones()[FootL];
                t.shownFeet[1] = p.drawBones()[FootR];
                t.pelvis = p.bones[Pelvis];
                t.yaw = p.yaw;
                for (int b = 0; b < BoneCount; ++b)
                    t.bones[b] = p.bones[size_t(b)];
                t.have = true;
            }
        }
        const double ratio = travel > 0.0 ? slip / travel : 0.0;
        std::printf("    %d walking samples; planted foot moves %.3f m per metre walked; %d snaps over 17 deg in a step (worst %.2f: %s)\n",
                    samples, ratio, pops, worstPop, worstWho.c_str());
        if (std::getenv("GAIT_DEBUG")) {
            std::printf("    turning %.3f straight %.3f\n", turnSlip / std::max(turnTravel, 1e-6), straightSlip / std::max(straightTravel, 1e-6));
            for (int g = 0; g < int(motion::Gait::Count); ++g)
                if (gaitTravel[g] > 1.0)
                    std::printf("    gait %d: %.3f over %.0f m\n", g, gaitSlip[g] / gaitTravel[g], gaitTravel[g]);
        }
        const double shownRatio = travel > 0.0 ? shownSlip / travel : 0.0;
        std::printf("    as drawn: %.3f m per metre walked\n", shownRatio);
        check(ratio < 0.25, "the planted foot stays put (m slid per m walked)", ratio);
        check(shownRatio < 0.08, "as drawn, it's held where it landed (m slid per m walked)", shownRatio);
        check(pops <= poseSamples / 2000, "no bones snapping between steps", pops);
        std::printf("    as drawn, in every state: %d snaps over 17 deg in %d person-steps\n", drawnSnaps, drawnSamples);
        if (std::getenv("SNAP_DEBUG"))
            for (const auto& [key, n] : snapsBy)
                std::printf("      state %s: %d (worst %.0f deg)\n", key.c_str(), n, worstBy[key] * 57.3f);
        // 34 degrees in a sixtieth of a second is 2,000 a second: no arm or leg moves like that (a dance
        // or a laugh can pass 17, which is why the count above isn't held to a line). They came from jerks in
        // the captures (MotionClip.cpp mendLimbJerks), a chat's talk/listen swap, smokers' arms at each turn
        // and the kerb step under foot IK; about a dozen are left in these 20 s.
        std::printf("    %d over 34 deg\n", drawnBigSnaps);
        const char* bandName[3] = {"standing", "setting off or stopping", "walking"};
        for (int k = 0; k < 3; ++k)
            std::printf("    up close, %s: feet slid %.2f m in %.0f person-seconds (%.3f m/s, %.3f per metre walked)\n", bandName[k], bandSlip[k],
                        bandTime[k], bandSlip[k] / std::max(bandTime[k], 1e-6), bandSlip[k] / std::max(bandTravel[k], 1e-6));
        // As it was (REDLINE_OLD_SLOW_FEET=1): 0.051 m/s standing, 1.44 m per metre setting off or stopping; now 0.030 and 0.95.
        check(bandTime[0] < 30.0 || bandSlip[0] / bandTime[0] < 0.042, "standing people's feet stay put (m/s slid, up close)",
              bandSlip[0] / std::max(bandTime[0], 1e-6));
        check(bandTravel[1] < 3.0 || bandSlip[1] / bandTravel[1] < 1.2, "setting off and stopping, the feet don't glide (m slid per m)",
              bandSlip[1] / std::max(bandTravel[1], 1e-6));
        check(drawnBigSnaps <= drawnSamples / 4000, "nobody's arms or legs jump from one pose to another (snaps over 34 deg in a step)",
              drawnBigSnaps);
        // Two side by side keep their own steps (a group isn't marching): by chance about 1 in 10 is in step.
        const double together = pairs > 0 ? double(inStep) / pairs : 0.0;
        std::printf("    %d looks at people walking side by side: %.0f%% in step\n", pairs, 100.0 * together);
        check(pairs < 20 || together < 0.3, "people walking side by side don't march in step", together);
    }

    std::printf("The hour changes the mix:\n");
    int coffeeMorning = 0, beerMorning = 0, coffeeNight = 0, beerNight = 0, dogsSeen = 0;
    for (int part = 0; part < 2; ++part) {
        Simulation s2(world);
        s2.pedestrians().hour = part == 0 ? 8.0f : 23.5f;
        for (int k = 0; k < 6; ++k) {
            run(s2, 10.0f);
            const int c = count(s2, Activity::Coffee), b = count(s2, Activity::Beer) + count(s2, Activity::Smoke);
            (part == 0 ? coffeeMorning : coffeeNight) += c;
            (part == 0 ? beerMorning : beerNight) += b;
            dogsSeen = std::max(dogsSeen, s2.pedestrians().ambientStats().dogs);
        }
    }
    std::printf("    coffee: morning %d, night %d; beers and smokes: morning %d, night %d\n", coffeeMorning, coffeeNight,
                beerMorning, beerNight);
    check(coffeeMorning > coffeeNight, "more coffee in the morning", coffeeMorning - coffeeNight);
    check(beerNight > beerMorning, "more beers and smokes at night", beerNight - beerMorning);
    check(dogsSeen + best.dogs >= 1, "someone walking a dog", dogsSeen + best.dogs);

    std::printf("Population table:\n");
    {
        const PopulationTable built = builtInPopulation();
        PopulationTable back{};
        std::string report;
        const bool read = applyPopulation(writePopulation(built), back, &report);
        float worst = 0.0f;
        for (size_t d = 0; d < size_t(PopDistrict::Count); ++d)
            for (int r = 0; r < kPopRows; ++r) {
                const PopRow &a = built.rows[d][size_t(r)], &b = back.rows[d][size_t(r)];
                worst = std::max({worst, std::abs(a.people - b.people), std::abs(a.scenes - b.scenes), std::abs(a.stops - b.stops)});
                for (size_t k = 0; k < a.style.size(); ++k)
                    worst = std::max(worst, std::abs(a.style[k] - b.style[k]));
                for (size_t k = 0; k < a.scene.size(); ++k)
                    worst = std::max(worst, std::abs(a.scene[k] - b.scene[k]));
            }
        check(read && report.empty() && worst < 1e-4f, "the written table reads back the same (worst difference)", worst);
        PopulationTable edit = built;
        applyPopulation("[downtown]\n08 people=2.5\n10 office=9 # people kept from 08\n[nowhere]\n12 people=1\n[park]\n14 bogus=3\n", edit,
                        &report);
        const auto& dt = edit.rows[size_t(PopDistrict::Downtown)];
        check(dt[4].people == 2.5f && dt[5].people == 2.5f && dt[5].style[size_t(LookStyle::Office)] == 9.0f,
              "a row left short keeps the values above it", dt[5].people);
        check(report.find("nowhere") != std::string::npos && report.find("bogus") != std::string::npos,
              "unknown districts and keys are reported", double(report.size()));
        const float ten = built.at(PopDistrict::Downtown, 10.0f).people;
        const float mid = 0.5f * (built.rows[0][4].people + built.rows[0][5].people);
        check(std::abs(ten - mid) < 1e-4f && std::abs(built.at(PopDistrict::Downtown, 9.0f).people - built.rows[0][4].people) < 1e-4f,
              "each row holds the middle of its two hours: 10 AM is half the 8 and half the 10 o'clock rows", ten);

        int styles[int(LookStyle::Count)] = {};
        for (int i = 0; i < kCivilianLooks; ++i)
            ++styles[int(lookStyle(pedLooks()[size_t(i)]))];
        std::printf("    looks: %d office, %d casual, %d sporty, %d older\n", styles[0], styles[1], styles[2], styles[3]);
        check(styles[0] > 0 && styles[1] > 0 && styles[2] > 0 && styles[3] > 0, "every kind of look among the civilians",
              std::min({styles[0], styles[1], styles[2], styles[3]}));
        auto share = [&](PopDistrict d, float hour, LookStyle st) {
            int n = 0;
            const PopRow row = built.at(d, hour);
            for (uint64_t seed = 0; seed < 3000; ++seed)
                if (lookStyle(pedLooks()[size_t(pickLook(row, seed * 7919u + 13u, kCivilianLooks))]) == st)
                    ++n;
            return double(n) / 3000.0;
        };
        const double officeDowntown = share(PopDistrict::Downtown, 9.0f, LookStyle::Office);
        const double officeNeighbour = share(PopDistrict::Neighbour, 13.0f, LookStyle::Office);
        const double olderDowntown = share(PopDistrict::Downtown, 9.0f, LookStyle::Older);
        const double olderNeighbour = share(PopDistrict::Neighbour, 13.0f, LookStyle::Older);
        std::printf("    office looks: downtown 9 AM %.0f%%, neighbourhood 1 PM %.0f%%; older: %.0f%% vs %.0f%%\n",
                    officeDowntown * 100.0, officeNeighbour * 100.0, olderDowntown * 100.0, olderNeighbour * 100.0);
        check(officeDowntown > officeNeighbour * 1.5, "office workers downtown in the morning", officeDowntown);
        check(olderNeighbour > olderDowntown * 1.5, "older people in the neighbourhoods by day", olderNeighbour);

        // The same street at noon and at 3 AM.
        int people[2] = {};
        for (int k = 0; k < 2; ++k) {
            Simulation sp(world);
            sp.pedestrians().hour = k == 0 ? 12.5f : 3.0f;
            run(sp, 20.0f);
            people[k] = sp.pedestrians().stats().total;
        }
        const PopDistrict here = popDistrict(*world, glm::vec2(sim.player().feet().x, sim.player().feet().z));
        std::printf("    around the player (%s): %d people at noon, %d at 3 AM\n", popDistrictName(here), people[0], people[1]);
        check(people[1] * 2 < people[0], "the streets empty out at night", double(people[1]) / std::max(people[0], 1));
    }

    std::printf("Scenario points:\n");
    {
        const glm::vec3 me = sim.player().feet();
        const int cbx = world->blockX(me.x), cbz = world->blockZ(me.z);
        int kinds[int(PointKind::Count)] = {};
        int total = 0, offSidewalk = 0, inBuilding = 0;
        std::vector<ScenarioPoint> pts;
        for (int dz = -4; dz <= 4; ++dz)
            for (int dx = -4; dx <= 4; ++dx) {
                pts.clear();
                scenarioPointsForBlock(*world, cbx + dx, cbz + dz, pts);
                if (pts.empty())
                    continue;
                const BlockPlan b = world->planBlock(cbx + dx, cbz + dz);
                for (const ScenarioPoint& sp : pts) {
                    ++total;
                    ++kinds[int(sp.kind)];
                    if (sp.at.x < b.x0 + 0.1f || sp.at.x > b.x1 - 0.1f || sp.at.y < b.z0 + 0.1f || sp.at.y > b.z1 - 0.1f)
                        ++offSidewalk;
                    for (const Lot& lot : b.lots)
                        if (!lot.utility && sp.at.x > lot.x0 + 0.05f && sp.at.x < lot.x1 - 0.05f && sp.at.y > lot.z0 + 0.05f &&
                            sp.at.y < lot.z1 - 0.05f)
                            ++inBuilding;
                }
            }
        int kindsSeen = 0;
        std::string list;
        for (int k = 0; k < int(PointKind::Count); ++k)
            if (kinds[k]) {
                ++kindsSeen;
                list += std::string(" ") + pointInfo(PointKind(k)).name + " " + std::to_string(kinds[k]) + ",";
            }
        std::printf("    %d points on 81 blocks:%s\n", total, list.c_str());
        check(kindsSeen >= 6, "kinds of scenario point around the player", kindsSeen);
        check(offSidewalk == 0, "points on the block's sidewalk, not in the road", offSidewalk);
        check(inBuilding == 0, "no point inside a building", inBuilding);
        check(!pointOpen(PointKind::SmokeBreak, 23.0f, PopDistrict::Downtown) && pointOpen(PointKind::NightDoor, 23.0f, PopDistrict::Downtown) &&
                  !pointOpen(PointKind::NightDoor, 12.0f, PopDistrict::Downtown) && pointOpen(PointKind::NightDoor, 1.0f, PopDistrict::Midrise) &&
                  !pointOpen(PointKind::LampPost, 23.0f, PopDistrict::Downtown) && pointOpen(PointKind::LampPost, 23.0f, PopDistrict::Neighbour),
              "points keep their hours (smoke breaks by day, doorways and lamp posts at night)", 1);

        // People walking by stop at them.
        Simulation sv(world);
        sv.pedestrians().hour = 12.5f;
        int most = 0, seated = 0, placed = 0, checked = 0;
        for (int i = 0; i < 120 * 2; ++i) {
            run(sv, 0.5f);
            most = std::max(most, sv.pedestrians().peopleAtPoints());
            for (const auto& p : sv.pedestrians().people()) {
                if (!p->pointKey || p->toPoint || p->state != Pedestrian::State::Idle || p->scene)
                    continue;
                if (p->seatHeight > 0.05f && p->sitBlend >= 1.0f)
                    ++seated;
                // Where they stand: on the point they walked to.
                ++checked;
                if (glm::length(glm::vec2(p->position.x, p->position.z) - p->pointAt) < 0.6f)
                    ++placed;
            }
        }
        std::printf("    2 minutes at noon: %d stops on the way, up to %d people at points at once, %d/%d samples on the spot, %d seated samples\n",
                    sv.pedestrians().pointVisits(), most, placed, checked, seated);
        check(sv.pedestrians().pointVisits() >= 4, "passers-by stopped at scenario points", sv.pedestrians().pointVisits());
        check(most >= 2, "people at scenario points at once", most);
        check(checked > 0 && placed * 10 >= checked * 9, "they stand where the point is", checked ? double(placed) / checked : 0.0);
    }

    std::printf("Every kind of scene:\n");
    static const char* names[] = {"bench", "group", "loner", "worker", "argument", "busker", "park game", "grass", "window washer", "point"};
    // A park for the park scenes: the nearest Park block to the player.
    glm::vec3 park{0.0f};
    {
        const glm::vec3 me = sim.player().feet();
        const int bx = world->blockX(me.x), bz = world->blockZ(me.z);
        float bestD = 1e30f;
        for (int dz = -30; dz <= 30; ++dz)
            for (int dx = -30; dx <= 30; ++dx)
                if (world->blockKind(bx + dx, bz + dz) == BlockKind::Park) {
                    const float d = float(dx * dx + dz * dz);
                    if (d < bestD) {
                        bestD = d;
                        const BlockPlan b = world->planBlock(bx + dx, bz + dz);
                        park = {(b.x0 + b.x1) * 0.5f, 0.0f, (b.z0 + b.z1) * 0.5f};
                    }
                }
    }
    int made = 0;
    for (int k = 0; k < 10; ++k) {
        const bool inPark = k == 6 || k == 7;
        Simulation s3(world);
        if (inPark)
            s3.spawnPlayer(park + glm::vec3(0.0f, 2.0f, 0.0f), 0.0f);
        run(s3, 1.0f);
        const uint32_t id = s3.pedestrians().spawnSceneAt(*world, k, s3.player().feet());
        int members = 0;
        for (const auto& p : s3.pedestrians().people())
            if (p->scene == id && id)
                ++members;
        run(s3, 3.0f);
        int still = 0;
        for (const auto& p : s3.pedestrians().people())
            if (p->scene == id && id && p->state == Pedestrian::State::Idle && p->activity != Activity::None)
                ++still;
            else if (p->scene == id && id && std::getenv("AMBIENT_DEBUG"))
                std::printf("      member %u: state %d activity %d resident %u doing %d\n", p->id, int(p->state), int(p->activity), p->resident, int(p->doing));
        std::printf("    %-14s %s: %d people, %d at it 3 s later\n", names[k], id ? "set up" : "NOT SET UP", members, still);
        if (id && still > 0)
            ++made;
    }
    check(made == 10, "scene kinds set up and going", made);

    std::printf("Arguments:\n");
    {
        Simulation s4(world);
        s4.pedestrians().hour = 23.5f;
        run(s4, 1.0f);
        std::vector<uint32_t> fighters;
        // (Each argument boils over a third to a half of the time: twelve so at least one does.)
        for (int i = 0; i < 12; ++i)
            if (const uint32_t id = s4.pedestrians().spawnSceneAt(*world, 4, s4.player().feet() + glm::vec3(float(i % 6) * 20.0f, 0, i < 6 ? 0.0f : 24.0f)))
                for (const auto& p : s4.pedestrians().people())
                    if (p->scene == id)
                        fighters.push_back(p->id);
        int shoved = 0;
        for (int i = 0; i < 40 * 60; ++i) {
            s4.update(idle, Simulation::kStep);
            for (uint32_t id : fighters)
                if (const Pedestrian* p = s4.pedestrians().find(id); p && p->state == Pedestrian::State::Ragdoll) {
                    ++shoved;
                    fighters.erase(std::find(fighters.begin(), fighters.end(), id));
                    break;
                }
        }
        if (std::getenv("AMBIENT_DEBUG"))
            for (uint32_t id : fighters)
                if (const Pedestrian* p = s4.pedestrians().find(id))
                    std::printf("      fighter %u state %d scene %u resident %u activity %d\n", id, int(p->state), p->scene, p->resident, int(p->activity));
                else
                    std::printf("      fighter %u gone\n", id);
        std::printf("    %d of 12 arguments ended in a shove\n", shoved);
        check(shoved >= 1, "an argument turned into a shove", shoved);
    }

    std::printf("A body lying still, then walked into:\n");
    {
        // (The 12-29 playtest: everyone's bodies falling and colliding. A body lying still gives its ragdoll to newer
        // falls; when Teo or a car comes onto it, it's a body again, not something walked through.)
        Simulation s6(world);
        s6.pedestrians().hour = 12.5f;
        run(s6, 1.0f);
        const glm::vec3 me = s6.player().feet();
        const uint32_t id = s6.pedestrians().spawnStaff(me + glm::vec3(2.2f, 0.0f, 0.0f), 0.0f, 0);
        Pedestrian* body = s6.pedestrians().find(id);
        for (int shot = 0; body && !body->wounds.dead && shot < 6; ++shot)
            s6.pedestrians().wound(*body, redline::physics::Head, damage::Cause::Bullet, 3.0f, glm::vec3(0.0f, 0.0f, 30.0f),
                                   body->bones[redline::physics::Head].position);
        check(body && body->wounds.dead, "shot dead (for the still-body check)", body ? int(body->wounds.dead) : -1);
        run(s6, 10.0f);
        const Pedestrian* b = s6.pedestrians().find(id);
        const bool still = b && b->state == Pedestrian::State::Down && !(b->ragdoll && b->ragdoll->active());
        check(still, "a body lying still (its ragdoll freed)", b ? int(b->state) : -1);
        const glm::vec3 lay = b ? b->bones[redline::physics::Pelvis].position : glm::vec3(0.0f);
        // Teo a step and a half to its side, walking at it (right of a camera looking down -Z: toward +X).
        s6.player().teleport(glm::vec3(lay.x - 1.6f, me.y, lay.z), 0.0f);
        const glm::vec3 from = s6.player().feet();
        SimInput walk;
        walk.move = {1.0f, 0.0f};
        bool woke = false;
        for (int i = 0; i < 4 * 60; ++i) {
            s6.update(walk, Simulation::kStep);
            if (const Pedestrian* q = s6.pedestrians().find(id); q && q->state == Pedestrian::State::Ragdoll)
                woke = true;
        }
        const Pedestrian* q = s6.pedestrians().find(id);
        std::printf("    Teo walked %.2f m (%.2f %.2f), ", double(glm::length(s6.player().feet() - from)), double(s6.player().feet().x - from.x), double(s6.player().feet().z - from.z));
        std::printf("woken %d, body moved %.2f m, state %d\n", s6.pedestrians().stillBodiesWoken(),
                    q ? double(glm::length(q->bones[redline::physics::Pelvis].position - lay)) : -1.0, q ? int(q->state) : -1);
        check(woke && s6.pedestrians().stillBodiesWoken() >= 1, "walked into, it's a body again (ragdoll), not walked through", s6.pedestrians().stillBodiesWoken());
        check(!q || q->wounds.dead, "still dead after (doesn't get up)", q ? int(q->wounds.dead) : -1);
        if (!std::getenv("REDLINE_OLD_BODY_BUMPS") && !std::getenv("REDLINE_OLD_STILL_BODIES"))
            check(q && glm::length(q->bones[redline::physics::Pelvis].position - lay) > 0.25f,
                  "jogged into, his legs shove the body along (more than a nudge, m)",
                  q ? glm::length(q->bones[redline::physics::Pelvis].position - lay) : -1.0f);
    }

    std::printf("Teo walking, jogging and sprinting into someone standing:\n");
    {
        // (12-29 playtest: everyone falls and collides. A walk is a shoulder bump they catch themselves from;
        // flat out, they go down.)
        struct Way { const char* name; bool walk, sprint; };
        float lowest[3] = {9.0f, 9.0f, 9.0f};
        bool shoved[3] = {false, false, false}, up[3] = {false, false, false};
        const Way ways[3] = {{"walking", true, false}, {"jogging", false, false}, {"sprinting", false, true}};
        for (int w = 0; w < 3; ++w) {
            Simulation s7(world);
            s7.pedestrians().hour = 12.5f;
            run(s7, 1.0f);
            const glm::vec3 me = s7.player().feet();
            // (facing him, 5 m off toward +X; a civilian, not staff holding a post)
            const uint32_t id = s7.pedestrians().spawnStaff(me + glm::vec3(5.0f, 0.0f, 0.0f), -1.5708f, 0);
            if (Pedestrian* p = s7.pedestrians().find(id)) {
                p->stationed = false;
                p->state = Pedestrian::State::Idle;
            }
            run(s7, 0.5f);
            SimInput go;
            go.move = {1.0f, 0.0f};
            go.walk = ways[w].walk;
            go.sprint = ways[w].sprint;
            for (int i = 0; i < 5 * 60; ++i) {
                s7.update(go, Simulation::kStep);
                if (const Pedestrian* q = s7.pedestrians().find(id)) {
                    if (q->state == Pedestrian::State::Ragdoll)
                        shoved[w] = true;
                    lowest[w] = std::min(lowest[w], q->bones[redline::physics::Pelvis].position.y - me.y);
                }
            }
            for (int i = 0; i < 8 * 60; ++i)
                s7.update(SimInput{}, Simulation::kStep);
            if (const Pedestrian* q = s7.pedestrians().find(id))
                up[w] = q->state != Pedestrian::State::Ragdoll && q->state != Pedestrian::State::Down && q->state != Pedestrian::State::GettingUp;
            std::printf("    %s: shoved %d, hips down to %.2f m, back on their feet after %d\n", ways[w].name, int(shoved[w]),
                        double(lowest[w]), int(up[w]));
        }
        if (!std::getenv("REDLINE_OLD_BODY_BUMPS") && !std::getenv("REDLINE_OLD_STILL_BODIES")) {
            check(shoved[0] && lowest[0] > 0.55f, "walked into: a shoulder bump, they stay on their feet (lowest hips, m)", lowest[0]);
            check(shoved[1], "jogged into: they stagger (a body, not slid aside)", int(shoved[1]));
            check(shoved[2] && lowest[2] < 0.45f, "sprinted into: knocked off their feet (lowest hips, m)", lowest[2]);
            check(up[0] && up[2], "back on their feet after", int(up[0]) + int(up[2]));
        }
    }

    std::printf("A street gone to hell (bodies, the hurt, burning wrecks), with people about:\n");
    {
        // (12-29 playtest: in the street battle bystanders kept saying "Whose car is that?" and stopping to film.)
        Simulation s8(world);
        s8.pedestrians().hour = 12.5f;
        run(s8, 2.0f);
        const glm::vec3 me = s8.player().feet();
        for (int k : {0, 0, 1, 1, 2, 5, 0, 1, 2, 5, 0, 1}) // (a dozen groups: enough people that one or two either way don't decide it)
            s8.pedestrians().spawnSceneAt(*world, k, me);
        run(s8, 2.0f);
        using R = ShockReaction;
        const auto calm = [&] { int n = 0; for (Shock k : {Shock::CarFire, Shock::DeadBody, Shock::Injured, Shock::Crash})
                                    for (R r : {R::Film, R::Approach}) n += s8.pedestrians().shockReactions(k, r); return n; };
        // (Comment isn't counted as stopping: there what they say is frightened, "Oh my God" or "Somebody help them!",
        // checked below against the casual lines.)
        const auto away = [&] { int n = 0; for (Shock k : {Shock::CarFire, Shock::DeadBody, Shock::Injured, Shock::Crash})
                                    for (R r : {R::Flee, R::BackAway}) n += s8.pedestrians().shockReactions(k, r); return n; };
        const int calm0 = calm(), away0 = away();
        std::vector<std::string> said;
        for (int sec = 0; sec < 30; ++sec) {
            for (int k = 0; k < 3; ++k) {
                const glm::vec3 at = me + glm::vec3(6.0f * float(k) - 6.0f, 0.0f, 9.0f);
                s8.pedestrians().shock(Shock::CarFire, at + glm::vec3(0.0f, 0.0f, 3.0f), 9000u + uint32_t(k));
                s8.pedestrians().shock(k == 1 ? Shock::DeadBody : Shock::Injured, at, 9100u + uint32_t(k));
            }
            run(s8, 1.0f);
            for (const auto& b : s8.pedestrians().takeBarks())
                said.push_back(b.line);
        }
        int repeats = 0, casual = 0;
        for (size_t i = 0; i < said.size(); ++i) {
            for (size_t j = 0; j < i; ++j)
                if (said[j] == said[i]) { ++repeats; break; }
            for (const char* c : {"Whose car is that?", "That's gonna cost him.", "Oh man, you see that?", "Is he drunk?"})
                casual += said[i] == c;
        }
        const int calmN = calm() - calm0, awayN = away() - away0;
        if (std::getenv("HELL_DEBUG"))
            for (Shock k : {Shock::CarFire, Shock::DeadBody, Shock::Injured, Shock::Crash})
                for (R r : {R::Comment, R::Film, R::Approach, R::Flee, R::BackAway, R::Watch})
                    std::printf("      shock %d reaction %d: %d\n", int(k), int(r), s8.pedestrians().shockReactions(k, r));
        std::printf("    %d stopped to film or go over; %d got away or stood back; %d lines said, %d repeated, %d casual\n",
                    calmN, awayN, int(said.size()), repeats, casual);
        if (!std::getenv("REDLINE_OLD_CROWD_TALK")) {
            check(awayN > 4 * calmN, "in a street gone to hell, people get away or stand back (more than four times those who stop to film or go over)", awayN);
            check(repeats == 0, "nobody says the same words twice in half a minute", repeats);
            check(casual == 0, "no casual remarks among the bodies and fires", casual);
        }
    }

    std::printf("A shot fired near the benches and groups:\n");
    {
        Simulation s5(world);
        s5.pedestrians().hour = 12.5f;
        run(s5, 2.0f);
        for (int k : {0, 0, 1, 1, 2, 5})
            s5.pedestrians().spawnSceneAt(*world, k, s5.player().feet());
        run(s5, 2.0f);
        const glm::vec3 me = s5.player().feet();
        int busyNear = 0, sittingNear = 0;
        std::vector<uint32_t> near;
        for (const auto& p : s5.pedestrians().people())
            if (glm::length(p->position - me) < 35.0f && p->activity != Activity::None && p->state == Pedestrian::State::Idle) {
                ++busyNear;
                sittingNear += p->seatHeight >= 0.0f ? 1 : 0;
                near.push_back(p->id);
            }
        SimInput draw;
        draw.combat.select = int(sandbox::combat::WeaponId::Pistol);
        s5.update(draw, Simulation::kStep);
        run(s5, 1.0f);
        SimInput fire;
        fire.combat.aim = true;
        fire.combat.fire = true;
        fire.combat.firePressed = true;
        fire.combat.cameraPos = s5.player().focus() + glm::vec3(0.0f, 0.3f, 0.0f);
        fire.combat.cameraDir = glm::normalize(glm::vec3(std::sin(s5.player().yaw()), 0.6f, std::cos(s5.player().yaw())));
        for (int i = 0; i < 21; ++i)
            s5.update(fire, Simulation::kStep);
        run(s5, 3.0f);
        int stopped = 0, stillSitting = 0;
        for (uint32_t id : near)
            if (const Pedestrian* p = s5.pedestrians().find(id)) {
                if (p->state != Pedestrian::State::Idle || p->activity == Activity::None)
                    ++stopped;
                if (p->seatHeight >= 0.0f && p->state != Pedestrian::State::Idle)
                    ++stillSitting;
            }
        std::printf("    %d busy within 35 m (%d sitting); 3 s after the shot %d stopped, %d things dropped\n", busyNear,
                    sittingNear, stopped, int(s5.pedestrians().dropped().size()));
        check(busyNear >= 3, "people busy near the player before the shot", busyNear);
        check(stopped >= std::max(2, busyNear * 2 / 3), "they stopped what they were doing", stopped);
        check(stillSitting == 0, "nobody running while still seated", stillSitting);
        check(!s5.pedestrians().dropped().empty(), "things dropped in the panic", double(s5.pedestrians().dropped().size()));
    }

    std::printf("Shocking events:\n");
    {
        Simulation sk(world);
        sk.pedestrians().hour = 12.5f;
        run(sk, 3.0f);
        PedestrianSystem& peds = sk.pedestrians();
        const glm::vec3 me = sk.player().feet();
        const uint32_t a = peds.shock(Shock::Crash, me + glm::vec3(1.0f, 0.0f, 0.0f));
        const uint32_t b = peds.shock(Shock::Crash, me + glm::vec3(2.5f, 0.0f, 0.0f));
        const uint32_t c = peds.shock(Shock::Crash, me + glm::vec3(30.0f, 0.0f, 0.0f));
        check(a == b && a != c, "a second crash on the same spot is the same event; one 30 m off is another", double(peds.shocks().size()));
        auto counts = [&](int* out) {
            for (int r = 0; r < int(ShockReaction::Count); ++r)
                out[r] = peds.shockReactions(ShockReaction(r));
        };
        auto describe = [&](const int* from, int& reacted, int& kinds) {
            std::string list;
            reacted = kinds = 0;
            for (int r = 1; r < int(ShockReaction::Count); ++r) {
                const int n = peds.shockReactions(ShockReaction(r)) - from[r];
                reacted += n;
                if (n > 0) {
                    ++kinds;
                    list += std::string(" ") + shockReactionName(ShockReaction(r)) + " " + std::to_string(n) + ",";
                }
            }
            return list;
        };
        int before[int(ShockReaction::Count)];
        counts(before);
        int barks = 0;
        for (int i = 0; i < 6 * 60; ++i) {
            sk.update(SimInput{}, Simulation::kStep);
            barks += int(peds.takeBarks().size());
        }
        int reacted = 0, kinds = 0;
        std::string list = describe(before, reacted, kinds);
        std::printf("    two crashes: %d reactions:%s %d remarks\n", reacted, list.c_str(), barks);
        check(reacted >= 8, "people reacted to the crashes", reacted);
        check(kinds >= 4, "in different ways", kinds);
        check(barks >= 1, "someone said something", barks);
        run(sk, 10.0f); // the crashes are old news

        // Someone hurt a few steps ahead of a passer-by on the sidewalk (tried at a few
        // places until someone walks over), 15 s each.
        counts(before);
        std::map<uint32_t, float> closest; // people walking over: how close they got
        glm::vec3 hurtAt = me;
        std::vector<uint32_t> tried;
        for (int attempt = 0; attempt < 6; ++attempt) {
            const Pedestrian* walker = nullptr;
            for (const auto& p : peds.people())
                if (p->state == Pedestrian::State::Walking && !p->follow && p->role == Pedestrian::Role::Civilian &&
                    std::find(tried.begin(), tried.end(), p->id) == tried.end() &&
                    (!walker || glm::length(p->position - me) < glm::length(walker->position - me)))
                    walker = p.get();
            if (!walker)
                break;
            tried.push_back(walker->id);
            hurtAt = walker->position + glm::vec3(std::sin(walker->yaw), 0.0f, std::cos(walker->yaw)) * 6.0f;
            const uint32_t source = 0x12345u + uint32_t(attempt);
            uint32_t hurtId = 0;
            for (int i = 0; i < 15 * 60; ++i) {
                if (i % 30 == 0)
                    hurtId = peds.shock(Shock::Injured, hurtAt, source);
                sk.update(SimInput{}, Simulation::kStep);
                for (const auto& p : peds.people())
                    if (p->pointKey == (0x80000000u | hurtId)) {
                        const float d = glm::length(glm::vec2(p->position.x - hurtAt.x, p->position.z - hurtAt.z));
                        auto it = closest.find(p->id);
                        closest[p->id] = it == closest.end() ? d : std::min(it->second, d);
                    }
            }
            // One site can have a single passer-by: keep going (up to six sites)
            // until someone walked over and at least two people stopped.
            const int stoppedSoFar = peds.shockReactions(ShockReaction::Watch) - before[int(ShockReaction::Watch)] +
                                     peds.shockReactions(ShockReaction::Film) - before[int(ShockReaction::Film)] +
                                     peds.shockReactions(ShockReaction::Approach) - before[int(ShockReaction::Approach)];
            if (!closest.empty() && stoppedSoFar >= 2)
                break;
        }
        list = describe(before, reacted, kinds);
        const int stopped = peds.shockReactions(ShockReaction::Watch) - before[int(ShockReaction::Watch)] +
                            peds.shockReactions(ShockReaction::Film) - before[int(ShockReaction::Film)] +
                            peds.shockReactions(ShockReaction::Approach) - before[int(ShockReaction::Approach)];
        int arrived = 0;
        for (const auto& [id, d] : closest)
            arrived += d < 2.3f ? 1 : 0;
        std::printf("    someone hurt: %d reactions:%s %d walked over, %d got there\n", reacted, list.c_str(), int(closest.size()), arrived);
        check(stopped >= 2, "people stopped to look, filmed or came over", stopped);
        check(arrived >= 1, "someone walked over to the one hurt", arrived);
    }

    std::printf("Greeting and needling:\n");
    {
        Simulation sg(world);
        sg.pedestrians().hour = 12.5f;
        run(sg, 3.0f);
        auto standFacing = [&](const Pedestrian& p) {
            const glm::vec2 fwd{std::sin(p.yaw), std::cos(p.yaw)};
            const glm::vec3 at = p.position + glm::vec3(fwd.x, 0.0f, fwd.y) * 1.6f;
            sg.spawnPlayer(at + glm::vec3(0.0f, 0.05f, 0.0f), std::atan2(p.position.x - at.x, p.position.z - at.z));
        };
        auto findOne = [&](auto pred) -> Pedestrian* {
            const glm::vec3 me = sg.player().feet();
            Pedestrian* best = nullptr;
            float bd = 1e30f;
            for (const auto& p : sg.pedestrians().people()) {
                if (p->role != Pedestrian::Role::Civilian || p->stationed || p->scene || p->follow || p->seatHeight >= 0.0f ||
                    p->state != Pedestrian::State::Walking || !pred(*p))
                    continue;
                const float d = glm::length(p->position - me);
                if (d < bd) {
                    bd = d;
                    best = p.get();
                }
            }
            return best;
        };
        using O = PedestrianSystem::Exchange::Outcome;
        // Hello.
        if (Pedestrian* p = findOne([&](const Pedestrian& q) { return q.playerMood == 0.0f; })) {
            standFacing(*p);
            const auto e = sg.playerSpeaks(false);
            std::printf("    Teo: \"%s\"  them: \"%s\"\n", e.said.c_str(), e.reply.c_str());
            check(e.who == p->id && !e.reply.empty() && e.outcome != O::Cold && e.outcome != O::SquaresUp,
                  "a greeting gets an answer", double(int(e.outcome)));
        } else {
            check(false, "someone to greet", 0);
        }
        // A hothead, needled twice.
        if (Pedestrian* p = findOne([&](const Pedestrian& q) {
                return !pedLooks()[size_t(q.look)].older && sg.fight().temper(q) == fight::Temper::Hothead;
            })) {
            const uint32_t id = p->id;
            standFacing(*p);
            const auto e1 = sg.playerSpeaks(true);
            run(sg, 1.0f);
            if (Pedestrian* q = sg.pedestrians().find(id))
                standFacing(*q);
            const auto e2 = sg.playerSpeaks(true);
            run(sg, 1.5f);
            const Pedestrian* q = sg.pedestrians().find(id);
            std::printf("    needled twice: \"%s\" -> \"%s\", then \"%s\" -> \"%s\" (state %d)\n", e1.said.c_str(), e1.reply.c_str(),
                        e2.said.c_str(), e2.reply.c_str(), q ? int(q->state) : -1);
            check(e1.outcome == O::InsultedBack && e2.outcome == O::SquaresUp, "a hothead needled twice squares up",
                  double(int(e2.outcome)));
            check(q && q->state == Pedestrian::State::Fighting, "and the fight starts", q ? double(int(q->state)) : -1.0);
        } else {
            check(false, "a hothead to needle", 0);
        }
        // Someone timid walks off.
        // (Whoever is nearest in front answers: on a busy sidewalk that can be someone else walking
        // between, so try a few timid people until it's them who answers.)
        std::vector<uint32_t> tried;
        bool needled = false;
        for (int attempt = 0; attempt < 6 && !needled; ++attempt) {
            Pedestrian* p = findOne([&](const Pedestrian& q) {
                return !pedLooks()[size_t(q.look)].older && sg.fight().temper(q) == fight::Temper::Coward &&
                       std::find(tried.begin(), tried.end(), q.id) == tried.end();
            });
            if (!p)
                break;
            tried.push_back(p->id);
            standFacing(*p);
            const auto e = sg.playerSpeaks(true);
            if (e.who != p->id)
                continue;
            needled = true;
            std::printf("    a timid one: \"%s\"\n", e.reply.c_str());
            check(e.outcome == O::BackedOff && p->playerMood < 0.0f, "someone timid backs off (and remembers)", p->playerMood);
        }
        if (!needled)
            check(false, "someone timid to needle", double(tried.size()));
    }

    std::printf(g_failures ? "%d check(s) FAILED\n" : "All ambient checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
