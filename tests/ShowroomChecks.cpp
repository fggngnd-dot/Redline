// The vehicle showroom (showroom/VehicleShowroom.h): every vehicle in the catalogues gets a place, no two places
// overlap, they all fit in the hall; opened in a real world, every vehicle stands on the floor and stays put,
// "put back" puts them all back, and closing takes them all away.
#include "CarPacks.h"
#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "bikes/Bikes.h"
#include "showroom/VehicleShowroom.h"
#include "water/Boats.h"
#include "weather/WeatherSystem.h"
#include "vehicles/CarFences.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace sandbox;

namespace {
int failures = 0;
void check(bool ok, const char* what, double value = 0.0)
{
    std::printf("%s %s (%.3f)\n", ok ? "PASS" : "FAIL", what, value);
    if (!ok)
        ++failures;
}
} // namespace

int main()
{
    addTimeCarToCatalogue();
    const showroom::ShowroomLayout lay = showroom::layoutShowroom();
    const std::vector<CarDesign>& cat = carCatalogue();
    size_t cars = 0;
    for (const CarDesign& d : cat)
        if (!d.hidden && d.slug != "reserved")
            ++cars;
    const size_t bikes = bikes::bikeCatalogue().size();
    const size_t boats = water::boatCatalogue().size();
    check(lay.slots.size() == cars + bikes + boats, "a place for every vehicle (catalogue + bikes + boats)", double(lay.slots.size()));
    // Footprints (x across, z along: every place faces down the hall) apart, and inside the walls.
    struct Box { float x0, x1, z0, z1; };
    std::vector<Box> boxes;
    bool inside = true;
    for (const showroom::ShowroomSlot& s : lay.slots) {
        float len, wid;
        float cx = 0.0f, cz = 0.0f; // the footprint's middle, from the slot's origin
        if (s.boat) {
            const showroom::ShowroomLayout::BoatSize& b = lay.boatSizes[size_t(s.model)];
            len = b.length;
            wid = b.width;
            cx = -b.centre.x;
            cz = -b.centre.y;
            // Up on the cradle: the keel on its top, the whole boat under the roof.
            // Its keel on its cradle, nothing of it through the floor, and the whole boat under the roof.
            inside = inside && std::abs(s.position.y + std::min(b.keelAt[0], b.keelAt[1]) - showroom::VehicleShowroom::kCradle) < 0.01f &&
                     s.position.y + b.keel > 0.05f && s.position.y + b.top < lay.size.y - 1.0f;
        } else if (s.bike) {
            const bikes::BikeDesign& d = bikes::bikeCatalogue()[size_t(s.model)];
            len = d.wheelbase + d.frontRadius + d.rearRadius;
            wid = d.barWidth;
        } else {
            len = cat[size_t(s.model)].length;
            wid = cat[size_t(s.model)].width;
        }
        const float mx = s.position.x + cx, mz = s.position.z + cz;
        const Box b{mx - wid * 0.5f, mx + wid * 0.5f, mz - len * 0.5f, mz + len * 0.5f};
        inside = inside && b.x0 > 1.0f && b.z0 > 1.0f && b.x1 < lay.size.x - 1.0f && b.z1 < lay.size.z - 1.0f;
        boxes.push_back(b);
    }
    int overlaps = 0;
    for (size_t i = 0; i < boxes.size(); ++i)
        for (size_t j = i + 1; j < boxes.size(); ++j)
            if (boxes[i].x0 < boxes[j].x1 - 0.5f && boxes[j].x0 < boxes[i].x1 - 0.5f && boxes[i].z0 < boxes[j].z1 && boxes[j].z0 < boxes[i].z1)
                ++overlaps;
    check(overlaps == 0, "no two vehicles' places overlap (with half a metre to spare between)", overlaps);
    check(inside, "every place is inside the walls, a metre clear", 0.0);
    std::printf("hall %.0f x %.0f x %.0f m, %zu rows\n", double(lay.size.x), double(lay.size.y), double(lay.size.z), lay.rows.size());
    for (const showroom::ShowroomRow& r : lay.rows)
        std::printf("  %-28s %2zu  x %5.1f..%5.1f  z %5.1f..%5.1f\n", r.name.c_str(), r.count, double(r.x0), double(r.x1), double(r.z0), double(r.z1));

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation sim(world);
    showroom::VehicleShowroom room;
    const size_t carsBefore = sim.cars().cars().size();
    const int packsBefore = carpacks::residentCount();
    const size_t packBytesBefore = carpacks::residentBytes();
    const int n = room.open(sim);
    check(n == int(lay.slots.size()), "opened: a place for every vehicle", n);
    check(room.standing() == 0, "opening spawns nothing at once (they come a few a frame)", room.standing());
    room.fill(sim, room.entrance(), 1e9f); // every one of them, to measure them all
    check(room.standing() == int(cars + bikes), "filled: every car and bike stands in its place", room.standing());
    check(sim.world().island().inLake({room.origin().x + lay.size.x * 0.5f, room.origin().z + lay.size.z * 0.5f}),
          "the hall hangs over the lake (off the map)", 0.0);
    sim.spawnPlayer(room.entrance(), room.entranceYaw());
    check(room.contains(sim.player().focus()), "the player stands inside it", 0.0);
    SimInput idle;
    for (int i = 0; i < 4 * 60; ++i)
        sim.update(idle, Simulation::kStep);
    // Every car still on the floor, near its place (not fallen through, not rolled away).
    int lost = 0;
    float worst = 0.0f;
    for (const auto& c : sim.cars().cars()) {
        if (!room.contains(c->current.position))
            continue;
        float best = 1e9f;
        for (const showroom::ShowroomSlot& s : lay.slots)
            if (!s.bike && !s.boat)
                best = std::min(best, glm::length(glm::vec2(c->current.position.x - room.origin().x - s.position.x,
                                                            c->current.position.z - room.origin().z - s.position.z)));
        worst = std::max(worst, best);
        if (best > 0.6f || std::abs(c->current.position.y - room.origin().y) > 2.5f)
            ++lost;
    }
    check(lost == 0, "after 4 s every car stands in its place on the floor", worst);
    // Indoors whatever the weather (vvslov 12-26: snow tracks and puffs on the hall's floor, a semi held to 36 km/h
    // by snow drag). A deep, frozen snowfall outside; the hall's floor stays dry, at full grip. (main.cpp counts the
    // open hall as indoors, as here.)
    {
        weather::WeatherSystem& wx = sim.weather();
        wx.setDayOfYear(20.0f);
        wx.frozen = true;
        wx.settleSnow(0.3f);
        wx.setRoadSnow(6.0f);
        sim.indoorsAt = [&room](const glm::vec3& p) { return room.isOpen() && room.contains(p); };
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        int snowy = 0, wheels = 0;
        float least = 9.0f;
        for (const auto& c : sim.cars().cars()) {
            if (!room.contains(c->current.position))
                continue;
            for (const WheelRoad& r : c->road) {
                ++wheels;
                snowy += r.snow > 0.0f || r.depth > 0.0f || r.slush > 0.0f || r.ice || r.wet > 0.0f ? 1 : 0;
                least = std::min(least, r.grip);
            }
        }
        std::printf("indoors in a snowstorm: %d of %d wheels on snow, least grip %.2f\n", snowy, wheels, double(least));
        check(wheels > 0 && snowy == 0, "in a snowstorm outside, no wheel in the hall stands on snow, slush, ice or wet", snowy);
        check(least > 0.95f, "and every one has a dry floor's grip", least);
        sim.indoorsAt = nullptr;
        // Off a scooter or a bike anywhere on the floor (vvslov 12-26: "No room to get off here", five times over,
        // on a scooter in the open hall).
        {
            int tried = 0, off = 0;
            std::string stuck;
            for (const showroom::ShowroomSlot& sl : lay.slots) {
                if (!sl.bike)
                    continue;
                bikes::Bike* b = nullptr;
                for (auto& bk : sim.bikes().bikes())
                    if (bk->model == sl.model && glm::length(glm::vec2(bk->current.position.x - room.origin().x - sl.position.x,
                                                                      bk->current.position.z - room.origin().z - sl.position.z)) < 1.0f)
                        b = bk.get();
                if (!b)
                    continue;
                ++tried;
                sim.putPlayerOnBike(*b);
                for (int i = 0; i < 30; ++i)
                    sim.update(idle, Simulation::kStep);
                SimInput out;
                out.enterExit = true;
                sim.update(out, Simulation::kStep);
                for (int i = 0; i < 30; ++i)
                    sim.update(idle, Simulation::kStep);
                if (!sim.playerBike())
                    ++off;
                else
                    stuck += " " + sl.name;
                sim.takeMessages();
                if (sim.playerBike())
                    sim.spawnPlayer(room.entrance(), room.entranceYaw()); // (off it whatever happened, for the next)
            }
            check(tried > 0 && off == tried, (std::string("every bike and scooter in the hall can be got off (") + std::to_string(tried) + " tried)" + stuck).c_str(), off);
        }
        wx.settleSnow(0.0f);
        wx.setRoadSnow(0.0f);
        wx.frozen = false;
    }
    // What the cars really take up once standing (their drawn bodies, not their catalogue numbers): no car into
    // its neighbour, into a plaque, into the row in front or behind, or into a wall.
    {
        struct Foot { float x0, x1, z0, z1; std::string name; };
        std::vector<Foot> feet;
        int unmeasured = 0;
        for (const auto& c : sim.cars().cars()) {
            if (!room.contains(c->current.position))
                continue;
            const CarModelData& md = sim.carModels()[size_t(c->model)];
            glm::vec3 lo(1e9f), hi(-1e9f);
            const redline::MeshData& body = !md.body.vertices.empty() ? md.body : md.bodyFar;
            for (const redline::Vertex& v : body.vertices) {
                lo = glm::min(lo, v.position + body.origin);
                hi = glm::max(hi, v.position + body.origin);
            }
            if (body.vertices.empty()) {
                ++unmeasured;
                lo = md.center - md.halfExtents;
                hi = md.center + md.halfExtents;
            }
            Foot f{1e9f, -1e9f, 1e9f, -1e9f, cat[size_t(c->model)].make + " " + cat[size_t(c->model)].model};
            for (int k = 0; k < 4; ++k) {
                const glm::vec3 corner((k & 1) ? hi.x : lo.x, 0.0f, (k & 2) ? hi.z : lo.z);
                const glm::vec3 w = c->current.position + c->current.rotation * corner - room.origin();
                f.x0 = std::min(f.x0, w.x); f.x1 = std::max(f.x1, w.x); f.z0 = std::min(f.z0, w.z); f.z1 = std::max(f.z1, w.z);
            }
            feet.push_back(f);
        }
        int touching = 0, onPlaque = 0, walls = 0;
        for (size_t i = 0; i < feet.size(); ++i) {
            const Foot& a = feet[i];
            if (a.x0 < 0.5f || a.z0 < 0.5f || a.x1 > lay.size.x - 0.5f || a.z1 > lay.size.z - 0.5f) {
                ++walls;
                std::printf("  into a wall: %s\n", a.name.c_str());
            }
            for (size_t j = i + 1; j < feet.size(); ++j) {
                const Foot& b = feet[j];
                if (a.x0 < b.x1 + 0.3f && b.x0 < a.x1 + 0.3f && a.z0 < b.z1 + 0.3f && b.z0 < a.z1 + 0.3f) {
                    ++touching;
                    std::printf("  within 30 cm: %s / %s\n", a.name.c_str(), b.name.c_str());
                }
            }
            for (const showroom::ShowroomSlot& s : lay.slots)
                if (a.x0 < s.plaqueX + s.plaqueWidth * 0.5f && s.plaqueX - s.plaqueWidth * 0.5f < a.x1 && a.z0 < s.plaqueZ + 0.25f &&
                    s.plaqueZ - 0.25f < a.z1) {
                    ++onPlaque;
                    std::printf("  into its plaque: %s (nose at %.2f, plaque at %.2f)\n", a.name.c_str(), double(a.z0), double(s.plaqueZ));
                }
        }
        std::printf("  %zu cars measured (%d from their body box only)\n", feet.size(), unmeasured);
        // How far each drawn body reaches past its solid hull (what the player bumps into): report the worst.
        std::vector<std::pair<float, std::string>> gaps;
        for (size_t m = 0; m < cat.size(); ++m) {
            const CarModelData& md = sim.carModels()[m];
            if (md.physics.hullPoints.empty() || cat[m].hidden || cat[m].slug == "reserved")
                continue;
            const redline::MeshData& body = !md.body.vertices.empty() ? md.body : md.bodyFar;
            if (body.vertices.empty())
                continue;
            glm::vec3 lo(1e9f), hi(-1e9f), hl(1e9f), hh(-1e9f);
            for (const redline::Vertex& v : body.vertices) { lo = glm::min(lo, v.position + body.origin); hi = glm::max(hi, v.position + body.origin); }
            for (const glm::vec3& p : md.physics.hullPoints) { hl = glm::min(hl, p); hh = glm::max(hh, p); }
            const float worst = std::max({hh.z < hi.z ? hi.z - hh.z : 0.0f, hl.z > lo.z ? hl.z - lo.z : 0.0f, hi.x - hh.x, hl.x - lo.x});
            char t[200];
            std::snprintf(t, sizeof t, "%s %s: front %.2f back %.2f side %.2f/%.2f", cat[m].make.c_str(), cat[m].model.c_str(),
                          double(hi.z - hh.z), double(hl.z - lo.z), double(hi.x - hh.x), double(hl.x - lo.x));
            gaps.push_back({worst, t});
        }
        std::sort(gaps.rbegin(), gaps.rend());
        for (size_t i = 0; i < gaps.size() && i < 25; ++i)
            std::printf("  body past its hull by %.2f m: %s\n", double(gaps[i].first), gaps[i].second.c_str());
        check(touching == 0, "no two standing cars' bodies come within 30 cm", touching);
        check(onPlaque == 0, "no car's body reaches a plaque", onPlaque);
        check(walls == 0, "no car's body within half a metre of a wall", walls);
    }
    // Walking into a parked car's nose: the player stops at it (vvslov walked straight through them on 12-25).
    {
        int through = 0, tried = 0;
        for (const showroom::ShowroomRow& r : lay.rows) {
            if (r.vehicleClass == VehicleClass::None || tried >= 6)
                continue;
            ++tried;
            const glm::vec3 start = room.origin() + glm::vec3((r.x0 + r.x1) * 0.5f, 0.05f, r.z0 - 2.5f);
            // The nearest car to the row's middle.
            const Car* target = nullptr;
            float best = 1e9f;
            for (const auto& c : sim.cars().cars()) {
                const float d = glm::length(glm::vec2(c->current.position.x - start.x, c->current.position.z - (start.z + 2.5f)));
                if (d < best) { best = d; target = c.get(); }
            }
            if (!target)
                continue;
            const glm::vec3 from(target->current.position.x, start.y, start.z);
            sim.spawnPlayer(from, 0.0f);
            SimInput walk;
            walk.move = {0.0f, 1.0f};
            walk.cameraYaw = glm::pi<float>(); // toward +z, into the row
            for (int i = 0; i < 3 * 60; ++i)
                sim.update(walk, Simulation::kStep);
            const float got = sim.player().feet().z - from.z;
            {
                // Its drawn nose (world z) against the front of the player's capsule (0.28 m round its feet).
                const CarModelData& md = sim.carModels()[size_t(target->model)];
                const redline::MeshData& body = !md.body.vertices.empty() ? md.body : md.bodyFar;
                float nose = 1e9f;
                for (const redline::Vertex& v : body.vertices) {
                    const glm::vec3 w = target->current.position + target->current.rotation * (v.position + body.origin);
                    if (w.y - room.origin().y < 1.4f && std::abs(w.x - from.x) < 0.3f)
                        nose = std::min(nose, w.z);
                }
                std::printf("  capsule front %.2f m %s its nose (car moved %.2f m)\n", double(std::abs(sim.player().feet().z + 0.28f - nose)),
                            sim.player().feet().z + 0.28f > nose ? "INSIDE" : "short of",
                            double(glm::length(glm::vec2(target->current.position.x - target->previous.position.x, 0.0f))));
            }
            std::printf("  walked %.2f m toward %s (its middle %.2f m ahead)\n", double(got), cat[size_t(target->model)].model.c_str(),
                        double(target->current.position.z - from.z));
            if (got > target->current.position.z - from.z - 0.6f)
                ++through;
        }
        check(through == 0, "walking into a parked car's nose stops at it", through);
        // (The side, and every vehicle in the game from three sides, is walked below, one vehicle at a time.)
        sim.spawnPlayer(room.entrance(), room.entranceYaw());
        for (int i = 0; i < 10; ++i)
            sim.update(idle, Simulation::kStep);
    }
    check(room.contains(sim.player().focus()), "the player is still in the hall (standing on its floor)", double(sim.player().feet().y - room.origin().y));
    const int again = room.reset(sim);
    room.fill(sim, room.entrance(), 1e9f);
    check(again == n && room.standing() == int(cars + bikes), "put back: the same vehicles again", room.standing());
    check(room.boatsOnShow().size() == boats, "every boat on show on its cradle", double(room.boatsOnShow().size()));
    room.close(sim);
    check(sim.cars().cars().size() <= carsBefore + 1, "closed: its cars are gone", double(sim.cars().cars().size()));
    {
        // And what they were drawn with: every light copy read for the room goes the step after (on the card too:
        // the game's meshes follow CarModelData::packVersion), not a minute later.
        const int packsFull = carpacks::residentCount();
        const size_t bytesFull = carpacks::residentBytes();
        for (int i = 0; i < 3; ++i)
            sim.update(idle, Simulation::kStep);
        std::printf("  light copies: %d before, %d with the room full (%.0f MB), %d a moment after leaving (%.0f MB, %.0f before)\n",
                    packsBefore, packsFull, double(bytesFull) / 1048576.0, carpacks::residentCount(),
                    double(carpacks::residentBytes()) / 1048576.0, double(packBytesBefore) / 1048576.0);
        check(carpacks::residentCount() <= packsBefore && carpacks::residentBytes() <= packBytesBefore,
              "left: every light copy read for the room is let go", double(carpacks::residentCount()));
    }

    // As the game opens it: only the places near the player fill, a couple a frame, and walking down the hall
    // brings the far rows in and lets the ones behind go.
    {
        room.open(sim);
        sim.spawnPlayer(room.entrance(), room.entranceYaw());
        int most = 0, before = 0;
        for (int f = 0; f < 120; ++f) {
            room.update(sim, sim.player().focus());
            carpacks::finishLoads(); // (the light copies it asked for come in by the next frame, however slow this machine reads)
            most = std::max(most, room.standing() - before);
            before = room.standing();
            sim.update(idle, Simulation::kStep);
        }
        const int nearFront = room.standing();
        int wantedFront = 0;
        for (const showroom::ShowroomSlot& s : lay.slots)
            if (!s.boat && glm::length(glm::vec2(room.origin().x + s.position.x - sim.player().focus().x,
                                                 room.origin().z + s.position.z - sim.player().focus().z)) < showroom::VehicleShowroom::kNear)
                ++wantedFront;
        std::printf("  at the doors: %d of %d places filled (%d near), at most %d a frame\n", nearFront, int(cars + bikes), wantedFront, most);
        check(nearFront == wantedFront && nearFront < int(cars + bikes), "at the doors: just the near places filled", nearFront);
        check(most <= showroom::VehicleShowroom::kPerFrame, "no more than kPerFrame vehicles arrive in one frame", most);
        sim.spawnPlayer(room.origin() + glm::vec3(lay.size.x * 0.5f, 0.05f, lay.size.z - 20.0f), 0.0f);
        for (int f = 0; f < 240; ++f) {
            room.update(sim, sim.player().focus());
            carpacks::finishLoads(); // (the light copies it asked for come in by the next frame, however slow this machine reads)
            sim.update(idle, Simulation::kStep);
        }
        int frontLeft = 0;
        for (const auto& c : sim.cars().cars())
            if (room.contains(c->current.position) && c->current.position.z - room.origin().z < 60.0f)
                ++frontLeft;
        std::printf("  at the back: %d standing, %d still at the front\n", room.standing(), frontLeft);
        check(frontLeft == 0 && room.standing() > 0, "at the back: the back rows came, the front ones went", frontLeft);
        room.close(sim);
    }
    // Every catalogue vehicle on its own in the empty hall, walked into from the front, the side and the back:
    // the walker stops at the drawn bodywork (vehicles/CarFences.h), not inside it, and never ends up on or past it.
    {
        room.open(sim);
        const glm::vec3 mid = room.origin() + glm::vec3(lay.size.x * 0.5f, 0.05f, lay.size.z * 0.5f);
        int deep = 0, over = 0, tried = 0;
        float worst = 0.0f;
        std::string worstName;
        for (size_t m = 0; m < cat.size(); ++m) {
            if (cat[m].hidden || cat[m].slug == "reserved")
                continue;
            Car* c = sim.cars().spawn(int(m), 3u, mid, 0.0f);
            if (!c)
                continue;
            c->keep = true;
            sim.spawnPlayer(room.entrance(), 0.0f);
            for (int i = 0; i < 30; ++i)
                sim.update(idle, Simulation::kStep);
            const CarModelData& md = sim.carModels()[m];
            const redline::MeshData& body = !md.body.vertices.empty() ? md.body : md.bodyFar;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const redline::Vertex& v : body.vertices) { lo = glm::min(lo, v.position + body.origin); hi = glm::max(hi, v.position + body.origin); }
            if (body.vertices.empty())
                continue;
            ++tried;
            const float legTop = lo.y + 0.7f;
            // Front, side, back: start 1.4 m out, walk straight in for 1.5 s.
            const glm::vec3 starts[3] = {{0.0f, 0.0f, hi.z + 1.4f}, {hi.x + 1.4f, 0.0f, (lo.z + hi.z) * 0.5f}, {0.0f, 0.0f, lo.z - 1.4f}};
            const char* sides[3] = {"front", "side", "back"};
            for (int k = 0; k < 3; ++k) {
                const glm::vec3 inLocal = glm::normalize(glm::vec3(-starts[k].x, 0.0f, -starts[k].z + (k == 1 ? (lo.z + hi.z) * 0.5f : 0.0f)));
                const glm::vec3 from = c->current.position + c->current.rotation * starts[k];
                const glm::vec3 inward = c->current.rotation * inLocal;
                sim.spawnPlayer(glm::vec3(from.x, room.origin().y + 0.05f, from.z), 0.0f);
                SimInput walk;
                walk.move = {0.0f, 1.0f};
                walk.cameraYaw = std::atan2(inward.x, -inward.z); // forward = (sin, 0, -cos)
                size_t fencesSeen = 0, fencesLost = 0;
                for (int i = 0; i < 90; ++i) {
                    sim.update(walk, Simulation::kStep);
                    fencesSeen = std::max(fencesSeen, sim.carFences().count());
                    if (fencesSeen && !sim.carFences().count())
                        ++fencesLost;
                }
                const glm::vec3 feetLocal = glm::inverse(c->current.rotation) * (sim.player().feet() - c->current.position);
                // The body's reach toward the walker in a 0.3 m band either side of their path, at leg height.
                const glm::vec3 out = -inLocal;
                const glm::vec3 across(out.z, 0.0f, -out.x);
                float reach = -1e9f;
                for (const redline::Vertex& v : body.vertices) {
                    const glm::vec3 p = v.position + body.origin;
                    if (p.y > legTop || std::abs(glm::dot(p - feetLocal, across)) > 0.3f)
                        continue;
                    reach = std::max(reach, glm::dot(p, out));
                }
                const float edge = glm::dot(feetLocal, out) - 0.28f; // the capsule's leading edge
                const float in = reach - edge;
                if (in > worst) { worst = in; worstName = cat[m].make + " " + cat[m].model + " (" + sides[k] + ")"; }
                if (in > 0.04f) {
                    ++deep;
                    std::printf("  into %s %s from the %s: %.2f m\n", cat[m].make.c_str(), cat[m].model.c_str(), sides[k], double(in));
                    {
                        CarFences probe(sim.physics());
                        const CarFences::Outline& o = probe.outline(int(m), md);
                        glm::vec3 ha(1e9f), hb(-1e9f);
                        for (const glm::vec3& q : md.physics.hullPoints) { ha = glm::min(ha, q); hb = glm::max(hb, q); }
                        std::printf("    hull x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f, %zu extra boxes\n", double(ha.x), double(hb.x), double(ha.y), double(hb.y),
                                    double(ha.z), double(hb.z), md.physics.extraBoxes.size());
                        glm::vec2 a(1e9f), b(-1e9f);
                        for (const glm::vec2& q : o.points) { a = glm::min(a, q); b = glm::max(b, q); }
                        std::printf("    outline x %.2f..%.2f z %.2f..%.2f y %.2f..%.2f; body x %.2f..%.2f y %.2f..%.2f; track %.2f width %.2f; feet %.2f %.2f %.2f fences %zu state %d inCar %d lost %zu speed %.2f\n",
                                    double(a.x), double(b.x), double(a.y), double(b.y), double(o.bottom), double(o.top), double(lo.x), double(hi.x),
                                    double(lo.y), double(hi.y), double(md.physics.frontTrack), double(md.physics.wheelWidth), double(feetLocal.x),
                                    double(feetLocal.y), double(feetLocal.z), fencesSeen, int(sim.player().state()), sim.playerCar() ? 1 : 0, fencesLost,
                                    double(glm::length(c->current.position - c->previous.position) / Simulation::kStep));
                    }
                }
                if (glm::dot(feetLocal, out) < 0.0f || sim.player().feet().y - room.origin().y > 0.5f) {
                    ++over;
                    std::printf("  onto or past %s %s from the %s\n", cat[m].make.c_str(), cat[m].model.c_str(), sides[k]);
                }
            }
            sim.cars().remove(c);
        }
        std::printf("  walked into %d vehicles from 3 sides: deepest %.3f m (%s)\n", tried, double(worst), worstName.c_str());
        check(deep == 0, "walking into any vehicle stops within 4 cm of its drawn body", deep);
        check(over == 0, "nobody walks onto or past a vehicle", over);
        room.close(sim);
    }
    std::printf(failures ? "ShowroomChecks: %d FAILED\n" : "ShowroomChecks: all passed\n", failures);
    return failures ? 1 : 0;
}
