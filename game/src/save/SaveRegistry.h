#pragma once
// Every system's part of a save, in one place.
//
// A system joins the save with one call where the game is put together
// (main.cpp, or registerGameSections in save/GameSave.cpp):
//
//   saves.addLines("gigs", 1, 1,
//       [&](std::ostream& f) { gigs.save(f); },                          // its lines
//       [&](const std::string& line, int version) { return gigs.loadLine(line); },
//       [&] { gigs.reset(); });                                         // a new game's state
//
// Saving asks every section for its lines and puts each in its own block of
// the file (save/SaveArchive.h). Loading first resets EVERY section (so a
// save without your block leaves you as in a new game, never half old state),
// then reads the blocks in `order`, lowest first, whatever order the file has
// them in, then calls each section's `finish`.
//
// Versions: bump `version` when your lines change, and keep reading the old
// ones (`read` gets the block's version). A block older than `minVersion` is
// skipped (the section stays reset) and one newer than `version` is skipped
// too: both are logged and reported. Blocks no section here knows (a newer
// build's, another branch's) are kept and written back out on the next save,
// so an older build never deletes a newer one's progress.
//
// Rules for a section (see the plan doc's hook-in guide):
//   - its key never changes; save ids and names, never list positions;
//   - reset() puts it back exactly as a new game starts;
//   - only state the player caused: nothing the game rebuilds by itself.

#include "save/SaveArchive.h"

#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::save {

// Where in the load a section goes (lower first). The world comes before the
// economy, the economy before people, the player last.
namespace order {
constexpr int Clock = 50;
constexpr int World = 100;    // weather, power, destruction, construction...
constexpr int Economy = 200;  // money, homes, garages, gas stations, fines
constexpr int People = 300;   // phone, story, residents, body
constexpr int Player = 900;   // where Teo is, what he carries
} // namespace order

struct SectionHooks {
    std::string key;
    int version = 1;
    int minVersion = 1;
    int order = order::People;
    std::function<void(std::ostream&)> write;                     // the section's lines
    std::function<bool(const std::string& line, int version)> read; // one line; true if it was understood
    std::function<void()> reset;                                  // back to a new game (may be empty)
    std::function<void()> finish;                                 // after every block is read (may be empty)
    // Old flat saves (v1/v2) offer every line to every section, version 0;
    // `read` returning true claims it. False: this section never existed then.
    bool readsLegacy = true;
};

struct LoadReport {
    bool legacy = false;              // an old flat file
    int linesRead = 0;
    int linesIgnored = 0;             // lines no section understood
    std::vector<std::string> missing; // sections the file didn't have (left as a new game)
    std::vector<std::string> tooOld;  // blocks older than minVersion (left as a new game)
    std::vector<std::string> tooNew;  // blocks from a newer build (kept, not read)
    std::vector<std::string> unknown; // blocks no section here knows (kept)
    std::string summary() const;      // one line for the log
};

class SaveRegistry {
public:
    void add(SectionHooks hooks);
    void addLines(const std::string& key, int version, int minVersion, std::function<void(std::ostream&)> write,
                  std::function<bool(const std::string&, int)> read, std::function<void()> reset = {},
                  int order = order::People);
    void remove(const std::string& key);
    bool has(const std::string& key) const;
    const std::vector<SectionHooks>& sections() const { return m_sections; }

    // Every section's block, in load order, plus the blocks carried from the
    // last load that nothing here knew. `meta` goes first.
    Archive capture(const std::vector<std::pair<std::string, std::string>>& meta, const std::string& build) const;
    // Resets every section, reads the archive's blocks, finishes. Blocks it
    // couldn't read are kept for the next capture.
    LoadReport apply(const Archive& archive);
    // Every section back to a new game (New Story).
    void resetAll();

private:
    std::vector<SectionHooks> m_sections; // kept sorted by order (stable)
    std::vector<Section> m_carried;
};

} // namespace sandbox::save
