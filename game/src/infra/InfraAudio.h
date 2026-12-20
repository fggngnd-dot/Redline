#pragma once
// What the bascule bridges sound like, all from real recordings (assets/sounds/CREDITS.md):
//   * the warning bell while the gates are down (a real bridge-opening bell, and a
//     real crossing bell for the far end)
//   * the leaves' machinery: a real 22-ton overhead crane's drive, retuned with the leaves' speed
//   * the locks and the leaves seating: the same crane's heavy stops
//   * horn signals (33 CFR 117.15): a real ship's horn, one prolonged and one short
//     for "please open" and its answer, five short for "can't open now"
// Fed by BridgeSystem::takeEvents() and each bridge's state.

#include "infra/Bridges.h"

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <map>
#include <memory>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::infra {

class InfraAudio {
public:
    explicit InfraAudio(redline::audio::AudioDevice& device);
    ~InfraAudio();

    // Once a frame. `events`: what the bridges did this frame. `listener` is the camera.
    void update(const BridgeSystem& bridges, const std::vector<BridgeEvent>& events, const glm::vec3& listener,
                const glm::vec3& right, bool paused);
    // The player's own boat horn (H at the helm): one prolonged and one short.
    void playerHorn(const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right);

    // For the checks.
    int hornsPlayed() const { return m_horns; }
    int bellsRinging() const;
    int clanksPlayed() const { return m_clanks; }

    static constexpr float kHearRange = 700.0f;

private:
    struct Slot {
        std::shared_ptr<redline::audio::LoopVoice> bell, motor;
        bool seen = false;
    };
    void horn(const glm::vec3& at, float pitch, bool prolonged, float delay, const glm::vec3& listener, const glm::vec3& right);
    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float ref,
                 const glm::vec3& listener, const glm::vec3& right, float pitch = 1.0f, float delay = 0.0f, float length = -1.0f);
    void dropSlot(Slot& s);

    redline::audio::AudioDevice& m_device;
    std::map<int, Slot> m_slots;
    std::vector<redline::audio::ClipPtr> m_hornLong, m_hornShort, m_clank;
    uint32_t m_seed = 0xb41d6eu;
    int m_horns = 0, m_clanks = 0;
    float m_refuseDelay = 0.0f;
};

} // namespace sandbox::infra
