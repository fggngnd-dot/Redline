#pragma once
// Small drawing helpers shared by Sentinel Tower's files (WheeliesTower.cpp: the tower;
// SentinelBase.cpp: its glass base, basement and Skydeck museum). Everything takes the tower's
// local frame: x east, y up from the street (kerb), z south, metres from the bundle's middle.

#include "GroundMeshes.h"
#include "Signs.h"
#include "buildings/WheeliesTower.h"

#include <algorithm>
#include <redline/MeshBuilder.h>
#include <utility>
#include <vector>

namespace sandbox::buildings::draw {

struct Ctx {
    redline::MeshBuilder& mb;
    TowerFrame F;
    glm::vec3 P(float x, float y, float z) const { return F.local(x, y, z); }
};

inline void quadFacing(redline::MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& n,
                       const glm::vec3& color, redline::Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, color, m);
}

// A vertical rectangle on a line (local), facing n, from y0 to y1 (above the street).
inline void wallQuad(const Ctx& c, glm::vec2 a, glm::vec2 b, float y0, float y1, const glm::vec3& n, const glm::vec3& color,
                     redline::Material m, float push = 0.0f)
{
    const glm::vec2 o = glm::vec2(n.x, n.z) * push;
    quadFacing(c.mb, c.P(a.x + o.x, y0, a.y + o.y), c.P(b.x + o.x, y0, b.y + o.y), c.P(b.x + o.x, y1, b.y + o.y),
               c.P(a.x + o.x, y1, a.y + o.y), n, color, m);
}

inline void boxL(const Ctx& c, glm::vec3 lo, glm::vec3 hi, const glm::vec3& color, redline::Material m, bool skipBottom = true)
{
    c.mb.box(c.P(std::min(lo.x, hi.x), std::min(lo.y, hi.y), std::min(lo.z, hi.z)),
             c.P(std::max(lo.x, hi.x), std::max(lo.y, hi.y), std::max(lo.z, hi.z)), color, m, skipBottom);
}

inline void floorQuad(const Ctx& c, float x0, float z0, float x1, float z1, float y, const glm::vec3& color, redline::Material m,
                      bool down = false)
{
    quadFacing(c.mb, c.P(x0, y, z0), c.P(x1, y, z0), c.P(x1, y, z1), c.P(x0, y, z1), {0, down ? -1.0f : 1.0f, 0}, color, m);
}

inline void signAt(const Ctx& c, const char* name, glm::vec3 local, const glm::vec3& out, float height, float maxWidth = 1e9f)
{
    if (const SignRef* s = signNamed(name))
        wallSign(c.mb, c.P(local.x, local.y, local.z), out, height, *s, maxWidth);
}

// Rectangle minus holes: the pieces left over (grid cut at every hole edge).
struct Rect {
    float x0, z0, x1, z1;
    bool contains(float x, float z) const { return x > x0 && x < x1 && z > z0 && z < z1; }
};
inline void subtractRects(const Rect& r, const std::vector<Rect>& holes, std::vector<Rect>& out)
{
    std::vector<float> xs{r.x0, r.x1}, zs{r.z0, r.z1};
    for (const Rect& h : holes) {
        if (h.x1 <= r.x0 || h.x0 >= r.x1 || h.z1 <= r.z0 || h.z0 >= r.z1)
            continue;
        xs.push_back(std::clamp(h.x0, r.x0, r.x1));
        xs.push_back(std::clamp(h.x1, r.x0, r.x1));
        zs.push_back(std::clamp(h.z0, r.z0, r.z1));
        zs.push_back(std::clamp(h.z1, r.z0, r.z1));
    }
    std::sort(xs.begin(), xs.end());
    std::sort(zs.begin(), zs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    zs.erase(std::unique(zs.begin(), zs.end()), zs.end());
    for (size_t i = 0; i + 1 < xs.size(); ++i)
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            const float mx = (xs[i] + xs[i + 1]) * 0.5f, mz = (zs[j] + zs[j + 1]) * 0.5f;
            bool hole = false;
            for (const Rect& h : holes)
                hole = hole || h.contains(mx, mz);
            if (!hole && xs[i + 1] - xs[i] > 1e-3f && zs[j + 1] - zs[j] > 1e-3f)
                out.push_back({xs[i], zs[j], xs[i + 1], zs[j + 1]});
        }
}

// Stone cladding on a wall face (a->b along it, local XZ, facing n, y0..y1): slabs about pw x ph,
// book-matched in pairs (the second slab's pattern mirrored, as stone sawn from one block is
// opened like a book), each pair from its own part of the block, each slab a shade off its
// neighbours, fine dark joints between them (the setting bed behind).
inline void stonePanels(const Ctx& c, glm::vec2 a, glm::vec2 b, float y0, float y1, const glm::vec3& n, const glm::vec3& col, int tex,
                        float pw = 1.22f, float ph = 2.44f, uint32_t seed = 1u, float push = 0.004f)
{
    const int keepTex = c.mb.texture;
    const glm::vec2 keepOff = c.mb.textureOffset;
    c.mb.texture = -1;
    wallQuad(c, a, b, y0, y1, n, col * 0.35f, redline::Material::Interior, push * 0.5f);
    const float len = glm::length(b - a);
    if (len < 1e-3f)
        return;
    const glm::vec2 dir = (b - a) / len;
    const int cols = std::max(1, int(std::round(len / pw))), rows = std::max(1, int(std::round((y1 - y0) / ph)));
    const float w = len / float(cols), h = (y1 - y0) / float(rows), j = 0.003f;
    auto hash = [](uint32_t x) {
        x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
        return float(x & 0xFFFFu) / 65535.0f;
    };
    c.mb.texture = tex;
    for (int r = 0; r < rows; ++r)
        for (int i = 0; i < cols; ++i) {
            const uint32_t pair = seed * 7919u + uint32_t(r) * 131u + uint32_t(i / 2) * 17u;
            c.mb.textureOffset = {hash(pair) * 9.0f, hash(pair + 1u) * 9.0f};
            const float tint = 0.95f + 0.1f * hash(pair * 3u + uint32_t(i));
            const glm::vec2 pa = a + dir * (float(i) * w + j), pb = a + dir * (float(i + 1) * w - j);
            const size_t first = c.mb.vertexCount();
            wallQuad(c, pa, pb, y0 + float(r) * h + j, y0 + float(r + 1) * h - j, n, col * tint, redline::Material::Interior, push);
            if (i % 2 == 1) { // the mirrored half of the pair
                auto& vs = c.mb.data().vertices;
                float lo = 1e9f, hi = -1e9f;
                for (size_t k = first; k < vs.size(); ++k) {
                    lo = std::min(lo, vs[k].uv.x);
                    hi = std::max(hi, vs[k].uv.x);
                }
                for (size_t k = first; k < vs.size(); ++k)
                    vs[k].uv.x = lo + hi - vs[k].uv.x;
            }
        }
    c.mb.texture = keepTex;
    c.mb.textureOffset = keepOff;
}

} // namespace sandbox::buildings::draw
