// Kaskaw's water (water milestone 1): the wind-wave growth law matches the
// forecasters' numbers, the waves hold the significant height the sea state
// asks for, the CPU's height solve lands on the surface the shaders draw,
// the shaders' formula (copied here line for line) agrees with the game's,
// crests never loop even in a storm, sheltered water stays calm, gales build
// over minutes with the chop first, and the same seed gives the same sea.
//
// Run RedlineWaterChecks; non-zero exit if any check failed.

#include "Island.h"
#include "World.h"
#include "water/WaterSystem.h"
#include "water/WaterDetail.h"
#include "water/WaterFields.h"
#include "water/Waves.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <string>

using namespace sandbox;
using namespace sandbox::water;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool near(double a, double b, double frac) { return std::abs(a - b) <= std::abs(b) * frac; }

// The shaders' lakeWaves() (GLShaders.inl / D3D12Shaders.inl), copied line for
// line from GLSL so a change to one without the other shows up here.
glm::vec3 shaderLakeWaves(const Packed& p, glm::vec2 xz, float detail, glm::vec3& normal, float& crest)
{
    auto waveExposure = [&](glm::vec2 q) {
        glm::vec2 g = glm::clamp((q - glm::vec2(p.gridInfo.x, p.gridInfo.y)) * p.gridInfo.z - 0.5f, glm::vec2(0.0f), glm::vec2(9.0f));
        glm::ivec2 i0 = glm::min(glm::ivec2(glm::floor(g)), glm::ivec2(8));
        glm::vec2 t = g - glm::vec2(i0);
        int n00 = i0.y * 10 + i0.x;
        float a = p.grid[size_t(n00 / 4)][n00 % 4];
        float b = p.grid[size_t((n00 + 1) / 4)][(n00 + 1) % 4];
        float c = p.grid[size_t((n00 + 10) / 4)][(n00 + 10) % 4];
        float d = p.grid[size_t((n00 + 11) / 4)][(n00 + 11) % 4];
        return glm::mix(glm::mix(a, b, t.x), glm::mix(c, d, t.x), t.y);
    };
    float e = glm::clamp(waveExposure(xz), 0.0f, 1.0f);
    float slope = p.gridInfo.w * e;
    float side = slope > p.info.y ? p.info.y / slope : 1.0f;
    glm::vec2 rel = xz - glm::vec2(p.gridInfo.x, p.gridInfo.y);
    int count = int(p.info.x + 0.5f);
    glm::vec3 disp(0.0f);
    glm::vec3 n(0.0f, 1.0f, 0.0f);
    glm::vec3 jac(0.0f);
    for (int i = 0; i < 16; ++i) {
        if (i >= count)
            break;
        glm::vec4 w = p.waves[size_t(i)];
        glm::vec2 d(std::cos(w.x), std::sin(w.x));
        float a = w.z * e * (w.y > 0.6f ? detail : 1.0f);
        float h = a * side;
        float ph = w.y * glm::dot(d, rel) + w.w - std::sqrt(9.81f * w.y) * p.info.z;
        float c = std::cos(ph), sn = std::sin(ph);
        disp.x += h * d.x * c;
        disp.z += h * d.y * c;
        disp.y += a * sn;
        n.x -= d.x * w.y * a * c;
        n.z -= d.y * w.y * a * c;
        n.y -= w.y * h * sn;
        jac -= w.y * h * sn * glm::vec3(d.x * d.x, d.y * d.y, d.x * d.y);
    }
    normal = glm::normalize(n);
    float squeeze = 1.0f - ((1.0f + jac.x) * (1.0f + jac.y) - jac.z * jac.z);
    crest = glm::clamp(squeeze * 2.0f, 0.0f, 1.0f);
    return disp;
}

// A test lake: land west of x = 0, open water from 0 to 6 km east, land again
// beyond, and a 50 m river channel running west into the land at z = 0.
WaterGeography testLake()
{
    WaterGeography g;
    g.shoreDistance = [](glm::vec2 p) { return std::max(-p.x, p.x - 6000.0f); };
    g.inRiver = [](glm::vec2 p) { return p.x < 0.0f && std::abs(p.y) < 25.0f; };
    g.halfSize = 20000.0f;
    g.stillLevel = -1.0f;
    return g;
}

const glm::vec2 kFromWest{12.0f, 0.0f};

} // namespace

int main()
{
    std::printf("Wind waves: the Shore Protection Manual growth law\n");
    {
        const float hs = significantHeight(10.0f, 100000.0f), tp = peakPeriod(10.0f, 100000.0f);
        check(near(hs, 1.6, 0.1), "20 kt over 100 km: Hs about 1.6 m (NWS: 1-2 m)", hs);
        check(near(tp, 6.2, 0.1), "and a peak period about 6.2 s", tp);
        const float gale = significantHeight(20.0f, 200000.0f);
        check(gale > 4.0f && gale < 5.2f, "a 20 m/s gale over 200 km: 4-5 m seas (open Lake Michigan storms)", gale);
        const float full = significantHeight(10.0f, 1e9f);
        check(near(full, 0.2433 * 100.0 / 9.81, 0.01), "unlimited fetch stops at the fully developed sea", full);
        check(significantHeight(10.0f, 4000.0f) < 0.4f, "a 4 km pond in 20 kt: under 0.4 m", significantHeight(10.0f, 4000.0f));
        check(near(waveSpeed(6.2831853f / 40.0f), 7.9, 0.02), "a 40 m wave travels at 7.9 m/s (deep water)", waveSpeed(6.2831853f / 40.0f));
    }

    std::printf("The waves hold the sea state\n");
    for (float u : {4.0f, 10.0f, 18.0f, 26.0f}) {
        WaveSlots slots(7);
        const SeaTarget t = seaTarget(glm::vec2(u, 0.0f), 150000.0f, u > 20.0f ? 0.8f : 0.0f);
        slots.settle(t);
        const Surface s = slots.surface(glm::vec2(0.0f));
        const float hs = surfaceHs(s);
        check(near(hs, t.hs, 0.05), "wind " + std::to_string(int(u)) + " m/s: settled Hs matches the target " + std::to_string(t.hs), hs);
        // Measured off the surface itself: 4 x the standard deviation of the elevation.
        double sum = 0.0, sum2 = 0.0;
        int n = 0;
        for (int j = 0; j < 60; ++j)
            for (int i = 0; i < 60; ++i) {
                const float y = elevation(s, glm::vec2(float(i) * 7.3f, float(j) * 6.1f), 1.0f, float(i + j) * 0.37f);
                sum += y;
                sum2 += double(y) * y;
                ++n;
            }
        const double mean = sum / n, sd = std::sqrt(std::max(0.0, sum2 / n - mean * mean));
        check(near(4.0 * sd, t.hs, 0.25), "  and the water measured off the surface agrees (4 sigma)", 4.0 * sd);
        bool looped = false;
        for (int j = 0; j < 80 && !looped; ++j)
            for (int i = 0; i < 80; ++i) {
                glm::vec3 nrm;
                displacement(s, glm::vec2(float(i) * 0.9f, float(j) * 1.1f), 1.0f, 0.0f, &nrm);
                if (nrm.y <= 0.05f) {
                    looped = true;
                    break;
                }
            }
        check(!looped, "  crests never loop over", 0.0);
    }

    std::printf("The height the physics reads is the surface the shaders draw\n");
    {
        WaterSystem ws(11, testLake());
        const glm::vec3 focus(3000.0f, 0.0f, 400.0f);
        ws.settle(glm::vec2(15.0f, 3.0f), 0.3f, focus);
        ws.renderAhead = 0.007f;
        const Packed p = ws.pack();
        float worstSolve = 0.0f, worstShader = 0.0f;
        for (int j = -8; j <= 8; ++j)
            for (int i = -8; i <= 8; ++i) {
                const glm::vec2 x0 = glm::vec2(focus.x, focus.z) + glm::vec2(float(i) * 21.7f, float(j) * 19.3f);
                // A still point moves to x0 + D; the solve must find the same height there.
                const float e = ws.exposureAt(x0);
                const glm::vec3 d = displacement(ws.surface(), x0, e, ws.renderAhead);
                const glm::vec2 moved = x0 + glm::vec2(d.x, d.z);
                const float solved = ws.heightAt(moved, nullptr, ws.renderAhead) - (-1.0f);
                worstSolve = std::max(worstSolve, std::abs(solved - d.y));
                // The shader's formula at the same still point.
                glm::vec3 nShader, nGame;
                float cS, cG;
                const glm::vec3 ds = shaderLakeWaves(p, x0, 1.0f, nShader, cS);
                displacement(ws.surface(), x0, e, ws.renderAhead, &nGame, &cG);
                worstShader = std::max({worstShader, glm::length(ds - d), glm::length(nShader - nGame), std::abs(cS - cG)});
            }
        check(worstSolve < 0.03f, "the height solve lands on the moved surface (worst error, m)", worstSolve);
        check(worstShader < 0.002f, "the shaders' formula matches the game's (worst difference)", worstShader);
        check(ws.hsNow() > 1.0f, "a 15 m/s wind over the test lake makes a real sea (Hs, m)", ws.hsNow());
    }

    std::printf("Shelter: fetch, shores and rivers\n");
    {
        WaterSystem ws(3, testLake());
        ws.settle(kFromWest, 0.0f, glm::vec3(3000.0f, 0.0f, 0.0f));
        const float upwind = ws.exposureAt({150.0f, 1000.0f}), downwind = ws.exposureAt({5700.0f, 1000.0f});
        check(downwind > 0.6f, "the far (downwind) shore takes the sea", downwind);
        check(upwind < downwind * 0.5f, "the upwind shore stays calmer", upwind);
        const float river = ws.exposureAt({-2000.0f, 0.0f});
        check(river > 0.02f && river < 0.12f, "the river only ripples", river);
        check(ws.exposureAt({-2000.0f, 900.0f}) == 0.0f, "dry land has no waves", ws.exposureAt({-2000.0f, 900.0f}));
        check(ws.fetchAt({5900.0f, 0.0f}, {1.0f, 0.0f}) > 100000.0f, "the far shore's fetch, scaled to Kaskaw (m)", ws.fetchAt({5900.0f, 0.0f}, {1.0f, 0.0f}));
    }

    std::printf("Storms build the sea over minutes, the chop first\n");
    {
        WaterSystem ws(5, testLake());
        const glm::vec3 focus(5000.0f, 0.0f, 0.0f);
        ws.settle(glm::vec2(1.0f, 0.0f), 0.0f, focus);
        const float calm = ws.hsNow();
        check(calm < 0.15f, "calm morning: a ripple (Hs, m)", calm);
        const float dt = 1.0f / 30.0f;
        float shortAt20 = 0.0f, longAt20 = 0.0f;
        for (int i = 0; i < int(20.0f / dt); ++i)
            ws.step(dt, glm::vec2(20.0f, 0.0f), 0.8f, focus);
        const float hs20 = ws.hsNow();
        for (int w = 0; w < ws.surface().count; ++w) {
            const Wave& x = ws.surface().waves[size_t(w)];
            const float kp = std::pow(6.2831853f / ws.target().tp, 2.0f) / 9.81f;
            (x.k > 3.0f * kp ? shortAt20 : longAt20) += x.amp;
        }
        for (int i = 0; i < int(900.0f / dt); ++i)
            ws.step(dt, glm::vec2(20.0f, 0.0f), 0.8f, focus);
        const float hs900 = ws.hsNow();
        check(hs20 > calm * 3.0f, "20 s into a gust front the chop is up (Hs, m)", hs20);
        check(hs20 < hs900 * 0.7f, "but the sea isn't built yet", hs20 / hs900);
        check(near(hs900, ws.target().hs, 0.2), "after 15 minutes it holds the gale's sea (Hs, m)", hs900);
        check(ws.target().hs > 2.5f, "a gale across the lake: a 2.5 m+ sea", ws.target().hs);
        bool smooth = true;
        float prev = ws.heightAt({5000.0f, 0.0f});
        for (int i = 0; i < 600; ++i) {
            ws.step(dt, glm::vec2(20.0f, 0.0f) + glm::vec2(0.0f, float(i) * 0.01f), 0.8f, focus);
            const float h = ws.heightAt({5000.0f, 0.0f});
            if (std::abs(h - prev) > 0.6f)
                smooth = false;
            prev = h;
        }
        check(smooth, "the surface never jumps while the wind turns", prev);
    }

    std::printf("Determinism\n");
    {
        WaterSystem a(9, testLake()), b(9, testLake());
        const glm::vec3 focus(4000.0f, 0.0f, 0.0f);
        for (int i = 0; i < 600; ++i) {
            a.step(1.0f / 60.0f, glm::vec2(9.0f, 2.0f), 0.1f, focus);
            b.step(1.0f / 60.0f, glm::vec2(9.0f, 2.0f), 0.1f, focus);
        }
        check(a.heightAt({4100.0f, 30.0f}) == b.heightAt({4100.0f, 30.0f}), "same seed, same sea", a.heightAt({4100.0f, 30.0f}));
    }

    std::printf("Kaskaw: Lake Kaskaw in a west wind\n");
    {
        const float worldSize = WorldSettings{}.chunksPerSide * WorldSettings{}.blocksPerChunk * 78.0f;
        const Island island(1, glm::vec2(-worldSize * 0.5f), worldSize, {});
        WaterGeography g;
        g.shoreDistance = [&](glm::vec2 p) { return island.shoreDistance(p); };
        g.inRiver = [&](glm::vec2 p) {
            const RiverInfo r = island.river(p);
            return r.distance < r.halfWidth;
        };
        g.halfSize = worldSize * 0.5f;
        WaterSystem ws(2, g);
        // A west wind blows toward +x: the lake's east (far) side takes the sea.
        ws.settle(glm::vec2(18.0f, 0.0f), 0.5f, glm::vec3(3000.0f, 0.0f, 0.0f));
        const float east = ws.exposureAt({4900.0f, 0.0f}), west = ws.exposureAt({1250.0f, -1000.0f});
        std::printf("  %s\n", ws.describe().c_str());
        check(ws.target().hs > 2.0f, "an 18 m/s west wind raises a 2 m+ sea on Lake Kaskaw", ws.target().hs);
        check(east > west, "the far east shore is rougher than the Shy Town shore", east - west);
    }

    std::printf("The fine detail: an FFT sea of the short waves (water look W1)\n");
    {
        const DetailFrame a = detailFrame(0.0f), b = detailFrame(kDetailLoop), c = detailFrame(kDetailLoop * 0.37f);
        double loopDiff = 0.0, changed = 0.0, msx = 0.0, msz = 0.0, folded = 0.0, hmax = 0.0;
        const size_t n = a.sx.size();
        for (size_t q = 0; q < n; ++q) {
            loopDiff = std::max(loopDiff, double(std::fabs(a.sx[q] - b.sx[q]) + std::fabs(a.height[q] - b.height[q])));
            changed += std::fabs(a.height[q] - c.height[q]);
            msx += double(c.sx[q]) * c.sx[q];
            msz += double(c.sz[q]) * c.sz[q];
            folded += c.jacobian[q] < 0.6f ? 1.0 : 0.0;
            hmax = std::max(hmax, double(std::fabs(c.height[q])));
        }
        check(loopDiff < 1e-3, "it loops: the sea after one loop is the sea it started as", loopDiff);
        check(changed / double(n) > 0.003, "and it moves in between (mean change, m)", changed / double(n));
        // Cox and Munk (1954): mean square slope 0.003 + 5.12e-3 U (upwind) for the whole sea; the short waves
        // carry most of it. Upwind slopes steeper than crosswind (Cox-Munk: 3.16e-3 U vs 0.003 + 1.92e-3 U).
        const double ms = msx / double(n) + msz / double(n);
        check(ms > 0.01 && ms < 0.045, "mean square slope of the short waves at 8 m/s (Cox-Munk whole sea 0.044)", ms);
        check(msx > msz, "steeper along the wind than across it (upwind/crosswind)", msx / std::max(msz, 1e-9));
        check(folded / double(n) > 0.002 && folded / double(n) < 0.08, "a few crests bunch up to break (share)", folded / double(n));
        check(hmax < 0.4, "short waves, small: the highest under 40 cm (m)", hmax);
        const DetailAtlas atlas = buildDetailAtlas();
        check(atlas.size == uint32_t(4 * (kDetailN + 2)) && atlas.rgba.size() == size_t(atlas.size) * atlas.size * 4,
              "the renderers' atlas: 4 x 4 frames with borders", atlas.size);
        check(detailStrength(0.0f) < 0.2f && detailStrength(8.0f) > 0.8f, "glassy in a calm, rippled by a breeze", detailStrength(8.0f));
    }

    std::printf("The close-up fields: the bed seen through the water, rings on it (water look W2)\n");
    {
        // Depth coding: centimetres in the shallows, metres far out, both ways through a byte.
        double worst = 0.0;
        for (float d : {0.0f, 0.05f, 0.3f, 1.0f, 2.5f, 6.0f})
            worst = std::max(worst, double(std::fabs(decodeBedDepth(float(encodeBedDepth(d)) / 255.0f) - d)));
        check(worst < 0.12, "bed depth survives its byte to 6 m (worst error, m)", worst);
        check(std::fabs(decodeBedDepth(float(encodeBedDepth(0.1f)) / 255.0f) - 0.1f) < 0.03, "ankle deep stays ankle deep (+-3 cm)",
              decodeBedDepth(float(encodeBedDepth(0.1f)) / 255.0f));
        check(decodeBedDepth(float(encodeBedDepth(-1.0f)) / 255.0f) < -0.8f, "dry land reads as dry land", decodeBedDepth(float(encodeBedDepth(-1.0f)) / 255.0f));
        // A beach: sand shelving 1 in 30 out from x = 0, a sea wall along z = 300.
        WaterBedMap bed;
        auto beach = [](glm::vec2 p) {
            WaterBedMap::Sample s;
            s.depth = p.y > 300.0f ? -2.0f : p.x / 30.0f;
            return s;
        };
        check(bed.update({0.0f, 0.0f}, beach), "the bed map builds round the camera", 1.0);
        check(!bed.update({100.0f, 50.0f}, beach), "and stays put while the camera stays near", 0.0);
        check(std::fabs(bed.depthAt({60.0f, 0.0f}) - 2.0f) < 0.15f, "60 m out from the beach: 2 m of water", bed.depthAt({60.0f, 0.0f}));
        const int i = int((296.0f - bed.origin().y) / WaterBedMap::kCell) * WaterBedMap::kCells + int((150.0f - bed.origin().x) / WaterBedMap::kCell);
        check(bed.bytes()[size_t(i) * 2 + 1] > 128, "deep water against the wall counts as hard (waves burst there)", bed.bytes()[size_t(i) * 2 + 1]);
        std::vector<glm::uvec4> rows;
        bed.pack(rows);
        check(rows.size() == size_t(WaterBedMap::kRows), "the renderers' rows: 8 cells a row", double(rows.size()));
        check(bed.update({700.0f, 0.0f}, beach), "it moves on when the camera has gone 256 m", 1.0);

        // Rings: a stone dropped in still water.
        RippleField r;
        r.setQuality(2);
        r.step(0.0f, {0.0f, 0.0f}, 0.0f);
        r.push({0.0f, 0.0f}, 0.2f, 0.04f, 0.5f);
        for (int k = 0; k < 120; ++k) // 2 s
            r.step(1.0f / 60.0f, {0.0f, 0.0f}, 0.0f);
        // Where is the ring? The biggest swing along a line out from the centre.
        float best = 0.0f, at = 0.0f;
        for (float x = 0.0f; x < 6.0f; x += 0.125f)
            best = std::max(best, std::fabs(r.heightAt({x, 0.0f})));
        for (float x = 0.0f; x < 6.0f; x += 0.125f)
            if (std::fabs(r.heightAt({x, 0.0f})) > best * 0.15f)
                at = x;
        check(at > 1.0f && at < 2.6f, "after 2 s the rings reach 1-2 m out (front, m)", at);
        check(std::fabs(r.heightAt({20.0f, 0.0f})) < 1e-5f, "and hasn't reached 20 m", r.heightAt({20.0f, 0.0f}));
        auto peak = [&] {
            float m = 0.0f;
            for (float z = -6.0f; z <= 6.0f; z += 0.25f)
                for (float x = -6.0f; x <= 6.0f; x += 0.25f)
                    m = std::max(m, std::fabs(r.heightAt({x, z})));
            return m;
        };
        const float p2 = peak();
        for (int k = 0; k < 360; ++k) // 6 s more
            r.step(1.0f / 60.0f, {0.0f, 0.0f}, 0.0f);
        check(peak() < p2 * 0.35f, "rings die away within seconds (highest left, share of 2 s in)", peak() / std::max(p2, 1e-12f));
        check(r.foamAt({0.0f, 0.0f}) < 0.05f, "and the white water with them", r.foamAt({0.0f, 0.0f}));
        // The sheet follows the camera: a ring stays where it was in the world.
        r.push({3.0f, 2.0f}, 0.3f, 0.05f);
        const float before = r.heightAt({3.0f, 2.0f});
        r.step(0.0f, {9.0f, -4.0f}, 0.0f);
        check(std::fabs(r.heightAt({3.0f, 2.0f}) - before) < 1e-6f, "the camera moves on, the dent stays put in the world", r.heightAt({3.0f, 2.0f}));
        // Rain roughens the whole sheet.
        RippleField rain;
        rain.setQuality(1);
        for (int k = 0; k < 120; ++k)
            rain.step(1.0f / 60.0f, {0.0f, 0.0f}, 10.0f);
        check(rain.energy() > 1e-4f, "10 mm/h of rain dimples the water everywhere (mean |h|, m)", rain.energy());
        RippleField off;
        off.setQuality(0);
        off.step(0.016f, {0.0f, 0.0f}, 10.0f);
        std::vector<glm::uvec4> rrows;
        off.pack(rrows);
        r.pack(rrows);
        check(off.cells() == 0 && rrows.size() == size_t(256 * 256 / 4), "quality off: no sheet; high: 256 x 256 cells, 4 a row", double(rrows.size()));
        const FieldConstants fc = fieldConstants(bed, r);
        check(fc.fields.x == 256.0f && fc.fields.y == 256.0f && fc.fields.w == float(WaterBedMap::kRows) && std::fabs(1.0f / fc.ripple.z - 0.25f) < 1e-6f,
              "the shaders' constants: sizes, rows, 25 cm cells", fc.fields.w);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll water checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
