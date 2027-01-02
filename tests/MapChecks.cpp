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
//   * the pause map: 3D view, fog of war save/load, county outlines.
//
// REDLINE_MAP3D_JS=file.js also writes every building and landmark shape for
// the map artifact. Run RedlineMapChecks; it prints what happened and returns
// non-zero if any check failed.

#include "Streets.h"
#include "World.h"
#include "Landmarks.h"
#include "ShyTown.h"
#include "WorldMeshes.h"
#include "map/MapFog.h"
#include "map/MapUi.h"
#include "save/Completion.h"
#include "save/Stats.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <fstream>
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

// REDLINE_MAP3D_JS=file.js: every building's footprint and height, and each
// landmark's own shape, in map units, for the "Kaskaw and Shy Town map"
// artifact's 2D footprints and 3D view (the same data the pause map draws).
// Int16 arrays, base64: buildings x0 y0 x1 y1 (map units x10) base top (metres
// x2); landmark triangles ax ay ah bx by bh cx cy ch (heights x2) rgb565.
std::string base64(const std::vector<int16_t>& v)
{
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto* b = reinterpret_cast<const unsigned char*>(v.data());
    const size_t n = v.size() * 2;
    std::string out;
    out.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t x = uint32_t(b[i]) << 16 | (i + 1 < n ? uint32_t(b[i + 1]) << 8 : 0u) | (i + 2 < n ? uint32_t(b[i + 2]) : 0u);
        out += k[x >> 18 & 63];
        out += k[x >> 12 & 63];
        out += i + 1 < n ? k[x >> 6 & 63] : '=';
        out += i + 2 < n ? k[x & 63] : '=';
    }
    return out;
}

void writeMap3d(const World& world, const char* path)
{
    const glm::vec2 origin = world.origin();
    auto q = [](float v) { return int16_t(std::clamp(std::lround(v), -32767L, 32767L)); };
    std::vector<int16_t> b;
    const int n = world.blocksPerSide();
    for (int bz = 0; bz < n; ++bz)
        for (int bx = 0; bx < n; ++bx) {
            if (!world.isUrban(bx, bz))
                continue;
            const BlockPlan plan = world.planBlock(bx, bz);
            std::vector<BuildingBox> boxes;
            for (const Lot& lot : plan.lots) {
                if (lot.place != PlaceId::None && !lot.utility) {
                    boxes.push_back({{lot.x0 + 1.0f, lot.z0 + 1.0f}, {lot.x1 - 1.0f, lot.z1 - 1.0f}, 0.0f, 9.0f});
                    continue;
                }
                buildingShape(lot, plan.density, boxes);
            }
            for (const BuildingBox& box : boxes) {
                const glm::vec2 a = shytown::toMap(box.min, origin), c = shytown::toMap(box.max, origin);
                const glm::vec2 mn = glm::min(a, c), mx = glm::max(a, c);
                b.insert(b.end(), {q(mn.x * 10.0f), q(mn.y * 10.0f), q(mx.x * 10.0f), q(mx.y * 10.0f), q(box.y0 * 2.0f), q(box.y1 * 2.0f)});
            }
        }
    std::ofstream f(path);
    f << "// Every building in Kaskaw from the game (World::planBlock + buildingShape), and the landmarks'\n"
         "// own shapes: written by RedlineMapChecks (REDLINE_MAP3D_JS). Map units x10, heights in half metres.\n";
    f << "const MAP3D={count:" << b.size() / 6 << ",b:'" << base64(b) << "',lm:[";
    bool first = true;
    for (const LandmarkPlacement& site : world.landmarks()) {
        if (site.id == LandmarkId::None)
            continue;
        redline::MeshBuilder mb;
        buildLandmark(mb, world, site, true);
        const redline::MeshData& d = mb.data();
        const float ground = world.groundHeight(site.centre);
        struct T {
            glm::vec3 p[3];
            glm::vec3 col;
            float area;
        };
        std::vector<T> tris;
        for (size_t t = 0; t + 2 < d.indices.size(); t += 3) {
            const redline::Vertex* v[3] = {&d.vertices[d.indices[t]], &d.vertices[d.indices[t + 1]], &d.vertices[d.indices[t + 2]]};
            const glm::vec3 cr = glm::cross(v[1]->position - v[0]->position, v[2]->position - v[0]->position);
            const float a2 = glm::length(cr);
            if (a2 < 1.0f || cr.y / a2 < -0.3f)
                continue;
            tris.push_back({{v[0]->position, v[1]->position, v[2]->position}, (v[0]->color + v[1]->color + v[2]->color) / 3.0f, a2});
        }
        if (tris.size() > 3000) {
            std::nth_element(tris.begin(), tris.begin() + 3000, tris.end(), [](const T& x, const T& y) { return x.area > y.area; });
            tris.resize(3000);
        }
        std::vector<int16_t> lt;
        for (const T& t : tris) {
            for (const glm::vec3& p : t.p) {
                const glm::vec2 m = shytown::toMap({p.x, p.z}, origin);
                lt.insert(lt.end(), {q(m.x * 10.0f), q(m.y * 10.0f), q(std::max(0.0f, p.y - ground) * 2.0f)});
            }
            const glm::vec3 c = glm::clamp(t.col, glm::vec3(0.0f), glm::vec3(1.0f));
            const uint16_t rgb = uint16_t(int(c.r * 31.0f + 0.5f) << 11 | int(c.g * 63.0f + 0.5f) << 5 | int(c.b * 31.0f + 0.5f));
            lt.push_back(int16_t(rgb));
        }
        if (lt.empty())
            continue;
        const glm::vec2 c = shytown::toMap(site.centre, origin);
        std::string name;
        for (char ch : site.name)
            if (ch != '\'' && ch != '\\')
                name += ch;
            else
                name += std::string("\\") + ch;
        f << (first ? "" : ",") << "{name:'" << name << "',x:" << c.x << ",y:" << c.y << ",t:'" << base64(lt) << "'}";
        first = false;
    }
    f << "]};\n";
    std::printf("Wrote %s: %zu buildings\n", path, b.size() / 6);
}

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
        {
            // What the minimap costs the CPU every frame while you play (it was ~1.9 ms of the
            // draw list on vvslov's PC on 12-30, the biggest single thing in it): the flat and
            // the 3D view, the camera turning a little each frame as it does driving.
            for (const bool threeD : {false, true}) {
                live.buildings3d = threeD;
                ui.set3d(threeD);
                ui.settle();
                const int kFrames = 120;
                const auto t0 = std::chrono::steady_clock::now();
                for (int f = 0; f < kFrames; ++f) {
                    const float a = 0.01f * float(f);
                    live.cameraForward = {std::sin(a), -std::cos(a)};
                    out.clear();
                    ui.draw(out, screen, live, false);
                }
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kFrames;
                std::printf("  minimap %s: %.3f ms a frame, %zu vertices\n", threeD ? "3D" : "flat", ms, out.size());
                // (held loosely: a CI runner is slower than a gaming PC and shares its cores)
                check(!font || ms < 4.0, std::string("minimap ") + (threeD ? "3D" : "flat") + " draws in under 4 ms (ms)", ms);
            }
            live.buildings3d = false;
            ui.set3d(false);
            live.cameraForward = {0.0f, -1.0f};
        }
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

        // No fog of war: an older save's explored-area line still loads (and is set aside), and
        // the open map draws the same with it as without it.
        {
            MapFog old(geo.worldMin(), geo.worldMax());
            old.reveal(live.player, MapFog::kFootRadius);
            std::ostringstream f;
            old.save(f);
            std::istringstream in(f.str());
            std::string line;
            bool read = false;
            while (std::getline(in, line))
                read = ui.fog().loadLine(line) || read;
            check(read, "an older save's fog line still loads", read ? 1 : 0);
            auto frame = [&](std::vector<redline::OverlayVertex>& v) {
                ui.setView(live.player, 0.3f);
                ui.update(world, live, nullptr, MapInput{}, screen, 1.0f / 60.0f);
                ui.settle();
                ui.draw(v, screen, live, false);
            };
            std::vector<redline::OverlayVertex> warm, with, all;
            frame(warm); // (the view settles where it's put)
            frame(with);
            ui.fog().revealAll();
            frame(all);
            check(with.size() == all.size(), "the map shows the same whether or not it was explored (vertices)", double(with.size()));
        }

        // BRIEF: lines collect (repeats dropped), the page draws.
        ui.addBrief(BriefKind::Dialogue, "Roz", "You're late. Get in the car.", 20.5f);
        ui.addBrief(BriefKind::Objective, "Wheels Up", "Drive Roz to the Junction.", 20.5f);
        ui.addBrief(BriefKind::Objective, "Wheels Up", "Drive Roz to the Junction.", 20.6f);
        ui.addBrief(BriefKind::Help, "", "Hold Shift to sprint.", 20.6f);
        check(ui.brief().size() == 3, "BRIEF keeps each line once (lines)", double(ui.brief().size()));
        MapInput tab;
        tab.tabKey = true;
        ui.update(world, live, nullptr, tab, screen, 1.0f / 60.0f);
        out.clear();
        ui.draw(out, screen, live, false);
        check(ui.tab() == 1 && (!font || !out.empty()), "Tab opens the BRIEF page and it draws (vertices)", double(out.size()));
        // PROGRESS: the 100% checklist and the stats (empty sources: the page still draws its stats).
        sandbox::save::refreshCompletion({});
        sandbox::save::stats().add("general.saves");
        ui.update(world, live, nullptr, tab, screen, 1.0f / 60.0f);
        out.clear();
        ui.draw(out, screen, live, false);
        check(ui.tab() == 2 && (!font || !out.empty()), "Tab again opens PROGRESS and it draws (vertices)", double(out.size()));
        MapInput none;
        ui.update(world, live, nullptr, none, screen, 1.0f / 60.0f);
        out.clear();
        ui.draw(out, screen, live, false);
        check(!font || !out.empty(), "PROGRESS draws a second frame (vertices)", double(out.size()));
        ui.update(world, live, nullptr, tab, screen, 1.0f / 60.0f);
        check(ui.tab() == 0, "Tab a third time: back to the map", double(ui.tab()));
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

    if (const char* js = std::getenv("REDLINE_MAP3D_JS"))
        writeMap3d(world, js);

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll map checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
