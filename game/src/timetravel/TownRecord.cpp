#include "timetravel/TownRecord.h"

#include "springfield/Calendar.h"
#include "springfield/Square.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <sstream>

namespace sandbox::timetravel {

using springfield::stamp;

float treeHeight(float years)
{
    if (years <= 0.0f)
        return 0.35f;
    return 0.35f + 22.0f * std::pow(1.0f - std::exp(-0.032f * years), 1.15f);
}

float trunkRadius(float years)
{
    if (years <= 0.0f)
        return 0.005f;
    // About 9 mm of trunk a year while it's young and in the open, 7 when it's old.
    return 0.005f + 0.5f * (0.0092f * years - 0.000012f * years * years);
}

float yearsBetween(int fromDay, const Date& to)
{
    return float(springfield::daysBetween(springfield::fromStamp(fromDay), to)) / 365.25f;
}

bool TownRecord::saveShop(const Date& on)
{
    const int day = stamp(on);
    if (day >= kShopFire || (m_shop != 0 && m_shop <= day))
        return false;
    m_shop = day;
    ++m_version;
    return true;
}

bool TownRecord::wreck(Front building, const Date& on)
{
    if (building == Front::None || size_t(building) >= m_wrecked.size())
        return false;
    int& was = m_wrecked[size_t(building)];
    const int day = stamp(on);
    if (was != 0 && was <= day)
        return false; // it was already gone
    was = day;
    ++m_version;
    return true;
}

bool TownRecord::plant(glm::vec2 at, const Date& on)
{
    const int day = stamp(on);
    if (treeNear(at, kTreeGap, day + 1))
        return false;
    // One he'll plant here later never gets its chance: this one is in its way.
    std::erase_if(m_trees, [&](const PlantedTree& t) { return glm::distance(t.at, at) < kTreeGap; });
    if (m_trees.size() >= kMaxTrees)
        return false;
    m_trees.push_back({day, at});
    ++m_version;
    return true;
}

const PlantedTree* TownRecord::oldestTree(int day) const
{
    const PlantedTree* best = nullptr;
    for (const PlantedTree& t : m_trees)
        if (t.day < day && (!best || t.day < best->day))
            best = &t;
    return best;
}

const PlantedTree* TownRecord::treeNear(glm::vec2 at, float reach, int day) const
{
    for (const PlantedTree& t : m_trees)
        if (t.day < day && glm::distance(t.at, at) < reach)
            return &t;
    return nullptr;
}

springfield::Changes TownRecord::changes(const Date& on) const
{
    springfield::Changes c;
    const int day = stamp(on);
    for (size_t i = 0; i < m_wrecked.size(); ++i)
        if (m_wrecked[i] != 0 && m_wrecked[i] < day)
            c.wrecked |= 1u << i;
    using springfield::BootShop;
    if (c.wrecked >> uint32_t(Front::WalkOver) & 1u)
        return c; // nothing left to burn, or to save
    if (m_shop != 0 && m_shop < day)
        c.bootShop = day >= 19650000 ? BootShop::Kept : BootShop::AsBuilt; // (until then the whole street looked like it)
    else if (day >= kShopFire)
        c.bootShop = day < kShopRelet ? BootShop::Boarded : day < 19700000 ? BootShop::Gone : BootShop::AsBuilt; // (since the plaza, nobody's own)
    return c;
}

bool TownRecord::empty() const
{
    return m_shop == 0 && m_trees.empty() && std::all_of(m_wrecked.begin(), m_wrecked.end(), [](int d) { return d == 0; });
}

void TownRecord::clear()
{
    const uint32_t v = m_version;
    *this = {};
    m_version = v + 1;
}

void TownRecord::save(story::StoryState& flags) const
{
    auto put = [&](const std::string& key, int day) {
        if (day != 0)
            flags.set(key, day);
        else
            flags.erase(key);
    };
    put("tt.did.shop", m_shop);
    for (size_t i = 1; i < m_wrecked.size(); ++i)
        put(std::string("tt.did.wreck.") + springfield::frontId(Front(i)), m_wrecked[i]);
    flags.erasePrefix("tt.did.tree.");
    for (size_t i = 0; i < m_trees.size(); ++i) { // where, in centimetres
        const std::string key = "tt.did.tree." + std::to_string(i);
        flags.set(key, m_trees[i].day);
        flags.set(key + ".x", int(std::lround(m_trees[i].at.x * 100.0f)));
        flags.set(key + ".z", int(std::lround(m_trees[i].at.y * 100.0f)));
    }
}

void TownRecord::restore(const story::StoryState& flags)
{
    clear();
    auto day = [&](const std::string& key) {
        const int d = flags.get(key);
        return d != 0 && springfield::fromStamp(d).valid() ? d : 0;
    };
    m_shop = day("tt.did.shop");
    for (size_t i = 1; i < m_wrecked.size(); ++i)
        m_wrecked[i] = day(std::string("tt.did.wreck.") + springfield::frontId(Front(i)));
    for (size_t i = 0; i < kMaxTrees; ++i) {
        const std::string key = "tt.did.tree." + std::to_string(i);
        if (const int d = day(key))
            m_trees.push_back({d, glm::vec2(float(flags.get(key + ".x")), float(flags.get(key + ".z"))) * 0.01f});
    }
}

bool TownRecord::read(const std::string& list, glm::vec2 bed)
{
    std::istringstream in(list);
    std::string item;
    bool all = true;
    while (std::getline(in, item, ',')) {
        const size_t colon = item.find(':');
        const Date d = springfield::fromStamp(colon == std::string::npos ? 0 : std::atoi(item.c_str() + colon + 1));
        const std::string what = item.substr(0, colon);
        bool ok = d.valid();
        if (ok && what == "shop")
            ok = saveShop(d);
        else if (ok && what == "tree")
            ok = plant(bed, d);
        else if (ok && what.rfind("wreck.", 0) == 0) {
            Front f = Front::None;
            for (size_t i = 1; i < m_wrecked.size(); ++i)
                if (what.substr(6) == springfield::frontId(Front(i)))
                    f = Front(i);
            ok = wreck(f, d);
        } else
            ok = false;
        all = all && ok;
    }
    return all;
}

} // namespace sandbox::timetravel
