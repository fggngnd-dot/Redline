#pragma once
// Living city L4: word gets round. What one resident remembers of Teo spreads to the
// people they live and work with (gossip), adds up into his standing in each district
// (are they glad to see him round here, or do they call the police the moment he shows
// his face), and a few take it personally: a grudge, someone who wants to settle it
// with him themselves (personal only: no rival hierarchies or promotions).
#include "memory/Memory.h"

#include <array>
#include <cstdint>
#include <vector>

namespace sandbox::life {
class Census;
}

namespace sandbox::memory {

// The others in their home (partner, grown children, a grandparent).
std::vector<ResidentId> householdOf(const life::Census& census, ResidentId id);

// One round of gossip: everyone with something worth telling from the last two days
// (anything stronger than a hello) tells their household and a couple of workmates.
// Those who never met him only know him by what he was wearing. Returns how many heard.
int gossip(MemoryStore& store, const life::Census& census, double now, uint64_t seed);

struct DistrictStanding {
    float standing = 0.0f; // -1 hated .. +1 loved, among those round here who know of him
    float fame = 0.0f;     // 0 nobody's heard of him .. 1 everyone has
    int people = 0;        // records counted
};

class Reputation {
public:
    static constexpr int kDistricts = 64;
    // From everyone's memories now (call every half a minute or so).
    void rebuild(const MemoryStore& store, const life::Census& census, double now);
    const DistrictStanding& district(int d) const;
    // The district a block's in (-1 outside the city: a neutral standing).
    const DistrictStanding& at(const life::Census& census, int bx, int bz) const;

private:
    std::array<DistrictStanding, kDistricts> m_districts{};
    DistrictStanding m_none{};
};

} // namespace sandbox::memory
