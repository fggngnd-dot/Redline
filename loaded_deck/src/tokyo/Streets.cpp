// The ground: roads, pavements, kerbs, quays, paint, tram tracks, lamps, poles
// with their wires, and the raised road and railway.
#include "Wall.h"

namespace deck::tokyo {
using namespace finish;
using redline::Material;

void buildGround(Builder& g, const City& city, const City::Cell& c, int lod)
{
    const Finishes& f = finishes();
    const Skin skins[3] = {{glm::vec3(0.85f), Material::Asphalt, f.asphalt}, {glm::vec3(0.9f), Material::Concrete, f.paving}, {glm::vec3(1.0f), Material::Plain, f.grass}};
    for (int k = 0; k < 3; ++k) {
        const float y = k ? kPave : 0.0f;
        for (size_t i = 0; i + 2 < c.ground[k].size(); i += 3) {
            const auto q = uint32_t(g.vertexCount());
            for (int v = 2; v >= 0; --v) {
                const glm::vec2 p = c.ground[k][i + size_t(v)];
                g.put({p.x, y, p.y}, {0, 1, 0}, skins[k], {p.x, -p.y});
            }
            g.addTriangle(q, q + 1, q + 2);
        }
    }
    const Skin kerb = tex(f.granite, glm::vec3(0.8f)), quay = tex(f.stone, glm::vec3(0.55f));
    for (const Edge& e : c.edges) {
        const Frame w = Frame::between(e.b, e.a); // as seen from the road or the water
        if (e.kind == 0) {
            g.rect(w, 0, w.length, 0, kPave, 0, kerb);
            if (lod == 0)
                g.quad4(w.at(0, kPave + 0.004f, 0), w.at(w.length, kPave + 0.004f, 0), w.at(w.length, kPave + 0.004f, -0.16f), w.at(0, kPave + 0.004f, -0.16f), {0, 1, 0}, kerb, w.length, 0.16f);
        } else if (e.kind == 1) {
            g.rect(w, 0, w.length, kSea - 2.0f, kPave, 0, quay);
            g.bar3(w, 0, w.length, kPave - 0.25f, kPave + 0.10f, -0.45f, 0.05f, tex(f.concrete, glm::vec3(0.8f)));
        } else {
            g.bar3(w, 0, w.length, -1.1f, 0.35f, -0.35f, 0.02f, tex(f.concrete));
            if (lod == 0) {
                g.bar3(w, 0, w.length, 1.02f, 1.10f, -0.22f, -0.10f, tex(f.stone));
                for (float u = 0.4f; u < w.length; u += 0.9f)
                    g.bar3(w, u - 0.05f, u + 0.05f, 0.35f, 1.02f, -0.20f, -0.12f, tex(f.stone));
            }
        }
    }
    if (lod > 1)
        return;
    // Paint, tram setts and rails.
    const Skin white{{0.72f, 0.71f, 0.66f}, Material::Asphalt, -1}, yellow{{0.72f, 0.52f, 0.12f}, Material::Asphalt, -1};
    const Skin rail = metal({0.55f, 0.54f, 0.52f}, 0.28f), slot = paint(glm::vec3(0.02f)), setts{glm::vec3(1.0f), Material::Asphalt, f.setts};
    for (auto [ri, s] : c.roadPieces) {
        const Road& r = city.roads[size_t(ri)];
        const glm::vec2 a = r.points[size_t(s)], d = r.points[size_t(s) + 1] - a;
        const float l = glm::length(d);
        if (l < 0.05f)
            continue;
        const glm::vec2 t = d / l, right{-t.y, t.x};
        auto strip = [&](float off, float w, float u0, float u1, float y, const Skin& k) {
            const glm::vec2 p0 = a + t * u0, p1 = a + t * u1, o0 = right * (off - w * 0.5f), o1 = right * (off + w * 0.5f);
            auto V = [&](glm::vec2 p) { return glm::vec3(p.x, y, p.y); };
            g.quad4(V(p0 + o1), V(p1 + o1), V(p1 + o0), V(p0 + o0), {0, 1, 0}, k, u1 - u0, w);
        };
        if (r.tram)
            for (int k = 0; k < (r.oneWay ? 1 : 2); ++k) {
                const float off = r.oneWay ? r.width * 0.5f - 1.9f : k ? 1.55f : -1.55f;
                strip(off, 2.5f, 0, l, 0.010f, setts);
                for (float q : {-0.686f, 0.686f}) { // 1372 mm gauge, the Tokyo trams' own
                    strip(off + q, 0.06f, 0, l, 0.016f, rail);
                    strip(off + q * 0.93f, 0.035f, 0, l, 0.013f, slot);
                }
            }
        if (r.cls <= 3 && !r.oneWay && !r.tram)
            for (float u = 0.0f; u < l; u += 6.0f)
                strip(0, 0.12f, u, std::min(l, u + 3.0f), 0.012f, r.cls < 3 ? yellow : white);
        if (r.cls <= 2) {
            const int lanes = std::max(1, int(r.width / 3.3f));
            for (int k = 1; k < lanes; ++k) {
                const float off = -r.width * 0.5f + r.width * float(k) / float(lanes);
                if ((!r.oneWay && std::abs(off) < 3.0f) || (r.tram && r.oneWay && off > r.width * 0.5f - 3.3f))
                    continue;
                for (float u = 0.0f; u < l; u += 9.0f)
                    strip(off, 0.12f, u, std::min(l, u + 4.0f), 0.012f, white);
            }
        }
    }
}

namespace {
constexpr glm::vec3 kWarm{1.0f, 0.88f, 0.70f}, kBulb{1.0f, 0.80f, 0.52f};

void avenueLamp(Builder& g, const glm::vec3& b, const glm::vec3& in, int lod)
{
    const Skin iron = paint({0.10f, 0.14f, 0.13f});
    if (lod == 0)
        g.turned(b, {{0.0f, 0.0f}, {0.19f, 0.0f}, {0.19f, 0.10f}, {0.13f, 0.22f}, {0.11f, 0.75f}, {0.085f, 0.85f}, {0.06f, 4.4f}, {0.08f, 4.5f}, {0.05f, 4.62f}, {0.0f, 4.9f}}, iron, 12);
    else
        g.bar({b, b + glm::vec3(0, 4.6f, 0)}, 0.08f, iron, 4);
    for (float s : {-1.0f, 1.0f}) {
        const glm::vec3 globe = b + glm::vec3(0, 4.30f, 0) + in * s * 0.62f;
        g.ellipsoid(globe, glm::vec3(0.17f), kWarm, Material::Emissive, lod ? 6 : 14, lod ? 4 : 10);
        if (lod == 0) {
            g.bar({b + glm::vec3(0, 4.35f, 0), b + glm::vec3(0, 4.60f, 0) + in * s * 0.35f, globe + glm::vec3(0, 0.22f, 0)}, 0.026f, iron, 7);
            g.turned(globe + glm::vec3(0, 0.15f, 0), {{0.15f, 0.0f}, {0.09f, 0.05f}, {0.03f, 0.08f}, {0.0f, 0.10f}}, iron, 10);
        }
    }
}

void poleGear(Builder& g, const Post& p, const glm::vec3& b, const glm::vec3& in, const glm::vec3& al, float H, const Skin& wood)
{
    const Skin iron = paint({0.10f, 0.14f, 0.13f}), china = paint({0.75f, 0.74f, 0.68f});
    for (float y : {H - 0.35f, H - 1.0f}) {
        g.bar({b + glm::vec3(0, y, 0) - in * 0.85f, b + glm::vec3(0, y, 0) + in * 0.85f}, 0.045f, wood, 4);
        for (float s : {-0.75f, -0.4f, 0.4f, 0.75f})
            g.turned(b + glm::vec3(0, y + 0.04f, 0) + in * s, {{0.02f, 0}, {0.045f, 0.03f}, {0.03f, 0.06f}, {0.045f, 0.09f}, {0.0f, 0.13f}}, china, 8);
    }
    if (p.kind == 2) { // a pole-top transformer
        const glm::vec3 c = b + in * 0.42f;
        g.turned(c + glm::vec3(0, H - 2.7f, 0), {{0, 0}, {0.24f, 0}, {0.26f, 0.05f}, {0.26f, 0.78f}, {0.18f, 0.85f}, {0, 0.88f}}, paint({0.30f, 0.33f, 0.33f}), 16);
        for (float s : {-0.12f, 0.12f})
            g.turned(c + glm::vec3(0, H - 1.84f, 0) + al * s, {{0.03f, 0}, {0.05f, 0.05f}, {0.03f, 0.10f}, {0.0f, 0.2f}}, paint({0.35f, 0.18f, 0.12f}), 8);
    }
    for (int q = 0; q < 6; ++q) { // climbing irons
        const glm::vec3 at = b + glm::vec3(0, 2.2f + 0.45f * float(q), 0);
        g.bar({at, at + al * (q % 2 ? 0.28f : -0.28f)}, 0.010f, gunmetal(), 4);
    }
    // The street's lamp: an enamel shade on a bent pipe.
    g.bar({b + glm::vec3(0, 5.0f, 0), b + glm::vec3(0, 5.35f, 0) + in * 0.5f, b + glm::vec3(0, 5.25f, 0) + in * 1.0f}, 0.018f, iron, 6);
    g.turned(b + glm::vec3(0, 5.08f, 0) + in * 1.0f, {{0.25f, 0.0f}, {0.14f, 0.10f}, {0.05f, 0.16f}, {0.0f, 0.18f}}, paint({0.12f, 0.28f, 0.22f}), 14);
}
} // namespace

void buildPosts(Builder& g, const City& city, const City::Cell& c, int lod)
{
    const Finishes& f = finishes();
    const Skin wood = tex(f.boards, {1.1f, 0.95f, 0.8f}), wire = paint(glm::vec3(0.03f));
    constexpr float H = 8.6f;
    for (const City::Wire& w : c.wires)
        g.bar({w.a, w.b}, w.radius, wire, 3);
    for (int i : c.posts) {
        const Post& p = city.posts[size_t(i)];
        const glm::vec3 b{p.at.x, kPave, p.at.y}, in{p.toRoad.x, 0, p.toRoad.y}, al{p.along.x, 0, p.along.y};
        if (p.kind == 0) {
            avenueLamp(g, b, in, lod);
            continue;
        }
        g.turned(b, {{0.15f, 0.0f}, {0.10f, H}, {0.0f, H + 0.02f}}, i % 3 ? wood : tex(f.concrete), lod ? 5 : 10);
        g.ellipsoid(b + glm::vec3(0, 5.04f, 0) + in * 1.0f, glm::vec3(0.075f), kBulb, Material::Emissive, lod ? 6 : 10, lod ? 4 : 8);
        if (lod > 0)
            continue;
        poleGear(g, p, b, in, al, H, wood);
        if (p.next < 0)
            continue;
        const Post& o = city.posts[size_t(p.next)];
        const glm::vec3 e{o.at.x, kPave, o.at.y}, oin{o.toRoad.x, 0, o.toRoad.y};
        if (glm::length(e - b) > 45.0f)
            continue;
        const struct { float y, s, r, sag; } runs[] = {{H - 0.22f, -0.75f, .007f, .35f}, {H - 0.22f, 0.4f, .007f, .38f},  {H - 0.22f, 0.75f, .007f, .33f}, {H - 0.87f, -0.4f, .009f, .45f},
                                                       {H - 0.87f, 0.4f, .009f, .5f},    {H - 1.6f, 0.12f, .022f, .6f}, {H - 1.9f, 0.12f, .016f, .75f}};
        for (const auto& w : runs) {
            std::vector<glm::vec3> line;
            for (int k = 0; k <= 7; ++k) {
                const float u = float(k) / 7.0f;
                line.push_back(glm::mix(b + in * w.s, e + oin * w.s, u) + glm::vec3(0, w.y - w.sag * 4.0f * u * (1.0f - u), 0));
            }
            g.bar(line, w.r, wire, 3);
        }
    }
}

void buildRaised(Builder& g, const City& city, const City::Cell& c, int lod)
{
    const Finishes& f = finishes();
    for (auto [ri, s] : c.raisedPieces) {
        const Raised& r = city.raised[size_t(ri)];
        const glm::vec2 a = r.points[size_t(s)], b = r.points[size_t(s) + 1];
        const float l = glm::length(b - a), y = kDeck[r.kind], w = r.width * 0.5f + (r.kind ? 0.3f : 0.4f);
        if (l < 0.05f)
            continue;
        const glm::vec2 t = (b - a) / l, right{-t.y, t.x};
        auto V = [](glm::vec2 p, float h) { return glm::vec3(p.x, h, p.y); };
        const Skin top = r.kind ? tex(f.paving, glm::vec3(0.4f)) : Skin{glm::vec3(0.85f), Material::Asphalt, f.asphalt};
        const Skin body = r.kind ? tex(f.brick, glm::vec3(0.8f)) : tex(f.concrete, glm::vec3(0.8f));
        g.quad4(V(a + right * w, y), V(b + right * w, y), V(b - right * w, y), V(a - right * w, y), {0, 1, 0}, top, l, 2 * w);
        g.quad4(V(a - right * w, y - 1.3f), V(b - right * w, y - 1.3f), V(b + right * w, y - 1.3f), V(a + right * w, y - 1.3f), {0, -1, 0}, tex(f.concrete, glm::vec3(0.5f)), l, 2 * w);
        for (const Frame& q : {Frame::between(a + right * w, b + right * w), Frame::between(b - right * w, a - right * w)}) {
            g.rect(q, 0, l, y - 1.3f, y, 0, body);
            if (r.kind == 0)
                g.bar3(q, 0, l, y, y + 0.85f, -0.22f, 0.02f, tex(f.concrete));
        }
        if (r.kind == 1 && lod < 2)
            for (float off : {-0.53f, 0.53f}) // 1067 mm gauge
                g.bar({V(a + right * off, y + 0.12f), V(b + right * off, y + 0.12f)}, 0.035f, metal({0.5f, 0.48f, 0.46f}, 0.3f), 4);
        // Legs, wherever there is no street to block.
        const float every = r.kind ? 9.0f : 17.0f;
        const int n = int(l / every);
        for (int k = 0; k <= n; ++k) {
            glm::vec2 m = a + t * (l * (float(k) + 0.5f) / float(n + 1));
            if (l < every && int(std::floor((m.x + m.y) * 0.7f / every)) % 2)
                continue;
            const glm::vec2 x2 = right * (r.kind ? w * 0.85f : 0.8f), z2 = t * (r.kind ? 1.1f : 0.6f);
            bool stands = false; // here, or a little further along
            const glm::vec2 first = m;
            for (float along : {0.0f, 1.5f, -1.5f, 3.0f, -3.0f, 4.5f, -4.5f}) {
                m = first + t * along;
                if ((stands = !city.inTheRoad(m, x2, z2, 0.4f)))
                    break;
            }
            if (!stands)
                continue;
            const glm::vec2 q[4] = {m - x2 - z2, m + x2 - z2, m + x2 + z2, m - x2 + z2};
            for (int e = 0; e < 4; ++e) {
                Frame w4 = Frame::between(q[(e + 1) % 4], q[e]);
                if (glm::dot(glm::vec2(w4.n.x, w4.n.z), (q[e] + q[(e + 1) % 4]) * 0.5f - m) < 0)
                    w4 = Frame::between(q[e], q[(e + 1) % 4]);
                g.rect(w4, 0, w4.length, kSea - 1.0f, y - 1.3f, 0, body);
            }
        }
    }
}

} // namespace deck::tokyo
