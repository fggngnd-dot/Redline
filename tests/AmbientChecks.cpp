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
//   * the cost per game second stays small.
//
// Run RedlineAmbientChecks; it returns non-zero if any check failed.

#include "Simulation.h"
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
            BoneTransform feet[2], pelvis, bones[BoneCount];
            float yaw = 0.0f;
            bool have = false;
        };
        std::map<uint32_t, Track> tracks;
        double slip = 0.0, travel = 0.0, turnSlip = 0, turnTravel = 0, straightSlip = 0, straightTravel = 0;
        double gaitSlip[int(motion::Gait::Count)] = {}, gaitTravel[int(motion::Gait::Count)] = {};
        int samples = 0, pops = 0, poseSamples = 0;
        float worstPop = 0.0f;
        std::string worstWho;
        for (int i = 0; i < 20 * 60; ++i) {
            sim.update(idle, Simulation::kStep);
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
                t.feet[0] = p.bones[FootL];
                t.feet[1] = p.bones[FootR];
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
        check(ratio < 0.25, "the planted foot stays put (m slid per m walked)", ratio);
        check(pops <= poseSamples / 2000, "no bones snapping between steps", pops);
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

    std::printf("Every kind of scene:\n");
    static const char* names[] = {"bench", "group", "loner", "worker", "argument", "busker", "park game", "grass", "window washer"};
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
    for (int k = 0; k < 9; ++k) {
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
        std::printf("    %-14s %s: %d people, %d at it 3 s later\n", names[k], id ? "set up" : "NOT SET UP", members, still);
        if (id && still > 0)
            ++made;
    }
    check(made == 9, "scene kinds set up and going", made);

    std::printf("Arguments:\n");
    {
        Simulation s4(world);
        s4.pedestrians().hour = 23.5f;
        run(s4, 1.0f);
        std::vector<uint32_t> fighters;
        for (int i = 0; i < 6; ++i)
            if (const uint32_t id = s4.pedestrians().spawnSceneAt(*world, 4, s4.player().feet() + glm::vec3(float(i) * 20.0f, 0, 0)))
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
        std::printf("    %d of 6 arguments ended in a shove\n", shoved);
        check(shoved >= 1, "an argument turned into a shove", shoved);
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

    std::printf(g_failures ? "%d check(s) FAILED\n" : "All ambient checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
