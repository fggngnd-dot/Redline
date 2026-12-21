#pragma once
// Winter S6: breath you can see, and car exhausts steaming in the cold.
//
// The physics of a visible breath: exhaled air leaves the nose or mouth at
// ~33 C, nearly saturated (~35 g of water vapour a cubic metre). As it mixes
// with the outside air, the mixture's temperature and vapour both fall along
// a straight line, but the most vapour air can hold (the saturation curve)
// falls along a curve, steeply in the cold. Where the line rises above the
// curve the mixture is supersaturated and the excess condenses into a cloud
// of droplets a few microns across: the breath goes white. It clears once
// it has mixed far enough that the line drops back under the curve. So on a
// raw, damp day at 5 C breath shows faintly for a moment; at -15 C it hangs
// as a thick cloud; at 15 C it never shows. A tailpipe is the same, only far
// hotter and wetter (burning petrol makes ~12% water vapour), so exhausts
// steam below ~5 C.
//
// Each exhale (or each slug of exhaust) is a puff that mixes as it spreads,
// slows to the wind, drifts and rises while it is warm, and is drawn as
// thin smoke (MeshInstance flags 32 + 256) as opaque as its droplets make it.

#include <glm/vec3.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace redline {
class Mesh;
struct MeshInstance;
} // namespace redline

namespace sandbox::weather {

struct WeatherHere;

// Water vapour air holds at saturation over liquid water, g/m^3 (Magnus formula).
float saturationVapour(float tempC);

// The outside air, as the breath mixes into it.
struct OutsideAir {
    float temperature = 20.0f; // C
    float humidity = 0.7f;     // relative, 0..1
    glm::vec3 wind{0.0f};      // m/s
};

// A guess at the relative humidity from the weather (the weather model keeps
// no humidity of its own): winter air ~70%, near saturation in fog, rain and snow.
float outsideHumidity(const WeatherHere& here);

// Liquid water (g/m^3) condensed in a mix of `f` parts source gas (tempC,
// vapour g/m^3) to 1 - f parts outside air: 0 if the mix is not saturated.
float condensedWater(const OutsideAir& air, float sourceTemp, float sourceVapour, float f);

// The most liquid any mix of the two holds (0: never visible), and at what mix.
float mostCondensed(const OutsideAir& air, float sourceTemp, float sourceVapour, float* atFraction = nullptr);

class BreathSystem {
public:
    // Call between begin() and step() each frame for everyone close enough to
    // see. `effort` 0 standing .. 1 sprinting flat out (rate and depth of the
    // breaths, and mouth instead of nose). `breathPhase` >= 0: an outside
    // breathing clock (radians; the exhale is where its sine falls), so the
    // puffs keep time with a face that breathes (FaceSim); < 0: its own.
    void begin();
    void person(uint32_t id, const glm::vec3& mouth, const glm::vec3& forward, const glm::vec3& velocity, float effort,
                float breathPhase = -1.0f);
    // A running engine's tailpipe: where its tip is, which way it blows (out the
    // back), the car's velocity, the exhaust flow (litres/s at the tip) and its temperature.
    void exhaust(uint32_t id, const glm::vec3& tip, const glm::vec3& out, const glm::vec3& velocity, float flowLitres,
                 float tempC);

    void step(float dt, const OutsideAir& air);
    void draw(const redline::Mesh* puff, const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const;
    void clear();

    size_t puffs() const { return m_puffs.size(); }
    // Debugging (REDLINE_BREATH_LOG): the puffs within `range` of a point, to stderr.
    void logNear(const glm::vec3& at, float range) const;
    float thickest() const; // the most opaque puff now (0..1), for tests
    // How white a breath can get here now (0 none .. ~1 thick): for tests and the log.
    static float breathShows(const OutsideAir& air);

private:
    struct Emitter {
        bool exhaust = false;
        bool seen = false;
        glm::vec3 at{0.0f}, dir{0.0f, 0.0f, 1.0f}, velocity{0.0f};
        float effort = 0.0f, outsidePhase = -1.0f;
        float flow = 0.0f, temp = 33.0f;
        float phase = 0.0f;    // own breathing clock, radians
        float lastSin = 0.0f;
        float emitIn = 0.0f;   // seconds to the next slug
        uint32_t seed = 1;
    };
    struct Puff {
        glm::vec3 pos{0.0f};
        glm::vec3 jet{0.0f};   // velocity relative to the air at release, m/s
        float rise = 0.0f;     // buoyant vertical speed, m/s
        float age = 0.0f;
        float tau = 0.2f;      // mixing time scale, s
        float r0 = 0.03f;      // radius at release, m
        float srcTemp = 33.0f, srcVapour = 35.0f;
        float opacity = 0.0f;  // as last stepped
        float radius = 0.03f;
        float wobble = 0.0f;   // its own turbulence phase
        bool cleared = false;
    };
    void release(Emitter& e, float volumeLitres, float speed, const glm::vec3& dir, float tau);

    std::unordered_map<uint32_t, Emitter> m_emitters;
    std::vector<Puff> m_puffs;
    OutsideAir m_air;
    float m_time = 0.0f;
};

} // namespace sandbox::weather
