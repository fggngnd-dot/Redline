#pragma once
// The minimap and the full-screen map.
//
//   * The minimap sits in the bottom-left corner and turns with the camera:
//     roads, water, parks and blocks, icons for the places around you, the
//     GPS route to your waypoint, police cars and their search area while
//     you're wanted, your health, and the street you're on.
//   * The map (M) fills the screen and pauses the game: drag or WASD to
//     move, scroll or Q/E to zoom from the whole island of Kaskaw down to
//     Shy Town's streets. Hover an icon for what it is (rob tier, car
//     slots, price...), right-click or Enter to set a waypoint, Backspace
//     to clear it. The legend on the left turns categories on and off and
//     picks which rob tiers to show.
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
};

class MapUi {
public:
    MapUi(const World& world);
    // With the world's map shapes already worked out (on a worker, beside the world: crossing
    // into another island state builds them with it, so the crossing doesn't).
    MapUi(const World& world, std::shared_ptr<const MapGeometry> geometry);
    ~MapUi();

    // The HUD font (the same as the rest of the HUD, so it shares its image).
    bool loadFont();

    bool isOpen() const { return m_open; }
    void open(const MapLive& live);
    void close() { m_open = false; }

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

    // Where a point is, as the map's footer says it ("Michigain Ave & Madcap St, The Ring").
    static std::string describe(const World& world, glm::vec2 p);

    const MapPlaces& places() const { return *m_places; }
    const MapGeometry& geometry() const { return *m_geometry; }
    std::shared_ptr<const MapGeometry> sharedGeometry() const { return m_geometry; }
    // The island states across the water (states/StateAtlas.h): their land drawn where they lie
    // from this one (`offset`: add to their metres to get this world's), named, and the full map
    // zooms out far enough to take them in.
    struct Neighbour {
        std::shared_ptr<const MapGeometry> geometry;
        glm::vec2 offset{0.0f};
        std::string name;
    };
    void setNeighbours(std::vector<Neighbour> n) { m_neighbours = std::move(n); }

private:
    struct Layout; // where the full map's panels are this frame
    void drawMinimap(glm::ivec2 screen, const MapLive& live);
    void drawFullMap(glm::ivec2 screen, const MapLive& live);
    // The map itself, under `view`. full: the pause map (labels, El, more detail).
    void drawTerrain(MapPainter& p, bool full);
    void drawRoute(MapPainter& p, float width);
    void drawBlips(const MapPainter& p, const MapLive& live, float size, bool minimap, glm::vec2 frameMin, glm::vec2 frameMax);
    // The minimap's 3D buildings round `centre` (world), leaning away from `eye` (screen).
    void drawBuildings3d(MapPainter& p, glm::vec2 eye, float lift);
    void drawWanted(MapPainter& p, const MapLive& live);
    void drawLabels(MapPainter& p);
    // Icons: returns the place under the cursor (or -1).
    int drawPlaces(MapPainter& p, float radius, glm::vec2 cursor, bool hover, int selected, float zoom);
    void drawBadge(glm::vec2 c, float r, const MapPlace& place, bool highlight);
    void drawGlyph(Glyph g, glm::vec2 c, float r, redline::Rgba col);
    void drawPlayer(glm::vec2 c, glm::vec2 dir, float size);
    void drawWaypointPin(glm::vec2 c, float size);
    void drawLegend(const Layout& l);
    void drawCard(const Layout& l, const MapLive& live);
    bool shown(const MapPlace& p) const;
    void wrapText(const std::string& text, glm::vec2 at, float width, float size, redline::Rgba col, float lineGap,
                  float& y);

    const World& m_world;
    std::shared_ptr<const MapGeometry> m_geometry;
    std::vector<Neighbour> m_neighbours;
    // What the full map may show: this world, and the neighbours' squares.
    void mapBounds(glm::vec2& mn, glm::vec2& mx) const;
    std::unique_ptr<MapPlaces> m_places;
    std::vector<int> m_drawOrder; // places by priority (highest first)
    redline::OverlayCanvas m_canvas;
    std::vector<redline::OverlayVertex>* m_target = nullptr; // the HUD being drawn into
    bool m_fontReady = false;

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
    int m_legendHover = -1;     // row under the cursor (-1 none; kCategoryCount = all/none; 100+ = tier chips)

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
};

} // namespace sandbox::map
