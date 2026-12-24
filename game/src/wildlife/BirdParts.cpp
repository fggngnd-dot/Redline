#include "BirdParts.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::wildlife {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

float fract(float x) { return x - std::floor(x); }
float smooth01(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
glm::vec3 clamp01(const glm::vec3& c) { return glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)); }

// The kind-by-kind plumage details the table doesn't carry.
struct Plumage {
    float scallop = 0.25f;     // pale/dark feather edges over the body
    float bodyBars = 0.0f;     // barring across the breast (owls, hawks' bellies)
    float spots = 0.0f;        // spotting (pheasants)
    float flightBars = 0.0f;   // bars across the flight feathers
    float tailBars = 0.0f;
    glm::vec3 coverts{0.0f}, secondaries{0.0f}, primaries{0.0f}, primaryTips{0.0f};
    glm::vec3 underCoverts{0.0f}, underFlight{0.0f};
    glm::vec3 tailTip{0.0f};
    float tailTipBand = 0.0f;  // how much of the tail's end is tailTip
    glm::vec3 trailingEdge{0.0f};
    float trailingEdgeShare = 0.0f; // white trailing edge (gulls), speculum edges (mallard)
    bool mirrors = false;      // white spots near the black wingtips (gulls)
    glm::vec3 spotColour{-1.0f}; // spots' colour (default: a darker shade)
    glm::vec3 covertRows[3] = {glm::vec3(-1.0f), glm::vec3(-1.0f), glm::vec3(-1.0f)}; // greater, median, lesser (-1: coverts)
    float carpal = 0.0f;       // a dark patch at the wrist below (ospreys)
};

Plumage plumageOf(const BirdInfo& b)
{
    Plumage p;
    p.coverts = b.wing;
    p.secondaries = glm::mix(b.wing, b.wingTip, 0.45f);
    p.primaries = b.wingTip;
    p.primaryTips = b.wingTip * 0.85f;
    p.underCoverts = glm::mix(b.wing, b.belly, 0.45f);
    p.underFlight = glm::mix(b.wingTip, b.belly, 0.3f);
    p.tailTip = b.tail;
    switch (b.kind) {
    case BirdKind::Crow:
        p.scallop = 0.12f;
        p.underFlight = b.wingTip * 1.3f;
        break;
    case BirdKind::Goose:
        p.scallop = 0.55f; // the pale-edged back feathers
        p.secondaries = b.wing * 0.6f;
        p.primaries = b.wingTip;
        p.underFlight = b.wing * 0.7f;
        break;
    case BirdKind::Hawk:
        p.scallop = 0.35f;
        p.bodyBars = 0.25f; // the belly band
        p.flightBars = 0.35f;
        p.underCoverts = glm::vec3(0.88f, 0.84f, 0.76f);
        p.underFlight = glm::vec3(0.82f, 0.8f, 0.76f);
        p.tailTip = glm::vec3(0.12f, 0.08f, 0.05f); // the dark band near a red tail's tip
        p.tailTipBand = 0.12f;
        break;
    case BirdKind::BaldEagle:
        p.scallop = 0.2f;
        p.underFlight = b.wing * 0.8f;
        break;
    case BirdKind::Vulture:
        // Dark above; below, the flight feathers silver against black coverts (the two-toned wing).
        p.secondaries = p.primaries = b.wing * 1.2f;
        p.primaryTips = b.wing;
        p.underCoverts = b.wing;
        p.underFlight = b.wingTip;
        p.scallop = 0.2f;
        break;
    case BirdKind::Mallard:
        // Grey-brown wings with the blue speculum, edged white, on the secondaries.
        p.coverts = glm::vec3(0.42f, 0.4f, 0.37f);
        p.secondaries = glm::vec3(0.12f, 0.2f, 0.62f);
        p.primaries = glm::vec3(0.38f, 0.36f, 0.33f);
        p.primaryTips = glm::vec3(0.3f, 0.28f, 0.26f);
        p.trailingEdge = glm::vec3(0.95f);
        p.trailingEdgeShare = 0.12f;
        p.underCoverts = glm::vec3(0.9f, 0.9f, 0.88f);
        p.underFlight = glm::vec3(0.6f, 0.6f, 0.58f);
        p.scallop = 0.3f;
        break;
    case BirdKind::Heron:
        p.secondaries = b.wingTip * 1.4f;
        p.scallop = 0.15f;
        break;
    case BirdKind::Crane:
        p.scallop = 0.4f;
        break;
    case BirdKind::Turkey:
        // Bronze body feathers tipped black; the flight feathers barred white.
        p.scallop = 0.75f;
        p.secondaries = glm::vec3(0.42f, 0.36f, 0.28f);
        p.primaries = glm::vec3(0.3f, 0.26f, 0.2f);
        p.flightBars = 0.75f;
        p.tailBars = 0.4f;
        p.tailTip = glm::vec3(0.75f, 0.62f, 0.45f);
        p.tailTipBand = 0.1f;
        break;
    case BirdKind::Pheasant:
        p.scallop = 0.45f;
        p.spots = 0.6f;
        p.flightBars = 0.5f;
        p.tailBars = 0.65f;
        break;
    case BirdKind::Owl:
        p.scallop = 0.25f;
        p.bodyBars = 0.55f;
        p.flightBars = 0.55f;
        p.tailBars = 0.5f;
        p.underCoverts = glm::vec3(0.7f, 0.6f, 0.45f);
        p.underFlight = glm::vec3(0.65f, 0.56f, 0.44f);
        break;
    case BirdKind::Gull:
        // Grey mantle, black wingtips with white "mirrors", a white trailing edge.
        p.scallop = 0.05f;
        p.secondaries = b.wing;
        p.primaries = b.wing;
        p.primaryTips = b.wingTip;
        p.trailingEdge = glm::vec3(0.97f);
        p.trailingEdgeShare = 0.14f;
        p.mirrors = true;
        p.underCoverts = glm::vec3(0.96f);
        p.underFlight = glm::vec3(0.88f, 0.89f, 0.9f);
        break;
    case BirdKind::Cardinal:
        p.scallop = 0.12f;
        break;
    case BirdKind::Condor:
        // The white panel across the secondaries' upper side.
        p.secondaries = b.wingTip;
        p.primaries = b.wing * 1.4f;
        p.primaryTips = b.wing;
        p.underFlight = b.wing * 1.6f;
        p.scallop = 0.15f;
        break;
    case BirdKind::Peafowl:
        p.scallop = 0.35f;
        p.flightBars = 0.3f;
        break;
    case BirdKind::Ostrich:
        p.secondaries = p.primaries = p.primaryTips = b.wingTip;
        p.scallop = 0.0f;
        break;
    case BirdKind::Robin:
        p.scallop = 0.15f;
        p.underCoverts = glm::vec3(0.72f, 0.42f, 0.2f);
        break;
    case BirdKind::BlueJay:
        // Bright blue, black-barred flight feathers and tail, white tips to the secondaries.
        p.scallop = 0.1f;
        p.flightBars = 0.7f;
        p.tailBars = 0.7f;
        p.trailingEdge = glm::vec3(0.96f);
        p.trailingEdgeShare = 0.16f;
        p.primaryTips = glm::vec3(0.12f, 0.2f, 0.45f);
        p.covertRows[0] = glm::vec3(0.3f, 0.5f, 0.88f);
        p.underFlight = glm::vec3(0.55f, 0.58f, 0.62f);
        p.tailTip = glm::vec3(0.96f);
        p.tailTipBand = 0.12f;
        break;
    case BirdKind::Chickadee:
        p.scallop = 0.08f;
        p.trailingEdge = glm::vec3(0.85f, 0.85f, 0.82f); // the pale edges on the wing
        p.trailingEdgeShare = 0.1f;
        break;
    case BirdKind::Blackbird:
        // The male's epaulets: scarlet lesser coverts over a buff-yellow bar.
        p.scallop = 0.05f;
        p.covertRows[0] = b.wing;
        p.covertRows[1] = glm::vec3(0.92f, 0.8f, 0.45f);
        p.covertRows[2] = glm::vec3(0.85f, 0.08f, 0.04f);
        p.underFlight = b.wing * 1.6f;
        break;
    case BirdKind::Loon:
        // The checkerboard back: white spots in rows on black.
        p.scallop = 0.0f;
        p.spots = 0.9f;
        p.spotColour = glm::vec3(0.92f, 0.92f, 0.9f);
        p.underCoverts = glm::vec3(0.92f);
        p.underFlight = glm::vec3(0.5f);
        break;
    case BirdKind::Egret:
        p.scallop = 0.0f;
        break;
    case BirdKind::Cormorant:
        p.scallop = 0.6f; // the bronzy, black-edged back feathers
        p.coverts = glm::vec3(0.22f, 0.18f, 0.12f);
        p.covertRows[0] = p.covertRows[1] = p.covertRows[2] = glm::vec3(0.22f, 0.18f, 0.12f);
        break;
    case BirdKind::Osprey:
        p.scallop = 0.25f;
        p.flightBars = 0.45f;
        p.tailBars = 0.45f;
        p.underCoverts = glm::vec3(0.93f, 0.92f, 0.9f);
        p.underFlight = glm::vec3(0.75f, 0.73f, 0.7f);
        p.carpal = 1.0f;
        break;
    case BirdKind::Kingfisher:
        p.scallop = 0.1f;
        p.spots = 0.35f; // the white spotting on the flight feathers shows on the coverts too
        p.spotColour = glm::vec3(0.9f, 0.92f, 0.95f);
        p.trailingEdge = glm::vec3(0.92f);
        p.trailingEdgeShare = 0.08f;
        p.tailBars = 0.5f;
        break;
    default:
        break;
    }
    return p;
}

// A vertex for hand-built geometry.
Vertex vtx(const glm::vec3& p, const glm::vec3& n, const glm::vec3& c)
{
    Vertex v{};
    v.position = p;
    v.normal = n;
    v.color = clamp01(c);
    v.material = float(Material::Plain);
    v.uv = glm::vec2(0.0f);
    v.layer = -1.0f;
    return v;
}

// A triangle wound to face along its vertices' normal.
void tri(MeshBuilder& mb, const Vertex& a, const Vertex& b, const Vertex& c)
{
    const glm::vec3 fn = glm::cross(b.position - a.position, c.position - a.position);
    const uint32_t ia = mb.vertex(a), ib = mb.vertex(b), ic = mb.vertex(c);
    if (glm::dot(fn, a.normal + b.normal + c.normal) >= 0.0f)
        mb.addTriangle(ia, ib, ic);
    else
        mb.addTriangle(ia, ic, ib);
}

// One feather (wildlife W9): a flat, slightly cupped vane on its shaft. Root at `root`,
// lying along `along`; the inner (trailing) vane on the `across` side, the narrow outer
// vane on the other; its upper side faces `up`. Both sides are built (the underside
// coloured `under`), so wings read right from below.
struct FeatherSpec {
    float length = 0.1f, width = 0.02f;
    float outer = 0.35f;    // share of the width in the outer vane
    float notch = 0.0f;     // emargination: the narrow "finger" of a slotted primary
    float round = 0.7f;     // 1 a rounded tip, 0 pointed
    float curl = 0.0f;      // the tip lifts toward `up` (x length)
    float cup = 0.1f;       // the vane edges droop (x width)
    float bars = 0.0f;      // dark bars across it
    float barSpacing = 0.02f;
    glm::vec3 root{0.5f}, tip{0.5f}, under{0.5f};
    glm::vec3 band{0.0f};   // a band near the tip (tail bands, gull mirrors), its strength in bandShare
    float bandFrom = 1.0f, bandTo = 1.0f;
    glm::vec3 edge{0.0f};
    float edgeShare = 0.0f; // the last part of the feather in `edge` (white trailing edges)
};

void feather(MeshBuilder& mb, const glm::vec3& root, glm::vec3 along, glm::vec3 across, glm::vec3 up, const FeatherSpec& f)
{
    along = glm::normalize(along);
    up = glm::normalize(up - along * glm::dot(up, along));
    across = glm::normalize(glm::cross(along, up)) * (glm::dot(glm::cross(along, up), across) >= 0.0f ? 1.0f : -1.0f);
    const int n = f.bars > 0.0f ? std::clamp(int(f.length / (f.barSpacing * 0.5f)), 8, 20) : 7;
    struct Row {
        glm::vec3 c, in, out;
        glm::vec3 colour, under;
    };
    std::vector<Row> rows;
    rows.reserve(size_t(n) + 1);
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        // Width: narrow at the quill, full by a quarter, then the tip (rounded or pointed).
        float w = std::min(1.0f, 0.3f + t * 3.0f);
        if (t > 0.7f) {
            const float s = (t - 0.7f) / 0.3f;
            w *= glm::mix(1.0f - s, std::sqrt(std::max(0.0f, 1.0f - s * s)), f.round);
        }
        float outerW = f.outer, innerW = 1.0f - f.outer;
        if (f.notch > 0.0f && t > 0.45f) { // the emarginated finger: both vanes step in
            const float k = smooth01(0.45f, 0.6f, t) * f.notch;
            outerW *= 1.0f - 0.5f * k;
            innerW *= 1.0f - 0.55f * k;
        }
        w *= f.width;
        const glm::vec3 c = root + along * (f.length * t) + up * (f.curl * f.length * t * t);
        const glm::vec3 droop = -up * (f.cup * w);
        Row r;
        r.c = c;
        r.in = c + across * (w * innerW) + droop;
        r.out = c - across * (w * outerW) + droop;
        glm::vec3 col = glm::mix(f.root, f.tip, smooth01(0.25f, 1.0f, t));
        if (f.bars > 0.0f) {
            const float ph = fract(f.length * t / f.barSpacing);
            col *= 1.0f - f.bars * 0.55f * smooth01(0.35f, 0.5f, ph) * (1.0f - smooth01(0.8f, 0.95f, ph));
        }
        if (t >= f.bandFrom && t <= f.bandTo)
            col = f.band;
        if (f.edgeShare > 0.0f && t > 1.0f - f.edgeShare)
            col = f.edge;
        r.colour = col;
        r.under = glm::mix(f.under, col, 0.15f);
        if (f.edgeShare > 0.0f && t > 1.0f - f.edgeShare)
            r.under = f.edge;
        rows.push_back(r);
    }
    for (int side = 0; side < 2; ++side) {
        const glm::vec3 nrm = side == 0 ? up : -up;
        const float lift = side == 0 ? 0.0006f : -0.0006f; // keep the two faces from fighting
        for (int i = 0; i < n; ++i) {
            const Row& a = rows[size_t(i)];
            const Row& b = rows[size_t(i + 1)];
            const glm::vec3 ca = side == 0 ? a.colour : a.under, cb = side == 0 ? b.colour : b.under;
            // The shaft shows a shade paler down the middle; the vane edges a shade darker.
            const Vertex c0 = vtx(a.c + nrm * lift, nrm, ca * 1.06f), c1 = vtx(b.c + nrm * lift, nrm, cb * 1.06f);
            const Vertex i0 = vtx(a.in + nrm * lift, nrm, ca * 0.9f), i1 = vtx(b.in + nrm * lift, nrm, cb * 0.9f);
            const Vertex o0 = vtx(a.out + nrm * lift, nrm, ca * 0.88f), o1 = vtx(b.out + nrm * lift, nrm, cb * 0.88f);
            tri(mb, c0, i0, i1);
            tri(mb, c0, i1, c1);
            tri(mb, c0, o1, o0);
            tri(mb, c0, c1, o1);
        }
    }
}

// Recolours the vertices from `first` on as feathered body: belly below, scalloped
// feather edges, bars and spots. The pattern is laid in the body's own (z, around)
// coordinates at the feathers' size.
void plumageColours(MeshBuilder& mb, size_t first, const BirdInfo& b, const Plumage& p)
{
    const float fs = std::max(0.012f, b.size * 0.055f);
    for (size_t i = first; i < mb.data().vertices.size(); ++i) {
        Vertex& v = mb.data().vertices[i];
        const glm::vec3 q = v.position;
        const float around = std::atan2(q.x, q.y) * b.size * 0.2f;
        const float u = q.z / fs, w = around / (fs * 0.8f);
        const float row = std::floor(u);
        const float col = fract(w + 0.5f * float(int(row) & 1));
        const float rowT = fract(u);
        // Scallops: each feather darkest near its tip edge (overlapping rows face back, -z).
        const float edge = smooth01(0.05f, 0.35f, 1.0f - rowT) * 0.0f + (1.0f - smooth01(0.0f, 0.3f, rowT)) * (1.0f - 0.6f * std::abs(col - 0.5f) * 2.0f);
        glm::vec3 c = v.color;
        c *= 1.0f - p.scallop * 0.45f * edge;
        // Belly: the underside and the breast.
        const float below = smooth01(0.1f, -0.6f, v.normal.y);
        c = glm::mix(c, glm::vec3(b.belly) * (1.0f - p.scallop * 0.2f * edge), below);
        if (p.bodyBars > 0.0f) {
            const float bar = smooth01(0.55f, 0.7f, fract(q.y / (fs * 0.7f)));
            c *= 1.0f - p.bodyBars * 0.45f * bar * (0.4f + 0.6f * below);
        }
        if (p.spots > 0.0f) {
            const float d = glm::length(glm::vec2(fract(u * 0.9f) - 0.5f, fract(w * 0.9f) - 0.5f));
            const float spot = p.spots * (1.0f - smooth01(0.12f, 0.2f, d)) * (1.0f - below);
            c = p.spotColour.x < 0.0f ? c * (1.0f - 0.55f * spot / std::max(p.spots, 1e-3f) * p.spots) : glm::mix(c, p.spotColour, spot);
        }
        v.color = clamp01(c);
    }
}

float headRadius(const BirdInfo& b)
{
    const float girth = b.size * 0.2f;
    const float big = b.kind == BirdKind::Kingfisher ? 1.3f : b.kind == BirdKind::Chickadee ? 1.15f : 1.0f; // big-headed little birds
    return std::max(girth * (b.neck > 0.15f ? 0.42f : 0.62f) * big, b.size < 0.2f ? 0.012f : 0.018f);
}

// The head's centre in the body frame (where the head part hangs), and the neck's
// base: long necks rise in an S (herons, cranes, flamingos, ostriches).
glm::vec3 neckBaseOf(const BirdInfo& b) { return {0.0f, b.size * 0.2f * 0.25f, b.size * 0.3f}; }
glm::vec3 headCentreOf(const BirdInfo& b)
{
    const float girth = b.size * 0.2f;
    const glm::vec3 nb = neckBaseOf(b);
    if (b.neck > 0.15f) {
        const float n = b.neck;
        const float nr = std::max(girth * 0.28f, 0.015f);
        return nb + glm::vec3(0, n, n * 0.15f) + glm::vec3(0, nr * 0.3f, nr * 0.6f);
    }
    return nb + glm::vec3(0, girth * 0.35f + b.neck * 0.5f, girth * 0.4f + b.neck);
}

void birdBody(MeshBuilder& mb, const BirdInfo& b, const Plumage& p)
{
    const float L = b.size;
    const float girth = L * 0.2f;
    const Material M = Material::Plain;
    const size_t first = mb.vertexCount();
    // The body, tail end to breast, in enough rings for its feathering to show.
    mb.loft({{{0, girth * 0.05f, -L * 0.46f}, girth * 0.22f, girth * 0.16f, b.tail},
             {{0, 0.02f * L, -L * 0.38f}, girth * 0.5f, girth * 0.45f, b.body},
             {{0, 0.01f * L, -L * 0.28f}, girth * 0.75f, girth * 0.7f, b.body},
             {{0, 0.0f, -L * 0.15f}, girth * 0.93f, girth * 0.88f, b.body},
             {{0, 0.0f, -L * 0.02f}, girth, girth * 0.96f, b.body},
             {{0, -girth * 0.04f, L * 0.1f}, girth * 0.97f, girth * 0.98f, b.body},
             {{0, -girth * 0.04f, L * 0.2f}, girth * 0.86f, girth * 0.9f, b.belly},
             {{0, girth * 0.05f, L * 0.29f}, girth * 0.62f, girth * 0.66f, b.belly},
             {{0, girth * 0.12f, L * 0.35f}, girth * 0.4f, girth * 0.44f, b.belly}},
            {1, 0, 0}, {0, 1, 0}, 22, M);
    // The neck: long ones in their S; short ones a thick ruff to the head.
    const glm::vec3 nb = neckBaseOf(b);
    const glm::vec3 hc = headCentreOf(b);
    const float hr = headRadius(b);
    glm::vec3 neckCol = glm::mix(b.body, b.head, 0.5f);
    if (b.kind == BirdKind::BaldEagle || b.kind == BirdKind::Gull || b.kind == BirdKind::Pelican)
        neckCol = b.head;
    if (b.kind == BirdKind::Turkey || b.kind == BirdKind::Vulture || b.kind == BirdKind::Condor)
        neckCol = b.body;
    if (b.neck > 0.15f) {
        const float n = b.neck;
        const glm::vec3 p1 = nb + glm::vec3(0, n * 0.45f, n * 0.25f), p2 = nb + glm::vec3(0, n * 0.75f, n * 0.05f), p3 = nb + glm::vec3(0, n, n * 0.15f);
        const float nr = std::max(girth * 0.28f, 0.015f);
        const glm::vec3 upper = b.kind == BirdKind::Crane ? glm::vec3(0.6f, 0.58f, 0.55f) : b.kind == BirdKind::Heron ? glm::vec3(0.6f, 0.6f, 0.62f) : b.head;
        mb.loft({{nb, nr * 1.5f, nr * 1.5f, b.body}, {nb + (p1 - nb) * 0.5f, nr * 1.15f, nr * 1.2f, neckCol}, {p1, nr, nr, upper},
                 {p2, nr * 0.9f, nr * 0.9f, upper}, {p3, nr * 0.95f, nr, upper}, {hc, hr * 0.7f, hr * 0.7f, upper}},
                {1, 0, 0}, {0, 0, 1}, 10, M);
        if (b.kind == BirdKind::Heron) // the plumes hanging from the lower neck
            for (int i = 0; i < 5; ++i) {
                FeatherSpec f;
                f.length = n * 0.35f;
                f.width = nr * 0.5f;
                f.root = f.tip = f.under = glm::vec3(0.85f, 0.86f, 0.88f);
                f.round = 0.0f;
                const float a = (float(i) - 2.0f) * 0.25f;
                feather(mb, p1 + glm::vec3(std::sin(a) * nr * 0.6f, 0.0f, nr * 0.8f), glm::vec3(std::sin(a) * 0.2f, -1.0f, 0.15f), glm::vec3(1, 0, 0),
                        glm::vec3(0, 0, 1), f);
            }
    } else {
        mb.loft({{nb + glm::vec3(0, -girth * 0.1f, -girth * 0.2f), girth * 0.62f, girth * 0.66f, b.body},
                 {glm::mix(nb, hc, 0.5f), glm::mix(girth * 0.62f, hr * 0.8f, 0.6f), glm::mix(girth * 0.66f, hr * 0.85f, 0.6f), neckCol},
                 {hc + glm::vec3(0, -hr * 0.1f, -hr * 0.2f), hr * 0.8f, hr * 0.85f, b.head}},
                {1, 0, 0}, {0, 0, 1}, 14, M);
    }
    // Marks round the neck.
    if (b.kind == BirdKind::Pheasant || b.kind == BirdKind::Mallard) { // the white collar
        const glm::vec3 at = glm::mix(nb, hc, b.kind == BirdKind::Mallard ? 0.55f : 0.4f);
        const float r = glm::mix(girth * 0.62f, hr * 0.8f, 0.45f) * 1.04f;
        mb.loft({{at, r, r, glm::vec3(0.96f)}, {at + glm::normalize(hc - nb) * r * 0.25f, r * 0.98f, r * 0.98f, glm::vec3(0.96f)}},
                {1, 0, 0}, {0, 1, 0}, 14, M, false, false);
    }
    if (b.kind == BirdKind::BlueJay || b.kind == BirdKind::Kingfisher) { // the necklace / the blue-grey breast band
        const glm::vec3 at(0, -girth * 0.1f, L * (b.kind == BirdKind::Kingfisher ? 0.2f : 0.26f));
        const glm::vec3 col = b.kind == BirdKind::Kingfisher ? glm::vec3(0.36f, 0.48f, 0.6f) : glm::vec3(0.04f);
        mb.loft({{at, girth * 0.9f, girth * 0.93f, col}, {at + glm::vec3(0, 0, L * 0.06f), girth * 0.82f, girth * 0.86f, col}}, {1, 0, 0}, {0, 1, 0}, 18, M, false, false);
    }
    if (b.kind == BirdKind::Chickadee) // the black bib
        mb.ellipsoid(glm::vec3(0, -girth * 0.05f, L * 0.33f), glm::vec3(girth * 0.42f, girth * 0.4f, girth * 0.3f), glm::vec3(0.04f), M, 10, 6);
    if (b.kind == BirdKind::Loon) // the white-striped necklace
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 at = glm::mix(nb, hc, 0.35f + 0.25f * float(i));
            const float r = glm::mix(girth * 0.62f, hr * 0.8f, 0.35f + 0.25f * float(i)) * 1.05f;
            mb.loft({{at, r, r, glm::vec3(0.85f)}, {at + glm::normalize(hc - nb) * r * 0.18f, r, r, glm::vec3(0.85f)}}, {1, 0, 0}, {0, 1, 0}, 16, M, false, false);
        }
    if (b.kind == BirdKind::Egret) // the breeding aigrettes: long lacy plumes down the back past the tail
        for (int i = 0; i < 9; ++i) {
            const float o = (float(i) - 4.0f) / 4.0f;
            FeatherSpec f;
            f.length = L * (0.85f - 0.15f * std::abs(o));
            f.width = girth * 0.12f;
            f.round = 0.0f;
            f.root = f.tip = f.under = glm::vec3(0.98f);
            f.curl = -0.05f;
            feather(mb, glm::vec3(o * girth * 0.4f, girth * 0.85f, L * 0.05f), glm::vec3(o * 0.12f, -0.12f, -1.0f), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), f);
        }
    if (b.kind == BirdKind::Condor) { // the white ruff
        const glm::vec3 at = glm::mix(nb, hc, 0.25f);
        mb.ellipsoid(at, glm::vec3(girth * 0.62f, girth * 0.5f, girth * 0.55f), glm::vec3(0.93f, 0.92f, 0.9f), M, 14, 8);
    }
    if (b.kind == BirdKind::Turkey) { // the bare neck's red caruncles and the beard on the breast
        for (int i = 0; i < 7; ++i) {
            const float t = 0.45f + float(i) * 0.07f;
            const glm::vec3 at = nb + (hc - nb) * t;
            mb.ellipsoid(at + glm::vec3((i & 1 ? 1.0f : -1.0f) * hr * 0.35f, -hr * 0.2f, hr * 0.4f), glm::vec3(hr * 0.22f), glm::vec3(0.72f, 0.12f, 0.1f), M, 6, 4);
        }
        mb.loft({{{0, girth * 0.1f, L * 0.33f}, girth * 0.07f, girth * 0.07f, glm::vec3(0.08f, 0.07f, 0.06f)},
                 {{0, -girth * 0.9f, L * 0.38f}, girth * 0.04f, girth * 0.03f, glm::vec3(0.1f, 0.08f, 0.06f)}},
                {1, 0, 0}, {0, 0, 1}, 5, M);
    }
    if (b.kind == BirdKind::Ostrich) // the bare pink thighs show below the plumes
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * girth * 0.55f, -girth * 0.75f, 0.0f), glm::vec3(girth * 0.28f, girth * 0.45f, girth * 0.3f), b.legColour, M, 10, 6);
    plumageColours(mb, first, b, p);
    // A fan-tailed bird's folded train trails behind (the display fan is its own part).
    if (b.fanTail) {
        const float tl = b.tailLength;
        const glm::vec3 t0(0, 0.0f, -L * 0.42f);
        const int n = b.kind == BirdKind::Peafowl ? 24 : 14;
        for (int i = 0; i < n; ++i) {
            const float o = (float(i) / float(n - 1) - 0.5f) * 2.0f;
            FeatherSpec f;
            f.length = tl * (1.0f - 0.25f * std::abs(o)) * (b.kind == BirdKind::Peafowl ? 1.0f : 0.8f);
            f.width = girth * (b.kind == BirdKind::Peafowl ? 0.12f : 0.3f);
            f.root = b.tail;
            f.tip = b.tail * 0.8f;
            f.under = b.tail * 0.7f;
            if (b.kind == BirdKind::Peafowl) { // the eyespots on the train
                f.band = glm::vec3(0.08f, 0.15f, 0.55f);
                f.bandFrom = 0.88f;
                f.bandTo = 0.95f;
                f.tip = glm::vec3(0.75f, 0.6f, 0.2f);
            } else {
                f.band = glm::vec3(0.05f);
                f.bandFrom = 0.8f;
                f.bandTo = 0.88f;
                f.tip = glm::vec3(0.72f, 0.6f, 0.45f);
            }
            feather(mb, t0 + glm::vec3(o * girth * 0.25f, 0.0f, 0.0f), glm::vec3(o * 0.15f, -0.12f, -1.0f), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0.1f), f);
        }
    }
}

void eyeball(MeshBuilder& mb, const glm::vec3& c, float r, const glm::vec3& iris, const glm::vec3& facing, float irisScale)
{
    const size_t e0 = mb.vertexCount();
    mb.ellipsoid(c, glm::vec3(r), iris, Material::Eye, 10, 8);
    // The eye's own frame: looking along `facing`, up y.
    const glm::vec3 f = glm::normalize(facing);
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), f));
    const glm::vec3 up = glm::cross(f, side);
    for (size_t i = e0; i < mb.data().vertices.size(); ++i) {
        Vertex& v = mb.data().vertices[i];
        const glm::vec3 d = (v.position - c) / r;
        v.uv = glm::vec2(glm::dot(d, side), glm::dot(d, up)) / irisScale;
        if (glm::dot(d, f) < -0.1f)
            v.uv = glm::vec2(0.0f);
    }
}

void birdHead(MeshBuilder& mb, const BirdInfo& b, const BirdTraits& tr)
{
    const Material M = Material::Plain;
    const float hr = headRadius(b);
    const glm::vec3 o(0.0f);
    const bool owl = b.kind == BirdKind::Owl;
    glm::vec3 skull = b.head;
    if (b.kind == BirdKind::Crane)
        skull = glm::vec3(0.62f, 0.6f, 0.57f);
    mb.ellipsoid(o, glm::vec3(hr * (owl ? 1.05f : 0.88f), hr, hr * (owl ? 0.95f : 1.15f)), skull, M, 16, 12);
    // Face marks.
    switch (b.kind) {
    case BirdKind::Crane: // the red crown and the white cheeks
        mb.ellipsoid(glm::vec3(0, hr * 0.55f, hr * 0.35f), glm::vec3(hr * 0.6f, hr * 0.45f, hr * 0.65f), glm::vec3(0.78f, 0.1f, 0.08f), M, 10, 6);
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.4f, -hr * 0.25f, hr * 0.2f), glm::vec3(hr * 0.55f, hr * 0.5f, hr * 0.7f), glm::vec3(0.92f, 0.91f, 0.88f), M, 8, 6);
        break;
    case BirdKind::Heron: // the black stripe over the eye running back into the plumes
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.42f, hr * 0.5f, -hr * 0.1f), glm::vec3(hr * 0.5f, hr * 0.28f, hr * 0.9f), glm::vec3(0.08f), M, 8, 6);
        for (int i = 0; i < 2; ++i) {
            FeatherSpec f;
            f.length = hr * 3.2f - float(i) * hr * 0.8f;
            f.width = hr * 0.22f;
            f.round = 0.0f;
            f.root = f.tip = f.under = glm::vec3(0.07f);
            feather(mb, glm::vec3((float(i) - 0.5f) * hr * 0.2f, hr * 0.5f, -hr * 0.5f), glm::vec3(0, -0.15f, -1.0f), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), f);
        }
        break;
    case BirdKind::Goose: // the white chinstrap
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.42f, -hr * 0.25f, -hr * 0.05f), glm::vec3(hr * 0.5f, hr * 0.6f, hr * 0.65f), glm::vec3(0.95f), M, 8, 6);
        break;
    case BirdKind::Cardinal: // the black mask round the bill
        mb.ellipsoid(glm::vec3(0, -hr * 0.12f, hr * 0.7f), glm::vec3(hr * 0.75f, hr * 0.55f, hr * 0.45f), glm::vec3(0.04f), M, 10, 6);
        break;
    case BirdKind::Hawk: // the pale throat
        mb.ellipsoid(glm::vec3(0, -hr * 0.45f, hr * 0.3f), glm::vec3(hr * 0.6f, hr * 0.5f, hr * 0.6f), glm::vec3(0.85f, 0.8f, 0.7f), M, 8, 6);
        break;
    case BirdKind::Pheasant: // the red eye wattles
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.55f, hr * 0.1f, hr * 0.35f), glm::vec3(hr * 0.45f, hr * 0.55f, hr * 0.55f), glm::vec3(0.8f, 0.08f, 0.06f), M, 8, 6);
        break;
    case BirdKind::Pelican: // the yellow crown
        mb.ellipsoid(glm::vec3(0, hr * 0.55f, hr * 0.1f), glm::vec3(hr * 0.6f, hr * 0.5f, hr * 0.8f), glm::vec3(0.95f, 0.85f, 0.45f), M, 8, 6);
        break;
    case BirdKind::Macaw: // the bare white face
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.45f, -hr * 0.05f, hr * 0.45f), glm::vec3(hr * 0.5f, hr * 0.55f, hr * 0.55f), glm::vec3(0.96f, 0.93f, 0.9f), M, 8, 6);
        break;
    case BirdKind::Parakeet: // the grey face and breast
        mb.ellipsoid(glm::vec3(0, -hr * 0.2f, hr * 0.35f), glm::vec3(hr * 0.8f, hr * 0.7f, hr * 0.7f), glm::vec3(0.78f, 0.8f, 0.76f), M, 8, 6);
        break;
    case BirdKind::Owl: { // the facial disc: two rufous dishes rimmed dark, a white bib
        for (float sd : {1.0f, -1.0f}) {
            mb.ellipsoid(glm::vec3(sd * hr * 0.42f, hr * 0.05f, hr * 0.62f), glm::vec3(hr * 0.55f, hr * 0.62f, hr * 0.32f), glm::vec3(0.72f, 0.45f, 0.22f), M, 12, 8);
            mb.loft({{glm::vec3(sd * hr * 0.42f, hr * 0.05f, hr * 0.62f), hr * 0.6f, hr * 0.66f, glm::vec3(0.12f, 0.08f, 0.05f)},
                     {glm::vec3(sd * hr * 0.42f, hr * 0.05f, hr * 0.7f), hr * 0.56f, hr * 0.62f, glm::vec3(0.15f, 0.1f, 0.06f)}},
                    {1, 0, 0}, {0, 1, 0}, 14, M, false, false);
        }
        mb.ellipsoid(glm::vec3(0, -hr * 0.72f, hr * 0.5f), glm::vec3(hr * 0.6f, hr * 0.3f, hr * 0.35f), glm::vec3(0.95f, 0.93f, 0.88f), M, 10, 6);
        break;
    }
    case BirdKind::Robin: // the broken white eye-ring
        for (float sd : {1.0f, -1.0f})
            for (float up : {1.0f, -1.0f})
                mb.ellipsoid(glm::vec3(sd * hr * 0.74f, hr * (0.22f + up * 0.24f), hr * 0.32f), glm::vec3(hr * 0.12f, hr * 0.06f, hr * 0.2f), glm::vec3(0.95f), M, 6, 4);
        mb.ellipsoid(glm::vec3(0, -hr * 0.55f, hr * 0.45f), glm::vec3(hr * 0.35f, hr * 0.3f, hr * 0.4f), glm::vec3(0.85f, 0.85f, 0.82f), M, 8, 5); // streaked throat
        break;
    case BirdKind::BlueJay: // the white face and the black bridle round it
        mb.ellipsoid(glm::vec3(0, -hr * 0.25f, hr * 0.4f), glm::vec3(hr * 0.75f, hr * 0.6f, hr * 0.6f), glm::vec3(0.92f, 0.92f, 0.94f), M, 10, 6);
        mb.loft({{glm::vec3(0, -hr * 0.1f, hr * 0.05f), hr * 0.86f, hr * 0.9f, glm::vec3(0.04f)}, {glm::vec3(0, -hr * 0.25f, hr * 0.2f), hr * 0.8f, hr * 0.82f, glm::vec3(0.04f)}},
                {1, 0, 0}, {0, 1, 0}, 14, M, false, false);
        break;
    case BirdKind::Chickadee: // black cap and bib, white cheeks
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.5f, -hr * 0.2f, hr * 0.05f), glm::vec3(hr * 0.5f, hr * 0.45f, hr * 0.75f), glm::vec3(0.95f, 0.95f, 0.93f), M, 8, 6);
        break;
    case BirdKind::Loon: // the striped white collar on the black-green head
        break;
    case BirdKind::Egret: // the green lores before the eye (breeding)
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.42f, hr * 0.05f, hr * 0.75f), glm::vec3(hr * 0.3f, hr * 0.25f, hr * 0.4f), glm::vec3(0.45f, 0.75f, 0.35f), M, 6, 4);
        break;
    case BirdKind::Cormorant: // the orange-yellow bare throat pouch and lores
        mb.ellipsoid(glm::vec3(0, -hr * 0.35f, hr * 0.75f), glm::vec3(hr * 0.42f, hr * 0.4f, hr * 0.55f), glm::vec3(0.95f, 0.55f, 0.15f), M, 8, 6);
        break;
    case BirdKind::Osprey: // the dark stripe through the eye, down the side of the neck
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.5f, hr * 0.12f, -hr * 0.2f), glm::vec3(hr * 0.5f, hr * 0.28f, hr * 0.95f), glm::vec3(0.18f, 0.13f, 0.09f), M, 8, 6);
        break;
    case BirdKind::Kingfisher: // the white spot before the eye, the white collar
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(glm::vec3(sd * hr * 0.55f, hr * 0.25f, hr * 0.7f), glm::vec3(hr * 0.18f, hr * 0.14f, hr * 0.14f), glm::vec3(0.96f), M, 6, 4);
        mb.ellipsoid(glm::vec3(0, -hr * 0.55f, hr * 0.2f), glm::vec3(hr * 0.7f, hr * 0.4f, hr * 0.6f), glm::vec3(0.95f), M, 10, 6);
        break;
    default:
        break;
    }
    // Eyes: on the sides (most birds) or facing forward (owls), each an eyeball under a cornea.
    for (float sd : {1.0f, -1.0f}) {
        if (owl) {
            const glm::vec3 c(sd * hr * 0.4f, hr * 0.1f, hr * 0.68f);
            eyeball(mb, c, hr * 0.3f, tr.iris, glm::vec3(sd * 0.2f, 0.0f, 1.0f), 0.95f);
        } else {
            const float er = std::max(hr * (b.kind == BirdKind::Ostrich ? 0.32f : 0.21f), 0.0035f);
            const glm::vec3 c(sd * hr * 0.74f, hr * 0.22f, hr * 0.32f);
            eyeball(mb, c, er, tr.iris, glm::vec3(sd, 0.0f, 0.35f), 1.2f);
            // Raptors' brow ridge shades the eye.
            if (b.beak == Beak::Hook)
                mb.ellipsoid(c + glm::vec3(-sd * er * 0.2f, er * 0.9f, er * 0.2f), glm::vec3(er * 1.1f, er * 0.45f, er * 1.4f), skull * 0.9f, M, 8, 5);
        }
    }
    // The bill: upper and lower mandibles, the gape line between them, nostrils (and a raptor's cere).
    const glm::vec3 bb(0, -hr * 0.12f, hr * (owl ? 0.82f : 0.98f));
    const float bl = b.beakLength;
    const glm::vec3 bc = b.beakColour, lc = b.beakColour * 0.82f;
    switch (b.beak) {
    case Beak::Hook:
        mb.loft({{bb + glm::vec3(0, hr * 0.05f, 0), hr * 0.36f, hr * 0.4f, bc}, {bb + glm::vec3(0, -bl * 0.05f, bl * 0.65f), hr * 0.2f, hr * 0.26f, bc},
                 {bb + glm::vec3(0, -bl * 0.35f, bl * 0.95f), hr * 0.08f, hr * 0.1f, bc * 0.85f}, {bb + glm::vec3(0, -bl * 0.65f, bl * 0.9f), hr * 0.02f, hr * 0.02f, bc * 0.6f}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
        mb.loft({{bb + glm::vec3(0, -hr * 0.18f, 0), hr * 0.3f, hr * 0.14f, lc}, {bb + glm::vec3(0, -hr * 0.2f, bl * 0.6f), hr * 0.08f, hr * 0.06f, lc}}, {1, 0, 0},
                {0, 1, 0}, 6, M);
        if (b.kind != BirdKind::Owl) // the cere
            mb.loft({{bb + glm::vec3(0, hr * 0.04f, -hr * 0.05f), hr * 0.4f, hr * 0.44f, b.legColour}, {bb + glm::vec3(0, hr * 0.03f, bl * 0.2f), hr * 0.37f, hr * 0.42f, b.legColour}},
                    {1, 0, 0}, {0, 1, 0}, 10, M);
        break;
    case Beak::Flat:
        mb.loft({{bb, hr * 0.48f, hr * 0.24f, bc}, {bb + glm::vec3(0, -bl * 0.04f, bl * 0.55f), hr * 0.44f, hr * 0.14f, bc}, {bb + glm::vec3(0, -bl * 0.08f, bl), hr * 0.38f, hr * 0.08f, bc}},
                {1, 0, 0}, {0, 1, 0}, 10, M);
        mb.loft({{bb + glm::vec3(0, -hr * 0.18f, 0), hr * 0.42f, hr * 0.1f, lc}, {bb + glm::vec3(0, -hr * 0.16f - bl * 0.06f, bl * 0.95f), hr * 0.34f, hr * 0.06f, lc}},
                {1, 0, 0}, {0, 1, 0}, 10, M);
        // The nail at the tip.
        mb.ellipsoid(bb + glm::vec3(0, -bl * 0.06f, bl * 0.97f), glm::vec3(hr * 0.16f, hr * 0.07f, hr * 0.1f), glm::vec3(0.08f), M, 6, 4);
        break;
    case Beak::Spear:
        mb.loft({{bb + glm::vec3(0, hr * 0.06f, 0), hr * 0.3f, hr * 0.22f, bc}, {bb + glm::vec3(0, -bl * 0.03f, bl), hr * 0.02f, hr * 0.02f, bc * 0.85f}}, {1, 0, 0},
                {0, 1, 0}, 8, M);
        mb.loft({{bb + glm::vec3(0, -hr * 0.12f, 0), hr * 0.26f, hr * 0.16f, lc}, {bb + glm::vec3(0, -hr * 0.1f - bl * 0.03f, bl * 0.97f), hr * 0.02f, hr * 0.02f, lc}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
        break;
    case Beak::Pouch:
        mb.loft({{bb, hr * 0.36f, hr * 0.2f, bc}, {bb + glm::vec3(0, -bl * 0.04f, bl * 0.9f), hr * 0.26f, hr * 0.12f, bc}, {bb + glm::vec3(0, -bl * 0.1f, bl), hr * 0.1f, hr * 0.1f, bc * 0.7f}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
        mb.ellipsoid(bb + glm::vec3(0, -hr * 0.45f, bl * 0.45f), glm::vec3(hr * 0.3f, hr * 0.42f, bl * 0.45f), glm::vec3(0.3f, 0.26f, 0.22f), M, 10, 6);
        break;
    case Beak::Bent:
        mb.loft({{bb, hr * 0.36f, hr * 0.36f, glm::vec3(0.92f, 0.85f, 0.8f)}, {bb + glm::vec3(0, -bl * 0.05f, bl * 0.5f), hr * 0.3f, hr * 0.3f, glm::vec3(0.92f, 0.82f, 0.78f)},
                 {bb + glm::vec3(0, -bl * 0.6f, bl * 0.85f), hr * 0.12f, hr * 0.12f, bc}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
        break;
    case Beak::Parrot:
        mb.loft({{bb + glm::vec3(0, hr * 0.05f, 0), hr * 0.46f, hr * 0.56f, bc}, {bb + glm::vec3(0, -bl * 0.15f, bl * 0.6f), hr * 0.3f, hr * 0.36f, bc},
                 {bb + glm::vec3(0, -bl * 0.9f, bl * 0.75f), hr * 0.05f, hr * 0.05f, bc * 0.8f}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
        mb.ellipsoid(bb + glm::vec3(0, -hr * 0.35f, bl * 0.25f), glm::vec3(hr * 0.32f, hr * 0.25f, bl * 0.35f), b.kind == BirdKind::Macaw ? glm::vec3(0.08f) : lc, M, 8, 6);
        break;
    case Beak::Short:
    default:
        mb.loft({{bb + glm::vec3(0, hr * 0.04f, 0), hr * 0.32f, hr * 0.26f, bc}, {bb + glm::vec3(0, -bl * 0.08f, bl), hr * 0.03f, hr * 0.03f, bc * 0.85f}}, {1, 0, 0},
                {0, 1, 0}, 8, M);
        mb.loft({{bb + glm::vec3(0, -hr * 0.16f, 0), hr * 0.28f, hr * 0.14f, lc}, {bb + glm::vec3(0, -hr * 0.12f - bl * 0.08f, bl * 0.9f), hr * 0.03f, hr * 0.03f, lc}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
        if (b.kind == BirdKind::Gull) // the dark ring near the bill's tip
            mb.loft({{bb + glm::vec3(0, -bl * 0.06f, bl * 0.68f), hr * 0.15f, hr * 0.2f, glm::vec3(0.05f)}, {bb + glm::vec3(0, -bl * 0.07f, bl * 0.76f), hr * 0.13f, hr * 0.18f, glm::vec3(0.05f)}},
                    {1, 0, 0}, {0, 1, 0}, 8, M, false, false);
        break;
    }
    // Nostrils.
    if (b.beak != Beak::Bent && b.beak != Beak::Parrot)
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(bb + glm::vec3(sd * hr * 0.2f, hr * 0.06f, std::min(bl * 0.25f, hr * 0.5f)), glm::vec3(hr * 0.05f, hr * 0.03f, hr * 0.09f), glm::vec3(0.03f), M, 5, 3);
    // Crests, ear tufts and plumes.
    if (b.crest && b.kind != BirdKind::Heron) {
        if (b.kind == BirdKind::Owl) {
            for (float sd : {1.0f, -1.0f})
                for (int i = 0; i < 3; ++i) {
                    FeatherSpec f;
                    f.length = hr * (0.9f - 0.15f * float(i));
                    f.width = hr * 0.22f;
                    f.round = 0.2f;
                    f.root = b.head;
                    f.tip = glm::vec3(0.12f, 0.09f, 0.06f);
                    f.under = b.head * 0.8f;
                    feather(mb, glm::vec3(sd * hr * (0.45f + 0.08f * float(i)), hr * 0.78f, hr * 0.15f - float(i) * hr * 0.12f), glm::vec3(sd * 0.35f, 1.0f, -0.25f),
                            glm::vec3(0, 0, -1), glm::vec3(0, 0, 1), f);
                }
        } else if (b.kind == BirdKind::Peafowl) { // the fan of bare shafts tipped with blue
            for (int i = 0; i < 9; ++i) {
                const float a = (float(i) - 4.0f) * 0.14f;
                const glm::vec3 dir(std::sin(a), 1.0f, -0.25f);
                const glm::vec3 r0(std::sin(a) * hr * 0.2f, hr * 0.85f, -hr * 0.1f);
                mb.loft({{r0, hr * 0.03f, hr * 0.03f, glm::vec3(0.3f, 0.35f, 0.3f)}, {r0 + glm::normalize(dir) * hr * 1.4f, hr * 0.02f, hr * 0.02f, glm::vec3(0.3f, 0.35f, 0.3f)}},
                        {1, 0, 0}, {0, 0, 1}, 4, M);
                mb.ellipsoid(r0 + glm::normalize(dir) * hr * 1.5f, glm::vec3(hr * 0.14f, hr * 0.2f, hr * 0.06f), glm::vec3(0.1f, 0.3f, 0.75f), M, 6, 4);
            }
        } else { // a cardinal's crest: a wedge of feathers swept back
            for (int i = 0; i < 5; ++i) {
                FeatherSpec f;
                f.length = hr * (1.1f - 0.12f * float(std::abs(i - 2)));
                f.width = hr * 0.35f;
                f.round = 0.1f;
                f.root = f.tip = b.head;
                f.under = b.head * 0.8f;
                feather(mb, glm::vec3((float(i) - 2.0f) * hr * 0.12f, hr * 0.72f, hr * 0.4f - float(i % 2) * hr * 0.1f), glm::vec3(0, 0.75f, -1.0f), glm::vec3(1, 0, 0),
                        glm::vec3(0, 1, 0.6f), f);
            }
        }
    }
    if (b.kind == BirdKind::Pheasant) // the little ear tufts
        for (float sd : {1.0f, -1.0f}) {
            FeatherSpec f;
            f.length = hr * 0.6f;
            f.width = hr * 0.18f;
            f.root = f.tip = f.under = b.head * 0.9f;
            feather(mb, glm::vec3(sd * hr * 0.4f, hr * 0.7f, -hr * 0.4f), glm::vec3(sd * 0.3f, 0.5f, -1.0f), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), f);
        }
    if (b.wattle) {
        if (b.kind == BirdKind::Turkey) { // the dewlap and the snood over the bill
            mb.ellipsoid(glm::vec3(0, -hr * 0.95f, hr * 0.25f), glm::vec3(hr * 0.22f, hr * 0.6f, hr * 0.32f), glm::vec3(0.78f, 0.12f, 0.1f), M, 8, 6);
            mb.loft({{glm::vec3(0, hr * 0.55f, hr * 0.85f), hr * 0.1f, hr * 0.1f, glm::vec3(0.75f, 0.15f, 0.15f)},
                     {glm::vec3(hr * 0.1f, hr * 0.1f, hr * 1.25f), hr * 0.08f, hr * 0.08f, glm::vec3(0.75f, 0.15f, 0.15f)},
                     {glm::vec3(hr * 0.15f, -hr * 0.5f, hr * 1.3f), hr * 0.05f, hr * 0.05f, glm::vec3(0.7f, 0.12f, 0.12f)}},
                    {1, 0, 0}, {0, 0, 1}, 6, M);
        }
    }
}

// The right wing's inner part, the arm: origin at the shoulder, reaching out along +x
// to the wrist. The leading edge in front, three rows of coverts, the secondaries
// (and the long tertials by the body) trailing back.
void birdArm(MeshBuilder& mb, const BirdInfo& b, const BirdFrame& fr, const BirdTraits& tr, const Plumage& p)
{
    (void)tr;
    const float A = fr.armSpan, C = b.chord;
    const glm::vec3 up(0, 1, 0);
    // The leading edge: the patagium, thick near the body.
    mb.loft({{glm::vec3(0, 0, C * 0.22f), C * 0.12f, C * 0.1f, p.coverts}, {glm::vec3(A * 0.5f, 0.0f, C * 0.26f), C * 0.07f, C * 0.05f, p.coverts},
             {glm::vec3(A, 0.0f, C * 0.2f), C * 0.05f, C * 0.04f, p.coverts}},
            {0, 1, 0}, {0, 0, 1}, 8, Material::Plain);
    const float flightBarSpacing = std::max(0.012f, C * 0.09f);
    // Secondaries and tertials.
    const int ns = std::clamp(int(A / std::max(C * 0.11f, 0.01f)), 8, 16);
    for (int i = ns - 1; i >= 0; --i) {
        const float t = (float(i) + 0.5f) / float(ns);
        const float x = A * (0.02f + 0.98f * t);
        FeatherSpec f;
        const bool tertial = t < 0.18f;
        f.length = C * (tertial ? 0.72f : 0.64f - 0.06f * t);
        f.width = A / float(ns) * 2.1f;
        f.outer = 0.42f;
        f.round = 0.85f;
        f.cup = 0.15f;
        f.root = p.secondaries * 0.9f;
        f.tip = p.secondaries;
        if (tertial) {
            f.root = f.tip = glm::mix(p.coverts, p.secondaries, 0.3f);
        }
        f.under = p.underFlight;
        f.bars = p.flightBars;
        f.barSpacing = flightBarSpacing;
        f.edge = p.trailingEdge;
        f.edgeShare = tertial ? 0.0f : p.trailingEdgeShare;
        // Each feather overlaps the next one out: inner ones ride a hair higher.
        feather(mb, glm::vec3(x, 0.002f * float(ns - i) * C * 0.1f, C * 0.06f), glm::vec3(0.12f * t, 0.0f, -1.0f), glm::vec3(-1, 0, 0), up, f);
    }
    // Coverts: greater, median and lesser rows, each over the last.
    struct RowSpec {
        float z, len, lift, colourK;
        int count;
    };
    const RowSpec rows[3] = {{C * 0.12f, C * 0.36f, C * 0.012f, 0.95f, ns}, {C * 0.18f, C * 0.24f, C * 0.022f, 1.0f, ns + 2}, {C * 0.24f, C * 0.18f, C * 0.03f, 1.02f, ns + 4}};
    for (const RowSpec& r : rows) {
        for (int i = r.count - 1; i >= 0; --i) {
            const float t = (float(i) + 0.5f) / float(r.count);
            FeatherSpec f;
            f.length = r.len;
            f.width = A / float(r.count) * 2.2f;
            f.round = 0.95f;
            f.cup = 0.12f;
            const int ri = int(&r - &rows[0]);
            const glm::vec3 rc = p.covertRows[ri].x >= 0.0f ? p.covertRows[ri] : p.coverts;
            f.root = rc * r.colourK;
            f.tip = rc * r.colourK * (1.0f - 0.35f * p.scallop);
            if (p.carpal > 0.0f && ri == 2 && t > 0.75f) // the dark wrist patch shows on the underside
                f.under = glm::vec3(0.15f, 0.11f, 0.08f);
            f.under = p.underCoverts;
            if (b.kind == BirdKind::Mallard && &r == &rows[0]) { // the white bar in front of the speculum
                f.tip = glm::vec3(0.95f);
            }
            feather(mb, glm::vec3(A * (0.02f + 0.96f * t), r.lift, r.z), glm::vec3(0.1f * t, 0.0f, -1.0f), glm::vec3(-1, 0, 0), up, f);
        }
    }
}

// The right wing's outer part, the hand: origin at the wrist, out along +x. The
// alula, primary coverts and the primaries fanned to the tip (slotted fingers on
// soaring birds, a pointed tip on fast fliers).
void birdHand(MeshBuilder& mb, const BirdInfo& b, const BirdFrame& fr, const BirdTraits& tr, const Plumage& p)
{
    const float H = fr.handSpan, C = b.chord;
    const glm::vec3 up(0, 1, 0);
    mb.loft({{glm::vec3(0, 0, C * 0.2f), C * 0.05f, C * 0.04f, p.coverts}, {glm::vec3(H * 0.35f, 0.0f, C * 0.12f), C * 0.035f, C * 0.03f, p.coverts}},
            {0, 1, 0}, {0, 0, 1}, 6, Material::Plain);
    const int np = tr.primaries;
    const float flightBarSpacing = std::max(0.012f, C * 0.09f);
    // Primaries from the outermost (leading) in: drawn outer first so inner ones overlap on top.
    for (int i = np - 1; i >= 0; --i) {
        const float t = float(i) / float(np - 1); // 0 innermost .. 1 outermost
        const glm::vec3 root(H * 0.34f * t, 0.0018f * float(np - i) * C * 0.1f, C * 0.1f);
        // Fan angle from straight back (inner) to out along the hand (outer).
        float ang = glm::mix(1.25f, tr.slotted ? 0.08f : 0.22f, std::pow(t, 0.8f));
        if (tr.slotted && t > 0.5f) // the fingers spread apart
            ang -= (t - 0.5f) * 0.25f;
        const glm::vec3 dir(std::cos(ang), 0.0f, -std::sin(ang));
        FeatherSpec f;
        float len = glm::mix(C * 0.66f, H * 0.82f, std::pow(t, 0.75f));
        if (!tr.slotted && i == np - 1) // fast fliers: the outermost a little short of the tip
            len *= 0.93f;
        if (b.kind == BirdKind::Mallard || b.kind == BirdKind::Gull || b.kind == BirdKind::Parakeet) // long pointed hands
            len *= 1.05f;
        f.length = len;
        f.width = C * (tr.slotted && t > 0.5f ? 0.15f : 0.2f);
        f.outer = 0.28f;
        f.notch = tr.slotted && t > 0.45f ? 1.0f : 0.0f;
        f.round = tr.slotted ? 0.55f : 0.35f;
        f.curl = tr.slotted && t > 0.5f ? 0.12f : 0.03f;
        f.cup = 0.12f;
        f.root = glm::mix(p.secondaries, p.primaries, 0.6f + 0.4f * t);
        f.tip = glm::mix(p.primaries, p.primaryTips, 0.5f + 0.5f * t);
        f.under = p.underFlight;
        f.bars = p.flightBars;
        f.barSpacing = flightBarSpacing;
        if (p.mirrors && t > 0.4f) { // a gull's black wingtip with its white spot
            f.band = p.primaryTips;
            f.bandFrom = glm::mix(0.6f, 0.35f, t);
            f.bandTo = 0.9f;
            f.edge = t > 0.85f ? glm::vec3(0.96f) : p.primaryTips;
            f.edgeShare = 0.1f;
            f.tip = p.primaryTips;
            if (t > 0.85f) { // the mirror: the band stops short, white beyond
                f.bandTo = 0.78f;
                f.edgeShare = 0.22f;
            }
        } else if (t < 0.4f) {
            f.edge = p.trailingEdge;
            f.edgeShare = p.trailingEdgeShare * 0.7f;
        }
        feather(mb, root, dir, glm::vec3(0, 0, -1) - dir * 0.5f, up, f);
    }
    // Primary coverts over the bases.
    const int nc = np;
    for (int i = nc - 1; i >= 0; --i) {
        const float t = float(i) / float(nc - 1);
        const float ang = glm::mix(1.25f, 0.4f, t);
        const glm::vec3 dir(std::cos(ang), 0.0f, -std::sin(ang));
        FeatherSpec f;
        f.length = C * glm::mix(0.34f, 0.3f, t);
        f.width = C * 0.16f;
        f.round = 0.9f;
        f.root = p.coverts;
        f.tip = glm::mix(p.coverts, p.primaries, 0.4f);
        f.under = p.underCoverts;
        feather(mb, glm::vec3(H * 0.3f * t, C * 0.018f, C * 0.17f), dir, glm::vec3(0, 0, -1), up, f);
    }
    // The alula: the "thumb" feathers at the wrist's leading edge.
    for (int i = 0; i < 3; ++i) {
        FeatherSpec f;
        f.length = C * (0.22f - 0.04f * float(i));
        f.width = C * 0.06f;
        f.round = 0.3f;
        f.root = f.tip = p.coverts * 0.9f;
        f.under = p.underCoverts;
        feather(mb, glm::vec3(H * 0.02f * float(i), C * 0.03f, C * 0.24f), glm::vec3(1.0f, 0.0f, -0.25f - 0.1f * float(i)), glm::vec3(0, 0, -1), up, f);
    }
}

// The tail: the rectrices fanned behind the rump (origin), trailing -z. Spread wider
// by scaling the part's x.
void birdTail(MeshBuilder& mb, const BirdInfo& b, const Plumage& p)
{
    const float girth = b.size * 0.2f;
    const float tl = std::max(b.tailLength, b.size * 0.15f);
    const int n = 12;
    const bool graduated = b.kind == BirdKind::Pheasant || b.kind == BirdKind::Macaw || b.kind == BirdKind::Parakeet;
    const bool wedge = b.kind == BirdKind::Crow || b.kind == BirdKind::Vulture || b.kind == BirdKind::BaldEagle;
    // Outer pairs first so the central pair lies on top.
    for (int k = n / 2 - 1; k >= 0; --k)
        for (float sd : {1.0f, -1.0f}) {
            const float o = (float(k) + 0.5f) / float(n / 2); // 0 centre .. 1 outermost
            FeatherSpec f;
            float len = tl * (1.0f - 0.05f * o);
            if (graduated)
                len = tl * (1.0f - 0.7f * o);
            else if (wedge)
                len = tl * (1.0f - 0.18f * o);
            f.length = len;
            f.width = std::max(girth * 0.28f, tl * 0.13f) * (graduated ? 0.7f : 1.0f);
            f.outer = 0.35f;
            f.round = graduated ? 0.1f : 0.75f;
            f.cup = 0.08f;
            f.root = b.tail;
            f.tip = b.tail * 0.92f;
            f.under = glm::mix(b.tail, b.belly, 0.4f);
            f.bars = p.tailBars;
            f.barSpacing = std::max(0.012f, tl * 0.1f);
            if (p.tailTipBand > 0.0f) {
                f.band = p.tailTip;
                f.bandFrom = 0.8f;
                f.bandTo = 0.8f + p.tailTipBand;
                if (b.kind == BirdKind::Turkey) {
                    f.edge = glm::vec3(0.75f, 0.62f, 0.45f);
                    f.edgeShare = 0.08f;
                }
            }
            const float ang = sd * o * 0.16f;
            feather(mb, glm::vec3(sd * o * girth * 0.3f, 0.002f * float(n / 2 - k) * girth, 0.0f), glm::vec3(std::sin(ang), 0.0f, -std::cos(ang)),
                    glm::vec3(-sd, 0, 0), glm::vec3(0, 1, 0), f);
        }
    // The undertail coverts and the uppertail coverts over the roots.
    mb.ellipsoid(glm::vec3(0, -girth * 0.05f, -tl * 0.12f), glm::vec3(girth * 0.3f, girth * 0.12f, tl * 0.22f), glm::mix(b.tail, b.belly, 0.6f), Material::Plain, 10, 6);
    mb.ellipsoid(glm::vec3(0, girth * 0.06f, -tl * 0.08f), glm::vec3(girth * 0.32f, girth * 0.08f, tl * 0.2f), b.body, Material::Plain, 10, 6);
}

// One leg hanging from the hip at the origin: the feathered thigh, the bare (or
// feathered) tarsus in scales, three toes forward and the hind toe, claws (raptors'
// talons), webs on waterfowl.
void birdLeg(MeshBuilder& mb, const BirdInfo& b, const BirdTraits& tr)
{
    const float L = std::max(b.legLength, 0.02f);
    const float r = std::max(0.0025f, L * (b.kind == BirdKind::Ostrich ? 0.06f : 0.04f));
    const glm::vec3 lc = b.legColour;
    const bool feathered = b.kind == BirdKind::Owl;
    const bool trousers = tr.talons && b.kind != BirdKind::Vulture && b.kind != BirdKind::Condor;
    const glm::vec3 heel(0, -L * 0.42f, -L * 0.06f), foot(0, -L * 0.97f, 0.0f);
    // The thigh in its feathers.
    mb.ellipsoid(glm::vec3(0, -L * 0.12f, 0.0f), glm::vec3(r * 3.2f, L * 0.2f + r * 2.0f, r * 3.4f), b.body, Material::Plain, 10, 6);
    if (trousers) // a raptor's feathered "trousers" down to the heel
        mb.loft({{glm::vec3(0, -L * 0.05f, 0), r * 3.4f, r * 3.6f, b.belly}, {heel + glm::vec3(0, L * 0.05f, 0), r * 2.4f, r * 2.6f, b.belly * 0.95f},
                 {heel + glm::vec3(0, -L * 0.04f, L * 0.02f), r * 1.4f, r * 1.5f, b.belly * 0.9f}},
                {1, 0, 0}, {0, 0, 1}, 10, Material::Plain);
    // The leg in scale rings (the scutes show as faint bands).
    std::vector<LoftRing> rings;
    rings.push_back({glm::vec3(0, -L * 0.2f, 0), r * 1.7f, r * 1.8f, b.wader ? lc : b.body});
    rings.push_back({heel, r * 1.25f, r * 1.3f, lc});
    const int bands = 8;
    for (int i = 1; i <= bands; ++i) {
        const float t = float(i) / float(bands);
        const glm::vec3 c = glm::mix(heel, foot, t);
        const float k = (i & 1) ? 0.9f : 1.0f;
        rings.push_back({c, r * glm::mix(1.1f, 0.95f, t), r * glm::mix(1.15f, 1.0f, t), (feathered ? b.belly : lc) * k});
    }
    mb.loft(rings, {1, 0, 0}, {0, 0, 1}, 8, Material::Plain);
    // Toes.
    const glm::vec3 claw = tr.talons ? glm::vec3(0.04f) : lc * 0.35f;
    const float toeLen = L * (b.wader ? 0.28f : 0.25f) + (tr.talons ? b.size * 0.05f : 0.01f);
    auto toe = [&](float ang, float len, float lift, bool hind) {
        const glm::vec3 dir(std::sin(ang), 0.0f, std::cos(ang));
        const glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
        const glm::vec3 k1 = foot + dir * len * 0.45f + glm::vec3(0, -r * 0.3f + lift, 0), k2 = foot + dir * len + glm::vec3(0, -r * 0.6f, 0);
        const glm::vec3 tc = feathered && !hind ? b.belly : lc;
        mb.loft({{foot, r * 0.85f, r * 0.85f, tc}, {k1, r * 0.65f, r * 0.7f, tc * 0.9f}, {k2, r * 0.45f, r * 0.5f, tc}}, {0, 1, 0}, side, 6, Material::Plain);
        // The claw: a curved, tapering hook (a raptor's talon is long and black).
        const float cl = tr.talons ? std::max(r * 3.2f, b.size * 0.03f) : r * 1.4f;
        mb.loft({{k2, r * 0.4f, r * 0.45f, claw}, {k2 + dir * cl * 0.55f + glm::vec3(0, cl * 0.05f, 0), r * 0.28f, r * 0.3f, claw},
                 {k2 + dir * cl * 0.85f + glm::vec3(0, -cl * 0.45f, 0), r * 0.06f, r * 0.06f, claw * 0.7f}},
                {0, 1, 0}, side, 5, Material::Plain);
        return k2;
    };
    if (b.kind == BirdKind::Ostrich) { // two toes, the big one and the little outer one
        toe(0.05f, toeLen * 1.2f, 0.0f, false);
        toe(0.45f, toeLen * 0.7f, 0.0f, false);
        return;
    }
    const glm::vec3 tipA = toe(-0.5f, toeLen * 0.9f, 0.0f, false);
    const glm::vec3 tipB = toe(0.0f, toeLen, 0.0f, false);
    const glm::vec3 tipC = toe(0.5f, toeLen * 0.9f, 0.0f, false);
    const bool smallHind = b.kind == BirdKind::Crane || b.kind == BirdKind::Flamingo || b.water;
    toe(kPi, toeLen * (smallHind ? 0.25f : tr.talons ? 0.75f : 0.6f), smallHind ? r * 1.5f : 0.0f, true);
    if (tr.webbed) { // the webs between the front toes
        const glm::vec3 wc = lc * 0.85f;
        const glm::vec3 n(0, 1, 0);
        const glm::vec3 f0 = foot + glm::vec3(0, -r * 0.4f, 0);
        for (int s = 0; s < 2; ++s) {
            const glm::vec3 nn = s == 0 ? n : -n;
            tri(mb, vtx(f0, nn, wc), vtx(tipA + glm::vec3(0, r * 0.1f, 0), nn, wc), vtx(tipB + glm::vec3(0, r * 0.1f, 0), nn, wc));
            tri(mb, vtx(f0, nn, wc), vtx(tipB + glm::vec3(0, r * 0.1f, 0), nn, wc), vtx(tipC + glm::vec3(0, r * 0.1f, 0), nn, wc));
        }
    }
}

// A turkey's or peacock's display fan: feathers standing up in a half-wheel behind the body.
void birdFan(MeshBuilder& mb, const BirdInfo& b)
{
    const float R = std::max(b.tailLength * (b.kind == BirdKind::Peafowl ? 1.0f : 1.4f), 0.2f);
    const bool pea = b.kind == BirdKind::Peafowl;
    const int n = pea ? 60 : 18;
    for (int layer = 0; layer < (pea ? 2 : 1); ++layer)
        for (int i = 0; i < n; ++i) {
            const float a = -1.5f + 3.0f * (float(i) + 0.5f * float(layer)) / float(n);
            const glm::vec3 dir(std::sin(a), std::cos(a), 0.0f);
            FeatherSpec f;
            f.length = R * (layer == 0 ? 1.0f : 0.82f) * (1.0f - 0.08f * std::abs(a));
            f.width = pea ? R * 0.09f : R * 0.2f;
            f.round = 0.9f;
            f.cup = 0.05f;
            if (pea) {
                f.root = glm::vec3(0.35f, 0.4f, 0.22f);
                f.tip = glm::vec3(0.25f, 0.45f, 0.3f);
                f.under = glm::vec3(0.4f, 0.35f, 0.3f);
                f.band = glm::vec3(0.06f, 0.12f, 0.5f); // the eye
                f.bandFrom = 0.86f;
                f.bandTo = 0.95f;
                f.edge = glm::vec3(0.75f, 0.62f, 0.2f);
                f.edgeShare = 0.04f;
            } else {
                f.root = b.tail;
                f.tip = b.tail * 0.9f;
                f.under = b.tail * 0.7f;
                f.bars = 0.35f;
                f.barSpacing = R * 0.06f;
                f.band = glm::vec3(0.05f);
                f.bandFrom = 0.8f;
                f.bandTo = 0.88f;
                f.edge = glm::vec3(0.78f, 0.66f, 0.48f); // the pale band at the tip
                f.edgeShare = 0.1f;
            }
            feather(mb, glm::vec3(0, 0, -0.005f * float(layer)), dir, glm::vec3(std::cos(a), -std::sin(a), 0.0f), glm::vec3(0, 0, -1), f);
        }
}

redline::MeshData mirroredX(const redline::MeshData& m)
{
    redline::MeshData out = m;
    for (Vertex& v : out.vertices) {
        v.position.x = -v.position.x;
        v.normal.x = -v.normal.x;
    }
    for (size_t i = 0; i + 2 < out.indices.size(); i += 3)
        std::swap(out.indices[i + 1], out.indices[i + 2]);
    out.bounds = redline::Bounds{};
    for (const Vertex& v : out.vertices)
        out.bounds.include(v.position);
    return out;
}

// The fish a bird has caught: a silvery-olive perch shape 1 m long, nose at +z (scaled down to size).
void preyFish(MeshBuilder& mb)
{
    const glm::vec3 back(0.32f, 0.36f, 0.22f), side(0.72f, 0.74f, 0.66f), belly(0.92f, 0.9f, 0.84f);
    const size_t first = mb.vertexCount();
    mb.loft({{{0, 0, -0.5f}, 0.005f, 0.02f, back}, {{0, 0, -0.38f}, 0.03f, 0.06f, side}, {{0, 0.01f, -0.1f}, 0.07f, 0.13f, side},
             {{0, 0.01f, 0.15f}, 0.075f, 0.13f, side}, {{0, 0.0f, 0.38f}, 0.05f, 0.08f, side}, {{0, -0.01f, 0.5f}, 0.01f, 0.02f, side}},
            {1, 0, 0}, {0, 1, 0}, 12, Material::Plain);
    for (size_t i = first; i < mb.data().vertices.size(); ++i) {
        Vertex& v = mb.data().vertices[i];
        v.color = clamp01(glm::mix(glm::mix(side, back, smooth01(0.2f, 0.8f, v.normal.y)), belly, smooth01(-0.2f, -0.8f, v.normal.y)));
        // Dark bars down its sides (a yellow perch).
        if (std::abs(v.normal.y) < 0.6f && fract(v.position.z * 7.0f) < 0.3f)
            v.color *= 0.55f;
    }
    // The tail fin and the dorsal fin.
    for (int s = 0; s < 2; ++s) {
        const glm::vec3 n = s == 0 ? glm::vec3(1, 0, 0) : glm::vec3(-1, 0, 0);
        tri(mb, vtx({0, 0, -0.47f}, n, back), vtx({0, 0.16f, -0.66f}, n, back * 0.8f), vtx({0, -0.16f, -0.66f}, n, back * 0.8f));
        tri(mb, vtx({0, 0.12f, -0.15f}, n, back), vtx({0, 0.12f, 0.2f}, n, back), vtx({0, 0.22f, 0.05f}, n, back * 0.7f));
    }
    // An eye.
    for (float sd : {1.0f, -1.0f})
        mb.ellipsoid({sd * 0.055f, 0.03f, 0.36f}, glm::vec3(0.022f), glm::vec3(0.04f), Material::Plain, 6, 4);
}

void placeholder(MeshBuilder& mb) { mb.triangle(glm::vec3(0.0f), glm::vec3(0.001f, 0, 0), glm::vec3(0, 0.001f, 0), glm::vec3(0.0f), Material::Plain); }

} // namespace

BirdFrame birdFrame(const BirdInfo& b)
{
    const float girth = b.size * 0.2f;
    BirdFrame f;
    f.shoulder = {girth * 0.72f, girth * 0.5f, b.size * 0.12f};
    f.neckTop = headCentreOf(b);
    f.hip = {girth * 0.42f, -girth * 0.55f, -b.size * 0.02f};
    f.rump = {0.0f, girth * 0.08f, -b.size * 0.43f};
    f.armSpan = b.span * 0.44f;
    f.handSpan = b.span * 0.56f;
    return f;
}

BirdTraits birdTraits(const BirdInfo& b)
{
    BirdTraits t;
    t.talons = b.beak == Beak::Hook && !b.water;
    t.webbed = (b.water && !b.wader) || b.kind == BirdKind::Flamingo;
    t.slotted = b.soars || b.kind == BirdKind::Heron || b.kind == BirdKind::Crane || b.kind == BirdKind::Pelican || b.kind == BirdKind::Crow ||
                b.kind == BirdKind::Vulture || b.kind == BirdKind::Turkey || b.kind == BirdKind::Owl || b.kind == BirdKind::Egret;
    t.bobs = b.kind == BirdKind::Crow || b.kind == BirdKind::Turkey || b.kind == BirdKind::Pheasant || b.kind == BirdKind::Peafowl ||
             b.kind == BirdKind::Crane || b.kind == BirdKind::Heron;
    t.hops = b.kind == BirdKind::Cardinal || b.kind == BirdKind::Parakeet || b.kind == BirdKind::BlueJay || b.kind == BirdKind::Chickadee;
    t.primaries = b.size < 0.3f ? 9 : 10;
    switch (b.kind) {
    case BirdKind::Owl: t.iris = glm::vec3(1.0f, 0.62f, 0.08f); break;
    case BirdKind::BaldEagle: t.iris = glm::vec3(0.95f, 0.88f, 0.55f); break;
    case BirdKind::Hawk: t.iris = glm::vec3(0.35f, 0.18f, 0.08f); break;
    case BirdKind::Heron: t.iris = glm::vec3(0.95f, 0.85f, 0.2f); break;
    case BirdKind::Crane: t.iris = glm::vec3(0.9f, 0.35f, 0.08f); break;
    case BirdKind::Gull: t.iris = glm::vec3(0.95f, 0.92f, 0.6f); break;
    case BirdKind::Pheasant: t.iris = glm::vec3(0.8f, 0.55f, 0.15f); break;
    case BirdKind::Macaw: t.iris = glm::vec3(0.92f, 0.88f, 0.65f); break;
    case BirdKind::Pelican: t.iris = glm::vec3(0.9f, 0.9f, 0.82f); break;
    case BirdKind::Condor: t.iris = glm::vec3(0.45f, 0.15f, 0.08f); break;
    case BirdKind::Flamingo: t.iris = glm::vec3(0.95f, 0.8f, 0.2f); break;
    case BirdKind::Loon: t.iris = glm::vec3(0.75f, 0.04f, 0.04f); break;
    case BirdKind::Cormorant: t.iris = glm::vec3(0.1f, 0.65f, 0.55f); break;
    case BirdKind::Osprey:
    case BirdKind::Egret: t.iris = glm::vec3(0.95f, 0.85f, 0.25f); break;
    case BirdKind::Goose:
    case BirdKind::Mallard:
    case BirdKind::Vulture:
    case BirdKind::Turkey:
    case BirdKind::Peafowl:
    case BirdKind::Ostrich: t.iris = glm::vec3(0.22f, 0.12f, 0.06f); break;
    default: t.iris = glm::vec3(0.06f, 0.04f, 0.03f); break;
    }
    return t;
}

BirdParts::BirdParts()
{
    {
        MeshBuilder fish;
        preyFish(fish);
        m_preyFish = std::make_unique<redline::Mesh>(fish.data());
    }
    m_parts.reserve(size_t(kBirdKindCount) * Count);
    for (int k = 0; k < kBirdKindCount; ++k) {
        const BirdInfo& info = birdInfo(BirdKind(k));
        const BirdTraits tr = birdTraits(info);
        const BirdFrame fr = birdFrame(info);
        const Plumage pl = plumageOf(info);
        MeshBuilder body, head, arm, hand, leg, tail, fan;
        birdBody(body, info, pl);
        birdHead(head, info, tr);
        birdArm(arm, info, fr, tr, pl);
        birdHand(hand, info, fr, tr, pl);
        birdLeg(leg, info, tr);
        if (info.fanTail) {
            placeholder(tail);
            birdFan(fan, info);
        } else {
            birdTail(tail, info, pl);
            placeholder(fan);
        }
        m_parts.push_back(std::make_unique<redline::Mesh>(body.data()));
        m_parts.push_back(std::make_unique<redline::Mesh>(head.data()));
        m_parts.push_back(std::make_unique<redline::Mesh>(arm.data()));
        m_parts.push_back(std::make_unique<redline::Mesh>(mirroredX(arm.data())));
        m_parts.push_back(std::make_unique<redline::Mesh>(hand.data()));
        m_parts.push_back(std::make_unique<redline::Mesh>(mirroredX(hand.data())));
        m_parts.push_back(std::make_unique<redline::Mesh>(leg.data()));
        m_parts.push_back(std::make_unique<redline::Mesh>(tail.data()));
        m_parts.push_back(std::make_unique<redline::Mesh>(fan.data()));
    }
}

void BirdParts::draw(const Bird& b, float blend, float time, std::vector<redline::MeshInstance>& out) const
{
    const BirdInfo& info = birdInfo(b.kind);
    const BirdFrame fr = birdFrame(info);
    const BirdTraits tr = birdTraits(info);
    const glm::vec3 pos = glm::mix(b.previousPosition, b.position, blend);
    const bool lyingDead = b.dead && b.landed;
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    if (b.underwater > 0.0f && !b.dead)
        return; // a loon under the surface

    // The body: heading, the pitch it holds (upright on a perch, nose up in a landing
    // flare), banking in turns, on its side when dead.
    const glm::quat heading = glm::angleAxis(b.yaw, Y);
    const glm::quat body = heading * glm::angleAxis(-b.pitch, X) * glm::angleAxis(b.landed ? 0.0f : -b.bank, Z) *
                           (lyingDead ? glm::angleAxis(1.5f, Z) : glm::quat(1, 0, 0, 0));
    const glm::mat3 bodyM = glm::mat3_cast(body);
    // A swimming bird rides low: the body sits on the water, the hip under it.
    out.push_back({part(b.kind, Body), bodyM, pos});

    // The head on its neck: looking about, pecking, the walking bob.
    {
        glm::vec3 at = fr.neckTop;
        const float hr = headRadius(info);
        if (!b.dead) {
            // Pecking (or dabbling, or a heron's stab): the head reaches down and forward.
            const float reach = info.neck > 0.15f ? info.neck * 0.9f : info.size * 0.22f + info.legLength * 0.6f;
            at += glm::vec3(0.0f, -1.0f, 0.45f) * (reach * b.peck);
            at.z += b.bob * info.size * 0.06f;
        }
        const glm::quat hq = body * glm::angleAxis(b.dead ? 0.0f : b.headYaw, Y) * glm::angleAxis(b.dead ? -0.6f : b.headPitch + b.peck * 1.1f, X);
        out.push_back({part(b.kind, Head), glm::mat3_cast(hq), pos + body * at});
        // A fish in the bill, held crosswise (flipped round to go down head first at the end).
        if (b.prey > 0.0f && !b.preyInFeet && !b.dead) {
            const float len = b.preySize;
            const glm::vec3 tip(0.0f, -hr * 0.12f, hr + info.beakLength * 0.7f);
            const bool swallowing = b.prey < 0.9f;
            const glm::quat fq = hq * (swallowing ? glm::angleAxis(kPi, Y) : glm::angleAxis(kPi * 0.5f, Y) * glm::angleAxis(std::sin(time * 9.0f) * 0.25f, X));
            const glm::vec3 off = swallowing ? glm::vec3(0.0f, 0.0f, len * 0.35f) : glm::vec3(0.0f);
            out.push_back({m_preyFish.get(), glm::mat3_cast(fq) * len, pos + body * at + hq * (tip + off)});
        }
    }

    // Wings. fold 1 = folded along the back, 0 = spread; the stroke from the flap phase.
    const float fold = std::clamp(b.fold, 0.0f, 1.0f);
    const float ph = b.flap * 2.0f * kPi;
    float stroke = b.flapRate > 0.0f ? std::sin(ph) : 0.0f;       // +1 top of the upstroke
    const float upstroke = b.flapRate > 0.0f ? std::max(0.0f, std::cos(ph)) : 0.0f; // rising
    float amplitude = 0.85f + 0.35f * b.burst;
    float dihedral = info.soars ? (b.kind == BirdKind::Vulture ? 0.28f : 0.1f) : 0.06f;
    if (b.kind == BirdKind::Gull)
        dihedral = 0.12f;
    if (b.flapRate <= 0.0f && !b.landed)
        stroke = 0.0f;
    const float flareSweep = b.flare * 0.5f; // braking: wings forward and up
    float armUp = dihedral + stroke * amplitude * 0.8f + b.flare * 0.5f;
    float handUp = (b.flapRate > 0.0f ? std::sin(ph - 0.7f) * amplitude * 0.45f : (b.kind == BirdKind::Gull ? -0.22f : 0.0f)) - b.flare * 0.2f;
    float sweepBack = upstroke * 0.35f - flareSweep * 0.6f;
    float handSweep = upstroke * 0.75f - b.flare * 0.3f;
    // A ground bird's wing-flick, an ostrich's half-spread wings when it runs.
    if (info.flightless && b.landed && b.walkSpeed > 2.0f) {
        armUp = 0.3f + std::sin(b.walk * 2.0f * kPi) * 0.1f;
        handUp = -0.2f;
    }
    // Spread and folded poses for each part, in the body frame (the right wing).
    const glm::quat armSpread = glm::angleAxis(-sweepBack, Y) * glm::angleAxis(armUp, Z) * glm::angleAxis(stroke * 0.25f * amplitude, X);
    // Folded, the arm lies along the flank: span forward, dorsal side out, chord hanging down.
    const glm::quat armFolded = glm::quat_cast(glm::mat3(glm::vec3(0, 0, 1), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0)));
    const float girth = info.size * 0.2f;
    const glm::quat armQ = glm::slerp(armSpread, armFolded, fold);
    const float armScaleX = glm::mix(1.0f - 0.15f * upstroke, 0.42f, fold);
    const float armScaleZ = glm::mix(1.0f, 0.62f, fold);
    const glm::vec3 shoulderFolded(girth * 0.93f, girth * 0.45f, fr.shoulder.z - fr.armSpan * 0.42f);
    const glm::vec3 shoulder = glm::mix(fr.shoulder, shoulderFolded, fold);
    const glm::mat3 armM = glm::mat3_cast(armQ) * glm::mat3(glm::vec3(armScaleX, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, armScaleZ));
    const glm::vec3 wristSpread = shoulder + armM * glm::vec3(fr.armSpan, 0.0f, 0.0f);
    const glm::quat handSpreadQ = armQ * glm::angleAxis(-handSweep, Y) * glm::angleAxis(handUp, Z);
    const glm::quat handFoldedQ = glm::quat_cast(glm::mat3(glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)));
    const glm::quat handQ = glm::slerp(handSpreadQ, handFoldedQ, fold);
    // Folded, the hand lies from near the shoulder back over the rump, primaries crossing over the tail.
    const float handFold = std::min(1.0f, (info.size * 0.78f) / std::max(fr.handSpan, 0.01f));
    const float handScaleX = glm::mix(1.0f, handFold, fold);
    const glm::vec3 wristFolded(girth * 0.97f, girth * 0.25f, fr.shoulder.z + 0.02f * info.size);
    const glm::vec3 wrist = glm::mix(wristSpread, wristFolded, fold);
    const glm::mat3 handM = glm::mat3_cast(handQ) * glm::mat3(glm::vec3(handScaleX, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, glm::mix(1.0f, 0.4f, fold)));
    const glm::mat3 S(glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1));
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 1;
        const glm::mat3 aM = left ? S * armM * S : armM;
        const glm::mat3 hM = left ? S * handM * S : handM;
        const glm::vec3 sh = left ? S * shoulder : shoulder;
        const glm::vec3 wr = left ? S * wrist : wrist;
        out.push_back({part(b.kind, left ? ArmL : ArmR), bodyM * aM, pos + bodyM * sh});
        out.push_back({part(b.kind, left ? HandL : HandR), bodyM * hM, pos + bodyM * wr});
    }

    // The tail: fanned to brake and steer, cocked up or pressed down.
    if (!info.fanTail) {
        const float spread = 1.0f + 1.6f * std::clamp(b.tailSpread, 0.0f, 1.0f);
        const glm::quat tq = body * glm::angleAxis(b.tailPitch, X) * glm::angleAxis(b.landed ? 0.0f : b.bank * 0.4f, Z);
        const glm::mat3 tm = glm::mat3_cast(tq) * glm::mat3(glm::vec3(spread, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1));
        out.push_back({part(b.kind, Tail), tm, pos + bodyM * fr.rump});
    } else if (b.display > 0.02f && !b.dead) {
        const glm::quat fan = body * glm::angleAxis(-0.25f, X);
        // The fan opens from its folded train: scaled up from nothing, a shiver when it's fully up (turkeys).
        const float shiver = b.kind == BirdKind::Turkey && b.display > 0.95f ? std::sin(time * 40.0f) * 0.01f : 0.0f;
        out.push_back({part(b.kind, Fan), glm::mat3_cast(fan * glm::angleAxis(shiver, Z)) * b.display, pos + bodyM * glm::vec3(0.0f, info.size * 0.05f, -info.size * 0.4f)});
    }

    // Legs: walking or standing on the ground, paddling under the water, tucked in flight
    // (herons and cranes trail theirs), reaching forward to land.
    if (info.legLength > 0.0f && !lyingDead) {
        const glm::mat3 headingM = glm::mat3_cast(heading);
        for (int side = 0; side < 2; ++side) {
            const float s = side == 0 ? 1.0f : -1.0f;
            glm::quat leg;
            glm::mat3 scale(1.0f);
            if (b.landed) {
                const float stride = std::min(0.6f, b.walkSpeed * 0.5f);
                float swing = std::sin((b.walk + 0.5f * float(side)) * 2.0f * kPi) * stride;
                if (tr.hops) // hopping birds keep both feet together
                    swing = std::sin(b.walk * 2.0f * kPi) * stride * 0.5f;
                if (b.swimming) // paddling
                    swing = std::sin((time * 3.0f + 0.5f * float(side)) * 2.0f * kPi) * 0.5f;
                leg = heading * glm::angleAxis(swing, X);
                if (b.oneLeg && side == 1) { // a heron or flamingo resting on one leg, the other tucked up
                    leg = heading * glm::angleAxis(-1.3f, X);
                    scale = glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0.45f, 0), glm::vec3(0, 0, 1));
                }
            } else if (info.wader || info.kind == BirdKind::Crane || info.kind == BirdKind::Flamingo) {
                leg = body * glm::angleAxis(-1.45f + b.flare * 1.1f, X);
            } else {
                // Tucked into the belly feathers, swung forward as it comes in to land (talons first).
                // (An osprey with a fish holds its legs down, gripping it.)
                const float reach = b.prey > 0.0f && b.preyInFeet ? std::max(b.flare, 0.55f) : b.flare;
                leg = body * glm::angleAxis(glm::mix(-1.35f, 0.5f, reach), X);
                scale = glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, glm::mix(0.55f, 1.0f, reach), 0), glm::vec3(0, 0, 1));
            }
            (void)headingM;
            const glm::vec3 hip = fr.hip * glm::vec3(s, 1.0f, 1.0f);
            out.push_back({part(b.kind, Leg), glm::mat3_cast(leg) * scale, pos + bodyM * hip});
        }
    }
    // An osprey carries its fish in its talons, head first, like a torpedo under it.
    if (b.prey > 0.0f && b.preyInFeet && !b.dead) {
        const float len = b.preySize;
        const glm::vec3 under(0.0f, fr.hip.y - info.legLength * 0.6f - len * 0.08f, 0.0f);
        const glm::quat fq = heading * glm::angleAxis(-b.pitch * 0.5f, X) * glm::angleAxis(std::sin(time * 3.0f) * 0.08f, Z);
        out.push_back({m_preyFish.get(), glm::mat3_cast(fq) * len, pos + bodyM * under});
    }
}

} // namespace sandbox::wildlife
