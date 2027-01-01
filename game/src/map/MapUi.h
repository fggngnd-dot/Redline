#pragma once
// The minimap and the full-screen map.
//
//   * The minimap sits in the bottom-left corner and turns with the camera:
//     roads, water, parks and blocks, icons for the places around you, the
//     GPS route to your waypoint, police cars and their search area while
//     you're wanted, your health, and the street you're on.
//   * The pause map (M, or MAP in the pause menu) fills the screen and
//     pauses the game: a light street map of Kaskaw under a dark top bar,
//     the filter rail on the left, the controls bottom right. Drag or WASD
//     to move, scroll or Q/E to zoom from the whole state (county lines,
//     the state's name) down to every building's footprint. V tilts it into
//     3D: the buildings rise up off the map at their real heights, right-drag
//     turns it. Land Teo hasn't been near yet stays under a dark fog
//     (MapFog). Hover an icon for what it is, right-click or Enter to set a
//     destination, X to drop a marker, C to recentre, Backspace to clear.
//
// Everything is drawn as clean vector shapes into the HUD overlay, so it
// stays sharp at any zoom and any resolution.

#include "map/MapGeometry.h"
#include "map/MapPainter.h"
#include "map/MapPlaces.h"
#include "map/MapRoute.h"
#include "../WorldMeshes.h"

#include <redline/Overlay.h>

#include <array>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {
class PlaceSystem;
}

namespace sandbox::map {

// Input for the full map, read by the game from the window each frame.
struct MapInput {
    glm::vec2 cursor{0.0f};  // pixels
    bool leftDown = false;   // left mouse button held
    bool rightPressed = false;
    float scroll = 0.0f;     // wheel notches (up = zoom in)
    glm::vec2 pan{0.0f};     // WASD / arrows: -1..1 each way
    float zoom = 0.0f;       // Q / E: -1..1
    bool waypointKey = false; // Enter
    bool clearKey = false;    // Backspace
    bool rightDown = false;   // right mouse button held (3D: drag to turn)
    bool view3dKey = false;   // V: 2D / 3D
    bool recentreKey = false; // C
    bool markerKey = false;   // X: drop (or lift) a marker at the cursor
    bool tabKey = false;      // Tab: the next page (MAP, BRIEF)
};

// The pause map's BRIEF page: what's been said and asked of you lately.
enum class BriefKind { Dialogue, Help, Objective };
struct BriefEntry {
    BriefKind kind = BriefKind::Dialogue;
    std::string speaker, text;
    float hour = -1.0f; // game clock when it came up
};

// The pause map's colours (MapUi::setTheme; Settings > Display > Map colours).
enum class MapTheme { Day, Pale, Night };
struct MapPalette {
    redline::Rgba water, waterNear, land, forest, hills, urban, block, park, landmark, sand;
    redline::Rgba street, streetNear, arterial, country, casing, expressway, tollway, parkway, highway;
    redline::Rgba building, buildingEdge, roof, wallLit, wallDark, fog, county, label, labelEdge, waterLabel;
    static MapPalette dark(); // the minimap's
    static MapPalette of(MapTheme t);
};

// A mission's mark on the map (story/Missions.h): where a mission starts, or
// where the one you're on wants you (with its own GPS route, in gold).
struct MapBlip {
    glm::vec2 at{0.0f};          // world (x, z)
    redline::Rgba colour{1.0f, 0.8f, 0.2f, 1.0f};
    char letter = 0;             // a start: the giver's initial in a circle
    bool route = false;          // the mission's GPS route goes here
    bool edge = false;           // kept on the minimap's edge when off it
    std::string label;           // the full map's hover card
};

// What's going on in the game, for the map to show.
struct MapLive {
    std::vector<MapBlip> blips;   // missions (story/Missions.h)
    glm::vec2 player{0.0f};       // world (x, z)
    glm::vec2 heading{0.0f, -1.0f}; // the way the player (or their car) faces
    glm::vec2 cameraForward{0.0f, -1.0f}; // the minimap turns with this
    float speed = 0.0f;           // m/s
    bool driving = false;
    float health = 100.0f;
    bool showHealth = true;       // a bar under the minimap (off when the body's rings show it)
    float time = 0.0f;            // game seconds
    // Wanted: stars, whether they can see you, and where they're searching.
    int stars = 0;
    bool hot = false;
    glm::vec2 searchCentre{0.0f};
    float searchRadius = 0.0f;
    std::vector<glm::vec2> police; // police cars (shown while you're wanted)
    // The minimap's 3D buildings: every building stands up off the map, in
    // perspective from above and behind you (the HUD's toggle, comma by default).
    bool buildings3d = false;
    // How far round Teo the map's fog clears (MapFog radii; 0 = by `driving`).
    float revealRadius = 0.0f;
    // The pause map's frame: the clock (hours, 0..24), cash, the mission you're on.
    float hour = -1.0f;
    int cash = -1;
    std::string missionTitle, missionGiver, objective;
    bool metric = false;
};

class MapFog;

class MapUi {
public:
    MapUi(const World& world);
    ~MapUi();

    // The HUD font (the same as the rest of the HUD, so it shares its image).
    bool loadFont();

    bool isOpen() const { return m_open; }
    void open(const MapLive& live);
    void close() { m_open = false; }

    // The fog of war (what Teo has explored); saved with the game.
    MapFog& fog() { return *m_fog; }
    const MapFog& fog() const { return *m_fog; }
    void setFogShown(bool on) { m_fogShown = on; }
    void setTheme(MapTheme t) { m_theme = t; }
    MapTheme theme() const { return m_theme; }
    // 3D: the pause map opens tilted (Settings > Display > Open map in 3D), or switch now.
    void setOpen3d(bool on) { m_open3d = on; }
    void set3d(bool on);
    bool is3d() const { return m_want3d; }
    // Turn the 3D view (radians clockwise from north up).
    void setYaw(float radians) { m_yaw = m_yawTarget = radians; }
    // For screenshots and checks: snap the tilt and the rise to where they're going.
    void settle();
    // The BRIEF page's log (the game adds each mission line, hint and objective as it comes up).
    void addBrief(BriefKind kind, const std::string& speaker, const std::string& text, float hour);
    const std::vector<BriefEntry>& brief() const { return m_brief; }
    // The page shown: 0 MAP, 1 BRIEF, 2 PROGRESS.
    void setTab(int tab) { m_tab = tab; m_briefScroll = 0.0f; m_progScroll = 0.0f; }
    int tab() const { return m_tab; }
    // Markers dropped with X (world x, z).
    const std::vector<glm::vec2>& markers() const { return m_markers; }

    // The full map's view (for screenshots): centre (world x, z) and pixels per metre.
    void setView(glm::vec2 centre, float pixelsPerMetre);
    void setWaypoint(glm::vec2 world);
    void clearWaypoint();
    bool hasWaypoint() const { return m_hasWaypoint; }
    glm::vec2 waypoint() const { return m_waypoint; }
    const GpsRoute& route() const { return m_route; }

    // Each frame: the route, owned homes, the map's controls (while open).
    void update(const World& world, const MapLive& live, const PlaceSystem* places, const MapInput& in,
                glm::ivec2 screen, float dt);
    // Appends the minimap or the full map to the HUD.
    void draw(std::vector<redline::OverlayVertex>& out, glm::ivec2 screen, const MapLive& live, bool hidden);

    // Health is shown under the minimap (the services HUD leaves it out then).
    bool showsHealth() const { return m_fontReady; }
    bool minimapShown() const { return m_fontReady; }
    // The minimap's right edge (pixels at 1080p): other HUD at the bottom left goes beside it.
    static constexpr float kMinimapRight = 366.0f;

    // The street you're on and the district / town / county (looked up a few times a second).
    const std::string& here() const { return m_here; }
    const std::string& hereArea() const { return m_hereArea; }
    // The always-on location tab above the minimap. Off while the HUD's
    // pop-up pills show the street and district instead (hud/Popups.h).
    bool locationTab = true;
    // The route the satnav reads out: the mission's while one is up, else the waypoint's (null: none).
    const GpsRoute* guidance() const
    {
        return m_missionRoute.active() ? &m_missionRoute : (m_hasWaypoint && m_route.active()) ? &m_route : nullptr;
    }

    // Where a point is, as the map's footer says it ("Michigain Ave & Madcap St, The Ring").
    static std::string describe(const World& world, glm::vec2 p);

    const MapPlaces& places() const { return *m_places; }
    const MapGeometry& geometry() const { return *m_geometry; }

private:
    struct Layout; // where the full map's panels are this frame
    void drawMinimap(glm::ivec2 screen, const MapLive& live);
    void drawFullMap(glm::ivec2 screen, const MapLive& live);
    // The map itself, under `view`. full: the pause map (labels, El, more detail).
    void drawTerrain(MapPainter& p, bool full, const MapPalette& pal);
    void drawRoute(MapPainter& p, float width);
    void drawBlips(const MapPainter& p, const MapLive& live, float size, bool minimap, glm::vec2 frameMin, glm::vec2 frameMax);
    // The minimap's 3D buildings round `centre` (world), leaning away from `eye` (screen).
    void drawBuildings3d(MapPainter& p, glm::vec2 eye, float lift);
    // The pause map's buildings: footprints (flat) or standing up (tilted), and its fog and county lines.
    void drawMapBuildings(MapPainter& p, const MapPalette& pal, bool standing);
    void drawFog(MapPainter& p, const MapPalette& pal);
    void drawCounties(MapPainter& p, const MapPalette& pal);
    void drawMapLabels(MapPainter& p, const MapPalette& pal);
    void drawFrame(const Layout& l, const MapLive& live);
    void drawCursorRing(glm::vec2 c, float u);
    void drawMarkerPin(glm::vec2 c, float size, redline::Rgba col);
    float riseAt(int64_t block, glm::vec2 centre);
    void updateFog(const MapLive& live);
    void updateFullMap(const World& world, const MapLive& live, const MapInput& in, glm::ivec2 screen, float dt);
    void drawWanted(MapPainter& p, const MapLive& live);
    void drawLabels(MapPainter& p);
    // Icons: returns the place under the cursor (or -1).
    int drawPlaces(MapPainter& p, float radius, glm::vec2 cursor, bool hover, int selected, float zoom);
    void drawBadge(glm::vec2 c, float r, const MapPlace& place, bool highlight);
    void drawGlyph(Glyph g, glm::vec2 c, float r, redline::Rgba col);
    static glm::vec2 iconAt(const MapView& v, glm::vec2 world);
    void drawPlayer(glm::vec2 c, glm::vec2 dir, float size);
    void drawWaypointPin(glm::vec2 c, float size);
    void drawCard(const Layout& l, const MapLive& live);
    void drawBrief(const Layout& l);
    void drawProgress(const Layout& l);
    void updateProgress(const Layout& l, const MapInput& in, bool pressed);
    bool updateTabs(const Layout& l, const MapInput& in, bool pressed); // true: the click was taken
    bool shown(const MapPlace& p) const;
    void wrapText(const std::string& text, glm::vec2 at, float width, float size, redline::Rgba col, float lineGap,
                  float& y);

    const World& m_world;
    std::unique_ptr<MapGeometry> m_geometry;
    std::unique_ptr<MapPlaces> m_places;
    std::vector<int> m_drawOrder; // places by priority (highest first)
    redline::OverlayCanvas m_canvas;
    std::vector<redline::OverlayVertex>* m_target = nullptr; // the HUD being drawn into
    bool m_fontReady = false;
    int m_bodyFont = 0; // Barlow (the pause map's small text)

    bool m_open = false;
    MapView m_full;          // the full map's view
    float m_targetScale = 0.1f;
    glm::vec2 m_cursor{0.0f};
    bool m_dragging = false, m_wasLeftDown = false, m_pressOnMap = false;
    glm::vec2 m_dragFrom{0.0f}, m_pressAt{0.0f};
    int m_hover = -1, m_selected = -1;
    bool m_hoverWaypoint = false;
    std::array<bool, kCategoryCount> m_filter{};
    int m_minTier = 1;          // rob targets: show tier >= this
    int m_railHover = -1;       // the filter rail's icon under the cursor (-1 none)
    int m_railEdit = 1;         // the group last switched (pink bar)
    int m_hintHover = -1;       // the control hint under the cursor (clickable)

    bool m_hasWaypoint = false;
    glm::vec2 m_waypoint{0.0f};
    GpsRoute m_route;
    GpsRoute m_missionRoute; // to the mission's mark (gold), next to the waypoint's
    float m_miniScale = 1.0f;   // minimap pixels per metre (at 1080p), eased with speed
    float m_time = 0.0f;
    std::string m_here, m_hereArea; // the street you're on, the district / town
    float m_hereAge = 10.0f;
    std::vector<glm::vec4> m_labelBoxes; // names drawn this frame (icons keep off them)
    std::unordered_map<int64_t, std::vector<BuildingBox>> m_blockBuildings; // 3D minimap, per block (filled as needed)
    float m_shown3d = 0.0f; // eases between the flat and the 3D minimap

    // The pause map.
    std::unique_ptr<MapFog> m_fog;
    bool m_fogShown = false; // the map has no fog of war (the whole state shows from the start)
    MapTheme m_theme = MapTheme::Day;
    bool m_open3d = false, m_want3d = false;
    float m_tilt = 0.0f;            // eased toward 52 degrees in 3D, 0 flat
    float m_yaw = 0.0f, m_yawTarget = 0.0f; // the 3D view's turn (radians, 0 = north up)
    bool m_turning = false;
    glm::vec2 m_turnFrom{0.0f}, m_rightPressAt{0.0f};
    bool m_wasRightDown = false;
    float m_mapClock = 0.0f;        // seconds the pause map has been drawn (the buildings' rise)
    std::unordered_map<int64_t, float> m_blockSeen; // when each block's buildings started to rise
    glm::vec2 m_riseFrom{0.0f};     // the rise spreads out from here
    std::vector<glm::vec2> m_markers;
    int m_tab = 0, m_tabHover = -1;
    std::vector<BriefEntry> m_brief;
    int m_briefFilter = 0, m_briefHover = -1; // 0 all, 1 dialogue, 2 help, 3 objectives
    float m_briefScroll = 0.0f, m_briefMax = 0.0f;
    // PROGRESS: the category picked on the left (the last row is STATS), the item under the cursor.
    int m_progSel = 0, m_progHover = -1, m_progItemHover = -1;
    float m_progScroll = 0.0f, m_progMax = 0.0f;
    std::vector<std::pair<glm::vec2, glm::vec2>> m_progItemRects; // (top left, size) of each drawn item with a place
    std::vector<glm::vec2> m_progItemPlaces;
    int m_hoverMarker = -1;
    std::string m_hoverText;        // the hover card's words
    glm::vec2 m_hoverAt{0.0f};
    // A landmark as the map shows it: its own model (the distant level of
    // detail), as triangles with heights above its ground, shaded on the map.
    struct LandmarkShape {
        struct Tri {
            glm::vec3 a, b, c;
            glm::vec3 n;
            redline::Rgba colour;
            float area;
        };
        std::vector<Tri> tris;
        glm::vec2 min{1e30f}, max{-1e30f};
        float top = 0.0f;
    };
    std::vector<std::unique_ptr<LandmarkShape>> m_landmarkShapes; // built the first time each is seen
    const LandmarkShape* landmarkShape(size_t i);
};

} // namespace sandbox::map
