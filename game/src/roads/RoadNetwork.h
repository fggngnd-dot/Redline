#pragma once
// Kaskaw's road network above the street grid: the expressways, tollways,
// parkway and state highways as free-running routes, plus the hierarchy of
// the grid's own streets (mile and half-mile arterials, side streets, alleys).
//
// The plan is the research doc "Kaskaw's roads and dense city: research and
// build plan" (Part 5). Every route is a short list of control points in
// Shy Town map units (RoadPlan.cpp), the same units as the "Kaskaw and Shy
// Town map" artifact, so a route can be moved on the map and copied back.
//
// Here the control points become what a road builder needs: a centre line
// of straights joined by circular curves no tighter than the road's design
// speed allows, sampled every few metres, each sample with its ground height,
// the road's own height (grade-limited, lifted over water, sunk into a trench
// through the city) and its form (at grade, trench, cut, elevated, bridge,
// tunnel). Where routes meet or cross arterials, interchanges are found.
//
// Pure data, no geometry: the world's meshes, traffic and the map read it.

#include "../World.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::roads {

enum class RouteKind : uint8_t {
    Expressway, // limited access, 3-4 lanes each way, median wall or grass
    Tollway,    // the same, with toll plazas
    Parkway,    // Shore Parkway: landscaped median, a few signals, no trucks
    Highway,    // state highway: two lanes, follows the land
    Ramp,       // one-lane slip road between a route and a street (an exit or entrance)
    Rail,       // railway track (RoadNetwork::rail(), never in routes())
};

// How the road meets the ground at a point.
enum class RouteForm : uint8_t {
    AtGrade,  // on the ground (or a low embankment)
    Trench,   // sunk below the city streets between retaining walls
    Cut,      // cut through a hill in open country
    Elevated, // on piers above the ground
    Bridge,   // on a deck over water
    Tunnel,   // under a hill
};

// Where a grid street sits in the hierarchy.
enum class StreetClass : uint8_t {
    None,     // no road
    Side,     // quiet street: two lanes, parked both sides, stop signs
    HalfMile, // half-mile arterial: four lanes, shops, buses
    Mile,     // mile arterial: four lanes, shops, buses, the busiest junctions
    County,   // a country road on the section-line grid
};

const char* toString(RouteKind k);
const char* toString(RouteForm f);
const char* toString(StreetClass c);

// What the plan says about one route (RoadPlan.cpp).
struct RouteSpec {
    std::string name;
    std::string shortName;           // e.g. "K-90" on the shields
    RouteKind kind = RouteKind::Expressway;
    int lanesEachWay = 3;
    float designSpeedKmh = 100.0f;
    RouteForm cityForm = RouteForm::AtGrade; // how it runs through Shy Town
    std::string median;              // what runs in the median ("Blue Line", "reversible lanes", ...)
    std::vector<glm::vec2> map;      // control points, Shy Town map units
    // Or: control points in world metres as the islands are authored (the
    // state's layout before it grew; growState() moves them). For roads out
    // on the keys and barrier islands, which sit off the map's grid.
    std::vector<glm::vec2> isles;
};

struct RouteSample {
    glm::vec2 p{0.0f};    // world metres
    glm::vec2 dir{1, 0};  // unit tangent
    float s = 0.0f;       // distance along the route (metres)
    float ground = 0.0f;  // the island's height under the centre line
    float height = 0.0f;  // the road surface's height
    float curvature = 0.0f; // 1 / radius (0 on straights)
    RouteForm form = RouteForm::AtGrade;
    // What you drive on (R2, first pass): the surface's height, never under
    // the ground across the road's width (trenches and tunnels wait for a
    // later pass, so they run at street level for now), and the lowest
    // ground under the road's edges (for embankment sides and piers).
    float deck = 0.0f;
    float groundLo = 0.0f;
    bool raised = false;  // on a viaduct or bridge: barriers, slab, piers
    bool carved = false;  // in the country: the ground is cut and filled to meet it
    // In a trench below the city streets (R2): retaining walls rise from the
    // pavement to `street`, the streets cross over on slabs.
    bool sunk = false;
    float street = 0.0f;
    // How far the land as it lay rose above the pavement here (0: none), the
    // depth of the cut made for the road; kept small (no slicing into hills).
    float cut = 0.0f;
    // A curve tighter than the design speed allows (a switchback): the
    // speed posted for it (km/h; 0 = none needed).
    float advisoryKmh = 0.0f;
};

struct Route {
    RouteSpec spec;
    std::vector<RouteSample> samples;
    float length = 0.0f;
    float halfWidth = 0.0f;          // kerb of the outer shoulder to the centre line
    float minRadius = 0.0f;          // the tightest curve its design speed allows
    float maxGrade = 0.0f;           // steepest slope allowed
    glm::vec2 min{0.0f}, max{0.0f};  // bounding box (with the half width)
    int parent = -1;                 // a ramp: the route it leaves or joins
    int joins = -1;                  // a system connector (R3): the route it joins (parent: the one it leaves)
    int legsRouted = 0;              // legs of the plan found over the land (LandRouter)
    int legsUnrouted = 0;            // legs that needed it but no way was found
    int legsCramped = 0;             // legs whose way comes too close to itself (kept for want of better)

    // The sample at distance s (clamped), interpolated.
    RouteSample at(float s) const;
};

// A railway line's plan (RoadPlan.cpp railPlan()): the intercity line;
// the El's lines come from shytown::elLines().
struct RailSpec {
    std::string name;
    std::string operatorName;
    float designSpeedKmh = 130.0f;
    std::vector<glm::vec2> map;                                 // control points, map units
    std::vector<std::pair<std::string, glm::vec2>> stations;    // name, near this map point
};

// A car ferry out to an island no road reaches (RoadPlan.cpp ferries()):
// from a dock on the mainland, at the end of its ferry road, to the
// island's pier (both piers are coast::Coast features). World metres as the
// islands are authored (growState() moves them), like RouteSpec::isles.
struct FerryLine {
    std::string name;
    std::string landing, pier;  // the docks' names, as coast::Coast has them
    glm::vec2 from{0.0f}, to{0.0f};
    float crossingMinutes = 0.0f;
    bool carsAboard = true;     // Snack Island takes no cars: foot and bikes only
};

struct Station {
    std::string name;
    glm::vec2 at{0.0f};
    float s = 0.0f;
    bool subway = false; // under the street (downtown subways)
};

// A railway: its track (a Route of kind Rail: samples with heights and
// forms; El lines up on their steel or down in their subways) and stations.
// Reserved in the plan for now; trains run in a later milestone.
struct RailLine {
    std::string name;
    std::string operatorName; // "Scamtrak" or "Constantly Tardy Authority"
    bool intercity = false;
    Route track;
    std::vector<Station> stations;
};

struct Interchange {
    std::string name;      // "The Tangle", "The Junction", or "<route> at <street>"
    glm::vec2 at{0.0f};    // world metres
    bool system = false;   // expressway to expressway (free flowing) vs onto a street
    int routeA = -1, routeB = -1; // routeB = -1 for a street
    float sA = 0.0f, sB = 0.0f;
    // A service interchange: the street it meets (0: a street running along Z
    // at x = streetAt, 1: along X at z = streetAt; world metres, its centre line).
    int streetAxis = -1;
    float streetAt = 0.0f;
};

class RoadNetwork {
public:
    explicit RoadNetwork(const World& world);

    const std::vector<Route>& routes() const { return m_routes; }
    const std::vector<Interchange>& interchanges() const { return m_interchanges; }
    const Route* find(const std::string& name) const;
    // The railways: Scamtrak's line round the island and the El's lines.
    const std::vector<RailLine>& rail() const { return m_rail; }
    // The island ferries (plan data; boats run with the water's boats later).
    // Ends in world metres, where the state lies now.
    static const std::vector<FerryLine>& ferries();

    // The hierarchy of the grid's streets: the strip on the low-Z side of
    // block column bx at grid line lineZ (runs along X), and the strip on the
    // low-X side of block row bz at grid line lineX (runs along Z).
    StreetClass classX(int bx, int lineZ) const;
    StreetClass classZ(int lineX, int bz) const;
    // Does this block have an alley through its middle? Which way does it run?
    bool alley(int bx, int bz, bool* alongX = nullptr) const;

    // The nearest route centre line to p within maxDistance.
    struct Hit {
        int route = -1;
        float s = 0.0f;
        float distance = 1e9f;
        glm::vec2 point{0.0f};
    };
    Hit nearest(glm::vec2 p, float maxDistance) const;
    // The route whose pavement edge is nearest p (distance past the edge,
    // negative on the pavement), other than `exclude`, from the block index.
    struct Edge {
        int route = -1;
        float distance = 1e9f;
        float deck = 0.0f; // that route's surface height there
        float street = 0.0f;
        bool sunk = false;
        glm::vec2 dir{1, 0};
    };
    Edge nearestEdge(glm::vec2 p, int exclude = -1) const;
    // Is p in one of the grid's street strips (not inside a block)? Which
    // way does the strip run (both in a crossing)?
    bool inStreetStrip(glm::vec2 p, bool* alongX = nullptr, bool* alongZ = nullptr) const;
    // A grid street over a city trench: it crosses on a slab (Bridge) where
    // there's room for a truck underneath and it crosses rather than runs
    // along the trench; otherwise it's closed off at the trench (Cut).
    enum class Over : uint8_t { None, Bridge, Cut };
    Over streetOverTrench(glm::vec2 p) const;
    // A city trench is dug below the lake's level: no water there (the
    // water plane has holes, the moving lake isn't drawn near one, and
    // nobody wades or drowns in one).
    bool dryBelowSea(glm::vec2 p) const;
    bool trenchNear(glm::vec2 p, float radius) const;

    // Is p on a route's pavement, or within `margin` metres of its edge
    // (margin up to kCorridorPad)? Trees, rocks and buildings keep off it.
    static constexpr float kCorridorPad = 34.0f;
    bool onCorridor(glm::vec2 p, float margin) const;
    // Does any route's corridor (pavement + margin) reach into this block's
    // ground (the block inside its roads)?
    bool blockOnCorridor(int bx, int bz, float margin) const;
    // The route segments (sample k to k + 1) that start inside block (bx, bz).
    struct SegRef {
        uint16_t route = 0;
        uint32_t k = 0;
    };
    void segmentsStartingIn(int bx, int bz, std::vector<SegRef>& out) const;
    // The ground's height at p once the roads' cuts and embankments are made
    // (h = the height before). World applies it to the island's height grid.
    float carve(glm::vec2 p, float h) const;

    // Shy Town's zero lines (Stake Street and Madcap Street in The Ring).
    static constexpr int kZeroLineX = shytown::kGridLineX + 43; // map x 688
    static constexpr int kZeroLineZ = shytown::kGridLineZ + 39; // map y 624

    // The plan itself (RoadPlan.cpp).
    static const std::vector<RouteSpec>& plan();
    static const std::vector<RailSpec>& railPlan();

private:
    void buildRoute(const RouteSpec& spec, std::vector<Route>& into);
    // The plan's points with every leg that would cut into the hills
    // replaced by a way over the land (LandRouter.h).
    std::vector<glm::vec2> followLand(const std::vector<glm::vec2>& pts, Route& route) const;
    void buildRail();
    void findInterchanges();
    void buildRamps();
    // R3: the expressway-to-expressway interchanges (cloverleafs where two
    // cross, directional T's where one ends on another), built as connector
    // ramps; routes ending on another are cut back to make room.
    void buildSystemInterchanges();
    // A connector over ground the roads dig away (a city trench beside it, a lower road
    // where they meet): carried on a slab with barriers, not left on the air.
    void liftOverTrenches();
    struct LanePoint {
        int route;
        float s;      // where on it
        float sign;   // travelling with increasing s (+1) or against (-1)
        float offset; // metres right of the centre line, for that travel direction
    };
    // One connector ramp from one carriageway to another: `lead` metres
    // alongside each end, a curve between (or the given points: a loop).
    bool addConnector(const std::string& name, LanePoint from, LanePoint to, float leadIn, float leadOut,
                      const std::vector<glm::vec2>& curve = {}, float handle = 0.42f, bool flyover = false);
    void trimRoute(int index, bool atStart, float length);
    void computeDecks(Route& route) const;
    void buildIndex();
    const std::vector<SegRef>* cell(int bx, int bz) const;
    StreetClass lineClass(int line, bool lineAlongX, int along) const;

    const World& m_world;
    std::vector<Route> m_routes;
    std::vector<Interchange> m_interchanges;
    std::vector<RailLine> m_rail;
    std::vector<glm::vec2> m_sunkPoints; // every few samples down in a trench
    std::vector<std::vector<SegRef>> m_cells; // per block: segments whose corridor reaches it
    int m_cellsPerSide = 0;
};

} // namespace sandbox::roads
