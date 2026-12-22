#include "map/MapUi.h"

#include "../places/PlaceSystem.h"
#include "../services/Places.h"

#include <redline/Textures.h>
#include <redline/Log.h>

#include <algorithm>
#include <glm/glm.hpp>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace sandbox::map {

using redline::Rgba;
using redline::TextAlign;

namespace {

// The palette: a dark, quiet base so the icons and the route stand out.
const Rgba kWater{0.063f, 0.157f, 0.255f, 1.0f};
const Rgba kLand{0.133f, 0.149f, 0.161f, 1.0f};
const Rgba kForest{0.118f, 0.180f, 0.137f, 1.0f};
const Rgba kUrban{0.165f, 0.188f, 0.212f, 1.0f};
const Rgba kPark{0.122f, 0.231f, 0.157f, 1.0f};
const Rgba kLandmark{0.215f, 0.200f, 0.255f, 1.0f};
const Rgba kStreet{0.345f, 0.380f, 0.416f, 1.0f};
const Rgba kStreetNear{0.420f, 0.455f, 0.490f, 1.0f};
const Rgba kCountry{0.470f, 0.445f, 0.380f, 1.0f};
const Rgba kArterial{0.560f, 0.540f, 0.470f, 1.0f}; // mile and half-mile arterials: a warmer, brighter grey
const Rgba kCasing{0.06f, 0.07f, 0.08f, 1.0f};
const Rgba kRoute{0.70f, 0.42f, 1.0f, 1.0f};
const Rgba kWaypoint{0.98f, 0.80f, 0.22f, 1.0f};
const Rgba kMissionRoute{1.0f, 0.74f, 0.12f, 1.0f}; // a mission's route: deeper gold than the waypoint pin
const Rgba kPanel{0.035f, 0.040f, 0.048f, 0.86f};
const Rgba kOwned{0.38f, 0.84f, 0.52f, 1.0f};
const Rgba kAccent{0.95f, 0.78f, 0.25f, 1.0f};

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

std::string upper(std::string s)
{
    for (char& c : s)
        if (c >= 'a' && c <= 'z')
            c = char(c - 32);
    return s;
}

std::string distanceText(float metres)
{
    char t[32];
    if (metres < 950.0f)
        std::snprintf(t, sizeof t, "%d M", int(std::round(metres / 10.0f) * 10.0f));
    else
        std::snprintf(t, sizeof t, "%.1f KM", double(metres / 1000.0f));
    return t;
}

std::string money(int dollars)
{
    std::string d = std::to_string(dollars);
    for (int i = int(d.size()) - 3; i > 0; i -= 3)
        d.insert(size_t(i), ",");
    return "$" + d;
}

Rgba catColour(const MapPlace& p, bool owned)
{
    if (owned)
        return kOwned;
    const CategoryInfo& c = categoryInfo(p.category);
    return {c.r, c.g, c.b, 1.0f};
}

// Which level of a contour layer to draw: the finest whose cells are still a few pixels.
const ContourLevel& pickLevel(const ContourLayer& layer, float scale, float minPixels)
{
    for (const ContourLevel& lv : layer.levels)
        if (lv.cell * scale >= minPixels)
            return lv;
    return layer.levels.back();
}

void drawContour(MapPainter& p, const ContourLevel& lv, glm::vec2 origin, Rgba col)
{
    glm::vec2 mn, mx;
    p.view().worldBounds(mn, mx);
    const int r0 = std::max(0, int(std::floor((mn.y - origin.y) / lv.cell)) - 1);
    const int r1 = std::min(lv.n - 1, int(std::ceil((mx.y - origin.y) / lv.cell)) + 1);
    for (int r = r0; r <= r1; ++r)
        for (uint32_t i = lv.rowStart[size_t(r)]; i < lv.rowStart[size_t(r) + 1]; ++i) {
            const ContourLevel::Poly& poly = lv.polys[i];
            if (poly.maxX < mn.x || poly.minX > mx.x)
                continue;
            p.convexWorld(&lv.verts[poly.first], poly.count, col);
        }
}

// The same for another state's land, moved by `offset` into this world's metres.
void drawContourAt(MapPainter& p, const ContourLevel& lv, glm::vec2 offset, Rgba col)
{
    glm::vec2 mn, mx;
    p.view().worldBounds(mn, mx);
    mn -= offset;
    mx -= offset;
    if (lv.verts.empty())
        return;
    std::vector<glm::vec2> moved;
    for (const ContourLevel::Poly& poly : lv.polys) {
        if (poly.maxX < mn.x || poly.minX > mx.x)
            continue;
        moved.assign(lv.verts.begin() + poly.first, lv.verts.begin() + poly.first + poly.count);
        for (glm::vec2& v : moved)
            v += offset;
        p.convexWorld(moved.data(), poly.count, col);
    }
}

// The full map's panels (worked out the same way by update and draw).

} // namespace

struct MapUi::Layout {
    float u = 1.0f, W = 0.0f, H = 0.0f;
    glm::vec2 legend{0.0f}, legendSize{0.0f};
    float row = 30.0f;
    glm::vec2 card{0.0f};
    float cardW = 380.0f;
    float top = 72.0f, bottom = 58.0f;
    // The key's category rows: only those with places in this state (a state with no shops yet
    // has no SHOPS 0 row), and the rob tiers only when there's anything to rob.
    std::vector<int> cats;
    bool tiers = true;
    int rows = 0; // title, categories, all/none, tiers

    Layout(glm::ivec2 s, const MapPlaces& places)
    {
        for (int c = 0; c < kCategoryCount; ++c)
            if (places.count(PlaceCategory(c)) > 0)
                cats.push_back(c);
        tiers = places.count(PlaceCategory::Rob) > 0;
        rows = int(cats.size()) + 2 + (tiers ? 1 : 0);
        W = float(s.x);
        H = float(s.y);
        u = std::max(H / 1080.0f, 0.5f);
        row = 30.0f * u;
        top = 72.0f * u;
        bottom = 58.0f * u;
        legend = {28.0f * u, top + 24.0f * u};
        legendSize = cats.empty() ? glm::vec2(0.0f) : glm::vec2(300.0f * u, row * float(rows) + 20.0f * u); // (no key at all)
        cardW = 390.0f * u;
        card = {W - 28.0f * u - cardW, top + 24.0f * u};
    }
    // Which legend row is at a point (-1: none). Rows: 0 title, 1..N shown categories, N+1 all/none, N+2 tiers.
    int rowAt(glm::vec2 c) const
    {
        if (cats.empty() || c.x < legend.x || c.x > legend.x + legendSize.x || c.y < legend.y + 10.0f * u)
            return -1;
        const int r = int((c.y - legend.y - 10.0f * u) / row);
        return r >= 0 && r < rows ? r : -1;
    }
};

MapUi::MapUi(const World& world) : MapUi(world, nullptr) {}

MapUi::MapUi(const World& world, std::shared_ptr<const MapGeometry> geometry) : m_world(world), m_geometry(std::move(geometry))
{
    const auto t0 = std::chrono::steady_clock::now();
    if (!m_geometry)
        m_geometry = std::make_shared<const MapGeometry>(world);
    m_places = std::make_unique<MapPlaces>(world);
    m_drawOrder.resize(m_places->all().size());
    for (size_t i = 0; i < m_drawOrder.size(); ++i)
        m_drawOrder[i] = int(i);
    std::stable_sort(m_drawOrder.begin(), m_drawOrder.end(), [&](int a, int b) {
        return m_places->all()[size_t(a)].priority > m_places->all()[size_t(b)].priority;
    });
    m_filter.fill(true);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    char line[160];
    std::snprintf(line, sizeof line, "Map: %zu places, %zu roads, %zu blocks (%.0f ms)", m_places->all().size(),
                  m_geometry->roads().size(), m_geometry->blocks().size(), ms);
    redline::log::info(line);
}

MapUi::~MapUi() = default;

void MapUi::mapBounds(glm::vec2& mn, glm::vec2& mx) const
{
    mn = m_geometry->worldMin();
    mx = m_geometry->worldMax();
    for (const Neighbour& n : m_neighbours)
        if (n.geometry) {
            mn = glm::min(mn, n.geometry->worldMin() + n.offset);
            mx = glm::max(mx, n.geometry->worldMax() + n.offset);
        }
}

bool MapUi::loadFont()
{
    m_fontReady = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    return m_fontReady;
}

void MapUi::open(const MapLive& live)
{
    m_open = true;
    m_full.centre = live.player;
    m_full.up = {0.0f, -1.0f};
    m_full.scale = 0.0f; // set on the first update (needs the screen size)
    m_selected = -1;
    m_dragging = false;
    m_wasLeftDown = true; // ignore a button already held when it opened
}

void MapUi::setView(glm::vec2 centre, float pixelsPerMetre)
{
    m_full.centre = centre;
    m_full.scale = pixelsPerMetre;
    m_targetScale = pixelsPerMetre;
}

void MapUi::setWaypoint(glm::vec2 world)
{
    m_hasWaypoint = true;
    m_waypoint = world;
    m_route.clear();
}

void MapUi::clearWaypoint()
{
    m_hasWaypoint = false;
    m_route.clear();
}

bool MapUi::shown(const MapPlace& p) const
{
    if (!m_filter[size_t(p.category)])
        return false;
    if (p.category == PlaceCategory::Rob && p.robTier < m_minTier)
        return false;
    return true;
}

std::string MapUi::describe(const World& world, glm::vec2 p)
{
    return services::radioPlace(world, glm::vec3(p.x, 0.0f, p.y));
}

void MapUi::update(const World& world, const MapLive& live, const PlaceSystem* places, const MapInput& in,
                   glm::ivec2 screen, float dt)
{
    m_time += dt;
    m_places->refresh(places);

    // The GPS (arrived: the waypoint goes).
    if (m_hasWaypoint) {
        if (glm::distance(live.player, m_waypoint) < 25.0f) {
            clearWaypoint();
        } else {
            m_route.update(world, live.player, m_waypoint, m_time);
        }
    }

    // The mission's route (to its first mark that wants one).
    {
        const MapBlip* target = nullptr;
        for (const MapBlip& b : live.blips)
            if (b.route) {
                target = &b;
                break;
            }
        if (target && glm::distance(live.player, target->at) > 12.0f)
            m_missionRoute.update(world, live.player, target->at, m_time);
        else
            m_missionRoute.clear();
    }

    // The street you're on (looked up a few times a second).
    m_hereAge += dt;
    if (m_hereAge > 0.3f) {
        m_hereAge = 0.0f;
        const float pitch = world.pitch();
        const glm::vec2 g = (live.player - world.origin()) / pitch;
        const int lx = int(std::lround(g.x)), lz = int(std::lround(g.y));
        const float dx = std::abs(g.x - float(lx)) * pitch, dz = std::abs(g.y - float(lz)) * pitch;
        const int bx = world.blockX(live.player.x), bz = world.blockZ(live.player.y);
        const bool onX = dz < 12.0f && world.roadAlongX(bx, lz); // a road running east-west
        const bool onZ = dx < 12.0f && world.roadAlongZ(lx, bz);
        if (onX && (!onZ || dz < dx))
            m_here = world.streetNameX(lz, bx);
        else if (onZ)
            m_here = world.streetNameZ(lx, bz);
        else if (dz < dx && world.roadAlongX(bx, lz))
            m_here = world.streetNameX(lz, bx);
        else if (world.roadAlongZ(lx, bz))
            m_here = world.streetNameZ(lx, bz);
        else
            m_here.clear();
        if (const District* d = world.districtAt(live.player))
            m_hereArea = d->name;
        else if (const Settlement* s = world.settlementAt(live.player))
            m_hereArea = s->name;
        else {
            const int c = world.countyAt(live.player);
            m_hereArea = c >= 0 && c < int(world.counties().size()) ? world.counties()[size_t(c)].name : "";
        }
        if (m_here.empty() && !world.isUrban(bx, bz))
            m_here = live.driving ? "Country road" : "";
    }

    // The 3D buildings rise out of the minimap (and sink back) over a moment.
    m_shown3d += ((live.buildings3d ? 1.0f : 0.0f) - m_shown3d) * (1.0f - std::exp(-7.0f * dt));
    if (m_shown3d < 0.01f && !live.buildings3d)
        m_shown3d = 0.0f;

    // The minimap pulls back when you drive fast.
    {
        const float target = live.driving ? 0.75f - 0.4f * smooth(6.0f, 38.0f, live.speed) : 1.0f;
        m_miniScale += (target - m_miniScale) * (1.0f - std::exp(-2.5f * dt));
    }

    if (!m_open)
        return;

    // --- The full map's controls ---
    const Layout l(screen, *m_places);
    glm::vec2 boundsMin, boundsMax;
    mapBounds(boundsMin, boundsMax);
    const glm::vec2 span = boundsMax - boundsMin;
    // Zoomed right out the whole map fits in the space beside the key, not under it.
    const float freeLeft = l.legend.x + l.legendSize.x + 16.0f * l.u;
    const float freeW = std::max(l.W - freeLeft - 16.0f * l.u, l.W * 0.5f);
    const float minScale = std::min(freeW / (span.x * 0.96f), (l.H - l.top - l.bottom) / (span.y * 0.86f));
    // The centre that puts the whole map in the middle of that space at a given scale.
    const float freeMid = l.W - freeW * 0.5f - 16.0f * l.u;
    auto fitCentre = [&](float scale) {
        return glm::vec2((boundsMin.x + boundsMax.x) * 0.5f - (freeMid - l.W * 0.5f) / scale,
                         (boundsMin.y + boundsMax.y) * 0.5f);
    };
    const float maxScale = 4.0f * l.u;
    m_full.screenCentre = {l.W * 0.5f, l.H * 0.5f};
    m_full.clipMin = {0.0f, 0.0f};
    m_full.clipMax = {l.W, l.H};
    m_full.clip = false;
    if (m_full.scale <= 0.0f) {
        m_full.scale = 0.32f * l.u;
        m_targetScale = m_full.scale;
    }
    m_cursor = in.cursor;

    // Legend rows under the cursor.
    m_legendHover = -1;
    const int row = l.rowAt(m_cursor);
    const int shown = int(l.cats.size());
    if (row >= 1 && row <= shown)
        m_legendHover = l.cats[size_t(row - 1)];
    else if (row == shown + 1)
        m_legendHover = kCategoryCount;
    else if (row == shown + 2 && l.tiers) {
        // Tier chips: four across the row's right part.
        const float x0 = l.legend.x + 110.0f * l.u, w = (l.legendSize.x - 124.0f * l.u) / 4.0f;
        const int chip = int((m_cursor.x - x0) / w);
        if (m_cursor.x >= x0 && chip >= 0 && chip < 4)
            m_legendHover = 100 + chip;
    }

    const bool pressed = in.leftDown && !m_wasLeftDown;
    const bool released = !in.leftDown && m_wasLeftDown;
    m_wasLeftDown = in.leftDown;
    const bool overCard = m_selected >= 0 && m_cursor.x > l.card.x && m_cursor.y < l.H - l.bottom;
    if (pressed) {
        if (m_legendHover >= 0 && m_legendHover < kCategoryCount) {
            m_filter[size_t(m_legendHover)] = !m_filter[size_t(m_legendHover)];
        } else if (m_legendHover == kCategoryCount) {
            const bool anyOn = std::any_of(m_filter.begin(), m_filter.end(), [](bool b) { return b; });
            m_filter.fill(!anyOn);
        } else if (m_legendHover >= 100) {
            m_minTier = m_legendHover - 100 + 1;
            m_filter[size_t(PlaceCategory::Rob)] = true;
        } else if (row < 0 && !overCard) {
            m_dragging = true;
            m_dragFrom = m_pressAt = m_cursor;
        }
    }
    if (m_dragging) {
        const glm::vec2 d = m_cursor - m_dragFrom;
        m_full.centre -= d / m_full.scale;
        m_dragFrom = m_cursor;
        if (released) {
            m_dragging = false;
            if (glm::distance(m_cursor, m_pressAt) < 5.0f * l.u)
                m_selected = m_hover; // a click: pick the icon (or nothing)
        }
    }

    // Zoom: the wheel zooms about the cursor, Q / E about the middle; eased, never sluggish.
    if (in.scroll != 0.0f) {
        m_targetScale = std::clamp(m_targetScale * std::pow(1.3f, in.scroll), minScale, maxScale);
        m_dragFrom = m_cursor;
    }
    if (in.zoom != 0.0f)
        m_targetScale = std::clamp(m_targetScale * std::exp(in.zoom * 2.2f * dt), minScale, maxScale);
    m_targetScale = std::clamp(m_targetScale, minScale, maxScale);
    if (std::abs(std::log(m_targetScale / m_full.scale)) > 1e-4f) {
        const glm::vec2 anchor = in.zoom != 0.0f ? m_full.screenCentre : m_cursor;
        const glm::vec2 w = m_full.toWorld(anchor);
        const float k = 1.0f - std::exp(-16.0f * dt);
        m_full.scale *= std::pow(m_targetScale / m_full.scale, k);
        if (std::abs(std::log(m_targetScale / m_full.scale)) < 2e-3f)
            m_full.scale = m_targetScale;
        m_full.centre = w - (anchor - m_full.screenCentre) / m_full.scale;
    }
    // Keys pan at a steady speed on screen.
    m_full.centre += in.pan * (720.0f * l.u / m_full.scale) * dt;
    // Near the widest zoom the view settles on the whole map beside the key.
    const float wide = std::clamp((std::log(m_full.scale) - std::log(minScale)) / std::log(1.6f), 0.0f, 1.0f);
    if (wide < 1.0f && in.pan == glm::vec2(0.0f) && !m_dragging) {
        const float k = wide <= 0.0f ? 1.0f : (1.0f - wide) * (1.0f - std::exp(-10.0f * dt));
        m_full.centre += (fitCentre(m_full.scale) - m_full.centre) * k;
    }
    m_full.centre = glm::clamp(m_full.centre, glm::min(boundsMin, fitCentre(m_full.scale)), boundsMax);

    // Waypoints.
    if (in.rightPressed || in.waypointKey) {
        if (m_hoverWaypoint && in.rightPressed) {
            clearWaypoint();
        } else if (m_hover >= 0) {
            setWaypoint(m_places->all()[size_t(m_hover)].position);
            m_selected = m_hover;
        } else if (in.waypointKey && m_selected >= 0) {
            setWaypoint(m_places->all()[size_t(m_selected)].position);
        } else if (row < 0) {
            setWaypoint(m_full.toWorld(m_cursor));
        }
    }
    if (in.clearKey)
        clearWaypoint();
}

// ------------------------------------------------------------------ drawing

void MapUi::draw(std::vector<redline::OverlayVertex>& out, glm::ivec2 screen, const MapLive& live, bool hidden)
{
    if (!m_fontReady || screen.x <= 0 || screen.y <= 0)
        return;
    m_target = &out;
    if (m_open) {
        m_canvas.append(out);
        drawFullMap(screen, live);
    } else if (!hidden) {
        m_canvas.append(out);
        drawMinimap(screen, live);
    }
}

void MapUi::drawTerrain(MapPainter& p, bool full)
{
    const MapView& v = p.view();
    const float s = v.scale;
    const MapGeometry& g = *m_geometry;
    const glm::vec2 origin = g.worldMin();
    glm::vec2 mn, mx;
    v.worldBounds(mn, mx);

    // Water everywhere, then the land on top.
    {
        const glm::vec2 q[4] = {v.clipMin, {v.clipMax.x, v.clipMin.y}, v.clipMax, {v.clipMin.x, v.clipMax.y}};
        p.convexScreen(q, 4, kWater);
    }
    // The states across the water, under this one's own (their squares never overlap it).
    for (const Neighbour& n : m_neighbours) {
        if (!n.geometry)
            continue;
        drawContourAt(p, pickLevel(n.geometry->land(), s, 2.0f), n.offset, kLand);
        drawContourAt(p, pickLevel(n.geometry->forest(), s, 3.0f), n.offset, kForest);
        const float alpha[MapGeometry::kHeightBands] = {0.035f, 0.05f, 0.07f, 0.16f};
        for (int b = 0; b < MapGeometry::kHeightBands; ++b)
            drawContourAt(p, pickLevel(n.geometry->heights()[size_t(b)], s, 3.0f), n.offset, Rgba::white(alpha[b]));
    }
    drawContour(p, pickLevel(g.land(), s, 2.0f), origin, kLand);
    drawContour(p, pickLevel(g.forest(), s, 3.0f), origin, kForest);
    const float hillAlpha[MapGeometry::kHeightBands] = {0.035f, 0.05f, 0.07f, 0.16f};
    for (int b = 0; b < MapGeometry::kHeightBands; ++b)
        drawContour(p, pickLevel(g.heights()[size_t(b)], s, 3.0f), origin, Rgba::white(hillAlpha[b]));

    // Blocks.
    for (const MapBlock& b : g.blocks()) {
        if (b.max.x < mn.x || b.min.x > mx.x || b.max.y < mn.y || b.min.y > mx.y)
            continue;
        if (b.kind == BlockKind::Shore)
            continue; // the lakefront: the land's own shape draws it (no stair steps)
        const Rgba col = b.kind == BlockKind::Urban ? kUrban : b.kind == BlockKind::Park ? kPark : kLandmark;
        p.rectWorld(b.min, b.max, col);
    }

    // Rivers and streams (the land shape has them too; this keeps them visible zoomed out).
    for (const MapGeometry::Water& w : g.rivers()) {
        const float width = 2.0f * w.halfWidth * s;
        if (w.halfWidth < 5.0f && s < 0.06f)
            continue;
        p.polylineWorld(w.points, std::max(width, w.halfWidth < 5.0f ? 1.0f : 1.6f), kWater);
    }

    // Roads: country roads always; the city's mile arterials soon after, then
    // the half-mile arterials; side streets once the blocks are big enough to
    // see between (the street hierarchy, roads/RoadNetwork.h).
    const float pitchPx = m_world.pitch() * s;
    const bool streets = pitchPx >= 5.0f;
    const bool miles = pitchPx >= 1.6f, halfMiles = pitchPx >= 3.0f;
    const bool casing = s > 0.22f;
    const float streetW = std::max(1.2f, 14.0f * s * 0.85f);
    const float arterialW = std::max(1.4f, 14.0f * s * 1.05f);
    const float countryW = std::max(full ? 1.5f : 1.8f, 9.0f * s);
    auto visible = [&](const MapRoad& r) {
        return std::max(r.a.x, r.b.x) >= mn.x - 20.0f && std::min(r.a.x, r.b.x) <= mx.x + 20.0f &&
               std::max(r.a.y, r.b.y) >= mn.y - 20.0f && std::min(r.a.y, r.b.y) <= mx.y + 20.0f;
    };
    using roads::StreetClass;
    // Side streets first, arterials over them.
    for (int layer = 0; layer < 2; ++layer)
        for (int pass = casing ? 0 : 1; pass < 2; ++pass)
            for (const MapRoad& r : g.roads()) {
                const bool country = r.kind == RoadKind::Country;
                const bool arterial = !country && (r.cls == StreetClass::Mile || r.cls == StreetClass::HalfMile);
                if (int(arterial) != layer)
                    continue;
                const bool shown = country || r.kind == RoadKind::Bridge || streets ||
                                   (r.cls == StreetClass::Mile && miles) || (r.cls == StreetClass::HalfMile && halfMiles);
                if (!shown || !visible(r))
                    continue;
                const float w = country ? countryW : arterial ? arterialW : streetW;
                if (pass == 0)
                    p.lineWorld(r.a, r.b, w + 2.0f, kCasing);
                else
                    p.lineWorld(r.a, r.b, w, country ? kCountry : arterial ? kArterial : (s > 0.4f ? kStreetNear : kStreet));
            }

    // Expressways, tollways, the parkway and the state highways, over everything.
    {
        const roads::RoadNetwork& net = m_world.roads();
        std::vector<glm::vec2> pts;
        for (int pass = 0; pass < 2; ++pass)
            for (const roads::Route& r : net.routes()) {
                if (r.max.x < mn.x - 50.0f || r.min.x > mx.x + 50.0f || r.max.y < mn.y - 50.0f || r.min.y > mx.y + 50.0f)
                    continue;
                const int step = s > 0.5f ? 1 : s > 0.15f ? 2 : 4;
                pts.clear();
                for (size_t i = 0; i < r.samples.size(); i += size_t(step))
                    pts.push_back(r.samples[i].p);
                pts.push_back(r.samples.back().p);
                // A ramp takes its route's colour, drawn thin.
                const roads::RouteKind kind = r.parent >= 0 ? net.routes()[size_t(r.parent)].spec.kind : r.spec.kind;
                const bool big = r.spec.kind != roads::RouteKind::Highway && r.spec.kind != roads::RouteKind::Ramp;
                const float w = std::max(big ? 2.6f : 1.8f, 2.0f * r.halfWidth * s);
                Rgba col = kind == roads::RouteKind::Expressway ? Rgba{0.949f, 0.722f, 0.294f, 1.0f}
                         : kind == roads::RouteKind::Tollway    ? Rgba{0.906f, 0.533f, 0.290f, 1.0f}
                         : kind == roads::RouteKind::Parkway    ? Rgba{0.498f, 0.812f, 0.561f, 1.0f}
                                                                       : Rgba{0.914f, 0.886f, 0.812f, 1.0f};
                if (pass == 0)
                    p.polylineWorld(pts, w + 2.0f, kCasing);
                else
                    p.polylineWorld(pts, w, col);
            }
    }

    // Scamtrak's line round the island (planned: no trains yet).
    for (const roads::RailLine& line : m_world.roads().rail()) {
        if (!line.intercity)
            continue;
        std::vector<glm::vec2> pts;
        const int step = s > 0.15f ? 2 : 6;
        for (size_t i = 0; i < line.track.samples.size(); i += size_t(step))
            pts.push_back(line.track.samples[i].p);
        pts.push_back(line.track.samples.back().p);
        p.polylineWorld(pts, 4.0f, kCasing);
        p.polylineWorld(pts, 2.2f, Rgba{0.710f, 0.549f, 1.0f, 1.0f});
    }

    // The island ferries: a dashed line over the water, dock to pier.
    for (const roads::FerryLine& f : roads::RoadNetwork::ferries()) {
        const glm::vec2 d = f.to - f.from;
        const float len = glm::length(d);
        const float dash = std::max(40.0f, 7.0f / std::max(s, 0.01f));
        for (float t = 0.0f; t < len; t += dash * 2.0f) {
            const std::vector<glm::vec2> seg = {f.from + d * (t / len), f.from + d * (std::min(t + dash, len) / len)};
            p.polylineWorld(seg, 2.0f, Rgba{0.420f, 0.780f, 0.900f, 0.95f});
        }
    }

    // The El, on the full map.
    if (full && s > 0.09f)
        for (const ElPath& e : g.el())
            p.polylineWorld(e.points, std::clamp(9.0f * s, 1.5f, 3.5f), {e.r, e.g, e.b, 0.85f});
}

void MapUi::drawRoute(MapPainter& p, float width)
{
    if (m_hasWaypoint && m_route.active()) {
        p.polylineWorld(m_route.points(), width + 3.0f, kCasing.withAlpha(0.9f));
        p.polylineWorld(m_route.points(), width, kRoute);
    }
    if (m_missionRoute.active()) {
        p.polylineWorld(m_missionRoute.points(), width + 3.0f, kCasing.withAlpha(0.9f));
        p.polylineWorld(m_missionRoute.points(), width, kMissionRoute);
    }
}

void MapUi::drawBlips(const MapPainter& p, const MapLive& live, float size, bool minimap, glm::vec2 frameMin, glm::vec2 frameMax)
{
    const MapView& v = p.view();
    for (const MapBlip& b : live.blips) {
        glm::vec2 s = v.toScreen(b.at);
        if (minimap) {
            const float inset = 12.0f * size / 9.0f;
            const bool inside = s.x > frameMin.x + inset && s.x < frameMax.x - inset && s.y > frameMin.y + inset &&
                                s.y < frameMax.y - inset;
            if (!inside) {
                if (!b.edge && !b.route)
                    continue;
                const glm::vec2 c = v.screenCentre, d = s - c;
                float t = 1.0f;
                if (d.x > 0.0f) t = std::min(t, (frameMax.x - inset - c.x) / d.x);
                if (d.x < 0.0f) t = std::min(t, (frameMin.x + inset - c.x) / d.x);
                if (d.y > 0.0f) t = std::min(t, (frameMax.y - inset - c.y) / d.y);
                if (d.y < 0.0f) t = std::min(t, (frameMin.y + inset * 2.0f - c.y) / d.y);
                s = c + d * t;
            }
        }
        const Rgba dark{0.02f, 0.02f, 0.03f, 0.9f};
        if (b.letter) {
            m_canvas.disc(s, size * 1.05f + 1.6f, dark);
            m_canvas.disc(s, size * 1.05f, b.colour);
            const char text[2] = {b.letter, 0};
            m_canvas.text(text, {s.x, s.y + m_canvas.capHeight(size * 1.5f) * 0.5f}, size * 1.5f, dark, TextAlign::Center);
        } else {
            m_canvas.disc(s, size * 0.8f + 1.8f, dark);
            m_canvas.disc(s, size * 0.8f, b.colour);
            m_canvas.disc(s, size * 0.3f, dark);
        }
    }
}

void MapUi::drawWanted(MapPainter& p, const MapLive& live)
{
    if (live.stars <= 0)
        return;
    const bool blue = std::fmod(m_time, 1.0f) < 0.5f;
    const Rgba col = blue ? Rgba{0.25f, 0.45f, 1.0f, 1.0f} : Rgba{1.0f, 0.22f, 0.22f, 1.0f};
    if (!live.hot && live.searchRadius > 0.0f) {
        const glm::vec2 c = p.view().toScreen(live.searchCentre);
        const float r = live.searchRadius * p.view().scale;
        p.discScreen(c, r, col.withAlpha(0.07f), 64);
        p.ringScreen(c, r, 2.0f, col.withAlpha(0.75f), 64);
    }
    const float dot = 4.5f * std::max(p.view().scale / 0.7f, 1.0f);
    for (const glm::vec2& pos : live.police) {
        const glm::vec2 c = p.view().toScreen(pos);
        if (p.view().clip && !p.view().inside(c, -6.0f))
            continue;
        p.canvas().disc(c, std::min(dot, 7.0f) + 1.5f, Rgba::white(0.9f));
        p.canvas().disc(c, std::min(dot, 7.0f), col);
    }
}

void MapUi::drawGlyph(Glyph g, glm::vec2 c, float r, Rgba col)
{
    redline::OverlayCanvas& k = m_canvas;
    const float s = r * 0.52f; // the glyph's half size
    const float t = std::max(1.2f, r * 0.16f); // stroke
    switch (g) {
    case Glyph::Dollar:
        k.text("$", {c.x, c.y + k.capHeight(r * 1.5f) * 0.5f}, r * 1.5f, col, TextAlign::Center);
        break;
    case Glyph::LetterP:
        k.text("P", {c.x, c.y + k.capHeight(r * 1.5f) * 0.5f}, r * 1.5f, col, TextAlign::Center);
        break;
    case Glyph::Question:
        k.text("?", {c.x, c.y + k.capHeight(r * 1.5f) * 0.5f}, r * 1.5f, col, TextAlign::Center);
        break;
    case Glyph::Bank:
        k.triangle({c.x - s * 1.05f, c.y - s * 0.35f}, {c.x, c.y - s * 1.0f}, {c.x + s * 1.05f, c.y - s * 0.35f}, col);
        for (int i = -1; i <= 1; ++i)
            k.rect({c.x + float(i) * s * 0.62f - t * 0.45f, c.y - s * 0.3f}, {t * 0.9f, s * 1.0f}, col);
        k.rect({c.x - s, c.y + s * 0.72f}, {s * 2.0f, t}, col);
        break;
    case Glyph::Diamond:
        k.quad({c.x - s, c.y - s * 0.3f}, {c.x - s * 0.5f, c.y - s * 0.8f}, {c.x + s * 0.5f, c.y - s * 0.8f},
               {c.x + s, c.y - s * 0.3f}, col);
        k.triangle({c.x - s, c.y - s * 0.3f}, {c.x + s, c.y - s * 0.3f}, {c.x, c.y + s * 0.95f}, col);
        break;
    case Glyph::Bag:
        k.rect({c.x - s * 0.8f, c.y - s * 0.35f}, {s * 1.6f, s * 1.3f}, col);
        k.arc({c.x, c.y - s * 0.35f}, s * 0.38f, s * 0.38f + t, 3.14159f, 6.28318f, col, 10);
        break;
    case Glyph::Fork:
        k.rect({c.x - s * 0.55f - t * 0.5f, c.y - s * 0.2f}, {t, s * 1.2f}, col);
        for (int i = -1; i <= 1; ++i)
            k.rect({c.x - s * 0.55f + float(i) * s * 0.3f - t * 0.35f, c.y - s}, {t * 0.7f, s * 0.75f}, col);
        k.rect({c.x - s * 0.55f - s * 0.3f - t * 0.35f, c.y - s * 0.3f}, {s * 0.6f + t * 0.7f, t * 0.8f}, col);
        k.rect({c.x + s * 0.45f - t * 0.5f, c.y - s * 0.2f}, {t, s * 1.2f}, col);
        k.quad({c.x + s * 0.45f - t * 0.5f, c.y - s * 0.2f}, {c.x + s * 0.45f - t * 0.5f, c.y - s},
               {c.x + s * 0.8f, c.y - s * 0.55f}, {c.x + s * 0.8f, c.y - s * 0.2f}, col);
        break;
    case Glyph::Pump:
        k.rect({c.x - s * 0.75f, c.y - s * 0.85f}, {s * 1.05f, s * 1.75f}, col);
        k.rect({c.x - s * 0.55f, c.y - s * 0.6f}, {s * 0.65f, s * 0.45f}, Rgba::black(0.0f));
        k.line({c.x + s * 0.3f, c.y - s * 0.5f}, {c.x + s * 0.8f, c.y - s * 0.2f}, t, col);
        k.line({c.x + s * 0.8f, c.y - s * 0.2f}, {c.x + s * 0.8f, c.y + s * 0.5f}, t, col);
        break;
    case Glyph::Wrench:
        k.line({c.x - s * 0.7f, c.y + s * 0.7f}, {c.x + s * 0.3f, c.y - s * 0.3f}, t * 1.4f, col);
        k.arc({c.x + s * 0.45f, c.y - s * 0.45f}, s * 0.25f, s * 0.25f + t * 1.2f, -2.4f, 2.4f + 0.0f, col, 12);
        break;
    case Glyph::House:
    case Glyph::Cabin:
        k.triangle({c.x - s * 1.0f, c.y - s * 0.05f}, {c.x, c.y - s * 0.95f}, {c.x + s * 1.0f, c.y - s * 0.05f}, col);
        k.rect({c.x - s * 0.68f, c.y - s * 0.1f}, {s * 1.36f, s * 0.95f}, col);
        if (g == Glyph::Cabin)
            k.rect({c.x + s * 0.35f, c.y - s * 0.95f}, {s * 0.28f, s * 0.5f}, col);
        break;
    case Glyph::Flag:
        k.rect({c.x - s * 0.7f, c.y - s * 0.95f}, {t, s * 1.9f}, col);
        k.triangle({c.x - s * 0.7f + t, c.y - s * 0.95f}, {c.x + s * 0.85f, c.y - s * 0.5f}, {c.x - s * 0.7f + t, c.y - s * 0.05f}, col);
        break;
    case Glyph::Star:
        for (int i = 0; i < 5; ++i) {
            const float a = -1.5708f + float(i) * 1.25664f;
            const float a1 = a + 0.6283f, a2 = a - 0.6283f;
            const glm::vec2 tip = c + glm::vec2(std::cos(a), std::sin(a)) * s * 1.05f;
            const glm::vec2 l1 = c + glm::vec2(std::cos(a1), std::sin(a1)) * s * 0.42f;
            const glm::vec2 l2 = c + glm::vec2(std::cos(a2), std::sin(a2)) * s * 0.42f;
            k.triangle(tip, l1, l2, col);
            k.triangle(c, l1, l2, col);
        }
        break;
    case Glyph::GarageDoor:
        k.triangle({c.x - s, c.y - s * 0.35f}, {c.x, c.y - s * 0.95f}, {c.x + s, c.y - s * 0.35f}, col);
        for (int i = 0; i < 3; ++i)
            k.rect({c.x - s * 0.72f, c.y - s * 0.22f + float(i) * s * 0.36f}, {s * 1.44f, t * 0.85f}, col);
        break;
    case Glyph::Lock:
        k.rect({c.x - s * 0.7f, c.y - s * 0.1f}, {s * 1.4f, s * 1.0f}, col);
        k.arc({c.x, c.y - s * 0.1f}, s * 0.4f, s * 0.4f + t, 3.14159f, 6.28318f, col, 10);
        k.rect({c.x - s * 0.4f - t, c.y - s * 0.12f}, {t, s * 0.02f + 1.0f}, col);
        break;
    case Glyph::Wave:
        for (int row = 0; row < 2; ++row) {
            const float y = c.y - s * 0.25f + float(row) * s * 0.6f;
            for (int i = 0; i < 4; ++i) {
                const float x0 = c.x - s + float(i) * s * 0.5f;
                k.line({x0, y + (i % 2 ? -s * 0.18f : s * 0.18f)}, {x0 + s * 0.5f, y + (i % 2 ? s * 0.18f : -s * 0.18f)}, t, col);
            }
        }
        break;
    case Glyph::Sail:
        k.triangle({c.x - s * 0.05f, c.y - s}, {c.x - s * 0.05f, c.y + s * 0.3f}, {c.x - s * 0.85f, c.y + s * 0.3f}, col);
        k.triangle({c.x + s * 0.12f, c.y - s * 0.7f}, {c.x + s * 0.12f, c.y + s * 0.3f}, {c.x + s * 0.75f, c.y + s * 0.3f}, col);
        k.quad({c.x - s, c.y + s * 0.45f}, {c.x + s, c.y + s * 0.45f}, {c.x + s * 0.65f, c.y + s * 0.85f},
               {c.x - s * 0.65f, c.y + s * 0.85f}, col);
        break;
    case Glyph::Shield: {
        const glm::vec2 a{c.x - s * 0.8f, c.y - s * 0.8f}, b{c.x + s * 0.8f, c.y - s * 0.8f};
        const glm::vec2 d{c.x + s * 0.8f, c.y + s * 0.05f}, e{c.x, c.y + s * 0.95f}, f{c.x - s * 0.8f, c.y + s * 0.05f};
        k.quad(a, b, d, f, col);
        k.triangle(f, d, e, col);
        break;
    }
    case Glyph::Cross:
        k.rect({c.x - s * 0.28f, c.y - s * 0.85f}, {s * 0.56f, s * 1.7f}, col);
        k.rect({c.x - s * 0.85f, c.y - s * 0.28f}, {s * 1.7f, s * 0.56f}, col);
        break;
    case Glyph::Flame:
        k.disc({c.x, c.y + s * 0.3f}, s * 0.6f, col);
        k.triangle({c.x - s * 0.58f, c.y + s * 0.22f}, {c.x + s * 0.1f, c.y - s * 1.0f}, {c.x + s * 0.58f, c.y + s * 0.22f}, col);
        break;
    case Glyph::Crosshair:
        k.ring(c, s * 0.62f, t, col);
        k.rect({c.x - t * 0.5f, c.y - s}, {t, s * 0.55f}, col);
        k.rect({c.x - t * 0.5f, c.y + s * 0.45f}, {t, s * 0.55f}, col);
        k.rect({c.x - s, c.y - t * 0.5f}, {s * 0.55f, t}, col);
        k.rect({c.x + s * 0.45f, c.y - t * 0.5f}, {s * 0.55f, t}, col);
        break;
    case Glyph::Peak:
        k.triangle({c.x - s * 1.05f, c.y + s * 0.7f}, {c.x - s * 0.2f, c.y - s * 0.8f}, {c.x + s * 0.65f, c.y + s * 0.7f}, col);
        k.triangle({c.x - s * 0.05f, c.y + s * 0.7f}, {c.x + s * 0.5f, c.y - s * 0.25f}, {c.x + s * 1.05f, c.y + s * 0.7f}, col);
        break;
    case Glyph::Paw:
        k.disc({c.x, c.y + s * 0.3f}, s * 0.48f, col);
        k.disc({c.x - s * 0.62f, c.y - s * 0.25f}, s * 0.22f, col);
        k.disc({c.x - s * 0.22f, c.y - s * 0.68f}, s * 0.22f, col);
        k.disc({c.x + s * 0.22f, c.y - s * 0.68f}, s * 0.22f, col);
        k.disc({c.x + s * 0.62f, c.y - s * 0.25f}, s * 0.22f, col);
        break;
    case Glyph::Pin:
    default:
        k.disc(c, s * 0.42f, col);
        break;
    }
}

void MapUi::drawBadge(glm::vec2 c, float r, const MapPlace& place, bool highlight)
{
    const bool owned = m_places->owned(place);
    const Rgba fill = catColour(place, owned);
    const float lum = 0.3f * fill.r + 0.59f * fill.g + 0.11f * fill.b;
    const Rgba ink = lum > 0.55f ? Rgba{0.07f, 0.08f, 0.09f, 0.92f} : Rgba::white(0.96f);
    if (highlight) {
        m_canvas.disc(c, r + 5.0f, Rgba::white(0.25f));
        m_canvas.disc(c, r + 2.6f, Rgba::white(1.0f));
    } else {
        m_canvas.disc(c, r + 1.6f, {0.02f, 0.02f, 0.03f, 0.75f});
    }
    m_canvas.disc(c, r, fill);
    drawGlyph(place.glyph, c, r, ink);
    // Rob targets: their tier as pips under the icon.
    if (place.robTier > 0 && r >= 6.0f) {
        const float pr = std::max(1.6f, r * 0.2f), gap = pr * 2.9f;
        const float x0 = c.x - gap * float(place.robTier - 1) * 0.5f;
        for (int i = 0; i < place.robTier; ++i) {
            const glm::vec2 pc{x0 + gap * float(i), c.y + r + pr + 2.5f};
            m_canvas.disc(pc, pr + 1.0f, {0.02f, 0.02f, 0.03f, 0.8f});
            m_canvas.disc(pc, pr, Rgba::white());
        }
    }
    if (owned && r >= 6.0f)
        m_canvas.ring(c, r + 3.2f, 1.6f, kOwned);
}

int MapUi::drawPlaces(MapPainter& p, float r, glm::vec2 cursor, bool hover, int selected, float zoom)
{
    const MapView& v = p.view();
    const auto& all = m_places->all();
    // Zoomed out, only the places that matter most (heists, big scores, your homes,
    // stadiums...); everything once you're down at street level.
    const int minPriority = zoom < 0.11f ? 60 : zoom < 0.2f ? 45 : zoom < 0.4f ? 33 : zoom < 0.7f ? 21 : 0;
    const float spacing = zoom < 0.55f ? 2.5f : 2.1f;
    // Decluttering: the most important icon keeps its spot; others too close are left out.
    const float cell = r * spacing;
    std::unordered_map<int64_t, std::vector<glm::vec2>> taken;
    auto key = [](int x, int y) { return (int64_t(x) << 32) ^ int64_t(uint32_t(y)); };
    auto isFree = [&](glm::vec2 s) {
        const int cx = int(std::floor(s.x / cell)), cy = int(std::floor(s.y / cell));
        for (int y = cy - 1; y <= cy + 1; ++y)
            for (int x = cx - 1; x <= cx + 1; ++x) {
                auto it = taken.find(key(x, y));
                if (it == taken.end())
                    continue;
                for (const glm::vec2& o : it->second)
                    if (glm::distance(o, s) < r * spacing)
                        return false;
            }
        for (const glm::vec4& b : m_labelBoxes) // names on the map stay readable
            if (s.x + r > b.x && s.x - r < b.z && s.y + r > b.y && s.y - r < b.w)
                return false;
        return true;
    };
    auto take = [&](glm::vec2 s) { taken[key(int(std::floor(s.x / cell)), int(std::floor(s.y / cell)))].push_back(s); };

    std::vector<std::pair<int, glm::vec2>> drawn;
    if (selected >= 0) {
        const glm::vec2 s = v.toScreen(all[size_t(selected)].position);
        take(s);
        drawn.push_back({selected, s});
    }
    for (int i : m_drawOrder) {
        if (i == selected)
            continue;
        const MapPlace& place = all[size_t(i)];
        if (!shown(place) || place.priority < minPriority || place.type == "Town")
            continue; // (towns: their names are on the map)
        const glm::vec2 s = v.toScreen(place.position);
        if (!v.inside(s, v.clip ? -r - 2.0f : r))
            continue;
        if (!isFree(s))
            continue;
        take(s);
        drawn.push_back({i, s});
    }
    int hovered = -1;
    if (hover) {
        float best = r * 1.4f;
        for (const auto& d : drawn) {
            const float dist = glm::distance(d.second, cursor);
            if (dist < best) {
                best = dist;
                hovered = d.first;
            }
        }
    }
    // Least important first, so the important ones sit on top.
    for (auto it = drawn.rbegin(); it != drawn.rend(); ++it)
        if (it->first != hovered && it->first != selected)
            drawBadge(it->second, r, all[size_t(it->first)], false);
    for (const auto& d : drawn)
        if (d.first == selected || d.first == hovered)
            drawBadge(d.second, r * 1.25f, all[size_t(d.first)], true);
    return hovered;
}

void MapUi::drawPlayer(glm::vec2 c, glm::vec2 dir, float size)
{
    const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    dir = len > 1e-4f ? dir / len : glm::vec2(0.0f, -1.0f);
    const glm::vec2 n(-dir.y, dir.x);
    auto arrow = [&](float k, Rgba col) {
        const glm::vec2 tip = c + dir * size * k, notch = c - dir * size * 0.32f * k;
        const glm::vec2 l = c - dir * size * 0.72f * k + n * size * 0.68f * k;
        const glm::vec2 rr = c - dir * size * 0.72f * k - n * size * 0.68f * k;
        m_canvas.triangle(tip, l, notch, col);
        m_canvas.triangle(tip, notch, rr, col);
    };
    arrow(1.38f, {0.02f, 0.02f, 0.03f, 0.85f});
    arrow(1.0f, Rgba::white());
}

void MapUi::drawWaypointPin(glm::vec2 c, float size)
{
    const glm::vec2 head = c - glm::vec2(0.0f, size * 1.05f);
    const float r = size * 0.55f;
    m_canvas.disc(head, r + 1.6f, {0.02f, 0.02f, 0.03f, 0.85f});
    m_canvas.triangle({c.x - r * 0.75f - 1.2f, head.y + r * 0.45f}, {c.x + r * 0.75f + 1.2f, head.y + r * 0.45f}, {c.x, c.y + 1.8f},
                      {0.02f, 0.02f, 0.03f, 0.85f});
    m_canvas.triangle({c.x - r * 0.75f, head.y + r * 0.45f}, {c.x + r * 0.75f, head.y + r * 0.45f}, c, kWaypoint);
    m_canvas.disc(head, r, kWaypoint);
    m_canvas.disc(head, r * 0.38f, {0.1f, 0.08f, 0.02f, 0.9f});
}

void MapUi::drawLabels(MapPainter& p)
{
    const float s = p.view().scale;
    const float u = p.view().screenCentre.y / 540.0f;
    std::vector<glm::vec4>& boxes = m_labelBoxes;
    boxes.clear();
    auto place = [&](const std::string& text, glm::vec2 at, float size, Rgba col, float tracking) {
        const float w = m_canvas.textWidth(text, size) + tracking * float(text.size());
        const float h = m_canvas.capHeight(size);
        const glm::vec4 box(at.x - w * 0.5f - 6.0f, at.y - h - 4.0f, at.x + w * 0.5f + 6.0f, at.y + 4.0f);
        for (const glm::vec4& b : boxes)
            if (box.x < b.z && box.z > b.x && box.y < b.w && box.w > b.y)
                return;
        boxes.push_back(box);
        if (tracking <= 0.0f) {
            m_canvas.shadowedText(text, at, size, col, TextAlign::Center);
            return;
        }
        float x = at.x - w * 0.5f;
        for (char ch : text) {
            const std::string one(1, ch);
            m_canvas.shadowedText(one, {x, at.y}, size, col);
            x += m_canvas.textWidth(one, size) + tracking;
        }
    };
    // The states across the water, by name, zoomed out; their towns a little closer.
    for (const Neighbour& n : m_neighbours) {
        if (!n.geometry)
            continue;
        const glm::vec2 centre = (n.geometry->worldMin() + n.geometry->worldMax()) * 0.5f + n.offset;
        const glm::vec2 at = p.view().toScreen(centre);
        if (s < 0.11f * u && p.view().inside(at, -20.0f))
            place(upper(n.name), at, 30.0f * u, Rgba::white(0.42f), 4.0f * u);
        for (const MapLabel& l : n.geometry->labels())
            if (l.rank == 1 && s > 0.045f * u && s < 0.9f * u) {
                const glm::vec2 t = p.view().toScreen(l.position + n.offset);
                if (p.view().inside(t, -20.0f))
                    place(upper(l.text), t, 22.0f * u, Rgba::white(0.95f), 0.0f);
            }
    }
    // Most important first (they win the space).
    for (int rank = 0; rank <= 4; ++rank)
        for (const MapLabel& l : m_geometry->labels()) {
            if (l.rank != rank)
                continue;
            const bool isCity = rank == 1 && l.text == "Shy Town";
            bool show = false;
            float size = 18.0f * u;
            Rgba col = Rgba::white(0.85f);
            float tracking = 0.0f;
            switch (rank) {
            case 0: show = s < 0.11f * u; size = 30.0f * u; col = Rgba::white(0.42f); tracking = 4.0f * u; break;
            case 1:
                show = isCity ? s < 0.2f * u : s > 0.045f * u && s < 0.9f * u;
                size = (isCity ? 34.0f : 22.0f) * u;
                col = Rgba::white(0.95f);
                tracking = isCity ? 3.0f * u : 0.0f;
                break;
            case 2: show = s > 0.16f * u && s < 1.6f * u; size = 19.0f * u; col = Rgba::white(0.62f); tracking = 1.5f * u; break;
            case 3: show = s < 0.3f * u; size = 22.0f * u; col = Rgba{0.55f, 0.72f, 0.86f, 0.75f}; tracking = 3.0f * u; break;
            default: show = s > 0.25f * u; size = 16.0f * u; col = Rgba{0.55f, 0.72f, 0.86f, 0.8f}; break;
            }
            if (!show)
                continue;
            const glm::vec2 at = p.view().toScreen(l.position);
            if (!p.view().inside(at, -20.0f))
                continue;
            place(upper(l.text), at, size, col, tracking);
        }
}

// ------------------------------------------------------------------ minimap

void MapUi::drawMinimap(glm::ivec2 screen, const MapLive& live)
{
    const float W = float(screen.x), H = float(screen.y);
    const float u = std::max(H / 1080.0f, 0.5f);
    const glm::vec2 size(330.0f * u, 206.0f * u);
    const glm::vec2 frameMin(36.0f * u, H - 70.0f * u - size.y);
    const glm::vec2 frameMax = frameMin + size;
    (void)W;

    MapView v;
    v.centre = live.player;
    v.scale = m_miniScale * u;
    const float fl = std::sqrt(live.cameraForward.x * live.cameraForward.x + live.cameraForward.y * live.cameraForward.y);
    v.up = fl > 1e-3f ? live.cameraForward / fl : glm::vec2(0.0f, -1.0f);
    v.screenCentre = {frameMin.x + size.x * 0.5f, frameMin.y + size.y * 0.64f};
    v.clipMin = frameMin;
    v.clipMax = frameMax;
    v.clip = true;

    // The frame: dark, or flashing red and blue while the police can see you.
    Rgba border{0.02f, 0.02f, 0.03f, 0.8f};
    if (live.stars > 0 && live.hot)
        border = std::fmod(m_time, 0.7f) < 0.35f ? Rgba{0.95f, 0.18f, 0.2f, 0.95f} : Rgba{0.2f, 0.4f, 1.0f, 0.95f};
    m_canvas.rect(frameMin - glm::vec2(3.0f * u), size + glm::vec2(6.0f * u), border);

    MapPainter p(m_canvas, v);
    drawTerrain(p, false);
    drawWanted(p, live);
    drawRoute(p, 4.0f * u);
    if (m_shown3d > 0.0f)
        drawBuildings3d(p, v.screenCentre + glm::vec2(0.0f, size.y * 0.95f), m_shown3d);
    m_labelBoxes.clear();
    drawPlaces(p, 8.5f * u, {}, false, -1, 1.0f);
    drawBlips(p, live, 8.5f * u, true, frameMin, frameMax);

    // The waypoint: on the edge when it's off the map.
    if (m_hasWaypoint) {
        glm::vec2 s = v.toScreen(m_waypoint);
        const float inset = 12.0f * u;
        if (!v.inside(s, -inset)) {
            const glm::vec2 c = v.screenCentre, d = s - c;
            float t = 1.0f;
            if (d.x > 0.0f) t = std::min(t, (frameMax.x - inset - c.x) / d.x);
            if (d.x < 0.0f) t = std::min(t, (frameMin.x + inset - c.x) / d.x);
            if (d.y > 0.0f) t = std::min(t, (frameMax.y - inset - c.y) / d.y);
            if (d.y < 0.0f) t = std::min(t, (frameMin.y + inset * 2.0f - c.y) / d.y);
            s = c + d * t;
        }
        drawWaypointPin(s, 11.0f * u);
    }

    // You.
    const glm::vec2 c = v.toScreen(live.player);
    drawPlayer(c, v.toScreen(live.player + live.heading) - c, 9.0f * u);

    // North, on the frame's edge.
    {
        const glm::vec2 d = v.toScreen(live.player + glm::vec2(0.0f, -1000.0f)) - c;
        const float inset = 13.0f * u;
        float t = 1e9f;
        if (d.x > 0.0f) t = std::min(t, (frameMax.x - inset - c.x) / d.x);
        if (d.x < 0.0f) t = std::min(t, (frameMin.x + inset - c.x) / d.x);
        if (d.y > 0.0f) t = std::min(t, (frameMax.y - inset - c.y) / d.y);
        if (d.y < 0.0f) t = std::min(t, (frameMin.y + inset - c.y) / d.y);
        const glm::vec2 n = c + d * t;
        m_canvas.disc(n, 10.0f * u, {0.02f, 0.02f, 0.03f, 0.85f});
        m_canvas.text("N", {n.x, n.y + m_canvas.capHeight(17.0f * u) * 0.5f}, 17.0f * u, Rgba::white(), TextAlign::Center);
    }

    // How far to the waypoint, top right.
    if (m_hasWaypoint && m_route.active()) {
        const std::string t = distanceText(m_route.metres());
        const float tw = m_canvas.textWidth(t, 19.0f * u);
        const glm::vec2 at(frameMax.x - 10.0f * u, frameMin.y + 25.0f * u);
        m_canvas.rect({at.x - tw - 26.0f * u, frameMin.y + 6.0f * u}, {tw + 32.0f * u, 26.0f * u}, {0.02f, 0.02f, 0.03f, 0.72f});
        m_canvas.disc({at.x - tw - 13.0f * u, at.y - 7.0f * u}, 4.5f * u, kWaypoint);
        m_canvas.text(t, at, 19.0f * u, Rgba::white(), TextAlign::Right);
    }

    // Health under the map.
    if (live.showHealth) {
        const glm::vec2 at(frameMin.x - 3.0f * u, frameMax.y + 6.0f * u);
        const glm::vec2 bar(size.x + 6.0f * u, 7.0f * u);
        m_canvas.rect(at, bar, {0.02f, 0.02f, 0.03f, 0.75f});
        const float h = std::clamp(live.health / 100.0f, 0.0f, 1.0f);
        const Rgba col = h < 0.35f ? Rgba{0.92f, 0.22f, 0.2f, 1.0f} : Rgba{0.33f, 0.78f, 0.42f, 1.0f};
        m_canvas.rect(at + glm::vec2(1.5f * u), {(bar.x - 3.0f * u) * h, bar.y - 3.0f * u}, col);
    }

    // The street, and the district or town, on a dark tab just above the map.
    if (!m_here.empty() || !m_hereArea.empty()) {
        const std::string street = upper(m_here), area = upper(m_hereArea);
        const float big = 24.0f * u, small = 17.0f * u, pad = 12.0f * u, gap = 10.0f * u;
        float w = pad * 2.0f;
        if (!street.empty())
            w += m_canvas.textWidth(street, big);
        if (!area.empty())
            w += m_canvas.textWidth(area, small) + (street.empty() ? 0.0f : gap);
        const float h = 34.0f * u;
        const glm::vec2 at(frameMin.x - 3.0f * u, frameMin.y - h - 9.0f * u);
        m_canvas.rect(at, {w, h}, {0.02f, 0.02f, 0.03f, 0.78f});
        m_canvas.rect(at, {3.0f * u, h}, Rgba{0.93f, 0.30f, 0.36f, 1.0f}); // Redline's red tick
        float x = at.x + pad;
        const float base = at.y + h * 0.5f + m_canvas.capHeight(big) * 0.5f;
        if (!street.empty())
            x += m_canvas.text(street, {x, base}, big, Rgba::white(0.96f)) + gap;
        if (!area.empty())
            m_canvas.text(area, {x, base}, small, Rgba::white(0.6f));
    }
    // Which way the map is drawn: flat or 3D (comma), bottom right of the frame.
    {
        const glm::vec2 b(frameMax.x - 30.0f * u, frameMax.y - 24.0f * u);
        m_canvas.rect(b, {24.0f * u, 18.0f * u}, {0.02f, 0.02f, 0.03f, 0.7f});
        m_canvas.text(live.buildings3d ? "3D" : "2D", {b.x + 12.0f * u, b.y + 14.5f * u}, 15.0f * u, Rgba::white(0.85f),
                      TextAlign::Center);
    }
}

void MapUi::drawBuildings3d(MapPainter& p, glm::vec2 eye, float lift)
{
    // A camera high above and a little behind you: each point at height h
    // is pushed away from the eye's spot (below the map) by h / (D - h), so
    // towers lean out like seen from a helicopter. Heights are capped so a
    // skyscraper doesn't cover the whole minimap.
    const MapView& v = p.view();
    const float D = 520.0f, maxH = 190.0f;
    glm::vec2 mn, mx;
    v.worldBounds(mn, mx);
    mn -= glm::vec2(90.0f);
    mx += glm::vec2(90.0f);
    if (m_blockBuildings.size() > 6000)
        m_blockBuildings.clear();

    struct Item {
        const BuildingBox* box;
        float order;
    };
    static std::vector<Item> items;
    items.clear();
    const int bx0 = m_world.blockX(mn.x), bx1 = m_world.blockX(mx.x);
    const int bz0 = m_world.blockZ(mn.y), bz1 = m_world.blockZ(mx.y);
    const int n = m_world.blocksPerSide();
    for (int bz = std::max(bz0, 0); bz <= std::min(bz1, n - 1); ++bz)
        for (int bx = std::max(bx0, 0); bx <= std::min(bx1, n - 1); ++bx) {
            const BlockKind kind = m_world.blockKind(bx, bz);
            if (kind != BlockKind::Urban)
                continue;
            const int64_t key = int64_t(bz) * 65536 + bx;
            auto it = m_blockBuildings.find(key);
            if (it == m_blockBuildings.end()) {
                std::vector<BuildingBox> boxes;
                const BlockPlan plan = m_world.planBlock(bx, bz);
                for (const Lot& lot : plan.lots)
                    buildingShape(lot, plan.density, boxes);
                it = m_blockBuildings.emplace(key, std::move(boxes)).first;
            }
            for (const BuildingBox& b : it->second) {
                const glm::vec2 c = v.toScreen((b.min + b.max) * 0.5f);
                // Farthest from the eye first, so nearer buildings cover them; upper tiers after their base.
                items.push_back({&b, -glm::length(c - eye) + b.y0 * 0.01f});
            }
        }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.order < b.order; });

    const glm::vec2 light = glm::normalize(glm::vec2(-0.55f, -0.85f)); // screen: lit from the upper left
    for (const Item& it : items) {
        const BuildingBox& b = *it.box;
        const float y0 = std::min(b.y0, maxH) * lift, y1 = std::min(b.y1, maxH) * lift;
        if (y1 - y0 < 0.3f)
            continue;
        const glm::vec2 w[4] = {b.min, {b.max.x, b.min.y}, b.max, {b.min.x, b.max.y}};
        glm::vec2 lo[4], hi[4];
        for (int i = 0; i < 4; ++i) {
            const glm::vec2 s = v.toScreen(w[i]);
            lo[i] = s + (s - eye) * (y0 / (D - y0));
            hi[i] = s + (s - eye) * (y1 / (D - y1));
        }
        // Roughly off the map even with its lean: skip.
        glm::vec2 smin = glm::min(glm::min(hi[0], hi[1]), glm::min(hi[2], hi[3]));
        glm::vec2 smax = glm::max(glm::max(hi[0], hi[1]), glm::max(hi[2], hi[3]));
        smin = glm::min(smin, glm::min(glm::min(lo[0], lo[1]), glm::min(lo[2], lo[3])));
        smax = glm::max(smax, glm::max(glm::max(lo[0], lo[1]), glm::max(lo[2], lo[3])));
        if (smax.x < v.clipMin.x || smax.y < v.clipMin.y || smin.x > v.clipMax.x || smin.y > v.clipMax.y)
            continue;
        // Which way the corners go round on screen (the view may be mirrored by its turn).
        float area = 0.0f;
        for (int i = 0; i < 4; ++i)
            area += lo[i].x * lo[(i + 1) % 4].y - lo[(i + 1) % 4].x * lo[i].y;
        const float wind = area >= 0.0f ? 1.0f : -1.0f;
        const float tall = std::clamp(b.y1 / 120.0f, 0.0f, 1.0f);
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            const glm::vec2 e = lo[j] - lo[i];
            const glm::vec2 out = glm::normalize(glm::vec2(e.y, -e.x) * wind + glm::vec2(1e-6f));
            if (glm::dot(eye - (lo[i] + lo[j]) * 0.5f, out) <= 0.0f)
                continue; // a wall facing away from the camera
            const float shade = 0.55f + 0.25f * glm::dot(out, light);
            const Rgba col{0.34f * shade + 0.05f, 0.37f * shade + 0.05f, 0.42f * shade + 0.06f, 0.97f};
            const glm::vec2 q[4] = {lo[i], lo[j], hi[j], hi[i]};
            p.convexScreen(q, 4, col);
        }
        // The roof: lighter the taller, with a thin rim.
        const Rgba roof{0.50f + 0.14f * tall, 0.53f + 0.14f * tall, 0.58f + 0.14f * tall, 0.98f};
        p.convexScreen(hi, 4, roof);
        for (int i = 0; i < 4; ++i)
            p.lineScreen(hi[i], hi[(i + 1) % 4], 1.0f, Rgba{0.75f, 0.78f, 0.84f, 0.55f});
    }
}

// ------------------------------------------------------------------ full map

void MapUi::wrapText(const std::string& text, glm::vec2 at, float width, float size, Rgba col, float lineGap, float& y)
{
    std::string line, word;
    auto flush = [&] {
        if (line.empty())
            return;
        m_canvas.text(line, {at.x, y}, size, col);
        y += lineGap;
        line.clear();
    };
    for (size_t i = 0; i <= text.size(); ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (ch != ' ') {
            word += ch;
            continue;
        }
        if (word.empty())
            continue;
        const std::string trial = line.empty() ? word : line + " " + word;
        if (m_canvas.textWidth(trial, size) > width && !line.empty()) {
            flush();
            line = word;
        } else {
            line = trial;
        }
        word.clear();
    }
    flush();
}

void MapUi::drawLegend(const Layout& l)
{
    const float u = l.u;
    if (l.cats.empty())
        return; // (a state with no places yet)
    m_canvas.rect(l.legend, l.legendSize, kPanel);
    float y = l.legend.y + 10.0f * u;
    m_canvas.text("MAP KEY", {l.legend.x + 16.0f * u, y + 22.0f * u}, 22.0f * u, kAccent);
    m_canvas.text("CLICK TO SHOW / HIDE", {l.legend.x + l.legendSize.x - 14.0f * u, y + 21.0f * u}, 15.0f * u,
                  Rgba::white(0.45f), TextAlign::Right);
    y += l.row;
    for (const int c : l.cats) {
        const bool on = m_filter[size_t(c)];
        if (m_legendHover == c)
            m_canvas.rect({l.legend.x + 4.0f * u, y + 1.0f * u}, {l.legendSize.x - 8.0f * u, l.row - 2.0f * u}, Rgba::white(0.07f));
        const CategoryInfo& info = categoryInfo(PlaceCategory(c));
        const glm::vec2 ic(l.legend.x + 28.0f * u, y + l.row * 0.5f);
        MapPlace sample;
        sample.category = PlaceCategory(c);
        sample.glyph = c == int(PlaceCategory::Services) ? Glyph::Shield : c == int(PlaceCategory::Wild) ? Glyph::Crosshair
                     : c == int(PlaceCategory::Rob) ? Glyph::Dollar : c == int(PlaceCategory::Shop) ? Glyph::Bag
                     : c == int(PlaceCategory::Food) ? Glyph::Fork : c == int(PlaceCategory::Gas) ? Glyph::Pump
                     : c == int(PlaceCategory::Garage) ? Glyph::Wrench : c == int(PlaceCategory::Home) ? Glyph::House
                     : c == int(PlaceCategory::Activity) ? Glyph::Flag : c == int(PlaceCategory::Landmark) ? Glyph::Diamond
                     : c == int(PlaceCategory::CarStorage) ? Glyph::GarageDoor : c == int(PlaceCategory::Impound) ? Glyph::Lock
                     : c == int(PlaceCategory::Parking) ? Glyph::LetterP : c == int(PlaceCategory::Dive) ? Glyph::Wave : Glyph::Sail;
        if (on) {
            m_canvas.disc(ic, 10.0f * u, {info.r, info.g, info.b, 1.0f});
            const float lum = 0.3f * info.r + 0.59f * info.g + 0.11f * info.b;
            drawGlyph(sample.glyph, ic, 10.0f * u, lum > 0.55f ? Rgba{0.07f, 0.08f, 0.09f, 0.92f} : Rgba::white(0.96f));
        } else {
            m_canvas.ring(ic, 9.0f * u, 1.5f * u, Rgba::white(0.3f));
        }
        const float base = y + l.row * 0.5f + m_canvas.capHeight(19.0f * u) * 0.5f;
        m_canvas.text(upper(info.name), {l.legend.x + 48.0f * u, base}, 19.0f * u, Rgba::white(on ? 0.92f : 0.35f));
        m_canvas.text(std::to_string(m_places->count(PlaceCategory(c))), {l.legend.x + l.legendSize.x - 16.0f * u, base},
                      17.0f * u, Rgba::white(on ? 0.5f : 0.25f), TextAlign::Right);
        y += l.row;
    }
    {
        const bool anyOn = std::any_of(m_filter.begin(), m_filter.end(), [](bool b) { return b; });
        if (m_legendHover == kCategoryCount)
            m_canvas.rect({l.legend.x + 4.0f * u, y + 1.0f * u}, {l.legendSize.x - 8.0f * u, l.row - 2.0f * u}, Rgba::white(0.07f));
        m_canvas.text(anyOn ? "HIDE ALL" : "SHOW ALL", {l.legend.x + 48.0f * u, y + l.row * 0.5f + m_canvas.capHeight(18.0f * u) * 0.5f},
                      18.0f * u, kAccent.withAlpha(0.9f));
        y += l.row;
    }
    if (l.tiers) {
        const float base = y + l.row * 0.5f + m_canvas.capHeight(17.0f * u) * 0.5f;
        m_canvas.text("ROB TIER", {l.legend.x + 16.0f * u, base}, 17.0f * u, Rgba::white(0.6f));
        const float x0 = l.legend.x + 110.0f * u, w = (l.legendSize.x - 124.0f * u) / 4.0f;
        const char* chips[4] = {"ALL", "2+", "3+", "4"};
        for (int i = 0; i < 4; ++i) {
            const bool on = m_minTier == i + 1;
            const glm::vec2 a(x0 + float(i) * w + 2.0f * u, y + 4.0f * u);
            m_canvas.rect(a, {w - 4.0f * u, l.row - 8.0f * u},
                          on ? Rgba{0.94f, 0.27f, 0.27f, 0.95f} : Rgba::white(m_legendHover == 100 + i ? 0.16f : 0.08f));
            m_canvas.text(chips[i], {a.x + (w - 4.0f * u) * 0.5f, base}, 17.0f * u, Rgba::white(on ? 1.0f : 0.7f), TextAlign::Center);
        }
    }
}

void MapUi::drawCard(const Layout& l, const MapLive& live)
{
    const int index = m_hover >= 0 ? m_hover : m_selected;
    if (index < 0)
        return;
    const MapPlace& p = m_places->all()[size_t(index)];
    const bool owned = m_places->owned(p);
    const float u = l.u;
    const Rgba col = catColour(p, owned);
    const float pad = 20.0f * u, textW = l.cardW - pad * 2.0f;

    // Lay out first (to size the panel), then draw: two passes over the same steps.
    std::vector<redline::OverlayVertex> scratch;
    float height = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        float y = l.card.y + 34.0f * u;
        const glm::vec2 x(l.card.x + pad, 0.0f);
        if (pass == 1) {
            m_canvas.append(*m_target);
            m_canvas.rect(l.card, {l.cardW, height}, kPanel);
            m_canvas.rect(l.card, {5.0f * u, height}, col);
        } else {
            m_canvas.append(scratch); // measuring only
        }
        m_canvas.text(upper(categoryInfo(p.category).name), {x.x, y}, 17.0f * u, col);
        if (p.enterable)
            m_canvas.text("ENTERABLE", {l.card.x + l.cardW - pad, y}, 17.0f * u, Rgba::white(0.55f), TextAlign::Right);
        y += 38.0f * u;
        wrapText(upper(p.name), x, textW, 36.0f * u, Rgba::white(), 36.0f * u, y);
        y -= 4.0f * u;
        std::string sub = upper(p.type);
        if (!p.area.empty())
            sub += "   |   " + upper(p.area);
        wrapText(sub, x, textW, 19.0f * u, Rgba::white(0.62f), 22.0f * u, y);
        y += 8.0f * u;
        if (!p.note.empty()) {
            wrapText(upper(p.note), x, textW, 20.0f * u, Rgba::white(0.86f), 24.0f * u, y);
            y += 8.0f * u;
        }
        auto row = [&](const std::string& label, const std::string& value, Rgba valueCol) {
            m_canvas.rect({x.x, y - 18.0f * u}, {textW, 1.0f}, Rgba::white(0.1f));
            m_canvas.text(label, {x.x, y + 6.0f * u}, 17.0f * u, Rgba::white(0.5f));
            m_canvas.text(value, {x.x + textW, y + 6.0f * u}, 20.0f * u, valueCol, TextAlign::Right);
            y += 32.0f * u;
        };
        y += 14.0f * u;
        if (p.robTier > 0) {
            m_canvas.rect({x.x, y - 18.0f * u}, {textW, 1.0f}, Rgba::white(0.1f));
            m_canvas.text("ROB TIER", {x.x, y + 6.0f * u}, 17.0f * u, Rgba::white(0.5f));
            const std::string name = upper(tierName(p.robTier));
            const float nw = m_canvas.textWidth(name, 20.0f * u);
            m_canvas.text(name, {x.x + textW, y + 6.0f * u}, 20.0f * u, {0.98f, 0.45f, 0.42f, 1.0f}, TextAlign::Right);
            for (int i = 0; i < 4; ++i)
                m_canvas.disc({x.x + textW - nw - 16.0f * u - float(3 - i) * 13.0f * u, y - 1.0f * u}, 4.5f * u,
                              i < p.robTier ? Rgba{0.98f, 0.45f, 0.42f, 1.0f} : Rgba::white(0.18f));
            y += 32.0f * u;
        }
        if (p.carSlots > 0)
            row("CARS KEPT", std::to_string(p.carSlots), Rgba::white());
        if (owned)
            row("STATUS", "OWNED", kOwned);
        else if (p.price > 0)
            row("FOR SALE", money(p.price), kAccent);
        row("DISTANCE", distanceText(glm::distance(live.player, p.position)), Rgba::white());
        y += 4.0f * u;
        const bool isWaypoint = m_hasWaypoint && glm::distance(m_waypoint, p.position) < 1.0f;
        m_canvas.text(isWaypoint ? "WAYPOINT SET" : "RIGHT-CLICK / ENTER  SET WAYPOINT", {x.x, y + 4.0f * u}, 17.0f * u,
                      isWaypoint ? kWaypoint : Rgba::white(0.55f));
        y += 22.0f * u;
        height = y - l.card.y;
    }
}

void MapUi::drawFullMap(glm::ivec2 screen, const MapLive& live)
{
    const Layout l(screen, *m_places);
    const float u = l.u;

    MapPainter p(m_canvas, m_full);
    drawTerrain(p, true);
    drawWanted(p, live);
    drawRoute(p, 5.0f * u);
    drawLabels(p);
    const float s = m_full.scale / u;
    const float r = (7.0f + 4.0f * smooth(0.06f, 0.6f, s)) * u;
    const bool overPanel = l.rowAt(m_cursor) >= 0 || m_cursor.y < l.top || m_cursor.y > l.H - l.bottom;
    m_hover = drawPlaces(p, r, m_cursor, !overPanel && !m_dragging, m_selected, s);
    drawBlips(p, live, r * 1.2f, false, {}, {});

    // The waypoint, you.
    m_hoverWaypoint = false;
    if (m_hasWaypoint) {
        const glm::vec2 w = m_full.toScreen(m_waypoint);
        drawWaypointPin(w, 14.0f * u);
        m_hoverWaypoint = m_hover < 0 && glm::distance(m_cursor, w - glm::vec2(0.0f, 14.0f * u)) < 16.0f * u;
    }
    const glm::vec2 me = m_full.toScreen(live.player);
    m_canvas.disc(me, 26.0f * u, Rgba::white(0.07f));
    drawPlayer(me, live.heading * glm::vec2(1.0f, 1.0f), 12.0f * u);

    // --- Header ---
    m_canvas.rect({0.0f, 0.0f}, {l.W, l.top}, {0.02f, 0.025f, 0.03f, 0.88f});
    m_canvas.rect({0.0f, l.top - 2.0f * u}, {l.W, 2.0f * u}, kAccent.withAlpha(0.8f));
    {
        float x = 28.0f * u;
        x += m_canvas.text(upper(std::string(states::info(m_world.state()).name)), {x, 50.0f * u}, 46.0f * u, Rgba::white());
        std::string where;
        const glm::vec2 c = m_full.centre;
        if (const District* d = m_world.districtAt(c))
            where = "SHY TOWN  |  " + upper(d->name);
        else if (const Settlement* t = m_world.settlementAt(c))
            where = upper(t->name);
        else {
            const int ci = m_world.countyAt(c);
            if (ci >= 0 && ci < int(m_world.counties().size()))
                where = upper(m_world.counties()[size_t(ci)].name);
        }
        m_canvas.text(where, {x + 22.0f * u, 48.0f * u}, 24.0f * u, Rgba::white(0.6f));
    }
    {
        std::string right;
        if (m_hasWaypoint && m_route.active())
            right = "WAYPOINT  " + distanceText(m_route.metres());
        else
            right = "NO WAYPOINT";
        const float tw = m_canvas.text(right, {l.W - 28.0f * u, 46.0f * u}, 24.0f * u,
                                       m_hasWaypoint ? kWaypoint : Rgba::white(0.45f), TextAlign::Right);
        if (live.stars > 0) {
            m_canvas.text("WANTED " + std::to_string(live.stars) + (live.stars == 1 ? " STAR" : " STARS"),
                          {l.W - 56.0f * u - tw, 46.0f * u}, 24.0f * u, {1.0f, 0.35f, 0.3f, 1.0f}, TextAlign::Right);
        }
    }

    drawLegend(l);
    drawCard(l, live);

    // --- Footer: scale, controls, what's under the cursor ---
    m_canvas.rect({0.0f, l.H - l.bottom}, {l.W, l.bottom}, {0.02f, 0.025f, 0.03f, 0.88f});
    {
        const float steps[] = {25, 50, 100, 200, 500, 1000, 2000, 5000};
        float metres = steps[0];
        for (float m : steps)
            if (m * m_full.scale <= 170.0f * u)
                metres = m;
        const float len = metres * m_full.scale;
        const float x = 28.0f * u, y = l.H - l.bottom * 0.5f + 4.0f * u;
        m_canvas.rect({x, y}, {len, 2.0f * u}, Rgba::white(0.85f));
        m_canvas.rect({x, y - 8.0f * u}, {2.0f * u, 10.0f * u}, Rgba::white(0.85f));
        m_canvas.rect({x + len - 2.0f * u, y - 8.0f * u}, {2.0f * u, 10.0f * u}, Rgba::white(0.85f));
        m_canvas.text(metres >= 1000.0f ? std::to_string(int(metres / 1000.0f)) + " KM" : std::to_string(int(metres)) + " M",
                      {x + len + 10.0f * u, y + 6.0f * u}, 18.0f * u, Rgba::white(0.75f));
    }
    m_canvas.text("DRAG / WASD  MOVE      SCROLL / Q E  ZOOM      RIGHT-CLICK / ENTER  WAYPOINT      BACKSPACE  CLEAR      M / ESC  CLOSE",
                  {l.W * 0.5f, l.H - l.bottom * 0.5f + 7.0f * u}, 18.0f * u, Rgba::white(0.6f), TextAlign::Center);
    if (m_cursor.y > l.top && m_cursor.y < l.H - l.bottom && l.rowAt(m_cursor) < 0) {
        const std::string here = upper(describe(m_world, m_full.toWorld(m_cursor)));
        m_canvas.text(here, {l.W - 28.0f * u, l.H - l.bottom * 0.5f + 7.0f * u}, 18.0f * u, Rgba::white(0.75f), TextAlign::Right);
    }
}

} // namespace sandbox::map
