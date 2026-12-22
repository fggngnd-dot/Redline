#include "redline/Skinning.h"

#include "redline/Parallel.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace redline {

void skinVertices(const SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices, std::vector<Vertex>& out,
                  Bounds& bounds)
{
    const size_t boneCount = std::min(boneMatrices.size(), skin.inverseBind.size());
    std::vector<glm::mat4> palette(boneCount);
    for (size_t b = 0; b < boneCount; ++b)
        palette[b] = boneMatrices[b] * skin.inverseBind[b];

    const std::vector<Vertex>& src = skin.bindPose.vertices;
    out.resize(src.size());
    bounds = Bounds{};
    std::mutex join;
    parallelRanges(src.size(), 8192, [&](size_t begin, size_t end) {
    Bounds part;
    for (size_t i = begin; i < end; ++i) {
        const SkinWeights& w = skin.weights[i];
        glm::mat4 m(0.0f);
        for (int k = 0; k < 4; ++k)
            if (w.weight[size_t(k)] > 0.0f && w.bone[size_t(k)] < boneCount)
                m += palette[w.bone[size_t(k)]] * w.weight[size_t(k)];
        Vertex v = src[i];
        v.position = glm::vec3(m * glm::vec4(src[i].position, 1.0f));
        const glm::vec3 n = glm::mat3(m) * src[i].normal;
        const float len = glm::length(n);
        v.normal = len > 1e-8f ? n / len : src[i].normal;
        out[i] = v;
        part.include(v.position);
    }
    std::lock_guard lock(join);
    bounds.include(part.min);
    bounds.include(part.max);
    });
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
