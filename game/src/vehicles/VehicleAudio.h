#pragma once
// The sounds of a car's switches, all real recordings (assets/sounds/vehicle,
// credited in assets/sounds/CREDITS.md): the flasher relay ticking, dash
// buttons, the starter cranking and the engine catching, windows whirring up
// and thudding home, the trunk and hood latches, the locks.
//
// VehicleControls says what happened (ControlEvent); this plays it from the
// car, louder and brighter from the driver's seat than from outside, where
// the cabin and the glass take the top off.

#include "vehicles/VehicleControls.h"

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::vehicles {

class VehicleAudio {
public:
    explicit VehicleAudio(redline::audio::AudioDevice& device);
    ~VehicleAudio();
    VehicleAudio(const VehicleAudio&) = delete;
    VehicleAudio& operator=(const VehicleAudio&) = delete;

    // Once per frame with the events of the car `at` and its switches (nullptr:
    // no car near); `inside`: the listener sits in it. The loops (window
    // motors, the roof, the starter) follow what its motors are doing.
    void update(const std::vector<ControlEvent>& events, const VehicleControls* controls, const glm::vec3& at, bool inside,
                const glm::vec3& listener, const glm::vec3& listenerRight, bool paused, float dt);
    // How many one-shots were started (for the checks).
    int played() const { return m_played; }
    bool windowMotorOn() const { return m_motors > 0; }
    bool crankOn() const { return m_cranking; }

    // The level and brightness of a sound from the car (pure, for the checks).
    struct Heard {
        float gain = 1.0f, cutoff = 20000.0f, pan = 0.0f;
    };
    static Heard heard(const glm::vec3& at, bool inside, const glm::vec3& listener, const glm::vec3& listenerRight);

private:
    void play(const std::vector<redline::audio::ClipPtr>& takes, float gain, float pitchJitter = 0.03f);

    redline::audio::AudioDevice& m_device;
    redline::audio::SoundBank& m_bank;
    std::vector<redline::audio::ClipPtr> m_relayOn, m_relayOff, m_switch, m_hazard, m_lock, m_unlock, m_chirp,
        m_windowStop, m_trunkOpen, m_trunkClose, m_hoodOpen, m_hoodClose, m_key, m_catch, m_fail, m_off;
    std::shared_ptr<redline::audio::LoopVoice> m_windowLoop, m_crankLoop;
    int m_motors = 0; // electric motors running (windows, roof)
    bool m_cranking = false;
    float m_windowGain = 0.0f, m_crankGain = 0.0f;
    Heard m_heard;
    uint32_t m_seed = 7;
    int m_played = 0;
};

} // namespace sandbox::vehicles
