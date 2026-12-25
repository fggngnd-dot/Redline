#pragma once
// What the player has done to the town, and when: the record every later year
// reads. No drawing, sound or physics in it, so the headless checks can run it
// (tests/PastChecks.cpp).
//
// Each deed keeps the day it was done. A town, or a newspaper, on some date
// only knows of the deeds done before that day: go back to before you planted
// the tree and there is no tree. Kept in a save as story flags, tt.did.<deed>
// with the day as its value (19551105).

#include "../World.h"
#include "../springfield/Changes.h"
#include "../story/StoryState.h"
#include "TimeCircuits.h"

#include <array>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::timetravel {

// The Tread-Over Boot Shop's sign shorts all year, and that Saturday night it burns the place out.
// Its owner reopens nowhere; the building is let to others by 1957. Unless somebody turns the sign off.
constexpr int kShopFire = 19551203;
constexpr int kShopRelet = 19570101;

struct PlantedTree {
    int day = 0;             // when it went in, 19551105
    glm::vec2 at{0.0f};      // world X/Z
    bool operator==(const PlantedTree&) const = default;
};

// A northern red oak in the open: heights and girths after the Forest Service's silvics manual and town tree
// measurements. A foot-high seedling, 1 m after a year, 6 at ten, 13 at thirty, 20 at seventy.
float treeHeight(float years);      // metres
float trunkRadius(float years);       // the trunk's radius at chest height, metres
float yearsBetween(int fromDay, const Date& to); // negative: before it

class TownRecord {
public:
    // Each returns whether it changed anything.
    bool saveShop(const Date& on);           // too late once it has burnt
    bool wreck(Front building, const Date& on);
    bool plant(glm::vec2 at, const Date& on);

    int shopSaved() const { return m_shop; }  // the day, 0: never
    int wrecked(Front building) const { return size_t(building) < m_wrecked.size() ? m_wrecked[size_t(building)] : 0; }
    const std::vector<PlantedTree>& trees() const { return m_trees; }
    // The earliest tree in the ground before `day` (nullptr: none), and whether there is one within `reach` of a spot on it.
    const PlantedTree* oldestTree(int day) const;
    const PlantedTree* treeNear(glm::vec2 at, float reach, int day) const;

    // The town's buildings on a date, for WorldSettings::changed.
    springfield::Changes changes(const Date& on) const;

    // Counts up with every change (the newspaper is set again).
    uint32_t version() const { return m_version; }
    bool empty() const;
    void clear();
    void save(story::StoryState& flags) const;
    void restore(const story::StoryState& flags);
    // "shop:19551105,tree:19551105,wreck.heers:19551105": for screenshots and tests. A tree goes in the square's bed.
    bool read(const std::string& list, glm::vec2 bed);

    static constexpr size_t kMaxTrees = 64;
    static constexpr float kTreeGap = 5.0f; // two trees no closer than this

private:
    int m_shop = 0;
    std::array<int, size_t(Front::Modern) + 1> m_wrecked{};
    std::vector<PlantedTree> m_trees; // in the order they were planted
    uint32_t m_version = 1;
};

} // namespace sandbox::timetravel
