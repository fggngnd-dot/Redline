#pragma once
// Building blocks for the underground sites' geometry (UndergroundMeshes.cpp,
// UndergroundCity.cpp): rooms as shells with holes, solids, stairs, ladders,
// the paints, and props from the Blender kit (tools/blender/make_underground_kit.py).

#include "underground/Underground.h"
#include "World.h"

#include <cstdint>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Neon.h>
#include <string>
#include <vector>

namespace sandbox::underground::build {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

constexpr float kPi = 3.14159265f;
constexpr float kLanternFlame = 0.112f; // the kit lantern's flame, above its foot
inline const glm::vec3 kDado{0.36f, 0.46f, 0.39f};
inline const glm::vec3 kCream{0.78f, 0.76f, 0.66f};
inline const glm::vec3 kRawConcrete{0.62f, 0.61f, 0.58f};
inline const glm::vec3 kFloorGrey{0.50f, 0.50f, 0.48f};
inline const glm::vec3 kSteel{0.32f, 0.34f, 0.33f};
inline const glm::vec3 kOlive{0.24f, 0.26f, 0.18f};
inline const glm::vec3 kWood{0.42f, 0.44f, 0.50f}; // (the wood texture is orange: tinted cool it reads as oak)

struct Paint {
    glm::vec3 wallLow = kDado, wallHigh = kCream, floor = kFloorGrey, ceiling = kCream;
    float dado = 1.2f; // above the floor
    int wallTex = -1, floorTex = -1;
    Material material = Material::Plain;
};

void faceQuad(MeshBuilder& mb, glm::vec3 p00, glm::vec3 p10, glm::vec3 p11, glm::vec3 p01, const glm::vec3& normal,
              const glm::vec3& colour, Material m);

void shell(MeshBuilder& mb, const Box& room, const std::vector<Box>& openings, const Paint& paint, bool outward = false,
           unsigned skipFaces = 0);

void reveal(MeshBuilder& mb, const Box& o, const glm::vec3& colour, int tex);

void solid(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, const glm::vec3& colour, Material m = Material::Plain, int tex = -1);

void cylinderAlong(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& colour, Material m, int seg = 10);

void flight(MeshBuilder& mb, float x0, float x1, float zTop, float yTop, float dirZ, int treads, float riser, float tread,
            float thick, const glm::vec3& colour, int tex);

void ladder(MeshBuilder& mb, glm::vec3 base, glm::vec3 across, float height, const glm::vec3& colour);

const MeshData* kitMesh(const std::string& name);

// A site's extent: every room and hole.
void finishSite(Site& s);
// The city's hand-placed sites (UndergroundCity.cpp), made once per world.
std::vector<Site> makeCitySites(const World& w);
// Their rooms and fittings (UndergroundCity.cpp), in the site's frame.
void buildSpeakeasy(MeshBuilder& mb, const World& w, const Site& s, bool far);
// The freight tunnels under The Ring (UndergroundFreight.cpp): one site per junction.
std::vector<Site> makeFreightTunnels(const World& w);
void buildFreightTunnel(MeshBuilder& mb, const World& w, const Site& s, bool far);
// The abandoned missile magazine under the lakefront park (UndergroundBattery.cpp).
std::vector<Site> makeBatterySites(const World& w);
void buildBattery(MeshBuilder& mb, const World& w, const Site& s, bool far);
// The kit's other parts for the city's cellars.
inline const glm::vec3 kBrick{0.62f, 0.50f, 0.44f};
inline const glm::vec3 kBrass{0.46f, 0.35f, 0.17f};

// Turns a kit item's front (+z) to look along `facing` (level).
glm::mat3 facingTurn(glm::vec3 facing);

// Puts one kit item down at `at` (its foot), front toward `facing`. False if the kit isn't there.
bool prop(MeshBuilder& mb, const std::string& name, glm::vec3 at, glm::vec3 facing = {0, 0, 1});

// `goods`: 0 a shelter's stores (cans, tins, cartons), 1 home canning (jars), 2 a shop's back room:
// a jumble of cases, sacks, tins, bottles and a few jars, with gaps, and dust on the bare boards.
enum Goods { kStores = 0, kJars = 1, kMixed = 2 };
void shelves(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, int levels, uint64_t seed, int goods, glm::vec3 facing);

void bunk(MeshBuilder& mb, glm::vec3 lo, float length, float depth, int tiers, uint64_t seed);

void tubeFitting(MeshBuilder& mb, const Lamp& l);

// Painted letters by hand (UndergroundFreight.cpp): single strokes laid on a wall facing `normal`,
// `centre` their foot, wobbling, thick and thin, a few drips.
void paint(MeshBuilder& mb, glm::vec3 centre, glm::vec3 normal, const std::string& text, float height, const glm::vec3& colour,
           redline::neon::Lettering style = redline::neon::Lettering::Block);

} // namespace sandbox::underground::build
