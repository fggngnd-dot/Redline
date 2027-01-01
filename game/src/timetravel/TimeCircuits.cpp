#include "timetravel/TimeCircuits.h"

#include "springfield/Springfield.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::timetravel {

namespace {
bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int g_firstYear = kFirstYear;
} // namespace

int firstYear() { return g_firstYear; }
void setFirstYear(int year) { g_firstYear = std::clamp(year, 1, kLastYear); }

int daysInMonth(int year, int month)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 0;
    return month == 2 && leap(year) ? 29 : days[month - 1];
}

bool Date::valid() const
{
    return year >= g_firstYear && year <= kLastYear && day >= 1 && day <= daysInMonth(year, month) && hour >= 0 && hour < 24 &&
           minute >= 0 && minute < 60;
}

void Date::addDays(int n)
{
    for (; n > 0; --n)
        if (++day > daysInMonth(year, month)) {
            day = 1;
            if (++month > 12) {
                month = 1;
                ++year;
            }
        }
    for (; n < 0; ++n)
        if (--day < 1) {
            if (--month < 1) {
                month = 12;
                --year;
            }
            day = daysInMonth(year, month);
        }
}

float Date::dayOfYear() const
{
    int d = day - 1;
    for (int m = 1; m < month; ++m)
        d += daysInMonth(year, m);
    return float(d);
}

std::string Date::text() const
{
    static const char* const names[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    char s[48];
    std::snprintf(s, sizeof s, "%s %02d %04d %02d:%02d", names[std::clamp(month, 1, 12) - 1], day, year, hour, minute);
    return s;
}

Date dateFromDayOfYear(int year, float dayOfYear, float hour)
{
    Date d;
    d.year = year;
    d.month = d.day = 1;
    const int last = leap(year) ? 365 : 364;
    d.addDays(std::clamp(int(dayOfYear), 0, last));
    const int minutes = std::clamp(int(hour * 60.0f), 0, 24 * 60 - 1);
    d.hour = minutes / 60;
    d.minute = minutes % 60;
    return d;
}

int worldEpoch(int year)
{
    int epoch = kFirstYear;
    for (int from : springfield::changeYears())
        if (from <= year)
            epoch = from;
    return epoch == springfield::changeYears().back() ? 0 : epoch; // 0: everything is there, today's city
}

Fuel fuelFor(int year) { return year < kNuclearAge ? Fuel::Trash : Fuel::Core; }

float FuelBay::loadTrash(float kg)
{
    const float in = std::clamp(kg, 0.0f, kHopperKg - m_trashKg);
    m_trashKg += in;
    return in;
}

bool FuelBay::loadCore()
{
    if (m_coreJumps + kJumpsPerCore > kMaxCoreJumps)
        return false;
    m_coreJumps += kJumpsPerCore;
    return true;
}

int FuelBay::jumpsLeft(int year) const
{
    return fuelFor(year) == Fuel::Core ? m_coreJumps : int((m_trashKg + 0.01f) / kJumpKg);
}

bool FuelBay::burn(int year)
{
    if (jumpsLeft(year) < 1)
        return false;
    if (fuelFor(year) == Fuel::Core)
        --m_coreJumps;
    else
        m_trashKg = std::max(m_trashKg - kJumpKg, 0.0f);
    return true;
}

void FuelBay::set(float trashKg, int coreJumps)
{
    m_trashKg = std::clamp(trashKg, 0.0f, kHopperKg);
    m_coreJumps = std::clamp(coreJumps, 0, kMaxCoreJumps);
}

void TimeCircuits::digit(int d)
{
    if (d < 0 || d > 9 || m_typed.size() >= 12)
        return;
    m_pick = -1;
    m_typed.push_back(char('0' + d));
}

void TimeCircuits::clearTyped()
{
    m_typed.clear();
    m_half = m_pick = -1;
}

const Date* TimeCircuits::been(int row) const
{
    return row >= 0 && size_t(row) < history.size() ? &history[history.size() - 1 - size_t(row)] : nullptr;
}

void TimeCircuits::scrollLog(int rows)
{
    if (history.empty())
        return;
    m_typed.clear();
    m_half = -1;
    m_pick = std::clamp(m_pick + rows, -1, int(history.size()) - 1); // up past the newest lets go of it
}

int TimeCircuits::logTop(int rows) const
{
    return std::clamp(m_pick - rows + 1, 0, std::max(int(history.size()) - rows, 0));
}

void TimeCircuits::backspace()
{
    if (!m_typed.empty())
        m_typed.pop_back();
}

Entry TimeCircuits::enter()
{
    if (const Date* chosen = picked()) {
        const Date d = *chosen;
        clearTyped();
        return setDestination(d) ? Entry::Set : Entry::Bad;
    }
    if (m_typed.empty()) {
        m_half = -1;
        if (!hasDestination)
            return Entry::None;
        primed = !primed;
        return Entry::Set;
    }
    const std::string t = m_typed;
    const int half = m_half;
    clearTyped();
    if (t.size() != 8 && t.size() != 12)
        return Entry::Bad;
    auto number = [&](size_t at, size_t n) { return std::stoi(t.substr(at, n)); };
    Date d;
    d.month = number(0, 2);
    d.day = number(2, 2);
    d.year = number(4, 4);
    // No time typed: the same time of day as now.
    d.hour = t.size() == 12 ? number(8, 2) : present.hour;
    d.minute = t.size() == 12 ? number(10, 2) : present.minute;
    if (t.size() == 12 && half >= 0 && d.hour >= 1 && d.hour <= 12)
        d.hour = d.hour % 12 + 12 * half;
    return setDestination(d) ? Entry::Set : Entry::Bad;
}

bool TimeCircuits::setDestination(const Date& d)
{
    if (!d.valid() || d == present)
        return false;
    destination = d;
    hasDestination = true;
    primed = true;
    return true;
}

void TimeCircuits::followClock(double hours)
{
    if (m_clock >= 0.0) {
        const int days = int(std::floor(hours / 24.0) - std::floor(m_clock / 24.0));
        if (days > 0)
            present.addDays(days);
    }
    m_clock = hours;
    const int minutes = std::clamp(int(std::fmod(hours, 24.0) * 60.0 + 1e-6), 0, 24 * 60 - 1);
    present.hour = minutes / 60;
    present.minute = minutes % 60;
}

bool TimeCircuits::update(float dt, float mps, bool inCar)
{
    const float mph = mps / kMetresPerSecondPerMph;
    if (mph < kJumpMph - 3.0f)
        m_mustSlow = false;
    if (!inCar || !hasDestination)
        m_phase = Phase::Idle;
    else if (!primed)
        m_phase = Phase::Safe;
    else if (fuel.jumpsLeft(present.year) < 1)
        m_phase = Phase::NoFuel;
    else if (mph >= kJumpMph && !m_mustSlow)
        m_phase = Phase::Charging;
    else
        m_phase = Phase::Primed;
    // It bleeds away twice as fast as it builds, so a moment off the speed isn't the end of a run.
    if (m_phase == Phase::Charging)
        m_charge = std::min(m_charge + dt / kChargeSeconds, 1.0f);
    else
        m_charge = std::max(m_charge - 2.0f * dt / kChargeSeconds, 0.0f);
    return m_phase == Phase::Charging && m_charge >= 1.0f;
}

bool TimeCircuits::arrive()
{
    if (!hasDestination || !primed || !fuel.burn(present.year))
        return false;
    departed = present;
    hasDeparted = true;
    history.push_back(departed);
    if (history.size() > kLogKept)
        history.erase(history.begin());
    clearTyped();
    present = destination;
    // Set for the way back: one less thing to type, but it takes a press of Enter to go.
    destination = departed;
    primed = false;
    m_clock = -1.0; // the game clock is about to be moved
    m_charge = 0.0f;
    m_mustSlow = true;
    m_phase = Phase::Idle;
    return true;
}

} // namespace sandbox::timetravel
