#pragma once
// What people wear in the past: real garments of about 1941 to 1965 (tools/characters/period/), chosen for
// each person by their age, how they dress, the work they do and the weather. They go on whoever is on the
// street of a past year: in the time travel game, and in the crime game's old Shy Town (its 1926 and 1871
// wear what of them fits those years: PeriodClothes.cpp).

#include "Pedestrians.h"

namespace sandbox {

// Loads the period wardrobes with the people's textures. Call before registerHumanTextures().
void addPeriodWardrobes();
bool periodWardrobes();

// The year the crowd dresses for (0: today). dressedLooks() follows it.
void setDressYear(int year);
int dressYear();
// Whether that year has clothes of its own.
bool periodClothes(int year);

// Dresses one of pedLooks() (by its index) for the tier. The same person wears the same things each time.
void dressForPeriod(PedLook& look, int index, DressTier tier);

} // namespace sandbox
