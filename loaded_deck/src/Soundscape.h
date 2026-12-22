#pragma once
// What there is to hear where you stand: the storm, the streets, the bay, the
// club and the pump room under it.
#include "Night.h"
#include "Sound.h"
#include "bay/Trip.h"
#include "tokyo/Crowd.h"
#include "tokyo/Traffic.h"
#include "tokyo/Wheel.h"

namespace deck {

struct Scene {
    glm::vec3 eye{0.0f}, feet{0.0f};
    float hour = 18.0f, dt = 0.0f, walked = 0.0f; // metres walked so far
    bool aboard = false, running = false;
    int room = -1; // rooms::Rooms::Which, when you're in one
    bool watch = false; // the fire watch is on its round, and makes its own noise
    const Weather& weather;
    const Aboard& ship;
    const Trip& trip;
    const tokyo::City& city;
    const tokyo::Traffic& traffic;
    const tokyo::Crowd& crowd;
    const tokyo::Wheel& wheel;
};

class Soundscape {
public:
    glm::vec3 parlour{0.0f}; // the pachinko parlour's door
    void hear(Sound& s, const Scene& n, std::vector<Cue>& cues); // empties cues
private:
    void storm(Sound& s, const Scene& n, float outside, float muffle);
    void streets(Sound& s, const Scene& n);
    void club(Sound& s, const Scene& n);
    void water(Sound& s, const Scene& n);
    void indoors(Sound& s, const Scene& n);
    float m_step = 0.0f, m_flash = 0.0f, m_thunder = -1.0f, m_strike = 0.0f, m_look = 0.0f, m_roll = 0.0f;
    glm::vec3 m_rail{1e6f};
    uint32_t m_horn = 0;
};

} // namespace deck
