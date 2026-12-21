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
#include "ShyTown.h"
#include <cstdlib>
#include "buildings/Catalog.h"
#include "buildings/NeonPlan.h"
#include "props/RoofProps.h"
#include "props/WallLights.h"
#include "props/BackLots.h"
#include "props/Shopfronts.h"
#include "props/Fences.h"
#include "props/LoadingBays.h"
#include "props/Farms.h"
#include "StreetProps.h"
#include "city/Zones.h"
#include "Population.h"
#include "ShyTown.h"
#include "IndustrialYards.h"
#include "WorldMeshes.h"
#include "buildings/Elevator.h"
#include "buildings/TowerSystem.h"
#include "buildings/WheeliesTower.h"
#include "buildings/MarinaPity.h"
#include "buildings/Collection.h"
#include "buildings/CollectionView.h"
#include "CarModels.h"
#include "Cars.h"
#include "story/StoryState.h"
#include <set>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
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


    std::printf("The Collection:\n");
    if (marinaPlacement(w)) {
        const auto& list = collection();
        std::set<std::string> ids, plaques;
        std::set<std::pair<int, int>> bays;
        int models = 0, hides = 0, onStreet = 0;
        std::vector<glm::vec3> spots;
        for (const OneOff& c : list) {
            ids.insert(c.id);
            plaques.insert(c.plaque);
            bays.insert({c.turn, c.bay});
            models += collectionModel(c) >= 0 ? 1 : 0;
            glm::vec3 at;
            float yaw = 0.0f;
            if (collectionHideout(w, c, at, yaw)) {
                ++hides;
                onStreet += w.roadX(w.blockX(at.x), w.blockZ(at.z + w.roadWidth())) == RoadKind::Street ? 1 : 0;
                spots.push_back(at);
            }
        }
        check(list.size() == 24, "24 one-off cars", double(list.size()));
        check(ids.size() == list.size() && plaques.size() == list.size(), "each its own name and plaque", double(ids.size()));
        check(bays.size() == list.size(), "each its own bay", double(bays.size()));
        check(models == int(list.size()), "every car's slug names a catalogue model", models);
        check(slugOf("Hondon't", "Civic Duty") == "hondont-civic-duty" && slugOf("Porch", "912 Carrion") == "porch-912-carrion" &&
                  slugOf("Fraud", "F-1500") == "fraud-f-1500",
              "slugs follow the cars thread's rule", 1);
        check(hides == int(list.size()) && onStreet == hides, "every car waits at a kerb on a street", onStreet);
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

        // Find one: it's waiting at its kerb; drive it into Marina Pity.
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
              "it's parked at its kerb when you come by", wild ? 1 : 0);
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
            check(collectionFound(st, first), "driven into Marina Pity: it's in The Collection", collectionFound(st, first) ? 1 : 0);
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

    // ---- Neon (where the signs go) ------------------------------------------------
    std::printf("Neon:\n");
    {
        using namespace sandbox::buildings;
        int total = 0, failing = 0, onWall = 0, inFront = 0, named = 0, mounts[int(NeonMount::Count)] = {},
            bizs[int(NeonBiz::Count)] = {}, stable = 0, blocks = 0;
        std::map<std::string, int> perDistrict, failPerDistrict;
        const int n = w.blocksPerSide();
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban || b.district < 0)
                    continue;
                ++blocks;
                const std::vector<NeonSpot> spots = neonSpots(b);
                const std::vector<NeonSpot> again = neonSpots(b);
                stable += spots.size() == again.size() && (spots.empty() || spots[0].text == again[0].text) ? 1 : 0;
                const std::string id = sandbox::shytown::districts()[size_t(b.district)].id;
                for (const NeonSpot& s : spots) {
                    if (const char* ex = std::getenv("REDLINE_NEON_EXAMPLES"); ex && (id == ex || (std::string(ex) == "1" && mounts[int(s.mount)] < 3)))
                        std::printf("    e.g. %s %s \"%s\" in %s at %.1f %.1f %.1f facing %.0f %.0f\n", neonMountName(s.mount),
                                    neonBizName(s.biz), s.text.c_str(), id.c_str(), s.centre.x, s.centre.y, s.centre.z, s.out.x, s.out.z);
                    ++total;
                    ++mounts[int(s.mount)];
                    ++bizs[int(s.biz)];
                    ++perDistrict[id];
                    const bool bad = s.state == redline::neon::State::Flicker || s.state == redline::neon::State::Failing ||
                                     s.state == redline::neon::State::Dead;
                    failing += bad ? 1 : 0;
                    failPerDistrict[id] += bad ? 1 : 0;
                    named += s.text.empty() ? 0 : 1;
                    const Lot& lot = b.lots[size_t(s.lot)];
                    // On (or just off) the lot's street wall, facing the street.
                    const glm::vec2 c{s.centre.x, s.centre.z};
                    const float off = std::max({lot.x0 - c.x, c.x - lot.x1, lot.z0 - c.y, c.y - lot.z1, 0.0f});
                    onWall += off < 0.2f || s.mount == NeonMount::Window ? 1 : 0;
                    const glm::vec2 mid{(b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f};
                    inFront += glm::dot(glm::vec2(s.out.x, s.out.z), c - mid) > 0.0f ? 1 : 0;
                }
            }
        for (int m = 0; m < int(NeonMount::Count); ++m)
            std::printf("    %-8s %d\n", neonMountName(NeonMount(m)), mounts[m]);
        for (int k = 0; k < int(NeonBiz::Count); ++k)
            if (bizs[k])
                std::printf("    %-13s %d\n", neonBizName(NeonBiz(k)), bizs[k]);
        const auto per = [&](const char* id) { return double(perDistrict[id]); };
        std::printf("    signs: upturn %.0f, lantern %.0f, gold %.0f, wicker %.0f, bronze %.0f, cragmore %.0f\n", per("upturn"),
                    per("lantern"), per("gold"), per("wicker"), per("bronze"), per("cragmore"));
        check(total > 1500, "Shy Town is full of neon (signs)", total);
        check(stable == blocks, "every block's signs are the same every time", blocks - stable);
        check(named == total, "every sign says something", total - named);
        check(onWall == total, "every sign is on its building's wall", total - onWall);
        check(inFront == total, "and faces the street", total - inFront);
        check(mounts[int(NeonMount::Marquee)] >= 10 && mounts[int(NeonMount::Rooftop)] >= 20 && mounts[int(NeonMount::Blade)] > 200,
              "theatre marquees, rooftop signs and plenty of blades", mounts[int(NeonMount::Marquee)]);
        check(bizs[int(NeonBiz::Motel)] >= 5 && bizs[int(NeonBiz::Club)] >= 10 && bizs[int(NeonBiz::Diner)] >= 10,
              "motels, clubs and diners all lit", bizs[int(NeonBiz::Motel)]);
        check(double(failing) / std::max(1, total) > 0.03 && double(failing) / std::max(1, total) < 0.15,
              "a few dying tubes, not everywhere (share)", double(failing) / std::max(1, total));
        check(failPerDistrict["bronze"] > failPerDistrict["gold"], "the tired arterials flicker more than the glamorous strip",
              failPerDistrict["bronze"] - failPerDistrict["gold"]);
        // Lantern Quarter is the densest per block, Gold Shore's strip and the Upturn row next.
        check(perDistrict["lantern"] > 0 && perDistrict["upturn"] > 0 && perDistrict["gold"] > 0 && perDistrict["wicker"] > 0,
              "the neon districts are lit", perDistrict["lantern"]);
    }

    // ---- Rooftop kit (what stands on the roofs) ----------------------------------
    std::printf("Rooftop kit:\n");
    {
        using namespace sandbox::props;
        int roofs = 0, props = 0, onRoof = 0, clearOfEachOther = 0, stable = 0, blocks = 0, kinds[int(KitProp::Count)] = {};
        int bare = 0;
        const int n = w.blocksPerSide();
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban)
                    continue;
                ++blocks;
                std::vector<sandbox::RoofTop> tops;
                sandbox::roofTops(b, w.settings().kerbHeight, tops);
                std::vector<PlacedProp> placed, again;
                roofPropsForBlock(w, bx, bz, placed);
                roofPropsForBlock(w, bx, bz, again);
                stable += placed.size() == again.size() && (placed.empty() || placed[0].position == again[0].position) ? 1 : 0;
                roofs += int(tops.size());
                props += int(placed.size());
                std::vector<int> perRoof(tops.size(), 0);
                for (size_t i = 0; i < placed.size(); ++i) {
                    const PlacedProp& p = placed[i];
                    ++kinds[int(p.id)];
                    for (size_t r = 0; r < tops.size(); ++r)
                        if (p.position.x > tops[r].min.x && p.position.x < tops[r].max.x && p.position.z > tops[r].min.y &&
                            p.position.z < tops[r].max.y && std::abs(p.position.y - tops[r].y) < 0.1f) {
                            ++onRoof;
                            ++perRoof[r];
                            break;
                        }
                    glm::vec3 lo, hi, lo2, hi2;
                    bool clear = true;
                    if (kitPropCollider(p, lo, hi))
                        for (size_t j = 0; j < placed.size(); ++j)
                            if (j != i && kitPropCollider(placed[j], lo2, hi2) && lo.x < hi2.x - 0.05f && lo2.x < hi.x - 0.05f &&
                                lo.z < hi2.z - 0.05f && lo2.z < hi.z - 0.05f)
                                clear = false;
                    clearOfEachOther += clear ? 1 : 0;
                }
                for (int c : perRoof)
                    bare += c == 0 ? 1 : 0;
            }
        if (const char* at = std::getenv("REDLINE_ROOF_AT")) { // "x z": what's on the roofs round there
            float x = 0, z = 0;
            std::sscanf(at, "%f %f", &x, &z);
            const int bx = int(std::floor((x - w.origin().x) / w.pitch())), bz = int(std::floor((z - w.origin().y) / w.pitch()));
            std::vector<sandbox::RoofTop> tops;
            sandbox::roofTops(w.planBlock(bx, bz), w.settings().kerbHeight, tops);
            std::vector<PlacedProp> placed;
            roofPropsForBlock(w, bx, bz, placed);
            for (const sandbox::RoofTop& r : tops)
                std::printf("    roof %.0f..%.0f x %.0f..%.0f at %.1f m, %d floors, use %d, %zu taken\n", r.min.x, r.max.x, r.min.y,
                            r.max.y, r.y, r.floors, int(r.use), r.taken.size());
            for (const PlacedProp& p : placed)
                std::printf("    %s at %.1f %.1f %.1f\n", kitPropInfo(p.id).name, p.position.x, p.position.y, p.position.z);
        }
        for (int k = 0; k <= int(KitProp::PipeRun); ++k)
            std::printf("    %-15s %d\n", kitPropInfo(KitProp(k)).name, kinds[k]);
        std::printf("    %d props on %d roofs in %d blocks (%.1f a roof), %d roofs bare\n", props, roofs, blocks,
                    double(props) / std::max(roofs, 1), bare);
        check(props > roofs * 4, "the city's roofs are busy (props per roof)", double(props) / std::max(roofs, 1));
        check(onRoof == props, "every rooftop prop stands on its roof", props - onRoof);
        check(clearOfEachOther == props, "none stand in each other", props - clearOfEachOther);
        check(stable == blocks, "every block's roofs are the same every time", blocks - stable);
        check(bare * 20 < roofs, "hardly a bare roof", bare);
        check(kinds[int(KitProp::RtuLarge)] > 50 && kinds[int(KitProp::Condenser)] > 500 && kinds[int(KitProp::ExhaustFan)] > 50 &&
                  kinds[int(KitProp::Skylight)] > 50,
              "AC units, condensers, kitchen fans and skylights all over", kinds[int(KitProp::ExhaustFan)]);
    }

    std::printf("Wall lights:\n");
    {
        using namespace sandbox::props;
        int total = 0, onWall = 0, stable = 0, blocks = 0, lit = 0, kinds[int(KitProp::Count)] = {};
        const int n = w.blocksPerSide();
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban)
                    continue;
                ++blocks;
                std::vector<PlacedProp> placed, again;
                wallLightsForBlock(w, bx, bz, placed);
                wallLightsForBlock(w, bx, bz, again);
                stable += placed.size() == again.size() && (placed.empty() || placed.back().position == again.back().position) ? 1 : 0;
                for (const PlacedProp& p : placed) {
                    ++total;
                    ++kinds[int(p.id)];
                    lit += kitPropGlow(p.id) ? 1 : 0;
                    // On a wall: right on the edge of some lot's footprint (or a house's walls), facing out of it.
                    bool on = false;
                    for (const Lot& lot : b.lots) {
                        const bool edgeX = (std::abs(p.position.x - lot.x0) < 0.05f || std::abs(p.position.x - lot.x1) < 0.05f) &&
                                           p.position.z > lot.z0 - 0.05f && p.position.z < lot.z1 + 0.05f;
                        const bool edgeZ = (std::abs(p.position.z - lot.z0) < 0.05f || std::abs(p.position.z - lot.z1) < 0.05f) &&
                                           p.position.x > lot.x0 - 0.05f && p.position.x < lot.x1 + 0.05f;
                        const bool inside = p.position.x > lot.x0 - 0.1f && p.position.x < lot.x1 + 0.1f && p.position.z > lot.z0 - 0.1f &&
                                            p.position.z < lot.z1 + 0.1f;
                        on = on || edgeX || edgeZ || (lot.house && inside);
                    }
                    onWall += on ? 1 : 0;
                }
            }
        for (int k = int(KitProp::WallPack); k <= int(KitProp::Floodlight); ++k)
            std::printf("    %-15s %d\n", kitPropInfo(KitProp(k)).name, kinds[k]);
        std::printf("    %d wall lights in %d blocks\n", total, blocks);
        check(total > blocks * 8, "the streets and alleys are lit (lights per block)", double(total) / std::max(blocks, 1));
        check(onWall == total, "every wall light is on a wall", total - onWall);
        check(lit == total, "every one gives light", total - lit);
        check(stable == blocks, "every block's lights are the same every time", blocks - stable);
        check(kinds[int(KitProp::Gooseneck)] > 500 && kinds[int(KitProp::Sconce)] > 1000 && kinds[int(KitProp::WallPack)] > 1000 &&
                  kinds[int(KitProp::Floodlight)] > 100,
              "shop goosenecks, door lanterns, wall packs and yard floods", kinds[int(KitProp::Gooseneck)]);
    }


    // ---- Bins and back lots (PK4) -------------------------------------------------
    std::printf("Bins:\n");
    {
        using namespace sandbox::props;
        int total = 0, outside = 0, inBlock = 0, clearOfEachOther = 0, facingOut = 0, onGround = 0, stable = 0, blocks = 0;
        int kinds[int(KitProp::Count)] = {};
        const float kerb = w.settings().kerbHeight;
        const int n = w.blocksPerSide();
        const char* at = std::getenv("REDLINE_BINS_AT"); // "x z": print what's behind the buildings round there
        float atX = 0, atZ = 0;
        if (at)
            std::sscanf(at, "%f %f", &atX, &atZ);
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban || b.lots.empty())
                    continue;
                ++blocks;
                std::vector<PlacedProp> placed, again;
                backLotPropsForBlock(w, bx, bz, placed);
                backLotPropsForBlock(w, bx, bz, again);
                stable += placed.size() == again.size() && (placed.empty() || placed.back().position == again.back().position) ? 1 : 0;
                // The block inside its kerbs: the lots and the sidewalk round them.
                const float bx0 = b.x0, bz0 = b.z0, bx1 = b.x1, bz1 = b.z1;
                for (size_t i = 0; i < placed.size(); ++i) {
                    const PlacedProp& p = placed[i];
                    ++total;
                    ++kinds[int(p.id)];
                    onGround += std::abs(p.position.y - kerb) < 0.01f ? 1 : 0;
                    // Not standing in any building, and turned away from the nearest one's wall.
                    bool clearOfBuildings = true;
                    float nearest = 1e9f;
                    glm::vec2 centre{0.0f};
                    // Its footprint, turned with it (the same box the colliders use, for the ones that don't collide too).
                    const auto box = [](const PlacedProp& q, glm::vec3& lo, glm::vec3& hi) {
                        const glm::vec3 s = kitPropInfo(q.id).size;
                        const float c = std::abs(std::cos(q.yaw)), n = std::abs(std::sin(q.yaw));
                        const glm::vec3 h{0.5f * (s.x * c + s.z * n), 0.0f, 0.5f * (s.x * n + s.z * c)};
                        lo = q.position - h, hi = q.position + h + glm::vec3(0.0f, s.y, 0.0f);
                    };
                    glm::vec3 lo, hi;
                    box(p, lo, hi);
                    for (const Lot& lot : b.lots) {
                        if (lot.place != sandbox::PlaceId::None || lot.utility || sandbox::lotRemoved(lot.seed) || sandbox::isYardLot(b, lot))
                            continue;
                        float x0 = lot.x0, z0 = lot.z0, x1 = lot.x1, z1 = lot.z1;
                        if (lot.house) {
                            const sandbox::HouseShape h = sandbox::houseShape(lot);
                            x0 = h.x0, z0 = h.z0, x1 = h.x1, z1 = h.z1;
                        }
                        if (lo.x < x1 - 0.05f && hi.x > x0 + 0.05f && lo.z < z1 - 0.05f && hi.z > z0 + 0.05f)
                            clearOfBuildings = false;
                        const float dx = std::max({x0 - p.position.x, 0.0f, p.position.x - x1});
                        const float dz = std::max({z0 - p.position.z, 0.0f, p.position.z - z1});
                        if (dx * dx + dz * dz < nearest) {
                            nearest = dx * dx + dz * dz;
                            centre = {std::clamp(p.position.x, x0, x1), std::clamp(p.position.z, z0, z1)};
                        }
                    }
                    outside += clearOfBuildings ? 1 : 0;
                    inBlock += lo.x > bx0 && hi.x < bx1 && lo.z > bz0 && hi.z < bz1 ? 1 : 0;
                    const glm::vec2 front{std::sin(p.yaw), std::cos(p.yaw)};
                    const glm::vec2 away = glm::vec2(p.position.x, p.position.z) - centre;
                    facingOut += p.id == KitProp::ShoppingCart || glm::dot(front, away) > 0.0f ? 1 : 0;
                    glm::vec3 lo2, hi2;
                    bool clear = true;
                    for (size_t j = 0; j < placed.size(); ++j)
                        if (j != i && (box(placed[j], lo2, hi2), true) && lo.x < hi2.x - 0.05f && lo2.x < hi.x - 0.05f &&
                            lo.z < hi2.z - 0.05f && lo2.z < hi.z - 0.05f)
                            clear = false;
                    clearOfEachOther += clear ? 1 : 0;
                    if (at && std::abs(p.position.x - atX) < 40.0f && std::abs(p.position.z - atZ) < 40.0f)
                        std::printf("    %s at %.1f %.1f %.1f yaw %.2f\n", kitPropInfo(p.id).name, p.position.x, p.position.y,
                                    p.position.z, p.yaw);
                }
            }
        for (int k = int(KitProp::GarbageCart); k <= int(KitProp::TyreStack); ++k)
            std::printf("    %-15s %d\n", kitPropInfo(KitProp(k)).name, kinds[k]);
        std::printf("    %d back-lot props in %d blocks\n", total, blocks);
        check(total > blocks * 6, "the backs of the buildings are lived in (props per block)", double(total) / std::max(blocks, 1));
        check(onGround == total, "every one stands on the ground", total - onGround);
        check(inBlock == total, "every one stays in its block, off the street", total - inBlock);
        check(outside == total, "none stand inside a building", total - outside);
        check(clearOfEachOther == total, "none stand in each other", total - clearOfEachOther);
        check(facingOut == total, "carts and piles face out from their wall", total - facingOut);
        check(stable == blocks, "every block's back lots are the same every time", blocks - stable);
        check(kinds[int(KitProp::GarbageCart)] > 2000 && kinds[int(KitProp::RecyclingCart)] > 1000 && kinds[int(KitProp::BagPile)] > 300 &&
                  kinds[int(KitProp::RollOff)] > 20 && kinds[int(KitProp::RollOff)] * 20 < total,
              "black and blue carts everywhere, bag piles behind shops, a few roll-offs", kinds[int(KitProp::RollOff)]);
    }


    // ---- Shopfronts and coin-op (PK6) ----------------------------------------------
    std::printf("Shopfronts:\n");
    {
        using namespace sandbox::props;
        int total = 0, onGround = 0, inBlock = 0, outside = 0, clear = 0, clearOfStreet = 0, doorsClear = 0, facingOut = 0, stable = 0,
            blocks = 0, shops = 0, dressed = 0;
        int kinds[int(KitProp::Count)] = {};
        const float kerb = w.settings().kerbHeight;
        const int n = w.blocksPerSide();
        const auto box = [](const PlacedProp& q, glm::vec3& lo, glm::vec3& hi) {
            const glm::vec3 s = kitPropInfo(q.id).size;
            const float c = std::abs(std::cos(q.yaw)), sn = std::abs(std::sin(q.yaw));
            const glm::vec3 h{0.5f * (s.x * c + s.z * sn), 0.0f, 0.5f * (s.x * sn + s.z * c)};
            lo = q.position - h, hi = q.position + h + glm::vec3(0.0f, s.y, 0.0f);
        };
        const auto overlap = [](const glm::vec3& a0, const glm::vec3& a1, const glm::vec3& b0, const glm::vec3& b1) {
            return a0.x < b1.x - 0.05f && b0.x < a1.x - 0.05f && a0.z < b1.z - 0.05f && b0.z < a1.z - 0.05f;
        };
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban || b.lots.empty())
                    continue;
                ++blocks;
                std::vector<PlacedProp> placed, again, others;
                shopfrontPropsForBlock(w, bx, bz, placed);
                shopfrontPropsForBlock(w, bx, bz, again);
                stable += placed.size() == again.size() && (placed.empty() || placed.back().position == again.back().position) ? 1 : 0;
                backLotPropsForBlock(w, bx, bz, others);
                std::vector<sandbox::StreetProp> street;
                sandbox::streetPropsForBlock(w, bx, bz, street);
                // The shops, and whether anything stands outside each.
                for (const Lot& lot : b.lots) {
                    if (lot.shop == sandbox::ShopKind::None || lot.place != sandbox::PlaceId::None || sandbox::lotRemoved(lot.seed))
                        continue;
                    ++shops;
                    bool any = false;
                    for (const PlacedProp& p : placed)
                        any = any || (p.position.x > lot.x0 - 2.0f && p.position.x < lot.x1 + 2.0f && p.position.z > lot.z0 - 2.0f &&
                                      p.position.z < lot.z1 + 2.0f);
                    dressed += any ? 1 : 0;
                }
                for (size_t i = 0; i < placed.size(); ++i) {
                    const PlacedProp& p = placed[i];
                    ++total;
                    ++kinds[int(p.id)];
                    // REDLINE_SHOPFRONT_EXAMPLES=1: where the first few of each kind stand (for screenshots).
                    if (std::getenv("REDLINE_SHOPFRONT_EXAMPLES") && kinds[int(p.id)] <= 4)
                        std::printf("    %s at %.1f %.1f yaw %.2f (%s)\n", kitPropInfo(p.id).name, p.position.x, p.position.z, p.yaw,
                                    sandbox::zoneAt(w, {p.position.x, p.position.z}).name());
                    onGround += std::abs(p.position.y - kerb) < 0.01f ? 1 : 0;
                    glm::vec3 lo, hi, lo2, hi2;
                    box(p, lo, hi);
                    inBlock += lo.x > b.x0 && hi.x < b.x1 && lo.z > b.z0 && hi.z < b.z1 ? 1 : 0;
                    bool clearOfBuildings = true, doorClear = true;
                    float nearest = 1e9f;
                    glm::vec2 centre{0.0f};
                    for (const Lot& lot : b.lots) {
                        if (lot.place != sandbox::PlaceId::None || lot.utility || sandbox::lotRemoved(lot.seed) || sandbox::isYardLot(b, lot))
                            continue;
                        if (lo.x < lot.x1 - 0.05f && hi.x > lot.x0 + 0.05f && lo.z < lot.z1 - 0.05f && hi.z > lot.z0 + 0.05f)
                            clearOfBuildings = false;
                        const float dx = std::max({lot.x0 - p.position.x, 0.0f, p.position.x - lot.x1});
                        const float dz = std::max({lot.z0 - p.position.z, 0.0f, p.position.z - lot.z1});
                        if (dx * dx + dz * dz < nearest) {
                            nearest = dx * dx + dz * dz;
                            centre = {std::clamp(p.position.x, lot.x0, lot.x1), std::clamp(p.position.z, lot.z0, lot.z1)};
                        }
                        if (lot.shop != sandbox::ShopKind::None) {
                            // The door: the middle of the front, 1.2 m wide; keep 0.4 m either side of it clear.
                            const glm::vec2 mid{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
                            const glm::vec2 door = lot.facing == 0 ? glm::vec2(mid.x, lot.z0) : lot.facing == 1 ? glm::vec2(mid.x, lot.z1)
                                                 : lot.facing == 2 ? glm::vec2(lot.x0, mid.y) : glm::vec2(lot.x1, mid.y);
                            const glm::vec3 d0{door.x - 1.0f, 0.0f, door.y - 1.0f}, d1{door.x + 1.0f, 0.0f, door.y + 1.0f};
                            if (overlap(lo, hi, d0, d1))
                                doorClear = false;
                        }
                    }
                    outside += clearOfBuildings ? 1 : 0;
                    doorsClear += doorClear ? 1 : 0;
                    const glm::vec2 front{std::sin(p.yaw), std::cos(p.yaw)};
                    facingOut += glm::dot(front, glm::vec2(p.position.x, p.position.z) - centre) > 0.0f ? 1 : 0;
                    bool ok = true;
                    for (size_t j = 0; j < placed.size(); ++j)
                        if (j != i && (box(placed[j], lo2, hi2), overlap(lo, hi, lo2, hi2)))
                            ok = false;
                    for (const PlacedProp& o : others)
                        if ((box(o, lo2, hi2), overlap(lo, hi, lo2, hi2)))
                            ok = false;
                    clear += ok ? 1 : 0;
                    bool okStreet = true;
                    for (const sandbox::StreetProp& sp : street)
                        if (sp.kind != sandbox::StreetPropKind::Manhole && sandbox::streetPropCollider(sp, lo2, hi2) && overlap(lo, hi, lo2, hi2))
                            okStreet = false;
                    clearOfStreet += okStreet ? 1 : 0;
                }
            }
        for (int k = int(KitProp::VendingSoda); k < int(KitProp::Count); ++k)
            std::printf("    %-15s %d\n", kitPropInfo(KitProp(k)).name, kinds[k]);
        std::printf("    %d props outside %d of %d shops, in %d blocks\n", total, dressed, shops, blocks);
        check(dressed * 10 > shops * 6, "most shops have something outside", double(dressed) / std::max(shops, 1));
        check(onGround == total, "every one stands on the sidewalk", total - onGround);
        check(inBlock == total, "every one stays off the road", total - inBlock);
        check(outside == total, "none stand inside a building", total - outside);
        check(doorsClear == total, "the shop doors are left clear", total - doorsClear);
        check(clear == total, "none stand in each other or the back-lot props", total - clear);
        check(clearOfStreet == total, "none stand in the street furniture", total - clearOfStreet);
        check(facingOut == total, "every one faces the street", total - facingOut);
        check(stable == blocks, "every shop front is the same every time", blocks - stable);
        check(kinds[int(KitProp::IceChest)] > 200 && kinds[int(KitProp::VendingSoda)] > 200 && kinds[int(KitProp::CafeSet)] > 100 &&
                  kinds[int(KitProp::Planter)] > 100 && kinds[int(KitProp::DonationBin)] > 5,
              "ice chests and drink machines at corner stores, diner tables, boutique planters", kinds[int(KitProp::IceChest)]);
    }

    // ---- Loading bays (prop kit PK7) ----------------------------------------------------
    std::printf("Loading bays:\n");
    {
        using namespace sandbox::props;
        int total = 0, bays = 0, dressed = 0, onGround = 0, inBlock = 0, outside = 0, bayClear = 0, clear = 0, clearOfStreet = 0,
            stable = 0, blocks = 0;
        int kinds[int(KitProp::Count)] = {};
        const float kerb = w.settings().kerbHeight;
        const int n = w.blocksPerSide();
        const auto box = [](const PlacedProp& q, glm::vec2& lo, glm::vec2& hi) {
            const glm::vec3 s = kitPropInfo(q.id).size;
            const float c = std::abs(std::cos(q.yaw)), sn = std::abs(std::sin(q.yaw));
            const glm::vec2 h{0.5f * (s.x * c + s.z * sn), 0.5f * (s.x * sn + s.z * c)};
            lo = glm::vec2(q.position.x, q.position.z) - h, hi = glm::vec2(q.position.x, q.position.z) + h;
        };
        const auto overlap = [](glm::vec2 a0, glm::vec2 a1, glm::vec2 b0, glm::vec2 b1) {
            return a0.x < b1.x - 0.02f && b0.x < a1.x - 0.02f && a0.y < b1.y - 0.02f && b0.y < a1.y - 0.02f;
        };
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban || b.lots.empty())
                    continue;
                std::vector<PlacedProp> placed, again, others;
                loadingBayPropsForBlock(w, bx, bz, placed);
                loadingBayPropsForBlock(w, bx, bz, again);
                std::vector<sandbox::GarageOpening> openings;
                for (const Lot& lot : b.lots) {
                    sandbox::GarageOpening g;
                    if (sandbox::garageOpeningFor(b, lot, g) && g.loading)
                        openings.push_back(g);
                }
                if (openings.empty())
                    continue;
                ++blocks;
                bays += int(openings.size());
                stable += placed.size() == again.size() && (placed.empty() || placed.back().position == again.back().position) ? 1 : 0;
                backLotPropsForBlock(w, bx, bz, others);
                shopfrontPropsForBlock(w, bx, bz, others);
                std::vector<sandbox::StreetProp> street;
                sandbox::streetPropsForBlock(w, bx, bz, street);
                for (const sandbox::GarageOpening& g : openings) {
                    bool any = false;
                    for (const PlacedProp& p : placed)
                        any = any || glm::length(glm::vec2(p.position.x, p.position.z) - g.centre()) < 10.0f;
                    dressed += any ? 1 : 0;
                }
                for (size_t i = 0; i < placed.size(); ++i) {
                    const PlacedProp& p = placed[i];
                    ++total;
                    ++kinds[int(p.id)];
                    if (std::getenv("REDLINE_BAY_EXAMPLES") && kinds[int(p.id)] <= 3)
                        std::printf("    %s at %.1f %.1f yaw %.2f\n", kitPropInfo(p.id).name, p.position.x, p.position.z, p.yaw);
                    onGround += std::abs(p.position.y - kerb) < 0.01f ? 1 : 0;
                    glm::vec2 lo, hi, lo2, hi2;
                    box(p, lo, hi);
                    inBlock += lo.x > b.x0 && hi.x < b.x1 && lo.y > b.z0 && hi.y < b.z1 ? 1 : 0;
                    bool out = true;
                    for (const Lot& lot : b.lots)
                        if (lot.place == sandbox::PlaceId::None && !lot.utility && !sandbox::lotRemoved(lot.seed) && !sandbox::isYardLot(b, lot) &&
                            !lot.house && overlap(lo, hi, {lot.x0, lot.z0}, {lot.x1, lot.z1}))
                            out = false;
                    outside += out ? 1 : 0;
                    // The bay and a truck's width out from it stay clear.
                    bool open = true;
                    for (const sandbox::GarageOpening& g : openings) {
                        const glm::vec2 a = g.origin + g.t * (g.along - g.width * 0.5f - 0.3f), c = g.origin + g.t * (g.along + g.width * 0.5f + 0.3f) + g.n * 4.0f;
                        if (overlap(lo, hi, glm::min(a, c), glm::max(a, c)))
                            open = false;
                    }
                    bayClear += open ? 1 : 0;
                    bool ok = true;
                    for (size_t j = 0; j < placed.size(); ++j)
                        if (j != i && (box(placed[j], lo2, hi2), overlap(lo, hi, lo2, hi2)))
                            ok = false;
                    for (const PlacedProp& o : others)
                        if ((box(o, lo2, hi2), overlap(lo, hi, lo2, hi2)))
                            ok = false;
                    clear += ok ? 1 : 0;
                    bool okStreet = true;
                    for (const sandbox::StreetProp& sp : street) {
                        glm::vec3 a, c;
                        if (sp.kind == sandbox::StreetPropKind::TrashBags)
                            a = sp.position - glm::vec3(0.6f), c = sp.position + glm::vec3(0.6f);
                        else if (sp.kind == sandbox::StreetPropKind::Manhole || !sandbox::streetPropCollider(sp, a, c))
                            continue;
                        if (overlap(lo, hi, {a.x, a.z}, {c.x, c.z}))
                            okStreet = false;
                    }
                    clearOfStreet += okStreet ? 1 : 0;
                }
            }
        for (int k = int(KitProp::PalletJack); k < int(KitProp::Count); ++k)
            std::printf("    %-15s %d\n", kitPropInfo(KitProp(k)).name, kinds[k]);
        std::printf("    %d props outside %d of %d loading bays, in %d blocks\n", total, dressed, bays, blocks);
        check(bays > 100 && dressed * 10 > bays * 7, "most loading bays have something outside", double(dressed) / std::max(bays, 1));
        check(onGround == total, "every one stands on the sidewalk", total - onGround);
        check(inBlock == total, "every one stays off the road", total - inBlock);
        check(outside == total, "none stand inside a building", total - outside);
        check(bayClear == total, "the bay and the truck's way in stay clear", total - bayClear);
        check(clear == total, "none stand in each other, the bins or the shop fronts", total - clear);
        check(clearOfStreet == total, "none stand in the street furniture or the bags out for collection", total - clearOfStreet);
        check(stable == blocks, "every bay is the same every time", blocks - stable);
    }

    // ---- Billboards (prop kit PK10) ---------------------------------------------------
    std::printf("Billboards:\n");
    {
        using namespace sandbox::props;
        int boards = 0, onRoof = 0, clearOfRoofProps = 0, stable = 0, shown = 0;
        int ads[12] = {};
        const int n = w.blocksPerSide();
        const float k = w.settings().kerbHeight;
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                if (b.kind != BlockKind::Urban)
                    continue;
                std::vector<PlacedProp> roofProps;
                bool read = false;
                for (const Lot& lot : b.lots) {
                    sandbox::RoofBillboard bb, again;
                    if (!sandbox::roofBillboardFor(b, lot, k, bb))
                        continue;
                    ++boards;
                    ++ads[bb.ad % 12];
                    stable += sandbox::roofBillboardFor(b, lot, k, again) && again.base == bb.base && again.ad == bb.ad ? 1 : 0;
                    if (std::getenv("REDLINE_BILLBOARD_EXAMPLES") && shown++ < 8)
                        std::printf("    ad %d at %.1f %.1f %.1f facing %.0f %.0f\n", bb.ad, bb.base.x, bb.base.y, bb.base.z, bb.out.x, bb.out.y);
                    // Its posts stand on the lot (the face may hang a little over the parapet line, not the street).
                    const glm::vec2 c{bb.base.x, bb.base.z};
                    bool on = true;
                    for (const float s : {-4.6f, 4.6f}) {
                        const glm::vec2 post = c + bb.along * s - bb.out * 0.7f;
                        on = on && post.x > lot.x0 && post.x < lot.x1 && post.y > lot.z0 && post.y < lot.z1;
                    }
                    onRoof += on ? 1 : 0;
                    if (!read) {
                        roofPropsForBlock(w, bx, bz, roofProps);
                        read = true;
                    }
                    bool clearR = true;
                    for (const PlacedProp& p : roofProps) {
                        const glm::vec2 q = glm::vec2(p.position.x, p.position.z) - c;
                        const float along = std::abs(glm::dot(q, bb.along)), out = glm::dot(q, bb.out);
                        if (along < 7.3f && out > -2.6f && out < 1.0f && std::abs(p.position.y - bb.base.y) < 2.0f)
                            clearR = false;
                    }
                    clearOfRoofProps += clearR ? 1 : 0;
                }
            }
        int kinds = 0;
        for (int a : ads)
            kinds += a > 0 ? 1 : 0;
        std::printf("    %d billboards, %d different ads\n", boards, kinds);
        check(boards > 150, "billboards over the low buildings", boards);
        check(kinds == 12, "every ad gets a board somewhere", kinds);
        check(onRoof == boards, "every one stands on its own roof", boards - onRoof);
        check(clearOfRoofProps == boards, "the roof kit keeps clear of them", boards - clearOfRoofProps);
        check(stable == boards, "the same boards every time", boards - stable);
    }

    // ---- Farmsteads (prop kit PK9) -------------------------------------------------------
    std::printf("Farms:\n");
    {
        using namespace sandbox::props;
        int farms = 0, total = 0, inBlock = 0, clearOfBuildings = 0, clear = 0, stable = 0, onGround = 0, silos = 0, bins = 0;
        const int n = w.blocksPerSide();
        const auto box = [](const PlacedProp& q, glm::vec2& lo, glm::vec2& hi) {
            const glm::vec3 s = kitPropInfo(q.id).size;
            const float c = std::abs(std::cos(q.yaw)), sn = std::abs(std::sin(q.yaw));
            const glm::vec2 h{0.5f * (s.x * c + s.z * sn), 0.5f * (s.x * sn + s.z * c)};
            lo = glm::vec2(q.position.x, q.position.z) - h, hi = glm::vec2(q.position.x, q.position.z) + h;
        };
        const auto overlap = [](glm::vec2 a0, glm::vec2 a1, glm::vec2 b0, glm::vec2 b1) {
            return a0.x < b1.x - 0.05f && b0.x < a1.x - 0.05f && a0.y < b1.y - 0.05f && b0.y < a1.y - 0.05f;
        };
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                sandbox::Farmstead fs;
                if (!sandbox::farmsteadFor(w, b, fs))
                    continue;
                ++farms;
                std::vector<PlacedProp> placed, again;
                farmPropsForBlock(w, bx, bz, placed);
                farmPropsForBlock(w, bx, bz, again);
                stable += placed.size() == again.size() && (placed.empty() || placed.back().position == again.back().position) ? 1 : 0;
                if (std::getenv("REDLINE_FARM_EXAMPLES") && farms <= 6)
                    std::printf("    farm: barn %.1f %.1f - %.1f %.1f, ground %.1f, %d props\n", fs.barn.x, fs.barn.y, fs.barn.z, fs.barn.w, fs.base, int(placed.size()));
                for (size_t i = 0; i < placed.size(); ++i) {
                    const PlacedProp& p = placed[i];
                    ++total;
                    silos += p.id == KitProp::StaveSilo ? 1 : 0;
                    bins += p.id == KitProp::GrainBin ? 1 : 0;
                    onGround += std::abs(p.position.y - w.groundHeight({p.position.x, p.position.z})) < 0.01f ? 1 : 0;
                    glm::vec2 lo, hi, lo2, hi2;
                    box(p, lo, hi);
                    inBlock += lo.x > b.x0 && hi.x < b.x1 && lo.y > b.z0 && hi.y < b.z1 ? 1 : 0;
                    clearOfBuildings += !overlap(lo, hi, {fs.barn.x - 0.45f, fs.barn.y - 0.45f}, {fs.barn.z + 0.45f, fs.barn.w + 0.45f}) &&
                                                !overlap(lo, hi, {fs.home.x - 0.5f, fs.home.y - 0.5f}, {fs.home.z + 0.5f, fs.home.w + 0.5f})
                                            ? 1 : 0;
                    bool ok = true;
                    for (size_t j = 0; j < placed.size(); ++j)
                        if (j != i && (box(placed[j], lo2, hi2), overlap(lo, hi, lo2, hi2)))
                            ok = false;
                    clear += ok ? 1 : 0;
                    if (std::getenv("REDLINE_FARM_EXAMPLES") && !ok && farms <= 3)
                        std::printf("    overlap: %s at %.1f %.1f\n", kitPropInfo(p.id).name, p.position.x, p.position.z);
                    if (std::getenv("REDLINE_FARM_EXAMPLES") && overlap(lo, hi, {fs.barn.x - 0.45f, fs.barn.y - 0.45f}, {fs.barn.z + 0.45f, fs.barn.w + 0.45f}) && farms <= 3)
                        std::printf("    in barn: %s at %.1f %.1f\n", kitPropInfo(p.id).name, p.position.x, p.position.z);
                }
            }
        std::printf("    %d farms: %d props, %d silos, %d grain bins\n", farms, total, silos, bins);
        check(farms > 20 && total > farms * 5, "every farm has a yard", double(total) / std::max(farms, 1));
        check(silos > farms / 3 && bins > farms / 3, "silos and grain bins over the fields", double(silos + bins) / std::max(farms, 1));
        check(onGround == total, "every one stands on the ground", total - onGround);
        check(inBlock == total, "every one stays on the farm (off the roads)", total - inBlock);
        check(clearOfBuildings == total, "none stand in the barn or the farmhouse", total - clearOfBuildings);
        check(clear == total, "none stand in each other", total - clear);
        check(stable == farms, "every farm is the same every time", farms - stable);
    }

    // ---- Yard fences (prop kit PK5) --------------------------------------------------
    std::printf("Fences:\n");
    {
        using namespace sandbox::props;
        int runs = 0, inBlock = 0, clearOfBuildings = 0, clearOfProps = 0, single = 0, stable = 0, blocks = 0, houses = 0, gates = 0;
        int kinds[3] = {}, poorChain = 0, poorRuns = 0, richWood = 0, richRuns = 0;
        float metres = 0.0f;
        const int n = w.blocksPerSide();
        // A run as a thin box, and whether it crosses a box (shrunk a little: touching is fine).
        const auto crosses = [](const FenceRun& r, glm::vec2 lo, glm::vec2 hi, float shrink) {
            const glm::vec2 a = glm::min(r.a, r.b) + glm::vec2(0.04f), b = glm::max(r.a, r.b) - glm::vec2(0.04f);
            return a.x < hi.x - shrink && b.x > lo.x + shrink && a.y < hi.y - shrink && b.y > lo.y + shrink;
        };
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                const BlockPlan& b = w.planBlock(bx, bz);
                std::vector<FenceRun> fences, again;
                yardFenceRuns(w, bx, bz, fences);
                if (fences.empty())
                    continue;
                ++blocks;
                yardFenceRuns(w, bx, bz, again);
                stable += fences.size() == again.size() && fences.back().a == again.back().a && fences.back().b == again.back().b ? 1 : 0;
                for (const Lot& lot : b.lots)
                    houses += lot.house && lot.place == sandbox::PlaceId::None && !sandbox::lotRemoved(lot.seed) ? 1 : 0;
                std::vector<PlacedProp> props;
                backLotPropsForBlock(w, bx, bz, props);
                for (size_t i = 0; i < fences.size(); ++i) {
                    const FenceRun& r = fences[i];
                    ++runs;
                    ++kinds[int(r.kind)];
                    gates += r.gate ? 1 : 0;
                    metres += glm::length(r.b - r.a);
                    if (std::getenv("REDLINE_FENCE_EXAMPLES") && runs % 997 == 1)
                        std::printf("    %d from %.1f %.1f to %.1f %.1f%s (%s)\n", int(r.kind), r.a.x, r.a.y, r.b.x, r.b.y, r.gate ? " gate" : "", sandbox::zoneAt(w, r.a).name());
                    const int wealth = sandbox::zoneAt(w, (r.a + r.b) * 0.5f).wealth;
                    if (wealth <= 3)
                        ++poorRuns, poorChain += r.kind == FenceKind::ChainLink ? 1 : 0;
                    if (wealth >= 6)
                        ++richRuns, richWood += r.kind != FenceKind::ChainLink ? 1 : 0;
                    const glm::vec2 lo = glm::min(r.a, r.b), hi = glm::max(r.a, r.b);
                    inBlock += lo.x >= b.x0 && hi.x <= b.x1 && lo.y >= b.z0 && hi.y <= b.z1 ? 1 : 0;
                    bool ok = true;
                    for (const Lot& lot : b.lots) {
                        if (lot.place != sandbox::PlaceId::None || lot.utility || sandbox::lotRemoved(lot.seed) || sandbox::isYardLot(b, lot))
                            continue;
                        if (lot.house) {
                            const sandbox::HouseShape h = sandbox::houseShape(lot);
                            ok = ok && !crosses(r, {h.x0, h.z0}, {h.x1, h.z1}, 0.05f);
                        } else {
                            ok = ok && !crosses(r, {lot.x0, lot.z0}, {lot.x1, lot.z1}, 0.05f);
                        }
                    }
                    clearOfBuildings += ok ? 1 : 0;
                    bool okProps = true;
                    for (const PlacedProp& p : props) {
                        const glm::vec3 s = kitPropInfo(p.id).size;
                        const float c = std::abs(std::cos(p.yaw)), sn = std::abs(std::sin(p.yaw));
                        const glm::vec2 h{0.5f * (s.x * c + s.z * sn), 0.5f * (s.x * sn + s.z * c)};
                        const glm::vec2 q{p.position.x, p.position.z};
                        okProps = okProps && !crosses(r, q - h, q + h, 0.02f);
                    }
                    clearOfProps += okProps ? 1 : 0;
                    // No two runs along the same stretch of line.
                    bool alone = true;
                    for (size_t j = 0; j < i && alone; ++j) {
                        const FenceRun& o = fences[j];
                        const glm::vec2 olo = glm::min(o.a, o.b), ohi = glm::max(o.a, o.b);
                        const bool sameX = std::abs(lo.x - hi.x) < 0.01f && std::abs(olo.x - ohi.x) < 0.01f && std::abs(lo.x - olo.x) < 0.05f;
                        const bool sameZ = std::abs(lo.y - hi.y) < 0.01f && std::abs(olo.y - ohi.y) < 0.01f && std::abs(lo.y - olo.y) < 0.05f;
                        if (sameX && std::min(hi.y, ohi.y) - std::max(lo.y, olo.y) > 0.1f)
                            alone = false;
                        if (sameZ && std::min(hi.x, ohi.x) - std::max(lo.x, olo.x) > 0.1f)
                            alone = false;
                    }
                    single += alone ? 1 : 0;
                }
            }
        std::printf("    %d runs, %.0f km, round %d houses in %d blocks: chain-link %d, wood %d, iron %d, %d gates\n", runs,
                    metres / 1000.0f, houses, blocks, kinds[0], kinds[1], kinds[2], gates);
        check(runs > houses * 2, "most houses have a fenced yard", double(runs) / std::max(houses, 1));
        check(inBlock == runs, "every fence stays inside its block", runs - inBlock);
        check(clearOfBuildings == runs, "no fence runs through a house or a building", runs - clearOfBuildings);
        check(clearOfProps == runs, "no fence runs through the bins and carts", runs - clearOfProps);
        check(single == runs, "neighbours share a fence, never build two", runs - single);
        check(gates * 2 > houses, "a gate into most yards", double(gates) / std::max(houses, 1));
        check(stable == blocks, "the fences are the same every time", blocks - stable);
        check(poorRuns > 0 && poorChain * 10 > poorRuns * 6, "chain-link on the plainer streets", double(poorChain) / std::max(poorRuns, 1));
        check(richRuns > 0 && richWood * 10 > richRuns * 8, "cedar and iron on the well-off streets", double(richWood) / std::max(richRuns, 1));
    }

    // ---- The zone layer (wealth, police, cars by the hour) ------------------------
    std::printf("Zones:\n");
    {
        int unknown = 0;
        for (const sandbox::District& d : sandbox::shytown::districts()) {
            if (sandbox::districtWealth(d.id) < 1)
                ++unknown;
        }
        check(unknown == 0, "every district has a wealth level", unknown);
        // Where the money is, and where it isn't (the middle of each district).
        auto zoneOf = [&](const char* id) {
            for (const sandbox::District& d : sandbox::shytown::districts())
                if (std::string(d.id) == id) {
                    glm::vec2 c{0.0f};
                    for (const glm::vec2& v : d.poly)
                        c += v;
                    c /= float(d.poly.size());
                    return sandbox::zoneAt(w, sandbox::shytown::toWorld(c, w.origin()));
                }
            return sandbox::Zone{};
        };
        const sandbox::Zone gold = zoneOf("gold"), mile = zoneOf("mile"), steel = zoneOf("steel"), austen = zoneOf("austen");
        for (const char* id : {"gold", "mile", "ring", "lantern", "steel", "austen"}) {
            const sandbox::Zone z = zoneOf(id);
            std::printf("    %-16s wealth %d, police %s (response x%.2f)\n", z.name(), z.wealth, sandbox::policeCoverName(z.police),
                        z.responseScale);
        }
        check(gold.district && mile.district && steel.district && austen.district, "the zone finds its district", 0);
        check(gold.wealth == 7 && mile.wealth == 7 && austen.wealth == 1, "Gold Shore and the Mile top, Austen bottom", austen.wealth);
        check(gold.police == sandbox::PoliceCover::Patrolled && steel.police == sandbox::PoliceCover::Thin &&
                  gold.responseScale < steel.responseScale,
              "the lakefront patrolled, Steel Harbor thin", steel.responseScale);
        // Cars by the hour: midday is 1 (what the traffic and police checks run at), rush hours busier, the small hours near empty.
        const sandbox::PopulationTable table = sandbox::builtInPopulation();
        int noonOff = 0, rushLow = 0, nightHigh = 0;
        for (int d = 0; d < int(sandbox::PopDistrict::Count); ++d) {
            const auto k = sandbox::PopDistrict(d);
            noonOff += std::abs(table.at(k, 12.5f).cars - 1.0f) > 1e-4f ? 1 : 0;
            rushLow += std::max(table.at(k, 8.0f).cars, table.at(k, 17.0f).cars) < 1.0f ? 1 : 0;
            nightHigh += table.at(k, 3.0f).cars > 0.3f ? 1 : 0;
        }
        std::printf("    downtown cars: 3 AM %.2f, 8 AM %.2f, noon %.2f, 5 PM %.2f, 11 PM %.2f\n",
                    table.at(sandbox::PopDistrict::Downtown, 3.0f).cars, table.at(sandbox::PopDistrict::Downtown, 8.0f).cars,
                    table.at(sandbox::PopDistrict::Downtown, 12.5f).cars, table.at(sandbox::PopDistrict::Downtown, 17.0f).cars,
                    table.at(sandbox::PopDistrict::Downtown, 23.0f).cars);
        check(noonOff == 0, "midday traffic is the usual everywhere", noonOff);
        check(rushLow == 0, "rush hour is busier than midday", rushLow);
        check(nightHigh == 0, "the small hours are quiet", nightHigh);
        // The population file says the same as the game.
        sandbox::PopulationTable read = sandbox::builtInPopulation();
        for (auto& rows : read.rows)
            for (auto& r : rows)
                r.cars = 0.5f;
        std::string report;
        sandbox::applyPopulation(sandbox::writePopulation(table), read, &report);
        int differ = 0;
        for (size_t d = 0; d < read.rows.size(); ++d)
            for (size_t i = 0; i < read.rows[d].size(); ++i)
                differ += std::abs(read.rows[d][i].cars - table.rows[d][i].cars) > 1e-4f ? 1 : 0;
        check(differ == 0 && report.empty(), "the population file round-trips the cars key", differ);
    }

    std::printf("%s (%d failed)\n", g_failures == 0 ? "All tower checks passed" : "TOWER CHECKS FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
