#pragma once
// The hero structures that come down as baked collapses (HeroBake.h), their
// shapes and how each one fails, the way real ones do:
//
//   CoolingTower  Kaskaw Point's 150 m hyperbolic shells. Cut the legs on one
//                 side and the shell sinks and leans into its own skirt, the
//                 concrete crumbling from the bottom up as it meets the
//                 ground (the classic cooling-tower demolition: the top
//                 comes almost straight down, the base disappears first).
//   PlantStack    the plant's 76 m concrete vent stack, and
//   Smokestack    the old brick chimneys of the industrial districts: they
//                 fall like a tree, hinging on the side that was cut, and
//                 break in the air a third to half way up as the bending gets
//                 too much (real chimneys almost never land in one piece).
//   WaterTower    steel tank on four legs: the legs on one side buckle, the
//                 top-heavy tank tips over them, and bursts where it lands.
//
// Each is baked once in its own frame (base at the origin, falling toward +X)
// and turned toward whatever brought it down when it's played.

#include "destruction/HeroBake.h"

#include <redline/MeshBuilder.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::destruction {

// Heroes' ids start here ("HERO"): the plant's towers are 1 and 2, its stack 3, the rest from 0x100.
constexpr uint64_t kHeroIdBase = 0x4845524F00000000ull;

enum class HeroKind : uint8_t { CoolingTower, PlantStack, Smokestack, WaterTower, Count };
const char* heroName(HeroKind k);      // "cooling tower"
const char* heroFile(HeroKind k);      // "collapses/cooling_tower.hero" (relative to assets/)
float heroHeight(HeroKind k);          // metres
float heroRadius(HeroKind k);          // footprint radius (metres)

// The structure in its own frame, cut into the pieces it breaks into.
struct HeroModel {
    std::vector<ConvexCell> cells;     // world-of-the-model (base at the origin)
    std::vector<glm::vec3> colours;
    std::vector<StructMat> mats;
};
HeroModel heroModel(HeroKind k);

// Bakes a collapse (minutes of CPU: tools/bake/BakeHeroes.cpp). `log` gets a line of numbers.
HeroBake bakeHero(HeroKind k, uint32_t seed, std::string* log = nullptr);

// The intact structure as a mesh (for the kinds the city doesn't bake itself:
// smokestacks and water towers) in the model frame.
void buildHeroIntact(redline::MeshBuilder& mb, HeroKind k);
// The photo texture that paints a hero piece's skin, and the tint to put under
// it (textures carry their own colour: brick gets a near-white tint).
struct HeroSkin {
    int texture = -1;
    glm::vec3 tint{1.0f};
    redline::Material material = redline::Material::Concrete;
};
HeroSkin heroSkin(StructMat mat, const glm::vec3& colour);
// Its solid parts (model frame): boxes as centre + half size (axis-aligned).
void heroColliders(HeroKind k, std::vector<std::pair<glm::vec3, glm::vec3>>& out);

} // namespace sandbox::destruction
