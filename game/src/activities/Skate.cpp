#include "activities/Skate.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kG = 9.81f, kPi = 3.14159265f;
constexpr float kPushPace = 6.0f;  // m/s a strong pusher gets to on smooth concrete (~13 mph)
constexpr float kRolling = 0.012f; // urethane on smooth concrete
constexpr float kDrag = 0.0032f;   // 1/2 rho Cd A / m for a 75 kg rider standing, per m
constexpr float kPop = 3.0f;       // m/s up from a full pop (~0.45 m ollie)
constexpr float kFlipTime = 0.33f; // one kickflip's rotation
constexpr float kDeckThick = 0.11f;

float wrapPi(float a)
{
    while (a > kPi)
        a -= 2.0f * kPi;
    while (a < -kPi)
        a += 2.0f * kPi;
    return a;
}

// Closest point on segment ab to p: the parameter 0..1 and the horizontal distance.
float closest(glm::vec2 a, glm::vec2 b, glm::vec2 p, float& u)
{
    const glm::vec2 d = b - a;
    u = std::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0f, 1.0f);
    return glm::length(a + d * u - p);
}
} // namespace

const SkatePlaza& skatePlaza()
{
    static const SkatePlaza plaza = [] {
        SkatePlaza p;
        // Quarter pipes facing each other down the plaza's length, decks behind them.
        p.quarters.push_back({3.0f, 4.0f, 32.0f, +1.0f});
        p.quarters.push_back({kSkateD - 3.0f, 4.0f, 32.0f, -1.0f});
        // The funbox in the middle, ramps on its y ends.
        p.boxes.push_back({{14.0f, 10.0f}, {22.0f, 16.0f}});
        // A flat rail on the left, a ledge on the right.
        p.rails.push_back({{6.5f, 8.5f}, {6.5f, 17.5f}, 0.38f, false});
        const SkateLedge ledge{{29.0f, 8.0f}, {29.6f, 18.0f}, 0.4f};
        p.ledges.push_back(ledge);
        p.rails.push_back({{ledge.min.x, ledge.min.y}, {ledge.min.x, ledge.max.y}, ledge.height, true});
        p.rails.push_back({{ledge.max.x, ledge.min.y}, {ledge.max.x, ledge.max.y}, ledge.height, true});
        return p;
    }();
    return plaza;
}

float SkatePlaza::height(glm::vec2 p, glm::vec3* normal) const
{
    float h = 0.0f;
    glm::vec2 grad(0.0f);
    for (const SkateQuarter& q : quarters) {
        if (p.x < q.x0 || p.x > q.x1)
            continue;
        // Distance out from the coping toward the flat; behind it, the deck.
        const float d = (p.y - q.copingY) * q.dir;
        const float th = std::acos(1.0f - q.height / q.radius); // the transition's angle at the coping
        const float ext = q.radius * std::sin(th);
        if (d < 0.0f && d > -q.deck) {
            h = std::max(h, q.height);
            if (h == q.height)
                grad = {0.0f, 0.0f};
        } else if (d >= 0.0f && d < ext) {
            // On the transition: a circle of the ramp's radius, centred over the flat.
            const float x = ext - d; // from the bottom of the ramp
            const float r = q.radius;
            const float y = r - std::sqrt(std::max(0.0f, r * r - x * x));
            if (y > h) {
                h = y;
                const float slope = x / std::max(1e-3f, std::sqrt(std::max(1e-6f, r * r - x * x))); // dy/dx along x
                grad = {0.0f, -slope * q.dir}; // rises toward the coping
            }
        }
    }
    for (const SkateBox& b : boxes) {
        if (p.x < b.min.x || p.x > b.max.x || p.y < b.min.y || p.y > b.max.y)
            continue;
        float y = b.height, gy = 0.0f;
        if (p.y < b.min.y + b.ramp) {
            y = b.height * (p.y - b.min.y) / b.ramp;
            gy = b.height / b.ramp;
        } else if (p.y > b.max.y - b.ramp) {
            y = b.height * (b.max.y - p.y) / b.ramp;
            gy = -b.height / b.ramp;
        }
        if (y > h)
            h = y, grad = {0.0f, gy};
    }
    for (const SkateLedge& l : ledges)
        if (p.x >= l.min.x && p.x <= l.max.x && p.y >= l.min.y && p.y <= l.max.y && l.height > h)
            h = l.height, grad = {0.0f, 0.0f};
    if (normal)
        *normal = glm::normalize(glm::vec3(-grad.x, -grad.y, 1.0f));
    return h;
}

Skateboard::Skateboard(glm::vec2 at, float heading) { place(at, heading); }

void Skateboard::place(glm::vec2 at, float heading)
{
    m_pos = at;
    m_heading = heading;
    m_z = skatePlaza().height(at, &m_normal);
    m_speed = 0.0f;
    m_vel = glm::vec3(0.0f);
    m_mode = Mode::Rolling;
    m_rail = -1;
    m_flip = m_flipLeft = m_spin = 0.0f;
    m_combo.clear();
    m_comboPoints = 0;
}

glm::vec3 Skateboard::tangent() const
{
    const glm::vec3 hd(-std::sin(m_heading), std::cos(m_heading), 0.0f);
    const glm::vec3 t = hd - m_normal * glm::dot(m_normal, hd);
    return glm::length(t) > 1e-4f ? glm::normalize(t) : hd;
}

glm::vec3 Skateboard::velocity() const
{
    if (m_mode == Mode::Rolling)
        return tangent() * m_speed;
    if (m_mode == Mode::Grind) {
        const SkateRail& r = skatePlaza().rails[size_t(m_rail)];
        const glm::vec2 d = glm::normalize(r.b - r.a);
        return glm::vec3(d * m_railV, 0.0f);
    }
    return m_vel;
}

void Skateboard::addTrick(const std::string& name, int points, std::vector<SkateEvent>& ev, SkateEvent::Kind kind)
{
    m_combo.push_back(name);
    m_comboPoints += points;
    ev.push_back({kind, position(), 1.0f, name, points});
}

void Skateboard::bank(std::vector<SkateEvent>& ev)
{
    if (m_combo.empty())
        return;
    const int total = m_comboPoints * int(m_combo.size());
    std::string text;
    for (size_t i = 0; i < m_combo.size(); ++i)
        text += (i ? " + " : "") + m_combo[i];
    if (m_combo.size() > 1)
        text += " x" + std::to_string(m_combo.size());
    ev.push_back({SkateEvent::Combo, position(), float(m_combo.size()), text, total});
    m_combo.clear();
    m_comboPoints = 0;
}

void Skateboard::bail(std::vector<SkateEvent>& ev, const char* why)
{
    const glm::vec3 v = velocity();
    const glm::vec2 flat(v.x, v.y);
    const glm::vec2 nose(-std::sin(m_heading), std::cos(m_heading));
    m_bailDir = glm::length(flat) > 0.2f ? flat / glm::length(flat) : nose;
    m_speed = std::min(glm::length(flat), 7.0f); // the slide along the concrete starts at what was left
    m_mode = Mode::Bail;
    m_bailT = 0.0f;
    m_combo.clear();
    m_comboPoints = 0;
    m_rail = -1;
    ev.push_back({SkateEvent::Bail, position(), std::min(1.0f, glm::length(velocity()) / 6.0f), why, 0});
}

void Skateboard::land(std::vector<SkateEvent>& ev)
{
    const SkatePlaza& plaza = skatePlaza();
    m_z = plaza.height(m_pos, &m_normal);
    const glm::vec3 t = tangent();
    const glm::vec3 vAlong = m_vel - m_normal * glm::dot(m_vel, m_normal); // what's left along the ground
    const float impact = -glm::dot(m_vel, m_normal);
    const float va = glm::length(vAlong);
    const float align = va > 1.0f ? glm::dot(vAlong / va, t) : 1.0f;
    if (m_flipLeft > 0.6f) {
        bail(ev, "The board's still flipping when it lands.");
        return;
    }
    if (std::abs(align) < 0.82f) {
        bail(ev, "Landed sideways.");
        return;
    }
    if (impact > 6.8f) {
        bail(ev, "Too far a drop: the knees give.");
        return;
    }
    m_mode = Mode::Rolling;
    m_speed = glm::dot(vAlong, t) * (1.0f - std::min(0.25f, impact * 0.03f)); // a landing soaks up some speed
    m_flip = 0.0f;
    // The trick: what the air was.
    const float height = m_peakZ - m_takeoffZ;
    const float turns = std::abs(m_spin) / kPi; // half-turns
    const int halves = int(std::round(turns));
    std::string name;
    int points = 0;
    if (m_fromQuarter) {
        name = "Air";
        points = 200 + int(300.0f * std::max(0.0f, m_peakZ - 1.4f));
    } else {
        name = "Ollie";
        points = 100 + int(400.0f * std::max(0.0f, height));
    }
    if (halves >= 1 && !m_fromQuarter) {
        // Frontside for a regular-footed rider: turning toward the chest, which faces the board's right
        // (clockwise from above) rolling forward; the other way rolling fakie.
        const bool front = (m_spin < 0.0f) != m_fakieOut;
        name = std::string(front ? "Frontside " : "Backside ") + std::to_string(halves * 180);
        points += halves == 1 ? 150 : halves == 2 ? 400 : 700;
    } else if (halves >= 2 && m_fromQuarter) {
        name = std::to_string(halves * 180) + " Air";
        points += halves == 2 ? 450 : 800;
    }
    if (m_flips > 0) {
        name = (m_flips == 2 ? "Double Kickflip" : "Kickflip") + (halves >= 1 ? " " + name.substr(0, name.find(' ') + 1) + std::to_string(halves * 180) : "");
        points += 250 * m_flips;
    }
    if (m_fakieOut && halves % 2 == 0)
        name = "Fakie " + name;
    if (height > 0.12f || m_fromQuarter || halves || m_flips)
        addTrick(name, points, ev, SkateEvent::Land);
    ev.push_back({SkateEvent::Roll, position(), std::min(1.0f, impact / 5.0f), "", 0});
    m_sinceLand = 0.0f;
}

std::vector<SkateEvent> Skateboard::step(const SkateInput& in, float dt)
{
    std::vector<SkateEvent> ev;
    const SkatePlaza& plaza = skatePlaza();
    const float h = 1.0f / 240.0f;
    for (float tt = 0.0f; tt < dt - 1e-6f; tt += h) {
        const float sdt = std::min(h, dt - tt);
        m_sinceLand += sdt;
        switch (m_mode) {
        case Mode::Bail:
            m_bailT += sdt;
            m_speed *= std::exp(-sdt * 3.0f);
            {
                // Rider and board slide and tumble to a stop along the ground (not up a wall).
                const glm::vec2 to = m_pos + m_bailDir * m_speed * sdt;
                const float h2 = plaza.height(to);
                if (h2 < m_z + 0.08f) {
                    m_pos = to;
                    m_z = std::max(h2, m_z - 9.0f * sdt); // off a box or a ramp: down to the ground
                    m_z = std::max(m_z, h2);
                } else {
                    m_speed = 0.0f;
                }
            }
            if (m_bailT > 1.6f) {
                m_mode = Mode::Rolling;
                m_speed = 0.0f;
                m_z = plaza.height(m_pos, &m_normal);
            }
            break;
        case Mode::Rolling: {
            m_z = plaza.height(m_pos, &m_normal);
            const glm::vec3 t = tangent();
            const float flat = m_normal.z;
            float a = glm::dot(glm::vec3(0.0f, 0.0f, -kG), t);
            const float dir = m_speed >= 0.0f ? 1.0f : -1.0f;
            if (in.push > 0.0f && flat > 0.97f && std::abs(m_speed) < kPushPace && !in.crouch) {
                a += 2.4f * in.push * (std::abs(m_speed) < 0.05f ? 1.0f : dir);
                m_pushT += sdt;
                if (m_pushT > 0.55f) { // a stroke of the back foot
                    m_pushT = 0.0f;
                    ev.push_back({SkateEvent::Push, position(), 1.0f, "", 0});
                }
            }
            const float drag = kRolling * kG * flat + kDrag * m_speed * m_speed + 3.2f * in.brake;
            if (std::abs(m_speed) > 0.02f)
                a -= dir * drag;
            const float before = m_speed;
            m_speed += a * sdt;
            if (before != 0.0f && (before > 0.0f) != (m_speed > 0.0f) && flat > 0.97f && std::abs(a) < drag + 0.5f)
                m_speed = 0.0f; // friction stops it, it doesn't send it back
            // Carving: the trucks' tightest radius, and the grip at speed.
            const float v = std::abs(m_speed);
            const float maxRate = std::min(v / 1.1f, 6.0f / std::max(v, 0.5f));
            m_lean += (in.carve - m_lean) * std::min(1.0f, sdt * 8.0f);
            m_heading -= m_lean * maxRate * sdt * dir * (flat > 0.6f ? 1.0f : 0.4f);
            // Pop: crouch to load it, let go to snap the tail.
            if (in.crouch)
                m_crouch = std::min(1.0f, m_crouch + sdt / 0.3f);
            else if (!m_crouchWas)
                m_crouch = std::max(0.0f, m_crouch - sdt * 4.0f);
            const bool popNow = m_crouchWas && !in.crouch;
            m_crouchWas = in.crouch;
            // Move along the ground.
            const glm::vec3 from(m_pos, m_z);
            const glm::vec3 to = from + t * m_speed * sdt;
            glm::vec3 n2;
            const float h2 = plaza.height({to.x, to.y}, &n2);
            if (h2 > to.z + 0.08f) {
                // A wall at ankle height (a box's side, the ledge): stopped dead, or thrown off at speed.
                if (v > 1.6f) {
                    bail(ev, "Rolled straight into it.");
                } else {
                    m_speed = 0.0f;
                }
                break;
            }
            // Into a rail's posts at wheel height.
            for (const SkateRail& r : plaza.rails) {
                float u;
                if (!r.ledge && closest(r.a, r.b, {to.x, to.y}, u) < 0.12f && to.z < r.height - 0.1f && v > 0.5f) {
                    bail(ev, "Rolled into the rail.");
                    break;
                }
            }
            if (m_mode == Mode::Bail)
                break;
            const bool offEdge = h2 < to.z - 0.08f;
            // Over the coping: the quarter pipe's lip is nearly vertical, so it's straight up.
            bool overCoping = false;
            for (const SkateQuarter& q : plaza.quarters)
                if (to.x > q.x0 && to.x < q.x1 && m_z > q.height - 0.06f && m_normal.z < 0.3f && t.z > 0.0f && m_speed > 0.0f &&
                    std::abs(to.y - q.copingY) < 0.25f) {
                    overCoping = true;
                    m_fromQuarter = true;
                }
            // On a transition the same crouch-and-stand is a pump: standing tall as the ramp curves
            // you round pushes you through it faster.
            if (popNow && flat < 0.97f && flat > 0.3f) {
                const float gain = std::min(0.75f, 0.4f + 0.35f * m_crouch);
                m_speed += (m_speed >= 0.0f ? 1.0f : -1.0f) * gain * (t.z * m_speed < 0.0f ? 1.0f : 0.35f);
                m_crouch = 0.0f;
                ev.push_back({SkateEvent::Push, position(), 0.5f, "pump", 0});
                break;
            }
            if (popNow || offEdge || overCoping) {
                m_mode = Mode::Air;
                m_vel = t * m_speed;
                if (overCoping) {
                    // Keep almost all of it upward; a touch back toward the ramp so you come down on it.
                    const float up = glm::length(m_vel);
                    m_vel = glm::vec3(m_normal.x * 0.35f, m_normal.y * 0.35f, 1.0f) * up * 0.94f;
                }
                if (popNow) {
                    m_vel += m_normal * kPop * (0.55f + 0.45f * m_crouch);
                    m_fromQuarter = m_normal.z < 0.6f;
                    ev.push_back({SkateEvent::Pop, position(), m_crouch, "", 0});
                } else if (!overCoping) {
                    m_fromQuarter = false;
                }
                m_fakieOut = m_speed < 0.0f;
                m_crouch = 0.0f;
                m_spin = 0.0f;
                m_flips = 0;
                m_flipLeft = 0.0f;
                m_flip = 0.0f;
                m_airTime = 0.0f;
                m_takeoffZ = m_peakZ = m_z;
                if (m_sinceLand > 2.5f && m_comboPoints > 0)
                    bank(ev);
                break;
            }
            m_pos = {to.x, to.y};
            m_z = h2;
            m_normal = n2;
            // The combo's banked once you've rolled away from the last trick.
            if (m_sinceLand > 2.5f && !m_combo.empty())
                bank(ev);
            m_rollT += sdt;
            break;
        }
        case Mode::Air: {
            m_airTime += sdt;
            m_vel.z -= kG * sdt;
            m_pos += glm::vec2(m_vel.x, m_vel.y) * sdt;
            m_z += m_vel.z * sdt;
            m_peakZ = std::max(m_peakZ, m_z);
            // Spin and flip.
            const float spinRate = 7.0f; // rad/s: a 360 in about 0.9 s
            m_heading -= in.carve * spinRate * sdt;
            m_spin -= in.carve * spinRate * sdt;
            if (in.flip && m_flipLeft <= 0.0f && m_flips < 2) {
                m_flipLeft = 2.0f * kPi;
                ++m_flips;
            }
            if (m_flipLeft > 0.0f) {
                const float d = std::min(m_flipLeft, 2.0f * kPi / kFlipTime * sdt);
                m_flipLeft -= d;
                m_flip = std::fmod(m_flip + d, 2.0f * kPi);
                if (m_flipLeft <= 0.0f)
                    m_flip = 0.0f;
            }
            // Onto a rail or a ledge's edge, coming down.
            if (m_vel.z < 0.0f) {
                for (size_t r = 0; r < plaza.rails.size(); ++r) {
                    const SkateRail& rail = plaza.rails[r];
                    float u;
                    if (closest(rail.a, rail.b, m_pos, u) > 0.3f || m_z < rail.height - 0.05f || m_z > rail.height + 0.06f)
                        continue;
                    const glm::vec2 rd = glm::normalize(rail.b - rail.a);
                    const glm::vec2 nose(-std::sin(m_heading), std::cos(m_heading));
                    const float c = std::abs(glm::dot(rd, nose));
                    const float along = glm::dot(glm::vec2(m_vel.x, m_vel.y), rd);
                    if (std::abs(along) < 0.8f || m_flipLeft > 0.6f)
                        continue;
                    if (c > 0.86f || c < 0.42f) { // along it (a 50-50), or across it (a boardslide)
                        m_mode = Mode::Grind;
                        m_rail = int(r);
                        m_slide = c < 0.42f;
                        m_railS = u * glm::length(rail.b - rail.a);
                        m_railV = along;
                        m_grindStart = m_railS;
                        m_pos = rail.a + rd * m_railS;
                        m_z = rail.height;
                        if (m_flips || std::abs(m_spin) > 2.0f) { // a trick into the grind counts on its own
                            const int halves = int(std::round(std::abs(m_spin) / kPi));
                            addTrick(m_flips ? "Kickflip" : std::to_string(halves * 180), m_flips ? 250 : 150 * halves, ev, SkateEvent::Land);
                        }
                        m_flip = 0.0f;
                        m_flipLeft = 0.0f;
                        ev.push_back({SkateEvent::GrindStart, position(), 1.0f, rail.ledge ? "ledge" : "rail", 0});
                        break;
                    }
                }
                if (m_mode == Mode::Grind)
                    break;
            }
            const float ground = plaza.height(m_pos);
            if (m_z <= ground && m_vel.z <= 0.0f)
                land(ev);
            break;
        }
        case Mode::Grind: {
            const SkateRail& rail = plaza.rails[size_t(m_rail)];
            const float len = glm::length(rail.b - rail.a);
            const glm::vec2 rd = (rail.b - rail.a) / len;
            const float mu = (m_slide ? 0.3f : 0.12f) * (rail.ledge ? 0.75f : 1.0f); // steel or waxed angle under the trucks or the deck
            const float before = m_railV;
            m_railV -= (m_railV > 0.0f ? 1.0f : -1.0f) * mu * kG * sdt;
            m_railS += m_railV * sdt;
            m_pos = rail.a + rd * m_railS;
            m_z = rail.height;
            m_crouchWas = m_crouchWas || in.crouch;
            const bool popOut = m_crouchWas && !in.crouch;
            if (in.crouch)
                m_crouchWas = true;
            const bool offEnd = m_railS < 0.0f || m_railS > len;
            const bool stalled = (before > 0.0f) != (m_railV > 0.0f) || std::abs(m_railV) < 0.3f;
            if (offEnd || stalled || popOut) {
                const float dist = std::abs(m_railS - m_grindStart);
                const std::string name = std::string(m_slide ? "Boardslide" : "50-50") + (rail.ledge ? " (ledge)" : "");
                addTrick(name, int((m_slide ? 150.0f : 100.0f) + (m_slide ? 180.0f : 120.0f) * dist), ev, SkateEvent::GrindEnd);
                m_mode = Mode::Air;
                m_vel = glm::vec3(rd * m_railV, popOut ? kPop * 0.8f : 0.0f);
                m_pos += rd * (m_railV > 0.0f ? 0.05f : -0.05f) + glm::vec2(rd.y, -rd.x) * (stalled ? 0.25f : 0.0f);
                // Off a boardslide the board's turned back along the way you're going.
                if (m_slide) {
                    const glm::vec2 go = rd * (m_railV > 0.0f ? 1.0f : -1.0f);
                    m_heading = std::atan2(-go.x, go.y);
                }
                m_rail = -1;
                m_spin = 0.0f;
                m_flips = 0;
                m_takeoffZ = m_peakZ = m_z;
                m_fromQuarter = false;
                m_crouchWas = false;
                m_fakieOut = false;
            }
            break;
        }
        }
        m_heading = wrapPi(m_heading);
    }
    // Keep it in the plaza (the fence).
    m_pos = glm::clamp(m_pos, glm::vec2(0.4f), glm::vec2(kSkateW - 0.4f, kSkateD - 0.4f));
    (void)kDeckThick;
    return ev;
}

} // namespace sandbox::activities
