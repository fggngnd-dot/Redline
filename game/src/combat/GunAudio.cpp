#include "GunAudio.h"

#include "acoustics/SceneAcoustics.h"

#include <redline/Audio.h>
#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::combat {

using redline::audio::Voice;
using Sound = GunAudio::Sound;

namespace {

Sound shotSound(WeaponId id)
{
    switch (id) {
    case WeaponId::Smg: return Sound::SmgShot;
    case WeaponId::Rifle:
    case WeaponId::HuntingRifle: return Sound::RifleShot;
    case WeaponId::Shotgun: return Sound::ShotgunShot;
    default: return Sound::PistolShot;
    }
}

bool isShot(Sound s)
{
    return s == Sound::PistolShot || s == Sound::SmgShot || s == Sound::RifleShot || s == Sound::ShotgunShot || s == Sound::RocketLaunch;
}

} // namespace

const char* GunAudio::recording(Sound sound)
{
    switch (sound) {
    case Sound::PistolShot: return "guns/pistol";
    case Sound::SmgShot: return "guns/smg";
    case Sound::RifleShot: return "guns/rifle";
    case Sound::ShotgunShot: return "guns/shotgun";
    case Sound::DryClick: return "guns/dry_click";
    case Sound::MagOut: return "guns/mag_out";
    case Sound::MagIn: return "guns/mag_in";
    case Sound::SlideRack: return "guns/slide_rack";
    case Sound::ShellIn: return "guns/shell_in";
    case Sound::Holster: return "guns/holster";
    case Sound::Ricochet: return "guns/ricochet";
    case Sound::ImpactHard: return "guns/impact_hard";
    case Sound::ImpactMetal: return "guns/impact_metal";
    case Sound::ImpactGlass: return "guns/impact_glass";
    case Sound::TyrePop: return "guns/tyre_pop";
    case Sound::ImpactFlesh: return "guns/impact_flesh";
    case Sound::Whoosh: return "fight/whoosh";
    case Sound::BigWhoosh: return "fight/big_whoosh";
    case Sound::Punch: return "fight/punch";
    case Sound::BatHit: return "fight/bat_hit";
    case Sound::KnifeHit: return "fight/knife";
    case Sound::Casing: return "guns/casing";
    case Sound::ShellCasing: return "guns/shell_casing";
    case Sound::Pump: return "guns/pump";
    case Sound::RocketLaunch: return "guns/rocket_launch";
    case Sound::PinPull: return "guns/pin_pull";
    case Sound::Spoon: return "guns/spoon";
    case Sound::GrenadeBounce: return "guns/grenade_bounce";
    case Sound::Detonator: return "guns/detonator";
    case Sound::StickySlap: return "guns/sticky_slap";
    case Sound::Count: break;
    }
    return "";
}

GunAudio::GunAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    auto& bank = redline::audio::SoundBank::shared();
    for (int s = 0; s < int(Sound::Count); ++s)
        m_bank[size_t(s)] = bank.takes(recording(Sound(s)));
    m_tails = bank.takes("guns/distant");
}

GunAudio::~GunAudio() = default;

void GunAudio::play(Sound sound, const glm::vec3& at, float gain, float delay)
{
    if (!m_device.running())
        return;
    const auto& takes = m_bank[size_t(sound)];
    if (takes.empty())
        return;
    const glm::vec3 d = at - m_listener;
    const float dist = glm::length(d);
    const uint32_t r = ++m_counter * 2654435761u;
    // Direction in your head, the air, walls in the way and the arrival delay
    // (sound takes ~3 s to cross a kilometre): SceneAcoustics.h.
    redline::audio::OneShotVoice::Params p = placedOneShot(at, m_listener, m_right, gain / (1.0f + dist / 10.0f),
                                                           0.96f + 0.08f * float(r >> 24) / 255.0f, 18000.0f / (1.0f + dist / 70.0f));
    p.delay += delay;
    if (p.gain < 0.002f)
        return;
    const float blocked = std::min(1.0f, p.gain * (1.0f + dist / 10.0f) / std::max(gain, 1e-4f)); // 1 = clear line
    m_device.add(std::make_shared<redline::audio::OneShotVoice>(takes[(r >> 8) % takes.size()], p));
    // A gunshot's report comes back off the buildings and trees: the
    // reflections of the space it was fired in (real impulse responses: a
    // street of five-storey blocks, an alley, a room, a stairwell), and out
    // in the open a real recording of far gunfire, low and late.
    if (isShot(sound)) {
        const bool heavy = sound == Sound::ShotgunShot || sound == Sound::RifleShot || sound == Sound::RocketLaunch;
        const char* space = tailAt ? tailAt(at) : nullptr;
        if (space) {
            const auto ring = redline::audio::SoundBank::shared().takes(space);
            if (!ring.empty()) {
                redline::audio::OneShotVoice::Params t = p;
                // The space's ring fills the streets around it and comes round corners: walls take less off it.
                t.gain = gain * (heavy ? 0.75f : 0.6f) / (1.0f + dist / 40.0f) * (0.45f + 0.55f * blocked);
                t.cutoffHz = std::min(p.cutoffHz * 1.6f, 12000.0f / (1.0f + dist / 150.0f));
                t.delay = p.delay + 0.004f;
                t.pan = p.pan * 0.5f;
                t.spread = 0.6f;
            t.send = 0.0f; // the room's reflections come from all round
                t.send = 0.0f;   // already the space's ring: don't ring it twice
                t.pitch = heavy ? 0.9f : 1.0f;
                m_device.add(std::make_shared<redline::audio::OneShotVoice>(ring[(r >> 6) % ring.size()], t));
            }
        }
        if (!m_tails.empty()) {
            redline::audio::OneShotVoice::Params t = p;
            t.gain = gain * (heavy ? 0.32f : 0.22f) / (1.0f + dist / 120.0f) * (space ? 0.45f : 1.0f) * (0.6f + 0.4f * blocked);
            t.cutoffHz = 5000.0f / (1.0f + dist / 200.0f);
            t.spread = 0.6f;
            t.delay = p.delay + 0.045f;
            t.pan = p.pan * 0.3f;
            m_device.add(std::make_shared<redline::audio::OneShotVoice>(m_tails[(r >> 4) % m_tails.size()], t));
        }
    }
}

void GunAudio::update(const std::vector<ShotEvent>& shots, const std::vector<ImpactEvent>& impacts, const Combat& combat,
                      const glm::vec3& listener, const glm::vec3& listenerRight, float dt)
{
    (void)dt;
    m_listener = listener;
    m_right = listenerRight;
    int casings = 0;
    for (const ShotEvent& s : shots) {
        if (s.swing && isThrown(s.weapon)) {
            // The pin out, the arm over, and the spoon flying off as it leaves the hand.
            play(Sound::PinPull, s.muzzle, 0.55f);
            play(Sound::Whoosh, s.muzzle, 0.4f, 0.35f);
            if (s.weapon == WeaponId::Grenade)
                play(Sound::Spoon, s.muzzle, 0.5f, 0.5f);
            continue;
        }
        if (s.swing) {
            play(s.weapon == WeaponId::Bat ? Sound::BigWhoosh : Sound::Whoosh, s.muzzle, 0.6f);
            continue;
        }
        if (s.actionOnly) {
            if (s.cycled)
                play(s.weapon == WeaponId::Shotgun ? Sound::Pump : Sound::SlideRack, s.muzzle, 0.5f);
            continue;
        }
        if (s.dry) {
            play(Sound::DryClick, s.muzzle, 0.5f);
            continue;
        }
        if (s.squib) {
            // A weak pop: a primer and a pinch of powder, nothing like a shot.
            play(Sound::DryClick, s.muzzle, 0.8f);
            play(shotSound(s.weapon), s.muzzle, 0.06f, 0.01f);
            continue;
        }
        if (s.weapon == WeaponId::Rocket) {
            play(Sound::RocketLaunch, s.muzzle, 1.0f);
            continue;
        }
        if (isProjectile(s.weapon)) {
            play(Sound::Whoosh, s.muzzle, 0.3f); // the string's thrum and the arrow's hiss
            continue;
        }
        play(shotSound(s.weapon), s.muzzle, s.weapon == WeaponId::Shotgun || s.weapon == WeaponId::HuntingRifle ? 1.0f : 0.85f);
        if (s.cycled) // the pump racked or the bolt worked, a beat after the shot
            play(s.weapon == WeaponId::Shotgun ? Sound::Pump : Sound::SlideRack, s.muzzle, 0.5f, 0.38f);
        if (casings++ < 2 && !s.fromCar) // brass on the pavement a moment later
            play(s.weapon == WeaponId::Shotgun ? Sound::ShellCasing : Sound::Casing, s.muzzle - glm::vec3(0, 1.2f, 0), 0.5f,
                 s.weapon == WeaponId::Shotgun ? 0.75f : 0.35f);
    }
    for (const OrdnanceSound& o : combat.ordnanceSounds()) {
        switch (o.kind) {
        case OrdnanceSound::Kind::Bounce: play(Sound::GrenadeBounce, o.position, std::min(0.8f, 0.2f + o.strength * 0.08f)); break;
        case OrdnanceSound::Kind::Stick: play(Sound::StickySlap, o.position, 0.6f); break;
        case OrdnanceSound::Kind::Detonator: play(Sound::Detonator, listener, 0.45f); break;
        }
    }
    int ricochets = 0;
    for (const ImpactEvent& e : impacts) {
        switch (e.surface) {
        case Surface::Flesh:
            if (e.melee)
                play(e.weapon == WeaponId::Bat ? Sound::BatHit : e.weapon == WeaponId::Knife ? Sound::KnifeHit : Sound::Punch,
                     e.point, 0.9f);
            else
                play(Sound::ImpactFlesh, e.point, 0.7f);
            break;
        case Surface::CarBody: play(e.melee ? Sound::BatHit : Sound::ImpactMetal, e.point, 0.55f); break;
        case Surface::CarGlass: play(Sound::ImpactGlass, e.point, 0.75f); break;
        case Surface::Tyre: play(Sound::TyrePop, e.point, 0.9f); break;
        case Surface::Prop: play(e.melee ? Sound::Punch : Sound::ImpactHard, e.point, 0.5f); break;
        case Surface::World:
            if (e.melee) {
                play(Sound::Punch, e.point, 0.5f);
            } else {
                play(Sound::ImpactHard, e.point, 0.45f);
                // Now and then one sings off the concrete (glancing hits more often).
                const float glance = 1.0f - std::abs(glm::dot(e.normal, e.direction));
                if (ricochets < 1 && (m_counter * 2654435761u >> 28) < uint32_t(3 + glance * 9.0f)) {
                    play(Sound::Ricochet, e.point, 0.45f);
                    ++ricochets;
                }
            }
            break;
        }
    }
    // Reloads: clicks at the right moments.
    const float r = combat.reloadProgress();
    const WeaponId w = combat.current();
    const glm::vec3 hands = listener; // close to the camera
    if (w != m_lastWeapon) {
        play(Sound::Holster, hands, 0.35f);
        m_lastWeapon = w;
    }
    if (r >= 0.0f) {
        if (combat.info(w).reloadsByShell) {
            if (m_lastReload >= 0.0f && r < m_lastReload)
                play(Sound::ShellIn, hands, 0.5f);
        } else if (isCartridgeGun(w)) {
            // The manual of arms, stage by stage (Firearm.h): out, in, then the slide
            // release or the rack only when one is needed (a tactical reload keeps its round).
            const ReloadStage st = combat.reloadStage();
            const ReloadKind kind = combat.reloadKind();
            if (st != m_lastStage) {
                const bool tap = kind == ReloadKind::TapRack;
                if (st == ReloadStage::Drop) play(Sound::MagOut, hands, 0.45f);
                if (st == ReloadStage::Seat) play(Sound::MagIn, hands, tap ? 0.3f : 0.55f);
                if (st == ReloadStage::Grab && kind == ReloadKind::ClearJam) play(Sound::SlideRack, hands, 0.5f);
                if (st == ReloadStage::Release) play(Sound::SlideRack, hands, 0.5f);
            }
            m_lastStage = st;
        } else {
            auto crossed = [&](float at) { return m_lastReload < at && r >= at; };
            if (crossed(0.18f)) play(Sound::MagOut, hands, 0.45f);
            if (crossed(0.62f)) play(Sound::MagIn, hands, 0.55f);
            if (crossed(0.86f)) play(w == WeaponId::Shotgun ? Sound::Pump : Sound::SlideRack, hands, 0.5f);
        }
    }
    if (r < 0.0f)
        m_lastStage = ReloadStage::Start;
    m_lastReload = r;
}

bool renderGunAudioDemo(const std::string& path)
{
    const float sr = 48000.0f;
    auto& bank = redline::audio::SoundBank::shared();
    std::vector<float> mix;
    auto put = [&](Sound sound, int take, float at, float gain) {
        const auto takes = bank.takes(GunAudio::recording(sound));
        if (takes.empty())
            return;
        const redline::audio::Clip& c = *takes[size_t(take) % takes.size()];
        const size_t start = size_t(at * sr), n = size_t(double(c.frames()) * sr / c.rate);
        if (mix.size() < (start + n) * 2)
            mix.resize((start + n) * 2, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            float l, r;
            c.stereo(double(i) * c.rate / sr, l, r);
            mix[(start + i) * 2] += l * gain;
            mix[(start + i) * 2 + 1] += r * gain;
        }
    };
    float t = 0.2f;
    // Each gun: three shots (the SMG a burst), then its reload.
    for (int i = 0; i < 3; ++i)
        put(Sound::PistolShot, i, t + 0.5f * float(i), 0.6f);
    put(Sound::MagOut, 0, t + 2.0f, 0.5f);
    put(Sound::MagIn, 0, t + 2.6f, 0.6f);
    put(Sound::SlideRack, 0, t + 3.1f, 0.6f);
    t += 4.2f;
    for (int i = 0; i < 12; ++i)
        put(Sound::SmgShot, i, t + float(i) * 0.0667f, 0.5f);
    t += 2.6f;
    for (int i = 0; i < 6; ++i)
        put(Sound::RifleShot, i, t + float(i) * 0.25f, 0.55f);
    t += 3.0f;
    put(Sound::ShotgunShot, 0, t, 0.6f);
    put(Sound::Pump, 0, t + 0.6f, 0.6f);
    put(Sound::ShotgunShot, 1, t + 1.6f, 0.6f);
    for (int i = 0; i < 2; ++i)
        put(Sound::ShellIn, i, t + 2.8f + float(i) * 0.52f, 0.6f);
    t += 4.2f;
    put(Sound::DryClick, 0, t, 0.6f);
    t += 0.6f;
    // What bullets hit.
    for (Sound s : {Sound::ImpactHard, Sound::Ricochet, Sound::ImpactMetal, Sound::ImpactGlass, Sound::TyrePop,
                    Sound::ImpactFlesh}) {
        put(Sound::PistolShot, 1, t, 0.35f);
        put(s, 0, t + 0.06f, 0.7f);
        t += s == Sound::TyrePop ? 2.4f : s == Sound::ImpactGlass ? 1.5f : 0.9f;
    }
    // Melee.
    put(Sound::Whoosh, 0, t, 0.6f);
    put(Sound::Punch, 0, t + 0.12f, 0.7f);
    put(Sound::BigWhoosh, 0, t + 0.8f, 0.6f);
    put(Sound::BatHit, 0, t + 1.05f, 0.7f);
    mix.resize(mix.size() + size_t(sr) * 2, 0.0f);
    for (float& x : mix)
        x = std::tanh(x); // soft limit, as the game's mixer does
    return redline::audio::writeWav(path, mix, int(sr));
}

} // namespace sandbox::combat
