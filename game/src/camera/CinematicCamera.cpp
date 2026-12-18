#include "camera/CinematicCamera.h"

#include <redline/physics/PhysicsWorld.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sandbox {
namespace {

constexpr float kSensorHeight = 14.0f; // mm, Super 35 at 16:9 (24.9 x 14)
constexpr float kSensorWidth = 24.9f;
constexpr float kPi = 3.14159265f;
const glm::vec3 kUp{0.0f, 1.0f, 0.0f};

// How each rig moves (research doc, "Film grammar" and "The math"):
// springs for where the camera goes and where it points (omega rad/s, zeta
// damping; under 1 overshoots like an operator catching a fast subject), and
// three octaves of smooth shake in degrees (breathing, sway, hand jitter or
// road buzz). Starting values, tuned by eye.
struct RigFeel {
    float posOmega, posZeta, aimOmega, aimZeta;
    float amp[3];  // degrees (pitch and yaw; roll gets rollScale of it)
    float freq[3]; // Hz
    float rollScale;
    float pivot;   // metres behind the lens the camera turns about (the operator's head)
};
constexpr RigFeel kRigs[] = {
    /* Handheld  */ {5.0f, 0.75f, 6.0f, 0.70f, {0.35f, 0.25f, 0.05f}, {0.25f, 1.1f, 7.0f}, 0.5f, 0.30f},
    /* Steadicam */ {2.2f, 0.90f, 2.8f, 0.90f, {0.12f, 0.06f, 0.00f}, {0.20f, 0.7f, 5.0f}, 0.4f, 0.20f},
    /* Dolly     */ {1.6f, 1.00f, 2.2f, 1.00f, {0.00f, 0.02f, 0.00f}, {0.30f, 0.5f, 4.0f}, 0.2f, 0.10f},
    /* Crane     */ {1.2f, 1.00f, 1.6f, 1.00f, {0.05f, 0.03f, 0.00f}, {0.15f, 0.5f, 3.0f}, 0.3f, 0.10f},
    /* Mount     */ {40.0f, 1.00f, 40.0f, 1.00f, {0.00f, 0.15f, 0.06f}, {0.50f, 1.6f, 17.0f}, 0.6f, 0.05f},
    /* Tripod    */ {40.0f, 1.00f, 3.0f, 1.00f, {0.00f, 0.00f, 0.00f}, {0.10f, 0.1f, 1.0f}, 0.0f, 0.00f},
};

float smooth01(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Smooth 1-D noise for the shake: two sines at a non-repeating ratio.
float wave(float t, float hz, float phase)
{
    return 0.62f * std::sin(2.0f * kPi * hz * t + phase) + 0.38f * std::sin(2.0f * kPi * hz * 1.73f * t + 2.1f * phase + 1.0f);
}

glm::vec3 flat(glm::vec3 v)
{
    v.y = 0.0f;
    return v;
}

glm::vec3 facing(const cam::Subject& s) { return {std::sin(s.yaw), 0.0f, std::cos(s.yaw)}; }
// To the right of someone facing `f` (y up).
glm::vec3 rightOf(const glm::vec3& f) { return glm::normalize(glm::cross(f, kUp)); }

// The normal of the line between two people, the same whichever is `a`
// (so both close shots stay on one side of it).
glm::vec3 lineNormal(const cam::Subject& a, const cam::Subject& b)
{
    const bool aFirst = a.feet.x < b.feet.x || (a.feet.x == b.feet.x && a.feet.z <= b.feet.z);
    const glm::vec3 d = flat(aFirst ? b.feet - a.feet : a.feet - b.feet);
    if (glm::length(d) < 0.01f)
        return rightOf(facing(a));
    const glm::vec3 n = glm::cross(kUp, glm::normalize(d));
    return glm::normalize(n);
}

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

} // namespace

float CinematicCamera::fovForLens(float mm) { return glm::degrees(2.0f * std::atan(kSensorHeight / (2.0f * std::max(mm, 1.0f)))); }

float CinematicCamera::lensForFov(float fov)
{
    return kSensorHeight / (2.0f * std::tan(glm::radians(std::clamp(fov, 1.0f, 170.0f)) * 0.5f));
}

void CinematicCamera::Spring::step(const glm::vec3& target, float omega, float zeta, float dt)
{
    // x'' = w^2 (target - x) - 2 z w x', semi-implicit Euler in small steps (stable at any frame rate).
    const int n = std::max(1, int(std::ceil(dt * 240.0f)));
    const float h = dt / float(n);
    for (int i = 0; i < n; ++i) {
        v += (omega * omega * (target - x) - 2.0f * zeta * omega * v) * h;
        x += v * h;
    }
}

void CinematicCamera::reset()
{
    const float shake = shakeScale;
    *this = CinematicCamera();
    shakeScale = shake;
}

void CinematicCamera::pickSide(const cam::ShotFrame& f, const redline::physics::PhysicsWorld* physics)
{
    // Pick the side of the line with room for the camera (prefer +1).
    m_side = 1.0f;
    if (!physics || !f.a.valid)
        return;
    const glm::vec3 mid = f.b.valid ? (f.a.head() + f.b.head()) * 0.5f : f.a.head();
    const glm::vec3 n = f.b.valid ? lineNormal(f.a, f.b) : rightOf(facing(f.a));
    const auto room = [&](float s) {
        const redline::physics::RayHit h = physics->castRay(mid, mid + n * (3.5f * s), true);
        return h.hit ? h.fraction : 1.0f;
    };
    const float plus = room(1.0f), minus = room(-1.0f);
    if (plus < 0.6f && minus > plus)
        m_side = -1.0f;
}

bool CinematicCamera::compose(const cam::ShotFrame& f, glm::vec3& eye, glm::vec3& aim, glm::vec3& anchor) const
{
    const cam::ShotSpec& s = f.spec;
    const cam::Subject& a = f.a;
    const float mm = std::clamp(s.mm, 8.0f, 600.0f);
    const float progress = smooth01(s.length > 0.0f ? f.age / s.length : 1.0f);
    anchor = a.valid ? a.feet : glm::vec3(0.0f);
    const glm::vec3 fa = a.valid ? facing(a) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 ra = rightOf(fa);
    // How far back to stand so `frameH` metres of the subject fill the frame's height.
    const auto distFor = [&](float frameH) { return mm * frameH / kSensorHeight; };

    switch (s.kind) {
    case cam::ShotKind::Play: return false;
    case cam::ShotKind::Wide: {
        const cam::Subject& target = f.look.valid ? f.look : a;
        if (!target.valid && !f.hasFrom)
            return false;
        aim = target.valid ? target.head() - glm::vec3(0.0f, 0.2f, 0.0f) : f.from + glm::vec3(0.0f, 0.0f, 1.0f);
        if (f.hasFrom) {
            eye = f.from;
            anchor = glm::vec3(0.0f);
        } else {
            const float yawOff = glm::radians(40.0f) * m_side;
            const glm::vec3 dir = glm::normalize(fa * std::cos(yawOff) + ra * std::sin(yawOff));
            eye = target.head() + dir * std::max(5.0f, distFor(3.5f)) + kUp * 0.4f;
        }
        eye.y += s.rise * progress;
        const glm::vec3 toward = aim - eye;
        if (glm::length(toward) > 0.5f)
            eye += glm::normalize(toward) * std::min(s.push * progress, glm::length(toward) - 0.5f);
        return true;
    }
    case cam::ShotKind::Two:
        if (a.valid && f.b.valid) {
            const glm::vec3 mid = (a.head() + f.b.head()) * 0.5f;
            const float sep = glm::length(flat(f.b.feet - a.feet));
            const float d = std::max(1.8f, mm * (sep + 1.6f) / kSensorWidth);
            eye = mid + lineNormal(a, f.b) * (m_side * d) + kUp * 0.05f;
            aim = mid - glm::vec3(0.0f, 0.15f, 0.0f);
            anchor = (a.feet + f.b.feet) * 0.5f;
            return true;
        }
        [[fallthrough]];
    case cam::ShotKind::Single: {
        if (!a.valid)
            return false;
        const float d = std::clamp(distFor(mm >= 70.0f ? 0.45f : 0.75f), 0.9f, 12.0f);
        if (f.b.valid && glm::length(flat(f.b.feet - a.feet)) > 0.3f) {
            // Over b's shoulder, on this scene's side of the line.
            const glm::vec3 toB = glm::normalize(flat(f.b.feet - a.feet));
            eye = a.head() + toB * d + lineNormal(a, f.b) * (m_side * 0.5f);
            eye.y = std::min(a.head().y, f.b.head().y) - 0.05f;
        } else {
            const float yawOff = glm::radians(25.0f) * m_side;
            const glm::vec3 dir = glm::normalize(fa * std::cos(yawOff) + ra * std::sin(yawOff));
            eye = a.head() + dir * d - kUp * 0.05f;
        }
        aim = a.head() - glm::vec3(0.0f, 0.08f, 0.0f);
        return true;
    }
    case cam::ShotKind::Follow: {
        if (!a.valid)
            return false;
        const glm::vec3 lead = a.velocity * 0.15f;
        if (a.car) {
            if (std::abs(s.side) < 0.5f) {
                eye = a.feet - fa * 7.5f + kUp * 1.7f;
                aim = a.feet + fa * 4.0f + kUp * 0.8f + lead;
            } else { // a tracking car beside it
                eye = a.feet + ra * (s.side * 5.5f) + fa * 1.0f + kUp * 0.9f;
                aim = a.feet + kUp * 0.7f + fa * 0.6f + lead;
            }
        } else {
            const float d = std::clamp(distFor(1.7f), 1.5f, 8.0f);
            eye = a.head() - fa * d + ra * (m_side * 0.4f) + kUp * 0.1f;
            aim = a.head() + fa * 2.0f - kUp * 0.2f + lead;
        }
        return true;
    }
    case cam::ShotKind::Mount: {
        if (!a.valid)
            return false;
        const glm::vec3 seat = a.feet + kUp * 1.0f - ra * 0.37f - fa * 0.1f; // the driver (left-hand drive)
        switch (s.mount) {
        case cam::MountPoint::Hood:
            eye = a.feet + fa * 0.9f + kUp * 1.35f;
            aim = seat + kUp * 0.1f;
            break;
        case cam::MountPoint::Door:
            eye = seat - ra * 1.3f + fa * 0.6f + kUp * 0.1f;
            aim = seat + kUp * 0.1f;
            break;
        case cam::MountPoint::Bumper:
            eye = a.feet + fa * 2.4f + kUp * 0.45f;
            aim = a.feet + fa * 20.0f + kUp * 0.6f;
            break;
        }
        return true;
    }
    case cam::ShotKind::Long: {
        if (!a.valid)
            return false;
        const float side = s.side != 0.0f ? s.side : m_side; // (the driving camera keeps its own side)
        eye = f.hasFrom ? f.from : a.head() - fa * 60.0f + ra * (30.0f * side) + kUp * 4.0f;
        if (f.hasFrom)
            anchor = glm::vec3(0.0f);
        aim = (f.look.valid ? f.look : a).head() - glm::vec3(0.0f, 0.2f, 0.0f);
        return true;
    }
    case cam::ShotKind::Pov: {
        if (!a.valid)
            return false;
        eye = a.head() + fa * 0.12f;
        aim = f.look.valid ? f.look.head() : a.head() + fa * 10.0f;
        return true;
    }
    }
    return false;
}

void CinematicCamera::update(const cam::ShotFrame* frame, float dt, const redline::physics::PhysicsWorld* physics,
                             const glm::vec3& gamePosition, const glm::vec3& gameForward, float gameFovY)
{
    dt = std::clamp(dt, 0.0f, 0.1f);
    m_time += dt;
    const Pose game{gamePosition, glm::length(gameForward) > 0.0f ? glm::normalize(gameForward) : glm::vec3(0, 0, -1), gameFovY};
    const Pose current{m_position, m_forward, m_fovY};

    glm::vec3 eye, aim, anchor;
    bool want = false;
    if (frame && frame->spec.kind != cam::ShotKind::Play) {
        if (frame->scene != m_scene || !m_have) {
            if (frame->scene != m_scene)
                pickSide(*frame, physics);
            m_scene = frame->scene;
        }
        want = compose(*frame, eye, aim, anchor);
    }

    float targetCut = 0.0f;
    if (want) {
        const cam::ShotSpec& s = frame->spec;
        const RigFeel& rig = kRigs[std::clamp(int(s.rig), 0, int(std::size(kRigs)) - 1)];
        m_wantEye = eye;
        m_wantAim = aim;
        if (!m_have || frame->serial != m_serial) {
            // A new shot: a cut (the operator is already framed up) or a blend from where we are.
            const bool fromGame = !m_have && m_weight <= 0.0f;
            m_from = fromGame ? game : current;
            m_blendTime = s.blend;
            m_blend = 0.0f;
            m_eye.x = eye - anchor;
            m_eye.v = glm::vec3(0.0f);
            m_aim.x = aim - anchor;
            m_aim.v = glm::vec3(0.0f);
            const uint32_t h = hash(frame->serial * 2654435761u + frame->scene);
            m_lateTimer = 0.0f;
            if (s.late) {
                // The operator was framed on the wrong spot and finds the subject a beat late.
                const glm::vec3 side = rightOf(glm::length(flat(aim - eye)) > 0.01f ? glm::normalize(flat(aim - eye)) : glm::vec3(0, 0, 1));
                m_aim.x += side * ((h & 1u) ? 0.9f : -0.9f) + kUp * 0.2f;
                m_lateTimer = 0.25f;
            }
            m_focusOvershoot = (h % 100u) < 15u ? 1.0f : 0.0f; // now and then the focus puller overshoots
            const cam::Subject& fs = frame->focus.valid ? frame->focus : frame->a;
            m_focusPos = fs.valid ? glm::length(fs.head() - eye) : glm::length(aim - eye);
            if (m_focusOvershoot > 0.0f)
                m_focusPos *= 0.92f;
            m_focusVel = 0.0f;
            m_have = true;
            m_returning = false;
            m_serial = frame->serial;
        }

        // The operator follows.
        if (m_lateTimer > 0.0f)
            m_lateTimer -= dt;
        else
            m_eye.step(eye - anchor, rig.posOmega, rig.posZeta, dt);
        m_aim.step(aim - anchor, rig.aimOmega, rig.aimZeta, dt);
        glm::vec3 p = anchor + m_eye.x;
        const glm::vec3 a = anchor + m_aim.x;

        // Never inside a wall: pull in along the line from what we look at.
        if (physics && s.kind != cam::ShotKind::Mount && s.kind != cam::ShotKind::Pov) {
            const glm::vec3 d = p - a;
            const float len = glm::length(d);
            if (len > 0.3f) {
                const redline::physics::RayHit h = physics->castRay(a, p, true);
                if (h.hit)
                    p = a + d * std::max(h.fraction - 0.25f / len, 0.05f);
            }
        }

        glm::vec3 fwd = glm::length(a - p) > 1e-3f ? glm::normalize(a - p) : glm::vec3(0, 0, -1);
        if (std::abs(fwd.y) > 0.995f)
            fwd = glm::normalize(fwd + glm::vec3(0.0f, 0.0f, 0.01f));
        const glm::vec3 right = rightOf(fwd);
        const glm::vec3 upv = glm::cross(right, fwd);

        // The rig's shake: turns about the operator's head.
        float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
        for (int o = 0; o < 3; ++o) {
            const float amp = rig.amp[o] * shakeScale, hz = rig.freq[o];
            if (amp <= 0.0f)
                continue;
            yaw += amp * wave(m_time, hz, 0.7f + 2.7f * float(o));
            pitch += amp * wave(m_time, hz * 0.93f, 2.6f + 2.7f * float(o));
            roll += amp * rig.rollScale * wave(m_time, hz * 0.81f, 4.5f + 2.7f * float(o));
        }
        const float yr = glm::radians(yaw), pr = glm::radians(pitch), rr = glm::radians(roll);
        const glm::vec3 shookFwd = glm::normalize(fwd + right * std::tan(yr) + upv * std::tan(pr));
        p += right * (yr * rig.pivot) + upv * (pr * rig.pivot);
        const glm::vec3 r2 = rightOf(shookFwd);
        const glm::vec3 u2 = glm::cross(r2, shookFwd);
        const glm::vec3 shookUp = glm::normalize(u2 * std::cos(rr) + r2 * std::sin(rr));

        m_mm = s.mm;
        m_shotPose = {p, shookFwd, fovForLens(s.mm)};

        // Focus: the focus puller keeps the subject's eyes sharp.
        {
            const cam::Subject& fs = frame->focus.valid ? frame->focus : frame->a;
            const float want = fs.valid ? glm::length(fs.head() - p) : glm::length(a - p);
            const float omega = 6.0f, zeta = m_focusOvershoot > 0.0f ? 0.5f : 1.0f;
            const int n = std::max(1, int(std::ceil(dt * 240.0f)));
            for (int i = 0; i < n; ++i) {
                const float h = dt / float(n);
                m_focusVel += (omega * omega * (want - m_focusPos) - 2.0f * zeta * omega * m_focusVel) * h;
                m_focusPos += m_focusVel * h;
            }
            m_focusPos = std::max(m_focusPos, 0.3f);
        }

        // The blend into this shot (none on a cut).
        float t = 1.0f;
        if (m_blendTime > 0.0f && m_blend < m_blendTime) {
            m_blend += dt;
            t = smooth01(m_blend / m_blendTime);
        }
        m_position = glm::mix(m_from.position, m_shotPose.position, t);
        m_forward = glm::normalize(glm::mix(m_from.forward, m_shotPose.forward, t));
        m_fovY = glm::mix(m_from.fov, m_shotPose.fov, t);
        m_up = glm::normalize(glm::mix(kUp, shookUp, t));
        m_weight = 1.0f;

        // Depth of field from the lens: the thin-lens blur of something infinitely far.
        const float f = std::clamp(s.mm, 8.0f, 600.0f) / 1000.0f;
        const float stop = s.fstop > 0.0f ? s.fstop : s.mm >= 50.0f ? 2.0f : s.mm >= 35.0f ? 2.8f : 4.0f;
        const float focus = std::max(m_focusPos, f * 2.0f);
        const float coc = f * f / (stop * (focus - f)); // metres on the sensor
        m_focus = focus;
        m_blur = std::min(coc / (kSensorHeight / 1000.0f) * 1080.0f, 8.0f) * t;
        targetCut = frame->cutscene ? 1.0f : 0.0f;
    } else {
        if (m_have) {
            // The shot's over: back to the playable camera (a cut unless `shot play blend S`).
            m_have = false;
            m_returning = true;
            m_from = current;
            m_blendTime = frame && frame->spec.kind == cam::ShotKind::Play ? frame->spec.blend : 0.0f;
            m_blend = 0.0f;
        }
        if (m_returning) {
            float t = 1.0f;
            if (m_blendTime > 0.0f) {
                m_blend += dt;
                t = smooth01(m_blend / m_blendTime);
            }
            m_position = glm::mix(m_from.position, game.position, t);
            m_forward = glm::normalize(glm::mix(m_from.forward, game.forward, t));
            m_fovY = glm::mix(m_from.fov, game.fov, t);
            m_up = glm::normalize(glm::mix(m_up, kUp, t));
            m_blur *= 1.0f - t;
            m_weight = 1.0f - t;
            if (t >= 1.0f) {
                m_returning = false;
                m_weight = 0.0f;
                m_blur = 0.0f;
            }
        } else {
            m_weight = 0.0f;
            m_blur = 0.0f;
        }
        targetCut = frame && frame->cutscene ? 1.0f : 0.0f;
    }
    // Bars and grain ease in and out over ~0.6 s.
    const float step = dt / 0.6f;
    m_cutscene = targetCut > m_cutscene ? std::min(targetCut, m_cutscene + step) : std::max(targetCut, m_cutscene - step);
}

glm::mat4 CinematicCamera::view() const { return glm::lookAt(m_position, m_position + m_forward, m_up); }

glm::mat4 CinematicCamera::projection(float aspect) const
{
    return glm::perspective(glm::radians(m_fovY), aspect, 0.1f, 16000.0f);
}

} // namespace sandbox
