#include "fight/FightPose.h"
#include "fight/Styles.h"

#include "Animation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

namespace sandbox::fight {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kPalm = 0.36f; // palm along the forearm bone (as combat::kPalmAlongForearm)

struct ModelPose {
    std::array<glm::vec3, BoneCount> pos{};
    std::array<glm::quat, BoneCount> rot{};
};

void fk(const HumanoidPose& pose, const HumanoidRig& rig, ModelPose& out)
{
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = humanoidBone(b).parent;
        if (parent < 0) {
            out.pos[size_t(b)] = rig.restJoint(b) + pose.pelvisOffset;
            out.rot[size_t(b)] = pose.local[size_t(b)];
        } else {
            out.pos[size_t(b)] = out.pos[size_t(parent)] + out.rot[size_t(parent)] * rig.restOffset(b);
            out.rot[size_t(b)] = out.rot[size_t(parent)] * pose.local[size_t(b)];
        }
    }
}

glm::vec3 safeNorm(const glm::vec3& v, const glm::vec3& fallback)
{
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : fallback;
}

float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// Two-bone IK (arms and legs alike: bones extend along their local -Y and
// bend about local X). Puts the end of the second bone, `l2` along it, at
// `target`, the middle joint bending toward `pole`.
void solveTwoBone(HumanoidPose& pose, const ModelPose& mp, int upper, int lower, float l1, float l2, const glm::vec3& target,
                  const glm::vec3& pole, bool kneeStyle)
{
    const glm::vec3 root = mp.pos[size_t(upper)];
    glm::vec3 v = target - root;
    float dist = glm::length(v);
    const glm::vec3 dir = safeNorm(v, glm::vec3(0, -1, 0));
    dist = std::clamp(dist, 0.1f, (l1 + l2) * 0.998f);
    const float cosA = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
    const glm::vec3 polePerp = safeNorm(pole - dir * glm::dot(pole, dir), glm::vec3(0, 0, 1));
    const glm::vec3 mid = root + (dir * cosA + polePerp * sinA) * l1;
    const glm::vec3 end = root + dir * dist;
    const glm::vec3 u = safeNorm(mid - root, dir);
    const glm::vec3 f = safeNorm(end - mid, dir);
    glm::vec3 bend = f - u * glm::dot(f, u);
    if (glm::length(bend) < 1e-3f)
        bend = kneeStyle ? polePerp : -polePerp;
    bend = glm::normalize(bend);
    // Elbows hinge so the forearm swings toward the bone's +Z; knees the other way.
    if (kneeStyle)
        bend = -bend;
    const glm::vec3 yU = -u;
    const glm::vec3 zU = glm::normalize(bend - yU * glm::dot(bend, yU));
    const glm::vec3 xU = glm::cross(yU, zU);
    const glm::quat rU = glm::quat_cast(glm::mat3(xU, yU, zU));
    const glm::vec3 yF = -f;
    const glm::vec3 xF = glm::normalize(xU - yF * glm::dot(xU, yF));
    const glm::vec3 zF = glm::cross(xF, yF);
    const glm::quat rF = glm::quat_cast(glm::mat3(xF, yF, zF));
    const int parent = humanoidBone(upper).parent;
    pose.local[size_t(upper)] = glm::normalize(glm::inverse(mp.rot[size_t(parent)]) * rU);
    pose.local[size_t(lower)] = glm::normalize(glm::inverse(rU) * rF);
}

glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
const glm::vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

// A short keyframed path (for hands or feet), in the chest's (or hips') frame.
struct PathKey {
    float t;
    glm::vec3 p;
};
template <size_t N>
glm::vec3 samplePath(const std::array<PathKey, N>& keys, float s)
{
    size_t i = 0;
    while (i + 2 < N && s > keys[i + 1].t)
        ++i;
    const float t = smooth((s - keys[i].t) / std::max(keys[i + 1].t - keys[i].t, 1e-4f));
    return glm::mix(keys[i].p, keys[i + 1].p, t);
}

} // namespace

float extension(const Stance& s)
{
    if (s.moveTime < 0.0f)
        return 0.0f;
    const float t = s.moveTime;
    if (t < s.windup)
        return smooth(t / std::max(s.windup, 1e-3f));
    if (t < s.windup + s.active)
        return 1.0f;
    return 1.0f - smooth((t - s.windup - s.active) / std::max(s.recovery, 1e-3f));
}

void applyStance(HumanoidPose& pose, const Stance& st, const HumanoidRig& rig)
{
    using Mode = Stance::Mode;
    if (st.mode == Mode::Off)
        return;
    const float s = rig.scale();
    const float sign = st.southpaw ? -1.0f : 1.0f; // +1: left side leads
    const bool moving = st.moving;
    const float e = extension(st);
    const bool striking = st.moveTime >= 0.0f;
    const MoveId move = MoveId(st.move);
    const MoveInfo& mi = moveInfo(move);
    // 0..1 through the whole move.
    const float total = st.windup + st.active + st.recovery;
    const float u = striking ? std::clamp(st.moveTime / std::max(total, 1e-3f), 0.0f, 1.0f) : 0.0f;
    // 0..1 through the wind-up (spins, chambers).
    const float w = striking ? std::clamp(st.moveTime / std::max(st.windup, 1e-3f), 0.0f, 1.0f) : 0.0f;

    // --- Ground work: kneeling on (or behind) someone -------------------------------
    if (st.mode == Mode::Ground || st.mode == Mode::Choke) {
        HumanoidPose k = kneelPose(st.time);
        k.local[Spine] = k.local[Spine] * about(st.mode == Mode::Choke ? 0.25f : 0.45f, kX);
        pose = k;
    }
    // --- Squaring up, cheering, filming: arm poses over the walk -------------------
    if (st.mode == Mode::Argue) {
        talkGesture(pose, st.time * 1.7f);
        pose.local[Chest] = pose.local[Chest] * about(-0.12f, kX); // chest out
        pose.local[Head] = pose.local[Head] * about(0.1f + 0.05f * std::sin(st.time * 5.0f), kX);
    }

    // --- The trunk: bladed stance, twist into strikes, lean away from kicks ---------
    float twist = 0.0f, lean = 0.0f, side = 0.0f, drop = 0.0f, spin = 0.0f;
    if (st.mode == Mode::Stand || st.mode == Mode::Clinch || st.mode == Mode::Struggle) {
        twist = -0.32f * sign; // lead shoulder forward
        drop = moving ? 0.02f : 0.05f + 0.012f * std::sin(st.bounce * 9.0f);
        lean = 0.08f;
    }
    if (st.mode == Mode::Held) {
        lean = 0.55f; // bent over in the clinch
        drop = 0.08f;
    }
    if (st.mode == Mode::Dazed) {
        lean = 0.12f + 0.06f * std::sin(st.time * 2.3f);
        side = 0.1f * std::sin(st.time * 1.7f);
    }
    if (st.block > 0.0f)
        lean += 0.15f * st.block;
    side += 0.28f * st.slip;
    drop += 0.08f * std::abs(st.slip);
    // Ducking under it: knees bend, the trunk folds forward, eyes still up.
    drop += 0.26f * st.duck;
    lean += 0.38f * st.duck;
    // Pulling back out of range: weight on the back foot, chin away.
    lean -= 0.32f * st.pull;
    drop += 0.03f * st.pull;
    // Rocked: the knees dip and the trunk sways.
    if (st.wobble > 0.0f) {
        drop += 0.06f * st.wobble * (0.6f + 0.4f * std::sin(st.time * 3.1f));
        side += 0.12f * st.wobble * std::sin(st.time * 2.2f);
    }
    if (striking) {
        switch (mi.limb) {
        case Limb::RearHand:
        case Limb::RearElbow:
            twist += (0.85f * sign) * e;
            lean += 0.08f * e;
            break;
        case Limb::LeadHand:
        case Limb::LeadElbow:
            twist += (move == MoveId::LeadHook || move == MoveId::BodyHook ? 0.55f : 0.18f) * -sign * e;
            break;
        case Limb::RearFoot:
        case Limb::LeadFoot:
            lean -= (move == MoveId::FrontKick || move == MoveId::Teep || move == MoveId::GroinKick || move == MoveId::FootSweep ? 0.2f : 0.45f) * e;
            twist += (mi.limb == Limb::RearFoot ? 0.6f * sign : 0.0f) * e;
            break;
        case Limb::LeadKnee:
        case Limb::RearKnee:
            lean -= 0.12f * e;
            break;
        case Limb::Head:
            lean += (w < 1.0f ? -0.35f * w : 0.6f * e);
            break;
        case Limb::Body:
            if (move == MoveId::DoubleLeg) {
                lean += 0.9f * e;
                drop += 0.42f * e;
            } else if (move == MoveId::Suplex) {
                lean -= 0.75f * e;
                drop += 0.12f * e;
            } else if (move == MoveId::HipThrow) {
                lean += 0.6f * e;
                drop += 0.15f * e;
                twist += 1.2f * sign * e;
            } else if (move == MoveId::Shove) {
                lean += 0.18f * e;
            }
            break;
        default:
            break;
        }
        if (mi.spin) {
            // Spinning attacks: the whole body turns round with the wind-up and comes back facing front.
            const float turns = (move == MoveId::TornadoKick || move == MoveId::MeiaLua) ? 2.0f * kPi : 2.0f * kPi;
            spin = -sign * turns * smooth(std::min(1.0f, st.moveTime / std::max(st.windup + st.active * 0.5f, 1e-3f)));
            if (move == MoveId::SpinningBackKick) // the kick goes out backwards at the half turn
                spin = -sign * kPi * smooth(w);
        }
        if (mi.jump)
            drop -= 0.35f * std::sin(std::clamp(st.moveTime / std::max(st.windup + st.active, 1e-3f), 0.0f, 1.0f) * kPi);
    }
    pose.pelvisOffset.y -= drop * s;
    if (std::abs(spin) > 1e-4f)
        pose.local[Pelvis] = about(spin, kY) * pose.local[Pelvis];
    pose.local[Spine] = pose.local[Spine] * about(twist * 0.45f, kY) * about(lean * 0.5f, kX) * about(side * 0.5f, kZ);
    pose.local[Chest] = pose.local[Chest] * about(twist * 0.55f, kY) * about(lean * 0.5f, kX) * about(side * 0.5f, kZ);
    // Eyes stay on the target: the head undoes most of the twist and lean.
    pose.local[Head] = pose.local[Head] * about(-twist * 0.8f, kY) * about(-lean * 0.6f, kX);

    ModelPose mp;
    fk(pose, rig, mp);
    const glm::quat hips = about(spin, kY);           // the hips' facing (spins included)
    const glm::vec3 fwd = hips * kZ;

    // --- Legs -------------------------------------------------------------------------
    const float thigh = std::abs(rig.restOffset(ShinL).y), shin = std::abs(rig.restOffset(FootL).y);
    const int leadThigh = sign > 0 ? ThighL : ThighR, leadShin = sign > 0 ? ShinL : ShinR, leadFoot = sign > 0 ? FootL : FootR;
    const int rearThigh = sign > 0 ? ThighR : ThighL, rearShin = sign > 0 ? ShinR : ShinL, rearFoot = sign > 0 ? FootR : FootL;
    const glm::vec3 leadSideV = hips * glm::vec3(sign, 0, 0); // toward the lead side
    const bool standing = st.mode == Mode::Stand || st.mode == Mode::Clinch || st.mode == Mode::Held ||
                          st.mode == Mode::Struggle || st.mode == Mode::Dazed;
    auto plantFoot = [&](int foot) {
        // Foot flat on the ground, pointing the way the hips face.
        const int sh = humanoidBone(foot).parent;
        ModelPose m2;
        fk(pose, rig, m2);
        pose.local[size_t(foot)] = glm::normalize(glm::inverse(m2.rot[size_t(sh)]) * hips);
    };
    const bool kicking = striking && (mi.limb == Limb::RearFoot || mi.limb == Limb::LeadFoot || mi.limb == Limb::RearKnee ||
                                      mi.limb == Limb::LeadKnee);
    if (standing && (!moving || kicking || mi.jump)) {
        // Fighting stance: lead foot ahead, rear foot back and out, knees soft.
        const float groundY = 0.09f * s;
        const glm::vec3 leadAt = leadSideV * (0.14f * s) + fwd * ((0.2f + 0.06f * st.check) * s) + glm::vec3(0, groundY, 0);
        const glm::vec3 rearAt = -leadSideV * (0.17f * s) - fwd * (0.2f * s) + glm::vec3(0, groundY, 0);
        // A check: the lead knee comes up and out so the kick meets the shin, not the thigh.
        const float checkLift = 0.34f * s * smooth(st.check);
        solveTwoBone(pose, mp, leadThigh, leadShin, thigh, shin, glm::vec3(leadAt.x, groundY + checkLift, leadAt.z), fwd, true);
        solveTwoBone(pose, mp, rearThigh, rearShin, thigh, shin, glm::vec3(rearAt.x, groundY, rearAt.z), fwd, true);
        plantFoot(leadFoot);
        plantFoot(rearFoot);
    }
    if (kicking) {
        const bool rear = mi.limb == Limb::RearFoot || mi.limb == Limb::RearKnee;
        const int th = rear ? rearThigh : leadThigh, sh = rear ? rearShin : leadShin;
        const glm::vec3 hip = mp.pos[size_t(th)];
        const glm::vec3 across = rear ? leadSideV : -leadSideV; // a round kick swings across the body
        glm::vec3 chamber = hip + fwd * (0.35f * s) + glm::vec3(0, -0.25f * s, 0);
        glm::vec3 strike = hip + fwd * (0.6f * s);
        glm::vec3 pole = fwd + glm::vec3(0, 0.4f, 0);
        switch (move) {
        case MoveId::Teep:
        case MoveId::FrontKick:
            chamber = hip + fwd * (0.32f * s) + glm::vec3(0, -0.12f * s, 0);
            strike = hip + fwd * (0.82f * s) + glm::vec3(0, 0.05f * s, 0);
            break;
        case MoveId::GroinKick:
            chamber = hip + fwd * (0.25f * s) + glm::vec3(0, -0.3f * s, 0);
            strike = hip + fwd * (0.72f * s) + glm::vec3(0, -0.28f * s, 0);
            break;
        case MoveId::LowKick:
            chamber = hip - across * (0.1f * s) + fwd * (0.2f * s) + glm::vec3(0, -0.35f * s, 0);
            strike = hip + across * (0.35f * s) + fwd * (0.55f * s) + glm::vec3(0, -0.5f * s, 0);
            pole = -across + glm::vec3(0, 0.3f, 0);
            break;
        case MoveId::BodyKick:
        case MoveId::HeadKick:
        case MoveId::TornadoKick:
        case MoveId::MeiaLua: {
            const float h = move == MoveId::BodyKick ? 0.05f : 0.55f;
            chamber = hip - across * (0.15f * s) + fwd * (0.3f * s) + glm::vec3(0, -0.15f * s, 0);
            strike = hip + across * (0.3f * s) + fwd * (0.62f * s) + glm::vec3(0, h * s, 0);
            pole = -across + glm::vec3(0, 0.6f, 0);
            break;
        }
        case MoveId::SpinningBackKick:
            chamber = hip + fwd * (0.2f * s) + glm::vec3(0, -0.2f * s, 0);
            strike = hip - fwd * (0.85f * s) + glm::vec3(0, 0.0f, 0); // back kick: out behind (we've turned round)
            pole = fwd;
            break;
        case MoveId::AxeKick:
            chamber = hip + fwd * (0.25f * s) + glm::vec3(0, 0.75f * s, 0);
            strike = hip + fwd * (0.65f * s) + glm::vec3(0, -0.05f * s, 0);
            break;
        case MoveId::FootSweep:
            chamber = hip - across * (0.25f * s) + fwd * (0.25f * s) + glm::vec3(0, -0.8f * s, 0);
            strike = hip + across * (0.35f * s) + fwd * (0.45f * s) + glm::vec3(0, -0.8f * s, 0);
            pole = fwd;
            break;
        case MoveId::ClinchKnee:
        case MoveId::FlyingKnee:
            chamber = hip + fwd * (0.1f * s) + glm::vec3(0, -0.35f * s, 0);
            strike = hip + fwd * (0.42f * s) + glm::vec3(0, -0.05f * s, 0);
            pole = fwd + glm::vec3(0, 1.0f, 0);
            break;
        default:
            break;
        }
        // Chamber over the first half of the wind-up, snap out, hold, retract to the chamber, then down.
        glm::vec3 foot;
        const float t = st.moveTime;
        const float half = st.windup * 0.5f;
        const glm::vec3 down = mp.pos[size_t(rear ? rearFoot : leadFoot)];
        if (t < half)
            foot = glm::mix(down, chamber, smooth(t / std::max(half, 1e-3f)));
        else if (t < st.windup)
            foot = glm::mix(chamber, strike, smooth((t - half) / std::max(half, 1e-3f)));
        else if (t < st.windup + st.active)
            foot = strike;
        else
            foot = glm::mix(strike, down, smooth((t - st.windup - st.active) / std::max(st.recovery, 1e-3f)));
        solveTwoBone(pose, mp, th, sh, thigh, shin, foot, pole, true);
    }

    fk(pose, rig, mp);
    // --- Arms -------------------------------------------------------------------------
    const glm::quat chest = mp.rot[Chest];
    const float upper = std::abs(rig.restOffset(ForeArmL).y), palm = kPalm * s;
    const int leadUp = sign > 0 ? UpperArmL : UpperArmR, leadFore = sign > 0 ? ForeArmL : ForeArmR;
    const int rearUp = sign > 0 ? UpperArmR : UpperArmL, rearFore = sign > 0 ? ForeArmR : ForeArmL;
    const glm::vec3 leadShoulder = mp.pos[size_t(leadUp)], rearShoulder = mp.pos[size_t(rearUp)];
    // In the chest's frame: x toward the lead side, y up, z forward.
    auto inChest = [&](const glm::vec3& v) { return chest * glm::vec3(v.x * sign, v.y, v.z) * s; };
    glm::vec3 leadHand = leadShoulder + inChest({-0.08f, 0.16f, 0.3f});
    glm::vec3 rearHand = rearShoulder + inChest({0.12f, 0.17f, 0.22f});
    glm::vec3 leadPole = chest * glm::vec3(sign * 0.6f, -1.0f, -0.2f), rearPole = chest * glm::vec3(-sign * 0.6f, -1.0f, -0.2f);
    bool arms = true;
    if (st.guard < 1.0f && st.mode == Mode::Stand) {
        // Hands half down (tired, or not really fighting yet).
        const glm::vec3 lowL = leadShoulder + inChest({-0.02f, -0.2f, 0.22f});
        const glm::vec3 lowR = rearShoulder + inChest({0.02f, -0.2f, 0.18f});
        leadHand = glm::mix(lowL, leadHand, st.guard);
        rearHand = glm::mix(lowR, rearHand, st.guard);
    }
    if (st.block > 0.0f) {
        // Shell up: forearms in front of the face, elbows in.
        leadHand = glm::mix(leadHand, leadShoulder + inChest({-0.12f, 0.3f, 0.16f}), st.block);
        rearHand = glm::mix(rearHand, rearShoulder + inChest({0.12f, 0.3f, 0.16f}), st.block);
    }
    switch (st.mode) {
    case Mode::Clinch:
    case Mode::Struggle: {
        // Hands on the other person (behind their head in the clinch, on the weapon in a struggle).
        const glm::vec3 side = chest * glm::vec3(1, 0, 0);
        const float wob = st.shake * 0.03f * std::sin(st.time * 31.0f);
        leadHand = st.reach + side * (0.09f * s * sign) + glm::vec3(0, wob, 0);
        rearHand = st.reach - side * (0.09f * s * sign) + glm::vec3(0, -wob, 0);
        if (st.mode == Mode::Clinch && striking && mi.limb == Limb::RearHand) // short uppercuts inside
            rearHand = rearShoulder + inChest({0.15f, 0.0f + 0.15f * e, 0.3f});
        if (st.mode == Mode::Clinch && striking && mi.limb == Limb::Head)
            arms = true;
        break;
    }
    case Mode::Held:
        leadHand = leadShoulder + inChest({-0.12f, 0.0f, 0.38f});
        rearHand = rearShoulder + inChest({0.12f, 0.0f, 0.38f});
        break;
    case Mode::Ground:
        if (striking && (mi.limb == Limb::RearHand || mi.limb == Limb::LeadHand)) {
            // Hammering down on whoever's underneath.
            const glm::vec3 up = rearShoulder + inChest({0.05f, 0.25f, 0.15f});
            const glm::vec3 hit = st.reach;
            rearHand = glm::mix(up, hit, e);
        } else {
            rearHand = rearShoulder + inChest({0.05f, 0.1f, 0.3f});
        }
        leadHand = glm::mix(leadShoulder + inChest({0.0f, -0.3f, 0.35f}), st.reach + glm::vec3(0, 0.05f, 0), 0.6f);
        break;
    case Mode::Choke: {
        const glm::vec3 side = chest * glm::vec3(1, 0, 0);
        const float wob = st.shake * 0.02f * std::sin(st.time * 27.0f);
        leadHand = st.reach + side * (0.12f * s) + glm::vec3(0, wob, 0);
        rearHand = st.reach - side * (0.1f * s) + glm::vec3(0, 0.04f - wob, 0);
        break;
    }
    case Mode::Argue:
        arms = false; // the talking gesture already moved them
        break;
    case Mode::Cheer: {
        const float pump = 0.5f + 0.5f * std::sin(st.time * 6.0f);
        leadHand = leadShoulder + inChest({0.05f, 0.25f + 0.3f * pump, 0.15f});
        rearHand = rearShoulder + inChest({-0.05f, 0.1f, 0.2f});
        break;
    }
    case Mode::Film:
        // Phone held up at the eyes, both hands.
        leadHand = leadShoulder + inChest({-0.17f, 0.32f, 0.32f});
        rearHand = rearShoulder + inChest({0.17f, 0.32f, 0.32f});
        break;
    case Mode::Dazed:
        leadHand = leadShoulder + inChest({0.0f, -0.35f, 0.12f});
        rearHand = rearShoulder + inChest({0.0f, -0.38f, 0.1f});
        break;
    default:
        break;
    }

    if (striking && st.mode == Mode::Stand) {
        // Where the striking hand goes (chest frame), and how the path bends.
        auto path = [&](const glm::vec3& from, const glm::vec3& chamber, const glm::vec3& to) {
            const float t = st.moveTime;
            if (t < st.windup * 0.35f)
                return glm::mix(from, chamber, smooth(t / std::max(st.windup * 0.35f, 1e-3f)));
            if (t < st.windup)
                return glm::mix(chamber, to, smooth((t - st.windup * 0.35f) / std::max(st.windup * 0.65f, 1e-3f)));
            if (t < st.windup + st.active)
                return to;
            return glm::mix(to, from, smooth((t - st.windup - st.active) / std::max(st.recovery, 1e-3f)));
        };
        switch (move) {
        case MoveId::Jab:
            leadHand = path(leadHand, leadHand, leadShoulder + inChest({-0.15f, 0.12f, 0.62f}));
            break;
        case MoveId::Cross:
        case MoveId::SupermanPunch:
        case MoveId::ChainPunch:
            rearHand = path(rearHand, rearHand, rearShoulder + inChest({0.26f, 0.1f, 0.62f}));
            if (move == MoveId::ChainPunch) // the other hand fires the next one
                leadHand = path(leadHand, leadHand, leadShoulder + inChest({-0.12f, 0.08f, 0.38f}));
            break;
        case MoveId::LeadHook:
            leadHand = path(leadHand, leadShoulder + inChest({0.15f, 0.12f, 0.18f}), leadShoulder + inChest({-0.3f, 0.12f, 0.42f}));
            leadPole = chest * glm::vec3(sign, 0.4f, -0.3f);
            break;
        case MoveId::BodyHook:
            leadHand = path(leadHand, leadShoulder + inChest({0.12f, -0.18f, 0.12f}), leadShoulder + inChest({-0.28f, -0.2f, 0.4f}));
            leadPole = chest * glm::vec3(sign, -0.2f, -0.3f);
            break;
        case MoveId::RearHook:
            rearHand = path(rearHand, rearShoulder + inChest({-0.15f, 0.12f, 0.18f}), rearShoulder + inChest({0.32f, 0.12f, 0.42f}));
            rearPole = chest * glm::vec3(-sign, 0.4f, -0.3f);
            break;
        case MoveId::LeadUppercut:
            leadHand = path(leadHand, leadShoulder + inChest({-0.05f, -0.28f, 0.2f}), leadShoulder + inChest({-0.15f, 0.2f, 0.4f}));
            break;
        case MoveId::RearUppercut:
            rearHand = path(rearHand, rearShoulder + inChest({0.05f, -0.3f, 0.2f}), rearShoulder + inChest({0.22f, 0.2f, 0.42f}));
            break;
        case MoveId::Overhand:
            rearHand = path(rearHand, rearShoulder + inChest({-0.1f, 0.35f, -0.05f}), rearShoulder + inChest({0.28f, 0.05f, 0.6f}));
            rearPole = chest * glm::vec3(-sign, 0.6f, -0.2f);
            break;
        case MoveId::SpinningBackfist:
            rearHand = path(rearHand, rearShoulder + inChest({0.1f, 0.12f, 0.15f}), rearShoulder + inChest({-0.55f, 0.12f, 0.2f}));
            break;
        case MoveId::Elbow:
        case MoveId::SpinningElbow:
            // Hand by the ear, the elbow carves across at head height.
            rearHand = path(rearHand, rearShoulder + inChest({0.0f, 0.22f, 0.08f}), rearShoulder + inChest({0.32f, 0.2f, 0.12f}));
            rearPole = chest * glm::vec3(0.0f, 0.2f, 1.0f);
            break;
        case MoveId::Shove:
            leadHand = path(leadHand, leadShoulder + inChest({-0.1f, 0.0f, 0.18f}), leadShoulder + inChest({-0.12f, -0.02f, 0.6f}));
            rearHand = path(rearHand, rearShoulder + inChest({0.1f, 0.0f, 0.18f}), rearShoulder + inChest({0.12f, -0.02f, 0.6f}));
            break;
        case MoveId::DoubleLeg:
            leadHand = path(leadHand, leadHand, leadShoulder + inChest({0.05f, -0.45f, 0.5f}));
            rearHand = path(rearHand, rearHand, rearShoulder + inChest({-0.05f, -0.45f, 0.5f}));
            break;
        case MoveId::Suplex:
        case MoveId::HipThrow:
            leadHand = leadShoulder + inChest({-0.2f, -0.05f, 0.35f});
            rearHand = rearShoulder + inChest({0.2f, -0.05f, 0.35f});
            break;
        case MoveId::BatSwing:
        case MoveId::BatBackhand:
        case MoveId::BatOverhead:
        case MoveId::KnifeSlash:
        case MoveId::KnifeStab:
        case MoveId::KnifeBackhand:
        case MoveId::PistolWhip: {
            // Pedestrians with something in the hand (the player's own arms come from combat/WeaponPose).
            const bool bat = move == MoveId::BatSwing || move == MoveId::BatBackhand || move == MoveId::BatOverhead;
            glm::vec3 a, b;
            if (move == MoveId::BatOverhead || move == MoveId::PistolWhip) {
                a = rearShoulder + inChest({0.1f, 0.45f, -0.05f});
                b = rearShoulder + inChest({0.2f, -0.15f, 0.5f});
            } else if (move == MoveId::KnifeStab) {
                a = rearShoulder + inChest({0.05f, -0.25f, 0.05f});
                b = rearShoulder + inChest({0.2f, -0.05f, 0.62f});
            } else if (move == MoveId::BatBackhand || move == MoveId::KnifeBackhand) {
                a = rearShoulder + inChest({0.5f, 0.15f, 0.25f});
                b = rearShoulder + inChest({-0.25f, 0.05f, 0.45f});
            } else {
                a = rearShoulder + inChest({-0.3f, 0.25f, -0.1f});
                b = rearShoulder + inChest({0.45f, 0.05f, 0.45f});
            }
            rearHand = path(rearHand, a, b);
            if (bat)
                leadHand = rearHand + chest * glm::vec3(0.0f, 0.05f, -0.08f) * s;
            break;
        }
        default:
            break;
        }
    } else if (striking && st.mode == Mode::Clinch && mi.limb == Limb::Head) {
        // (A headbutt from the clinch: the trunk does it; the hands keep hold.)
    }
    if (st.weapon == 3 && st.mode == Mode::Stand && !striking) {
        // A pistol pointed (two hands) at whoever they're facing.
        rearHand = rearShoulder + inChest({0.22f, 0.12f, 0.5f});
        leadHand = rearHand + chest * glm::vec3(sign * 0.03f, -0.03f, -0.04f) * s;
    } else if ((st.weapon == 1 || st.weapon == 2) && st.mode == Mode::Stand && !striking) {
        // A knife low and forward, or a bat cocked on the shoulder.
        rearHand = st.weapon == 1 ? rearShoulder + inChest({0.15f, -0.15f, 0.32f}) : rearShoulder + inChest({0.0f, 0.12f, 0.05f});
        if (st.weapon == 2)
            leadHand = rearHand + chest * glm::vec3(0.0f, -0.07f, 0.02f) * s;
    }
    if (arms && !st.skipArms) {
        solveTwoBone(pose, mp, leadUp, leadFore, upper, palm, leadHand, leadPole, false);
        solveTwoBone(pose, mp, rearUp, rearFore, upper, palm, rearHand, rearPole, false);
    }
    (void)u;
}

void handFrame(const HumanoidPose& pose, const HumanoidRig& rig, glm::vec3& palm, glm::vec3& forward)
{
    ModelPose mp;
    fk(pose, rig, mp);
    palm = mp.pos[ForeArmR] + mp.rot[ForeArmR] * glm::vec3(0.0f, -kPalm * rig.scale(), 0.0f);
    forward = mp.rot[ForeArmR] * glm::vec3(0, -1, 0);
}

} // namespace sandbox::fight
