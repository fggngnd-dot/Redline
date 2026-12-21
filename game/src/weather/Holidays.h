#pragma once

// Seasons S12: the holidays through Shy Town's year, and what people put up
// for them. A real calendar: fixed dates (the Fourth, Halloween, Christmas),
// the moving ones worked out the way they really are (Easter by the Gregorian
// computus, Thanksgiving the fourth Thursday of November, Memorial and Labor
// Day), and the lunar and lunisolar ones from tables (Lunar New Year, Diwali,
// Hanukkah) for the years the game runs in.
//
// Decorations go up and come down on real habits: Christmas lights from the
// weekend after Thanksgiving (a keen few from 1 November) until about Epiphany,
// pumpkins from late September and jack-o'-lanterns carved the last week of
// October, flags for Memorial Day through the Fourth to Labor Day.

#include <cstdint>

namespace sandbox::weather {

enum class Holiday : uint8_t {
    LunarNewYear,   // Chinatown: red lanterns, the parade
    Valentines,     // hearts in shop windows
    StPatricks,     // the river dyed green on the Saturday before, the parade
    Easter,
    MemorialDay,
    IndependenceDay,
    LaborDay,
    Halloween,      // pumpkins, jack-o'-lanterns, cobwebs, orange lights
    DiaDeMuertos,   // ofrendas and marigolds in Pilsner and La Villita (31 Oct - 2 Nov)
    Diwali,         // diyas and string lights
    Thanksgiving,
    Hanukkah,       // menorahs in windows
    Christmas,      // the lights, wreaths, trees in windows
    Count
};

const char* holidayName(Holiday h);

// A date. Months 1-12, days 1-31.
struct Date {
    int year = 2026, month = 1, day = 1;
};

// The calendar's year for the game's day of the year (0 = 1 January): the game
// starts on 20 December 2026, so the days before that in the year are 2027's.
int yearForDay(float dayOfYear);
// Day of the year (0-based) of a date, and back.
int dayOfYearOf(const Date& d);
Date dateOf(int year, int dayOfYear);
bool leapYear(int year);
// 0 Monday .. 6 Sunday.
int weekdayOf(const Date& d);

// The moving feasts.
Date easter(int year);            // Western (Gregorian) Easter Sunday
Date thanksgiving(int year);      // 4th Thursday of November
Date memorialDay(int year);       // last Monday of May
Date laborDay(int year);          // 1st Monday of September
Date stPatricksParade(int year);  // the Saturday on or before 17 March: the river goes green
Date lunarNewYear(int year);      // table 2026-2032
Date diwali(int year);            // table 2026-2032
Date hanukkahStart(int year);     // first night, table 2026-2032

// Is the holiday itself today (the day, or its days)?
bool holidayOn(Holiday h, int year, int dayOfYear);

// How far into its decorating season a holiday is today: 0 nothing up, rising
// to 1 when every house that will decorate has, falling back to 0 as it all
// comes down. `keen` 0..1 is the household's habit (1 the first up and the
// last down).
float decorationsUp(Holiday h, int year, int dayOfYear, float keen);

// The share of houses that decorate for it at all in a neighbourhood (Shy
// Town's habits: most for Christmas and Halloween, fewer flags), and how
// that depends on who lives there: `latino` and `chinese` are the shares of
// those communities in the district (Pilsner, La Villita; Chinatown).
float householdShare(Holiday h, float latino = 0.0f, float chinese = 0.0f);

// Christmas lights and jack-o'-lanterns are lit from dusk: on at sunset
// (give or take), off at bedtime (most by 23:30, a few all night).
bool lightsOn(float hour, float sunsetHour, float keen);

// Is the Chicago-style green river on (the dye lasts about a day and a half)?
float greenRiver(int year, float dayOfYear);

} // namespace sandbox::weather
