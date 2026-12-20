#include "Combat.h"

#include <string_view>

#include <cstdio>
#include <cstdlib>

#include "../CarModels.h"
#include "../Cars.h"
#include "../Player.h"

#include <redline/Log.h>

#include <Jolt/Physics/Body/BodyInterface.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::combat {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kAimTraceRange = 400.0f;

glm::quat yawRotation(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

// A random direction within `degrees` of `dir` (uniform over the cone's disc, like real dispersion).
glm::vec3 inCone(const glm::vec3& dir, float degrees, float u1, float u2)
{
    if (degrees <= 0.0f)
        return dir;
    const glm::vec3 helper = std::abs(dir.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 a = glm::normalize(glm::cross(dir, helper));
    const glm::vec3 b = glm::cross(dir, a);
    const float r = std::tan(glm::radians(degrees)) * std::sqrt(u1);
    const float t = 2.0f * kPi * u2;
    return glm::normalize(dir + a * (r * std::cos(t)) + b * (r * std::sin(t)));
}

bool isMelee(WeaponId id) { return id == WeaponId::Fists || id == WeaponId::Knife || id == WeaponId::Bat; }

// Charges (kg of TNT equivalent) by what went off: destruction/Blast.h.
float chargeOf(WeaponId id)
{
    switch (id) {
    case WeaponId::Grenade: return 0.25f; // M67: 185 g Comp B
    case WeaponId::Sticky: return 1.3f;   // two blocks of plastic explosive
    case WeaponId::Rocket: return 0.7f;   // PG-7-style HE-frag warhead
    default: return 0.0f;
    }
}

constexpr float kThrowSpeed = 17.0f;      // m/s: a good overhand throw of a 400 g grenade
constexpr float kRocketLaunch = 117.0f;   // m/s off the tube (the booster)
constexpr float kRocketTop = 290.0f;      // m/s once the sustainer has burned
constexpr float kRocketBoostAfter = 0.09f; // s: the sustainer lights ~11 m out
constexpr float kRocketBurn = 0.5f;       // s of sustainer burn
constexpr float kRocketLife = 4.4f;       // s: self-destructs around 920 m

} // namespace

Combat::Combat(PhysicsWorld& physics, const HumanoidRig& rig, CarSystem& cars, const std::vector<CarModelData>& carModels)
    : m_physics(physics), m_rig(rig), m_cars(cars), m_carModels(carModels),
      m_dummies(std::make_unique<TargetDummies>(physics, rig))
{
    m_zero.fill(-1.0f);
    m_slots[size_t(WeaponId::Fists)].owned = true;
    for (int i = 0; i < kWeaponCount; ++i) {
        m_slots[size_t(i)].model = defaultModel(WeaponId(i));
        refreshSlot(WeaponId(i));
    }
    // The sandbox hands you everything (later: shops, pick-ups and the story),
    // except the hunting rifle and the bow: those are bought at the outdoors store.
    for (int i = 1; i < kWeaponCount; ++i)
        if (WeaponId(i) != WeaponId::HuntingRifle && WeaponId(i) != WeaponId::Bow)
            give(WeaponId(i), weaponInfo(WeaponId(i)).startAmmo);
}

Combat::~Combat() = default;

void Combat::clear()
{
    m_dummies->clear();
    m_shots.clear();
    m_impacts.clear();
    m_arrows.clear();
    m_ordnance.clear();
    m_projectiles.clear();
    m_detonations.clear();
    m_noise.recent.clear();
    m_reload = -1.0f;
    m_swing = -1.0f;
    m_gun.reset();
    m_focus = m_holding = false;
    m_lockTarget = 0;
}

int Combat::magazine(WeaponId id) const
{
    const Slot& s = m_slots[size_t(id)];
    return isCartridgeGun(id) ? s.gun.inGun() : s.magazine;
}

int Combat::spare(WeaponId id) const
{
    const Slot& s = m_slots[size_t(id)];
    return isCartridgeGun(id) ? s.gun.spare() : s.spare;
}

bool Combat::setAmmo(WeaponId id, AmmoKind kind)
{
    if (!ammoFits(model(id), kind))
        return false;
    GunState& g = m_slots[size_t(id)].gun;
    if (g.ammo == kind)
        return true;
    // Unload and load back up with the new kind (the count carries over).
    const int rounds = g.inGun() + g.spare();
    g.ammo = kind;
    loadFresh(g, model(id), rounds, info(id).startAmmo * 3 + info(id).magazine);
    return true;
}

void Combat::refreshSlot(WeaponId id)
{
    Slot& s = m_slots[size_t(id)];
    if (!isCartridgeGun(id) || s.model == GunModel::None) {
        s.attachments = 0;
        s.fx = AttachmentEffect{};
        s.info = weaponInfo(id);
        s.hand = handlingOf(id);
        return;
    }
    s.attachments = validAttachments(s.model, s.attachments);
    s.fx = sandbox::combat::attachmentEffect(s.model, s.attachments);
    WeaponInfo w = weaponInfo(s.model);
    w.loudness *= s.fx.loudness;
    w.spreadAimed *= s.fx.spreadAimed;
    w.spreadHip *= s.fx.spreadHip;
    w.magazine += s.fx.extraRounds;
    s.info = w;
    GunHandling h = handlingOf(s.model);
    h.aimUpSeconds *= s.fx.aimUp;
    h.swayScale *= s.fx.sway;
    s.hand = h;
    // A longer magazine in (or out): the rounds in hand carry over.
    if (s.gun.magExtra != s.fx.extraRounds) {
        const int rounds = s.gun.inGun() + s.gun.spare();
        s.gun.magExtra = s.fx.extraRounds;
        if (s.owned)
            loadFresh(s.gun, s.model, rounds, w.startAmmo * 3 + w.magazine);
    }
}

bool Combat::attach(WeaponId id, Attachment a, bool on)
{
    if (!isCartridgeGun(id))
        return false;
    Slot& s = m_slots[size_t(id)];
    const uint16_t want = on ? uint16_t(s.attachments | bit(a)) : uint16_t(s.attachments & ~bit(a));
    if (on && !(validAttachments(s.model, want) & bit(a)))
        return false;
    s.attachments = want;
    refreshSlot(id);
    return true;
}

float Combat::scopeFov() const
{
    if (!isCartridgeGun(m_current))
        return 0.0f;
    const Slot& s = m_slots[size_t(m_current)];
    switch (s.model) {
    case GunModel::Wimpchester: return 8.0f;      // 4x hunting scope
    case GunModel::SevenHundredTac: return 4.0f;  // 10x
    case GunModel::HairClip: return 3.5f;         // 12x
    default: break;
    }
    return s.fx.zoom > 1.0f ? 62.0f / (s.fx.zoom * 1.1f) : 0.0f;
}

bool Combat::fit(GunModel m)
{
    if (m == GunModel::None)
        return false;
    const WeaponId id = gunSpec(m).slot;
    Slot& s = m_slots[size_t(id)];
    if (s.model == m)
        return true;
    const bool sameRound = std::string_view(gunSpec(s.model).round.calibre) == gunSpec(m).round.calibre;
    const int rounds = s.owned ? s.gun.inGun() + s.gun.spare() : 0;
    const bool wasOwned = s.owned;
    if (m_reload >= 0.0f && m_current == id)
        m_reload = -1.0f;
    s.model = m;
    s.gun = GunState{};
    s.owned = false;
    refreshSlot(id); // attachments that don't fit the new gun come off
    if (!ammoFits(m, s.gun.ammo))
        s.gun.ammo = AmmoKind::Standard;
    if (wasOwned || rounds > 0)
        give(id, sameRound ? rounds : info(id).startAmmo + info(id).magazine);
    m_zero[size_t(id)] = -1.0f;
    m_burstShot = 0;
    return true;
}

void Combat::give(WeaponId id, int rounds)
{
    Slot& s = m_slots[size_t(id)];
    const WeaponInfo& w = info(id);
    if (isCartridgeGun(id)) {
        const int limit = w.startAmmo * 3;
        if (!s.owned) {
            s.owned = true;
            loadFresh(s.gun, model(id), rounds, limit);
        } else {
            addRounds(s.gun, model(id), rounds, limit);
        }
        return;
    }
    if (!s.owned) {
        s.owned = true;
        const int load = std::min(w.magazine, rounds);
        s.magazine = load;
        rounds -= load;
    }
    s.spare = std::min(s.spare + std::max(rounds, 0), w.startAmmo * 3);
}

int Combat::take(WeaponId id)
{
    if (id == WeaponId::Fists)
        return 0;
    Slot& s = m_slots[size_t(id)];
    if (!s.owned)
        return 0;
    const int rounds = magazine(id) + spare(id);
    s = Slot{};
    if (m_current == id || m_pending == id) {
        m_current = m_pending = WeaponId::Fists;
        m_switch = 0.0f;
        m_reload = -1.0f;
        m_swing = -1.0f;
    }
    return rounds;
}

void Combat::strayShot(WeaponId id, const glm::vec3& muzzle, const glm::vec3& dir)
{
    const WeaponInfo& w = info(id);
    const glm::vec3 d = glm::normalize(dir);
    const Hit hit = traceBullet(muzzle, d, w.range);
    ShotEvent shot;
    shot.weapon = id;
    shot.muzzle = muzzle;
    shot.end = hit.hit ? hit.point : muzzle + d * w.range;
    shot.hit = hit.hit;
    m_shots.push_back(shot);
    // The bullet itself: a real round that flies, drops and goes through what it can (G1).
    // Nobody aimed it, so no zero.
    fireRound(id, muzzle, d, false, false);
    Gunshot g;
    g.position = muzzle;
    g.direction = d;
    g.hitPoint = shot.end;
    g.loudness = w.loudness;
    g.time = m_noise.now;
    g.weapon = w.cls;
    bump(g);
}

void Combat::dentCar(Car& car, const glm::vec3& point, const glm::vec3& normal, float depth, float radius)
{
    const glm::quat inv = glm::inverse(car.current.rotation);
    Dent d;
    d.point = inv * (point - car.current.position);
    d.direction = -(inv * normal);
    d.depth = depth;
    d.radius = radius;
    if (car.dents.size() < 48)
        car.dents.push_back(d);
    ++car.damageVersion;
    car.damage = std::min(1.0f, car.damage + depth * 0.8f);
}

void Combat::select(WeaponId id)
{
    if (!owned(id) || (id == m_current && m_switch <= 0.0f))
        return;
    m_pending = id;
    m_switch = 0.32f;
    m_reload = -1.0f;
    m_swing = -1.0f;
}

float Combat::reloadProgress() const
{
    if (m_reload < 0.0f)
        return -1.0f;
    const WeaponInfo& w = info(m_current);
    if (isCartridgeGun(m_current) && m_reloadKind != ReloadKind::Shells)
        return std::clamp(m_reload / m_reloadTime, 0.0f, 1.0f);
    if (w.reloadsByShell)
        return std::fmod(m_reload, w.reloadSeconds) / w.reloadSeconds;
    return std::clamp(m_reload / w.reloadSeconds, 0.0f, 1.0f);
}

float Combat::spreadDegrees() const
{
    const WeaponInfo& w = info(m_current);
    if (!usesAmmo(m_current) || isThrown(m_current))
        return 0.0f;
    // Bringing the sights up takes a moment (GunHandling::aimUpSeconds): the
    // cone closes from hip to aimed as they come up. Focus steadies it further.
    const float up = m_aimHeld ? m_aimUp * m_aimUp * (3.0f - 2.0f * m_aimUp) : 0.0f;
    float s = w.spreadHip + (w.spreadAimed - w.spreadHip) * up;
    if (m_focus)
        s *= 0.6f;
    if (isCartridgeGun(m_current) && m_slots[size_t(m_current)].gun.bulged)
        s = s * 3.0f + 2.0f; // a bulged barrel throws them anywhere
    s += m_bloom + bodySpread;
    s += std::min(m_moving * 0.45f, 2.5f);
    if (m_inCar)
        s += 1.2f;
    return s;
}

glm::vec2 Combat::reticleOffset() const { return glm::degrees(m_gun.angle); }

float Combat::breath01() const
{
    const float most = 4.0f * (0.5f + 0.5f * std::clamp(bodyStamina01, 0.0f, 1.0f));
    return std::clamp(m_breath / most, 0.0f, 1.0f);
}

glm::vec2 Combat::takeSway()
{
    const glm::vec2 d = m_sway - m_swayTaken;
    m_swayTaken = m_sway;
    return d;
}

glm::vec2 Combat::takeAssist() { return std::exchange(m_assist, glm::vec2(0.0f)); }

float Combat::steadiness() const { return m_steady; }

void Combat::stepHandling(const CombatInput& input, bool firearm, float dt)
{
    const GunHandling& gh = handling(m_current);
    m_gun.step(dt, gh.stiffnessHz);
    m_sinceShot += dt;
    if (m_sinceShot > 0.3f)
        m_burstShot = 0; // the trigger was let go long enough: a new burst
    const bool aimingGun = firearm && m_aimHeld && m_switch <= 0.0f;
    if (aimingGun)
        m_aimUp = std::min(1.0f, m_aimUp + dt / std::max(gh.aimUpSeconds, 0.05f));
    else
        m_aimUp = std::max(0.0f, m_aimUp - dt / 0.2f);

    // Holding the breath: about 4 s rested (less winded), then a gasp that
    // shakes the sights worse for a couple of seconds.
    const float stamina = std::clamp(bodyStamina01, 0.0f, 1.0f);
    const float most = 4.0f * (0.5f + 0.5f * stamina);
    const bool want = input.holdBreath && aimingGun && m_gasp <= 0.0f;
    if (want && (m_holding || m_breath > 0.6f)) {
        m_holding = true;
        m_breath -= dt;
        if (m_breath <= 0.0f) {
            m_holding = false;
            m_breath = 0.0f;
            m_gasp = 2.0f;
        }
    } else {
        m_holding = false;
        m_breath = std::min(most, m_breath + dt * most / 2.5f);
    }
    m_gasp = std::max(0.0f, m_gasp - dt);

    // Focus: press while aiming; lasts while the aim is held and the bar lasts.
    if (input.focusPressed && aimingGun && !m_inCar)
        m_focus = !m_focus && focusAvailable;
    if (!aimingGun || !focusAvailable || m_inCar)
        m_focus = false;

    // Holding the breath settles the sights over a quarter second or so, not at once.
    float steadyNow = m_holding ? 0.15f : (m_gasp > 0.0f ? 1.6f : 1.0f);
    if (m_focus)
        steadyNow *= 0.35f;
    m_steady += (steadyNow - m_steady) * (1.0f - std::exp(-8.0f * dt));

    // Breathing and pulse move the sights while aiming.
    if (aimingGun) {
        SwayInput in;
        in.stamina01 = stamina;
        in.stress01 = bodyStress01;
        in.scale = gh.swayScale;
        in.steady = steadiness();
        m_sway = breathingSway(in, m_breathPhase, m_heartPhase, dt);
    } else {
        m_sway *= std::exp(-6.0f * dt); // the sights come back to rest
    }

    // Aim assist (settings): soft pulls the sights gently onto someone close to
    // them; lock-on picks the person nearest the crosshair when the aim goes
    // up and follows them while it's held.
    if (aimAssist > 0 && m_targets && aimingGun) {
        uint32_t who = 0;
        glm::vec3 at(0.0f);
        bool have = false;
        if (aimAssist >= 2) {
            if ((!m_aimWas || m_lockTarget == 0) && m_targets->aimTarget(m_cameraPos, m_cameraDir, 12.0f, 60.0f, who, at))
                m_lockTarget = who;
            have = m_lockTarget != 0 && m_targets->targetPoint(m_lockTarget, at);
            if (!have)
                m_lockTarget = 0;
        } else {
            have = m_targets->aimTarget(m_cameraPos, m_cameraDir, 3.5f, 80.0f, who, at);
        }
        const glm::vec3 to = at - m_cameraPos;
        if (have && glm::length(to) > 1.0f) {
            const glm::vec3 d = glm::normalize(to);
            const auto yawOf = [](const glm::vec3& v) { return glm::degrees(std::atan2(v.x, -v.z)); };
            const auto pitchOf = [](const glm::vec3& v) { return glm::degrees(std::asin(std::clamp(v.y, -1.0f, 1.0f))); };
            float dy = yawOf(d) - yawOf(m_cameraDir);
            dy -= 360.0f * std::round(dy / 360.0f);
            const float dp = pitchOf(d) - pitchOf(m_cameraDir);
            const float rate = aimAssist >= 2 ? 14.0f : 2.5f;
            const float k = 1.0f - std::exp(-rate * dt);
            m_assist += glm::vec2(dp, dy) * k;
        }
    } else {
        m_lockTarget = 0;
    }
    m_aimWas = aimingGun;
}

glm::vec2 Combat::takeRecoil()
{
    const glm::vec2 r = m_recoil;
    m_recoil = glm::vec2(0.0f);
    return r;
}

std::vector<ShotEvent> Combat::takeShots() { return std::exchange(m_shots, {}); }
std::vector<ImpactEvent> Combat::takeImpacts() { return std::exchange(m_impacts, {}); }

void Combat::bump(Gunshot g)
{
    m_noise.recent.push_back(g);
    while (m_noise.recent.size() > 64)
        m_noise.recent.pop_front();
}

void Combat::startReload()
{
    const WeaponInfo& w = info(m_current);
    Slot& s = m_slots[size_t(m_current)];
    if (isCartridgeGun(m_current)) {
        if (m_reload < 0.0f)
            startClear(reloadKindFor(s.gun, model(m_current)));
        return;
    }
    if (!usesAmmo(m_current) || m_reload >= 0.0f || s.spare <= 0 || s.magazine >= w.magazine)
        return;
    m_reload = 0.0f;
    m_reloadKind = ReloadKind::None;
}

void Combat::startClear(ReloadKind kind)
{
    if (kind == ReloadKind::None || m_reload >= 0.0f)
        return;
    m_reloadKind = kind;
    m_reloadStage = ReloadStage::Start;
    m_reloadTime = std::max(0.1f, reloadDuration(model(m_current), kind, info(m_current).reloadSeconds));
    m_reload = 0.0f;
}

void Combat::beforePlayer(const CombatInput& input, Player& player, const Car* playerCar, float dt, double simTime)
{
    m_noise.now = simTime;
    while (!m_noise.recent.empty() && simTime - m_noise.recent.front().time > 8.0)
        m_noise.recent.pop_front();
    m_cameraPos = input.cameraPos;
    m_cameraDir = glm::length(input.cameraDir) > 0.0f ? glm::normalize(input.cameraDir) : glm::vec3(0, 0, -1);
    m_aimHeld = input.aim;
    m_fireHeld = input.fire;
    m_firePressed = m_firePressed || input.firePressed;
    m_detonate = m_detonate || input.detonate;
    m_inCar = playerCar != nullptr;
    m_sinceHit += dt;

    if (input.refillAmmo)
        for (int i = 1; i < kWeaponCount; ++i)
            if (owned(WeaponId(i)) || (WeaponId(i) != WeaponId::HuntingRifle && WeaponId(i) != WeaponId::Bow))
                give(WeaponId(i), weaponInfo(WeaponId(i)).startAmmo);
    if (input.spawnDummies && !playerCar) {
        const float yaw = std::atan2(m_cameraDir.x, m_cameraDir.z);
        m_dummies->spawnRow(player.feet(), yaw, 9.0f, 4);
    }

    // Switching.
    if (input.select >= 0 && input.select < kWeaponCount)
        select(WeaponId(input.select));
    if (input.cycle != 0) {
        int id = int(m_switch > 0.0f ? m_pending : m_current);
        for (int n = 0; n < kWeaponCount; ++n) {
            id = (id + input.cycle + kWeaponCount) % kWeaponCount;
            if (owned(WeaponId(id)))
                break;
        }
        select(WeaponId(id));
    }
    // In a car only one-handed guns work: reach for the best one.
    if (playerCar && (input.aim || input.fire) && !info(m_switch > 0.0f ? m_pending : m_current).usableInCar) {
        for (WeaponId id : {WeaponId::Smg, WeaponId::Pistol})
            if (owned(id)) {
                select(id);
                break;
            }
    }
    if (m_switch > 0.0f) {
        const float before = m_switch;
        m_switch -= dt;
        if (before > 0.16f && m_switch <= 0.16f)
            m_current = m_pending; // the old one is away; the new one comes out
        if (m_switch <= 0.0f) {
            m_switch = 0.0f;
            m_current = m_pending;
        }
    }

    // Reloading.
    const WeaponInfo& w = info(m_current);
    Slot& slot = m_slots[size_t(m_current)];
    if (input.reload)
        startReload();
    if (isCartridgeGun(m_current) && slot.gun.hangFire > 0.0f) {
        // A hang fire: the primer smoulders, then the round goes off.
        slot.gun.hangFire -= dt;
        if (slot.gun.hangFire <= 0.0f)
            m_hangNow = true;
    }
    if (m_reload >= 0.0f && isCartridgeGun(m_current) && m_reloadKind != ReloadKind::Shells) {
        GunState& g = slot.gun;
        // Sprinting cuts a reload short where it got to (the magazine may be out).
        if (m_moving > 5.5f && (m_reloadKind == ReloadKind::Tactical || m_reloadKind == ReloadKind::Empty)) {
            m_reload = -1.0f;
        } else {
            m_reload += dt;
            const float f = m_reload / m_reloadTime;
            const ReloadStage st = stageAt(m_reloadKind, f);
            if (int(st) > int(m_reloadStage)) {
                reloadStages(g, model(m_current), m_reloadKind, m_reloadStage, st);
                m_reloadStage = st;
            }
            if (f >= 1.0f) {
                m_reload = -1.0f;
                // After a clear, a magazine that's dry wants a reload straight away.
                if (g.inGun() == 0 && g.spare() > 0)
                    startReload();
            }
        }
    } else if (m_reload >= 0.0f && isCartridgeGun(m_current)) {
        // Shell by shell into the tube (or the bolt gun's magazine); firing stops it.
        GunState& g = slot.gun;
        const float before = m_reload;
        m_reload += dt;
        m_reloadStage = stageAt(ReloadKind::Shells, std::fmod(m_reload, w.reloadSeconds) / w.reloadSeconds);
        bool more = true;
        if (int(m_reload / w.reloadSeconds) > int(before / w.reloadSeconds))
            more = loadShell(g, model(m_current));
        if (!more || g.loose <= 0 || g.magazine >= w.magazine || (m_firePressed && g.inGun() > 0)) {
            m_reload = -1.0f;
            if (g.chamber != Chamber::Live && g.magazine > 0) {
                // Work the action to put one up (the pump's or the bolt's sound).
                g.chamber = Chamber::Live;
                --g.magazine;
                ShotEvent e;
                e.weapon = m_current;
                e.cycled = e.actionOnly = true;
                e.muzzle = e.end = m_cameraPos;
                m_shots.push_back(e);
            }
        }
    } else if (m_reload >= 0.0f) {
        const float before = m_reload;
        m_reload += dt;
        if (w.reloadsByShell) {
            // One shell at a time; firing stops it once there's something to fire.
            if (int(m_reload / w.reloadSeconds) > int(before / w.reloadSeconds) && slot.spare > 0) {
                ++slot.magazine;
                --slot.spare;
            }
            if (slot.magazine >= w.magazine || slot.spare <= 0 || (m_firePressed && slot.magazine > 0))
                m_reload = -1.0f;
        } else if (m_reload >= w.reloadSeconds) {
            const int take = std::min(w.magazine - slot.magazine, slot.spare);
            slot.magazine += take;
            slot.spare -= take;
            m_reload = -1.0f;
        }
    }
    m_cooldown = std::max(0.0f, m_cooldown - dt);
    m_raisedFor = std::max(0.0f, m_raisedFor - dt);
    m_bloom = std::max(0.0f, m_bloom - w.spreadRecovery * dt);
    if (m_swing >= 0.0f) {
        m_swing += dt;
        if (m_swing >= w.swingSeconds)
            m_swing = -1.0f;
    }
    const glm::vec3 v = player.velocity();
    m_moving = playerCar ? 0.0f : glm::length(glm::vec2(v.x, v.z));

    // The shooter's own bodies never stop their bullets.
    m_ignore.clear();
    for (int b = 0; b < BoneCount; ++b) {
        const JPH::BodyID id = player.ragdoll().body(b);
        if (!id.IsInvalid())
            m_ignore.push_back(id);
    }
    if (playerCar)
        m_ignore.push_back(playerCar->vehicle->body());

    // What the crosshair is on: trace from the camera, starting level with
    // the player so nothing between the camera and their back counts.
    const glm::vec3 chest = player.bones()[Chest].position + glm::vec3(0.0f, 0.12f, 0.0f);
    const float skip = std::max(0.0f, glm::dot(chest - m_cameraPos, m_cameraDir));
    const glm::vec3 start = m_cameraPos + m_cameraDir * skip;
    const Hit aimHit = traceBullet(start, m_cameraDir, kAimTraceRange);
    m_aimPoint = aimHit.hit ? aimHit.point : start + m_cameraDir * kAimTraceRange;
    m_aimOnPerson = aimHit.hit && (aimHit.dummy != SIZE_MAX || aimHit.person != 0) &&
                    usesAmmo(m_current) && !isThrown(m_current);

    // The arms and the body's facing.
    // (a rocket launcher shoulders like a gun; a grenade winds up like a swing)
    const bool firearm = usesAmmo(m_current) && !isThrown(m_current);
    stepHandling(input, firearm, dt);
    m_hold.style = w.hold;
    m_hold.muzzle = w.muzzle;
    m_hold.aiming = firearm ? (m_aimHeld || m_fireHeld || m_raisedFor > 0.0f)
                            : (m_aimHeld && (m_current == WeaponId::Fists || isThrown(m_current)));
    if (m_switch > 0.0f)
        m_hold.aiming = false;
    m_hold.swing = m_swing >= 0.0f ? m_swing / std::max(w.swingSeconds, 1e-3f) : -1.0f;
    m_hold.reload = reloadProgress();
    m_hold.kick = std::max(0.0f, m_hold.kick - dt * 9.0f);
    glm::vec3 toAim = m_aimPoint - chest;
    if (glm::length(toAim) < 2.0f)
        toAim = m_cameraDir;
    toAim = glm::normalize(toAim);
    m_hold.aimPitch = std::asin(std::clamp(toAim.y, -1.0f, 1.0f));
    player.aimYaw = std::atan2(toAim.x, toAim.z);
    // Melee swings turn you toward the crosshair too.
    if (!firearm && m_swing >= 0.0f)
        m_hold.aiming = m_hold.aiming || m_current != WeaponId::Fists;
    WeaponHold& ph = player.weaponHold;
    const bool keepPose = ph.posed;
    ph = m_hold;
    ph.posed = keepPose;
    // While swinging a melee weapon the body faces the target like when aiming.
    if (!firearm && m_swing >= 0.0f)
        ph.aiming = true;

    // What others can notice.
    m_noise.drawn = m_current == WeaponId::Fists ? WeaponClass::None : w.cls;
    m_noise.aiming = m_hold.aiming && firearm;
    m_noise.shooterPosition = chest;
    m_noise.aimOrigin = chest;
    m_noise.aimDirection = toAim;
    m_noise.inCar = playerCar != nullptr;
}

glm::vec3 Combat::muzzlePosition(const Player& player, const Car* playerCar, glm::vec3& forward) const
{
    const WeaponInfo& w = info(m_current);
    const auto& bones = player.bones();
    if (playerCar) {
        // Out of the driver's window.
        const glm::quat rot = playerCar->current.rotation;
        const glm::vec3 chest = bones[Chest].position;
        const glm::vec3 local = glm::inverse(rot) * (chest - playerCar->current.position);
        const float side = local.x >= 0.0f ? 1.0f : -1.0f;
        const glm::vec3 m = chest + rot * glm::vec3(side * 0.62f, 0.02f, 0.3f);
        forward = glm::normalize(m_aimPoint - m);
        return m;
    }
    // A bow is held in the left hand; the arrow leaves from its rest.
    const bool bow = w.hold == HoldStyle::Bow;
    const BoneTransform& fore = bones[bow ? ForeArmL : ForeArmR];
    const glm::vec3 palm = fore.position + fore.rotation * glm::vec3(0.0f, -kPalmAlongForearm * m_rig.scale(), 0.0f);
    const glm::quat facing = yawRotation(player.yaw());
    forward = glm::normalize(facing * m_hold.forwardModel);
    const glm::vec3 up = glm::normalize(facing * m_hold.upModel);
    if (bow)
        return palm + forward * 0.06f + up * 0.035f;
    return palm + forward * w.muzzle + up * 0.07f;
}

Combat::Hit Combat::traceBullet(const glm::vec3& from, const glm::vec3& dir, float range, const Car* skipCar) const
{
    Hit best;
    float bestDist = range;
    std::vector<JPH::BodyID> ignore = m_ignore;
    if (skipCar)
        ignore.push_back(skipCar->vehicle->body());
    const RayHit ph = m_physics.castBullet(from, from + dir * range, ignore);
    if (ph.hit) {
        best.hit = true;
        best.distance = bestDist = ph.fraction * range;
        best.point = ph.point;
        best.normal = ph.normal;
        best.body = ph.body;
        best.surfaceTag = ph.surface;
    }
    // People standing (not physics bodies).
    size_t which = 0;
    HitResult hr;
    if (m_dummies->raycast(from, dir, bestDist, which, hr)) {
        best = Hit{};
        best.hit = true;
        best.distance = bestDist = hr.distance;
        best.point = hr.point;
        best.normal = hr.normal;
        best.dummy = which;
        best.bone = hr.bone;
    }
    uint32_t who = 0;
    if (m_targets && m_targets->raycast(from, dir, bestDist, who, hr)) {
        best = Hit{};
        best.hit = true;
        best.distance = bestDist = hr.distance;
        best.point = hr.point;
        best.normal = hr.normal;
        best.person = who;
        best.bone = hr.bone;
    }
    // Tyres: the car's physics shape is its body; wheels are checked here.
    for (const auto& c : m_cars.cars()) {
        if (c.get() == skipCar)
            continue;
        const glm::vec3 oc = from - c->current.position;
        const float along = -glm::dot(oc, dir);
        if (along < 0.0f || along > bestDist + 4.0f || glm::length(oc + dir * along) > 4.0f)
            continue;
        {
            const VehicleSettings& vs = c->vehicle->settings();
            const glm::vec3 axle = c->current.rotation * glm::vec3(1, 0, 0);
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 centre = c->wheels[size_t(i)].position;
                const glm::vec3 o = from - centre;
                const float b = glm::dot(o, dir), cc = glm::dot(o, o) - vs.wheelRadius * vs.wheelRadius;
                const float h = b * b - cc;
                if (h < 0.0f)
                    continue;
                const float t = -b - std::sqrt(h);
                if (t < 0.0f || t >= bestDist)
                    continue;
                const glm::vec3 p = from + dir * t;
                if (std::abs(glm::dot(p - centre, axle)) > vs.wheelWidth * 0.5f + 0.04f)
                    continue;
                best = Hit{};
                best.hit = true;
                best.distance = bestDist = t;
                best.point = p;
                best.normal = glm::normalize(p - centre);
                best.body = c->vehicle->body();
                best.tyre = i;
            }
        }
    }
    if (best.hit && best.dummy == SIZE_MAX && best.person == 0 && !best.body.IsInvalid()) {
        int bone = -1;
        size_t d = 0;
        uint32_t person = 0;
        if (m_dummies->findBody(best.body, d, bone)) {
            best.dummy = d;
            best.bone = bone;
        } else if (m_targets && m_targets->findBody(best.body, person, bone)) {
            best.person = person;
            best.bone = bone;
        } else {
            best.car = m_cars.find(best.body);
        }
    }
    return best;
}

ImpactEvent& Combat::applyHit(const Hit& hit, const glm::vec3& dir, const WeaponInfo& w, WeaponId id, bool melee, float scale)
{
    ImpactEvent ev;
    ev.point = hit.point;
    ev.normal = hit.normal;
    ev.direction = dir;
    ev.weapon = id;
    ev.melee = melee;
    JPH::BodyInterface& bi = m_physics.bodies();
    if (hit.dummy != SIZE_MAX) {
        ev.surface = Surface::Flesh;
        const glm::vec3 push = dir * (w.push * scale) + (melee ? glm::vec3(0.0f, w.push * 0.25f, 0.0f) : glm::vec3(0.0f));
        ev.killed = m_dummies->hit(hit.dummy, hit.bone, w.damage * scale, push, hit.point, melee);
        m_sinceHit = 0.0f;
        m_lastHitKilled = ev.killed;
    } else if (hit.person != 0 && m_targets) {
        ev.surface = Surface::Flesh;
        const glm::vec3 push = dir * (w.push * scale) + (melee ? glm::vec3(0.0f, w.push * 0.25f, 0.0f) : glm::vec3(0.0f));
        ev.killed = m_targets->hit(hit.person, hit.bone, w.damage * scale, push, hit.point, melee);
        m_sinceHit = 0.0f;
        m_lastHitKilled = ev.killed;
    } else if (hit.car) {
        Car& car = *hit.car;
        const glm::quat inv = glm::inverse(car.current.rotation);
        ev.carId = car.id;
        ev.carPoint = inv * (hit.point - car.current.position);
        ev.carNormal = inv * hit.normal;
        if (hit.tyre >= 0 && !melee) {
            ev.surface = Surface::Tyre;
            if (car.vehicle->tyre(hit.tyre).condition == redline::physics::TyreCondition::Inflated &&
                !car.vehicle->bulletproofTyres())
                redline::log::info("Tyre shot out");
            car.vehicle->shootTyre(hit.tyre);
        } else {
            // Glass or paint? Look for a window near the hit on the car's model.
            ev.surface = Surface::CarBody;
            const redline::MeshData& body = m_carModels[size_t(car.model)].body;
            const glm::vec3 local = ev.carPoint - body.origin;
            for (const redline::Vertex& v : body.vertices)
                if (redline::Material(int(v.material + 0.5f)) == redline::Material::CarGlass &&
                    glm::length(v.position - local) < 0.14f) {
                    ev.surface = Surface::CarGlass;
                    break;
                }
            bool alreadyBroken = false;
            if (ev.surface == Surface::CarGlass)
                for (const Dent& d : car.dents)
                    if (d.shatter > 0.0f && glm::length(d.point - ev.carPoint) < 0.35f)
                        alreadyBroken = true;
            if (ev.surface == Surface::CarGlass && alreadyBroken)
                ev.surface = Surface::World; // through the hole: hits what's behind, but no new crash of glass
            if ((ev.surface == Surface::CarGlass && !alreadyBroken) || melee) {
                Dent d;
                d.point = ev.carPoint;
                d.direction = -ev.carNormal;
                d.depth = melee ? (id == WeaponId::Bat ? 0.03f : 0.008f) : 0.0f;
                d.radius = melee ? 0.16f : 0.0f;
                d.shatter = ev.surface == Surface::CarGlass ? (melee ? 0.4f : 0.5f) : 0.0f;
                if (car.dents.size() < 48)
                    car.dents.push_back(d);
                ++car.damageVersion;
                if (ev.surface == Surface::World)
                    ev.surface = Surface::CarGlass;
            }
            car.damage = std::min(1.0f, car.damage + (melee ? 0.01f : 0.004f));
            if (!melee)
                m_cars.bulletHit(car, ev.carPoint); // engine and fuel tank
            if (ev.surface == Surface::World)
                ev.surface = Surface::CarBody;
        }
        bi.AddImpulse(car.vehicle->body(), toJolt(dir * (w.push * scale * 3.0f)), toJolt(hit.point));
    } else if (!hit.body.IsInvalid() && bi.GetMotionType(hit.body) == JPH::EMotionType::Dynamic) {
        ev.surface = Surface::Prop;
        bi.AddImpulse(hit.body, toJolt(dir * (w.push * scale)), toJolt(hit.point));
    } else {
        ev.surface = Surface::World;
    }
    m_impacts.push_back(ev);
    return m_impacts.back();
}

void Combat::fire(Player& player, const Car* playerCar, bool hangFire)
{
    const WeaponInfo& w = info(m_current);
    Slot& slot = m_slots[size_t(m_current)];
    const bool cartridge = isCartridgeGun(m_current);
    AmmoKind ammo = AmmoKind::Standard;
    bool cycled = false;
    if (cartridge) {
        GunState& gs = slot.gun;
        ammo = gs.ammo;
        if (hangFire) {
            hangFireGoesOff(gs, model(m_current));
            cycled = cycledByHand(actionOf(model(m_current)));
        } else {
            GunConditions c = gunConditions;
            c.limpWrist = c.limpWrist || m_inCar || bodySpread > 1.0f;
            const float u0 = randomUnit(), u1 = randomUnit(), u2 = randomUnit();
            const TriggerResult tr = pullTrigger(gs, model(m_current), c, u0, u1, u2, std::exchange(forceStoppage, Stoppage::None));
            if (tr.click) {
                ShotEvent s;
                s.weapon = m_current;
                s.dry = true;
                glm::vec3 f;
                s.muzzle = s.end = muzzlePosition(player, playerCar, f);
                m_shots.push_back(s);
                m_cooldown = 0.25f;
                return;
            }
            if (tr.squib) {
                // A weak pop: a puff of smoke, no recoil worth the name, the bullet stays in the bore.
                ShotEvent s;
                s.weapon = m_current;
                s.squib = true;
                glm::vec3 f;
                s.muzzle = s.end = muzzlePosition(player, playerCar, f);
                m_shots.push_back(s);
                m_cooldown = 0.3f;
                m_hold.kick = player.weaponHold.kick = 0.15f;
                return;
            }
            cycled = tr.cycled;
        }
    }
    glm::vec3 gunForward;
    const glm::vec3 muzzle = muzzlePosition(player, playerCar, gunForward);
    glm::vec3 aimDir = m_aimPoint - muzzle;
    aimDir = glm::length(aimDir) > 0.5f ? glm::normalize(aimDir) : m_cameraDir;
    if (glm::dot(aimDir, m_cameraDir) < 0.2f)
        aimDir = m_cameraDir; // the target is behind the muzzle (pressed against a wall): shoot where the camera looks
    // The muzzle is still off the line by whatever recoil the arms haven't
    // brought back (the crosshair is drawn there too: reticleOffset).
    if (m_gun.angle.x != 0.0f || m_gun.angle.y != 0.0f) {
        glm::vec3 right = glm::cross(aimDir, glm::vec3(0.0f, 1.0f, 0.0f));
        right = glm::length(right) > 1e-4f ? glm::normalize(right) : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 up = glm::cross(right, aimDir);
        aimDir = glm::normalize(aimDir + up * std::tan(m_gun.angle.x) + right * std::tan(m_gun.angle.y));
    }
    const float spread = spreadDegrees();
    glm::vec3 firstEnd = muzzle + aimDir * w.range;
    const int pellets = cartridge ? pelletsFor(model(m_current), ammo) : w.pellets;
    for (int p = 0; p < pellets; ++p) {
        const glm::vec3 d = inCone(aimDir, spread, randomUnit(), randomUnit());
        if (m_current == WeaponId::Rocket) {
            // The rocket leaves the tube on its booster; the sustainer lights a little way out.
            launch(WeaponId::Rocket, muzzle + d * 0.15f, d * kRocketLaunch);
            ShotEvent shot;
            shot.weapon = m_current;
            shot.muzzle = muzzle;
            shot.end = muzzle - d * 1.2f; // the back-blast comes out behind
            shot.fromCar = playerCar != nullptr;
            m_shots.push_back(shot);
            firstEnd = muzzle + d * 60.0f;
            continue;
        }
        if (isProjectile(m_current)) {
            // An arrow: it flies (and drops) and lands a moment later (stepArrows).
            Arrow a;
            a.position = a.previous = muzzle;
            a.velocity = d * 88.0f;
            m_arrows.push_back(a);
            ShotEvent shot;
            shot.weapon = m_current;
            shot.muzzle = shot.end = muzzle;
            m_shots.push_back(shot);
            continue;
        }
        // Where the tracer and the flash point: the first thing along the bore line. The bullet
        // itself is a real round (Ballistics.h): it drops, takes its time and goes on through
        // whatever it can, landing in stepProjectiles.
        const Hit hit = traceBullet(muzzle, d, w.range);
        ShotEvent shot;
        shot.weapon = m_current;
        shot.suppressed = slot.fx.suppressed;
        shot.flash = slot.fx.flash;
        shot.model = cartridge ? model(m_current) : GunModel::None;
        shot.ammo = ammo;
        shot.attachments = slot.attachments;
        shot.muzzle = muzzle;
        shot.end = hit.hit ? hit.point : muzzle + d * w.range;
        shot.hit = hit.hit;
        shot.fromCar = playerCar != nullptr;
        shot.cycled = cycled && p == 0;
        if (p == 0)
            firstEnd = shot.end;
        if (p == 0 || p < 9)
            m_shots.push_back(shot); // (birdshot: a few tracers stand in for the cloud)
        fireRound(m_current, muzzle, d, true, true, glm::length(m_aimPoint - muzzle), ammo, model(m_current),
                  slot.fx.muzzleSpeed);
    }
    if (!cartridge)
        --slot.magazine;
    m_cooldown = 60.0f / w.roundsPerMinute;
    m_bloom = std::min(m_bloom + w.spreadPerShot, w.spreadMax);
    const float steady = m_aimHeld ? 0.75f : 1.0f;
    if (const float flip = isCartridgeGun(m_current) ? flipRate(model(m_current)) * m_slots[size_t(m_current)].fx.flip
                                                     : flipRate(m_current);
        flip > 0.0f) {
        // Real recoil (GunHandling.h): the round's and the gas's momentum flips the
        // muzzle up about the hand or shoulder; the arms bring it back, and the
        // part they don't is climb the camera follows. Sideways, every burst walks
        // the same learnable way.
        const GunHandling& gh = handling(m_current);
        const float grip = (m_aimHeld ? 0.85f : 1.0f) * (m_focus ? 0.8f : 1.0f);
        const float shot = grip * (0.9f + 0.2f * randomUnit());
        const float yawDeg = patternYaw(model(m_current), m_burstShot) * (0.85f + 0.3f * randomUnit()) +
                             (randomUnit() * 2.0f - 1.0f) * 0.12f * w.recoilYaw;
        m_gun.kick({flip * shot, glm::radians(yawDeg) * 2.0f * 3.14159265f * gh.stiffnessHz * 0.5f});
        m_recoil.x += gh.cameraShare * flipPeakDegrees(model(m_current)) * m_slots[size_t(m_current)].fx.flip * shot;
        m_recoil.y += yawDeg;
        ++m_burstShot;
        m_sinceShot = 0.0f;
    } else {
        m_recoil.x += w.recoilPitch * steady * (0.8f + 0.4f * randomUnit());
        m_recoil.y += w.recoilYaw * steady * (randomUnit() * 2.0f - 1.0f);
    }
    m_hold.kick = 1.0f;
    player.weaponHold.kick = 1.0f;
    m_raisedFor = 1.2f;
    Gunshot g;
    g.position = muzzle;
    g.direction = aimDir;
    g.hitPoint = firstEnd;
    g.loudness = w.loudness * (cartridge ? ammoInfo(ammo).loudnessScale : 1.0f);
    g.time = m_noise.now;
    g.weapon = w.cls;
    bump(g);
    if (cartridge ? (slot.gun.inGun() == 0 && slot.gun.spare() > 0 && slot.gun.stoppage == Stoppage::None)
                  : (slot.magazine == 0 && slot.spare > 0))
        startReload();
}

void Combat::meleeStrike(Player& player)
{
    const WeaponInfo& w = info(m_current);
    m_swingHit = true;
    const auto& bones = player.bones();
    const glm::vec3 origin = bones[Chest].position + glm::vec3(0.0f, 0.08f, 0.0f);
    const float yaw = player.yaw();
    const float pitch = std::clamp(m_hold.aimPitch * 0.6f, -0.5f, 0.4f);
    Hit best;
    glm::vec3 bestDir(0.0f);
    // A small fan of feelers: straight ahead, a little to each side, and low (to reach someone on the ground).
    const float yaws[] = {0.0f, -0.35f, 0.35f, 0.0f, -0.6f, 0.6f};
    const float pitches[] = {0.0f, 0.0f, 0.0f, -0.45f, -0.1f, -0.1f};
    for (int i = 0; i < 6; ++i) {
        const float y = yaw + yaws[i], p = pitch + pitches[i];
        const glm::vec3 d(std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p));
        const Hit h = traceBullet(origin, d, w.reach + (pitches[i] < -0.3f ? 0.5f : 0.0f));
        if (!h.hit)
            continue;
        // People first, then anything else.
        const auto person = [](const Hit& x) { return x.dummy != SIZE_MAX || x.person != 0; };
        const bool better = !best.hit || (person(h) && !person(best)) ||
                            (person(h) == person(best) && h.distance < best.distance);
        if (better) {
            best = h;
            bestDir = d;
        }
    }
    if (best.hit)
        applyHit(best, bestDir, w, m_current, true);
    Gunshot g;
    g.position = origin;
    g.direction = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    g.hitPoint = best.hit ? best.point : origin;
    g.loudness = w.loudness;
    g.time = m_noise.now;
    g.weapon = WeaponClass::Melee;
    if (best.hit)
        bump(g);
}

void Combat::afterPlayer(Player& player, const Car* playerCar)
{
    m_hold.gripModel = player.weaponHold.gripModel;
    m_hold.forwardModel = player.weaponHold.forwardModel;
    m_hold.upModel = player.weaponHold.upModel;
    m_hold.posed = player.weaponHold.posed;
    const bool firePressed = m_firePressed;
    m_firePressed = false;

    const Player::State state = player.state();
    const bool able = (state == Player::State::OnFoot && m_hold.posed) || (state == Player::State::InCar && playerCar);
    if (!able || m_switch > 0.0f)
        return;
    const WeaponInfo& w = info(m_current);
    Slot& slot = m_slots[size_t(m_current)];

    if (isThrown(m_current)) {
        // A throw: wind up and let go part way through the swing.
        if (playerCar)
            return;
        if (firePressed && m_swing < 0.0f && slot.magazine > 0 && m_reload < 0.0f) {
            m_swing = 0.0f;
            m_swingHit = false;
            ShotEvent s;
            s.weapon = m_current;
            s.swing = true;
            s.muzzle = s.end = player.bones()[ForeArmR].position;
            m_shots.push_back(s);
        } else if (firePressed && slot.magazine <= 0 && slot.spare <= 0) {
            ShotEvent s;
            s.weapon = m_current;
            s.dry = true;
            s.muzzle = s.end = player.bones()[ForeArmR].position;
            m_shots.push_back(s);
        }
        if (m_swing >= 0.0f && !m_swingHit && m_swing / w.swingSeconds >= w.hitAt)
            throwHeld(player);
        return;
    }
    if (isMelee(m_current)) {
        if (playerCar || externalMelee)
            return;
        if (firePressed && m_swing < 0.0f) {
            m_swing = 0.0f;
            m_swingHit = false;
            ShotEvent s;
            s.weapon = m_current;
            s.swing = true;
            s.muzzle = s.end = player.bones()[ForeArmR].position;
            m_shots.push_back(s);
        }
        if (m_swing >= 0.0f && !m_swingHit && m_swing / w.swingSeconds >= w.hitAt)
            meleeStrike(player);
        return;
    }
    if (playerCar && !w.usableInCar)
        return;
    if (isCartridgeGun(m_current)) {
        fireCartridge(player, playerCar, firePressed);
        return;
    }
    const bool wants = w.automatic ? m_fireHeld : firePressed;
    if (!wants || m_cooldown > 0.0f)
        return;
    if (m_reload >= 0.0f) {
        if (!(w.reloadsByShell && slot.magazine > 0))
            return;
        m_reload = -1.0f; // pump guns fire what's loaded
    }
    // On foot the gun has to be up before it goes off.
    if (!playerCar && !m_hold.aiming)
        return;
    if (slot.magazine <= 0) {
        if (slot.spare > 0) {
            startReload();
        } else if (firePressed) {
            ShotEvent s;
            s.weapon = m_current;
            s.dry = true;
            glm::vec3 f;
            s.muzzle = s.end = muzzlePosition(player, playerCar, f);
            m_shots.push_back(s);
            m_cooldown = 0.25f;
        }
        return;
    }
    fire(player, playerCar);
}

void Combat::fireCartridge(Player& player, const Car* playerCar, bool firePressed)
{
    const WeaponInfo& w = info(m_current);
    GunState& g = m_slots[size_t(m_current)].gun;
    auto click = [&](bool actionOnly) {
        ShotEvent s;
        s.weapon = m_current;
        s.dry = true;
        s.actionOnly = actionOnly;
        glm::vec3 f;
        s.muzzle = s.end = muzzlePosition(player, playerCar, f);
        m_shots.push_back(s);
        m_cooldown = 0.25f;
    };
    if (m_hangNow) {
        // The hang fire goes off, wherever the gun is pointing now.
        m_hangNow = false;
        if (g.stoppage == Stoppage::HangFire) {
            m_reload = -1.0f;
            fire(player, playerCar, true);
        }
        return;
    }
    // A runaway gun keeps going with the trigger let go, till it's dry.
    const bool runaway = g.stoppage == Stoppage::Runaway;
    const bool wants = runaway || (w.automatic ? m_fireHeld : firePressed);
    if (!wants || m_cooldown > 0.0f)
        return;
    if (m_reload >= 0.0f) {
        if (!(m_reloadKind == ReloadKind::Shells && g.chamber == Chamber::Live))
            return;
        m_reload = -1.0f; // pump and bolt guns fire what's loaded
    }
    // On foot the gun has to be up before it goes off.
    if (!playerCar && !m_hold.aiming && !runaway)
        return;
    if (g.stoppage != Stoppage::None && !runaway) {
        // Click... and the trained reflex: tap, rack (no help for a double feed).
        if (firePressed) {
            click(false);
            startClear(triggerClearFor(g));
        }
        return;
    }
    if (g.chamber != Chamber::Live) {
        if (g.lockedBack || g.inGun() == 0) {
            if (g.spare() > 0)
                startReload(); // slide locked back: straight to a fresh magazine
            else if (firePressed)
                click(false);
        } else if (firePressed) {
            click(false); // nothing chambered (a cut-short reload): rack one in
            startClear(ReloadKind::TapRack);
        }
        return;
    }
    fire(player, playerCar);
}

void Combat::afterPhysics(const Player& player)
{
    m_dummies->afterPhysics(player.feet());
    stepArrows(1.0f / 60.0f);
    stepOrdnance(1.0f / 60.0f);
    stepProjectiles(1.0f / 60.0f);
}

std::vector<Detonation> Combat::takeDetonations() { return std::exchange(m_detonations, {}); }

int Combat::stickiesPlaced() const
{
    int n = 0;
    for (const Ordnance& o : m_ordnance)
        n += o.kind == WeaponId::Sticky ? 1 : 0;
    return n;
}

void Combat::launch(WeaponId kind, const glm::vec3& from, const glm::vec3& velocity)
{
    Ordnance o;
    o.kind = kind;
    o.position = o.previous = from;
    o.velocity = velocity;
    const glm::vec3 side = glm::cross(velocity, glm::vec3(0.0f, 1.0f, 0.0f));
    o.spinAxis = glm::length(side) > 1e-3f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);
    // An M67's fuse: 4 to 5.5 s after the lever flies off.
    o.fuse = 4.0f + 0.8f * randomUnit();
    m_ordnance.push_back(o);
    // Too many charges about (a sandbox spree): the oldest goes off.
    if (m_ordnance.size() > 48)
        detonate(m_ordnance.front(), m_ordnance.front().position);
}

void Combat::throwHeld(Player& player)
{
    m_swingHit = true;
    Slot& slot = m_slots[size_t(m_current)];
    if (slot.magazine <= 0)
        return;
    const auto& bones = player.bones();
    const glm::vec3 hand = bones[ForeArmR].position + bones[ForeArmR].rotation * glm::vec3(0.0f, -kPalmAlongForearm * m_rig.scale(), 0.0f);
    // Toward the aim point, lobbed: aiming flattens the arc a little (a
    // harder, straighter throw), hip-throws go up more.
    glm::vec3 dir = m_aimPoint - hand;
    dir = glm::length(dir) > 0.5f ? glm::normalize(dir) : m_cameraDir;
    const float lift = m_aimHeld ? 0.18f : 0.32f;
    dir = glm::normalize(dir + glm::vec3(0.0f, lift, 0.0f));
    // The aim point is close: throw softer so it lands near it rather than sailing past.
    const float dist = glm::length(m_aimPoint - hand);
    const float speed = std::clamp(std::sqrt(9.81f * std::max(dist, 4.0f) * 1.15f), 7.0f, kThrowSpeed);
    launch(m_current, hand + dir * 0.15f, dir * speed + player.velocity() * 0.8f);
    --slot.magazine;
    m_raisedFor = 1.0f;
    Gunshot g;
    g.position = hand;
    g.direction = dir;
    g.hitPoint = hand + dir * dist;
    g.loudness = 12.0f; // the pin, the lever: only close by
    g.time = m_noise.now;
    g.weapon = WeaponClass::Explosive;
    bump(g);
    if (slot.magazine == 0 && slot.spare > 0)
        startReload();
}

void Combat::detonate(Ordnance& o, const glm::vec3& at)
{
    Detonation d;
    d.kind = o.kind;
    d.position = at;
    d.tntKg = chargeOf(o.kind);
    m_detonations.push_back(d);
    Gunshot g;
    g.position = g.hitPoint = at;
    g.direction = glm::vec3(0.0f, 1.0f, 0.0f);
    g.loudness = weaponInfo(o.kind).loudness;
    g.time = m_noise.now;
    g.weapon = WeaponClass::Explosive;
    bump(g);
    o.age = -1.0f; // gone (stepOrdnance drops it)
}

void Combat::stepOrdnance(float dt)
{
    const bool detonateAll = m_detonate && stickiesPlaced() > 0;
    m_detonate = false;
    m_ordnanceSounds.clear();
    if (detonateAll)
        m_ordnanceSounds.push_back({OrdnanceSound::Kind::Detonator, m_cameraPos, 1.0f});
    for (Ordnance& o : m_ordnance) {
        if (o.age < 0.0f)
            continue;
        o.age += dt;
        o.previous = o.position;
        if (o.kind == WeaponId::Sticky && detonateAll) {
            detonate(o, o.position + o.stuckNormal * 0.05f);
            continue;
        }
        if (o.kind == WeaponId::Grenade && o.age >= o.fuse) {
            detonate(o, o.position + glm::vec3(0.0f, 0.08f, 0.0f));
            continue;
        }
        if (o.kind == WeaponId::Rocket && o.age >= kRocketLife) {
            detonate(o, o.position); // the self-destruct
            continue;
        }
        if (o.stuck) {
            if (o.stuckCar != 0) {
                const Car* car = nullptr;
                for (const auto& c : m_cars.cars())
                    if (c->id == o.stuckCar) {
                        car = c.get();
                        break;
                    }
                if (!car) {
                    o.stuck = false; // the car's gone (despawned): it falls
                    o.stuckCar = 0;
                    o.velocity = glm::vec3(0.0f);
                } else {
                    o.position = car->current.position + car->current.rotation * o.carLocal;
                    o.stuckNormal = car->current.rotation * o.carLocalNormal;
                    o.velocity = glm::vec3(0.0f);
                }
            }
            continue;
        }
        if (o.resting)
            continue;
        // Flight.
        if (o.kind == WeaponId::Rocket) {
            if (o.age > kRocketBoostAfter && o.motor < kRocketBurn) {
                o.motor += dt;
                const float speed = glm::length(o.velocity);
                if (speed < kRocketTop)
                    o.velocity *= std::min(kRocketTop, speed + (kRocketTop - kRocketLaunch) / kRocketBurn * dt) / std::max(speed, 1e-3f);
            }
            o.velocity.y -= 9.81f * dt;
        } else {
            o.velocity.y -= 9.81f * dt;
            o.velocity *= 1.0f - 0.01f * dt; // air drag on a fist-sized lump: barely anything
            o.spin += dt * (o.kind == WeaponId::Grenade ? 14.0f : 9.0f);
        }
        const glm::vec3 step = o.velocity * dt;
        const float len = glm::length(step);
        if (len < 1e-5f)
            continue;
        const glm::vec3 dir = step / len;
        const Hit h = traceBullet(o.position, dir, len + 0.05f);
        if (!h.hit) {
            o.position += step;
            continue;
        }
        if (o.kind == WeaponId::Rocket) {
            // Contact fuse: goes off against whatever it meets (a person, a car, a wall).
            detonate(o, h.point - dir * 0.15f);
            continue;
        }
        const bool person = h.dummy != SIZE_MAX || h.person != 0;
        if (o.kind == WeaponId::Sticky && !person) {
            o.stuck = true;
            m_ordnanceSounds.push_back({OrdnanceSound::Kind::Stick, h.point, len / dt});
            o.position = h.point + h.normal * 0.03f;
            o.stuckNormal = h.normal;
            o.velocity = glm::vec3(0.0f);
            if (h.car) {
                o.stuckCar = h.car->id;
                const glm::quat inv = glm::inverse(h.car->current.rotation);
                o.carLocal = inv * (o.position - h.car->current.position);
                o.carLocalNormal = inv * h.normal;
            }
            continue;
        }
        // A bounce: most of the speed into the surface is lost, some along it.
        o.position = h.point + h.normal * 0.05f;
        const float into = glm::dot(o.velocity, h.normal);
        if (-into > 1.2f)
            m_ordnanceSounds.push_back({OrdnanceSound::Kind::Bounce, h.point, -into});
        glm::vec3 along = o.velocity - h.normal * into;
        const float restitution = person ? 0.1f : 0.32f;
        along *= person ? 0.3f : 0.62f;
        o.velocity = along - h.normal * into * restitution;
        if (h.normal.y > 0.6f && glm::length(o.velocity) < 1.0f) {
            o.resting = true;
            o.velocity = glm::vec3(0.0f);
            o.stuckNormal = h.normal;
        }
    }
    m_ordnance.erase(std::remove_if(m_ordnance.begin(), m_ordnance.end(), [](const Ordnance& o) { return o.age < 0.0f; }),
                     m_ordnance.end());
}

void Combat::stepArrows(float dt)
{
    const WeaponInfo& w = weaponInfo(WeaponId::Bow);
    for (size_t i = 0; i < m_arrows.size();) {
        Arrow& a = m_arrows[i];
        a.age += dt;
        a.previous = a.position;
        if (a.flying) {
            a.velocity.y -= 9.81f * dt;
            const glm::vec3 step = a.velocity * dt;
            const float len = glm::length(step);
            const glm::vec3 dir = step / std::max(len, 1e-5f);
            const Hit h = traceBullet(a.position, dir, len);
            if (h.hit) {
                applyHit(h, dir, w, WeaponId::Bow, false);
                a.flying = false;
                a.inFlesh = h.dummy != SIZE_MAX || h.person != 0;
                a.position = h.point - dir * 0.25f; // a third of the shaft sunk in
                a.velocity = dir;                   // keeps which way it points
                a.age = 0.0f;
            } else {
                a.position += step;
            }
        }
        if ((a.flying && a.age > 6.0f) || (!a.flying && (a.inFlesh || a.age > 90.0f)) || m_arrows.size() > 64) {
            m_arrows.erase(m_arrows.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}

// --- Real bullets (gunplay G1) ----------------------------------------------

namespace {

// The cm of flesh a bullet crosses through each part of a person.
float fleshThicknessCm(int bone)
{
    switch (bone) {
    case Pelvis:
    case Spine:
    case Chest: return 26.0f;
    case Head: return 16.0f;
    default: return 10.0f; // arms and legs
    }
}

glm::vec3 tiltUp(const glm::vec3& d, float radians)
{
    if (radians == 0.0f)
        return d;
    glm::vec3 side = glm::cross(d, glm::vec3(0.0f, 1.0f, 0.0f));
    if (glm::length(side) < 1e-4f)
        return d;
    side = glm::normalize(side);
    const glm::vec3 up = glm::cross(side, d);
    return glm::normalize(d * std::cos(radians) + up * std::sin(radians));
}

} // namespace

float Combat::zeroOf(WeaponId id)
{
    float& z = m_zero[size_t(id)];
    if (z < -1.0f + 1e-6f && z > -1.0f - 1e-6f)
        z = zeroAngle(roundOf(id));
    return z;
}

void Combat::fireRound(WeaponId weapon, const glm::vec3& muzzle, const glm::vec3& dir, bool fromPlayer, bool zeroed,
                       float targetDistance, AmmoKind ammo, GunModel model, float speedScale)
{
    if (model != GunModel::None && gunSpec(model).slot != weapon)
        model = GunModel::None;
    const RoundSpec r = model != GunModel::None ? roundFor(model, ammo) : roundFor(weapon, ammo);
    Projectile p;
    p.weapon = weapon;
    p.model = uint8_t(model);
    p.ammo = uint8_t(ammo);
    p.position = muzzle;
    const glm::vec3 d = glm::normalize(dir);
    // A gun sighted in at its zero shoots a touch high of the bore line so the falling bullet
    // crosses the line of sight again there.
    const float tilt = (model != GunModel::None ? sandbox::combat::zeroOf(model) : zeroOf(weapon)) -
                       r.sightHeightM / std::max(targetDistance, 0.5f);
    p.velocity = (zeroed ? tiltUp(d, tilt) : d) * r.muzzleSpeed * speedScale;
    p.muzzleSpeed = r.muzzleSpeed * speedScale;
    p.fromPlayer = fromPlayer;
    // First step at once: close shots land the same step the trigger is pulled.
    if (advance(p, 1.0f / 60.0f)) {
        p.fresh = true;
        if (m_projectiles.size() < 512)
            m_projectiles.push_back(p);
    }
}

void Combat::stepProjectiles(float dt)
{
    for (size_t i = 0; i < m_projectiles.size();) {
        Projectile& p = m_projectiles[i];
        if (p.fresh) {
            p.fresh = false; // its first step was taken as it left the barrel
            ++i;
            continue;
        }
        if (advance(p, dt)) {
            ++i;
        } else {
            m_projectiles[i] = m_projectiles.back();
            m_projectiles.pop_back();
        }
    }
}

SurfaceKind Combat::surfaceOf(const Hit& h, const glm::vec3& dir, float& thicknessCm) const
{
    thicknessCm = -1.0f;
    if (h.dummy != SIZE_MAX || h.person != 0) {
        thicknessCm = fleshThicknessCm(h.bone);
        return SurfaceKind::Flesh;
    }
    if (h.car) {
        if (h.tyre >= 0)
            return SurfaceKind::Rubber;
        // Glass or paint: the same look-up applyHit does.
        const Car& car = *h.car;
        const glm::vec3 local = glm::inverse(car.current.rotation) * (h.point - car.current.position);
        const redline::MeshData& body = m_carModels[size_t(car.model)].body;
        const glm::vec3 bodyLocal = local - body.origin;
        for (const redline::Vertex& v : body.vertices)
            if (redline::Material(int(v.material + 0.5f)) == redline::Material::CarGlass && glm::length(v.position - bodyLocal) < 0.14f)
                return SurfaceKind::CarGlass;
        return SurfaceKind::SheetMetal;
    }
    // A prop or the world: how thick is it here? Look for where the ray comes out.
    const float probe = 1.5f;
    const glm::vec3 in = h.point + dir * 0.004f;
    const RayHit out = m_physics.castBulletThrough(in, in + dir * probe, m_ignore);
    if (out.hit && out.backFace && out.body == h.body)
        thicknessCm = (out.fraction * probe + 0.004f) * 100.0f;
    if (!h.body.IsInvalid() && m_physics.bodies().GetMotionType(h.body) == JPH::EMotionType::Dynamic)
        return SurfaceKind::Generic; // a loose prop (bin, crate, chair)
    return surfaceOfMaterial(h.surfaceTag, thicknessCm);
}

bool Combat::advance(Projectile& p, float dt)
{
    const GunModel pm = GunModel(p.model);
    const RoundSpec r = pm != GunModel::None ? roundFor(pm, AmmoKind(p.ammo)) : roundFor(p.weapon, AmmoKind(p.ammo));
    const WeaponInfo& w = pm != GunModel::None ? weaponInfo(pm) : weaponInfo(p.weapon);
    glm::vec3 from = p.position;
    integrate(r, p, atmosphere, dt);
    glm::vec3 to = p.position;
    p.travelled += glm::length(to - from);
    const Car* skipCar = p.ignoreCar ? m_cars.findById(p.ignoreCar) : nullptr;
    for (int contact = 0; contact < 8; ++contact) {
        glm::vec3 seg = to - from;
        const float len = glm::length(seg);
        if (len < 1e-4f)
            break;
        const glm::vec3 dir = seg / len;
        Hit h = traceBullet(from, dir, len, skipCar);
        // Coming out of someone it just went through: don't hit them again from the inside.
        if (h.hit && h.distance < 0.5f &&
            ((h.person != 0 && h.person == p.ignorePerson) || (h.dummy != SIZE_MAX && h.dummy + 1 == p.ignoreDummy))) {
            from = h.point + dir * 0.35f;
            p.ignorePerson = p.ignoreDummy = 0;
            continue;
        }
        if (!h.hit)
            break;
        p.ignorePerson = p.ignoreDummy = 0;
        const float speed = glm::length(p.velocity);
        float thicknessCm = -1.0f;
        const SurfaceKind kind = surfaceOf(h, dir, thicknessCm);
        const SurfaceInfo& info = surfaceInfo(kind);
        if (std::getenv("REDLINE_BALLISTICS_DEBUG"))
            std::printf("[ballistics] %s hits %s at (%.1f %.1f %.1f) %.0f m/s, %.1f cm thick, person %u dummy %d car %d\n",
                        weaponInfo(p.weapon).name, info.name, h.point.x, h.point.y, h.point.z, glm::length(p.velocity),
                        thicknessCm, h.person, h.dummy == SIZE_MAX ? -1 : int(h.dummy), h.car ? int(h.car->id) : -1);
        const float sq = std::clamp(-glm::dot(dir, h.normal), 0.0f, 1.0f);
        const float grazingDeg = glm::degrees(std::asin(sq));
        const float energyIn = energy(r, speed), muzzleEnergy = energy(r, r.muzzleSpeed);

        // Glances off?
        if (p.bounces < 2 && randomUnit() < ricochetChance(kind, grazingDeg)) {
            ImpactEvent& ev = applyHit(h, dir, w, p.weapon, false, 0.15f * energyIn / muzzleEnergy);
            ev.material = kind;
            ev.ricochet = true;
            ev.speed = speed;
        ev.energy = energy(r, speed);
            ev.energy = energy(r, speed);
            const glm::vec3 along = dir + h.normal * sq;
            const glm::vec3 t = glm::length(along) > 1e-4f ? glm::normalize(along) : dir;
            const float leave = glm::radians(grazingDeg * (0.3f + 0.4f * randomUnit()));
            glm::vec3 nd = glm::normalize(t * std::cos(leave) + h.normal * std::sin(leave));
            const glm::vec3 side = glm::normalize(glm::cross(nd, h.normal) + glm::vec3(1e-4f));
            nd = glm::normalize(nd + side * ((randomUnit() - 0.5f) * 0.12f));
            const float newSpeed = speed * (0.65f + 0.25f * randomUnit());
            p.velocity = nd * newSpeed;
            p.tumbling = true;
            ++p.bounces;
            from = h.point + h.normal * 0.01f;
            to = from + nd * std::max(0.02f, len - h.distance) * (newSpeed / std::max(speed, 1.0f));
            p.position = to;
            skipCar = nullptr;
            p.ignoreCar = 0;
            continue;
        }

        // Goes through? Spend the penetration budget on what's in the way.
        const bool flesh = kind == SurfaceKind::Flesh;
        const bool solid = thicknessCm > info.maxThicknessCm;
        float through = thicknessCm >= 0.0f ? thicknessCm : info.defaultThicknessCm;
        float cost = info.costPerCm * through;
        if (kind == SurfaceKind::SheetMetal || kind == SurfaceKind::CarGlass) {
            // Into a car: the panel, the cabin, and the far side's panel (or the engine block).
            cost = info.costPerCm * info.defaultThicknessCm + surfaceInfo(SurfaceKind::SheetMetal).costPerCm * 0.08f;
            if (h.car) {
                const CarModelData& m = m_carModels[size_t(h.car->model)];
                const glm::vec3 local = glm::inverse(h.car->current.rotation) * (h.point - h.car->current.position) - m.center;
                if (local.z > m.halfExtents.z * 0.4f && local.y < m.halfExtents.y * 0.4f)
                    cost += 60.0f; // the engine block: stops pistols and most rifles
            }
            through = 1.0f;
        }
        if (flesh && r.expands)
            cost *= 2.2f; // a hollow point or soft point mushrooms: it stays in
        if (p.tumbling)
            cost *= 1.6f;
        const float budget = penetrationBudget(r, speed, p.budgetScale);
        const float newSpeed = (solid || kind == SurfaceKind::Rubber) ? 0.0f : speedAfter(speed, budget, cost);
        const bool goesOn = newSpeed > 45.0f;
        // What the hit does: a person takes the energy left in them (all of it if the bullet
        // stays; a tumbling or mushrooming round tears more), anything else is shoved by it.
        // A person or an animal: the weapons' damage numbers are tuned for a round at the muzzle,
        // so they hold full until it has lost 15% of its speed, then scale with it (a spent round far
        // off does less); a round that
        // yaws after a wall or a ricochet tears a bigger wound.
        float scale = energyIn / muzzleEnergy;
        if (flesh)
            scale = std::min(1.0f, speed / (0.85f * std::max(r.muzzleSpeed, 1.0f))) * (p.tumbling ? 1.3f : 1.0f) *
                    ammoInfo(AmmoKind(p.ammo)).damageScale;
        ImpactEvent& ev = applyHit(h, dir, w, p.weapon, false, scale);
        ev.material = kind;
        ev.speed = speed;
        ev.energy = energy(r, speed);
        ev.pierced = goesOn;
        if (!goesOn)
            return false;

        // Out the far side, a little off line, slower and maybe yawing.
        const glm::vec3 exitPoint = h.point + dir * (through * 0.01f);
        if (!flesh && !h.car && thicknessCm >= 0.0f) {
            ImpactEvent ex;
            ex.surface = ev.surface;
            ex.material = kind;
            ex.point = exitPoint;
            ex.normal = dir;
            ex.direction = dir;
            ex.weapon = p.weapon;
            ex.exit = true;
            ex.speed = newSpeed;
            ex.energy = energy(r, newSpeed);
            m_impacts.push_back(ex);
        }
        const float deflect = glm::radians(info.deflectDeg) * randomUnit();
        glm::vec3 nd = dir;
        if (deflect > 0.0f) {
            glm::vec3 a = glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f));
            if (glm::length(a) < 1e-3f)
                a = glm::vec3(1.0f, 0.0f, 0.0f);
            a = glm::normalize(a);
            const glm::vec3 b = glm::cross(a, dir);
            const float spin = randomUnit() * 6.2831853f;
            nd = glm::normalize(dir * std::cos(deflect) + (a * std::cos(spin) + b * std::sin(spin)) * std::sin(deflect));
        }
        if (cost > budget * 0.4f)
            p.tumbling = true;
        p.budgetScale *= 0.97f; // deformed a little by each thing it goes through
        ++p.pierced;
        p.velocity = nd * newSpeed;
        if (h.car) {
            p.ignoreCar = h.car->id;
            skipCar = h.car;
        }
        if (flesh) {
            p.ignorePerson = h.person;
            p.ignoreDummy = h.dummy != SIZE_MAX ? uint32_t(h.dummy) + 1u : 0u;
        }
        const float left = std::max(0.02f, len - h.distance - through * 0.01f);
        from = exitPoint + nd * 0.003f;
        to = from + nd * left * (newSpeed / std::max(speed, 1.0f));
        p.position = to;
        if (p.pierced > 6)
            return false;
    }
    const float v = glm::length(p.velocity);
    return v > 45.0f && p.age < 3.0f && p.position.y > -60.0f;
}

} // namespace sandbox::combat
