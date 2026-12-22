#include "Terrain.h"

#include <glm/geometric.hpp>

namespace farwake {

namespace {
uint64_t cellKey(int64_t x, int64_t y, int64_t z) { return hashOf(17, x, y, z); }
} // namespace

void Edits::add(const Edit& e)
{
    const int id = int(m_all.size());
    m_all.push_back(e);
    const double r = e.radius * 2.2;
    const glm::dvec3 lo = glm::floor((e.at - r) / kCell), hi = glm::floor((e.at + r) / kCell);
    for (double x = lo.x; x <= hi.x; ++x)
        for (double y = lo.y; y <= hi.y; ++y)
            for (double z = lo.z; z <= hi.z; ++z)
                m_cells[cellKey(int64_t(x), int64_t(y), int64_t(z))].push_back(id);
}

float Edits::apply(const glm::dvec3& p, float h) const
{
    if (m_all.empty())
        return h;
    const glm::dvec3 c = glm::floor(p / kCell);
    const auto it = m_cells.find(cellKey(int64_t(c.x), int64_t(c.y), int64_t(c.z)));
    if (it == m_cells.end())
        return h;
    for (const int id : it->second) {
        const Edit& e = m_all[size_t(id)];
        // Across the ground only: the point's height must not change which hole it is in.
        const glm::dvec3 up = glm::normalize(e.at), d = p - e.at;
        const float t = float(glm::length(d - up * glm::dot(d, up))) / e.radius;
        if (e.kind == Edit::Level) {
            h = lerp(e.depth, h, smooth(1.0f, 2.0f, t));
        } else if (e.kind == Edit::Raise) {
            h += e.depth * (1.0f - smooth(0.0f, 1.0f, t));
        } else if (t < 1.6f) {
            const float bowl = t < 1.0f ? (1.0f - t * t) * (1.0f - 0.25f * t * t) : 0.0f;
            const float rim = e.kind == Edit::Crater ? 0.16f * std::exp(-std::pow((t - 1.12f) / 0.2f, 2.0f)) : 0.0f;
            h += e.depth * (rim - bowl);
        }
    }
    return h;
}

float Edits::scorch(const glm::dvec3& p) const
{
    if (m_all.empty())
        return 0;
    const glm::dvec3 c = glm::floor(p / kCell);
    const auto it = m_cells.find(cellKey(int64_t(c.x), int64_t(c.y), int64_t(c.z)));
    float s = 0;
    if (it != m_cells.end())
        for (const int id : it->second)
            if (const Edit& e = m_all[size_t(id)]; e.kind == Edit::Crater || e.kind == Edit::Dig)
                s = std::max(s, (1.0f - smooth(0.8f, 1.7f, float(glm::distance(p, e.at)) / e.radius)) * (e.kind == Edit::Dig ? 0.35f : 0.8f));
    return s;
}

Terrain::Terrain(const Planet& p) : m_p(p), m_seed(uint32_t(p.seed ^ (p.seed >> 32))) {}

float Terrain::craters(const glm::dvec3& p, double cell, uint32_t salt) const
{
    const glm::dvec3 q = p / cell, base = glm::floor(q);
    float h = 0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            for (int z = -1; z <= 1; ++z) {
                const glm::dvec3 c = base + glm::dvec3(x, y, z);
                const uint64_t k = hashOf(m_seed + salt, int64_t(c.x), int64_t(c.y), int64_t(c.z));
                if ((k & 7) > 4)
                    continue;
                const glm::dvec3 at = c + glm::dvec3(double((k >> 8) & 255), double((k >> 16) & 255), double((k >> 24) & 255)) / 255.0;
                const float r = 0.18f + 0.32f * float((k >> 32) & 255) / 255.0f;
                const float t = float(glm::distance(q, at)) / r;
                if (t < 1.5f)
                    h += r * (0.16f * std::exp(-std::pow((t - 1.0f) / 0.16f, 2.0f)) - 0.3f * (1.0f - smooth(0.55f, 1.0f, t)));
            }
    return h * float(cell);
}

float Terrain::height(const glm::dvec3& dir, const Edits* edits, float smallest) const
{
    const glm::dvec3 p = dir * m_p.radius;
    const uint32_t s = m_seed;
    // Bend the map so coasts and ridges wander.
    const glm::dvec3 w = p / 14000.0;
    const double bend = 5200.0 * m_p.warp;
    const glm::dvec3 q = p + glm::dvec3(fbm(s + 1, w, 3), fbm(s + 2, w, 3), fbm(s + 3, w, 3)) * bend;
    const float land = fbm(s + 10, q / (m_p.radius * 0.62), 4);
    float h = m_p.lift + m_p.continent * (land * 1.1f + 0.35f * land * std::abs(land));
    const float range = smooth(-0.12f, 0.45f, fbm(s + 20, q / 16000.0, 3) + land * 0.35f);
    if (range > 0.001f)
        h += m_p.mountain * range * std::pow(ridged(s + 30, q / double(m_p.mountainScale), smallest > 60 ? 4 : 7), 1.25f);
    const float rolling = 0.35f + 0.65f * smooth(-0.3f, 0.4f, fbm(s + 40, p / 5200.0, 2));
    h += m_p.hill * rolling * fbm(s + 50, p / 1100.0, smallest > 60 ? 2 : 4);
    if (m_p.canyon > 0) {
        const float n = std::abs(fbm(s + 60, q / 7000.0, 4));
        h -= m_p.canyon * (1.0f - smooth(0.02f, 0.13f, n)) * smooth(-60.0f, 160.0f, h);
    }
    if (m_p.crater > 0)
        h += m_p.crater * (craters(p, 9000, 1) * 0.5f + craters(p, 2300, 2) + (smallest < 40 ? craters(p, 480, 3) : 0.0f));
    if (m_p.terrace > 0) {
        const float stepH = 46.0f, k = std::floor(h / stepH), f = h / stepH - k;
        h = lerp(h, (k + smooth(0.35f, 0.75f, f)) * stepH, m_p.terrace * smooth(-0.2f, 0.25f, fbm(s + 70, p / 9000.0, 2)));
    }
    if (m_p.dune > 0 && smallest < 60) {
        const float n = std::abs(noise3(s + 80, p.x / 260.0 + fbm(s + 81, p / 900.0, 2), p.y / 260.0, p.z / 420.0));
        h += m_p.dune * (1.0f - smooth(0.0f, 0.55f, n)) * (1.0f - range);
    }
    if (smallest < 25)
        h += (4.5f + 9.0f * range) * fbm(s + 90, p / 95.0, 3);
    if (smallest < 4)
        h += 0.55f * fbm(s + 95, p / 11.0, 2);
    if (edits)
        h = edits->apply(p, h);
    return h;
}

glm::dvec3 Terrain::normal(const glm::dvec3& dir, const Edits* edits, double step) const
{
    const glm::dmat3 a = axesFor(dir, glm::dvec3(0.3, 0.2, 0.9));
    const double e = step / m_p.radius;
    auto at = [&](const glm::dvec3& d) { return double(height(glm::normalize(d), edits)); };
    const double dx = at(dir + a[0] * e) - at(dir - a[0] * e), dz = at(dir + a[2] * e) - at(dir - a[2] * e);
    return glm::normalize(dir * (2.0 * step) - a[0] * dx - a[2] * dz);
}

glm::vec2 Terrain::climate(const glm::dvec3& dir) const
{
    const glm::dvec3 p = dir * m_p.radius;
    const float wet = clamp01(0.5f + 0.75f * fbm(m_seed + 110, p / 4200.0, 3));
    const float warm = clamp01(1.0f - std::abs(float(dir.y)) * 1.05f + 0.12f * fbm(m_seed + 111, p / 9000.0, 2));
    return {wet, warm};
}

GroundLook Terrain::look(const glm::dvec3& dir, float h, float slope, const Edits* edits) const
{
    const glm::dvec3 p = dir * m_p.radius;
    const glm::vec2 cl = climate(dir);
    const float patch = fbm(m_seed + 120, p / 340.0, 3), fine = fbm(m_seed + 121, p / 26.0, 2);
    GroundLook g;
    g.color = glm::mix(m_p.soil2, m_p.soil, smooth(m_p.life > 0.4f ? 0.12f : 0.28f, m_p.life > 0.4f ? 0.4f : 0.6f, cl.x + patch * 0.22f));
    g.color *= 0.92f + 0.13f * patch + 0.08f * fine;
    // High ground: bare or snowy.
    const float tall = m_p.mountain * 0.62f + m_p.continent * 0.5f;
    const float peak = smooth(tall * 0.75f, tall * 1.05f, h + patch * 90.0f);
    g.color = glm::mix(g.color, m_p.high * (0.95f + 0.05f * fine), peak);
    // Ice at the poles of worlds that have water.
    if (m_p.sea == 1)
        g.color = glm::mix(g.color, glm::vec3(0.9f, 0.93f, 0.97f), 1.0f - smooth(0.08f, 0.2f, cl.y + patch * 0.05f));
    if (m_p.sea) {
        g.color = glm::mix(m_p.shore * (0.95f + 0.08f * fine), g.color, smooth(2.0f, 9.0f, h + patch * 3.0f));
        if (h < 0)
            g.color = glm::mix(g.color, m_p.shore * 0.45f, smooth(0.0f, -25.0f, h));
    }
    g.rocky = smooth(0.16f, 0.42f, slope + fine * 0.06f);
    const float bands = 0.88f + 0.16f * noise3(m_seed + 130, 0.5, 0.5, double(h) / 13.0 + patch * 0.8);
    g.color = glm::mix(g.color, m_p.rock * bands, g.rocky);
    if (m_p.weird > 0 && m_p.glow > 0) { // veins of light in strange ground
        const float vein = 1.0f - smooth(0.0f, 0.045f, std::abs(fbm(m_seed + 140, p / 160.0, 3)));
        g.glow = vein * m_p.glow * 0.6f;
        g.color = glm::mix(g.color, m_p.bloom, vein * 0.8f);
    }
    if (edits)
        if (const float s = edits->scorch(p); s > 0) {
            g.color = glm::mix(g.color, m_p.rock * 0.5f, s);
            g.glow *= 1.0f - s;
        }
    g.color = glm::clamp(g.color, glm::vec3(0.02f), glm::vec3(1.0f));
    return g;
}

} // namespace farwake
