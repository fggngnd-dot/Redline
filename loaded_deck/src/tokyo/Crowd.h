#pragma once
// The people on Tokyo's pavements: going home, going out, waiting for the
// lights, umbrellas up when it rains.
#include "../People.h"
#include "Network.h"

#include <functional>

namespace deck::tokyo {

class Crowd {
public:
    Crowd(const City& city, const Network& net, uint64_t seed) : m_city(city), m_net(net), m_rng(seed) {}
    void update(float dt, const glm::vec3& eye, float hour, float seconds, float rain);
    void draw(const People& people, const glm::vec3& eye, const glm::vec3& ahead, float seconds, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    // The ones standing in the road just now, for the traffic to see.
    const std::vector<glm::vec2>& inTheRoad() const { return m_inRoad; }
    size_t size() const { return m_walkers.size(); }

    // The wind's hold on each of them, asked every step: it may take the umbrella, bend them and
    // carry them. Gives how much of their pace is left, and the shove, m/s (tokyo/Gale.h).
    struct Blown { float pace = 1.0f; glm::vec2 shove{0.0f}; };
    std::function<Blown(Person&, float dt)> wind;

private:
    // A way to walk: one edge of a street, in one direction.
    struct Way {
        int arc = -1;
        bool against = false; // walking from its end to its start
        float side = 1.0f;    // which edge, seen along the arc: + = right
    };
    struct Walker {
        Person who;
        Way way;
        float s = 0.0f; // metres done of this way
        float pace = 1.3f, wait = 0.0f, stuck = 0.0f, drift = 0.0f;
        bool crossing = false;
    };
    glm::vec2 spot(const Way& w, float s, float drift, glm::vec2* dir = nullptr) const;
    float ends(const Way& w) const; // how far short of the junction its pavement stops
    bool next(Walker& w, float seconds);
    void populate(const glm::vec3& eye, float hour, bool first);

    const City& m_city;
    const Network& m_net;
    Rng m_rng;
    std::vector<Walker> m_walkers;
    std::vector<glm::vec2> m_inRoad;
    float m_rain = 0.0f;
    bool m_started = false;
};

} // namespace deck::tokyo
