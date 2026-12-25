#pragma once
// I11b: how a building has been lived in, on its walls, floors and ceilings.
//
// Every unit has a condition (FloorPlan's Condition: the building's upkeep, the
// same scale the facade uses, rolled a step either way per unit). Wear lays
// marks for it as decal cards just off the room's surfaces, from one atlas of
// our own procedural art (no photos, no AI):
//
//   kept      scuffs low on the walls by the doors, grubby hand marks by the
//             frames, a worn path down the hall
//   worn      + water rings on the ceiling (the top floor leaks most), grease
//             behind the stove, carpet stains, a smoker's yellowed ceiling
//   run-down  + rising damp along the ground-floor outside walls (a wavy tide
//             line with salt bloom), cracks running up from the corners of door
//             heads, peeling paint by the windows, mould in the bathrooms
//   derelict  all of it, heavier, and big stains anywhere
//   burnt     the fire's own story, as an investigator reads it: one room of
//             origin, a smoke line that is lowest there (about 0.8 m) and
//             rises room by room away from it, everything above it black;
//             floors above the fire sooted heavily, floors below only at the
//             ceiling; a V-shaped plume up the wall behind what burned first;
//             charred floor at the origin; jambs charred lowest on the fire's
//             side; and on the sooted floors, the clean outlines of the
//             furniture that stood there (the "protected areas").
//
// Placement is pure (plan + seed): the same every run, nothing saved.

#include "interiors/Interiors.h"

#include <redline/Mesh.h>
#include <redline/Textures.h>

namespace sandbox::interiors {

// The atlas (4 x 4 cells of 256 px): colour, a little relief, ARM red = how much shows.
redline::TextureLayerDesc wearAtlas();

// The marks in one building, as Material::Decal cards on texture layer `layer`.
// Appends to `out`; nothing if layer < 0 or the building is spotless.
void addWear(redline::MeshData& out, const PlacedPlan& pp, int layer);

// The room a burnt building's fire started in (-1: not burnt).
int fireOrigin(const FloorPlan& plan);

} // namespace sandbox::interiors
