#pragma once
// What you hear. Every sound is a recording from Redline's library
// (assets/sounds, credited in its CREDITS.md); only which one, how loud and
// how high follows the game.
#include "Core.h"

#include <redline/Acoustics.h>
#include <redline/Audio.h>
#include <redline/SoundBank.h>

#include <map>
#include <memory>

namespace farwake {

class Sounds {
public:
    explicit Sounds(bool speakers);
    void listen(const glm::vec3& at, const glm::vec3& ahead, const glm::vec3& up, float temperature);
    // One take of a sound (name, or name_1.. picked at random), at a place.
    void play(const std::string& name, const glm::vec3& at, float gain = 1.0f, float pitch = 1.0f, float air = 1.0f);
    void flat(const std::string& name, float gain = 1.0f, float pitch = 1.0f); // in your ears: menus, your own suit
    // A sound that goes on: call every frame it should be heard; it fades when you stop.
    void loop(const std::string& name, float gain, float pitch = 1.0f, float cutoff = 20000.0f);
    void update(float dt, float volume);

private:
    const std::vector<redline::audio::ClipPtr>& takes(const std::string& name);
    std::unique_ptr<redline::audio::AudioDevice> m_device;
    redline::audio::Listener m_ears;
    std::map<std::string, std::vector<redline::audio::ClipPtr>> m_takes;
    struct Loop { std::shared_ptr<redline::audio::LoopVoice> voice; float want = 0, gain = 0; };
    std::map<std::string, Loop> m_loops;
    Rng m_rng{77};
};

} // namespace farwake
