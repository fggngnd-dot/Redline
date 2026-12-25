#include "BodyLod.h"
#include <meshoptimizer.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <redline/Log.h>

namespace sandbox {

namespace {

int materialOf(const redline::Vertex& v) { return int(v.material + 0.5f); }

bool keptWhole(const redline::Vertex& v)
{
    const int m = materialOf(v);
    return m == int(redline::Material::Eye) || m == int(redline::Material::Strands);
}

// A brow, stubble or lash hair drawn as a ribbon (OwnBody.cpp's addRibbon, |uv.x| under 0.32): both
// renderers' vertex shaders give these no width at all below 700 pixels a metre (they leave far views to
// the skin's own paint), and the light body is only drawn below kLightPixelsPerMetre.
bool faceHair(const redline::Vertex& v)
{
    return materialOf(v) == int(redline::Material::Strands) && v.layer < -1.5f && std::abs(v.uv.x) < 0.32f;
}

} // namespace

BodyLod makeBodyLod(redline::SkinnedMeshData& body, ClothRig* cloth, FaceRig* face, float heightMetres, float keepTriangles,
                    float errorMetres, const char* who)
{
    BodyLod lod;
    std::vector<redline::Vertex>& verts = body.bindPose.vertices;
    std::vector<uint32_t>& idx = body.bindPose.indices;
    const size_t n = verts.size();
    if (n == 0 || idx.size() < 3 || body.weights.size() != n)
        return lod;
    redline::Bounds box;
    for (const redline::Vertex& v : verts)
        box.include(v.position);
    const float unitsPerMetre = (box.max.y - box.min.y) / std::max(heightMetres, 0.1f);

    // What may move: everything but the eyes and the hair cards, and never a
    // vertex where one texture set or material meets another, an end of a
    // fold patch, or (meshopt's own rule) an open edge.
    std::vector<unsigned char> lock(n, 0);
    size_t faceHairs = 0;
    std::vector<uint32_t> whole, rest;
    whole.reserve(idx.size() / 4);
    rest.reserve(idx.size());
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const uint32_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
        if (a >= n || b >= n || c >= n)
            continue;
        const redline::Vertex &va = verts[a], &vb = verts[b], &vc = verts[c];
        if (faceHair(va) && faceHair(vb) && faceHair(vc)) {
            ++faceHairs;
            continue; // the shaders draw none of these this far off (see faceHair)
        }
        if (keptWhole(va) || keptWhole(vb) || keptWhole(vc)) {
            whole.insert(whole.end(), {a, b, c});
            lock[a] = lock[b] = lock[c] = meshopt_SimplifyVertex_Lock;
            continue;
        }
        const bool mixed = materialOf(va) != materialOf(vb) || materialOf(va) != materialOf(vc) || va.layer != vb.layer ||
                           va.layer != vc.layer;
        if (mixed)
            lock[a] = lock[b] = lock[c] = meshopt_SimplifyVertex_Lock;
        rest.insert(rest.end(), {a, b, c});
    }
    if (cloth)
        for (const ClothRig::Patch& p : cloth->patches) {
            if (p.a < n)
                lock[p.a] = meshopt_SimplifyVertex_Lock;
            if (p.b < n)
                lock[p.b] = meshopt_SimplifyVertex_Lock;
        }
    // The look round each vertex: its normal, texture place and colour.
    constexpr size_t kAttributes = 8;
    std::vector<float> attributes(n * kAttributes);
    for (size_t i = 0; i < n; ++i) {
        const redline::Vertex& v = verts[i];
        float* a = &attributes[i * kAttributes];
        a[0] = v.normal.x, a[1] = v.normal.y, a[2] = v.normal.z;
        a[3] = v.uv.x, a[4] = v.uv.y;
        a[5] = v.color.r, a[6] = v.color.g, a[7] = v.color.b;
    }
    const float weights[kAttributes] = {0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 0.25f, 0.25f, 0.25f};
    std::vector<uint32_t> simplified(rest.size());
    float error = 0.0f;
    const size_t target = size_t(double(rest.size() / 3) * std::clamp(keepTriangles, 0.02f, 1.0f)) * 3;
    const size_t kept =
        rest.empty() ? 0
                     : meshopt_simplifyWithAttributes(simplified.data(), rest.data(), rest.size(), &verts[0].position.x, n,
                                                      sizeof(redline::Vertex), attributes.data(), kAttributes * sizeof(float),
                                                      weights, kAttributes, lock.data(), target, errorMetres * unitsPerMetre,
                                                      meshopt_SimplifyLockBorder | meshopt_SimplifyErrorAbsolute |
                                                          meshopt_SimplifyRegularize,
                                                      &error);
    simplified.resize(kept);
    std::vector<uint32_t> light = whole;
    light.insert(light.end(), simplified.begin(), simplified.end());

    // The light copy's vertices first (in their old order), then the rest.
    std::vector<uint8_t> used(n, 0);
    for (const uint32_t v : light)
        used[v] = 1;
    std::vector<uint32_t> order;
    order.reserve(n);
    for (uint32_t i = 0; i < n; ++i)
        if (used[i])
            order.push_back(i);
    lod.vertices = order.size();
    for (uint32_t i = 0; i < n; ++i)
        if (!used[i])
            order.push_back(i);
    std::vector<uint32_t> to(n);
    for (uint32_t k = 0; k < n; ++k)
        to[order[k]] = k;

    {
        std::vector<redline::Vertex> v2(n);
        std::vector<redline::SkinWeights> w2(n);
        for (size_t k = 0; k < n; ++k) {
            v2[k] = verts[order[k]];
            w2[k] = body.weights[order[k]];
        }
        verts.swap(v2);
        body.weights.swap(w2);
        if (body.bindPose.skin.size() == n) {
            std::vector<redline::SkinVertex> s2(n);
            for (size_t k = 0; k < n; ++k)
                s2[k] = body.bindPose.skin[order[k]];
            body.bindPose.skin.swap(s2);
        }
        for (uint32_t& i : idx)
            i = i < n ? to[i] : i;
        for (uint32_t& i : light)
            i = to[i];
        body.bindPose.clusters = {};
    }
    auto remap = [&](uint32_t& v) {
        if (v < n)
            v = to[v];
    };
    if (cloth) {
        for (ClothRig::Loose& l : cloth->vertices)
            remap(l.vertex);
        for (ClothRig::Patch& p : cloth->patches) {
            remap(p.a);
            remap(p.b);
        }
        for (auto& [v, patch] : cloth->creased)
            remap(v);
        for (ClothRig::Hem& h : cloth->hem) {
            remap(h.vertex);
            remap(h.under);
        }
        for (auto& [zip, jacket] : cloth->sewn) {
            remap(zip);
            remap(jacket);
        }
    }
    if (face) {
        for (FaceRig::Unit& u : face->units) {
            for (auto& [v, d] : u.offsets)
                remap(v);
            for (auto& [v, s] : u.strain)
                remap(v);
        }
        for (uint32_t& v : face->detailVertices)
            remap(v);
    }

    // The nearest kept vertex of the same material, for each one left out (a 2 cm grid).
    lod.nearest.resize(n);
    {
        const float cell = std::max(0.02f * unitsPerMetre, 1e-6f);
        auto keyOf = [&](const glm::ivec3& q) {
            return uint64_t(q.x & 0xFFFFF) | (uint64_t(q.y & 0xFFFFF) << 20) | (uint64_t(q.z & 0xFFFFF) << 40);
        };
        auto cellOf = [&](const glm::vec3& p) { return glm::ivec3(glm::floor((p - box.min) / cell)); };
        std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
        for (uint32_t k = 0; k < lod.vertices; ++k) {
            lod.nearest[k] = k;
            grid[keyOf(cellOf(verts[k].position))].push_back(k);
        }
        for (uint32_t k = uint32_t(lod.vertices); k < n; ++k) {
            const glm::ivec3 c = cellOf(verts[k].position);
            uint32_t best = 0;
            float bestD = 1e30f;
            bool sameKind = false;
            for (int r = 1; r <= 3 && !sameKind; ++r)
                for (int dz = -r; dz <= r; ++dz)
                    for (int dy = -r; dy <= r; ++dy)
                        for (int dx = -r; dx <= r; ++dx) {
                            const auto it = grid.find(keyOf(c + glm::ivec3(dx, dy, dz)));
                            if (it == grid.end())
                                continue;
                            for (const uint32_t j : it->second) {
                                const bool same = materialOf(verts[j]) == materialOf(verts[k]);
                                if (sameKind && !same)
                                    continue;
                                const glm::vec3 d = verts[j].position - verts[k].position;
                                const float dd = glm::dot(d, d);
                                if ((same && !sameKind) || dd < bestD) { // the same material beats a nearer other one
                                    bestD = dd;
                                    best = j;
                                    sameKind = same;
                                }
                            }
                        }
            lod.nearest[k] = best;
        }
    }

    lod.skin.inverseBind = body.inverseBind;
    lod.skin.firstDetailBone = body.firstDetailBone;
    lod.skin.detailRig = body.detailRig;
    lod.skin.weights.assign(body.weights.begin(), body.weights.begin() + std::ptrdiff_t(lod.vertices));
    lod.skin.bindPose.vertices.assign(verts.begin(), verts.begin() + std::ptrdiff_t(lod.vertices));
    lod.skin.bindPose.indices = std::move(light);
    lod.skin.bindPose.origin = body.bindPose.origin;
    lod.skin.bindPose.bounds = body.bindPose.bounds;
    if (body.bindPose.skin.size() == n)
        lod.skin.bindPose.skin.assign(body.bindPose.skin.begin(), body.bindPose.skin.begin() + std::ptrdiff_t(lod.vertices));

    char msg[320];
    std::snprintf(msg, sizeof msg,
                  "%s, light copy: %zu of %zu triangles (%zu kept whole: eyes, hair cards; %zu brow and stubble "
                  "hairs left out), %zu of %zu vertices, surface within %.1f mm",
                  who, lod.skin.bindPose.indices.size() / 3, idx.size() / 3, whole.size() / 3, faceHairs, lod.vertices, n,
                  double(error / std::max(unitsPerMetre, 1e-6f) * 1000.0f));
    redline::log::info(msg);
    return lod;
}

} // namespace sandbox

namespace sandbox {

redline::SkinnedMeshData lightStrands(const redline::SkinnedMeshData& strands, int every)
{
    redline::SkinnedMeshData out;
    out.inverseBind = strands.inverseBind;
    out.firstDetailBone = strands.firstDetailBone;
    out.detailRig = strands.detailRig;
    const std::vector<redline::Vertex>& v = strands.bindPose.vertices;
    if (every < 1 || v.empty() || strands.weights.size() != v.size())
        return out;
    // Each strand is a run of vertex pairs from its root (uv.y 0) to its tip (uv.y 1).
    size_t start = 0, strand = 0;
    for (size_t i = 0; i <= v.size(); i += 2) {
        if (i < v.size() && (i == 0 || v[i].uv.y > 0.0f))
            continue;
        if (i - start >= 4 && strand++ % size_t(every) == 0) {
            const uint32_t first = uint32_t(out.bindPose.vertices.size());
            for (size_t k = start; k < i; ++k) {
                redline::Vertex c = v[k];
                c.uv.x *= float(every); // as wide as the ones left out together: the same share of each pixel
                out.bindPose.vertices.push_back(c);
                out.weights.push_back(strands.weights[k]);
                out.bindPose.bounds.include(c.position);
            }
            for (uint32_t p = 0; p + 1 < uint32_t((i - start) / 2); ++p) {
                const uint32_t a = first + p * 2;
                out.bindPose.indices.insert(out.bindPose.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
            }
        }
        start = i;
    }
    return out;
}

} // namespace sandbox
