#pragma once
// Boats through the year (vvslov, 01-02: "boats for warmer months"). Lake Kaskaw's harbours freeze
// over the winter (weather/LakeIce.h), so the boats that live in them come out before the ice and go
// back in once it has gone, the way Shy Town's real harbours run their season: the slips are let from
// 1 May to 31 October, most owners haul out through October (a few stragglers into November while the
// water stays open) and launch from late April through May, once the ice is out and the water has
// warmed a little.
//
// Each boat has its own two dates, drawn from its berth's seed, so the marina empties and fills over a
// few weeks rather than in a night. What a boat does for the winter depends on what it is:
//   - Trailer: a trailerable boat (up to about 8.6 m and 2.9 m of beam, the Tollgate Slipway 24's
//     "24 ft hulls" with room for a RIB's collar) is pulled out onto its bunk trailer and kept on it,
//     out of the water, in the harbour's winter yard.
//   - Away: the big ones (cruisers, sailing yachts, the 37 m motor yacht) are laid up where this map
//     doesn't reach: heated sheds and the yards down the river, or south for the winter. Their slips
//     stand empty until spring. So does the canoe, racked in its owner's garage.
//   - YearRound: the working boats that are meant for it: the Bulwark tug breaks harbour ice, the
//     fireboat stays on call, the hovercraft rides over the ice itself.
// Pure: no world, no physics (the checks drive it by date).

#include <cstdint>

namespace sandbox::water {

enum class WinterKind : uint8_t { YearRound, Trailer, Away };

// What this catalogue boat does for the winter.
WinterKind winterKind(int model);

// A boat's own season: the day of the year (0 = 1 January) it comes out, and the day it goes back in.
struct BoatCalendar {
    float haul = 289.0f;   // mid October
    float launch = 130.0f; // mid May
};
BoatCalendar boatCalendar(uint64_t seed);

// Should a boat with this calendar be in the water today? `iceCover` (0..1) and `waterC` are the
// water's at its berth (LakeIce::coverAt, waterTemperature). Ice in the berth always says no; so does
// water still under 4 C in spring (nobody launches into a lake that cold, whatever the date); and from
// mid November (the ice season, LakeIce iceSeason) everyone is out.
bool inSeason(int model, const BoatCalendar& cal, float dayOfYear, float iceCover, float waterC);

// The dates the harbours keep (for the checks and the notices).
constexpr float kHaulFrom = 273.0f;    // 1 October
constexpr float kHaulBy = 303.0f;      // 31 October: the slips' season ends
constexpr float kLastOut = 318.0f;     // 15 November: the last stragglers, before the ice season
constexpr float kLaunchFrom = 111.0f;  // 21 April
constexpr float kHarbourOpen = 120.0f; // 1 May
constexpr float kLaunchBy = 152.0f;    // 1 June
constexpr float kLaunchWaterC = 4.0f;  // C: the water a boat goes back into, at least

} // namespace sandbox::water
