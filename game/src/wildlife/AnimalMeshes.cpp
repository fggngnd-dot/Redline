#include "AnimalMeshes.h"

#include "World.h"
#include "Ecology.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::wildlife {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;

float fract(float x) { return x - std::floor(x); }

// A bird's body (facing +Z, the origin at its middle), built from its kind's numbers.
void birdBody(MeshBuilder& mb, const BirdInfo& b)
{
    const float L = b.size;
    const float girth = L * 0.2f;
    const Material M = Material::Plain;
    // The body: tail end to breast.
    mb.loft({{{0, 0.0f, -L * 0.48f}, girth * 0.15f, girth * 0.12f, b.tail},
             {{0, 0.0f, -L * 0.32f}, girth * 0.65f, girth * 0.6f, b.body},
             {{0, 0.0f, -L * 0.05f}, girth, girth * 0.95f, b.body},
             {{0, -girth * 0.05f, L * 0.18f}, girth * 0.88f, girth * 0.9f, b.belly},
             {{0, girth * 0.1f, L * 0.34f}, girth * 0.45f, girth * 0.48f, b.belly}},
            {1, 0, 0}, {0, 1, 0}, 12, M);
    // Neck and head: long necks rise in an S (herons, cranes, flamingos, ostriches).
    const glm::vec3 neckBase(0, girth * 0.25f, L * 0.3f);
    glm::vec3 headPos;
    if (b.neck > 0.15f) {
        const float n = b.neck;
        const glm::vec3 p1 = neckBase + glm::vec3(0, n * 0.45f, n * 0.25f), p2 = neckBase + glm::vec3(0, n * 0.75f, n * 0.05f),
                        p3 = neckBase + glm::vec3(0, n, n * 0.15f);
        const float nr = std::max(girth * 0.28f, 0.015f);
        mb.loft({{neckBase, nr * 1.4f, nr * 1.4f, b.body}, {p1, nr, nr, b.head}, {p2, nr * 0.9f, nr * 0.9f, b.head}, {p3, nr * 0.95f, nr, b.head}},
                {1, 0, 0}, {0, 0, 1}, 8, M);
        headPos = p3 + glm::vec3(0, nr * 0.3f, nr * 0.6f);
    } else {
        headPos = neckBase + glm::vec3(0, girth * 0.35f + b.neck * 0.5f, girth * 0.4f + b.neck);
    }
    const float hr = std::max(girth * (b.neck > 0.15f ? 0.42f : 0.62f), 0.018f);
    mb.ellipsoid(headPos, glm::vec3(hr * 0.9f, hr, hr * 1.15f), b.head, M, 10, 7);
    // Eyes.
    for (float sd : {1.0f, -1.0f})
        mb.ellipsoid(headPos + glm::vec3(sd * hr * 0.75f, hr * 0.25f, hr * 0.35f), glm::vec3(hr * 0.18f),
                     b.kind == BirdKind::Owl ? glm::vec3(0.9f, 0.7f, 0.1f) : glm::vec3(0.02f), M, 6, 4);
    // Beak.
    const glm::vec3 bb = headPos + glm::vec3(0, -hr * 0.1f, hr * 1.0f);
    const float bl = b.beakLength;
    switch (b.beak) {
    case Beak::Hook:
        mb.loft({{bb, hr * 0.35f, hr * 0.4f, b.beakColour}, {bb + glm::vec3(0, -bl * 0.1f, bl * 0.7f), hr * 0.2f, hr * 0.25f, b.beakColour},
                 {bb + glm::vec3(0, -bl * 0.55f, bl), hr * 0.04f, hr * 0.04f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        break;
    case Beak::Flat:
        mb.loft({{bb, hr * 0.45f, hr * 0.25f, b.beakColour}, {bb + glm::vec3(0, -bl * 0.1f, bl), hr * 0.4f, hr * 0.12f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        break;
    case Beak::Spear:
        mb.loft({{bb, hr * 0.3f, hr * 0.3f, b.beakColour}, {bb + glm::vec3(0, -bl * 0.05f, bl), hr * 0.02f, hr * 0.02f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        break;
    case Beak::Pouch: // a pelican's great bill with the pouch hanging under it
        mb.loft({{bb, hr * 0.35f, hr * 0.2f, b.beakColour}, {bb + glm::vec3(0, -bl * 0.05f, bl), hr * 0.25f, hr * 0.12f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        mb.ellipsoid(bb + glm::vec3(0, -hr * 0.45f, bl * 0.45f), glm::vec3(hr * 0.3f, hr * 0.45f, bl * 0.45f), b.beakColour * 0.8f, M, 8, 5);
        break;
    case Beak::Bent: // a flamingo's bill, bent down in the middle
        mb.loft({{bb, hr * 0.35f, hr * 0.35f, glm::vec3(0.9f, 0.85f, 0.8f)}, {bb + glm::vec3(0, -bl * 0.05f, bl * 0.5f), hr * 0.3f, hr * 0.3f, glm::vec3(0.9f, 0.85f, 0.8f)},
                 {bb + glm::vec3(0, -bl * 0.6f, bl * 0.85f), hr * 0.12f, hr * 0.12f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        break;
    case Beak::Parrot:
        mb.loft({{bb, hr * 0.45f, hr * 0.55f, b.beakColour}, {bb + glm::vec3(0, -bl * 0.2f, bl * 0.6f), hr * 0.3f, hr * 0.35f, b.beakColour},
                 {bb + glm::vec3(0, -bl * 0.9f, bl * 0.75f), hr * 0.05f, hr * 0.05f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        break;
    case Beak::Short:
    default:
        mb.loft({{bb, hr * 0.3f, hr * 0.3f, b.beakColour}, {bb + glm::vec3(0, -bl * 0.1f, bl), hr * 0.03f, hr * 0.03f, b.beakColour}},
                {1, 0, 0}, {0, 1, 0}, 6, M);
        break;
    }
    if (b.crest) // a crest or an owl's ear tufts
        for (float sd : {1.0f, -1.0f}) {
            const glm::vec3 c0 = headPos + glm::vec3(sd * hr * (b.kind == BirdKind::Owl ? 0.5f : 0.1f), hr * 0.8f, -hr * 0.2f);
            mb.loft({{c0, hr * 0.15f, hr * 0.15f, b.head}, {c0 + glm::vec3(sd * hr * 0.1f, hr * 0.7f, -hr * 0.5f), hr * 0.02f, hr * 0.02f, b.head * 0.8f}},
                    {1, 0, 0}, {0, 0, 1}, 4, M);
        }
    if (b.wattle)
        mb.ellipsoid(headPos + glm::vec3(0, -hr * 0.9f, hr * 0.5f), glm::vec3(hr * 0.25f, hr * 0.5f, hr * 0.25f), glm::vec3(0.75f, 0.12f, 0.1f), M, 6, 4);
    if (b.kind == BirdKind::Goose) // the white chinstrap
        for (float sd : {1.0f, -1.0f})
            mb.ellipsoid(headPos + glm::vec3(sd * hr * 0.5f, -hr * 0.2f, 0.0f), glm::vec3(hr * 0.5f, hr * 0.6f, hr * 0.7f), glm::vec3(0.95f), M, 6, 4);
    if (b.kind == BirdKind::Pheasant) // the white neck ring
        mb.loft({{neckBase + glm::vec3(0, girth * 0.3f, girth * 0.25f), girth * 0.42f, girth * 0.42f, glm::vec3(0.95f)},
                 {neckBase + glm::vec3(0, girth * 0.4f, girth * 0.35f), girth * 0.4f, girth * 0.4f, glm::vec3(0.95f)}},
                {1, 0, 0}, {0, 1, 0}, 8, M, false, false);
    // The tail: a fan, or long streamers.
    const float tl = b.tailLength;
    const glm::vec3 t0(0, 0.0f, -L * 0.42f);
    if (b.fanTail) {
        // Folded down behind (the train); the display fan is drawn as its own part.
        mb.loft({{t0, girth * 0.35f, girth * 0.12f, b.tail}, {t0 + glm::vec3(0, -tl * 0.1f, -tl * 0.6f), girth * 0.55f, girth * 0.08f, b.tail},
                 {t0 + glm::vec3(0, -tl * 0.18f, -tl), girth * 0.3f, girth * 0.05f, b.tail}},
                {1, 0, 0}, {0, 1, 0}, 8, M);
    } else {
        const float w = std::max(girth * 0.45f, tl * 0.3f);
        mb.triangle(t0, t0 + glm::vec3(w, 0.0f, -tl), t0 + glm::vec3(-w, 0.0f, -tl), b.tail, M);
        mb.triangle(t0, t0 + glm::vec3(-w, 0.0f, -tl), t0 + glm::vec3(w, 0.0f, -tl), b.tail, M);
    }
}

void birdWing(MeshBuilder& mb, const BirdInfo& info)
{
    const float span = info.span, chord = info.chord;
    const glm::vec3 c = info.wing, tip = info.wingTip;
    // Leading edge straight out, trailing edge tapering to the fingered tip.
    const glm::vec3 a(0, 0, chord * 0.4f), b(span * 0.55f, 0.01f, chord * 0.42f), t(span, 0.0f, -chord * 0.05f), d(span * 0.55f, 0.0f, -chord * 0.58f),
        e(0, 0, -chord * 0.6f);
    for (int side = 0; side < 2; ++side) {
        auto tri = [&](glm::vec3 p, glm::vec3 q, glm::vec3 r, glm::vec3 col) {
            if (side == 0)
                mb.triangle(p, q, r, col, Material::Plain);
            else
                mb.triangle(p, r, q, col * 0.85f, Material::Plain);
        };
        tri(a, b, e, c);
        tri(b, d, e, c);
        tri(b, t, d, tip);
    }
}

// One leg, hanging down from the hip at the origin: thigh, shank and three toes.
void birdLeg(MeshBuilder& mb, const BirdInfo& b)
{
    const float L = std::max(b.legLength, 0.04f);
    const float r = std::max(0.006f, L * (b.kind == BirdKind::Ostrich ? 0.06f : 0.035f));
    const glm::vec3 knee(0, -L * 0.45f, -L * 0.05f), foot(0, -L * 0.98f, 0.0f);
    mb.loft({{glm::vec3(0, 0, 0), r * 2.2f, r * 2.2f, b.body}, {knee, r * 1.3f, r * 1.3f, b.legColour}, {foot, r, r, b.legColour}},
            {1, 0, 0}, {0, 0, 1}, 6, Material::Plain);
    for (int t = 0; t < 3; ++t) {
        const float ang = (float(t) - 1.0f) * 0.45f;
        const glm::vec3 dir(std::sin(ang), 0.0f, std::cos(ang));
        mb.loft({{foot, r * 0.8f, r * 0.8f, b.legColour}, {foot + dir * (L * 0.22f + 0.02f), r * 0.3f, r * 0.3f, b.legColour}},
                {0, 1, 0}, glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0))), 4, Material::Plain);
    }
}

// A turkey's or peacock's display fan: a half-disc standing up behind the body.
void birdFan(MeshBuilder& mb, const BirdInfo& b)
{
    const float R = std::max(b.tailLength * (b.kind == BirdKind::Peafowl ? 1.0f : 1.4f), 0.2f);
    const int n = 18;
    for (int i = 0; i < n; ++i) {
        const float a0 = -1.45f + 2.9f * float(i) / float(n), a1 = -1.45f + 2.9f * float(i + 1) / float(n);
        const glm::vec3 p0(std::sin(a0) * R, std::cos(a0) * R, 0.0f), p1(std::sin(a1) * R, std::cos(a1) * R, 0.0f);
        const glm::vec3 inner = b.kind == BirdKind::Peafowl ? glm::vec3(0.1f, 0.4f, 0.3f) : b.tail;
        mb.triangle(glm::vec3(0.0f), p0, p1, inner, Material::Plain);
        mb.triangle(glm::vec3(0.0f), p1, p0, inner * 0.8f, Material::Plain);
        // The eyes on a peacock's train, the pale band on a turkey's.
        const glm::vec3 band = b.kind == BirdKind::Peafowl ? glm::vec3(0.1f, 0.2f, 0.7f) : glm::vec3(0.75f, 0.65f, 0.5f);
        const glm::vec3 q0 = p0 * 0.82f + glm::vec3(0, 0, 0.003f), q1 = p1 * 0.82f + glm::vec3(0, 0, 0.003f);
        mb.triangle(q0, p0 + glm::vec3(0, 0, 0.003f), p1 + glm::vec3(0, 0, 0.003f), band, Material::Plain);
        mb.triangle(q0, p1 + glm::vec3(0, 0, 0.003f), q1, band, Material::Plain);
    }
}

// A snake segment: a tube from z = 0 (the tail side) to z = len (the head side), coloured by its kind's markings.
void snakeSegment(MeshBuilder& mb, const SnakeInfo& s, int index)
{
    const float len = s.length / float(kSnakePoints - 1);
    auto radiusAt = [&](float t) { // t: 0 head .. 1 tail tip
        const float body = t < 0.08f ? glm::mix(0.6f, 1.0f, t / 0.08f) : t < 0.6f ? 1.0f : glm::mix(1.0f, 0.12f, (t - 0.6f) / 0.4f);
        return s.girth * body;
    };
    const float tFront = float(index) / float(kSnakePoints - 1), tBack = float(index + 1) / float(kSnakePoints - 1);
    const int rings = 4, around = 10;
    MeshBuilder part;
    std::vector<redline::LoftRing> rr;
    for (int k = 0; k <= rings; ++k) {
        const float f = float(k) / float(rings);
        const float t = glm::mix(tBack, tFront, f);
        rr.push_back({glm::vec3(0.0f, 0.0f, len * f * 1.04f - len * 0.02f), radiusAt(t) * 1.1f, radiusAt(t) * 0.9f, glm::vec3(1.0f)});
    }
    const size_t first = mb.vertexCount();
    mb.loft(rr, {1, 0, 0}, {0, 1, 0}, around, Material::Plain, false, index + 1 == kSnakePoints - 1);
    // Colour each vertex by where it sits along and around the body.
    auto& verts = mb.data().vertices;
    for (size_t i = first; i < verts.size(); ++i) {
        redline::Vertex& v = verts[i];
        const float f = std::clamp(v.position.z / len, 0.0f, 1.0f);
        const float t = glm::mix(tBack, tFront, f);
        const float up = v.normal.y, side = v.normal.x;
        glm::vec3 col = up < -0.35f ? s.belly : s.base;
        if (up >= -0.35f) {
            switch (s.marks) {
            case SnakeMarks::Bands: // dark chevrons across the back, tail black
                if (fract(t * 22.0f + std::abs(side) * 0.25f) < 0.28f)
                    col = s.mark;
                if (t > 0.85f && s.marks == SnakeMarks::Bands)
                    col = s.mark;
                break;
            case SnakeMarks::Hourglass: // wide on the flanks, pinched over the spine
                if (fract(t * 14.0f) < 0.22f + 0.22f * std::abs(side))
                    col = s.mark;
                break;
            case SnakeMarks::Blotches: { // a python's big dark blotches with pale edges
                const float u = t * 16.0f + (side > 0.0f ? 0.5f : 0.0f) * (std::abs(side) > 0.5f ? 1.0f : 0.0f);
                const float g = fract(u);
                if (g > 0.15f && g < 0.75f && (std::abs(side) < 0.35f || std::abs(side) > 0.7f))
                    col = s.mark;
                break;
            }
            case SnakeMarks::Saddles: // a cobra's pale bands toward the tail
                if (t > 0.3f && fract(t * 26.0f) < 0.18f)
                    col = s.mark;
                break;
            default: break;
            }
        }
        if (t > 0.97f && s.marks == SnakeMarks::Bands && s.venomous && s.length > 1.1f)
            col = glm::vec3(0.7f, 0.62f, 0.48f); // the rattle
        const float speck = fract(std::sin(float(i) * 12.9898f) * 43758.5453f);
        v.color = glm::clamp(col * (0.92f + 0.16f * speck), glm::vec3(0.0f), glm::vec3(1.0f));
    }
}

// A snake's head: wedge-shaped for the pit vipers, narrow for the rest; +Z forward, origin at the neck.
void snakeHead(MeshBuilder& mb, const SnakeInfo& s)
{
    const float g = s.girth;
    const bool viper = s.venomous && !s.hood;
    const float hl = g * (viper ? 3.2f : 2.6f), hw = g * (viper ? 1.25f : 0.9f), hh = g * 0.6f;
    mb.loft({{glm::vec3(0, 0, -g * 0.3f), g * 0.6f, g * 0.55f, s.head},
             {glm::vec3(0, 0, hl * 0.35f), hw, hh, s.head},
             {glm::vec3(0, -hh * 0.1f, hl * 0.8f), hw * 0.65f, hh * 0.75f, s.head},
             {glm::vec3(0, -hh * 0.2f, hl), hw * 0.25f, hh * 0.35f, s.head}},
            {1, 0, 0}, {0, 1, 0}, 10, Material::Plain);
    for (float sd : {1.0f, -1.0f})
        mb.ellipsoid(glm::vec3(sd * hw * 0.62f, hh * 0.35f, hl * 0.55f), glm::vec3(g * 0.22f), glm::vec3(0.6f, 0.5f, 0.1f), Material::Plain, 6, 4);
    // The forked tongue, flicking.
    mb.loft({{glm::vec3(0, -hh * 0.2f, hl * 0.95f), g * 0.06f, g * 0.03f, glm::vec3(0.6f, 0.05f, 0.08f)},
             {glm::vec3(0, -hh * 0.3f, hl + g * 1.2f), g * 0.02f, g * 0.01f, glm::vec3(0.6f, 0.05f, 0.08f)}},
            {1, 0, 0}, {0, 1, 0}, 4, Material::Plain);
}

// A cobra's hood: a flat oval spread behind the head (origin at its middle, facing +Z).
void snakeHood(MeshBuilder& mb, const SnakeInfo& s)
{
    const float g = s.girth;
    mb.ellipsoid(glm::vec3(0.0f), glm::vec3(g * 3.2f, g * 4.0f, g * 0.4f), s.base, Material::Plain, 14, 6);
    mb.ellipsoid(glm::vec3(0.0f, -g * 0.5f, g * 0.25f), glm::vec3(g * 1.6f, g * 2.6f, g * 0.25f), s.belly, Material::Plain, 10, 5);
}

redline::MeshData mirrored(const redline::MeshData& m)
{
    redline::MeshData out = m;
    for (redline::Vertex& v : out.vertices) {
        v.position.x = -v.position.x;
        v.normal.x = -v.normal.x;
    }
    for (size_t i = 0; i + 2 < out.indices.size(); i += 3)
        std::swap(out.indices[i + 1], out.indices[i + 2]);
    out.bounds = redline::Bounds{};
    for (const redline::Vertex& v : out.vertices)
        out.bounds.include(v.position);
    return out;
}

} // namespace

AnimalMeshes::AnimalMeshes()
{
    for (int k = 0; k < kBirdKindCount; ++k) {
        const BirdInfo& info = birdInfo(BirdKind(k));
        MeshBuilder body, wing, leg, fan;
        birdBody(body, info);
        birdWing(wing, info);
        birdLeg(leg, info);
        if (info.fanTail)
            birdFan(fan, info);
        else
            fan.triangle(glm::vec3(0.0f), glm::vec3(0.001f, 0, 0), glm::vec3(0, 0.001f, 0), glm::vec3(0.0f), Material::Plain);
        m_birdParts.push_back(std::make_unique<redline::Mesh>(body.data()));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(wing.data()));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(mirrored(wing.data())));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(leg.data()));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(fan.data()));
    }
    for (int k = 0; k < kSnakeKindCount; ++k) {
        const SnakeInfo& info = snakeInfo(SnakeKind(k));
        for (int i = 0; i < kSnakePoints - 1; ++i) {
            MeshBuilder mb;
            snakeSegment(mb, info, i);
            m_snakeParts.push_back(std::make_unique<redline::Mesh>(mb.data()));
        }
        MeshBuilder head, hood;
        snakeHead(head, info);
        if (info.hood)
            snakeHood(hood, info);
        else
            hood.triangle(glm::vec3(0.0f), glm::vec3(0.001f, 0, 0), glm::vec3(0, 0.001f, 0), glm::vec3(0.0f), Material::Plain);
        m_snakeParts.push_back(std::make_unique<redline::Mesh>(head.data()));
        m_snakeParts.push_back(std::make_unique<redline::Mesh>(hood.data()));
    }
}

AnimalMeshes::~AnimalMeshes() = default;

size_t AnimalMeshes::triangles(int build) const
{
    return build >= 0 && size_t(build) < m_bodies.size() ? m_bodies[size_t(build)].full.bindPose.indices.size() / 3 : 0;
}

void AnimalMeshes::ensureBodies(const WildlifeSystem& w)
{
    while (int(m_bodies.size()) < w.buildCount()) {
        const AnimalBuild& b = w.build(int(m_bodies.size()));
        Body body;
        body.full = buildAnimalMesh(b.skeleton, true);
        body.light = buildAnimalMesh(b.skeleton, false);
        char msg[160];
        std::snprintf(msg, sizeof msg, "Animal body: %s%s, %zu triangles (%zu far)", b.skeleton.info().name,
                      b.legendary >= 0 ? " (legendary)" : b.look.male ? " (male)" : "", body.full.bindPose.indices.size() / 3,
                      body.light.bindPose.indices.size() / 3);
        redline::log::info(msg);
        m_bodies.push_back(std::move(body));
    }
}

namespace {

float smoothstep01(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Wildlife W5: what time and the scavengers do to a carcass, on the skinned vertices
// (relative to `anchor`). Each vertex is moved toward or away from the bone it hangs
// on: the gut balloons in the bloat, the flanks fall in where it's been eaten (the ribs
// showing through), the whole hide shrinks onto the frame as it dries, and at the end
// only the pale bones are left.
void carcassLook(const AnimalSkeleton& sk, const redline::SkinnedMeshData& skin, const Animal& a,
                 const std::array<BoneTransform, AnimalBoneCount>& at, const glm::vec3& anchor,
                 std::vector<redline::Vertex>& verts)
{
    const float h = a.decay, eaten = a.eaten;
    const float bloat = smoothstep01(14.0f, 44.0f, h) * (1.0f - smoothstep01(85.0f, 150.0f, h));
    const float rot = smoothstep01(60.0f, kRemainsHours, h);
    const float dry = smoothstep01(kRemainsHours * 0.8f, kRemainsHours * 1.8f, h);
    const float bare = smoothstep01(kBonesHours * 0.8f, kBonesHours * 1.3f, h);
    if (bloat <= 0.0f && rot <= 0.0f && eaten <= 0.01f && bare <= 0.0f && !a.dressed)
        return;
    glm::vec3 p0[AnimalBoneCount], p1[AnimalBoneCount];
    for (int b = 0; b < AnimalBoneCount; ++b) {
        p0[b] = at[size_t(b)].position - anchor;
        p1[b] = p0[b] + at[size_t(b)].rotation * (sk.end(b) - sk.joint(b));
    }
    const glm::vec3 boneCol(0.83f, 0.78f, 0.67f);
    const glm::vec3 meatFresh(0.46f, 0.07f, 0.06f), meatOld(0.24f, 0.08f, 0.06f), leather(0.21f, 0.16f, 0.11f);
    const size_t n = std::min(verts.size(), skin.weights.size());
    for (size_t i = 0; i < n; ++i) {
        redline::Vertex& v = verts[i];
        const redline::SkinWeights& sw = skin.weights[i];
        int b = sw.bone[0];
        float best = sw.weight[0];
        for (int k = 1; k < 4; ++k)
            if (sw.weight[size_t(k)] > best) {
                best = sw.weight[size_t(k)];
                b = sw.bone[size_t(k)];
            }
        if (b < 0 || b >= AnimalBoneCount)
            continue;
        const int mat = int(v.material + 0.5f);
        if (mat == int(redline::Material::Eye) && (rot > 0.2f || eaten > 0.5f)) {
            v.color = glm::vec3(0.08f, 0.06f, 0.05f); // the eyes go first
            v.material = float(redline::Material::Plain);
        }
        const glm::vec3 seg = p1[b] - p0[b];
        const float len2 = std::max(glm::dot(seg, seg), 1e-6f);
        const float t = std::clamp(glm::dot(v.position - p0[b], seg) / len2, 0.0f, 1.0f);
        const glm::vec3 q = p0[b] + seg * t;
        const glm::vec3 r = v.position - q;
        const bool torso = b == Pelvis || b == Chest;
        // Rump (0) to shoulders (1): scavengers open the belly and haunches first.
        const float along = b == Pelvis ? 0.5f * t : b == Chest ? 0.5f + 0.5f * t : 1.0f;
        const bool opened = torso && along < eaten * 1.35f;
        // Field dressed (W7): one long cut down the belly from the pelvis to the brisket, the
        // cavity open and empty, the edges of the hide rolled back.
        bool slit = false, slitEdge = false;
        if (a.dressed && torso && along > 0.12f && along < 0.86f) {
            const glm::vec3 belly = at[size_t(b)].rotation * glm::vec3(0.0f, -1.0f, 0.0f);
            const float down = glm::dot(r, belly) / std::max(glm::length(r), 1e-4f);
            slit = down > 0.62f;
            slitEdge = !slit && down > 0.48f;
        }
        const bool legGone = !torso && b != Head && b != Neck && eaten > 0.75f && (uint32_t(b) * 2654435761u >> 30) == 0u;
        float k = 1.0f;
        k *= 1.0f + (torso ? 0.38f : 0.06f) * bloat;
        if (opened)
            k *= 0.5f;
        if (legGone)
            k *= 0.3f;
        if (slit)
            k *= 0.72f; // the cavity sags in, empty
        k *= 1.0f - (torso ? 0.22f : 0.1f) * rot;
        k *= 1.0f - 0.35f * dry;
        k = glm::mix(k, torso ? 0.32f : 0.28f, bare);
        v.position = q + r * k;
        // Colour: dull and dark as it goes off, meat where it's opened (ribs showing),
        // dry leather over the bones, then the bones bleached.
        glm::vec3 col = v.color * (1.0f - 0.3f * rot);
        if (opened || legGone) {
            col = glm::mix(meatFresh, meatOld, std::clamp(h / 60.0f, 0.0f, 1.0f));
            if (b == Chest && eaten > 0.35f && std::fmod(t * 7.0f, 1.0f) < 0.4f)
                col = glm::mix(col, boneCol, 0.85f); // ribs
        }
        if (slit && !opened) {
            const glm::vec3 cavity(0.34f, 0.05f, 0.05f), fat(0.78f, 0.70f, 0.58f);
            col = glm::mix(cavity, meatOld, std::clamp(h / 90.0f, 0.0f, 1.0f));
            if (b == Chest && std::fmod(t * 7.0f, 1.0f) < 0.3f)
                col = glm::mix(col, fat, 0.22f); // the ribs inside, faint under the fat
        } else if (slitEdge && !opened) {
            col = glm::mix(col, glm::vec3(0.82f, 0.76f, 0.66f), 0.55f); // the pale hide rolled back
        }
        col = glm::mix(col, leather, dry * (opened ? 0.4f : 0.75f));
        col = glm::mix(col, boneCol, bare);
        v.color = col;
        // The hair slips off in patches as it rots, then it's all bare.
        if (mat == int(redline::Material::Fur)) {
            const float patch = float((uint32_t(i) * 2246822519u) >> 8) / float(1u << 24);
            if (opened || legGone || slit || slitEdge || bare > 0.3f || patch < rot * 0.7f + dry * 0.5f) {
                v.material = float(redline::Material::Plain);
                v.layer = -1.0f;
            }
        }
    }
}

} // namespace

void AnimalMeshes::draw(const WildlifeSystem& w, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
                        std::vector<redline::MeshInstance>& out)
{
    ensureBodies(w);
    for (auto& kv : m_slots)
        kv.second.seen = false;
    struct Item {
        const Animal* a;
        float dist;
    };
    std::vector<Item> items;
    for (const auto& ap : w.animals()) {
        const Animal& a = *ap;
        const glm::vec3 c = a.bones[Chest].position;
        const float d = glm::length(c - viewPos);
        if (d > drawDistance)
            continue;
        const float r = w.build(a.build).skeleton.length() + w.build(a.build).skeleton.height();
        redline::Bounds b;
        b.include(c - glm::vec3(r));
        b.include(c + glm::vec3(r));
        if (!view.intersects(b))
            continue;
        items.push_back({&a, d});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.dist < b.dist; });
    m_bones.resize(AnimalBoneCount);
    int detailedUsed = 0;
    for (const Item& it : items) {
        const Animal& a = *it.a;
        const bool detailed = (it.dist < nearDistance && detailedUsed < nearBodies) || a.legendary >= 0;
        detailedUsed += detailed ? 1 : 0;
        const Body& body = m_bodies[size_t(a.build)];
        const redline::SkinnedMeshData& skin = detailed ? body.full : body.light;
        Slot& slot = m_slots[a.id];
        slot.seen = true;
        const bool still = a.state == AnimalState::Dead && !a.ragdoll;
        // A carcass is re-skinned when its look moves on (W5): every few hours of rot, every
        // bit more eaten.
        const int decayKey = a.state == AnimalState::Dead
                                 ? std::min(int(a.decay / (a.decay < 120.0f ? 4.0f : 24.0f)), 400) + 1000 * int(a.eaten * 20.0f) +
                                       (a.dressed ? 100000 : 0)
                                 : -1;
        if (decayKey != slot.decayKey) {
            slot.decayKey = decayKey;
            slot.still = false;
        }
        if (!slot.mesh || slot.detailed != detailed || slot.skinned != a.skinned) {
            slot.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            slot.detailed = detailed;
            slot.still = false;
            slot.skinned = a.skinned;
        }
        auto at = [&](int b) {
            const BoneTransform& p = a.previous[size_t(b)];
            const BoneTransform& c = a.bones[size_t(b)];
            return BoneTransform{glm::mix(p.position, c.position, blend), glm::slerp(p.rotation, c.rotation, blend)};
        };
        const glm::vec3 anchor = at(Chest).position;
        if (!(still && slot.still)) {
            for (int b = 0; b < AnimalBoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            redline::Bounds bounds;
            redline::skinVertices(skin, m_bones, m_vertices, bounds);
            static const char* furDebug = std::getenv("REDLINE_FUR"); // "off": plain coats (to compare)
            if (furDebug && std::strcmp(furDebug, "off") == 0)
                for (redline::Vertex& v : m_vertices)
                    if (int(v.material + 0.5f) == int(redline::Material::Fur)) {
                        v.material = float(redline::Material::Plain);
                        v.layer = -1.0f;
                    }
            if (a.skinned) // the pelt's been taken: what's left is meat
                for (redline::Vertex& v : m_vertices) {
                    if (v.color.r + v.color.g + v.color.b > 0.25f || v.color.r > 0.1f)
                        v.color = glm::mix(v.color, glm::vec3(0.42f, 0.08f, 0.07f), 0.85f);
                    if (int(v.material + 0.5f) == int(redline::Material::Fur)) {
                        v.material = float(redline::Material::Plain);
                        v.layer = -1.0f;
                    }
                }
            if (a.state == AnimalState::Dead) {
                std::array<BoneTransform, AnimalBoneCount> pose;
                for (int b = 0; b < AnimalBoneCount; ++b)
                    pose[size_t(b)] = at(b);
                carcassLook(w.build(a.build).skeleton, skin, a, pose, anchor, m_vertices);
                for (const redline::Vertex& v : m_vertices)
                    bounds.include(v.position);
            }
            slot.mesh->updateVertices(m_vertices, bounds);
            slot.still = still;
        }
        out.push_back({slot.mesh.get(), glm::mat3(1.0f), anchor});
        // Fur shells: the same skinned body drawn again, pushed out layer by layer (the
        // shader keeps only the hairs that reach each layer). Most layers right up close.
        const SpeciesInfo& info = species(a.species);
        static const char* furShellDebug = std::getenv("REDLINE_FUR"); // "noshells": the undercoat only
        const bool shellsOn = !furShellDebug || (std::strcmp(furShellDebug, "noshells") != 0 && std::strcmp(furShellDebug, "off") != 0);
        if (shellsOn && detailed && !a.skinned && info.furLength > 0.0f && furShells > 0 && it.dist < furDistance &&
            !(a.state == AnimalState::Dead && (a.decay > kRemainsHours || a.eaten > 0.6f))) {
            const float nearness = 1.0f - std::clamp((it.dist - 4.0f) / std::max(furDistance - 4.0f, 1.0f), 0.0f, 1.0f);
            const int layers = std::max(3, int(std::round(float(furShells) * (0.3f + 0.7f * nearness))));
            const float share = coatShare(info, winter);
            for (int k = 1; k <= layers; ++k) {
                redline::MeshInstance shell{slot.mesh.get(), glm::mat3(1.0f), anchor};
                shell.params = glm::vec4(float(k) / float(layers), share, 1.0f / float(layers), 8192.0f);
                out.push_back(shell);
            }
        }
    }
    for (auto it = m_slots.begin(); it != m_slots.end();)
        it = it->second.seen ? std::next(it) : m_slots.erase(it);

    // Birds.
    constexpr int kBirdParts = 5;
    for (const Bird& b : w.birds()) {
        const glm::vec3 pos = glm::mix(b.previousPosition, b.position, blend);
        if (glm::length(pos - viewPos) > 500.0f)
            continue;
        const BirdInfo& info = birdInfo(b.kind);
        const int k = int(b.kind) * kBirdParts;
        const float yaw = b.yaw;
        const bool lyingDead = b.dead && b.landed;
        const glm::quat body = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(b.landed ? 0.0f : -b.bank, glm::vec3(0, 0, 1)) *
                               (lyingDead ? glm::angleAxis(1.5f, glm::vec3(0, 0, 1)) : glm::quat(1, 0, 0, 0));
        out.push_back({m_birdParts[size_t(k)].get(), glm::mat3_cast(body), pos});
        float flapAngle = b.flapRate > 0.0f ? std::sin(b.flap * 2.0f * kPi) * 0.85f : 0.12f;
        glm::quat folded(1, 0, 0, 0);
        if (b.landed || b.dead) {
            flapAngle = -0.2f;
            folded = glm::angleAxis(1.35f, glm::vec3(0, 1, 0));
        }
        if (info.flightless && b.landed && b.walkSpeed > 2.0f) { // an ostrich running holds its wings out
            flapAngle = 0.35f + std::sin(b.walk * 2.0f * kPi) * 0.1f;
            folded = glm::angleAxis(0.6f, glm::vec3(0, 1, 0));
        }
        const float shoulder = info.size * 0.16f;
        for (int side = 0; side < 2; ++side) {
            const float s = side == 0 ? 1.0f : -1.0f;
            const glm::quat wing = body * glm::angleAxis(-flapAngle * s, glm::vec3(0, 0, 1)) * (side == 0 ? glm::inverse(folded) : folded);
            out.push_back({m_birdParts[size_t(k + 1 + side)].get(), glm::mat3_cast(wing), pos + body * glm::vec3(s * shoulder, info.size * 0.06f, info.size * 0.08f)});
        }
        // Legs: walking on the ground, or trailing behind a flying heron.
        if (info.legLength > 0.0f && !lyingDead) {
            for (int side = 0; side < 2; ++side) {
                const float s = side == 0 ? 1.0f : -1.0f;
                glm::quat leg;
                if (b.landed) {
                    const float swing = std::sin((b.walk + 0.5f * float(side)) * 2.0f * kPi) * std::min(0.6f, b.walkSpeed * 0.5f + 0.0f);
                    leg = body * glm::angleAxis(swing, glm::vec3(1, 0, 0));
                } else {
                    leg = body * glm::angleAxis(info.wader ? -1.45f : -1.2f, glm::vec3(1, 0, 0));
                }
                out.push_back({m_birdParts[size_t(k + 3)].get(), glm::mat3_cast(leg), pos + body * glm::vec3(s * info.size * 0.07f, -info.size * 0.08f, 0.0f)});
            }
        }
        if (info.fanTail && b.display > 0.02f && !b.dead) {
            const glm::quat fan = body * glm::angleAxis(-0.25f, glm::vec3(1, 0, 0));
            const glm::mat3 m = glm::mat3_cast(fan) * b.display;
            out.push_back({m_birdParts[size_t(k + 4)].get(), m, pos + body * glm::vec3(0.0f, info.size * 0.05f, -info.size * 0.4f)});
        }
    }

    // Snakes.
    const int perSnake = kSnakePoints + 1; // segments, head, hood
    for (const Snake& sn : w.snakes()) {
        const glm::vec3 mid = sn.points[size_t(kSnakePoints / 2)];
        if (glm::length(mid - viewPos) > 160.0f)
            continue;
        redline::Bounds bnd;
        bnd.include(mid - glm::vec3(3.0f));
        bnd.include(mid + glm::vec3(3.0f));
        if (!view.intersects(bnd))
            continue;
        const SnakeInfo& info = snakeInfo(sn.kind);
        const int base = int(sn.kind) * perSnake;
        auto pointAt = [&](int i) { return glm::mix(sn.previous[size_t(i)], sn.points[size_t(i)], blend); };
        const bool dead = sn.state == SnakeState::Dead;
        for (int i = 0; i < kSnakePoints - 1; ++i) {
            glm::vec3 front = pointAt(i), back = pointAt(i + 1);
            if (i == kSnakePoints - 2 && info.rattle && sn.rattle > 0.2f) // the rattle buzzes
                back += glm::vec3(std::sin(w.time() * 70.0f) * 0.01f, 0.0f, 0.0f);
            glm::vec3 dir = front - back;
            const float len = glm::length(dir);
            if (len < 1e-4f)
                dir = glm::vec3(std::sin(sn.yaw), 0.0f, std::cos(sn.yaw));
            else
                dir /= len;
            const glm::quat q = glm::quatLookAtLH(dir, std::abs(dir.y) > 0.95f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
            glm::mat3 m = glm::mat3_cast(q) * sn.scale;
            if (dead)
                m = glm::mat3_cast(q * glm::angleAxis(2.6f, glm::vec3(0, 0, 1))) * sn.scale; // belly up
            out.push_back({m_snakeParts[size_t(base + i)].get(), m, back});
        }
        glm::vec3 hd = pointAt(0) - pointAt(1);
        hd = glm::length(hd) > 1e-4f ? glm::normalize(hd) : glm::vec3(std::sin(sn.yaw), 0.0f, std::cos(sn.yaw));
        if (sn.state == SnakeState::Coil || sn.state == SnakeState::Strike) // the head held level, looking at you
            hd = glm::normalize(glm::vec3(hd.x, std::clamp(hd.y, -0.2f, 0.2f), hd.z));
        const glm::quat hq = glm::quatLookAtLH(hd, glm::vec3(0, 1, 0));
        out.push_back({m_snakeParts[size_t(base + kSnakePoints - 1)].get(), glm::mat3_cast(hq) * sn.scale, pointAt(0)});
        if (info.hood && sn.rattle > 0.05f && !dead) {
            const glm::mat3 m = glm::mat3_cast(hq) * glm::mat3(glm::vec3(sn.rattle, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)) * sn.scale;
            out.push_back({m_snakeParts[size_t(base + kSnakePoints)].get(), m, glm::mix(pointAt(1), pointAt(2), 0.5f)});
        }
    }
}

void AnimalMeshes::drawTracks(const WildlifeSystem& w, const World& world, const glm::vec3& around, bool highlight,
                              std::vector<redline::MeshInstance>& out)
{
    const float now = w.time();
    if (now - m_tracksBuiltAt > 0.5f || highlight != m_tracksHighlight || glm::distance(around, m_tracksAround) > 8.0f) {
        m_tracksBuiltAt = now;
        m_tracksHighlight = highlight;
        m_tracksAround = around;
        MeshBuilder mb;
        const float range = highlight ? 70.0f : 35.0f;
        for (const TrackPrint& t : w.tracks()) {
            const glm::vec2 d = t.position - glm::vec2(around.x, around.z);
            if (glm::dot(d, d) > range * range)
                continue;
            const float age = now - t.time;
            const float fresh = std::clamp(1.0f - age / 240.0f, 0.0f, 1.0f);
            const glm::vec2 f(std::sin(t.yaw), std::cos(t.yaw)), s(f.y, -f.x);
            const float y = world.groundHeight(t.position) + 0.035f;
            glm::vec3 col;
            Material mat = Material::Plain;
            if (t.blood) {
                col = highlight ? glm::vec3(1.0f, 0.12f, 0.08f) * (0.4f + 0.6f * fresh) : glm::vec3(0.32f, 0.03f, 0.02f);
                if (highlight)
                    mat = Material::Emissive;
            } else {
                col = highlight ? glm::mix(glm::vec3(0.5f, 0.45f, 0.35f), glm::vec3(1.0f, 0.82f, 0.35f), fresh) : glm::vec3(0.17f, 0.13f, 0.1f);
                if (highlight)
                    mat = Material::Emissive;
            }
            auto quad = [&](glm::vec2 c, float len, float wid) {
                const glm::vec2 a = f * (len * 0.5f), b = s * (wid * 0.5f);
                const glm::vec3 p0(c.x - a.x - b.x, y, c.y - a.y - b.y), p1(c.x - a.x + b.x, y, c.y - a.y + b.y),
                    p2(c.x + a.x + b.x, y, c.y + a.y + b.y), p3(c.x + a.x - b.x, y, c.y + a.y - b.y);
                mb.quad(p0, p1, p2, p3, col, mat);
                mb.quad(p0, p3, p2, p1, col, mat);
            };
            if (t.blood) {
                quad(t.position, t.size, t.size * 0.8f);
                continue;
            }
            const SpeciesInfo& sp = species(t.species);
            if (sp.feet == Feet::Hoof) {
                // A cloven hoof: two halves.
                quad(t.position + s * (t.size * 0.17f), t.size, t.size * 0.3f);
                quad(t.position - s * (t.size * 0.17f), t.size, t.size * 0.3f);
            } else {
                // A pad and toes.
                quad(t.position - f * (t.size * 0.12f), t.size * 0.5f, t.size * 0.55f);
                for (int i = 0; i < 4; ++i) {
                    const float off = (float(i) - 1.5f) * t.size * 0.18f;
                    quad(t.position + f * (t.size * (0.25f + (i == 1 || i == 2 ? 0.07f : 0.0f))) + s * off, t.size * 0.2f, t.size * 0.15f);
                }
            }
        }
        m_tracks = mb.data().empty() ? nullptr : std::make_unique<redline::Mesh>(mb.data());
    }
    if (m_tracks)
        out.push_back({m_tracks.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
}

} // namespace sandbox::wildlife
