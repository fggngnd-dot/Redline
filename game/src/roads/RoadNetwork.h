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
};

struct RouteSample {
    glm::vec2 p{0.0f};    // world metres
    glm::vec2 dir{1, 0};  // unit tangent
    float s = 0.0f;       // distance along the route (metres)
    float ground = 0.0f;  // the island's height under the centre line
    float height = 0.0f;  // the road surface's height
    float curvature = 0.0f; // 1 / radius (0 on straights)
    RouteForm form = RouteForm::AtGrade;
};

struct Route {
    RouteSpec spec;
    std::vector<RouteSample> samples;
    float length = 0.0f;
    float halfWidth = 0.0f;          // kerb of the outer shoulder to the centre line
    float minRadius = 0.0f;          // the tightest curve its design speed allows
    float maxGrade = 0.0f;           // steepest slope allowed
    glm::vec2 min{0.0f}, max{0.0f};  // bounding box (with the half width)

    // The sample at distance s (clamped), interpolated.
    RouteSample at(float s) const;
};

struct Interchange {
    std::string name;      // "The Tangle", "The Junction", or "<route> at <street>"
    glm::vec2 at{0.0f};    // world metres
    bool system = false;   // expressway to expressway (free flowing) vs onto a street
    int routeA = -1, routeB = -1; // routeB = -1 for a street
    float sA = 0.0f, sB = 0.0f;
};

class RoadNetwork {
public:
    explicit RoadNetwork(const World& world);

    const std::vector<Route>& routes() const { return m_routes; }
    const std::vector<Interchange>& interchanges() const { return m_interchanges; }
    const Route* find(const std::string& name) const;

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

    // Shy Town's zero lines (Stake Street and Madcap Street in The Ring).
    static constexpr int kZeroLineX = shytown::kGridLineX + 43; // map x 688
    static constexpr int kZeroLineZ = shytown::kGridLineZ + 39; // map y 624

    // The plan itself (RoadPlan.cpp).
    static const std::vector<RouteSpec>& plan();

private:
    void buildRoute(const RouteSpec& spec);
    void findInterchanges();
    StreetClass lineClass(int line, bool lineAlongX, int along) const;

    const World& m_world;
    std::vector<Route> m_routes;
    std::vector<Interchange> m_interchanges;
};

} // namespace sandbox::roads
