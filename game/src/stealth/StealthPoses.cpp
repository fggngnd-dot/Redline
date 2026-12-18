#include "stealth/StealthPoses.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::stealth {

using namespace redline::physics;

namespace {

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }
float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

HumanoidPose sneakPose(const LocomotionState& s)
{
    // Same conventions as Animation.cpp: rotX(+a) swings a downward limb
    // back and an upward bone forward; the body faces +Z.
    HumanoidPose p;
    const float move = smooth01(s.speed / 0.8f);
    const float sp = std::sin(s.phase), cp = std::cos(s.phase);
    auto leg = [&](int thigh, int shin, int foot, float phase) {
        const float a = std::sin(phase), c = std::cos(phase);
        const float t = -0.95f - 0.32f * move * a;                          // thigh: forward, swinging
        const float k = 1.45f + 0.35f * move * std::pow(std::max(c, 0.0f), 1.5f); // knee bent, lifting on the swing
        p.local[size_t(thigh)] = rotX(t) * rotZ(thigh == ThighL ? 0.08f : -0.08f);
        p.local[size_t(shin)] = rotX(k);
        p.local[size_t(foot)] = rotX(-(t + k) * 0.9f + 0.1f * move * a);
    };
    leg(ThighL, ShinL, FootL, s.phase);
    leg(ThighR, ShinR, FootR, s.phase + 3.14159265f);
    p.pelvisOffset = {0.0f, -0.29f + 0.02f * move * std::cos(2.0f * s.phase), -0.04f};
    p.local[Pelvis] = rotY(0.08f * move * sp);
    p.local[Spine] = rotX(0.38f) * rotY(-0.06f * move * sp);
    p.local[Chest] = rotX(0.16f + 0.01f * std::sin(s.time * 1.5f));
    p.local[Head] = rotX(-0.42f) * rotY(0.12f * std::sin(s.time * 0.7f)); // eyes up, scanning
    // Hands forward and low, elbows bent, ready to grab or steady yourself.
    p.local[UpperArmL] = rotZ(0.22f) * rotX(-0.55f + 0.12f * move * sp);
    p.local[UpperArmR] = rotZ(-0.22f) * rotX(-0.55f - 0.12f * move * sp);
    p.local[ForeArmL] = rotX(-1.05f);
    p.local[ForeArmR] = rotX(-1.05f);
    (void)cp;
    return p;
}

void takedownArms(HumanoidPose& p, float t, bool armed)
{
    if (armed) {
        // Raised, then brought down hard.
        const float up = smooth01(t / 0.35f), down = smooth01((t - 0.35f) / 0.25f);
        p.local[UpperArmR] = rotZ(-0.2f) * rotX(-2.4f * up + 1.6f * down);
        p.local[ForeArmR] = rotX(-1.2f * up + 0.9f * down);
        p.local[Spine] = p.local[Spine] * rotX(-0.15f * up + 0.35f * down);
        return;
    }
    // A reach, then the hold: right forearm across the throat, left hand locking it, squeezing.
    const float reach = smooth01(t / 0.25f);
    const float squeeze = 0.06f * std::sin(t * 40.0f) * smooth01((t - 0.25f) / 0.2f);
    p.local[UpperArmR] = rotZ(-0.15f + 0.65f * reach) * rotX(-1.35f * reach);
    p.local[ForeArmR] = rotY(-0.4f * reach) * rotX(-1.95f * reach + squeeze);
    p.local[UpperArmL] = rotZ(0.15f - 0.55f * reach) * rotX(-1.2f * reach);
    p.local[ForeArmL] = rotY(0.4f * reach) * rotX(-1.7f * reach - squeeze);
    p.local[Spine] = p.local[Spine] * rotX(-0.12f * reach); // leaning back, pulling them off balance
    p.local[Head] = p.local[Head] * rotX(0.15f * reach);
}

} // namespace sandbox::stealth
