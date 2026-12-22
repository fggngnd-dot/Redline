// What the pachinko parlour is made of: the machine, its printed board, the prizes.
#include "ParlourKit.h"

#include "../Look.h"
#include "../tokyo/Signs.h"
#include "../tokyo/Wall.h"
#include "Parlour.h"

#include <redline/Textures.h>

namespace deck::rooms {
using namespace finish;
using redline::Material;
using tokyo::paint;

namespace {
int g_board = -1;
constexpr glm::vec3 kInks[] = {{0.74f, 0.08f, 0.08f}, {0.90f, 0.72f, 0.16f}, {0.10f, 0.32f, 0.62f}, {0.12f, 0.48f, 0.28f}, {0.86f, 0.84f, 0.78f}};
glm::vec2 polar(float a, float r) { return {std::cos(a) * r, std::sin(a) * r}; }
std::unique_ptr<redline::Mesh> mesh(const Geo& g) { return std::make_unique<redline::Mesh>(g.data()); }
} // namespace

namespace parlour {

std::unique_ptr<redline::Mesh> nailMesh(const Pachinko& p)
{
    // Brass, a little domed head on each, all leaning up a touch so a ball stays off the glass.
    Geo g;
    const Skin nail = metal({0.92f, 0.74f, 0.40f}, 0.18f);
    for (const glm::vec2& n : p.nails()) {
        const glm::vec3 a{n.x, n.y + kMid, kBoard}, b{n.x, n.y + kMid + 0.0012f, -0.0085f};
        g.bar({a, b}, Pachinko::kNail, nail, 6);
        g.ellipsoid(b, {0.0021f, 0.0021f, 0.0010f}, nail.color, Material::Metal, 8, 4);
    }
    // Pocket cups, in red and cream celluloid.
    for (const Pachinko::Pocket& k : p.pockets()) {
        const Skin cup = paint(k.tulip ? glm::vec3(0.72f, 0.05f, 0.06f) : glm::vec3(0.85f, 0.78f, 0.60f));
        const glm::vec3 m{k.at.x, k.at.y + kMid, 0};
        g.block(m + glm::vec3(-0.0098f, -0.022f, kBoard), m + glm::vec3(-0.0076f, 0.0f, -0.011f), 0.0006f, cup);
        g.block(m + glm::vec3(0.0076f, -0.022f, kBoard), m + glm::vec3(0.0098f, 0.0f, -0.011f), 0.0006f, cup);
        g.block(m + glm::vec3(-0.0098f, -0.024f, kBoard), m + glm::vec3(0.0098f, -0.020f, -0.011f), 0.0008f, cup);
        g.block(m + glm::vec3(-0.0098f, -0.022f, -0.0125f), m + glm::vec3(0.0098f, -0.007f, -0.0108f), 0.0006f, cup);
    }
    return mesh(g);
}

void Parts::build()
{
    const Look& l = look();
    for (int c = 0; c < 2; ++c) { // the case: wood, nickel round the glass, the board, rails, tray
        Geo g;
        const Skin wood = cloth(l.darkWood, {0.62f, 0.42f, 0.27f}), nickel = chrome(), dark = paint({0.02f, 0.02f, 0.025f}), brassy = metal({0.90f, 0.76f, 0.46f}, 0.16f);
        const Skin board{c ? glm::vec3(1.0f, 0.62f, 0.55f) : glm::vec3(1.0f), Material::Plain, g_board};
        constexpr float w = 0.285f, lo = 0.86f, hi = 1.84f, r = Pachinko::kField, e = kArt;
        g.block({-w, lo, -0.15f}, {w, hi, kBoard - 0.004f}, 0.004f, wood);
        g.picture({-e, kMid - e, kBoard}, {e, kMid - e, kBoard}, {e, kMid + e, kBoard}, {-e, kMid + e, kBoard}, board, {0, 0, 1, 1});
        for (float side : {-1.0f, 1.0f})
            g.block({side > 0 ? e : -w, lo, -0.05f}, {side > 0 ? w : -e, hi, 0.012f}, 0.005f, wood);
        g.block({-e, kMid + e, -0.05f}, {e, hi, 0.012f}, 0.005f, wood);
        g.block({-e, lo, -0.05f}, {e, kMid - e, 0.012f}, 0.005f, wood);
        g.bar({{-e, kMid - e, 0.012f}, {e, kMid - e, 0.012f}, {e, kMid + e, 0.012f}, {-e, kMid + e, 0.012f}}, 0.006f, nickel, 8, true);
        // Rails: a strip of brass on edge, seen from inside and out.
        auto strip = [&](float a0, float a1, float rad, int n) {
            for (int i = 0; i < n; ++i) {
                const glm::vec2 a = polar(glm::mix(a0, a1, float(i) / float(n)), rad), b = polar(glm::mix(a0, a1, float(i + 1) / float(n)), rad);
                const glm::vec3 A{a.x, a.y + kMid, kBoard}, B{b.x, b.y + kMid, kBoard}, up{0, 0, 0.024f};
                g.face(A, B, B + up, A + up, brassy);
                g.face(B, A, A + up, B + up, brassy);
                g.bar({A + up, B + up}, 0.0009f, brassy, 5);
            }
        };
        strip(0.0f, kTau, r + 0.0004f, 96);
        strip(Pachinko::kRailTo, Pachinko::kRailFrom, r - Pachinko::kLane, 28);
        const glm::vec2 stop = polar(Pachinko::kStop, r - 0.007f);
        g.ellipsoid({stop.x, stop.y + kMid, kBoard + 0.009f}, {0.005f, 0.005f, 0.010f}, {0.12f, 0.03f, 0.03f}, Material::Plain, 10, 6);
        // The hole at the bottom that has most of them.
        g.block({-0.062f, kMid - 0.176f, kBoard - 0.001f}, {0.062f, kMid - 0.163f, kBoard + 0.001f}, 0.0005f, dark);
        g.bar({{-0.064f, kMid - 0.1615f, kBoard + 0.004f}, {0.064f, kMid - 0.1615f, kBoard + 0.004f}}, 0.0014f, nickel, 6);
        // The tray, its spout, and the little hole you feed with your left hand.
        g.block({-0.19f, 1.012f, 0.012f}, {0.15f, 1.018f, 0.100f}, 0.002f, nickel);
        g.block({-0.19f, 1.012f, 0.094f}, {0.15f, 1.048f, 0.101f}, 0.003f, nickel);
        for (float x : {-0.194f, 0.146f})
            g.block({x, 1.012f, 0.012f}, {x + 0.007f, 1.048f, 0.100f}, 0.002f, nickel);
        g.block({-0.05f, 1.052f, 0.008f}, {0.05f, 1.088f, 0.018f}, 0.003f, nickel);
        g.block({-0.042f, 1.056f, 0.0175f}, {0.042f, 1.083f, 0.0185f}, 0.0004f, dark);
        g.block({kLever.x - 0.028f, kLever.y - 0.05f, 0.010f}, {kLever.x + 0.028f, kLever.y + 0.05f, 0.016f}, 0.004f, nickel); // the lever's plate
        g.block({-0.075f, hi - 0.062f, 0.012f}, {0.075f, hi - 0.018f, 0.015f}, 0.002f, paint({0.88f, 0.84f, 0.72f}));
        box[c] = mesh(g);
    }
    {
        Geo g;
        g.face({-kArt, kMid - kArt, 0}, {kArt, kMid - kArt, 0}, {kArt, kMid + kArt, 0}, {-kArt, kMid + kArt, 0}, metal({0.9f, 0.95f, 0.95f}, 0.03f));
        glass = mesh(g);
    }
    {
        Geo g; // turns about its top; hangs down and out
        g.bar({{0, 0, 0}, {0, 0, 0.022f}, {0.004f, -0.05f, 0.030f}, {0.006f, -0.072f, 0.040f}}, 0.0042f, chrome(), 10);
        g.ellipsoid({0.006f, -0.080f, 0.043f}, {0.010f, 0.012f, 0.010f}, {0.05f, 0.05f, 0.05f}, Material::Plain, 14, 10);
        g.ellipsoid({0, 0, 0.022f}, {0.009f, 0.009f, 0.005f}, chrome().color, Material::Metal, 14, 8);
        lever = mesh(g);
    }
    {
        Geo g;
        g.ellipsoid({0, 0, 0}, glm::vec3(Pachinko::kBall), {0.80f, 0.81f, 0.83f}, Material::Metal, 14, 9);
        ball = mesh(g);
    }
    for (int side = 0; side < 2; ++side) { // hinged at its foot, standing up
        Geo g;
        const float o = side ? 0.0022f : -0.0022f;
        g.block({-0.0012f, 0.0f, kBoard}, {0.0012f, 0.016f, -0.011f}, 0.0006f, paint({0.80f, 0.07f, 0.09f}));
        g.block({o - 0.0012f, 0.004f, -0.0125f}, {o + 0.0012f, 0.016f, -0.0105f}, 0.0005f, paint({0.90f, 0.72f, 0.22f}));
        petal[side] = mesh(g);
    }
    {
        Geo g;
        for (int k = 0; k < 6; ++k) {
            const glm::vec2 t = polar(kTau * float(k) / 6.0f, 0.0085f);
            g.bar({{0, 0, -0.018f}, {t.x, t.y, -0.018f}}, 0.0011f, paint({0.16f, 0.42f, 0.62f}), 5);
            g.ellipsoid({t.x, t.y, -0.018f}, {0.0024f, 0.0024f, 0.006f}, k % 2 ? glm::vec3(0.88f, 0.84f, 0.70f) : glm::vec3(0.80f, 0.12f, 0.10f), Material::Plain, 8, 6);
        }
        g.ellipsoid({0, 0, -0.016f}, {0.0030f, 0.0030f, 0.009f}, brass().color, Material::Metal, 10, 6);
        mill = mesh(g);
    }
    for (int on = 0; on < 2; ++on) {
        Geo g;
        g.ellipsoid({0, 0, 0}, {0.030f, 0.030f, 0.022f}, on ? glm::vec3(3.4f, 0.55f, 0.16f) : glm::vec3(0.30f, 0.04f, 0.03f), on ? Material::Emissive : Material::Plain, 18, 10);
        lamp[on] = mesh(g);
    }
}

// Paper flags on strings, wall to wall.
void flags(Geo& g, float half, float high)
{
    for (int k = 0; k < 7; ++k) {
        std::vector<glm::vec3> line;
        for (int i = 0; i <= 26; ++i) {
            const float t = 2.0f * float(i) / 26.0f - 1.0f;
            line.push_back({half * t, high - 0.10f - 0.24f * (1.0f - t * t), -4.4f + 1.15f * float(k) + (k % 2 ? 0.3f : -0.3f) * t});
        }
        g.bar(line, 0.002f, paint({0.5f, 0.45f, 0.35f}), 4);
        for (int i = 1; i < 26; ++i) {
            const glm::vec3 m = line[size_t(i)], a = m - glm::vec3(0.06f, 0, 0), b = m + glm::vec3(0.06f, 0, 0), c = m - glm::vec3(0, 0.15f, 0.02f * float(i % 3 - 1)), across{0.004f, 0, 0};
            const Skin s = paint(kInks[(i + k) % 5]);
            g.face(c - across, c + across, b, a, s);
            g.face(c + across, c - across, a, b, s);
        }
    }
}

// Cartons, tins, chocolate and soap along a shelf.
static void goods(Geo& g, Rng& r, float x, float end, float y, float z)
{
    constexpr float deep = 0.13f;
    const Skin pale = paint({0.88f, 0.85f, 0.76f});
    for (; x < end - 0.12f; x += 0.03f) {
        const uint32_t kind = r.below(5);
        const Skin ink = paint(kInks[r.below(5)] * r.range(0.7f, 1.0f));
        const int many = 2 + int(r.below(4));
        const float w = kind == 1 ? 0.075f : kind == 2 ? 0.11f : kind == 4 ? 0.07f : 0.056f;
        for (int i = 0; i < many && x < end - 0.12f; ++i, x += w + 0.006f) {
            const float mid = x + w * 0.5f;
            if (kind == 0 || kind == 3)
                for (int up = 0; up < 3; ++up) { // cigarettes, a band round them
                    const float b = y + 0.084f * float(up);
                    g.block({x, b, z}, {x + w, b + 0.080f, z + 0.024f}, 0.0015f, kind ? ink : pale);
                    g.block({x - 0.0004f, b + 0.030f, z}, {x + w + 0.0004f, b + 0.052f, z + 0.0245f}, 0.0005f, kind ? pale : ink);
                }
            else if (kind == 1)
                for (int up = 0; up < 2; ++up) {
                    const float b = y + 0.112f * float(up);
                    g.turned({mid, b, z + deep * 0.5f}, {{0.036f, 0.0f}, {0.036f, 0.11f}, {0.0f, 0.11f}}, ink, 18, true);
                    g.turned({mid, b + 0.03f, z + deep * 0.5f}, {{0.0365f, 0.0f}, {0.0365f, 0.045f}}, pale, 18, true);
                }
            else if (kind == 2)
                for (int up = 0; up < 4; ++up)
                    g.block({x + 0.004f * float(up % 2), y + 0.032f * float(up), z}, {x + w, y + 0.030f + 0.032f * float(up), z + deep * 0.7f}, 0.002f, up % 2 ? ink : pale);
            else {
                g.turned({mid, y, z + deep * 0.5f}, {{0.0f, 0.0f}, {0.032f, 0.0f}, {0.033f, 0.12f}, {0.022f, 0.14f}, {0.022f, 0.145f}}, metal({0.75f, 0.80f, 0.78f}, 0.1f), 16);
                g.turned({mid, y + 0.142f, z + deep * 0.5f}, {{0.025f, 0.0f}, {0.025f, 0.022f}, {0.0f, 0.022f}}, ink, 16);
            }
        }
    }
}

// The counter: a glass case, shelves up the wall behind it, and the machine that counts.
void prizes(Geo& g, Geo& lit, float back, const Skin& tiled, const Skin& wood)
{
    const float z = back + 0.72f;
    g.block({-1.75f, 0, z}, {1.75f, 0.48f, z + 0.42f}, 0.006f, tiled);
    g.block({-1.75f, 0.96f, z}, {1.75f, 1.00f, z + 0.42f}, 0.006f, wood);
    for (float x : {-1.75f, -0.58f, 0.56f, 1.73f})
        g.block({x, 0.48f, z + 0.40f}, {x + 0.02f, 0.96f, z + 0.42f}, 0.002f, chrome());
    Rng r(1964);
    for (int k = 0; k < 4; ++k) {
        const float y = 1.08f + 0.40f * float(k);
        g.block({-2.3f, y, back}, {2.3f, y + 0.025f, back + 0.24f}, 0.004f, wood);
        goods(g, r, -2.26f, 2.26f, y + 0.025f, back + 0.05f);
    }
    goods(g, r, -1.70f, 1.70f, 0.49f, z + 0.20f);
    g.block({0.52f, 1.0f, z + 0.06f}, {0.86f, 1.15f, z + 0.34f}, 0.02f, paint({0.30f, 0.42f, 0.40f}));
    g.turned({0.69f, 1.15f, z + 0.20f}, {{0.03f, 0.0f}, {0.13f, 0.09f}, {0.135f, 0.09f}, {0.03f, 0.005f}}, chrome(), 28);
    lit.face({0.58f, 1.05f, z + 0.342f}, {0.80f, 1.05f, z + 0.342f}, {0.80f, 1.11f, z + 0.342f}, {0.58f, 1.11f, z + 0.342f}, glow({0.9f, 0.45f, 0.12f}));
    g.block({-1.3f, 2.62f, back + 0.02f}, {1.3f, 2.90f, back + 0.06f}, 0.006f, paint({0.66f, 0.06f, 0.05f}));
    glm::vec2 size{0.0f};
    for (std::vector<glm::vec3> line : tokyo::strokeJapanese("景品交換", 0.21f, false, &size)) { // prizes exchanged
        for (glm::vec3& q : line)
            q += glm::vec3(-size.x * 0.5f, 2.76f - size.y * 0.5f, back + 0.06f);
        if (line.size() > 1)
            g.bar(line, 0.0095f, paint({0.93f, 0.88f, 0.70f}), 6);
    }
}
} // namespace parlour

void registerParlour(redline::TextureLibrary& lib)
{
    // The board: a night sky, with silver rain coming down on an umbrella and the sea.
    constexpr int N = 1024;
    constexpr float M = 512.0f, S = M / parlour::kArt, R = Pachinko::kField * S; // S: pixels to the metre
    Canvas c(N, N, rgb(0x9c1f1c));
    for (int k = 0; k < 32; k += 2) // rays
        c.polygon({{M, M}, M + polar(kTau * float(k) / 32.0f, 900.0f), M + polar(kTau * float(k + 1) / 32.0f, 900.0f)}, {rgb(0xd9a33c), 0.85f});
    c.ellipse({M, M}, {R + 9, R + 9}, {rgb(0xe9d9a8)});
    c.each([&](int x, int y, glm::vec3& p) {
        if (glm::length(glm::vec2(float(x) - M, float(y) - M)) < R)
            p = glm::mix(rgb(0x0c1c3c), rgb(0x1f6f7c), std::clamp(float(y) / N * 1.15f - 0.08f, 0.0f, 1.0f));
    });
    auto inside = [&](glm::vec2 p, float by) { return glm::length(p - glm::vec2(M)) < R - by; };
    c.ellipse({M - 150, M - 190}, {74, 74}, {rgb(0xf3e6b4)});
    c.ellipse({M - 126, M - 204}, {66, 66}, {rgb(0x14305a)});
    for (int j = 0; j < 4; ++j) // the sea
        for (int i = -6; i <= 6; ++i)
            for (int k = 3; k > 0; --k)
                if (const glm::vec2 m{M + 66.0f * (float(i) + (j % 2 ? 0.5f : 0.0f)), M + 236.0f + 33.0f * float(j)}; inside(m, 40))
                    c.ellipse(m, glm::vec2(11.0f * float(k)), {k % 2 ? rgb(0xe8efe6) : rgb(0x23527a)});
    const glm::vec2 top{M, M - 24}; // the umbrella, from above
    for (int k = 0; k < 16; ++k) {
        const float a = kTau * float(k) / 16.0f, b = kTau * float(k + 1) / 16.0f;
        c.polygon({top, top + polar(a, 118.0f), top + polar((a + b) * 0.5f, 112.0f), top + polar(b, 118.0f)}, {k % 2 ? rgb(0xc62c26) : rgb(0xd9483a)});
    }
    c.ring(top, 74, 88, {rgb(0xf1e6c8)});
    c.ellipse(top, {13, 13}, {rgb(0x201820)});
    Rng r(88);
    for (int k = 0; k < 300; ++k) {
        const glm::vec2 p{r.range(60, N - 60), r.range(40, N - 60)};
        const float l = r.range(16, 58);
        const glm::vec2 q = p + glm::vec2(-l * 0.22f, l);
        if (inside(p, 8) && inside(q, 8))
            c.line(p, q, r.range(1.4f, 3.2f), {rgb(0xdfe8ee), r.range(0.35f, 0.9f)});
    }
    redline::Font slab;
    const bool lettered = slab.load(redline::assetPath("fonts/abrilfatface/AbrilFatface-Regular.ttf"));
    for (glm::vec2 at : {glm::vec2(-0.098f, -0.032f), glm::vec2(0.098f, -0.032f), glm::vec2(0.0f, -0.062f)}) {
        const glm::vec2 m{M + at.x * S, M - at.y * S};
        c.star(m, 46, 30, 12, {rgb(0xf4d35a)});
        if (lettered)
            c.text(slab, "15", m, 30, {rgb(0x8d1512)});
    }
    Finish f;
    f.roughness = 0.28f; // lacquered
    g_board = addPainted(lib, "deck_pachinko", c, 1.0f, f);
}

} // namespace deck::rooms
