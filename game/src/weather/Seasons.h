#pragma once
// The season clock (winter S1): what date it is in Kaskaw, which sets the
// weather's temperature, snow and (later) the trees and the lake's ice.
//
// Three ways to run it (Settings > Gameplay > Seasons):
//   - Real date (default): Kaskaw's date is your computer's date, like some
//     life sims: it is winter in Shy Town when it is winter where you are.
//   - Fast: a whole season passes in a few in-game days (each in-game day is
//     48 real minutes), starting from today's real date.
//   - Fixed: always the same month.

#include <string>

namespace sandbox::weather {

enum class SeasonMode { RealDate, Fast, Fixed };

struct SeasonClock {
    SeasonMode mode = SeasonMode::RealDate;
    float fastGameDaysPerSeason = 7.0f; // Fast: in-game days a season lasts (a year = 4 x this)
    int fixedMonth = 1;                 // Fixed: 1..12
    float fixedDay = -1.0f;             // Fixed: a day of the year instead of a month (--date), if >= 0
    float startDay = -1.0f;             // Fast: day of the year the game started on (-1: today's real date, taken on first use)

    // Day of the year (0 = 1 January .. 365) for `gameHours` (body clock: game
    // hours since the start). Reads the computer's clock in RealDate mode.
    float dayOfYear(double gameHours);
};

// Today's real date (local time) as a day of the year, with the time of day as a fraction.
float realDayOfYear();
// How much snow (m) typically lies in Shy Town on this day of the year: none
// from April to mid November, building to ~10 cm in late January (Chicago
// has 1+ inch on the ground on about half the days of Dec-Feb). A new game
// starts with this much.
float typicalSnowDepth(float dayOfYear);
// "Winter", "Spring", "Summer", "Autumn" (meteorological: Dec-Feb is winter).
const char* seasonName(float dayOfYear);
// "14 January" style.
std::string dateName(float dayOfYear);
// "YYYY-MM-DD" or "MM-DD" -> day of the year; false if it isn't a date.
bool parseDate(const std::string& text, float& dayOfYear);

} // namespace sandbox::weather
