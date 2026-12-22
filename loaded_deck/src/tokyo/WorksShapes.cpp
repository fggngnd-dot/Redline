// The building sites' own shapes: the frame in red lead, the ramps, the pile rig
// and its hammer, the forge, the road gang's yard. Drawn by WorksView.cpp.
#include "Works.h"

#include "../Geo.h"
#include "../Look.h"
#include "City.h"
#include "WorksPlan.h"

#include <redline/Textures.h>

#include <algorithm>

namespace deck::tokyo {
using namespace plan;

namespace {
const glm::vec3 X{1, 0, 0}, Y{0, 1, 0};
int g_soil = -1, g_wood = -1;
Skin plain(glm::vec3 c) { return {c, redline::Material::Plain, -1}; }

// Rolled steel, along x, y or z: two flanges and a web. a: the middle of the section at one end.
void joist(Geo& g, int axis, glm::vec3 a, float length, float deep, float wide, const Skin& s)
{
    const float t = 0.016f;
    auto part = [&](glm::vec2 lo, glm::vec2 hi) { // across, then up the section
        glm::vec3 l(0.0f), h(0.0f);
        if (axis == 0)
            l = {0, lo.y, lo.x}, h = {length, hi.y, hi.x};
        else if (axis == 1)
            l = {lo.x, 0, lo.y}, h = {hi.x, length, hi.y};
        else
            l = {lo.x, lo.y, 0}, h = {hi.x, hi.y, length};
        g.block(a + l, a + h, 0.003f, s);
    };
    part({-wide * 0.5f, deep * 0.5f - t}, {wide * 0.5f, deep * 0.5f});
    part({-wide * 0.5f, -deep * 0.5f}, {wide * 0.5f, -deep * 0.5f + t});
    part({-0.006f, -deep * 0.5f + t}, {0.006f, deep * 0.5f - t});
}
// A round rivet head on a face looking along n.
void rivetHead(Geo& g, const glm::vec3& at, const glm::vec3& n, const Skin& s)
{
    constexpr int around = 7;
    const glm::vec3 u = glm::normalize(std::abs(n.y) > 0.5f ? glm::cross(n, X) : glm::cross(Y, n)), v = glm::cross(n, u);
    auto ring = [&](int k, float r, float h) {
        const float a = float(k) / float(around) * kTau;
        return at + (u * std::cos(a) + v * std::sin(a)) * r + n * h;
    };
    for (int k = 0; k < around; ++k) {
        g.face(ring(k, 0.019f, 0.0f), ring(k + 1, 0.019f, 0.0f), ring(k + 1, 0.013f, 0.010f), ring(k, 0.013f, 0.010f), s);
        g.face(ring(k, 0.013f, 0.010f), ring(k + 1, 0.013f, 0.010f), at + n * 0.014f, at + n * 0.014f, s);
    }
}
// A cedar pole, not quite straight.
void pole(Geo& g, glm::vec3 a, glm::vec3 b, Rng& rng, const Skin& s)
{
    const glm::vec3 off(rng.range(-0.02f, 0.02f), rng.range(-0.01f, 0.01f), rng.range(-0.02f, 0.02f));
    g.bar({a, glm::mix(a, b, 0.4f) + off, b}, rng.range(0.034f, 0.045f), s, 8);
}
void caged(Geo& g, Geo& lamps, const glm::vec3& at) // a bulb in a wire cage
{
    g.turned(at + glm::vec3(0, 0.03f, 0), {{0.0f, 0.0f}, {0.05f, 0.0f}, {0.03f, 0.05f}, {0.012f, 0.07f}, {0.0f, 0.07f}}, metal({0.2f, 0.2f, 0.2f}, 0.5f), 10);
    lamps.turned(at + glm::vec3(0, -0.075f, 0), {{0.0f, 0.0f}, {0.022f, 0.012f}, {0.032f, 0.04f}, {0.024f, 0.075f}, {0.013f, 0.105f}}, glow({5.5f, 3.9f, 2.2f}), 12);
    for (int k = 0; k < 4; ++k) {
        const float a = float(k) * kPi * 0.5f;
        const glm::vec3 d{std::sin(a), 0, std::cos(a)};
        g.bar({at + d * 0.045f + glm::vec3(0, 0.03f, 0), at + d * 0.055f - glm::vec3(0, 0.04f, 0), at - glm::vec3(0, 0.10f, 0)}, 0.0022f, finish::gunmetal(), 4);
    }
}
// A wheel lying across z.
void tyre(Geo& g, const glm::vec3& c, float r, float wide)
{
    const Skin rubber = plain({0.03f, 0.03f, 0.03f});
    g.bar({c, c + glm::vec3(0, 0, wide)}, r, rubber, 18);
    for (float z : {-0.004f, wide + 0.004f})
        g.bar({c + glm::vec3(0, 0, z - 0.004f), c + glm::vec3(0, 0, z + 0.004f)}, r * 0.55f, plain({0.35f, 0.22f, 0.03f}), 14);
}
// Trodden earth over a plot, lo to hi: lumps, ruts and dark wet hollows, thinning to nothing at the edge.
void earthen(Geo& g, glm::vec2 lo, glm::vec2 hi, glm::vec2 gateAt, glm::vec2 rutTo, float seed)
{
    const float step = 0.35f;
    const int nx = int((hi.x - lo.x) / step), nz = int((hi.y - lo.y) / step);
    const glm::vec2 along = glm::normalize(rutTo - gateAt), over{-along.y, along.x};
    const float far = glm::distance(gateAt, rutTo);
    auto wave = [&](float x, float z) { return 0.5f + 0.17f * (std::sin(x * 0.9f + seed) + std::sin(z * 1.1f - seed + x * 0.4f)) + 0.08f * (std::sin(x * 3.1f + z * 1.7f) + std::sin(z * 4.3f - x * 2.3f + seed)); };
    auto rut = [&](glm::vec2 p) { // 1 in a wheel's track
        const float s = glm::dot(p - gateAt, along), o = std::abs(glm::dot(p - gateAt, over) + 0.25f * std::sin(s * 0.5f));
        return std::exp(-std::pow((o - 0.72f) / 0.16f, 2.0f)) * (1.0f - glm::smoothstep(far - 2.0f, far + 1.0f, s));
    };
    auto height = [&](glm::vec2 p) {
        const float in = std::min(std::min(p.x - lo.x, hi.x - p.x), std::min(p.y - lo.y, hi.y - p.y));
        return glm::mix(-0.02f, 0.012f + 0.045f * wave(p.x, p.y) * (1.0f - 0.8f * rut(p)), glm::smoothstep(0.0f, 0.5f, in));
    };
    const auto first = uint32_t(g.vertexCount());
    for (int k = 0; k <= nz; ++k)
        for (int i = 0; i <= nx; ++i) {
            const glm::vec2 p = lo + (hi - lo) * glm::vec2(float(i) / float(nx), float(k) / float(nz));
            const float e = 0.12f, h = height(p);
            const glm::vec3 n = glm::normalize(glm::vec3(height(p - glm::vec2(e, 0)) - height(p + glm::vec2(e, 0)), 2.0f * e, height(p - glm::vec2(0, e)) - height(p + glm::vec2(0, e))));
            const float wet = glm::clamp(1.35f - wave(p.x, p.y) * 1.3f + 0.35f * rut(p), 0.0f, 1.0f);
            g.put({p.x, h, p.y}, n, cloth(g_soil, glm::mix(glm::vec3(0.72f, 0.58f, 0.44f), glm::vec3(0.34f, 0.27f, 0.21f), wet)), {p.x, -p.y});
        }
    for (int k = 0; k < nz; ++k)
        for (int i = 0; i < nx; ++i) {
            const uint32_t a = first + uint32_t(k * (nx + 1) + i), b = a + 1, c = a + uint32_t(nx + 1), d = c + 1;
            g.addTriangle(a, c, b);
            g.addTriangle(b, c, d);
        }
}
} // namespace

void Works::registerTextures(redline::TextureLibrary& lib)
{
    auto scan = [&](const char* name, float tile, glm::vec3 flat) { // Poly Haven, CC0, already among the game's
        redline::TextureLayerDesc d;
        d.name = std::string("works_") + name;
        const std::string file = std::string("textures/") + name + "/" + name;
        d.albedo = redline::assetPath(file + "_diff.jpg");
        d.normal = redline::assetPath(file + "_nor_gl.jpg");
        d.arm = redline::assetPath(file + "_arm.jpg");
        d.tileMetres = tile;
        d.flatColor = flat;
        return lib.add(d);
    };
    g_soil = scan("coast_sand_01", 2.6f, {0.35f, 0.30f, 0.22f});
    g_wood = scan("kitchen_wood", 0.9f, {0.35f, 0.28f, 0.21f});
}

void Works::upload()
{
    makeFrame();
    makeRig();
    makeSmall();
    makeYard();
}

void Works::makeFrame()
{
    const Finishes& f = finishes();
    const Skin lead = plain({0.36f, 0.085f, 0.045f}), leadHead = plain({0.30f, 0.07f, 0.04f}), cedar = cloth(g_wood, {1.10f, 0.92f, 0.70f}), grey = plain({0.17f, 0.18f, 0.17f}),
               yellow = plain({0.50f, 0.27f, 0.025f}), dark = plain({0.045f, 0.045f, 0.047f}), rope = plain({0.45f, 0.36f, 0.22f}), black = plain({0.02f, 0.02f, 0.02f});
    Rng rng(31);
    auto plank = [&] { return cloth(g_wood, glm::vec3(1.15f, 1.00f, 0.80f) * rng.range(0.70f, 1.15f)); };
    auto weathered = [&] { return cloth(g_wood, glm::vec3(0.80f, 0.74f, 0.66f) * rng.range(0.8f, 1.1f)); };
    Geo steel, d, lamps; // seen from afar; close to; lit
    const float top = kStorey * float(kFloors) + 1.2f;

    // The frame, in red lead. Columns on their footings, gussets, and the rivets through them.
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 c = kFrame + glm::vec3(kBayX * float(i), 0, kBayZ * float(k));
            joist(steel, 1, c + glm::vec3(0, 0.03f, 0), top - float((i + k) % 3) * 0.35f, 0.26f, 0.25f, lead);
            steel.block(c + glm::vec3(-0.24f, 0.0f, -0.24f), c + glm::vec3(0.24f, 0.03f, 0.24f), 0.004f, lead);
            steel.block(c + glm::vec3(-0.45f, -0.35f, -0.45f), c + glm::vec3(0.45f, 0.004f, 0.45f), 0.002f, cloth(f.concrete, {0.8f, 0.8f, 0.78f}));
            for (int s = 1; s <= kFloors; ++s) {
                const float y = float(s) * kStorey;
                for (float side : {-1.0f, 1.0f}) {
                    d.block(c + glm::vec3(-0.30f, y - 0.46f, side * 0.139f - 0.007f), c + glm::vec3(0.30f, y - 0.004f, side * 0.139f + 0.007f), 0.002f, lead);
                    for (int r = 0; r < 4; ++r)
                        for (float x : {-0.24f, -0.17f, -0.07f, 0.07f, 0.17f, 0.24f})
                            rivetHead(d, c + glm::vec3(x, y - 0.40f + 0.115f * float(r), side * 0.146f), {0, 0, side}, leadHead);
                }
            }
        }
    for (int s = 1; s <= kFloors; ++s)
        for (int i = 0; i < 3; ++i) {
            const float y = float(s) * kStorey - 0.175f;
            joist(steel, 2, {kFrame.x + kBayX * float(i), y, kFrame.z}, 2 * kBayZ, 0.35f, 0.24f, lead);
            joist(steel, 0, {kFrame.x, y, kFrame.z + kBayZ * float(i)}, 2 * kBayX, 0.35f, 0.24f, lead);
            if (i < 2 && s < kFloors) // the lighter ones between
                for (float in : {1.83f, 3.67f})
                    joist(steel, 2, {kFrame.x + kBayX * float(i) + in, y + 0.05f, kFrame.z}, 2 * kBayZ, 0.25f, 0.12f, lead);
        }

    earthen(steel, {0.2f, kShibaLo.y + 0.2f}, {kShibaHi.x - 0.1f, kShibaHi.y - 0.2f}, {0.0f, 0.0f}, {12.0f, -4.0f}, 1.0f);

    // Planks: each its own length and shade.
    for (const Board& b : decks()) {
        const bool alongX = b.hi.x - b.lo.x > b.hi.z - b.lo.z;
        const float across = alongX ? b.hi.z - b.lo.z : b.hi.x - b.lo.x, wide = across / std::max(1.0f, std::round(across / 0.24f));
        for (float w = 0.0f; w < across - 0.01f; w += wide) {
            const float lift = rng.range(-0.008f, 0.0f), over = rng.range(-0.05f, 0.10f);
            if (alongX)
                d.block({b.lo.x - over, b.lo.y, b.lo.z + w + 0.004f}, {b.hi.x + over * 0.5f, b.hi.y + lift, b.lo.z + w + wide - 0.004f}, 0.004f, plank());
            else
                d.block({b.lo.x + w + 0.004f, b.lo.y, b.lo.z - over * 0.2f}, {b.lo.x + w + wide - 0.004f, b.hi.y + lift, b.hi.z + over * 0.2f}, 0.004f, plank());
        }
    }

    // The ramps, cleated, on cedar poles.
    for (const Ramp& r : ramps()) {
        const glm::mat3 t = slope(r);
        const float len = glm::distance(r.from, r.to);
        auto box = [&](glm::vec3 lo, glm::vec3 hi, const Skin& s) { // a block on the slope
            const glm::vec3 c = r.from + t * ((lo + hi) * 0.5f), h = (hi - lo) * 0.5f;
            auto p = [&](float x, float y, float z) { return c + t * (h * glm::vec3(x, y, z)); };
            d.face(p(-1, 1, 1), p(1, 1, 1), p(1, 1, -1), p(-1, 1, -1), s);
            d.face(p(-1, -1, -1), p(1, -1, -1), p(1, -1, 1), p(-1, -1, 1), s);
            d.face(p(-1, -1, 1), p(1, -1, 1), p(1, 1, 1), p(-1, 1, 1), s);
            d.face(p(1, -1, -1), p(-1, -1, -1), p(-1, 1, -1), p(1, 1, -1), s);
            d.face(p(1, -1, 1), p(1, -1, -1), p(1, 1, -1), p(1, 1, 1), s);
            d.face(p(-1, -1, -1), p(-1, -1, 1), p(-1, 1, 1), p(-1, 1, -1), s);
        };
        for (int k = 0; k < 4; ++k)
            box({0, -0.05f, -0.55f + 0.275f * float(k) + 0.004f}, {len, rng.range(-0.006f, 0.0f), -0.275f + 0.275f * float(k) - 0.004f}, plank());
        for (float s = 0.35f; s < len; s += 0.38f)
            box({s, 0.0f, -0.52f}, {s + 0.035f, 0.022f, 0.52f}, cedar);
        for (float z : {-0.5f, 0.5f})
            pole(d, r.from + t * glm::vec3(0.1f, -0.09f, z), r.from + t * glm::vec3(len, -0.09f, z), rng, cedar);
        if (r.from.z < 0.0f) // the outer lane has rails
            for (float h : {0.55f, 1.0f})
                pole(d, glm::vec3(r.from.x, r.from.y + h, r.from.z - 0.57f), glm::vec3(r.to.x, r.to.y + h, r.to.z - 0.57f), rng, cedar);
    }
    for (float x = kRampFrom - 1.35f; x < kRampTo + 1.5f; x += 1.78f)
        for (float z : {-1.44f, -0.20f}) {
            pole(d, {x, 0, z}, {x + rng.range(-0.05f, 0.05f), top + rng.range(-0.2f, 0.6f), z}, rng, cedar);
            for (int s = 1; s <= kFloors; ++s) { // lashings
                const float y = float(s) * kStorey;
                d.bar({{x - 0.05f, y - 0.10f, z - 0.05f}, {x + 0.055f, y - 0.06f, z - 0.05f}, {x + 0.055f, y - 0.10f, z + 0.055f}, {x - 0.055f, y - 0.06f, z + 0.055f}}, 0.008f, rope, 4, true);
            }
        }
    for (int s = 1; s <= kFloors; ++s) {
        const float y = float(s) * kStorey, over = s == 1 ? 6.0f : 1.9f;
        for (float z : {-1.44f, -0.20f})
            pole(d, {kRampFrom - 1.6f, y - 0.09f, z}, {kRampTo + 1.6f, y - 0.09f, z}, rng, cedar);
        for (float h : {0.55f, 1.0f}) { // rails where a man could step off
            pole(d, {kFrame.x - 0.2f, y + h, kFrame.z + 2 * kBayZ + 0.2f}, {kFrame.x + 2 * kBayX + 0.2f, y + h, kFrame.z + 2 * kBayZ + 0.2f}, rng, cedar);
            pole(d, {kFrame.x - 0.22f, y + h, kFrame.z}, {kFrame.x - 0.22f, y + h, kFrame.z + 2 * kBayZ}, rng, cedar);
        }
        if (s == kFloors)
            continue;
        std::vector<glm::vec3> flex{{14.2f, y + 3.20f, over}};
        for (float x : {16.6f, 19.6f, 22.8f}) { // bulbs on a flex
            caged(d, lamps, {x, y + 3.05f, over});
            flex.push_back({x - 1.3f, y + 3.05f, over});
            flex.push_back({x, y + 3.13f, over});
        }
        flex.push_back({24.8f, y + 3.20f, over});
        d.bar(flex, 0.006f, black, 5);
    }

    // The hoarding: tin on a timber frame, with the gate open.
    for (const auto& [z0, z1] : {std::pair{kShibaLo.y, -3.5f}, std::pair{3.5f, kShibaHi.y}}) {
        for (float z = z0; z < z1 - 0.05f; z += 0.9f) {
            const float e = std::min(z + 0.9f, z1), tall = rng.range(2.36f, 2.44f);
            const Skin tin = cloth(f.tin, glm::vec3(0.92f, 0.96f, 1.0f) * rng.range(0.75f, 1.05f));
            steel.face({-0.03f, 0.04f, z}, {-0.03f, 0.04f, e}, {-0.03f, tall, e}, {-0.03f, tall, z}, tin);
            steel.face({-0.02f, 0.04f, e}, {-0.02f, 0.04f, z}, {-0.02f, tall, z}, {-0.02f, tall, e}, tin);
        }
        for (float y : {0.35f, 1.25f, 2.15f})
            steel.block({-0.02f, y, z0}, {0.05f, y + 0.09f, z1}, 0.004f, cedar);
        for (float z = z0 + 0.05f; z < z1; z += 1.8f) {
            steel.block({0.05f, 0, z}, {0.14f, 2.4f, z + 0.09f}, 0.004f, cedar);
            d.bar({{0.12f, 1.9f, z + 0.045f}, {1.15f, 0.02f, z + 0.045f}}, 0.035f, cedar, 6);
        }
    }

    // The hut: boards, a lit window, a tin roof.
    for (float z = 9.0f; z < 11.75f; z += 0.2f)
        for (float x : {3.0f, 6.56f})
            steel.block({x, 0.1f, z}, {x + 0.04f, 2.34f, z + 0.19f}, 0.003f, weathered());
    for (float x = 3.04f; x < 6.4f; x += 0.2f) {
        steel.block({x, 0.1f, 11.76f}, {x + 0.19f, 2.35f, 11.8f}, 0.003f, weathered());
        const bool window = x > 5.0f && x < 6.15f;
        if (!(x > 3.3f && x < 4.15f)) // the door
            steel.block({x, 0.1f, 9.0f}, {x + 0.19f, window ? 1.05f : 2.35f, 9.04f}, 0.003f, weathered());
        if (window)
            steel.block({x, 1.85f, 9.0f}, {x + 0.19f, 2.35f, 9.04f}, 0.003f, weathered());
    }
    steel.block({3.25f, 0.1f, 9.02f}, {4.25f, 2.1f, 9.05f}, 0.004f, cloth(g_wood, {0.55f, 0.72f, 0.55f}));
    lamps.face({6.3f, 1.05f, 9.03f}, {5.0f, 1.05f, 9.03f}, {5.0f, 1.85f, 9.03f}, {6.3f, 1.85f, 9.03f}, glow({1.6f, 1.05f, 0.50f}));
    steel.block({5.62f, 1.05f, 8.99f}, {5.66f, 1.85f, 9.03f}, 0.002f, cedar);
    steel.block({5.0f, 1.43f, 8.99f}, {6.3f, 1.46f, 9.03f}, 0.002f, cedar);
    steel.block({2.8f, 2.35f, 8.7f}, {6.8f, 2.40f, 12.0f}, 0.004f, cloth(f.tin, {0.8f, 0.85f, 0.9f}));

    // Steel, stacked; and the compressor with the gun's air line.
    for (int row = 0; row < 3; ++row)
        for (int k = 0; k < 4 - row; ++k)
            joist(steel, 0, {9.0f + rng.range(-0.1f, 0.15f), 0.18f + 0.23f * float(row), 9.75f + 0.33f * float(k) + 0.16f * float(row)}, 3.4f, 0.20f, 0.15f, lead);
    steel.block({9.2f, 0.34f, -3.05f}, {11.8f, 0.92f, -2.05f}, 0.09f, yellow);
    steel.block({9.3f, 0.92f, -2.95f}, {11.0f, 0.97f, -2.15f}, 0.02f, dark);
    for (float y = 0.45f; y < 0.85f; y += 0.08f)
        steel.block({9.5f, y, -2.06f}, {11.3f, y + 0.03f, -2.04f}, 0.003f, dark);
    for (float x : {9.8f, 11.3f})
        for (float z : {-3.20f, -2.05f})
            tyre(steel, {x, 0.28f, z}, 0.28f, 0.15f);
    d.bar({{11.8f, 0.6f, -2.5f}, {12.6f, 0.03f, -2.2f}, {13.4f, 0.03f, -1.8f}, {13.7f, 0.03f, 0.4f}, {13.75f, 1.6f, 0.8f}, {13.75f, 3.5f, 0.85f}, {14.3f, 3.72f, 1.4f}, {17.0f, 3.70f, 1.9f}, {19.2f, 3.70f, 1.8f}}, 0.022f,
          plain({0.03f, 0.03f, 0.03f}), 8);

    // Two towers of floodlight.
    for (const glm::vec3& p : {kFloodA, kFloodB}) {
        for (float x : {-0.35f, 0.35f})
            for (float z : {-0.35f, 0.35f})
                pole(steel, p + glm::vec3(x, 0, z), p + glm::vec3(x * 0.5f, 7.2f, z * 0.5f), rng, cedar);
        for (float y = 0.8f; y < 7.0f; y += 1.25f) {
            const float r = 0.37f - 0.024f * y;
            steel.bar({p + glm::vec3(-r, y, -r), p + glm::vec3(r, y + 0.4f, -r), p + glm::vec3(r, y + 0.1f, r), p + glm::vec3(-r, y + 0.5f, r)}, 0.022f, cedar, 5, true);
        }
        const glm::vec3 to = glm::normalize(kLitAt - p - glm::vec3(0, kFloodUp, 0)), side = glm::normalize(glm::cross(to, Y)), up = glm::cross(side, to);
        for (float s : {-0.36f, 0.36f}) {
            const glm::vec3 c = p + glm::vec3(0, kFloodUp, 0) + side * s;
            for (int k = 0; k < 24; ++k) { // a dish, and its glass
                const float a = float(k) / 24.0f * kTau, b = float(k + 1) / 24.0f * kTau;
                const glm::vec3 u = side * std::cos(a) + up * std::sin(a), v = side * std::cos(b) + up * std::sin(b);
                for (int way = 0; way < 2; ++way) { // seen from inside and out
                    const glm::vec3 &p0 = way ? v : u, &p1 = way ? u : v;
                    steel.face(c + p0 * 0.32f + to * 0.14f, c + p1 * 0.32f + to * 0.14f, c + p1 * 0.12f - to * 0.18f, c + p0 * 0.12f - to * 0.18f, grey);
                    lamps.face(c + to * 0.10f, c + p0 * 0.30f + to * 0.12f, c + p1 * 0.30f + to * 0.12f, c + to * 0.10f, glow({7.5f, 6.6f, 5.0f}));
                }
            }
        }
        steel.bar({p + glm::vec3(0, 7.0f, 0) - side * 0.6f, p + glm::vec3(0, 7.0f, 0) + side * 0.6f}, 0.03f, cedar, 6);
    }
    // The next piles, waiting their turn on bearers.
    for (int k = 0; k < 4; ++k)
        steel.block({26.6f + 0.42f * float(k), 0.12f, -14.0f}, {26.92f + 0.42f * float(k), 0.44f, -7.0f}, 0.015f, cloth(f.concrete, {0.82f, 0.82f, 0.80f}));
    for (float z : {-12.8f, -8.2f})
        steel.block({26.4f, 0.0f, z}, {28.4f, 0.12f, z + 0.14f}, 0.006f, cedar);

    m_steel = std::make_unique<redline::Mesh>(steel.data());
    m_detail = std::make_unique<redline::Mesh>(d.data());
    m_lamps = std::make_unique<redline::Mesh>(lamps.data());
}

// A tracked crane with the hammer's guide up its front. The pile stands at the origin, the crane behind it.
void Works::makeRig()
{
    const Skin yellow = plain({0.50f, 0.27f, 0.025f}), dark = plain({0.045f, 0.045f, 0.047f}), grey = plain({0.17f, 0.18f, 0.17f}), worn = metal({0.30f, 0.27f, 0.24f}, 0.5f);
    Geo g;
    for (float x : {-1.25f, 1.25f}) {
        g.block({x - 0.30f, 0.05f, -6.9f}, {x + 0.30f, 0.84f, -2.3f}, 0.16f, dark);
        for (float z = -6.72f; z < -2.45f; z += 0.17f)
            for (float y : {0.0f, 0.84f})
                g.block({x - 0.35f, y, z}, {x + 0.35f, y + 0.035f, z + 0.13f}, 0.004f, worn);
        for (int k = 0; k < 6; ++k)
            g.bar({{x - 0.35f, 0.32f, -6.45f + 0.73f * float(k)}, {x + 0.35f, 0.32f, -6.45f + 0.73f * float(k)}}, 0.17f, dark, 16);
    }
    g.block({-0.95f, 0.45f, -5.6f}, {0.95f, 1.0f, -3.4f}, 0.04f, dark);
    g.block({-1.45f, 1.0f, -7.3f}, {1.45f, 1.16f, -2.9f}, 0.02f, yellow);
    g.block({-1.40f, 1.16f, -7.4f}, {1.40f, 2.95f, -4.75f}, 0.07f, yellow);
    for (float y = 1.5f; y < 2.6f; y += 0.13f)
        for (float x : {-1.42f, 1.40f})
            g.block({x, y, -7.0f}, {x + 0.02f, y + 0.05f, -5.6f}, 0.004f, dark);
    for (float x : {0.45f, 1.36f}) // the cab: half panels, posts, a roof
        g.block({x, 1.16f, -4.7f}, {x + 0.04f, 1.95f, -3.1f}, 0.006f, yellow);
    g.block({0.49f, 1.16f, -3.14f}, {1.36f, 1.95f, -3.10f}, 0.006f, yellow);
    for (float x : {0.45f, 1.34f})
        for (float z : {-3.16f, -4.7f})
            g.block({x, 1.95f, z}, {x + 0.06f, 2.75f, z + 0.06f}, 0.004f, yellow);
    g.block({0.40f, 2.75f, -4.75f}, {1.45f, 2.83f, -3.02f}, 0.02f, yellow);
    g.block({0.70f, 1.16f, -4.30f}, {1.15f, 1.60f, -3.90f}, 0.03f, dark);
    for (float x : {0.75f, 0.88f, 1.01f}) // levers
        g.bar({{x, 1.16f, -3.40f}, {x, 1.95f, -3.52f}}, 0.010f, finish::gunmetal(), 6);
    g.turned({-0.8f, 2.93f, -6.4f}, {{0.05f, 0.0f}, {0.05f, 0.7f}, {0.04f, 0.7f}}, dark, 12);
    auto lace = [&](glm::vec3 a, glm::vec3 b, float r, const Skin& s) { // four angles and the lacing between
        const glm::vec3 along = glm::normalize(b - a), v = glm::cross(along, X);
        const float len = glm::distance(a, b), step = r * 2.2f;
        const glm::vec3 c[4] = {X * r + v * r, X * r - v * r, X * -r - v * r, X * -r + v * r};
        for (const glm::vec3& k : c)
            g.bar({a + k, b + k}, 0.032f, s, 6);
        int n = 0;
        for (float t = 0.0f; t < len - 0.2f; t += step, ++n)
            for (int k = 0; k < 4; ++k)
                g.bar({a + along * t + c[(k + n % 2) % 4], a + along * std::min(t + step, len) + c[(k + 1 - n % 2) % 4]}, 0.014f, s, 5);
    };
    lace({-0.35f, 1.3f, -3.3f}, {-0.35f, 13.6f, -1.05f}, 0.30f, yellow);
    lace({0.0f, 0.25f, -0.72f}, {0.0f, 14.4f, -0.72f}, 0.22f, grey);
    for (float x : {-0.17f, 0.17f})
        g.bar({{x, 0.2f, -0.44f}, {x, 14.3f, -0.44f}}, 0.035f, metal({0.55f, 0.55f, 0.56f}, 0.35f), 8);
    g.bar({{-0.3f, 14.45f, -0.6f}, {0.3f, 14.45f, -0.6f}}, 0.16f, dark, 18);
    for (float x : {-0.12f, 0.12f})
        g.bar({{x, 14.6f, -0.6f}, {x, 2.9f, -5.2f}}, 0.010f, finish::gunmetal(), 5);
    g.bar({{0.0f, 0.9f, -0.95f}, {0.0f, 1.05f, -3.0f}}, 0.07f, yellow, 8);
    m_rigMesh = std::make_unique<redline::Mesh>(g.data());

    Geo h; // the hammer, its foot on the pile
    const Skin iron = metal({0.24f, 0.25f, 0.27f}, 0.5f);
    h.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.30f, 0.0f}, {0.30f, 0.26f}, {0.22f, 0.30f}, {0.22f, 0.62f}, {0.30f, 0.66f}, {0.30f, 0.80f}, {0.25f, 0.84f}, {0.25f, 2.70f}, {0.29f, 2.74f}, {0.29f, 2.86f}, {0.215f, 2.90f}}, iron, 28);
    for (int k = 0; k < 9; ++k) // cooling fins
        h.turned({0, 0.95f + 0.11f * float(k), 0}, {{0.25f, 0.0f}, {0.32f, 0.01f}, {0.32f, 0.03f}, {0.25f, 0.04f}}, iron, 28);
    for (float y : {0.72f, 2.5f})
        h.block({-0.24f, y, -0.50f}, {0.24f, y + 0.18f, -0.20f}, 0.01f, yellow);
    for (float x : {-0.24f, 0.24f})
        h.bar({{x, 2.05f, 0.05f}, {x * 1.5f, 2.02f, 0.22f}, {x * 1.5f, 2.20f, 0.34f}}, 0.045f, iron, 10); // exhausts
    m_hammer = std::make_unique<redline::Mesh>(h.data());
    Geo r;
    r.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.205f, 0.0f}, {0.205f, 1.5f}, {0.17f, 1.54f}, {0.0f, 1.54f}}, metal({0.62f, 0.62f, 0.64f}, 0.22f), 28);
    m_ram = std::make_unique<redline::Mesh>(r.data());

    Geo p; // the pile hangs down from its head at the origin
    p.block({-0.16f, -kPileLong, -0.16f}, {0.16f, 0.0f, 0.16f}, 0.018f, cloth(finishes().concrete, {0.86f, 0.86f, 0.83f}));
    for (int k = 0; k <= 10; ++k) { // painted every half metre; the red one is the one that counts
        const float y = -0.6f - 0.5f * float(k), t = k == 0 ? 0.05f : k % 2 ? 0.012f : 0.022f;
        p.block({-0.1625f, y - t, -0.1625f}, {0.1625f, y + t, 0.1625f}, 0.001f, plain(k == 0 ? glm::vec3(0.62f, 0.04f, 0.03f) : glm::vec3(0.62f, 0.60f, 0.52f)));
    }
    m_pileMesh = std::make_unique<redline::Mesh>(p.data());
}

// Forge, bucket, rivet, chalk board, pay tin.
void Works::makeSmall()
{
    const Skin cedar = cloth(g_wood, {1.10f, 0.92f, 0.70f}), dark = plain({0.045f, 0.045f, 0.047f}), chalk = plain({0.75f, 0.75f, 0.70f});
    Rng rng(9);
    Geo g, e, b, c, t;
    g.turned({0, 0.62f, 0}, {{0.0f, 0.0f}, {0.26f, 0.02f}, {0.34f, 0.10f}, {0.36f, 0.17f}, {0.345f, 0.17f}, {0.32f, 0.11f}, {0.0f, 0.09f}}, dark, 28);
    for (int k = 0; k < 3; ++k) {
        const float a = float(k) / 3.0f * kTau;
        g.bar({{std::sin(a) * 0.22f, 0.66f, std::cos(a) * 0.22f}, {std::sin(a) * 0.34f, 0.0f, std::cos(a) * 0.34f}}, 0.014f, dark, 6);
    }
    g.turned({0.44f, 0.35f, 0.0f}, {{0.0f, 0.0f}, {0.13f, 0.0f}, {0.15f, 0.06f}, {0.13f, 0.12f}, {0.0f, 0.12f}}, dark, 18); // the blower and its crank
    g.bar({{0.44f, 0.41f, 0.12f}, {0.44f, 0.41f, 0.24f}, {0.44f, 0.56f, 0.24f}, {0.44f, 0.56f, 0.34f}}, 0.010f, cedar, 6);
    g.bar({{0.44f, 0.36f, 0.0f}, {0.44f, 0.0f, 0.0f}}, 0.016f, dark, 6);
    g.bar({{0.32f, 0.42f, 0.0f}, {0.1f, 0.5f, 0.0f}, {0.0f, 0.63f, 0.0f}}, 0.03f, dark, 8);
    for (int k = 0; k < 60; ++k) { // the coals, hottest in the middle
        const float a = rng.range(0, kTau), d = 0.28f * std::sqrt(rng.unit()), s = rng.range(0.018f, 0.036f), hot = std::max(0.0f, 1.0f - d / 0.24f);
        const glm::vec3 at{std::sin(a) * d, 0.73f + rng.range(0.0f, 0.03f), std::cos(a) * d};
        if (hot > 0.15f)
            e.cushion(at, {s, s * 0.7f, s}, glow(glm::mix(glm::vec3(0.7f, 0.08f, 0.01f), glm::vec3(4.2f, 1.5f, 0.3f), hot)), 2.4f);
        else
            g.cushion(at, {s, s * 0.7f, s}, plain({0.03f, 0.03f, 0.03f}), 2.4f);
    }
    for (int k = 0; k < 6; ++k) { // rivets in them, tails out
        const float a = float(k) * 1.05f;
        const glm::vec3 d{std::sin(a), 0.35f, std::cos(a)}, mid{0, 0.73f, 0};
        e.bar({mid + d * 0.06f, mid + d * 0.15f}, 0.011f, glow({3.2f, 0.7f, 0.1f}), 7);
    }
    // The bucket opens along +y; its handle runs back and down.
    b.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.085f, 0.0f}, {0.145f, 0.27f}, {0.152f, 0.275f}, {0.152f, 0.288f}, {0.140f, 0.288f}, {0.082f, 0.012f}, {0.0f, 0.012f}}, metal({0.42f, 0.40f, 0.37f}, 0.45f), 32);
    b.bar({{0.0f, 0.13f, -0.115f}, {0.0f, 0.02f, -0.20f}, {0.0f, -0.12f, -0.27f}, {0.0f, -0.42f, -0.34f}}, 0.016f, cedar, 8);
    for (int k = 0; k < 4; ++k) { // a rivet, black to cherry
        Geo r;
        const Skin s = k == 0 ? metal({0.16f, 0.14f, 0.14f}, 0.6f) : glow(k == 1 ? glm::vec3(0.35f, 0.03f, 0.01f) : k == 2 ? glm::vec3(1.5f, 0.20f, 0.03f) : glm::vec3(3.6f, 0.85f, 0.12f));
        r.bar({{0, -0.045f, 0}, {0, 0.045f, 0}}, 0.011f, s, 10);
        r.turned({0, 0.040f, 0}, {{0.0f, -0.001f}, {0.019f, 0.0f}, {0.017f, 0.010f}, {0.008f, 0.015f}, {0.0f, 0.016f}}, s, 10);
        m_rivetMesh[k] = std::make_unique<redline::Mesh>(r.data());
    }
    c.block({-0.45f, 0.72f, -0.015f}, {0.45f, 1.42f, 0.01f}, 0.003f, plain({0.03f, 0.05f, 0.04f}));
    for (float x : {-0.45f, 0.45f})
        c.bar({{x, 1.55f, 0.0f}, {x, 0.0f, 0.10f}}, 0.022f, cedar, 6);
    c.bar({{0.0f, 1.5f, -0.03f}, {0.0f, 0.0f, -0.5f}}, 0.020f, cedar, 6);
    for (float y : {0.69f, 1.42f})
        c.block({-0.47f, y, -0.02f}, {0.47f, y + 0.03f, 0.02f}, 0.003f, cedar);
    for (int row = 0; row < 5; ++row)
        for (float x = -0.40f; x < 0.40f; x += rng.range(0.025f, 0.05f)) {
            if (x > 0.05f && x < 0.20f)
                continue;
            const float y = 1.34f - 0.13f * float(row), h = rng.range(0.012f, 0.026f);
            c.bar({{x, y - h, 0.012f}, {x + rng.range(-0.012f, 0.014f), y + h, 0.012f}}, 0.0025f, chalk, 4);
            c.bar({{x - 0.01f, y + rng.range(-h, h), 0.012f}, {x + 0.014f, y + rng.range(-h, h), 0.012f}}, 0.0022f, chalk, 4);
        }
    t.block({-0.11f, 0.0f, -0.08f}, {0.11f, 0.10f, 0.08f}, 0.008f, metal({0.16f, 0.24f, 0.18f}, 0.4f));
    t.bar({{-0.04f, 0.10f, 0}, {-0.04f, 0.125f, 0}, {0.04f, 0.125f, 0}, {0.04f, 0.10f, 0}}, 0.004f, finish::gunmetal(), 6);
    m_forge = std::make_unique<redline::Mesh>(g.data());
    m_embers = std::make_unique<redline::Mesh>(e.data());
    m_bucketMesh = std::make_unique<redline::Mesh>(b.data());
    m_board = std::make_unique<redline::Mesh>(c.data());
    m_tinMesh = std::make_unique<redline::Mesh>(t.data());
}

// Spoil, barriers, red lamps, the tar boiler.
void Works::makeYard()
{
    const Look& l = deck::look();
    const Finishes& f = finishes();
    const Skin earth = cloth(g_soil, {0.42f, 0.33f, 0.26f}), clay = cloth(g_soil, {0.60f, 0.47f, 0.35f}), cedar = cloth(g_wood, {1.10f, 0.92f, 0.70f}), dark = plain({0.045f, 0.045f, 0.047f});
    Rng rng(47);
    Geo g, lamps, heap, clod;
    auto mound = [&](Geo& o, const glm::vec3& at, glm::vec3 size, float seed) { // rough all over
        constexpr int around = 72, rings = 24;
        auto p = [&](int i, int k) {
            const float a = float(i % around) / float(around) * kTau, u = float(k) / float(rings);
            const float lump = 1.0f + 0.07f * std::sin(a * 5.0f + seed) * u + 0.05f * std::sin(a * 11.0f + u * 9.0f) * u + 0.03f * std::sin(a * 23.0f + u * 31.0f) * u;
            const float y = (1.0f - u) * (1.0f + (0.10f * std::sin(a * 3.0f + u * 7.0f) + 0.06f * std::sin(a * 9.0f - u * 17.0f)) * std::min(1.0f, u * 3.0f)) - (k == rings ? 0.02f : 0.0f);
            return at + size * glm::vec3(std::sin(a) * u * lump, y, std::cos(a) * u * lump);
        };
        const auto first = uint32_t(o.vertexCount());
        for (int k = 0; k <= rings; ++k)
            for (int i = 0; i <= around; ++i) {
                const glm::vec3 v = p(i, k), round = p(i + 1, k) - p(i + around - 1, k), down = p(i, std::min(k + 1, rings)) - p(i, std::max(k - 1, 0));
                const glm::vec3 n = k == 0 ? Y : glm::normalize(glm::cross(down, round));
                const float pick = 0.5f + 0.5f * std::sin(float(i) * 0.9f + float(k) * 1.7f + seed);
                Skin sk = earth;
                sk.color = glm::mix(earth.color, clay.color, pick * pick);
                const float reach = float(k) / float(rings) * std::max(size.x, size.z) * 1.15f;
                o.put(v, n, sk, {float(i) / float(around) * kTau * std::max(size.x, size.z) * 0.6f, -reach});
            }
        for (int k = 0; k < rings; ++k)
            for (int i = 0; i < around; ++i) {
                const uint32_t v = first + uint32_t(k * (around + 1) + i), w = v + uint32_t(around + 1);
                o.addTriangle(v, w, w + 1);
                o.addTriangle(v, w + 1, v + 1);
            }
    };
    earthen(g, {-0.4f, kYardLo.y}, {kYardHi.x, kYardHi.y}, {0.0f, -0.6f}, {7.0f, 1.2f}, 4.0f);
    mound(g, kHeap, {2.7f, 1.45f, 2.4f}, 3.0f);
    for (int k = 0; k < 70; ++k) { // broken setts and lumps on it and round it
        const float a = rng.range(0, kTau), d = rng.range(0.2f, 1.2f), s = rng.range(0.04f, 0.12f);
        const glm::vec3 at = kHeap + glm::vec3(std::sin(a) * 2.7f * d, std::max(0.02f, 1.45f * (1.0f - d)), std::cos(a) * 2.4f * d);
        g.cushion(at, {s, s * 0.7f, s * 0.9f}, k % 3 ? cloth(f.concrete, {0.45f, 0.43f, 0.40f}) : clay, 3.0f);
    }
    mound(heap, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, 8.0f);
    clod.cushion({0, 0.02f, 0}, {0.07f, 0.045f, 0.06f}, earth, 2.6f);
    clod.cushion({0.08f, 0.01f, 0.05f}, {0.035f, 0.025f, 0.03f}, clay, 2.6f);
    for (float z : {2.6f, 6.6f}) { // barriers: striped boards on trestles
        for (float e : {-0.78f, 0.78f})
            for (float s : {-1.0f, 1.0f})
                g.bar({{0.0f, 1.02f, z + e}, {s * 0.26f, 0.0f, z + e}}, 0.022f, cedar, 6);
        for (float y : {0.62f, 0.86f})
            for (int k = 0; k < 9; ++k)
                g.block({-0.10f, y, z - 0.9f + 0.2f * float(k)}, {-0.075f, y + 0.15f, z - 0.7f + 0.2f * float(k)}, 0.002f, plain(k % 2 ? glm::vec3(0.70f, 0.55f, 0.06f) : glm::vec3(0.03f)));
        for (float e : {-0.78f, 0.78f}) { // paraffin lamps, red
            const glm::vec3 c{0.0f, 1.04f, z + e};
            g.turned(c, {{0.0f, 0.0f}, {0.06f, 0.0f}, {0.06f, 0.04f}, {0.045f, 0.05f}}, dark, 16);
            lamps.turned(c + glm::vec3(0, 0.05f, 0), {{0.042f, 0.0f}, {0.052f, 0.04f}, {0.048f, 0.09f}, {0.038f, 0.11f}}, glow({1.5f, 0.07f, 0.025f}), 16);
            g.turned(c + glm::vec3(0, 0.16f, 0), {{0.05f, 0.0f}, {0.045f, 0.02f}, {0.02f, 0.05f}, {0.0f, 0.055f}}, dark, 16);
            g.bar({c + glm::vec3(0, 0.03f, -0.06f), c + glm::vec3(0, 0.20f, -0.065f), c + glm::vec3(0, 0.27f, 0), c + glm::vec3(0, 0.20f, 0.065f), c + glm::vec3(0, 0.03f, 0.06f)}, 0.003f, dark, 5);
        }
    }
    // The tar boiler, on its fire.
    for (float x : {8.75f, 10.2f})
        for (float z : {-2.15f, -1.1f})
            g.block({x, 0, z}, {x + 0.06f, 0.42f, z + 0.06f}, 0.004f, dark);
    g.block({8.6f, 0.4f, -2.2f}, {10.4f, 0.55f, -1.0f}, 0.02f, dark);
    g.turned({9.4f, 0.55f, -1.6f}, {{0.52f, 0.0f}, {0.55f, 0.06f}, {0.55f, 0.68f}, {0.58f, 0.72f}, {0.50f, 0.74f}, {0.49f, 0.62f}, {0.0f, 0.62f}}, dark, 32);
    g.turned({10.22f, 0.55f, -2.02f}, {{0.07f, 0.0f}, {0.07f, 1.9f}, {0.10f, 1.95f}, {0.0f, 2.05f}}, dark, 14);
    for (int k = 0; k < 16; ++k) {
        const glm::vec3 at{rng.range(8.8f, 10.1f), 0.05f, rng.range(-2.0f, -1.2f)}, d{rng.range(-0.25f, 0.25f), rng.range(0.0f, 0.12f), rng.range(-0.2f, 0.2f)};
        (k % 2 ? lamps : g).bar({at - d, at + d}, 0.025f, k % 2 ? glow({2.6f, 0.55f, 0.07f}) : plain({0.04f, 0.03f, 0.03f}), 6);
    }
    for (int k = 0; k < 5; ++k) // road plates, not quite square
        g.block({8.2f + 0.04f * float(k % 2), 0.02f + 0.028f * float(k), -6.8f + 0.05f * float(k % 3)}, {10.4f + 0.05f * float(k % 2), 0.045f + 0.028f * float(k), -4.6f + 0.05f * float(k % 3)}, 0.003f,
                cloth(l.floorPlate, {0.7f, 0.6f, 0.5f}));
    pole(g, {6.0f, 0, 6.9f}, {6.0f, 4.4f, 6.9f}, rng, cedar);
    caged(g, lamps, {5.7f, 4.25f, 6.6f});
    g.bar({{6.0f, 4.35f, 6.9f}, {5.7f, 4.36f, 6.6f}, {5.7f, 4.32f, 6.6f}}, 0.012f, dark, 6);
    m_yardMesh = std::make_unique<redline::Mesh>(g.data());
    m_yardLamps = std::make_unique<redline::Mesh>(lamps.data());
    m_heap = std::make_unique<redline::Mesh>(heap.data());
    m_clodMesh = std::make_unique<redline::Mesh>(clod.data());
}

} // namespace deck::tokyo
