#include "Kit.h"
#include "TableDice.h"

#include "Geo.h"

#include <redline/Log.h>
#include <redline/Model.h>

#include <algorithm>

namespace deck {
using namespace finish;
using redline::Material;

namespace {
Skin wood(glm::vec3 tint = glm::vec3(1.0f)) { return cloth(look().darkWood, tint); }
Skin lacquer(glm::vec3 c) { return cloth(look().lacquer, c); }
Skin hide(glm::vec3 tint = glm::vec3(1.0f)) { return cloth(look().leather, tint); }
constexpr glm::vec4 kWhole{0.0f, 0.0f, 1.0f, 1.0f};

float bowlY(float r) { return RouletteWheel::surface(r) - RouletteWheel::kBallR; }

void rouletteBowl(Geo& g)
{
    // Mahogany outside, polished inside, with a brass track lip.
    g.turned({0, 0, 0}, {{0.0f, -0.09f}, {0.30f, -0.09f}, {0.34f, -0.075f}, {0.375f, -0.03f}, {0.405f, 0.03f}, {0.418f, 0.075f}, {0.422f, 0.098f}, {0.418f, 0.104f}, {0.404f, 0.106f}}, wood(), 96);
    g.turned({0, 0, 0}, {{0.404f, 0.106f}, {0.398f, 0.104f}, {0.3955f, 0.095f}, {0.3955f, bowlY(0.385f) + 0.004f}, {0.390f, bowlY(0.385f)}}, brass(), 96);
    std::vector<glm::vec2> cone;
    for (int i = 0; i <= 10; ++i) {
        const float r = 0.390f - (0.390f - RouletteWheel::kRotorR - 0.001f) * float(i) / 10.0f;
        cone.push_back({r, bowlY(r)});
    }
    g.turned({0, 0, 0}, cone, wood({1.25f, 0.95f, 0.75f}), 96);
    // Eight diamonds, turned lengthways and crossways by turns.
    for (int i = 0; i < RouletteWheel::kDeflectors; ++i) {
        const float a = RouletteWheel::deflectorAngle(i), r = RouletteWheel::kDeflectorR, y = bowlY(r);
        const glm::vec3 c{r * std::cos(a), y, r * std::sin(a)}, out = glm::normalize(glm::vec3(std::cos(a), 0.32f, std::sin(a))),
                        across{-std::sin(a), 0, std::cos(a)}, n = glm::normalize(glm::cross(across, out));
        const float l = i % 2 ? 0.021f : 0.009f, w = i % 2 ? 0.007f : 0.017f;
        const glm::vec3 up = n.y > 0 ? n : -n, top = c + up * 0.009f, p[4] = {c + out * l, c + across * w, c - out * l, c - across * w};
        for (int k = 0; k < 4; ++k) {
            glm::vec3 u = p[k], v = p[(k + 1) % 4];
            if (glm::dot(glm::cross(v - u, top - u), up) < 0) std::swap(u, v);
            const glm::vec3 fn = glm::normalize(glm::cross(v - u, top - u));
            const uint32_t q = g.put(u, fn, chrome(), {});
            g.put(v, fn, chrome(), {});
            g.put(top, fn, chrome(), {});
            g.addTriangle(q, q + 1, q + 2);
        }
    }
}

void rouletteRotor(Geo& g)
{
    // The printed ring and pocket floors.
    const Skin art = cloth(look().wheelRing);
    const float rs[] = {0.262f, 0.250f, 0.2365f, 0.2221f, 0.2219f, 0.200f, 0.178f};
    constexpr int seg = kPockets * 4;
    for (int k = 0; k + 1 < 7; ++k)
        for (int i = 0; i < seg; ++i) {
            auto P = [&](float r, int j) { const float a = float(j) / seg * kTau; return glm::vec3(r * std::cos(a), bowlY(r), r * std::sin(a)); };
            auto uv = [&](const glm::vec3& p) { return glm::vec2(0.5f + p.x / 0.56f, 0.5f + p.z / 0.56f); };
            const glm::vec3 a = P(rs[k], i), b = P(rs[k + 1], i), c = P(rs[k + 1], i + 1), d = P(rs[k], i + 1), n = glm::normalize(glm::cross(b - a, c - a));
            const uint32_t q = g.put(a, n, art, uv(a));
            g.put(b, n, art, uv(b));
            g.put(c, n, art, uv(c));
            g.put(d, n, art, uv(d));
            g.addTriangle(q, q + 1, q + 2);
            g.addTriangle(q, q + 2, q + 3);
        }
    for (int i = 0; i < kPockets; ++i) { // frets
        const size_t first = g.vertexCount();
        g.block({0.178f, 0.0f, -0.0009f}, {0.223f, RouletteWheel::kFretHeight, 0.0009f}, 0.0006f, brass());
        const float a = float(i) * kTau / kPockets;
        g.transformFrom(first, glm::mat3(std::cos(a), 0, std::sin(a), 0, 1, 0, -std::sin(a), 0, std::cos(a)), glm::vec3(0));
    }
    // The cone and the turret with its handles.
    g.turned({0, 0, 0}, {{0.178f, 0.0f}, {0.176f, 0.012f}, {0.12f, bowlY(0.12f)}, {0.060f, bowlY(0.06f)}, {0.040f, bowlY(0.05f) + 0.004f}}, wood({1.4f, 1.0f, 0.75f}), 76);
    const float y = bowlY(0.05f);
    g.turned({0, y, 0}, {{0.044f, 0.0f}, {0.046f, 0.006f}, {0.030f, 0.012f}, {0.016f, 0.030f}, {0.013f, 0.055f}, {0.020f, 0.066f}, {0.024f, 0.078f}, {0.018f, 0.090f}, {0.009f, 0.098f}, {0.011f, 0.110f}, {0.0f, 0.120f}}, brass(), 40);
    for (int i = 0; i < 4; ++i) {
        const float a = float(i) * kPi / 2;
        const glm::vec3 d{std::cos(a), 0, std::sin(a)};
        g.bar({d * 0.018f + glm::vec3(0, y + 0.075f, 0), d * 0.075f + glm::vec3(0, y + 0.070f, 0)}, 0.0042f, brass());
        g.ellipsoid(d * 0.079f + glm::vec3(0, y + 0.0695f, 0), glm::vec3(0.0095f), brass().color, Material::Metal);
    }
}

// A pedestal table: turned legs' weight in two deco plinths.
void plinth(Geo& g, float x, float half, float depth, float top)
{
    g.block({x - half, 0.0f, -depth}, {x + half, 0.10f, depth}, 0.012f, oldBrass());
    g.block({x - half + 0.03f, 0.10f, -depth + 0.03f}, {x + half - 0.03f, top - 0.08f, depth - 0.03f}, 0.02f, wood());
    for (int i = -2; i <= 2; ++i) // fluting
        for (float z : {-1.0f, 1.0f})
            g.rod({x + float(i) * (half - 0.03f) * 0.36f, 0.12f, z * (depth - 0.028f)}, 0.014f, top - 0.24f, oldBrass(), 12);
    g.block({x - half - 0.02f, top - 0.08f, -depth - 0.02f}, {x + half + 0.02f, top - 0.03f, depth + 0.02f}, 0.012f, wood());
}

void paddedRail(Geo& g, const std::vector<glm::vec3>& line, float r, bool closed) { g.bar(line, r, hide({0.75f, 0.5f, 0.45f}), 18, closed); }

void rouletteTable(Geo& g)
{
    const float y = layout::kRouletteFelt;
    const auto o = roundedOutline(layout::kRouletteSize * 0.5f, 0.12f);
    g.slab(o, y - 0.10f, y, cloth(look().baize), wood());
    std::vector<glm::vec3> rail;
    for (const glm::vec2& p : o) rail.push_back({p.x, y + 0.012f, p.y});
    paddedRail(g, rail, 0.034f, true);
    plinth(g, -0.80f, 0.34f, 0.40f, y - 0.05f);
    plinth(g, 0.75f, 0.34f, 0.40f, y - 0.05f);
}

void crapsTable(Geo& g)
{
    const float y = layout::kCrapsBed, L = TableDice::kHalfLength, W = TableDice::kHalfWidth, top = 1.0f;
    g.block({-L - 0.03f, y - 0.09f, -W - 0.03f}, {L + 0.03f, y, W + 0.03f}, 0.01f, cloth(look().baize));
    const auto in = roundedOutline({L, W}, 0.10f), out = roundedOutline({L + 0.075f, W + 0.13f}, 0.20f);
    // Walls: the outside in wood, the inside rubber pyramids over baize.
    float along = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        const glm::vec2 a = in[i], b = in[(i + 1) % in.size()], c = out[i], d = out[(i + 1) % in.size()];
        g.face({b.x, y, b.y}, {a.x, y, a.y}, {a.x, top, a.y}, {b.x, top, b.y}, cloth(look().baize, {0.55f, 0.75f, 0.75f}));
        g.face({c.x, y - 0.14f, c.y}, {d.x, y - 0.14f, d.y}, {d.x, top, d.y}, {c.x, top, c.y}, wood());
        g.face({a.x, top, a.y}, {c.x, top, c.y}, {d.x, top, d.y}, {b.x, top, b.y}, wood({0.8f, 0.8f, 0.8f}));
        const float l = glm::length(b - a);
        for (int row = 0; row < 3 && l > 0.02f; ++row)
            for (float s = 0.02f; s < l; s += 0.042f) {
                const glm::vec2 t = (b - a) / l, m = a + t * s, n{t.y, -t.x};
                const glm::vec3 tip{m.x + n.x * -0.012f, y + 0.055f + 0.05f * float(row), m.y - n.y * 0.012f};
                const glm::vec3 T{t.x * 0.019f, 0, t.y * 0.019f}, U{0, 0.022f, 0}, M{m.x, tip.y, m.y};
                const glm::vec3 q[4] = {M + T - U, M - T - U, M - T + U, M + T + U};
                for (int k = 0; k < 4; ++k) {
                    glm::vec3 u = q[k], v = q[(k + 1) % 4], fn = glm::normalize(glm::cross(v - u, tip - u));
                    if (glm::dot(fn, tip - M) < 0) { std::swap(u, v); fn = -fn; }
                    const Skin rubber = lacquer({0.05f, 0.20f, 0.18f});
                    const uint32_t f = g.put(u, fn, rubber, {});
                    g.put(v, fn, rubber, {});
                    g.put(tip, fn, rubber, {});
                    g.addTriangle(f, f + 1, f + 2);
                }
            }
        along += l;
    }
    std::vector<glm::vec3> rail;
    for (const glm::vec2& p : out) rail.push_back({p.x, top + 0.012f, p.y});
    paddedRail(g, rail, 0.036f, true);
    plinth(g, -1.15f, 0.36f, 0.42f, y - 0.05f);
    plinth(g, 1.15f, 0.36f, 0.42f, y - 0.05f);
}

void blackjackTable(Geo& g)
{
    // Flat toward the dealer, curved toward the players.
    const float y = layout::kBlackjackFelt, X = layout::kBlackjackSize.x * 0.5f, Z = layout::kBlackjackSize.y * 0.5f;
    std::vector<glm::vec2> o{{X, -Z}, {-X, -Z}};
    for (int i = 0; i <= 32; ++i) {
        const float a = kPi - float(i) / 32.0f * kPi;
        o.push_back({X * std::cos(a), -Z + 0.18f + (2 * Z - 0.18f) * std::pow(std::sin(a), 0.75f)});
    }
    g.slab(o, y - 0.08f, y, cloth(look().baize, {0.45f, 0.75f, 1.0f}), wood());
    std::vector<glm::vec3> rail;
    for (size_t i = 1; i <= o.size(); ++i) rail.push_back({o[i % o.size()].x, y + 0.008f, o[i % o.size()].y});
    paddedRail(g, rail, 0.034f, false);
    plinth(g, 0.0f, 0.42f, 0.24f, y - 0.03f);
    g.block({-0.36f, y - 0.002f, -Z + 0.03f}, {0.36f, y + 0.022f, -Z + 0.12f}, 0.005f, brass()); // the chip rack
    g.block({0.52f, y, -0.44f}, {0.66f, y + 0.10f, -0.16f}, 0.008f, lacquer({0.05f, 0.05f, 0.06f})); // the shoe
}

void slotCabinet(Geo& g)
{
    const glm::vec3 red{0.42f, 0.03f, 0.05f}, cream{0.90f, 0.82f, 0.62f};
    g.block({-0.25f, 0.0f, -0.25f}, {0.25f, 0.08f, 0.25f}, 0.008f, gunmetal());
    g.block({-0.24f, 0.08f, -0.24f}, {0.24f, 0.70f, 0.22f}, 0.02f, lacquer(red));
    for (int i = 0; i < 7; ++i) // chrome grille
        g.block({-0.18f + 0.055f * float(i), 0.14f, 0.21f}, {-0.155f + 0.055f * float(i), 0.62f, 0.232f}, 0.006f, chrome());
    g.block({-0.25f, 0.70f, -0.24f}, {0.25f, 0.76f, 0.25f}, 0.015f, chrome());
    // The head: a frame round the reel window.
    g.block({-0.24f, 0.76f, -0.24f}, {0.24f, 1.60f, -0.085f}, 0.02f, lacquer(red));
    g.block({-0.24f, 0.76f, -0.10f}, {-0.165f, 1.32f, 0.20f}, 0.012f, lacquer(cream));
    g.block({0.165f, 0.76f, -0.10f}, {0.24f, 1.32f, 0.20f}, 0.012f, lacquer(cream));
    g.block({-0.17f, 0.76f, -0.10f}, {0.17f, 0.985f, 0.20f}, 0.01f, lacquer(red));
    g.block({-0.17f, 1.175f, -0.10f}, {0.17f, 1.32f, 0.20f}, 0.01f, lacquer(red));
    g.bar({{-0.165f, 0.985f, 0.202f}, {0.165f, 0.985f, 0.202f}, {0.165f, 1.175f, 0.202f}, {-0.165f, 1.175f, 0.202f}}, 0.006f, chrome(), 10, true);
    g.block({-0.165f, 1.078f, 0.199f}, {0.165f, 1.080f, 0.201f}, 0.0005f, glow({0.9f, 0.1f, 0.05f}));
    // The lit glass with the pays, and the crest.
    g.block({-0.24f, 1.32f, -0.10f}, {0.24f, 1.60f, 0.19f}, 0.025f, chrome());
    g.picture({-0.21f, 1.335f, 0.1915f}, {0.21f, 1.335f, 0.1915f}, {0.21f, 1.585f, 0.1915f}, {-0.21f, 1.585f, 0.1915f}, {glm::vec3(1), Material::Sign, look().paytable}, kWhole);
    g.block({-0.15f, 0.80f, 0.19f}, {0.15f, 0.93f, 0.215f}, 0.008f, chrome());
    g.block({-0.17f, 0.70f, 0.20f}, {0.17f, 0.715f, 0.33f}, 0.006f, chrome()); // the coin tray
    g.block({-0.17f, 0.70f, 0.32f}, {0.17f, 0.76f, 0.33f}, 0.004f, chrome());
    g.rod({0.05f, 0.945f, 0.19f}, 0.012f, 0.03f, brass());
}
void slotLever(Geo& g)
{
    const size_t first = g.vertexCount();
    g.rod({0, 0, 0}, 0.034f, 0.03f, chrome(), 24);
    g.transformFrom(first, glm::mat3(0, -1, 0, 1, 0, 0, 0, 0, 1), {-0.012f, 0, 0});
    g.bar({{0.02f, 0, 0}, {0.035f, 0.05f, 0.005f}, {0.038f, 0.34f, 0.02f}}, 0.0075f, chrome(), 14);
    g.ellipsoid({0.038f, 0.36f, 0.021f}, glm::vec3(0.027f), {0.05f, 0.05f, 0.05f}, Material::Paint);
}
// A drum on the x axis; `reel` picks its strip. The front centre shows stop 0 at rest.
void slotReel(Geo& g, int reel)
{
    const Skin strip = cloth(look().reels, glm::vec3(1.0f));
    const float w = machine::kReelW * 0.5f, R = machine::kReelR;
    constexpr int per = 4;
    for (int s = 0; s < Slot::kStops; ++s)
        for (int k = 0; k < per; ++k) {
            const glm::vec4 uv = reelUv(reel, s);
            // Stop s sits s pitches further up and over the top, so pulling down brings the next one.
            auto P = [&](float t, float x) {
                const float a = (float(s) + t - 0.5f) * kTau / Slot::kStops;
                return glm::vec3(x, R * std::sin(a), R * std::cos(a));
            };
            const float t0 = float(k) / per, t1 = float(k + 1) / per;
            const glm::vec3 a = P(t0, -w), b = P(t0, w), c = P(t1, w), d = P(t1, -w);
            const float v0 = glm::mix(uv.w, uv.y, t0), v1 = glm::mix(uv.w, uv.y, t1);
            const uint32_t q = g.put(a, glm::normalize(glm::vec3(0, a.y, a.z)), strip, {uv.x, v0});
            g.put(b, glm::normalize(glm::vec3(0, b.y, b.z)), strip, {uv.z, v0});
            g.put(c, glm::normalize(glm::vec3(0, c.y, c.z)), strip, {uv.z, v1});
            g.put(d, glm::normalize(glm::vec3(0, d.y, d.z)), strip, {uv.x, v1});
            g.addTriangle(q, q + 1, q + 2);
            g.addTriangle(q, q + 2, q + 3);
        }
}

void pusherCabinet(Geo& g)
{
    const glm::vec3 teal{0.04f, 0.26f, 0.27f};
    const glm::vec3 b = machine::kPusherBed;
    g.block({-0.55f, 0.0f, -0.47f}, {0.55f, 0.72f, 0.47f}, 0.02f, lacquer(teal));
    g.block({-0.55f, 0.72f, -0.47f}, {0.55f, b.y - 0.02f, 0.30f}, 0.01f, lacquer(teal));
    g.block({-0.555f, 0.06f, 0.462f}, {0.555f, 0.12f, 0.476f}, 0.005f, chrome());
    g.block({-0.555f, 0.60f, 0.462f}, {0.555f, 0.66f, 0.476f}, 0.005f, chrome());
    // The bed, the gutters down each side and the pillars.
    const float w = CoinPusher::kHalfWidth;
    g.block({-w, b.y - 0.02f, -0.30f + b.z - 0.10f}, {w, b.y, b.z + CoinPusher::kEdge}, 0.002f, aluminium());
    for (float s : {-1.0f, 1.0f}) {
        const float x0 = std::min(s * w, s * 0.55f), x1 = std::max(s * w, s * 0.55f);
        g.block({x0, b.y - 0.02f, -0.47f}, {x1, 1.50f, b.z + CoinPusher::kGutterFrom}, 0.006f, lacquer({0.75f, 0.58f, 0.25f}));
        g.block({s > 0 ? 0.50f : -0.55f, 0.72f, 0.40f}, {s > 0 ? 0.55f : -0.50f, 1.55f, 0.47f}, 0.01f, chrome());
        g.block({x0, b.y - 0.10f, b.z}, {x1, b.y - 0.09f, 0.46f}, 0.002f, gunmetal());
    }
    g.block({-0.55f, 0.72f, 0.44f}, {0.55f, 0.90f, 0.475f}, 0.008f, chrome()); // the tray's front
    g.block({-0.50f, 0.72f, 0.30f}, {0.50f, 0.735f, 0.45f}, 0.003f, cloth(look().baize, {1.0f, 0.4f, 0.4f}));
    g.block({-w, b.y, -0.47f}, {w, 1.50f, b.z - 0.42f}, 0.004f, lacquer(art::kNavy));
    // The lit head.
    g.block({-0.55f, 1.50f, -0.47f}, {0.55f, 1.95f, 0.47f}, 0.03f, lacquer(teal));
    float aspect = 1;
    const glm::vec4 uv = signUv("poster", &aspect);
    (void)uv;
    g.bar({{-0.50f, 1.56f, 0.475f}, {0.50f, 1.56f, 0.475f}, {0.50f, 1.89f, 0.475f}, {-0.50f, 1.89f, 0.475f}}, 0.008f, chrome(), 10, true);
    g.block({-w, 1.485f, -0.1f}, {w, 1.50f, 0.36f}, 0.003f, glow({1.0f, 0.86f, 0.62f}));
}
void pusherShelf(Geo& g) // its front edge at z = 0 when it's in; the game adds the stroke
{
    const float w = CoinPusher::kHalfWidth - 0.001f;
    g.block({-w, 0.0005f, -0.30f}, {w, CoinPusher::kShelfTop, 0.0f}, 0.002f, chrome());
}
void pusherGlass(Geo& g)
{
    const Skin s{{0.8f, 0.9f, 0.9f}, Material::Glass};
    const float y0 = machine::kPusherBed.y - 0.02f;
    g.face({-0.50f, y0, 0.45f}, {0.50f, y0, 0.45f}, {0.50f, 1.50f, 0.45f}, {-0.50f, 1.50f, 0.45f}, s);
}

void barCounter(Geo& g) // 4.8 m, the drinkers' side +z
{
    g.block({-2.4f, 0.0f, -0.30f}, {2.4f, 0.10f, 0.22f}, 0.01f, oldBrass());
    g.block({-2.4f, 0.10f, -0.32f}, {2.4f, 1.02f, 0.26f}, 0.012f, cloth(look().panelling, {0.9f, 0.8f, 0.75f}));
    for (int i = 0; i <= 24; ++i)
        g.rod({-2.34f + 0.195f * float(i), 0.12f, 0.255f}, 0.022f, 0.86f, i % 4 ? lacquer({0.04f, 0.20f, 0.22f}) : brass(), 16);
    g.block({-2.46f, 1.02f, -0.38f}, {2.46f, 1.08f, 0.40f}, 0.022f, cloth(look().marble, {0.35f, 0.38f, 0.40f}));
    g.block({-2.4f, 0.985f, 0.262f}, {2.4f, 1.005f, 0.30f}, 0.004f, brass());
    g.bar({{-2.35f, 0.20f, 0.40f}, {2.35f, 0.20f, 0.40f}}, 0.022f, brass(), 16);
    for (int i = -2; i <= 2; ++i) g.bar({{float(i) * 1.1f, 0.20f, 0.40f}, {float(i) * 1.1f, 0.14f, 0.26f}}, 0.014f, brass());
}
void barStool(Geo& g)
{
    g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.20f, 0.0f}, {0.21f, 0.012f}, {0.16f, 0.030f}, {0.05f, 0.045f}, {0.026f, 0.08f}, {0.024f, 0.62f}, {0.06f, 0.66f}, {0.17f, 0.68f}}, chrome(), 36);
    std::vector<glm::vec3> ring;
    for (int i = 0; i < 32; ++i) ring.push_back({0.17f * std::cos(float(i) * kTau / 32), 0.27f, 0.17f * std::sin(float(i) * kTau / 32)});
    g.bar(ring, 0.010f, chrome(), 10, true);
    for (int i = 0; i < 4; ++i) g.bar({{0, 0.27f, 0}, {0.17f * std::cos(float(i) * kPi / 2), 0.27f, 0.17f * std::sin(float(i) * kPi / 2)}}, 0.007f, chrome());
    g.turned({0, 0.68f, 0}, {{0.17f, 0.0f}, {0.185f, 0.012f}, {0.190f, 0.035f}, {0.183f, 0.060f}, {0.15f, 0.075f}, {0.0f, 0.082f}}, hide({1.1f, 0.35f, 0.32f}), 40);
    std::vector<glm::vec3> trim;
    for (int i = 0; i < 40; ++i) trim.push_back({0.186f * std::cos(float(i) * kTau / 40), 0.688f, 0.186f * std::sin(float(i) * kTau / 40)});
    g.bar(trim, 0.008f, brass(), 10, true);
}
void casinoChair(Geo& g) // faces +z
{
    const Skin red = hide({1.1f, 0.35f, 0.32f});
    for (float x : {-0.20f, 0.20f}) {
        g.bar({{x, 0.0f, 0.22f}, {x * 0.95f, 0.42f, 0.20f}}, 0.018f, wood(), 12);
        g.bar({{x * 1.05f, 0.0f, -0.27f}, {x, 0.42f, -0.20f}, {x * 0.98f, 0.70f, -0.23f}, {x * 0.9f, 0.96f, -0.30f}}, 0.018f, wood(), 12);
        g.bar({{x * 1.2f, 0.42f, 0.14f}, {x * 1.25f, 0.66f, 0.12f}, {x * 1.25f, 0.69f, 0.0f}, {x * 1.1f, 0.68f, -0.22f}}, 0.016f, wood(), 12);
    }
    g.block({-0.23f, 0.38f, -0.23f}, {0.23f, 0.43f, 0.24f}, 0.012f, wood());
    g.cushion({0, 0.445f, 0.0f}, {0.225f, 0.045f, 0.225f}, red, 6.0f);
    const size_t first = g.vertexCount();
    g.cushion({0, 0, 0}, {0.20f, 0.17f, 0.035f}, red, 6.0f);
    const float a = 0.17f;
    g.transformFrom(first, glm::mat3(1, 0, 0, 0, std::cos(a), -std::sin(a), 0, std::sin(a), std::cos(a)), {0, 0.76f, -0.245f});
}

void chandelier(Geo& g) // hangs from the origin
{
    g.turned({0, -0.05f, 0}, {{0.0f, 0.0f}, {0.03f, 0.0f}, {0.075f, 0.03f}, {0.08f, 0.05f}}, brass(), 32);
    g.rod({0, -0.55f, 0}, 0.011f, 0.52f, brass(), 14);
    g.turned({0, -1.05f, 0}, {{0.0f, 0.0f}, {0.02f, 0.01f}, {0.055f, 0.06f}, {0.03f, 0.13f}, {0.07f, 0.22f}, {0.05f, 0.33f}, {0.02f, 0.40f}, {0.035f, 0.47f}, {0.012f, 0.52f}}, brass(), 32);
    const Skin crystal{{0.95f, 0.98f, 1.0f}, Material::Gem};
    auto drop = [&](const glm::vec3& top, float len, float r) {
        const glm::vec3 mid = top - glm::vec3(0, len * 0.68f, 0), end = top - glm::vec3(0, len, 0);
        for (int k = 0; k < 6; ++k) {
            const float a = float(k) * kTau / 6, b = float(k + 1) * kTau / 6;
            const glm::vec3 p = mid + r * glm::vec3(std::cos(a), 0, std::sin(a)), q = mid + r * glm::vec3(std::cos(b), 0, std::sin(b));
            for (int e = 0; e < 2; ++e) {
                const glm::vec3 A = e ? p : q, B = e ? q : p, C = e ? top : end;
                glm::vec3 n = glm::normalize(glm::cross(B - A, C - A));
                const bool flip = glm::dot(n, (A + B) * 0.5f - mid) < 0;
                const uint32_t i = g.put(A, flip ? -n : n, crystal, {0.01f, 0});
                g.put(B, flip ? -n : n, crystal, {0.01f, 0});
                g.put(C, flip ? -n : n, crystal, {0.01f, 0});
                flip ? g.addTriangle(i, i + 2, i + 1) : g.addTriangle(i, i + 1, i + 2);
            }
        }
    };
    const struct { float r, y; int arms; } tiers[] = {{0.56f, -0.72f, 12}, {0.33f, -0.46f, 8}};
    for (const auto& t : tiers) {
        std::vector<glm::vec3> ring;
        for (int i = 0; i < 48; ++i) ring.push_back({t.r * std::cos(float(i) * kTau / 48), t.y, t.r * std::sin(float(i) * kTau / 48)});
        g.bar(ring, 0.010f, brass(), 10, true);
        for (int i = 0; i < t.arms; ++i) {
            const float a = float(i) * kTau / float(t.arms);
            const glm::vec3 d{std::cos(a), 0, std::sin(a)}, at = d * t.r + glm::vec3(0, t.y, 0);
            g.bar({glm::vec3(0, t.y - 0.12f, 0) + d * 0.03f, glm::vec3(0, t.y - 0.16f, 0) + d * t.r * 0.45f, glm::vec3(0, t.y - 0.10f, 0) + d * t.r * 0.8f, at}, 0.007f, brass(), 8);
            g.turned(at, {{0.0f, 0.004f}, {0.030f, 0.012f}, {0.034f, 0.022f}, {0.010f, 0.022f}}, brass(), 18);
            g.rod(at + glm::vec3(0, 0.02f, 0), 0.009f, 0.055f, lacquer({0.95f, 0.92f, 0.82f}), 12);
            g.turned(at + glm::vec3(0, 0.075f, 0), {{0.0f, 0.0f}, {0.011f, 0.012f}, {0.013f, 0.026f}, {0.007f, 0.046f}, {0.0f, 0.060f}}, glow({1.0f, 0.78f, 0.48f}), 12);
        }
        for (int i = 0; i < 48; ++i) {
            const float a = (float(i) + 0.5f) * kTau / 48;
            drop({t.r * std::cos(a), t.y - 0.008f, t.r * std::sin(a)}, i % 2 ? 0.10f : 0.15f, 0.012f);
        }
        for (int i = 0; i < t.arms; ++i) // swags of beads between the rings
            for (int k = 1; k < 7; ++k) {
                const float u = float(k) / 7.0f, a = (float(i) + u) * kTau / float(t.arms), y = t.y - 0.02f - 0.11f * 4.0f * u * (1 - u);
                drop({t.r * 0.97f * std::cos(a), y, t.r * 0.97f * std::sin(a)}, 0.022f, 0.008f);
            }
    }
    drop({0, -1.045f, 0}, 0.09f, 0.03f);
}

void clinometerFace(Geo& g)
{
    std::vector<glm::vec2> rim;
    size_t first = g.vertexCount();
    g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.23f, 0.0f}, {0.232f, 0.03f}, {0.222f, 0.055f}, {0.208f, 0.052f}, {0.206f, 0.032f}}, brass(), 64);
    g.disc({0, 0.030f, 0}, 0.207f, cloth(look().clinometer), 64, {0.5f, 0.5f}, 0.5f);
    g.transformFrom(first, glm::mat3(1, 0, 0, 0, 0, 1, 0, -1, 0), glm::vec3(0)); // upright, facing +z
}
void clinometerNeedle(Geo& g) // hangs down from the pivot
{
    g.block({-0.0025f, -0.175f, 0.0f}, {0.0025f, 0.03f, 0.002f}, 0.0005f, lacquer({0.05f, 0.05f, 0.05f}));
    g.block({-0.010f, -0.160f, 0.0f}, {0.010f, -0.130f, 0.004f}, 0.002f, brass());
    g.ellipsoid({0, 0, 0.002f}, {0.012f, 0.012f, 0.005f}, brass().color, Material::Metal);
}
void whiskyGlass(Geo& g)
{
    const Skin s{{0.9f, 0.95f, 0.95f}, Material::Glass};
    g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.032f, 0.0f}, {0.036f, 0.012f}, {0.040f, 0.085f}, {0.0385f, 0.086f}, {0.034f, 0.014f}, {0.0f, 0.012f}}, s, 24);
    g.turned({0, 0.0125f, 0}, {{0.033f, 0.0f}, {0.0355f, 0.026f}, {0.0f, 0.026f}}, lacquer({0.55f, 0.24f, 0.05f}), 24, true);
}
void bottle(Geo& g, int kind)
{
    const glm::vec3 glass[] = {{0.05f, 0.16f, 0.07f}, {0.35f, 0.15f, 0.04f}, {0.65f, 0.72f, 0.70f}};
    const float r = kind == 2 ? 0.042f : 0.037f, h = kind == 1 ? 0.17f : 0.20f;
    const Skin s = lacquer(glass[kind]);
    g.turned({0, 0, 0}, {{0.0f, 0.0f}, {r, 0.0f}, {r, h}, {r * 0.8f, h + 0.025f}, {0.014f, h + 0.05f}, {0.013f, h + 0.10f}, {0.016f, h + 0.105f}, {0.0f, h + 0.115f}}, s, 22);
    g.turned({0, h * 0.25f, 0}, {{r + 0.0006f, 0.0f}, {r + 0.0006f, h * 0.45f}}, lacquer(kind == 0 ? glm::vec3(0.9f, 0.85f, 0.7f) : kind == 1 ? glm::vec3(0.75f, 0.1f, 0.1f) : glm::vec3(0.1f, 0.2f, 0.5f)), 22);
    g.turned({0, h + 0.085f, 0}, {{0.0145f, 0.0f}, {0.0170f, 0.022f}, {0.0f, 0.032f}}, brass(), 16);
}
void ballastValve(Geo& g) // the handwheel; turns about z, origin at its hub
{
    std::vector<glm::vec3> ring;
    for (int i = 0; i < 48; ++i) ring.push_back({0.21f * std::cos(float(i) * kTau / 48), 0.21f * std::sin(float(i) * kTau / 48), 0.0f});
    const Skin red = lacquer({0.60f, 0.05f, 0.04f});
    g.bar(ring, 0.017f, red, 14, true);
    for (int i = 0; i < 5; ++i) g.bar({{0, 0, 0}, {0.21f * std::cos(float(i) * kTau / 5), 0.21f * std::sin(float(i) * kTau / 5), 0}}, 0.011f, red);
    g.ellipsoid({0, 0, 0}, {0.04f, 0.04f, 0.03f}, brass().color, Material::Metal);
}
void ballastPanel(Geo& g) // 1.2 x 1.75 x 0.4
{
    g.block({-0.60f, 0.0f, -0.20f}, {0.60f, 1.75f, 0.12f}, 0.02f, cloth(look().steel, {0.70f, 0.82f, 0.74f}));
    const Skin sign{glm::vec3(1), Material::Sign, look().signs};
    g.picture({-0.52f, 1.52f, 0.122f}, {0.52f, 1.52f, 0.122f}, {0.52f, 1.70f, 0.122f}, {-0.52f, 1.70f, 0.122f}, cloth(look().signs), signUv("ballast"));
    g.picture({-0.50f, 1.02f, 0.122f}, {0.50f, 1.02f, 0.122f}, {0.50f, 1.215f, 0.122f}, {-0.50f, 1.215f, 0.122f}, sign, signUv("gauge"));
    for (int i = 0; i < 3; ++i) {
        const size_t first = g.vertexCount();
        g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.03f, 0.0f}, {0.03f, 0.02f}, {0.022f, 0.032f}, {0.0f, 0.036f}}, i == 1 ? lacquer({0.5f, 0.04f, 0.04f}) : lacquer({0.04f, 0.35f, 0.10f}), 20);
        g.transformFrom(first, glm::mat3(1, 0, 0, 0, 0, 1, 0, -1, 0), {-0.2f + 0.2f * float(i), 0.82f, 0.12f});
    }
    for (float x : {-0.55f, 0.55f})
        for (float y : {0.06f, 0.6f, 1.15f, 1.69f}) g.ellipsoid({x, y, 0.12f}, glm::vec3(0.012f), gunmetal().color, Material::Metal);
}
void watertightDoor(Geo& g) // opening 0.80 x 1.85 over a 0.12 sill
{
    const Skin paint = cloth(look().steel, {0.88f, 0.86f, 0.78f});
    g.block({-0.40f, 0.12f, -0.03f}, {0.40f, 1.97f, 0.03f}, 0.02f, paint);
    g.block({-0.50f, 0.0f, -0.05f}, {-0.40f, 2.07f, 0.04f}, 0.015f, paint);
    g.block({0.40f, 0.0f, -0.05f}, {0.50f, 2.07f, 0.04f}, 0.015f, paint);
    g.block({-0.50f, 1.97f, -0.05f}, {0.50f, 2.07f, 0.04f}, 0.015f, paint);
    g.block({-0.50f, 0.0f, -0.05f}, {0.50f, 0.12f, 0.04f}, 0.015f, paint);
    for (float y : {0.35f, 1.05f, 1.75f})
        for (float x : {-1.0f, 1.0f}) g.bar({{x * 0.44f, y, 0.05f}, {x * 0.32f, y + 0.03f, 0.06f}}, 0.012f, gunmetal());
    std::vector<glm::vec3> ring;
    for (int i = 0; i < 40; ++i) ring.push_back({0.17f * std::cos(float(i) * kTau / 40), 1.05f + 0.17f * std::sin(float(i) * kTau / 40), 0.09f});
    g.bar(ring, 0.012f, oldBrass(), 12, true);
    for (int i = 0; i < 3; ++i) g.bar({{0, 1.05f, 0.09f}, {0.17f * std::cos(float(i) * kTau / 3), 1.05f + 0.17f * std::sin(float(i) * kTau / 3), 0.09f}}, 0.009f, oldBrass());
    g.bar({{0, 1.05f, 0.02f}, {0, 1.05f, 0.095f}}, 0.022f, oldBrass());
}
} // namespace

void Kit::load(redline::TextureLibrary& lib)
{
    const std::string path = redline::assetPath("deck/models/fathom_kit.gltf");
    if (!redline::fileExists(path))
        return;
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    if (!redline::loadGltfParts(path, lib, names, parts, {}, &error)) {
        redline::log::warn("Casino props: " + error + " (using plainer shapes)");
        return;
    }
    for (size_t i = 0; i < names.size(); ++i) {
        m_data[names[i]] = std::move(parts[i]);
        m_fromFile[names[i]] = true;
    }
}

void Kit::upload()
{
    auto stand = [&](const std::string& name, auto&& build) {
        if (m_data.contains(name))
            return;
        Geo g;
        build(g);
        m_data[name] = std::move(g.data());
    };
    stand("roulette_bowl", rouletteBowl);
    stand("roulette_rotor", rouletteRotor);
    stand("roulette_table", rouletteTable);
    stand("craps_table", crapsTable);
    stand("blackjack_table", blackjackTable);
    stand("slot_cabinet", slotCabinet);
    stand("slot_lever", slotLever);
    for (int r = 0; r < 3; ++r) // always ours: the strips are the game's rules
        stand("reel_" + std::to_string(r), [r](Geo& g) { slotReel(g, r); });
    stand("pusher_cabinet", pusherCabinet);
    stand("pusher_shelf", pusherShelf);
    stand("pusher_glass", pusherGlass);
    stand("bar_counter", barCounter);
    stand("bar_stool", barStool);
    stand("casino_chair", casinoChair);
    stand("chandelier", chandelier);
    stand("clinometer_face", clinometerFace);
    stand("clinometer_needle", clinometerNeedle);
    stand("whisky_glass", whiskyGlass);
    for (int b = 0; b < 3; ++b)
        stand(std::string("bottle_") + char('a' + b), [b](Geo& g) { bottle(g, b); });
    stand("ballast_valve", ballastValve);
    stand("ballast_panel", ballastPanel);
    stand("watertight_door", watertightDoor);
    for (const auto& [name, d] : m_data)
        m_mesh[name] = std::make_unique<redline::Mesh>(d);
}

const redline::Mesh* Kit::mesh(const std::string& name) const
{
    const auto it = m_mesh.find(name);
    return it == m_mesh.end() ? nullptr : it->second.get();
}
const redline::MeshData& Kit::data(const std::string& name) const
{
    static const redline::MeshData none;
    const auto it = m_data.find(name);
    return it == m_data.end() ? none : it->second;
}

} // namespace deck
