// Headless checks for the minimap and the full map (no window):
//
//   * every place on the Shy Town map draft is on the map, with its rob tier,
//     plus the game's own places, stations and wild-country spots;
//   * every place sits on the island (or in Lake Kaskaw, for the dives and boats);
//   * the land shapes cover the island and leave the lake as water;
//   * the GPS finds a route by road between far-apart places, and every leg
//     of it runs along a real road;
//   * drawing the minimap and the full map at several zooms stays within a
//     sensible number of HUD vertices (no runaway geometry).
//
// Run RedlineMapChecks; it prints what happened and returns non-zero if any check failed.

#include "Streets.h"
#include "World.h"
#include "map/MapUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <string>

using namespace sandbox;
using namespace sandbox::map;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

const MapPlace* find(const MapPlaces& places, const std::string& name)
{
    for (const MapPlace& p : places.all())
        if (p.name == name)
            return &p;
    return nullptr;
}

// Is a straight leg between two junction centres a real road all the way?
bool legOnRoad(const World& w, glm::vec2 a, glm::vec2 b)
{
    const float pitch = w.pitch();
    const glm::vec2 ga = (a - w.origin()) / pitch, gb = (b - w.origin()) / pitch;
    const int ax = int(std::lround(ga.x)), az = int(std::lround(ga.y));
    const int bx = int(std::lround(gb.x)), bz = int(std::lround(gb.y));
    if (ax != bx && az != bz)
        return false;
    if (az == bz) {
        for (int x = std::min(ax, bx); x < std::max(ax, bx); ++x)
            if (!w.roadAlongX(x, az))
                return false;
    } else {
        for (int z = std::min(az, bz); z < std::max(az, bz); ++z)
            if (!w.roadAlongZ(ax, z))
                return false;
    }
    return true;
}

} // namespace

int main()
{
    WorldSettings settings;
    const World world(settings);
    MapUi ui(world);
    const bool font = ui.loadFont();
    const MapPlaces& places = ui.places();
    const MapGeometry& geo = ui.geometry();

    std::printf("Places\n");
    check(places.all().size() >= 850, "places on the map", double(places.all().size()));
    int rob = 0, tiers[5] = {};
    for (const MapPlace& p : places.all())
        if (p.category == PlaceCategory::Rob) {
            ++rob;
            ++tiers[std::clamp(p.robTier, 0, 4)];
        }
    check(rob >= 100, "robbery targets", double(rob));
    check(tiers[4] >= 5 && tiers[1] >= 20, "heists (tier 4) and stick-ups (tier 1)", double(tiers[4]));
    check(places.count(PlaceCategory::Services) >= 20, "police stations, hospitals and firehouses", double(places.count(PlaceCategory::Services)));
    check(places.count(PlaceCategory::Wild) >= 10, "wild-country spots", double(places.count(PlaceCategory::Wild)));
    const MapPlace* bank = find(places, "Union Lake Bank HQ");
    check(bank && bank->gamePlace >= 0 && bank->robTier == 3, "Union Lake Bank HQ: the enterable one, tier 3", bank ? bank->robTier : -1);
    const MapPlace* flat = find(places, "Mill Ave Two-Flat, 2nd floor");
    check(flat && flat->price > 0 && flat->carSlots == 1, "the two-flat is for sale with 1 car slot", flat ? flat->price : 0);
    const MapPlace* store = find(places, "Ironback Outdoor World");
    check(store != nullptr, "Ironback Outdoor World is on the map", store ? 1 : 0);
    int offIsland = 0;
    for (const MapPlace& p : places.all()) {
        const bool wet = p.category == PlaceCategory::Dive || p.category == PlaceCategory::Water ||
                         p.type == "Superyacht" || p.type == "Freighter" || p.type == "Smuggling drop" || p.type == "Houseboat";
        if (!wet && world.island().shoreDistance(p.position) < -150.0f) {
            if (offIsland < 8)
                std::printf("    out in the water: %s (%s) %.0f m\n", p.name.c_str(), p.type.c_str(),
                            double(-world.island().shoreDistance(p.position)));
            ++offIsland;
        }
    }
    check(offIsland <= 12, "land places that are on land (or near the shore)", double(offIsland));

    std::printf("Shapes\n");
    {
        // Area of the land shapes vs the island's own land, sampled.
        double shapes = 0.0;
        const ContourLevel& lv = geo.land().levels[1];
        for (const ContourLevel::Poly& poly : lv.polys)
            for (int i = 1; i + 1 < poly.count; ++i) {
                const glm::vec2 a = lv.verts[poly.first], b = lv.verts[poly.first + i], c = lv.verts[poly.first + i + 1];
                shapes += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) * 0.5;
            }
        double sampled = 0.0;
        const float step = 50.0f;
        for (float z = world.origin().y; z < world.origin().y + world.sizeMetres(); z += step)
            for (float x = world.origin().x; x < world.origin().x + world.sizeMetres(); x += step)
                if (world.groundHeight({x, z}) > kWaterLevel + 0.1f)
                    sampled += double(step * step);
        check(std::abs(shapes / sampled - 1.0) < 0.05, "land shapes match the island's land (ratio)", shapes / sampled);
        check(geo.roads().size() > 300 && geo.blocks().size() > 2000, "roads and city blocks", double(geo.roads().size()));
    }

    std::printf("GPS\n");
    {
        const MapPlace* pier = find(places, "Navel Pier");
        const MapPlace* field = find(places, "Lakeview Field");
        struct Trip { const MapPlace* a; const MapPlace* b; const char* what; };
        const Trip trips[] = {{pier, field, "Navel Pier to Lakeview Field"},
                              {bank, store, "Union Lake Bank HQ to the outdoors store"},
                              {field, flat, "Lakeview Field to the two-flat"}};
        for (const Trip& t : trips) {
            if (!t.a || !t.b) {
                check(false, std::string(t.what) + ": places found", 0);
                continue;
            }
            std::vector<glm::vec2> route;
            const bool ok = GpsRoute::plan(world, t.a->position, t.b->position, route);
            float length = 0.0f;
            int bad = 0;
            for (size_t i = 1; i < route.size(); ++i) {
                length += glm::distance(route[i - 1], route[i]);
                if (i >= 2 && i + 1 < route.size() && !legOnRoad(world, route[i - 1], route[i]))
                    ++bad;
            }
            const float straight = glm::distance(t.a->position, t.b->position);
            check(ok && route.size() > 3, std::string(t.what) + ": a route by road (km)", double(length / 1000.0f));
            check(bad == 0, std::string(t.what) + ": every leg on a road (bad legs)", double(bad));
            check(length < straight * 1.9f, std::string(t.what) + ": not a silly detour (x straight line)", double(length / straight));
        }
    }

    std::printf("Drawing\n");
    {
        MapLive live;
        const MapPlace* pier = find(places, "Navel Pier");
        live.player = pier ? pier->position : glm::vec2(0.0f);
        live.stars = 3;
        live.searchCentre = live.player;
        live.searchRadius = 200.0f;
        live.police = {live.player + glm::vec2(80.0f, 0.0f)};
        if (const MapPlace* field = find(places, "Lakeview Field"))
            ui.setWaypoint(field->position);
        std::vector<redline::OverlayVertex> out;
        const glm::ivec2 screen(1920, 1080);
        MapInput in;
        ui.update(world, live, nullptr, in, screen, 1.0f / 60.0f);
        ui.draw(out, screen, live, false);
        check(!font || !out.empty(), "minimap drawn (vertices)", double(out.size()));
        check(out.size() < 300000, "minimap stays light (vertices)", double(out.size()));
        check(ui.route().active() && ui.route().metres() > 500.0f, "route to the waypoint (m)", double(ui.route().metres()));
        ui.open(live);
        size_t worst = 0;
        for (float zoom : {0.05f, 0.12f, 0.3f, 0.8f, 2.5f}) {
            ui.setView(live.player, zoom);
            ui.update(world, live, nullptr, in, screen, 1.0f / 60.0f);
            out.clear();
            ui.draw(out, screen, live, false);
            worst = std::max(worst, out.size());
        }
        check(worst < 1500000, "full map at every zoom stays within budget (most vertices)", double(worst));
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll map checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
