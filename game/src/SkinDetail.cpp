#include "SkinDetail.h"

#include "CharacterMeshes.h"
#include "HumanDetail.h"

#include <redline/Image.h>
#include <redline/Log.h>
#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>
#include <unordered_map>

namespace sandbox {

namespace {

constexpr int kDetailSize = 1024; // the library scales it to its own size
constexpr float kLineDepth = 1.8f; // fold depth against the crease spacing (x 0.085), tuned on close-ups

struct DetailSlot {
    std::string pack, tile, albedoPath, armPath;
    int skin = -1;
    std::shared_ptr<std::vector<uint8_t>> colour, normal, arm;
};
std::vector<DetailSlot> g_slots;
bool g_enabled = true;

uint8_t toByte(float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }
// The colour array is read as sRGB: store each value so it reads back as itself.
float srgbEncode(float v)
{
    v = std::clamp(v, 0.0f, 1.0f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

float unitsToMetres(const redline::SkinnedMeshData& skin)
{
    if (skin.inverseBind.empty())
        return 1.0f;
    const float s = glm::length(glm::vec3(skin.inverseBind[0][0]));
    return s > 1e-6f ? s : 1.0f;
}

bool isSkin(const redline::Vertex& v) { return int(v.material + 0.5f) == int(redline::Material::Skin); }

// How far apart one unit's creases run (metres): broad forehead lines, fine
// crow's feet and lip lines, one or two deep folds beside a smile.
float creaseSpacing(const std::string& unit)
{
    auto has = [&](const char* s) { return unit.find(s) != std::string::npos; };
    if (has("eyebrows") && has("down"))
        return 0.0055f; // the frown's vertical lines between the brows
    if (has("eyebrows"))
        return 0.0085f; // forehead lines
    if (has("eye-"))
        return 0.0026f; // crow's feet, lids
    if (has("nose"))
        return 0.0032f; // bunny lines
    if (has("pursing") || has("protusion") || has("compression"))
        return 0.0018f; // lip lines
    if (has("retraction") || has("corner-puller") || has("elevation"))
        return 0.0110f; // the smile's folds
    if (has("platysma"))
        return 0.0090f; // neck bands
    return 0.0045f;
}

// One unit's squeeze on each triangle it moves: the 2D deformation of the
// triangle (Green strain's eigen-decomposition): how much it compresses along
// its most compressed direction (0..1) and how much it stretches along the
// other, and that compressed direction (unit, in the bind pose).
struct TriStrain {
    uint32_t tri;
    float compress, stretch;
    glm::vec3 dir;
};
std::vector<TriStrain> unitTriangleStrain(const std::vector<redline::Vertex>& verts, const std::vector<uint32_t>& idx,
                                          const std::vector<glm::vec3>& offset, const std::vector<uint8_t>& moved)
{
    std::vector<TriStrain> out;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const uint32_t i0 = idx[t], i1 = idx[t + 1], i2 = idx[t + 2];
        if (!moved[i0] && !moved[i1] && !moved[i2])
            continue;
        if (!isSkin(verts[i0]) || !isSkin(verts[i1]) || !isSkin(verts[i2]))
            continue;
        const glm::vec3 p0 = verts[i0].position, e1 = verts[i1].position - p0, e2 = verts[i2].position - p0;
        const glm::vec3 q0 = p0 + offset[i0], f1 = verts[i1].position + offset[i1] - q0, f2 = verts[i2].position + offset[i2] - q0;
        const glm::vec3 n = glm::cross(e1, e2);
        const float nl = glm::length(n), l1 = glm::length(e1);
        const glm::vec3 m = glm::cross(f1, f2);
        const float ml = glm::length(m), k1 = glm::length(f1);
        if (nl < 1e-12f || l1 < 1e-8f || ml < 1e-12f || k1 < 1e-8f)
            continue;
        const glm::vec3 x = e1 / l1, y = glm::cross(n / nl, x);
        const glm::vec3 xd = f1 / k1, yd = glm::cross(m / ml, xd);
        // Columns: the edges in each triangle's own 2D frame.
        const glm::mat2 R(glm::dot(e1, x), glm::dot(e1, y), glm::dot(e2, x), glm::dot(e2, y));
        const glm::mat2 D(glm::dot(f1, xd), glm::dot(f1, yd), glm::dot(f2, xd), glm::dot(f2, yd));
        if (std::abs(glm::determinant(R)) < 1e-14f)
            continue;
        const glm::mat2 F = D * glm::inverse(R);
        const glm::mat2 C = glm::transpose(F) * F;
        const float a = C[0][0], b = C[1][0], d = C[1][1];
        const float half = 0.5f * (a + d), disc = std::sqrt(std::max(0.0f, 0.25f * (a - d) * (a - d) + b * b));
        const float lmin = std::max(half - disc, 0.0f), lmax = half + disc;
        glm::vec2 ev = std::abs(b) > 1e-9f ? glm::vec2(b, lmin - a) : (a <= d ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f));
        const float el = glm::length(ev);
        ev = el > 1e-9f ? ev / el : glm::vec2(1.0f, 0.0f);
        TriStrain s;
        s.tri = uint32_t(t / 3);
        s.compress = std::max(0.0f, 1.0f - std::sqrt(lmin));
        s.stretch = std::max(0.0f, std::sqrt(lmax) - 1.0f);
        s.dir = glm::normalize(ev.x * x + ev.y * y);
        if (s.compress > 1e-4f || s.stretch > 1e-4f)
            out.push_back(s);
    }
    return out;
}

// Per vertex of one unit: area-weighted squeeze (compression - half the
// stretch, over 20%: 1 = fully bunched) and the compression direction tensor.
struct VertexStrain {
    float strain = 0.0f, compress = 0.0f, area = 0.0f;
    glm::mat3 tensor{0.0f};
};
void accumulate(const std::vector<redline::Vertex>& verts, const std::vector<uint32_t>& idx, const std::vector<TriStrain>& tris,
                std::unordered_map<uint32_t, VertexStrain>& out)
{
    for (const TriStrain& s : tris) {
        const uint32_t i0 = idx[s.tri * 3], i1 = idx[s.tri * 3 + 1], i2 = idx[s.tri * 3 + 2];
        const float area = 0.5f * glm::length(glm::cross(verts[i1].position - verts[i0].position, verts[i2].position - verts[i0].position));
        for (uint32_t v : {i0, i1, i2}) {
            VertexStrain& vs = out[v];
            vs.strain += area * (s.compress - 0.5f * s.stretch);
            vs.compress += area * s.compress;
            vs.area += area;
            vs.tensor += area * s.compress * glm::outerProduct(s.dir, s.dir);
        }
    }
}

glm::vec3 principal(const glm::mat3& m, glm::vec3 guess)
{
    glm::vec3 v = glm::length(guess) > 1e-6f ? guess : glm::vec3(1.0f, 0.3f, 0.2f);
    for (int k = 0; k < 12; ++k) {
        const glm::vec3 w = m * v;
        const float l = glm::length(w);
        if (l < 1e-12f)
            break;
        v = w / l;
    }
    return glm::normalize(v);
}

// Distance straight through the skin under each vertex (metres; 1 = nothing
// within reach): a ray inward along -normal against the skin's own triangles.
std::vector<float> throughDistance(const std::vector<redline::Vertex>& verts, const std::vector<uint32_t>& idx, float unit,
                                   const std::vector<uint8_t>& wanted)
{
    constexpr float kCell = 0.01f, kReach = 0.03f;
    auto key = [](int x, int y, int z) { return (int64_t(x) & 0x1FFFFF) | ((int64_t(y) & 0x1FFFFF) << 21) | ((int64_t(z) & 0x1FFFFF) << 42); };
    std::unordered_map<int64_t, std::vector<uint32_t>> grid;
    const size_t triCount = idx.size() / 3;
    for (size_t t = 0; t < triCount; ++t) {
        const redline::Vertex &a = verts[idx[t * 3]], &b = verts[idx[t * 3 + 1]], &c = verts[idx[t * 3 + 2]];
        if (!isSkin(a) || !isSkin(b) || !isSkin(c))
            continue;
        const glm::vec3 lo = glm::min(a.position, glm::min(b.position, c.position)) * unit;
        const glm::vec3 hi = glm::max(a.position, glm::max(b.position, c.position)) * unit;
        const glm::ivec3 l = glm::ivec3(glm::floor(lo / kCell)), h = glm::ivec3(glm::floor(hi / kCell));
        if (glm::any(glm::greaterThan(h - l, glm::ivec3(4))))
            continue; // a huge triangle: not skin detail
        for (int z = l.z; z <= h.z; ++z)
            for (int y = l.y; y <= h.y; ++y)
                for (int x = l.x; x <= h.x; ++x)
                    grid[key(x, y, z)].push_back(uint32_t(t));
    }
    std::vector<float> out(verts.size(), 1.0f);
    std::vector<uint32_t> seen;
    for (size_t v = 0; v < verts.size(); ++v) {
        if (!wanted[v])
            continue;
        const glm::vec3 n = glm::normalize(verts[v].normal);
        const glm::vec3 dir = -n;
        const glm::vec3 o = verts[v].position * unit + dir * 0.0004f;
        float best = 1.0f;
        seen.clear();
        for (float s = 0.0f; s <= kReach + kCell; s += kCell * 0.5f) {
            const glm::ivec3 c = glm::ivec3(glm::floor((o + dir * s) / kCell));
            const auto it = grid.find(key(c.x, c.y, c.z));
            if (it == grid.end())
                continue;
            for (uint32_t t : it->second) {
                if (std::find(seen.begin(), seen.end(), t) != seen.end())
                    continue;
                seen.push_back(t);
                const uint32_t i0 = idx[t * 3], i1 = idx[t * 3 + 1], i2 = idx[t * 3 + 2];
                if (i0 == v || i1 == v || i2 == v)
                    continue;
                // Moller-Trumbore.
                const glm::vec3 p0 = verts[i0].position * unit, e1 = verts[i1].position * unit - p0, e2 = verts[i2].position * unit - p0;
                const glm::vec3 pv = glm::cross(dir, e2);
                const float det = glm::dot(e1, pv);
                if (std::abs(det) < 1e-14f)
                    continue;
                const float inv = 1.0f / det;
                const glm::vec3 tv = o - p0;
                const float u = glm::dot(tv, pv) * inv;
                if (u < 0.0f || u > 1.0f)
                    continue;
                const glm::vec3 qv = glm::cross(tv, e1);
                const float w = glm::dot(dir, qv) * inv;
                if (w < 0.0f || u + w > 1.0f)
                    continue;
                const float d = glm::dot(e2, qv) * inv;
                // Only the far side of this skin (it faces the same way the ray goes).
                const glm::vec3 fn = glm::cross(e1, e2);
                if (d > 0.0f && d < best && glm::dot(fn, dir) > 0.0f)
                    best = d;
            }
            if (best < s)
                break;
        }
        out[v] = best;
    }
    return out;
}

struct BakeVertex {
    glm::vec3 p{0.0f}, n{0.0f, 1.0f, 0.0f}; // metres
    glm::vec3 dir{0.0f};                    // crease compression direction (dominant unit)
    float mag = 0.0f, spacing = 0.005f, thin = 0.0f;
};

void fillNeutral(DetailSlot& s)
{
    const size_t n = size_t(kDetailSize) * kDetailSize;
    s.colour->assign(n * 4, 0);
    s.normal->assign(n * 4, 0);
    s.arm->assign(n * 4, 255);
    for (size_t i = 0; i < n; ++i) {
        uint8_t* c = &(*s.colour)[i * 4];
        c[0] = toByte(srgbEncode(0.5f));
        c[1] = 0;
        c[2] = 255;
        c[3] = 255;
        uint8_t* q = &(*s.normal)[i * 4];
        q[0] = 128;
        q[1] = 128;
        q[2] = 255;
        q[3] = 255;
        (*s.arm)[i * 4 + 2] = 0;
    }
}

// Box blur of one channel (radius r), for the cavity's high-pass.
std::vector<float> boxBlur(const std::vector<float>& in, int size, int r)
{
    std::vector<float> tmp(in.size()), out(in.size());
    for (int y = 0; y < size; ++y) {
        float acc = 0.0f;
        for (int x = -r; x <= r; ++x)
            acc += in[size_t(y) * size + size_t(std::clamp(x, 0, size - 1))];
        for (int x = 0; x < size; ++x) {
            tmp[size_t(y) * size + x] = acc / float(2 * r + 1);
            acc += in[size_t(y) * size + size_t(std::min(x + r + 1, size - 1))] - in[size_t(y) * size + size_t(std::max(x - r, 0))];
        }
    }
    for (int x = 0; x < size; ++x) {
        float acc = 0.0f;
        for (int y = -r; y <= r; ++y)
            acc += tmp[size_t(std::clamp(y, 0, size - 1)) * size + x];
        for (int y = 0; y < size; ++y) {
            out[size_t(y) * size + x] = acc / float(2 * r + 1);
            acc += tmp[size_t(std::min(y + r + 1, size - 1)) * size + x] - tmp[size_t(std::max(y - r, 0)) * size + x];
        }
    }
    return out;
}

// How deep expression folds cut, by age: young skin is elastic and folds
// softly (a smile at 25 leaves a light crease beside the nose, not a line);
// the same folds deepen through the 40s and 60s.
float foldDepthForAge(float age)
{
    const float t = std::clamp((age - 20.0f) / 45.0f, 0.0f, 1.0f);
    return 0.55f + 0.45f * t;
}

float packAge(const std::string& name)
{
    const CharacterPack* p = characterPack(name);
    return p ? p->age : 25.0f;
}

void bakeSlot(DetailSlot& slot, float age, const std::vector<redline::Vertex>& verts, const std::vector<uint32_t>& idx,
              const std::vector<BakeVertex>& bv)
{
    const int S = kDetailSize;
    const size_t texels = size_t(S) * S;
    // The skin layer's own paint and AO, at this size.
    std::vector<float> redness(texels, 0.0f), ao(texels, 1.0f);
    bool painted = false, haveAo = false;
    if (const redline::image::Rgba img = redline::image::read(slot.albedoPath); !img.empty()) {
        const redline::image::Rgba f = redline::image::fit(img, S, S);
        for (size_t i = 0; i < texels; ++i) {
            const float r = f.pixels[i * 4] / 255.0f, g = f.pixels[i * 4 + 1] / 255.0f, b = f.pixels[i * 4 + 2] / 255.0f;
            redness[i] = (r - g) / std::max(r + g + b, 0.05f);
        }
        painted = true;
    }
    if (const redline::image::Rgba img = redline::image::read(slot.armPath); !img.empty()) {
        const redline::image::Rgba f = redline::image::fit(img, S, S);
        for (size_t i = 0; i < texels; ++i)
            ao[i] = f.pixels[i * 4] / 255.0f;
        haveAo = true;
    }
    const std::vector<float> aoBlur = haveAo ? boxBlur(ao, S, 4) : ao;

    // Per texel, from the triangles: the squeeze's direction across the image
    // (texels), how strong, crease spacing (texels), metres per texel along u and v.
    std::vector<glm::vec2> squeeze(texels, glm::vec2(0.0f));
    std::vector<float> mags(texels, 0.0f), spacingPx(texels, 0.0f);
    std::vector<glm::vec2> metresPx(texels, glm::vec2(0.0f));
    std::vector<float> thin(texels, 0.0f);
    std::vector<uint8_t> covered(texels, 0);
    double redSum = 0.0;
    size_t redCount = 0;

    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const uint32_t i[3] = {idx[t], idx[t + 1], idx[t + 2]};
        if (int(verts[i[0]].layer + 0.5f) != slot.skin || !isSkin(verts[i[0]]) || !isSkin(verts[i[1]]) || !isSkin(verts[i[2]]))
            continue;
        const glm::vec2 uv[3] = {verts[i[0]].uv * float(S), verts[i[1]].uv * float(S), verts[i[2]].uv * float(S)};
        const float area = (uv[1].x - uv[0].x) * (uv[2].y - uv[0].y) - (uv[2].x - uv[0].x) * (uv[1].y - uv[0].y);
        if (std::abs(area) < 1e-6f)
            continue;
        // The surface's +u and +v directions here (metres per texel), as the shaders build them.
        const glm::vec3 dp1 = bv[i[1]].p - bv[i[0]].p, dp2 = bv[i[2]].p - bv[i[0]].p;
        const glm::vec2 du1 = uv[1] - uv[0], du2 = uv[2] - uv[0];
        const float r = 1.0f / area;
        glm::vec3 Tu = (dp1 * du2.y - dp2 * du1.y) * r, Tv = (dp2 * du1.x - dp1 * du2.x) * r;
        const float lu = glm::length(Tu), lv = glm::length(Tv);
        if (lu < 1e-9f || lv < 1e-9f)
            continue;
        Tu /= lu;
        Tv /= lv;
        // Crease directions: line up the three vertices' (their sign is arbitrary).
        glm::vec3 d[3] = {bv[i[0]].dir, bv[i[1]].dir, bv[i[2]].dir};
        for (int k = 1; k < 3; ++k)
            if (glm::dot(d[k], d[0]) < 0.0f)
                d[k] = -d[k];
        const int x0 = std::max(0, int(std::floor(std::min({uv[0].x, uv[1].x, uv[2].x})))),
                  x1 = std::min(S - 1, int(std::ceil(std::max({uv[0].x, uv[1].x, uv[2].x}))));
        const int y0 = std::max(0, int(std::floor(std::min({uv[0].y, uv[1].y, uv[2].y})))),
                  y1 = std::min(S - 1, int(std::ceil(std::max({uv[0].y, uv[1].y, uv[2].y}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const glm::vec2 p(float(x) + 0.5f, float(y) + 0.5f);
                const float w1 = ((p.x - uv[0].x) * (uv[2].y - uv[0].y) - (uv[2].x - uv[0].x) * (p.y - uv[0].y)) * r;
                const float w2 = ((uv[1].x - uv[0].x) * (p.y - uv[0].y) - (p.x - uv[0].x) * (uv[1].y - uv[0].y)) * r;
                const float w0 = 1.0f - w1 - w2;
                constexpr float e = -0.02f; // a hair over the edge: no cracks between triangles
                if (w0 < e || w1 < e || w2 < e)
                    continue;
                const size_t ti = size_t(y) * S + size_t(x);
                const glm::vec3 N = glm::normalize(bv[i[0]].n * w0 + bv[i[1]].n * w1 + bv[i[2]].n * w2);
                glm::vec3 D = d[0] * w0 + d[1] * w1 + d[2] * w2;
                D -= N * glm::dot(D, N);
                thin[ti] = bv[i[0]].thin * w0 + bv[i[1]].thin * w1 + bv[i[2]].thin * w2;
                covered[ti] = 1;
                metresPx[ti] = glm::vec2(lu, lv);
                if (painted) {
                    redSum += redness[ti];
                    ++redCount;
                }
                const float dl = glm::length(D);
                const float mag = bv[i[0]].mag * w0 + bv[i[1]].mag * w1 + bv[i[2]].mag * w2;
                if (mag < 0.02f || dl < 1e-6f)
                    continue;
                D /= dl;
                // In texels: metres along the surface's u and v, over metres per texel.
                glm::vec2 q(glm::dot(D, Tu) / lu, glm::dot(D, Tv) / lv);
                const float ql = glm::length(q);
                if (ql < 1e-9f)
                    continue;
                squeeze[ti] = q / ql;
                mags[ti] = mag;
                spacingPx[ti] = (bv[i[0]].spacing * w0 + bv[i[1]].spacing * w1 + bv[i[2]].spacing * w2) / (0.5f * (lu + lv));
            }
    }

    // The creases, drawn like a sculptor's strokes: from seeds about a crease
    // apart, each line runs across the squeeze (following its direction field
    // texel by texel), a few creases long, tapering at both ends, wavering a
    // little, each its own depth; deeper and denser where the skin bunches most.
    std::vector<float> height(texels, 0.0f); // metres (grooves go negative)
    uint32_t rng = 0x9E3779B9u ^ uint32_t(slot.skin * 7919);
    auto rand01 = [&]() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return float(rng & 0xFFFFFF) / float(0xFFFFFF);
    };
    auto at = [&](glm::vec2 p) -> size_t {
        const int x = int(p.x), y = int(p.y);
        return (x < 0 || y < 0 || x >= S || y >= S) ? SIZE_MAX : size_t(y) * S + size_t(x);
    };
    for (int cy = 0; cy < S; cy += 2)
        for (int cx = 0; cx < S; cx += 2) {
            const size_t ci = size_t(cy) * S + size_t(cx);
            const float mag = mags[ci], sp = spacingPx[ci];
            if (mag < 0.12f || sp < 1.0f)
                continue;
            // One seed per (spacing x spacing) patch, on average, more where it bunches more.
            const float chance = 4.0f / (sp * sp) * (0.35f + 0.65f * mag) * 0.6f;
            if (rand01() > chance)
                continue;
            const glm::vec2 seed(float(cx) + rand01() * 2.0f, float(cy) + rand01() * 2.0f);
            const float len = sp * (2.5f + 4.0f * rand01()) * (0.6f + 0.4f * mag); // half length, texels
            const float depth = sp * 0.5f * (metresPx[ci].x + metresPx[ci].y) * 0.085f * mag * (0.45f + 0.55f * rand01()) * kLineDepth * foldDepthForAge(age);
            const float halfW = std::max(1.4f, sp * (0.16f + 0.08f * rand01())); // soft shoulders: a fold, not a cut
            const float wobble = (rand01() - 0.5f) * 0.06f;
            for (int dirSign = -1; dirSign <= 1; dirSign += 2) {
                glm::vec2 p = seed;
                glm::vec2 prev(0.0f);
                for (float walked = 0.0f; walked < len; walked += 0.7f) {
                    const size_t pi = at(p);
                    if (pi == SIZE_MAX || !covered[pi] || mags[pi] < 0.02f)
                        break;
                    glm::vec2 line(-squeeze[pi].y, squeeze[pi].x);
                    if (glm::dot(prev, prev) > 0.0f && glm::dot(line, prev) < 0.0f)
                        line = -line;
                    if (glm::dot(prev, prev) == 0.0f)
                        line *= float(dirSign);
                    // A slow turn of its own, so no two lines run perfectly parallel.
                    const float c = std::cos(wobble), sn = std::sin(wobble);
                    line = glm::vec2(c * line.x - sn * line.y, sn * line.x + c * line.y);
                    prev = line;
                    const float taper = std::sin(3.14159265f * 0.5f * (1.0f - walked / len) + 1e-3f);
                    const float a = depth * std::sqrt(std::max(taper, 0.0f)) * std::min(1.0f, mags[pi] / std::max(mag, 1e-3f));
                    const int r = int(std::ceil(halfW * 2.5f));
                    for (int oy = -r; oy <= r; ++oy)
                        for (int ox = -r; ox <= r; ++ox) {
                            const glm::vec2 o{float(ox), float(oy)};
                            const float across = std::abs(glm::dot(o + (p - glm::floor(p)) - 0.5f, glm::vec2(-line.y, line.x)));
                            const size_t qi = at(p + o);
                            if (qi == SIZE_MAX || !covered[qi])
                                continue;
                            const float g = -a * std::exp(-(across * across) / (halfW * halfW));
                            height[qi] = std::min(height[qi], g);
                        }
                    p += line * 0.7f;
                }
            }
        }
    // Slopes (metres per metre) from the height map.
    std::vector<glm::vec2> slope(texels, glm::vec2(0.0f));
    for (int y = 1; y + 1 < S; ++y)
        for (int x = 1; x + 1 < S; ++x) {
            const size_t ti = size_t(y) * S + size_t(x);
            if (!covered[ti] || metresPx[ti].x <= 0.0f)
                continue;
            const float hx = (height[ti + 1] - height[ti - 1]) * 0.5f / metresPx[ti].x;
            const float hy = (height[ti + S] - height[ti - S]) * 0.5f / metresPx[ti].y;
            slope[ti] = glm::vec2(hx, hy);
        }
    // How deep each fold sits against a full-strength line for its spacing:
    // the shader darkens creases with it (skin folded into itself is shadowed).
    std::vector<float> fold(texels, 0.0f);
    for (size_t ti = 0; ti < texels; ++ti)
        if (covered[ti] && spacingPx[ti] > 0.0f) {
            const float full = spacingPx[ti] * 0.5f * (metresPx[ti].x + metresPx[ti].y) * 0.085f * kLineDepth;
            fold[ti] = std::clamp(-height[ti] / std::max(full, 1e-6f), 0.0f, 1.0f); // age already in height
        }
    const float redMean = redCount ? float(redSum / double(redCount)) : 0.0f;

    // Grow the covered texels a few pixels past the islands' edges (mipmaps blend across them).
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<uint8_t> next = covered;
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                const size_t ti = size_t(y) * S + size_t(x);
                if (covered[ti])
                    continue;
                for (const glm::ivec2 o : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
                    const int nx = x + o.x, ny = y + o.y;
                    if (nx < 0 || ny < 0 || nx >= S || ny >= S)
                        continue;
                    const size_t ni = size_t(ny) * S + size_t(nx);
                    if (covered[ni] == 1) {
                        slope[ti] = slope[ni];
                        thin[ti] = thin[ni];
                        fold[ti] = fold[ni];
                        next[ti] = 2;
                        break;
                    }
                }
            }
        for (uint8_t& c : next)
            c = c ? 1 : 0;
        covered.swap(next);
    }

    for (size_t ti = 0; ti < texels; ++ti) {
        // Normal (OpenGL convention): a height field's tilt is (-du, +dv) (v runs down the image).
        const glm::vec3 n = glm::normalize(glm::vec3(-slope[ti].x, slope[ti].y, 1.0f));
        uint8_t* q = &(*slot.normal)[ti * 4];
        q[0] = toByte(n.x * 0.5f + 0.5f);
        q[1] = toByte(n.y * 0.5f + 0.5f);
        q[2] = toByte(n.z * 0.5f + 0.5f);
        q[3] = 255;
        // Blood: where the paint is redder than this skin's average (lips,
        // cheeks, nose, ears), plus thin parts (ears) where it shows through.
        const float vasc = std::clamp(0.45f + (painted ? (redness[ti] - redMean) * 7.0f : 0.0f) + 0.35f * thin[ti], 0.1f, 1.0f);
        // Cavity: how much darker the AO is here than around it (pits, creases).
        const float cav = haveAo ? std::clamp(1.0f - std::max(aoBlur[ti] - ao[ti], 0.0f) * 6.0f, 0.15f, 1.0f) : 1.0f;
        uint8_t* c = &(*slot.colour)[ti * 4];
        c[0] = toByte(srgbEncode(vasc));
        c[1] = toByte(srgbEncode(thin[ti]));
        c[2] = toByte(srgbEncode(cav));
        c[3] = 255;
        // ARM red: fold occlusion (1 = open skin, 0 = deepest part of a crease).
        (*slot.arm)[ti * 4 + 0] = toByte(1.0f - fold[ti]);
    }
}

} // namespace

void setSkinDetailEnabled(bool on) { g_enabled = on; }

bool registerSkinDetailLayer(redline::TextureLibrary& lib, const std::string& pack, const std::string& tile, int skinLayer,
                             const std::string& albedoPath, const std::string& armPath)
{
    if (skinLayer < 0 || !g_enabled)
        return false;
    DetailSlot slot;
    slot.pack = pack;
    slot.tile = tile;
    slot.skin = skinLayer;
    slot.albedoPath = albedoPath;
    slot.armPath = armPath;
    slot.colour = std::make_shared<std::vector<uint8_t>>();
    slot.normal = std::make_shared<std::vector<uint8_t>>();
    slot.arm = std::make_shared<std::vector<uint8_t>>();
    fillNeutral(slot);
    redline::TextureLayerDesc d;
    d.name = "character_" + pack + "_" + tile + "_detail";
    d.pixelsWidth = d.pixelsHeight = kDetailSize;
    d.albedoPixels = slot.colour;
    d.normalPixels = slot.normal;
    d.armPixels = slot.arm;
    d.tileMetres = 1.0f;
    d.normalStrength = 1.0f;
    const int layer = lib.add(d);
    if (layer != skinLayer + 1) {
        redline::log::warn("Skin detail for " + pack + " " + tile + " not next to its skin layer: left out");
        return false;
    }
    g_slots.push_back(std::move(slot));
    return true;
}

bool hasSkinDetail(int layer)
{
    for (const DetailSlot& s : g_slots)
        if (s.skin == layer)
            return true;
    return false;
}

// How hard one expression squeezes its own skin (95th percentile of the
// compression it causes). Each unit's lines are judged against its own
// squeeze: brow skin bunches less than the cheeks do but still folds.
float unitSqueeze(const std::unordered_map<uint32_t, VertexStrain>& acc)
{
    std::vector<float> c;
    c.reserve(acc.size());
    for (const auto& [v, s] : acc)
        if (s.area > 0.0f && s.compress / s.area > 0.01f)
            c.push_back(s.compress / s.area);
    if (c.empty())
        return 0.4f;
    const size_t k = std::min(c.size() - 1, size_t(0.95 * double(c.size())));
    std::nth_element(c.begin(), c.begin() + std::ptrdiff_t(k), c.end());
    return std::clamp(c[k], 0.12f, 0.6f);
}

void prepareSkinDetail(FaceRig* rig, redline::SkinnedMeshData& skin)
{
    std::vector<redline::Vertex>& verts = skin.bindPose.vertices;
    const std::vector<uint32_t>& idx = skin.bindPose.indices;
    std::vector<uint8_t> detail(verts.size(), 0);
    for (size_t v = 0; v < verts.size(); ++v)
        if (isSkin(verts[v]) && verts[v].layer >= 0.0f && hasSkinDetail(int(verts[v].layer + 0.5f))) {
            detail[v] = 1;
            verts[v].material = redline::withSkinDetail(verts[v].material, 0.0f, 0.0f);
        }
    if (!rig)
        return;
    rig->detailVertices.clear();
    for (size_t v = 0; v < verts.size(); ++v)
        if (detail[v])
            rig->detailVertices.push_back(uint32_t(v));
    if (rig->detailVertices.empty())
        return;
    std::vector<glm::vec3> offset(verts.size(), glm::vec3(0.0f));
    std::vector<uint8_t> moved(verts.size(), 0);
    for (FaceRig::Unit& u : rig->units) {
        u.strain.clear();
        for (const auto& [v, d] : u.offsets)
            if (v < verts.size()) {
                offset[v] = d;
                moved[v] = 1;
            }
        std::unordered_map<uint32_t, VertexStrain> acc;
        accumulate(verts, idx, unitTriangleStrain(verts, idx, offset, moved), acc);
        const float squeeze = unitSqueeze(acc);
        for (const auto& [v, s] : acc) {
            if (s.area <= 0.0f || !detail[v])
                continue;
            const float strain = std::clamp(s.strain / s.area / squeeze, -1.5f, 1.5f);
            if (std::abs(strain) > 0.02f)
                u.strain.emplace_back(v, strain);
        }
        for (const auto& [v, d] : u.offsets)
            if (v < verts.size()) {
                offset[v] = glm::vec3(0.0f);
                moved[v] = 0;
            }
    }
}

void applySkinDetail(const FaceRig& rig, const FaceState& face, float flush, std::vector<redline::Vertex>& skinned)
{
    if (rig.detailVertices.empty())
        return;
    static thread_local std::vector<float> strain;
    strain.assign(skinned.size(), 0.0f);
    if (face.weight.size() == rig.units.size())
        for (size_t u = 0; u < rig.units.size(); ++u) {
            const float w = face.weight[u];
            if (std::abs(w) < 0.002f)
                continue;
            for (const auto& [v, s] : rig.units[u].strain)
                if (v < strain.size())
                    strain[v] += w * s;
        }
    for (uint32_t v : rig.detailVertices)
        if (v < skinned.size())
            skinned[v].material = redline::withSkinDetail(skinned[v].material, std::clamp(strain[v], -1.0f, 1.0f), flush);
    if (std::getenv("REDLINE_SKIN_DETAIL_DUMP")) {
        static int calls = 0;
        if (++calls % 20 == 0) {
            int creased = 0, smoothed = 0;
            float top = 0.0f;
            for (uint32_t v : rig.detailVertices)
                if (v < strain.size()) {
                    creased += strain[v] > 0.3f;
                    smoothed += strain[v] < -0.3f;
                    top = std::max(top, strain[v]);
                }
            redline::log::info("Skin detail: " + std::to_string(creased) + " creased, " + std::to_string(smoothed) +
                               " stretched, top " + std::to_string(top) + ", flush " + std::to_string(flush));
        }
    }
}

void bakeSkinDetail()
{
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::string> packs;
    for (const DetailSlot& s : g_slots)
        if (std::find(packs.begin(), packs.end(), s.pack) == packs.end())
            packs.push_back(s.pack);
    for (const std::string& name : packs) {
        CharacterLook look;
        look.pack = name;
        look.groom = false;
        const redline::physics::HumanoidRig rig(1.78f, 75.0f);
        redline::SkinnedMeshData skin;
        FaceRig face;
        std::string error;
        if (!loadHumanBody(rig, look, skin, &error, nullptr, nullptr, nullptr, &face)) {
            redline::log::warn("Skin detail for " + name + " not baked: " + error);
            continue;
        }
        const std::vector<redline::Vertex>& verts = skin.bindPose.vertices;
        const std::vector<uint32_t>& idx = skin.bindPose.indices;
        const float unit = unitsToMetres(skin);
        std::vector<uint8_t> wanted(verts.size(), 0);
        for (size_t v = 0; v < verts.size(); ++v)
            wanted[v] = isSkin(verts[v]) && verts[v].layer >= 0.0f && hasSkinDetail(int(verts[v].layer + 0.5f));
        std::vector<BakeVertex> bv(verts.size());
        for (size_t v = 0; v < verts.size(); ++v) {
            bv[v].p = verts[v].position * unit;
            bv[v].n = glm::normalize(verts[v].normal);
        }
        // Thinness: ears ~2-5 mm through, nostril wings ~5, lids; lips ~10 a little; a cheek or chin none.
        const std::vector<float> through = throughDistance(verts, idx, unit, wanted);
        // The lids are thin, but behind them is the eyeball: no light comes
        // through them (they glowed orange under the brow at noon).
        glm::vec3 eyeSum[2] = {glm::vec3(0.0f), glm::vec3(0.0f)};
        int eyeN[2] = {0, 0};
        for (const redline::Vertex& v : verts)
            if (int(v.material + 0.5f) == int(redline::Material::Eye)) {
                const int e = v.position.x >= 0.0f ? 0 : 1;
                eyeSum[e] += v.position * unit;
                ++eyeN[e];
            }
        for (size_t v = 0; v < verts.size(); ++v) {
            const float d = through[v];
            bv[v].thin = d >= 1.0f ? 0.0f : 1.0f - std::clamp((d - 0.0025f) / 0.011f, 0.0f, 1.0f);
            bv[v].thin = bv[v].thin * bv[v].thin * (3.0f - 2.0f * bv[v].thin);
            for (int e = 0; e < 2; ++e)
                if (eyeN[e] > 0) {
                    const float r = glm::length(bv[v].p - eyeSum[e] / float(eyeN[e]));
                    bv[v].thin *= std::clamp((r - 0.019f) / 0.008f, 0.0f, 1.0f);
                }
        }
        // A sculpted body has its folds modelled and its lips, nose and lids are
        // shells over a hollow head: only the ears let light through.
        const CharacterPack* own = characterPack(name);
        const bool sculpted = own && !own->bodyFile.empty();
        if (sculpted)
            for (BakeVertex& b : bv)
                b.thin *= 0.25f + 0.75f * std::clamp((std::abs(b.p.x) - 0.060f) / 0.008f, 0.0f, 1.0f);
        // Creases: for each vertex, the unit that bunches it most, and which way.
        std::vector<float> best(verts.size(), 0.0f);
        std::vector<glm::vec3> offset(verts.size(), glm::vec3(0.0f));
        std::vector<uint8_t> moved(verts.size(), 0);
        const float lines = characterBuild(name).skinLines;
        for (const FaceRig::Unit& u : face.units) {
            const bool lower = u.name.rfind("mouth-", 0) == 0 || u.name.rfind("nose-", 0) == 0 || u.name.rfind("neck-", 0) == 0;
            const float shown = lower ? lines : 1.0f;
            for (const auto& [v, d] : u.offsets)
                if (v < verts.size()) {
                    offset[v] = d;
                    moved[v] = 1;
                }
            std::unordered_map<uint32_t, VertexStrain> acc;
            accumulate(verts, idx, unitTriangleStrain(verts, idx, offset, moved), acc);
            const float spacing = creaseSpacing(u.name);
            const float squeeze = unitSqueeze(acc);
            for (const auto& [v, s] : acc) {
                if (s.area <= 0.0f)
                    continue;
                const float c = s.compress / s.area;
                if (c / squeeze > best[v]) {
                    best[v] = c / squeeze;
                    bv[v].dir = principal(s.tensor, glm::vec3(0.3f, 1.0f, 0.1f));
                    // Only skin squeezed hard folds: a light squeeze bunches up without a line.
                    const float t = std::clamp((c / squeeze - 0.35f) / 0.55f, 0.0f, 1.0f);
                    bv[v].mag = t * t * (3.0f - 2.0f * t) * (sculpted ? (spacing > 0.01f ? 0.0f : 0.5f) : 1.0f) * shown;
                    bv[v].spacing = spacing;
                }
            }
            for (const auto& [v, d] : u.offsets)
                if (v < verts.size()) {
                    offset[v] = glm::vec3(0.0f);
                    moved[v] = 0;
                }
        }
        {
            std::vector<float> b;
            for (float c : best)
                if (c > 0.0f)
                    b.push_back(c);
            std::sort(b.begin(), b.end());
            if (!b.empty() && std::getenv("REDLINE_SKIN_DETAIL_DUMP")) {
                char m[200];
                std::snprintf(m, sizeof m, "Skin detail %s: %zu squeezed vertices, compression p50 %.3f p90 %.3f p99 %.3f max %.3f",
                              name.c_str(), b.size(), b[b.size() / 2], b[b.size() * 9 / 10], b[b.size() * 99 / 100], b.back());
                redline::log::info(m);
            }
        }
        int baked = 0;
        for (DetailSlot& s : g_slots)
            if (s.pack == name) {
                bakeSlot(s, packAge(name), verts, idx, bv);
                ++baked;
                // REDLINE_SKIN_DETAIL_DUMP=folder: write the baked maps out (to look at them).
                if (const char* dump = std::getenv("REDLINE_SKIN_DETAIL_DUMP")) {
                    static const char* kNames[3] = {"_blood_thin_cavity.jpg", "_wrinkles.jpg", "_folds.jpg"};
                    for (int k = 0; k < 3; ++k) {
                        redline::image::Rgba img;
                        img.width = img.height = kDetailSize;
                        img.pixels = k == 0 ? *s.colour : k == 1 ? *s.normal : *s.arm;
                        redline::image::writeJpeg(std::string(dump) + "/" + s.pack + "_" + s.tile + kNames[k], img, 90);
                    }
                }
            }
        (void)baked;
    }
    if (!packs.empty()) {
        char msg[160];
        std::snprintf(msg, sizeof msg, "Skin detail (wrinkles, blood, thinness, cavity): %zu layers for %zu packs in %.1f s",
                      g_slots.size(), packs.size(),
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        redline::log::info(msg);
    }
}

} // namespace sandbox
