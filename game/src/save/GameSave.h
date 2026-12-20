#pragma once
// The game's own sections: every system that already keeps save lines, put
// into one registry (save/SaveRegistry.h) so a slot holds the WHOLE game:
//
//   clock         time of day, game seconds, play time
//   weather       regime, storm cells, ground water, snow        (World)
//   grid          the Blackout Sequence                          (World)
//   destruction   buildings blown open or down, broken windows   (World)
//   construction  rebuilds and the city's own building sites     (World)
//   heroes        cooling towers, stacks, water towers down      (World)
//   spans         bridge decks and El spans down                 (World)
//   reactor       Unit 0 and its fallout                         (World)
//   fuel          gas stations burnt out                         (Economy)
//   places        cash, homes, furniture, garage cars            (Economy)
//   record        fines owed, warrants                           (Economy)
//   phone         texts, settings                                (People)
//   story         every flag and choice                          (People)
//   residents     what the residents remember of Teo             (People)
//   cases         the detectives' case files and evidence        (People)
//   body          cores, injuries, habits, looks, workouts       (People)
//   stats         every number on the stats screen               (People)
//   player        where Teo stands, health, weapons, licence     (Player)
//
// Up to PR 52's slots, only places, body, grid, story and the player were in
// a slot: loading one brought blown-up buildings, burnt gas stations and
// fallen spans back. Now everything in this list is.

#include "save/SaveRegistry.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
namespace story {
class StoryState;
}
namespace phone {
class Phone;
}
namespace weather {
struct SeasonClock;
}
} // namespace sandbox

namespace sandbox::save {

// Bits of game state main.cpp keeps outside any system.
struct SessionState {
    int timeOfDay = 0;        // the sky preset (0 noon .. 3 night)
    float playSeconds = 0.0f; // time played, across every session of this save
    int saveCount = 0;        // saves made on this playthrough
};

struct GameRefs {
    Simulation* sim = nullptr;
    std::function<PlaceSystem*()> places; // main.cpp remakes its PlaceSystem: always ask for the current one
    story::StoryState* story = nullptr;
    phone::Phone* phone = nullptr;        // optional
    weather::SeasonClock* seasons = nullptr; // optional: the Fast season clock's start day
    SessionState* session = nullptr;
};

void registerGameSections(SaveRegistry& registry, const GameRefs& refs);

// The meta block: what the slot list shows.
std::vector<std::pair<std::string, std::string>> makeMeta(const std::string& place, const std::string& progress,
                                                          const SessionState& session, int cash);

// The build that wrote a save ("game" line): version and commit if CMake knew it.
std::string buildName();

} // namespace sandbox::save
