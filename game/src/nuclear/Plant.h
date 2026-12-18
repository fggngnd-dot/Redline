#pragma once
// Kaskaw Point Nuclear Generating Station: the plant on the shore east of
// Shy Town that feeds the eleven substations (power/). Laid out like the
// real Illinois two-unit plants it parodies (Byron, Braidwood): two
// hyperbolic natural-draft cooling towers ~150 m tall, two pressurised-water
// reactors in steel-lined concrete containments with turbine halls beside
// them, an auxiliary and control building between, the emergency diesel
// generators, a switchyard where the lines leave, a vent stack, and a
// double fence with one gate.
//
// And Unit 0: an older, smaller reactor in the corner behind its own fence,
// on no blueprint (the Blackout Sequence unseals it). It is the one that can
// melt down (nuclear/Reactor.h), so it is drawn by NuclearView, not baked
// into the city like the rest.

#include "World.h"

#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <vector>

namespace sandbox::nuclear {

struct PlantLayout {
    bool valid = false;
    glm::vec2 min{0.0f}, max{0.0f}, centre{0.0f}; // the site inside its fence (world X/Z)
    float ground = 0.0f;                          // the graded site's height

    // Cooling towers (hyperboloids of revolution).
    glm::vec2 towers[2];
    float towerBaseR = 62.0f, towerThroatR = 36.0f, towerTopR = 39.0f, towerHeight = 150.0f, towerThroatAt = 0.78f;
    float towerSkirt = 10.0f; // the open ring of legs the air comes in under

    // Units 1 and 2: containment cylinder + dome, turbine hall beside it.
    glm::vec2 units[2];
    float containR = 21.0f, containH = 46.0f, domeRise = 16.0f;
    glm::vec2 turbine[2];
    glm::vec2 turbineHalf{62.0f, 24.0f};
    float turbineH = 34.0f;

    glm::vec2 aux{0.0f}, auxHalf{30.0f, 34.0f}; // auxiliary + control building
    float auxH = 26.0f;
    glm::vec2 stack{0.0f};
    float stackR = 2.6f, stackH = 76.0f;
    glm::vec2 diesel{0.0f}, dieselHalf{24.0f, 9.0f}; // emergency diesel generators (4)
    float dieselH = 9.0f;
    glm::vec2 switchyardMin{0.0f}, switchyardMax{0.0f};
    glm::vec2 gate{0.0f}; // the gap in the south fence
    float gateHalf = 9.0f;
    glm::vec2 gatehouse{0.0f};

    // Unit 0 (drawn by NuclearView).
    glm::vec2 unit0{0.0f};
    float unit0R = 13.0f, unit0H = 12.0f, unit0DomeRise = 9.0f;
    glm::vec2 unit0FenceHalf{34.0f, 30.0f};
    glm::vec2 unit0Annex{0.0f}, unit0AnnexHalf{9.0f, 6.0f};
    float unit0AnnexH = 7.0f;
};

const LandmarkPlacement* plantPlacement(const World& world);
PlantLayout plantLayout(const World& world);
PlantLayout plantLayout(const World& world, const LandmarkPlacement& l);

// The plant baked into the city (Landmarks.cpp / WorldMeshes.cpp). With a clip
// rectangle, only the parts whose middle is inside it (the chunk being built),
// so each chunk's collision holds what stands on it.
void buildPlant(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& l, bool far, const glm::vec2* clipLo = nullptr,
                const glm::vec2* clipHi = nullptr);

// Unit 0's building: 0 intact, 1 its roof and upper walls blown out (the hydrogen explosion).
redline::MeshData buildUnit0(const PlantLayout& p, int state);
// Solid boxes for Unit 0 and its fence (world), for the collision.
void unit0Colliders(const PlantLayout& p, std::vector<redline::Bounds>& out);

// Where the towers' plumes leave (world), for the steam (NuclearView).
glm::vec3 towerTop(const PlantLayout& p, int tower);

} // namespace sandbox::nuclear
