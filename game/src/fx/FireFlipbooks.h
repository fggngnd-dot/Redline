#pragma once
// Fire baked from real simulations: Blender's Mantaflow gas + fire solver,
// rendered from the side into looping flipbooks (tools/fire/README.md). Each
// is one texture layer of 32 frames (8 x 4): colour = the flame's own light,
// ARM = r cover, g flame share, b soot; normal map xy = each pixel's motion to
// the next frame, so the shader blends frames along it (MeshInstance flags
// 32 + 512 + 32768, Renderer.h).

#include <redline/Textures.h>

namespace sandbox::fx {

enum class FireSim {
    Engine, // a big rolling fire out of an engine bay or a cabin
    Licks,  // tongues out of a window or a wheel arch
    Small,  // small flames on the ground or round a tyre
    Wisps,  // flames tearing off the top
    Plume,  // the smoke column (soot lit by the sun, the sky and the fire: flags 32 + 256 + 32768)
    Count
};

inline constexpr int kFireFrames = 32;     // frames in each loop
inline constexpr float kFireFps = 24.0f;   // the simulations' own frame rate
inline constexpr float kFireFlag = 32768.0f;
// The plume ran 2.4x fast in its simulation (it has to fill its domain before Blender's solver
// starts over; tools/fire/bake_fire.py time_scale): played at this rate it rises at its true speed.
inline constexpr float kPlumeFps = kFireFps / 2.4f;
// Each simulation's size in metres: width of the frame (its height is twice that).
float fireSimWidth(FireSim s);

// Adds the flipbooks to the texture library (assets/textures/fire/).
void registerFireFlipbooks(redline::TextureLibrary& lib);
// Its texture layer, or -1 before registerFireFlipbooks or with textures off.
int fireFlipbookLayer(FireSim s);
// Whether the texture arrays were built (textures off: the old drawn flames).
void setFireFlipbooksLoaded(bool loaded);

} // namespace sandbox::fx
