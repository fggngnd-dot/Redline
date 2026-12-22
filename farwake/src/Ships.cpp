#include "Ships.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::vec3;
using redline::Material;

namespace {
struct Section { // one slice of a hull
    float z, y, w, h;      // where, middle height, half width, half height
    float square = 0.5f;   // 0 round .. 1 nearly a box
};

class Yard {
public:
    redline::MeshBuilder b;
    int plate = -1;
    vec3 accent{0.9f, 0.4f, 0.1f};
    Rng r{1};
    std::vector<Section> hull;

    static glm::vec2 rim(const Section& s, float a)
    {
        const float e = lerp(1.0f, 0.28f, s.square), c = std::cos(a), n = std::sin(a);
        return {s.w * std::copysign(std::pow(std::abs(c), e), c), s.h * std::copysign(std::pow(std::abs(n), e), n)};
    }
    Section at(float z) const
    {
        for (size_t i = 0; i + 1 < hull.size(); ++i)
            if (z >= hull[i].z && z <= hull[i + 1].z) {
                const float t = (z - hull[i].z) / (hull[i + 1].z - hull[i].z);
                const Section &p = hull[i], &q = hull[i + 1];
                return {z, lerp(p.y, q.y, t), lerp(p.w, q.w, t), lerp(p.h, q.h, t), lerp(p.square, q.square, t)};
            }
        return z < hull[0].z ? hull[0] : hull.back();
    }
    // The shell, in plates: each its own shade, some in the second colour.
    void shell(const std::vector<Section>& s, int sides, float plateLength, float stripeAt = -1.0f)
    {
        hull = s;
        std::vector<Section> fine;
        for (size_t i = 0; i + 1 < s.size(); ++i) {
            const int n = std::max(1, int(std::ceil((s[i + 1].z - s[i].z) / plateLength)));
            for (int k = 0; k < n; ++k) {
                const float t = float(k) / float(n);
                // Smoothly through the slices.
                const Section &p0 = s[i ? i - 1 : 0], &p1 = s[i], &p2 = s[i + 1], &p3 = s[std::min(i + 2, s.size() - 1)];
                auto c = [&](float a, float b1, float b2, float d) { return 0.5f * (2 * b1 + (b2 - a) * t + (2 * a - 5 * b1 + 4 * b2 - d) * t * t + (3 * b1 - a - 3 * b2 + d) * t * t * t); };
                fine.push_back({lerp(p1.z, p2.z, t), c(p0.y, p1.y, p2.y, p3.y), std::max(0.02f, c(p0.w, p1.w, p2.w, p3.w)), std::max(0.02f, c(p0.h, p1.h, p2.h, p3.h)), lerp(p1.square, p2.square, t)});
            }
        }
        fine.push_back(s.back());
        auto point = [&](const Section& q, float a) { const glm::vec2 e = rim(q, a); return vec3(e.x, q.y + e.y, q.z); };
        const float step = 6.2831853f / float(sides);
        for (size_t i = 0; i + 1 < fine.size(); ++i)
            for (int k = 0; k < sides; ++k) {
                const float a0 = float(k) * step, a1 = a0 + step;
                const float shade = 0.86f + 0.14f * r.unit();
                const bool stripe = stripeAt >= 0 && std::abs(std::sin(a0 + step * 0.5f) - stripeAt) < 0.17f;
                const bool bare = r.chance(0.05f);
                const vec3 color = stripe ? accent : (bare ? vec3(0.42f, 0.43f, 0.45f) : vec3(shade));
                const Material m = stripe ? Material::Plain : (bare ? Material::Metal : Material::Paint);
                const vec3 p[4] = {point(fine[i], a0), point(fine[i], a1), point(fine[i + 1], a1), point(fine[i + 1], a0)};
                const float a[4] = {a0, a1, a1, a0};
                const size_t f[4] = {i, i, i + 1, i + 1};
                uint32_t id[4];
                for (int c = 0; c < 4; ++c) {
                    const size_t e0 = f[c] ? f[c] - 1 : 0, e1 = std::min(f[c] + 1, fine.size() - 1);
                    const vec3 along = point(fine[e1], a[c]) - point(fine[e0], a[c]), round = point(fine[f[c]], a[c] + 0.05f) - point(fine[f[c]], a[c] - 0.05f);
                    vec3 n = glm::cross(round, along);
                    n = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : vec3(0, 0, i == 0 ? -1.0f : 1.0f);
                    id[c] = b.vertex({p[c], n, color, float(m), {m == Material::Metal ? 0.45f : 0.05f, 0}, -1.0f});
                }
                b.addTriangle(id[0], id[1], id[2]);
                b.addTriangle(id[0], id[2], id[3]);
            }
        for (int end = 0; end < 2; ++end) { // close the ends
            const Section& q = end ? fine.back() : fine.front();
            const vec3 n(0, 0, end ? 1.0f : -1.0f);
            const uint32_t mid = b.vertex({{0, q.y, q.z}, n, vec3(0.3f), float(Material::Metal), {0.5f, 0}, -1.0f});
            for (int k = 0; k < sides; ++k) {
                const uint32_t u = b.vertex({point(q, float(k) * step), n, vec3(0.3f), float(Material::Metal), {0.5f, 0}, -1.0f});
                const uint32_t v = b.vertex({point(q, float(k + 1) * step), n, vec3(0.3f), float(Material::Metal), {0.5f, 0}, -1.0f});
                end ? b.addTriangle(mid, u, v) : b.addTriangle(mid, v, u);
            }
        }
    }
    void metal(const vec3& lo, const vec3& hi, float shade = 0.4f)
    {
        b.texture = plate;
        b.box(lo, hi, vec3(shade), Material::Plain, false);
        b.texture = -1;
    }
    void painted(const vec3& lo, const vec3& hi, float shade = 0.95f) { b.box(lo, hi, vec3(shade), Material::Paint, false); }
    void both(const vec3& lo, const vec3& hi, float shade = 0.4f)
    {
        metal(lo, hi, shade);
        metal({-hi.x, lo.y, lo.z}, {-lo.x, hi.y, hi.z}, shade);
    }
    // A slab wing or fin from root to tip (front and back z at each, thickness), mirrored if asked.
    void wing(const vec3& root, const vec3& tip, float rootChord, float tipChord, float thick, bool mirror = true)
    {
        for (int m = 0; m < (mirror ? 2 : 1); ++m) {
            const vec3 s(m ? -1.0f : 1.0f, 1, 1);
            const vec3 across = glm::normalize(tip - root), n = glm::normalize(glm::cross(vec3(0, 0, 1), across)) * thick * 0.5f;
            const vec3 a0 = root - vec3(0, 0, rootChord * 0.5f), a1 = root + vec3(0, 0, rootChord * 0.5f), c0 = tip - vec3(0, 0, tipChord * 0.5f), c1 = tip + vec3(0, 0, tipChord * 0.5f);
            const vec3 mr = glm::mix(a0, a1, 0.35f), mt = glm::mix(c0, c1, 0.35f);
            auto quad = [&](const vec3& p, const vec3& q, const vec3& t, const vec3& u, const vec3& c, Material mat) {
                m ? b.quad(u * s, t * s, q * s, p * s, c, mat) : b.quad(p, q, t, u, c, mat);
            };
            // Lens-shaped: thick at a third, sharp at both edges.
            const vec3 white(0.93f);
            quad(a0, mr + n, mt + n * 0.5f, c0, white, Material::Paint);
            quad(mr + n, a1, c1, mt + n * 0.5f, white * 0.95f, Material::Paint);
            quad(a0, c0, mt - n * 0.5f, mr - n, white * 0.9f, Material::Paint);
            quad(mr - n, mt - n * 0.5f, c1, a1, white * 0.88f, Material::Paint);
            quad(c0, mt + n * 0.5f, c1, mt - n * 0.5f, accent, Material::Plain);
            b.box(glm::min((tip - vec3(0.06f, 0.06f, 0.2f)) * s, (tip + vec3(0.06f, 0.06f, 0.0f)) * s), glm::max((tip - vec3(0.06f, 0.06f, 0.2f)) * s, (tip + vec3(0.06f, 0.06f, 0.0f)) * s), m ? vec3(1, 0.1f, 0.08f) : vec3(0.1f, 1, 0.25f), Material::Emissive, false);
        }
    }
    // An engine: a barrel along Z with a nozzle at the back.
    void engine(ShipType& t, const vec3& front, float radius, float length, bool mirror = true)
    {
        for (int m = 0; m < (mirror ? 2 : 1); ++m) {
            vec3 f = front;
            if (m)
                f.x = -f.x;
            const std::vector<redline::LoftRing> rings{{f, radius * 0.62f, radius * 0.62f, vec3(0.35f)}, {f + vec3(0, 0, length * 0.05f), radius * 0.95f, radius * 0.95f, vec3(0.92f)},
                                                      {f + vec3(0, 0, length * 0.5f), radius, radius, vec3(0.95f)}, {f + vec3(0, 0, length * 0.72f), radius * 0.86f, radius * 0.86f, vec3(0.9f)}};
            b.loft(rings, {1, 0, 0}, {0, 1, 0}, 22, Material::Paint, true, true);
            b.loft({{f + vec3(0, 0, length * 0.7f), radius * 0.74f, radius * 0.74f, vec3(0.3f)}, {f + vec3(0, 0, length * 0.86f), radius * 0.62f, radius * 0.62f, vec3(0.35f)}, {f + vec3(0, 0, length), radius * 0.82f, radius * 0.82f, vec3(0.22f)}}, {1, 0, 0}, {0, 1, 0}, 22, Material::Metal, true, false);
            const vec3 e = f + vec3(0, 0, length * 0.97f);
            const uint32_t mid = b.vertex({e, {0, 0, 1}, {0.55f, 0.85f, 1.0f}, float(Material::Emissive), {0, 0}, -1.0f});
            for (int k = 0; k < 20; ++k) {
                uint32_t v[2];
                for (int q = 0; q < 2; ++q) {
                    const float a = float(k + q) * 0.31415927f;
                    v[q] = b.vertex({e + vec3(std::cos(a), std::sin(a), 0) * radius * 0.7f, {0, 0, 1}, {0.05f, 0.25f, 0.9f}, float(Material::Emissive), {0, 0}, -1.0f});
                }
                b.addTriangle(mid, v[0], v[1]);
            }
            t.engines.push_back({f + vec3(0, 0, length), radius * 0.72f});
        }
    }
    // Boxes, pipes and vents along the top and flanks.
    void clutter(float z0, float z1, float size, int count)
    {
        for (int i = 0; i < count; ++i) {
            const float z = r.range(z0, z1);
            const Section s = at(z);
            const float w = size * r.range(0.3f, 1.0f), l = size * r.range(0.4f, 1.8f), h = size * r.range(0.12f, 0.4f);
            const float x = s.w * r.range(0.0f, 0.55f);
            const float a = std::acos(std::clamp(x / s.w, -1.0f, 1.0f));
            const float top = s.y + std::abs(rim(s, a).y);
            if (r.chance(0.7f))
                both({x, top - h * 0.8f, z - l * 0.5f}, {x + w, top + h * 0.4f, z + l * 0.5f}, r.range(0.3f, 0.65f));
            else
                painted({x - w * 0.5f, top - h, z - l * 0.5f}, {x + w * 0.5f, top + h * 0.25f, z + l * 0.5f}, 0.85f);
        }
    }
    // Dark glass from outside, laid on the hull between two z and two angles (0 = right side, up = pi/2).
    void glass(float z0, float z1, float a0, float a1, float out = 0.02f, bool lit = false)
    {
        const int nz = std::max(1, int((z1 - z0) / 0.6f)), na = std::max(2, int((a1 - a0) / 0.16f));
        auto p = [&](int i, int k) {
            const float z = lerp(z0, z1, float(i) / float(nz)), a = lerp(a0, a1, float(k) / float(na));
            Section s = at(z);
            s.w += out;
            s.h += out;
            const glm::vec2 e = rim(s, a);
            return vec3(e.x, s.y + e.y, z);
        };
        for (int i = 0; i < nz; ++i)
            for (int k = 0; k < na; ++k)
                b.quad(p(i, k), p(i, k + 1), p(i + 1, k + 1), p(i + 1, k), lit ? vec3(1.0f, 0.86f, 0.6f) * 0.55f : vec3(0.05f, 0.07f, 0.1f), lit ? Material::Emissive : Material::CarGlass);
    }
    void portholes(float z0, float z1, float step, float a, float size)
    {
        for (float z = z0; z <= z1; z += step) {
            const Section s = at(z);
            const float da = size / std::max(s.h, 0.5f) * 0.5f;
            glass(z, z + size, a - da, a + da, 0.03f, r.chance(0.6f));
            glass(z, z + size, 3.14159265f - a - da, 3.14159265f - a + da, 0.03f, r.chance(0.6f));
        }
    }
};

redline::MeshData legsMesh(const std::vector<vec3>& feet, float drop, float thick, int plate)
{
    redline::MeshBuilder b;
    b.texture = plate;
    for (const vec3& f : feet) {
        const vec3 foot(f.x * 1.12f, -drop, f.z);
        b.loft({{f, thick, thick, vec3(0.45f)}, {glm::mix(f, foot, 0.55f), thick, thick, vec3(0.45f)}}, {1, 0, 0}, {0, 0, 1}, 10, Material::Plain);
        b.loft({{glm::mix(f, foot, 0.45f), thick * 0.62f, thick * 0.62f, vec3(0.7f)}, {foot, thick * 0.62f, thick * 0.62f, vec3(0.7f)}}, {1, 0, 0}, {0, 0, 1}, 10, Material::Metal);
        b.box(foot - vec3(thick * 2.4f, 0, thick * 3.0f), foot + vec3(thick * 2.4f, thick * 0.7f, thick * 3.0f), vec3(0.4f), Material::Plain, false);
    }
    return b.data();
}

redline::MeshData flame()
{
    // A unit jet along +Z: radius 1, length 1 (drawn stretched).
    redline::MeshBuilder b;
    b.loft({{{0, 0, 0}, 0.95f, 0.95f, vec3(0.6f, 0.8f, 1.0f)}, {{0, 0, 0.12f}, 1.0f, 1.0f, vec3(0.5f, 0.75f, 1.0f)}, {{0, 0, 0.45f}, 0.6f, 0.6f, vec3(0.35f, 0.6f, 1.0f)}, {{0, 0, 1.0f}, 0.03f, 0.03f, vec3(0.2f, 0.4f, 1.0f)}}, {1, 0, 0}, {0, 1, 0}, 14, Material::Emissive, false, true);
    return b.data();
}

// The same ship after it hit the ground: burnt, bent and full of holes.
redline::MeshData wreckOf(const redline::MeshData& whole, uint64_t seed, float size)
{
    redline::MeshData m;
    const uint32_t s = uint32_t(seed);
    std::vector<uint32_t> to(whole.vertices.size(), ~0u);
    auto keep = [&](const vec3& p) { return noise3(s, p.x / size * 9.0, p.y / size * 9.0, p.z / size * 7.0) < 0.22f && noise3(s + 5, p.x / size * 26.0, p.y / size * 26.0, p.z / size * 26.0) < 0.5f; };
    for (size_t i = 0; i + 2 < whole.indices.size(); i += 3) {
        const vec3 c = (whole.vertices[whole.indices[i]].position + whole.vertices[whole.indices[i + 1]].position + whole.vertices[whole.indices[i + 2]].position) / 3.0f;
        if (!keep(c))
            continue;
        uint32_t id[3];
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t v = whole.indices[i + k];
            if (to[v] == ~0u) {
                redline::Vertex q = whole.vertices[v];
                const vec3 p = q.position;
                const vec3 bend(noise3(s + 1, p.x / size * 4.0, p.y / size * 4.0, p.z / size * 4.0), noise3(s + 2, p.x / size * 4.0, p.y / size * 4.0, p.z / size * 4.0), noise3(s + 3, p.x / size * 4.0, p.y / size * 4.0, p.z / size * 4.0));
                q.position += bend * size * 0.05f;
                const float burnt = clamp01(0.6f + noise3(s + 4, p.x / size * 6.0, p.y / size * 6.0, p.z / size * 6.0));
                q.color = glm::mix(q.color * vec3(0.8f, 0.66f, 0.54f), vec3(0.19f, 0.15f, 0.13f), burnt * 0.85f);
                if (int(q.material + 0.5f) == int(Material::Emissive) || int(q.material + 0.5f) == int(Material::CarGlass))
                    q.color = vec3(0.04f), q.material = float(Material::Plain);
                if (int(q.material + 0.5f) == int(Material::Paint) || int(q.material + 0.5f) == int(Material::Metal))
                    q.material = float(Material::Plain);
                to[v] = uint32_t(m.vertices.size());
                m.vertices.push_back(q);
            }
            id[k] = to[v];
        }
        // Both sides: you can see into it.
        m.indices.insert(m.indices.end(), {id[0], id[1], id[2]});
        const uint32_t base = uint32_t(m.vertices.size());
        for (uint32_t k : id) {
            redline::Vertex q = m.vertices[k];
            q.normal = -q.normal;
            q.color *= 0.55f;
            m.vertices.push_back(q);
        }
        m.indices.insert(m.indices.end(), {base, base + 2, base + 1});
    }
    for (const redline::Vertex& v : m.vertices)
        m.bounds.include(v.position);
    return m;
}

void doorBetween(Interior& in, float x, float z0, float z1, float y = 0, float half = 0.55f) { in.doors.push_back({{x - half, y, z0}, {x + half, y + 2.05f, z1}}); }
void sideDoor(Interior& in, float x0, float x1, float z, float y = 0, float half = 0.5f) { in.doors.push_back({{x0, y, z - half}, {x1, y + 2.05f, z + half}}); }
void window(Interior& in, const vec3& lo, const vec3& hi) { in.doors.push_back({lo, hi, true}); }

ShipType wren(const Look& look)
{
    ShipType t;
    t.name = "Wren";
    t.role = "Skiff, one seat";
    t.about = "A seat, a cot and a bench the width of your shoulders. People have lived in one for years.";
    t.crew = 1, t.slots = 14, t.price = 40000;
    t.length = 10.5f, t.width = 10, t.height = 3.2f;
    t.hull = 180, t.tank = 60, t.agility = 1.35f, t.speed = 210, t.pulse = 70000, t.jump = 18, t.legs = 1.05f;
    t.paint = {0.72f, 0.74f, 0.72f}, t.accent = {0.92f, 0.42f, 0.08f};
    Yard y;
    y.plate = look.plate, y.accent = t.accent, y.r = Rng(11);
    y.shell({{-5.6f, 0.55f, 0.12f, 0.1f, 0.1f}, {-4.9f, 0.62f, 0.6f, 0.5f, 0.2f}, {-3.4f, 0.85f, 1.12f, 1.05f, 0.35f}, {-1.4f, 1.0f, 1.45f, 1.42f, 0.5f}, {1.2f, 1.02f, 1.5f, 1.45f, 0.5f}, {3.4f, 1.0f, 1.3f, 1.2f, 0.45f}, {4.6f, 0.95f, 0.8f, 0.75f, 0.35f}}, 28, 0.55f, 0.28f);
    y.glass(-3.5f, -1.5f, 0.5f, 2.64f, 0.04f);
    y.wing({1.2f, 0.75f, 1.6f}, {4.9f, 0.1f, 3.0f}, 3.4f, 1.3f, 0.26f);
    y.wing({0.35f, 2.1f, 3.4f}, {1.2f, 3.4f, 4.5f}, 1.6f, 0.8f, 0.12f);
    y.engine(t, {1.55f, 1.15f, 1.9f}, 0.52f, 3.2f);
    y.clutter(-0.8f, 3.0f, 0.55f, 9);
    y.both({0.55f, 0.1f, -5.0f}, {0.7f, 0.24f, -3.2f}, 0.3f); // guns
    y.portholes(0.1f, 1.2f, 0.9f, 0.32f, 0.42f);
    t.guns = {{0.62f, 0.17f, -5.1f}, {-0.62f, 0.17f, -5.1f}};
    t.gearMesh = std::make_shared<redline::Mesh>(legsMesh({{0, -0.2f, -3.0f}, {1.2f, -0.1f, 2.0f}, {-1.2f, -0.1f, 2.0f}}, t.legs, 0.1f, look.plate));
    t.solid = {{{-1.4f, -0.4f, -4.8f}, {1.4f, 2.4f, 4.6f}}};
    t.ramp = {-2.3f, 0, 1.2f};
    t.lamps = {{0, 0.5f, -5.7f, 60.0f}};
    Interior& in = t.inside;
    in.rooms = {{"Cockpit", {-0.98f, 0, -3.3f}, {0.98f, 2.12f, -1.2f}, {0.4f, 0.42f, 0.45f}, t.accent}, {"Cabin", {-1.15f, 0, -1.08f}, {1.15f, 2.12f, 3.3f}, {0.6f, 0.6f, 0.57f}, t.accent}};
    doorBetween(in, 0, -1.2f, -1.08f, 0, 0.5f);
    window(in, {-0.9f, 0.95f, -3.35f}, {0.9f, 1.95f, -3.25f});
    window(in, {-1.02f, 1.0f, -3.15f}, {-0.94f, 1.8f, -1.6f});
    window(in, {0.94f, 1.0f, -3.15f}, {1.02f, 1.8f, -1.6f});
    window(in, {1.1f, 1.15f, 0.1f}, {1.2f, 1.75f, 1.6f});
    in.console({0, 0, -3.0f}, 0, Use::Pilot, "Fly", 1.7f);
    in.chair({0, 0, -2.15f}, 0);
    in.stations[0].at = {0, 0, -1.7f};
    in.bunk({0.7f, 0, 0.35f}, 3);
    in.console({-0.85f, 0, 0.0f}, 1, Use::Workbench, "Workbench", 1.3f);
    in.shelf({0.3f, 0, 3.0f}, 2, "Hold");
    in.console({-0.9f, 0, 1.5f}, 1, Use::Refiner, "Refiner", 0.9f);
    in.hatch({-1.13f, 0, 2.6f}, 1, Use::Hatch, "Hatch");
    in.console({0.95f, 0, 2.0f}, 3, Use::Map, "Star map", 0.9f);
    in.seat = {0, 1.22f, -2.25f}, in.entry = {-0.45f, 0, 2.55f}, in.entryYaw = 0.2f;
    t.hullMesh = std::make_shared<redline::Mesh>(y.b.data());
    t.wreckMesh = std::make_shared<redline::Mesh>(wreckOf(y.b.data(), 1, 10));
    return t;
}

ShipType packhorse(const Look& look)
{
    ShipType t;
    t.name = "Packhorse";
    t.role = "Shuttle, crew of three";
    t.about = "A flying shed with good manners. Three bunks, a proper galley and room for the haul.";
    t.crew = 3, t.slots = 36, t.price = 165000;
    t.length = 20, t.width = 15, t.height = 5.5f;
    t.hull = 420, t.tank = 140, t.agility = 0.95f, t.speed = 170, t.pulse = 60000, t.jump = 30, t.legs = 1.3f;
    t.paint = {0.86f, 0.72f, 0.3f}, t.accent = {0.16f, 0.2f, 0.26f};
    Yard y;
    y.plate = look.plate, y.accent = t.accent, y.r = Rng(22);
    y.shell({{-10.2f, 0.8f, 0.9f, 0.6f, 0.5f}, {-9.2f, 1.0f, 1.7f, 1.2f, 0.6f}, {-7.2f, 1.35f, 2.3f, 1.8f, 0.7f}, {-4.0f, 1.45f, 2.8f, 2.05f, 0.8f}, {3.5f, 1.45f, 2.85f, 2.05f, 0.8f}, {7.5f, 1.5f, 2.7f, 1.95f, 0.75f}, {9.2f, 1.7f, 2.1f, 1.5f, 0.7f}}, 36, 0.9f, 0.05f);
    y.glass(-9.4f, -7.0f, 0.45f, 2.69f, 0.05f);
    y.wing({2.6f, 2.6f, 4.8f}, {7.4f, 2.0f, 6.0f}, 4.2f, 2.2f, 0.4f);
    y.wing({2.3f, 3.0f, 7.6f}, {3.4f, 5.6f, 9.0f}, 2.6f, 1.4f, 0.22f);
    y.engine(t, {3.9f, 1.4f, 3.0f}, 1.05f, 6.0f);
    y.engine(t, {0, 2.7f, 7.6f}, 0.7f, 3.0f, false);
    y.clutter(-5.0f, 6.5f, 1.1f, 16);
    y.both({2.3f, 0.2f, -7.5f}, {2.55f, 0.45f, -4.6f}, 0.3f);
    y.portholes(-3.4f, 3.0f, 1.8f, 0.3f, 0.6f);
    t.guns = {{2.42f, 0.32f, -7.6f}, {-2.42f, 0.32f, -7.6f}};
    t.gearMesh = std::make_shared<redline::Mesh>(legsMesh({{1.0f, -0.4f, -6.5f}, {-1.0f, -0.4f, -6.5f}, {2.4f, -0.3f, 4.5f}, {-2.4f, -0.3f, 4.5f}}, t.legs, 0.17f, look.plate));
    t.solid = {{{-2.7f, -0.5f, -9.6f}, {2.7f, 3.5f, 9.0f}}};
    t.ramp = {-3.7f, 0, 1.0f};
    t.lamps = {{1.2f, 0.7f, -10.2f, 90}, {-1.2f, 0.7f, -10.2f, 90}};
    Interior& in = t.inside;
    const vec3 cream(0.68f, 0.65f, 0.56f);
    in.rooms = {{"Cockpit", {-1.7f, 0, -9.0f}, {1.7f, 2.3f, -5.6f}, {0.4f, 0.42f, 0.45f}, {0.9f, 0.7f, 0.2f}}, {"Quarters", {-2.3f, 0, -5.45f}, {2.3f, 2.4f, 0.0f}, cream, {0.9f, 0.7f, 0.2f}}, {"Hold", {-2.4f, 0, 0.15f}, {2.4f, 3.0f, 8.0f}, {0.5f, 0.52f, 0.54f}, {0.9f, 0.7f, 0.2f}}};
    doorBetween(in, 0, -5.6f, -5.45f);
    doorBetween(in, 0, 0.0f, 0.15f, 0, 0.7f);
    window(in, {-1.6f, 0.95f, -9.05f}, {1.6f, 2.1f, -8.95f});
    window(in, {-1.75f, 1.0f, -8.8f}, {-1.65f, 2.0f, -6.6f});
    window(in, {1.65f, 1.0f, -8.8f}, {1.75f, 2.0f, -6.6f});
    window(in, {-2.35f, 1.1f, -3.2f}, {-2.25f, 1.8f, -2.0f});
    in.console({0, 0, -8.6f}, 0, Use::Pilot, "Fly", 2.8f);
    in.chair({-0.75f, 0, -7.6f}, 0);
    in.chair({0.75f, 0, -7.6f}, 0);
    in.stations[0].at = {-0.75f, 0, -7.0f};
    in.console({1.35f, 0, -6.4f}, 3, Use::Map, "Star map", 1.2f);
    in.bunk({1.85f, 0, -4.2f}, 3);
    in.bunk({1.85f, 0, -1.6f}, 3);
    in.bunk({-1.85f, 0, -4.4f}, 1);
    in.console({-1.9f, 0, -1.4f}, 1, Use::Workbench, "Workbench", 1.8f);
    in.planter({-2.0f, 0, -2.9f}, {0.5f, 1.0f, 0.7f}, {0.25f, 0.5f, 0.2f});
    in.shelf({2.05f, 0, 1.6f}, 3, "Hold");
    in.console({2.0f, 0, 3.8f}, 3, Use::Refiner, "Refiner", 1.4f);
    in.engine({0, 0, 7.0f}, {1.8f, 2.6f, 1.4f}, "Engine");
    in.stations.back().at = {0, 0, 5.7f};
    in.crate({1.6f, 0, 6.2f}, 1.1f, {0.75f, 0.4f, 0.15f});
    in.crate({-1.7f, 0, 5.6f}, 1.1f, {0.3f, 0.45f, 0.5f});
    in.crate({-1.7f, 0, 6.9f}, 1.0f, {0.75f, 0.4f, 0.15f});
    in.hatch({-2.38f, 0, 1.4f}, 1, Use::Hatch, "Hatch");
    in.seat = {-0.75f, 1.25f, -7.7f}, in.entry = {-1.4f, 0, 1.4f}, in.entryYaw = 0.4f;
    t.hullMesh = std::make_shared<redline::Mesh>(y.b.data());
    t.wreckMesh = std::make_shared<redline::Mesh>(wreckOf(y.b.data(), 2, 18));
    return t;
}

ShipType meridian(const Look& look)
{
    ShipType t;
    t.name = "Meridian";
    t.role = "Explorer, crew of six";
    t.about = "Long legs and a laboratory. The one the survey corps put on the recruiting posters.";
    t.crew = 6, t.slots = 60, t.price = 540000;
    t.length = 36, t.width = 26, t.height = 8;
    t.hull = 800, t.tank = 260, t.agility = 0.75f, t.speed = 190, t.pulse = 85000, t.jump = 60, t.legs = 1.9f;
    t.paint = {0.88f, 0.9f, 0.93f}, t.accent = {0.1f, 0.32f, 0.72f};
    Yard y;
    y.plate = look.plate, y.accent = t.accent, y.r = Rng(33);
    y.shell({{-19.5f, 0.9f, 0.3f, 0.25f, 0.1f}, {-17.5f, 1.1f, 1.7f, 1.2f, 0.25f}, {-14.0f, 1.45f, 2.9f, 2.0f, 0.45f}, {-8.0f, 1.55f, 3.6f, 2.35f, 0.6f}, {2.0f, 1.6f, 4.2f, 2.6f, 0.6f}, {10.0f, 1.7f, 4.4f, 2.7f, 0.6f}, {15.0f, 1.9f, 3.4f, 2.2f, 0.5f}, {17.0f, 2.0f, 2.2f, 1.6f, 0.4f}}, 44, 1.2f, 0.3f);
    y.glass(-17.3f, -13.6f, 0.4f, 2.74f, 0.06f);
    y.wing({3.8f, 1.2f, 6.5f}, {13.0f, -0.2f, 13.0f}, 10.5f, 3.2f, 0.7f);
    y.wing({1.6f, 4.0f, 12.0f}, {3.4f, 7.6f, 15.5f}, 5.0f, 2.2f, 0.32f);
    y.engine(t, {5.7f, 1.4f, 9.2f}, 1.5f, 9.0f);
    y.engine(t, {1.5f, 3.1f, 14.0f}, 1.0f, 4.6f);
    y.clutter(-10.0f, 13.0f, 1.7f, 26);
    y.both({3.0f, 0.0f, -13.0f}, {3.35f, 0.35f, -8.4f}, 0.3f);
    y.portholes(-9.0f, 9.5f, 1.9f, 0.3f, 0.75f);
    t.guns = {{3.2f, 0.17f, -13.2f}, {-3.2f, 0.17f, -13.2f}};
    t.gearMesh = std::make_shared<redline::Mesh>(legsMesh({{1.4f, -0.4f, -12.5f}, {-1.4f, -0.4f, -12.5f}, {3.6f, -0.6f, 8.5f}, {-3.6f, -0.6f, 8.5f}}, t.legs, 0.26f, look.plate));
    t.solid = {{{-3.9f, -0.9f, -17.0f}, {3.9f, 4.2f, 17.0f}}};
    t.ramp = {-5.4f, 0, 1.6f};
    t.lamps = {{1.2f, 0.8f, -18.6f, 130}, {-1.2f, 0.8f, -18.6f, 130}};
    Interior& in = t.inside;
    const vec3 white(0.72f, 0.74f, 0.77f), blue(0.2f, 0.45f, 0.9f);
    in.rooms = {{"Bridge", {-2.2f, 0, -16.2f}, {2.2f, 2.6f, -10.6f}, {0.42f, 0.45f, 0.5f}, blue},
                {"Corridor", {-0.85f, 0, -10.4f}, {0.85f, 2.4f, 4.0f}, white, blue},
                {"Laboratory", {1.0f, 0, -10.4f}, {3.4f, 2.5f, -4.0f}, white, {0.3f, 0.8f, 0.5f}},
                {"Quarters", {-3.4f, 0, -10.4f}, {-1.0f, 2.5f, -4.0f}, {0.66f, 0.6f, 0.52f}, blue},
                {"Galley", {1.0f, 0, -3.8f}, {3.7f, 2.5f, 4.0f}, {0.66f, 0.6f, 0.52f}, {0.9f, 0.6f, 0.2f}},
                {"Airlock", {-3.6f, 0, -0.6f}, {-1.0f, 2.5f, 4.0f}, {0.55f, 0.57f, 0.6f}, {0.95f, 0.6f, 0.1f}},
                {"Hold", {-3.8f, 0, 4.2f}, {3.8f, 3.2f, 11.0f}, {0.5f, 0.52f, 0.55f}, blue},
                {"Engine room", {-2.8f, 0, 11.2f}, {2.8f, 3.2f, 15.4f}, {0.42f, 0.42f, 0.44f}, {0.95f, 0.4f, 0.1f}}};
    doorBetween(in, 0, -10.6f, -10.4f);
    doorBetween(in, 0, 4.0f, 4.2f);
    doorBetween(in, 0, 11.0f, 11.2f);
    sideDoor(in, 0.85f, 1.0f, -7.2f);
    sideDoor(in, -1.0f, -0.85f, -7.2f);
    sideDoor(in, 0.85f, 1.0f, 0.0f);
    sideDoor(in, -1.0f, -0.85f, 1.6f);
    window(in, {-2.05f, 0.9f, -16.25f}, {2.05f, 2.35f, -16.15f});
    window(in, {-2.25f, 1.0f, -15.8f}, {-2.15f, 2.2f, -12.0f});
    window(in, {2.15f, 1.0f, -15.8f}, {2.25f, 2.2f, -12.0f});
    window(in, {3.35f, 1.1f, -9.5f}, {3.45f, 1.9f, -5.0f});
    window(in, {-3.45f, 1.1f, -8.2f}, {-3.35f, 1.9f, -6.2f});
    window(in, {3.65f, 1.0f, -2.8f}, {3.75f, 2.0f, 2.6f});
    in.console({0, 0, -15.6f}, 0, Use::Pilot, "Fly", 3.6f);
    in.chair({0, 0, -14.3f}, 0);
    in.chair({-1.4f, 0, -13.6f}, 0);
    in.chair({1.4f, 0, -13.6f}, 0);
    in.stations[0].at = {0, 0, -13.7f};
    in.console({1.75f, 0, -11.6f}, 3, Use::Map, "Star map", 1.5f);
    in.console({3.0f, 0, -7.2f}, 3, Use::Workbench, "Laboratory bench", 3.0f);
    in.planter({2.2f, 0, -10.0f}, {2.0f, 1.2f, 0.6f}, {0.3f, 0.6f, 0.3f});
    in.bunk({-2.9f, 0, -9.2f}, 1);
    in.bunk({-2.9f, 0, -5.2f}, 1);
    in.planter({3.1f, 0, -3.1f}, {0.9f, 1.4f, 0.9f}, {0.3f, 0.55f, 0.2f});
    in.console({3.2f, 0, 1.2f}, 3, Use::Refiner, "Refiner", 2.0f);
    in.hatch({-3.58f, 0, 2.6f}, 1, Use::Hatch, "Hatch");
    in.hatch({-2.3f, 0, -0.58f}, 0, Use::Airlock, "Airlock (spacewalk)");
    in.shelf({3.5f, 0, 6.0f}, 3, "Hold");
    for (int i = 0; i < 6; ++i)
        in.crate({-3.0f + 1.4f * float(i % 2), 0, 6.4f + 1.5f * float(i / 2)}, 1.2f, i % 3 ? vec3(0.3f, 0.42f, 0.55f) : vec3(0.8f, 0.45f, 0.15f));
    in.engine({0, 0, 14.0f}, {2.6f, 3.0f, 1.8f}, "Engine");
    in.stations.back().at = {0, 0, 12.4f};
    in.seat = {0, 1.3f, -14.4f}, in.entry = {-2.6f, 0, 2.6f}, in.entryYaw = 1.5f;
    t.hullMesh = std::make_shared<redline::Mesh>(y.b.data());
    t.wreckMesh = std::make_shared<redline::Mesh>(wreckOf(y.b.data(), 3, 32));
    return t;
}

ShipType anvil(const Look& look)
{
    ShipType t;
    t.name = "Anvil";
    t.role = "Freighter, crew of twelve";
    t.about = "Eighty metres of cargo hold with an engine at one end and an opinion at the other.";
    t.crew = 12, t.slots = 180, t.price = 1900000;
    t.length = 82, t.width = 38, t.height = 18;
    t.hull = 2400, t.tank = 700, t.agility = 0.36f, t.speed = 130, t.pulse = 55000, t.jump = 45, t.legs = 3.6f;
    t.paint = {0.55f, 0.24f, 0.16f}, t.accent = {0.85f, 0.8f, 0.7f};
    Yard y;
    y.plate = look.plate, y.accent = t.accent, y.r = Rng(44);
    y.shell({{-41, 2.5f, 3.4f, 2.2f, 0.7f}, {-38.5f, 2.6f, 5.0f, 3.6f, 0.8f}, {-32, 2.7f, 6.0f, 4.6f, 0.9f}, {-28, 3.6f, 9.0f, 6.0f, 0.95f}, {20, 3.6f, 9.4f, 6.2f, 0.95f}, {28, 3.6f, 8.4f, 5.6f, 0.9f}, {34, 3.8f, 6.4f, 4.6f, 0.8f}}, 52, 2.6f, 0.0f);
    y.glass(-40.4f, -36.6f, 0.5f, 2.64f, 0.08f);
    y.engine(t, {11.4f, 3.4f, 18}, 3.4f, 20);
    y.engine(t, {4.0f, 4.0f, 30}, 2.6f, 11);
    for (int i = 0; i < 6; ++i) { // ribs over the hold
        const float z = -25.0f + 8.4f * float(i);
        y.painted({-9.9f, -2.6f, z}, {9.9f, 10.2f, z + 1.2f}, 0.8f);
    }
    y.wing({9.0f, 8.0f, 24}, {15.0f, 13.5f, 30}, 9, 4, 0.8f);
    y.clutter(-26, 26, 3.4f, 40);
    y.portholes(-37.0f, -29.0f, 2.0f, 0.25f, 0.9f);
    y.both({6.0f, -0.6f, -36}, {6.7f, 0.1f, -29}, 0.3f);
    t.guns = {{6.3f, -0.3f, -36.2f}, {-6.3f, -0.3f, -36.2f}};
    t.gearMesh = std::make_shared<redline::Mesh>(legsMesh({{4.2f, -1.4f, -31}, {-4.2f, -1.4f, -31}, {8.0f, -2.0f, -8}, {-8.0f, -2.0f, -8}, {8.0f, -2.0f, 20}, {-8.0f, -2.0f, 20}}, t.legs, 0.6f, look.plate));
    t.solid = {{{-5.6f, -1.6f, -39}, {5.6f, 7, -28}}, {{-9.2f, -2.4f, -28}, {9.2f, 9.6f, 33}}};
    t.ramp = {-11.5f, 0, -20};
    t.lamps = {{2.5f, 1.5f, -41, 200}, {-2.5f, 1.5f, -41, 200}};
    Interior& in = t.inside;
    const vec3 grey(0.5f, 0.5f, 0.5f), warn(0.95f, 0.65f, 0.1f), cream(0.62f, 0.58f, 0.5f);
    in.rooms = {{"Bridge", {-3.6f, 0, -38.2f}, {3.6f, 3.0f, -32.4f}, {0.42f, 0.42f, 0.43f}, warn},
                {"Spine", {-1.1f, 0, -32.2f}, {1.1f, 2.7f, -22.2f}, grey, warn},
                {"Bunk room", {1.3f, 0, -32.2f}, {5.4f, 2.7f, -22.4f}, cream, warn},
                {"Mess", {-5.4f, 0, -32.2f}, {-1.3f, 2.7f, -22.4f}, cream, warn},
                {"Cargo hold", {-8.6f, 0, -22.0f}, {8.6f, 8.6f, 18.0f}, grey, warn},
                {"Engine hall", {-7.4f, 0, 18.3f}, {7.4f, 7.0f, 30.0f}, {0.42f, 0.4f, 0.38f}, {0.95f, 0.35f, 0.1f}}};
    doorBetween(in, 0, -32.4f, -32.2f, 0, 0.7f);
    doorBetween(in, 0, -22.2f, -22.0f, 0, 0.9f);
    doorBetween(in, 0, 18.0f, 18.3f, 0, 1.4f);
    sideDoor(in, 1.1f, 1.3f, -27.0f);
    sideDoor(in, -1.3f, -1.1f, -27.0f);
    window(in, {-3.4f, 1.0f, -38.25f}, {3.4f, 2.6f, -38.15f});
    window(in, {-3.65f, 1.0f, -37.6f}, {-3.55f, 2.4f, -34.0f});
    window(in, {3.55f, 1.0f, -37.6f}, {3.65f, 2.4f, -34.0f});
    window(in, {5.35f, 1.1f, -30.5f}, {5.45f, 1.9f, -24.5f});
    window(in, {-5.45f, 1.1f, -30.5f}, {-5.35f, 1.9f, -24.5f});
    window(in, {-8.65f, 4.2f, -18.0f}, {-8.55f, 6.4f, 14.0f});
    window(in, {8.55f, 4.2f, -18.0f}, {8.65f, 6.4f, 14.0f});
    in.console({0, 0, -37.4f}, 0, Use::Pilot, "Fly", 5.0f);
    for (float x : {-2.2f, 0.0f, 2.2f})
        in.chair({x, 0, -35.9f}, 0);
    in.stations[0].at = {0, 0, -35.2f};
    in.console({-3.0f, 0, -33.2f}, 1, Use::Map, "Star map", 1.4f);
    for (int i = 0; i < 3; ++i)
        in.bunk({4.8f, 0, -31.0f + 3.4f * float(i)}, 3);
    in.console({-4.9f, 0, -30.0f}, 1, Use::Refiner, "Refiner", 2.2f);
    in.planter({-3.3f, 0, -24.0f}, {2.6f, 1.4f, 1.6f}, {0.3f, 0.5f, 0.22f});
    in.shelf({-8.2f, 0, -20.0f}, 1, "Hold");
    in.console({8.1f, 0, -18.5f}, 3, Use::Workbench, "Workshop", 3.6f);
    in.hatch({-8.58f, 0, -15.0f}, 1, Use::Hatch, "Cargo door");
    in.hatch({8.58f, 0, -12.0f}, 3, Use::Airlock, "Airlock (spacewalk)");
    Rng r(9);
    for (int i = 0; i < 34; ++i) { // the haul, in stacks either side of the way through
        const float x = (i % 2 ? 1.0f : -1.0f) * (3.4f + 2.3f * float((i / 2) % 2)), z = -9.0f + 2.7f * float(i / 4);
        const vec3 c = r.chance(0.5f) ? vec3(0.75f, 0.42f, 0.16f) : (r.chance(0.5f) ? vec3(0.28f, 0.42f, 0.48f) : vec3(0.5f, 0.5f, 0.35f));
        in.crate({x, 0, z}, 2.1f, c);
        if (r.chance(0.5f))
            in.crate({x, 2.1f, z}, 2.0f, c * 0.85f);
    }
    in.engine({0, 0, 26.5f}, {6.0f, 6.0f, 4.0f}, "Engine");
    in.stations.back().at = {0, 0, 23.6f};
    in.seat = {0, 1.35f, -36.0f}, in.entry = {-7.2f, 0, -15.0f}, in.entryYaw = 1.3f;
    t.hullMesh = std::make_shared<redline::Mesh>(y.b.data());
    t.wreckMesh = std::make_shared<redline::Mesh>(wreckOf(y.b.data(), 4, 70));
    return t;
}

ShipType cathedral(const Look& look)
{
    ShipType t;
    t.name = "Cathedral";
    t.role = "Cruiser, crew of sixty";
    t.about = "Built to carry a town between galaxies. There is an orchard. Somebody is always lost in it.";
    t.crew = 60, t.slots = 400, t.price = 8500000;
    t.length = 210, t.width = 84, t.height = 44;
    t.hull = 7000, t.tank = 2000, t.agility = 0.16f, t.speed = 110, t.pulse = 75000, t.jump = 120, t.legs = 7.0f;
    t.paint = {0.62f, 0.66f, 0.7f}, t.accent = {0.78f, 0.6f, 0.24f};
    Yard y;
    y.plate = look.plate, y.accent = t.accent, y.r = Rng(55);
    y.shell({{-108, 4, 1.0f, 0.8f, 0.2f}, {-100, 4.5f, 6, 3.6f, 0.35f}, {-82, 5.5f, 12, 7.5f, 0.5f}, {-50, 7, 18, 11.5f, 0.6f}, {0, 8, 23, 14.5f, 0.65f}, {50, 8.5f, 24, 15.5f, 0.65f}, {82, 9, 18, 12, 0.55f}, {96, 9.5f, 12, 8, 0.5f}}, 64, 5.0f, 0.12f);
    y.glass(-99, -88, 0.45f, 2.69f, 0.15f);
    // The spires that gave it its name, along the back.
    for (int i = 0; i < 5; ++i) {
        const float z = -30.0f + 24.0f * float(i), base = y.at(z).y + y.at(z).h * 0.92f, tall = 9.0f + 3.0f * float(i % 3) + float(i) * 1.6f;
        y.b.loft({{{0, base - 2, z}, 2.6f, 5.0f, vec3(0.92f)}, {{0, base + tall * 0.4f, z + 1.0f}, 1.7f, 3.4f, vec3(0.95f)}, {{0, base + tall, z + 3.0f}, 0.25f, 0.6f, vec3(0.9f)}}, {1, 0, 0}, {0, 0, -1}, 16, Material::Paint);
        y.b.box({-0.2f, base + tall, z + 2.8f}, {0.2f, base + tall + 0.5f, z + 3.2f}, {1, 0.25f, 0.15f}, Material::Emissive, false);
    }
    y.wing({20, 5, 40}, {42, -2, 66}, 52, 16, 3.0f);
    y.engine(t, {24, 6, 52}, 6.2f, 46);
    y.engine(t, {8, 9, 84}, 5.0f, 24);
    y.clutter(-60, 78, 6.0f, 90);
    for (int k = 0; k < 4; ++k)
        y.portholes(-78, 76, 3.6f, 0.08f + 0.17f * float(k), 1.1f);
    y.both({13, -1, -78}, {14.4f, 0.4f, -60}, 0.3f);
    t.guns = {{13.7f, -0.3f, -78.5f}, {-13.7f, -0.3f, -78.5f}};
    t.gearMesh = std::make_shared<redline::Mesh>(legsMesh({{6, -1, -76}, {-6, -1, -76}, {16, -3.5f, -20}, {-16, -3.5f, -20}, {17, -4.5f, 40}, {-17, -4.5f, 40}}, t.legs, 1.4f, look.plate));
    t.solid = {{{-10, -1.5f, -98}, {10, 11, -55}}, {{-20, -5, -55}, {20, 21, 90}}};
    t.ramp = {-24.0f, 0, -20};
    t.lamps = {{4, 2, -105, 300}, {-4, 2, -105, 300}};
    Interior& in = t.inside;
    const vec3 marble(0.72f, 0.71f, 0.68f), brass(0.85f, 0.65f, 0.25f), warm(0.62f, 0.52f, 0.42f);
    in.rooms = {{"Bridge", {-6, 0, -97}, {6, 4.4f, -84}, {0.36f, 0.38f, 0.42f}, brass},
                {"Long gallery", {-2.2f, 0, -83.7f}, {2.2f, 4.0f, -40}, marble, brass},
                {"Captain's rooms", {2.6f, 0, -82}, {9.0f, 3.2f, -70}, warm, brass},
                {"Chart room", {-9.0f, 0, -82}, {-2.6f, 3.2f, -70}, warm, brass},
                {"Crew quarters", {2.6f, 0, -68}, {12.0f, 3.0f, -44}, marble, {0.3f, 0.5f, 0.7f}},
                {"Workshops", {-12.0f, 0, -68}, {-2.6f, 3.4f, -44}, {0.5f, 0.5f, 0.5f}, {0.95f, 0.6f, 0.1f}},
                {"The orchard", {-15, 0, -39.7f}, {15, 13.0f, 6}, marble, brass},
                {"Hangar", {-17, 0, 6.4f}, {17, 11.0f, 46}, {0.45f, 0.46f, 0.48f}, {0.95f, 0.6f, 0.1f}},
                {"Engine hall", {-13, 0, 46.4f}, {13, 12.0f, 76}, {0.4f, 0.38f, 0.38f}, {0.95f, 0.35f, 0.1f}},
                {"Observation deck", {-7, 14.0f, -30}, {7, 18.0f, -6}, marble, brass}};
    doorBetween(in, 0, -84, -83.7f, 0, 1.0f);
    doorBetween(in, 0, -40, -39.7f, 0, 1.6f);
    doorBetween(in, 0, 6, 6.4f, 0, 1.6f);
    doorBetween(in, 0, 46, 46.4f, 0, 1.6f);
    for (const float s : {-1.0f, 1.0f}) {
        const float a = std::min(s * 2.2f, s * 2.6f), c = std::max(s * 2.2f, s * 2.6f);
        sideDoor(in, a, c, -76, 0, 0.8f);
        sideDoor(in, a, c, -56, 0, 0.8f);
        window(in, {s * 6 - 0.05f, 1.0f, -96}, {s * 6 + 0.05f, 3.9f, -86});
        window(in, {s * 15 - 0.05f, 2.4f, -37}, {s * 15 + 0.05f, 10.5f, 3});
        window(in, {s * 7 - 0.05f, 14.7f, -29}, {s * 7 + 0.05f, 17.6f, -7});
        window(in, {s * 17 - 0.05f, 5.0f, 10}, {s * 17 + 0.05f, 9.0f, 42});
    }
    window(in, {8.95f, 0.9f, -81}, {9.05f, 2.8f, -71});
    window(in, {11.95f, 1.0f, -66}, {12.05f, 2.4f, -46});
    window(in, {-5.8f, 0.9f, -97.05f}, {5.8f, 4.1f, -96.95f});
    window(in, {-6.8f, 14.7f, -30.05f}, {6.8f, 17.6f, -29.95f});
    in.console({0, 0, -95.6f}, 0, Use::Pilot, "Fly", 7.0f);
    for (float x : {-3.4f, 0.0f, 3.4f})
        in.chair({x, 0, -93.8f}, 0);
    for (float s : {-1.0f, 1.0f})
        in.console({s * 5.2f, 0, -88.5f}, s > 0 ? 3 : 1, s > 0 ? Use::Map : Use::Missions, s > 0 ? "Star map" : "Ship's log", 3.0f);
    in.stations[0].at = {0, 0, -92.9f};
    in.console({-8.4f, 0, -76}, 1, Use::Map, "Star map", 4.0f);
    in.bunk({8.2f, 0, -80}, 3, "Rest");
    in.planter({6.0f, 0, -71.0f}, {3.0f, 1.4f, 0.9f}, {0.3f, 0.5f, 0.25f});
    for (int i = 0; i < 6; ++i)
        in.bunk({11.2f, 0, -66.0f + 3.6f * float(i)}, 3);
    in.console({-11.4f, 0, -62}, 1, Use::Workbench, "Workshop", 4.0f);
    in.console({-11.4f, 0, -51}, 1, Use::Refiner, "Refiner", 4.0f);
    in.shelf({-7.0f, 0, -44.5f}, 2, "Hold");
    for (int i = 0; i < 12; ++i) // the orchard's beds
        in.planter({(i % 2 ? 1.0f : -1.0f) * (5.5f + 5.6f * float((i / 2) % 2)), 0, -36.0f + 13.0f * float(i / 4)}, {3.6f, 1.6f, 8.0f}, i % 3 ? vec3(0.28f, 0.52f, 0.2f) : vec3(0.5f, 0.55f, 0.2f));
    in.lift({0, 0, -18}, int(in.stations.size()) + 1, "Up to the observation deck");
    in.lift({0, 14.0f, -18}, int(in.stations.size()) - 1, "Down to the orchard");
    Rng r(12);
    for (int i = 0; i < 16; ++i)
        in.crate({(i % 2 ? 1.0f : -1.0f) * (12.0f + 2.8f * float(i % 4 / 2)), 0, 12.0f + 3.2f * float(i / 4) * 2.0f}, 2.3f, r.chance(0.5f) ? vec3(0.75f, 0.42f, 0.16f) : vec3(0.28f, 0.42f, 0.48f));
    in.hatch({-16.98f, 0, 26}, 1, Use::Hatch, "Boarding ramp");
    in.hatch({16.98f, 0, 26}, 3, Use::Airlock, "Airlock (spacewalk)");
    in.engine({-6.5f, 0, 66}, {6, 10, 6}, "Port engine");
    in.engine({6.5f, 0, 66}, {6, 10, 6}, "Starboard engine");
    in.seat = {0, 1.4f, -93.9f}, in.entry = {-15.6f, 0, 26}, in.entryYaw = 1.5f;
    t.hullMesh = std::make_shared<redline::Mesh>(y.b.data());
    t.wreckMesh = std::make_shared<redline::Mesh>(wreckOf(y.b.data(), 5, 180));
    return t;
}
} // namespace

std::vector<ShipType> makeShips(const Look& look)
{
    std::vector<ShipType> s{wren(look), packhorse(look), meridian(look), anvil(look), cathedral(look)};
    const auto fire = std::make_shared<redline::Mesh>(flame());
    for (ShipType& t : s) {
        t.flameMesh = fire;
        t.inside.build(look);
    }
    return s;
}

} // namespace farwake
