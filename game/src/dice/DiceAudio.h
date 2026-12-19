#pragma once
// What a dice game sounds like, all from real recordings (assets/sounds/dice/,
// credits in assets/sounds/CREDITS.md): dice knocking on the pavement, the
// wall and each other, rattling in a fist, scooped up, and money changing hands.

#include <redline/SoundBank.h>
#include <glm/vec3.hpp>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::dice {

class DiceAudio {
public:
    explicit DiceAudio(redline::audio::AudioDevice& device);
    // Once per frame, after the simulation.
    void update(Simulation& sim, const glm::vec3& listener, const glm::vec3& listenerRight, bool paused);
    int played() const { return m_played; } // since the start (for the checks)

private:
    void play(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, float cutoff,
              const glm::vec3& listener, const glm::vec3& right);

    redline::audio::AudioDevice& m_device;
    std::vector<redline::audio::ClipPtr> m_clack, m_shake, m_grab, m_bills;
    uint32_t m_seed = 0xd1ce;
    int m_played = 0;
};

} // namespace sandbox::dice
