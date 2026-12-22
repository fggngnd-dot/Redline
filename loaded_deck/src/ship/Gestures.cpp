#include "Gestures.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>

namespace deck::gesture {
using namespace redline::physics;

namespace {
glm::quat x(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat y(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat z(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }
void to(Pose& p, Bone b, const glm::quat& q, float how) { p.local[b] = glm::slerp(p.local[b], q, how); }
} // namespace

void clap(Pose& p, float t, float how)
{
    // Three claps a second; the hands meet in front of the breastbone.
    const float apart = 0.5f + 0.5f * std::cos(t * 19.0f), in = 0.60f - 0.34f * apart;
    to(p, UpperArmL, x(-0.52f) * z(0.10f), how);
    to(p, UpperArmR, x(-0.52f) * z(-0.10f), how);
    to(p, ForeArmL, x(-1.30f) * z(-in), how);
    to(p, ForeArmR, x(-1.30f) * z(in), how);
}

void brawl(Pose& p, float t, float how)
{
    // Left, right, wait: a swing takes a third of a second.
    const float beat = std::fmod(t, 1.7f), l = std::exp(-40.0f * (beat - 0.35f) * (beat - 0.35f)), r = std::exp(-32.0f * (beat - 0.80f) * (beat - 0.80f));
    to(p, UpperArmL, x(-0.75f - 0.70f * l) * z(0.10f), how);
    to(p, UpperArmR, x(-0.70f - 0.75f * r) * z(-0.10f), how);
    to(p, ForeArmL, x(-1.95f + 1.65f * l), how);
    to(p, ForeArmR, x(-1.95f + 1.65f * r), how);
}

void cheer(Pose& p, float t, float how)
{
    const float shake = 0.16f * std::sin(t * 11.0f);
    to(p, UpperArmL, x(-2.45f + shake) * z(0.30f), how);
    to(p, UpperArmR, x(-2.55f - shake) * z(-0.30f), how);
    to(p, ForeArmL, x(-0.70f - shake), how);
    to(p, ForeArmR, x(-0.60f + shake), how);
    p.local[Spine] = x(-0.06f * how) * p.local[Spine];
}

void groan(Pose& p, float t, float how)
{
    p.local[Spine] = x(0.10f * how) * p.local[Spine];
    p.local[Head] = y(0.30f * how * std::sin(t * 4.2f)) * x(0.24f * how) * p.local[Head];
}

void watch(Pose& p, float t, float how)
{
    p.local[Spine] = x((0.09f + 0.02f * std::sin(t * 0.5f)) * how) * p.local[Spine];
    p.local[Head] = x(0.20f * how) * p.local[Head];
}

void behind(Pose& p, float, float how)
{
    to(p, UpperArmL, x(0.42f) * z(0.16f), how);
    to(p, UpperArmR, x(0.42f) * z(-0.16f), how);
    to(p, ForeArmL, x(-0.25f) * z(-0.72f), how);
    to(p, ForeArmR, x(-0.25f) * z(0.72f), how);
}

void carry(Pose& p, float t, float how)
{
    to(p, UpperArmR, x(-0.18f) * z(-0.10f), how);
    to(p, ForeArmR, x(-1.45f + 0.02f * std::sin(t * 1.1f)) * z(0.12f) * y(-1.45f), how); // palm up, under the tray
}

void offer(Pose& p, float t, float how)
{
    to(p, UpperArmR, x(-0.62f) * z(-0.05f), how);
    to(p, ForeArmR, x(-0.95f + 0.02f * std::sin(t * 1.1f)) * z(0.08f) * y(-1.45f), how);
}

} // namespace deck::gesture
