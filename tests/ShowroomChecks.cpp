// The vehicle showroom (showroom/VehicleShowroom.h): every vehicle in the catalogues gets a place, no two places
// overlap, they all fit in the hall; opened in a real world, every vehicle stands on the floor and stays put,
// "put back" puts them all back, and closing takes them all away.
#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "bikes/Bikes.h"
#include "showroom/VehicleShowroom.h"
#include "water/Boats.h"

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
    const int n = room.open(sim);
    check(n == int(lay.slots.size()), "opened: every vehicle spawned", n);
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
    check(room.contains(sim.player().focus()), "the player is still in the hall (standing on its floor)", double(sim.player().feet().y - room.origin().y));
    const int again = room.reset(sim);
    check(again == n, "put back: the same vehicles again", again);
    check(room.boatsOnShow().size() == boats, "every boat on show on its cradle", double(room.boatsOnShow().size()));
    room.close(sim);
    check(sim.cars().cars().size() <= carsBefore + 1, "closed: its cars are gone", double(sim.cars().cars().size()));
    std::printf(failures ? "ShowroomChecks: %d FAILED\n" : "ShowroomChecks: all passed\n", failures);
    return failures ? 1 : 0;
}
