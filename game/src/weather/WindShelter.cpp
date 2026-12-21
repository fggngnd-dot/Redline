#include "weather/WindShelter.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::vec2 rotate(glm::vec2 v, float a)
{
    const float c = std::cos(a), s = std::sin(a);
    return {c * v.x - s * v.y, s * v.x + c * v.y};
}

} // namespace

void WindShelter::clear()
{
    m_h.clear();
    m_placed = false;
    m_known = 0;
    m_scan = 0;
}

int WindShelter::cellIndex(glm::vec2 p) const
{
    if (!m_placed)
        return -1;
    const int x = int(std::floor((p.x - m_origin.x) / kCell)), z = int(std::floor((p.y - m_origin.y) / kCell));
    if (x < 0 || z < 0 || x >= kN || z >= kN)
        return -1;
    return z * kN + x;
}

float WindShelter::heightAt(glm::vec2 p) const
{
    const int i = cellIndex(p);
    return i < 0 ? 0.0f : std::max(m_h[size_t(i)], 0.0f);
}

bool WindShelter::known(glm::vec2 p) const
{
    const int i = cellIndex(p);
    return i >= 0 && m_h[size_t(i)] >= 0.0f;
}

void WindShelter::place(glm::vec2 focus)
{
    m_origin = glm::floor((focus - glm::vec2(kHalf)) / kCell) * kCell;
    m_h.assign(size_t(kN) * kN, -1.0f);
    m_placed = true;
    m_known = 0;
    m_scan = 0;
    if (m_order.empty()) {
        // Nearest the middle first: what's round the player matters most.
        m_order.resize(size_t(kN) * kN);
        for (int i = 0; i < kN * kN; ++i)
            m_order[size_t(i)] = i;
        const auto d2 = [](int i) {
            const int x = i % kN - kN / 2, z = i / kN - kN / 2;
            return x * x + z * z;
        };
        std::stable_sort(m_order.begin(), m_order.end(), [&](int a, int b) { return d2(a) < d2(b); });
    }
}

void WindShelter::shift(int dx, int dz)
{
    std::vector<float> h(size_t(kN) * kN, -1.0f);
    int known = 0;
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int sx = x + dx, sz = z + dz;
            if (sx < 0 || sz < 0 || sx >= kN || sz >= kN)
                continue;
            h[size_t(z * kN + x)] = m_h[size_t(sz * kN + sx)];
            known += h[size_t(z * kN + x)] >= 0.0f;
        }
    m_h.swap(h);
    m_origin += glm::vec2(float(dx), float(dz)) * kCell;
    m_known = known;
    m_scan = 0; // look again from the middle for the new edge
}

void WindShelter::step(glm::vec2 focus, int budget)
{
    if (!obstacleAt)
        return;
    if (!m_placed) {
        place(focus);
    } else {
        const glm::vec2 c = m_origin + glm::vec2(kHalf);
        const glm::vec2 off = focus - c;
        // Re-centre in whole cells once the player is a quarter of the way to the edge.
        if (std::abs(off.x) > kHalf * 0.25f || std::abs(off.y) > kHalf * 0.25f) {
            const int dx = int(std::round(off.x / kCell)), dz = int(std::round(off.y / kCell));
            if (std::abs(dx) >= kN / 2 || std::abs(dz) >= kN / 2)
                place(focus);
            else
                shift(dx, dz);
        }
    }
    // Unknown cells, middle out; a few already-known ones each pass too, so a
    // building that streams in (or falls down) shows up.
    const int total = kN * kN;
    // Fill quickly at first; once nearly all is known, only trickle (rays cost).
    if (m_known > total * 9 / 10)
        budget = std::min(budget, 24);
    for (int n = 0; n < total && budget > 0; ++n) {
        const int i = m_order[size_t(m_scan)];
        m_scan = (m_scan + 1) % total;
        const bool unknown = m_h[size_t(i)] < 0.0f;
        if (!unknown && (m_scan % 16) != 0)
            continue;
        const glm::vec2 p = m_origin + (glm::vec2(float(i % kN), float(i / kN)) + 0.5f) * kCell;
        const float h = obstacleAt(p);
        --budget;
        if (h < 0.0f)
            continue;
        if (unknown)
            ++m_known;
        m_h[size_t(i)] = h;
    }
}

float WindShelter::speedFactor(glm::vec3 p, float aboveGround, glm::vec2 open) const
{
    const float u = glm::length(open);
    if (u < 1e-3f)
        return 1.0f;
    return glm::length(windAt(p, aboveGround, open)) / u;
}

glm::vec2 WindShelter::windAt(glm::vec3 p3, float h, glm::vec2 open) const
{
    const float u = glm::length(open);
    const glm::vec2 p(p3.x, p3.z);
    if (u < 0.05f || !known(p))
        return open;
    const glm::vec2 dir = open / u;
    h = std::max(h, 0.5f);

    // Upwind: the most sheltering thing that stands taller than here.
    // f = the share of the open wind left; back = the near wake's eddy.
    float f = 1.0f, back = 0.0f, clearRun = 240.0f;
    for (float d = kCell; d <= 240.0f; d += kCell) {
        const glm::vec2 q = p - dir * d;
        if (!known(q))
            break;
        const float H = heightAt(q);
        if (H < h + 1.0f || H < 2.0f)
            continue;
        clearRun = std::min(clearRun, d);
        const float x = d / H; // distance downwind in obstacle heights
        // Near wake (recirculation) to ~2.5 H, recovering by ~12 H.
        float here = x < 2.5f ? 0.22f : 0.22f + 0.78f * smooth(2.5f, 12.0f, x);
        // Only below its top: up near the roofline the wind is barely held.
        const float under = 1.0f - smooth(0.75f, 1.15f, h / H);
        here = glm::mix(1.0f, here, under);
        if (here < f) {
            f = here;
            back = x < 2.0f ? under * (1.0f - smooth(0.5f, 0.8f, h / H)) : 0.0f;
        }
        if (x > 15.0f)
            break;
    }

    // A street canyon: walls both sides across the wind, within ~35 m.
    const auto wallAcross = [&](glm::vec2 along, float& dist) {
        const glm::vec2 side(-along.y, along.x);
        float best = 0.0f;
        float l = 0.0f, r = 0.0f, dl = 99.0f, dr = 99.0f;
        for (float s = 4.0f; s <= 36.0f; s += 4.0f) {
            const float hl = heightAt(p + side * s), hr = heightAt(p - side * s);
            if (hl > h + 5.0f && dl > 98.0f)
                dl = s, l = hl;
            if (hr > h + 5.0f && dr > 98.0f)
                dr = s, r = hr;
        }
        if (dl < 98.0f && dr < 98.0f) {
            best = std::min(l, r);
            dist = dl + dr;
        }
        return best; // 0: not a canyon this way
    };
    // Is the street open along `along` for a good way upwind (no wall across it)?
    const auto runOpen = [&](glm::vec2 along) {
        for (float d = kCell; d <= 60.0f; d += kCell)
            if (heightAt(p - along * d) > h + 3.0f)
                return false;
        return true;
    };

    float width = 0.0f;
    const float walls = wallAcross(dir, width);
    if (walls > 0.0f && clearRun > 60.0f) {
        // Lined up with the wind: channelled, more as the walls get taller than the street is wide.
        const float aspect = walls / std::max(width, 6.0f);
        return open * (1.0f + 0.2f * smooth(0.3f, 1.2f, aspect));
    }
    if (f < 0.9f) {
        // Blocked upwind. In a street running at an angle to the wind, the wind
        // at the bottom turns to run along it (the canyon's helical flow).
        // Find the street's axis: the heading with walls both sides that stays open
        // a good way both ways, the one nearest the wind's.
        float bestCos = -1.0f;
        glm::vec2 street(0.0f);
        for (int k = 0; k < 24; ++k) {
            const glm::vec2 along = rotate(dir, 0.2618f * float(k)); // every 15 deg
            const float c = glm::dot(along, dir);
            if (c < 0.1f || c <= bestCos)
                continue;
            float w2 = 0.0f;
            if (wallAcross(along, w2) > 0.0f && runOpen(along) && runOpen(-along))
                bestCos = c, street = along;
        }
        if (bestCos > 0.0f)
            return street * u * std::max(f, 0.75f * bestCos + 0.1f);
        // A skimming-flow street or the near wake: the eddy blows back toward the wall.
        if (back > 0.0f)
            return glm::mix(open * f, -open * 0.25f, back);
        return open * f;
    }
    return open * f;
}

} // namespace sandbox::weather
