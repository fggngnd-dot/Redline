#pragma once
// Sweet Spot Batting Cages (gigs J8): five cages, a wheel pitching machine at
// the end of each, from 40 mph slow-pitch to the 75 mph cage. The physics is
// activities/Batting.h; this is the token, the machine's rhythm, the bat in
// Teo's hands and the board.
//
// Keys: E at a cage's gate to buy a token ($3, 15 pitches), W/S looks for the
// pitch higher or lower in the zone, Space swings, F walks out.

#include "activities/Batting.h"

#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct CageInput {
    bool act = false, leave = false, swing = false; // swing: Space pressed
    int aim = 0;                                    // W/S pressed
};

struct CageSound {
    enum class Kind { Machine, Crack, Foul, Net, Mitt } kind;
    glm::vec3 at;
    float strength = 1.0f;
};

class BattingCage {
public:
    enum class Phase { Away, Batting, Done };
    static constexpr int kPrice = 3, kPitches = 15;
    static float cageSpeed(int cage); // mph by the cage's number

    void update(Simulation& sim, const PlaceSystem& places, const CageInput& in, int cash, float dt);
    void demo(Simulation& sim, const PlaceSystem& places, int cage);

    Phase phase() const { return m_phase; }
    bool inCage() const { return m_phase != Phase::Away; }
    bool hasCage() const { return m_hasCage; }
    float speed() const { return cageSpeed(m_cage); }
    int pitchesLeft() const { return m_left; }
    int hits() const { return m_hits; }
    int lineDrives() const { return m_lines; }
    float aimHeight() const { return 0.55f + 0.25f * float(m_aim + 1); } // 0.55 / 0.8 / 1.05 m
    int aimNotch() const { return m_aim; }
    bool ballLive() const { return m_ballLive; }
    glm::vec3 ballWorld() const { return toWorld(m_ball.pos); }
    float swingT() const { return m_swingT; } // s since the swing started (< 0: not swinging)
    float sinceRelease() const { return m_sinceRelease; }
    float untilPitch() const { return m_untilPitch; }
    const Hit* lastHit() const { return m_hasHit ? &m_hit : nullptr; }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    int takeCash();
    std::vector<CageSound> takeSounds();

    glm::vec3 toWorld(const glm::vec3& cage) const; // cage frame (plate origin, +z to the machine, +x the pull side) to world
    glm::vec3 frameX() const { return m_x; }
    glm::vec3 frameZ() const { return m_z; }
    const Batting& physics() const { return m_bat; }

private:
    bool m_anywhere = false;
    void say(const std::string& text, float now);
    void standIn(Simulation& sim);

    Phase m_phase = Phase::Away;
    bool m_hasCage = false;
    int m_cage = 0;
    glm::vec3 m_plate{0.0f}, m_x{1.0f, 0.0f, 0.0f}, m_z{0.0f, 0.0f, 1.0f};
    Batting m_bat;
    Pitch m_pitch;
    BattingBallState m_ball;
    bool m_ballLive = false, m_batted = false, m_swung = false, m_hasHit = false;
    Hit m_hit;
    float m_untilPitch = 0.0f, m_sinceRelease = -1.0f, m_swingT = -1.0f, m_wait = 0.0f;
    int m_left = 0, m_hits = 0, m_lines = 0, m_aim = 0, m_cashOut = 0;
    uint32_t m_seed = 777;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    std::vector<CageSound> m_sounds;
};

} // namespace sandbox::activities
