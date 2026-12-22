#pragma once
// The metal detector (milestone T4): what's buried where, and what a real VLF
// detector says about it as the coil passes over.
//
// Finds are seeded per 6 m cell of ground from the world seed, so the same
// beach always holds the same coins until they are dug (dug ones are saved).
// Most of it is trash, as on any real beach: pull tabs, bottle caps, foil,
// nails. Beaches and lake shallows hold the most (lost rings, coins, a watch),
// parks less, farm fields old relics; the lake bed is for the scuba diver.
//
// The reading follows how a VLF detector behaves: the target's conductivity
// gives a target ID on a 0-99 scale (iron low, foil and nickel in the middle,
// gold rings scattered through it, copper and silver high), a 10" coil sees a
// coin to ~25 cm and a large object deeper, the response falls off roughly
// with the sixth power of distance, and iron can be discriminated out (shown,
// no tone). Pinpointing gives the depth.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace sandbox::gear {

enum class Ground : uint8_t { None, Sand, Soil, LakeBed, RiverBed, Count };
constexpr int kGroundCount = int(Ground::Count);
const char* groundName(Ground g);

struct FindKind {
    const char* key;
    const char* name;
    int targetId;      // 0..99 on the detector's screen
    float size;        // response next to a coin's (1)
    float maxDepth;    // buried no deeper than this (metres)
    int value;         // what a pawn shop gives for it ($; 0 = trash)
    float weight[kGroundCount]; // how common, by ground (relative)
};
const std::vector<FindKind>& findKinds();

struct BuriedFind {
    uint64_t uid = 0;  // stable across sessions: dug ones are saved by this
    int kind = 0;
    glm::vec2 position{0.0f};
    float depth = 0.1f; // metres below the surface
};

constexpr float kFindCell = 6.0f;
// The finds in one cell (6 m square, cell = floor(position / kFindCell)).
void findsInCell(int cx, int cz, Ground ground, uint64_t seed, std::vector<BuriedFind>& out);

struct DetectorReading {
    float signal = 0.0f; // 0..1 (the tone's loudness)
    int targetId = -1;   // -1: nothing
    float depth = 0.0f;  // metres (pinpoint)
    bool iron = false;   // discriminated: shown, but no tone
    uint64_t uid = 0;
    glm::vec2 position{0.0f};
    int kind = -1;
};

// The strongest response under the coil (centre `coil`, `height` above the ground) among `finds`.
DetectorReading readCoil(const std::vector<BuriedFind>& finds, glm::vec2 coil, float height, const std::unordered_set<uint64_t>& dug);

// Pitch for a target ID (1 = the recorded tone, ~680 Hz): low grunt for iron, mid for
// foil and gold, high for copper and silver, as three-tone ID works on real machines.
float toneForId(int targetId);

} // namespace sandbox::gear
