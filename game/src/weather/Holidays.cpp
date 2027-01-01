#include "Holidays.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {
constexpr int kMonthDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Tables for the years the game runs in (outside them: the nearest year's date).
struct TableDate {
    int year, month, day;
};
constexpr TableDate kLunarNewYear[] = {{2026, 2, 17}, {2027, 2, 6}, {2028, 1, 26}, {2029, 2, 13}, {2030, 2, 3}, {2031, 1, 23}, {2032, 2, 11}};
constexpr TableDate kDiwali[] = {{2026, 11, 8}, {2027, 10, 29}, {2028, 10, 17}, {2029, 11, 5}, {2030, 10, 26}, {2031, 11, 14}, {2032, 11, 2}};
constexpr TableDate kHanukkah[] = {{2026, 12, 4}, {2027, 12, 24}, {2028, 12, 12}, {2029, 12, 1}, {2030, 12, 20}, {2031, 12, 9}, {2032, 11, 27}};

template <size_t N>
Date fromTable(const TableDate (&t)[N], int year)
{
    const TableDate* best = &t[0];
    for (const TableDate& d : t)
        if (std::abs(d.year - year) < std::abs(best->year - year))
            best = &d;
    return {year, best->month, best->day};
}

// Day n (1-based) weekday w (0 Mon) of a month; n = -1: the last.
Date nthWeekday(int year, int month, int weekday, int n)
{
    if (n > 0) {
        const int first = weekdayOf({year, month, 1});
        return {year, month, 1 + (weekday - first + 7) % 7 + 7 * (n - 1)};
    }
    const int len = kMonthDays[month - 1] + (month == 2 && leapYear(year) ? 1 : 0);
    const int last = weekdayOf({year, month, len});
    return {year, month, len - (last - weekday + 7) % 7};
}

// Signed days from a to b within a year, wrapping round New Year (so a season
// that spans it, Christmas into January, still counts).
int daysFrom(int dayA, int dayB)
{
    int d = dayB - dayA;
    if (d > 182)
        d -= 365;
    if (d < -182)
        d += 365;
    return d;
}
} // namespace

const char* holidayName(Holiday h)
{
    switch (h) {
    case Holiday::LunarNewYear: return "Lunar New Year";
    case Holiday::Valentines: return "Valentine's Day";
    case Holiday::StPatricks: return "St. Patrick's Day";
    case Holiday::Easter: return "Easter";
    case Holiday::MemorialDay: return "Memorial Day";
    case Holiday::IndependenceDay: return "the Fourth of July";
    case Holiday::LaborDay: return "Labor Day";
    case Holiday::Halloween: return "Halloween";
    case Holiday::DiaDeMuertos: return "Dia de Muertos";
    case Holiday::Diwali: return "Diwali";
    case Holiday::Thanksgiving: return "Thanksgiving";
    case Holiday::Hanukkah: return "Hanukkah";
    case Holiday::Christmas: return "Christmas";
    default: return "?";
    }
}

bool leapYear(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int yearForDay(float dayOfYear) { return dayOfYear >= 353.0f ? 2026 : 2027; }

int dayOfYearOf(const Date& d)
{
    int n = d.day - 1;
    for (int m = 1; m < d.month; ++m)
        n += kMonthDays[m - 1] + (m == 2 && leapYear(d.year) ? 1 : 0);
    return n;
}

Date dateOf(int year, int dayOfYear)
{
    Date d{year, 1, 1};
    int left = std::max(0, dayOfYear);
    for (int m = 1; m <= 12; ++m) {
        const int len = kMonthDays[m - 1] + (m == 2 && leapYear(year) ? 1 : 0);
        if (left < len || m == 12) {
            d.month = m;
            d.day = std::min(left, len - 1) + 1;
            return d;
        }
        left -= len;
    }
    return d;
}

int weekdayOf(const Date& d)
{
    // Sakamoto's method: 0 Sunday .. 6 Saturday, turned to 0 Monday.
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = d.year - (d.month < 3 ? 1 : 0);
    const int sunday0 = (y + y / 4 - y / 100 + y / 400 + t[d.month - 1] + d.day) % 7;
    return (sunday0 + 6) % 7;
}

Date easter(int Y)
{
    // Anonymous Gregorian algorithm (Meeus/Jones/Butcher).
    const int a = Y % 19, b = Y / 100, c = Y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31, day = (h + l - 7 * m + 114) % 31 + 1;
    return {Y, month, day};
}

Date thanksgiving(int y) { return nthWeekday(y, 11, 3, 4); }
Date memorialDay(int y) { return nthWeekday(y, 5, 0, -1); }
Date laborDay(int y) { return nthWeekday(y, 9, 0, 1); }

Date stPatricksParade(int y)
{
    // Shy Town dyes its river on the parade Saturday: the Saturday before the
    // 17th, or the 17th itself when it falls on a Saturday.
    const Date d{y, 3, 17};
    const int w = weekdayOf(d); // 5 = Saturday
    return {y, 3, 17 - (w - 5 + 7) % 7};
}

Date lunarNewYear(int y) { return fromTable(kLunarNewYear, y); }
Date diwali(int y) { return fromTable(kDiwali, y); }
Date hanukkahStart(int y) { return fromTable(kHanukkah, y); }

bool holidayOn(Holiday h, int y, int day)
{
    auto on = [&](const Date& d, int len) {
        const int from = dayOfYearOf(d);
        const int k = daysFrom(from, day);
        return k >= 0 && k < len;
    };
    switch (h) {
    case Holiday::LunarNewYear: return on(lunarNewYear(y), 1);
    case Holiday::Valentines: return on({y, 2, 14}, 1);
    case Holiday::StPatricks: return on({y, 3, 17}, 1) || on(stPatricksParade(y), 1);
    case Holiday::Easter: return on(easter(y), 1);
    case Holiday::MemorialDay: return on(memorialDay(y), 1);
    case Holiday::IndependenceDay: return on({y, 7, 4}, 1);
    case Holiday::LaborDay: return on(laborDay(y), 1);
    case Holiday::Halloween: return on({y, 10, 31}, 1);
    case Holiday::DiaDeMuertos: return on({y, 10, 31}, 3);
    case Holiday::Diwali: return on(diwali(y), 1);
    case Holiday::Thanksgiving: return on(thanksgiving(y), 1);
    case Holiday::Hanukkah: return on(hanukkahStart(y), 8);
    case Holiday::Christmas: return on({y, 12, 24}, 2);
    default: return false;
    }
}

float decorationsUp(Holiday h, int y, int day, float keen)
{
    keen = std::clamp(keen, 0.0f, 1.0f);
    // Up over [upFrom, upBy] days before the holiday, down over [downFrom, downBy] after.
    auto season = [&](const Date& d, float upFrom, float upBy, float downFrom, float downBy) {
        const float k = float(daysFrom(dayOfYearOf(d), day));
        // The keen ones put up early and take down late.
        const float early = upFrom + (upBy - upFrom) * (1.0f - keen);
        const float late = downFrom + (downBy - downFrom) * keen;
        if (k < 0.0f)
            return k >= -early ? 1.0f : 0.0f;
        return k <= late ? 1.0f : 0.0f;
    };
    switch (h) {
    case Holiday::LunarNewYear: return season(lunarNewYear(y), 21.0f, 7.0f, 7.0f, 15.0f);
    case Holiday::Valentines: return season({y, 2, 14}, 14.0f, 3.0f, 0.0f, 2.0f);
    case Holiday::StPatricks: return season({y, 3, 17}, 14.0f, 2.0f, 0.0f, 3.0f);
    case Holiday::Easter: return season(easter(y), 14.0f, 3.0f, 1.0f, 7.0f);
    case Holiday::MemorialDay: {
        // Flags from Memorial Day through the Fourth to Labor Day on the keen houses.
        const int k = daysFrom(dayOfYearOf(memorialDay(y)), day);
        const int end = daysFrom(dayOfYearOf(memorialDay(y)), dayOfYearOf(laborDay(y)));
        return k >= -3 && k <= int(float(end) * (0.2f + 0.8f * keen)) ? 1.0f : 0.0f;
    }
    case Holiday::IndependenceDay: return season({y, 7, 4}, 10.0f, 1.0f, 1.0f, 10.0f);
    case Holiday::LaborDay: return 0.0f; // (the Memorial Day flags)
    case Holiday::Halloween: return season({y, 10, 31}, 36.0f, 7.0f, 1.0f, 6.0f);
    case Holiday::DiaDeMuertos: return season({y, 10, 31}, 10.0f, 2.0f, 2.0f, 4.0f);
    case Holiday::Diwali: return season(diwali(y), 5.0f, 1.0f, 2.0f, 6.0f);
    case Holiday::Thanksgiving: return season(thanksgiving(y), 20.0f, 3.0f, 0.0f, 1.0f);
    case Holiday::Hanukkah: return season(hanukkahStart(y), 3.0f, 0.0f, 7.0f, 8.0f);
    case Holiday::Christmas: {
        // From the weekend after Thanksgiving (the keenest from 1 November)
        // to Epiphany (the slowest into late January).
        const int k = daysFrom(dayOfYearOf({y, 12, 25}), day);
        const int tg = dayOfYearOf(thanksgiving(y)) - dayOfYearOf({y, 12, 25}); // ~ -29
        const float upFrom = float(tg) + 3.0f, keenFrom = -55.0f;
        const float start = upFrom + (keenFrom - upFrom) * keen * keen + 6.0f * (1.0f - keen);
        const float end = 12.0f + 22.0f * keen * keen;
        return float(k) >= start && float(k) <= end ? 1.0f : 0.0f;
    }
    default: return 0.0f;
    }
}

float householdShare(Holiday h, float latino, float chinese)
{
    switch (h) {
    case Holiday::Christmas: return 0.62f;
    case Holiday::Halloween: return 0.45f;
    case Holiday::IndependenceDay: return 0.18f;
    case Holiday::MemorialDay: return 0.12f;
    case Holiday::Thanksgiving: return 0.08f;
    case Holiday::StPatricks: return 0.06f;
    case Holiday::Easter: return 0.07f;
    case Holiday::Valentines: return 0.03f;
    case Holiday::DiaDeMuertos: return 0.02f + 0.3f * latino;
    case Holiday::LunarNewYear: return 0.01f + 0.7f * chinese;
    case Holiday::Diwali: return 0.02f;
    case Holiday::Hanukkah: return 0.03f;
    default: return 0.0f;
    }
}

bool lightsOn(float hour, float sunsetHour, float keen)
{
    // On within ~20 minutes of sunset (timers, or someone flipping the switch),
    // off from 22:00 to 01:00; one house in eight leaves them on all night.
    const float on = sunsetHour - 0.2f + 0.5f * (1.0f - keen);
    const float off = 22.0f + 3.0f * keen;
    if (keen > 0.875f)
        return hour >= on || hour < 7.0f;
    if (off >= 24.0f)
        return hour >= on || hour < off - 24.0f;
    return hour >= on && hour < off;
}

float greenRiver(int y, float dayOfYear)
{
    // Dyed mid-morning of the parade Saturday; brightest that afternoon, fading
    // over the next day as the river carries it out (about 5 hours to full green).
    const float k = dayOfYear - float(dayOfYearOf(stPatricksParade(y)));
    return smooth(0.38f, 0.6f, k) * (1.0f - smooth(1.0f, 2.2f, k));
}

} // namespace sandbox::weather
