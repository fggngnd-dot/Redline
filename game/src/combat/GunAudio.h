#pragma once
// Gun and fight sounds, synthesised (no recordings), like the cars: each
// shot is a sharp supersonic crack, the muzzle blast and a low thump,
// the action cycling, and the street throwing echoes back. Plus empty
// clicks, reloads, ricochets, glass, tyres going, punches and swings.
//
// Every sound is worked out once at start-up (a few variations of each)
// and played back with distance (quieter, duller) and left/right panning.

#include "Combat.h"

#include <glm/vec3.hpp>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::combat {

class GunAudio {
public:
    explicit GunAudio(redline::audio::AudioDevice& device);
    ~GunAudio();

    // Once per frame, with what the combat system did since the last frame.
    void update(const std::vector<ShotEvent>& shots, const std::vector<ImpactEvent>& impacts, const Combat& combat,
                const glm::vec3& listener, const glm::vec3& listenerRight, float dt);

    enum class Sound {
        PistolShot, SmgShot, RifleShot, ShotgunShot, DryClick, MagOut, MagIn, SlideRack, ShellIn, Holster,
        Ricochet, ImpactHard, ImpactMetal, ImpactGlass, TyrePop, ImpactFlesh, Whoosh, BigWhoosh, Punch, BatHit,
        KnifeHit, Casing, ShellCasing, Count
    };
    static constexpr int kVariations = 4;
    // The sound itself (mono samples at `sampleRate`), for the demo and tests.
    static std::vector<float> bake(Sound sound, int variation, float sampleRate);

private:
    void play(Sound sound, const glm::vec3& at, float gain, float delay = 0.0f);

    redline::audio::AudioDevice& m_device;
    std::array<std::array<std::shared_ptr<const std::vector<float>>, kVariations>, size_t(Sound::Count)> m_bank{};
    glm::vec3 m_listener{0.0f}, m_right{1.0f, 0.0f, 0.0f};
    uint32_t m_counter = 0;
    float m_lastReload = -1.0f;
    WeaponId m_lastWeapon = WeaponId::Fists;
    struct Pending {
        Sound sound;
        glm::vec3 at;
        float gain, delay;
    };
    std::vector<Pending> m_later;
};

// Writes every gun firing a few times, reloads and impacts into a WAV file.
bool renderGunAudioDemo(const std::string& path);

} // namespace sandbox::combat
