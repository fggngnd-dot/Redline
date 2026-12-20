#include "destruction/Spans.h"

#include "GroundMeshes.h"
#include "Island.h"
#include "Pedestrians.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "destruction/Blast.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::destruction {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kHalfPi = 1.5707963f;
constexpr float kElSeatY = 6.4f;     // where the El's girders sit on the cross girders
constexpr float kDeckBearing = 2.1f; // a bridge's girders sit this far under the deck's top
const glm::vec3 kSteelPaint{0.20f, 0.23f, 0.22f};
const glm::vec3 kBridgePaint{0.16f, 0.22f, 0.19f};
const glm::vec3 kRail{0.45f, 0.42f, 0.40f};
const glm::vec3 kTorn{0.36f, 0.24f, 0.17f}; // rust and bare steel where it tore

float unit(uint64_t& s)
{
    s = s * 6364136223846793005ull + 1442695040888963407ull;
    return float(s >> 40) / float(1 << 24);
}
float range(uint64_t& s, float a, float b) { return a + (b - a) * unit(s); }

// Distance from a point to an axis-aligned box.
float boxDistance(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi)
{
    const glm::vec3 d = glm::max(glm::max(lo - p, p - hi), glm::vec3(0.0f));
    return glm::length(d);
}

// What a charge does to a steel member `d` m from it, as a share of what
// cuts it (`needs` kg in contact): falls off with the cube of the distance
// in charge-scaled metres (0.9 m per kg^1/3, about where a contact charge's
// cutting effect fades into plain blast load).
float steelDamage(float kg, float needs, float d)
{
    if (kg <= 0.0f)
        return 0.0f;
    const float scale = 0.9f * std::cbrt(kg);
    const float x = d / scale;
    return kg / needs / (1.0f + x * x * x);
}

void stripRect(const World& w, int axis, int line, int i, glm::vec2& lo, glm::vec2& hi)
{
    const glm::vec2 o = w.origin();
    const float p = w.pitch(), rw = w.roadWidth();
    if (axis == 0) {
        lo = o + glm::vec2(float(i) * p + rw, float(line) * p);
        hi = o + glm::vec2(float(i + 1) * p, float(line) * p + rw);
    } else {
        lo = o + glm::vec2(float(line) * p, float(i) * p + rw);
        hi = o + glm::vec2(float(line) * p + rw, float(i + 1) * p);
    }
}

bool stripBridge(const World& w, int axis, int line, int i, float& deck)
{
    // (The raw kind: a span already down still was a bridge.)
    const RoadKind k = axis == 0 ? w.roadX(i, line) : w.roadZ(line, i);
    deck = axis == 0 ? w.bridgeDeckX(i, line) : w.bridgeDeckZ(line, i);
    return k == RoadKind::Bridge;
}

bool stripEl(const World& w, int axis, int line, int i) { return axis == 0 ? w.elX(i, line) : w.elZ(line, i); }

// The El's cuts along a strip of length L (local, from the middle): its ends and the four bents.
void elCuts(float L, float cut[6])
{
    cut[0] = -L * 0.5f;
    for (int k = 0; k < World::kElBents; ++k)
        cut[k + 1] = elBentAt(-L * 0.5f, k);
    cut[5] = L * 0.5f;
}
int firstBit(uint8_t bits)
{
    for (int k = 0; k < 8; ++k)
        if ((bits >> k) & 1)
            return k;
    return 0;
}
bool subSpanDown(uint8_t bents, int j)
{
    return (j > 0 && ((bents >> (j - 1)) & 1)) || (j < World::kElBents && ((bents >> j) & 1));
}

// The local bounds of a piece (about its body origin), for hits on people.
void pieceBounds(const SpanPiece& p, glm::vec3& lo, glm::vec3& hi)
{
    switch (p.kind) {
    case SpanPiece::Kind::Deck: {
        const float h = (p.a1 - p.a0) * 0.5f;
        lo = {-h, p.deck - kDeckBearing, -7.0f};
        hi = {h, p.deck + 0.6f, 7.0f};
        break;
    }
    case SpanPiece::Kind::ElSpan: {
        const float h = (p.a1 - p.a0) * 0.5f;
        lo = {-h, kElSeatY, p.station ? -7.0f : -4.1f};
        hi = {h, 7.9f, p.station ? 7.0f : 4.1f};
        break;
    }
    default:
        lo = -p.half;
        hi = p.half;
        break;
    }
}

} // namespace

uint64_t spanId(int axis, int line, int i)
{
    return 0x5350000000000000ull | (uint64_t(axis & 1) << 48) | (uint64_t(uint32_t(line) & 0xFFFFFF) << 24) | uint64_t(uint32_t(i) & 0xFFFFFF);
}

glm::quat Span::frame() const
{
    return axis == 0 ? glm::quat(1, 0, 0, 0) : glm::angleAxis(-kHalfPi, glm::vec3(0, 1, 0)); // local X along the strip
}

glm::vec3 Span::toWorld(const glm::vec3& l) const
{
    const glm::vec2 c = centre();
    return glm::vec3(c.x, 0.0f, c.y) + frame() * l;
}

glm::vec3 Span::toLocal(const glm::vec3& w) const
{
    const glm::vec2 c = centre();
    return glm::inverse(frame()) * (w - glm::vec3(c.x, 0.0f, c.y));
}

SpanSystem::SpanSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world)
    : m_physics(physics), m_world(std::move(world))
{
}

SpanSystem::~SpanSystem()
{
    for (Span& s : m_spans) {
        dropBodies(s);
        for (JPH::BodyID& b : s.ruins)
            m_physics.removeAndDestroy(b);
        s.ruins.clear();
    }
    m_world->clearSpanStates();
}

const Span* SpanSystem::span(uint64_t id) const
{
    for (const Span& s : m_spans)
        if (s.id == id)
            return &s;
    return nullptr;
}

Span* SpanSystem::find(uint64_t id)
{
    for (Span& s : m_spans)
        if (s.id == id)
            return &s;
    return nullptr;
}

Span& SpanSystem::touch(int axis, int line, int i)
{
    const uint64_t id = spanId(axis, line, i);
    if (Span* s = find(id))
        return *s;
    const World& w = *m_world;
    Span s;
    s.id = id;
    s.axis = axis;
    s.line = line;
    s.i = i;
    stripRect(w, axis, line, i, s.lo, s.hi);
    s.bridge = stripBridge(w, axis, line, i, s.deck);
    s.el = stripEl(w, axis, line, i);
    s.bed = bedUnder(s, s.centre());
    s.overWater = s.bed < kWaterLevel;
    m_spans.push_back(std::move(s));
    return m_spans.back();
}

float SpanSystem::bedUnder(const Span& s, glm::vec2 at) const
{
    (void)s;
    return m_world->island().heightAt(at);
}

bool SpanSystem::nearestStrip(const glm::vec3& at, float reach, bool bridge, int& axis, int& line, int& i) const
{
    const World& w = *m_world;
    const glm::vec2 p{at.x, at.z};
    const int bx0 = w.blockX(p.x - reach) - 1, bx1 = w.blockX(p.x + reach) + 1;
    const int bz0 = w.blockZ(p.y - reach) - 1, bz1 = w.blockZ(p.y + reach) + 1;
    float best = reach;
    bool found = false;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx)
            for (int ax = 0; ax < 2; ++ax) {
                const int ln = ax == 0 ? bz : bx, k = ax == 0 ? bx : bz;
                float deck = 0.0f;
                const bool isBridge = stripBridge(w, ax, ln, k, deck);
                if (bridge ? !isBridge : !stripEl(w, ax, ln, k))
                    continue;
                if (const Span* s = span(spanId(ax, ln, k)))
                    if (s->state != Span::State::Standing && (bridge || s->bentsDown == 0x0F))
                        continue;
                glm::vec2 lo, hi;
                stripRect(w, ax, ln, k, lo, hi);
                const glm::vec2 q = glm::clamp(p, lo, hi);
                const float d = glm::length(q - p);
                if (d < best) {
                    best = d;
                    axis = ax;
                    line = ln;
                    i = k;
                    found = true;
                }
            }
    return found;
}

int SpanSystem::blast(const glm::vec3& centre, float tntKg, bool highExplosive)
{
    const float kg = highExplosive ? tntKg : tntKg * kFuelAgainstSteel;
    if (kg < 0.05f)
        return 0;
    const World& w = *m_world;
    // Past this a charge does under 1% of a column.
    const float reach = 0.9f * std::cbrt(kg) * std::cbrt(std::max(kg / kColumnNeedsKg / 0.01f, 1.0f)) + 2.0f;
    const glm::vec2 p{centre.x, centre.z};
    const int bx0 = w.blockX(p.x - reach) - 1, bx1 = w.blockX(p.x + reach) + 1;
    const int bz0 = w.blockZ(p.y - reach) - 1, bz1 = w.blockZ(p.y + reach) + 1;
    int down = 0;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx)
            for (int ax = 0; ax < 2; ++ax) {
                const int ln = ax == 0 ? bz : bx, k = ax == 0 ? bx : bz;
                float deck = 0.0f;
                const bool isBridge = stripBridge(w, ax, ln, k, deck);
                const bool isEl = stripEl(w, ax, ln, k);
                if (!isBridge && !isEl)
                    continue;
                glm::vec2 lo, hi;
                stripRect(w, ax, ln, k, lo, hi);
                const glm::vec2 q = glm::clamp(p, lo - glm::vec2(1.0f), hi + glm::vec2(1.0f));
                if (glm::length(q - p) > reach)
                    continue;
                // Only strips the charge actually reaches get a record.
                Span probe;
                probe.axis = ax;
                probe.lo = lo;
                probe.hi = hi;
                const glm::vec3 b = probe.toLocal(centre);
                const float L = probe.length();
                float deckHit = 0.0f, bentHit[4] = {0, 0, 0, 0};
                if (isBridge) {
                    const float d = boxDistance(b, {-L * 0.5f, deck - kDeckBearing, -4.75f}, {L * 0.5f, deck - 0.8f, 4.75f});
                    deckHit = steelDamage(kg, kDeckNeedsKg, d);
                }
                if (isEl)
                    for (int bent = 0; bent < World::kElBents; ++bent) {
                        const float a = elBentAt(-L * 0.5f, bent);
                        float worst = 0.0f;
                        for (float side : {-1.0f, 1.0f}) {
                            const float c = side * kElColumnOffset;
                            const float d = boxDistance(b, {a - 0.25f, 0.0f, c - 0.25f}, {a + 0.25f, 6.2f, c + 0.25f});
                            worst = std::max(worst, steelDamage(kg, kColumnNeedsKg, d));
                        }
                        bentHit[bent] = worst;
                    }
                const float most = std::max({deckHit, bentHit[0], bentHit[1], bentHit[2], bentHit[3]});
                if (most < 0.01f)
                    continue;
                Span& s = touch(ax, ln, k);
                if (s.state == Span::State::Cleared)
                    continue; // (being rebuilt: nothing there to hurt)
                const bool deckStanding = s.bridge && !(s.state != Span::State::Standing && s.deckDamage >= 1.0f);
                if (deckStanding && deckHit > 0.0f) {
                    const float before = s.deckDamage;
                    s.deckDamage += deckHit;
                    if (s.deckDamage >= 1.0f) {
                        s.deckDamage = 1.0f;
                        collapseDeck(s, b.x);
                        ++down;
                        continue;
                    }
                    if (before < 0.5f && s.deckDamage >= 0.5f) {
                        DestructionEvent e;
                        e.kind = DestructionEvent::Kind::SteelGroan;
                        e.position = s.toWorld({b.x, deck - 1.4f, 0.0f});
                        e.size = 1.0f;
                        m_events.push_back(e);
                        m_messages.push_back({e.position, "The bridge deck is sagging: one more hit and it goes."});
                    }
                }
                uint8_t failing = 0;
                for (int bent = 0; bent < World::kElBents; ++bent) {
                    if (((s.bentsDown >> bent) & 1) || bentHit[bent] <= 0.0f)
                        continue;
                    s.bentDamage[bent] += bentHit[bent];
                    if (s.bentDamage[bent] >= 1.0f)
                        failing |= uint8_t(1u << bent);
                }
                if (failing) {
                    const glm::vec3 push = glm::vec3(centre.x, 0.0f, centre.z);
                    collapseBents(s, failing, centre, push);
                    ++down;
                }
            }
    return down;
}

bool SpanSystem::carImpact(const glm::vec3& point, float speed, float mass, const glm::vec3& direction)
{
    const float energy = 0.5f * mass * speed * speed;
    if (energy < kImpactShrugJ || point.y > 6.0f)
        return false;
    int axis = 0, line = 0, i = 0;
    if (!nearestStrip(point, 9.0f, false, axis, line, i))
        return false;
    Span probe;
    probe.axis = axis;
    stripRect(*m_world, axis, line, i, probe.lo, probe.hi);
    const glm::vec3 b = probe.toLocal(point);
    const float L = probe.length();
    // Which column it hit (a car's crash point is on its bumper: within ~1.5 m of the steel).
    int bent = -1;
    float best = 1.6f;
    for (int k = 0; k < World::kElBents; ++k)
        for (float side : {-1.0f, 1.0f}) {
            const glm::vec2 c{elBentAt(-L * 0.5f, k), side * kElColumnOffset};
            const float d = glm::length(glm::vec2(b.x, b.z) - c);
            if (d < best) {
                best = d;
                bent = k;
            }
        }
    if (bent < 0)
        return false;
    Span& s = touch(axis, line, i);
    if (s.state == Span::State::Cleared || ((s.bentsDown >> bent) & 1))
        return false;
    s.bentDamage[bent] += (energy - kImpactShrugJ) / kImpactFailJ;
    DestructionEvent e;
    e.kind = DestructionEvent::Kind::SteelGroan;
    e.position = s.toWorld({elBentAt(-L * 0.5f, bent), 5.0f, 0.0f});
    e.size = std::min(1.0f, s.bentDamage[bent]);
    m_events.push_back(e);
    if (s.bentDamage[bent] < 1.0f)
        return false;
    const glm::vec3 from = point - direction * 3.0f;
    collapseBents(s, uint8_t(1u << bent), from, from);
    return true;
}

std::string SpanSystem::bringDownNearest(const glm::vec3& at, float reach, bool bridge)
{
    int axis = 0, line = 0, i = 0;
    if (!nearestStrip(at, reach, bridge, axis, line, i))
        return {};
    Span& s = touch(axis, line, i);
    const glm::vec3 b = s.toLocal(at);
    if (bridge) {
        s.deckDamage = 1.0f;
        collapseDeck(s, std::clamp(b.x, -s.length() * 0.5f, s.length() * 0.5f));
        return "bridge deck";
    }
    // The bent nearest the player.
    int bent = 0;
    float best = 1e9f;
    for (int k = 0; k < World::kElBents; ++k) {
        if ((s.bentsDown >> k) & 1)
            continue;
        const float d = std::abs(elBentAt(-s.length() * 0.5f, k) - b.x);
        if (d < best) {
            best = d;
            bent = k;
        }
    }
    s.bentDamage[bent] = 1.0f;
    collapseBents(s, uint8_t(1u << bent), at, at);
    return "El span";
}

JPH::Ref<JPH::Shape> SpanSystem::shapeFor(const SpanPiece& p) const
{
    auto box = [](const glm::vec3& h) { return new JPH::BoxShape(JPH::Vec3(std::max(h.x, 0.06f), std::max(h.y, 0.06f), std::max(h.z, 0.06f)), 0.05f); };
    if (p.kind == SpanPiece::Kind::Deck || p.kind == SpanPiece::Kind::ElSpan) {
        JPH::StaticCompoundShapeSettings cs;
        const float h = (p.a1 - p.a0) * 0.5f;
        auto add = [&](const glm::vec3& c, const glm::vec3& half) { cs.AddShape(JPH::Vec3(c.x, c.y, c.z), JPH::Quat::sIdentity(), box(half)); };
        if (p.kind == SpanPiece::Kind::Deck) {
            const float rw = m_world->roadWidth() * 0.5f;
            add({0.0f, p.deck - 0.4f, 0.0f}, {h, 0.4f, rw});
            for (float c : {-4.5f, 0.0f, 4.5f})
                add({0.0f, p.deck - 1.45f, c}, {h, 0.65f, 0.25f});
            for (float side : {-1.0f, 1.0f})
                add({0.0f, p.deck + 0.275f, side * (rw - 0.2f)}, {h, 0.275f, 0.2f});
        } else {
            for (float c : {-3.9f, 3.9f})
                add({0.0f, 7.05f, c}, {h, 0.65f, 0.12f});
            for (float c : {-1.9f, 1.9f})
                add({0.0f, 6.8f, c}, {h, 0.4f, 0.2f});
            add({0.0f, 7.29f, 0.0f}, {h, 0.09f, 3.2f}); // the ties
            if (p.station)
                for (float side : {-1.0f, 1.0f})
                    add({0.0f, 7.1f, side * 5.175f}, {h, 0.7f, 1.625f});
        }
        JPH::ShapeSettings::ShapeResult r = cs.Create();
        if (r.IsValid())
            return r.Get();
        return box({h, 0.5f, 3.0f});
    }
    return box(p.half);
}

void SpanSystem::addPiece(Span& s, SpanPiece p, const glm::vec3& velocity, const glm::vec3& spin)
{
    const float len = p.a1 - p.a0;
    switch (p.kind) {
    case SpanPiece::Kind::Deck:
        // Slab (0.8 m of concrete over the road's width) and three plate girders ~600 kg/m.
        p.mass = std::min(kMaxPieceKg, len * (m_world->roadWidth() * 0.8f * 2400.0f + 3.0f * 600.0f));
        p.position = s.toWorld({(p.a0 + p.a1) * 0.5f, 0.0f, 0.0f});
        p.rotation = s.frame();
        break;
    case SpanPiece::Kind::ElSpan:
        // Two tracks of riveted girders, ties and rail: ~1.6 t a metre (platforms add their concrete).
        p.mass = std::min(kMaxPieceKg, len * (1600.0f + (p.station ? 2.0f * 3.25f * 0.5f * 2400.0f : 0.0f)));
        p.position = s.toWorld({(p.a0 + p.a1) * 0.5f, 0.0f, 0.0f});
        p.rotation = s.frame();
        break;
    case SpanPiece::Kind::Column: p.mass = 2800.0f; break;
    case SpanPiece::Kind::CrossGirder: p.mass = 4200.0f; break;
    case SpanPiece::Kind::Chunk:
        p.mass = p.rail ? 60.0f * p.half.x * 2.0f : std::max(30.0f, 8.0f * p.half.x * p.half.y * p.half.z * 2400.0f);
        break;
    }
    JPH::Ref<JPH::Shape> shape = shapeFor(p);
    p.body = m_physics.addDynamic(shape.GetPtr(), p.position, p.rotation, p.mass, 0.7f, 0.05f);
    if (p.body.IsInvalid())
        return;
    const size_t k = p.body.GetIndex();
    if (k >= m_isPiece.size())
        m_isPiece.resize(k + 256, 0);
    m_isPiece[k] = 1;
    auto& bi = m_physics.bodies();
    bi.SetLinearVelocity(p.body, toJolt(velocity));
    bi.SetAngularVelocity(p.body, toJolt(spin));
    s.pieces.push_back(std::move(p));
}

void SpanSystem::hingePiece(Span& s, SpanPiece& p, float hingeAlong, float hingeY)
{
    if (p.body.IsInvalid())
        return;
    JPH::HingeConstraintSettings hs;
    hs.mSpace = JPH::EConstraintSpace::WorldSpace;
    p.hingeAt = s.toWorld({hingeAlong, hingeY, 0.0f});
    hs.mPoint1 = hs.mPoint2 = JPH::RVec3(toJolt(p.hingeAt));
    const glm::vec3 axis = s.frame() * glm::vec3(0, 0, 1), normal = s.frame() * glm::vec3(1, 0, 0);
    hs.mHingeAxis1 = hs.mHingeAxis2 = toJolt(axis);
    hs.mNormalAxis1 = hs.mNormalAxis2 = toJolt(normal);
    {
        JPH::BodyLockWrite lock(m_physics.system().GetBodyLockInterface(), p.body);
        if (!lock.Succeeded())
            return;
        p.hinge = hs.Create(JPH::Body::sFixedToWorld, lock.GetBody());
    }
    m_physics.system().AddConstraint(p.hinge.GetPtr());
}

void SpanSystem::collapseDeck(Span& s, float breakAlong)
{
    if (s.deckDown)
        return;
    const float L = s.length(), h = L * 0.5f;
    s.deckDown = true;
    s.state = Span::State::Falling;
    s.t = 0.0f;
    s.stale = true;
    ++s.version;
    uint64_t seed = s.id ^ m_seed++;
    breakAlong = std::clamp(breakAlong, -h, h);
    const glm::vec3 snapAt = s.toWorld({breakAlong, s.deck - 1.0f, 0.0f});
    const int bascule = s.bridge ? m_world->movableBridgeAt(s.axis, s.line, s.i) : -1;
    if (bascule >= 0) {
        // An opening bridge: the channel between a0 and a1 is the leaves'
        // (infra::BridgeSystem), not deck. The short approach decks either side
        // drop off their abutments, and the leaves are broken where they stand.
        const MovableBridge& mb = m_world->movableBridges()[size_t(bascule)];
        const float start = s.axis == 0 ? s.lo.x : s.lo.y;
        const float la0 = mb.a0 - start - h, la1 = mb.a1 - start - h;
        for (int side : {-1, 1}) {
            SpanPiece p;
            p.kind = SpanPiece::Kind::Deck;
            p.a0 = side < 0 ? -h + 0.1f : la1 + 0.1f;
            p.a1 = side < 0 ? la0 - 0.1f : h - 0.1f;
            if (p.a1 - p.a0 < 1.0f)
                continue;
            p.deck = s.deck;
            p.brokeAt = side < 0 ? 1 : -1;
            p.keepHinge = unit(seed) < 0.5f;
            addPiece(s, p, glm::vec3(0.0f), glm::vec3(0.0f));
            hingePiece(s, s.pieces.back(), side < 0 ? -h : h, s.deck - kDeckBearing);
        }
        if (onBasculeDown)
            onBasculeDown(bascule);
    } else if (std::abs(breakAlong) > h - 12.0f) {
        // Hit near one end: that end comes off its bearings and the whole deck swings down off the other.
        SpanPiece p;
        p.kind = SpanPiece::Kind::Deck;
        p.a0 = -h + 0.1f;
        p.a1 = h - 0.1f;
        p.deck = s.deck;
        p.brokeAt = breakAlong > 0.0f ? 1 : -1;
        p.keepHinge = unit(seed) < 0.35f;
        addPiece(s, p, glm::vec3(0.0f), glm::vec3(0.0f));
        hingePiece(s, s.pieces.back(), breakAlong > 0.0f ? -h : h, s.deck - kDeckBearing);
    } else {
        // Broken at the blast: two halves fold down into a V, each hanging off its abutment.
        for (int side : {-1, 1}) {
            SpanPiece p;
            p.kind = SpanPiece::Kind::Deck;
            // (The charge takes a metre or two of slab and girder with it: the halves don't jam as an arch.)
            p.a0 = side < 0 ? -h + 0.1f : breakAlong + 0.9f;
            p.a1 = side < 0 ? breakAlong - 0.9f : h - 0.1f;
            p.deck = s.deck;
            p.brokeAt = side < 0 ? 1 : -1;
            p.keepHinge = unit(seed) < (side < 0 ? 0.55f : 0.3f);
            addPiece(s, p, glm::vec3(0.0f), glm::vec3(0.0f));
            hingePiece(s, s.pieces.back(), side < 0 ? -h : h, s.deck - kDeckBearing);
        }
        // Lumps of the slab and the asphalt thrown out of the break.
        for (int k = 0; k < 14; ++k) {
            SpanPiece c;
            c.kind = SpanPiece::Kind::Chunk;
            c.half = {range(seed, 0.2f, 0.6f), range(seed, 0.15f, 0.35f), range(seed, 0.2f, 0.55f)};
            c.position = s.toWorld({breakAlong + range(seed, -1.2f, 1.2f), s.deck + 0.4f + range(seed, 0.0f, 0.6f), range(seed, -6.0f, 6.0f)});
            c.rotation = glm::angleAxis(range(seed, 0.0f, 6.28f), glm::normalize(glm::vec3(range(seed, -1, 1), 1.0f, range(seed, -1, 1))));
            const glm::vec3 v = s.frame() * glm::vec3(range(seed, -3.0f, 3.0f), range(seed, 2.0f, 6.0f), range(seed, -3.0f, 3.0f));
            addPiece(s, c, v, glm::vec3(range(seed, -4, 4), range(seed, -4, 4), range(seed, -4, 4)));
        }
    }
    // An El over the bridge goes down with it (its columns stand on the deck).
    if (s.el && s.bentsDown != 0x0F)
        collapseBents(s, uint8_t(0x0F & ~s.bentsDown), snapAt, snapAt);
    DestructionEvent snap;
    snap.kind = DestructionEvent::Kind::SteelSnap;
    snap.position = snapAt;
    snap.size = 3.0f;
    m_events.push_back(snap);
    DestructionEvent fall;
    fall.kind = DestructionEvent::Kind::Collapse;
    fall.position = snapAt;
    fall.size = 30.0f;
    fall.mat = StructMat::Concrete;
    m_events.push_back(fall);
    DestructionEvent wake;
    wake.kind = DestructionEvent::Kind::Wake;
    wake.position = snapAt;
    m_events.push_back(wake);
    m_messages.push_back({snapAt, "The bridge is coming down. Get off it!"});
    {
        char line[160];
        std::snprintf(line, sizeof line, "Spans: bridge deck %d %d %d down (deck %.1f m over %.1f m)", s.axis, s.line, s.i, double(s.deck), double(s.bed));
        redline::log::info(line);
    }
    publish(s);
}

void SpanSystem::collapseBents(Span& s, uint8_t newBents, const glm::vec3& from, const glm::vec3& push)
{
    (void)push;
    newBents &= uint8_t(~s.bentsDown & 0x0F);
    if (!newBents)
        return;
    const uint8_t before = s.bentsDown, after = uint8_t(before | newBents);
    const float L = s.length();
    float cut[6];
    elCuts(L, cut);
    uint64_t seed = s.id ^ (m_seed++ * 0x9E3779B97F4A7C15ull);
    if (s.state == Span::State::Standing || s.state == Span::State::Down)
        s.t = 0.0f;
    s.state = Span::State::Falling;
    s.stale = true;
    s.bentsDown = after;
    ++s.version;
    const bool onDeck = s.deckDown; // going down with the bridge under it: no seats to hang from
    const bool station = elStationAt(*m_world, s.axis == 0 ? s.i : s.line, s.axis == 0 ? s.line : s.i, s.axis);
    const glm::vec3 fromLocal = s.toLocal(from);
    // Spans already lying from an earlier failure that hung off a bent that's going now: let them go.
    for (SpanPiece& p : s.pieces)
        if (p.hinge && p.kind == SpanPiece::Kind::ElSpan)
            for (int k = 0; k < World::kElBents; ++k)
                if (((newBents >> k) & 1) && glm::distance(p.hingeAt, s.toWorld({cut[k + 1], kElSeatY, 0.0f})) < 1.0f) {
                    m_physics.system().RemoveConstraint(p.hinge.GetPtr());
                    p.hinge = nullptr;
                    p.keepHinge = false;
                }
    // The bents that failed: their columns kicked out from the blast, the cross girder dropping.
    for (int k = 0; k < World::kElBents; ++k) {
        if (!((newBents >> k) & 1) || onDeck)
            continue;
        const float a = cut[k + 1];
        // A portal frame that's lost a leg doesn't stand on the other: both columns buckle (the cut
        // one kicked out by the blast or the truck, the other folding at its base) and come down.
        for (float side : {-1.0f, 1.0f}) {
            SpanPiece c;
            c.kind = SpanPiece::Kind::Column;
            c.half = {0.25f, 2.75f, 0.25f}; // (crumpled at the foot: shorter than it stood)
            glm::vec3 away = s.toWorld({a, 0.6f, side * kElColumnOffset}) - from;
            away.y = 0.0f;
            const float d = std::max(glm::length(away), 0.5f);
            away = d > 0.6f ? away / d : s.frame() * glm::vec3(0, 0, side);
            const glm::vec3 tiltAxis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), away));
            c.rotation = glm::angleAxis(range(seed, 0.12f, 0.25f), tiltAxis) * s.frame();
            c.position = s.toWorld({a, 0.0f, side * kElColumnOffset}) + c.rotation * glm::vec3(0.0f, 2.8f, 0.0f);
            const float kick = std::clamp(12.0f / d, 2.5f, 9.0f);
            const glm::vec3 v = away * kick + glm::vec3(0.0f, -1.0f, 0.0f);
            addPiece(s, c, v, tiltAxis * kick * 0.25f);
        }
        SpanPiece g;
        g.kind = SpanPiece::Kind::CrossGirder;
        g.half = {0.3f, 0.35f, kElColumnOffset + 0.3f};
        g.position = s.toWorld({a, 5.9f, 0.0f});
        g.rotation = glm::angleAxis(range(seed, -0.12f, 0.12f), s.frame() * glm::vec3(1, 0, 0)) * s.frame();
        addPiece(s, g, glm::vec3(0.0f, -0.5f, 0.0f), s.frame() * glm::vec3(range(seed, -0.3f, 0.3f), 0.0f, 0.0f));
        DestructionEvent snap;
        snap.kind = DestructionEvent::Kind::SteelSnap;
        snap.position = s.toWorld({a, 6.0f, 0.0f});
        snap.size = 2.0f;
        m_events.push_back(snap);
    }
    // The spans either side: down at the failed end, swinging on their seat at the other.
    for (int j = 0; j <= World::kElBents; ++j) {
        if (!subSpanDown(after, j) || subSpanDown(before, j))
            continue;
        SpanPiece p;
        p.kind = SpanPiece::Kind::ElSpan;
        p.a0 = cut[j] + 0.06f;
        p.a1 = cut[j + 1] - 0.06f;
        p.station = station && p.a0 >= -L * 0.5f + 7.9f && p.a1 <= L * 0.5f - 7.9f;
        const bool lowFails = j > 0 && ((after >> (j - 1)) & 1), highFails = j < World::kElBents && ((after >> j) & 1);
        p.brokeAt = lowFails && highFails ? 2 : lowFails ? -1 : 1;
        p.keepHinge = unit(seed) < 0.4f;
        // A blast throws the near span off sideways a little.
        const glm::vec3 mid = s.toWorld({(p.a0 + p.a1) * 0.5f, 7.0f, 0.0f});
        glm::vec3 away = mid - from;
        away.y = 0.0f;
        const float d = std::max(glm::length(away), 1.0f);
        const glm::vec3 v = onDeck ? glm::vec3(0.0f) : away / d * std::clamp(6.0f / d, 0.0f, 1.5f);
        addPiece(s, p, v, glm::vec3(0.0f));
        if (onDeck)
            continue;
        if (!lowFails)
            hingePiece(s, s.pieces.back(), cut[j], kElSeatY);
        else if (!highFails)
            hingePiece(s, s.pieces.back(), cut[j + 1], kElSeatY);
        // Ties and lengths of rail sprung loose at the torn ends.
        for (int r = 0; r < 3; ++r) {
            SpanPiece c;
            c.kind = SpanPiece::Kind::Chunk;
            c.rail = r == 0;
            c.half = c.rail ? glm::vec3(range(seed, 1.5f, 3.0f), 0.05f, 0.04f) : glm::vec3(0.12f, 0.09f, 1.3f);
            const float at = lowFails ? p.a0 + 0.5f : p.a1 - 0.5f;
            c.position = s.toWorld({at, 7.5f, range(seed, -2.5f, 2.5f)});
            c.rotation = s.frame() * glm::angleAxis(range(seed, -0.6f, 0.6f), glm::vec3(0, 1, 0));
            addPiece(s, c, s.frame() * glm::vec3(range(seed, -2, 2), range(seed, 1, 3), range(seed, -2, 2)),
                     glm::vec3(range(seed, -3, 3), range(seed, -3, 3), range(seed, -3, 3)));
        }
    }
    (void)fromLocal;
    if (!onDeck) {
        DestructionEvent fall;
        fall.kind = DestructionEvent::Kind::Collapse;
        fall.position = s.toWorld({cut[1 + firstBit(newBents)], 3.0f, 0.0f});
        fall.size = 14.0f;
        fall.mat = StructMat::Concrete;
        m_events.push_back(fall);
        DestructionEvent wake;
        wake.kind = DestructionEvent::Kind::Wake;
        wake.position = fall.position;
        m_events.push_back(wake);
        m_messages.push_back({fall.position, "The El is coming down!"});
    }
    {
        char line[160];
        std::snprintf(line, sizeof line, "Spans: El %d %d %d bents down %x -> %x", s.axis, s.line, s.i, unsigned(before), unsigned(after));
        redline::log::info(line);
    }
    publish(s);
}

void SpanSystem::publish(const Span& s)
{
    uint8_t bits = 0;
    if (s.deckDown)
        bits |= World::kSpanDeckDown;
    if (s.bentsDown && (s.state == Span::State::Falling || s.state == Span::State::Down))
        bits |= World::kSpanClosed;
    bits |= uint8_t(s.bentsDown << 2);
    m_world->setSpanState(s.axis, s.line, s.i, bits);
    // The chunks the strip and the junctions at its ends lie in.
    const World& w = *m_world;
    const float cs = w.chunkSize(), rw = w.roadWidth();
    const glm::vec2 lo = s.lo - glm::vec2(rw), hi = s.hi + glm::vec2(rw);
    const int x0 = int(std::floor((lo.x - w.origin().x) / cs)), x1 = int(std::floor((hi.x - w.origin().x) / cs));
    const int z0 = int(std::floor((lo.y - w.origin().y) / cs)), z1 = int(std::floor((hi.y - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const redline::ChunkCoord c{x, z};
            if (std::find(m_rebuilds.begin(), m_rebuilds.end(), c) == m_rebuilds.end())
                m_rebuilds.push_back(c);
        }
}

std::vector<redline::ChunkCoord> SpanSystem::chunksOf(const Span& s) const
{
    const World& w = *m_world;
    const float cs = w.chunkSize(), rw = w.roadWidth();
    const glm::vec2 lo = s.lo - glm::vec2(rw), hi = s.hi + glm::vec2(rw);
    std::vector<redline::ChunkCoord> out;
    const int x0 = int(std::floor((lo.x - w.origin().x) / cs)), x1 = int(std::floor((hi.x - w.origin().x) / cs));
    const int z0 = int(std::floor((lo.y - w.origin().y) / cs)), z1 = int(std::floor((hi.y - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            out.push_back({x, z});
    return out;
}

void SpanSystem::step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush)
{
    auto& bi = m_physics.bodies();
    for (Span& s : m_spans) {
        if (s.state != Span::State::Falling)
            continue;
        s.t += dt;
        if (s.stale && s.t > 0.1f) {
            bool pending = false;
            if (collisionPending)
                for (const redline::ChunkCoord& c : chunksOf(s))
                    pending = pending || collisionPending(c);
            s.stale = pending && s.t < 6.0f;
        }
        bool moving = false;
        for (SpanPiece& p : s.pieces) {
            if (p.body.IsInvalid())
                continue;
            p.position = toGlm(bi.GetPosition(p.body));
            p.rotation = toGlm(bi.GetRotation(p.body));
            const glm::vec3 v = toGlm(bi.GetLinearVelocity(p.body));
            const glm::vec3 w = toGlm(bi.GetAngularVelocity(p.body));
            const bool big = p.kind != SpanPiece::Kind::Chunk;
            const float speed = glm::length(v);
            p.still = speed < 0.3f && glm::length(w) < 0.12f ? p.still + dt : 0.0f;
            if (big && p.still < 1.5f)
                moving = true;
            // Landing: falling fast, then stopped short.
            if (p.lastVy < -3.0f && v.y - p.lastVy > 2.5f && big) {
                DestructionEvent e;
                glm::vec3 lo, hi;
                pieceBounds(p, lo, hi);
                e.position = p.position + p.rotation * glm::vec3(0.0f, lo.y, 0.0f);
                e.size = p.mass;
                const bool wet = s.overWater && e.position.y < kWaterLevel + 2.5f;
                if (wet) {
                    e.kind = DestructionEvent::Kind::Splash;
                    e.size = p.mass / 1000.0f;
                } else {
                    e.kind = p.kind == SpanPiece::Kind::Deck ? DestructionEvent::Kind::Land : DestructionEvent::Kind::SteelLand;
                    e.mat = StructMat::Concrete;
                }
                if (!p.landed || speed > 2.0f)
                    m_events.push_back(e);
                p.landed = true;
            }
            p.lastVy = v.y;
            // Off its seat once it's down (unless it stays hung there, one half of a V).
            if (p.hinge && !p.keepHinge && s.t > 1.2f && (p.landed || s.t > 9.0f) && glm::length(w) < 0.25f) {
                m_physics.system().RemoveConstraint(p.hinge.GetPtr());
                p.hinge = nullptr;
                DestructionEvent e;
                e.kind = DestructionEvent::Kind::SteelSnap;
                e.position = p.hingeAt;
                e.size = 1.0f;
                m_events.push_back(e);
            }
            // While the steel bends and tears: groans.
            s.groanQuiet -= dt;
            if (big && s.groanQuiet <= 0.0f && glm::length(w) > 0.08f) {
                DestructionEvent e;
                e.kind = DestructionEvent::Kind::SteelGroan;
                e.position = p.hinge ? p.hingeAt : p.position;
                e.size = 1.0f;
                m_events.push_back(e);
                s.groanQuiet = 1.1f + 0.8f * unit(m_seed);
            }
            // Fast pieces hurt whoever they reach.
            if (!big || speed < 3.5f)
                continue;
            glm::vec3 lo, hi;
            pieceBounds(p, lo, hi);
            const glm::quat inv = glm::inverse(p.rotation);
            auto reaches = [&](const glm::vec3& who, float reach) {
                const glm::vec3 l = inv * (who - p.position);
                return l.x > lo.x - reach && l.x < hi.x + reach && l.y > lo.y - reach && l.y < hi.y + reach && l.z > lo.z - reach &&
                       l.z < hi.z + reach;
            };
            if (reaches(playerPos + glm::vec3(0.0f, 0.9f, 0.0f), 0.5f)) {
                playerDamage += std::min(100.0f, std::min(p.mass, 20000.0f) * speed / 250.0f);
                playerPush += v * 0.5f;
            }
            if (people)
                for (auto& person : people->people()) {
                    if (glm::distance(person->position, p.position) > 40.0f)
                        continue;
                    if (reaches(person->position + glm::vec3(0.0f, 0.9f, 0.0f), 0.6f))
                        people->injure(*person, v * 0.6f, std::min(1.0f, std::min(p.mass, 20000.0f) * speed / 6000.0f));
                }
        }
        if ((!moving && s.t > 2.0f) || s.t > 30.0f)
            settle(s);
    }
}

void SpanSystem::settle(Span& s)
{
    auto& bi = m_physics.bodies();
    for (SpanPiece& p : s.pieces) {
        if (p.body.IsInvalid())
            continue;
        p.position = toGlm(bi.GetPosition(p.body));
        p.rotation = toGlm(bi.GetRotation(p.body));
    }
    dropBodies(s);
    // What's left lies where it fell: static, for cars and people to climb over.
    for (const SpanPiece& p : s.pieces) {
        JPH::Ref<JPH::Shape> shape = shapeFor(p);
        s.ruins.push_back(m_physics.addStatic(shape.GetPtr(), p.position, p.rotation));
    }
    s.state = Span::State::Down;
    ++s.version;
    publish(s);
    {
        char line[160];
        std::snprintf(line, sizeof line, "Spans: %s %d %d %d settled (%d pieces)", s.bridge ? "bridge" : "El", s.axis, s.line, s.i, int(s.pieces.size()));
        redline::log::info(line);
    }
}

void SpanSystem::dropBodies(Span& s)
{
    for (SpanPiece& p : s.pieces) {
        if (p.hinge) {
            m_physics.system().RemoveConstraint(p.hinge.GetPtr());
            p.hinge = nullptr;
        }
        if (!p.body.IsInvalid()) {
            const size_t k = p.body.GetIndex();
            if (k < m_isPiece.size())
                m_isPiece[k] = 0;
            m_physics.removeAndDestroy(p.body);
            p.body = JPH::BodyID();
        }
    }
}

bool SpanSystem::allowContact(const JPH::Body& a, const JPH::Body& b, const glm::vec3& point) const
{
    const auto piece = [&](const JPH::Body& x) {
        const size_t i = x.GetID().GetIndex();
        return i < m_isPiece.size() && m_isPiece[i];
    };
    const bool pa = piece(a), pb = piece(b);
    if (pa == pb)
        return true;
    if (!(pa ? b : a).IsStatic())
        return true;
    for (const Span& s : m_spans) {
        if (s.state != Span::State::Falling)
            continue;
        const glm::vec3 l = s.toLocal(point);
        const float h = s.length() * 0.5f + 1.5f;
        const float halfW = std::max(s.hi.x - s.lo.x, s.hi.y - s.lo.y) > s.length() ? 8.0f : 8.0f;
        if (std::abs(l.x) > h || std::abs(l.z) > halfW)
            continue;
        // Where a piece swings on its seat: the bearing and the steel still standing round it.
        for (const SpanPiece& p : s.pieces)
            if (p.hinge && glm::distance(p.hingeAt, point) < 2.6f)
                return false;
        // Until the city's collision catches up: the deck and the El that were here.
        if (s.stale) {
            if (s.deckDown && l.y > s.deck - kDeckBearing - 0.3f)
                return false;
            if (s.bentsDown && l.y > 1.0f && !s.deckDown)
                return false;
        }
    }
    return true;
}

void SpanSystem::clearRuin(uint64_t id)
{
    Span* s = find(id);
    if (!s || s->state != Span::State::Down)
        return;
    for (JPH::BodyID& b : s->ruins)
        m_physics.removeAndDestroy(b);
    s->ruins.clear();
    s->pieces.clear();
    s->state = Span::State::Cleared;
    ++s->version;
    publish(*s);
}

void SpanSystem::restore(uint64_t id)
{
    for (size_t k = 0; k < m_spans.size(); ++k) {
        Span& s = m_spans[k];
        if (s.id != id)
            continue;
        dropBodies(s);
        for (JPH::BodyID& b : s.ruins)
            m_physics.removeAndDestroy(b);
        s.ruins.clear();
        s.pieces.clear();
        s.deckDown = false;
        s.bentsDown = 0;
        s.state = Span::State::Standing;
        publish(s);
        m_spans.erase(m_spans.begin() + std::ptrdiff_t(k));
        return;
    }
}

void SpanSystem::save(std::ostream& out) const
{
    for (const Span& s : m_spans) {
        if (s.state == Span::State::Standing)
            continue;
        const bool down = s.state == Span::State::Falling || s.state == Span::State::Down;
        out << "span " << s.axis << ' ' << s.line << ' ' << s.i << ' ' << (down ? 2 : 3) << ' ' << int(s.deckDown) << ' ' << int(s.bentsDown)
            << ' ' << (down ? s.pieces.size() : 0);
        if (down)
            for (const SpanPiece& p : s.pieces)
                out << ' ' << int(p.kind) << ' ' << p.a0 << ' ' << p.a1 << ' ' << p.deck << ' ' << p.half.x << ' ' << p.half.y << ' ' << p.half.z
                    << ' ' << int(p.station) << ' ' << int(p.rail) << ' ' << p.brokeAt << ' ' << p.position.x << ' ' << p.position.y << ' '
                    << p.position.z << ' ' << p.rotation.w << ' ' << p.rotation.x << ' ' << p.rotation.y << ' ' << p.rotation.z << ' ' << p.mass;
        out << '\n';
    }
}

bool SpanSystem::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string what;
    in >> what;
    if (what != "span")
        return false;
    int axis = 0, ln = 0, i = 0, state = 0, deckDown = 0, bents = 0;
    size_t n = 0;
    if (!(in >> axis >> ln >> i >> state >> deckDown >> bents >> n))
        return true;
    Span& s = touch(axis & 1, ln, i);
    dropBodies(s);
    for (JPH::BodyID& b : s.ruins)
        m_physics.removeAndDestroy(b);
    s.ruins.clear();
    s.pieces.clear();
    s.deckDown = deckDown != 0 && s.bridge;
    s.deckDamage = s.deckDown ? 1.0f : 0.0f;
    s.bentsDown = uint8_t(bents & 0x0F);
    s.state = state == 3 ? Span::State::Cleared : Span::State::Down;
    for (size_t k = 0; k < n && k < 512; ++k) {
        SpanPiece p;
        int kind = 0, station = 0, rail = 0;
        if (!(in >> kind >> p.a0 >> p.a1 >> p.deck >> p.half.x >> p.half.y >> p.half.z >> station >> rail >> p.brokeAt >> p.position.x >>
              p.position.y >> p.position.z >> p.rotation.w >> p.rotation.x >> p.rotation.y >> p.rotation.z >> p.mass))
            break;
        p.kind = SpanPiece::Kind(std::clamp(kind, 0, int(SpanPiece::Kind::Chunk)));
        p.station = station != 0;
        p.rail = rail != 0;
        p.rotation = glm::normalize(p.rotation);
        s.pieces.push_back(p);
    }
    if (s.state == Span::State::Down)
        for (const SpanPiece& p : s.pieces) {
            JPH::Ref<JPH::Shape> shape = shapeFor(p);
            s.ruins.push_back(m_physics.addStatic(shape.GetPtr(), p.position, p.rotation));
        }
    ++s.version;
    publish(s);
    return true;
}

void SpanSystem::clear()
{
    for (Span& s : m_spans) {
        dropBodies(s);
        for (JPH::BodyID& b : s.ruins)
            m_physics.removeAndDestroy(b);
        s.ruins.clear();
        if (s.deckDown || s.bentsDown) {
            s.deckDown = false;
            s.bentsDown = 0;
            s.state = Span::State::Standing;
            publish(s);
        }
    }
    m_spans.clear();
    m_world->clearSpanStates();
}

// ---- Drawing ----------------------------------------------------------------------

redline::MeshData SpansView::pieceMesh(const SpanPiece& p)
{
    redline::MeshBuilder mb;
    using redline::Material;
    uint64_t seed = hashOf(uint64_t(p.kind) * 977u + 1u, int64_t(p.a0 * 100.0f), int64_t(p.a1 * 100.0f), int64_t(p.half.x * 1000.0f));
    const float h = (p.a1 - p.a0) * 0.5f;
    // Teeth: a torn end isn't square: slab lumps of different lengths and bent bars sticking out of it.
    auto tornEnd = [&](float x, float dir, float y0, float y1, float z0, float z1, const glm::vec3& colour, Material m, bool rebar) {
        for (float z = z0; z < z1 - 0.05f;) {
            const float w = std::min(range(seed, 0.6f, 1.8f), z1 - z);
            const float bite = range(seed, 0.0f, 0.9f);
            const float top = y1 - range(seed, 0.0f, (y1 - y0) * 0.5f);
            if (bite > 0.05f) {
                const float xa = x, xb = x - dir * bite;
                mb.box({std::min(xa, xb), y0, z}, {std::max(xa, xb), top, z + w}, colour * range(seed, 0.85f, 1.0f), m, false);
            }
            if (rebar)
                for (int r = 0; r < 2; ++r) {
                    const float zz = z + range(seed, 0.1f, w - 0.1f), yy = range(seed, y0 + 0.1f, y1 - 0.1f);
                    const float len = range(seed, 0.3f, 1.1f);
                    mb.box({std::min(x, x + dir * len), yy - 0.015f, zz - 0.015f}, {std::max(x, x + dir * len), yy + 0.015f, zz + 0.015f},
                           kTorn, Material::Metal, false);
                }
            z += w;
        }
    };
    switch (p.kind) {
    case SpanPiece::Kind::Deck: {
        const Surfaces& sf = surfaces();
        const float rw = 7.0f, d = p.deck;
        mb.texture = sf.asphalt;
        mb.quadXZ(-h, -rw, h, rw, d, glm::vec3(0.85f), Material::Asphalt);
        mb.texture = sf.concrete;
        mb.box({-h, d - 0.8f, -rw}, {h, d - 0.02f, rw}, glm::vec3(0.78f), Material::Concrete, false);
        for (float s : {-1.0f, 1.0f})
            mb.box({-h, d, s > 0 ? rw - 0.4f : -rw}, {h, d + 0.55f, s > 0 ? rw : -rw + 0.4f}, glm::vec3(0.8f), Material::Concrete, false);
        mb.texture = sf.metal;
        for (float c : {-4.5f, 0.0f, 4.5f})
            mb.box({-h, d - kDeckBearing, c - 0.25f}, {h, d - 0.8f, c + 0.25f}, kBridgePaint, Material::Plain, false);
        // Stiffeners on the girders every 3 m.
        for (float x = -h + 1.5f; x < h - 1.0f; x += 3.0f)
            for (float c : {-4.5f, 0.0f, 4.5f})
                mb.box({x - 0.05f, d - kDeckBearing, c - 0.32f}, {x + 0.05f, d - 0.8f, c + 0.32f}, kBridgePaint * 0.9f, Material::Plain, false);
        mb.texture = -1;
        // Lane paint, worn.
        for (float x = -h + 1.0f; x < h - 3.0f; x += 9.0f)
            mb.box({x, d + 0.005f, -0.08f}, {x + 3.0f, d + 0.02f, 0.08f}, glm::vec3(0.85f, 0.7f, 0.2f), Material::Plain, false);
        if (p.brokeAt != 0) {
            const float x = p.brokeAt > 0 ? h : -h, dir = p.brokeAt > 0 ? 1.0f : -1.0f;
            mb.texture = sf.concrete;
            tornEnd(x, -dir, d - 0.8f, d, -rw, rw, glm::vec3(0.72f), Material::Concrete, true);
            mb.texture = -1;
            // The girders' torn ends, bent down and rusty.
            for (float c : {-4.5f, 0.0f, 4.5f}) {
                const float len = range(seed, 0.4f, 1.4f);
                mb.box({std::min(x, x + dir * len), d - kDeckBearing - range(seed, 0.0f, 0.5f), c - 0.2f},
                       {std::max(x, x + dir * len), d - 1.3f, c + 0.2f}, kTorn, Material::Metal, false);
            }
        }
        break;
    }
    case SpanPiece::Kind::ElSpan: {
        const Surfaces& sf = surfaces();
        mb.texture = sf.metal;
        for (float c : {-3.9f, -1.9f, 1.9f, 3.9f}) {
            const bool edge = std::abs(c) > 3.0f;
            mb.box({-h, kElSeatY, c - (edge ? 0.12f : 0.2f)}, {h, kElSteelTop + (edge ? 0.5f : 0.0f), c + (edge ? 0.12f : 0.2f)}, kSteelPaint,
                   Material::Plain, false);
        }
        for (float x = -h + 2.0f; x < h - 1.0f; x += 4.0f)
            mb.box({x - 0.06f, 6.5f, -3.9f}, {x + 0.06f, 6.62f, 3.9f}, kSteelPaint, Material::Plain, false);
        // Ties and rails (some ties shaken loose and gone near the torn end).
        mb.texture = sf.wood;
        for (float x = -h + 0.3f; x < h - 0.2f; x += 0.65f) {
            const bool torn = (p.brokeAt == 1 && x > h - 2.5f) || (p.brokeAt == -1 && x < -h + 2.5f) || p.brokeAt == 2;
            if (torn && unit(seed) < 0.5f)
                continue;
            for (float t : {-1.9f, 1.9f})
                mb.box({x, kElSteelTop, t - 1.3f}, {x + 0.24f, kElSteelTop + 0.18f, t + 1.3f}, glm::vec3(0.5f, 0.42f, 0.36f), Material::Plain, false);
        }
        mb.texture = -1;
        for (float t : {-1.9f, 1.9f})
            for (float r : {-0.72f, 0.72f})
                mb.box({-h, kElSteelTop + 0.18f, t + r - 0.04f}, {h, kElSteelTop + 0.35f, t + r + 0.04f}, kRail, Material::Metal, false);
        if (p.station) {
            const float top = kElSteelTop + 0.6f;
            for (float s : {-1.0f, 1.0f}) {
                const float z0 = s > 0 ? 3.55f : -6.8f, z1 = s > 0 ? 6.8f : -3.55f;
                mb.texture = sf.concrete;
                mb.box({-h, kElSeatY, z0}, {h, top, z1}, glm::vec3(0.75f), Material::Concrete, false);
                mb.texture = -1;
                mb.box({-h, top + 0.01f, s > 0 ? 3.55f : -3.95f}, {h, top + 0.02f, s > 0 ? 3.95f : -3.55f}, glm::vec3(0.95f, 0.8f, 0.15f),
                       Material::Plain, false);
            }
        }
        if (p.brokeAt != 0)
            for (int e = 0; e < (p.brokeAt == 2 ? 2 : 1); ++e) {
                const float dir = p.brokeAt == 2 ? (e == 0 ? 1.0f : -1.0f) : float(p.brokeAt);
                const float x = dir * h;
                for (float c : {-3.9f, -1.9f, 1.9f, 3.9f}) {
                    const float len = range(seed, 0.3f, 1.0f);
                    mb.box({std::min(x, x + dir * len), kElSeatY - range(seed, 0.0f, 0.6f), c - 0.15f},
                           {std::max(x, x + dir * len), kElSteelTop - 0.1f, c + 0.15f}, kTorn, Material::Metal, false);
                }
            }
        break;
    }
    case SpanPiece::Kind::Column:
        mb.texture = surfaces().metal;
        mb.box(-p.half, p.half, kSteelPaint, redline::Material::Plain, false);
        // Its capital, and the footing's broken anchor plate at the foot.
        mb.box({-0.32f, p.half.y - 0.6f, -0.32f}, {0.32f, p.half.y, 0.32f}, kSteelPaint, redline::Material::Plain, false);
        mb.box({-0.38f, -p.half.y, -0.38f}, {0.38f, -p.half.y + 0.04f, 0.38f}, kTorn, redline::Material::Metal, false);
        mb.texture = -1;
        break;
    case SpanPiece::Kind::CrossGirder:
        mb.texture = surfaces().metal;
        mb.box(-p.half, p.half, kSteelPaint, redline::Material::Plain, false);
        mb.texture = -1;
        break;
    case SpanPiece::Kind::Chunk:
        if (p.rail) {
            mb.box(-p.half, p.half, kRail, redline::Material::Metal, false);
        } else if (p.half.z > 1.0f) {
            mb.texture = surfaces().wood; // a tie
            mb.box(-p.half, p.half, glm::vec3(0.5f, 0.42f, 0.36f), redline::Material::Plain, false);
            mb.texture = -1;
        } else {
            mb.texture = surfaces().concrete;
            mb.box(-p.half, p.half, glm::vec3(0.74f), redline::Material::Concrete, false);
            // Its top was road: a skin of asphalt.
            mb.texture = surfaces().asphalt;
            mb.quadXZ(-p.half.x, -p.half.z, p.half.x, p.half.z, p.half.y + 0.005f, glm::vec3(0.8f), redline::Material::Asphalt);
            mb.texture = -1;
        }
        break;
    }
    mb.texture = -1;
    return mb.data();
}

void SpansView::draw(const SpanSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    // Drop what's no longer there.
    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [&](const Cached& c) { return !system.span(c.id); }), m_cache.end());
    for (const Span& s : system.spans()) {
        if (s.pieces.empty()) {
            m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [&](const Cached& k) { return k.id == s.id; }), m_cache.end());
            continue;
        }
        const glm::vec2 c = s.centre();
        if (glm::distance(glm::vec2(viewPos.x, viewPos.z), c) > 1400.0f)
            continue;
        Cached* cached = nullptr;
        for (Cached& k : m_cache)
            if (k.id == s.id)
                cached = &k;
        if (!cached) {
            m_cache.push_back({s.id, 0, {}});
            cached = &m_cache.back();
        }
        if (cached->meshes.size() != s.pieces.size()) {
            // New pieces since last time (a second bent going): make meshes for the new ones only.
            for (size_t k = cached->meshes.size(); k < s.pieces.size(); ++k)
                cached->meshes.push_back(std::make_unique<redline::Mesh>(pieceMesh(s.pieces[k])));
            if (cached->meshes.size() > s.pieces.size())
                cached->meshes.resize(s.pieces.size());
        }
        cached->version = s.version;
        for (size_t k = 0; k < s.pieces.size(); ++k)
            out.push_back({cached->meshes[k].get(), glm::mat3_cast(s.pieces[k].rotation), s.pieces[k].position});
    }
}

void SpansView::clear() { m_cache.clear(); }

} // namespace sandbox::destruction
