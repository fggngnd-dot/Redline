#include "fight/FightSystem.h"

#include "Cars.h"
#include "CarModels.h"
#include "Player.h"
#include "timetravel/Era.h"
#include "Random.h"
#include "combat/Combat.h"
#include "gore/GoreSettings.h"

#include <redline/Log.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::fight {

using namespace redline::physics;
using combat::WeaponId;
using S = Pedestrian::State;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kGrabHold = 0.25f;      // seconds F must be held to grab (a tap shoves)
constexpr float kParryWindow = 0.18f;   // seconds after raising the guard that a block is a parry
constexpr float kSlipWindow = 0.38f;    // seconds a slip makes you hard to hit
constexpr float kCounterWindow = 0.8f;
constexpr float kDodgeCounter = 0.6f;   // seconds after a slip, duck or pull to throw back
constexpr float kCaughtFor = 1.3f;      // seconds a caught leg is held

bool catchable(MoveId m)
{
    return m == MoveId::BodyKick || m == MoveId::Teep || m == MoveId::FrontKick || m == MoveId::SpinningBackKick;
}

glm::vec3 forwardOf(float yaw) { return {std::sin(yaw), 0.0f, std::cos(yaw)}; }
float yawToward(const glm::vec3& d) { return std::atan2(d.x, d.z); }
glm::vec3 flat(const glm::vec3& v) { return {v.x, 0.0f, v.z}; }
float flatDist(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
glm::vec3 flatDir(const glm::vec3& from, const glm::vec3& to, const glm::vec3& fallback)
{
    const glm::vec3 d = flat(to - from);
    const float l = glm::length(d);
    return l > 1e-4f ? d / l : fallback;
}

bool upright(const Pedestrian& p)
{
    return p.state != S::Ragdoll && p.state != S::Down && p.state != S::GettingUp && p.state != S::Carried && !p.hidden &&
           !p.wounds.dead;
}

bool calmCivilian(const Pedestrian& p)
{
    return p.role == Pedestrian::Role::Civilian && !p.stationed && !p.hidden && !p.keep &&
           (p.state == S::Walking || p.state == S::Idle || p.state == S::WaitingToCross || p.state == S::Startled);
}

uint8_t stanceWeapon(uint8_t carried)
{
    switch (WeaponId(carried)) {
    case WeaponId::Knife: return 1;
    case WeaponId::Bat: return 2;
    case WeaponId::Pistol: return 3;
    default: return 0;
    }
}

int boneFor(Target t, uint32_t r, bool leftSide)
{
    switch (t) {
    case Target::Head: return Head;
    case Target::Body: return (r & 1u) ? Chest : Spine;
    case Target::Legs: return (r & 2u) ? (leftSide ? ThighL : ThighR) : (leftSide ? ShinL : ShinR);
    }
    return Chest;
}

// Lines people shout. Kept short: they go up as subtitles.
const char* const kSquareUp[] = {"You got a problem?", "Watch where you're going!", "You wanna go? Let's go!",
                                 "Say that again. I dare you.", "Back up, man. Back UP.", "Oh, you think you're tough?"};
const char* const kHitBack[] = {"Oh, it's ON now!", "Big mistake, pal!", "You're dead!", "Come on then!",
                                "That all you got?", "Wrong guy, buddy!"};
const char* const kGiveUp[] = {"Alright, alright! I'm done!", "Okay! Okay! Take it easy!", "I'm out, man, I'm out!",
                               "You're crazy! I'm calling the cops!"};
const char* const kArgue[] = {"You spilled my Drunkin' Donuts coffee!", "That was MY parking spot!", "Say that about the Cubbies again!",
                              "You owe me twenty bucks!", "You looking at my girl?", "That's my bike, man!"};
const char* const kArgueBack[] = {"Get outta my face!", "Make me!", "You want some of this?", "Oh, you're gonna do something?"};
const char* const kWon[] = {"Stay down!", "Shy Town, baby!", "Don't get up.", "Next time watch your mouth."};
const char* const kGunGrab[] = {"Gimme that!", "Not so tough without it, huh?", "Drop it!"};
const char* const kTieUp[] = {"C'mere!", "Where you going?", "Got you now.", "Nah, you're staying right here."};
const char* const kOnTop[] = {"Stay down!", "Not getting up, are you?", "Cover up, then!", "Who's tough now?"};
const char* const kChoking[] = {"Go to sleep.", "Shh. Shh. Sleep.", "Tap! TAP!"};
const char* const kShoved[] = {"Get OFF me!", "Back up!", "Nah. Nah!"};
const char* const kPutItDown[] = {"Put that down, man!", "You gonna use that? Come on then!", "Drop it!"};
constexpr float kDisarmRange = 9.0f; // metres: further than this even a tough guy runs

template <size_t N>
const char* pick(const char* const (&lines)[N], uint64_t r) { return lines[r % N]; }

} // namespace

FightSystem::FightSystem()
{
    m_me.id = 0;
    bodyFor(0);
}

float FightSystem::rnd()
{
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 7;
    m_rng ^= m_rng << 17;
    return float((m_rng >> 11) & 0xFFFFFF) / float(0x1000000);
}

void FightSystem::clear()
{
    m_npcs.clear();
    m_brawls.clear();
    m_pickups.clear();
    m_barks.clear();
    m_me = Fighter{};
    m_ctl = Control{};
    m_wantHold = 0;
    m_wantHoldFor = 0.0f;
    m_wantGround = 0;
    m_prompt.clear();
    m_grabDown = -1.0f;
    m_bodies.clear();
    bodyFor(0);
}

FightSystem::Fighter* FightSystem::npc(uint32_t id)
{
    for (Fighter& f : m_npcs)
        if (f.id == id)
            return &f;
    return nullptr;
}

Temper FightSystem::temper(const Pedestrian& p) const
{
    if (p.role != Pedestrian::Role::Civilian || p.stationed)
        return Temper::Coward;
    const uint32_t r = uint32_t((p.seed >> 11) % 100u);
    return r < 38 ? Temper::Coward : r < 70 ? Temper::Average : r < 91 ? Temper::Hothead : Temper::Trained;
}

StyleId FightSystem::styleOf(const Pedestrian& p) const
{
    if (temper(p) != Temper::Trained)
        return StyleId::Street;
    return StyleId(1 + int((p.seed >> 23) % uint64_t(kStyleCount - 1)));
}

bool FightSystem::playerFighting() const
{
    return m_me.act != Act::Idle || m_me.mt >= 0.0f || m_me.guarding || m_me.target != 0;
}

float FightSystem::struggle() const
{
    if (m_me.act != Act::Struggle)
        return -1.0f;
    for (const Fighter& f : m_npcs)
        if (f.act == Act::Struggle && f.targetIsPlayer)
            return std::clamp(float(m_me.mash) / (5.0f + 3.0f * f.skill), 0.0f, 1.0f);
    return -1.0f;
}

void FightSystem::bark(uint32_t who, const std::string& line, float time)
{
    if (m_barks.size() < 8)
        m_barks.push_back({who, line, time});
}

float FightSystem::speedOf(const Fighter& f) const
{
    float s = styleInfo(f.style).speed;
    if (f.id != 0)
        s *= 0.82f + 0.3f * f.skill;
    if (f.stamina < 20.0f)
        s *= 0.78f;
    if (const FightBody* b = bodyOf(f.id)) {
        if (b->rocked > 0.0f)
            s *= 0.75f;
        s *= 0.85f + 0.15f * b->gas / 100.0f; // an empty tank: slow hands
    }
    return s;
}

float FightSystem::moveLength(const Fighter& f) const
{
    const MoveInfo& mi = moveInfo(f.move);
    return (mi.windup + mi.active + mi.recovery) / speedOf(f);
}

void FightSystem::startMove(Fighter& f, MoveId m, bool finisher, const std::string& combo)
{
    f.move = m;
    f.mt = 0.0f;
    f.landed = false;
    f.finisher = finisher;
    f.counter = f.counterWindow > 0.0f;
    f.counterWindow = 0.0f;
    f.stamina = std::max(0.0f, f.stamina - moveInfo(m).stamina);
    f.feint = false;
    if (f.id == 0) {
        // The people fighting Teo notice when he keeps throwing the same thing.
        for (Fighter& o : m_npcs)
            if (o.targetIsPlayer) {
                if (o.seenMove == m) {
                    ++o.seenRepeat;
                } else {
                    o.seenMove = m;
                    o.seenRepeat = 1;
                }
            }
    }
    // Every move burns a little of the tank too: a long fight leaves everyone slower and sloppier.
    FightBody& b = bodyFor(f.id);
    b.gas = std::max(0.0f, b.gas - moveInfo(m).stamina * 0.12f);
    if (f.id == 0 && finisher && !combo.empty()) {
        m_lastCombo = combo;
        m_lastComboTime = m_time;
    }
}

glm::vec3 FightSystem::playerChest(Context& ctx) const { return ctx.player.bones()[Chest].position; }

// --------------------------------------------------------------------------------------------
// Who's in reach

Pedestrian* FightSystem::candidateInFront(Context& ctx, float range, float cosCone) const
{
    const glm::vec3 me = ctx.player.feet();
    const glm::vec3 look = forwardOf(ctx.player.yaw());
    Pedestrian* best = nullptr;
    float bestScore = 1e9f;
    for (auto& pp : ctx.peds.people()) {
        Pedestrian& p = *pp;
        if (!upright(p) || p.stationed)
            continue;
        const float d = flatDist(p.position, me);
        if (d > range || std::abs(p.position.y - me.y) > 1.2f)
            continue;
        const glm::vec3 dir = flatDir(me, p.position, look);
        const float c = glm::dot(dir, look);
        if (c < cosCone)
            continue;
        const float score = d - c;
        if (score < bestScore) {
            bestScore = score;
            best = &p;
        }
    }
    return best;
}

FightSystem::EnvTarget FightSystem::findEnvironment(const Pedestrian& victim, Context& ctx) const
{
    return findEnvironmentAt(victim.bones[Head].position, victim.bones[Chest].position, ctx);
}

FightSystem::EnvTarget FightSystem::findEnvironmentAt(const glm::vec3& head, const glm::vec3& chest, Context& ctx) const
{
    EnvTarget best;
    float bestDist = 1e9f;
    // Cars: the nearest side of any car within reach.
    for (const auto& car : ctx.cars.cars()) {
        const CarModelData& md = ctx.carModels[size_t(car->model)];
        const glm::quat rot = car->current.rotation;
        const glm::vec3 centre = car->current.position + rot * md.center;
        const glm::vec3 local = glm::inverse(rot) * (chest - centre);
        const glm::vec3 he = md.halfExtents;
        const glm::vec3 clamped = glm::clamp(local, -he, he);
        const glm::vec3 outside = local - clamped;
        const float d = glm::length(glm::vec2(outside.x, outside.z));
        if (d > 1.6f || std::abs(local.y) > he.y + 1.2f || d < 1e-3f)
            continue;
        if (d < bestDist) {
            bestDist = d;
            best.found = true;
            best.car = car->id;
            // The top edge of that side (the bonnet, a door frame): heads go there.
            glm::vec3 contact = clamped;
            contact.y = std::min(he.y * 0.6f, local.y);
            best.point = centre + rot * contact;
            best.normal = glm::normalize(rot * glm::vec3(outside.x, 0.0f, outside.z));
            best.what = std::abs(outside.z) > std::abs(outside.x) ? "Smash onto the bonnet" : "Slam into the car door";
        }
    }
    // Walls, posts, shop fronts: rays out from the head and the chest.
    for (int i = 0; i < 12; ++i) {
        const float a = float(i) / 12.0f * 2.0f * kPi;
        const glm::vec3 dir(std::sin(a), 0.0f, std::cos(a));
        const RayHit h = ctx.physics.castRay(chest, chest + dir * 1.7f, true);
        if (!h.hit || std::abs(h.normal.y) > 0.5f)
            continue;
        const RayHit h2 = ctx.physics.castRay(head, head + dir * 1.9f, true);
        const float d = h.fraction * 1.7f;
        if (d < bestDist) {
            bestDist = d;
            best.found = true;
            best.car = 0;
            best.point = h2.hit ? h2.point : h.point + glm::vec3(0.0f, 0.3f, 0.0f);
            best.normal = glm::normalize(glm::vec3(h.normal.x, 0.0f, h.normal.z));
            best.what = h2.hit ? "Slam into the wall" : "Slam onto the ledge";
        }
    }
    return best;
}

// --------------------------------------------------------------------------------------------
// Starting fights

void FightSystem::armFighter(Fighter& f, Pedestrian& p, uint8_t weapon)
{
    p.carried = weapon;
    p.carriedRounds = WeaponId(weapon) == WeaponId::Pistol ? 12 : 0;
    f.stance.weapon = stanceWeapon(weapon);
}

bool FightSystem::tryDisarm(Pedestrian& p, const glm::vec3& playerFeet, bool aimedAt, bool gun)
{
    if (!enabled || aimedAt || p.role != Pedestrian::Role::Civilian || p.stationed || p.hidden || !upright(p) || p.inFight)
        return false;
    if (flatDist(p.position, playerFeet) > kDisarmRange)
        return false;
    const Temper t = temper(p);
    const bool tough = t == Temper::Trained || (t == Temper::Hothead && ((p.seed >> 5) & 1u) == 0u);
    if (!tough)
        return false;
    engage(p, 0, true, false);
    if (!npc(p.id))
        return false;
    bark(p.id, gun ? pick(kGunGrab, p.seed + uint64_t(m_time)) : pick(kPutItDown, p.seed + uint64_t(m_time)), m_time);
    return true;
}

void FightSystem::engage(Pedestrian& p, uint32_t target, bool targetIsPlayer, bool argueFirst)
{
    if (p.role != Pedestrian::Role::Civilian || p.hidden || p.wounds.dead)
        return;
    Fighter* f = npc(p.id);
    if (!f) {
        if (m_npcs.size() >= 24)
            return;
        Fighter nf;
        nf.id = p.id;
        nf.temper = temper(p);
        nf.style = styleOf(p);
        Random r(hashOf(p.seed, 0xF16u));
        switch (nf.temper) {
        case Temper::Coward: nf.skill = 0.15f; nf.aggression = 0.3f; nf.courage = 0.12f; break;
        case Temper::Average: nf.skill = 0.3f; nf.aggression = 0.5f; nf.courage = 0.3f; break;
        case Temper::Hothead: nf.skill = 0.4f; nf.aggression = 0.85f; nf.courage = 0.55f; break;
        case Temper::Trained: nf.skill = 0.75f; nf.aggression = 0.7f; nf.courage = 0.7f; break;
        }
        nf.skill += r.range(-0.08f, 0.08f);
        nf.circle = r.chance(0.5f) ? 1.0f : -1.0f;
        nf.stance.southpaw = (p.seed % 5) == 0;
        nf.stance.weapon = stanceWeapon(p.carried);
        nf.think = r.range(0.1f, 0.5f);
        m_npcs.push_back(nf);
        f = &m_npcs.back();
    }
    f->target = target;
    f->targetIsPlayer = targetIsPlayer;
    f->act = argueFirst ? Act::Argue : Act::Idle;
    f->argueFor = argueFirst ? 2.2f + rnd() * 1.6f : 0.0f;
    f->t = 0.0f;
    f->lastSeen = m_time;
    // Which fight: the player's, the target's, or a new one.
    int brawl = 0;
    if (targetIsPlayer) {
        for (const Brawl& b : m_brawls)
            if (b.player)
                brawl = b.id;
    } else if (Fighter* other = npc(target)) {
        brawl = other->brawl;
    }
    if (brawl == 0) {
        Brawl b;
        b.id = m_nextBrawl++;
        b.centre = p.position;
        b.player = targetIsPlayer;
        b.started = m_time;
        m_brawls.push_back(b);
        brawl = b.id;
    }
    f->brawl = brawl;
    p.inFight = true;
    p.reactIn = -1.0f;
    if (upright(p)) {
        p.state = S::Fighting;
        p.stateTime = 0.0f;
    }
    p.orders = Pedestrian::Orders{};
}


bool FightSystem::startStreetFight(PedestrianSystem& peds, const glm::vec3& near, float minDist, float radius)
{
    // Two strangers close together (not the player's business... yet).
    std::vector<Pedestrian*> pool;
    for (auto& pp : peds.people()) {
        Pedestrian& p = *pp;
        const float d = flatDist(p.position, near);
        if (calmCivilian(p) && !p.inFight && d >= minDist && d <= radius && temper(p) != Temper::Coward)
            pool.push_back(&p);
    }
    if (pool.empty())
        return false;
    std::sort(pool.begin(), pool.end(), [&](Pedestrian* a, Pedestrian* b) { return flatDist(a->position, near) < flatDist(b->position, near); });
    for (Pedestrian* a : pool) {
        Pedestrian* partner = nullptr;
        float bestD = 10.0f;
        for (auto& pp : peds.people()) {
            Pedestrian& b = *pp;
            if (&b == a || !calmCivilian(b) || b.inFight || temper(b) == Temper::Coward) // (a coward would just run)
                continue;
            const float d = flatDist(a->position, b.position);
            if (d < bestD) {
                bestD = d;
                partner = &b;
            }
        }
        if (!partner)
            continue;
        engage(*a, partner->id, false, true);
        engage(*partner, a->id, false, true);
        Fighter* fa = npc(a->id);
        Fighter* fb = npc(partner->id);
        if (!fa || !fb)
            return false;
        fb->brawl = fa->brawl;
        fa->side = 1;
        fb->side = 2;
        for (Brawl& b : m_brawls)
            if (b.id == fa->brawl)
                b.ambient = true;
        // Walk up to each other to argue.
        bark(a->id, pick(kArgue, a->seed + uint64_t(m_time)), m_time);
        bark(partner->id, pick(kArgueBack, partner->seed), m_time + 1.2f);
        redline::log::info("Street fight: two strangers squaring up");
        return true;
    }
    return false;
}

bool FightSystem::startFeudFight(Pedestrian& a, Pedestrian& b)
{
    if (!enabled || &a == &b || a.inFight || b.inFight || a.role != Pedestrian::Role::Civilian || b.role != Pedestrian::Role::Civilian ||
        !upright(a) || !upright(b))
        return false;
    engage(a, b.id, false, true);
    engage(b, a.id, false, true);
    Fighter* fa = npc(a.id);
    Fighter* fb = npc(b.id);
    if (!fa || !fb)
        return false;
    fb->brawl = fa->brawl;
    fa->side = 1;
    fb->side = 2;
    for (Brawl& br : m_brawls)
        if (br.id == fa->brawl)
            br.ambient = true; // (a street fight like any other for whoever's watching)
    redline::log::info("Street fight: a feud comes to blows");
    return true;
}

int FightSystem::startBrawl(PedestrianSystem& peds, const glm::vec3& near, int count, float radius)
{
    std::vector<Pedestrian*> pool;
    for (auto& pp : peds.people()) {
        Pedestrian& p = *pp;
        if (p.role == Pedestrian::Role::Civilian && !p.stationed && !p.hidden && !p.keep && upright(p) && !p.inFight &&
            flatDist(p.position, near) <= radius)
            pool.push_back(&p);
    }
    std::sort(pool.begin(), pool.end(), [&](Pedestrian* a, Pedestrian* b) { return flatDist(a->position, near) < flatDist(b->position, near); });
    if (int(pool.size()) > count)
        pool.resize(size_t(count));
    if (pool.size() < 2)
        return 0;
    Brawl b;
    b.id = m_nextBrawl++;
    b.centre = near;
    b.started = m_time;
    m_brawls.push_back(b);
    int n = 0;
    for (size_t i = 0; i < pool.size(); ++i) {
        Pedestrian& p = *pool[i];
        const bool atPlayer = rnd() < 0.35f;
        const uint32_t foe = pool[(i + 1) % pool.size()]->id;
        engage(p, atPlayer ? 0 : foe, atPlayer, false);
        if (Fighter* f = npc(p.id)) {
            f->brawl = b.id;
            f->side = atPlayer ? 0 : 1 + int(i % 2);
            f->aggression = std::max(f->aggression, 0.7f);
            f->courage = std::max(f->courage, 0.45f);
            ++n;
        }
        if (atPlayer)
            for (Brawl& br : m_brawls)
                if (br.id == b.id)
                    br.player = true;
    }
    bark(pool[0]->id, "BAR FIIIGHT!", m_time);
    redline::log::info("Brawl: " + std::to_string(n) + " people");
    return n;
}

bool FightSystem::pickFightWithPlayer(PedestrianSystem& peds, const glm::vec3& near, uint8_t weapon, float radius)
{
    Pedestrian* best = nullptr;
    float bestD = radius;
    for (auto& pp : peds.people()) {
        Pedestrian& p = *pp;
        if (!calmCivilian(p) || p.inFight)
            continue;
        const float d = flatDist(p.position, near);
        if (d < bestD && d > 2.0f) {
            bestD = d;
            best = &p;
        }
    }
    if (!best)
        return false;
    engage(*best, 0, true, weapon == 0);
    Fighter* f = npc(best->id);
    if (!f)
        return false;
    f->temper = Temper::Hothead;
    f->courage = 0.6f;
    f->aggression = 0.85f;
    if (weapon != 0)
        armFighter(*f, *best, weapon);
    bark(best->id, weapon == uint8_t(WeaponId::Pistol) ? "Gimme your wallet! NOW!" : pick(kSquareUp, best->seed + uint64_t(m_time)), m_time);
    return true;
}

void FightSystem::wakeTemper(Pedestrian& p, Context& ctx, bool hitHard)
{
    if (p.inFight || p.role != Pedestrian::Role::Civilian || p.stationed || p.wounds.dead || !p.wounds.conscious())
        return;
    Random r(hashOf(p.seed, uint64_t(m_time * 10.0f)));
    const Temper t = temper(p);
    const float chance = t == Temper::Coward ? 0.0f : t == Temper::Average ? (hitHard ? 0.25f : 0.45f)
                       : t == Temper::Hothead ? 0.85f : 1.0f;
    if (r.chance(chance)) {
        engage(p, 0, true, false);
        bark(p.id, pick(kHitBack, p.seed + uint64_t(m_time)), m_time);
        // Their friends might wade in too.
        for (auto& pp : ctx.peds.people()) {
            Pedestrian& o = *pp;
            if (&o == &p || !calmCivilian(o) || o.inFight || flatDist(o.position, p.position) > 6.0f)
                continue;
            if (temper(o) == Temper::Hothead && Random(hashOf(o.seed, p.id)).chance(0.25f))
                engage(o, 0, true, false);
        }
    }
}

void FightSystem::stepBumps(Context& ctx)
{
    for (uint32_t id : ctx.peds.takeBumped()) {
        Pedestrian* p = ctx.peds.find(id);
        if (!p || p->inFight || !calmCivilian(*p) || id == m_lastBumpBark)
            continue;
        m_lastBumpBark = id;
        const Temper t = temper(*p);
        if (t == Temper::Hothead || (t == Temper::Trained && rnd() < 0.4f)) {
            engage(*p, 0, true, true);
            bark(id, pick(kSquareUp, p->seed + uint64_t(m_time)), m_time);
        } else if (rnd() < 0.5f) {
            bark(id, "Hey! Watch it!", m_time);
        }
    }
}

// --------------------------------------------------------------------------------------------
// The step

void FightSystem::step(const FightInput& input, Context& ctx, float dt, FightEvents& out)
{
    m_time = ctx.time;
    if (!enabled) {
        ctx.combat.externalMelee = false;
        ctx.player.fightStance.mode = Stance::Mode::Off;
        return;
    }
    stepBumps(ctx);
    stepPlayer(input, ctx, dt, out);
    stepControl(input, ctx, dt, out);
    stepBodies(ctx, dt);

    // Everyone else in a fight.
    for (size_t i = 0; i < m_npcs.size();) {
        Fighter& f = m_npcs[i];
        Pedestrian* p = ctx.peds.find(f.id);
        if (!p) {
            if (m_me.holding == f.id && !m_me.holdingPlayer)
                release(m_me, ctx);
            m_npcs.erase(m_npcs.begin() + std::ptrdiff_t(i));
            continue;
        }
        stepNpc(f, *p, ctx, dt, out);
        if (!p->inFight) {
            if (m_me.holding == f.id)
                release(m_me, ctx);
            m_npcs.erase(m_npcs.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }

    // Officers who go down drop their pistols.
    for (auto& pp : ctx.peds.people()) {
        Pedestrian& p = *pp;
        if (p.role != Pedestrian::Role::Officer || p.disarmed || p.hidden)
            continue;
        const bool down = p.state == S::Down || p.wounds.dead || !p.wounds.conscious() ||
                          (p.state == S::Ragdoll && p.active && p.active->mode() == motion::ActiveRagdoll::Mode::Falling);
        if (!down || flatDist(p.position, ctx.player.feet()) > 80.0f)
            continue;
        if (p.orders.action == Pedestrian::Action::AimPistol || p.orders.action == Pedestrian::Action::PistolLow ||
            p.state == S::Down || p.wounds.dead) {
            p.disarmed = true;
            const glm::vec3 hand = p.bones[ForeArmR].position + p.bones[ForeArmR].rotation * glm::vec3(0, -0.36f, 0);
            dropWeapon(uint8_t(WeaponId::Pistol), 15, hand, glm::vec3(rnd() - 0.5f, 1.5f, rnd() - 0.5f));
        }
    }

    stepCrowds(ctx, dt);
    stepAmbient(ctx, dt);
}

void FightSystem::stepBodies(Context& ctx, float dt)
{
    for (auto it = m_bodies.begin(); it != m_bodies.end();) {
        if (it->first == 0) {
            ++it;
            continue;
        }
        FightBody& b = it->second;
        Pedestrian* p = ctx.peds.find(it->first);
        if (!p || p->wounds.dead || (!p->inFight && m_time - b.lastHit > 90.0f)) {
            it = m_bodies.erase(it);
            continue;
        }
        const bool feetSet = upright(*p) && glm::length(p->velocity) < 1.5f;
        b.recover(dt, feetSet);
        if (b.foldIn >= 0.0f) {
            b.foldIn -= dt;
            if (b.foldIn < 0.0f && upright(*p)) {
                // The liver shot catches up with them: down on a knee, curled round it, still awake.
                ctx.peds.injure(*p, glm::vec3(0.0f, -0.3f, 0.0f), std::max(p->injury, 0.25f));
                if (p->active)
                    p->active->setStayDown(5.0f + 4.0f * float(hashOf(p->seed, 7) % 1000u) / 1000.0f);
                if (Fighter* f = npc(p->id))
                    f->stun = std::max(f->stun, 2.0f);
                bark(p->id, (p->seed & 1u) ? "Ugh... my side..." : "Can't... breathe...", m_time);
                if (m_me.target == p->id) {
                    m_lastCombo = "Liver shot";
                    m_lastComboTime = m_time;
                }
            }
        }
        ++it;
    }
}

void FightSystem::stepAmbient(Context& ctx, float dt)
{
    m_nextAmbient -= dt;
    if (m_nextAmbient > 0.0f)
        return;
    m_nextAmbient = ambientEvery * (0.6f + 0.8f * rnd());
    if (!ambient)
        return;
    for (const Brawl& b : m_brawls)
        if (b.ambient)
            return;
    if (ctx.playerOnFoot)
        startStreetFight(ctx.peds, ctx.player.feet(), 12.0f, 55.0f);
}

void FightSystem::stepCrowds(Context& ctx, float dt)
{
    (void)dt;
    // Each fight's middle, and whether anyone's still in it.
    for (size_t i = 0; i < m_brawls.size();) {
        Brawl& b = m_brawls[i];
        glm::vec3 sum(0.0f);
        int n = 0;
        bool fighting = false;
        for (const Fighter& f : m_npcs)
            if (f.brawl == b.id) {
                if (const Pedestrian* p = ctx.peds.find(f.id)) {
                    sum += p->position;
                    ++n;
                    if (f.act != Act::Argue)
                        fighting = true;
                }
            }
        if (n == 0 && !(b.player && m_me.target != 0)) {
            // Over: the crowd goes back to their day.
            for (uint32_t id : b.crowd)
                if (Pedestrian* w = ctx.peds.find(id))
                    if (w->state == S::Watching) {
                        w->state = S::Startled;
                        w->stateTime = 1.5f;
                        w->stance.mode = Stance::Mode::Off;
                    }
            m_brawls.erase(m_brawls.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (n > 0)
            b.centre = sum / float(n);
        // Gather a crowd once the punches start (not round the player when they're the one swinging: people run from that).
        if (fighting && b.ambient && b.crowd.size() < 7 && std::fmod(m_time, 1.0f) < dt + 1e-4f) {
            for (auto& pp : ctx.peds.people()) {
                Pedestrian& w = *pp;
                if (b.crowd.size() >= 7)
                    break;
                if (!calmCivilian(w) || w.inFight || flatDist(w.position, b.centre) > 24.0f)
                    continue;
                if (temper(w) == Temper::Coward && (w.seed & 1u))
                    continue;
                w.state = S::Watching;
                w.stateTime = 0.0f;
                Random r(hashOf(w.seed, uint64_t(b.id)));
                const glm::vec3 from = flatDir(b.centre, w.position, glm::vec3(1, 0, 0));
                const glm::vec3 spot = b.centre + from * r.range(4.0f, 6.0f);
                w.orders = Pedestrian::Orders{};
                w.orders.goal = {spot.x, spot.z};
                w.orders.hasGoal = true;
                w.orders.speed = 1.7f;
                w.orders.arriveWithin = 0.6f;
                w.orders.hasFace = true;
                w.orders.face = b.centre + glm::vec3(0.0f, 1.2f, 0.0f);
                w.stance = Stance{};
                w.stance.mode = r.chance(0.4f) && era::filming(ctx.peds.year()) ? Stance::Mode::Film : r.chance(0.6f) ? Stance::Mode::Cheer : Stance::Mode::Off;
                b.crowd.push_back(w.id);
            }
        }
        for (uint32_t id : b.crowd)
            if (Pedestrian* w = ctx.peds.find(id))
                if (w->state == S::Watching) {
                    w->orders.face = b.centre + glm::vec3(0.0f, 1.2f, 0.0f);
                    w->stance.time += dt;
                }
        ++i;
    }
}

// --------------------------------------------------------------------------------------------
// The player

void FightSystem::stepPlayer(const FightInput& in, Context& ctx, float dt, FightEvents& out)
{
    Player& pl = ctx.player;
    Fighter& me = m_me;
    m_prompt.clear();
    m_env = EnvTarget{};
    const WeaponId cur = ctx.combat.current();
    const bool fists = cur == WeaponId::Fists;
    const bool melee = fists || cur == WeaponId::Knife || cur == WeaponId::Bat;
    const bool gunInHand = !melee;
    ctx.combat.externalMelee = melee;
    pl.fightDrive = glm::vec3(0.0f);
    pl.fightRooted = false;
    me.style = m_style;

    // Knocked flat with something in your hands: it might go flying.
    const bool down = pl.state() == Player::State::Ragdoll;
    if (down && !m_wasDown && cur != WeaponId::Fists && ctx.playerOnFoot) {
        const bool falling = pl.activeRagdoll().mode() != motion::ActiveRagdoll::Mode::Balancing;
        if (falling || rnd() < 0.25f) {
            if (rnd() < (combat::isFirearm(cur) ? 0.35f : 0.5f)) {
                const int rounds = ctx.combat.take(cur);
                const glm::vec3 hand = pl.bones()[ForeArmR].position + pl.bones()[ForeArmR].rotation * glm::vec3(0, -0.36f, 0);
                dropWeapon(uint8_t(cur), rounds, hand, pl.velocity() + glm::vec3(rnd() * 2.0f - 1.0f, 2.0f, rnd() * 2.0f - 1.0f));
                out.messages.push_back(std::string("Dropped the ") + combat::weaponInfo(cur).name);
            }
        }
    }
    m_wasDown = down;

    if (!ctx.playerOnFoot || pl.state() != Player::State::OnFoot) {
        if (me.holding != 0)
            release(me, ctx);
        me.act = Act::Idle;
        me.mt = -1.0f;
        me.guarding = false;
        me.stance.mode = Stance::Mode::Off;
        pl.fightStance = me.stance;
        m_grabDown = -1.0f;
        me.target = 0;
        return;
    }
    if (in.nextStyle) {
        m_style = StyleId((int(m_style) + 1) % kStyleCount);
        me.style = m_style;
        me.presses.clear();
        out.messages.push_back(std::string("Fighting style: ") + styleInfo(m_style).name + ". " + styleInfo(m_style).blurb);
    }
    const StyleInfo& style = styleInfo(m_style);
    if (m_wantGround != 0) {
        // (tests) put him on top of them
        if (Pedestrian* v = ctx.peds.find(m_wantGround)) {
            if (v->state != S::Ragdoll)
                ctx.peds.injure(*v, glm::vec3(0.0f, -0.5f, 0.0f), std::max(v->injury, 0.05f));
            if (me.holding != 0)
                release(me, ctx);
            me.act = Act::Ground;
            me.holding = v->id;
            me.t = 0.0f;
            me.mt = -1.0f;
            if (v->active)
                v->active->setStayDown(30.0f);
            v->inFight = true;
            m_gpos = m_wantGroundPos;
            m_gpass = 0.0f;
            m_gnext = 1.2f;
        }
        m_wantGround = 0;
    }

    // Timers.
    me.t += dt;
    me.stun = std::max(0.0f, me.stun - dt);
    me.counterWindow = std::max(0.0f, me.counterWindow - dt);
    me.comboWindow = std::max(0.0f, me.comboWindow - dt);
    if (me.comboWindow <= 0.0f && me.mt < 0.0f)
        me.presses.clear();
    FightBody& body = bodyFor(0);
    if (me.mt < 0.0f && !me.guarding)
        me.stamina = std::min(std::max(body.gas, 25.0f), me.stamina + dt * 16.0f * body.breathing());
    if (m_time - m_lastLanded > 2.5f)
        m_streak = 0;
    // Teo's body: balance back when his feet are set, legs that limp, a liver shot that folds him.
    body.recover(dt, me.mt < 0.0f && glm::length(flat(pl.velocity())) < 1.5f);
    if (m_time - m_lastFighting > 8.0f && body.chinWear > 0.0f)
        body.endFight();
    if (m_time - m_lastFighting > 8.0f)
        body.gas = std::min(100.0f, body.gas + dt * 1.5f);
    pl.body.speed *= body.footwork();
    if (body.legs() < 0.8f) {
        pl.body.limp = std::max(pl.body.limp, std::min(1.0f, (1.0f - body.legs()) * 1.6f));
        pl.body.limpLeft = body.leg[0] >= body.leg[1] ? !me.stance.southpaw : me.stance.southpaw;
    }
    if (body.legs() < 0.5f)
        pl.body.canSprint = false;
    if (body.foldIn >= 0.0f) {
        body.foldIn -= dt;
        if (body.foldIn < 0.0f && pl.state() == Player::State::OnFoot) {
            // On top of someone on the ground he's down on his knees already: it winds him there instead of
            // dropping him off them (a body shot from their guard did that just as he came up into the mount,
            // and the ragdoll lying beside them couldn't get up: FightChecks "and back on his feet" on Windows).
            if (me.act == Act::Ground)
                me.stamina = std::max(0.0f, me.stamina - 30.0f);
            else
                pl.knockDown(glm::vec3(0.0f, 0.4f, 0.0f));
            me.stun = std::max(me.stun, 2.0f);
            m_lastCombo = "Liver shot";
            m_lastComboTime = m_time;
        }
    }
    if (me.checkT >= 0.0f) {
        me.checkT += dt;
        if (me.checkT > 0.55f)
            me.checkT = -1.0f;
    }
    me.caught = std::max(0.0f, me.caught - dt);
    if (me.legCaught > 0.0f) {
        me.legCaught = std::max(0.0f, me.legCaught - dt);
        me.stun = std::max(me.stun, me.legCaught); // hopping: nothing to do but try to stay up
    }
    if (me.caught > 0.0f) {
        // Hold them by the leg, at arm's length.
        if (Pedestrian* held = ctx.peds.find(me.caughtId)) {
            const Fighter* hf = npc(held->id);
            if (!hf || hf->legCaught <= 0.0f || !upright(*held))
                me.caught = 0.0f;
        } else {
            me.caught = 0.0f;
        }
    }

    // Someone has hold of him standing: stepControl runs it (hand fighting, knees, breaking free).
    if (m_ctl.hold == Hold::Clinch || m_ctl.hold == Hold::Pinned) {
        if (me.holding != 0)
            release(me, ctx);
        me.act = Act::Held;
        me.mt = -1.0f;
        me.guarding = false;
        me.stance.mode = Stance::Mode::Clinch;
        me.stance.reach = glm::vec3(0.0f, 1.3f, 0.45f);
        me.stance.moveTime = -1.0f;
        me.stance.shake = m_ctl.position > 60.0f ? 0.6f : 0.25f;
        pl.fightStance = me.stance;
        me.target = m_ctl.by;
        return;
    }
    if (me.act == Act::Held)
        me.act = Act::Idle;

    // Who we're squaring up to: someone fighting us, or whoever's in front within a few steps.
    const glm::vec3 feet = pl.feet();
    const glm::vec3 camFwd(std::sin(in.cameraYaw), 0.0f, -std::cos(in.cameraYaw));
    Pedestrian* target = nullptr;
    {
        float best = 1e9f;
        for (auto& pp : ctx.peds.people()) {
            Pedestrian& p = *pp;
            if (!upright(p) || p.state == S::Watching)
                continue;
            const float d = flatDist(p.position, feet);
            if (d > 5.0f)
                continue;
            const Fighter* f = npc(p.id);
            const bool hostile = f && f->targetIsPlayer;
            const float c = glm::dot(flatDir(feet, p.position, camFwd), camFwd);
            if (!hostile && (d > 2.6f || c < 0.4f))
                continue;
            const float score = d - c * 1.5f - (hostile ? 1.0f : 0.0f);
            if (score < best) {
                best = score;
                target = &p;
            }
        }
    }
    if (me.holding != 0 && !me.holdingPlayer)
        target = ctx.peds.find(me.holding);
    me.target = target ? target->id : 0;
    const bool squaredUp = target && (in.guard || me.mt >= 0.0f || (npc(target->id) && npc(target->id)->targetIsPlayer));

    // --- Holding someone (the clinch) ------------------------------------------
    if (me.act == Act::Clinch || me.act == Act::Slam) {
        Pedestrian* v = ctx.peds.find(me.holding);
        Fighter* vf = v ? npc(v->id) : nullptr;
        if (!v || !vf || !upright(*v)) {
            release(me, ctx);
        } else {
            pl.fightRooted = true;
            const glm::vec3 fwd = forwardOf(pl.yaw());
            if (me.act == Act::Slam) {
                // Run them into it, head first.
                const float t = me.t / 0.55f;
                const glm::vec3 stand = me.slamPoint + me.slamNormal * 0.32f;
                const glm::vec3 vFeet(stand.x, v->position.y, stand.z);
                v->position = glm::mix(me.slamFrom, vFeet, std::min(1.0f, t));
                v->yaw = yawToward(-me.slamNormal);
                pl.aimYaw = yawToward(flat(v->position - feet));
                pl.weaponHold.aiming = true;
                const glm::vec3 behind = v->position + me.slamNormal * 0.62f;
                pl.fightDrive = flat(behind - feet) * 6.0f;
                pl.fightRooted = false;
                me.stance.mode = Stance::Mode::Clinch;
                if (t >= 1.0f) {
                    // Impact.
                    const glm::vec3 point = me.slamPoint;
                    const glm::vec3 impulse = -me.slamNormal * 170.0f + glm::vec3(0.0f, -30.0f, 0.0f);
                    v->held = false;
                    v->hurtByPlayer = true;
                    const bool killed = ctx.peds.wound(*v, Head, damage::Cause::Blunt, 2.1f * style.power, impulse, point);
                    v->wounds.consciousness = std::min(v->wounds.consciousness, 0.05f);
                    v->injury = std::max(v->injury, 0.85f);
                    if (v->state != S::Ragdoll)
                        ctx.peds.injure(*v, -me.slamNormal * 1.5f + glm::vec3(0.0f, -1.0f, 0.0f), 0.9f);
                    if (gore::bloodShown()) {
                        damage::BloodEvent e;
                        e.kind = damage::BloodEvent::Kind::Blunt;
                        e.point = point;
                        e.direction = me.slamNormal;
                        e.amount = 0.6f;
                        e.person = v->id;
                        ctx.peds.addBloodEvent(e);
                    }
                    combat::ImpactEvent ev;
                    ev.melee = true;
                    ev.weapon = WeaponId::Bat; // a heavy thud
                    ev.point = point;
                    ev.normal = me.slamNormal;
                    ev.direction = -me.slamNormal;
                    ev.surface = combat::Surface::World;
                    ev.killed = killed;
                    if (me.slamCar != 0) {
                        for (const auto& car : ctx.cars.cars())
                            if (car->id == me.slamCar) {
                                ctx.combat.dentCar(*car, point, me.slamNormal, 0.045f, 0.28f);
                                ev.surface = combat::Surface::CarBody;
                                ev.carId = car->id;
                                const glm::quat inv = glm::inverse(car->current.rotation);
                                ev.carPoint = inv * (point - car->current.position);
                                ev.carNormal = inv * me.slamNormal;
                            }
                    }
                    ctx.combat.pushImpact(ev);
                    combat::Gunshot g;
                    g.position = point;
                    g.hitPoint = point;
                    g.loudness = 14.0f;
                    g.time = ctx.combat.noise().now;
                    g.weapon = combat::WeaponClass::Melee;
                    ctx.combat.makeNoise(g);
                    Disturbance d;
                    d.kind = Disturbance::Kind::PersonHit;
                    d.position = point;
                    d.radius = 22.0f;
                    d.crime = true;
                    d.what = me.slamCar ? "someone's head smashed into a car" : "someone's head smashed into a wall";
                    out.disturbances.push_back(d);
                    m_lastCombo = me.slamCar ? "Car slam" : "Wall slam";
                    m_lastComboTime = m_time;
                    ++m_streak;
                    m_lastLanded = m_time;
                    redline::log::info("Environmental takedown: " + m_lastCombo);
                    vf->act = Act::Idle;
                    me.holding = 0;
                    me.act = Act::Idle;
                    me.mt = -1.0f;
                    me.t = 0.0f;
                    if (!v->wounds.conscious())
                        v->inFight = false;
                }
            } else {
                // Hold them in front, facing us, bent over.
                const glm::vec3 spot = feet + fwd * 0.62f;
                v->position = glm::vec3(spot.x, v->position.y, spot.z);
                v->velocity = glm::vec2(0.0f);
                v->yaw = pl.yaw() + kPi;
                v->held = true;
                vf->act = Act::Held;
                vf->heldByPlayer = true;
                me.holdTime += dt;
                me.stance.mode = Stance::Mode::Clinch;
                me.stance.reach = glm::vec3(0.0f, 1.32f, 0.5f);
                m_env = findEnvironment(*v, ctx);
                m_prompt = m_env.found ? "F  " + m_env.what + "    Z  Throw    LMB  Knees" : "Z  Throw    LMB  Knees    F  Let go";
                // They wriggle free eventually (sooner if they're good at this).
                const float breakAt = 3.0f + 4.0f * (style.grappling - styleInfo(vf->style).grappling * vf->skill);
                if (me.holdTime > std::max(1.6f, breakAt) && me.mt < 0.0f) {
                    release(me, ctx);
                    motion::Hit h;
                    h.kind = motion::Hit::Kind::Push;
                    h.bone = Chest;
                    h.impulse = fwd * -45.0f;
                    pl.stagger(h);
                    bark(v->id, "Get OFF me!", m_time);
                } else if (in.grab && me.mt < 0.0f) {
                    if (m_env.found) {
                        me.act = Act::Slam;
                        me.t = 0.0f;
                        me.slamPoint = m_env.point;
                        me.slamNormal = m_env.normal;
                        me.slamCar = m_env.car;
                        me.slamFrom = v->position;
                    } else {
                        release(me, ctx);
                        startMove(me, MoveId::Shove, false, "");
                    }
                } else if (in.strike && me.mt < 0.0f) {
                    startMove(me, style.clinchStrike, false, "");
                } else if (in.kick && me.mt < 0.0f) {
                    startMove(me, style.throwMove, true, moveInfo(style.throwMove).name);
                }
            }
        }
    }

    // --- On the ground on top of someone ------------------------------------------
    if (me.act == Act::Ground) {
        Pedestrian* v = ctx.peds.find(me.holding);
        Fighter* vf = v ? npc(v->id) : nullptr;
        const bool stillDown = v && (v->state == S::Ragdoll || v->state == S::Down) && !v->wounds.dead;
        auto getOff = [&](float stayDown) {
            if (v && v->active)
                v->active->setStayDown(stayDown);
            me.act = Act::Idle;
            me.holding = 0;
            me.mt = -1.0f;
            me.stance.mode = Stance::Mode::Stand;
        };
        if (!stillDown || me.t > 40.0f || in.dodge) {
            getOff(v ? 1.5f + 4.0f * v->injury : 0.0f);
        } else {
            pl.fightRooted = true;
            if (v->active)
                v->active->setStayDown(30.0f); // pinned
            const glm::vec3 head = v->bones[Head].position;
            pl.aimYaw = yawToward(flat(head - feet));
            pl.weaponHold.aiming = true;
            const glm::quat inv = glm::inverse(glm::angleAxis(pl.yaw(), glm::vec3(0, 1, 0)));
            me.stance.mode = me.move == MoveId::Choke && me.mt >= 0.0f ? Stance::Mode::Choke : Stance::Mode::Ground;
            me.stance.reach = inv * (head - feet);
            me.stance.reach.y = std::max(me.stance.reach.y, 0.15f);
            me.stance.shake = me.move == MoveId::Choke || me.move == MoveId::Armbar ? 1.0f : 0.0f;
            const bool conscious = v->wounds.conscious();
            const float vGrap = vf && conscious ? styleInfo(vf->style).grappling * (0.5f + vf->skill) : 0.0f;
            const float gas = std::clamp(me.stamina / 40.0f, 0.25f, 1.0f);

            // F: pass to the next rung (they fight it: grapplers hard, a dazed civilian hardly at all).
            if (in.grab && me.mt < 0.0f && m_gpos != GroundPos::Back && me.stamina > 4.0f) {
                m_gpass += 34.0f * style.grappling * gas / (0.6f + 0.6f * vGrap);
                me.stamina = std::max(0.0f, me.stamina - 7.0f);
                if (m_gpass >= 100.0f) {
                    m_gpos = GroundPos(int(m_gpos) + 1);
                    m_gpass = 0.0f;
                    m_gnext = std::max(m_gnext, 0.8f);
                    ++m_stats.passes;
                    m_lastCombo = groundName(m_gpos);
                    m_lastComboTime = m_time;
                }
            }
            // Them, underneath: shrimp back to guard, sweep from guard or half guard, or wriggle.
            if (vGrap > 0.0f) {
                m_gpass = std::max(0.0f, m_gpass - dt * 6.0f * vGrap);
                m_gnext -= dt;
                if (m_gnext <= 0.0f && me.mt < 0.0f) {
                    m_gnext = (1.1f + 0.8f * rnd()) / std::max(0.4f, styleInfo(vf->style).speed);
                    const float tired = me.stamina < 20.0f ? 1.5f : 1.0f;
                    if ((m_gpos == GroundPos::Guard || m_gpos == GroundPos::HalfGuard) &&
                        rnd() < 0.16f * vGrap * tired * (m_gpos == GroundPos::Guard ? 1.0f : 0.7f)) {
                        // Swept: he's on his back, they come up on top.
                        const uint32_t vid = v->id;
                        getOff(0.0f);
                        pl.knockDown(glm::vec3(rnd() - 0.5f, 0.8f, rnd() - 0.5f));
                        ++m_stats.sweptTeo;
                        m_lastCombo = "Swept!";
                        m_lastComboTime = m_time;
                        if (styleInfo(vf->style).takesYouDown || vf->temper != Temper::Coward) {
                            m_wantHold = vid;
                            m_wantHoldKind = Hold::Mounted;
                            m_wantHoldFor = 4.0f;
                        }
                        bark(vid, "Who's on top now?", m_time);
                        return;
                    } else if (m_gpos != GroundPos::Guard && m_gpos != GroundPos::Back && rnd() < 0.22f * vGrap * tired) {
                        // Hip escape: back down a rung.
                        m_gpos = GroundPos(int(m_gpos) - 1);
                        m_gpass = 0.0f;
                        ++m_stats.lostPosition;
                        m_lastCombo = std::string("They got back to ") + groundName(m_gpos);
                        m_lastComboTime = m_time;
                    }
                }
            }
            const bool canSub = (style.submission == MoveId::Choke && (m_gpos == GroundPos::Back || m_gpos == GroundPos::Mount)) ||
                                (style.submission == MoveId::Armbar && (m_gpos == GroundPos::Mount || m_gpos == GroundPos::SideControl)) ||
                                (style.submission != MoveId::Choke && style.submission != MoveId::Armbar);
            m_prompt = std::string(groundName(m_gpos)) + ":   LMB  " + moveInfo(style.groundStrike).name +
                       (m_gpos != GroundPos::Back ? "    F  Pass" : "") +
                       (canSub ? std::string("    Z  ") + moveInfo(style.submission).name
                               : std::string("    (") + moveInfo(style.submission).name +
                                     (style.submission == MoveId::Choke ? " from the mount or back)" : " from side control or the mount)")) +
                       "    Space  Stand up";
            if (me.mt < 0.0f && in.strike)
                startMove(me, style.groundStrike, false, "");
            else if (me.mt < 0.0f && in.kick && canSub)
                startMove(me, style.submission, true, moveInfo(style.submission).name);
        }
    }

    // --- Struggling over a weapon --------------------------------------------------
    if (me.act == Act::Struggle) {
        pl.fightRooted = true;
        bool theirs = false;
        for (const Fighter& f : m_npcs)
            if (f.act == Act::Struggle && f.targetIsPlayer && !f.struggleForMine)
                theirs = true;
        if (in.strike || in.grab)
            ++me.mash;
        if (in.kick)
            me.mash += 2; // a knee while both hands are on the gun: it loosens their grip (the A in RCAT)
        me.stance.mode = Stance::Mode::Struggle;
        me.stance.shake = 1.0f;
        me.stance.reach = glm::vec3(0.0f, 1.15f, 0.42f);
        m_prompt = theirs ? "Mash LMB  Control the gun (muzzle off you)    Z  Knee them" : "Mash LMB  Keep hold of it!    Z  Knee them";
        // (the NPC side resolves it: stepNpc)
        bool any = false;
        for (const Fighter& f : m_npcs)
            if (f.act == Act::Struggle && f.targetIsPlayer)
                any = true;
        if (!any)
            me.act = Act::Idle;
    }

    // --- Free: guard, slip, strike, kick, shove, grab ------------------------------
    if (me.act == Act::Idle || me.act == Act::Block || me.act == Act::Slip) {
        if (me.stun > 0.0f) {
            me.stance.mode = Stance::Mode::Dazed;
        } else {
            const bool wasGuarding = me.guarding;
            me.guarding = in.guard && fists && me.mt < 0.0f;
            me.guardSince = me.guarding ? (wasGuarding ? me.guardSince + dt : 0.0f) : 0.0f;
            if (me.guarding)
                me.stamina = std::max(0.0f, me.stamina - dt * 2.0f);
            if (in.dodge && in.guard && me.act != Act::Slip && me.stamina > 8.0f) {
                // The stick (or WASD) picks it: sideways slips, back pulls away, nothing ducks.
                me.act = Act::Slip;
                me.t = 0.0f;
                me.dodge = std::abs(in.move.x) > 0.3f ? 0 : in.move.y < -0.3f ? 2 : 1;
                me.slipDir = in.move.x > 0.3f ? 1.0f : in.move.x < -0.3f ? -1.0f : 0.0f;
                me.stamina -= me.dodge == 1 ? 10.0f : 8.0f;
                body.balance -= me.dodge == 1 ? 6.0f : 3.0f;
            }
            // Guard + kick: lift the lead shin to check a leg kick.
            const bool checking = in.guard && in.kick && fists && me.mt < 0.0f;
            if (checking && me.checkT < 0.0f) {
                me.checkT = 0.0f;
                me.stamina = std::max(0.0f, me.stamina - 4.0f);
            }
            if (me.act == Act::Slip && me.t > 0.5f)
                me.act = Act::Idle;

            // Strikes and kicks (combos: presses during a move queue the next one).
            auto press = [&](char c) {
                if (me.stamina < 4.0f)
                    return;
                if (me.mt >= 0.0f) {
                    me.queued = c;
                    return;
                }
                const bool running = in.sprint && glm::length(pl.velocity()) > 4.5f;
                MoveId m;
                bool finisher = false;
                std::string combo;
                if (cur == WeaponId::Knife || cur == WeaponId::Bat) {
                    static const MoveId knife[] = {MoveId::KnifeSlash, MoveId::KnifeBackhand, MoveId::KnifeStab};
                    static const MoveId bat[] = {MoveId::BatSwing, MoveId::BatBackhand, MoveId::BatOverhead};
                    if (c == 'K') {
                        m = nextMove(m_style, me.presses, 'K', finisher, combo);
                    } else {
                        const size_t n = me.presses.size() % 3;
                        m = cur == WeaponId::Knife ? knife[n] : bat[n];
                        me.presses.push_back('L');
                        finisher = n == 2;
                        if (n == 2)
                            me.presses.clear();
                    }
                } else if (me.caught > 0.0f && fists) {
                    // Their leg's trapped under your arm: punch them off the other one, or take it away.
                    m = c == 'K' ? style.catchCounter : style.counter;
                    finisher = true;
                    combo = std::string("Caught kick: ") + moveInfo(m).name;
                    ++m_stats.counters;
                } else if (me.counterWindow > 0.0f && c == 'L') {
                    // The counter: what this art throws back into the hole the miss left.
                    m = me.counterKind == 2 ? style.duckCounter : style.counter;
                    finisher = true;
                    combo = me.counterKind == 0 ? "Counter" : me.counterKind == 2 ? "Roll and counter" : me.counterKind == 3 ? "Pull counter" : "Slip and counter";
                    ++m_stats.counters;
                } else if (running && c == 'L') {
                    m = style.running;
                    finisher = true;
                    combo = moveInfo(m).name;
                } else {
                    m = nextMove(m_style, me.presses, c, finisher, combo);
                }
                // Grappling moves need someone in reach to grab: a double-leg shot works from range
                // (and a trip works on someone hopping with their leg caught).
                if (moveInfo(m).grapple && m != MoveId::DoubleLeg && !(me.caught > 0.0f && m == MoveId::Trip))
                    m = c == 'K' ? MoveId::FrontKick : MoveId::Cross;
                if (me.caught > 0.0f) {
                    me.caught = 0.0f;
                    me.counter = true;
                }
                startMove(me, m, finisher, combo);
            };
            if (melee && (in.strike || me.queued == 'L') && me.mt < 0.0f && me.queued != 'K') {
                me.queued = -1;
                press('L');
            } else if (in.strike && melee) {
                press('L');
            }
            if (!checking) {
                if ((in.kick || me.queued == 'K') && me.mt < 0.0f) {
                    me.queued = -1;
                    press('K');
                } else if (in.kick) {
                    press('K');
                }
            }
            // A feint: the shoulder dips like the next punch is coming, then it doesn't.
            if (in.feint && fists && me.mt < 0.0f && me.stamina > 3.0f && target) {
                std::string presses = me.presses;
                bool fin = false;
                std::string name;
                const MoveId m = nextMove(m_style, presses, 'L', fin, name);
                me.move = m;
                me.mt = 0.0f;
                me.landed = false;
                me.finisher = me.counter = false;
                me.feint = true;
                me.stamina -= 2.0f;
            }
            if (gunInHand && in.kick && me.mt < 0.0f && target && flatDist(target->position, feet) < 1.3f)
                startMove(me, MoveId::PistolWhip, false, "");

            // F: tap to shove, hold to grab (or take their weapon).
            Pedestrian* grabbable = me.mt < 0.0f ? candidateInFront(ctx, 1.45f, 0.45f) : nullptr;
            if (grabbable && melee) {
                const bool armed = grabbable->carried != 0 ||
                                   (grabbable->role == Pedestrian::Role::Officer && !grabbable->disarmed &&
                                    (grabbable->orders.action == Pedestrian::Action::AimPistol ||
                                     grabbable->orders.action == Pedestrian::Action::PistolLow));
                m_prompt = armed ? "Hold F  Take their weapon    F  Shove" : "Hold F  Grab    F  Shove";
            }
            if (in.grab && me.caught > 0.0f && fists && me.mt < 0.0f) {
                // Dump them: shove the trapped leg up and away.
                me.caught = 0.0f;
                startMove(me, MoveId::Shove, true, "Caught kick: dumped");
                me.counter = true;
            } else if (in.grab && grabbable && melee) {
                m_grabDown = 0.0f;
                m_grabTarget = grabbable->id;
            }
            if (m_grabDown >= 0.0f) {
                Pedestrian* g = ctx.peds.find(m_grabTarget);
                if (!g || !upright(*g) || flatDist(g->position, feet) > 1.8f) {
                    m_grabDown = -1.0f;
                } else if (in.grabHeld) {
                    m_grabDown += dt;
                    if (m_grabDown >= kGrabHold) {
                        m_grabDown = -1.0f;
                        const bool officerGun = g->role == Pedestrian::Role::Officer && !g->disarmed;
                        if (g->carried != 0 || officerGun) {
                            engage(*g, 0, true, false);
                            Fighter* gf = npc(g->id);
                            if (gf && combat::isFirearm(WeaponId(g->carried)) && !combat::isProjectile(WeaponId(g->carried)) &&
                                me.act != Act::Struggle) {
                                // A gun: redirect the muzzle off him and get both hands on it (control);
                                // the struggle decides the rest (stepNpc).
                                gf->act = Act::Struggle;
                                gf->t = 0.0f;
                                gf->struggleForMine = false;
                                gf->shootIn = 0.25f + 0.3f * rnd();
                                me.act = Act::Struggle;
                                me.mash = 0;
                                me.t = 0.0f;
                                ++m_stats.gunStruggles;
                                m_lastCombo = "Redirect!";
                                m_lastComboTime = m_time;
                                bark(g->id, "Let GO of it!", m_time);
                            } else if (gf)
                                playerDisarms(ctx, *gf, *g, out);
                            else if (officerGun) {
                                // (Officers aren't brawlers: take the gun and shove them off.)
                                g->disarmed = true;
                                ctx.combat.give(WeaponId::Pistol, 15);
                                ctx.combat.select(WeaponId::Pistol);
                                ++out.officersHit;
                                motion::Hit h;
                                h.kind = motion::Hit::Kind::Push;
                                h.bone = Chest;
                                h.impulse = forwardOf(pl.yaw()) * 110.0f;
                                ctx.peds.stagger(*g, h);
                                out.messages.push_back("Took the officer's pistol");
                                m_lastCombo = "Disarm";
                                m_lastComboTime = m_time;
                            }
                        } else if (g->role == Pedestrian::Role::Civilian) {
                            engage(*g, 0, true, false);
                            Fighter* gf = npc(g->id);
                            if (gf) {
                                me.act = Act::Clinch;
                                me.t = 0.0f;
                                me.holding = g->id;
                                me.holdingPlayer = false;
                                me.holdTime = 0.0f;
                                gf->act = Act::Held;
                                gf->heldByPlayer = true;
                                gf->mt = -1.0f;
                                g->held = true;
                                pl.aimYaw = yawToward(flat(g->position - feet));
                            }
                        }
                    }
                } else {
                    // Let go quickly: a shove.
                    m_grabDown = -1.0f;
                    pl.aimYaw = yawToward(flat(g->position - feet));
                    startMove(me, MoveId::Shove, false, "");
                }
            }
            me.stance.mode = (squaredUp || me.mt >= 0.0f || me.guarding) ? Stance::Mode::Stand : Stance::Mode::Off;
            if (me.caught > 0.0f && me.mt < 0.0f)
                m_prompt = std::string("LMB  ") + moveInfo(style.counter).name + "    Z  " + moveInfo(style.catchCounter).name + "    F  Dump them";
        }
    }

    // --- The move in progress ------------------------------------------------------------
    if (me.mt >= 0.0f) {
        const MoveInfo& mi = moveInfo(me.move);
        const float spd = speedOf(me);
        const float windup = mi.windup / spd;
        me.mt += dt;
        if (me.feint && me.mt >= windup * 0.45f) {
            // Pulled back before it's thrown: whoever bit on it is now guarding the wrong thing.
            me.mt = -1.0f;
            me.feint = false;
            me.landed = true;
            me.comboWindow = 0.5f;
            if (target)
                if (Fighter* tf = npc(target->id))
                    if (tf->think > 0.0f && (tf->guarding || tf->act == Act::Slip)) {
                        // They bit: hands came up (or the head moved) for nothing, and now they're late.
                        tf->guarding = false;
                        if (tf->act == Act::Slip)
                            tf->act = Act::Idle;
                        tf->think = 0.7f;
                        ++m_stats.feintsBitten;
                        m_lastCombo = "Feint";
                        m_lastComboTime = m_time;
                    }
        }
        if (me.mt < 0.0f) {
        } else if (me.act == Act::Idle || me.act == Act::Slip) {
            // Step in with it.
            const glm::vec3 fwd = forwardOf(target ? yawToward(flat(target->position - feet)) : pl.yaw());
            const float closeEnough = target ? flatDist(target->position, feet) - 0.75f : 1.0f;
            if (me.mt < windup && mi.lunge > 0.0f && closeEnough > 0.0f)
                pl.fightDrive = fwd * std::min(mi.lunge / windup, closeEnough / windup + 0.5f);
            else if (me.mt < windup + mi.active / spd)
                pl.fightRooted = true;
        }
        if (me.mt >= 0.0f && !me.landed && me.mt >= windup)
            land(me, ctx, out);
        if (me.mt >= 0.0f && me.mt >= moveLength(me)) {
            me.mt = -1.0f;
            me.comboWindow = 0.5f;
        }
    }

    // Face the target while fighting.
    if (target && (me.stance.mode != Stance::Mode::Off) && me.act != Act::Ground && me.act != Act::Slam) {
        pl.aimYaw = yawToward(flat(target->position - feet));
        pl.weaponHold.aiming = true;
    }
    if (me.holding == 0 && me.act == Act::Clinch)
        me.act = Act::Idle;

    // The pose.
    Stance& st = me.stance;
    st.time += dt;
    st.bounce += dt * (style.speed > 1.1f ? 1.3f : 1.0f);
    st.moveTime = me.mt;
    st.move = uint8_t(me.move);
    {
        const MoveInfo& mi = moveInfo(me.move);
        const float spd = speedOf(me);
        st.windup = mi.windup / spd;
        st.active = mi.active / spd;
        st.recovery = mi.recovery / spd;
    }
    st.guard = me.stamina < 15.0f ? 0.4f : 1.0f;
    st.block += ((me.guarding ? 1.0f : 0.0f) - st.block) * std::min(1.0f, dt * 18.0f);
    const float dodgeArc = me.act == Act::Slip ? std::sin(std::min(1.0f, me.t / 0.45f) * kPi) : 0.0f;
    const float slipTarget = me.dodge == 0 ? me.slipDir * dodgeArc : 0.0f;
    st.slip += (slipTarget - st.slip) * std::min(1.0f, dt * 20.0f);
    st.duck += ((me.dodge == 1 ? dodgeArc : 0.0f) - st.duck) * std::min(1.0f, dt * 20.0f);
    st.pull += ((me.dodge == 2 ? dodgeArc : 0.0f) - st.pull) * std::min(1.0f, dt * 20.0f);
    st.check += ((me.checkT >= 0.0f || me.legCaught > 0.0f ? 1.0f : 0.0f) - st.check) * std::min(1.0f, dt * 22.0f);
    st.wobble += ((body.rocked > 0.0f ? std::min(1.0f, body.rocked) : 0.0f) - st.wobble) * std::min(1.0f, dt * 4.0f);
    if (body.balance < 35.0f || body.rocked > 0.0f)
        st.guard = std::min(st.guard, 0.55f);
    st.weapon = fists ? 0 : cur == WeaponId::Knife ? 1 : cur == WeaponId::Bat ? 2 : 3;
    st.skipArms = !fists && (cur == WeaponId::Knife || cur == WeaponId::Bat) && moveInfo(me.move).limb == Limb::Weapon;
    if (!fists && !(cur == WeaponId::Knife || cur == WeaponId::Bat) && me.mt < 0.0f && st.mode == Stance::Mode::Stand)
        st.mode = Stance::Mode::Off; // a gun out: the gun's own pose
    if (!fists && (cur == WeaponId::Knife || cur == WeaponId::Bat) && me.mt < 0.0f)
        st.skipArms = true;
    pl.fightStance = st;
    // The bat or the knife swings with the move (combat/WeaponPose does the arms).
    if (!fists && moveInfo(me.move).limb == Limb::Weapon && me.mt >= 0.0f) {
        pl.weaponHold.swing = std::clamp(me.mt / std::max(moveLength(me), 1e-3f), 0.0f, 1.0f);
        pl.weaponHold.aiming = true;
    }
}

void FightSystem::release(Fighter& f, Context& ctx)
{
    if (f.holding != 0 && !f.holdingPlayer) {
        if (Pedestrian* v = ctx.peds.find(f.holding)) {
            v->held = false;
            if (Fighter* vf = npc(v->id)) {
                vf->act = Act::Idle;
                vf->heldByPlayer = false;
                vf->stun = std::max(vf->stun, 0.4f);
            }
        }
    }
    f.holding = 0;
    f.holdingPlayer = false;
    f.holdTime = 0.0f;
    if (f.act == Act::Clinch || f.act == Act::Slam || f.act == Act::Ground)
        f.act = Act::Idle;
}

// --------------------------------------------------------------------------------------------
// Landing a move

void FightSystem::land(Fighter& f, Context& ctx, FightEvents& out)
{
    f.landed = true;
    const MoveInfo& mi = moveInfo(f.move);
    const StyleInfo& style = styleInfo(f.style);
    const bool fromPlayer = f.id == 0;

    // Where the attacker is and faces.
    glm::vec3 chest, feet;
    float yaw;
    if (fromPlayer) {
        chest = playerChest(ctx);
        feet = ctx.player.feet();
        yaw = ctx.player.yaw();
    } else {
        Pedestrian* p = ctx.peds.find(f.id);
        if (!p)
            return;
        chest = p->bones[Chest].position;
        feet = p->position;
        yaw = p->yaw;
    }
    const glm::vec3 fwd = forwardOf(yaw);
    const float cone = mi.spin || mi.limb == Limb::Weapon ? 0.25f : 0.45f;

    // The whoosh of it (every swing), so whiffs sound too.
    combat::ShotEvent swing;
    swing.swing = true;
    swing.weapon = mi.limb == Limb::Weapon ? (mi.blade ? WeaponId::Knife : WeaponId::Bat) : WeaponId::Fists;
    swing.muzzle = swing.end = chest + fwd * 0.4f;
    if (fromPlayer || flatDist(feet, ctx.player.feet()) < 30.0f)
        ctx.combat.pushShot(swing);

    float scale = (mi.limb == Limb::RearFoot || mi.limb == Limb::LeadFoot || mi.limb == Limb::RearKnee || mi.limb == Limb::LeadKnee)
                      ? style.kickPower : style.power;
    if (f.finisher)
        scale *= 1.3f;
    if (f.counter)
        scale *= 1.5f;

    // On the ground: the one pinned.
    if (fromPlayer && f.act == Act::Ground) {
        Pedestrian* v = ctx.peds.find(f.holding);
        if (!v)
            return;
        v->hurtByPlayer = true;
        if (f.move == MoveId::Choke || f.move == MoveId::Armbar) {
            // Does it finish? Position first (the back is the best seat there is), then who knows more.
            const Fighter* vf = npc(v->id);
            static const float kSeat[] = {0.15f, 0.25f, 0.5f, 0.65f, 0.85f};
            const float defence = vf && v->wounds.conscious() ? styleInfo(vf->style).grappling * (0.4f + vf->skill) : 0.0f;
            const float chance = std::clamp(kSeat[int(m_gpos)] * style.grappling / (0.55f + 0.45f * defence), 0.05f, 0.97f);
            if (rnd() > chance) {
                ++m_stats.subsDefended;
                m_lastCombo = std::string(moveInfo(f.move).name) + ": they fought it off";
                m_lastComboTime = m_time;
                if (m_gpos != GroundPos::Guard && m_gpos != GroundPos::Back)
                    m_gpos = GroundPos(int(m_gpos) - 1);
                m_gpass = 0.0f;
                f.stamina = std::max(0.0f, f.stamina - 12.0f);
                return;
            }
            ++m_stats.subsFinished;
        }
        static const float kRungStrike[] = {0.45f, 0.7f, 0.9f, 1.25f, 1.0f};
        scale *= kRungStrike[int(m_gpos)];
        if (f.move == MoveId::Choke) {
            v->wounds.consciousness = 0.0f;
            v->injury = std::max(v->injury, 0.9f);
            ctx.peds.injure(*v, glm::vec3(0.0f), 0.9f);
            m_lastCombo = "Choked out";
            m_lastComboTime = m_time;
            out.messages.push_back("Choked them out");
            release(f, ctx);
            f.act = Act::Idle;
        } else if (f.move == MoveId::Armbar) {
            const int arm = (v->seed & 1u) ? UpperArmL : UpperArmR;
            ctx.peds.wound(*v, arm, damage::Cause::Blunt, 3.0f, glm::vec3(0.0f, -20.0f, 0.0f), v->bones[size_t(arm)].position,
                           damage::Organ::Bone);
            bark(v->id, "AAAH! My ARM!", m_time);
            m_lastCombo = "Armbar: arm snapped";
            m_lastComboTime = m_time;
            release(f, ctx);
            f.act = Act::Idle;
        } else {
            const glm::vec3 point = v->bones[Head].position;
            ctx.peds.wound(*v, Head, damage::Cause::Blunt, mi.energy * scale, glm::vec3(0.0f, -mi.push, 0.0f), point);
            combat::ImpactEvent ev;
            ev.surface = combat::Surface::Flesh;
            ev.melee = true;
            ev.weapon = WeaponId::Fists;
            ev.point = point;
            ev.direction = glm::vec3(0, -1, 0);
            ctx.combat.pushImpact(ev);
        }
        ++m_streak;
        m_lastLanded = m_time;
        Disturbance d;
        d.kind = Disturbance::Kind::PersonHit;
        d.position = v->position;
        d.radius = 18.0f;
        d.crime = true;
        d.what = "someone being beaten on the ground";
        out.disturbances.push_back(d);
        return;
    }

    // Throws from the clinch.
    if (fromPlayer && (f.act == Act::Clinch) && mi.grapple) {
        Pedestrian* v = ctx.peds.find(f.holding);
        Fighter* vf = v ? npc(v->id) : nullptr;
        if (!v || !vf)
            return;
        v->held = false;
        v->hurtByPlayer = true;
        vf->act = Act::Idle;
        vf->heldByPlayer = false;
        glm::vec3 push = fwd * 2.5f + glm::vec3(0.0f, 2.0f, 0.0f);
        int bone = Spine;
        if (f.move == MoveId::Suplex) {
            push = -fwd * 3.2f + glm::vec3(0.0f, 4.0f, 0.0f); // up and over, behind
            bone = Head;
        } else if (f.move == MoveId::HipThrow) {
            push = fwd * 3.0f + glm::vec3(0.0f, 3.2f, 0.0f);
        } else if (f.move == MoveId::Trip || f.move == MoveId::FootSweep) {
            push = fwd * 2.0f + glm::vec3(0.0f, 0.6f, 0.0f);
        } else if (f.move == MoveId::DoubleLeg) {
            push = fwd * 3.0f + glm::vec3(0.0f, 1.0f, 0.0f);
        }
        ctx.peds.wound(*v, bone, damage::Cause::Blunt, mi.energy * scale, push * 40.0f, v->bones[size_t(bone)].position);
        if (v->state != S::Ragdoll)
            ctx.peds.injure(*v, push, std::max(v->injury, 0.3f));
        else if (v->ragdoll)
            for (int b = 0; b < BoneCount; ++b)
                v->ragdoll->addImpulse(b, push * v->ragdoll->rig().boneMass(b));
        m_lastCombo = mi.name;
        m_lastComboTime = m_time;
        ++m_streak;
        m_lastLanded = m_time;
        combat::ImpactEvent ev;
        ev.surface = combat::Surface::Prop;
        ev.melee = true;
        ev.weapon = WeaponId::Bat;
        ev.point = v->position + glm::vec3(0.0f, 0.2f, 0.0f);
        ctx.combat.pushImpact(ev);
        Disturbance d;
        d.kind = Disturbance::Kind::PersonHit;
        d.position = v->position;
        d.radius = 18.0f;
        d.crime = true;
        d.what = "someone thrown to the ground";
        out.disturbances.push_back(d);
        const uint32_t vid = v->id;
        release(f, ctx);
        if (styleInfo(f.style).takesYouDown && f.move != MoveId::Shove) {
            // Follow them down: mount, ground and pound, submissions.
            f.act = Act::Ground;
            f.holding = vid;
            f.t = 0.0f;
            if (v->active)
                v->active->setStayDown(30.0f);
            v->inFight = true;
            // Where he lands: a grappler gets a leg back in (half guard); anyone else, side control.
            m_gpos = styleInfo(vf->style).grappling * (0.5f + vf->skill) >= 1.3f ? GroundPos::HalfGuard : GroundPos::SideControl;
            if (f.move == MoveId::DoubleLeg && styleInfo(vf->style).grappling >= 1.2f)
                m_gpos = GroundPos::Guard; // (they pulled guard on the way down)
            m_gpass = 0.0f;
            m_gnext = 1.2f;
        }
        return;
    }

    // In the clinch: knees (always land, no guard in there).
    if (fromPlayer && f.act == Act::Clinch) {
        Pedestrian* v = ctx.peds.find(f.holding);
        if (!v)
            return;
        Fighter* vf = npc(v->id);
        const bool wasHeld = vf && vf->act == Act::Held;
        hitPed(f, *v, mi, ctx, out, scale);
        // A knee that rocked them breaks the clinch (they reel away).
        if (wasHeld && v->state == S::Ragdoll)
            release(f, ctx);
        return;
    }

    // Who's in reach?
    const float reach = mi.reach * (fromPlayer ? ctx.player.ragdoll().rig().scale() : 1.0f) + 0.3f;
    if (fromPlayer) {
        Pedestrian* best = nullptr;
        float bestD = 1e9f;
        for (auto& pp : ctx.peds.people()) {
            Pedestrian& p = *pp;
            if (!upright(p) || p.state == S::Watching)
                continue;
            const float d = flatDist(p.position, feet);
            if (d > reach || std::abs(p.position.y - feet.y) > 1.0f)
                continue;
            const float c = glm::dot(flatDir(feet, p.position, fwd), fwd);
            if (c < cone)
                continue;
            const float score = d - c * 0.5f - (p.id == f.target ? 0.6f : 0.0f);
            if (score < bestD) {
                bestD = score;
                best = &p;
            }
        }
        if (!best) {
            // A whiff at someone right there is still an attempted assault: anyone who saw it
            // (police included) reacts, not just to blows that land.
            if (f.move != MoveId::Shove)
                for (auto& pp : ctx.peds.people()) {
                    const Pedestrian& p = *pp;
                    if (!upright(p) || p.state == S::Watching)
                        continue;
                    const float d = flatDist(p.position, feet);
                    if (d > reach + 1.2f || std::abs(p.position.y - feet.y) > 1.0f ||
                        glm::dot(flatDir(feet, p.position, fwd), fwd) < 0.2f)
                        continue;
                    Disturbance dist;
                    dist.kind = Disturbance::Kind::PersonHit;
                    dist.position = p.position;
                    dist.radius = 12.0f;
                    dist.crime = true;
                    dist.stars = 1;
                    dist.what = mi.limb == Limb::Weapon ? "someone swinging a weapon at a person" : "someone throwing punches at a person";
                    out.disturbances.push_back(dist);
                    break;
                }
            bodyFor(0).balance -= whiffBalanceCost(f.move); // a big miss pulls you through
            return; // whiff
        }
        if (f.move == MoveId::DoubleLeg) {
            // The shot: grab the legs and drive them down (unless they sprawl on it).
            if (Fighter* bf0 = npc(best->id))
                if (defend(*bf0, true, mi, f.move, bestD, bf0->stamina).sprawl) {
                    sprawled(f, ctx);
                    return;
                }
            engage(*best, 0, true, false);
            if (Fighter* bf = npc(best->id)) {
                f.act = Act::Clinch;
                f.holding = best->id;
                bf->act = Act::Held;
                bf->heldByPlayer = true;
                best->held = true;
                land(f, ctx, out); // straight into the takedown
            }
            return;
        }
        const bool hadFight = best->inFight;
        const bool down = hitPed(f, *best, mi, ctx, out, scale);
        if (!hadFight && !down && best->role == Pedestrian::Role::Civilian)
            wakeTemper(*best, ctx, mi.energy * scale > 0.7f);
        return;
    }

    // An NPC's move: at its target.
    if (f.targetIsPlayer) {
        if (!ctx.playerOnFoot || ctx.player.state() != Player::State::OnFoot)
            return;
        const glm::vec3 pf = ctx.player.feet();
        const float d = flatDist(pf, feet);
        if (d > reach || glm::dot(flatDir(feet, pf, fwd), fwd) < cone) {
            bodyFor(f.id).balance -= whiffBalanceCost(f.move);
            return;
        }
        Pedestrian* self = ctx.peds.find(f.id);
        if (self)
            hitPlayer(f, *self, mi, ctx, out);
        return;
    }
    Pedestrian* v = ctx.peds.find(f.target);
    if (!v || !upright(*v))
        return;
    const float d = flatDist(v->position, feet);
    if (d > reach || glm::dot(flatDir(feet, v->position, fwd), fwd) < cone) {
        bodyFor(f.id).balance -= whiffBalanceCost(f.move);
        return;
    }
    hitPed(f, *v, mi, ctx, out, scale);
}

bool FightSystem::hitPed(Fighter& a, Pedestrian& v, const MoveInfo& mi, Context& ctx, FightEvents& out, float scale)
{
    (void)scale; // (the force model carries the style's power, finishers and counters now)
    const bool fromPlayer = a.id == 0;
    glm::vec3 from = fromPlayer ? ctx.player.feet() : glm::vec3(0.0f);
    glm::vec3 attackerVel = fromPlayer ? ctx.player.velocity() : glm::vec3(0.0f);
    bool southpaw = fromPlayer ? m_me.stance.southpaw : false;
    if (!fromPlayer)
        if (Pedestrian* ap = ctx.peds.find(a.id)) {
            from = ap->position;
            attackerVel = glm::vec3(ap->velocity.x, 0.0f, ap->velocity.y);
            southpaw = ap->stance.southpaw;
        }
    const glm::vec3 dir = flatDir(from, v.position, glm::vec3(0, 0, 1));
    Fighter* vf = npc(v.id);
    const bool facing = glm::dot(forwardOf(v.yaw), -dir) > 0.3f;
    // How fast they were coming together when it landed (the step behind it, or them walking into it).
    const float closing = glm::dot(flat(attackerVel), dir) + glm::dot(glm::vec3(v.velocity.x, 0.0f, v.velocity.y), -dir);

    // Their defence.
    Defence def;
    if (vf && catchable(a.move)) {
        const Defence c = defend(*vf, facing, mi, a.move, flatDist(from, v.position), vf->stamina);
        if (c.caught) {
            kickCaught(a, *vf, ctx);
            return false;
        }
    }
    if (vf) {
        if (vf->guarding && facing && mi.target != Target::Legs && !mi.grapple) {
            const float parry = kParryWindow * styleInfo(vf->style).defence;
            if (vf->guardSince < parry) {
                a.stun = 0.7f;
                vf->counterWindow = kCounterWindow;
                vf->counterKind = 0;
                vf->cooldown = 0.0f;
                ++m_stats.parries;
                bodyFor(a.id).balance -= 20.0f; // knocked aside: off balance for the counter
                combat::ImpactEvent ev;
                ev.surface = combat::Surface::Prop;
                ev.melee = true;
                ev.weapon = WeaponId::Fists;
                ev.point = v.bones[Chest].position + glm::vec3(0, 0.3f, 0) - dir * 0.2f;
                ctx.combat.pushImpact(ev);
                return false;
            }
        }
        def = defend(*vf, facing, mi, a.move, flatDist(from, v.position), vf->stamina);
        if (def.avoided) {
            if (def.sprawl) {
                sprawled(a, ctx);
            } else {
                // Made them miss: now it's their turn.
                vf->counterWindow = kDodgeCounter;
                vf->counterKind = uint8_t(1 + vf->dodge);
                vf->cooldown = 0.0f;
                ++m_stats.dodges;
            }
            return false;
        }
        if (def.blocked > 0.0f)
            vf->stamina = std::max(0.0f, vf->stamina - mi.stamina * 1.4f * def.blocked);
        if (def.checked) {
            // Shin on shin: the kicker's leg pays for it.
            ++m_stats.checks;
            FightBody& ab = bodyFor(a.id);
            ab.leg[1] = std::min(0.95f, ab.leg[1] + 0.3f);
            if (fromPlayer) {
                m_lastCombo = "Checked!";
                m_lastComboTime = m_time;
            }
        }
    }
    const bool blocked = def.blocked >= 0.5f;
    if (fromPlayer) {
        v.hurtByPlayer = true;
        ++m_streak;
        m_lastLanded = m_time;
        m_lastFighting = m_time;
    }

    // The force of it, and what it does to them.
    StrikeIn si = strikeOf(a, a.move, closing);
    si.clean = def.clean * (def.walkedIn ? 1.3f : 1.0f);
    const StrikeForce force = strikeForce(si);
    const uint32_t r = uint32_t(hashOf(v.seed, uint64_t(m_time * 1000.0f)));
    const glm::vec3 side(dir.z, 0.0f, -dir.x);
    const int bone = boneFor(mi.target, r, glm::dot(side, forwardOf(v.yaw)) > 0.0f);
    const glm::vec3 point = v.bones[size_t(bone)].position - dir * 0.08f;
    Landing at;
    at.target = mi.target;
    at.blocked = def.blocked;
    at.checked = def.checked;
    at.blockingArm = (r & 4u) ? 1 : 0;
    // Lead-side shots from an orthodox fighter come in on the right of the body: the liver side.
    const bool leadSide = mi.limb == Limb::LeadHand || mi.limb == Limb::LeadFoot || mi.limb == Limb::LeadKnee || mi.limb == Limb::LeadElbow;
    at.liverSide = (leadSide != southpaw) || ((r & 8u) && (mi.limb == Limb::RearKnee || mi.limb == Limb::LeadKnee));
    at.leg = (r % 10u) < 7u ? 0 : 1; // round kicks mostly find the lead leg
    at.side = faceSide(a.move, southpaw);
    FightBody& vb = bodyFor(v.id);
    const BlowResult hit = takeBlow(vb, si, force, at, m_time);
    if (hit.cutOpened || hit.cutReopened || hit.noseBroke || hit.ribsCracked || hit.eyeShut) {
        // Marks that outlast the fight: blood down the face, a nose pushed sideways, ribs gone.
        const char* what = hit.noseBroke     ? "Broke their nose"
                           : hit.cutOpened   ? "Cut them open"
                           : hit.cutReopened ? "Reopened the cut"
                           : hit.ribsCracked ? "Cracked ribs"
                                             : "Swelled their eye shut";
        if (fromPlayer) {
            m_lastCombo = what;
            m_lastComboTime = m_time;
        }
        if ((hit.cutOpened || hit.cutReopened || hit.noseBroke) && gore::bloodShown()) {
            damage::BloodEvent e;
            e.kind = damage::BloodEvent::Kind::Blunt;
            e.point = v.bones[Head].position + glm::vec3(0.0f, hit.noseBroke ? -0.04f : 0.05f, 0.0f) - dir * 0.08f;
            e.direction = dir;
            e.amount = hit.noseBroke ? 0.35f : 0.25f;
            e.person = v.id;
            ctx.peds.addBloodEvent(e);
        }
        bark(v.id, hit.noseBroke ? "My NOSE! You broke my nose!" : hit.ribsCracked ? "Agh, my ribs..." : hit.eyeShut ? "I can't see!" : "I'm cut!",
             m_time);
    }
    const float impulseScale = std::clamp(force.ratio, 0.4f, 2.5f) * (blocked ? 0.3f : 1.0f);
    const glm::vec3 impulse = dir * (mi.push * impulseScale) + glm::vec3(0.0f, mi.target == Target::Head ? mi.push * 0.15f : 0.0f, 0.0f);
    combat::ImpactEvent ev;
    ev.melee = true;
    ev.weapon = mi.limb == Limb::Weapon ? (mi.blade ? WeaponId::Knife : WeaponId::Bat) : WeaponId::Fists;
    ev.point = point;
    ev.direction = dir;
    ev.normal = -dir;
    bool killed = false;
    bool dropped = false;
    if (blocked) {
        // Into the guard: knocked back a step, no damage to speak of, but it cost them.
        ev.surface = combat::Surface::Prop;
        v.stagger = 0.22f;
        v.staggerPush = glm::vec2(dir.x, dir.z) * 0.9f;
        v.staggerBack = 1.0f;
        v.staggerSide = 0.0f;
    } else if (a.move == MoveId::Shove) {
        ev.surface = combat::Surface::Prop;
        motion::Hit h;
        h.kind = motion::Hit::Kind::Push;
        h.bone = Chest;
        h.impulse = impulse;
        ctx.peds.stagger(v, h);
    } else {
        ev.surface = combat::Surface::Flesh;
        const damage::Cause cause = mi.blade ? damage::Cause::Blade : damage::Cause::Blunt;
        const float through = 1.0f - def.blocked * vb.guardQuality();
        killed = ctx.peds.wound(v, bone, cause, mi.energy * force.ratio * through, impulse, point);
        if (!killed) {
            if (hit.head == HeadResult::Out) {
                // Switched off: the lights go out before they hit the ground.
                v.wounds.consciousness = std::min(v.wounds.consciousness, 0.12f);
                if (v.state != S::Ragdoll)
                    ctx.peds.injure(v, impulse / 80.0f + glm::vec3(0.0f, -0.4f, 0.0f), std::max(v.injury, 0.5f));
                dropped = true;
                if (fromPlayer) {
                    m_lastCombo = "Knocked out";
                    m_lastComboTime = m_time;
                }
            } else if (hit.head == HeadResult::FlashKnockdown || hit.legBuckles) {
                // Down, but not out: they'll get up on wobbly legs.
                if (v.state != S::Ragdoll)
                    ctx.peds.injure(v, impulse / 90.0f + glm::vec3(0.0f, 0.3f, 0.0f), std::max(v.injury, 0.22f));
                if (v.active)
                    v.active->setStayDown(hit.legBuckles ? 1.5f : 2.5f + 1.5f * float(vb.knockdowns));
                dropped = true;
                if (fromPlayer) {
                    m_lastCombo = hit.legBuckles ? "Leg gave out" : "Knockdown";
                    m_lastComboTime = m_time;
                }
            } else if (vf && vf->legCaught > 0.0f && v.state != S::Ragdoll) {
                // On one leg with the other trapped: anything that lands puts them down.
                ctx.peds.injure(v, impulse / 60.0f + glm::vec3(0.0f, 0.6f, 0.0f), std::max(v.injury, 0.2f));
                vf->legCaught = 0.0f;
                if (a.caughtId == v.id)
                    a.caught = 0.0f;
                dropped = true;
                if (fromPlayer) {
                    m_lastCombo = "Caught kick: dumped";
                    m_lastComboTime = m_time;
                }
            } else if (mi.knockdown && v.state != S::Ragdoll && (vb.balance <= 40.0f || hit.stumble)) {
                ctx.peds.injure(v, impulse / 60.0f + glm::vec3(0.0f, 0.8f, 0.0f), std::max(v.injury, 0.2f));
                dropped = true;
            } else if (hit.stumble && v.state != S::Ragdoll) {
                motion::Hit h;
                h.kind = motion::Hit::Kind::Push;
                h.bone = Pelvis;
                h.impulse = dir * 90.0f;
                ctx.peds.stagger(v, h);
            }
        }
        if (vf) {
            vf->stun = std::max(vf->stun, 0.25f + 0.3f * mi.energy * std::min(force.ratio, 1.5f));
            if (hit.head == HeadResult::Rocked)
                vf->stun = std::max(vf->stun, hit.rockedFor * 0.5f);
            if (hit.winded) {
                vf->stamina = std::max(0.0f, vf->stamina - hit.staminaLoss);
                vf->stun = std::max(vf->stun, 0.6f);
            }
            if (hit.stumble)
                vf->stun = std::max(vf->stun, 0.6f);
        }
        if (hit.head == HeadResult::Rocked && !dropped && (r & 16u))
            bark(v.id, (r & 32u) ? "Whoa... whoa..." : "...", m_time);
    }
    (void)dropped;
    ev.killed = killed;
    ctx.combat.pushImpact(ev);
    if (vf && !killed)
        v.inFight = true; // they come back once they've caught themselves
    // What it looks like to everyone around.
    Disturbance d;
    d.position = point;
    if (fromPlayer && MoveId(a.move) != MoveId::Shove) {
        d.kind = Disturbance::Kind::PersonHit;
        d.radius = 18.0f;
        d.crime = true;
        d.what = mi.blade ? "someone stabbed" : mi.limb == Limb::Weapon ? "someone beaten with a bat" : "someone beaten up";
        if (v.role == Pedestrian::Role::Officer)
            out.officersHit += killed ? 2 : 1;
    } else {
        d.kind = Disturbance::Kind::Panic;
        d.radius = 7.0f;
        d.crime = false;
        d.what = "a fight";
    }
    out.disturbances.push_back(d);
    return killed || !v.wounds.conscious();
}

void FightSystem::hitPlayer(Fighter& a, Pedestrian& who, const MoveInfo& mi, Context& ctx, FightEvents& out)
{
    Player& pl = ctx.player;
    const glm::vec3 dir = flatDir(who.position, pl.feet(), glm::vec3(0, 0, 1));
    const bool facing = glm::dot(forwardOf(pl.yaw()), -dir) > 0.3f;
    if (catchable(a.move) && defend(m_me, facing, mi, a.move, 1.0f, m_me.stamina).caught) {
        kickCaught(a, m_me, ctx);
        m_lastCombo = "Caught the kick!  LMB punch   Z " + std::string(moveInfo(styleInfo(m_style).catchCounter).name);
        m_lastComboTime = m_time;
        return;
    }
    if (m_me.guarding && facing && mi.target != Target::Legs && !mi.grapple) {
        const float parry = kParryWindow * styleInfo(m_style).defence;
        if (m_me.guardSince < parry) {
            a.stun = 0.8f;
            bodyFor(a.id).balance -= 20.0f;
            m_me.counterWindow = kCounterWindow;
            m_me.counterKind = 0;
            ++m_stats.parries;
            m_lastCombo = "Parry! Counter now";
            m_lastComboTime = m_time;
            combat::ImpactEvent ev;
            ev.surface = combat::Surface::Prop;
            ev.melee = true;
            ev.point = pl.bones()[Chest].position + glm::vec3(0, 0.3f, 0);
            ctx.combat.pushImpact(ev);
            return;
        }
    }
    const Defence def = defend(m_me, facing, mi, a.move, flatDist(who.position, pl.feet()), m_me.stamina);
    m_lastFighting = m_time;
    if (def.avoided) {
        m_lastCombo = def.what.empty() ? "Slipped" : def.what;
        m_lastComboTime = m_time;
        if (def.sprawl) {
            sprawled(a, ctx);
        } else {
            m_me.counterWindow = kDodgeCounter;
            m_me.counterKind = uint8_t(1 + m_me.dodge);
            ++m_stats.dodges;
        }
        return;
    }
    if (a.move == MoveId::DoubleLeg && m_ctl.hold == Hold::None && def.blocked < 0.5f) {
        // The shot lands: his legs are gone and he's on his back, someone on top of him (wrestlers,
        // BJJ, MMA follow him down; anyone else lets him hit the floor and stands over him).
        pl.knockDown(dir * 2.6f + glm::vec3(0.0f, 0.6f, 0.0f));
        bodyFor(0).balance = 0.0f;
        ++m_stats.takedownsOnTeo;
        m_lastCombo = "Taken down";
        m_lastComboTime = m_time;
        m_lastFighting = m_time;
        PlayerHit h;
        h.damage = 4.0f;
        h.zone = 1;
        h.from = who.position;
        h.source = who.id;
        h.held = true;
        out.playerHits.push_back(h);
        combat::ImpactEvent ev;
        ev.surface = combat::Surface::Prop;
        ev.melee = true;
        ev.weapon = WeaponId::Bat; // the thump of a body hitting the ground
        ev.point = pl.feet() + glm::vec3(0.0f, 0.2f, 0.0f);
        ctx.combat.pushImpact(ev);
        const StyleInfo& as = styleInfo(a.style);
        if (as.takesYouDown || as.grappling >= 1.05f) {
            m_ctl.last = -100.0f;
            tryHoldPlayer(a, who, ctx, Hold::Mounted);
        }
        return;
    }
    if (def.checked) {
        ++m_stats.checks;
        FightBody& ab = bodyFor(a.id);
        ab.leg[1] = std::min(0.95f, ab.leg[1] + 0.3f);
        m_lastCombo = "Checked!";
        m_lastComboTime = m_time;
    }
    const bool blocked = def.blocked >= 0.5f;
    if (def.blocked > 0.0f)
        m_me.stamina = std::max(0.0f, m_me.stamina - mi.stamina * 1.2f * def.blocked);
    const float closing = glm::dot(glm::vec3(who.velocity.x, 0.0f, who.velocity.y), dir) + glm::dot(flat(pl.velocity()), -dir);
    StrikeIn si = strikeOf(a, a.move, closing);
    si.clean = def.clean * (def.walkedIn ? 1.3f : 1.0f);
    const StrikeForce force = strikeForce(si);
    FightBody& me = bodyFor(0);
    Landing at;
    at.target = mi.target;
    at.blocked = def.blocked;
    at.checked = def.checked;
    const uint32_t r = uint32_t(hashOf(who.seed, uint64_t(m_time * 1000.0f)));
    at.blockingArm = (r & 4u) ? 1 : 0;
    const bool leadSide = mi.limb == Limb::LeadHand || mi.limb == Limb::LeadFoot || mi.limb == Limb::LeadKnee || mi.limb == Limb::LeadElbow;
    at.liverSide = (leadSide != who.stance.southpaw) || ((r & 8u) && (mi.limb == Limb::RearKnee || mi.limb == Limb::LeadKnee));
    at.leg = (r % 10u) < 7u ? 0 : 1;
    at.side = faceSide(a.move, who.stance.southpaw);
    const BlowResult hit = takeBlow(me, si, force, at, m_time);
    if (hit.cutOpened || hit.cutReopened || hit.noseBroke || hit.ribsCracked || hit.eyeShut) {
        m_lastCombo = hit.noseBroke     ? "Your nose is broken"
                      : hit.cutOpened   ? "Cut over your eye"
                      : hit.cutReopened ? "The cut's open again"
                      : hit.ribsCracked ? "Cracked a rib"
                                        : "Your eye's swollen shut";
        m_lastComboTime = m_time;
    }

    const StyleInfo& st = styleInfo(a.style);
    const bool kick = mi.limb == Limb::RearFoot || mi.limb == Limb::LeadFoot || mi.limb == Limb::RearKnee || mi.limb == Limb::LeadKnee;
    // (Teo can take a beating: bare hands wear him down over a whole fight, weapons don't mess about.)
    float dmg = mi.damage * (mi.limb == Limb::Weapon ? 1.0f : 0.45f) * std::clamp(force.ratio, 0.3f, 2.2f);
    (void)st;
    (void)kick;
    if (blocked)
        dmg *= 0.2f / styleInfo(m_style).defence;
    PlayerHit h;
    h.damage = dmg;
    h.zone = mi.target == Target::Head ? 0 : mi.target == Target::Legs ? 3 : 1;
    h.from = who.bones[mi.limb == Limb::LeadHand ? (who.stance.southpaw ? ForeArmR : ForeArmL) : ForeArmR].position;
    h.source = who.id;
    h.impulse = dir * mi.push * std::clamp(force.ratio, 0.4f, 2.0f) * (blocked ? 0.3f : 1.0f);
    // Teo goes down from a real shot (or his legs going), not from a dice roll.
    h.knockdown = !blocked && (hit.head == HeadResult::FlashKnockdown || hit.head == HeadResult::Out || hit.legBuckles ||
                               m_me.legCaught > 0.0f || (mi.knockdown && (me.balance <= 40.0f || hit.stumble)));
    if (m_me.legCaught > 0.0f && !blocked) {
        m_me.legCaught = 0.0f;
        a.caught = 0.0f;
    }
    h.blade = mi.blade;
    out.playerHits.push_back(h);
    combat::ImpactEvent ev;
    ev.surface = blocked ? combat::Surface::Prop : combat::Surface::Flesh;
    ev.melee = true;
    ev.weapon = mi.limb == Limb::Weapon ? (mi.blade ? WeaponId::Knife : WeaponId::Bat) : WeaponId::Fists;
    ev.point = pl.bones()[h.zone == 0 ? Head : h.zone == 3 ? ThighR : Chest].position;
    ev.direction = dir;
    ev.normal = -dir;
    ctx.combat.pushImpact(ev);
    m_me.stun = blocked ? 0.0f : std::max(m_me.stun, 0.15f + 0.02f * dmg);
    if (hit.head == HeadResult::Rocked)
        m_me.stun = std::max(m_me.stun, hit.rockedFor * 0.4f);
    if (hit.head == HeadResult::Out)
        me.rocked = std::max(me.rocked, 8.0f); // (Teo isn't switched off by fists: he's down and seeing stars)
    if (hit.winded) {
        m_me.stamina = std::max(0.0f, m_me.stamina - hit.staminaLoss);
        m_me.stun = std::max(m_me.stun, 0.5f);
    }
    if (hit.stumble && !h.knockdown) {
        motion::Hit sh;
        sh.kind = motion::Hit::Kind::Push;
        sh.bone = Pelvis;
        sh.impulse = dir * 80.0f;
        pl.stagger(sh);
    }
    if (hit.head != HeadResult::Nothing && !blocked) {
        m_lastCombo = hit.head == HeadResult::Rocked ? "Rocked" : "Knocked down";
        m_lastComboTime = m_time;
    }
    m_me.presses.clear();
    Disturbance d;
    d.kind = Disturbance::Kind::Panic;
    d.position = pl.feet();
    d.radius = 7.0f;
    d.what = "a fight";
    out.disturbances.push_back(d);
}

FightSystem::Defence FightSystem::defend(const Fighter& def, bool facing, const MoveInfo& mi, MoveId move, float dist, float stamina) const
{
    (void)dist;
    Defence d;
    const MoveBody& mb = moveBody(move);
    // A shot at the legs: hips back and down onto their shoulders (any dodge but a sideways slip).
    if (move == MoveId::DoubleLeg && def.act == Act::Slip && def.t < kSlipWindow + 0.1f && def.dodge != 0) {
        d.avoided = true;
        d.sprawl = true;
        d.what = "Sprawl";
        return d;
    }
    if (mi.grapple)
        return d;
    // A body kick into a guard that was already up and waiting: trap it under the arm.
    if (catchable(move) && def.guarding && facing && def.caught <= 0.0f && def.legCaught <= 0.0f &&
        def.guardSince < 0.1f + 0.35f * styleInfo(def.style).catchKicks) {
        d.caught = true;
        d.blocked = 0.8f;
        d.what = "Caught the kick";
        return d;
    }
    if (def.act == Act::Slip && def.t < kSlipWindow && mi.target != Target::Legs) {
        switch (def.dodge) {
        case 0: // slip sideways: straight punches sail past; hooks still graze; uppercuts still come up the middle
            if (mb.straight) {
                d.avoided = true;
                d.what = "Slipped";
            } else if (mb.looping) {
                d.clean = 0.5f;
            }
            break;
        case 1: // duck: under hooks, high kicks and straight shots to the head; straight into knees and uppercuts
            if (mb.rising) {
                d.walkedIn = true;
                d.what = "Ducked into it";
            } else if (mi.target == Target::Head) {
                d.avoided = true;
                d.what = "Ducked";
            } else if (mb.looping) {
                d.walkedIn = true; // ducking into a body hook
            }
            break;
        default: // pull back: out of reach of anything that doesn't step in after you
            if (mi.lunge < 0.3f && !mb.rising) {
                d.avoided = true;
                d.what = "Pulled back";
            } else {
                d.clean = 0.6f;
            }
            break;
        }
        if (d.avoided)
            return d;
    }
    if (mi.target == Target::Legs && def.checkT >= 0.0f && def.checkT < 0.45f && facing) {
        d.checked = true;
        d.blocked = 0.75f;
        d.what = "Checked";
        return d;
    }
    if (def.guarding && facing) {
        const bool fresh = stamina > mi.stamina;
        if (mi.target == Target::Head)
            d.blocked = fresh ? 0.85f : 0.4f;
        else if (mi.target == Target::Body)
            d.blocked = fresh ? 0.5f : 0.25f; // elbows tight: some of a body shot still digs in
        if (mi.limb == Limb::Weapon && mi.blade)
            d.blocked *= 0.4f; // a forearm doesn't stop a blade, it just takes it instead
    }
    return d;
}

StrikeIn FightSystem::strikeOf(const Fighter& a, MoveId move, float closing) const
{
    const MoveInfo& mi = moveInfo(move);
    const StyleInfo& st = styleInfo(a.style);
    const bool kick = mi.limb == Limb::RearFoot || mi.limb == Limb::LeadFoot || mi.limb == Limb::RearKnee || mi.limb == Limb::LeadKnee;
    StrikeIn s;
    s.move = move;
    s.power = mi.limb == Limb::Weapon ? 1.0f : kick ? st.kickPower : st.power;
    s.skill = a.id == 0 ? 0.7f : a.skill;
    const FightBody* b = bodyOf(a.id);
    s.attackerDrive = b ? b->drive() : 1.0f;
    s.closing = closing;
    s.finisher = a.finisher;
    s.counter = a.counter;
    return s;
}

void FightSystem::sprawled(Fighter& shooter, Context& ctx)
{
    // The shot is stuffed: they end up flat on their face under the sprawler's hips.
    ++m_stats.sprawls;
    shooter.mt = -1.0f;
    shooter.stun = std::max(shooter.stun, 1.4f);
    bodyFor(shooter.id).balance = 5.0f;
    if (shooter.id == 0) {
        ctx.player.knockDown(forwardOf(ctx.player.yaw()) * 0.6f + glm::vec3(0.0f, 0.2f, 0.0f));
        m_lastCombo = "Sprawled on";
    } else if (Pedestrian* p = ctx.peds.find(shooter.id)) {
        if (p->state != S::Ragdoll)
            ctx.peds.injure(*p, forwardOf(p->yaw) * 0.6f + glm::vec3(0.0f, 0.2f, 0.0f), std::max(p->injury, 0.15f));
        if (p->active)
            p->active->setStayDown(1.0f);
        if (shooter.targetIsPlayer)
            m_lastCombo = "Sprawl!";
    }
    m_lastComboTime = m_time;
}

void FightSystem::kickCaught(Fighter& kicker, Fighter& catcher, Context& ctx)
{
    (void)ctx;
    ++m_stats.catches;
    kicker.mt = -1.0f;
    kicker.landed = true;
    kicker.legCaught = kCaughtFor;
    kicker.stun = std::max(kicker.stun, kCaughtFor);
    bodyFor(kicker.id).balance = 8.0f; // hopping on one leg
    catcher.caught = kCaughtFor;
    catcher.caughtId = kicker.id;
    catcher.counterWindow = kCaughtFor;
    catcher.counterKind = 4;
    catcher.cooldown = 0.0f;
    catcher.guarding = false;
}

std::vector<uint32_t> FightSystem::fightingPlayer() const
{
    std::vector<uint32_t> ids;
    for (const Fighter& f : m_npcs)
        if (f.targetIsPlayer)
            ids.push_back(f.id);
    return ids;
}

bool FightSystem::forceMove(uint32_t pedId, MoveId move)
{
    Fighter* f = npc(pedId);
    if (!f || f->mt >= 0.0f || (f->act != Act::Idle && f->act != Act::Block))
        return false;
    f->stun = 0.0f;
    f->act = Act::Idle;
    startMove(*f, move, false, "");
    f->cooldown = moveLength(*f) + 0.6f;
    return true;
}

void FightSystem::setFighter(uint32_t pedId, StyleId style, Temper temper, float skill)
{
    if (Fighter* f = npc(pedId)) {
        f->style = style;
        f->temper = temper;
        f->skill = skill;
    }
}

const FightBody* FightSystem::bodyOf(uint32_t pedId) const
{
    auto it = m_bodies.find(pedId);
    return it == m_bodies.end() ? nullptr : &it->second;
}

FightBody& FightSystem::bodyFor(uint32_t pedId)
{
    auto it = m_bodies.find(pedId);
    if (it != m_bodies.end())
        return it->second;
    FightBody b;
    if (pedId == 0) {
        b.chin = 1.6f; // Teo takes a punch (and the body model's resilience does the rest)
    } else {
        // Chins vary a lot: some people fold to a jab, some walk through a hook.
        const uint64_t h = hashOf(pedId, 0xC417);
        b.chin = 0.72f + 0.6f * float(h % 1000u) / 1000.0f;
        if (const Fighter* f = npc(pedId))
            if (f->temper == Temper::Trained)
                b.chin += 0.2f;
    }
    return m_bodies.emplace(pedId, b).first->second;
}

void FightSystem::heal(float hours)
{
    for (auto& kv : m_bodies)
        kv.second.heal(hours);
}

// --------------------------------------------------------------------------------------------
// Everyone else

void FightSystem::endFight(Pedestrian& p, Fighter& f, Context& ctx, bool flee)
{
    if (m_ctl.hold != Hold::None && m_ctl.by == p.id)
        endHold(ctx, false);
    if (auto it = m_bodies.find(p.id); it != m_bodies.end())
        it->second.endFight();
    p.inFight = false;
    p.held = false;
    p.stance = Stance{};
    if (m_me.holding == p.id)
        release(m_me, ctx);
    glm::vec3 from = p.position - forwardOf(p.yaw) * 3.0f;
    if (f.targetIsPlayer)
        from = ctx.player.feet();
    else if (Pedestrian* t = ctx.peds.find(f.target))
        from = t->position;
    if (p.state == S::Fighting) {
        if (flee) {
            ctx.peds.flee(ctx.world, p, from);
        } else {
            p.state = S::Startled;
            p.stateTime = 1.0f;
            p.threat = from;
        }
    }
}

void FightSystem::stepNpc(Fighter& f, Pedestrian& p, Context& ctx, float dt, FightEvents& out)
{
    f.t += dt;
    f.stun = std::max(0.0f, f.stun - dt);
    f.cooldown -= dt;
    f.think -= dt;
    f.counterWindow = std::max(0.0f, f.counterWindow - dt);
    FightBody& body = bodyFor(f.id);
    if (f.mt < 0.0f && !f.guarding)
        f.stamina = std::min(std::max(body.gas, 25.0f), f.stamina + dt * 10.0f * body.breathing());
    if (f.checkT >= 0.0f) {
        f.checkT += dt;
        if (f.checkT > 0.55f)
            f.checkT = -1.0f;
    }
    f.caught = std::max(0.0f, f.caught - dt);
    f.legCaught = std::max(0.0f, f.legCaught - dt);
    Stance& st = f.stance;
    st.time += dt;
    st.bounce += dt;

    // Out of it: dead, out cold, down for good, or they ran.
    if (p.wounds.dead || !p.wounds.conscious() || p.state == S::Down || p.state == S::Carried || p.hidden) {
        if (p.carried != 0) {
            const glm::vec3 hand = p.bones[ForeArmR].position + p.bones[ForeArmR].rotation * glm::vec3(0, -0.36f, 0);
            dropWeapon(p.carried, p.carriedRounds, hand, glm::vec3(rnd() - 0.5f, 1.2f, rnd() - 0.5f));
            p.carried = 0;
        }
        endFight(p, f, ctx, false);
        return;
    }
    if (p.state == S::Ragdoll || p.state == S::GettingUp) {
        f.mt = -1.0f;
        f.guarding = false;
        if (f.act == Act::Held || f.act == Act::Struggle)
            f.act = Act::Idle;
        // Knocked off their feet with something in hand: it goes flying.
        if (p.carried != 0 && p.active && p.active->mode() != motion::ActiveRagdoll::Mode::Balancing) {
            const glm::vec3 hand = p.bones[ForeArmR].position + p.bones[ForeArmR].rotation * glm::vec3(0, -0.36f, 0);
            dropWeapon(p.carried, p.carriedRounds, hand, glm::vec3(rnd() * 2.0f - 1.0f, 1.8f, rnd() * 2.0f - 1.0f));
            p.carried = 0;
            st.weapon = 0;
        }
        return;
    }
    if (p.state != S::Fighting) {
        // Ran from gunfire, or something else took over.
        endFight(p, f, ctx, false);
        p.inFight = false;
        return;
    }
    p.orders.hasGoal = false;
    p.orders.hasFace = false;
    st.mode = Stance::Mode::Stand;
    st.weapon = stanceWeapon(p.carried);

    // Held in the player's clinch: the player's step places them.
    if (m_ctl.hold != Hold::None && m_ctl.by == p.id) {
        // On Teo (stepControl moves them and picks their knees, punches and squeezes).
        p.orders.hasGoal = false;
        p.velocity = glm::vec2(0.0f);
        f.mt = -1.0f;
        return;
    }
    if (f.act == Act::Held) {
        st.mode = Stance::Mode::Held;
        st.moveTime = -1.0f;
        p.stance = st;
        return;
    }

    // Their target.
    glm::vec3 tPos(0.0f), tChest(0.0f);
    bool valid = false;
    bool targetDown = false;
    const Fighter* tf = nullptr;
    if (f.targetIsPlayer) {
        tPos = ctx.player.feet();
        tChest = ctx.player.bones()[Chest].position;
        valid = ctx.playerOnFoot && flatDist(tPos, p.position) < 28.0f;
        targetDown = ctx.player.state() != Player::State::OnFoot;
        tf = &m_me;
    } else if (Pedestrian* t = ctx.peds.find(f.target)) {
        tPos = t->position;
        tChest = t->bones[Chest].position;
        valid = !t->wounds.dead && t->wounds.conscious() && t->state != S::Down && t->state != S::Carried &&
                (t->inFight || t->state == S::Ragdoll || t->state == S::GettingUp) && flatDist(tPos, p.position) < 28.0f;
        targetDown = !upright(*t);
        tf = npc(t->id);
    }
    if (valid)
        f.lastSeen = m_time;
    if (!valid) {
        // Find someone else in this brawl on the other side; else it's over.
        Pedestrian* next = nullptr;
        float bestD = 15.0f;
        for (const Fighter& o : m_npcs) {
            if (o.id == f.id || o.brawl != f.brawl || (o.side == f.side && f.side != 0))
                continue;
            Pedestrian* op = ctx.peds.find(o.id);
            if (!op || !upright(*op))
                continue;
            const float d = flatDist(op->position, p.position);
            if (d < bestD) {
                bestD = d;
                next = op;
            }
        }
        if (next) {
            f.target = next->id;
            f.targetIsPlayer = false;
        } else {
            if (f.targetIsPlayer && rnd() < 0.5f)
                bark(p.id, pick(kWon, p.seed), m_time);
            endFight(p, f, ctx, false);
        }
        return;
    }

    const float dist = flatDist(tPos, p.position);
    const glm::vec3 toT = flatDir(p.position, tPos, forwardOf(p.yaw));
    p.orders.hasFace = true;
    p.orders.face = tChest;

    // Losing their nerve.
    const float hurt = p.wounds.severity() + p.injury * 0.5f + 0.15f * float(body.knockdowns) +
                       (body.legs() < 0.5f ? 0.2f : 0.0f) + (f.temper == Temper::Trained ? 0.0f : 0.25f * body.concussion);
    if (hurt > f.courage + 0.15f || (f.stamina < 5.0f && f.temper != Temper::Trained && rnd() < 0.01f)) {
        bark(p.id, pick(kGiveUp, p.seed + uint64_t(m_time)), m_time);
        if (p.carried != 0 && rnd() < 0.5f) {
            dropWeapon(p.carried, p.carriedRounds, p.bones[ForeArmR].position, glm::vec3(0.0f, 1.0f, 0.0f));
            p.carried = 0;
        }
        endFight(p, f, ctx, true);
        return;
    }

    // Squaring up before it starts: in each other's faces, a finger in the chest.
    if (f.act == Act::Argue) {
        st.mode = Stance::Mode::Argue;
        p.orders.hasGoal = dist > 1.1f;
        p.orders.goal = {tPos.x, tPos.z};
        p.orders.speed = 1.4f;
        p.orders.arriveWithin = 1.0f;
        f.argueFor -= dt;
        // The player walking off calms them down (once they've had time to
        // cross the gap: one picked from across the street walks over first).
        if (f.targetIsPlayer && dist > 6.0f && f.t > 1.0f + dist / 1.4f) {
            bark(p.id, "Yeah, keep walking!", m_time);
            endFight(p, f, ctx, false);
            return;
        }
        if (f.argueFor <= 0.0f) {
            f.act = Act::Idle;
            f.t = 0.0f;
            f.cooldown = 0.0f;
            if (!f.targetIsPlayer)
                bark(p.id, pick(kHitBack, p.seed), m_time);
        }
        st.moveTime = -1.0f;
        p.stance = st;
        return;
    }

    // Wrestling for the player's gun.
    if (f.act == Act::Struggle) {
        st.mode = Stance::Mode::Struggle;
        st.shake = 1.0f;
        st.reach = glm::vec3(0.0f, 1.15f, 0.42f);
        st.moveTime = -1.0f;
        p.orders.hasGoal = false;
        // Stay locked together.
        const glm::vec3 spot = tPos - toT * 0.6f;
        p.position = glm::vec3(spot.x, p.position.y, spot.z);
        p.velocity = glm::vec2(0.0f);
        // Fingers near the trigger and a muzzle pointing wherever the wrestling takes it: it goes off.
        // (Teo redirected it, so it's off his body: into the street, a wall, the ground.)
        const WeaponId sw = f.struggleForMine ? ctx.combat.current() : WeaponId(p.carried);
        f.shootIn -= dt;
        if (combat::isFirearm(sw) && !combat::isProjectile(sw) && f.shootIn <= 0.0f) {
            f.shootIn = 0.35f + 0.5f * rnd();
            const bool squeeze = f.struggleForMine ? rnd() < 0.08f : rnd() < (f.temper == Temper::Coward ? 0.08f : 0.22f);
            const int rounds = f.struggleForMine ? 1 : p.carriedRounds;
            if (squeeze && rounds > 0) {
                const float a = yawToward(toT) + (rnd() < 0.5f ? 1.0f : -1.0f) * (1.1f + rnd() * 0.9f);
                const glm::vec3 dir = glm::normalize(glm::vec3(std::sin(a), -0.15f - rnd() * 0.35f, std::cos(a)));
                const glm::vec3 muzzle = (p.bones[ForeArmR].position + ctx.player.bones()[ForeArmR].position) * 0.5f;
                ctx.combat.strayShot(sw, muzzle + dir * 0.5f, dir); // (clear of both of them: off to the side)
                if (!f.struggleForMine)
                    --p.carriedRounds;
                ++m_stats.struggleShots;
                m_lastCombo = "It went off!";
                m_lastComboTime = m_time;
            }
        }
        if (f.t > 1.7f) {
            const float needed = 5.0f + 3.0f * f.skill;
            f.act = Act::Idle;
            f.cooldown = 1.0f;
            m_me.act = Act::Idle;
            if (!f.struggleForMine) {
                // Their gun: stripped (the T), or they rip it back and shove him off.
                if (float(m_me.mash) >= needed) {
                    ++m_stats.gunsTaken;
                    playerDisarms(ctx, f, p, out, true); // (the struggle decided it)
                } else {
                    motion::Hit h;
                    h.kind = motion::Hit::Kind::Push;
                    h.bone = Chest;
                    h.impulse = toT * 80.0f;
                    ctx.player.stagger(h);
                    m_lastCombo = "They tore it back";
                    m_lastComboTime = m_time;
                }
                m_me.mash = 0;
                p.stance = st;
                return;
            }
            if (float(m_me.mash) >= needed) {
                ++m_stats.gunsKept;
                // Kept it: shove them off.
                motion::Hit h;
                h.kind = motion::Hit::Kind::Push;
                h.bone = Chest;
                h.impulse = toT * -120.0f;
                ctx.peds.stagger(p, h);
                m_lastCombo = "Kept your weapon";
                m_lastComboTime = m_time;
            } else {
                playerLosesWeapon(ctx, f, p, out);
            }
            m_me.mash = 0;
        }
        p.stance = st;
        return;
    }

    if (f.stun > 0.0f) {
        st.mode = f.legCaught > 0.0f ? Stance::Mode::Stand : Stance::Mode::Dazed;
        st.check += ((f.legCaught > 0.0f ? 1.0f : 0.0f) - st.check) * std::min(1.0f, dt * 22.0f);
        st.moveTime = -1.0f;
        f.mt = -1.0f;
        f.guarding = false;
        if (f.legCaught > 0.0f) {
            // Hopping, held by the leg at arm's length.
            p.orders.hasGoal = false;
            p.velocity = glm::vec2(0.0f);
            const glm::vec3 spot = tPos - toT * 0.95f;
            p.position = glm::vec3(spot.x, p.position.y, spot.z);
        }
        p.stance = st;
        return;
    }

    // Defence: they see it coming (sometimes). Throw the same thing three times running and
    // they're waiting for it: no tell needed, and they'll pull their own punch to meet it.
    const bool read = tf && tf->id == 0 && f.seenRepeat >= 3 && tf->move == f.seenMove && tf->mt >= 0.0f && !tf->landed &&
                      !tf->feint && m_me.target == p.id;
    if (read && f.mt >= 0.0f && !f.landed)
        f.mt = -1.0f; // bail on their own shot to meet it
    if (tf && tf->mt >= 0.0f && !tf->landed && dist < 2.2f && (f.think <= 0.0f || read) && f.mt < 0.0f) {
        const bool atMe = (tf->id == 0 && m_me.target == p.id) || (tf->id != 0 && !tf->targetIsPlayer && tf->target == p.id);
        // They only react once the tell shows (a dipping shoulder, loading hips): trained
        // fighters hide it longer, brawlers telegraph it from the start.
        const MoveBody& tb = moveBody(tf->move);
        const MoveInfo& tmi = moveInfo(tf->move);
        const float tellAt = tmi.windup / std::max(speedOf(*tf), 0.1f) * (1.0f - tb.tell);
        if (atMe && (tf->mt >= tellAt * 0.6f || read)) {
            f.think = 0.6f;
            const bool hidden = tf->id == 0 || tf->temper == Temper::Trained;
            const float react = f.skill * 0.75f * styleInfo(f.style).defence * (0.6f + 0.8f * tb.tell) * (hidden ? 0.85f : 1.1f) *
                                (0.6f + 0.4f * body.balance / 100.0f) * (body.rocked > 0.0f ? 0.3f : 1.0f) *
                                body.sight(faceSide(tf->move, tf->stance.southpaw)); // (a shut eye doesn't see it coming)
            if (read)
                ++m_stats.reads;
            if (rnd() < (read ? std::max(react, 0.85f) : react)) {
                const bool trained = f.temper == Temper::Trained || read;
                if (tf->move == MoveId::DoubleLeg && rnd() < styleInfo(f.style).sprawl * (0.4f + 0.6f * f.skill)) {
                    f.act = Act::Slip;
                    f.t = 0.0f;
                    f.dodge = 2; // hips back: sprawl
                    f.slipDir = 0.0f;
                } else if (tmi.target == Target::Legs && (trained || rnd() < f.skill * 0.5f) && f.checkT < 0.0f) {
                    f.checkT = 0.0f; // shin up
                } else if (trained && tb.straight && tmi.target == Target::Head && rnd() < 0.5f) {
                    f.act = Act::Slip;
                    f.t = 0.0f;
                    f.dodge = 0;
                    f.slipDir = rnd() < 0.5f ? -1.0f : 1.0f;
                } else if (trained && tb.looping && tmi.target == Target::Head && rnd() < 0.45f) {
                    f.act = Act::Slip;
                    f.t = 0.0f;
                    f.dodge = 1; // under it
                    f.slipDir = 0.0f;
                } else if (tmi.lunge < 0.3f && rnd() < 0.2f * f.skill) {
                    f.act = Act::Slip;
                    f.t = 0.0f;
                    f.dodge = 2; // lean back out of range
                    f.slipDir = 0.0f;
                } else {
                    f.guarding = true;
                    f.guardSince = rnd() < f.skill * 0.4f ? 0.0f : 0.25f; // a good one parries
                }
            }
        }
    }
    if (f.guarding) {
        f.guardSince += dt;
        if (f.guardSince > 0.75f)
            f.guarding = false;
    }
    if (f.act == Act::Slip && f.t > 0.5f)
        f.act = Act::Idle;

    // The weapon they hold decides their range.
    const WeaponId w = WeaponId(p.carried);
    const float range = w == WeaponId::Pistol ? 6.0f : w == WeaponId::Bat ? 1.35f : 0.95f;
    // Close enough to throw: people keep a little room between them (bumping, personal space), so two
    // brawlers can settle ~1.25 m apart. That has to count as in range (a jab reaches ~1.35 m), or they
    // circle each other for ever without a punch.
    const float throwRange = w == WeaponId::Pistol ? range + 0.2f : range + 0.45f;
    // Footwork.
    if (f.mt >= 0.0f) {
        const MoveInfo& mi = moveInfo(f.move);
        const float windup = mi.windup / speedOf(f);
        if (f.mt < windup && mi.lunge > 0.0f && dist > 0.8f) {
            const float step = std::min(mi.lunge / windup * dt, dist - 0.75f);
            p.position += toT * std::max(step, 0.0f);
        }
    } else if (targetDown) {
        // They're down: stand over them, but don't kick a man while he's down (mostly).
        p.orders.hasGoal = dist > 2.2f;
        p.orders.goal = {tPos.x - toT.x * 1.8f, tPos.z - toT.z * 1.8f};
        p.orders.speed = 1.4f;
        p.orders.arriveWithin = 0.4f;
        if (f.targetIsPlayer && f.t > 0.0f && std::fmod(f.t, 5.0f) < dt)
            bark(p.id, pick(kWon, p.seed + uint64_t(f.t)), m_time);
        // Grapplers (and hotheads) don't stand over him: they get on top of him.
        // (not straight back on him after he's fought his way out: that's a reset, back to the feet)
        if (f.targetIsPlayer && dist < 2.0f && p.carried == 0 && f.stun <= 0.0f && f.cooldown <= 0.0f &&
            (styleInfo(f.style).takesYouDown || f.temper == Temper::Hothead) && rnd() < dt * 0.8f)
            tryHoldPlayer(f, p, ctx, Hold::Mounted);
    } else if (dist > throwRange) {
        p.orders.hasGoal = true;
        p.orders.goal = {tPos.x - toT.x * range * 0.85f, tPos.z - toT.z * range * 0.85f};
        p.orders.speed = dist > 5.0f ? 4.8f : 2.2f;
        p.orders.arriveWithin = 0.25f;
    } else if (body.balance < 35.0f || (body.rocked > 0.0f && f.temper != Temper::Hothead)) {
        // Hurt or off balance: back off and get the feet under them (hotheads just keep swinging).
        p.orders.hasGoal = true;
        const glm::vec3 back = p.position - toT * 1.2f;
        p.orders.goal = {back.x, back.z};
        p.orders.speed = 1.3f;
        p.orders.arriveWithin = 0.3f;
        f.cooldown = std::max(f.cooldown, 0.3f);
    } else if (dist < range * 0.6f) {
        p.orders.hasGoal = true;
        const glm::vec3 back = p.position - toT * 0.7f;
        p.orders.goal = {back.x, back.z};
        p.orders.speed = 1.6f;
        p.orders.arriveWithin = 0.2f;
    } else {
        // Circle, feinting.
        if (rnd() < dt * 0.5f)
            f.circle = -f.circle;
        const glm::vec3 side(toT.z * f.circle, 0.0f, -toT.x * f.circle);
        const glm::vec3 to = p.position + side * 0.8f;
        p.orders.hasGoal = true;
        p.orders.goal = {to.x, to.z};
        p.orders.speed = 0.9f;
        p.orders.arriveWithin = 0.1f;
    }

    if (p.orders.hasGoal)
        p.orders.speed *= body.footwork(); // a dead leg, a dug-in liver, wobbly legs: slower feet

    // Attack.
    if (f.mt < 0.0f && f.cooldown <= 0.0f && !targetDown && f.act != Act::Slip && f.checkT < 0.0f) {
        if (w == WeaponId::Pistol && f.targetIsPlayer) {
            st.weapon = 3;
            f.shootIn -= dt;
            if (f.shootIn <= 0.0f && dist < 22.0f) {
                f.shootIn = 0.7f + rnd() * 0.9f;
                if (p.carriedRounds <= 0) {
                    // Empty: pistol-whip range, or just come at you.
                    p.carried = uint8_t(WeaponId::Fists);
                } else {
                    --p.carriedRounds;
                    const glm::vec3 muzzle = p.bones[ForeArmR].position + p.bones[ForeArmR].rotation * glm::vec3(0.0f, -0.45f, 0.0f);
                    const float speed = glm::length(ctx.player.velocity());
                    const bool hit = rnd() < std::clamp(0.6f - dist * 0.025f - speed * 0.04f, 0.08f, 0.7f);
                    combat::ShotEvent s;
                    s.weapon = WeaponId::Pistol;
                    s.muzzle = muzzle;
                    s.end = hit ? tChest : tChest + glm::vec3(rnd() - 0.5f, rnd() - 0.3f, rnd() - 0.5f) * 3.0f;
                    s.hit = hit;
                    ctx.combat.pushShot(s);
                    p.orders.lastShot = ctx.time;
                    Disturbance d;
                    d.kind = Disturbance::Kind::Gunshot;
                    d.position = muzzle;
                    d.radius = 70.0f;
                    d.crime = false; // (not the player's crime)
                    d.what = "shots fired";
                    out.disturbances.push_back(d);
                    if (hit) {
                        PlayerHit h;
                        h.gun = true;
                        h.damage = 10.0f + rnd() * 8.0f;
                        const float z = rnd();
                        h.zone = z < 0.07f ? 0 : z < 0.6f ? 1 : z < 0.8f ? 2 : 3;
                        h.from = muzzle;
                        h.source = p.id;
                        h.impulse = toT * 18.0f;
                        out.playerHits.push_back(h);
                    }
                }
            }
            if (dist > 1.6f) {
                p.stance = st;
                return;
            }
        }
        if (dist <= throwRange) {
            // Brawlers grab for the gun in your hand when they get close enough.
            const WeaponId yours = ctx.combat.current();
            if (f.targetIsPlayer && combat::isFirearm(yours) && dist < 1.35f && f.temper != Temper::Coward &&
                f.temper != Temper::Average && rnd() < 0.35f && m_me.act == Act::Idle) {
                f.act = Act::Struggle;
                f.t = 0.0f;
                f.struggleForMine = true;
                m_me.act = Act::Struggle;
                m_me.mash = 0;
                m_me.t = 0.0f;
                bark(p.id, pick(kGunGrab, p.seed + uint64_t(m_time)), m_time);
                p.stance = st;
                return;
            }
            // Tie him up: a collar tie or a body lock (grapplers love it, Muay Thai fighters want the
            // plum for the knees, brawlers just grab and hold on).
            if (f.targetIsPlayer && w == WeaponId::Fists && dist < range + 0.2f && m_ctl.hold == Hold::None && m_me.mt < 0.0f &&
                (m_me.act == Act::Idle || m_me.act == Act::Block) && f.stun <= 0.0f &&
                f.seenRepeat < 2) { // (reading the same shot coming again: they'd rather meet it)
                const StyleInfo& gs = styleInfo(f.style);
                const float want = std::max(0.0f, gs.grappling - 0.9f) * 0.14f +
                                   (gs.clinchStrike == MoveId::ClinchKnee && gs.kickPower > 1.15f ? 0.05f : 0.0f) +
                                   (f.temper == Temper::Hothead ? 0.02f : 0.0f);
                if (rnd() < want && tryHoldPlayer(f, p, ctx, Hold::Clinch)) {
                    p.stance = st;
                    return;
                }
            }
            MoveId m;
            bool finisher = false;
            std::string combo;
            if (w == WeaponId::Knife) {
                static const MoveId knife[] = {MoveId::KnifeSlash, MoveId::KnifeBackhand, MoveId::KnifeStab};
                m = knife[size_t(rnd() * 2.99f)];
            } else if (w == WeaponId::Bat) {
                static const MoveId bat[] = {MoveId::BatSwing, MoveId::BatBackhand, MoveId::BatOverhead};
                m = bat[size_t(rnd() * 2.99f)];
            } else if (w == WeaponId::Pistol) {
                m = MoveId::PistolWhip;
            } else {
                const StyleInfo& si = styleInfo(f.style);
                const float kickChance = si.kickPower > 1.1f ? 0.45f : si.kickPower < 0.7f ? 0.15f : 0.3f;
                char c = rnd() < kickChance ? 'K' : 'L';
                if (f.caught > 0.0f) {
                    // Holding Teo's kicking leg: sweep the other one out, or punch him off it.
                    m = rnd() < 0.6f ? si.catchCounter : si.counter;
                    if (moveInfo(m).grapple && m != MoveId::Trip)
                        m = MoveId::FootSweep;
                    f.caught = 0.0f;
                    f.counter = true;
                    finisher = true;
                    ++m_stats.counters;
                } else if (f.counterWindow > 0.0f && rnd() < 0.4f + 0.6f * f.skill) {
                    m = f.counterKind == 2 ? si.duckCounter : si.counter;
                    f.counterWindow = 0.0f;
                    finisher = true;
                    ++m_stats.counters;
                } else {
                    m = nextMove(f.style, f.presses, c, finisher, combo);
                    // Grapplers shoot for takedowns now and then.
                    if (moveInfo(m).grapple && m != MoveId::DoubleLeg)
                        m = MoveId::Cross;
                    if (si.grappling > 1.3f && rnd() < 0.12f)
                        m = MoveId::DoubleLeg;
                }
            }
            startMove(f, m, finisher, combo);
            // Keep the combo going (aggressive people throw more).
            f.cooldown = (0.25f + rnd() * 0.8f) / (0.4f + f.aggression);
            if (rnd() < f.aggression * 0.6f)
                f.cooldown = 0.0f;
            else
                f.presses.clear();
        }
    }

    // The move in progress.
    if (f.mt >= 0.0f) {
        f.mt += dt;
        const MoveInfo& mi = moveInfo(f.move);
        if (!f.landed && f.mt >= mi.windup / speedOf(f))
            land(f, ctx, out);
        if (f.mt >= moveLength(f))
            f.mt = -1.0f;
    }

    // The pose.
    st.moveTime = f.mt;
    st.move = uint8_t(f.move);
    {
        const MoveInfo& mi = moveInfo(f.move);
        const float spd = speedOf(f);
        st.windup = mi.windup / spd;
        st.active = mi.active / spd;
        st.recovery = mi.recovery / spd;
    }
    st.guard = f.temper == Temper::Trained ? 1.0f : f.temper == Temper::Hothead ? 0.7f : 0.45f;
    if (f.stamina < 15.0f)
        st.guard *= 0.5f;
    st.block += ((f.guarding ? 1.0f : 0.0f) - st.block) * std::min(1.0f, dt * 18.0f);
    const float dodgeArc = f.act == Act::Slip ? std::sin(std::min(1.0f, f.t / 0.45f) * kPi) : 0.0f;
    const float slipTarget = f.dodge == 0 ? f.slipDir * dodgeArc : 0.0f;
    st.slip += (slipTarget - st.slip) * std::min(1.0f, dt * 20.0f);
    st.duck += ((f.dodge == 1 ? dodgeArc : 0.0f) - st.duck) * std::min(1.0f, dt * 20.0f);
    st.pull += ((f.dodge == 2 ? dodgeArc : 0.0f) - st.pull) * std::min(1.0f, dt * 20.0f);
    st.check += ((f.checkT >= 0.0f || f.legCaught > 0.0f ? 1.0f : 0.0f) - st.check) * std::min(1.0f, dt * 22.0f);
    st.wobble += ((body.rocked > 0.0f ? std::min(1.0f, body.rocked) : 0.0f) - st.wobble) * std::min(1.0f, dt * 4.0f);
    if (body.balance < 35.0f || body.rocked > 0.0f)
        st.guard *= 0.6f;
    p.stance = st;
}

// --------------------------------------------------------------------------------------------
// Someone has hold of Teo


const char* FightSystem::groundName(GroundPos g)
{
    switch (g) {
    case GroundPos::Guard: return "In their guard";
    case GroundPos::HalfGuard: return "Half guard";
    case GroundPos::SideControl: return "Side control";
    case GroundPos::Mount: return "Mount";
    case GroundPos::Back: return "Their back";
    }
    return "";
}

bool FightSystem::startGround(uint32_t pedId, GroundPos g)
{
    if (!npc(pedId))
        return false;
    m_wantGround = pedId;
    m_wantGroundPos = g;
    return true;
}

bool FightSystem::startHold(uint32_t pedId, Hold h)
{
    const Fighter* f = npc(pedId);
    if (!f || !f->targetIsPlayer || h == Hold::None)
        return false;
    m_wantHold = pedId;
    m_wantHoldKind = h;
    m_wantHoldFor = 0.0f;
    return true;
}

bool FightSystem::tryHoldPlayer(Fighter& f, Pedestrian& p, Context& ctx, Hold h)
{
    Player& pl = ctx.player;
    if (m_ctl.hold != Hold::None || m_ctl.outFor > 0.0f || m_time - m_ctl.last < 2.5f || !ctx.playerOnFoot || pl.stayDown || p.carried != 0 ||
        !upright(p) || p.state != S::Fighting)
        return false;
    if (h == Hold::Clinch || h == Hold::Pinned) {
        if (pl.state() != Player::State::OnFoot || m_me.act == Act::Struggle || m_me.act == Act::Clinch || m_me.act == Act::Ground ||
            m_me.act == Act::Slam || ctx.combat.current() != WeaponId::Fists)
            return false;
    } else if (pl.state() != Player::State::Ragdoll) {
        return false;
    }
    m_ctl = Control{};
    m_ctl.hold = h;
    m_ctl.by = p.id;
    m_ctl.next = 0.7f + 0.4f * rnd();
    f.act = h == Hold::Mounted ? Act::Ground : Act::Clinch;
    f.holdingPlayer = true;
    f.mt = -1.0f;
    f.t = 0.0f;
    m_lastFighting = m_time;
    if (h == Hold::Mounted) {
        pl.pinned = true;
        ++m_stats.mountsOnTeo;
        bark(p.id, pick(kOnTop, p.seed + uint64_t(m_time)), m_time);
        m_lastCombo = "Mounted";
    } else {
        ++m_stats.clinchesOnTeo;
        bark(p.id, pick(kTieUp, p.seed + uint64_t(m_time)), m_time);
        m_lastCombo = "Tied up";
    }
    m_lastComboTime = m_time;
    return true;
}

void FightSystem::endHold(Context& ctx, bool escaped)
{
    if (m_ctl.hold == Hold::None)
        return;
    if (Fighter* f = npc(m_ctl.by)) {
        if (f->act == Act::Clinch || f->act == Act::Ground)
            f->act = Act::Idle;
        f->holdingPlayer = false;
        f->cooldown = std::max(f->cooldown, escaped ? 2.5f : 0.6f); // (escaped: time for him to get up)
        f->stun = std::max(f->stun, escaped ? 0.5f : 0.0f);
    }
    if (Pedestrian* p = ctx.peds.find(m_ctl.by))
        p->held = false;
    if (escaped)
        ++m_stats.teoEscapes;
    const float outFor = m_ctl.outFor;
    m_ctl = Control{};
    m_ctl.outFor = outFor;
    m_ctl.last = m_time;
    ctx.player.pinned = outFor > 0.0f;
    if (escaped && ctx.player.state() == Player::State::Ragdoll)
        ctx.player.getUpSoon();
    if (m_me.act == Act::Held)
        m_me.act = Act::Idle;
}

float FightSystem::blackout() const
{
    if (m_ctl.outFor > 0.0f)
        return std::min(1.0f, m_ctl.outFor);
    if (m_ctl.hold == Hold::Choked)
        return std::pow(std::clamp(m_ctl.choke, 0.0f, 1.0f), 1.6f) * 0.9f;
    return 0.0f;
}

void FightSystem::stepControl(const FightInput& in, Context& ctx, float dt, FightEvents& out)
{
    Player& pl = ctx.player;
    if (m_wantHold != 0) {
        // (tests) put them on him now
        const Hold h = m_wantHoldKind;
        Pedestrian* wp = ctx.peds.find(m_wantHold);
        Fighter* wf = wp ? npc(wp->id) : nullptr;
        m_wantHold = 0;
        const bool sweep = m_wantHoldFor > 0.0f;
        if (sweep && pl.state() == Player::State::OnFoot)
            wp = nullptr; // (he got up before they could come on top)
        if (wp && wf && h == Hold::Choked && m_ctl.hold == Hold::Mounted && m_ctl.by == wp->id) {
            m_ctl.hold = Hold::Choked; // (already on him by themselves)
            m_ctl.choke = 0.15f;
            m_ctl.t = 0.0f;
        } else if (wp && wf && m_ctl.hold == Hold::None) {
            m_ctl.last = -100.0f;
            if ((h == Hold::Mounted || h == Hold::Choked) && pl.state() == Player::State::OnFoot)
                pl.knockDown(glm::vec3(0.0f, 0.5f, 0.0f));
            const Hold base = h == Hold::Choked || h == Hold::Mounted ? Hold::Mounted : Hold::Clinch;
            if (base == Hold::Clinch || pl.state() == Player::State::Ragdoll) {
                if (tryHoldPlayer(*wf, *wp, ctx, base) && h != base) {
                    if (h == Hold::Pinned) {
                        m_ctl.wall = findEnvironmentAt(pl.bones()[Head].position, pl.bones()[Chest].position, ctx);
                        if (m_ctl.wall.found)
                            m_ctl.hold = Hold::Pinned;
                    } else {
                        m_ctl.hold = Hold::Choked;
                        m_ctl.choke = 0.15f;
                    }
                }
            } else {
                m_wantHold = wp->id; // (wait for the fall)
                m_wantHoldKind = h;
            }
            if (sweep && m_ctl.hold == Hold::None && m_wantHold == 0) {
                m_wantHold = wp->id; // (a sweep: wait for them to come up on top)
                m_wantHoldKind = h;
            }
        }
    }
    m_wantHoldFor = m_ctl.hold != Hold::None ? 0.0f : std::max(0.0f, m_wantHoldFor - dt);
    if (m_ctl.hold == Hold::None && m_ctl.outFor <= 0.0f)
        pl.pinned = false;
    // Choked or knocked out: he lies there a while.
    if (m_ctl.outFor > 0.0f) {
        m_ctl.outFor -= dt;
        pl.pinned = m_ctl.outFor > 0.0f;
        if (!pl.pinned && pl.state() == Player::State::Ragdoll)
            pl.getUpSoon(); // (coming round)
        m_me.stun = std::max(m_me.stun, 0.5f);
        if (m_ctl.hold == Hold::None)
            return;
    }
    if (m_ctl.hold == Hold::None)
        return;
    Pedestrian* p = ctx.peds.find(m_ctl.by);
    Fighter* f = p ? npc(p->id) : nullptr;
    if (!p || !f || !upright(*p) || p->state != S::Fighting || !p->wounds.conscious() || !ctx.playerOnFoot || pl.stayDown ||
        m_ctl.t > 25.0f) {
        endHold(ctx, false);
        return;
    }
    const bool standing = m_ctl.hold == Hold::Clinch || m_ctl.hold == Hold::Pinned;
    if (standing && pl.state() != Player::State::OnFoot) {
        // Knocked off his feet in there: a grappler follows him down, anyone else lets go.
        const bool follow = styleInfo(f->style).takesYouDown && pl.state() == Player::State::Ragdoll;
        m_ctl.hold = follow ? Hold::Mounted : Hold::None;
        if (!follow) {
            endHold(ctx, false);
            return;
        }
        m_ctl.position = 0.0f;
        m_ctl.t = 0.0f;
        f->act = Act::Ground;
        pl.pinned = true;
        ++m_stats.mountsOnTeo;
    }
    if (!standing && pl.state() == Player::State::OnFoot) {
        endHold(ctx, false); // somehow up again
        return;
    }
    m_ctl.t += dt;
    m_ctl.next -= dt;
    m_ctl.teoCd = std::max(0.0f, m_ctl.teoCd - dt);
    m_lastFighting = m_time;
    const StyleInfo& ns = styleInfo(f->style);
    const StyleInfo& ms = styleInfo(m_style);
    FightBody& tb = bodyFor(0);
    Fighter& me = m_me;
    const float teoGas = std::clamp(me.stamina / 40.0f, 0.25f, 1.0f);
    const float theirGas = f->stamina > 15.0f ? 1.0f : 0.5f;
    const float skill = 0.6f + 0.8f * f->skill;
    auto spend = [&](float s) { me.stamina = std::max(0.0f, me.stamina - s); };
    auto held = [&](size_t before) {
        for (size_t i = before; i < out.playerHits.size(); ++i) {
            out.playerHits[i].held = true;
            out.playerHits[i].knockdown = false;
            out.playerHits[i].impulse *= 0.2f;
        }
    };
    const glm::vec3 feet = pl.feet();

    if (standing) {
        // --- Tied up on his feet ---------------------------------------------------------------
        glm::vec3 toThem = flatDir(feet, p->position, forwardOf(pl.yaw()));
        if (m_ctl.hold == Hold::Pinned) {
            toThem = m_ctl.wall.normal;
            const glm::vec3 wallFoot(m_ctl.wall.point.x, feet.y, m_ctl.wall.point.z);
            const glm::vec3 stand = wallFoot + m_ctl.wall.normal * 0.36f;
            const glm::vec3 go = flat(stand - feet);
            pl.fightDrive = glm::length(go) > 0.08f ? go * 3.5f : glm::vec3(0.0f);
        }
        pl.fightRooted = glm::length(pl.fightDrive) < 0.01f;
        pl.aimYaw = yawToward(toThem);
        pl.weaponHold.aiming = true;
        const glm::vec3 spot = feet + toThem * 0.56f;
        p->position = glm::vec3(spot.x, p->position.y, spot.z);
        p->yaw = yawToward(-toThem);
        p->velocity = glm::vec2(0.0f);
        p->orders.hasGoal = false;
        Stance st = p->stance;
        st.mode = Stance::Mode::Clinch;
        st.reach = glm::vec3(0.0f, 1.32f, 0.5f);
        st.moveTime = -1.0f;
        st.shake = 0.3f;
        p->stance = st;

        // Them: work for inside position (faster against a wall, or with Teo out of gas or off balance).
        m_ctl.position += dt * 12.0f * ns.grappling * skill * theirGas * (m_ctl.hold == Hold::Pinned ? 1.4f : 1.0f) *
                          (tb.balance < 35.0f ? 1.3f : 1.0f) * (me.stamina < 10.0f ? 1.4f : 1.0f);
        // Him: hand fight for underhooks (LMB), knee them off (Z), break the grip (F).
        if (in.strike && me.stamina > 1.0f) {
            m_ctl.position -= 9.0f * ms.grappling * teoGas;
            spend(2.5f);
        }
        if (in.kick && m_ctl.teoCd <= 0.0f && m_ctl.position < 50.0f && me.stamina > 4.0f) {
            m_ctl.teoCd = 0.55f;
            spend(6.0f);
            me.move = ms.clinchStrike;
            me.finisher = false;
            me.counter = false;
            ++m_stats.teoKneesInClinch;
            m_ctl.position -= 6.0f;
            hitPed(me, *p, moveInfo(ms.clinchStrike), ctx, out, ms.kickPower);
            if (!upright(*p) || p->state != S::Fighting) {
                endHold(ctx, true);
                return;
            }
        }
        if (in.grab) {
            if (m_ctl.t < 0.5f)
                m_ctl.position -= 50.0f * ms.grappling; // stripped the grip before it was set
            if (m_ctl.position <= -70.0f && ms.grappling >= 1.0f && m_ctl.hold == Hold::Clinch) {
                // Reversal: he takes the clinch.
                const uint32_t id = p->id;
                endHold(ctx, true);
                ++m_stats.teoReversals;
                if (Fighter* vf = npc(id)) {
                    me.act = Act::Clinch;
                    me.holding = id;
                    me.holdingPlayer = false;
                    me.holdTime = 0.0f;
                    me.t = 0.0f;
                    vf->act = Act::Held;
                    vf->heldByPlayer = true;
                    vf->stun = 0.0f;
                    p->held = true;
                }
                m_lastCombo = "Reversed the clinch";
                m_lastComboTime = m_time;
                return;
            }
            if (m_ctl.position <= -30.0f) {
                const glm::vec3 push = toThem;
                endHold(ctx, true);
                motion::Hit h;
                h.kind = motion::Hit::Kind::Push;
                h.bone = Chest;
                h.impulse = push * 110.0f;
                ctx.peds.stagger(*p, h);
                me.counterWindow = kDodgeCounter;
                me.counterKind = 3;
                m_lastCombo = "Broke free";
                m_lastComboTime = m_time;
                return;
            }
        }
        if (m_ctl.position <= -100.0f) {
            endHold(ctx, true);
            m_lastCombo = "Broke free";
            m_lastComboTime = m_time;
            return;
        }
        m_ctl.position = std::min(m_ctl.position, 100.0f);

        if (m_ctl.next <= 0.0f) {
            m_ctl.next = (0.8f + 0.5f * rnd()) / std::max(ns.speed, 0.5f);
            if (m_ctl.position >= 100.0f) {
                if (m_ctl.hold == Hold::Pinned) {
                    // Head into the wall (or the car).
                    const glm::vec3 point = m_ctl.wall.point;
                    PlayerHit h;
                    h.damage = 15.0f;
                    h.zone = 0;
                    h.from = p->bones[ForeArmR].position;
                    h.source = p->id;
                    h.held = true;
                    out.playerHits.push_back(h);
                    tb.rocked = std::max(tb.rocked, 3.0f);
                    tb.concussion = std::min(1.0f, tb.concussion + 0.25f);
                    combat::ImpactEvent ev;
                    ev.melee = true;
                    ev.weapon = WeaponId::Bat;
                    ev.point = point;
                    ev.normal = m_ctl.wall.normal;
                    ev.direction = -m_ctl.wall.normal;
                    ev.surface = combat::Surface::World;
                    if (m_ctl.wall.car != 0) {
                        for (const auto& car : ctx.cars.cars())
                            if (car->id == m_ctl.wall.car) {
                                ctx.combat.dentCar(*car, point, m_ctl.wall.normal, 0.04f, 0.26f);
                                ev.surface = combat::Surface::CarBody;
                                ev.carId = car->id;
                                const glm::quat inv = glm::inverse(car->current.rotation);
                                ev.carPoint = inv * (point - car->current.position);
                                ev.carNormal = inv * m_ctl.wall.normal;
                            }
                    }
                    ctx.combat.pushImpact(ev);
                    pl.knockDown(m_ctl.wall.normal * 1.2f + glm::vec3(0.0f, 0.3f, 0.0f));
                    m_lastCombo = m_ctl.wall.car ? "Slammed into the car" : "Slammed into the wall";
                } else {
                    // The takedown: their throw.
                    const MoveId th = ns.throwMove == MoveId::Shove ? MoveId::Trip : ns.throwMove;
                    const MoveInfo& ti = moveInfo(th);
                    glm::vec3 push = -toThem * 2.4f + glm::vec3(0.0f, 1.0f, 0.0f);
                    if (th == MoveId::Suplex)
                        push = toThem * 3.0f + glm::vec3(0.0f, 3.6f, 0.0f); // up and over
                    else if (th == MoveId::HipThrow)
                        push = -toThem * 3.0f + glm::vec3(0.0f, 2.8f, 0.0f);
                    PlayerHit h;
                    h.damage = ti.damage * 0.45f;
                    h.zone = 1;
                    h.from = p->position;
                    h.source = p->id;
                    h.held = true;
                    out.playerHits.push_back(h);
                    pl.knockDown(push);
                    ++m_stats.takedownsOnTeo;
                    m_lastCombo = std::string("Thrown: ") + ti.name;
                    combat::ImpactEvent ev;
                    ev.surface = combat::Surface::Prop;
                    ev.melee = true;
                    ev.weapon = WeaponId::Bat;
                    ev.point = feet + glm::vec3(0.0f, 0.2f, 0.0f);
                    ctx.combat.pushImpact(ev);
                }
                m_lastComboTime = m_time;
                tb.balance = 0.0f;
                Disturbance d;
                d.kind = Disturbance::Kind::Panic;
                d.position = feet;
                d.radius = 9.0f;
                d.what = "a fight";
                out.disturbances.push_back(d);
                if (ns.takesYouDown) {
                    m_ctl.hold = Hold::Mounted;
                    m_ctl.position = 0.0f;
                    m_ctl.t = 0.0f;
                    m_ctl.next = 0.9f;
                    f->act = Act::Ground;
                    pl.pinned = true;
                    ++m_stats.mountsOnTeo;
                } else {
                    endHold(ctx, false);
                }
                return;
            }
            if (m_ctl.hold == Hold::Clinch && m_ctl.position > 35.0f && !m_ctl.wall.found) {
                // Walk him back into a wall or a car if there's one right there.
                const EnvTarget wall = findEnvironmentAt(pl.bones()[Head].position, pl.bones()[Chest].position, ctx);
                m_ctl.wall.found = true; // (looked)
                if (wall.found && glm::dot(wall.normal, toThem) > 0.3f) {
                    m_ctl.wall = wall;
                    m_ctl.hold = Hold::Pinned;
                    ++m_stats.pinsOnTeo;
                    bark(p->id, "Against the wall!", m_time);
                    m_lastCombo = m_ctl.wall.car ? "Pinned on the car" : "Pinned on the wall";
                    m_lastComboTime = m_time;
                }
            } else if (rnd() < 0.8f && f->stamina > 6.0f) {
                // Knees (or short shots) while they've got him tied up.
                const MoveId k = ns.clinchStrike == MoveId::Shove ? MoveId::ClinchKnee : ns.clinchStrike;
                f->move = k;
                f->finisher = f->counter = false;
                f->stamina = std::max(0.0f, f->stamina - moveInfo(k).stamina * 0.6f);
                const size_t before = out.playerHits.size();
                hitPlayer(*f, *p, moveInfo(k), ctx, out);
                held(before);
            }
        }
        m_prompt = "LMB  Fight for underhooks    Z  " + std::string(moveInfo(ms.clinchStrike).name) + "    F  Break free";
        return;
    }

    // --- On his back -------------------------------------------------------------------------
    const glm::vec3 pelvis = pl.bones()[Pelvis].position;
    const glm::vec3 head = pl.bones()[Head].position;
    const glm::vec3 up = flat(head - pelvis);
    const glm::vec3 along = glm::length(up) > 0.05f ? glm::normalize(up) : forwardOf(p->yaw);
    const glm::vec3 seat = m_ctl.hold == Hold::Choked ? head + along * 0.3f : m_ctl.hold == Hold::Guard ? pelvis - along * 0.45f
                                                                                                       : pelvis - along * 0.1f;
    p->position = glm::vec3(seat.x, p->position.y, seat.z);
    p->yaw = yawToward(m_ctl.hold == Hold::Choked ? -along : along);
    p->velocity = glm::vec2(0.0f);
    p->orders.hasGoal = false;
    {
        Stance st = p->stance;
        st.mode = m_ctl.hold == Hold::Choked ? Stance::Mode::Choke : Stance::Mode::Ground;
        const glm::quat inv = glm::inverse(glm::angleAxis(p->yaw, glm::vec3(0, 1, 0)));
        st.reach = inv * (head - p->position);
        st.reach.y = std::max(st.reach.y, 0.15f);
        st.shake = m_ctl.hold == Hold::Choked ? 1.0f : 0.0f;
        p->stance = st;
    }
    pl.pinned = true;
    const bool covering = in.guard;
    const float sincePunch = f->t; // (f.t: seconds since their last action on top)
    f->t += dt;
    me.stamina = std::min(std::max(tb.gas, 25.0f), me.stamina + dt * 12.0f); // (breathing on his back)
    if (m_ctl.hold == Hold::Guard) {
        // They're between his legs: they work to pass, he works to sweep, submit or stand up.
        m_ctl.position += dt * 3.5f * ns.grappling * skill * theirGas;
        const float offBase = sincePunch < 0.35f ? 1.7f : 1.0f;
        if (in.strike && me.stamina > 1.0f) {
            m_ctl.position -= 5.0f * ms.grappling * teoGas; // break their posture
            spend(2.0f);
        }
        if (in.grab && me.stamina > 5.0f) {
            m_ctl.position -= 20.0f * ms.grappling * teoGas * offBase; // off-balance them for the sweep
            spend(6.0f);
        }
        if (in.dodge && m_ctl.position < 0.0f) {
            // Technical stand-up: a hand posted, a heel to the hip, back on his feet.
            endHold(ctx, true);
            m_lastCombo = "Stood back up";
            m_lastComboTime = m_time;
            return;
        }
        if (in.kick && me.stamina > 8.0f && m_ctl.position <= -40.0f && (ms.submission == MoveId::Armbar || ms.submission == MoveId::Choke)) {
            spend(14.0f);
            const float defence = ns.grappling * (0.4f + f->skill);
            if (rnd() < std::clamp(0.35f * ms.grappling / (0.55f + 0.45f * defence), 0.05f, 0.9f)) {
                // From the bottom: a triangle (chokers) or an armbar.
                ++m_stats.subsFinished;
                if (ms.submission == MoveId::Choke) {
                    p->wounds.consciousness = 0.0f;
                    ctx.peds.injure(*p, glm::vec3(0.0f), std::max(p->injury, 0.9f));
                    m_lastCombo = "Triangle: they're out";
                } else {
                    const int arm = (p->seed & 1u) ? UpperArmL : UpperArmR;
                    ctx.peds.wound(*p, arm, damage::Cause::Blunt, 3.0f, glm::vec3(0.0f, -20.0f, 0.0f), p->bones[size_t(arm)].position,
                                   damage::Organ::Bone);
                    bark(p->id, "AAAH! My ARM!", m_time);
                    m_lastCombo = "Armbar from guard";
                }
                p->hurtByPlayer = true;
                m_lastComboTime = m_time;
                endHold(ctx, true);
                return;
            }
            ++m_stats.subsDefended;
            m_ctl.position += 25.0f; // they postured out and stacked him
            m_lastCombo = "They pulled out of it";
            m_lastComboTime = m_time;
        }
        if (m_ctl.position <= -100.0f) {
            // Swept: they go over, he comes up on top.
            const uint32_t id = p->id;
            endHold(ctx, true);
            ++m_stats.teoSweeps;
            ctx.peds.injure(*p, glm::vec3(0.0f, -0.3f, 0.0f) - along * 1.5f, std::max(p->injury, 0.05f));
            if (p->active)
                p->active->setStayDown(4.0f);
            m_wantGround = id;
            m_wantGroundPos = GroundPos::Mount;
            pl.pinned = false;
            pl.getUpSoon();
            m_lastCombo = "Swept them";
            m_lastComboTime = m_time;
            return;
        }
        if (m_ctl.position >= 100.0f) {
            m_ctl.hold = Hold::Mounted; // passed: mounted again
            m_ctl.position = 20.0f;
            m_ctl.t = 0.0f;
            m_lastCombo = "They passed your guard";
            m_lastComboTime = m_time;
            return;
        }
        if (m_ctl.next <= 0.0f) {
            m_ctl.next = (0.9f + 0.5f * rnd()) / std::max(ns.speed, 0.5f);
            if (f->stamina > 4.0f) {
                const MoveId g = ns.groundStrike;
                f->move = g;
                f->finisher = f->counter = false;
                f->t = 0.0f;
                f->stamina = std::max(0.0f, f->stamina - moveInfo(g).stamina * 0.5f);
                const size_t before = out.playerHits.size();
                hitPlayer(*f, *p, moveInfo(g), ctx, out);
                held(before);
                for (size_t i = before; i < out.playerHits.size(); ++i)
                    out.playerHits[i].damage *= covering ? 0.15f : 0.4f; // (no reach on him from in there)
            }
        }
        m_prompt = "Guard:   F  Sweep    Z  " + std::string(moveInfo(ms.submission).name) + " from guard    LMB  Break posture    Space  Stand up";
        return;
    }
    if (m_ctl.hold == Hold::Mounted) {
        m_ctl.position += dt * 6.0f * ns.grappling * skill * theirGas;
        // Him: frame and punch up (LMB), shrimp out (Z), bridge (F; best right as they post a hand to punch).
        const float offBase = sincePunch < 0.35f ? 1.8f : 1.0f;
        if (in.strike && me.stamina > 1.0f) {
            m_ctl.position -= 7.0f * ms.grappling * teoGas;
            spend(2.5f);
        }
        if (in.kick && me.stamina > 3.0f) {
            m_ctl.position -= 14.0f * ms.grappling * teoGas;
            spend(5.0f);
        }
        if (in.grab && me.stamina > 5.0f) {
            m_ctl.position -= 22.0f * ms.grappling * teoGas * offBase;
            spend(8.0f);
        }
        if (m_ctl.position <= -100.0f && ms.grappling >= 1.0f) {
            // Shrimped out and got a leg back in: they're in his guard now.
            m_ctl.hold = Hold::Guard;
            m_ctl.position = 0.0f;
            m_ctl.t = 0.0f;
            m_ctl.next = 1.0f;
            ++m_stats.guardRecovered;
            m_lastCombo = "Back to guard";
            m_lastComboTime = m_time;
            return;
        }
        if (m_ctl.position <= -100.0f) {
            const glm::vec3 off = -along;
            endHold(ctx, true);
            motion::Hit h;
            h.kind = motion::Hit::Kind::Push;
            h.bone = Pelvis;
            h.impulse = (off + glm::vec3(0.0f, 0.6f, 0.0f)) * 140.0f;
            ctx.peds.stagger(*p, h);
            m_lastCombo = "Bridged them off";
            m_lastComboTime = m_time;
            return;
        }
        m_ctl.position = std::min(m_ctl.position, 100.0f);
        if (m_ctl.next <= 0.0f) {
            m_ctl.next = (0.45f + 0.2f * rnd()) / std::max(ns.speed, 0.5f); // (~0.5 s apart, as filmed)
            if (ns.submission == MoveId::Choke && m_ctl.position >= 60.0f) {
                m_ctl.hold = Hold::Choked;
                m_ctl.choke = 0.15f;
                m_ctl.t = 0.0f;
                ++m_stats.chokesOnTeo;
                bark(p->id, pick(kChoking, p->seed + uint64_t(m_time)), m_time);
                m_lastCombo = "Choke!";
                m_lastComboTime = m_time;
            } else if (ns.submission == MoveId::Armbar && m_ctl.position >= 85.0f) {
                // The arm: straightened over the hips until something gives.
                const int arm = (p->seed & 1u) ? 1 : 0;
                tb.arm[arm] = 1.0f;
                PlayerHit h;
                h.damage = 18.0f;
                h.zone = 2;
                h.from = p->position;
                h.source = p->id;
                h.held = true;
                out.playerHits.push_back(h);
                ++m_stats.submissionsOnTeo;
                m_lastCombo = "Armbar: your arm's hurt";
                m_lastComboTime = m_time;
                bark(p->id, "Should've tapped.", m_time);
                endHold(ctx, false);
                return;
            } else if (f->stamina > 4.0f) {
                // Ground and pound.
                const MoveId g = ns.groundStrike;
                f->move = g;
                f->finisher = f->counter = false;
                f->stamina = std::max(0.0f, f->stamina - moveInfo(g).stamina * 0.5f);
                f->t = 0.0f;
                const size_t before = out.playerHits.size();
                hitPlayer(*f, *p, moveInfo(g), ctx, out);
                held(before);
                for (size_t i = before; i < out.playerHits.size(); ++i)
                    if (covering)
                        out.playerHits[i].damage *= 0.3f;
                if (tb.rocked >= 7.5f) {
                    // Out: he's done.
                    m_ctl.outFor = 6.0f;
                    m_lastCombo = "Knocked out";
                    m_lastComboTime = m_time;
                    bark(p->id, pick(kWon, p->seed + uint64_t(m_time)), m_time);
                    endHold(ctx, false);
                    endFight(*p, *f, ctx, false);
                    return;
                }
            }
        }
        m_prompt = "LMB  Frame    Z  Shrimp    F  Bridge    RMB  Cover up";
        return;
    }

    // Choked: the arm's round his neck. Pry at it (any button; with the guard up it's two hands on one arm).
    m_ctl.choke += dt * (0.12f + 0.08f * ns.grappling * f->skill) * theirGas;
    const int presses = int(in.strike) + int(in.kick) + int(in.grab);
    if (presses > 0 && me.stamina > 1.0f) {
        m_ctl.choke -= 0.03f * float(presses) * ms.grappling * teoGas * (covering ? 1.6f : 1.0f);
        spend(3.0f * float(presses));
    }
    if (m_ctl.choke >= 1.0f) {
        m_ctl.outFor = 7.0f;
        ++m_stats.teoChokedOut;
        m_lastCombo = "Choked out";
        m_lastComboTime = m_time;
        bark(p->id, pick(kWon, p->seed + uint64_t(m_time)), m_time);
        endHold(ctx, false);
        endFight(*p, *f, ctx, false); // done with him: they walk off
        return;
    }
    if (m_ctl.choke <= 0.0f) {
        m_ctl.hold = Hold::Mounted;
        m_ctl.choke = 0.0f;
        m_ctl.position = 25.0f;
        m_ctl.t = 0.0f;
        m_lastCombo = "Pried the choke off";
        m_lastComboTime = m_time;
        return;
    }
    m_prompt = "Mash LMB / Z / F  Pry the arm off (RMB: both hands)";
}

// --------------------------------------------------------------------------------------------
// Weapons changing hands

void FightSystem::playerDisarms(Context& ctx, Fighter& f, Pedestrian& p, FightEvents& out, bool sure)
{
    const StyleInfo& mine = styleInfo(m_style);
    float chance = mine.disarm + (f.stun > 0.0f ? 0.2f : 0.0f) - (f.temper == Temper::Trained ? 0.15f : 0.0f);
    const bool officer = p.role == Pedestrian::Role::Officer;
    if (officer)
        chance -= 0.1f;
    const bool success = sure || rnd() < std::clamp(chance, 0.1f, 0.97f);
    const WeaponId w = officer ? WeaponId::Pistol : WeaponId(p.carried);
    const int rounds = officer ? 15 : std::max(p.carriedRounds, combat::isFirearm(w) ? 1 : 0);
    if (success) {
        ctx.combat.give(w, rounds);
        ctx.combat.select(w);
        if (officer) {
            p.disarmed = true;
            ++out.officersHit;
        }
        p.carried = 0;
        p.carriedRounds = 0;
        f.stance.weapon = 0;
        f.stun = 0.8f;
        motion::Hit h;
        h.kind = motion::Hit::Kind::Push;
        h.bone = Chest;
        h.impulse = forwardOf(ctx.player.yaw()) * 90.0f;
        ctx.peds.stagger(p, h);
        m_lastCombo = std::string("Disarmed: ") + combat::weaponInfo(w).name;
        m_lastComboTime = m_time;
        out.messages.push_back(std::string("Took the ") + combat::weaponInfo(w).name + " off them");
        bark(p.id, "Hey! Give that back!", m_time);
        if (f.temper == Temper::Coward || f.temper == Temper::Average)
            endFight(p, f, ctx, true);
    } else {
        // They twist free and shove you off.
        motion::Hit h;
        h.kind = motion::Hit::Kind::Push;
        h.bone = Chest;
        h.impulse = forwardOf(ctx.player.yaw()) * -70.0f;
        ctx.player.stagger(h);
        m_lastCombo = "Disarm failed";
        m_lastComboTime = m_time;
        f.cooldown = 0.0f;
    }
}

void FightSystem::playerLosesWeapon(Context& ctx, Fighter& thief, Pedestrian& p, FightEvents& out)
{
    const WeaponId w = ctx.combat.current();
    if (w == WeaponId::Fists)
        return;
    const int rounds = ctx.combat.take(w);
    if (rnd() < 0.5f) {
        p.carried = uint8_t(w);
        p.carriedRounds = rounds;
        thief.stance.weapon = stanceWeapon(p.carried);
        thief.aggression = std::max(thief.aggression, 0.8f);
        out.messages.push_back(std::string("They took your ") + combat::weaponInfo(w).name + "!");
        bark(p.id, "Who's tough now?!", m_time);
    } else {
        // It goes flying in the struggle.
        const glm::vec3 at = (ctx.player.bones()[ForeArmR].position + p.bones[ForeArmR].position) * 0.5f;
        dropWeapon(uint8_t(w), rounds, at, glm::vec3(rnd() * 4.0f - 2.0f, 2.5f, rnd() * 4.0f - 2.0f));
        out.messages.push_back(std::string("The ") + combat::weaponInfo(w).name + " went flying!");
    }
}

void FightSystem::dropWeapon(uint8_t weapon, int rounds, const glm::vec3& at, const glm::vec3& velocity, int safe)
{
    if (weapon == 0 || m_pickups.size() >= 24)
        return;
    Pickup k;
    k.weapon = weapon;
    k.rounds = rounds;
    k.position = at;
    k.velocity = velocity;
    k.yaw = rnd() * 2.0f * kPi;
    k.spin = (rnd() - 0.5f) * 14.0f;
    k.dropSafe = safe < 0 ? rnd() < dropSafeShare(weapon) : safe > 0;
    k.chambered = rounds > 0;
    m_pickups.push_back(k);
}

float dropSafeShare(int weapon)
{
    // Most guns sold since the 1970s-80s pass drop tests (firing-pin blocks, transfer bars).
    // What's left on the street: old single-action revolvers, cheap zinc pistols, open-bolt SMGs.
    switch (WeaponId(weapon)) {
    case WeaponId::Pistol: return 0.88f;
    case WeaponId::Smg: return 0.7f; // (open-bolt designs slam-fire when the butt hits the ground)
    case WeaponId::Shotgun: return 0.85f;
    case WeaponId::Rifle: return 0.9f;
    case WeaponId::HuntingRifle: return 0.8f;
    default: return 1.0f;
    }
}

float dropFireChance(int weapon, bool dropSafe, bool chambered, float smack)
{
    const WeaponId w = WeaponId(weapon);
    if (!chambered || !combat::isFirearm(w) || combat::isProjectile(w))
        return 0.0f;
    // How hard it hit: nothing below ~2.5 m/s (a drop from the knee), the full risk from ~5.5
    // (head height onto concrete). Then it has to land on the hammer, the muzzle or the butt.
    const float hard = std::clamp((smack - 2.5f) / 3.0f, 0.0f, 1.0f);
    const float onTheWrongBit = 0.35f;
    if (dropSafe)
        return 0.003f * hard; // (a drop-safe gun almost never does)
    const float design = w == WeaponId::Smg ? 0.7f : w == WeaponId::Pistol ? 0.45f : 0.3f;
    return hard * onTheWrongBit * design;
}

void FightSystem::afterPhysics(Context& ctx, float dt, FightEvents& out) { stepPickups(ctx, dt, out); }

void FightSystem::stepPickups(Context& ctx, float dt, FightEvents& out)
{
    for (size_t i = 0; i < m_pickups.size();) {
        Pickup& k = m_pickups[i];
        k.age += dt;
        if (!k.resting) {
            k.velocity.y -= 9.81f * dt;
            const glm::vec3 next = k.position + k.velocity * dt;
            const RayHit h = ctx.physics.castRay(k.position + glm::vec3(0.0f, 0.05f, 0.0f), next - glm::vec3(0.0f, 0.04f, 0.0f), true);
            k.yaw += k.spin * dt;
            k.tilt += k.spin * 0.6f * dt;
            if (h.hit && glm::dot(k.velocity, h.normal) < 0.0f) {
                const float smack = -glm::dot(k.velocity, h.normal);
                k.position = h.point + h.normal * 0.03f;
                // A gun landing hard can go off.
                const WeaponId w = WeaponId(k.weapon);
                if (!k.checkedMisfire && combat::isFirearm(w) && !combat::isProjectile(w) && k.rounds > 0 && smack > 2.0f) {
                    k.checkedMisfire = true;
                    const float chance = dropFireChance(k.weapon, k.dropSafe, k.chambered, smack);
                    if (rnd() < chance) {
                        ++m_stats.dropShots;
                        const float a = k.yaw;
                        const glm::vec3 dir = glm::normalize(glm::vec3(std::sin(a), 0.05f + rnd() * 0.25f, std::cos(a)));
                        ctx.combat.strayShot(w, k.position + glm::vec3(0.0f, 0.06f, 0.0f), dir);
                        --k.rounds;
                        out.messages.push_back(std::string("A dropped ") + combat::weaponInfo(w).name + " went off!");
                        redline::log::info("Dropped gun misfired");
                        k.velocity += glm::vec3(-dir.x, 0.5f, -dir.z) * 1.5f; // the kick of it
                        k.spin += (rnd() - 0.5f) * 20.0f;
                    }
                }
                k.velocity = (k.velocity - h.normal * glm::dot(k.velocity, h.normal) * 1.35f) * 0.45f;
                k.spin *= 0.5f;
                if (glm::length(k.velocity) < 0.7f) {
                    k.resting = true;
                    k.tilt = 0.0f;
                }
            } else {
                k.position = next;
            }
            if (k.position.y < -50.0f)
                k.age = 1e9f;
        }
        // Walk over it to pick it up.
        const glm::vec3 f = ctx.player.feet();
        if (ctx.playerOnFoot && ctx.player.state() == Player::State::OnFoot && k.age > 0.8f &&
            flatDist(f, k.position) < 0.9f && std::abs(f.y - k.position.y) < 1.3f) {
            const WeaponId w = WeaponId(k.weapon);
            ctx.combat.give(w, std::max(k.rounds, 0));
            out.messages.push_back(std::string("Picked up ") + combat::weaponInfo(w).name +
                                   (combat::isFirearm(w) ? " (" + std::to_string(k.rounds) + " rounds)" : ""));
            k.age = 1e9f;
        }
        if (k.age > 240.0f) {
            m_pickups.erase(m_pickups.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}

} // namespace sandbox::fight
