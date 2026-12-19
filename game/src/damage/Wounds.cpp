#include "damage/Wounds.h"

#include <algorithm>
#include <redline/anim/Skeleton.h>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::damage {

using namespace redline::physics;

namespace {

// Small dice from a seed (deterministic: same hit, same outcome).
struct Dice {
    uint32_t s;
    explicit Dice(uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) { next(); }
    uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    bool chance(float p) { return unit() < p; }
    float range(float a, float b) { return a + (b - a) * unit(); }
};

constexpr float kUnconsciousLoss = 1700.0f; // ml
constexpr float kDeathLoss = 2300.0f;

bool isLeg(int b) { return b == ThighL || b == ShinL || b == FootL || b == ThighR || b == ShinR || b == FootR; }
bool isArm(int b) { return b == UpperArmL || b == ForeArmL || b == UpperArmR || b == ForeArmR; }

// Along the bone (0 at its joint, 1 at its end) and how far off its axis (as a fraction of its radius).
void boneCoords(int bone, const glm::vec3& local, float& along, float& off)
{
    const HumanoidBoneInfo& info = humanoidBone(bone);
    const float a = glm::dot(local, info.boneDirection);
    along = a / std::max(0.01f, info.length);
    const glm::vec3 radial = local - info.boneDirection * a;
    off = glm::length(radial) / std::max(0.01f, info.radius);
}

// How much bleeding a wound of this kind gives, ml/s.
float bleedFor(Organ o, WoundKind k, float energy)
{
    switch (o) {
    case Organ::Brain: return 24.0f; // (mostly the scalp and the exit wound)
    case Organ::Neck: return 85.0f;
    case Organ::Heart: return 160.0f;
    case Organ::Lung: return 12.0f + 4.0f * energy;
    case Organ::Liver: return 20.0f + 5.0f * energy;
    case Organ::Gut: return 7.0f + 3.0f * energy;
    case Organ::SpinalCord: return 6.0f;
    case Organ::Pelvis: return 11.0f + 3.0f * energy;
    case Organ::Femoral: return 58.0f;
    case Organ::Brachial: return 32.0f;
    case Organ::Bone: return k == WoundKind::OpenFracture ? 9.0f : 4.5f;
    case Organ::Muscle:
    case Organ::None: break;
    }
    switch (k) {
    case WoundKind::Graze: return 0.5f + 0.3f * energy;
    case WoundKind::Cut: return 4.0f + 2.0f * energy;
    case WoundKind::Bruise: return 0.0f;
    case WoundKind::Fracture: return 0.0f;
    default: return 2.2f + 1.4f * energy;
    }
}

float severBleed(int bone)
{
    switch (bone) {
    case ThighL: case ThighR: return 70.0f;
    case ShinL: case ShinR: return 34.0f;
    case UpperArmL: case UpperArmR: return 42.0f;
    case ForeArmL: case ForeArmR: return 24.0f;
    case FootL: case FootR: return 14.0f;
    default: return 30.0f;
    }
}

void kill(BodyDamage& body, Organ organ, Cause cause, HitOutcome& out)
{
    if (body.dead)
        return;
    body.dead = true;
    body.fatal = organ;
    body.causeOfDeath = cause;
    body.timeOfDeath = body.clock;
    body.consciousness = 0.0f;
    out.killed = true;
    out.reaction = HitOutcome::Reaction::InstantDeath;
}

void addSevered(BodyDamage& body, int bone, Cause cause, HitOutcome& out)
{
    if (!severable(bone) || body.detached(bone))
        return;
    body.severed = uint16_t(body.severed | (1u << bone));
    // The stump on the body: at this bone's joint, in the parent's frame.
    Wound w;
    w.bone = parentBone(bone);
    w.piece = bone;
    w.local = humanoidBone(bone).offset;
    w.localNormal = humanoidBone(bone).boneDirection; // facing where the limb was
    w.kind = WoundKind::Severed;
    w.organ = bone == ThighL || bone == ThighR ? Organ::Femoral : (bone == UpperArmL || bone == UpperArmR) ? Organ::Brachial : Organ::Bone;
    w.cause = cause;
    w.bleed = severBleed(bone);
    w.size = humanoidBone(bone).radius;
    w.time = body.clock;
    body.wounds.push_back(w);
    // Wounds on the part that came off stay with it (drawn on the limb); they no longer bleed the body.
    for (Wound& o : body.wounds)
        if (&o != &body.wounds.back() && isBelow(o.bone, bone))
            o.bleed = 0.0f;
    out.severedBone = bone;
    out.artery = true;
    out.bleedAdded += w.bleed;
    out.spray = 1.0f;
    out.reaction = std::max(out.reaction, HitOutcome::Reaction::Collapse);
    body.pain = 1.0f;
    ++body.version;
}

void crushHead(BodyDamage& body, Cause cause, HitOutcome& out)
{
    if (body.headCrushed || body.detached(Head))
        return;
    body.headCrushed = true;
    Wound w;
    w.bone = Head;
    w.local = {0.0f, 0.14f, 0.02f};
    w.localNormal = {0.0f, 0.6f, 0.8f};
    w.kind = WoundKind::Crushed;
    w.organ = Organ::Brain;
    w.cause = cause;
    w.bleed = 22.0f;
    w.size = 0.09f;
    w.time = body.clock;
    body.wounds.push_back(w);
    out.crushedHead = true;
    out.spray = 1.0f;
    out.bleedAdded += w.bleed;
    kill(body, Organ::Brain, cause, out);
    ++body.version;
}

} // namespace

int parentBone(int bone) { return bone < 0 || bone >= BoneCount ? -1 : humanoidBone(bone).parent; }

bool isBelow(int bone, int ancestor)
{
    // Skin bones past the 14 (hands, fingers, toes, helpers, hair) go with their physics bone.
    for (int b = bone >= BoneCount ? redline::anim::coreBoneOf(bone) : bone; b >= 0; b = parentBone(b))
        if (b == ancestor)
            return true;
    return false;
}

bool severable(int bone)
{
    return bone == UpperArmL || bone == ForeArmL || bone == UpperArmR || bone == ForeArmR || bone == ThighL ||
           bone == ShinL || bone == ThighR || bone == ShinR || bone == FootL || bone == FootR;
}

bool BodyDamage::detached(int bone) const
{
    for (int b = bone; b >= 0; b = parentBone(b))
        if (isSevered(b))
            return true;
    return false;
}

float BodyDamage::bleedRate() const
{
    float r = 0.0f;
    for (const Wound& w : wounds)
        r += w.bleed;
    return r;
}

float BodyDamage::bleedRate(int bone) const
{
    float r = 0.0f;
    for (const Wound& w : wounds)
        if (w.bone == bone)
            r += w.bleed;
    return r;
}

float BodyDamage::legWorks(bool left) const
{
    const int thigh = left ? ThighL : ThighR, shin = left ? ShinL : ShinR, foot = left ? FootL : FootR;
    if (detached(foot))
        return 0.0f;
    float w = 1.0f;
    for (const Wound& o : wounds) {
        if (o.bone != thigh && o.bone != shin && o.bone != foot && !(o.bone == Pelvis && (o.local.x > 0.0f) == left))
            continue;
        switch (o.kind) {
        case WoundKind::Fracture:
        case WoundKind::OpenFracture: w = std::min(w, 0.05f); break;
        case WoundKind::Graze: w -= 0.08f; break;
        case WoundKind::Bruise: w -= o.bone == Pelvis ? 0.05f : 0.15f; break;
        default: w -= o.bone == Pelvis ? 0.15f : 0.35f; break;
        }
    }
    if (paralysed)
        w = 0.0f;
    return std::clamp(w, 0.0f, 1.0f);
}

float BodyDamage::armWorks(bool left) const
{
    const int upper = left ? UpperArmL : UpperArmR, fore = left ? ForeArmL : ForeArmR;
    if (detached(fore))
        return 0.0f;
    float w = 1.0f;
    for (const Wound& o : wounds) {
        if (o.bone != upper && o.bone != fore)
            continue;
        if (o.kind == WoundKind::Fracture || o.kind == WoundKind::OpenFracture)
            w = std::min(w, 0.1f);
        else
            w -= o.kind == WoundKind::Graze ? 0.1f : 0.35f;
    }
    return std::clamp(w, 0.0f, 1.0f);
}

bool BodyDamage::canStand() const
{
    if (dead || !conscious() || paralysed || legsGave)
        return false;
    const float l = legWorks(true), r = legWorks(false);
    return std::min(l, r) > 0.2f && l + r > 0.9f;
}

int BodyDamage::clutchWound() const
{
    int best = -1;
    float worst = 0.0f;
    for (size_t i = 0; i < wounds.size(); ++i) {
        const Wound& w = wounds[i];
        if (detached(w.bone) || w.kind == WoundKind::Bruise)
            continue;
        const float score = w.bleed + (w.kind == WoundKind::Fracture || w.kind == WoundKind::OpenFracture ? 8.0f : 0.0f) + 0.5f;
        if (score > worst) {
            worst = score;
            best = int(i);
        }
    }
    return best;
}

float BodyDamage::severity() const
{
    if (dead)
        return 1.0f;
    if (!hurt())
        return 0.0f;
    float s = 0.2f + bloodLost() / kDeathLoss * 0.7f + pain * 0.25f;
    s += std::min(0.4f, bleedRate() / 120.0f);
    if (!conscious())
        s = std::max(s, 0.85f);
    return std::clamp(s, 0.0f, 0.99f);
}

bool BodyDamage::exposedBone() const
{
    if (severed)
        return true;
    for (const Wound& w : wounds)
        if (w.kind == WoundKind::OpenFracture || w.kind == WoundKind::Crushed)
            return true;
    return false;
}

void BodyDamage::step(float dt)
{
    if (!hurt())
        return;
    clock += dt;
    for (float& r : recent)
        r *= std::exp(-dt / 0.2f);
    float total = 0.0f;
    for (Wound& w : wounds) {
        if (w.bleed <= 0.0f)
            continue;
        // Out of blood, or the heart stopped: it seeps (gravity), then stops.
        // Paced for the game: wounds bleed at kBleedPace of the real rate, so a
        // person who isn't killed outright lies there struggling long enough
        // for paramedics to reach them (a femoral bleed takes a minute and a
        // half, a gut wound most of an hour).
        float rate = w.bleed * kBleedPace;
        const float left = std::clamp(blood / bloodVolume, 0.0f, 1.0f);
        rate *= 0.35f + 0.65f * left;
        const float shedNow = std::min(rate * dt, std::max(0.0f, blood - 300.0f));
        w.shed += shedNow;
        total += shedNow;
        // Small wounds clot over a minute or two; arteries don't (until the heart stops).
        const bool artery = w.organ == Organ::Femoral || w.organ == Organ::Brachial || w.organ == Organ::Neck ||
                            w.organ == Organ::Heart || w.kind == WoundKind::Severed;
        float clot = artery ? 900.0f : (w.organ == Organ::Muscle || w.organ == Organ::None) ? 90.0f : 400.0f;
        if (w.treated)
            clot = std::min(clot, 6.0f);
        if (dead)
            clot = std::min(clot, 50.0f); // no pressure behind it: it slows to an ooze
        w.bleed *= std::exp(-dt / clot);
        if (w.bleed < 0.05f)
            w.bleed = 0.0f;
    }
    blood -= total;
    pain = std::max(0.0f, pain - dt * 0.004f);
    if (dead)
        return;
    if (legsGiveIn > 0.0f) {
        legsGiveIn -= dt;
        if (legsGiveIn <= 0.0f) {
            legsGiveIn = -1.0f;
            legsGave = true; // the adrenaline runs out: down they go
            ++version;
        }
    }
    const float lost = bloodLost();
    float c = 1.0f - std::clamp((lost - kUnconsciousLoss * 0.6f) / (kUnconsciousLoss * 0.55f), 0.0f, 1.0f);
    if (headCrushed)
        c = 0.0f;
    consciousness = std::min(consciousness + dt * 0.02f, c);
    if (lost >= kDeathLoss) {
        dead = true;
        timeOfDeath = clock;
        consciousness = 0.0f;
        // Whatever bled the most killed them.
        float most = 0.0f;
        for (const Wound& w : wounds)
            if (w.shed > most) {
                most = w.shed;
                fatal = w.organ;
                causeOfDeath = w.cause;
            }
        ++version;
    }
}

void BodyDamage::treat(float dt)
{
    for (Wound& w : wounds) {
        if (w.bleed <= 0.0f)
            continue;
        w.treated = true;
        legsGiveIn = -1.0f; // pressure on it: they won't drop from this one now
        w.bleed *= std::exp(-dt / 2.5f);
        if (w.bleed < 0.05f)
            w.bleed = 0.0f;
    }
}

HitOutcome applyHit(BodyDamage& body, const HitInput& hit)
{
    using R = HitOutcome::Reaction;
    HitOutcome out;
    Dice dice(hit.seed);
    const int bone = std::clamp(hit.bone, 0, BoneCount - 1);
    const float e = std::max(0.05f, hit.energy);
    const bool firearm = hit.cause == Cause::Bullet || hit.cause == Cause::Pellet || hit.cause == Cause::Arrow;
    const glm::vec3 dir = glm::length(hit.direction) > 1e-4f ? glm::normalize(hit.direction) : glm::vec3(0, 0, -1);
    float along = 0.0f, off = 0.0f;
    boneCoords(bone, hit.local, along, off);
    {
        // How close the path came to the bone's axis (a hit on the very edge is a graze):
        // the distance between the bullet's line and the axis, over the bone's radius.
        const glm::vec3 axis = humanoidBone(bone).boneDirection;
        const glm::vec3 c = glm::cross(axis, dir);
        const float len = glm::length(c);
        if (len > 0.2f)
            off = std::abs(glm::dot(hit.local, c / len)) / std::max(0.01f, humanoidBone(bone).radius);
    }
    // Organs are found along the path, a little way in.
    const glm::vec3 inside = hit.local + dir * (humanoidBone(bone).radius * 0.8f);

    // Pellets add up within one blast; bullets count a little toward tearing a limb off.
    const float toward = hit.cause == Cause::Pellet ? e : hit.cause == Cause::Bullet ? e * 0.55f
                       : hit.cause == Cause::Blunt ? e * 0.2f : 0.0f;
    body.recent[size_t(bone)] += toward;
    if (hit.cause == Cause::Blunt && bone == Head)
        ++body.headBlows;

    Wound w;
    w.bone = bone;
    w.local = hit.local;
    w.localNormal = -dir;
    w.cause = hit.cause;
    w.time = body.clock;
    w.size = hit.cause == Cause::Pellet ? 0.0045f : firearm ? 0.004f + 0.0022f * e : 0.02f;

    // --- What kind of wound, and what it went through ---------------------------------
    if (hit.cause == Cause::Blade) {
        w.kind = WoundKind::Cut;
        w.size = 0.035f;
    } else if (hit.cause == Cause::Blunt) {
        w.kind = WoundKind::Bruise;
        w.size = 0.05f;
    } else if (firearm && off > 0.85f && dice.chance(0.55f)) {
        w.kind = WoundKind::Graze;
        w.size *= 1.8f;
    } else {
        w.kind = WoundKind::Entry;
    }
    const bool penetrating = w.kind == WoundKind::Entry || (w.kind == WoundKind::Cut && e > 0.6f);
    Organ organ = Organ::Muscle;
    const float x = hit.local.x, y = hit.local.y;
    const float ix = inside.x, iy = inside.y, iz = inside.z;
    if (penetrating || w.kind == WoundKind::Bruise) {
        switch (bone) {
        case Head:
            if (w.kind == WoundKind::Bruise)
                organ = y > 0.08f ? Organ::Brain : Organ::Muscle;
            else
                organ = y < 0.075f ? Organ::Neck : Organ::Brain;
            break;
        case Chest:
            if (w.kind == WoundKind::Bruise)
                break;
            if (ix > -0.035f && ix < 0.095f && iy > 0.02f && iy < 0.17f && iz > -0.07f)
                organ = Organ::Heart;
            else
                organ = Organ::Lung;
            break;
        case Spine:
            if (w.kind == WoundKind::Bruise)
                break;
            if (std::abs(ix) < 0.035f && iz < -0.03f && dice.chance(0.7f))
                organ = Organ::SpinalCord;
            else if (ix < -0.01f && iy > 0.1f)
                organ = Organ::Liver;
            else
                organ = Organ::Gut;
            break;
        case Pelvis:
            if (w.kind == WoundKind::Bruise)
                break;
            organ = (std::abs(ix) > 0.05f && iz > 0.0f && dice.chance(0.3f)) ? Organ::Femoral : Organ::Pelvis;
            break;
        case ThighL:
        case ThighR: {
            if (w.kind == WoundKind::Bruise) {
                if (e > 1.4f && dice.chance(0.25f))
                    organ = Organ::Bone;
                break;
            }
            const bool inner = bone == ThighL ? x < 0.0f : x > 0.0f;
            if (dice.chance((inner ? 0.38f : 0.12f) * std::min(1.5f, 0.6f + 0.4f * e)))
                organ = Organ::Femoral;
            else if (off < 0.45f || dice.chance(0.12f * e))
                organ = Organ::Bone;
            break;
        }
        case UpperArmL:
        case UpperArmR: {
            if (w.kind == WoundKind::Bruise) {
                if (e > 1.0f && dice.chance(0.3f))
                    organ = Organ::Bone;
                break;
            }
            const bool inner = bone == UpperArmL ? x < 0.0f : x > 0.0f;
            if (dice.chance(inner ? 0.25f : 0.06f))
                organ = Organ::Brachial;
            else if (off < 0.5f || dice.chance(0.15f * e))
                organ = Organ::Bone;
            break;
        }
        case ShinL:
        case ShinR:
        case ForeArmL:
        case ForeArmR:
            if (w.kind == WoundKind::Bruise) {
                if (e > 0.9f && dice.chance(0.35f))
                    organ = Organ::Bone;
                break;
            }
            if (off < 0.55f || dice.chance(0.25f * e))
                organ = Organ::Bone;
            break;
        default:
            break;
        }
    }
    if (hit.forceOrgan != Organ::None)
        organ = hit.forceOrgan;
    if (organ == Organ::Bone)
        w.kind = ((firearm && (e > 1.6f || dice.chance(0.3f))) || (hit.cause == Cause::Blunt && e > 2.5f)) ? WoundKind::OpenFracture
               : w.kind == WoundKind::Bruise ? WoundKind::Fracture
               : (firearm ? (dice.chance(0.5f) ? WoundKind::OpenFracture : WoundKind::Fracture) : WoundKind::Fracture);
    w.organ = organ;

    // A bullet that goes through: the exit wound on the far side.
    if (firearm && hit.cause != Cause::Pellet && (w.kind == WoundKind::Entry || w.kind == WoundKind::OpenFracture ||
                                                    w.kind == WoundKind::Fracture)) {
        const bool limb = isArm(bone) || isLeg(bone);
        const float through = limb ? 0.85f : bone == Head ? 0.55f + 0.2f * e : 0.25f + 0.3f * e;
        if (e > 1.8f || dice.chance(std::min(0.95f, through))) {
            const float depth = humanoidBone(bone).radius * (limb ? 1.8f : 1.7f);
            w.exitLocal = hit.local + dir * depth;
            w.exitNormal = dir;
            if (w.kind == WoundKind::Entry)
                w.kind = WoundKind::Through;
            out.exit = true;
            out.exitLocal = w.exitLocal;
        }
    }
    w.bleed = bleedFor(organ, w.kind, e);
    if (out.exit)
        w.bleed *= 1.35f; // two holes
    if (hit.cause == Cause::Pellet)
        w.bleed *= 0.5f;
    out.kind = w.kind;
    out.organ = organ;
    out.artery = organ == Organ::Femoral || organ == Organ::Brachial || organ == Organ::Neck || organ == Organ::Heart;
    out.bleedAdded = w.bleed;
    out.spray = std::clamp((firearm ? 0.35f + 0.25f * e : 0.15f) + (out.exit ? 0.3f : 0.0f) + (out.artery ? 0.3f : 0.0f), 0.0f, 1.0f);
    if (w.kind == WoundKind::Bruise || w.kind == WoundKind::Fracture)
        out.spray = 0.0f;
    if (body.detached(bone)) {
        // Hitting a piece that already came off: just a hole in it.
        w.bleed = 0.0f;
        body.wounds.push_back(w);
        ++body.version;
        out.reaction = R::None;
        return out;
    }
    body.wounds.push_back(w);
    ++body.version;
    body.pain = std::min(1.0f, body.pain + (w.kind == WoundKind::Graze ? 0.12f : w.kind == WoundKind::Bruise ? 0.15f : 0.3f) * std::min(2.0f, e));

    // --- Gore: limbs torn off, heads caved in --------------------------------------------
    if (hit.allowGore) {
        if (bone == Head && (body.recent[Head] > 1.6f || (hit.cause == Cause::Blunt && body.headBlows >= 4 &&
                                                          (body.dead || !body.conscious()))))
            crushHead(body, hit.cause, out);
        const float threshold = (bone == ThighL || bone == ThighR) ? 2.4f
                              : (bone == UpperArmL || bone == UpperArmR || bone == ShinL || bone == ShinR) ? 1.75f : 1.4f;
        if (severable(bone) && body.recent[size_t(bone)] > threshold) {
            // Torn off at the joint nearest the damage (the bone's own joint, or the next one down).
            int at = bone;
            if (along > 0.65f) {
                for (int c = 0; c < BoneCount; ++c)
                    if (parentBone(c) == bone && severable(c))
                        at = c;
            }
            addSevered(body, at, hit.cause, out);
        }
    }

    // --- What it does to them -----------------------------------------------------------
    if (body.dead) {
        kill(body, body.fatal, hit.cause, out);
        out.reaction = R::InstantDeath;
        return out;
    }
    // Most people shot don't drop on the spot: unless the brain or spine is
    // hit (or a big round wrecks the heart), they flinch, stagger, clutch it
    // and keep going on adrenaline for a few seconds, and a bad wound drops
    // them a moment later (fadeIn). Some go straight down anyway (shock, a
    // bone giving way, the fright of it), more often the more it hurts.
    auto fadeIn = [&](float lo, float hi) {
        float t = dice.range(lo, hi) / std::max(0.6f, e);
        if (body.legsGiveIn > 0.0f)
            t = std::min(t, body.legsGiveIn * 0.5f); // shot again while fading: sooner
        body.legsGiveIn = t;
        out.collapseIn = t;
    };
    const bool fatigued = body.pain > 0.75f; // hit before: the next one is likelier to drop them
    switch (organ) {
    case Organ::Brain:
        if (w.kind == WoundKind::Bruise) {
            out.reaction = e > 0.8f && dice.chance(0.25f + 0.2f * e) ? R::Collapse : R::Stagger;
            if (out.reaction == R::Collapse)
                body.consciousness = std::min(body.consciousness, 0.2f);
        } else {
            kill(body, Organ::Brain, hit.cause, out);
        }
        break;
    // Only a truly fatal hit kills on the spot (the brain, a rifle round
    // through the heart); everything else leaves them hurt and bleeding.
    case Organ::Heart:
        if (e > 1.8f && dice.chance(0.7f))
            kill(body, Organ::Heart, hit.cause, out);
        else if (dice.chance(std::min(0.8f, 0.25f + 0.15f * e + (fatigued ? 0.25f : 0.0f))))
            out.reaction = R::Collapse; // they go down fast and don't have long
        else {
            out.reaction = R::Stagger; // a few seconds on their feet, then the legs go
            fadeIn(2.5f, 6.0f);
        }
        break;
    case Organ::Neck:
        out.reaction = dice.chance(0.35f) ? R::Collapse : R::Stagger;
        if (out.reaction == R::Stagger)
            fadeIn(4.0f, 10.0f);
        if (e > 2.6f && dice.chance(0.5f))
            kill(body, Organ::Neck, hit.cause, out);
        break;
    case Organ::SpinalCord:
        body.paralysed = true;
        out.reaction = R::Collapse;
        break;
    case Organ::Lung:
    case Organ::Liver:
    case Organ::Gut:
    case Organ::Pelvis: {
        // A broken pelvis takes the legs; a round in the lung or belly mostly doesn't (at first).
        const float drop = organ == Organ::Pelvis ? 0.4f : 0.1f + 0.08f * e;
        out.reaction = dice.chance(std::min(0.85f, drop + (fatigued ? 0.3f : 0.0f))) ? R::Collapse : R::Stagger;
        if (out.reaction == R::Stagger && organ != Organ::Gut && dice.chance(organ == Organ::Lung ? 0.5f : 0.35f))
            fadeIn(6.0f, 16.0f); // breathless or faint a little later
        if (e > 2.8f && dice.chance(0.1f * e))
            kill(body, organ, hit.cause, out); // a big-game round through the chest
        break;
    }
    case Organ::Femoral:
        out.reaction = dice.chance(0.2f) ? R::Collapse : R::Stagger; // limps off; the bleeding drops them
        break;
    case Organ::Bone:
        // A broken thigh or shin won't hold them; an arm just hangs.
        out.reaction = (bone == ThighL || bone == ThighR || dice.chance(0.6f)) && isLeg(bone) ? R::Collapse : R::Stagger;
        break;
    case Organ::Brachial:
        out.reaction = R::Stagger;
        break;
    default:
        out.reaction = w.kind == WoundKind::Graze ? R::Flinch
                     : (isLeg(bone) && e > 1.2f && dice.chance(0.3f)) ? R::Collapse
                     : (isArm(bone) && e < 1.2f && dice.chance(0.5f)) ? R::Flinch : R::Stagger;
        break;
    }
    if (hit.cause == Cause::Pellet && out.reaction != R::InstantDeath) {
        // One pellet is a sting; a load of them is a body blow.
        float sum = 0.0f, core = 0.0f;
        for (int b = 0; b < BoneCount; ++b) {
            sum += body.recent[size_t(b)];
            if (b == Pelvis || b == Spine || b == Chest || b == Head)
                core += body.recent[size_t(b)];
        }
        out.reaction = sum > 1.3f ? std::max(out.reaction, R::Collapse) : std::min(out.reaction, R::Stagger);
        if (core > 3.0f && dice.chance(0.35f))
            kill(body, organ, hit.cause, out); // a load of buckshot in the chest
    }
    if (out.severedBone >= 0 && out.reaction != R::InstantDeath)
        out.reaction = R::Collapse;
    if (body.pain > 0.9f && out.reaction == R::Stagger && dice.chance(0.35f))
        out.reaction = R::Collapse;
    if (out.reaction >= R::Collapse)
        out.collapseIn = 0.0f; // already going down
    if (!body.canStand() && out.reaction != R::InstantDeath)
        out.reaction = R::Collapse;
    if (hit.forceReaction >= 0 && !body.dead) {
        out.reaction = R(hit.forceReaction);
        out.collapseIn = 0.0f; // staged: exactly what was asked for
        body.legsGiveIn = -1.0f;
    }
    return out;
}

HitOutcome applyImpact(BodyDamage& body, float speed, int bone, const glm::vec3& local, Cause cause, bool allowGore, uint32_t seed)
{
    using R = HitOutcome::Reaction;
    HitOutcome out;
    Dice dice(seed);
    bone = std::clamp(bone, 0, BoneCount - 1);
    if (speed < 4.0f)
        return out;
    // Bruising where it hit.
    Wound w;
    w.bone = bone;
    w.local = local;
    w.localNormal = glm::length(local) > 1e-3f ? glm::normalize(local) : glm::vec3(0, 0, 1);
    w.kind = WoundKind::Bruise;
    w.cause = cause;
    w.size = 0.08f;
    w.time = body.clock;
    body.wounds.push_back(w);
    out.reaction = speed > 7.0f ? R::Collapse : R::Stagger;
    body.pain = std::min(1.0f, body.pain + speed / 25.0f);
    // Broken legs from the bumper, worse the faster.
    const int legs[4] = {ShinL, ShinR, ThighL, ThighR};
    for (int i = 0; i < 4; ++i) {
        const int b = legs[i];
        if (body.detached(b) || !dice.chance(std::clamp((speed - 7.0f) / 14.0f, 0.0f, 0.85f) * (i < 2 ? 1.0f : 0.5f)))
            continue;
        Wound f;
        f.bone = b;
        f.local = humanoidBone(b).boneDirection * (humanoidBone(b).length * dice.range(0.3f, 0.7f)) + glm::vec3(0, 0, 0.04f);
        f.localNormal = {0.0f, 0.0f, 1.0f};
        f.organ = Organ::Bone;
        f.kind = speed > 15.0f && dice.chance(0.55f) ? WoundKind::OpenFracture : WoundKind::Fracture;
        f.bleed = bleedFor(Organ::Bone, f.kind, 1.0f);
        f.cause = cause;
        f.size = 0.012f;
        f.time = body.clock;
        body.wounds.push_back(f);
        if (f.kind == WoundKind::OpenFracture)
            out.spray = std::max(out.spray, 0.5f);
    }
    // Internal bleeding and head injuries at speed.
    if (speed > 11.0f) {
        Wound in;
        in.bone = Spine;
        in.local = {0.0f, 0.12f, 0.0f};
        in.kind = WoundKind::Bruise;
        in.organ = dice.chance(0.5f) ? Organ::Liver : Organ::Gut;
        in.bleed = (speed - 9.0f) * 1.2f; // it shows up as blood from the mouth and nose; still bleeding
        in.cause = cause;
        in.size = 0.1f;
        in.time = body.clock;
        body.wounds.push_back(in);
    }
    if (speed > 9.0f && dice.chance(0.5f)) {
        Wound h;
        h.bone = Head;
        h.local = {0.0f, 0.16f, 0.05f};
        h.localNormal = {0.0f, 0.4f, 0.9f};
        h.kind = WoundKind::Cut;
        h.bleed = 3.5f;
        h.cause = cause;
        h.size = 0.03f;
        h.time = body.clock;
        body.wounds.push_back(h);
        body.consciousness = std::min(body.consciousness, speed > 14.0f ? 0.15f : 0.6f);
        out.spray = std::max(out.spray, 0.35f);
    }
    if (allowGore && speed > 26.0f && dice.chance(0.35f))
        addSevered(body, dice.chance(0.5f) ? ShinL : ShinR, cause, out);
    if (allowGore && speed > 30.0f && dice.chance(0.25f))
        crushHead(body, cause, out);
    if (speed > 17.0f && dice.chance(std::clamp((speed - 17.0f) / 12.0f, 0.0f, 0.9f)))
        kill(body, Organ::Brain, cause, out);
    ++body.version;
    return out;
}

HitOutcome applyBlast(BodyDamage& body, float closeness, const glm::vec3& towards, bool allowGore, uint32_t seed)
{
    using R = HitOutcome::Reaction;
    HitOutcome out;
    Dice dice(seed);
    const float c = std::clamp(closeness, 0.0f, 1.0f);
    if (c <= 0.02f)
        return out;
    const glm::vec3 from = glm::length(towards) > 1e-3f ? -glm::normalize(towards) : glm::vec3(0, 0, 1);
    // Burns and shrapnel all over the side facing it.
    const int shrapnel = 1 + int(c * 7.0f);
    for (int i = 0; i < shrapnel; ++i) {
        Wound w;
        w.bone = int(dice.next() % BoneCount);
        const HumanoidBoneInfo& info = humanoidBone(w.bone);
        w.local = info.boneDirection * (info.length * dice.range(0.15f, 0.85f)) + from * info.radius;
        w.localNormal = from;
        w.kind = dice.chance(0.4f) ? WoundKind::Burn : WoundKind::Entry;
        w.organ = Organ::Muscle;
        w.cause = Cause::Blast;
        w.bleed = w.kind == WoundKind::Burn ? 0.0f : 1.5f + 3.0f * c;
        w.size = w.kind == WoundKind::Burn ? 0.06f + 0.06f * c : 0.008f;
        w.time = body.clock;
        if (!body.detached(w.bone))
            body.wounds.push_back(w);
    }
    body.pain = std::min(1.0f, body.pain + c);
    out.spray = c;
    out.reaction = c > 0.25f ? R::Collapse : R::Stagger;
    if (allowGore) {
        const int limbs[8] = {ShinL, ShinR, ThighL, ThighR, ForeArmL, ForeArmR, UpperArmL, UpperArmR};
        const int cuts = c > 0.85f ? 1 + int(dice.next() % 3) : c > 0.6f && dice.chance(0.5f) ? 1 : 0;
        for (int i = 0; i < cuts; ++i)
            addSevered(body, limbs[dice.next() % 8], Cause::Blast, out);
    }
    if (c > 0.85f || (c > 0.55f && dice.chance((c - 0.55f) * 2.2f)))
        kill(body, Organ::None, Cause::Blast, out);
    ++body.version;
    return out;
}

const char* organName(Organ o)
{
    switch (o) {
    case Organ::None: return "";
    case Organ::Brain: return "brain";
    case Organ::Neck: return "carotid";
    case Organ::Heart: return "heart";
    case Organ::Lung: return "lung";
    case Organ::Liver: return "liver";
    case Organ::Gut: return "abdomen";
    case Organ::SpinalCord: return "spinal cord";
    case Organ::Pelvis: return "pelvis";
    case Organ::Femoral: return "femoral artery";
    case Organ::Brachial: return "brachial artery";
    case Organ::Muscle: return "muscle";
    case Organ::Bone: return "bone";
    }
    return "";
}

const char* boneName(int bone)
{
    switch (bone) {
    case Pelvis: return "hip";
    case Spine: return "abdomen";
    case Chest: return "chest";
    case Head: return "head";
    case UpperArmL: return "left upper arm";
    case ForeArmL: return "left forearm";
    case UpperArmR: return "right upper arm";
    case ForeArmR: return "right forearm";
    case ThighL: return "left thigh";
    case ShinL: return "left leg";
    case FootL: return "left foot";
    case ThighR: return "right thigh";
    case ShinR: return "right leg";
    case FootR: return "right foot";
    default: return "body";
    }
}

const char* woundName(WoundKind k)
{
    switch (k) {
    case WoundKind::Graze: return "graze";
    case WoundKind::Entry: return "gunshot wound";
    case WoundKind::Through: return "through-and-through gunshot wound";
    case WoundKind::Cut: return "laceration";
    case WoundKind::Bruise: return "blunt trauma";
    case WoundKind::Fracture: return "fracture";
    case WoundKind::OpenFracture: return "open fracture";
    case WoundKind::Severed: return "traumatic amputation";
    case WoundKind::Crushed: return "crushed skull";
    case WoundKind::Burn: return "burn";
    }
    return "wound";
}

std::string describe(const Wound& w)
{
    std::string s = woundName(w.kind);
    if (w.kind == WoundKind::Severed) {
        const int piece = w.piece >= 0 ? w.piece : w.bone;
        const char* where = piece == ShinL || piece == ShinR ? (piece == ShinL ? "left leg below the knee" : "right leg below the knee")
                          : piece == ThighL ? "left leg at the hip" : piece == ThighR ? "right leg at the hip"
                          : piece == ForeArmL ? "left arm below the elbow" : piece == ForeArmR ? "right arm below the elbow"
                          : piece == UpperArmL ? "left arm at the shoulder" : piece == UpperArmR ? "right arm at the shoulder"
                          : piece == FootL ? "left foot" : piece == FootR ? "right foot" : boneName(piece);
        return s + " of the " + where;
    }
    s += " to the ";
    s += boneName(w.bone);
    if (w.organ != Organ::Muscle && w.organ != Organ::None && w.organ != Organ::Bone) {
        s += ", ";
        s += organName(w.organ);
    }
    return s;
}

} // namespace sandbox::damage
