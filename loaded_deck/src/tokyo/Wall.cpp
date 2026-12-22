#include "Wall.h"
#include "Awnings.h"

namespace deck::tokyo {
using redline::Material;

Frame Frame::between(glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 d = b - a;
    Frame f;
    f.length = std::max(glm::length(d), 1e-4f);
    f.o = {a.x, 0.0f, a.y};
    f.t = {d.x / f.length, 0, d.y / f.length};
    f.n = {-f.t.z, 0, f.t.x};
    return f;
}
Frame wallOf(const Lot& l, size_t i) { return Frame::between(l.points[i], l.points[(i + 1) % l.points.size()]); }

void Builder::rect(const Frame& f, float u0, float u1, float v0, float v1, float d, const Skin& s)
{
    if (u1 - u0 < 0.004f || v1 - v0 < 0.004f)
        return;
    const uint32_t i = put(f.at(u0, v0, d), f.n, s, {u0, -v0});
    put(f.at(u1, v0, d), f.n, s, {u1, -v0});
    put(f.at(u1, v1, d), f.n, s, {u1, -v1});
    put(f.at(u0, v1, d), f.n, s, {u0, -v1});
    addTriangle(i, i + 1, i + 2);
    addTriangle(i, i + 2, i + 3);
}

void Builder::quad4(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& n, const Skin& s, float w, float h)
{
    const uint32_t i = put(a, n, s, {0, 0});
    put(b, n, s, {w, 0});
    put(c, n, s, {w, -h});
    put(d, n, s, {0, -h});
    addTriangle(i, i + 1, i + 2);
    addTriangle(i, i + 2, i + 3);
}

void Builder::bar3(const Frame& f, float u0, float u1, float v0, float v1, float d0, float d1, const Skin& s)
{
    rect(f, u0, u1, v0, v1, d1, s);
    quad4(f.at(u0, v1, d1), f.at(u1, v1, d1), f.at(u1, v1, d0), f.at(u0, v1, d0), {0, 1, 0}, s, u1 - u0, d1 - d0);
    quad4(f.at(u0, v0, d0), f.at(u1, v0, d0), f.at(u1, v0, d1), f.at(u0, v0, d1), {0, -1, 0}, s, u1 - u0, d1 - d0);
    quad4(f.at(u0, v0, d0), f.at(u0, v0, d1), f.at(u0, v1, d1), f.at(u0, v1, d0), -f.t, s, d1 - d0, v1 - v0);
    quad4(f.at(u1, v0, d1), f.at(u1, v0, d0), f.at(u1, v1, d0), f.at(u1, v1, d1), f.t, s, d1 - d0, v1 - v0);
}

void Builder::reveal(const Frame& f, float u0, float u1, float v0, float v1, float deep, const Skin& s)
{
    quad4(f.at(u0, v0, 0), f.at(u0, v0, -deep), f.at(u0, v1, -deep), f.at(u0, v1, 0), f.t, s, deep, v1 - v0);
    quad4(f.at(u1, v0, -deep), f.at(u1, v0, 0), f.at(u1, v1, 0), f.at(u1, v1, -deep), -f.t, s, deep, v1 - v0);
    quad4(f.at(u0, v0, 0), f.at(u1, v0, 0), f.at(u1, v0, -deep), f.at(u0, v0, -deep), {0, 1, 0}, s, u1 - u0, deep);
    quad4(f.at(u0, v1, -deep), f.at(u1, v1, -deep), f.at(u1, v1, 0), f.at(u0, v1, 0), {0, -1, 0}, s, u1 - u0, deep);
}

void Builder::glass(const Frame& f, float u0, float u1, float v0, float v1, float d, Room room, float seed)
{
    const Skin s{{float(int(room)) + glm::clamp(seed, 0.02f, 0.98f), (u1 - u0) / 4.0f, (v1 - v0) / 4.0f}, Material::Window};
    const uint32_t i = put(f.at(u0, v0, d), f.n, s, {0, 1});
    put(f.at(u1, v0, d), f.n, s, {1, 1});
    put(f.at(u1, v1, d), f.n, s, {1, 0});
    put(f.at(u0, v1, d), f.n, s, {0, 0});
    addTriangle(i, i + 1, i + 2);
    addTriangle(i, i + 2, i + 3);
}

void Builder::sash(const Frame& f, float u0, float u1, float v0, float v1, float d, int lights, const Skin& s)
{
    constexpr float w = 0.045f;
    rect(f, u0, u1, v0, v0 + w, d, s);
    rect(f, u0, u1, v1 - w, v1, d, s);
    for (int k = 0; k <= lights; ++k) {
        const float u = u0 + (u1 - u0 - w) * float(k) / float(lights);
        rect(f, u, u + w, v0 + w, v1 - w, d + (k % 2 ? 0.02f : 0.0f), s);
    }
}

void Builder::roof(const std::vector<glm::vec2>& pts, float y, const Skin& s)
{
    std::vector<uint32_t> idx;
    for (const glm::vec2& p : pts)
        idx.push_back(put({p.x, y, p.y}, {0, 1, 0}, s, {p.x, p.y}));
    std::vector<int> left(pts.size());
    for (size_t i = 0; i < pts.size(); ++i)
        left[i] = int(i);
    auto turn = [&](int a, int b, int c) {
        const glm::vec2 u = pts[size_t(b)] - pts[size_t(a)], v = pts[size_t(c)] - pts[size_t(a)];
        return u.x * v.y - u.y * v.x;
    };
    // Cut off ears until nothing is left.
    for (bool cut = true; cut && left.size() > 2;) {
        cut = false;
        const int n = int(left.size());
        for (int i = 0; i < n && !cut; ++i) {
            const int a = left[size_t((i + n - 1) % n)], b = left[size_t(i)], c = left[size_t((i + 1) % n)];
            if (turn(a, b, c) >= 0.0f)
                continue;
            bool ear = true;
            for (int o : left)
                ear = ear && (o == a || o == b || o == c || !(turn(a, b, o) <= 0 && turn(b, c, o) <= 0 && turn(c, a, o) <= 0));
            if (!ear)
                continue;
            addTriangle(idx[size_t(a)], idx[size_t(b)], idx[size_t(c)]);
            left.erase(left.begin() + i);
            cut = true;
        }
    }
}

redline::MeshData chunkMesh(const City& city, redline::ChunkCoord c, int lod)
{
    const City::Cell* cell = city.cell(c);
    if (!cell)
        return {};
    Builder g;
    buildGround(g, city, *cell, lod);
    if (lod == 0)
        startList(); // awnings and door curtains, which the wind moves
    for (int i : cell->lots)
        buildLot(g, city.lots[size_t(i)], lod);
    endList(c);
    if (lod < 2)
        buildPosts(g, city, *cell, lod);
    buildRaised(g, city, *cell, lod);
    redline::MeshData d = std::move(g.data());
    d.rebase({(float(c.x) + 0.5f) * kChunk, 0.0f, (float(c.z) + 0.5f) * kChunk});
    return d;
}

redline::MeshData chunkCollision(const City& city, redline::ChunkCoord c)
{
    const City::Cell* cell = city.cell(c);
    if (!cell)
        return {};
    Builder g;
    buildGround(g, city, *cell, 2);
    buildRaised(g, city, *cell, 2);
    for (int i : cell->lots)
        buildSolid(g, city.lots[size_t(i)]);
    for (int i : cell->posts) {
        const glm::vec2 p = city.posts[size_t(i)].at;
        g.box({p.x - 0.12f, 0, p.y - 0.12f}, {p.x + 0.12f, 5, p.y + 0.12f}, glm::vec3(1), Material::Plain);
    }
    for (const City::Block& b : cell->blocks) {
        const glm::vec2 x = glm::vec2(std::cos(b.yaw), -std::sin(b.yaw)) * b.half.x, z = glm::vec2(std::sin(b.yaw), std::cos(b.yaw)) * b.half.y;
        const glm::vec2 q[4] = {b.at - x - z, b.at + x - z, b.at + x + z, b.at - x + z};
        const Skin plain = paint(glm::vec3(1));
        for (int e = 0; e < 4; ++e) {
            const Frame f = Frame::between(q[(e + 1) % 4], q[e]);
            g.rect(f, 0, f.length, b.low, b.high, 0, plain);
        }
        auto V = [&](glm::vec2 p) { return glm::vec3(p.x, b.high, p.y); };
        g.quad4(V(q[3]), V(q[2]), V(q[1]), V(q[0]), {0, 1, 0}, plain, 1, 1);
    }
    for (const Edge& e : cell->edges) // nobody walks off a bridge
        if (e.kind == 2)
            g.rect(Frame::between(e.a, e.b), 0, glm::length(e.b - e.a), -1.0f, 1.1f, 0, paint(glm::vec3(1)));
    redline::MeshData d = std::move(g.data());
    d.rebase({(float(c.x) + 0.5f) * kChunk, 0.0f, (float(c.z) + 0.5f) * kChunk});
    return d;
}

} // namespace deck::tokyo
