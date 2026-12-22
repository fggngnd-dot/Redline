// The pool table itself, built here: a seven-foot mahogany table with drop
// pockets, bolted to the deck, its lamp on rods, cues in a rack and the beads
// that keep the score.
#include "../Geo.h"
#include "Pool.h"

#include <algorithm>
#include <functional>

namespace deck::pool {
using namespace finish;
using redline::Material;

namespace {
constexpr float kHw = SeaPool::kWidth * 0.5f, kHl = SeaPool::kLength * 0.5f, kR = SeaPool::kR;
constexpr float kRubber = 0.050f, kTop = kBed + 0.044f, kNose = kBed + 0.036f; // the nose sits at 63% of a ball
constexpr float kIn = kHw + kRubber, kInZ = kHl + kRubber;                     // where the wood starts

Skin mahogany(float k = 1.0f) { return cloth(look().darkWood, glm::vec3(0.62f, 0.40f, 0.30f) * k); }
Skin walnut() { return cloth(look().darkWood, {0.95f, 0.72f, 0.52f}); }
Skin baize() { return cloth(look().baize, {0.34f, 0.40f, 0.36f}); }
Skin hide(float k = 1.0f) { return cloth(look().leather, glm::vec3(0.55f, 0.45f, 0.40f) * k); }
Skin pearl() { return cloth(look().lacquer, {0.86f, 0.87f, 0.80f}); }
Skin ivory() { return cloth(look().lacquer, {0.84f, 0.79f, 0.66f}); }

struct Maker : Geo {
    // A four-cornered face turned to look `out`, whichever way round it's given.
    void f(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& out, const Skin& s)
    {
        if (glm::length(glm::cross(c - a, d - b)) < 1e-9f)
            return;
        glm::dot(glm::cross(c - a, d - b), out) > 0.0f ? face(a, b, c, d, s) : face(d, c, b, a, s);
    }
    // A run of rubber under its cloth, from nose to wood; each end cut back by `ca`, `cb` toward its pocket.
    void cushion(glm::vec2 a, glm::vec2 b, glm::vec2 in, float ca, float cb)
    {
        const glm::vec2 way = glm::normalize(b - a), out = -in * kRubber;
        const glm::vec2 a2 = a + out - way * ca, b2 = b + out + way * cb;
        auto at = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };
        const glm::vec3 nose(in.x, 0, in.y);
        const glm::vec2 under = -in * 0.016f;
        const Skin c = baize();
        // A soft nose: three narrow faces over the edge.
        const float lift[] = {-0.0045f, -0.0015f, 0.0018f, 0.0040f}, back[] = {0.0016f, 0.0f, 0.0005f, 0.0040f};
        for (int k = 0; k < 3; ++k)
            f(at(a - in * back[k], kNose + lift[k]), at(b - in * back[k], kNose + lift[k]), at(b - in * back[k + 1], kNose + lift[k + 1]), at(a - in * back[k + 1], kNose + lift[k + 1]),
              nose + glm::vec3(0, float(k) - 0.8f, 0), c);
        f(at(a - in * back[3], kNose + lift[3]), at(b - in * back[3], kNose + lift[3]), at(b2, kTop - 0.001f), at(a2, kTop - 0.001f), {0, 1, 0}, c);
        f(at(a + under, kBed), at(b + under, kBed), at(b - in * back[0], kNose + lift[0]), at(a - in * back[0], kNose + lift[0]), nose, c);
        for (int e = 0; e < 2; ++e) {
            const glm::vec2 n = e ? b : a, w = e ? b2 : a2, along = e ? way : -way;
            const glm::vec3 look3(along.x + in.x * 0.6f, 0, along.y + in.y * 0.6f);
            f(at(n + under, kBed), at(w, kBed), at(w, kTop - 0.001f), at(n, kNose + lift[2]), look3, c);
        }
        texture = -1;
    }
    // The brass round a pocket: from its hole out to where `edge` says, over angles a0..a1.
    void casting(glm::vec2 c, float r, float a0, float a1, const std::function<glm::vec2(glm::vec2)>& edge)
    {
        constexpr int n = 40;
        for (int i = 0; i < n; ++i) {
            const float a = glm::mix(a0, a1, float(i) / n), b = glm::mix(a0, a1, float(i + 1) / n);
            const glm::vec2 da{std::cos(a), std::sin(a)}, db{std::cos(b), std::sin(b)};
            const glm::vec2 ha = c + da * r, hb = c + db * r, ea = edge(da), eb = edge(db);
            auto at = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };
            const glm::vec2 la = c + da * (r + 0.006f), lb = c + db * (r + 0.006f);
            f(at(ha, kTop - 0.004f), at(hb, kTop - 0.004f), at(lb, kTop + 0.002f), at(la, kTop + 0.002f), glm::vec3(-da.x, 1.0f, -da.y), brass());
            f(at(la, kTop + 0.002f), at(lb, kTop + 0.002f), at(eb, kTop + 0.002f), at(ea, kTop + 0.002f), {0, 1, 0}, brass());
            f(at(ea, kTop + 0.002f), at(eb, kTop + 0.002f), at(eb, kBed - 0.055f), at(ea, kBed - 0.055f), glm::vec3(da.x, 0, da.y), brass());
            f(at(ha, kTop - 0.004f), at(hb, kTop - 0.004f), at(hb, kBed - 0.060f), at(ha, kBed - 0.060f), glm::vec3(-da.x, 0, -da.y), hide());
        }
    }
    // A leather collar and a knotted net under it.
    void net(glm::vec2 c, float r)
    {
        const float y0 = kBed - 0.050f;
        turned({c.x, y0 - 0.030f, c.y}, {{r - 0.006f, 0.0f}, {r + 0.002f, 0.0f}, {r + 0.003f, 0.030f}}, hide(0.8f), 28);
        const Skin cord = cloth(look().wool, {0.62f, 0.56f, 0.42f});
        auto at = [&](float turn, float t) {
            const float rr = r * (1.0f - 0.30f * t * t) * (1.0f + 0.08f * std::sin(t * kPi));
            return glm::vec3(c.x + rr * std::cos(turn), y0 - 0.028f - 0.150f * t, c.y + rr * std::sin(turn));
        };
        constexpr int strings = 12;
        for (int s = 0; s < strings; ++s) // two sets of cords crossing make the diamonds
            for (float hand : {-1.0f, 1.0f}) {
                std::vector<glm::vec3> p;
                for (int k = 0; k <= 8; ++k)
                    p.push_back(at(float(s) * kTau / strings + hand * float(k) / 8.0f * 1.35f, float(k) / 8.0f));
                bar(p, 0.0011f, cord, 4);
            }
        std::vector<glm::vec3> hoop;
        for (int k = 0; k < 20; ++k)
            hoop.push_back(at(float(k) * kTau / 20, 1.0f));
        bar(hoop, 0.0022f, cord, 5, true);
        for (int k = 0; k < 6; ++k) { // drawn together below
            const float a = float(k) * kPi / 6;
            bar({at(a, 1.0f), glm::vec3(c.x, y0 - 0.196f, c.y), at(a + kPi, 1.0f)}, 0.0011f, cord, 4);
        }
        bar({{c.x, y0 - 0.193f, c.y}, {c.x, y0 - 0.235f, c.y}}, 0.005f, cord, 6); // a tassel
    }
    void leg(glm::vec2 c)
    {
        const glm::vec3 at(c.x, 0, c.y);
        turned(at, {{0.0f, 0.0f}, {0.074f, 0.0f}, {0.076f, 0.010f}, {0.060f, 0.022f}, {0.050f, 0.060f}, {0.046f, 0.064f}}, brass(), 32);
        for (int k = 0; k < 4; ++k) { // bolted to the deck
            const float a = (float(k) + 0.5f) * kPi * 0.5f;
            turned(at + glm::vec3(std::cos(a) * 0.064f, 0.013f, std::sin(a) * 0.064f), {{0.0075f, 0.0f}, {0.0075f, 0.007f}, {0.005f, 0.010f}, {0.0f, 0.010f}}, oldBrass(), 6, true);
        }
        turned(at, {{0.044f, 0.060f}, {0.040f, 0.075f}, {0.052f, 0.095f}, {0.055f, 0.110f}, {0.050f, 0.125f}, {0.037f, 0.135f}, {0.036f, 0.150f}}, mahogany(), 40);
        std::vector<glm::vec2> flutes;
        for (int i = 0; i < 144; ++i) {
            const float a = -float(i) * kTau / 144.0f, r = 0.049f - 0.0055f * std::pow(std::abs(std::sin(a * 8.0f)), 0.7f);
            flutes.push_back(c + r * glm::vec2(std::cos(a), std::sin(a)));
        }
        slab(flutes, 0.150f, 0.440f, mahogany(), mahogany());
        turned(at, {{0.036f, 0.440f}, {0.055f, 0.446f}, {0.057f, 0.456f}, {0.044f, 0.466f}, {0.041f, 0.474f}, {0.060f, 0.496f}, {0.069f, 0.520f}, {0.066f, 0.545f}, {0.052f, 0.560f}}, mahogany(), 40);
        block({c.x - 0.068f, 0.558f, c.y - 0.068f}, {c.x + 0.068f, 0.700f, c.y + 0.068f}, 0.006f, mahogany());
        for (float s : {-1.0f, 1.0f}) // a brass rosette on the outside
            if (s * c.x > 0) {
                const size_t first = vertexCount();
                turned({0, 0, 0}, {{0.030f, 0.0f}, {0.028f, 0.004f}, {0.016f, 0.003f}, {0.012f, 0.008f}, {0.0f, 0.009f}}, brass(), 24);
                transformFrom(first, glm::mat3(glm::rotate(glm::mat4(1.0f), -s * kPi * 0.5f, glm::vec3(0, 0, 1))), {c.x + s * 0.068f, 0.630f, c.y});
            }
    }
    void lozenge(glm::vec2 c, bool along)
    {
        const float a = 0.0125f, b = 0.0065f, y = kTop + 0.0006f;
        const glm::vec2 u = along ? glm::vec2(0, a) : glm::vec2(a, 0), v = along ? glm::vec2(b, 0) : glm::vec2(0, b);
        auto at = [&](glm::vec2 p) { return glm::vec3(p.x, y, p.y); };
        f(at(c - u), at(c - v), at(c + u), at(c + v), {0, 1, 0}, pearl());
    }
};

void bedAndRails(Maker& g)
{
    // The cloth, with a bite at every pocket. Seen from the middle each bite is in plain view, so a fan will do.
    std::vector<glm::vec2> o;
    auto bite = [&](glm::vec2 c, float r, float from, float to) {
        for (int i = 0; i <= 12; ++i) {
            const float a = glm::mix(from, to, float(i) / 12);
            o.push_back(c + r * glm::vec2(std::cos(a), std::sin(a)));
        }
    };
    const float w = kHw + 0.02f, l = kHl + 0.02f;
    // Anticlockwise seen from above: x right, z toward you.
    const glm::vec2 ne = SeaPool::pocket(1), nw = SeaPool::pocket(0), sw = SeaPool::pocket(4), se = SeaPool::pocket(5), e = SeaPool::pocket(3), wst = SeaPool::pocket(2);
    o.push_back({w, l - 0.09f});
    o.push_back({w, 0.075f});
    bite(e, 0.058f, radians(100), radians(260));
    o.push_back({w, -0.075f});
    o.push_back({w, -l + 0.09f});
    bite(ne, 0.064f, radians(80), radians(190));
    o.push_back({w - 0.09f, -l});
    o.push_back({-w + 0.09f, -l});
    bite(nw, 0.064f, radians(-10), radians(100));
    o.push_back({-w, -l + 0.09f});
    o.push_back({-w, -0.075f});
    bite(wst, 0.058f, radians(-80), radians(80));
    o.push_back({-w, 0.075f});
    o.push_back({-w, l - 0.09f});
    bite(sw, 0.064f, radians(-100), radians(10));
    o.push_back({-w + 0.09f, l});
    o.push_back({w - 0.09f, l});
    bite(se, 0.064f, radians(170), radians(280));
    g.slab(o, kBed - 0.045f, kBed, baize(), cloth(look().steel, {0.30f, 0.31f, 0.33f})); // an inch and three quarters of slate
    const Skin chalkLine = cloth(look().lacquer, {0.55f, 0.62f, 0.55f});
    for (float z : {-kHl * 0.5f, kHl * 0.5f})
        g.disc({0, kBed + 0.0004f, z}, 0.0055f, chalkLine, 16);
    g.f({-kHw, kBed + 0.0003f, kHl * 0.5f - 0.0008f}, {kHw, kBed + 0.0003f, kHl * 0.5f - 0.0008f}, {kHw, kBed + 0.0003f, kHl * 0.5f + 0.0008f}, {-kHw, kBed + 0.0003f, kHl * 0.5f + 0.0008f}, {0, 1, 0},
        cloth(look().lacquer, {0.22f, 0.42f, 0.33f}));

    const float c = SeaPool::kCornerMouth / std::sqrt(2.0f), s = SeaPool::kSideMouth * 0.5f;
    const float corner = kRubber * std::tan(radians(38)), side = kRubber * std::tan(radians(14));
    for (float x : {-1.0f, 1.0f}) {
        g.cushion({x * kHw, -kHl + c}, {x * kHw, -s}, {-x, 0}, corner, side);
        g.cushion({x * kHw, s}, {x * kHw, kHl - c}, {-x, 0}, side, corner);
        // The wood: a rail each side of the middle pocket, its arris rounded.
        for (float z : {-1.0f, 1.0f}) {
            const float z0 = std::min(z * 0.075f, z * 0.915f), z1 = std::max(z * 0.075f, z * 0.915f), a = std::min(x * kIn, x * kHalf.x), b = std::max(x * kIn, x * kHalf.x);
            g.block({a, kBed - 0.060f, z0}, {b, kTop, z1}, 0.007f, mahogany(1.15f));
            for (int k = 1; k <= 3; ++k)
                g.lozenge({x * (kIn + kHalf.x) * 0.5f, z * kHl * 0.25f * float(k)}, true);
        }
        // Blinds below: panels let in, a brass line round.
        const float px = x * 0.632f;
        g.block({std::min(px, px - x * 0.03f), 0.600f, -1.085f}, {std::max(px, px - x * 0.03f), kBed - 0.040f, 1.085f}, 0.004f, mahogany());
        for (float z : {-0.475f, 0.475f}) {
            const float q = px + x * 0.003f;
            g.block({std::min(px, q), 0.628f, z - 0.34f}, {std::max(px, q), kBed - 0.082f, z + 0.34f}, 0.002f, walnut());
            for (float y : {0.6165f, kBed - 0.0735f})
                g.bar({{px, y, z - 0.35f}, {px, y, z + 0.35f}}, 0.0022f, brass(), 6);
            for (float zz : {z - 0.35f, z + 0.35f})
                g.bar({{px, 0.6165f, zz}, {px, kBed - 0.0735f, zz}}, 0.0022f, brass(), 6);
        }
        g.bar({{px, 0.598f, -1.085f}, {px, 0.598f, 1.085f}}, 0.008f, mahogany(1.2f), 10); // a bead along the bottom
    }
    for (float z : {-1.0f, 1.0f}) {
        g.cushion({-kHw + c, z * kHl}, {kHw - c, z * kHl}, {0, -z}, corner, corner);
        const float a = std::min(z * kInZ, z * kHalf.y), b = std::max(z * kInZ, z * kHalf.y);
        g.block({-0.420f, kBed - 0.060f, a}, {0.420f, kTop, b}, 0.007f, mahogany(1.15f));
        for (int k = -1; k <= 1; ++k)
            if (k || z > 0) // the level sits in the middle of the foot rail
                g.lozenge({kHw * 0.5f * float(k), z * (kInZ + kHalf.y) * 0.5f}, false);
        const float pz = z * 1.128f;
        g.block({-0.590f, 0.600f, std::min(pz, pz - z * 0.03f)}, {0.590f, kBed - 0.040f, std::max(pz, pz - z * 0.03f)}, 0.004f, mahogany());
        const float q = pz + z * 0.003f;
        g.block({-0.40f, 0.628f, std::min(pz, q)}, {0.40f, kBed - 0.082f, std::max(pz, q)}, 0.002f, walnut());
        for (float y : {0.6165f, kBed - 0.0735f})
            g.bar({{-0.41f, y, pz}, {0.41f, y, pz}}, 0.0022f, brass(), 6);
        for (float x : {-0.41f, 0.41f})
            g.bar({{x, 0.6165f, pz}, {x, kBed - 0.0735f, pz}}, 0.0022f, brass(), 6);
        g.bar({{-0.59f, 0.598f, pz}, {0.59f, 0.598f, pz}}, 0.008f, mahogany(1.2f), 10);
    }
    // Brass at the pockets.
    for (float x : {-1.0f, 1.0f}) {
        const glm::vec2 m{x * (kHw + 0.025f), 0.0f};
        g.casting(m, 0.058f, x > 0 ? radians(-88) : radians(92), x > 0 ? radians(88) : radians(268), [&](glm::vec2 d) {
            const float tx = (kHalf.x + 0.002f - std::abs(m.x)) / std::max(std::abs(d.x), 1e-4f), tz = 0.0755f / std::max(std::abs(d.y), 1e-4f);
            return m + d * std::min(tx, tz);
        });
        g.net(m, 0.058f);
        for (float z : {-1.0f, 1.0f}) {
            const glm::vec2 c2{x * (kHw + 0.015f), z * (kHl + 0.015f)};
            const float mid = std::atan2(z, x);
            g.casting(c2, 0.064f, mid - radians(131), mid + radians(131), [&](glm::vec2 d) {
                const float round = 0.055f;
                // Out to the wood's end one way, the table's rounded corner the other.
                const glm::vec2 hi{kHalf.x + 0.002f, kHalf.y + 0.002f}, lo{0.4195f, 0.9145f}, p{std::abs(c2.x), std::abs(c2.y)}, e{d.x * x, d.y * z};
                float t = 1e9f;
                if (std::abs(e.x) > 1e-4f)
                    t = std::min(t, ((e.x > 0 ? hi.x : lo.x) - p.x) / e.x);
                if (std::abs(e.y) > 1e-4f)
                    t = std::min(t, ((e.y > 0 ? hi.y : lo.y) - p.y) / e.y);
                const glm::vec2 q = p + e * t, k = hi - round;
                if (q.x > k.x && q.y > k.y) { // onto the round
                    const glm::vec2 v = p - k;
                    const float b = glm::dot(v, e), disc = b * b - glm::dot(v, v) + round * round;
                    if (disc > 0.0f)
                        t = std::min(t, -b + std::sqrt(disc));
                }
                const glm::vec2 end = p + e * t;
                return glm::vec2(end.x * x, end.y * z);
            });
            g.net(c2, 0.062f);
        }
    }
    for (float x : {-1.0f, 1.0f})
        for (float z : {-1.0f, 0.0f, 1.0f})
            g.leg({x * (z == 0.0f ? 0.545f : 0.535f), z * 1.025f});
    // The level let into the foot rail, so a man can see what he's playing.
    g.block({-0.072f, kTop - 0.002f, kLevel.z - 0.016f}, {0.072f, kTop + 0.003f, kLevel.z + 0.016f}, 0.002f, brass());
    g.ellipsoid(kLevel - glm::vec3(0, 0.003f, 0), {0.052f, 0.007f, 0.0085f}, {0.30f, 0.62f, 0.10f}, Material::Gem, 24, 12);
    for (float x : {-0.009f, 0.009f})
        g.block({x - 0.0006f, kLevel.y - 0.002f, kLevel.z - 0.0092f}, {x + 0.0006f, kLevel.y + 0.0050f, kLevel.z + 0.0092f}, 0.0002f, gunmetal());
}

// What stands about: chalk, the rack on the wall, a canvas dodger lashed to the ship's rail, the beads' wires.
void round(Maker& g)
{
    for (const auto& [x, z, a] : {std::tuple{0.606f, 0.62f, 0.4f}, std::tuple{-0.600f, -0.36f, 1.1f}}) {
        const size_t first = g.vertexCount();
        g.block({-0.0105f, 0, -0.0105f}, {0.0105f, 0.019f, 0.0105f}, 0.0012f, cloth(look().plaster, {0.10f, 0.26f, 0.50f}));
        g.turned({0, 0.0191f, 0}, {{0.0068f, 0.0f}, {0.0f, -0.0035f}}, cloth(look().plaster, {0.05f, 0.15f, 0.32f}), 14);
        g.transformFrom(first, yawed(a), {x, kTop + 0.0004f, z});
    }
    // The rack: four cues against the deckhouse, short ones among them for the tight side.
    const float wall = -1.158f, zr = -1.95f;
    g.block({wall, 0.30f, zr - 0.24f}, {wall + 0.10f, 0.36f, zr + 0.24f}, 0.006f, mahogany());
    g.block({wall, 1.18f, zr - 0.24f}, {wall + 0.05f, 1.25f, zr + 0.24f}, 0.006f, mahogany());
    for (float y : {0.33f, 1.215f})
        for (float z : {-0.21f, 0.21f})
            g.ellipsoid({wall + (y > 1 ? 0.052f : 0.102f), y, zr + z}, glm::vec3(0.007f, 0.007f, 0.007f), {0.88f, 0.68f, 0.36f}, Material::Metal, 10, 6);
    for (int k = 0; k < 4; ++k) {
        const float z = zr + (float(k) - 1.5f) * 0.105f, len = k == 2 ? 1.02f : kCue;
        if (k == 1)
            continue; // his is out
        const glm::vec3 butt{wall + 0.055f, 0.362f, z}, tip{wall + 0.036f, 0.362f + len, z};
        g.bar({butt, glm::mix(butt, tip, 0.28f)}, 0.0145f, mahogany(0.7f), 12);
        g.bar({glm::mix(butt, tip, 0.28f), glm::mix(butt, tip, 0.31f)}, 0.0140f, brass(), 12);
        g.bar({glm::mix(butt, tip, 0.31f), glm::mix(butt, tip, 0.65f)}, 0.0115f, cloth(look().lacquer, {0.66f, 0.44f, 0.20f}), 12);
        g.bar({glm::mix(butt, tip, 0.65f), glm::mix(butt, tip, 0.985f)}, 0.0080f, cloth(look().lacquer, {0.70f, 0.49f, 0.24f}), 12);
        g.bar({glm::mix(butt, tip, 0.985f), tip}, 0.0066f, ivory(), 10);
        g.bar({{wall + 0.05f, 1.215f, z - 0.02f}, {wall + 0.062f, 1.215f, z}, {wall + 0.05f, 1.215f, z + 0.02f}}, 0.0028f, brass(), 6);
    }
    // The dodger: canvas along the rail to keep the spray off the cloth.
    const float rail = 1.150f, z0 = -1.9f, z1 = 1.9f;
    constexpr int n = 46;
    const Skin canvas = cloth(look().wool, {0.74f, 0.71f, 0.60f}), dark = cloth(look().wool, {0.52f, 0.50f, 0.43f}), rope = cloth(look().wool, {0.66f, 0.56f, 0.38f});
    auto at = [&](int i, int j) {
        const float u = float(i) / n, v = float(j) / 6, bay = std::abs(std::sin(u * kPi * 5.0f)); // lashed at every stanchion, belly between
        return glm::vec3(rail - 0.030f * bay * std::sin(v * kPi) - 0.004f * std::sin(u * 71.0f + v * 5.0f), glm::mix(0.10f, 0.93f + 0.018f * (1.0f - bay), v), glm::mix(z0, z1, u));
    };
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < 6; ++j) {
            g.f(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), {-1, 0, 0}, j == 5 ? dark : canvas);
            g.f(at(i, j) + glm::vec3(0.002f, 0, 0), at(i + 1, j) + glm::vec3(0.002f, 0, 0), at(i + 1, j + 1) + glm::vec3(0.002f, 0, 0), at(i, j + 1) + glm::vec3(0.002f, 0, 0), {1, 0, 0}, dark);
        }
    for (int i = 1; i < 24; ++i) { // eyelets, and a line rove through them round the rail
        const float z = glm::mix(z0, z1, float(i) / 24);
        std::vector<glm::vec3> eye;
        for (int k = 0; k < 12; ++k)
            eye.push_back({rail - 0.008f, 0.900f + 0.011f * std::cos(float(k) * kTau / 12), z + 0.011f * std::sin(float(k) * kTau / 12)});
        g.bar(eye, 0.0030f, brass(), 6, true);
        const float zn = glm::mix(z0, z1, float(i + 1) / 24);
        g.bar({{rail - 0.010f, 0.900f, z}, {rail - 0.022f, 0.960f, glm::mix(z, zn, 0.3f)}, {rail + 0.030f, 1.036f, glm::mix(z, zn, 0.5f)}, {rail + 0.070f, 0.980f, glm::mix(z, zn, 0.7f)}, {rail + 0.010f, 0.900f, zn}}, 0.0042f, rope, 6);
    }
    // Two wires across the deck for the beads.
    for (float y : {2.33f, 2.42f})
        g.bar({{-1.165f, y, -2.05f}, {1.13f, y, -2.05f}}, 0.0022f, gunmetal(), 6);
    for (float x : {-1.150f, 1.125f})
        g.block({x - 0.015f, 2.27f, -2.075f}, {x + 0.015f, 2.48f, -2.025f}, 0.004f, brass());
    g.bar({{1.125f, 2.48f, -2.05f}, {1.125f, 3.62f, -2.05f}}, 0.009f, brass(), 8);
}

void lamp(Maker& g)
{
    // Three green shades on a brass bar, hung on two rods.
    const float y = -kLampDrop;
    const Skin green = cloth(look().lacquer, {0.020f, 0.115f, 0.055f}), white = cloth(look().lacquer, {0.86f, 0.83f, 0.74f});
    for (float z : {-0.32f, 0.32f}) {
        g.turned({0, -0.028f, z}, {{0.0f, 0.0f}, {0.020f, 0.004f}, {0.042f, 0.022f}, {0.044f, 0.028f}}, brass(), 24);
        g.bar({{0, -0.02f, z}, {0, y + 0.10f, z}}, 0.0055f, brass(), 10);
    }
    g.bar({{0, y + 0.10f, -0.74f}, {0, y + 0.10f, 0.74f}}, 0.011f, brass(), 14);
    for (float z : {-0.75f, 0.75f})
        g.ellipsoid({0, y + 0.10f, z}, glm::vec3(0.020f), {0.88f, 0.68f, 0.36f}, Material::Metal, 16, 10);
    for (float z : {-0.60f, 0.0f, 0.60f}) {
        const glm::vec3 c{0, y - 0.10f, z};
        g.turned(c, {{0.160f, 0.0f}, {0.158f, 0.006f}, {0.120f, 0.060f}, {0.072f, 0.108f}, {0.036f, 0.130f}, {0.028f, 0.150f}}, green, 48);
        g.turned(c + glm::vec3(0, 0.147f, 0), {{0.029f, 0.0f}, {0.031f, 0.010f}, {0.016f, 0.026f}, {0.012f, 0.050f}}, brass(), 24);
        g.turned(c - glm::vec3(0, 0.003f, 0), {{0.157f, 0.0f}, {0.161f, 0.0f}, {0.162f, 0.004f}, {0.158f, 0.008f}}, brass(), 48);
        // Inside, enamelled white, facing down and in.
        const glm::vec2 in[] = {{0.156f, 0.002f}, {0.118f, 0.057f}, {0.070f, 0.105f}, {0.030f, 0.126f}};
        for (int k = 0; k < 3; ++k)
            for (int i = 0; i < 40; ++i) {
                const float a = float(i) * kTau / 40, b = float(i + 1) * kTau / 40;
                auto at = [&](glm::vec2 p, float t) { return c + glm::vec3(p.x * std::cos(t), p.y, p.x * std::sin(t)); };
                g.f(at(in[k], a), at(in[k], b), at(in[k + 1], b), at(in[k + 1], a), {-std::cos(a), -0.6f, -std::sin(a)}, white);
            }
        g.ellipsoid(c + glm::vec3(0, 0.060f, 0), {0.030f, 0.040f, 0.030f}, {7.0f, 5.2f, 3.2f}, Material::Emissive, 18, 12);
    }
}

// The door to the deck. x: the wall's face; way: +1 looks out to sea, -1 into the hall.
void doorFace(Maker& g, float x, float way, float sill)
{
    const bool sea = way > 0;
    constexpr float w = 0.44f, h = 2.02f;
    const Skin frame = sea ? cloth(look().plaster, {0.70f, 0.69f, 0.64f}) : mahogany(1.1f), leaf = sea ? cloth(look().parquet, {0.55f, 0.42f, 0.30f}) : cloth(look().panelling, {1.0f, 0.85f, 0.75f});
    auto box = [&](float d0, float d1, float y0, float y1, float z0, float z1, float bevel, const Skin& s) {
        g.block({std::min(x + way * d0, x + way * d1), sill + y0, z0}, {std::max(x + way * d0, x + way * d1), sill + y1, z1}, bevel, s);
    };
    for (float z : {-1.0f, 1.0f})
        box(-0.02f, 0.085f, 0.0f, h + 0.10f, std::min(z * w, z * (w + 0.10f)), std::max(z * w, z * (w + 0.10f)), 0.010f, frame);
    box(-0.02f, 0.085f, h, h + 0.10f, -w, w, 0.010f, frame);
    box(-0.02f, 0.115f, 0.0f, sea ? 0.13f : 0.03f, -w, w, 0.008f, brass()); // a coaming, against the green ones
    box(0.0f, 0.055f, 0.03f, h, -w + 0.004f, w - 0.004f, 0.004f, leaf);
    // Two sunk panels below and a round light above.
    for (float z : {-0.20f, 0.20f})
        box(0.050f, 0.062f, 0.38f, 0.96f, z - 0.155f, z + 0.155f, 0.008f, sea ? cloth(look().parquet, {0.48f, 0.36f, 0.26f}) : walnut());
    box(0.052f, 0.060f, 0.14f, 0.32f, -0.40f, 0.40f, 0.002f, brass());
    std::vector<glm::vec3> ring, bolts;
    for (int i = 0; i < 40; ++i) {
        const float a = float(i) * kTau / 40;
        ring.push_back({x + way * 0.062f, sill + 1.50f + 0.185f * std::cos(a), 0.185f * std::sin(a)});
    }
    g.bar(ring, 0.022f, brass(), 10, true);
    for (int i = 0; i < 8; ++i)
        g.ellipsoid({x + way * 0.080f, sill + 1.50f + 0.187f * std::cos(float(i) * kPi / 4), 0.187f * std::sin(float(i) * kPi / 4)}, glm::vec3(0.008f), {0.88f, 0.68f, 0.36f}, Material::Metal, 8, 6);
    const glm::vec3 mid{x + way * 0.058f, sill + 1.50f, 0.0f};
    const Skin pane = sea ? glow({0.42f, 0.27f, 0.13f}) : metal({0.10f, 0.13f, 0.16f}, 0.06f); // the hall's light, or the night
    for (size_t i = 0; i < ring.size(); ++i) {
        const glm::vec3 a = ring[i], b = ring[(i + 1) % ring.size()];
        g.f(mid, {mid.x, a.y, a.z}, {mid.x, b.y, b.z}, mid, {way, 0, 0}, pane);
    }
    // Lever, plate and hinges.
    const float hz = sea ? -0.36f : 0.36f;
    box(0.055f, 0.062f, 0.94f, 1.16f, hz - 0.028f, hz + 0.028f, 0.003f, brass());
    g.bar({{x + way * 0.06f, sill + 1.08f, hz}, {x + way * 0.115f, sill + 1.08f, hz}, {x + way * 0.118f, sill + 1.075f, hz * 0.62f}}, 0.0095f, brass(), 10);
    for (float y : {0.30f, 1.02f, 1.74f})
        g.bar({{x + way * 0.066f, sill + y - 0.055f, -hz * 1.19f}, {x + way * 0.066f, sill + y + 0.055f, -hz * 1.19f}}, 0.011f, brass(), 10);
    if (!sea)
        return;
    // A caged lamp over it.
    const glm::vec3 l{x + 0.11f, sill + 2.34f, 0.0f};
    g.bar({{x, l.y + 0.06f, 0}, {l.x, l.y + 0.06f, 0}}, 0.012f, brass(), 10);
    g.turned(l + glm::vec3(0, 0.02f, 0), {{0.052f, 0.0f}, {0.054f, 0.020f}, {0.030f, 0.045f}, {0.0f, 0.050f}}, brass(), 24);
    g.ellipsoid(l - glm::vec3(0, 0.035f, 0), {0.038f, 0.055f, 0.038f}, {3.6f, 2.6f, 1.5f}, Material::Emissive, 18, 12);
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 o{std::cos(float(k) * kPi / 4), 0, std::sin(float(k) * kPi / 4)};
        g.bar({l + o * 0.050f + glm::vec3(0, 0.02f, 0), l + o * 0.053f - glm::vec3(0, 0.05f, 0), l + o * 0.030f - glm::vec3(0, 0.098f, 0), l - o * 0.030f - glm::vec3(0, 0.098f, 0), l - o * 0.053f - glm::vec3(0, 0.05f, 0), l - o * 0.050f + glm::vec3(0, 0.02f, 0)}, 0.0028f, brass(), 6);
    }
}

// A ball: ivory, all colour (1 to 8) or a band of it (9 to 15), and its number twice.
void ball(Maker& g, int n, const redline::Font& font)
{
    static const glm::vec3 kDye[8] = {{0.90f, 0.56f, 0.02f}, {0.010f, 0.035f, 0.32f}, {0.62f, 0.012f, 0.012f}, {0.085f, 0.012f, 0.20f},
                                      {0.86f, 0.17f, 0.008f}, {0.006f, 0.15f, 0.045f}, {0.17f, 0.010f, 0.016f}, {0.008f, 0.008f, 0.009f}};
    const glm::vec3 ivoryTone{0.80f, 0.75f, 0.60f}, dye = n ? kDye[(n - 1) % 8] : ivoryTone;
    auto point = [&](const glm::vec3& d, const glm::vec3& c, float r) {
        redline::Vertex v{};
        v.position = d * r;
        v.normal = d;
        v.color = c;
        v.material = float(Material::Paint);
        v.layer = -1.0f;
        return g.vertex(v);
    };
    // Rings from pole to pole; the band's edges get a ring of each colour.
    std::vector<std::pair<float, bool>> rings; // height, dyed
    constexpr float band = 0.50f;
    const bool stripe = n >= 9;
    constexpr int V = 24, U = 48;
    for (int j = 0; j <= V; ++j) {
        const float h = std::cos(kPi * float(j) / V);
        rings.push_back({h, stripe ? std::abs(h) < band : n > 0});
    }
    if (stripe)
        for (float h : {band, -band})
            for (bool d : {false, true})
                rings.push_back({h, d});
    std::sort(rings.begin(), rings.end(), [&](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.first > 0 ? a.second < b.second : a.second > b.second; });
    uint32_t last = 0;
    for (size_t j = 0; j < rings.size(); ++j) {
        const float y = rings[j].first, r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        uint32_t first = 0;
        for (int i = 0; i <= U; ++i) {
            const float a = float(i) * kTau / U;
            const uint32_t v = point({r * std::cos(a), y, r * std::sin(a)}, rings[j].second ? dye : ivoryTone, kR);
            if (i == 0)
                first = v;
        }
        for (uint32_t i = 0; j && i < U; ++i) {
            g.addTriangle(last + i, last + i + 1, first + i + 1);
            g.addTriangle(last + i, first + i + 1, first + i);
        }
        last = first;
    }
    if (n == 0) { // six red spots, so you can see it turn
        for (int k = 0; k < 6; ++k) {
            glm::vec3 d(0.0f);
            d[k / 2] = k % 2 ? -1.0f : 1.0f;
            const glm::vec3 u(d.y, d.z, d.x), w = glm::cross(d, u);
            const uint32_t c = point(d, {0.55f, 0.02f, 0.02f}, kR * 1.0012f);
            for (int i = 0; i < 16; ++i)
                point(glm::normalize(d + 0.075f * (u * std::cos(float(i) * kTau / 16) + w * std::sin(float(i) * kTau / 16))), {0.55f, 0.02f, 0.02f}, kR * 1.0008f);
            for (uint32_t i = 0; i < 16; ++i)
                g.addTriangle(c, c + 1 + i, c + 1 + (i + 1) % 16);
        }
        return;
    }
    // The number in its circle, painted fine and laid on as coloured corners.
    constexpr int kPx = 96, kRings = 26, kAround = 72;
    Canvas art(kPx, kPx, glm::vec3(1.0f));
    art.text(font, std::to_string(n), glm::vec2(kPx * 0.5f), n > 9 ? 40.0f : 50.0f, {glm::vec3(0.0f)}, 0.0f, n > 9 ? 0.86f : 1.0f);
    if (n == 6 || n == 9)
        art.rect({kPx * 0.33f, kPx * 0.81f}, {kPx * 0.67f, kPx * 0.86f}, {glm::vec3(0.0f)});
    for (float side : {-1.0f, 1.0f}) {
        uint32_t before = 0;
        for (int j = 0; j <= kRings; ++j) {
            const float t = float(j) / kRings, a = t * 0.46f; // radians across the ball
            uint32_t first = 0;
            for (int i = 0; i <= kAround; ++i) {
                const float b = float(i) * kTau / kAround;
                const glm::vec2 p{t * std::cos(b), t * std::sin(b)};
                const float px = (0.5f + 0.5f * p.x) * (kPx - 1), py = (0.5f - 0.5f * p.y) * (kPx - 1);
                const int x = std::clamp(int(px), 0, kPx - 2), y = std::clamp(int(py), 0, kPx - 2);
                const float fx = px - float(x), fy = py - float(y);
                const float white = glm::mix(glm::mix(art.at(x, y).x, art.at(x + 1, y).x, fx), glm::mix(art.at(x, y + 1).x, art.at(x + 1, y + 1).x, fx), fy);
                const glm::vec3 d{side * std::cos(a), std::sin(a) * std::sin(b), -side * std::sin(a) * std::cos(b)};
                const uint32_t v = point(d, glm::mix(glm::vec3(0.012f), ivoryTone * 1.06f, white), kR * (1.0f + 0.0012f * (1.0f - t * t * t * t)));
                if (i == 0)
                    first = v;
            }
            for (uint32_t i = 0; j && i < kAround; ++i) {
                g.addTriangle(before + i, first + i, first + i + 1);
                g.addTriangle(before + i, first + i + 1, before + i + 1);
            }
            before = first;
        }
    }
}
} // namespace

Things::Things()
{
    auto make = [](auto&& build) {
        Maker g;
        build(g);
        return std::make_unique<redline::Mesh>(g.data());
    };
    table = make([](Maker& g) {
        bedAndRails(g);
        round(g);
    });
    door = make([](Maker& g) {
        doorFace(g, 11.0f, -1.0f, 0.0f);
        doorFace(g, 11.555f, 1.0f, -0.05f);
    });
    lamp = make(pool::lamp);
    triangle = make([](Maker& g) {
        // Round five rows, rounded at the corners, lying on the cloth.
        const float gap = kR * 1.03f + 0.006f;
        const glm::vec2 foot = SeaPool::footSpot(), apex = foot, left = foot + glm::vec2(-4, -4 * std::sqrt(3.0f)) * kR, right = foot + glm::vec2(4, -4 * std::sqrt(3.0f)) * kR;
        std::vector<glm::vec3> p;
        const std::pair<glm::vec2, float> corner[] = {{apex, 90.0f}, {left, 210.0f}, {right, 330.0f}};
        for (const auto& [c, mid] : corner)
            for (int k = 0; k <= 8; ++k) {
                const float a = radians(mid - 60.0f + 15.0f * float(k));
                p.push_back({c.x + gap * std::cos(a), 0.0f, c.y + gap * std::sin(a)});
            }
        for (float y : {0.007f, 0.018f, 0.029f}) {
            auto q = p;
            for (glm::vec3& v : q)
                v.y = y;
            g.bar(q, 0.0072f, y > 0.01f && y < 0.02f ? mahogany(1.3f) : mahogany(), 8, true);
        }
    });
    cue = make([](Maker& g) {
        auto run = [&](float a, float b, float r0, float r1, const Skin& s) {
            constexpr int n = 18;
            for (int i = 0; i < n; ++i) {
                const float t = float(i) * kTau / n, u = float(i + 1) * kTau / n;
                const glm::vec3 da{std::cos(t), std::sin(t), 0}, db{std::cos(u), std::sin(u), 0};
                const uint32_t q = g.put(da * r0 + glm::vec3(0, 0, a), da, s, {t * 0.01f, a});
                g.put(db * r0 + glm::vec3(0, 0, a), db, s, {u * 0.01f, a});
                g.put(db * r1 + glm::vec3(0, 0, b), db, s, {u * 0.01f, b});
                g.put(da * r1 + glm::vec3(0, 0, b), da, s, {t * 0.01f, b});
                g.addTriangle(q, q + 1, q + 2);
                g.addTriangle(q, q + 2, q + 3);
            }
        };
        run(0.0f, 0.004f, 0.0052f, 0.0062f, cloth(look().plaster, {0.10f, 0.24f, 0.46f}));
        run(0.004f, 0.026f, 0.0063f, 0.0065f, ivory());
        run(0.026f, 0.76f, 0.0065f, 0.0105f, cloth(look().lacquer, {0.70f, 0.49f, 0.24f}));
        run(0.76f, 0.785f, 0.0110f, 0.0112f, brass());
        run(0.785f, 1.03f, 0.0112f, 0.0130f, mahogany(0.7f));
        run(1.03f, 1.36f, 0.0132f, 0.0146f, cloth(look().wool, {0.16f, 0.20f, 0.18f})); // Irish linen wrap
        run(1.36f, kCue - 0.012f, 0.0146f, 0.0152f, mahogany(0.7f));
        run(kCue - 0.012f, kCue, 0.0152f, 0.0130f, cloth(look().leather, glm::vec3(0.2f)));
    });
    bubble = make([](Maker& g) { g.ellipsoid({0, 0, 0}, {0.0085f, 0.0022f, 0.0045f}, {0.86f, 0.95f, 0.62f}, Material::Gem, 16, 8); });
    dot = make([](Maker& g) { g.disc({0, 0, 0}, 0.0034f, glow({0.85f, 0.78f, 0.55f}), 12); });
    ring = make([](Maker& g) { g.turned({0, 0, 0}, {{kR - 0.0016f, 0.0f}, {kR, 0.0f}, {kR, 0.0008f}, {kR - 0.0016f, 0.0008f}}, glow({0.85f, 0.78f, 0.55f}), 36); });
    for (int k = 0; k < 2; ++k)
        bead[k] = make([k](Maker& g) { // boxwood, and ebony for him
            const size_t first = g.vertexCount();
            g.turned({0, -0.016f, 0}, {{0.004f, 0.0f}, {0.017f, 0.004f}, {0.025f, 0.012f}, {0.026f, 0.016f}, {0.025f, 0.020f}, {0.017f, 0.028f}, {0.004f, 0.032f}},
                     cloth(look().lacquer, k ? glm::vec3(0.035f, 0.022f, 0.016f) : glm::vec3(0.62f, 0.40f, 0.14f)), 24);
            g.transformFrom(first, glm::mat3(glm::rotate(glm::mat4(1.0f), kPi * 0.5f, glm::vec3(0, 0, 1))), glm::vec3(0.0f));
        });
    const art::Fonts fonts;
    for (int n = 0; n < SeaPool::kBalls; ++n)
        balls[n] = make([&](Maker& g) { ball(g, n, fonts.sans); });
}

} // namespace deck::pool
