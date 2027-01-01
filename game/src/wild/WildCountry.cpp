#include "WildCountry.h"
#include "../roads/RoadNetwork.h"
#include "Foliage.h"

#include "GroundMeshes.h"
#include "Island.h"
#include "Random.h"
#include "Signs.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <memory>
#include <mutex>

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace sandbox::wild {

namespace {

constexpr float kPi = 3.14159265f;

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float noise2(glm::vec2 p, uint64_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto corner = [&](float dx, float dz) {
        return float(hashOf(seed, int64_t(i.x + dx), int64_t(i.y + dz)) >> 40) / float(1 << 24);
    };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), u.x), glm::mix(corner(0, 1), corner(1, 1), u.x), u.y);
}

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    // Turns local +Z (the front) toward (sin yaw, 0, cos yaw).
    return glm::mat3(glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c));
}

bool countryRoadBeside(const World& w, int bx, int bz, int& side)
{
    // 0: low-Z road, 1: high-Z, 2: low-X, 3: high-X
    const RoadKind k[4] = {w.roadX(bx, bz), w.roadX(bx, bz + 1), w.roadZ(bx, bz), w.roadZ(bx + 1, bz)};
    for (int i = 0; i < 4; ++i)
        if (k[i] == RoadKind::Country) {
            side = i;
            return true;
        }
    return false;
}

float heightRange(const World& w, glm::vec2 lo, glm::vec2 hi, float* lowest = nullptr, float* highest = nullptr)
{
    float mn = 1e9f, mx = -1e9f;
    for (int j = 0; j <= 4; ++j)
        for (int i = 0; i <= 4; ++i) {
            const float h = groundAt(w, glm::mix(lo, hi, glm::vec2(float(i), float(j)) * 0.25f));
            mn = std::min(mn, h);
            mx = std::max(mx, h);
        }
    if (lowest)
        *lowest = mn;
    if (highest)
        *highest = mx;
    return mx - mn;
}

// The level a building's foundation pad is cut to (see pad() below).
float padBase(const World& w, glm::vec2 centre, float yaw, glm::vec2 half)
{
    float lowest = 1e9f, highest = -1e9f;
    const glm::mat3 r = yawMatrix(yaw);
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const glm::vec3 p = r * glm::vec3(half.x * float(i) * 0.5f, 0.0f, half.y * float(j) * 0.5f);
            const float h = groundAt(w, centre + glm::vec2(p.x, p.z));
            lowest = std::min(lowest, h);
            highest = std::max(highest, h);
        }
    return glm::mix(lowest, highest, 0.6f) + 0.15f;
}

} // namespace

// ---------------------------------------------------------------------------

float approachClearing(const World& world, glm::vec2 p)
{
    float best = 0.0f;
    float jitter = -1.0f; // (worked out only near a fan)
    for (const AirportRunwayLine& r : kAirportRunways)
        for (int end = 0; end < 2; ++end) {
            const float d = end ? p.x - r.x1 : r.x0 - p.x;
            if (d <= 0.0f || d > 3300.0f)
                continue;
            const float side = std::abs(p.y - r.z) - (150.0f + 0.15f * d);
            if (side > 160.0f)
                continue;
            if (jitter < 0.0f) {
                const uint64_t seed = world.settings().seed;
                jitter = noise2(p / 70.0f, seed + 77) * 0.7f + noise2(p / 23.0f, seed + 78) * 0.3f;
            }
            // The edge wanders 40-150 m out from the fan; the far end fades out past 3 km.
            const float edge = 40.0f + 110.0f * jitter;
            const float c = (1.0f - smooth(edge - 50.0f, edge, side)) * (1.0f - smooth(3000.0f, 3300.0f, d));
            best = std::max(best, c);
        }
    return best;
}

float forestCover(const World& world, glm::vec2 p)
{
    const uint64_t seed = world.settings().seed;
    const float f = noise2(p / 600.0f, seed + 31) * 0.8f + noise2(p / 170.0f, seed + 32) * 0.2f;
    float cover = smooth(0.4f, 0.62f, f);
    const Island& island = world.island();
    const float m = island.mountainAmount(p);
    const float h = island.heightAt(p);
    if (m > 0.12f)
        cover = std::max(cover, 0.6f * smooth(0.12f, 0.3f, m));
    const RiverInfo r = island.river(p);
    if (!r.walled && r.distance < r.halfWidth + 140.0f)
        cover = std::max(cover, 0.55f); // woods along the rivers
    // Thinning out to the tree line, and none on the high tops.
    cover *= 1.0f - smooth(430.0f, 600.0f, h);
    if (world.density(p) > 0.05f)
        cover *= 0.3f;
    cover *= 1.0f - approachClearing(world, p); // mown under the runway approaches
    return std::clamp(cover, 0.0f, 1.0f);
}

WildCountry::WildCountry(const World& w)
{
    placeStore(w);
    placeTrails(w);
    placeOthers(w);

    // Index the trails.
    m_gridOrigin = w.origin();
    m_gridN = int(std::ceil(w.sizeMetres() / m_gridCell));
    m_grid.assign(size_t(m_gridN) * size_t(m_gridN), Cell{});
    for (size_t t = 0; t < m_trails.size(); ++t) {
        const auto& pts = m_trails[t].points;
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const glm::vec2 lo = glm::min(pts[i], pts[i + 1]) - glm::vec2(8.0f), hi = glm::max(pts[i], pts[i + 1]) + glm::vec2(8.0f);
            const int x0 = std::max(0, int((lo.x - m_gridOrigin.x) / m_gridCell)), x1 = std::min(m_gridN - 1, int((hi.x - m_gridOrigin.x) / m_gridCell));
            const int z0 = std::max(0, int((lo.y - m_gridOrigin.y) / m_gridCell)), z1 = std::min(m_gridN - 1, int((hi.y - m_gridOrigin.y) / m_gridCell));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    m_grid[size_t(z) * size_t(m_gridN) + size_t(x)].segments.push_back({uint16_t(t), uint16_t(i)});
        }
    }
}

const Poi* WildCountry::find(PoiKind kind) const
{
    for (const Poi& p : m_pois)
        if (p.kind == kind)
            return &p;
    return nullptr;
}

float WildCountry::trailDistance(glm::vec2 p) const
{
    const int x = int((p.x - m_gridOrigin.x) / m_gridCell), z = int((p.y - m_gridOrigin.y) / m_gridCell);
    if (x < 0 || z < 0 || x >= m_gridN || z >= m_gridN)
        return 1e9f;
    float best = 1e9f;
    for (const auto& [t, i] : m_grid[size_t(z) * size_t(m_gridN) + size_t(x)].segments) {
        const auto& pts = m_trails[t].points;
        best = std::min(best, segmentDistance(p, pts[i], pts[size_t(i) + 1]));
    }
    return best;
}

bool WildCountry::nearPoi(glm::vec2 p, float margin) const
{
    for (const Poi& q : m_pois)
        if (glm::distance(q.position, p) < q.radius + margin)
            return true;
    return false;
}

void WildCountry::placeStore(const World& w)
{
    // On a country road at the edge of Fairhaven, the town under the mountains.
    glm::vec2 target(-4700.0f, -600.0f);
    for (const Settlement& s : w.settlements())
        if (s.name == "Fairhaven")
            target = s.centre + glm::vec2(-(s.radius + 140.0f), 60.0f);
    const int tbx = w.blockX(target.x), tbz = w.blockZ(target.y);
    // The flattest roadside block near there (widening the search, then the
    // tolerance, until one turns up: Fairhaven sits right under the mountains).
    float bestScore = 1e9f;
    int bestX = tbx, bestZ = tbz, bestSide = 0;
    for (float tolerance : {4.0f, 8.0f, 16.0f, 1e9f}) {
        for (int r = 0; r <= 45; ++r)
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r)
                        continue;
                    const int bx = tbx + dx, bz = tbz + dz;
                    if (w.blockKind(bx, bz) != BlockKind::Rural)
                        continue;
                    int side;
                    if (!countryRoadBeside(w, bx, bz, side))
                        continue;
                    // The block and a margin round it (the slope beyond the lot matters too).
                    const glm::vec2 lo = w.blockMin(bx, bz) - glm::vec2(20.0f);
                    const glm::vec2 hi = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize + 20.0f);
                    const float range = heightRange(w, lo, hi);
                    if (range > tolerance || groundAt(w, (lo + hi) * 0.5f) < 1.0f)
                        continue;
                    const float score = range * 60.0f + glm::distance((lo + hi) * 0.5f, target);
                    if (score < bestScore) {
                        bestScore = score;
                        bestX = bx;
                        bestZ = bz;
                        bestSide = side;
                    }
                }
        if (bestScore < 1e9f)
            break;
    }
    const glm::vec2 lo = w.blockMin(bestX, bestZ), mid = lo + glm::vec2(w.settings().blockSize * 0.5f);
    // Face the road.
    const float yaws[4] = {kPi, 0.0f, -kPi * 0.5f, kPi * 0.5f};
    Poi store{PoiKind::OutdoorStore, mid, yaws[bestSide], "Ironback Outdoor World", 34.0f};
    // The building stands toward the back of the block, its parking lot toward the road.
    const glm::vec2 front(std::sin(store.yaw), std::cos(store.yaw));
    store.position = mid - front * 8.0f;
    m_pois.push_back(store);
    // The counter (the clerk stands behind it) and the shop floor, for the
    // interaction prompt and the indoor sound.
    const float base = padBase(w, store.position, store.yaw, {20.0f, 24.0f});
    const glm::mat3 r = yawMatrix(store.yaw);
    const glm::vec3 origin(store.position.x, base, store.position.y);
    m_counter = origin + r * glm::vec3(0.0f, 1.1f, -2.9f); // the customer's side
    for (float x : {-14.7f, 14.7f})
        for (float z : {-8.7f, 8.7f})
            for (float y : {0.0f, 5.2f})
                m_room.include(origin + r * glm::vec3(x, y, z));
}

void WildCountry::placeTrails(const World& w)
{
    const Island& island = w.island();
    const int n = w.blocksPerSide();
    for (const Island::Tarn& t : island.tarns()) {
        // The nearest country road to the lake: a trailhead there.
        const int tbx = w.blockX(t.centre.x), tbz = w.blockZ(t.centre.y);
        float best = 1e9f;
        int hx = -1, hz = -1, hs = 0;
        for (int dz = -40; dz <= 40; ++dz)
            for (int dx = -40; dx <= 40; ++dx) {
                const int bx = tbx + dx, bz = tbz + dz;
                if (bx < 0 || bz < 0 || bx >= n || bz >= n || w.blockKind(bx, bz) != BlockKind::Rural)
                    continue;
                int side;
                if (!countryRoadBeside(w, bx, bz, side))
                    continue;
                const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
                const float d = glm::distance(mid, t.centre);
                if (d < best && d > t.radius + 150.0f) {
                    best = d;
                    hx = bx;
                    hz = bz;
                    hs = side;
                }
            }
        if (hx < 0 || best > 4500.0f)
            continue;
        const glm::vec2 lo = w.blockMin(hx, hz);
        const float bs = w.settings().blockSize;
        glm::vec2 head = lo + glm::vec2(bs * 0.5f);
        const glm::vec2 edge[4] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
        head += edge[hs] * (bs * 0.5f - 10.0f);
        Poi th{PoiKind::Trailhead, head, std::atan2(edge[hs].x, edge[hs].y), t.name + " Trail", 9.0f};
        m_pois.push_back(th);

        // Walk the trail up to the lake, keeping to gentle slopes.
        Trail trail;
        trail.name = t.name + " Trail";
        glm::vec2 p = head - edge[hs] * 6.0f;
        trail.points.push_back(p);
        glm::vec2 dir = glm::normalize(t.centre - p);
        for (int k = 0; k < 900; ++k) {
            const glm::vec2 toLake = t.centre - p;
            if (glm::length(toLake) < t.radius + 12.0f)
                break;
            const glm::vec2 want = glm::normalize(toLake);
            const float h0 = groundAt(w, p);
            float bestCost = 1e9f;
            glm::vec2 bestDir = want;
            for (int c = -6; c <= 6; ++c) {
                const float a = float(c) * 0.2f;
                const glm::vec2 d(dir.x * std::cos(a) - dir.y * std::sin(a), dir.x * std::sin(a) + dir.y * std::cos(a));
                const glm::vec2 q = p + d * 10.0f;
                const float h = groundAt(w, q);
                const float slope = std::abs(h - h0) / 10.0f;
                float cost = std::max(0.0f, slope - 0.12f) * 40.0f + (1.0f - glm::dot(d, want)) * 3.0f + std::abs(a) * 0.3f;
                if (h < 0.4f || island.inlandWater(q))
                    cost += 100.0f;
                if (cost < bestCost) {
                    bestCost = cost;
                    bestDir = d;
                }
            }
            dir = glm::normalize(dir * 0.3f + bestDir * 0.7f);
            p += dir * 10.0f;
            trail.points.push_back(p);
        }
        m_trails.push_back(std::move(trail));
    }
}

void WildCountry::placeOthers(const World& w)
{
    const Island& island = w.island();
    const auto& tarns = island.tarns();
    Random rng(hashOf(w.settings().seed, 7001));

    // Cabins by the first few lakes.
    for (size_t i = 0; i < tarns.size() && i < 4; ++i) {
        const Island::Tarn& t = tarns[i];
        for (int tries = 0; tries < 16; ++tries) {
            const float a = rng.range(0.0f, 2.0f * kPi);
            const glm::vec2 p = t.centre + glm::vec2(std::cos(a), std::sin(a)) * (t.radius + 30.0f);
            if (heightRange(w, p - glm::vec2(6.0f), p + glm::vec2(6.0f)) < 3.0f && !island.inlandWater(p)) {
                const glm::vec2 toLake = glm::normalize(t.centre - p);
                m_pois.push_back({PoiKind::Cabin, p, std::atan2(toLake.x, toLake.y), "Hunting cabin", 9.0f});
                break;
            }
        }
    }

    // Scan the island on a coarse grid for the right spots.
    struct Candidate {
        glm::vec2 p;
        float score;
    };
    std::vector<Candidate> stands, mines, crashes, meadows, dens, meadowsLoose, densLoose, minesLoose, crashesLoose;
    const float size = w.sizeMetres();
    for (float z = 300.0f; z < size - 300.0f; z += 170.0f)
        for (float x = 300.0f; x < size - 300.0f; x += 170.0f) {
            const glm::vec2 p = w.origin() + glm::vec2(x, z);
            const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
            if (w.blockKind(bx, bz) != BlockKind::Rural)
                continue;
            const float h = groundAt(w, p);
            if (h < 2.0f || island.inlandWater(p))
                continue;
            const float m = island.mountainAmount(p);
            const float cover = forestCover(w, p);
            const float slope = glm::length(island.slopeAt(p));
            const float jitter = noise2(p / 37.0f, 99);
            if (cover > 0.25f && cover < 0.75f && slope < 0.25f && m < 0.5f)
                stands.push_back({p, jitter});
            if (m > 0.6f && h > 200.0f && h < 420.0f && slope > 0.35f && slope < 0.8f)
                mines.push_back({p, std::abs(slope - 0.55f) + jitter * 0.2f});
            if (m > 0.45f && h > 260.0f && h < 470.0f && slope < 0.3f && cover > 0.3f)
                crashes.push_back({p, slope + jitter * 0.2f});
            if (m > 0.35f && m < 0.8f && cover < 0.35f && slope < 0.15f && h > 120.0f && h < 420.0f)
                meadows.push_back({p, slope + cover + jitter * 0.1f - p.y * 0.00004f}); // the north (low z) preferred
            if (m > 0.5f && cover > 0.4f && slope > 0.2f && slope < 0.5f && h < 430.0f)
                dens.push_back({p, jitter + p.y * 0.00004f}); // the south preferred
            // Second choices, if a world has no perfect spot.
            if (m > 0.15f && cover < 0.6f && slope < 0.3f && h > 40.0f && h < 430.0f)
                meadowsLoose.push_back({p, slope + cover + jitter * 0.1f});
            if (m > 0.3f && cover > 0.2f && slope < 0.8f && h < 450.0f)
                densLoose.push_back({p, jitter - m});
            if (m > 0.4f && slope > 0.2f && slope < 1.0f)
                minesLoose.push_back({p, std::abs(slope - 0.55f) + jitter * 0.2f});
            if (m > 0.3f && slope < 0.45f)
                crashesLoose.push_back({p, slope - h * 0.001f + jitter * 0.2f});
        }
    if (mines.empty()) mines = minesLoose;
    if (crashes.empty()) crashes = crashesLoose;
    if (meadows.empty()) meadows = meadowsLoose;
    if (dens.empty()) dens = densLoose;
    auto byScore = [](const Candidate& a, const Candidate& b) { return a.score < b.score; };
    auto take = [&](std::vector<Candidate>& list, PoiKind kind, const char* name, float radius, int count, float spacing) {
        std::sort(list.begin(), list.end(), byScore);
        int placed = 0;
        for (const Candidate& c : list) {
            if (placed >= count)
                break;
            bool clear = true;
            for (const Poi& q : m_pois)
                clear = clear && glm::distance(q.position, c.p) > std::max(spacing * (q.kind == kind ? 1.0f : 0.1f), q.radius + radius + 20.0f);
            if (!clear)
                continue;
            // Face downhill (so a mine's mouth opens out of the slope).
            const glm::vec2 down = -island.slopeAt(c.p);
            const float yaw = glm::length(down) > 1e-4f ? std::atan2(down.x, down.y) : 0.0f;
            m_pois.push_back({kind, c.p, yaw, name, radius});
            ++placed;
        }
    };
    take(stands, PoiKind::HuntingStand, "Hunting stand", 4.0f, 18, 600.0f);
    take(mines, PoiKind::Mine, "Ironback Consolidated Mine No. 3", 16.0f, 1, 1.0f);
    take(crashes, PoiKind::PlaneCrash, "Crash site of Kaskaw Air 404", 26.0f, 1, 1.0f);
    take(meadows, PoiKind::ElkMeadow, "Ghost Meadow", 60.0f, 1, 1.0f);
    take(dens, PoiKind::BearDen, "Ironjaw's Den", 14.0f, 1, 1.0f);

    // The footprints: near the northernmost lake.
    if (!tarns.empty()) {
        const Island::Tarn* north = &tarns[0];
        for (const Island::Tarn& t : tarns)
            if (t.centre.y < north->centre.y)
                north = &t;
        for (int tries = 0; tries < 24; ++tries) {
            const float a = rng.range(0.0f, 2.0f * kPi);
            const glm::vec2 p = north->centre + glm::vec2(std::cos(a), std::sin(a)) * (north->radius + 70.0f);
            if (!island.inlandWater(p) && glm::length(island.slopeAt(p)) < 0.35f) {
                m_pois.push_back({PoiKind::Bigfoot, p, a, "Sasquatch Crossing", 16.0f});
                break;
            }
        }
    }
}

const WildCountry& wildCountry(const World& world)
{
    static std::mutex lock;
    static std::map<std::pair<const World*, uint64_t>, std::unique_ptr<WildCountry>> cache;
    std::lock_guard<std::mutex> guard(lock);
    const auto key = std::make_pair(&world, world.settings().seed);
    auto it = cache.find(key);
    if (it == cache.end()) {
        if (cache.size() > 4)
            cache.clear(); // old worlds (F3)
        it = cache.emplace(key, std::make_unique<WildCountry>(world)).first;
    }
    return *it->second;
}

// ---------------------------------------------------------------------------
// Geometry

namespace {

const glm::vec3 kLog{0.42f, 0.29f, 0.18f};
const glm::vec3 kWeathered{0.48f, 0.43f, 0.37f};
const glm::vec3 kGreenRoof{0.16f, 0.27f, 0.19f};
const glm::vec3 kDirt{0.46f, 0.37f, 0.27f};
const glm::vec3 kGravel{0.62f, 0.6f, 0.56f};

// A box between two corners in a frame placed and turned on the ground.
struct Frame {
    MeshBuilder& mb;
    glm::vec3 origin;
    glm::mat3 rot;
    size_t first;
    Frame(MeshBuilder& m, glm::vec3 o, float yaw) : mb(m), origin(o), rot(yawMatrix(yaw)), first(m.vertexCount()) {}
    ~Frame() { mb.transformFrom(first, rot, origin); }
};

void pad(MeshBuilder& mb, const World& w, glm::vec2 centre, float yaw, glm::vec2 half, float& base)
{
    // Foundations: level ground cut into (or built up on) the slope.
    float lowest = 1e9f;
    const glm::mat3 r = yawMatrix(yaw);
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            const glm::vec3 p = r * glm::vec3(half.x * float(i) * 0.5f, 0.0f, half.y * float(j) * 0.5f);
            lowest = std::min(lowest, groundAt(w, centre + glm::vec2(p.x, p.z)));
        }
    base = padBase(w, centre, yaw, half);
    mb.texture = surfaces().concrete;
    {
        Frame f(mb, {centre.x, 0.0f, centre.y}, yaw);
        mb.box({-half.x, lowest - 1.0f, -half.y}, {half.x, base, half.y}, kGravel, Material::Concrete);
    }
    mb.texture = -1;
}

void gable(MeshBuilder& mb, float x0, float x1, float z0, float z1, float eave, float ridge, const glm::vec3& roof,
           const glm::vec3& wall, float overhang)
{
    // Ridge runs along X at z = mid.
    const float zm = (z0 + z1) * 0.5f;
    const float a = x0 - overhang, b = x1 + overhang, c = z0 - overhang, d = z1 + overhang;
    const float slope = (ridge - eave) / (zm - z0);
    const float eaveLow = eave - slope * overhang;
    mb.quad({b, eaveLow, d}, {a, eaveLow, d}, {a, ridge, zm}, {b, ridge, zm}, roof, Material::Plain);
    mb.quad({a, eaveLow, c}, {b, eaveLow, c}, {b, ridge, zm}, {a, ridge, zm}, roof, Material::Plain);
    // Undersides.
    mb.quad({a, eaveLow - 0.02f, d}, {b, eaveLow - 0.02f, d}, {b, ridge - 0.02f, zm}, {a, ridge - 0.02f, zm}, roof * 0.6f, Material::Plain);
    mb.quad({b, eaveLow - 0.02f, c}, {a, eaveLow - 0.02f, c}, {a, ridge - 0.02f, zm}, {b, ridge - 0.02f, zm}, roof * 0.6f, Material::Plain);
    // Gable ends.
    mb.triangle({x0, eave, z1}, {x0, ridge, zm}, {x0, eave, z0}, wall, Material::Plain);
    mb.triangle({x1, eave, z0}, {x1, ridge, zm}, {x1, eave, z1}, wall, Material::Plain);
}

void logWalls(MeshBuilder& mb, float x0, float x1, float z0, float z1, float y0, float y1, float doorHalf, float doorH,
              const glm::vec3& color, bool rounded, bool far)
{
    const float t = 0.28f;
    mb.texture = surfaces().wood;
    // Front (+Z) with a door in the middle, back and sides solid.
    mb.box({x0, y0, z1 - t}, {-doorHalf, y1, z1}, color, Material::Plain);
    mb.box({doorHalf, y0, z1 - t}, {x1, y1, z1}, color, Material::Plain);
    mb.box({-doorHalf, y0 + doorH, z1 - t}, {doorHalf, y1, z1}, color, Material::Plain);
    mb.box({x0, y0, z0}, {x1, y1, z0 + t}, color, Material::Plain);
    mb.box({x0, y0, z0}, {x0 + t, y1, z1}, color, Material::Plain);
    mb.box({x1 - t, y0, z0}, {x1, y1, z1}, color, Material::Plain);
    mb.texture = -1;
    if (rounded && !far) {
        // Log ends sticking out at the corners, one per course.
        for (float y = y0 + 0.15f; y < y1; y += 0.32f)
            for (float x : {x0 - 0.15f, x1 + 0.15f})
                for (float z : {z0 + 0.14f, z1 - 0.14f}) {
                    mb.loft({{{x - 0.18f, y, z}, 0.15f, 0.15f, color * 0.8f}, {{x + 0.18f, y, z}, 0.15f, 0.15f, color * 0.85f}},
                            {0, 1, 0}, {0, 0, 1}, 6, Material::Plain);
                }
    }
}

void buildStore(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    float base;
    pad(mb, w, poi.position, poi.yaw, {20.0f, 24.0f}, base);
    Frame f(mb, {poi.position.x, base, poi.position.y}, poi.yaw);
    // The shop: a big log lodge, 30 x 18 m, with a porch and a green tin roof.
    const float x0 = -15.0f, x1 = 15.0f, z0 = -9.0f, z1 = 9.0f, wallH = 5.2f;
    logWalls(mb, x0, x1, z0, z1, 0.0f, wallH, 1.6f, 3.0f, kLog, true, far);
    gable(mb, x0, x1, z0, z1, wallH, 8.6f, kGreenRoof, kLog * 0.9f, 0.9f);
    // The porch: a deck, posts and its own roof.
    mb.texture = surfaces().wood;
    mb.box({-9.0f, -0.3f, z1}, {9.0f, 0.15f, z1 + 3.4f}, kWeathered, Material::Plain);
    for (float x : {-8.6f, -3.0f, 3.0f, 8.6f})
        mb.box({x - 0.15f, 0.15f, z1 + 3.0f}, {x + 0.15f, 3.4f, z1 + 3.3f}, kLog * 0.85f, Material::Plain);
    mb.texture = -1;
    mb.quad({-9.3f, 3.35f, z1 + 3.6f}, {9.3f, 3.35f, z1 + 3.6f}, {9.3f, 4.3f, z1}, {-9.3f, 4.3f, z1}, kGreenRoof, Material::Plain);
    mb.quad({9.3f, 3.33f, z1 + 3.6f}, {-9.3f, 3.33f, z1 + 3.6f}, {-9.3f, 4.28f, z1}, {9.3f, 4.28f, z1}, kGreenRoof * 0.6f, Material::Plain);
    // The sign over the porch, and windows either side.
    if (const SignRef* s = signNamed("IRONBACK OUTDOOR WORLD"))
        wallSign(mb, {0.0f, 6.6f, z1 + 0.32f}, {0, 0, 1}, 1.15f, *s, 13.0f);
    if (!far)
        for (float x : {-11.5f, -6.0f, 6.0f, 11.5f})
            mb.box({x - 1.3f, 1.1f, z1 + 0.01f}, {x + 1.3f, 2.7f, z1 + 0.06f}, {0.35f, 0.4f, 0.42f}, Material::Window);
    // A giant fibreglass bass by the lot, up on a pole, mouth wide open.
    {
        const glm::vec3 at(12.5f, 0.0f, z1 + 13.0f);
        mb.cylinder(at, 0.14f, 5.0f, {0.4f, 0.4f, 0.42f}, Material::Metal, far ? 6 : 12);
        const glm::vec3 c = at + glm::vec3(0.0f, 6.2f, 0.0f);
        const glm::vec3 olive(0.32f, 0.4f, 0.16f), belly(0.88f, 0.86f, 0.7f);
        std::vector<LoftRing> body = {
            {c + glm::vec3(-3.0f, 0.15f, 0), 0.05f, 0.08f, olive}, {c + glm::vec3(-2.6f, 0.1f, 0), 0.35f, 0.75f, olive},
            {c + glm::vec3(-2.2f, 0.0f, 0), 0.18f, 0.3f, olive},   {c + glm::vec3(-1.2f, 0.0f, 0), 0.5f, 0.75f, olive},
            {c + glm::vec3(0.4f, 0.05f, 0), 0.62f, 1.0f, glm::mix(olive, belly, 0.3f)},
            {c + glm::vec3(1.8f, 0.0f, 0), 0.55f, 0.85f, olive},   {c + glm::vec3(2.7f, -0.1f, 0), 0.4f, 0.55f, olive},
            {c + glm::vec3(3.2f, -0.05f, 0), 0.32f, 0.45f, glm::vec3(0.6f, 0.15f, 0.12f)},
        };
        mb.loft(body, {0, 0, 1}, {0, 1, 0}, far ? 8 : 16, Material::Plain);
        mb.ellipsoid(c + glm::vec3(2.75f, 0.25f, 0.42f), glm::vec3(0.12f), {0.9f, 0.8f, 0.2f}, Material::Plain, 8, 6);
        mb.ellipsoid(c + glm::vec3(2.75f, 0.25f, -0.42f), glm::vec3(0.12f), {0.9f, 0.8f, 0.2f}, Material::Plain, 8, 6);
        mb.triangle(c + glm::vec3(-0.6f, 0.95f, 0), c + glm::vec3(0.9f, 0.9f, 0), c + glm::vec3(0.2f, 1.6f, 0), olive * 0.8f, Material::Plain);
        mb.triangle(c + glm::vec3(0.9f, 0.9f, 0), c + glm::vec3(-0.6f, 0.95f, 0), c + glm::vec3(0.2f, 1.6f, 0), olive * 0.8f, Material::Plain);
    }
    if (far)
        return;
    // Inside: a plank floor, the counter, racks of rifles, shelves of gear.
    mb.texture = surfaces().wood;
    mb.quadXZ(x0 + 0.3f, z0 + 0.3f, x1 - 0.3f, z1 - 0.3f, 0.02f, {0.55f, 0.4f, 0.28f}, Material::Interior);
    mb.box({-4.5f, 0.0f, -4.6f}, {4.5f, 1.05f, -3.6f}, {0.45f, 0.3f, 0.2f}, Material::Interior);
    mb.box({-4.6f, 1.05f, -4.7f}, {4.6f, 1.12f, -3.5f}, {0.3f, 0.2f, 0.13f}, Material::Interior);
    for (float x = -13.5f; x < 13.0f; x += 4.5f) {
        if (std::abs(x) < 6.0f)
            continue;
        mb.box({x, 0.0f, -2.0f}, {x + 3.2f, 1.8f, 1.6f}, {0.5f, 0.36f, 0.24f}, Material::Interior);
    }
    mb.texture = -1;
    for (int i = 0; i < 9; ++i) { // rifles on the back wall
        const float x = -6.0f + float(i) * 1.5f;
        mb.box({x, 1.4f, z0 + 0.3f}, {x + 0.07f, 2.6f, z0 + 0.36f}, {0.16f, 0.12f, 0.09f}, Material::Interior);
        mb.box({x + 0.02f, 2.1f, z0 + 0.3f}, {x + 0.05f, 3.1f, z0 + 0.35f}, {0.08f, 0.08f, 0.09f}, Material::Interior);
    }
    // Racks of boxes and bright camo gear on the shelves.
    Random rng(77);
    for (float x = -13.5f; x < 13.0f; x += 4.5f) {
        if (std::abs(x) < 6.0f)
            continue;
        for (int k = 0; k < 6; ++k) {
            const glm::vec3 col = k % 3 == 0 ? glm::vec3(0.9f, 0.45f, 0.1f) : k % 3 == 1 ? glm::vec3(0.35f, 0.38f, 0.22f) : glm::vec3(0.5f, 0.45f, 0.35f);
            const float bx = x + 0.2f + rng.range(0.0f, 2.4f), bz = rng.range(-1.8f, 1.0f);
            mb.box({bx, 1.8f, bz}, {bx + 0.5f, 1.8f + rng.range(0.2f, 0.5f), bz + 0.5f}, col, Material::Interior);
        }
    }
}

void buildTrailhead(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    float base;
    pad(mb, w, poi.position, poi.yaw, {7.0f, 5.0f}, base);
    Frame f(mb, {poi.position.x, base, poi.position.y}, poi.yaw);
    mb.texture = surfaces().wood;
    mb.box({-2.2f, 0.0f, -0.12f}, {-1.95f, 2.6f, 0.12f}, kLog, Material::Plain);
    mb.box({1.95f, 0.0f, -0.12f}, {2.2f, 2.6f, 0.12f}, kLog, Material::Plain);
    mb.box({-2.3f, 1.2f, -0.06f}, {2.3f, 2.5f, 0.06f}, kLog * 0.8f, Material::Plain);
    mb.texture = -1;
    mb.quad({-2.5f, 2.5f, 0.45f}, {2.5f, 2.5f, 0.45f}, {2.5f, 2.95f, 0.0f}, {-2.5f, 2.95f, 0.0f}, kGreenRoof, Material::Plain);
    mb.quad({2.5f, 2.5f, -0.45f}, {-2.5f, 2.5f, -0.45f}, {-2.5f, 2.95f, 0.0f}, {2.5f, 2.95f, 0.0f}, kGreenRoof, Material::Plain);
    if (const SignRef* s = signNamed("IRONBACK STATE FOREST")) {
        wallSign(mb, {0.0f, 2.05f, 0.07f}, {0, 0, 1}, 0.5f, *s, 4.2f);
        wallSign(mb, {0.0f, 2.05f, -0.07f}, {0, 0, -1}, 0.5f, *s, 4.2f);
    }
    if (!far)
        if (const SignRef* s = signNamed("NO POACHING - KASKAW DEPT OF NATURAL RESOURCES"))
            wallSign(mb, {0.0f, 1.55f, 0.07f}, {0, 0, 1}, 0.32f, *s, 4.0f);
}

void buildStand(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    const float g = groundAt(w, poi.position);
    Frame f(mb, {poi.position.x, g, poi.position.y}, poi.yaw);
    const glm::vec3 steel(0.24f, 0.26f, 0.2f);
    const float top = 4.4f;
    for (float x : {-0.55f, 0.55f})
        orientedBox(mb, {x, -0.9f}, {x, 0.0f}, 0.04f, -0.2f, top, steel, Material::Metal); // the ladder rails lean
    for (float y = 0.4f; y < top; y += 0.4f)
        mb.box({-0.55f, y, -0.5f + y * 0.11f}, {0.55f, y + 0.04f, -0.45f + y * 0.11f}, steel, Material::Metal);
    mb.box({-0.7f, top, -0.2f}, {0.7f, top + 0.08f, 1.0f}, steel, Material::Metal);
    mb.box({-0.6f, top + 0.45f, 0.3f}, {0.6f, top + 0.52f, 0.9f}, {0.3f, 0.33f, 0.22f}, Material::Plain);
    mb.box({-0.7f, top + 0.9f, 0.95f}, {0.7f, top + 0.96f, 1.0f}, steel, Material::Metal);
    if (!far)
        for (float x : {-0.68f, 0.68f})
            mb.box({x - 0.03f, top, 0.95f}, {x + 0.03f, top + 0.96f, 1.0f}, steel, Material::Metal);
}

void buildCabin(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    float base;
    pad(mb, w, poi.position, poi.yaw, {4.5f, 3.8f}, base);
    Frame f(mb, {poi.position.x, base, poi.position.y}, poi.yaw);
    logWalls(mb, -3.6f, 3.6f, -2.8f, 2.8f, 0.0f, 2.6f, 0.5f, 2.0f, kWeathered, true, far);
    gable(mb, -3.6f, 3.6f, -2.8f, 2.8f, 2.6f, 4.3f, {0.26f, 0.22f, 0.2f}, kWeathered, 0.5f);
    mb.texture = surfaces().rock;
    mb.box({2.7f, 0.0f, -1.6f}, {3.5f, 5.0f, -0.8f}, {0.55f, 0.53f, 0.5f}, Material::Plain);
    mb.texture = -1;
}

void buildMine(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    float base;
    pad(mb, w, poi.position, poi.yaw, {6.0f, 7.0f}, base);
    Frame f(mb, {poi.position.x, base, poi.position.y}, poi.yaw);
    const glm::vec3 timber(0.3f, 0.22f, 0.15f);
    // The mouth: a black tunnel into the hill (the slope rises behind it, toward -Z).
    mb.texture = surfaces().rock;
    mb.box({-3.4f, 0.0f, -9.0f}, {-2.0f, 4.6f, -2.0f}, {0.42f, 0.4f, 0.38f}, Material::Plain);
    mb.box({2.0f, 0.0f, -9.0f}, {3.4f, 4.6f, -2.0f}, {0.42f, 0.4f, 0.38f}, Material::Plain);
    mb.box({-3.4f, 3.4f, -9.0f}, {3.4f, 6.5f, -2.0f}, {0.42f, 0.4f, 0.38f}, Material::Plain);
    mb.texture = -1;
    mb.box({-2.0f, 0.0f, -9.0f}, {2.0f, 3.4f, -8.8f}, glm::vec3(0.01f), Material::Plain);
    mb.texture = surfaces().wood;
    for (float x : {-2.0f, 1.75f})
        mb.box({x, 0.0f, -2.25f}, {x + 0.25f, 3.4f, -2.0f}, timber, Material::Plain);
    mb.box({-2.3f, 3.15f, -2.3f}, {2.3f, 3.5f, -1.95f}, timber, Material::Plain);
    // Boards nailed across, half fallen.
    mb.box({-1.75f, 1.2f, -2.1f}, {1.75f, 1.45f, -2.02f}, timber * 1.2f, Material::Plain);
    orientedBox(mb, {-1.6f, -2.05f}, {1.4f, -2.05f}, 0.04f, 2.0f, 2.25f, timber * 1.1f, Material::Plain);
    mb.texture = -1;
    // Rails out of the mouth, and an ore cart left on them.
    for (float x : {-0.55f, 0.55f})
        mb.box({x - 0.04f, 0.0f, -8.5f}, {x + 0.04f, 0.12f, 6.0f}, {0.3f, 0.2f, 0.15f}, Material::Metal);
    if (!far) {
        for (float z = -8.0f; z < 6.0f; z += 0.8f)
            mb.box({-0.8f, 0.0f, z}, {0.8f, 0.08f, z + 0.18f}, timber, Material::Plain);
        mb.box({-0.65f, 0.35f, 2.0f}, {0.65f, 1.25f, 3.6f}, {0.35f, 0.22f, 0.14f}, Material::Metal);
        for (float x : {-0.55f, 0.55f})
            for (float z : {2.3f, 3.3f})
                mb.ellipsoid({x, 0.2f, z}, glm::vec3(0.06f, 0.2f, 0.2f), glm::vec3(0.15f), Material::Metal, 8, 4);
        if (const SignRef* s = signNamed("IRONBACK CONSOLIDATED - KEEP OUT"))
            wallSign(mb, {0.0f, 3.95f, -1.93f}, {0, 0, 1}, 0.4f, *s, 4.0f);
    }
}

void buildCrash(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    const float g = groundAt(w, poi.position);
    Frame f(mb, {poi.position.x, g, poi.position.y}, poi.yaw);
    const glm::vec3 white(0.82f, 0.82f, 0.8f), stripe(0.6f, 0.12f, 0.1f), burnt(0.06f, 0.055f, 0.05f);
    const int segs = far ? 8 : 16;
    // Scorched ground.
    mb.quadXZ(-9.0f, -12.0f, 9.0f, 12.0f, 0.06f, burnt, Material::Plain);
    // The front of the fuselage, nose down in the dirt.
    {
        std::vector<LoftRing> rings = {{{0.0f, -0.2f, 4.0f}, 0.4f, 0.4f, white}, {{0.0f, 0.4f, 2.5f}, 0.85f, 0.95f, white},
                                       {{0.0f, 0.9f, 0.5f}, 0.95f, 1.05f, stripe}, {{0.0f, 1.1f, -1.2f}, 0.95f, 1.05f, white}};
        mb.loft(rings, {1, 0, 0}, {0, 1, 0}, segs, Material::Plain, true, false);
        // Cockpit windows.
        mb.ellipsoid({0.0f, 1.0f, 2.4f}, glm::vec3(0.7f, 0.25f, 0.5f), {0.1f, 0.12f, 0.14f}, Material::CarGlass, segs, 6);
    }
    // The tail section, broken off and lying askew.
    {
        const size_t first = mb.vertexCount();
        std::vector<LoftRing> rings = {{{0.0f, 0.0f, 0.0f}, 0.8f, 0.9f, white}, {{0.0f, 0.1f, -3.0f}, 0.6f, 0.7f, white},
                                       {{0.0f, 0.4f, -5.5f}, 0.2f, 0.3f, white}};
        mb.loft(rings, {1, 0, 0}, {0, 1, 0}, segs, Material::Plain, false, true);
        mb.triangle({0.0f, 0.5f, -3.4f}, {0.0f, 2.6f, -5.6f}, {0.0f, 0.6f, -5.4f}, stripe, Material::Plain);
        mb.triangle({0.0f, 0.6f, -5.4f}, {0.0f, 2.6f, -5.6f}, {0.0f, 0.5f, -3.4f}, stripe, Material::Plain);
        mb.transformFrom(first, glm::mat3(glm::angleAxis(0.5f, glm::vec3(0, 1, 0)) * glm::angleAxis(0.35f, glm::vec3(0, 0, 1))),
                         {3.5f, 0.75f, -4.0f});
    }
    // A wing, torn off, propped against a tree's worth of nothing.
    orientedBox(mb, {-2.0f, 1.0f}, {-9.5f, -2.5f}, 0.75f, 0.0f, 0.18f, white, Material::Metal);
    orientedBox(mb, {1.0f, 0.2f}, {6.0f, 1.8f}, 0.6f, 0.3f, 0.45f, white * 0.9f, Material::Metal);
    if (far)
        return;
    Random rng(404);
    for (int i = 0; i < 24; ++i) {
        const glm::vec3 p(rng.range(-8.0f, 8.0f), 0.0f, rng.range(-10.0f, 10.0f));
        const glm::vec3 s(rng.range(0.1f, 0.6f), rng.range(0.03f, 0.3f), rng.range(0.1f, 0.7f));
        mb.box(p - glm::vec3(s.x, 0.0f, s.z), p + s, i % 3 ? white * 0.8f : burnt * 3.0f, Material::Metal);
    }
    // A suitcase burst open.
    mb.box({-3.0f, 0.0f, 5.0f}, {-2.3f, 0.25f, 5.5f}, {0.35f, 0.15f, 0.1f}, Material::Plain);
}

void buildBigfoot(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    const float g = groundAt(w, poi.position);
    {
        Frame f(mb, {poi.position.x, g, poi.position.y}, poi.yaw);
        mb.cylinder({0.0f, -0.3f, 0.0f}, 0.06f, 2.6f, {0.5f, 0.5f, 0.52f}, Material::Metal, far ? 6 : 10);
        if (const SignRef* s = signNamed("SASQUATCH CROSSING")) {
            wallSign(mb, {0.0f, 2.45f, 0.08f}, {0, 0, 1}, 0.42f, *s, 3.0f);
            wallSign(mb, {0.0f, 2.45f, -0.08f}, {0, 0, -1}, 0.42f, *s, 3.0f);
        }
    }
    if (far)
        return;
    // A line of very large bare footprints heading off into the trees.
    const glm::vec2 dir(std::sin(poi.yaw + 1.2f), std::cos(poi.yaw + 1.2f)), side(-dir.y, dir.x);
    for (int i = 0; i < 26; ++i) {
        const glm::vec2 c = poi.position + dir * (3.0f + float(i) * 1.7f) + side * ((i % 2) ? 0.35f : -0.35f);
        const float y = groundAt(w, c) + 0.04f;
        const glm::vec2 f = dir * 0.24f, s = side * 0.1f; // 48 cm long
        mb.quad({c.x - f.x - s.x, y, c.y - f.y - s.y}, {c.x - f.x + s.x, y, c.y - f.y + s.y}, {c.x + f.x + s.x * 1.3f, y, c.y + f.y + s.y * 1.3f},
                {c.x + f.x - s.x * 1.3f, y, c.y + f.y - s.y * 1.3f}, {0.16f, 0.12f, 0.09f}, Material::Plain);
        mb.quad({c.x - f.x - s.x, y, c.y - f.y - s.y}, {c.x + f.x - s.x * 1.3f, y, c.y + f.y - s.y * 1.3f}, {c.x + f.x + s.x * 1.3f, y, c.y + f.y + s.y * 1.3f},
                {c.x - f.x + s.x, y, c.y - f.y + s.y}, {0.16f, 0.12f, 0.09f}, Material::Plain);
    }
}

void boulder(MeshBuilder& mb, glm::vec3 p, float r, Random& rng, bool far)
{
    mb.texture = surfaces().rock;
    const size_t first = mb.vertexCount();
    mb.ellipsoid(p, glm::vec3(r * rng.range(0.8f, 1.3f), r * rng.range(0.5f, 0.85f), r * rng.range(0.8f, 1.2f)),
                 glm::vec3(0.62f, 0.6f, 0.57f) * rng.range(0.8f, 1.05f), Material::Plain, far ? 7 : 10, far ? 5 : 7);
    // Knock it about so it's not a smooth egg.
    auto& v = mb.data().vertices;
    const uint32_t s = uint32_t(rng.range(0.0f, 1e6f));
    for (size_t i = first; i < v.size(); ++i) {
        const glm::vec3 d = v[i].position - p;
        const float n = std::sin(d.x * 3.1f + float(s % 7)) * std::sin(d.y * 2.7f + 1.0f) * std::sin(d.z * 3.3f + float(s % 5));
        v[i].position += v[i].normal * (n * r * 0.18f);
    }
    mb.texture = -1;
}

void buildDen(MeshBuilder& mb, const World& w, const Poi& poi, bool far)
{
    const float g = groundAt(w, poi.position);
    Random rng(1313);
    const glm::mat3 r = yawMatrix(poi.yaw);
    auto at = [&](float x, float z, float dy) {
        const glm::vec3 l = r * glm::vec3(x, 0, z);
        const glm::vec2 q = poi.position + glm::vec2(l.x, l.z);
        return glm::vec3(q.x, groundAt(w, q) + dy, q.y);
    };
    // A pile of big rocks round a dark hollow.
    boulder(mb, at(-2.6f, -1.0f, 0.6f), 2.2f, rng, far);
    boulder(mb, at(2.7f, -1.2f, 0.6f), 2.3f, rng, far);
    boulder(mb, at(0.0f, -2.6f, 2.0f), 2.8f, rng, far);
    boulder(mb, at(-4.5f, 1.5f, 0.2f), 1.3f, rng, far);
    mb.ellipsoid(at(0.0f, -0.9f, 0.9f), glm::vec3(1.3f, 1.1f, 0.6f), glm::vec3(0.01f), Material::Plain, 10, 6);
    if (far)
        return;
    for (int i = 0; i < 8; ++i) { // bones
        const glm::vec3 p = at(rng.range(-3.0f, 3.0f), rng.range(0.5f, 4.0f), 0.05f);
        const float a = rng.range(0.0f, kPi);
        mb.loft({{p, 0.04f, 0.04f, glm::vec3(0.85f, 0.82f, 0.72f)},
                 {p + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 0.5f, 0.035f, 0.035f, glm::vec3(0.85f, 0.82f, 0.72f)}},
                {0, 1, 0}, glm::normalize(glm::vec3(-std::sin(a), 0.0f, std::cos(a))), 6, Material::Plain);
    }
    (void)g;
}

void bush(MeshBuilder& mb, glm::vec3 p, Random& rng)
{
    // A leafy shrub of leaf cards (the same leaves as the trees'), a few
    // overlapping clumps of it.
    const float size = rng.range(0.45f, 1.0f);
    const int clumps = rng.range(1, 3);
    for (int i = 0; i < clumps; ++i) {
        const float a = rng.range(0.0f, 2.0f * kPi), d = rng.range(0.0f, 0.5f) * size;
        sandbox::bush(mb, p + glm::vec3(std::cos(a) * d, 0.0f, std::sin(a) * d), size * rng.range(0.6f, 0.9f), rng.next());
    }
}

void fern(MeshBuilder& mb, glm::vec3 p, Random& rng)
{
    // A rosette of arching fronds, each a stem with pairs of leaflets that
    // shrink toward the tip.
    const glm::vec3 green = glm::vec3(0.13f, 0.27f, 0.06f) * rng.range(0.85f, 1.15f);
    const int fronds = rng.range(6, 9);
    const float len = rng.range(0.55f, 1.0f), turn = rng.range(0.0f, 1.0f);
    const int pairs = 11;
    for (int i = 0; i < fronds; ++i) {
        const float a = turn + 2.0f * kPi * (float(i) + rng.range(-0.2f, 0.2f)) / float(fronds);
        const glm::vec3 d(std::cos(a), 0.0f, std::sin(a)), s(-d.z, 0.0f, d.x);
        const float rise = rng.range(0.7f, 1.1f), l = len * rng.range(0.8f, 1.1f);
        auto at = [&](float t) { return p + d * (l * t) + glm::vec3(0, l * rise * (t * (1.0f - t) * 1.6f + 0.05f), 0); };
        const glm::vec3 c = green * rng.range(0.85f, 1.15f);
        for (int k = 1; k <= pairs; ++k) {
            const float t = float(k) / float(pairs + 1);
            const glm::vec3 base = at(t), next = at(std::min(t + 0.6f / float(pairs), 1.0f));
            const glm::vec3 along = glm::normalize(next - base);
            const float leaf = l * 0.22f * std::sin(kPi * std::pow(t, 0.7f)) + 0.015f;
            const glm::vec3 tone = c * (0.8f + 0.3f * t);
            for (float side : {-1.0f, 1.0f}) {
                const glm::vec3 tip = base + (s * side * 0.9f + along * 0.45f - glm::vec3(0, 0.25f, 0)) * leaf;
                const glm::vec3 w = along * (leaf * 0.16f);
                mb.triangle(base - w, base + w, tip, tone, Material::Foliage);
                mb.triangle(base + w, base - w, tip, tone, Material::Foliage);
            }
        }
        // The stem.
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 q0 = at(float(k) / 4.0f), q1 = at(float(k + 1) / 4.0f);
            const glm::vec3 w = s * 0.006f;
            mb.quad(q0 - w, q0 + w, q1 + w, q1 - w, c * 0.7f, Material::Foliage);
            mb.quad(q0 + w, q0 - w, q1 - w, q1 + w, c * 0.7f, Material::Foliage);
        }
    }
}

void grassTuft(MeshBuilder& mb, glm::vec3 p, Random& rng, float lush)
{
    const glm::vec3 c = glm::mix(glm::vec3(0.55f, 0.5f, 0.3f), glm::vec3(0.3f, 0.45f, 0.17f), lush) * rng.range(0.85f, 1.1f);
    const float h = rng.range(0.35f, 0.8f);
    for (int i = 0; i < 4; ++i) {
        const float a = rng.range(0.0f, 2.0f * kPi);
        const glm::vec3 d(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 s(-d.z * 0.06f, 0.0f, d.x * 0.06f);
        const glm::vec3 tip = p + d * (h * 0.35f) + glm::vec3(0, h, 0);
        mb.triangle(p - s, p + s, tip, c, Material::Foliage);
        mb.triangle(p + s, p - s, tip, c, Material::Foliage);
    }
}

void fallenLog(MeshBuilder& mb, const World& w, glm::vec2 p, Random& rng)
{
    const float a = rng.range(0.0f, kPi), len = rng.range(3.5f, 8.0f), r = rng.range(0.18f, 0.34f);
    const glm::vec2 d(std::cos(a), std::sin(a));
    const glm::vec2 e0 = p - d * (len * 0.5f), e1 = p + d * (len * 0.5f);
    const glm::vec3 a3(e0.x, groundAt(w, e0) + r * 0.8f, e0.y), b3(e1.x, groundAt(w, e1) + r * 0.8f, e1.y);
    const glm::vec3 bark(0.33f, 0.27f, 0.21f);
    mb.texture = surfaces().wood;
    mb.loft({{a3, r, r, bark * 0.9f}, {glm::mix(a3, b3, 0.5f), r * 0.95f, r * 0.95f, bark}, {b3, r * 0.8f, r * 0.8f, bark * 0.85f}},
            {0, 1, 0}, glm::normalize(glm::vec3(-d.y, 0.0f, d.x)), 9, Material::Plain);
    mb.texture = -1;
}

void trailStrip(MeshBuilder& mb, const World& w, glm::vec2 a, glm::vec2 b, glm::vec2 lo, glm::vec2 hi)
{
    const float len = glm::distance(a, b);
    if (len < 0.01f)
        return;
    const glm::vec2 d = (b - a) / len, s(-d.y * 0.9f, d.x * 0.9f);
    const int pieces = std::max(1, int(len / 2.5f));
    mb.texture = surfaces().sand;
    for (int i = 0; i < pieces; ++i) {
        const glm::vec2 p0 = a + d * (len * float(i) / float(pieces)), p1 = a + d * (len * float(i + 1) / float(pieces));
        const glm::vec2 m = (p0 + p1) * 0.5f;
        if (m.x < lo.x || m.y < lo.y || m.x >= hi.x || m.y >= hi.y)
            continue; // the neighbouring block draws it
        const glm::vec2 c[4] = {p0 - s, p1 - s, p1 + s, p0 + s};
        glm::vec3 v[4];
        for (int k = 0; k < 4; ++k)
            v[k] = {c[k].x, groundAt(w, c[k]) + 0.07f, c[k].y};
        mb.quad(v[0], v[1], v[2], v[3], kDirt, Material::Plain);
        mb.quad(v[0], v[3], v[2], v[1], kDirt, Material::Plain);
    }
    mb.texture = -1;
}

} // namespace

void wildBlockDetails(MeshBuilder& mb, const World& w, const BlockPlan& b, bool far, bool forCollision)
{
    const WildCountry& wild = wildCountry(w);
    const glm::vec2 lo{b.x0, b.z0}, hi{b.x1, b.z1};
    const glm::vec2 blo = lo - glm::vec2(w.roadWidth() * 0.5f), bhi = hi + glm::vec2(w.roadWidth() * 0.5f);

    // Places of interest standing on this block.
    for (const Poi& p : wild.pois()) {
        if (p.position.x < blo.x || p.position.y < blo.y || p.position.x >= bhi.x || p.position.y >= bhi.y)
            continue;
        switch (p.kind) {
        case PoiKind::OutdoorStore: buildStore(mb, w, p, far); break;
        case PoiKind::Trailhead: buildTrailhead(mb, w, p, far); break;
        case PoiKind::HuntingStand: buildStand(mb, w, p, far); break;
        case PoiKind::Cabin: buildCabin(mb, w, p, far); break;
        case PoiKind::Mine: buildMine(mb, w, p, far); break;
        case PoiKind::PlaneCrash: buildCrash(mb, w, p, far); break;
        case PoiKind::Bigfoot: buildBigfoot(mb, w, p, far); break;
        case PoiKind::BearDen: buildDen(mb, w, p, far); break;
        case PoiKind::ElkMeadow: break;
        }
    }
    if (far)
        return;

    // Trails across this block.
    if (!forCollision)
        for (const Trail& t : wild.trails())
            for (size_t i = 0; i + 1 < t.points.size(); ++i) {
                const glm::vec2 a = t.points[i], c = t.points[i + 1];
                if (std::max(a.x, c.x) < blo.x || std::min(a.x, c.x) > bhi.x || std::max(a.y, c.y) < blo.y || std::min(a.y, c.y) > bhi.y)
                    continue;
                trailStrip(mb, w, a, c, blo, bhi);
            }

    // The forest floor.
    Random rng(hashOf(b.seed, 77));
    const glm::vec2 mid = (lo + hi) * 0.5f;
    const float cover = forestCover(w, mid);
    const float mountain = w.island().mountainAmount(mid);
    auto spot = [&](glm::vec2& p, float& h) {
        p = {rng.range(b.x0 + 1.0f, b.x1 - 1.0f), rng.range(b.z0 + 1.0f, b.z1 - 1.0f)};
        h = groundAt(w, p);
        if (h < 0.6f || h > 640.0f || glm::length(w.island().slopeAt(p)) > 1.1f || w.island().inlandWater(p))
            return false;
        return wild.trailDistance(p) > 1.8f && !wild.nearPoi(p, 2.0f) && !w.roads().onCorridor(p, 2.0f);
    };
    glm::vec2 p;
    float h;
    // Logs are solid; the rest you push through. The rocks are drawn by
    // trees::RockField (and their collision added by ruralBlock).
    const int logs = cover > 0.35f ? rng.range(1, 3) : 0;
    for (int i = 0; i < logs; ++i)
        if (spot(p, h)) {
            Random r(hashOf(b.seed, 79, i));
            fallenLog(mb, w, p, r);
        }
    // Ferns, shrubs, saplings, fallen leaves and grass tufts are drawn by
    // trees::UndergrowthField (prepared plants, dressed for the season).
}

void fernPlant(MeshBuilder& mb, glm::vec3 p, uint64_t seed)
{
    Random rng(seed);
    fern(mb, p, rng);
}

void shrubPlant(MeshBuilder& mb, glm::vec3 p, uint64_t seed)
{
    Random rng(seed);
    bush(mb, p, rng);
}

void tuftPlant(MeshBuilder& mb, glm::vec3 p, uint64_t seed, float lush)
{
    Random rng(seed);
    grassTuft(mb, p, rng, lush);
}

} // namespace sandbox::wild
