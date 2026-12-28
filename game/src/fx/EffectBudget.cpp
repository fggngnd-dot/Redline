#include "fx/EffectBudget.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::fx {

namespace {
float g_detail = 1.0f;
} // namespace

float effectDetail() { return g_detail; }
void setEffectDetail(float detail) { g_detail = std::clamp(detail, 0.2f, 1.0f); }

void steerEffectDetail(float coverage, float screens)
{
    // Over budget: less next frame, at once in proportion; with room to spare, back slowly.
    if (coverage > screens * 0.85f)
        setEffectDetail(g_detail * std::clamp(screens * 0.8f / std::max(coverage, 1e-3f), 0.6f, 0.97f));
    else if (coverage < screens * 0.6f)
        setEffectDetail(g_detail * 1.02f);
}

float effectKeep(float pick, float dist)
{
    const float keep = std::clamp(g_detail * std::min(1.0f, 30.0f / std::max(dist, 1.0f)), 0.0f, 1.0f);
    return std::clamp((keep - pick) * 6.0f + 0.5f, 0.0f, 1.0f);
}

bool isSmokePuff(const redline::MeshInstance& in)
{
    // A soft smoke puff (fx/SmokeColumn: smoke flipbook flags, params.y < 0); not fire (its x is not an opacity).
    const int flags = int(in.params.w + 0.5f);
    return (flags & 32) && (flags & 256) && (flags & 32768) && !(flags & 512) && in.params.y < 0.0f;
}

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
        // What it adds to the picture: how much it shows, less the farther it is.
        const float wx = x.opacity / (1.0f + x.distance / 25.0f), wy = y.opacity / (1.0f + y.distance / 25.0f);
        if (wx != wy)
            return wx < wy;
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
                                float aspect, float screens, const glm::vec3& viewDir)
{
    // The view as a cone round its corners: sin and cos of its half-angle.
    const float tanCorner = std::max(tanHalfFovY, 1e-3f) * std::sqrt(1.0f + aspect * aspect);
    const float cosCone = 1.0f / std::sqrt(1.0f + tanCorner * tanCorner), sinCone = tanCorner * cosCone;
    const bool cull = glm::dot(viewDir, viewDir) > 0.5f;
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
        const glm::vec3 rel = centre - viewPos;
        const float dist = glm::length(rel);
        float cover = screenCoverage(radius, dist, tanHalfFovY, aspect);
        if (cull && dist > radius) {
            // Outside the cone by more than its radius: not drawn, so free (the renderer culls it).
            const float along = glm::dot(rel, viewDir), off = std::sqrt(std::max(dist * dist - along * along, 0.0f));
            if (off * cosCone - along * sinCone > radius)
                cover = 0.0f;
        }
        costs.push_back({cover, in.params.x, dist});
    }
    EffectBudgetStats st;
    {
        // Smoke puffs first: over budget, a cloud is thinned out evenly (every so many of its puffs left
        // out) and the ones left are made thicker to make up for them, so it stays a cloud. Leaving out
        // the faintest whole, a blast's cloud 20 m off (four to five screens of puffs on the PC) lost 170
        // of its 180 puffs and was gone by 2 s, though nothing else was near.
        float total = 0.0f, puffCover = 0.0f;
        for (size_t k = 0; k < costs.size(); ++k) {
            total += costs[k].cover;
            if (isSmokePuff(instances[where[k]]))
                puffCover += costs[k].cover;
        }
        if (total > screens && puffCover > 0.0f) {
            const float keep = std::clamp(1.0f - (total - screens * 0.92f) / puffCover, 0.3f, 1.0f);
            if (keep < 0.999f) {
                std::vector<size_t> keptWhere;
                std::vector<EffectCost> keptCosts;
                std::vector<char> gone(instances.size(), 0);
                for (size_t k = 0; k < costs.size(); ++k) {
                    redline::MeshInstance& in = instances[where[k]];
                    if (isSmokePuff(in)) {
                        // (Evenly through each cloud: its puffs come one after another, so a fixed scatter by
                        // order keeps every part of it.)
                        const float pick = std::fmod(float(k) * 0.618034f + 0.31f, 1.0f);
                        if (pick >= keep) {
                            gone[where[k]] = 1;
                            ++st.thinned;
                            continue;
                        }
                        in.params.x = std::min(in.params.x / std::max(keep, 0.45f), 1.3f);
                    }
                    keptWhere.push_back(where[k]);
                    keptCosts.push_back(costs[k]);
                }
                size_t w = 0;
                std::vector<size_t> remap(instances.size(), 0);
                for (size_t i = 0; i < instances.size(); ++i)
                    if (!gone[i]) {
                        remap[i] = w;
                        instances[w++] = instances[i];
                    }
                instances.resize(w);
                for (size_t& i : keptWhere)
                    i = remap[i];
                where.swap(keptWhere);
                costs.swap(keptCosts);
            }
        }
    }
    const size_t thinned = st.thinned;
    const std::vector<char> drop = chooseDrops(costs, screens, st);
    st.thinned = thinned;
    st.puffs += thinned;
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
