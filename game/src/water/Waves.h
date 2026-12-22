#pragma once
// The water's surface (water milestone 1): one wave function that the physics
// and both renderers evaluate the same way, so a boat rides exactly the wave
// the player sees. Research and plan: "Redline water and boats: research and
// build plan" (project doc).
//
// The sea is a handful of Gerstner (trochoidal) waves picked from the JONSWAP
// spectrum for the wind, its fetch and the storm. Each wave lives in a SLOT:
// its length and direction stay fixed while it lives (changing them would
// make the surface jump far from the origin), and when the wind wants a
// different wave the slot fades out and is reborn with the new one, as in
// GPU Gems ch. 1. Heights grow and decay at the speed real seas do: short
// chop within seconds of a gust, the long waves over minutes.
//
// Shader twins: lakeWaves() in engine/src/gl/GLShaders.inl and
// engine/src/d3d12/D3D12Shaders.inl. Keep the three in step
// (tests/WaterChecks.cpp compares this file against a copy of the formula).

#include <glm/vec2.hpp>
#include <glm/ext/vector_double2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>

namespace sandbox::water {

constexpr float kGravity = 9.81f;
constexpr int kWaveSlots = 16;
// Shortest wave kept (m): shorter ripples are the shader's normal-map job.
constexpr float kShortestWave = 1.2f;

// --- Wind waves (Shore Protection Manual 1984, deep water, after JONSWAP) ---
// Significant wave height (m) for wind `u10` (m/s at 10 m) blowing over
// `fetch` metres of open water, capped at the fully developed sea.
float significantHeight(float u10, float fetch);
// The peak period (s) of the same sea.
float peakPeriod(float u10, float fetch);
// Deep water: angular frequency (rad/s) for wavenumber k (rad/m), and the
// wave's speed (m/s).
float angularFrequency(float k);
// Fraction of the sea covered in whitecaps for wind `u10` (m/s): Monahan and
// O'Muircheartaigh (1980), W = 3.84e-6 U^3.41 (1% at 10 m/s, ~20% in a 25 m/s storm).
float whitecapCover(float u10);
float waveSpeed(float k);

// What the wind is making the sea do: the targets the slots grow toward.
struct SeaTarget {
    float u10 = 0.0f;           // wind over the water (m/s)
    glm::vec2 windDir{1, 0};    // the way the wind blows (x east, y = world z)
    float hs = 0.03f;           // significant wave height (m) on the most exposed water nearby
    float tp = 1.2f;            // peak period (s)
    float spread = 0.4f;        // half-angle (rad) the waves fan round the wind; wide = confused storm sea
    float steepness = 0.4f;     // 0..0.9: how sharp the crests are (Gerstner Q)
};
SeaTarget seaTarget(glm::vec2 wind, float referenceFetch, float severity);

// One wave as both the physics and the shaders read it.
struct Wave {
    float angle = 0.0f;   // direction of travel (rad, atan2(z, x))
    float k = 1.0f;       // wavenumber (rad/m)
    float amp = 0.0f;     // vertical amplitude (m) on fully exposed water (fade included)
    float phase = 0.0f;   // phase at the grid origin, now (rad, 0..2pi)
};

// A snapshot of the surface, ready to evaluate: the waves, how sharp they are,
// and the origin the phases are measured from (kept near the camera so the
// sines stay small in single precision, on the CPU and on the GPU).
struct Surface {
    std::array<Wave, kWaveSlots> waves{};
    int count = 0;
    float steepness = 0.4f; // Q: sum over waves of k * horizontal amplitude stays under it
    float slopeSum = 0.0f;  // sum of k * amp (the shader needs it to share Q out)
    glm::vec2 origin{0.0f};
};

// How far a point on the still surface moves (x, y up, z), the surface normal
// there and how close to a crest it is (0..1). `exposure` (0..1) scales the
// waves for this place (sheltered river, shore). `ahead` = seconds after the
// snapshot. `detail` fades waves shorter than ~10 m (the shader's far fade; 1 here).
glm::vec3 displacement(const Surface& s, glm::vec2 xz, float exposure, float ahead = 0.0f,
                       glm::vec3* normal = nullptr, float* crest = nullptr, float detail = 1.0f);
// The water's height above the still level at a fixed place (solves for the
// still point that moved there: Gerstner waves move points sideways).
float elevation(const Surface& s, glm::vec2 xz, float exposure, float ahead = 0.0f, glm::vec3* normal = nullptr);
// How the water itself moves at the surface there (m/s): orbital motion.
glm::vec3 orbitalVelocity(const Surface& s, glm::vec2 xz, float exposure, float ahead = 0.0f);
// The significant height the surface holds now, on fully exposed water.
float surfaceHs(const Surface& s);

// The living sea: slots that grow, fade and are reborn as the wind changes.
class WaveSlots {
public:
    explicit WaveSlots(uint64_t seed);
    // Move `dt` seconds on toward `target`.
    void step(float dt, const SeaTarget& target);
    // Jump straight to the target (screenshots, tests, a loaded game).
    void settle(const SeaTarget& target);
    // The surface now, phases measured from `origin`. `frame`: where this
    // map's own origin sits in a larger frame (the atlas of island states),
    // so the same sea has the same waves whichever state is loaded.
    Surface surface(glm::vec2 origin, glm::dvec2 frame = glm::dvec2(0.0)) const;
    double clock() const { return m_clock; }
    void setClock(double t) { m_clock = t; }
    float steepness() const { return m_steepness; }

private:
    struct Slot {
        float angle = 0.0f, k = 1.0f;
        float amp = 0.0f;      // grown amplitude
        float weight = 0.0f;   // 0..1 fade (reborn slots fade in)
        bool dying = false;
        double phase0 = 0.0;   // phase at the world origin at clock 0
    };
    struct Want { float angle, k, amp; };
    std::array<Want, kWaveSlots> wanted(const SeaTarget& t) const;
    uint32_t rand();

    std::array<Slot, kWaveSlots> m_slots{};
    double m_clock = 0.0;
    float m_steepness = 0.4f;
    uint64_t m_rng;
};

// Exposure grid (shared with the shaders): how much of the open-water sea
// reaches each 80 m cell, 10 x 10 cells round the camera.
constexpr float kExposureCell = 80.0f;
constexpr int kExposureGrid = 10;

// What the renderers receive (Environment::waterWaves in the engine).
struct Packed {
    std::array<glm::vec4, kWaveSlots> waves{};  // angle, k, amp, phase
    glm::vec4 info{0.0f};                        // count, Q, seconds ahead, patch on (1/0)
    std::array<glm::vec4, kExposureGrid * kExposureGrid / 4> grid{}; // exposure, 4 cells a row
    glm::vec4 gridInfo{0.0f};                    // origin x, origin z, 1 / cell, sum of k * amp
    glm::vec4 look{0.0f};                        // whitecap cover, rough-sea murk, (spare), wind direction
};

} // namespace sandbox::water
