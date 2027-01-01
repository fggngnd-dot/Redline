#include "gear/Detector.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::gear {

const char* groundName(Ground g)
{
    switch (g) {
    case Ground::Sand: return "sand";
    case Ground::Soil: return "soil";
    case Ground::LakeBed: return "lake bed";
    case Ground::RiverBed: return "river bed";
    default: return "pavement";
    }
}

const std::vector<FindKind>& findKinds()
{
    // Target IDs on the 0-99 scale most detectors use (iron 0-35, foil ~45, nickel ~55,
    // pull tab ~58-62, gold rings anywhere 45-75, zinc penny ~75, copper/silver 80-95).
    // Values: what a pawn shop or a dealer pays, rounded. Weights: none, sand, soil, lake, river.
    static const std::vector<FindKind> kinds = {
        {"nail", "Rusty nail", 12, 0.6f, 0.35f, 0, {0, 2.0f, 4.0f, 1.0f, 1.5f}},
        {"bottlecap", "Bottle cap", 30, 0.8f, 0.15f, 0, {0, 5.0f, 2.5f, 2.0f, 1.0f}},
        {"foil", "Foil wrapper", 44, 0.5f, 0.1f, 0, {0, 3.0f, 1.5f, 0.5f, 0.3f}},
        {"pulltab", "Pull tab", 60, 0.6f, 0.15f, 0, {0, 6.0f, 2.0f, 3.0f, 1.0f}},
        {"sinker", "Lead sinker", 50, 0.9f, 0.2f, 0, {0, 0.5f, 0.1f, 4.0f, 3.0f}},
        {"lure", "Lost fishing lure", 40, 0.9f, 0.2f, 0, {0, 0.3f, 0.0f, 3.0f, 2.5f}},
        {"penny", "Penny", 76, 1.0f, 0.25f, 0, {0, 4.0f, 2.0f, 2.0f, 1.0f}},
        {"nickel", "Nickel", 55, 1.0f, 0.25f, 0, {0, 2.5f, 1.0f, 1.0f, 0.5f}},
        {"dime", "Dime", 82, 0.8f, 0.22f, 0, {0, 2.5f, 1.0f, 1.0f, 0.5f}},
        {"quarter", "Quarter", 88, 1.1f, 0.25f, 0, {0, 3.0f, 1.0f, 1.5f, 0.5f}},
        {"silverdime", "Silver dime (1950s)", 84, 0.8f, 0.3f, 3, {0, 0.3f, 0.5f, 0.2f, 0.2f}},
        {"silverquarter", "Silver quarter (1940s)", 90, 1.1f, 0.3f, 7, {0, 0.25f, 0.4f, 0.2f, 0.2f}},
        {"wheatcent", "Wheat cent (1930s)", 78, 1.0f, 0.3f, 1, {0, 0.3f, 0.8f, 0.2f, 0.3f}},
        {"goldring", "Gold ring", 62, 0.7f, 0.25f, 320, {0, 0.25f, 0.05f, 0.3f, 0.02f}},
        {"weddingband", "Gold wedding band", 58, 0.6f, 0.25f, 260, {0, 0.25f, 0.04f, 0.3f, 0.02f}},
        {"silverchain", "Silver chain", 70, 0.4f, 0.15f, 35, {0, 0.3f, 0.05f, 0.15f, 0.0f}},
        {"earring", "Gold earring", 48, 0.3f, 0.12f, 80, {0, 0.2f, 0.03f, 0.2f, 0.0f}},
        {"watch", "Wristwatch", 66, 1.2f, 0.25f, 120, {0, 0.15f, 0.04f, 0.25f, 0.02f}},
        {"classring", "Class ring (1968)", 72, 0.9f, 0.25f, 180, {0, 0.06f, 0.08f, 0.08f, 0.02f}},
        {"button", "Brass uniform button", 74, 0.6f, 0.3f, 25, {0, 0.0f, 0.3f, 0.02f, 0.1f}},
        {"musketball", "Musket ball", 50, 0.6f, 0.35f, 15, {0, 0.0f, 0.15f, 0.02f, 0.15f}},
        {"token", "Old transit token", 80, 0.8f, 0.25f, 10, {0, 0.1f, 0.3f, 0.05f, 0.05f}},
        {"key", "Old car key", 64, 0.8f, 0.2f, 0, {0, 0.3f, 0.3f, 0.3f, 0.1f}},
        {"cashbox", "Rusted cash box", 35, 3.0f, 0.6f, 650, {0, 0.004f, 0.02f, 0.01f, 0.01f}},
        {"nugget", "Gold nugget", 52, 0.5f, 0.3f, 450, {0, 0.0f, 0.0f, 0.0f, 0.06f}},
        {"handgun", "Rusted handgun", 28, 3.5f, 0.5f, 0, {0, 0.004f, 0.01f, 0.04f, 0.03f}},
    };
    return kinds;
}

namespace {

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

float unit(uint64_t& s)
{
    s = mix(s + 0x9e3779b97f4a7c15ull);
    return float(s >> 40) / float(1ull << 24);
}

} // namespace

void findsInCell(int cx, int cz, Ground ground, uint64_t seed, std::vector<BuriedFind>& out)
{
    if (ground == Ground::None)
        return;
    // How many targets a 6 m square holds: a busy swimming beach is full of them.
    static const float kPerCell[kGroundCount] = {0.0f, 2.6f, 0.9f, 1.6f, 0.8f};
    const uint64_t cell = (uint64_t(uint32_t(cx)) << 32) ^ uint64_t(uint32_t(cz));
    uint64_t s = mix(seed ^ mix(cell));
    const float expected = kPerCell[int(ground)];
    int n = int(expected);
    if (unit(s) < expected - float(n))
        ++n;
    const std::vector<FindKind>& kinds = findKinds();
    float total = 0.0f;
    for (const FindKind& k : kinds)
        total += k.weight[int(ground)];
    for (int i = 0; i < n; ++i) {
        float pick = unit(s) * total;
        int kind = 0;
        for (; kind < int(kinds.size()) - 1; ++kind) {
            pick -= kinds[size_t(kind)].weight[int(ground)];
            if (pick <= 0.0f)
                break;
        }
        BuriedFind f;
        f.uid = mix(cell * 31ull + uint64_t(i) + seed) | 1ull;
        f.kind = kind;
        f.position = {(float(cx) + unit(s)) * kFindCell, (float(cz) + unit(s)) * kFindCell};
        // Most things sit shallow; a few have worked their way down.
        const float u = unit(s);
        f.depth = 0.02f + kinds[size_t(kind)].maxDepth * u * u;
        out.push_back(f);
    }
}

DetectorReading readCoil(const std::vector<BuriedFind>& finds, glm::vec2 coil, float height, const std::unordered_set<uint64_t>& dug)
{
    DetectorReading best;
    const std::vector<FindKind>& kinds = findKinds();
    // A 10" coil: a coin answers at ~25 cm straight below; the response drops ~ r^-6.
    constexpr float kReach = 0.27f;
    for (const BuriedFind& f : finds) {
        if (dug.count(f.uid))
            continue;
        const glm::vec2 d = f.position - coil;
        const float across = std::sqrt(glm::dot(d, d));
        if (across > 0.6f)
            continue;
        const float below = std::max(0.02f, height) + f.depth;
        const float r = std::sqrt(across * across + below * below) / (kReach * std::cbrt(kinds[size_t(f.kind)].size));
        const float signal = 1.0f / (1.0f + std::pow(r, 6.0f));
        if (signal > 0.06f && signal > best.signal) {
            best.signal = std::min(1.0f, signal * 1.6f);
            best.targetId = kinds[size_t(f.kind)].targetId;
            best.iron = best.targetId < 35;
            best.depth = f.depth;
            best.uid = f.uid;
            best.position = f.position;
            best.kind = f.kind;
        }
    }
    return best;
}

float toneForId(int targetId)
{
    if (targetId < 35)
        return 0.32f; // ~220 Hz
    if (targetId < 70)
        return 0.66f; // ~450 Hz
    return 1.05f;     // ~710 Hz
}

} // namespace sandbox::gear
