#include "AnimalBody.h"
#include "AnimalPack.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>
#include <string>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox::wildlife {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;

constexpr int kParent[AnimalBoneCount] = {
    -1, Pelvis, Chest, Neck, Pelvis,
    Chest, FrontUpperL, FrontLowerL,
    Chest, FrontUpperR, FrontLowerR,
    Pelvis, HindUpperL, HindLowerL,
    Pelvis, HindUpperR, HindLowerR,
};

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float hash01(uint32_t n)
{
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return float(n & 0xffffffu) / 16777216.0f;
}

// Two unit vectors at right angles to `dir` (and each other).
void sidesOf(const glm::vec3& dir, glm::vec3& a, glm::vec3& b)
{
    const glm::vec3 helper = std::abs(dir.x) > 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    a = glm::normalize(glm::cross(helper, dir));
    if (glm::dot(a, glm::vec3(1, 0, 0)) < 0.0f && std::abs(dir.x) <= 0.9f)
        a = -a;
    b = glm::normalize(glm::cross(dir, a));
}

// For heads, necks, tails, horns and antlers: `a` across the animal (left or right) and
// `b` upward, both at right angles to `dir`. (sidesOf's pair is arbitrary round the
// axis: built with it, one eye and one ear sat above the other.)
void sideAndUp(const glm::vec3& dir, glm::vec3& a, glm::vec3& b)
{
    glm::vec3 side = glm::cross(glm::vec3(0, 1, 0), dir);
    if (glm::length(side) < 1e-3f)
        side = glm::vec3(1, 0, 0);
    a = glm::normalize(side);
    b = glm::normalize(glm::cross(dir, a));
    if (b.y < 0.0f) { // keep the pair's handedness (lofts face outward): turn both
        a = -a;
        b = -b;
    }
}

float segmentDistance(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-9f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

} // namespace

int animalBoneParent(int bone) { return kParent[std::clamp(bone, 0, AnimalBoneCount - 1)]; }
bool isLegBone(int bone) { return bone >= FrontUpperL; }

// ---------------------------------------------------------------------------
// The skeleton

AnimalSkeleton::AnimalSkeleton(const AnimalLook& look) : m_look(look)
{
    const SpeciesInfo& s = info();
    m_size = look.scale * (look.male ? s.maleScale : 1.0f);
    const float k = m_size;
    const float h = s.shoulderHeight * k, L = s.bodyLength * k, w = s.bodyWidth * k, d = s.bodyDepth * k;
    m_height = h;
    m_length = L;
    m_mass = s.massKg * k * k * k;
    const float st = s.stocky;

    const float rump = h * (st > 0.5f ? 1.0f : 0.97f) * s.backSlope;
    m_joint[Pelvis] = {0.0f, rump - d * 0.42f, -L * 0.42f};
    m_joint[Chest] = {0.0f, h - d * 0.48f, 0.02f * L};
    m_joint[Neck] = {0.0f, h - d * 0.30f, L * 0.47f};
    const glm::vec3 nd(0.0f, std::sin(s.neckAngle), std::cos(s.neckAngle));
    m_joint[Head] = m_joint[Neck] + nd * (s.neckLength * k);
    glm::vec3 headDir = glm::normalize(glm::vec3(0.0f, -0.55f, 0.85f));
    if (s.headDrop > -0.99f)
        headDir = glm::normalize(glm::vec3(0.0f, s.headDrop, std::sqrt(std::max(0.05f, 1.0f - s.headDrop * s.headDrop))));
    else if (s.tusks == Tusks::Boar)
        headDir = glm::normalize(glm::vec3(0.0f, -0.42f, 0.9f));
    else if (s.feline)
        headDir = glm::normalize(glm::vec3(0.0f, -0.3f, 0.95f));
    else if (st > 0.5f)
        headDir = glm::normalize(glm::vec3(0.0f, -0.28f, 0.96f));
    else if (s.canid)
        headDir = glm::normalize(glm::vec3(0.0f, -0.32f, 0.95f));
    m_end[Head] = m_joint[Head] + headDir * (s.headLength * k);

    m_joint[Tail] = {0.0f, rump - d * 0.14f, -L * 0.56f};
    glm::vec3 tailDir = glm::normalize(glm::vec3(0.0f, -0.8f, -0.6f));
    switch (s.tail) {
    case TailKind::Bushy: tailDir = glm::normalize(glm::vec3(0.0f, -0.72f, -0.7f)); break;
    case TailKind::Long: tailDir = glm::normalize(glm::vec3(0.0f, -0.78f, -0.62f)); break;
    case TailKind::Thick:
        tailDir = s.hopper ? glm::normalize(glm::vec3(0.0f, -0.55f, -0.84f)) : glm::normalize(glm::vec3(0.0f, -0.16f, -0.99f));
        if (s.sprawl || s.hopper)
            m_joint[Tail] = {0.0f, rump - d * 0.4f, -L * 0.56f};
        break;
    case TailKind::Flat: tailDir = glm::normalize(glm::vec3(0.0f, -0.3f, -0.95f)); break;
    case TailKind::Horse:
    case TailKind::Tufted: tailDir = glm::normalize(glm::vec3(0.0f, -0.88f, -0.45f)); break;
    default:
        if (s.tailLength < 0.13f)
            tailDir = glm::normalize(glm::vec3(0.0f, -0.25f, -0.97f));
        break;
    }
    if (s.tail == TailKind::Bushy && s.stocky > 0.55f && s.tailLength < 0.4f) // skunk, raccoon, squirrel: carried up and out
        tailDir = glm::normalize(glm::vec3(0.0f, 0.1f, -0.99f));
    if (s.tail == TailKind::Bushy && s.shoulderHeight < 0.15f) // a squirrel's tail curls up over its back
        tailDir = glm::normalize(glm::vec3(0.0f, 0.8f, -0.6f));
    // Long tails hang toward the ground but never through it (a cat's curls up at the end; a croc's drags).
    {
        const float len = s.tailLength * k;
        const float maxDrop = std::max(0.0f, m_joint[Tail].y - h * 0.06f);
        if (len > 1e-4f && -tailDir.y * len > maxDrop) {
            const float dy = -std::min(maxDrop / len, 0.99f);
            tailDir = glm::vec3(0.0f, dy, -std::sqrt(1.0f - dy * dy));
        }
    }
    m_end[Tail] = m_joint[Tail] + tailDir * (s.tailLength * k);

    // Legs: three bones each (upper, lower, and the long foot a hoofed
    // animal stands on tiptoe on). Stocky animals stand flatter on big paws.
    // Lizards and crocodilians sprawl: the upper leg reaches out sideways,
    // the lower drops to the ground.
    for (int side = 0; side < 2; ++side) {
        const float sx = side == 0 ? 1.0f : -1.0f;
        const int fu = side == 0 ? FrontUpperL : FrontUpperR;
        const int hu = side == 0 ? HindUpperL : HindUpperR;
        if (s.sprawl) {
            for (int leg = 0; leg < 2; ++leg) {
                const int u = leg == 0 ? fu : hu;
                const float z = leg == 0 ? L * 0.36f : -L * 0.36f;
                const float top = leg == 0 ? h : rump;
                const glm::vec3 hip(sx * w * 0.4f, top - d * 0.55f, z);
                const float reach = std::max(top * 0.75f, w * 0.35f);
                m_joint[u] = hip;
                m_joint[u + 1] = hip + glm::vec3(sx * reach, -top * 0.08f, leg == 0 ? reach * 0.15f : -reach * 0.1f);
                m_joint[u + 2] = {m_joint[u + 1].x + sx * reach * 0.12f, top * 0.12f, m_joint[u + 1].z};
                m_end[u + 2] = {m_joint[u + 2].x + sx * reach * 0.18f, 0.0f, m_joint[u + 2].z + reach * 0.3f};
            }
            continue;
        }
        // Hind: hip, stifle (forward), hock (back), hoof.
        const glm::vec3 hip(sx * w * 0.38f, rump - d * 0.52f, -L * 0.34f);
        const float hy = hip.y;
        float footFrac = glm::mix(0.27f, 0.12f, st);
        const float upperFrac = glm::mix(0.34f, 0.46f, st);
        if (s.hopper)
            footFrac = 0.1f;
        m_joint[hu] = hip;
        m_joint[hu + 1] = hip + glm::vec3(0.0f, -hy * upperFrac, hy * glm::mix(0.11f, 0.05f, st) * (s.hopper ? 2.5f : 1.0f));
        m_joint[hu + 2] = {hip.x, hy * footFrac, hip.z - hy * glm::mix(0.12f, 0.02f, st) * (s.hopper ? 2.0f : 1.0f)};
        m_end[hu + 2] = {hip.x, 0.0f, m_joint[hu + 2].z + hy * (s.hopper ? 0.55f : glm::mix(0.03f, 0.1f, st))};
        // Front: shoulder, elbow (back), knee, hoof.
        const glm::vec3 shoulder(sx * w * 0.33f, h - d * 0.6f, L * 0.36f);
        const float sy = shoulder.y;
        m_joint[fu] = shoulder;
        if (s.hopper) { // short arms held up in front of the chest
            m_joint[fu + 1] = shoulder + glm::vec3(0.0f, -sy * 0.2f, sy * 0.05f);
            m_joint[fu + 2] = shoulder + glm::vec3(0.0f, -sy * 0.42f, sy * 0.14f);
            m_end[fu + 2] = m_joint[fu + 2] + glm::vec3(0.0f, -sy * 0.08f, sy * 0.06f);
            continue;
        }
        m_joint[fu + 1] = shoulder + glm::vec3(0.0f, -sy * glm::mix(0.3f, 0.36f, st), -sy * 0.06f);
        m_joint[fu + 2] = {shoulder.x, sy * glm::mix(0.26f, 0.12f, st), shoulder.z - sy * 0.03f};
        m_end[fu + 2] = {shoulder.x, 0.0f, m_joint[fu + 2].z + sy * glm::mix(0.03f, 0.1f, st)};
    }
    // Each bone ends where its child starts.
    m_end[Pelvis] = m_joint[Chest];
    m_end[Chest] = m_joint[Neck];
    m_end[Neck] = m_joint[Head];
    for (int b : {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR}) {
        m_end[b] = m_joint[b + 1];
        m_end[b + 1] = m_joint[b + 2];
    }

    const float lt = s.legThickness * k;
    m_radius[Pelvis] = std::min(w, d) * 0.5f;
    m_radius[Chest] = std::min(w * 1.05f, d) * 0.5f;
    m_radius[Neck] = d * 0.22f;
    m_radius[Head] = s.headLength * k * 0.3f * (s.trunk ? 1.6f : s.tusks == Tusks::Hippo ? 1.25f : s.feline ? 1.2f : 1.0f);
    float tailR = s.tail == TailKind::Bushy ? 0.16f : 0.12f;
    if (s.tail == TailKind::Thick)
        tailR = 0.2f;
    else if (s.tail == TailKind::Flat)
        tailR = 0.3f;
    m_radius[Tail] = std::max(0.012f, std::min(s.tailLength * k * tailR, d * 0.42f));
    if (s.tail == TailKind::Thick)
        m_radius[Tail] = std::max(m_radius[Tail], std::min(w, d) * 0.3f);
    for (int b : {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR}) {
        m_radius[b] = lt * 1.25f;
        m_radius[b + 1] = lt * 0.7f;
        m_radius[b + 2] = lt * 0.5f;
    }
}

// ---------------------------------------------------------------------------
// Movement

Gait gaitFor(const SpeciesInfo& s, float speed)
{
    if (speed < s.trotSpeed * 0.75f)
        return Gait::Walk;
    if (speed < (s.trotSpeed + s.runSpeed) * 0.45f && s.runGait != Gait::Bound)
        return Gait::Trot;
    return s.runGait;
}

void animate(const AnimalSkeleton& sk, const AnimalMotion& m, AnimalPose& out)
{
    const SpeciesInfo& s = sk.info();
    out = AnimalPose{};
    const Gait gait = gaitFor(s, m.speed);
    // Phase offsets per leg: FL, FR, HL, HR.
    float off[4] = {0.25f, 0.75f, 0.0f, 0.5f}; // walk: the lateral four-beat
    float duty = 0.64f, amp = 0.36f, ref = s.walkSpeed;
    switch (gait) {
    case Gait::Walk: break;
    case Gait::Trot: off[0] = 0.5f; off[1] = 0.0f; off[2] = 0.0f; off[3] = 0.5f; duty = 0.5f; amp = 0.45f; ref = s.trotSpeed; break;
    case Gait::Gallop: off[0] = 0.52f; off[1] = 0.62f; off[2] = 0.0f; off[3] = 0.1f; duty = 0.38f; amp = 0.72f; ref = s.runSpeed * 0.7f; break;
    case Gait::Bound: off[0] = 0.5f; off[1] = 0.56f; off[2] = 0.0f; off[3] = 0.02f; duty = 0.34f; amp = 0.8f; ref = s.runSpeed * 0.6f; break;
    }
    // Turning on the spot still takes steps (W3): the legs walk round the turn.
    const float pivot = smooth01(std::abs(m.turn) / 1.2f) * (1.0f - m.rest);
    const float moving = std::max(smooth01(m.speed / std::max(0.2f, s.walkSpeed * 0.5f)), pivot * 0.55f);
    amp *= moving * std::clamp(0.55f + 0.45f * m.speed / std::max(ref, 0.1f), 0.0f, 1.15f);
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0);
    auto rx = [&](float a) { return glm::angleAxis(a, X); };

    const int uppers[4] = {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR};
    if (s.sprawl) { // a lizard's diagonal walk whatever the speed
        off[0] = 0.5f; off[1] = 0.0f; off[2] = 0.0f; off[3] = 0.5f;
        duty = 0.6f;
    }
    for (int i = 0; i < 4; ++i) {
        const float ph = m.phase + off[i];
        const float sph = ph - std::floor(ph);
        float swing, lift;
        if (sph < duty) {
            const float u = sph / duty;
            swing = glm::mix(-amp, amp, u);
            lift = 0.0f;
        } else {
            const float u = (sph - duty) / (1.0f - duty);
            swing = glm::mix(amp, -amp, smooth01(u));
            lift = std::sin(kPi * u) * moving;
        }
        const int u = uppers[i];
        const bool front = i < 2;
        if (s.sprawl) {
            // The upper leg sweeps forward and back round the hip, lifting the knee to step.
            const float sx = (i == 0 || i == 2) ? 1.0f : -1.0f;
            out.local[size_t(u)] = glm::angleAxis(-swing * 0.9f * sx, Y) * glm::angleAxis(lift * 0.45f * sx, glm::vec3(0, 0, 1));
            out.local[size_t(u + 1)] = glm::angleAxis(swing * 0.3f * sx, Y);
            continue;
        }
        if (s.hopper && front) { // the little arms hang, swaying a touch
            out.local[size_t(u)] = rx(swing * 0.15f + 0.2f);
            out.local[size_t(u + 1)] = rx(-0.3f);
            continue;
        }
        if (front) {
            out.local[size_t(u)] = rx(swing * 0.75f - lift * 0.25f);
            out.local[size_t(u + 1)] = rx(lift * 1.25f);
            out.local[size_t(u + 2)] = rx(lift * 0.35f - std::max(0.0f, -swing) * 0.15f);
        } else {
            out.local[size_t(u)] = rx(swing * 0.7f - lift * 0.35f);
            out.local[size_t(u + 1)] = rx(lift * 0.85f);
            out.local[size_t(u + 2)] = rx(-lift * 0.7f + std::max(0.0f, swing) * 0.2f);
        }
    }

    // The body bobs and, at a gallop, flexes and rocks.
    const float tau = 2.0f * kPi;
    const float h = sk.height();
    if (gait == Gait::Gallop || gait == Gait::Bound) {
        out.rootOffset.y = std::sin(tau * m.phase) * 0.05f * h * moving;
        out.local[Pelvis] = rx(std::sin(tau * m.phase + 0.6f) * 0.09f * moving);
        out.local[Chest] = rx(std::sin(tau * m.phase + 2.2f) * 0.12f * moving);
    } else {
        out.rootOffset.y = -std::abs(std::sin(tau * m.phase * 2.0f)) * 0.015f * h * moving;
        out.local[Pelvis] = glm::angleAxis(std::sin(tau * m.phase) * 0.03f * moving, glm::vec3(0, 0, 1));
    }
    if (s.sprawl) { // the spine snakes from side to side with each step
        const float wave = std::sin(tau * m.phase) * 0.16f * moving;
        out.rootOffset.y = 0.0f;
        out.local[Pelvis] = glm::angleAxis(wave, Y);
        out.local[Chest] = glm::angleAxis(-wave * 1.6f, Y);
    }
    if (s.hopper) {
        // Sitting up on the tail when still; leaning flat out when bounding.
        const float sit = 0.6f * (1.0f - moving);
        out.local[Pelvis] = rx(-sit) * out.local[Pelvis];
        out.rootOffset += glm::vec3(0.0f, h * 0.12f * (1.0f - moving), -sk.length() * 0.15f * (1.0f - moving));
        for (int b : {HindUpperL, HindUpperR})
            out.local[size_t(b)] = rx(sit * 0.9f) * out.local[size_t(b)];
        out.local[Tail] = rx(sit * 0.6f);
    }
    // Lean into turns and bend the spine round them.
    const float bend = std::clamp(m.turn * 0.12f, -0.25f, 0.25f);
    out.local[Chest] = glm::angleAxis(bend, Y) * out.local[Chest];

    // Rearing up on the hind legs (a bear standing to look, or to swipe).
    if (m.rear > 0.0f) {
        const float r = smooth01(m.rear);
        out.local[Pelvis] = rx(-1.05f * r) * out.local[Pelvis];
        out.rootOffset += glm::vec3(0.0f, h * 0.2f * r, -sk.length() * 0.25f * r);
        for (int b : {HindUpperL, HindUpperR}) {
            out.local[size_t(b)] = rx(0.9f * r) * out.local[size_t(b)];
            out.local[size_t(b + 1)] = rx(0.25f * r) * out.local[size_t(b + 1)];
        }
        for (int b : {FrontUpperL, FrontUpperR}) {
            out.local[size_t(b)] = rx(-0.4f * r) * out.local[size_t(b)];
            out.local[size_t(b + 1)] = rx(0.9f * r) * out.local[size_t(b + 1)];
        }
    }

    // Bedded down (W3): the body sinks to the ground on folded legs. Deer and their kind
    // fold the forelegs under the chest and tuck the hind legs alongside; the head stays
    // up, chewing the cud and watching.
    if (m.rest > 0.0f && !s.sprawl && !s.hopper) {
        const float r = smooth01(m.rest);
        const float drop = std::max(0.0f, sk.joint(Pelvis).y - sk.radius(Chest) * 1.15f);
        out.rootOffset.y -= drop * r;
        for (int b : {FrontUpperL, FrontUpperR}) {
            out.local[size_t(b)] = glm::slerp(out.local[size_t(b)], rx(-0.55f), r);
            out.local[size_t(b + 1)] = glm::slerp(out.local[size_t(b + 1)], rx(2.55f), r);
            out.local[size_t(b + 2)] = glm::slerp(out.local[size_t(b + 2)], rx(0.6f), r);
        }
        for (int b : {HindUpperL, HindUpperR}) {
            const float side = b == HindUpperL ? 1.0f : -1.0f;
            out.local[size_t(b)] = glm::slerp(out.local[size_t(b)],
                                             rx(-1.05f) * glm::angleAxis(0.25f * side, glm::vec3(0, 0, 1)), r);
            out.local[size_t(b + 1)] = glm::slerp(out.local[size_t(b + 1)], rx(2.3f), r);
            out.local[size_t(b + 2)] = glm::slerp(out.local[size_t(b + 2)], rx(-1.7f), r);
        }
        out.local[Pelvis] = glm::slerp(out.local[Pelvis], glm::angleAxis(0.06f, glm::vec3(0, 0, 1)), r);
    }

    // Neck and head: grazing, alert, looking round, bobbing with the walk.
    float neck = 0.0f, head = 0.0f;
    // Tall necks browse rather than reach the grass; lizards barely dip their heads.
    float reach = std::clamp(1.1f - (s.neckLength * sk.size() - 0.8f) * 0.5f, 0.35f, 1.0f);
    if (s.sprawl || s.shell)
        reach = 0.15f;
    if (s.hopper)
        neck += 0.45f * (1.0f - moving);
    neck += m.graze * (1.0f + 0.25f * (1.0f - s.neckAngle)) * reach;
    head += m.graze * 0.55f;
    neck -= m.alert * 0.32f;
    head -= m.alert * 0.12f;
    if (gait == Gait::Gallop)
        neck += 0.35f * moving;
    neck += std::sin(tau * m.phase * 2.0f) * 0.05f * moving;
    // A little idle life: chewing, a glance, an ear twitch shows as a head turn.
    const float idle = (1.0f - moving) * (1.0f - m.alert);
    const float glance = std::sin(m.time * 0.37f) * std::sin(m.time * 0.23f + 1.0f) * 0.45f * idle;
    neck += m.lunge * -0.25f;
    head += m.lunge * -0.45f + std::sin(m.time * 7.0f) * 0.02f * m.graze;
    // Lying down, the neck rises a little and the jaw works.
    neck -= 0.2f * m.rest;
    head += 0.1f * m.rest + std::sin(m.time * 5.5f) * 0.015f * m.rest;
    float yaw = std::clamp(m.headYaw + glance, -1.4f, 1.4f);
    // Sparring (W4): head low and tucked so the antlers or horns meet the rival's, twisting and
    // heaving as they shove, the front end braced low.
    if (m.spar > 0.0f) {
        neck += m.spar * (0.62f * reach + 0.07f * std::sin(m.time * 3.1f));
        head += m.spar * 0.42f;
        yaw += m.spar * 0.3f * std::sin(m.time * 1.7f) * std::sin(m.time * 0.9f + 0.5f);
        out.local[Chest] = rx(0.08f * m.spar) * out.local[Chest];
    }
    // A shake: of the head at the flies, or when wet the whole coat, front to back.
    if (m.shake > 0.0f) {
        const float w = std::sin(m.time * 24.0f) * m.shake;
        yaw += w * 0.35f;
        const glm::vec3 Z(0, 0, 1);
        if (m.wet > 0.3f) {
            out.local[Chest] = glm::angleAxis(w * 0.22f, Z) * out.local[Chest];
            out.local[Pelvis] = glm::angleAxis(-std::sin(m.time * 24.0f - 1.2f) * m.shake * 0.16f, Z) * out.local[Pelvis];
        }
        head += std::abs(w) * 0.05f;
    }
    out.local[Neck] = glm::angleAxis(yaw * 0.6f, Y) * rx(neck);
    out.local[Head] = glm::angleAxis(yaw * 0.4f, Y) * rx(head);

    // Tail: a lazy swish, up in alarm (the whitetail's flag), streaming behind at a run.
    float swish = std::sin(m.time * 2.3f) * 0.25f * (1.0f - m.tailUp);
    float lift = m.tailUp * 1.45f;
    if (s.tail == TailKind::Bushy || s.tail == TailKind::Long)
        lift = std::max(lift, 0.55f * moving * (gait == Gait::Gallop || gait == Gait::Bound ? 1.0f : 0.4f));
    if (s.tail == TailKind::Thick) { // heavy: drags and sways with the walk
        lift = std::min(lift, 0.2f);
        swish = s.sprawl ? std::sin(tau * m.phase - 1.2f) * 0.3f * moving + std::sin(m.time * 0.7f) * 0.08f : swish * 0.3f;
    }
    if (s.tail == TailKind::Long)
        swish = std::sin(m.time * 1.3f) * 0.35f;
    if (s.hopper) {
        out.local[Tail] = glm::angleAxis(swish * 0.2f, Y) * out.local[Tail];
        return;
    }
    out.local[Tail] = glm::angleAxis(swish, Y) * rx(lift);
}

void deathPose(const AnimalSkeleton& sk, float side, AnimalPose& out)
{
    out = AnimalPose{};
    const float sgn = side >= 0.0f ? 1.0f : -1.0f;
    if (sk.info().sprawl) { // a lizard just goes flat, legs splayed
        out.rootOffset = glm::vec3(0.0f, -(sk.joint(Chest).y - sk.radius(Chest) * 0.9f), 0.0f);
        out.local[Neck] = glm::angleAxis(sgn * 0.3f, glm::vec3(0, 1, 0));
        out.local[Tail] = glm::angleAxis(-sgn * 0.4f, glm::vec3(0, 1, 0));
        return;
    }
    // Lying on its side: the body rolled 90 degrees, legs out stiff, neck stretched.
    out.local[Pelvis] = glm::angleAxis(sgn * 1.5f, glm::vec3(0, 0, 1));
    out.rootOffset = glm::vec3(0.0f, -sk.height() * 0.55f + sk.radius(Chest) * 0.9f, 0.0f);
    out.local[Neck] = glm::angleAxis(-0.4f, glm::vec3(1, 0, 0)) * glm::angleAxis(sgn * 0.3f, glm::vec3(0, 0, 1));
    out.local[Head] = glm::angleAxis(0.2f, glm::vec3(1, 0, 0));
    for (int b : {FrontUpperL, FrontUpperR})
        out.local[size_t(b)] = glm::angleAxis(-0.5f, glm::vec3(1, 0, 0));
    for (int b : {HindUpperL, HindUpperR})
        out.local[size_t(b)] = glm::angleAxis(0.6f, glm::vec3(1, 0, 0));
}

void poseToWorld(const AnimalSkeleton& sk, const AnimalPose& pose, const glm::vec3& feet, const glm::quat& facing,
                 AnimalBones& out)
{
    for (int b = 0; b < AnimalBoneCount; ++b) {
        BoneTransform& t = out[size_t(b)];
        const int p = kParent[b];
        if (p < 0) {
            t.position = feet + facing * (sk.joint(b) + pose.rootOffset);
            t.rotation = facing * pose.local[size_t(b)];
        } else {
            const BoneTransform& pt = out[size_t(p)];
            t.position = pt.position + pt.rotation * (sk.joint(b) - sk.joint(p));
            t.rotation = glm::normalize(pt.rotation * pose.local[size_t(b)]);
        }
    }
}

void animalSkinMatrices(const AnimalSkeleton& /*skeleton*/, const AnimalBones& bones, const glm::vec3& anchor,
                        std::vector<glm::mat4>& out)
{
    out.resize(AnimalBoneCount);
    for (int b = 0; b < AnimalBoneCount; ++b) {
        const BoneTransform& t = bones[size_t(b)];
        glm::mat4 m = glm::mat4_cast(t.rotation);
        m[3] = glm::vec4(t.position - anchor, 1.0f);
        out[size_t(b)] = m;
    }
}

namespace {

// Bend a two-bone chain (root -> mid -> end) so the end reaches `target`, keeping the
// joint bending the way it already does. Rotates bones[a] and bones[a + 1]; moves
// bones[a + 1] and bones[a + 2] (whose own rotation is kept, so a hoof stays as it was).
void twoBoneReach(AnimalBones& bones, int a, glm::vec3 target)
{
    BoneTransform &b0 = bones[size_t(a)], &b1 = bones[size_t(a + 1)], &b2 = bones[size_t(a + 2)];
    const glm::vec3 R = b0.position, M = b1.position, A = b2.position;
    const float l1 = glm::length(M - R), l2 = glm::length(A - M);
    if (l1 < 1e-4f || l2 < 1e-4f)
        return;
    glm::vec3 toT = target - R;
    float d = glm::length(toT);
    const float dmax = (l1 + l2) * 0.995f, dmin = std::abs(l1 - l2) + 1e-3f;
    if (d < 1e-4f)
        return;
    const glm::vec3 dir = toT / d;
    d = std::clamp(d, dmin, dmax);
    // The bend: the mid joint's current offset from the root-end line.
    const glm::vec3 oldDir = glm::normalize(A - R);
    glm::vec3 pole = (M - R) - oldDir * glm::dot(M - R, oldDir);
    pole -= dir * glm::dot(pole, dir);
    if (glm::length(pole) < 1e-5f)
        return;
    pole = glm::normalize(pole);
    const float x = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    const float y = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
    const glm::vec3 M2 = R + dir * x + pole * y;
    const glm::vec3 A2 = R + dir * d;
    auto turn = [](const glm::vec3& from, const glm::vec3& to) {
        const glm::vec3 f = glm::normalize(from), t = glm::normalize(to);
        const float c = glm::dot(f, t);
        if (c > 0.99999f)
            return glm::quat(1, 0, 0, 0);
        glm::vec3 ax = glm::cross(f, t);
        if (glm::length(ax) < 1e-6f)
            return glm::quat(1, 0, 0, 0);
        return glm::angleAxis(std::acos(std::clamp(c, -1.0f, 1.0f)), glm::normalize(ax));
    };
    const glm::quat q0 = turn(M - R, M2 - R);
    b0.rotation = glm::normalize(q0 * b0.rotation);
    const glm::vec3 lowerNow = q0 * (A - M);
    const glm::quat q1 = turn(lowerNow, A2 - M2);
    b1.rotation = glm::normalize(q1 * q0 * b1.rotation);
    b1.position = M2;
    b2.position = A2;
}

} // namespace

float plantFeet(const AnimalSkeleton& sk, const glm::vec3& feet, const glm::quat& facing,
                const std::function<float(float, float)>& ground, AnimalBones& bones)
{
    const SpeciesInfo& s = sk.info();
    if (s.sprawl || s.hopper)
        return 0.0f; // lizards and kangaroos keep their own stance
    // The plane the body was posed on: through `feet`, tilted with the body.
    const glm::vec3 n = facing * glm::vec3(0, 1, 0);
    if (n.y < 0.3f)
        return 0.0f;
    auto planeY = [&](float x, float z) { return feet.y - (n.x * (x - feet.x) + n.z * (z - feet.z)) / n.y; };
    const int uppers[4] = {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR};
    float lower = 0.0f;
    glm::vec3 targets[4];
    float legLen[4];
    for (int i = 0; i < 4; ++i) {
        const int u = uppers[i];
        const BoneTransform& foot = bones[size_t(u + 2)];
        const glm::vec3 toe = foot.position + foot.rotation * (sk.end(u + 2) - sk.joint(u + 2));
        legLen[i] = glm::length(sk.joint(u + 1) - sk.joint(u)) + glm::length(sk.joint(u + 2) - sk.joint(u + 1));
        float dy = ground(toe.x, toe.z) - planeY(toe.x, toe.z);
        dy = std::clamp(dy, -legLen[i] * 0.35f, legLen[i] * 0.45f);
        targets[i] = foot.position + glm::vec3(0.0f, dy, 0.0f);
        // A foot that has to reach further down than the leg allows lowers the body.
        const float reach = glm::length(targets[i] - bones[size_t(u)].position);
        lower = std::max(lower, reach - legLen[i] * 0.99f);
    }
    lower = std::min(lower, sk.height() * 0.15f);
    if (lower > 0.0f)
        for (BoneTransform& b : bones)
            b.position.y -= lower;
    for (int i = 0; i < 4; ++i) {
        const int u = uppers[i];
        twoBoneReach(bones, u, targets[i]);
    }
    return lower;
}

int raycastAnimal(const AnimalSkeleton& sk, const AnimalBones& bones, const glm::vec3& from, const glm::vec3& dir,
                  float maxDistance, float& distance, glm::vec3& normal)
{
    int best = -1;
    distance = maxDistance;
    for (int b = 0; b < AnimalBoneCount; ++b) {
        const BoneTransform& t = bones[size_t(b)];
        const glm::vec3 a = t.position;
        const glm::vec3 e = t.position + t.rotation * (sk.end(b) - sk.joint(b));
        const float r = sk.radius(b);
        // Ray against a capsule: march the closest approach, good enough for bullets.
        const glm::vec3 ab = e - a;
        const float abLen2 = std::max(glm::dot(ab, ab), 1e-8f);
        // Closest points between the ray and the segment.
        const glm::vec3 w0 = from - a;
        const float bdot = glm::dot(dir, ab), d = glm::dot(dir, w0), e2 = glm::dot(ab, w0);
        const float denom = abLen2 - bdot * bdot;
        float sRay = denom > 1e-8f ? (bdot * e2 - abLen2 * d) / denom : -d;
        sRay = std::clamp(sRay, 0.0f, distance);
        float tSeg = std::clamp((glm::dot(from + dir * sRay - a, ab)) / abLen2, 0.0f, 1.0f);
        const glm::vec3 c = a + ab * tSeg;
        // Sphere at the closest segment point.
        const glm::vec3 oc = from - c;
        const float bb = glm::dot(oc, dir), cc = glm::dot(oc, oc) - r * r;
        const float disc = bb * bb - cc;
        if (disc < 0.0f)
            continue;
        const float hit = -bb - std::sqrt(disc);
        if (hit < 0.0f || hit >= distance)
            continue;
        distance = hit;
        normal = glm::normalize(from + dir * hit - c);
        best = b;
    }
    return best;
}

glm::vec3 vitalsPoint(const AnimalSkeleton& sk, const AnimalBones& bones)
{
    const BoneTransform& c = bones[Chest];
    const glm::vec3 local = glm::mix(sk.joint(Chest), sk.end(Chest), 0.55f) + glm::vec3(0.0f, -sk.radius(Chest) * 0.35f, 0.0f);
    return c.position + c.rotation * (local - sk.joint(Chest));
}


// ---------------------------------------------------------------------------
// The body mesh

namespace {

enum class Part { Body, Neck, Head, Muzzle, Ear, Eye, Nose, Tail, Leg, Hoof, Antler, Tusk, Trunk, Mane, Shell, Quill };

struct PartRange {
    size_t first, last;
    Part part;
    std::vector<int> bones; // candidate bones for its skin weights
};

float lum(const glm::vec3& c) { return c.r * 0.3f + c.g * 0.59f + c.b * 0.11f; }

float fract(float x) { return x - std::floor(x); }

uint32_t cellHash(int x, int y, int z, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u ^ seed * 2654435761u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

// Cell noise: distance to the nearest and second-nearest jittered point, and the nearest point's hash.
void cells(const glm::vec3& p, float size, uint32_t seed, float& d1, float& d2, uint32_t& id)
{
    const glm::vec3 q = p / size;
    const glm::ivec3 c(int(std::floor(q.x)), int(std::floor(q.y)), int(std::floor(q.z)));
    d1 = d2 = 1e9f;
    id = 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const glm::ivec3 n = c + glm::ivec3(dx, dy, dz);
                const uint32_t h = cellHash(n.x, n.y, n.z, seed);
                const glm::vec3 jitter(float(h & 255u) / 255.0f, float((h >> 8) & 255u) / 255.0f, float((h >> 16) & 255u) / 255.0f);
                const float d = glm::length(glm::vec3(n) + jitter * 0.8f + 0.1f - q);
                if (d < d1) {
                    d2 = d1;
                    d1 = d;
                    id = h;
                } else if (d < d2) {
                    d2 = d;
                }
            }
}

class BodyBuilder {
public:
    BodyBuilder(const AnimalSkeleton& sk, bool detailed) : m_sk(sk), m_s(sk.info()), m_detailed(detailed) {}

    redline::SkinnedMeshData build()
    {
        parts();
        if (m_detailed)
            applyPack();
        return finish();
    }

    // The parts as built in code, for the Blender pipeline (tools/wildlife/build_animal.py):
    // the skeleton, each part's range and bones, the vertices and triangles.
    std::string guide()
    {
        parts();
        const auto& d = m_mb.data();
        std::ostringstream o;
        o << "RLAG 1\nsize " << m_sk.size() << "\nbones " << int(AnimalBoneCount) << "\n";
        for (int b = 0; b < AnimalBoneCount; ++b) {
            const glm::vec3 j = m_sk.joint(b), e = m_sk.end(b);
            o << b << ' ' << animalBoneParent(b) << ' ' << j.x << ' ' << j.y << ' ' << j.z << ' ' << e.x << ' ' << e.y << ' '
              << e.z << ' ' << m_sk.radius(b) << "\n";
        }
        o << "parts " << m_parts.size() << "\n";
        for (const PartRange& r : m_parts) {
            o << int(r.part) << ' ' << r.first << ' ' << r.last << ' ' << r.bones.size();
            for (int b : r.bones)
                o << ' ' << b;
            o << "\n";
        }
        o << "verts " << d.vertices.size() << "\n";
        for (const auto& v : d.vertices)
            o << v.position.x << ' ' << v.position.y << ' ' << v.position.z << "\n";
        o << "tris " << d.indices.size() / 3 << "\n";
        for (size_t i = 0; i + 2 < d.indices.size(); i += 3)
            o << d.indices[i] << ' ' << d.indices[i + 1] << ' ' << d.indices[i + 2] << "\n";
        return o.str();
    }

private:
    void parts()
    {
        torso();
        neckAndHead();
        tail();
        for (int u : {FrontUpperL, FrontUpperR})
            leg(u, true);
        for (int u : {HindUpperL, HindUpperR})
            leg(u, false);
        const bool male = m_sk.look().male;
        const bool cast = (m_s.horns == Horns::Antlers || m_s.horns == Horns::Palmate) && m_sk.look().antlerGrowth < 0.04f;
        if (m_s.horns != Horns::None && (male || m_s.hornsOnFemales) && m_sk.look().young < 0.25f && !cast)
            for (float side : {1.0f, -1.0f})
                horn(side, male);
        if (m_s.tusks != Tusks::None && (m_s.tusks != Tusks::Elephant || male || m_detailed))
            for (float side : {1.0f, -1.0f})
                tusk(side, male);
        if (m_s.trunk)
            trunk();
        if (m_s.shell)
            shell();
        if (m_s.quills && m_detailed)
            quills();
        if (m_s.spines && m_detailed)
            spines();
    }

    // A sculpted body from Blender (wildlife W2): the soft parts (body, neck, head, legs,
    // mane) are swapped for the pack's one seamless skin, split by part so each keeps
    // its hair grid, colours and bones. Eyes, nose, ears, tail, hooves, antlers stay.
    void applyPack()
    {
        const AnimalPack* pack = animalPack(m_sk.look().species, m_sk.look().male);
        if (!pack || pack->groups.empty())
            return;
        auto& d = m_mb.data();
        auto replaced = [](Part p) {
            return p == Part::Body || p == Part::Neck || p == Part::Head || p == Part::Muzzle || p == Part::Leg ||
                   p == Part::Mane;
        };
        std::vector<int> keepOf(d.vertices.size(), -1);
        std::vector<redline::Vertex> verts;
        std::vector<PartRange> parts;
        for (const PartRange& r : m_parts) {
            if (replaced(r.part))
                continue;
            PartRange n{verts.size(), 0, r.part, r.bones};
            for (size_t i = r.first; i < r.last && i < d.vertices.size(); ++i) {
                keepOf[i] = int(verts.size());
                verts.push_back(d.vertices[i]);
            }
            n.last = verts.size();
            parts.push_back(std::move(n));
        }
        std::vector<uint32_t> idx;
        for (size_t i = 0; i + 2 < d.indices.size(); i += 3) {
            const int a = keepOf[d.indices[i]], b = keepOf[d.indices[i + 1]], c = keepOf[d.indices[i + 2]];
            if (a >= 0 && b >= 0 && c >= 0)
                idx.insert(idx.end(), {uint32_t(a), uint32_t(b), uint32_t(c)});
        }
        // The pack is modelled at size 1: grow it to this animal.
        const float k = m_sk.size() / std::max(pack->size, 0.01f);
        m_packFirst = verts.size();
        for (const AnimalPack::Group& g : pack->groups) {
            const uint32_t base = uint32_t(verts.size());
            PartRange n{verts.size(), 0, Part(g.part), g.bones};
            for (size_t i = 0; i < g.positions.size(); ++i) {
                redline::Vertex v{};
                v.position = g.positions[i] * k;
                v.normal = g.normals[i];
                v.color = glm::vec3(0.5f);
                v.material = float(Material::Plain);
                v.layer = -1.0f;
                verts.push_back(v);
            }
            n.last = verts.size();
            for (uint32_t t : g.indices)
                idx.push_back(base + t);
            parts.push_back(std::move(n));
        }
        m_packWeld = &pack->weld;
        d.vertices = std::move(verts);
        d.indices = std::move(idx);
        d.bounds = {};
        for (const auto& v : d.vertices)
            d.bounds.include(v.position);
        m_parts = std::move(parts);
    }

    // The pack's skin is one surface cut into parts: copies of a vertex on a part's edge
    // get the same weights, spread a little across the cut so no crease opens when it moves.
    void smoothPackWeights(redline::SkinnedMeshData& out) const
    {
        if (!m_packWeld || m_packWeld->empty())
            return;
        const size_t n = m_packWeld->size();
        int welded = 0;
        for (int w : *m_packWeld)
            welded = std::max(welded, w + 1);
        using Dense = std::array<float, AnimalBoneCount>;
        std::vector<Dense> w(size_t(welded), Dense{});
        std::vector<float> count(size_t(welded), 0.0f);
        for (size_t i = 0; i < n; ++i) {
            const auto& sw = out.weights[m_packFirst + i];
            const int id = (*m_packWeld)[i];
            for (int c = 0; c < 4; ++c)
                w[size_t(id)][sw.bone[size_t(c)]] += sw.weight[size_t(c)];
            count[size_t(id)] += 1.0f;
        }
        for (int id = 0; id < welded; ++id)
            if (count[size_t(id)] > 0.0f)
                for (float& x : w[size_t(id)])
                    x /= count[size_t(id)];
        // Neighbours through the triangles (welded ids).
        std::vector<std::vector<int>> nb(static_cast<size_t>(welded));
        const auto& idx = out.bindPose.indices;
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            if (idx[t] < m_packFirst || idx[t + 1] < m_packFirst || idx[t + 2] < m_packFirst)
                continue;
            const size_t a = idx[t] - m_packFirst, b = idx[t + 1] - m_packFirst, c = idx[t + 2] - m_packFirst;
            if (a >= n || b >= n || c >= n)
                continue;
            const int ids[3] = {(*m_packWeld)[a], (*m_packWeld)[b], (*m_packWeld)[c]};
            for (int x = 0; x < 3; ++x)
                for (int y = 0; y < 3; ++y)
                    if (x != y)
                        nb[size_t(ids[x])].push_back(ids[y]);
        }
        for (auto& l : nb) {
            std::sort(l.begin(), l.end());
            l.erase(std::unique(l.begin(), l.end()), l.end());
        }
        std::vector<Dense> next(w.size());
        for (int it = 0; it < 4; ++it) {
            for (size_t id = 0; id < w.size(); ++id) {
                Dense acc = w[id];
                for (float& x : acc)
                    x *= 2.0f;
                float total = 2.0f;
                for (int o : nb[id]) {
                    for (int b = 0; b < AnimalBoneCount; ++b)
                        acc[size_t(b)] += w[size_t(o)][size_t(b)];
                    total += 1.0f;
                }
                for (float& x : acc)
                    x /= total;
                next[id] = acc;
            }
            std::swap(w, next);
        }
        for (size_t i = 0; i < n; ++i) {
            const Dense& d = w[size_t((*m_packWeld)[i])];
            std::array<std::pair<float, int>, AnimalBoneCount> c{};
            for (int b = 0; b < AnimalBoneCount; ++b)
                c[size_t(b)] = {d[size_t(b)], b};
            std::partial_sort(c.begin(), c.begin() + 4, c.end(), [](auto& x, auto& y) { return x.first > y.first; });
            redline::SkinWeights sw;
            float total = 0.0f;
            for (int k = 0; k < 4; ++k)
                total += c[size_t(k)].first;
            for (int k = 0; k < 4; ++k) {
                sw.bone[size_t(k)] = uint8_t(c[size_t(k)].second);
                sw.weight[size_t(k)] = total > 0.0f ? c[size_t(k)].first / total : (k == 0 ? 1.0f : 0.0f);
            }
            out.weights[m_packFirst + i] = sw;
        }
    }

    int seg(int detailed, int light) const { return m_detailed ? detailed : light; }

    void begin() { m_start = m_mb.vertexCount(); }
    void end(Part part, std::vector<int> bones) { m_parts.push_back({m_start, m_mb.vertexCount(), part, std::move(bones)}); }

    // Smooth a loft by putting `per` rings between each pair (detailed bodies only), so
    // stripes and spots have the vertices to show on.
    std::vector<LoftRing> refine(const std::vector<LoftRing>& rings, int per) const
    {
        if (!m_detailed || per <= 1 || rings.size() < 2)
            return rings;
        std::vector<LoftRing> out;
        auto at = [&](int i) { return rings[size_t(std::clamp(i, 0, int(rings.size()) - 1))]; };
        for (size_t i = 0; i + 1 < rings.size(); ++i) {
            const LoftRing p0 = at(int(i) - 1), p1 = at(int(i)), p2 = at(int(i) + 1), p3 = at(int(i) + 2);
            for (int k = 0; k < per; ++k) {
                const float t = float(k) / float(per);
                // Catmull-Rom for the centre line, smoothstep for the radii (never overshooting to nothing).
                const float t2 = t * t, t3 = t2 * t;
                const glm::vec3 c = 0.5f * ((2.0f * p1.center) + (-p0.center + p2.center) * t +
                                            (2.0f * p0.center - 5.0f * p1.center + 4.0f * p2.center - p3.center) * t2 +
                                            (-p0.center + 3.0f * p1.center - 3.0f * p2.center + p3.center) * t3);
                // Radii follow the same smooth curve (a smoothstep between each pair of rings
                // left a step at every original ring: terraces down a neck), kept from
                // overshooting past their neighbours so nothing pinches to nothing.
                auto curve = [&](float r0, float r1, float r2, float r3) {
                    const float v = 0.5f * ((2.0f * r1) + (-r0 + r2) * t + (2.0f * r0 - 5.0f * r1 + 4.0f * r2 - r3) * t2 +
                                            (-r0 + 3.0f * r1 - 3.0f * r2 + r3) * t3);
                    return std::clamp(v, std::min(r1, r2) * 0.97f, std::max(r1, r2) * 1.03f);
                };
                out.push_back({c, curve(p0.ra, p1.ra, p2.ra, p3.ra), curve(p0.rb, p1.rb, p2.rb, p3.rb), glm::mix(p1.color, p2.color, t)});
            }
        }
        out.push_back(rings.back());
        return out;
    }

    // A curved tube through points (horns, tusks, a trunk): each stretch lofted in its own frame.
    void tube(const std::vector<glm::vec3>& pts, const std::vector<float>& radii, const glm::vec3& colour, int sides)
    {
        if (pts.size() < 2)
            return;
        glm::vec3 a, b;
        sidesOf(glm::normalize(pts[1] - pts[0]), a, b);
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const glm::vec3 dir = glm::normalize(pts[i + 1] - pts[i]);
            // Carry the frame along (parallel transport) so the stretches line up.
            a = glm::normalize(a - dir * glm::dot(a, dir));
            if (!std::isfinite(a.x) || glm::length(a) < 0.5f)
                sidesOf(dir, a, b);
            b = glm::normalize(glm::cross(dir, a));
            const bool last = i + 2 == pts.size();
            m_mb.loft({{pts[i], radii[i], radii[i], colour}, {pts[i + 1], radii[i + 1], radii[i + 1], colour}}, a, b, sides,
                      Material::Plain, i == 0, last);
        }
    }

    // The torso's outline: where its surface is at a fraction along it (-0.62 rump .. 0.58 chest) and an angle round it.
    struct Ring {
        float z, top, hd, hw;
    };
    std::vector<Ring> m_torso;
    glm::vec3 torsoSurface(float z, float angle) const
    {
        // angle 0 = straight up, +pi/2 = the left side.
        const Ring* lo = &m_torso.front();
        const Ring* hi = &m_torso.back();
        for (size_t i = 0; i + 1 < m_torso.size(); ++i)
            if (z >= m_torso[i].z && z <= m_torso[i + 1].z) {
                lo = &m_torso[i];
                hi = &m_torso[i + 1];
                break;
            }
        const float t = hi->z > lo->z ? std::clamp((z - lo->z) / (hi->z - lo->z), 0.0f, 1.0f) : 0.0f;
        const float top = glm::mix(lo->top, hi->top, t), hd = glm::mix(lo->hd, hi->hd, t), hw = glm::mix(lo->hw, hi->hw, t);
        const float cy = top - hd;
        return {std::sin(angle) * hw, cy + std::cos(angle) * hd, z};
    }

    void torso()
    {
        const float k = m_sk.size();
        const float L = m_sk.length(), w = m_s.bodyWidth * k, d = m_s.bodyDepth * k, h = m_sk.height();
        const float rump = m_sk.joint(Pelvis).y + d * 0.42f;
        // Profile along the body: z (fraction of L from the rump), half width, half depth, top line.
        struct P { float z, w, d, top; };
        std::vector<P> prof = {
            {-0.62f, 0.12f, 0.16f, 0.94f}, {-0.58f, 0.52f, 0.62f, 0.985f}, {-0.50f, 0.82f, 0.86f, 1.0f},
            {-0.38f, 0.96f, 0.95f, 1.0f},  {-0.22f, 0.92f, 0.86f, 0.995f}, {-0.05f, 0.9f, 0.86f, 0.99f},
            {0.12f, 0.98f, 0.96f, 1.0f},   {0.28f, 1.0f, 1.0f, 1.0f},      {0.42f, 0.92f, 0.98f, 1.0f},
            {0.52f, 0.72f, 0.82f, 0.98f},  {0.58f, 0.34f, 0.5f, 0.9f},
        };
        if (m_s.tail == TailKind::Thick) { // the rump runs on into a thick tail
            prof[0] = {-0.64f, 0.5f, 0.55f, 0.94f};
            prof[1] = {-0.58f, 0.7f, 0.75f, 0.97f};
        }
        if (m_s.sprawl) // lizards are flat
            for (P& p : prof)
                p.d *= 0.9f;
        std::vector<LoftRing> rings;
        m_torso.clear();
        for (const P& p : prof) {
            const float z = p.z * L;
            // The back line runs from the rump to the withers.
            const float t = std::clamp((p.z + 0.6f) / 1.2f, 0.0f, 1.0f);
            float top = glm::mix(rump, h, t) * p.top;
            float hd = d * 0.5f * p.d;
            float hw = w * 0.5f * p.w;
            // A deer's belly tucks up at the flank; a bear's hangs.
            if (p.z > -0.3f && p.z < 0.1f)
                hd *= glm::mix(0.9f, 1.0f, m_s.stocky);
            if (m_s.hump && p.z > 0.2f && p.z < 0.5f) {
                top += d * 0.12f;
                hd += d * 0.06f;
            }
            if (m_s.mane == Mane::Shaggy && p.z > -0.05f) { // a bison's great shaggy front
                const float f = smooth01((p.z + 0.05f) / 0.3f);
                top += d * 0.16f * f;
                hd += d * 0.12f * f;
                hw *= 1.0f + 0.12f * f;
            }
            if (m_s.humps > 0) { // a camel's hump
                const float c = std::exp(-std::pow((p.z - 0.02f) / 0.22f, 2.0f));
                top += d * 0.55f * c;
                hd += d * 0.27f * c;
            }
            rings.push_back({{0.0f, top - hd, z}, hw, hd, glm::vec3(1.0f)});
            m_torso.push_back({z, top, hd, hw});
        }
        begin();
        m_mb.loft(refine(rings, 3), {1, 0, 0}, {0, 1, 0}, seg(24, 10), Material::Plain);
        end(Part::Body, {Pelvis, Chest, Neck, HindUpperL, HindUpperR, FrontUpperL, FrontUpperR, Tail});
    }

    void neckAndHead()
    {
        const float k = m_sk.size();
        const float d = m_s.bodyDepth * k, w = m_s.bodyWidth * k;
        const glm::vec3 n0 = m_sk.joint(Neck), n1 = m_sk.joint(Head);
        const glm::vec3 nd = glm::normalize(n1 - n0);
        glm::vec3 a, b;
        sideAndUp(nd, a, b);
        const float headR = m_sk.radius(Head);
        const float nl = glm::length(n1 - n0);
        const bool male = m_sk.look().male;
        // The neck: thick where it joins the shoulders, narrowing to the head.
        std::vector<LoftRing> neck = {
            {n0 - nd * (d * 0.3f), w * 0.36f, d * 0.4f, glm::vec3(1)},
            {n0 + nd * (nl * 0.15f), w * 0.3f, d * 0.34f, glm::vec3(1)},
            {n0 + nd * (nl * 0.55f), w * 0.22f, d * 0.26f, glm::vec3(1)},
            {n1 + nd * (headR * 0.2f), headR * 0.85f, headR * 1.0f, glm::vec3(1)},
        };
        if (nl > d * 1.4f) // a long neck (giraffe, camel, llama) stays slim all the way
            for (size_t i = 1; i < 3; ++i) {
                neck[i].ra = std::min(neck[i].ra, headR * 1.15f);
                neck[i].rb = std::min(neck[i].rb, headR * 1.35f);
            }
        if (m_s.stocky > 0.5f || m_s.tusks == Tusks::Boar) // bears and boar: hardly any neck to speak of
            for (LoftRing& r : neck) {
                r.ra *= 1.25f;
                r.rb *= 1.2f;
            }
        if (m_sk.look().species == SpeciesId::Elk || m_s.mane == Mane::Shaggy) // a shaggy mane
            for (size_t i = 1; i < 3; ++i)
                neck[i].rb *= m_s.mane == Mane::Shaggy ? 1.4f : 1.18f;
        begin();
        m_mb.loft(refine(neck, 3), a, b, seg(16, 8), Material::Plain, false, false);
        end(Part::Neck, {Chest, Neck, Head});

        // Manes.
        if (m_s.mane == Mane::Ridge) { // an upright crest along the top of the neck
            std::vector<LoftRing> crest;
            const int n = 6;
            for (int i = 0; i <= n; ++i) {
                const float t = float(i) / float(n);
                const glm::vec3 c = glm::mix(n0 - nd * (d * 0.1f), n1 + nd * (headR * 0.1f), t);
                const float rr = glm::mix(neck[1].rb, headR, t);
                const float tall = (m_sk.look().species == SpeciesId::WildHorse ? 0.32f : 0.22f) * rr * (1.0f - 0.4f * t);
                crest.push_back({c + b * (rr * 0.85f + tall * 0.5f), rr * 0.12f, tall, glm::vec3(1)});
            }
            begin();
            m_mb.loft(refine(crest, 2), a, b, seg(8, 4), Material::Plain);
            end(Part::Mane, {Chest, Neck, Head});
        } else if (m_s.mane == Mane::Lion && (male || !m_s.maneMalesOnly)) { // a great ruff round the head and neck
            std::vector<LoftRing> ruff = {
                {n0 - nd * (d * 0.25f), w * 0.4f, d * 0.45f, glm::vec3(1)},
                {n0 + nd * (nl * 0.3f), w * 0.55f, d * 0.6f, glm::vec3(1)},
                {n1 - nd * (headR * 0.2f), headR * 2.0f, headR * 2.2f, glm::vec3(1)},
                {n1 + nd * (headR * 0.5f), headR * 1.7f, headR * 1.9f, glm::vec3(1)},
                {n1 + nd * (headR * 0.75f), headR * 0.9f, headR * 1.1f, glm::vec3(1)},
            };
            begin();
            m_mb.loft(refine(ruff, 2), a, b, seg(16, 8), Material::Plain);
            end(Part::Mane, {Chest, Neck, Head});
        }

        // The head: skull to the tip of the nose.
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        sideAndUp(hd, a, b);
        const float hl = glm::length(h1 - h0);
        float muzzleW = 0.45f, muzzleH = 0.5f;
        if (m_s.canid) { muzzleW = 0.32f; muzzleH = 0.34f; }
        if (m_s.stocky > 0.5f) { muzzleW = 0.42f; muzzleH = 0.42f; }
        if (m_s.tusks == Tusks::Boar) { muzzleW = 0.42f; muzzleH = 0.48f; }
        if (m_s.feline) { muzzleW = 0.62f; muzzleH = 0.55f; }
        if (m_s.muzzleWidth > 0.0f) { muzzleW = m_s.muzzleWidth; muzzleH = m_s.muzzleHeight; }
        float skullW = headR * (m_s.stocky > 0.5f ? 1.25f : 1.0f), skullH = headR * 1.05f;
        if (m_s.sprawl) { // a flat reptile skull
            skullW *= 1.1f;
            skullH *= 0.62f;
        }
        if (m_s.feline)
            skullW *= 1.1f;
        std::vector<LoftRing> head = {
            {h0 - hd * (headR * 0.55f), skullW * 0.55f, skullH * 0.6f, glm::vec3(1)},
            {h0 - hd * (headR * 0.1f), skullW * 0.98f, skullH * 1.0f, glm::vec3(1)},
            {h0 + hd * (hl * 0.3f), skullW * 0.9f, skullH * 0.88f, glm::vec3(1)},
            {h0 + hd * (hl * 0.62f) - b * (headR * 0.08f), skullW * muzzleW * 1.3f, skullH * muzzleH * 1.25f, glm::vec3(1)},
            {h0 + hd * (hl * 0.9f) - b * (headR * 0.12f), skullW * muzzleW, skullH * muzzleH, glm::vec3(1)},
            {h0 + hd * (hl * 1.0f) - b * (headR * 0.14f), skullW * muzzleW * 0.55f, skullH * muzzleH * 0.55f, glm::vec3(1)},
        };
        if (m_s.sprawl) // a long snout, as wide at the tip as the middle
            head[5] = {h0 + hd * (hl * 1.0f) - b * (headR * 0.1f), skullW * muzzleW * 0.85f, skullH * muzzleH * 0.7f, glm::vec3(1)};
        begin();
        m_mb.loft(refine(head, 2), a, b, seg(16, 8), Material::Plain);
        end(Part::Head, {Head});
        m_skullW = skullW;
        m_skullH = skullH;

        // Beard / dewlap.
        if (m_s.mane == Mane::Beard) {
            const glm::vec3 chin = h0 + hd * (hl * (m_sk.look().species == SpeciesId::Moose ? 0.15f : 0.55f)) - b * (skullH * 0.95f);
            begin();
            m_mb.loft({{chin + b * (headR * 0.2f), headR * 0.25f, headR * 0.25f, glm::vec3(1)},
                       {chin - b * (headR * 0.5f), headR * 0.2f, headR * 0.22f, glm::vec3(1)},
                       {chin - b * (headR * 1.0f) - hd * (headR * 0.1f), headR * 0.06f, headR * 0.08f, glm::vec3(1)}},
                      a, hd, seg(8, 4), Material::Plain);
            end(Part::Mane, {Head});
        }

        // Nose and eyes.
        const glm::vec3 tip = h0 + hd * hl - b * (headR * 0.14f);
        begin();
        if (m_s.tusks == Tusks::Boar) { // a boar's flat disc of a snout
            m_mb.ellipsoid(tip, glm::vec3(skullW * muzzleW * 0.62f, skullH * muzzleH * 0.6f, headR * 0.08f), glm::vec3(1),
                           Material::Plain, seg(12, 6), seg(6, 4));
        } else {
            m_mb.ellipsoid(tip + hd * (headR * 0.02f), glm::vec3(skullW * muzzleW * 0.45f, skullH * muzzleH * 0.38f, headR * 0.12f),
                           glm::vec3(1), Material::Plain, seg(10, 6), seg(6, 4));
        }
        end(Part::Nose, {Head});
        if (m_detailed)
            for (float side : {1.0f, -1.0f}) {
                glm::vec3 eye = h0 + hd * (hl * 0.3f) + a * (side * skullW * 0.78f) + b * (skullH * 0.35f);
                if (m_s.sprawl || m_s.tusks == Tusks::Hippo) // eyes up on top, to see over the water
                    eye = h0 + hd * (hl * 0.15f) + a * (side * skullW * 0.55f) + b * (skullH * 0.85f);
                begin();
                m_mb.ellipsoid(eye, glm::vec3(headR * (m_s.sprawl ? 0.18f : 0.14f)), glm::vec3(1), Material::Plain, 8, 6);
                end(Part::Eye, {Head});
            }

        // Ears.
        if (m_s.ears == Ears::None)
            return;
        for (float side : {1.0f, -1.0f}) {
            glm::vec3 base = h0 + hd * (-headR * 0.05f) + a * (side * skullW * 0.55f) + b * (skullH * 0.75f);
            glm::vec3 dir;
            float len, wid;
            switch (m_s.ears) {
            case Ears::Long: dir = glm::normalize(b * 1.0f + a * (side * 0.25f) - hd * 0.45f); len = headR * 3.4f; wid = headR * 0.5f; break;
            case Ears::Pointed: dir = glm::normalize(b * 1.0f + a * (side * 0.3f) - hd * 0.1f); len = headR * 1.35f; wid = headR * 0.55f; break;
            case Ears::Tufted: dir = glm::normalize(b * 1.0f + a * (side * 0.35f) - hd * 0.05f); len = headR * 1.05f; wid = headR * 0.55f; break;
            case Ears::Round:
                dir = glm::normalize(b + a * (side * 0.5f));
                len = headR * (m_s.feline ? 0.7f : 0.55f);
                wid = headR * (m_s.feline ? 0.5f : 0.38f);
                break;
            case Ears::Upright: dir = glm::normalize(b * 1.0f + a * (side * 0.45f) - hd * 0.15f); len = headR * 1.5f; wid = headR * 0.45f; break;
            case Ears::Tiny: dir = glm::normalize(b + a * (side * 0.8f)); len = headR * 0.3f; wid = headR * 0.25f; break;
            case Ears::Fan: // great flapping ears hanging back over the shoulders
                base = h0 - hd * (headR * 0.2f) + a * (side * skullW * 0.75f) + b * (skullH * 0.35f);
                dir = glm::normalize(-hd * 0.35f + a * (side * 0.55f) - b * 0.75f);
                len = headR * 2.1f;
                wid = headR * 1.4f;
                break;
            default:
                if (m_s.tusks == Tusks::Boar) { dir = glm::normalize(b * 0.7f + a * (side * 0.6f) + hd * 0.3f); len = headR * 1.0f; wid = headR * 0.5f; }
                else { dir = glm::normalize(b * 0.55f + a * (side * 1.0f) - hd * 0.2f); len = headR * 1.8f; wid = headR * 0.65f; } // deer: big, out to the side
                break;
            }
            len *= m_s.earScale;
            wid *= std::sqrt(m_s.earScale);
            // Flatten the ear: wide one way, thin the other (facing forward).
            glm::vec3 flatA = glm::normalize(glm::cross(dir, hd)), flatB = glm::normalize(glm::cross(dir, flatA));
            if (m_s.ears == Ears::Fan) { // the fan lies flat against the side of the head
                flatA = glm::normalize(glm::cross(dir, a));
                flatB = glm::normalize(glm::cross(dir, flatA));
            }
            const bool pointed = m_s.ears == Ears::Pointed || m_s.ears == Ears::Tufted;
            std::vector<LoftRing> ear = {
                {base, wid * 0.55f, wid * 0.22f, glm::vec3(1)},
                {base + dir * (len * 0.4f), wid, wid * 0.25f, glm::vec3(1)},
                {base + dir * (len * 0.8f), wid * 0.6f, wid * 0.16f, glm::vec3(1)},
                {base + dir * len, wid * (pointed ? 0.08f : 0.22f), wid * 0.06f, glm::vec3(1)},
            };
            if (m_s.ears == Ears::Fan) {
                ear = {{base, wid * 0.35f, wid * 0.05f, glm::vec3(1)},
                       {base + dir * (len * 0.3f), wid * 0.95f, wid * 0.06f, glm::vec3(1)},
                       {base + dir * (len * 0.7f), wid, wid * 0.06f, glm::vec3(1)},
                       {base + dir * len, wid * 0.45f, wid * 0.04f, glm::vec3(1)}};
            }
            begin();
            m_mb.loft(ear, flatA, flatB, seg(10, 6), Material::Plain);
            if (m_s.ears == Ears::Tufted) // the black tufts
                tube({base + dir * (len * 0.95f), base + dir * (len * 1.45f)}, {wid * 0.08f, wid * 0.01f}, glm::vec3(0.03f), 4);
            end(Part::Ear, {Head});
        }
    }

    void tail()
    {
        const glm::vec3 t0 = m_sk.joint(Tail), t1 = m_sk.end(Tail);
        const glm::vec3 td = glm::normalize(t1 - t0);
        glm::vec3 a, b;
        sideAndUp(td, a, b);
        const float tl = glm::length(t1 - t0);
        const float r = m_sk.radius(Tail);
        std::vector<LoftRing> rings;
        switch (m_s.tail) {
        case TailKind::Bushy:
            rings = {{t0 - td * (r * 0.5f), r * 0.5f, r * 0.5f, glm::vec3(1)}, {t0 + td * (tl * 0.15f), r * 0.75f, r * 0.75f, glm::vec3(1)},
                     {t0 + td * (tl * 0.5f), r * 1.15f, r * 1.1f, glm::vec3(1)}, {t0 + td * (tl * 0.82f), r * 0.95f, r * 0.9f, glm::vec3(1)},
                     {t1, r * 0.25f, r * 0.25f, glm::vec3(1)}};
            break;
        case TailKind::Cotton:
            begin();
            m_mb.ellipsoid(t0 + td * (tl * 0.4f), glm::vec3(r * 1.6f), glm::vec3(1), Material::Plain, seg(10, 6), seg(6, 4));
            end(Part::Tail, {Tail});
            return;
        case TailKind::Flag: // broad and flat
            rings = {{t0 - td * (r * 0.4f), r * 0.8f, r * 0.5f, glm::vec3(1)}, {t0 + td * (tl * 0.4f), r * 1.5f, r * 0.55f, glm::vec3(1)},
                     {t0 + td * (tl * 0.85f), r * 1.2f, r * 0.45f, glm::vec3(1)}, {t1, r * 0.3f, r * 0.2f, glm::vec3(1)}};
            break;
        case TailKind::Flat: // a beaver's scaly paddle
            rings = {{t0 - td * (r * 0.3f), r * 0.6f, r * 0.45f, glm::vec3(1)}, {t0 + td * (tl * 0.2f), r * 1.4f, r * 0.25f, glm::vec3(1)},
                     {t0 + td * (tl * 0.6f), r * 1.8f, r * 0.2f, glm::vec3(1)}, {t1, r * 1.1f, r * 0.15f, glm::vec3(1)}};
            break;
        case TailKind::Thick: { // reptiles: thick at the root, tapering to a point
            const float root = m_s.sprawl ? std::min(m_s.bodyWidth, m_s.bodyDepth) * m_sk.size() * 0.42f : r;
            rings = {{t0 - td * (root * 0.6f), root, root * 0.95f, glm::vec3(1)},
                     {t0 + td * (tl * 0.25f), root * 0.72f, root * 0.75f, glm::vec3(1)},
                     {t0 + td * (tl * 0.55f), root * 0.45f, root * 0.5f, glm::vec3(1)},
                     {t0 + td * (tl * 0.82f), root * 0.22f, root * 0.25f, glm::vec3(1)},
                     {t1, root * 0.04f, root * 0.04f, glm::vec3(1)}};
            if (m_s.sprawl) // crocodilian tails are tall and flat, with a ridge on top
                for (LoftRing& rr : rings)
                    rr.ra *= 0.75f;
            break;
        }
        case TailKind::Horse: { // a fall of hair from a short dock
            rings = {{t0 - td * (r * 0.4f), r * 0.9f, r * 0.9f, glm::vec3(1)}, {t0 + td * (tl * 0.15f), r * 1.1f, r * 1.0f, glm::vec3(1)},
                     {t0 + td * (tl * 0.6f), r * 1.6f, r * 1.2f, glm::vec3(1)}, {t1, r * 1.0f, r * 0.6f, glm::vec3(1)}};
            break;
        }
        case TailKind::Tufted: // thin, with a tuft at the end
        case TailKind::Long:
        case TailKind::Thin:
        default: {
            const float rr = m_s.tail == TailKind::Long ? std::max(r, m_s.legThickness * m_sk.size() * 0.45f) : r;
            rings = {{t0 - td * (rr * 0.4f), rr * 0.9f, rr * 0.9f, glm::vec3(1)}, {t0 + td * (tl * 0.5f), rr * 0.6f, rr * 0.6f, glm::vec3(1)},
                     {t1, rr * 0.3f, rr * 0.3f, glm::vec3(1)}};
            if (m_s.tail == TailKind::Long)
                rings[2] = {t1, rr * 0.55f, rr * 0.55f, glm::vec3(1)};
            if (m_s.tail == TailKind::Tufted)
                rings = {{t0 - td * (rr * 0.4f), rr * 0.9f, rr * 0.9f, glm::vec3(1)},
                         {t0 + td * (tl * 0.5f), rr * 0.45f, rr * 0.45f, glm::vec3(1)},
                         {t0 + td * (tl * 0.8f), rr * 0.4f, rr * 0.4f, glm::vec3(1)},
                         {t0 + td * (tl * 0.88f), rr * 1.0f, rr * 1.0f, glm::vec3(1)},
                         {t1, rr * 0.2f, rr * 0.2f, glm::vec3(1)}};
            break;
        }
        }
        begin();
        m_mb.loft(refine(rings, 2), a, b, seg(10, 6), Material::Plain);
        end(Part::Tail, {Tail, Pelvis});
    }

    void leg(int upper, bool front)
    {
        const float k = m_sk.size();
        const float lt = m_s.legThickness * k;
        const float st = m_s.stocky;
        const glm::vec3 j0 = m_sk.joint(upper), j1 = m_sk.joint(upper + 1), j2 = m_sk.joint(upper + 2), j3 = m_sk.end(upper + 2);
        const float w = m_s.bodyWidth * k, L = m_sk.length(), d = m_s.bodyDepth * k;
        const float side = j0.x > 0.0f ? 1.0f : -1.0f;
        if (m_s.sprawl) {
            // Out sideways, then down: two lofts with frames of their own.
            begin();
            m_mb.loft({{j0 - glm::vec3(side * lt, 0, 0), lt * 1.6f, lt * 1.4f, glm::vec3(1)},
                       {glm::mix(j0, j1, 0.5f), lt * 1.15f, lt * 1.0f, glm::vec3(1)},
                       {j1, lt * 0.85f, lt * 0.8f, glm::vec3(1)}},
                      {0, 0, 1}, {0, 1, 0}, seg(10, 6), Material::Plain);
            m_mb.loft({{j1 + glm::vec3(0, lt * 0.4f, 0), lt * 0.85f, lt * 0.85f, glm::vec3(1)},
                       {j2, lt * 0.65f, lt * 0.65f, glm::vec3(1)},
                       {j3 + glm::vec3(0, lt * 0.4f, 0), lt * 0.55f, lt * 0.55f, glm::vec3(1)}},
                      {1, 0, 0}, {0, 0, 1}, seg(10, 6), Material::Plain);
            end(Part::Leg, {front ? Chest : Pelvis, upper, upper + 1, upper + 2});
            foot(upper, j3, lt);
            return;
        }
        // The big muscles at the top (haunch, shoulder) blend into the body.
        float topW = front ? w * 0.2f : w * 0.26f;
        float topL = front ? L * 0.13f : L * 0.17f;
        if (m_s.hopper && !front) { // a kangaroo's massive thighs
            topW *= 1.4f;
            topL *= 1.5f;
        }
        const glm::vec3 inward(-side * lt * 0.3f, 0, 0);
        float thick = 1.0f;
        if (m_s.hopper)
            thick = front ? 0.55f : 1.25f;
        std::vector<LoftRing> rings = {
            {j0 + glm::vec3(0.0f, d * 0.18f, 0.0f) + inward, topW * 0.8f, topL * 0.8f, glm::vec3(1)},
            {j0 + inward * 0.5f, topW, topL, glm::vec3(1)},
            {glm::mix(j0, j1, 0.55f), lt * glm::mix(1.15f, 1.35f, st) * thick, lt * glm::mix(1.45f, 1.5f, st) * thick, glm::vec3(1)},
            {j1, lt * glm::mix(0.68f, 1.05f, st) * thick, lt * glm::mix(0.8f, 1.1f, st) * thick, glm::vec3(1)},
            {glm::mix(j1, j2, 0.5f), lt * glm::mix(0.5f, 0.95f, st) * thick, lt * glm::mix(0.6f, 0.95f, st) * thick, glm::vec3(1)},
            {j2, lt * glm::mix(0.42f, 0.85f, st) * thick, lt * glm::mix(0.5f, 0.85f, st) * thick, glm::vec3(1)},
            {glm::mix(j2, j3, 0.55f), lt * glm::mix(0.33f, 0.8f, st) * thick, lt * glm::mix(0.36f, 0.8f, st) * thick, glm::vec3(1)},
            {j3 + glm::vec3(0.0f, lt * glm::mix(0.6f, 0.5f, st), 0.0f), lt * glm::mix(0.36f, 0.85f, st) * thick,
             lt * glm::mix(0.4f, 0.9f, st) * thick, glm::vec3(1)},
        };
        if (m_s.feet == Feet::Pad) // an elephant's legs are columns all the way down
            for (size_t i = 3; i < rings.size(); ++i) {
                rings[i].ra = std::max(rings[i].ra, lt * 0.9f);
                rings[i].rb = std::max(rings[i].rb, lt * 0.9f);
            }
        if (m_s.hopper && !front) { // the long hind foot runs flat along the ground
            rings[6] = {glm::mix(j2, j3, 0.45f), lt * 0.45f, lt * 0.35f, glm::vec3(1)};
            rings[7] = {j3 + glm::vec3(0.0f, lt * 0.3f, 0.0f), lt * 0.35f, lt * 0.28f, glm::vec3(1)};
        }
        begin();
        if (m_s.hopper && !front) {
            std::vector<LoftRing> top(rings.begin(), rings.begin() + 6);
            m_mb.loft(refine(top, 2), {1, 0, 0}, {0, 0, 1}, seg(12, 6), Material::Plain);
            m_mb.loft({rings[5], rings[6], rings[7]}, {1, 0, 0}, {0, 1, 0}, seg(10, 6), Material::Plain);
        } else {
            m_mb.loft(refine(rings, 2), {1, 0, 0}, {0, 0, 1}, seg(12, 6), Material::Plain);
        }
        end(Part::Leg, {front ? Chest : Pelvis, upper, upper + 1, upper + 2});
        foot(upper, j3, lt * thick);
    }

    void foot(int upper, const glm::vec3& j3, float lt)
    {
        const float st = m_s.stocky;
        const glm::vec3 foot = j3 + glm::vec3(0.0f, lt * 0.25f, lt * 0.15f);
        begin();
        switch (m_s.feet) {
        case Feet::Hoof:
            m_mb.loft({{foot + glm::vec3(0, lt * 0.35f, -lt * 0.05f), lt * 0.4f, lt * 0.45f, glm::vec3(1)},
                       {foot + glm::vec3(0, -lt * 0.25f, lt * 0.12f), lt * 0.5f, lt * 0.62f, glm::vec3(1)}},
                      {1, 0, 0}, {0, 0, 1}, seg(10, 6), Material::Plain);
            break;
        case Feet::Pad: // a round flat pad with toenails
            m_mb.loft({{foot + glm::vec3(0, lt * 0.3f, 0), lt * 0.95f, lt * 0.95f, glm::vec3(1)},
                       {foot + glm::vec3(0, -lt * 0.22f, lt * 0.05f), lt * 1.08f, lt * 1.08f, glm::vec3(1)}},
                      {1, 0, 0}, {0, 0, 1}, seg(14, 8), Material::Plain);
            break;
        case Feet::Claw: { // splayed toes
            const glm::vec3 base = j3 + glm::vec3(0.0f, lt * 0.25f, 0.0f);
            m_mb.ellipsoid(base, glm::vec3(lt * 0.7f, lt * 0.35f, lt * 0.8f), glm::vec3(1), Material::Plain, seg(8, 5), seg(5, 3));
            if (m_detailed)
                for (int t = 0; t < 4; ++t) {
                    const float ang = (float(t) - 1.5f) * 0.38f;
                    const glm::vec3 dir(std::sin(ang), -0.15f, std::cos(ang));
                    tube({base, base + dir * (lt * 1.5f)}, {lt * 0.22f, lt * 0.06f}, glm::vec3(1), 5);
                }
            break;
        }
        case Feet::Paw:
        default:
            m_mb.ellipsoid(foot + glm::vec3(0.0f, 0.0f, lt * 0.35f), glm::vec3(lt * glm::mix(0.6f, 1.0f, st), lt * 0.42f, lt * glm::mix(0.9f, 1.35f, st)),
                           glm::vec3(1), Material::Plain, seg(10, 6), seg(6, 4));
            break;
        }
        end(Part::Hoof, {upper + 2});
    }

    // ---- Horns and antlers ----
    void horn(float side, bool male)
    {
        const float k = m_sk.size();
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        glm::vec3 a, b;
        sideAndUp(hd, a, b);
        const float headR = m_sk.radius(Head);
        const float hl = glm::length(h1 - h0);
        const float sc = m_s.hornScale * (male ? 1.0f : 0.55f) * k *
                         (m_s.horns == Horns::Palmate ? 0.25f + 0.75f * std::clamp(m_sk.look().antlerGrowth, 0.0f, 1.0f) : 1.0f);
        const glm::vec3 col = m_s.hornColour;
        const glm::vec3 up(0, 1, 0), out(side, 0, 0), fwd(0, 0, 1);
        const glm::vec3 top = h0 + hd * (headR * 0.15f) + a * (side * m_skullW * 0.45f) + b * (m_skullH * 0.85f);
        const int sides = seg(7, 4);
        begin();
        switch (m_s.horns) {
        case Horns::Antlers: antler(side); return;
        case Horns::Palmate: { // a moose: a short beam out to the side, then a broad palm fringed with tines
            const glm::vec3 base = top + out * (0.02f * k);
            const glm::vec3 palm0 = base + out * (0.22f * sc) + up * (0.04f * sc);
            tube({base, base + out * (0.12f * sc) + up * (0.03f * sc), palm0}, {0.035f * sc, 0.032f * sc, 0.03f * sc}, col, sides);
            // The palm: wide and flat, reaching out, up and a little back.
            const glm::vec3 pdir = glm::normalize(out * 1.0f + up * 0.45f - fwd * 0.2f);
            const glm::vec3 pflat = glm::normalize(glm::cross(pdir, fwd));
            const glm::vec3 pwide = glm::normalize(glm::cross(pflat, pdir));
            const float plen = 0.55f * sc, pw = 0.2f * sc;
            std::vector<LoftRing> palm = {{palm0, pw * 0.3f, 0.018f * sc, col},
                                          {palm0 + pdir * (plen * 0.35f), pw * 0.9f, 0.016f * sc, col},
                                          {palm0 + pdir * (plen * 0.75f), pw, 0.014f * sc, col},
                                          {palm0 + pdir * plen, pw * 0.6f, 0.01f * sc, col}};
            m_mb.loft(palm, pwide, pflat, seg(10, 6), Material::Plain);
            if (m_detailed) // tines round the outer edge
                for (int i = 0; i < 7; ++i) {
                    const float t = 0.3f + 0.7f * float(i) / 6.0f;
                    const float s = (float(i) / 6.0f) * 2.0f - 1.0f;
                    const glm::vec3 p = palm0 + pdir * (plen * t) + pwide * (pw * 0.85f * s);
                    const glm::vec3 dir = glm::normalize(pwide * s * 0.8f + pdir * 0.6f + up * 0.3f);
                    tube({p, p + dir * (0.09f * sc)}, {0.012f * sc, 0.003f * sc}, col, 4);
                }
            break;
        }
        case Horns::Prong: { // straight up, a hooked tip, a short prong forward
            const glm::vec3 base = top + b * (0.01f * k);
            const glm::vec3 p1 = base + up * (0.14f * sc), p2 = base + up * (0.25f * sc) - fwd * (0.02f * sc);
            tube({base, p1, p2, p2 - fwd * (0.04f * sc) - out * (0.02f * sc)}, {0.022f * sc, 0.018f * sc, 0.01f * sc, 0.004f * sc}, col, sides);
            tube({p1 - up * (0.03f * sc), p1 + fwd * (0.05f * sc)}, {0.012f * sc, 0.004f * sc}, col, 4);
            break;
        }
        case Horns::Curl: { // a ram's curl: up, back, down and round under the ear
            const float turns = male ? 1.65f : 0.5f;
            const float R0 = (male ? 0.13f : 0.07f) * m_s.hornScale * k;
            const int n = seg(16, 8);
            std::vector<glm::vec3> pts;
            std::vector<float> rad;
            for (int i = 0; i <= n; ++i) {
                const float th = kPi * turns * float(i) / float(n);
                const float R = R0 * (1.0f - 0.1f * th / kPi);
                pts.push_back(top + b * (std::sin(th) * R) - hd * ((1.0f - std::cos(th)) * R) + a * (side * (0.03f + 0.04f * th) * R0 * 3.0f));
                rad.push_back(glm::mix(male ? 0.05f : 0.022f, 0.008f, float(i) / float(n)) * k * m_s.hornScale);
            }
            tube(pts, rad, col, sides);
            break;
        }
        case Horns::Spike: { // short black daggers curving back
            tube({top, top + b * (0.12f * sc) - hd * (0.03f * sc), top + b * (0.2f * sc) - hd * (0.1f * sc)},
                 {0.017f * sc, 0.011f * sc, 0.003f * sc}, col, sides);
            break;
        }
        case Horns::Bison: { // out to the side, then hooking up
            const glm::vec3 base = top - b * (m_skullH * 0.2f);
            tube({base, base + a * (side * 0.12f * sc), base + a * (side * 0.19f * sc) + b * (0.1f * sc),
                  base + a * (side * 0.17f * sc) + b * (0.2f * sc) - hd * (0.03f * sc)},
                 {0.04f * sc, 0.032f * sc, 0.018f * sc, 0.004f * sc}, col, sides);
            break;
        }
        case Horns::Buffalo: { // great crescents sweeping out and back
            const glm::vec3 base = top - b * (m_skullH * 0.1f);
            tube({base, base + a * (side * 0.3f * sc) - hd * (0.06f * sc), base + a * (side * 0.55f * sc) - hd * (0.3f * sc) + b * (0.08f * sc),
                  base + a * (side * 0.5f * sc) - hd * (0.6f * sc) + b * (0.24f * sc),
                  base + a * (side * 0.35f * sc) - hd * (0.75f * sc) + b * (0.34f * sc)},
                 {0.06f * sc, 0.05f * sc, 0.035f * sc, 0.02f * sc, 0.004f * sc}, col, sides);
            break;
        }
        case Horns::NoseHorn: { // one long horn on the nose, a shorter one behind (only built once)
            if (side < 0.0f)
                break;
            const glm::vec3 nose = h0 + hd * (hl * 0.88f) + b * (m_skullH * 0.35f);
            const glm::vec3 dir = glm::normalize(b * 1.0f + hd * 0.45f);
            tube({nose, nose + dir * (0.35f * sc), nose + dir * (0.6f * sc) - hd * (0.06f * sc)}, {0.08f * sc, 0.045f * sc, 0.004f * sc}, col, sides);
            const glm::vec3 second = h0 + hd * (hl * 0.6f) + b * (m_skullH * 0.6f);
            tube({second, second + b * (0.18f * sc) + hd * (0.03f * sc)}, {0.06f * sc, 0.004f * sc}, col, sides);
            break;
        }
        case Horns::Ossicones: { // a giraffe's two furry knobs
            tube({top, top + b * (0.12f * sc) - hd * (0.02f * sc)}, {0.035f * sc, 0.03f * sc}, col, sides);
            m_mb.ellipsoid(top + b * (0.13f * sc) - hd * (0.02f * sc), glm::vec3(0.04f * sc), glm::vec3(0.08f, 0.06f, 0.05f),
                           Material::Plain, seg(8, 5), seg(5, 3));
            break;
        }
        default: break;
        }
        end(Part::Antler, {Head});
    }

    void antler(float side)
    {
        // A main beam sweeping up, back and out, then forward; tines rise off it.
        const float k = m_sk.size();
        const bool elk = m_sk.look().species == SpeciesId::Elk;
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        glm::vec3 a, b;
        sideAndUp(hd, a, b);
        const float headR = m_sk.radius(Head);
        const glm::vec3 base = h0 + hd * (headR * 0.15f) + a * (side * headR * 0.45f) + b * (headR * 0.85f);
        // W4: through the summer they're still growing, thick and blunt in their velvet.
        const float growth = std::clamp(m_sk.look().antlerGrowth, 0.05f, 1.0f);
        const bool velvet = m_sk.look().velvet;
        const float L = (elk ? 1.15f * k : 0.55f * k) * (0.2f + 0.8f * growth);
        const float r0 = (elk ? 0.03f * k : 0.017f * k) * (velvet ? 1.3f : 1.0f);
        const glm::vec3 up(0, 1, 0), out = glm::vec3(side, 0, 0), fwd(0, 0, 1);
        std::vector<glm::vec3> beam;
        const int steps = 7;
        for (int i = 0; i <= steps; ++i) {
            const float t = float(i) / float(steps);
            glm::vec3 p;
            if (elk) // long beams back over the shoulders
                p = base + (up * (0.85f * t) + out * (0.35f * std::sin(t * 2.2f)) - fwd * (0.55f * std::sin(t * 2.6f))) * L;
            else     // a whitetail's beam curves out and forward
                p = base + (up * (0.45f * std::sin(t * 1.7f)) + out * (0.55f * std::sin(t * 1.9f)) - fwd * (0.15f * t) +
                            fwd * (0.65f * t * t)) * L;
            beam.push_back(p);
        }
        const glm::vec3 bone = velvet ? glm::vec3(0.36f, 0.29f, 0.22f) : glm::vec3(0.72f, 0.64f, 0.5f);
        const float tipKeep = velvet ? 0.75f : 0.35f; // velvet tips are round knobs, not points
        auto tubeOld = [&](const std::vector<glm::vec3>& pts, float rStart, float rEnd) {
            std::vector<LoftRing> rings;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = float(i) / float(pts.size() - 1);
                const float r = glm::mix(rStart, rEnd, t);
                rings.push_back({pts[i], r, r, bone});
            }
            const glm::vec3 dir = glm::normalize(pts.back() - pts.front());
            glm::vec3 sa, sb;
            sidesOf(dir, sa, sb);
            m_mb.loft(rings, sa, sb, seg(7, 4), Material::Plain);
        };
        begin();
        tubeOld(beam, r0, r0 * tipKeep);
        Random rng(m_sk.look().seed * 7u + (side > 0 ? 1u : 2u));
        // Tines come in as the beam grows: a spike in May, the full rack by August.
        const int points = int(std::round(float(std::max(1, m_sk.look().antlerPoints - 1)) * std::clamp((growth - 0.25f) / 0.6f, 0.0f, 1.0f)));
        for (int i = 0; i < points; ++i) {
            const float t = glm::mix(elk ? 0.12f : 0.25f, 0.85f, float(i) / float(std::max(points - 1, 1)));
            const float ft = t * float(steps);
            const int ii = std::min(int(ft), steps - 1);
            const glm::vec3 p = glm::mix(beam[size_t(ii)], beam[size_t(ii + 1)], ft - float(ii));
            const float tl = L * (elk ? (i == 0 ? 0.32f : 0.26f) : 0.3f) * rng.range(0.75f, 1.1f);
            glm::vec3 dir = glm::normalize(up * 1.0f + fwd * (elk ? 0.55f : 0.15f) + out * (0.1f * rng.range(-1.0f, 1.0f)));
            if (elk && i == 0)
                dir = glm::normalize(fwd * 1.0f + up * 0.35f); // the brow tine points forward
            tubeOld({p, p + dir * (tl * 0.5f) + out * (tl * 0.05f), p + dir * tl}, r0 * 0.65f, r0 * (velvet ? 0.5f : 0.18f));
        }
        end(Part::Antler, {Head});
    }

    void tusk(float side, bool male)
    {
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        glm::vec3 a, b;
        sideAndUp(hd, a, b);
        const float headR = m_sk.radius(Head);
        const float hl = glm::length(h1 - h0);
        const float k = m_sk.size();
        begin();
        switch (m_s.tusks) {
        case Tusks::Elephant: { // long ivory curving forward and up
            const float l = (male ? 1.0f : 0.5f) * k;
            const glm::vec3 base = h0 + hd * (hl * 0.75f) + a * (side * m_skullW * 0.42f) - b * (m_skullH * 0.55f);
            tube({base, base - b * (0.3f * l) + hd * (0.15f * l) + a * (side * 0.04f * l),
                  base - b * (0.55f * l) + hd * (0.45f * l) + a * (side * 0.08f * l),
                  base - b * (0.55f * l) + hd * (0.75f * l) + a * (side * 0.06f * l)},
                 {0.07f * l, 0.06f * l, 0.045f * l, 0.008f * l}, kIvory(), seg(8, 5));
            break;
        }
        case Tusks::Hippo: { // stubby canines poking up from the lower jaw
            const glm::vec3 base = h0 + hd * (hl * 0.92f) + a * (side * m_skullW * 0.55f) - b * (m_skullH * 0.5f);
            tube({base, base + b * (0.12f * k) + hd * (0.03f * k), base + b * (0.2f * k) - hd * (0.02f * k)},
                 {0.03f * k, 0.025f * k, 0.004f * k}, kIvory(), seg(6, 4));
            break;
        }
        case Tusks::Boar:
        default: {
            const glm::vec3 base = h0 + hd * (hl * 0.78f) + a * (side * headR * 0.32f) - b * (headR * 0.2f);
            const float l = headR * 0.7f;
            m_mb.loft({{base, l * 0.12f, l * 0.12f, glm::vec3(1)},
                       {base + a * (side * l * 0.35f) + b * (l * 0.3f), l * 0.09f, l * 0.09f, glm::vec3(1)},
                       {base + a * (side * l * 0.45f) + b * (l * 0.85f) - hd * (l * 0.2f), l * 0.02f, l * 0.02f, glm::vec3(1)}},
                      a, b, 6, Material::Plain);
            break;
        }
        }
        end(Part::Tusk, {Head});
    }

    static glm::vec3 kIvory() { return {0.9f, 0.86f, 0.74f}; }

    void trunk()
    {
        // From the end of the face, hanging down and curling a little forward at the tip.
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        glm::vec3 a, b;
        sideAndUp(hd, a, b);
        const float headR = m_sk.radius(Head);
        const float drop = std::max(0.3f, h1.y * 0.9f);
        const glm::vec3 base = h1 - b * (headR * 0.1f);
        const glm::vec3 down(0, -1, 0), fwd(0, 0, 1);
        std::vector<glm::vec3> pts;
        std::vector<float> rad;
        const int n = seg(10, 5);
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / float(n);
            pts.push_back(base + hd * (0.15f * drop * std::sin(t * 1.6f)) + down * (drop * t) + fwd * (0.18f * drop * t * t * t));
            rad.push_back(glm::mix(headR * 0.42f, headR * 0.16f, t));
        }
        begin();
        tube(pts, rad, glm::vec3(1), seg(12, 6));
        end(Part::Trunk, {Head});
    }

    void shell()
    {
        // A domed carapace over the body, a flat plastron under it.
        const float k = m_sk.size();
        const float L = m_sk.length(), w = m_s.bodyWidth * k, d = m_s.bodyDepth * k, h = m_sk.height();
        begin();
        m_mb.ellipsoid({0.0f, h - d * 0.35f, -L * 0.02f}, glm::vec3(w * 0.62f, d * 0.72f, L * 0.72f), glm::vec3(1), Material::Plain,
                       seg(22, 10), seg(12, 6));
        end(Part::Shell, {Pelvis, Chest});
    }

    void quills()
    {
        // Hundreds of quills down the back and sides, pointing back, pale tips.
        Random rng(m_sk.look().seed * 31u + 5u);
        const float k = m_sk.size();
        for (int i = 0; i < 260; ++i) {
            const float zf = rng.range(-0.6f, 0.5f);
            const float ang = rng.range(-1.35f, 1.35f);
            const float z = zf * m_sk.length();
            const glm::vec3 p = torsoSurface(z, ang);
            const glm::vec3 c = torsoSurface(z, 0.0f) - glm::vec3(0.0f, m_torso.empty() ? 0.0f : 0.0f, 0.0f);
            glm::vec3 nrm = glm::normalize(glm::vec3(std::sin(ang), std::cos(ang), 0.0f));
            (void)c;
            const glm::vec3 dir = glm::normalize(nrm * 0.55f + glm::vec3(0.0f, 0.15f, -1.0f));
            const float len = rng.range(0.07f, 0.13f) * k * (zf < -0.2f ? 1.25f : 1.0f);
            const glm::vec3 dark(0.08f, 0.07f, 0.06f), pale(0.88f, 0.85f, 0.78f);
            m_mb.loft({{p, 0.004f * k, 0.004f * k, dark}, {p + dir * (len * 0.6f), 0.003f * k, 0.003f * k, pale},
                       {p + dir * len, 0.0005f * k, 0.0005f * k, pale}},
                      glm::normalize(glm::cross(dir, glm::vec3(1, 0, 0)) + glm::vec3(0.0f, 0.0f, 1e-4f)), glm::vec3(1, 0, 0), 3,
                      Material::Plain, false, false);
        }
        // (No begin/end per quill: one part for them all.)
    }

    void spines()
    {
        // A crest of small spines down the spine (and the tail).
        const float k = m_sk.size();
        const glm::vec3 col = m_s.coat.back * 0.8f;
        auto spine = [&](const glm::vec3& at, const glm::vec3& upDir, float tall, float len) {
            const glm::vec3 fwd(0, 0, 1);
            const glm::vec3 a = at - fwd * (len * 0.5f), b = at + fwd * (len * 0.5f), t = at + upDir * tall - fwd * (len * 0.2f);
            m_mb.triangle(a, b, t, col, Material::Plain);
            m_mb.triangle(a, t, b, col, Material::Plain);
        };
        begin();
        const int n = m_s.shell ? 0 : 16; // a turtle's shell has its own ridges
        for (int i = 0; i < n; ++i) {
            const float zf = glm::mix(-0.55f, 0.55f, float(i) / float(n - 1));
            const glm::vec3 p = torsoSurface(zf * m_sk.length(), 0.0f);
            spine(p, {0, 1, 0}, (m_s.shell ? 0.0f : 0.05f) * k * (1.0f - std::abs(zf) * 0.6f), m_sk.length() / float(n) * 0.9f);
        }
        end(Part::Body, {Pelvis, Chest});
        // Down the tail.
        const glm::vec3 t0 = m_sk.joint(Tail), t1 = m_sk.end(Tail);
        begin();
        for (int i = 0; i < 10; ++i) {
            const float t = float(i) / 10.0f;
            const glm::vec3 p = glm::mix(t0, t1, t) + glm::vec3(0.0f, m_sk.radius(Tail) * (1.0f - t) * 0.9f, 0.0f);
            spine(p, {0, 1, 0}, 0.035f * k * (1.0f - t), glm::length(t1 - t0) / 10.0f);
        }
        end(Part::Tail, {Tail, Pelvis});
    }

    // ---- Colour ----
    // A young one's own markings (W4): a fawn's or elk calf's rows of white spots down the back and
    // flanks, a wild piglet's pale stripes nose to tail, a cougar kitten's dark spots. They fade
    // as it grows (look.young falls toward 0).
    glm::vec3 babyMarks(const PartRange& part, const glm::vec3& p, const glm::vec3& n, glm::vec3 col) const
    {
        const float young = m_sk.look().young;
        if (young < 0.12f || (part.part != Part::Body && part.part != Part::Neck))
            return col;
        const SpeciesId id = m_sk.look().species;
        const float k = m_sk.size();
        const float fade = std::clamp((young - 0.12f) / 0.25f, 0.0f, 1.0f);
        if (id == SpeciesId::Whitetail || id == SpeciesId::MuleDeer || id == SpeciesId::Elk) {
            // Spots in loose rows either side of the spine, thinning out down the flanks.
            if (n.y < -0.15f || part.part == Part::Neck)
                return col;
            const float row = 0.045f * k, along = 0.05f * k;
            const float side = std::abs(p.x);
            const float r = side / row;
            const int ri = int(std::floor(r));
            if (ri > 5)
                return col;
            const float off = (ri & 1) ? 0.5f : 0.0f;
            const float a = p.z / along + off + 0.3f * std::sin(float(ri) * 1.7f);
            const float du = (a - std::floor(a) - 0.5f) * along, dv = (r - float(ri) - 0.5f) * row;
            const float rad = 0.012f * k * (1.0f - 0.08f * float(ri));
            const uint32_t h = uint32_t(ri * 131 + int(std::floor(a)) * 977 + 7);
            if ((h * 2654435761u >> 29) == 0u)
                return col; // a gap in the row
            if (du * du + dv * dv < rad * rad)
                return glm::mix(col, glm::vec3(0.93f, 0.9f, 0.84f), 0.9f * fade);
            return col;
        }
        if (id == SpeciesId::Boar) {
            // Watermelon stripes: pale bands along the body.
            if (n.y < -0.3f)
                return col;
            const float u = (p.y + std::abs(p.x) * 0.7f) / (0.035f * k);
            if (u - std::floor(u) < 0.38f)
                return glm::mix(col, glm::vec3(0.78f, 0.62f, 0.42f), 0.75f * fade);
            return col;
        }
        if (id == SpeciesId::Cougar || id == SpeciesId::Bobcat || id == SpeciesId::Lynx) {
            float d1, d2;
            uint32_t cid;
            cells(p, 0.05f * k, 4242u, d1, d2, cid);
            if (d1 < 0.28f)
                return glm::mix(col, glm::vec3(0.12f, 0.09f, 0.07f), 0.7f * fade);
        }
        return col;
    }

    // Stripes, spots, rosettes and patches: worked out from where the vertex sits on the bind pose.
    glm::vec3 pattern(const PartRange& part, const glm::vec3& p, const glm::vec3& n, glm::vec3 col) const
    {
        const Pattern pat = m_s.pattern;
        if (pat == Pattern::None)
            return col;
        const float k = m_sk.size();
        const float up = n.y;
        const uint32_t seed = uint32_t(m_sk.look().species) * 977u + 11u;
        const bool skin = part.part == Part::Body || part.part == Part::Neck || part.part == Part::Head || part.part == Part::Leg ||
                          part.part == Part::Tail || part.part == Part::Mane;
        if (!skin)
            return col;
        const glm::vec3 mark = m_s.mark;
        switch (pat) {
        case Pattern::Stripes: {
            const bool darkBelly = lum(m_s.coat.back) > 0.7f; // a zebra's stripes go all the way round
            if (!darkBelly && up < -0.35f && (part.part == Part::Body || part.part == Part::Neck))
                return col;
            const float size = 0.13f * m_s.patternScale * k;
            float u;
            float width = darkBelly ? 0.48f : 0.2f + 0.22f * std::max(up, 0.0f);
            const float wob = std::sin(p.y * 9.0f / k + p.x * 4.0f / k) * 0.35f + std::sin(p.z * 3.1f / k) * 0.25f;
            switch (part.part) {
            case Part::Leg: u = p.y / (size * 0.8f) + wob * 0.3f; width = darkBelly ? 0.45f : 0.18f; break;
            case Part::Tail: {
                const glm::vec3 t0 = m_sk.joint(Tail), t1 = m_sk.end(Tail);
                u = glm::length(p - t0) / std::max(0.05f, size * 0.9f);
                (void)t1;
                width = 0.4f;
                break;
            }
            case Part::Head: u = (p.y + std::abs(p.x) * 0.8f) / (size * 0.45f) + wob * 0.2f; width *= 0.8f; break;
            case Part::Neck: u = (p.z * 0.5f + p.y) / (size * 0.7f) + wob; break;
            default: u = p.z / size + wob; break;
            }
            // Some stripes fork and break up, like real ones.
            const float f = fract(u);
            const float id = std::floor(u);
            const float jitter = float(cellHash(int(id), 0, 0, seed) & 255u) / 255.0f;
            if (f < width * (0.7f + 0.6f * jitter))
                return glm::mix(col, mark, darkBelly ? 0.95f : 0.9f);
            return col;
        }
        case Pattern::Spots:
        case Pattern::Rosettes: {
            if (up < -0.55f && part.part == Part::Body)
                return col;
            float cell = (pat == Pattern::Rosettes ? 0.085f : 0.06f) * m_s.patternScale * k;
            if (part.part == Part::Head || part.part == Part::Leg)
                cell *= 0.6f;
            float d1, d2;
            uint32_t id;
            cells(p, cell, seed, d1, d2, id);
            if (pat == Pattern::Rosettes && part.part != Part::Head && part.part != Part::Leg) {
                if (d1 > 0.26f && d1 < 0.44f && (id & 7u) != 0u)
                    return glm::mix(col, mark, 0.92f);
                if (d1 <= 0.26f)
                    return glm::mix(col, mark, 0.18f);
                return col;
            }
            if (d1 < 0.3f + 0.08f * float(id & 3u))
                return glm::mix(col, mark, 0.85f);
            return col;
        }
        case Pattern::Patches: {
            const bool lines = lum(mark) > 0.55f; // a giraffe's network of pale lines
            float cell = 0.2f * m_s.patternScale * k;
            if (part.part == Part::Leg)
                cell *= 0.7f;
            if (part.part == Part::Head)
                cell *= 0.5f;
            float d1, d2;
            uint32_t id;
            cells(p, cell, seed, d1, d2, id);
            if (lines) {
                if (part.part == Part::Leg && p.y < m_sk.height() * 0.3f)
                    return col; // pale lower legs
                if (d2 - d1 < 0.16f)
                    return glm::mix(col, mark, 0.92f);
                return col * (0.9f + 0.2f * float(id & 255u) / 255.0f);
            }
            if ((id % 5u) < 2u)
                return glm::mix(col, mark, 0.9f);
            return col;
        }
        case Pattern::Mask: { // a raccoon's bandit mask and ringed tail
            if (part.part == Part::Head) {
                const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
                const float t = glm::dot(p - h0, glm::normalize(h1 - h0)) / glm::length(h1 - h0);
                const float hgt = (p.y - h0.y) / std::max(m_sk.radius(Head), 0.01f);
                if (t > 0.05f && t < 0.62f && hgt > -0.35f && hgt < 0.55f && std::abs(p.x) > m_sk.radius(Head) * 0.12f)
                    return mark;
                if (t > 0.62f)
                    return glm::mix(col, glm::vec3(0.9f), 0.6f);
            }
            if (part.part == Part::Tail) {
                const float t = glm::length(p - m_sk.joint(Tail)) / std::max(0.01f, glm::length(m_sk.end(Tail) - m_sk.joint(Tail)));
                if (fract(t * 5.0f) < 0.45f)
                    return mark;
            }
            return col;
        }
        case Pattern::SkunkStripe: { // a white blaze and two stripes down the back
            if (part.part == Part::Head && up > 0.55f && std::abs(p.x) < m_sk.radius(Head) * 0.22f)
                return mark;
            if ((part.part == Part::Body || part.part == Part::Neck) && up > 0.35f) {
                const float wHalf = m_s.bodyWidth * k * 0.5f;
                const float split = smooth01((-p.z / m_sk.length() + 0.1f) * 3.0f); // splits toward the rump
                if (std::abs(p.x) > wHalf * 0.12f * split && std::abs(p.x) < wHalf * (0.3f + 0.25f * split))
                    return mark;
                if (split < 0.2f)
                    return mark;
            }
            return col;
        }
        case Pattern::Badger: { // a white stripe from the nose over the head, black cheeks
            if (part.part == Part::Head) {
                const float r = m_sk.radius(Head);
                if (up > 0.2f && std::abs(p.x) < r * 0.2f)
                    return mark;
                if (std::abs(p.x) > r * 0.45f && up > -0.4f)
                    return glm::vec3(0.06f);
                return glm::mix(col, mark, 0.6f);
            }
            if (part.part == Part::Neck && up > 0.6f && std::abs(p.x) < m_s.bodyWidth * k * 0.08f)
                return mark;
            return col;
        }
        case Pattern::Bands: { // an armadillo's armour bands, an iguana's tail rings
            if (part.part == Part::Body && up > -0.2f) {
                const float u = p.z / (0.035f * k * m_s.patternScale);
                return fract(u) < 0.25f ? glm::mix(col, mark, 0.8f) : col;
            }
            if (part.part == Part::Tail) {
                const float t = glm::length(p - m_sk.joint(Tail)) / std::max(0.01f, glm::length(m_sk.end(Tail) - m_sk.joint(Tail)));
                return fract(t * 7.0f) < 0.4f ? glm::mix(col, mark, 0.85f) : col;
            }
            return col;
        }
        case Pattern::Scutes: { // a crocodilian's armoured back: rows of raised plates
            if (up < 0.2f || (part.part != Part::Body && part.part != Part::Tail && part.part != Part::Neck))
                return col;
            const float cell = 0.07f * k;
            const int cx = int(std::floor(p.x / cell)), cz = int(std::floor(p.z / cell));
            const float fx = fract(p.x / cell), fz = fract(p.z / cell);
            const bool groove = fx < 0.12f || fz < 0.12f;
            if (groove)
                return glm::mix(col, mark, 0.75f);
            return col * (0.85f + 0.3f * float(cellHash(cx, 0, cz, seed) & 255u) / 255.0f);
        }
        default: return col;
        }
    }

    glm::vec3 colourAt(const PartRange& part, const redline::Vertex& v, size_t index) const
    {
        const Coat& c = m_s.coat;
        const glm::vec3 p = v.position, n = v.normal;
        glm::vec3 col;
        const float up = n.y;
        const SpeciesId sp = m_sk.look().species;
        auto shade = [&](glm::vec3 back, glm::vec3 side, glm::vec3 belly) {
            return up > 0.0f ? glm::mix(side, back, smooth01(up / 0.75f)) : glm::mix(side, belly, smooth01(-up / 0.6f));
        };
        switch (part.part) {
        case Part::Body: {
            col = shade(c.back, c.side, c.belly);
            // Elk and deer: a pale rump patch around the tail.
            const bool rumpPatch = sp == SpeciesId::Elk || sp == SpeciesId::Bighorn || sp == SpeciesId::Pronghorn || sp == SpeciesId::MuleDeer;
            if (rumpPatch && p.z < -m_sk.length() * 0.45f)
                col = glm::mix(col, c.tailUnder, smooth01((-m_sk.length() * 0.45f - p.z) / (m_sk.length() * 0.08f)));
            if (sp == SpeciesId::Elk && p.z > m_sk.length() * 0.4f)
                col *= 0.7f; // dark chest
            if (sp == SpeciesId::Pronghorn && up < 0.1f && up > -0.5f && std::abs(p.z) < m_sk.length() * 0.25f)
                col = glm::mix(col, c.belly, 0.85f); // white flanks
            if (m_s.mane == Mane::Shaggy && p.z > 0.0f)
                col = glm::mix(col, c.muzzle * 1.6f, smooth01(p.z / (m_sk.length() * 0.3f)) * 0.7f); // dark woolly front
            if (sp == SpeciesId::Wolverine && up > -0.2f && up < 0.45f)
                col = glm::mix(col, c.side, 0.8f);
            break;
        }
        case Part::Neck: {
            col = shade(c.back, c.side, c.belly);
            if (sp == SpeciesId::Elk)
                col = shade(c.back * 0.6f, c.back * 0.75f, c.back * 0.55f);
            if (m_s.mane == Mane::Shaggy)
                col = c.muzzle * 1.7f;
            if ((sp == SpeciesId::Whitetail || sp == SpeciesId::MuleDeer || sp == SpeciesId::Pronghorn) && up < -0.4f)
                col = glm::mix(col, c.belly, 0.7f); // white throat
            break;
        }
        case Part::Head: {
            const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
            const float t = glm::dot(p - h0, glm::normalize(h1 - h0)) / glm::length(h1 - h0);
            col = shade(c.back, c.side, c.belly);
            col = glm::mix(col, c.muzzle, smooth01((t - 0.45f) / 0.3f));
            if (m_s.canid && up < -0.2f)
                col = glm::mix(col, c.belly, 0.6f);
            if (m_s.feline && up < -0.1f && t > 0.4f)
                col = glm::mix(col, glm::vec3(0.93f, 0.91f, 0.87f), 0.7f); // a cat's white chin
            if (m_s.mane == Mane::Shaggy && t < 0.6f)
                col = c.muzzle * 1.7f;
            break;
        }
        case Part::Mane: {
            col = m_s.mark;
            if (m_s.mane == Mane::Beard)
                col = sp == SpeciesId::Moose ? c.back : glm::mix(c.back, glm::vec3(1.0f), 0.1f);
            if (m_s.mane == Mane::Ridge && m_s.pattern == Pattern::None && lum(m_s.mark) < 0.02f)
                col = c.back * 0.6f;
            break;
        }
        case Part::Ear:
            if (m_s.ears == Ears::Fan || m_s.scaly)
                col = c.side;
            else if (m_s.canid || m_s.feline)
                col = c.back * 0.8f;
            else
                col = glm::mix(c.side, c.belly, n.z > 0.3f ? 0.5f : 0.0f);
            if (sp == SpeciesId::Jackrabbit && glm::length(p - m_sk.joint(Head)) > m_sk.radius(Head) * 3.0f)
                col = glm::vec3(0.08f); // black ear tips
            break;
        case Part::Eye:
            col = m_s.sprawl ? glm::vec3(0.55f, 0.5f, 0.15f) : glm::vec3(0.02f, 0.015f, 0.01f); // a reptile's yellow eye
            break;
        case Part::Nose:
            if (m_s.tusks == Tusks::Boar)
                col = glm::vec3(0.35f, 0.25f, 0.24f);
            else if (m_s.feline || sp == SpeciesId::Opossum)
                col = glm::vec3(0.6f, 0.38f, 0.36f);
            else if (m_s.scaly || m_s.trunk)
                col = c.muzzle * 0.85f;
            else
                col = glm::vec3(0.04f, 0.035f, 0.035f);
            break;
        case Part::Tail: {
            col = up >= 0.0f ? c.tailTop : c.tailUnder;
            if (m_s.scaly && m_s.tail == TailKind::Thick)
                col = shade(c.back, c.side, c.belly);
            const float t = glm::length(p - m_sk.joint(Tail)) / std::max(glm::length(m_sk.end(Tail) - m_sk.joint(Tail)), 0.01f);
            if (m_s.tail == TailKind::Bushy && m_s.canid && t > 0.85f)
                col = sp == SpeciesId::RedFox ? glm::vec3(0.95f) : glm::vec3(0.05f); // white or black tip
            if (sp == SpeciesId::GrayFox && up > 0.6f)
                col = glm::vec3(0.06f); // the black stripe along the top
            if ((m_s.tail == TailKind::Long || m_s.tail == TailKind::Tufted || sp == SpeciesId::MuleDeer) && t > 0.8f)
                col = m_s.pattern == Pattern::Rosettes && lum(m_s.coat.back) > 0.6f ? m_s.mark : glm::vec3(0.06f, 0.05f, 0.04f);
            if (m_s.tail == TailKind::Horse || (m_s.tail == TailKind::Tufted && m_s.mane == Mane::Ridge && t > 0.3f))
                col = m_s.mark.r + m_s.mark.g > 0.02f ? m_s.mark : c.tailTop;
            if (sp == SpeciesId::Skunk)
                col = up > 0.0f ? glm::vec3(0.9f) : glm::vec3(0.05f);
            break;
        }
        case Part::Leg: {
            const float top = std::max(m_sk.joint(part.bones[1]).y, 0.01f);
            const float t = p.y / top;
            col = glm::mix(c.legs, shade(c.back, c.side, c.belly), smooth01((t - 0.35f) / 0.45f));
            if ((sp == SpeciesId::Whitetail) && t < 0.12f)
                col = glm::mix(col, glm::vec3(0.9f), 0.5f);
            if (m_s.sprawl)
                col = shade(c.back, c.side, c.belly);
            break;
        }
        case Part::Hoof:
            if (m_s.feet == Feet::Pad)
                col = glm::mix(c.legs, glm::vec3(0.75f, 0.72f, 0.66f), 0.35f);
            else if (m_s.feet == Feet::Claw)
                col = v.color.r < 0.99f ? v.color : c.legs * 0.8f;
            else if (m_s.feet == Feet::Paw)
                col = c.legs * 0.6f;
            else
                col = glm::vec3(0.07f, 0.06f, 0.05f);
            if (m_s.feet == Feet::Claw)
                col = c.legs * 0.75f;
            break;
        case Part::Antler: col = v.color; break;
        case Part::Tusk: col = v.color.r < 0.99f ? v.color : kIvory(); break;
        case Part::Muzzle: col = c.muzzle; break;
        case Part::Trunk: col = glm::mix(c.side, c.muzzle, 0.5f); break;
        case Part::Shell: {
            // Plates: big scutes with darker seams.
            float d1, d2;
            uint32_t id;
            cells(p, 0.09f * m_sk.size(), 77u, d1, d2, id);
            col = up < -0.2f ? c.belly : c.back * (0.85f + 0.3f * float(id & 255u) / 255.0f);
            if (d2 - d1 < 0.1f)
                col *= 0.5f;
            break;
        }
        case Part::Quill: col = v.color; break;
        }
        col = pattern(part, p, n, col);
        col = babyMarks(part, p, n, col);
        const AnimalLook& look = m_sk.look();
        if (part.part != Part::Eye && part.part != Part::Nose && part.part != Part::Hoof && part.part != Part::Antler &&
            part.part != Part::Tusk && part.part != Part::Quill) {
            if (look.albino)
                col = glm::mix(glm::vec3(0.93f, 0.92f, 0.88f), col, 0.08f);
            col *= look.tint;
            // Hair-to-hair variation (or scale-to-scale), so the coat isn't a flat colour.
            const float n1 = hash01(uint32_t(index) * 2654435761u + look.seed);
            col *= 1.0f + (n1 - 0.5f) * 2.0f * c.speckle;
        }
        return glm::clamp(col, glm::vec3(0.0f), glm::vec3(1.0f));
    }

    redline::SkinnedMeshData finish()
    {
        // Everything not claimed by a part (the quills) belongs to the body.
        {
            size_t claimed = 0;
            for (const PartRange& r : m_parts)
                claimed = std::max(claimed, r.last);
            (void)claimed;
        }
        redline::SkinnedMeshData out;
        out.bindPose = std::move(m_mb.data());
        auto& verts = out.bindPose.vertices;
        // Vertices outside every part range (quills) get a part of their own.
        std::vector<int> owner(verts.size(), -1);
        for (size_t pi = 0; pi < m_parts.size(); ++pi)
            for (size_t i = m_parts[pi].first; i < m_parts[pi].last && i < verts.size(); ++i)
                owner[i] = int(pi);
        {
            size_t i = 0;
            while (i < verts.size()) {
                if (owner[i] >= 0) {
                    ++i;
                    continue;
                }
                size_t j = i;
                while (j < verts.size() && owner[j] < 0)
                    ++j;
                m_parts.push_back({i, j, Part::Quill, {Pelvis, Chest, Neck}});
                for (size_t q = i; q < j; ++q)
                    owner[q] = int(m_parts.size() - 1);
                i = j;
            }
        }
        out.weights.resize(verts.size());
        out.inverseBind.resize(AnimalBoneCount);
        for (int b = 0; b < AnimalBoneCount; ++b) {
            glm::mat4 m(1.0f);
            m[3] = glm::vec4(-m_sk.joint(b), 1.0f);
            out.inverseBind[size_t(b)] = m;
        }
        m_furRadius.assign(verts.size(), 0.0f);
        m_furBase = verts.data();
        for (const PartRange& part : m_parts) {
            FurFrame frame = furFrame(part);
            if (frame.fur)
                furSlices(frame, verts, part.first, part.last);
            glm::vec3 eyeCentre(0.0f);
            float eyeRadius = 0.01f;
            if (part.part == Part::Eye && part.last > part.first) {
                for (size_t i = part.first; i < part.last; ++i)
                    eyeCentre += verts[i].position;
                eyeCentre /= float(part.last - part.first);
                for (size_t i = part.first; i < part.last; ++i)
                    eyeRadius = std::max(eyeRadius, glm::length(verts[i].position - eyeCentre));
            }
            for (size_t i = part.first; i < part.last; ++i) {
                redline::Vertex& v = verts[i];
                v.color = colourAt(part, v, i);
                v.material = float(Material::Plain);
                furCoat(part, frame, v);
                if (part.part == Part::Eye)
                    eyeSurface(eyeCentre, eyeRadius, v);
                else if (part.part == Part::Nose && !m_s.scaly && !m_s.trunk) {
                    v.material = float(Material::Blood); // a wet, glossy nose (Blood = the colour, wet sheen)
                    v.uv = {0.25f, 0.0f};
                    v.layer = -1.0f;
                }
                // Skin weights: the nearest of the part's bones, blended smoothly.
                std::array<std::pair<float, int>, 8> cand{};
                size_t nc = 0;
                for (int b : part.bones) {
                    if (nc >= cand.size())
                        break;
                    float dist = segmentDistance(v.position, m_sk.joint(b), m_sk.end(b));
                    // Bones of the body are fat: measure from their surface.
                    dist = std::max(0.0f, dist - m_sk.radius(b) * 0.5f) + 0.01f * m_sk.size();
                    cand[nc++] = {dist, b};
                }
                for (size_t a = 1; a < nc; ++a) // insertion sort: a handful at most
                    for (size_t c = a; c > 0 && cand[c].first < cand[c - 1].first; --c)
                        std::swap(cand[c], cand[c - 1]);
                redline::SkinWeights sw;
                float total = 0.0f;
                const size_t use = std::min<size_t>(nc, 3);
                for (size_t c = 0; c < use; ++c) {
                    const float wgt = 1.0f / std::pow(cand[c].first, 3.0f);
                    sw.bone[c] = uint8_t(cand[c].second);
                    sw.weight[c] = wgt;
                    total += wgt;
                }
                for (size_t c = 0; c < use; ++c)
                    sw.weight[c] /= total;
                // Rigid parts follow one bone exactly.
                if (part.part == Part::Hoof || part.part == Part::Antler || part.part == Part::Eye || part.part == Part::Ear ||
                    part.part == Part::Nose || part.part == Part::Tusk || part.part == Part::Head || part.part == Part::Trunk) {
                    sw = {};
                    sw.bone[0] = uint8_t(part.bones[0]);
                    sw.weight[0] = 1.0f;
                }
                out.weights[i] = sw;
            }
        }
        smoothPackWeights(out);
        furSeam(out);
        return out;
    }

    // Where a ring's hair grid comes round underneath, v jumps from +pi r to -pi r: a
    // triangle across the jump would squeeze the whole grid into itself. Those triangles
    // get their own copies of the far-side corners, carried on round past +pi instead.
    void furSeam(redline::SkinnedMeshData& out) const
    {
        auto& verts = out.bindPose.vertices;
        auto& idx = out.bindPose.indices;
        const size_t original = verts.size();
        std::vector<int64_t> copyOf(original, -1);
        const float kPi = 3.14159265f;
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            float lo = 1e9f, hi = -1e9f;
            bool furred = true;
            for (int k = 0; k < 3; ++k) {
                const size_t i = idx[t + size_t(k)];
                if (i >= original || m_furRadius[i] <= 0.0f) {
                    furred = false;
                    break;
                }
                const float a = verts[i].uv.y / m_furRadius[i];
                lo = std::min(lo, a);
                hi = std::max(hi, a);
            }
            if (!furred || hi - lo < kPi)
                continue;
            for (int k = 0; k < 3; ++k) {
                const size_t i = idx[t + size_t(k)];
                if (verts[i].uv.y >= 0.0f)
                    continue;
                if (copyOf[i] < 0) {
                    redline::Vertex v = verts[i];
                    v.uv.y += 2.0f * kPi * m_furRadius[i];
                    copyOf[i] = int64_t(verts.size());
                    verts.push_back(v);
                    out.weights.push_back(out.weights[i]);
                }
                idx[t + size_t(k)] = uint32_t(copyOf[i]);
            }
        }
    }

    // Fur (wildlife W1): which parts grow hair, how long, and which way it lies. Each part
    // gets its own surface coordinates in metres (uv): u runs the way the hair lies (back
    // along the body toward the tail, down the neck from the head, nose to ears on the face,
    // down the legs, out along the tail), v round the part (its seam underneath, out of sight).
    struct FurFrame {
        bool fur = false;
        float scale = 0.0f;              // share of the species' coat length
        glm::vec3 origin{0.0f}, axis{0.0f, 0.0f, -1.0f}, up{0.0f, 1.0f, 0.0f}, side{1.0f, 0.0f, 0.0f};
        bool leg = false;
        // The flesh's middle in slices along the axis (every sliceStep metres from sliceStart).
        std::vector<glm::vec3> sliceCentre;
        float sliceStart = 0.0f, sliceStep = 0.02f;
    };

    void furSlices(FurFrame& f, const std::vector<redline::Vertex>& verts, size_t first, size_t last) const
    {
        if (last <= first)
            return;
        float lo = 1e9f, hi = -1e9f;
        for (size_t i = first; i < last; ++i) {
            const float u = glm::dot(verts[i].position - f.origin, f.axis);
            lo = std::min(lo, u);
            hi = std::max(hi, u);
        }
        f.sliceStep = std::max(0.01f, (hi - lo) / 48.0f);
        f.sliceStart = lo;
        const size_t n = size_t((hi - lo) / f.sliceStep) + 1;
        std::vector<glm::vec3> sum(n, glm::vec3(0.0f));
        std::vector<float> count(n, 0.0f);
        for (size_t i = first; i < last; ++i) {
            const float u = glm::dot(verts[i].position - f.origin, f.axis);
            const size_t k = std::min(n - 1, size_t((u - lo) / f.sliceStep));
            sum[k] += verts[i].position;
            count[k] += 1.0f;
        }
        f.sliceCentre.assign(n, f.origin);
        glm::vec3 lastGood = f.origin;
        bool any = false;
        for (size_t k = 0; k < n; ++k)
            if (count[k] > 0.0f) {
                lastGood = sum[k] / count[k];
                any = true;
                f.sliceCentre[k] = lastGood;
            } else {
                f.sliceCentre[k] = any ? lastGood : f.origin;
            }
        // Empty slices before the first filled one take its centre.
        for (size_t k = n; k-- > 0;)
            if (count[k] > 0.0f)
                lastGood = f.sliceCentre[k];
            else if (k + 1 < n && count[k + 1] <= 0.0f && !any)
                f.sliceCentre[k] = lastGood;
    }

    FurFrame furFrame(const PartRange& part) const
    {
        FurFrame f;
        if (m_s.furLength <= 0.0f || m_s.scaly || m_s.shell)
            return f;
        auto dirOf = [](glm::vec3 d, glm::vec3 fallback) {
            const float l = glm::length(d);
            return l > 1e-4f ? d / l : fallback;
        };
        switch (part.part) {
        case Part::Body:
            f.scale = 1.0f;
            f.origin = m_sk.joint(Chest);
            f.axis = dirOf(m_sk.joint(Pelvis) - m_sk.joint(Chest), {0, 0, -1}); // toward the tail
            break;
        case Part::Mane:
            f.scale = m_s.mane == Mane::Lion ? 3.0f : m_s.mane == Mane::Beard ? 2.2f : 1.8f;
            [[fallthrough]];
        case Part::Neck:
            if (part.part == Part::Neck)
                f.scale = 1.0f;
            f.origin = m_sk.end(Neck);
            f.axis = dirOf(m_sk.joint(Neck) - m_sk.end(Neck), {0, -0.5f, -0.86f}); // down from the head
            break;
        case Part::Head:
        case Part::Muzzle:
            f.scale = part.part == Part::Muzzle ? 0.16f : 0.32f;
            f.origin = m_sk.end(Head);
            f.axis = dirOf(m_sk.joint(Head) - m_sk.end(Head), {0, 0, -1}); // nose to ears
            break;
        case Part::Ear:
            f.scale = m_s.ears == Ears::Tufted ? 0.55f : 0.32f;
            f.origin = m_sk.end(Head);
            f.axis = {0.0f, 1.0f, 0.0f};
            break;
        case Part::Tail:
            switch (m_s.tail) {
            case TailKind::Bushy: f.scale = 1.6f; break;
            case TailKind::Cotton: f.scale = 1.3f; break;
            case TailKind::Horse: f.scale = 1.4f; break;
            case TailKind::Flag: case TailKind::Stub: f.scale = 1.0f; break;
            case TailKind::Long: case TailKind::Thick: f.scale = 0.7f; break;
            case TailKind::Tufted: f.scale = 0.45f; break;
            case TailKind::Thin: case TailKind::Flat: f.scale = 0.0f; break;
            }
            f.origin = m_sk.joint(Tail);
            f.axis = dirOf(m_sk.end(Tail) - m_sk.joint(Tail), {0, -0.3f, -0.95f});
            break;
        case Part::Leg:
            f.scale = 1.0f; // tapered by height below (short on the shins)
            f.leg = true;
            f.origin = m_sk.joint(part.bones.size() > 1 ? part.bones[1] : Pelvis);
            f.axis = {0.0f, -1.0f, 0.0f};
            break;
        default:
            return f; // hooves, horns, eyes, nose, tusks, a trunk, a shell, quills: no hair
        }
        f.fur = f.scale > 0.0f;
        // A frame round the axis whose angle wraps underneath (the seam out of sight).
        glm::vec3 up = std::abs(f.axis.y) > 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        f.up = glm::normalize(up - f.axis * glm::dot(up, f.axis));
        f.side = glm::cross(f.axis, f.up);
        return f;
    }

    // A real eye (wildlife W1): wet and mirror-bright, its iris the species' own colour (uv:
    // where the point sits on the eyeball, across and up, in eyeball radii, looking out to
    // the side of the head). Deer, elk and their kin show almost all dark iris; dogs, foxes
    // and wolves amber; cats yellow-green; reptiles gold.
    void eyeSurface(const glm::vec3& centre, float radius, redline::Vertex& v) const
    {
        const float side = centre.x >= 0.0f ? 1.0f : -1.0f;
        const glm::vec3 out = glm::normalize(glm::vec3(side, 0.25f, 0.35f));
        const glm::vec3 up = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) - out * out.y);
        const glm::vec3 across = glm::cross(up, out);
        const glm::vec3 d = (v.position - centre) / std::max(radius, 1e-4f);
        const SpeciesId sp = m_sk.look().species;
        glm::vec3 iris(0.11f, 0.06f, 0.035f); // dark brown
        float size = 1.6f;                    // hoofed animals: the iris fills the eye
        if (m_s.sprawl || m_s.scaly)
            iris = glm::vec3(0.62f, 0.52f, 0.16f), size = 1.25f;
        else if (m_s.feline)
            iris = glm::vec3(0.55f, 0.52f, 0.2f), size = 1.3f;
        else if (m_s.canid || sp == SpeciesId::RedFox || sp == SpeciesId::GrayFox || sp == SpeciesId::Coyote)
            iris = glm::vec3(0.62f, 0.4f, 0.12f), size = 1.3f;
        else if (m_s.feet == Feet::Paw || m_s.feet == Feet::Claw)
            iris = glm::vec3(0.16f, 0.09f, 0.05f), size = 1.45f;
        v.material = float(Material::Eye);
        v.uv = glm::vec2(glm::dot(d, across), glm::dot(d, up)) / size;
        if (glm::dot(d, out) < 0.0f) // the back of the eyeball (inside the head): all pupil-dark
            v.uv = glm::vec2(0.0f);
        v.color = iris;
        v.layer = -1.0f;
    }

    void furCoat(const PartRange& part, const FurFrame& f, redline::Vertex& v) const
    {
        (void)part;
        if (!f.fur)
            return;
        float scale = f.scale;
        if (f.leg) // long on the upper leg, short and sleek on the shin and pastern
            scale *= glm::mix(0.22f, 0.75f, std::clamp(v.position.y / std::max(m_sk.height(), 0.05f) * 1.3f - 0.15f, 0.0f, 1.0f));
        const float length = m_s.furLength * m_sk.size() * scale;
        if (length < 0.004f)
            return; // too short to show as hair: sleek coat
        const glm::vec3 d = v.position - f.origin;
        const float u = glm::dot(d, f.axis);
        // Round the part's own middle at this point along it (the bone can run off to one
        // side of the flesh: a neck's along its top), so the hair grid is even all round.
        glm::vec3 centre = f.origin + f.axis * u;
        if (!f.sliceCentre.empty()) {
            const float x = std::clamp((u - f.sliceStart) / f.sliceStep, 0.0f, float(f.sliceCentre.size() - 1));
            const size_t i0 = size_t(x), i1 = std::min(i0 + 1, f.sliceCentre.size() - 1);
            centre = glm::mix(f.sliceCentre[i0], f.sliceCentre[i1], x - float(i0));
            centre -= f.axis * glm::dot(centre - (f.origin + f.axis * u), f.axis);
        }
        const glm::vec3 across = v.position - centre;
        const float r = std::max(glm::length(across), 0.01f);
        // Round from the top (0 on top, +-pi underneath, where furSeam() splits the triangles
        // that straddle the jump so none of them squeezes the whole way round into a streak).
        const float angle = std::atan2(glm::dot(across, f.side), glm::dot(across, f.up));
        v.material = float(Material::Fur);
        v.uv = {u, angle * r};
        m_furRadius[&v - m_furBase] = r;
        v.layer = redline::furLayer(std::min(length, 0.4f));
    }

    // A tiny PCG for antler variety (no dependency on the game's Random.h layout).
    class Random {
    public:
        explicit Random(uint32_t seed) : m_state(seed * 747796405u + 2891336453u) {}
        float range(float lo, float hi)
        {
            m_state = m_state * 747796405u + 2891336453u;
            uint32_t w = ((m_state >> ((m_state >> 28u) + 4u)) ^ m_state) * 277803737u;
            w = (w >> 22u) ^ w;
            return lo + (hi - lo) * float(w & 0xffffffu) / 16777216.0f;
        }

    private:
        uint32_t m_state;
    };

    const AnimalSkeleton& m_sk;
    const SpeciesInfo& m_s;
    bool m_detailed;
    // Fur seams: each furred vertex's distance round from its part's middle (0 = no fur).
    mutable std::vector<float> m_furRadius;
    const redline::Vertex* m_furBase = nullptr;
    MeshBuilder m_mb;
    size_t m_start = 0;
    std::vector<PartRange> m_parts;
    size_t m_packFirst = 0;
    const std::vector<int>* m_packWeld = nullptr;
    float m_skullW = 0.1f, m_skullH = 0.1f;
};

} // namespace

redline::SkinnedMeshData buildAnimalMesh(const AnimalSkeleton& skeleton, bool detailed)
{
    BodyBuilder b(skeleton, detailed);
    return b.build();
}

std::string animalGuide(const AnimalSkeleton& skeleton)
{
    BodyBuilder b(skeleton, true);
    return b.guide();
}

} // namespace sandbox::wildlife
