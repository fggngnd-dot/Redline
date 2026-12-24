#pragma once
// Wildlife W5: what happens to the dead. A carcass goes through the stages a
// forensic entomologist would name: fresh, bloated, active decay, dry remains,
// bones. How fast depends on the weather: a deer dead in a July heatwave is
// bloated by the next morning; one frozen in January keeps until the thaw.
// Scavengers find it: turkey vultures by smell from the air (spring to fall),
// crows and ravens by sight, bald eagles in winter, coyotes and foxes by night,
// black bears when they're out of their dens, wolves in the mountains. What
// they eat is gone, and a hunter who leaves a kill too long finds the meat
// spoiled and the hair slipping off the hide.
//
// Time here is game hours (Body's clock: kSecondsPerGameHour real seconds each).

#include "Critters.h"
#include "Species.h"

namespace sandbox::wildlife {

// Real seconds in a game hour (the same as body::kSecondsPerGameHour: checked in Ecology.cpp).
constexpr float kGameHourSeconds = 120.0f;
// Share of a carcass left once it's field dressed: the guts, heart and lungs are about a fifth
// of a whitetail's live weight (a 150 lb buck dresses out near 120 lb).
constexpr float kDressedShare = 0.78f;
// Anything lighter than this (a rabbit, a fox) isn't gutted in the field.
constexpr float kDressMinKg = 15.0f;

enum class CarcassStage : uint8_t { Fresh, Bloated, Decaying, Remains, Bones, Gone };
const char* carcassStageName(CarcassStage s);

// Hours of decay (at 20 C) at which each stage starts: bloat after a day, active decay
// after three, dry remains after about ten, bare bones after a month, gone after four.
constexpr float kBloatHours = 24.0f, kDecayHours = 72.0f, kRemainsHours = 240.0f, kBonesHours = 720.0f,
                kGoneHours = 2900.0f;
CarcassStage carcassStage(float decayHours);

// How fast decay runs at this air temperature, as a multiple of a 20 C day: about
// doubling every 10 C (the Q10 of bacterial and insect activity), near zero frozen.
float decayRate(float airC);

// Good to eat (for people): fresh meat, before the bloat.
inline bool meatSpoiled(float decayHours) { return decayHours > 20.0f; }
// The hide's still good: before the hair starts to slip.
inline bool hideSpoiled(float decayHours, float eaten) { return decayHours > 60.0f || eaten > 0.25f; }

// Which animals scavenge a carcass, and how much a mouthful is.
bool scavenges(SpeciesId id);
// Which birds come to a carcass in this season (day of year), by day: turkey vultures from
// spring to fall, bald eagles in winter, crows all year. Count is 0 if none.
struct CarrionBirds {
    BirdKind kind = BirdKind::Crow;
    int count = 0;
};
CarrionBirds carrionBirds(float dayOfYear, float hour, float decayHours, float rnd);

// How many kg a scavenger eats a game hour (roughly what it can bolt down).
float eatRate(SpeciesId eater);
// A carcass's edible mass (kg), about 60% of the live weight.
float carcassMeat(SpeciesId id, float massKg);

} // namespace sandbox::wildlife
