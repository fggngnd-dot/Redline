#include "camera/ActionBeats.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {
namespace {

constexpr float kSensorHeight = 14.0f; // mm (CinematicCamera's lens)
constexpr uint32_t kSerialBase = 0x40000000u; // apart from the missions' shot numbers

int priority(ActionBeats::Kind k)
{
    switch (k) {
    case ActionBeats::Kind::Bleve: return 4;
    case ActionBeats::Kind::Collapse: return 3;
    case ActionBeats::Kind::Ram: return 2;
    case ActionBeats::Kind::Blast: return 1;
    }
    return 0;
}

} // namespace

void ActionBeats::event(Kind kind, const glm::vec3& at, float size)
{
    if (mode == Mode::Off)
        return;
    if (kind == Kind::Blast && size < 3.0f)
        return; // a car tank or a transformer, not a set piece
    if (m_next.set && priority(m_next.kind) > priority(kind))
        return;
    m_next = {true, kind, at, size};
}

void ActionBeats::reset()
{
    m_next = {};
    m_active = false;
    m_cooldown = 0.0f;
}

float ActionBeats::timeScale() const { return m_active && m_age < m_slowFor ? m_slow : 1.0f; }

void ActionBeats::update(float dt, const Context& c)
{
    m_cooldown = std::max(0.0f, m_cooldown - dt);
    if (m_active) {
        m_age += dt;
        m_frame.age = m_age;
        if ((c.skip && m_age > 0.25f) || m_age >= m_length || c.blocked) {
            m_active = false;
            m_cooldown = mode == Mode::Rare ? 60.0f : 20.0f;
        }
        m_next.set = false;
        return;
    }
    if (!m_next.set)
        return;
    const Candidate e = m_next;
    m_next.set = false;
    if (mode == Mode::Off || c.blocked || m_cooldown > 0.0f)
        return;
    const float range = e.kind == Kind::Bleve ? 400.0f : e.kind == Kind::Collapse ? 150.0f : e.kind == Kind::Ram ? 30.0f : 100.0f;
    const float dist = glm::length(e.at - c.player);
    if (dist > range)
        return;
    glm::vec3 fwd = c.cameraForward;
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 toEvent = e.at - c.cameraPosition;
    // Small things behind the camera aren't worth swinging round for.
    if ((e.kind == Kind::Blast || e.kind == Kind::Ram) && glm::dot(glm::normalize(toEvent), c.cameraForward) < -0.2f)
        return;

    cam::ShotFrame& f = m_frame;
    f = cam::ShotFrame{};
    f.spec.kind = cam::ShotKind::Long;
    f.spec.rig = cam::Rig::Handheld;
    cam::Subject look;
    look.valid = true;
    look.feet = e.at;
    float frameH = 6.0f;
    switch (e.kind) {
    case Kind::Collapse: // a wide on a long lens from near the player, tilting with the fall
        look.feet.y -= e.size * 0.3f;
        look.eye = e.size * 0.45f;
        frameH = e.size * 1.5f + 4.0f;
        f.from = c.cameraPosition - fwd * 1.5f + up * 0.6f;
        m_length = 2.6f;
        m_slow = 0.6f;
        m_slowFor = 0.5f;
        break;
    case Kind::Bleve: // low and wide; the operator whips to it
        look.eye = 6.0f;
        frameH = 34.0f;
        f.from = c.cameraPosition - fwd * 1.5f + up * 0.3f;
        f.spec.late = true;
        m_length = 2.2f;
        m_slow = 1.0f;
        m_slowFor = 0.0f;
        break;
    case Kind::Blast:
        look.eye = 1.5f;
        frameH = std::max(e.size * 2.5f, 6.0f);
        f.from = c.cameraPosition - fwd * 1.0f + up * 0.4f;
        f.spec.late = true;
        m_length = 1.6f;
        m_slow = 0.7f;
        m_slowFor = 0.3f;
        break;
    case Kind::Ram: { // low, side on, at the moment of contact
        const glm::vec3 side = glm::normalize(glm::cross(up, fwd));
        look.eye = 0.7f;
        frameH = 4.5f;
        f.from = e.at + side * 6.0f + fwd * 2.0f + up * 0.5f;
        m_length = 1.3f;
        m_slow = 0.4f;
        m_slowFor = 0.35f;
        break;
    }
    }
    const float d = glm::length(look.head() - f.from);
    f.spec.mm = std::clamp(kSensorHeight * d / std::max(frameH, 1.0f), 18.0f, 135.0f);
    f.spec.length = m_length;
    f.a = look;
    f.look = look;
    f.focus = look;
    f.hasFrom = true;
    f.cutscene = false;
    f.serial = kSerialBase + (++m_serial);
    f.scene = kSerialBase + m_serial;
    f.age = 0.0f;
    m_kind = e.kind;
    m_age = 0.0f;
    m_active = true;
    ++m_count;
}

} // namespace sandbox
