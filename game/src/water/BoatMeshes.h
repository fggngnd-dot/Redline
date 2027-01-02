#pragma once
// Where a boat floats, and the game's numbers for the Blender tools. Every boat is drawn from its model
// (BoatPackView.h); none is built in code.

#include <string>

namespace sandbox::water {

// The height (hull frame) the boat floats at, at rest on flat water.
float boatRestWaterline(int model);

// A model's name in lower case with dashes ("gold-coast-42").
std::string boatSlug(int model);
// The game's own numbers for a model, for build_boat.py (tools/boats/designs/<slug>.json):
// the hull's stations and sections, the sole, the waterline, the deck blocks, the helm, the drive.
std::string boatDesignJson(int model);

} // namespace sandbox::water
