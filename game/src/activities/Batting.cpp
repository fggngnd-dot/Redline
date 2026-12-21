#include "activities/Batting.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kDeg = 3.14159265f / 180.0f;
float unit(uint32_t& s)
{
    s = s * 747796405u + 2891336453u;
    uint32_t x = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (float((x >> 22u) ^ x) + 0.5f) / 4294967296.0f;
}
float gauss(uint32_t& s)
{
    const float a = std::max(1e-6f, unit(s)), b = unit(s);
    return std::sqrt(-2.0f * std::log(a)) * std::cos(6.2831853f * b);
}
} // namespace

const char* hitName(HitKind k)
{
    switch (k) {
    case HitKind::Whiff: return "Swing and a miss";
    case HitKind::Foul: return "Foul";
    case HitKind::Grounder: return "Ground ball";
    case HitKind::LineDrive: return "Line drive!";
    case HitKind::FlyBall: return "Fly ball";
    case HitKind::PopUp: return "Pop-up";
    }
    return "";
}

void Batting::fly(BattingBallState& b, float dt, bool lift) const
{
    const BattingSpec& s = m_spec;
    const float area = 3.14159265f * s.radius * s.radius;
    const float v = glm::length(b.vel);
    glm::vec3 acc(0.0f, -9.81f, 0.0f);
    if (v > 1e-3f) {
        const float q = 0.5f * s.air * v * v * area / s.mass;
        acc -= b.vel / v * (q * s.cd);
        if (lift) {
            // Backspin lifts at right angles to the flight, in the vertical plane through it.
            const glm::vec3 side = glm::normalize(glm::cross(b.vel, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-6f, 0.0f, 0.0f));
            const glm::vec3 up = glm::normalize(glm::cross(side, b.vel));
            acc += up * (q * s.cl);
        }
    }
    b.vel += acc * dt;
    b.pos += b.vel * dt;
}

Pitch Batting::pitch(float mph, uint32_t seed) const
{
    const BattingSpec& s = m_spec;
    Pitch p;
    p.speed = mph * (1.0f + 0.012f * gauss(seed));
    const float v = p.speed * 0.44704f;
    p.release = {0.0f, s.releaseHeight, s.machineDistance};
    // Aim for the middle of the zone (0.8 m up at the plate), with the machine's scatter: solve for the drop by trial.
    const float targetY = 0.8f + 0.12f * gauss(seed), targetX = 0.07f * gauss(seed);
    float pitchUp = 0.0f;
    for (int it = 0; it < 6; ++it) {
        Pitch tryP = p;
        const glm::vec3 dir = glm::normalize(glm::vec3(targetX / s.machineDistance, pitchUp, -1.0f));
        tryP.velocity = dir * v;
        float t, y, x;
        if (!arrival(tryP, t, y, x))
            break;
        // arrival() reports the contact plane; correct toward the plate's height there.
        pitchUp += (targetY - y) / (s.machineDistance - s.contactAhead);
    }
    p.velocity = glm::normalize(glm::vec3(targetX / s.machineDistance, pitchUp, -1.0f)) * v;
    return p;
}

bool Batting::arrival(const Pitch& p, float& t, float& height, float& x) const
{
    BattingBallState b{p.release, p.velocity};
    const float plane = m_spec.contactAhead;
    for (t = 0.0f; t < 3.0f; t += 0.0005f) {
        const BattingBallState before = b;
        fly(b, 0.0005f, false);
        if (b.pos.z <= plane) {
            const float f = (before.pos.z - plane) / std::max(1e-6f, before.pos.z - b.pos.z);
            t += 0.0005f * f;
            height = before.pos.y + (b.pos.y - before.pos.y) * f;
            x = before.pos.x + (b.pos.x - before.pos.x) * f;
            return true;
        }
    }
    return false;
}

float Batting::carry(float exitSpeed, float launchDeg) const
{
    BattingBallState b{{0.0f, 0.9f, 0.0f}, glm::vec3(0.0f, std::sin(launchDeg * kDeg), std::cos(launchDeg * kDeg)) * exitSpeed};
    for (float t = 0.0f; t < 12.0f; t += 0.002f) {
        fly(b, 0.002f, launchDeg > 0.0f);
        if (b.pos.y <= 0.0f)
            break;
    }
    return std::max(0.0f, b.pos.z);
}

Hit Batting::swing(const Pitch& p, float trigger, float aimHeight) const
{
    const BattingSpec& s = m_spec;
    Hit h;
    float t, y, x;
    if (!arrival(p, t, y, x))
        return h;
    h.timing = t - (trigger + s.swingTime); // + early: the bat got there first
    // Where the barrel is when the ball crosses: early or late the bat's off the contact point,
    // and its height is where Teo looked for it.
    h.height = y - aimHeight;
    const float reach = s.batR + s.radius;
    if (std::abs(h.timing) > 0.05f || std::abs(h.height) > reach) {
        h.kind = HitKind::Whiff;
        return h;
    }
    const float off = h.height / reach;      // -1..1
    const float sweet = 1.0f - off * off;     // squared off the barrel's middle
    const float timingLoss = 1.0f - std::min(1.0f, std::abs(h.timing) / 0.05f) * 0.35f;
    const float q = s.q * (0.35f + 0.65f * sweet);
    const float vp = glm::length(p.velocity) * 0.92f; // it's slowed on the way in
    h.exitSpeed = q * vp + (1.0f + q) * s.batSpeed * timingLoss * (0.55f + 0.45f * sweet);
    // Over the middle: driven down; under it: lifted. The swing itself comes up ~8 degrees.
    h.launch = 8.0f - off * 55.0f;
    h.spray = h.timing / 0.01f * 12.0f;
    h.carry = h.launch > -5.0f ? carry(h.exitSpeed, h.launch) : 0.0f;
    if (std::abs(h.spray) > 45.0f)
        h.kind = HitKind::Foul;
    else if (h.launch < 10.0f)
        h.kind = HitKind::Grounder;
    else if (h.launch < 25.0f)
        h.kind = HitKind::LineDrive;
    else if (h.launch < 50.0f)
        h.kind = HitKind::FlyBall;
    else
        h.kind = HitKind::PopUp;
    return h;
}

} // namespace sandbox::activities
