#pragma once
// The Grindhouse skate plaza (gigs J8): Wheel Bite's rental window, a session
// on the plaza's concrete, the score and the record board. The board's
// physics and the tricks are activities/Skate.h; this puts Teo on the board,
// keeps the score and turns the plaza's local metres into the world.
//
//   * $5 at Wheel Bite's window rents a board for the day (a beat-up 8.0
//     with soft wheels); after that it's free to go again. You start on the
//     back deck of the far quarter pipe: roll forward to drop in.
//   * W push (on the flat), S drag a foot, A/D carve (in the air: spin),
//     hold Space to crouch and let go to ollie (on a transition: a pump),
//     Q kickflip in the air, F step off and hand the board back.
//   * Every trick lands in the combo; roll away clean for 2.5 s and the
//     combo banks (points x tricks). A bail costs the combo: Teo slams,
//     slides to a stop, gets up and steps back on.
//   * The shop keeps a record board: the plaza's best combo (a local's 6,480).
//     Beat it and the shop pays you $40 "flow money", once.

#include "activities/Skate.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct SkateKeys {
    bool act = false, leave = false;
    float push = 0.0f, brake = 0.0f, carve = 0.0f;
    bool crouch = false, flip = false;
};

struct SkateSound {
    enum class Kind { Pop, Land, Lock, Bail, Push } kind;
    glm::vec3 at{0.0f};
    float strength = 1.0f;
};

class SkateSession {
public:
    static constexpr int kRent = 5, kRecord = 6480, kPrize = 40;

    void update(Simulation& sim, const PlaceSystem& places, const SkateKeys& keys, int cash, float dt);
    // Screenshots: a scripted line run for `seconds` (0: to its best moment), then held still (until a key is pressed).
    //   0 cruising the flat, 1 a kickflip over the flat, 2 a 50-50 down the rail, 3 an air off the near quarter
    //   pipe after dropping in, 4 a bail (a sideways landing).
    void demo(Simulation& sim, const PlaceSystem& places, int line, float seconds);

    bool riding() const { return m_riding; }
    bool hasPlaza() const { return m_hasPlaza; }
    const Skateboard& board() const { return m_board; }
    bool frozen() const { return m_frozen; }

    // The board in the world: where its wheels touch, its nose, its up (deck normal, kickflips included).
    glm::vec3 boardPosition() const;
    glm::vec3 boardNose() const;
    glm::vec3 boardUp() const;
    glm::vec3 toWorld(glm::vec2 local, float z = 0.0f) const;
    glm::vec3 worldDir(glm::vec3 local) const; // plaza (x, y, z up) to a world direction
    glm::vec3 shop() const { return m_shop; }
    // Which way the rider's been going along the ground (world, flat): held through the air, where a camera should stay.
    glm::vec3 travelDirection() const { return m_travel; }

    int sessionPoints() const { return m_session; }
    int bestCombo() const { return m_best; }
    const std::string& lastCombo() const { return m_lastCombo; }
    int lastComboPoints() const { return m_lastComboPoints; }
    float lastComboTime() const { return m_lastComboAt; }
    const std::string& lastTrick() const { return m_lastTrick; }
    float lastTrickTime() const { return m_lastTrickAt; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    bool recordBeaten() const { return m_beaten; }
    int takeCash();
    std::vector<SkateSound> takeSounds();

private:
    void say(const std::string& text, float now);
    void start(Simulation& sim, bool paid);
    void stop(Simulation& sim);
    void poseTeo(Simulation& sim, const SkateInput& in, float dt);
    void handle(const std::vector<SkateEvent>& ev, float now);
    bool findPlaza(const Simulation& sim, const PlaceSystem& places);

    bool m_hasPlaza = false, m_riding = false, m_rented = false, m_beaten = false, m_frozen = false, m_anywhere = false;
    glm::vec3 m_travel{0.0f, 0.0f, 1.0f};
    glm::vec3 m_origin{0.0f}, m_ax{1.0f, 0.0f, 0.0f}, m_ay{0.0f, 0.0f, 1.0f}, m_shop{0.0f};
    Skateboard m_board;
    float m_pushPhase = 0.0f, m_pushBlend = 0.0f, m_crouchShown = 0.0f;
    int m_session = 0, m_best = 0, m_cashOut = 0, m_lastComboPoints = 0;
    std::string m_lastCombo, m_lastTrick, m_prompt, m_line;
    float m_lastComboAt = -100.0f, m_lastTrickAt = -100.0f, m_lineTime = -100.0f;
    std::vector<SkateSound> m_sounds;
};

} // namespace sandbox::activities
