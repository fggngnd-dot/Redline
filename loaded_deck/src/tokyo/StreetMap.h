#pragma once
// Finding your way: the compass along the top, and the folding map (M).
#include "../Hud.h"
#include "City.h"

namespace deck::tokyo {

class StreetMap {
public:
    struct Mark { std::string name; glm::vec2 at{0.0f}; };
    explicit StreetMap(const City& city);
    // Which way things are, and how far. yaw: 0 = north, clockwise.
    void compass(Hud& hud, glm::vec2 you, float yaw, const std::vector<Mark>& marks) const;
    // The map, spread over the screen. zoom 0: everything; up to 4 closes in on you.
    void draw(Hud& hud, glm::vec2 you, float yaw, float zoom, const std::vector<Mark>& marks) const;

private:
    struct Run { glm::vec2 at, size; };
    const City& m_city;
    glm::vec2 m_lo{0.0f}, m_hi{0.0f};
    std::vector<Run> m_land, m_parks;
    std::vector<std::pair<glm::vec2, glm::vec2>> m_quays;
    std::vector<Mark> m_places;
};

} // namespace deck::tokyo
