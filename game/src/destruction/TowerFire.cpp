#include "destruction/TowerFire.h"

#include "buildings/Catalog.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <tuple>
#include <utility>

#include <glm/geometric.hpp>

namespace sandbox::destruction {
namespace {

float unit(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s & 0xFFFFFFu) / float(0x1000000);
}

float hashUnit(uint64_t seed, uint32_t k)
{
    uint64_t h = seed * 0x9E3779B97F4A7C15ull + k * 0xBF58476D1CE4E5B9ull;
    h ^= h >> 31;
    h *= 0x94D049BB133111EBull;
    h ^= h >> 29;
    return float(h & 0xFFFFFFu) / float(0x1000000);
}

// Fire load density (MJ per m² of floor): Eurocode 1-1-2 annex E, 80% fractile.
float fuelDensity(buildings::Use use, bool shop)
{
    using U = buildings::Use;
    if (shop)
        return 730.0f;
    switch (use) {
    case U::Office:
    case U::OfficeTower: return 511.0f;
    case U::Hotel: return 377.0f;
    case U::Warehouse: return 1180.0f;
    default: return 948.0f; // dwellings
    }
}

bool isAlight(const FireRoom& r) { return r.stage != FireStage::None && r.stage != FireStage::Out; }

} // namespace

bool TowerFire::sprinklered(const BlockPlan& block, const Lot& lot)
{
    using U = buildings::Use;
    const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
    const float roll = hashUnit(lot.seed, 0x5917);
    switch (info.use) {
    case U::OfficeTower:
    case U::Office:
    case U::Hotel: return true;
    case U::Apartments: return roll < 0.55f; // the post-1975 towers
    case U::Warehouse: return roll < 0.6f;
    case U::Loft: return roll < 0.35f;   // conversions usually put them in
    default: return roll < 0.12f;
    }
}

TowerFire::TowerFire(const BlockPlan& block, const Lot& lot, float baseY)
{
    m_lot = lot.seed;
    m_bx = block.bx;
    m_bz = block.bz;
    m_seed = uint32_t(lot.seed ^ (lot.seed >> 29)) | 1u;
    m_centre = {(lot.x0 + lot.x1) * 0.5f, baseY, (lot.z0 + lot.z1) * 0.5f};
    m_half = {(lot.x1 - lot.x0) * 0.5f, (lot.z1 - lot.z0) * 0.5f};
    std::vector<FacadeBay> bays;
    facadeBays(block, lot, baseY, bays);
    std::vector<WindowPane> panes;
    windowPanes(block, lot, baseY, panes);
    if (bays.empty())
        return;
    const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
    m_sprinklers = sprinklered(block, lot);
    // Bays by storey and by face (a face: its outward direction and its plane).
    struct Key {
        int floor, dir;
        int plane;
        bool operator<(const Key& o) const { return std::tie(floor, dir, plane) < std::tie(o.floor, o.dir, o.plane); }
    };
    std::map<Key, std::vector<const FacadeBay*>> faces;
    for (const FacadeBay& b : bays) {
        const int dir = std::abs(b.normal.x) > std::abs(b.normal.z) ? (b.normal.x > 0 ? 3 : 2) : (b.normal.z > 0 ? 1 : 0);
        const float plane = dir >= 2 ? b.centre.x : b.centre.z;
        faces[{b.floor, dir, int(std::lround(plane * 2.0f))}].push_back(&b);
        m_floors = std::max(m_floors, b.floor + 1);
        m_glass = m_glass || b.glass;
    }
    for (auto& [key, list] : faces) {
        const glm::vec3 right = list.front()->right;
        std::sort(list.begin(), list.end(), [&](const FacadeBay* a, const FacadeBay* b) { return glm::dot(a->centre, right) < glm::dot(b->centre, right); });
        // Stretches of ~3 bays (an office suite, a flat's front rooms, a shop).
        size_t i = 0;
        while (i < list.size()) {
            size_t j = i;
            float width = 0.0f;
            while (j < list.size() && (j == i || width < 9.0f))
                width = glm::dot(list[j]->centre - list[i]->centre, right) + list[j]->halfWidth + list[i]->halfWidth, ++j;
            TowerZone z;
            const FacadeBay& a = *list[i];
            const FacadeBay& b = *list[j - 1];
            const glm::vec3 e0 = a.centre - right * a.halfWidth, e1 = b.centre + right * b.halfWidth;
            const float depth = std::clamp(a.depth, 3.0f, 8.0f);
            const glm::vec3 in0 = e0 - a.normal * depth, in1 = e1 - a.normal * depth;
            z.room.lo = glm::min(glm::min(e0, e1), glm::min(in0, in1));
            z.room.hi = glm::max(glm::max(e0, e1), glm::max(in0, in1));
            z.room.lo.y = a.y0;
            z.room.hi.y = a.y1;
            z.room.floor = a.floor;
            z.face = (e0 + e1) * 0.5f;
            z.normal = a.normal;
            z.area = glm::length(e1 - e0) * depth;
            for (size_t k = i; k < j; ++k) {
                const FacadeBay& f = *list[k];
                z.bays.push_back(f.pane);
                if (size_t(f.pane) < panes.size()) {
                    const WindowPane& p = panes[size_t(f.pane)];
                    TowerWindow w;
                    w.centre = (p.corner[0] + p.corner[1] + p.corner[2] + p.corner[3]) * 0.25f;
                    w.out = p.normal;
                    w.size = {glm::length(p.corner[1] - p.corner[0]), glm::length(p.corner[3] - p.corner[0])};
                    if (w.size.y < w.size.x * 0.2f)
                        std::swap(w.size.x, w.size.y);
                    w.pane = f.pane;
                    z.windows.push_back(w);
                    const float av = w.size.x * w.size.y;
                    z.ventilation += av * std::sqrt(std::max(w.size.y, 0.5f));
                }
            }
            z.room.fuelStart = z.room.fuel = z.area * fuelDensity(info.use, a.shop);
            z.sprinklers = m_sprinklers;
            m_zones.push_back(std::move(z));
            i = j;
        }
    }
    // Who's next to whom.
    for (size_t i = 0; i < m_zones.size(); ++i) {
        TowerZone& z = m_zones[i];
        for (size_t k = 0; k < m_zones.size(); ++k) {
            if (k == i)
                continue;
            const TowerZone& o = m_zones[k];
            const glm::vec3 gap = glm::max(glm::max(z.room.lo - o.room.hi, o.room.lo - z.room.hi), glm::vec3(0.0f));
            const float flat = std::max(gap.x, gap.z);
            if (o.room.floor == z.room.floor) {
                if (flat < 1.5f)
                    z.room.neighbours.push_back(int(k));
                else
                    z.farSide.push_back(int(k));
            } else if (o.room.floor == z.room.floor + 1 && glm::dot(o.normal, z.normal) > 0.9f && flat < 0.5f) {
                z.room.above.push_back(int(k));
            }
        }
    }
}

float TowerFire::rating(const TowerZone& z) const
{
    const float base = m_glass ? kRatingSteel : kRatingConcrete;
    return z.stripped ? base * 0.2f : base;
}

void TowerFire::setStage(int zone, FireStage stage)
{
    FireRoom& r = m_zones[size_t(zone)].room;
    r.stage = stage;
    r.stageTime = 0.0f;
}

bool TowerFire::ignite(const glm::vec3& point, bool accelerant)
{
    int best = -1;
    float bestD = 4.0f;
    for (size_t i = 0; i < m_zones.size(); ++i) {
        const FireRoom& r = m_zones[i].room;
        if (point.y < r.lo.y - 0.5f || point.y > r.hi.y + 0.5f)
            continue;
        const glm::vec3 c = glm::clamp(point, r.lo, r.hi);
        const float d = glm::length(glm::vec2(point.x - c.x, point.z - c.z));
        if (d < bestD)
            bestD = d, best = int(i);
    }
    if (best < 0)
        return false;
    igniteZone(best, accelerant);
    return true;
}

void TowerFire::igniteZone(int zone, bool accelerant)
{
    if (zone < 0 || size_t(zone) >= m_zones.size())
        return;
    FireRoom& r = m_zones[size_t(zone)].room;
    if (r.stage != FireStage::None && r.stage != FireStage::Out)
        return;
    if (r.fuel < r.fuelStart * 0.15f)
        return; // burnt out already
    // Today's office and home contents: flashover ~3-7 minutes into growth.
    r.growTime = 180.0f + 240.0f * unit(m_seed);
    setStage(zone, accelerant ? FireStage::Growth : FireStage::Incipient);
    if (accelerant)
        r.stageTime = r.growTime * 0.7f;
    m_events.push_back({FireEvent::Kind::Ignite, zone, m_zones[size_t(zone)].face});
}

void TowerFire::blastDamage(const std::vector<int>& panes)
{
    int street = 0;
    for (TowerZone& z : m_zones)
        for (int p : z.bays)
            if (std::find(panes.begin(), panes.end(), p) != panes.end()) {
                z.sprinklers = false; // the branch lines go with the ceiling
                z.stripped = true;
                street += z.room.floor == 0 ? 1 : 0;
                break;
            }
    if (street >= 3)
        m_riserOut = true; // the riser and the fire pump room are down there
}

void TowerFire::step(float dt)
{
    dt *= std::max(timeScale, 0.01f); // (tests and screenshots run fires faster)
    for (size_t i = 0; i < m_zones.size(); ++i) {
        TowerZone& z = m_zones[i];
        FireRoom& r = z.room;
        if (!isAlight(r))
            continue;
        r.stageTime += dt;
        r.hosed = std::max(0.0f, r.hosed - dt * 0.15f);
        const bool heads = z.sprinklers && !m_riserOut;
        switch (r.stage) {
        case FireStage::Incipient:
            if (r.stageTime > 40.0f) {
                setStage(int(i), FireStage::Growth);
                m_events.push_back({FireEvent::Kind::SmokeAlarm, int(i), z.face});
            }
            r.heat = 0.05f;
            break;
        case FireStage::Growth: {
            const float t = std::min(1.0f, r.stageTime / std::max(1.0f, r.growTime));
            r.heat = 0.05f + 3.0f * t * t;
            // Sprinkler heads open at ~68 °C at the ceiling, about a megawatt in.
            if (heads && r.heat > 0.8f) {
                setStage(int(i), FireStage::Decay);
                r.fuel *= 0.97f;
                m_events.push_back({FireEvent::Kind::KnockedDown, int(i), z.face});
                break;
            }
            if (r.hosed > 3.0f) {
                setStage(int(i), FireStage::Decay);
                m_events.push_back({FireEvent::Kind::KnockedDown, int(i), z.face});
                break;
            }
            if (r.stageTime >= r.growTime) {
                setStage(int(i), FireStage::FullyDeveloped);
                m_events.push_back({FireEvent::Kind::Flashover, int(i), z.face});
                // Ordinary glass goes at flashover; a curtain wall's double glazing a little later.
                r.windowsOut = !m_glass;
                if (r.windowsOut)
                    m_events.push_back({FireEvent::Kind::WindowOut, int(i), z.face});
            }
            break;
        }
        case FireStage::FullyDeveloped: {
            if (!r.windowsOut && r.stageTime > 45.0f) {
                r.windowsOut = true;
                m_events.push_back({FireEvent::Kind::WindowOut, int(i), z.face});
            }
            // Ventilation-controlled: Kawagoe's 1.5 Av sqrt(Hv) MW (half that with the glass still in).
            const float vent = std::max(z.ventilation, 2.0f) * (r.windowsOut ? 1.0f : 0.4f);
            r.heat = std::clamp(1.5f * vent, 1.5f, 40.0f) * (r.hosed > 1.0f ? 0.5f : 1.0f);
            r.fuel -= r.heat * dt;
            r.exposure += dt * (r.hosed > 1.0f ? 0.4f : 1.0f);
            if (r.hosed > 6.0f + 0.02f * z.area) {
                setStage(int(i), FireStage::Decay);
                m_events.push_back({FireEvent::Kind::KnockedDown, int(i), z.face});
            } else if (r.fuel < r.fuelStart * 0.25f) {
                setStage(int(i), FireStage::Decay);
            }
            // The floor over it.
            if (!z.slabDown && r.exposure > rating(z)) {
                z.slabDown = true;
                m_slabs.push_back({int(i), z.face + glm::vec3(0.0f, r.hi.y - z.face.y, 0.0f)});
            }
            // Spread: next door, the far side, out of the window and in above, up the shafts.
            r.spreadTimer += dt;
            for (int n : r.neighbours)
                if (m_zones[size_t(n)].room.stage == FireStage::None && r.spreadTimer > (120.0f + 180.0f * hashUnit(m_lot, uint32_t(i * 31 + n))))
                    igniteZone(n, true), m_events.push_back({FireEvent::Kind::Spread, n, m_zones[size_t(n)].face});
            z.farTimer += dt;
            for (int n : z.farSide)
                if (m_zones[size_t(n)].room.stage == FireStage::None && z.farTimer > (600.0f + 420.0f * hashUnit(m_lot, uint32_t(i * 37 + n))))
                    igniteZone(n, false), m_events.push_back({FireEvent::Kind::Spread, n, m_zones[size_t(n)].face});
            if (r.windowsOut) {
                z.leapTimer += dt;
                const float leap = (m_glass ? 240.0f + 360.0f * hashUnit(m_lot, uint32_t(i * 41)) : 360.0f + 840.0f * hashUnit(m_lot, uint32_t(i * 41)));
                if (z.leapTimer > leap)
                    for (int n : r.above)
                        if (m_zones[size_t(n)].room.stage == FireStage::None)
                            igniteZone(n, false), m_events.push_back({FireEvent::Kind::Spread, n, m_zones[size_t(n)].face});
            }
            z.shaftTimer += dt;
            if (!sprinklersWorking() && z.shaftTimer > (1800.0f + 1800.0f * hashUnit(m_lot, uint32_t(i * 43))))
                for (size_t k = 0; k < m_zones.size(); ++k)
                    if (m_zones[k].room.floor == r.floor + 1 && m_zones[k].room.stage == FireStage::None) {
                        igniteZone(int(k), false);
                        m_events.push_back({FireEvent::Kind::Spread, int(k), m_zones[k].face});
                        break;
                    }
            break;
        }
        case FireStage::Decay:
            r.heat = std::max(0.0f, r.heat - dt * 0.01f);
            r.fuel = std::max(0.0f, r.fuel - r.heat * dt);
            if (r.stageTime > (r.hosed > 1.0f ? 240.0f : 900.0f)) {
                setStage(int(i), FireStage::Out);
                r.heat = 0.0f;
                m_events.push_back({FireEvent::Kind::Out, int(i), z.face});
            }
            break;
        default: break;
        }
    }
}

void TowerFire::hose(const glm::vec3& point, float dt)
{
    m_attack += dt;
    // From the street: the zones the stream reaches (a few storeys up, off a ladder pipe higher).
    for (TowerZone& z : m_zones)
        if (isAlight(z.room)) {
            const glm::vec3 c = glm::clamp(point, z.room.lo - glm::vec3(1.0f), z.room.hi + glm::vec3(1.0f));
            if (glm::length(c - point) < 0.5f && z.room.hi.y < 32.0f)
                z.room.hosed += dt;
        }
    // Off the standpipes: the lowest floor burning, its worst zone, once the attack's set up.
    if (m_attack < kStandpipeSetup)
        return;
    int lowest = 1 << 20;
    for (const TowerZone& z : m_zones)
        if (z.room.stage == FireStage::Growth || z.room.stage == FireStage::FullyDeveloped)
            lowest = std::min(lowest, z.room.floor);
    int best = -1;
    float bestHeat = -1.0f;
    for (size_t i = 0; i < m_zones.size(); ++i)
        if (m_zones[i].room.floor == lowest && (m_zones[i].room.stage == FireStage::Growth || m_zones[i].room.stage == FireStage::FullyDeveloped) &&
            m_zones[i].room.heat > bestHeat)
            bestHeat = m_zones[i].room.heat, best = int(i);
    if (best >= 0)
        m_zones[size_t(best)].room.hosed += dt;
}

std::vector<FireEvent> TowerFire::takeEvents() { return std::exchange(m_events, {}); }
std::vector<SlabFailure> TowerFire::takeSlabFailures() { return std::exchange(m_slabs, {}); }

bool TowerFire::burning() const
{
    return std::any_of(m_zones.begin(), m_zones.end(), [](const TowerZone& z) {
        return z.room.stage == FireStage::Incipient || z.room.stage == FireStage::Growth || z.room.stage == FireStage::FullyDeveloped;
    });
}

int TowerFire::zonesInvolved() const
{
    return int(std::count_if(m_zones.begin(), m_zones.end(), [](const TowerZone& z) { return z.room.stage == FireStage::FullyDeveloped; }));
}

int TowerFire::zonesAlight() const
{
    return int(std::count_if(m_zones.begin(), m_zones.end(), [](const TowerZone& z) { return isAlight(z.room); }));
}

int TowerFire::floorsAlight() const
{
    std::vector<int> floors;
    for (const TowerZone& z : m_zones)
        if (z.room.stage == FireStage::Growth || z.room.stage == FireStage::FullyDeveloped)
            if (std::find(floors.begin(), floors.end(), z.room.floor) == floors.end())
                floors.push_back(z.room.floor);
    return int(floors.size());
}

float TowerFire::heat() const
{
    float h = 0.0f;
    for (const TowerZone& z : m_zones)
        h += isAlight(z.room) ? z.room.heat : 0.0f;
    return h;
}

bool TowerFire::hottest(glm::vec3& at) const
{
    float best = 0.0f;
    bool found = false;
    for (const TowerZone& z : m_zones)
        if (isAlight(z.room) && z.room.heat > best) {
            best = z.room.heat;
            at = z.face + z.normal * 0.5f;
            found = true;
        }
    return found;
}

int TowerFire::alarm() const
{
    // High-rise: any working fire is a still-and-box; more floors, more alarms.
    if (!burning())
        return 0;
    const int involved = zonesInvolved(), floors = floorsAlight();
    bool slab = false;
    for (const TowerZone& z : m_zones)
        slab = slab || z.slabDown;
    if (floors >= 3 || slab || involved >= 6)
        return 4;
    if (floors >= 2 || involved >= 3)
        return 3;
    if (involved >= 1 || std::any_of(m_zones.begin(), m_zones.end(), [](const TowerZone& z) { return z.room.stage == FireStage::Growth; }))
        return 2;
    return 1;
}

std::string TowerFire::save() const
{
    std::ostringstream f;
    f << "towerfire " << m_bx << " " << m_bz << " " << m_lot << " " << (m_riserOut ? 1 : 0) << " " << int(m_attack);
    for (size_t i = 0; i < m_zones.size(); ++i) {
        const TowerZone& z = m_zones[i];
        if (z.room.stage == FireStage::None && !z.stripped)
            continue;
        const int flags = (z.room.windowsOut ? 1 : 0) | (z.slabDown ? 2 : 0) | (z.stripped ? 4 : 0) | (z.sprinklers ? 8 : 0);
        char part[96];
        std::snprintf(part, sizeof part, " %zu:%d,%d,%d,%d,%d", i, int(z.room.stage), int(z.room.stageTime),
                      int(100.0f * z.room.fuel / std::max(z.room.fuelStart, 1.0f)), int(z.room.exposure), flags);
        f << part;
    }
    return f.str();
}

bool TowerFire::load(const std::string& text)
{
    std::istringstream in(text);
    std::string tag;
    uint64_t lot = 0;
    int bx = 0, bz = 0, riser = 0, attack = 0;
    if (!(in >> tag >> bx >> bz >> lot >> riser >> attack) || tag != "towerfire" || lot != m_lot)
        return false;
    m_riserOut = riser != 0;
    m_attack = float(attack);
    std::string part;
    while (in >> part) {
        size_t zi = 0;
        int stage = 0, t = 0, fuel = 0, exposure = 0, flags = 0;
        if (std::sscanf(part.c_str(), "%zu:%d,%d,%d,%d,%d", &zi, &stage, &t, &fuel, &exposure, &flags) != 6 || zi >= m_zones.size())
            continue;
        TowerZone& z = m_zones[zi];
        z.room.stage = FireStage(std::clamp(stage, 0, int(FireStage::Out)));
        z.room.stageTime = float(t);
        z.room.fuel = z.room.fuelStart * float(fuel) / 100.0f;
        z.room.exposure = float(exposure);
        z.room.windowsOut = flags & 1;
        z.slabDown = flags & 2;
        z.stripped = flags & 4;
        z.sprinklers = flags & 8;
        z.room.growTime = 300.0f;
    }
    return true;
}

} // namespace sandbox::destruction
