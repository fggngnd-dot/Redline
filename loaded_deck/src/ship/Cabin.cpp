#include "Cabin.h"

#include "../Geo.h"
#include "../Look.h"

#include <algorithm>

namespace deck {
using namespace finish;
using namespace cabin;
using redline::Material;

namespace {
constexpr glm::vec3 kWarm{1.0f, 0.72f, 0.42f};
constexpr glm::vec3 kDeskLamp{-9.75f, 1.13f, -26.45f};
constexpr float kFlex = 0.52f; // the lamp over the table, below its hook

// A wall seen from inside: from its left end as you face it, u right, v up, d into the room.
struct Face {
    glm::vec3 o, t, n;
    float w;
    glm::vec3 at(float u, float v, float d = 0.0f) const { return o + t * u + glm::vec3(0, v, 0) + n * d; }
};
const Face kFore{{kLo.x, 0, kLo.z}, {1, 0, 0}, {0, 0, 1}, kHi.x - kLo.x}, kAft{{kHi.x, 0, kHi.z}, {-1, 0, 0}, {0, 0, -1}, kHi.x - kLo.x},
    kPort{{kLo.x, 0, kHi.z}, {0, 0, -1}, {1, 0, 0}, kHi.z - kLo.z}, kStarboard{{kHi.x, 0, kLo.z}, {0, 0, 1}, {-1, 0, 0}, kHi.z - kLo.z};

void panel(Geo& g, const Face& f, float u0, float u1, float v0, float v1, float d, const Skin& s) { g.face(f.at(u0, v0, d), f.at(u1, v0, d), f.at(u1, v1, d), f.at(u0, v1, d), s); }
// A board standing d0..d1 off the wall.
void board(Geo& g, const Face& f, float u0, float u1, float v0, float v1, float d0, float d1, const Skin& s, float bevel = 0.004f)
{
    const glm::vec3 a = f.at(u0, v0, d0), b = f.at(u1, v1, d1);
    g.block(glm::min(a, b), glm::max(a, b), bevel, s);
}
void sign(Geo& g, const Face& f, const char* name, float u, float v, float wide, float d)
{
    float aspect = 1.0f;
    const glm::vec4 uv = signUv(name, &aspect);
    const float w = wide * 0.5f, h = w / aspect;
    g.picture(f.at(u - w, v - h, d), f.at(u + w, v - h, d), f.at(u + w, v + h, d), f.at(u - w, v + h, d), cloth(look().signs), uv);
}
// Something turned on a lathe and hung on a wall, its base against it.
void onWall(Geo& g, const Face& f, float u, float v, float d, const std::vector<glm::vec2>& profile, const Skin& s, int segments = 40)
{
    Geo raw;
    raw.turned({0, 0, 0}, profile, s, segments);
    const glm::mat3 r(f.t, f.n, glm::cross(f.t, f.n));
    g.append(raw.data(), r, f.at(u, v, d));
}
void dial(Geo& g, const Face& f, float u, float v, float d, float r, float hand)
{
    const Skin white{{0.80f, 0.77f, 0.68f}, Material::Plain, -1}, ink{{0.03f, 0.03f, 0.03f}, Material::Plain, -1};
    onWall(g, f, u, v, d, {{r * 1.22f, 0.0f}, {r * 1.25f, 0.02f}, {r * 1.12f, 0.045f}, {r * 1.0f, 0.045f}, {r * 1.0f, 0.022f}}, brass());
    onWall(g, f, u, v, d, {{r * 1.02f, 0.020f}, {0.0f, 0.021f}}, white);
    auto mark = [&](float a, float r0, float r1, float w) {
        const glm::vec2 c{std::sin(a), std::cos(a)}, p{c.y, -c.x};
        auto P = [&](float rr, float s) { return f.at(u + c.x * rr + p.x * s * w, v + c.y * rr + p.y * s * w, d + 0.024f); };
        g.face(P(r0, -1), P(r0, 1), P(r1, 1), P(r1, -1), ink);
    };
    for (int k = 0; k < 12; ++k)
        mark(kTau * float(k) / 12.0f, r * 0.78f, r * 0.93f, k % 3 ? r * 0.012f : r * 0.026f);
    mark(hand, -r * 0.15f, r * 0.80f, r * 0.018f);
    mark(hand * 12.0f + 1.0f, -r * 0.12f, r * 0.55f, r * 0.030f);
}
void book(Geo& g, const Face& f, float& u, float v, float d, Rng& rng)
{
    static const glm::vec3 cover[] = {{0.20f, 0.05f, 0.05f}, {0.05f, 0.09f, 0.18f}, {0.06f, 0.13f, 0.09f}, {0.24f, 0.17f, 0.08f}, {0.08f, 0.07f, 0.07f}, {0.34f, 0.29f, 0.20f}};
    const float w = rng.range(0.018f, 0.046f), h = rng.range(0.19f, 0.27f), in = rng.range(0.13f, 0.17f);
    const Skin s = cloth(look().leather, cover[rng.below(6)] * 2.4f);
    board(g, f, u, u + w, v, v + h, d, d + in, s, 0.003f);
    for (float at : {0.16f, 0.82f})
        board(g, f, u + 0.001f, u + w - 0.001f, v + h * at, v + h * at + 0.004f, d + in - 0.002f, d + in + 0.0012f, brass(), 0.0005f);
    u += w + 0.0015f;
}
} // namespace

Cabin::Cabin(const Kit& kit) : m_kit(kit)
{
    const Look& l = look();
    const Skin wood = cloth(l.darkWood, {1.25f, 1.05f, 0.90f}), dark = cloth(l.darkWood), deep = cloth(l.darkWood, {0.70f, 0.60f, 0.55f}), cream = cloth(l.plaster, {0.74f, 0.70f, 0.60f}),
               navy = cloth(l.wool, {0.035f, 0.055f, 0.11f}), oxblood = cloth(l.leather, {0.55f, 0.16f, 0.13f}), black{{0.012f, 0.014f, 0.018f}, Material::Gem, -1};
    const glm::vec3 mid = (kLo + kHi) * 0.5f;
    Geo g;
    g.face({kLo.x, 0, kHi.z}, {kHi.x, 0, kHi.z}, {kHi.x, 0, kLo.z}, {kLo.x, 0, kLo.z}, cloth(l.parquet, {0.75f, 0.66f, 0.55f}));
    g.face({kHi.x, kHi.y, kHi.z}, {kLo.x, kHi.y, kHi.z}, {kLo.x, kHi.y, kLo.z}, {kHi.x, kHi.y, kLo.z}, cream);
    g.block(kLo - glm::vec3(0.06f), kHi + glm::vec3(0.06f), 0.0f, dark); // its outside, or the moon comes through
    // The rug: navy, bound in gold, under the table.
    g.slab([&] {
        auto o = roundedOutline({1.95f, 1.80f}, 0.10f);
        for (glm::vec2& p : o)
            p += glm::vec2(kTable.x, kTable.z);
        return o;
    }(), 0.0f, 0.012f, cloth(l.carpet), brass());
    for (const Face& f : {kFore, kAft, kPort, kStarboard}) { // raised panels between stiles, a dado, a cornice
        panel(g, f, 0, f.w, 0, kHi.y, 0, wood);
        board(g, f, 0, f.w, 0.0f, 0.14f, 0, 0.025f, dark);
        board(g, f, 0, f.w, 0.92f, 0.975f, 0, 0.035f, dark);
        board(g, f, 0, f.w, 0.975f, 0.985f, 0, 0.022f, brass(), 0.002f);
        board(g, f, 0, f.w, kHi.y - 0.10f, kHi.y, 0, 0.07f, dark, 0.012f);
        const int n = int(std::lround(f.w / 0.72f));
        for (int k = 0; k <= n; ++k) {
            const float u = f.w * float(k) / float(n);
            board(g, f, std::max(0.0f, u - 0.04f), std::min(f.w, u + 0.04f), 0.14f, kHi.y - 0.10f, 0, 0.016f, wood);
        }
        for (int k = 0; k < n; ++k) {
            const float u0 = f.w * float(k) / float(n) + 0.10f, u1 = f.w * float(k + 1) / float(n) - 0.10f;
            board(g, f, u0, u1, 0.24f, 0.82f, 0, 0.012f, wood, 0.010f);
            board(g, f, u0, u1, 1.08f, kHi.y - 0.20f, 0, 0.012f, wood, 0.010f);
        }
    }
    for (float x = kLo.x + 0.9f; x < kHi.x; x += 1.15f) // deck beams, boxed in
        g.block({x - 0.07f, kHi.y - 0.09f, kLo.z}, {x + 0.07f, kHi.y, kHi.z}, 0.010f, cream);
    m_room = std::make_unique<redline::Mesh>(g.data());

    Geo t, lit, glass;
    // The table: baize let into mahogany, a brass-shod pedestal bolted to the deck.
    t.turned(kTable, {{0.36f, 0.0f}, {0.38f, 0.03f}, {0.30f, 0.07f}, {0.10f, 0.12f}, {0.075f, 0.30f}, {0.11f, 0.42f}, {0.075f, 0.54f}, {0.12f, 0.66f}, {0.40f, 0.70f}, {kTableR - 0.05f, 0.705f}}, dark, 56);
    t.turned(kTable, {{kTableR - 0.05f, 0.705f}, {kTableR, 0.715f}, {kTableR + 0.012f, 0.740f}, {kTableR, 0.768f}, {kTableR - 0.03f, 0.776f}, {kTableR - 0.065f, 0.772f}, {kTableR - 0.072f, 0.760f}}, deep, 72);
    t.disc(kTable + glm::vec3(0, kFelt - 0.0005f, 0), kTableR - 0.07f, cloth(l.baize), 72);
    for (int k = 0; k < 6; ++k)
        t.ellipsoid(kTable + glm::vec3(0.345f * std::cos(kTau * float(k) / 6.0f), 0.045f, 0.345f * std::sin(kTau * float(k) / 6.0f)), glm::vec3(0.014f), {0.88f, 0.68f, 0.36f}, Material::Metal, 10, 6);

    // The desk, forward, under the chart. A fiddle rail round it for weather like this.
    const float dz = kLo.z;
    t.block({-10.55f, 0.72f, dz + 0.04f}, {-8.75f, 0.765f, dz + 0.80f}, 0.008f, deep);
    t.block({-10.35f, 0.766f, dz + 0.30f}, {-8.95f, 0.769f, dz + 0.76f}, 0.001f, oxblood);
    for (float x : {-10.52f, -9.22f}) {
        t.block({x, 0.0f, dz + 0.08f}, {x + 0.44f, 0.72f, dz + 0.74f}, 0.008f, dark);
        for (int k = 0; k < 3; ++k) {
            t.block({x + 0.03f, 0.08f + 0.215f * float(k), dz + 0.735f}, {x + 0.41f, 0.275f + 0.215f * float(k), dz + 0.752f}, 0.006f, deep);
            t.ellipsoid({x + 0.22f, 0.178f + 0.215f * float(k), dz + 0.765f}, glm::vec3(0.014f), {0.88f, 0.68f, 0.36f}, Material::Metal, 12, 8);
        }
    }
    t.bar({{-10.54f, 0.80f, dz + 0.78f}, {-10.54f, 0.80f, dz + 0.06f}}, 0.006f, brass(), 8);
    t.bar({{-8.76f, 0.80f, dz + 0.78f}, {-8.76f, 0.80f, dz + 0.06f}}, 0.006f, brass(), 8);
    for (float x : {-10.54f, -8.76f})
        for (float z : {0.08f, 0.42f, 0.76f})
            t.rod({x, 0.765f, dz + z}, 0.004f, 0.035f, brass(), 8);
    // Its lamp: brass, with a green shade.
    t.turned({kDeskLamp.x, 0.765f, kDeskLamp.z}, {{0.0f, 0.0f}, {0.085f, 0.0f}, {0.085f, 0.012f}, {0.030f, 0.028f}, {0.010f, 0.045f}, {0.010f, 0.34f}}, brass(), 28);
    t.turned({kDeskLamp.x, 1.06f, kDeskLamp.z}, {{0.135f, 0.0f}, {0.128f, 0.045f}, {0.085f, 0.092f}, {0.020f, 0.112f}}, {{0.02f, 0.20f, 0.10f}, Material::Gem, -1}, 32);
    lit.disc({kDeskLamp.x, 1.075f, kDeskLamp.z}, 0.120f, glow({2.6f, 2.0f, 1.1f}), 28, {0, 0}, 0.0f, true);
    // The log, open, and a pen; the cap where he puts it.
    for (float s : {-1.0f, 1.0f})
        t.block({-9.30f + (s < 0 ? -0.21f : 0.004f), 0.770f, dz + 0.36f}, {-9.30f + (s < 0 ? -0.004f : 0.21f), 0.790f, dz + 0.66f}, 0.006f, {{0.74f, 0.70f, 0.58f}, Material::Plain, -1});
    for (int k = 0; k < 13; ++k)
        for (float s : {-1.0f, 1.0f})
            t.block({-9.30f + (s < 0 ? -0.19f : 0.025f), 0.7905f, dz + 0.39f + 0.019f * float(k)}, {-9.30f + (s < 0 ? -0.025f - 0.03f * float(k % 3) : 0.12f + 0.03f * float(k % 4)), 0.7908f, dz + 0.392f + 0.019f * float(k)}, 0.0001f,
                    {{0.06f, 0.07f, 0.16f}, Material::Plain, -1});
    t.bar({{-9.02f, 0.777f, dz + 0.40f}, {-8.98f, 0.777f, dz + 0.55f}}, 0.0045f, black, 8);
    t.turned({-10.12f, 0.769f, dz + 0.50f}, {{0.100f, 0.0f}, {0.102f, 0.045f}, {0.135f, 0.075f}, {0.130f, 0.092f}, {0.0f, 0.104f}}, {{0.70f, 0.70f, 0.67f}, Material::Plain, l.wool}, 36);
    t.turned({-10.12f, 0.769f, dz + 0.50f}, {{0.1035f, 0.012f}, {0.1035f, 0.040f}}, brass(), 36);

    // The chart, over the desk; brass picture lamp.
    board(t, kFore, 0.42f, 2.08f, 1.06f, 2.10f, 0.012f, 0.035f, deep, 0.006f);
    sign(t, kFore, "chart", 1.25f, 1.58f, 1.56f, 0.038f);
    t.bar({kFore.at(1.25f, 2.14f, 0.02f), kFore.at(1.25f, 2.20f, 0.12f), kFore.at(1.25f, 2.17f, 0.18f)}, 0.007f, brass(), 8);
    t.bar({kFore.at(0.95f, 2.17f, 0.18f), kFore.at(1.55f, 2.17f, 0.18f)}, 0.022f, brass(), 14);
    lit.bar({kFore.at(1.00f, 2.150f, 0.178f), kFore.at(1.50f, 2.150f, 0.178f)}, 0.010f, glow({2.4f, 1.7f, 0.9f}), 8);

    // The chronometer: brass in its gimbals, in a glazed box on the sideboard, with the drink beside it.
    const float sx = -6.35f;
    t.block({sx - 0.95f, 0.0f, dz + 0.05f}, {sx + 0.95f, 0.86f, dz + 0.52f}, 0.010f, dark);
    t.block({sx - 0.99f, 0.86f, dz + 0.03f}, {sx + 0.99f, 0.895f, dz + 0.56f}, 0.008f, deep);
    for (int k = 0; k < 4; ++k) {
        t.block({sx - 0.92f + 0.465f * float(k), 0.08f, dz + 0.518f}, {sx - 0.475f + 0.465f * float(k), 0.80f, dz + 0.532f}, 0.010f, deep);
        t.ellipsoid({sx - 0.53f + 0.465f * float(k) - (k % 2 ? 0.34f : 0.0f), 0.46f, dz + 0.545f}, glm::vec3(0.013f), {0.88f, 0.68f, 0.36f}, Material::Metal, 12, 8);
    }
    const glm::vec3 box{sx + 0.45f, 0.895f, dz + 0.28f};
    for (float s : {-1.0f, 1.0f}) {
        t.block({box.x - 0.115f, box.y, box.z + s * 0.108f - 0.007f}, {box.x + 0.115f, box.y + 0.15f, box.z + s * 0.108f + 0.007f}, 0.003f, deep);
        t.block({box.x + s * 0.108f - 0.007f, box.y, box.z - 0.108f}, {box.x + s * 0.108f + 0.007f, box.y + 0.15f, box.z + 0.108f}, 0.003f, deep);
        t.bar({box + glm::vec3(s * 0.100f, 0.10f, 0), box + glm::vec3(s * 0.082f, 0.10f, 0)}, 0.004f, brass(), 8);
    }
    t.turned(box + glm::vec3(0, 0.03f, 0), {{0.0f, 0.0f}, {0.060f, 0.010f}, {0.074f, 0.05f}, {0.076f, 0.088f}, {0.068f, 0.092f}, {0.066f, 0.080f}}, brass(), 40);
    t.disc(box + glm::vec3(0, 0.112f, 0), 0.067f, {{0.82f, 0.81f, 0.76f}, Material::Plain, -1}, 40);
    for (int k = 0; k < 12; ++k) {
        const float a = kTau * float(k) / 12.0f;
        t.bar({box + glm::vec3(0.052f * std::cos(a), 0.1125f, 0.052f * std::sin(a)), box + glm::vec3(0.061f * std::cos(a), 0.1125f, 0.061f * std::sin(a))}, 0.0010f, black, 5);
    }
    t.bar({box + glm::vec3(0, 0.114f, 0), box + glm::vec3(0.030f, 0.114f, -0.022f)}, 0.0011f, black, 5);
    t.bar({box + glm::vec3(0, 0.115f, 0), box + glm::vec3(-0.012f, 0.115f, -0.052f)}, 0.0008f, black, 5);
    glass.face(box + glm::vec3(-0.108f, 0.148f, 0.108f), box + glm::vec3(0.108f, 0.148f, 0.108f), box + glm::vec3(0.108f, 0.148f, -0.108f), box + glm::vec3(-0.108f, 0.148f, -0.108f), {{0.85f, 0.92f, 0.92f}, Material::Glass, -1});
    t.turned({sx - 0.42f, 0.895f, dz + 0.29f}, {{0.0f, 0.0f}, {0.23f, 0.0f}, {0.245f, 0.022f}, {0.235f, 0.024f}, {0.225f, 0.008f}, {0.0f, 0.007f}}, chrome(), 48);
    // Over it: barometer, clock, and the ship herself.
    dial(t, kFore, 4.05f, 1.62f, 0.012f, 0.10f, -0.7f);
    dial(t, kFore, 5.05f, 1.62f, 0.012f, 0.10f, 1.9f);
    onWall(t, kFore, 4.05f, 1.62f, 0.0f, {{0.17f, 0.0f}, {0.17f, 0.012f}, {0.0f, 0.013f}}, deep);
    onWall(t, kFore, 5.05f, 1.62f, 0.0f, {{0.17f, 0.0f}, {0.17f, 0.012f}, {0.0f, 0.013f}}, deep);

    // To port: two scuttles, dogged shut on the night, and curtains.
    for (float u : {1.55f, 4.25f}) {
        onWall(t, kPort, u, 1.62f, 0.0f, {{0.235f, 0.0f}, {0.240f, 0.03f}, {0.205f, 0.045f}, {0.185f, 0.045f}, {0.178f, 0.020f}}, brass(), 48);
        onWall(t, kPort, u, 1.62f, 0.0f, {{0.180f, 0.022f}, {0.0f, 0.027f}}, black, 48);
        for (int k = 0; k < 4; ++k) {
            const float a = kTau * (float(k) + 0.5f) / 4.0f;
            onWall(t, kPort, u + 0.245f * std::cos(a), 1.62f + 0.245f * std::sin(a), 0.0f, {{0.022f, 0.0f}, {0.022f, 0.05f}, {0.010f, 0.062f}, {0.0f, 0.062f}}, oldBrass(), 14);
        }
        t.bar({kPort.at(u - 0.62f, 2.08f, 0.09f), kPort.at(u + 0.62f, 2.08f, 0.09f)}, 0.011f, brass(), 10);
        for (float s : {-1.0f, 1.0f}) { // each a run of folds
            constexpr int kFolds = 40;
            for (int k = 0; k < kFolds; ++k) {
                auto P = [&](int i, float v) {
                    const float f = float(i) / kFolds, gather = v < 1.4f ? 0.92f : 1.0f;
                    return kPort.at(u + s * (0.60f - 0.27f * f * gather), v, 0.085f + 0.020f * std::sin(f * 5.0f * kTau));
                };
                const float a = float(k) / kFolds * 0.55f, b = float(k + 1) / kFolds * 0.55f;
                const glm::vec3 p0 = P(k, 1.12f), p1 = P(k + 1, 1.12f), p2 = P(k + 1, 2.08f), p3 = P(k, 2.08f), n = glm::normalize(glm::cross(p1 - p0, p3 - p0)) * s;
                const glm::vec3 up = glm::dot(n, kPort.n) > 0 ? n : -n;
                const uint32_t q = t.put(p0, up, navy, {a, 0});
                t.put(p1, up, navy, {b, 0});
                t.put(p2, up, navy, {b, 0.96f});
                t.put(p3, up, navy, {a, 0.96f});
                t.addTriangle(q, q + 1, q + 2), t.addTriangle(q, q + 2, q + 3);
                t.addTriangle(q, q + 2, q + 1), t.addTriangle(q, q + 3, q + 2);
            }
        }
    }
    // A settee under them, buttoned.
    t.block({kLo.x + 0.03f, 0.0f, mid.z - 1.25f}, {kLo.x + 0.60f, 0.30f, mid.z + 1.25f}, 0.010f, dark);
    for (int k = 0; k < 3; ++k) {
        t.cushion({kLo.x + 0.34f, 0.37f, mid.z - 0.83f + 0.83f * float(k)}, {0.29f, 0.085f, 0.41f}, oxblood);
        t.cushion({kLo.x + 0.11f, 0.66f, mid.z - 0.83f + 0.83f * float(k)}, {0.075f, 0.24f, 0.41f}, oxblood);
    }

    // To starboard: books behind a bar to keep them there, and the bunk's curtain beyond.
    Rng rng(1964);
    board(t, kStarboard, 3.05f, 5.35f, 0.0f, 2.22f, 0.0f, 0.02f, deep);
    for (float u : {3.05f, 4.18f, 5.31f})
        board(t, kStarboard, u, u + 0.04f, 0.0f, 2.24f, 0.0f, 0.27f, dark);
    for (int row = 0; row < 6; ++row) {
        const float v = 0.12f + 0.355f * float(row);
        board(t, kStarboard, 3.05f, 5.35f, v - 0.025f, v, 0.0f, 0.26f, dark);
        for (float u0 : {3.10f, 4.23f}) {
            if (row == 5)
                break;
            for (float u = u0; u < u0 + 1.02f;)
                book(t, kStarboard, u, v, 0.03f, rng);
            t.bar({kStarboard.at(u0 - 0.01f, v + 0.10f, 0.245f), kStarboard.at(u0 + 1.09f, v + 0.10f, 0.245f)}, 0.005f, brass(), 8);
        }
    }
    board(t, kStarboard, 0.55f, 2.62f, 2.02f, 2.10f, 0.0f, 0.10f, dark);
    for (int k = 0; k < 96; ++k) { // green serge, drawn across
        auto P = [&](int i, float v) { return kStarboard.at(0.60f + 1.97f * float(i) / 96.0f, v, 0.055f + 0.026f * std::sin(float(i) * 0.79f)); };
        const glm::vec3 p0 = P(k, 0.10f), p1 = P(k + 1, 0.10f), p2 = P(k + 1, 2.04f), p3 = P(k, 2.04f), n = glm::normalize(glm::cross(p1 - p0, p3 - p0));
        const Skin serge = cloth(l.wool, {0.045f, 0.10f, 0.075f});
        const uint32_t q = t.put(p0, n, serge, {float(k) * 0.03f, 0});
        t.put(p1, n, serge, {float(k + 1) * 0.03f, 0});
        t.put(p2, n, serge, {float(k + 1) * 0.03f, 1.94f});
        t.put(p3, n, serge, {float(k) * 0.03f, 1.94f});
        t.addTriangle(q, q + 1, q + 2), t.addTriangle(q, q + 2, q + 3);
        t.addTriangle(q, q + 2, q + 1), t.addTriangle(q, q + 3, q + 2);
    }
    // The door out, the ship's picture beside it, a coat hook with nothing on it.
    const float du = kHi.x - kDoorX;
    board(t, kAft, du - 0.52f, du + 0.52f, 0.0f, 2.16f, 0.0f, 0.045f, dark);
    board(t, kAft, du - 0.43f, du + 0.43f, 0.02f, 2.06f, 0.03f, 0.055f, deep, 0.006f);
    for (float v : {0.22f, 1.12f})
        board(t, kAft, du - 0.31f, du + 0.31f, v, v + 0.72f, 0.05f, 0.064f, wood, 0.010f);
    t.bar({kAft.at(du - 0.35f, 1.0f, 0.055f), kAft.at(du - 0.35f, 1.0f, 0.10f), kAft.at(du - 0.22f, 1.0f, 0.10f)}, 0.011f, brass(), 10);
    board(t, kAft, 1.12f, 1.98f, 0.98f + 0.08f, 2.26f, 0.012f, 0.036f, deep, 0.006f);
    sign(t, kAft, "poster", 1.55f, 1.66f, 0.74f, 0.039f);
    m_things = std::make_unique<redline::Mesh>(t.data());
    m_lit = std::make_unique<redline::Mesh>(lit.data());
    m_glass = std::make_unique<redline::Mesh>(glass.data());

    // The lamp over the table hangs from the origin.
    Geo lamp, bulb;
    lamp.turned({0, -0.03f, 0}, {{0.0f, 0.0f}, {0.05f, 0.0f}, {0.055f, 0.03f}}, brass(), 24);
    lamp.bar({{0, 0, 0}, {0, -kFlex + 0.16f, 0}}, 0.007f, brass(), 10);
    lamp.turned({0, -kFlex, 0}, {{0.235f, 0.0f}, {0.240f, 0.006f}, {0.215f, 0.075f}, {0.120f, 0.145f}, {0.045f, 0.170f}, {0.020f, 0.20f}}, brass(), 48);
    lamp.turned({0, -kFlex, 0}, {{0.225f, 0.004f}, {0.205f, 0.070f}, {0.110f, 0.136f}, {0.0f, 0.150f}}, {{0.80f, 0.76f, 0.66f}, Material::Plain, -1}, 48);
    bulb.ellipsoid({0, -kFlex + 0.055f, 0}, glm::vec3(0.045f), {3.2f, 2.4f, 1.4f}, Material::Emissive, 20, 14);
    m_lamp = std::make_unique<redline::Mesh>(lamp.data());
    m_lampLit = std::make_unique<redline::Mesh>(bulb.data());

    // From the hall: mahogany in a brass-lined frame, and whose it is.
    Geo d;
    const Face hall{{kDoorX, 0, -20.0f}, {1, 0, 0}, {0, 0, 1}, 1.0f};
    board(d, hall, -0.56f, 0.56f, 0.0f, 2.24f, 0.0f, 0.060f, dark, 0.008f);
    board(d, hall, -0.47f, 0.47f, 0.0f, 2.14f, 0.04f, 0.066f, brass(), 0.003f);
    board(d, hall, -0.45f, 0.45f, 0.02f, 2.12f, 0.05f, 0.075f, deep, 0.006f);
    for (float v : {0.24f, 1.02f})
        board(d, hall, -0.32f, 0.32f, v, v + (v < 1.0f ? 0.60f : 0.50f), 0.06f, 0.086f, cloth(l.panelling, {1.0f, 0.85f, 0.75f}), 0.012f);
    sign(d, hall, "captain", 0.0f, 1.80f, 0.52f, 0.079f);
    d.bar({hall.at(0.37f, 0.98f, 0.07f), hall.at(0.37f, 0.98f, 0.125f), hall.at(0.24f, 0.98f, 0.125f)}, 0.012f, brass(), 10);
    m_door = std::make_unique<redline::Mesh>(d.data());
}

void Cabin::step(float dt, const glm::vec3& g)
{
    const glm::vec2 hang{std::atan2(g.x, -g.y), std::atan2(g.z, -g.y)};
    const float h = dt * 0.25f;
    for (int i = 0; i < 4; ++i) {
        m_rate += (kG / 0.45f * (hang - m_swing) - 0.55f * m_rate) * h;
        m_swing += m_rate * h;
    }
}

void Cabin::draw(const Stage& s, float seconds) const
{
    s.put(m_room.get(), glm::vec3(0.0f));
    s.put(m_things.get(), glm::vec3(0.0f));
    s.put(m_lit.get(), glm::vec3(0.0f));
    s.put(m_glass.get(), glm::vec3(0.0f), glm::mat3(1.0f), {0, 0, 0, 32.0f});
    const float dz = kLo.z;
    for (int k = 0; k < 3; ++k)
        putKit(s, m_kit, "whisky_glass", {-6.94f + 0.13f * float(k), 0.904f, dz + 0.36f});
    putKit(s, m_kit, "bottle_a", {-6.88f, 0.904f, dz + 0.20f});
    putKit(s, m_kit, "bottle_c", {-6.70f, 0.904f, dz + 0.21f});
    const glm::vec3 hook{kTable.x, kHi.y, kTable.z};
    const glm::mat3 swing(glm::rotate(glm::mat4(1.0f), m_swing.x, glm::vec3(0, 0, 1)) * glm::rotate(glm::mat4(1.0f), -m_swing.y, glm::vec3(1, 0, 0)));
    s.put(m_lamp.get(), hook, swing);
    s.put(m_lampLit.get(), hook, swing);
    const float dip = 1.0f - 0.025f * std::sin(seconds * 7.3f);
    const glm::vec3 bulb = hook + swing * glm::vec3(0, -kFlex + 0.02f, 0);
    s.spot(bulb, swing * glm::vec3(0, -1, 0), kWarm * 4.6f * dip, 4.5f, 1.02f, 0.40f); // the shade keeps it off the walls
    s.lamp({kTable.x, 1.30f, kTable.z}, kWarm * 0.85f * dip, 4.5f); // what the cloth throws back
    s.spot(kDeskLamp - glm::vec3(0, 0.05f, 0), {0, -1, 0}, kWarm * 2.0f, 2.0f, 1.1f, 0.5f);
    s.strip(kFore.at(0.9f, 2.05f, 0.55f), kFore.at(1.6f, 2.05f, 0.55f), kWarm * 0.5f, 2.4f);
    s.lamp({-6.35f, 2.0f, dz + 1.25f}, kWarm * 0.45f, 3.0f); // well off the polish, or it glares
    s.lamp({kHi.x - 0.7f, 2.2f, kHi.z - 0.8f}, kWarm * 0.6f, 3.4f);
}

void Cabin::drawDoor(const Stage& s) const
{
    s.put(m_door.get(), glm::vec3(0.0f));
    s.lamp(kHallDoor + glm::vec3(0, 2.6f, 0.45f), kWarm * 1.6f, 2.6f);
}

redline::MeshData Cabin::solid()
{
    redline::MeshBuilder b;
    auto box = [&](const glm::vec3& lo, const glm::vec3& hi) { b.box(lo, hi, glm::vec3(1.0f), Material::Plain); };
    box({kLo.x - 1, -1, kLo.z - 1}, {kHi.x + 1, 0, -21.0f});
    box({kLo.x - 1, 0, kLo.z - 1}, {kLo.x, 3, kHi.z});
    box({kHi.x, 0, kLo.z - 1}, {kHi.x + 1, 3, kHi.z});
    box({kLo.x, 0, kLo.z - 1}, {kHi.x, 3, kLo.z});
    box({kLo.x, 0, kHi.z}, {kHi.x, 3, kHi.z + 0.1f});
    box({-10.55f, 0, kLo.z}, {-8.75f, 1, kLo.z + 0.8f});
    box({-7.35f, 0, kLo.z}, {-5.35f, 1, kLo.z + 0.55f});
    box({kLo.x, 0, -25.25f}, {kLo.x + 0.6f, 1, -22.75f});
    const float r = kTableR + 0.42f; // the table and the chairs round it
    for (float a : {0.0f, kPi * 0.25f}) {
        const glm::vec2 c{kTable.x, kTable.z};
        const float h = r * (a > 0.0f ? 0.70f : 0.92f), w = r * (a > 0.0f ? 0.70f : 0.42f);
        box({c.x - h, 0, c.y - w}, {c.x + h, 1.2f, c.y + w});
        box({c.x - w, 0, c.y - h}, {c.x + w, 1.2f, c.y + h});
    }
    return std::move(b.data());
}

} // namespace deck
