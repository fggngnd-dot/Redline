// Headless checks of the volumetric clouds (clouds C1):
//
//   * the engine's noise (placement, shape, detail): the right sizes, mips,
//     and evenly spread values (so cover 0.5 really covers about half the sky);
//   * the density: nothing in clear weather, nothing below the base or above
//     the top, a believable share of the sky under fair cumulus, a solid deck
//     when overcast, storm towers reaching high;
//   * light through the cloud: clear air lets everything through, a storm
//     core hides the sun and the ground;
//   * cloud shadows: the sun hidden under a storm, shining far from it;
//   * the game's weather map (weather/CloudSky): a storm cell makes dense,
//     towering, dark cloud where it is and leaves fair sky elsewhere; a pilot
//     inside it sees a few dozen metres; the map's texels match the weather.
//
// Run RedlineCloudChecks; non-zero exit if any check failed.

#include "redline/Clouds.h"
#include "weather/CloudSky.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <string>

using namespace redline;
using namespace sandbox::weather;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

double channelMean(const clouds::NoiseVolume& v, int c)
{
    const size_t n = size_t(v.size) * v.size * v.depth;
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i)
        sum += v.data[i * 4 + size_t(c)];
    return sum / double(n) / 255.0;
}

// Share of points on a grid at height y (over 20 km) inside cloud.
double coverAt(const clouds::CloudMap& map, const clouds::Sky& sky, float y)
{
    int in = 0, all = 0;
    for (float x = -10000.0f; x < 10000.0f; x += 157.0f)
        for (float z = -10000.0f; z < 10000.0f; z += 157.0f) {
            ++all;
            if (clouds::density(map, sky, {x, y, z}, false) > 0.02f)
                ++in;
        }
    return double(in) / double(all);
}

// Highest y (step 250 m) at which any grid point is in cloud.
float topOf(const clouds::CloudMap& map, const clouds::Sky& sky)
{
    auto any = [&](float y) {
        for (float x = -6000.0f; x < 6000.0f; x += 311.0f)
            for (float z = -6000.0f; z < 6000.0f; z += 311.0f)
                if (clouds::density(map, sky, {x, y, z}, false) > 0.02f)
                    return true;
        return false;
    };
    float top = 0.0f;
    for (float y = 100.0f; y < 13000.0f; y += 250.0f)
        if (any(y))
            top = y;
    return top;
}

} // namespace

int main()
{
    std::printf("Noise\n");
    {
        const clouds::NoiseVolume& place = clouds::placementNoise();
        const clouds::NoiseVolume& shape = clouds::shapeNoise();
        const clouds::NoiseVolume& detail = clouds::detailNoise();
        check(place.size == 512 && place.depth == 1 && place.mips > 5, "placement map is 512x512 with mips", place.size);
        check(shape.size == 128 && shape.depth == 128 && shape.mips > 4, "shape volume is 128^3 with mips", shape.size);
        check(detail.size == 32 && detail.depth == 32, "detail volume is 32^3", detail.size);
        for (int c = 0; c < 4; ++c) {
            const double m = channelMean(place, c);
            check(m > 0.4 && m < 0.6, "placement channel " + std::to_string(c) + " evenly spread (mean ~0.5)", m);
        }
        const glm::vec4 a = shape.sample({0.0f, 0.0f, 0.0f}), b = shape.sample({1.0f, 1.0f, 1.0f});
        check(glm::length(a - b) < 1e-3f, "shape noise tiles (wraps seamlessly)", glm::length(a - b));
    }

    clouds::Sky sky;
    std::printf("Density\n");
    {
        const clouds::CloudMap clear = clouds::uniformMap(0.0f, 0.0f, 0.0f, 0.0f, 1500.0f);
        check(coverAt(clear, sky, 1800.0f) == 0.0, "clear sky: no cloud anywhere", coverAt(clear, sky, 1800.0f));
        check(clouds::transmittance(clear, sky, {0, 10, 0}, {0, 9000, 2000}) > 0.999f, "clear sky: the sun gets through", 1.0);

        const clouds::CloudMap fair = clouds::uniformMap(0.45f, 0.0f, 0.0f, 0.0f, 1400.0f);
        const glm::vec2 r = fair.heightRange();
        // Mid height of the heaps (their rounded undersides start a few hundred metres above the layer's base).
        const double mid = coverAt(fair, sky, 1400.0f + 600.0f);
        check(mid > 0.12 && mid < 0.65, "fair cumulus (cover 0.45): part of the sky in cloud at mid height", mid);
        {
            // No flat bottoms: where each column's cloud starts spreads over hundreds of metres
            // (rounded undersides curling up to thin edges, bases that differ heap to heap).
            std::vector<float> bases;
            for (float x = -8000.0f; x < 8000.0f; x += 233.0f)
                for (float z = -8000.0f; z < 8000.0f; z += 233.0f)
                    for (float y = r.x; y < r.x + 1500.0f; y += 25.0f)
                        if (clouds::density(fair, sky, {x, y, z}, false) > 0.02f) {
                            bases.push_back(y);
                            break;
                        }
            std::sort(bases.begin(), bases.end());
            const float spread = bases.size() > 20 ? bases[bases.size() * 9 / 10] - bases[bases.size() / 10] : 0.0f;
            check(spread > 250.0f, "fair cumulus: cloud bottoms spread over hundreds of metres, not one flat base (10-90% range, m)", spread);
        }
        check(coverAt(fair, sky, r.x - 50.0f) == 0.0, "nothing below the cloud base", coverAt(fair, sky, r.x - 50.0f));
        check(coverAt(fair, sky, r.y + 50.0f) == 0.0, "nothing above the cloud tops", coverAt(fair, sky, r.y + 50.0f));
        const float fairTop = topOf(fair, sky);
        check(fairTop > 1900.0f && fairTop < 3900.0f, "fair cumulus tops ~0.5-2.5 km above the base (the biggest heaps grow into congestus)", fairTop);

        const clouds::CloudMap deck = clouds::uniformMap(1.0f, 0.2f, 0.0f, 1.0f, 600.0f);
        const double deckCover = coverAt(deck, sky, 600.0f + 120.0f);
        check(deckCover > 0.9, "overcast stratus: a solid deck", deckCover);

        const clouds::CloudMap storm = clouds::uniformMap(0.8f, 1.0f, 1.0f, 0.0f, 900.0f);
        // The tower comes from the storms the game finds in the map (CloudSky::findStorms): one here.
        clouds::Sky stormSky;
        stormSky.storms[0] = glm::vec4(0.0f, 0.0f, 4000.0f, 900.0f + 0.85f);
        const float stormTop = topOf(storm, stormSky);
        check(stormTop > 10000.0f, "a thunderhead's tower reaches past 10 km", stormTop);
        check(topOf(storm, sky) < 7000.0f, "without a storm found there, no tower", topOf(storm, sky));
        // About as wide as it is tall: still in cloud 3 km from its axis at 5 km up.
        check(clouds::density(storm, stormSky, {3000.0f, 5000.0f, 0.0f}, false) > 0.05f ||
                  clouds::density(storm, stormSky, {0.0f, 5000.0f, 3000.0f}, false) > 0.05f,
              "a thunderhead is wide (cloud 3 km out at 5 km up)", clouds::density(storm, stormSky, {3000.0f, 5000.0f, 0.0f}, false));
        // The anvil streams out downwind (+x) at ~10-11 km, far past the tower.
        float anvil = 0.0f;
        for (float y = 9800.0f; y < 11800.0f; y += 200.0f)
            anvil = std::max(anvil, clouds::density(storm, stormSky, {12000.0f, y, 0.0f}, false));
        check(anvil > 0.05f, "its anvil spreads out downwind at the top", anvil);
        float core = 1.0f;
        for (float x = -2000.0f; x < 2000.0f; x += 400.0f)
            core = std::min(core, clouds::transmittance(storm, stormSky, {x, 1200.0f, 0.0f}, {x, 6000.0f, 0.0f}));
        check(core < 0.01f, "a storm core hides the sky completely", core);
    }

    std::printf("Weather map (CloudSky)\n");
    {
        WeatherSystem wx(7);
        wx.frozen = true;
        wx.setRegime(Regime::Fair, true);
        const glm::vec2 stormAt{-4000.0f, 2000.0f};
        wx.spawnStorm(stormAt, CellKind::Thunderstorm, 0.85f);
        CloudSky sky2;
        sky2.buildAll(wx, 10000.0f);
        const clouds::CloudMap& m = sky2.map();
        check(m.valid() && m.size == CloudSky::kMapSize, "the map is built", m.size);
        const glm::vec4 inStorm = m.sample(stormAt), farAway = m.sample({7000.0f, -7000.0f});
        check(inStorm.w > farAway.w + 0.3f, "the storm's cloud is dark and wet, fair sky elsewhere is not", inStorm.w - farAway.w);
        check(inStorm.y > 0.8f, "the storm cell is towering cloud (cumulonimbus)", inStorm.y);
        const uint32_t t = CloudSky::texelFor(wx.at({stormAt.x, 0.0f, stormAt.y}));
        check(std::abs(float(t & 255u) / 255.0f - inStorm.x) < 0.1f, "map texel matches the weather there", inStorm.x);
        {
            // The map is built on the worker threads: texel for texel what one thread makes.
            // (REDLINE_NO_PARALLEL=1 builds it on one thread, to compare the time)
            const float extent = m.extent, cell = extent / float(CloudSky::kMapSize);
            int wrong = 0;
            for (int z = 0; z < CloudSky::kMapSize; ++z)
                for (int x = 0; x < CloudSky::kMapSize; ++x) {
                    const glm::vec3 p(m.origin.x + (float(x) + 0.5f) * cell, 0.0f, m.origin.y + (float(z) + 0.5f) * cell);
                    const uint32_t want = CloudSky::withBanks(CloudSky::withLowDeck(CloudSky::texelFor(wx.at(p)), 0.0f),
                                                              glm::vec2(p.x, p.z), 10000.0f, sky2.banks());
                    uint32_t got = 0;
                    std::memcpy(&got, &m.rgba[(size_t(z) * CloudSky::kMapSize + size_t(x)) * 4], 4);
                    wrong += (got & 0xFF00FFFFu) != (want & 0xFF00FFFFu); // (byte 2: findStorms evens out the storm cores' bases)
                }
            check(wrong == 0, "the map built on worker threads is the one-thread map, texel for texel (wrong)", wrong);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 8; ++i)
                sky2.buildAll(wx, 10000.0f);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 8.0;
            // (a whole map is 8 frames' rows: the game builds 1/8 of this a frame)
            std::printf("  a whole weather map: %.2f ms (%.3f ms a frame in play)\n", ms, ms / 8.0);
        }
        float thickest = 1e9f;
        glm::vec3 inside{0.0f};
        for (float y = 1000.0f; y < 7000.0f; y += 100.0f)
            for (float dx = -1200.0f; dx <= 1200.0f; dx += 150.0f) {
                const glm::vec3 p(stormAt.x + dx, y, stormAt.y);
                const float s = sky2.sightDistance(p);
                if (s < thickest) {
                    thickest = s;
                    inside = p;
                }
            }
        check(sky2.inCloud(inside), "a plane flying into the storm is in cloud", inside.y);
        check(thickest < 150.0f, "inside the storm a pilot sees under 150 m", thickest);
        check(sky2.sightDistance({7000.0f, 100.0f, -7000.0f}) > 1e8f, "low over clear ground: no cloud in the way", 1.0);
        const float down = sky2.visibility({stormAt.x, 9000.0f, stormAt.y}, {stormAt.x, 50.0f, stormAt.y});
        check(down < 0.05f, "a helicopter above the storm can't see the ground under it", down);
        const glm::vec3 sunUp = glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f));
        const float underStorm = sky2.sunVisibility({stormAt.x, 5.0f, stormAt.y}, sunUp);
        // Fair-weather cumulus shade some spots (whole fields of them), so average over ~50 km2.
        float clearGround = 0.0f;
        for (int i = 0; i < 7; ++i)
            for (int j = 0; j < 7; ++j)
                clearGround += sky2.sunVisibility({-19000.0f + 1100.0f * float(i), 5.0f, -10000.0f + 1100.0f * float(j)}, sunUp) / 49.0f; // upwind: clear of its anvil
        check(underStorm < 0.05f, "under the storm the sun is hidden (cloud shadow)", underStorm);
        check(clearGround > 0.6f, "in fair weather far away the sun shines on most of the ground", clearGround);
    }

    {
        // Clouds C4: water on the lens gathers in cloud and clears in clear air.
        sandbox::weather::LensWater lw;
        for (int i = 0; i < 180; ++i) lw.update(0.3f, 60.0f, 1.0f / 60.0f); // 3 s through cloud at 60 m/s
        const float wet = lw.water;
        check(wet > 0.8f, "three seconds in cloud wets the lens", wet);
        check(lw.streak > 0.5f, "at 60 m/s the drops streak back", lw.streak);
        for (int i = 0; i < 900; ++i) lw.update(0.0f, 60.0f, 1.0f / 60.0f); // 15 s in clear air
        check(lw.water < 0.02f, "out in clear air the slipstream clears it", lw.water);
        check(sandbox::weather::cloudBuffet(0.0f, 80.0f) == 0.0f, "no buffeting in clear air", 0.0);
        const float edge = sandbox::weather::cloudBuffet(0.05f, 60.0f), heart = sandbox::weather::cloudBuffet(0.5f, 60.0f);
        check(heart > edge * 2.0f && heart < 0.45f, "a heap's heart buffets harder than its edge (and within reason)", heart);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll cloud checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
