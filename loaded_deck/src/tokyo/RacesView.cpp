// The races to look at and listen to: the fires, the slate, the lantern, the
// people, the machines, the numbers over the picture. What happens is in Races.cpp.
#include "Races.h"

#include "../Geo.h"
#include "../Hud.h"
#include "../Look.h"
#include "../Sound.h"
#include "../ship/Games.h"

#include <redline/physics/Humanoid.h>

#include <algorithm>

namespace deck::tokyo {
using redline::physics::HumanoidPose;

namespace {
const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }
glm::vec3 ahead(float yaw) { return {std::sin(yaw), 0.0f, std::cos(yaw)}; }
glm::vec3 look(float yaw, float pitch) { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)}; }
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
Skin plain(glm::vec3 c) { return {c, redline::Material::Plain, -1}; }

void set(HumanoidPose& p, int bone, const glm::quat& to, float how) { p.local[size_t(bone)] = glm::slerp(p.local[size_t(bone)], to, how); }
// Both fists in the air, not quite together.
void cheers(HumanoidPose& p, float t, float how)
{
    using namespace redline::physics;
    for (int side : {0, 1}) {
        const float m = side ? -1.0f : 1.0f, beat = 0.5f + 0.5f * std::sin(t * 7.0f + float(side) * 0.8f);
        set(p, side ? UpperArmR : UpperArmL, about(m * 0.30f, Z) * about(-2.35f - 0.30f * beat, X), how);
        set(p, side ? ForeArmR : ForeArmL, about(-0.75f + 0.45f * beat, X), how);
    }
    p.pelvisOffset.y += 0.03f * how * std::max(0.0f, std::sin(t * 7.0f));
}
// The lantern: held high, and down.
void lifts(HumanoidPose& p, float t, float how)
{
    using namespace redline::physics;
    set(p, UpperArmR, about(-2.45f + 0.03f * std::sin(t * 2.1f), X), how);
    set(p, ForeArmR, about(-0.25f, X), how);
}
void warms(HumanoidPose& p, float t, float how)
{
    using namespace redline::physics;
    set(p, UpperArmL, about(-0.62f, X), how);
    set(p, UpperArmR, about(-0.58f, X), how);
    set(p, ForeArmL, about(-0.35f, Y) * about(-0.70f + 0.05f * std::sin(t * 3.0f), X), how);
    set(p, ForeArmR, about(0.35f, Y) * about(-0.72f - 0.05f * std::sin(t * 2.6f), X), how);
}
// The slate in the crook of an arm, the chalk going.
void chalks(HumanoidPose& p, float t, float how)
{
    using namespace redline::physics;
    const float busy = std::max(0.0f, std::sin(t * 0.7f));
    set(p, UpperArmL, about(-0.42f, X), how);
    set(p, ForeArmL, about(-0.55f, Y) * about(-1.25f, X), how);
    set(p, UpperArmR, about(-0.55f, X), how);
    set(p, ForeArmR, about(0.35f + 0.10f * busy * std::sin(t * 11.0f), Y) * about(-1.15f, X), how);
}
} // namespace

void Races::upload()
{
    const Look& l = deck::look();
    { // An oil drum with holes punched round its foot, for the draught.
        Geo g, coals, flame;
        const Skin tin = cloth(l.steel, {0.30f, 0.20f, 0.15f}), soot = plain({0.02f, 0.018f, 0.016f});
        g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.285f, 0.0f}, {0.292f, 0.012f}, {0.285f, 0.024f}, {0.285f, 0.28f}, {0.294f, 0.295f}, {0.285f, 0.31f}, {0.285f, 0.57f}, {0.294f, 0.585f}, {0.285f, 0.60f},
                             {0.285f, 0.865f}, {0.293f, 0.875f}, {0.285f, 0.885f}, {0.276f, 0.875f}, {0.276f, 0.60f}},
                 tin, 36);
        g.disc({0, 0.61f, 0}, 0.277f, soot, 24);
        for (int k = 0; k < 9; ++k) {
            const float a = float(k) / 9.0f * kTau;
            const glm::vec3 n{std::sin(a), 0, std::cos(a)}, r = glm::vec3(n.z, 0, -n.x) * 0.018f, h(0, 0.026f, 0), p = n * 0.2865f + glm::vec3(0, 0.12f + 0.05f * float(k % 2), 0);
            coals.face(p - r - h, p + r - h, p + r + h, p - r + h, glow({2.6f, 0.55f, 0.08f}));
        }
        Rng rng(77);
        for (int k = 0; k < 26; ++k) { // broken-up shuttering
            const float a = rng.range(0.0f, kTau), r = rng.range(0.0f, 0.13f), y = 0.62f + rng.range(0.0f, 0.12f), turn = rng.range(0.0f, kTau), tip = rng.range(-0.1f, 0.5f);
            const glm::vec3 at{std::sin(a) * r, y, std::cos(a) * r}, d = glm::vec3(std::sin(turn) * std::cos(tip), std::sin(tip), std::cos(turn) * std::cos(tip)) * 0.13f;
            if (k % 3)
                g.bar({at - d * 0.7f, at + d}, 0.017f, cloth(l.darkWood, {0.12f, 0.08f, 0.06f}), 5);
            else
                coals.bar({at - d * 0.7f, at + d * 0.6f}, 0.018f, glow({2.2f, 0.42f, 0.06f}), 5);
        }
        // Tongues of flame: thin blades, bent, that the drawing sways.
        for (int k = 0; k < 9; ++k) {
            const float a = float(k) * 2.4f, r = 0.035f + 0.013f * float(k), tall = 0.34f - 0.022f * float(k), wide = 0.055f;
            const glm::vec3 c{std::sin(a) * r, 0, std::cos(a) * r}, n{std::sin(a * 1.7f), 0, std::cos(a * 1.7f)}, side{n.z, 0, -n.x};
            glm::vec3 a0 = c - side * wide, b0 = c + side * wide;
            for (int j = 1; j <= 6; ++j) {
                const float u = float(j) / 6.0f, half = std::max(0.001f, wide * (1.0f - u) * (1.0f + 1.3f * u));
                const glm::vec3 m = c + glm::vec3(0, tall * u, 0) + n * (0.05f * std::sin(u * 4.0f + float(k))), a1 = m - side * half, b1 = m + side * half;
                const Skin s = glow(glm::mix(glm::vec3(2.6f, 1.25f, 0.30f), glm::vec3(1.5f, 0.26f, 0.03f), u));
                flame.face(a0, b0, b1, a1, s);
                flame.face(b0, a0, a1, b1, s);
                a0 = a1;
                b0 = b1;
            }
        }
        m_drum = std::make_unique<redline::Mesh>(g.data());
        m_coals = std::make_unique<redline::Mesh>(coals.data());
        m_flame = std::make_unique<redline::Mesh>(flame.data());
    }
    { // The slate: a school one; chalk marks for five names and their prices.
        Geo g;
        const Skin wood = cloth(l.darkWood, {0.52f, 0.38f, 0.22f}), chalk = plain({0.78f, 0.78f, 0.74f});
        g.block({-0.20f, -0.14f, -0.008f}, {0.20f, 0.14f, 0.004f}, 0.002f, plain({0.035f, 0.045f, 0.042f}));
        for (float y : {-0.155f, 0.135f})
            g.block({-0.22f, y, -0.012f}, {0.22f, y + 0.02f, 0.010f}, 0.004f, wood);
        for (float x : {-0.22f, 0.20f})
            g.block({x, -0.137f, -0.012f}, {x + 0.02f, 0.137f, 0.010f}, 0.004f, wood);
        Rng rng(5);
        for (int row = 0; row < 5; ++row) {
            const float y = 0.10f - 0.048f * float(row);
            for (float x = -0.175f; x < 0.17f; x += rng.range(0.014f, 0.024f)) {
                if (x > 0.02f && x < 0.09f)
                    continue;
                const float h = rng.range(0.006f, 0.014f);
                g.bar({{x, y - h, 0.0050f}, {x + rng.range(-0.006f, 0.008f), y + h, 0.0050f}}, 0.0014f, chalk, 4);
                g.bar({{x - 0.005f, y + rng.range(-h, h), 0.0050f}, {x + 0.008f, y + rng.range(-h, h), 0.0050f}}, 0.0013f, chalk, 4);
            }
        }
        m_slate = std::make_unique<redline::Mesh>(g.data());
    }
    { // His table: two orange boxes, a cash tin, and a ledger under a stone.
        Geo g;
        const Skin deal = cloth(l.darkWood, {0.72f, 0.58f, 0.38f});
        for (float y : {0.0f, 0.34f}) {
            for (float z : {-0.19f, 0.176f}) {
                for (int k = 0; k < 3; ++k)
                    g.block({-0.32f, y + 0.012f + 0.108f * float(k), z}, {0.32f, y + 0.102f + 0.108f * float(k), z + 0.014f}, 0.002f, deal);
                const float in = z < 0.0f ? z + 0.014f : z - 0.022f;
                for (float x : {-0.306f, -0.01f, 0.284f})
                    g.block({x, y, in}, {x + 0.022f, y + 0.33f, in + 0.022f}, 0.002f, deal);
            }
            for (float x : {-0.32f, 0.306f})
                g.block({x, y + 0.012f, -0.176f}, {x + 0.014f, y + 0.318f, 0.176f}, 0.002f, deal);
        }
        g.block({-0.34f, 0.670f, -0.21f}, {0.34f, 0.695f, 0.21f}, 0.003f, deal);
        g.block({-0.27f, 0.695f, -0.09f}, {-0.05f, 0.785f, 0.07f}, 0.006f, metal({0.12f, 0.20f, 0.15f}, 0.45f));
        g.bar({{-0.20f, 0.783f, -0.01f}, {-0.20f, 0.805f, -0.01f}, {-0.12f, 0.805f, -0.01f}, {-0.12f, 0.783f, -0.01f}}, 0.004f, finish::gunmetal(), 6);
        g.block({0.04f, 0.695f, -0.12f}, {0.25f, 0.712f, 0.15f}, 0.003f, plain({0.10f, 0.09f, 0.16f}));
        g.block({0.045f, 0.699f, -0.115f}, {0.253f, 0.709f, 0.145f}, 0.001f, plain({0.80f, 0.76f, 0.64f}));
        g.cushion({0.15f, 0.730f, 0.02f}, {0.045f, 0.022f, 0.036f}, cloth(l.plaster, {0.30f, 0.30f, 0.30f}), 2.6f);
        // A stake up the back of the boxes, for his lamp.
        g.bar({{0.27f, 0.0f, -0.225f}, {0.27f, 1.52f, -0.225f}, {0.27f, 1.55f, -0.19f}, {0.27f, 1.55f, -0.06f}}, 0.011f, deal, 8);
        m_table = std::make_unique<redline::Mesh>(g.data());
    }
    { // A railwayman's lamp with a red glass. Hangs from the origin.
        Geo g, glass;
        const Skin tin = metal({0.16f, 0.16f, 0.17f}, 0.5f);
        g.bar({{-0.055f, -0.13f, 0}, {-0.05f, -0.03f, 0}, {0, 0, 0}, {0.05f, -0.03f, 0}, {0.055f, -0.13f, 0}}, 0.004f, tin, 6);
        g.turned({0, -0.30f, 0}, {{0.0f, 0.0f}, {0.062f, 0.0f}, {0.062f, 0.045f}, {0.045f, 0.055f}}, tin, 24);
        g.turned({0, -0.145f, 0}, {{0.045f, 0.0f}, {0.062f, 0.008f}, {0.058f, 0.022f}, {0.030f, 0.045f}, {0.030f, 0.060f}, {0.0f, 0.066f}}, tin, 24);
        for (int k = 0; k < 4; ++k) {
            const float a = (float(k) + 0.5f) * kPi * 0.5f;
            g.bar({{std::sin(a) * 0.056f, -0.258f, std::cos(a) * 0.056f}, {std::sin(a) * 0.056f, -0.135f, std::cos(a) * 0.056f}}, 0.0028f, tin, 5);
        }
        const std::vector<glm::vec2> chimney{{0.040f, 0.0f}, {0.047f, 0.02f}, {0.049f, 0.05f}, {0.046f, 0.085f}, {0.040f, 0.104f}};
        glass.turned({0, -0.247f, 0}, chimney, glow({2.4f, 0.12f, 0.05f}), 24);
        Geo clear;
        clear.turned({0, -0.247f, 0}, chimney, glow({2.2f, 1.25f, 0.50f}), 24);
        m_clear = std::make_unique<redline::Mesh>(clear.data());
        m_lantern = std::make_unique<redline::Mesh>(g.data());
        m_glass = std::make_unique<redline::Mesh>(glass.data());
    }
}

// --- Where you look from -----------------------------------------------------------------
Eye Races::eye(const redline::Window& w, float dt)
{
    const Meet& m = m_meets[m_at];
    Eye e;
    m_idle += dt;
    if (w.isCursorCaptured() && glm::length(w.mouseDelta()) > 0.0f) {
        m_orbit -= w.mouseDelta().x * 0.0025f;
        m_tilt = std::clamp(m_tilt - w.mouseDelta().y * 0.0020f, -0.75f, 0.45f);
        m_idle = 0.0f;
    } else if (m_idle > 1.5f && m_mode != Mode::Slate) {
        m_orbit = std::remainder(m_orbit, kTau) * std::exp(-dt * 2.0f);
        m_tilt *= std::exp(-dt * 2.0f);
    }
    const bool ride = m_mode == Mode::Ride && m.yours;
    const Race::Runner* r = m_mode == Mode::Watch && m.race ? &m.race->runners()[size_t(m_whom)] : nullptr;
    if (r && !r->car && !r->bike)
        r = &m.race->runners()[0]; // that was you
    if (!ride && !r) { // at the slate
        const glm::vec3 at = m_from + glm::vec3(0, 1.60f, 0), to = glm::normalize(m.slate + glm::vec3(0, 1.32f, 0) - at);
        e.at = at;
        e.forward = look(yawOf(flat(to)) + std::clamp(m_orbit, -1.2f, 1.2f), std::asin(std::clamp(to.y, -1.0f, 1.0f)) + m_tilt * 0.6f);
        return e;
    }
    const Motorbike* b = ride ? m.yours.get() : r->bike.get();
    const redline::physics::VehicleState& s = ride ? m.yours->state() : r->state();
    const float v = std::abs(s.forwardSpeed), nose = yawOf(flat(s.rotation * Z));
    const bool fell = b && b->fallen();
    if (!fell) {
        const float want = v > 2.0f && glm::dot(flat(s.velocity), flat(ahead(nose))) > 0.0f ? yawOf(flat(s.velocity)) : nose;
        m_behind += std::remainder(want - m_behind, kTau) * (1.0f - std::exp(-dt * 5.0f));
    }
    m_roll += ((fell || !b ? 0.0f : b->lean()) - m_roll) * (1.0f - std::exp(-dt * 6.0f));
    e.fov = 60.0f + std::min(16.0f, v * 0.42f);
    if (ride && m_other && !fell) { // over the bars, the head kept half level
        e.at = s.position + s.rotation * glm::vec3(0, 1.27f, 0.10f);
        e.forward = look(nose + m_orbit, -0.10f + m_tilt);
        e.up = glm::normalize(Y + s.rotation * glm::vec3(-0.55f * std::sin(m_roll), 0, 0));
        e.fov += 6.0f;
        return e;
    }
    if (!ride && m_other) { // standing beside the road as they come
        const float gone = r->s - m_post;
        if (m_post < 0.0f || gone > 32.0f || gone < -150.0f) {
            const bool grid = m.race->phase() == Race::Phase::Grid;
            m_post = grid ? m.course.start + 9.0f : r->s + 78.0f;
            const float side = int(m_post / 90.0f) % 2 ? 1.0f : -1.0f;
            const glm::vec2 p = m.course.at(m_post, side * std::max(0.6f, m.course.room(m_post, side) - 0.5f));
            m_side = {p.x, m.course.ground + (grid ? 1.15f : 0.9f + 0.5f * float(int(m_post) % 3)), p.y};
        }
        const glm::vec3 to = s.position + glm::vec3(0, 0.75f, 0) - m_side;
        e.at = m_side;
        e.forward = glm::normalize(to);
        e.fov = std::clamp(62.0f - glm::length(to) * 0.42f, 24.0f, 58.0f);
        return e;
    }
    const float yaw = m_behind + m_orbit;
    e.forward = look(yaw, -0.15f + m_tilt);
    const glm::vec3 pivot = s.position + glm::vec3(0, b ? 1.30f : 1.85f, 0), want = pivot - e.forward * (b ? 3.5f + 0.02f * v : 5.6f);
    e.at = glm::mix(pivot, want, std::max(0.2f, m_physics.sphereCast(pivot, want, 0.25f, true)));
    e.at.y = std::max(e.at.y, s.position.y + 0.4f);
    e.up = glm::normalize(Y + glm::vec3(-std::cos(yaw), 0, std::sin(yaw)) * (0.22f * std::sin(m_roll)));
    return e;
}

// --- The gathering ----------------------------------------------------------------------
void Races::drawGathering(const Meet& m, const People& people, const glm::vec3& eye, float seconds, float rain, const deck::Stage& s) const
{
    for (size_t k = 0; k < m.fires.size(); ++k) {
        const glm::vec3& f = m.fires[k];
        const float t = seconds + float(k) * 3.1f, lick = 0.80f + 0.13f * std::sin(t * 11.3f) + 0.09f * std::sin(t * 17.9f + 1.0f), low = glm::mix(1.0f, 0.62f, std::min(rain, 1.0f));
        s.put(m_drum.get(), f);
        s.put(m_coals.get(), f);
        for (int j = 0; j < 2; ++j) { // two sets of tongues, out of step
            const float up = low * (0.85f + 0.30f * std::sin(t * (7.0f + 3.0f * float(j)) + float(j) * 2.0f));
            const glm::mat3 sway(X, glm::vec3(0.10f * std::sin(t * 5.0f), up, 0.10f * std::cos(t * 4.1f)), Z);
            s.put(m_flame.get(), f + glm::vec3(0, 0.66f, 0), yawed(j ? 1.9f : 0.0f) * sway);
        }
        s.lamp(f + glm::vec3(0, 1.15f, 0), glm::vec3(1.0f, 0.42f, 0.12f) * (7.5f * lick * low), 8.5f);
    }
    if (glm::distance(eye, m.slate) > 130.0f)
        return;
    const glm::vec3 to = ahead(m.slateYaw), left{to.z, 0, -to.x}; // his left
    const glm::mat3 facing = yawed(m.slateYaw);
    const glm::vec3 table = m.slate - left * 0.80f, lamp = table + facing * glm::vec3(0.27f, 1.54f, -0.07f);
    s.put(m_table.get(), table, facing);
    s.put(m_lantern.get(), lamp);
    s.put(m_clear.get(), lamp);
    s.lamp(lamp + to * 0.12f - glm::vec3(0, 0.2f, 0), glm::vec3(1.0f, 0.66f, 0.32f) * 2.4f, 4.5f);
    Person book;
    book.dress = Dress::OldMan;
    book.at = m.slate;
    book.yaw = m.slateYaw;
    book.seed = 8812;
    book.act = chalks;
    book.how = 1.0f;
    people.draw(s, book, eye, seconds);
    // Tipped back on his forearm, its face up to him.
    s.put(m_slate.get(), m.slate + to * 0.36f + left * 0.03f + glm::vec3(0, 1.10f, 0), yawed(m.slateYaw + kPi) * glm::mat3_cast(about(-0.75f, X)));

    Person start;
    start.dress = Dress::Student;
    start.at = m.starter;
    start.yaw = m.starterYaw + 0.6f;
    start.seed = 417;
    start.act = lifts;
    start.how = m.stage == Phase::Counting ? std::min(glm::smoothstep(0.0f, 0.5f, m.count), 1.0f - glm::smoothstep(kCount - 0.8f, kCount, m.count)) : 0.0f;
    people.draw(s, start, eye, seconds);
    s.put(m_lantern.get(), start.hand);
    s.put(m_glass.get(), start.hand);
    s.lamp(start.hand - glm::vec3(0, 0.2f, 0), glm::vec3(1.0f, 0.14f, 0.06f) * 5.0f, 9.0f);
    for (const Watcher& w : m.crowd) {
        Person p = w.who;
        if (w.warm) {
            p.act = warms;
            p.how = 1.0f;
        }
        if (w.cheer > 0.03f) {
            p.act = cheers;
            p.how = w.cheer;
        }
        p.umbrella = rain > 0.35f && !p.act && p.seed % 3 == 0;
        people.draw(s, p, eye, seconds);
    }
}

void Races::draw(const People& people, const glm::vec3& eye, float seconds, float nightLights, float rain, std::vector<redline::MeshInstance>& out,
                 std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    for (const Meet& m : m_meets) {
        if (m.stage == Phase::Quiet || (m.stage == Phase::Done && !m.race))
            continue;
        if (glm::distance(eye, m.slate) < 260.0f)
            drawGathering(m, people, eye, seconds, rain, deck::Stage{glm::mat3(1.0f), glm::vec3(0.0f), &out, &lights, &bones});
        if (m.stands)
            m_twins.draw(m.left, eye, nightLights, out, lights);
        if (!m.race)
            continue;
        for (const Race::Runner& r : m.race->runners()) {
            const bool you = r.racer < 0;
            const Racer* who = you ? nullptr : &racers()[size_t(r.racer)];
            if (glm::distance(eye, r.at) > 420.0f)
                continue;
            const uint32_t seed = you ? 11u : uint32_t(r.racer) * 131u + 7u;
            if (const Motorbike* b = you ? m.yours.get() : r.bike.get()) {
                const redline::physics::VehicleState& st = b->state();
                Twins::Pose p;
                p.at = st.position;
                p.turn = glm::mat3_cast(st.rotation);
                p.steer = b->steer();
                p.spin = b->spin();
                p.scheme = you ? 2 : who->scheme;
                p.braking = st.braking;
                m_twins.draw(p, eye, nightLights, out, lights);
                const Dress dress = you ? Dress::SuitOld : Dress(who->dress);
                const bool helmet = you || r.racer % 5 == 0 || r.racer % 5 == 4;
                if (b->fallen())
                    m_twins.thrown(people, b->rider(), glm::length(flat(b->thrown())) > 0.5f ? b->thrown() : st.rotation * Z, glm::smoothstep(1.8f, 3.0f, b->down()), dress, helmet, seed, eye, seconds, out, lights, bones);
                else if (!(you && m_mode == Mode::Ride && m_other))
                    m_twins.rider(people, p, dress, helmet, 0.25f + 0.75f * glm::smoothstep(7.0f, 22.0f, std::abs(st.forwardSpeed)) - (p.braking ? 0.2f : 0.0f), -0.45f * b->lean(), seed, eye, seconds, out, lights, bones);
            } else if (!you) { // (your own car is drawn by the wheel)
                Motion c;
                c.at = r.at;
                c.turn = glm::mat3_cast(r.turn);
                c.steer = r.steer;
                c.spin = r.spin;
                c.lamps = nightLights > 0.05f;
                c.braking = r.braking;
                c.scheme = who->scheme;
                m_garage.draw(who->model, c, eye, seconds, nightLights, out, lights);
                if (glm::distance(r.at, eye) < 24.0f) {
                    const glm::vec3 hip = Garage::spec(who->model).driver;
                    Person p;
                    p.dress = Dress(who->dress);
                    p.stance = Stance::Sit;
                    p.seat = hip.y - 0.09f;
                    p.at = {hip.x, 0.0f, hip.z};
                    p.seed = seed;
                    people.draw(deck::Stage{c.turn, c.at, &out, &lights, &bones}, p, eye, seconds);
                }
            }
        }
    }
}

// --- Words and numbers -------------------------------------------------------------------
void Races::hud(Hud& h, const Night& night) const
{
    using redline::TextAlign;
    using Face = Hud::Face;
    const float mid = h.width() * 0.5f;
    const Meet& m = m_meets[m_at];
    if (m_mode == Mode::Slate) {
        const glm::vec2 at{mid + 90.0f, 250.0f}, size{780.0f, 520.0f};
        const float right = at.x + size.x - 30.0f;
        h.panel(at, size);
        h.text(m.title, at + glm::vec2(30.0f, 52.0f), 28.0f, Hud::kGold, TextAlign::Left, Face::Deco);
        for (size_t k = 0; k < m.field.size(); ++k) {
            const Racer& r = racers()[size_t(m.field[k])];
            const float y = at.y + 112.0f + 68.0f * float(k);
            if (int(k) == m_pick)
                h.rect({at.x + 14.0f, y - 32.0f}, {size.x - 28.0f, 62.0f}, {0.86f, 0.66f, 0.32f, 0.16f});
            h.text(std::to_string(k + 1), {at.x + 30.0f, y}, 26.0f, Hud::kGold);
            h.text(r.name, {at.x + 62.0f, y}, 28.0f, Hud::kCream);
            h.text(r.who, {at.x + 62.0f, y + 23.0f}, 19.0f, Hud::kCream.withAlpha(0.72f));
            h.text(toOne(odds(r)), {right, y}, 28.0f, Hud::kGold, TextAlign::Right, Face::Deco);
            for (const Bet& b : m.bets)
                if (b.racer == m.field[k])
                    h.text(dollars(b.stake) + " to win " + dollars(int(float(b.stake) * b.odds)), {right, y + 23.0f}, 19.0f, Hud::kGreen, TextAlign::Right);
        }
        h.text("Your next bet: " + dollars(stake(m_step)), at + glm::vec2(30.0f, 474.0f), 28.0f, night.cash >= stake(m_step) ? Hud::kCream : Hud::kRed);
        h.text((m.course.bikes ? "Or ride: " : "Or drive your own car: ") + dollars(m.entry) + " in, " + dollars(m.prize) + " for first", at + glm::vec2(30.0f, 503.0f), 20.0f, Hud::kCream.withAlpha(0.8f));
        h.text(m_said, {mid, 850.0f}, 28.0f, Hud::kCream, TextAlign::Center);
        std::vector<std::pair<std::string, std::string>> keys{{"1-5", "Pick"}, {"A D", "Stake"}, {"F", "Bet"}};
        if (m.course.bikes)
            keys.push_back({"R", "Ride"});
        keys.push_back({"Space", "Start them now"});
        keys.push_back({"E", "Step back"});
        h.keys(keys);
        return;
    }
    // In it, or watching.
    const Meet* on = m_mode != Mode::None ? &m : m_meets[1].youIn && m_meets[1].stage != Phase::Done ? &m_meets[1] : nullptr;
    if (!on || !on->race)
        return;
    const Race& race = *on->race;
    const auto& all = race.runners();
    if (on->stage == Phase::Counting)
        h.text(on->count < 1.2f ? "Ready" : "Watch the lantern", {mid, 250.0f}, 44.0f, Hud::kCream, TextAlign::Center, Face::Deco);
    else if (race.clock() < 1.2f)
        h.text("Go!", {mid, 260.0f}, 84.0f, Hud::kGold, TextAlign::Center, Face::Deco);
    std::vector<size_t> by(all.size());
    for (size_t i = 0; i < by.size(); ++i)
        by[size_t(all[i].place - 1)] = i;
    float y = 236.0f;
    for (size_t i : by) {
        const Race::Runner& r = all[i];
        const float big = r.racer < 0 || (m_mode == Mode::Watch && int(i) == m_whom) ? 28.0f : 23.0f;
        const bool bet = std::any_of(on->bets.begin(), on->bets.end(), [&](const Bet& b) { return b.racer == r.racer; });
        const redline::Rgba ink = r.out ? Hud::kCream.withAlpha(0.45f) : r.racer < 0 ? Hud::kGold : bet ? Hud::kGreen : Hud::kCream;
        const std::string gap = r.out ? "out" : r.time >= 0.0f ? timeText(r.time) : r.place == 1 || race.phase() == Race::Phase::Grid ? "" : "+" + std::to_string(int(std::max(0.0f, all[by[0]].s - r.s))) + " m";
        h.text(std::to_string(r.place), {72.0f, y}, big, ink, TextAlign::Center, Face::Deco);
        h.text(nameOf(*on, int(i)), {94.0f, y}, big, ink);
        h.text(gap, {372.0f, y}, 21.0f, ink, TextAlign::Right);
        y += 33.0f;
    }
    if (race.phase() != Race::Phase::Grid)
        h.text(timeText(race.clock()), {64.0f, y + 12.0f}, 26.0f, Hud::kGold, TextAlign::Left, Face::Deco);
    const Race::Runner& r = race.you() ? *race.you() : all[size_t(m_whom)];
    if (r.time < 0.0f && race.phase() == Race::Phase::Running) {
        const float whole = on->course.distance(), gone = std::clamp(r.s - on->course.start, 0.0f, whole), left = whole - gone;
        const std::string far = on->course.lap > 0.0f ? "Lap " + std::to_string(std::min(3, 1 + int(gone / on->course.lap))) + " of 3"
                                : left > whole * 0.5f ? std::to_string(int(left - whole * 0.5f)) + " m to the turn"
                                                      : std::to_string(int(left)) + " m to go";
        h.text(far, {mid, 168.0f}, 28.0f, Hud::kCream, TextAlign::Center);
        h.meter({mid - 160.0f, 184.0f}, 320.0f, gone / whole, Hud::kGold);
    }
    if (race.you() && race.wrongWay())
        h.text("Wrong way", {mid, 330.0f}, 60.0f, Hud::kRed, TextAlign::Center, Face::Deco);
    if (m_mode == Mode::Watch)
        h.keys({{"1-" + std::to_string(all.size()), "Follow"}, {"C", "Camera"}, {"E", "Look away"}});
    else if (m_mode == Mode::Ride && on->yours) {
        const float v = std::abs(on->yours->state().forwardSpeed);
        h.text(std::to_string(int(v * 3.6f + 0.5f)), {h.width() - 130.0f, 1010.0f}, 64.0f, Hud::kCream, TextAlign::Right, Face::Deco);
        h.text("km/h", {h.width() - 60.0f, 1010.0f}, 24.0f, Hud::kCream, TextAlign::Right);
        const bool ended = r.time >= 0.0f || r.out || race.phase() == Race::Phase::Over;
        if (on->yours->fallen()) {
            if (on->yours->down() > 1.5f)
                h.keys({{"E", ended ? "Leave it there" : "Pick it up"}});
        } else if (on->stage == Phase::Counting || race.clock() < 8.0f)
            h.keys({{"W", "Throttle"}, {"S", "Brakes"}, {"A D", "Lean"}, {"C", "Camera"}});
        else if (v < 1.5f)
            h.keys({{"E", ended ? "Get off" : "Give up"}, {"W", "Go"}, {"C", "Camera"}});
    }
}

void Races::sound(Sound& s, const glm::vec3& ear)
{
    for (const Noise& n : m_noises)
        s.once(n.name, n.at, n.gain, n.near, n.pitch);
    m_noises.clear();
    uint32_t id = 7000;
    for (const Meet& m : m_meets) {
        if (!m.race)
            continue;
        for (const Race::Runner& r : m.race->runners()) {
            ++id;
            const Motorbike* b = r.racer < 0 ? m.yours.get() : r.bike.get();
            const redline::physics::VehicleState* st = b ? &b->state() : r.car ? &r.car->state() : nullptr;
            if (!st || glm::distance(ear, st->position) > 340.0f || (b && b->fallen()))
                continue;
            const float idle = b ? Motorbike::kIdle : 700.0f, top = b ? Motorbike::kRedline : 6100.0f, u = std::clamp((st->rpm - idle) / (top - idle), 0.0f, 1.0f);
            const glm::vec3 at = st->position + glm::vec3(0, 0.5f, 0);
            // Two recordings, one low in the revs and one high, handed over about the middle;
            // each is played at the speed that puts its firing note where these revs put it.
            const float high = glm::smoothstep(0.25f, 0.55f, u), loud = (b ? 0.75f : 0.65f) * (0.55f + 0.45f * u);
            if (high < 0.99f)
                s.from(b ? "race/twin_low" : "race/car_low", id, at, loud * std::sqrt(1.0f - high), 6.0f, st->rpm / (b ? 2220.0f : 1590.0f), st->velocity);
            if (high > 0.01f)
                s.from(b ? "race/twin_high" : "race/car_high", id, at, loud * std::sqrt(high), 7.0f, st->rpm / (b ? 4140.0f : 2370.0f), st->velocity);
        }
    }
}

} // namespace deck::tokyo
