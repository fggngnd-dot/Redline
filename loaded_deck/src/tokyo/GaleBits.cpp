// What the gale carries: how each thing is made, and how it flies, lands and lies.
#include "Brolly.h"
#include "Gale.h"
#include "StreetProps.h"

#include <algorithm>

namespace deck::tokyo {
using redline::Material;

namespace {
constexpr float kNear = 45.0f; // round the player
constexpr glm::vec3 kUp{0, 1, 0};

struct Make { glm::vec3 size; float mass, holds, life; }; // holds: the wind that lifts one lying wet on the ground
Make makeOf(Gale::Bit k)
{
    switch (k) {
    case Gale::Bit::News: return {{0.54f, 0.40f, 0.004f}, 0.045f, 9.0f, 1e9f};
    case Gale::Bit::Crushed: return {{0.28f, 0.36f, 0.05f}, 0.06f, 8.0f, 1e9f};
    case Gale::Bit::Bill: return {{0.13f, 0.19f, 0.001f}, 0.003f, 8.5f, 1e9f};
    case Gale::Bit::Leaf: return {{0.09f, 0.11f, 0.001f}, 0.0014f, 7.0f, 1e9f};
    case Gale::Bit::Brolly: return {{0.95f, 0.95f, 0.45f}, 0.45f, 8.0f, 1e9f};
    case Gale::Bit::Tile: return {{0.30f, 0.30f, 0.018f}, 2.8f, 60.0f, 1e9f};
    case Gale::Bit::TilePiece: return {{0.12f, 0.10f, 0.016f}, 0.35f, 60.0f, 150.0f};
    case Gale::Bit::Tin: return {{0.76f, 1.82f, 0.02f}, 6.5f, 15.0f, 1e9f};
    case Gale::Bit::Glass: return {{0.012f, 0.07f, 0.012f}, 0.004f, 60.0f, 150.0f};
    default: return {{0.004f, 0.03f, 0.004f}, 0.0004f, 60.0f, 0.9f};
    }
}
glm::quat flat(float yaw) { return glm::angleAxis(yaw, kUp) * glm::angleAxis(-kPi * 0.5f, glm::vec3(1, 0, 0)); }
const glm::mat3 kLay{1, 0, 0, 0, 0, 1, 0, -1, 0}; // +y to +z
Skin skin(glm::vec3 c) { return {c, Material::Plain, -1}; }
} // namespace

void Gale::upload()
{
    auto add = [&](Bit k, const redline::MeshData& d) { m_mesh[size_t(k)].push_back(std::make_unique<redline::Mesh>(d)); };
    add(Bit::News, props::news(0));
    add(Bit::Crushed, props::news(1));
    for (glm::vec3 c : {glm::vec3(0.72f, 0.66f, 0.50f), glm::vec3(0.62f, 0.16f, 0.12f), glm::vec3(0.30f, 0.45f, 0.52f)}) { // handbills
        Geo g;
        for (int i = 0; i < 4; ++i) {
            auto at = [&](int k, float y) { const float u = float(k) / 4.0f - 0.5f; return glm::vec3(u * 0.13f, y, 0.05f * u * u - 0.02f * y); };
            g.face(at(i, -0.095f), at(i + 1, -0.095f), at(i + 1, 0.095f), at(i, 0.095f), skin(c));
            g.face(at(i + 1, -0.095f), at(i, -0.095f), at(i, 0.095f), at(i + 1, 0.095f), skin({0.68f, 0.64f, 0.54f}));
        }
        add(Bit::Bill, g.data());
    }
    // Leaves off the street trees: plane (lobed) and ginkgo (a fan), most still green in September.
    for (int kind = 0; kind < 3; ++kind) {
        Geo g;
        const glm::vec3 c = kind == 0 ? glm::vec3(0.10f, 0.17f, 0.04f) : kind == 1 ? glm::vec3(0.24f, 0.22f, 0.05f) : glm::vec3(0.16f, 0.24f, 0.05f);
        constexpr int n = 22;
        std::vector<glm::vec3> rim;
        for (int i = 0; i <= n; ++i) {
            const float u = float(i) / float(n) * 2.0f - 1.0f; // -1..1 round from the stalk
            const float a = u * (kind == 2 ? 1.25f : 2.75f);
            const float r = kind == 2 ? 0.075f * (1.0f - 0.35f * std::exp(-u * u * 90.0f) + 0.05f * std::sin(u * 40.0f))
                                      : 0.034f + 0.034f * std::pow(std::abs(std::cos(a * 1.55f)), 0.8f) + 0.004f * std::sin(a * 19.0f);
            rim.push_back({std::sin(a) * r, std::cos(a) * r - (kind == 2 ? 0.035f : 0.0f), 0.018f * std::cos(a * 3.0f)});
        }
        const glm::vec3 stalk{0, -0.045f, 0};
        for (size_t i = 0; i < n; ++i) {
            g.triangle(stalk, rim[i + 1], rim[i], c, Material::Plain);
            g.triangle(stalk, rim[i], rim[i + 1], c * 1.5f, Material::Plain);
        }
        g.bar({stalk, stalk + glm::vec3(0.004f, -0.04f, 0.006f)}, 0.001f, skin(c), 4);
        add(Bit::Leaf, g.data());
    }
    for (int shape = 1; shape < 3; ++shape) // its point along +z, about its middle
        for (int kind = 0; kind < 4; ++kind) {
            Geo g;
            g.append(blownUmbrella(kind, shape), kLay, {0, 0, -0.75f});
            add(Bit::Brolly, g.data());
        }
    const Skin kawara = skin({0.15f, 0.16f, 0.17f});
    { // a pan tile: an S in section
        Geo g;
        constexpr int n = 12;
        auto at = [](int i, float y, float under) { const float u = float(i) / n; return glm::vec3((u - 0.5f) * 0.30f, y, 0.030f * std::sin(u * kTau - 0.6f) - under); };
        for (int i = 0; i < n; ++i) {
            g.face(at(i, -0.15f, 0), at(i + 1, -0.15f, 0), at(i + 1, 0.15f, 0), at(i, 0.15f, 0), kawara);
            g.face(at(i + 1, -0.15f, 0.017f), at(i, -0.15f, 0.017f), at(i, 0.15f, 0.017f), at(i + 1, 0.15f, 0.017f), kawara);
            g.face(at(i, -0.15f, 0.030f), at(i + 1, -0.15f, 0.030f), at(i + 1, -0.15f, 0), at(i, -0.15f, 0), kawara);
            g.face(at(i + 1, 0.15f, 0.017f), at(i, 0.15f, 0.017f), at(i, 0.15f, 0), at(i + 1, 0.15f, 0), kawara);
        }
        add(Bit::Tile, g.data());
    }
    for (int k = 0; k < 4; ++k) {
        Geo g;
        Rng r(uint64_t(k) + 50u);
        std::vector<glm::vec2> o;
        const int n = 4 + k % 3;
        for (int i = 0; i < n; ++i) {
            const float a = -kTau * float(i) / float(n);
            o.push_back(glm::vec2(std::cos(a), std::sin(a)) * r.range(0.035f, 0.085f));
        }
        g.slab(o, -0.008f, 0.008f, kawara, skin({0.24f, 0.23f, 0.22f}));
        g.transformFrom(0, kLay, glm::vec3(0));
        add(Bit::TilePiece, g.data());
    }
    { // corrugated iron, a corner bent up where it tore off its nails
        Geo g;
        constexpr int nx = 40, ny = 6;
        const Skin tin{{0.62f, 0.60f, 0.55f}, Material::Plain, finishes().tin};
        auto at = [](int i, int j) {
            const float x = (float(i) / nx - 0.5f) * 0.76f, y = (float(j) / ny - 0.5f) * 1.82f, bend = std::max(0.0f, x * 1.2f + y - 0.75f);
            return glm::vec3(x, y, 0.009f * std::sin(x * kTau / 0.076f) + 1.1f * bend * bend + 0.05f * y * y);
        };
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < ny; ++j) {
                g.face(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), tin);
                g.face(at(i + 1, j), at(i, j), at(i, j + 1), at(i + 1, j + 1), tin);
            }
        add(Bit::Tin, g.data());
    }
    for (int k = 0; k < 3; ++k) { // bits of tube: clear, or white with phosphor inside
        Geo g;
        const float l = 0.02f + 0.02f * float(k);
        g.bar({{0, -l, 0}, {0, 0, 0.004f * float(k)}, {0, l, 0}}, 0.006f, k == 0 ? Skin{{0.55f, 0.62f, 0.62f}, Material::CarGlass, -1} : skin({0.74f, 0.73f, 0.70f}), 7);
        add(Bit::Glass, g.data());
    }
    Geo g;
    g.bar({{0, -0.02f, 0}, {0, 0.02f, 0}}, 0.0022f, glow({9.0f, 5.0f, 1.8f}), 4);
    add(Bit::Spark, g.data());
}

void Gale::toss(Bit kind, const glm::vec3& at, const glm::vec3& speed, int look)
{
    if (m_bits.size() >= 420)
        return;
    const Make m = makeOf(kind);
    auto r = [&] { return m_rng.range(-1.0f, 1.0f); };
    Flying b;
    b.kind = kind;
    b.f.at = at;
    b.f.speed = speed;
    b.f.size = m.size;
    b.f.mass = m.mass;
    b.f.spin = glm::vec3(r(), r(), r()) * 5.0f;
    b.f.turn = glm::normalize(glm::quat(r() + 1e-3f, r(), r(), r()));
    b.hold = m.holds * m_rng.range(0.85f, 1.7f);
    b.look = uint8_t(look);
    b.ground = m_city.groundAt({at.x, at.z}) == 0 ? 0.0f : kPave;
    m_bits.push_back(b);
}

// Paper, leaves and handbills: as many as the wind can lift, coming in from upwind and out of sight.
void Gale::litter(float dt)
{
    std::erase_if(m_bits, [&](const Flying& b) {
        return b.kind == Bit::Count || b.age > makeOf(b.kind).life || b.f.at.y < -1.0f || b.f.at.y > 90.0f ||
               glm::distance(glm::vec2(b.f.at.x, b.f.at.z), glm::vec2(m_feet.x, m_feet.z)) > (b.f.mass > 0.2f ? 90.0f : kNear + 6.0f);
    });
    const float w = m_wind.mean();
    const size_t want = size_t(130.0f * glm::smoothstep(4.0f, 16.0f, w) + 14.0f);
    size_t have = 0;
    for (const Flying& b : m_bits)
        have += b.kind <= Bit::Leaf;
    const glm::vec2 to = m_wind.toward(), here{m_feet.x, m_feet.z};
    for (int tries = m_filled ? 3 : 500; tries > 0 && have < want; --tries) {
        const float a = m_rng.range(0.0f, kTau), r = m_filled ? m_rng.range(26.0f, 42.0f) : m_rng.range(3.0f, 42.0f);
        const glm::vec2 p = here + glm::vec2(std::sin(a), std::cos(a)) * r;
        if ((m_filled && glm::dot(p - here, to) > 10.0f) || m_wind.roof(p) > 0.0f || m_city.groundAt(p) < 0)
            continue;
        const float what = m_rng.unit();
        const Bit k = what < 0.62f ? Bit::Leaf : what < 0.80f ? Bit::Bill : what < 0.92f ? Bit::News : Bit::Crushed;
        const bool lying = !m_filled || m_rng.unit() < 0.3f;
        toss(k, {p.x, lying ? kPave + 0.01f : m_rng.range(0.4f, 7.0f), p.y}, lying ? glm::vec3(0.0f) : m_wind.at({p.x, 2.0f, p.y}) * 0.7f, int(m_rng.below(3)));
        ++have;
    }
    m_filled = true;
    // Roof tiles lift at the eaves, and warehouse iron goes with a bang, once it's a real gale up there.
    m_tile -= dt * glm::smoothstep(17.0f, 30.0f, w * m_wind.gust(m_feet));
    if (m_tile >= 0.0f)
        return;
    m_tile = m_rng.range(2.0f, 7.0f);
    const glm::vec2 p = here + glm::vec2(m_rng.range(-kNear, kNear), m_rng.range(-kNear, kNear));
    const City::Cell* c = m_city.cellFor(p);
    const Lot* best = nullptr;
    for (size_t i = 0; c && i < c->lots.size(); ++i) {
        const Lot& l = m_city.lots[size_t(c->lots[i])];
        if (l.kind && l.height > 0.0f && l.points.size() > 2 && glm::distance(l.middle, p) < (best ? glm::distance(best->middle, p) : 30.0f))
            best = &l;
    }
    if (!best)
        return;
    const size_t i = m_rng.below(uint32_t(best->points.size())), j = (i + 1) % best->points.size();
    const glm::vec2 e = glm::mix(best->points[i], best->points[j], m_rng.unit()), out = glm::length(e - best->middle) > 0.1f ? glm::normalize(e - best->middle) : to;
    const glm::vec3 at{e.x + out.x * 0.5f, best->height + 0.4f, e.y + out.y * 0.5f}, v = m_wind.at(at);
    if (glm::length(v) < 15.0f)
        return;
    const bool tin = best->kind == 2 || m_rng.below(5) == 0;
    for (int k = tin ? 1 : 1 + int(m_rng.below(3)); k > 0; --k)
        toss(tin ? Bit::Tin : Bit::Tile, at + glm::vec3(0, 0.15f * float(k), 0), v * 0.22f + glm::vec3(out.x, 1.6f, out.y) * m_rng.range(0.6f, 1.6f));
    if (tin)
        cue("metal/tear", at, 0.7f, 9.0f, m_rng.range(0.9f, 1.15f));
}

void Gale::fly(Flying& b, float dt)
{
    b.age += dt;
    const float far = glm::distance(b.f.at, m_eye);
    if (b.kind == Bit::Spark) {
        b.f.speed += glm::vec3(0, -kG * dt, 0) + (m_wind.at(b.f.at) - b.f.speed) * std::min(1.0f, dt * 1.2f);
        b.f.at += b.f.speed * dt;
        if (b.f.at.y < b.ground + 0.01f)
            b.f.at.y = b.ground + 0.01f, b.f.speed *= glm::vec3(0.5f, -0.3f, 0.5f);
        const glm::vec3 y = glm::normalize(b.f.speed + glm::vec3(0, 1e-3f, 0));
        b.f.turn = glm::normalize(glm::quat(1.001f + y.y, glm::cross(kUp, y)));
        return;
    }
    if (b.down) {
        if (b.hold > 50.0f)
            return;
        // Lying in the wet: it takes a good gust along the ground to peel it off.
        const glm::vec3 v = m_wind.at(b.f.at + glm::vec3(0, 0.6f, 0));
        if (glm::length(v) * 0.82f < b.hold || m_rng.unit() > dt * 3.0f)
            return;
        b.down = false;
        b.still = 0.0f;
        b.f.speed = v * 0.35f + glm::vec3(0, m_rng.range(0.8f, 2.6f) * (b.f.mass > 1.0f ? 0.5f : 1.0f), 0);
        b.f.spin = glm::cross(kUp, v) * m_rng.range(0.2f, 0.9f);
        b.f.at.y += 0.03f;
    }
    const glm::vec3 v = m_wind.at(b.f.at);
    if (b.wall != glm::vec3(0.0f)) { // flattened on a wall until the wind turns or drops
        b.still += dt;
        b.f.at.y -= dt * 0.12f;
        if (glm::dot(v, b.wall) < -2.0f && b.still < 9.0f && b.f.at.y > b.ground + 0.2f)
            return;
        b.f.at += b.wall * 0.12f;
        b.f.speed = b.wall * 0.8f;
        b.wall = glm::vec3(0.0f);
        b.still = 0.0f;
    }
    const glm::vec3 from = b.f.at;
    b.f.step(dt, v);
    // You, a post 1.75 m high and as wide as your shoulders. Paper and leaves don't count.
    if (b.f.mass > 0.6f && b.kind != Bit::Brolly && far < 4.0f)
        if (const glm::vec3 d = b.f.at - m_feet; d.y > 0.1f && d.y < 1.85f && glm::length(glm::vec2(d.x, d.z)) < 0.26f + 0.35f * std::max(b.f.size.x, b.f.size.y) && glm::length(b.f.speed) > 4.0f) {
            m_struck += b.f.speed * b.f.mass;
            b.f.speed *= glm::vec3(-0.15f, 0.2f, -0.15f);
            cue(b.kind == Bit::Tin ? "metal/bang" : "street/crockery", b.f.at, 0.5f, 3.0f);
        }
    const float thick = b.kind == Bit::Brolly ? 0.3f : 0.02f;
    // Walls: the real ones near by, the height map further off.
    glm::vec3 n(0.0f);
    if (far < 28.0f) {
        const glm::vec3 to = b.f.at + (glm::length(b.f.speed) > 0.01f ? glm::normalize(b.f.speed) * thick : glm::vec3(0, -thick, 0));
        if (const auto hit = m_physics.castRay(from, to); hit.hit) {
            n = hit.normal;
            b.f.at = hit.point + n * (thick + 0.01f);
            if (n.y > 0.7f)
                b.ground = hit.point.y;
        }
    } else if (const float roof = m_wind.roof({b.f.at.x, b.f.at.z}); roof > b.f.at.y) {
        const glm::vec2 out = m_wind.outOf({from.x, from.z});
        const glm::vec3 back = glm::vec3(from.x - b.f.at.x, 0, from.z - b.f.at.z) + glm::vec3(1e-4f, 0, 0);
        n = from.y >= roof ? kUp : out == glm::vec2(0.0f) ? glm::normalize(back) : glm::vec3(out.x, 0, out.y);
        b.f.at = from;
        if (n.y > 0.7f)
            b.ground = roof;
    }
    const float hard = n == glm::vec3(0.0f) ? 0.0f : std::max(0.0f, -glm::dot(b.f.speed, n));
    if (n != glm::vec3(0.0f) && n.y < 0.7f) {
        b.f.speed += n * (hard * (b.f.mass > 1.0f ? 1.25f : 1.05f));
        if (b.f.mass > 1.0f && hard > 3.0f) {
            b.f.spin *= 0.4f;
            if (b.kind == Bit::Tin)
                cue("metal/bang", b.f.at, 0.6f, 7.0f, m_rng.range(0.9f, 1.2f));
        }
        const bool paper = b.kind == Bit::News || b.kind == Bit::Bill || b.kind == Bit::Crushed;
        if (paper && far < 28.0f && std::abs(n.y) < 0.3f && glm::dot(v, n) < -4.0f && m_rng.unit() < 0.35f) {
            const glm::vec3 x = glm::normalize(glm::cross(kUp, n));
            b.wall = n;
            b.still = 0.0f;
            b.f.turn = glm::normalize(glm::angleAxis(m_rng.range(-0.8f, 0.8f), n) * glm::quat_cast(glm::mat3(x, glm::cross(n, x), n)));
            b.f.at -= n * 0.018f;
            b.f.speed = b.f.spin = glm::vec3(0.0f);
            return;
        }
    }
    if (n == glm::vec3(0.0f) && b.f.at.y < b.ground + 1.0f && (int(b.age * 60.0f) & 15) == 0) {
        const float roof = m_wind.roof({b.f.at.x, b.f.at.z}); // off the edge of one, or off the kerb
        b.ground = roof > 0.0f && b.f.at.y > roof - 0.5f ? roof : m_city.groundAt({b.f.at.x, b.f.at.z}) == 0 ? 0.0f : kPave;
    }
    if (b.f.at.y > b.ground + thick + 0.012f && n.y < 0.7f) {
        b.still = 0.0f;
        return;
    }
    // Down on the road.
    const float drop = std::max(-b.f.speed.y, 0.0f);
    b.f.at.y = b.ground + thick;
    if (b.kind == Bit::Tile && (drop > 3.0f || glm::length(b.f.speed) > 7.0f)) {
        cue("street/crockery", b.f.at, 0.35f, 5.0f, m_rng.range(0.85f, 1.1f));
        b.kind = Bit::Count; // it is pieces from now on
        return;
    }
    if (b.kind == Bit::Tin && drop > 1.5f)
        cue("metal/bang", b.f.at, std::min(0.9f, 0.25f + drop * 0.1f), 8.0f, m_rng.range(0.9f, 1.2f));
    if (b.f.speed.y < 0.0f)
        b.f.speed.y = drop > 0.5f ? drop * (b.f.mass > 0.3f || b.kind == Bit::Glass ? 0.25f : 0.05f) : 0.0f;
    const float grip = std::exp(-dt * (b.kind == Bit::Brolly ? 1.6f : b.kind == Bit::Tin ? 3.0f : 5.0f));
    b.f.speed.x *= grip;
    b.f.speed.z *= grip;
    b.f.spin *= std::exp(-dt * 4.0f);
    b.still += dt;
    const float quick = glm::length(glm::vec2(b.f.speed.x, b.f.speed.z));
    if (b.still < 0.25f || (quick > 0.8f && b.hold < 50.0f) || glm::length(v) * 0.82f > b.hold * 1.05f)
        return;
    b.down = true;
    b.f.speed = b.f.spin = glm::vec3(0.0f);
    const glm::vec3 x = b.f.turn * glm::vec3(1, 0, 0);
    const float yaw = std::atan2(x.x, x.z);
    b.f.turn = b.kind == Bit::Brolly ? glm::angleAxis(yaw, kUp) * glm::angleAxis(0.55f, glm::vec3(1, 0, 0)) : flat(yaw); // a brolly on its rim and its stick
    b.f.at.y = b.ground + (b.kind == Bit::Brolly ? 0.42f : b.kind == Bit::Tin || b.kind == Bit::Crushed ? 0.03f : 0.012f);
}

} // namespace deck::tokyo
