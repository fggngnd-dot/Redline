#pragma once
// The water's close-up fields (water look W2), handed to the renderers each
// frame as rows of uvec4 (Renderer::setWaterFields: they ride after the
// clustered light grid, so neither renderer needs another binding).
//
// WaterBedMap: the bed under the water round the camera, 256 x 256 cells of
// 8 m (2 km across, the island's own height grid). Each cell is two bytes:
// how deep the water is there (square-root coded, so the shallows near a
// beach keep their centimetres) and how hard the bed is (0 sand .. 1 rock or
// a sea wall). The shader sees the bed through the water from it: colour
// soaked up channel by channel with depth (red goes first, then blue: the
// lake's green-teal), the bed bent by refraction, caustics on it, and surf
// foam along the shore and round rocks and walls.
//
// RippleField: a small sheet of water round the camera (64 m across, 256 or
// 128 cells for the quality setting) where rings spread: wading and swimming,
// bullets and blasts, rain, a boat's hull at low speed. A damped wave
// equation on the CPU (cheap at this size), scrolled along with the camera.
// Each cell goes up packed as height, slopes and foam (one uint).

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace sandbox::water {

// Coding of a bed cell's depth in one byte (shared with the shaders):
// v = 0.25 + 0.75 * sqrt(depth / 48) under water, 0.25 * (1 - height / 3) on land.
uint8_t encodeBedDepth(float depth);
float decodeBedDepth(float v); // v 0..1, as the shader reads it

class WaterBedMap {
public:
    static constexpr int kCells = 256;
    static constexpr float kCell = 8.0f;

    // What lies under the water at a place: depth (m below the still surface
    // there; negative on dry land) and hardness (0 sand .. 1 rock).
    struct Sample {
        float depth = 0.0f;
        float rock = 0.0f;
    };
    using Sampler = std::function<Sample(glm::vec2)>;

    // Rebuilds when the focus wanders 256 m off the map's middle (or the first time).
    // Returns true when the map changed.
    bool update(glm::vec2 focus, const Sampler& sample);
    // Forces the next update to rebuild (the world changed under it).
    void invalidate() { m_valid = false; }

    bool valid() const { return m_valid; }
    glm::vec2 origin() const { return m_origin; } // low corner of cell (0, 0) (world X/Z)
    // Cell bytes: [z * kCells + x] = (depth code, hardness).
    const std::vector<uint8_t>& bytes() const { return m_bytes; }
    // Reads the map back like the shader (bilinear in the coded depth): depth at a place, 1000 off the map.
    float depthAt(glm::vec2 xz) const;
    // The renderers' rows: 8 cells to a uvec4.
    void pack(std::vector<glm::uvec4>& rows) const;
    static constexpr int kRows = kCells * kCells / 8;

private:
    std::vector<uint8_t> m_bytes;
    glm::vec2 m_origin{0.0f};
    bool m_valid = false;
};

class RippleField {
public:
    static constexpr float kSize = 64.0f;    // metres across
    static constexpr float kStep = 1.0f / 60.0f;
    static constexpr float kSpeed = 0.8f;    // m/s: how fast the long rings spread
    static constexpr float kTension = 0.006f; // m^4/s^2: the short ones faster (a 0.5 m ripple 1.3 m/s, as surface tension gives)
    static constexpr float kFade = 4.0f;      // s: rings die away
    static constexpr float kFoamFade = 2.8f; // s: churned white water thins out
    static constexpr float kHeightScale = 0.06f; // m: a packed height of +-127
    static constexpr float kSlopeScale = 0.6f;   // a packed slope of +-127

    // 0 off, 1 medium (128 cells), 2 high (256 cells).
    void setQuality(int quality);
    int quality() const { return m_quality; }
    int cells() const { return m_n; }
    float cellSize() const { return m_n > 0 ? kSize / float(m_n) : 0.0f; }
    glm::vec2 origin() const { return m_origin; }

    // Follows the focus and runs the water on (fixed steps). `rainRate` mm/h of rain on it.
    void step(float dt, glm::vec2 focus, float rainRate);
    // A disturbance: pushes the surface down `depth` metres over `radius` (a soft bump),
    // `foam` 0..1 white water. Off the sheet: nothing.
    void push(glm::vec2 xz, float radius, float depth, float foam = 0.0f);
    // Something moving through the surface (legs, a body, a hull's edge) over `dt`:
    // a trail of small pushes for its speed.
    void stir(glm::vec2 xz, glm::vec2 velocity, float radius, float dt, float strength = 1.0f);
    // Something bobbing in the water: the surface pushed up and down `hz` times a second,
    // `depth` metres at first, dying away over `seconds`: a train of rings, as real water
    // gives (its short waves run ahead of the long ones; one push alone makes a lone ring).
    void bob(glm::vec2 xz, float radius, float depth, float hz, float seconds);
    // A bullet going in (a sharp ring train, a little white).
    void bullet(glm::vec2 xz);
    // A blast on or near the water: `strength` as Simulation::blastAt's, `radius` its reach.
    void blast(glm::vec2 xz, float radius, float strength);

    float heightAt(glm::vec2 xz) const;
    float foamAt(glm::vec2 xz) const;
    // Mean absolute height over the sheet (checks).
    float energy() const;
    // The renderers' rows: 4 cells to a uvec4 (bytes: height, slope x, slope z (signed), foam).
    void pack(std::vector<glm::uvec4>& rows) const;
    int rows() const { return m_n * m_n / 4; }

private:
    void resize(int n);
    void scrollTo(glm::vec2 origin);
    void advance();
    int index(int x, int z) const { return z * m_n + x; }

    int m_quality = 2;
    int m_n = 0;
    glm::vec2 m_origin{0.0f};
    bool m_placed = false;
    float m_clock = 0.0f;
    uint32_t m_rng = 0x9e3779b9u;
    float m_rainCarry = 0.0f;
    std::vector<float> m_h, m_prev, m_next, m_foam;
    struct Bob {
        glm::vec2 xz{0.0f};
        float radius = 0.2f, depth = 0.0f, hz = 3.0f, seconds = 1.0f, age = 0.0f;
    };
    std::vector<Bob> m_bobs;
};

// The constants the shaders read for both fields (Renderer::Environment::WaterWaves):
// bed = (origin x, origin z, 1 / cell, 0), ripple = (origin x, origin z, 1 / cell, 0),
// fields = (bed cells (0 = none), ripple cells (0 = none), first row (the renderer's), ripple's first row after the bed's).
struct FieldConstants {
    glm::vec4 bed{0.0f}, ripple{0.0f}, fields{0.0f};
};
FieldConstants fieldConstants(const WaterBedMap& bed, const RippleField& ripples);

} // namespace sandbox::water
