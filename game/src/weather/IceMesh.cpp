#include "weather/IceMesh.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {

constexpr float kIceMaterial = float(redline::Material::Ice);

uint32_t hash2(int x, int z, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(z) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

float unitHash(int x, int z, uint32_t seed) { return float(hash2(x, z, seed) & 0xffffffu) / 16777216.0f; }

float valueNoise(glm::vec2 p, uint32_t seed)
{
    const glm::vec2 f = glm::floor(p), t = p - f;
    const glm::vec2 u = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), z = int(f.y);
    return glm::mix(glm::mix(unitHash(x, z, seed), unitHash(x + 1, z, seed), u.x),
                    glm::mix(unitHash(x, z + 1, seed), unitHash(x + 1, z + 1, seed), u.x), u.y);
}

// Shelf ice isn't a slab: it's heaped in mounds and cones (spray frozen where
// it landed, "ice volcanoes" where the waves blow up through it).
float shelfLump(glm::vec2 p)
{
    const float a = valueNoise(p / 6.0f, 0x5E1Fu), b = valueNoise(p / 2.2f, 0x5E20u);
    return std::pow(0.15f + 0.85f * (0.7f * a + 0.3f * b), 1.6f);
}

struct Sample {
    float t = 0.0f;      // thickness (0 = open water)
    float y = 0.0f;      // top (world y)
    glm::vec3 color{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
};

uint64_t mix64(uint64_t h, uint64_t v)
{
    h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
    return h;
}

} // namespace

void buildIceChunk(const LakeIce& ice, glm::vec2 origin, float size, float step, bool pancakes, bool topOnly, IceChunkMesh& out)
{
    out = IceChunkMesh{};
    redline::MeshData& d = out.data;
    d.origin = glm::vec3(origin.x, 0.0f, origin.y);
    if (!ice.anyIn(origin, origin + glm::vec2(size)))
        return;
    const int n = std::max(int(std::round(size / step)), 1);
    const float s = size / float(n);
    const float still = ice.stillLevel();
    std::vector<Sample> grid(size_t(n + 1) * size_t(n + 1));
    auto at = [&](int i, int j) -> Sample& { return grid[size_t(j * (n + 1) + i)]; };
    uint64_t sig = 0x1CEULL;
    bool any = false;
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const glm::vec2 p = origin + glm::vec2(float(i), float(j)) * s;
            Sample& smp = at(i, j);
            const IceHere h = ice.at(p);
            smp.t = h.thickness;
            if (smp.t > 0.0f) {
                any = true;
                smp.y = h.top(still) + (h.shelf > 0.0f ? h.shelf * (shelfLump(p) - 1.0f) : 0.0f);
                smp.color = glm::vec3(std::clamp(h.snow / 0.08f, 0.0f, 1.0f), h.white, h.rot);
            } else {
                smp.y = still + 0.006f;
                smp.color = glm::vec3(0.0f, 0.3f, 0.0f);
            }
            sig = mix64(sig, uint64_t(smp.t > 0.0f) | (uint64_t(std::lround(smp.y * 50.0f) & 0xffff) << 1) |
                                 (uint64_t(std::lround(smp.color.r * 8.0f)) << 20) | (uint64_t(std::lround(smp.color.g * 8.0f)) << 26));
        }
    // Normals from the top's slopes (shelf mounds, snow).
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const float hx = at(std::min(i + 1, n), j).y - at(std::max(i - 1, 0), j).y;
            const float hz = at(i, std::min(j + 1, n)).y - at(i, std::max(j - 1, 0)).y;
            const float dx = s * float(std::min(i + 1, n) - std::max(i - 1, 0));
            const float dz = s * float(std::min(j + 1, n) - std::max(j - 1, 0));
            at(i, j).normal = glm::normalize(glm::vec3(-hx / dx, 1.0f, -hz / dz));
        }
    auto vertex = [&](glm::vec2 local, float y, const glm::vec3& nrm, const glm::vec3& col, float thick, float kind) {
        redline::Vertex v;
        v.position = glm::vec3(local.x, y, local.y);
        v.normal = nrm;
        v.color = col;
        v.material = kIceMaterial;
        v.uv = glm::vec2(thick, kind);
        v.layer = -1.0f;
        d.vertices.push_back(v);
        d.bounds.include(glm::vec3(origin.x + local.x, y, origin.y + local.y));
        return uint32_t(d.vertices.size() - 1);
    };
    struct Edge { glm::vec2 a, b; float ya, yb, ta, tb; glm::vec3 ca, cb; glm::vec2 inside; };
    std::vector<Edge> edges;
    if (any) {
        // Shared vertices for whole corners (most of the top), new ones at the crossings.
        std::vector<int32_t> corner(grid.size(), -1);
        auto cornerVertex = [&](int i, int j) {
            int32_t& c = corner[size_t(j * (n + 1) + i)];
            if (c < 0) {
                const Sample& smp = at(i, j);
                c = int32_t(vertex(glm::vec2(float(i), float(j)) * s, smp.y, smp.normal, smp.color, smp.t, 0.0f));
            }
            return uint32_t(c);
        };
        const glm::ivec2 cornerOf[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                int inside = 0;
                for (int k = 0; k < 4; ++k)
                    if (at(i + cornerOf[k].x, j + cornerOf[k].y).t > 0.0f)
                        inside |= 1 << k;
                if (inside == 0)
                    continue;
                if (inside == 15) {
                    const uint32_t a = cornerVertex(i, j), b = cornerVertex(i + 1, j), c = cornerVertex(i + 1, j + 1),
                                   e = cornerVertex(i, j + 1);
                    d.indices.insert(d.indices.end(), {a, e, c, a, c, b});
                    continue;
                }
                // Round the cell: corners that are ice, and where the edge crosses each side.
                struct Pt { uint32_t v; bool crossing; glm::vec2 local; float y, t; glm::vec3 c; };
                Pt poly[8];
                int count = 0;
                glm::vec2 insideSum(0.0f);
                int insideN = 0;
                for (int k = 0; k < 4; ++k) {
                    const glm::ivec2 c0 = glm::ivec2(i, j) + cornerOf[k];
                    const glm::ivec2 c1 = glm::ivec2(i, j) + cornerOf[(k + 1) & 3];
                    const Sample& s0 = at(c0.x, c0.y);
                    const Sample& s1 = at(c1.x, c1.y);
                    const bool in0 = s0.t > 0.0f, in1 = s1.t > 0.0f;
                    if (in0) {
                        const glm::vec2 l = glm::vec2(c0) * s;
                        poly[count++] = {cornerVertex(c0.x, c0.y), false, l, s0.y, s0.t, s0.color};
                        insideSum += l;
                        ++insideN;
                    }
                    if (in0 != in1) {
                        // The edge sits where the thinner side's ice runs out (a little way in from the open corner).
                        const float f = in0 ? 0.65f : 0.35f;
                        const glm::vec2 l = glm::mix(glm::vec2(c0), glm::vec2(c1), f) * s;
                        const Sample& in = in0 ? s0 : s1;
                        const float y = still + std::max(0.006f, in.y - still) * 0.6f;
                        const float t = in.t * 0.5f;
                        const uint32_t v = vertex(l, y, in.normal, in.color, t, 0.0f);
                        poly[count++] = {v, true, l, y, t, in.color};
                    }
                }
                for (int k = 1; k + 1 < count; ++k)
                    d.indices.insert(d.indices.end(), {poly[0].v, poly[k + 1].v, poly[k].v});
                if (!topOnly) {
                    const glm::vec2 centre = insideSum / float(std::max(insideN, 1));
                    for (int k = 0; k < count; ++k) {
                        const Pt& a = poly[k];
                        const Pt& b = poly[(k + 1) % count];
                        if (a.crossing && b.crossing)
                            edges.push_back({a.local, b.local, a.y, b.y, a.t, b.t, a.c, b.c, centre});
                    }
                }
            }
    }
    out.topIndices = d.indices.size();
    if (!topOnly) {
        // The broken edge: a face down past the waterline (it floats with ~9/10 under).
        for (const Edge& e : edges) {
            const glm::vec2 along = e.b - e.a;
            glm::vec2 nrm = glm::normalize(glm::vec2(along.y, -along.x));
            if (glm::dot(nrm, (e.a + e.b) * 0.5f - e.inside) < 0.0f)
                nrm = -nrm;
            const glm::vec3 n3(nrm.x, 0.0f, nrm.y);
            const float ta = std::max(e.ta * 2.0f, 0.02f), tb = std::max(e.tb * 2.0f, 0.02f);
            const uint32_t a0 = vertex(e.a, e.ya, n3, e.ca, ta, 1.0f);
            const uint32_t b0 = vertex(e.b, e.yb, n3, e.cb, tb, 1.0f);
            const uint32_t b1 = vertex(e.b, still - tb * 0.9f, n3, e.cb, tb, 1.0f);
            const uint32_t a1 = vertex(e.a, still - ta * 0.9f, n3, e.ca, ta, 1.0f);
            // Wound to face outward.
            const glm::vec3 faceN = glm::cross(glm::vec3(e.b.x - e.a.x, e.yb - e.ya, e.b.y - e.a.y), glm::vec3(0.0f, -1.0f, 0.0f));
            if (glm::dot(faceN, n3) >= 0.0f)
                d.indices.insert(d.indices.end(), {a0, b0, b1, a0, b1, a1});
            else
                d.indices.insert(d.indices.end(), {a0, b1, b0, a0, a1, b1});
        }
        if (pancakes) {
            // Pancake ice: round cakes 0.3-3 m across with a raised rim where they knock
            // together, thickest packed up against the edge and the shore.
            const float lattice = 2.6f;
            const int m = int(size / lattice);
            int made = 0;
            for (int j = 0; j < m && made < 900; ++j)
                for (int i = 0; i < m && made < 900; ++i) {
                    const int gx = int(std::floor(origin.x / lattice)) + i, gz = int(std::floor(origin.y / lattice)) + j;
                    const glm::vec2 p = (glm::vec2(float(gx), float(gz)) + glm::vec2(unitHash(gx, gz, 0xCA1Eu), unitHash(gx, gz, 0xCA1Fu))) * lattice;
                    if (p.x < origin.x || p.y < origin.y || p.x >= origin.x + size || p.y >= origin.y + size)
                        continue;
                    if (!ice.water(p))
                        continue;
                    const IceHere h = ice.at(p);
                    if (h.thickness > 0.0f || h.brash < 0.03f)
                        continue;
                    if (unitHash(gx, gz, 0xCA20u) > h.brash * 1.15f)
                        continue;
                    ++made;
                    const float r = (0.25f + 1.25f * unitHash(gx, gz, 0xCA21u)) * (0.5f + 0.5f * h.brash);
                    const float y = still + 0.035f;
                    const glm::vec2 l = p - origin;
                    const glm::vec3 col(0.25f * unitHash(gx, gz, 0xCA22u), 1.0f, 0.0f);
                    const float tilt = 0.02f * (unitHash(gx, gz, 0xCA23u) - 0.5f);
                    const uint32_t c = vertex(l, y + tilt, {0.0f, 1.0f, 0.0f}, col, 0.08f, 2.0f);
                    uint32_t ring[8], rim[8];
                    for (int k = 0; k < 8; ++k) {
                        const float ang = float(k) * 0.785398f + unitHash(gx, gz, 0xCA24u);
                        const glm::vec2 dir(std::cos(ang), std::sin(ang));
                        const float rr = r * (0.85f + 0.3f * unitHash(gx * 8 + k, gz, 0xCA25u));
                        ring[k] = vertex(l + dir * rr * 0.82f, y + tilt * dir.x, {0.0f, 1.0f, 0.0f}, col, 0.08f, 2.0f);
                        rim[k] = vertex(l + dir * rr, y + 0.05f + tilt * dir.x, glm::normalize(glm::vec3(dir.x, 1.2f, dir.y)),
                                        glm::vec3(col.r + 0.3f, 1.0f, 0.0f), 0.08f, 2.0f);
                    }
                    for (int k = 0; k < 8; ++k) {
                        const int k1 = (k + 1) & 7;
                        d.indices.insert(d.indices.end(), {c, ring[k1], ring[k]});
                        d.indices.insert(d.indices.end(), {ring[k], ring[k1], rim[k1], ring[k], rim[k1], rim[k]});
                    }
                }
            sig = mix64(sig, uint64_t(made));
        }
    }
    out.signature = mix64(sig, uint64_t(d.indices.size()));
}

} // namespace sandbox::weather
