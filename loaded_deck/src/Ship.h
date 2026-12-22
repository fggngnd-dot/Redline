#pragma once
// The S.S. Bellwether under way: how the sea rolls and pitches her, and the
// list that shifted ballast gives her.
//
// Roll is a damped pendulum with the ship's own natural period, driven by the
// slope of the waves going under her. Ship frame: +X starboard, +Y up, +Z aft.
#include "Core.h"

#include <array>

namespace deck {

class Ship {
public:
    explicit Ship(uint64_t seed = 1);

    // Significant wave height, metres (0 flat .. 9 storm). Eases there by itself.
    void setSea(float metres) { m_seaTarget = metres; }
    void jumpSea(float metres) { m_sea = m_seaTarget = metres; }
    float sea() const { return m_sea; }

    // The heeling pump: -1 fills the port tank, +1 the starboard tank, 0 stopped.
    void pump(float direction) { m_pump = glm::clamp(direction, -1.0f, 1.0f); }
    float pumping() const { return m_pump; }
    // Water moved so far, -1 (all to port) .. 1 (all to starboard).
    float ballast() const { return m_ballast; }
    void setBallast(float b) { m_ballast = glm::clamp(b, -1.0f, 1.0f); }
    float list() const { return m_ballast * kMaxList; } // the steady heel it gives, radians

    void step(float dt);

    float roll() const { return m_roll; }   // radians, + = starboard side down
    float pitch() const { return m_pitch; } // radians, + = bow down
    float rollRate() const { return m_rate; }
    float heave() const { return m_heave; }  // metres
    // What the clinometer's damped needle shows (the last few seconds' mean).
    float meanHeel() const { return m_mean; }
    // Which way things fall, in the ship's frame (m/s^2).
    glm::vec3 gravity() const;
    static glm::vec3 gravityFor(float roll, float pitch);

    static constexpr float kPeriod = 17.0f;         // natural roll period, seconds
    static constexpr float kDamping = 0.09f;        // of critical (fins housed, bilge keels only)
    static constexpr float kMaxList = 0.0873f;      // 5 degrees with one tank full
    static constexpr float kPumpSeconds = 90.0f;    // from level to a full tank

private:
    struct Wave { float omega, phase, share; };
    std::array<Wave, 7> m_rollWaves{}, m_pitchWaves{};
    float m_time = 0.0f, m_sea = 1.0f, m_seaTarget = 1.0f;
    float m_pump = 0.0f, m_ballast = 0.0f;
    float m_roll = 0.0f, m_rate = 0.0f, m_pitch = 0.0f, m_heave = 0.0f, m_mean = 0.0f;
};

} // namespace deck
