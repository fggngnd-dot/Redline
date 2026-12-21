#pragma once
// A physical sky (Unreal 5.9 study, milestone U2): the air over Kaskaw as a
// real atmosphere, after Sébastien Hillaire, "A Scalable and Production Ready
// Sky and Atmosphere Rendering Technique" (EGSR 2020), the method behind
// Unreal's Sky Atmosphere. Our own implementation, computed on the CPU:
//
//  - transmittance table (256 x 64): how much sunlight survives the trip
//    through the air from any height toward any angle (red sunsets);
//  - multiple-scattering table (32 x 32): light bounced more than once,
//    folded into one isotropic term (Hillaire's Psi_ms) so skies don't go
//    black at dusk;
//  - sky-view table (192 x 108): the sky's radiance all round the camera,
//    by azimuth from the sun and elevation (finer near the horizon);
//  - aerial perspective (32 x 32 x 32, stored as 32 slices side by side):
//    in-scattered light and transmittance from the camera to any distance up
//    to 32 km in any direction, which tints and fades the far city, the
//    mountains and the lake.
//
// Radiance is per unit of sun illuminance (multiply by the sun's strength).
// The sky is symmetric about the plane through the sun and the zenith, so
// the view tables only cover azimuths 0..pi from the sun.
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <vector>

namespace redline::atmosphere {

// The air's make-up. Lengths in metres, coefficients per metre.
struct Params {
    float groundRadius = 6360e3f;
    float topRadius = 6460e3f;
    // Rayleigh (air molecules): blue, scatters evenly forward and back.
    glm::vec3 rayleighScattering{5.802e-6f, 13.558e-6f, 33.1e-6f};
    float rayleighScale = 8000.0f;   // density halves every ~5.5 km
    // Mie (haze, dust, water droplets): grey, bright toward the sun.
    float mieScattering = 3.996e-6f;
    float mieExtinction = 4.40e-6f;
    float mieScale = 1200.0f;
    float mieG = 0.8f;               // forward lobe (Cornette-Shanks phase)
    // Ozone: absorbs orange-red, keeps twilight skies blue.
    glm::vec3 ozoneAbsorption{0.650e-6f, 1.881e-6f, 0.085e-6f};
    float ozoneCenter = 25e3f;       // a tent of density peaking 25 km up
    float ozoneWidth = 30e3f;
    glm::vec3 groundAlbedo{0.3f};

    // The clear-day Earth default (Unreal's and Hillaire's values).
    static Params earth() { return {}; }
    // The same air with weather: haze 1 = a clear day, higher = hazier
    // (city smog, humid summer air, mist); murk adds low-lying droplets
    // that thin out within a few hundred metres (fog, rain).
    Params weathered(float haze, float murk) const;
};

class Model {
public:
    static constexpr int kTransW = 256, kTransH = 64;
    static constexpr int kMsSize = 32;
    static constexpr int kSkyW = 192, kSkyH = 108;
    static constexpr int kApSize = 32;          // azimuth x elevation per slice, and slices
    static constexpr float kApRange = 32000.0f; // metres covered by the slices (squared spacing)

    // Builds the transmittance and multiple-scattering tables (~30 ms).
    void build(const Params& params);
    const Params& params() const { return m_p; }
    bool built() const { return !m_trans.empty(); }

    // Sunlight left after reaching `altitude` (m above the ground) from a
    // sun `cosZenith` from overhead; 0 below the horizon (the ground's shadow).
    glm::vec3 transmittance(float altitude, float cosZenith) const;
    // The sky's radiance (per unit sun illuminance) looking along `dir`
    // (unit, y up) from `altitude`, with the sun toward `sunDir`. Ray marched
    // (not from the tables): for the CPU (tests, ambient colours).
    glm::vec3 skyRadiance(const glm::vec3& dir, const glm::vec3& sunDir, float altitude, int steps = 32) const;
    // In-scattered light (rgb, per unit sun illuminance) and the mean
    // transmittance (a) along `dir` for `distance` metres.
    glm::vec4 aerial(const glm::vec3& dir, const glm::vec3& sunDir, float altitude, float distance, int steps = 16) const;
    // Light falling on an upward-facing surface from the sky alone (no sun
    // disc), and on a vertical one facing away from the sun (cosine-weighted).
    glm::vec3 skyIrradianceUp(const glm::vec3& sunDir, float altitude) const;

    // Tables for the GPU, RGBA float, row by row:
    // sky view kSkyW x kSkyH (rgb radiance, a = 1); u = azimuth from the
    // sun / pi, v = elevation via skyViewV().
    void buildSkyView(const glm::vec3& sunDir, float altitude, std::vector<float>& out) const;
    // aerial perspective (kApSize * kApSize) x kApSize: slice s at x = s *
    // kApSize + u; u = azimuth from the sun / pi, v = (elevation + pi/2) / pi;
    // slice s ends at kApRange * ((s + 1) / kApSize)^2.
    void buildAerial(const glm::vec3& sunDir, float altitude, std::vector<float>& out) const;
    // Transmittance table kTransW x kTransH (rgb, a = 1) for the shaders' sun
    // colour by height (clouds, high aircraft): u = cos zenith, v = height.
    const std::vector<float>& transmittanceTable() const { return m_trans; }

    // The sky-view table's elevation mapping (shared with the shaders):
    // finer near the horizon. elevation in radians (-pi/2..pi/2) <-> v 0..1.
    static float skyViewV(float elevation);
    static float skyViewElevation(float v);

private:
    struct Medium { glm::vec3 scattering, extinction; float mieScattering; glm::vec3 rayleighScattering; };
    Medium mediumAt(float altitude) const;
    glm::vec3 lookupTrans(float r, float mu) const;
    glm::vec3 lookupMs(float r, float muSun) const;
    // March from radius r (view zenith cosine mu) for tMax metres; returns
    // in-scattered light, writes the transmittance.
    glm::vec3 integrate(const glm::vec3& pos, const glm::vec3& dir, const glm::vec3& sunDir, float tMax, int steps,
                        glm::vec3& transmittance, bool withMs) const;

    Params m_p;
    std::vector<float> m_trans; // kTransW * kTransH * 4
    std::vector<float> m_ms;    // kMsSize * kMsSize * 4
};

// The sky's colours for the time of day, from a clear Earth atmosphere seen
// from near the ground (a shared model, built on first use, ~0.1 s): the
// sunlight's colour (transmittance), the zenith, and the horizon averaged
// all round (weighted by brightness), per unit sun illuminance. Cheap after the first call (< 0.1 ms).
struct SkyColours {
    glm::vec3 sun{1.0f};
    glm::vec3 zenith{0.0f};
    glm::vec3 horizon{0.0f};
};
SkyColours skyColours(const glm::vec3& sunDir);

// Distance from a point at radius r (cos zenith mu) to the sphere of radius R
// along the ray, outward hit; -1 if none.
float rayToSphere(float r, float mu, float R);

} // namespace redline::atmosphere
