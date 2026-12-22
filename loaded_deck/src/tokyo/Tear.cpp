#include "Tear.h"

#include "../ship/Stage.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <redline/Log.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>

namespace deck::tokyo {
namespace neon = redline::neon;
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {
constexpr float kLive = 125.0f;  // nearer than this they come down for real
constexpr float kGusts = 1.4f;   // the gust a sign has met by the hour, over the mean
constexpr float kRoofGone = 0.4f;

uint32_t seedOf(const Hung& h)
{
    const glm::vec3 p(h.place[3]);
    uint32_t s = uint32_t(h.sign * 97 + h.variant);
    for (float f : {p.x, p.y, p.z})
        s = (s ^ uint32_t(int32_t(std::lround(f * 8.0f)))) * 2654435761u + 0x9e37u;
    return s;
}

// Every long edge cut in half, so sheet metal has somewhere to bend. Both sides of an edge see the
// same length, so no gaps open.
void divide(redline::MeshData& m, float longest, size_t most)
{
    for (int pass = 0; pass < 5 && m.indices.size() < most * 3; ++pass) {
        std::vector<uint32_t> out;
        out.reserve(m.indices.size() * 2);
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> halves;
        bool cut = false;
        auto mid = [&](uint32_t a, uint32_t b) -> int64_t {
            if (glm::distance(m.vertices[a].position, m.vertices[b].position) <= longest)
                return -1;
            auto [it, fresh] = halves.try_emplace(std::minmax(a, b), uint32_t(m.vertices.size()));
            if (fresh) {
                redline::Vertex v = m.vertices[a];
                const redline::Vertex& w = m.vertices[b];
                v.position = (v.position + w.position) * 0.5f;
                const glm::vec3 n = v.normal + w.normal;
                v.normal = glm::length(n) > 1e-4f ? glm::normalize(n) : v.normal;
                v.uv = (v.uv + w.uv) * 0.5f;
                v.color = (v.color + w.color) * 0.5f;
                m.vertices.push_back(v);
            }
            cut = true;
            return it->second;
        };
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const uint32_t t[3] = {m.indices[i], m.indices[i + 1], m.indices[i + 2]};
            const int64_t h[3] = {mid(t[0], t[1]), mid(t[1], t[2]), mid(t[2], t[0])};
            const int n = (h[0] >= 0) + (h[1] >= 0) + (h[2] >= 0);
            auto tri = [&](int64_t a, int64_t b, int64_t c) { out.insert(out.end(), {uint32_t(a), uint32_t(b), uint32_t(c)}); };
            if (n == 0)
                tri(t[0], t[1], t[2]);
            else if (n == 3)
                tri(t[0], h[0], h[2]), tri(h[0], t[1], h[1]), tri(h[2], h[1], t[2]), tri(h[0], h[1], h[2]);
            else
                for (int k = 0; k < 3; ++k) {
                    const uint32_t a = t[k], b = t[(k + 1) % 3], c = t[(k + 2) % 3];
                    const int64_t ab = h[k], bc = h[(k + 1) % 3], ca = h[(k + 2) % 3];
                    if (n == 1 && ab >= 0)
                        tri(a, ab, c), tri(ab, b, c);
                    else if (n == 2 && ca < 0)
                        tri(ab, b, bc), tri(a, ab, bc), tri(a, bc, c);
                }
        }
        m.indices = std::move(out);
        if (!cut)
            break;
    }
}

float bumps(const glm::vec3& p, uint32_t seed) // -1..1, smooth, for dents
{
    const float s = float(seed % 1000u);
    return (std::sin(p.x * 5.1f + p.y * 2.3f + s) + std::sin(p.y * 4.3f - p.z * 6.1f + s * 1.7f) + std::sin((p.x - p.y) * 7.7f + s * 2.9f)) / 3.0f;
}

// A sign after its fall: the glass mostly gone and none of it lit, the case folded and stove in.
redline::MeshData wreckOf(const Hung& h, uint32_t seed)
{
    const SignEntry& e = signCatalogue()[size_t(h.sign)];
    Rng rng(uint64_t(seed) + 9u);
    redline::MeshBuilder b;
    addSignBody(b, e, glm::mat4(1.0f));
    redline::MeshData m = std::move(b.data());
    divide(m, std::clamp(glm::length(e.size) * 0.07f, 0.16f, 0.45f), 12000);
    for (neon::Sign s : placeSign(e, uint32_t((h.sign * kSignVariants + h.variant) * 7919 + 3), glm::mat4(1.0f))) {
        std::vector<neon::Tube> left;
        for (neon::Tube& t : s.tubes) {
            if (rng.unit() < 0.62f + 0.22f * glm::smoothstep(4.0f, 20.0f, e.size.x * e.size.y) || t.points.size() < 2)
                continue;
            t.state = neon::State::Dead;
            if (t.points.size() > 3 && rng.unit() < 0.7f) // snapped off part way
                t.points.resize(2 + rng.below(uint32_t(t.points.size() - 2)));
            left.push_back(t);
        }
        s.tubes = std::move(left);
        for (auto& r : s.bulbs)
            r.state = neon::State::Dead;
        neon::buildMesh(s, m);
    }
    // Folded across its longer way, one corner stove in, dents all over, the legs under it.
    const bool tall = e.size.y > e.size.x;
    const float at = (tall ? e.size.y : e.size.x) * rng.range(-0.22f, 0.22f), fold = rng.range(0.16f, 0.42f) * (rng.below(2) ? 1.0f : -1.0f), big = std::min(glm::length(e.size), 5.0f);
    const glm::vec2 corner = e.size * 0.5f * glm::vec2(rng.below(2) ? 1.0f : -1.0f, rng.below(2) ? 1.0f : -1.0f);
    const glm::vec3 axis = tall ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    for (redline::Vertex& v : m.vertices) {
        glm::vec3& p = v.position;
        if (e.shape == SignShape::Rooftop && p.y < -e.size.y * 0.5f)
            p.y = -e.size.y * 0.5f + (p.y + e.size.y * 0.5f) * 0.2f;
        const float near = std::exp(-glm::dot(glm::vec2(p) - corner, glm::vec2(p) - corner) / (0.05f * big * big));
        p += glm::vec3(-corner.x * 0.14f, -corner.y * 0.14f, 0.05f * big * (seed % 2 ? 1.0f : -1.0f)) * near;
        const float d = 0.012f * big;
        p.z += d * bumps(p, seed);
        v.normal = glm::normalize(v.normal - glm::vec3(1, 1, 0) * (d * 5.0f * bumps(p + glm::vec3(0.31f), seed)) + glm::vec3(1e-5f));
        const float over = (tall ? p.y : p.x) - at;
        if (over > 0.0f) {
            // Round a tight bend, not a knife edge.
            const glm::mat3 r = glm::mat3_cast(glm::angleAxis(fold * glm::smoothstep(0.0f, 0.12f * big, over), axis));
            const glm::vec3 pivot = tall ? glm::vec3(0, at, 0) : glm::vec3(at, 0, 0);
            p = pivot + r * (p - pivot);
            v.normal = r * v.normal;
        }
    }
    return m;
}

// Turned so the plate's `down` side (unit, in its own x and y) hangs under a pin.
glm::mat3 hangingFrom(const glm::mat3& was, const glm::vec3& down)
{
    const glm::vec3 d = was * down, to{0, -1, 0};
    const glm::vec3 axis = glm::cross(d, to);
    const float s = glm::length(axis);
    if (s < 1e-4f)
        return was;
    return glm::mat3_cast(glm::angleAxis(std::atan2(s, glm::dot(d, to)), axis / s)) * was;
}
} // namespace

Tear::Tear(const City& city, redline::physics::PhysicsWorld& physics, SignLights& signs, Gale& gale) : m_city(city), m_physics(physics), m_signs(signs), m_gale(gale) { again(); }

Tear::~Tear()
{
    for (One& o : m_all)
        unsolid(o);
    if (m_making.valid())
        m_making.wait();
}

Tear::One Tear::make(const Hung& h, float) const
{
    const SignEntry& e = signCatalogue()[size_t(h.sign)];
    One o;
    o.hung = &h;
    o.seed = seedOf(h);
    o.bolts = aero::fixingsFor(int(e.shape), e.size, o.seed);
    o.now = h.place;
    const float deep = std::max(signDepth(e), 0.12f);
    o.half = {e.size.x * 0.5f, e.size.y * 0.5f, deep * 0.5f};
    o.middle = {0, 0, e.shape == SignShape::Blade ? 0.0f : deep * 0.5f};
    // Sheet steel on angle iron with its transformers: about 24 kg to the square metre, more with a roof frame.
    o.mass = 8.0f + e.size.x * e.size.y * (e.shape == SignShape::Rooftop ? 34.0f : 24.0f);
    const glm::vec3 at = glm::vec3(h.place[3]), face(h.place[2]);
    const glm::vec3 s = m_gale.wind().share(at + (e.shape == SignShape::Fascia ? face : glm::vec3(0.0f)), {0.14f, -0.99f});
    o.share = std::max(std::abs(glm::dot(s, face)), 0.35f * glm::length(s));
    const float breaks = o.bolts.breaksAt();
    for (float t = kNightFrom; t <= kNightTo; t += 0.25f)
        if (weatherAt(t, 0.0f).wind * kGusts * o.share > breaks) {
            o.due = t + 0.24f * float(o.seed % 101u) / 101.0f;
            break;
        }
    return o;
}

void Tear::again()
{
    for (One& o : m_all)
        unsolid(o);
    m_all.clear();
    m_signs.moved.clear();
    m_ordered = false;
    m_hour = -1.0f;
    m_news.clear();
    m_down = 0;
    for (int x = m_city.minCell.x - 1; x <= m_city.maxCell.x + 1; ++x)
        for (int z = m_city.minCell.y - 1; z <= m_city.maxCell.y + 1; ++z)
            if (const std::vector<Hung>* all = m_signs.hungIn(x, z))
                for (const Hung& h : *all)
                    if (signCatalogue()[size_t(h.sign)].shape != SignShape::Window)
                        if (One o = make(h, 0.0f); o.due < kNightTo)
                            m_all.push_back(std::move(o));
}

// The wrecks: the nearest one wanted is made next, one at a time, and goes to the graphics card
// with a few frames between it and the last. Those far behind you are let go.
void Tear::wrecks(float dt)
{
    m_sent += dt;
    One* next = nullptr;
    float nearest = 320.0f;
    for (One& o : m_all) {
        if (!o.wanted)
            continue;
        const float far = glm::distance(centre(o), m_feet);
        if (!o.wreck) {
            if (far < nearest)
                nearest = far, next = &o;
        } else if (o.wreck->mesh) {
            if (far > 500.0f)
                o.wreck.reset();
        } else if (o.wreck->ready && m_sent > 0.1f && pictures) {
            const auto from = std::chrono::steady_clock::now();
            o.wreck->mesh = std::make_unique<redline::Mesh>(o.wreck->data);
            m_most = std::max(m_most, o.wreck->data.indices.size() / 3);
            o.wreck->data = {};
            m_sent = 0.0f;
            m_slowSend = std::max(m_slowSend, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
        }
    }
    if (next && (!m_making.valid() || m_making.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        next->wreck = std::make_shared<Wreck>();
        m_making = std::async(std::launch::async, [w = next->wreck, h = *next->hung, seed = next->seed] {
            w->data = wreckOf(h, seed);
            w->ready = true;
        });
    }
}

void Tear::solid(One& o, bool awake)
{
    if (!o.body.IsInvalid())
        return;
    const glm::quat q = glm::normalize(glm::quat_cast(glm::mat3(o.now)));
    JPH::BodyCreationSettings s(new JPH::BoxShape(toJolt(glm::max(o.half * 0.97f, glm::vec3(0.05f))), 0.02f), JPH::RVec3(toJolt(centre(o))), toJolt(q), JPH::EMotionType::Dynamic,
                                redline::physics::Layers::Moving);
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    s.mMassPropertiesOverride.mMass = o.mass;
    s.mMotionQuality = JPH::EMotionQuality::LinearCast; // a tonne at 25 m/s would be through the road in a step
    s.mFriction = 0.55f;
    s.mRestitution = 0.12f;
    s.mAngularDamping = 0.08f;
    s.mLinearDamping = 0.0f;
    o.body = m_physics.bodies().CreateAndAddBody(s, awake ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
    o.was = glm::vec3(0.0f);
    o.pushed = glm::vec3(0.0f);
}

void Tear::unsolid(One& o)
{
    if (o.joint) {
        m_physics.system().RemoveConstraint(o.joint);
        o.joint = nullptr;
    }
    if (!o.body.IsInvalid())
        m_physics.removeAndDestroy(o.body);
    o.body = {};
}

// Down to one bolt, or to the cable that fed it: from here it is a body on a pin.
void Tear::cutLoose(One& o, int last)
{
    o.state = State::Hanging;
    o.since = 0.0f;
    solid(o, true);
    if (o.body.IsInvalid()) // no room for another body: leave it up
        return;
    const auto& f = o.bolts.all[size_t(std::max(last, 0))];
    const glm::vec3 pin(o.now * glm::vec4(f.at, 0.0f, 1.0f));
    JPH::PointConstraintSettings p;
    p.mSpace = JPH::EConstraintSpace::WorldSpace;
    p.mPoint1 = p.mPoint2 = JPH::RVec3(toJolt(pin));
    JPH::BodyLockWrite lock(m_physics.system().GetBodyLockInterface(), o.body);
    if (!lock.Succeeded())
        return;
    o.joint = static_cast<JPH::PointConstraint*>(p.Create(JPH::Body::sFixedToWorld, lock.GetBody()));
    lock.ReleaseLock();
    m_physics.system().AddConstraint(o.joint);
    // The last one is bent and half drawn already; a feed cable takes about three times the sign's weight.
    o.jointHolds = o.cable ? 1e9f : std::max(o.mass * kG * m_rng.range(1.5f, 3.2f), f.holds * 0.35f);
}

void Tear::letGo(One& o)
{
    if (o.joint) {
        const glm::vec3 pin = toGlm(o.joint->GetConstraintToBody2Matrix().GetTranslation());
        const glm::vec3 at = toGlm(JPH::Vec3(m_physics.bodies().GetCenterOfMassPosition(o.body))) + toGlm(m_physics.bodies().GetRotation(o.body)) * pin;
        m_physics.system().RemoveConstraint(o.joint);
        o.joint = nullptr;
        m_gale.cue("metal/tear", at, 1.0f, 14.0f, 0.85f);
        for (int k = 0; k < 14 && o.lit > 0.0f; ++k)
            m_gale.toss(Gale::Bit::Spark, at, {m_rng.range(-3, 3), m_rng.range(-1, 3), m_rng.range(-3, 3)});
    }
    // The timetable has said it lands in the street, so the gust that takes it is a good one.
    if (o.ordered && signCatalogue()[size_t(o.hung->sign)].shape == SignShape::Rooftop && !o.body.IsInvalid())
        m_physics.bodies().AddLinearVelocity(o.body, toJolt(glm::vec3(o.hung->place[2]) * 4.0f + glm::vec3(0, 1.5f, 0)));
    o.lit = 0.0f; // the feed goes with it
    o.state = State::Falling;
    o.since = 0.0f;
}

void Tear::smash(One& o, float hard)
{
    const glm::vec3 at = centre(o);
    const float loud = std::clamp(hard * std::sqrt(o.mass) / 90.0f, 0.15f, 1.0f);
    m_gale.cue(o.mass > 60.0f && hard > 4.0f ? "metal/crash" : "metal/crunch", at, loud, 8.0f + 10.0f * loud, o.mass > 200.0f ? 0.85f : 1.05f);
    if (o.smashed)
        return;
    redline::log::info("Sign hit something " + std::to_string(at.y) + " m up, " + std::to_string(o.since) + " s after it broke loose");
    o.smashed = true;
    o.lit = 0.0f;
    // Thin glass with the air out of it: the tubes go off like bulbs, one after another.
    for (int k = 0; k < 3; ++k)
        m_gale.cue("glass/tube_break", at + glm::vec3(m_rng.range(-1, 1), 0, m_rng.range(-1, 1)), 0.9f, 9.0f, m_rng.range(0.8f, 1.15f));
    // And in a shower: a few score pieces for a big one.
    const glm::mat3 r(o.now);
    const int bits = std::min(70, 16 + int(o.bolts.area * 9.0f));
    for (int k = 0; k < bits; ++k)
        m_gale.toss(Gale::Bit::Glass, at + r * (o.half * glm::vec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1))) + glm::vec3(0, 0.08f, 0),
                    o.was * 0.25f + glm::vec3(m_rng.range(-2.4f, 2.4f), m_rng.range(0.5f, 3.0f), m_rng.range(-2.4f, 2.4f)), k);
    for (int k = 0; k < 18; ++k)
        m_gale.toss(Gale::Bit::Spark, at, {m_rng.range(-4, 4), m_rng.range(1, 5), m_rng.range(-4, 4)});
    ++m_down;
}

// It came down while you were somewhere else: flat in the road a little way out from its wall.
void Tear::lay(One& o)
{
    const SignEntry& e = signCatalogue()[size_t(o.hung->sign)];
    const glm::vec3 at(o.hung->place[3]), n(o.hung->place[2]), x(o.hung->place[0]);
    const glm::vec3 out = e.shape == SignShape::Blade ? x : n; // away from the building
    Rng rng(uint64_t(o.seed) + 4u);
    const glm::vec2 wind = m_gale.wind().toward();
    glm::vec2 p{at.x, at.z};
    float y = kPave;
    bool found = false;
    for (int k = 0; k < 12 && !found; ++k) {
        const float far = (e.shape == SignShape::Rooftop ? 2.5f : 0.6f) + std::max(o.half.x, o.half.y) + 0.5f * float(k % 4);
        p = glm::vec2(at.x, at.z) + glm::vec2(out.x, out.z) * far + wind * (0.6f * float(k / 4) + rng.range(0.0f, 0.5f));
        const int g = m_gale.wind().roof(p) > 0.0f ? -1 : m_city.groundAt(p);
        found = g >= 0;
        y = g == 0 ? 0.0f : kPave;
    }
    o.smashed = o.told = true;
    o.lit = 0.0f;
    o.state = State::Down;
    o.since = 1000.0f;
    ++m_down;
    prepare(o);
    if (!found) { // over water, or no room under it: it's gone, that's all
        o.swept = true;
        o.now[3].y = -50.0f;
        return;
    }
    const glm::mat3 r = glm::mat3_cast(glm::angleAxis(rng.range(0.0f, kTau), glm::vec3(0, 1, 0)) * glm::angleAxis((rng.below(2) ? 0.5f : -0.5f) * kPi, glm::vec3(1, 0, 0)));
    o.now = glm::mat4(r);
    o.now[3] = glm::vec4(glm::vec3(p.x, y + o.half.z + 0.02f, p.y) - r * o.middle, 1.0f);
}

void Tear::live(One& o, float dt)
{
    const SignEntry& e = signCatalogue()[size_t(o.hung->sign)];
    o.since += dt;
    o.quiet -= dt;
    if (o.state == State::Up) {
        const glm::vec3 at(o.hung->place[3]), face(o.hung->place[2]);
        const glm::vec3 v = m_gale.wind().at(at + (e.shape == SignShape::Fascia ? face : glm::vec3(0.0f)));
        const float across = std::max(std::abs(glm::dot(v, face)), 0.35f * glm::length(v));
        const float worst = o.ordered ? 0.0f : o.bolts.breaksAt();
        o.strain = o.ordered ? 1.0f : std::min(across / std::max(worst, 1.0f), 1.2f);
        if (o.strain > 0.6f)
            prepare(o);
        // It works on what's left of its brackets, a few hertz, more as they go.
        const float gone = 1.0f - float(o.bolts.left()) / float(o.bolts.all.size());
        const float give = (0.004f + 0.07f * gone) * o.strain * o.strain;
        o.rate += ((glm::dot(v, face) > 0 ? give : -give) - o.shake) * 260.0f * (1.0f - 0.75f * gone) * dt - o.rate * 3.0f * dt;
        o.shake += o.rate * dt;
        int went = -1;
        if (o.since > 0.35f) // bolts don't all go in one frame, however hard it blows
            went = o.ordered ? int(std::find_if(o.bolts.all.begin(), o.bolts.all.end(), [](const auto& f) { return !f.gone; }) - o.bolts.all.begin()) : o.bolts.step(dt, across);
        if (went >= 0 && o.ordered && o.since < 1.2f)
            went = -1;
        if (went >= 0) {
            o.bolts.all[size_t(went)].gone = true;
            o.since = 0.0f;
            prepare(o);
            const glm::vec3 bolt(o.now * glm::vec4(o.bolts.all[size_t(went)].at, 0.0f, 1.0f));
            m_gale.cue("metal/tear", bolt, 0.8f, 11.0f, m_rng.range(0.85f, 1.1f));
            for (int k = 0; k < 10; ++k)
                m_gale.toss(Gale::Bit::Spark, bolt, {m_rng.range(-2, 2), m_rng.range(-0.5f, 2.5f), m_rng.range(-2, 2)});
            o.rate += o.shake > 0 ? 0.6f : -0.6f;
            if (o.bolts.left() == 1) {
                for (size_t i = 0; i < o.bolts.all.size(); ++i)
                    if (!o.bolts.all[i].gone)
                        went = int(i);
                show(o);
                cutLoose(o, went);
                return;
            }
        }
        // Turned a little about what still holds it: the wall for a projecting sign, its foot on a roof.
        const glm::vec3 pin = e.shape == SignShape::Blade ? glm::vec3(-e.size.x * 0.5f - kBladeGap, 0, 0) : e.shape == SignShape::Rooftop ? glm::vec3(0, -e.size.y * 0.5f - kRooftopLegs, 0) : glm::vec3(0, e.size.y * 0.4f, 0);
        const glm::vec3 axis = e.shape == SignShape::Blade ? glm::vec3(0, -1, 0) : glm::vec3(1, 0, 0);
        const float turn = e.shape == SignShape::Fascia ? -std::abs(o.shake) * 0.5f : o.shake;
        const float sag = e.shape == SignShape::Blade ? -0.10f * gone * gone : 0.0f; // the outer end drops as the top arms go
        const glm::mat3 r = glm::mat3_cast(glm::angleAxis(turn, axis) * glm::angleAxis(sag, glm::vec3(0, 0, 1)));
        o.now = o.hung->place * glm::mat4(glm::vec4(r[0], 0), glm::vec4(r[1], 0), glm::vec4(r[2], 0), glm::vec4(pin - r * pin, 1));
        // Its wiring is being pulled about: it stutters.
        const bool bad = gone > 0.0f && glm::fract(std::sin(std::floor(m_seconds * 14.0f) * 12.9898f + float(o.seed % 977u)) * 43758.5f) < 0.35f + 0.5f * gone;
        o.lit = bad ? 0.12f : 1.0f;
        return;
    }
    JPH::BodyInterface& b = m_physics.bodies();
    if (o.body.IsInvalid()) {
        if (o.state == State::Hanging)
            cutLoose(o, int(std::find_if(o.bolts.all.begin(), o.bolts.all.end(), [](const auto& f) { return !f.gone; }) - o.bolts.all.begin()));
        else if (!o.swept)
            solid(o, false);
        if (o.body.IsInvalid())
            return;
    }
    const glm::vec3 at = toGlm(JPH::Vec3(b.GetCenterOfMassPosition(o.body))), speed = toGlm(b.GetLinearVelocity(o.body)), spin = toGlm(b.GetAngularVelocity(o.body));
    const glm::mat3 r = glm::mat3_cast(toGlm(b.GetRotation(o.body)));
    o.now = glm::mat4(r);
    o.now[3] = glm::vec4(at - r * o.middle, 1.0f);
    const glm::vec3 wind = m_gale.wind().at(at + glm::vec3(0, 0.3f, 0));
    const aero::Push p = aero::plate(wind - speed, r, spin, glm::vec2(o.half) * 2.0f);
    const bool awake = b.IsActive(o.body);
    if (awake || glm::length(p.force) > 0.45f * o.mass * kG) {
        b.AddForce(o.body, toJolt(p.force));
        b.AddTorque(o.body, toJolt(p.torque));
    }
    // A blow is a change of speed that neither its weight nor the wind can account for.
    const float hit = glm::length(speed - o.was - o.pushed);
    if (o.since > 0.05f && hit > (o.state == State::Hanging ? 2.2f : 1.6f) && o.quiet <= 0.0f && awake) {
        o.quiet = 0.22f;
        if (o.state == State::Hanging && hit < 5.0f)
            m_gale.cue("metal/bang", at, std::min(0.8f, 0.18f * hit), 9.0f, m_rng.range(0.7f, 0.9f));
        else
            smash(o, hit);
    }
    o.was = speed;
    o.pushed = (p.force / o.mass + glm::vec3(0, o.joint ? 0.0f : -kG, 0)) * dt;
    if (o.state == State::Hanging) {
        o.lit = o.lit > 0.0f && o.since < 1.6f ? (glm::fract(std::sin(std::floor(m_seconds * 17.0f) * 78.233f) * 43758.5f) < 0.6f ? 0.0001f : 0.9f) : 0.0f;
        const float pull = o.joint && dt > 0.0f ? glm::length(toGlm(o.joint->GetTotalLambdaPosition())) / dt : 0.0f;
        o.strain = std::min(pull / o.jointHolds, 1.2f);
        if (!o.cable) // each swing draws it a little further
            o.jointHolds -= std::min(pull, o.jointHolds) * 0.05f * dt;
        if (o.since > 0.6f && (pull > o.jointHolds || (!o.cable && o.since > 25.0f)))
            letGo(o);
    } else {
        // Said when it's down, not when it first clips something on the way.
        const float reach = std::abs(r[0].y) * o.half.x + std::abs(r[1].y) * o.half.y + std::abs(r[2].y) * o.half.z;
        const bool street = at.y - reach < kPave + 0.4f;
        if (o.smashed && !o.told && (street || glm::length(speed) < 0.8f)) {
            o.told = true;
            redline::log::info("Sign down: " + std::to_string(at.y - reach) + " m up at its lowest, " + std::to_string(o.since) + " s after it broke loose, " + std::to_string(int(glm::distance(at, m_feet))) + " m from you");
            if (glm::distance(at, m_feet) < 60.0f)
                m_news = signCatalogue()[size_t(o.hung->sign)].shape != SignShape::Rooftop ? "A sign has torn off the wall."
                         : street                                                          ? "A whole rooftop sign has come down in the street."
                                                                                           : "A sign has gone over on the roof up there.";
        }
        const bool rests = glm::length(speed) < 0.25f && at.y < 40.0f;
        o.still = rests ? o.still + dt : 0.0f;
        if (o.state == State::Falling && (o.still > 1.0f || (o.smashed && o.since > 12.0f && glm::length(speed) < 0.8f)))
            o.state = State::Down;
    }
}

void Tear::show(One& o)
{
    m_signs.moved[o.hung] = {o.now, o.smashed && o.wreck && o.wreck->mesh ? -1.0f : std::max(o.lit, 0.0f)};
}

void Tear::update(float dt, const glm::vec3& feet, const glm::vec3& eye, float hour, float seconds)
{
    m_feet = feet;
    m_eye = eye;
    // A night begun late, or the clock put on: whatever should have gone by now went without you.
    const bool jumped = m_hour < 0.0f || hour > m_hour + 0.1f;
    m_hour = hour;
    m_seconds = seconds;
    m_inTheWay.clear();
    wrecks(dt);
    for (One& o : m_all) {
        const float far = glm::distance(centre(o), feet);
        if (far > kLive) {
            if (!o.body.IsInvalid() && far > kLive + 15.0f)
                unsolid(o); // the ground under it is about to go; it keeps its place
            if ((o.state == State::Up && hour > o.due + 0.1f && !o.cable) || (o.state == State::Falling && o.body.IsInvalid()))
                lay(o);
        } else if (jumped && o.state == State::Up && !o.ordered && hour > o.due) {
            lay(o);
        } else if (o.state != State::Up || hour > o.due - 0.6f || o.ordered)
            live(o, dt);
        if (o.state == State::Up && !m_signs.moved.count(o.hung) && std::abs(o.shake) < 1e-3f)
            continue;
        show(o);
        // In the road: the traffic waits. After three minutes, with your back turned, it's been dragged to the wall.
        if (o.state == State::Down && !o.swept) {
            const glm::vec3 at = centre(o);
            if (o.since > 180.0f && far > 55.0f && o.body.IsInvalid() == false)
                unsolid(o);
            if (o.since > 180.0f && far > 55.0f && m_city.groundAt({at.x, at.z}) == 0) {
                const glm::vec3 home(o.hung->place[3]);
                for (float t = 0.2f; t < 1.0f; t += 0.1f) {
                    const glm::vec2 q = glm::mix(glm::vec2(at.x, at.z), glm::vec2(home.x, home.z), t);
                    if (m_gale.wind().roof(q) <= 0.0f && m_city.groundAt(q) == 1) {
                        o.now[3] += glm::vec4(q.x - at.x, kPave, q.y - at.z, 0.0f);
                        break;
                    }
                }
                o.since = 0.0f;
            }
        }
        if (o.state != State::Up && !o.swept && far < 260.0f) {
            const glm::vec3 at = centre(o);
            if (at.y < 3.0f && m_gale.wind().roof({at.x, at.z}) <= 0.0f) {
                const glm::vec3 v = o.body.IsInvalid() ? glm::vec3(0.0f) : toGlm(m_physics.bodies().GetLinearVelocity(o.body));
                m_inTheWay.push_back({{at.x, at.z}, {v.x, v.z}, std::min(std::max(o.half.x, o.half.y), 3.0f) * 0.8f});
            }
        }
    }
}

void Tear::order(glm::vec2 at, bool cable, bool justNow)
{
    if (m_ordered)
        return;
    m_ordered = true;
    const Hung* best = nullptr;
    float most = 0.0f;
    const int cx = int(std::floor(at.x / kChunk)), cz = int(std::floor(at.y / kChunk));
    for (int x = cx - 1; x <= cx + 1; ++x)
        for (int z = cz - 1; z <= cz + 1; ++z)
            if (const std::vector<Hung>* all = m_signs.hungIn(x, z))
                for (const Hung& h : *all) {
                    const SignEntry& e = signCatalogue()[size_t(h.sign)];
                    const float far = glm::distance(glm::vec2(h.place[3].x, h.place[3].z), at);
                    if (e.shape == SignShape::Window || e.shape == SignShape::Fascia || far > 90.0f)
                        continue;
                    // A roof sign with the wind behind it goes over the edge; the others only fall back on the roof.
                    const bool roof = e.shape == SignShape::Rooftop;
                    if (roof && glm::dot(glm::vec2(h.place[2].x, h.place[2].z), m_gale.wind().toward()) < 0.15f)
                        continue;
                    if (const float big = e.size.x * e.size.y * (roof ? 3.0f : 1.0f) / (30.0f + far); big > most)
                        most = big, best = &h;
                }
    if (!best)
        return;
    auto it = std::find_if(m_all.begin(), m_all.end(), [&](const One& o) { return o.hung == best; });
    if (it == m_all.end())
        it = m_all.insert(m_all.end(), make(*best, m_hour));
    if (it->state != State::Up)
        return;
    const glm::vec3 up(best->place[3]);
    redline::log::info("The timetable takes " + signCatalogue()[size_t(best->sign)].id + " at " + std::to_string(int(up.x)) + " " + std::to_string(int(up.y)) + " " + std::to_string(int(up.z)) + (justNow ? " now" : " already"));
    it->ordered = true;
    it->cable = cable;
    it->due = 0.0f;
    if (justNow)
        return;
    for (size_t i = 0; i < it->bolts.all.size(); ++i)
        it->bolts.all[i].gone = i > 0;
    if (!cable) {
        lay(*it);
        return;
    }
    // Hanging straight down off its top corner, dark.
    const glm::vec3 pin(it->bolts.all[0].at, 0.0f), under = glm::normalize(it->middle - pin);
    const glm::vec3 where(best->place * glm::vec4(pin, 1.0f));
    const glm::mat3 r = hangingFrom(glm::mat3(best->place), under);
    it->now = glm::mat4(r);
    it->now[3] = glm::vec4(where - r * pin, 1.0f);
    it->state = State::Hanging;
    it->since = 10.0f;
    it->lit = 0.0f;
}

glm::vec3 Tear::drop(const glm::vec3& near, SignShape shape)
{
    const Hung* best = nullptr;
    float nearest = 1e9f;
    const int cx = int(std::floor(near.x / kChunk)), cz = int(std::floor(near.z / kChunk));
    for (int x = cx - 1; x <= cx + 1; ++x)
        for (int z = cz - 1; z <= cz + 1; ++z)
            if (const std::vector<Hung>* all = m_signs.hungIn(x, z))
                for (const Hung& h : *all)
                    if (const float d = glm::distance(glm::vec3(h.place[3]), near); signCatalogue()[size_t(h.sign)].shape == shape && d < nearest)
                        nearest = d, best = &h;
    if (!best)
        return glm::vec3(0.0f);
    auto it = std::find_if(m_all.begin(), m_all.end(), [&](const One& o) { return o.hung == best; });
    if (it == m_all.end())
        it = m_all.insert(m_all.end(), make(*best, m_hour));
    it->ordered = true;
    it->due = 0.0f;
    return glm::vec3(best->place[3]);
}

void Tear::draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const
{
    const Stage world{glm::mat3(1.0f), glm::vec3(0.0f), &out, nullptr, nullptr};
    for (const One& o : m_all)
        if (o.smashed && o.wreck && o.wreck->mesh && o.now[3].y > -40.0f && glm::distance(glm::vec3(o.now[3]), eye) < 400.0f)
            world.put(o.wreck->mesh.get(), glm::vec3(o.now[3]), glm::mat3(o.now));
}

void Tear::sound(Sound& s)
{
    for (const One& o : m_all) {
        const float far = glm::distance(centre(o), m_eye);
        if (far > 80.0f || o.smashed || o.strain < 0.55f || (o.state != State::Up && o.state != State::Hanging))
            continue;
        // The bracket complaining, before anything has gone.
        s.from("metal/groaning_1", o.seed, centre(o), 0.6f * glm::smoothstep(0.55f, 1.0f, o.strain), 7.0f, o.mass > 150.0f ? 0.7f : 1.0f);
    }
}

glm::vec3 Tear::struck(const glm::vec3& feet) const
{
    for (const One& o : m_all) {
        if (o.body.IsInvalid() || o.state == State::Up || o.state == State::Down)
            continue;
        const JPH::BodyInterface& b = m_physics.bodies();
        const glm::vec3 at = centre(o), v = toGlm(b.GetLinearVelocity(o.body)), spin = toGlm(b.GetAngularVelocity(o.body));
        if (glm::distance(at, feet) > glm::length(o.half) + 2.0f)
            continue;
        for (float y : {0.35f, 0.9f, 1.5f}) {
            const glm::vec3 p = feet + glm::vec3(0, y, 0), l = glm::abs(glm::transpose(glm::mat3(o.now)) * (p - at)) - o.half;
            const glm::vec3 there = v + glm::cross(spin, p - at); // how fast the bit that reaches you is going
            if (std::max({l.x, l.y, l.z}) < 0.28f && glm::length(there) > 2.5f)
                return there * o.mass;
        }
    }
    return glm::vec3(0.0f);
}

Tear::Look Tear::look(const glm::vec3& hung) const
{
    for (const One& o : m_all)
        if (glm::distance(glm::vec3(o.hung->place[3]), hung) < 0.01f)
            return {centre(o), o.body.IsInvalid() ? glm::vec3(0.0f) : toGlm(m_physics.bodies().GetLinearVelocity(o.body)), o.mass, o.state == State::Down};
    return {};
}

std::string Tear::news()
{
    std::string n;
    std::swap(n, m_news);
    return n;
}

std::string Tear::roll() const
{
    int n[4] = {};
    float nearest = 1e9f;
    const One* one = nullptr;
    for (const One& o : m_all) {
        ++n[size_t(o.state)];
        if (const float d = glm::distance(centre(o), m_feet); o.state != State::Up && d < nearest)
            nearest = d, one = &o;
    }
    char line[320];
    int at = std::snprintf(line, sizeof line, "Signs: %d shaky, %d hanging, %d falling, %d down", n[0], n[1], n[2], n[3]);
    if (one) {
        const glm::vec3 c = centre(*one);
        at += std::snprintf(line + at, sizeof line - size_t(at), "; nearest %s, %.0f kg, at %.1f %.1f %.1f, %.0f m off", signCatalogue()[size_t(one->hung->sign)].id.c_str(), double(one->mass), double(c.x),
                      double(c.y), double(c.z), double(nearest));
    }
    if (m_most)
        std::snprintf(line + at, sizeof line - size_t(at), "; wrecks up to %zu triangles, %.1f ms to send", m_most, m_slowSend);
    return line;
}

} // namespace deck::tokyo
