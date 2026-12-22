#pragma once
// Eras (the time car easter egg): which Shy Town the world is built as.
//
// Only one era is ever in memory. A time jump rebuilds the whole world in the
// new era behind a white flash (main.cpp's timeJump, like a new seed): every
// generator reads the era from WorldSettings (and each Lot carries it), so
// buildings, landmarks and streets come out as they stood then. Nothing from
// two eras is resident together, which keeps the 8 GB budget safe.
//
// Today is the game as it always was. Older eras are our own Shy Town in the
// past, never a copy of real Chicago: real history sets the look and the
// rules of daily life (docs/wiki/Time-Travel.md, plan doc linked there).

#include <cstdint>
#include <string>

namespace sandbox::era {

enum class Era : uint8_t {
    Today = 0,    // the game as it is
    Twenties = 1, // the roaring 1920s: Prohibition, jazz, early motor cars, 1923-zoning towers
    Fire1871 = 2, // the wooden city on the night its great fire starts
    Count
};

// What a jump shows on the date card and the car's date screens.
struct EraInfo {
    const char* id;    // "today", "1920s", "1871" (flags, saves, dev menu)
    const char* name;  // "Today", "The 1920s", "1871"
    int year, month, day; // the date you arrive on (year 0 = the real date: Today)
    int hour;             // the hour you arrive at (-1 = keep the clock)
    const char* card;     // the line under "Shy Town" on the arrival card
};

// How the city is built in an era. Generators read these, never the enum, so
// a new era is mostly a new row (Era.cpp).
struct EraRules {
    int maxFloors = 200;         // ordinary buildings never go higher
    int rareTowerFloors = 0;     // > 0: one lot in ~tower chance may reach this (1920s showpiece towers)
    float towerChance = 0.0f;
    bool glassTowers = true;     // curtain-wall glass (from the 1950s on)
    bool modernStyles = true;    // bare concrete and stucco boxes
    bool woodBuildings = false;  // most homes and shops are wooden (balloon frame, clapboard)
    bool expressways = true;     // the expressway and highway network (roads/)
    bool elevatedTrains = true;  // the El
    bool motorCars = true;       // cars in traffic (false: horses and wagons)
    bool electricLight = true;   // electric street lights and lit windows (false: gas and oil)
    bool neon = true;            // neon signs (from the mid 1920s)
    bool plankSidewalks = false; // wooden sidewalks
    bool modernPolice = true;    // radios, cruisers, helicopters, the wanted stars as they are
};

const EraInfo& info(Era e);
const EraRules& rules(Era e);

// "today" / "now" / "2026", "1920s" / "20s" / "1926", "1871" / "fire" -> era.
bool parse(const std::string& text, Era& out);

// The era of the world being played. Set by the world swap (and at start up
// from --era or the save); read by anything that isn't handed a World, such
// as the time car's reactor and date screens.
Era current();
void setCurrent(Era e);

// Older than today: the car runs on its trash reactor (newer: the nuclear core).
inline bool isPast(Era e) { return e != Era::Today; }

} // namespace sandbox::era
