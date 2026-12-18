#pragma once
// Street decals (look step 9): the marks that make a street look used. Oil
// stains where cars wait at lights, cracks and tar-sealed seams in the
// asphalt, patched holes, the odd skid, dried puddle rings; gum, spills,
// cigarette ends and windblown leaves on the sidewalks; now and then a
// spray-painted tag. All original art, drawn at startup into one atlas.

#include <redline/Mesh.h>
#include <redline/Textures.h>

namespace sandbox {

class World;

// The decal atlas (4 x 4 cells): colour, a little relief, ARM red = how much
// of the mark shows (soft edges), ARM green = roughness (oil is glossy).
redline::TextureLayerDesc decalAtlas();

// The decals on one block's sidewalks and on the streets along its low
// sides (and the corner between them), as Material::Decal cards laid just
// over the ground. Appends to `out`; nothing if the decal atlas isn't loaded.
void decalsForBlock(const World& world, int bx, int bz, redline::MeshData& out);

} // namespace sandbox
