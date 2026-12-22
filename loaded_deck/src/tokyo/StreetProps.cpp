#include "StreetProps.h"

#include "../Look.h"
#include "../Paint.h"
#include "Signs.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>

namespace deck::tokyo::props {
using redline::Material;

namespace {
constexpr glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
int g_sheet = -1;

// The printed sheet, 0..1 with v down.
constexpr glm::vec4 kLantern{0.0f, 0.0f, 0.5f, 0.375f}, kMap{0.5f, 0.0f, 1.0f, 0.375f}, kNews{0.0f, 0.375f, 0.5f, 0.75f}, kWrap{0.5f, 0.375f, 0.75f, 0.625f};
constexpr int kW = 1536, kH = 1536;

void write(Canvas& c, const std::string& text, glm::vec2 mid, float tall, bool vertical, float width, Ink ink)
{
    glm::vec2 box;
    for (const auto& line : strokeJapanese(text, tall, vertical, &box))
        for (size_t i = 0; i + 1 < line.size(); ++i) {
            auto at = [&](const glm::vec3& p) { return mid + glm::vec2(p.x - box.x * 0.5f, box.y * 0.5f - p.y); };
            c.line(at(line[i]), at(line[i + 1]), width, ink);
        }
}

glm::mat3 turn(float a, const glm::vec3& axis) { return glm::mat3_cast(glm::angleAxis(a, axis)); }
// The builder's own turned shapes stand along y; these lie along x.
void lathe(Geo& g, const glm::vec3& at, const std::vector<glm::vec2>& profile, const Skin& s, int segments, bool sharp = false)
{
    const size_t first = g.vertexCount();
    g.turned({0, 0, 0}, profile, s, segments, sharp);
    g.transformFrom(first, turn(-kPi * 0.5f, Z), at);
}
std::vector<glm::vec3> circle(const glm::vec3& mid, float r, const glm::vec3& a, const glm::vec3& b, int n)
{
    std::vector<glm::vec3> p;
    for (int i = 0; i < n; ++i)
        p.push_back(mid + r * (a * std::cos(kTau * float(i) / float(n)) + b * std::sin(kTau * float(i) / float(n))));
    return p;
}
Skin plain(glm::vec3 c) { return {c, Material::Plain, -1}; }
} // namespace

void registerTextures(redline::TextureLibrary& lib)
{
    Canvas c(kW, kH, rgb(0xd8cfb8));
    auto px = [](const glm::vec4& r, float u, float v) { return glm::vec2(glm::mix(r.x, r.z, u) * kW, glm::mix(r.y, r.w, v) * kH); };
    { // Lantern paper: "beware of fire", twice round, between two red bands.
        c.rect(px(kLantern, 0, 0), px(kLantern, 1, 1), {rgb(0xf0dfb8)});
        for (float v : {0.0f, 0.93f})
            c.rect(px(kLantern, 0, v), px(kLantern, 1, v + 0.07f), {rgb(0xa3221a)});
        for (float u : {0.25f, 0.75f})
            write(c, "火の用心", px(kLantern, u, 0.5f), 98.0f, true, 11.0f, {rgb(0x1a1512)});
        for (int i = 1; i < 26; ++i) // the hoops inside
            c.line(px(kLantern, 0, float(i) / 26.0f), px(kLantern, 1, float(i) / 26.0f), 1.6f, {rgb(0x9a845a), 0.55f});
    }
    { // A made-up visitors' map: streets, the moat, the bay, a railway.
        c.rect(px(kMap, 0, 0), px(kMap, 1, 1), {rgb(0xeae4d0)});
        c.polygon({px(kMap, 0.62f, 1.0f), px(kMap, 0.70f, 0.72f), px(kMap, 0.86f, 0.60f), px(kMap, 1.0f, 0.55f), px(kMap, 1.0f, 1.0f)}, {rgb(0xa9c6cf)});
        c.polygon({px(kMap, 0.30f, 0.22f), px(kMap, 0.44f, 0.20f), px(kMap, 0.47f, 0.42f), px(kMap, 0.36f, 0.50f), px(kMap, 0.27f, 0.40f)}, {rgb(0xb7c99a)});
        Rng r(5);
        for (int i = 0; i < 60; ++i) {
            const float u = r.unit(), v = r.unit(), a = float(r.below(2)) * kPi * 0.5f + 0.5f + r.range(-0.1f, 0.1f), l = r.range(0.05f, 0.35f);
            const bool main = i < 9;
            c.line(px(kMap, u, v), px(kMap, std::clamp(u + std::cos(a) * l, 0.01f, 0.99f), std::clamp(v + std::sin(a) * l * 1.3f, 0.01f, 0.99f)), main ? 7.0f : 2.4f,
                   {main ? rgb(0xd98d3f) : rgb(0x9b9486), 0.9f});
        }
        glm::vec2 last = px(kMap, 0.02f, 0.8f);
        for (int i = 1; i <= 24; ++i) {
            const float t = float(i) / 24.0f;
            const glm::vec2 p = px(kMap, 0.02f + 0.9f * t, 0.8f - 0.75f * t * t + 0.08f * std::sin(t * 7.0f));
            c.line(last, p, i % 2 ? 6.0f : 3.0f, {rgb(0x2b2b2e)});
            last = p;
        }
        c.rect(px(kMap, 0.03f, 0.04f), px(kMap, 0.27f, 0.17f), {rgb(0xa3221a)});
        write(c, "東京", px(kMap, 0.15f, 0.105f), 46.0f, false, 6.0f, {rgb(0xf4efe0)});
        for (int i = 0; i < 70; ++i) { // the names of things, too small to read
            const glm::vec2 p = px(kMap, r.range(0.03f, 0.92f), r.range(0.2f, 0.95f));
            c.rect(p, p + glm::vec2(r.range(14, 34), 4), {rgb(0x4a443a), 0.7f});
        }
        for (float u : {0.25f, 0.5f, 0.75f}) // folds
            c.line(px(kMap, u, 0), px(kMap, u, 1), 3.0f, {rgb(0xb8b09a), 0.8f});
    }
    { // Newsprint: columns set downwards, headlines, two grey pictures. No words.
        c.rect(px(kNews, 0, 0), px(kNews, 1, 1), {rgb(0xc9c2ae)});
        Rng r(9);
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 74; ++col) {
                const float u = 0.02f + float(col) * 0.0131f, v = 0.02f + float(row) * 0.139f;
                if ((row == 0 && col > 44) || (row >= 2 && row <= 3 && col > 12 && col < 34) || r.unit() < 0.05f)
                    continue;
                for (int k = 0; k < 14; ++k)
                    if (r.unit() < 0.9f)
                        c.rect(px(kNews, u, v + float(k) * 0.0088f), px(kNews, u + 0.0075f, v + float(k) * 0.0088f + 0.006f), {rgb(0x3b3833), 0.75f});
            }
        c.rect(px(kNews, 0.18f, 0.31f), px(kNews, 0.45f, 0.56f), {rgb(0x6c675d)});
        c.ellipse(px(kNews, 0.31f, 0.42f), {40, 52}, {rgb(0x9d978a)});
        for (int i = 0; i < 5; ++i)
            c.rect(px(kNews, 0.62f + 0.07f * float(i), 0.025f), px(kNews, 0.67f + 0.07f * float(i), 0.12f), {rgb(0x24221f), 0.9f});
    }
    { // Wrapping paper from a sushi shop: waves in indigo.
        c.rect(px(kWrap, 0, 0), px(kWrap, 1, 1), {rgb(0xe7e0cd)});
        for (int j = 9; j >= 0; --j)
            for (int i = -1; i < 9; ++i)
                for (int k = 3; k > 0; --k) {
                    const glm::vec2 m = px(kWrap, (float(i) + (j % 2 ? 0.5f : 0.0f)) / 8.0f + 0.06f, float(j) / 9.0f + 0.05f);
                    if (m.x > kWrap.x * kW + 26 && m.x < kWrap.z * kW - 26 && m.y > kWrap.y * kH + 26)
                        c.ring(m, float(k) * 8.0f - 2.4f, float(k) * 8.0f, {rgb(0x2a4270)}, kPi, kTau);
                }
    }
    Finish f;
    f.roughness = 0.85f;
    g_sheet = addPainted(lib, "deck_street_print", c, 1.0f, f);
}

redline::MeshData ribbon(const std::vector<glm::vec3>& line, const std::vector<glm::vec3>& across, float width, float thick, const Skin& s)
{
    Geo g;
    std::vector<std::array<glm::vec3, 4>> ring;
    for (size_t i = 0; i < line.size(); ++i) {
        const glm::vec3 t = glm::normalize(line[std::min(i + 1, line.size() - 1)] - line[i ? i - 1 : 0]);
        const glm::vec3 w = glm::normalize(across[i] - t * glm::dot(across[i], t)), n = glm::cross(t, w);
        ring.push_back({line[i] - w * width * 0.5f - n * thick * 0.5f, line[i] + w * width * 0.5f - n * thick * 0.5f, line[i] + w * width * 0.5f + n * thick * 0.5f, line[i] - w * width * 0.5f + n * thick * 0.5f});
    }
    for (size_t i = 0; i + 1 < ring.size(); ++i)
        for (size_t k = 0; k < 4; ++k)
            g.face(ring[i][k], ring[i][(k + 1) % 4], ring[i + 1][(k + 1) % 4], ring[i + 1][k], s);
    if (ring.size() > 1) {
        g.face(ring[0][3], ring[0][2], ring[0][1], ring[0][0], s);
        g.face(ring.back()[0], ring.back()[1], ring.back()[2], ring.back()[3], s);
    }
    return std::move(g.data());
}

// --- The guitar: a plain Spanish-bodied one, much played --------------------
redline::MeshData guitar()
{
    Geo g;
    const Skin spruce = cloth(look().lacquer, {0.62f, 0.38f, 0.16f}), back = cloth(look().lacquer, {0.24f, 0.11f, 0.05f}), neck = cloth(look().lacquer, {0.30f, 0.15f, 0.07f}),
               ebony = cloth(look().lacquer, {0.05f, 0.04f, 0.035f}), bone = plain({0.80f, 0.75f, 0.62f}), steel = finish::chrome();
    // Half the outline, tail to heel: (along, half width), smoothed through the points.
    static constexpr glm::vec2 half[] = {{-0.312f, 0.0f}, {-0.309f, 0.052f}, {-0.290f, 0.112f}, {-0.245f, 0.163f}, {-0.180f, 0.183f}, {-0.115f, 0.172f}, {-0.055f, 0.141f}, {0.000f, 0.121f},
                                         {0.045f, 0.121f},   {0.095f, 0.134f},  {0.135f, 0.137f},  {0.165f, 0.118f},  {0.182f, 0.075f},  {0.186f, 0.030f},  {0.186f, 0.0f}};
    std::vector<glm::vec2> side;
    const int n = int(std::size(half));
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 p0 = half[std::max(i - 1, 0)], p1 = half[i], p2 = half[i + 1], p3 = half[std::min(i + 2, n - 1)];
            const float t = float(k) / 4.0f;
            glm::vec2 p = 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t);
            p.y = std::max(p.y, 0.0f);
            side.push_back(p);
        }
    std::vector<glm::vec2> outline; // anticlockwise from above (x, z)
    for (const glm::vec2& p : side)
        outline.push_back({p.x, p.y});
    for (size_t i = side.size(); i-- > 1;)
        outline.push_back({side[i].x, -side[i].y});
    auto grown = [&](float k) {
        std::vector<glm::vec2> o;
        for (const glm::vec2& p : outline)
            o.push_back({(p.x + 0.063f) * (1.0f + k / 0.25f) - 0.063f, p.y * (1.0f + k / 0.18f)});
        return o;
    };
    g.slab(outline, -kGuitarDepth, -0.001f, spruce, back);
    g.slab(grown(0.0028f), -0.005f, 0.0f, spruce, bone); // the top, bound in cream
    g.slab(grown(0.0028f), -kGuitarDepth - 0.002f, -kGuitarDepth + 0.003f, bone, back);
    // The hole: dark, with a ring of inlay round it. The scratchplate below.
    g.disc({0, 0.0012f, 0}, 0.050f, plain({0.012f, 0.009f, 0.007f}), 40);
    for (float r : {0.0525f, 0.0575f})
        g.bar(circle({0, 0.0006f, 0}, r, X, Z, 40), 0.0013f, ebony, 5, true);
    g.bar(circle({0, 0.0006f, 0}, 0.055f, X, Z, 40), 0.0012f, bone, 5, true);
    std::vector<glm::vec2> plate;
    for (int i = 0; i < 20; ++i) {
        const float a = kTau * float(i) / 20.0f;
        plate.push_back({-0.035f + std::cos(a) * 0.055f, 0.078f - std::sin(a) * 0.026f});
    }
    g.slab(plate, 0.0002f, 0.0018f, plain({0.09f, 0.04f, 0.025f}), plain({0.09f, 0.04f, 0.025f}));
    // Neck, fingerboard, frets with dots, heel, head.
    constexpr float nut = 0.505f, bridge = -0.143f;
    g.block({0.08f, 0.001f, -0.026f}, {nut, 0.0070f, 0.026f}, 0.0015f, ebony);
    std::vector<glm::vec3> under;
    for (int i = 0; i <= 10; ++i)
        under.push_back({glm::mix(0.17f, nut + 0.01f, float(i) / 10.0f), -0.0085f, 0.0f});
    {
        const size_t first = g.vertexCount();
        g.bar(under, 0.0225f, neck, 18);
        for (size_t i = first; i < g.vertexCount(); ++i) { // half round, flat under the board
            glm::vec3& p = g.data().vertices[i].position;
            p.y = p.y > 0.0f ? 0.0f : p.y * 0.86f;
        }
    }
    g.block({0.145f, -kGuitarDepth + 0.004f, -0.020f}, {0.205f, -0.006f, 0.020f}, 0.010f, neck);
    for (int f = 1; f <= 18; ++f) {
        const float x = bridge + (nut - bridge) * std::pow(2.0f, -float(f) / 12.0f);
        g.bar({{x, 0.0073f, -0.0255f}, {x, 0.0073f, 0.0255f}}, 0.0011f, steel, 5);
        if (f == 5 || f == 7 || f == 10 || f == 12)
            g.disc({x + (nut - bridge) * std::pow(2.0f, -float(f) / 12.0f) * 0.029f, 0.0073f, 0}, 0.0032f, bone, 10);
    }
    g.block({nut, 0.001f, -0.0245f}, {nut + 0.005f, 0.0092f, 0.0245f}, 0.001f, bone);
    {
        const size_t first = g.vertexCount();
        g.slab({{0.0f, 0.026f}, {0.03f, 0.036f}, {0.165f, 0.040f}, {0.185f, 0.022f}, {0.178f, 0.0f}, {0.185f, -0.022f}, {0.165f, -0.040f}, {0.03f, -0.036f}, {0.0f, -0.026f}}, -0.016f, 0.0f, back, neck);
        for (int k = 0; k < 6; ++k) {
            const float x = 0.048f + 0.042f * float(k % 3), z = k < 3 ? 0.026f : -0.026f, out = k < 3 ? 1.0f : -1.0f;
            g.rod({x, -0.002f, z}, 0.0034f, 0.014f, steel, 10);
            g.bar({{x, -0.010f, z}, {x, -0.010f, z + out * 0.028f}}, 0.0022f, steel, 6);
            g.block({x - 0.007f, -0.0135f, z + out * 0.028f - 0.004f}, {x + 0.007f, -0.0065f, z + out * 0.028f + 0.004f}, 0.0025f, bone);
        }
        g.transformFrom(first, turn(-0.22f, Z), {nut + 0.004f, 0.002f, 0}); // the head leans back
    }
    // Bridge, saddle, strings.
    g.block({bridge - 0.013f, 0.0f, -0.078f}, {bridge + 0.013f, 0.0078f, 0.078f}, 0.003f, ebony);
    g.block({bridge - 0.0015f, 0.005f, -0.037f}, {bridge + 0.0015f, 0.0112f, 0.037f}, 0.0006f, bone);
    for (int k = 0; k < 6; ++k) {
        const float u = (float(k) - 2.5f) / 2.5f, thin = 0.00075f - 0.00007f * float(k);
        const float peg = 0.048f + 0.042f * float(k < 3 ? k : 5 - k);
        const glm::vec3 post = glm::vec3(nut + 0.004f, 0.002f, 0) + turn(-0.22f, Z) * glm::vec3(peg, 0.009f, k < 3 ? -0.026f : 0.026f);
        g.bar({{bridge - 0.008f, 0.0076f, u * 0.0285f}, {bridge, 0.0116f, u * 0.0285f}, {nut + 0.002f, 0.0098f, u * 0.0205f}, post}, thin, k < 3 ? finish::oldBrass() : plain({0.72f, 0.70f, 0.64f}), 4);
        g.turned({bridge + 0.007f, 0.0076f, u * 0.0285f}, {{0.0f, 0.0f}, {0.0026f, 0.0f}, {0.0026f, 0.002f}, {0.0f, 0.003f}}, bone, 8);
    }
    lathe(g, kGuitarTail + glm::vec3(-0.012f, 0, 0), {{0.0f, 0.0f}, {0.0065f, 0.001f}, {0.0065f, 0.005f}, {0.0035f, 0.007f}, {0.0035f, 0.014f}}, steel, 14);
    return std::move(g.data());
}

// --- Flowers ----------------------------------------------------------------
namespace {
// One bloom facing up at `at`: petals curled round each other, or a daisy's rays.
void bloom(Geo& g, const glm::vec3& at, const glm::vec3& up, float size, glm::vec3 color, bool rose, Rng& r)
{
    const glm::vec3 a = glm::normalize(glm::cross(up, std::abs(up.x) < 0.8f ? X : Z)), b = glm::cross(up, a);
    const float spin = r.range(0, kTau);
    auto petal = [&](float angle, float in, float out, float low, float high, float wide, glm::vec3 c) {
        const glm::vec3 d = a * std::cos(angle) + b * std::sin(angle), w = a * -std::sin(angle) + b * std::cos(angle);
        const glm::vec3 p0 = at + d * in + up * low - w * wide * 0.35f, p1 = at + d * in + up * low + w * wide * 0.35f;
        const glm::vec3 m0 = at + d * glm::mix(in, out, 0.65f) + up * glm::mix(low, high, 0.75f) - w * wide * 0.55f, m1 = m0 + w * wide * 1.1f;
        const glm::vec3 t0 = at + d * out + up * high - w * wide * 0.24f, t1 = t0 + w * wide * 0.48f;
        const Skin s = plain(c), under = plain(c * 0.7f);
        g.face(p0, p1, m1, m0, s);
        g.face(m0, m1, t1, t0, s);
        g.face(m0, m1, p1, p0, under);
        g.face(t0, t1, m1, m0, under);
    };
    if (rose) {
        for (int ring = 0; ring < 4; ++ring) {
            const float u = float(ring) / 3.0f;
            const int n = 3 + ring;
            for (int i = 0; i < n; ++i)
                petal(spin + kTau * (float(i) + 0.4f * float(ring)) / float(n), size * 0.10f, size * glm::mix(0.16f, 0.62f, u), 0.0f, size * glm::mix(0.95f, 0.50f, u), size * glm::mix(0.34f, 0.62f, u),
                      color * glm::mix(0.62f, 1.05f, u) * r.range(0.92f, 1.08f));
        }
    } else {
        for (int i = 0; i < 15; ++i)
            petal(spin + kTau * float(i) / 15.0f, size * 0.12f, size * 0.62f, size * 0.10f, size * r.range(0.10f, 0.24f), size * 0.17f, color * r.range(0.9f, 1.05f));
        const size_t first = g.vertexCount();
        g.turned({0, 0, 0}, {{size * 0.17f, 0.0f}, {size * 0.14f, size * 0.11f}, {0.0f, size * 0.15f}}, plain({0.72f, 0.47f, 0.07f}), 10);
        g.transformFrom(first, glm::mat3(a, up, glm::cross(a, up)), at + up * size * 0.09f);
    }
}
void bunch(Geo& g, const glm::vec3& at, const glm::vec3& up, uint32_t seed)
{
    Rng r(seed + 77);
    static const glm::vec3 dyes[] = {{0.56f, 0.03f, 0.05f}, {0.80f, 0.36f, 0.42f}, {0.86f, 0.82f, 0.72f}, {0.82f, 0.60f, 0.12f}, {0.62f, 0.10f, 0.20f}};
    const glm::vec3 dye = dyes[seed % 5];
    const bool rose = seed % 3 != 2;
    const glm::vec3 a = glm::normalize(glm::cross(up, std::abs(up.x) < 0.8f ? X : Z)), b = glm::cross(up, a);
    const Skin stem = plain({0.10f, 0.20f, 0.06f}), leaf = plain({0.08f, 0.22f, 0.07f}), leafUnder = plain({0.12f, 0.24f, 0.10f});
    for (int i = 0; i < 9; ++i) {
        const float q = i == 0 ? 0.0f : 1.0f, an = float(i) * kTau / 8.0f + r.range(-0.15f, 0.15f);
        const glm::vec3 lean = (a * std::cos(an) + b * std::sin(an)) * q;
        const float tall = r.range(0.235f, 0.275f) - 0.02f * q;
        const glm::vec3 top = at + up * tall + lean * 0.058f, dir = glm::normalize(up + lean * 0.45f);
        g.bar({at - up * 0.055f + lean * 0.008f, at + up * 0.06f + lean * 0.014f, top - dir * 0.02f, top}, 0.0017f, stem, 5);
        bloom(g, top, dir, r.range(0.036f, 0.043f), dye, rose, r);
        for (int k = 0; k < 2; ++k) { // leaves
            const glm::vec3 p = at + up * r.range(0.14f, 0.19f) + lean * 0.036f, out = glm::normalize(a * std::cos(an + float(k) * 2.4f) + b * std::sin(an + float(k) * 2.4f) + up * 0.5f), w = glm::normalize(glm::cross(out, up)) * 0.012f;
            const glm::vec3 tip = p + out * 0.055f, mid = p + out * 0.026f;
            g.face(p, mid + w, tip, mid - w, leaf);
            g.face(p, mid - w, tip, mid + w, leafUnder);
        }
    }
    // Newspaper rolled round the stems into a cone, open in front, tied with straw.
    const int n = 22;
    for (int i = 0; i < n; ++i) {
        auto edge = [&](int k, float v) {
            const float u = float(k) / float(n), an = u * kTau * 1.06f + 0.3f, rad = glm::mix(0.017f, 0.066f + 0.004f * u, std::pow(v, 1.15f)) + 0.0014f * u;
            const float h = glm::mix(-0.075f, 0.175f + 0.028f * std::cos(an), v);
            return at + up * h + (a * std::cos(an) + b * std::sin(an)) * rad;
        };
        const glm::vec4 uv{glm::mix(kNews.x, kNews.z, float(i) / n * 0.6f), kNews.y + 0.02f, glm::mix(kNews.x, kNews.z, float(i + 1) / n * 0.6f), kNews.y + 0.26f};
        const Skin s = cloth(g_sheet), in = cloth(g_sheet, glm::vec3(0.75f));
        g.picture(edge(i, 0), edge(i + 1, 0), edge(i + 1, 1), edge(i, 1), s, uv);
        g.picture(edge(i + 1, 0), edge(i, 0), edge(i, 1), edge(i + 1, 1), in, uv);
    }
    g.bar(circle(at + up * 0.0f, 0.0315f, a, b, 16), 0.0015f, plain({0.55f, 0.44f, 0.22f}), 5, true);
}
} // namespace

redline::MeshData flowers(uint32_t seed)
{
    Geo g;
    bunch(g, {0, 0, 0}, Y, seed);
    return std::move(g.data());
}

redline::MeshData flowerBasket(uint32_t seed)
{
    Geo g;
    const Skin cane = cloth(look().lacquer, {0.42f, 0.28f, 0.13f}), dark = cloth(look().lacquer, {0.27f, 0.17f, 0.08f});
    constexpr float rim = -0.255f, foot = -0.415f, wide = 0.150f, base = 0.110f;
    // Woven: canes going round, over and under the stakes.
    constexpr int stakes = 24, rows = 13;
    auto radius = [&](float y) { return glm::mix(base, wide, (y - foot) / (rim - foot)); };
    for (int j = 0; j < rows; ++j) {
        const float y = glm::mix(foot + 0.006f, rim - 0.006f, float(j) / float(rows - 1));
        std::vector<glm::vec3> p;
        for (int i = 0; i < stakes * 2; ++i) {
            const float a = kTau * float(i) / float(stakes * 2), r = radius(y) + 0.0034f * std::sin(a * float(stakes) + kPi * float(j));
            p.push_back({std::cos(a) * r, y, std::sin(a) * r});
        }
        g.bar(p, 0.0066f, j % 4 == 3 ? dark : cane, 6, true);
    }
    for (int i = 0; i < stakes; ++i) {
        const float a = kTau * (float(i) + 0.25f) / float(stakes);
        g.bar({{std::cos(a) * base, foot, std::sin(a) * base}, {std::cos(a) * wide, rim, std::sin(a) * wide}}, 0.0032f, dark, 5);
    }
    g.disc({0, foot + 0.004f, 0}, base, dark, 28);
    g.disc({0, foot + 0.003f, 0}, base, dark, 28, {}, 0, true);
    g.disc({0, rim - 0.05f, 0}, radius(rim - 0.05f) - 0.004f, plain({0.05f, 0.07f, 0.03f}), 28); // wet moss
    g.bar(circle({0, rim, 0}, wide + 0.002f, X, Z, 40), 0.0088f, dark, 8, true);
    // The handle is an arch over the middle, in the plane across z.
    std::vector<glm::vec3> arch;
    for (int i = 0; i <= 20; ++i) {
        const float a = kPi * float(i) / 20.0f, s = std::sin(a);
        arch.push_back({std::cos(a) * -wide * 0.0f, rim + (0.0f - rim) * std::pow(s, 0.62f), -std::cos(a) * wide * (1.0f - 0.35f * s)});
    }
    g.bar(arch, 0.0085f, cane, 10);
    // Bunches, leaning out to both sides of it.
    for (int i = 0; i < 6; ++i) {
        const float side = i < 3 ? 1.0f : -1.0f, z = (float(i % 3) - 1.0f) * 0.076f;
        const glm::vec3 up = glm::normalize(glm::vec3(side * 0.62f, 1.0f, z * 2.2f));
        bunch(g, {side * 0.062f, rim - 0.018f, z}, up, seed * 7 + uint32_t(i));
    }
    return std::move(g.data());
}

// --- The fire watch -----------------------------------------------------------
redline::MeshData clapper()
{
    Geo g;
    g.block({-0.019f, -0.085f, -0.019f}, {0.019f, 0.150f, 0.019f}, 0.003f, cloth(look().darkWood, {0.62f, 0.42f, 0.24f}));
    g.bar({{0, -0.083f, 0}, {0.002f, -0.10f, 0.004f}, {0.006f, -0.15f, 0.002f}, {0.004f, -0.20f, -0.004f}, {0.006f, -0.235f, 0}}, 0.0030f, plain({0.55f, 0.08f, 0.06f}), 6);
    g.turned({0.006f, -0.290f, 0}, {{0.0f, 0.0f}, {0.009f, 0.002f}, {0.006f, 0.040f}, {0.003f, 0.056f}, {0, 0.057f}}, plain({0.52f, 0.08f, 0.06f}), 10);
    return std::move(g.data());
}
redline::MeshData lantern()
{
    Geo g;
    const Skin wood = cloth(look().lacquer, {0.05f, 0.04f, 0.04f});
    g.turned({0, -0.435f, 0}, {{0.0f, 0.0f}, {0.062f, 0.0f}, {0.062f, 0.030f}, {0.055f, 0.030f}}, wood, 28);
    g.turned({0, -0.090f, 0}, {{0.050f, 0.0f}, {0.062f, 0.0f}, {0.062f, 0.030f}, {0.050f, 0.030f}, {0.050f, 0.0f}}, wood, 28);
    g.bar({{-0.058f, -0.066f, 0}, {-0.052f, -0.022f, 0}, {-0.018f, -0.004f, 0}, {0, -0.003f, 0}, {0.018f, -0.004f, 0}, {0.052f, -0.022f, 0}, {0.058f, -0.066f, 0}}, 0.0022f, finish::gunmetal(), 6);
    return std::move(g.data());
}
redline::MeshData lanternPaper()
{
    Geo g;
    const Skin s{glm::vec3(1.0f), Material::Sign, g_sheet};
    constexpr int U = 40, V = 26;
    for (int j = 0; j < V; ++j)
        for (int i = 0; i < U; ++i) {
            auto at = [&](int a, int b) {
                const float v = float(b) / V, an = kTau * float(a) / U;
                const float r = 0.058f + 0.060f * std::pow(std::sin(kPi * std::clamp(v, 0.0f, 1.0f)), 0.55f) - (b % 2 ? 0.0016f : 0.0f); // ribbed over its hoops
                return glm::vec3(std::sin(an) * r, -0.408f + 0.321f * v, std::cos(an) * r);
            };
            const glm::vec4 uv{glm::mix(kLantern.x, kLantern.z, (float(i) + 0.0f) / U), glm::mix(kLantern.w, kLantern.y, float(j + 1) / V), glm::mix(kLantern.x, kLantern.z, float(i + 1) / U),
                               glm::mix(kLantern.w, kLantern.y, float(j) / V)};
            g.picture(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), s, uv);
        }
    return std::move(g.data());
}
redline::MeshData lanternPole()
{
    Geo g;
    const Skin bamboo = cloth(look().lacquer, {0.46f, 0.36f, 0.17f});
    g.bar({{0, 0, -0.10f}, {0, 0, 0.12f}, {0, 0.012f, 0.30f}, {0, 0.040f, 0.415f}}, 0.0105f, bamboo, 10);
    for (float z : {-0.04f, 0.09f, 0.20f})
        g.bar(circle({0, z > 0.15f ? 0.004f : 0.0f, z}, 0.0108f, X, Y, 12), 0.0016f, bamboo, 5, true);
    g.bar({{0, 0.040f, 0.413f}, {0, 0.050f, 0.420f}, {0, 0.046f, 0.428f}, {0, 0.034f, 0.424f}, {0, 0.031f, 0.418f}}, 0.0020f, finish::gunmetal(), 6);
    return std::move(g.data());
}

// --- Noodles ------------------------------------------------------------------
namespace {
void seiro(Geo& g, const glm::vec3& at, float yaw, Rng& r) // a square box with a slatted bottom, 21 cm
{
    const float red = r.range(0.85f, 1.1f);
    const Skin out = cloth(look().lacquer, glm::vec3(0.30f, 0.035f, 0.025f) * red), in = cloth(look().lacquer, {0.045f, 0.035f, 0.03f});
    const size_t first = g.vertexCount();
    constexpr float h = 0.105f, t = 0.008f, tall = 0.046f;
    for (float s : {-1.0f, 1.0f}) {
        g.block({s > 0 ? h - t : -h, 0, -h}, {s > 0 ? h : -h + t, tall, h}, 0.002f, out);
        g.block({-h + t, 0, s > 0 ? h - t : -h}, {h - t, tall, s > 0 ? h : -h + t}, 0.002f, out);
    }
    g.block({-h + t, 0.010f, -h + t}, {h - t, 0.016f, h - t}, 0.001f, in);
    g.transformFrom(first, turn(yaw, Y), at);
}
void bowl(Geo& g, const glm::vec3& at, Rng& r) // a lidded bowl
{
    const Skin s = r.below(2) ? cloth(look().lacquer, {0.36f, 0.04f, 0.03f}) : plain({0.66f, 0.68f, 0.68f});
    g.turned(at, {{0.0f, 0.0f}, {0.034f, 0.0f}, {0.034f, 0.008f}, {0.052f, 0.018f}, {0.071f, 0.045f}, {0.075f, 0.070f}, {0.073f, 0.073f}, {0.060f, 0.084f}, {0.026f, 0.090f}, {0.026f, 0.098f}, {0.0f, 0.098f}}, s, 26);
}
} // namespace

redline::MeshData trays(int tall, uint32_t seed)
{
    Geo g;
    Rng r(seed + 3);
    const Skin wood = cloth(look().darkWood, {0.55f, 0.38f, 0.22f});
    g.block({-0.125f, 0.0f, -0.245f}, {0.125f, 0.013f, 0.245f}, 0.003f, wood); // the board, 25 cm by 49
    for (float s : {-1.0f, 1.0f}) {
        g.block({-0.125f, 0.013f, s * 0.240f - 0.006f}, {0.125f, 0.030f, s * 0.240f + 0.006f}, 0.002f, wood);
        g.block({s * 0.120f - 0.005f, 0.013f, -0.234f}, {s * 0.120f + 0.005f, 0.030f, 0.234f}, 0.002f, wood);
    }
    for (int column = 0; column < 2; ++column) {
        const float z = column ? 0.116f : -0.116f;
        float y = 0.0135f;
        glm::vec2 off{0.0f};
        const int n = tall - column;
        for (int i = 0; i < n; ++i) {
            off = glm::clamp(off + glm::vec2(r.range(-0.0025f, 0.0025f), r.range(-0.0015f, 0.0015f)), glm::vec2(-0.006f, -0.004f), glm::vec2(0.006f, 0.004f));
            seiro(g, {off.x, y, z + off.y}, r.range(-0.018f, 0.018f), r);
            y += 0.0465f;
        }
        if (column == 0) { // a lid, and the jug of dipping sauce
            g.block({off.x - 0.106f, y, z - 0.106f}, {off.x + 0.106f, y + 0.009f, z + 0.106f}, 0.002f, cloth(look().lacquer, {0.05f, 0.04f, 0.035f}));
            g.turned({off.x + 0.02f, y + 0.009f, z}, {{0.0f, 0.0f}, {0.040f, 0.0f}, {0.047f, 0.03f}, {0.042f, 0.075f}, {0.026f, 0.098f}, {0.028f, 0.110f}, {0.0f, 0.112f}}, cloth(look().lacquer, {0.30f, 0.04f, 0.03f}), 22);
            g.bar({{off.x + 0.062f, y + 0.055f, z}, {off.x + 0.082f, y + 0.085f, z}, {off.x + 0.088f, y + 0.098f, z}}, 0.0055f, cloth(look().lacquer, {0.30f, 0.04f, 0.03f}), 8);
        } else {
            g.block({off.x - 0.106f, y, z - 0.106f}, {off.x + 0.106f, y + 0.009f, z + 0.106f}, 0.002f, cloth(look().lacquer, {0.05f, 0.04f, 0.035f}));
            bowl(g, {off.x, y + 0.009f, z}, r);
        }
    }
    return std::move(g.data());
}
redline::MeshData fallenTrays(uint32_t seed)
{
    Geo g;
    Rng r(seed + 19);
    const Skin wood = cloth(look().darkWood, {0.55f, 0.38f, 0.22f}), noodle = plain({0.50f, 0.42f, 0.32f});
    size_t first = g.vertexCount();
    g.block({-0.125f, 0, -0.245f}, {0.125f, 0.013f, 0.245f}, 0.003f, wood);
    g.transformFrom(first, turn(0.7f, Y), {0.2f, 0.0f, -0.35f});
    for (int i = 0; i < 13; ++i) { // spilled forward in a fan, lying flat or on edge
        const float d = 0.25f + 0.13f * float(i) + r.range(-0.05f, 0.05f), a = r.range(-0.55f, 0.55f), yaw = r.range(0, kTau);
        const glm::vec3 p{std::sin(a) * d, 0.0f, std::cos(a) * d};
        first = g.vertexCount();
        seiro(g, {0, 0, 0}, 0.0f, r);
        const int way = int(r.below(3));
        if (way == 0)
            g.transformFrom(first, turn(yaw, Y), p);
        else if (way == 1)
            g.transformFrom(first, turn(yaw, Y) * turn(kPi, X), p + glm::vec3(0, 0.046f, 0));
        else
            g.transformFrom(first, turn(yaw, Y) * turn(kPi * 0.5f, X), p + glm::vec3(0, 0.105f, 0));
        for (int k = 0; k < 9; ++k) { // soba
            std::vector<glm::vec3> line;
            glm::vec2 q{p.x + r.range(-0.14f, 0.14f), p.z + r.range(-0.14f, 0.14f)};
            float h = r.range(0, kTau);
            for (int j = 0; j < 9; ++j) {
                line.push_back({q.x, 0.0022f + 0.0016f * float(k % 3), q.y});
                q += glm::vec2(std::cos(h), std::sin(h)) * 0.017f;
                h += r.range(-0.8f, 0.8f);
            }
            g.bar(line, 0.0016f, noodle, 4);
        }
    }
    return std::move(g.data());
}

// --- The bicycle ----------------------------------------------------------------
redline::MeshData bicycleFrame()
{
    using B = Bicycle;
    Geo g;
    const Skin black = {{0.018f, 0.018f, 0.020f}, Material::Plain, look().lacquer}, chrome = finish::chrome(), leather = cloth(look().leather, {0.20f, 0.11f, 0.06f});
    const glm::vec3 bb{0, B::bracket, 0}, seat{0, 0.700f, -0.150f}, headTop{0, 0.86f, 0.4605f}, headLow{0, 0.70f, 0.5228f}, rear{0, B::wheel, B::rear};
    g.bar({headTop + glm::vec3(0, 0.02f, -0.008f), headLow}, 0.0185f, black, 14);
    g.bar({headTop, seat + glm::vec3(0, -0.02f, 0.004f)}, 0.0135f, black, 12); // top tube
    g.bar({headLow + glm::vec3(0, 0.03f, -0.01f), bb}, 0.0145f, black, 12);
    g.bar({bb, seat}, 0.0145f, black, 12);
    lathe(g, bb - X * 0.036f, {{0.0f, 0.0f}, {0.021f, 0.0f}, {0.021f, 0.072f}, {0.0f, 0.072f}}, black, 16, true);
    for (float s : {-1.0f, 1.0f}) {
        g.bar({bb + glm::vec3(s * 0.022f, 0, -0.02f), glm::vec3(s * 0.045f, B::bracket + 0.01f, -0.16f), rear + X * (s * 0.056f)}, 0.0085f, black, 8);
        g.bar({seat + glm::vec3(s * 0.012f, -0.02f, -0.005f), glm::vec3(s * 0.045f, 0.60f, -0.23f), rear + X * (s * 0.056f)}, 0.0075f, black, 8);
        lathe(g, rear + X * (s * 0.062f - 0.006f), {{0.0f, 0.0f}, {0.011f, 0.0f}, {0.011f, 0.012f}, {0.0f, 0.012f}}, chrome, 6, true);
        // The big carrier over the back wheel, and its stays.
        g.bar({glm::vec3(s * 0.105f, 0.735f, -0.24f), glm::vec3(s * 0.105f, 0.735f, -0.74f)}, 0.0075f, black, 8);
        g.bar({glm::vec3(s * 0.100f, 0.730f, -0.68f), rear + X * (s * 0.066f)}, 0.0055f, black, 8);
        g.bar({glm::vec3(s * 0.100f, 0.730f, -0.36f), rear + X * (s * 0.066f)}, 0.0055f, black, 8);
    }
    for (int i = 0; i < 6; ++i)
        g.bar({glm::vec3(-0.105f, 0.735f, -0.24f - 0.1f * float(i)), glm::vec3(0.105f, 0.735f, -0.24f - 0.1f * float(i))}, 0.0065f, black, 8);
    g.bar({seat + glm::vec3(0, 0.0f, -0.01f), glm::vec3(0, 0.735f, -0.24f)}, 0.006f, black, 8);
    // Saddle: sprung leather, wide behind.
    g.bar({seat, glm::vec3(0, 0.775f, -0.168f)}, 0.0125f, chrome, 12);
    const size_t first = g.vertexCount();
    g.cushion({0, 0, 0}, {0.095f, 0.030f, 0.135f}, leather, 3.0f);
    for (size_t i = first; i < g.vertexCount(); ++i) { // narrow toward the nose
        glm::vec3& p = g.data().vertices[i].position;
        const float u = glm::smoothstep(-0.04f, 0.12f, p.z);
        p.x *= glm::mix(1.0f, 0.26f, u);
        p.y += 0.010f * (1.0f - u) * std::abs(p.x) / 0.095f;
    }
    g.transformFrom(first, glm::mat3(1.0f), {0, B::saddleTop - 0.030f, -0.175f});
    for (float s : {-1.0f, 1.0f}) { // coil springs
        std::vector<glm::vec3> coil;
        for (int i = 0; i <= 40; ++i)
            coil.push_back({s * 0.052f + 0.012f * std::cos(float(i) * 0.8f), 0.757f + 0.036f * float(i) / 40.0f, -0.255f + 0.012f * std::sin(float(i) * 0.8f)});
        g.bar(coil, 0.0022f, chrome, 5);
    }
    g.bar({glm::vec3(-0.052f, 0.757f, -0.255f), glm::vec3(0, 0.765f, -0.17f), glm::vec3(0.052f, 0.757f, -0.255f)}, 0.004f, chrome, 6);
    // Mudguard, chain case, stand folded up, number plate, rear reflector.
    auto guard = [&](float z, float from, float to) {
        std::vector<glm::vec3> line, across;
        for (int i = 0; i <= 26; ++i) {
            const float a = glm::mix(from, to, float(i) / 26.0f);
            line.push_back({0, B::wheel + std::sin(a) * 0.362f, z + std::cos(a) * 0.362f});
            across.push_back(X);
        }
        g.append(ribbon(line, across, 0.060f, 0.0016f, black), glm::mat3(1.0f), glm::vec3(0.0f));
    };
    guard(B::rear, 0.35f, kPi + 0.35f);
    for (float s : {-1.0f, 1.0f})
        g.bar({glm::vec3(s * 0.030f, B::wheel + std::sin(2.9f) * 0.362f, B::rear + std::cos(2.9f) * 0.362f), rear + X * (s * 0.056f)}, 0.0024f, chrome, 5);
    std::vector<glm::vec2> chain; // (z, y) round both sprockets, a flat case on the right
    for (int i = 0; i <= 14; ++i)
        chain.push_back({0.0f + 0.112f * std::cos(-kPi * 0.5f + kPi * float(i) / 14.0f), B::bracket + 0.112f * std::sin(-kPi * 0.5f + kPi * float(i) / 14.0f)});
    for (int i = 0; i <= 10; ++i)
        chain.push_back({B::rear - 0.055f * std::sin(kPi * float(i) / 10.0f), B::wheel + 0.055f * std::cos(kPi * float(i) / 10.0f)});
    {
        const size_t at = g.vertexCount();
        g.slab([&] {
            std::vector<glm::vec2> o;
            for (const glm::vec2& p : chain)
                o.push_back({p.y, p.x}); // slab (x, z) = (height, forward)
            std::reverse(o.begin(), o.end());
            float area = 0.0f;
            for (size_t i = 0; i < o.size(); ++i) {
                const glm::vec2 &p = o[i], &q = o[(i + 1) % o.size()];
                area += p.x * q.y - q.x * p.y;
            }
            if (area > 0.0f) // anticlockwise from above = clockwise in (x, z)
                std::reverse(o.begin(), o.end());
            return o;
        }(), 0.0f, 0.016f, black, black);
        // Stand the slab on edge: its x is up, its up is to the right (-x).
        g.transformFrom(at, glm::mat3(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1)), {-0.040f, 0, 0});
    }
    g.bar({glm::vec3(0.075f, B::wheel, B::rear), glm::vec3(0.078f, 0.30f, -0.72f), glm::vec3(0.0f, 0.300f, -0.862f), glm::vec3(-0.078f, 0.30f, -0.72f), glm::vec3(-0.075f, B::wheel, B::rear)}, 0.006f, black, 8);
    g.turned({0, 0.600f, -0.735f}, {{0.0f, 0.0f}, {0.022f, 0.0f}, {0.022f, 0.012f}, {0.0f, 0.014f}}, plain({0.40f, 0.02f, 0.02f}), 16);
    return std::move(g.data());
}
redline::MeshData bicycleFork()
{
    using B = Bicycle;
    Geo g;
    const Skin black = {{0.018f, 0.018f, 0.020f}, Material::Plain, look().lacquer}, chrome = finish::chrome(), rubber = plain({0.05f, 0.045f, 0.04f});
    const glm::vec3 axis = B::steerAxis(), axle{0, B::wheel, B::front}, crown{0, 0.688f, 0.5276f}, stem = B::head + axis * 0.075f;
    for (float s : {-1.0f, 1.0f}) {
        g.bar({crown + X * (s * 0.044f), glm::vec3(s * 0.050f, 0.50f, 0.602f), glm::vec3(s * 0.050f, 0.40f, 0.635f), axle + X * (s * 0.052f)}, 0.0092f, black, 10);
        lathe(g, axle + X * (s * 0.058f - 0.006f), {{0.0f, 0.0f}, {0.010f, 0.0f}, {0.010f, 0.012f}, {0.0f, 0.012f}}, chrome, 6, true);
        // Bars swept back to the rider, grips, rod brake levers, stays.
        const glm::vec3 grip{s * B::grip.x, B::grip.y, B::grip.z};
        g.bar({stem, glm::vec3(s * 0.07f, 0.985f, 0.435f), glm::vec3(s * 0.17f, 1.000f, 0.415f), glm::vec3(s * 0.235f, 1.005f, 0.360f), grip + glm::vec3(0, 0, 0.055f), grip - glm::vec3(0, 0, 0.060f)}, 0.0110f, chrome, 12);
        g.bar({grip + glm::vec3(0, 0, 0.055f), grip - glm::vec3(0, 0, 0.066f)}, 0.0155f, rubber, 14);
        g.bar({glm::vec3(s * 0.10f, 0.962f, 0.430f), glm::vec3(s * 0.20f, 0.966f, 0.385f), grip + glm::vec3(0, -0.044f, 0.07f), grip + glm::vec3(0, -0.044f, -0.03f)}, 0.0038f, chrome, 7);
    }
    g.bar({crown + X * -0.05f, crown + X * 0.05f}, 0.0125f, black, 10);
    g.bar({B::head, stem}, 0.0120f, chrome, 12);
    g.bar({glm::vec3(0.018f, 0.965f, 0.437f), glm::vec3(0.018f, 0.71f, 0.548f)}, 0.0032f, chrome, 6); // brake rod
    std::vector<glm::vec3> line, across;
    for (int i = 0; i <= 22; ++i) {
        const float a = glm::mix(0.65f, kPi - 0.25f, float(i) / 22.0f);
        line.push_back({0, B::wheel + std::sin(a) * 0.362f, B::front + std::cos(a) * 0.362f});
        across.push_back(X);
    }
    g.append(ribbon(line, across, 0.060f, 0.0016f, black), glm::mat3(1.0f), glm::vec3(0.0f));
    { // the lamp on its bracket, a bell
        const size_t at = g.vertexCount();
        g.turned({0, 0, 0}, {{0.0f, -0.055f}, {0.026f, -0.048f}, {0.040f, -0.015f}, {0.043f, 0.0f}, {0.041f, 0.004f}}, chrome, 24);
        g.turned({0, 0.001f, 0}, {{0.041f, 0.0f}, {0.022f, 0.007f}, {0.0f, 0.009f}}, {{0.80f, 0.80f, 0.72f}, Material::Plain, -1}, 24);
        g.transformFrom(at, turn(kPi * 0.5f, X), B::lamp);
        g.bar({glm::vec3(0, 0.80f, 0.50f), B::lamp + glm::vec3(0, -0.035f, -0.03f)}, 0.005f, black, 6);
        g.turned({-0.120f, 0.998f, 0.426f}, {{0.024f, 0.0f}, {0.022f, 0.010f}, {0.012f, 0.018f}, {0.0f, 0.020f}}, chrome, 18);
    }
    return std::move(g.data());
}
redline::MeshData bicycleWheel()
{
    Geo g;
    const float r = Bicycle::wheel;
    const Skin tyre = plain({0.030f, 0.029f, 0.028f}), chrome = finish::chrome(), spoke = finish::aluminium();
    g.bar(circle({0, 0, 0}, r - 0.0185f, Y, Z, 72), 0.0185f, tyre, 14, true);
    for (float x : {-0.013f, 0.013f})
        g.bar(circle({x, 0, 0}, r - 0.036f, Y, Z, 72), 0.0050f, chrome, 7, true);
    std::vector<glm::vec3> line, across;
    for (int i = 0; i <= 72; ++i) {
        const float a = kTau * float(i) / 72.0f;
        line.push_back({0, std::cos(a) * (r - 0.039f), std::sin(a) * (r - 0.039f)});
        across.push_back(X);
    }
    g.append(ribbon(line, across, 0.026f, 0.002f, chrome), glm::mat3(1.0f), glm::vec3(0.0f));
    lathe(g, {-0.048f, 0, 0}, {{0.0f, 0.0f}, {0.006f, 0.0f}, {0.006f, 0.012f}, {0.028f, 0.012f}, {0.028f, 0.016f}, {0.014f, 0.022f}, {0.014f, 0.074f}, {0.028f, 0.080f}, {0.028f, 0.084f}, {0.006f, 0.084f}, {0.006f, 0.096f}, {0.0f, 0.096f}},
          chrome, 20, true);
    for (int i = 0; i < 36; ++i) { // crossed three times, like any wheel
        const float side = i % 2 ? 1.0f : -1.0f, at = kTau * float(i / 2) / 18.0f + (i % 2 ? 0.17f : 0.0f), lean = (i / 2) % 2 ? 1.05f : -1.05f;
        g.bar({glm::vec3(side * 0.034f, std::cos(at + lean) * 0.026f, std::sin(at + lean) * 0.026f), glm::vec3(0, std::cos(at) * (r - 0.040f), std::sin(at) * (r - 0.040f))}, 0.0011f, spoke, 4);
    }
    return std::move(g.data());
}
redline::MeshData bicycleCranks()
{
    using B = Bicycle;
    Geo g;
    const Skin chrome = finish::chrome();
    lathe(g, {-0.060f, 0, 0}, {{0.0f, 0.0f}, {0.008f, 0.0f}, {0.008f, 0.120f}, {0.0f, 0.120f}}, chrome, 12, true);
    for (float s : {1.0f, -1.0f}) {
        g.bar({glm::vec3(s * 0.066f, -s * 0.012f, 0), glm::vec3(s * 0.066f, s * (B::crank + 0.008f), 0)}, 0.0092f, chrome, 10);
        g.bar({glm::vec3(s * 0.066f, s * B::crank, 0), glm::vec3(s * (B::pedalOut + 0.045f), s * B::crank, 0)}, 0.0050f, chrome, 8);
    }
    return std::move(g.data());
}
redline::MeshData bicyclePedal()
{
    Geo g;
    const Skin rubber = plain({0.05f, 0.046f, 0.042f}), steel = finish::gunmetal();
    for (float z : {-0.030f, 0.030f})
        g.block({-0.042f, -0.0115f, z - 0.011f}, {0.042f, 0.0115f, z + 0.011f}, 0.003f, rubber);
    for (float x : {-0.044f, 0.044f})
        g.block({x - 0.0015f, -0.007f, -0.036f}, {x + 0.0015f, 0.007f, 0.036f}, 0.0006f, steel);
    return std::move(g.data());
}

// --- In people's hands ------------------------------------------------------------
redline::MeshData paperBag(uint32_t seed)
{
    Geo g;
    constexpr float w = 0.130f, d = 0.058f, top = -0.030f, low = -0.350f;
    constexpr int U = 36, V = 18;
    const glm::vec3 kraft{0.42f, 0.29f, 0.17f};
    std::vector<glm::vec3> p(size_t(U) * size_t(V + 1));
    for (int j = 0; j <= V; ++j)
        for (int i = 0; i < U; ++i) {
            // Round the four sides, pinched flat at the rolled top, filled out by folded clothes.
            const float v = float(j) / V, a = kTau * float(i) / U, e = 0.34f;
            auto pw = [&](float x) { return (x < 0 ? -1.0f : 1.0f) * std::pow(std::abs(x), e); };
            const float pinch = glm::smoothstep(0.55f, 1.0f, v), belly = 1.0f + 0.06f * std::sin(v * kPi);
            glm::vec3 q{pw(std::cos(a)) * w * belly, glm::mix(low, top, v), pw(std::sin(a)) * glm::mix(d, 0.006f, pinch) * belly};
            const float crease = tileNoise(float(i) * 0.55f, float(j) * 0.9f, 64, seed) - 0.5f;
            q += glm::vec3(std::cos(a), 0, std::sin(a)) * crease * 0.011f * (j == 0 ? 0.2f : 1.0f);
            p[size_t(j * U + i)] = q;
        }
    const Skin paper = plain(kraft);
    for (int j = 0; j < V; ++j)
        for (int i = 0; i < U; ++i) {
            const int k = (i + 1) % U;
            const glm::vec3 &a = p[size_t(j * U + i)], &b = p[size_t(j * U + k)], &c = p[size_t((j + 1) * U + k)], &e = p[size_t((j + 1) * U + i)];
            const glm::vec3 n = glm::cross(c - a, e - b), out = (a + b + c + e) * 0.25f * glm::vec3(1, 0, 1);
            glm::dot(n, out) > 0.0f ? g.face(a, b, c, e, paper) : g.face(e, c, b, a, paper);
        }
    g.block({-w, low - 0.001f, -d}, {w, low + 0.004f, d}, 0.002f, plain(kraft * 0.85f));
    // The rolled top, which is what you hold.
    g.block({-w * 1.0f, -0.034f, -0.0095f}, {w * 1.0f, 0.012f, 0.0095f}, 0.006f, plain(kraft * 0.94f));
    g.bar({glm::vec3(-w * 0.99f, -0.012f, 0.0100f), glm::vec3(w * 0.99f, -0.014f, 0.0100f)}, 0.0018f, plain(kraft * 0.7f), 5);
    return std::move(g.data());
}
redline::MeshData sushiBox()
{
    Geo g;
    constexpr float w = 0.095f, d = 0.062f, h = 0.052f, top = -0.150f;
    const Skin paper = cloth(g_sheet);
    g.block({-w, top - h, -d}, {w, top, d}, 0.003f, plain({0.72f, 0.68f, 0.58f}));
    const glm::vec4 uv{kWrap.x + 0.01f, kWrap.y + 0.01f, kWrap.z - 0.01f, kWrap.y + 0.17f}, thin{kWrap.x + 0.01f, kWrap.y + 0.05f, kWrap.z - 0.01f, kWrap.y + 0.12f};
    const float e = 0.0006f;
    g.picture({-w + 0.003f, top + e, d - 0.003f}, {w - 0.003f, top + e, d - 0.003f}, {w - 0.003f, top + e, -d + 0.003f}, {-w + 0.003f, top + e, -d + 0.003f}, paper, uv);
    for (float s : {1.0f, -1.0f}) {
        g.picture({-s * (w - 0.003f), top - h + 0.003f, s * (d + e)}, {s * (w - 0.003f), top - h + 0.003f, s * (d + e)}, {s * (w - 0.003f), top - 0.003f, s * (d + e)}, {-s * (w - 0.003f), top - 0.003f, s * (d + e)}, paper, thin);
        g.picture({s * (w + e), top - h + 0.003f, s * (d - 0.003f)}, {s * (w + e), top - h + 0.003f, -s * (d - 0.003f)}, {s * (w + e), top - 0.003f, -s * (d - 0.003f)}, {s * (w + e), top - 0.003f, s * (d - 0.003f)}, paper, thin);
    }
    const Skin string = plain({0.60f, 0.10f, 0.08f});
    constexpr float o = 0.0022f;
    g.bar({{0, top + o, d + o}, {0, top + o, -d - o}, {0, top - h - o, -d - o}, {0, top - h - o, d + o}}, 0.0014f, string, 5, true);
    g.bar({{w + o, top + o, 0}, {-w - o, top + o, 0}, {-w - o, top - h - o, 0}, {w + o, top - h - o, 0}}, 0.0014f, string, 5, true);
    for (float s : {1.0f, -1.0f}) // up to the finger it hangs on
        g.bar({{0, top + 0.004f, 0}, {s * 0.012f, top * 0.55f, 0}, {s * 0.011f, -0.018f, 0}, {s * 0.006f, -0.002f, 0}, {0, 0.003f, 0}}, 0.0013f, string, 5);
    g.turned({0, top + 0.001f, 0}, {{0.0f, 0.0f}, {0.006f, 0.002f}, {0.005f, 0.007f}, {0.0f, 0.009f}}, string, 10);
    return std::move(g.data());
}
redline::MeshData camera()
{
    Geo g;
    const Skin body = cloth(look().leather, {0.05f, 0.05f, 0.05f}), chrome = finish::chrome(), glass = plain({0.03f, 0.04f, 0.07f});
    g.block({-0.066f, -0.040f, 0.0f}, {0.066f, 0.018f, 0.033f}, 0.006f, body);
    g.block({-0.066f, 0.016f, 0.0f}, {0.066f, 0.036f, 0.033f}, 0.004f, chrome);
    g.block({-0.020f, 0.034f, 0.006f}, {0.018f, 0.046f, 0.030f}, 0.003f, chrome);
    g.block({-0.012f, 0.037f, 0.0305f}, {0.010f, 0.044f, 0.0312f}, 0.0003f, glass);
    g.rod({0.045f, 0.035f, 0.016f}, 0.010f, 0.007f, chrome, 18);
    g.rod({-0.046f, 0.035f, 0.016f}, 0.012f, 0.006f, chrome, 20);
    g.rod({-0.024f, 0.035f, 0.016f}, 0.0045f, 0.008f, chrome, 12);
    const size_t first = g.vertexCount();
    g.turned({0, 0, 0}, {{0.027f, 0.0f}, {0.027f, 0.012f}, {0.024f, 0.013f}, {0.024f, 0.030f}, {0.021f, 0.033f}, {0.017f, 0.033f}, {0.015f, 0.026f}}, chrome, 28, true);
    g.disc({0, 0.026f, 0}, 0.0155f, glass, 24);
    g.transformFrom(first, turn(kPi * 0.5f, X), {0, -0.010f, 0.032f});
    for (float s : {-1.0f, 1.0f})
        g.bar(circle({s * kCameraLug.x, kCameraLug.y, kCameraLug.z}, 0.005f, Y, Z, 10), 0.0012f, chrome, 4, true);
    return std::move(g.data());
}
redline::MeshData map()
{
    Geo g;
    const float w = kMapSize.x * 0.5f, h = kMapSize.y;
    constexpr int panels = 4;
    // Four folds, standing a little proud of flat.
    auto at = [&](float u, float v) {
        const float f = u * panels, ridge = std::abs(f - 2.0f * std::round(f * 0.5f)); // 0 at even folds, 1 at odd
        return glm::vec3(-(u * 2.0f - 1.0f) * w, v * h, 0.016f * ridge - 0.10f * std::pow(std::abs(u * 2.0f - 1.0f), 2.0f) * 0.6f);
    };
    const Skin print = cloth(g_sheet), back = plain({0.70f, 0.67f, 0.58f});
    for (int i = 0; i < panels * 2; ++i)
        for (int j = 0; j < 2; ++j) {
            const float u0 = float(i) / (panels * 2), u1 = float(i + 1) / (panels * 2), v0 = float(j) * 0.5f, v1 = v0 + 0.5f;
            g.picture(at(u0, v0), at(u1, v0), at(u1, v1), at(u0, v1), print, {glm::mix(kMap.x, kMap.z, u0), glm::mix(kMap.w, kMap.y, v1), glm::mix(kMap.x, kMap.z, u1), glm::mix(kMap.w, kMap.y, v0)});
            const glm::vec3 o{0, 0, 0.0008f};
            g.face(at(u1, v0) + o, at(u0, v0) + o, at(u0, v1) + o, at(u1, v1) + o, back);
        }
    return std::move(g.data());
}
redline::MeshData news(int how)
{
    Geo g;
    Rng r(uint64_t(how) + 3u);
    const glm::vec2 half = how ? glm::vec2(0.14f, 0.20f) : glm::vec2(0.27f, 0.20f);
    constexpr int N = 9;
    float bump[N + 1][N + 1];
    for (auto& row : bump)
        for (float& b : row)
            b = r.range(-1.0f, 1.0f);
    auto at = [&](int i, int j) {
        const float u = float(i) / N * 2.0f - 1.0f, v = float(j) / N * 2.0f - 1.0f;
        const float curl = how ? 0.05f * std::sin(u * 5.0f + v * 3.0f) + 0.035f * bump[j][i] : 0.07f * u * u * (v > 0 ? 1.4f : 0.7f) - 0.05f * std::abs(u) + 0.014f * bump[j][i];
        return glm::vec3(u * half.x * (how ? 1.0f - 0.2f * std::abs(v) : 1.0f), v * half.y, curl);
    };
    const Skin print = cloth(g_sheet);
    auto uv = [&](int i, int j) { return glm::vec2(glm::mix(kNews.x, kNews.z, float(i) / N), glm::mix(kNews.w, kNews.y, float(j) / N)); };
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const glm::vec3 a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1), back{0, 0, -0.0012f};
            const glm::vec2 p = uv(i, j), q = uv(i + 1, j + 1);
            g.picture(a, b, c, d, print, {p.x, p.y, q.x, q.y});
            g.picture(b + back, a + back, d + back, c + back, print, {q.x, p.y, p.x, q.y});
        }
    return std::move(g.data());
}
redline::MeshData umbrella(int kind)
{
    static const glm::vec3 dyes[] = {{0.36f, 0.07f, 0.05f}, {0.10f, 0.12f, 0.26f}, {0.035f, 0.035f, 0.04f}, {0.42f, 0.10f, 0.16f}};
    const glm::vec3 dye = dyes[std::clamp(kind, 0, 3)];
    const bool paper = kind < 2;
    Geo g;
    const int ribs = paper ? 40 : 8;
    const float wide = paper ? 0.62f : 0.55f, top = 0.98f, drop = paper ? 0.21f : 0.27f;
    const Skin stick = paper ? cloth(look().lacquer, {0.45f, 0.33f, 0.16f}) : finish::gunmetal();
    g.bar({{0, -0.02f, 0}, {0, top + 0.04f, 0}}, paper ? 0.011f : 0.006f, stick, 8);
    if (paper)
        g.turned({0, top - 0.03f, 0}, {{0.045f, 0}, {0.05f, 0.03f}, {0.02f, 0.06f}, {0, 0.07f}}, cloth(look().lacquer, {0.05f, 0.04f, 0.04f}), 12);
    else
        g.bar({{0, 0, 0}, {0, -0.10f, 0}, {0, -0.13f, 0.02f}, {0, -0.13f, 0.06f}, {0, -0.10f, 0.08f}}, 0.011f, cloth(look().lacquer, {0.25f, 0.12f, 0.05f}), 8);
    const float ring[] = {0.0f, paper ? 0.42f : 0.3f, paper ? 0.60f : 0.65f, 1.0f};
    for (int i = 0; i < ribs; ++i)
        for (int k = 0; k < 3; ++k) {
            auto at = [&](int rib, int step) {
                const float a = kTau * float(rib) / float(ribs), r = wide * ring[step];
                return glm::vec3(std::sin(a) * r, top - drop * (paper ? ring[step] : ring[step] * ring[step]), std::cos(a) * r);
            };
            const glm::vec3 p0 = at(i, k), p1 = at(i, k + 1), p2 = at(i + 1, k + 1), p3 = at(i + 1, k);
            const glm::vec3 c = (paper && k == 1 ? glm::vec3(0.82f, 0.77f, 0.64f) : dye) * (i % 2 ? 0.92f : 1.0f);
            g.face(p0, p1, p2, p3, plain(c));
            g.face(p3, p2, p1, p0, plain(c * 0.6f));
        }
    return std::move(g.data());
}
redline::MeshData catDish()
{
    Geo g;
    Rng r(8);
    g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.052f, 0.0f}, {0.072f, 0.022f}, {0.075f, 0.022f}, {0.072f, 0.019f}, {0.053f, 0.004f}, {0.0f, 0.004f}}, finish::aluminium(), 30);
    for (int i = 0; i < 70; ++i) { // rice
        const float a = r.range(0, kTau), q = std::sqrt(r.unit()) * 0.044f;
        const glm::vec3 p{std::cos(a) * q, 0.008f + 0.012f * (1.0f - q / 0.05f), std::sin(a) * q};
        g.ellipsoid(p, {0.0045f, 0.0025f, 0.0028f}, {0.80f, 0.78f, 0.70f}, Material::Plain, 6, 4);
    }
    const size_t first = g.vertexCount(); // a dried sardine
    g.ellipsoid({0, 0, 0}, {0.036f, 0.006f, 0.0065f}, {0.36f, 0.36f, 0.35f}, Material::Plain, 14, 8);
    g.face({0.030f, 0.001f, 0}, {0.050f, 0.001f, 0.009f}, {0.044f, 0.001f, 0}, {0.050f, 0.001f, -0.009f}, plain({0.28f, 0.27f, 0.25f}));
    g.transformFrom(first, turn(0.6f, Y), {0.004f, 0.027f, 0.004f});
    return std::move(g.data());
}

} // namespace deck::tokyo::props
