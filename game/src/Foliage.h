#pragma once
// Trees built for real: a bark-textured trunk that forks into limbs and
// branches, with the leaves on "cards": small quads carrying a picture of a
// cluster of leaves (or a spray of pine needles), cut out along the leaves'
// outlines so light and shadow come through the gaps. Hundreds of cards
// overlap into a full, ragged crown.
//
// The leaf pictures are drawn by the game itself when it starts (no files
// to download), in a 2 x 2 atlas: two kinds of broad leaves, pine needles,
// and small dense leaves for bushes.

#include <cstdint>
#include <glm/vec3.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

namespace sandbox {

// Draws the leaf atlas (colour, normal and outline maps). registerSurfaces
// adds it to the texture library as Surfaces::leaves.
redline::TextureLayerDesc leafAtlas();
// Spring S9: flowering street trees' blossom (white-painted; tinted per tree).
redline::TextureLayerDesc blossomAtlas();

// The street and park trees baked into the world's chunks follow the calendar
// (winter S7): bare from December to the end of March, leafing out in April,
// turning in October, mostly down by late November. 1..12; 0 = always summer
// (the default: tests and tools that build chunks without a date).
void setStreetTreeMonth(int month);
int streetTreeMonth();
// Which look the street trees have for a month (0 summer, 1 spring, 2 early
// fall, 3 peak fall, 4 late fall, 5 bare): when it changes, the chunks are
// built again.
int streetTreePhase(int month);

// A broad-leaved tree (street tree, park tree) standing at `base`.
// size: 1 = a typical 8-10 m street tree. sparse: fewer cards (rural woods).
// far: a light version for distant chunks.
void broadleafTree(redline::MeshBuilder& mb, glm::vec3 base, uint64_t seed, float size, bool far, bool sparse = false);

// A pine / spruce `height` metres tall.
void coniferTree(redline::MeshBuilder& mb, glm::vec3 base, float height, uint64_t seed, bool far);

// What one species of tree looks like (trees/Species.cpp fills these in for
// Kaskaw's species and seasons). All sizes are for the tree built at
// `height` metres; copies are scaled from there.
struct SpeciesLook {
    bool conifer = false;
    float height = 12.0f;
    // Broad-leaved trees.
    float clearTrunk = 0.3f;   // the bare trunk under the crown, as a share of the height
    float crownWidth = 0.32f;  // crown radius / height
    float crownSquash = 0.85f; // the crown's vertical radius / its horizontal one
    float crownFlare = 0.0f;   // >0 wider toward the top (vase, spreading oak); <0 narrower (oval, column)
    float leader = 0.5f;       // 1 = one trunk up through the crown (maple, birch); 0 = forks into big limbs (oak, cottonwood)
    int limbs = 5;             // main limbs
    float limbRise = 0.8f;     // how steeply they climb (0 flat, 1.5 steep)
    float trunkGirth = 1.0f;   // x the usual trunk radius
    float lean = 0.15f;        // how far the trunk may lean (metres at the crown)
    float density = 1.0f;      // leaf cards x
    float cardSize = 1.2f;     // metres
    int leafCell = 0;          // leaf atlas cell: 0 fresh broad leaves, 1 dark glossy, 2 needles, 3 small dense
    bool bare = false;         // winter: no leaves on a broad-leaved tree
    float leafShare = 1.0f;    // late autumn: some leaves gone already (0..1)
    glm::vec3 leafTint{1.0f};  // multiplies the leaf picture (season colours)
    glm::vec3 leafTint2{1.0f}; // a second colour mixed in leaf by leaf (autumn's patchiness)
    glm::vec3 barkTint{1.0f};
    bool paleBark = false;     // birch: chalk-white bark with dark marks (no bark texture)
    bool pineBark = false;     // the pine bark texture instead of the broadleaf one
    // Conifers.
    float coniferWidth = 0.22f; // branch reach at the bottom / height
    float droop = 0.25f;        // branch tips hang (share of the branch's length)
    float whorlGap = 0.06f;     // between whorls, share of the height
    float tierSkip = 0.0f;      // chance a whorl is missing (white pine's open tiers)
    float topRound = 0.0f;      // 0 a spire .. 1 a flattened, windswept top (old white pine)
    float sprayWidth = 0.42f;   // needle spray width / branch length
    float sprayDark = 1.0f;     // needle colour x
    float coniferClear = 0.0f;  // bare trunk under the lowest branches, share of the height (old pitch pine)
    // Both.
    float windswept = 0.0f;     // salt-pruned: crown pushed to +x and cut back on the windward side, top sheared flat
    int propRoots = 0;          // red mangrove: arching stilt roots from the trunk down into the mud
};

// One tree of a species at `base`. lod 0 the full tree, 1 a light one (a
// few big cards), 2 the distant shape (a few dozen triangles).
void speciesTree(redline::MeshBuilder& mb, glm::vec3 base, const SpeciesLook& look, uint64_t seed, int lod);

// A round bush about `radius` metres across.
void bush(redline::MeshBuilder& mb, glm::vec3 base, float radius, uint64_t seed, glm::vec3 tint = glm::vec3(1.0f));
// A leafy mass of leaf cards (atlas `cell`, see leafAtlas) filling an
// ellipsoid of `radii` whose foot is `base`; `density` cards per m3, each
// tinted `tint` (x a little variation). For shrubs of every kind.
void leafMass(redline::MeshBuilder& mb, glm::vec3 base, glm::vec3 radii, uint64_t seed, int cell, float cardSize,
              glm::vec3 tint, float density);

// One leaf card (both sides) of the leaf atlas's `cell`: corners at
// centre -/+ right -/+ up, shaded as if facing `shadeNormal`.
void leafCard(redline::MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up, int cell,
              const glm::vec3& shadeNormal, const glm::vec3& color);

} // namespace sandbox
