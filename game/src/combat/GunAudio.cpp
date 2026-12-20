#include "GunAudio.h"

#include "Ballistics.h"
#include "Firearm.h"
#include "GunRoster.h"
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

Sound slotShot(WeaponId id)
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
    switch (s) {
    case Sound::PistolShot: case Sound::SmgShot: case Sound::RifleShot: case Sound::ShotgunShot: case Sound::RocketLaunch:
    case Sound::Pistol45Shot: case Sound::MagnumShot: case Sound::Magnum50Shot: case Sound::RimfireShot: case Sound::AkShot:
    case Sound::Rifle308Shot: case Sound::Lever3030Shot: case Sound::BmgShot: case Sound::SuppressedPistol:
    case Sound::SuppressedRifle:
        return true;
    default: return false;
    }
}

// Rings off the street like a rifle (the big tail) rather than a pistol.
bool isHeavy(Sound s)
{
    switch (s) {
    case Sound::ShotgunShot: case Sound::RifleShot: case Sound::RocketLaunch: case Sound::Magnum50Shot: case Sound::AkShot:
    case Sound::Rifle308Shot: case Sound::Lever3030Shot: case Sound::BmgShot:
        return true;
    default: return false;
    }
}

GunModel modelOf(const ShotEvent& s)
{
    return s.model == GunModel::None ? defaultModel(s.weapon) : s.model;
}

constexpr float kSoundSpeed = 343.0f;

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
    case Sound::Pistol45Shot: return "guns/pistol45";
    case Sound::MagnumShot: return "guns/magnum";
    case Sound::Magnum50Shot: return "guns/magnum50";
    case Sound::RimfireShot: return "guns/rimfire";
    case Sound::AkShot: return "guns/ak";
    case Sound::Rifle308Shot: return "guns/rifle308";
    case Sound::Lever3030Shot: return "guns/lever3030";
    case Sound::BmgShot: return "guns/bmg";
    case Sound::SuppressedPistol: return "guns/suppressed_pistol";
    case Sound::SuppressedRifle: return "guns/suppressed_rifle";
    case Sound::Taser: return "guns/taser";
    case Sound::Crack: return "guns/crack";
    case Sound::Whiz: return "guns/whiz";
    case Sound::Lever: return "guns/lever";
    case Sound::Bolt: return "guns/bolt";
    case Sound::Cylinder: return "guns/cylinder";
    case Sound::BreakOpen: return "guns/break_open";
    case Sound::Count: break;
    }
    return "";
}

Sound GunAudio::shotSound(const ShotEvent& shot)
{
    const GunModel m = modelOf(shot);
    if (m == GunModel::Tazzer)
        return Sound::Taser;
    if (shot.suppressed) {
        // A can takes the blast out; a rifle round still cracks on its way (nearMiss),
        // and its report is the bigger thump of the suppressed rifle.
        const WeaponId slot = gunSpec(m).slot;
        return slot == WeaponId::Rifle || slot == WeaponId::HuntingRifle ? Sound::SuppressedRifle : Sound::SuppressedPistol;
    }
    switch (m) {
    case GunModel::ColdM1911:
    case GunModel::MacNCheese:
    case GunModel::Typewriter: return Sound::Pistol45Shot;
    case GunModel::SixPack: return Sound::MagnumShot;
    case GunModel::DessertEagle: return Sound::Magnum50Shot;
    case GunModel::Plinker:
    case GunModel::TenTwentyTwo: return Sound::RimfireShot;
    case GunModel::UziDoesIt:
    case GunModel::MpFive: return Sound::SmgShot;
    case GunModel::Kalashnicough: return Sound::AkShot;
    case GunModel::M4Ever:
    case GunModel::RanchHand:
    case GunModel::SawTooth: return Sound::RifleShot;
    case GunModel::ScarredH:
    case GunModel::Wimpchester:
    case GunModel::SevenHundredTac: return Sound::Rifle308Shot;
    case GunModel::MarlinBrando: return Sound::Lever3030Shot;
    case GunModel::HairClip: return Sound::BmgShot;
    case GunModel::Mossbird:
    case GunModel::BellyNelli:
    case GunModel::CoachGun:
    case GunModel::BeanBag: return Sound::ShotgunShot;
    case GunModel::Glockenspiel:
    case GunModel::MutualPeace:
    case GunModel::PocketRocket: return Sound::PistolShot;
    case GunModel::Tazzer: return Sound::Taser;
    case GunModel::None:
    case GunModel::Count: break;
    }
    return slotShot(shot.weapon);
}

float GunAudio::shotGain(const ShotEvent& shot)
{
    const GunModel m = modelOf(shot);
    if (m == GunModel::Tazzer)
        return 0.5f;
    if (shot.suppressed)
        return shot.ammo == AmmoKind::Subsonic ? 0.45f : 0.6f;
    switch (shotSound(shot)) {
    case Sound::RimfireShot: return 0.5f;
    case Sound::BmgShot:
    case Sound::Magnum50Shot:
    case Sound::ShotgunShot:
    case Sound::Rifle308Shot: return 1.0f;
    case Sound::MagnumShot:
    case Sound::AkShot:
    case Sound::Lever3030Shot: return 0.95f;
    case Sound::RifleShot: return shot.weapon == WeaponId::HuntingRifle ? 1.0f : 0.85f;
    default: return m == GunModel::PocketRocket ? 0.75f : 0.85f;
    }
}

Sound GunAudio::actionSound(GunModel model, WeaponId slot)
{
    const GunModel m = model == GunModel::None ? defaultModel(slot) : model;
    switch (actionOf(m)) {
    case ActionKind::Pump: return Sound::Pump;
    case ActionKind::Bolt: return Sound::Bolt;
    case ActionKind::Lever: return Sound::Lever;
    case ActionKind::Revolver: return Sound::Cylinder;
    case ActionKind::Break: return Sound::BreakOpen;
    default: return slot == WeaponId::Shotgun && m == GunModel::None ? Sound::Pump : Sound::SlideRack;
    }
}

NearMiss nearMiss(const ShotEvent& shot, const glm::vec3& listener)
{
    NearMiss n;
    if (shot.swing || shot.dry || shot.actionOnly || shot.squib || !isCartridgeGun(shot.weapon))
        return n;
    const GunModel m = modelOf(shot);
    if (m == GunModel::Tazzer)
        return n;
    const glm::vec3 path = shot.end - shot.muzzle;
    const float len = glm::length(path);
    const glm::vec3 toEar = listener - shot.muzzle;
    const float fromGun = glm::length(toEar);
    n.bangS = fromGun / kSoundSpeed;
    if (len < 1e-3f || fromGun < 4.0f) // your own shot (or right beside you): the bang drowns it
        return n;
    const glm::vec3 dir = path / len;
    const float along = glm::dot(toEar, dir);
    if (along < 2.0f || along > len + 2.0f) // not on its way past you, or it hit something first
        return n;
    const float miss = glm::length(toEar - dir * along);
    if (miss > 12.0f)
        return n;
    const RoundSpec round = roundFor(m, shot.ammo);
    const FlightSample there = flightAt(round, along);
    n.speed = there.speed;
    n.missM = miss;
    const float c = kSoundSpeed;
    if (there.speed > c * 1.03f) {
        // The bow wave is a cone (Mach angle asin(c/v)); the part of it that sweeps
        // over you left the bullet upstream of the closest point, by miss·c/√(v²−c²).
        const float back = miss * c / std::sqrt(there.speed * there.speed - c * c);
        const float s = std::max(0.0f, along - back);
        n.kind = NearMiss::Kind::Crack;
        n.point = shot.muzzle + dir * s;
        n.flightS = flightAt(round, s).time;
        n.crackS = n.flightS + glm::length(listener - n.point) / c;
        return n;
    }
    if (miss > 2.5f) // a subsonic round is only heard close, as a whiz
        return n;
    n.kind = NearMiss::Kind::Whiz;
    n.point = shot.muzzle + dir * along;
    n.flightS = there.time;
    n.crackS = n.flightS + miss / c;
    return n;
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
        const bool heavy = isHeavy(sound);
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
    int casings = 0, nearMisses = 0;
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
                play(actionSound(s.model, s.weapon), s.muzzle, 0.5f);
            continue;
        }
        if (s.dry) {
            play(Sound::DryClick, s.muzzle, 0.5f);
            continue;
        }
        if (s.squib) {
            // A weak pop: a primer and a pinch of powder, nothing like a shot.
            play(Sound::DryClick, s.muzzle, 0.8f);
            play(shotSound(s), s.muzzle, 0.06f, 0.01f);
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
        const GunModel model = modelOf(s);
        const ActionKind action = actionOf(model);
        play(shotSound(s), s.muzzle, shotGain(s));
        if (model == GunModel::Tazzer)
            continue; // the barbs fly on wires: no bullet, no brass, the crackle is the shot
        // A round going past you: the crack first (from upstream, where its bow wave
        // left it), the shot itself after; a slow one only whizzes by.
        const NearMiss miss = nearMiss(s, listener);
        if (miss.kind != NearMiss::Kind::None && nearMisses++ < 3) {
            const float close = 1.0f - std::min(1.0f, miss.missM / (miss.kind == NearMiss::Kind::Crack ? 12.0f : 2.5f));
            const float heavy = std::min(1.0f, roundFor(model, s.ammo).diameterM / 0.0078f); // a .50 snaps harder than a .22
            if (miss.kind == NearMiss::Kind::Crack)
                play(Sound::Crack, miss.point, (0.35f + 0.65f * close) * (0.55f + 0.45f * heavy), miss.flightS);
            else
                play(Sound::Whiz, miss.point, 0.25f + 0.45f * close, miss.flightS);
        }
        if (s.cycled) { // the pump racked, the bolt or lever worked, a beat after the shot
            const float beat = action == ActionKind::Bolt ? 0.55f : action == ActionKind::Lever ? 0.42f : 0.38f;
            play(actionSound(s.model, s.weapon), s.muzzle, 0.5f, beat);
        }
        // Brass on the pavement a moment later (revolvers and doubles keep theirs till the reload).
        if (casings < 2 && !s.fromCar && action != ActionKind::Revolver && action != ActionKind::Break) {
            ++casings;
            const bool hull = s.weapon == WeaponId::Shotgun;
            const float lag = action == ActionKind::Bolt || action == ActionKind::Lever || action == ActionKind::Pump ? 0.45f : 0.0f;
            play(hull ? Sound::ShellCasing : Sound::Casing, s.muzzle - glm::vec3(0, 1.2f, 0), 0.5f, (hull ? 0.75f : 0.35f) + lag);
        }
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
            const GunModel model = combat.fitted(w);
            const ActionKind action = actionOf(model == GunModel::None ? defaultModel(w) : model);
            if (st != m_lastStage) {
                const bool tap = kind == ReloadKind::TapRack;
                if (action == ActionKind::Revolver || action == ActionKind::Break) {
                    // Swing the cylinder out (or break the gun open), dump the empties,
                    // the speedloader or two shells in, and snap it shut.
                    const Sound open = action == ActionKind::Revolver ? Sound::Cylinder : Sound::BreakOpen;
                    if (st == ReloadStage::Drop && !tap) {
                        play(open, hands, 0.5f);
                        const int empties = action == ActionKind::Revolver ? 3 : 1;
                        for (int i = 0; i < empties; ++i)
                            play(action == ActionKind::Revolver ? Sound::Casing : Sound::ShellCasing, hands - glm::vec3(0, 1.2f, 0),
                                 0.4f, 0.3f + 0.07f * float(i));
                    }
                    if (st == ReloadStage::Seat && !tap) play(action == ActionKind::Revolver ? Sound::MagIn : Sound::ShellIn, hands, 0.4f);
                    if (st == ReloadStage::Release || (st == ReloadStage::Seat && tap)) play(open, hands, 0.55f);
                } else {
                    if (st == ReloadStage::Drop) play(Sound::MagOut, hands, 0.45f);
                    if (st == ReloadStage::Seat) play(Sound::MagIn, hands, tap ? 0.3f : 0.55f);
                    if (st == ReloadStage::Grab && kind == ReloadKind::ClearJam) play(actionSound(model, w), hands, 0.5f);
                    if (st == ReloadStage::Release && action != ActionKind::Single) play(actionSound(model, w), hands, 0.5f);
                }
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
    // Gunplay G6: each calibre family, then the suppressed reports and the stun gun.
    for (Sound s : {Sound::RimfireShot, Sound::Pistol45Shot, Sound::MagnumShot, Sound::Magnum50Shot, Sound::AkShot,
                    Sound::Rifle308Shot, Sound::Lever3030Shot, Sound::BmgShot, Sound::SuppressedPistol, Sound::SuppressedRifle,
                    Sound::Taser}) {
        put(s, 0, t, 0.6f);
        put(s, 1, t + 0.7f, 0.6f);
        t += isHeavy(s) ? 2.6f : 1.8f;
    }
    // The hand-worked actions: lever, bolt, a cylinder swung out and shut, a double broken open.
    for (Sound s : {Sound::Lever, Sound::Bolt, Sound::Cylinder, Sound::BreakOpen}) {
        put(s, 0, t, 0.6f);
        put(s, 1, t + 0.9f, 0.6f);
        t += 2.0f;
    }
    // A rifle fired past you from 300 m: the crack at once, the shot almost a second later.
    put(Sound::Crack, 0, t, 0.7f);
    put(Sound::Rifle308Shot, 0, t + 300.0f / 343.0f - 0.35f, 0.25f);
    t += 3.0f;
    put(Sound::Whiz, 0, t, 0.6f);
    put(Sound::Pistol45Shot, 1, t + 0.12f, 0.3f);
    t += 2.0f;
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
