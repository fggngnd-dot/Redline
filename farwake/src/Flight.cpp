// Ships: taking off, flying, landing, docking, jumping, and what goes wrong.
#include "Game.h"

#include "destruction/Blast.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::dvec3;
using glm::vec3;

namespace {
glm::dmat3 turned(const glm::dmat3& a, double pitch, double yaw, double roll)
{
    glm::dmat4 m(1.0);
    m = glm::rotate(m, yaw, dvec3(0, 1, 0));
    m = glm::rotate(m, pitch, dvec3(1, 0, 0));
    m = glm::rotate(m, roll, dvec3(0, 0, 1));
    glm::dmat3 r = a * glm::dmat3(m);
    r[2] = glm::normalize(r[2]);
    r[0] = glm::normalize(glm::cross(r[1], r[2]));
    r[1] = glm::cross(r[2], r[0]);
    return r;
}
glm::dmat3 between(const glm::dmat3& a, const glm::dmat3& b, double t)
{
    return glm::mat3_cast(glm::slerp(glm::normalize(glm::quat_cast(a)), glm::normalize(glm::quat_cast(b)), t));
}
} // namespace

float Game::topSpeed() const
{
    return type().speed * (1.0f - 0.7f * m_ship.engineHurt) * (1.0f + 0.12f * float(std::max(0, m_ship.thruster - 1)));
}

dvec3 Game::engineAt(size_t i) const { return m_shipAt + m_shipAxes * dvec3(vec3(type().engines[i])); }

void Game::settleShip()
{
    if (!m_solids || m_near < 0)
        return;
    std::vector<std::pair<vec3, vec3>> boxes;
    for (const Block& b : type().solid)
        boxes.push_back({b.lo, b.hi});
    m_solids->setBoxes(1, fromCentre(m_shipAt), m_shipAxes, boxes);
}

void Game::takeOff()
{
    if (m_landing != Landing::Landed)
        return;
    if (m_ship.thruster == 0) {
        say("There is no thruster in the engine bay. The sounder (C, on foot) finds wrecks.");
        m_sounds->flat("ui/error", 0.5f);
        return;
    }
    const float cost = 1.0f + type().tank * 0.03f;
    if (m_ship.fuel < cost) {
        say("Not enough fuel to lift off. Refuel at the refiner aboard: nectar, lumen or carbon.");
        m_sounds->flat("ui/error", 0.5f);
        return;
    }
    m_ship.fuel -= cost;
    m_landing = Landing::Rising;
    m_landT = 0;
    m_landFrom = m_shipAt;
    m_landFromAxes = m_shipAxes;
    m_shipVelocity = dvec3(0);
    m_throttle = 0;
    if (m_solids)
        m_solids->setBoxes(1, dvec3(0), glm::dmat3(1.0), {});
    sound("fire/jet_fire_2", m_shipAt, 1.3f, 0.8f);
}

void Game::land()
{
    if (m_landing != Landing::Air || m_near < 0)
        return;
    const Globe& g = *m_globes[size_t(m_near)];
    const Planet& p = world();
    // The flattest dry spot ahead and below.
    const dvec3 up = p.up(m_shipAt), ahead = glm::normalize(-m_shipAxes[2] - up * glm::dot(-m_shipAxes[2], up) + m_shipAxes[1] * 1e-6);
    const glm::dmat3 a = axesFor(up, ahead);
    double best = 1e9;
    dvec3 spot(0);
    const double step = std::max(10.0, double(type().length) * 0.5);
    for (int x = -5; x <= 5; ++x)
        for (int z = -8; z <= 2; ++z) {
            const dvec3 q = m_shipAt + a[0] * (double(x) * step) + a[2] * (double(z) * step);
            const dvec3 u = p.up(q);
            const float h = g.heightAt(q);
            if (p.sea && h < 1.5f)
                continue;
            double slope = 1.0 - glm::dot(g.terrain().normal(u, &g.edits(), std::max(4.0, double(type().length) * 0.4)), u);
            slope += (std::abs(x) + std::abs(z + 2)) * 0.004;
            for (const Site& s : m_sites)
                if (glm::distance(s.at, fromCentre(q)) < double(s.radius + type().length))
                    slope += 1;
            for (const BaseRecord& b : record(m_near).bases) {
                const double d = glm::distance(b.at, fromCentre(q));
                if (d < 25.0 + double(type().length) * 0.6 && b.structural())
                    slope += 1;
                for (const PlacedPiece& k : b.pieces)
                    if (Piece(k.piece) == Piece::Pad && type().length < 24 && glm::distance(b.at + b.axes * dvec3(k.at), fromCentre(q)) < 60) {
                        spot = p.center + b.at + b.axes * dvec3(k.at); // a pad of your own: always there
                        best = -1;
                    }
            }
            if (slope < best) {
                best = slope;
                spot = q;
            }
        }
    if (best > 0.35) {
        say(p.sea && best > 1e8 ? "Nothing but water down there." : "Too steep to set down here.");
        m_sounds->flat("ui/error", 0.5f);
        return;
    }
    m_landing = Landing::Descending;
    m_landT = 0;
    m_landFrom = m_shipAt;
    m_landFromAxes = m_shipAxes;
    m_landAt = g.onGround(spot, double(type().legs) + 0.05);
    const dvec3 n = g.terrain().normal(p.up(spot), &g.edits(), std::max(4.0, double(type().length) * 0.4));
    m_landAxes = axesFor(glm::normalize(glm::mix(p.up(spot), n, 0.8)), ahead);
    m_pulse = m_auto = false;
}

void Game::fly(float dt, bool steering)
{
    using K = redline::Key;
    const bool seat = m_mode == Mode::Flying;
    auto down = [&](K k) { return steering && m_window.isKeyDown(k); };
    auto pressed = [&](K k) { return steering && m_window.wasKeyPressed(k); };
    if (seat && steering && m_warp < 0) {
        if (pressed(K::E)) { // get up; the ship keeps doing what it was doing
            m_mode = Mode::Aboard;
            const vec3 s = type().inside.seat;
            m_inside = type().inside.walk({s.x, std::max(0.0f, s.y - 1.25f), s.z + 0.95f}, vec3(0, 0, 0.05f));
            if (type().inside.roomAt(m_inside) < 0)
                m_inside = type().inside.entry;
            m_yaw = 3.14159f;
            m_pitch = 0;
            m_velocity = vec3(0);
            m_outside = false;
            return;
        }
        if (pressed(K::V))
            m_outside = !m_outside;
        if (pressed(K::G)) {
            if (m_landing == Landing::Landed)
                takeOff();
            else if (m_landing == Landing::Docked)
                undock();
            else if (m_near >= 0 && world().altitude(m_shipAt) < 6000)
                land();
            else
                say("Fly lower to land.");
        }
        if (pressed(K::X)) {
            const std::vector<Mark> all = marks();
            // The mark nearest the middle of the view.
            double best = 0.93;
            for (const Mark& m : all) {
                const dvec3 d = glm::normalize(m.at - m_shipAt);
                if (const double c = glm::dot(d, m_frame.dirToWorld(m_ahead)); c > best) {
                    best = c;
                    m_targetName = m.name;
                }
            }
            m_sounds->flat("ui/move", 0.5f);
        }
        if (pressed(K::R)) {
            if (m_targetName.empty())
                say("Look at a marker and press X to choose where to go.");
            else {
                m_auto = !m_auto;
                say(m_auto ? "Autopilot: " + m_targetName + "." : "You have the controls.");
            }
        }
    }
    m_thrust += ((m_landing == Landing::Air ? m_throttle * (m_pulse ? 1.6f : 0.8f) + 0.12f : (m_landing == Landing::Rising || m_landing == Landing::Descending ? 0.7f : 0.0f)) - m_thrust) * std::min(1.0f, dt * 4);
    switch (m_landing) {
    case Landing::Landed:
    case Landing::Docked:
        if (m_clearShip && m_flora && m_flora->settled() && m_near >= 0) {
            m_clearShip = false;
            for (const Spot& s : m_flora->near(m_shipAt, double(std::max(type().length, type().width)) * 0.62, record(m_near).gone))
                record(m_near).gone.insert(s.id);
        }
        m_shipVelocity = dvec3(0);
        if (seat && steering) { // look round from the seat
            const glm::vec2 d = m_window.mouseDelta();
            m_yaw = std::clamp(m_yaw + d.x * 0.0021f, -2.2f, 2.2f);
            m_pitch = std::clamp(m_pitch - d.y * 0.0021f, -1.0f, 1.0f);
        }
        return;
    case Landing::Rising: {
        m_landT += dt / (2.2f + type().length * 0.02f);
        const double t = double(smooth(0, 1, m_landT));
        const dvec3 up = m_near >= 0 ? world().up(m_landFrom) : m_landFromAxes[1];
        const dvec3 to = m_landFrom + up * (30.0 + double(type().height) * 2.0);
        m_shipVelocity = dvec3(0);
        m_shipAt = glm::mix(m_landFrom, to, t);
        m_shipAxes = between(m_landFromAxes, axesFor(up, -m_landFromAxes[2]), t);
        if (m_near >= 0 && m_rng.chance(dt * 30) && m_landT < 0.7f)
            addPuffs(Puff::Dust, m_globes[size_t(m_near)]->onGround(m_shipAt), 2, 1.2f + type().width * 0.12f, 6.0f, 1.8f, 0.4f);
        if (m_landT >= 1) {
            m_landing = Landing::Air;
            m_throttle = 0.3f;
            m_yaw = m_pitch = 0;
        }
        return;
    }
    case Landing::Descending: {
        const double far = glm::distance(m_landFrom, m_landAt);
        m_landT += dt / float(std::clamp(2.5 + far / 130.0, 3.0, 11.0));
        const double t = double(smooth(0, 1, m_landT));
        const dvec3 up = world().up(m_landAt);
        // Out over the spot, then straight down.
        const dvec3 over = m_landAt + up * (glm::dot(m_landFrom - m_landAt, up));
        const dvec3 p1 = glm::mix(m_landFrom, over, std::min(1.0, t * 1.7));
        m_shipAt = glm::mix(p1, glm::mix(p1, m_landAt, 1.0), std::pow(t, 1.6));
        m_shipAxes = between(m_landFromAxes, m_landAxes, std::min(1.0, t * 1.4));
        m_shipVelocity = dvec3(0);
        if (glm::distance(m_shipAt, m_landAt) < 30 && m_rng.chance(dt * 30))
            addPuffs(Puff::Dust, m_landAt - up * double(type().legs), 2, 1.2f + type().width * 0.12f, 6.0f, 1.8f, 0.4f);
        if (m_landT >= 1) {
            m_shipAt = m_landAt;
            m_shipAxes = m_landAxes;
            m_landing = Landing::Landed;
            m_throttle = 0;
            anchor(true);
            settleShip();
            sound("collapse/steel_land", m_shipAt, 0.7f);
            m_shake = 0.15f;
            m_clearShip = true;
        }
        return;
    }
    default: break;
    }

    // ---- In the air, and beyond it ----
    double alt = 1e18;
    const int near = m_system.nearest(m_shipAt, &alt);
    const bool hasFuel = m_ship.fuel > 0;
    if (m_auto)
        autopilot(dt);
    else if (steering) {
        const glm::vec2 d = m_window.mouseDelta() + m_window.padStick(true) * 8.0f;
        m_stick += d * 0.0032f;
        if (const float l = glm::length(m_stick); l > 1)
            m_stick /= l;
        m_throttle = std::clamp(m_throttle + (float(down(K::W)) - float(down(K::S))) * dt * 0.7f, -0.15f, 1.0f);
        if (down(K::Space) && m_ship.pulse == 0)
            say("No pulse drive.");
        m_pulse = down(K::Space) && alt > 1500 && m_ship.pulse > 0 && hasFuel;
    } else
        m_pulse = false;
    if (!steering && !m_auto)
        m_stick *= std::exp(-dt * 3.0f);
    const float roll = float(down(K::A)) - float(down(K::D));
    m_roll += (roll - m_roll) * std::min(1.0f, dt * 5);
    m_stick *= std::exp(-dt * (steering ? 0.9f : 3.0f));
    const float agile = type().agility * (m_pulse ? 0.45f : 1.0f) * (1.0f - 0.5f * m_ship.engineHurt);
    if (!m_auto)
        m_shipAxes = turned(m_shipAxes, double(-m_stick.y * agile * dt * 1.15f), double(-m_stick.x * agile * dt * 0.95f), double((m_roll * 1.7f) * agile * dt));
    // Near the ground a ship likes to be level.
    if (near >= 0 && alt < 5000 && std::abs(m_roll) < 0.1f && !m_auto) {
        const dvec3 up = m_system.planets[size_t(near)].up(m_shipAt);
        const double tilt = glm::dot(m_shipAxes[0], up), steep = std::abs(glm::dot(m_shipAxes[2], up));
        m_shipAxes = turned(m_shipAxes, 0, 0, -tilt * double(dt) * (1.0 - steep) * 1.4);
    }
    const bool boost = down(K::LeftShift) && hasFuel;
    m_boosting += ((boost ? 1.0f : 0.0f) - m_boosting) * std::min(1.0f, dt * 2.5f);
    // Speed: slow in thick air, quick in space; the pulse drive eases off near anything heavy.
    const double space = near >= 0 ? double(smooth(1500, 16000, float(std::min(alt, 1e7)))) : 1.0;
    double top = double(topSpeed()) * (1.0 + 7.0 * space) * (1.0 + 0.8 * double(m_boosting));
    double want = top * double(m_throttle) * (hasFuel ? 1.0 : 0.25);
    if (m_pulse) {
        double clear = std::min(alt * 0.55, glm::distance(m_shipAt, m_system.station) * 0.5);
        const double fast = double(type().pulse) * (1.0 + 0.25 * std::max(0, m_ship.pulse - 1)) * (1.0 + std::min(2.0, clear / 1.5e6)); // quicker still with nothing about
        want = std::clamp(clear, top, fast);
    }
    const dvec3 ahead = -m_shipAxes[2];
    const double grip = m_pulse ? 1.6 : 1.3 + 1.2 * (1.0 - space);
    m_shipVelocity += (ahead * want - m_shipVelocity) * std::min(1.0, double(dt) * grip);
    // Coming out of the pulse, or falling toward a world: never faster than there is room to stop.
    if (near >= 0) {
        const double limit = std::max(top * 1.05, alt * 0.8);
        if (const double v = glm::length(m_shipVelocity); v > limit)
            m_shipVelocity *= limit / v;
    }
    m_shipAt += m_shipVelocity * double(dt);
    m_ship.fuel = std::max(0.0f, m_ship.fuel - dt * (std::abs(m_throttle) * 0.045f + m_boosting * 0.16f + (m_pulse ? 0.16f : 0.0f)) * type().tank / 100.0f);
    if (m_ship.fuel <= 0 && m_rng.chance(dt * 0.1f))
        say("The tank is dry. Limping on reserve.");
    // The ground
    if (near >= 0 && alt < 12000) {
        const Planet& p = m_system.planets[size_t(near)];
        const Globe& g = *m_globes[size_t(near)];
        const dvec3 up = p.up(m_shipAt);
        const double h = double(g.heightAt(m_shipAt)), floor = p.radius + (p.sea ? std::max(h, 0.0) : h) + 1.2 + double(type().height) * 0.4;
        const double over = glm::length(m_shipAt - p.center) - floor;
        if (over < 0) {
            const double hit = -glm::dot(m_shipVelocity, g.terrain().normal(up, &g.edits(), 6));
            m_shipAt += up * -over;
            if (hit > 30)
                shipHit(float(hit - 20) * 0.7f * type().hull / 200.0f, m_shipAt - up * 4.0);
            m_shipVelocity -= up * std::min(0.0, glm::dot(m_shipVelocity, up)) * 1.3;
            m_shipVelocity *= 1.0 - std::min(0.9, double(dt) * 2.0);
            if (hit > 12) {
                sound("collapse/steel_groan", m_shipAt, 0.8f);
                addPuffs(Puff::Dust, m_shipAt - up * 2.0, 10, 2.0f, 8, 2, 0.5f);
            }
        } else if (over < 14 && glm::length(m_shipVelocity) > 20 && m_rng.chance(dt * 25))
            addPuffs(Puff::Dust, m_shipAt - up * (over + 1.0), 2, 1.6f, 5, 1.6f, 0.3f);
        if (m_near == near && m_solids && alt < 400) // buildings
            if (Building* b = m_solids->buildingAt(fromCentre(m_shipAt), 1.0f); b && b->structure && glm::length(m_shipVelocity) > 15) {
                const float v = float(glm::length(m_shipVelocity));
                m_solids->blast(fromCentre(m_shipAt), std::min(6.0f, v * 0.03f));
                shipHit(v * 0.5f, m_shipAt + ahead * 5.0);
                m_shipVelocity *= -0.2;
            }
    }
    // Guns
    if (seat && steering && m_window.isMouseDown(redline::MouseButton::Left) && m_shipCool <= 0 && m_ship.gun > 0 && !m_pulse) {
        m_shipCool = 0.13f;
        // The guns turn a little on their mounts: near enough to the mark is on it.
        const Craft* mark = nullptr;
        dvec3 lead(0);
        double off = 0.06;
        for (const Craft& c : m_crafts) {
            const double d = glm::distance(c.at, m_shipAt);
            if (d > 2000 || c.hull <= 0)
                continue;
            const dvec3 p = c.at + (c.velocity - m_shipVelocity) * (d / 1500.0) - m_shipAt;
            if (const double a = std::acos(std::clamp(glm::dot(glm::normalize(p), ahead), -1.0, 1.0)); a < off)
                off = a, mark = &c, lead = p;
        }
        for (const vec3& q : type().guns) {
            Bolt b;
            b.at = m_shipAt + m_shipAxes * dvec3(q);
            b.velocity = m_shipVelocity + glm::normalize((mark ? lead - m_shipAxes * dvec3(q) : ahead * 900.0 - m_shipAxes * dvec3(q.x, q.y, 0))) * 1500.0;
            b.damage = 9.0f + 5.0f * float(m_ship.gun);
            b.life = 1.6f;
            b.size = 0.35f;
            b.color = {0.4f, 0.8f, 1.0f};
            m_bolts.push_back(b);
        }
        m_sounds->flat("guns/smg", 0.35f, 0.7f);
    }
    // The station's door
    const double toStation = glm::distance(m_shipAt, m_system.station);
    if (toStation < 900) {
        m_prompt = "F  Dock at " + m_system.stationName;
        if (pressed(K::F))
            dock();
        if (toStation < 270) { // not through the walls
            m_shipAt = m_system.station + glm::normalize(m_shipAt - m_system.station) * 271.0;
            m_shipVelocity *= 0.5;
        }
    }
    if (near >= 0 && alt < 2500 && m_prompt.empty())
        m_prompt = "G  Land";
}

void Game::autopilot(float dt)
{
    dvec3 goal(0);
    bool found = false;
    for (const Mark& m : marks())
        if (m.name == m_targetName) {
            goal = m.at;
            found = true;
        }
    if (!found) {
        m_auto = false;
        say("Lost the marker. You have the controls.");
        return;
    }
    // Round whatever is in the way, and to a stop short of the thing itself.
    double stop = 350;
    for (const Planet& p : m_system.planets) {
        if (glm::distance(goal, p.center) < p.radius * 0.5)
            stop = p.radius + 5000; // a whole world: stop over it
        const dvec3 way = goal - m_shipAt, o = p.center - m_shipAt;
        const double len = glm::length(way), along = glm::dot(o, way / len);
        if (along <= 0 || along > len || glm::distance(goal, p.center) < p.radius * 1.15)
            continue;
        const dvec3 miss = m_shipAt + way / len * along - p.center;
        const double wide = p.radius * 1.35, d = glm::length(miss);
        if (d < wide)
            goal = p.center + (d > 1 ? miss / d : m_shipAxes[1]) * wide * 1.15;
    }
    const dvec3 way = goal - m_shipAt;
    const double left = glm::length(way) - stop;
    dvec3 dir = glm::normalize(way), upright = m_shipAxes[1];
    double low = 0;
    if (const int n = m_system.nearest(m_shipAt, &low); n >= 0 && low < 30000) {
        // Up and out of the air first, unless it is only a hop.
        const dvec3 u = m_system.planets[size_t(n)].up(m_shipAt);
        upright = u;
        const double climb = double(1.0f - smooth(3000, 12000, float(low)));
        const dvec3 flat = glm::normalize(dir - u * glm::dot(dir, u) + m_shipAxes[2] * -1e-3);
        if (left > 20000)
            dir = glm::normalize(glm::mix(dir, flat * 0.35 + u, climb));
        else if (low < 700)
            dir = glm::normalize(flat + u * (700.0 - low) / 700.0);
    }
    if (left < 60) {
        m_auto = false;
        m_throttle = 0;
        m_pulse = false;
        say("Here. " + m_targetName + ".");
        m_sounds->flat("gear/beep_1", 0.6f);
        return;
    }
    const dvec3 up = upright - dir * glm::dot(upright, dir) + m_shipAxes[1] * 1e-4;
    glm::dmat3 to;
    to[2] = -dir;
    to[0] = glm::normalize(glm::cross(up, to[2]));
    to[1] = glm::cross(to[2], to[0]);
    m_shipAxes = between(m_shipAxes, to, 1.0 - std::exp(-double(dt) * 1.1 * double(type().agility)));
    const double facing = glm::dot(-m_shipAxes[2], dir);
    double alt = 0;
    m_system.nearest(m_shipAt, &alt);
    m_pulse = facing > 0.985 && left > 12000 && alt > 1500 && m_ship.pulse > 0 && m_ship.fuel > 0;
    m_throttle = facing > 0.9 ? float(std::clamp(left / 1500.0, 0.05, 1.0)) : 0.15f;
}

void Game::shipHit(float damage, const dvec3& from)
{
    if (m_landing == Landing::Docked || damage <= 0)
        return;
    const float soaked = std::min(m_ship.shield, damage);
    m_ship.shield -= soaked;
    damage -= soaked;
    m_landDelay = 6.0f; // the shield waits before coming back
    m_shake = std::max(m_shake, std::min(0.8f, 0.1f + damage / type().hull * 4.0f));
    if (damage <= 0) {
        m_sounds->flat("power/spark", 0.5f);
        return;
    }
    m_ship.hull -= damage;
    m_sounds->flat("guns/impact_metal", 0.7f, 0.6f);
    // Each good hit breaks something you can walk to and mend.
    const float share = damage / type().hull;
    const Interior& in = type().inside;
    if (m_rng.chance(share * 5.0f) && !in.rooms.empty()) {
        // The room nearest where it came from
        const vec3 side = vec3(glm::normalize(glm::transpose(m_shipAxes) * (from - m_shipAt)));
        int room = 0;
        float best = -1e9f;
        for (size_t i = 0; i < in.rooms.size(); ++i) {
            const vec3 mid = (in.rooms[i].lo + in.rooms[i].hi) * 0.5f;
            if (const float s = glm::dot(mid, side) + m_rng.range(0, type().length * 0.3f); s > best) {
                best = s;
                room = int(i);
            }
        }
        const Room& r = in.rooms[size_t(room)];
        // On a wall, over open floor
        for (int tries = 0; tries < 20; ++tries) {
            const bool x = m_rng.chance(0.5f), hi = m_rng.chance(0.5f);
            vec3 at(m_rng.range(r.lo.x + 0.5f, r.hi.x - 0.5f), r.lo.y, m_rng.range(r.lo.z + 0.5f, r.hi.z - 0.5f));
            (x ? at.x : at.z) = x ? (hi ? r.hi.x - 0.35f : r.lo.x + 0.35f) : (hi ? r.hi.z - 0.35f : r.lo.z + 0.35f);
            if (glm::distance(in.walk(at, vec3(0)), at) > 0.05f || in.roomAt(at) != room)
                continue;
            const int what = m_rng.pick(3);
            if (what == 0) {
                m_ship.fires.push_back({at, 1.0f});
                say("Fire in the " + r.name + ".", 6);
                m_sounds->flat("fire/smoke_alarm", 0.4f);
            } else if (what == 1) {
                m_ship.breaches.push_back({at, 1.0f});
                say("Hull breach in the " + r.name + ".", 6);
                m_sounds->flat("fire/relief_valve_2", 0.6f);
            } else {
                m_ship.engineHurt = std::min(1.0f, m_ship.engineHurt + 0.35f);
                say("Engine damage. It needs a circuit.", 6);
                m_sounds->flat("collapse/steel_snap", 0.6f);
            }
            break;
        }
    }
    if (m_ship.hull <= 0) {
        m_ship.hull = 0;
        blast(m_shipAt, 4.0f, false);
        if (m_mode == Mode::Flying || m_mode == Mode::Aboard) {
            say("The " + m_ship.name + " comes apart round you.", 8);
            m_health = 0;
            die();
        } else
            m_ship.hull = 1;
    }
}

void Game::shipTroubles(float dt)
{
    const float full = 40.0f * float(m_ship.shieldPart) * type().hull / 200.0f;
    m_landDelay = std::max(0.0f, m_landDelay - dt);
    if (m_landDelay <= 0 && m_ship.fuel > 0)
        m_ship.shield = std::min(full, m_ship.shield + dt * full * 0.12f);
    const bool in = m_mode == Mode::Aboard || m_mode == Mode::Flying;
    double alt = 1e18;
    m_system.nearest(m_shipAt, &alt);
    const bool vacuum = m_landing == Landing::Air && (alt > 9000 || (m_near >= 0 && world().airless()));
    if (!m_ship.fires.empty()) {
        m_ship.hull = std::max(1.0f, m_ship.hull - dt * type().hull * 0.0025f * float(m_ship.fires.size()));
        for (size_t i = 0; i < m_ship.fires.size(); ++i) {
            m_ship.fires[i].w = std::min(1.0f, m_ship.fires[i].w + dt * 0.05f);
            if (in && m_mode == Mode::Aboard && glm::distance(vec3(m_ship.fires[i]), m_inside) < 1.1f)
                hurt(12 * dt, "fire");
        }
        if (m_ship.fires.size() < 6 && m_rng.chance(dt * 0.012f * float(m_ship.fires.size()))) { // it spreads
            glm::vec4 f = m_ship.fires[size_t(m_rng.pick(int(m_ship.fires.size())))];
            const vec3 to = type().inside.walk(vec3(f), vec3(m_rng.range(-1.6f, 1.6f), 0, m_rng.range(-1.6f, 1.6f)));
            if (glm::distance(to, vec3(f)) > 0.7f)
                m_ship.fires.push_back({to, 0.3f});
        }
        if (vacuum && !m_ship.breaches.empty()) // no air, no fire
            for (glm::vec4& f : m_ship.fires)
                f.w -= dt * 0.12f;
        std::erase_if(m_ship.fires, [](const glm::vec4& f) { return f.w <= 0; });
    }
    if (vacuum && in && !m_ship.breaches.empty()) {
        m_guard = std::max(0.0f, m_guard - dt * (20.0f + 1.6f * float(m_ship.breaches.size())) * (m_mode == Mode::Flying ? 1.0f : 1.0f) + dt * 18.5f);
        if (m_guard <= 0)
            hurt(3.0f * dt * float(m_ship.breaches.size()), "the vacuum");
    }
    if (m_mode == Mode::Flying)
        m_guard = std::min(100.0f, m_guard + (m_ship.breaches.empty() || !vacuum ? dt * 15 : 0.0f));
    // A crew keeps a ship together.
    for (const Person& c : m_crew) {
        (void)c;
        if (!m_ship.fires.empty())
            m_ship.fires.front().w -= dt * 0.06f;
        m_ship.hull = std::min(type().hull, m_ship.hull + dt * 0.12f);
    }
    // Somebody aboard tends the engines too.
    if (m_crew.size() >= 2)
        m_ship.engineHurt = std::max(0.0f, m_ship.engineHurt - dt * 0.004f);
}

// ---- Between stars ----

void Game::jump(const SystemAddress& to, int kind)
{
    if (kind >= 0) { // set off
        if (m_landing != Landing::Air) {
            say("Take off first.");
            return;
        }
        double alt = 0;
        m_system.nearest(m_shipAt, &alt);
        if (alt < 15000) {
            say("Too close to a world. Climb to space first.");
            return;
        }
        const Item cost = kind == 0 ? Item::JumpCell : (kind == 1 ? Item::GulfCore : Item::VeilKey);
        const int drive = kind == 0 ? m_ship.jump : (kind == 1 ? m_ship.gulf : m_ship.veil);
        if (drive == 0) {
            say(kind == 0 ? "You need a jump drive. Wrecks have them; stations sell them." : (kind == 1 ? "You need a gulf drive." : "You need a veil drive."));
            return;
        }
        if (!take(cost, 1)) {
            say(std::string("You need a ") + itemName(cost) + ".");
            return;
        }
        m_warpTo = to;
        m_warpKind = kind;
        m_warp = 0;
        m_panel = Panel::None;
        m_auto = m_pulse = false;
        m_mode = Mode::Flying;
        m_outside = false;
        m_sounds->flat("ui/sting_rev", 0.8f, 0.6f);
        m_sounds->flat("fire/jet_fire_2", 0.8f, 0.6f);
        return;
    }
    // Arrive: out beyond the station, looking at the nearest world.
    const uint64_t oldGalaxy = m_system.at.galaxy, oldUniverse = m_system.at.universe;
    enterSystem(to);
    const Planet& p = m_system.planets.front();
    const dvec3 out = glm::normalize(m_system.station - p.center);
    m_shipAt = m_system.station + out * 9000.0 + glm::normalize(glm::cross(out, dvec3(0.1, 1, 0.2))) * 4000.0;
    m_shipAxes = axesFor(dvec3(0, 1, 0), p.center - m_shipAt);
    const dvec3 dir = glm::normalize(p.center - m_shipAt);
    m_shipAxes[2] = -dir;
    m_shipAxes[0] = glm::normalize(glm::cross(dvec3(0, 1, 0.01), m_shipAxes[2]));
    m_shipAxes[1] = glm::cross(m_shipAxes[2], m_shipAxes[0]);
    m_shipVelocity = dir * double(type().speed);
    m_throttle = 0.4f;
    m_landing = Landing::Air;
    m_sounds->flat("fire/explosion_far", 0.8f, 0.7f);
    m_shake = 0.5f;
    m_craftIn = 12;
    anchor(true);
    if (m_system.at.universe != oldUniverse)
        say("Universe: " + m_universe.name + ". " + m_universe.rule, 12);
    else if (m_system.at.galaxy != oldGalaxy)
        say("Galaxy: " + m_galaxy.name + ".", 9);
    say(m_system.name + ". " + std::to_string(m_system.planets.size()) + " worlds.", 7);
    saveNow();
}

void Game::dock()
{
    m_landing = Landing::Docked;
    m_mode = Mode::Station;
    m_inside = m_hall.entry;
    m_yaw = m_hall.entryYaw;
    m_pitch = 0;
    m_velocity = vec3(0);
    m_shipVelocity = dvec3(0);
    m_throttle = 0;
    m_auto = m_pulse = false;
    m_shipAt = m_system.station + dvec3(0, 0, 330);
    m_shipAxes = glm::dmat3(1.0);
    m_fade = 1;
    m_buildMode = false;
    std::erase_if(m_crafts, [](const Craft& c) { return c.hostile; });
    m_sounds->flat("doors/vault_swing", 0.6f);
    say("Welcome to " + m_system.stationName + ". The market is on the left as you walk in, the shipyard on the right.", 7);
    anchor(true);
}

void Game::undock()
{
    m_landing = Landing::Air;
    m_mode = Mode::Flying;
    m_shipAt = m_system.station + dvec3(0, 0, 420);
    m_shipAxes = axesFor(dvec3(0, 1, 0), dvec3(0, 0, 1));
    m_shipVelocity = dvec3(0, 0, 60);
    m_throttle = 0.4f;
    m_yaw = m_pitch = 0;
    m_stick = {0, 0};
    m_fade = 1;
    m_sounds->flat("doors/vault_lock", 0.6f);
    anchor(true);
}

// ---- Belts ----

void Game::asteroids(float dt)
{
    const dvec3 eye = m_mode == Mode::Eva ? m_at : m_shipAt;
    int near = -1;
    for (size_t i = 0; i < m_system.belts.size(); ++i)
        if (glm::distance(m_system.belts[i].center, eye) < m_system.belts[i].radius * 1.8)
            near = int(i);
    if (near != m_belt) {
        m_belt = near;
        m_rocks.clear();
        if (near >= 0) {
            const Belt& b = m_system.belts[size_t(near)];
            Rng r(b.seed);
            for (int i = 0; i < 420; ++i) {
                Rock k;
                k.id = hashOf(b.seed, i);
                dvec3 d(r.range(-1, 1), r.range(-0.22f, 0.22f), r.range(-1, 1));
                k.at = b.center + d * b.radius;
                const float s = r.unit();
                k.radius = 14.0f + s * s * s * 220.0f;
                k.mesh = r.pick(6);
                k.item = int(k.mesh == 3 ? Item::Copper : (k.mesh == 4 ? Item::Lumen : (k.mesh == 5 ? Item::Voidglass : (r.chance(0.5f) ? Item::Iron : Item::Ice))));
                k.health = 30.0f + k.radius * 1.6f;
                k.axis = glm::normalize(dvec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)));
                if (!m_rocksGone.count(k.id))
                    m_rocks.push_back(k);
            }
        }
    }
    std::vector<Rock> made;
    for (Rock& k : m_rocks) {
        if (m_landing == Landing::Air) { // don't fly through them
            const dvec3 o = m_shipAt - k.at;
            const double d = glm::length(o), touch = double(k.radius) * 0.85 + double(type().width) * 0.4;
            if (d < touch) {
                const float v = float(glm::length(m_shipVelocity));
                m_shipAt = k.at + o / d * touch;
                shipHit(v * 0.05f * type().hull / 200.0f, k.at);
                m_shipVelocity -= o / d * glm::dot(m_shipVelocity, o / d) * 1.5;
            }
        }
        if (k.health > 0)
            continue;
        // Cracked open: smaller ones break right up, big ones into pieces.
        m_rocksGone.insert(k.id);
        addPuffs(Puff::Dust, k.at, 16, k.radius * 0.35f, k.radius * 0.4f, 3.5f, 0.5f);
        addPuffs(Puff::Spark, k.at, 20, 0.6f, k.radius, 1.5f, 1.0f);
        m_shake = std::max(m_shake, 0.2f);
        m_sounds->flat("collapse/masonry", 0.4f, 0.6f);
        if (k.radius > 45)
            for (int i = 0; i < 4; ++i) {
                Rock c = k;
                c.id = hashOf(k.id, i);
                const dvec3 d = glm::normalize(dvec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)));
                c.at += d * double(k.radius) * 0.6;
                c.radius *= m_rng.range(0.35f, 0.55f);
                c.health = 20.0f + c.radius * 1.2f;
                made.push_back(c);
            }
        else
            give(Item(k.item), int(4 + k.radius * 0.35f));
    }
    std::erase_if(m_rocks, [](const Rock& k) { return k.health <= 0; });
    m_rocks.insert(m_rocks.end(), made.begin(), made.end());
    (void)dt;
}

} // namespace farwake
