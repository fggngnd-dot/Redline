#include "destruction/BlastMarks.h"
#include "destruction/Craters.h"

#include "destruction/Blast.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <glm/geometric.hpp>
#include <functional>
#include <memory>

namespace sandbox::destruction {

using redline::Material;

namespace {

constexpr float kPi = 3.14159265f;

uint32_t next(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(next(s) & 0xFFFFFF) / float(0xFFFFFF); }

// The fireball's reach (m): about 1.5-2 x the cube root of the charge, plus a little for a car's burning fuel.
float fireballRadius(float kg) { return 1.0f + 1.9f * std::cbrt(std::max(kg, 0.01f)); }

// How big a card can lie flat on the surface hit at `p` (normal `n`), from
// `want` down to half of it: every corner must land on the same face, so a
// mark never hangs off a lamp post, a sill or a building's corner. 0 = none.
float fitCard(const BlastMarks::Cast& cast, const glm::vec3& p, const glm::vec3& n, float want, float angle, float tolerance = 0.06f,
              float smallest = 0.45f)
{
    const glm::vec3 helper = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 a = glm::normalize(glm::cross(helper, n)), b = glm::cross(n, a);
    const float c = std::cos(angle), s = std::sin(angle);
    const glm::vec3 ra = a * c + b * s, rb = -a * s + b * c;
    for (float size = want; size >= want * smallest; size *= 0.7f) {
        const float h = size * 0.5f * 0.85f; // a little inside the card's corners (its edge fades out)
        bool ok = true;
        for (int k = 0; k < 4 && ok; ++k) {
            const glm::vec3 q = p + ra * ((k & 1) ? h : -h) + rb * ((k & 2) ? h : -h);
            const redline::physics::RayHit r = cast(q + n * 0.25f, q - n * 0.25f);
            ok = r.hit && glm::dot(glm::normalize(r.normal), n) > (tolerance > 0.1f ? 0.75f : 0.9f) && std::abs(glm::dot(r.point - p, n)) < tolerance;
        }
        if (ok)
            return size;
    }
    return 0.0f;
}

} // namespace

void BlastMarks::add(const BlastMark& m)
{
    // A new mark over one of its own kind nearby replaces it (no stacking).
    for (BlastMark& o : m_marks)
        if (o.kind == m.kind && glm::length(o.position - m.position) < 0.45f * std::max(o.size, m.size) &&
            glm::dot(o.normal, m.normal) > 0.8f) {
            if (m.size >= o.size)
                o = m;
            else
                o.age = 0.0f;
            return;
        }
    if (m_marks.size() >= kMaxMarks)
        m_marks.erase(m_marks.begin());
    m_marks.push_back(m);
}

void BlastMarks::blast(const glm::vec3& centre, float tntKg, bool highExplosive, const Cast& cast)
{
    if (tntKg <= 0.0f || !cast)
        return;
    const float fire = fireballRadius(tntKg);
    const float reach = std::clamp(rangeForKpa(tntKg, highExplosive ? 12.0f : 25.0f), fire + 1.0f, 45.0f);
    const float spallKpa = 140.0f; // render and brick faces come off (close-in)
    const size_t before = m_marks.size();
    // A fan of rays: 24 around at a few elevations, and straight down.
    const float elevations[] = {-0.6f, -0.25f, 0.08f, 0.4f, 0.8f};
    for (float el : elevations)
        for (int a = 0; a < 24; ++a) {
            const float az = 2.0f * kPi * (float(a) + unit(m_seed) * 0.6f) / 24.0f;
            const glm::vec3 dir{std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el)};
            const redline::physics::RayHit h = cast(centre, centre + dir * reach);
            if (!h.hit)
                continue;
            const float d = glm::length(h.point - centre);
            const glm::vec3 n = glm::normalize(h.normal);
            if (glm::dot(n, -dir) < 0.2f)
                continue; // grazing: no mark worth drawing
            if (onLiveBuilding && onLiveBuilding(h.point))
                continue;
            const float kpa = overpressureKpa(tntKg, d);
            BlastMark m;
            m.position = h.point;
            m.normal = n;
            m.angle = unit(m_seed) * 2.0f * kPi;
            if (d < fire) {
                // Soot where the fireball licked: biggest straight in front, fading with distance.
                m.kind = MarkKind::Scorch;
                m.size = std::clamp((fire - d * 0.6f) * 1.4f, 0.8f, 9.0f) * (0.7f + 0.6f * unit(m_seed));
                {
                    // Turned so the soot's streaks (+u on its card, see cards()) run away from the blast.
                    const glm::vec3 helper = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
                    const glm::vec3 ca = glm::normalize(glm::cross(helper, n)), cb = glm::cross(n, ca);
                    const glm::vec3 out = h.point - centre;
                    m.angle = std::atan2(glm::dot(out, cb), glm::dot(out, ca)) + (unit(m_seed) - 0.5f) * 0.5f;
                }
                m.tint = glm::vec3(0.9f + 0.1f * unit(m_seed));
                // Soot lies over kerbs and yard edges (it's soft-edged), so it only needs a roughly flat patch.
                if ((m.size = fitCard(cast, m.position, n, m.size, m.angle, 0.22f, 0.25f)) > 0.0f)
                    add(m);
            }
            if (kpa > spallKpa && std::abs(n.y) < 0.7f) {
                m.kind = MarkKind::Spall;
                m.size = std::clamp(0.4f + std::sqrt(kpa / spallKpa) * 0.5f, 0.4f, 2.2f);
                m.tint = glm::vec3(0.62f, 0.55f, 0.5f); // broken render, brick dust (lighter than the face, not white)
                m.angle = unit(m_seed) * 2.0f * kPi;
                if ((m.size = fitCard(cast, m.position, n, m.size, m.angle)) > 0.0f)
                    add(m);
            }
            if (kpa > 40.0f && std::abs(n.y) < 0.7f && unit(m_seed) < 0.5f) {
                m.kind = MarkKind::Cracks;
                m.size = std::clamp(0.8f + std::sqrt(kpa / 40.0f) * 0.6f, 0.8f, 3.0f);
                m.tint = glm::vec3(1.0f);
                m.angle = unit(m_seed) * 2.0f * kPi;
                if ((m.size = fitCard(cast, m.position, n, m.size, m.angle)) > 0.0f)
                    add(m);
            }
        }
    // Fragments: a grenade's or warhead's casing goes out as hundreds of bits,
    // pocking every wall and the street round it (a few metres to ~20).
    if (highExplosive) {
        const int rays = std::clamp(int(30.0f + 40.0f * std::cbrt(tntKg)), 30, 120);
        const float fragReach = std::clamp(15.0f * std::cbrt(tntKg / 0.25f), 8.0f, 35.0f);
        for (int i = 0; i < rays; ++i) {
            const float az = unit(m_seed) * 2.0f * kPi;
            const float el = std::asin(std::clamp(unit(m_seed) * 1.3f - 0.75f, -1.0f, 1.0f));
            const glm::vec3 dir{std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el)};
            const redline::physics::RayHit h = cast(centre, centre + dir * fragReach);
            if (!h.hit || (onLiveBuilding && onLiveBuilding(h.point)))
                continue;
            BlastMark m;
            m.kind = MarkKind::Pocks;
            m.position = h.point;
            m.normal = glm::normalize(h.normal);
            m.size = 0.45f + 0.5f * unit(m_seed);
            m.angle = unit(m_seed) * 2.0f * kPi;
            m.tint = glm::vec3(1.0f);
            if ((m.size = fitCard(cast, m.position, m.normal, m.size, m.angle)) > 0.0f)
                add(m);
        }
    }
    if (std::getenv("REDLINE_MARKS_LOG"))
        std::fprintf(stderr, "[marks] blast %.2f kg at %.1f %.1f %.1f: %zu -> %zu marks\n", tntKg, centre.x, centre.y, centre.z, before, m_marks.size());
    ++m_version;
}

void BlastMarks::step(float dt, const glm::vec3& viewer)
{
    bool gone = false;
    for (BlastMark& m : m_marks)
        m.age += dt;
    const size_t n = m_marks.size();
    m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(),
                                 [&](const BlastMark& m) { return m.age > kLife && glm::length(m.position - viewer) > 90.0f; }),
                  m_marks.end());
    gone = m_marks.size() != n;
    if (gone)
        ++m_version;
}

void BlastMarks::prune()
{
    if (!onLiveBuilding)
        return;
    const size_t n = m_marks.size();
    m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(), [&](const BlastMark& m) { return onLiveBuilding(m.position); }),
                  m_marks.end());
    if (m_marks.size() != n)
        ++m_version;
}

void BlastMarks::clear()
{
    m_marks.clear();
    ++m_version;
}

void BlastMarks::cards(const std::vector<BlastMark>& marks, int layer, const glm::vec3& origin, redline::MeshData& out,
                       const std::vector<GroundCrater>* craters)
{
    for (const BlastMark& m : marks) {
        const glm::vec3 n = m.normal;
        const glm::vec3 helper = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        glm::vec3 a = glm::normalize(glm::cross(helper, n));
        glm::vec3 b = glm::cross(n, a);
        const float c = std::cos(m.angle), s = std::sin(m.angle);
        const glm::vec3 ra = a * c + b * s, rb = -a * s + b * c;
        const float h = m.size * 0.5f;
        // Cards stack at slightly different heights off the surface by kind (soot under spall under pocks).
        const glm::vec3 p = m.position - origin + n * (0.012f + 0.003f * float(int(m.kind)));
        const int cell = int(m.kind);
        const float inset = 2.0f / 1024.0f;
        const float u0 = float(cell % 2) * 0.5f + inset, u1 = float(cell % 2 + 1) * 0.5f - inset;
        const float v0 = float(cell / 2) * 0.5f + inset, v1 = float(cell / 2 + 1) * 0.5f - inset;
        // On the ground over a crater: a grid of little cards that follows its
        // rim and leaves the hole bare.
        std::vector<const GroundCrater*> under;
        if (craters && n.y > 0.7f)
            for (const GroundCrater& g : *craters)
                if (glm::length(glm::vec2(m.position.x, m.position.z) - g.centre) < craterReach(g) + h * 1.42f)
                    under.push_back(&g);
        const int grid = under.empty() ? 1 : 14;
        for (int gy = 0; gy < grid; ++gy)
            for (int gx = 0; gx < grid; ++gx) {
                const float s0 = float(gx) / float(grid), s1 = float(gx + 1) / float(grid);
                const float t0 = float(gy) / float(grid), t1 = float(gy + 1) / float(grid);
                const glm::vec2 st[4] = {{s0, t0}, {s1, t0}, {s1, t1}, {s0, t1}};
                glm::vec3 corners[4];
                bool hole = false;
                for (int k = 0; k < 4; ++k) {
                    corners[k] = p + ra * (h * (st[k].x * 2.0f - 1.0f)) + rb * (h * (st[k].y * 2.0f - 1.0f));
                    const glm::vec2 w{corners[k].x + origin.x, corners[k].z + origin.z};
                    for (const GroundCrater* g : under) {
                        bool inside = false;
                        const float drop = craterDrop(*g, w, &inside);
                        if ((inside && g->stage != GroundCrater::Stage::Patched) || underPlates(*g, w))
                            hole = true;
                        if (glm::length(w - g->centre) < craterReach(*g))
                            corners[k].y -= drop;
                    }
                }
                if (hole)
                    continue;
                const uint32_t base = uint32_t(out.vertices.size());
                for (int k = 0; k < 4; ++k) {
                    redline::Vertex v{};
                    v.position = corners[k];
                    v.normal = n;
                    v.color = m.tint;
                    v.material = float(Material::Decal);
                    v.uv = {glm::mix(u0, u1, st[k].x), glm::mix(v1, v0, st[k].y)};
                    v.layer = float(layer);
                    out.vertices.push_back(v);
                    out.bounds.include(corners[k]);
                }
                out.indices.insert(out.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            }
    }
}

// ---- The atlas ---------------------------------------------------------------

namespace {

constexpr int kAtlas = 1024, kCell = 512;

float hash2(int x, int y, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
float valueNoise(float x, float y, uint32_t seed)
{
    const int xi = int(std::floor(x)), yi = int(std::floor(y));
    const float fx = x - float(xi), fy = y - float(yi);
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed), c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}
float fbm(float x, float y, uint32_t seed)
{
    float s = 0.0f, amp = 0.5f;
    for (int o = 0; o < 5; ++o) {
        s += valueNoise(x, y, seed + uint32_t(o) * 101u) * amp;
        x *= 2.03f;
        y *= 2.03f;
        amp *= 0.5f;
    }
    return s;
}

struct Canvas {
    std::vector<float> r, g, b, cover, rough, height;
    Canvas() : r(size_t(kAtlas) * kAtlas, 1.0f), g(r.size(), 1.0f), b(r.size(), 1.0f), cover(r.size(), 0.0f), rough(r.size(), 0.9f), height(r.size(), 0.0f) {}
    void put(int x, int y, float a, glm::vec3 c, float roughness, float dh = 0.0f)
    {
        if (x < 0 || y < 0 || x >= kAtlas || y >= kAtlas || a <= 0.0f)
            return;
        a = std::min(a, 1.0f);
        const size_t i = size_t(y) * kAtlas + size_t(x);
        // Colour only where nothing showed yet is taken whole (no white fringe from the blank canvas).
        const float k = cover[i] < 1e-3f ? 1.0f : a;
        r[i] += (c.r - r[i]) * k;
        g[i] += (c.g - g[i]) * k;
        b[i] += (c.b - b[i]) * k;
        rough[i] += (roughness - rough[i]) * k;
        cover[i] = cover[i] + (1.0f - cover[i]) * a;
        height[i] += dh * a;
    }
};

void paint(Canvas& cv)
{
    // Cell 0, scorch: near-black matte soot where the fireball sat (toward -u, the blast's side), breaking
    // up into uneven streaks that run away from it (toward +u: cards are turned so +u points away from the
    // blast), never a neat circle. (It used to be a soft round brown stain, and a ring of them side by side
    // round a car blast read as same-shaped circles.)
    for (int y = 4; y < kCell - 4; ++y)
        for (int x = 4; x < kCell - 4; ++x) {
            const float u = (float(x) / kCell - 0.5f) * 2.0f, v = (float(y) / kCell - 0.5f) * 2.0f;
            // Warped so the dense patch is never round.
            const float wx = (fbm(u * 1.3f + 3.1f, v * 1.3f, 41u) - 0.5f) * 0.55f, wy = (fbm(u * 1.3f, v * 1.3f + 7.7f, 43u) - 0.5f) * 0.55f;
            const float uc = u + 0.28f + wx, vc = v + wy;
            const float r = std::sqrt(uc * uc + vc * vc);
            const float ang = std::atan2(vc, uc);
            const float away = 0.5f + 0.5f * std::cos(ang);
            // The patch: dense to about 0.25-0.45 out, ragged.
            const float blotch = fbm(float(x) * 0.02f, float(y) * 0.02f, 13u);
            const float coreR = 0.18f + 0.3f * blotch;
            float core = 1.0f - std::clamp((r - coreR * 0.75f) / 0.42f, 0.0f, 1.0f);
            core = core * core * (3.0f - 2.0f * core);
            // Streaks: many fine ones of uneven length, soft, fading out along their length, longest away from the blast.
            const float fine = fbm(ang * 11.0f + 10.0f, r * 0.3f, 7u);
            const float coarse = fbm(ang * 7.0f + 3.0f, 0.5f, 9u);
            const float len = coreR + (0.15f + 0.75f * away) * coarse * coarse * 1.6f;
            const float along = std::clamp((r - coreR * 0.7f) / std::max(len - coreR * 0.7f, 0.02f), 0.0f, 1.0f);
            const float streak = std::clamp((fine - 0.33f) / 0.25f, 0.0f, 1.0f) * (1.0f - along) * (r > coreR * 0.7f ? 1.0f : 0.0f);
            // Mottled: soot lies in a grain, heavier in places.
            const float mottle = 0.65f + 0.5f * fbm(float(x) * 0.07f, float(y) * 0.07f, 17u);
            float a = std::max(core, streak) * (1.0f + (mottle - 1.0f) * (1.0f - core * 0.8f));
            const float dense = std::clamp(1.0f - r / (coreR + 0.05f), 0.0f, 1.0f);
            const float border = std::clamp(float(std::min(std::min(x, y), std::min(kCell - 1 - x, kCell - 1 - y)) - 4) / 28.0f, 0.0f, 1.0f);
            const float alpha = std::clamp(a + dense * 0.15f, 0.0f, 0.97f) * border; // no streak cut off square at the card's edge
            cv.put(x, y, alpha, glm::mix(glm::vec3(0.03f), glm::vec3(0.008f), dense), 0.95f);
        }
    // Cell 1, spall: a ragged patch where the face came off, the broken
    // core showing (pale: tinted by the mark), a darker torn rim, sunk in.
    for (int y = 4; y < kCell - 4; ++y)
        for (int x = kCell + 4; x < kAtlas - 4; ++x) {
            const float u = (float(x - kCell) / kCell - 0.5f) * 2.0f, v = (float(y) / kCell - 0.5f) * 2.0f;
            const float r = std::sqrt(u * u + v * v) + (fbm(float(x) * 0.018f, float(y) * 0.018f, 23u) - 0.45f) * 0.7f;
            if (r > 0.92f)
                continue;
            const float rim = std::clamp((r - 0.72f) / 0.2f, 0.0f, 1.0f);
            const float grit = fbm(float(x) * 0.15f, float(y) * 0.15f, 29u);
            const glm::vec3 core = glm::vec3(0.75f + 0.2f * grit);
            const glm::vec3 c = glm::mix(core, glm::vec3(0.28f, 0.25f, 0.22f), rim * 0.8f);
            cv.put(x, y, 1.0f - std::clamp((r - 0.86f) / 0.06f, 0.0f, 1.0f), c, 0.97f, -(1.0f - r) * 2.0f + grit * 0.6f);
        }
    // Cell 2, fragment pocks: a spray of small pits with pale chipped halos.
    {
        uint32_t s = 0xF7A6u;
        for (int i = 0; i < 46; ++i) {
            const float cx = 24.0f + unit(s) * (kCell - 48), cy = kCell + 24.0f + unit(s) * (kCell - 48);
            const float rad = 3.0f + 9.0f * unit(s) * unit(s);
            for (int y = int(cy - rad * 2.2f); y <= int(cy + rad * 2.2f); ++y)
                for (int x = int(cx - rad * 2.2f); x <= int(cx + rad * 2.2f); ++x) {
                    const float d = std::sqrt((float(x) - cx) * (float(x) - cx) + (float(y) - cy) * (float(y) - cy)) / rad +
                                    (valueNoise(float(x) * 0.3f, float(y) * 0.3f, uint32_t(i)) - 0.5f) * 0.6f;
                    if (d < 1.0f)
                        cv.put(x, y, 1.0f, glm::vec3(0.07f, 0.065f, 0.06f), 0.95f, -1.5f * (1.0f - d)); // the pit
                    else if (d < 2.1f)
                        cv.put(x, y, (2.1f - d) / 1.1f * 0.35f, glm::vec3(0.62f, 0.6f, 0.57f), 0.97f, 0.2f); // chipped halo (faint)
                }
        }
    }
    // Cell 3, cracks: dark hairlines branching out from a crushed middle.
    {
        uint32_t s = 0xC4AC5u;
        const glm::vec2 c0{kCell * 1.5f, kCell * 1.5f};
        std::function<void(glm::vec2, float, float, int)> crack = [&](glm::vec2 p, float heading, float width, int depth) {
            const int steps = 18 + int(unit(s) * 22.0f);
            for (int k = 0; k < steps; ++k) {
                heading += (unit(s) - 0.5f) * 0.5f;
                const glm::vec2 q = p + glm::vec2(std::cos(heading), std::sin(heading)) * (5.0f + 4.0f * unit(s));
                for (float t = 0.0f; t <= 1.0f; t += 0.1f) {
                    const glm::vec2 m = glm::mix(p, q, t);
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) {
                            const float dd = std::sqrt(float(dx * dx + dy * dy));
                            if (dd <= width && int(m.x) + dx >= kCell + 2 && int(m.x) + dx < kAtlas - 2 && int(m.y) + dy >= kCell + 2 &&
                                int(m.y) + dy < kAtlas - 2)
                                cv.put(int(m.x) + dx, int(m.y) + dy, 1.0f - dd / (width + 0.6f), glm::vec3(0.05f, 0.045f, 0.04f), 0.9f, -0.8f);
                        }
                }
                p = q;
                if (glm::length(p - c0) > kCell * 0.46f)
                    return;
                if (depth > 0 && unit(s) < 0.12f)
                    crack(p, heading + (unit(s) < 0.5f ? -0.7f : 0.7f), std::max(0.8f, width * 0.7f), depth - 1);
                width = std::max(0.8f, width * 0.97f);
            }
        };
        for (int i = 0; i < 9; ++i)
            crack(c0 + glm::vec2(unit(s) - 0.5f, unit(s) - 0.5f) * 20.0f, 2.0f * kPi * (float(i) + unit(s) * 0.5f) / 9.0f, 2.4f, 2);
        // The crushed middle.
        for (int y = int(c0.y) - 26; y <= int(c0.y) + 26; ++y)
            for (int x = int(c0.x) - 26; x <= int(c0.x) + 26; ++x) {
                const float d = std::sqrt((float(x) - c0.x) * (float(x) - c0.x) + (float(y) - c0.y) * (float(y) - c0.y)) / 24.0f +
                                (valueNoise(float(x) * 0.2f, float(y) * 0.2f, 91u) - 0.5f) * 0.5f;
                if (d < 1.0f)
                    cv.put(x, y, 0.9f * (1.0f - d * d), glm::vec3(0.6f, 0.57f, 0.53f), 0.97f, -(1.0f - d));
            }
    }
}

std::shared_ptr<std::vector<uint8_t>> bytes(const Canvas& cv, int which)
{
    auto out = std::make_shared<std::vector<uint8_t>>(size_t(kAtlas) * kAtlas * 4);
    auto srgb = [](float l) { return uint8_t(std::lround(std::pow(std::clamp(l, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f)); };
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (int y = 0; y < kAtlas; ++y)
        for (int x = 0; x < kAtlas; ++x) {
            const size_t i = size_t(y) * kAtlas + size_t(x);
            uint8_t* p = &(*out)[i * 4];
            if (which == 0) {
                p[0] = srgb(cv.r[i]);
                p[1] = srgb(cv.g[i]);
                p[2] = srgb(cv.b[i]);
            } else if (which == 1) {
                auto h = [&](int xx, int yy) {
                    xx = std::clamp(xx, (x / kCell) * kCell, (x / kCell) * kCell + kCell - 1);
                    yy = std::clamp(yy, (y / kCell) * kCell, (y / kCell) * kCell + kCell - 1);
                    return cv.height[size_t(yy) * kAtlas + size_t(xx)];
                };
                glm::vec3 n(-(h(x + 1, y) - h(x - 1, y)) * 0.35f, (h(x, y + 1) - h(x, y - 1)) * 0.35f, 1.0f);
                n = glm::normalize(n);
                p[0] = unorm(n.x * 0.5f + 0.5f);
                p[1] = unorm(n.y * 0.5f + 0.5f);
                p[2] = unorm(n.z * 0.5f + 0.5f);
            } else {
                p[0] = unorm(cv.cover[i]);
                p[1] = unorm(cv.rough[i]);
                p[2] = 0;
            }
            p[3] = 255;
        }
    return out;
}

} // namespace

redline::TextureLayerDesc blastMarksAtlas()
{
    Canvas cv;
    paint(cv);
    redline::TextureLayerDesc d;
    d.name = "blast_marks";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = bytes(cv, 0);
    d.normalPixels = bytes(cv, 1);
    d.armPixels = bytes(cv, 2);
    d.tileMetres = 1.0f;
    return d;
}

} // namespace sandbox::destruction
