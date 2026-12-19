#include "RoadMeshes.h"
#include "RoadNetwork.h"
#include "../GroundMeshes.h"
#include "../Island.h"
#include "../Surfaces.h"
#include "../World.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::roads {

using redline::Material;
using redline::MeshBuilder;

namespace {

const glm::vec3 kWhite{0.86f, 0.86f, 0.84f};
const glm::vec3 kYellow{0.86f, 0.68f, 0.18f};
const glm::vec3 kConcrete{0.72f, 0.71f, 0.68f};
const glm::vec3 kBank{0.42f, 0.44f, 0.36f};
constexpr float kLaneW = 3.65f;

// A quad facing `want` (whichever way round the corners come).
void face(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 want, glm::vec3 col, Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), want) < 0.0f)
        mb.quad(d, c, b, a, col, m);
    else
        mb.quad(a, b, c, d, col, m);
}

struct Layout {
    int lanes = 1;
    float median = 0.0f;   // half the median (centre line to the inner shoulder)
    float inner = 0.0f;    // the inner shoulder
    float laneW = 3.6f;
};

Layout layoutFor(const Route& r)
{
    Layout l;
    l.lanes = std::max(1, r.spec.lanesEachWay);
    if (r.spec.kind == RouteKind::Highway) {
        l.laneW = 3.6f;
        return l;
    }
    l.laneW = kLaneW;
    l.inner = 1.2f;
    l.median = std::max(0.4f, r.halfWidth - 3.0f - l.inner - float(l.lanes) * l.laneW);
    return l;
}

struct End {
    glm::vec2 p, side; // centre and unit vector to the right
    float deck, groundLo, s;
    bool raised, carved;
};

End endOf(const RouteSample& s, float yOffset)
{
    return {s.p, glm::vec2(-s.dir.y, s.dir.x), s.deck + yOffset, s.groundLo, s.s, s.raised, s.carved};
}

glm::vec3 at(const End& e, float offset, float y) { return {e.p.x + e.side.x * offset, y, e.p.y + e.side.y * offset}; }

// A strip of paint from offset o0 to o1 across the road, between two ends.
void paint(MeshBuilder& mb, const End& a, const End& b, float o0, float o1, glm::vec3 col)
{
    face(mb, at(a, o0, a.deck + 0.02f), at(b, o0, b.deck + 0.02f), at(b, o1, b.deck + 0.02f), at(a, o1, a.deck + 0.02f),
         {0, 1, 0}, col, Material::Plain);
}

// A wall along the road at `offset` (jersey barrier / median wall).
void wall(MeshBuilder& mb, const End& a, const End& b, float offset, float half, float height)
{
    const glm::vec3 col = kConcrete;
    const glm::vec3 a0 = at(a, offset - half, a.deck), a1 = at(a, offset + half, a.deck);
    const glm::vec3 b0 = at(b, offset - half, b.deck), b1 = at(b, offset + half, b.deck);
    const glm::vec3 up{0, height, 0};
    const glm::vec3 out0{a.side.x, 0, a.side.y};
    face(mb, a0 + up, b0 + up, b1 + up, a1 + up, {0, 1, 0}, col, Material::Concrete);
    face(mb, a0, b0, b0 + up, a0 + up, -out0, col, Material::Concrete);
    face(mb, a1, b1, b1 + up, a1 + up, out0, col, Material::Concrete);
}

void segment(MeshBuilder& mb, const World& w, const Route& r, const Layout& L, const End& a, const End& b, size_t k,
             int layer, bool forCollision)
{
    const Surfaces& sf = surfaces();
    const float hw = r.halfWidth;
    const bool far = layer == 2;
    const bool raised = a.raised || b.raised;
    const bool flatCity = !raised && !a.carved && w.districtAt(a.p) != nullptr;
    const glm::vec3 up{0, 1, 0};

    // The pavement: flat across, the outer metre sloping down to the ground
    // in the flat city so you can drive on and off it anywhere.
    mb.texture = sf.asphalt;
    if (flatCity) {
        const float edge = 2.0f, drop = 0.18f;
        face(mb, at(a, -hw + edge, a.deck), at(b, -hw + edge, b.deck), at(b, hw - edge, b.deck), at(a, hw - edge, a.deck), up,
             glm::vec3(0.62f), Material::Asphalt);
        face(mb, at(a, -hw, a.deck - drop), at(b, -hw, b.deck - drop), at(b, -hw + edge, b.deck), at(a, -hw + edge, a.deck), up,
             glm::vec3(0.62f), Material::Asphalt);
        face(mb, at(a, hw - edge, a.deck), at(b, hw - edge, b.deck), at(b, hw, b.deck - drop), at(a, hw, a.deck - drop), up,
             glm::vec3(0.62f), Material::Asphalt);
    } else {
        face(mb, at(a, -hw, a.deck), at(b, -hw, b.deck), at(b, hw, b.deck), at(a, hw, a.deck), up, glm::vec3(0.6f),
             Material::Asphalt);
    }
    mb.texture = -1;

    // Under it: a slab with piers on viaducts and bridges, banked sides otherwise.
    if (raised) {
        const float t = 1.4f;
        mb.texture = sf.concrete;
        face(mb, at(a, -hw, a.deck - t), at(b, -hw, b.deck - t), at(b, hw, b.deck - t), at(a, hw, a.deck - t), -up, kConcrete,
             Material::Concrete);
        for (float sgn : {-1.0f, 1.0f}) {
            const glm::vec3 out{a.side.x * sgn, 0, a.side.y * sgn};
            face(mb, at(a, sgn * hw, a.deck - t), at(b, sgn * hw, b.deck - t), at(b, sgn * hw, b.deck), at(a, sgn * hw, a.deck),
                 out, kConcrete, Material::Concrete);
        }
        if (k % 5 == 0) {
            const float g = std::min(groundAt(w, a.p), a.groundLo);
            const float foot = g < kWaterLevel ? g - 1.0f : g - 0.5f;
            const float top = a.deck - t;
            if (top - foot > 0.5f) {
                const int cols = hw > 12.0f ? 3 : hw > 7.0f ? 2 : 1;
                for (int c = 0; c < cols; ++c) {
                    const float o = cols == 1 ? 0.0f : -hw * 0.6f + 1.2f * hw * float(c) / float(cols - 1);
                    const glm::vec2 q = a.p + a.side * o;
                    const float h = far ? 1.4f : 0.9f;
                    mb.box({q.x - h, foot, q.y - h}, {q.x + h, top, q.y + h}, kConcrete, Material::Concrete);
                }
            }
        }
        mb.texture = -1;
    } else if (!flatCity) {
        // Banks down to the ground at each edge (hidden where the ground is higher).
        mb.texture = sf.concrete;
        for (float sgn : {-1.0f, 1.0f}) {
            const glm::vec3 out{a.side.x * sgn, 0, a.side.y * sgn};
            const float ga = groundAt(w, a.p + a.side * (sgn * (hw + 2.5f)));
            const float gb = groundAt(w, b.p + b.side * (sgn * (hw + 2.5f)));
            if (a.deck - ga < 0.05f && b.deck - gb < 0.05f)
                continue;
            face(mb, at(a, sgn * (hw + 2.5f), std::min(ga, a.deck) - 0.4f), at(b, sgn * (hw + 2.5f), std::min(gb, b.deck) - 0.4f),
                 at(b, sgn * hw, b.deck), at(a, sgn * hw, a.deck), glm::vec3(out.x, 0.6f, out.z), kBank, Material::Concrete);
        }
        mb.texture = -1;
    }

    if (far)
        return;

    // Walls: down the middle of a divided road (not in the flat city, where
    // streets cross it), and along both edges up on a viaduct.
    mb.texture = sf.concrete;
    bool nearJunction = false;
    for (const Interchange& x : w.roads().interchanges())
        nearJunction = nearJunction || glm::distance(x.at, a.p) < 90.0f;
    if (r.spec.kind != RouteKind::Highway && !flatCity && !nearJunction)
        wall(mb, a, b, 0.0f, 0.3f, 0.85f);
    if (raised)
        for (float sgn : {-1.0f, 1.0f})
            wall(mb, a, b, sgn * (hw - 0.3f), 0.25f, 1.05f);
    mb.texture = -1;

    if (forCollision || layer != 0)
        return;
    // Paint: edge lines, lane lines (dashed: every other segment), the
    // double yellow down the middle where there's no wall.
    for (float sgn : {-1.0f, 1.0f}) {
        auto line = [&](float o, float w2, glm::vec3 col) { paint(mb, a, b, sgn * o - w2, sgn * o + w2, col); };
        const float in = L.median + L.inner;
        if (r.spec.kind == RouteKind::Highway)
            line(0.12f, 0.06f, kYellow);
        else if (flatCity)
            line(0.25f, 0.07f, kYellow);
        else
            line(in, 0.08f, kYellow);
        line(in + float(L.lanes) * L.laneW, 0.1f, kWhite);
        if (k % 2 == 0)
            for (int j = 1; j < L.lanes; ++j)
                line(in + float(j) * L.laneW, 0.07f, kWhite);
    }
}

} // namespace

void routeGeometry(MeshBuilder& mb, const World& world, int chunkX, int chunkZ, int layer, bool forCollision)
{
    const RoadNetwork& net = world.roads();
    const int per = world.settings().blocksPerChunk;
    std::vector<RoadNetwork::SegRef> segs;
    for (int dz = 0; dz < per; ++dz)
        for (int dx = 0; dx < per; ++dx)
            net.segmentsStartingIn(chunkX * per + dx, chunkZ * per + dz, segs);
    const int savedTexture = mb.texture;
    for (const RoadNetwork::SegRef& sr : segs) {
        const Route& r = net.routes()[sr.route];
        if (layer == 2 && sr.k % 2 == 1)
            continue;
        const size_t k1 = std::min(r.samples.size() - 1, size_t(sr.k) + (layer == 2 ? 2 : 1));
        // Routes meeting at an interchange sit a hair apart so they don't flicker.
        const float lift = 0.012f * float(sr.route % 4);
        const End a = endOf(r.samples[sr.k], lift), b = endOf(r.samples[k1], lift);
        segment(mb, world, r, layoutFor(r), a, b, sr.k, layer, forCollision);
    }
    mb.texture = savedTexture;
}

} // namespace sandbox::roads
