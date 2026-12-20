#pragma once
// The sound of a crowd (crowds C1), all real recordings (assets/sounds/crowd/,
// credits in assets/sounds/CREDITS.md):
//
//   * a bed per venue: the murmur of a ballpark or a football stadium, as
//     loud as it is full, swelling with how excited the crowd is, dulled
//     through the walls outside and fading over a few hundred metres;
//   * the crowd's answers to the game (CrowdSystem::takeMoments): a cheer for
//     a single, a roar for a home run, a groan, a chorus of boos, applause;
//   * the ballpark organ between innings, the seventh-inning stretch sung by
//     a real ballpark crowd ("Take Me Out to the Ball Game", 1908, public
//     domain), and the beer vendor calling up the aisles.
//
// At night (crowds C2) the bars: the room's talk and glasses heard through
// the walls and the door as you pass (a busy bar, a pub, a jazz lounge
// before the set), muffled outside, opening up by the door. The music
// comes from the radio (GameRadio's venue emitters), not from here.

#include "crowds/Crowds.h"

#include <glm/vec3.hpp>
#include <memory>
#include <redline/SoundBank.h>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::crowds {

class CrowdAudio {
public:
    explicit CrowdAudio(redline::audio::AudioDevice& device);
    // Once a frame (after CrowdSystem::step). `moments`: what the crowds did since last frame.
    void update(const CrowdSystem& crowds, const std::vector<CrowdMoment>& moments, const glm::vec3& listener,
                const glm::vec3& right, float dt);

private:
    using ClipPtr = redline::audio::ClipPtr;
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<redline::audio::LoopVoice> m_ballparkBed, m_stadiumBed, m_booLoop;
    std::shared_ptr<redline::audio::LoopVoice> m_barBed, m_pubBed, m_loungeBed;
    std::vector<ClipPtr> m_cheer, m_roar, m_groan, m_boo, m_clap, m_organ, m_stretch, m_vendor;
    uint32_t m_seed = 0xC40Du;
    float m_vendorWait = 20.0f;
    float m_booLevel = 0.0f;
    void play(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
              const glm::vec3& right, float cutoff);
};

} // namespace sandbox::crowds
