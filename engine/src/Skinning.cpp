#include "redline/Skinning.h"
#include "redline/Parallel.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace redline {

void skinVertices(const SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices, std::vector<Vertex>& out,
                  Bounds& bounds)
{
    const size_t boneCount = std::min(boneMatrices.size(), skin.inverseBind.size());
    // Bone transforms are affine: 3 rows of 4 (the bottom row is 0 0 0 1),
    // a quarter less to blend per vertex than whole 4x4 matrices.
    struct Affine {
        glm::vec4 r0, r1, r2;
    };
    std::vector<Affine> palette(boneCount);
    for (size_t b = 0; b < boneCount; ++b) {
        const glm::mat4 m = boneMatrices[b] * skin.inverseBind[b];
        palette[b] = {glm::vec4(m[0][0], m[1][0], m[2][0], m[3][0]), glm::vec4(m[0][1], m[1][1], m[2][1], m[3][1]),
                      glm::vec4(m[0][2], m[1][2], m[2][2], m[3][2])};
    }

    const std::vector<Vertex>& src = skin.bindPose.vertices;
    out.resize(src.size());
    // Teo's body is ~100k vertices skinned every frame: in pieces on the
    // worker pool, each with its own bounds, merged after.
    std::vector<Bounds> pieceBounds(parallelPieces(src.size(), 2048));
    parallelFor(src.size(), 2048, [&](size_t begin, size_t end, size_t piece) {
        Bounds local;
        for (size_t i = begin; i < end; ++i) {
            const SkinWeights& w = skin.weights[i];
            glm::vec4 r0(0.0f), r1(0.0f), r2(0.0f);
            for (int k = 0; k < 4; ++k) {
                const float wt = w.weight[size_t(k)];
                if (wt > 0.0f && w.bone[size_t(k)] < boneCount) {
                    const Affine& a = palette[w.bone[size_t(k)]];
                    r0 += a.r0 * wt;
                    r1 += a.r1 * wt;
                    r2 += a.r2 * wt;
                }
            }
            const glm::vec4 p(src[i].position, 1.0f);
            const glm::vec3 sn = src[i].normal;
            Vertex v = src[i];
            v.position = {glm::dot(r0, p), glm::dot(r1, p), glm::dot(r2, p)};
            const glm::vec3 n{glm::dot(glm::vec3(r0), sn), glm::dot(glm::vec3(r1), sn), glm::dot(glm::vec3(r2), sn)};
            const float len2 = glm::dot(n, n);
            v.normal = len2 > 1e-16f ? n * (1.0f / std::sqrt(len2)) : sn;
            out[i] = v;
            local.include(v.position);
        }
        pieceBounds[piece] = local;
    });
    bounds = Bounds{};
    for (const Bounds& b : pieceBounds)
        if (b.valid()) {
            bounds.include(b.min);
            bounds.include(b.max);
        }
}

MeshData skinnedMeshData(const SkinnedMeshData& skin)
{
    MeshData out = skin.bindPose;
    out.skin.resize(out.vertices.size());
    for (size_t i = 0; i < out.vertices.size() && i < skin.weights.size(); ++i) {
        const SkinWeights& w = skin.weights[i];
        float sum = 0.0f;
        for (int k = 0; k < 4; ++k)
            sum += std::max(w.weight[size_t(k)], 0.0f);
        SkinVertex& v = out.skin[i];
        if (sum <= 0.0f) {
            v = SkinVertex{};
            continue;
        }
        // Quantize to 0..255, keeping the total exactly 255 (the biggest weight takes the rounding).
        int total = 0, biggest = 0;
        for (int k = 0; k < 4; ++k) {
            v.bone[k] = w.bone[size_t(k)];
            const int q = int(std::lround(std::max(w.weight[size_t(k)], 0.0f) / sum * 255.0f));
            v.weight[k] = uint8_t(std::clamp(q, 0, 255));
            total += v.weight[k];
            if (w.weight[size_t(k)] > w.weight[size_t(biggest)])
                biggest = k;
        }
        v.weight[biggest] = uint8_t(std::clamp(int(v.weight[biggest]) + 255 - total, 0, 255));
    }
    return out;
}

int32_t appendBonePalette(const SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices,
                          std::vector<glm::vec4>& palette)
{
    const int32_t first = int32_t(palette.size() / 3);
    const size_t boneCount = std::min(boneMatrices.size(), skin.inverseBind.size());
    for (size_t b = 0; b < boneCount; ++b) {
        const glm::mat4 m = boneMatrices[b] * skin.inverseBind[b];
        for (int r = 0; r < 3; ++r) // glm is column-major: row r = (m[0][r], m[1][r], m[2][r], m[3][r])
            palette.push_back({m[0][r], m[1][r], m[2][r], m[3][r]});
    }
    return first;
}

Bounds poseBounds(const std::vector<glm::mat4>& boneMatrices, const glm::vec3& origin, float pad)
{
    Bounds b;
    for (const glm::mat4& m : boneMatrices)
        b.include(origin + glm::vec3(m[3]));
    if (b.valid()) {
        b.min -= glm::vec3(pad);
        b.max += glm::vec3(pad);
    }
    return b;
}

} // namespace redline
