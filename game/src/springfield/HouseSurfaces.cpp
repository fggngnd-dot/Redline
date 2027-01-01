#include "HouseSurfaces.h"

#include "../Random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace sandbox::springfield {

namespace {

HouseSurfaces g_surfaces;
constexpr int kSize = 1024;

struct Texel {
    glm::vec3 colour{1.0f}; // linear
    float height = 0.0f;    // metres out of the wall
    float rough = 0.85f;
    float shade = 1.0f;     // ambient occlusion
};

float hash01(int a, int b, uint32_t seed)
{
    return float(mixHash(mixHash(seed, uint64_t(uint32_t(a))), uint64_t(uint32_t(b))) >> 40) / float(1u << 24);
}

int wrap(int a, int n) { return ((a % n) + n) % n; }

// Smooth noise that repeats every `period` cells, so the texture has no seam.
float noise(float x, float y, int periodX, int periodY, uint32_t seed)
{
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    auto h = [&](int i, int j) { return hash01(wrap(ix + i, periodX), wrap(iy + j, periodY), seed); };
    return glm::mix(glm::mix(h(0, 0), h(1, 0), tx), glm::mix(h(0, 1), h(1, 1), tx), ty);
}

float fbm(glm::vec2 uv, int period, uint32_t seed)
{
    float sum = 0.0f, amp = 0.5f;
    for (int o = 0; o < 4; ++o, period *= 2, amp *= 0.5f)
        sum += amp * noise(uv.x * float(period), uv.y * float(period), period, period, seed + uint32_t(o));
    return sum / 0.9375f;
}

// Paints one square repeat, `metres` across: `paint` gets the place in it (0..1, y down).
redline::TextureLayerDesc bake(const char* name, float metres, const std::function<Texel(glm::vec2)>& paint)
{
    std::vector<Texel> px(size_t(kSize) * kSize);
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x)
            px[size_t(y) * kSize + size_t(x)] = paint({(float(x) + 0.5f) / float(kSize), (float(y) + 0.5f) / float(kSize)});
    auto bytes = [] { return std::make_shared<std::vector<uint8_t>>(size_t(kSize) * kSize * 4, uint8_t(255)); };
    auto albedo = bytes(), normal = bytes(), arm = bytes();
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    auto srgb = [&](float v) { return unorm(std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / 2.2f)); };
    const float step = 2.0f * metres / float(kSize);
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x) {
            const size_t i = size_t(y) * kSize + size_t(x);
            auto h = [&](int dx, int dy) { return px[size_t(wrap(y + dy, kSize)) * kSize + size_t(wrap(x + dx, kSize))].height; };
            const glm::vec3 n = glm::normalize(glm::vec3((h(-1, 0) - h(1, 0)) / step, (h(0, 1) - h(0, -1)) / step, 1.0f));
            const Texel& t = px[i];
            for (int c = 0; c < 3; ++c) {
                (*albedo)[i * 4 + size_t(c)] = srgb(t.colour[c]);
                (*normal)[i * 4 + size_t(c)] = unorm(n[c] * 0.5f + 0.5f);
            }
            (*arm)[i * 4] = unorm(t.shade);
            (*arm)[i * 4 + 1] = unorm(t.rough);
            (*arm)[i * 4 + 2] = 0;
        }
    redline::TextureLayerDesc d;
    d.name = name;
    d.pixelsWidth = d.pixelsHeight = kSize;
    d.albedoPixels = albedo;
    d.normalPixels = normal;
    d.armPixels = arm;
    d.tileMetres = metres;
    return d;
}

// Nine boards of beveled siding, 4 1/2 in. to the weather. Painted in the house's own colour, so the texture itself is
// nearly white. (A repeat of about a metre keeps the shader's street grime, meant for city brick, off painted wood.)
constexpr float kClapTile = 9.0f * 0.1143f;
Texel clapboard(glm::vec2 p)
{
    const int rows = 9;
    const float v = p.y * float(rows);
    const int row = int(v);
    const float f = v - float(row); // 0 at the board's top, 1 at its butt
    Texel t;
    const float grain = noise(p.x * 11.0f, p.y * 290.0f, 11, 290, 21) - 0.5f;
    t.height = 0.013f * f + 0.0004f * grain;
    float shade = 0.92f + 0.05f * (hash01(row, 3, 11) - 0.5f) + 0.05f * grain;
    // The line of shadow and dirt under each butt.
    const float under = 1.0f - std::clamp(f * 0.1143f / 0.012f, 0.0f, 1.0f);
    shade *= 1.0f - 0.45f * under;
    t.shade = 1.0f - 0.55f * under;
    shade *= 0.97f + 0.06f * noise(p.x * 18.0f, p.y * 3.0f, 18, 3, 31); // rain-worn and chalky
    t.colour = glm::vec3(shade);
    t.rough = 0.72f + 0.1f * grain;
    return t;
}

// Painted wood: posts, casings, doors, fascia. Brush marks and little else.
Texel paint(glm::vec2 p)
{
    Texel t;
    const float brush = noise(p.x * 160.0f, p.y * 5.0f, 160, 5, 91) - 0.5f;
    t.height = 0.0002f * brush;
    t.colour = glm::vec3(0.93f + 0.03f * brush + 0.03f * (fbm(p, 6, 92) - 0.5f));
    t.rough = 0.6f + 0.08f * brush;
    return t;
}

// Asbestos-cement siding shingles: 24 in. wide, combed with an upright grain, a wavy butt.
constexpr float kShingleRow = 0.2762f, kShingleTile = 4.0f * kShingleRow;
Texel sidingShingle(glm::vec2 p)
{
    const int rows = 4, cols = 2; // 0.55 m of each shows between joints
    const float wave = 0.022f * std::sin(p.x * 2.0f * 3.14159265f * 10.0f) + 0.012f * std::sin(p.x * 2.0f * 3.14159265f * 7.0f + 1.0f);
    float v = p.y * float(rows) + wave;
    v = v < 0.0f ? v + float(rows) : v >= float(rows) ? v - float(rows) : v;
    const int row = std::min(int(v), rows - 1);
    const float f = v - float(row);
    const float u = p.x * float(cols) + (row % 2 ? 0.5f : 0.0f);
    const float fu = u - std::floor(u);
    const int col = wrap(int(std::floor(u)), cols);
    Texel t;
    const float comb = noise(p.x * 210.0f, p.y * 7.0f, 210, 7, 41) - 0.5f;
    t.height = 0.006f * f + 0.0009f * comb;
    float shade = 0.88f + 0.09f * (hash01(row, col, 43) - 0.5f) + 0.08f * comb;
    const float under = 1.0f - std::clamp(f * kShingleRow / 0.012f, 0.0f, 1.0f);
    shade *= 1.0f - 0.4f * under;
    t.shade = 1.0f - 0.5f * under;
    const float edge = std::min(fu, 1.0f - fu) * kShingleTile / float(cols);
    if (edge < 0.0014f) {
        t.height -= 0.003f;
        shade *= 0.55f;
    }
    // The nail heads near the butt, three to a shingle.
    for (float nu : {0.08f, 0.5f, 0.92f}) {
        const float dx = (fu - nu) * kShingleTile / float(cols), dy = (f - 0.9f) * kShingleRow;
        if (dx * dx + dy * dy < 0.0028f * 0.0028f)
            shade *= 0.75f;
    }
    t.colour = glm::vec3(shade);
    t.rough = 0.88f;
    return t;
}

// Three-tab asphalt shingles: 12 in. tabs, 5 in. to the weather, every tab its own shade of granules.
constexpr float kRoofTile = 20.0f * 0.127f;
Texel roofTabs(glm::vec2 p)
{
    const int rows = 20, cols = 8;
    const float v = p.y * float(rows);
    const int row = int(v);
    const float f = v - float(row);
    const float u = p.x * float(cols) + (row % 2 ? 0.5f : 0.0f);
    const float fu = u - std::floor(u);
    const int col = wrap(int(std::floor(u)), cols);
    const int gx = int(p.x * float(kSize)), gy = int(p.y * float(kSize));
    const float granule = hash01(gx, gy, 51) - 0.5f, clump = hash01(gx / 2, gy / 2, 52) - 0.5f;
    Texel t;
    // A tab lifts and curls a little at its lower corners.
    const float curl = 0.0015f * hash01(row, col, 53) * f * f * std::abs(fu - 0.5f) * 2.0f;
    t.height = 0.004f * f + curl + 0.0007f * granule;
    float shade = 0.52f + 0.16f * (hash01(row, col, 54) - 0.5f) + 0.14f * granule + 0.1f * clump;
    shade *= 0.9f + 0.2f * fbm(p, 4, 55);
    const float under = 1.0f - std::clamp(f * 0.127f / 0.008f, 0.0f, 1.0f);
    shade *= 1.0f - 0.55f * under;
    t.shade = 1.0f - 0.5f * under;
    if (std::min(fu, 1.0f - fu) * kRoofTile / float(cols) < 0.0045f) { // the slot between tabs
        t.height -= 0.004f;
        shade *= 0.45f;
    }
    t.colour = glm::vec3(shade);
    t.rough = 0.95f;
    return t;
}

// Sandstone slabs on edge like crazy paving, their joints standing proud in a rounded bead.
constexpr float kSlabTile = 4.0f;
Texel slabRock(glm::vec2 p, glm::vec3 joint)
{
    const int cells = 9;
    const glm::vec2 q = p * float(cells) + 0.22f * glm::vec2(fbm(p, 12, 61) - 0.5f, fbm(p, 12, 62) - 0.5f);
    const int cx = int(std::floor(q.x)), cy = int(std::floor(q.y));
    float d1 = 1e9f;
    glm::vec2 near{0.0f};
    glm::ivec2 id{0};
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const int a = wrap(cx + i, cells), b = wrap(cy + j, cells);
            const glm::vec2 c(float(cx + i) + 0.1f + 0.8f * hash01(a, b, 63), float(cy + j) + 0.1f + 0.8f * hash01(a, b, 64));
            const float d = glm::dot(q - c, q - c);
            if (d < d1) {
                d1 = d;
                near = c;
                id = {a, b};
            }
        }
    // How far to the nearest joint: the line halfway to each other slab's middle.
    float edge = 1e9f;
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const int a = wrap(cx + i, cells), b = wrap(cy + j, cells);
            if (a == id.x && b == id.y)
                continue;
            const glm::vec2 c(float(cx + i) + 0.1f + 0.8f * hash01(a, b, 63), float(cy + j) + 0.1f + 0.8f * hash01(a, b, 64));
            const glm::vec2 to = c - near;
            const float len = glm::length(to);
            if (len > 1e-4f)
                edge = std::min(edge, glm::dot((near + c) * 0.5f - q, to / len));
        }
    edge *= kSlabTile / float(cells); // metres
    static const std::array<glm::vec3, 9> kStone = {{{0.52f, 0.37f, 0.22f},
                                                    {0.60f, 0.46f, 0.30f},
                                                    {0.42f, 0.27f, 0.15f},
                                                    {0.66f, 0.54f, 0.38f},
                                                    {0.56f, 0.36f, 0.26f},
                                                    {0.60f, 0.41f, 0.33f},
                                                    {0.36f, 0.22f, 0.13f},
                                                    {0.48f, 0.40f, 0.30f},
                                                    {0.55f, 0.33f, 0.16f}}};
    Texel t;
    const float half = 0.017f + 0.004f * (fbm(p, 16, 65) - 0.5f);
    if (edge < half) {
        const float x = edge / half;
        t.height = 0.016f * std::sqrt(std::max(0.0f, 1.0f - x * x));
        t.colour = joint * (0.85f + 0.3f * fbm(p, 64, 66));
        t.rough = 0.9f;
        return t;
    }
    const float pick = hash01(id.x, id.y, 67);
    glm::vec3 c = kStone[std::min(size_t(pick * 9.0f), size_t(8))];
    c *= 0.85f + 0.3f * hash01(id.x, id.y, 68);
    // Iron staining in soft rings, and on some slabs the ripples of the old shore they were sand on.
    const float stain = fbm(p + glm::vec2(hash01(id.x, id.y, 69), 0.0f), 10, 70);
    c = glm::mix(c, glm::vec3(0.46f, 0.23f, 0.10f), 0.45f * std::clamp(stain * 2.2f - 1.0f, 0.0f, 1.0f));
    c *= 0.86f + 0.28f * fbm(p, 48, 71);
    t.height = 0.004f * fbm(p, 24, 72) + 0.0015f * fbm(p, 96, 73);
    if (hash01(id.x, id.y, 74) < 0.3f) {
        const float a = 3.14159f * hash01(id.x, id.y, 75);
        const glm::vec2 m = q * (kSlabTile / float(cells));
        const float s = std::sin((m.x * std::cos(a) + m.y * std::sin(a)) * 2.0f * 3.14159f / 0.045f + 5.0f * fbm(p, 12, 76));
        t.height += 0.0018f * s;
        c *= 1.0f + 0.05f * s;
    }
    const float by = std::clamp((edge - half) / 0.012f, 0.0f, 1.0f); // dirt lies along the joint
    t.shade = 0.6f + 0.4f * by;
    t.colour = c * (0.75f + 0.25f * by);
    t.rough = 0.86f;
    return t;
}

// Rock-faced concrete block, 8 by 16 in., cast in the 1900s to look like quarried stone.
constexpr float kBlockTile = 1.6256f;
Texel rockBlock(glm::vec2 p)
{
    const int rows = 8, cols = 4;
    const float v = p.y * float(rows);
    const int row = int(v);
    const float u = p.x * float(cols) + (row % 2 ? 0.5f : 0.0f);
    const float fu = u - std::floor(u), fv = v - float(row);
    const int col = wrap(int(std::floor(u)), cols);
    const float ex = std::min(fu, 1.0f - fu) * 0.4064f, ey = std::min(fv, 1.0f - fv) * 0.2032f;
    const float e = std::min(ex, ey);
    Texel t;
    if (e < 0.005f) {
        t.colour = glm::vec3(0.5f, 0.49f, 0.46f);
        t.shade = 0.6f;
        return t;
    }
    const float swell = std::clamp((e - 0.018f) / 0.06f, 0.0f, 1.0f);
    const float chip = fbm(p, 32, 81);
    t.height = 0.004f + 0.028f * std::sqrt(swell) * (0.55f + 0.9f * chip);
    t.colour = glm::vec3(0.60f, 0.585f, 0.55f) * (0.8f + 0.25f * chip + 0.1f * hash01(row, col, 82));
    t.rough = 0.93f;
    return t;
}

// Architectural terra cotta: hollow blocks 20 by 10 in., pressed by hand and glazed, so no two are quite flat or
// quite the same cream, with tight pale joints and a shine that rain keeps clean.
Texel terraCotta(glm::vec2 p)
{
    const int rows = 4, cols = 2;
    const float v = p.y * float(rows);
    const int row = int(v);
    const float u = p.x * float(cols) + (row % 2 ? 0.5f : 0.0f);
    const float fu = u - std::floor(u), fv = v - float(row);
    const int col = wrap(int(std::floor(u)), cols);
    const float e = std::min(std::min(fu, 1.0f - fu) * 0.5f, std::min(fv, 1.0f - fv) * 0.25f); // metres to the joint
    Texel t;
    if (e < 0.0025f) {
        t.colour = glm::vec3(0.62f, 0.59f, 0.52f);
        t.shade = 0.75f;
        t.rough = 0.9f;
        return t;
    }
    const float edge = std::clamp((e - 0.0025f) / 0.006f, 0.0f, 1.0f);
    const float wave = fbm(p, 6, 91), fleck = fbm(p, 96, 92);
    t.height = 0.003f * std::sqrt(edge) + 0.0016f * wave;
    t.colour = glm::vec3(0.93f, 0.92f, 0.90f) * (0.93f + 0.08f * hash01(row, col, 93) + 0.05f * (wave - 0.5f));
    t.colour *= 1.0f - 0.10f * std::clamp(fleck * 3.0f - 2.0f, 0.0f, 1.0f); // iron specks in the glaze
    t.shade = 0.88f + 0.12f * edge;
    t.rough = 0.30f + 0.12f * wave;
    return t;
}

} // namespace

void registerHouseSurfaces(redline::TextureLibrary& lib)
{
    HouseSurfaces& s = g_surfaces;
    s.clapboard = lib.add(bake("springfield_clapboard", kClapTile, clapboard));
    s.paint = lib.add(bake("springfield_paint", 1.0f, paint));
    s.sidingShingle = lib.add(bake("springfield_siding_shingle", kShingleTile, sidingShingle));
    s.roofTabs = lib.add(bake("springfield_roof_tabs", kRoofTile, roofTabs));
    s.slabRockDark = lib.add(bake("springfield_slab_rock_dark", kSlabTile, [](glm::vec2 p) { return slabRock(p, {0.10f, 0.075f, 0.055f}); }));
    s.slabRockWhite = lib.add(bake("springfield_slab_rock_white", kSlabTile, [](glm::vec2 p) { return slabRock(p, {0.74f, 0.71f, 0.65f}); }));
    s.rockBlock = lib.add(bake("springfield_rock_block", kBlockTile, rockBlock));
    s.terraCotta = lib.add(bake("springfield_terra_cotta", 1.0f, terraCotta));
}

const HouseSurfaces& houseSurfaces() { return g_surfaces; }

} // namespace sandbox::springfield
