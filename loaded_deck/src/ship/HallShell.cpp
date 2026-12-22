// The hall's carcass: panelled walls and storm windows, the coffered ceiling,
// columns, floor, backbar, the cashier's cage, doors, and the promenade outside.
#include "../Geo.h"
#include "Hall.h"

#include <algorithm>

namespace deck {
using namespace finish;
using namespace hall;
using redline::Material;

const std::vector<glm::vec3> kHallColumns = {{-6.9f, 0, -10.0f}, {-6.9f, 0, -3.4f}, {-6.9f, 0, 3.4f}, {-6.9f, 0, 10.0f},
                                             {6.9f, 0, -10.0f},  {6.9f, 0, -3.4f},  {6.9f, 0, 3.4f},  {6.9f, 0, 10.0f}};

namespace {
// A wall seen from inside: from its left end as you face it, u right, v up, d into the room.
struct Face {
    glm::vec3 o, t, n;
    glm::vec3 at(float u, float v, float d = 0.0f) const { return o + t * u + glm::vec3(0, v, 0) + n * d; }
};
const Face kPort{{-kHalfX, 0, kHalfZ}, {0, 0, -1}, {1, 0, 0}}, kStarboard{{kHalfX, 0, -kHalfZ}, {0, 0, 1}, {-1, 0, 0}},
    kFore{{-kHalfX, 0, -kHalfZ}, {1, 0, 0}, {0, 0, 1}}, kAft{{kHalfX, 0, kHalfZ}, {-1, 0, 0}, {0, 0, -1}};

Skin wallWood() { return cloth(look().panelling, {0.85f, 0.75f, 0.68f}); }
Skin wallTeal() { return cloth(look().lacquer, {0.035f, 0.115f, 0.125f}); }

class Room : public Geo {
public:
    void panel(const Face& f, float u0, float u1, float v0, float v1, float d, const Skin& s)
    {
        if (u1 - u0 > 0.002f && v1 - v0 > 0.002f)
            face(f.at(u0, v0, d), f.at(u1, v0, d), f.at(u1, v1, d), f.at(u0, v1, d), s);
    }
    void rail(const Face& f, float u0, float u1, float v0, float v1, float d, const Skin& s) // a moulding
    {
        panel(f, u0, u1, v0, v1, d, s);
        face(f.at(u0, v1, d), f.at(u1, v1, d), f.at(u1, v1), f.at(u0, v1), s);
        face(f.at(u0, v0), f.at(u1, v0), f.at(u1, v0, d), f.at(u0, v0, d), s);
        face(f.at(u0, v0), f.at(u0, v0, d), f.at(u0, v1, d), f.at(u0, v1), s);
        face(f.at(u1, v0, d), f.at(u1, v0), f.at(u1, v1), f.at(u1, v1, d), s);
    }
    // Panelling, a lacquered wall over it, a gilt frieze and a stepped cornice.
    void dressed(const Face& f, float u0, float u1)
    {
        const Look& l = look();
        panel(f, u0, u1, 0.16f, 1.0f, 0.0f, wallWood());
        rail(f, u0, u1, 0.0f, 0.16f, 0.03f, cloth(l.darkWood));
        rail(f, u0, u1, 1.0f, 1.05f, 0.045f, cloth(l.darkWood));
        rail(f, u0, u1, 1.05f, 1.062f, 0.03f, brass());
        panel(f, u0, u1, 1.062f, 3.30f, 0.0f, wallTeal());
        crown(f, u0, u1);
        const int n = std::max(1, int((u1 - u0) / 1.1f)); // brass inlay, thin as a pencil line
        for (int k = 1; k < n; ++k) {
            const float u = u0 + (u1 - u0) * float(k) / float(n);
            panel(f, u - 0.006f, u + 0.006f, 1.062f, 3.30f, 0.004f, brass());
        }
    }
    void crown(const Face& f, float u0, float u1)
    {
        const Look& l = look();
        rail(f, u0, u1, 3.30f, 3.325f, 0.03f, brass());
        picture(f.at(u0, 3.325f, 0.004f), f.at(u1, 3.325f, 0.004f), f.at(u1, 3.725f, 0.004f), f.at(u0, 3.725f, 0.004f), cloth(l.frieze),
                {0.0f, 0.0f, (u1 - u0) / 1.6f, 1.0f});
        rail(f, u0, u1, 3.725f, 3.75f, 0.03f, brass());
        for (int k = 0; k < 4; ++k)
            rail(f, u0, u1, 3.75f + 0.1125f * float(k), 3.75f + 0.1125f * float(k + 1), 0.05f + 0.07f * float(k), cloth(l.plaster, {0.92f, 0.86f, 0.74f}));
    }
};

std::vector<glm::vec3> roundedRing(const Face& f, float mid, float grow, float r, float d)
{
    const float u0 = mid - kWindowHalf - grow, u1 = mid + kWindowHalf + grow, v0 = kWindowLo - grow, v1 = kWindowHi + grow;
    std::vector<glm::vec3> p;
    const glm::vec2 c[4] = {{u1 - r, v0 + r}, {u1 - r, v1 - r}, {u0 + r, v1 - r}, {u0 + r, v0 + r}};
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i <= 8; ++i) {
            const float a = (float(k) - 1.0f + float(i) / 8.0f) * kPi * 0.5f;
            p.push_back(f.at(c[k].x + r * std::cos(a), c[k].y + r * std::sin(a), d));
        }
    return p;
}

void curtain(Room& g, const Face& f, float edge, float side)
{
    constexpr int kU = 40, kV = 14;
    auto P = [&](int i, int j) {
        const float a = float(i) / kU, y = glm::mix(0.20f, 3.12f, float(j) / kV);
        const float pinch = 1.0f - 0.55f * std::exp(-std::pow((y - 1.25f) / 0.45f, 2.0f)); // tied back
        const float w = 0.52f * pinch, fold = 0.045f * std::sin(a * kTau * 6.0f) * (0.4f + 0.6f * pinch);
        return f.at(edge + side * (0.50f - w + w * a), y, 0.12f + fold);
    };
    const Skin velvet = cloth(look().curtain, {0.33f, 0.035f, 0.045f});
    const auto base = uint32_t(g.vertexCount());
    for (int j = 0; j <= kV; ++j)
        for (int i = 0; i <= kU; ++i) {
            const glm::vec3 du = P(std::min(i + 1, kU), j) - P(std::max(i - 1, 0), j), dv = P(i, std::min(j + 1, kV)) - P(i, std::max(j - 1, 0));
            const glm::vec3 n = glm::normalize(glm::cross(du, dv));
            g.put(P(i, j), glm::dot(n, f.n) < 0 ? -n : n, velvet, {float(i) * 0.03f, -float(j) * 0.21f});
        }
    for (uint32_t j = 0; j < kV; ++j)
        for (uint32_t i = 0; i < kU; ++i) {
            const uint32_t a = base + j * (kU + 1) + i, b = a + 1, c = b + kU + 1, d = a + kU + 1;
            if (side > 0) {
                g.addTriangle(a, b, c);
                g.addTriangle(a, c, d);
            } else {
                g.addTriangle(a, c, b);
                g.addTriangle(a, d, c);
            }
        }
    g.bar({f.at(edge + side * 0.52f, 1.32f, 0.02f), f.at(edge + side * 0.38f, 1.25f, 0.20f), f.at(edge + side * 0.22f, 1.28f, 0.16f)}, 0.016f, brass(), 8);
}

// One storm window in its stretch of wall.
void window(Room& g, const Face& f, float mid)
{
    const float r = 0.32f;
    const glm::vec2 c[4] = {{mid + kWindowHalf, kWindowLo}, {mid + kWindowHalf, kWindowHi}, {mid - kWindowHalf, kWindowHi}, {mid - kWindowHalf, kWindowLo}};
    for (int k = 0; k < 4; ++k) { // fill the corners the round frame leaves
        const glm::vec2 o{c[k].x + (c[k].x > mid ? -r : r), c[k].y + (c[k].y > 2.0f ? -r : r)};
        const uint32_t base = g.put(f.at(c[k].x, c[k].y), f.n, wallTeal(), {0, 0});
        for (int i = 0; i <= 8; ++i) {
            const float a = (float(k) - 1.0f + float(i) / 8.0f) * kPi * 0.5f;
            g.put(f.at(o.x + r * std::cos(a), o.y + r * std::sin(a)), f.n, wallTeal(), {0, 0});
        }
        for (uint32_t i = 0; i < 8; ++i)
            g.addTriangle(base, base + 2 + i, base + 1 + i);
    }
    // The deep steel reveal, the brass frame and its bolts.
    const auto in = roundedRing(f, mid, 0, r, 0.0f), out = roundedRing(f, mid, 0, r, -0.32f);
    for (size_t i = 0; i < in.size(); ++i) {
        const size_t j = (i + 1) % in.size();
        if (glm::length(in[i] - in[j]) > 1e-4f)
            g.face(in[i], out[i], out[j], in[j], cloth(look().steel, {0.75f, 0.74f, 0.70f}));
    }
    g.bar(roundedRing(f, mid, 0, r, 0.02f), 0.045f, brass(), 10, true);
    g.bar(roundedRing(f, mid, -0.07f, r, -0.24f), 0.022f, gunmetal(), 8, true);
    const auto bolts = roundedRing(f, mid, 0.075f, r, 0.004f);
    for (size_t i = 0; i < bolts.size(); i += 2)
        g.ellipsoid(bolts[i], glm::vec3(0.012f), {0.88f, 0.68f, 0.36f}, Material::Metal, 8, 5);
    g.bar({f.at(mid - kWindowHalf - 0.62f, 3.14f, 0.14f), f.at(mid + kWindowHalf + 0.62f, 3.14f, 0.14f)}, 0.018f, brass(), 10);
    for (float side : {-1.0f, 1.0f}) {
        const float edge = mid + side * (kWindowHalf + 0.10f);
        g.ellipsoid(f.at(edge + side * 0.54f, 3.14f, 0.14f), glm::vec3(0.035f), {0.88f, 0.68f, 0.36f}, Material::Metal, 12, 8);
        curtain(g, f, edge, side);
    }
}

void column(Geo& g, const glm::vec3& at)
{
    const Look& l = look();
    g.turned(at, {{0.0f, 0.0f}, {0.40f, 0.0f}, {0.40f, 0.10f}, {0.36f, 0.14f}, {0.33f, 0.16f}}, cloth(l.marble, {0.30f, 0.32f, 0.34f}), 40);
    std::vector<glm::vec2> flutes;
    for (int i = 0; i < 192; ++i) {
        const float a = -float(i) * kTau / 192.0f, r = 0.285f - 0.016f * std::pow(std::abs(std::sin(a * 12.0f)), 0.6f);
        flutes.push_back({at.x + r * std::cos(a), at.z + r * std::sin(a)});
    }
    g.slab(flutes, 0.16f, 3.25f, brass(), cloth(l.lacquer, {0.80f, 0.70f, 0.52f}));
    for (float y : {0.16f, 0.62f, 0.68f, 3.12f, 3.19f})
        g.turned(at + glm::vec3(0, y, 0), {{0.285f, 0.0f}, {0.305f, 0.012f}, {0.305f, 0.034f}, {0.285f, 0.046f}}, brass(), 40);
    // A capital like a fountain, with a ring of light in it.
    g.turned(at + glm::vec3(0, 3.25f, 0), {{0.28f, 0.0f}, {0.30f, 0.22f}, {0.36f, 0.45f}, {0.48f, 0.68f}, {0.62f, 0.80f}, {0.64f, 0.84f}, {0.0f, 0.84f}},
             cloth(l.plaster, {0.95f, 0.88f, 0.74f}), 40);
    g.turned(at + glm::vec3(0, 3.55f, 0), {{0.335f, 0.0f}, {0.345f, 0.015f}, {0.335f, 0.03f}}, glow({1.0f, 0.70f, 0.38f}), 40);
}

glm::vec3 oval(float a, float y, float grow = 0.0f)
{
    const float c = std::cos(a), s = std::sin(a), rx = kCofferHalf.x + grow, rz = kCofferHalf.y + grow;
    const float r = 1.0f / std::sqrt(c * c / (rx * rx) + s * s / (rz * rz));
    return {c * r, y, s * r};
}

void ceiling(Geo& g)
{
    const Look& l = look();
    const Skin plaster = cloth(l.plaster, {0.80f, 0.74f, 0.64f}), night = cloth(l.lacquer, {0.020f, 0.040f, 0.075f});
    std::vector<float> ang; // round the oval, and through the room's corners
    for (int i = 0; i < 96; ++i)
        ang.push_back(float(i) * kTau / 96);
    for (float sx : {-1.0f, 1.0f})
        for (float sz : {-1.0f, 1.0f})
            ang.push_back(wrapTau(std::atan2(sz * kHalfZ, sx * kHalfX)));
    std::sort(ang.begin(), ang.end());
    auto rim = [](float a) {
        const float c = std::cos(a), s = std::sin(a), r = std::min(kHalfX / std::max(std::abs(c), 1e-5f), kHalfZ / std::max(std::abs(s), 1e-5f));
        return glm::vec3(c * r, kCeiling, s * r);
    };
    constexpr float lip = kCeiling + 0.16f, spring = kCeiling + 0.80f;
    for (size_t i = 0; i < ang.size(); ++i) {
        const float a = ang[i], b = i + 1 < ang.size() ? ang[i + 1] : ang[0] + kTau;
        if (b - a < 1e-4f)
            continue;
        g.face(oval(b, kCeiling), oval(a, kCeiling), rim(a), rim(b), plaster);
        // A brass lip hiding the cove's light, a wall, then a dark lacquered dome.
        g.face(oval(b, lip), oval(a, lip), oval(a, kCeiling), oval(b, kCeiling), brass());
        g.face(oval(b, lip), oval(a, lip), oval(a, lip, 0.45f), oval(b, lip, 0.45f), plaster);
        g.face(oval(b, spring, 0.45f), oval(a, spring, 0.45f), oval(a, lip, 0.45f), oval(b, lip, 0.45f), plaster);
        glm::vec3 pa = oval(a, spring, 0.45f), pb = oval(b, spring, 0.45f);
        for (int k = 1; k <= 8; ++k) {
            const float t = std::min(float(k) / 8.0f, 0.995f), y = spring + (kCoffer - spring) * std::sin(t * kPi * 0.5f);
            const glm::vec3 qa = oval(a, y, 0.45f) * glm::vec3(1 - t, 1, 1 - t), qb = oval(b, y, 0.45f) * glm::vec3(1 - t, 1, 1 - t);
            g.face(qb, qa, pa, pb, night);
            pa = qa;
            pb = qb;
        }
    }
    std::vector<glm::vec3> tube;
    for (int i = 0; i < 96; ++i)
        tube.push_back(oval(float(i) * kTau / 96, kCeiling + 0.20f, 0.28f));
    g.bar(tube, 0.014f, glow({1.0f, 0.36f, 0.30f}), 6, true); // the cove's hidden neon
    Rng rng(1964);
    for (int i = 0; i < 120; ++i) { // little lamps in the dome for stars
        const float a = rng.range(0, kTau), t = std::sqrt(rng.unit()) * 0.93f;
        const float y = spring + (kCoffer - spring) * std::sin((1.0f - t) * kPi * 0.5f) - 0.012f;
        g.ellipsoid(oval(a, y, 0.45f) * glm::vec3(t, 1, t), glm::vec3(rng.range(0.006f, 0.014f)), {1.0f, 0.86f, 0.66f}, Material::Emissive, 6, 4);
    }
    for (float x : {-9.0f, 9.0f})
        for (float z = -17.0f; z <= 17.5f; z += 3.4f) {
            g.disc({x, kCeiling - 0.004f, z}, 0.085f, glow({1.0f, 0.80f, 0.55f}), 20, {}, 0, true);
            g.turned({x, kCeiling - 0.014f, z}, {{0.085f, 0.0f}, {0.11f, 0.0f}, {0.115f, 0.014f}}, brass(), 20);
        }
}

void floors(Geo& g)
{
    const Look& l = look();
    g.face({-kHalfX, 0, kHalfZ}, {kHalfX, 0, kHalfZ}, {kHalfX, 0, -13.6f}, {-kHalfX, 0, -13.6f}, cloth(l.carpet));
    g.face({-kHalfX, 0, -13.6f}, {kHalfX, 0, -13.6f}, {kHalfX, 0, -kHalfZ}, {-kHalfX, 0, -kHalfZ}, cloth(l.parquet, {0.8f, 0.7f, 0.62f}));
    g.block({-kHalfX, -0.01f, -13.63f}, {kHalfX, 0.006f, -13.57f}, 0.002f, brass());
}

// Behind the bar: a mirror, lit shelves of bottles.
void backbar(Geo& g, const Kit& kit)
{
    const Look& l = look();
    constexpr float z = -kHalfZ;
    auto postAt = [](int k) { return -5.0f + 10.0f * float(k) / 6.0f; };
    g.block({-5.2f, 0.0f, z}, {5.2f, 0.95f, z + 0.55f}, 0.012f, cloth(l.panelling, {0.8f, 0.7f, 0.65f}));
    g.block({-5.25f, 0.95f, z}, {5.25f, 1.0f, z + 0.60f}, 0.012f, cloth(l.marble, {0.35f, 0.38f, 0.40f}));
    g.face({-5.0f, 1.0f, z + 0.03f}, {5.0f, 1.0f, z + 0.03f}, {5.0f, 3.2f, z + 0.03f}, {-5.0f, 3.2f, z + 0.03f}, metal({0.62f, 0.64f, 0.66f}, 0.05f));
    for (int k = 0; k <= 6; ++k)
        g.block({postAt(k) - 0.03f, 1.0f, z + 0.02f}, {postAt(k) + 0.03f, 3.26f, z + 0.42f}, 0.006f, brass());
    g.block({-5.05f, 3.20f, z}, {5.05f, 3.30f, z + 0.46f}, 0.01f, cloth(l.darkWood));
    for (float y : {1.45f, 1.92f, 2.39f}) {
        g.block({-5.0f, y - 0.012f, z + 0.05f}, {5.0f, y, z + 0.36f}, 0.003f, cloth(l.lacquer, {0.55f, 0.62f, 0.60f}));
        g.block({-5.0f, y - 0.022f, z + 0.355f}, {5.0f, y + 0.002f, z + 0.366f}, 0.002f, brass());
    }
    Rng rng(77);
    for (float y : {1.0f, 1.45f, 1.92f, 2.39f})
        for (float x = -4.86f; x < 4.9f; x += rng.range(0.095f, 0.17f)) {
            bool post = false;
            for (int k = 0; k <= 6; ++k)
                post = post || std::abs(x - postAt(k)) < 0.08f;
            if (post)
                continue;
            g.append(kit.data(std::string("shelf_bottle_") + char('a' + rng.below(3))), yawed(rng.range(0, kTau)), {x, y, z + rng.range(0.15f, 0.26f)});
        }
}

// The cage: a counter, brass bars with an arch over the window.
void cashier(Geo& g, const Spot& s)
{
    const Look& l = look();
    const float x0 = s.at.x - 2.0f, x1 = s.at.x + 2.0f, z0 = kHalfZ - 1.0f, z1 = kHalfZ;
    g.block({x0, 0, z0}, {x1, 1.05f, z1}, 0.012f, cloth(l.panelling, {0.9f, 0.8f, 0.72f}));
    g.block({x0 - 0.06f, 1.05f, z0 - 0.14f}, {x1 + 0.06f, 1.10f, z1}, 0.014f, cloth(l.marble, {0.35f, 0.38f, 0.40f}));
    for (float x : {x0, x1 - 0.12f})
        g.block({x, 1.10f, z0}, {x + 0.12f, 3.0f, z0 + 0.12f}, 0.012f, cloth(l.darkWood));
    g.block({x0 - 0.05f, 2.62f, z0 - 0.05f}, {x1 + 0.05f, 3.12f, z0 + 0.14f}, 0.014f, cloth(l.darkWood));
    const float z = z0 - 0.055f;
    float aspect = 4.0f;
    const glm::vec4 uv = signUv("cashier", &aspect);
    const float hw = 0.19f * aspect;
    g.picture({s.at.x + hw, 2.68f, z}, {s.at.x - hw, 2.68f, z}, {s.at.x - hw, 3.06f, z}, {s.at.x + hw, 3.06f, z}, cloth(l.signs, glm::vec3(1.3f)), uv);
    for (float x = x0 + 0.20f; x < x1 - 0.15f; x += 0.095f) {
        const float m = std::abs(x - s.at.x), lo = m < 0.42f ? 1.42f + 0.18f * std::sqrt(std::max(0.0f, 1.0f - m * m / 0.18f)) : 1.10f;
        g.bar({{x, lo, z0 + 0.05f}, {x, 2.62f, z0 + 0.05f}}, 0.0085f, brass(), 8);
    }
    for (float y : {1.75f, 2.2f})
        g.bar({{x0 + 0.1f, y, z0 + 0.05f}, {x1 - 0.1f, y, z0 + 0.05f}}, 0.011f, brass(), 8);
    std::vector<glm::vec3> arch;
    for (int i = 0; i <= 14; ++i) {
        const float a = float(i) * kPi / 14;
        arch.push_back({s.at.x + 0.43f * std::cos(a), i == 0 || i == 14 ? 1.10f : 1.42f + 0.18f * std::sin(a), z0 + 0.05f});
    }
    g.bar(arch, 0.013f, brass(), 10);
    g.face({x1, 1.1f, z1 - 0.02f}, {x0, 1.1f, z1 - 0.02f}, {x0, 3.0f, z1 - 0.02f}, {x1, 3.0f, z1 - 0.02f}, cloth(l.wool, {0.55f, 0.45f, 0.35f}));
}

void doors(Room& g)
{
    const Look& l = look();
    const Skin dark = metal({0.10f, 0.13f, 0.16f}, 0.06f);
    constexpr float m = kHalfX; // the middle of the wall
    g.rail(kAft, m - 1.30f, m + 1.30f, 0.0f, 2.62f, 0.05f, cloth(l.darkWood));
    for (float s : {-1.0f, 1.0f}) { // double doors to the gangway, each with a round light
        const float a = s < 0 ? m - 1.14f : m + 0.01f, b = a + 1.13f, c = (a + b) * 0.5f;
        g.panel(kAft, a, b, 0.02f, 2.46f, 0.055f, cloth(l.panelling, {1.0f, 0.85f, 0.75f}));
        std::vector<glm::vec3> ring;
        for (int i = 0; i < 28; ++i)
            ring.push_back(kAft.at(c + 0.21f * std::cos(float(i) * kTau / 28), 1.62f + 0.21f * std::sin(float(i) * kTau / 28), 0.062f));
        g.bar(ring, 0.022f, brass(), 10, true);
        const uint32_t mid = g.put(kAft.at(c, 1.62f, 0.058f), kAft.n, dark, {0, 0});
        for (const glm::vec3& p : ring)
            g.put(p - kAft.n * 0.004f, kAft.n, dark, {0, 0});
        for (uint32_t i = 0; i < 28; ++i)
            g.addTriangle(mid, mid + 1 + i, mid + 1 + (i + 1) % 28);
        const float h = s < 0 ? b - 0.12f : a + 0.12f;
        g.bar({kAft.at(h, 0.85f, 0.06f), kAft.at(h, 0.90f, 0.12f), kAft.at(h, 1.25f, 0.12f), kAft.at(h, 1.30f, 0.06f)}, 0.014f, brass(), 10);
        g.panel(kAft, a + 0.04f, b - 0.04f, 0.04f, 0.28f, 0.058f, brass());
    }
    // CREW ONLY: a painted steel door in the corner.
    constexpr float c = kHalfX - 8.0f;
    g.rail(kAft, c - 0.52f, c + 0.52f, 0.0f, 2.2f, 0.04f, cloth(l.steel, {0.55f, 0.52f, 0.46f}));
    g.panel(kAft, c - 0.44f, c + 0.44f, 0.05f, 2.1f, 0.045f, cloth(l.steel, {0.80f, 0.76f, 0.66f}));
    float aspect = 1.0f;
    const glm::vec4 uv = signUv("crew", &aspect);
    const float w = 0.30f, h = w / aspect;
    g.picture(kAft.at(c - w, 1.60f - h, 0.05f), kAft.at(c + w, 1.60f - h, 0.05f), kAft.at(c + w, 1.60f + h, 0.05f), kAft.at(c - w, 1.60f + h, 0.05f), cloth(l.signs), uv);
    g.bar({kAft.at(c + 0.34f, 1.02f, 0.05f), kAft.at(c + 0.34f, 1.02f, 0.10f), kAft.at(c + 0.20f, 1.02f, 0.10f)}, 0.012f, chrome(), 10);
}

// The promenade outside the glass, so the sea has something in front of it.
void promenade(Geo& g)
{
    const Look& l = look();
    const Skin white = cloth(l.lacquer, {0.75f, 0.75f, 0.72f});
    for (float s : {-1.0f, 1.0f}) {
        const float x0 = s * (kHalfX + 0.34f), x1 = s * (kHalfX + 2.9f), a = std::min(x0, x1), b = std::max(x0, x1);
        g.face({a, -0.05f, 21.0f}, {b, -0.05f, 21.0f}, {b, -0.05f, -21.0f}, {a, -0.05f, -21.0f}, cloth(l.parquet, {0.55f, 0.50f, 0.42f}));
        g.face({b, 3.6f, 21.0f}, {a, 3.6f, 21.0f}, {a, 3.6f, -21.0f}, {b, 3.6f, -21.0f}, cloth(l.steel, {0.75f, 0.75f, 0.72f}));
        for (float y : {0.35f, 0.65f, 0.95f})
            g.bar({{x1, y, -21.0f}, {x1, y, 21.0f}}, y > 0.9f ? 0.035f : 0.014f, y > 0.9f ? cloth(l.darkWood) : white, 8);
        for (float z = -21.0f; z <= 21.1f; z += 1.5f)
            g.bar({{x1, -0.05f, z}, {x1, 0.95f, z}}, 0.018f, white, 8);
        for (float z = -18.0f; z <= 18.1f; z += 6.0f) {
            g.bar({{x1, -0.05f, z}, {x1, 3.6f, z}}, 0.05f, white, 12);
            g.ellipsoid({(x0 + x1) * 0.5f, 3.46f, z}, {0.10f, 0.07f, 0.10f}, {1.0f, 0.78f, 0.50f}, Material::Emissive, 14, 8);
        }
    }
}
} // namespace

std::vector<redline::MeshData> buildHallShell(const Kit& kit)
{
    std::vector<redline::MeshData> out;
    Room walls;
    for (const Face& f : {kPort, kStarboard}) {
        float from = 0.0f;
        for (float z : kWindowZ) {
            const float mid = kHalfZ + z, u0 = mid - kWindowHalf, u1 = mid + kWindowHalf;
            walls.panel(f, u0, u1, 0.16f, kWindowLo, 0.0f, wallWood());
            walls.rail(f, u0, u1, 0.0f, 0.16f, 0.03f, cloth(look().darkWood));
            walls.panel(f, u0, u1, kWindowHi, 3.30f, 0.0f, wallTeal());
            walls.crown(f, u0, u1);
            window(walls, f, mid);
        }
        for (size_t k = 0; k <= std::size(kWindowZ); ++k) { // the stretches between
            const float to = k < std::size(kWindowZ) ? kHalfZ + kWindowZ[k] - kWindowHalf : 2 * kHalfZ;
            walls.dressed(f, from, to);
            from = to + 2 * kWindowHalf;
        }
    }
    walls.dressed(kFore, 0, 2 * kHalfX);
    walls.dressed(kAft, 0, 2 * kHalfX);
    doors(walls);
    out.push_back(std::move(walls.data()));
    Geo shell;
    ceiling(shell);
    floors(shell);
    for (const glm::vec3& c : kHallColumns)
        column(shell, c);
    out.push_back(std::move(shell.data()));
    Geo fittings;
    backbar(fittings, kit);
    for (const Spot& s : spots())
        if (s.thing == Thing::Cashier)
            cashier(fittings, s);
    promenade(fittings);
    out.push_back(std::move(fittings.data()));
    return out;
}

redline::MeshData buildHallPanes()
{
    Geo g;
    for (const Face& f : {kPort, kStarboard})
        for (float z : kWindowZ) {
            const float a = kHalfZ + z - kWindowHalf, b = kHalfZ + z + kWindowHalf;
            g.face(f.at(a, kWindowLo, -0.24f), f.at(b, kWindowLo, -0.24f), f.at(b, kWindowHi, -0.24f), f.at(a, kWindowHi, -0.24f), {glm::vec3(0.75f, 0.85f, 0.85f), Material::Glass, -1});
        }
    return std::move(g.data());
}

} // namespace deck
