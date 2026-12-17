#include "redline/Renderer.h"

#include <algorithm>
#include <glm/geometric.hpp>

namespace redline {

size_t Renderer::packLocalLights(const glm::vec3& camera, const glm::vec3& origin, glm::vec4* pos, glm::vec4* color,
                                 glm::vec4* dir) const
{
    std::vector<std::pair<float, const LocalLight*>> order;
    order.reserve(localLights.size());
    for (const LocalLight& l : localLights)
        order.push_back({std::max(glm::length(l.position - camera) - l.radius, 0.0f), &l});
    const size_t n = std::min(order.size(), kMaxLocalLights);
    std::partial_sort(order.begin(), order.begin() + std::ptrdiff_t(n), order.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < n; ++i) {
        const LocalLight& l = *order[i].second;
        pos[i] = glm::vec4(l.position - origin, l.radius);
        color[i] = glm::vec4(l.color, l.cosOuter);
        dir[i] = glm::vec4(glm::normalize(l.direction + glm::vec3(0.0f, 1e-6f, 0.0f)), l.cosInner);
    }
    return n;
}

void Renderer::packBlackouts(glm::vec4* areas, float* levels) const
{
    for (size_t i = 0; i < kMaxBlackouts; ++i) {
        areas[i] = glm::vec4(0.0f);
        levels[i] = 0.0f;
    }
    for (size_t i = 0; i < blackouts.size() && i < kMaxBlackouts; ++i) {
        areas[i] = glm::vec4(blackouts[i].min, blackouts[i].max);
        levels[i] = std::clamp(blackouts[i].level, 0.0f, 1.0f);
    }
}

} // namespace redline
