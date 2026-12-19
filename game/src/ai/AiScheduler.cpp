#include "AiScheduler.h"

#include <glm/geometric.hpp>

namespace sandbox::ai {

const char* toString(Tier t)
{
    switch (t) {
    case Tier::Hero: return "hero";
    case Tier::Near: return "near";
    case Tier::Far: return "far";
    case Tier::Virtual: return "virtual";
    default: return "?";
    }
}

void AiScheduler::beginStep(uint64_t step)
{
    m_last = m_stats;
    m_stats = {};
    m_step = step;
    m_urgentQueryUsed = m_urgentRaysUsed = false;
}

Tier AiScheduler::tierOf(const glm::vec3& position, const glm::vec3& viewer, bool engaged, bool onScreen) const
{
    if (engaged)
        return Tier::Hero;
    const glm::vec3 d = position - viewer;
    const float d2 = glm::dot(d, d);
    if (d2 < settings.heroRange * settings.heroRange)
        return Tier::Hero;
    if (d2 < settings.nearRange * settings.nearRange)
        return onScreen ? Tier::Near : Tier::Far;
    if (d2 < settings.farRange * settings.farRange)
        return Tier::Far;
    return Tier::Virtual;
}

bool AiScheduler::due(uint32_t agentId, Tier tier)
{
    const size_t t = size_t(tier);
    ++m_stats.agents[t];
    const uint64_t period = settings.period[t] ? settings.period[t] : 1u;
    // Spread a tier's agents over its period by id (a multiplicative hash, so
    // ids handed out in order don't all land in step with each other).
    const uint64_t offset = (uint64_t(agentId) * 2654435761u) >> 7;
    const bool now = (m_step + offset) % period == 0;
    if (now)
        ++m_stats.thought[t];
    return now;
}

bool AiScheduler::takeQuery(bool urgent)
{
    if (m_stats.queries < settings.queriesPerStep) {
        ++m_stats.queries;
        return true;
    }
    if (urgent && !m_urgentQueryUsed) {
        m_urgentQueryUsed = true;
        ++m_stats.queries;
        return true;
    }
    ++m_stats.queriesDeferred;
    return false;
}

bool AiScheduler::takeRays(int count, bool urgent)
{
    if (m_stats.rays + count <= settings.raysPerStep) {
        m_stats.rays += count;
        return true;
    }
    if (urgent && !m_urgentRaysUsed) {
        m_urgentRaysUsed = true;
        m_stats.rays += count;
        return true;
    }
    m_stats.raysDeferred += count;
    return false;
}

} // namespace sandbox::ai
