#pragma once
// How much gore the game shows. Redline is rated for adults and defaults to
// Full; the settings menu (and --gore off|reduced|full) can turn it down.
//
//   Off      no blood at all: no sprays, stains, drips or pools, nothing
//            severed or crushed. People still react to wounds as before.
//   Reduced  blood (sprays, stains, drips, pools, a little smaller) but no
//            severed limbs, crushed heads or exposed bone.
//   Full     everything.
//
// The level is read by the damage model (whether a hit may sever or crush)
// and by the gore drawing (whether there's blood to draw).

namespace sandbox::gore {

enum class GoreLevel { Off, Reduced, Full };

GoreLevel goreLevel();
void setGoreLevel(GoreLevel level);
const char* goreLevelName(GoreLevel level); // "Off", "Reduced", "Full"
// Parses "off", "reduced", "full" (or 0, 1, 2). False if it isn't one of them.
bool parseGoreLevel(const char* text, GoreLevel& out);

inline bool bloodShown() { return goreLevel() != GoreLevel::Off; }
inline bool dismemberment() { return goreLevel() == GoreLevel::Full; }

} // namespace sandbox::gore
