#include "WaterSystem.h"
#include "WaterDetail.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>

namespace sandbox::water {

namespace {

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint64_t cellKey(int cx, int cz) { return (uint64_t(uint32_t(cx + 0x40000000)) << 32) | uint64_t(uint32_t(cz + 0x40000000)); }

int sectorOf(glm::vec2 dir) { return int(std::floor((std::atan2(dir.y, dir.x) + 3.14159265f) / 0.17453293f)) % 36; }

} // namespace

WaterSystem::WaterSystem(uint64_t seed, WaterGeography geo) : m_geo(std::move(geo)), m_slots(seed)
{
    if (!m_geo.shoreDistance)
        m_geo.shoreDistance = [](glm::vec2) { return -100.0f; };
    m_surface.origin = m_origin;
}

bool WaterSystem::isWater(glm::vec2 p) const
{
    return m_geo.shoreDistance(p) < 0.0f || (m_geo.inRiver && m_geo.inRiver(p));
}

float WaterSystem::fetchAt(glm::vec2 p, glm::vec2 windDir) const
{
    // March upwind over open water until the shore (rivers don't build waves).
    constexpr float kStep = 60.0f;
    constexpr int kSteps = 200; // 12 km of map = 240 km of Kaskaw
    const float len = glm::length(windDir);
    const glm::vec2 up = len > 1e-4f ? -windDir / len : glm::vec2(-1.0f, 0.0f);
    float dist = 0.0f;
    for (int i = 1; i <= kSteps; ++i) {
        const glm::vec2 q = p + up * (kStep * float(i));
        if (std::abs(q.x) > m_geo.halfSize || std::abs(q.y) > m_geo.halfSize)
            return dist * kFetchScale + kOceanFetch; // out past the coast: the open ocean
        if (m_geo.shoreDistance(q) >= 0.0f)
            break;
        if (m_geo.iceCover && m_geo.iceCover(q) > 0.6f)
            break; // the wind gets no grip on the water across the ice
        dist += kStep;
    }
    return dist * kFetchScale;
}

float WaterSystem::regionFetch(glm::vec2 focus, glm::vec2 windDir) const
{
    // The most exposed open water near the camera sets the sea's period; the
    // exposure grid scales it down for every sheltered place.
    float best = -1.0f;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const glm::vec2 q = focus + glm::vec2(float(i), float(j)) * 700.0f;
            if (m_geo.shoreDistance(q) >= 0.0f)
                continue;
            best = std::max(best, fetchAt(q, windDir));
        }
    return best > 0.0f ? best : 50000.0f;
}

float WaterSystem::computeExposure(glm::vec2 centre) const
{
    const float shore = m_geo.shoreDistance(centre);
    if (shore >= 0.0f) {
        // Rivers are narrower than a cell: any of five points in it will do.
        if (m_geo.inRiver)
            for (const glm::vec2 o : {glm::vec2(0.0f), glm::vec2(28.0f, 0.0f), glm::vec2(-28.0f, 0.0f), glm::vec2(0.0f, 28.0f), glm::vec2(0.0f, -28.0f)})
                if (m_geo.inRiver(centre + o))
                    return 0.06f; // a river's ripple
        return 0.0f;              // dry land
    }
    const float u = std::max(m_target.u10, 2.0f);
    const float here = significantHeight(u, fetchAt(centre, m_target.windDir));
    const float open = significantHeight(u, m_referenceFetch);
    const float ratio = open > 1e-4f ? std::min(here / open, 1.0f) : 1.0f;
    // Calmer close in to the shore: the shallows and the beach take the edge off.
    const float shoreTaper = 0.25f + 0.75f * smooth(5.0f, 150.0f, -shore);
    return std::max(ratio, 0.08f) * shoreTaper;
}

float WaterSystem::exposureOfCell(int cx, int cz)
{
    const uint64_t key = cellKey(cx, cz);
    auto it = m_cells.find(key);
    if (it != m_cells.end() && (it->second.sector == stamp() || m_refetchBudget <= 0))
        return it->second.exposure;
    if (it != m_cells.end())
        --m_refetchBudget; // the wind has turned: refetch a few cells a step
    const glm::vec2 centre((float(cx) + 0.5f) * kExposureCell, (float(cz) + 0.5f) * kExposureCell);
    const float e = computeExposure(centre);
    m_cells[key] = {e, stamp()};
    if (m_cells.size() > 20000)
        m_cells.clear(); // a long trip round the island: start the cache again
    return e;
}

float WaterSystem::iced(int cx, int cz)
{
    // A cell's exposure, damped by the ice on and next to it now (the cache keeps the
    // open-water value). The grid is coarse and bilinear, so a cell takes the most ice
    // in itself and its eight neighbours: then no wave reaches anywhere over the ice
    // (it would poke through a 2 cm freeboard), and the water just off the edge is
    // calm too, as it is in life (the ice and its brash soak up the short waves).
    const float e = exposureOfCell(cx, cz);
    if (!m_geo.iceCover || e <= 0.0f)
        return e;
    const uint64_t key = cellKey(cx, cz);
    auto it = m_iceCells.find(key);
    if (it != m_iceCells.end() && std::abs(clock() - it->second.when) < 2.0)
        return e * (1.0f - std::clamp(it->second.most * 1.6f, 0.0f, 1.0f));
    float most = 0.0f;
    for (int j = -1; j <= 1 && most < 1.0f; ++j)
        for (int i = -1; i <= 1 && most < 1.0f; ++i)
            for (int b = 0; b < 3; ++b)
                for (int a = 0; a < 3; ++a) {
                    const glm::vec2 q((float(cx + i) + (float(a) + 0.5f) / 3.0f) * kExposureCell,
                                      (float(cz + j) + (float(b) + 0.5f) / 3.0f) * kExposureCell);
                    most = std::max(most, m_geo.iceCover(q));
                }
    if (m_iceCells.size() > 20000)
        m_iceCells.clear();
    m_iceCells[key] = {most, clock()};
    return e * (1.0f - std::clamp(most * 1.6f, 0.0f, 1.0f));
}

float WaterSystem::exposureAt(glm::vec2 xz)
{
    // Bilinear between cell centres, exactly as the shaders read their grid.
    const glm::vec2 g = xz / kExposureCell - 0.5f;
    const glm::vec2 f0 = glm::floor(g), t = g - f0;
    const int cx = int(f0.x), cz = int(f0.y);
    const float a = iced(cx, cz), b = iced(cx + 1, cz);
    const float c = iced(cx, cz + 1), d = iced(cx + 1, cz + 1);
    return glm::mix(glm::mix(a, b, t.x), glm::mix(c, d, t.x), t.y);
}

float WaterSystem::heightAt(glm::vec2 xz, glm::vec3* normal, float ahead, bool wakes)
{
    float h = m_geo.stillLevel + elevation(m_surface, xz, exposureAt(xz), ahead, normal);
    if (wakes && m_wakes.size() > 0) {
        m_wakes.ringsNear(xz, 0.0f, 0, clock() + double(ahead), m_ringScratch);
        glm::vec2 slope(0.0f);
        h += wakeHeight(m_ringScratch.data(), m_ringScratch.size(), xz, normal ? &slope : nullptr);
        if (normal && !m_ringScratch.empty())
            *normal = glm::normalize(*normal / std::max(normal->y, 1e-3f) - glm::vec3(slope.x, 0.0f, slope.y));
    }
    return h;
}

glm::vec3 WaterSystem::velocityAt(glm::vec2 xz, float ahead, bool wakes)
{
    glm::vec3 v = orbitalVelocity(m_surface, xz, exposureAt(xz), ahead);
    if (wakes && m_wakes.size() > 0) {
        m_wakes.ringsNear(xz, 0.0f, 0, clock() + double(ahead), m_ringScratch);
        glm::vec3 w(0.0f);
        wakeHeight(m_ringScratch.data(), m_ringScratch.size(), xz, nullptr, &w);
        v += w;
    }
    return v;
}

glm::vec2 WaterSystem::windOver(glm::vec2 wind) const
{
    if (m_forcedSpeed >= 0.0f) {
        const float l = glm::length(m_forcedDir);
        return (l > 1e-4f ? m_forcedDir / l : glm::vec2(1.0f, 0.0f)) * m_forcedSpeed;
    }
    return wind;
}

void WaterSystem::step(float dt, glm::vec2 wind, float severity, glm::vec3 focus)
{
    wind = windOver(wind);
    m_wind = wind;
    const float speed = glm::length(wind);
    const glm::vec2 dir = speed > 0.05f ? wind / speed : glm::vec2(1.0f, 0.0f);
    const int sector = sectorOf(dir);
    const glm::vec2 f(focus.x, focus.z);
    m_fetchTimer -= dt;
    if (sector != m_windSector || m_fetchTimer <= 0.0f) {
        // The open water near the camera, upwind: every couple of seconds, or when the wind turns.
        const float fetch = regionFetch(f, dir);
        // Cells remember the wind and open-water reference they were worked out for.
        if (std::abs(std::log(std::max(fetch, 1.0f) / std::max(m_referenceFetch, 1.0f))) > 0.15f)
            ++m_epoch;
        m_windSector = sector;
        m_referenceFetch = fetch;
        m_fetchTimer = 2.0f;
    }
    if (std::abs(speed - m_cachedSpeed) > std::max(1.5f, 0.3f * m_cachedSpeed)) {
        m_cachedSpeed = speed;
        ++m_epoch;
    }
    m_target = seaTarget(wind, m_referenceFetch, severity);
    m_slots.step(dt, m_target);
    m_wakes.expire(clock());
    m_origin = (glm::floor(f / kExposureCell) - float(kExposureGrid / 2)) * kExposureCell;
    m_surface = m_slots.surface(m_origin);
    m_refetchBudget = 12;
    renderAhead = 0.0f;
}

void WaterSystem::settle(glm::vec2 wind, float severity, glm::vec3 focus)
{
    wind = windOver(wind);
    m_wind = wind;
    const float speed = glm::length(wind);
    const glm::vec2 dir = speed > 0.05f ? wind / speed : glm::vec2(1.0f, 0.0f);
    const glm::vec2 f(focus.x, focus.z);
    m_windSector = sectorOf(dir);
    m_referenceFetch = regionFetch(f, dir);
    m_fetchTimer = 2.0f;
    m_cachedSpeed = speed;
    m_target = seaTarget(wind, m_referenceFetch, severity);
    m_slots.settle(m_target);
    m_origin = (glm::floor(f / kExposureCell) - float(kExposureGrid / 2)) * kExposureCell;
    m_surface = m_slots.surface(m_origin);
    m_cells.clear();
    renderAhead = 0.0f;
}

Packed WaterSystem::pack()
{
    Packed p;
    for (int i = 0; i < m_surface.count; ++i) {
        const Wave& w = m_surface.waves[size_t(i)];
        p.waves[size_t(i)] = {w.angle, w.k, w.amp, w.phase};
    }
    p.info = {float(m_surface.count), m_surface.steepness, renderAhead, patchOn ? 1.0f : 0.0f};
    const int ox = int(std::lround(m_origin.x / kExposureCell)), oz = int(std::lround(m_origin.y / kExposureCell));
    const int budget = m_refetchBudget;
    m_refetchBudget = 0; // drawing never pays for refetching; stale cells wait for the next step
    for (int j = 0; j < kExposureGrid; ++j)
        for (int i = 0; i < kExposureGrid; ++i) {
            const int n = j * kExposureGrid + i;
            p.grid[size_t(n / 4)][n % 4] = iced(ox + i, oz + j);
        }
    m_refetchBudget = budget;
    p.gridInfo = {m_origin.x, m_origin.y, 1.0f / kExposureCell, m_surface.slopeSum};
    // Whitecaps answer the wind at once; the murk and the streaks need a real sea.
    const float built = std::clamp(hsNow() / std::max(m_target.hs, 0.05f), 0.0f, 1.0f);
    p.look = {whitecapCover(m_target.u10), smooth(8.0f, 22.0f, m_target.u10) * built, detailStrength(m_target.u10),
              std::atan2(m_target.windDir.y, m_target.windDir.x)};
    return p;
}

std::string WaterSystem::describe() const
{
    char buf[160];
    std::snprintf(buf, sizeof buf, "Sea: Hs %.1f m (target %.1f), Tp %.1f s, wind %.0f m/s, fetch %.0f km, %d waves",
                  double(hsNow()), double(m_target.hs), double(m_target.tp), double(m_target.u10),
                  double(m_referenceFetch / 1000.0f), m_surface.count);
    return buf;
}

} // namespace sandbox::water
