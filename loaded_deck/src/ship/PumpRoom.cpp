#include "PumpRoom.h"

#include "../Geo.h"

#include <algorithm>

namespace deck {
using namespace finish;
using redline::Key;
using redline::Material;

namespace {
constexpr glm::vec3 kH = PumpRoom::kHalf;
constexpr float kRoof = 2.9f;
constexpr glm::vec3 kDesk{0.0f, 0.0f, -4.25f};
constexpr glm::vec3 kDoor{0.0f, 0.0f, 4.45f};
constexpr glm::vec2 kSet{2.6f, -0.4f}, kSetHalf{0.85f, 1.15f}; // the pump sets, one a side
constexpr float kSetHigh = 2.05f;
constexpr float kStop = -2.7f; // where he stands to read the gauges

// Does the way from a to b (x, z) pass through a pump set?
bool hidden(glm::vec2 a, glm::vec2 b)
{
    for (float side : {-1.0f, 1.0f}) {
        const glm::vec2 lo = glm::vec2(side * kSet.x, kSet.y) - kSetHalf, hi = glm::vec2(side * kSet.x, kSet.y) + kSetHalf, d = b - a;
        float in = 0.0f, out = 1.0f;
        for (int k = 0; k < 2; ++k) {
            if (std::abs(d[k]) < 1e-5f) {
                if (a[k] < lo[k] || a[k] > hi[k])
                    in = 2.0f;
                continue;
            }
            const float p = (lo[k] - a[k]) / d[k], q = (hi[k] - a[k]) / d[k];
            in = std::max(in, std::min(p, q));
            out = std::min(out, std::max(p, q));
        }
        if (in < out)
            return true;
    }
    return false;
}

// A pipe with its flanges.
void pipe(Geo& g, const std::vector<glm::vec3>& p, float r, const Skin& s)
{
    g.bar(p, r, s, 16);
    for (size_t i = 0; i < p.size(); ++i) {
        const glm::vec3 d = glm::normalize(i + 1 < p.size() ? p[i + 1] - p[i] : p[i] - p[i - 1]);
        const glm::vec3 at = i + 1 < p.size() ? p[i] + d * (i ? r * 2.2f : 0.03f) : p[i] - d * 0.03f;
        g.bar({at - d * 0.022f, at + d * 0.022f}, r * 1.55f, s, 20);
    }
}
} // namespace

PumpRoom::PumpRoom(const Kit& kit, uint64_t seed) : m_kit(kit), m_rng(seed ^ 0xba11a57u)
{
    const Look& l = look();
    const Skin wall = cloth(l.plaster, {0.40f, 0.47f, 0.42f}), dado = cloth(l.plaster, {0.13f, 0.20f, 0.18f}), roof = cloth(l.plaster, {0.50f, 0.50f, 0.46f}),
               plate = cloth(l.floorPlate, {0.55f, 0.55f, 0.55f}), rib = cloth(l.plaster, {0.33f, 0.39f, 0.35f}), rust = cloth(l.steel, {0.45f, 0.30f, 0.20f}),
               sea = cloth(l.plaster, {0.10f, 0.28f, 0.20f}), body = cloth(l.plaster, {0.22f, 0.30f, 0.33f}), red = cloth(l.plaster, {0.42f, 0.07f, 0.05f}),
               black{{0.03f, 0.03f, 0.03f}, Material::Plain, -1};
    const float X = kH.x, Z = kH.z;
    Geo g;
    g.face({-X, 0, Z}, {X, 0, Z}, {X, 0, -Z}, {-X, 0, -Z}, plate);
    g.face({X, kRoof, Z}, {-X, kRoof, Z}, {-X, kRoof, -Z}, {X, kRoof, -Z}, roof);
    auto side = [&](const glm::vec3& a, const glm::vec3& b) { // inside, left to right
        const glm::vec3 up{0, 1.25f, 0}, top{0, kRoof, 0};
        g.face(a, b, b + up, a + up, dado);
        g.face(a + up, b + up, b + top, a + top, wall);
    };
    side({-X, 0, -Z}, {X, 0, -Z});
    side({X, 0, Z}, {-X, 0, Z});
    side({-X, 0, Z}, {-X, 0, -Z});
    side({X, 0, -Z}, {X, 0, Z});
    for (float s : {-1.0f, 1.0f}) // the ship's own frames
        for (float z = -Z + 0.75f; z < Z; z += 0.75f) {
            g.block({std::min(s * X, s * (X - 0.16f)), 0, z - 0.012f}, {std::max(s * X, s * (X - 0.16f)), kRoof, z + 0.012f}, 0.003f, rib);
            g.block({std::min(s * (X - 0.16f), s * (X - 0.18f)), 0, z - 0.05f}, {std::max(s * (X - 0.16f), s * (X - 0.18f)), kRoof, z + 0.05f}, 0.003f, rib);
        }
    for (float z = -Z + 0.75f; z < Z; z += 1.5f) {
        g.block({-X, kRoof - 0.22f, z - 0.012f}, {X, kRoof, z + 0.012f}, 0.003f, rib);
        g.block({-X, kRoof - 0.24f, z - 0.06f}, {X, kRoof - 0.22f, z + 0.06f}, 0.003f, rib);
    }
    m_shell = std::make_unique<redline::Mesh>(g.data());

    Geo p;
    for (float s : {-1.0f, 1.0f}) {
        const float x = s * kSet.x, z = kSet.y;
        // An upright motor over a bronze volute pump, on a bedplate.
        p.block({x - kSetHalf.x, 0, z - kSetHalf.y}, {x + kSetHalf.x, 0.16f, z + kSetHalf.y}, 0.02f, body);
        p.turned({x, 0.16f, z}, {{0.30f, 0}, {0.62f, 0.05f}, {0.70f, 0.20f}, {0.70f, 0.38f}, {0.60f, 0.52f}, {0.28f, 0.58f}}, sea, 40);
        p.turned({x, 0.74f, z}, {{0.34f, 0}, {0.34f, 0.05f}, {0.24f, 0.06f}, {0.24f, 0.24f}, {0.44f, 0.26f}, {0.44f, 0.31f}}, body, 40);
        p.turned({x, 1.05f, z}, {{0.44f, 0}, {0.44f, 0.80f}, {0.36f, 0.90f}, {0.20f, 0.96f}, {0.0f, 1.0f}}, body, 40);
        for (int k = 0; k < 28; ++k) { // cooling ribs
            const float a = kTau * float(k) / 28.0f;
            const glm::vec3 d{std::cos(a), 0, std::sin(a)};
            p.bar({glm::vec3(x, 1.12f, z) + d * 0.455f, glm::vec3(x, 1.80f, z) + d * 0.455f}, 0.014f, body, 6);
        }
        for (int k = 0; k < 12; ++k) {
            const float a = kTau * float(k) / 12.0f;
            p.ellipsoid(glm::vec3(x + 0.40f * std::cos(a), 1.37f - 0.31f, z + 0.40f * std::sin(a)), glm::vec3(0.018f), {0.5f, 0.5f, 0.5f}, Material::Metal, 8, 5);
        }
        // Starter boxes fore and aft of it: enough to stand behind.
        for (float e : {-1.0f, 1.0f}) {
            p.block({x - 0.62f, 0.16f, z + e * 0.92f - 0.20f}, {x + 0.62f, kSetHigh, z + e * 0.92f + 0.20f}, 0.02f, body);
            p.block({x - 0.52f, 0.35f, z + e * 1.12f - 0.012f}, {x + 0.52f, kSetHigh - 0.12f, z + e * 1.12f + 0.012f}, 0.006f, wall);
            p.bar({{x + 0.40f, 1.05f, z + e * 1.13f}, {x + 0.40f, 1.05f, z + e * 1.18f}, {x + 0.40f, 1.20f, z + e * 1.18f}}, 0.014f, chrome(), 8);
        }
        // Suction and delivery, out to the tanks behind the side plating.
        pipe(p, {{x + s * 0.6f, 0.42f, z}, {s * 4.2f, 0.42f, z}, {s * 4.2f, 0.42f, -3.1f}, {s * 5.0f, 0.42f, -3.1f}}, 0.17f, sea);
        pipe(p, {{x + s * 0.3f, 2.02f, z}, {x + s * 0.3f, 2.48f, z}, {s * 4.45f, 2.48f, z}, {s * 4.45f, 2.48f, 2.9f}, {s * 5.0f, 2.48f, 2.9f}}, 0.11f, sea);
        pipe(p, {{x, 0.42f, z + 0.5f}, {x, 0.42f, 2.6f}, {0.0f, 0.42f - 0.3f, 2.6f}}, 0.09f, sea);
        // Conduit and the small lines along the deckhead.
        for (int k = 0; k < 5; ++k)
            p.bar({{s * (0.9f + 0.09f * float(k)), kRoof - 0.29f, -kH.z}, {s * (0.9f + 0.09f * float(k)), kRoof - 0.29f, kH.z}}, k == 2 ? 0.032f : 0.018f, k == 2 ? red : k == 4 ? brass() : rib, 8);
        // Fire buckets, sand, on hooks.
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 b{s * (1.9f + 0.40f * float(k)), 1.05f, 4.30f};
            p.turned(b, {{0.0f, 0}, {0.10f, 0.0f}, {0.15f, 0.27f}, {0.155f, 0.28f}, {0.14f, 0.27f}, {0.0f, 0.22f}}, red, 24);
            p.bar({b + glm::vec3(-0.15f, 0.27f, 0), b + glm::vec3(0, 0.46f, 0.10f), b + glm::vec3(0.15f, 0.27f, 0)}, 0.006f, gunmetal(), 6);
        }
        // Tool rack and oil cans by the desk.
        for (int k = 0; k < 6; ++k)
            p.bar({{s * (1.5f + 0.14f * float(k)), 1.75f, -4.44f}, {s * (1.5f + 0.14f * float(k)), 1.42f - 0.035f * float(k), -4.44f}}, 0.012f + 0.002f * float(k), chrome(), 8);
        for (int k = 0; k < 2; ++k)
            p.turned({s * (1.6f + 0.36f * float(k)), 0, -4.2f}, {{0.13f, 0}, {0.13f, 0.30f}, {0.05f, 0.38f}, {0.02f, 0.40f}, {0.012f, 0.56f}, {0, 0.56f}}, k ? rust : red, 20);
    }
    // Duckboards down the middle, wet and worn.
    for (float z = -3.4f; z < 3.9f; z += 0.16f)
        p.block({-0.62f, 0.02f, z}, {0.62f, 0.05f, z + 0.10f}, 0.006f, cloth(l.darkWood, {0.42f, 0.36f, 0.30f}));
    p.block({-0.75f, 0, 4.3f}, {0.75f, kRoof, 4.42f}, 0.01f, wall); // the bulkhead the door is in
    p.face({-0.42f, 0.12f, 4.295f}, {-0.42f, 1.97f, 4.295f}, {0.42f, 1.97f, 4.295f}, {0.42f, 0.12f, 4.295f}, black); // the dark stairs
    m_plant = std::make_unique<redline::Mesh>(p.data());

    Geo lamps; // caged bulkhead lamps
    for (const glm::vec3& a : {glm::vec3(-1.9f, 2.55f, 1.9f), glm::vec3(1.9f, 2.55f, 1.9f), glm::vec3(-1.9f, 2.55f, -2.6f), glm::vec3(1.9f, 2.55f, -2.6f)})
        lamps.ellipsoid(a, {0.09f, 0.11f, 0.09f}, {4.2f, 3.0f, 1.7f}, Material::Emissive, 18, 12);
    m_lit = std::make_unique<redline::Mesh>(lamps.data());

    m_engineer.dress = Dress::Labourer;
    m_engineer.seed = 4242;
}

void PumpRoom::solid(redline::MeshBuilder& b)
{
    auto box = [&](glm::vec3 lo, glm::vec3 hi) { b.box(kAt + lo, kAt + hi, glm::vec3(1.0f), Material::Plain); };
    const float X = kH.x, Z = kH.z;
    box({-X - 1, -1, -Z - 1}, {X + 1, 0, Z + 1});
    box({-X - 1, 0, -Z - 1}, {-X + 0.18f, 3, Z + 1});
    box({X - 0.18f, 0, -Z - 1}, {X + 1, 3, Z + 1});
    box({-X, 0, -Z - 1}, {X, 3, -Z + 0.05f});
    box({-X, 0, Z - 0.25f}, {X, 3, Z + 1});
    box(kDesk + glm::vec3(-0.6f, 0, -0.2f), kDesk + glm::vec3(0.6f, 1.8f, 0.25f));
    for (float s : {-1.0f, 1.0f}) {
        box({s * kSet.x - kSetHalf.x, 0, kSet.y - kSetHalf.y}, {s * kSet.x + kSetHalf.x, kSetHigh, kSet.y + kSetHalf.y});
        box({s * 1.8f - 0.35f, 0, -4.5f}, {s * 1.8f + 0.35f, 1.0f, -4.0f});
        box({std::min(s * 4.0f, s * 5.0f), 0, -3.3f}, {std::max(s * 4.0f, s * 5.0f), 0.62f, -2.9f});
    }
}

void PumpRoom::enter()
{
    m_round = Round::Away;
    m_clock = m_rng.range(28.0f, 46.0f);
    m_open = m_seen = 0.0f;
    m_atDesk = m_atDoor = false;
}

void PumpRoom::showRound(float seconds)
{
    m_blind = true;
    m_round = Round::In;
    m_open = 1.0f;
    m_engineer.at = {0, 0, std::max(kStop, 3.7f - seconds)};
    m_engineer.yaw = kPi;
}

bool PumpRoom::sees(const glm::vec3& you) const
{
    if (m_blind || (m_round != Round::In && m_round != Round::Look && m_round != Round::Out))
        return false;
    const glm::vec2 a{m_engineer.at.x, m_engineer.at.z}, b{you.x, you.z}, to = b - a;
    const float far = glm::length(to);
    if (far > 0.7f && glm::dot(to / far, glm::vec2(std::sin(m_engineer.yaw), std::cos(m_engineer.yaw))) < 0.25f)
        return false; // behind him
    return !hidden(a, b);
}

void PumpRoom::round(float dt, Ship& ship, Night& night)
{
    Person& e = m_engineer;
    auto step = [&](float toward) { // along the duckboards; true when there
        const float d = toward - e.at.z, go = std::clamp(d, -1.15f * dt, 1.15f * dt);
        const float want = d < 0 ? kPi : 0.0f;
        const float turn = std::remainder(want - e.yaw, kTau);
        e.yaw += std::clamp(turn, -dt * 3.2f, dt * 3.2f);
        if (std::abs(turn) > 0.6f) {
            e.speed = 0.0f;
            return false;
        }
        e.at.z += go;
        e.walk(std::abs(go), 1.15f);
        return std::abs(d) < 0.02f;
    };
    m_clock -= dt;
    m_open = std::clamp(m_open + (m_round == Round::In || m_round == Round::Look || m_round == Round::Out ? dt : -dt) * 1.4f, 0.0f, 1.0f);
    switch (m_round) {
    case Round::Away:
        if (m_clock > 0.0f)
            break;
        m_round = Round::Stairs;
        m_clock = 6.5f;
        night.sound("room/step_steel", kAt + kDoor);
        night.say("Boots on the ladder. Get out of sight.", 5.0f);
        break;
    case Round::Stairs:
        if (m_clock > 0.0f)
            break;
        m_round = Round::In;
        e.at = {0, 0, 3.75f};
        e.yaw = kPi;
        night.sound("ship/valve_crank", kAt + kDoor);
        break;
    case Round::In:
        if (m_open > 0.8f && step(kStop)) {
            m_round = Round::Look;
            m_clock = 4.0f;
            e.speed = 0.0f;
            if (std::abs(ship.pumping()) > 0.0f || std::abs(ship.ballast()) > 0.45f) {
                night.heat = std::min(99.0f, night.heat + 10.0f);
                night.say("\"Who's been at this?\" He writes it in the log.", 5.0f);
                ship.pump(0.0f);
            }
        }
        break;
    case Round::Look:
        if (m_clock <= 0.0f)
            m_round = Round::Out;
        break;
    case Round::Out:
        if (step(3.75f)) {
            m_round = Round::Away;
            m_clock = m_rng.range(45.0f, 80.0f);
            night.sound("ship/valve_crank", kAt + kDoor);
        }
        break;
    }
}

bool PumpRoom::update(float dt, const glm::vec3& feet, const glm::vec3& ahead, const redline::Window& w, Ship& ship, Night& night)
{
    const glm::vec3 you = feet - kAt;
    round(dt, ship, night);
    m_atDesk = std::abs(you.x) < 0.95f && you.z < kDesk.z + 1.25f && ahead.z < -0.3f;
    m_atDoor = std::abs(you.x) < 0.9f && you.z > 3.1f && ahead.z > 0.2f;
    if (m_atDesk) {
        const int to = int(w.wasKeyPressed(Key::Right)) - int(w.wasKeyPressed(Key::Left));
        if (to) { // one notch at a time: to port, stop, to starboard
            const float was = ship.pumping();
            ship.pump(std::clamp(std::round(was) + float(to), -1.0f, 1.0f));
            if (ship.pumping() != was)
                night.sound(ship.pumping() == 0.0f ? "metal/bang" : "ship/pump_motor", kAt + kDesk);
        }
    }
    m_lever += (ship.pumping() - m_lever) * (1.0f - std::exp(-dt * 9.0f));
    m_shaft += ship.pumping() * dt * 22.0f;
    m_wheel += ship.pumping() * dt * 0.8f;
    m_seen = sees(you) ? m_seen + dt : std::max(0.0f, m_seen - dt);
    return m_seen > 0.55f;
}

void PumpRoom::draw(const Stage& s, const People& people, const Ship& ship, const glm::vec3& eye, float seconds) const
{
    Stage r = s;
    r.at = s.world(kAt);
    r.put(m_shell.get(), glm::vec3(0.0f));
    const float shake = std::abs(ship.pumping()) * 0.0012f;
    r.put(m_plant.get(), {shake * std::sin(seconds * 151.0f), 0, shake * std::sin(seconds * 173.0f)});
    r.put(m_lit.get(), glm::vec3(0.0f));
    const float dip = 1.0f - 0.10f * std::abs(ship.pumping()) * (0.6f + 0.4f * std::sin(seconds * 23.0f)); // the motors drag the lights down
    for (const glm::vec3& a : {glm::vec3(-1.9f, 2.45f, 1.9f), glm::vec3(1.9f, 2.45f, 1.9f), glm::vec3(-1.9f, 2.45f, -2.6f), glm::vec3(1.9f, 2.45f, -2.6f)})
        r.lamp(a, glm::vec3(1.0f, 0.74f, 0.45f) * 5.0f * dip, 6.5f);

    auto about = [](float a, const glm::vec3& axis) { return glm::mat3(glm::rotate(glm::mat4(1.0f), a, axis)); };
    const glm::vec3 up{0, 1, 0}, out{0, 0, 1};
    // The desk: needles, lamps, lever. The tanks trade the same water.
    putKit(r, m_kit, "ballast_panel", kDesk);
    const float star = 0.5f + 0.5f * ship.ballast(), swing = radians(240.0f);
    putKit(r, m_kit, "ballast_panel.needle_port", kDesk + glm::vec3(-0.370f, 1.430f, 0.028f), about(radians(120.0f) - (1.0f - star) * swing, out));
    putKit(r, m_kit, "ballast_panel.needle_stbd", kDesk + glm::vec3(0.370f, 1.430f, 0.028f), about(radians(120.0f) - star * swing, out));
    putKit(r, m_kit, "ballast_panel.lever", kDesk + glm::vec3(0.105f * m_lever, 0.963f, 0.113f));
    if (ship.pumping() != 0.0f) {
        putKit(r, m_kit, "ballast_panel.glow_pump", kDesk);
        putKit(r, m_kit, ship.pumping() < 0 ? "ballast_panel.glow_port" : "ballast_panel.glow_stbd", kDesk);
    }
    if (std::abs(ship.ballast()) > 0.7f && std::fmod(seconds, 1.0f) < 0.5f) {
        putKit(r, m_kit, "ballast_panel.glow_alarm", kDesk);
        r.lamp(kDesk + glm::vec3(0.225f, 1.24f, 0.18f), glm::vec3(1.0f, 0.10f, 0.05f) * 1.4f, 3.0f);
    }
    r.lamp(kDesk + glm::vec3(0, 1.66f, 0.42f), glm::vec3(1.0f, 0.86f, 0.62f) * 1.2f, 2.2f);
    // The tank valves, one a side, forward of the sets.
    for (float side : {-1.0f, 1.0f}) {
        const glm::vec3 at{side * 3.1f, 0, -4.20f};
        putKit(r, m_kit, "ballast_valve", at);
        putKit(r, m_kit, "ballast_valve.wheel", at + glm::vec3(0, 1.05f, 0.30f), about(side * m_wheel, out));
    }
    // The door: its front faces the room. The leaf swings in.
    const glm::mat3 back = about(kPi, up);
    const glm::vec3 door = kDoor - glm::vec3(0, 0, 0.22f);
    putKit(r, m_kit, "watertight_door", door, back);
    const float k = glm::smoothstep(0.0f, 1.0f, m_open);
    const glm::mat3 leaf = back * about(radians(-110.0f) * k, up);
    const glm::vec3 hinge = door + back * glm::vec3(-0.5f, 0, 0.105f);
    putKit(r, m_kit, "watertight_door.leaf", hinge, leaf);
    const float turn = m_round == Round::Stairs ? std::clamp(1.2f - m_clock, 0.0f, 1.2f) * 5.0f : k * 6.0f;
    putKit(r, m_kit, "watertight_door.wheel", hinge + leaf * glm::vec3(0.5f, 1.045f, 0.107f), leaf * about(turn, out));
    if (m_open > 0.02f) // light from the stairs
        r.spot(door + glm::vec3(0, 1.8f, -0.1f), {0, -0.25f, -1.0f}, glm::vec3(1.0f, 0.85f, 0.6f) * 16.0f * k, 7.0f, 0.55f, 0.35f);

    if (m_round == Round::In || m_round == Round::Look || m_round == Round::Out) {
        const glm::vec3 down = ship.gravity();
        people.draw(r, m_engineer, eye, seconds, down);
        const glm::vec3 f{std::sin(m_engineer.yaw), 0, std::cos(m_engineer.yaw)}; // his torch
        r.spot(m_engineer.at + f * 0.35f + glm::vec3(0, 1.15f, 0), f + glm::vec3(0, -0.12f, 0), glm::vec3(1.0f, 0.93f, 0.75f) * 30.0f, 11.0f, 0.42f, 0.18f);
    }
}

void PumpRoom::hud(Hud& h, const Ship& ship) const
{
    h.disc({h.width() * 0.5f, 540.0f}, 2.5f, Hud::kCream.withAlpha(0.6f));
    if (m_seen > 0.0f)
        h.text("!", {h.width() * 0.5f, 430.0f}, 90.0f, Hud::kRed, redline::TextAlign::Center, Hud::Face::Deco);
    if (m_atDesk) {
        const float list = degrees(ship.list());
        char text[80];
        if (std::abs(list) < 0.05f)
            std::snprintf(text, sizeof text, "She sits level");
        else
            std::snprintf(text, sizeof text, "She lists %.1f degrees to %s", std::abs(list), list < 0 ? "port" : "starboard");
        h.text(text, {h.width() * 0.5f, 110.0f}, 32.0f, Hud::kGold, redline::TextAlign::Center);
        const std::string now = ship.pumping() < 0 ? "Pumping to port" : ship.pumping() > 0 ? "Pumping to starboard" : "Pump stopped";
        h.keys({{"Left / Right", now}});
    } else if (m_atDoor)
        h.keys({{"E", doorBusy() ? "He's on the ladder" : "Back up to the club"}});
}

} // namespace deck
