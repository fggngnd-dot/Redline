#pragma once
// The player's stats (the pause menu's PROGRESS > STATS pages), saved with
// the game as the "stats" section.
//
// Any system reports a stat with one call, no plumbing:
//
//   save::stats().add("combat.headshots");          // +1
//   save::stats().add("money.gigs", pay);           // + an amount
//   save::stats().max("travel.top_speed", kmh);     // keeps the highest
//   save::stats().favourite("fav.station", "WKSK", seconds); // most-used wins
//
// Stats this file doesn't list still count and save; they show at the end
// of the "Other" group with their id as the label until a line is added to
// the table in Stats.cpp (id, label, group, how to show the number).
//
// save/StatsTracker measures what it can by watching the game each frame
// (distances, top speed, wanted stars, deaths, arrests, money in and out),
// so most stats need nothing from other systems at all.

#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace sandbox::save {

enum class StatKind {
    Count,    // 12
    Money,    // $12,450
    Distance, // metres -> "12.4 km"
    Time,     // seconds -> "3 h 12 min"
    Speed,    // km/h -> "184 km/h"
    Percent,  // 0..100 -> "64%"
};

struct StatDef {
    const char* id;
    const char* label;
    const char* group;
    StatKind kind;
};
// Every stat the screen knows, in the order it shows them.
const std::vector<StatDef>& statTable();
// The groups in order ("General", "Getting around", ...).
const std::vector<std::string>& statGroups();

class Stats {
public:
    void add(const std::string& id, double amount = 1.0);
    void max(const std::string& id, double value);
    void set(const std::string& id, double value);
    // A tally per choice ("fav.vehicle": "Bravado Banshee" -> seconds driven); the screen shows the top one.
    void favourite(const std::string& id, const std::string& choice, double amount);

    double get(const std::string& id) const;
    std::string favouriteOf(const std::string& id) const; // "" if none yet

    // What the screen shows: every stat in the table (zeros included, so the
    // page never jumps around), then any unlisted ones, as text.
    struct Entry {
        std::string id, label, group, value;
    };
    std::vector<Entry> entries() const;
    static std::string format(StatKind kind, double value);

    void save(std::ostream& out) const;          // "stat <id> <value>", "fav <id> <amount> <choice...>"
    bool loadLine(const std::string& line);
    void clear();

private:
    std::map<std::string, double> m_values;
    std::map<std::string, std::map<std::string, double>> m_favourites;
};

// The game's one set of stats.
Stats& stats();

} // namespace sandbox::save
