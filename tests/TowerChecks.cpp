// Headless checks of Wheelie's Tower (no window):
//
//   * the lift motion: the Skydeck express takes about a minute to the top,
//     never past 8.1 m/s, 1 m/s2 or 1.2 m/s3, and stops level without overshoot;
//   * the tower: its site, height, lift banks and shafts, the five Ledge boxes;
//   * riding: Teo stands in the Skydeck car, picks the Skydeck, and the car
//     carries him 400 m up; he walks out onto floor 103;
//   * the Ledge: he can step out onto the glass floor (it holds), and the
//     glass walls stop him; the windows elsewhere stop him too;
//   * skipping: holding E mid-ride puts the car (and him) at the floor.
//
// Run RedlineTowerChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "buildings/Elevator.h"
#include "buildings/TowerSystem.h"
#include "buildings/WheeliesTower.h"
#include "buildings/MarinaPity.h"
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <string>

using namespace sandbox;
using namespace sandbox::buildings;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void run(Simulation& sim, TowerSystem& tower, const SimInput& in, const TowerInput& tin, float seconds)
{
    const int steps = int(seconds / Simulation::kStep + 0.5f);
    for (int i = 0; i < steps; ++i) {
        sim.update(in, Simulation::kStep);
        tower.update(sim.player(), tin, Simulation::kStep);
    }
}

// Walks toward a point (x/z) for some seconds; returns the closest it got.
float walkTo(Simulation& sim, TowerSystem& tower, glm::vec3 to, float seconds)
{
    float closest = 1e9f;
    const int steps = int(seconds / Simulation::kStep);
    for (int i = 0; i < steps; ++i) {
        const glm::vec3 d = to - sim.player().feet();
        SimInput walk;
        walk.cameraYaw = std::atan2(d.x, -d.z);
        walk.move = {0.0f, glm::length(glm::vec2(d.x, d.z)) > 0.15f ? 1.0f : 0.0f};
        sim.update(walk, Simulation::kStep);
        tower.update(sim.player(), {}, Simulation::kStep);
        closest = std::min(closest, glm::length(glm::vec2(to.x - sim.player().feet().x, to.z - sim.player().feet().z)));
    }
    return closest;
}

} // namespace

int main()
{
    // --- The lift motion on its own ---
    std::printf("Lift motion:\n");
    {
        ElevatorMotion m;
        m.maxSpeed = 8.1f;
        ElevatorBank b("Skydeck", {{8.08f, "3", "3"}, {412.08f, "103", "103"}}, 1, m);
        b.press(0, 1);
        float t = 0.0f, maxV = 0.0f, maxA = 0.0f, maxJ = 0.0f, lastA = 0.0f, top = 0.0f, opened = -1.0f;
        for (int i = 0; i < 100 * 120 && opened < 0.0f; ++i) {
            b.update(0.01f);
            t += 0.01f;
            const ElevatorCar& c = b.car(0);
            maxV = std::max(maxV, std::abs(c.v));
            maxA = std::max(maxA, std::abs(c.a));
            if (i > 0)
                maxJ = std::max(maxJ, std::abs(c.a - lastA) / 0.01f);
            lastA = c.a;
            top = std::max(top, c.y);
            if (c.state == CarState::Open && c.at == 1)
                opened = t;
        }
        check(opened > 55.0f && opened < 70.0f, "Skydeck express: doors open at the top after about a minute (s)", opened);
        check(maxV <= 8.11f && maxV > 8.0f, "top speed 8.1 m/s", maxV);
        check(maxA <= 1.02f, "acceleration within 1 m/s2", maxA);
        check(maxJ <= 1.5f, "jerk near 1.2 m/s3, never a lurch (m/s3)", maxJ);
        check(top < 412.08f + 0.01f, "no overshoot at the top (m past)", top - 412.08f);
        check(std::abs(b.car(0).y - 412.08f) < 0.005f, "stopped level with the landing (m off)", b.car(0).y - 412.08f);
        ElevatorBank local("Local", {{0.0f, "a", "a"}, {4.04f, "b", "b"}}, 1, ElevatorMotion{});
        const float one = local.rideTime(0, 1);
        check(one > 2.5f && one < 6.0f, "one floor by local lift (s)", one);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;

    // --- The tower ---
    std::printf("Wheelie's Tower:\n");
    const LandmarkPlacement* site = wheeliesPlacement(w);
    check(site != nullptr, "the tower has a site", site ? 1 : 0);
    if (!site)
        return 1;
    const TowerLayout& L = wheeliesLayout(w);
    const glm::vec2 size = site->max - site->min;
    check(size.x > kHalfBase * 2.0f + 30.0f && size.y > kHalfBase * 2.0f + 30.0f, "the site holds the base and a plaza (m)", size.x);
    check(tubeFloors(1, 1) == kTopFloor && tubeFloors(1, 0) == kTopFloor, "the twin top tubes reach floor 108", tubeFloors(1, 1));
    int heights[9], distinct = 0;
    for (int i = 0; i < 9; ++i) {
        heights[i] = tubeFloors(i / 3, i % 3);
        bool seen = false;
        for (int k = 0; k < i; ++k)
            seen = seen || heights[k] == heights[i];
        distinct += seen ? 0 : 1;
    }
    check(distinct >= 5, "its own stepped silhouette: tubes stop at many heights", distinct);
    check(L.banks.size() == 4 && L.shafts.size() == 6, "four lift banks, six cars", double(L.shafts.size()));
    check(L.ledge.size() == 5, "five Ledge boxes", double(L.ledge.size()));
    const float deck = L.frame.floorY(103);
    check(std::abs(deck - L.frame.base - 412.0f) < 1.0f, "the Skydeck is 412 m up (m)", deck - L.frame.base);
    float out = 0.0f;
    for (const LedgeBox& b : L.ledge)
        out = std::max(out, (L.frame.centre.x - kHalfBase) - b.floorMin.x);
    check(out > 1.2f && out < 1.5f, "the Ledge boxes stand 1.3 m out from the west face (m)", out);
    int glass = int(L.glassSolids.size());
    check(glass > 40, "window glass is solid", glass);
    check(towerFloorAt(w, {L.frame.centre.x, deck + 0.1f, L.frame.centre.y}) == 103, "floor lookup: the Skydeck", 103);
    check(towerFloorAt(w, {L.frame.centre.x + 200.0f, 1.0f, L.frame.centre.y}) == 0, "floor lookup: outside", 0);

    // --- Riding up ---
    std::printf("Riding the Skydeck express:\n");
    Simulation::deterministic = true;
    Simulation sim(world);
    TowerSystem tower(w, sim.physics(), &L);
    sim.beforePhysicsStep = [&tower](float s) { tower.step(s); };
    const int sky = tower.shaftOf(0, 0);
    check(sky >= 0, "the Skydeck express has its car", sky);
    tower.placeCarAt(sky, 0);
    const CabPose start = tower.cab(sky);
    sim.spawnPlayer(start.floor + glm::vec3(0.0f, 0.05f, -0.3f * start.doorSide), 0.0f);
    SimInput idle;
    run(sim, tower, idle, {}, 1.0f);
    check(tower.riding() == sky, "Teo is in the car", tower.riding());
    check(std::abs(sim.player().feet().y - start.floor.y) < 0.2f, "standing on its floor (m off)", sim.player().feet().y - start.floor.y);
    TowerInput go;
    go.interact = true;
    run(sim, tower, idle, go, Simulation::kStep);
    run(sim, tower, idle, {}, 15.0f);
    const float midY = sim.player().feet().y;
    check(tower.cab(sky).floor.y > start.floor.y + 40.0f, "the car is on its way up (m)", tower.cab(sky).floor.y - start.floor.y);
    check(std::abs(midY - tower.cab(sky).floor.y) < 0.3f, "and Teo rides with it (m off its floor)", midY - tower.cab(sky).floor.y);
    run(sim, tower, idle, {}, 55.0f);
    const glm::vec3 top = sim.player().feet();
    check(std::abs(top.y - deck) < 0.3f, "60-odd seconds later he's at the Skydeck (m off)", top.y - deck);
    check(tower.cab(sky).door > 0.9f, "the doors are open", tower.cab(sky).door);
    const glm::vec3 outside = start.floor + glm::vec3(0.0f, 0.0f, start.doorSide * 3.2f);
    const float got = walkTo(sim, tower, {outside.x, deck, outside.z}, 4.0f);
    check(got < 0.6f && std::abs(sim.player().feet().y - deck) < 0.3f, "he walks out onto floor 103 (m short)", got);
    check(towerFloorAt(w, sim.player().feet()) == 103, "on the Skydeck", towerFloorAt(w, sim.player().feet()));

    // --- The Ledge ---
    std::printf("The Ledge:\n");
    const LedgeBox& box = L.ledge[2];
    const glm::vec3 mid = (box.floorMin + box.floorMax) * 0.5f;
    const glm::vec3 inside{L.frame.centre.x - kHalfBase + 2.0f, deck, mid.z};
    walkTo(sim, tower, inside, 8.0f);
    walkTo(sim, tower, {box.floorMin.x - 3.0f, deck, mid.z}, 4.0f);
    const glm::vec3 onLedge = sim.player().feet();
    check(onLedge.x < L.frame.centre.x - kHalfBase - 0.3f, "Teo steps out into the glass box (m past the face)",
          (L.frame.centre.x - kHalfBase) - onLedge.x);
    check(std::abs(onLedge.y - box.floorMax.y) < 0.3f, "the glass floor holds him (m off)", onLedge.y - box.floorMax.y);
    check(onLedge.x > box.floorMin.x - 0.05f, "the glass wall stops him (m inside it)", onLedge.x - box.floorMin.x);
    // A window elsewhere: the north face of the Skydeck.
    walkTo(sim, tower, {L.frame.centre.x - kTube, deck, L.frame.centre.y - 6.0f}, 8.0f);
    walkTo(sim, tower, {L.frame.centre.x - kTube, deck, L.frame.centre.y - kTube * 0.5f - 5.0f}, 4.0f);
    const glm::vec3 atWindow = sim.player().feet();
    check(atWindow.z > L.frame.centre.y - kTube * 0.5f - 0.05f && std::abs(atWindow.y - deck) < 0.3f,
          "the windows stop him too (m inside the glass)", atWindow.z - (L.frame.centre.y - kTube * 0.5f));

    // --- Skipping the ride down ---
    std::printf("Skipping a ride:\n");
    tower.placeCarAt(sky, 1);
    sim.spawnPlayer(tower.cab(sky).floor + glm::vec3(0.0f, 0.05f, -0.3f * start.doorSide), 0.0f);
    run(sim, tower, idle, {}, 0.5f);
    TowerInput down;
    down.interact = true; // the panel's choice from the top is the bottom
    run(sim, tower, idle, down, Simulation::kStep);
    run(sim, tower, idle, {}, 6.0f);
    TowerInput hold;
    hold.interactHeld = true;
    run(sim, tower, idle, hold, 1.2f);
    run(sim, tower, idle, {}, 1.0f);
    check(std::abs(sim.player().feet().y - start.floor.y) < 0.4f, "holding E skips to the museum floor (m off)",
          sim.player().feet().y - start.floor.y);

    // --- Marina Pity ---
    std::printf("Marina Pity:\n");
    const LandmarkPlacement* mp = marinaPlacement(w);
    check(mp != nullptr, "Marina Pity has its site", mp ? 1 : 0);
    if (mp) {
        const TowerLayout& M = marinaLayout(w);
        std::printf("  (site centre %.1f %.1f, %.0f x %.0f m)\n", M.frame.centre.x, M.frame.centre.y, mp->max.x - mp->min.x,
                    mp->max.y - mp->min.y);
        check(M.banks.size() == 2 && M.shafts.size() == 2, "a lift in each cob", double(M.shafts.size()));
        const float tops[2] = {cobHeight(0, 0.0f, kCobTurns[0]), cobHeight(1, 0.0f, kCobTurns[1])};
        check(tops[1] > tops[0] + 8.0f, "the east cob stands taller (m)", tops[1] - tops[0]);
        const float bw = cobHeight(0, 0.0f, kBridgeTurn), be = cobHeight(1, 3.14159265f, kBridgeTurn);
        check(std::abs(bw - be) < 0.4f && bw > 50.0f, "the skybridge meets both cobs at the same height (m apart)", bw - be);
        // The spiral is solid where the cars park: a ray down onto every bay of a few turns lands on it.
        Simulation::deterministic = true;
        Simulation ms(world);
        int hits = 0, tries = 0;
        for (int cob = 0; cob < 2; ++cob) {
            float yaw = 0.0f;
            ms.spawnPlayer(cobBay(w, cob, 0, 0) + glm::vec3(0, 0.1f, 0), 0.0f);
            for (int turn : {0, 7, 19, kCobTurns[cob] - 1})
                for (int bay = 0; bay < kCobBays; ++bay) {
                    const glm::vec3 p = cobBay(w, cob, turn, bay, &yaw);
                    const auto hit = ms.physics().castRay(p + glm::vec3(0, 1.2f, 0), p - glm::vec3(0, 1.0f, 0));
                    ++tries;
                    hits += hit.hit && std::abs(hit.point.y - p.y) < 0.15f ? 1 : 0;
                }
        }
        check(hits == tries, "every parking bay sampled has a floor under it", hits);
        // Ride the west cob's lift to the bridge level and walk across to the east cob.
        TowerSystem mt(w, ms.physics(), &M);
        ms.beforePhysicsStep = [&mt](float s) { mt.step(s); };
        const int ws = mt.shaftOf(0, 0);
        const auto& stops = mt.bank(0).stops();
        int bridgeStop = -1;
        for (size_t i = 0; i < stops.size(); ++i)
            if (stops[i].label == "Level " + std::to_string(kBridgeTurn + 1))
                bridgeStop = int(i);
        check(bridgeStop > 0, "the west lift stops at the bridge level", bridgeStop);
        if (bridgeStop > 0) {
            mt.placeCarAt(ws, 0);
            ms.spawnPlayer(mt.cab(ws).floor + glm::vec3(0, 0.05f, -0.3f), 0.0f);
            run(ms, mt, idle, {}, 0.5f);
            for (int k = 0; k < 40 && mt.riding() == ws; ++k) {
                TowerInput pick;
                pick.browse = 1;
                if (mt.prompt().find(stops[size_t(bridgeStop)].label) != std::string::npos)
                    break;
                run(ms, mt, idle, pick, Simulation::kStep);
            }
            run(ms, mt, idle, go, Simulation::kStep);
            for (int k = 0; k < 60 * 60 && !(mt.cab(ws).door > 0.95f && k > 120); ++k)
                run(ms, mt, idle, {}, Simulation::kStep);
            check(std::abs(ms.player().feet().y - stops[size_t(bridgeStop)].y) < 0.3f, "rode up to the bridge level (m off)",
                  ms.player().feet().y - stops[size_t(bridgeStop)].y);
            const glm::vec3 cab = mt.cab(ws).floor;
            walkTo(ms, mt, cab + glm::vec3(0.0f, 0.0f, 3.0f), 3.0f);
            const glm::vec2 wc = M.frame.centre + cobCentre(0), ec = M.frame.centre + cobCentre(1);
            auto at = [&](const char* w) { const glm::vec3 q = ms.player().feet(); std::printf("  (%s: %.1f %.1f %.1f)\n", w, q.x - wc.x, q.y, q.z - wc.y); };
            at("out of the lift");
            walkTo(ms, mt, {wc.x + 11.0f, 0.0f, wc.y}, 8.0f);
            at("east side of the west cob");
            walkTo(ms, mt, {ec.x - 11.0f, 0.0f, ec.y}, 20.0f);
            at("after the bridge");
            const glm::vec3 f = ms.player().feet();
            check(f.x > ec.x - 16.0f && std::abs(f.y - be) < 1.0f, "walked across the skybridge into the east cob (m to go)",
                  (ec.x - 11.0f) - f.x);
        }
    }

    std::printf("%s (%d failed)\n", g_failures == 0 ? "All tower checks passed" : "TOWER CHECKS FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
