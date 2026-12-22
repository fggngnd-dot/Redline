#pragma once
// The Fathom Club's floor as people walk it: what's solid, the way round it,
// and the places to stand and watch each table. Ship frame, (x, z).
#include "Hall.h"

namespace deck {

class Floor {
public:
    Floor();
    static constexpr float kBody = 0.27f;  // half a person across the shoulders
    static constexpr float kApart = 0.58f; // nobody stands closer than this to anybody
    struct Disc { glm::vec2 at{0.0f}; float r = 0.0f; };

    bool clear(glm::vec2 p, float r = kBody) const; // nothing solid within r
    // The way there, corners cut. People are gone round. False if there is none.
    bool route(glm::vec2 from, glm::vec2 to, const std::vector<Disc>& people, std::vector<glm::vec2>& way) const;

    struct Slot { glm::vec2 at{0.0f}; float yaw = 0.0f; int row = 0; };
    // Where to stand round hall::spots()[thing] on the players' side, row 0 at the rail.
    const std::vector<Slot>& watching(int thing) const { return m_watching[size_t(thing)]; }
    // Places to pass the time: the windows, the bar, the ends of the room.
    const std::vector<Slot>& idling() const { return m_idling; }

private:
    static constexpr float kCell = 0.2f;
    static constexpr int kW = 110, kH = 200;
    static glm::vec2 middle(int c) { return {-hall::kHalfX + (float(c % kW) + 0.5f) * kCell, -hall::kHalfZ + (float(c / kW) + 0.5f) * kCell}; }
    static int cellAt(glm::vec2 p);
    int nearestOpen(glm::vec2 p, const std::vector<char>& shut, const std::vector<Disc>& people) const;
    struct Box { glm::vec2 lo, hi; };
    std::vector<Box> m_boxes;
    std::vector<Disc> m_discs;
    std::vector<char> m_shut;      // too close to something solid to walk
    std::vector<float> m_dear;     // and how much people would rather not
    std::vector<std::vector<Slot>> m_watching;
    std::vector<Slot> m_idling;
};

} // namespace deck
