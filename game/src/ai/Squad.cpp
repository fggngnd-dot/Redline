#include "Squad.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::ai {

const char* toString(Role r)
{
    switch (r) {
    case Role::Assault: return "assault";
    case Role::Suppress: return "suppress";
    case Role::Flank: return "flank";
    case Role::Overwatch: return "overwatch";
    case Role::Bound: return "bound";
    }
    return "?";
}

float angleBetween(glm::vec2 a, glm::vec2 b)
{
    const float la = glm::length(a), lb = glm::length(b);
    if (la < 1e-4f || lb < 1e-4f)
        return 0.0f;
    const float c = std::clamp(glm::dot(a, b) / (la * lb), -1.0f, 1.0f);
    return std::acos(c) * 57.29578f;
}

namespace {

glm::vec2 rotate(glm::vec2 v, float degrees)
{
    const float r = degrees / 57.29578f;
    const float c = std::cos(r), s = std::sin(r);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

// Which side of the combat vector a point is on, seen from the threat (+1 / -1).
int sideOf(glm::vec2 vector, glm::vec2 fromThreat)
{
    const float cross = vector.x * fromThreat.y - vector.y * fromThreat.x;
    return cross >= 0.0f ? 1 : -1;
}

} // namespace

bool SquadCoordinator::update(std::vector<SquadMember>& members, glm::vec2 threat, bool seen, float time)
{
    if (members.empty()) {
        m_engagedSince = -1.0f;
        m_flanker = 0;
        m_flankDir = {};
        return false;
    }
    if (time - m_last < m_settings.rethink) {
        // Between passes: keep the roles they had.
        return false;
    }
    m_last = time;
    if (m_engagedSince < 0.0f)
        m_engagedSince = time;

    // The combat vector: where the squad is, seen from the threat.
    glm::vec2 sum{0.0f};
    for (const SquadMember& m : members) {
        const glm::vec2 d = m.at - threat;
        const float l = glm::length(d);
        if (l > 0.5f)
            sum += d / l;
    }
    // Leave the flanker out once it's on its way, or the vector swings after it.
    if (m_flanker) {
        for (const SquadMember& m : members)
            if (m.id == m_flanker && members.size() > 1) {
                const glm::vec2 d = m.at - threat;
                const float l = glm::length(d);
                if (l > 0.5f)
                    sum -= d / l;
            }
    }
    if (glm::length(sum) > 1e-3f)
        m_vector = glm::normalize(sum);
    else if (glm::length(m_vector) < 1e-3f)
        m_vector = {1.0f, 0.0f};

    for (SquadMember& m : members)
        m.role = Role::Assault;

    // --- Flank: at most one (two in a big squad), only once the fight has settled.
    SquadMember* flanker = nullptr;
    for (SquadMember& m : members)
        if (m.id == m_flanker)
            flanker = &m;
    if (m_flanker && !flanker) {
        // Our flanker's gone (down, cuffing, out of the fight).
        m_events.push_back({SquadEvent::Kind::FlankCalledOff, m_flanker, m_flankSide});
        ++m_stats.flanksCalledOff;
        m_flanker = 0;
        m_flankCooldownUntil = time + m_settings.flankCooldown;
    }
    if (flanker) {
        const float angle = angleBetween(flanker->at - threat, m_vector);
        if (flanker->inCover)
            m_stats.bestFlankAngle = std::max(m_stats.bestFlankAngle, angle);
        if (flanker->inCover && angle >= m_settings.flankAngle) {
            // Round the side and settled in: now it fights like the rest, from its new angle.
            m_events.push_back({SquadEvent::Kind::FlankMade, flanker->id, m_flankSide});
            ++m_stats.flanksMade;
            m_flanker = 0;
            m_flankCooldownUntil = time + m_settings.flankCooldown;
            flanker = nullptr;
        } else if (time - m_flankStarted > m_settings.flankTimeout || flanker->hurt > 0.4f) {
            m_events.push_back({SquadEvent::Kind::FlankCalledOff, flanker->id, m_flankSide});
            ++m_stats.flanksCalledOff;
            m_flanker = 0;
            m_flankCooldownUntil = time + m_settings.flankCooldown;
            flanker = nullptr;
        } else {
            flanker->role = Role::Flank;
        }
    }
    const int flankCap = std::min(2, int(members.size()) / std::max(1, m_settings.flankersPer));
    if (!flanker && flankCap > 0 && time >= m_flankCooldownUntil && time - m_engagedSince >= m_settings.engagedBeforeFlank) {
        // Who goes: someone settled in cover and unhurt, already furthest out to a side
        // (the shortest way round), and not the only one with a shot.
        float best = -1.0f;
        for (SquadMember& m : members) {
            if (!m.inCover || m.hurt > 0.25f)
                continue;
            const float off = angleBetween(m.at - threat, m_vector);
            const float score = off + (m.hasLineOfFire ? 0.0f : 10.0f);
            if (score > best) {
                best = score;
                flanker = &m;
            }
        }
        if (flanker) {
            m_flanker = flanker->id;
            m_flankStarted = time;
            m_flankSide = sideOf(m_vector, flanker->at - threat);
            flanker->role = Role::Flank;
            m_events.push_back({SquadEvent::Kind::FlankStarted, flanker->id, m_flankSide});
            ++m_stats.flanksStarted;
        }
    }
    if (m_flanker)
        m_flankDir = glm::normalize(rotate(m_vector, float(m_flankSide) * (m_settings.flankAngle + 25.0f)));
    else
        m_flankDir = {};

    // --- Suppress: while someone is going round, or while the threat is ducked
    // down out of sight, the ones with the best shot keep its head down.
    const bool needSuppression = m_flanker != 0 || !seen;
    if (needSuppression) {
        std::vector<SquadMember*> pick;
        for (SquadMember& m : members)
            if (m.role == Role::Assault && m.inCover && m.hurt < 0.6f)
                pick.push_back(&m);
        std::sort(pick.begin(), pick.end(), [&](const SquadMember* a, const SquadMember* b) {
            if (a->hasLineOfFire != b->hasLineOfFire)
                return a->hasLineOfFire;
            return glm::length(a->at - threat) < glm::length(b->at - threat);
        });
        const int n = std::min<int>(m_settings.maxSuppressors, int(pick.size()));
        for (int i = 0; i < n; ++i) {
            if (pick[size_t(i)]->role != Role::Suppress)
                m_events.push_back({SquadEvent::Kind::Suppressing, pick[size_t(i)]->id, 0});
            pick[size_t(i)]->role = Role::Suppress;
        }
    }

    // --- Army: bounding overwatch. Half moves up while the other half covers;
    // when the moving half is all back in cover (or it's taken too long), swap.
    if (m_bounding && members.size() >= 2) {
        bool halfSettled = true;
        for (const SquadMember& m : members)
            if (int(m.id & 1u) == m_half && !m.inCover)
                halfSettled = false;
        if ((halfSettled && time - m_halfSince > 4.0f) || time - m_halfSince > 14.0f) {
            m_half ^= 1;
            m_halfSince = time;
            ++m_stats.bounds;
            m_events.push_back({SquadEvent::Kind::Bounding, 0, m_half});
        }
        for (SquadMember& m : members) {
            if (m.role != Role::Assault)
                continue;
            m.role = int(m.id & 1u) == m_half ? Role::Bound : Role::Overwatch;
        }
    }
    return true;
}

} // namespace sandbox::ai
