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
#include "map/MapFog.h"
#include "map/MapUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <sstream>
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
    const MapPlace* bank = find(places, "Chased Bank HQ");
    check(bank && bank->gamePlace >= 0 && bank->robTier == 3, "Chased Bank HQ: the enterable one, tier 3", bank ? bank->robTier : -1);
    const MapPlace* flat = find(places, "Mill Ave Two-Flat, 2nd floor");
    check(flat && flat->price > 0 && flat->carSlots == 1, "the two-flat is for sale with 1 car slot", flat ? flat->price : 0);
    const MapPlace* store = find(places, "Bass Ackwards Outdoor World");
    check(store != nullptr, "Bass Ackwards Outdoor World is on the map", store ? 1 : 0);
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
        const MapPlace* field = find(places, "Wriggly Field");
        struct Trip { const MapPlace* a; const MapPlace* b; const char* what; };
        const Trip trips[] = {{pier, field, "Navel Pier to Wriggly Field"},
                              {bank, store, "Chased Bank HQ to the outdoors store"},
                              {field, flat, "Wriggly Field to the two-flat"}};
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
        if (const MapPlace* field = find(places, "Wriggly Field"))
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

        // 3D: tilted and turned, with every building standing (the whole map explored).
        ui.fog().revealAll();
        ui.set3d(true);
        worst = 0;
        for (float zoom : {0.4f, 0.8f, 1.6f, 3.0f}) {
            ui.setView(live.player, zoom);
            ui.setYaw(0.7f);
            ui.update(world, live, nullptr, in, screen, 1.0f / 60.0f);
            ui.settle();
            ui.update(world, live, nullptr, in, screen, 1.0f / 60.0f);
            out.clear();
            ui.draw(out, screen, live, false);
            worst = std::max(worst, out.size());
        }
        check(ui.is3d(), "the map stays in 3D when zoomed in", ui.is3d() ? 1 : 0);
        check(worst < 2500000, "3D map stays within budget (most vertices)", double(worst));
        ui.setView(live.player, 0.05f);
        ui.update(world, live, nullptr, in, screen, 1.0f / 60.0f);
        check(!ui.is3d(), "zoomed right out, the map lies flat again", ui.is3d() ? 1 : 0);
    }

    // The tilted view: a screen point back to the ground it shows, and back again.
    {
        MapView v;
        v.centre = {1200.0f, -800.0f};
        v.scale = 1.2f;
        v.screenCentre = {960.0f, 560.0f};
        v.up = {std::sin(0.6f), -std::cos(0.6f)};
        v.tilt = 0.91f;
        v.distance = 1.3f * 1080.0f / v.scale;
        float worstPx = 0.0f;
        for (glm::vec2 sp : {glm::vec2(960.0f, 560.0f), glm::vec2(100.0f, 1000.0f), glm::vec2(1800.0f, 300.0f), glm::vec2(500.0f, 200.0f)}) {
            const glm::vec2 w = v.toWorld(sp);
            worstPx = std::max(worstPx, glm::distance(v.toScreen(w), sp));
        }
        check(worstPx < 0.05f, "tilted map: screen -> ground -> screen (px off)", worstPx);
        const glm::vec2 low = v.toScreen(v.centre, 0.0f), high = v.toScreen(v.centre, 100.0f);
        check(high.y < low.y - 20.0f, "a 100 m tower stands up the screen (px)", double(low.y - high.y));
    }

    // The fog of war: revealing, saving and loading.
    {
        MapFog fog(geo.worldMin(), geo.worldMax());
        const glm::vec2 at = (geo.worldMin() + geo.worldMax()) * 0.5f;
        check(!fog.started() && !fog.explored(at), "a new fog hides everything", 0);
        fog.reveal(at, MapFog::kFootRadius);
        check(fog.explored(at) && fog.explored(at + glm::vec2(150.0f, 0.0f)), "walking clears round Teo", 1);
        check(!fog.explored(at + glm::vec2(400.0f, 0.0f)), "but not further than 220 m", 0);
        std::ostringstream f;
        fog.save(f);
        MapFog back(geo.worldMin(), geo.worldMax());
        std::istringstream in(f.str());
        std::string line;
        bool read = false;
        while (std::getline(in, line))
            read = back.loadLine(line) || read;
        bool same = read;
        for (float dx = -500.0f; dx <= 500.0f; dx += 37.0f)
            for (float dz = -500.0f; dz <= 500.0f; dz += 37.0f)
                same = same && back.explored(at + glm::vec2(dx, dz)) == fog.explored(at + glm::vec2(dx, dz));
        check(same, "the fog saves and loads (save bytes)", double(f.str().size()));
        check(f.str().size() < 200000, "a fresh save's fog is small (bytes)", double(f.str().size()));
        check(geo.counties().size() >= 3, "county outlines (counties)", double(geo.counties().size()));
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll map checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
