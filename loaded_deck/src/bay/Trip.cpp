#include "Trip.h"
#include "tokyo/Drivers.h"

#include "../Geo.h"
#include "../Look.h"
#include "../tokyo/Signs.h"
#include "Liner.h"

#include <algorithm>

namespace deck {

namespace {
// The Harumi quay runs south-west; the water is on its north-west side.
constexpr glm::vec2 kQuay{605.0f, 2305.4f}, kAlong{-0.7699f, 0.6381f}, kOut{-0.6381f, -0.7699f};
constexpr glm::vec2 kShip{Aboard::kAnchorage.x, Aboard::kAnchorage.z};
glm::vec2 berth() { return kQuay + kOut * 2.6f + kAlong * 1.0f; }
glm::vec2 alongside() { return kShip + glm::vec2(Liner::kPlatform.z, -(Liner::kPlatform.x + 2.65f)); }
glm::mat4 landing() // x along the quay, +z to the land side (the front you come up to)
{
    const glm::vec3 x{-kAlong.x, 0, -kAlong.y}, z{-kOut.x, 0, -kOut.y};
    const glm::vec2 at = kQuay - kOut * 4.6f;
    return glm::mat4(glm::vec4(x, 0), glm::vec4(0, 1, 0, 0), glm::vec4(z, 0), glm::vec4(at.x, tokyo::kPave, at.y, 1));
}
glm::vec2 spline(const std::vector<glm::vec2>& p, float s, glm::vec2* d) // s 0..1, evenly in distance
{
    auto at = [&](float u) {
        const int n = int(p.size()) - 1, i = std::clamp(int(u), 0, n - 1);
        const float t = u - float(i);
        const glm::vec2 a = i ? p[size_t(i - 1)] : 2.0f * p[0] - p[1], b = p[size_t(i)], c = p[size_t(i + 1)], e = i + 2 <= n ? p[size_t(i + 2)] : 2.0f * c - b;
        return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - e) * t * t + (3.0f * b - a - 3.0f * c + e) * t * t * t);
    };
    constexpr int kSteps = 240;
    const float most = float(p.size() - 1);
    float total = 0.0f;
    float sum[kSteps + 1] = {0.0f};
    for (int i = 1; i <= kSteps; ++i)
        sum[i] = total += glm::distance(at(most * float(i) / kSteps), at(most * float(i - 1) / kSteps));
    const float want = glm::clamp(s, 0.0f, 1.0f) * total;
    int i = 1;
    while (i < kSteps && sum[i] < want)
        ++i;
    const float u = most * (float(i - 1) + (want - sum[i - 1]) / std::max(sum[i] - sum[i - 1], 1e-4f)) / kSteps;
    if (d)
        *d = glm::normalize(at(std::min(u + 0.02f, most)) - at(std::max(u - 0.02f, 0.0f)));
    return at(u);
}
} // namespace

Trip::Trip(tokyo::City& city, redline::physics::PhysicsWorld&)
{
    // Nothing built on the landing, and something to bump into.
    city.clear(kQuay - kOut * 11.0f, 15.0f);
    const float turn = std::atan2(-kOut.x, -kOut.y);
    const glm::mat4 m = landing();
    auto block = [&](glm::vec3 at, glm::vec2 half, float high) {
        const glm::vec4 p = m * glm::vec4(at, 1);
        if (auto* c = city.cellFor({p.x, p.z}))
            c->blocks.push_back({{p.x, p.z}, half, turn, tokyo::kPave, tokyo::kPave + high});
    };
    block({-3.6f, 0, 0}, {1.3f, 1.2f}, 2.9f); // the ticket hut
    for (float x : {-2.0f, 3.2f})
        block({x, 0, 1.2f}, {0.12f, 0.12f}, 3.2f);
}

void Trip::build()
{
    const Look& l = look();
    const Skin wood = cloth(l.darkWood, {0.55f, 0.48f, 0.42f}), white = cloth(l.plaster, {0.72f, 0.70f, 0.64f}), tin = cloth(l.steel, {0.20f, 0.30f, 0.28f}), iron = finish::gunmetal(),
               deckWood = cloth(l.parquet, {0.45f, 0.40f, 0.35f});
    Geo g, lit;
    // Hut and canopy.
    g.block({-4.9f, 0, -1.2f}, {-2.3f, 0.95f, 1.2f}, 0.02f, wood);
    g.block({-4.9f, 0.95f, -1.2f}, {-4.7f, 2.6f, 1.2f}, 0.02f, white);
    g.block({-2.5f, 0.95f, -1.2f}, {-2.3f, 2.6f, 1.2f}, 0.02f, white);
    g.block({-4.9f, 0.95f, -1.2f}, {-2.3f, 2.6f, -1.05f}, 0.02f, white);
    g.block({-4.9f, 2.1f, 1.05f}, {-2.3f, 2.6f, 1.2f}, 0.02f, white);
    g.block({-4.8f, 0.95f, 0.95f}, {-2.4f, 1.0f, 1.45f}, 0.01f, wood); // the counter
    lit.face({-4.7f, 1.0f, -1.0f}, {-2.5f, 1.0f, -1.0f}, {-2.5f, 2.55f, -1.0f}, {-4.7f, 2.55f, -1.0f}, glow({1.1f, 0.78f, 0.42f}));
    for (float x : {-2.0f, 3.2f})
        for (float z : {-1.2f, 1.2f})
            g.block({x - 0.07f, 0, z - 0.07f}, {x + 0.07f, 3.2f, z + 0.07f}, 0.01f, wood);
    g.block({-5.4f, 3.2f, -2.0f}, {3.9f, 3.36f, 1.9f}, 0.03f, tin);
    for (float x = -5.2f; x < 3.9f; x += 0.45f)
        g.bar({{x, 3.38f, -2.0f}, {x, 3.38f, 1.9f}}, 0.05f, tin, 6);
    for (float x : {-1.0f, 2.2f})
        lit.block({x - 0.6f, 3.10f, -0.05f}, {x + 0.6f, 3.16f, 0.05f}, 0.01f, glow({7.0f, 7.4f, 7.2f}));
    // Steps in the quay down to the boat, bollards, tyres to lie against.
    for (int i = 0; i < 9; ++i)
        g.block({-0.9f, -0.20f * float(i + 1) - 0.1f, -4.7f - 0.0f * float(i) - 0.26f * float(i + 1)}, {0.9f, -0.20f * float(i + 1), -4.4f - 0.26f * float(i)}, 0.01f, deckWood);
    for (float x : {-1.0f, 1.0f})
        g.bar({{x, 1.0f, -4.2f}, {x, 0.95f, -4.7f}, {x, -0.85f, -7.0f}}, 0.035f, iron, 8);
    for (float x : {-7.0f, 7.5f})
        g.turned({x, 0, -3.8f}, {{0.24f, 0}, {0.2f, 0.08f}, {0.16f, 0.35f}, {0.25f, 0.45f}, {0.22f, 0.55f}, {0, 0.58f}}, iron, 20);
    for (float x = -8.0f; x < 9.0f; x += 2.6f) {
        std::vector<glm::vec3> ring;
        for (int k = 0; k < 16; ++k)
            ring.push_back({x + 0.38f * std::sin(kTau * float(k) / 16), -1.7f + 0.38f * std::cos(kTau * float(k) / 16), -4.75f});
        g.bar(ring, 0.12f, {{0.02f, 0.02f, 0.02f}, redline::Material::Plain, -1}, 10, true);
    }
    redline::MeshData tubes;
    if (const tokyo::SignEntry* e = tokyo::findSign("launch_pier")) {
        const glm::mat4 place = glm::translate(glm::mat4(1.0f), {-0.7f, 4.35f, 1.75f});
        tokyo::addSignBody(g, *e, place);
        for (const redline::neon::Sign& s : tokyo::placeSign(*e, 5, place)) {
            redline::neon::buildMesh(s, tubes);
            for (const auto& t : redline::neon::tubeLights(s, 3))
                m_neonLights.push_back(t);
        }
    }
    m_shed = std::make_unique<redline::Mesh>(g.data());
    m_lit = std::make_unique<redline::Mesh>(lit.data());
    if (!tubes.indices.empty())
        m_neon = std::make_unique<redline::Mesh>(tubes);
}

void Trip::start(Going g)
{
    m_going = g;
    m_t = 0.0f;
    m_cut = false;
    m_yaw = m_pitch = 0.0f;
}

glm::vec2 Trip::pier()
{
    const glm::vec4 at = landing()[3];
    return {at.x, at.z};
}

bool Trip::atLanding(const glm::vec3& feet) const
{
    const glm::vec4 p = glm::inverse(landing()) * glm::vec4(feet, 1);
    return p.x > -2.6f && p.x < 3.6f && p.z > -4.8f && p.z < 1.9f;
}

glm::vec3 Trip::ashore(float* yaw) const
{
    const glm::vec4 p = landing() * glm::vec4(0.4f, 0.05f, -2.4f, 1);
    if (yaw)
        *yaw = std::atan2(-kOut.x, kOut.y); // toward the street
    return glm::vec3(p);
}

glm::vec2 Trip::course(float t, glm::vec2* heading) const
{
    // Out: away from the quay and down the channel; then (after the cut) along the
    // whole of her starboard side to the ladder. Back is the same water, homeward.
    const std::vector<glm::vec2> channel{berth(), berth() + kAlong * 14.0f + kOut * 1.5f, {520, 2350}, {440, 2408}, {384, 2466}, {368, 2540}, {380, 2660}};
    const glm::vec2 a = alongside();
    const std::vector<glm::vec2> approach{{400, 3440}, {452, 3570}, {560, 3654}, {660, a.y - 5.0f}, {a.x - 30.0f, a.y - 1.0f}, a};
    const std::vector<glm::vec2> leaving{a, {a.x + 26.0f, a.y - 4.0f}, {a.x + 80.0f, a.y - 40.0f}, {a.x + 90.0f, a.y - 130.0f}, {a.x + 40.0f, a.y - 240.0f}};
    const std::vector<glm::vec2> home{{372, 2660}, {362, 2540}, {388, 2452}, {452, 2388}, {540, 2325}, berth() - kAlong * 0.0f + kOut * 1.0f, berth()};
    auto ease = [](float u, bool from) { // away from rest, or coming to it
        u = glm::clamp(u, 0.0f, 1.0f);
        return from ? u * u * (1.6f - 0.6f * u) : 1.0f - (1.0f - u) * (1.0f - u) * (1.0f + 0.6f * u);
    };
    const bool first = t < kLeg[0];
    const float u = first ? t / kLeg[0] : (t - kLeg[0]) / (kLeg[1] - 2.0f);
    if (m_going == Going::Out)
        return first ? spline(channel, ease(u, true) * 0.8f, heading) : spline(approach, ease(u, false), heading);
    return first ? spline(leaving, ease(u, true) * 0.9f, heading) : spline(home, ease(u, false), heading);
}

// She takes the mean slope of the water under her, and lifts her bow with speed.
void Trip::float_(const Bay& bay, glm::vec2 at, float heading, float dt)
{
    const glm::vec2 f{std::sin(heading), std::cos(heading)}, r{f.y, -f.x}; // + = the vehicle's left
    const float bow = bay.height(at + f * 4.4f), stern = bay.height(at - f * 4.4f), left = bay.height(at + r * 1.3f), right = bay.height(at - r * 1.3f), mid = bay.height(at);
    const float ease = 1.0f - std::exp(-dt * 4.0f);
    m_lift += ((bow + stern + left + right + mid) * 0.2f - m_lift) * ease;
    const glm::vec2 want{std::atan((bow - stern) / 8.8f) + 0.0045f * m_speed, std::atan((left - right) / 2.6f) * 0.55f};
    m_tilt += (want - m_tilt) * ease;
    m_heading = heading;
    m_at = {at.x, tokyo::kSea + m_lift, at.y};
    m_turn = yawed(heading) * glm::mat3(glm::rotate(glm::mat4(1.0f), -m_tilt.x, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1.0f), m_tilt.y, glm::vec3(0, 0, 1)));
}

void Trip::rest(const Bay& bay, float dt)
{
    m_speed = 0.0f;
    float_(bay, berth(), std::atan2(kAlong.x, kAlong.y), dt);
}

Trip::Arrived Trip::update(float dt, const redline::Window& w, const Bay& bay, float& hour)
{
    if (w.isCursorCaptured()) {
        m_yaw += w.mouseDelta().x * 0.0022f;
        m_pitch = std::clamp(m_pitch - w.mouseDelta().y * 0.0022f, -1.0f, 1.0f);
    }
    if (w.wasKeyPressed(redline::Key::E) && m_t > 1.5f) // to the cut, then to the end
        m_t = m_t < kLeg[0] - 1.0f ? kLeg[0] - 1.0f : std::max(m_t, length() - 1.0f);
    m_t += dt;
    if (m_t >= kLeg[0] && !m_cut) {
        m_cut = true;
        hour = std::min(kNightTo, hour + 0.15f); // the middle of the crossing
        m_lift = 0.0f;
    }
    glm::vec2 d, was = course(std::max(0.0f, m_t - 0.05f), nullptr), at = course(m_t, &d);
    m_speed = std::min(12.0f, glm::distance(was, at) / 0.05f);
    m_screw += (2.0f + m_speed * 3.0f) * dt;
    float_(bay, at, std::atan2(d.x, d.y), dt);
    if (m_t < length())
        return Arrived::No;
    const Arrived a = m_going == Going::Out ? Arrived::Ship : Arrived::Quay;
    m_going = Going::No;
    return a;
}

float Trip::dark() const
{
    const float ends = std::min(m_t, length() - m_t), middle = std::abs(m_t - kLeg[0]);
    return 1.0f - glm::smoothstep(0.0f, 0.9f, std::min(ends, middle));
}

Eye Trip::eye() const
{
    Eye e;
    // Standing on the foredeck, a hand on the rail; you ride the roll a little.
    const glm::mat3 level = yawed(m_heading), t = glm::mat3_cast(glm::slerp(glm::quat_cast(level), glm::quat_cast(m_turn), 0.65f));
    e.at = m_at + m_turn * glm::vec3(-0.35f, 2.55f, 3.9f);
    const float y = -m_yaw;
    e.forward = t * glm::vec3(std::sin(y) * std::cos(m_pitch), std::sin(m_pitch), std::cos(y) * std::cos(m_pitch));
    e.up = t * glm::vec3(0, 1, 0);
    e.fov = 64.0f;
    return e;
}

void Trip::draw(const Garage& garage, const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
                std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    const glm::vec3 land{landing()[3]};
    if (const float far = glm::distance(eye, land); far < 900.0f) {
        const Stage s{glm::mat3(landing()), land, &out, &lights, &bones};
        s.put(m_shed.get(), glm::vec3(0.0f));
        s.put(m_lit.get(), glm::vec3(0.0f));
        s.put(m_neon.get(), glm::vec3(0.0f), glm::mat3(1.0f), {1.0f, 0, 0, 0});
        if (far < 250.0f) {
            for (const auto& t : m_neonLights)
                s.strip(t.centre - t.half, t.centre + t.half, t.color * 0.5f, 9.0f);
            for (float x : {-1.0f, 2.2f})
                s.lamp({x, 2.95f, 0}, glm::vec3(0.86f, 0.95f, 1.0f) * 5.0f, 9.0f);
            s.lamp({-3.6f, 2.2f, 0.2f}, glm::vec3(1.0f, 0.72f, 0.40f) * 3.0f, 5.0f);
        }
        Person clerk;
        clerk.dress = Dress::OldMan;
        clerk.stance = Stance::Serve;
        clerk.at = {-3.6f, 0, 0.35f};
        clerk.seed = 77;
        if (far < 90.0f)
            people.draw(s, clerk, eye, seconds);
    }
    if (glm::distance(eye, m_at) > 900.0f)
        return;
    Motion m;
    m.at = m_at;
    m.turn = m_turn;
    m.lamps = true;
    m.spin = m_screw;
    garage.draw(Model::Launch, m, eye, seconds, nightLights, out, lights);
    if (glm::distance(eye, m_at) > 90.0f)
        return;
    const Stage boat{m_turn, m_at, &out, &lights, &bones};
    boat.lamp({0, 2.1f, -0.8f}, glm::vec3(1.0f, 0.72f, 0.40f) * 1.6f, 4.5f);
    auto sit = [&](glm::vec3 hip, Dress d, uint32_t seed, const Hold& hold = {}) {
        Person p;
        p.hold = hold;
        p.dress = d;
        p.stance = Stance::Sit;
        p.at = {hip.x, hip.y - 0.55f, hip.z};
        p.seat = 0.46f;
        p.seed = seed;
        people.draw(boat, p, eye, seconds);
    };
    sit({-0.38f, 1.12f, 2.02f}, Dress::Labourer, 5, atTheWheel(Model::Launch, 0.0f)); // the skipper
    if (m_going == Going::No)
        return;
    sit({0.64f, 0.46f, 0.7f}, Dress::SuitNavy, 21);
    sit({-0.64f, 0.46f, -0.05f}, Dress::LadyCoat, 22);
    sit({-0.64f, 0.46f, -0.8f}, Dress::SalarymanCoat, 23);
    sit({0.64f, 0.46f, -1.55f}, Dress::SuitBrown, 24);
}

} // namespace deck
