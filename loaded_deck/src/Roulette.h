#pragma once
// A double-zero roulette wheel: the ball is a real ball in a real bowl.
//
// Shapes are surfaces of revolution about the spindle: a rim track the ball is
// thrown round, a cone sloping down from it with eight brass deflectors, and
// the turning rotor with its number ring, 38 pockets and frets. The ball feels
// the ship's gravity, so when the wheel leans it leaves the rim on some parts
// of the bowl far more often than others (Small & Tse 2012, arXiv 1204.6412:
// it leaves where speed^2 falls under g r tan(slope + tilt x cos angle)).
//
// Nothing here picks the number. Metres, seconds; x/z in the wheel's plane,
// y up from the bottom of the pockets.
#include "Core.h"

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace deck {

constexpr int kPockets = 38;
// Clockwise from 0, as the regulation gives it (205 CMR 146.10). 37 stands for 00.
extern const std::array<int, kPockets> kWheelOrder;
bool isRed(int number);
const char* numberName(int number); // "0", "00", "17"
int pocketOf(int number);           // where on the wheel a number sits (0..37)

class RouletteWheel {
public:
    // From 205 CMR 146.10-11: a wheel over 30 in across, a ball 3/4 in.
    static constexpr float kBallR = 0.0095f;
    static constexpr float kRimR = 0.385f;       // the ball's centre on the track
    static constexpr float kDeflectorR = 0.322f;
    static constexpr float kRotorR = 0.262f;     // the turning part starts here
    static constexpr float kPocketOut = 0.222f, kPocketIn = 0.178f;
    static constexpr float kFretHeight = 0.013f;
    static constexpr int kDeflectors = 8;
    // Not published by any maker we could find: tuned until a spin looks and
    // lasts like a real one (15-25 s, dropping at about two seconds a lap).
    static constexpr float kSlope = 0.31f;       // radians, the cone under the rim
    static constexpr float kRimDrag = 0.24f, kRimAir = 0.011f; // rad/s^2, and per (rad/s)^2

    enum class Phase { Idle, Rim, Loose, Settled };
    struct Knock { enum class On { Deflector, Bowl, Rotor, Fret } on; float speed; };

    void setRotor(float speed) { m_rotorSpeed = speed; }
    void launch(Rng& rng);
    void launch(float angle, float speed, float rotorSpeed); // exact, for tests and predictions
    void clear() { m_phase = Phase::Idle; m_result = -1; } // the dealer picks the ball out
    // Advances by dt with the ship's gravity (wheel frame).
    void step(float dt, const glm::vec3& gravity);

    Phase phase() const { return m_phase; }
    glm::vec3 ball() const { return m_pos; }
    float ballAngle() const { return std::atan2(m_pos.z, m_pos.x); }
    float ballSpeed() const { return m_ballSpin; } // rad/s round the rim
    float rotorAngle() const { return m_rotor; }
    float rotorSpeed() const { return m_rotorSpeed; }
    float time() const { return m_time; }
    float dropAngle() const { return m_dropAngle; } // where it left the rim
    int result() const { return m_result; }          // the number, once settled
    std::vector<Knock> takeKnocks() { return std::exchange(m_knocks, {}); }

    // Height of the bowl under the ball's centre at radius r (ball centre height, ball resting).
    static float surface(float r);
    static float deflectorAngle(int i) { return (float(i) + 0.5f) * kTau / kDeflectors; }

private:
    void stepRim(float dt, const glm::vec3& g);
    void stepLoose(float dt, const glm::vec3& g);
    void knock(Knock::On on, float speed);

    Phase m_phase = Phase::Idle;
    glm::vec3 m_pos{0.0f}, m_vel{0.0f};
    float m_ballSpin = 0.0f, m_rotor = 0.0f, m_rotorSpeed = 2.0f;
    float m_time = 0.0f, m_still = 0.0f, m_dropAngle = 0.0f;
    int m_result = -1;
    std::vector<Knock> m_knocks;
};

// --- Bets ---
struct RouletteBet {
    enum class Kind { Straight, Split, Street, Corner, TopLine, SixLine, Column, Dozen, Red, Black, Odd, Even, Low, High } kind;
    std::array<int, 6> numbers{-1, -1, -1, -1, -1, -1}; // inside bets
    int index = 0;                                       // column / dozen 0..2
    int amount = 0;
};
bool wins(const RouletteBet& bet, int number);
int paysTo1(RouletteBet::Kind kind);
// What comes back over the table: the stake and its winnings, or 0.
int payout(const RouletteBet& bet, int number);

// --- Clocking the wheel ---
// The click-timer in your shoe: tap when the ball passes the mark, twice, and
// when the green zero does, twice. Two laps give two speeds; the rest is the
// same sum the authors of the paper did by hand.
class WheelClock {
public:
    void reset() { *this = WheelClock{}; }
    void tapBall(float time);
    void tapZero(float time);
    bool ready() const { return m_ballSpeed > 0.0f && m_rotorSpeed > 0.0f; }
    int ballTaps() const { return m_ballTaps; }
    int zeroTaps() const { return m_zeroTaps; }
    // The pocket most likely under the ball when it drops (index into the
    // wheel), with gravity as it is now. -1 if not ready.
    int predict(const glm::vec3& gravity) const;

private:
    int m_ballTaps = 0, m_zeroTaps = 0;
    float m_ballAt = 0.0f, m_zeroAt = 0.0f, m_ballSpeed = 0.0f, m_rotorSpeed = 0.0f;
};

} // namespace deck
