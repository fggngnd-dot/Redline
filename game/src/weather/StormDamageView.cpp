#include "weather/StormDamageView.h"
#include "weather/Hail.h"

#include "Foliage.h"
#include "PowerLines.h"
#include "Random.h"
#include "trees/TreeField.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::weather {

using redline::Material;
using redline::MeshBuilder;

namespace {

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}


const glm::vec3 kWood{0.26f, 0.2f, 0.15f};
const glm::vec3 kArm{0.3f, 0.25f, 0.19f};
const glm::vec3 kGalv{0.48f, 0.49f, 0.5f};
const glm::vec3 kGlass{0.36f, 0.42f, 0.38f};
const glm::vec3 kWire{0.07f, 0.07f, 0.075f};
const glm::vec3 kSoil{0.2f, 0.15f, 0.1f};

// A thin wire along a polyline (crossed strips: seen from any side).
void wireAlong(MeshBuilder& mb, const std::vector<glm::vec3>& pts, float thick, const glm::vec3& color)
{
    for (size_t i = 1; i < pts.size(); ++i) {
        const glm::vec3 a = pts[i - 1], b = pts[i];
        const glm::vec3 d = b - a;
        if (glm::length(d) < 1e-4f)
            continue;
        glm::vec3 side = glm::cross(glm::normalize(d), glm::vec3(0, 1, 0));
        if (glm::length(side) < 1e-3f)
            side = {1, 0, 0};
        side = glm::normalize(side) * (thick * 0.5f);
        glm::vec3 up = glm::normalize(glm::cross(side, d)) * (thick * 0.5f);
        mb.quad(a - side, b - side, b + side, a + side, color, Material::Plain);
        mb.quad(a + side, b + side, b - side, a - side, color, Material::Plain);
        mb.quad(a - up, a + up, b + up, b - up, color, Material::Plain);
        mb.quad(a + up, a - up, b - up, b + up, color, Material::Plain);
    }
}

// A wire hanging from `from` down to the ground at `to`, then lying loose along it.
std::vector<glm::vec3> dropWire(const glm::vec3& from, const glm::vec3& to, glm::vec2 lie, uint32_t seed)
{
    std::vector<glm::vec3> pts;
    Random r(seed);
    // Hanging part: a curve, steep from the pole, flattening as it reaches the ground.
    const glm::vec3 ctrl(glm::mix(from.x, to.x, 0.75f), to.y + 0.2f, glm::mix(from.z, to.z, 0.75f));
    for (int i = 0; i <= 14; ++i) {
        const float t = float(i) / 14.0f;
        pts.push_back((1 - t) * (1 - t) * from + 2.0f * (1 - t) * t * ctrl + t * t * to);
    }
    // Loose on the ground: a few metres, kinked.
    glm::vec3 p = to;
    glm::vec2 heading = glm::length(lie) > 1e-3f ? glm::normalize(lie) : glm::vec2(1, 0);
    for (int i = 0; i < 6; ++i) {
        const float a = r.range(-0.7f, 0.7f);
        heading = {heading.x * std::cos(a) - heading.y * std::sin(a), heading.x * std::sin(a) + heading.y * std::cos(a)};
        p += glm::vec3(heading.x, 0.0f, heading.y) * r.range(0.5f, 1.1f);
        pts.push_back(p + glm::vec3(0, 0.03f, 0));
    }
    return pts;
}

} // namespace

glm::mat3 StormDamageView::tipOver(glm::vec2 dir, float angle)
{
    const glm::vec3 d(dir.x, 0.0f, dir.y);
    glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), d);
    if (glm::length(axis) < 1e-4f)
        return glm::mat3(1.0f);
    return glm::mat3_cast(glm::angleAxis(angle, glm::normalize(axis)));
}

redline::MeshData StormDamageView::poleMesh(bool transformer)
{
    // As PowerLines' pole() (without the lean), standing at the origin, the road along +X.
    MeshBuilder mb;
    const float h = kPoleHeight;
    const glm::vec3 across(0, 0, -1), along(1, 0, 0);
    mb.loft({{glm::vec3(0, -0.3f, 0), 0.165f, 0.165f, kWood * 0.8f},
             {glm::vec3(0, 0.35f, 0), 0.16f, 0.16f, kWood * 0.85f},
             {glm::vec3(0, 2.0f, 0), 0.155f, 0.155f, kWood},
             {glm::vec3(0, h, 0), 0.12f, 0.12f, kWood * 1.05f}},
            {1, 0, 0}, {0, 0, -1}, 10, Material::Plain, true, true);
    // The broken butt: pale splintered wood at the ground line.
    mb.cylinder(glm::vec3(0, -0.32f, 0), 0.158f, 0.03f, {0.62f, 0.52f, 0.38f}, Material::Plain, 10);
    const glm::vec3 arm(0, h - 0.75f, 0);
    mb.box(arm - across * 1.25f - along * 0.05f - glm::vec3(0, 0.05f, 0), arm + across * 1.25f + along * 0.05f + glm::vec3(0, 0.05f, 0),
           kArm, Material::Plain);
    for (float side : {-1.05f, 1.05f}) {
        const glm::vec3 base = arm + across * side + glm::vec3(0, 0.05f, 0);
        mb.cylinder(base, 0.012f, 0.06f, kGalv, Material::Metal, 6);
        mb.cylinder(base + glm::vec3(0, 0.05f, 0), 0.05f, 0.1f, kGlass, Material::Plain, 10);
    }
    mb.cylinder(glm::vec3(0, h, 0), 0.05f, 0.14f, kGlass, Material::Plain, 10);
    if (transformer) {
        const glm::vec3 c = -across * 0.42f + glm::vec3(0, h - 2.6f, 0);
        mb.cylinder(c, 0.3f, 1.05f, glm::vec3(0.42f, 0.44f, 0.43f), Material::Metal, 14);
        mb.cylinder(c + glm::vec3(0, 1.05f, 0), 0.31f, 0.05f, glm::vec3(0.36f), Material::Metal, 14);
    }
    for (redline::Vertex& v : mb.data().vertices)
        if (int(v.material + 0.5f) == int(Material::Metal))
            v.uv.x = 0.55f;
    return std::move(mb.data());
}

redline::MeshData StormDamageView::spanMesh(const DownedSpan& sp, const std::vector<Downed>& downed)
{
    MeshBuilder mb;
    // Each end: from the pole's attachments (or where a fallen pole's top lies) down to the break.
    const glm::vec2 lineDir = glm::normalize(glm::vec2(sp.b.x - sp.a.x, sp.b.z - sp.a.z));
    const glm::vec2 across(-lineDir.y, lineDir.x);
    int end = 0;
    for (const glm::vec3& base : {sp.a, sp.b}) {
        glm::vec3 att[4];
        poleAttachPoints(base, sp.along, att);
        for (const Downed& d : downed)
            if (d.kind == DownKind::Pole && glm::length(d.base - base) < 0.5f) {
                const glm::mat3 r = tipOver(d.dir, d.angle);
                for (glm::vec3& p : att)
                    p = d.base + r * (p - d.base);
            }
        for (int i = 0; i < 4; ++i) {
            const float spread = (float(i) - 1.5f) * 0.45f + (end == 0 ? -0.6f : 0.6f) * 0.0f;
            glm::vec3 to = sp.ground + glm::vec3(across.x, 0.0f, across.y) * spread +
                           glm::vec3(lineDir.x, 0.0f, lineDir.y) * (end == 0 ? -0.8f : 0.8f);
            to.y = sp.ground.y + 0.03f;
            const glm::vec2 lie = end == 0 ? -lineDir : lineDir;
            wireAlong(mb, dropWire(att[i], to, glm::vec2(-lie.x, -lie.y) + across * 0.3f, uint32_t(sp.id) + uint32_t(i * 31 + end * 7)),
                      i == 3 ? 0.045f : 0.03f, i == 3 ? kWire * 0.8f : kWire);
        }
        ++end;
    }
    return std::move(mb.data());
}

StormDamageView::StormDamageView()
{
    m_pole = std::make_unique<redline::Mesh>(poleMesh(false));
    m_poleDrum = std::make_unique<redline::Mesh>(poleMesh(true));
    {
        // A root plate torn out of the ground: a thick disc of soil and roots,
        // standing on its edge at the foot of an uprooted tree (made upright: it tips with the tree).
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0, -0.15f, 0), glm::vec3(1.0f, 0.38f, 1.0f), kSoil, Material::Plain, 12, 8);
        Random r(11);
        for (int i = 0; i < 9; ++i) {
            const float a = r.range(0.0f, 6.283f);
            const glm::vec3 d(std::cos(a), r.range(-0.6f, -0.1f), std::sin(a));
            mb.loft({{glm::vec3(0, -0.2f, 0), 0.06f, 0.06f, kWood}, {d * 1.25f, 0.015f, 0.015f, kWood * 0.8f}}, {1, 0, 0}, {0, 0, 1}, 5,
                    Material::Plain);
        }
        m_rootPlate = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A unit stump (radius 1, height 1), its broken top pale.
        MeshBuilder mb;
        mb.cylinder(glm::vec3(0, -0.1f, 0), 1.0f, 1.1f, {0.3f, 0.25f, 0.19f}, Material::Plain, 9);
        mb.cylinder(glm::vec3(0, 1.0f, 0), 0.92f, 0.03f, {0.62f, 0.52f, 0.38f}, Material::Plain, 9);
        m_stump = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A unit log (radius 1, length 1 up +Y from the foot): bark, a few branch stubs sawn
        // flush, and the fresh saw cut at the top end pale (the crew's chainsaw, city/StormCrews.cpp).
        MeshBuilder mb;
        mb.cylinder(glm::vec3(0.0f), 1.0f, 1.0f, {0.27f, 0.22f, 0.17f}, Material::Plain, 10);
        mb.cylinder(glm::vec3(0, 0.995f, 0), 0.9f, 0.012f, {0.74f, 0.62f, 0.44f}, Material::Plain, 10);
        for (float y : {0.3f, 0.55f, 0.8f})
            mb.cylinder(glm::vec3(0.75f, y, 0.0f), 0.32f, 0.08f, {0.68f, 0.56f, 0.4f}, Material::Plain, 6);
        m_log = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.box(glm::vec3(-0.5f), glm::vec3(0.5f), {6.0f, 7.0f, 10.0f}, Material::Emissive, false); // blue-white, very bright
        m_spark = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.quad({-0.5f, 0, -0.35f}, {0.5f, 0, -0.35f}, {0.5f, 0, 0.35f}, {-0.5f, 0, 0.35f}, {0.2f, 0.32f, 0.1f}, Material::Plain);
        mb.quad({-0.5f, 0, 0.35f}, {0.5f, 0, 0.35f}, {0.5f, 0, -0.35f}, {-0.5f, 0, -0.35f}, {0.2f, 0.32f, 0.1f}, Material::Plain);
        m_leaf = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(0.5f), {0.36f, 0.32f, 0.26f}, Material::Plain, 8, 6);
        m_dust = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // Soft see-through puffs (the renderer's smoke flag): the funnel's grey condensation and the
        // brown debris cloud of dirt, wood and insulation at its foot.
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(1.0f), {0.30f, 0.31f, 0.33f}, Material::Plain, 12, 8);
        m_funnelPuff = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(1.0f, 0.8f, 1.0f), {0.27f, 0.22f, 0.17f}, Material::Plain, 12, 8);
        m_debrisPuff = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // The lightning channel: a unit stick along +Y (scaled to each step of the bolt), glowing.
        MeshBuilder mb;
        mb.box(glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 1.0f, 0.5f), {0.78f, 0.84f, 1.0f}, Material::Emissive, true);
        m_boltSeg = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // a hailstone: clear-to-milky ice, a bit lumpy (a unit ball; scaled to its size)
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(0.5f, 0.46f, 0.5f), {0.86f, 0.89f, 0.92f}, Material::Plain, 6, 4);
        m_hailStone = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // flames (colour from the shader's fire flag) and grey-brown wood smoke
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(1.0f), {1.0f, 0.5f, 0.1f}, Material::Plain, 10, 8);
        m_firePuff = std::make_unique<redline::Mesh>(mb.data());
        MeshBuilder ms;
        ms.ellipsoid(glm::vec3(0.0f), glm::vec3(1.0f), {0.32f, 0.31f, 0.30f}, Material::Plain, 10, 8);
        m_smokePuff = std::make_unique<redline::Mesh>(ms.data());
    }
    {
        MeshBuilder mb; // the wall cloud: the storm's dark base
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(1.0f), {0.20f, 0.21f, 0.22f}, Material::Plain, 12, 8);
        m_wallPuff = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A board, a sheet of siding or a shingle: what's flying round in it.
        MeshBuilder mb;
        mb.box(glm::vec3(-0.6f, -0.02f, -0.1f), glm::vec3(0.6f, 0.02f, 0.1f), {0.33f, 0.26f, 0.18f}, Material::Plain, true);
        m_board = std::make_unique<redline::Mesh>(mb.data());
    }
}

StormDamageView::~StormDamageView() = default;

void StormDamageView::clear()
{
    m_streetTrees.clear();
    m_spans.clear();
    m_bits.clear();
    m_flashes.clear();
}

void StormDamageView::addEvents(const std::vector<StormEvent>& events)
{
    for (const StormEvent& e : events) {
        Random r(m_seed++ * 2654435761u + 17u);
        switch (e.kind) {
        case StormEvent::Kind::TransformerBlows: {
            // The can lets go: a blinding blue-green flash, a shower of burning oil and sparks.
            m_flashes.push_back({e.position, 0.0f, 0.35f, 3.0f});
            for (int i = 0; i < 90 && m_bits.size() < kMaxParticles; ++i) {
                Bit b;
                b.kind = 0;
                b.position = e.position;
                b.velocity = glm::vec3(r.range(-7.0f, 7.0f), r.range(-1.0f, 8.0f), r.range(-7.0f, 7.0f));
                b.life = r.range(0.5f, 1.8f);
                b.size = r.range(0.02f, 0.05f);
                m_bits.push_back(b);
            }
            break;
        }
        case StormEvent::Kind::Arc: {
            // A crack of blue-white light and a spray of sparks off the wire.
            m_flashes.push_back({e.position + glm::vec3(0, 0.3f, 0), 0.0f, 0.06f + 0.1f * r.unit(), e.strength});
            const int n = int(8 + 14 * e.strength);
            for (int i = 0; i < n && m_bits.size() < kMaxParticles; ++i) {
                Bit b;
                b.kind = 0;
                b.position = e.position + glm::vec3(0, 0.05f, 0);
                b.velocity = glm::vec3(r.range(-3.0f, 3.0f), r.range(1.0f, 5.0f), r.range(-3.0f, 3.0f));
                b.life = r.range(0.2f, 0.7f);
                b.size = r.range(0.015f, 0.035f);
                m_bits.push_back(b);
            }
            break;
        }
        case StormEvent::Kind::TreeCrack:
        case StormEvent::Kind::TreeLands: {
            // Leaves torn off and blown away; a puff of dirt where it lands.
            const int leaves = e.kind == StormEvent::Kind::TreeLands ? int(30 * e.strength) : int(10 * e.strength);
            for (int i = 0; i < leaves && m_bits.size() < kMaxParticles; ++i) {
                Bit b;
                b.kind = 1;
                b.position = e.position + glm::vec3(r.range(-2.5f, 2.5f), r.range(0.0f, 2.5f), r.range(-2.5f, 2.5f));
                b.velocity = glm::vec3(r.range(-1.5f, 1.5f), r.range(0.5f, 3.0f), r.range(-1.5f, 1.5f));
                b.life = r.range(2.0f, 5.0f);
                b.size = r.range(0.06f, 0.11f);
                b.spin = r.range(-8.0f, 8.0f);
                m_bits.push_back(b);
            }
            if (e.kind == StormEvent::Kind::TreeLands)
                for (int i = 0; i < 6 && m_bits.size() < kMaxParticles; ++i) {
                    Bit b;
                    b.kind = 2;
                    b.position = e.position + glm::vec3(r.range(-1.5f, 1.5f), 0.2f, r.range(-1.5f, 1.5f));
                    b.velocity = glm::vec3(r.range(-0.8f, 0.8f), r.range(0.4f, 1.2f), r.range(-0.8f, 0.8f));
                    b.life = r.range(1.0f, 2.2f);
                    b.size = r.range(0.6f, 1.2f);
                    m_bits.push_back(b);
                }
            break;
        }
        case StormEvent::Kind::PoleLands:
            for (int i = 0; i < 4 && m_bits.size() < kMaxParticles; ++i) {
                Bit b;
                b.kind = 2;
                b.position = e.position + glm::vec3(r.range(-1.0f, 1.0f), 0.2f, r.range(-1.0f, 1.0f));
                b.velocity = glm::vec3(r.range(-0.5f, 0.5f), r.range(0.3f, 0.9f), r.range(-0.5f, 0.5f));
                b.life = r.range(0.8f, 1.6f);
                b.size = r.range(0.4f, 0.8f);
                m_bits.push_back(b);
            }
            break;
        default: break;
        }
    }
}

void StormDamageView::update(float dt, const glm::vec3& wind)
{
    m_wind = wind;
    m_clock += dt;
    for (Bit& b : m_bits) {
        b.age += dt;
        switch (b.kind) {
        case 0: // sparks: ballistic, bouncing once off the ground
            b.velocity.y -= 9.81f * dt;
            break;
        case 1: // leaves: carried off by the wind, fluttering down
            b.velocity += (glm::vec3(wind.x, -0.9f, wind.z) - b.velocity) * std::min(dt * 1.8f, 1.0f);
            break;
        default: // dust: drifts with the wind and hangs
            b.velocity += (glm::vec3(wind.x * 0.5f, 0.2f, wind.z * 0.5f) - b.velocity) * std::min(dt * 1.2f, 1.0f);
            b.size += dt * 0.6f;
            break;
        }
        b.position += b.velocity * dt;
    }
    m_bits.erase(std::remove_if(m_bits.begin(), m_bits.end(), [](const Bit& b) { return b.age >= b.life; }), m_bits.end());
    for (Flash& f : m_flashes)
        f.age += dt;
    m_flashes.erase(std::remove_if(m_flashes.begin(), m_flashes.end(), [](const Flash& f) { return f.age >= f.life; }), m_flashes.end());
}

const redline::Mesh* StormDamageView::streetTree(const Downed& d)
{
    auto it = m_streetTrees.find(d.key);
    if (it != m_streetTrees.end())
        return it->second.get();
    MeshBuilder mb;
    broadleafTree(mb, glm::vec3(0.0f), d.seed, d.size, false, false);
    auto mesh = std::make_unique<redline::Mesh>(mb.data());
    const redline::Mesh* m = mesh.get();
    m_streetTrees[d.key] = std::move(mesh);
    return m;
}

void StormDamageView::drawTornadoes(const TornadoSystem& tornadoes, const glm::vec3& viewPos, float cloudBase,
                                    std::vector<redline::MeshInstance>& out) const
{
    m_tornadoPuffs = 0;
    constexpr float kSmoke = 32.0f + 256.0f;
    const float H = std::clamp(cloudBase, 300.0f, 1500.0f);
    for (const Tornado& t : tornadoes.tornadoes()) {
        const float dist = glm::length(glm::vec2(viewPos.x, viewPos.z) - t.pos);
        if (dist > 9000.0f)
            continue;
        const float s = t.strength();
        const float f = t.funnel();
        const float rope = std::clamp((t.age / std::max(t.life, 1.0f) - 0.78f) / 0.22f, 0.0f, 1.0f);
        const glm::vec2 motion = glm::length(t.vel) > 0.1f ? glm::normalize(t.vel) : glm::vec2(1.0f, 0.0f);
        const float ground = t.ground; // the funnel's foot
        // Wedges are wide and dark, ropes thin and pale; a young funnel is only part way down.
        const float rBase = std::max(t.coreRadius * (0.7f - 0.5f * rope), 4.0f);
        const float rTop = std::max(rBase * 2.5f, 90.0f + 60.0f * float(t.ef)) * (1.0f - 0.6f * rope);
        const float lowest = H * (1.0f - f);
        static const bool logIt = std::getenv("REDLINE_TORNADO_LOG") != nullptr;
        if (logIt)
            std::fprintf(stderr, "[tornado] at %.0f %.0f ground %.1f dist %.0f strength %.2f funnel %.2f rBase %.0f rTop %.0f H %.0f\n",
                         t.pos.x, t.pos.y, ground, dist, s, f, rBase, rTop, H);
        const int levels = dist < 2500.0f ? 46 : 24;
        for (int i = 0; i < levels; ++i) {
            const float u = (float(i) + 0.5f) / float(levels); // 0 ground .. 1 cloud base
            const float h = u * H;
            if (h < lowest)
                continue;
            // The axis: trailing behind aloft, more as it ropes out, snaking.
            const float trail = t.lean * h * (0.35f + 0.65f * u);
            const glm::vec2 snake(std::sin(h * 0.011f + m_clock * 0.35f + float(t.seed & 63u)) * (8.0f + 60.0f * rope) * u,
                                  std::cos(h * 0.008f + m_clock * 0.27f) * (6.0f + 40.0f * rope) * u);
            const glm::vec2 axis = t.pos - motion * trail + snake;
            const float r = rBase + (rTop - rBase) * std::pow(u, 1.8f);
            const int around = r > 30.0f ? 4 : 3;
            for (int k = 0; k < around; ++k) {
                const float a = float(k) * 6.2832f / float(around) + m_clock * (1.2f + 2.0f / std::max(r / 20.0f, 0.5f)) + h * 0.02f;
                const glm::vec3 at(axis.x + std::cos(a) * r * 0.45f, ground + h, axis.y + std::sin(a) * r * 0.45f);
                const float size = r * 0.85f;
                const float op = std::clamp(0.85f * (0.5f + 0.5f * s) * smooth(lowest, lowest + 40.0f, h) * (1.0f - 0.35f * rope), 0.0f, 0.9f);
                out.push_back({m_funnelPuff.get(), glm::mat3(size, 0, 0, 0, size * 1.1f, 0, 0, 0, size), at, glm::vec4(op, 0, 0, kSmoke)});
                ++m_tornadoPuffs;
            }
        }
        // The wall cloud: the storm's base lowered round the updraft, a dark flat skirt the funnel
        // hangs from, turning slowly (you can see it rotate from a few miles off).
        {
            const int puffs = dist < 3000.0f ? 26 : 14;
            const float spinRate = 0.05f + 0.03f * float(t.ef); // rad/s
            for (int k = 0; k < puffs; ++k) {
                const float k01 = float(k) / float(puffs);
                const float r = (160.0f + 70.0f * float(t.ef)) * (0.3f + 0.9f * std::fmod(k01 * 7.13f, 1.0f));
                const float a = k01 * 6.2832f * 2.0f + m_clock * spinRate;
                const float drop = (90.0f + 25.0f * float(t.ef)) * (1.0f - 0.5f * r / (230.0f + 70.0f * float(t.ef))) * (1.0f - rope);
                const glm::vec2 c = t.pos - motion * (t.lean * H * 0.6f) + glm::vec2(std::cos(a), std::sin(a)) * r;
                const float size = 120.0f + 60.0f * std::fmod(k01 * 3.3f, 1.0f);
                out.push_back({m_wallPuff.get(), glm::mat3(size * 1.6f, 0, 0, 0, size * 0.45f, 0, 0, 0, size * 1.6f),
                               glm::vec3(c.x, ground + H - drop, c.y), glm::vec4(0.75f, 0, 0, kSmoke)});
                ++m_tornadoPuffs;
            }
        }
        // The debris cloud: dirt and everything else torn up, whirling round the foot.
        if (s > 0.15f && f > 0.3f) {
            const int puffs = dist < 2500.0f ? 28 : 14;
            const float R = std::max(t.coreRadius * 1.6f, 12.0f) * (0.6f + 0.4f * s);
            for (int k = 0; k < puffs; ++k) {
                const float k01 = float(k) / float(puffs);
                const float r = R * (0.35f + 0.65f * std::fmod(k01 * 7.31f, 1.0f));
                const float spin = t.spinAt(r) * s / std::max(r, 1.0f) * 0.6f; // rad/s
                const float a = k01 * 6.2832f * 3.0f + m_clock * spin;
                const float h = 6.0f + R * 1.4f * std::fmod(k01 * 3.77f, 1.0f);
                const glm::vec3 at(t.pos.x + std::cos(a) * r, ground + h, t.pos.y + std::sin(a) * r);
                const float size = R * (0.35f + 0.25f * std::fmod(k01 * 5.13f, 1.0f));
                out.push_back({m_debrisPuff.get(), glm::mat3(size), at, glm::vec4(0.55f * s, 0, 0, kSmoke)});
                ++m_tornadoPuffs;
            }
            // Boards and shingles orbiting in it (close up only).
            if (dist < 1200.0f)
                for (int k = 0; k < 60; ++k) {
                    const float k01 = float(k) / 60.0f;
                    const float r = R * (0.5f + 1.3f * std::fmod(k01 * 9.7f, 1.0f));
                    const float spin = t.spinAt(r) * s / std::max(r, 1.0f);
                    const float a = k01 * 6.2832f * 5.0f + m_clock * spin;
                    const float h = 2.0f + R * 3.0f * std::fmod(k01 * 4.31f + m_clock * 0.05f, 1.0f);
                    const glm::vec3 at(t.pos.x + std::cos(a) * r, ground + h, t.pos.y + std::sin(a) * r);
                    const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(m_clock * (3.0f + 5.0f * k01) + float(k), glm::normalize(glm::vec3(std::sin(float(k)), 0.7f, std::cos(float(k) * 1.3f)))));
                    const float size = 0.6f + 1.2f * std::fmod(k01 * 2.9f, 1.0f);
                    out.push_back({m_board.get(), rot * glm::mat3(size), at, glm::vec4(0.0f)});
                }
        }
    }
}

namespace {
// A fallen tree as the crew limbs it (Downed::worked 0..0.5): the crown cut back toward the trunk
// and the top shortened, in the tree's own frame (up +Y) before it's tipped over.
glm::mat3 trimmed(const Downed& d)
{
    const float k = std::clamp(d.worked / 0.5f, 0.0f, 1.0f);
    const float side = 1.0f - 0.5f * k, up = 1.0f - 0.35f * k;
    return glm::mat3(side, 0, 0, 0, up, 0, 0, 0, side);
}
} // namespace

void StormDamageView::draw(const StormDamage& damage, const trees::TreeLibrary& library, const glm::vec3& viewPos,
                           std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights)
{
    const glm::vec2 v(viewPos.x, viewPos.z);
    const glm::vec4 still(0.0f, 0.0f, 0.0f, 1024.0f); // leaves: their own (no) wind: they don't sway as if standing
    std::unordered_map<uint64_t, bool> keep;
    for (const Downed& d : damage.downed()) {
        if (glm::length(glm::vec2(d.base.x, d.base.z) - v) > kDrawDistance)
            continue;
        const glm::mat3 tip = tipOver(d.dir, d.angle);
        switch (d.kind) {
        case DownKind::Pole: {
            // The pole model faces its road along +X: turn it to this one's, then tip it.
            const glm::mat3 face = std::abs(d.along.x) > 0.5f ? glm::mat3(1.0f)
                                                               : glm::mat3(glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0));
            out.push_back({d.transformer ? m_poleDrum.get() : m_pole.get(), tip * face, d.base, glm::vec4(0.0f)});
            break;
        }
        case DownKind::StreetTree: {
            keep[d.key] = true;
            if (d.worked >= 0.5f)
                break; // limbed: only the trunk's left (below)
            out.push_back({streetTree(d), tip * trimmed(d), d.foot(), still});
            break;
        }
        case DownKind::WildTree: {
            if (d.worked >= 0.5f)
                break;
            const redline::Mesh* m = library.mesh(d.species, d.variant, glm::length(glm::vec2(d.base.x, d.base.z) - v) > trees::kLod1From ? 1 : 0);
            if (!m)
                break;
            trees::TreeSpot spot;
            spot.scale = d.scale;
            spot.yaw = d.yaw;
            out.push_back({m, tip * trimmed(d) * trees::spotRotation(spot), d.foot(), still});
            break;
        }
        }
        if (d.kind != DownKind::Pole && d.worked >= 0.5f) {
            // Limbed: the bare trunk, getting shorter as the crew bucks it into rounds from the top.
            const float k = std::clamp((d.worked - 0.5f) / 0.5f, 0.0f, 1.0f);
            const float len = std::max(d.height - d.pivot, 1.0f) * 0.58f * (1.0f - k);
            const float r = std::max(d.radius, 0.1f);
            if (len > 0.3f)
                out.push_back({m_log.get(), tip * glm::mat3(r, 0, 0, 0, len, 0, 0, 0, r), d.foot(), glm::vec4(0.0f)});
        }
        if (d.kind != DownKind::Pole) {
            if (d.uprooted) {
                // The root plate comes up with it, on edge.
                const float r = std::clamp(d.radius * 6.0f, 0.9f, 2.4f);
                out.push_back({m_rootPlate.get(), tip * glm::mat3(r, 0, 0, 0, r * 0.8f, 0, 0, 0, r), d.base, glm::vec4(0.0f)});
            } else if (d.kind == DownKind::WildTree && d.pivot > 0.0f) {
                // The stump it snapped off (street trees: the chunk draws it).
                const float r = d.radius * 1.05f;
                out.push_back({m_stump.get(), glm::mat3(r, 0, 0, 0, d.pivot, 0, 0, 0, r), d.base, glm::vec4(0.0f)});
            }
        }
    }
    // Street trees no longer down: let their meshes go.
    for (auto it = m_streetTrees.begin(); it != m_streetTrees.end();)
        it = keep.count(it->first) ? std::next(it) : m_streetTrees.erase(it);
    // Stumps of cleared wild trees.
    for (const StormDamage::Stump& s : damage.stumps()) {
        if (s.kind != DownKind::WildTree || s.height <= 0.0f || glm::length(glm::vec2(s.base.x, s.base.z) - v) > 250.0f)
            continue;
        const float r = s.radius * 1.05f;
        out.push_back({m_stump.get(), glm::mat3(r, 0, 0, 0, s.height, 0, 0, 0, r), s.base, glm::vec4(0.0f)});
    }
    // Wires down: one mesh per span, rebuilt when a pole at its end falls further.
    std::unordered_map<uint64_t, bool> spansKept;
    for (const DownedSpan& sp : damage.spans()) {
        spansKept[sp.id] = true;
        if (glm::length(glm::vec2(sp.ground.x, sp.ground.z) - v) > kDrawDistance)
            continue;
        SpanMesh& m = m_spans[sp.id];
        size_t moving = 0;
        for (const Downed& d : damage.downed())
            if (d.kind == DownKind::Pole && (glm::length(d.base - sp.a) < 0.5f || glm::length(d.base - sp.b) < 0.5f))
                moving += d.landed ? 1000 + size_t(d.angle * 20.0f) : size_t(d.angle * 20.0f) + 1; // (a pole stood back up moves again)
        if (!m.mesh || m.downedCount != moving) {
            m.mesh = std::make_unique<redline::Mesh>(spanMesh(sp, damage.downed()));
            m.downedCount = moving;
        }
        out.push_back({m.mesh.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(0.0f)});
    }
    for (auto it = m_spans.begin(); it != m_spans.end();)
        it = spansKept.count(it->first) ? std::next(it) : m_spans.erase(it);

    // Sparks, leaves, dust.
    for (const Bit& b : m_bits) {
        const float t = b.age / b.life;
        if (b.kind == 0) {
            const float s = b.size * (1.0f - t);
            out.push_back({m_spark.get(), glm::mat3(s), b.position, glm::vec4(0.0f)});
        } else if (b.kind == 1) {
            const glm::mat3 r = glm::mat3_cast(glm::angleAxis(b.spin * b.age, glm::normalize(glm::vec3(0.3f, 1.0f, 0.5f))));
            out.push_back({m_leaf.get(), r * glm::mat3(b.size), b.position, glm::vec4(0.0f)});
        } else {
            const float s = b.size;
            // Dust: see-through, soft (flags 32 + 256, x = opacity).
            out.push_back({m_dust.get(), glm::mat3(s), b.position, glm::vec4(0.35f * (1.0f - t), 0.0f, 0.0f, 32.0f + 256.0f)});
        }
    }
    if (lights)
        for (const Flash& f : m_flashes) {
            redline::LocalLight l;
            l.position = f.position;
            l.radius = 22.0f;
            l.color = glm::vec3(0.55f, 0.7f, 1.0f) * (60.0f * f.strength * (1.0f - f.age / f.life));
            lights->push_back(l);
        }
}

} // namespace sandbox::weather

namespace sandbox::weather {

void StormDamageView::drawLightning(const StormDamage& damage, const glm::vec3& viewPos, float frameDt,
                                    std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights) const
{
    // Forget the shapes of bolts that are gone.
    for (auto it = m_boltPaths.begin(); it != m_boltPaths.end();) {
        bool live = false;
        for (const Strike& s : damage.strikes())
            live = live || s.id == it->first;
        it = live ? std::next(it) : m_boltPaths.erase(it);
    }
    m_boltSegments = 0;
    const float now = damage.time();
    for (const Strike& s : damage.strikes()) {
        const float t = now - s.time;
        const float dist = glm::length(s.ground - viewPos);
        // The channel: only while a stroke lights it (a few frames each), as wide as
        // its glow (a couple of metres close by) but never thinner than about a pixel.
        const float bright = boltBrightness(s, t, frameDt);
        if (bright > 0.2f && dist < 30000.0f) {
            auto it = m_boltPaths.find(s.id);
            if (it == m_boltPaths.end())
                it = m_boltPaths.emplace(s.id, boltPath(s.cloud, s.at, s.seed)).first;
            const BoltPath& path = it->second;
            const float wMain = std::max(0.5f, dist * 0.0022f) * (0.7f + 0.3f * bright);
            const auto segment = [&](const glm::vec3& a, const glm::vec3& b, float width, bool halo = true) {
                const glm::vec3 d = b - a;
                const float len = glm::length(d);
                if (len < 1e-3f)
                    return;
                const glm::vec3 y = d;
                glm::vec3 x = glm::cross(d / len, glm::normalize(viewPos - a));
                if (glm::length(x) < 1e-3f)
                    x = glm::vec3(1.0f, 0.0f, 0.0f);
                x = glm::normalize(x) * width;
                const glm::vec3 z = glm::normalize(glm::cross(x, y)) * width;
                out.push_back({m_boltSeg.get(), glm::mat3(x, y, z), a, glm::vec4(0.0f, 0.0f, 0.0f, 16.0f)});
                ++m_boltSegments;
                // The glow round the channel (lit air and the rain round it): soft, wide, see-through.
                if (halo)
                    out.push_back({m_boltSeg.get(), glm::mat3(x * 5.0f, y, z * 5.0f), a,
                                   glm::vec4(0.22f * bright, 1.0f, 2.5f, 32.0f + 512.0f)});
            };
            const int mainEnd = path.branchStart.empty() ? int(path.points.size()) : path.branchStart.front();
            for (int i = 0; i + 1 < mainEnd; ++i)
                segment(path.points[size_t(i)], path.points[size_t(i + 1)], wMain);
            // Branches carry far less current: thinner, and only in the first, brightest stroke.
            if (t - s.strokeAt[0] < 0.12f)
                for (size_t b = 0; b < path.branchStart.size(); ++b) {
                    const int start = path.branchStart[b];
                    const int end = b + 1 < path.branchStart.size() ? path.branchStart[b + 1] : int(path.points.size());
                    glm::vec3 prev = path.points[size_t(path.branchParent[b])];
                    for (int i = start; i < end; ++i) {
                        const float fade = 1.0f - float(i - start) / float(std::max(end - start, 1));
                        segment(prev, path.points[size_t(i)], wMain * (0.25f + 0.35f * fade), false);
                        prev = path.points[size_t(i)];
                    }
                }
            if (lights && dist < 3000.0f) {
                // The ground lit blue-white for an instant all round where it came down.
                redline::LocalLight l;
                l.position = s.at + glm::vec3(0.0f, 4.0f, 0.0f);
                l.radius = 140.0f;
                l.color = glm::vec3(0.72f, 0.8f, 1.0f) * (900.0f * bright * std::clamp(s.peakKA / 31.0f, 0.5f, 2.0f));
                lights->push_back(l);
            }
        }
        // A struck tree or crossarm burning: flames in the crown, a smoke column leaning with the wind.
        if (s.fire && s.burnFor > 0.0f && (s.kind == StrikeKind::Tree || s.kind == StrikeKind::Pole) && dist < 2500.0f) {
            const float grow = smooth(0.0f, 12.0f, t) * (1.0f - smooth(s.burnFor - 25.0f, s.burnFor, t));
            if (grow > 0.01f) {
                Random r(s.seed);
                const float size = (s.kind == StrikeKind::Tree ? 2.2f : 0.9f) * (0.4f + 0.6f * grow);
                const glm::vec3 crown = s.at - glm::vec3(0.0f, s.kind == StrikeKind::Tree ? 3.0f : 0.8f, 0.0f);
                for (int i = 0; i < 9; ++i) {
                    const float ph = std::fmod(t * (0.9f + 0.2f * r.unit()) + r.unit(), 1.0f); // each tongue rises and dies
                    const glm::vec3 at = crown + glm::vec3(r.range(-1.0f, 1.0f) * size, ph * size * 1.6f, r.range(-1.0f, 1.0f) * size);
                    const float sz = size * (0.7f - 0.4f * ph);
                    out.push_back({m_firePuff.get(), glm::mat3(sz, 0, 0, 0, sz * 1.5f, 0, 0, 0, sz), at,
                                   glm::vec4(0.8f * (1.0f - ph) * grow, 0.75f - 0.4f * ph, 1.2f, 32.0f + 512.0f)});
                }
                for (int i = 0; i < 8; ++i) {
                    const float ph = std::fmod(t * 0.12f + float(i) / 8.0f, 1.0f);
                    const glm::vec3 at = crown + glm::vec3(ph * 14.0f, 2.0f + ph * 26.0f, ph * 4.0f);
                    const float sz = (1.5f + 6.0f * ph) * (0.5f + 0.5f * grow);
                    out.push_back({m_smokePuff.get(), glm::mat3(sz), at, glm::vec4(0.5f * (1.0f - ph) * grow, 0, 0, 32.0f + 256.0f)});
                }
                if (lights && dist < 600.0f) {
                    redline::LocalLight l;
                    l.position = crown + glm::vec3(0.0f, size, 0.0f);
                    l.radius = 18.0f + 10.0f * grow;
                    l.color = glm::vec3(1.0f, 0.5f, 0.18f) * (40.0f * grow * (0.85f + 0.15f * std::sin(t * 23.0f)));
                    lights->push_back(l);
                }
            }
        }
    }
}

} // namespace sandbox::weather

namespace sandbox::weather {

void StormDamageView::drawHail(float hail, float air, const glm::vec3& viewPos, float dt,
                               const std::function<float(glm::vec2)>& ground, std::vector<redline::MeshInstance>& out)
{
    m_hailClock += dt;
    // Lying hail: builds toward a white carpet in a few minutes of big hail, melts in some
    // minutes after (faster the warmer it is: summer hail is gone in ten).
    if (hail > 3.0f)
        m_hailCover = std::min(1.0f, m_hailCover + dt * hailFallPerM2s(hail) * 0.02f * (hail / 20.0f));
    m_hailCover = std::max(0.0f, m_hailCover - dt * std::max(air, 1.0f) / 9000.0f);
    if (hail > 3.0f)
        m_hailMaxD = std::max(m_hailMaxD * (1.0f - dt * 0.01f), hail);
    if (m_hailCover <= 0.0f)
        m_hailMaxD = 0.0f;
    // The ground under the stones: sampled on a 4 m grid round the camera (the terrain query is
    // too slow to ask per stone), rebuilt when the camera moves to another cell.
    constexpr float kG = 4.0f;
    constexpr int kN = 16; // 64 m square
    const glm::ivec2 gc(int(std::floor(viewPos.x / kG)), int(std::floor(viewPos.z / kG)));
    if (ground && (m_groundGrid.empty() || gc != m_groundCell)) {
        m_groundCell = gc;
        m_groundGrid.resize(size_t((kN + 1) * (kN + 1)));
        for (int k = 0; k <= kN; ++k)
            for (int i = 0; i <= kN; ++i)
                m_groundGrid[size_t(k * (kN + 1) + i)] = ground(glm::vec2(float(gc.x - kN / 2 + i) * kG, float(gc.y - kN / 2 + k) * kG));
    }
    const auto groundAt = [&](glm::vec2 p) {
        if (m_groundGrid.empty())
            return viewPos.y - 1.7f;
        const float fx = std::clamp(p.x / kG - float(gc.x - kN / 2), 0.0f, float(kN) - 0.001f);
        const float fz = std::clamp(p.y / kG - float(gc.y - kN / 2), 0.0f, float(kN) - 0.001f);
        const int i = int(fx), k = int(fz);
        const float tx = fx - float(i), tz = fz - float(k);
        const auto at = [&](int a, int b) { return m_groundGrid[size_t(b * (kN + 1) + a)]; };
        // Nearest of the four for kerbs (a step, not a slope), else bilinear.
        const float h00 = at(i, k), h10 = at(i + 1, k), h01 = at(i, k + 1), h11 = at(i + 1, k + 1);
        const float lo = std::min(std::min(h00, h10), std::min(h01, h11)), hi = std::max(std::max(h00, h10), std::max(h01, h11));
        if (hi - lo > 0.12f)
            return tx < 0.5f ? (tz < 0.5f ? h00 : h01) : (tz < 0.5f ? h10 : h11);
        return glm::mix(glm::mix(h00, h10, tx), glm::mix(h01, h11, tx), tz);
    };
    const auto hash = [](uint32_t x) {
        x ^= x >> 16;
        x *= 0x7feb352dU;
        x ^= x >> 15;
        x *= 0x846ca68bU;
        x ^= x >> 16;
        return float(x >> 8) * (1.0f / 16777216.0f);
    };
    // Falling: stones on a grid of 0.5 m cells round the camera, each cell's stone on its own
    // clock, falling from 25 m at its terminal speed and bouncing once off the ground.
    if (hail > 3.0f) {
        const float cell = 0.9f;
        const int half = 22; // 40 m square
        const float rate = hailFallPerM2s(hail) * cell * cell; // stones a second per cell
        const float drop = 25.0f;
        const int cx = int(std::floor(viewPos.x / cell)), cz = int(std::floor(viewPos.z / cell));
        int drawn = 0;
        for (int dz = -half; dz <= half && drawn < 900; ++dz)
            for (int dx = -half; dx <= half && drawn < 900; ++dx) {
                const uint32_t key = uint32_t(cx + dx) * 73856093u ^ uint32_t(cz + dz) * 19349663u; // unsigned: signed overflow is UB
                if (hash(key) > std::min(rate * 3.0f, 1.0f))
                    continue; // not every cell has a stone in the air at once
                const float d = hailStoneSize(hail, hash(key ^ 0x51u));
                const float v = hailFallSpeed(d);
                const float period = drop / v + 0.6f;
                const float ph = std::fmod(m_hailClock + hash(key ^ 0x77u) * period, period);
                const glm::vec2 xz((float(cx + dx) + hash(key ^ 0x13u)) * cell, (float(cz + dz) + hash(key ^ 0x29u)) * cell);
                const float g = groundAt(xz);
                float y = g + drop - ph * v;
                if (y < g) {
                    // The bounce: up a little, off to the side, down again.
                    const float tb = (g - y) / v; // seconds since it hit
                    const float up = 0.18f * v * 0.25f;
                    y = g + std::max(0.0f, up * tb - 4.9f * tb * tb) + d * 0.0005f;
                }
                const float s = d * 0.001f;
                out.push_back({m_hailStone.get(), glm::mat3(s), glm::vec3(xz.x, y, xz.y), glm::vec4(0.0f)});
                ++drawn;
            }
    }
    // Lying: scattered stones near the camera, as many as the cover says.
    if (m_hailCover > 0.01f && m_hailMaxD > 0.0f) {
        const float cell = 0.35f;
        const int half = 40; // 28 m square
        const int cx = int(std::floor(viewPos.x / cell)), cz = int(std::floor(viewPos.z / cell));
        int drawn = 0;
        for (int dz = -half; dz <= half && drawn < 2500; ++dz)
            for (int dx = -half; dx <= half && drawn < 2500; ++dx) {
                const uint32_t key = uint32_t(cx + dx) * 83492791u ^ uint32_t(cz + dz) * 2654435761u;
                if (hash(key) > m_hailCover)
                    continue;
                const glm::vec2 xz((float(cx + dx) + hash(key ^ 0x3u)) * cell, (float(cz + dz) + hash(key ^ 0x5u)) * cell);
                if (glm::length(xz - glm::vec2(viewPos.x, viewPos.z)) > 28.0f)
                    continue;
                // Melting rounds them down.
                const float s = hailStoneSize(m_hailMaxD, hash(key ^ 0x9u)) * 0.001f * (0.5f + 0.5f * std::min(m_hailCover * 3.0f, 1.0f));
                const float g = groundAt(xz);
                out.push_back({m_hailStone.get(), glm::mat3(s, 0, 0, 0, s * 0.8f, 0, 0, 0, s), glm::vec3(xz.x, g + s * 0.3f, xz.y), glm::vec4(0.0f)});
                ++drawn;
            }
    }
}

} // namespace sandbox::weather
