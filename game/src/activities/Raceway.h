#pragma once
// Lead Foot Raceway (gigs J8): rental kart races on the block-sized outdoor
// track in Stockyards. The kart physics and the rivals' driving are
// activities/Karts.h; this is the booth, the grid, the start lights, the race
// itself, the chequered flag and the results board.
//
//   * $20 buys a five-lap race against five of the evening's regulars. You
//     start fifth on a two-by-two grid; the slots behind the line are painted.
//   * The start: settle on the grid, five red lights come on a second apart,
//     a random hold, lights out. Rental karts creep on a centrifugal clutch, so
//     they're held on the brake until then: on the gas before the lights go
//     out is a jump start, five seconds added at the end.
//   * Nosed into the tyres with no reverse gear (rental karts have none), a
//     marshal walks out and swings you back onto the line after a few seconds.
//   * When the leader takes the chequered flag the race is over for everyone
//     as they next cross the line. Win it and the next race is on the house.
//     The board keeps the track record (a regular's 24.81) and your best.
//
// Keys: E at the booth to buy a race; W gas, S brake, A/D steer; F pulls
// into the pits (out of the race) or walks off after the results.

#include "activities/Karts.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <string>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct RacewayInput {
    bool act = false, leave = false;
    float throttle = 0.0f, brake = 0.0f; // 0..1 (keys: held = 1)
    float steer = 0.0f;                  // -1 left .. 1 right (A/D)
};

struct RacewaySound {
    enum class Kind { Light, Go, Wall, Bump, Lap, Flag, Marshal } kind;
    glm::vec3 at{0.0f};
    float strength = 1.0f;
};

class Raceway {
public:
    enum class Phase { Away, Grid, Racing, Results };
    static constexpr int kPrice = 20, kLaps = 5, kKarts = 6, kTeo = 0;
    static constexpr float kRecord = 24.81f; // the track record on the board (Dee Marchetti, a Tuesday regular)

    void update(Simulation& sim, const PlaceSystem& places, const RacewayInput& in, int cash, float dt);
    // Screenshots and tests: a race already `seconds` in (0: on the grid with the lights coming on).
    void demo(Simulation& sim, const PlaceSystem& places, float seconds);

    Phase phase() const { return m_phase; }
    bool racing() const { return m_phase != Phase::Away; }
    bool hasTrack() const { return m_hasTrack; }
    const KartRace* race() const { return m_phase == Phase::Away ? nullptr : &m_race; }
    const std::string& name(int kart) const { return m_names[size_t(kart)]; }
    int lightsOn() const;          // red lights lit on the gantry: 0..5 (0 also once they're out)
    bool lightsOut() const { return m_phase == Phase::Racing || m_phase == Phase::Results; }
    float raceTime() const { return m_raceTime; }
    int position() const;          // Teo's place, 1 = leading
    int lap() const;               // Teo's lap, 1..kLaps
    bool flagOut() const { return m_flag; }
    bool finished(int kart) const { return m_finishedAt[size_t(kart)] >= 0.0f; }
    float finishTime(int kart) const { return m_finishedAt[size_t(kart)]; }
    const std::vector<int>& results() const { return m_results; }
    float penalty() const { return m_penalty; }
    float bestLap() const { return m_best; } // Teo's best ever here (this session)
    bool freeRace() const { return m_voucher; }
    float steer() const { return m_steer; }   // Teo's steering, -1..1 as the wheel's turned (for the view)
    float throttle(int kart) const { return m_controls[size_t(kart)].throttle; }
    float brake(int kart) const { return m_controls[size_t(kart)].brake; }

    // The track's frame: local metres (Karts.h) to the world.
    glm::vec3 toWorld(glm::vec2 local, float y = 0.0f) const;
    glm::vec3 worldDir(glm::vec2 local) const; // a direction, flat
    // +1 if the track's frame keeps its turning sense in the world (seen from above), -1 if it's mirrored.
    float handed() const { return (m_ax.z * m_ay.x - m_ax.x * m_ay.z) > 0.0f ? 1.0f : -1.0f; }
    glm::vec3 booth() const { return m_booth; }
    // The rental karts lined up in the pit by the booth (where they stand when nobody's racing).
    std::vector<std::pair<glm::vec3, glm::vec3>> pitKarts() const; // position, forward

    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    int takeCash();
    std::vector<RacewaySound> takeSounds();

private:
    void say(const std::string& text, float now);
    void start(Simulation& sim);
    void seatTeo(Simulation& sim);
    void finish(Simulation& sim, bool walkOff);
    void stepRace(Simulation& sim, const RacewayInput& in, float dt);
    bool m_anywhere = false;

    Phase m_phase = Phase::Away;
    bool m_hasTrack = false;
    glm::vec3 m_origin{0.0f}, m_ax{1.0f, 0.0f, 0.0f}, m_ay{0.0f, 0.0f, 1.0f}, m_booth{0.0f};
    KartRace m_race{kKarts};
    std::array<std::string, kKarts> m_names;
    std::array<float, kKarts> m_skill{}, m_finishedAt{};
    std::array<KartControls, kKarts> m_controls{};
    std::vector<int> m_results;
    float m_phaseTime = 0.0f, m_hold = 1.0f, m_raceTime = 0.0f, m_penalty = 0.0f, m_best = 0.0f, m_steer = 0.0f;
    int m_lastLight = 0;
    bool m_flag = false, m_voucher = false, m_jumped = false;
    uint32_t m_seed = 0x1ead;
    int m_cashOut = 0;
    std::string m_prompt, m_line;
    float m_lineTime = -100.0f;
    std::vector<RacewaySound> m_sounds;
};

} // namespace sandbox::activities
