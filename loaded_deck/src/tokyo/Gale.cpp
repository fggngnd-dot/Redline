#include "Gale.h"

#include "../ship/Stage.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace deck::tokyo {
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {
constexpr float kNear = 45.0f;
constexpr glm::vec3 kUp{0, 1, 0};

// What each light thing weighs and the gust, m/s where it stands, that has it over.
struct Loose { float mass, goes; };
Loose looseOf(const std::string& name)
{
    if (name == "dustbin_poly") return {2.6f, 11.5f};
    if (name == "beer_crate_empty") return {2.2f, 14.0f};
    if (name == "works_board") return {4.0f, 12.5f};
    if (name == "litter_basket") return {7.0f, 18.5f};
    return {16.0f, 14.5f}; // a bicycle on its stand
}
float chance(const glm::vec3& p) { return glm::fract(std::abs(std::sin(p.x * 12.9898f + p.z * 78.233f)) * 43758.547f); }
} // namespace

Gale::Gale(const City& city, redline::physics::PhysicsWorld& physics, const Kit& streetKit) : m_city(city), m_physics(physics), m_kit(streetKit), m_wind(city) {}
Gale::~Gale() { again(); }

void Gale::again()
{
    for (Thing& t : m_things)
        m_physics.removeAndDestroy(t.body);
    m_things.clear();
    m_bits.clear();
    m_held.clear();
    m_rock.clear();
    m_swing.clear();
    m_cues.clear();
    m_you = {};
    m_filled = false;
}

const std::pair<glm::vec3, glm::vec3>& Gale::bounds(const std::string& name)
{
    auto [it, fresh] = m_bounds.try_emplace(name);
    if (fresh) {
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const redline::Vertex& v : m_kit.data(name).vertices)
            lo = glm::min(lo, v.position), hi = glm::max(hi, v.position);
        it->second = lo.x > hi.x ? std::pair{glm::vec3(0, 0.3f, 0), glm::vec3(0.25f, 0.3f, 0.25f)} : std::pair{(lo + hi) * 0.5f, glm::max((hi - lo) * 0.5f, glm::vec3(0.03f))};
    }
    return it->second;
}

void Gale::cue(const char* name, const glm::vec3& at, float gain, float near, float pitch)
{
    if (m_cues.size() < 24 && glm::distance(at, m_eye) < 200.0f)
        m_cues.push_back({name, at, gain, near, pitch});
}

// Bins, crates, boards, bicycles: they stand until a gust is more than their weight and their feet can hold.
void Gale::knock(StreetThings& things)
{
    const int cx = int(std::floor(m_feet.x / kChunk)), cz = int(std::floor(m_feet.z / kChunk));
    for (int x = cx - 1; x <= cx + 1; ++x)
        for (int z = cz - 1; z <= cz + 1; ++z) {
            const City::Cell* c = m_city.cell({x, z});
            if (!c)
                continue;
            for (const City::Set& s : c->sets) {
                const char* name = StreetThings::light(s);
                if (!name || m_things.size() >= 48 || glm::distance(s.at, m_feet) > kNear || things.loose.count(&s))
                    continue;
                const Loose l = looseOf(name);
                const bool bicycle = l.mass > 10.0f; // only goes over sideways
                const glm::vec3 v = m_wind.at(s.at + glm::vec3(0, 0.8f, 0)), side = yawed(s.yaw) * glm::vec3(1, 0, 0);
                if ((bicycle ? std::abs(glm::dot(v, side)) : glm::length(glm::vec2(v.x, v.z))) < l.goes * (0.85f + 0.45f * chance(s.at)))
                    continue;
                const auto& [mid, half] = bounds(name);
                Thing t;
                t.name = name;
                t.middle = mid;
                t.half = half;
                t.mass = l.mass;
                const glm::quat q = glm::angleAxis(s.yaw, kUp);
                const glm::vec3 h = glm::max(half * 0.94f, glm::vec3(0.04f)), at = s.at + q * mid;
                t.body = m_physics.addDynamic(new JPH::BoxShape(toJolt(h), 0.02f), at + glm::vec3(0, 0.03f, 0), q, l.mass, 0.45f, 0.25f);
                m_physics.bodies().AddImpulse(t.body, toJolt(glm::vec3(v.x, 0, v.z) * (l.mass * 0.05f)), JPH::RVec3(toJolt(at + glm::vec3(0, half.y * 0.8f, 0))));
                m_things.push_back(t);
                things.loose.insert(&s);
                ++m_knocked;
                if (bicycle)
                    cue("street/bicycle_bell", s.at, 0.25f, 3.0f, 0.9f);
            }
        }
}

void Gale::update(float dt, const glm::vec3& feet, const glm::vec3& eye, float hour, float seconds, bool outside, StreetThings& things)
{
    m_feet = feet;
    m_eye = eye;
    m_seconds = seconds;
    m_dt = dt;
    m_outside = outside;
    if (!outside)
        return;
    m_wind.now(hour, seconds, eye);
    litter(dt);
    for (size_t i = 0, n = m_bits.size(); i < n; ++i) {
        fly(m_bits[i], dt);
        if (m_bits[i].kind == Bit::Count) { // a tile has met the road
            const glm::vec3 at = m_bits[i].f.at, v = m_bits[i].f.speed;
            for (int k = 0; k < 5; ++k)
                toss(Bit::TilePiece, at + glm::vec3(0, 0.05f, 0), v * 0.35f + glm::vec3(m_rng.range(-1.6f, 1.6f), m_rng.range(0.4f, 1.8f), m_rng.range(-1.6f, 1.6f)), k);
        }
    }
    if ((m_knock -= dt) < 0.0f) {
        m_knock = 0.2f;
        const auto from = std::chrono::steady_clock::now();
        knock(things);
        m_slowest = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        auto forget = [&](auto& map) { std::erase_if(map, [&](const auto& h) { return seconds - h.second.seen > 4.0f || h.second.seen > seconds; }); };
        forget(m_held);
        forget(m_rock);
        forget(m_swing);
        forget(m_sheets);
    }
    JPH::BodyInterface& bodies = m_physics.bodies();
    std::erase_if(m_things, [&](const Thing& t) {
        const glm::vec3 at = toGlm(JPH::Vec3(bodies.GetPosition(t.body)));
        const bool gone = glm::distance(at, feet) > 85.0f || at.y < -3.0f;
        if (gone)
            m_physics.removeAndDestroy(t.body);
        return gone;
    });
    for (Thing& t : m_things) {
        const glm::vec3 at = toGlm(JPH::Vec3(bodies.GetCenterOfMassPosition(t.body))), v = toGlm(bodies.GetLinearVelocity(t.body));
        const glm::mat3 r = glm::mat3_cast(toGlm(bodies.GetRotation(t.body)));
        const glm::vec3 air = m_wind.at(at + glm::vec3(0, 0.3f, 0)) * 0.85f - v;
        const float w = glm::length(air);
        // The face it shows the wind, from the box round it; a bicycle's lets most of it through.
        const glm::vec3 to = w > 0.01f ? glm::transpose(r) * (air / w) : glm::vec3(0.0f);
        const float area = 4.0f * (std::abs(to.x) * t.half.y * t.half.z + std::abs(to.y) * t.half.x * t.half.z + std::abs(to.z) * t.half.x * t.half.y) * (t.mass > 10.0f ? 0.32f : 0.9f);
        const glm::vec3 f = air * (0.5f * kAir * 1.05f * area * w);
        if (bodies.IsActive(t.body) || glm::length(f) > 0.4f * t.mass * kG) {
            bodies.AddForce(t.body, toJolt(f + glm::vec3(0, glm::length(f) * 0.12f, 0)), JPH::RVec3(toJolt(at + glm::vec3(0, t.half.y * 0.25f, 0))));
            if (const float hit = glm::length(v - t.was); hit > 1.8f && t.quiet <= 0.0f) {
                cue(t.mass > 5.0f ? "metal/crunch" : "metal/bang", at, std::min(0.5f, 0.08f * hit), 4.0f, t.mass > 5.0f ? 1.2f : 1.5f);
                t.quiet = 0.35f;
            }
        }
        t.quiet -= dt;
        t.was = v;
    }
}

glm::vec3 Gale::walk(float dt, const glm::vec3& feet, const glm::vec3& go)
{
    if (!m_outside)
        return go;
    const glm::vec3 v = m_wind.at(feet + glm::vec3(0, 1.1f, 0));
    const glm::vec2 out = m_you.step(dt, {v.x, v.z}, {go.x, go.z});
    return {out.x, go.y, out.y};
}

void Gale::sway(glm::vec3& eye, glm::vec3& up) const
{
    if (!m_outside)
        return;
    const glm::vec2 lean = m_you.lean();
    up = glm::normalize(up + glm::vec3(lean.x, 0, lean.y) * 0.22f - glm::vec3(m_you.slide.x, 0, m_you.slide.y) * 0.02f);
    const float shake = std::min(glm::length(m_you.brace) / 260.0f, 1.0f);
    eye += glm::vec3(lean.x, 0, lean.y) * 0.35f +
           glm::vec3(std::sin(m_seconds * 7.3f), 0.6f * std::sin(m_seconds * 9.1f + 1.0f), std::sin(m_seconds * 6.1f + 2.0f)) * (0.006f * shake * shake);
}

void Gale::push(JPH::BodyID id, Model m)
{
    if (!m_outside || id.IsInvalid())
        return;
    JPH::BodyInterface& b = m_physics.bodies();
    const Garage::Spec& s = Garage::spec(m);
    const glm::vec3 at = toGlm(JPH::Vec3(b.GetCenterOfMassPosition(id)));
    const glm::mat3 turn = glm::mat3_cast(toGlm(b.GetRotation(id)));
    const glm::vec3 speed = toGlm(b.GetLinearVelocity(id));
    aero::Push p = aero::vehicle(m_wind.at(at + glm::vec3(0, 0.6f, 0)), speed, turn, s.size, 0.45f * s.size.x * s.size.y);
    // Anybody driving holds a few degrees into a steady wind without thinking, which keys can't do:
    // hands take up most of it in under a second, and what's left to feel is the gusts. Standing
    // still, the tyres hold it and it only rocks.
    const glm::vec2 now{glm::dot(p.force, turn[0]), p.torque.y};
    m_hands += (now - m_hands) * std::min(m_dt / 0.6f, 1.0f);
    const glm::vec2 felt = (now - m_hands * 0.85f) * glm::smoothstep(0.5f, 5.0f, glm::length(speed));
    p.force += turn[0] * (felt.x - now.x);
    p.torque.y = felt.y;
    if (glm::length(p.force) < 15.0f)
        return;
    b.AddForce(id, toJolt(p.force));
    b.AddTorque(id, toJolt(p.torque));
}

glm::vec2 Gale::rock(uint32_t id, Model m, const glm::vec3& at, const glm::mat3& turn, float speed)
{
    if (!m_outside || glm::distance(at, m_eye) > 110.0f)
        return glm::vec2(0.0f);
    Rocking& r = m_rock[id];
    if (r.seen == m_seconds)
        return {r.roll, r.drift};
    r.seen = m_seconds;
    const Garage::Spec& s = Garage::spec(m);
    const aero::Push p = aero::vehicle(m_wind.at(at + glm::vec3(0, s.size.y * 0.6f, 0)), turn[2] * speed, turn, s.size, 0.0f);
    const float side = glm::dot(p.force, turn[0]) / (s.mass * kG), dt = std::min(m_dt, 0.034f); // + pushes it to its left (+x)
    if (m == Model::Scooter) { // he leans into it, late, and wanders
        r.rate += ((std::clamp(side * 0.5f, -0.30f, 0.30f) - r.roll) * 40.0f - r.rate * 7.0f) * dt;
        r.drift += (std::clamp(side - r.roll * 1.6f, -0.5f, 0.5f) * 1.4f - r.drift) * dt * 1.8f;
    } else { // on its springs, a hertz and a bit, not much damped
        const bool tram = m == Model::Tram;
        const float want = std::clamp(-side * 0.25f * s.size.y / s.size.x, -0.07f, 0.07f) * (tram ? 0.35f : 1.0f);
        r.rate += ((want - r.roll) * 58.0f - r.rate * 3.8f) * dt;
        r.drift += ((tram ? 0.0f : std::clamp(side * 0.35f, -0.16f, 0.16f)) * std::min(speed / 5.0f, 1.0f) - r.drift) * dt * 1.5f;
    }
    r.roll += r.rate * dt;
    return {r.roll, r.drift};
}

glm::mat3 Gale::swing(const City::Set& s)
{
    if (!m_outside)
        return glm::mat3(1.0f);
    Swinging& w = m_swing[&s];
    if (w.seen != m_seconds) {
        const glm::vec3 v = m_wind.at(s.at - glm::vec3(0, 0.3f, 0));
        const float l = glm::length(glm::vec2(v.x, v.z)), dt = std::min(m_dt, 0.034f);
        const glm::vec2 to = l > 0.1f ? glm::vec2(v.x, v.z) / l * std::atan(0.0045f * l * l) : glm::vec2(0.0f); // paper and a bulb: half a kilo
        w.v += ((to - w.a) * 30.0f - w.v * 1.5f) * dt;
        w.a += w.v * dt;
        // Not through the wall it hangs in front of.
        const glm::vec2 n{std::sin(s.yaw), std::cos(s.yaw)};
        if (const float in = glm::dot(w.a, n); in < -0.55f) {
            w.a -= n * (in + 0.55f);
            w.v -= n * (std::min(glm::dot(w.v, n), 0.0f) * 1.3f);
        }
        if (const float a = glm::length(w.a); a > 1.25f) {
            w.a *= 1.25f / a;
            w.v *= 0.5f;
        }
        w.seen = m_seconds;
    }
    const float a = glm::length(w.a);
    return a < 1e-3f ? glm::mat3(1.0f) : glm::mat3_cast(glm::angleAxis(a, glm::cross(glm::vec3(0, -1, 0), glm::vec3(w.a.x, 0, w.a.y) / a)));
}

// An umbrella in somebody's hand: what the wind makes of it.
void Gale::hold(Held& h, uint32_t seed, int kind, const glm::vec3& feet, const glm::vec3& hand, const glm::vec3& moving, float dt, bool& umbrella, glm::vec3& shaft, uint8_t& brolly)
{
    using Shape = aero::Umbrella::Shape;
    if (h.furled || h.umbrella.shape == Shape::Gone)
        umbrella = false;
    if (!umbrella)
        return;
    const glm::vec3 v = m_wind.at(feet + glm::vec3(0, 1.9f, 0));
    const Shape now = h.umbrella.step(dt, v - moving, seed, kind < 2);
    shaft = h.umbrella.shaft;
    brolly = uint8_t(h.umbrella.shape);
    m_turned += now == Shape::InsideOut || (now == Shape::Wrecked && kind < 2);
    const bool useless = h.umbrella.shape == Shape::Wrecked && (h.broken += dt) > 5.0f + float(seed % 9u);
    if (now == Shape::Gone || useless) { // out of the hand and away down the street, or thrown down
        h.umbrella.shape = Shape::Gone;
        umbrella = false;
        ++m_lost;
        toss(Bit::Brolly, hand + h.umbrella.shaft * 0.75f, useless ? v * 0.3f : v * 0.5f + glm::vec3(0, 2.2f, 0), kind + 4);
    } else if (h.umbrella.shape == Shape::Whole && h.umbrella.strain > 0.8f && seed % 4u != 0 && m_rng.unit() < dt * 0.6f)
        h.furled = true; // got it down in time
}

void Gale::carry(Actor& a, float dt)
{
    a.shaft = glm::vec3(0.0f);
    a.brolly = 0;
    if (!m_outside || !a.umbrella)
        return;
    const auto [it, fresh] = m_held.try_emplace(0x80000000u | (a.seed * 64u + uint32_t(a.role)));
    Held& h = it->second;
    h.seen = m_seconds;
    const glm::vec3 ahead{std::sin(a.yaw), 0, std::cos(a.yaw)};
    if (const glm::vec3 v = m_wind.at(a.at + glm::vec3(0, 1.2f, 0)); fresh)
        h.furled = glm::length(glm::vec2(v.x, v.z)) * 1.35f > aero::umbrellaTurnsAt(a.seed, umbrellaKind(a) < 2);
    hold(h, a.seed, umbrellaKind(a), a.at, a.at + glm::vec3(0, 1.16f, 0) + ahead * 0.25f, ahead * a.speed, dt, a.umbrella, a.shaft, a.brolly);
}

const Cloth& Gale::sheet(uint32_t id, const glm::vec3& middle, const glm::vec3& faces, float weight, float give)
{
    Sheet& s = m_sheets[id];
    if (s.seen != m_seconds) {
        s.seen = m_seconds;
        const glm::vec3 v = m_outside ? m_wind.at(middle) : glm::vec3(0.0f);
        s.cloth.step(m_dt, glm::dot(v, faces), glm::length(v), weight, give);
    }
    return s.cloth;
}

glm::vec3 Gale::struck()
{
    const glm::vec3 s = m_struck;
    m_struck = glm::vec3(0.0f);
    return s;
}

Crowd::Blown Gale::carry(Person& p, float dt)
{
    Crowd::Blown out;
    p.shaft = glm::vec3(0.0f);
    p.brolly = 0;
    p.lean = glm::vec2(0.0f);
    p.hunch = 0.0f;
    if (!m_outside)
        return out;
    const auto [it, fresh] = m_held.try_emplace(p.seed & 0x7fffffffu);
    Held& h = it->second;
    h.seen = m_seconds;
    const glm::vec3 v = m_wind.at(p.at + glm::vec3(0, 1.2f, 0)), ahead{std::sin(p.yaw), 0, std::cos(p.yaw)};
    const float w = glm::length(glm::vec2(v.x, v.z));
    const int kind = p.umbrellaKind();
    if (fresh) { // by the time it blows like this at the corner, most have given up on theirs
        h.furled = w * 1.35f > aero::umbrellaTurnsAt(p.seed, kind < 2) * (p.seed % 4u == 0 ? 1.25f : 0.85f);
        h.feet.brace = glm::vec2(v.x, v.z) * (0.5f * kAir * aero::kPersonArea * w);
    }
    hold(h, p.seed, kind, p.at, p.hand == glm::vec3(0.0f) ? p.at + glm::vec3(0, 1.3f, 0) : p.hand, ahead * p.speed, dt, p.umbrella, p.shaft, p.brolly);
    const float extra = p.umbrella ? h.umbrella.area() : 0.0f;
    const glm::vec2 go = glm::vec2(ahead.x, ahead.z) * std::max(p.speed, 0.6f);
    const glm::vec2 got = h.feet.step(dt, {v.x, v.z}, go, extra);
    out.pace = std::clamp(glm::dot(got - h.feet.slide, go) / glm::dot(go, go), 0.10f, 1.3f);
    out.shove = h.feet.slide * 0.9f;
    p.lean = glm::clamp(h.feet.lean() * 0.85f - h.feet.slide * 0.05f, glm::vec2(-0.30f), glm::vec2(0.30f));
    p.hunch = glm::smoothstep(7.0f, 17.0f, std::sqrt(glm::length(h.feet.brace) / (0.5f * kAir * aero::kPersonArea)));
    return out;
}

void Gale::draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const
{
    if (!m_outside)
        return;
    const Stage world{glm::mat3(1.0f), glm::vec3(0.0f), &out, &lights, nullptr};
    glm::vec3 spark(0.0f);
    int sparks = 0;
    for (const Flying& b : m_bits) {
        const float far = glm::distance(b.f.at, eye), big = std::max(b.f.size.x, b.f.size.y);
        if (b.kind == Bit::Count || far > 25.0f + 130.0f * big || (b.kind == Bit::Glass && far > 22.0f))
            continue;
        const auto& all = m_mesh[size_t(b.kind)];
        if (all.empty())
            continue;
        world.put(all[size_t(b.look) % all.size()].get(), b.f.at, glm::mat3_cast(b.f.turn));
        if (b.kind == Bit::Spark)
            spark += b.f.at, ++sparks;
    }
    if (sparks) // they light what they fall past
        world.lamp(spark / float(sparks), glm::vec3(3.0f, 2.1f, 1.2f) * std::min(float(sparks) * 0.12f, 1.6f), 9.0f);
    JPH::BodyInterface& bodies = m_physics.bodies();
    for (const Thing& t : m_things) {
        const glm::mat3 r = glm::mat3_cast(toGlm(bodies.GetRotation(t.body)));
        const glm::vec3 at = toGlm(JPH::Vec3(bodies.GetPosition(t.body))) - r * t.middle;
        for (const Kit::Piece& k : m_kit.whole(glm::distance(at, eye) > 28.0f ? t.name + ".far" : t.name))
            world.put(k.mesh, at, r, {0, 0, 0, k.glass ? 32.0f : 0.0f});
    }
}

void Gale::sound(Sound& s)
{
    if (!m_outside) {
        m_cues.clear();
        return;
    }
    if (m_wind.mean() > 9.0f && s.chance(4.0f)) // a recording's first asking only fetches it
        for (const char* name : {"metal/tear", "metal/bang", "metal/crash", "metal/crunch", "street/crockery", "glass/tube_break", "cloth/crack"})
            s.once(name, m_eye, 0.0f, 1.0f);
    for (const Cue& c : m_cues)
        s.once(c.name, c.at, c.gain, c.near, c.pitch);
    m_cues.clear();
    // Loose iron somewhere up on the roofs, rattling as long as it blows.
    const float w = m_wind.mean() * m_wind.gust(m_eye);
    if (w > 12.0f) {
        const glm::vec2 cell = glm::floor(glm::vec2(m_eye.x, m_eye.z) / 60.0f + 0.5f) * 60.0f;
        const float h = chance({cell.x, 0, cell.y});
        s.from("metal/flapping_1", 900000u + uint32_t(int(cell.x) * 7919 + int(cell.y)), {cell.x + 25.0f * h, 11.0f, cell.y + 20.0f * (1.0f - h)}, 0.5f * glm::smoothstep(12.0f, 26.0f, w), 7.0f, 0.9f + 0.2f * h);
    }
    uint32_t id = 0;
    for (const Flying& b : m_bits)
        if (b.kind == Bit::Tin && !b.down)
            s.from("metal/flapping_1", ++id, b.f.at, 0.7f, 5.0f);
}

std::string Gale::roll() const
{
    size_t flying = 0;
    for (const Flying& b : m_bits)
        flying += !b.down;
    char line[240];
    const glm::vec3 v = m_wind.at(m_feet + glm::vec3(0, 1.5f, 0));
    std::snprintf(line, sizeof line, "Wind %.1f m/s here of %.1f in the open; %zu things in the air, %zu on the ground, %zu knocked loose (%d in all), %d umbrellas turned, %d lost",
                  double(glm::length(v)), double(m_wind.mean() * m_wind.gust(m_feet)), flying, m_bits.size() - flying, m_things.size(), m_knocked, m_turned, m_lost);
    return line;
}

} // namespace deck::tokyo
