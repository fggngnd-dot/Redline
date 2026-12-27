// Headless checks of Sentinel Tower (no window):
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
#include <cstdlib>
#include "buildings/Catalog.h"
#include "buildings/Elevator.h"
#include "buildings/TowerSystem.h"
#include "buildings/WheeliesTower.h"
#include "buildings/SentinelBase.h"
#include "buildings/MarinaPity.h"
#include "buildings/ClassicTowers.h"
#include "interiors/TheLean.h"
#include "buildings/Collection.h"
#include "buildings/MarinaGarage.h"
#include "buildings/CollectionView.h"
#include "CarModels.h"
#include "Cars.h"
#include "story/StoryState.h"
#include <set>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <sstream>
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
    std::printf("Sentinel Tower:\n");
    const LandmarkPlacement* site = wheeliesPlacement(w);
    check(site != nullptr, "the tower has a site", site ? 1 : 0);
    if (!site)
        return 1;
    const TowerLayout& L = wheeliesLayout(w);
    const glm::vec2 size = site->max - site->min;
    std::printf("  (tower centre %.1f %.1f, street %.2f)\n", L.frame.centre.x, L.frame.centre.y, L.frame.base);
    check(size.x > kHalfBase * 2.0f + 30.0f && size.y > kHalfBase * 2.0f + 30.0f, "the site holds the base and a plaza (m)", size.x);
    check(tubeFloors(1, 1) == kTopFloor && tubeFloors(1, 0) == kTopFloor, "the twin top tubes reach floor 108", tubeFloors(1, 1));
    // The real bundled tube's setbacks: NW + SE stop at 50, NE + SW at 66, N, E, S at 90.
    const int real[3][3] = {{50, 90, 66}, {108, 108, 90}, {66, 90, 50}};
    int match = 0;
    for (int i = 0; i < 9; ++i)
        match += tubeFloors(i / 3, i % 3) == real[i / 3][i % 3] ? 1 : 0;
    check(match == 9, "the real tower's setbacks: 50, 66, 90, 108", match);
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
    const glm::vec3 lift = L.frame.local(-5.1f, kLL2 + 0.1f, 0.5f);
    check(towerFloorAt(w, lift) == kFloorLL2, "floor lookup: the Skydeck experience, two levels down", towerFloorAt(w, lift));
    check(L.banks[0].floors.front() == kFloorLL2, "the Skydeck express starts underground", L.banks[0].floors.front());

    // --- Riding up ---
    std::printf("Riding the Skydeck express:\n");
    Simulation::deterministic = true;
    Simulation sim(world);
    TowerSystem tower(w, sim.physics(), &L);
    sim.beforePhysicsStep = [&tower](float s) { tower.step(s); };
    // Indoors (no snow falls, no prints in it): the Skydeck and the lobby are, the plaza is not.
    sim.indoorsAt = [&tower](const glm::vec3& p) { return tower.inRoom(p); };
    {
        const glm::vec3 deckFloor{L.frame.centre.x, deck + 0.05f, L.frame.centre.y};
        check(tower.inRoom(deckFloor), "indoors: standing on the Skydeck's floor", 1);
        check(!tower.inRoom({L.frame.centre.x + 200.0f, 0.1f, L.frame.centre.y}), "not indoors: the street", 0);
        check(sim.coveredAt(deckFloor), "no snow to print on the Skydeck's floor", 1);
    }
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

    // --- Marina Towers ---
    std::printf("Marina Towers:\n");
    const LandmarkPlacement* mp = marinaPlacement(w);
    check(mp != nullptr, "Marina Towers has its site", mp ? 1 : 0);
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


    // --- The classic towers (interiors I9): ride to the top, walk out onto the floor ---
    for (LandmarkId id : {LandmarkId::HandcuffTower, LandmarkId::TribulationTower, LandmarkId::WrigglyBuilding}) {
        const LandmarkPlacement* site = classicPlacement(w, id);
        check(site != nullptr, "a classic tower has its site", site ? 1 : 0);
        if (!site)
            continue;
        std::printf("%s:\n", site->name.c_str());
        const TowerLayout& C = classicLayout(w, id);
        const ClassicSpec& spec = classicSpec(id);
        check(C.banks.size() == 1 && int(C.shafts.size()) == spec.cars, "its lift bank and cars", double(C.shafts.size()));
        check(C.glassSolids.size() > 20, "its windows are solid", double(C.glassSolids.size()));
        Simulation cs(world);
        TowerSystem ct(w, cs.physics(), &C);
        cs.beforePhysicsStep = [&ct](float s) { ct.step(s); };
        const int car = 0;
        ct.placeCarAt(car, 0);
        cs.spawnPlayer(ct.cab(car).floor + glm::vec3(0.0f, 0.05f, -0.3f), 0.0f);
        run(cs, ct, idle, {}, 1.0f);
        check(ct.riding() == car, "Teo is in the car at the lobby", ct.riding());
        const auto& stops = ct.bank(0).stops();
        const int last = int(stops.size()) - 1;
        for (int k = 0; k < 40; ++k) {
            if (ct.prompt().find(stops[size_t(last)].label) != std::string::npos)
                break;
            TowerInput pick;
            pick.browse = 1;
            run(cs, ct, idle, pick, Simulation::kStep);
        }
        run(cs, ct, idle, go, Simulation::kStep);
        float t = 0.0f;
        for (; t < 200.0f && !(ct.cab(car).door > 0.95f && t > 3.0f); t += Simulation::kStep)
            run(cs, ct, idle, {}, Simulation::kStep);
        const float topY = stops[size_t(last)].y;
        std::printf("  up to %s (%.1f m) in %.0f s\n", stops[size_t(last)].label.c_str(), double(topY - C.frame.base), double(t));
        check(std::abs(cs.player().feet().y - topY) < 0.3f, "rode to the top storey (m off)", cs.player().feet().y - topY);
        const glm::vec3 cab = ct.cab(car).floor;
        walkTo(cs, ct, cab + glm::vec3(0.0f, 0.0f, 3.5f), 4.0f);
        const glm::vec3 f = cs.player().feet();
        check(f.z > cab.z + 2.5f && std::abs(f.y - topY) < 0.3f, "walked out of the lift onto the floor (m out)", f.z - cab.z);
        if (id == LandmarkId::HandcuffTower) {
            // Handcuff 94 and the Lean: down a floor, to the east windows, tip out.
            interiors::TheLean lean(w);
            lean.setPhysics(&cs.physics());
            check(lean.present(), "Handcuff 94 has the Lean", lean.present() ? 1 : 0);
            const float obsY = stops[2].y;
            cs.spawnPlayer({C.frame.centre.x + spec.storeys[2].hi0.x - 2.0f, obsY + 0.05f, C.frame.centre.y}, 0.0f);
            cs.beforePhysicsStep = [&ct, &lean](float s) { ct.step(s); lean.step(s); };
            run(cs, ct, idle, {}, 0.5f);
            lean.update(cs.player().feet(), false);
            check(!lean.prompt().empty(), "standing at the east windows offers the Lean", lean.prompt().empty() ? 0 : 1);
            lean.update(cs.player().feet(), true);
            run(cs, ct, idle, {}, 7.0f);
            check(std::abs(lean.angle() - 0.5236f) < 0.01f, "the windows tip out 30 degrees (rad)", lean.angle());
            walkTo(cs, ct, {C.frame.centre.x + spec.storeys[2].hi0.x + 3.0f, obsY, C.frame.centre.y}, 3.0f);
            const glm::vec3 g = cs.player().feet();
            check(std::abs(g.y - obsY) < 0.3f && g.x < C.frame.centre.x + spec.storeys[2].hi0.x + 0.3f,
                  "leaning on the glass, still inside (m past the face)", g.x - (C.frame.centre.x + spec.storeys[2].hi0.x));
            run(cs, ct, idle, {}, 14.0f);
            check(lean.angle() < 0.001f && !lean.riding(), "and it brings you back in", lean.angle());
        }
    }

    std::printf("The Collection:\n");
    if (marinaPlacement(w)) {
        const auto& list = collection();
        std::set<std::string> ids, plaques;
        std::set<std::pair<int, int>> bays;
        int models = 0, hides = 0, onStreet = 0, rightKind = 0, kinds[4] = {}, clues = 0;
        std::vector<glm::vec3> spots;
        const auto& found = collectionSpots(w);
        for (const OneOff& c : list) {
            ids.insert(c.id);
            plaques.insert(c.plaque);
            bays.insert({c.turn, c.bay});
            models += collectionModel(c) >= 0 ? 1 : 0;
            glm::vec3 at;
            float yaw = 0.0f;
            if (collectionHideout(w, c, at, yaw)) {
                ++hides;
                spots.push_back(at);
                const CollectionSpot& sp = found[size_t(&c - list.data())];
                kinds[int(c.spot)] += 1;
                clues += c.clue ? 1 : 0;
                // Kerbs on a street (the road strip it's parked in); yards and garages in their own lot, a garage's
                // door on the side the world draws it.
                const glm::vec2 p(at.x, at.z);
                const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
                const glm::vec2 lo = w.blockMin(bx, bz);
                const bool inRoadX = p.y < lo.y, inRoadZ = p.x < lo.x;
                const bool street = (inRoadX && w.roadX(bx, bz) == RoadKind::Street) || (inRoadZ && w.roadZ(bx, bz) == RoadKind::Street);
                switch (c.spot) {
                case OneOff::Spot::Kerb:
                case OneOff::Spot::Landmark: onStreet += street ? 1 : 0; rightKind += street ? 1 : 0; break;
                case OneOff::Spot::Yard: rightKind += sp.lot != 0 ? 1 : 0; onStreet += 1; break;
                case OneOff::Spot::Garage: rightKind += sp.lot != 0 && collectionGarageSide(sp.lot) == sp.side ? 1 : 0; onStreet += 1; break;
                }
                if (std::getenv("REDLINE_COLLECTION_SPOTS"))
                    std::printf("    %-20s %-8s %8.1f %8.1f yaw %5.2f  block %d,%d side %d%s\n", c.id,
                                c.spot == OneOff::Spot::Kerb ? "kerb" : c.spot == OneOff::Spot::Landmark ? "landmark" : c.spot == OneOff::Spot::Yard ? "yard" : "garage",
                                at.x, at.z, yaw, sp.bx, sp.bz, sp.side, c.covered ? " (covered)" : "");
            }
        }
        std::printf("    spots: %d kerbs, %d at landmarks, %d yards, %d garages; %d with a clue sign\n", kinds[0], kinds[1], kinds[2], kinds[3], clues);
        check(list.size() == 48, "48 one-off cars", double(list.size()));
        check(ids.size() == list.size() && plaques.size() == list.size(), "each its own name and plaque", double(ids.size()));
        check(bays.size() == list.size(), "each its own bay", double(bays.size()));
        check(models == int(list.size()), "every car's slug names a catalogue model", models);
        check(slugOf("Sorano", "Pace") == "sorano-pace" && slugOf("Albrecht", "920 Kestrel") == "albrecht-920-kestrel" &&
                  slugOf("Garland", "G-1500") == "garland-g-1500",
              "slugs follow the cars thread's rule", 1);
        // A model keeps the id it was first given when its shown name changes (the 12-21 plain-names sweep).
        {
            const auto& cat = carCatalogue();
            bool kept = false;
            for (const CarDesign& d : cat)
                kept |= d.make == "Garland" && d.model == "G-1500" && slugOf(d) == "fraud-f-1500";
            check(kept && catalogueIndex("hondont-civic-duty") >= 0 && catalogueIndex("porch-912-carrion") >= 0,
                  "renamed models keep their ids (asset folders, saves)", 1);
        }
        check(hides == int(list.size()), "every car has its own fixed spot", hides);
        check(rightKind == hides, "each spot is the kind its story says (kerb on a street, its own yard, its own garage)", rightKind);
        check(kinds[2] >= 6 && kinds[3] >= 12, "yards and garages among them", kinds[2] + kinds[3]);
        int apart = 0;
        for (size_t i = 0; i < spots.size(); ++i) {
            bool ok = true;
            for (size_t j = 0; j < spots.size(); ++j)
                if (i != j && glm::length(spots[i] - spots[j]) < 40.0f)
                    ok = false;
            apart += ok ? 1 : 0;
        }
        check(apart == int(spots.size()), "no two wait on the same street", apart);
        {
            const auto& d = carCatalogue()[size_t(collectionModel(list[0]))];
            const redline::MeshData m = coverMesh(d);
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const auto& v : m.vertices) {
                lo = glm::min(lo, v.position);
                hi = glm::max(hi, v.position);
            }
            check(!m.indices.empty() && hi.y > d.roofHeight && hi.y < d.roofHeight + 0.2f && lo.y > -0.05f &&
                      hi.z - lo.z > d.length - 0.1f && hi.z - lo.z < d.length + 0.2f,
                  "the dust cover is the car's shape, down to the ground (m tall)", hi.y);
        }

        // Find one: it's waiting at its kerb; drive it into Marina Towers.
        Simulation::deterministic = true;
        Simulation cs(world);
        story::StoryState st;
        CollectionSystem sys(w);
        std::vector<std::string> said;
        auto tick = [&](float secs) {
            for (int i = 0; i < int(secs * 60.0f); ++i) {
                cs.update(SimInput{}, Simulation::kStep);
                sys.update(cs, st, said);
            }
        };
        auto carById = [&](uint32_t id) -> Car* {
            for (const auto& c : cs.cars().cars())
                if (c->id == id)
                    return c.get();
            return nullptr;
        };
        const OneOff& first = list[0];
        glm::vec3 at;
        float yaw = 0.0f;
        collectionHideout(w, first, at, yaw);
        cs.dropPlayerAt(at.x + 6.0f, at.z - 9.0f, 0.0f);
        tick(1.0f);
        Car* wild = carById(sys.wildCar(0));
        check(wild != nullptr && glm::length(glm::vec2(wild->current.position.x - at.x, wild->current.position.z - at.z)) < 1.0f,
              "it's parked at its spot when you come by", wild ? 1 : 0);
        check(wild && std::abs(wild->paint.linear.x - std::pow(first.paint.x, 2.2f)) < 0.01f, "in its own paint", wild ? wild->paint.linear.x : 0.0);
        check(collectionFoundCount(st) == 0, "not in The Collection yet", collectionFoundCount(st));
        const uint32_t wildId = wild ? wild->id : 0;
        if (wild) {
            cs.putPlayerInCar(*wild);
            tick(0.5f);
            const glm::vec2 street = marinaLayout(w).frame.centre + glm::vec2(0.0f, -20.0f);
            const glm::vec3 in(street.x, w.groundHeight(street) + 0.9f, street.y);
            wild->vehicle->teleport(in, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            tick(1.5f);
            check(collectionFound(st, first), "driven into Marina Towers: it's in The Collection", collectionFound(st, first) ? 1 : 0);
            check(!said.empty() && said.back().find(first.name) != std::string::npos, "and you're told so", said.size());
            if (!said.empty())
                std::printf("    \"%s\"\n", said.back().c_str());
            // Out of the car: it goes up to its bay.
            float bayYaw = 0.0f;
            const glm::vec3 bay = collectionBay(w, first, &bayYaw);
            cs.dropPlayerAt(bay.x + 4.0f, bay.z + 4.0f, 0.0f, bay.y + 1.5f);
            tick(2.0f);
            const Car* parked = carById(sys.bayCar(0));
            check(sys.wildCar(0) == 0 && carById(wildId) == nullptr, "the delivered car is taken up", sys.wildCar(0));
            check(parked && glm::length(parked->current.position - bay) < 0.8f, "now it's parked in its bay (m off)",
                  parked ? glm::length(parked->current.position - bay) : 99.0);
            tick(5.0f);
            const Car* later = carById(sys.bayCar(0));
            check(later && glm::length(later->current.position - bay) < 0.8f, "and stays put on the ramp's slope (m off)",
                  later ? glm::length(later->current.position - bay) : 99.0);
            if (later)
                std::printf("    (bay %.2f %.2f %.2f, car %.2f %.2f %.2f)\n", bay.x, bay.y, bay.z, later->current.position.x, later->current.position.y, later->current.position.z);
            check(sys.nearBay(bay + glm::vec3(0.0f, 0.0f, 0.0f)) == 0, "standing by the bay brings up its plaque card", sys.nearBay(bay));
        }
        // The others: still under their covers, no car in their bays.
        int empty = 0;
        for (size_t i = 1; i < list.size(); ++i)
            empty += sys.bayCar(i) == 0 && !collectionFound(st, list[i]) ? 1 : 0;
        check(empty == int(list.size()) - 1, "the rest are still under covers", empty);

        // Every one of them: walk up to its spot, it's there; get in and drive it out (straight ahead, out of its
        // garage or yard to the street, or along its kerb); drive it into Marina Towers: it's in The Collection.
        int there = 0, out = 0, kept = 0;
        std::string stuck;
        for (size_t i = 1; i < list.size(); ++i) {
            const OneOff& c = list[i];
            glm::vec3 spot;
            float yaw = 0.0f;
            if (!collectionHideout(w, c, spot, yaw))
                continue;
            const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
            // On foot, a few metres off to its side (for a garage: out on the sidewalk in front of its door).
            const glm::vec3 me = c.spot == OneOff::Spot::Garage || c.spot == OneOff::Spot::Yard ? spot + fwd * 6.5f
                                                                                                  : spot + glm::vec3(fwd.z, 0.0f, -fwd.x) * 3.5f;
            cs.dropPlayerAt(me.x, me.z, 0.0f);
            tick(1.0f);
            Car* car = carById(sys.wildCar(i));
            const bool here = car && glm::length(glm::vec2(car->current.position.x - spot.x, car->current.position.z - spot.z)) < 1.0f;
            there += here ? 1 : 0;
            if (!car) {
                stuck += std::string(" ") + c.id + "(none)";
                continue;
            }
            cs.putPlayerInCar(*car);
            SimInput go;
            go.drive.throttle = 0.55f;
            const glm::vec3 from = car->current.position;
            for (int k = 0; k < 150; ++k) {
                cs.update(go, Simulation::kStep);
                sys.update(cs, st, said);
            }
            const glm::vec3 d = car->current.position - from;
            // (The little electrics and the kei truck pull away slowly: well under way and still going counts.)
            const float ahead = glm::dot(glm::vec2(d.x, d.z), glm::vec2(fwd.x, fwd.z));
            const bool moved = (ahead > 5.0f || (ahead > 1.8f && car->vehicle->state().forwardSpeed > 1.5f)) && std::abs(d.y) < 1.0f;
            out += moved ? 1 : 0;
            if (!moved || !here) {
                char b[96];
                std::snprintf(b, sizeof b, "(%.1f m ahead, %.2f up, %.1f m/s, gear %d, rpm %.0f)", glm::dot(glm::vec2(d.x, d.z), glm::vec2(fwd.x, fwd.z)), d.y,
                              car->vehicle->state().forwardSpeed, car->vehicle->state().gear, car->vehicle->state().rpm);
                stuck += std::string(" ") + c.id + b;
            }
            const glm::vec2 street = marinaLayout(w).frame.centre + glm::vec2(0.0f, -20.0f);
            car->vehicle->teleport(glm::vec3(street.x, w.groundHeight(street) + 0.9f, street.y), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            tick(0.5f);
            kept += collectionFound(st, c) ? 1 : 0;
        }
        if (!stuck.empty())
            std::printf("    not at its spot or wouldn't drive out:%s\n", stuck.c_str());
        check(there == int(list.size()) - 1, "every car is at its spot when you walk up", there);
        check(out == int(list.size()) - 1, "and drives straight out (out of its garage or yard, or along its kerb)", out);
        check(kept == int(list.size()) - 1 && collectionFoundCount(st) == int(list.size()), "and every one is yours once it's in Marina Towers",
              collectionFoundCount(st));
    }


    // ---- Marina Towers' big-vehicle garage ----------------------------------------
    std::printf("Big-vehicle garage:\n");
    if (marinaPlacement(w)) {
        const auto& bays = marinaGarageBays(w);
        const TowerFrame F = marinaLayout(w).frame;
        int through = 0, longBays = 0, wash = 0, mine = 0, bigOnes = 0;
        for (const GarageBay& b : bays) {
            through += b.kind == GarageBay::Kind::PullThrough && b.length > 20.0f ? 1 : 0;
            longBays += b.kind == GarageBay::Kind::Long ? 1 : 0;
            wash += b.kind == GarageBay::Kind::Wash ? 1 : 0;
            mine += !b.reserved.empty() && b.reserved != "school-bus" ? 1 : 0;
        }
        for (const OneOff& c : collection())
            if (collectionModel(c) >= 0) {
                const CarDesign& d = carCatalogue()[size_t(collectionModel(c))];
                if (tooBigForTheCobs(d.length, d.width)) {
                    ++bigOnes;
                    float yaw = 0.0f;
                    const glm::vec3 at = collectionBay(w, c, &yaw);
                    check(inMarinaGarage(w, at + glm::vec3(0, 0.5f, 0)), (std::string("the ") + c.name + " has its bay down in the garage").c_str(), at.y);
                }
            }
        std::printf("  %zu bays: %d pull-through (26 m), %d long, %d wash; %d of the Collection's long cars\n", bays.size(), through, longBays, wash, mine);
        check(through >= 12 && longBays >= 4 && wash == 1, "pull-through bays for semis and buses, long bays, a wash bay", through);
        check(mine == bigOnes, "the Collection's cars too long for the cobs park down here", mine);
        check(marinaGarageReserved(w, "school-bus") >= 0, "the school bus has its own bay", marinaGarageReserved(w, "school-bus"));
        check(w.dugBelowSea({F.centre.x, F.centre.y}), "dug below the lake's level (no water drawn in it)", 0);
        const auto& wl = marinaLayout(w).banks[0];
        check(!wl.heights.empty() && std::abs(wl.heights.front() - garage::kFloor) < 0.01f && wl.labels.front().find("Garage") != std::string::npos,
              "both cobs' lifts come down to it", wl.heights.empty() ? 0.0 : wl.heights.front());

        Simulation::deterministic = true;
        Simulation gs(world);
        gs.spawnPlayer(F.local(0.0f, garage::kFloor + 0.1f, 18.0f), 0.0f);
        for (int i = 0; i < 30; ++i)
            gs.update(SimInput{}, Simulation::kStep);
        // The floor is under every bay, the ramp under its whole length.
        int floors = 0;
        for (const GarageBay& b : bays) {
            const auto hit = gs.physics().castRay(b.at + glm::vec3(0, 2.0f, 0), b.at - glm::vec3(0, 1.0f, 0));
            floors += hit.hit && std::abs(hit.point.y - b.at.y) < 0.1f ? 1 : 0;
        }
        check(floors == int(bays.size()), "every bay has the floor under it", floors);
        int ramp = 0, samples = 0;
        float steepest = 0.0f;
        for (float x = garage::kRampFoot; x <= garage::kRampStreet - 1.0f; x += 2.0f) {
            const glm::vec3 p = F.local(x, garageRampY(x), (garage::kNorth + garage::kRampSouth) * 0.5f);
            const auto hit = gs.physics().castRay(p + glm::vec3(0, 3.0f, 0), p - glm::vec3(0, 1.0f, 0));
            ++samples;
            ramp += hit.hit && std::abs(hit.point.y - p.y) < 0.1f ? 1 : 0;
            steepest = std::max(steepest, (garageRampY(x) - garageRampY(x + 1.0f)));
        }
        check(ramp == samples, "the ramp is solid all the way down", ramp);
        check(steepest < 0.15f, "and never steeper than 15% (rise per m)", steepest);
        std::printf("  (the ramp: %.1f m down over %.0f m, at most %.1f%%)\n", garageRampY(garage::kRampTop) - garage::kFloor, garage::kRampTop - garage::kRampFoot,
                    steepest * 100.0f);

        // A semi with a 53 ft trailer drives off the east street down the ramp and into the garage.
        Car* rig = gs.spawnRig(carModelWithLivery(Livery::SemiTractor), carModelWithLivery(Livery::DryVan), 7u,
                               F.local(garage::kRampStreet + 11.0f, -0.18f + 0.4f, (garage::kNorth + garage::kRampSouth) * 0.5f + 2.3f), -1.5707963f);
        check(rig != nullptr, "a semi and its trailer on the east street", rig ? 1 : 0);
        if (rig) {
            gs.putPlayerInCar(*rig);
            const float laneZ = F.centre.y + (garage::kNorth + garage::kRampSouth) * 0.5f + 2.3f;
            float lowest = 1e9f;
            int k = 0;
            for (; k < 60 * 60; ++k) {
                SimInput go;
                const glm::vec3 p = rig->current.position;
                const glm::vec3 v = (rig->current.position - rig->previous.position) / Simulation::kStep;
                const float speed = glm::length(glm::vec2(v.x, v.z));
                go.drive.throttle = speed < 4.0f ? 0.45f : 0.0f;
                go.drive.brake = speed > 5.5f ? 0.4f : 0.0f;
                go.drive.steer = std::clamp(0.25f * (p.z - laneZ) + 0.6f * v.z, -1.0f, 1.0f);
                gs.update(go, Simulation::kStep);
                lowest = std::min(lowest, p.y);
                if (p.x - F.centre.x < -20.0f)
                    break;
            }
            const Car* trailer = gs.cars().coupledTo(*rig);
            const glm::vec3 tp = trailer ? trailer->current.position : glm::vec3(0.0f);
            std::printf("  (the rig after %.1f s: tractor %.1f %.2f %.1f, trailer %.1f %.2f %.1f local)\n", float(k) / 60.0f, rig->current.position.x - F.centre.x,
                        rig->current.position.y - F.base, rig->current.position.z - F.centre.y, tp.x - F.centre.x, tp.y - F.base, tp.z - F.centre.y);
            check(rig->current.position.x - F.centre.x < -20.0f && std::abs(rig->current.position.y - (F.base + garage::kFloor)) < 1.5f,
                  "it drives down the ramp into the garage", rig->current.position.x - F.centre.x);
            check(trailer && inMarinaGarage(w, tp + glm::vec3(0, 0.3f, 0)), "its trailer with it, still coupled", trailer ? 1 : 0);
            check(rig->damage < 0.05f && (!trailer || trailer->damage < 0.05f), "without scraping a wall (damage)", rig->damage);
        }

        // A bus left in a bay is kept: saved, and back in its bay after a load.
        MarinaGarageKeeper keeper(w);
        std::vector<std::string> said;
        int bayNo = -1;
        for (size_t i = 0; i < bays.size(); ++i)
            if (bays[i].number == 7 && bays[i].reserved.empty())
                bayNo = int(i);
        const int busModel = carModelWithLivery(Livery::SchoolBus);
        Car* bus = gs.cars().spawn(busModel, 0u, bays[size_t(bayNo)].at + glm::vec3(0, 0.15f, 0), 0.0f);
        bool kept = false;
        for (int i = 0; i < 120 && !kept; ++i) {
            gs.update(SimInput{}, Simulation::kStep);
            kept = keeper.update(gs, said) || !keeper.kept().empty();
        }
        check(bus && keeper.kept().size() == 1 && keeper.kept()[0].bay == bayNo, "a bus left in bay 7 is kept", double(keeper.kept().size()));
        if (!said.empty())
            std::printf("    \"%s\"\n", said.back().c_str());
        std::ostringstream saved;
        keeper.save(saved);
        MarinaGarageKeeper loaded(w);
        std::istringstream lines(saved.str());
        for (std::string line; std::getline(lines, line);)
            loaded.loadLine(line);
        check(loaded.kept().size() == 1 && loaded.kept()[0].model == busModel, "saved and loaded", double(loaded.kept().size()));
        if (bus)
            gs.cars().remove(bus);
        for (int i = 0; i < 10; ++i) {
            gs.update(SimInput{}, Simulation::kStep);
            loaded.update(gs, said);
        }
        const Car* back = nullptr;
        for (const auto& c : gs.cars().cars())
            if (c->model == busModel)
                back = c.get();
        check(back && glm::length(back->current.position - bays[size_t(bayNo)].at) < 1.0f, "and back in its bay when you come by", back ? 1 : 0);
    }

    // ---- The building catalog (B3) ---------------------------------------------
    std::printf("Building catalog:\n");
    {
        using namespace sandbox::buildings;
        int uses[int(Use::Count)] = {}, access[int(Access::Count)] = {};
        int lots = 0, buildingsCounted = 0, stable = 0, industrialLots = 0, industrialMills = 0, downtownTall = 0,
            downtownWork = 0, garagesOnStreet = 0, garages = 0, houses = 0, houseGarages = 0, greyStone = 0, greys = 0, glassRight = 0, glassTowers = 0;
        bool shown[int(Use::Count)] = {}, shownAccess[int(Access::Count)] = {};
        const int n = w.blocksPerSide();
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban || b.district < 0)
                    continue; // Shy Town's own blocks
                for (const Lot& lot : b.lots) {
                    const BuildingInfo info = catalogEntry(b, lot);
                    const BuildingInfo again = catalogEntry(b, lot);
                    ++lots;
                    stable += info.use == again.use && info.access == again.access && info.plan == again.plan ? 1 : 0;
                    ++uses[int(info.use)];
                    if (info.use == Use::Place || info.use == Use::Yard)
                        continue;
                    if (info.use == Use::House) {
                        ++houses;
                        houseGarages += info.access == Access::BackGarage ? 1 : 0;
                    } else if (info.use != Use::CornerShop) { // shops: walk-in, every one
                        ++buildingsCounted;
                        ++access[int(info.access)];
                    }
                    if (b.style == DistrictKind::Industrial && !lot.house && lot.shop == ShopKind::None) {
                        ++industrialLots;
                        industrialMills += info.use == Use::Loft || info.use == Use::Warehouse || info.use == Use::OfficeTower ? 1 : 0;
                    }
                    if (b.style == DistrictKind::Downtown && info.floors >= 10) {
                        ++downtownTall;
                        downtownWork += info.use == Use::Office || info.use == Use::OfficeTower || info.use == Use::Hotel ? 1 : 0;
                    }
                    if (info.access == Access::BackGarage && info.use != Use::House) {
                        ++garages;
                        const bool loading = info.use == Use::Warehouse || info.use == Use::Loft;
                        garagesOnStreet += loading || info.sideStreet >= 0 ? 1 : 0;
                    }
                    if (info.use == Use::Greystone) {
                        ++greys;
                        greyStone += info.facade == Facade::Limestone ? 1 : 0;
                    }
                    if (info.glass) {
                        ++glassTowers;
                        glassRight += info.use == Use::OfficeTower && info.access != Access::BackGarage ? 1 : 0;
                    }
                    if (std::getenv("REDLINE_CATALOG_EXAMPLES") && (!shown[int(info.use)] || !shownAccess[int(info.access)]) &&
                        b.style != DistrictKind::Downtown) {
                        shown[int(info.use)] = shownAccess[int(info.access)] = true;
                        std::printf("    e.g. %s, %s, %d floors: lot %.0f %.0f .. %.0f %.0f (side street %d)\n", useName(info.use),
                                    accessName(info.access), info.floors, lot.x0, lot.z0, lot.x1, lot.z1, info.sideStreet);
                    }
                }
            }
        const auto share = [&](Access a) { return double(access[int(a)]) / std::max(1, buildingsCounted); };
        for (int u = 0; u < int(Use::Count); ++u)
            std::printf("    %-17s %d\n", useName(Use(u)), uses[u]);
        for (int a = 0; a < int(Access::Count); ++a)
            std::printf("    access %-12s %.1f%% (city buildings; houses and shops aside)\n", accessName(Access(a)), 100.0 * share(Access(a)));
        check(lots > 2000, "Shy Town's lots are all catalogued", lots);
        check(stable == lots, "every entry is the same every time it's asked", lots - stable);
        check(share(Access::Exterior) > 0.35, "most buildings you only see from outside (share)", share(Access::Exterior));
        check(share(Access::RoofOnly) > 0.08 && share(Access::RoofOnly) < 0.35, "plenty you can get up onto the roof of (share)",
              share(Access::RoofOnly));
        check(share(Access::BackGarage) > 0.03 && share(Access::BackGarage) < 0.25, "some with a garage or loading bay (share)",
              share(Access::BackGarage));
        check(share(Access::Interior) > 0.05 && share(Access::Interior) < 0.3, "and plenty with an interior of their own (share)",
              share(Access::Interior));
        check(houses > 0 && houseGarages > houses / 5 && houseGarages < houses / 2, "a good share of houses have a garage (share)",
              double(houseGarages) / std::max(1, houses));
        check(garages > 0 && garagesOnStreet == garages, "every garage door opens onto a street", garages - garagesOnStreet);
        check(industrialLots > 0 && industrialMills > industrialLots * 0.8, "the industrial belt is lofts and warehouses (share)",
              double(industrialMills) / std::max(1, industrialLots));
        check(downtownTall > 0 && downtownWork > downtownTall / 2, "downtown's tall buildings are mostly offices and hotels (share)",
              double(downtownWork) / std::max(1, downtownTall));
        check(greys > 0 && greyStone == greys, "greystones are stone-fronted", greys - greyStone);
        check(glassTowers > 0 && glassRight == glassTowers, "glass towers are offices, no garage doors in the glass", glassTowers - glassRight);
        check(uses[int(Use::TwoFlat)] > uses[int(Use::Apartments)], "two-flats outnumber high-rise flats", uses[int(Use::TwoFlat)]);
        check(roomCode(Room::Hotel, 0.999f) < 5.0f && roomCode(Room::Flat, 0.0f) > 0.0f && roomCode(Room::Flat, 1.0f) < 1.0f,
              "room codes keep their kind (the whole part) and seed apart", roomCode(Room::Hotel, 0.999f));
    }

    std::printf("%s (%d failed)\n", g_failures == 0 ? "All tower checks passed" : "TOWER CHECKS FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
