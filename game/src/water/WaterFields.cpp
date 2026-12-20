#include "water/WaterFields.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::water {

uint8_t encodeBedDepth(float depth)
{
    float v;
    if (depth >= 0.0f)
        v = 0.25f + 0.75f * std::sqrt(std::min(depth, 48.0f) / 48.0f);
    else
        v = 0.25f * (1.0f - std::min(-depth, 3.0f) / 3.0f);
    return uint8_t(std::clamp(int(std::lround(v * 255.0f)), 0, 255));
}

float decodeBedDepth(float v)
{
    if (v >= 0.25f) {
        const float s = (v - 0.25f) / 0.75f;
        return 48.0f * s * s;
    }
    return -(1.0f - v / 0.25f) * 3.0f;
}

// ---------------------------------------------------------------- the bed

bool WaterBedMap::update(glm::vec2 focus, const Sampler& sample)
{
    const float half = kCells * kCell * 0.5f;
    if (m_valid) {
        const glm::vec2 mid = m_origin + glm::vec2(half);
        if (std::abs(focus.x - mid.x) < 256.0f && std::abs(focus.y - mid.y) < 256.0f)
            return false;
    }
    // Snapped to the cell, so the coded bed under a place never shifts as the map moves.
    m_origin = glm::floor((focus - glm::vec2(half)) / kCell) * kCell;
    std::vector<float> depth(size_t(kCells) * kCells);
    m_bytes.assign(size_t(kCells) * kCells * 2, 0);
    for (int z = 0; z < kCells; ++z)
        for (int x = 0; x < kCells; ++x) {
            // Cell centres line up with the shader's bilinear taps (texel centres).
            const Sample s = sample(m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell);
            const size_t i = size_t(z) * kCells + size_t(x);
            depth[i] = s.depth;
            m_bytes[i * 2] = encodeBedDepth(s.depth);
            m_bytes[i * 2 + 1] = uint8_t(std::clamp(int(s.rock * 255.0f + 0.5f), 0, 255));
        }
    // Water standing against a wall or a steep bank (a sea wall, a pier's footing, a
    // rocky point): hard edges the waves slap against. Deep water right beside dry land.
    for (int z = 1; z + 1 < kCells; ++z)
        for (int x = 1; x + 1 < kCells; ++x) {
            const size_t i = size_t(z) * kCells + size_t(x);
            if (depth[i] < 0.6f)
                continue;
            const float lowest = std::min({depth[i - 1], depth[i + 1], depth[i - kCells], depth[i + kCells]});
            if (lowest < -0.4f) {
                const float wall = std::clamp((depth[i] - 0.6f) / 2.5f, 0.0f, 1.0f);
                m_bytes[i * 2 + 1] = std::max(m_bytes[i * 2 + 1], uint8_t(wall * 255.0f));
            }
        }
    m_valid = true;
    return true;
}

float WaterBedMap::depthAt(glm::vec2 xz) const
{
    if (!m_valid)
        return 1000.0f;
    const glm::vec2 g = (xz - m_origin) / kCell - 0.5f;
    if (g.x < 0.0f || g.y < 0.0f || g.x > float(kCells - 1) || g.y > float(kCells - 1))
        return 1000.0f;
    const int x = std::min(int(g.x), kCells - 2), z = std::min(int(g.y), kCells - 2);
    const float fx = g.x - float(x), fz = g.y - float(z);
    auto at = [&](int cx, int cz) { return float(m_bytes[(size_t(cz) * kCells + size_t(cx)) * 2]) / 255.0f; };
    const float v = (at(x, z) * (1.0f - fx) + at(x + 1, z) * fx) * (1.0f - fz) + (at(x, z + 1) * (1.0f - fx) + at(x + 1, z + 1) * fx) * fz;
    return decodeBedDepth(v);
}

void WaterBedMap::pack(std::vector<glm::uvec4>& rows) const
{
    if (!m_valid)
        return;
    const size_t start = rows.size();
    rows.resize(start + kRows);
    const uint8_t* b = m_bytes.data();
    for (int r = 0; r < kRows; ++r) {
        glm::uvec4 v;
        for (int c = 0; c < 4; ++c) {
            const uint8_t* q = b + (size_t(r) * 16 + size_t(c) * 4);
            v[c] = uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16 | uint32_t(q[3]) << 24;
        }
        rows[start + size_t(r)] = v;
    }
}

// ---------------------------------------------------------------- the ripples

void RippleField::setQuality(int quality)
{
    m_quality = std::clamp(quality, 0, 2);
    resize(m_quality == 0 ? 0 : m_quality == 1 ? 128 : 256);
}

void RippleField::resize(int n)
{
    if (n == m_n)
        return;
    m_n = n;
    const size_t cells = size_t(n) * size_t(n);
    m_h.assign(cells, 0.0f);
    m_prev.assign(cells, 0.0f);
    m_next.assign(cells, 0.0f);
    m_foam.assign(cells, 0.0f);
    m_placed = false;
}

void RippleField::scrollTo(glm::vec2 origin)
{
    const float dx = cellSize();
    const int sx = int(std::lround((origin.x - m_origin.x) / dx)), sz = int(std::lround((origin.y - m_origin.y) / dx));
    m_origin = origin;
    if (sx == 0 && sz == 0)
        return;
    if (std::abs(sx) >= m_n || std::abs(sz) >= m_n) {
        std::fill(m_h.begin(), m_h.end(), 0.0f);
        std::fill(m_prev.begin(), m_prev.end(), 0.0f);
        std::fill(m_foam.begin(), m_foam.end(), 0.0f);
        return;
    }
    // Cell (x, z) of the new sheet was (x + sx, z + sz) of the old one.
    auto shift = [&](std::vector<float>& a) {
        m_next.assign(a.size(), 0.0f);
        for (int z = 0; z < m_n; ++z) {
            const int oz = z + sz;
            if (oz < 0 || oz >= m_n)
                continue;
            for (int x = 0; x < m_n; ++x) {
                const int ox = x + sx;
                if (ox >= 0 && ox < m_n)
                    m_next[size_t(index(x, z))] = a[size_t(index(ox, oz))];
            }
        }
        a.swap(m_next);
    };
    shift(m_h);
    shift(m_prev);
    shift(m_foam);
}

void RippleField::advance()
{
    // h_tt = c^2 lap(h) - beta lap(lap(h)): the shortest ripples run fastest (surface tension),
    // so a splash sends out a train of rings, not one soft bump (omega^2 = c^2 k^2 + beta k^4).
    const float dx = cellSize();
    const float dt2 = kStep * kStep;
    const float a = kSpeed * kSpeed * dt2 / (dx * dx);
    const float b = kTension * dt2 / (dx * dx * dx * dx);
    const float keep = std::exp(-kStep / kFade);
    const float foamKeep = std::exp(-kStep / kFoamFade);
    const float settle = std::exp(-kStep / (kFade * 1.5f));
    const int n = m_n;
    // pass 1: the Laplacian (in cell units) into m_next
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int i = index(x, z);
            if (x == 0 || z == 0 || x == n - 1 || z == n - 1) {
                m_next[size_t(i)] = 0.0f;
                continue;
            }
            m_next[size_t(i)] = m_h[size_t(i - 1)] + m_h[size_t(i + 1)] + m_h[size_t(i - n)] + m_h[size_t(i + n)] - 4.0f * m_h[size_t(i)];
        }
    // pass 2: step; the new heights go into m_prev (the old one is no longer needed after this cell)
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int i = index(x, z);
            // The edges are open water: the sheet's border holds still (rings leave it quietly as they fade).
            if (x <= 1 || z <= 1 || x >= n - 2 || z >= n - 2) {
                m_prev[size_t(i)] = 0.0f;
                continue;
            }
            const float lap = m_next[size_t(i)];
            const float bih = m_next[size_t(i - 1)] + m_next[size_t(i + 1)] + m_next[size_t(i - n)] + m_next[size_t(i + n)] - 4.0f * lap;
            const float h = m_h[size_t(i)];
            const float v = (h - m_prev[size_t(i)]) * keep;
            // The dent itself fills back in from below (the sheet isn't a closed box of water).
            m_prev[size_t(i)] = (h + v + a * lap - b * bih) * settle;
        }
    m_prev.swap(m_h);
    for (float& f : m_foam)
        f *= foamKeep;
}

void RippleField::step(float dt, glm::vec2 focus, float rainRate)
{
    if (m_n == 0)
        return;
    const float dx = cellSize();
    const glm::vec2 origin = glm::floor((focus - glm::vec2(kSize * 0.5f)) / dx) * dx;
    if (!m_placed) {
        m_origin = origin;
        m_placed = true;
    } else {
        scrollTo(origin);
    }
    m_clock += std::min(dt, 0.25f);
    int steps = 0;
    while (m_clock >= kStep && steps < 4) {
        m_clock -= kStep;
        ++steps;
        // Rain: every drop a tiny dent somewhere on the sheet. A real shower is thousands
        // a square metre a second; this is the handful a 25 cm cell can show.
        if (rainRate > 0.05f) {
            const float scale = float(m_n * m_n) / (256.0f * 256.0f);
            m_rainCarry += std::min(rainRate * 9.0f, 900.0f) * scale * 60.0f * kStep;
            const float dent = 0.003f + 0.0025f * std::min(rainRate / 10.0f, 1.0f);
            while (m_rainCarry >= 1.0f) {
                m_rainCarry -= 1.0f;
                m_rng = m_rng * 1664525u + 1013904223u;
                const int x = 1 + int((m_rng >> 8) % uint32_t(m_n - 2));
                m_rng = m_rng * 1664525u + 1013904223u;
                const int z = 1 + int((m_rng >> 8) % uint32_t(m_n - 2));
                m_rng = m_rng * 1664525u + 1013904223u;
                // a drop's crater and its rebound jet: down or up, never a net filling of the sheet
                const float r = float(m_rng >> 24) / 255.0f;
                m_h[size_t(index(x, z))] += dent * (r < 0.5f ? -(0.5f + 2.0f * r) : 0.6f * (r - 0.25f));
            }
        }
        // Bobbing sources: one push a step, following their swing.
        for (size_t b = 0; b < m_bobs.size();) {
            Bob& o = m_bobs[b];
            const float w = 6.2831853f * o.hz;
            // the change in the swing over this step (a source of displacement, not a pile)
            const float now = std::sin(w * (o.age + kStep)) * std::exp(-(o.age + kStep) / o.seconds);
            const float was = std::sin(w * o.age) * std::exp(-o.age / o.seconds);
            push(o.xz, o.radius, o.depth * (now - was));
            o.age += kStep;
            if (o.age > o.seconds * 4.0f) {
                o = m_bobs.back();
                m_bobs.pop_back();
            } else {
                ++b;
            }
        }
        advance();
    }
    if (steps == 4)
        m_clock = 0.0f; // fell behind (a hitch): don't try to catch up
}

void RippleField::push(glm::vec2 xz, float radius, float depth, float foam)
{
    if (m_n == 0 || !m_placed)
        return;
    const float dx = cellSize();
    const glm::vec2 g = (xz - m_origin) / dx;
    const float rc = std::max(radius / dx, 0.75f);
    const int reach = int(std::ceil(rc * 2.0f));
    const int cx = int(std::floor(g.x)), cz = int(std::floor(g.y));
    if (cx + reach < 1 || cz + reach < 1 || cx - reach > m_n - 2 || cz - reach > m_n - 2)
        return;
    for (int z = std::max(cz - reach, 1); z <= std::min(cz + reach, m_n - 2); ++z)
        for (int x = std::max(cx - reach, 1); x <= std::min(cx + reach, m_n - 2); ++x) {
            const glm::vec2 d = (glm::vec2(float(x), float(z)) + 0.5f - g) / rc;
            const float w = std::exp(-2.0f * glm::dot(d, d));
            if (w < 0.01f)
                continue;
            const size_t i = size_t(index(x, z));
            // a displacement, not a kick: the cell's last height moves with it
            m_h[i] -= depth * w;
            m_prev[i] -= depth * w;
            if (foam > 0.0f)
                m_foam[i] = std::min(m_foam[i] + foam * w, 1.0f);
        }
}

void RippleField::stir(glm::vec2 xz, glm::vec2 velocity, float radius, float dt, float strength)
{
    const float speed = glm::length(velocity);
    if (speed < 0.05f || dt <= 0.0f)
        return;
    // A moving body piles water ahead and leaves a hollow behind: a dent behind, a lift ahead.
    const glm::vec2 dir = velocity / speed;
    const float k = std::min(speed, 3.0f) * dt * strength;
    push(xz - dir * radius * 0.6f, radius, 0.15f * k, std::min(0.25f * k * speed, 0.5f));
    push(xz + dir * radius * 0.7f, radius * 0.8f, -0.1f * k);
}

void RippleField::bob(glm::vec2 xz, float radius, float depth, float hz, float seconds)
{
    if (m_n == 0 || m_bobs.size() >= 64)
        return;
    Bob b;
    b.xz = xz;
    b.radius = radius;
    b.depth = depth;
    b.hz = hz;
    b.seconds = std::max(seconds, 0.05f);
    m_bobs.push_back(b);
}

void RippleField::bullet(glm::vec2 xz)
{
    push(xz, 0.2f, 0.08f, 0.4f);
    bob(xz, 0.2f, 0.04f, 3.5f, 0.35f); // the cavity it opens closing and rebounding
}

void RippleField::blast(glm::vec2 xz, float radius, float strength)
{
    const float s = std::clamp(strength, 0.2f, 4.0f);
    // A crater blown in the surface, a ring of white, the water falling back and
    // rebounding: a train of rings rolling out.
    const float r = std::max(radius * 0.3f, 0.5f);
    push(xz, r, 0.25f * s, 0.7f);
    push(xz, r * 2.0f, 0.0f, 0.3f);
    bob(xz, r * 0.6f, 0.12f * s, 1.6f, 0.9f);
}

float RippleField::heightAt(glm::vec2 xz) const
{
    if (m_n == 0)
        return 0.0f;
    const glm::vec2 g = (xz - m_origin) / cellSize();
    const int x = int(std::floor(g.x)), z = int(std::floor(g.y));
    if (x < 0 || z < 0 || x >= m_n || z >= m_n)
        return 0.0f;
    return m_h[size_t(index(x, z))];
}

float RippleField::foamAt(glm::vec2 xz) const
{
    if (m_n == 0)
        return 0.0f;
    const glm::vec2 g = (xz - m_origin) / cellSize();
    const int x = int(std::floor(g.x)), z = int(std::floor(g.y));
    if (x < 0 || z < 0 || x >= m_n || z >= m_n)
        return 0.0f;
    return m_foam[size_t(index(x, z))];
}

float RippleField::energy() const
{
    if (m_h.empty())
        return 0.0f;
    double s = 0.0;
    for (float h : m_h)
        s += std::abs(h);
    return float(s / double(m_h.size()));
}

void RippleField::pack(std::vector<glm::uvec4>& rows) const
{
    if (m_n == 0)
        return;
    const float dx = cellSize();
    const size_t start = rows.size();
    rows.resize(start + size_t(m_n * m_n / 4));
    auto sb = [](float v) { return uint32_t(uint8_t(int8_t(std::clamp(int(std::lround(v * 127.0f)), -127, 127)))); };
    const int n = m_n;
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int i = index(x, z);
            const float h = m_h[size_t(i)];
            const float l = x > 0 ? m_h[size_t(i - 1)] : h, r = x + 1 < n ? m_h[size_t(i + 1)] : h;
            const float d = z > 0 ? m_h[size_t(i - n)] : h, u = z + 1 < n ? m_h[size_t(i + n)] : h;
            const float sx = (r - l) / (2.0f * dx), sz = (u - d) / (2.0f * dx);
            const uint32_t foam = uint32_t(std::clamp(int(m_foam[size_t(i)] * 255.0f + 0.5f), 0, 255));
            rows[start + size_t(i / 4)][i % 4] =
                sb(h / kHeightScale) | sb(sx / kSlopeScale) << 8 | sb(sz / kSlopeScale) << 16 | foam << 24;
        }
}

FieldConstants fieldConstants(const WaterBedMap& bed, const RippleField& ripples)
{
    FieldConstants f;
    const bool hasBed = bed.valid();
    if (hasBed)
        f.bed = {bed.origin().x, bed.origin().y, 1.0f / WaterBedMap::kCell, 0.0f};
    if (ripples.cells() > 0)
        f.ripple = {ripples.origin().x, ripples.origin().y, 1.0f / ripples.cellSize(), 0.0f};
    f.fields = {hasBed ? float(WaterBedMap::kCells) : 0.0f, float(ripples.cells()), 0.0f,
                hasBed ? float(WaterBedMap::kRows) : 0.0f};
    return f;
}

} // namespace sandbox::water
