#pragma once
// The 100% checklist (PROGRESS): what there is to do in Kaskaw and how much
// of it is done, read-only for the screens that draw it (the pause map's
// PROGRESS tab, the pause menu).
//
//   const save::Completion& c = save::completion();
//   c.percent();                       // 0..100, weighted
//   for (const auto& cat : c.categories)   // "Story missions", 7 of 12 ...
//       for (const auto& item : cat.items)  // "Out", done, where on the map
//
// It's rebuilt from the game's state (story flags, homes owned, The
// Collection, legendary animals...) by refreshCompletion(), which main.cpp
// calls when a screen opens and every few seconds; it is never saved itself
// (the save holds the state it's built from).
//
// A category with nothing in it yet (no missions of that kind written) is
// left out, so the percentage only ever counts what exists.

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
namespace story {
class StoryState;
class MissionSystem;
} // namespace story
namespace hunting {
class Hunting;
}
} // namespace sandbox

namespace sandbox::save {

struct CompletionItem {
    std::string id;   // "mission.out", "home.3", "collection.widowmaker"
    std::string name; // "Out"
    bool done = false;
    bool hasPlace = false;
    glm::vec2 place{0.0f}; // world x, z (where on the map), when hasPlace
};

struct CompletionCategory {
    std::string id;   // "story", "side", "strangers", "jobs", "homes", "collection", "legendary"
    std::string name; // "Story missions"
    float weight = 1.0f; // share of 100% (weights are normalised over the categories present)
    int done = 0, total = 0;
    std::vector<CompletionItem> items;
    float fraction() const { return total > 0 ? float(done) / float(total) : 0.0f; }
};

struct Completion {
    std::vector<CompletionCategory> categories;
    float percent() const; // 0..100
    const CompletionCategory* find(const std::string& id) const;
};

// What it's built from. Any pointer may be null (that category is left out).
struct CompletionSources {
    const story::StoryState* story = nullptr;
    const story::MissionSystem* missions = nullptr;
    const PlaceSystem* places = nullptr;
    const hunting::Hunting* hunting = nullptr;
};
Completion buildCompletion(const CompletionSources& src);

// The game's current checklist (what the screens read) and its refresh.
const Completion& completion();
void refreshCompletion(const CompletionSources& src);

} // namespace sandbox::save
