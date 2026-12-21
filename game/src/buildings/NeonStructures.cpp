// The built parts that carry Shy Town's bigger neon signs: theatre marquees,
// projecting blade cabinets on their brackets, and rooftop sign frames. The
// engine draws the tubes themselves (redline/Neon.h) on the faces built here
// (each face 5 cm behind the tubes' centreline, where their stand-offs land).
#include "buildings/NeonPlan.h"

#include "Random.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>

namespace sandbox::buildings {

using redline::Material;
using redline::MeshBuilder;

namespace {

const glm::vec3 kSteel{0.045f, 0.045f, 0.05f};
const glm::vec3 kGalvanised{0.32f, 0.33f, 0.34f};

// A square bar from a to b (rods, braces, brackets), `r` half its thickness.
void bar(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& color)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    const glm::vec3 t = d / len;
    glm::vec3 u = std::abs(t.y) < 0.9f ? glm::normalize(glm::cross(t, glm::vec3(0, 1, 0))) : glm::vec3(1, 0, 0);
    const glm::vec3 v = glm::cross(u, t);
    u *= r;
    const glm::vec3 vr = v * r;
    const glm::vec3 c[4] = {u + vr, -u + vr, -u - vr, u - vr};
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 p = c[k], q = c[(k + 1) % 4];
        mb.quad(a + p, b + p, b + q, a + q, color, Material::Metal);
    }
}

// A box in the sign's own frame (x along, y up, z out from the wall), placed in the world.
struct Frame {
    glm::vec3 o, x, y, z;
    glm::vec3 at(float u, float v, float w) const { return o + x * u + y * v + z * w; }
};

void frameBox(MeshBuilder& mb, const Frame& f, glm::vec3 lo, glm::vec3 hi, const glm::vec3& color, Material m)
{
    // Built as an axis box at the origin, then turned into the frame.
    const size_t first = mb.vertexCount();
    mb.box(lo, hi, color, m, false);
    mb.transformFrom(first, glm::mat3(f.x, f.y, f.z), f.o);
}

void marquee(MeshBuilder& mb, const NeonSpot& s, const Frame& f, Random& rng)
{
    const float w = s.maxWidth * 0.5f + 0.6f, d = NeonBuild::marqueeDepth;
    const float y0 = NeonBuild::marqueeY0, y1 = NeonBuild::marqueeY1;
    // The canopy: a sheet-metal box, its soffit pale (the bulbs light it), its top tarred.
    frameBox(mb, f, {-w, y0, 0.0f}, {w, y1, d}, s.cabinet, Material::Plain);
    mb.quad(f.at(-w + 0.1f, y0 - 0.01f, 0.1f), f.at(w - 0.1f, y0 - 0.01f, 0.1f), f.at(w - 0.1f, y0 - 0.01f, d - 0.1f),
            f.at(-w + 0.1f, y0 - 0.01f, d - 0.1f), glm::vec3(0.75f, 0.68f, 0.55f), Material::Plain);
    // Letter boards on the front and both ends: lit milk glass, black changeable letters.
    const glm::vec3 milk{0.95f, 0.9f, 0.78f};
    const float b0 = y0 + 0.14f, b1 = y1 - 0.14f;
    mb.quad(f.at(-w + 0.25f, b0, d + 0.01f), f.at(w - 0.25f, b0, d + 0.01f), f.at(w - 0.25f, b1, d + 0.01f),
            f.at(-w + 0.25f, b1, d + 0.01f), milk * 0.55f, Material::Emissive);
    for (int e = -1; e <= 1; e += 2) {
        const float x = float(e) * (w + 0.01f);
        const glm::vec3 a = f.at(x, b0, 0.3f), b = f.at(x, b0, d - 0.25f), c = f.at(x, b1, d - 0.25f), dd = f.at(x, b1, 0.3f);
        if (e > 0)
            mb.quad(b, a, dd, c, milk * 0.55f, Material::Emissive);
        else
            mb.quad(a, b, c, dd, milk * 0.55f, Material::Emissive);
    }
    // Two rows of the bill in black letters (blocks of a letter's size, words apart).
    for (int row = 0; row < 2; ++row) {
        const float ly0 = b0 + 0.1f + float(row) * (b1 - b0) * 0.5f, ly1 = ly0 + (b1 - b0) * 0.3f;
        float x = -w + 0.6f + rng.range(0.0f, 0.8f);
        while (x < w - 0.8f) {
            const int letters = rng.range(2, 7);
            for (int k = 0; k < letters && x < w - 0.6f; ++k) {
                const float lw = rng.range(0.16f, 0.26f);
                mb.quad(f.at(x, ly0, d + 0.02f), f.at(x + lw, ly0, d + 0.02f), f.at(x + lw, ly1, d + 0.02f),
                        f.at(x, ly1, d + 0.02f), glm::vec3(0.01f), Material::Plain);
                x += lw + 0.06f;
            }
            x += 0.45f;
        }
    }
    // The crown on the front edge: the name's band (the tubes go on its face).
    const float cw = s.maxWidth * 0.5f + 0.3f;
    frameBox(mb, f, {-cw, y1, d - 0.35f}, {cw, y1 + NeonBuild::crownH, d}, s.cabinet * 0.8f, Material::Plain);
    // Hung from the wall on rods.
    for (int e = -1; e <= 1; e += 2) {
        const float x = float(e) * (w - 0.4f);
        bar(mb, f.at(x, y1 + 2.6f, 0.0f), f.at(x, y1 + 0.05f, d - 0.5f), 0.025f, kSteel);
        frameBox(mb, f, {x - 0.12f, y1 + 2.45f, -0.02f}, {x + 0.12f, y1 + 2.75f, 0.05f}, kSteel, Material::Metal);
    }
}

void blade(MeshBuilder& mb, const NeonSpot& s, const Frame& f)
{
    const float reach = s.vertical ? 1.3f : s.maxWidth;
    const float h = s.vertical ? s.maxWidth : std::max(0.9f, s.capHeight * (s.sub.empty() ? 2.0f : 3.0f));
    const float t = NeonBuild::bladeDepth * 0.5f, g = NeonBuild::bladeGap;
    frameBox(mb, f, {-t, -h * 0.5f, g}, {t, h * 0.5f, g + reach}, s.cabinet, Material::Plain);
    // Its trim: a bright edge band round the cabinet (painted sheet metal).
    const glm::vec3 trim = glm::mix(s.cabinet, glm::vec3(0.8f, 0.75f, 0.6f), 0.5f);
    frameBox(mb, f, {-t - 0.01f, h * 0.5f - 0.06f, g}, {t + 0.01f, h * 0.5f, g + reach}, trim, Material::Plain);
    frameBox(mb, f, {-t - 0.01f, -h * 0.5f, g}, {t + 0.01f, -h * 0.5f + 0.06f, g + reach}, trim, Material::Plain);
    // Brackets: steel angle arms into the wall, a brace rod from higher up to the far end.
    const float arms = s.vertical ? 3.0f : 2.0f;
    for (int k = 0; k < int(arms); ++k) {
        const float y = arms > 2.0f ? -h * 0.4f + h * 0.4f * float(k) : (k == 0 ? h * 0.5f + 0.05f : -h * 0.5f - 0.05f);
        frameBox(mb, f, {-0.04f, y - 0.03f, -0.02f}, {0.04f, y + 0.03f, g + 0.05f}, kSteel, Material::Metal);
        frameBox(mb, f, {-0.1f, y - 0.12f, -0.02f}, {0.1f, y + 0.12f, 0.02f}, kSteel, Material::Metal); // wall plate
    }
    if (!s.vertical)
        bar(mb, f.at(0.0f, h * 0.5f + 0.9f, 0.0f), f.at(0.0f, h * 0.5f + 0.02f, g + reach - 0.15f), 0.012f, kSteel);
    // The conduit and the transformer box on the wall behind it.
    frameBox(mb, f, {-0.25f, -h * 0.5f - 0.8f, 0.0f}, {0.05f, -h * 0.5f - 0.35f, 0.16f}, kGalvanised, Material::Metal);
    frameBox(mb, f, {-0.13f, -h * 0.5f - 0.35f, 0.04f}, {-0.09f, -h * 0.5f + 0.1f, 0.08f}, kGalvanised, Material::Metal);
}

void rooftopFrame(MeshBuilder& mb, const NeonSpot& s, const Frame& f)
{
    const float w = s.maxWidth * 0.5f, top = NeonBuild::roofFrameUp + s.capHeight + 0.5f;
    const float zf = -1.2f, zb = zf - 0.12f; // the posts' front face: the letters stand 5 cm before it
    const int posts = std::max(3, int(s.maxWidth / 2.4f) + 1);
    for (int k = 0; k < posts; ++k) {
        const float x = -w + s.maxWidth * float(k) / float(posts - 1);
        frameBox(mb, f, {x - 0.06f, 0.0f, zb}, {x + 0.06f, top, zf}, kSteel, Material::Metal);
        // A kicker brace back to the roof.
        bar(mb, f.at(x, top * 0.75f, zb), f.at(x, 0.0f, zb - top * 0.6f), 0.03f, kSteel);
        frameBox(mb, f, {x - 0.15f, 0.0f, zb - top * 0.6f - 0.15f}, {x + 0.15f, 0.1f, zb - top * 0.6f + 0.15f}, kGalvanised,
                 Material::Metal);
    }
    // Rails: along the top, along the bottom of the letters, and a catwalk with its handrail behind.
    frameBox(mb, f, {-w, top - 0.1f, zb}, {w, top, zf}, kSteel, Material::Metal);
    frameBox(mb, f, {-w, NeonBuild::roofFrameUp - 0.2f, zb}, {w, NeonBuild::roofFrameUp - 0.1f, zf}, kSteel, Material::Metal);
    frameBox(mb, f, {-w, NeonBuild::roofFrameUp - 0.45f, zb - 0.7f}, {w, NeonBuild::roofFrameUp - 0.4f, zb}, kGalvanised,
             Material::Metal);
    bar(mb, f.at(-w, NeonBuild::roofFrameUp + 0.6f, zb - 0.68f), f.at(w, NeonBuild::roofFrameUp + 0.6f, zb - 0.68f), 0.02f,
        kGalvanised);
}

} // namespace

void neonStructures(MeshBuilder& mb, const BlockPlan& block, float baseY, bool (*skipLot)(uint64_t seed))
{
    const std::vector<NeonSpot> spots = neonSpots(block);
    const int saved = mb.texture;
    mb.texture = -1;
    for (const NeonSpot& s : spots) {
        if (s.mount != NeonMount::Marquee && s.mount != NeonMount::Blade && s.mount != NeonMount::Rooftop)
            continue;
        if (s.lot >= 0 && skipLot && skipLot(block.lots[size_t(s.lot)].seed))
            continue;
        Frame f{s.centre + glm::vec3(0.0f, baseY, 0.0f), s.along, glm::vec3(0, 1, 0), s.out};
        Random rng(hashOf(uint64_t(s.lot + 1), uint64_t(s.mount), 0x4d41u));
        if (s.mount == NeonMount::Marquee)
            marquee(mb, s, f, rng);
        else if (s.mount == NeonMount::Blade)
            blade(mb, s, f);
        else
            rooftopFrame(mb, s, f);
    }
    mb.texture = saved;
}

} // namespace sandbox::buildings
