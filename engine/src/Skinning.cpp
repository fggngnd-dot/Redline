#include "redline/Skinning.h"

#include <glm/glm.hpp>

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
    for (size_t i = 0; i < src.size(); ++i) {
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
        bounds.include(v.position);
    }
}

} // namespace redline
