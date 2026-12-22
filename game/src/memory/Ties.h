#pragma once
// Living city L7: the people around each resident. Worked out from the census on demand
// (never saved, the same every run): the household they live with, family elsewhere in
// the city (a brother across town, a mother in the old neighbourhood), close friends,
// workmates and neighbours, each with a strength. When Teo hurts, robs or kills someone,
// it reaches the people close to them, as hard as they were close: the family hears and
// takes it personally; a workmate is shaken; a neighbour talks.
#include "memory/Memory.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::life {
class Census;
struct Resident;
}

namespace sandbox::memory {

enum class TieKind : uint8_t { Household, Kin, Friend, Workmate, Neighbour, Count };
const char* tieName(TieKind k);

struct Tie {
    ResidentId id = 0;
    TieKind kind = TieKind::Friend;
    float strength = 0.5f; // 0..1: how close
};

// Everyone close to `id`, strongest first (about 6 to 12 people).
std::vector<Tie> tiesOf(const life::Census& census, ResidentId id);

// How a person relates to someone close to them, for what they shout: "my brother",
// "my wife", "my friend Marcus". `of` is the person they lost or saw hurt.
std::string relationWord(const life::Census& census, ResidentId speaker, ResidentId of, TieKind kind);

// A resident's nerve (0 timid .. 1 will do something about it), from who they are: fixed for life.
float nerveOf(const life::Census& census, ResidentId id);

// Teo hurt, robbed or killed `victim`: it reaches everyone close to them. Family and close
// friends of the dead hold it against him (some for good: a grudge), and know him by the
// clothes they're told he wore. Returns how many people heard.
int spreadHarm(MemoryStore& store, const life::Census& census, ResidentId victim, bool died, double now, glm::vec2 where,
               uint32_t outfit, uint32_t incident = 0);

} // namespace sandbox::memory
