#include "trees/Coast.h"

#include "Island.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::trees {

glm::vec2 seawardAt(const World& w, glm::vec2 p)
{
    const Island& isl = w.island();
    const float e = 6.0f;
    const glm::vec2 g{isl.shoreDistance(p + glm::vec2(e, 0)) - isl.shoreDistance(p - glm::vec2(e, 0)),
                      isl.shoreDistance(p + glm::vec2(0, e)) - isl.shoreDistance(p - glm::vec2(0, e))};
    return glm::length(g) > 1e-4f ? -glm::normalize(g) : glm::vec2(0.0f, 1.0f);
}

CoastHere coastAt(const World& w, glm::vec2 p, float h, bool withSeaward)
{
    CoastHere c;
    const Island& isl = w.island();
    // Dunes heaped high off the shore (Mittengan's Dune Wall): open sand and marram on the
    // crests and the face, jack pine in the hollows behind.
    if (const float d = isl.dune(p); d > 0.0f) {
        c.shore = isl.shoreDistance(p);
        if (c.shore >= 0.0f) {
            if (withSeaward)
                c.seaward = seawardAt(w, p);
            c.zone = h < 1.2f && c.shore < 80.0f ? CoastZone::Beach : d > 0.6f ? CoastZone::Foredune : CoastZone::BackDune;
            return c;
        }
    }
    if (h > 70.0f)
        return c; // well up off the shore
    c.shore = isl.shoreDistance(p);
    if (c.shore > 600.0f)
        return c; // every coast zone lies nearer the water than this
    c.isle = isl.isleAt(p, 8.0f);
    const IsleKind kind = c.isle >= 0 ? isl.isles()[size_t(c.isle)].kind : IsleKind::Key;
    const bool lakeIsle = c.isle >= 0 && isl.mainlandDistance(isl.isles()[size_t(c.isle)].spine.front()) > 0.0f;
    if (lakeIsle)
        return c; // Lake Kaskaw's islands: no salt there
    if (c.isle < 0) {
        // The salt marsh behind the barriers (its tidal creeks are shore too).
        c.marsh = isl.saltMarsh(p);
        if (c.marsh > 0.35f && h > kWaterLevel + 0.05f) {
            c.zone = CoastZone::Marsh;
            return c;
        }
        if (isl.mainlandDistance(p) > c.shore + 30.0f)
            return c; // the lake's shore, rivers and streams
    }
    if (withSeaward || (c.isle >= 0 && kind == IsleKind::Barrier))
        c.seaward = seawardAt(w, p); // toward the water: down the shore distance
    if (c.isle >= 0 && kind == IsleKind::Key) {
        if (c.shore < 10.0f && c.shore > -7.0f && h < 1.4f && h > -1.0f)
            c.zone = CoastZone::KeyFringe;
        else if (c.shore >= 10.0f)
            c.zone = CoastZone::KeyUpland;
        return c;
    }
    if (c.shore < 0.0f)
        return c;
    if (c.isle >= 0 && kind == IsleKind::Barrier) {
        // Across a barrier island: ocean beach, the foredune, a swale of
        // thickets and pine (the island's spine), then marsh on the bay side.
        const IsleSpec& spec = isl.isles()[size_t(c.isle)];
        const glm::vec2 ocean = glm::length(spec.seaward) > 1e-3f ? glm::normalize(spec.seaward) : c.seaward;
        if (glm::dot(c.seaward, ocean) > 0.2f) {
            if (h < 1.2f && c.shore < 45.0f)
                c.zone = CoastZone::Beach;
            else if (c.shore < 75.0f)
                c.zone = CoastZone::Foredune;
            else
                c.zone = CoastZone::BackDune;
        } else if (h < 0.4f && c.shore < 70.0f && h > kWaterLevel + 0.05f) {
            c.zone = CoastZone::Marsh;
            c.marsh = std::clamp(1.0f - c.shore / 70.0f, 0.4f, 1.0f);
        } else if (h < 1.2f && c.shore < 12.0f) {
            c.zone = CoastZone::Beach;
        } else {
            c.zone = CoastZone::BackDune;
        }
        return c;
    }
    float rocky = 0.0f;
    const float cliff = isl.cliffHeight(p, &rocky);
    if ((c.isle >= 0 && (kind == IsleKind::Bluff || kind == IsleKind::Rock)) || (cliff > 4.0f && rocky > 0.5f)) {
        c.zone = c.shore < 420.0f ? CoastZone::Bluff : CoastZone::None;
        return c;
    }
    if (h < 1.2f && c.shore < 80.0f)
        c.zone = CoastZone::Beach;
    else if (c.shore < 95.0f && h < 10.0f)
        c.zone = CoastZone::Foredune;
    else if (c.shore < 560.0f)
        c.zone = CoastZone::BackDune;
    return c;
}

bool nearSaltCoast(const World& w, glm::vec2 p)
{
    const Island& isl = w.island();
    return isl.mainlandDistance(p) < 1000.0f || isl.isleAt(p, 700.0f) >= 0;
}

CoastGrid::CoastGrid(const World& w, glm::vec2 lo, glm::vec2 hi, float cell)
    : m_lo(lo), m_cell(cell)
{
    m_nx = std::max(1, int(std::ceil((hi.x - lo.x) / cell)));
    m_nz = std::max(1, int(std::ceil((hi.y - lo.y) / cell)));
    m_cells.resize(size_t(m_nx * m_nz));
    for (int z = 0; z < m_nz; ++z)
        for (int x = 0; x < m_nx; ++x) {
            const glm::vec2 p = lo + glm::vec2((float(x) + 0.5f) * cell, (float(z) + 0.5f) * cell);
            CoastHere& c = m_cells[size_t(z * m_nx + x)];
            c = coastAt(w, p, w.island().heightAt(p), false);
            m_any = m_any || c.zone != CoastZone::None;
        }
}

CoastHere CoastGrid::at(glm::vec2 p) const
{
    if (m_cells.empty())
        return {};
    const int x = std::clamp(int((p.x - m_lo.x) / m_cell), 0, m_nx - 1);
    const int z = std::clamp(int((p.y - m_lo.y) / m_cell), 0, m_nz - 1);
    return m_cells[size_t(z * m_nx + x)];
}

float leeYaw(glm::vec2 seaward)
{
    const glm::vec2 lee = -seaward;
    return std::atan2(-lee.y, lee.x); // local +x -> world (cos yaw, -sin yaw)
}

const char* coastZoneName(CoastZone z)
{
    switch (z) {
    case CoastZone::Beach: return "beach";
    case CoastZone::Foredune: return "foredune";
    case CoastZone::BackDune: return "back dune";
    case CoastZone::Marsh: return "salt marsh";
    case CoastZone::KeyFringe: return "mangrove fringe";
    case CoastZone::KeyUpland: return "key upland";
    case CoastZone::Bluff: return "bluff top";
    default: return "inland";
    }
}

} // namespace sandbox::trees
