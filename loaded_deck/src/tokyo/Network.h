#pragma once
// The streets as something to drive: junctions, the ways between them, which
// side to keep to (the left), and the traffic signals.
#include "City.h"

namespace deck::tokyo {

struct Arc { // one direction along one road between two junctions
    int road = 0, from = 0, to = 0;
    int back = -1; // the same stretch the other way, -1 on a one-way street
    float length = 0.0f, width = 6.0f;
    bool oneWay = false, tram = false;
    int cls = 5;
    std::vector<glm::vec2> points; // the middle of the road, in the way it runs
    std::vector<float> along;      // metres at each point
    glm::vec2 at(float s, glm::vec2* dir = nullptr) const;
    // Where wheels go: metres right of the middle (left is negative).
    // Quiet enough, and wide enough, to leave a car at the left kerb.
    bool parks() const { return !tram && (cls == 3 || cls == 4) && width >= (oneWay ? 5.4f : 6.9f); }
    float lane() const { return parks() ? (oneWay ? 0.9f : -glm::clamp((width * 0.5f - 1.9f) * 0.5f, 0.95f, 1.7f)) : oneWay ? (tram ? -width * 0.5f + 1.7f : width > 6.5f ? -width * 0.25f : 0.0f) : tram ? -(1.55f + 1.25f + width * 0.5f) * 0.5f : -width * 0.25f; }
    bool passes() const { return oneWay || tram || width >= (parks() ? 8.0f : 5.6f); } // two cars can meet here without folding their mirrors
    float track() const { return oneWay ? width * 0.5f - 1.9f : -1.55f; }
};
struct Node {
    glm::vec2 at{0.0f};
    std::vector<int> out, in;
    int crossing = -1; // the signalled crossing it belongs to
};
struct Crossing { // one or more nodes close together under one set of signals
    glm::vec2 at{0.0f}, axis{1.0f, 0.0f};
    int arms = 0;
    float offset = 0.0f;
};
enum class Signal : uint8_t { Green, Amber, Red };

class Network {
public:
    explicit Network(const City& city);
    std::vector<Node> nodes;
    std::vector<Arc> arcs;
    std::vector<Crossing> crossings;
    // For traffic coming at a crossing in a direction.
    Signal signal(int crossing, glm::vec2 heading, float seconds) const;
    // The signal at the end of an arc, or green where there is none.
    Signal ahead(const Arc& a, float seconds) const;
    bool signalled(const Arc& a) const; // has its own lights at its end
    float stopLine(const Arc& a) const; // metres before its end where you wait
    std::vector<int> near(glm::vec2 p, float radius) const; // arcs
    // The shortest way between two places: arcs, and whether each is taken backwards.
    // On foot one-way streets don't matter.
    std::vector<std::pair<int, bool>> way(glm::vec2 from, glm::vec2 to, bool onFoot) const;
    // The same as points to go through: the left-hand lane, or by the left-hand wall.
    std::vector<glm::vec2> route(glm::vec2 from, glm::vec2 to, bool onFoot) const;

private:
    std::map<std::pair<int, int>, std::vector<int>> m_grid;
};

} // namespace deck::tokyo
