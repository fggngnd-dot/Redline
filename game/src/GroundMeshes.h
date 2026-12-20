#pragma once
// Geometry for the land itself and what's built across it: natural ground
// draped over the hills, country roads, bridges, the river walls, the El,
// and the far-off island seen from anywhere (the "horizon" mesh).

#include "Signs.h"
#include "World.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>

namespace sandbox {

// Ground height used by every mesh: the island's heights, with the walled
// city river cut cleanly (straight down at its walls).
float groundAt(const World& world, glm::vec2 p);
// Bare, worn patches of flat ground (0..1): the terrain shader shows dirt
// there that goes to mud after rain, and the meadow grass thins over them.
// The same noise as the shader's (valueNoise over hash12), so they line up.
float bareGroundAt(const World& world, glm::vec2 p);
// Ground soft enough to take a print (trees T13): mud (the wet hollows the
// shader turns to mud, ploughed fields after rain, marsh, the rivers' stony
// banks) or sand (beaches, dunes). `wet`: the weather's ground wetness 0..1.
// Open ground only: the caller keeps roads and pavements out.
struct SoftGround {
    float mud = 0.0f;   // 0..1
    float sand = 0.0f;  // 0..1
    float depth = 0.0f; // m a foot or tyre sinks (deeper prints take longer to heal)
    bool damp = false;  // sand: wet sand by the water (crisp prints) rather than loose dry sand
};
SoftGround softGroundAt(const World& world, glm::vec2 p, float wet);

struct TerrainOptions {
    int baseLayer = -1;      // texture of the ground (default: grass)
    float maxHeight = 1e9f;  // keep the ground below this (under bridge decks)
    bool skipDeepWater = true;
    bool paved = false;      // riverwalks: paving, no sand
    bool sand = true;        // sand by the water (off for lawns that run down to it)
};

// The El's steel (shared with destruction/Spans.cpp, which brings spans down):
// the girders' top, the columns' offset from the strip's centre line, and the
// bents (column pairs) along a strip that starts at a0: 4 of them, 16 m apart.
constexpr float kElSteelTop = 7.2f;
constexpr float kElColumnOffset = 7.35f;
inline float elBentAt(float a0, int k) { return a0 + 8.0f + 16.0f * float(k); }
// Does the El strip of cell (bx, bz) along `axis` (0: its low-Z side, along X) have a station on it?
bool elStationAt(const World& world, int bx, int bz, int axis);

// Natural ground over a rectangle, nx by nz cells.
void terrainPatch(redline::MeshBuilder& mb, const World& world, glm::vec2 lo, glm::vec2 hi, int nx, int nz,
                  const TerrainOptions& options = {});

// Concrete walls (and railings) along the walled river, inside a rectangle.
void riverWalls(redline::MeshBuilder& mb, const World& world, glm::vec2 lo, glm::vec2 hi, float top, bool railing);

// A box from a to b (on the ground plane), halfWidth to each side, between heights y0 and y1.
void orientedBox(redline::MeshBuilder& mb, glm::vec2 a, glm::vec2 b, float halfWidth, float y0, float y1,
                 const glm::vec3& color, redline::Material material);

// A sign panel: corners counter-clockwise from the bottom left, seen from the front.
void signQuad(redline::MeshBuilder& mb, const glm::vec3& bl, const glm::vec3& br, const glm::vec3& tr,
              const glm::vec3& tl, const SignRef& sign);
// A sign on a wall: centred at `centre`, facing `normal` (horizontal), `height` tall.
void wallSign(redline::MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& normal, float height,
              const SignRef& sign, float maxWidth = 1e9f);

// Natural ground over a rectangle at the usual detail: paved, fine and
// walled beside the city river, otherwise grass, sand and rock.
void naturalGround(redline::MeshBuilder& mb, const World& world, glm::vec2 lo, glm::vec2 hi, bool far);

// A conifer (for the hills and mountains), base on the ground.
void conifer(redline::MeshBuilder& mb, const glm::vec3& base, float height, uint64_t seed, bool far);

// The ground strip pieces of one grid cell: the intersection at its low
// corner and the road strips along its low-X and low-Z sides. Roads,
// bridges, natural ground, and the El above them.
void cellGround(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool far);

// The whole island, coarse, for the distance (drawn as a horizon instance:
// see MeshInstance::params). Built once.
redline::MeshData buildHorizonTerrain(const World& world);
// The sea, the lake and the rivers: one big sheet of water at sea level.
redline::MeshData buildWaterPlane(const World& world);

// The moving lake surface round the camera (look step 13): a disc 290 m
// across of rings, fine near the middle and coarser outward, centred on
// (0, 0, 0). Drawn at the camera on the water level with params.w flags
// 16 + 512, the shaders move it with the wind's waves; at its edge it
// settles to the flat water plane.
redline::MeshData buildWavePatch();

} // namespace sandbox
