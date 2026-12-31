// Damage to the code-drawn helicopters: see HeliDamage.h.

#include "HeliDamage.h"

#include "HelicopterModel.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdio>

namespace sandbox::heli {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kBladeLength = 5.35f;
constexpr float kRotorRate = 40.8f; // rad/s flying (390 a minute), as ServiceView draws it

float hash01(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x & 0xffffffu) / float(0x1000000);
}

// The closest the segments p0-p1 and q0-q1 come to each other.
float segmentDistance(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& q0, const glm::vec3& q1)
{
    const glm::vec3 d1 = p1 - p0, d2 = q1 - q0, r = p0 - q0;
    const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    float s = 0.0f, t = 0.0f;
    if (a < 1e-8f && e < 1e-8f)
        return glm::length(r);
    if (a < 1e-8f) {
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const float c = glm::dot(d1, r);
        if (e < 1e-8f) {
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const float b = glm::dot(d1, d2), denom = a * e - b * b;
            s = denom > 1e-8f ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    return glm::length((p0 + d1 * s) - (q0 + d2 * t));
}

// Blade i (of three) lets go: flies off along the way it was turning.
void tearBlade(Hurt& h, int i, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed, float time,
               Debris& debris)
{
    if (!(h.blades & (1u << i)))
        return;
    h.blades &= ~(1u << i);
    const float turn = rotorTurn(time, rotorSpeed), a = float(i) * 2.0943951f;
    const glm::quat q = glm::quat_cast(r) * glm::angleAxis(-(turn + a), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 out = q * glm::vec3(1.0f, 0.0f, 0.0f), up = r * glm::vec3(0.0f, 1.0f, 0.0f);
    const float omega = kRotorRate * rotorSpeed * rotorSpeed;
    Piece p;
    p.rotation = q;
    p.position = pos + r * kHub + out * 0.7f;
    // Its middle was going round at omega x half its length; it keeps turning end over end about the mast.
    p.velocity = velocity + glm::cross(out, up) * (omega * 0.5f * kBladeLength) + up * 4.0f;
    p.spin = -up * (omega * 0.6f);
    p.born = time;
    p.tail = false;
    debris.pieces.push_back(p);
    h.rotor = std::min(h.rotor, 0.35f);
    if (!h.down) {
        h.down = true;
        h.downAt = time;
    }
    std::printf("[services] a helicopter's main rotor blade tore off\n");
}

void tearTail(Hurt& h, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed, float time, Debris& debris)
{
    if (!h.tailOn)
        return;
    h.tailOn = false;
    Piece p;
    p.tail = true;
    p.rotation = glm::quat_cast(r);
    p.position = pos + r * kTail;
    p.velocity = velocity + r * glm::vec3(-9.0f, 3.0f, -2.0f);
    p.spin = r * glm::vec3(kRotorRate * 5.0f * rotorSpeed * 0.3f, 2.0f, 1.0f);
    p.born = time;
    debris.pieces.push_back(p);
    if (!h.down) {
        h.down = true;
        h.downAt = time;
    }
    std::printf("[services] a helicopter's tail rotor tore off\n");
}

// The fuel goes up: everything turning lets go.
void goUp(Hurt& h, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed, float time, Debris& debris)
{
    h.airframe = 1.0f;
    h.boom = true;
    for (int i = 0; i < 3; ++i)
        tearBlade(h, i, pos, r, velocity, rotorSpeed, time, debris);
    tearTail(h, pos, r, velocity, rotorSpeed, time, debris);
    std::printf("[services] a helicopter went up in an explosion\n");
}

} // namespace

glm::mat3 frame(float yaw, float pitch, float roll)
{
    return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(pitch, glm::vec3(1, 0, 0)) * glm::angleAxis(roll, glm::vec3(0, 0, 1)));
}

float rotorTurn(float time, float rotorSpeed)
{
    return std::fmod(time * kRotorRate * rotorSpeed * rotorSpeed, 2.0f * kPi);
}

bool bulletHit(Hurt& h, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed, const glm::vec3& muzzle,
               const glm::vec3& end, float damage, float time, Debris& debris, uint32_t seed)
{
    if (h.wrecked || damage <= 0.0f)
        return false;
    // (Its own door gunner's rounds start inside it.)
    if (glm::length(muzzle - pos) < 4.0f)
        return false;
    const bool wasAirframe = h.airframe >= 1.0f;
    // The tail rotor: a hit within a metre of its hub.
    const glm::vec3 tail = pos + r * kTail;
    if (h.tailOn && segmentDistance(muzzle, end, tail, tail) < 0.95f) {
        h.tail += damage / 160.0f;
        if (h.tail >= 1.0f)
            tearTail(h, pos, r, velocity, rotorSpeed, time, debris);
        return true;
    }
    // The main rotor's disc (where the blades sweep, if they're turning; one blade's worth of it if not).
    const glm::vec3 hub = pos + r * kHub, up = r * glm::vec3(0.0f, 1.0f, 0.0f);
    const float d0 = glm::dot(muzzle - hub, up), d1 = glm::dot(end - hub, up);
    if (h.blades && (d0 > 0.0f) != (d1 > 0.0f)) {
        const glm::vec3 at = muzzle + (end - muzzle) * (d0 / (d0 - d1));
        const float out = glm::length(at - hub);
        const float sweep = rotorSpeed > 0.3f ? 1.0f : 0.25f;
        if (out > 0.6f && out < kBladeLength && hash01(seed * 7u + 3u) < sweep) {
            h.rotor += damage / 280.0f;
            if (h.rotor >= 1.0f) {
                for (int k = 0; k < 3; ++k) {
                    const int i = int(seed + uint32_t(k)) % 3;
                    if (h.blades & (1u << i)) {
                        tearBlade(h, i, pos, r, velocity, rotorSpeed, time, debris);
                        break;
                    }
                }
            }
            return true;
        }
    }
    // The airframe: the cabin, then the tail boom.
    const bool cabin = segmentDistance(muzzle, end, pos + r * glm::vec3(0.0f, -0.05f, 2.2f), pos + r * glm::vec3(0.0f, 0.15f, -1.8f)) < 1.0f;
    const bool boom = !cabin && segmentDistance(muzzle, end, pos + r * glm::vec3(0.0f, 0.45f, -1.8f), pos + r * glm::vec3(0.0f, 0.6f, -6.6f)) < 0.35f;
    if (!cabin && !boom)
        return false;
    h.airframe += damage / 320.0f;
    if (h.airframe >= 1.0f && !wasAirframe)
        goUp(h, pos, r, velocity, rotorSpeed, time, debris);
    return true;
}

void blast(Hurt& h, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed, const glm::vec3& centre,
           float radius, float strength, float time, Debris& debris, uint32_t seed)
{
    if (h.wrecked)
        return;
    const float reach = radius * 1.6f;
    const float dist = glm::length(pos - centre);
    if (dist > reach + kBladeLength)
        return;
    const float f = std::clamp(1.0f - dist / reach, 0.0f, 1.0f);
    const bool was = h.airframe >= 1.0f;
    h.airframe += strength * f * f / 14.0f;
    // Each blade by how hard it was hit at its middle; the tail rotor likewise.
    for (int i = 0; i < 3; ++i) {
        if (!(h.blades & (1u << i)))
            continue;
        const float turn = rotorTurn(time, rotorSpeed), a = float(i) * 2.0943951f;
        const glm::vec3 out = glm::quat_cast(r) * (glm::angleAxis(-(turn + a), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::vec3 mid = pos + r * kHub + out * (0.5f * kBladeLength);
        const float pf = std::clamp(1.0f - glm::length(mid - centre) / reach, 0.0f, 1.0f);
        if (pf * strength > 4.0f + 6.0f * hash01(seed * 13u + uint32_t(i)))
            tearBlade(h, i, pos, r, velocity, rotorSpeed, time, debris);
    }
    const float tf = std::clamp(1.0f - glm::length(pos + r * kTail - centre) / reach, 0.0f, 1.0f);
    if (h.tailOn && tf * strength > 5.0f + 6.0f * hash01(seed * 17u + 5u))
        tearTail(h, pos, r, velocity, rotorSpeed, time, debris);
    if (h.airframe >= 1.0f && !was)
        goUp(h, pos, r, velocity, rotorSpeed, time, debris);
}

bool stepDown(Hurt& h, glm::vec3& pos, glm::vec3& velocity, float& yaw, float& pitch, float& roll, float& rotorSpeed, float floorY,
              bool water, float dt, float time, Debris& debris)
{
    if (!h.down || h.wrecked)
        return false;
    // How much of its weight the rotor still holds: all three blades turning (losing the tail rotor
    // costs it the power that went to the tail and the pilot's attention), none with one gone.
    const bool whole = h.bladeCount() == 3;
    const float lift = whole ? (h.tailOn ? 0.9f : 0.7f) * std::min(1.0f, rotorSpeed) : 0.0f;
    velocity.y -= 9.81f * (1.0f - lift) * dt;
    const float speed = glm::length(velocity);
    velocity -= velocity * std::min(1.0f, 0.004f * speed * dt);
    if (whole)
        velocity.x *= 1.0f - std::min(1.0f, 0.4f * dt), velocity.z *= 1.0f - std::min(1.0f, 0.4f * dt);
    if (!h.tailOn && whole)
        h.spin = std::min(h.spin + 1.4f * dt, 2.4f); // torque with nothing to stop it: round and round (~140 deg/s)
    else
        h.spin *= 1.0f - std::min(1.0f, 0.3f * dt);
    yaw += h.spin * dt;
    // Nothing holding it level: it noses over and lists.
    const float wantPitch = whole ? 0.12f : 0.55f, wantRoll = whole ? 0.25f * std::sin(time * 1.3f) : 0.6f;
    pitch += (wantPitch - pitch) * std::min(1.0f, 0.8f * dt);
    roll += (wantRoll - roll) * std::min(1.0f, 0.6f * dt);
    if (!whole)
        rotorSpeed = std::max(0.0f, rotorSpeed - 0.35f * dt);
    pos += velocity * dt;
    if (pos.y - 1.5f > floorY)
        return false;
    // Down. The skids crushed, over on its side a little; whatever was still turning lets go.
    const glm::mat3 r = frame(yaw, pitch, roll);
    for (int i = 0; i < 3; ++i)
        if (h.blades & (1u << i))
            tearBlade(h, i, pos, r, glm::vec3(0.0f), std::max(rotorSpeed, 0.4f), time, debris);
    pos.y = floorY + 1.15f;
    velocity = glm::vec3(0.0f);
    pitch = 0.1f;
    roll = 0.32f;
    rotorSpeed = 0.0f;
    h.spin = 0.0f;
    h.down = false;
    h.wrecked = true;
    h.wreckedAt = time;
    h.inWater = water;
    h.boom = !water;
    std::printf("[services] a helicopter came down %s\n", water ? "in the water" : "and exploded");
    return true;
}

} // namespace sandbox::heli
