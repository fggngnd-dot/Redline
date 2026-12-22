#pragma once
// Two decks below the casino: the heeling pump that shifts water between the
// port and starboard tanks, and the engineer who looks in on it.
// Room frame: the ship's axes, the floor at 0, the door aft (+z), the desk forward.
#include "../People.h"
#include "../Ship.h"
#include "Games.h"

#include <redline/MeshBuilder.h>
#include <redline/Window.h>

namespace deck {

class PumpRoom {
public:
    PumpRoom(const Kit& kit, uint64_t seed);
    static constexpr glm::vec3 kAt{6.0f, -7.6f, 14.0f}; // in the ship's frame
    static constexpr glm::vec3 kHalf{5.0f, 1.45f, 4.5f};
    static glm::vec3 inside() { return kAt + glm::vec3(0.0f, 0.02f, 3.5f); } // where you come in
    static void solid(redline::MeshBuilder& b);                             // for walking into

    void enter();
    // Where you stand (ship frame) and how you act. True once the engineer has seen you.
    bool update(float dt, const glm::vec3& feet, const glm::vec3& ahead, const redline::Window& w, Ship& ship, Night& night);
    bool atDesk() const { return m_atDesk; }
    bool atDoor() const { return m_atDoor; }
    bool doorBusy() const { return m_round != Round::Away; } // he's on the stairs or in here
    void draw(const Stage& s, const People& people, const Ship& ship, const glm::vec3& eye, float seconds) const;
    void hud(Hud& h, const Ship& ship) const;
    void showRound(float seconds); // for pictures: the engineer, that long into his round

private:
    enum class Round { Away, Stairs, In, Look, Out };
    void round(float dt, Ship& ship, Night& night);
    bool sees(const glm::vec3& you) const;

    const Kit& m_kit;
    Rng m_rng;
    std::unique_ptr<redline::Mesh> m_shell, m_plant, m_lit;
    Round m_round = Round::Away;
    float m_clock = 40.0f;  // to the next thing he does
    bool m_blind = false;   // for pictures
    float m_open = 0.0f;    // the door, 0..1
    float m_wheel = 0.0f, m_lever = 0.0f, m_seen = 0.0f, m_shaft = 0.0f;
    bool m_atDesk = false, m_atDoor = false;
    Person m_engineer;
};

} // namespace deck
