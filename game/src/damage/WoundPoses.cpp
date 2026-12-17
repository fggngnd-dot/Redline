#include "damage/WoundPoses.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::damage {

using namespace redline::physics;

namespace {

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }
const glm::quat kIdentity(1.0f, 0.0f, 0.0f, 0.0f);

bool isTorso(int b) { return b == Pelvis || b == Spine || b == Chest; }

// A hand pressed to the body: `left` = which hand; `height` 0 hip .. 1 chest.
void handOnBody(HumanoidPose& p, bool left, float height, float press)
{
    const float s = left ? 1.0f : -1.0f;
    const int upper = left ? UpperArmL : UpperArmR, fore = left ? ForeArmL : ForeArmR;
    p.local[upper] = rotZ(s * 0.12f) * rotX(-0.22f - 0.38f * height - press * 0.04f);
    p.local[fore] = rotY(-s * (0.85f + 0.25f * height)) * rotX(-1.45f - 0.5f * height);
}

} // namespace

float mobility(const BodyDamage& body)
{
    if (!body.hurt())
        return 1.0f;
    const float legs = std::min(body.legWorks(true), body.legWorks(false));
    float m = legs < 0.75f ? 0.25f + 0.5f * legs : 1.0f;
    const float lost = body.bloodLost();
    m *= 1.0f - std::clamp((lost - 600.0f) / 2000.0f, 0.0f, 0.5f);
    if (body.pain > 0.6f)
        m *= 0.85f;
    return std::clamp(m, 0.15f, 1.0f);
}

void applyWoundPose(HumanoidPose& p, const BodyDamage& body, const LocomotionState& loco, float stagger, float side,
                    float back)
{
    if (!body.hurt() && stagger <= 0.0f)
        return;
    const float hurt = std::clamp(body.pain * 0.7f + body.bloodLost() / 2500.0f, 0.0f, 1.0f);

    // A limp: the hurt leg barely bends and takes little weight; the body dips onto the good one.
    const float l = body.legWorks(true), r = body.legWorks(false);
    if (std::min(l, r) < 0.85f) {
        const bool leftHurt = l < r;
        const float k = 1.0f - std::min(l, r);
        const int thigh = leftHurt ? ThighL : ThighR, shin = leftHurt ? ShinL : ShinR, foot = leftHurt ? FootL : FootR;
        p.local[thigh] = glm::slerp(p.local[thigh], kIdentity, 0.55f * k) * rotZ((leftHurt ? 1.0f : -1.0f) * 0.06f * k);
        p.local[shin] = glm::slerp(p.local[shin], kIdentity, 0.65f * k);
        p.local[foot] = glm::slerp(p.local[foot], rotX(0.2f), 0.5f * k);
        const float dip = std::max(0.0f, std::sin(loco.phase + (leftHurt ? 0.0f : 3.14159f)));
        p.pelvisOffset.y -= 0.05f * k * dip;
        p.local[Spine] = p.local[Spine] * rotZ((leftHurt ? -1.0f : 1.0f) * 0.13f * k * (0.5f + dip));
    }

    // A hand on the worst wound.
    const int wi = body.clutchWound();
    if (wi >= 0) {
        const Wound& w = body.wounds[size_t(wi)];
        const bool leftArmOk = body.armWorks(true) > 0.4f, rightArmOk = body.armWorks(false) > 0.4f;
        if (isTorso(w.bone) || (w.bone == Head && w.organ == Organ::Neck)) {
            bool left = w.local.x >= 0.0f;
            if (left && !leftArmOk)
                left = false;
            if (!left && !rightArmOk)
                left = true;
            if ((left && leftArmOk) || (!left && rightArmOk)) {
                if (w.bone == Head) {
                    const float s = left ? 1.0f : -1.0f;
                    p.local[left ? UpperArmL : UpperArmR] = rotZ(s * 0.15f) * rotX(-0.95f);
                    p.local[left ? ForeArmL : ForeArmR] = rotY(-s * 0.55f) * rotX(-2.35f);
                } else {
                    const float height = w.bone == Chest ? 0.9f : w.bone == Spine ? 0.45f : 0.1f;
                    handOnBody(p, left, height, hurt);
                }
            }
            // Doubled over a little from a body wound.
            p.local[Spine] = p.local[Spine] * rotX(0.22f * hurt + 0.08f);
            p.local[Chest] = p.local[Chest] * rotX(0.12f * hurt);
            p.local[Head] = p.local[Head] * rotX(0.1f * hurt);
        } else if (w.bone == UpperArmL || w.bone == ForeArmL || w.bone == UpperArmR || w.bone == ForeArmR) {
            // The other hand grips the hurt arm, which is held in close.
            const bool hurtLeft = w.bone == UpperArmL || w.bone == ForeArmL;
            const float s = hurtLeft ? 1.0f : -1.0f;
            if (!body.detached(hurtLeft ? UpperArmL : UpperArmR)) {
                p.local[hurtLeft ? UpperArmL : UpperArmR] = rotZ(s * 0.04f) * rotX(-0.2f);
                p.local[hurtLeft ? ForeArmL : ForeArmR] = rotY(-s * 0.4f) * rotX(-1.1f);
            }
            if (body.armWorks(!hurtLeft) > 0.4f) {
                p.local[hurtLeft ? UpperArmR : UpperArmL] = rotZ(s * 0.3f) * rotX(-0.5f);
                p.local[hurtLeft ? ForeArmR : ForeArmL] = rotY(s * 1.2f) * rotX(-1.6f);
            }
            p.local[Chest] = p.local[Chest] * rotY(s * 0.12f) * rotX(0.08f);
        } else if (w.bone != Head) {
            // A hand down on the hurt leg.
            const bool leftLeg = w.bone == ThighL || w.bone == ShinL || w.bone == FootL;
            if (leftLeg ? leftArmOk : rightArmOk) {
                const float s = leftLeg ? 1.0f : -1.0f;
                p.local[leftLeg ? UpperArmL : UpperArmR] = rotZ(-s * 0.05f) * rotX(-0.28f);
                p.local[leftLeg ? ForeArmL : ForeArmR] = rotY(-s * 0.3f) * rotX(-0.35f);
                p.local[Spine] = p.local[Spine] * rotX(0.12f) * rotZ(s * 0.08f);
            }
        }
    }
    // A limb that's gone: the stump held close.
    for (int b : {UpperArmL, ForeArmL, UpperArmR, ForeArmR})
        if (body.isSevered(b)) {
            const int parent = parentBone(b);
            if (parent == UpperArmL || parent == UpperArmR)
                p.local[parent] = rotX(-0.55f) * rotZ(parent == UpperArmL ? 0.2f : -0.2f);
        }

    // The jolt of a hit: thrown back (or forward) and twisted, arms out.
    if (stagger > 0.0f) {
        const float s = stagger * stagger * (3.0f - 2.0f * stagger);
        p.local[Spine] = p.local[Spine] * rotX(-0.3f * s * back) * rotZ(0.18f * s * side);
        p.local[Chest] = p.local[Chest] * rotX(-0.25f * s * back) * rotY(0.25f * s * side);
        p.local[Head] = p.local[Head] * rotX(-0.35f * s * back) * rotZ(0.2f * s * side);
        p.local[UpperArmL] = glm::slerp(p.local[UpperArmL], rotZ(0.75f) * rotX(-0.4f), 0.6f * s);
        p.local[UpperArmR] = glm::slerp(p.local[UpperArmR], rotZ(-0.75f) * rotX(-0.4f), 0.6f * s);
        p.pelvisOffset.y -= 0.06f * s;
        p.pelvisOffset.z -= 0.05f * s * back;
    }
}

HumanoidPose crawlPose(float t, const BodyDamage& body)
{
    HumanoidPose p;
    const float phase = t * 1.7f;
    const float sl = std::sin(phase), sr = std::sin(phase + 3.14159f);
    const bool armL = body.armWorks(true) > 0.3f, armR = body.armWorks(false) > 0.3f;
    // Arms reach ahead (overhead, as the body lies tipped forward), out to the sides, pulling in turn.
    auto arm = [&](bool left, float s, bool works) {
        const float side = left ? 1.0f : -1.0f;
        const int upper = left ? UpperArmL : UpperArmR, fore = left ? ForeArmL : ForeArmR;
        if (!works) {
            p.local[upper] = rotZ(side * 0.15f) * rotX(-0.1f);
            p.local[fore] = rotX(-0.2f);
            return;
        }
        const float reach = 0.5f + 0.5f * s; // 1 = stretched out ahead, 0 = pulled back under the shoulder
        p.local[upper] = rotZ(side * (0.55f - 0.2f * reach)) * rotX(-(1.75f + 1.05f * reach));
        p.local[fore] = rotX(-(0.25f + 1.25f * (1.0f - reach)));
    };
    arm(true, sl, armL);
    arm(false, sr, armR);
    // Legs drag; a good leg pushes, knee out to the side, now and then.
    auto leg = [&](bool left, float s) {
        const float side = left ? 1.0f : -1.0f;
        const int thigh = left ? ThighL : ThighR, shin = left ? ShinL : ShinR, foot = left ? FootL : FootR;
        const float works = body.legWorks(left);
        const float push = works > 0.5f ? 0.5f + 0.5f * -s : 0.0f;
        p.local[thigh] = rotZ(side * (0.12f + 0.55f * push)) * rotX(-0.35f * push);
        p.local[shin] = rotX(0.15f + 1.1f * push);
        p.local[foot] = rotX(0.6f);
    };
    leg(true, sl);
    leg(false, sr);
    p.local[Spine] = rotY(0.08f * sl) * rotZ(0.06f * sl);
    p.local[Chest] = rotX(-0.18f) * rotY(0.1f * sl);
    p.local[Head] = rotX(-0.75f) * rotY(-0.15f * sl); // looking ahead along the ground
    return p;
}

float writhe(float t, uint32_t seed)
{
    const float a = std::sin(t * 0.9f + float(seed % 13));
    const float b = std::sin(t * 2.3f + float(seed % 7) * 1.7f);
    return std::clamp(0.5f + 0.35f * a + 0.25f * b, 0.0f, 1.0f);
}

} // namespace sandbox::damage
