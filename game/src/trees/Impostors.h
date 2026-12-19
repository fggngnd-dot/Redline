#pragma once
// Far trees as impostors: a picture of each prepared tree, taken from three
// sides, put on three upright cards crossing at its trunk (a "billboard
// cross"). From 160 m out a tree is 12 triangles that still shows its own
// crown (pine tiers, an oak's spread, a birch's gold in October) instead of a
// jagged cone.
//
// The pictures are taken by the game when it starts (no files to ship): a
// small software rasterizer draws each species x variant's full tree, leaf
// cards cut out by the leaf atlas's outline, straight onto an atlas per
// season (colour, normal map and outline), which goes into the texture
// library like any other texture set. The trees' own vertex colours carry
// the crown's shading (inner leaves darker), so the cards light like the
// real trees do: Material::Leaves, lit from both sides, sun glowing through.

#include "trees/Species.h"
#include "trees/TreeSpots.h"

#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

namespace sandbox::trees {

// Three views a tree, at 0, 60 and 120 degrees round it.
constexpr int kImpostorViews = 3;

// Seasons share pictures: 4 looks (spring and summer green, early fall,
// peak fall, late fall and winter bare), each a quarter of one 2048 x 2048
// sheet (one texture set: the library has room for 128).
constexpr int kImpostorLooks = 4;
int impostorLook(Season season);

// Draws the sheet from the leaf atlas's pixels (the texture set
// Surfaces::leaves), one thread a look. Pure CPU: tests call it too.
// `bakeMs` (optional) gets how long it took.
redline::TextureLayerDesc bakeImpostorAtlas(const redline::TextureLayerDesc& leaves, double* bakeMs = nullptr);

// Bakes the sheet and adds it to the library (after registerSurfaces, which
// adds the leaf atlas). From then on buildTree's level 2 is the impostor.
void registerImpostors(redline::TextureLibrary& library);
bool impostorsReady();
int impostorLayer();

// The three crossed cards for a species and variant in a season (in the
// tree's own space, foot of the trunk at the origin), painted with `layer`.
void impostorCards(redline::MeshBuilder& mb, Species species, int variant, int layer, Season season);

// Share of a cell's pixels the tree covers (tests: every picture has a tree in it).
float impostorCoverage(const redline::TextureLayerDesc& atlas, Season season, Species species, int variant, int view);

} // namespace sandbox::trees
