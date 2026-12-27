#include "fx/EffectBudget.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::fx {

bool isEffect(const redline::MeshInstance& in)
{
    const int flags = int(in.params.w);
    return in.mesh && (flags & 32) && (flags & (256 | 512)) && in.mesh->bounds().valid();
}

float screenCoverage(float radius, float distance, float tanHalfFovY, float aspect)
{
    if (radius <= 0.0f)
        return 0.0f;
    // Inside or touching it: it fills the view.
    const float d = std::max(distance, radius * 1.05f);
    // Angular radius against the half-height of the view, as a disc's share of the (aspect x 1) screen.
    const float r = std::tan(std::asin(std::min(radius / d, 0.999f))) / std::max(tanHalfFovY, 1e-3f);
    return std::min(1.0f, 3.14159265f * r * r / (4.0f * std::max(aspect, 0.1f)));
}

std::vector<char> chooseDrops(const std::vector<EffectCost>& effects, float screens, EffectBudgetStats& st)
{
    st = {};
    st.puffs = effects.size();
    for (const EffectCost& e : effects)
        st.coverage += e.cover;
    st.kept = st.coverage;
    std::vector<char> drop(effects.size(), 0);
    if (st.coverage <= screens)
        return drop;
    std::vector<size_t> order(effects.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const EffectCost &x = effects[a], &y = effects[b];
        if (x.opacity != y.opacity)
            return x.opacity < y.opacity;
        return x.cover != y.cover ? x.cover > y.cover : a < b;
    });
    for (size_t i : order) {
        if (st.kept <= screens)
            break;
        drop[i] = 1;
        st.kept -= effects[i].cover;
        ++st.dropped;
    }
    return drop;
}

EffectBudgetStats budgetEffects(std::vector<redline::MeshInstance>& instances, const glm::vec3& viewPos, float tanHalfFovY,
                                float aspect, float screens)
{
    std::vector<size_t> where;
    std::vector<EffectCost> costs;
    for (size_t i = 0; i < instances.size(); ++i) {
        const redline::MeshInstance& in = instances[i];
        if (!isEffect(in))
            continue;
        const redline::Bounds& b = in.mesh->bounds();
        const float scale = std::max({glm::length(in.rotation[0]), glm::length(in.rotation[1]), glm::length(in.rotation[2])});
        float radius = 0.5f * glm::length(b.max - b.min) * scale;
        if (int(in.params.w + 0.5f) & 32768) {
            // A baked flipbook card is flat: it covers its own area (as a disc of the same area),
            // not the whole sphere round it (a tall smoke card counted three times what it draws).
            const float w = glm::length(in.rotation[0]) * (b.max.x - b.min.x), h = glm::length(in.rotation[1]) * (b.max.y - b.min.y);
            radius = std::sqrt(std::max(w * h, 0.0f) / 3.14159265f);
        }
        const glm::vec3 centre = in.position + in.rotation * (0.5f * (b.min + b.max));
        where.push_back(i);
        costs.push_back({screenCoverage(radius, glm::length(centre - viewPos), tanHalfFovY, aspect), in.params.x});
    }
    EffectBudgetStats st;
    const std::vector<char> drop = chooseDrops(costs, screens, st);
    if (st.dropped == 0)
        return st;
    std::vector<char> gone(instances.size(), 0);
    for (size_t k = 0; k < where.size(); ++k)
        gone[where[k]] = drop[k];
    size_t w = 0;
    for (size_t i = 0; i < instances.size(); ++i)
        if (!gone[i])
            instances[w++] = instances[i];
    instances.resize(w);
    return st;
}

} // namespace sandbox::fx
