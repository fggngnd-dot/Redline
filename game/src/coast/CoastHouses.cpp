#include "coast/CoastHouses.h"

#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace sandbox::coast {

using redline::Material;
using redline::MeshBuilder;

namespace {

// ---- Walls in their own coordinates -----------------------------------------
//
// u runs along the wall (seen from outside, left to right), v up from its
// foot, d out of it. Walls are axis-aligned, so a box in wall space is an
// ordinary box.
struct Wall {
    glm::vec3 o{0.0f}, t{0.0f}, n{0.0f};
    float len = 0.0f;
    glm::vec3 at(float u, float v, float d = 0.0f) const { return o + t * u + glm::vec3(0, v, 0) + n * d; }
    void rect(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d, glm::vec3 c, Material m) const
    {
        if (u1 - u0 > 1e-3f && v1 - v0 > 1e-3f)
            mb.quad(at(u0, v0, d), at(u1, v0, d), at(u1, v1, d), at(u0, v1, d), c, m);
    }
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 c, Material m) const
    {
        const glm::vec3 a = at(u0, v0, d0), b = at(u1, v1, d1);
        mb.box(glm::min(a, b), glm::max(a, b), c, m);
    }
};

// The four walls of a box footprint at height y (0 -Z, 1 +Z, 2 -X, 3 +X).
std::array<Wall, 4> wallsOf(glm::vec2 lo, glm::vec2 hi, float y)
{
    const glm::vec3 up(0, 1, 0);
    auto make = [&](glm::vec3 n, glm::vec3 a, float len) {
        Wall w;
        w.n = n;
        w.t = glm::cross(up, n);
        w.o = a;
        w.len = len;
        return w;
    };
    const float w = hi.x - lo.x, d = hi.y - lo.y;
    return {make({0, 0, -1}, {hi.x, y, lo.y}, w), make({0, 0, 1}, {lo.x, y, hi.y}, w), make({-1, 0, 0}, {lo.x, y, lo.y}, d),
            make({1, 0, 0}, {hi.x, y, hi.y}, d)};
}

glm::vec3 jitter(Random& r, glm::vec3 c, float a) { return c * (1.0f + (r.unit() - 0.5f) * 2.0f * a); }

template <typename T, size_t N>
const T& pickOf(Random& rng, const T (&items)[N])
{
    return items[rng.next() % N];
}

struct Hole {
    float u0, u1, v0, v1;
};

enum class Skin { Lap, Shingle, Batten };

struct Look {
    Skin skin = Skin::Lap;
    glm::vec3 wall{1.0f}, trim{0.95f}, accent{0.2f}, door{0.3f};
    int wallTex = -1;
    bool shutters = false;
};

// Siding over one wall, from v0 to v1, round the holes (windows, doors):
// boards that really lap (each sloped out at its foot, a shadow line under
// it), shingles in staggered courses, or vertical boards with battens.
void siding(MeshBuilder& mb, const Wall& w, float v0, float v1, const std::vector<Hole>& holes, const Look& look, uint64_t seed,
            bool detailed)
{
    mb.texture = look.wallTex;
    Random r(seed);
    if (!detailed) {
        // Far: a flat wall (the openings are drawn on it).
        w.rect(mb, 0.0f, w.len, v0, v1, 0.0f, look.wall, Material::Plain);
        return;
    }
    // Spans of this row clear of the holes.
    auto spans = [&](float a, float b, std::vector<std::pair<float, float>>& out) {
        out.clear();
        out.push_back({0.0f, w.len});
        for (const Hole& h : holes) {
            if (h.v1 <= a || h.v0 >= b)
                continue;
            std::vector<std::pair<float, float>> next;
            for (auto [s0, s1] : out) {
                if (h.u1 <= s0 || h.u0 >= s1) {
                    next.push_back({s0, s1});
                    continue;
                }
                if (h.u0 > s0)
                    next.push_back({s0, h.u0});
                if (h.u1 < s1)
                    next.push_back({h.u1, s1});
            }
            out.swap(next);
        }
    };
    std::vector<std::pair<float, float>> row;
    if (look.skin == Skin::Batten) {
        // Wide boards straight up the wall, a batten over every joint.
        w.rect(mb, 0.0f, w.len, v0, v1, 0.0f, look.wall, Material::Plain);
        for (float u = 0.28f; u < w.len - 0.1f; u += 0.3f) {
            spans(v0, v1, row);
            // A batten runs the full height unless a hole cuts it: then above and below.
            float lo = v0;
            std::vector<std::pair<float, float>> cuts;
            for (const Hole& h : holes)
                if (u > h.u0 - 0.03f && u < h.u1 + 0.03f)
                    cuts.push_back({h.v0, h.v1});
            std::sort(cuts.begin(), cuts.end());
            const glm::vec3 c = jitter(r, look.wall * 0.92f, 0.05f);
            for (auto [c0, c1] : cuts) {
                if (c0 > lo)
                    w.box(mb, u - 0.03f, u + 0.03f, lo, c0, 0.0f, 0.022f, c, Material::Plain);
                lo = std::max(lo, c1);
            }
            if (v1 > lo)
                w.box(mb, u - 0.03f, u + 0.03f, lo, v1, 0.0f, 0.022f, c, Material::Plain);
        }
        mb.texture = -1;
        return;
    }
    const float course = look.skin == Skin::Lap ? 0.19f : 0.17f;
    const float lip = look.skin == Skin::Lap ? 0.024f : 0.03f;
    for (float vb = v0; vb < v1 - 0.01f; vb += course) {
        const float vt = std::min(vb + course, v1);
        spans(vb + 0.005f, vt - 0.005f, row);
        for (auto [s0, s1] : row) {
            if (look.skin == Skin::Lap) {
                const glm::vec3 c = jitter(r, look.wall, 0.025f);
                mb.quad(w.at(s0, vb, lip), w.at(s1, vb, lip), w.at(s1, vt, 0.0f), w.at(s0, vt, 0.0f), c, Material::Plain);
                // The board's thick bottom edge: a line of shadow under each one.
                mb.quad(w.at(s1, vb, 0.0f), w.at(s0, vb, 0.0f), w.at(s0, vb, lip), w.at(s1, vb, lip), c * 0.55f, Material::Plain);
            } else {
                // Shingles: courses split into pieces of their own shade, staggered row to row.
                float u = s0 + r.range(0.0f, 0.3f);
                float last = s0;
                while (last < s1 - 1e-3f) {
                    const float next = std::min(s1, u + r.range(0.45f, 1.1f));
                    const glm::vec3 c = jitter(r, look.wall, 0.09f) * (r.chance(0.12f) ? 0.82f : 1.0f);
                    mb.quad(w.at(last, vb, lip), w.at(next, vb, lip), w.at(next, vt, 0.0f), w.at(last, vt, 0.0f), c, Material::Plain);
                    mb.quad(w.at(next, vb, 0.0f), w.at(last, vb, 0.0f), w.at(last, vb, lip), w.at(next, vb, lip), c * 0.5f,
                            Material::Plain);
                    last = next;
                    u = next;
                }
            }
        }
    }
    mb.texture = -1;
}

// A window in a wall: reveals, a pane with a room behind it, casing,
// sash bars, sill, and (some towns) louvred shutters.
void window(MeshBuilder& mb, const Wall& w, float u0, float u1, float v0, float v1, const Look& look, uint64_t seed, bool detailed)
{
    const float depth = 0.14f;
    const Surfaces& s = surfaces();
    mb.texture = s.plaster;
    if (detailed) {
        w.rect(mb, u0, u1, v0, v1, -depth, look.trim, Material::Plain); // (hidden behind the glass; keeps the hole closed)
        mb.quad(w.at(u0, v0, 0), w.at(u0, v1, 0), w.at(u0, v1, -depth), w.at(u0, v0, -depth), look.trim * 0.9f, Material::Plain);
        mb.quad(w.at(u1, v1, 0), w.at(u1, v0, 0), w.at(u1, v0, -depth), w.at(u1, v1, -depth), look.trim * 0.9f, Material::Plain);
        mb.quad(w.at(u0, v1, 0), w.at(u1, v1, 0), w.at(u1, v1, -depth), w.at(u0, v1, -depth), look.trim * 0.7f, Material::Plain);
        mb.quad(w.at(u1, v0, 0), w.at(u0, v0, 0), w.at(u0, v0, -depth), w.at(u1, v0, -depth), look.trim, Material::Plain);
    }
    // The glass: vertex colour = (room seed, width / 4 m, height / 4 m) for the room shader.
    mb.texture = -1;
    Random r(seed);
    const glm::vec3 room{r.unit(), (u1 - u0) / 4.0f, (v1 - v0) / 4.0f};
    const size_t first = mb.vertexCount();
    w.rect(mb, u0, u1, v0, v1, detailed ? -depth + 0.01f : 0.01f, room, Material::Window);
    auto& verts = mb.data().vertices;
    const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (size_t k = 0; k < 4 && first + k < verts.size(); ++k)
        verts[first + k].uv = uvs[k];
    if (!detailed)
        return;
    // Casing boards round it, proud of the siding; head trim with a drip cap.
    mb.texture = s.plaster;
    const float cw = 0.1f, cd = 0.035f;
    w.box(mb, u0 - cw, u0, v0 - 0.02f, v1 + cw, 0.0f, cd, look.trim, Material::Plain);
    w.box(mb, u1, u1 + cw, v0 - 0.02f, v1 + cw, 0.0f, cd, look.trim, Material::Plain);
    w.box(mb, u0 - cw - 0.03f, u1 + cw + 0.03f, v1 + cw, v1 + cw + 0.04f, 0.0f, cd + 0.02f, look.trim, Material::Plain);
    w.box(mb, u0 - cw - 0.04f, u1 + cw + 0.04f, v0 - 0.06f, v0, -0.02f, 0.06f, look.trim, Material::Plain); // sill
    // Sashes: the meeting rail and muntins (six over six on the wide ones).
    const float fd = -depth + 0.045f;
    const glm::vec3 sash = look.trim * 0.97f;
    const float mid = (v0 + v1) * 0.5f;
    w.box(mb, u0, u1, mid - 0.03f, mid + 0.03f, -depth + 0.01f, fd, sash, Material::Plain);
    w.box(mb, u0, u1, v0, v0 + 0.05f, -depth + 0.01f, fd, sash, Material::Plain);
    w.box(mb, u0, u1, v1 - 0.05f, v1, -depth + 0.01f, fd, sash, Material::Plain);
    const int panes = u1 - u0 > 0.85f ? 3 : 2;
    for (int k = 1; k < panes; ++k) {
        const float u = glm::mix(u0, u1, float(k) / float(panes));
        w.box(mb, u - 0.012f, u + 0.012f, v0, v1, -depth + 0.01f, fd - 0.02f, sash, Material::Plain);
    }
    w.box(mb, u0, u1, (v0 + mid) * 0.5f - 0.012f, (v0 + mid) * 0.5f + 0.012f, -depth + 0.01f, fd - 0.02f, sash, Material::Plain);
    w.box(mb, u0, u1, (mid + v1) * 0.5f - 0.012f, (mid + v1) * 0.5f + 0.012f, -depth + 0.01f, fd - 0.02f, sash, Material::Plain);
    if (look.shutters) {
        // Louvred shutters, hooked back either side: a frame and slats.
        const float sw = (u1 - u0) * 0.5f + 0.02f;
        for (int side = 0; side < 2; ++side) {
            const float a = side == 0 ? u0 - cw - sw : u1 + cw;
            const float b = a + sw;
            w.box(mb, a, b, v0, v1 + 0.04f, 0.0f, 0.03f, look.accent * 0.9f, Material::Plain);
            for (float v = v0 + 0.08f; v < v1 - 0.04f; v += 0.07f)
                mb.quad(w.at(a + 0.04f, v, 0.03f), w.at(b - 0.04f, v, 0.03f), w.at(b - 0.04f, v + 0.05f, 0.05f), w.at(a + 0.04f, v + 0.05f, 0.05f),
                        look.accent, Material::Plain);
        }
    }
    mb.texture = -1;
}

// A front door: panelled, in its own colour, with a casing and a lamp.
void door(MeshBuilder& mb, const Wall& w, float u0, float u1, float v0, float v1, const Look& look, bool detailed)
{
    const Surfaces& s = surfaces();
    mb.texture = s.wood;
    w.rect(mb, u0, u1, v0, v1, -0.08f, look.door, Material::Plain);
    if (!detailed) {
        mb.texture = -1;
        return;
    }
    mb.texture = s.plaster;
    w.box(mb, u0 - 0.12f, u0, v0, v1 + 0.12f, 0.0f, 0.04f, look.trim, Material::Plain);
    w.box(mb, u1, u1 + 0.12f, v0, v1 + 0.12f, 0.0f, 0.04f, look.trim, Material::Plain);
    w.box(mb, u0 - 0.16f, u1 + 0.16f, v1 + 0.12f, v1 + 0.2f, 0.0f, 0.07f, look.trim, Material::Plain);
    // Jambs.
    mb.quad(w.at(u0, v0, 0), w.at(u0, v1, 0), w.at(u0, v1, -0.08f), w.at(u0, v0, -0.08f), look.trim * 0.85f, Material::Plain);
    mb.quad(w.at(u1, v1, 0), w.at(u1, v0, 0), w.at(u1, v0, -0.08f), w.at(u1, v1, -0.08f), look.trim * 0.85f, Material::Plain);
    // Raised panels, and a little window up top.
    mb.texture = s.wood;
    const float pu = (u1 - u0);
    w.box(mb, u0 + 0.1f, u0 + pu * 0.5f - 0.04f, v0 + 0.15f, v0 + 0.95f, -0.08f, -0.06f, look.door * 1.08f, Material::Plain);
    w.box(mb, u0 + pu * 0.5f + 0.04f, u1 - 0.1f, v0 + 0.15f, v0 + 0.95f, -0.08f, -0.06f, look.door * 1.08f, Material::Plain);
    mb.texture = -1;
    const size_t first = mb.vertexCount();
    w.rect(mb, u0 + 0.14f, u1 - 0.14f, v0 + 1.25f, v1 - 0.15f, -0.07f, {0.31f, 0.15f, 0.2f}, Material::Window);
    auto& verts = mb.data().vertices;
    const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (size_t k = 0; k < 4 && first + k < verts.size(); ++k)
        verts[first + k].uv = uvs[k];
    // Porch lamp beside it, the knob.
    mb.texture = s.metal;
    w.box(mb, u1 + 0.22f, u1 + 0.36f, v1 - 0.35f, v1 - 0.05f, 0.0f, 0.14f, {0.12f, 0.12f, 0.12f}, Material::Plain);
    mb.texture = -1;
    w.box(mb, u1 + 0.24f, u1 + 0.34f, v1 - 0.31f, v1 - 0.1f, 0.14f, 0.15f, {1.0f, 0.85f, 0.6f}, Material::Emissive);
    w.box(mb, u1 - 0.14f, u1 - 0.08f, v0 + 0.95f, v0 + 1.01f, -0.08f, -0.02f, {0.7f, 0.6f, 0.3f}, Material::Plain);
}

// A railing between two points at height y: top and bottom rails and
// square balusters, posts at the ends.
void railing(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float height, glm::vec3 c, bool detailed)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(glm::vec2(d.x, d.z));
    if (len < 0.2f)
        return;
    const bool alongX = std::abs(d.x) > std::abs(d.z);
    auto bar = [&](glm::vec3 p0, glm::vec3 p1, float half, float y0, float y1) {
        const glm::vec3 lo = glm::min(p0, p1), hi = glm::max(p0, p1);
        mb.box({lo.x - (alongX ? 0.0f : half), y0, lo.z - (alongX ? half : 0.0f)},
               {hi.x + (alongX ? 0.0f : half), y1, hi.z + (alongX ? half : 0.0f)}, c, Material::Plain);
    };
    bar(a, b, 0.045f, a.y + height - 0.07f, a.y + height);
    if (!detailed)
        return;
    bar(a, b, 0.035f, a.y + 0.08f, a.y + 0.14f);
    const int n = int(len / 0.13f);
    for (int k = 1; k < n; ++k) {
        const glm::vec3 p = glm::mix(a, b, float(k) / float(n));
        mb.box({p.x - 0.022f, a.y + 0.14f, p.z - 0.022f}, {p.x + 0.022f, a.y + height - 0.07f, p.z + 0.022f}, c, Material::Plain);
    }
}

// A post from y0 to y1 with a little cap.
void post(MeshBuilder& mb, glm::vec2 p, float y0, float y1, float half, glm::vec3 c)
{
    mb.box({p.x - half, y0, p.y - half}, {p.x + half, y1, p.y + half}, c, Material::Plain);
}

// Flights of steps from a deck edge down to the ground, `dir` pointing away from the deck.
void steps(MeshBuilder& mb, glm::vec2 at, glm::vec2 dir, float width, float top, float ground, glm::vec3 c)
{
    const int n = std::max(1, int(std::ceil((top - ground) / 0.19f)));
    const float rise = (top - ground) / float(n);
    const glm::vec2 side(-dir.y, dir.x);
    for (int k = 1; k <= n; ++k) {
        const glm::vec2 p0 = at + dir * (0.27f * float(k - 1)) - side * (width * 0.5f);
        const glm::vec2 p1 = at + dir * (0.27f * float(k)) + side * (width * 0.5f);
        const float y = top - rise * float(k);
        mb.box({std::min(p0.x, p1.x), std::max(ground, y - 0.05f), std::min(p0.y, p1.y)},
               {std::max(p0.x, p1.x), y + 0.04f, std::max(p0.y, p1.y)}, c, Material::Plain);
    }
}

// ---- Roofs ---------------------------------------------------------------------

// A gable roof over lo..hi (eaves at `eave`), ridge along X or Z. `metal`
// lays standing seams down the slopes. Returns the ridge height.
float gableRoof(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float eave, float pitch, bool ridgeAlongX, glm::vec3 roof, int tex,
                bool metal, const Look& look, bool detailed)
{
    // The plate texture is mid-grey: lift tin so a galvanised roof reads bright, as it does in the sun.
    if (metal) roof = glm::min(roof * 1.5f, glm::vec3(1.0f));
    const float o = 0.35f;
    const float span = ridgeAlongX ? hi.y - lo.y : hi.x - lo.x;
    const float rise = span * 0.5f * std::tan(pitch);
    const float top = eave + rise;
    // How far the eaves drop going out over the overhang.
    const float drop = o * std::tan(pitch);
    const float e = eave - drop;
    mb.texture = tex;
    if (ridgeAlongX) {
        const float zm = (lo.y + hi.y) * 0.5f;
        mb.quad({lo.x - o, e, hi.y + o}, {hi.x + o, e, hi.y + o}, {hi.x + o, top, zm}, {lo.x - o, top, zm}, roof, Material::Plain);
        mb.quad({hi.x + o, e, lo.y - o}, {lo.x - o, e, lo.y - o}, {lo.x - o, top, zm}, {hi.x + o, top, zm}, roof, Material::Plain);
        // Undersides (soffits) seen from the street.
        mb.quad({hi.x + o, e - 0.02f, hi.y + o}, {lo.x - o, e - 0.02f, hi.y + o}, {lo.x - o, eave - 0.02f, hi.y}, {hi.x + o, eave - 0.02f, hi.y},
                look.trim * 0.8f, Material::Plain);
        mb.quad({lo.x - o, e - 0.02f, lo.y - o}, {hi.x + o, e - 0.02f, lo.y - o}, {hi.x + o, eave - 0.02f, lo.y}, {lo.x - o, eave - 0.02f, lo.y},
                look.trim * 0.8f, Material::Plain);
        if (detailed && metal)
            for (float x = lo.x - o + 0.2f; x < hi.x + o; x += 0.46f)
                for (int s = 0; s < 2; ++s) {
                    const float z0 = s == 0 ? hi.y + o : lo.y - o;
                    const float n = 0.035f;
                    mb.quad({x - 0.015f, e + n, z0}, {x + 0.015f, e + n, z0}, {x + 0.015f, top + n, zm}, {x - 0.015f, top + n, zm}, roof * 1.1f,
                            Material::Plain);
                }
        if (detailed)
            mb.box({lo.x - o - 0.02f, top - 0.04f, zm - 0.1f}, {hi.x + o + 0.02f, top + 0.08f, zm + 0.1f}, roof * 0.9f, Material::Plain);
        // Gable ends.
        mb.texture = look.wallTex;
        mb.triangle({lo.x, eave, hi.y}, {lo.x, top, zm}, {lo.x, eave, lo.y}, look.wall, Material::Plain);
        mb.triangle({hi.x, eave, lo.y}, {hi.x, top, zm}, {hi.x, eave, hi.y}, look.wall, Material::Plain);
    } else {
        const float xm = (lo.x + hi.x) * 0.5f;
        mb.quad({hi.x + o, e, hi.y + o}, {hi.x + o, e, lo.y - o}, {xm, top, lo.y - o}, {xm, top, hi.y + o}, roof, Material::Plain);
        mb.quad({lo.x - o, e, lo.y - o}, {lo.x - o, e, hi.y + o}, {xm, top, hi.y + o}, {xm, top, lo.y - o}, roof, Material::Plain);
        mb.quad({hi.x + o, e - 0.02f, lo.y - o}, {hi.x + o, e - 0.02f, hi.y + o}, {hi.x, eave - 0.02f, hi.y + o}, {hi.x, eave - 0.02f, lo.y - o},
                look.trim * 0.8f, Material::Plain);
        mb.quad({lo.x - o, e - 0.02f, hi.y + o}, {lo.x - o, e - 0.02f, lo.y - o}, {lo.x, eave - 0.02f, lo.y - o}, {lo.x, eave - 0.02f, hi.y + o},
                look.trim * 0.8f, Material::Plain);
        if (detailed && metal)
            for (float z = lo.y - o + 0.2f; z < hi.y + o; z += 0.46f)
                for (int s = 0; s < 2; ++s) {
                    const float x0 = s == 0 ? hi.x + o : lo.x - o;
                    const float n = 0.035f;
                    mb.quad({x0, e + n, z + 0.015f}, {x0, e + n, z - 0.015f}, {xm, top + n, z - 0.015f}, {xm, top + n, z + 0.015f}, roof * 1.1f,
                            Material::Plain);
                }
        if (detailed)
            mb.box({xm - 0.1f, top - 0.04f, lo.y - o - 0.02f}, {xm + 0.1f, top + 0.08f, hi.y + o + 0.02f}, roof * 0.9f, Material::Plain);
        mb.texture = look.wallTex;
        mb.triangle({lo.x, eave, lo.y}, {xm, top, lo.y}, {hi.x, eave, lo.y}, look.wall, Material::Plain);
        mb.triangle({hi.x, eave, hi.y}, {xm, top, hi.y}, {lo.x, eave, hi.y}, look.wall, Material::Plain);
    }
    // Fascia boards along the eaves.
    if (detailed) {
        mb.texture = surfaces().plaster;
        if (ridgeAlongX) {
            mb.box({lo.x - o, e - 0.18f, hi.y + o - 0.03f}, {hi.x + o, e, hi.y + o + 0.01f}, look.trim, Material::Plain);
            mb.box({lo.x - o, e - 0.18f, lo.y - o - 0.01f}, {hi.x + o, e, lo.y - o + 0.03f}, look.trim, Material::Plain);
        } else {
            mb.box({hi.x + o - 0.03f, e - 0.18f, lo.y - o}, {hi.x + o + 0.01f, e, hi.y + o}, look.trim, Material::Plain);
            mb.box({lo.x - o - 0.01f, e - 0.18f, lo.y - o}, {lo.x - o + 0.03f, e, hi.y + o}, look.trim, Material::Plain);
        }
    }
    mb.texture = -1;
    return top;
}

// A hip roof (all four sides slope).
float hipRoof(MeshBuilder& mb, glm::vec2 lo, glm::vec2 hi, float eave, float pitch, glm::vec3 roof, int tex, const Look& look, bool detailed)
{
    const float o = 0.5f;
    const glm::vec2 a = lo - o, b = hi + o;
    const float w = b.x - a.x, d = b.y - a.y;
    const float half = std::min(w, d) * 0.5f;
    const float rise = half * std::tan(pitch);
    const float e = eave - o * std::tan(pitch);
    const float top = e + rise;
    // Ridge (a point on a square house).
    glm::vec3 r0, r1;
    if (w >= d) {
        r0 = {a.x + half, top, (a.y + b.y) * 0.5f};
        r1 = {b.x - half, top, (a.y + b.y) * 0.5f};
    } else {
        r0 = {(a.x + b.x) * 0.5f, top, a.y + half};
        r1 = {(a.x + b.x) * 0.5f, top, b.y - half};
    }
    const glm::vec3 c00{a.x, e, a.y}, c10{b.x, e, a.y}, c11{b.x, e, b.y}, c01{a.x, e, b.y};
    mb.texture = tex;
    if (w >= d) {
        mb.quad(c01, c11, r1, r0, roof, Material::Plain);
        mb.quad(c10, c00, r0, r1, roof, Material::Plain);
        mb.triangle(c00, c01, r0, roof, Material::Plain);
        mb.triangle(c11, c10, r1, roof, Material::Plain);
    } else {
        mb.quad(c11, c10, r0, r1, roof, Material::Plain);
        mb.quad(c00, c01, r1, r0, roof, Material::Plain);
        mb.triangle(c10, c00, r0, roof, Material::Plain);
        mb.triangle(c01, c11, r1, roof, Material::Plain);
    }
    // Soffit, fascia.
    mb.texture = surfaces().plaster;
    mb.quad({a.x, e - 0.02f, b.y}, {b.x, e - 0.02f, b.y}, {b.x, e - 0.02f, a.y}, {a.x, e - 0.02f, a.y}, look.trim * 0.75f, Material::Plain);
    if (detailed) {
        mb.box({a.x, e - 0.2f, a.y}, {b.x, e, a.y + 0.04f}, look.trim, Material::Plain);
        mb.box({a.x, e - 0.2f, b.y - 0.04f}, {b.x, e, b.y}, look.trim, Material::Plain);
        mb.box({a.x, e - 0.2f, a.y}, {a.x + 0.04f, e, b.y}, look.trim, Material::Plain);
        mb.box({b.x - 0.04f, e - 0.2f, a.y}, {b.x, e, b.y}, look.trim, Material::Plain);
    }
    mb.texture = -1;
    return top;
}

// ---- One storey's walls, windows and doors ----------------------------------------

struct Body {
    glm::vec2 lo, hi;
    float floorY = 0.0f; // the first floor's level
    float storey = 2.9f;
    int floors = 1;
    int front = 0; // which wall faces the street (0 -Z, 1 +Z, 2 -X, 3 +X)
};

void bodyWalls(MeshBuilder& mb, const Body& b, const Look& look, uint64_t seed, bool detailed, float doorAt = 0.5f)
{
    const auto walls = wallsOf(b.lo, b.hi, b.floorY);
    for (int i = 0; i < 4; ++i) {
        const Wall& w = walls[size_t(i)];
        std::vector<Hole> holes;
        std::vector<std::array<float, 4>> wins;
        bool hasDoor = false;
        float du0 = 0, du1 = 0;
        for (int f = 0; f < b.floors; ++f) {
            const float v0 = float(f) * b.storey;
            const int n = std::max(1, int((w.len - 0.8f) / 2.3f));
            const float step = w.len / float(n);
            for (int k = 0; k < n; ++k) {
                const float c = step * (float(k) + 0.5f);
                if (f == 0 && i == b.front && !hasDoor && std::abs(c - w.len * doorAt) < step * 0.51f) {
                    du0 = c - 0.47f;
                    du1 = c + 0.47f;
                    hasDoor = true;
                    holes.push_back({du0 - 0.12f, du1 + 0.12f, 0.0f, 2.25f});
                    continue;
                }
                const float ww = w.len < 4.0f ? 0.7f : 0.86f;
                const float a = c - ww * 0.5f, z = c + ww * 0.5f;
                wins.push_back({a, z, v0 + 0.85f, v0 + 0.85f + 1.42f});
                holes.push_back({a - (look.shutters ? 0.6f : 0.1f), z + (look.shutters ? 0.6f : 0.1f), v0 + 0.79f, v0 + 0.85f + 1.42f + 0.16f});
            }
        }
        // Siding fills round the openings; the shutters cover what they cover.
        std::vector<Hole> cut;
        for (const auto& h : wins)
            cut.push_back({h[0], h[1], h[2], h[3]});
        if (hasDoor)
            cut.push_back({du0, du1, 0.0f, 2.1f});
        siding(mb, w, 0.0f, float(b.floors) * b.storey, cut, look, hashOf(seed, 40, i), detailed);
        for (size_t k = 0; k < wins.size(); ++k)
            window(mb, w, wins[k][0], wins[k][1], wins[k][2], wins[k][3], look, hashOf(seed, 41, i, k), detailed);
        if (hasDoor)
            door(mb, w, du0, du1, 0.0f, 2.1f, look, detailed);
        if (detailed) {
            // Corner boards.
            mb.texture = surfaces().plaster;
            w.box(mb, 0.0f, 0.14f, 0.0f, float(b.floors) * b.storey, 0.0f, 0.04f, look.trim, Material::Plain);
            w.box(mb, w.len - 0.14f, w.len, 0.0f, float(b.floors) * b.storey, 0.0f, 0.04f, look.trim, Material::Plain);
            // Skirt board at the foot, and a band between floors.
            w.box(mb, 0.0f, w.len, -0.05f, 0.2f, 0.0f, 0.045f, look.trim, Material::Plain);
            for (int f = 1; f < b.floors; ++f)
                w.box(mb, 0.0f, w.len, float(f) * b.storey - 0.1f, float(f) * b.storey + 0.08f, 0.0f, 0.04f, look.trim, Material::Plain);
            mb.texture = -1;
        }
        (void)hasDoor;
    }
}

// ---- The three towns -------------------------------------------------------------

// The street side: the lot edge nearest the block's edge.
int frontOf(const BlockPlan& b, const Lot& lot)
{
    const float d[4] = {lot.z0 - b.z0, b.z1 - lot.z1, lot.x0 - b.x0, b.x1 - lot.x1};
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (d[i] < d[best])
            best = i;
    return best;
}

glm::vec2 outward(int side)
{
    switch (side) {
    case 0: return {0, -1};
    case 1: return {0, 1};
    case 2: return {-1, 0};
    default: return {1, 0};
    }
}

// The yard: grass (sand on the beach), a path to the front, a few things in it.
void yard(MeshBuilder& mb, const Lot& lot, float y, bool sandy)
{
    const Surfaces& s = surfaces();
    mb.texture = sandy ? s.sand : s.grass;
    mb.quadXZ(lot.x0, lot.z0, lot.x1, lot.z1, y + 0.03f, sandy ? glm::vec3(1.0f, 0.97f, 0.9f) : glm::vec3(1.0f),
              sandy ? Material::Plain : Material::Foliage);
    mb.texture = -1;
}

void deadboltCottage(MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far, CoastShell* shell = nullptr)
{
    static const glm::vec3 kPastels[] = {
        {0.62f, 0.82f, 0.76f}, // seafoam
        {0.95f, 0.68f, 0.60f}, // coral
        {0.98f, 0.89f, 0.62f}, // butter
        {0.79f, 0.74f, 0.88f}, // lavender
        {0.64f, 0.79f, 0.92f}, // sky
        {0.74f, 0.90f, 0.77f}, // mint
        {0.97f, 0.72f, 0.77f}, // flamingo
        {0.95f, 0.95f, 0.91f}, // white
        {0.99f, 0.80f, 0.58f}, // peach
    };
    static const glm::vec3 kAccents[] = {
        {0.16f, 0.48f, 0.50f}, {0.15f, 0.24f, 0.42f}, {0.80f, 0.36f, 0.30f}, {0.95f, 0.95f, 0.92f}, {0.20f, 0.42f, 0.28f}, {0.45f, 0.28f, 0.52f},
    };
    static const glm::vec3 kTin[] = {{0.74f, 0.76f, 0.78f}, {0.92f, 0.92f, 0.9f}, {0.56f, 0.22f, 0.19f}, {0.27f, 0.40f, 0.33f}, {0.36f, 0.48f, 0.58f}};
    Random rng(hashOf(lot.seed, 700));
    const Surfaces& s = surfaces();
    Look look;
    look.skin = Skin::Lap;
    look.wall = pickOf(rng, kPastels);
    look.trim = {0.96f, 0.96f, 0.94f};
    look.accent = pickOf(rng, kAccents);
    look.door = rng.chance(0.5f) ? look.accent : pickOf(rng, kAccents);
    look.wallTex = s.plaster;
    look.shutters = rng.chance(0.75f);
    const glm::vec3 tin = pickOf(rng, kTin);

    const int front = frontOf(block, lot);
    const glm::vec2 out = outward(front);
    const float raise = rng.range(0.7f, 1.1f); // up off the ground against storm surge
    Body b;
    b.front = front;
    b.floors = rng.chance(0.3f) ? 2 : 1;
    b.storey = 2.95f;
    b.floorY = baseY + raise;
    const float inset = 1.2f;
    glm::vec2 lo{lot.x0 + inset, lot.z0 + inset}, hi{lot.x1 - inset, lot.z1 - inset};
    // The porch takes the street side of the footprint.
    const float porch = 2.3f;
    glm::vec2 plo = lo, phi = hi;
    switch (front) {
    case 0: lo.y += porch; phi.y = lo.y; break;
    case 1: hi.y -= porch; plo.y = hi.y; break;
    case 2: lo.x += porch; phi.x = lo.x; break;
    default: hi.x -= porch; plo.x = hi.x; break;
    }
    b.lo = lo;
    b.hi = hi;
    const float eave = b.floorY + float(b.floors) * b.storey;

    if (shell) {
        *shell = {b.lo, b.hi, b.floorY, b.storey, b.floors, look.wall, tin, look.wallTex, true};
        return;
    }
    if (far) {
        mb.texture = s.plaster;
        mb.box({lo.x, baseY, lo.y}, {hi.x, eave, hi.y}, look.wall, Material::Plain);
        mb.texture = s.metal;
        const bool alongX = front >= 2; // the gable faces the street
        gableRoof(mb, lo, hi, eave, 0.6f, alongX, tin, s.metal, false, look, false);
        mb.box({plo.x, b.floorY - 0.2f, plo.y}, {phi.x, b.floorY, phi.y}, look.trim * 0.8f, Material::Plain);
        mb.texture = -1;
        return;
    }
    yard(mb, lot, baseY, false);
    // Piers and the lattice skirt between them.
    mb.texture = s.concrete;
    for (float x = lo.x + 0.2f; x <= hi.x - 0.1f; x += std::max(1.0f, (hi.x - lo.x - 0.4f) / std::ceil((hi.x - lo.x) / 2.0f)))
        for (float z : {lo.y + 0.2f, hi.y - 0.2f})
            post(mb, {x, z}, baseY, b.floorY - 0.25f, 0.17f, {0.75f, 0.74f, 0.71f});
    mb.texture = -1;
    {
        const auto walls = wallsOf(lo, hi, baseY);
        for (const Wall& w : walls) {
            w.rect(mb, 0.0f, w.len, 0.0f, raise - 0.25f, -0.05f, {0.08f, 0.08f, 0.08f}, Material::Plain); // dark under the house
            const float h = raise - 0.25f;
            for (float u = -h; u < w.len; u += 0.32f) {
                // Diagonal lattice slats both ways, clipped to the skirt.
                const float a0 = std::max(0.0f, u), a1 = std::min(w.len, u + h);
                if (a1 - a0 < 0.05f)
                    continue;
                const float v0 = a0 - u, v1 = a1 - u;
                mb.quad(w.at(a0, v0, 0.0f), w.at(a0 + 0.035f, v0, 0.0f), w.at(a1 + 0.035f, v1, 0.0f), w.at(a1, v1, 0.0f), look.trim * 0.95f,
                        Material::Plain);
                mb.quad(w.at(a0, h - v0, 0.01f), w.at(a0 + 0.035f, h - v0, 0.01f), w.at(a1 + 0.035f, h - v1, 0.01f), w.at(a1, h - v1, 0.01f),
                        look.trim * 0.9f, Material::Plain);
            }
        }
    }
    // The floor platform.
    mb.texture = s.wood;
    mb.box({lo.x - 0.05f, b.floorY - 0.25f, lo.y - 0.05f}, {hi.x + 0.05f, b.floorY, hi.y + 0.05f}, {0.6f, 0.55f, 0.5f}, Material::Plain);
    bodyWalls(mb, b, look, lot.seed, true);
    const bool alongX = front >= 2; // front-gabled, as the island cottages are
    gableRoof(mb, lo, hi, eave, rng.range(0.52f, 0.66f), alongX, tin, s.metal, true, look, true);

    // The porch: painted deck, turned posts, balusters, haint-blue ceiling, a tin shed roof.
    const glm::vec3 deckPaint{0.55f, 0.6f, 0.62f};
    mb.texture = s.wood;
    mb.box({plo.x, b.floorY - 0.2f, plo.y}, {phi.x, b.floorY, phi.y}, deckPaint, Material::Plain);
    for (float x = std::min(plo.x, phi.x) + 0.1f; x < std::max(plo.x, phi.x); x += 0.14f)
        if (front >= 2)
            break;
        else
            mb.box({x, b.floorY, plo.y}, {x + 0.004f, b.floorY + 0.003f, phi.y}, deckPaint * 0.6f, Material::Plain); // board seams
    mb.texture = -1;
    const float porchTop = b.floorY + 2.65f;
    // The porch's outer edge, from one side to the other.
    glm::vec2 e0, e1;
    switch (front) {
    case 0: e0 = {plo.x, plo.y}; e1 = {phi.x, plo.y}; break;
    case 1: e0 = {plo.x, phi.y}; e1 = {phi.x, phi.y}; break;
    case 2: e0 = {plo.x, plo.y}; e1 = {plo.x, phi.y}; break;
    default: e0 = {phi.x, plo.y}; e1 = {phi.x, phi.y}; break;
    }
    const glm::vec2 inward = -out;
    const float span = glm::distance(e0, e1);
    const int bays = std::max(2, int(span / 2.2f));
    mb.texture = s.plaster;
    for (int k = 0; k <= bays; ++k) {
        const glm::vec2 p = glm::mix(e0, e1, float(k) / float(bays)) + inward * 0.12f;
        post(mb, p, b.floorY, porchTop, 0.075f, look.trim);
        post(mb, p, b.floorY, b.floorY + 0.25f, 0.1f, look.trim); // plinth
        post(mb, p, porchTop - 0.22f, porchTop - 0.12f, 0.095f, look.trim); // capital
    }
    // Railing each side of the steps (a gap in the middle bay).
    const glm::vec2 mid = (e0 + e1) * 0.5f;
    const glm::vec2 along = glm::normalize(e1 - e0);
    const float gap = 0.75f;
    railing(mb, glm::vec3(e0.x, b.floorY, e0.y) + glm::vec3(inward.x, 0, inward.y) * 0.12f,
            glm::vec3(mid.x - along.x * gap, b.floorY, mid.y - along.y * gap) + glm::vec3(inward.x, 0, inward.y) * 0.12f, 0.95f, look.trim, true);
    railing(mb, glm::vec3(mid.x + along.x * gap, b.floorY, mid.y + along.y * gap) + glm::vec3(inward.x, 0, inward.y) * 0.12f,
            glm::vec3(e1.x, b.floorY, e1.y) + glm::vec3(inward.x, 0, inward.y) * 0.12f, 0.95f, look.trim, true);
    // Beam and the shed roof over it.
    {
        const glm::vec3 a0(std::min(plo.x, phi.x), porchTop - 0.12f, std::min(plo.y, phi.y));
        const glm::vec3 a1(std::max(plo.x, phi.x), porchTop + 0.05f, std::max(plo.y, phi.y));
        // Ceiling (haint blue, the porch-ceiling paint said to keep wasps and spirits off).
        mb.quad({a0.x, porchTop - 0.12f, a1.z}, {a1.x, porchTop - 0.12f, a1.z}, {a1.x, porchTop - 0.12f, a0.z}, {a0.x, porchTop - 0.12f, a0.z},
                {0.66f, 0.84f, 0.86f}, Material::Plain);
        // Roof: from the wall above the porch down past the posts.
        const glm::vec3 wallTop = glm::vec3(mid.x, b.floorY + std::min(2.95f * float(b.floors), 3.4f), mid.y) +
                                  glm::vec3(inward.x, 0, inward.y) * porch;
        (void)wallTop;
        mb.texture = s.metal;
        const float hiY = porchTop + 0.55f, loY = porchTop - 0.05f;
        glm::vec3 p[4];
        const float ov = 0.3f;
        switch (front) {
        case 0: p[0] = {a0.x - ov, loY, a0.z - ov}; p[1] = {a1.x + ov, loY, a0.z - ov}; p[2] = {a1.x + ov, hiY, a1.z}; p[3] = {a0.x - ov, hiY, a1.z}; break;
        case 1: p[0] = {a1.x + ov, loY, a1.z + ov}; p[1] = {a0.x - ov, loY, a1.z + ov}; p[2] = {a0.x - ov, hiY, a0.z}; p[3] = {a1.x + ov, hiY, a0.z}; break;
        case 2: p[0] = {a0.x - ov, loY, a1.z + ov}; p[1] = {a0.x - ov, loY, a0.z - ov}; p[2] = {a1.x, hiY, a0.z - ov}; p[3] = {a1.x, hiY, a1.z + ov}; break;
        default: p[0] = {a1.x + ov, loY, a0.z - ov}; p[1] = {a1.x + ov, loY, a1.z + ov}; p[2] = {a0.x, hiY, a1.z + ov}; p[3] = {a0.x, hiY, a0.z - ov}; break;
        }
        mb.quad(p[0], p[1], p[2], p[3], tin, Material::Plain);
        mb.quad(p[3], p[2], p[1], p[0], tin * 0.6f, Material::Plain); // underside
        mb.texture = s.plaster;
        mb.box(glm::min(glm::vec3(e0.x, porchTop - 0.3f, e0.y), glm::vec3(e1.x, porchTop - 0.3f, e1.y)) - glm::vec3(0.06f, 0, 0.06f),
               glm::max(glm::vec3(e0.x, porchTop - 0.08f, e0.y), glm::vec3(e1.x, porchTop - 0.08f, e1.y)) + glm::vec3(0.06f, 0, 0.06f), look.trim,
               Material::Plain);
    }
    // Steps down to the path, and the path to the gate.
    mb.texture = s.wood;
    steps(mb, mid, out, 1.4f, b.floorY, baseY, deckPaint);
    mb.texture = s.sidewalk;
    const glm::vec2 gate = mid + out * 20.0f;
    {
        // From the foot of the steps to the lot's front edge.
        glm::vec2 p0 = mid + out * (0.27f * std::ceil(raise / 0.19f)), p1 = mid;
        switch (front) {
        case 0: p1.y = lot.z0; break;
        case 1: p1.y = lot.z1; break;
        case 2: p1.x = lot.x0; break;
        default: p1.x = lot.x1; break;
        }
        const glm::vec2 side(-out.y, out.x);
        const glm::vec2 q0 = glm::min(p0 - side * 0.6f, p1 + side * 0.6f), q1 = glm::max(p0 - side * 0.6f, p1 + side * 0.6f);
        mb.quadXZ(q0.x, q0.y, q1.x, q1.y, baseY + 0.05f, {0.85f, 0.83f, 0.78f}, Material::Concrete);
        (void)gate;
    }
    // A white picket fence along the front of the lot, the gate open.
    mb.texture = s.plaster;
    {
        glm::vec2 f0, f1;
        switch (front) {
        case 0: f0 = {lot.x0, lot.z0 + 0.3f}; f1 = {lot.x1, lot.z0 + 0.3f}; break;
        case 1: f0 = {lot.x0, lot.z1 - 0.3f}; f1 = {lot.x1, lot.z1 - 0.3f}; break;
        case 2: f0 = {lot.x0 + 0.3f, lot.z0}; f1 = {lot.x0 + 0.3f, lot.z1}; break;
        default: f0 = {lot.x1 - 0.3f, lot.z0}; f1 = {lot.x1 - 0.3f, lot.z1}; break;
        }
        const glm::vec2 dir = glm::normalize(f1 - f0);
        const float len = glm::distance(f0, f1);
        const float centre = glm::dot(mid - f0, dir);
        const glm::vec3 white{0.95f, 0.95f, 0.93f};
        for (float t = 0.05f; t < len; t += 0.13f) {
            if (std::abs(t - centre) < 0.65f)
                continue; // the gateway
            const glm::vec2 p = f0 + dir * t;
            const float h = 0.95f + 0.04f * std::sin(t * 9.0f);
            mb.box({p.x - 0.035f, baseY, p.y - 0.035f}, {p.x + 0.035f, baseY + h, p.y + 0.035f}, white, Material::Plain);
            // The pointed top.
            const glm::vec2 sdir(dir.x, dir.y);
            mb.triangle({p.x - sdir.x * 0.035f, baseY + h, p.y - sdir.y * 0.035f}, {p.x + sdir.x * 0.035f, baseY + h, p.y + sdir.y * 0.035f},
                        {p.x, baseY + h + 0.07f, p.y}, white, Material::Plain);
        }
        // Rails behind the pickets (two runs, broken at the gateway).
        for (float y : {0.25f, 0.75f})
            for (int half = 0; half < 2; ++half) {
                const float a = half == 0 ? 0.0f : centre + 0.65f, z = half == 0 ? centre - 0.65f : len;
                if (z - a < 0.2f)
                    continue;
                const glm::vec2 p0 = f0 + dir * a + glm::vec2(-dir.y, dir.x) * 0.05f, p1 = f0 + dir * z + glm::vec2(-dir.y, dir.x) * 0.09f;
                mb.box({std::min(p0.x, p1.x), baseY + y, std::min(p0.y, p1.y)}, {std::max(p0.x, p1.x), baseY + y + 0.08f, std::max(p0.y, p1.y)}, white * 0.95f,
                       Material::Plain);
            }
    }
    mb.texture = -1;
}

void kittySquawkBeachHouse(MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far, CoastShell* shell = nullptr)
{
    static const glm::vec3 kStains[] = {
        {0.62f, 0.60f, 0.57f}, // silvered cedar
        {0.55f, 0.42f, 0.32f}, // cedar stain
        {0.70f, 0.66f, 0.58f}, // driftwood
        {0.86f, 0.83f, 0.66f}, // painted sand
        {0.66f, 0.74f, 0.78f}, // painted gull blue
        {0.72f, 0.78f, 0.66f}, // painted sage
    };
    static const glm::vec3 kRoofs[] = {{0.30f, 0.30f, 0.32f}, {0.38f, 0.31f, 0.26f}, {0.42f, 0.44f, 0.46f}, {0.28f, 0.33f, 0.36f}};
    Random rng(hashOf(lot.seed, 710));
    const Surfaces& s = surfaces();
    Look look;
    look.skin = Skin::Shingle;
    // Most are silvered or stained cedar; one in three is painted.
    const int stain = rng.chance(0.65f) ? int(rng.next() % 3) : 3 + int(rng.next() % 3);
    look.wall = kStains[stain];
    look.wallTex = s.plaster; // (the shingle courses carry the texture)
    look.trim = {0.95f, 0.95f, 0.93f};
    look.door = rng.chance(0.5f) ? glm::vec3(0.2f, 0.3f, 0.42f) : glm::vec3(0.75f, 0.32f, 0.26f);
    look.shutters = false;
    const glm::vec3 roof = pickOf(rng, kRoofs) * 2.0f;

    const int front = frontOf(block, lot);
    const glm::vec2 out = outward(front);
    const float pilings = rng.range(2.5f, 2.9f); // parking under the house, above the surge
    Body b;
    b.front = front;
    b.floors = 2;
    b.storey = 2.8f;
    b.floorY = baseY + pilings;
    const float inset = 1.3f;
    glm::vec2 lo{lot.x0 + inset, lot.z0 + inset}, hi{lot.x1 - inset, lot.z1 - inset};
    // Decks on the street side, both floors.
    const float deck = 2.2f;
    glm::vec2 dlo = lo, dhi = hi;
    switch (front) {
    case 0: lo.y += deck; dhi.y = lo.y; break;
    case 1: hi.y -= deck; dlo.y = hi.y; break;
    case 2: lo.x += deck; dhi.x = lo.x; break;
    default: hi.x -= deck; dlo.x = hi.x; break;
    }
    b.lo = lo;
    b.hi = hi;
    const float eave = b.floorY + 2.0f * b.storey;
    if (shell) {
        *shell = {b.lo, b.hi, b.floorY, b.storey, b.floors, look.wall, roof, look.wallTex, true};
        return;
    }
    if (far) {
        mb.texture = look.wallTex;
        mb.box({lo.x, b.floorY, lo.y}, {hi.x, eave, hi.y}, look.wall, Material::Plain);
        for (float x : {lo.x + 0.3f, hi.x - 0.3f})
            for (float z : {lo.y + 0.3f, hi.y - 0.3f})
                post(mb, {x, z}, baseY, b.floorY, 0.15f, {0.55f, 0.5f, 0.44f});
        hipRoof(mb, lo, hi, eave, 0.42f, roof, s.asphalt, look, false);
        return;
    }
    yard(mb, lot, baseY, true);
    // Pilings on a grid, cross-braced, the floor's beams on top.
    mb.texture = s.wood;
    const glm::vec3 timber{0.55f, 0.50f, 0.44f};
    const int nx = std::max(2, int((std::max(hi.x, dhi.x) - std::min(lo.x, dlo.x)) / 2.4f) + 1);
    const int nz = std::max(2, int((std::max(hi.y, dhi.y) - std::min(lo.y, dlo.y)) / 2.4f) + 1);
    const glm::vec2 alo = glm::min(lo, dlo), ahi = glm::max(hi, dhi);
    for (int i = 0; i < nx; ++i)
        for (int j = 0; j < nz; ++j) {
            const glm::vec2 p = glm::mix(alo + 0.15f, ahi - 0.15f, glm::vec2(float(i) / float(nx - 1), float(j) / float(nz - 1)));
            post(mb, p, baseY - 0.5f, b.floorY - 0.3f, 0.13f, jitter(rng, timber, 0.06f));
        }
    // X-braces along the long sides.
    for (int j : {0, nz - 1})
        for (int i = 0; i + 1 < nx; ++i) {
            const glm::vec2 p0 = glm::mix(alo + 0.15f, ahi - 0.15f, glm::vec2(float(i) / float(nx - 1), float(j) / float(nz - 1)));
            const glm::vec2 p1 = glm::mix(alo + 0.15f, ahi - 0.15f, glm::vec2(float(i + 1) / float(nx - 1), float(j) / float(nz - 1)));
            const float y0 = baseY + 0.5f, y1 = b.floorY - 0.4f;
            const glm::vec3 n(0, 0, j == 0 ? -0.14f : 0.14f);
            mb.quad(glm::vec3(p0.x, y0, p0.y) + n, glm::vec3(p0.x + 0.1f, y0, p0.y) + n, glm::vec3(p1.x, y1, p1.y) + n,
                    glm::vec3(p1.x - 0.1f, y1, p1.y) + n, timber * 0.9f, Material::Plain);
        }
    mb.box({alo.x, b.floorY - 0.3f, alo.y}, {ahi.x, b.floorY, ahi.y}, timber * 0.8f, Material::Plain);
    // Under the house: a slab to park on, an outdoor shower stall.
    mb.texture = s.concrete;
    mb.quadXZ(lo.x, lo.y, hi.x, hi.y, baseY + 0.06f, {0.8f, 0.79f, 0.76f}, Material::Concrete);
    mb.texture = s.wood;
    {
        const glm::vec2 c = hi - glm::vec2(0.9f);
        mb.box({c.x - 0.6f, baseY, c.y - 0.6f}, {c.x + 0.6f, baseY + 1.9f, c.y - 0.55f}, timber, Material::Plain);
        mb.box({c.x - 0.6f, baseY, c.y - 0.6f}, {c.x - 0.55f, baseY + 1.9f, c.y + 0.6f}, timber, Material::Plain);
    }
    mb.texture = -1;
    bodyWalls(mb, b, look, lot.seed, true, 0.3f);
    // Decks on both floors with railings, posts up to the roof.
    mb.texture = s.wood;
    for (int f = 0; f < 2; ++f) {
        const float y = b.floorY + float(f) * b.storey;
        mb.box({dlo.x, y - 0.18f, dlo.y}, {dhi.x, y, dhi.y}, timber * 1.05f, Material::Plain);
        glm::vec2 e0, e1;
        switch (front) {
        case 0: e0 = {dlo.x, dlo.y}; e1 = {dhi.x, dlo.y}; break;
        case 1: e0 = {dlo.x, dhi.y}; e1 = {dhi.x, dhi.y}; break;
        case 2: e0 = {dlo.x, dlo.y}; e1 = {dlo.x, dhi.y}; break;
        default: e0 = {dhi.x, dlo.y}; e1 = {dhi.x, dhi.y}; break;
        }
        const glm::vec2 in = -out * 0.08f;
        railing(mb, glm::vec3(e0.x + in.x, y, e0.y + in.y), glm::vec3(e1.x + in.x, y, e1.y + in.y), 1.05f, look.trim, true);
        // The deck's two short ends.
        const glm::vec2 back = -out * deck;
        railing(mb, glm::vec3(e0.x, y, e0.y), glm::vec3(e0.x + back.x, y, e0.y + back.y), 1.05f, look.trim, true);
        railing(mb, glm::vec3(e1.x, y, e1.y), glm::vec3(e1.x + back.x, y, e1.y + back.y), 1.05f, look.trim, true);
        for (glm::vec2 p : {e0, e1, (e0 + e1) * 0.5f})
            post(mb, p - out * 0.1f + glm::normalize(e1 - e0) * (p == e0 ? 0.1f : p == e1 ? -0.1f : 0.0f), y, y + b.storey, 0.08f, look.trim);
    }
    // The outside stair: from the yard up the deck's side to the first floor.
    {
        const glm::vec2 side = glm::normalize(glm::vec2(-out.y, out.x));
        glm::vec2 foot;
        switch (front) {
        case 0: foot = {dlo.x, dlo.y + deck * 0.5f}; break;
        case 1: foot = {dhi.x, dhi.y - deck * 0.5f}; break;
        case 2: foot = {dlo.x + deck * 0.5f, dhi.y}; break;
        default: foot = {dhi.x - deck * 0.5f, dlo.y}; break;
        }
        (void)foot;
        glm::vec2 top = (front == 0 || front == 3) ? glm::vec2(dlo.x, dlo.y) : glm::vec2(dhi.x, dhi.y);
        top += -out * (deck * 0.5f);
        steps(mb, top + side * 0.0f, out * 0.0f + (front == 0 || front == 3 ? -side : side) * -1.0f, 1.0f, b.floorY, baseY, timber * 1.05f);
    }
    mb.texture = -1;
    const float top = hipRoof(mb, lo, hi, eave, rng.range(0.38f, 0.48f), roof, s.asphalt, look, true);
    if (rng.chance(0.45f)) {
        // A crow's nest: a glassed lookout on the ridge with a little hip roof.
        const glm::vec2 c = (lo + hi) * 0.5f;
        const glm::vec2 l = c - 1.1f, h = c + 1.1f;
        Body nest;
        nest.lo = l;
        nest.hi = h;
        nest.floorY = top - 0.4f;
        nest.storey = 1.9f;
        nest.floors = 1;
        nest.front = front;
        Look glassy = look;
        mb.texture = look.wallTex;
        const auto walls = wallsOf(l, h, nest.floorY);
        for (int i = 0; i < 4; ++i) {
            const Wall& w = walls[size_t(i)];
            siding(mb, w, 0.0f, 0.75f, {}, glassy, hashOf(lot.seed, 720, i), true);
            window(mb, w, 0.15f, w.len - 0.15f, 0.8f, 1.75f, glassy, hashOf(lot.seed, 721, i), true);
            siding(mb, w, 1.75f, 1.9f, {}, glassy, hashOf(lot.seed, 722, i), true);
        }
        hipRoof(mb, l, h, nest.floorY + 1.9f, 0.5f, roof, s.asphalt, look, true);
    }
}

void damFineCottage(MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far, CoastShell* shell = nullptr)
{
    static const glm::vec3 kDoors[] = {{0.72f, 0.16f, 0.14f}, {0.14f, 0.24f, 0.46f}, {0.18f, 0.40f, 0.26f}, {0.92f, 0.74f, 0.2f}, {0.10f, 0.10f, 0.11f}};
    Random rng(hashOf(lot.seed, 730));
    const Surfaces& s = surfaces();
    const int front = frontOf(block, lot);
    const glm::vec2 out = outward(front);
    const float lw = lot.x1 - lot.x0, ld = lot.z1 - lot.z0;
    const bool shanty = std::min(lw, ld) < 9.0f || rng.chance(0.16f);
    Look look;
    look.trim = {0.94f, 0.94f, 0.92f};
    look.door = pickOf(rng, kDoors);
    if (shanty) {
        // A fish shanty: board-and-batten, barn red or weathered grey, a shed roof.
        look.skin = Skin::Batten;
        look.wall = rng.chance(0.55f) ? glm::vec3(0.66f, 0.24f, 0.19f) : glm::vec3(0.6f, 0.58f, 0.55f);
        look.wallTex = s.plaster;
    } else {
        look.skin = Skin::Shingle;
        look.wall = jitter(rng, {0.66f, 0.64f, 0.61f}, 0.06f); // silvered cedar shingles
        look.wallTex = s.plaster;
    }
    const glm::vec3 roof = (rng.chance(0.5f) ? glm::vec3(0.27f, 0.27f, 0.29f) : glm::vec3(0.36f, 0.30f, 0.26f)) * 2.0f;
    Body b;
    b.front = front;
    b.storey = shanty ? 2.7f : 2.6f;
    b.floors = (!shanty && rng.chance(0.35f)) ? 2 : 1;
    b.floorY = baseY + (shanty ? 0.15f : 0.45f);
    const float inset = shanty ? 2.0f : 1.6f;
    glm::vec2 lo{lot.x0 + inset, lot.z0 + inset}, hi{lot.x1 - inset, lot.z1 - inset};
    if (shanty) {
        // Smaller than the lot: room for the gear outside.
        const glm::vec2 c = (lo + hi) * 0.5f;
        const glm::vec2 half = glm::min((hi - lo) * 0.5f, glm::vec2(3.2f, 2.6f));
        lo = c - half;
        hi = c + half;
    }
    b.lo = lo;
    b.hi = hi;
    const float eave = b.floorY + float(b.floors) * b.storey;
    const bool alongX = (hi.x - lo.x) >= (hi.y - lo.y);
    if (shell) {
        *shell = {b.lo, b.hi, b.floorY, b.storey, b.floors, look.wall, roof, look.wallTex, true};
        return;
    }
    if (far) {
        mb.texture = look.wallTex;
        mb.box({lo.x, baseY, lo.y}, {hi.x, eave, hi.y}, look.wall, Material::Plain);
        gableRoof(mb, lo, hi, eave, shanty ? 0.4f : 0.78f, alongX, roof, s.asphalt, false, look, false);
        return;
    }
    yard(mb, lot, baseY, false);
    // A fieldstone foundation.
    mb.texture = s.rock;
    mb.box({lo.x - 0.05f, baseY, lo.y - 0.05f}, {hi.x + 0.05f, b.floorY, hi.y + 0.05f}, {0.7f, 0.68f, 0.64f}, Material::Plain);
    mb.texture = -1;
    bodyWalls(mb, b, look, lot.seed, true, shanty ? 0.35f : 0.5f);
    const float top = gableRoof(mb, lo, hi, eave, shanty ? rng.range(0.35f, 0.45f) : rng.range(0.72f, 0.85f), alongX, roof, s.asphalt, false, look, true);
    if (!shanty) {
        // A brick chimney through the ridge, and a stoop with two steps.
        mb.texture = s.brickRed;
        const glm::vec2 c = alongX ? glm::vec2(glm::mix(lo.x, hi.x, 0.75f), (lo.y + hi.y) * 0.5f) : glm::vec2((lo.x + hi.x) * 0.5f, glm::mix(lo.y, hi.y, 0.75f));
        mb.box({c.x - 0.35f, top - 1.2f, c.y - 0.35f}, {c.x + 0.35f, top + 0.9f, c.y + 0.35f}, glm::vec3(1.0f), Material::Plain);
        mb.texture = s.concrete;
        mb.box({c.x - 0.4f, top + 0.9f, c.y - 0.4f}, {c.x + 0.4f, top + 0.98f, c.y + 0.4f}, {0.7f, 0.7f, 0.68f}, Material::Plain);
        mb.texture = s.rock;
        const glm::vec2 m = (lo + hi) * 0.5f;
        glm::vec2 d = m;
        switch (front) {
        case 0: d.y = lo.y; break;
        case 1: d.y = hi.y; break;
        case 2: d.x = lo.x; break;
        default: d.x = hi.x; break;
        }
        steps(mb, d + out * 0.05f, out, 1.4f, b.floorY, baseY, {0.68f, 0.66f, 0.62f});
        mb.texture = -1;
        // Window boxes of geraniums under the front windows.
        const auto walls = wallsOf(lo, hi, b.floorY);
        const Wall& w = walls[size_t(front)];
        const int n = std::max(1, int((w.len - 0.8f) / 2.3f));
        const float step = w.len / float(n);
        for (int k = 0; k < n; ++k) {
            const float c2 = step * (float(k) + 0.5f);
            if (std::abs(c2 - w.len * 0.5f) < step * 0.51f)
                continue;
            mb.texture = s.wood;
            w.box(mb, c2 - 0.55f, c2 + 0.55f, 0.55f, 0.78f, 0.05f, 0.3f, look.trim, Material::Plain);
            mb.texture = -1;
            Random fl(hashOf(lot.seed, 731, k));
            for (int q = 0; q < 9; ++q) {
                const glm::vec3 p = w.at(c2 - 0.45f + 0.11f * float(q), 0.85f + fl.range(-0.03f, 0.05f), 0.18f);
                mb.box(p - glm::vec3(0.06f), p + glm::vec3(0.06f), q % 3 == 0 ? glm::vec3(0.2f, 0.45f, 0.18f) : glm::vec3(0.85f, 0.12f, 0.15f),
                       Material::Foliage);
            }
        }
    } else {
        // Shanty gear: buoys hung on the wall, traps stacked, a coil of line.
        const auto walls = wallsOf(lo, hi, b.floorY);
        const Wall& w = walls[size_t(front)];
        static const glm::vec3 kBuoy[] = {{0.95f, 0.45f, 0.1f}, {0.9f, 0.85f, 0.2f}, {0.85f, 0.15f, 0.12f}, {0.2f, 0.5f, 0.8f}, {0.95f, 0.95f, 0.92f}};
        for (int k = 0; k < 7; ++k) {
            const float u = 0.5f + (w.len - 1.0f) * float(k) / 6.0f;
            if (std::abs(u - w.len * 0.35f) < 0.7f)
                continue; // the door
            const glm::vec3 c = pickOf(rng, kBuoy);
            const glm::vec3 p = w.at(u, 1.6f + rng.range(-0.3f, 0.3f), 0.16f);
            mb.ellipsoid(p, {0.13f, 0.22f, 0.13f}, c, Material::Plain, 10, 8);
            mb.box(p - glm::vec3(0.12f, 0.06f, 0.12f), p + glm::vec3(0.12f, 0.0f, 0.12f) - glm::vec3(0, 0.02f, 0), c * 0.4f + 0.55f, Material::Plain);
            mb.box(p + glm::vec3(-0.01f, 0.2f, -0.01f), p + glm::vec3(0.01f, 0.55f, 0.01f), {0.1f, 0.1f, 0.1f}, Material::Plain);
        }
        // Traps: wire boxes, yellow and green, stacked by the door.
        const glm::vec2 side(-out.y, out.x);
        const glm::vec3 base = w.at(w.len * 0.7f, 0.0f, 0.8f);
        for (int k = 0; k < 6; ++k) {
            const int col = k % 3, row = k / 3;
            const glm::vec3 p = base + glm::vec3(side.x, 0, side.y) * (float(col) * 1.0f) + glm::vec3(0, float(row) * 0.5f + (baseY - b.floorY), 0);
            const glm::vec3 c = rng.chance(0.5f) ? glm::vec3(0.85f, 0.75f, 0.15f) : glm::vec3(0.2f, 0.42f, 0.22f);
            mb.box(p - glm::vec3(0.45f, 0.0f, 0.3f), p + glm::vec3(0.45f, 0.48f, 0.3f), c, Material::Plain);
            mb.box(p - glm::vec3(0.47f, 0.0f, 0.32f), p + glm::vec3(0.47f, 0.04f, 0.32f), c * 0.6f, Material::Plain);
        }
        const glm::vec3 coil = w.at(w.len * 0.15f, 0.0f, 1.0f) + glm::vec3(0, baseY - b.floorY, 0);
        mb.cylinder(coil, 0.45f, 0.18f, {0.75f, 0.68f, 0.5f}, Material::Plain, 14);
        mb.cylinder(coil + glm::vec3(0, 0.18f, 0), 0.25f, 0.02f, {0.35f, 0.32f, 0.26f}, Material::Plain, 12);
    }
    (void)top;
}

} // namespace

void coastHouse(MeshBuilder& mb, const BlockPlan& block, const Lot& lot, float baseY, bool far)
{
    switch (block.coastTown) {
    case CoastTown::Deadbolt: deadboltCottage(mb, block, lot, baseY, far); break;
    case CoastTown::KittySquawk: kittySquawkBeachHouse(mb, block, lot, baseY, far); break;
    case CoastTown::DamFine: damFineCottage(mb, block, lot, baseY, far); break;
    default: break;
    }
    mb.texture = -1;
}

CoastShell coastShell(const BlockPlan& block, const Lot& lot, float baseY)
{
    CoastShell shell;
    MeshBuilder unused;
    switch (block.coastTown) {
    case CoastTown::Deadbolt: deadboltCottage(unused, block, lot, baseY, true, &shell); break;
    case CoastTown::KittySquawk: kittySquawkBeachHouse(unused, block, lot, baseY, true, &shell); break;
    case CoastTown::DamFine: damFineCottage(unused, block, lot, baseY, true, &shell); break;
    default: break;
    }
    return shell;
}

} // namespace sandbox::coast
