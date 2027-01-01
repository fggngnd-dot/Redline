#include "timetravel/Purse.h"

#include "story/StoryState.h"
#include "timetravel/Era.h"

#include <algorithm>
#include <string>

namespace sandbox::timetravel {

int Purse::pocketMoney(int year) { return era::price(240, year); }

int Purse::begin(int year)
{
    m_year = year;
    m_bills = {{year, pocketMoney(year)}};
    return good();
}

int Purse::good() const
{
    int sum = 0;
    for (const auto& [from, dollars] : m_bills)
        if (from <= m_year)
            sum += dollars;
    return sum;
}

int Purse::fromLater() const
{
    int sum = 0;
    for (const auto& [from, dollars] : m_bills)
        if (from > m_year)
            sum += dollars;
    return sum;
}

void Purse::settle(int cash)
{
    int change = std::max(cash, 0) - good();
    if (change > 0)
        m_bills[m_year] += change;
    for (auto it = m_bills.upper_bound(m_year); change < 0 && it != m_bills.begin();) {
        --it; // the newest that are good here
        const int take = std::min(it->second, -change);
        it->second -= take;
        change += take;
        if (it->second == 0)
            it = m_bills.erase(it);
    }
}

int Purse::travel(int year)
{
    m_year = year;
    return good();
}

void Purse::save(story::StoryState& flags) const
{
    int i = 0;
    for (const auto& [from, dollars] : m_bills) {
        const std::string key = "tt.bills" + std::to_string(i++);
        flags.set(key + "_year", from);
        flags.set(key, dollars);
    }
    flags.set("tt.bills", i);
}

void Purse::restore(const story::StoryState& flags, int year)
{
    // (A game saved before there was a purse has none: its cash is settled as that year's bills.)
    m_year = year;
    m_bills.clear();
    for (int i = 0, n = std::clamp(flags.get("tt.bills"), 0, 400); i < n; ++i) {
        const std::string key = "tt.bills" + std::to_string(i);
        if (const int dollars = flags.get(key); dollars > 0)
            m_bills[flags.get(key + "_year")] += dollars;
    }
}

} // namespace sandbox::timetravel
