#include "CitySchedule.h"

#include "../Random.h"
#include "../ShyTown.h"
#include "../Streets.h"
#include "../roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::city {

const char* weekdayName(int d)
{
    static const char* const names[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
    return names[((d % 7) + 7) % 7];
}

uint64_t faceKey(const Face& f) { return hashOf(0xFACEu, legacyBlock(f.bx), legacyBlock(f.bz), f.side); }
uint64_t blockKey(int bx, int bz) { return hashOf(0xB10Cu, legacyBlock(bx), legacyBlock(bz)); }

float FaceGeometry::length() const { return glm::length(to - from); }

FaceGeometry faceGeometry(const World& w, const Face& f)
{
    FaceGeometry g;
    const glm::vec2 lo = w.blockMin(f.bx, f.bz);
    const float size = w.settings().blockSize;
    RoadKind road = RoadKind::None;
    switch (f.side) {
    case 0: road = w.roadX(f.bx, f.bz); g.out = {0.0f, -1.0f}; break;
    case 1: road = w.roadX(f.bx, f.bz + 1); g.out = {0.0f, 1.0f}; break;
    case 2: road = w.roadZ(f.bx, f.bz); g.out = {-1.0f, 0.0f}; break;
    default: road = w.roadZ(f.bx + 1, f.bz); g.out = {1.0f, 0.0f}; break;
    }
    g.street = road == RoadKind::Street && w.blockKind(f.bx, f.bz) == BlockKind::Urban;
    // Traffic in the lane by the kerb drives with the block on its right (as Stations.cpp works it out).
    g.drive = {-g.out.y, g.out.x};
    const glm::vec2 mid = lo + glm::vec2(size * 0.5f);
    const glm::vec2 edge = mid + g.out * (size * 0.5f);
    g.from = edge - g.drive * (size * 0.5f);
    g.to = edge + g.drive * (size * 0.5f);
    g.kerbToLane = w.roadWidth() * 0.5f - streets::laneOffset(w);
    return g;
}

bool faceAt(const World& w, glm::vec2 p, Face& out, float reach)
{
    const int cbx = w.blockX(p.x), cbz = w.blockZ(p.y);
    float best = reach;
    bool found = false;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int side = 0; side < 4; ++side) {
                const Face f{cbx + dx, cbz + dz, side};
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street)
                    continue;
                const glm::vec2 rel = p - g.from;
                const float along = glm::dot(rel, g.drive);
                const float outBy = glm::dot(rel, g.out); // beyond the kerb, into the road
                if (along < -1.0f || along > g.length() + 1.0f || outBy < -0.5f || outBy > best)
                    continue;
                best = outBy;
                out = f;
                found = true;
            }
    return found;
}

// ---- Garbage ------------------------------------------------------------------------

bool cityPickup(const World& w, int bx, int bz)
{
    if (w.blockKind(bx, bz) != BlockKind::Urban)
        return false;
    const BlockPlan plan = w.planBlock(bx, bz);
    // Houses and two-flats; towers, mid-rises and warehouses hire private haulers.
    return plan.style == DistrictKind::Bungalow || plan.style == DistrictKind::Neighbour;
}

int pickupWeekday(const World& w, int bx, int bz)
{
    // Chicago's grid system: neighbouring blocks share a day, so a truck works one area at a time.
    const int gx = bx >> 2, gz = bz >> 2;
    return int(hashOf(w.settings().seed, 0x6A2B, gx, gz) % 5u);
}

float pickupHour(const World& w, int bx, int bz)
{
    Random rng(hashOf(w.settings().seed, 0x6A2C, legacyBlock(bx), legacyBlock(bz)));
    return 5.5f + rng.range(0.0f, 8.5f);
}

void cartsForBlock(const World& w, int bx, int bz, std::vector<CartSpot>& out)
{
    if (w.springfield() && w.settings().year != 0 && w.settings().year < 1980)
        return; // wheeled carts hadn't come yet: cans were carried out
    if (!cityPickup(w, bx, bz))
        return;
    const BlockPlan plan = w.planBlock(bx, bz);
    FaceGeometry faces[4];
    for (int k = 0; k < 4; ++k)
        faces[k] = faceGeometry(w, {bx, bz, k});
    const float sw = w.settings().sidewalkWidth;
    for (const Lot& lot : plan.lots) {
        if (lot.place != PlaceId::None || lot.utility || lot.shop != ShopKind::None)
            continue;
        // The lot's nearest street side (houses face it).
        const glm::vec2 c{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
        int side = -1;
        float bestGap = 1e30f;
        const float gaps[4] = {lot.z0 - plan.z0, plan.z1 - lot.z1, lot.x0 - plan.x0, plan.x1 - lot.x1};
        for (int k = 0; k < 4; ++k)
            if (faces[k].street && gaps[k] < bestGap) {
                bestGap = gaps[k];
                side = k;
            }
        if (side < 0 || bestGap > sw + 4.0f)
            continue; // an inner lot (it'd use the alley Kaskaw doesn't have yet)
        const FaceGeometry& g = faces[size_t(side)];
        Random rng(hashOf(lot.seed, 0xCA27));
        const int carts = lot.house ? 1 : 2; // a two-flat puts out two
        for (int n = 0; n < carts; ++n) {
            CartSpot s;
            s.id = hashOf(lot.seed, 0xCA28, n) | 1u;
            s.face = {bx, bz, side};
            const float lotAlong = glm::dot(c - g.from, g.drive);
            const float half = 0.5f * (side <= 1 ? lot.x1 - lot.x0 : lot.z1 - lot.z0);
            s.along = std::clamp(lotAlong + half * rng.range(-0.55f, -0.25f) + float(n) * 0.85f, 2.0f, g.length() - 2.0f);
            // On collection day: at the kerb, handles to the house. The rest of the week: by the house's side.
            s.kerb = g.kerb(s.along, 0.55f + rng.range(0.0f, 0.15f));
            const float homeAlong = lotAlong + half + 0.9f * (lot.house ? 1.0f : 0.0f) + float(n) * 0.8f;
            s.home = g.from + g.drive * std::clamp(homeAlong, 1.5f, g.length() - 1.5f) - g.out * (bestGap + 0.8f);
            s.yaw = std::atan2(g.out.x, g.out.y) + rng.range(-0.15f, 0.15f);
            const float r = rng.unit();
            s.lid = r < 0.8f ? 0 : r < 0.93f ? 1 : 2;
            out.push_back(s);
        }
    }
}

// ---- Street sweeping ----------------------------------------------------------------

int sweepDay(const World& w, const Face& f)
{
    // Two weeks: days 0-4 and 7-11 are weekdays. Opposite sides of a block on different days.
    static const int weekdays[10] = {0, 1, 2, 3, 4, 7, 8, 9, 10, 11};
    const int area = int(hashOf(w.settings().seed, 0x5EE9, legacyBlock(f.bx) >> 1, legacyBlock(f.bz) >> 1) % 10u);
    return weekdays[(area + f.side * 3) % 10];
}

bool sweepToday(const World& w, const Face& f, double clock)
{
    if (w.springfield())
        return false; // Shy Town's rule, not Springfield's
    return dayIndex(clock) % 14 == sweepDay(w, f);
}

bool sweepTomorrow(const World& w, const Face& f, double clock)
{
    if (w.springfield())
        return false; // Shy Town's rule, not Springfield's
    return (dayIndex(clock) + 1) % 14 == sweepDay(w, f);
}

float sweepHour(const World& w, const Face& f)
{
    Random rng(hashOf(w.settings().seed, 0x5EEA, legacyBlock(f.bx), legacyBlock(f.bz), f.side));
    return kSweepFrom + rng.range(0.1f, kSweepTo - kSweepFrom - 0.6f);
}

bool scofflaw(uint64_t slotId) { return hashOf(slotId, 0x5C0F) % 7u == 0u; }

// ---- Snow bans ------------------------------------------------------------------------

namespace {
roads::StreetClass faceClass(const World& w, const Face& f)
{
    switch (f.side) {
    case 0: return w.roads().classX(f.bx, f.bz);
    case 1: return w.roads().classX(f.bx, f.bz + 1);
    case 2: return w.roads().classZ(f.bx, f.bz);
    default: return w.roads().classZ(f.bx + 1, f.bz);
    }
}
} // namespace

bool overnightBanStreet(const World& w, const Face& f)
{
    if (w.springfield())
        return false; // Shy Town's rule, not Springfield's
    return faceGeometry(w, f).street && faceClass(w, f) == roads::StreetClass::Mile;
}

bool snowRoute(const World& w, const Face& f)
{
    if (w.springfield())
        return false; // Shy Town's rule, not Springfield's
    if (!faceGeometry(w, f).street)
        return false;
    const roads::StreetClass c = faceClass(w, f);
    return c == roads::StreetClass::Mile || c == roads::StreetClass::HalfMile;
}

bool overnightBanSeason(float dayOfYear)
{
    // December 1 is day 334 (335 in a leap year: a day either way doesn't matter); April 1 is day 90.
    return dayOfYear >= 334.0f || dayOfYear < 90.0f;
}

int dibsItem(uint64_t slotId, int day)
{
    // About one spot in five on a snowed-in side street; the same spots day to day
    // (people keep "their" spot all winter), the odd one changes.
    const uint64_t h = hashOf(slotId, 0xD1B5);
    if (h % 5u != 0u)
        return 0;
    if (hashOf(slotId, uint64_t(day), 0xD1B6) % 9u == 0u)
        return 0; // in it today (or given up)
    return 1 + int((h >> 8) % uint64_t(kDibsKinds));
}

// ---- Potholes ---------------------------------------------------------------------------

void potholesForBlock(const World& w, int bx, int bz, std::vector<Pothole>& out)
{
    out.clear();
    if (w.blockKind(bx, bz) != BlockKind::Urban)
        return;
    for (int side = 0; side < 4; ++side) {
        const Face f{bx, bz, side};
        const FaceGeometry g = faceGeometry(w, f);
        if (!g.street)
            continue;
        const uint64_t h = hashOf(0x9071E5u, w.settings().seed, legacyBlock(bx), legacyBlock(bz), side);
        // Most faces have none; about a third have one, the odd one two.
        const int roll = int(h % 100);
        const int n = roll < 62 ? 0 : roll < 92 ? 1 : 2;
        const float len = g.length();
        for (int k = 0; k < n; ++k) {
            const uint64_t hk = mixHash(h, uint64_t(k) + 1);
            Pothole p;
            p.id = hk;
            p.face = f;
            // Clear of the corners (junctions are resurfaced separately).
            const float t = float((hk >> 8) % 1000) / 1000.0f;
            p.along = 14.0f + t * std::max(1.0f, len - 28.0f);
            if (k == 1)
                p.along = std::fmod(p.along + len * 0.5f, std::max(1.0f, len - 28.0f)) + 14.0f;
            // Where the right-hand wheels run, or the left-hand ones.
            const float lateral = ((hk >> 20) & 1) ? 0.75f : -0.75f;
            p.at = g.from + g.drive * p.along + g.out * (g.kerbToLane + lateral);
            p.radius = 0.25f + float((hk >> 24) % 100) / 100.0f * 0.30f;
            p.depth = 0.04f + float((hk >> 32) % 100) / 100.0f * 0.06f;
            out.push_back(p);
        }
        // Spring S9: the frost ones. Busier streets break up worse (more heavy
        // wheels over the loosened patches); they open at random spots, wider and
        // deeper on the whole, a few in a row along the wheel path.
        const int frostN = 1 + int((h >> 40) % 3);
        for (int k = 0; k < frostN; ++k) {
            const uint64_t hk = mixHash(h, uint64_t(k) + 101);
            Pothole p;
            p.id = hk;
            p.face = f;
            const float t = float((hk >> 8) % 1000) / 1000.0f;
            p.along = 14.0f + t * std::max(1.0f, len - 28.0f);
            const float lateral = ((hk >> 20) & 1) ? 0.75f : -0.75f;
            p.at = g.from + g.drive * p.along + g.out * (g.kerbToLane + lateral);
            const float u = float((hk >> 24) % 100) / 100.0f;
            p.radius = 0.28f + std::sqrt(u) * 0.27f;
            p.depth = 0.045f + float((hk >> 32) % 100) / 100.0f * 0.06f;
            p.frost = 0.05f + 0.95f * float((hk >> 44) % 1000) / 1000.0f;
            out.push_back(p);
        }
    }
}

PotholeTimes potholeTimes(uint64_t id, double clockHours)
{
    PotholeTimes t;
    const int day = dayIndex(clockHours);
    t.cycle = day / kPotholeCycle;
    const uint64_t h = mixHash(id, uint64_t(t.cycle) + 77);
    t.openDay = t.cycle * kPotholeCycle + int(h % 9);
    // Reported, then the crew comes three to six days later (weekdays and weekends alike: Chicago runs weekend crews).
    t.fixDay = t.openDay + 3 + int((h >> 8) % 4);
    t.fixHour = kRoadShiftStart + 0.5f + float((h >> 16) % 1000) / 1000.0f * (kRoadShiftEnd - kRoadShiftStart - 1.5f);
    return t;
}

uint64_t potholeKey(uint64_t id, int cycle) { return mixHash(id, uint64_t(cycle) * 2654435761u + 5); }

} // namespace sandbox::city
