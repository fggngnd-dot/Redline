// Headless traffic and pedestrian checks on the real island (no window):
// the game's own simulation, run downtown in Shy Town for a couple of
// minutes of game time.
//
//   * traffic fills the streets around the player, physics cars near and
//     "ghost" cars further out, and keeps moving;
//   * nobody runs a red light, and cars do stop at them;
//   * cars stay on the road (none lost or flipped) and crashes are rare;
//   * people walk the sidewalks, wait at crossings and cross;
//   * a pistol drawn and fired downtown makes people run (and panic
//     spreads), and witnesses call the police;
//   * a car driven into someone knocks them down.
//
// Run RedlineTrafficChecks; it prints what happened and returns non-zero if
// any check failed.

#include <algorithm>
#include "Simulation.h"
#include "CarPacks.h"

#include <set>
#include "World.h"

#include <redline/Log.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <memory>
#include <string>

using namespace sandbox;
using redline::physics::Head;
using redline::physics::Pelvis;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);

    std::printf("Squeezing past a jam:\n");
    {
        // A car 4.6 m long and 1.9 m wide heading +z.
        const glm::vec2 pos{0.0f, 0.0f}, fwd{0.0f, 1.0f};
        TrafficObstacle car;
        car.halfLength = 2.3f;
        car.halfWidth = 0.95f;
        car.forward = fwd;
        car.position = {0.0f, 10.0f};
        check(closeInFront(pos, fwd, 2.3f, 0.95f, car), "a car 5 m off the nose: ease through at a walk", 1);
        car.position = {0.0f, 20.0f};
        check(!closeInFront(pos, fwd, 2.3f, 0.95f, car), "one 15 m off: no need yet", 0);
        car.position = {0.0f, -8.0f};
        check(!closeInFront(pos, fwd, 2.3f, 0.95f, car), "one behind: none", 0);
        car.position = {3.4f, 8.0f};
        check(!closeInFront(pos, fwd, 2.3f, 0.95f, car), "one in the next lane: none", 0);
        car.forward = {1.0f, 0.0f}; // across the road, nose to the kerb
        car.position = {2.6f, 8.0f};
        check(closeInFront(pos, fwd, 2.3f, 0.95f, car), "one sideways, its tail across my lane: ease", 1);
    }

    std::printf("Traffic and people downtown, 120 s of game time:\n");
    SimInput idle;
    int maxPhysics = 0, maxGhosts = 0, maxPeople = 0, maxStoppedAtLights = 0, maxCrossing = 0, maxWaiting = 0;
    double movingSpeedSum = 0.0;
    long movingSamples = 0;
    int flipped = 0, offRoad = 0;
    int driverChecks = 0, noDriver = 0, outOfSeat = 0, maxSeated = 0, passengers = 0;
    std::set<uint32_t> carsWithDrivers;
    const auto t0 = std::chrono::steady_clock::now();
    const int steps = 120 * 60;
    for (int i = 0; i < steps; ++i) {
        sim.update(idle, Simulation::kStep);
        const TrafficStats ts = sim.traffic().stats();
        const PedestrianStats ps = sim.pedestrians().stats();
        maxPhysics = std::max(maxPhysics, ts.physics);
        maxGhosts = std::max(maxGhosts, ts.ghosts);
        maxPeople = std::max(maxPeople, ps.total);
        maxCrossing = std::max(maxCrossing, ps.crossing);
        maxWaiting = std::max(maxWaiting, ps.waiting);
        if (i > 600)
            maxStoppedAtLights = std::max(maxStoppedAtLights, ts.stoppedAtLights);
        maxSeated = std::max(maxSeated, ps.seated);
        if (i % 60 == 0 && i > 120) {
            // Someone at the wheel of every traffic car near the player, sitting in the seat.
            const glm::vec3 me = sim.player().feet();
            for (const auto& a : sim.traffic().agents()) {
                const Car* car = a->car;
                if (!car || !car->driven || glm::length(car->current.position - me) > sim.occupants().range - 5.0f)
                    continue;
                ++driverChecks;
                const Pedestrian* driver = nullptr;
                for (const auto& p : sim.pedestrians().people())
                    if (p->seatedIn == car->id) {
                        if (p->seat == 0)
                            driver = p.get();
                        else
                            ++passengers;
                    }
                if (!driver) {
                    ++noDriver;
                    continue;
                }
                carsWithDrivers.insert(car->id);
                const glm::vec3 seat = car->current.position + car->current.rotation * sim.carModels()[size_t(car->model)].seats[0];
                const float off = glm::length(driver->bones[Pelvis].position - seat);
                const float headUp = glm::dot(driver->bones[Head].position - driver->bones[Pelvis].position,
                                              car->current.rotation * glm::vec3(0, 1, 0));
                if (off > 0.25f || headUp < 0.45f || headUp > 0.95f) {
                    ++outOfSeat;
                    std::printf("    driver of car %u out of the seat: hips %.2f m off, head %.2f m up\n", car->id, double(off),
                                double(headUp));
                }
            }
        }
        if (i % 60 == 0) {
            for (const auto& a : sim.traffic().agents()) {
                if (a->speed > 1.0f) {
                    movingSpeedSum += a->speed;
                    ++movingSamples;
                }
                if (a->car && (a->car->current.rotation * glm::vec3(0, 1, 0)).y < 0.5f)
                    ++flipped;
                // On a sidewalk (inside a block, not on a road strip)?
                const float pitch = world->pitch(), rw = world->roadWidth();
                const glm::vec2 rel = glm::vec2(a->position.x, a->position.z) - world->origin();
                const float fx = rel.x - std::floor(rel.x / pitch) * pitch, fz = rel.y - std::floor(rel.y / pitch) * pitch;
                if (fx > rw + 0.5f && fz > rw + 0.5f) {
                    ++offRoad;
                    std::printf("    off the road: agent %u (%s) at %.1f %.1f, heading %d s %.1f lost %.1f mode %d\n", a->id,
                                a->car ? "physics" : "ghost", double(a->position.x), double(a->position.z), int(a->heading),
                                double(a->s), double(a->lostTime), int(a->mode));
                }
            }
        }
        if (i % 1200 == 0)
            std::printf("    t=%3ds: %d physics cars, %d ghosts, %d at red lights, %d crashes | %d people: %d walking, "
                        "%d waiting, %d crossing\n",
                        i / 60, ts.physics, ts.ghosts, ts.stoppedAtLights, ts.crashes, ps.total, ps.walking, ps.waiting,
                        ps.crossing);
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const TrafficStats ts = sim.traffic().stats();
    check(maxPhysics >= 6, "physics traffic cars near the player", maxPhysics);
    check(maxGhosts >= 15, "ghost cars further out", maxGhosts);
    check(movingSamples > 0 && movingSpeedSum / double(movingSamples) > 5.0, "moving traffic's average speed (m/s)",
          movingSamples ? movingSpeedSum / double(movingSamples) : 0.0);
    check(maxStoppedAtLights >= 2, "cars waiting at red lights", maxStoppedAtLights);
    check(ts.redLightRuns == 0, "red lights run", ts.redLightRuns);
    check(flipped == 0, "traffic cars on their roofs", flipped);
    check(offRoad == 0, "traffic cars seen on a sidewalk (checked once a second)", offRoad);
    check(ts.crashes <= 6, "fender-benders in two minutes", ts.crashes);
    int lost = 0;
    for (const auto& a : sim.traffic().agents())
        if (a->mode == TrafficAgent::Mode::Abandoned)
            ++lost;
    check(lost <= 2, "traffic cars that lost their way", lost);
    std::printf("    people in the traffic: up to %d seated; %d driver checks in %zu cars, %d passengers seen\n", maxSeated, driverChecks,
                carsWithDrivers.size(), passengers);
    check(driverChecks >= 30 && noDriver == 0, "every traffic car near the player has a driver at the wheel (cars without)", noDriver);
    check(outOfSeat == 0, "drivers sit in the driver's seat (hips on it, head up under the roof)", outOfSeat);
    {
        double people = 0.0;
        for (uint32_t id = 1; id <= 2000; ++id) {
            const uint32_t t = Occupants::whoRides(id, 4);
            for (int s = 0; s < 4; ++s)
                people += (t >> s) & 1u;
        }
        check(people / 2000.0 > 1.35 && people / 2000.0 < 1.7, "people per car (US traffic ~1.5)", people / 2000.0);
    }
    check(maxSeated <= 40, "people sitting in cars stay within the drawing budget", maxSeated);
    check(maxPeople >= 40, "people on the sidewalks downtown", maxPeople);
    check(maxWaiting >= 1, "people waiting to cross", maxWaiting);
    check(maxCrossing >= 1, "people crossing at crosswalks", maxCrossing);
    int belowGround = 0;
    for (const auto& p : sim.pedestrians().people())
        if (p->position.y < -0.5f && p->state != Pedestrian::State::Seated) // (someone in a low car sits with their feet below the kerb)
            ++belowGround;
    check(belowGround == 0, "people under the street", belowGround);
    check(seconds / 120.0 < 0.5, "simulation cost: seconds per game second", seconds / 120.0);

    std::printf("A pistol drawn and fired downtown:\n");
    const glm::vec3 me = sim.player().feet();
    int near = 0;
    for (const auto& p : sim.pedestrians().people())
        if (glm::length(p->position - me) < 30.0f)
            ++near;
    SimInput draw;
    draw.combat.select = int(sandbox::combat::WeaponId::Pistol);
    sim.update(draw, Simulation::kStep);
    for (int i = 0; i < 60; ++i)
        sim.update(idle, Simulation::kStep);
    SimInput fire;
    fire.combat.aim = true;
    fire.combat.fire = true;
    fire.combat.firePressed = true;
    fire.combat.cameraPos = sim.player().focus() + glm::vec3(0.0f, 0.3f, 0.0f);
    fire.combat.cameraDir = glm::normalize(glm::vec3(std::sin(sim.player().yaw()), 0.6f, std::cos(sim.player().yaw())));
    for (int i = 0; i < 20; ++i) // raise it first: the shot goes off once the gun is up
        sim.update(SimInput{fire}, Simulation::kStep);
    sim.update(fire, Simulation::kStep);
    int scared = 0, fleeing = 0;
    for (int i = 0; i < 180; ++i)
        sim.update(idle, Simulation::kStep);
    for (const auto& p : sim.pedestrians().people()) {
        using S = Pedestrian::State;
        if (p->state == S::Fleeing || p->state == S::Cowering || p->state == S::HandsUp)
            ++scared;
        if (p->state == S::Fleeing)
            ++fleeing;
    }
    std::printf("    %d people within 30 m when the gun came out; 3 s after the shot %d are scared (%d running)\n", near,
                scared, fleeing);
    check(scared >= std::max(3, near / 2), "people fleeing, cowering or with hands up", scared);
    SimInput holster;
    holster.combat.select = int(sandbox::combat::WeaponId::Fists);
    sim.update(holster, Simulation::kStep);
    int calls = 0;
    for (int i = 0; i < 45 * 60; ++i) {
        sim.update(idle, Simulation::kStep);
        for (const PoliceCall& c : sim.takePoliceCalls()) {
            ++calls;
            std::printf("    t=+%.0fs: police called about %s (%d caller%s)\n", double(i) / 60.0, c.what.c_str(), c.callers,
                        c.callers == 1 ? "" : "s");
        }
    }
    check(calls >= 1, "witnesses called the police", calls);

    std::printf("A car driven into someone standing still:\n");
    // Someone standing still, with a clear run-up for a car (no post, tree or parked car in the way).
    auto clearRun = [&](const glm::vec3& at, const glm::vec2& dir) {
        const glm::vec3 d(dir.x, 0.0f, dir.y), side(-dir.y, 0.0f, dir.x);
        // All the way up to them (a prop right next to someone idling, like a
        // payphone or a city trash can, stopped the car a metre short), and as
        // wide as the car.
        for (float lateral : {-1.1f, -0.55f, 0.0f, 0.55f, 1.1f})
            for (float h : {0.1f, 0.4f, 1.0f}) { // (0.1: no kerb to climb on the way)
                const glm::vec3 from = at - d * 11.5f + side * lateral + glm::vec3(0, h, 0);
                if (sim.physics().castRay(from, from + d * (11.5f - 0.45f), false).hit)
                    return false;
            }
        const glm::vec3 start = at - d * 9.0f;
        return sim.physics().castRay(start + glm::vec3(0, 2, 0), start - glm::vec3(0, 2, 0)).hit;
    };
    // Someone idling or on the phone first: a person waiting at a crossing
    // walks off when the light changes and the car misses them. Up to five
    // tries, each somewhere else: the car can stall against something the
    // rays don't see, or a crash nearby sends the person running before the
    // car gets to them (right, but not what's being checked here).
    bool knocked = false, tried = false;
    std::vector<uint32_t> skip;
    std::vector<glm::vec3> triedAt;
    for (int attempt = 0; attempt < 5 && !knocked; ++attempt) {
        const Pedestrian* victim = nullptr;
        float runYaw = 0.0f;
        for (int pass = 0; pass < 3 && !victim; ++pass)
            for (const auto& p : sim.pedestrians().people()) {
                using S = Pedestrian::State;
                if (victim)
                    break;
                // (Not someone sitting on a bench: there's street furniture in front of them.)
                bool free = p->seatHeight < 0.0f && std::find(skip.begin(), skip.end(), p->id) == skip.end();
                for (const glm::vec3& t : triedAt) // somewhere else than last time
                    free = free && glm::length(p->position - t) > 8.0f;
                // Idle first; then someone on the phone to the police (they walk off
                // when the call ends); then someone waiting at a crossing.
                const bool still = free && (pass == 0 ? p->state == S::Idle
                                            : pass == 1 ? p->state == S::CallingPolice
                                                        : p->state == S::WaitingToCross);
                if (!still || glm::length(p->position - sim.player().feet()) > 90.0f)
                    continue;
                for (int k = 0; k < 4 && !victim; ++k) {
                    const float yaw = float(k) * 1.5707963f; // 0 = +Z
                    if (clearRun(p->position, {std::sin(yaw), std::cos(yaw)})) {
                        victim = p.get();
                        runYaw = yaw;
                    }
                }
            }
        if (!victim)
            break;
        tried = true;
        const glm::vec3 at = victim->position;
        const uint32_t id = victim->id;
        skip.push_back(id);
        triedAt.push_back(at);
        if (attempt > 0)
            std::printf("    (the car didn't get them; another try somewhere else)\n");
        sim.spawnPlayerInCar(0, at - glm::vec3(std::sin(runYaw), 0.0f, std::cos(runYaw)) * 9.0f, runYaw);
        SimInput drive;
        drive.drive.throttle = 1.0f;
        for (int i = 0; i < 420 && !knocked; ++i) {
            sim.update(drive, Simulation::kStep);
            if (i % 20 == 0 && sim.playerCar()) {
                const glm::vec3 c = sim.playerCar()->current.position;
                for (const auto& p : sim.pedestrians().people())
                    if (p->id == id)
                        std::printf("    car at %.1f %.1f %.1f, person at %.1f %.1f %.1f (state %d)\n", c.x, c.y, c.z,
                                    p->position.x, p->position.y, p->position.z, int(p->state));
            }
            for (const auto& p : sim.pedestrians().people())
                if (p->id == id && (p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Down))
                    knocked = true;
        }
    }
    if (!tried)
        std::printf("    (nobody standing still with a clear run-up nearby: skipped)\n");
    else
        check(knocked, "the person was knocked down (ragdoll)", knocked ? 1.0 : 0.0);

    std::printf("Someone on the sidewalk shot with the pistol:\n");
    {
        if (sim.playerCar()) {
            SimInput out;
            out.enterExit = true;
            sim.update(out, Simulation::kStep);
            for (int i = 0; i < 120; ++i)
                sim.update(idle, Simulation::kStep);
        }
        // Out of a moving car you tumble: wait until the player is back on their feet.
        for (int i = 0; i < 600 && sim.player().state() != Player::State::OnFoot; ++i)
            sim.update(idle, Simulation::kStep);
        SimInput draw2;
        draw2.combat.select = int(sandbox::combat::WeaponId::Pistol);
        sim.update(draw2, Simulation::kStep);
        for (int i = 0; i < 40; ++i)
            sim.update(idle, Simulation::kStep);
        sim.combat().takeShots();
        sim.combat().takeImpacts();
        // Someone on their feet; the player is put 7 m from them on a clear line.
        const glm::vec3 me = sim.player().feet();
        uint32_t targetId = 0;
        glm::vec3 eye(0.0f);
        // Someone standing first (a runner is out of the clear line a moment later), anyone after.
        for (int pass = 0; pass < 2 && !targetId; ++pass) {
        int tried = 0;
        for (const auto& p : sim.pedestrians().people()) {
            using S = Pedestrian::State;
            if (p->state == S::Ragdoll || p->state == S::Down || p->state == S::GettingUp)
                continue;
            if (p->riding || (pass == 0 && (p->state == S::Fleeing || p->state == S::Responding)))
                continue; // on a truck's step; running off or on a job (only if there's no one else)
            if (p->seatHeight >= 0.0f)
                continue; // on a bench: its back and arms are in the way
            if (glm::length(p->position - me) > 60.0f || tried >= 12)
                continue;
            ++tried;
            const glm::vec3 chest = p->bones[redline::physics::Chest].position;
            bool placed = false;
            for (float turn : {0.0f, 1.57f, -1.57f, 3.14f}) {
                const glm::vec3 back(std::sin(p->yaw + turn), 0.0f, std::cos(p->yaw + turn));
                const glm::vec3 stand = p->position + back * 7.0f;
                const glm::vec3 from = stand + glm::vec3(0.0f, 1.5f, 0.0f);
                if (sim.physics().castRay(from, chest, false).hit ||
                    sim.physics().castRay(from + glm::vec3(0.0f, -0.3f, 0.0f), chest, false).hit ||
                    sim.physics().castRay(stand + glm::vec3(0.0f, 2.0f, 0.0f), stand - glm::vec3(0.0f, 0.5f, 0.0f), false).point.y >
                        p->position.y + 0.4f)
                    continue; // in the way, or not ground level there
                sim.dropPlayerAt(stand.x, stand.z, std::atan2(-back.x, -back.z), p->position.y + 3.0f); // street level, not a roof over it
                placed = true;
                break;
            }
            if (placed) {
                targetId = p->id;
                break;
            }
        }
        }
        check(targetId != 0, "someone in clear sight to shoot", double(targetId != 0));
        for (int i = 0; i < 30 || (i < 600 && sim.player().state() != Player::State::OnFoot); ++i)
            sim.update(idle, Simulation::kStep);
        std::printf("    (player state %d when the shooting starts)\n", int(sim.player().state()));
        eye = sim.player().focus() + glm::vec3(0.0f, 0.2f, 0.0f);
        bool down = false;
        for (int i = 0; i < 90 && targetId && !down; ++i) {
            const Pedestrian* t = sim.pedestrians().find(targetId);
            if (!t)
                break;
            // (Aim from where the player's eyes are now: they may still be finding
            // their feet after the car.)
            eye = sim.player().focus() + glm::vec3(0.0f, 0.2f, 0.0f);
            SimInput shoot;
            shoot.combat.aim = true;
            shoot.combat.fire = true;
            shoot.combat.firePressed = (i % 8) == 7;
            shoot.combat.cameraPos = eye;
            const glm::vec3 chest = t->bones[redline::physics::Chest].position;
            // They may run behind something: step round to a clear line again (once a second).
            if (i % 30 == 29) {
                const auto block = sim.physics().castRay(eye, chest, false);
                if (block.hit && glm::length(block.point - chest) > 0.6f)
                    for (float turn = 0.0f; turn < 6.2f; turn += 0.785f) {
                        const glm::vec3 back(std::sin(turn), 0.0f, std::cos(turn));
                        const glm::vec3 stand = t->position + back * 6.0f;
                        if (sim.physics().castRay(stand + glm::vec3(0.0f, 1.5f, 0.0f), chest, false).hit)
                            continue;
                        sim.dropPlayerAt(stand.x, stand.z, std::atan2(-back.x, -back.z), t->position.y + 3.0f);
                        sim.update(idle, Simulation::kStep);
                        eye = sim.player().focus() + glm::vec3(0.0f, 0.2f, 0.0f);
                        break;
                    }
            }
            shoot.combat.cameraDir = glm::normalize(chest - eye);
            sim.update(shoot, Simulation::kStep);
            const auto shots = sim.combat().takeShots();
            for (const auto& im : sim.combat().takeImpacts())
                if (!shots.empty())
                    std::printf("    shot: landed %.1f m from their chest (%s)\n", double(glm::length(im.point - chest)),
                                im.surface == sandbox::combat::Surface::Flesh ? "on them" : "missed");
            const Pedestrian* after = sim.pedestrians().find(targetId);
            down = after && (after->state == Pedestrian::State::Ragdoll || after->state == Pedestrian::State::Down);
        }
        check(down, "the person shot went down (ragdoll)", double(down));
        SimInput away;
        away.combat.select = int(sandbox::combat::WeaponId::Fists);
        sim.update(away, Simulation::kStep);
    }

    {
        // A supercar's light copy (CarPacks.h) is read in the background when asked for, and let go a minute
        // after the last car of it has gone.
        std::printf("\nSupercar light copies, read on demand:\n");
        int lazyModel = -1;
        for (size_t m = 0; m < sim.carModels().size() && lazyModel < 0; ++m)
            if (sim.carModels()[m].lazyPack && !carpacks::ready(int(m)))
                lazyModel = int(m);
        check(lazyModel >= 0, "a supercar not read at start", double(lazyModel));
        if (lazyModel >= 0) {
            carpacks::request(lazyModel);
            int waited = 0;
            while (!carpacks::ready(lazyModel) && waited < 10 * 60) {
                sim.update(idle, Simulation::kStep);
                ++waited;
            }
            const CarModelData& md = sim.carModels()[size_t(lazyModel)];
            check(carpacks::ready(lazyModel) && !md.body.empty() && !md.bodyFar.empty() && !md.wheel.empty(),
                  "read in the background, meshes in (seconds)", waited / 60.0);
            bool seen = false;
            for (int i = 0; i < 70 * 60; ++i) {
                sim.update(idle, Simulation::kStep);
                for (const auto& a : sim.traffic().agents())
                    seen = seen || a->model == lazyModel;
                for (const auto& c : sim.cars().cars())
                    seen = seen || c->model == lazyModel;
            }
            check(seen || (!carpacks::ready(lazyModel) && md.body.empty()), "let go once no car of it is about", double(seen));
        }
    }

    // A traffic car stopped dead from 108 km/h: nobody in it is belted, so they go on with what the car was doing
    // (vvslov 01-02: "everything flys forward, like teo flying out of the car").
    std::printf("A traffic car stopped dead from 108 km/h:\n");
    {
        Car* hit = nullptr;
        uint32_t driverId = 0;
        for (const auto& a : sim.traffic().agents()) {
            if (!a->car || !a->car->vehicle)
                continue;
            for (const auto& p : sim.pedestrians().people())
                if (p->seatedIn == a->car->id && p->seat == 0)
                    driverId = p->id;
            if (driverId) {
                hit = a->car;
                break;
            }
        }
        check(hit != nullptr, "a traffic car with someone at the wheel", hit ? 1 : 0);
        if (hit) {
            auto& bi = sim.physics().bodies();
            const glm::vec3 fwd = hit->current.rotation * glm::vec3(0, 0, 1);
            bi.SetLinearVelocity(hit->vehicle->body(), JPH::Vec3(fwd.x * 30.0f, 0.0f, fwd.z * 30.0f));
            sim.update(idle, Simulation::kStep);
            bi.SetLinearVelocity(hit->vehicle->body(), JPH::Vec3::sZero());
            sim.update(idle, Simulation::kStep);
            const Pedestrian* d = nullptr;
            for (const auto& p : sim.pedestrians().people())
                if (p->id == driverId)
                    d = p.get();
            check(d && d->seatedIn == 0 && d->state == Pedestrian::State::Ragdoll, "the driver is thrown out of the seat", d ? int(d->state) : -1);
            glm::vec3 from(0.0f);
            if (d) {
                from = d->bones[Pelvis].position;
                for (int i = 0; i < 12; ++i)
                    sim.update(idle, Simulation::kStep);
                d = nullptr;
                for (const auto& p : sim.pedestrians().people())
                    if (p->id == driverId)
                        d = p.get();
            }
            if (d) {
                const float on = glm::dot(d->bones[Pelvis].position - from, fwd);
                std::printf("    driver went on %.1f m in 0.2 s\n", double(on));
                check(on > 2.5f, "... and goes on forward with the car's speed (m in 0.2 s)", on);
            }
        }
    }

    std::printf("Physics step: %.3f ms on average over %d steps (the streets' traffic)\n",
                redline::physics::PhysicsWorld::stepSeconds() * 1000.0 / std::max(1, redline::physics::PhysicsWorld::stepsTaken()),
                redline::physics::PhysicsWorld::stepsTaken());
    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
