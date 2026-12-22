// The physical sky (redline/Atmosphere.h, Unreal 5.9 study U2): the tables
// behave like Earth's air. CPU only.
#include "redline/Atmosphere.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

using namespace redline;
using namespace redline::atmosphere;

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
glm::vec3 sunAt(float elevationDeg)
{
    const float e = elevationDeg * 3.14159265f / 180.0f;
    return {std::cos(e), std::sin(e), 0.0f};
}
float lum(const glm::vec3& c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }
} // namespace

int main()
{
    Model m;
    const auto t0 = std::chrono::steady_clock::now();
    m.build(Params::earth());
    const double buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("tables built in %.1f ms\n", buildMs);
    check(buildMs < 2000.0, "transmittance + multiple scattering build in under 2 s");

    // Sunlight through the air.
    const glm::vec3 noonT = m.transmittance(0.0f, 1.0f);
    check(noonT.x > 0.85f && noonT.z > 0.6f && noonT.x > noonT.z, "overhead sun: most light gets through, a little bluer light lost");
    const glm::vec3 lowT = m.transmittance(0.0f, std::sin(2.0f * 3.14159265f / 180.0f));
    check(lowT.x > 3.0f * lowT.z, "sun 2 degrees up: light is strongly reddened");
    check(m.transmittance(0.0f, -0.2f) == glm::vec3(0.0f), "sun below the horizon: none reaches the ground");
    check(m.transmittance(8000.0f, 0.1f).z > m.transmittance(0.0f, 0.1f).z, "higher up, less air in the way");

    // The sky's colour.
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 zenithNoon = m.skyRadiance(up, sunAt(60.0f), 2.0f);
    check(zenithNoon.z > zenithNoon.x * 1.8f, "noon zenith is blue");
    const glm::vec3 towardSunset = m.skyRadiance(glm::normalize(glm::vec3(1.0f, 0.03f, 0.0f)), sunAt(1.0f), 2.0f);
    check(towardSunset.x > towardSunset.z, "toward the setting sun, the horizon glows orange-red");
    const glm::vec3 horizonNoon = m.skyRadiance(glm::normalize(glm::vec3(0.0f, 0.02f, 1.0f)), sunAt(60.0f), 2.0f);
    check(lum(horizonNoon) > lum(zenithNoon), "the horizon is brighter than the zenith at noon");
    const glm::vec3 nearSun = m.skyRadiance(glm::normalize(glm::vec3(1.0f, 1.6f, 0.0f)), sunAt(60.0f), 2.0f);
    const glm::vec3 awaySun = m.skyRadiance(glm::normalize(glm::vec3(-1.0f, 1.6f, 0.0f)), sunAt(60.0f), 2.0f);
    check(lum(nearSun) > 1.2f * lum(awaySun), "the sky is brighter round the sun (haze forward scattering)");
    const glm::vec3 dusk = m.skyRadiance(up, sunAt(-4.0f), 2.0f);
    check(lum(dusk) > 0.0f && lum(dusk) < 0.1f * lum(zenithNoon), "civil twilight: the sky still glows, far dimmer");
    check(dusk.z > dusk.x, "twilight zenith stays blue (ozone)");

    // Hazier air.
    Model hazy;
    hazy.build(Params::earth().weathered(4.0f, 0.0f));
    const glm::vec3 hz = hazy.skyRadiance(up, sunAt(60.0f), 2.0f);
    check(hz.x / hz.z > zenithNoon.x / zenithNoon.z, "haze washes the blue out of the sky");

    // Aerial perspective.
    const glm::vec3 flat = glm::normalize(glm::vec3(0.0f, 0.01f, 1.0f));
    const glm::vec4 near = m.aerial(flat, sunAt(40.0f), 2.0f, 100.0f);
    const glm::vec4 far = m.aerial(flat, sunAt(40.0f), 2.0f, 15000.0f);
    check(near.w > 0.98f && far.w < near.w && far.w > 0.3f, "15 km of air fades the far shore, 100 m almost nothing");
    check(lum(glm::vec3(far)) > 5.0f * lum(glm::vec3(near)), "far away picks up more blue-grey air light");
    check(far.z > far.x, "the haze over distance is bluish on a clear day");

    // Tables.
    std::vector<float> sky, ap;
    auto t1 = std::chrono::steady_clock::now();
    m.buildSkyView(sunAt(30.0f), 2.0f, sky);
    const double skyMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    t1 = std::chrono::steady_clock::now();
    m.buildAerial(sunAt(30.0f), 2.0f, ap);
    const double apMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    std::printf("sky view %.1f ms, aerial perspective %.1f ms\n", skyMs, apMs);
    check(sky.size() == size_t(Model::kSkyW) * Model::kSkyH * 4 && ap.size() == size_t(Model::kApSize) * Model::kApSize * Model::kApSize * 4,
          "table sizes");
    check(std::abs(Model::skyViewElevation(Model::skyViewV(0.3f)) - 0.3f) < 1e-4f &&
              std::abs(Model::skyViewElevation(Model::skyViewV(-0.7f)) + 0.7f) < 1e-4f,
          "sky-view elevation mapping round-trips");
    // The table agrees with a direct march at a texel centre.
    {
        const int x = 40, y = 80;
        const float el = Model::skyViewElevation((y + 0.5f) / Model::kSkyH);
        const float az = (x + 0.5f) / Model::kSkyW * 3.14159265f;
        const glm::vec3 dir(std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az));
        const glm::vec3 direct = m.skyRadiance(dir, sunAt(30.0f), 2.0f, 30);
        const float* p = &sky[(size_t(y) * Model::kSkyW + x) * 4];
        check(std::abs(p[0] - direct.x) < 1e-3f * (1.0f + direct.x) && std::abs(p[2] - direct.z) < 1e-3f * (1.0f + direct.z),
              "sky-view table matches the direct march");
    }
    bool apMonotonic = true;
    for (int s = 1; s < Model::kApSize; ++s)
        if (ap[(size_t(20) * Model::kApSize * Model::kApSize + s * Model::kApSize + 10) * 4 + 3] >
            ap[(size_t(20) * Model::kApSize * Model::kApSize + (s - 1) * Model::kApSize + 10) * 4 + 3] + 1e-6f)
            apMonotonic = false;
    check(apMonotonic, "aerial perspective transmittance only falls with distance");

    const glm::vec3 E = m.skyIrradianceUp(sunAt(60.0f), 2.0f);
    check(E.z > E.x && lum(E) > 0.0f, "skylight on the ground at noon is blue");
    std::printf("noon zenith %.4f %.4f %.4f, skylight %.4f %.4f %.4f\n", zenithNoon.x, zenithNoon.y, zenithNoon.z, E.x, E.y, E.z);

    // The game's sky colours (Environment::forSun physicalSky): noon blue, a
    // red-orange sun at sunset, the zenith still blue in the blue hour.
    {
        const auto t0 = std::chrono::steady_clock::now();
        atmosphere::SkyColours noon = atmosphere::skyColours(sunAt(60.0f));
        const double firstMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const auto t1 = std::chrono::steady_clock::now();
        atmosphere::SkyColours set = atmosphere::skyColours(sunAt(2.0f));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        atmosphere::SkyColours blue = atmosphere::skyColours(sunAt(-4.0f));
        std::printf("sky colours: first %.1f ms, then %.2f ms; sunset sun %.3f %.3f %.3f; blue hour zenith %.5f %.5f %.5f\n", firstMs, ms,
                    set.sun.x, set.sun.y, set.sun.z, blue.zenith.x, blue.zenith.y, blue.zenith.z);
        check(noon.zenith.z > noon.zenith.x * 2.0f, "noon zenith is deep blue");
        check(set.sun.x > set.sun.y && set.sun.y > set.sun.z * 1.5f, "the setting sun is red-orange");
        check(blue.zenith.z > blue.zenith.x && lum(blue.zenith) > 0.0f, "blue hour: the zenith stays blue (ozone)");
        check(set.horizon.x / set.horizon.z > noon.horizon.x / noon.horizon.z, "the horizon warms at sunset");
        check(ms < 2.0, "sky colours cost under 2 ms a call");
    }

    std::printf(failures ? "%d FAILED\n" : "All atmosphere checks passed\n", failures);
    return failures ? 1 : 0;
}
