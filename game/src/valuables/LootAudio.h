#pragma once
// What loose valuables sound like, all from real recordings (assets/sounds/loot/, cut by
// tools/sounds/build_loot_sounds.py; credits in assets/sounds/CREDITS.md): coins ringing
// on the pavement, bullion knocking down heavy and dull, chains and necklaces rattling,
// pearls and stones clicking, paper landing, a full bag thumping down, and things being
// picked up (the street dice's grab and bills recordings).

#include "valuables/LootSystem.h"

#include <redline/SoundBank.h>
#include <glm/vec3.hpp>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::valuables {

class LootAudio {
public:
    explicit LootAudio(redline::audio::AudioDevice& device);
    // Once per frame, after the loot's update.
    void update(LootSystem& loot, float dt, const glm::vec3& listener, const glm::vec3& listenerRight, bool paused, float muffle = 1.0f);
    int played() const { return m_played; }

private:
    void play(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, float cutoff,
              const glm::vec3& listener, const glm::vec3& right);

    redline::audio::AudioDevice& m_device;
    std::vector<redline::audio::ClipPtr> m_coin, m_coins, m_bar, m_ring, m_chain, m_necklace, m_bead, m_paper, m_bag;
    std::vector<redline::audio::ClipPtr> m_grab, m_bills;
    uint32_t m_seed = 0x601du;
    int m_played = 0;
    float m_clock = 0.0f;
    std::vector<std::pair<glm::vec3, float>> m_recent; // where a hit just sounded, and when (no machine-gun repeats)
};

} // namespace sandbox::valuables
