#include "SearchMap.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::ai {

namespace {

float pointToSegment(glm::vec2 p, glm::vec2 a, glm::vec2 b, float& t)
{
    const glm::vec2 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    t = l2 > 1e-6f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(a + ab * t - p);
}

} // namespace

std::vector<glm::vec2> SearchMap::fanDirections(glm::vec2 dir, float halfAngle, int rays)
{
    std::vector<glm::vec2> out;
    const float base = std::atan2(dir.y, dir.x);
    for (int i = 0; i < rays; ++i) {
        const float t = rays > 1 ? float(i) / float(rays - 1) : 0.5f;
        const float a = base - halfAngle + 2.0f * halfAngle * t;
        out.push_back({std::cos(a), std::sin(a)});
    }
    return out;
}

void SearchMap::start(glm::vec2 at, glm::vec2 velocity, float time, const std::function<bool(glm::vec2)>& blocked)
{
    const int n = m_settings.size;
    const float half = float(n) * m_settings.cell * 0.5f;
    m_active = true;
    m_start = m_lastTick = time;
    m_lastKnown = at;
    m_origin = at - glm::vec2(half);
    m_p.assign(size_t(n * n), 0.0f);
    m_scratch.assign(size_t(n * n), 0.0f);
    m_blocked.assign(size_t(n * n), 0);
    m_seen.assign(size_t(n * n), 0);
    m_claims.clear();
    for (int i = 0; i < n * n; ++i)
        m_blocked[size_t(i)] = blocked && blocked(centreOf(i)) ? 1 : 0;
    // The start: a blob round the sighting, drawn out the way they were going.
    const glm::vec2 ahead = at + velocity * m_settings.headStart;
    const float sigma = m_settings.seedSpread;
    for (int i = 0; i < n * n; ++i) {
        if (m_blocked[size_t(i)])
            continue;
        float t;
        const float d = pointToSegment(centreOf(i), at, ahead, t);
        if (d < sigma * 3.0f)
            m_p[size_t(i)] = std::exp(-0.5f * (d * d) / (sigma * sigma));
    }
    normalise();
}

void SearchMap::stop()
{
    m_active = false;
    m_claims.clear();
}

int SearchMap::index(glm::vec2 p) const
{
    const glm::vec2 g = (p - m_origin) / m_settings.cell;
    const int x = int(std::floor(g.x)), y = int(std::floor(g.y));
    if (x < 0 || y < 0 || x >= m_settings.size || y >= m_settings.size)
        return -1;
    return y * m_settings.size + x;
}

glm::vec2 SearchMap::centreOf(int i) const
{
    const int x = i % m_settings.size, y = i / m_settings.size;
    return m_origin + (glm::vec2(float(x), float(y)) + 0.5f) * m_settings.cell;
}

void SearchMap::normalise()
{
    double sum = 0.0;
    for (float v : m_p)
        sum += v;
    if (sum <= 1e-12)
        return; // looked everywhere they could be: nothing to scale
    const float k = float(1.0 / sum);
    for (float& v : m_p)
        v *= k;
}

float SearchMap::reach(float time) const
{
    return m_settings.seedSpread * 2.0f + std::max(0.0f, time - m_start) * m_settings.speed;
}

void SearchMap::step(float time)
{
    if (!m_active)
        return;
    // One tick = the time it takes to cross a cell at the suspect's pace.
    const float tick = m_settings.cell / m_settings.speed;
    const int n = m_settings.size;
    const float r = reach(time);
    int ticks = 0;
    while (time - m_lastTick >= tick && ticks < 4) {
        m_lastTick += tick;
        ++ticks;
        // Each open cell keeps half and shares half with its open neighbours:
        // the front spreads one cell per tick, never through a wall.
        std::fill(m_scratch.begin(), m_scratch.end(), 0.0f);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int i = y * n + x;
                const float v = m_p[size_t(i)];
                if (v <= 0.0f || m_blocked[size_t(i)])
                    continue;
                int open[4];
                int k = 0;
                if (x > 0 && !m_blocked[size_t(i - 1)])
                    open[k++] = i - 1;
                if (x < n - 1 && !m_blocked[size_t(i + 1)])
                    open[k++] = i + 1;
                if (y > 0 && !m_blocked[size_t(i - n)])
                    open[k++] = i - n;
                if (y < n - 1 && !m_blocked[size_t(i + n)])
                    open[k++] = i + n;
                if (k == 0) {
                    m_scratch[size_t(i)] += v;
                    continue;
                }
                m_scratch[size_t(i)] += v * 0.5f;
                for (int j = 0; j < k; ++j)
                    m_scratch[size_t(open[j])] += v * 0.5f / float(k);
            }
        // Nobody gets further than they could have run.
        for (int i = 0; i < n * n; ++i)
            if (glm::length(centreOf(i) - m_lastKnown) > r + m_settings.cell)
                m_scratch[size_t(i)] = 0.0f;
        m_p.swap(m_scratch);
        // Somewhere looked at a while ago can have someone in it again: the
        // spread fills it back in, which is the point (sweeps have to be kept up).
        normalise();
    }
}

void SearchMap::observe(const VisionFan& fan)
{
    if (!m_active || fan.reach.empty())
        return;
    const int rays = int(fan.reach.size());
    const float base = std::atan2(fan.dir.y, fan.dir.x);
    const float step = rays > 1 ? 2.0f * fan.halfAngle / float(rays - 1) : 0.0f;
    const float range = fan.range;
    // Every cell centre inside the fan's bounding box: in the cone, and nearer
    // than the ray on its bearing (interpolated between the two either side).
    const int n = m_settings.size;
    const glm::vec2 lo = (fan.eye - glm::vec2(range) - m_origin) / m_settings.cell;
    const glm::vec2 hi = (fan.eye + glm::vec2(range) - m_origin) / m_settings.cell;
    const int x0 = std::max(0, int(lo.x)), y0 = std::max(0, int(lo.y));
    const int x1 = std::min(n - 1, int(hi.x)), y1 = std::min(n - 1, int(hi.y));
    bool changed = false;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const int i = y * n + x;
            if (m_p[size_t(i)] <= 0.0f && m_seen[size_t(i)])
                continue;
            const glm::vec2 d = centreOf(i) - fan.eye;
            const float dist = glm::length(d);
            if (dist > range)
                continue;
            float a = std::atan2(d.y, d.x) - base;
            while (a > 3.14159265f)
                a -= 6.2831853f;
            while (a < -3.14159265f)
                a += 6.2831853f;
            if (std::abs(a) > fan.halfAngle && dist > m_settings.cell)
                continue;
            float limit = fan.reach[0];
            if (rays > 1) {
                const float u = std::clamp((a + fan.halfAngle) / step, 0.0f, float(rays - 1));
                const int k = std::min(int(u), rays - 2);
                // The nearer of the two rays either side: the edge of a doorway doesn't see round the wall.
                limit = std::min(fan.reach[size_t(k)], fan.reach[size_t(k + 1)]);
            }
            if (dist > limit + m_settings.cell * 0.5f)
                continue;
            m_p[size_t(i)] = 0.0f;
            m_seen[size_t(i)] = 1;
            changed = true;
        }
    if (changed)
        normalise();
}

bool SearchMap::pick(uint32_t id, glm::vec2 from, glm::vec2& out)
{
    if (!m_active)
        return false;
    const int n = m_settings.size;
    float best = 0.0f;
    int bestI = -1;
    for (int y = 1; y < n - 1; ++y)
        for (int x = 1; x < n - 1; ++x) {
            const int i = y * n + x;
            if (m_blocked[size_t(i)])
                continue;
            // A cell and its neighbours: go where there's a lot to look at, not one lonely cell.
            const float p = m_p[size_t(i)] * 2.0f + m_p[size_t(i - 1)] + m_p[size_t(i + 1)] + m_p[size_t(i - n)] + m_p[size_t(i + n)];
            if (p <= 1e-6f)
                continue;
            const glm::vec2 c = centreOf(i);
            bool claimed = false;
            for (const auto& [other, at] : m_claims)
                if (other != id && glm::length(at - c) < m_settings.claimRadius)
                    claimed = true;
            if (claimed)
                continue;
            const float score = p / (1.0f + glm::length(c - from) / 45.0f);
            if (score > best) {
                best = score;
                bestI = i;
            }
        }
    if (bestI < 0)
        return false;
    out = centreOf(bestI);
    m_claims[id] = out;
    return true;
}

void SearchMap::release(uint32_t id)
{
    m_claims.erase(id);
}

glm::vec2 SearchMap::likelyDirection(glm::vec2 at, float radius) const
{
    glm::vec2 sum{0.0f};
    if (!m_active)
        return sum;
    const int n = m_settings.size;
    const int cells = int(std::ceil(radius / m_settings.cell));
    const int c = index(at);
    if (c < 0)
        return sum;
    const int cx = c % n, cy = c / n;
    for (int y = std::max(0, cy - cells); y <= std::min(n - 1, cy + cells); ++y)
        for (int x = std::max(0, cx - cells); x <= std::min(n - 1, cx + cells); ++x) {
            const int i = y * n + x;
            const glm::vec2 d = centreOf(i) - at;
            const float l = glm::length(d);
            if (l > 0.5f && l <= radius)
                sum += d / l * m_p[size_t(i)];
        }
    const float l = glm::length(sum);
    return l > 1e-9f ? sum / l : glm::vec2(0.0f);
}

float SearchMap::probabilityAt(glm::vec2 p) const
{
    const int i = m_active ? index(p) : -1;
    return i < 0 ? 0.0f : m_p[size_t(i)];
}

float SearchMap::clearedShare() const
{
    if (!m_active)
        return 0.0f;
    const float r = reach(m_lastTick);
    int reachable = 0, seen = 0;
    for (int i = 0; i < m_settings.size * m_settings.size; ++i) {
        if (m_blocked[size_t(i)] || glm::length(centreOf(i) - m_lastKnown) > r)
            continue;
        ++reachable;
        seen += m_seen[size_t(i)];
    }
    return reachable ? float(seen) / float(reachable) : 0.0f;
}

} // namespace sandbox::ai
