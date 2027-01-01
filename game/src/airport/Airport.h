#pragma once
// Kaskaw International Airport ("KIA", map milestones 8 to 10): the state's
// gateway, a hub on Miami International's scale (four runways, 132 gates in
// four terminals) on a fill pad at the drained north edge of the Neverglades,
// south-east of Shy Town, grown out over the head of Loose Change Bay.
// Lore: the pad was dredged out of the glades in the 1960s for a "jetport"
// that was going to be the biggest in the world; the 1990s fill finished it.
//
// Everything is axis-aligned (runways 09/27 and 10/28, east-west), laid out
// once from the pad (Island.h kAirportBoxes) as boxes and flat pieces, then
// cut along the world's block grid so each chunk builds (and collides with)
// its own share:
//   runways 09L/27R (3.25 km), 09C/27C (4 km), 09R/27L (2.25 km) and 10/28
//     (2.62 km): asphalt with shoulders and blast pads (yellow chevrons),
//     edge and centre lines, threshold piano keys, designators, touchdown
//     zone and aiming point bars; edge, threshold and end lights, approach
//     light bars, PAPIs, localizer arrays, windsocks;
//   taxiways A to F, their exits and cross links: yellow centre lines, edge
//     lines, blue edge lights, holding position marks and signs;
//   aprons with gate lead-in lines; four glass terminals with piers and jet
//     bridges at every gate (Terminal 1 domestic, Terminal 2 international
//     wide-bodies, Terminal 3 west midfield, the South Terminal), control
//     tower, parking garages and lot, the people mover, the cargo city,
//     maintenance hangars, three fire stations (ARFF), a fuel farm, the
//     landside roads and their gates, and a perimeter fence.
// The aircraft and air traffic belong to the aircraft and skies threads:
// runways(), gates(), taxiNodes() and hangars() give them the layout.

#include <redline/MeshBuilder.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {

class World;

namespace airport {

struct Runway {
    std::string name;      // "09L/27R"
    glm::vec2 west, east;  // threshold centres (world x/z); no displaced thresholds
    float width;           // paved width, metres
    // The aiming point (300 m in) for landings from each end, where a 3 degree
    // glide path meets the runway, and each end's magnetic-style heading.
    glm::vec2 touchdownWest() const { return west + glm::vec2(300.0f, 0.0f); } // landing 09 (eastbound)
    glm::vec2 touchdownEast() const { return east - glm::vec2(300.0f, 0.0f); } // landing 27 (westbound)
    float headingWest() const { return 90.0f; }  // degrees clockwise from north (-z): landing from the west end
    float headingEast() const { return 270.0f; }
};

// The taxi routes as a graph: nodes along the taxiways, the holding position
// before each runway entry, the runway entry on its centre line, each gate's
// stand and each hangar's door.
struct TaxiNode {
    enum Kind : int { Taxiway, Hold, RunwayEntry, Gate, Hangar, Helipad };
    glm::vec2 p;
    Kind kind = Taxiway;
    int ref = -1; // RunwayEntry/Hold: runway index; Gate: gates() index; Hangar: hangars() index
};
struct TaxiEdge {
    int a, b;
    std::string name; // "A", "B", "A3" (an exit), "lane", "lead-in"
};

struct HangarDoor {
    glm::vec2 centre;  // middle of the door opening, on the ground
    float width, height;
    glm::vec2 facing;  // out of the hangar
};

struct Gate {
    glm::vec2 stand;   // where an aircraft's nose wheel stops
    glm::vec2 facing;  // its nose points this way (toward the pier)
    std::string name;  // "B4"
};

class Airport {
public:
    explicit Airport(const World& world);

    static constexpr const char* kName = "Kaskaw International Airport";
    static constexpr float kPadY = 0.6f; // the fill pad's level (Island::airportPad)

    // Inside the airport pad (plus `margin` metres).
    static bool inside(glm::vec2 p, float margin = 0.0f);

    const std::vector<Runway>& runways() const { return m_runways; }
    const std::vector<Gate>& gates() const { return m_gates; }
    const std::vector<TaxiNode>& taxiNodes() const { return m_nodes; }
    const std::vector<TaxiEdge>& taxiEdges() const { return m_edges; }
    // The holding positions (indices into taxiNodes()).
    std::vector<int> holdPoints() const;
    const std::vector<HangarDoor>& hangars() const { return m_hangars; }
    glm::vec2 helipad() const { return m_helipad; }
    glm::vec3 towerCab() const { return m_towerCab; } // centre of the cab's glass, world
    int pieceCount() const { return int(m_prims.size()); }
    // The plan for maps: pavement and building footprints (world x/z).
    struct MapRect {
        glm::vec2 lo, hi;
        int kind; // 0 runway, 1 taxiway, 2 apron/road/lot, 3 building
    };
    std::vector<MapRect> mapPlan() const;

    // Everything standing in block (bx, bz)'s cell. `collision`: only what
    // something could bump into (no paint or lights).
    void buildForBlock(redline::MeshBuilder& mb, int bx, int bz, bool far, bool collision) const;

private:
    enum Flag : int {
        Flat = 1,      // a flat piece (quadXZ at hi.y): pavement, paint
        Detail = 2,    // left out of the far layer
        NoCollide = 4, // left out of collision
        Emissive = 8,  // a light (Material::Emissive)
        Cyl = 16,      // an upright cylinder: lo.xz = centre, hi.x = radius (not cut)
        Quad = 32,     // a flat four-cornered piece at hi.y (q), not cut: chevrons, diagonals
    };
    struct Prim {
        glm::vec3 lo, hi;
        glm::vec3 colour;
        int material; // redline::Material
        int texture;  // surface layer, -1 none
        int flags;
        glm::vec2 q[4]{}; // Quad: corners, counter-clockwise seen from above
    };
    void layout(const World& world);
    void runway(const World& world, const Runway& r, float shoulder);
    void stripe(glm::vec2 a, glm::vec2 b, float width, glm::vec3 colour, float y, int extra = 0);
    void flat(glm::vec2 lo, glm::vec2 hi, float y, glm::vec3 colour, int material, int texture, int extra = 0);
    void solid(glm::vec3 lo, glm::vec3 hi, glm::vec3 colour, int material, int texture, int extra = 0);
    void quad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, float y, glm::vec3 colour, int extra = 0);
    void lamp(glm::vec2 at, glm::vec3 colour, float baseY, float h = 0.35f, float r = 0.18f);
    void post(glm::vec2 at, float baseY, float topY, float r, glm::vec3 colour);
    void index(const World& world);

    std::vector<Runway> m_runways;
    std::vector<Gate> m_gates;
    std::vector<Prim> m_prims;
    std::vector<TaxiNode> m_nodes;
    std::vector<TaxiEdge> m_edges;
    std::vector<HangarDoor> m_hangars;
    glm::vec2 m_helipad{0.0f};
    glm::vec3 m_towerCab{0.0f};
    // Each terminal's taxilanes: their x, the taxiway north of the gates and
    // (or 1e9) the one south of them, where the north gates end and the south begin.
    struct LaneSet {
        std::vector<float> xs;
        float north, south, split;
    };
    std::vector<LaneSet> m_laneSets;
    std::vector<int> m_gateTerminal; // per gate: its terminal (m_laneSets index)
    void taxiGraph();
    struct Cut {
        int prim;
        glm::vec2 lo, hi; // the part of it in this cell
    };
    std::unordered_map<int, std::vector<Cut>> m_byBlock;
    int m_blocksPerSide = 0;
};

} // namespace airport

} // namespace sandbox
