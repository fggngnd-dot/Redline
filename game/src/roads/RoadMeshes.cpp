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
    bool raised, carved, sunk;
    float street;
};

End endOf(const RouteSample& s, float yOffset)
{
    return {s.p, glm::vec2(-s.dir.y, s.dir.x), s.deck + yOffset, s.groundLo, s.s, s.raised, s.carved, s.sunk, s.street};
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

// A wall from offset o0 to o1 across the road, its foot at y0 and its top at
// y1 at each end (the inner face toward the road, the top; the outer face
// too when `outer`).
void wallBetween(MeshBuilder& mb, const End& a, const End& b, float o0, float o1, float y0a, float y0b, float y1a,
                 float y1b, bool outer)
{
    const glm::vec3 col = kConcrete;
    const glm::vec3 out{a.side.x, 0, a.side.y};
    const float sgn = o0 + o1 < 0.0f ? -1.0f : 1.0f; // which side of the road
    const float inner = sgn > 0.0f ? o0 : o1, outerO = sgn > 0.0f ? o1 : o0;
    face(mb, at(a, inner, y0a), at(b, inner, y0b), at(b, inner, y1b), at(a, inner, y1a), -out * sgn, col, Material::Concrete);
    face(mb, at(a, o0, y1a), at(b, o0, y1b), at(b, o1, y1b), at(a, o1, y1a), {0, 1, 0}, col, Material::Concrete);
    if (outer)
        face(mb, at(a, outerO, y0a), at(b, outerO, y0b), at(b, outerO, y1b), at(a, outerO, y1a), out * sgn, col,
             Material::Concrete);
}

// Another route's pavement right beside this edge (a ramp alongside, or the
// route a ramp runs beside): its height there, or false.
bool besideEdge(const RoadNetwork& net, int self, const End& e, float edge, float* deck)
{
    const RoadNetwork::Edge n = net.nearestEdge(e.p + e.side * edge, self);
    if (n.route < 0 || n.distance > 0.8f)
        return false;
    *deck = n.deck;
    return true;
}

void segment(MeshBuilder& mb, const World& w, const Route& r, int self, const Layout& L, const End& a, const End& b,
             size_t k, int layer, bool forCollision)
{
    const Surfaces& sf = surfaces();
    const RoadNetwork& net = w.roads();
    const float hw = r.halfWidth;
    const bool far = layer == 2;
    const bool raised = a.raised || b.raised;
    const bool sunk = !raised && (a.sunk || b.sunk);
    const bool ramp = r.spec.kind == RouteKind::Ramp;
    const bool flatCity = !raised && !sunk && !a.carved && w.districtAt(a.p) != nullptr;
    // What's beside each edge: another route's pavement (and its height).
    float sideDeck[2][2] = {{0, 0}, {0, 0}};
    bool beside[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
        const float sgn = i == 0 ? -1.0f : 1.0f;
        beside[i] = besideEdge(net, self, a, sgn * (hw + 0.5f), &sideDeck[i][0]) &&
                    besideEdge(net, self, b, sgn * (hw + 0.5f), &sideDeck[i][1]);
    }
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
    } else if (sunk) {
        // A city trench: retaining walls up to the street, a parapet along
        // their tops (gapped where a street crosses over), and a cap of
        // pavement and grass at street level beside them, over the dug-out
        // ground (RoadNetwork::carve). Beside another route's pavement the
        // wall is only a divider up to a barrier's height above the higher one.
        mb.texture = sf.concrete;
        for (int i = 0; i < 2; ++i) {
            const float sgn = i == 0 ? -1.0f : 1.0f;
            if (beside[i]) {
                if (sideDeck[i][0] > a.deck + 0.6f || sideDeck[i][1] > b.deck + 0.6f)
                    wallBetween(mb, a, b, sgn * (hw - 0.3f), sgn * (hw + 0.3f), a.deck - 0.3f, b.deck - 0.3f,
                                std::min(a.street, std::max(a.deck, sideDeck[i][0]) + 1.05f),
                                std::min(b.street, std::max(b.deck, sideDeck[i][1]) + 1.05f), true);
                continue;
            }
            const float topA = a.street - 0.02f, topB = b.street - 0.02f;
            wallBetween(mb, a, b, sgn * hw, sgn * (hw + 0.6f), a.deck - 0.3f, b.deck - 0.3f, topA, topB, false);
            if (!far) {
                const glm::vec2 ma = a.p + a.side * (sgn * (hw + 0.3f)), mbp = b.p + b.side * (sgn * (hw + 0.3f));
                using Over = RoadNetwork::Over;
                auto open = [&](glm::vec2 q) { return net.inStreetStrip(q) && net.streetOverTrench(q) != Over::Cut; };
                if (!open(ma) && !open(mbp) && !open((ma + mbp) * 0.5f))
                    wallBetween(mb, a, b, sgn * (hw + 0.15f), sgn * (hw + 0.45f), topA, topB, topA + 1.1f, topB + 1.1f, true);
            }
            // The cap, in 2 m strips, where this trench is the nearest route and no street or block covers it.
            const float step = far ? 4.0f : 2.0f;
            for (float o = hw + 0.6f; o < hw + 0.6f + 32.0f; o += step) {
                const float o1 = o + step;
                const glm::vec2 c = (a.p + b.p) * 0.5f + (a.side + b.side) * 0.5f * (sgn * (o + o1) * 0.5f);
                if (net.inStreetStrip(c))
                    continue;
                const BlockKind kind = w.blockKind(w.blockX(c.x), w.blockZ(c.y));
                if (kind == BlockKind::Urban || kind == BlockKind::Park || kind == BlockKind::Landmark ||
                    kind == BlockKind::Water || kind == BlockKind::River)
                    continue;
                const RoadNetwork::Edge owner = net.nearestEdge(c);
                // (Beside a ramp climbing out at street level, this trench's dig reaches under it: cap that too.)
                if ((owner.route != self && owner.sunk) || owner.distance < 0.55f)
                    continue;
                const float ya = std::min(a.street, 0.0f) - 0.03f, yb = std::min(b.street, 0.0f) - 0.03f;
                const bool path = o < hw + 3.0f;
                mb.texture = path ? sf.sidewalk : sf.grass;
                face(mb, at(a, sgn * o, ya), at(b, sgn * o, yb), at(b, sgn * o1, yb), at(a, sgn * o1, ya), {0, 1, 0},
                     path ? glm::vec3(0.8f) : glm::vec3(0.5f, 1.0f, 0.4f), path ? Material::Concrete : Material::Foliage);
            }
            mb.texture = sf.concrete;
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
    if (r.spec.kind != RouteKind::Highway && !ramp && !flatCity && !nearJunction)
        wall(mb, a, b, 0.0f, 0.3f, 0.85f);
    if (raised)
        for (int i = 0; i < 2; ++i) {
            const float sgn = i == 0 ? -1.0f : 1.0f;
            if (!beside[i]) {
                wall(mb, a, b, sgn * (hw - 0.3f), 0.25f, 1.05f);
            } else if (sideDeck[i][0] > a.deck + 0.6f || sideDeck[i][1] > b.deck + 0.6f) {
                // A ramp alongside, higher up: a wall up to its barrier.
                wallBetween(mb, a, b, sgn * (hw - 0.55f), sgn * (hw - 0.05f), a.deck, b.deck,
                            std::max(a.deck, sideDeck[i][0]) + 1.05f, std::max(b.deck, sideDeck[i][1]) + 1.05f, true);
            } else if (sideDeck[i][0] < a.deck - 0.6f || sideDeck[i][1] < b.deck - 0.6f) {
                wall(mb, a, b, sgn * (hw - 0.3f), 0.25f, 1.05f);
            }
            // About level with it: open, so cars can move across.
        }
    mb.texture = -1;

    if (forCollision || layer != 0)
        return;
    // Where it crosses a town street at grade (a neighbour state's river street, its highways into
    // town), the crossing is the street's: no route paint across it, so it reads as a junction.
    if (w.neighbourState() && net.inStreetStrip((a.p + b.p) * 0.5f))
        return;
    // Paint: edge lines, lane lines (dashed: every other segment), the
    // double yellow down the middle where there's no wall.
    if (ramp) {
        // One lane: a yellow edge line on the left, white on the right.
        paint(mb, a, b, -hw + 0.6f - 0.08f, -hw + 0.6f + 0.08f, kYellow);
        paint(mb, a, b, hw - 0.6f - 0.1f, hw - 0.6f + 0.1f, kWhite);
        return;
    }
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
        // From afar every other sample will do, except on an avenue through the blocks, whose
        // surface steps up over each block's paving between the streets.
        const bool coarse = layer == 2 && !r.spec.throughBlocks;
        if (coarse && sr.k % 2 == 1)
            continue;
        const size_t k1 = std::min(r.samples.size() - 1, size_t(sr.k) + (coarse ? 2 : 1));
        // Routes meeting at an interchange sit a hair apart so they don't flicker.
        const float lift = 0.012f * float(sr.route % 4);
        const End a = endOf(r.samples[sr.k], lift), b = endOf(r.samples[k1], lift);
        segment(mb, world, r, int(sr.route), layoutFor(r), a, b, sr.k, layer, forCollision);
    }
    mb.texture = savedTexture;
}

} // namespace sandbox::roads
