// The pause map: the screen itself (top bar, filter rail, controls, cards),
// its light palettes, the buildings drawn by their real footprints (flat) or
// standing at their real heights (3D, rising off the map), the fog over the
// land Teo hasn't seen yet, and the county lines. The minimap and the shared
// map drawing live in MapUi.cpp.

#include "map/MapUi.h"
#include "map/MapFog.h"
#include "map/MapStyle.h"
#include "../save/Completion.h"
#include "../save/Stats.h"

#include "../Landmarks.h"

#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::map {

using namespace style;
using redline::Rgba;
using redline::TextAlign;

namespace {

Rgba hex(uint32_t v, float a = 1.0f)
{
    return {float((v >> 16) & 255) / 255.0f, float((v >> 8) & 255) / 255.0f, float(v & 255) / 255.0f, a};
}

Rgba mix(Rgba a, Rgba b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

constexpr float kTilt3d = 0.91f;   // 52 degrees off straight down
constexpr float kMin3dScale = 0.35f; // px per metre (at 1080p) before 3D is offered
constexpr float kFootprintScale = 0.55f;
constexpr float kRiseSeconds = 0.6f;

// The filter rail: each icon switches a group of the map's categories.
struct RailGroup {
    const char* name;
    Glyph glyph;
    std::vector<PlaceCategory> cats;
};
const std::vector<RailGroup>& railGroups()
{
    using C = PlaceCategory;
    static const std::vector<RailGroup> groups = {
        {"YOU", Glyph::Pin, {}},
        {"EVERYTHING", Glyph::Diamond, {}},
        {"MONEY", Glyph::Dollar, {C::Rob}},
        {"ACTIVITIES", Glyph::Flag, {C::Activity, C::Water, C::Dive}},
        {"SIGHTS AND WILDS", Glyph::Peak, {C::Landmark, C::Wild}},
        {"CARS", Glyph::GarageDoor, {C::Garage, C::CarStorage, C::Impound, C::Parking, C::Gas}},
        {"SERVICES", Glyph::Shield, {C::Services}},
        {"SHOPS", Glyph::Bag, {C::Shop}},
        {"FOOD AND DRINK", Glyph::Fork, {C::Food}},
        {"HOMES", Glyph::House, {C::Home}},
    };
    return groups;
}

// The controls, bottom right (clickable as well).
enum Hint { HintRecentre, HintView, HintMarker, HintDestination, HintExit, HintCount };

constexpr int kTabCount = 3;
const char* const kTabs[kTabCount] = {"MAP", "BRIEF", "PROGRESS"};
float tabCentre(int i, float W, float u) { return W * 0.5f + (float(i) - 0.5f * float(kTabCount - 1)) * 170.0f * u; }

// The BRIEF page's filters (index = MapUi::m_briefFilter).
const char* const kBriefFilters[4] = {"All", "Dialogue", "Help text", "Objective text"};

std::string clockText(float hour)
{
    if (hour < 0.0f)
        return "";
    const int mins = int(std::fmod(hour, 24.0f) * 60.0f);
    int h = mins / 60;
    const int m = mins % 60;
    const bool pm = h >= 12;
    h %= 12;
    if (h == 0)
        h = 12;
    char t[24];
    std::snprintf(t, sizeof t, "%d:%02d %s", h, m, pm ? "pm" : "am");
    return t;
}

std::string titleCase(const std::string& s)
{
    std::string out = s;
    bool start = true;
    for (char& c : out) {
        if (c == ' ' || c == '-' || c == '\'') {
            start = c != '\'';
            continue;
        }
        if (start && c >= 'a' && c <= 'z')
            c = char(c - 32);
        else if (!start && c >= 'A' && c <= 'Z')
            c = char(c + 32);
        start = false;
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------- palettes

MapPalette MapPalette::dark()
{
    MapPalette p;
    p.water = {0.063f, 0.157f, 0.255f, 1.0f};
    p.waterNear = p.water;
    p.land = {0.133f, 0.149f, 0.161f, 1.0f};
    p.forest = {0.118f, 0.180f, 0.137f, 1.0f};
    p.hills = Rgba::white();
    p.urban = {0.165f, 0.188f, 0.212f, 1.0f};
    p.block = p.urban;
    p.park = {0.122f, 0.231f, 0.157f, 1.0f};
    p.landmark = {0.215f, 0.200f, 0.255f, 1.0f};
    p.sand = {0.20f, 0.20f, 0.17f, 1.0f};
    p.street = {0.345f, 0.380f, 0.416f, 1.0f};
    p.streetNear = {0.420f, 0.455f, 0.490f, 1.0f};
    p.arterial = {0.560f, 0.540f, 0.470f, 1.0f};
    p.country = {0.470f, 0.445f, 0.380f, 1.0f};
    p.casing = {0.06f, 0.07f, 0.08f, 1.0f};
    p.expressway = {0.949f, 0.722f, 0.294f, 1.0f};
    p.tollway = {0.906f, 0.533f, 0.290f, 1.0f};
    p.parkway = {0.498f, 0.812f, 0.561f, 1.0f};
    p.highway = {0.914f, 0.886f, 0.812f, 1.0f};
    p.building = {0.30f, 0.33f, 0.38f, 1.0f};
    p.buildingEdge = {0.22f, 0.24f, 0.28f, 1.0f};
    p.roof = {0.50f, 0.53f, 0.58f, 1.0f};
    p.wallLit = {0.42f, 0.45f, 0.50f, 1.0f};
    p.wallDark = {0.24f, 0.26f, 0.30f, 1.0f};
    p.fog = hex(0x23284a);
    p.county = Rgba::white(0.8f);
    p.label = Rgba::white(0.95f);
    p.labelEdge = Rgba::black(0.8f);
    p.waterLabel = {0.55f, 0.72f, 0.86f, 0.8f};
    return p;
}

MapPalette MapPalette::of(MapTheme t)
{
    MapPalette p;
    switch (t) {
    case MapTheme::Day:
    default:
        // A light street map: lilac-grey city, white roads, teal water, green
        // country, blue-grey buildings (the look vvslov picked).
        p.water = hex(0x3d9cbd);
        p.waterNear = hex(0x56b2cf);
        p.land = hex(0x9fbe9f);
        p.forest = hex(0x7fa88a);
        p.hills = hex(0x2f4a38);
        p.urban = hex(0xd3d4dc);
        p.block = hex(0xc5c7d0);
        p.park = hex(0x67a57b);
        p.landmark = hex(0xcfcad6);
        p.sand = hex(0xe6d6a2);
        p.street = hex(0xf2f3f7);
        p.streetNear = hex(0xfafbfd);
        p.arterial = hex(0xffffff);
        p.country = hex(0xf4f4f0);
        p.casing = hex(0xa9adb8, 0.85f);
        p.expressway = hex(0xf1e5bf);
        p.tollway = hex(0xefdcb4);
        p.parkway = hex(0xe9efd9);
        p.highway = hex(0xfbf8ee);
        p.building = hex(0x8fa3c3);
        p.buildingEdge = hex(0x7183a6);
        p.roof = hex(0xaebdd7);
        p.wallLit = hex(0x8d9fc2);
        p.wallDark = hex(0x5d6d93);
        p.fog = hex(0x23284a);
        p.county = Rgba::white(0.9f);
        p.label = Rgba::white();
        p.labelEdge = hex(0x1c2030, 0.85f);
        p.waterLabel = hex(0xe8f6ff, 0.9f);
        break;
    case MapTheme::Pale:
        // Washed out, like the map seen in a bright noon.
        p.water = hex(0xb8cfdc);
        p.waterNear = hex(0xc9dbe6);
        p.land = hex(0xb4c4b6);
        p.forest = hex(0xa3b8a6);
        p.hills = hex(0x3a4a40);
        p.urban = hex(0xdcdde2);
        p.block = hex(0xd0d1d8);
        p.park = hex(0x9fbea6);
        p.landmark = hex(0xd8d4dc);
        p.sand = hex(0xf2d3c6);
        p.street = hex(0xf6f6f8);
        p.streetNear = hex(0xfcfcfd);
        p.arterial = hex(0xffffff);
        p.country = hex(0xf6f6f2);
        p.casing = hex(0xb6bac2, 0.8f);
        p.expressway = hex(0xf6e9e4);
        p.tollway = hex(0xf3e2dc);
        p.parkway = hex(0xecf1e6);
        p.highway = hex(0xfdfaf4);
        p.building = hex(0xa9b4c8);
        p.buildingEdge = hex(0x8f9ab0);
        p.roof = hex(0xc1cad9);
        p.wallLit = hex(0xa6b1c6);
        p.wallDark = hex(0x7b879f);
        p.fog = hex(0x2a2f4f);
        p.county = Rgba::white(0.9f);
        p.label = Rgba::white();
        p.labelEdge = hex(0x2a2f40, 0.8f);
        p.waterLabel = hex(0x6d8ea6, 0.95f);
        break;
    case MapTheme::Night:
        // Deep violet, lighter violet roads.
        p.water = hex(0x4a3cc0);
        p.waterNear = hex(0x5a4bd0);
        p.land = hex(0x3a3088);
        p.forest = hex(0x352c7e);
        p.hills = hex(0x0d0a30);
        p.urban = hex(0x3b2f8f);
        p.block = hex(0x433699);
        p.park = hex(0x3b3a92);
        p.landmark = hex(0x45389c);
        p.sand = hex(0x5d4fae);
        p.street = hex(0x6a5dd2);
        p.streetNear = hex(0x7568dc);
        p.arterial = hex(0x8476e6);
        p.country = hex(0x7064d8);
        p.casing = hex(0x2c2370, 0.9f);
        p.expressway = hex(0x9a8cf2);
        p.tollway = hex(0x9386ee);
        p.parkway = hex(0x8a80e4);
        p.highway = hex(0x8a7ee8);
        p.building = hex(0x5246b8);
        p.buildingEdge = hex(0x3c3196);
        p.roof = hex(0x6457c8);
        p.wallLit = hex(0x5143b4);
        p.wallDark = hex(0x30267e);
        p.fog = hex(0x120f2e);
        p.county = Rgba::white(0.75f);
        p.label = Rgba::white();
        p.labelEdge = hex(0x120f2e, 0.85f);
        p.waterLabel = hex(0xb9b0ff, 0.9f);
        break;
    }
    return p;
}

// ---------------------------------------------------------------- layout

struct MapUi::Layout {
    float u = 1.0f, W = 0.0f, H = 0.0f;
    float top = 92.0f;      // the top bar
    glm::vec2 rail{0.0f};   // the filter rail's top left
    float railW = 74.0f, railItem = 52.0f;
    int railCount = 0;
    glm::vec2 card{0.0f};
    float cardW = 400.0f;
    glm::vec2 hints{0.0f};  // the controls: right edge, first row's baseline
    float hintGap = 50.0f;

    explicit Layout(glm::ivec2 s)
    {
        W = float(s.x);
        H = float(s.y);
        u = std::max(H / 1080.0f, 0.5f);
        top = 92.0f * u;
        railW = 74.0f * u;
        railItem = 54.0f * u;
        railCount = int(railGroups().size());
        rail = {20.0f * u, top + 20.0f * u};
        cardW = 400.0f * u;
        card = {W - 34.0f * u - cardW, top + 118.0f * u};
        hintGap = 52.0f * u;
        hints = {W - 34.0f * u, H - 36.0f * u - hintGap * float(HintCount - 1)};
    }
    int railAt(glm::vec2 c) const
    {
        if (c.x < rail.x || c.x > rail.x + railW || c.y < rail.y + 8.0f * u)
            return -1;
        const int i = int((c.y - rail.y - 8.0f * u) / railItem);
        return i >= 0 && i < railCount ? i : -1;
    }
    // Which hint row (by its text's span) is at a point.
    int hintAt(glm::vec2 c) const
    {
        if (c.x < W - 340.0f * u || c.x > W)
            return -1;
        for (int i = 0; i < HintCount; ++i) {
            const float y = hints.y + hintGap * float(i);
            if (c.y > y - 30.0f * u && c.y < y + 10.0f * u)
                return i;
        }
        return -1;
    }
    bool overPanel(glm::vec2 c) const { return c.y < top || railAt(c) >= 0 || hintAt(c) >= 0; }
};

// ---------------------------------------------------------------- landmarks

MapUi::~MapUi() = default;

const MapUi::LandmarkShape* MapUi::landmarkShape(size_t i)
{
    if (m_landmarkShapes.size() != m_world.landmarks().size())
        m_landmarkShapes.resize(m_world.landmarks().size());
    if (i >= m_landmarkShapes.size())
        return nullptr;
    if (m_landmarkShapes[i])
        return m_landmarkShapes[i].get();
    auto shape = std::make_unique<LandmarkShape>();
    const LandmarkPlacement& site = m_world.landmarks()[i];
    if (site.id != LandmarkId::None) {
        redline::MeshBuilder mb;
        buildLandmark(mb, m_world, site, true);
        const redline::MeshData& d = mb.data();
        const float ground = m_world.groundHeight(site.centre);
        for (size_t t = 0; t + 2 < d.indices.size(); t += 3) {
            const redline::Vertex& va = d.vertices[d.indices[t]];
            const redline::Vertex& vb = d.vertices[d.indices[t + 1]];
            const redline::Vertex& vc = d.vertices[d.indices[t + 2]];
            const glm::vec3 a = va.position, b = vb.position, c = vc.position;
            const glm::vec3 cr = glm::cross(b - a, c - a);
            const float area2 = glm::length(cr);
            if (area2 < 1.0f) // under half a square metre: too small to see on the map
                continue;
            const glm::vec3 n = cr / area2;
            if (n.y < -0.3f)
                continue; // undersides
            LandmarkShape::Tri tri;
            tri.a = {a.x, a.y - ground, a.z};
            tri.b = {b.x, b.y - ground, b.z};
            tri.c = {c.x, c.y - ground, c.z};
            tri.n = n;
            const glm::vec3 col = (va.color + vb.color + vc.color) / 3.0f;
            tri.colour = {col.r, col.g, col.b, 1.0f};
            tri.area = area2 * 0.5f;
            shape->tris.push_back(tri);
        }
        // Keep it light enough to draw every frame: the biggest pieces first.
        if (shape->tris.size() > 7000) {
            std::nth_element(shape->tris.begin(), shape->tris.begin() + 7000, shape->tris.end(),
                             [](const LandmarkShape::Tri& x, const LandmarkShape::Tri& y) { return x.area > y.area; });
            shape->tris.resize(7000);
        }
        for (const LandmarkShape::Tri& t : shape->tris)
            for (const glm::vec3& p : {t.a, t.b, t.c}) {
                shape->min = glm::min(shape->min, glm::vec2(p.x, p.z));
                shape->max = glm::max(shape->max, glm::vec2(p.x, p.z));
                shape->top = std::max(shape->top, p.y);
            }
    }
    m_landmarkShapes[i] = std::move(shape);
    return m_landmarkShapes[i].get();
}

// ---------------------------------------------------------------- update

void MapUi::updateFog(const MapLive& live)
{
    const float r = live.revealRadius > 0.0f ? live.revealRadius
                                              : live.driving ? MapFog::kVehicleRadius : MapFog::kFootRadius;
    if (!m_fog->started())
        m_fog->reveal(live.player, 900.0f); // a new game: Teo knows his own neighbourhood
    m_fog->reveal(live.player, r);
}

void MapUi::set3d(bool on)
{
    if (on == m_want3d)
        return;
    m_want3d = on;
    if (on) {
        m_blockSeen.clear(); // every building rises again, out from the middle
        m_riseFrom = m_full.centre;
        m_mapClock = std::max(m_mapClock, 1.0f);
    }
}

void MapUi::settle()
{
    m_tilt = m_want3d ? kTilt3d : 0.0f;
    m_yaw = m_yawTarget;
    m_mapClock += 10.0f;
}

float MapUi::riseAt(int64_t block, glm::vec2 centre)
{
    auto it = m_blockSeen.find(block);
    if (it == m_blockSeen.end()) {
        const float delay = std::clamp(glm::distance(centre, m_riseFrom) / 2200.0f, 0.0f, 0.45f);
        it = m_blockSeen.emplace(block, m_mapClock + delay).first;
    }
    const float t = std::clamp((m_mapClock - it->second) / kRiseSeconds, 0.0f, 1.0f);
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); // ease out
}

void MapUi::updateFullMap(const World& world, const MapLive& live, const MapInput& in, glm::ivec2 screen, float dt)
{
    const Layout l(screen);
    m_mapClock += dt;
    const float minScale = std::min(l.W, l.H - l.top) / (world.sizeMetres() * 0.95f);
    const float maxScale = 8.0f * l.u;
    m_full.screenCentre = {l.W * 0.5f, l.H * 0.5f + l.top * 0.25f};
    m_full.clipMin = {0.0f, 0.0f};
    m_full.clipMax = {l.W, l.H};
    m_full.clip = false;
    if (m_full.scale <= 0.0f) {
        m_full.scale = 0.55f * l.u;
        m_targetScale = m_full.scale;
        if (m_open3d && !m_want3d)
            set3d(true);
    }
    m_cursor = in.cursor;
    const bool can3d = m_targetScale >= kMin3dScale * l.u;

    // The rail and the hints under the cursor.
    m_railHover = l.railAt(m_cursor);
    m_hintHover = l.hintAt(m_cursor);

    const bool pressed = in.leftDown && !m_wasLeftDown;
    const bool released = !in.leftDown && m_wasLeftDown;
    m_wasLeftDown = in.leftDown;
    if (updateTabs(l, in, pressed) || m_tab != 0) {
        m_dragging = false;
        m_wasRightDown = in.rightDown;
        return; // BRIEF: the map waits underneath
    }
    (void)released;
    const bool overCard = m_selected >= 0 && m_cursor.x > l.card.x && m_cursor.y > l.card.y && m_cursor.y < l.hints.y - 40.0f * l.u;
    bool recentre = in.recentreKey, toggle3d = in.view3dKey, marker = in.markerKey, destination = in.waypointKey;
    if (pressed) {
        if (m_railHover >= 0) {
            const RailGroup& g = railGroups()[size_t(m_railHover)];
            if (m_railHover == 0) {
                recentre = true;
            } else if (m_railHover == 1) {
                const bool anyOn = std::any_of(m_filter.begin(), m_filter.end(), [](bool b) { return b; });
                m_filter.fill(!anyOn);
                m_minTier = 1;
            } else {
                bool anyOn = false;
                for (PlaceCategory c : g.cats)
                    anyOn = anyOn || m_filter[size_t(c)];
                for (PlaceCategory c : g.cats)
                    m_filter[size_t(c)] = !anyOn;
            }
            m_railEdit = m_railHover;
        } else if (m_hintHover >= 0) {
            switch (m_hintHover) {
            case HintRecentre: recentre = true; break;
            case HintView: toggle3d = true; break;
            case HintMarker: marker = true; break;
            case HintDestination: destination = true; break;
            default: close(); return;
            }
        } else if (m_cursor.y > l.top && !overCard) {
            m_dragging = true;
            m_dragFrom = m_pressAt = m_cursor;
        }
    }
    if (m_dragging) {
        // Drag: the ground under the cursor stays under it (tilted too).
        const glm::vec2 was = m_full.toWorld(m_dragFrom), now = m_full.toWorld(m_cursor);
        m_full.centre += was - now;
        m_dragFrom = m_cursor;
        if (released) {
            m_dragging = false;
            if (glm::distance(m_cursor, m_pressAt) < 5.0f * l.u)
                m_selected = m_hover; // a click: pick the icon (or nothing)
        }
    }

    // 3D: right-drag turns the view; a right-click without a drag still sets the destination.
    const bool rightPressed = in.rightDown && !m_wasRightDown;
    const bool rightReleased = !in.rightDown && m_wasRightDown;
    m_wasRightDown = in.rightDown;
    bool rightClick = in.rightPressed && !m_want3d;
    if (m_want3d) {
        if (rightPressed) {
            m_turning = true;
            m_turnFrom = m_rightPressAt = m_cursor;
        }
        if (m_turning && in.rightDown) {
            m_yawTarget += (m_cursor.x - m_turnFrom.x) * 0.006f;
            m_turnFrom = m_cursor;
        }
        if (rightReleased && m_turning) {
            m_turning = false;
            rightClick = glm::distance(m_cursor, m_rightPressAt) < 5.0f * l.u;
        }
    }

    // Zoom: the wheel zooms about the cursor, Q / E about the middle; eased, never sluggish.
    if (in.scroll != 0.0f)
        m_targetScale = std::clamp(m_targetScale * std::pow(1.3f, in.scroll), minScale, maxScale);
    if (in.zoom != 0.0f)
        m_targetScale = std::clamp(m_targetScale * std::exp(in.zoom * 2.2f * dt), minScale, maxScale);
    m_targetScale = std::clamp(m_targetScale, minScale, maxScale);
    if (std::abs(std::log(m_targetScale / m_full.scale)) > 1e-4f) {
        const glm::vec2 anchor = in.zoom != 0.0f || m_full.perspective() ? m_full.screenCentre : m_cursor;
        const glm::vec2 w = m_full.toWorld(anchor);
        const float k = 1.0f - std::exp(-12.0f * dt);
        m_full.scale *= std::pow(m_targetScale / m_full.scale, k);
        if (std::abs(std::log(m_targetScale / m_full.scale)) < 2e-3f)
            m_full.scale = m_targetScale;
        m_full.distance = 0.0f; // (anchor maths on the flat view; the tilt is put back below)
        m_full.centre = w - glm::vec2(m_full.toWorld(anchor) - m_full.centre);
    }
    // Keys pan at a steady speed on screen (along the turned view).
    if (in.pan != glm::vec2(0.0f)) {
        const glm::vec2 move = m_full.right() * in.pan.x - m_full.up * in.pan.y;
        m_full.centre += move * (720.0f * l.u / m_full.scale) * dt;
    }
    m_full.centre = glm::clamp(m_full.centre, m_geometry->worldMin(), m_geometry->worldMax());

    if (recentre) {
        m_full.centre = live.player;
        m_riseFrom = live.player;
    }
    if (toggle3d && (can3d || m_want3d))
        set3d(!m_want3d);
    // Zoomed right out, the view lies back down by itself.
    if (m_want3d && !can3d)
        set3d(false);

    // The tilt and the turn ease in; flat again, north comes back up.
    if (!m_want3d)
        m_yawTarget = std::round(m_yawTarget / 6.2831853f) * 6.2831853f;
    m_tilt += ((m_want3d ? kTilt3d : 0.0f) - m_tilt) * (1.0f - std::exp(-9.0f * dt));
    if (std::abs(m_tilt - (m_want3d ? kTilt3d : 0.0f)) < 1e-3f)
        m_tilt = m_want3d ? kTilt3d : 0.0f;
    m_yaw += (m_yawTarget - m_yaw) * (1.0f - std::exp(-12.0f * dt));
    if (!m_want3d && std::abs(m_yaw - m_yawTarget) < 1e-3f)
        m_yaw = m_yawTarget = 0.0f;
    m_full.up = {std::sin(m_yaw), -std::cos(m_yaw)};
    m_full.tilt = m_tilt;
    m_full.distance = m_tilt > 1e-3f ? 1.3f * l.H / m_full.scale : 0.0f;

    // Markers: X drops one at the cursor (or lifts the one under it).
    if (marker) {
        if (m_hoverMarker >= 0) {
            m_markers.erase(m_markers.begin() + m_hoverMarker);
            m_hoverMarker = -1;
        } else if (!l.overPanel(m_cursor)) {
            m_markers.push_back(m_full.toWorld(m_cursor));
            if (m_markers.size() > 12)
                m_markers.erase(m_markers.begin());
        }
    }

    // Destination (the GPS waypoint).
    if (rightClick || destination) {
        if (m_hoverWaypoint && rightClick) {
            clearWaypoint();
        } else if (m_hover >= 0) {
            setWaypoint(m_places->all()[size_t(m_hover)].position);
            m_selected = m_hover;
        } else if (m_hoverMarker >= 0) {
            setWaypoint(m_markers[size_t(m_hoverMarker)]);
        } else if (destination && m_selected >= 0) {
            setWaypoint(m_places->all()[size_t(m_selected)].position);
        } else if (!l.overPanel(m_cursor)) {
            setWaypoint(m_full.toWorld(m_cursor));
        }
    }
    if (in.clearKey)
        clearWaypoint();
}

// ---------------------------------------------------------------- drawing

void MapUi::drawMapBuildings(MapPainter& p, const MapPalette& pal, bool standing)
{
    const MapView& v = p.view();
    const float u = std::max(v.clipMax.y / 1080.0f, 0.5f);
    glm::vec2 mn, mx;
    v.worldBounds(mn, mx);
    mn -= glm::vec2(60.0f);
    mx += glm::vec2(60.0f);
    if (m_blockBuildings.size() > 9000)
        m_blockBuildings.clear();
    const bool fogOn = m_fogShown;
    // Zooming in lifts the skyline (and the rise when 3D opens, block by block).
    const float zoomLift = 0.3f + 0.7f * smooth(kMin3dScale * u, 1.1f * u, v.scale);

    struct Item {
        const BuildingBox* box;
        int landmark;   // or a landmark's index (box null)
        float order;    // far to near
        float lift;
    };
    static std::vector<Item> items;
    items.clear();
    const glm::vec3 eye = v.eye();
    auto depthOf = [&](glm::vec2 c) { return standing ? -glm::distance(glm::vec2(eye.x, eye.z), c) : 0.0f; };

    const int n = m_world.blocksPerSide();
    const int bx0 = std::max(m_world.blockX(mn.x), 0), bx1 = std::min(m_world.blockX(mx.x), n - 1);
    const int bz0 = std::max(m_world.blockZ(mn.y), 0), bz1 = std::min(m_world.blockZ(mx.y), n - 1);
    static std::vector<BuildingBox> placeBoxes;
    placeBoxes.clear();
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (!m_world.isUrban(bx, bz))
                continue;
            const int64_t key = int64_t(bz) * 65536 + bx;
            auto it = m_blockBuildings.find(key);
            if (it == m_blockBuildings.end()) {
                std::vector<BuildingBox> boxes;
                const BlockPlan plan = m_world.planBlock(bx, bz);
                for (const Lot& lot : plan.lots) {
                    if (lot.place != PlaceId::None && !lot.utility) {
                        // A hand-built place: the game draws its own building; here, its lot.
                        boxes.push_back({{lot.x0 + 1.0f, lot.z0 + 1.0f}, {lot.x1 - 1.0f, lot.z1 - 1.0f}, 0.0f, 9.0f});
                        continue;
                    }
                    buildingShape(lot, plan.density, boxes);
                }
                it = m_blockBuildings.emplace(key, std::move(boxes)).first;
            }
            if (it->second.empty())
                continue;
            const glm::vec2 bc = m_world.blockMin(bx, bz) + glm::vec2(m_world.settings().blockSize * 0.5f);
            if (fogOn && !m_fog->explored(bc))
                continue;
            const float lift = standing ? riseAt(key, bc) * zoomLift : 1.0f;
            if (standing && !v.inFront(bc))
                continue;
            for (const BuildingBox& b : it->second) {
                const glm::vec2 c = (b.min + b.max) * 0.5f;
                items.push_back({&b, -1, depthOf(c) + b.y0 * 0.01f, lift});
            }
        }
    // Landmarks: their own models.
    for (size_t i = 0; i < m_world.landmarks().size(); ++i) {
        const LandmarkPlacement& site = m_world.landmarks()[i];
        if (site.max.x < mn.x || site.min.x > mx.x || site.max.y < mn.y || site.min.y > mx.y)
            continue;
        if (fogOn && !m_fog->explored(site.centre))
            continue;
        if (standing && !v.inFront(site.centre))
            continue;
        const int64_t key = -1 - int64_t(i);
        const float lift = standing ? riseAt(key, site.centre) * zoomLift : 1.0f;
        items.push_back({nullptr, int(i), depthOf((site.min + site.max) * 0.5f), lift});
    }
    if (standing)
        std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.order < b.order; });

    const glm::vec2 lightDir = glm::normalize(glm::vec2(-0.55f, -0.83f)); // from the north west (world)
    const glm::vec3 light3 = glm::normalize(glm::vec3(-0.45f, 0.75f, -0.5f));

    if (!standing) {
        // Footprints: an edge first under every building, then the fills (so
        // a building's tiers merge into one plan shape with one outline).
        const float edge = std::clamp(v.scale * 0.6f, 0.6f, 1.4f) / v.scale;
        for (int pass = 0; pass < 2; ++pass)
            for (const Item& it : items) {
                if (!it.box)
                    continue;
                const BuildingBox& b = *it.box;
                if ((b.max.x - b.min.x) * v.scale < 0.8f && (b.max.y - b.min.y) * v.scale < 0.8f)
                    continue;
                if (pass == 0) {
                    p.rectWorld(b.min - glm::vec2(edge), b.max + glm::vec2(edge), pal.buildingEdge);
                } else {
                    // Taller buildings a touch lighter: the skyline reads even flat.
                    const float t = std::clamp(b.y1 / 160.0f, 0.0f, 1.0f);
                    p.rectWorld(b.min, b.max, mix(pal.building, pal.roof, 0.15f + 0.6f * t));
                }
            }
        for (const Item& it : items) {
            if (it.box)
                continue;
            const LandmarkShape* shape = landmarkShape(size_t(it.landmark));
            if (!shape)
                continue;
            // Roofs and plazas from above, lowest first.
            static std::vector<const LandmarkShape::Tri*> up;
            up.clear();
            for (const LandmarkShape::Tri& t : shape->tris)
                if (t.n.y > 0.35f)
                    up.push_back(&t);
            std::sort(up.begin(), up.end(), [](const LandmarkShape::Tri* a, const LandmarkShape::Tri* b) {
                return a->a.y + a->b.y + a->c.y < b->a.y + b->b.y + b->c.y;
            });
            for (const LandmarkShape::Tri* t : up) {
                const float h = (t->a.y + t->b.y + t->c.y) / 3.0f;
                Rgba col = h < 1.2f ? pal.landmark : mix(pal.building, pal.roof, std::clamp(h / 180.0f, 0.0f, 1.0f) * 0.7f + 0.1f);
                col = mix(col, t->colour, 0.12f);
                const glm::vec2 q[3] = {v.toScreen({t->a.x, t->a.z}), v.toScreen({t->b.x, t->b.z}), v.toScreen({t->c.x, t->c.z})};
                p.convexScreen(q, 3, col);
            }
        }
        return;
    }

    // Standing up: walls facing the eye, then the roof, building by building, far to near.
    const glm::vec2 eye2(eye.x, eye.z);
    // Night: lit windows, floor by floor, once a wall is big enough on screen to hold them.
    const bool night = m_theme == MapTheme::Night;
    int windowBudget = 30000;
    auto windows = [&](MapPainter& pp, const BuildingBox& b, int side, glm::vec2 l0, glm::vec2 l1, glm::vec2 h0, glm::vec2 h1,
                       float height, float width) {
        const float tallPx = glm::length(h0 - l0), widePx = glm::length(l1 - l0);
        const int floors = std::min(int(height / 3.6f), int(tallPx / 8.0f));
        const int cols = std::min(int(width / 4.0f), int(widePx / 9.0f));
        if (floors < 2 || cols < 1 || windowBudget <= 0)
            return;
        const uint32_t seed = uint32_t(int(b.min.x * 7.0f)) * 73856093u ^ uint32_t(int(b.min.y * 7.0f)) * 19349663u ^ uint32_t(side) * 83492791u;
        auto at = [&](float sx, float ty) { return glm::mix(glm::mix(l0, l1, sx), glm::mix(h0, h1, sx), ty); };
        for (int f = 0; f < floors && windowBudget > 0; ++f)
            for (int c = 0; c < cols; ++c) {
                uint32_t h = seed ^ (uint32_t(f) * 2654435761u) ^ (uint32_t(c) * 40503u);
                h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                const float r = float(h & 0xffff) / 65535.0f;
                if (r > 0.38f)
                    continue;
                const float s0 = (float(c) + 0.22f) / float(cols), s1 = (float(c) + 0.78f) / float(cols);
                const float t0 = (float(f) + 0.3f) / float(floors), t1 = (float(f) + 0.72f) / float(floors);
                const glm::vec2 q[4] = {at(s0, t0), at(s1, t0), at(s1, t1), at(s0, t1)};
                const Rgba glow = r < 0.06f ? hex(0x9fe6ff, 0.8f) : hex(0xffcf7a, 0.55f + r);
                pp.convexScreen(q, 4, glow);
                --windowBudget;
            }
    };
    for (const Item& it : items) {
        if (it.box) {
            const BuildingBox& b = *it.box;
            const float y0 = b.y0 * it.lift, y1 = b.y1 * it.lift;
            const glm::vec2 w[4] = {b.min, {b.max.x, b.min.y}, b.max, {b.min.x, b.max.y}};
            glm::vec2 lo[4], hi[4];
            for (int i = 0; i < 4; ++i) {
                lo[i] = v.toScreen(w[i], y0);
                hi[i] = v.toScreen(w[i], y1);
            }
            glm::vec2 smin = glm::min(glm::min(hi[0], hi[1]), glm::min(hi[2], hi[3]));
            glm::vec2 smax = glm::max(glm::max(hi[0], hi[1]), glm::max(hi[2], hi[3]));
            smin = glm::min(smin, glm::min(glm::min(lo[0], lo[1]), glm::min(lo[2], lo[3])));
            smax = glm::max(smax, glm::max(glm::max(lo[0], lo[1]), glm::max(lo[2], lo[3])));
            if (smax.x < v.clipMin.x || smax.y < v.clipMin.y || smin.x > v.clipMax.x || smin.y > v.clipMax.y)
                continue;
            if (smax.x - smin.x < 1.0f && smax.y - smin.y < 1.0f)
                continue;
            const float tall = std::clamp(b.y1 / 160.0f, 0.0f, 1.0f);
            if (y1 - y0 > 0.2f) {
                // Walls (world outward normals: -z, +x, +z, -x for edges 0..3).
                static const glm::vec2 kOut[4] = {{0.0f, -1.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}};
                for (int i = 0; i < 4; ++i) {
                    const int j = (i + 1) % 4;
                    const glm::vec2 mid = (w[i] + w[j]) * 0.5f;
                    if (glm::dot(eye2 - mid, kOut[i]) <= 0.0f)
                        continue;
                    const float lit = 0.5f + 0.5f * glm::dot(kOut[i], -lightDir);
                    Rgba col = mix(pal.wallDark, pal.wallLit, std::clamp(lit, 0.0f, 1.0f));
                    col = mix(col, pal.roof, 0.12f * tall);
                    const glm::vec2 q[4] = {lo[i], lo[j], hi[j], hi[i]};
                    p.convexScreen(q, 4, col);
                    if (night)
                        windows(p, b, i, lo[i], lo[j], hi[i], hi[j], y1 - y0, glm::length(w[j] - w[i]));
                }
            }
            p.convexScreen(hi, 4, mix(pal.roof, Rgba::white(), 0.12f * tall));
            if (v.scale > 0.9f * u)
                for (int i = 0; i < 4; ++i)
                    p.lineScreen(hi[i], hi[(i + 1) % 4], 1.0f, Rgba::white(0.35f));
            continue;
        }
        const LandmarkShape* shape = landmarkShape(size_t(it.landmark));
        if (!shape || shape->tris.empty())
            continue;
        struct T {
            const LandmarkShape::Tri* t;
            float d;
        };
        static std::vector<T> order;
        order.clear();
        for (const LandmarkShape::Tri& t : shape->tris) {
            const glm::vec3 c = (t.a + t.b + t.c) / 3.0f;
            const glm::vec3 toEye = glm::vec3(eye.x, eye.y, eye.z) - glm::vec3(c.x, c.y * it.lift, c.z);
            if (glm::dot(t.n, toEye) < 0.0f && t.n.y < 0.95f)
                continue; // facing away
            order.push_back({&t, -glm::length(toEye)});
        }
        std::sort(order.begin(), order.end(), [](const T& a, const T& b) { return a.d < b.d; });
        for (const T& o : order) {
            const LandmarkShape::Tri& t = *o.t;
            const float lit = std::clamp(0.45f + 0.55f * glm::dot(t.n, light3), 0.0f, 1.0f);
            const float h = (t.a.y + t.b.y + t.c.y) / 3.0f;
            Rgba col = t.n.y > 0.6f ? (h < 1.2f ? pal.landmark : pal.roof) : mix(pal.wallDark, pal.wallLit, lit);
            col = mix(col, t.colour, 0.18f);
            const glm::vec2 q[3] = {v.toScreen({t.a.x, t.a.z}, t.a.y * it.lift), v.toScreen({t.b.x, t.b.z}, t.b.y * it.lift),
                                    v.toScreen({t.c.x, t.c.z}, t.c.y * it.lift)};
            p.convexScreen(q, 3, col);
        }
    }
}

void MapUi::drawFog(MapPainter& p, const MapPalette& pal)
{
    if (!m_fogShown)
        return;
    const MapView& v = p.view();
    // Cells about 9 px across: soft edges at every zoom, the coast followed closely.
    int level = int(std::round(std::log2(std::max(9.0f / (MapFog::kCell * v.scale), 1.0f))));
    level = std::clamp(level, 0, m_fog->levels() > 0 ? m_fog->levels() - 1 : 10);
    float cell = m_fog->cellSize(level);
    glm::vec2 mn, mx;
    v.worldBounds(mn, mx);
    // Beyond the island too: the dark goes on past its edge.
    const glm::vec2 o = m_fog->origin();
    int i0 = int(std::floor((mn.x - o.x) / cell)) - 1, i1 = int(std::ceil((mx.x - o.x) / cell)) + 1;
    int j0 = int(std::floor((mn.y - o.y) / cell)) - 1, j1 = int(std::ceil((mx.y - o.y) / cell)) + 1;
    while ((i1 - i0) * (j1 - j0) > 60000 && level + 1 < m_fog->levels()) {
        ++level;
        cell *= 2.0f;
        i0 = i0 / 2 - 1;
        i1 = i1 / 2 + 1;
        j0 = j0 / 2 - 1;
        j1 = j1 / 2 + 1;
    }
    // Corner values: the average of the four cells round each grid point.
    const int w = i1 - i0 + 1, h = j1 - j0 + 1;
    static std::vector<float> corner;
    corner.assign(size_t(w) * size_t(h), 0.0f);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const glm::vec2 at = o + glm::vec2(float(i0 + i), float(j0 + j)) * cell;
            float c = 0.0f;
            for (int k = 0; k < 4; ++k)
                c += m_fog->coverage(at + glm::vec2(k & 1 ? 0.5f : -0.5f, k & 2 ? 0.5f : -0.5f) * cell, level);
            // Only the land is hidden: the sea round it shows the island's shape.
            const float a = (1.0f - smooth(0.0f, 0.7f, c * 0.25f)) * smooth(0.05f, 0.6f, m_geometry->landAt(at));
            corner[size_t(j) * size_t(w) + size_t(i)] = a;
        }
    redline::OverlayCanvas& k = p.canvas();
    for (int j = 0; j + 1 < h; ++j)
        for (int i = 0; i + 1 < w; ++i) {
            const float a0 = corner[size_t(j) * size_t(w) + size_t(i)], a1 = corner[size_t(j) * size_t(w) + size_t(i + 1)];
            const float a2 = corner[size_t(j + 1) * size_t(w) + size_t(i + 1)], a3 = corner[size_t(j + 1) * size_t(w) + size_t(i)];
            if (a0 + a1 + a2 + a3 <= 0.0f)
                continue;
            const glm::vec2 p0 = o + glm::vec2(float(i0 + i), float(j0 + j)) * cell;
            if (!v.inFront(p0) || !v.inFront(p0 + glm::vec2(cell)) || !v.inFront(p0 + glm::vec2(cell, 0.0f)) ||
                !v.inFront(p0 + glm::vec2(0.0f, cell)))
                continue;
            const glm::vec2 s0 = v.toScreen(p0), s1 = v.toScreen(p0 + glm::vec2(cell, 0.0f));
            const glm::vec2 s2 = v.toScreen(p0 + glm::vec2(cell)), s3 = v.toScreen(p0 + glm::vec2(0.0f, cell));
            k.quad(s0, s1, s2, s3, pal.fog.withAlpha(a0), pal.fog.withAlpha(a1), pal.fog.withAlpha(a2), pal.fog.withAlpha(a3));
        }
}

void MapUi::drawCounties(MapPainter& p, const MapPalette& pal)
{
    const MapView& v = p.view();
    glm::vec2 mn, mx;
    v.worldBounds(mn, mx);
    const float u = std::max(v.clipMax.y / 1080.0f, 0.5f);
    // Thin at street level, clear when zoomed out.
    const float w = (v.scale > 0.8f * u ? 1.6f : 2.2f) * u;
    const Rgba col = pal.county.withAlpha(v.scale > 1.2f * u ? 0.55f : 1.0f);
    for (const MapGeometry::CountyLines& c : m_geometry->counties()) {
        if (c.max.x < mn.x || c.min.x > mx.x || c.max.y < mn.y || c.min.y > mx.y)
            continue;
        for (size_t i = 0; i + 1 < c.segments.size(); i += 2) {
            const glm::vec2 a = c.segments[i], b = c.segments[i + 1];
            if (std::max(a.x, b.x) < mn.x || std::min(a.x, b.x) > mx.x || std::max(a.y, b.y) < mn.y || std::min(a.y, b.y) > mx.y)
                continue;
            p.lineWorld(a, b, w, col);
        }
    }
}

void MapUi::drawMapLabels(MapPainter& p, const MapPalette& pal)
{
    const MapView& v = p.view();
    const float s = v.scale;
    const float u = std::max(v.clipMax.y / 1080.0f, 0.5f);
    std::vector<glm::vec4>& boxes = m_labelBoxes;
    boxes.clear();
    const int body = m_bodyFont;
    // One name: kept off the others (most important placed first).
    auto place = [&](const std::string& text, glm::vec2 at, float size, Rgba col, float tracking, int font, bool edge) {
        m_canvas.setFont(font);
        const float w = m_canvas.textWidth(text, size) + tracking * float(text.size());
        const float h = m_canvas.capHeight(size);
        const glm::vec4 box(at.x - w * 0.5f - 6.0f, at.y - h - 4.0f, at.x + w * 0.5f + 6.0f, at.y + 4.0f);
        for (const glm::vec4& b : boxes)
            if (box.x < b.z && box.z > b.x && box.y < b.w && box.w > b.y) {
                m_canvas.setFont(0);
                return;
            }
        boxes.push_back(box);
        float x = at.x - w * 0.5f;
        if (tracking <= 0.0f) {
            if (edge)
                for (int k = 0; k < 8; ++k) {
                    const float a = float(k) * 0.785f;
                    m_canvas.text(text, {at.x + std::cos(a) * 1.6f * u, at.y + std::sin(a) * 1.6f * u}, size, pal.labelEdge,
                                  TextAlign::Center);
                }
            m_canvas.text(text, at, size, col, TextAlign::Center);
        } else {
            for (char ch : text) {
                const std::string one(1, ch);
                if (edge)
                    m_canvas.text(one, {x + 1.5f * u, at.y + 1.5f * u}, size, pal.labelEdge);
                m_canvas.text(one, {x, at.y}, size, col);
                x += m_canvas.textWidth(one, size) + tracking;
            }
        }
        m_canvas.setFont(0);
    };

    // The state's own name, spaced wide, at the top zoom.
    if (s < 0.075f * u) {
        // Over the sea just north of the land (kept under the top bar).
        const glm::vec2 lmin = m_geometry->landMin(), lmax = m_geometry->landMax();
        glm::vec2 at = v.toScreen({(lmin.x + lmax.x) * 0.5f, lmin.y});
        at.y = std::max(at.y - 24.0f * u, v.clipMin.y + 160.0f * u);
        place("KASKAW", at, 64.0f * u, Rgba::white(0.95f), 26.0f * u, body, false);
    }
    for (int rank = 0; rank <= 4; ++rank)
        for (const MapLabel& l : m_geometry->labels()) {
            if (l.rank != rank)
                continue;
            const bool isCity = rank == 1 && l.text == "Shy Town";
            bool show = false;
            float size = 18.0f * u;
            Rgba col = pal.label;
            float tracking = 0.0f;
            int font = body;
            bool edge = true;
            std::string text = l.text;
            switch (rank) {
            case 0: // counties: big grey capitals, from the state view to the district view
                show = s < 0.3f * u;
                size = (s < 0.1f * u ? 50.0f : 40.0f) * u;
                col = s < 0.1f * u ? Rgba{0.82f, 0.84f, 0.90f, 0.9f} : Rgba::white(0.92f);
                font = 0;
                text = upper(text);
                break;
            case 1: // the city and the towns
                show = isCity ? s > 0.05f * u && s < 0.35f * u : s > 0.07f * u && s < 1.2f * u;
                size = (isCity ? 40.0f : 30.0f) * u;
                break;
            case 2: // Shy Town's districts
                show = s > 0.22f * u && s < 2.2f * u;
                size = 24.0f * u;
                break;
            case 3: // the lake, the mountains
                show = s < 0.4f * u;
                size = 22.0f * u;
                col = pal.waterLabel;
                edge = false;
                break;
            default: // mountain lakes
                show = s > 0.3f * u;
                size = 18.0f * u;
                col = pal.waterLabel;
                edge = false;
                break;
            }
            if (!show)
                continue;
            if (!v.inFront(l.position))
                continue;
            const glm::vec2 at = v.toScreen(l.position);
            if (!v.inside(at, -20.0f))
                continue;
            if (m_fogShown && rank >= 1 && !m_fog->explored(l.position))
                continue; // names of places Teo hasn't found stay hidden
            place(text, at, size, col, tracking, font, edge);
        }
}

void MapUi::drawCursorRing(glm::vec2 c, float u)
{
    const float r = 19.0f * u, w = 3.0f * u;
    for (int i = 0; i < 4; ++i) {
        const float a0 = float(i) * 1.5708f + 0.30f, a1 = a0 + 0.97f;
        m_canvas.arc(c, r - w * 0.5f - 1.2f * u, r + w * 0.5f + 1.2f * u, a0 - 0.04f, a1 + 0.04f, Rgba::black(0.25f), 12);
        m_canvas.arc(c, r - w * 0.5f, r + w * 0.5f, a0, a1, Rgba::white(0.95f), 12);
    }
}

void MapUi::drawMarkerPin(glm::vec2 c, float size, Rgba col)
{
    const glm::vec2 head = c - glm::vec2(0.0f, size * 1.25f);
    const float r = size * 0.62f;
    m_canvas.triangle({c.x - r * 0.62f, head.y + r * 0.55f}, {c.x + r * 0.62f, head.y + r * 0.55f}, c, col);
    m_canvas.disc(head, r + 1.6f, Rgba::white(0.95f));
    m_canvas.disc(head, r, col);
    m_canvas.disc(head, r * 0.34f, Rgba::white(0.95f));
}

void MapUi::drawFullMap(glm::ivec2 screen, const MapLive& live)
{
    const Layout l(screen);
    const float u = l.u;
    const MapPalette pal = MapPalette::of(m_theme);
    const float s = m_full.scale / u;
    const bool standing = m_tilt > 0.02f;

    MapPainter p(m_canvas, m_full);
    drawTerrain(p, true, pal);
    if (!standing && s >= kFootprintScale)
        drawMapBuildings(p, pal, false);
    drawFog(p, pal);
    drawCounties(p, pal);
    if (m_tab != 0) {
        m_hover = m_hoverMarker = -1;
        m_hoverWaypoint = false;
        if (m_tab == 1)
            drawBrief(l);
        else
            drawProgress(l);
        drawFrame(l, live);
        return;
    }
    drawWanted(p, live);
    if (standing)
        drawMapBuildings(p, pal, true);
    drawRoute(p, 5.0f * u);
    drawMapLabels(p, pal);
    const float r = (8.0f + 4.0f * smooth(0.06f, 0.6f, s)) * u;
    const bool overPanel = l.overPanel(m_cursor);
    m_hover = drawPlaces(p, r, m_cursor, !overPanel && !m_dragging, m_selected, s * 0.7f); // (a calmer map than the old one)
    drawBlips(p, live, r * 1.2f, false, {}, {});

    // Markers, the destination, you.
    m_hoverMarker = -1;
    for (size_t i = 0; i < m_markers.size(); ++i) {
        const glm::vec2 c = m_full.toScreen(m_markers[i]);
        drawMarkerPin(c, 14.0f * u, Rgba{0.62f, 0.36f, 0.95f, 1.0f});
        if (m_hover < 0 && glm::distance(m_cursor, c - glm::vec2(0.0f, 17.0f * u)) < 16.0f * u)
            m_hoverMarker = int(i);
    }
    m_hoverWaypoint = false;
    if (m_hasWaypoint) {
        const glm::vec2 w = m_full.toScreen(m_waypoint);
        drawWaypointPin(w, 14.0f * u);
        m_hoverWaypoint = m_hover < 0 && glm::distance(m_cursor, w - glm::vec2(0.0f, 14.0f * u)) < 16.0f * u;
    }
    const glm::vec2 me = m_full.toScreen(live.player);
    m_canvas.disc(me, 22.0f * u, Rgba::white(0.22f));
    m_canvas.ring(me, 22.0f * u, 2.0f * u, Rgba::white(0.7f));
    drawPlayer(me, m_full.toScreen(live.player + live.heading * 10.0f) - me, 11.0f * u);

    // What's under the cursor: a small dark tag beside the ring, with how far it is.
    m_hoverText.clear();
    if (!overPanel && !m_dragging) {
        if (m_hover >= 0) {
            const MapPlace& pl = m_places->all()[size_t(m_hover)];
            m_hoverText = pl.name;
            m_hoverAt = iconAt(m_full, pl.position);
        } else if (m_hoverMarker >= 0) {
            m_hoverText = "Marker";
            m_hoverAt = m_full.toScreen(m_markers[size_t(m_hoverMarker)]);
        } else if (m_hoverWaypoint) {
            m_hoverText = "Destination";
            m_hoverAt = m_full.toScreen(m_waypoint);
        }
    }
    drawCursorRing(m_cursor, u);
    if (!m_hoverText.empty()) {
        m_canvas.setFont(m_bodyFont);
        const float size = 24.0f * u;
        const float tw = m_canvas.textWidth(m_hoverText, size);
        const glm::vec2 at(m_cursor.x + 52.0f * u, m_cursor.y - 27.0f * u);
        m_canvas.rect(at, {tw + 30.0f * u, 54.0f * u}, hex(0x1c2030, 0.92f));
        m_canvas.text(m_hoverText, {at.x + 15.0f * u, at.y + 36.0f * u}, size, Rgba::white());
        const float metres = glm::distance(live.player, m_full.toWorld(m_cursor));
        std::string d;
        if (live.metric)
            d = metres < 950.0f ? std::to_string(int(std::round(metres / 10.0f) * 10.0f)) + " m"
                                : std::to_string(int(metres / 100.0f) / 10) + "." + std::to_string(int(metres / 100.0f) % 10) + " km";
        else {
            const float feet = metres * 3.28084f;
            if (feet < 1000.0f)
                d = std::to_string(int(std::round(feet / 10.0f) * 10.0f)) + " ft";
            else {
                char t[16];
                std::snprintf(t, sizeof t, "%.1f mi", double(metres / 1609.34f));
                d = t;
            }
        }
        m_canvas.shadowedText(d, {m_hoverAt.x, m_hoverAt.y + 38.0f * u}, 17.0f * u, Rgba::white(), TextAlign::Center);
        m_canvas.setFont(0);
    }

    drawFrame(l, live);
    drawCard(l, live);
}

void MapUi::drawFrame(const Layout& l, const MapLive& live)
{
    const float u = l.u;
    const Rgba bar = hex(0x1c2030, 0.9f);
    const Rgba pink = hex(0xf28bc0);
    const int body = m_bodyFont;

    // --- Top bar: the clock, the tab, the cash ---
    m_canvas.rect({0.0f, 0.0f}, {l.W, l.top}, bar);
    m_canvas.setFont(body);
    m_canvas.text(clockText(live.hour), {32.0f * u, 56.0f * u}, 30.0f * u, Rgba::white(0.95f));
    m_canvas.setFont(0);
    for (int i = 0; i < kTabCount; ++i) {
        // The pages: MAP and BRIEF (PROGRESS joins them later). Tab or a click switches.
        const float cx = tabCentre(i, l.W, u);
        const float tw = m_canvas.textWidth(kTabs[i], 40.0f * u);
        const bool on = i == m_tab;
        m_canvas.text(kTabs[i], {cx, 60.0f * u}, 40.0f * u, on ? pink : Rgba::white(m_tabHover == i ? 0.95f : 0.6f), TextAlign::Center);
        if (on)
            m_canvas.rect({cx - tw * 0.45f, 70.0f * u}, {tw * 0.9f, 3.0f * u}, pink);
    }
    {
        // The Tab key's chip, left of the tabs.
        const float x = tabCentre(0, l.W, u) - 90.0f * u;
        m_canvas.rect({x - 22.0f * u, 34.0f * u}, {44.0f * u, 28.0f * u}, Rgba::white(0.85f));
        m_canvas.text("TAB", {x, 55.0f * u}, 18.0f * u, hex(0x1c2030), TextAlign::Center);
    }
    // Where the map's middle is, top right of the bar, small.
    {
        std::string where;
        const glm::vec2 c = m_full.centre;
        if (const District* d = m_world.districtAt(c))
            where = std::string(d->name) + ", Shy Town";
        else if (const Settlement* t = m_world.settlementAt(c))
            where = std::string(t->name);
        const int ci = m_world.countyAt(c);
        if (ci >= 0 && ci < int(m_world.counties().size()))
            where += std::string(where.empty() ? "" : "  |  ") + m_world.counties()[size_t(ci)].name;
        m_canvas.setFont(body);
        m_canvas.text(where, {l.W - 32.0f * u, 56.0f * u}, 24.0f * u, Rgba::white(0.6f), TextAlign::Right);
        m_canvas.setFont(0);
    }
    if (live.cash >= 0) {
        const glm::vec2 at(l.W - 82.0f * u, l.top + 62.0f * u);
        m_canvas.shadowedText(money(live.cash), at, 44.0f * u, Rgba::white(), TextAlign::Right);
        const glm::vec2 badge(l.W - 54.0f * u, at.y - 16.0f * u);
        m_canvas.disc(badge, 16.0f * u, hex(0x1c2030, 0.9f));
        m_canvas.ring(badge, 13.0f * u, 2.2f * u, pink);
        m_canvas.text("$", {badge.x, badge.y + 8.0f * u}, 22.0f * u, pink, TextAlign::Center);
    }
    if (live.stars > 0) {
        const std::string w = "WANTED  " + std::string(size_t(std::min(live.stars, 6)), '*');
        m_canvas.shadowedText("WANTED " + std::to_string(live.stars) + (live.stars == 1 ? " STAR" : " STARS"),
                              {l.W - 54.0f * u, l.top + 104.0f * u}, 26.0f * u, {1.0f, 0.38f, 0.36f, 1.0f}, TextAlign::Right);
    }

    if (m_tab != 0)
        return; // the rest is the map page's

    // --- The filter rail ---
    {
        const auto& groups = railGroups();
        const glm::vec2 size(l.railW, 16.0f * u + l.railItem * float(groups.size()));
        m_canvas.rect(l.rail, size, bar);
        for (size_t i = 0; i < groups.size(); ++i) {
            const RailGroup& g = groups[i];
            const float y = l.rail.y + 8.0f * u + l.railItem * float(i);
            const glm::vec2 c(l.rail.x + l.railW * 0.5f + 3.0f * u, y + l.railItem * 0.5f);
            bool on = true;
            if (i == 1)
                on = std::all_of(m_filter.begin(), m_filter.end(), [](bool b) { return b; });
            else if (!g.cats.empty()) {
                on = false;
                for (PlaceCategory cat : g.cats)
                    on = on || m_filter[size_t(cat)];
            }
            if (m_railHover == int(i))
                m_canvas.rect({l.rail.x, y}, {l.railW, l.railItem}, Rgba::white(0.1f));
            if (int(i) == m_railEdit && i > 0)
                m_canvas.rect({l.rail.x, y + 6.0f * u}, {5.0f * u, l.railItem - 12.0f * u}, pink);
            else if (on && i > 1)
                m_canvas.rect({l.rail.x, y + 6.0f * u}, {5.0f * u, l.railItem - 12.0f * u}, hex(0xa58ce8));
            const Rgba ink = Rgba::white(on ? 0.95f : 0.35f);
            if (i == 0)
                drawPlayer(c, {0.0f, -1.0f}, 13.0f * u);
            else if (i == 1) {
                // A folded map.
                const float a = 14.0f * u, b = 11.0f * u;
                m_canvas.quad({c.x - a, c.y - b + 3.0f * u}, {c.x - a * 0.33f, c.y - b}, {c.x - a * 0.33f, c.y + b - 3.0f * u},
                              {c.x - a, c.y + b}, ink);
                m_canvas.quad({c.x - a * 0.33f + 2.0f * u, c.y - b}, {c.x + a * 0.33f - 2.0f * u, c.y - b + 3.0f * u},
                              {c.x + a * 0.33f - 2.0f * u, c.y + b}, {c.x - a * 0.33f + 2.0f * u, c.y + b - 3.0f * u}, ink.withAlpha(0.6f));
                m_canvas.quad({c.x + a * 0.33f, c.y - b + 3.0f * u}, {c.x + a, c.y - b}, {c.x + a, c.y + b - 3.0f * u},
                              {c.x + a * 0.33f, c.y + b}, ink);
            } else {
                drawGlyph(g.glyph, c, 17.0f * u, ink);
            }
        }
        // The rail's name for the icon under the cursor.
        if (m_railHover >= 0) {
            const float y = l.rail.y + 8.0f * u + l.railItem * (float(m_railHover) + 0.5f);
            const std::string name = groups[size_t(m_railHover)].name;
            const float tw = m_canvas.textWidth(name, 26.0f * u);
            m_canvas.rect({l.rail.x + l.railW + 8.0f * u, y - 20.0f * u}, {tw + 24.0f * u, 40.0f * u}, bar);
            m_canvas.text(name, {l.rail.x + l.railW + 20.0f * u, y + 9.0f * u}, 26.0f * u, Rgba::white());
        }
        // Add a marker: the plus beside the rail.
        const glm::vec2 plus(l.rail.x + l.railW + 26.0f * u, l.rail.y + 8.0f * u + l.railItem * 0.5f);
        m_canvas.rect({plus.x - 10.0f * u, plus.y - 3.5f * u}, {20.0f * u, 7.0f * u}, Rgba::white(0.9f));
        m_canvas.rect({plus.x - 3.5f * u, plus.y - 10.0f * u}, {7.0f * u, 20.0f * u}, Rgba::white(0.9f));
    }

    // --- The mission you're on, top left beside the rail ---
    if (!live.missionTitle.empty()) {
        const glm::vec2 at(l.rail.x + l.railW + 60.0f * u, l.rail.y);
        const float w = 500.0f * u;
        std::vector<redline::OverlayVertex> scratch;
        float height = 0.0f;
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 0)
                m_canvas.append(scratch);
            else {
                m_canvas.append(*m_target);
                m_canvas.rect(at, {w, height}, bar);
                m_canvas.rect(at, {w, 3.0f * u}, pink);
            }
            float y = at.y + 46.0f * u;
            // The contact: a square badge with the giver's initial.
            const glm::vec2 face(at.x + 16.0f * u, at.y + 16.0f * u);
            m_canvas.rect(face, {44.0f * u, 44.0f * u}, pink);
            const std::string initial = live.missionGiver.empty() ? "?" : std::string(1, live.missionGiver[0]);
            m_canvas.text(upper(initial), {face.x + 22.0f * u, face.y + 36.0f * u}, 34.0f * u, hex(0x1c2030), TextAlign::Center);
            m_canvas.text(upper(live.missionTitle), {at.x + 74.0f * u, y}, 36.0f * u, Rgba::white());
            y += 40.0f * u;
            m_canvas.setFont(body);
            if (!live.objective.empty())
                wrapText(live.objective, {at.x + 16.0f * u, 0.0f}, w - 32.0f * u, 26.0f * u, Rgba::white(0.95f), 34.0f * u, y);
            m_canvas.setFont(0);
            height = y - at.y;
        }
    }

    // --- The controls, bottom right ---
    {
        const bool can3d = m_full.scale >= kMin3dScale * u;
        const char* names[HintCount] = {"RECENTER", m_want3d ? "2D VIEW" : "3D VIEW", m_hoverMarker >= 0 ? "REMOVE MARKER" : "ADD MARKER",
                                         "SET DESTINATION", "EXIT"};
        const char* keys[HintCount] = {"C", "V", "X", "ENTER", "M"};
        // A soft shade from the corner, so the white hints read over pale maps and lit towers.
        {
            const float W = l.hints.x + 34.0f * u, H = l.hints.y + l.hintGap * float(HintCount - 1) + 36.0f * u;
            const glm::vec2 a(l.hints.x - 420.0f * u, l.hints.y - 90.0f * u), b(W, a.y), c(W, H), d(a.x, H);
            const Rgba shade = hex(0x141826);
            m_canvas.quad(a, b, c, d, shade.withAlpha(0.0f), shade.withAlpha(0.22f), shade.withAlpha(0.6f), shade.withAlpha(0.18f));
        }
        for (int i = 0; i < HintCount; ++i) {
            const bool usable = i != HintView || can3d || m_want3d;
            const float y = l.hints.y + l.hintGap * float(i);
            const Rgba col = Rgba::white(usable ? (m_hintHover == i ? 1.0f : 0.95f) : 0.4f);
            // The key: a rounded white chip with its letter.
            const std::string key = keys[i];
            const float kw = std::max(30.0f * u, m_canvas.textWidth(key, 20.0f * u) + 16.0f * u);
            const glm::vec2 chip(l.hints.x - kw, y - 24.0f * u);
            m_canvas.rect(chip, {kw, 30.0f * u}, col);
            m_canvas.text(key, {chip.x + kw * 0.5f, y - 2.0f * u}, 20.0f * u, hex(0x1c2030), TextAlign::Center);
            m_canvas.shadowedText(names[i], {chip.x - 12.0f * u, y}, 30.0f * u, col, TextAlign::Right);
        }
    }
}

void MapUi::drawCard(const Layout& l, const MapLive& live)
{
    const int index = m_selected;
    if (index < 0)
        return;
    const MapPlace& p = m_places->all()[size_t(index)];
    const bool owned = m_places->owned(p);
    const float u = l.u;
    const Rgba col = catColour(p, owned);
    const float pad = 20.0f * u, textW = l.cardW - pad * 2.0f;
    const Rgba panel = hex(0x1c2030, 0.92f);

    // Lay out first (to size the panel), then draw: two passes over the same steps.
    std::vector<redline::OverlayVertex> scratch;
    float height = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        float y = l.card.y + 34.0f * u;
        const glm::vec2 x(l.card.x + pad, 0.0f);
        if (pass == 1) {
            m_canvas.append(*m_target);
            m_canvas.rect(l.card, {l.cardW, height}, panel);
            m_canvas.rect(l.card, {l.cardW, 3.0f * u}, col);
        } else {
            m_canvas.append(scratch); // measuring only
        }
        m_canvas.text(upper(categoryInfo(p.category).name), {x.x, y}, 18.0f * u, col);
        if (p.enterable)
            m_canvas.text("ENTERABLE", {l.card.x + l.cardW - pad, y}, 18.0f * u, Rgba::white(0.55f), TextAlign::Right);
        y += 40.0f * u;
        wrapText(upper(p.name), x, textW, 38.0f * u, Rgba::white(), 38.0f * u, y);
        y -= 4.0f * u;
        m_canvas.setFont(m_bodyFont);
        std::string sub = titleCase(p.type);
        if (!p.area.empty())
            sub += "  |  " + p.area;
        wrapText(sub, x, textW, 22.0f * u, Rgba::white(0.62f), 28.0f * u, y);
        y += 8.0f * u;
        if (!p.note.empty()) {
            wrapText(p.note, x, textW, 22.0f * u, Rgba::white(0.88f), 29.0f * u, y);
            y += 8.0f * u;
        }
        m_canvas.setFont(0);
        auto row = [&](const std::string& label, const std::string& value, Rgba valueCol) {
            m_canvas.rect({x.x, y - 18.0f * u}, {textW, 1.0f}, Rgba::white(0.14f));
            m_canvas.text(label, {x.x, y + 6.0f * u}, 19.0f * u, Rgba::white(0.55f));
            m_canvas.text(value, {x.x + textW, y + 6.0f * u}, 22.0f * u, valueCol, TextAlign::Right);
            y += 34.0f * u;
        };
        y += 14.0f * u;
        if (p.robTier > 0)
            row("ROB TIER", upper(tierName(p.robTier)), {0.98f, 0.45f, 0.42f, 1.0f});
        if (p.carSlots > 0)
            row("CARS KEPT", std::to_string(p.carSlots), Rgba::white());
        if (owned)
            row("STATUS", "OWNED", kOwned);
        else if (p.price > 0)
            row("FOR SALE", money(p.price), kAccent);
        row("DISTANCE", distanceText(glm::distance(live.player, p.position)), Rgba::white());
        y += 4.0f * u;
        const bool isWaypoint = m_hasWaypoint && glm::distance(m_waypoint, p.position) < 1.0f;
        m_canvas.text(isWaypoint ? "DESTINATION SET" : "ENTER  SET DESTINATION", {x.x, y + 4.0f * u}, 19.0f * u,
                      isWaypoint ? hex(0xf28bc0) : Rgba::white(0.55f));
        y += 22.0f * u;
        height = y - l.card.y;
    }
}

} // namespace sandbox::map

namespace sandbox::map {

void MapUi::addBrief(BriefKind kind, const std::string& speaker, const std::string& text, float hour)
{
    if (text.empty())
        return;
    for (size_t i = m_brief.size(), seen = 0; i > 0 && seen < 3; --i, ++seen)
        if (m_brief[i - 1].kind == kind && m_brief[i - 1].text == text)
            return; // the same line again (a repeated hint, a re-said objective)
    m_brief.push_back({kind, speaker, text, hour});
    if (m_brief.size() > 400)
        m_brief.erase(m_brief.begin(), m_brief.begin() + 100);
}

bool MapUi::updateTabs(const Layout& l, const MapInput& in, bool pressed)
{
    const float u = l.u;
    m_tabHover = -1;
    if (m_cursor.y < l.top)
        for (int i = 0; i < kTabCount; ++i)
            if (std::abs(m_cursor.x - tabCentre(i, l.W, u)) < 70.0f * u)
                m_tabHover = i;
    bool taken = false;
    if (in.tabKey) {
        setTab((m_tab + 1) % kTabCount);
        taken = true;
    }
    if (pressed && m_tabHover >= 0) {
        if (m_tabHover != m_tab)
            setTab(m_tabHover);
        taken = true;
    }
    if (m_tab == 2) {
        updateProgress(l, in, pressed && !taken);
        return true;
    }
    if (m_tab != 1)
        return taken;
    // BRIEF: the filters on the left, the wheel scrolls the log.
    m_briefHover = -1;
    const float fx = 110.0f * u, fy = l.top + 120.0f * u, fh = 60.0f * u;
    if (m_cursor.x > fx && m_cursor.x < fx + 340.0f * u && m_cursor.y > fy)
        m_briefHover = int((m_cursor.y - fy) / fh) < 4 ? int((m_cursor.y - fy) / fh) : -1;
    if (pressed && m_briefHover >= 0) {
        m_briefFilter = m_briefHover;
        m_briefScroll = 0.0f;
    }
    m_briefScroll = std::clamp(m_briefScroll - in.scroll * 90.0f * u - in.pan.y * 14.0f * u, 0.0f, std::max(0.0f, m_briefMax));
    return taken;
}

void MapUi::drawBrief(const Layout& l)
{
    const float u = l.u;
    const Rgba pink = hex(0xf28bc0);
    const Rgba kindCol[3] = {pink, hex(0x7fc8ff), hex(0xf2c94c)};
    const char* kindName[3] = {"DIALOGUE", "HELP", "OBJECTIVE"};
    m_canvas.rect({0.0f, l.top}, {l.W, l.H - l.top}, hex(0x141826, 0.94f));

    // Filters.
    const float fx = 110.0f * u, fy = l.top + 120.0f * u, fh = 60.0f * u;
    m_canvas.text("BRIEF", {fx, l.top + 84.0f * u}, 52.0f * u, Rgba::white());
    for (int i = 0; i < 4; ++i) {
        int count = 0;
        for (const BriefEntry& e : m_brief)
            count += i == 0 || int(e.kind) == i - 1;
        const float y = fy + fh * float(i);
        const bool on = i == m_briefFilter;
        if (on || m_briefHover == i)
            m_canvas.rect({fx, y + 6.0f * u}, {340.0f * u, fh - 12.0f * u}, Rgba::white(on ? 0.1f : 0.05f));
        if (on)
            m_canvas.rect({fx, y + 6.0f * u}, {5.0f * u, fh - 12.0f * u}, pink);
        m_canvas.setFont(m_bodyFont);
        m_canvas.text(kBriefFilters[i], {fx + 22.0f * u, y + 40.0f * u}, 26.0f * u, Rgba::white(on ? 1.0f : 0.6f));
        m_canvas.text(std::to_string(count), {fx + 320.0f * u, y + 40.0f * u}, 22.0f * u, Rgba::white(0.45f), TextAlign::Right);
        m_canvas.setFont(0);
    }

    // The log, newest first.
    const float x = 540.0f * u, w = std::min(l.W - x - 110.0f * u, 1100.0f * u);
    const float top = l.top + 40.0f * u, bottom = l.H - 60.0f * u;
    float y = top + 30.0f * u - m_briefScroll;
    int shown = 0;
    std::vector<redline::OverlayVertex> scratch;
    for (size_t k = m_brief.size(); k > 0; --k) {
        const BriefEntry& e = m_brief[k - 1];
        if (m_briefFilter != 0 && int(e.kind) != m_briefFilter - 1)
            continue;
        ++shown;
        // Measure first (wrapped height), then draw only what fits on screen.
        float h = 0.0f;
        {
            m_canvas.append(scratch);
            float yy = 0.0f;
            m_canvas.setFont(m_bodyFont);
            wrapText(e.text, {0.0f, 0.0f}, w, 30.0f * u, Rgba::white(), 40.0f * u, yy);
            m_canvas.setFont(0);
            h = yy + 58.0f * u;
            m_canvas.append(*m_target);
            scratch.clear();
        }
        if (y > top - 10.0f * u && y + h < bottom + 10.0f * u) {
            const int ki = int(e.kind);
            m_canvas.text(kindName[ki], {x, y}, 22.0f * u, kindCol[ki]);
            float after = x + m_canvas.textWidth(kindName[ki], 22.0f * u) + 16.0f * u;
            if (!e.speaker.empty())
                after += m_canvas.text(upper(e.speaker), {after, y}, 30.0f * u, Rgba::white()) + 16.0f * u;
            m_canvas.setFont(m_bodyFont);
            if (e.hour >= 0.0f)
                m_canvas.text(clockText(e.hour), {x + w, y}, 20.0f * u, Rgba::white(0.45f), TextAlign::Right);
            float yy = y + 40.0f * u;
            wrapText(e.text, {x, 0.0f}, w, 30.0f * u, Rgba::white(0.92f), 40.0f * u, yy);
            m_canvas.setFont(0);
            m_canvas.rect({x, y + h - 22.0f * u}, {w, 1.0f}, Rgba::white(0.12f));
        }
        y += h;
    }
    m_briefMax = std::max(0.0f, y + m_briefScroll - bottom);
    if (shown == 0) {
        m_canvas.setFont(m_bodyFont);
        m_canvas.text("Nothing here yet. What people say to Teo, help and objectives collect here as they come up.", {x, top + 60.0f * u},
                      26.0f * u, Rgba::white(0.55f));
        m_canvas.setFont(0);
    }
    // Scroll hint.
    if (m_briefMax > 0.0f)
        m_canvas.shadowedText("SCROLL", {l.W - 60.0f * u, l.H - 30.0f * u}, 22.0f * u, Rgba::white(0.5f), TextAlign::Right);
}

// --- PROGRESS: the 100% checklist and the stats (save/Completion.h, save/Stats.h) ---

namespace {
constexpr float kProgListX = 110.0f, kProgRowH = 74.0f, kProgPanelX = 620.0f;
}

void MapUi::updateProgress(const Layout& l, const MapInput& in, bool pressed)
{
    const float u = l.u;
    const save::Completion& c = save::completion();
    const int rows = int(c.categories.size()) + 1; // + STATS
    m_progSel = std::clamp(m_progSel, 0, rows - 1);
    // The list on the left: one row per category, STATS last.
    m_progHover = -1;
    const float fx = kProgListX * u, fy = l.top + 250.0f * u, fh = kProgRowH * u;
    if (m_cursor.x > fx && m_cursor.x < fx + 440.0f * u && m_cursor.y > fy) {
        const int r = int((m_cursor.y - fy) / fh);
        if (r < rows)
            m_progHover = r;
    }
    // Up and down (W / S) walk the list too.
    if (in.pan.y != 0.0f && m_progHover < 0) {
        static float held = 0.0f;
        held += std::abs(in.pan.y);
        if (held > 12.0f) {
            held = 0.0f;
            m_progSel = std::clamp(m_progSel + (in.pan.y > 0.0f ? 1 : -1), 0, rows - 1);
            m_progScroll = 0.0f;
        }
    }
    // The item under the cursor (only those with a place on the map).
    m_progItemHover = -1;
    for (size_t i = 0; i < m_progItemRects.size(); ++i) {
        const auto& r = m_progItemRects[i];
        if (m_cursor.x > r.first.x && m_cursor.x < r.first.x + r.second.x && m_cursor.y > r.first.y && m_cursor.y < r.first.y + r.second.y)
            m_progItemHover = int(i);
    }
    if (pressed && m_progHover >= 0) {
        if (m_progHover != m_progSel)
            m_progScroll = 0.0f;
        m_progSel = m_progHover;
    } else if (pressed && m_progItemHover >= 0) {
        // Show it on the map: back to MAP, centred on it, close enough to see the street.
        const glm::vec2 at = m_progItemPlaces[size_t(m_progItemHover)];
        setTab(0);
        m_full.centre = at;
        m_targetScale = std::max(m_targetScale, 0.9f * u);
        m_full.scale = m_targetScale;
    }
    m_progScroll = std::clamp(m_progScroll - in.scroll * 90.0f * u, 0.0f, std::max(0.0f, m_progMax));
}

void MapUi::drawProgress(const Layout& l)
{
    const float u = l.u;
    const Rgba pink = hex(0xf28bc0), gold = hex(0xf2c94c);
    const save::Completion& c = save::completion();
    m_canvas.rect({0.0f, l.top}, {l.W, l.H - l.top}, hex(0x141826, 0.94f));
    m_progItemRects.clear();
    m_progItemPlaces.clear();

    // Left: the whole game's percentage, then the categories.
    const float fx = kProgListX * u, fy = l.top + 250.0f * u, fh = kProgRowH * u, fw = 440.0f * u;
    m_canvas.text("PROGRESS", {fx, l.top + 84.0f * u}, 52.0f * u, Rgba::white());
    const float pct = c.percent();
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.0f%%", std::floor(pct));
    m_canvas.text(buf, {fx, l.top + 190.0f * u}, 96.0f * u, pct >= 100.0f ? gold : pink);
    m_canvas.setFont(m_bodyFont);
    m_canvas.text("of Kaskaw done", {fx + m_canvas.textWidth(buf, 96.0f * u) + 18.0f * u, l.top + 186.0f * u}, 24.0f * u, Rgba::white(0.6f));
    m_canvas.setFont(0);
    const int rows = int(c.categories.size()) + 1;
    for (int i = 0; i < rows; ++i) {
        const float y = fy + fh * float(i);
        const bool on = i == m_progSel;
        if (on || m_progHover == i)
            m_canvas.rect({fx, y + 6.0f * u}, {fw, fh - 12.0f * u}, Rgba::white(on ? 0.1f : 0.05f));
        if (on)
            m_canvas.rect({fx, y + 6.0f * u}, {5.0f * u, fh - 12.0f * u}, pink);
        m_canvas.setFont(m_bodyFont);
        if (i < int(c.categories.size())) {
            const save::CompletionCategory& cat = c.categories[size_t(i)];
            const bool full = cat.total > 0 && cat.done >= cat.total;
            m_canvas.text(cat.name, {fx + 22.0f * u, y + 36.0f * u}, 26.0f * u, Rgba::white(on ? 1.0f : 0.7f));
            m_canvas.text(std::to_string(cat.done) + " / " + std::to_string(cat.total), {fx + fw - 18.0f * u, y + 36.0f * u}, 22.0f * u,
                          full ? gold : Rgba::white(0.5f), TextAlign::Right);
            // Its bar.
            const glm::vec2 bar(fx + 22.0f * u, y + fh - 24.0f * u);
            const float bw = fw - 40.0f * u;
            m_canvas.rect(bar, {bw, 5.0f * u}, Rgba::white(0.12f));
            m_canvas.rect(bar, {bw * std::clamp(cat.fraction(), 0.0f, 1.0f), 5.0f * u}, full ? gold : pink);
        } else {
            m_canvas.text("Stats", {fx + 22.0f * u, y + 44.0f * u}, 26.0f * u, Rgba::white(on ? 1.0f : 0.7f));
        }
        m_canvas.setFont(0);
    }

    // Right: what's in the picked category, or the stats.
    const float x = kProgPanelX * u, w = std::min(l.W - x - 110.0f * u, 1100.0f * u);
    const float top = l.top + 40.0f * u, bottom = l.H - 60.0f * u;
    float y = top + 50.0f * u - m_progScroll;
    auto visible = [&](float yy, float h) { return yy > top - 10.0f * u && yy + h < bottom + 10.0f * u; };
    if (m_progSel < int(c.categories.size())) {
        const save::CompletionCategory& cat = c.categories[size_t(m_progSel)];
        if (visible(y, 50.0f * u)) {
            const float tw = m_canvas.text(upper(cat.name), {x, y}, 40.0f * u, Rgba::white());
            m_canvas.setFont(m_bodyFont);
            char line[48];
            std::snprintf(line, sizeof line, "%d of %d done", cat.done, cat.total);
            m_canvas.text(line, {x + tw + 20.0f * u, y}, 24.0f * u, Rgba::white(0.55f));
            m_canvas.setFont(0);
        }
        y += 50.0f * u;
        // Two columns of items: done ones ticked, places clickable.
        const float colW = (w - 30.0f * u) * 0.5f, rowH = 56.0f * u;
        for (size_t k = 0; k < cat.items.size(); ++k) {
            const save::CompletionItem& it = cat.items[k];
            const float cx = x + float(k % 2) * (colW + 30.0f * u);
            const float cy = y + rowH * float(k / 2);
            if (!visible(cy, rowH))
                continue;
            const bool place = it.hasPlace;
            const bool hot = place && m_progItemHover == int(m_progItemRects.size());
            if (hot)
                m_canvas.rect({cx - 8.0f * u, cy + 4.0f * u}, {colW + 16.0f * u, rowH - 8.0f * u}, Rgba::white(0.07f));
            // The tick: a filled disc when done, a ring when not.
            const glm::vec2 dot(cx + 14.0f * u, cy + rowH * 0.5f);
            if (it.done)
                m_canvas.disc(dot, 11.0f * u, gold);
            else
                m_canvas.ring(dot, 11.0f * u, 2.0f * u, Rgba::white(0.4f));
            m_canvas.setFont(m_bodyFont);
            m_canvas.text(it.name, {cx + 40.0f * u, cy + rowH * 0.5f + 9.0f * u}, 24.0f * u, Rgba::white(it.done ? 0.95f : 0.7f));
            if (place)
                m_canvas.text(hot ? "SHOW ON MAP" : "MAP", {cx + colW, cy + rowH * 0.5f + 8.0f * u}, 18.0f * u,
                              hot ? pink : Rgba::white(0.35f), TextAlign::Right);
            m_canvas.setFont(0);
            if (place) {
                m_progItemRects.push_back({{cx - 8.0f * u, cy}, {colW + 16.0f * u, rowH}});
                m_progItemPlaces.push_back(it.place);
            }
        }
        y += rowH * float((cat.items.size() + 1) / 2);
        if (cat.items.empty()) {
            m_canvas.setFont(m_bodyFont);
            m_canvas.text("Nothing here yet.", {x, y + 30.0f * u}, 26.0f * u, Rgba::white(0.55f));
            m_canvas.setFont(0);
        }
    } else {
        // The stats, group by group, label on the left and the number on the right, two columns.
        const std::vector<save::Stats::Entry> entries = save::stats().entries();
        const float colW = (w - 50.0f * u) * 0.5f, rowH = 44.0f * u;
        std::vector<std::string> groups = save::statGroups();
        for (const save::Stats::Entry& e : entries)
            if (std::find(groups.begin(), groups.end(), e.group) == groups.end())
                groups.push_back(e.group);
        for (const std::string& g : groups) {
            std::vector<const save::Stats::Entry*> in;
            for (const save::Stats::Entry& e : entries)
                if (e.group == g)
                    in.push_back(&e);
            if (in.empty())
                continue;
            if (visible(y, 44.0f * u))
                m_canvas.text(upper(g), {x, y + 30.0f * u}, 30.0f * u, pink);
            y += 52.0f * u;
            for (size_t k = 0; k < in.size(); ++k) {
                const float cx = x + float(k % 2) * (colW + 50.0f * u);
                const float cy = y + rowH * float(k / 2);
                if (!visible(cy, rowH))
                    continue;
                m_canvas.setFont(m_bodyFont);
                m_canvas.text(in[k]->label, {cx, cy + 28.0f * u}, 22.0f * u, Rgba::white(0.7f));
                m_canvas.text(in[k]->value, {cx + colW, cy + 28.0f * u}, 22.0f * u, Rgba::white(), TextAlign::Right);
                m_canvas.setFont(0);
                m_canvas.rect({cx, cy + rowH - 6.0f * u}, {colW, 1.0f}, Rgba::white(0.08f));
            }
            y += rowH * float((in.size() + 1) / 2) + 24.0f * u;
        }
    }
    m_progMax = std::max(0.0f, y + m_progScroll - bottom);
    if (m_progMax > 0.0f)
        m_canvas.shadowedText("SCROLL", {l.W - 60.0f * u, l.H - 30.0f * u}, 22.0f * u, Rgba::white(0.5f), TextAlign::Right);
}

} // namespace sandbox::map
