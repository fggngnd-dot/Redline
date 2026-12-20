#pragma once
// What a game of bar pool sounds like, all real recordings of real tables
// (assets/sounds/pool/, cut by tools/sounds/build_pool_sounds.py; credits in
// assets/sounds/CREDITS.md): the tip on the cue ball, ball on ball, a ball off
// the rail, the drop into a pocket and its run down the return, the break.

#include <redline/SoundBank.h>
#include <glm/vec3.hpp>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::activities {

class BarPool;
class BarDarts;

class PoolAudio {
public:
    explicit PoolAudio(redline::audio::AudioDevice& device);
    // Once per frame, after the game's step: plays what the table did.
    void update(BarPool& pool, const glm::vec3& listener, const glm::vec3& right, bool paused);
    void update(BarDarts& darts, const glm::vec3& listener, const glm::vec3& right, bool paused); // darts thudding in

private:
    void play(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch,
              const glm::vec3& listener, const glm::vec3& right);

    redline::audio::AudioDevice& m_device;
    std::vector<redline::audio::ClipPtr> m_click, m_cue, m_cushion, m_pocket, m_break, m_dart;
    uint32_t m_seed = 0x9b411u;
};

} // namespace sandbox::activities
