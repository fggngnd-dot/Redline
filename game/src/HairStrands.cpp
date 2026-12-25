#include "HairStrands.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

namespace sandbox {
namespace {

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 747796405u + 2891336453u) {}
    float next()
    {
        s = s * 747796405u + 2891336453u;
        uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
        return float((w >> 22u) ^ w) / 4294967296.0f;
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

// The groom's surface: its triangles, each with its root-to-tip direction.
struct Surface {
    struct Tri {
        glm::vec3 a, b, c;
        float va, vb, vc; // uv.y at the corners
        glm::vec3 flow;   // dP/dv, unit (0 if degenerate)
        float area;
    };
    std::vector<Tri> tris;
    float cell = 0.01f;
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;

    static uint64_t key(int x, int y, int z)
    {
        return (uint64_t(uint32_t(x + 1048576)) << 42) ^ (uint64_t(uint32_t(y + 1048576)) << 21) ^ uint64_t(uint32_t(z + 1048576));
    }
    glm::ivec3 at(const glm::vec3& p) const { return glm::ivec3(glm::floor(p / cell)); }

    void build(const redline::MeshData& m)
    {
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const redline::Vertex& A = m.vertices[m.indices[i]];
            const redline::Vertex& B = m.vertices[m.indices[i + 1]];
            const redline::Vertex& C = m.vertices[m.indices[i + 2]];
            Tri t{A.position, B.position, C.position, A.uv.y, B.uv.y, C.uv.y, glm::vec3(0.0f), 0.0f};
            const glm::vec3 e1 = t.b - t.a, e2 = t.c - t.a;
            t.area = 0.5f * glm::length(glm::cross(e1, e2));
            const glm::vec2 d1 = B.uv - A.uv, d2 = C.uv - A.uv;
            const float det = d1.x * d2.y - d2.x * d1.y;
            if (std::abs(det) > 1e-12f && t.area > 1e-10f) {
                const glm::vec3 dPdv = (e2 * d1.x - e1 * d2.x) / det;
                if (glm::dot(dPdv, dPdv) > 1e-12f)
                    t.flow = glm::normalize(dPdv);
            }
            const uint32_t id = uint32_t(tris.size());
            tris.push_back(t);
            const glm::ivec3 lo = at(glm::min(t.a, glm::min(t.b, t.c))), hi = at(glm::max(t.a, glm::max(t.b, t.c)));
            for (int z = lo.z; z <= hi.z; ++z)
                for (int y = lo.y; y <= hi.y; ++y)
                    for (int x = lo.x; x <= hi.x; ++x)
                        grid[key(x, y, z)].push_back(id);
        }
    }

    // Closest point on triangle (Ericson, Real-Time Collision Detection 5.1.5), with barycentrics.
    static glm::vec3 closest(const glm::vec3& p, const Tri& t, glm::vec3& bary)
    {
        const glm::vec3 ab = t.b - t.a, ac = t.c - t.a, ap = p - t.a;
        const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
        if (d1 <= 0.0f && d2 <= 0.0f) { bary = {1, 0, 0}; return t.a; }
        const glm::vec3 bp = p - t.b;
        const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
        if (d3 >= 0.0f && d4 <= d3) { bary = {0, 1, 0}; return t.b; }
        const float vc = d1 * d4 - d3 * d2;
        if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
            const float v = d1 / (d1 - d3);
            bary = {1 - v, v, 0};
            return t.a + v * ab;
        }
        const glm::vec3 cp = p - t.c;
        const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
        if (d6 >= 0.0f && d5 <= d6) { bary = {0, 0, 1}; return t.c; }
        const float vb = d5 * d2 - d1 * d6;
        if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
            const float w = d2 / (d2 - d6);
            bary = {1 - w, 0, w};
            return t.a + w * ac;
        }
        const float va = d3 * d6 - d5 * d4;
        if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
            const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            bary = {0, 1 - w, w};
            return t.b + w * (t.c - t.b);
        }
        const float denom = 1.0f / (va + vb + vc);
        const float v = vb * denom, w = vc * denom;
        bary = {1 - v - w, v, w};
        return t.a + ab * v + ac * w;
    }

    // The nearest point of the surface within `reach`: false if none.
    bool nearest(const glm::vec3& p, float reach, glm::vec3& q, uint32_t& tri, float& v) const
    {
        const glm::ivec3 c = at(p);
        const int r = std::max(1, int(std::ceil(reach / cell)));
        float best = reach * reach;
        bool found = false;
        for (int z = -r; z <= r; ++z)
            for (int y = -r; y <= r; ++y)
                for (int x = -r; x <= r; ++x) {
                    const auto it = grid.find(key(c.x + x, c.y + y, c.z + z));
                    if (it == grid.end())
                        continue;
                    for (uint32_t id : it->second) {
                        const Tri& t = tris[id];
                        if (glm::dot(t.flow, t.flow) == 0.0f)
                            continue;
                        glm::vec3 bary;
                        const glm::vec3 s = closest(p, t, bary);
                        const float d2 = glm::dot(s - p, s - p);
                        if (d2 < best) {
                            best = d2;
                            q = s;
                            tri = id;
                            v = bary.x * t.va + bary.y * t.vb + bary.z * t.vc;
                            found = true;
                        }
                    }
                }
        return found;
    }
};

glm::vec3 outward(const glm::vec3& p, const Scalp& s)
{
    const glm::vec3 d = (p - s.headCentre) / glm::max(s.headRadii, glm::vec3(0.01f));
    const glm::vec3 n = d / glm::max(s.headRadii, glm::vec3(0.01f)); // ellipsoid gradient
    return glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
}

// Even spacing along a polyline: n points.
std::vector<glm::vec3> resample(const std::vector<glm::vec3>& pts, int n)
{
    std::vector<float> acc(pts.size(), 0.0f);
    for (size_t i = 1; i < pts.size(); ++i)
        acc[i] = acc[i - 1] + glm::length(pts[i] - pts[i - 1]);
    std::vector<glm::vec3> out;
    out.reserve(size_t(n));
    const float total = acc.back();
    size_t seg = 0;
    for (int k = 0; k < n; ++k) {
        const float s = total * float(k) / float(n - 1);
        while (seg + 2 < pts.size() && acc[seg + 1] < s)
            ++seg;
        const float len = acc[seg + 1] - acc[seg];
        const float f = len > 1e-9f ? std::clamp((s - acc[seg]) / len, 0.0f, 1.0f) : 0.0f;
        out.push_back(glm::mix(pts[seg], pts[seg + 1], f));
    }
    return out;
}

} // namespace

redline::MeshData growStrands(const redline::MeshData& hair, const Scalp& scalp, const StrandOptions& o, StrandStats* stats)
{
    redline::MeshData out;
    if (hair.indices.size() < 3 || o.strands <= 0)
        return out;
    Surface surf;
    surf.build(hair);
    Rng rng(o.seed);

    // Seeds over the root band (v < 0.25), area-weighted, kept apart (dart throwing).
    const int guideCount = std::max(1, o.strands / std::max(o.perGuide, 1));
    std::vector<float> cdf;
    std::vector<uint32_t> rootTris;
    float rootArea = 0.0f;
    for (uint32_t i = 0; i < surf.tris.size(); ++i) {
        const Surface::Tri& t = surf.tris[i];
        if (glm::dot(t.flow, t.flow) == 0.0f || std::min(t.va, std::min(t.vb, t.vc)) > 0.25f)
            continue;
        rootArea += t.area;
        rootTris.push_back(i);
        cdf.push_back(rootArea);
    }
    if (rootTris.empty())
        return out;
    const float minGap = 0.6f * std::sqrt(rootArea / float(guideCount));
    std::unordered_map<uint64_t, std::vector<glm::vec3>> seedGrid;
    const float gcell = std::max(minGap, 1e-3f);
    std::vector<glm::vec3> seeds;
    for (int tries = 0; tries < guideCount * 12 && int(seeds.size()) < guideCount; ++tries) {
        const float r = rng.next() * rootArea;
        const size_t k = size_t(std::lower_bound(cdf.begin(), cdf.end(), r) - cdf.begin());
        const Surface::Tri& t = surf.tris[rootTris[std::min(k, rootTris.size() - 1)]];
        float u = rng.next(), v = rng.next();
        if (u + v > 1.0f) {
            u = 1.0f - u;
            v = 1.0f - v;
        }
        const glm::vec3 p = t.a + (t.b - t.a) * u + (t.c - t.a) * v;
        const glm::ivec3 c(glm::floor(p / gcell));
        bool close = false;
        for (int z = -1; z <= 1 && !close; ++z)
            for (int y = -1; y <= 1 && !close; ++y)
                for (int x = -1; x <= 1 && !close; ++x) {
                    const auto it = seedGrid.find(Surface::key(c.x + x, c.y + y, c.z + z));
                    if (it != seedGrid.end())
                        for (const glm::vec3& s : it->second)
                            if (glm::dot(s - p, s - p) < minGap * minGap) {
                                close = true;
                                break;
                            }
                }
        if (close)
            continue;
        seeds.push_back(p);
        seedGrid[Surface::key(c.x, c.y, c.z)].push_back(p);
    }

    // The scalp under the hair: for each guide, its root.
    std::unordered_map<uint64_t, std::vector<glm::vec3>> scalpGrid;
    const float scell = 0.02f;
    for (const glm::vec3& p : scalp.corners) {
        const glm::ivec3 c(glm::floor(p / scell));
        scalpGrid[Surface::key(c.x, c.y, c.z)].push_back(p);
    }
    auto scalpRoot = [&](const glm::vec3& p, glm::vec3& root) {
        const glm::ivec3 c(glm::floor(p / scell));
        float best = 0.035f * 0.035f;
        bool found = false;
        for (int z = -2; z <= 2; ++z)
            for (int y = -2; y <= 2; ++y)
                for (int x = -2; x <= 2; ++x) {
                    const auto it = scalpGrid.find(Surface::key(c.x + x, c.y + y, c.z + z));
                    if (it == scalpGrid.end())
                        continue;
                    for (const glm::vec3& s : it->second)
                        if (glm::dot(s - p, s - p) < best) {
                            best = glm::dot(s - p, s - p);
                            root = s;
                            found = true;
                        }
                }
        return found;
    };

    // Trace each guide along the groom, root to tip.
    const float step = std::min(0.004f, o.maxLength / 8.0f);
    std::vector<std::vector<glm::vec3>> guides;
    std::vector<std::vector<glm::vec3>> guideUp; // outward direction at each point
    float lengthSum = 0.0f;
    for (const glm::vec3& seed : seeds) {
        std::vector<glm::vec3> pts;
        glm::vec3 root;
        if (scalpRoot(seed, root))
            pts.push_back(root + outward(root, scalp) * 0.0005f);
        glm::vec3 p = seed, dir(0.0f);
        float lastV = -1.0f, traced = 0.0f;
        for (int k = 0; k < 400 && traced < o.maxLength; ++k) {
            glm::vec3 q;
            uint32_t tri;
            float v;
            if (!surf.nearest(p, 0.012f, q, tri, v))
                break;
            if (!pts.empty())
                traced += glm::length(q - pts.back());
            pts.push_back(q);
            if (v > 0.985f || (lastV >= 0.0f && v < lastV - 0.2f))
                break;
            lastV = std::max(lastV, v);
            const glm::vec3 f = surf.tris[tri].flow;
            dir = glm::dot(dir, dir) > 0.0f ? glm::normalize(glm::mix(dir, f, 0.5f)) : f;
            p = q + dir * step;
        }
        if (pts.size() < 3)
            continue;
        float len = 0.0f;
        for (size_t i = 1; i < pts.size(); ++i)
            len += glm::length(pts[i] - pts[i - 1]);
        if (len < std::min(0.01f, o.maxLength * 0.3f))
            continue;
        lengthSum += len;
        std::vector<glm::vec3> g = resample(pts, std::max(o.points, 3));
        std::vector<glm::vec3> up(g.size());
        for (size_t i = 0; i < g.size(); ++i)
            up[i] = outward(g[i], scalp);
        guides.push_back(std::move(g));
        guideUp.push_back(std::move(up));
    }
    if (guides.empty())
        return out;

    // Children: bundles round each guide.
    const glm::vec3 base = glm::pow(glm::clamp(o.colour, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f));
    const float spread = minGap * 0.9f;
    int strands = 0;
    for (size_t gi = 0; gi < guides.size(); ++gi) {
        const std::vector<glm::vec3>& g = guides[gi];
        const std::vector<glm::vec3>& up = guideUp[gi];
        const int n = int(g.size());
        for (int c = 0; c < o.perGuide; ++c) {
            // Where it sits in the bundle (across, and into the hair's depth).
            const float ang = rng.next() * 6.2831853f, rad = std::sqrt(rng.next()) * spread;
            const float across = std::cos(ang) * rad;
            const float into = -rng.next() * o.depth + 0.0012f; // mostly under the surface
            const float lengthK = rng.range(0.8f, 1.06f);
            const float frizzF = rng.range(9.0f, 22.0f), frizzP = rng.next() * 6.2831853f;
            const float frizzA = o.frizz * rng.range(0.3f, 1.6f);
            const float clumpK = o.clump * rng.range(0.6f, 1.2f);
            // Light reaches less far in: inner strands darker; each its own shade.
            const float depthShade = 0.55f + 0.45f * std::clamp(1.0f + (into - 0.0012f) / std::max(o.depth, 1e-4f), 0.0f, 1.0f);
            const glm::vec3 col = glm::clamp(base * depthShade * rng.range(0.82f, 1.14f) *
                                                 glm::vec3(rng.range(0.96f, 1.04f), 1.0f, rng.range(0.94f, 1.04f)),
                                             glm::vec3(0.0f), glm::vec3(1.0f));
            std::vector<glm::vec3> pts;
            pts.reserve(size_t(n) + 2);
            for (int i = 0; i < n; ++i) {
                const float t = float(i) / float(n - 1);
                const glm::vec3 T = glm::normalize(g[std::min(i + 1, n - 1)] - g[std::max(i - 1, 0)] + glm::vec3(1e-7f));
                glm::vec3 U = up[size_t(i)] - T * glm::dot(up[size_t(i)], T);
                U = glm::dot(U, U) > 1e-10f ? glm::normalize(U) : glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 B = glm::cross(T, U);
                const float tight = 1.0f - clumpK * t * t * (3.0f - 2.0f * t); // bundles pull together at the tips
                const float rootIn = std::min(1.0f, t * 6.0f);                  // all start at the scalp
                const float fz = frizzA * t * t * std::sin(frizzF * t + frizzP);
                pts.push_back(g[size_t(i)] + B * (across * tight * rootIn + fz) + U * (into * rootIn + 0.4f * fz));
            }
            // Its own length: shorter ones stop early, longer ones hang on under their weight.
            if (lengthK < 1.0f) {
                std::vector<glm::vec3> cut;
                float total = 0.0f;
                for (int i = 1; i < n; ++i)
                    total += glm::length(pts[size_t(i)] - pts[size_t(i - 1)]);
                float want = total * lengthK, walked = 0.0f;
                cut.push_back(pts[0]);
                for (int i = 1; i < n; ++i) {
                    const float seg = glm::length(pts[size_t(i)] - pts[size_t(i - 1)]);
                    if (walked + seg >= want) {
                        cut.push_back(glm::mix(pts[size_t(i - 1)], pts[size_t(i)], (want - walked) / std::max(seg, 1e-9f)));
                        break;
                    }
                    walked += seg;
                    cut.push_back(pts[size_t(i)]);
                }
                if (cut.size() >= 2)
                    pts = resample(cut, n);
            } else {
                const glm::vec3 last = pts.back(), d = glm::normalize(pts.back() - pts[pts.size() - 2] + glm::vec3(1e-7f));
                float total = 0.0f;
                for (int i = 1; i < n; ++i)
                    total += glm::length(pts[size_t(i)] - pts[size_t(i - 1)]);
                const glm::vec3 more = glm::normalize(d + glm::vec3(0.0f, -0.5f, 0.0f)) * total * (lengthK - 1.0f);
                pts.push_back(last + more);
                pts = resample(pts, n);
            }
            // The ribbon: two vertices per point, turned to the camera in the vertex shader.
            const uint32_t first = uint32_t(out.vertices.size());
            for (int i = 0; i < n; ++i) {
                const glm::vec3 T = glm::normalize(pts[size_t(std::min(i + 1, n - 1))] - pts[size_t(std::max(i - 1, 0))] + glm::vec3(1e-7f));
                for (int side = -1; side <= 1; side += 2) {
                    redline::Vertex v;
                    v.position = pts[size_t(i)];
                    v.normal = T;
                    v.color = col;
                    v.material = float(redline::Material::Strands);
                    v.uv = glm::vec2(float(side) * o.width, float(i) / float(n - 1));
                    v.layer = kStrandLayer;
                    out.vertices.push_back(v);
                    out.bounds.include(v.position);
                }
            }
            for (int i = 0; i + 1 < n; ++i) {
                const uint32_t a = first + uint32_t(i) * 2;
                out.indices.insert(out.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
            }
            ++strands;
        }
    }
    if (stats) {
        stats->guides = int(guides.size());
        stats->strands = strands;
        stats->meanLength = lengthSum / float(guides.size());
    }
    return out;
}

} // namespace sandbox
