#pragma once
// A lighter copy of the player's body for the normal play camera, a few
// metres off: the same vertices as the full body (no new shapes, textures or
// rigs), just fewer of them, joined by fewer triangles. The full body is put
// in an order where the light copy's vertices come first, so one skinned
// vertex array serves both: at the play camera only that first part is
// skinned, moved by the face and clothes, painted by the grime and sent to the
// graphics card; close up (cutscenes, the phone's selfie camera, first
// person) all of it is.
//
// The eyes, the lashes and other hair cards are kept whole, and every open
// edge (a hem, a cuff, a collar) stays where it is, so nothing gaps or pokes
// through. The surface moves by at most `errorMetres` (about a pixel at the
// play camera).
#include "HumanBody.h"
#include <redline/Skinning.h>
#include <cstdint>
#include <vector>

namespace sandbox {

struct BodyLod {
    redline::SkinnedMeshData skin;  // the light copy: body.bindPose.vertices[0, vertices), its own triangles
    size_t vertices = 0;            // how many of the (reordered) body's vertices it uses
    // Per body vertex: the light copy's vertex nearest to it (itself for those
    // the light copy keeps). Grime carried over when the full body comes back.
    std::vector<uint32_t> nearest;
    bool valid() const { return vertices > 0 && !skin.bindPose.indices.empty(); }
};

// Builds the light copy of `body` and reorders `body` (and the rigs made with
// it) so its vertices come first. `keepTriangles` is the most it may keep, as a
// fraction of the body's; it keeps more where the error bound needs it.
BodyLod makeBodyLod(redline::SkinnedMeshData& body, ClothRig* cloth, FaceRig* face, float heightMetres, float keepTriangles,
                    float errorMetres, const char* who = "Player body");

// The light body is drawn only where his head is under this many pixels a metre on screen (a pixel at
// least 2.5 mm: the light copy's surface stays within a pixel of the full one).
constexpr float kLightPixelsPerMetre = 400.0f;

// The strand hair (HairStrands.h) for the light body: every `every`-th strand, each that many times as
// wide. This far off the strands are thinner than a pixel and both renderers draw each one only by its
// share of the pixel (a strand twice as wide is drawn twice as often), so the hair covers what it did.
redline::SkinnedMeshData lightStrands(const redline::SkinnedMeshData& strands, int every);

} // namespace sandbox
