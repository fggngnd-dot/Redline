#include "destruction/Craters.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <istream>
#include <ostream>
#include <sstream>

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/trigonometric.hpp>

namespace sandbox::destruction {
using redline::Material;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kSides = 32; // the cut: a 32-gon (the bowl's rings share its corners)

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float hashUnit(uint32_t seed, uint32_t k)
{
    uint32_t h = seed * 0x9E3779B1u ^ (k + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return float(h & 0xFFFFFFu) / float(0x1000000);
}

// Smooth bumps round the rim, so no two craters are the same circle.
float rimWobble(uint32_t seed, float angle)
{
    const float a = hashUnit(seed, 1) * 6.2832f, b = hashUnit(seed, 2) * 6.2832f, c = hashUnit(seed, 3) * 6.2832f;
    return 0.05f * std::sin(3.0f * angle + a) + 0.025f * std::sin(5.0f * angle + b) + 0.015f * std::sin(9.0f * angle + c);
}

float valueNoise(glm::vec2 p, uint32_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto at = [&](int dx, int dz) {
        return hashUnit(seed ^ uint32_t(int(i.x) + dx) * 73856093u, uint32_t(int(i.y) + dz) * 19349663u);
    };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(at(0, 0), at(1, 0), u.x), glm::mix(at(0, 1), at(1, 1), u.x), u.y);
}

Material materialOf(const Vertex& v) { return Material(int(v.material + 0.5f)); }

bool groundMaterial(Material m)
{
    return m == Material::Asphalt || m == Material::Concrete || m == Material::Terrain || m == Material::Rock ||
           m == Material::Plain;
}

// --- clipping a triangle by the cut ----------------------------------------

using Poly = std::vector<Vertex>;

Vertex lerpVertex(const Vertex& a, const Vertex& b, float t)
{
    Vertex v = a;
    v.position = glm::mix(a.position, b.position, t);
    const glm::vec3 n = glm::mix(a.normal, b.normal, t);
    const float l = glm::length(n);
    v.normal = l > 1e-6f ? n / l : a.normal;
    v.color = glm::mix(a.color, b.color, t);
    v.uv = glm::mix(a.uv, b.uv, t);
    if (materialOf(a) == Material::Terrain)
        v.uv.x = a.uv.x; // the terrain packs its texture numbers there
    return v;
}

struct Cut {
    glm::vec2 centre{0.0f};
    float reach = 0.0f;
    glm::vec2 corner[kSides];
    glm::vec2 outward[kSides];
    // > 0 outside edge i's line.
    float side(int i, glm::vec3 p) const { return glm::dot(glm::vec2(p.x, p.z) - corner[i], outward[i]); }
};

Cut makeCut(const GroundCrater& c, float reach)
{
    Cut k;
    k.centre = c.centre;
    k.reach = reach;
    for (int i = 0; i < kSides; ++i) {
        const float a = 2.0f * kPi * float(i) / float(kSides);
        k.corner[i] = c.centre + k.reach * glm::vec2(std::cos(a), std::sin(a));
    }
    for (int i = 0; i < kSides; ++i) {
        const glm::vec2 e = k.corner[(i + 1) % kSides] - k.corner[i];
        glm::vec2 n{e.y, -e.x};
        if (glm::dot(n, k.centre - k.corner[i]) > 0.0f)
            n = -n;
        k.outward[i] = glm::normalize(n);
    }
    return k;
}

// Keeps the part of `in` on one side of edge i (outside = true: beyond it).
Poly clipEdge(const Poly& in, const Cut& k, int i, bool outside)
{
    Poly out;
    const size_t n = in.size();
    for (size_t j = 0; j < n; ++j) {
        const Vertex& a = in[j];
        const Vertex& b = in[(j + 1) % n];
        float sa = k.side(i, a.position), sb = k.side(i, b.position);
        if (!outside)
            sa = -sa, sb = -sb;
        const bool ina = sa >= 0.0f, inb = sb >= 0.0f;
        if (ina)
            out.push_back(a);
        if (ina != inb)
            out.push_back(lerpVertex(a, b, sa / (sa - sb)));
    }
    if (out.size() < 3)
        out.clear();
    return out;
}

// --- finding the ground the cut took ----------------------------------------

struct GroundTri {
    Vertex v[3];
    float minX, minZ, maxX, maxZ;
    bool paint; // flat Plain (road paint): only used where nothing else is
};

GroundTri makeGroundTri(const Vertex& a, const Vertex& b, const Vertex& c)
{
    GroundTri g{{a, b, c}, 0, 0, 0, 0, false};
    g.minX = std::min({a.position.x, b.position.x, c.position.x});
    g.maxX = std::max({a.position.x, b.position.x, c.position.x});
    g.minZ = std::min({a.position.z, b.position.z, c.position.z});
    g.maxZ = std::max({a.position.z, b.position.z, c.position.z});
    g.paint = materialOf(a) == Material::Plain;
    return g;
}

bool barycentric(const GroundTri& g, glm::vec2 p, glm::vec3& w)
{
    if (p.x < g.minX - 1e-3f || p.x > g.maxX + 1e-3f || p.y < g.minZ - 1e-3f || p.y > g.maxZ + 1e-3f)
        return false;
    const glm::vec2 a{g.v[0].position.x, g.v[0].position.z}, b{g.v[1].position.x, g.v[1].position.z},
        c{g.v[2].position.x, g.v[2].position.z};
    const float den = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
    if (std::abs(den) < 1e-9f)
        return false;
    w.x = ((b.y - c.y) * (p.x - c.x) + (c.x - b.x) * (p.y - c.y)) / den;
    w.y = ((c.y - a.y) * (p.x - c.x) + (a.x - c.x) * (p.y - c.y)) / den;
    w.z = 1.0f - w.x - w.y;
    return w.x >= -1e-3f && w.y >= -1e-3f && w.z >= -1e-3f;
}

// The top of the ground at p (paint only where there's nothing else), or null.
const GroundTri* groundAtPoint(const std::vector<GroundTri>& tris, glm::vec2 p, float& height, glm::vec3& weights)
{
    const GroundTri* best = nullptr;
    bool bestPaint = true;
    float bestY = -1e30f;
    for (const GroundTri& g : tris) {
        glm::vec3 w;
        if (!barycentric(g, p, w))
            continue;
        const float y = w.x * g.v[0].position.y + w.y * g.v[1].position.y + w.z * g.v[2].position.y;
        const bool better = !best || (bestPaint && !g.paint) || (g.paint == bestPaint && y > bestY);
        if (!better)
            continue;
        best = &g;
        bestPaint = g.paint;
        bestY = y;
        weights = w;
    }
    height = bestY;
    return best;
}

Vertex sampleVertex(const GroundTri& g, glm::vec2 p)
{
    glm::vec3 w(1.0f / 3.0f);
    // (extrapolating a little past the triangle is fine for colours and uvs)
    const glm::vec2 a{g.v[0].position.x, g.v[0].position.z}, b{g.v[1].position.x, g.v[1].position.z},
        c{g.v[2].position.x, g.v[2].position.z};
    const float den = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
    if (std::abs(den) > 1e-9f) {
        w.x = ((b.y - c.y) * (p.x - c.x) + (c.x - b.x) * (p.y - c.y)) / den;
        w.y = ((c.y - a.y) * (p.x - c.x) + (a.x - c.x) * (p.y - c.y)) / den;
        w.z = 1.0f - w.x - w.y;
    }
    Vertex v = g.v[0];
    v.color = glm::clamp(w.x * g.v[0].color + w.y * g.v[1].color + w.z * g.v[2].color, glm::vec3(0.0f), glm::vec3(1.0f));
    v.uv = w.x * g.v[0].uv + w.y * g.v[1].uv + w.z * g.v[2].uv;
    if (materialOf(v) == Material::Terrain)
        v.uv.x = g.v[0].uv.x;
    return v;
}

void addTri(MeshData& d, Vertex a, Vertex b, Vertex c)
{
    const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
    if (n.y < 0.0f)
        std::swap(b, c);
    const auto base = uint32_t(d.vertices.size());
    d.vertices.push_back(a);
    d.vertices.push_back(b);
    d.vertices.push_back(c);
    d.indices.insert(d.indices.end(), {base, base + 1, base + 2});
}

// A box turned by `basis` (columns = its axes), every face its own normal.
void orientedBox(MeshData& d, const glm::vec3& centre, const glm::mat3& basis, const glm::vec3& half, const Vertex& look)
{
    glm::vec3 p[8];
    for (int i = 0; i < 8; ++i)
        p[i] = centre + basis * glm::vec3((i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y, (i & 4) ? half.z : -half.z);
    const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& f : faces) {
        glm::vec3 n = glm::normalize(glm::cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]));
        const glm::vec3 mid = (p[f[0]] + p[f[2]]) * 0.5f;
        int q[4] = {f[0], f[1], f[2], f[3]};
        if (glm::dot(n, mid - centre) < 0.0f) {
            std::swap(q[1], q[3]);
            n = -n;
        }
        const auto base = uint32_t(d.vertices.size());
        for (int k = 0; k < 4; ++k) {
            Vertex v = look;
            v.position = p[q[k]];
            v.normal = n;
            v.uv = glm::vec2(p[q[k]].x + p[q[k]].y, p[q[k]].z - p[q[k]].y);
            if (materialOf(look) == Material::Metal)
                v.uv.x = look.uv.x;
            d.vertices.push_back(v);
        }
        d.indices.insert(d.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
}

// A traffic cone: black foot, orange body with a white collar.
void cone(MeshData& d, const glm::vec3& base)
{
    Vertex look;
    look.material = float(Material::Plain);
    look.layer = -1.0f;
    look.color = {0.05f, 0.05f, 0.05f};
    orientedBox(d, base + glm::vec3(0.0f, 0.015f, 0.0f), glm::mat3(1.0f), {0.18f, 0.015f, 0.18f}, look);
    const int seg = 10;
    const float bands[4][3] = {{0.03f, 0.40f, 0.0f}, {0.40f, 0.52f, 1.0f}, {0.52f, 0.72f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    for (int b = 0; b < 3; ++b) {
        const float y0 = bands[b][0], y1 = bands[b][1];
        const float r0 = glm::mix(0.15f, 0.025f, y0 / 0.72f), r1 = glm::mix(0.15f, 0.025f, y1 / 0.72f);
        const glm::vec3 col = bands[b][2] > 0.5f ? glm::vec3(0.92f) : glm::vec3(1.0f, 0.32f, 0.04f);
        for (int s = 0; s < seg; ++s) {
            const float a0 = 2.0f * kPi * float(s) / float(seg), a1 = 2.0f * kPi * float(s + 1) / float(seg);
            const glm::vec3 d0{std::cos(a0), 0.0f, std::sin(a0)}, d1{std::cos(a1), 0.0f, std::sin(a1)};
            Vertex v[4];
            const glm::vec3 pos[4] = {base + d0 * r0 + glm::vec3(0, y0, 0), base + d1 * r0 + glm::vec3(0, y0, 0),
                                      base + d1 * r1 + glm::vec3(0, y1, 0), base + d0 * r1 + glm::vec3(0, y1, 0)};
            const glm::vec3 nrm[4] = {glm::normalize(d0 + glm::vec3(0, 0.18f, 0)), glm::normalize(d1 + glm::vec3(0, 0.18f, 0)),
                                      glm::normalize(d1 + glm::vec3(0, 0.18f, 0)), glm::normalize(d0 + glm::vec3(0, 0.18f, 0))};
            for (int k = 0; k < 4; ++k) {
                v[k] = look;
                v[k].color = col;
                v[k].position = pos[k];
                v[k].normal = nrm[k];
            }
            const auto base0 = uint32_t(d.vertices.size());
            for (const Vertex& q : v)
                d.vertices.push_back(q);
            // outward faces: counter-clockwise seen from outside
            d.indices.insert(d.indices.end(), {base0, base0 + 2, base0 + 1, base0, base0 + 3, base0 + 2});
        }
    }
}

// The plates' layout: 10 x 8 ft (3.05 x 2.44 m) sheets lapped over the hole,
// turned with the crater's own seed (as the patch is).
struct PlateLayout {
    glm::vec2 ax{1.0f, 0.0f}, az{0.0f, 1.0f};
    int nx = 1, nz = 1;
};
PlateLayout plateLayout(const GroundCrater& c)
{
    PlateLayout l;
    const float a = hashUnit(c.seed, 7) * kPi;
    l.ax = {std::cos(a), std::sin(a)};
    l.az = {-l.ax.y, l.ax.x};
    const float cover = c.radius * 1.15f + 0.3f;
    l.nx = std::max(1, int(std::ceil(2.0f * cover / 2.9f)));
    l.nz = std::max(1, int(std::ceil(2.0f * cover / 2.3f)));
    return l;
}

} // namespace

bool underPlates(const GroundCrater& c, glm::vec2 p)
{
    if (c.soil || c.stage != GroundCrater::Stage::Plated)
        return false;
    const PlateLayout l = plateLayout(c);
    const glm::vec2 d = p - c.centre;
    return std::abs(glm::dot(d, l.ax)) < float(l.nx) * 1.45f + 0.08f && std::abs(glm::dot(d, l.az)) < float(l.nz) * 1.15f + 0.08f;
}

CraterSize craterSize(float tntKg, float height, bool soil)
{
    CraterSize out;
    if (tntKg <= 0.0f)
        return out;
    const float w3 = std::cbrt(tntKg);
    // Height of burst, scaled: the crater shrinks as the charge rises and
    // there's none past ~1.5 m/kg^(1/3).
    const float lambda = std::max(0.0f, height) / w3;
    const float hob = std::clamp(1.0f - 0.72f * std::max(0.0f, lambda - 0.15f), 0.0f, 1.0f);
    float diameter = 0.8f * w3 * hob;
    if (!soil)
        diameter *= 0.62f;
    out.radius = diameter * 0.5f;
    out.depth = diameter * (soil ? 0.27f : 0.21f);
    if (out.radius < 0.3f)
        out = {};
    return out;
}

float craterDrop(const GroundCrater& c, glm::vec2 p, bool* inside)
{
    const glm::vec2 d = p - c.centre;
    const float dist = glm::length(d);
    const float angle = std::atan2(d.y, d.x);
    const float rim = c.radius * (1.0f + rimWobble(c.seed, angle));
    const float r = dist / std::max(rim, 0.01f);
    const bool grassed = c.soil && c.stage == GroundCrater::Stage::Patched;
    if (c.stage == GroundCrater::Stage::Patched && !c.soil) {
        // A saw-cut rectangular patch of fresh asphalt, flush.
        if (inside) {
            const float a = hashUnit(c.seed, 7) * kPi;
            const glm::vec2 ax{std::cos(a), std::sin(a)};
            const float u = std::abs(glm::dot(d, ax)), v = std::abs(glm::dot(d, glm::vec2(-ax.y, ax.x)));
            *inside = u < c.radius * 1.18f && v < c.radius * 1.12f;
        }
        return 0.0f;
    }
    float drop = 0.0f;
    if (r < 1.0f) {
        const float bowl = std::pow(1.0f - r * r, 0.8f);
        drop = c.depth * bowl * (0.9f + 0.22f * valueNoise(p * 1.7f, c.seed));
        if (!c.soil)
            drop += 0.10f * smooth(1.0f, 0.94f, r); // through the asphalt course
        if (grassed)
            drop *= 0.6f; // washed in, settled
    }
    if (!grassed) {
        const float lip = c.depth * (c.soil ? 0.14f : 0.06f);
        drop -= lip * (r < 1.0f ? smooth(0.78f, 1.0f, r) : smooth(1.32f, 1.0f, r));
    }
    if (inside)
        *inside = grassed ? false : r < 1.0f;
    return drop;
}

void carveCraters(MeshData& data, const std::vector<GroundCrater>& craters, glm::vec2 lo, glm::vec2 hi, bool far, bool collision)
{
    const Surfaces& sf = surfaces();
    const glm::vec3 org = data.origin;
    for (const GroundCrater& c : craters) {
        const float reach = craterReach(c);
        if (far && c.radius < 1.4f)
            continue;
        const float spread = c.radius * 3.2f; // thrown chunks land out to here
        if (c.centre.x + spread < lo.x || c.centre.x - spread > hi.x || c.centre.y + spread < lo.y || c.centre.y - spread > hi.y)
            continue;
        const Cut k = makeCut(c, reach);
        // Road paint stops just short of the hole (past the rim's widest
        // wobble), lying on over the low lip round it.
        const Cut paintCut = makeCut(c, c.radius * 1.1f);
        const bool ownsCentre = c.centre.x >= lo.x && c.centre.x < hi.x && c.centre.y >= lo.y && c.centre.y < hi.y;
        const float yLo = c.surfaceY - 1.6f, yHi = c.surfaceY + 0.6f;

        std::vector<GroundTri> taken;   // ground inside the cut (heights and looks for the bowl)
        std::vector<GroundTri> around;  // ground out to the spread (where the chunks land)
        MeshData out;
        out.origin = data.origin;
        out.vertices = data.vertices;
        out.indices.reserve(data.indices.size());
        for (size_t t = 0; t + 2 < data.indices.size(); t += 3) {
            Vertex v[3] = {data.vertices[data.indices[t]], data.vertices[data.indices[t + 1]], data.vertices[data.indices[t + 2]]};
            for (Vertex& q : v)
                q.position += org;
            const Material m = materialOf(v[0]);
            bool inBand = m != Material::Water && m != Material::LightSprite;
            float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f;
            for (const Vertex& q : v) {
                inBand = inBand && q.position.y >= yLo && q.position.y <= yHi;
                minX = std::min(minX, q.position.x), maxX = std::max(maxX, q.position.x);
                minZ = std::min(minZ, q.position.z), maxZ = std::max(maxZ, q.position.z);
            }
            const glm::vec3 gn = glm::cross(v[1].position - v[0].position, v[2].position - v[0].position);
            const float gl = glm::length(gn);
            const bool flat = gl > 1e-8f && gn.y / gl > 0.5f;
            if (inBand && flat && groundMaterial(m) && maxX > c.centre.x - spread && minX < c.centre.x + spread &&
                maxZ > c.centre.y - spread && minZ < c.centre.y + spread && v[0].position.y <= c.surfaceY + 0.35f)
                around.push_back(makeGroundTri(v[0], v[1], v[2]));
            const bool paint = m == Material::Plain && flat && std::max({v[0].position.y, v[1].position.y, v[2].position.y}) < c.surfaceY + 0.1f &&
                               !c.soil;
            const Cut& cut = paint ? paintCut : k;
            bool touches = inBand && maxX > c.centre.x - cut.reach && minX < c.centre.x + cut.reach && maxZ > c.centre.y - cut.reach &&
                           minZ < c.centre.y + cut.reach;
            if (touches) {
                for (int i = 0; i < kSides && touches; ++i)
                    if (cut.side(i, v[0].position) >= 0.0f && cut.side(i, v[1].position) >= 0.0f && cut.side(i, v[2].position) >= 0.0f)
                        touches = false; // wholly outside one edge: outside the cut
            }
            if (!touches) {
                out.indices.insert(out.indices.end(), {data.indices[t], data.indices[t + 1], data.indices[t + 2]});
                continue;
            }
            // Outside parts stay; the inside part is the ground the bowl replaces.
            Poly cur{v[0], v[1], v[2]};
            for (int i = 0; i < kSides && !cur.empty(); ++i) {
                const Poly outside = clipEdge(cur, cut, i, true);
                for (size_t j = 1; j + 1 < outside.size(); ++j) {
                    const auto base = uint32_t(out.vertices.size());
                    for (const Vertex* q : {&outside[0], &outside[j], &outside[j + 1]}) {
                        Vertex r = *q;
                        r.position -= org;
                        out.vertices.push_back(r);
                    }
                    out.indices.insert(out.indices.end(), {base, base + 1, base + 2});
                }
                cur = clipEdge(cur, cut, i, false);
            }
            if (paint)
                continue;
            if (flat && groundMaterial(m) && v[0].position.y <= c.surfaceY + 0.35f)
                for (size_t j = 1; j + 1 < cur.size(); ++j)
                    taken.push_back(makeGroundTri(cur[0], cur[j], cur[j + 1]));
        }
        data.vertices = std::move(out.vertices);
        data.indices = std::move(out.indices);
        if (!ownsCentre)
            continue;

        // The bowl: rings round the centre, the outer one on the cut's corners.
        MeshData bowl;
        const int rings = far ? 5 : std::clamp(int(reach / 0.16f), 8, 44);
        struct Node {
            glm::vec3 p{0.0f};
            glm::vec3 n{0.0f};
            const GroundTri* src = nullptr;
            bool inside = false;
        };
        std::vector<Node> nodes(size_t(1 + rings * kSides));
        auto node = [&](int ring, int s) -> Node& { return ring == 0 ? nodes[0] : nodes[size_t(1 + (ring - 1) * kSides + (s % kSides))]; };
        float fallback = c.surfaceY;
        for (int ring = 0; ring <= rings; ++ring)
            for (int s = 0; s < (ring == 0 ? 1 : kSides); ++s) {
                const float a = 2.0f * kPi * float(s) / float(kSides);
                const float rho = reach * float(ring) / float(rings);
                const glm::vec2 p = c.centre + rho * glm::vec2(std::cos(a), std::sin(a));
                float h = 0.0f;
                glm::vec3 w;
                Node& nd = node(ring, s);
                nd.src = groundAtPoint(taken, p, h, w);
                if (!nd.src)
                    h = fallback;
                else if (ring == 0)
                    fallback = h;
                nd.p = {p.x, h - craterDrop(c, p, &nd.inside), p.y};
            }
        // Normals from the faces round each node.
        auto face = [&](int r0, int s0, int r1, int s1, int r2, int s2) {
            Node &a = node(r0, s0), &b = node(r1, s1), &d = node(r2, s2);
            glm::vec3 n = glm::cross(b.p - a.p, d.p - a.p);
            if (n.y < 0.0f)
                n = -n;
            a.n += n, b.n += n, d.n += n;
        };
        for (int s = 0; s < kSides; ++s) {
            face(0, 0, 1, s, 1, s + 1);
            for (int ring = 1; ring < rings; ++ring) {
                face(ring, s, ring + 1, s, ring + 1, s + 1);
                face(ring, s, ring + 1, s + 1, ring, s + 1);
            }
        }
        for (Node& nd : nodes)
            nd.n = glm::length(nd.n) > 1e-9f ? glm::normalize(nd.n) : glm::vec3(0, 1, 0);
        // Soil: dark loam; under a street the crushed-stone base course first.
        const glm::vec3 soilColour{0.36f, 0.29f, 0.23f}, baseColour{0.62f, 0.6f, 0.57f};
        auto emit = [&](int r0, int s0, int r1, int s1, int r2, int s2) {
            const Node* t[3] = {&node(r0, s0), &node(r1, s1), &node(r2, s2)};
            const glm::vec3 mid = (t[0]->p + t[1]->p + t[2]->p) / 3.0f;
            bool inside = false;
            craterDrop(c, {mid.x, mid.z}, &inside);
            float h = 0.0f;
            glm::vec3 w;
            const GroundTri* src = groundAtPoint(taken, {mid.x, mid.z}, h, w);
            const float rr = glm::length(glm::vec2(mid.x, mid.z) - c.centre) / std::max(c.radius, 0.01f);
            // Fresh dirt round a hole in soil (the terrain's own colours can't be sooted).
            const bool dirt = c.soil && c.stage != GroundCrater::Stage::Patched && rr < 1.25f;
            Vertex v[3];
            for (int i = 0; i < 3; ++i) {
                const glm::vec2 p{t[i]->p.x, t[i]->p.z};
                if (src && !inside && !dirt) {
                    v[i] = sampleVertex(*src, p);
                    // (outside a patch it's as it was; round a fresh hole, soot)
                    if (c.stage != GroundCrater::Stage::Patched && materialOf(v[i]) != Material::Terrain)
                        v[i].color *= 1.0f - 0.45f * c.scorch * smooth(1.7f, 1.0f, rr); // soot round the rim
                } else if (src && inside && c.stage == GroundCrater::Stage::Patched) {
                    v[i] = sampleVertex(*src, p); // the patch: newer, darker asphalt
                    v[i].material = float(Material::Asphalt);
                    v[i].layer = float(sf.asphalt);
                    v[i].color = glm::vec3(0.58f, 0.58f, 0.6f);
                    v[i].uv = {p.x, -p.y};
                } else {
                    v[i] = Vertex{};
                    v[i].material = float(Material::Concrete);
                    const float down = std::max(0.0f, c.surfaceY - t[i]->p.y);
                    const bool stone = !c.soil && down < 0.32f;
                    v[i].layer = float(stone && sf.rock >= 0 ? sf.rock : sf.sand);
                    glm::vec3 col = c.soil ? soilColour : stone ? baseColour : soilColour;
                    col *= 0.85f + 0.3f * valueNoise(p * 3.1f, c.seed ^ 0x55u);
                    col *= 1.0f - 0.62f * c.scorch * (0.3f + 0.7f * smooth(1.1f, 0.1f, rr));
                    v[i].color = col;
                    v[i].uv = {p.x, -p.y};
                }
                v[i].position = t[i]->p - org;
                v[i].normal = t[i]->n;
            }
            addTri(bowl, v[0], v[1], v[2]);
        };
        for (int s = 0; s < kSides; ++s) {
            emit(0, 0, 1, s, 1, s + 1);
            for (int ring = 1; ring < rings; ++ring) {
                emit(ring, s, ring + 1, s, ring + 1, s + 1);
                emit(ring, s, ring + 1, s + 1, ring, s + 1);
            }
        }

        // What it threw out: clods of dirt, and torn slabs of asphalt off a street.
        auto groundY = [&](glm::vec2 p, float& y) {
            glm::vec3 w;
            float h = 0.0f;
            const GroundTri* g = groundAtPoint(around, p, h, w);
            if (!g)
                return false;
            y = h - (glm::length(p - c.centre) < reach ? craterDrop(c, p) : 0.0f);
            return true;
        };
        const bool fresh = c.stage == GroundCrater::Stage::Open || c.stage == GroundCrater::Stage::Coned;
        if (!far && fresh) {
            const int count = std::min(90, int(10.0f + 26.0f * c.radius));
            for (int i = 0; i < count; ++i) {
                const float a = hashUnit(c.seed, 100 + uint32_t(i)) * 2.0f * kPi;
                const float u = hashUnit(c.seed, 300 + uint32_t(i));
                const float dist = c.radius * (0.55f + 2.4f * std::pow(u, 1.8f));
                const glm::vec2 p = c.centre + dist * glm::vec2(std::cos(a), std::sin(a));
                float y = 0.0f;
                if (!groundY(p, y))
                    continue;
                const float big = hashUnit(c.seed, 500 + uint32_t(i));
                const float size = (0.05f + 0.22f * big * big) * std::clamp(0.55f + c.radius * 0.35f, 0.6f, 1.6f) *
                                   (1.0f - 0.5f * smooth(1.2f, 3.0f, dist / c.radius));
                const bool slab = !c.soil && hashUnit(c.seed, 700 + uint32_t(i)) < 0.45f;
                // Torn asphalt: 5-10 cm thick (a city street's wearing and binder courses).
                const glm::vec3 half = slab ? glm::vec3(size * 0.95f, 0.03f + 0.02f * big, size * 0.75f)
                                            : glm::vec3(size * 0.6f, size * 0.42f, size * 0.5f);
                if (collision && (!slab || size < 0.3f))
                    continue; // little ones are only for the eye
                const float yaw = hashUnit(c.seed, 900 + uint32_t(i)) * 2.0f * kPi;
                const float tilt = (hashUnit(c.seed, 1100 + uint32_t(i)) - 0.5f) * (slab ? 1.3f : 1.6f);
                const float roll = (hashUnit(c.seed, 1300 + uint32_t(i)) - 0.5f) * (slab ? 0.6f : 1.6f);
                const glm::mat3 basis = glm::mat3(glm::vec3(std::cos(yaw), 0, -std::sin(yaw)), glm::vec3(0, 1, 0),
                                                  glm::vec3(std::sin(yaw), 0, std::cos(yaw))) *
                                        glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, std::cos(tilt), std::sin(tilt)),
                                                  glm::vec3(0, -std::sin(tilt), std::cos(tilt))) *
                                        glm::mat3(glm::vec3(std::cos(roll), std::sin(roll), 0), glm::vec3(-std::sin(roll), std::cos(roll), 0),
                                                  glm::vec3(0, 0, 1));
                Vertex look;
                if (slab) {
                    look.material = float(Material::Asphalt);
                    look.layer = float(sf.asphalt);
                    look.color = glm::vec3(0.5f + 0.15f * hashUnit(c.seed, 1600 + uint32_t(i))) * (1.0f - 0.35f * c.scorch);
                } else {
                    look.material = float(Material::Concrete);
                    look.layer = float(sf.sand);
                    look.color = soilColour * (0.75f + 0.4f * hashUnit(c.seed, 1500 + uint32_t(i))) * (1.0f - 0.4f * c.scorch);
                }
                orientedBox(bowl, glm::vec3(p.x, y + half.y * 0.35f, p.y) - org, basis, half, look);
            }
        }
        // The city's response on a street: cones round it, then steel road plates over it.
        if (!c.soil && !far) {
            if (c.stage == GroundCrater::Stage::Coned && !collision) {
                const float ring = c.radius * 1.75f + 0.5f;
                const int cones = std::clamp(int(2.0f * kPi * ring / 1.6f), 5, 16);
                for (int i = 0; i < cones; ++i) {
                    const float a = 2.0f * kPi * (float(i) + 0.5f * hashUnit(c.seed, 1700 + uint32_t(i))) / float(cones);
                    const glm::vec2 p = c.centre + ring * glm::vec2(std::cos(a), std::sin(a));
                    float y = 0.0f;
                    if (groundY(p, y))
                        cone(bowl, glm::vec3(p.x, y, p.y) - org);
                }
            }
            if (c.stage == GroundCrater::Stage::Plated) {
                // 10 x 8 ft (3.05 x 2.44 m) plates, 1 in (25 mm) thick, lapped over the hole.
                const PlateLayout l = plateLayout(c);
                const glm::vec2 ax = l.ax, az = l.az;
                const int nx = l.nx, nz = l.nz;
                for (int ix = 0; ix < nx; ++ix)
                    for (int iz = 0; iz < nz; ++iz) {
                        const float u = (float(ix) - float(nx - 1) * 0.5f) * 2.9f, v = (float(iz) - float(nz - 1) * 0.5f) * 2.3f;
                        const glm::vec2 p = c.centre + ax * u + az * v;
                        // Mill-scaled steel going to rust where the tyres don't polish it.
                        // (Concrete's shading, untextured: Plain this flat and low is
                        // taken for road paint and left out of the solid ground.)
                        Vertex look;
                        look.material = float(Material::Concrete);
                        look.layer = -1.0f;
                        const float rust = hashUnit(c.seed, 1900 + uint32_t(ix * 7 + iz));
                        look.color = glm::mix(glm::vec3(0.16f, 0.16f, 0.17f), glm::vec3(0.25f, 0.16f, 0.11f), rust * 0.5f);
                        // 25 mm of steel on a bed of cold patch, over the paint (and lapped).
                        const float y = c.surfaceY + 0.0175f + 0.006f * float((ix + iz) & 1);
                        const glm::mat3 basis(glm::vec3(ax.x, 0, ax.y), glm::vec3(0, 1, 0), glm::vec3(az.x, 0, az.y));
                        orientedBox(bowl, glm::vec3(p.x, y, p.y) - org, basis, {1.525f, 0.0275f, 1.22f}, look);
                    }
            }
        }
        const auto shift = uint32_t(data.vertices.size());
        data.vertices.insert(data.vertices.end(), bowl.vertices.begin(), bowl.vertices.end());
        for (uint32_t i : bowl.indices)
            data.indices.push_back(i + shift);
    }
    if (!craters.empty()) {
        data.bounds = {};
        for (const Vertex& v : data.vertices)
            data.bounds.include(v.position);
    }
}

// --- the system ---------------------------------------------------------------

CraterSystem::CraterSystem(std::shared_ptr<const World> world) : m_world(std::move(world)) {}

const GroundCrater* CraterSystem::blast(const glm::vec3& surface, float tntKg, float height, bool soil)
{
    const CraterSize size = craterSize(tntKg, height, soil);
    if (size.radius <= 0.0f)
        return nullptr;
    GroundCrater c;
    c.centre = {surface.x, surface.z};
    c.radius = size.radius;
    c.depth = size.depth;
    c.surfaceY = surface.y;
    c.soil = soil;
    m_seed = m_seed * 1664525u + 1013904223u;
    c.seed = m_seed;
    // A second charge in (or next to) a crater makes one bigger hole.
    for (size_t i = 0; i < m_craters.size(); ++i) {
        GroundCrater& o = m_craters[i];
        const float d = glm::length(o.centre - c.centre);
        if (d > (o.radius + c.radius) * 0.9f)
            continue;
        const float wo = o.radius * o.radius * o.radius, wc = c.radius * c.radius * c.radius;
        GroundCrater m = o;
        m.centre = (o.centre * wo + c.centre * wc) / (wo + wc);
        m.radius = std::max({o.radius, c.radius, (d + o.radius + c.radius) * 0.5f});
        m.depth = std::max(o.stage == GroundCrater::Stage::Patched ? 0.0f : o.depth, c.depth) * 1.06f + 0.02f;
        m.depth = std::min(m.depth, m.radius * 0.6f);
        m.surfaceY = std::max(o.surfaceY, c.surfaceY);
        m.soil = o.soil && c.soil;
        m.stage = GroundCrater::Stage::Open;
        m.hours = 0.0f;
        m.scorch = 1.0f;
        // (the old hole's ground goes too)
        publish(o);
        o = m;
        m_shownScorch[i] = 1.0f;
        publish(o);
        return &m_craters[i];
    }
    if (m_craters.size() >= kMaxCraters) {
        size_t drop = 0;
        float oldest = -1.0f;
        for (size_t i = 0; i < m_craters.size(); ++i) {
            const float age = m_craters[i].hours + (m_craters[i].stage == GroundCrater::Stage::Patched ? 1e6f : 0.0f);
            if (age > oldest)
                oldest = age, drop = i;
        }
        const GroundCrater gone = m_craters[drop];
        m_craters.erase(m_craters.begin() + long(drop));
        m_shownScorch.erase(m_shownScorch.begin() + long(drop));
        publish(gone);
    }
    m_craters.push_back(c);
    m_shownScorch.push_back(1.0f);
    publish(c);
    return &m_craters.back();
}

void CraterSystem::publish(const GroundCrater& changed)
{
    ++m_version;
    m_world->setCraters(m_craters);
    const World& w = *m_world;
    const float cs = w.chunkSize();
    const float reach = changed.radius * 3.3f + 1.0f;
    const int x0 = int(std::floor((changed.centre.x - reach - w.origin().x) / cs)), x1 = int(std::floor((changed.centre.x + reach - w.origin().x) / cs));
    const int z0 = int(std::floor((changed.centre.y - reach - w.origin().y) / cs)), z1 = int(std::floor((changed.centre.y + reach - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const redline::ChunkCoord ch{x, z};
            if (std::find(m_rebuilds.begin(), m_rebuilds.end(), ch) == m_rebuilds.end())
                m_rebuilds.push_back(ch);
        }
}

void CraterSystem::step(double clock, const glm::vec3& viewer)
{
    const float hours = m_lastClock < 0.0 ? 0.0f : float(std::max(0.0, clock - m_lastClock));
    m_lastClock = clock;
    if (hours <= 0.0f)
        return;
    using Stage = GroundCrater::Stage;
    for (size_t i = 0; i < m_craters.size(); ++i) {
        GroundCrater& c = m_craters[i];
        c.hours += hours;
        c.scorch = std::max(0.0f, 1.0f - c.hours / 240.0f); // rain and tyres take the soot off over ~10 days
        // Crews and weather move on only while nobody's standing over it.
        const float d = glm::length(glm::vec2(viewer.x, viewer.z) - c.centre);
        if (d < 40.0f + c.radius * 3.0f)
            continue;
        Stage next = c.stage;
        if (c.soil)
            next = c.hours >= 336.0f ? Stage::Patched : Stage::Open; // grass back in after ~2 weeks
        else
            next = c.hours >= kPatchedHours ? Stage::Patched : c.hours >= kPlatedHours ? Stage::Plated
                                                      : c.hours >= kConedHours        ? Stage::Coned
                                                                                      : Stage::Open;
        if (next != c.stage || std::abs(m_shownScorch[i] - c.scorch) > 0.25f) {
            c.stage = next;
            m_shownScorch[i] = c.scorch;
            publish(c);
        }
    }
}

void CraterSystem::forceStage(GroundCrater::Stage stage)
{
    for (GroundCrater& c : m_craters) {
        c.stage = stage;
        publish(c);
    }
}

void CraterSystem::clear()
{
    const std::vector<GroundCrater> old = std::move(m_craters);
    m_craters.clear();
    m_shownScorch.clear();
    for (const GroundCrater& c : old)
        publish(c);
    m_world->setCraters({});
}

std::vector<redline::ChunkCoord> CraterSystem::takeChunkRebuilds() { return std::exchange(m_rebuilds, {}); }

std::vector<CraterSystem::Hole> CraterSystem::roadHoles() const
{
    std::vector<Hole> out;
    for (const GroundCrater& c : m_craters)
        if (!c.soil && (c.stage == GroundCrater::Stage::Open || c.stage == GroundCrater::Stage::Coned))
            out.push_back({c.centre, c.radius * (c.stage == GroundCrater::Stage::Coned ? 1.75f : 1.2f) + 0.5f});
    return out;
}

void CraterSystem::save(std::ostream& f) const
{
    for (const GroundCrater& c : m_craters) {
        char line[256];
        std::snprintf(line, sizeof line, "crater %.3f %.3f %.3f %.3f %.3f %u %d %d %.3f %.3f\n", c.centre.x, c.centre.y, c.radius,
                      c.depth, c.surfaceY, c.seed, c.soil ? 1 : 0, int(c.stage), c.hours, c.scorch);
        f << line;
    }
}

bool CraterSystem::loadLine(const std::string& line)
{
    if (line.rfind("crater ", 0) != 0)
        return false;
    std::istringstream in(line.substr(7));
    GroundCrater c;
    int soil = 0, stage = 0;
    if (in >> c.centre.x >> c.centre.y >> c.radius >> c.depth >> c.surfaceY >> c.seed >> soil >> stage >> c.hours >> c.scorch) {
        c.soil = soil != 0;
        c.stage = GroundCrater::Stage(std::clamp(stage, 0, 3));
        if (m_craters.size() < kMaxCraters) {
            m_craters.push_back(c);
            m_shownScorch.push_back(c.scorch);
            publish(c);
        }
    }
    return true;
}

} // namespace sandbox::destruction
