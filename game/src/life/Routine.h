#pragma once
// A resident's day (living city L1): when they get up, where they work, when
// they eat, what they do after work and on their days off, and when they go
// to bed. Built when needed from who they are (Census.h), the weekday, the
// date and the weather, the same every time for the same person and day, so
// the clerk who opens the corner store at 9:55 opens it again tomorrow.
//
// The day is a list of stops, each somewhere (a block and a door) for a
// while. Getting between two places takes time: a walk at 1.3 m/s for short
// hops, the El or a bus for long ones (only the walk to and from the stop is
// on the street), or the car. A night out or a night shift runs past
// midnight into the next day, so where someone is at 1 AM is found in the
// previous day's plan.
//
// The working day follows the American Time Use Survey's hour-by-hour curve
// of people at work (2021-25: 6% at 5 AM, 53% at 8 AM, 72% at 10 AM, a dip
// to 56% at noon for lunch, 32% at 5 PM, 2.4% at 3 AM), shifts follow how
// each kind of job works (diners open at 6, bars close at 2, the late bars
// at 4, hospitals run 7 to 7), and free time follows each person's hobbies:
// the gym after work, the corner tavern, church on Sunday morning, the
// beach on warm summer afternoons, the ballgame on game days.

#include "Census.h"

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>

namespace sandbox::life {

enum class Doing : uint8_t {
    Sleep,
    Home,      // at home, awake
    Travel,    // on the way somewhere (Stop::mode says how)
    Work,
    School,
    Lunch,     // lunch out near work
    Errand,    // the corner store, the post office, the grocery
    Shopping,
    Gym,
    Jog,
    DogWalk,
    Drink,     // a drink after work
    Dinner,    // dinner out
    NightOut,  // bars and clubs
    Church,
    Park,
    Beach,
    Ballgame,
    Event,     // at what's on: a market, a block party, watching the parade (life/Calendar.h)
    Count
};
const char* doingName(Doing d);
// Whether someone doing this is out on the street (or in a park, on a beach)
// rather than inside a building.
bool outdoors(Doing d);

enum class Mode : uint8_t { Walk, Transit, Drive };
const char* modeName(Mode m);

struct Stop {
    float from = 0.0f, to = 0.0f; // hours from the start of the day (past 24 = after midnight)
    Doing doing = Doing::Home;
    int bx = 0, bz = 0;           // where (Travel: the destination)
    glm::vec2 at{0.0f};           // the door, bench, park spot... (Travel: the destination)
    // Travel only: where from, and how.
    int fromBx = 0, fromBz = 0;
    glm::vec2 fromAt{0.0f};
    Mode mode = Mode::Walk;
};

// What the day is like (the same for everyone on the island).
struct DayContext {
    int day = 0;           // day index since the game started (0 = day 1, a Monday)
    int weekday = 0;       // 0 Monday .. 6 Sunday
    float dayOfYear = 172; // 0 = 1 January
    float tempC = 20.0f;   // the day's high, roughly
    bool wet = false;      // a rainy (or snowy) day: people stay in more
    // A ballgame today (Events: Lakeview Field), -1 if none.
    float gameStart = -1.0f, gameEnd = -1.0f;
    int gameBx = 0, gameBz = 0;
};
// Ballgames, the school year, the beach season.
bool schoolDay(const DayContext& c);
bool beachSeason(const DayContext& c); // the Friday before Memorial Day to Labor Day

constexpr int kMaxStops = 24;
struct DayPlan {
    float wake = 7.0f, bed = 23.0f; // hours (bed may be past 24)
    std::array<Stop, kMaxStops> stops{};
    int count = 0;
    bool add(const Stop& s)
    {
        if (count >= kMaxStops)
            return false;
        stops[size_t(count++)] = s;
        return true;
    }
};

DayPlan planDay(const Census& census, const Resident& r, const DayContext& c);

// Where someone is at a moment.
struct Whereabouts {
    Doing doing = Doing::Sleep;
    int bx = 0, bz = 0;        // the block they're on (travelling: the one nearest where they are now)
    glm::vec2 at{0.0f};        // where they are now (roughly, travelling)
    bool outside = false;      // out on the street
    // Travelling: where to, how, and how far along (0..1).
    bool travelling = false;
    Mode mode = Mode::Walk;
    int toBx = 0, toBz = 0;
    glm::vec2 to{0.0f}, from{0.0f};
    float progress = 0.0f;
    float since = 0.0f;        // hours since they set off
    Doing next = Doing::Home;  // what they're going to do there
    float until = 0.0f;        // hours from the start of `day` this lasts until
};

// `hour`: 0..24 on day `today.day`; `yesterday` is the day before (for nights
// that run past midnight). Builds the plans it needs.
Whereabouts whereAt(const Census& census, const Resident& r, const DayContext& today, const DayContext& yesterday,
                    float hour);

// How long a trip takes (hours) and how they'd make it.
Mode travelMode(const Resident& r, float metres);
float travelHours(Mode m, float metres);

} // namespace sandbox::life
