// Volumetric clouds (clouds C1): the noise textures, the weather map and the
// CPU copy of the shaders' density. See redline/Clouds.h.
#include "redline/Clouds.h"

#include <cstdlib>
#include <glm/geometric.hpp>
#include "redline/DiskCache.h"
#include "redline/Log.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

namespace redline::clouds {

namespace {

float clamp01(float v) { return std::min(std::max(v, 0.0f), 1.0f); }
float smooth(float a, float b, float x)
{
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
float remap(float v, float lo, float hi, float a, float b) { return a + (v - lo) / std::max(hi - lo, 1e-5f) * (b - a); }
float mixf(float a, float b, float t) { return a + (b - a) * t; }

uint32_t hash3(int x, int y, int z, uint32_t seed)
{
    uint32_t h = seed * 0x9E3779B1u;
    h ^= uint32_t(x) * 0x85EBCA77u;
    h = (h << 13) | (h >> 19);
    h ^= uint32_t(y) * 0xC2B2AE3Du;
    h = (h << 11) | (h >> 21);
    h ^= uint32_t(z) * 0x27D4EB2Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}
float unitOf(uint32_t h) { return float(h >> 8) * (1.0f / 16777216.0f); }
int wrap(int i, int n) { return ((i % n) + n) % n; }

// Tiling gradient (Perlin) noise, period `period` cells across the tile; p in 0..1 tile units. -1..1.
float perlin(glm::vec3 p, int period, uint32_t seed, bool flat)
{
    const glm::vec3 q = p * float(period);
    const int ix = int(std::floor(q.x)), iy = int(std::floor(q.y)), iz = flat ? 0 : int(std::floor(q.z));
    const glm::vec3 f = q - glm::vec3(float(ix), float(iy), float(iz));
    auto grad = [&](int dx, int dy, int dz) {
        const uint32_t h = hash3(wrap(ix + dx, period), wrap(iy + dy, period), flat ? 0 : wrap(iz + dz, period), seed);
        // 12 edge directions of a cube (Perlin's improved noise); 2D: 8 directions in the plane.
        static const float g[12][3] = {{1, 1, 0}, {-1, 1, 0}, {1, -1, 0}, {-1, -1, 0}, {1, 0, 1}, {-1, 0, 1},
                                       {1, 0, -1}, {-1, 0, -1}, {0, 1, 1}, {0, -1, 1}, {0, 1, -1}, {0, -1, -1}};
        const float* v = g[flat ? (h % 4) : (h % 12)];
        const glm::vec3 d = f - glm::vec3(float(dx), float(dy), float(dz));
        return v[0] * d.x + v[1] * d.y + (flat ? 0.0f : v[2] * d.z);
    };
    auto fade = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    const float u = fade(f.x), v = fade(f.y), w = fade(f.z);
    const float x00 = mixf(grad(0, 0, 0), grad(1, 0, 0), u), x10 = mixf(grad(0, 1, 0), grad(1, 1, 0), u);
    const float y0 = mixf(x00, x10, v);
    if (flat)
        return y0 * 1.41f;
    const float x01 = mixf(grad(0, 0, 1), grad(1, 0, 1), u), x11 = mixf(grad(0, 1, 1), grad(1, 1, 1), u);
    return mixf(y0, mixf(x01, x11, v), w);
}

float perlinFbm(glm::vec3 p, int period, int octaves, uint32_t seed, bool flat)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * perlin(p, period << o, seed + uint32_t(o) * 101u, flat);
        norm += amp;
        amp *= 0.5f;
    }
    return clamp01(0.5f + 0.5f * sum / norm * 1.6f);
}

// Tiling Worley (cellular) noise: 1 at a feature point, falling to 0 a cell away.
struct Worley {
    int cells = 4;
    bool flat = false;
    std::vector<glm::vec3> points; // one feature point per cell (in cell units, 0..1 inside it)
    Worley(int n, uint32_t seed, bool is2d) : cells(n), flat(is2d)
    {
        const int nz = is2d ? 1 : n;
        points.resize(size_t(n) * n * nz);
        for (int z = 0; z < nz; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const uint32_t h = hash3(x, y, z, seed);
                    points[(size_t(z) * n + y) * n + x] = {unitOf(h), unitOf(hash3(x, y, z, seed + 7u)),
                                                           is2d ? 0.0f : unitOf(hash3(x, y, z, seed + 13u))};
                }
    }
    float operator()(glm::vec3 p) const
    {
        const glm::vec3 q = p * float(cells);
        const int ix = int(std::floor(q.x)), iy = int(std::floor(q.y)), iz = flat ? 0 : int(std::floor(q.z));
        float best = 9.0f;
        const int zr = flat ? 0 : 1;
        for (int dz = -zr; dz <= zr; ++dz)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int cx = ix + dx, cy = iy + dy, cz = iz + dz;
                    const glm::vec3& f = points[(size_t(flat ? 0 : wrap(cz, cells)) * cells + wrap(cy, cells)) * cells + wrap(cx, cells)];
                    const glm::vec3 d = glm::vec3(float(cx), float(cy), float(cz)) + f - q;
                    best = std::min(best, d.x * d.x + d.y * d.y + (flat ? 0.0f : d.z * d.z));
                }
        return 1.0f - clamp01(std::sqrt(best));
    }
};

// Worley at n, 2n and 4n cells, added (the billowy part of a cloud).
struct WorleyFbm {
    Worley a, b, c;
    WorleyFbm(int n, uint32_t seed, bool flat) : a(n, seed, flat), b(n * 2, seed + 1u, flat), c(n * 4, seed + 2u, flat) {}
    float operator()(glm::vec3 p) const { return a(p) * 0.625f + b(p) * 0.25f + c(p) * 0.125f; }
};

uint8_t toByte(float v) { return uint8_t(clamp01(v) * 255.0f + 0.5f); }

// Runs fn(z) for every z slice on a few threads.
template <class Fn> void forSlices(int count, Fn fn)
{
    const int threads = std::clamp(int(std::thread::hardware_concurrency()), 1, 12);
    std::vector<std::thread> pool;
    std::atomic<int> next{0};
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (int z = next++; z < count; z = next++)
                fn(z);
        });
    for (std::thread& t : pool)
        t.join();
}

// Spreads a channel's values so they are evenly spread over 0..1 (histogram
// equalisation): then "the top 30% of values" covers 30% of the sky.
void equalize(std::vector<uint8_t>& rgba, size_t texels, int channel)
{
    std::array<uint32_t, 256> count{};
    for (size_t i = 0; i < texels; ++i)
        ++count[rgba[i * 4 + channel]];
    std::array<uint8_t, 256> to{};
    uint64_t below = 0;
    for (int v = 0; v < 256; ++v) {
        to[size_t(v)] = toByte((float(below) + 0.5f * float(count[size_t(v)])) / float(texels));
        below += count[size_t(v)];
    }
    for (size_t i = 0; i < texels; ++i)
        rgba[i * 4 + channel] = to[rgba[i * 4 + channel]];
}

void buildMips(NoiseVolume& v)
{
    v.mips = 1;
    int s = v.size, d = v.depth;
    while (s > 1 || d > 1) {
        s = std::max(s / 2, 1);
        d = std::max(d / 2, 1);
        ++v.mips;
    }
    v.data.resize(v.mipOffset(v.mips));
    for (int m = 1; m < v.mips; ++m) {
        const int ps = v.mipSize(m - 1), pd = v.mipDepth(m - 1), cs = v.mipSize(m), cd = v.mipDepth(m);
        const uint8_t* src = v.data.data() + v.mipOffset(m - 1);
        uint8_t* dst = v.data.data() + v.mipOffset(m);
        for (int z = 0; z < cd; ++z)
            for (int y = 0; y < cs; ++y)
                for (int x = 0; x < cs; ++x)
                    for (int c = 0; c < 4; ++c) {
                        int sum = 0, n = 0;
                        for (int dz = 0; dz < (pd > 1 ? 2 : 1); ++dz)
                            for (int dy = 0; dy < 2; ++dy)
                                for (int dx = 0; dx < 2; ++dx) {
                                    const int sx = std::min(x * 2 + dx, ps - 1), sy = std::min(y * 2 + dy, ps - 1),
                                              sz = std::min(z * 2 + dz, pd - 1);
                                    sum += src[((size_t(sz) * ps + sy) * ps + sx) * 4 + c];
                                    ++n;
                                }
                        dst[((size_t(z) * cs + y) * cs + x) * 4 + c] = uint8_t((sum + n / 2) / n);
                    }
    }
}

// Makes a noise (or loads it from the disk cache).
template <class Fill> NoiseVolume makeNoise(const char* name, int size, int depth, Fill fill, int equalizeMask)
{
    NoiseVolume v;
    v.size = size;
    v.depth = depth;
    const cache::Key key = cache::Hasher().add("redline clouds noise v4").add(name).addU64(uint64_t(size)).addU64(uint64_t(depth)).key();
    std::vector<uint8_t> bytes;
    if (cache::load("clouds", key, bytes)) {
        int s = size, d = depth, mips = 1;
        while (s > 1 || d > 1) { s = std::max(s / 2, 1); d = std::max(d / 2, 1); ++mips; }
        v.mips = mips;
        if (bytes.size() == v.mipOffset(mips)) {
            v.data = std::move(bytes);
            return v;
        }
    }
    const auto start = std::chrono::steady_clock::now();
    const size_t texels = size_t(size) * size * depth;
    v.data.assign(texels * 4, 0);
    forSlices(depth, [&](int z) {
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const glm::vec3 p = (glm::vec3(float(x), float(y), float(z)) + 0.5f) /
                                    glm::vec3(float(size), float(size), float(depth));
                const glm::vec4 c = fill(p);
                uint8_t* o = v.data.data() + ((size_t(z) * size + y) * size + x) * 4;
                o[0] = toByte(c.x); o[1] = toByte(c.y); o[2] = toByte(c.z); o[3] = toByte(c.w);
            }
    });
    for (int c = 0; c < 4; ++c)
        if (equalizeMask & (1 << c))
            equalize(v.data, texels, c);
    buildMips(v);
    cache::store("clouds", key, v.data.data(), v.data.size());
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    log::info(std::string("Clouds: made the ") + name + " noise in " + std::to_string(int(ms)) + " ms");
    return v;
}

std::mutex g_noiseMutex;

} // namespace

size_t NoiseVolume::mipOffset(int mip) const
{
    size_t at = 0;
    for (int m = 0; m < mip; ++m)
        at += size_t(mipSize(m)) * mipSize(m) * mipDepth(m) * 4;
    return at;
}

glm::vec4 NoiseVolume::sample(glm::vec3 uvw) const
{
    if (data.empty())
        return glm::vec4(0.0f);
    const glm::vec3 dims{float(size), float(size), float(depth)};
    const glm::vec3 q = uvw * dims - 0.5f;
    const int x0 = int(std::floor(q.x)), y0 = int(std::floor(q.y)), z0 = int(std::floor(q.z));
    const glm::vec3 f = q - glm::vec3(float(x0), float(y0), float(z0));
    glm::vec4 out(0.0f);
    const int zs = depth > 1 ? 2 : 1;
    for (int dz = 0; dz < zs; ++dz)
        for (int dy = 0; dy < 2; ++dy)
            for (int dx = 0; dx < 2; ++dx) {
                const float w = (dx ? f.x : 1.0f - f.x) * (dy ? f.y : 1.0f - f.y) * (depth > 1 ? (dz ? f.z : 1.0f - f.z) : 1.0f);
                const uint8_t* t = data.data() + ((size_t(wrap(z0 + dz, depth)) * size + wrap(y0 + dy, size)) * size + wrap(x0 + dx, size)) * 4;
                out += w * glm::vec4(t[0], t[1], t[2], t[3]);
            }
    return out * (1.0f / 255.0f);
}

const NoiseVolume& placementNoise()
{
    static NoiseVolume v;
    std::lock_guard<std::mutex> lock(g_noiseMutex);
    if (v.data.empty()) {
        const Worley heaps(10, 11u, true), heapsFine(21, 12u, true), cells(56, 13u, true), cellsFine(112, 14u, true);
        v = makeNoise("placement", 512, 1, [&](glm::vec3 p) {
            p.z = 0.0f;
            // Heaps: a cumulus field, ~1.1 km between clouds, lumpy outlines.
            const float h = std::pow(heaps(p), 1.6f) * 0.62f + heapsFine(p) * 0.18f + perlinFbm(p, 8, 4, 21u, true) * 0.35f;
            // Cells: a stratocumulus sheet broken into rolls and cells ~300 m across.
            const float c = cells(p) * 0.55f + cellsFine(p) * 0.15f + perlinFbm(p, 20, 3, 22u, true) * 0.4f;
            // Broad variation (tower heights, thinner and thicker patches).
            const float b = perlinFbm(p, 5, 4, 23u, true);
            // Cirrus: long streaks (stretched noise).
            const float s = perlinFbm(glm::vec3(p.x, p.y * 0.15f, 0.0f) + glm::vec3(0.0f, p.x * 0.05f, 0.0f), 24, 4, 24u, true);
            return glm::vec4(h, c, b, s);
        }, 0xF);
    }
    return v;
}

const NoiseVolume& shapeNoise()
{
    static NoiseVolume v;
    std::lock_guard<std::mutex> lock(g_noiseMutex);
    if (v.data.empty()) {
        const WorleyFbm w4(4, 31u, false), w8(8, 41u, false), w16(16, 51u, false);
        v = makeNoise("shape", 128, 128, [&](glm::vec3 p) {
            const float wf4 = w4(p);
            const float pl = perlinFbm(p, 4, 4, 61u, false);
            // Perlin-Worley: Perlin's soft connectedness with Worley's round billows.
            const float pw = clamp01(remap(pl, wf4 - 1.0f, 1.0f, 0.0f, 1.0f));
            return glm::vec4(pw, wf4, w8(p), w16(p));
        }, 0);
    }
    return v;
}

const NoiseVolume& detailNoise()
{
    static NoiseVolume v;
    std::lock_guard<std::mutex> lock(g_noiseMutex);
    if (v.data.empty()) {
        const WorleyFbm w2(2, 71u, false), w4(4, 81u, false), w8(8, 91u, false);
        v = makeNoise("detail", 32, 32, [&](glm::vec3 p) {
            return glm::vec4(w2(p), w4(p), w8(p), perlinFbm(p, 2, 3, 99u, false));
        }, 0);
    }
    return v;
}

glm::vec4 CloudMap::sample(glm::vec2 xz) const
{
    if (!valid())
        return glm::vec4(0.0f);
    const glm::vec2 q = (xz - origin) / extent * float(size) - 0.5f;
    const float fx = std::clamp(q.x, 0.0f, float(size - 1)), fy = std::clamp(q.y, 0.0f, float(size - 1));
    const int x0 = std::min(int(fx), size - 2 < 0 ? 0 : size - 2), y0 = std::min(int(fy), size - 2 < 0 ? 0 : size - 2);
    const int x1 = std::min(x0 + 1, size - 1), y1 = std::min(y0 + 1, size - 1);
    const float tx = fx - float(x0), ty = fy - float(y0);
    auto at = [&](int x, int y) {
        const uint8_t* t = rgba.data() + (size_t(y) * size + x) * 4;
        return glm::vec4(t[0], t[1], t[2], t[3]) * (1.0f / 255.0f);
    };
    return (at(x0, y0) * (1.0f - tx) + at(x1, y0) * tx) * (1.0f - ty) + (at(x0, y1) * (1.0f - tx) + at(x1, y1) * tx) * ty;
}

float baseHeight(const glm::vec4& t) { return mixf(kLowestBase, kHighestBase, t.z); }

float thickness(const glm::vec4& t)
{
    const float type = t.y;
    const float thick = mixf(200.0f, 2500.0f, smooth(0.12f, 0.55f, type)) + 10000.0f * smooth(0.6f, 1.0f, type);
    return std::min(thick, kHighestTop - baseHeight(t));
}

bool CloudMap::raining() const
{
    for (size_t i = 0; valid() && i < size_t(size) * size; ++i)
        if (rgba[i * 4] > 127 && rgba[i * 4 + 3] > 102) // cover > 0.5, water > 0.4: rain shafts under it
            return true;
    return false;
}

glm::vec2 CloudMap::heightRange() const
{
    if (!valid())
        return {kLowestBase, kLowestBase};
    float lo = kHighestTop, hi = 0.0f;
    for (size_t i = 0; i < size_t(size) * size; ++i) {
        const glm::vec4 t = glm::vec4(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2], rgba[i * 4 + 3]) * (1.0f / 255.0f);
        if (t.x < 0.01f)
            continue;
        lo = std::min(lo, baseHeight(t));
        hi = std::max(hi, baseHeight(t) + thickness(t));
    }
    if (hi <= lo)
        return {kLowestBase, kLowestBase};
    return {lo, hi};
}

CloudMap uniformMap(float cover, float severity, float towering, float stratus, float base)
{
    CloudMap m;
    m.size = 2;
    m.origin = glm::vec2(-1.0e6f);
    m.extent = 2.0e6f;
    // Type: stratus decks flatten it, storms tower it up; plain fair weather is heaped cumulus.
    const float type = clamp01(0.5f - 0.4f * clamp01(stratus) * (1.0f - towering) + 0.5f * clamp01(towering));
    const float b = clamp01((base - kLowestBase) / (kHighestBase - kLowestBase));
    const uint32_t t = packTexel(cover, type, b, clamp01(severity));
    m.rgba.resize(16);
    for (int i = 0; i < 4; ++i)
        std::memcpy(m.rgba.data() + i * 4, &t, 4);
    return m;
}

// Thunderheads (clouds C3): keep in step with cloudTowerAt / cloudAnvilAt in the shaders.
// sky.storms: tower centre x/z, radius, base (m, whole part) + strength (fraction).
constexpr float kStormTop = 12500.0f;
static float towerAt(const Sky& sky, glm::vec3 p, float& hs)
{
    hs = 0.0f;
    float best = -10.0f;
    for (const glm::vec4& s : sky.storms) {
        if (s.w <= 0.0f)
            continue;
        const float base = std::floor(s.w), strength = s.w - base;
        const float hk = (p.y - base) / (kStormTop - base);
        if (hk <= 0.0f || hk >= 1.0f)
            continue;
        const glm::vec2 c = glm::vec2(s.x, s.y) + sky.aloft * hk * 2500.0f; // it leans downwind
        const float R = s.z * (0.85f + 0.35f * std::sin(3.1416f * std::min(hk * 1.3f, 1.0f)));
        const float r = glm::length(glm::vec2(p.x, p.z) - c) / R;
        const float f = ((1.0f - r) * 2.5f - smooth(0.75f, 1.0f, hk) * r * 6.0f) * mixf(0.6f, 1.0f, strength);
        if (f > best) {
            best = f;
            hs = hk;
        }
    }
    return best;
}
static float anvilAt(const Sky& sky, glm::vec3 p)
{
    if (p.y < 9000.0f)
        return 0.0f;
    float spread = 0.0f;
    for (const glm::vec4& s : sky.storms) {
        if (s.w <= 0.0f)
            continue;
        const glm::vec2 c = glm::vec2(s.x, s.y) + sky.aloft * (s.z * 0.5f + 2500.0f);
        const float reach = s.z + 9000.0f;
        glm::vec2 d = glm::vec2(p.x, p.z) - c;
        const float along = glm::dot(d, sky.aloft);
        d -= sky.aloft * along * (along > 0.0f ? 0.45f : -0.5f); // longer downwind, short upwind
        float own = 1.0f - smooth(reach * 0.2f, reach, glm::length(d));
        // Growing straight out of the tower's top (which leans ~2.5 km downwind).
        own = std::max(own, 1.0f - smooth(s.z * 0.5f, s.z * 1.2f, glm::length(glm::vec2(p.x, p.z) - glm::vec2(s.x, s.y) - sky.aloft * 2500.0f)));
        spread = std::max(spread, mixf(0.6f, 1.0f, s.w - std::floor(s.w)) * own);
    }
    if (spread <= 0.0f)
        return 0.0f;
    const glm::vec4 pn = placementNoise().sample(glm::vec3(glm::vec2(p.x, p.z) / 30000.0f + 0.71f, 0.0f));
    spread *= mixf(0.8f, 1.2f, smooth(0.3f, 0.7f, pn.z));
    const glm::vec2 al(p.x * sky.aloft.x + p.z * sky.aloft.y, -p.x * sky.aloft.y + p.z * sky.aloft.x);
    const glm::vec4 fn = shapeNoise().sample(glm::vec3(al.x / 14000.0f, p.y / 4000.0f, al.y / 700.0f));
    const float fib = fn.x * 0.6f + fn.y * 0.4f;
    const float bot = mixf(10800.0f, 9400.0f, spread) - (fn.z - 0.5f) * 900.0f * smooth(0.3f, 0.8f, spread), top = mixf(11000.0f, 11600.0f, spread);
    const float rim = smooth(0.0f, 0.7f, spread);
    const float f = smooth(bot, bot + 300.0f, p.y) * (1.0f - smooth(top - 250.0f, top, p.y)) * rim * rim * rim * 0.85f;
    return f * mixf(smooth(0.58f, 0.72f, fib), 1.0f, smooth(0.35f, 0.8f, spread));
}

// Keep in step with cloudDensityAt in GLShaders.inl and D3D12Shaders.inl.
// Round 2 of the natural shapes (see density): how far a heap's underside curls up (share of the
// layer), how much it bulges, how dense a heap's heart may run, the cauliflower over the whole face
// and how deep the billows bite into a heap. The GL and D3D12 copies hold the same numbers.
constexpr float kBelly = 0.16f, kBulge = 0.5f, kDomeMax = 1.3f, kCauliA = 0.22f, kEdgeHeap = 1.5f;
float density(const CloudMap& map, const Sky& sky, glm::vec3 p, bool detail)
{
    const glm::vec4 w = map.sample({p.x, p.z});
    const float anv = anvilAt(sky, p);
    float hs = 0.0f;
    float tower = towerAt(sky, p, hs);
    if (tower > -1.2f) {
        const glm::vec3 tq(p.x - sky.drift.x * 0.3f, p.y - sky.time * 1.2f, p.z - sky.drift.y * 0.3f);
        const glm::vec4 ln = shapeNoise().sample(tq / 2600.0f);
        const float lc = shapeNoise().sample(tq / 900.0f).y;
        const float big = shapeNoise().sample(tq / 5000.0f).x;
        tower = clamp01(tower + (big - 0.62f) * 2.4f + (ln.x * 0.6f + ln.y * 0.4f - 0.6f) * 1.2f + (lc - 0.6f) * 0.5f) * smooth(0.0f, 0.015f, hs); // a flat base
    } else {
        tower = 0.0f;
    }
    const float cover = w.x;
    const float type = w.y;
    const float base = baseHeight(w), thick = thickness(w);
    float h = (p.y - base) / thick;
    const bool inLayer = cover >= 0.01f && h > 0.0f && h < 1.0f; // inside this spot's own cloud layer
    // Scud (C3): ragged low fragments a few hundred metres under a raining storm's base.
    float scud = 0.0f;
    if (cover >= 0.01f && h < 0.0f && w.w > 0.5f) {
        const float below = base - p.y;
        const float band = smooth(60.0f, 140.0f, below) * (1.0f - smooth(220.0f, 380.0f, below));
        if (band > 0.0f) {
            const glm::vec4 sn = placementNoise().sample(glm::vec3((glm::vec2(p.x, p.z) - sky.drift) / 2600.0f + 0.53f, 0.0f));
            scud = band * smooth(0.55f, 0.85f, sn.x) * smooth(0.5f, 0.9f, w.w) * 0.7f;
        }
    }
    if (!inLayer) {
        if (anv <= 0.0f && scud <= 0.0f && tower <= 0.0f)
            return 0.0f;
        h = tower >= std::max(anv, scud) ? hs : scud > anv ? 0.02f : 0.92f;
    }
    const glm::vec2 q = glm::vec2(p.x, p.z) - sky.drift;
    float heaped = 1.0f, field = std::max(std::max(anv, scud), tower);
    if (inLayer) {
        const glm::vec4 pl = placementNoise().sample(glm::vec3(q / (kPlacementTile * kFieldScale), 0.0f));
        const glm::vec4 pl3 = placementNoise().sample(glm::vec3(q / (kPlacementTile * kFieldScale / 2.2f) + 0.71f, 0.0f));
        heaped = smooth(0.25f, 0.5f, type);
        const float cb = smooth(0.7f, 1.0f, type);
        const float pattern = mixf(pl.y, pl.x, heaped);
        // Fields of cloud and gaps between them, kilometres across.
        const float coverHere = clamp01(cover + (pl.z - 0.5f) * 1.2f * (1.0f - cover));
        // The pattern's top `cover` share stands as cloud (it is spread evenly over 0..1),
        // rising from the heap's edge to its middle: that slope makes the domes.
        float cov = clamp01((pattern - 1.0f + coverHere) / mixf(0.85f, 0.5f, heaped));
        cov = std::max(cov, smooth(0.85f, 1.0f, cover));
        cov = std::max(cov, cb * smooth(0.3f, 0.8f, cover));
        // Heaps tower highest in the middle (rounded tops); stratus and storm towers fill the layer.
        const float hTop = mixf(1.0f, mixf(0.2f, 1.0f, std::pow(cov, 1.3f) * (0.55f + 0.45f * pl.z)), heaped * (1.0f - cb));
        // Decks and storms hang ragged, lumpy bases (lumps a few hundred metres deep, over cells a km or two across).
        const float rag = (smooth(0.3f, 0.75f, pl.z) * 0.6f + smooth(0.35f, 0.8f, pl3.y) * 0.6f) * std::min(220.0f / thick, 0.2f) * (1.0f - heaped * (1.0f - cb));
        const float profile = smooth(rag, rag + mixf(0.2f, 0.06f, heaped), h) * (1.0f - smooth(hTop * 0.45f, hTop, h));
        // Heaps are domes: the higher up, the more cover it takes to still be cloud, so each heap
        // narrows toward a rounded top, tallest where the cover runs deepest (the middle of a big
        // field), and neighbouring heaps merge into one mass lower down. Full cover fills the layer.
        const float fill = std::max(smooth(0.85f, 1.0f, cover), cb * smooth(0.3f, 0.8f, cover));
        float depth = std::max((pattern - 1.0f + coverHere) * 3.5f, fill * 1.3f);
        const float own = heaped * (1.0f - cb);
        // Natural sizes (clouds C5): real cumulus fields follow a power law, many small clouds for
        // each big one (Wood & Field 2011: N(L) ~ L^-1.66 from 100 m to hundreds of km). So heaps
        // come at three sizes, each smaller one more common but lower: the big masses above, mid
        // heaps a couple of km across (the pattern again at 2.2x smaller), and small puffs in the gaps
        // (5x smaller). Their depth sets how tall they grow, so small ones stay humble.
        const float dMid = (pl3.x - 1.0f + cover * 0.55f) * 2.6f * own;
        const glm::vec4 pl2 = placementNoise().sample(glm::vec3(q / (kPlacementTile * kFieldScale / 5.0f) + 0.37f, 0.0f));
        const float dSmall = (pl2.x - 1.0f + cover * 0.4f) * 1.6f * own;
        const float dBig = depth;
        depth = std::max(depth, std::max(dMid, dSmall));
        // A gentle ramp, so the billows below carve the sides into bulges instead of a smooth wall.
        // Each heap its own: tops from half to all of the layer (pl3.b, smooth over several km: a fast
        // channel makes comb-like spires), bases uneven from heap to heap; and the dome's depth capped,
        // so even a heap in a full bank keeps rounded shoulders instead of a flat lid and straight sides.
        const float topH = mixf(1.0f, mixf(0.5f, 1.0f, smooth(0.1f, 0.8f, pl3.z)), own);
        const float hh = h / topH;
        // No flat bottoms: each heap is a whole puff, its underside rounded like its top. Below its
        // belly (lift + 0.08 of the layer, ~200 m) it takes more depth the lower you go, so thin edges curl
        // up and only the heart hangs low, and the heart's depth is eased (never reaching the layer's
        // floor, which would cut a ruler line). Bases sit at different heights heap to heap.
        const float lift = (0.02f + pl.y * 0.04f + pl3.y * 0.09f + pl2.x * 0.03f) * own;
        const float belly = lift + kBelly;
        // The underside bulges in lumps a kilometre or two across, hanging down rather than hollowed out (the billow noise, only looked up
        // under a heap's belly), so even a big heap's heart hangs down in rounded swells, not a floor.
        float bulge = 0.0f;
        if (own > 0.0f && h < belly) {
            const glm::vec3 bq = glm::vec3(q.x + sky.drift.x * 0.35f, p.y * 0.2f - sky.time * 0.9f, q.y + sky.drift.y * 0.35f) / 1700.0f;
            const glm::vec4 bn = shapeNoise().sample(bq);
            bulge = (bn.x * 0.6f + bn.y * 0.4f - 0.6f) * kBulge;
        }
        const float under = std::max(belly - h - bulge, 0.0f) / kBelly;
        // Each size its own height: a cloud grows about as tall as it is wide, so the smaller heaps
        // stop lower (0.6 and 0.38 of a big one's height) instead of standing up as thin spires.
        // A big heap isn't one smooth mound: its crown breaks into a few towers a km or two across
        // (pl2.b), some standing taller, some tucked down between them.
        const float turret = mixf(1.0f, mixf(0.72f, 1.12f, smooth(0.3f, 0.75f, pl2.z)), own);
        const float hb = hh / turret;
        const float body = std::max(std::min(dBig, mixf(dBig, 1.5f, own)) - (1.0f - 0.75f * cb) * hb * hb,
                                    std::max(dMid - hh * hh / 0.36f, dSmall - hh * hh / 0.144f));
        const float underside = mixf(1e3f, depth - 1.3f * under * under * (1.0f + 0.5f * depth), own); // > 0 above the rounded underside
        const float dome = std::clamp(std::min(body, underside) * 0.8f, 0.0f, kDomeMax) * mixf(smooth(rag, rag + 0.06f, h), 1.0f, own);
        // A soft lower layer where heaps crowd together: a sea of cloud they rise out of, merging them into banks.
        const float bank = smooth(0.5f, 0.75f, pl.z) * smooth(0.2f, 0.5f, cover) * (1.0f - smooth(0.06f, 0.3f, h)) * smooth(0.02f + 0.1f * pl3.y, 0.07f + 0.1f * pl3.y, h) * heaped * (1.0f - cb) * 0.7f;
        // A storm's broad, flat, dark base merging into the cumulus round it (its tower is towerAt).
        const float baseF = clamp01(depth * 0.8f) * (1.0f - smooth(250.0f, 700.0f, h * thick));
        const float stormDome = mixf(dome, baseF * smooth(rag, rag + 0.02f, h), cb);
        field = std::max(std::max(mixf(cov * profile, std::max(stormDome, bank), heaped), anv), tower);
        if (tower > 0.0f && tower >= field - 1e-4f && cb > 0.0f)
            h = hs; // the tower's own height (lighting)
    }
    if (field <= 0.0f)
        return 0.0f;
    // An anvil is a smooth sheet of ice, not billows.
    const float sheet = anv > 0.0f && anv >= field - 1e-4f ? 1.0f : 0.0f;
    const float towerShare = tower > 0.0f && tower >= field - 1e-4f ? 1.0f : 0.0f; // a few huge joined domes
    heaped *= 1.0f - sheet;
    // The billows drift slower than the cloud fields carrying them, so clouds roll and change shape as they move.
    const glm::vec3 sq = glm::vec3(q.x + sky.drift.x * 0.35f, p.y - sky.time * 0.9f, q.y + sky.drift.y * 0.35f) / kShapeTile;
    const glm::vec4 s = shapeNoise().sample(sq);
    // Billows: Perlin-Worley for the big lumps, Worley at three sizes for the cauliflower.
    // Heaps take their outline from the big lobes; decks keep the even mix.
    float billow = mixf(mixf(s.x * 0.3f + s.y * 0.3f + s.z * 0.25f + s.w * 0.15f, s.x * 0.5f + s.y * 0.35f + s.z * 0.15f, heaped), 0.6f, sheet);
    // Cauliflower: the same billows at a third the size, more of them higher up the cloud.
    const glm::vec4 s2 = shapeNoise().sample(glm::vec3(q.x + sky.drift.x * 0.35f, p.y * 1.3f - sky.time * 1.6f, q.y + sky.drift.y * 0.35f) / (kShapeTile / 3.2f));
    const float cauli = s2.y * 0.7f + s2.z * 0.3f;
    billow = mixf(billow, cauli, (kCauliA + 0.13f * smooth(0.3f, 0.8f, h)) * heaped * (1.0f - 0.6f * towerShare)); // medium bulges, mostly on the tops
    // Heaps take deep bites out of their sides (stacked bulges); a wide ramp from edge to core keeps the edges soft.
    // On heaps the bite never drops under 0.3: the faint field just outside a heap stays clear
    // instead of standing as loose crumbs off its crown (popcorn); lumps stay joined to the cloud.
    const float edge = std::max((1.0f - billow) * mixf(0.9f, kEdgeHeap, heaped), 0.3f * heaped) * (1.0f - 0.85f * sheet) * (1.0f - 0.5f * towerShare);
    float d = clamp01(remap(field, edge, edge + mixf(mixf(0.4f, 0.5f, heaped), 0.9f, sheet), 0.0f, 1.0f));
    if (detail && d > 0.0f) {
        const glm::vec3 dq = glm::vec3(q.x, p.y - sky.time * 2.5f, q.y) / kDetailTile;
        const glm::vec4 dn = detailNoise().sample(dq);
        const float df = dn.x * 0.625f + dn.y * 0.25f + dn.z * 0.125f;
        const float m = mixf(df, 1.0f - df, clamp01(h * 5.0f));
        // Fair cumulus tears into wisps along its underside.
        // The smallest bumps stay faint and near the edges: half strength on heaps, gone inside the body.
        const float tear = (0.3f + 0.4f * (1.0f - smooth(0.0f, 0.15f, h))) * (1.0f - smooth(0.35f, 0.8f, d));
        d = clamp01(remap(d, m * mixf(0.65f, tear, std::max(heaped, sheet)), 1.0f, 0.0f, 1.0f));
    }
    return d * mixf(0.55f, 1.0f, heaped) * (1.0f + 1.2f * w.w);
}

float transmittance(const CloudMap& map, const Sky& sky, glm::vec3 a, glm::vec3 b, float step)
{
    const glm::vec3 d = b - a;
    const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (len <= 0.0f)
        return 1.0f;
    const int n = std::clamp(int(len / std::max(step, 1.0f)) + 1, 1, 4000);
    const float dt = len / float(n);
    float od = 0.0f;
    for (int i = 0; i < n; ++i)
        od += density(map, sky, a + d * ((float(i) + 0.5f) / float(n)), true) * dt;
    return std::exp(-kExtinction * od);
}

} // namespace redline::clouds
