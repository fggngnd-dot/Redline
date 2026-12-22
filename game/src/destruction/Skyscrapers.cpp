#include "destruction/Skyscrapers.h"

#include "Pedestrians.h"
#include "Random.h"
#include "World.h"
#include "WorldMeshes.h"
#include "destruction/Blast.h"

#include <redline/Log.h>
#include <redline/Profiler.h>

#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::destruction {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kG = 9.81f;
constexpr float kGroundStorey = 4.2f;
constexpr float kUpperStorey = 3.4f;
constexpr float kCellTarget = 8.0f;     // bays about this wide across the plan
constexpr int kMinFloors = 5;           // lower than this: the walk-ups' own destruction (or nothing)
constexpr float kChunkReach = 380.0f;   // chunks are thrown only this close to the player
constexpr size_t kMaxFrozenChunks = 2600; // per tower: the rest are in the rubble mesh

float unit(uint64_t& s)
{
    s = s * 6364136223846793005ull + 1442695040888963407ull;
    return float(s >> 40) * (1.0f / 16777216.0f);
}

// A bay of a storey (its few columns) needs this much charge (kg TNT) in the
// open beside it to go: heavier low down (the load they carry). Murrah: ~1,800 kg
// TNT-equivalent 4.5 m from a 9-storey frame took one column line outright.
float needsKg(int storeysAbove) { return 1600.0f * std::pow(std::max(1.0f, float(storeysAbove)) / 10.0f, 0.6f); }
// Inside the bay (a van in the lobby, charges on the columns): contact and confinement.
constexpr float kInsideBay = 8.0f;

} // namespace

// ---- Geometry -----------------------------------------------------------------------------

float Skyscraper::storeyY(int k) { return k <= 0 ? 0.0f : kGroundStorey + float(k - 1) * kUpperStorey; }
float Skyscraper::storeyH(int k) { return k == 0 ? kGroundStorey : kUpperStorey; }

void Skyscraper::cellBox(int c, glm::vec3& l, glm::vec3& h) const
{
    const int i = c % gx, j = (c / gx) % gz, k = c / (gx * gz);
    const float x0 = lo.x - origin.x, z0 = lo.y - origin.z;
    l = {x0 + float(i) * cellW(), storeyY(k), z0 + float(j) * cellD()};
    h = {l.x + cellW(), storeyY(k) + storeyH(k), l.z + cellD()};
}

glm::vec3 Skyscraper::cellCentre(int c) const
{
    glm::vec3 l, h;
    cellBox(c, l, h);
    return (l + h) * 0.5f;
}

float Skyscraper::cellMass(int c) const
{
    (void)c;
    return cellW() * cellD() * SkyscraperSystem::kCellKgPerM2 * (glass ? 0.85f : 1.0f);
}

glm::mat4 blockTransform(const Skyscraper& s, const TowerBlock& b)
{
    // world = origin + R (p - pivot) + pivot - drop
    glm::mat4 m = glm::translate(glm::mat4(1.0f), s.origin + b.pivot - glm::vec3(0.0f, b.drop, 0.0f));
    m = m * glm::mat4_cast(b.rotation);
    return glm::translate(m, -b.pivot);
}

glm::mat4 spireTransform(const Skyscraper& s, const TowerSpire& sp)
{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), s.origin + sp.foot);
    m = m * glm::mat4_cast(glm::angleAxis(sp.angle, sp.axis));
    return glm::translate(m, -sp.foot);
}

// ---- Cutting the city's building into cells ------------------------------------------------

namespace {

redline::Vertex lerpVertex(const redline::Vertex& a, const redline::Vertex& b, float t)
{
    redline::Vertex v = a;
    v.position = a.position + (b.position - a.position) * t;
    const glm::vec3 n = a.normal + (b.normal - a.normal) * t;
    v.normal = glm::length(n) > 1e-6f ? glm::normalize(n) : a.normal;
    v.color = a.color + (b.color - a.color) * t;
    v.uv = a.uv + (b.uv - a.uv) * t;
    return v;
}

// Keeps the part of the polygon with p[axis] * sign >= value * sign.
void clipPoly(std::vector<redline::Vertex>& poly, int axis, float value, float sign, std::vector<redline::Vertex>& tmp)
{
    tmp.clear();
    const size_t n = poly.size();
    for (size_t a = 0; a < n; ++a) {
        const redline::Vertex& p = poly[a];
        const redline::Vertex& q = poly[(a + 1) % n];
        const float dp = (p.position[axis] - value) * sign, dq = (q.position[axis] - value) * sign;
        if (dp >= 0.0f)
            tmp.push_back(p);
        if ((dp >= 0.0f) != (dq >= 0.0f))
            tmp.push_back(lerpVertex(p, q, dp / (dp - dq)));
    }
    poly.swap(tmp);
}

} // namespace

std::shared_ptr<TowerMesh> cutTower(const World& world, int bx, int bz, int lot, glm::vec3 origin, glm::vec2 lo, glm::vec2 hi, int floors,
                                    int gx, int gz)
{
    auto out = std::make_shared<TowerMesh>();
    out->cells.resize(size_t(floors * gx * gz));
    const BlockPlan plan = world.planBlock(bx, bz);
    if (lot < 0 || size_t(lot) >= plan.lots.size())
        return out;
    redline::MeshData mesh;
    buildingMesh(plan, plan.lots[size_t(lot)], origin.y, mesh);
    const float cw = (hi.x - lo.x) / float(gx), cd = (hi.y - lo.y) / float(gz);
    const float x0 = lo.x - origin.x, z0 = lo.y - origin.z;
    // Which cells exist (the same rule as the system's): geometry in an empty
    // cell (a lower roof round a setback) goes to the cell under it.
    std::vector<BuildingBox> boxes;
    buildingShape(plan.lots[size_t(lot)], plan.density, boxes, true);
    auto exists = [&](int i, int j, int k) {
        const float y = Skyscraper::storeyY(k) + Skyscraper::storeyH(k) * 0.5f;
        const glm::vec2 c{lo.x + (float(i) + 0.5f) * cw, lo.y + (float(j) + 0.5f) * cd};
        for (const BuildingBox& b : boxes)
            if (y >= b.y0 && y < b.y1 && c.x >= b.min.x && c.x <= b.max.x && c.y >= b.min.y && c.y <= b.max.y)
                return true;
        return false;
    };
    std::vector<int> home(size_t(floors * gx * gz), -1);
    for (int k = 0; k < floors; ++k)
        for (int j = 0; j < gz; ++j)
            for (int i = 0; i < gx; ++i) {
                int kk = k;
                while (kk > 0 && !exists(i, j, kk))
                    --kk;
                home[size_t((k * gz + j) * gx + i)] = (kk * gz + j) * gx + i;
            }
    auto cellX = [&](float x) { return std::clamp(int(std::floor((x - x0) / cw)), 0, gx - 1); };
    auto cellZ = [&](float z) { return std::clamp(int(std::floor((z - z0) / cd)), 0, gz - 1); };
    auto storeyOf = [&](float y) {
        if (y < kGroundStorey)
            return 0;
        return std::clamp(1 + int(std::floor((y - kGroundStorey) / kUpperStorey)), 0, floors - 1);
    };
    std::vector<redline::Vertex> poly, tmp;
    auto emit = [&](int c, const std::vector<redline::Vertex>& p) {
        if (p.size() < 3)
            return;
        TowerSlice& sl = out->cells[size_t(home[size_t(c)])];
        const uint32_t first = uint32_t(sl.vertices.size());
        for (const redline::Vertex& v : p)
            sl.vertices.push_back(v);
        for (size_t a = 1; a + 1 < p.size(); ++a) {
            sl.indices.push_back(first);
            sl.indices.push_back(first + uint32_t(a));
            sl.indices.push_back(first + uint32_t(a + 1));
        }
    };
    const std::vector<redline::Vertex>& vs = mesh.vertices;
    for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        redline::Vertex tri[3] = {vs[mesh.indices[t]], vs[mesh.indices[t + 1]], vs[mesh.indices[t + 2]]};
        for (redline::Vertex& v : tri)
            v.position = v.position + mesh.origin - origin;
        glm::vec3 mn = glm::min(tri[0].position, glm::min(tri[1].position, tri[2].position));
        glm::vec3 mx = glm::max(tri[0].position, glm::max(tri[1].position, tri[2].position));
        const int i0 = cellX(mn.x), i1 = cellX(mx.x), j0 = cellZ(mn.z), j1 = cellZ(mx.z), k0 = storeyOf(mn.y), k1 = storeyOf(mx.y);
        if (i0 == i1 && j0 == j1 && k0 == k1) {
            poly.assign(tri, tri + 3);
            emit((k0 * gz + j0) * gx + i0, poly);
            continue;
        }
        for (int k = k0; k <= k1; ++k)
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i) {
                    poly.assign(tri, tri + 3);
                    if (i > 0)
                        clipPoly(poly, 0, x0 + float(i) * cw, 1.0f, tmp);
                    if (i < gx - 1 && poly.size() >= 3)
                        clipPoly(poly, 0, x0 + float(i + 1) * cw, -1.0f, tmp);
                    if (j > 0 && poly.size() >= 3)
                        clipPoly(poly, 2, z0 + float(j) * cd, 1.0f, tmp);
                    if (j < gz - 1 && poly.size() >= 3)
                        clipPoly(poly, 2, z0 + float(j + 1) * cd, -1.0f, tmp);
                    if (k > 0 && poly.size() >= 3)
                        clipPoly(poly, 1, Skyscraper::storeyY(k), 1.0f, tmp);
                    if (k < floors - 1 && poly.size() >= 3)
                        clipPoly(poly, 1, Skyscraper::storeyY(k + 1), -1.0f, tmp);
                    emit((k * gz + j) * gx + i, poly);
                }
    }
    return out;
}

// ---- The system ------------------------------------------------------------------------------

SkyscraperSystem::SkyscraperSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world)
    : m_physics(physics), m_world(std::move(world))
{
}

SkyscraperSystem::~SkyscraperSystem() { clear(); }

Skyscraper* SkyscraperSystem::find(uint64_t seed)
{
    for (auto& t : m_towers)
        if (t->seed == seed)
            return t.get();
    return nullptr;
}

const Skyscraper* SkyscraperSystem::tower(uint64_t seed) const
{
    for (const auto& t : m_towers)
        if (t->seed == seed)
            return t.get();
    return nullptr;
}

bool SkyscraperSystem::busy() const
{
    for (const auto& t : m_towers)
        if (t->phase == Skyscraper::Phase::Waking || (t->phase == Skyscraper::Phase::Live))
            return true;
    return false;
}

namespace {

// Is this lot one of ours, and how tall? (0: no)
int towerFloors(const BlockPlan& plan, const Lot& lot, float& top)
{
    if (!framedBuilding(plan, lot) || breakableBuilding(plan, lot, 0.0f, nullptr))
        return 0;
    std::vector<BuildingBox> boxes;
    buildingShape(lot, plan.density, boxes, true);
    top = 0.0f;
    for (const BuildingBox& b : boxes)
        top = std::max(top, b.y1);
    if (top < kGroundStorey + 3.0f * kUpperStorey)
        return 0;
    const int n = 1 + int(std::ceil((top - kGroundStorey - 0.7f) / kUpperStorey));
    return n >= kMinFloors ? n : 0;
}

} // namespace

Skyscraper& SkyscraperSystem::touch(int bx, int bz, int lotIndex)
{
    const World& w = *m_world;
    const BlockPlan plan = w.planBlock(bx, bz);
    const Lot& lot = plan.lots[size_t(lotIndex)];
    if (Skyscraper* s = find(lot.seed))
        return *s;
    auto t = std::make_unique<Skyscraper>();
    Skyscraper& s = *t;
    s.seed = lot.seed;
    s.bx = bx;
    s.bz = bz;
    s.lot = lotIndex;
    s.lo = {lot.x0, lot.z0};
    s.hi = {lot.x1, lot.z1};
    s.origin = {(lot.x0 + lot.x1) * 0.5f, w.settings().kerbHeight, (lot.z0 + lot.z1) * 0.5f};
    float top = 0.0f;
    s.floors = towerFloors(plan, lot, top);
    s.glass = lotShape(lot, plan.density).glass;
    s.gx = std::clamp(int(std::lround((lot.x1 - lot.x0) / kCellTarget)), 2, 6);
    s.gz = std::clamp(int(std::lround((lot.z1 - lot.z0) / kCellTarget)), 2, 6);
    const int n = s.cells();
    s.cell.assign(size_t(n), TowerCell::None);
    s.damage.assign(size_t(n), 0.0f);
    s.fire.assign(size_t(n), 0.0f);
    s.extra.assign(size_t(n), 0.0f);
    s.owner.assign(size_t(n), -1);
    s.pile.assign(size_t(s.gx * s.gz), 0.0f);
    s.storeyVersion.assign(size_t(s.floors), 1);
    std::vector<BuildingBox> boxes;
    buildingShape(lot, plan.density, boxes, true);
    for (int k = 0; k < s.floors; ++k) {
        const float y = Skyscraper::storeyY(k) + Skyscraper::storeyH(k) * 0.5f;
        for (int j = 0; j < s.gz; ++j)
            for (int i = 0; i < s.gx; ++i) {
                const glm::vec2 c{lot.x0 + (float(i) + 0.5f) * s.cellW(), lot.z0 + (float(j) + 0.5f) * s.cellD()};
                for (const BuildingBox& b : boxes)
                    if (y >= b.y0 && y < b.y1 && c.x >= b.min.x && c.x <= b.max.x && c.y >= b.min.y && c.y <= b.max.y) {
                        s.cell[size_t(s.index(i, j, k))] = TowerCell::Standing;
                        break;
                    }
            }
    }
    m_towers.push_back(std::move(t));
    return s;
}

float SkyscraperSystem::loadOn(const Skyscraper& s, int c) const
{
    const int col = c % (s.gx * s.gz), k0 = c / (s.gx * s.gz);
    float kg = 0.0f;
    for (int k = k0; k < s.floors; ++k) {
        const int cc = k * s.gx * s.gz + col;
        if (s.cell[size_t(cc)] == TowerCell::Standing)
            kg += s.cellMass(cc);
    }
    return kg * kG + s.extra[size_t(c)];
}

float SkyscraperSystem::capacity(const Skyscraper& s, int c) const
{
    // What it was built for: the weight of everything designed to stand over it.
    const int col = c % (s.gx * s.gz), k0 = c / (s.gx * s.gz);
    const int i = col % s.gx, j = col / s.gx;
    int over = 0;
    for (int k = k0; k < s.floors; ++k)
        if (s.cell[size_t(k * s.gx * s.gz + col)] != TowerCell::None)
            ++over;
    const float design = float(over) * s.cellMass(c) * kG * (s.core(i, j) ? kCoreReserve : kColumnReserve);
    return design * std::max(0.0f, 1.0f - s.damage[size_t(c)]) * (1.0f - s.fire[size_t(c)]);
}

bool SkyscraperSystem::settleLoads(Skyscraper& s)
{
    if (s.failStorey >= 0 || s.phase == Skyscraper::Phase::Down)
        return false;
    const int per = s.gx * s.gz;
    for (int k = 0; k < s.floors; ++k) {
        std::vector<int> failed;
        // The cascade on this storey: each column that can't carry its load
        // throws it (doubled) on its standing neighbours, which may go in turn.
        for (int round = 0; round < per + 1; ++round) {
            // Everything that gives way this round goes together; then its
            // load lands on what still stands round it.
            std::vector<int> now;
            for (int col = 0; col < per; ++col) {
                const int c = k * per + col;
                if (s.cell[size_t(c)] != TowerCell::Standing || std::find(failed.begin(), failed.end(), c) != failed.end())
                    continue;
                if (capacity(s, c) < loadOn(s, c))
                    now.push_back(c);
            }
            if (now.empty())
                break;
            failed.insert(failed.end(), now.begin(), now.end());
            // One column out: the floors bridge it and hand all of it on (doubled).
            // More: the bay drops and the floors tear free of it, handing on a part.
            const float share = kDynamic * (failed.size() == 1 ? 1.0f : kHandedOn);
            for (int c : now) {
                const int col = c % per, i = col % s.gx, j = col / s.gx;
                int around[4], n = 0;
                const int di[4] = {1, -1, 0, 0}, dj[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d) {
                    const int ii = i + di[d], jj = j + dj[d];
                    if (ii < 0 || jj < 0 || ii >= s.gx || jj >= s.gz)
                        continue;
                    const int nc = s.index(ii, jj, k);
                    if (s.cell[size_t(nc)] == TowerCell::Standing && std::find(failed.begin(), failed.end(), nc) == failed.end())
                        around[n++] = nc;
                }
                const float load = loadOn(s, c);
                for (int a = 0; a < n; ++a)
                    s.extra[size_t(around[a])] += load * share / float(n);
            }
        }
        if (failed.empty())
            continue;
        // The shock passes: what the neighbours keep carrying is the plain load.
        for (int col = 0; col < per; ++col)
            s.extra[size_t(k * per + col)] /= kDynamic;
        // One interior column alone is bridged by the floors round it.
        if (failed.size() == 1) {
            const int c = failed[0], col = c % per;
            if (s.core(col % s.gx, col / s.gx)) {
                s.damage[size_t(c)] = 1.0f;
                continue;
            }
        }
        s.failStorey = k;
        s.failCells = failed;
        return true;
    }
    return false;
}

int SkyscraperSystem::blast(const glm::vec3& centre, float tntKg, bool highExplosive)
{
    if (tntKg <= 0.0f)
        return 0;
    const float kg = highExplosive ? tntKg : tntKg * 0.16f;
    const float z = 0.9f * std::cbrt(kg);
    const float reach = z * 4.5f; // past this a column takes under 1% of what it needs
    const World& w = *m_world;
    const glm::vec2 p{centre.x, centre.z};
    const int bx0 = w.blockX(p.x - reach), bx1 = w.blockX(p.x + reach);
    const int bz0 = w.blockZ(p.y - reach), bz1 = w.blockZ(p.y + reach);
    int started = 0;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t li = 0; li < plan.lots.size(); ++li) {
                const Lot& lot = plan.lots[li];
                const glm::vec2 d = glm::max(glm::max(glm::vec2(lot.x0, lot.z0) - p, p - glm::vec2(lot.x1, lot.z1)), glm::vec2(0.0f));
                if (glm::length(d) > reach || (lotRemoved(lot.seed) && !find(lot.seed)))
                    continue;
                float top = 0.0f;
                if (!find(lot.seed) && towerFloors(plan, lot, top) == 0)
                    continue;
                // Would it take anything worth remembering?
                const float near = glm::length(d) + std::max(0.0f, centre.y - w.settings().kerbHeight - 4.0f) * 0.0f;
                if (kg / needsKg(60) / (1.0f + std::pow(near / z, 3.0f)) < 0.01f && !find(lot.seed))
                    continue;
                Skyscraper& s = touch(bx, bz, int(li));
                if (s.phase == Skyscraper::Phase::Down)
                    continue;
                const glm::vec3 local = centre - s.origin;
                const bool inside = std::abs(local.x) < (s.hi.x - s.lo.x) * 0.5f && std::abs(local.z) < (s.hi.y - s.lo.y) * 0.5f;
                bool hurt = false;
                for (int c = 0; c < s.cells(); ++c) {
                    if (s.cell[size_t(c)] != TowerCell::Standing)
                        continue;
                    glm::vec3 lo, hi;
                    s.cellBox(c, lo, hi);
                    if (lo.y > local.y + reach)
                        break; // (storeys go up with the index)
                    const glm::vec3 q = glm::clamp(local, lo, hi);
                    const float r = glm::length(local - q);
                    if (r > reach)
                        continue;
                    const int col = c % (s.gx * s.gz), k = c / (s.gx * s.gz);
                    // A charge outside: the walls and the bays in front take it, the core
                    // behind them much less.
                    const float shield = ((!inside && s.core(col % s.gx, col / s.gx)) ? 0.25f : 1.0f) * (r < 0.01f ? kInsideBay : 1.0f);
                    const float add = shield * kg / needsKg(s.floors - k) / (1.0f + std::pow(r / z, 3.0f));
                    if (add < 0.002f)
                        continue;
                    s.damage[size_t(c)] = std::min(1.0f, s.damage[size_t(c)] + add);
                    hurt = true;
                }
                if (hurt && settleLoads(s)) {
                    wake(s);
                    ++started;
                }
            }
        }
    return started;
}

void SkyscraperSystem::hit(const glm::vec3& point, float joules)
{
    const World& w = *m_world;
    const int bx = w.blockX(point.x), bz = w.blockZ(point.z);
    if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
        return;
    const BlockPlan plan = w.planBlock(bx, bz);
    for (size_t li = 0; li < plan.lots.size(); ++li) {
        const Lot& lot = plan.lots[li];
        if (point.x < lot.x0 - 0.8f || point.x > lot.x1 + 0.8f || point.z < lot.z0 - 0.8f || point.z > lot.z1 + 0.8f)
            continue;
        float top = 0.0f;
        if (!find(lot.seed) && (lotRemoved(lot.seed) || towerFloors(plan, lot, top) == 0))
            return;
        // Small hits only count once they add up to something (a column chipped away).
        const float kgEq = joules / 4.6e6f;
        Skyscraper* existing = find(lot.seed);
        Skyscraper& s = existing ? *existing : touch(bx, bz, int(li));
        if (s.phase == Skyscraper::Phase::Down)
            return;
        const glm::vec3 local = point - s.origin;
        int best = -1;
        float bestD = 3.0f;
        for (int c = 0; c < s.gx * s.gz * std::min(s.floors, 3); ++c) {
            if (s.cell[size_t(c)] != TowerCell::Standing)
                continue;
            glm::vec3 lo, hi;
            s.cellBox(c, lo, hi);
            const float d = glm::length(local - glm::clamp(local, lo, hi));
            if (d < bestD) {
                bestD = d;
                best = c;
            }
        }
        if (best < 0)
            return;
        s.damage[size_t(best)] = std::min(1.0f, s.damage[size_t(best)] + kgEq / needsKg(s.floors - best / (s.gx * s.gz)));
        if (settleLoads(s))
            wake(s);
        return;
    }
}

void SkyscraperSystem::fireExposure(uint64_t lotSeed, int bx, int bz, const glm::vec3& at, int floor, float share)
{
    const float loss = std::clamp((share - 0.35f) / 0.9f, 0.0f, 0.85f);
    if (loss <= 0.0f)
        return;
    Skyscraper* s = find(lotSeed);
    if (!s) {
        const BlockPlan plan = m_world->planBlock(bx, bz);
        for (size_t li = 0; li < plan.lots.size() && !s; ++li) {
            float top = 0.0f;
            if (plan.lots[li].seed == lotSeed && towerFloors(plan, plan.lots[li], top) > 0)
                s = &touch(bx, bz, int(li));
        }
    }
    if (!s || s->phase == Skyscraper::Phase::Down || floor < 0 || floor >= s->floors)
        return;
    bool changed = false;
    const glm::vec3 local = at - s->origin;
    for (int col = 0; col < s->gx * s->gz; ++col) {
        const int c = floor * s->gx * s->gz + col;
        const glm::vec3 m = s->cellCentre(c);
        if (glm::length(glm::vec2(m.x - local.x, m.z - local.z)) > std::max(s->cellW(), s->cellD()) * 1.3f)
            continue;
        if (loss > s->fire[size_t(c)] + 0.04f) {
            s->fire[size_t(c)] = loss;
            changed = true;
        }
    }
    if (changed && settleLoads(*s))
        wake(*s);
}

std::string SkyscraperSystem::bringDownNearest(const glm::vec3& at, float reach, const std::string& how, int storey, int minFloors)
{
    const World& w = *m_world;
    const glm::vec2 p{at.x, at.z};
    int bestBx = -1, bestBz = -1, bestLot = -1;
    float best = reach;
    const int bx0 = w.blockX(p.x - reach), bx1 = w.blockX(p.x + reach);
    const int bz0 = w.blockZ(p.y - reach), bz1 = w.blockZ(p.y + reach);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (size_t li = 0; li < plan.lots.size(); ++li) {
                const Lot& lot = plan.lots[li];
                if (lotRemoved(lot.seed))
                    continue;
                float top = 0.0f;
                const int f = towerFloors(plan, lot, top);
                if (f < std::max(minFloors, kMinFloors))
                    continue;
                const glm::vec2 d = glm::max(glm::max(glm::vec2(lot.x0, lot.z0) - p, p - glm::vec2(lot.x1, lot.z1)), glm::vec2(0.0f));
                const float dist = glm::length(d);
                if (dist < best) {
                    best = dist;
                    bestBx = bx;
                    bestBz = bz;
                    bestLot = int(li);
                }
            }
        }
    if (bestLot < 0)
        return {};
    Skyscraper& s = touch(bestBx, bestBz, bestLot);
    if (s.phase != Skyscraper::Phase::Damaged)
        return {};
    const int per = s.gx * s.gz;
    // The face toward `at`: 0 -Z, 1 +Z, 2 -X, 3 +X.
    const glm::vec3 local = at - s.origin;
    const float ax = local.x / std::max(1.0f, s.hi.x - s.lo.x), az = local.z / std::max(1.0f, s.hi.y - s.lo.y);
    const int face = std::abs(ax) > std::abs(az) ? (ax < 0 ? 2 : 3) : (az < 0 ? 0 : 1);
    auto onFace = [&](int i, int j) {
        return (face == 0 && j == 0) || (face == 1 && j == s.gz - 1) || (face == 2 && i == 0) || (face == 3 && i == s.gx - 1);
    };
    int k = storey;
    if (k < 0)
        k = how == "whole" ? std::max(1, s.floors / 3) : 0;
    k = std::clamp(k, 0, s.floors - 1);
    for (int col = 0; col < per; ++col) {
        const int i = col % s.gx, j = col / s.gx, c = k * per + col;
        bool take = false;
        if (how == "whole")
            take = true;
        else if (how == "side")
            take = onFace(i, j) || (s.gx > 2 && s.gz > 2 && ((face < 2 && std::abs(j - (face == 0 ? 0 : s.gz - 1)) == 1) ||
                                                              (face >= 2 && std::abs(i - (face == 2 ? 0 : s.gx - 1)) == 1)));
        else if (how == "corner") {
            const int ci = face == 3 ? s.gx - 1 : 0, cj = face == 1 ? s.gz - 1 : 0;
            take = std::abs(i - ci) + std::abs(j - cj) <= 1;
        } else { // slot: the bay on that face nearest `at`
            if (onFace(i, j)) {
                const glm::vec3 m = s.cellCentre(c);
                take = std::abs((face < 2 ? m.x - local.x : m.z - local.z)) <= (face < 2 ? s.cellW() : s.cellD()) * 0.5f + 0.01f;
            }
        }
        if (take && s.cell[size_t(c)] == TowerCell::Standing)
            s.damage[size_t(c)] = 1.0f;
    }
    if (!settleLoads(s))
        return {};
    const int failedAt = s.failStorey, failedBays = int(s.failCells.size());
    wake(s);
    char line[160];
    std::snprintf(line, sizeof line, "a %d-storey tower at %.0f, %.0f (%s: %d of its %dx%d bays give way on storey %d)", s.floors, s.origin.x,
                  s.origin.z, how.c_str(), failedBays, s.gx, s.gz, failedAt);
    return line;
}

// ---- Waking: the city's mesh cut up, then the swap ------------------------------------------

void SkyscraperSystem::wake(Skyscraper& s)
{
    if (s.phase == Skyscraper::Phase::Live) {
        startFalls(s); // already ours: the next failure starts right away
        return;
    }
    if (s.phase != Skyscraper::Phase::Damaged)
        return;
    s.phase = Skyscraper::Phase::Waking;
    s.groan = 0.0f;
    DestructionEvent e;
    e.kind = DestructionEvent::Kind::Wake;
    e.position = s.origin + glm::vec3(0.0f, Skyscraper::storeyY(std::max(0, s.failStorey)), 0.0f);
    e.mat = StructMat::Concrete;
    m_events.push_back(e);
    if (s.mesh) {
        goLive(s);
        return;
    }
    std::shared_ptr<const World> world = m_world;
    const int bx = s.bx, bz = s.bz, lot = s.lot, floors = s.floors, gx = s.gx, gz = s.gz;
    const glm::vec3 origin = s.origin;
    const glm::vec2 lo = s.lo, hi = s.hi;
    if (synchronous) {
        s.mesh = cutTower(*world, bx, bz, lot, origin, lo, hi, floors, gx, gz);
        goLive(s);
        return;
    }
    s.building = std::make_shared<std::future<std::shared_ptr<TowerMesh>>>(std::async(std::launch::async, [=] {
        return cutTower(*world, bx, bz, lot, origin, lo, hi, floors, gx, gz);
    }));
}

std::vector<redline::ChunkCoord> SkyscraperSystem::chunksOf(const Skyscraper& s) const
{
    const World& w = *m_world;
    const float cs = w.chunkSize();
    const float pad = 12.0f;
    std::vector<redline::ChunkCoord> out;
    const int x0 = int(std::floor((s.lo.x - pad - w.origin().x) / cs)), x1 = int(std::floor((s.hi.x + pad - w.origin().x) / cs));
    const int z0 = int(std::floor((s.lo.y - pad - w.origin().y) / cs)), z1 = int(std::floor((s.hi.y + pad - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            out.push_back({x, z});
    return out;
}

void SkyscraperSystem::rebuildChunks(const Skyscraper& s)
{
    for (const redline::ChunkCoord& c : chunksOf(s))
        if (std::find(m_rebuilds.begin(), m_rebuilds.end(), c) == m_rebuilds.end())
            m_rebuilds.push_back(c);
}

void SkyscraperSystem::goLive(Skyscraper& s)
{
    s.phase = Skyscraper::Phase::Live;
    s.t = 0.0f;
    setLotRemoved(s.seed, true);
    rebuildChunks(s);
    rebuildStanding(s);
    rebuildRubble(s);
    if (!s.loaded)
        startFalls(s);
    else
        s.phase = Skyscraper::Phase::Down;
}

void SkyscraperSystem::startFalls(Skyscraper& s)
{
    if (s.failStorey < 0)
        return;
    const int per = s.gx * s.gz, k = s.failStorey;
    std::vector<int> failed = std::move(s.failCells);
    s.failCells.clear();
    s.failStorey = -1;
    int standingHere = 0, coreHere = 0, coreFailed = 0;
    for (int col = 0; col < per; ++col) {
        const int c = k * per + col;
        if (s.cell[size_t(c)] != TowerCell::Standing)
            continue;
        ++standingHere;
        if (s.core(col % s.gx, col / s.gx)) {
            ++coreHere;
            if (std::find(failed.begin(), failed.end(), c) != failed.end())
                ++coreFailed;
        }
    }
    const bool total = float(failed.size()) >= 0.6f * float(standingHere) || (coreHere > 0 && coreFailed == coreHere);
    // Groups of failed bays that touch fall together.
    std::vector<std::vector<int>> groups;
    if (total) {
        groups.push_back({});
        for (int col = 0; col < per; ++col)
            if (s.cell[size_t(k * per + col)] == TowerCell::Standing)
                groups.back().push_back(col);
    } else {
        std::vector<int> left;
        for (int c : failed)
            left.push_back(c % per);
        while (!left.empty()) {
            std::vector<int> g{left.back()};
            left.pop_back();
            for (size_t a = 0; a < g.size(); ++a)
                for (size_t b = 0; b < left.size();) {
                    const int di = std::abs(g[a] % s.gx - left[b] % s.gx), dj = std::abs(g[a] / s.gx - left[b] / s.gx);
                    if (di + dj == 1) {
                        g.push_back(left[b]);
                        left.erase(left.begin() + long(b));
                    } else {
                        ++b;
                    }
                }
            groups.push_back(std::move(g));
        }
    }
    const glm::vec3 mid{0.0f, 0.0f, 0.0f};
    for (const std::vector<int>& cols : groups) {
        TowerBlock b;
        b.partial = !total;
        b.lowest = k + 1;
        b.front = k - 1;
        b.delay = 0.6f + 0.9f * unit(m_seed) + (s.everFell ? 0.0f : 0.8f);
        // The failed storey goes first.
        for (int col : cols) {
            const int c = k * per + col;
            if (s.cell[size_t(c)] == TowerCell::Standing) {
                s.cell[size_t(c)] = TowerCell::Gone;
                s.pile[size_t(col)] += Skyscraper::storeyH(k) * kRubbleShare;
            }
        }
        for (int kk = k + 1; kk < s.floors; ++kk)
            for (int col : cols) {
                const int c = kk * per + col;
                if (s.cell[size_t(c)] == TowerCell::Standing) {
                    s.cell[size_t(c)] = TowerCell::Falling;
                    b.cells.push_back(c);
                    b.mass += s.cellMass(c);
                }
            }
        for (int kk = std::max(0, k - 1); kk < s.floors; ++kk)
            ++s.storeyVersion[size_t(kk)];
        if (b.cells.empty())
            continue;
        // Which way it leans: toward the side that failed (the failed bays'
        // middle against the storey's), harder for a slot or a corner.
        glm::vec3 failMid(0.0f), allMid(0.0f);
        int nf = 0, na = 0;
        for (int col = 0; col < per; ++col) {
            const glm::vec3 m = s.cellCentre(k * per + col);
            if (s.cell[size_t(k * per + col)] == TowerCell::None)
                continue;
            allMid += m;
            ++na;
        }
        for (int c : failed) {
            failMid += s.cellCentre(c);
            ++nf;
        }
        allMid /= float(std::max(1, na));
        failMid /= float(std::max(1, nf));
        glm::vec3 skew = failMid - allMid;
        skew.y = 0.0f;
        const glm::vec2 half{(s.hi.x - s.lo.x) * 0.5f, (s.hi.y - s.lo.y) * 0.5f};
        float lean = glm::length(glm::vec2(skew.x / half.x, skew.z / half.y));
        if (total && failed.size() >= size_t(standingHere)) {
            // Every column at once (a demolition, the dev button): it drops nearly straight.
            const float a = unit(m_seed) * 6.2831853f;
            skew = glm::vec3(std::cos(a), 0.0f, std::sin(a));
            lean = 0.05f + 0.1f * unit(m_seed);
        }
        if (glm::length(skew) < 1e-3f)
            skew = glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 dir = glm::normalize(skew);
        b.axis = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), dir));
        // The hinge: the standing side's far edge (whole tower) or the failed bays'
        // inner edge (a slot peeling off).
        glm::vec3 edge = mid;
        float far = -1e9f;
        for (int kk = k + 1; kk < s.floors && kk < k + 2; ++kk)
            for (int c : b.cells) {
                glm::vec3 lo, hi;
                s.cellBox(c, lo, hi);
                for (int corner = 0; corner < 4; ++corner) {
                    const glm::vec3 q{(corner & 1) ? hi.x : lo.x, 0.0f, (corner & 2) ? hi.z : lo.z};
                    const float along = -glm::dot(q, dir);
                    if (along > far) {
                        far = along;
                        edge = q;
                    }
                }
            }
        b.pivot = glm::vec3(0.0f, Skyscraper::storeyY(k + 1), 0.0f) + dir * glm::dot(edge, dir);
        b.leanMax = total ? std::clamp(lean * 0.55f, 0.02f, 0.38f) : std::clamp(0.25f + 0.3f * unit(m_seed), 0.2f, 0.55f);
        // A tall tower's concrete core outlasts the floors round it for a while.
        if (total && s.floors >= 25 && s.gx >= 3 && s.gz >= 3 && unit(m_seed) < 0.75f) {
            TowerSpire sp;
            const int top = std::max(1, std::min(k - 1, int(float(s.floors) * (0.35f + 0.25f * unit(m_seed)))));
            for (int kk = 0; kk <= top; ++kk)
                for (int col = 0; col < per; ++col) {
                    const int c = kk * per + col;
                    if (s.core(col % s.gx, col / s.gx) && s.cell[size_t(c)] == TowerCell::Standing) {
                        sp.cells.push_back(c);
                        s.owner[size_t(c)] = -2;
                    }
                }
            if (!sp.cells.empty()) {
                sp.wait = 15.0f + 10.0f * unit(m_seed);
                const float a = unit(m_seed) * 6.2831853f;
                const glm::vec3 d{std::cos(a), 0.0f, std::sin(a)};
                sp.axis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d));
                glm::vec3 lo, hi, l2, h2;
                s.cellBox(sp.cells.front(), lo, hi);
                s.cellBox(sp.cells.back(), l2, h2);
                sp.foot = glm::vec3((lo.x + h2.x) * 0.5f, 0.0f, (lo.z + h2.z) * 0.5f);
                s.spires.push_back(std::move(sp));
            }
        }
        const int16_t id = int16_t(s.blocks.size());
        for (int c : b.cells)
            s.owner[size_t(c)] = id;
        s.blocks.push_back(std::move(b));
        blockBody(s, s.blocks.back());
    }
    s.everFell = true;
    rebuildStanding(s);
    // Say so once.
    char line[160];
    std::snprintf(line, sizeof line, total ? "A %d-storey tower is coming down. Get clear!" : "Part of a %d-storey tower is coming down!", s.floors);
    m_messages.push_back({s.origin, line});
    DestructionEvent e;
    e.kind = DestructionEvent::Kind::Collapse;
    e.position = s.origin + glm::vec3(0.0f, Skyscraper::storeyY(k), 0.0f);
    e.size = 6.0f;
    e.mat = StructMat::Concrete;
    m_events.push_back(e);
}

// ---- Physics bodies ----------------------------------------------------------------------------

void SkyscraperSystem::rebuildStanding(Skyscraper& s)
{
    auto& bi = m_physics.bodies();
    for (JPH::BodyID id : s.standing)
        m_physics.removeAndDestroy(id);
    s.standing.clear();
    (void)bi;
    const int per = s.gx * s.gz;
    for (int col = 0; col < per; ++col) {
        int k = 0;
        while (k < s.floors) {
            while (k < s.floors && s.cell[size_t(k * per + col)] != TowerCell::Standing)
                ++k;
            if (k >= s.floors)
                break;
            const int k0 = k;
            while (k < s.floors && s.cell[size_t(k * per + col)] == TowerCell::Standing)
                ++k;
            glm::vec3 lo, hi, l1, h1;
            s.cellBox(k0 * per + col, lo, hi);
            s.cellBox((k - 1) * per + col, l1, h1);
            const glm::vec3 half = (glm::vec3(hi.x, h1.y, hi.z) - lo) * 0.5f;
            JPH::Ref<JPH::Shape> box = new JPH::BoxShape(toJolt(glm::max(half, glm::vec3(0.1f))));
            s.standing.push_back(m_physics.addStatic(box, s.origin + lo + half));
        }
    }
}

void SkyscraperSystem::rebuildRubble(Skyscraper& s)
{
    for (JPH::BodyID id : s.rubble)
        m_physics.removeAndDestroy(id);
    s.rubble.clear();
    const int per = s.gx * s.gz;
    for (int col = 0; col < per; ++col) {
        const float h = s.pile[size_t(col)];
        if (h < 0.4f)
            continue;
        // Only where nothing stands on it.
        if (s.cell[size_t(col)] == TowerCell::Standing)
            continue;
        glm::vec3 lo, hi;
        s.cellBox(col, lo, hi);
        const glm::vec3 half{(hi.x - lo.x) * 0.5f, h * 0.45f, (hi.z - lo.z) * 0.5f};
        JPH::Ref<JPH::Shape> box = new JPH::BoxShape(toJolt(half));
        s.rubble.push_back(m_physics.addStatic(box, s.origin + glm::vec3((lo.x + hi.x) * 0.5f, half.y, (lo.z + hi.z) * 0.5f)));
    }
    if (s.spill > 0.4f) {
        const glm::vec2 half{(s.hi.x - s.lo.x) * 0.5f, (s.hi.y - s.lo.y) * 0.5f};
        const float out = std::min(14.0f, 2.0f + s.spill * 1.4f), h = s.spill * 0.35f;
        for (int side = 0; side < 4; ++side) {
            glm::vec3 c, hs;
            if (side < 2) {
                c = {0.0f, h, (side == 0 ? -1.0f : 1.0f) * (half.y + out * 0.5f)};
                hs = {half.x + out, h, out * 0.5f};
            } else {
                c = {(side == 2 ? -1.0f : 1.0f) * (half.x + out * 0.5f), h, 0.0f};
                hs = {out * 0.5f, h, half.y};
            }
            JPH::Ref<JPH::Shape> box = new JPH::BoxShape(toJolt(hs));
            s.rubble.push_back(m_physics.addStatic(box, s.origin + c));
        }
    }
    ++s.rubbleVersion;
}

void SkyscraperSystem::blockBody(Skyscraper& s, TowerBlock& b)
{
    if (!b.body.IsInvalid()) {
        m_physics.removeAndDestroy(b.body);
        b.body = JPH::BodyID();
    }
    if (b.cells.empty())
        return;
    const int per = s.gx * s.gz;
    JPH::StaticCompoundShapeSettings compound;
    std::vector<int> lowK(size_t(per), 1 << 20), highK(size_t(per), -1);
    for (int c : b.cells) {
        const int col = c % per, k = c / per;
        lowK[size_t(col)] = std::min(lowK[size_t(col)], k);
        highK[size_t(col)] = std::max(highK[size_t(col)], k);
    }
    int parts = 0;
    for (int col = 0; col < per; ++col) {
        if (highK[size_t(col)] < 0)
            continue;
        glm::vec3 lo, hi, l1, h1;
        s.cellBox(lowK[size_t(col)] * per + col, lo, hi);
        s.cellBox(highK[size_t(col)] * per + col, l1, h1);
        const glm::vec3 half = (glm::vec3(hi.x, h1.y, hi.z) - lo) * 0.5f;
        compound.AddShape(toJolt(lo + half), JPH::Quat::sIdentity(), new JPH::BoxShape(toJolt(glm::max(half, glm::vec3(0.1f)))));
        ++parts;
    }
    if (parts == 0)
        return;
    JPH::Shape::ShapeResult r = compound.Create();
    if (r.HasError())
        return;
    const glm::mat4 m = blockTransform(s, b);
    b.body = m_physics.addKinematic(r.Get(), glm::vec3(m[3]), b.rotation);
}

// ---- The fall ------------------------------------------------------------------------------------

void SkyscraperSystem::crushStorey(Skyscraper& s, TowerBlock& b, int k)
{
    const int per = s.gx * s.gz;
    std::vector<char> inBlock(size_t(per), 0);
    for (int c : b.cells)
        inBlock[size_t(c % per)] = 1;
    float mass = 0.0f;
    glm::vec3 sum(0.0f);
    int n = 0;
    for (int col = 0; col < per; ++col) {
        if (!inBlock[size_t(col)])
            continue;
        const int c = k * per + col;
        if (s.cell[size_t(c)] != TowerCell::Standing || s.owner[size_t(c)] == -2)
            continue;
        s.cell[size_t(c)] = TowerCell::Gone;
        mass += s.cellMass(c);
        s.pile[size_t(col)] += Skyscraper::storeyH(k) * kRubbleShare;
        const glm::vec3 m = s.cellCentre(c);
        sum += m;
        ++n;
        const int i = col % s.gx, j = col / s.gx;
        if (i == 0 || j == 0 || i == s.gx - 1 || j == s.gz - 1) {
            const glm::vec3 out = glm::normalize(glm::vec3(m.x, 0.0f, m.z) + glm::vec3(0.001f, 0.0f, 0.0f));
            throwChunks(s, c, out * (4.0f + 6.0f * unit(m_seed)) + glm::vec3(0.0f, -b.speed * 0.6f, 0.0f), 2);
        }
    }
    if (n == 0)
        return;
    ++s.crushedStoreys;
    s.spill += Skyscraper::storeyH(k) * 0.05f;
    // The storey's mass joins the falling front (momentum shared: it was standing still).
    b.speed *= b.mass / (b.mass + mass);
    b.mass += mass;
    b.carried += Skyscraper::storeyH(k) * kRubbleShare;
    s.standingDirty = true; // its collision goes at the end of the step
    ++s.storeyVersion[size_t(k)];
    if (k + 1 < s.floors)
        ++s.storeyVersion[size_t(k + 1)];
    if (k > 0)
        ++s.storeyVersion[size_t(k - 1)];
    const glm::vec3 at = s.origin + sum / float(n);
    DestructionEvent e;
    e.kind = (s.crushedStoreys % 3 == 0) ? DestructionEvent::Kind::Land : DestructionEvent::Kind::Smash;
    e.position = at;
    e.size = mass;
    e.mat = StructMat::Concrete;
    m_events.push_back(e);
    // The storey ground to dust blows out of its faces.
    DestructionEvent jet;
    jet.kind = DestructionEvent::Kind::DustJet;
    jet.position = at;
    jet.size = 0.5f * std::max(s.hi.x - s.lo.x, s.hi.y - s.lo.y);
    jet.mat = StructMat::Concrete;
    m_events.push_back(jet);
}

void SkyscraperSystem::crushOwn(Skyscraper& s, TowerBlock& b)
{
    // At the ground: the block crushes from its bottom storey up (crush-up).
    const int per = s.gx * s.gz;
    float mass = 0.0f;
    glm::vec3 sum(0.0f);
    int n = 0;
    for (size_t a = 0; a < b.cells.size();) {
        const int c = b.cells[a];
        if (c / per != b.lowest) {
            ++a;
            continue;
        }
        s.cell[size_t(c)] = TowerCell::Gone;
        s.owner[size_t(c)] = -1;
        s.pile[size_t(c % per)] += Skyscraper::storeyH(b.lowest) * kRubbleShare;
        mass += s.cellMass(c);
        sum += s.cellCentre(c);
        ++n;
        const int col = c % per, i = col % s.gx, j = col / s.gx;
        if ((i == 0 || j == 0 || i == s.gx - 1 || j == s.gz - 1) && unit(m_seed) < 0.6f) {
            const glm::vec3 m = s.cellCentre(c);
            const glm::vec3 out = glm::normalize(glm::vec3(m.x, 0.0f, m.z) + glm::vec3(0.001f, 0.0f, 0.0f));
            throwChunks(s, c, out * (3.0f + 5.0f * unit(m_seed)), 1);
        }
        b.cells[a] = b.cells.back();
        b.cells.pop_back();
    }
    b.mass = std::max(1.0f, b.mass - mass);
    s.spill += Skyscraper::storeyH(b.lowest) * 0.06f;
    ++s.crushedStoreys;
    ++b.lowest;
    ++b.version;
    for (int kk = std::max(0, b.lowest - 2); kk < std::min(s.floors, b.lowest + 1); ++kk)
        ++s.storeyVersion[size_t(kk)];
    if (n > 0) {
        DestructionEvent e;
        e.kind = DestructionEvent::Kind::Land;
        glm::vec3 m = sum / float(n);
        e.position = s.origin + glm::vec3(m.x, 1.0f, m.z);
        e.size = mass;
        e.mat = StructMat::Concrete;
        m_events.push_back(e);
        // Crushed on the pile: its dust blows out low, over the rubble.
        DestructionEvent jet;
        jet.kind = DestructionEvent::Kind::DustJet;
        jet.position = s.origin + glm::vec3(m.x, std::max(2.0f, s.pile[size_t(b.cells.empty() ? 0 : b.cells[0] % per)]), m.z);
        jet.size = 0.5f * std::max(s.hi.x - s.lo.x, s.hi.y - s.lo.y);
        jet.mat = StructMat::Concrete;
        m_events.push_back(jet);
    }
}

void SkyscraperSystem::stepBlock(Skyscraper& s, TowerBlock& b, float dt)
{
    if (b.done)
        return;
    if (b.delay > 0.0f) {
        // The groan before it goes: dust shaken out of the failing storey.
        b.delay -= dt;
        s.groan -= dt;
        if (s.groan <= 0.0f) {
            s.groan = 0.25f + 0.3f * unit(m_seed);
            DestructionEvent e;
            e.kind = unit(m_seed) < 0.5f ? DestructionEvent::Kind::Creak : DestructionEvent::Kind::Snap;
            const int c = b.cells[size_t(unit(m_seed) * float(b.cells.size())) % b.cells.size()];
            glm::vec3 m = s.cellCentre(c);
            m.y = Skyscraper::storeyY(b.lowest);
            e.position = s.origin + m;
            e.mat = StructMat::Concrete;
            m_events.push_back(e);
        }
        return;
    }
    const int per = s.gx * s.gz;
    // The ground under the block's bays (the rubble already there).
    float ground = 0.0f;
    int counted = 0;
    for (int c : b.cells)
        if (c / per == b.lowest) {
            ground += s.pile[size_t(c % per)];
            ++counted;
        }
    ground = counted > 0 ? ground / float(counted) : 0.0f;
    const float bottom = Skyscraper::storeyY(b.lowest) - b.drop - b.carried;
    float resist = 0.0f;
    bool contact = false;
    if (b.front >= 0) {
        if (bottom <= Skyscraper::storeyY(b.front + 1)) {
            // On the storey below: its columns buckle and fight it, and it goes.
            contact = true;
            float cap = 0.0f;
            for (int c : b.cells)
                if (c / per == b.lowest) {
                    const int below = b.front * per + c % per;
                    if (s.cell[size_t(below)] == TowerCell::Standing)
                        cap += capacity(s, below);
                }
            resist = kCrushResist * cap;
            crushStorey(s, b, b.front);
            --b.front;
        }
    } else if (bottom <= ground + 0.05f) {
        contact = true;
        resist = b.mass * kG * 0.6f; // crushing itself on the pile
        crushOwn(s, b);
        if (b.cells.empty()) {
            b.done = true;
            if (!b.body.IsInvalid()) {
                m_physics.removeAndDestroy(b.body);
                b.body = JPH::BodyID();
            }
            // The cloud where it all came down.
            DestructionEvent e;
            e.kind = DestructionEvent::Kind::Collapse;
            e.position = s.origin + glm::vec3(0.0f, 0.5f, 0.0f);
            e.size = std::max(s.hi.x - s.lo.x, s.hi.y - s.lo.y) * (b.partial ? 0.6f : 1.4f);
            e.mat = StructMat::Concrete;
            m_events.push_back(e);
            // And the surge down the streets, sized by what came down.
            DestructionEvent surge;
            surge.kind = DestructionEvent::Kind::DustSurge;
            surge.position = e.position;
            surge.size = (b.partial ? 0.5f : 1.0f) * s.height();
            surge.mat = StructMat::Concrete;
            m_events.push_back(surge);
            rebuildRubble(s);
            return;
        }
        blockBody(s, b);
    }
    const float a = kG - (contact ? resist / std::max(1.0f, b.mass) : 0.0f);
    b.speed = std::max(contact ? 0.5f : 0.0f, b.speed + a * dt);
    b.drop += b.speed * dt;
    // Lean grows over the first few storeys of the fall, then holds.
    const float progress = std::clamp(b.drop / (Skyscraper::storeyH(1) * (b.partial ? 2.0f : 5.0f)), 0.0f, 1.0f);
    b.lean = b.leanMax * progress * progress * (3.0f - 2.0f * progress);
    b.rotation = glm::angleAxis(b.lean, b.axis);
    if (!b.body.IsInvalid()) {
        const glm::mat4 m = blockTransform(s, b);
        m_physics.moveKinematic(b.body, glm::vec3(m[3]), b.rotation, dt);
    }
}

void SkyscraperSystem::stepSpire(Skyscraper& s, TowerSpire& sp, float dt)
{
    if (sp.down)
        return;
    if (!sp.falling) {
        // Stands only once the floors round it are gone.
        for (const TowerBlock& b : s.blocks)
            if (!b.done)
                return;
        sp.wait -= dt;
        if (sp.wait > 0.0f)
            return;
        sp.falling = true;
        sp.rate = 0.02f;
        for (int c : sp.cells)
            s.cell[size_t(c)] = TowerCell::Falling;
        for (int k = 0; k < s.floors; ++k)
            ++s.storeyVersion[size_t(k)];
        rebuildStanding(s);
        DestructionEvent e;
        e.kind = DestructionEvent::Kind::Snap;
        e.position = s.origin + sp.foot + glm::vec3(0.0f, 2.0f, 0.0f);
        e.mat = StructMat::Concrete;
        m_events.push_back(e);
        m_messages.push_back({s.origin, "The core is going over!"});
    }
    // A stick toppling about its foot: angular acceleration 3 g sin(a) / (2 L).
    float height = 0.0f;
    for (int c : sp.cells)
        height = std::max(height, s.cellCentre(c).y + 1.7f);
    sp.rate += 1.5f * kG * std::sin(std::max(sp.angle, 0.02f)) / std::max(5.0f, height) * dt;
    sp.angle += sp.rate * dt;
    ++sp.version;
    if (sp.angle < 1.45f)
        return;
    // Down: it breaks up along the street where it fell.
    sp.down = true;
    const glm::vec3 fallDir = glm::cross(sp.axis, glm::vec3(0.0f, 1.0f, 0.0f)) * -1.0f;
    for (int c : sp.cells) {
        s.cell[size_t(c)] = TowerCell::Gone;
        s.owner[size_t(c)] = -1;
    }
    s.spill += height * 0.04f;
    const int pieces = std::clamp(int(height / 12.0f), 2, 8);
    for (int p = 0; p < pieces; ++p) {
        const float along = (float(p) + 0.5f) / float(pieces) * height;
        DestructionEvent e;
        e.kind = DestructionEvent::Kind::Land;
        e.position = s.origin + sp.foot + fallDir * along + glm::vec3(0.0f, 1.0f, 0.0f);
        e.size = 400000.0f;
        e.mat = StructMat::Concrete;
        m_events.push_back(e);
    }
    DestructionEvent e;
    e.kind = DestructionEvent::Kind::Collapse;
    e.position = s.origin + sp.foot + fallDir * height * 0.5f;
    e.size = height * 0.5f;
    e.mat = StructMat::Concrete;
    m_events.push_back(e);
    rebuildRubble(s);
}

void SkyscraperSystem::throwChunks(Skyscraper& s, int c, const glm::vec3& push, int count)
{
    for (int n = 0; n < count; ++n) {
        TowerChunk ch;
        glm::vec3 lo, hi;
        s.cellBox(c, lo, hi);
        const glm::vec3 m = (lo + hi) * 0.5f;
        const glm::vec3 out = glm::normalize(glm::vec3(m.x, 0.0f, m.z) + glm::vec3(0.001f, 0.0f, 0.0f));
        // On the bay's outer face, somewhere along it.
        const glm::vec3 side = glm::vec3(-out.z, 0.0f, out.x);
        const float w = std::abs(out.x) > std::abs(out.z) ? hi.z - lo.z : hi.x - lo.x;
        ch.position = s.origin + glm::vec3(m.x, lo.y + 0.5f, m.z) +
                      out * (std::abs(out.x) > std::abs(out.z) ? (hi.x - lo.x) * 0.5f : (hi.z - lo.z) * 0.5f) +
                      side * (unit(m_seed) - 0.5f) * w * 0.9f;
        const float big = unit(m_seed);
        ch.half = glm::vec3(0.35f + 1.1f * big, 0.12f + 0.25f * unit(m_seed), 0.3f + 0.9f * unit(m_seed));
        // Clear of the face, so it never starts inside what's still standing
        // (Jolt pushing overlaps apart is both violent and slow).
        ch.position += out * (glm::length(ch.half) + 0.15f);
        const float grey = 0.45f + 0.25f * unit(m_seed);
        ch.colour = (s.glass && unit(m_seed) < 0.3f) ? glm::vec3(0.25f, 0.3f, 0.33f) : glm::vec3(grey, grey * 0.97f, grey * 0.93f);
        ch.rotation = glm::angleAxis(unit(m_seed) * 6.28f, glm::normalize(glm::vec3(unit(m_seed) - 0.5f, unit(m_seed), unit(m_seed) - 0.5f) + 0.01f));
        if (m_activeChunks < kMaxActiveChunks) {
            JPH::Ref<JPH::Shape> box = new JPH::BoxShape(toJolt(ch.half));
            const float mass = 2400.0f * 8.0f * ch.half.x * ch.half.y * ch.half.z;
            ch.body = m_physics.addDynamic(box, ch.position, ch.rotation, mass);
            auto& bi = m_physics.bodies();
            bi.SetLinearVelocity(ch.body, toJolt(push + glm::vec3(unit(m_seed) - 0.5f, unit(m_seed) * 0.5f, unit(m_seed) - 0.5f) * 3.0f));
            bi.SetAngularVelocity(ch.body, toJolt(glm::vec3(unit(m_seed) - 0.5f, unit(m_seed) - 0.5f, unit(m_seed) - 0.5f) * 6.0f));
            ++m_activeChunks;
            s.chunks.push_back(ch);
        }
    }
}

void SkyscraperSystem::stepChunks(Skyscraper& s, float dt)
{
    auto& bi = m_physics.bodies();
    for (TowerChunk& ch : s.chunks) {
        if (ch.body.IsInvalid())
            continue;
        ch.age += dt;
        ch.position = toGlm(bi.GetPosition(ch.body));
        ch.rotation = toGlm(bi.GetRotation(ch.body));
        const float v = glm::length(toGlm(bi.GetLinearVelocity(ch.body)));
        ch.still = v < 0.7f ? ch.still + dt : 0.0f;
        if (ch.still > 0.6f || ch.age > 9.0f || ch.position.y < -50.0f) {
            // Settled (or long enough): part of the rubble from now on.
            m_physics.removeAndDestroy(ch.body);
            ch.body = JPH::BodyID();
            --m_activeChunks;
        }
    }
    if (s.chunks.size() > kMaxFrozenChunks) {
        // Drop the oldest frozen ones (lost in the pile anyway).
        size_t drop = s.chunks.size() - kMaxFrozenChunks;
        s.chunks.erase(std::remove_if(s.chunks.begin(), s.chunks.end(),
                                      [&](const TowerChunk& ch) {
                                          if (drop > 0 && ch.body.IsInvalid()) {
                                              --drop;
                                              return true;
                                          }
                                          return false;
                                      }),
                       s.chunks.end());
    }
}

void SkyscraperSystem::finish(Skyscraper& s)
{
    for (const TowerBlock& b : s.blocks)
        if (!b.done)
            return;
    for (const TowerSpire& sp : s.spires)
        if (!sp.down)
            return;
    for (const TowerChunk& ch : s.chunks)
        if (!ch.body.IsInvalid())
            return;
    if (s.failStorey >= 0)
        return;
    s.blocks.clear();
    s.spires.clear();
    std::fill(s.owner.begin(), s.owner.end(), int16_t(-1));
    s.phase = Skyscraper::Phase::Down;
    rebuildStanding(s);
    rebuildRubble(s);
}

void SkyscraperSystem::step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush)
{
    if (m_towers.empty())
        return;
    redline::profile::Scope scope("destruction: skyscrapers");
    for (auto& tp : m_towers) {
        Skyscraper& s = *tp;
        if (s.phase == Skyscraper::Phase::Waking) {
            if (s.building && s.building->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                s.mesh = s.building->get();
                s.building.reset();
                goLive(s);
            }
            continue;
        }
        if (s.phase != Skyscraper::Phase::Live)
            continue;
        s.t += dt;
        // Chunks only near the player; further out the dust and the rubble say it.
        const bool nearPlayer = glm::distance(glm::vec2(playerPos.x, playerPos.z), glm::vec2(s.origin.x, s.origin.z)) < kChunkReach;
        const int before = m_activeChunks;
        if (!nearPlayer)
            m_activeChunks = kMaxActiveChunks; // (throwChunks: none)
        for (TowerBlock& b : s.blocks)
            stepBlock(s, b, dt);
        if (s.standingDirty) {
            s.standingDirty = false;
            rebuildStanding(s);
        }
        if (!nearPlayer)
            m_activeChunks = before;
        for (TowerSpire& sp : s.spires)
            stepSpire(s, sp, dt);
        stepChunks(s, dt);
        // What falls on people.
        for (const TowerBlock& b : s.blocks) {
            if (b.done || b.delay > 0.0f || b.speed < 2.0f)
                continue;
            const int per = s.gx * s.gz;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (int c : b.cells)
                if (c / per == b.lowest) {
                    glm::vec3 l, h;
                    s.cellBox(c, l, h);
                    lo = glm::min(lo, l);
                    hi = glm::max(hi, h);
                }
            const float bottom = s.origin.y + Skyscraper::storeyY(b.lowest) - b.drop - b.carried;
            auto under = [&](const glm::vec3& who, float pad) {
                const glm::vec3 l = who - s.origin;
                return l.x > lo.x - pad && l.x < hi.x + pad && l.z > lo.z - pad && l.z < hi.z + pad && who.y < bottom + 0.5f && who.y > bottom - 4.0f;
            };
            if (under(playerPos + glm::vec3(0.0f, 0.9f, 0.0f), 1.0f)) {
                playerDamage += 200.0f;
                playerPush += glm::vec3(0.0f, -b.speed, 0.0f);
            }
            if (people)
                for (auto& person : people->people())
                    if (glm::distance(glm::vec2(person->position.x, person->position.z), glm::vec2(s.origin.x, s.origin.z)) < 90.0f &&
                        under(person->position + glm::vec3(0.0f, 0.9f, 0.0f), 1.0f))
                        people->injure(*person, glm::vec3(0.0f, -b.speed, 0.0f), 1.0f);
        }
        // Anything new on top of what came down (the falling mass overloads what's left).
        if (s.failStorey < 0) {
            bool allDone = true;
            for (const TowerBlock& b : s.blocks)
                allDone = allDone && b.done;
            if (allDone && settleLoads(s))
                startFalls(s);
        }
        finish(s);
    }
}

// ---- Construction, saves -----------------------------------------------------------------------

void SkyscraperSystem::clearRuin(uint64_t seed)
{
    Skyscraper* s = find(seed);
    if (!s)
        return;
    for (JPH::BodyID id : s->rubble)
        m_physics.removeAndDestroy(id);
    for (JPH::BodyID id : s->standing)
        m_physics.removeAndDestroy(id);
    s->rubble.clear();
    s->standing.clear();
    for (TowerChunk& ch : s->chunks)
        if (!ch.body.IsInvalid()) {
            m_physics.removeAndDestroy(ch.body);
            --m_activeChunks;
        }
    s->chunks.clear();
    std::fill(s->pile.begin(), s->pile.end(), 0.0f);
    s->spill = 0.0f;
    for (TowerCell& c : s->cell)
        if (c != TowerCell::None)
            c = TowerCell::Gone;
    for (uint32_t& v : s->storeyVersion)
        ++v;
    ++s->rubbleVersion;
}

void SkyscraperSystem::restore(uint64_t seed)
{
    for (size_t a = 0; a < m_towers.size(); ++a) {
        Skyscraper& s = *m_towers[a];
        if (s.seed != seed)
            continue;
        clearRuin(seed);
        for (TowerBlock& b : s.blocks)
            if (!b.body.IsInvalid())
                m_physics.removeAndDestroy(b.body);
        setLotRemoved(seed, false);
        rebuildChunks(s);
        m_towers.erase(m_towers.begin() + long(a));
        return;
    }
}

void SkyscraperSystem::save(std::ostream& out) const
{
    for (const auto& tp : m_towers) {
        const Skyscraper& s = *tp;
        bool any = false;
        for (TowerCell c : s.cell)
            any = any || c == TowerCell::Gone || c == TowerCell::Falling;
        if (!any)
            continue; // only scratched: forgotten
        out << "skyscraper " << s.seed << ' ' << s.bx << ' ' << s.bz << ' ' << s.lot << ' ';
        for (TowerCell c : s.cell)
            out << (c == TowerCell::Standing ? 'S' : (c == TowerCell::None ? '.' : 'x'));
        char buf[32];
        std::snprintf(buf, sizeof buf, " %.2f", s.spill);
        out << buf;
        for (float p : s.pile) {
            std::snprintf(buf, sizeof buf, " %.2f", p);
            out << buf;
        }
        out << '\n';
    }
}

bool SkyscraperSystem::loadLine(const std::string& line)
{
    if (line.rfind("skyscraper ", 0) != 0)
        return false;
    std::istringstream in(line.substr(11));
    uint64_t seed = 0;
    int bx = 0, bz = 0, lot = 0;
    std::string cells;
    in >> seed >> bx >> bz >> lot >> cells;
    const World& w = *m_world;
    if (!in || bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
        return true;
    const BlockPlan plan = w.planBlock(bx, bz);
    if (lot < 0 || size_t(lot) >= plan.lots.size() || plan.lots[size_t(lot)].seed != seed)
        return true;
    Skyscraper& s = touch(bx, bz, lot);
    if (cells.size() != s.cell.size())
        return true;
    for (size_t c = 0; c < cells.size(); ++c)
        if (s.cell[c] != TowerCell::None)
            s.cell[c] = cells[c] == 'S' ? TowerCell::Standing : TowerCell::Gone;
    in >> s.spill;
    for (float& p : s.pile)
        in >> p;
    s.loaded = true;
    s.phase = Skyscraper::Phase::Damaged;
    s.failStorey = -1;
    wake(s);
    return true;
}

void SkyscraperSystem::clear()
{
    for (auto& tp : m_towers) {
        Skyscraper& s = *tp;
        if (s.building && s.building->valid())
            s.building->wait();
        for (JPH::BodyID id : s.standing)
            m_physics.removeAndDestroy(id);
        for (JPH::BodyID id : s.rubble)
            m_physics.removeAndDestroy(id);
        for (TowerBlock& b : s.blocks)
            if (!b.body.IsInvalid())
                m_physics.removeAndDestroy(b.body);
        for (TowerChunk& ch : s.chunks)
            if (!ch.body.IsInvalid())
                m_physics.removeAndDestroy(ch.body);
        if (s.phase != Skyscraper::Phase::Damaged && s.phase != Skyscraper::Phase::Waking) {
            setLotRemoved(s.seed, false);
            rebuildChunks(s);
        }
    }
    m_towers.clear();
    m_activeChunks = 0;
}

} // namespace sandbox::destruction
