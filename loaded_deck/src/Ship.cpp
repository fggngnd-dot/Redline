#include "Ship.h"

#include <algorithm>

namespace deck {

Ship::Ship(uint64_t seed)
{
    Rng rng(seed ^ 0x5ea);
    // A narrow band of wave periods round 14 s on the beam (roll) and 8 s
    // ahead (pitch): neighbours beat against each other, so big rolls come in
    // sets, as they do at sea.
    float rollSum = 0.0f, pitchSum = 0.0f;
    for (size_t i = 0; i < m_rollWaves.size(); ++i) {
        const float k = (float(i) - 3.0f) / 3.0f; // -1..1
        const float share = std::exp(-1.5f * k * k);
        m_rollWaves[i] = {kTau / (14.0f + 5.0f * k + rng.range(-0.4f, 0.4f)), rng.range(0.0f, kTau), share};
        m_pitchWaves[i] = {kTau / (8.0f + 2.2f * k + rng.range(-0.2f, 0.2f)), rng.range(0.0f, kTau), share};
        rollSum += share * share;
        pitchSum += share * share;
    }
    for (Wave& w : m_rollWaves) w.share /= std::sqrt(rollSum);
    for (Wave& w : m_pitchWaves) w.share /= std::sqrt(pitchSum);
}

glm::vec3 Ship::gravityFor(float roll, float pitch)
{
    return kG * glm::vec3(std::sin(roll) * std::cos(pitch), -std::cos(roll) * std::cos(pitch), -std::sin(pitch));
}
glm::vec3 Ship::gravity() const { return gravityFor(m_roll, m_pitch); }

void Ship::step(float dt)
{
    m_time += dt;
    m_sea += (m_seaTarget - m_sea) * std::min(1.0f, dt / 45.0f);
    m_ballast = std::clamp(m_ballast + m_pump * dt / kPumpSeconds, -1.0f, 1.0f);

    float slope = 0.0f, bow = 0.0f, lift = 0.0f;
    for (const Wave& w : m_rollWaves) slope += w.share * std::sin(w.omega * m_time + w.phase);
    for (const Wave& w : m_pitchWaves) {
        bow += w.share * std::sin(w.omega * m_time + w.phase);
        lift += w.share * std::cos(w.omega * m_time + w.phase + 0.6f);
    }
    // Effective wave slope: about 0.5 degree per metre once the hull has
    // averaged the wave over her beam. Resonance does the rest.
    const float drive = radians(0.5f) * m_sea * slope;
    const float w0 = kTau / kPeriod;
    m_rate += (w0 * w0 * (list() + drive - m_roll) - 2.0f * kDamping * w0 * m_rate) * dt;
    m_roll += m_rate * dt;
    m_pitch = radians(0.16f) * m_sea * bow;
    m_heave = 0.12f * m_sea * lift;
    m_mean += (m_roll - m_mean) * std::min(1.0f, dt / 6.0f);
}

} // namespace deck
