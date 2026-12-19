#pragma once
// Boat wakes (water milestone 3): the waves a moving hull leaves behind, part of
// the same water everyone reads, so another boat crossing a wake rides up and
// over it (and the shaders draw exactly that wave, game/src/water and the
// lakeWaves() twins in GLShaders.inl / D3D12Shaders.inl).
//
// As a boat moves it drops a sample every fraction of a wavelength. Each sample
// is a point disturbance on deep water, the textbook source of the Kelvin wake:
// its waves spread out as rings whose energy travels at the group speed (half
// the phase speed) while the crests run through them at the phase speed. Two
// rings per sample stand for the two families of a real wake: the transverse
// waves (wavenumber k = g / U^2, the boat's own speed) and the shorter
// diverging waves along the wake's arms (~55 degrees, k / cos^2; never longer
// than the hull can make, so a fast planing hull's wake is short steep waves
// in a narrow V). Added together the rings make the V behind every boat, wide
// with big transverse rollers behind a slow, heavy hull, thin behind a
// planing one.
//
// How big: the energy in the rings is the work the hull's wave-making drag did
// over that stretch of track (R_w ds), spread round the half ring that carries
// it (pi R) and across its width, so wave height falls as 1 / sqrt(distance) and
// a tug or a cruiser pushing at hull speed throws a far bigger wake than a
// skiff skimming flat out on the plane. Viscosity calms it over ~40 s. Right
// behind the hull the water is churned white: foam that spreads and fades.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace sandbox::water {

// One sample's rings at a moment, ready to add to the water's surface.
struct WakeRing {
    glm::vec2 p{0.0f};  // where the boat was (world X/Z)
    float k = 0.0f;     // transverse wavenumber (1/m): g / U^2
    float k2 = 0.0f;    // diverging waves' wavenumber
    float tau = 0.0f;   // seconds since
    float amp = 0.0f;   // m, the transverse waves' height
    float amp2 = 0.0f;  // m, the diverging waves'
    glm::vec2 back{0.0f}; // where the sample before it was: the churned strip runs between the two
    float foam = 0.0f;  // 0..1 churned water along that stretch of track
    float foamRadius = 0.0f; // m, half its width
};

// Total wake height is soft-limited to +-kWakeLimit (tanh): waves break before they stack higher.
constexpr float kWakeLimit = 0.6f; // (a 42 ft cruiser at hump speed: ~1 m crest to trough close by)
// The wake water at xz from these rings: height (m above the sea's own surface),
// and if asked its slope (d/dx, d/dz), how the water moves, and its foam (0..1).
float wakeHeight(const WakeRing* rings, size_t count, glm::vec2 xz, glm::vec2* slope = nullptr, glm::vec3* velocity = nullptr,
                 float* foam = nullptr);
// How far from its sample a ring still reaches (m).
float wakeReach(const WakeRing& r);

class WakeField {
public:
    static constexpr int kRendered = 40; // rings the shaders draw (three vec4 each)
    static constexpr float kLife = 45.0f;

    // A moving boat at `at` (its stern), velocity over the water `velocity`, waterline
    // length and beam, and the work its wave-making drag does now (N). Drops a sample
    // whenever it has gone a fraction of a wavelength since its last one.
    void emit(uint32_t source, glm::vec2 at, glm::vec2 velocity, float length, float beam, float waveDrag, double now);
    // That boat has stopped (or gone): its next sample starts afresh.
    void stop(uint32_t source)
    {
        m_last.erase(source);
        m_heads.erase(source);
    }
    void expire(double now);
    void clear()
    {
        m_samples.clear();
        m_last.clear();
        m_heads.clear();
    }

    // The rings at time `now` reaching within `radius` of p, except `ignore`'s own.
    void ringsNear(glm::vec2 p, float radius, uint32_t ignore, double now, std::vector<WakeRing>& out) const;
    // The shaders' copy: the kRendered rings nearest `focus` at `now`, three vec4 each:
    // (x, z, k, tau), (amp, amp2, k2, 0), (back x, back z, foam, foam radius). Returns how many.
    int pack(glm::vec2 focus, double now, glm::vec4* out) const;
    size_t size() const { return m_samples.size(); }

private:
    struct Sample {
        glm::vec2 p{0.0f}, back{0.0f};
        double t0 = 0.0;
        float k = 0.0f, k2 = 0.0f;
        float energy = 0.0f; // J put into the rings
        float transverse = 1.0f, diverging = 1.0f; // each family's share of the height
        float foam = 0.0f;
        float foamRadius = 0.0f;
        float length = 1.0f; // the hull's (the near field: waves only grow to full size out past it)
        uint32_t source = 0;
    };
    WakeRing ringAt(const Sample& s, double now) const;
    // Each moving boat's churned water from its stern back to its last sample (no waves yet).
    struct Head {
        glm::vec2 at{0.0f}, back{0.0f};
        float foam = 0.0f, foamRadius = 1.0f;
        double t = 0.0;
    };
    static WakeRing headRing(const Head& h);
    std::vector<Sample> m_samples;
    std::unordered_map<uint32_t, glm::vec2> m_last;
    std::unordered_map<uint32_t, Head> m_heads;
};

} // namespace sandbox::water
