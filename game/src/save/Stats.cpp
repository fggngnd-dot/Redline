#include "save/Stats.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace sandbox::save {

const std::vector<StatDef>& statTable()
{
    using K = StatKind;
    static const std::vector<StatDef> table = {
        // General
        {"general.play_time", "Time played", "General", K::Time},
        {"general.saves", "Times saved", "General", K::Count},
        {"general.days", "Days passed in Kaskaw", "General", K::Count},
        {"general.flatlined", "Times flatlined", "General", K::Count},
        {"general.cuffed", "Times cuffed", "General", K::Count},
        {"general.missions", "Missions passed", "General", K::Count},
        {"general.mission_fails", "Missions failed", "General", K::Count},
        {"general.photos", "Photos taken", "General", K::Count},
        // Getting around
        {"travel.walked", "Distance walked", "Getting around", K::Distance},
        {"travel.ran", "Distance run", "Getting around", K::Distance},
        {"travel.swum", "Distance swum", "Getting around", K::Distance},
        {"travel.driven", "Distance driven", "Getting around", K::Distance},
        {"travel.boated", "Distance by boat", "Getting around", K::Distance},
        {"travel.cycled", "Distance cycled", "Getting around", K::Distance},
        {"travel.flown", "Distance flown", "Getting around", K::Distance},
        {"travel.drive_time", "Time behind the wheel", "Getting around", K::Time},
        {"travel.top_speed", "Top speed in a car", "Getting around", K::Speed},
        {"travel.fastest_on_foot", "Fastest on foot", "Getting around", K::Speed},
        // Vehicles
        {"vehicles.entered", "Vehicles driven", "Vehicles", K::Count},
        {"vehicles.stolen", "Vehicles stolen", "Vehicles", K::Count},
        {"vehicles.crashes", "Crashes", "Vehicles", K::Count},
        {"vehicles.wrecked", "Vehicles wrecked", "Vehicles", K::Count},
        {"vehicles.tyres_blown", "Tyres blown", "Vehicles", K::Count},
        {"vehicles.towed", "Cars towed", "Vehicles", K::Count},
        {"vehicles.fuel_bought", "Fuel bought (litres)", "Vehicles", K::Count},
        // Crime and heat
        {"crime.times_wanted", "Times wanted", "Crime and heat", K::Count},
        {"crime.highest_stars", "Most stars at once", "Crime and heat", K::Count},
        {"crime.stars_evaded", "Stars evaded", "Crime and heat", K::Count},
        {"crime.wanted_time", "Time wanted", "Crime and heat", K::Time},
        {"crime.robberies", "Robberies", "Crime and heat", K::Count},
        {"crime.tickets", "Tickets", "Crime and heat", K::Count},
        {"crime.fines_paid", "Fines paid", "Crime and heat", K::Money},
        // Combat
        {"combat.shots", "Shots fired", "Combat", K::Count},
        {"combat.hits", "Shots that hit", "Combat", K::Count},
        {"combat.headshots", "Headshots", "Combat", K::Count},
        {"combat.kills", "Kills", "Combat", K::Count},
        {"combat.takedowns", "Takedowns", "Combat", K::Count},
        {"combat.fights_won", "Fist fights won", "Combat", K::Count},
        {"combat.disarms", "Disarms", "Combat", K::Count},
        // Money
        {"money.earned", "Money earned", "Money", K::Money},
        {"money.spent", "Money spent", "Money", K::Money},
        {"money.missions", "From missions", "Money", K::Money},
        {"money.gigs", "From gig jobs", "Money", K::Money},
        {"money.hunting", "From hunting", "Money", K::Money},
        {"money.homes", "Spent on homes", "Money", K::Money},
        {"money.cars", "Spent on cars", "Money", K::Money},
        {"money.clothes", "Spent on clothes and looks", "Money", K::Money},
        {"money.food", "Spent on food and drink", "Money", K::Money},
        // Wellbeing
        {"body.workouts", "Workouts", "Wellbeing", K::Count},
        {"body.meals", "Meals", "Wellbeing", K::Count},
        {"body.sleep", "Hours slept", "Wellbeing", K::Count},
        {"body.injuries", "Injuries", "Wellbeing", K::Count},
        // World
        {"world.buildings_down", "Buildings brought down", "World", K::Count},
        {"world.windows", "Windows broken", "World", K::Count},
        {"world.blackouts", "Blackouts caused", "World", K::Count},
        {"world.storms", "Storms lived through", "World", K::Count},
        {"world.animals", "Animals hunted", "World", K::Count},
    };
    return table;
}

const std::vector<std::string>& statGroups()
{
    static const std::vector<std::string> groups = {"General", "Getting around", "Vehicles", "Crime and heat", "Combat",
                                                    "Money", "Wellbeing", "World", "Favourites", "Other"};
    return groups;
}

namespace {

// The favourites the screen shows, and their labels.
struct FavDef {
    const char* id;
    const char* label;
};
const FavDef kFavourites[] = {
    {"fav.vehicle", "Most driven vehicle"},
    {"fav.weapon", "Most used weapon"},
    {"fav.station", "Most played station"},
    {"fav.district", "Most visited area"},
};

std::string thousands(long long v)
{
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return (v < 0 ? "-" : "") + s;
}

} // namespace

std::string Stats::format(StatKind kind, double v)
{
    char buf[64];
    switch (kind) {
    case StatKind::Count: return thousands((long long)std::llround(v));
    case StatKind::Money: return "$" + thousands((long long)std::llround(v));
    case StatKind::Distance:
        if (v < 1000.0)
            return std::to_string(int(std::lround(v))) + " m";
        std::snprintf(buf, sizeof buf, "%.1f km", v / 1000.0);
        return buf;
    case StatKind::Time: {
        const long long minutes = (long long)(v / 60.0);
        if (minutes < 1)
            return std::to_string(int(v)) + " s";
        if (minutes < 60)
            return std::to_string(minutes) + " min";
        return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
    }
    case StatKind::Speed: return std::to_string(int(std::lround(v))) + " km/h";
    case StatKind::Percent: return std::to_string(int(std::lround(v))) + "%";
    }
    return "";
}

void Stats::add(const std::string& id, double amount)
{
    if (std::isfinite(amount))
        m_values[id] += amount;
}

void Stats::max(const std::string& id, double value)
{
    if (!std::isfinite(value))
        return;
    auto it = m_values.find(id);
    if (it == m_values.end() || value > it->second)
        m_values[id] = value;
}

void Stats::set(const std::string& id, double value)
{
    if (std::isfinite(value))
        m_values[id] = value;
}

void Stats::favourite(const std::string& id, const std::string& choice, double amount)
{
    if (choice.empty() || !std::isfinite(amount))
        return;
    m_favourites[id][choice] += amount;
}

double Stats::get(const std::string& id) const
{
    auto it = m_values.find(id);
    return it == m_values.end() ? 0.0 : it->second;
}

std::string Stats::favouriteOf(const std::string& id) const
{
    auto it = m_favourites.find(id);
    if (it == m_favourites.end() || it->second.empty())
        return "";
    auto best = std::max_element(it->second.begin(), it->second.end(),
                                 [](const auto& a, const auto& b) { return a.second < b.second; });
    return best->first;
}

std::vector<Stats::Entry> Stats::entries() const
{
    std::vector<Entry> out;
    for (const StatDef& d : statTable())
        out.push_back({d.id, d.label, d.group, format(d.kind, get(d.id))});
    for (const FavDef& f : kFavourites) {
        const std::string top = favouriteOf(f.id);
        out.push_back({f.id, f.label, "Favourites", top.empty() ? "-" : top});
    }
    for (const auto& [id, v] : m_values) {
        const bool listed = std::any_of(statTable().begin(), statTable().end(), [&](const StatDef& d) { return id == d.id; });
        if (!listed)
            out.push_back({id, id, "Other", format(StatKind::Count, v)});
    }
    return out;
}

void Stats::save(std::ostream& out) const
{
    for (const auto& [id, v] : m_values)
        out << "stat " << id << " " << v << "\n";
    for (const auto& [id, choices] : m_favourites)
        for (const auto& [choice, amount] : choices)
            out << "fav " << id << " " << amount << " " << choice << "\n";
}

bool Stats::loadLine(const std::string& line)
{
    std::istringstream s(line);
    std::string what, id;
    s >> what >> id;
    if (what == "stat") {
        double v = 0.0;
        if (s >> v)
            set(id, v);
        return true;
    }
    if (what == "fav") {
        double amount = 0.0;
        std::string choice;
        if (s >> amount) {
            std::getline(s, choice);
            if (!choice.empty() && choice[0] == ' ')
                choice.erase(0, 1);
            favourite(id, choice, amount);
        }
        return true;
    }
    return false;
}

void Stats::clear()
{
    m_values.clear();
    m_favourites.clear();
}

Stats& stats()
{
    static Stats s;
    return s;
}

} // namespace sandbox::save
