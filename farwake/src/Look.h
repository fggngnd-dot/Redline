#pragma once
// Textures and light: which surfaces the game uses, and the sky, air and
// star over wherever the camera is.
#include "Globe.h"

#include <redline/Renderer.h>
#include <redline/Textures.h>

namespace farwake {

struct Look {
    LookLayers ground;
    int plate = -1, panel = -1, concrete = -1, bark = -1, floor = -1, leather = -1;
    static Look add(redline::TextureLibrary& t);
};

struct SkyState { // the weather where the camera is
    Storm storm = Storm::None;
    float stormAmount = 0.0f; // 0..1
    float underwater = 0.0f;
    float flash = 0.0f;       // lightning, 0..1
};
// near: index of the planet whose air we are in or nearest (-1: deep space).
redline::Environment lightAt(const StarSystem& s, const Universe& u, const Galaxy& g, int near, const glm::dvec3& eye, const Frame& f,
                             double time, const SkyState& sky, const Look& look);

} // namespace farwake
