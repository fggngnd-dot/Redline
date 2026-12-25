#pragma once
// The story's view of saving (PR 52's API, kept for the missions code and
// its checks). The real work is in save/: the file format and its blocks
// (SaveArchive), every system's section (GameSave, SaveRegistry) and the
// slots on disk (SaveStore). Slot numbers here: 0 = the autosave, 1..12 =
// the manual slots. main.cpp uses save/ directly (quicksave, rotating
// autosaves, background writes).

#include <functional>
#include <iosfwd>
#include <string>

namespace sandbox {
class Simulation;
class PlaceSystem;
} // namespace sandbox

namespace sandbox::story {

class StoryState;

constexpr int kSaveSlots = 13;  // 0 autosave, 1..12 manual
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
// "1 h 12 min".
std::string playTimeText(float seconds);

// Everything outside the simulation that goes in a save.
struct SaveExtras {
    int timeOfDay = 0;        // the sky's preset (0 noon .. 3 night)
    float playSeconds = 0.0f;
    std::string place;        // for the load screen
    std::string progress;     // for the load screen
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
