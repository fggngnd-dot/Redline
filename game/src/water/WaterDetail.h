#pragma once
// The water's fine detail (water look W1): a Tessendorf FFT sea of the short waves (0.25-8 m) the
// Gerstner slots leave out, on a 16 m patch that tiles in space and loops in time.
//
// The big waves stay the analytic Gerstner sum (Waves.h) the physics floats boats on. This adds
// what you see close up: real wind ripples, wavelets and the little breaking crests on them,
// from a real spectrum (Phillips, with the dispersion of deep water) instead of scrolling noise.
// Tessendorf, "Simulating Ocean Water" (2001); the time loop quantises each wave's frequency to a
// multiple of 2pi / kLoop so the sea repeats seamlessly.
//
// Built once at start-up (16 frames of 128 x 128, a few ms) and handed to the renderers as one
// atlas: 4 x 4 frames, each with a wrapped one-texel border so bilinear filtering never bleeds.
// Per texel: R, G the surface slopes along x, z (0.5 + 0.5 * slope); B how bunched the choppy
// surface is (Jacobian, 0.5 + 0.5 * (1 - J): over 0.5 the crest is folding: foam); A height.

#include <cstdint>
#include <vector>

namespace sandbox::water {

constexpr int kDetailN = 128;          // texels across a frame
constexpr int kDetailFrames = 16;      // frames in the loop
constexpr float kDetailPatch = 16.0f;  // m across the patch
constexpr float kDetailLoop = 8.0f;    // s for the sea to come round again
constexpr float kDetailWind = 8.0f;    // m/s: the wind the field is built for (the shader scales it)

struct DetailFrame {
    std::vector<float> sx, sz, jacobian, height; // kDetailN^2 each
};

// The field at time t (s) for wind kDetailWind along +x.
DetailFrame detailFrame(float t, uint32_t seed = 7);

// The renderers' atlas: (4 * (kDetailN + 2))^2 texels, RGBA8.
struct DetailAtlas {
    uint32_t size = 0;
    std::vector<uint8_t> rgba;
};
DetailAtlas buildDetailAtlas(uint32_t seed = 7);

// How strongly the detail shows for wind u10 (m/s): the shader multiplies the slopes by it.
// Short wind waves saturate fast: a light air already ripples, a gale roughens it all.
float detailStrength(float u10);

} // namespace sandbox::water
