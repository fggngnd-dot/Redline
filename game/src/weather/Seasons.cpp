#include "Seasons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace sandbox::weather {

namespace {
constexpr int kStarts[13] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
const char* kMonths[12] = {"January", "February", "March", "April", "May", "June",
                           "July", "August", "September", "October", "November", "December"};
float wrapDay(float d) { return std::fmod(std::fmod(d, 365.0f) + 365.0f, 365.0f); }
} // namespace

float realDayOfYear()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    // tm_yday counts 29 February in leap years; fold it onto a 365-day year.
    int day = kStarts[std::clamp(local.tm_mon, 0, 11)] + local.tm_mday - 1;
    day = std::min(day, 364);
    return float(day) + (float(local.tm_hour) + float(local.tm_min) / 60.0f) / 24.0f;
}

float SeasonClock::dayOfYear(double gameHours)
{
    switch (mode) {
    case SeasonMode::Fixed: {
        if (fixedDay >= 0.0f)
            return wrapDay(fixedDay);
        const int m = std::clamp(fixedMonth, 1, 12);
        return float(kStarts[m - 1] + 14);
    }
    case SeasonMode::Fast: {
        if (startDay < 0.0f)
            startDay = realDayOfYear();
        const float perSeason = std::max(fastGameDaysPerSeason, 0.25f);
        const float days = float(gameHours / 24.0) * (365.0f / 4.0f) / perSeason;
        return wrapDay(startDay + days);
    }
    case SeasonMode::RealDate:
    default:
        return realDayOfYear();
    }
}

float typicalSnowDepth(float dayOfYear)
{
    // Days from 1 January, running back into December.
    float d = wrapDay(dayOfYear);
    if (d > 300.0f)
        d -= 365.0f;
    // Rises from 1 December (-31) to a peak round 25 January (24), gone by mid March (74).
    if (d < -31.0f || d > 74.0f)
        return 0.0f;
    const float t = d < 24.0f ? (d + 31.0f) / 55.0f : 1.0f - (d - 24.0f) / 50.0f;
    return 0.1f * std::clamp(t, 0.0f, 1.0f);
}

const char* seasonName(float dayOfYear)
{
    const float d = wrapDay(dayOfYear);
    if (d < 59.0f || d >= 334.0f)
        return "Winter";
    if (d < 151.0f)
        return "Spring";
    if (d < 243.0f)
        return "Summer";
    return "Autumn";
}

std::string dateName(float dayOfYear)
{
    const int d = std::clamp(int(wrapDay(dayOfYear)), 0, 364);
    int m = 0;
    while (m < 11 && d >= kStarts[m + 1])
        ++m;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d %s", d - kStarts[m] + 1, kMonths[m]);
    return buf;
}

bool parseDate(const std::string& text, float& dayOfYear)
{
    int y = 0, m = 0, d = 0;
    if (std::sscanf(text.c_str(), "%d-%d-%d", &y, &m, &d) == 3) {
    } else if (std::sscanf(text.c_str(), "%d-%d", &m, &d) == 2) {
    } else {
        return false;
    }
    if (m < 1 || m > 12 || d < 1 || d > 31)
        return false;
    dayOfYear = float(std::min(kStarts[m - 1] + d - 1, kStarts[m] - 1)) + 0.5f;
    return true;
}

} // namespace sandbox::weather
