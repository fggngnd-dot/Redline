#include "camera/CinematicDriving.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sandbox {
namespace {

constexpr uint32_t kSerialBase = 0x50000000u; // apart from missions' and action beats' shots

bool sided(CinematicDriving::Angle a)
{
    return a == CinematicDriving::Angle::Tracking || a == CinematicDriving::Angle::Waiting || a == CinematicDriving::Angle::Chase;
}

} // namespace

void CinematicDriving::next(const cam::Subject& car)
{
    using A = Angle;
    m_rng = m_rng * 1664525u + 1013904223u;
    const float speed = glm::length(glm::vec3(car.velocity.x, 0.0f, car.velocity.z));
    // Pick a new angle (not the same one twice); a side change only after a neutral one.
    static constexpr A kAll[] = {A::Tracking, A::Waiting, A::Chase, A::Hood, A::Bumper, A::Behind};
    A pick = m_angle;
    for (int tries = 0; tries < 12 && (pick == m_angle || (pick == A::Waiting && speed < 6.0f)); ++tries) {
        m_rng = m_rng * 1664525u + 1013904223u;
        pick = kAll[(m_rng >> 16) % std::size(kAll)];
    }
    if (pick == m_angle)
        pick = m_angle == A::Chase ? A::Behind : A::Chase;
    if (!sided(m_angle) && sided(pick) && ((m_rng >> 8) & 1u))
        m_side = -m_side; // (only across a neutral shot: screen direction stays readable)
    m_angle = pick;
    m_age = 0.0f;
    m_length = 4.0f + float((m_rng >> 4) % 400u) / 100.0f; // 4-8 s

    cam::ShotFrame& f = m_frame;
    f = cam::ShotFrame{};
    f.a = car;
    f.focus = car;
    f.serial = kSerialBase + (++m_serial);
    f.scene = kSerialBase + 1; // one scene: one side of the line
    f.cutscene = false;
    cam::ShotSpec& s = f.spec;
    s.length = m_length;
    switch (pick) {
    case A::Tracking: // a camera car alongside
        s.kind = cam::ShotKind::Follow;
        s.rig = cam::Rig::Steadicam;
        s.side = m_side;
        s.mm = 32.0f;
        break;
    case A::Waiting: { // a long lens up the road; the car comes at it and past
        s.kind = cam::ShotKind::Long;
        s.rig = cam::Rig::Tripod;
        s.mm = 85.0f;
        glm::vec3 dir = glm::vec3(car.velocity.x, 0.0f, car.velocity.z);
        dir = glm::length(dir) > 0.1f ? glm::normalize(dir) : glm::vec3(std::sin(car.yaw), 0.0f, std::cos(car.yaw));
        const glm::vec3 right = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
        const float ahead = std::clamp(speed * 3.5f, 40.0f, 110.0f);
        f.from = car.feet + dir * ahead + right * (9.0f * m_side) + glm::vec3(0.0f, 1.3f, 0.0f);
        f.hasFrom = true;
        m_lastDist = glm::length(f.from - car.feet);
        break;
    }
    case A::Chase: // a chase car (or a helicopter) behind and to the side, on a long lens
        s.kind = cam::ShotKind::Long;
        s.rig = cam::Rig::Handheld;
        s.mm = 100.0f;
        s.side = m_side;
        break;
    case A::Hood:
        s.kind = cam::ShotKind::Mount;
        s.rig = cam::Rig::Mount;
        s.mount = cam::MountPoint::Hood;
        s.mm = 21.0f;
        break;
    case A::Bumper:
        s.kind = cam::ShotKind::Mount;
        s.rig = cam::Rig::Mount;
        s.mount = cam::MountPoint::Bumper;
        s.mm = 24.0f;
        break;
    case A::Behind:
        s.kind = cam::ShotKind::Follow;
        s.rig = cam::Rig::Steadicam;
        s.side = 0.0f;
        s.mm = 35.0f;
        break;
    }
    ++m_count;
}

void CinematicDriving::update(float dt, bool held, const cam::Subject& car)
{
    if (!held || !car.valid || !car.car) {
        m_on = false;
        return;
    }
    if (!m_on) {
        m_on = true;
        next(car);
    }
    m_age += dt;
    m_frame.age = m_age;
    m_frame.a = car;
    m_frame.focus = car;
    bool done = m_age >= m_length;
    if (m_angle == Angle::Waiting) {
        // Cut away once the car has gone by (or turned off and is getting farther).
        const float d = glm::length(m_frame.from - car.feet);
        if (m_age > 1.0f && d > m_lastDist + 0.5f)
            done = true;
        m_lastDist = std::min(m_lastDist, d);
        if (d > 160.0f)
            done = true;
    }
    if (done)
        next(car);
}

} // namespace sandbox
