#pragma once
// Skin detail (hair/skin thread, HF1): what makes a face read as alive at
// close range, on top of a character pack's baked skin maps.
//
//   - Expression wrinkles (Jimenez, Echevarria, Oat and Gutierrez, "Practical
//     and Realistic Facial Wrinkles Animation", GPU Pro 2, 2011). One extra
//     normal map holds every crease the face can make; each vertex carries how
//     bunched up its skin is right now (strain), so a crease shows only where
//     and while the face makes it: forehead lines when the brows lift, the
//     frown's vertical lines, crow's feet in a squint, bunny lines, the smile's
//     folds. The creases are computed here, from how each of the pack's
//     expression units (MakeHuman's, CC0) squeezes the skin: the direction it
//     compresses picks the lines' direction, the face region their spacing.
//   - Blood flow (Jimenez et al., "A Practical Appearance Model for Dynamic
//     Facial Color", 2010): bunched folds flush, stretched skin pales, effort
//     and anger bring blood to the cheeks, ears and nose. Where blood shows
//     most comes from the pack's own painted redness.
//   - Thinness, for light through skin (Jimenez, Whelan, Sundstedt and
//     Gutierrez, "Real-Time Realistic Skin Translucency", 2010): the distance
//     straight through the skin at each point, found by casting rays into the
//     mesh, so ears, nostrils, lids and fingers glow red against the sun.
//   - Cavity: the small pits of the baked AO, so highlights stay out of pores
//     and creases.
//
// Each pack skin layer gets a "detail" twin registered right after it (the
// shaders read layer + 1): normal = creases (OpenGL convention), colour =
// blood (r), thinness (g), cavity (b), gamma-encoded so they read back linear.
// Its pixels are made at start-up (bakeSkinDetail), before the texture
// library is built. Vertices on those layers carry Mesh.h's skin-detail
// fields (strain, flush) in Vertex::material.

#include "FaceSim.h"
#include "HumanBody.h"

#include <redline/Mesh.h>
#include <redline/Skinning.h>
#include <redline/Textures.h>
#include <string>
#include <vector>

namespace sandbox {

// Off: no twins are registered (so nothing reads them): before/after shots.
void setSkinDetailEnabled(bool on);
// Registers `skinLayer`'s detail twin (must be called right after adding the
// skin layer, so the twin is skinLayer + 1). albedo/arm: the skin layer's own
// files (where its blood shows and its pits are). False if it couldn't (layers full).
bool registerSkinDetailLayer(redline::TextureLibrary& lib, const std::string& pack, const std::string& tile, int skinLayer,
                             const std::string& albedoPath, const std::string& armPath);
// True if `layer` (a pack skin layer) has its detail twin at layer + 1.
bool hasSkinDetail(int layer);
// Makes every registered twin's pixels (call after the packs are registered,
// before TextureLibrary::build). About a second for a pack.
void bakeSkinDetail();

// How each expression unit squeezes or stretches the skin (FaceRig::Unit::strain),
// and which vertices read the detail layer (FaceRig::detailVertices). Called by
// loadHumanBody; also marks those vertices in the bind pose (strain 0).
void prepareSkinDetail(FaceRig* rig, redline::SkinnedMeshData& skin);

// This frame's strain (from the face's weights) and flush (0..1: effort, anger)
// on the skinned vertices. Call after anything else that rewrites
// Vertex::material (grime, wetness), since it keeps their wetness.
void applySkinDetail(const FaceRig& rig, const FaceState& face, float flush, std::vector<redline::Vertex>& skinned);

} // namespace sandbox
