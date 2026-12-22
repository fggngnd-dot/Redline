#pragma once
// Saving and loading the whole game: one autosave and five manual slots.
//
// Each slot is a small text file in the saves folder:
//   Windows: %APPDATA%\Redline\saves\slot0.sav ... slot5.sav
//   elsewhere: ~/.config/redline/saves/   (REDLINE_SAVE_DIR overrides both)
// Slot 0 is the autosave (after a mission, buying a home, sleeping...);
// slots 1-5 are the pause menu's. What's in one:
//   meta ...            what the load screen shows (where, when, play time, story progress)
//   player x y z yaw health
//   clock <time of day 0-3> <game seconds>
//   weapon <id> <magazine> <spare> / holding <id> / licence 1
//   cash, home, furniture, car (places/PlaceSystem: money, homes, garages)
//   body ...            cores, injuries, habits, looks (body/Body.h)
//   grid ...            the Blackout Sequence (power/PowerGrid.h)
//   story ...           every story flag and choice (story/StoryState.h)
//   state <key>         the island state he's in (Kaskaw when missing)
//   elsewhere <key> ... a place line (home, furniture, car) of a state he isn't in
// Lines a game doesn't know are skipped, so older saves still load.

#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
} // namespace sandbox

namespace sandbox::story {

class StoryState;

constexpr int kSaveSlots = 6;   // 0 autosave, 1..5 manual
constexpr int kAutosaveSlot = 0;

std::string saveDirectory();
std::string slotPath(int slot);

// What a slot's header says (read without loading the rest).
struct SlotSummary {
    bool exists = false;
    std::string place;      // "Kowal Park"
    std::string when;       // "2026-12-18 06:12" (local time)
    std::string progress;   // "Story: Out (Act 1)" or "Free roam"
    float playSeconds = 0.0f;
    int cash = 0;
    long long stamp = 0;    // seconds since 1970, to find the newest
};
SlotSummary readSummary(int slot);
// The newest slot that exists (-1: none).
int newestSlot();
// Only the story's flags out of a save, nothing changed in the game (false: no such save).
bool readFlags(const std::string& path, StoryState& story);
// The island state key a save was made in, read without loading it ("kaskaw" when it has none,
// empty when there's no such save).
std::string readStateKey(const std::string& path);
// "1 h 12 min".
std::string playTimeText(float seconds);

// Everything outside the simulation that goes in a save.
struct SaveExtras {
    int timeOfDay = 0;        // the sky's preset (0 noon .. 3 night)
    float playSeconds = 0.0f;
    std::string place;        // for the load screen
    std::string progress;     // for the load screen
    // The island state Teo is in (states/StateAtlas.h key: "kaskaw", "misery", "mittengan").
    // Empty in saves from before there were other states: Kaskaw.
    std::string state;
    // The homes, furniture and stored cars of the states he isn't in, each "<state key> <place line>".
    std::vector<std::string> elsewhere;
};

// Writes the whole game. False if the file couldn't be written.
bool writeSave(const std::string& path, const Simulation& sim, const PlaceSystem& places, const StoryState& story,
               const SaveExtras& extras);
bool writeSave(std::ostream& out, const Simulation& sim, const PlaceSystem& places, const StoryState& story,
               const SaveExtras& extras);
// Reads it back: the player is put where they saved (on foot), healed to
// what they had, weapons and money restored, wanted level cleared. False
// (and nothing changed) if the file is missing or isn't a save.
bool readSave(const std::string& path, Simulation& sim, PlaceSystem& places, StoryState& story, SaveExtras& extras);
bool readSave(std::istream& in, Simulation& sim, PlaceSystem& places, StoryState& story, SaveExtras& extras);

} // namespace sandbox::story
