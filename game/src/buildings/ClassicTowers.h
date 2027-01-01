#pragma once
// Shy Town's three classic towers made walk-in (interiors milestone I9):
//
//   * John Handcuff Tower: the tapering black tower with the X braces. A
//     double-height lobby; the sky lobby on 44 with the city's highest indoor
//     pool; "Handcuff 94", the observatory, with the Lean (windows that tip
//     you out over Michigan... over the Mile, 30 degrees); and the
//     Sigh-nature Room restaurant on 95. Two express cars at 9.1 m/s, the
//     real tower's 1,800 ft a minute.
//   * Tribulation Tower: the gothic newspaper tower. The Hall of Words lobby,
//     the newsroom of the Shy Town Tribulation on 3, and the Lantern, a
//     private club room inside the buttressed crown.
//   * The Wriggly Building: white terracotta on the river. Its lobby, an ad
//     agency on 11, and the clock room behind the four lit faces, where you
//     read the time backwards.
//
// Each tower's walkable storeys are bands cut out of its massing
// (Landmarks.cpp keeps the look and skips the bands); this file builds what
// is in the bands (slabs with the lift hole, glass or stone skins, the lift
// core, counters), the lifts' layout for TowerSystem, the glass and the
// colliders. Interior dressing: interiors/LandmarkInteriors.cpp.
// Untested on Windows until vvslov plays it.

#include "buildings/WheeliesTower.h"

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::buildings {

enum class Skin : uint8_t {
    Glass,   // floor-to-ceiling glass between thin mullions (Handcuff)
    Stone,   // stone piers with tall windows between, a sill and a head (Tribulation, Wriggly)
    Blind,   // solid walls (the clock room: lit by the clock faces)
    Octagon, // the Lantern: eight stone-framed lancet windows
};

struct LobbyDoor {
    int face = 2;        // 0 north (-Z), 1 east (+X), 2 south (+Z), 3 west (-X)
    float along = 0.0f;  // middle of the opening along the face (local x for N/S faces, z for E/W)
    float width = 2.4f;
    float height = 3.0f;
};

struct Storey {
    const char* label = "";      // the lift panel's word
    float y0 = 0.0f, y1 = 3.5f;  // its floor and its ceiling, above the street
    glm::vec2 lo0{0.0f}, hi0{0.0f}, lo1{0.0f}, hi1{0.0f}; // the skin's footprint at y0 and y1 (local)
    glm::vec2 slabLo{0.0f}, slabHi{0.0f};                 // the floor slab (local); defaults to lo0..hi0
    float octR0 = 0.0f, octR1 = 0.0f;                      // Octagon: radius at y0, y1
    Skin skin = Skin::Glass;
    std::vector<LobbyDoor> doors;
    int openFace = -1;           // a face whose glass is left out over a span (the Lean's units fill it)
    glm::vec2 openSpan{0.0f};    // local z (E/W faces) or x (N/S faces) from..to
    int floorTexture = -1;       // Surfaces id (marble, wood, floorTiles...)
    glm::vec3 floorTint{1.0f};
    glm::vec3 light{1.0f, 0.92f, 0.8f};
};

struct ClassicSpec {
    LandmarkId id = LandmarkId::None;
    std::vector<Storey> storeys;
    glm::vec2 core{0.0f};     // middle of the lift group (local)
    int cars = 1;
    float carPitch = 3.2f;    // between cars' middles
    ElevatorMotion motion;
    const char* bankName = "";
};

bool isClassicTower(LandmarkId id);
const ClassicSpec& classicSpec(LandmarkId id);
const LandmarkPlacement* classicPlacement(const World& world, LandmarkId id);
const TowerLayout& classicLayout(const World& world, LandmarkId id);

// The heights (above the street) the massing leaves open for the storeys, merged, with their slabs.
std::vector<glm::vec2> classicGaps(LandmarkId id);
// The lift hole through slabs and caps (local rect).
void classicHole(LandmarkId id, glm::vec2& lo, glm::vec2& hi);

// Massing helpers for Landmarks.cpp: a tapered tube's four sides (no caps) from
// y0 to y1, skipping the gaps; a flat cap at y (facing up) with the lift hole cut.
void sidesExcept(redline::MeshBuilder& mb, glm::vec2 lo0, glm::vec2 hi0, glm::vec2 lo1, glm::vec2 hi1, float y0, float y1,
                 const std::vector<glm::vec2>& gaps, float base, const glm::vec3& color, redline::Material m);
void capWithHole(redline::MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float y, glm::vec2 holeLo, glm::vec2 holeHi,
                 const glm::vec3& color, redline::Material m, bool up = true);

// The storeys' structure and finishes (the landmark's chunk geometry, near only).
void buildClassicStoreys(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site);
redline::MeshData classicGlass(const World& world, LandmarkId id);
void classicColliders(const World& world, LandmarkId id, std::vector<redline::Bounds>& out);

} // namespace sandbox::buildings
