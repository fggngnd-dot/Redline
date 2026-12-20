#include "FishingView.h"

#include <redline/MeshBuilder.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::hunting {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using wildlife::FishInfo;
using wildlife::FishKind;
using wildlife::FishPattern;

namespace {

float fract(float x) { return x - std::floor(x); }
// The colour tables are written in linear light; vertex colours are sRGB.
glm::vec3 srgb(const glm::vec3& c) { return glm::pow(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f)); }
float hash2(float a, float b) { return fract(std::sin(a * 127.1f + b * 311.7f) * 43758.5453f); }

// The body's outline, 0 nose .. 1 the root of the tail: height (as a share of the deepest
// point) and the deepest point's place along the body.
float bodyHeight(const FishInfo& f, float s)
{
    const float peak = f.longSnout ? 0.55f : 0.36f;
    const float nose = f.longSnout ? 0.06f : 0.18f;
    if (s < peak) {
        const float t = s / peak;
        return glm::mix(nose, 1.0f, std::sqrt(std::max(t, 0.0f)) * (f.longSnout ? t : 1.0f) * 0.6f + 0.4f * t);
    }
    const float t = (s - peak) / (1.0f - peak);
    return glm::mix(1.0f, 0.22f, t * t * 0.5f + t * 0.5f); // tapering to the narrow tail stalk
}

// Colour on the body at s (0 nose .. 1 tail root), from the surface normal (up = back).
glm::vec3 fishColour(const FishInfo& f, float s, const glm::vec3& n)
{
    const float up = n.y;
    glm::vec3 c = up > 0.45f ? glm::mix(f.side, f.back, std::min(1.0f, (up - 0.45f) / 0.35f + 0.4f))
                  : up < -0.45f ? glm::mix(f.side, f.belly, std::min(1.0f, (-up - 0.45f) / 0.3f + 0.5f))
                                : f.side;
    const float around = std::atan2(n.y, std::abs(n.x)); // -pi/2 belly .. pi/2 back
    const bool flank = up > -0.55f;
    switch (f.pattern) {
    case FishPattern::Bars:
        if (flank && s > 0.2f && s < 0.9f && fract(s * 7.5f) < 0.32f)
            c = glm::mix(c, f.mark, 0.75f * std::clamp(up + 0.6f, 0.0f, 1.0f));
        break;
    case FishPattern::Stripe:
        if (std::abs(around - 0.05f) < 0.2f + 0.08f * std::sin(s * 40.0f) && s > 0.18f && s < 0.95f)
            c = glm::mix(c, f.mark, 0.8f);
        break;
    case FishPattern::Spots:
        if (flank && s > 0.15f && hash2(std::floor(s * 26.0f), std::floor(around * 6.0f)) < 0.3f &&
            fract(s * 26.0f) < 0.55f)
            c = glm::mix(c, f.mark, 0.85f);
        break;
    case FishPattern::PaleSpots:
        if (flank && s > 0.12f && hash2(std::floor(s * 22.0f), std::floor(around * 5.0f)) < 0.42f && fract(s * 22.0f) < 0.6f)
            c = glm::mix(c, f.mark, 0.7f);
        break;
    case FishPattern::Lines:
        if (flank && up > -0.35f && fract(around * 2.6f) < 0.16f && s > 0.2f)
            c = glm::mix(c, f.mark, 0.8f);
        break;
    case FishPattern::Tiger:
        if (flank && s > 0.15f && fract(s * 9.0f + 0.25f * std::sin(around * 4.0f)) < 0.35f)
            c = glm::mix(c, f.mark, 0.65f);
        break;
    case FishPattern::EyeSpot:
        if (std::abs(s - 0.9f) < 0.045f && std::abs(around - 0.25f) < 0.22f)
            c = f.mark;
        break;
    case FishPattern::Plain: break;
    }
    // Countershading fades into the belly; a little gill-plate edge behind the head.
    if (std::abs(s - 0.22f) < 0.012f && up < 0.6f)
        c *= 0.75f;
    return c;
}

void fin(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& col)
{
    mb.triangle(a, b, c, col, Material::Plain);
    mb.triangle(a, c, b, col, Material::Plain); // both faces
}

// One piece of the body (index of kSegments), 1 m nose-to-tail fish, in its own frame:
// z from 0 (its back end) to its length (its front), x across, y up.
void fishSegment(MeshBuilder& mb, const FishInfo& f, int index)
{
    constexpr int N = FishingView::kSegments;
    const float bodyLen = 0.84f; // the rest is the tail fin
    const float seg = bodyLen / float(N);
    const float sFront = float(index) / float(N), sBack = float(index + 1) / float(N);
    const float depth = f.depth, width = f.depth * f.girth;
    std::vector<LoftRing> rr;
    const int rings = 4;
    for (int k = 0; k <= rings; ++k) {
        const float q = float(k) / float(rings); // 0 back .. 1 front of this piece
        const float s = glm::mix(sBack, sFront, q);
        const float h = bodyHeight(f, s) * depth * 0.5f;
        float w = h * f.girth * (f.longSnout && s < 0.15f ? 0.8f : 1.0f);
        if (f.whiskers)
            w = h * std::min(1.2f, f.girth + 0.25f * (1.0f - s)); // flat broad heads
        rr.push_back({glm::vec3(0.0f, h * 0.06f, seg * q * 1.04f - seg * 0.02f), std::max(w, 0.004f), std::max(h, 0.004f),
                      glm::vec3(1.0f)});
    }
    (void)width;
    const size_t first = mb.vertexCount();
    mb.loft(rr, {1, 0, 0}, {0, 1, 0}, 14, Material::Blood, index == N - 1, index == 0);
    auto& verts = mb.data().vertices;
    for (size_t i = first; i < verts.size(); ++i) {
        redline::Vertex& v = verts[i];
        const float q = std::clamp(v.position.z / seg, 0.0f, 1.0f);
        const float s = glm::mix(sBack, sFront, q);
        v.color = srgb(fishColour(f, s, v.normal));
        v.uv = glm::vec2(0.1f, 0.0f); // wet and slimy: a soft gloss
    }
    const float fz = seg; // this piece's front
    if (index == 0) {
        // Eyes, high on the head, and a mouth line.
        const float sEye = 0.07f;
        const float h = bodyHeight(f, sEye) * depth * 0.5f;
        const float r = std::max(0.006f, depth * 0.075f);
        const glm::vec3 iris = f.longSnout ? glm::vec3(0.75f, 0.62f, 0.25f) : glm::vec3(0.72f, 0.52f, 0.12f);
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 c(float(side) * h * f.girth * 0.78f, h * 0.35f, fz * (sBack - sEye) / (sBack - sFront));
            const size_t e0 = mb.vertexCount();
            mb.ellipsoid(c, glm::vec3(r * 0.6f, r, r), iris, Material::Eye, 10, 8);
            for (size_t i = e0; i < verts.size(); ++i) {
                redline::Vertex& v = verts[i];
                const glm::vec3 d = (v.position - c) / r;
                v.uv = glm::vec2(d.z, d.y) / 1.25f;
                if (d.x * float(side) < 0.0f)
                    v.uv = glm::vec2(0.0f);
            }
        }
        if (f.whiskers) // barbels
            for (int side = -1; side <= 1; side += 2) {
                const glm::vec3 root(float(side) * h * 0.4f, -h * 0.1f, fz);
                fin(mb, root, root + glm::vec3(float(side) * depth * 0.5f, -depth * 0.15f, -depth * 0.2f),
                    root + glm::vec3(0.0f, -0.004f, -0.004f), f.back * 0.8f);
            }
    }
    const glm::vec3 finCol = srgb(glm::mix(f.side, f.mark, 0.35f) * 0.85f);
    // Fins by place along the body: pectorals behind the head, the dorsal over the middle,
    // pelvic and anal fins below, the tail at the end.
    if (index == 1) {
        const float h = bodyHeight(f, 0.25f) * depth * 0.5f;
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 root(float(side) * h * f.girth * 0.9f, -h * 0.35f, seg * 0.7f);
            fin(mb, root, root + glm::vec3(float(side) * depth * 0.3f, -depth * 0.12f, -depth * 0.45f), root + glm::vec3(0.0f, 0.0f, -depth * 0.25f),
                finCol);
        }
    }
    if (index == 2 || index == 3) {
        const float h = bodyHeight(f, sBack) * depth * 0.5f;
        const float tall = depth * (f.longSnout ? 0.18f : 0.32f);
        if (!(f.longSnout && index == 2)) // pike carry the dorsal far back
            fin(mb, glm::vec3(0.0f, h * 0.95f, seg * 0.05f), glm::vec3(0.0f, h * 0.95f, seg * 0.98f),
                glm::vec3(0.0f, h * 0.95f + tall, seg * (index == 2 ? 0.55f : 0.25f)), finCol);
        if (index == 3)
            fin(mb, glm::vec3(0.0f, -h * 0.95f, seg * 0.1f), glm::vec3(0.0f, -h * 0.95f, seg * 0.8f),
                glm::vec3(0.0f, -h * 0.95f - tall * 0.6f, seg * 0.2f), finCol);
    }
    if (index == N - 1) {
        // The tail fin: rounded (bowfin) to deeply forked (tarpon).
        const float h = bodyHeight(f, 1.0f) * depth * 0.5f;
        const float span = depth * (0.45f + 0.3f * f.tail);
        const float len = 0.16f;
        const float fork = len * (0.15f + 0.85f * f.tail);
        const glm::vec3 root(0.0f, 0.0f, 0.005f);
        const glm::vec3 top(0.0f, span, -len), bottom(0.0f, -span * 0.92f, -len), notch(0.0f, 0.0f, -len + fork);
        const glm::vec3 tailCol = glm::mix(finCol, f.back, 0.3f);
        fin(mb, root + glm::vec3(0.0f, h, 0.0f), top, notch, tailCol);
        fin(mb, root - glm::vec3(0.0f, h, 0.0f), notch, bottom, tailCol);
        fin(mb, root + glm::vec3(0.0f, h, 0.0f), notch, root - glm::vec3(0.0f, h, 0.0f), tailCol);
    }
}

glm::mat3 basisFor(const glm::vec3& forward, float roll)
{
    glm::vec3 f = glm::length(forward) > 1e-5f ? glm::normalize(forward) : glm::vec3(0, 0, 1);
    glm::quat q = glm::quatLookAtLH(f, std::abs(f.y) > 0.97f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
    if (roll != 0.0f)
        q = q * glm::angleAxis(roll, glm::vec3(0, 0, 1));
    return glm::mat3_cast(q);
}

// A segment along from a to b: z along (scaled to the length), x/y the radius.
glm::mat3 stretch(const glm::vec3& a, const glm::vec3& b, float radius)
{
    const glm::vec3 d = b - a;
    const float l = glm::length(d);
    const glm::mat3 r = basisFor(l > 1e-5f ? d / l : glm::vec3(0, 1, 0), 0.0f);
    return r * glm::mat3(glm::vec3(radius, 0, 0), glm::vec3(0, radius, 0), glm::vec3(0, 0, std::max(l, 1e-4f)));
}

// A frog, 1 m long nose to rump (scaled per kind), nose along +z, sitting or mid-leap.
void frogMesh(MeshBuilder& mb, const wildlife::HerpInfo& h, bool leap)
{
    const size_t first = mb.vertexCount();
    // Body and head: a wedge, broad at the hips, the head flat and wide.
    mb.loft({{glm::vec3(0, 0.20f, -0.45f), 0.16f, 0.12f, glm::vec3(1.0f)},
             {glm::vec3(0, 0.26f, -0.25f), 0.30f, 0.20f, glm::vec3(1.0f)},
             {glm::vec3(0, 0.27f, 0.05f), 0.30f, 0.19f, glm::vec3(1.0f)},
             {glm::vec3(0, 0.24f, 0.28f), 0.26f, 0.13f, glm::vec3(1.0f)},
             {glm::vec3(0, 0.19f, 0.45f), 0.12f, 0.06f, glm::vec3(1.0f)}},
            {1, 0, 0}, {0, 1, 0}, 16, Material::Blood);
    auto paint = [&](size_t from) {
        for (size_t i = from; i < mb.data().vertices.size(); ++i) {
            redline::Vertex& v = mb.data().vertices[i];
            glm::vec3 c = v.normal.y < -0.3f ? h.belly : h.back;
            if (v.normal.y >= -0.3f && hash2(std::floor(v.position.x * 14.0f), std::floor(v.position.z * 14.0f)) < 0.28f)
                c = h.mark; // spots and mottling
            v.color = srgb(c);
            v.uv = glm::vec2(0.05f, 0.0f); // wet skin
        }
    };
    paint(first);
    // Bulging eyes on top of the head, gold irises.
    for (int side = -1; side <= 1; side += 2) {
        const glm::vec3 c(float(side) * 0.15f, 0.36f, 0.22f);
        const size_t e0 = mb.vertexCount();
        mb.ellipsoid(c, glm::vec3(0.07f), glm::vec3(0.75f, 0.58f, 0.2f), Material::Eye, 10, 8);
        for (size_t i = e0; i < mb.data().vertices.size(); ++i) {
            redline::Vertex& v = mb.data().vertices[i];
            const glm::vec3 d = (v.position - c) / 0.07f;
            v.uv = glm::vec2(d.z, d.y) / 1.3f;
            if (d.x * float(side) < -0.2f)
                v.uv = glm::vec2(0.0f);
        }
        // The eardrum behind it.
        mb.ellipsoid(c + glm::vec3(float(side) * 0.05f, -0.06f, -0.12f), glm::vec3(0.012f, 0.05f, 0.05f), h.back * 0.8f, Material::Plain, 8, 6);
    }
    // Legs: hind legs folded in a Z beside the body (or kicked straight back mid-leap), forelegs propped.
    const size_t l0 = mb.vertexCount();
    for (int side = -1; side <= 1; side += 2) {
        const float x = float(side);
        if (!leap) {
            mb.loft({{glm::vec3(x * 0.22f, 0.2f, -0.3f), 0.08f, 0.08f, glm::vec3(1.0f)}, {glm::vec3(x * 0.36f, 0.12f, 0.0f), 0.06f, 0.06f, glm::vec3(1.0f)}},
                    {1, 0, 0}, {0, 1, 0}, 8, Material::Blood);
            mb.loft({{glm::vec3(x * 0.36f, 0.12f, 0.0f), 0.055f, 0.05f, glm::vec3(1.0f)}, {glm::vec3(x * 0.3f, 0.05f, -0.38f), 0.04f, 0.035f, glm::vec3(1.0f)}},
                    {1, 0, 0}, {0, 1, 0}, 8, Material::Blood);
            mb.loft({{glm::vec3(x * 0.3f, 0.04f, -0.38f), 0.035f, 0.02f, glm::vec3(1.0f)}, {glm::vec3(x * 0.42f, 0.01f, -0.1f), 0.05f, 0.01f, glm::vec3(1.0f)}},
                    {1, 0, 0}, {0, 1, 0}, 6, Material::Blood);
        } else {
            mb.loft({{glm::vec3(x * 0.2f, 0.2f, -0.35f), 0.07f, 0.07f, glm::vec3(1.0f)}, {glm::vec3(x * 0.3f, 0.16f, -0.8f), 0.05f, 0.05f, glm::vec3(1.0f)},
                     {glm::vec3(x * 0.33f, 0.14f, -1.2f), 0.035f, 0.03f, glm::vec3(1.0f)}, {glm::vec3(x * 0.38f, 0.13f, -1.45f), 0.06f, 0.01f, glm::vec3(1.0f)}},
                    {1, 0, 0}, {0, 1, 0}, 8, Material::Blood);
        }
        mb.loft({{glm::vec3(x * 0.2f, 0.18f, 0.25f), 0.04f, 0.04f, glm::vec3(1.0f)},
                 {glm::vec3(x * 0.24f, leap ? 0.1f : 0.02f, leap ? 0.5f : 0.33f), 0.03f, 0.025f, glm::vec3(1.0f)}},
                {1, 0, 0}, {0, 1, 0}, 6, Material::Blood);
    }
    paint(l0);
}

// A turtle, 1 m shell length, nose along +z: a domed carapace with its scute seams and a
// coloured rim, the plastron, head, legs and a short tail.
void turtleMesh(MeshBuilder& mb, const wildlife::HerpInfo& h, wildlife::HerpKind kind)
{
    const size_t s0 = mb.vertexCount();
    mb.ellipsoid(glm::vec3(0.0f, 0.12f, 0.0f), glm::vec3(0.4f, 0.22f, 0.5f), h.back, Material::Blood, 24, 12);
    for (size_t i = s0; i < mb.data().vertices.size(); ++i) {
        redline::Vertex& v = mb.data().vertices[i];
        if (v.position.y < 0.12f) { // flatten the underside into the plastron
            v.position.y = 0.12f - (0.12f - v.position.y) * 0.35f;
            v.color = srgb(h.belly);
            continue;
        }
        // Scute seams: a row of vertebral scutes down the middle, costals either side; a
        // painted turtle's red-edged marginals round the rim.
        const float u = v.position.z / 0.5f, x = v.position.x / 0.4f;
        const bool seam = std::abs(fract(u * 2.5f + 0.5f) - 0.5f) < 0.04f || std::abs(std::abs(x) - 0.33f) < 0.025f;
        glm::vec3 c = h.back;
        if (seam)
            c = kind == wildlife::HerpKind::PaintedTurtle ? glm::vec3(0.55f, 0.5f, 0.3f) : h.back * 0.55f;
        if (v.position.y < 0.17f)
            c = h.mark * (fract(u * 6.0f) < 0.5f ? 1.0f : 0.6f); // the marginal scutes' edge
        v.color = srgb(c);
        v.uv = glm::vec2(0.25f, 0.0f); // drying shell: a dull sheen
    }
    // Head and neck, striped yellow; the slider's red ear patch.
    const size_t h0 = mb.vertexCount();
    mb.loft({{glm::vec3(0, 0.1f, 0.38f), 0.09f, 0.08f, glm::vec3(1.0f)}, {glm::vec3(0, 0.13f, 0.58f), 0.08f, 0.075f, glm::vec3(1.0f)},
             {glm::vec3(0, 0.12f, 0.72f), 0.06f, 0.055f, glm::vec3(1.0f)}},
            {1, 0, 0}, {0, 1, 0}, 12, Material::Blood);
    for (size_t i = h0; i < mb.data().vertices.size(); ++i) {
        redline::Vertex& v = mb.data().vertices[i];
        v.color = fract(v.position.x * 30.0f + v.position.y * 12.0f) < 0.3f ? glm::vec3(0.85f, 0.75f, 0.25f) : glm::vec3(0.12f, 0.14f, 0.08f);
        if (kind == wildlife::HerpKind::Slider && std::abs(v.position.x) > 0.04f && v.position.z > 0.6f && v.position.z < 0.68f &&
            v.position.y > 0.11f)
            v.color = h.mark;
        v.uv = glm::vec2(0.1f, 0.0f);
    }
    for (int side = -1; side <= 1; side += 2) {
        const glm::vec3 c(float(side) * 0.04f, 0.15f, 0.7f);
        mb.ellipsoid(c, glm::vec3(0.012f), glm::vec3(0.6f, 0.45f, 0.15f), Material::Eye, 6, 5);
    }
    // Legs: webbed feet splayed out.
    const glm::vec3 legCol(0.14f, 0.15f, 0.09f);
    for (int side = -1; side <= 1; side += 2)
        for (int fb = -1; fb <= 1; fb += 2) {
            const glm::vec3 a(float(side) * 0.3f, 0.08f, float(fb) * 0.3f);
            mb.ellipsoid(a + glm::vec3(float(side) * 0.08f, -0.04f, float(fb) * 0.06f), glm::vec3(0.08f, 0.035f, 0.07f), legCol, Material::Plain, 8, 6);
        }
    mb.ellipsoid(glm::vec3(0.0f, 0.08f, -0.52f), glm::vec3(0.03f, 0.025f, 0.08f), legCol, Material::Plain, 6, 5);
}

} // namespace

FishingView::FishingView()
{
    for (int k = 0; k < wildlife::kHerpKindCount; ++k) {
        const wildlife::HerpInfo& h = wildlife::herpInfo(wildlife::HerpKind(k));
        MeshBuilder sit, leap;
        if (h.turtle) {
            turtleMesh(sit, h, wildlife::HerpKind(k));
            turtleMesh(leap, h, wildlife::HerpKind(k));
        } else {
            frogMesh(sit, h, false);
            frogMesh(leap, h, true);
        }
        m_herpSit.push_back(std::make_unique<redline::Mesh>(sit.data()));
        m_herpLeap.push_back(std::make_unique<redline::Mesh>(leap.data()));
    }
    {
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(1.0f, 0.8f, 0.9f), glm::vec3(0.88f, 0.85f, 0.62f), Material::Blood, 12, 8);
        m_throat = std::make_unique<redline::Mesh>(mb.data());
    }
    for (int k = 0; k < wildlife::kFishKindCount; ++k) {
        const FishInfo& f = wildlife::fishInfo(FishKind(k));
        for (int i = 0; i < kSegments; ++i) {
            MeshBuilder mb;
            fishSegment(mb, f, i);
            m_fishParts.push_back(std::make_unique<redline::Mesh>(mb.data()));
        }
    }
    {
        // The rod blank: a unit-long graphite tube (scaled to each piece), dark with a gloss.
        MeshBuilder mb;
        mb.loft({{glm::vec3(0, 0, 0), 1.0f, 1.0f, glm::vec3(0.06f, 0.06f, 0.07f)}, {glm::vec3(0, 0, 1), 1.0f, 1.0f, glm::vec3(0.06f, 0.06f, 0.07f)}},
                {1, 0, 0}, {0, 1, 0}, 8, Material::Metal, false, false);
        for (auto& v : mb.data().vertices)
            v.uv = glm::vec2(0.35f, 0.0f);
        m_blank = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // Cork handle with a rubber butt cap, and the reel: spool, body, bail, crank.
        MeshBuilder mb;
        mb.loft({{glm::vec3(0, 0, 0.0f), 0.016f, 0.016f, glm::vec3(0.1f, 0.1f, 0.1f)},
                 {glm::vec3(0, 0, 0.03f), 0.015f, 0.015f, glm::vec3(0.1f, 0.1f, 0.1f)},
                 {glm::vec3(0, 0, 0.031f), 0.014f, 0.014f, glm::vec3(0.62f, 0.48f, 0.32f)},
                 {glm::vec3(0, 0, 0.22f), 0.0125f, 0.0125f, glm::vec3(0.62f, 0.48f, 0.32f)},
                 {glm::vec3(0, 0, 0.30f), 0.011f, 0.011f, glm::vec3(0.12f, 0.12f, 0.13f)},
                 {glm::vec3(0, 0, 0.40f), 0.012f, 0.012f, glm::vec3(0.6f, 0.47f, 0.31f)},
                 {glm::vec3(0, 0, 0.45f), 0.009f, 0.009f, glm::vec3(0.6f, 0.47f, 0.31f)}},
                {1, 0, 0}, {0, 1, 0}, 10, Material::Plain);
        m_handle = std::make_unique<redline::Mesh>(mb.data());
        MeshBuilder reel;
        // Reel foot down from the seat, the body, the spool facing up the rod.
        reel.box(glm::vec3(-0.004f, -0.06f, 0.24f), glm::vec3(0.004f, -0.012f, 0.27f), glm::vec3(0.15f, 0.15f, 0.16f), Material::Metal);
        reel.ellipsoid(glm::vec3(0.0f, -0.075f, 0.25f), glm::vec3(0.028f, 0.03f, 0.035f), glm::vec3(0.2f, 0.2f, 0.22f), Material::Metal, 12, 8);
        reel.loft({{glm::vec3(0, -0.08f, 0.28f), 0.026f, 0.026f, glm::vec3(0.55f, 0.56f, 0.6f)},
                   {glm::vec3(0, -0.08f, 0.31f), 0.026f, 0.026f, glm::vec3(0.55f, 0.56f, 0.6f)},
                   {glm::vec3(0, -0.08f, 0.315f), 0.02f, 0.02f, glm::vec3(0.25f, 0.5f, 0.35f)}},
                  {1, 0, 0}, {0, 1, 0}, 14, Material::Metal);
        reel.box(glm::vec3(-0.05f, -0.08f, 0.245f), glm::vec3(-0.03f, -0.074f, 0.255f), glm::vec3(0.2f, 0.2f, 0.2f), Material::Metal);
        reel.ellipsoid(glm::vec3(-0.055f, -0.095f, 0.25f), glm::vec3(0.006f, 0.012f, 0.006f), glm::vec3(0.1f, 0.1f, 0.1f), Material::Plain, 8, 6);
        for (auto& v : reel.data().vertices)
            if (int(v.material) == int(Material::Metal))
                v.uv = glm::vec2(0.4f, 0.0f);
        m_reel = std::make_unique<redline::Mesh>(reel.data());
    }
    {
        // Line: a unit tube, scaled out to each stretch (12 lb mono, a pale green-clear).
        MeshBuilder mb;
        mb.loft({{glm::vec3(0, 0, 0), 1.0f, 1.0f, glm::vec3(0.78f, 0.86f, 0.78f)}, {glm::vec3(0, 0, 1), 1.0f, 1.0f, glm::vec3(0.78f, 0.86f, 0.78f)}},
                {1, 0, 0}, {0, 1, 0}, 4, Material::Plain, false, false);
        m_line = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A red-and-white bobber with its stem.
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0, 0.012f, 0), glm::vec3(0.022f, 0.02f, 0.022f), glm::vec3(0.75f, 0.08f, 0.06f), Material::Plain, 14, 7);
        size_t i0 = mb.vertexCount();
        mb.ellipsoid(glm::vec3(0, -0.004f, 0), glm::vec3(0.0215f, 0.017f, 0.0215f), glm::vec3(0.92f, 0.92f, 0.9f), Material::Plain, 14, 7);
        for (size_t i = i0; i < mb.data().vertices.size(); ++i)
            if (mb.data().vertices[i].position.y > 0.004f)
                mb.data().vertices[i].position.y = 0.004f;
        mb.cylinder(glm::vec3(0, 0.03f, 0), 0.0025f, 0.03f, glm::vec3(0.9f, 0.9f, 0.9f), Material::Plain, 6);
        m_bobber = std::make_unique<redline::Mesh>(mb.data());
    }
    for (int k = 0; k < wildlife::LureCount; ++k) {
        // The lures, nose along +z.
        MeshBuilder mb;
        switch (k) {
        case wildlife::LureWorm: // a hook threaded with a nightcrawler
            mb.loft({{glm::vec3(0, 0, -0.04f), 0.002f, 0.002f, glm::vec3(0.55f, 0.32f, 0.3f)},
                     {glm::vec3(0.01f, -0.005f, -0.01f), 0.0035f, 0.0035f, glm::vec3(0.6f, 0.34f, 0.32f)},
                     {glm::vec3(-0.008f, -0.012f, 0.02f), 0.0035f, 0.0035f, glm::vec3(0.6f, 0.34f, 0.32f)},
                     {glm::vec3(0.0f, -0.02f, 0.05f), 0.002f, 0.002f, glm::vec3(0.5f, 0.3f, 0.28f)}},
                    {1, 0, 0}, {0, 1, 0}, 6, Material::Blood);
            break;
        case wildlife::LureSpinner: // a brass blade beside a body of beads, treble behind
            mb.ellipsoid(glm::vec3(0, 0, 0), glm::vec3(0.004f, 0.004f, 0.012f), glm::vec3(0.2f, 0.2f, 0.22f), Material::Metal, 8, 6);
            mb.ellipsoid(glm::vec3(0.008f, 0, 0.012f), glm::vec3(0.008f, 0.0015f, 0.014f), glm::vec3(0.85f, 0.65f, 0.25f), Material::Metal, 10, 4);
            mb.box(glm::vec3(-0.0015f, -0.006f, -0.03f), glm::vec3(0.0015f, 0.006f, -0.014f), glm::vec3(0.3f, 0.3f, 0.32f), Material::Metal);
            break;
        case wildlife::LureCrankbait: // a fat shad-shaped plug with a lip and two trebles
            mb.ellipsoid(glm::vec3(0, 0, 0), glm::vec3(0.009f, 0.013f, 0.03f), glm::vec3(0.82f, 0.72f, 0.2f), Material::Paint, 12, 8);
            mb.box(glm::vec3(-0.008f, -0.016f, 0.028f), glm::vec3(0.008f, -0.002f, 0.04f), glm::vec3(0.8f, 0.85f, 0.85f), Material::CarGlass);
            mb.box(glm::vec3(-0.001f, -0.024f, -0.005f), glm::vec3(0.001f, -0.012f, 0.005f), glm::vec3(0.3f, 0.3f, 0.32f), Material::Metal);
            break;
        case wildlife::LureJig: // a round lead head and a curly soft-plastic tail
            mb.ellipsoid(glm::vec3(0, 0, 0.012f), glm::vec3(0.007f, 0.007f, 0.007f), glm::vec3(0.12f, 0.12f, 0.12f), Material::Paint, 10, 8);
            mb.loft({{glm::vec3(0, 0, 0.006f), 0.005f, 0.005f, glm::vec3(0.25f, 0.45f, 0.2f)},
                     {glm::vec3(0, 0, -0.02f), 0.004f, 0.004f, glm::vec3(0.25f, 0.45f, 0.2f)},
                     {glm::vec3(0.006f, 0, -0.04f), 0.002f, 0.004f, glm::vec3(0.25f, 0.45f, 0.2f)}},
                    {1, 0, 0}, {0, 1, 0}, 8, Material::Blood);
            break;
        case wildlife::LureSpoon: // a hammered silver spoon
            mb.ellipsoid(glm::vec3(0, 0, 0), glm::vec3(0.012f, 0.003f, 0.03f), glm::vec3(0.85f, 0.85f, 0.88f), Material::Metal, 12, 4);
            break;
        default: // cut bait: a chunk of fish on a circle hook
            mb.box(glm::vec3(-0.01f, -0.006f, -0.015f), glm::vec3(0.01f, 0.006f, 0.015f), glm::vec3(0.72f, 0.5f, 0.45f), Material::Blood);
            break;
        }
        for (auto& v : mb.data().vertices)
            if (int(v.material) == int(Material::Metal))
                v.uv = glm::vec2(0.15f, 0.0f);
        m_lures.push_back(std::make_unique<redline::Mesh>(mb.data()));
    }
}

FishingView::~FishingView() = default;

void FishingView::drawFish(FishKind kind, float cm, const glm::vec3& at, float yaw, float pitch, float roll, float phase, float beat,
                           std::vector<redline::MeshInstance>& out) const
{
    const float L = cm * 0.01f;
    const float bodyLen = 0.84f * L;
    const glm::vec3 fwd(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd) + glm::vec3(1e-5f, 0, 0));
    const glm::vec3 nose = at + fwd * (bodyLen * 0.45f);
    // The spine: the head nearly still, the swing growing toward the tail (a carangiform wave).
    glm::vec3 pts[kSegments + 1];
    for (int i = 0; i <= kSegments; ++i) {
        const float s = float(i) / float(kSegments);
        const float amp = L * (0.015f + 0.11f * s * s) * (0.35f + 0.65f * beat);
        const float lat = amp * std::sin(phase - s * 5.2f);
        pts[i] = nose - fwd * (bodyLen * s) + side * lat;
    }
    const int base = int(kind) * kSegments;
    for (int i = 0; i < kSegments; ++i) {
        const glm::vec3 front = pts[i], back = pts[i + 1];
        const glm::mat3 m = basisFor(front - back, roll) * L;
        out.push_back({m_fishParts[size_t(base + i)].get(), m, back});
    }
}

void FishingView::draw(const wildlife::FishSystem& fish, const Fishing& rod, float time, float blend, const glm::vec3& viewPos,
                       const redline::Frustum& view, std::vector<redline::MeshInstance>& out)
{
    (void)time;
    for (const wildlife::Fish& f : fish.fish()) {
        const glm::vec3 p = glm::mix(f.previous, f.position, blend);
        if (glm::distance(p, viewPos) > drawDistance)
            continue;
        redline::Bounds b;
        b.include(p - glm::vec3(f.cm * 0.01f));
        b.include(p + glm::vec3(f.cm * 0.01f));
        if (!view.intersects(b))
            continue;
        drawFish(f.kind, f.cm, p, f.yaw, f.pitch, f.roll, f.tailPhase, f.beat, out);
    }
    // Frogs and turtles on the banks and in the shallows.
    for (const wildlife::Herp& h : fish.herps()) {
        const glm::vec3 p = glm::mix(h.previous, h.position, blend);
        if (glm::distance(p, viewPos) > drawDistance)
            continue;
        const wildlife::HerpInfo& info = wildlife::herpInfo(h.kind);
        const float L = info.length * h.size;
        redline::Bounds b;
        b.include(p - glm::vec3(L * 2.0f));
        b.include(p + glm::vec3(L * 2.0f));
        if (!view.intersects(b))
            continue;
        float yaw = h.yaw;
        float pitch = 0.0f;
        if (h.state == wildlife::HerpState::Hop && glm::length(h.velocity) > 0.1f)
            pitch = -std::atan2(h.velocity.y, glm::length(glm::vec2(h.velocity.x, h.velocity.z))) * 0.7f;
        const glm::mat3 m = glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(pitch, glm::vec3(1, 0, 0))) * L;
        const bool leap = !info.turtle && (h.state == wildlife::HerpState::Hop || h.legs > 0.5f);
        out.push_back({(leap ? m_herpLeap : m_herpSit)[size_t(h.kind)].get(), m, p});
        if (h.calling > 0.0f) {
            // The throat balloons with each call.
            const float puff = std::sin(std::min(h.calling, 1.0f) * 3.14159f) * L * (h.kind == wildlife::HerpKind::Bullfrog ? 0.2f : 0.12f);
            const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
            out.push_back({m_throat.get(), glm::mat3(puff), p + fwd * (L * 0.3f) + glm::vec3(0.0f, L * 0.12f, 0.0f)});
        }
    }
    if (!rod.active())
        return;
    // The rod: the cork handle and reel at the hands, then the blank bending along a curve
    // from the handle to the tip (stiff butt, soft tip).
    const glm::vec3 butt = rod.butt(), hand = rod.reelHand(), tip = rod.tip();
    glm::vec3 axis = hand - butt;
    axis = glm::length(axis) > 1e-4f ? glm::normalize(axis) : glm::vec3(0, 1, 0);
    const glm::mat3 handleBasis = basisFor(axis, 0.0f);
    out.push_back({m_handle.get(), handleBasis, butt});
    out.push_back({m_reel.get(), handleBasis, butt});
    const glm::vec3 handleEnd = butt + axis * 0.45f;
    const float straightLen = 2.1f - 0.45f;
    const glm::vec3 mid = handleEnd + axis * (straightLen * 0.55f);
    glm::vec3 prev = handleEnd;
    constexpr int kRodPieces = 6;
    for (int i = 1; i <= kRodPieces; ++i) {
        const float t = float(i) / float(kRodPieces);
        // Quadratic curve: the butt follows the handle, the tip goes where it's pulled.
        const glm::vec3 p = (1.0f - t) * (1.0f - t) * handleEnd + 2.0f * (1.0f - t) * t * mid + t * t * tip;
        const float radius = glm::mix(0.0065f, 0.0018f, t);
        out.push_back({m_blank.get(), stretch(prev, p, radius), prev});
        prev = p;
    }
    // The line from the tip, the bobber, the lure.
    std::vector<glm::vec3> line;
    rod.linePoints(line);
    for (size_t i = 0; i + 1 < line.size(); ++i)
        out.push_back({m_line.get(), stretch(line[i], line[i + 1], 0.0011f), line[i]});
    const RodState st = rod.state();
    if (rod.bobber() && st == RodState::Fishing) {
        out.push_back({m_bobber.get(), glm::mat3(1.0f), rod.bobberPosition()});
        out.push_back({m_line.get(), stretch(rod.bobberPosition(), rod.lurePosition(), 0.0008f), rod.bobberPosition()});
    }
    if (st == RodState::Flying || st == RodState::Fishing || st == RodState::Ready || st == RodState::Loading) {
        glm::vec3 at = rod.lurePosition();
        glm::vec3 dir = tip - at;
        if (st == RodState::Ready || st == RodState::Loading) {
            at = tip - glm::vec3(0.0f, 0.25f, 0.0f); // hanging a little below the tip
            dir = glm::vec3(0, 1, 0);
            out.push_back({m_line.get(), stretch(tip, at, 0.0011f), tip});
        }
        out.push_back({m_lures[size_t(rod.lureKind())].get(), basisFor(dir, 0.0f), at});
    }
    // A landed fish, held up across the body to look at.
    if (const wildlife::Fish* held = rod.held()) {
        const glm::vec3 fwd(std::sin(rod.facing()), 0.0f, std::cos(rod.facing()));
        const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
        const glm::vec3 at = rod.reelHand() + fwd * 0.25f + glm::vec3(0.0f, 0.05f, 0.0f);
        const float yaw = std::atan2(right.x, right.z);
        const float wriggle = 0.4f + 0.3f * std::sin(time * 3.0f);
        drawFish(held->kind, held->cm, at, yaw, 0.05f, 0.0f, time * 6.0f, wriggle, out);
    }
}

} // namespace sandbox::hunting
