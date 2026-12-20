#include "Streets.h"
#include "GroundMeshes.h"
#include "Random.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

Heading turnRight(Heading h)
{
    // Right of +X is +Z (see rightOf).
    switch (h) {
    case Heading::PosX: return Heading::PosZ;
    case Heading::PosZ: return Heading::NegX;
    case Heading::NegX: return Heading::NegZ;
    default: return Heading::PosX;
    }
}

Heading turnLeft(Heading h) { return opposite(turnRight(h)); }

namespace streets {

namespace {

// One light cycle: traffic along X gets green, then yellow, then everyone
// red for a moment, then the same for traffic along Z.
constexpr float kGreen = 17.0f, kYellow = 3.5f, kAllRed = 1.5f;
constexpr float kCycle = 2.0f * (kGreen + kYellow + kAllRed);

float cyclePhase(const World& w, int lx, int lz, float time)
{
    // Each junction starts its cycle at its own time (staggered along the
    // avenues a little, like a "green wave").
    const float offset = float(hashOf(w.settings().seed, 515, legacyBlock(lx), legacyBlock(lz)) % 1000) / 1000.0f * kCycle;
    const float t = std::fmod(time + offset, kCycle);
    return t < 0.0f ? t + kCycle : t;
}

} // namespace

glm::vec2 junctionCentre(const World& w, int lx, int lz)
{
    return w.origin() + glm::vec2(float(lx), float(lz)) * w.pitch() + glm::vec2(w.roadWidth() * 0.5f);
}

RoadKind roadFrom(const World& w, int lx, int lz, Heading h)
{
    if (w.intersectionKind(lx, lz) == RoadKind::None)
        return RoadKind::None;
    // A span lying across the street closes it (destruction/Spans.h): nobody drives into the wreck.
    if (w.anySpansDown()) {
        const bool closed = h == Heading::PosX ? w.closedX(lx, lz) : h == Heading::NegX ? w.closedX(lx - 1, lz)
                          : h == Heading::PosZ ? w.closedZ(lx, lz) : w.closedZ(lx, lz - 1);
        if (closed)
            return RoadKind::None;
    }
    switch (h) {
    case Heading::PosX: return w.roadX(lx, lz);
    case Heading::NegX: return w.roadX(lx - 1, lz);
    case Heading::PosZ: return w.roadZ(lx, lz);
    default: return w.roadZ(lx, lz - 1);
    }
}

int armCount(const World& w, int lx, int lz)
{
    // (Closures don't count: the lights stay what they were while a wreck blocks one arm.)
    if (w.intersectionKind(lx, lz) == RoadKind::None)
        return 0;
    return int(w.roadX(lx, lz) != RoadKind::None) + int(w.roadX(lx - 1, lz) != RoadKind::None) +
           int(w.roadZ(lx, lz) != RoadKind::None) + int(w.roadZ(lx, lz - 1) != RoadKind::None);
}

float laneOffset(const World& w) { return w.settings().laneWidth * 0.5f; }

float speedLimit(RoadKind kind)
{
    switch (kind) {
    case RoadKind::Country: return 21.0f; // ~75 km/h
    case RoadKind::Bridge: return 13.5f;
    default: return 12.5f;                // ~45 km/h, a city street
    }
}

bool hasSignals(const World& w, int lx, int lz)
{
    if (w.intersectionKind(lx, lz) != RoadKind::Street || armCount(w, lx, lz) < 3)
        return false;
    // City junctions (a built-up block on a corner, busy enough) get lights;
    // quiet suburban corners are all-way stops.
    const glm::vec2 c = junctionCentre(w, lx, lz);
    if (w.density(c) < 0.32f && w.density(c - glm::vec2(w.pitch() * 0.5f)) < 0.32f)
        return false;
    return w.isUrban(lx, lz) || w.isUrban(lx - 1, lz) || w.isUrban(lx, lz - 1) || w.isUrban(lx - 1, lz - 1);
}

namespace {
PowerQuery g_powerQuery = nullptr;
const void* g_powerContext = nullptr;
} // namespace

void setPowerQuery(PowerQuery query, const void* context)
{
    g_powerQuery = query;
    g_powerContext = context;
}

bool hasPower(glm::vec2 point) { return !g_powerQuery || g_powerQuery(g_powerContext, point); }

namespace {
BridgeQuery g_bridgeQuery = nullptr;
const void* g_bridgeContext = nullptr;
} // namespace

void setBridgeQuery(BridgeQuery query, const void* context)
{
    g_bridgeQuery = query;
    g_bridgeContext = context;
}

void roadStrip(int lx, int lz, Heading h, int& axis, int& line, int& k)
{
    switch (h) {
    case Heading::PosX: axis = 0, line = lz, k = lx; break;
    case Heading::NegX: axis = 0, line = lz, k = lx - 1; break;
    case Heading::PosZ: axis = 1, line = lx, k = lz; break;
    default: axis = 1, line = lx, k = lz - 1; break;
    }
}

bool bridgeClosed(const World& w, int lx, int lz, Heading h)
{
    if (!g_bridgeQuery || w.movableBridges().empty())
        return false;
    int axis, line, k;
    roadStrip(lx, lz, h, axis, line, k);
    const RoadKind kind = axis == 0 ? w.roadX(k, line) : w.roadZ(line, k);
    return kind == RoadKind::Bridge && g_bridgeQuery(g_bridgeContext, axis, line, k);
}

bool signalsWorking(const World& w, int lx, int lz)
{
    return hasSignals(w, lx, lz) && hasPower(junctionCentre(w, lx, lz));
}

Signal signalFor(const World& w, int lx, int lz, bool travellingAlongX, float time)
{
    if (!signalsWorking(w, lx, lz))
        return Signal::None;
    float t = cyclePhase(w, lx, lz, time);
    if (!travellingAlongX)
        t = std::fmod(t + kCycle * 0.5f, kCycle);
    if (t < kGreen) return Signal::Green;
    if (t < kGreen + kYellow) return Signal::Yellow;
    return Signal::Red;
}

float signalTimeLeft(const World& w, int lx, int lz, bool travellingAlongX, float time)
{
    float t = cyclePhase(w, lx, lz, time);
    if (!travellingAlongX)
        t = std::fmod(t + kCycle * 0.5f, kCycle);
    if (t < kGreen) return kGreen - t;
    if (t < kGreen + kYellow) return kGreen + kYellow - t;
    return kCycle - t;
}

bool walkSignal(const World& w, int lx, int lz, bool crossingRoadAlongX, float time)
{
    // People get the "walk" while the traffic they'd cross has a red light,
    // but not in the last seconds before it turns green again.
    if (!signalsWorking(w, lx, lz))
        return true; // all-way stop (or the lights are out): look both ways (the walker checks for cars)
    if (signalFor(w, lx, lz, crossingRoadAlongX, time) != Signal::Red)
        return false;
    return signalTimeLeft(w, lx, lz, crossingRoadAlongX, time) > 7.0f;
}

float roadHeight(const World& w, glm::vec2 p)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const int bx = int(std::floor(rel.x / pitch)), bz = int(std::floor(rel.y / pitch));
    const float fx = rel.x - float(bx) * pitch, fz = rel.y - float(bz) * pitch;
    RoadKind kind = RoadKind::None;
    float deck = 0.0f;
    if (fx < rw && fz < rw) {
        kind = w.intersectionKind(bx, bz);
        if (kind == RoadKind::Bridge)
            deck = std::max({w.bridgeDeckX(bx - 1, bz), w.bridgeDeckX(bx, bz), w.bridgeDeckZ(bx, bz - 1), w.bridgeDeckZ(bx, bz)});
    } else if (fz < rw) {
        kind = w.roadX(bx, bz);
        deck = w.bridgeDeckX(bx, bz);
    } else if (fx < rw) {
        kind = w.roadZ(bx, bz);
        deck = w.bridgeDeckZ(bx, bz);
    }
    switch (kind) {
    case RoadKind::Bridge: return deck;
    case RoadKind::Country: return groundAt(w, p);
    case RoadKind::Street: return 0.0f;
    default: return std::max(groundAt(w, p), 0.0f);
    }
}

float trafficDensity(const World& w, glm::vec2 p)
{
    const float d = w.density(p);
    return w.settlementAt(p) ? std::clamp(0.25f + d, 0.0f, 1.0f) : 0.08f;
}

bool hasSidewalk(const World& w, int bx, int bz)
{
    const BlockKind k = w.blockKind(bx, bz);
    return k == BlockKind::Urban || k == BlockKind::Park;
}

glm::vec2 sidewalkCorner(const World& w, int bx, int bz, int corner, float inset)
{
    const glm::vec2 lo = w.blockMin(bx, bz);
    const float s = w.settings().blockSize;
    const glm::vec2 hi = lo + glm::vec2(s);
    switch (corner) {
    case 0: return {lo.x + inset, lo.y + inset};
    case 1: return {hi.x - inset, lo.y + inset};
    case 2: return {hi.x - inset, hi.y - inset};
    default: return {lo.x + inset, hi.y - inset};
    }
}

} // namespace streets
} // namespace sandbox
