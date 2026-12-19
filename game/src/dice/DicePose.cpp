#include "dice/DicePose.h"

#include "Animation.h"
#include "motion/Hands.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

namespace sandbox::dice {

using namespace redline::physics;

namespace {

const glm::vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

struct Model {
    std::array<glm::vec3, BoneCount> pos{};
    std::array<glm::quat, BoneCount> rot{};
};

void solve(const HumanoidPose& pose, const HumanoidRig& rig, Model& out)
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

// Two-bone reach: the end of `lower` (l2 along it) goes to `target`, the knee or elbow toward `pole`.
void reach(HumanoidPose& pose, const Model& m, int upper, int lower, float l1, float l2, const glm::vec3& target, const glm::vec3& pole,
           bool knee)
{
    const glm::vec3 root = m.pos[size_t(upper)];
    const glm::vec3 v = target - root;
    const glm::vec3 dir = glm::length(v) > 1e-4f ? glm::normalize(v) : glm::vec3(0, -1, 0);
    const float dist = std::clamp(glm::length(v), std::abs(l1 - l2) + 0.03f, (l1 + l2) * 0.995f);
    const float cosA = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
    glm::vec3 side = pole - dir * glm::dot(pole, dir);
    side = glm::length(side) > 1e-4f ? glm::normalize(side) : kZ;
    const glm::vec3 mid = root + (dir * cosA + side * sinA) * l1, end = root + dir * dist;
    const glm::vec3 u = glm::normalize(mid - root), f = glm::normalize(end - mid);
    glm::vec3 bend = f - u * glm::dot(f, u);
    bend = glm::length(bend) < 1e-3f ? -side : glm::normalize(bend);
    if (knee)
        bend = -bend; // shins fold back, forearms fold forward
    const glm::vec3 yU = -u, zU = glm::normalize(bend - yU * glm::dot(bend, yU)), xU = glm::cross(yU, zU);
    const glm::quat rU = glm::quat_cast(glm::mat3(xU, yU, zU));
    const glm::vec3 yF = -f, xF = glm::normalize(xU - yF * glm::dot(xU, yF)), zF = glm::cross(xF, yF);
    const glm::quat rF = glm::quat_cast(glm::mat3(xF, yF, zF));
    const int parent = humanoidBone(upper).parent;
    pose.local[size_t(upper)] = glm::normalize(glm::inverse(m.rot[size_t(parent)]) * rU);
    pose.local[size_t(lower)] = glm::normalize(glm::inverse(rU) * rF);
}

float ease(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

void applyDiceStance(HumanoidPose& pose, const DiceStance& st, const HumanoidRig& rig)
{
    using Mode = DiceStance::Mode;
    if (st.mode == Mode::Off || st.blend <= 0.001f)
        return;
    const float s = rig.scale();
    const float own = float(st.seed % 97u) / 97.0f, own2 = float(st.seed / 97u % 89u) / 89.0f; // 0..1 each
    const float sway = std::sin(st.time * (0.9f + own * 0.5f) + own * 6.0f);
    HumanoidPose p = pose;

    // A throw: draw back past the hip, then out low and open the hand.
    float back = 0.0f, out = 0.0f;
    if (st.throwT >= 0.0f) {
        back = ease(st.throwT / 0.12f) * (1.0f - ease((st.throwT - 0.12f) / 0.1f));
        out = ease((st.throwT - 0.14f) / 0.13f) * (1.0f - ease((st.throwT - 0.38f) / 0.17f));
    }

    // --- Hips and trunk ---
    float hips = 0.955f, set = 0.0f, tip = 0.0f, lean = 0.0f;
    switch (st.mode) {
    case Mode::Squat: hips = 0.37f + 0.05f * own; set = -0.20f; tip = 0.30f; lean = 0.42f + 0.1f * own2; break;
    case Mode::Kneel: hips = 0.50f; set = -0.06f; tip = 0.10f; lean = 0.42f + 0.1f * own2; break;
    case Mode::Sit: hips = st.seat + 0.10f; set = -0.06f; tip = 0.12f; lean = 0.48f + 0.12f * own2; break;
    default: hips = 0.91f; set = -0.10f; tip = 0.22f; lean = 0.30f + 0.08f * own2; break; // bent over for a look
    }
    lean += 0.34f * st.reach + 0.20f * out - 0.10f * back - 0.40f * st.cheer + 0.16f * st.groan + 0.015f * sway;
    if (st.mode != Mode::Sit)
        hips += (0.10f * st.cheer + 0.01f * std::abs(std::sin(st.time * 7.0f)) * st.cheer);
    p.pelvisOffset = glm::vec3(0.01f * sway, hips - 0.955f, set) * s;
    p.local[Pelvis] = glm::angleAxis(tip, kX);
    const float turn = 0.22f * back - 0.22f * out; // the throwing shoulder
    p.local[Spine] = glm::angleAxis(turn * 0.5f, kY) * glm::angleAxis(lean * 0.55f, kX);
    p.local[Chest] = glm::angleAxis(turn * 0.5f, kY) * glm::angleAxis(lean * 0.45f, kX);
    // The eyes stay on the dice however the back is bent.
    const float nod = std::clamp(st.lookDown + 0.35f * st.groan - 0.3f * st.cheer - (tip + lean) * 0.75f, -0.75f, 0.6f);
    p.local[Head] = glm::angleAxis(std::clamp(st.look, -1.0f, 1.0f), kY) * glm::angleAxis(nod, kX);

    // --- Legs ---
    Model m;
    solve(p, rig, m);
    const float l1 = 0.438f * s, l2 = 0.443f * s;
    const float ankle = rig.restJoint(FootL).y;
    struct Foot {
        glm::vec3 at, pole;
        float pitch, yaw; // toes down (+), turned out
    };
    Foot left, right;
    switch (st.mode) {
    case Mode::Squat: // on the balls of the feet, knees wide
        left = {{0.17f, ankle / s + 0.075f, 0.03f}, {0.55f, 0.3f, 1.0f}, 0.42f, 0.35f};
        right = {{-0.17f, ankle / s + 0.075f, -0.05f}, {-0.55f, 0.3f, 1.0f}, 0.42f, -0.35f};
        break;
    case Mode::Kneel: // left foot planted ahead, right knee on the ground
        left = {{0.14f, ankle / s, 0.30f}, {0.25f, 0.4f, 1.0f}, 0.0f, 0.15f};
        right = {{-0.12f, 0.13f, -0.44f}, {-0.12f, -0.8f, 0.6f}, 1.15f, 0.0f};
        break;
    case Mode::Sit:
        left = {{0.16f, ankle / s, 0.62f + 0.05f * own}, {0.3f, 0.5f, 1.0f}, 0.0f, 0.25f};
        right = {{-0.17f, ankle / s, 0.60f - 0.02f * own}, {-0.3f, 0.5f, 1.0f}, 0.0f, -0.25f};
        break;
    default:
        left = {{0.14f, ankle / s, 0.06f}, {0.15f, 0.0f, 1.0f}, 0.0f, 0.2f};
        right = {{-0.14f, ankle / s, -0.10f}, {-0.15f, 0.0f, 1.0f}, 0.0f, -0.2f};
        break;
    }
    reach(p, m, ThighL, ShinL, l1, l2, left.at * s, left.pole, true);
    reach(p, m, ThighR, ShinR, l1, l2, right.at * s, right.pole, true);
    solve(p, rig, m);
    p.local[FootL] = glm::inverse(m.rot[ShinL]) * glm::angleAxis(left.yaw, kY) * glm::angleAxis(left.pitch, kX);
    p.local[FootR] = glm::inverse(m.rot[ShinR]) * glm::angleAxis(right.yaw, kY) * glm::angleAxis(right.pitch, kX);

    // --- Hands --- (model space, metres for the reference build)
    const glm::vec3 kneeL = m.pos[ShinL] / s, kneeR = m.pos[ShinR] / s, head = m.pos[Head] / s;
    glm::vec3 handL, handR;
    if (st.mode == Mode::Stand) { // hands on the knees
        handL = kneeL + glm::vec3(0.02f, 0.10f, 0.07f);
        handR = kneeR + glm::vec3(-0.02f, 0.10f, 0.07f);
    } else { // forearms over the knees, hands hanging between them
        handL = kneeL + glm::vec3(-0.10f - 0.04f * own, 0.04f, 0.15f);
        handR = kneeR + glm::vec3(0.09f + 0.05f * own2, 0.03f, 0.16f);
        if (st.mode == Mode::Kneel)
            handR = {-0.20f, hips + 0.02f, 0.26f};
    }
    handL = glm::mix(handL, glm::vec3(0.20f, hips + 0.40f, 0.42f), st.cash);
    const float rattle = std::sin(st.time * 34.0f), rattle2 = std::sin(st.time * 27.0f + 1.0f);
    handR = glm::mix(handR, glm::vec3(-0.27f, head.y + 0.02f, head.z + 0.14f) + glm::vec3(0.012f * rattle2, 0.035f * rattle, 0.02f * rattle),
                     ease(st.shake));
    handR = glm::mix(handR, glm::vec3(-0.06f, 0.05f, 0.62f + 0.05f * own), ease(st.reach));
    if (st.cheer > 0.0f) { // a fist pumped, or both hands up
        const float pump = 0.07f * std::sin(st.time * 11.0f + own * 5.0f);
        handR = glm::mix(handR, glm::vec3(-0.24f, head.y + 0.36f + pump, head.z + 0.10f), ease(st.cheer));
        if (own > 0.45f)
            handL = glm::mix(handL, glm::vec3(0.26f, head.y + 0.32f - pump, head.z + 0.08f), ease(st.cheer));
    }
    if (st.groan > 0.0f) { // a hand to the forehead, or both thrown open
        if (own2 > 0.5f)
            handR = glm::mix(handR, head + glm::vec3(-0.06f, 0.15f, 0.13f), ease(st.groan));
        else {
            handR = glm::mix(handR, glm::vec3(-0.42f, hips + 0.22f, 0.34f), ease(st.groan));
            handL = glm::mix(handL, glm::vec3(0.42f, hips + 0.22f, 0.34f), ease(st.groan));
        }
    }
    if (st.throwT >= 0.0f) {
        handR = glm::mix(handR, glm::vec3(-0.32f, hips + 0.05f, -0.02f), back);
        handR = glm::mix(handR, glm::vec3(-0.06f, 0.34f, 0.66f), out);
    }
    const float a1 = 0.259f * s, a2 = 0.36f * s; // to the palm
    solve(p, rig, m);
    reach(p, m, UpperArmL, ForeArmL, a1, a2, handL * s, {0.8f, -0.5f, -0.35f}, false);
    reach(p, m, UpperArmR, ForeArmR, a1, a2, handR * s, {-0.8f, -0.5f, -0.35f}, false);
    pose = blendPoses(pose, p, ease(st.blend));
}

motion::GripPair gripsFor(const DiceStance& st)
{
    using redline::anim::Grip;
    motion::GripPair g;
    g.left = st.cash > 0.4f ? Grip::Pinch : st.cheer > 0.4f ? Grip::Open : Grip::Relaxed;
    g.right = st.throwT >= kReleaseAt ? Grip::Spread
            : st.shake > 0.3f || st.throwT >= 0.0f || st.cheer > 0.4f ? Grip::Fist
            : st.reach > 0.4f ? Grip::Pinch : st.groan > 0.4f ? Grip::Open : Grip::Relaxed;
    return g;
}

} // namespace sandbox::dice
