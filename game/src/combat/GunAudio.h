#pragma once
// Gun and fight sounds, all real recordings (see assets/sounds/CREDITS.md):
// pistols, rifles and shotguns fired at ranges and in fields, with the
// woods and streets throwing the report back as a tail; real magazine,
// slide and pump handling, dry clicks, ricochets, bullets into concrete,
// metal, glass and tyres, brass on pavement, punches, bats and knives.
//
// Each sound has a few takes; every play picks one and nudges its pitch,
// so no two shots are quite the same. Distance makes them quieter, duller
// and later (sound travels 343 m/s), and they pan left/right.

#include "Combat.h"

#include <glm/vec3.hpp>

#include <redline/SoundBank.h>

#include <array>
#include <functional>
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

    // Where a shot is fired decides how it rings: the recording of the space's
    // reflections ("guns/tail_street", "guns/tail_room"...), or nullptr out in
    // the open (then far-off gunfire rolls back off the hills). Set by the game.
    std::function<const char*(const glm::vec3&)> tailAt;

    // Once per frame, with what the combat system did since the last frame.
    void update(const std::vector<ShotEvent>& shots, const std::vector<ImpactEvent>& impacts, const Combat& combat,
                const glm::vec3& listener, const glm::vec3& listenerRight, float dt);

    enum class Sound {
        PistolShot, SmgShot, RifleShot, ShotgunShot, DryClick, MagOut, MagIn, SlideRack, ShellIn, Holster,
        Ricochet, ImpactHard, ImpactMetal, ImpactGlass, TyrePop, ImpactFlesh, Whoosh, BigWhoosh, Punch, BatHit,
        KnifeHit, Casing, ShellCasing, Pump, RocketLaunch, PinPull, Spoon, GrenadeBounce, Detonator, StickySlap,
        // Gunplay G6: each calibre family its own recordings, the suppressed reports, a round going past.
        Pistol45Shot, MagnumShot, Magnum50Shot, RimfireShot, AkShot, Rifle308Shot, Lever3030Shot, BmgShot,
        SuppressedPistol, SuppressedRifle, Taser, Crack, Whiz, Lever, Bolt, Cylinder, BreakOpen, Count
    };
    // The recordings' name in assets/sounds ("guns/pistol" -> guns/pistol_1.flac, _2...).
    static const char* recording(Sound sound);

    // The report a gun makes (its calibre family's recordings; through a
    // suppressor the muffled one; subsonic loads through a can, quieter still).
    static Sound shotSound(const ShotEvent& shot);
    // How loud it is next to the shooter, 0..1 (a .22 pops, a .50 slams).
    static float shotGain(const ShotEvent& shot);
    // What working the action by hand sounds like (pump, bolt, lever; else the slide).
    static Sound actionSound(GunModel model, WeaponId slot);

private:
    void play(Sound sound, const glm::vec3& at, float gain, float delay = 0.0f);

    redline::audio::AudioDevice& m_device;
    std::array<std::vector<redline::audio::ClipPtr>, size_t(Sound::Count)> m_bank{};
    std::vector<redline::audio::ClipPtr> m_tails;
    glm::vec3 m_listener{0.0f}, m_right{1.0f, 0.0f, 0.0f};
    uint32_t m_counter = 0;
    float m_lastReload = -1.0f;
    ReloadStage m_lastStage = ReloadStage::Start;
    WeaponId m_lastWeapon = WeaponId::Fists;
    struct Pending {
        Sound sound;
        glm::vec3 at;
        float gain, delay;
    };
    std::vector<Pending> m_later;
};

// A round going past you (gunplay G6). Faster than sound, it cracks: a sharp
// snap from the point it passed you, heard *before* the shot itself, which
// comes later at 343 m/s (so the gap tells you how far off the shooter is).
// Slower than sound (pistols, a .22, subsonic loads), it only whizzes, and only close.
struct NearMiss {
    enum class Kind : uint8_t { None, Crack, Whiz } kind = Kind::None;
    glm::vec3 point{0.0f};  // where it passed closest
    float missM = 0.0f;     // how close (m)
    float flightS = 0.0f;   // muzzle to there (s): when it got there after the shot
    float speed = 0.0f;     // its speed there (m/s)
    float bangS = 0.0f;     // when the report reaches you after the shot (s)
    float crackS = 0.0f;    // when the crack (or whiz) reaches you after the shot (s)
};
NearMiss nearMiss(const ShotEvent& shot, const glm::vec3& listener);

// Writes every gun firing a few times, reloads and impacts into a WAV file.
bool renderGunAudioDemo(const std::string& path);

} // namespace sandbox::combat
