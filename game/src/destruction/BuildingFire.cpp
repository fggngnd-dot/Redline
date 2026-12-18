#include "destruction/BuildingFire.h"

#include "Random.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <utility>

namespace sandbox::destruction {

namespace {

// Fire-load density of a home's contents and linings (MJ per m² of floor).
// Surveys put residential means at ~600-800 (Eurocode 1-1-2 Annex E: 780 for
// dwellings, 80th percentile 948). Taken a little under the mean.
constexpr float kFuelPerM2 = 620.0f;
// Kawagoe's ventilation limit: a fully developed room burns at most ~1.5 MW
// per A·√H of its openings (m^2.5).
constexpr float kVentMW = 1.5f;
// Seconds of water (one hose line) that knock a fully developed room down.
constexpr float kKnockdown = 50.0f;

bool overlapXZ(const FireRoom& a, const FireRoom& b, float margin)
{
    return a.lo.x < b.hi.x + margin && b.lo.x < a.hi.x + margin && a.lo.z < b.hi.z + margin && b.lo.z < a.hi.z + margin;
}

} // namespace

BuildingFire::BuildingFire(const Structure& s)
{
    const StructureSpec& sp = s.spec();
    m_engineered = sp.engineered;
    m_house = sp.house;
    m_seed = sp.id;

    // The outline: the outside walls' extent.
    glm::vec3 lo(1e9f), hi(-1e9f);
    std::vector<std::pair<float, float>> slabs; // y0, y1 of each floor slab (unique)
    for (const Element& e : sp.elements) {
        glm::vec3 a, b;
        e.shape.bounds(a, b);
        if (e.role == "wall") {
            lo = glm::min(lo, a);
            hi = glm::max(hi, b);
        } else if (e.role == "slab") {
            bool seen = false;
            for (const auto& sl : slabs)
                seen = seen || std::abs(sl.first - a.y) < 0.05f;
            if (!seen)
                slabs.push_back({a.y, b.y});
        }
    }
    if (lo.x > hi.x)
        return;
    std::sort(slabs.begin(), slabs.end());
    // Storeys: from the ground (or the slab below) to the next slab.
    std::vector<std::pair<float, float>> storeys;
    float floorY = sp.baseY;
    for (const auto& sl : slabs) {
        if (sl.first - floorY > 1.5f)
            storeys.push_back({floorY, sl.first});
        floorY = sl.second;
    }
    // Split each storey: a house in two by its partition, a walk-up in four.
    const bool alongX = hi.x - lo.x >= hi.z - lo.z;
    const float xm = (lo.x + hi.x) * 0.5f, zm = (lo.z + hi.z) * 0.5f;
    std::vector<std::pair<glm::vec2, glm::vec2>> cells;
    if (m_house) {
        if (alongX) {
            cells.push_back({{lo.x, lo.z}, {xm, hi.z}});
            cells.push_back({{xm, lo.z}, {hi.x, hi.z}});
        } else {
            cells.push_back({{lo.x, lo.z}, {hi.x, zm}});
            cells.push_back({{lo.x, zm}, {hi.x, hi.z}});
        }
    } else {
        cells.push_back({{lo.x, lo.z}, {xm, zm}});
        cells.push_back({{xm, lo.z}, {hi.x, zm}});
        cells.push_back({{lo.x, zm}, {xm, hi.z}});
        cells.push_back({{xm, zm}, {hi.x, hi.z}});
    }
    Random rng(hashOf(sp.id, 733));
    for (size_t f = 0; f < storeys.size(); ++f)
        for (const auto& c : cells) {
            FireRoom r;
            r.lo = {c.first.x, storeys[f].first, c.first.y};
            r.hi = {c.second.x, storeys[f].second, c.second.y};
            r.floor = int(f);
            m_rooms.push_back(r);
        }
    // A house's attic: under the roof, over the top floor.
    if (m_house && !storeys.empty()) {
        FireRoom r;
        r.lo = {lo.x, floorY, lo.z};
        r.hi = {hi.x, sp.topY - 0.6f, hi.z};
        r.floor = int(storeys.size());
        r.attic = true;
        if (r.hi.y - r.lo.y > 0.8f)
            m_rooms.push_back(r);
    }

    for (size_t i = 0; i < m_rooms.size(); ++i) {
        FireRoom& r = m_rooms[i];
        const float area = (r.hi.x - r.lo.x) * (r.hi.z - r.lo.z);
        // Contents: nearly every home today is furnished in synthetics (UL:
        // flashover in 3-5 minutes); a few rooms are "legacy" (natural fibres, ~29).
        const bool legacy = rng.chance(0.08f);
        r.growTime = r.attic ? 420.0f : legacy ? rng.range(1200.0f, 1750.0f) : rng.range(170.0f, 300.0f);
        r.fuelStart = r.fuel = area * (r.attic ? kFuelPerM2 * 0.35f : kFuelPerM2);
        for (size_t j = 0; j < m_rooms.size(); ++j) {
            if (i == j)
                continue;
            const FireRoom& o = m_rooms[j];
            if (o.floor == r.floor && overlapXZ(r, o, 0.2f))
                r.neighbours.push_back(int(j));
            if (o.floor == r.floor + 1 && overlapXZ(r, o, -0.2f))
                r.above.push_back(int(j));
        }
        for (size_t k = 0; k < sp.openings.size(); ++k) {
            const glm::vec3& c = sp.openings[k].centre;
            if (c.x >= r.lo.x - 0.6f && c.x <= r.hi.x + 0.6f && c.z >= r.lo.z - 0.6f && c.z <= r.hi.z + 0.6f && c.y >= r.lo.y &&
                c.y <= r.hi.y)
                r.openings.push_back(int(k));
        }
    }
    // Which chunks each room's fire reaches: the walls round it and what's over it.
    const auto& chunks = s.chunks();
    for (size_t c = 0; c < chunks.size(); ++c) {
        const Chunk& ch = chunks[c];
        const std::string& role = sp.elements[size_t(ch.element)].role;
        const glm::vec3 p = ch.centroid;
        int best = -1;
        float bestD = 1e9f;
        for (size_t i = 0; i < m_rooms.size(); ++i) {
            const FireRoom& r = m_rooms[i];
            if (p.x < r.lo.x - 0.6f || p.x > r.hi.x + 0.6f || p.z < r.lo.z - 0.6f || p.z > r.hi.z + 0.6f)
                continue;
            const bool over = role == "slab" || role == "roof";
            // A slab or roof over the room: its ceiling. Anything else at its height: its walls.
            const float d = over ? std::abs(p.y - r.hi.y) : (p.y >= r.lo.y && p.y < r.hi.y ? 0.0f : 1e9f);
            // An attic's ceiling is the whole roof over it, slopes and all.
            if (over && (r.attic ? p.y < r.lo.y : (p.y < r.hi.y - 0.4f || d > 0.8f)))
                continue;
            if (d < bestD) {
                bestD = d;
                best = int(i);
            }
        }
        if (best < 0)
            continue;
        if (role == "slab" || role == "roof")
            m_rooms[size_t(best)].ceiling.push_back(int(c));
        else
            m_rooms[size_t(best)].walls.push_back(int(c));
    }
}

void BuildingFire::setStage(int i, FireStage stage)
{
    FireRoom& r = m_rooms[size_t(i)];
    if (r.stage == stage)
        return;
    r.stage = stage;
    r.stageTime = 0.0f;
    const glm::vec3 mid = (r.lo + r.hi) * 0.5f;
    switch (stage) {
    case FireStage::Incipient: m_events.push_back({FireEvent::Kind::Ignite, i, mid}); break;
    case FireStage::FullyDeveloped: m_events.push_back({FireEvent::Kind::Flashover, i, mid}); break;
    case FireStage::Out: m_events.push_back({FireEvent::Kind::Out, i, mid}); break;
    default: break;
    }
}

void BuildingFire::igniteRoom(int i, bool accelerant)
{
    if (i < 0 || size_t(i) >= m_rooms.size())
        return;
    FireRoom& r = m_rooms[size_t(i)];
    if (r.stage != FireStage::None && r.stage != FireStage::Out)
        return;
    if (r.fuel < r.fuelStart * 0.1f)
        return; // burnt out already
    setStage(i, FireStage::Incipient);
    if (accelerant) {
        // Petrol or a blast: past the smouldering, well into growth.
        r.stage = FireStage::Growth;
        r.stageTime = r.growTime * 0.75f;
    }
}

bool BuildingFire::ignite(const glm::vec3& point, bool accelerant)
{
    int best = -1;
    float bestD = 1e9f;
    for (size_t i = 0; i < m_rooms.size(); ++i) {
        const FireRoom& r = m_rooms[i];
        const glm::vec3 c = glm::clamp(point, r.lo, r.hi);
        const float d = glm::length(c - point) + (r.attic ? 2.0f : 0.0f);
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best < 0 || bestD > 8.0f)
        return false;
    igniteRoom(best, accelerant);
    return true;
}

void BuildingFire::applyDamage(Structure& s, int i, float dt)
{
    FireRoom& r = m_rooms[size_t(i)];
    float rate = 0.0f;
    switch (r.stage) {
    case FireStage::Growth: rate = 0.3f * std::min(1.0f, r.stageTime / std::max(1.0f, r.growTime)); break;
    case FireStage::FullyDeveloped: rate = 1.0f; break;
    case FireStage::Decay: rate = 0.35f; break;
    default: break;
    }
    r.exposure += rate * dt;
    const auto& chunks = s.chunks();
    // How long each kind of thing lasts in a fully developed fire (seconds).
    const float floorLife = m_house ? (m_engineered ? 360.0f : 1140.0f) : 1140.0f;
    for (int c : r.ceiling) {
        const Chunk& ch = chunks[size_t(c)];
        const float life = ch.mat == StructMat::Roof ? 900.0f : ch.mat == StructMat::Concrete && m_house ? 3600.0f : floorLife;
        s.weaken(c, 1.0f - r.exposure / life);
        s.setCharred(c, std::max(ch.charred, std::min(1.0f, r.exposure / 240.0f)));
    }
    for (int c : r.walls) {
        const Chunk& ch = chunks[size_t(c)];
        float strength = 1.0f, charred = 0.0f;
        switch (ch.mat) {
        case StructMat::WoodFrame:
        case StructMat::Roof:
            // Studs behind drywall: the board falls off in ~10-15 min of full
            // fire, then the studs burn through (not a rated assembly).
            strength = 1.0f - r.exposure / 900.0f;
            charred = r.exposure / 300.0f;
            break;
        case StructMat::Brick: // the mortar weakens; the shell stands, sooted
            strength = std::max(0.55f, 1.0f - r.exposure / 3000.0f);
            charred = std::min(0.75f, r.exposure / 500.0f);
            break;
        case StructMat::Concrete:
            strength = std::max(0.3f, 1.0f - r.exposure / 3600.0f);
            charred = std::min(0.7f, r.exposure / 600.0f);
            break;
        default: break;
        }
        s.weaken(c, strength);
        s.setCharred(c, std::max(ch.charred, std::min(1.0f, charred)));
    }
}

void BuildingFire::step(float dt, Structure& s)
{
    const float sdt = dt * std::max(0.01f, timeScale);
    const auto& chunks = s.chunks();
    for (size_t i = 0; i < m_rooms.size(); ++i) {
        FireRoom& r = m_rooms[i];
        if (r.stage == FireStage::None || r.stage == FireStage::Out) {
            r.heat = 0.0f;
            continue;
        }
        r.stageTime += sdt;
        r.hosed = std::max(0.0f, r.hosed - dt * 0.15f);
        // Openings: the windows the room breathes through (and gaps where its walls are gone).
        float ventilation = float(r.openings.size()) * 1.2f * 1.6f * std::sqrt(1.6f); // A·√H of each window
        int gone = 0;
        for (int c : r.walls)
            gone += chunks[size_t(c)].attached ? 0 : 1;
        // Burnt through overhead: the fire vents straight up (an attic once the roof goes).
        for (int c : r.ceiling)
            gone += chunks[size_t(c)].attached ? 0 : 1;
        ventilation += float(gone) * 0.8f;
        if (r.attic)
            ventilation += 2.0f; // gable and soffit vents
        const float ventMax = std::max(1.2f, kVentMW * std::max(ventilation, 0.6f));
        const float knock = std::clamp(1.0f - r.hosed / kKnockdown, 0.0f, 1.0f);

        switch (r.stage) {
        case FireStage::Incipient:
            r.heat = 0.05f;
            if (r.stageTime > 20.0f && r.stageTime - sdt <= 20.0f)
                m_events.push_back({FireEvent::Kind::SmokeAlarm, int(i), (r.lo + r.hi) * 0.5f});
            if (r.hosed > 3.0f)
                setStage(int(i), FireStage::Out);
            else if (r.stageTime > 45.0f)
                setStage(int(i), FireStage::Growth);
            break;
        case FireStage::Growth: {
            const float t = r.stageTime / std::max(1.0f, r.growTime);
            r.heat = std::min(ventMax, 2.0f * t * t) * knock;
            if (r.hosed > 8.0f) {
                setStage(int(i), FireStage::Decay);
                m_events.push_back({FireEvent::Kind::KnockedDown, int(i), (r.lo + r.hi) * 0.5f});
            } else if (t >= 1.0f) {
                setStage(int(i), FireStage::FullyDeveloped);
                if (!r.windowsOut && !r.openings.empty()) {
                    r.windowsOut = true;
                    m_events.push_back({FireEvent::Kind::WindowOut, int(i), (r.lo + r.hi) * 0.5f});
                }
            }
            break;
        }
        case FireStage::FullyDeveloped:
            r.heat = ventMax * std::max(0.15f, knock);
            if (r.hosed >= kKnockdown) {
                setStage(int(i), FireStage::Decay);
                m_events.push_back({FireEvent::Kind::KnockedDown, int(i), (r.lo + r.hi) * 0.5f});
            } else if (r.fuel < r.fuelStart * 0.2f) {
                setStage(int(i), FireStage::Decay);
            }
            break;
        case FireStage::Decay:
            r.heat = std::min(r.heat, ventMax * 0.3f) * (r.hosed > 1.0f ? 0.5f : 1.0f);
            if (r.fuel < r.fuelStart * 0.02f || r.stageTime > (r.hosed > 1.0f ? 90.0f : 900.0f))
                setStage(int(i), FireStage::Out);
            break;
        default: break;
        }
        r.fuel = std::max(0.0f, r.fuel - r.heat * sdt);
        applyDamage(s, int(i), sdt);

        // Spread.
        if (r.stage == FireStage::FullyDeveloped) {
            r.spreadTimer += sdt;
            Random rng(hashOf(m_seed, 801, int(i), int(r.spreadTimer / 30.0f)));
            // Through the doorway to the next room on the floor (doors open: ~1-2 minutes).
            for (int j : r.neighbours) {
                FireRoom& o = m_rooms[size_t(j)];
                if (o.stage == FireStage::None && r.spreadTimer > 60.0f + 50.0f * rng.unit()) {
                    igniteRoom(j, false);
                    o.stage = FireStage::Growth;
                    o.stageTime = o.growTime * 0.55f; // the hot smoke layer is already in it
                    m_events.push_back({FireEvent::Kind::Spread, j, (o.lo + o.hi) * 0.5f});
                }
            }
            // Up: the stairs and the floor (sooner once the floor is burning through),
            // and out of the window into the one above.
            float ceilingLeft = 1.0f;
            for (int c : r.ceiling)
                ceilingLeft = std::min(ceilingLeft, chunks[size_t(c)].strength);
            const float upAfter = (m_house ? 150.0f : 330.0f) - (r.windowsOut ? 60.0f : 0.0f);
            for (int j : r.above) {
                FireRoom& o = m_rooms[size_t(j)];
                if (o.stage == FireStage::None && (r.spreadTimer > upAfter + 60.0f * rng.unit() || ceilingLeft < 0.6f)) {
                    igniteRoom(j, false);
                    o.stage = FireStage::Growth;
                    o.stageTime = o.growTime * 0.5f;
                    m_events.push_back({FireEvent::Kind::Spread, j, (o.lo + o.hi) * 0.5f});
                }
            }
        }
    }
}

void BuildingFire::hose(const glm::vec3& point, float dt)
{
    // The room it reaches (the nearest one burning, through a window).
    int best = -1;
    float bestD = 9.0f;
    for (size_t i = 0; i < m_rooms.size(); ++i) {
        const FireRoom& r = m_rooms[i];
        if (r.stage == FireStage::None || r.stage == FireStage::Out)
            continue;
        const float d = glm::length(glm::clamp(point, r.lo, r.hi) - point);
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best >= 0)
        m_rooms[size_t(best)].hosed += dt;
}

std::vector<FireEvent> BuildingFire::takeEvents() { return std::exchange(m_events, {}); }

bool BuildingFire::burning() const
{
    for (const FireRoom& r : m_rooms)
        if (r.stage != FireStage::None && r.stage != FireStage::Out)
            return true;
    return false;
}

int BuildingFire::roomsInvolved() const
{
    int n = 0;
    for (const FireRoom& r : m_rooms)
        n += r.stage == FireStage::FullyDeveloped ? 1 : 0;
    return n;
}

int BuildingFire::roomsAlight() const
{
    int n = 0;
    for (const FireRoom& r : m_rooms)
        n += r.stage == FireStage::Growth || r.stage == FireStage::FullyDeveloped || r.stage == FireStage::Decay ? 1 : 0;
    return n;
}

float BuildingFire::heat() const
{
    float h = 0.0f;
    for (const FireRoom& r : m_rooms)
        h += r.heat;
    return h;
}

bool BuildingFire::hottest(glm::vec3& at) const
{
    float best = -1.0f;
    for (const FireRoom& r : m_rooms) {
        if (r.stage == FireStage::None || r.stage == FireStage::Out)
            continue;
        const float score = r.heat + (r.stage == FireStage::Incipient ? 0.01f : 0.0f);
        if (score > best) {
            best = score;
            at = (r.lo + r.hi) * 0.5f;
        }
    }
    return best >= 0.0f;
}

int BuildingFire::alarm() const
{
    if (!burning())
        return 0;
    const int involved = roomsInvolved();
    const int alight = roomsAlight();
    if (involved >= int(m_rooms.size() * 2 / 3) && involved >= 3)
        return 4;
    if (involved >= 3 || (involved >= 2 && !m_house))
        return 3;
    if (involved >= 1)
        return 2;
    return alight > 0 || burning() ? 1 : 0;
}

std::string BuildingFire::save() const
{
    std::string out;
    char buf[48];
    for (size_t i = 0; i < m_rooms.size(); ++i) {
        const FireRoom& r = m_rooms[i];
        // A save is a quiet moment: whatever was burning is saved as burnt out.
        const int stage = r.stage == FireStage::None ? 0 : 5;
        std::snprintf(buf, sizeof buf, "%s%d,%d,%d", i ? ";" : "", stage,
                      int(std::lround(100.0f * r.fuel / std::max(1.0f, r.fuelStart))), int(std::lround(r.exposure)));
        out += buf;
    }
    return out;
}

bool BuildingFire::load(const std::string& text, Structure& s)
{
    std::istringstream in(text);
    std::string part;
    size_t i = 0;
    while (std::getline(in, part, ';') && i < m_rooms.size()) {
        int stage = 0, fuel = 100, exposure = 0;
        if (std::sscanf(part.c_str(), "%d,%d,%d", &stage, &fuel, &exposure) != 3)
            return false;
        FireRoom& r = m_rooms[i];
        r.stage = stage ? FireStage::Out : FireStage::None;
        r.fuel = r.fuelStart * float(fuel) / 100.0f;
        r.exposure = float(exposure);
        r.windowsOut = stage != 0 && exposure > 0;
        // Re-apply what the fire did (strength, soot) with no time passing.
        const FireStage keep = r.stage;
        r.stage = FireStage::None;
        applyDamage(s, int(i), 0.0f);
        r.stage = keep;
        ++i;
    }
    return i == m_rooms.size();
}

} // namespace sandbox::destruction
