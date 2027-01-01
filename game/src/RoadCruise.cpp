#include "RoadCruise.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {
glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }
} // namespace

glm::vec2 RoadCruise::lanePoint(const World& w, int lx, int lz, Heading h, float along, float side) const
{
    const glm::vec2 d = headingDir(h);
    return streets::junctionCentre(w, lx, lz) + d * along + rightOf(d) * (streets::laneOffset(w) * side);
}

glm::vec2 RoadCruise::pathPoint(const World& w, float along, float side) const
{
    if (along <= w.pitch() || m_next == m_h)
        return lanePoint(w, m_lx, m_lz, m_h, along, side);
    int nx = m_lx, nz = m_lz;
    sandbox::step(nx, nz, m_h);
    return lanePoint(w, nx, nz, m_next, along - w.pitch(), side);
}

void RoadCruise::pick(const World& w, glm::vec2 pos, glm::vec2 fwd)
{
    // The stretch of road under the car that runs the way it faces (as traffic rejoins a road).
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = pos - w.origin() - glm::vec2(rw * 0.5f);
    const int gx = int(std::round(rel.x / pitch)), gz = int(std::round(rel.y / pitch));
    float best = 1e30f;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int k = 0; k < 4; ++k) {
                const int lx = gx + dx, lz = gz + dz;
                const Heading h = Heading(k);
                if (streets::roadFrom(w, lx, lz, h) == RoadKind::None)
                    continue;
                const glm::vec2 c = streets::junctionCentre(w, lx, lz), d = headingDir(h);
                const glm::vec2 q = pos - c;
                const float along = glm::dot(q, d);
                if (along < -2.0f || along > pitch + 2.0f)
                    continue;
                const float off = std::abs(glm::dot(q, rightOf(d)) - streets::laneOffset(w));
                const float cost = off + (1.0f - glm::dot(fwd, d)) * 6.0f;
                if (cost < best) {
                    best = cost;
                    m_lx = lx;
                    m_lz = lz;
                    m_h = h;
                }
            }
    int nx = m_lx, nz = m_lz;
    sandbox::step(nx, nz, m_h);
    m_next = nextHeading(w, nx, nz, m_h);
    m_started = true;
}

Heading RoadCruise::nextHeading(const World& w, int lx, int lz, Heading h)
{
    const Heading turn = m_turnRight ? turnRight(h) : turnLeft(h);
    const Heading other = m_turnRight ? turnLeft(h) : turnRight(h);
    const bool straight = streets::roadFrom(w, lx, lz, h) != RoadKind::None;
    if (--m_turnIn <= 0 && streets::roadFrom(w, lx, lz, turn) != RoadKind::None) {
        m_turnIn = 4;
        m_turnRight = !m_turnRight;
        return turn;
    }
    if (straight)
        return h;
    if (streets::roadFrom(w, lx, lz, turn) != RoadKind::None)
        return turn;
    if (streets::roadFrom(w, lx, lz, other) != RoadKind::None)
        return other;
    return opposite(h); // a dead end: back the way it came
}

redline::physics::DriverInput RoadCruise::step(const World& w, const redline::physics::VehicleState& car,
                                               const std::vector<glm::vec2>& others)
{
    redline::physics::DriverInput in;
    const glm::vec2 pos = flat(car.position);
    glm::vec2 fwd = flat(car.rotation * glm::vec3(0.0f, 0.0f, 1.0f));
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec2(0.0f, 1.0f);
    if (!m_started)
        pick(w, pos, fwd);
    const float pitch = w.pitch();
    const float speed = car.forwardSpeed;
    // Past the end of this stretch: on to the next.
    float along = glm::dot(pos - streets::junctionCentre(w, m_lx, m_lz), headingDir(m_h));
    if (along > pitch - w.roadWidth() * 0.25f && m_next == m_h) {
        sandbox::step(m_lx, m_lz, m_h);
        ++m_passed;
        int nx = m_lx, nz = m_lz;
        sandbox::step(nx, nz, m_h);
        m_next = nextHeading(w, nx, nz, m_h);
        along -= pitch;
    } else if (along > pitch - 3.0f && m_next != m_h) {
        // (A turn: the new stretch starts at the junction it turned at.)
        sandbox::step(m_lx, m_lz, m_h);
        ++m_passed;
        m_h = m_next;
        int nx = m_lx, nz = m_lz;
        sandbox::step(nx, nz, m_h);
        m_next = nextHeading(w, nx, nz, m_h);
        along = glm::dot(pos - streets::junctionCentre(w, m_lx, m_lz), headingDir(m_h));
    }
    // Steer for a point ahead on the lane (further at speed), round the corner when it turns there.
    const float ahead = std::max(9.0f, std::abs(speed) * 0.8f);
    const glm::vec2 target = pathPoint(w, along + ahead, m_side);
    glm::vec2 want = target - pos;
    want = glm::length(want) > 1e-3f ? glm::normalize(want) : fwd;
    in.steer = std::clamp(glm::dot(rightOf(fwd), want) * 2.5f, -1.0f, 1.0f);
    // Speed: the set one; a turn ahead is taken at ~22 km/h (braking from far enough out), a car ahead in the lane
    // is followed two seconds back. (Planned at 3.5 m/s^2, not 5: 12-31 on Windows CI the car came to a turn from
    // 78 km/h still too fast, ran wide into the corner and stuck there.)
    float want_v = m_speed;
    if (m_next != m_h) {
        const float toTurn = std::max(0.0f, pitch - along - 6.0f);
        want_v = std::min(want_v, std::sqrt(6.0f * 6.0f + 2.0f * 3.5f * toTurn));
    }
    // Cars on the way it will drive (round the turn too, and anything crossing a junction it's coming to): stop
    // short of them, braking at ~5 m/s^2, so a fast run through traffic doesn't end in a wreck.
    // Held still over 3 s (cross traffic waiting for it, a stopped car): for 3 s it looks only along its own lane and
    // edges on, as a driver would.
    if (m_edgeFor > 0)
        --m_edgeFor;
    m_heldFor = std::abs(speed) < 0.5f ? m_heldFor + 1 : 0;
    if (m_heldFor == 180)
        m_edgeFor = 180;
    // Held 6 s: pass on the far side, backing first. Already out there and held again (against something after a
    // knock, say): back up and try again, rather than push on it for good.
    if (m_heldFor >= 360) {
        m_side = -1.0f;
        m_heldFor = 0;
        m_edgeFor = 0;
        m_backFor = 240; // back first, so there's room to pull out (see below)
    }
    if (m_turnAround > 0) {
        // A three-point turn inside the road: forward on full left lock until past the far lane (or against
        // something), back on full right lock to its own side, again until it faces the other way.
        ++m_turnAround;
        in.throttle = 0.0f;
        in.brake = 0.0f;
        const glm::vec2 d = headingDir(m_h);
        const float lateral = glm::dot(pos - streets::junctionCentre(w, m_lx, m_lz), rightOf(d));
        const float lane = streets::laneOffset(w);
        if (m_turnAround < 60) { // straight back a little first
            in.brake = std::abs(speed) < 2.0f ? 0.7f : 0.0f;
            return in;
        }
        if (glm::dot(fwd, d) < -0.8f || m_turnAround > 3600) {
            // Round: now on the same stretch the other way, from the junction it was heading for.
            m_turnAround = 0;
            sandbox::step(m_lx, m_lz, m_h);
            m_h = opposite(m_h);
            int nx = m_lx, nz = m_lz;
            sandbox::step(nx, nz, m_h);
            m_next = nextHeading(w, nx, nz, m_h);
            return in;
        }
        m_aroundStall = std::abs(speed) < 0.3f ? m_aroundStall + 1 : 0;
        const bool stalled = m_aroundStall > 45;
        if (m_aroundBack) {
            in.steer = 1.0f;
            in.brake = std::abs(speed) < 1.5f ? 0.6f : 0.0f;
            if (lateral > lane * 0.6f || (stalled && m_aroundLeg > 45)) {
                m_aroundBack = false;
                m_aroundStall = 0;
                m_aroundLeg = 0;
            }
        } else {
            in.steer = -1.0f;
            in.throttle = speed < 1.5f ? 0.35f : 0.0f;
            in.brake = speed > 2.5f ? 0.3f : 0.0f;
            if (lateral < -lane - 1.2f || (stalled && m_aroundLeg > 45)) {
                m_aroundBack = true;
                m_aroundStall = 0;
                m_aroundLeg = 0;
            }
        }
        ++m_aroundLeg;
        return in;
    }
    if (m_backFor > 0) {
        // Back until the car it waits behind is far enough ahead to steer out round it (7 m centre to centre: a
        // car length and a half), or one behind is close, or 4 s are up. (12-28 on vvslov's PC: a fixed 1.25 s
        // backed it 1.4 m, and pulling out it caught the car ahead's corner: radiator split, a smoking wreck.)
        float ahead = 1e9f, behind = 1e9f;
        const glm::vec2 side = rightOf(fwd);
        for (const glm::vec2& o : others) {
            const glm::vec2 q = o - pos;
            if (std::abs(glm::dot(q, side)) > 2.4f)
                continue;
            const float a = glm::dot(q, fwd);
            if (a > 0.0f)
                ahead = std::min(ahead, a);
            else
                behind = std::min(behind, -a);
        }
        --m_backFor;
        if (ahead > 7.0f || behind < 6.0f)
            m_backFor = 0;
        in.steer = 0.0f;
        in.throttle = 0.0f;
        in.brake = std::abs(speed) < 2.0f ? 0.7f : 0.0f; // held when stopped: backs up
        return in;
    }
    if (m_side < 0.0f) {
        // Back into its own lane once that's clear from a car length behind to 12 m ahead.
        bool clear = true;
        for (const glm::vec2& o : others)
            for (float s = -6.0f; s <= 12.0f && clear; s += 2.0f) {
                const glm::vec2 p = pathPoint(w, along + s, 1.0f);
                clear = glm::dot(o - p, o - p) > 2.4f * 2.4f;
            }
        if (clear)
            m_side = 1.0f;
        else if (m_heldFor > 360) {
            // The way on is jammed (a junction gridlocked): turn round, back up then a lock-to-lock turn.
            m_side = 1.0f;
            m_heldFor = 0;
            m_turnAround = 1;
            m_aroundBack = false;
            m_aroundLeg = 0;
            m_aroundStall = 0;
        }
        want_v = std::min(want_v, 30.0f / 3.6f);
    }
    const bool edging = m_edgeFor > 0;
    const float reach = edging ? 10.0f : std::max(25.0f, speed * speed / (2.0f * 5.0f) + 15.0f);
    for (const glm::vec2& o : others) {
        if (glm::dot(o - pos, o - pos) > (reach + 5.0f) * (reach + 5.0f))
            continue;
        for (float s = 3.0f; s <= reach; s += 2.0f) {
            const float u = along + s;
            const glm::vec2 p = pathPoint(w, u, m_side);
            // Wider near a junction, where cross traffic comes in from the side.
            const float uIn = std::fmod(u, pitch);
            const float wide = edging ? 1.6f : (uIn < w.roadWidth() + 2.0f || uIn > pitch - 2.0f) ? 4.5f : 2.2f;
            if (glm::dot(o - p, o - p) < wide * wide) {
                want_v = std::min(want_v, edging ? std::max(0.0f, s - 6.5f) : std::sqrt(2.0f * 5.0f * std::max(0.0f, s - 7.0f)));
                break;
            }
        }
    }
    // And whatever is right in front of the car's own nose, wherever the path bends (pulling out round a stopped
    // car, a corner): never closer than nose to tail, and only a creep while steering out past one.
    {
        const glm::vec2 side = rightOf(fwd);
        float nearest = 1e9f;
        for (const glm::vec2& o : others) {
            const glm::vec2 q = o - pos;
            const float a = glm::dot(q, fwd);
            if (a > 0.0f && std::abs(glm::dot(q, side)) < 2.1f)
                nearest = std::min(nearest, a);
        }
        want_v = std::min(want_v, std::sqrt(2.0f * 5.0f * std::max(0.0f, nearest - 5.2f)));
        if (m_side < 0.0f && nearest < 7.0f)
            want_v = std::min(want_v, 1.2f);
    }
    const float err = want_v - speed;
    in.throttle = err > 0.0f ? std::clamp(err * 0.35f, 0.0f, 1.0f) : 0.0f;
    in.brake = err < -1.0f ? std::clamp(-err * 0.25f, 0.0f, 1.0f) : 0.0f;
    return in;
}

} // namespace sandbox
