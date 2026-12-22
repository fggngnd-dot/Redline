#include "destruction/DestructionSystem.h"
#include "destruction/Blast.h"

#include "GroundMeshes.h"
#include "Pedestrians.h"
#include "Random.h"
#include "WorldMeshes.h"

#include <redline/Log.h>
#include <redline/Profiler.h>

#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::destruction {

using redline::physics::Layers::Moving;
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

float rectDistance(glm::vec2 p, glm::vec2 lo, glm::vec2 hi)
{
    const glm::vec2 d = glm::max(glm::max(lo - p, p - hi), glm::vec2(0.0f));
    return glm::length(d);
}

glm::vec3 referenceOf(const StructureSpec& s) { return {s.lo.x, s.baseY, s.lo.y}; }

} // namespace

DestructionSystem::DestructionSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world)
    : m_physics(physics), m_world(std::move(world)), m_glass(std::make_unique<GlassSystem>(m_world)),
      m_craters(std::make_unique<CraterSystem>(m_world)), m_facades(std::make_unique<FacadeDamage>(physics, m_world))
{
    // Breakable buildings come apart their own way; framed ones lose bays.
    m_facades->skipLot = [](const BlockPlan& plan, const Lot& lot) { return lotRemoved(lot.seed) || breakableBuilding(plan, lot, 0.0f, nullptr); };
    m_facades->paneGone = [this](uint64_t lot, const glm::vec3& inside, int pane, bool gone) { m_glass->setGone(lot, inside, pane, gone); };
    m_physics.allowContact = [this](const JPH::Body& a, const JPH::Body& b, const glm::vec3& point) { return allowContact(a, b, point); };
}

DestructionSystem::~DestructionSystem()
{
    m_physics.allowContact = nullptr;
    clear(false);
    if (!m_craters->craters().empty())
        m_world->setCraters({}); // the world outlives this game (tests run several)
}

void DestructionSystem::markDebris(JPH::BodyID id, bool debris)
{
    if (id.IsInvalid())
        return;
    const size_t i = id.GetIndex();
    if (i >= m_isDebris.size())
        m_isDebris.resize(i + 256, 0);
    m_isDebris[i] = debris ? 1 : 0;
}

void DestructionSystem::refreshZones()
{
    m_zones.clear();
    for (const LiveStructure& s : m_live) {
        const StructureSpec& sp = s.structure->spec();
        m_zones.push_back({{sp.lo.x - 1.0f, sp.lo.y - 1.0f, sp.hi.x + 1.0f, sp.hi.y + 1.0f}, sp.baseY, s.standing, s.rubbleBody});
    }
}

// Debris falling inside its own building's footprint passes through the
// city's static mesh above the ground there: that's the neighbours' cornices,
// roof edges and trim overhanging the lot line (and the odd sign), which
// would otherwise catch the falling floors. The ground, the street, cars,
// people, other debris and its own rubble all still stop it.
bool DestructionSystem::allowContact(const JPH::Body& a, const JPH::Body& b, const glm::vec3& point) const
{
    const auto debris = [&](const JPH::Body& x) {
        const size_t i = x.GetID().GetIndex();
        return i < m_isDebris.size() && m_isDebris[i];
    };
    if (extraContact && !extraContact(a, b, point))
        return false;
    if (!ghostBoxes.empty() && (a.IsStatic() || b.IsStatic()))
        for (const auto& g : ghostBoxes)
            if (point.x > g.first.x && point.x < g.second.x && point.z > g.first.z && point.z < g.second.z && point.y > g.first.y + 0.08f &&
                point.y < g.second.y + 0.05f)
                return false;
    const bool da = debris(a), db = debris(b);
    if (da == db)
        return true;
    const JPH::Body& other = da ? b : a;
    if (!other.IsStatic())
        return true;
    for (const Zone& z : m_zones) {
        if (point.x < z.rect.x || point.x > z.rect.z || point.z < z.rect.y || point.z > z.rect.w)
            continue;
        if (other.GetID() == z.standing || other.GetID() == z.rubble)
            return true;
        return point.y < z.baseY + 0.8f;
    }
    return true;
}

void DestructionSystem::removeBody(JPH::BodyID& id)
{
    if (!id.IsInvalid()) {
        markDebris(id, false);
        m_physics.removeAndDestroy(id);
    }
    id = JPH::BodyID();
}

void DestructionSystem::clear(bool rebuild)
{
    m_bulletSpots.clear();
    m_windHit.clear();
    for (Piece& p : m_pieces)
        removeBody(p.body);
    m_pieces.clear();
    for (LiveStructure& s : m_live) {
        removeBody(s.standing);
        removeBody(s.rubbleBody);
        if (rebuild) {
            setLotRemoved(s.structure->spec().id, false);
            requestRebuild(s);
        }
    }
    if (rebuild) {
        m_live.clear(), m_fireSince.clear();
        m_glass->clear();
        m_marks.clear();
        m_craters->clear();
        m_facades->clear();
        m_towerFires.clear();
        m_towerSince.clear();
    }
    refreshZones();
}

std::vector<DestructionSystem::Ruin> DestructionSystem::ruins() const
{
    std::vector<Ruin> out;
    for (size_t i = 0; i < m_live.size(); ++i) {
        const LiveStructure& ls = m_live[i];
        const Structure& st = *ls.structure;
        const StructureSpec& spec = st.spec();
        Ruin r;
        r.id = spec.id;
        r.lo = spec.lo;
        r.hi = spec.hi;
        r.baseY = spec.baseY;
        r.topY = spec.topY;
        r.floors = spec.floors;
        r.house = spec.house;
        r.standing = st.standingFraction();
        int up = 0, black = 0;
        float hurt = 0.0f;
        for (const Chunk& c : st.chunks())
            if (c.attached) {
                ++up;
                black += c.charred > 0.3f ? 1 : 0;
                hurt = std::max(hurt, c.damage);
            }
        r.charred = up ? float(black) / float(up) : 0.0f;
        bool falling = false;
        for (const Piece& p : m_pieces)
            falling |= p.structure == int(i);
        r.quiet = !falling && !(ls.fire && ls.fire->burning());
        r.damaged = r.standing < 0.995f || r.charred > 0.02f || hurt > 0.5f;
        out.push_back(r);
    }
    return out;
}

void DestructionSystem::removeRuin(uint64_t id, bool restore)
{
    for (size_t i = 0; i < m_live.size(); ++i) {
        if (m_live[i].structure->spec().id != id)
            continue;
        // Its falling pieces (none, if it was quiet) go with it; later structures' indices shift down.
        for (size_t k = 0; k < m_pieces.size();) {
            if (m_pieces[k].structure == int(i)) {
                removeBody(m_pieces[k].body);
                m_pieces.erase(m_pieces.begin() + std::ptrdiff_t(k));
                continue;
            }
            if (m_pieces[k].structure > int(i))
                --m_pieces[k].structure;
            ++k;
        }
        LiveStructure& s = m_live[i];
        removeBody(s.standing);
        removeBody(s.rubbleBody);
        setLotRemoved(id, !restore);
        requestRebuild(s);
        m_live.erase(m_live.begin() + std::ptrdiff_t(i));
        if (i < m_fireSince.size())
            m_fireSince.erase(m_fireSince.begin() + std::ptrdiff_t(i));
        refreshZones();
        return;
    }
    // Not woken (a loaded site, say): just the baked building.
    setLotRemoved(id, !restore);
}

bool DestructionSystem::owns(JPH::BodyID body) const
{
    for (const LiveStructure& s : m_live)
        if (s.standing == body || s.rubbleBody == body)
            return true;
    for (const Piece& p : m_pieces)
        if (p.body == body)
            return true;
    return false;
}

void DestructionSystem::requestRebuild(const LiveStructure& s)
{
    const World& w = *m_world;
    const StructureSpec& spec = s.structure->spec();
    const float cs = w.chunkSize();
    const int x0 = int(std::floor((spec.lo.x - 2.0f - w.origin().x) / cs)), x1 = int(std::floor((spec.hi.x + 2.0f - w.origin().x) / cs));
    const int z0 = int(std::floor((spec.lo.y - 2.0f - w.origin().y) / cs)), z1 = int(std::floor((spec.hi.y + 2.0f - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            m_rebuilds.push_back({x, z});
}

std::vector<redline::ChunkCoord> DestructionSystem::takeChunkRebuilds()
{
    for (const redline::ChunkCoord& c : m_facades->takeChunkRebuilds())
        if (std::find(m_rebuilds.begin(), m_rebuilds.end(), c) == m_rebuilds.end())
            m_rebuilds.push_back(c);
    for (const redline::ChunkCoord& c : m_craters->takeChunkRebuilds())
        if (std::find(m_rebuilds.begin(), m_rebuilds.end(), c) == m_rebuilds.end())
            m_rebuilds.push_back(c);
    return std::exchange(m_rebuilds, {});
}

namespace {
// Natural ground (a field, a park, the verge of a country road) rather than
// pavement (streets, sidewalks, lots in town).
bool soilAt(const World& w, glm::vec2 p)
{
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    const glm::vec2 local = p - (w.origin() + glm::vec2(float(bx), float(bz)) * w.pitch());
    const float rw = w.roadWidth();
    if (local.x < rw || local.y < rw) {
        const RoadKind k = local.x < rw && local.y < rw ? w.intersectionKind(bx, bz) : local.y < rw ? w.roadX(bx, bz) : w.roadZ(bx, bz);
        return k == RoadKind::None;
    }
    if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
        return true;
    const BlockKind kind = w.blockKind(bx, bz);
    return kind != BlockKind::Urban && kind != BlockKind::Landmark;
}
} // namespace

void DestructionSystem::blowCrater(const glm::vec3& centre, float tntKg)
{
    // What's straight under the charge: only the ground itself craters (not a
    // roof, a bridge deck or the El).
    const redline::physics::RayHit hit = m_physics.castRay(centre + glm::vec3(0.0f, 0.4f, 0.0f), centre - glm::vec3(0.0f, 3.0f, 0.0f), true);
    if (!hit.hit || hit.normal.y < 0.75f) {
        if (std::getenv("REDLINE_CRATER_LOG"))
            std::printf("crater: no ground under %.1f %.1f %.1f (hit %d, normal %.2f)\n", centre.x, centre.y, centre.z, int(hit.hit), hit.normal.y);
        return;
    }
    const World& w = *m_world;
    const glm::vec2 p{hit.point.x, hit.point.z};
    if (std::abs(hit.point.y - groundAt(w, p)) > w.settings().kerbHeight + 0.3f) {
        if (std::getenv("REDLINE_CRATER_LOG"))
            std::printf("crater: not the ground at %.1f %.1f (hit %.2f, ground %.2f)\n", p.x, p.y, hit.point.y, groundAt(w, p));
        return;
    }
    const float height = std::max(0.0f, centre.y - hit.point.y);
    const GroundCrater* c = m_craters->blast(hit.point, tntKg, height, soilAt(w, p));
    if (!c)
        return;
    char line[160];
    std::snprintf(line, sizeof line, "Destruction: a %.1f kg charge blew a crater %.1f m across, %.2f m deep (%s)", tntKg,
                  c->radius * 2.0f, c->depth, c->soil ? "soil" : "pavement");
    redline::log::info(line);
}
std::vector<DestructionEvent> DestructionSystem::takeEvents() { return std::exchange(m_events, {}); }

int DestructionSystem::wake(int bx, int bz, int lotIndex, const Lot& lot)
{
    for (size_t i = 0; i < m_live.size(); ++i)
        if (m_live[i].structure->spec().id == lot.seed)
            return int(i);
    if (m_live.size() >= 64)
        return -1;
    const BlockPlan plan = m_world->planBlock(bx, bz);
    StructureSpec spec;
    if (!breakableBuilding(plan, lot, m_world->settings().kerbHeight, &spec))
        return -1;
    redline::profile::Scope scope("destruction wake");
    LiveStructure s;
    s.bx = bx;
    s.bz = bz;
    s.lot = lotIndex;
    s.structure = std::make_unique<Structure>(std::move(spec));
    const auto& chunks = s.structure->chunks();
    s.hulls.reserve(chunks.size());
    for (const Chunk& c : chunks) {
        JPH::Array<JPH::Vec3> pts;
        // Corners pulled in a little: a piece that sits flush against the
        // building next door (or a neighbour chunk) mustn't start out
        // overlapping it, or the overlap pins it there.
        for (const glm::vec3& p : c.cell.corners()) {
            glm::vec3 d = p - c.centroid;
            const float len = glm::length(d);
            if (len > 0.08f)
                d *= (len - 0.03f) / len;
            pts.push_back(toJolt(d));
        }
        JPH::ConvexHullShapeSettings hs(pts, 0.015f);
        JPH::ShapeSettings::ShapeResult r = hs.Create();
        if (r.IsValid()) {
            s.hulls.push_back(r.Get());
        } else {
            glm::vec3 lo, hi;
            c.cell.bounds(lo, hi);
            const glm::vec3 half = glm::max((hi - lo) * 0.5f, glm::vec3(0.05f));
            s.hulls.push_back(new JPH::BoxShape(toJolt(half), 0.01f));
        }
    }
    setLotRemoved(lot.seed, true);
    requestRebuild(s);
    const StructureSpec& sp = s.structure->spec();
    m_events.push_back({DestructionEvent::Kind::Wake,
                        {(sp.lo.x + sp.hi.x) * 0.5f, sp.baseY, (sp.lo.y + sp.hi.y) * 0.5f}, 1.0f, StructMat::Brick});
    char line[160];
    std::snprintf(line, sizeof line, "Destruction: woke a %s at %.0f, %.0f (%zu pieces, %zu bonds)", sp.house ? "house" : "walk-up",
                  (sp.lo.x + sp.hi.x) * 0.5f, (sp.lo.y + sp.hi.y) * 0.5f, s.structure->chunks().size(), s.structure->bonds().size());
    redline::log::info(line);
    m_live.push_back(std::move(s));
    refreshZones();
    return int(m_live.size() - 1);
}

int DestructionSystem::wakeNear(const glm::vec3& point, float reach)
{
    const World& w = *m_world;
    const glm::vec2 p{point.x, point.z};
    int bestBx = 0, bestBz = 0, bestLot = -1;
    Lot best{};
    float bestD = reach;
    const int bx0 = w.blockX(p.x - reach - 2.0f), bx1 = w.blockX(p.x + reach + 2.0f);
    const int bz0 = w.blockZ(p.y - reach - 2.0f), bz1 = w.blockZ(p.y + reach + 2.0f);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& lot = plan.lots[i];
                const float d = rectDistance(p, {lot.x0, lot.z0}, {lot.x1, lot.z1});
                if (d > bestD || !breakableBuilding(plan, lot, 0.0f, nullptr))
                    continue;
                bestD = d;
                bestBx = bx;
                bestBz = bz;
                bestLot = int(i);
                best = lot;
            }
        }
    if (bestLot < 0)
        return -1;
    return wake(bestBx, bestBz, bestLot, best);
}

void DestructionSystem::blast(const glm::vec3& centre, float radius, float strength, bool highExplosive)
{
    (void)strength;
    // Callers speak in the old radius/strength; the damage goes by the charge
    // that radius stands for (a car's fuel ~2.5 kg TNT at the default 9 m).
    // A fuel-air deflagration has a slow pressure rise and a short reach: its
    // TNT equivalence far out is a small fraction of what it does close in.
    const float kg = chargeForRadius(radius);
    blastCharge(centre, kg, highExplosive ? kg : kg * kDeflagrationGlass);
}

int DestructionSystem::wakeByBlast(const glm::vec3& centre, float tntKg, int maxWakes)
{
    if (tntKg <= 0.0f || maxWakes <= 0)
        return 0;
    const World& w = *m_world;
    const glm::vec2 p{centre.x, centre.z};
    // Further than this the walls of a house shrug it off (glass is another matter).
    const float reach = rangeForKpa(tntKg, kWakeKpa);
    struct Candidate {
        float d;
        int bx, bz, lot;
        Lot l;
    };
    std::vector<Candidate> found;
    const int bx0 = w.blockX(p.x - reach - 2.0f), bx1 = w.blockX(p.x + reach + 2.0f);
    const int bz0 = w.blockZ(p.y - reach - 2.0f), bz1 = w.blockZ(p.y + reach + 2.0f);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& lot = plan.lots[i];
                if (rectDistance(p, {lot.x0, lot.z0}, {lot.x1, lot.z1}) > reach || lotRemoved(lot.seed))
                    continue;
                StructureSpec spec;
                if (!breakableBuilding(plan, lot, w.settings().kerbHeight, &spec))
                    continue;
                // The walls themselves, and the height: a charge on a roof
                // three storeys up reaches the ground-floor walls less.
                const float dxz = rectDistance(p, spec.lo, spec.hi);
                const float top = spec.baseY + float(std::max(spec.floors, 1)) * (spec.house ? 2.8f : 3.4f);
                const float dy = centre.y < spec.baseY ? spec.baseY - centre.y : (centre.y > top ? centre.y - top : 0.0f);
                const float d = std::sqrt(dxz * dxz + dy * dy);
                if (d <= reach)
                    found.push_back({d, bx, bz, int(i), lot});
            }
        }
    std::sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) { return a.d < b.d; });
    int woke = 0;
    for (const Candidate& c : found) {
        if (woke >= maxWakes)
            break;
        if (wake(c.bx, c.bz, c.lot, c.l) >= 0)
            ++woke;
    }
    return woke;
}

namespace {
// The charge whose blast at `distance` m is `kpa` (for putting a pressure on something).
float chargeForKpaAt(float kpa, float distance)
{
    float lo = 1e-3f, hi = 2e4f;
    for (int i = 0; i < 40; ++i) {
        const float mid = std::sqrt(lo * hi);
        (overpressureKpa(mid, distance) < kpa ? lo : hi) = mid;
    }
    return std::sqrt(lo * hi);
}
} // namespace

int DestructionSystem::windDamage(const glm::vec3& centre, float radius, float windSpeed, const glm::vec3& translation)
{
    if (windSpeed < 29.0f || radius <= 0.0f)
        return 0; // under EF0 nothing breaks
    // Glass: the wind's stagnation pressure on a windward pane, q = 0.5 rho v^2
    // times a gust/pressure coefficient (~1.6 at corners), plus what it throws.
    const float qKpa = 0.5f * 1.2f * windSpeed * windSpeed * 1.6f / 1000.0f;
    // The equivalent charge is what gives that pressure at the path's edge;
    // past ~1.5 radii (thrown debris) the wind breaks nothing, so the front
    // stops there instead of carrying a 400 kg blast's reach across the city.
    m_glass->blast(centre, chargeForKpaAt(qKpa, std::max(radius, 1.0f)), std::max(radius, 1.0f) * 1.5f);
    if (windSpeed < 38.0f)
        return 0;
    const World& w = *m_world;
    const glm::vec2 p{centre.x, centre.z};
    int woke = 0;
    for (int bz = w.blockZ(p.y - radius); bz <= w.blockZ(p.y + radius); ++bz)
        for (int bx = w.blockX(p.x - radius); bx <= w.blockX(p.x + radius); ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& lot = plan.lots[i];
                if (rectDistance(p, {lot.x0, lot.z0}, {lot.x1, lot.z1}) > radius)
                    continue;
                auto last = m_windHit.find(lot.seed);
                if (last != m_windHit.end() && m_windClock - last->second < 2.0f)
                    continue;
                StructureSpec spec;
                if (!breakableBuilding(plan, lot, w.settings().kerbHeight, &spec))
                    continue;
                m_windHit[lot.seed] = m_windClock;
                int index = -1;
                for (size_t k = 0; k < m_live.size(); ++k)
                    if (m_live[k].structure->spec().id == lot.seed)
                        index = int(k);
                if (index < 0 && !lotRemoved(lot.seed)) {
                    if (woke >= 2)
                        continue; // (the rest on the next call: waking costs a few ms each)
                    index = wake(bx, bz, int(i), lot);
                    if (index >= 0)
                        ++woke;
                }
                if (index < 0)
                    continue;
                Structure& st = *m_live[size_t(index)].structure;
                const glm::vec3 mid{(spec.lo.x + spec.hi.x) * 0.5f, spec.baseY, (spec.lo.y + spec.hi.y) * 0.5f};
                // The wind here: round the centre counter-clockwise, plus the storm's travel.
                glm::vec3 r = mid - centre;
                r.y = 0.0f;
                const float rl = glm::length(r);
                const glm::vec3 around = rl > 0.1f ? glm::vec3(-r.z, 0.0f, r.x) / rl : glm::vec3(1, 0, 0);
                const glm::vec3 wind = around * windSpeed + glm::vec3(translation.x, 0.0f, translation.z);
                const float v = glm::length(wind);
                const glm::vec3 dir = v > 0.1f ? wind / v : around;
                // Roof first: uplift peels the sheathing, then the whole roof
                // goes (a pitched roof's panels; a flat roof's top deck).
                float topSlab = -1e9f;
                for (const Chunk& ch : st.chunks())
                    if (spec.elements[size_t(ch.element)].role == "slab")
                        topSlab = std::max(topSlab, ch.centroid.y);
                const float roofShare = std::clamp((v - 38.0f) / 14.0f, 0.15f, 1.0f);
                // Walls from EF3: the windward face first, the whole house by EF4-5.
                const float windward = std::clamp((v - 58.0f) / 22.0f, 0.0f, 1.0f);
                const float leeward = std::clamp((v - 72.0f) / 20.0f, 0.0f, 1.0f);
                uint32_t seed = uint32_t(lot.seed ^ (lot.seed >> 32)) ^ uint32_t(m_windClock * 977.0f);
                auto roll = [&]() {
                    seed = seed * 1664525u + 1013904223u;
                    return float(seed >> 8) / float(1u << 24);
                };
                const glm::vec3 throwRoof = dir * (v * 0.35f) + glm::vec3(0.0f, 3.0f + v * 0.08f, 0.0f);
                for (size_t c = 0; c < st.chunks().size(); ++c) {
                    const Chunk& ch = st.chunks()[c];
                    if (!ch.attached)
                        continue;
                    const std::string& role = spec.elements[size_t(ch.element)].role;
                    const bool roof = role == "roof" || (role == "slab" && ch.centroid.y > topSlab - 0.4f && !spec.house);
                    if (roof) {
                        if (roll() < roofShare)
                            st.smash(int(c), throwRoof);
                        continue;
                    }
                    if (windward <= 0.0f || (role != "wall" && role != "column" && role != "partition"))
                        continue;
                    const bool facing = glm::dot(glm::vec3(ch.centroid.x - mid.x, 0.0f, ch.centroid.z - mid.z), dir) < 0.0f;
                    if (roll() < (facing ? windward : leeward) * 0.6f)
                        st.smash(int(c), dir * (v * 0.18f) + glm::vec3(0.0f, 1.0f, 0.0f));
                }
                st.settle();
            }
        }
    return woke;
}

void DestructionSystem::blastCharge(const glm::vec3& centre, float tntKg, float glassKg)
{
    if (tntKg <= 0.0f)
        return;
    const glm::vec2 p{centre.x, centre.z};
    m_glass->blast(centre, glassKg < 0.0f ? tntKg : glassKg);
    const bool highExplosive = glassKg < 0.0f || glassKg >= tntKg;
    // Framed buildings lose the bays facing it (a fuel blast's slow push: about a sixth as hard).
    const size_t woundsBefore = m_facades->wounds().size();
    m_facades->blast(centre, highExplosive ? tntKg : tntKg * 0.16f);
    {
        // The rooms the fireball got into catch (some of them: it's quick, and
        // much of what it reaches is hard surfaces); a framed building's
        // sprinkler pipes in the blown bays are broken either way.
        const float catchReach = tntKg >= 2.0f ? rangeForKpa(tntKg, 120.0f) : 0.0f;
        const std::vector<FacadeWound>& all = m_facades->wounds();
        std::vector<uint64_t> lots;
        for (size_t k = std::min(woundsBefore, all.size()); k < all.size(); ++k)
            if (std::find(lots.begin(), lots.end(), all[k].lot) == lots.end())
                lots.push_back(all[k].lot);
        for (uint64_t lotSeed : lots) {
            std::vector<int> panes;
            for (const FacadeWound& wd : all)
                if (wd.lot == lotSeed)
                    panes.push_back(wd.pane);
            for (TowerFire& t : m_towerFires)
                if (t.lot() == lotSeed)
                    t.blastDamage(panes);
            for (size_t k = std::min(woundsBefore, all.size()); k < all.size(); ++k) {
                const FacadeWound& wd = all[k];
                if (wd.lot != lotSeed || glm::length(wd.centre - centre) > catchReach || (wd.seed % 100u) >= 30u)
                    continue;
                const int t = towerFireNear(wd.centre - wd.normal * 1.0f, 1.0f);
                if (t >= 0) {
                    m_towerFires[size_t(t)].blastDamage(panes);
                    m_towerFires[size_t(t)].ignite(wd.centre - wd.normal * 1.0f, true);
                }
            }
        }
    }
    // Marks on whatever's round it, cast before anything wakes (waking takes
    // the chunk's collision away until it's rebuilt), then cleared off the
    // buildings now coming apart.
    m_marks.onLiveBuilding = [this](const glm::vec3& q) {
        for (const LiveStructure& s : m_live) {
            const StructureSpec& sp = s.structure->spec();
            if (q.x > sp.lo.x - 0.6f && q.x < sp.hi.x + 0.6f && q.z > sp.lo.y - 0.6f && q.z < sp.hi.y + 0.6f && q.y > sp.baseY - 0.2f)
                return true;
        }
        return m_facades->inHole(q); // (no soot on a wall that's gone)
    };
    m_marks.blast(centre, tntKg, glassKg < 0.0f || glassKg >= tntKg,
                  [this](const glm::vec3& a, const glm::vec3& b) { return m_physics.castRay(a, b, true); });
    wakeByBlast(centre, tntKg);
    m_marks.prune();
    if (glassKg < 0.0f || glassKg >= tntKg)
        blowCrater(centre, tntKg); // high explosive (a fuel fireball pushes, it doesn't dig)
    const float reach = rangeForKpa(tntKg, kPlasterCracks);
    // Close enough to a charge of some size, the fireball gets inside.
    const float igniteReach = tntKg >= 0.5f ? rangeForKpa(tntKg, kIgniteKpa) : 0.0f;
    for (LiveStructure& s : m_live) {
        const StructureSpec& sp = s.structure->spec();
        const float d = rectDistance(p, sp.lo, sp.hi);
        if (d > reach)
            continue;
        s.structure->blastCharge(centre, tntKg);
        if (d < igniteReach) {
            if (!s.fire)
                s.fire = std::make_unique<BuildingFire>(*s.structure);
            s.fire->timeScale = fireTimeScale;
            s.fire->ignite(centre, true);
        }
    }
}

int DestructionSystem::igniteNear(const glm::vec3& point, float reach, bool accelerant)
{
    const int i = wakeNear(point, reach);
    if (i < 0) {
        // A framed building: its zone at that point, else the street-level one nearest it.
        const int t = towerFireNear(point, reach);
        if (t < 0)
            return -1;
        TowerFire& f = m_towerFires[size_t(t)];
        f.timeScale = fireTimeScale;
        if (!f.ignite(point, accelerant)) {
            int best = -1;
            float bestD = 1e9f;
            for (size_t k = 0; k < f.zones().size(); ++k)
                if (f.zones()[k].room.floor == 0) {
                    const float d = glm::length(f.zones()[k].face - point);
                    if (d < bestD)
                        bestD = d, best = int(k);
                }
            f.igniteZone(best, accelerant);
        }
        return kTowerFire + t;
    }
    LiveStructure& s = m_live[size_t(i)];
    if (!s.fire)
        s.fire = std::make_unique<BuildingFire>(*s.structure);
    s.fire->timeScale = fireTimeScale;
    if (!s.fire->ignite(point, accelerant)) {
        // Outside it (a car burning against the wall): the nearest ground-floor room.
        const StructureSpec& sp = s.structure->spec();
        const glm::vec3 in{std::clamp(point.x, sp.lo.x + 1.5f, sp.hi.x - 1.5f), sp.baseY + 1.0f,
                           std::clamp(point.z, sp.lo.y + 1.5f, sp.hi.y - 1.5f)};
        s.fire->ignite(in, accelerant);
    }
    return i;
}

int DestructionSystem::towerFireNear(const glm::vec3& point, float reach)
{
    const World& w = *m_world;
    const glm::vec2 p{point.x, point.z};
    int bestBx = 0, bestBz = 0;
    size_t bestLot = 0;
    float bestD = reach;
    bool found = false;
    for (int bz = w.blockZ(p.y - reach); bz <= w.blockZ(p.y + reach); ++bz)
        for (int bx = w.blockX(p.x - reach); bx <= w.blockX(p.x + reach); ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t i = 0; i < plan.lots.size(); ++i) {
                const Lot& lot = plan.lots[i];
                const float d = rectDistance(p, {lot.x0, lot.z0}, {lot.x1, lot.z1});
                if (d > bestD || lot.house || lot.ownBuilding() || lot.utility || lot.place != PlaceId::None || lotRemoved(lot.seed) ||
                    breakableBuilding(plan, lot, 0.0f, nullptr))
                    continue;
                bestD = d, bestBx = bx, bestBz = bz, bestLot = i, found = true;
            }
        }
    if (!found)
        return -1;
    const BlockPlan plan = w.planBlock(bestBx, bestBz);
    const Lot& lot = plan.lots[bestLot];
    for (size_t i = 0; i < m_towerFires.size(); ++i)
        if (m_towerFires[i].lot() == lot.seed)
            return int(i);
    TowerFire f(plan, lot, w.settings().kerbHeight);
    if (!f.valid())
        return -1;
    if (m_towerFires.size() >= 48) {
        // Forget the longest-out one.
        for (size_t i = 0; i < m_towerFires.size(); ++i)
            if (!m_towerFires[i].burning()) {
                m_towerFires.erase(m_towerFires.begin() + std::ptrdiff_t(i));
                m_towerSince.erase(m_towerSince.begin() + std::ptrdiff_t(i));
                break;
            }
        if (m_towerFires.size() >= 48)
            return -1;
    }
    f.timeScale = fireTimeScale;
    // A blast that opened the building up has already broken its pipes.
    std::vector<int> panes;
    for (const FacadeWound& wd : m_facades->wounds())
        if (wd.lot == lot.seed)
            panes.push_back(wd.pane);
    if (!panes.empty())
        f.blastDamage(panes);
    m_towerFires.push_back(std::move(f));
    m_towerSince.push_back(0.0f);
    char line[160];
    std::snprintf(line, sizeof line, "Tower fire: lot %llu, %zu zones on %d floors, sprinklers %s", (unsigned long long)lot.seed,
                  m_towerFires.back().zones().size(), m_towerFires.back().floors(), m_towerFires.back().sprinklersWorking() ? "working" : "none");
    redline::log::info(line);
    return int(m_towerFires.size() - 1);
}

int DestructionSystem::igniteTower(const glm::vec3& point, float reach, int floor, bool accelerant)
{
    const int t = towerFireNear(point, reach);
    if (t < 0)
        return -1;
    TowerFire& f = m_towerFires[size_t(t)];
    f.timeScale = fireTimeScale;
    int best = -1;
    float bestD = 1e9f;
    for (size_t k = 0; k < f.zones().size(); ++k)
        if (f.zones()[k].room.floor == std::min(floor, f.floors() - 1)) {
            const float d = glm::length(f.zones()[k].face - point);
            if (d < bestD)
                bestD = d, best = int(k);
        }
    f.igniteZone(best, accelerant);
    return t;
}

void DestructionSystem::stepTowerFires(float dt)
{
    using K = DestructionEvent::Kind;
    const World& w = *m_world;
    for (size_t i = 0; i < m_towerFires.size(); ++i) {
        TowerFire& f = m_towerFires[i];
        f.timeScale = fireTimeScale;
        f.step(dt);
        if (f.burning())
            m_towerSince[i] += dt;
        for (const FireEvent& e : f.takeEvents()) {
            const TowerZone& z = f.zones()[size_t(e.room)];
            switch (e.kind) {
            case FireEvent::Kind::Ignite: m_events.push_back({K::FireStart, e.position, 1.0f, StructMat::Concrete}); break;
            case FireEvent::Kind::SmokeAlarm: m_events.push_back({K::SmokeAlarm, e.position, 1.0f, StructMat::Concrete}); break;
            case FireEvent::Kind::Flashover: m_events.push_back({K::Flashover, e.position, 1.0f, StructMat::Concrete}); break;
            case FireEvent::Kind::WindowOut:
                for (const TowerWindow& win : z.windows) {
                    m_glass->strike(win.centre, 0.3f, win.centre - win.out * 2.0f);
                    m_events.push_back({K::GlassOut, win.centre, 1.0f, StructMat::Concrete});
                    // Soot up the wall over it, where the flames lick.
                    BlastMark m;
                    m.position = win.centre + glm::vec3(0.0f, win.size.y * 0.5f + 0.7f, 0.0f) + win.out * 0.04f;
                    m.normal = win.out;
                    m.size = std::max(win.size.x * 1.7f, 1.8f);
                    m.kind = MarkKind::Scorch;
                    m.tint = glm::vec3(0.12f, 0.11f, 0.1f);
                    m_marks.addMark(m);
                }
                break;
            case FireEvent::Kind::Out: m_events.push_back({K::FireOut, e.position, 1.0f, StructMat::Concrete}); break;
            default: break;
            }
        }
        for (const SlabFailure& sf : f.takeSlabFailures()) {
            const BlockPlan plan = w.planBlock(f.bx(), f.bz());
            for (const Lot& lot : plan.lots)
                if (lot.seed == f.lot()) {
                    const TowerZone& z = f.zones()[size_t(sf.zone)];
                    const int n = m_facades->woundPanes(plan, lot, z.bays, true);
                    const float width = glm::length(glm::vec2(z.room.hi.x - z.room.lo.x, z.room.hi.z - z.room.lo.z));
                    m_events.push_back({K::Collapse, sf.position, std::max(width, 6.0f), StructMat::Concrete});
                    m_events.push_back({K::Land, sf.position - glm::vec3(0.0f, z.room.hi.y - z.room.lo.y, 0.0f), 40000.0f, StructMat::Concrete});
                    char line[160];
                    std::snprintf(line, sizeof line, "Tower fire: the floor over zone %d (storey %d) fell in after %.0f min of full fire; %d bays open",
                                  sf.zone, z.room.floor, z.room.exposure / 60.0f, n);
                    redline::log::info(line);
                    break;
                }
        }
    }
}

std::vector<FireSite> DestructionSystem::fireSites() const
{
    std::vector<FireSite> out;
    for (size_t i = 0; i < m_live.size(); ++i) {
        const LiveStructure& s = m_live[i];
        if (!s.fire)
            continue;
        const StructureSpec& sp = s.structure->spec();
        FireSite f;
        f.id = sp.id;
        f.centre = {(sp.lo.x + sp.hi.x) * 0.5f, sp.baseY, (sp.lo.y + sp.hi.y) * 0.5f};
        f.halfSize = (sp.hi - sp.lo) * 0.5f;
        f.burning = s.fire->burning();
        if (!s.fire->hottest(f.hottest))
            f.hottest = f.centre + glm::vec3(0.0f, 2.0f, 0.0f);
        f.alarm = s.fire->alarm();
        f.house = sp.house;
        f.floors = sp.floors;
        f.roomsInvolved = s.fire->roomsInvolved();
        f.heat = s.fire->heat();
        f.since = i < m_fireSince.size() ? m_fireSince[i] : 0.0f;
        out.push_back(f);
    }
    for (size_t i = 0; i < m_towerFires.size(); ++i) {
        const TowerFire& t = m_towerFires[i];
        if (!t.burning())
            continue;
        FireSite f;
        f.id = t.lot();
        f.centre = t.centre();
        f.halfSize = t.halfSize();
        f.burning = true;
        if (!t.hottest(f.hottest))
            f.hottest = f.centre + glm::vec3(0.0f, 2.0f, 0.0f);
        f.alarm = t.alarm();
        f.house = false;
        f.floors = t.floors();
        f.roomsInvolved = t.zonesInvolved();
        f.heat = t.heat();
        f.since = m_towerSince[i];
        out.push_back(f);
    }
    return out;
}

void DestructionSystem::hose(uint64_t id, const glm::vec3& point, float dt)
{
    for (LiveStructure& s : m_live)
        if (s.fire && s.structure->spec().id == id)
            s.fire->hose(point, dt);
    for (TowerFire& t : m_towerFires)
        if (t.lot() == id)
            t.hose(point, dt);
}

void DestructionSystem::carImpact(const glm::vec3& point, float speed, float mass, const glm::vec3& direction)
{
    if (speed < 8.0f)
        return;
    const float energy = 0.5f * mass * speed * speed;
    const glm::vec2 p{point.x, point.z};
    bool hit = false;
    for (LiveStructure& s : m_live) {
        const StructureSpec& sp = s.structure->spec();
        if (rectDistance(p, sp.lo, sp.hi) < 1.0f) {
            s.structure->impact(point, energy, direction);
            hit = true;
        }
    }
    if (!hit && speed >= 11.0f) {
        const int i = wakeNear(point, 1.2f);
        if (i >= 0)
            m_live[size_t(i)].structure->impact(point, energy, direction);
    }
}

void DestructionSystem::bulletHit(const glm::vec3& point, const glm::vec3& direction, float damage, const glm::vec3& from)
{
    if (damage <= 0.0f)
        return;
    // A round through a window takes the pane (any building).
    m_glass->strike(point, 0.04f, glm::length(from) > 0.0f ? from : point - direction * 10.0f);
    const glm::vec2 p{point.x, point.z};
    bool live = false;
    for (LiveStructure& s : m_live) {
        const StructureSpec& sp = s.structure->spec();
        if (rectDistance(p, sp.lo, sp.hi) < 0.3f) {
            s.structure->impact(point, damage * 120.0f, direction);
            live = true;
        }
    }
    if (live)
        return;
    // Still standing whole: add it up where the rounds are going in.
    BulletSpot* spot = nullptr;
    for (BulletSpot& b : m_bulletSpots)
        if (glm::length(b.point - point) < 1.5f) {
            spot = &b;
            break;
        }
    if (!spot) {
        if (m_bulletSpots.size() >= 32)
            m_bulletSpots.erase(m_bulletSpots.begin());
        m_bulletSpots.push_back({point, 0.0f, 0.0f});
        spot = &m_bulletSpots.back();
    }
    spot->damage += damage;
    spot->age = 0.0f;
    if (spot->damage < kBurstWakeDamage)
        return;
    const glm::vec3 at = spot->point;
    spot->damage = 0.0f;
    const int i = wakeNear(at, 0.6f);
    if (i >= 0)
        m_live[size_t(i)].structure->impact(point, damage * 120.0f * 6.0f, direction); // the burst's work, all at once
}

int DestructionSystem::demolishNear(const glm::vec3& point, float reach, float fraction)
{
    const int index = wakeNear(point, reach);
    if (index < 0)
        return -1;
    Structure& st = *m_live[size_t(index)].structure;
    const StructureSpec& sp = st.spec();
    std::vector<std::pair<float, int>> ground;
    for (size_t i = 0; i < st.chunks().size(); ++i) {
        const Chunk& c = st.chunks()[i];
        const std::string& role = sp.elements[size_t(c.element)].role;
        if (!c.attached || c.centroid.y > sp.baseY + (sp.house ? 2.6f : 3.8f))
            continue;
        if (role != "wall" && role != "column" && role != "partition")
            continue;
        ground.push_back({glm::length(glm::vec2(c.centroid.x - point.x, c.centroid.z - point.z)), int(i)});
    }
    std::sort(ground.begin(), ground.end());
    const size_t n = size_t(std::ceil(float(ground.size()) * std::clamp(fraction, 0.0f, 1.0f)));
    for (size_t k = 0; k < n && k < ground.size(); ++k) {
        const Chunk& c = st.chunks()[size_t(ground[k].second)];
        const glm::vec3 out = glm::normalize(glm::vec3(c.centroid.x - point.x, 0.5f, c.centroid.z - point.z) + glm::vec3(1e-4f));
        // Charges cut the ground-floor supports: most of each is ground to
        // dust and grit (it shows as the dust cloud), the rest is thrown.
        st.smash(ground[k].second, out * 4.0f, (k % 4) != 0);
    }
    st.settle();
    return index;
}

void DestructionSystem::goLive(LiveStructure& s)
{
    s.live = true;
    s.standingDirty = true;
}

void DestructionSystem::rebuildStanding(LiveStructure& s)
{
    s.standingDirty = false;
    removeBody(s.standing);
    const auto& chunks = s.structure->chunks();
    const glm::vec3 ref = referenceOf(s.structure->spec());
    JPH::StaticCompoundShapeSettings settings;
    size_t n = 0;
    for (size_t i = 0; i < chunks.size(); ++i)
        if (chunks[i].attached) {
            settings.AddShape(toJolt(chunks[i].centroid - ref), JPH::Quat::sIdentity(), s.hulls[i]);
            ++n;
        }
    if (n == 0)
        return;
    JPH::ShapeSettings::ShapeResult r = settings.Create();
    if (!r.IsValid()) {
        redline::log::error("Destruction: standing compound failed: " + std::string(r.GetError().c_str()));
        return;
    }
    s.standing = m_physics.addStatic(r.Get(), ref);
}

void DestructionSystem::rebuildRubble(LiveStructure& s)
{
    s.rubbleDirty = false;
    removeBody(s.rubbleBody);
    if (s.rubble.empty())
        return;
    const glm::vec3 ref = referenceOf(s.structure->spec());
    JPH::StaticCompoundShapeSettings settings;
    for (const Settled& r : s.rubble)
        settings.AddShape(toJolt(r.position - ref), toJolt(r.rotation), s.hulls[size_t(r.chunk)]);
    JPH::ShapeSettings::ShapeResult res = settings.Create();
    if (res.IsValid())
        s.rubbleBody = m_physics.addStatic(res.Get(), ref);
}

void DestructionSystem::heapRubble(LiveStructure& s)
{
    const Structure& st = *s.structure;
    const StructureSpec& sp = st.spec();
    const glm::vec2 mid = (sp.lo + sp.hi) * 0.5f;
    s.rubble.clear();
    for (size_t i = 0; i < st.chunks().size(); ++i) {
        const Chunk& c = st.chunks()[i];
        if (c.attached || c.volume < kSmallChunk)
            continue;
        Random r(hashOf(sp.id, 501, int(i)));
        glm::vec2 xz{c.centroid.x, c.centroid.z};
        xz += (xz - mid) * r.range(0.05f, 0.35f) + glm::vec2(r.range(-0.7f, 0.7f), r.range(-0.7f, 0.7f));
        const float heightIn = std::clamp((c.centroid.y - sp.baseY) / std::max(sp.topY - sp.baseY, 1.0f), 0.0f, 1.0f);
        Settled set;
        set.chunk = int(i);
        set.position = {xz.x, sp.baseY + c.radius * 0.45f + r.range(0.0f, 0.9f) * (1.0f - heightIn * 0.5f), xz.y};
        set.rotation = glm::normalize(glm::quat(r.range(-1.0f, 1.0f), r.range(-1.0f, 1.0f), r.range(-1.0f, 1.0f), r.range(0.2f, 1.0f)));
        s.rubble.push_back(set);
    }
    s.rubbleDirty = true;
    s.version++;
}

void DestructionSystem::spawnPiece(int structure, const std::vector<int>& chunks, const glm::vec3& velocity, bool single)
{
    LiveStructure& s = m_live[size_t(structure)];
    const auto& all = s.structure->chunks();
    while (m_pieces.size() >= kMaxPieces) {
        settlePiece(0); // the oldest freezes where it is
        ++m_stats.frozenForBudget;
    }
    Piece p;
    p.structure = structure;
    p.chunks = chunks;
    glm::vec3 origin(0.0f);
    for (int c : chunks) {
        origin += all[size_t(c)].centroid * all[size_t(c)].mass;
        p.mass += all[size_t(c)].mass;
    }
    origin /= std::max(p.mass, 1e-3f);
    if (single || chunks.size() == 1)
        origin = all[size_t(chunks[0])].centroid;
    JPH::Ref<JPH::Shape> shape;
    if (chunks.size() == 1) {
        shape = s.hulls[size_t(chunks[0])];
    } else {
        JPH::StaticCompoundShapeSettings settings;
        for (int c : chunks)
            settings.AddShape(toJolt(all[size_t(c)].centroid - origin), JPH::Quat::sIdentity(), s.hulls[size_t(c)]);
        JPH::ShapeSettings::ShapeResult r = settings.Create();
        if (!r.IsValid())
            return;
        shape = r.Get();
    }
    for (int c : chunks) {
        p.offsets.push_back(all[size_t(c)].centroid - origin);
        p.radius = std::max(p.radius, glm::length(all[size_t(c)].centroid - origin) + all[size_t(c)].radius);
    }
    p.body = m_physics.addDynamic(shape.GetPtr(), origin, glm::quat(1, 0, 0, 0), p.mass, 0.85f, 0.05f, Moving);
    markDebris(p.body, true);
    JPH::BodyInterface& bi = m_physics.bodies();
    bi.SetLinearVelocity(p.body, toJolt(velocity));
    p.previous = p.current = origin;
    ++m_stats.bodiesAddedThisStep;
    m_pieces.push_back(std::move(p));
    m_stats.piecesPeak = std::max(m_stats.piecesPeak, m_pieces.size());
}

void DestructionSystem::settlePiece(size_t index)
{
    Piece& p = m_pieces[index];
    LiveStructure& s = m_live[size_t(p.structure)];
    for (size_t k = 0; k < p.chunks.size(); ++k) {
        Settled set;
        set.chunk = p.chunks[k];
        set.position = p.current + p.currentRot * p.offsets[k];
        set.rotation = p.currentRot;
        s.rubble.push_back(set);
    }
    s.rubbleDirty = true;
    s.version++;
    removeBody(p.body);
    m_pieces.erase(m_pieces.begin() + std::ptrdiff_t(index));
}

void DestructionSystem::shatter(size_t index)
{
    Piece p = std::move(m_pieces[index]);
    m_pieces.erase(m_pieces.begin() + std::ptrdiff_t(index));
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(p.body));
    const glm::vec3 w = toGlm(bi.GetAngularVelocity(p.body));
    removeBody(p.body);
    LiveStructure& s = m_live[size_t(p.structure)];
    const auto& all = s.structure->chunks();
    m_events.push_back({DestructionEvent::Kind::Land, p.current, p.mass, all[size_t(p.chunks[0])].mat});
    for (size_t k = 0; k < p.chunks.size(); ++k) {
        const int c = p.chunks[k];
        const glm::vec3 pos = p.current + p.currentRot * p.offsets[k];
        if (all[size_t(c)].volume < kSmallChunk || m_pieces.size() >= kMaxPieces) {
            // Too small or over budget: it comes to rest right here.
            s.rubble.push_back({c, pos, p.currentRot});
            s.rubbleDirty = true;
            continue;
        }
        Random r(hashOf(s.structure->spec().id, 611, c));
        const glm::vec3 spread = glm::vec3(r.range(-1.0f, 1.0f), r.range(0.0f, 0.8f), r.range(-1.0f, 1.0f)) * 1.2f;
        const glm::vec3 vel = (v + glm::cross(w, pos - p.current)) * 0.55f + spread;
        JPH::Ref<JPH::Shape> shape = s.hulls[size_t(c)];
        Piece q;
        q.structure = p.structure;
        q.chunks = {c};
        q.offsets = {glm::vec3(0.0f)};
        q.mass = all[size_t(c)].mass;
        q.radius = all[size_t(c)].radius;
        q.body = m_physics.addDynamic(shape.GetPtr(), pos, p.currentRot, q.mass, 0.85f, 0.05f, Moving);
        markDebris(q.body, true);
        bi.SetLinearVelocity(q.body, toJolt(vel));
        q.previous = q.current = pos;
        q.previousRot = q.currentRot = p.currentRot;
        q.age = 0.2f; // already landed once
        ++m_stats.bodiesAddedThisStep;
        m_pieces.push_back(std::move(q));
    }
    s.version++;
    m_stats.piecesPeak = std::max(m_stats.piecesPeak, m_pieces.size());
}

void DestructionSystem::handleEvents(int index)
{
    LiveStructure& s = m_live[size_t(index)];
    StructureEvents ev = s.structure->takeEvents();
    const auto& all = s.structure->chunks();
    const StructMat main = s.structure->spec().elements.empty() ? StructMat::Brick : s.structure->spec().elements[0].mat;
    for (size_t i = 0; i < ev.creaking.size() && i < 6; ++i)
        m_events.push_back({DestructionEvent::Kind::Creak, ev.creaking[i], 1.0f, main});
    for (size_t i = 0; i < ev.snapped.size() && i < 8; ++i)
        m_events.push_back({DestructionEvent::Kind::Snap, ev.snapped[i], 1.0f, main});
    bool changed = !ev.smashed.empty() || !ev.islands.empty();
    for (const auto& sm : ev.smashed) {
        const Chunk& c = all[size_t(sm.chunk)];
        m_events.push_back({DestructionEvent::Kind::Smash, c.centroid, c.mass, c.mat});
        if (c.volume >= kSmallChunk && !sm.crushed)
            spawnPiece(index, {sm.chunk}, sm.velocity, true);
    }
    for (const auto& island : ev.islands)
        spawnPiece(index, island, glm::vec3(0.0f, -0.2f, 0.0f), false);
    if (changed) {
        s.standingDirty = true;
        s.version++;
    }
}

void DestructionSystem::step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage,
                             glm::vec3& playerPush)
{
    m_glass->step(dt, playerPos);
    m_marks.step(dt, playerPos);
    m_facades->step(dt);
    stepTowerFires(dt);
    for (const FacadeEvent& e : m_facades->takeEvents())
        m_events.push_back({e.kind == FacadeEvent::Kind::BlownOut ? DestructionEvent::Kind::Smash : DestructionEvent::Kind::Land, e.position,
                            e.kind == FacadeEvent::Kind::BlownOut ? 400.0f * e.size : e.size, StructMat::Concrete});
    m_windClock += dt;
    if (m_windHit.size() > 256)
        for (auto it = m_windHit.begin(); it != m_windHit.end();)
            it = m_windClock - it->second > 10.0f ? m_windHit.erase(it) : std::next(it);
    for (BulletSpot& b : m_bulletSpots)
        b.age += dt;
    m_bulletSpots.erase(std::remove_if(m_bulletSpots.begin(), m_bulletSpots.end(), [](const BulletSpot& b) { return b.age > 20.0f; }),
                        m_bulletSpots.end());
    for (const GlassBreak& b : m_glass->takeBreaks())
        m_events.push_back({DestructionEvent::Kind::GlassBreak, b.position, float(b.panes), StructMat::Concrete});
    const auto start = std::chrono::steady_clock::now();
    m_stats.bodiesAddedThisStep = 0;
    for (size_t i = 0; i < m_live.size(); ++i) {
        LiveStructure& s = m_live[i];
        if (!s.live) {
            s.pendingFor += dt;
            const StructureSpec& sp = s.structure->spec();
            if ((!collisionClear || collisionClear(sp.lo, sp.hi)) || s.pendingFor > 4.0f)
                goLive(s);
            else
                continue;
        }
        if (s.fire) {
            if (m_fireSince.size() < m_live.size())
                m_fireSince.resize(m_live.size(), 0.0f);
            s.fire->timeScale = fireTimeScale;
            s.fire->step(dt, *s.structure);
            if (s.fire->burning()) {
                m_fireSince[i] += dt;
                // Blackening shows: redraw now and then.
                s.charTimer += dt;
                if (s.charTimer > 3.0f) {
                    s.charTimer = 0.0f;
                    s.version++;
                }
            }
            const StructMat main = s.structure->spec().elements.empty() ? StructMat::Brick : s.structure->spec().elements[0].mat;
            for (const FireEvent& e : s.fire->takeEvents()) {
                using K = DestructionEvent::Kind;
                const FireRoom& room = s.fire->rooms()[size_t(e.room)];
                switch (e.kind) {
                case FireEvent::Kind::Ignite: m_events.push_back({K::FireStart, e.position, 1.0f, main}); break;
                case FireEvent::Kind::SmokeAlarm: m_events.push_back({K::SmokeAlarm, e.position, 1.0f, main}); break;
                case FireEvent::Kind::Flashover: m_events.push_back({K::Flashover, e.position, 1.0f, main}); break;
                case FireEvent::Kind::WindowOut:
                    for (int k : room.openings)
                        m_events.push_back({K::GlassOut, s.structure->spec().openings[size_t(k)].centre, 1.0f, main});
                    break;
                case FireEvent::Kind::Out: m_events.push_back({K::FireOut, e.position, 1.0f, main}); break;
                default: break;
                }
            }
        }
        s.structure->step(dt);
        handleEvents(int(i));
        if (s.standingDirty)
            rebuildStanding(m_live[i]);
        LiveStructure& s2 = m_live[i];
        s2.rubbleTimer -= dt;
        if (s2.rubbleDirty && s2.rubbleTimer <= 0.0f) {
            rebuildRubble(s2);
            s2.rubbleTimer = 0.5f;
        }
        if (!s2.collapsedReported && s2.structure->collapsed()) {
            s2.collapsedReported = true;
            const StructureSpec& sp = s2.structure->spec();
            m_events.push_back({DestructionEvent::Kind::Collapse,
                                {(sp.lo.x + sp.hi.x) * 0.5f, sp.baseY, (sp.lo.y + sp.hi.y) * 0.5f},
                                std::max(sp.hi.x - sp.lo.x, sp.hi.y - sp.lo.y), sp.elements.empty() ? StructMat::Brick : sp.elements[0].mat});
        }
    }

    // REDLINE_DESTRUCTION_LOG=1: once a second, what each woken building is doing.
    static const bool logging = std::getenv("REDLINE_DESTRUCTION_LOG") != nullptr;
    m_logTimer += dt;
    if (logging && m_logTimer >= 1.0f) {
        m_logTimer = 0.0f;
        for (const LiveStructure& s : m_live) {
            float lowest = 1e9f, fastest = 0.0f;
            size_t biggest = 0;
            for (const Piece& p : m_pieces) {
                if (&m_live[size_t(p.structure)] != &s)
                    continue;
                if (p.chunks.size() > biggest)
                    biggest = p.chunks.size(), lowest = p.current.y;
                fastest = std::max(fastest, p.lastSpeed);
            }
            char line[200];
            std::snprintf(line, sizeof line, "Destruction: lot %d live %d waited %.1f s, standing %.2f, %zu pieces (biggest %zu at y %.1f, fastest %.1f m/s), rubble %zu",
                          s.lot, int(s.live), s.pendingFor, s.structure->standingFraction(), m_pieces.size(), biggest, lowest, fastest, s.rubble.size());
            redline::log::info(line);
            // Anything solid (not this building) standing inside its footprint above the ground?
            const StructureSpec& sp = s.structure->spec();
            int hits = 0;
            for (float x = sp.lo.x + 0.1f; x < sp.hi.x; x += 0.75f)
                for (float z = sp.lo.y + 0.1f; z < sp.hi.y; z += 0.75f) {
                    const auto h = m_physics.castRay({x, sp.topY + 6.0f, z}, {x, sp.baseY + 0.6f, z}, true);
                    if (h.hit && h.body != s.rubbleBody && h.body != s.standing && hits++ < 6) {
                        std::snprintf(line, sizeof line, "  static in the footprint at %.2f %.2f %.2f (normal y %.2f)", h.point.x, h.point.y, h.point.z, h.normal.y);
                        redline::log::info(line);
                    }
                }
            if (hits)
                redline::log::info("  ... " + std::to_string(hits) + " rays hit");
        }
    }

    JPH::BodyInterface& bi = m_physics.bodies();
    for (size_t i = 0; i < m_pieces.size();) {
        Piece& p = m_pieces[i];
        p.previous = p.current;
        p.previousRot = p.currentRot;
        JPH::RVec3 pos;
        JPH::Quat rot;
        bi.GetPositionAndRotation(p.body, pos, rot);
        p.current = toGlm(JPH::Vec3(pos));
        p.currentRot = toGlm(rot);
        const glm::vec3 v = toGlm(bi.GetLinearVelocity(p.body));
        const float speed = glm::length(v);
        const float spin = glm::length(toGlm(bi.GetAngularVelocity(p.body)));
        p.age += dt;
        p.hurtCooldown -= dt;

        // Falling masonry hurts. A piece that lands on someone has already
        // been slowed by them this step, so judge it by its speed before.
        const float hitSpeed = std::max(speed, p.lastSpeed);
        if (hitSpeed > 3.5f && p.hurtCooldown <= 0.0f) {
            const glm::vec3 moving = p.age > dt ? (p.current - p.previous) / dt : v;
            bool hurt = false;
            if (people)
                for (auto& person : people->people()) {
                    const glm::vec3 d = person->position + glm::vec3(0.0f, 0.9f, 0.0f) - p.current;
                    if (glm::dot(d, d) < (p.radius + 0.6f) * (p.radius + 0.6f)) {
                        people->injure(*person, moving * 0.6f, std::min(1.0f, p.mass * hitSpeed / 6000.0f));
                        hurt = true;
                    }
                }
            const glm::vec3 d = playerPos + glm::vec3(0.0f, 0.9f, 0.0f) - p.current;
            if (glm::dot(d, d) < (p.radius + 0.5f) * (p.radius + 0.5f)) {
                playerDamage += std::min(70.0f, p.mass * hitSpeed / 250.0f);
                playerPush += moving * 0.5f;
                hurt = true;
            }
            if (hurt)
                p.hurtCooldown = 0.6f;
        }

        // An island hitting the ground breaks into its chunks.
        if (p.chunks.size() > 1 && p.age > 0.15f && p.lastSpeed > 3.0f && p.lastSpeed - speed > 2.5f) {
            shatter(i);
            continue;
        }
        if (p.chunks.size() == 1 && p.lastSpeed > 4.0f && p.lastSpeed - speed > 3.0f)
            m_events.push_back({DestructionEvent::Kind::Land, p.current, p.mass,
                                m_live[size_t(p.structure)].structure->chunks()[size_t(p.chunks[0])].mat});
        p.lastSpeed = speed;

        if (speed < 0.2f && spin < 0.35f)
            p.still += dt;
        else
            p.still = 0.0f;
        if (!bi.IsActive(p.body) || p.age > 25.0f || p.still > 1.2f) {
            settlePiece(i);
            continue;
        }
        ++i;
    }

    m_stats.structures = m_live.size();
    m_stats.pieces = m_pieces.size();
    m_stats.chunksStanding = 0;
    m_stats.rubble = 0;
    for (const LiveStructure& s : m_live) {
        m_stats.chunksStanding += s.structure->attachedCount();
        m_stats.rubble += s.rubble.size();
    }
    refreshZones(); // the standing/rubble bodies may have been rebuilt
    m_stats.stepMs = float(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

void DestructionSystem::save(std::ostream& f) const
{
    for (const LiveStructure& s : m_live)
    {
        f << "ruin " << s.bx << " " << s.bz << " " << s.lot << " " << s.structure->saveState() << "\n";
        if (s.fire)
            f << "burn " << s.bx << " " << s.bz << " " << s.lot << " " << s.fire->save() << "\n";
    }
    m_glass->save(f);
    m_craters->save(f);
    m_facades->save(f);
    for (const TowerFire& t : m_towerFires)
        f << t.save() << "\n";
}

bool DestructionSystem::loadLine(const std::string& line)
{
    if (m_glass->loadLine(line) || m_craters->loadLine(line) || m_facades->loadLine(line))
        return true;
    if (line.rfind("towerfire ", 0) == 0) {
        std::istringstream in(line.substr(10));
        int bx = 0, bz = 0;
        unsigned long long lotSeed = 0;
        if (!(in >> bx >> bz >> lotSeed) || bx < 0 || bz < 0 || bx >= m_world->blocksPerSide() || bz >= m_world->blocksPerSide())
            return true;
        const BlockPlan plan = m_world->planBlock(bx, bz);
        for (const Lot& lot : plan.lots)
            if (lot.seed == lotSeed) {
                TowerFire t(plan, lot, m_world->settings().kerbHeight);
                t.timeScale = fireTimeScale;
                if (t.valid() && t.load(line)) {
                    m_towerFires.push_back(std::move(t));
                    m_towerSince.push_back(0.0f);
                }
                break;
            }
        return true;
    }
    if (line.rfind("burn ", 0) == 0) {
        std::istringstream in(line.substr(5));
        int bx = 0, bz = 0, lot = 0;
        std::string rooms;
        if (!(in >> bx >> bz >> lot >> rooms))
            return true;
        for (LiveStructure& s : m_live)
            if (s.bx == bx && s.bz == bz && s.lot == lot) {
                s.fire = std::make_unique<BuildingFire>(*s.structure);
                if (!s.fire->load(rooms, *s.structure))
                    redline::log::warn("Destruction: saved fire doesn't match its building");
                s.fire->takeEvents();
                s.version++;
            }
        return true;
    }
    if (line.rfind("ruin ", 0) != 0)
        return false;
    std::istringstream in(line.substr(5));
    int bx = 0, bz = 0, lot = 0;
    std::string hex;
    if (!(in >> bx >> bz >> lot >> hex))
        return true;
    const World& w = *m_world;
    if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
        return true;
    const BlockPlan plan = w.planBlock(bx, bz);
    if (lot < 0 || size_t(lot) >= plan.lots.size())
        return true;
    const int i = wake(bx, bz, lot, plan.lots[size_t(lot)]);
    if (i < 0)
        return true;
    LiveStructure& s = m_live[size_t(i)];
    if (!s.structure->loadState(hex))
        redline::log::warn("Destruction: saved ruin doesn't match its building (city changed?)");
    heapRubble(s);
    s.collapsedReported = s.structure->collapsed();
    s.structure->takeEvents();
    m_events.clear(); // loading isn't news
    return true;
}

} // namespace sandbox::destruction
