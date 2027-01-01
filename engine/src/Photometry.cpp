#include "redline/Photometry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>

namespace redline::photometry {

glm::vec3 blackbodyXyY(float kelvin)
{
    const double t = std::clamp(double(kelvin), 1667.0, 25000.0);
    const double t2 = t * t, t3 = t2 * t;
    const double x = t <= 4000.0 ? -0.2661239e9 / t3 - 0.2343589e6 / t2 + 0.8776956e3 / t + 0.179910
                                 : -3.0258469e9 / t3 + 2.1070379e6 / t2 + 0.2226347e3 / t + 0.240390;
    const double x2 = x * x, x3 = x2 * x;
    double y;
    if (t <= 2222.0)
        y = -1.1063814 * x3 - 1.34811020 * x2 + 2.18555832 * x - 0.20219683;
    else if (t <= 4000.0)
        y = -0.9549476 * x3 - 1.37418593 * x2 + 2.09137015 * x - 0.16748867;
    else
        y = 3.0817580 * x3 - 5.87338670 * x2 + 3.75112997 * x - 0.37001483;
    return {float(x), float(y), 1.0f};
}

namespace {

// xy (Y = 1) -> linear sRGB (D65), not yet balanced.
glm::vec3 xyToLinearSrgb(float x, float y)
{
    const float Y = 1.0f, X = x / y, Z = (1.0f - x - y) / y;
    return {3.2404542f * X - 1.5371385f * Y - 0.4985314f * Z,
            -0.9692660f * X + 1.8760108f * Y + 0.0415560f * Z,
            0.0556434f * X - 0.2040259f * Y + 1.0572252f * Z};
}

float luminance(glm::vec3 c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

} // namespace

glm::vec3 chromaticityToRgb(float x, float y, float whiteKelvin)
{
    // White balance as a camera does it: divide by what the chosen white
    // would record (von Kries scaling, done on the sRGB channels).
    const glm::vec3 w = blackbodyXyY(whiteKelvin);
    const glm::vec3 white = xyToLinearSrgb(w.x, w.y);
    glm::vec3 c = xyToLinearSrgb(x, y) / glm::max(white, glm::vec3(1e-4f));
    c = glm::max(c, glm::vec3(0.0f)); // sodium and mercury sit outside sRGB: clip, don't wrap
    const float l = luminance(c);
    return l > 1e-6f ? c / l : glm::vec3(1.0f);
}

glm::vec3 kelvinToRgb(float kelvin, float whiteKelvin)
{
    const glm::vec3 c = blackbodyXyY(kelvin);
    return chromaticityToRgb(c.x, c.y, whiteKelvin);
}

const FixtureInfo& fixtureInfo(Fixture f)
{
    // Lumens out of the luminaire (lamp lumens x light output ratio).
    // Chromaticities: HPS (ANSI C78.42 standard HPS ~ 0.519, 0.418), LPS
    // (589 nm spectral locus 0.573, 0.426), clear mercury (0.315, 0.380),
    // the rest on the blackbody line at their CCT.
    static const std::array<FixtureInfo, size_t(Fixture::Count)> kTable = [] {
        std::array<FixtureInfo, size_t(Fixture::Count)> t{};
        auto bb = [](float k) { const glm::vec3 c = blackbodyXyY(k); return std::array<float, 2>{c.x, c.y}; };
        auto put = [&](Fixture f, const char* name, float lm, std::array<float, 2> xy, float k, float w) {
            t[size_t(f)] = {name, lm, xy[0], xy[1], k, w};
        };
        put(Fixture::HpsPostTop70W, "70 W high-pressure sodium post top", 4400.0f, {0.519f, 0.418f}, 2000.0f, 85.0f);
        put(Fixture::HpsCobra150W, "150 W high-pressure sodium cobra head", 12000.0f, {0.519f, 0.418f}, 2000.0f, 188.0f);
        put(Fixture::LedPostTop3000K, "LED post top 3,000 K", 3500.0f, bb(3000.0f), 3000.0f, 35.0f);
        put(Fixture::LedPostTop4000K, "LED post top 4,000 K", 4200.0f, bb(4000.0f), 4000.0f, 38.0f);
        put(Fixture::LedCobra4000K, "LED cobra head 4,000 K", 5900.0f, bb(4000.0f), 4000.0f, 50.0f);
        put(Fixture::CeramicMetalHalide, "100 W ceramic metal halide", 6300.0f, {0.437f, 0.404f}, 3000.0f, 115.0f);
        put(Fixture::MercuryVapour175W, "175 W clear mercury vapour", 5500.0f, {0.315f, 0.380f}, 5700.0f, 205.0f);
        put(Fixture::LowPressureSodium90W, "90 W low-pressure sodium", 10500.0f, {0.573f, 0.426f}, 1800.0f, 112.0f);
        put(Fixture::Incandescent60W, "60 W incandescent bulb", 800.0f, bb(2700.0f), 2700.0f, 60.0f);
        put(Fixture::FluorescentT8, "4 ft T8 fluorescent, cool white", 2600.0f, {0.373f, 0.385f}, 4100.0f, 32.0f);
        put(Fixture::IncandescentPostTop, "4,000 lm incandescent in an opal globe", 3200.0f, bb(2800.0f), 2800.0f, 250.0f);
        // A flat-flame (batwing) coal-gas burner gave about 16 candlepower (~200 lm) at
        // ~1,900 K; the lantern's glass and its soot keep ~80% of it. No watts: it burns gas.
        put(Fixture::GasFlatFlame, "1870s coal-gas flat flame in a lantern", 160.0f, bb(1900.0f), 1900.0f, 0.0f);
        return t;
    }();
    return kTable[size_t(std::clamp(int(f), 0, int(Fixture::Count) - 1))];
}

float fixtureCandela(Fixture f)
{
    return fixtureInfo(f).lumens / 6.2831853f;
}

glm::vec3 fixtureColor(Fixture f)
{
    const FixtureInfo& i = fixtureInfo(f);
    return glm::mix(glm::vec3(1.0f), chromaticityToRgb(i.x, i.y), kNightSaturation) * (fixtureCandela(f) * kEngineUnitsPerCandela);
}

float fixtureRadius(Fixture f, float minLux, float maxRadius)
{
    return std::clamp(std::sqrt(fixtureCandela(f) / std::max(minLux, 0.01f)), 8.0f, maxRadius);
}

Cycling sodiumCycling(float seconds, unsigned seed)
{
    // About two minutes a cycle: ~35 s out, ~70 s warming, ~15 s at full
    // amber before the arc tube overheats and drops out again.
    unsigned h = seed * 2654435761u;
    h ^= h >> 15;
    const float period = 105.0f + float(h % 40u);
    const float phase = std::fmod(seconds + float((h >> 8) % 997u), period) / period;
    const float off = 0.3f, warm = 0.9f;
    const glm::vec3 amber = glm::mix(glm::vec3(1.0f), chromaticityToRgb(0.519f, 0.418f), kNightSaturation);
    if (phase < off)
        return {0.0f, amber};
    if (phase < warm) {
        // Warm-up: the mercury and xenon light first (dim, pink-white), then
        // sodium takes over and the colour drops to amber as it brightens.
        const float k = (phase - off) / (warm - off);
        const glm::vec3 pink = glm::mix(glm::vec3(1.0f), chromaticityToRgb(0.40f, 0.33f), kNightSaturation);
        return {0.05f + 0.95f * k * k, glm::mix(pink, amber, std::min(1.0f, k * 1.6f))};
    }
    return {1.0f, amber};
}

} // namespace redline::photometry
