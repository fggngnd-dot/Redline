#pragma once
// The town's calendar: real days in Springfield's history that are different
// from the day before. Only the facts, with no drawing or physics in them, so
// the headless checks and the newspaper can read them too; DatedEvents.cpp
// puts them in the streets. Sources, and what is guessed, are in
// docs/springfield/SOURCES.md.
//
// What Teo changes is kept with the story's flags as "tt.event.<id>.<what>",
// its value the day he did it (stamp(), 19530815). An event looks at the day
// as well as the flag, so a cobra killed on 22 August is still in the grass
// for anyone who goes back to the 15th.

#include "../timetravel/TimeCircuits.h"

#include <functional>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::springfield {

using timetravel::Date;

int daysBetween(const Date& from, const Date& to); // whole days, the hour left out
int weekday(const Date& d);                        // 0 Sunday .. 6 Saturday
int stamp(const Date& d);                          // 19530815
Date fromStamp(int stamp);                         // (its hour is 8:00)
using FlagLookup = std::function<int(const std::string&)>; // 0: not set

// One front page. Printed from `day` days after the event (after the latest one, for a weekly event); one with a
// flag is printed only if the flag is set, and counts from the day in the flag.
struct Edition {
    int day = 1;
    const char* flag = nullptr;
    const char* headline = ""; // at most 42 letters
    const char* deck = "";     // at most 90
    const char* body = "";     // 50 to 110 words
};

struct TownEvent {
    const char* id = "";
    const char* name = "";    // what the dash and the map call it
    const char* place = "";
    Date first, last;         // the first and last day it can be seen
    int weekday = -1;         // only on this day of the week (-1: every day)
    float fromHour = 0.0f, toHour = 24.0f; // when there's most to see
    glm::vec2 blocks{0.0f};   // where, in blocks east and south of the square
    int weight = 5;           // 1..10, how much of the front page it takes
    std::vector<Edition> editions;
};

const std::vector<TownEvent>& events();
const TownEvent* event(const std::string& id);
bool onDay(const TownEvent& e, const Date& d);
bool live(const TownEvent& e, const Date& d);      // on that day, and inside its hours
Date latestStart(const TownEvent& e, const Date& d); // the last day it began on or before d (e.first if it hasn't yet)
// What a paper bought on `today` says about it; nullptr: nothing (it hasn't happened, or is a month old).
const Edition* editionFor(const TownEvent& e, const Date& today, const FlagLookup& flag);

// --- The cobra scare, 1953 -------------------------------------------------------------

enum class CobraEnd : uint8_t { Hoe, Dog, JackHandle, TearGas, Car, IcePick, CaughtByShop, CaughtForZoo };
struct Cobra {
    Date date;          // the day it was found
    glm::ivec2 block;   // the block it was on, from the one south-east of the square
    int side;           // the way its house faces (Lot::facing)
    CobraEnd end;
    const char* street;
};
const std::vector<Cobra>& cobras();     // in the order they were found
std::string cobraFlag(int cobra);       // "tt.event.cobras.<n>"
// Where one of them stands on a day.
enum class CobraDay : uint8_t { None, Hiding, Out, Gone };
CobraDay cobraOn(int cobra, const Date& d, const FlagLookup& flag);

// --- Saturday night at the theater, 1955 to 1960 -----------------------------------------

constexpr float kDoorsHour = 17.5f, kOnAirHour = 18.5f, kOffAirHour = 20.0f; // the network's 7:30 Eastern
constexpr const char* kShowName = "HILLTOP HOEDOWN"; // (ours: its name, its cast and its songs)
constexpr const char* kStageFlag = "tt.event.tv_night.on_stage";
bool showNight(const Date& d);

} // namespace sandbox::springfield
