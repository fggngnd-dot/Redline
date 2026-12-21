#pragma once
// Billboards (prop kit PK10): the 14 x 48 ft "bulletin" on the roofs of the
// city's low buildings, facing the street, on two steel posts with braces
// back to the roof, a catwalk and its lamps. The ads are our own, made up
// for Shy Town and painted in code (props::billboardAdSheet): snacks, soda,
// burgers, pharmacy, fish fry, deep dish, and the odd city, the only things
// that get puns. Built into the chunk meshes; far off, only the face.

#include "WorldMeshes.h"

#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

namespace sandbox::props {

constexpr int kBillboardAds = 12;

void billboard(redline::MeshBuilder& mb, const RoofBillboard& b, bool far, bool forCollision);

// The ads: a 2048 px sheet of 12, two across and six down (1024 x 341 px each).
redline::TextureLayerDesc billboardAdSheet();

} // namespace sandbox::props
