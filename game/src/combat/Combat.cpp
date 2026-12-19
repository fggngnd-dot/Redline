#include "Combat.h"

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

} // namespace

Combat::Combat(PhysicsWorld& physics, const HumanoidRig& rig, CarSystem& cars, const std::vector<CarModelData>& carModels)
    : m_physics(physics), m_rig(rig), m_cars(cars), m_carModels(carModels),
      m_dummies(std::make_unique<TargetDummies>(physics, rig))
{
    m_slots[size_t(WeaponId::Fists)].owned = true;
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
    m_noise.recent.clear();
    m_reload = -1.0f;
    m_swing = -1.0f;
}

void Combat::give(WeaponId id, int rounds)
{
    Slot& s = m_slots[size_t(id)];
    const WeaponInfo& w = weaponInfo(id);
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
    const int rounds = s.magazine + s.spare;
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
    const WeaponInfo& w = weaponInfo(id);
    const glm::vec3 d = glm::normalize(dir);
    const Hit hit = traceBullet(muzzle, d, w.range);
    ShotEvent shot;
    shot.weapon = id;
    shot.muzzle = muzzle;
    shot.end = hit.hit ? hit.point : muzzle + d * w.range;
    shot.hit = hit.hit;
    m_shots.push_back(shot);
    if (hit.hit)
        applyHit(hit, d, w, id, false);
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
    const WeaponInfo& w = weaponInfo(m_current);
    if (w.reloadsByShell)
        return std::fmod(m_reload, w.reloadSeconds) / w.reloadSeconds;
    return std::clamp(m_reload / w.reloadSeconds, 0.0f, 1.0f);
}

float Combat::spreadDegrees() const
{
    const WeaponInfo& w = weaponInfo(m_current);
    if (!isFirearm(m_current))
        return 0.0f;
    float s = (m_aimHeld ? w.spreadAimed : w.spreadHip) + m_bloom + bodySpread;
    s += std::min(m_moving * 0.45f, 2.5f);
    if (m_inCar)
        s += 1.2f;
    return s;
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
    const WeaponInfo& w = weaponInfo(m_current);
    Slot& s = m_slots[size_t(m_current)];
    if (!isFirearm(m_current) || m_reload >= 0.0f || s.spare <= 0 || s.magazine >= w.magazine)
        return;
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
    if (playerCar && (input.aim || input.fire) && !weaponInfo(m_switch > 0.0f ? m_pending : m_current).usableInCar) {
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
    const WeaponInfo& w = weaponInfo(m_current);
    Slot& slot = m_slots[size_t(m_current)];
    if (input.reload)
        startReload();
    if (m_reload >= 0.0f) {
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
    m_aimOnPerson = aimHit.hit && (aimHit.dummy != SIZE_MAX || aimHit.person != 0) && isFirearm(m_current);

    // The arms and the body's facing.
    const bool firearm = isFirearm(m_current);
    m_hold.style = w.hold;
    m_hold.muzzle = w.muzzle;
    m_hold.aiming = firearm ? (m_aimHeld || m_fireHeld || m_raisedFor > 0.0f) : (m_aimHeld && m_current == WeaponId::Fists);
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
    const WeaponInfo& w = weaponInfo(m_current);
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

Combat::Hit Combat::traceBullet(const glm::vec3& from, const glm::vec3& dir, float range) const
{
    Hit best;
    float bestDist = range;
    const RayHit ph = m_physics.castBullet(from, from + dir * range, m_ignore);
    if (ph.hit) {
        best.hit = true;
        best.distance = bestDist = ph.fraction * range;
        best.point = ph.point;
        best.normal = ph.normal;
        best.body = ph.body;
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

void Combat::applyHit(const Hit& hit, const glm::vec3& dir, const WeaponInfo& w, WeaponId id, bool melee)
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
        const glm::vec3 push = dir * w.push + (melee ? glm::vec3(0.0f, w.push * 0.25f, 0.0f) : glm::vec3(0.0f));
        ev.killed = m_dummies->hit(hit.dummy, hit.bone, w.damage, push, hit.point, melee);
        m_sinceHit = 0.0f;
        m_lastHitKilled = ev.killed;
    } else if (hit.person != 0 && m_targets) {
        ev.surface = Surface::Flesh;
        const glm::vec3 push = dir * w.push + (melee ? glm::vec3(0.0f, w.push * 0.25f, 0.0f) : glm::vec3(0.0f));
        ev.killed = m_targets->hit(hit.person, hit.bone, w.damage, push, hit.point, melee);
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
        bi.AddImpulse(car.vehicle->body(), toJolt(dir * w.push * 3.0f), toJolt(hit.point));
    } else if (!hit.body.IsInvalid() && bi.GetMotionType(hit.body) == JPH::EMotionType::Dynamic) {
        ev.surface = Surface::Prop;
        bi.AddImpulse(hit.body, toJolt(dir * w.push), toJolt(hit.point));
    } else {
        ev.surface = Surface::World;
    }
    m_impacts.push_back(ev);
}

void Combat::fire(Player& player, const Car* playerCar)
{
    const WeaponInfo& w = weaponInfo(m_current);
    Slot& slot = m_slots[size_t(m_current)];
    glm::vec3 gunForward;
    const glm::vec3 muzzle = muzzlePosition(player, playerCar, gunForward);
    glm::vec3 aimDir = m_aimPoint - muzzle;
    aimDir = glm::length(aimDir) > 0.5f ? glm::normalize(aimDir) : m_cameraDir;
    if (glm::dot(aimDir, m_cameraDir) < 0.2f)
        aimDir = m_cameraDir; // the target is behind the muzzle (pressed against a wall): shoot where the camera looks
    const float spread = spreadDegrees();
    glm::vec3 firstEnd = muzzle + aimDir * w.range;
    for (int p = 0; p < w.pellets; ++p) {
        const glm::vec3 d = inCone(aimDir, spread, randomUnit(), randomUnit());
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
        const Hit hit = traceBullet(muzzle, d, w.range);
        ShotEvent shot;
        shot.weapon = m_current;
        shot.muzzle = muzzle;
        shot.end = hit.hit ? hit.point : muzzle + d * w.range;
        shot.hit = hit.hit;
        shot.fromCar = playerCar != nullptr;
        if (p == 0)
            firstEnd = shot.end;
        m_shots.push_back(shot);
        if (hit.hit)
            applyHit(hit, d, w, m_current, false);
    }
    --slot.magazine;
    m_cooldown = 60.0f / w.roundsPerMinute;
    m_bloom = std::min(m_bloom + w.spreadPerShot, w.spreadMax);
    const float steady = m_aimHeld ? 0.75f : 1.0f;
    m_recoil.x += w.recoilPitch * steady * (0.8f + 0.4f * randomUnit());
    m_recoil.y += w.recoilYaw * steady * (randomUnit() * 2.0f - 1.0f);
    m_hold.kick = 1.0f;
    player.weaponHold.kick = 1.0f;
    m_raisedFor = 1.2f;
    Gunshot g;
    g.position = muzzle;
    g.direction = aimDir;
    g.hitPoint = firstEnd;
    g.loudness = w.loudness;
    g.time = m_noise.now;
    g.weapon = w.cls;
    bump(g);
    if (slot.magazine == 0 && slot.spare > 0)
        startReload();
}

void Combat::meleeStrike(Player& player)
{
    const WeaponInfo& w = weaponInfo(m_current);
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
    const WeaponInfo& w = weaponInfo(m_current);
    Slot& slot = m_slots[size_t(m_current)];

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

void Combat::afterPhysics(const Player& player)
{
    m_dummies->afterPhysics(player.feet());
    stepArrows(1.0f / 60.0f);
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

} // namespace sandbox::combat
