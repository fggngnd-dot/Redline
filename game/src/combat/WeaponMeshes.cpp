#include "WeaponMeshes.h"

#include <redline/MeshBuilder.h>
#include <redline/Model.h>
#include <redline/Textures.h>

#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace sandbox::combat {

using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

// Colours (sRGB).
const glm::vec3 kGunmetal{0.075f, 0.078f, 0.085f};
const glm::vec3 kBlued{0.11f, 0.115f, 0.13f};
const glm::vec3 kPolymer{0.06f, 0.06f, 0.062f};
const glm::vec3 kWalnut{0.36f, 0.17f, 0.07f};
const glm::vec3 kAsh{0.80f, 0.64f, 0.44f};
const glm::vec3 kSteel{0.62f, 0.64f, 0.66f};
const glm::vec3 kBore{0.01f, 0.01f, 0.01f};

// Gives every vertex since `from` a bare-metal roughness (Metal reads uv.x as roughness).
void metal(MeshBuilder& mb, size_t from, float roughness)
{
    for (size_t i = from; i < mb.data().vertices.size(); ++i)
        mb.data().vertices[i].uv = {roughness, 0.0f};
}

// A prism: a convex cross-section (in X-Y, counter-clockwise seen from +Z)
// pushed along Z from z0 to z1, flat-shaded, with both ends closed.
void prism(MeshBuilder& mb, const std::vector<glm::vec2>& section, float z0, float z1, const glm::vec3& color,
           Material mat)
{
    const size_t n = section.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = section[i], b = section[(i + 1) % n];
        mb.quad({a.x, a.y, z0}, {b.x, b.y, z0}, {b.x, b.y, z1}, {a.x, a.y, z1}, color, mat);
    }
    for (size_t i = 1; i + 1 < n; ++i) {
        mb.triangle({section[0].x, section[0].y, z1}, {section[i].x, section[i].y, z1},
                    {section[i + 1].x, section[i + 1].y, z1}, color, mat);
        mb.triangle({section[0].x, section[0].y, z0}, {section[i + 1].x, section[i + 1].y, z0},
                    {section[i].x, section[i].y, z0}, color, mat);
    }
}

// A rectangle with its corners cut off (a chamfer), centred on (cx, cy).
std::vector<glm::vec2> chamferedRect(float cx, float cy, float halfW, float halfH, float cut)
{
    return {{cx - halfW + cut, cy - halfH}, {cx + halfW - cut, cy - halfH}, {cx + halfW, cy - halfH + cut},
            {cx + halfW, cy + halfH - cut}, {cx + halfW - cut, cy + halfH}, {cx - halfW + cut, cy + halfH},
            {cx - halfW, cy + halfH - cut}, {cx - halfW, cy - halfH + cut}};
}

// A chamfered block from z0 to z1.
void block(MeshBuilder& mb, glm::vec3 centre, glm::vec3 half, float cut, const glm::vec3& color, Material mat)
{
    prism(mb, chamferedRect(centre.x, centre.y, half.x, half.y, cut), centre.z - half.z, centre.z + half.z, color, mat);
}

// Turns and moves everything added since `from` (about the origin).
void place(MeshBuilder& mb, size_t from, const glm::quat& rot, const glm::vec3& offset)
{
    mb.transformFrom(from, glm::mat3_cast(rot), offset);
}

// The shortest turn taking direction `from` to direction `to` (both unit length).
glm::quat turnBetween(const glm::vec3& from, const glm::vec3& to)
{
    const float d = glm::dot(from, to);
    if (d > 0.99999f)
        return glm::quat(1, 0, 0, 0);
    if (d < -0.99999f) {
        glm::vec3 axis = glm::cross(glm::vec3(1, 0, 0), from);
        if (glm::length(axis) < 1e-3f)
            axis = glm::cross(glm::vec3(0, 0, 1), from);
        return glm::angleAxis(kPi, glm::normalize(axis));
    }
    const glm::vec3 axis = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + d, axis.x, axis.y, axis.z));
}

// A round rod from a to b.
void rod(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float radius, const glm::vec3& color, Material mat,
         int segments = 16, bool caps = true)
{
    const size_t from = mb.vertexCount();
    const float len = glm::length(b - a);
    mb.cylinder({0, 0, 0}, radius, len, color, mat, segments, caps, caps);
    const glm::vec3 dir = (b - a) / len;
    place(mb, from, turnBetween(glm::vec3(0, 1, 0), dir), a);
}

// A hollow muzzle: a ring face with a dark bore inside.
void muzzleFace(MeshBuilder& mb, const glm::vec3& at, float outer, float inner, const glm::vec3& color)
{
    const int seg = 16;
    for (int i = 0; i < seg; ++i) {
        const float a0 = 2.0f * kPi * float(i) / seg, a1 = 2.0f * kPi * float(i + 1) / seg;
        const glm::vec3 o0 = at + glm::vec3(std::cos(a0), std::sin(a0), 0) * outer;
        const glm::vec3 o1 = at + glm::vec3(std::cos(a1), std::sin(a1), 0) * outer;
        const glm::vec3 i0 = at + glm::vec3(std::cos(a0), std::sin(a0), 0) * inner;
        const glm::vec3 i1 = at + glm::vec3(std::cos(a1), std::sin(a1), 0) * inner;
        mb.quad(o0, o1, i1, i0, color, Material::Metal);
        mb.triangle(at + glm::vec3(0, 0, -0.001f), i0, i1, kBore, Material::Plain);
    }
}

// A smooth round-section shape (stock, handguard, bat) through rings along +Z.
void lathe(MeshBuilder& mb, const std::vector<redline::LoftRing>& rings, int segments, Material mat)
{
    mb.loft(rings, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), segments, mat);
}

void triggerAndGuard(MeshBuilder& mb, float y, float zFront, float zBack, const glm::vec3& color, bool metalGuard)
{
    const size_t from = mb.vertexCount();
    const Material mat = metalGuard ? Material::Metal : Material::Plain;
    // The guard: a flat loop under the trigger.
    block(mb, {0.0f, y - 0.026f, (zFront + zBack) * 0.5f}, {0.006f, 0.0025f, (zFront - zBack) * 0.5f}, 0.001f, color, mat);
    block(mb, {0.0f, y - 0.013f, zFront}, {0.006f, 0.013f, 0.0025f}, 0.001f, color, mat);
    if (metalGuard)
        metal(mb, from, 0.45f);
    // The trigger blade, curved back.
    const size_t t = mb.vertexCount();
    block(mb, {0.0f, -0.009f, 0.0f}, {0.0035f, 0.01f, 0.0025f}, 0.001f, kSteel, Material::Metal);
    place(mb, t, glm::angleAxis(0.35f, glm::vec3(1, 0, 0)), {0.0f, y - 0.004f, zBack + (zFront - zBack) * 0.45f});
    metal(mb, t, 0.3f);
}

// --- Glockenspiel G19 (pistol) ---------------------------------------------
WeaponModel buildPistol()
{
    MeshBuilder mb;
    WeaponModel m;
    const float bore = 0.066f;
    // Slide: squared off with bevelled top edges, serrations at the back.
    size_t from = mb.vertexCount();
    block(mb, {0.0f, bore, 0.045f}, {0.0128f, 0.0145f, 0.093f}, 0.004f, kBlued, Material::Metal);
    metal(mb, from, 0.42f);
    for (int i = 0; i < 7; ++i) {
        const float z = -0.04f + float(i) * 0.0055f;
        for (float side : {-1.0f, 1.0f}) {
            from = mb.vertexCount();
            block(mb, {side * 0.0129f, bore, z}, {0.0008f, 0.011f, 0.0012f}, 0.0f, kBore, Material::Plain);
        }
    }
    // Ejection port and the barrel's hood showing through it.
    block(mb, {-0.004f, bore + 0.0146f, 0.05f}, {0.0075f, 0.0006f, 0.017f}, 0.0f, kBore, Material::Plain);
    from = mb.vertexCount();
    block(mb, {0.0f, bore + 0.0148f, 0.052f}, {0.0055f, 0.0005f, 0.012f}, 0.0f, kSteel, Material::Metal);
    metal(mb, from, 0.22f);
    // Sights.
    block(mb, {0.0f, bore + 0.0175f, 0.13f}, {0.0018f, 0.0028f, 0.003f}, 0.0f, kPolymer, Material::Plain);
    block(mb, {0.0f, bore + 0.0175f, -0.035f}, {0.008f, 0.0028f, 0.0035f}, 0.0f, kPolymer, Material::Plain);
    // Muzzle.
    muzzleFace(mb, {0.0f, bore + 0.002f, 0.1385f}, 0.0065f, 0.0045f, kSteel);
    // Frame (polymer) under the slide, with its accessory rail.
    block(mb, {0.0f, bore - 0.019f, 0.05f}, {0.0115f, 0.0055f, 0.076f}, 0.002f, kPolymer, Material::Plain);
    for (int i = 0; i < 3; ++i)
        block(mb, {0.0f, bore - 0.026f, 0.09f + float(i) * 0.012f}, {0.0105f, 0.0015f, 0.0035f}, 0.0f, kPolymer, Material::Plain);
    // Grip: raked back about 20 degrees, with finger grooves and a magazine base.
    from = mb.vertexCount();
    block(mb, {0.0f, -0.035f, 0.0f}, {0.0145f, 0.055f, 0.0245f}, 0.006f, kPolymer, Material::Plain);
    for (int i = 0; i < 3; ++i)
        block(mb, {0.0f, -0.005f - float(i) * 0.024f, 0.0245f}, {0.0125f, 0.004f, 0.0025f}, 0.002f, kPolymer, Material::Plain);
    block(mb, {0.0f, -0.093f, 0.002f}, {0.015f, 0.004f, 0.026f}, 0.002f, kPolymer, Material::Plain);
    // Beavertail.
    block(mb, {0.0f, 0.03f, -0.03f}, {0.012f, 0.007f, 0.01f}, 0.003f, kPolymer, Material::Plain);
    place(mb, from, glm::angleAxis(-0.33f, glm::vec3(1, 0, 0)), {0.0f, 0.0f, -0.005f});
    triggerAndGuard(mb, bore - 0.024f, 0.06f, 0.012f, kPolymer, false);
    m.mesh = mb.data();
    m.muzzle = {0.0f, bore + 0.002f, 0.14f};
    m.ejection = {-0.01f, bore + 0.016f, 0.05f};
    return m;
}

// --- Uzi Does It (SMG) -------------------------------------------------------
WeaponModel buildSmg()
{
    MeshBuilder mb;
    WeaponModel m;
    const float bore = 0.07f;
    // Stamped steel receiver with a ribbed top cover.
    size_t from = mb.vertexCount();
    block(mb, {0.0f, bore - 0.004f, 0.05f}, {0.019f, 0.029f, 0.13f}, 0.004f, kGunmetal, Material::Metal);
    metal(mb, from, 0.55f);
    for (int i = 0; i < 9; ++i) {
        from = mb.vertexCount();
        block(mb, {0.0f, bore + 0.026f, -0.05f + float(i) * 0.024f}, {0.017f, 0.0015f, 0.004f}, 0.001f, kBlued, Material::Metal);
        metal(mb, from, 0.4f);
    }
    // Cocking knob on top.
    from = mb.vertexCount();
    block(mb, {0.0f, bore + 0.034f, 0.12f}, {0.005f, 0.006f, 0.006f}, 0.002f, kSteel, Material::Metal);
    metal(mb, from, 0.3f);
    // Short barrel with a threaded nut.
    from = mb.vertexCount();
    rod(mb, {0.0f, bore, 0.18f}, {0.0f, bore, 0.24f}, 0.0095f, kBlued, Material::Metal);
    rod(mb, {0.0f, bore, 0.175f}, {0.0f, bore, 0.195f}, 0.0145f, kGunmetal, Material::Metal, 12);
    metal(mb, from, 0.35f);
    muzzleFace(mb, {0.0f, bore, 0.2405f}, 0.0095f, 0.0048f, kBlued);
    // Sights: hooded front post, flip rear.
    block(mb, {0.0f, bore + 0.036f, 0.16f}, {0.006f, 0.008f, 0.005f}, 0.002f, kGunmetal, Material::Plain);
    block(mb, {0.0f, bore + 0.034f, -0.05f}, {0.007f, 0.006f, 0.004f}, 0.002f, kGunmetal, Material::Plain);
    // Grip with the magazine in it (the Uzi way), plus grip panels.
    from = mb.vertexCount();
    block(mb, {0.0f, -0.03f, 0.0f}, {0.016f, 0.07f, 0.024f}, 0.006f, kPolymer, Material::Plain);
    block(mb, {0.0f, -0.13f, 0.002f}, {0.0115f, 0.04f, 0.017f}, 0.002f, kGunmetal, Material::Plain); // magazine below the grip
    block(mb, {0.0f, -0.171f, 0.002f}, {0.013f, 0.003f, 0.019f}, 0.001f, kGunmetal, Material::Plain);
    place(mb, from, glm::angleAxis(-0.12f, glm::vec3(1, 0, 0)), {0.0f, 0.0f, 0.0f});
    // Grip safety at the back.
    block(mb, {0.0f, 0.0f, -0.027f}, {0.008f, 0.03f, 0.004f}, 0.002f, kGunmetal, Material::Plain);
    triggerAndGuard(mb, bore - 0.034f, 0.06f, 0.012f, kGunmetal, true);
    // Folded wire stock along the left side.
    from = mb.vertexCount();
    rod(mb, {0.021f, bore - 0.015f, -0.08f}, {0.021f, bore - 0.015f, 0.12f}, 0.003f, kGunmetal, Material::Metal, 8);
    rod(mb, {0.021f, bore + 0.012f, -0.08f}, {0.021f, bore + 0.012f, 0.12f}, 0.003f, kGunmetal, Material::Metal, 8);
    block(mb, {0.021f, bore - 0.002f, 0.123f}, {0.003f, 0.017f, 0.004f}, 0.001f, kGunmetal, Material::Metal);
    metal(mb, from, 0.5f);
    m.mesh = mb.data();
    m.muzzle = {0.0f, bore, 0.242f};
    m.ejection = {-0.02f, bore + 0.01f, 0.06f};
    return m;
}

// --- Kalashni-Cough AK (rifle) ----------------------------------------------
WeaponModel buildRifle()
{
    MeshBuilder mb;
    WeaponModel m;
    const float bore = 0.072f;
    // Receiver: a flat-sided steel box, the rounded dust cover on top.
    size_t from = mb.vertexCount();
    block(mb, {0.0f, bore - 0.012f, 0.07f}, {0.0205f, 0.026f, 0.14f}, 0.003f, kBlued, Material::Metal);
    rod(mb, {0.0f, bore + 0.006f, -0.06f}, {0.0f, bore + 0.006f, 0.19f}, 0.019f, kBlued, Material::Metal, 20);
    metal(mb, from, 0.5f);
    // Charging handle and the big safety lever on the right.
    from = mb.vertexCount();
    block(mb, {-0.026f, bore + 0.002f, 0.15f}, {0.006f, 0.004f, 0.006f}, 0.002f, kSteel, Material::Metal);
    block(mb, {-0.0215f, bore - 0.004f, 0.02f}, {0.0012f, 0.006f, 0.07f}, 0.0f, kGunmetal, Material::Metal);
    metal(mb, from, 0.35f);
    // Rear sight block and leaf.
    block(mb, {0.0f, bore + 0.024f, 0.215f}, {0.011f, 0.012f, 0.025f}, 0.004f, kBlued, Material::Plain);
    block(mb, {0.0f, bore + 0.038f, 0.205f}, {0.008f, 0.003f, 0.028f}, 0.0f, kGunmetal, Material::Plain);
    // Barrel, gas block and gas tube.
    from = mb.vertexCount();
    rod(mb, {0.0f, bore, 0.21f}, {0.0f, bore, 0.6f}, 0.0095f, kBlued, Material::Metal);
    rod(mb, {0.0f, bore + 0.03f, 0.23f}, {0.0f, bore + 0.03f, 0.47f}, 0.0115f, kBlued, Material::Metal);
    block(mb, {0.0f, bore + 0.017f, 0.475f}, {0.012f, 0.026f, 0.015f}, 0.004f, kGunmetal, Material::Metal);
    // Front sight post and the slanted muzzle brake.
    block(mb, {0.0f, bore + 0.03f, 0.565f}, {0.008f, 0.03f, 0.01f}, 0.003f, kGunmetal, Material::Metal);
    rod(mb, {0.0f, bore, 0.6f}, {0.0f, bore, 0.655f}, 0.0135f, kGunmetal, Material::Metal);
    metal(mb, from, 0.45f);
    muzzleFace(mb, {0.0f, bore, 0.6555f}, 0.0135f, 0.0055f, kGunmetal);
    // Wooden handguard (lower) and upper handguard over the gas tube.
    std::vector<redline::LoftRing> lower;
    for (int i = 0; i <= 6; ++i) {
        const float t = float(i) / 6.0f;
        const float z = 0.22f + t * 0.215f;
        const float w = 0.023f - 0.003f * t + (i == 0 || i == 6 ? -0.004f : 0.0f);
        lower.push_back({{0.0f, bore - 0.01f, z}, w, 0.026f - (i == 0 || i == 6 ? 0.004f : 0.0f), kWalnut});
    }
    lathe(mb, lower, 18, Material::Plain);
    std::vector<redline::LoftRing> upper;
    for (int i = 0; i <= 4; ++i) {
        const float t = float(i) / 4.0f;
        upper.push_back({{0.0f, bore + 0.03f, 0.24f + t * 0.17f}, 0.017f - (i == 0 || i == 4 ? 0.003f : 0.0f),
                         0.015f - (i == 0 || i == 4 ? 0.003f : 0.0f), kWalnut});
    }
    lathe(mb, upper, 14, Material::Plain);
    // Wooden stock, dropping toward the butt, with a steel butt plate.
    std::vector<redline::LoftRing> stock;
    const int n = 9;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / n;
        const float z = -0.045f - t * 0.29f;
        const float drop = t * 0.05f;
        const float h = 0.024f + t * 0.038f;
        const float w = 0.017f + t * 0.004f;
        stock.push_back({{0.0f, bore - 0.02f - drop - t * 0.012f, z}, w, h, kWalnut});
    }
    lathe(mb, stock, 18, Material::Plain);
    from = mb.vertexCount();
    block(mb, {0.0f, bore - 0.083f, -0.338f}, {0.022f, 0.064f, 0.004f}, 0.006f, kGunmetal, Material::Metal);
    metal(mb, from, 0.55f);
    // Pistol grip (wood), raked back.
    from = mb.vertexCount();
    block(mb, {0.0f, -0.035f, 0.0f}, {0.014f, 0.05f, 0.021f}, 0.006f, kWalnut, Material::Plain);
    place(mb, from, glm::angleAxis(-0.38f, glm::vec3(1, 0, 0)), {0.0f, 0.0f, -0.008f});
    triggerAndGuard(mb, bore - 0.036f, 0.07f, 0.008f, kGunmetal, true);
    // The famous curved magazine: short straight sections, each a little more forward.
    {
        glm::vec3 p{0.0f, bore - 0.04f, 0.085f};
        float angle = 0.18f;
        for (int i = 0; i < 7; ++i) {
            from = mb.vertexCount();
            block(mb, {0.0f, -0.0125f, 0.0f}, {0.0115f, 0.0135f, 0.029f}, 0.003f, kGunmetal, Material::Metal);
            // Ribs on the sides.
            block(mb, {0.0f, -0.0125f, 0.0f}, {0.0125f, 0.004f, 0.02f}, 0.001f, kGunmetal, Material::Metal);
            place(mb, from, glm::angleAxis(angle, glm::vec3(1, 0, 0)), p);
            metal(mb, from, 0.6f);
            p += glm::angleAxis(angle, glm::vec3(1, 0, 0)) * glm::vec3(0.0f, -0.025f, 0.0f);
            angle += 0.1f;
        }
    }
    m.mesh = mb.data();
    m.muzzle = {0.0f, bore, 0.658f};
    m.ejection = {-0.022f, bore + 0.01f, 0.1f};
    return m;
}

// --- Mossbird 500 (pump shotgun) --------------------------------------------
WeaponModel buildShotgun()
{
    MeshBuilder mb;
    WeaponModel m;
    const float bore = 0.075f;
    size_t from = mb.vertexCount();
    block(mb, {0.0f, bore - 0.008f, 0.07f}, {0.018f, 0.034f, 0.11f}, 0.006f, kBlued, Material::Metal);
    metal(mb, from, 0.38f);
    // Barrel with a vent rib and bead, and the magazine tube under it.
    from = mb.vertexCount();
    rod(mb, {0.0f, bore, 0.18f}, {0.0f, bore, 0.72f}, 0.0115f, kBlued, Material::Metal);
    block(mb, {0.0f, bore + 0.014f, 0.45f}, {0.003f, 0.002f, 0.27f}, 0.0f, kBlued, Material::Metal);
    rod(mb, {0.0f, bore - 0.026f, 0.18f}, {0.0f, bore - 0.026f, 0.66f}, 0.0115f, kBlued, Material::Metal);
    rod(mb, {0.0f, bore - 0.026f, 0.66f}, {0.0f, bore - 0.026f, 0.675f}, 0.009f, kSteel, Material::Metal, 12);
    block(mb, {0.0f, bore - 0.013f, 0.665f}, {0.007f, 0.016f, 0.008f}, 0.002f, kBlued, Material::Metal); // barrel clamp
    metal(mb, from, 0.3f);
    mb.ellipsoid({0.0f, bore + 0.018f, 0.71f}, glm::vec3(0.0025f), {0.85f, 0.78f, 0.5f}, Material::Metal, 8, 6);
    muzzleFace(mb, {0.0f, bore, 0.7205f}, 0.0115f, 0.0095f, kBlued);
    // The pump: grooved forend around the tube.
    for (int i = 0; i < 6; ++i) {
        std::vector<redline::LoftRing> ring;
        const float z0 = 0.27f + float(i) * 0.032f;
        ring.push_back({{0.0f, bore - 0.022f, z0}, 0.019f, 0.021f, kPolymer});
        ring.push_back({{0.0f, bore - 0.022f, z0 + 0.004f}, 0.022f, 0.025f, kPolymer});
        ring.push_back({{0.0f, bore - 0.022f, z0 + 0.026f}, 0.022f, 0.025f, kPolymer});
        ring.push_back({{0.0f, bore - 0.022f, z0 + 0.03f}, 0.019f, 0.021f, kPolymer});
        lathe(mb, ring, 16, Material::Plain);
    }
    // Stock with a comb and a rubber recoil pad.
    std::vector<redline::LoftRing> stock;
    const int n = 10;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / n;
        const float z = -0.035f - t * 0.33f;
        const float wrist = std::exp(-std::pow((t - 0.12f) / 0.12f, 2.0f)); // thin at the wrist
        const float h = 0.03f + t * 0.045f - wrist * 0.006f;
        stock.push_back({{0.0f, bore - 0.025f - t * 0.062f, z}, 0.018f + t * 0.003f - wrist * 0.003f, h, kWalnut});
    }
    lathe(mb, stock, 18, Material::Plain);
    block(mb, {0.0f, bore - 0.089f, -0.372f}, {0.022f, 0.074f, 0.009f}, 0.008f, {0.03f, 0.03f, 0.03f}, Material::Plain);
    // The grip is the stock's wrist: the hand closes just behind the trigger.
    triggerAndGuard(mb, bore - 0.042f, 0.08f, 0.02f, kBlued, true);
    m.mesh = mb.data();
    m.muzzle = {0.0f, bore, 0.722f};
    m.ejection = {-0.02f, bore + 0.01f, 0.09f};
    return m;
}

// --- Loserville Slugger (bat) -------------------------------------------------
WeaponModel buildBat()
{
    MeshBuilder mb;
    WeaponModel m;
    // 84 cm of ash: knob, thin handle, long taper, fat barrel, rounded end.
    struct P { float z, r; };
    const P profile[] = {{-0.135f, 0.004f}, {-0.13f, 0.02f}, {-0.122f, 0.021f}, {-0.112f, 0.013f}, {0.0f, 0.0125f},
                         {0.15f, 0.0135f}, {0.3f, 0.019f}, {0.42f, 0.028f}, {0.52f, 0.0325f}, {0.66f, 0.033f},
                         {0.69f, 0.03f}, {0.703f, 0.02f}, {0.707f, 0.004f}};
    std::vector<redline::LoftRing> rings;
    for (const P& p : profile) {
        const glm::vec3 c = p.z < 0.1f && p.z > -0.11f ? glm::vec3(0.05f, 0.05f, 0.055f) : kAsh; // taped handle
        rings.push_back({{0.0f, 0.0f, p.z}, p.r, p.r, c});
    }
    lathe(mb, rings, 20, Material::Plain);
    // The maker's oval, burned into the barrel.
    block(mb, {0.0f, 0.0326f, 0.55f}, {0.009f, 0.0008f, 0.03f}, 0.004f, {0.22f, 0.12f, 0.05f}, Material::Plain);
    m.mesh = mb.data();
    m.muzzle = {0.0f, 0.0f, 0.62f}; // the sweet spot
    return m;
}

// --- Stiletto-Lite (knife) ----------------------------------------------------
WeaponModel buildKnife()
{
    MeshBuilder mb;
    WeaponModel m;
    std::vector<redline::LoftRing> handle;
    for (int i = 0; i <= 5; ++i) {
        const float t = float(i) / 5.0f;
        const float bulge = 1.0f + 0.15f * std::sin(t * kPi);
        handle.push_back({{0.0f, 0.0f, -0.055f + t * 0.1f}, 0.0085f * bulge, 0.014f * bulge, {0.07f, 0.07f, 0.075f}});
    }
    lathe(mb, handle, 14, Material::Plain);
    size_t from = mb.vertexCount();
    block(mb, {0.0f, 0.0f, 0.047f}, {0.009f, 0.019f, 0.003f}, 0.002f, kSteel, Material::Metal); // guard
    // Blade: a thin double-faced wedge with a clipped point.
    const float t = 0.0015f;
    const glm::vec3 a{0.0f, -0.011f, 0.05f}, b{0.0f, 0.011f, 0.05f}, c{0.0f, 0.009f, 0.13f}, d{0.0f, -0.002f, 0.155f},
        e{0.0f, -0.012f, 0.12f};
    const glm::vec3 L{t, 0, 0}, R{-t, 0, 0};
    // Left face, right face, edges.
    mb.triangle(a + L, e + L * 0.2f, b + L, kSteel, Material::Metal);
    mb.triangle(b + L, e + L * 0.2f, c + L, kSteel, Material::Metal);
    mb.triangle(c + L, e + L * 0.2f, d, kSteel, Material::Metal);
    mb.triangle(a + R, b + R, e + R * 0.2f, kSteel, Material::Metal);
    mb.triangle(b + R, c + R, e + R * 0.2f, kSteel, Material::Metal);
    mb.triangle(c + R, d, e + R * 0.2f, kSteel, Material::Metal);
    mb.quad(b + R, b + L, c + L, c + R, kSteel, Material::Metal); // spine
    metal(mb, from, 0.12f);
    m.mesh = mb.data();
    m.muzzle = {0.0f, 0.0f, 0.15f};
    return m;
}

// --- Wimpchester Model 70 (.30-06 bolt-action hunting rifle, 4-12x scope) ----
WeaponModel buildHuntingRifle()
{
    MeshBuilder mb;
    WeaponModel m;
    const float bore = 0.058f;
    const glm::vec3 kStockWood{0.42f, 0.22f, 0.09f};
    // Receiver: a round steel action with a flat bottom.
    size_t from = mb.vertexCount();
    rod(mb, {0.0f, bore, -0.04f}, {0.0f, bore, 0.17f}, 0.0165f, kBlued, Material::Metal, 20);
    block(mb, {0.0f, bore - 0.012f, 0.065f}, {0.0155f, 0.012f, 0.105f}, 0.003f, kBlued, Material::Metal);
    // The bolt: a shroud at the back and the handle out to the right with a round knob.
    rod(mb, {0.0f, bore, -0.08f}, {0.0f, bore, -0.04f}, 0.012f, kSteel, Material::Metal, 16);
    rod(mb, {-0.004f, bore + 0.002f, -0.02f}, {-0.058f, bore - 0.018f, -0.035f}, 0.0045f, kSteel, Material::Metal, 10);
    mb.ellipsoid({-0.062f, bore - 0.02f, -0.036f}, {0.0095f, 0.0095f, 0.0095f}, kSteel, Material::Metal, 12, 8);
    metal(mb, from, 0.32f);
    // Barrel: a long slow taper to a crowned muzzle 61 cm out.
    from = mb.vertexCount();
    {
        std::vector<redline::LoftRing> barrel;
        for (int i = 0; i <= 6; ++i) {
            const float t = float(i) / 6.0f;
            const float r = 0.0135f - 0.0055f * t;
            barrel.push_back({{0.0f, bore, 0.16f + t * 0.61f}, r, r, kBlued});
        }
        lathe(mb, barrel, 18, Material::Metal);
    }
    metal(mb, from, 0.4f);
    muzzleFace(mb, {0.0f, bore, 0.7705f}, 0.008f, 0.0038f, kBlued);
    // The scope: two rings, a 25 mm tube, the eyepiece bell, turrets, the big objective bell.
    from = mb.vertexCount();
    const float sy = bore + 0.052f;
    block(mb, {0.0f, bore + 0.024f, -0.005f}, {0.012f, 0.02f, 0.009f}, 0.003f, kGunmetal, Material::Metal);
    block(mb, {0.0f, bore + 0.024f, 0.13f}, {0.012f, 0.02f, 0.009f}, 0.003f, kGunmetal, Material::Metal);
    {
        std::vector<redline::LoftRing> tube;
        const float zs[] = {-0.115f, -0.11f, -0.07f, -0.05f, -0.03f, 0.16f, 0.2f, 0.235f, 0.25f};
        const float rs[] = {0.016f, 0.0205f, 0.02f, 0.0135f, 0.0127f, 0.0127f, 0.0215f, 0.0225f, 0.0215f};
        for (int i = 0; i < 9; ++i)
            tube.push_back({{0.0f, sy, zs[i]}, rs[i], rs[i], kPolymer});
        lathe(mb, tube, 22, Material::Metal);
    }
    rod(mb, {0.0f, sy, 0.06f}, {0.0f, sy + 0.024f, 0.06f}, 0.0105f, kPolymer, Material::Metal, 14); // elevation
    rod(mb, {0.0f, sy, 0.06f}, {-0.024f, sy, 0.06f}, 0.0105f, kPolymer, Material::Metal, 14);       // windage
    metal(mb, from, 0.55f);
    // The lenses: dark glass that catches the sky.
    mb.ellipsoid({0.0f, sy, 0.249f}, {0.0195f, 0.0195f, 0.003f}, {0.05f, 0.09f, 0.12f}, Material::CarGlass, 16, 6);
    mb.ellipsoid({0.0f, sy, -0.114f}, {0.0145f, 0.0145f, 0.003f}, {0.05f, 0.08f, 0.1f}, Material::CarGlass, 14, 6);
    // Walnut sporter stock: forend under the barrel, a curved wrist, a Monte Carlo comb, a rubber pad.
    {
        std::vector<redline::LoftRing> fore;
        for (int i = 0; i <= 8; ++i) {
            const float t = float(i) / 8.0f;
            const float z = -0.05f + t * 0.5f;
            const float end = i == 8 ? 0.7f : 1.0f;
            fore.push_back({{0.0f, bore - 0.02f - 0.004f * t, z}, (0.021f - 0.003f * t) * end, (0.028f - 0.006f * t) * end,
                            kStockWood});
        }
        lathe(mb, fore, 18, Material::Plain);
        std::vector<redline::LoftRing> butt;
        const int n = 10;
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / n;
            const float z = -0.05f - t * 0.36f;
            // The wrist is thin where the hand closes, then the stock deepens to the butt.
            const float wrist = std::exp(-std::pow((t - 0.2f) / 0.13f, 2.0f));
            const float h = 0.026f + t * 0.052f - wrist * 0.006f;
            const float w = 0.019f + t * 0.004f - wrist * 0.003f;
            const float top = bore - 0.004f - t * 0.012f; // the comb stays high for the scope
            butt.push_back({{0.0f, top - h, z}, w, h, kStockWood});
        }
        lathe(mb, butt, 18, Material::Plain);
        // The wrist curves down into a gentle grip.
        from = mb.vertexCount();
        block(mb, {0.0f, -0.03f, 0.0f}, {0.0145f, 0.042f, 0.022f}, 0.008f, kStockWood, Material::Plain);
        place(mb, from, glm::angleAxis(-0.55f, glm::vec3(1, 0, 0)), {0.0f, 0.004f, -0.02f});
        block(mb, {0.0f, bore - 0.088f, -0.414f}, {0.022f, 0.066f, 0.008f}, 0.007f, {0.05f, 0.05f, 0.05f}, Material::Plain);
    }
    triggerAndGuard(mb, bore - 0.03f, 0.04f, -0.02f, kBlued, true);
    // Sling studs.
    rod(mb, {0.0f, bore - 0.05f, 0.4f}, {0.0f, bore - 0.06f, 0.4f}, 0.003f, kSteel, Material::Metal, 8);
    rod(mb, {0.0f, bore - 0.13f, -0.33f}, {0.0f, bore - 0.14f, -0.33f}, 0.003f, kSteel, Material::Metal, 8);
    m.mesh = mb.data();
    m.muzzle = {0.0f, bore, 0.772f};
    m.ejection = {-0.02f, bore + 0.01f, 0.06f};
    return m;
}

// --- Bare Bones compound bow --------------------------------------------------
// Held in the left hand at the grip; the riser runs up and down (Y), the
// limbs sweep back toward the archer to the cams, and the string runs
// between the cams behind the grip (-Z).
WeaponModel buildBow()
{
    MeshBuilder mb;
    WeaponModel m;
    const glm::vec3 kRiser{0.16f, 0.17f, 0.12f};  // olive-drab anodised aluminium
    const glm::vec3 kCamo{0.25f, 0.22f, 0.15f};
    const glm::vec3 kLimb{0.08f, 0.08f, 0.07f};
    // The riser: a bent aluminium spine, thick at the grip, with cut-outs suggested by thin sections.
    struct R { float y, z, w, d; };
    const R riser[] = {{-0.37f, 0.01f, 0.011f, 0.026f}, {-0.26f, 0.06f, 0.012f, 0.02f}, {-0.14f, 0.07f, 0.012f, 0.018f},
                       {-0.07f, 0.035f, 0.016f, 0.024f}, {-0.035f, 0.0f, 0.017f, 0.03f}, {0.035f, 0.0f, 0.017f, 0.03f},
                       {0.07f, 0.035f, 0.013f, 0.024f}, {0.14f, 0.07f, 0.012f, 0.018f}, {0.26f, 0.06f, 0.012f, 0.02f},
                       {0.37f, 0.01f, 0.011f, 0.026f}};
    size_t from = mb.vertexCount();
    for (int i = 0; i + 1 < 10; ++i) {
        const R& a = riser[i];
        const R& b = riser[i + 1];
        const glm::vec3 pa{0.0f, a.y, a.z}, pb{0.0f, b.y, b.z};
        const glm::vec3 mid = (pa + pb) * 0.5f;
        const float len = glm::length(pb - pa);
        const size_t part = mb.vertexCount();
        block(mb, {0.0f, 0.0f, 0.0f}, {(a.w + b.w) * 0.5f, len * 0.5f + 0.004f, (a.d + b.d) * 0.25f}, 0.003f, kRiser,
              Material::Metal);
        place(mb, part, turnBetween(glm::vec3(0, 1, 0), (pb - pa) / len), mid);
    }
    metal(mb, from, 0.5f);
    // The grip: a rubbery camo wrap where the hand closes.
    mb.ellipsoid({0.0f, 0.0f, -0.004f}, {0.02f, 0.05f, 0.026f}, kCamo, Material::Plain, 14, 10);
    // Split limbs: two thin blades each end, sweeping back to the cams.
    glm::vec3 cam[2];
    for (int e = 0; e < 2; ++e) {
        const float sgn = e == 0 ? 1.0f : -1.0f;
        const glm::vec3 root{0.0f, 0.36f * sgn, 0.02f}, tip{0.0f, 0.5f * sgn, -0.085f};
        cam[e] = tip + glm::vec3(0.0f, 0.02f * sgn, -0.01f);
        for (int k = 0; k < 2; ++k) {
            const float x = k == 0 ? 0.011f : -0.011f;
            const glm::vec3 a = root + glm::vec3(x, 0, 0), b = tip + glm::vec3(x, 0, 0);
            const glm::vec3 d = glm::normalize(b - a);
            const float len = glm::length(b - a);
            const size_t part = mb.vertexCount();
            block(mb, {0.0f, 0.0f, 0.0f}, {0.0045f, len * 0.5f, 0.009f}, 0.001f, kLimb, Material::Plain);
            place(mb, part, turnBetween(glm::vec3(0, 1, 0), d), (a + b) * 0.5f);
        }
        // Limb pocket where the limbs meet the riser.
        block(mb, root + glm::vec3(0.0f, -0.02f * sgn, 0.0f), {0.021f, 0.025f, 0.02f}, 0.004f, kLimb, Material::Plain);
        // The cam: an eccentric wheel turning about X, with an axle.
        from = mb.vertexCount();
        rod(mb, cam[e] + glm::vec3(0.007f, 0, 0), cam[e] - glm::vec3(0.007f, 0, 0), 0.042f, kGunmetal, Material::Metal, 20);
        rod(mb, cam[e] + glm::vec3(0.016f, 0, 0), cam[e] - glm::vec3(0.016f, 0, 0), 0.006f, kSteel, Material::Metal, 10);
        metal(mb, from, 0.35f);
    }
    // Cables: two thin lines from cam to cam, held aside by the cable guard.
    const glm::vec3 kCable{0.1f, 0.1f, 0.1f};
    for (int k = 0; k < 2; ++k) {
        const float x = k == 0 ? 0.03f : 0.034f;
        const glm::vec3 guard{x, 0.0f, -0.05f};
        rod(mb, cam[0] + glm::vec3(0.004f, -0.03f, 0.02f), guard, 0.0018f, kCable, Material::Plain, 6, false);
        rod(mb, guard, cam[1] + glm::vec3(0.004f, 0.03f, 0.02f), 0.0018f, kCable, Material::Plain, 6, false);
    }
    rod(mb, {0.0f, -0.07f, 0.03f}, {0.036f, -0.07f, -0.06f}, 0.004f, kGunmetal, Material::Metal, 8);
    // Sight: a ring housing with glowing fibre pins, on the archer's side (-X).
    from = mb.vertexCount();
    rod(mb, {-0.012f, 0.07f, 0.06f}, {-0.012f, 0.07f, 0.14f}, 0.005f, kGunmetal, Material::Metal, 8);
    rod(mb, {-0.012f, 0.07f, 0.14f}, {-0.012f, 0.07f, 0.15f}, 0.026f, kGunmetal, Material::Metal, 20, false);
    metal(mb, from, 0.5f);
    const glm::vec3 pins[3] = {{0.2f, 1.0f, 0.25f}, {1.0f, 0.85f, 0.1f}, {1.0f, 0.2f, 0.1f}};
    for (int i = 0; i < 3; ++i)
        block(mb, {-0.012f, 0.078f - 0.008f * float(i), 0.145f}, {0.0025f, 0.0025f, 0.002f}, 0.0f, pins[i], Material::Emissive);
    // Stabilizer: a rod out the front below the grip, with a rubber dampener.
    rod(mb, {0.0f, -0.055f, 0.04f}, {0.0f, -0.06f, 0.26f}, 0.009f, kPolymer, Material::Plain, 12);
    rod(mb, {0.0f, -0.06f, 0.26f}, {0.0f, -0.061f, 0.3f}, 0.014f, kCamo, Material::Plain, 12);
    // The arrow rest just above the grip.
    block(mb, {-0.016f, 0.035f, 0.03f}, {0.008f, 0.006f, 0.012f}, 0.002f, kPolymer, Material::Plain);
    m.mesh = mb.data();
    m.stringTop = cam[0] + glm::vec3(0.0f, -0.01f, -0.036f);
    m.stringBottom = cam[1] + glm::vec3(0.0f, 0.01f, -0.036f);
    m.stringRest = {-0.012f, 0.035f, -0.17f}; // brace height: 17 cm behind the grip
    m.muzzle = {-0.016f, 0.042f, 0.04f};
    return m;
}

// --- Pine-Apple M67 (frag grenade: 64 mm steel sphere, fuse on top) ----------
// Held in the palm: the body's centre at the grip, the fuse up (+Y).
WeaponModel buildGrenade()
{
    MeshBuilder mb;
    WeaponModel m;
    const glm::vec3 kOlive{0.24f, 0.26f, 0.15f};
    const glm::vec3 kYellow{0.78f, 0.66f, 0.18f};
    // The body: a smooth steel ball, painted olive, with a yellow band (HE filler).
    std::vector<redline::LoftRing> body;
    for (int i = 0; i <= 10; ++i) {
        const float a = -kPi * 0.5f + kPi * float(i) / 10.0f;
        const float r = 0.032f * std::cos(a);
        const bool band = i == 6;
        body.push_back({{0.0f, 0.0f, 0.032f * std::sin(a)}, std::max(r, 0.004f), std::max(r, 0.004f), band ? kYellow : kOlive});
    }
    size_t from = mb.vertexCount();
    lathe(mb, body, 18, Material::Plain);
    place(mb, from, glm::angleAxis(-kPi * 0.5f, glm::vec3(1, 0, 0)), {0.0f, 0.0f, 0.0f}); // its axis up
    // The fuse: a short steel neck and cap.
    from = mb.vertexCount();
    mb.cylinder({0.0f, 0.028f, 0.0f}, 0.0095f, 0.02f, kSteel * 0.7f, Material::Metal, 12);
    mb.cylinder({0.0f, 0.046f, 0.0f}, 0.007f, 0.008f, kSteel * 0.7f, Material::Metal, 12);
    metal(mb, from, 0.4f);
    // The safety lever (the spoon): a thin strip down the side.
    from = mb.vertexCount();
    block(mb, {0.0f, 0.045f, 0.012f}, {0.006f, 0.002f, 0.012f}, 0.0f, kOlive * 0.8f, Material::Plain);
    block(mb, {0.0f, 0.012f, 0.033f}, {0.006f, 0.03f, 0.0015f}, 0.0f, kOlive * 0.8f, Material::Plain);
    // The pin's ring, out to the side.
    from = mb.vertexCount();
    for (int i = 0; i < 10; ++i) {
        const float a0 = 2.0f * kPi * float(i) / 10.0f, a1 = 2.0f * kPi * float(i + 1) / 10.0f;
        const glm::vec3 p0{-0.018f, 0.038f + 0.011f * std::sin(a0), 0.011f * std::cos(a0)};
        const glm::vec3 p1{-0.018f, 0.038f + 0.011f * std::sin(a1), 0.011f * std::cos(a1)};
        block(mb, (p0 + p1) * 0.5f, {0.0012f, 0.0012f, 0.0012f}, 0.0f, kSteel, Material::Metal);
    }
    metal(mb, from, 0.25f);
    m.mesh = mb.data();
    m.muzzle = {0.0f, 0.0f, 0.04f};
    return m;
}

// --- Stick-Em-Up C4 (two blocks of plastic explosive, taped, radio detonator)
WeaponModel buildSticky()
{
    MeshBuilder mb;
    WeaponModel m;
    const glm::vec3 kWrap{0.30f, 0.31f, 0.22f};  // olive mylar film
    const glm::vec3 kTape{0.05f, 0.05f, 0.05f};
    // Two 28 x 5 x 4 cm blocks side by side, held flat in the palm.
    block(mb, {0.0f, 0.0f, 0.0f}, {0.051f, 0.021f, 0.14f}, 0.003f, kWrap, Material::Plain);
    // Black tape bands round them.
    for (float z : {-0.09f, 0.0f, 0.09f})
        block(mb, {0.0f, 0.0f, z}, {0.0525f, 0.0225f, 0.012f}, 0.003f, kTape, Material::Plain);
    // The seam between the two blocks.
    block(mb, {0.0f, 0.0215f, 0.0f}, {0.0012f, 0.0006f, 0.139f}, 0.0f, kWrap * 0.5f, Material::Plain);
    // The radio receiver/detonator on top: a small box, antenna, a red light.
    block(mb, {0.0f, 0.033f, 0.05f}, {0.022f, 0.012f, 0.032f}, 0.003f, glm::vec3(0.07f, 0.07f, 0.075f), Material::Plain);
    size_t from = mb.vertexCount();
    mb.cylinder({0.014f, 0.045f, 0.072f}, 0.0018f, 0.09f, kSteel * 0.5f, Material::Metal, 6);
    metal(mb, from, 0.4f);
    block(mb, {-0.01f, 0.0455f, 0.03f}, {0.003f, 0.0015f, 0.003f}, 0.0f, glm::vec3(1.0f, 0.08f, 0.05f), Material::Emissive);
    // The blasting cap's wires into the block.
    block(mb, {0.0f, 0.024f, 0.012f}, {0.0015f, 0.0015f, 0.008f}, 0.0f, glm::vec3(0.7f, 0.1f, 0.08f), Material::Plain);
    m.mesh = mb.data();
    m.muzzle = {0.0f, 0.0f, 0.14f};
    return m;
}

// --- Rocket Pocket RPG (a 40 mm launch tube on the shoulder) ----------------
// Origin at the rear (trigger) grip; the tube runs above it, the venturi
// flares out behind the shoulder, the warhead (drawn on its own, see
// buildRocketMesh) sits in the muzzle when loaded.
WeaponModel buildLauncher()
{
    MeshBuilder mb;
    WeaponModel m;
    const glm::vec3 kTube{0.17f, 0.19f, 0.12f};    // olive-painted steel
    const glm::vec3 kWood{0.40f, 0.20f, 0.08f};    // birch heat guards
    const float ty = 0.095f;                         // tube axis above the grip
    std::vector<redline::LoftRing> tube = {
        {{0.0f, ty, -0.66f}, 0.046f, 0.046f, kGunmetal}, // venturi bell
        {{0.0f, ty, -0.56f}, 0.034f, 0.034f, kGunmetal},
        {{0.0f, ty, -0.48f}, 0.024f, 0.024f, kTube},
        {{0.0f, ty, 0.30f}, 0.024f, 0.024f, kTube},
        {{0.0f, ty, 0.34f}, 0.027f, 0.027f, kTube},       // muzzle lip
    };
    size_t from = mb.vertexCount();
    lathe(mb, tube, 18, Material::Metal);
    metal(mb, from, 0.55f);
    // The bore, dark, so the muzzle reads as open.
    mb.quad({-0.02f, ty - 0.02f, 0.341f}, {0.02f, ty - 0.02f, 0.341f}, {0.02f, ty + 0.02f, 0.341f}, {-0.02f, ty + 0.02f, 0.341f}, kBore,
            Material::Plain);
    // Two wooden heat guards round the middle (where the hands and cheek go).
    for (float z : {-0.2f, 0.05f}) {
        std::vector<redline::LoftRing> guard = {{{0.0f, ty, z}, 0.0275f, 0.0275f, kWood}, {{0.0f, ty, z + 0.17f}, 0.0275f, 0.0275f, kWood}};
        lathe(mb, guard, 16, Material::Plain);
    }
    // Trigger grip (here) and the fore grip, both raked forward.
    from = mb.vertexCount();
    block(mb, {0.0f, -0.01f, 0.0f}, {0.014f, 0.055f, 0.02f}, 0.005f, kPolymer, Material::Plain);
    place(mb, from, glm::angleAxis(0.25f, glm::vec3(1, 0, 0)), {0.0f, 0.02f, 0.0f});
    block(mb, {0.0f, 0.05f, 0.035f}, {0.005f, 0.012f, 0.012f}, 0.0f, kGunmetal, Material::Metal); // trigger guard
    from = mb.vertexCount();
    block(mb, {0.0f, -0.01f, 0.0f}, {0.013f, 0.05f, 0.018f}, 0.005f, kPolymer, Material::Plain);
    place(mb, from, glm::angleAxis(0.2f, glm::vec3(1, 0, 0)), {0.0f, 0.03f, 0.27f});
    // The optical sight on the left of the tube, iron sights on top.
    block(mb, {0.045f, ty + 0.03f, -0.02f}, {0.016f, 0.022f, 0.07f}, 0.004f, glm::vec3(0.06f, 0.065f, 0.05f), Material::Plain);
    from = mb.vertexCount();
    mb.cylinder({0.045f, ty + 0.03f, -0.11f}, 0.012f, 0.03f, glm::vec3(0.05f), Material::Plain, 10);
    place(mb, from, glm::angleAxis(kPi * 0.5f, glm::vec3(1, 0, 0)), {0.0f, 0.0f, 0.0f});
    block(mb, {0.0f, ty + 0.032f, 0.28f}, {0.003f, 0.009f, 0.003f}, 0.0f, kGunmetal, Material::Metal);
    block(mb, {0.0f, ty + 0.03f, 0.0f}, {0.008f, 0.007f, 0.006f}, 0.0f, kGunmetal, Material::Metal);
    // Sling swivels.
    block(mb, {0.0f, ty - 0.028f, -0.38f}, {0.002f, 0.006f, 0.01f}, 0.0f, kSteel, Material::Metal);
    m.mesh = mb.data();
    m.muzzle = {0.0f, ty, 0.36f};
    m.ejection = {0.0f, ty, -0.66f}; // the back-blast comes out here
    return m;
}

} // namespace

// The rocket: an 85 mm HE warhead on a 40 mm motor tube with fold-out fins.
// Origin where it sits in the muzzle (the warhead's base), +Z its nose.
redline::MeshData buildRocketMesh()
{
    MeshBuilder mb;
    const glm::vec3 kWarhead{0.22f, 0.27f, 0.14f};
    const glm::vec3 kBand{0.55f, 0.08f, 0.06f};
    std::vector<redline::LoftRing> war = {
        {{0.0f, 0.0f, -0.02f}, 0.02f, 0.02f, kWarhead},
        {{0.0f, 0.0f, 0.02f}, 0.0425f, 0.0425f, kWarhead},
        {{0.0f, 0.0f, 0.09f}, 0.0425f, 0.0425f, kBand},
        {{0.0f, 0.0f, 0.1f}, 0.0425f, 0.0425f, kWarhead},
        {{0.0f, 0.0f, 0.2f}, 0.032f, 0.032f, kWarhead},
        {{0.0f, 0.0f, 0.28f}, 0.012f, 0.012f, kWarhead},
        {{0.0f, 0.0f, 0.31f}, 0.008f, 0.008f, kSteel}, // the fuse probe
    };
    size_t from = mb.vertexCount();
    lathe(mb, war, 18, Material::Plain);
    // The motor and its fins, mostly inside the tube until it flies.
    std::vector<redline::LoftRing> motor = {{{0.0f, 0.0f, -0.48f}, 0.019f, 0.019f, kGunmetal}, {{0.0f, 0.0f, -0.02f}, 0.019f, 0.019f, kGunmetal}};
    from = mb.vertexCount();
    lathe(mb, motor, 12, Material::Metal);
    metal(mb, from, 0.5f);
    for (int i = 0; i < 4; ++i) {
        const float a = kPi * 0.25f + kPi * 0.5f * float(i);
        const glm::vec3 out{std::cos(a), std::sin(a), 0.0f};
        const glm::vec3 side{-out.y, out.x, 0.0f};
        const glm::vec3 r0 = out * 0.019f, r1 = out * 0.06f;
        const glm::vec3 z0{0.0f, 0.0f, -0.47f}, z1{0.0f, 0.0f, -0.39f};
        mb.quad(r0 + z0 + side * 0.001f, r1 + z0 + side * 0.001f, r1 + z1 + side * 0.001f, r0 + z1 + side * 0.001f, kGunmetal, Material::Plain);
        mb.quad(r0 + z1 - side * 0.001f, r1 + z1 - side * 0.001f, r1 + z0 - side * 0.001f, r0 + z0 - side * 0.001f, kGunmetal, Material::Plain);
    }
    return mb.data();
}

const char* blenderGunFile(WeaponId id)
{
    switch (id) {
    case WeaponId::Pistol: return "glockenspiel_g19";
    case WeaponId::Smg: return "uzi_does_it";
    case WeaponId::Rifle: return "kalashnicough_ak";
    case WeaponId::Shotgun: return "mossbird_500";
    case WeaponId::HuntingRifle: return "wimpchester_70";
    default: return nullptr;
    }
}

namespace {

// The Blender-made gun (assets/models/guns/<name>.glb, tools/blender/make_guns.py):
// its metal parts shaded as metal, the rest plain, no textures (baked occlusion in the
// vertex colours). Same origin and axes as the code-built models.
bool loadBlenderGun(const char* name, redline::MeshData& out)
{
    if (!name)
        return false;
    const std::string path = redline::assetPath(std::string("models/guns/") + name + ".glb");
    if (!redline::fileExists(path))
        return false;
    redline::TextureLibrary none; // the guns carry no textures: nothing is added
    redline::MeshData merged;
    for (const auto& [suffix, material] :
         {std::pair<const char*, Material>{"_metal", Material::Metal}, {"_plain", Material::Plain}}) {
        redline::ModelLoadOptions opt;
        opt.material = material;
        opt.nodes = {std::string(name) + suffix};
        redline::MeshData part;
        std::string error;
        if (!redline::loadGltfModel(path, none, part, opt, &error))
            continue;
        const auto base = uint32_t(merged.vertices.size());
        merged.vertices.insert(merged.vertices.end(), part.vertices.begin(), part.vertices.end());
        for (uint32_t i : part.indices)
            merged.indices.push_back(base + i);
    }
    if (merged.indices.empty() || none.size() != 0)
        return false;
    for (const Vertex& v : merged.vertices)
        merged.bounds.include(v.position);
    out = std::move(merged);
    return true;
}

} // namespace

WeaponModel buildWeaponModel(WeaponId id)
{
    WeaponModel m = buildCodeModel(id);
    // Prefer the detailed Blender model where there is one (the code-built one is the fallback,
    // and keeps the muzzle and ejection points, which the Blender script matches).
    if (!gunModelsOff())
        loadBlenderGun(blenderGunFile(id), m.mesh);
    findMounts(m);
    return m;
}

namespace {

// Every place a line crosses the mesh's triangles: the parameters t along origin + t * dir.
std::vector<float> crossings(const redline::MeshData& mesh, const glm::vec3& origin, const glm::vec3& dir)
{
    std::vector<float> ts;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const glm::vec3& a = mesh.vertices[mesh.indices[i]].position;
        const glm::vec3& b = mesh.vertices[mesh.indices[i + 1]].position;
        const glm::vec3& c = mesh.vertices[mesh.indices[i + 2]].position;
        const glm::vec3 e1 = b - a, e2 = c - a;
        const glm::vec3 p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-12f)
            continue;
        const glm::vec3 s = origin - a;
        const float u = glm::dot(s, p) / det;
        if (u < 0.0f || u > 1.0f)
            continue;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(dir, q) / det;
        if (v < 0.0f || u + v > 1.0f)
            continue;
        ts.push_back(glm::dot(e2, q) / det);
    }
    return ts;
}

} // namespace

void findMounts(WeaponModel& m)
{
    const float L = std::max(m.muzzle.z, 0.05f);
    const bool handgun = L < 0.3f;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // Top: where a line straight down the centre meets the top of the slide or receiver,
    // over the rear (the front sight and scopes are elsewhere).
    const float zTop = std::clamp(0.3f * L, 0.03f, 0.12f);
    float yTop = -1e9f;
    for (float t : crossings(m.mesh, glm::vec3(0.0f, 0.0f, zTop), up))
        if (t > m.muzzle.y - 0.01f && t < m.muzzle.y + 0.06f)
            yTop = std::max(yTop, t);
    // Under: the bottom of the dust cover (handguns) or the fore-end, ignoring what hangs
    // lower (magazines, drums, bipods): the first surface going down from the bore.
    const float zUnder = handgun ? 0.8f * L : 0.55f * L;
    float yUnder = 1e9f;
    {
        std::vector<float> ts = crossings(m.mesh, glm::vec3(0.0f, m.muzzle.y, zUnder), -up);
        std::sort(ts.begin(), ts.end());
        // Crossings come in pairs (into a part, out of it): the bottom of the first solid run.
        float lowest = -1.0f;
        for (float t : ts)
            if (t >= 0.0f && t < 0.06f)
                lowest = t;
        if (lowest >= 0.0f)
            yUnder = m.muzzle.y - lowest;
    }
    // Side: the outside of the left flank at the under-rail's spot, just under the bore.
    float xSide = -1e9f;
    const float ySide = m.muzzle.y - 0.012f;
    for (float t : crossings(m.mesh, glm::vec3(0.0f, ySide, zUnder - 0.02f), glm::vec3(1.0f, 0.0f, 0.0f)))
        if (t > 0.0f && t < 0.05f)
            xSide = std::max(xSide, t);
    if (yTop < -1e8f)
        yTop = m.muzzle.y + 0.015f;
    if (yUnder > 1e8f)
        yUnder = m.muzzle.y - 0.03f;
    if (xSide < -1e8f)
        xSide = 0.015f;
    m.topRail = {0.0f, yTop, zTop};
    m.underRail = {0.0f, yUnder, zUnder};
    m.sideRail = {xSide, ySide, zUnder - 0.02f};
}

namespace {

const char* attachmentFile(Attachment a)
{
    switch (a) {
    case Attachment::Suppressor: return "att_suppressor";
    case Attachment::Compensator: return "att_compensator";
    case Attachment::RedDot: return "att_reddot";
    case Attachment::Scope: return "att_scope";
    case Attachment::Light: return "att_light";
    case Attachment::Laser: return "att_laser";
    case Attachment::ForeGrip: return "att_foregrip";
    default: return nullptr;
    }
}

} // namespace

redline::MeshData buildAttachmentMesh(Attachment a)
{
    redline::MeshData mesh;
    loadBlenderGun(attachmentFile(a), mesh);
    return mesh;
}

float muzzleExtension(Attachment a)
{
    switch (a) {
    case Attachment::Suppressor: return 0.186f;
    case Attachment::Compensator: return 0.045f;
    default: return 0.0f;
    }
}

WeaponModel buildWeaponModel(GunModel model)
{
    const GunSpec& g = gunSpec(model);
    if (model == GunModel::None || defaultModel(g.slot) == model)
        return buildWeaponModel(g.slot);
    WeaponModel m = buildCodeModel(g.slot);
    const bool own = !gunModelsOff() && g.file && loadBlenderGun(g.file, m.mesh);
    if (own) {
        // The Blender script puts the muzzle at the model's front (+Z), on the bore line
        // (its height: the highest point of the front 2 cm is the front sight, so the bore
        // is found as the middle of the barrel's end instead).
        m.muzzle.z = m.mesh.bounds.max.z;
        float lo = 1e9f, hi = -1e9f;
        for (const auto& v : m.mesh.vertices)
            if (v.position.z > m.muzzle.z - 0.004f && std::abs(v.position.x) < 0.03f) {
                lo = std::min(lo, v.position.y);
                hi = std::max(hi, v.position.y);
            }
        if (hi > lo)
            m.muzzle.y = 0.5f * (lo + hi);
    } else {
        if (!gunModelsOff())
            loadBlenderGun(blenderGunFile(g.slot), m.mesh);
        const float stock = gunSpec(defaultModel(g.slot)).muzzle;
        if (stock > 0.0f)
            m.muzzle.z *= g.muzzle / stock;
    }
    findMounts(m);
    return m;
}

bool gunModelsOff()
{
    static const bool off = std::getenv("REDLINE_CODE_GUNS") != nullptr;
    return off;
}

WeaponModel buildCodeModel(WeaponId id)
{
    switch (id) {
    case WeaponId::Pistol: return buildPistol();
    case WeaponId::Smg: return buildSmg();
    case WeaponId::Rifle: return buildRifle();
    case WeaponId::Shotgun: return buildShotgun();
    case WeaponId::Bat: return buildBat();
    case WeaponId::Knife: return buildKnife();
    case WeaponId::HuntingRifle: return buildHuntingRifle();
    case WeaponId::Bow: return buildBow();
    case WeaponId::Grenade: return buildGrenade();
    case WeaponId::Sticky: return buildSticky();
    case WeaponId::Rocket: return buildLauncher();
    default: return {};
    }
}

CaseKind casingFor(WeaponId id)
{
    return id == WeaponId::Rifle || id == WeaponId::HuntingRifle ? CaseKind::Rifle : id == WeaponId::Shotgun ? CaseKind::Shell : CaseKind::Pistol;
}

float caseMeshLength(CaseKind kind)
{
    switch (kind) {
    case CaseKind::Shell: return 0.069f;
    case CaseKind::Rifle:
    case CaseKind::SteelRifle: return 0.039f;
    case CaseKind::Confetti: return 0.003f;
    default: return 0.019f;
    }
}

redline::MeshData buildCasingMesh(CaseKind kind)
{
    MeshBuilder mb;
    const glm::vec3 brass{0.78f, 0.58f, 0.26f};
    if (kind == CaseKind::Shell) {
        // A red plastic hull, crimped at the mouth, on a brass head with its rim.
        mb.cylinder({0.0f, -0.035f, 0.0f}, 0.0105f, 0.055f, {0.62f, 0.06f, 0.05f}, Material::Plain, 12);
        const size_t from = mb.vertexCount();
        mb.cylinder({0.0f, -0.035f, 0.0f}, 0.0112f, 0.014f, brass, Material::Metal, 12);
        metal(mb, from, 0.2f);
    } else if (kind == CaseKind::Confetti) {
        // A few-millimetre paper tag (AFID): a flat chip.
        mb.cylinder({0.0f, -0.0002f, 0.0f}, 0.0025f, 0.0004f, {0.95f, 0.85f, 0.2f}, Material::Plain, 6);
    } else {
        const bool rifle = kind == CaseKind::Rifle || kind == CaseKind::SteelRifle;
        const float len = rifle ? 0.039f : 0.019f;
        const float r = rifle ? 0.0056f : 0.0049f;
        const glm::vec3 col = kind == CaseKind::SteelRifle ? glm::vec3(0.3f, 0.33f, 0.24f) // green-grey lacquer
                              : kind == CaseKind::Nickel   ? glm::vec3(0.74f, 0.74f, 0.72f)
                                                           : brass;
        mb.cylinder({0.0f, -len * 0.5f, 0.0f}, r, len, col, Material::Metal, 10);
        if (rifle)
            mb.cylinder({0.0f, len * 0.5f - 0.004f, 0.0f}, r * 0.7f, 0.006f, col, Material::Metal, 10);
        metal(mb, 0, kind == CaseKind::SteelRifle ? 0.45f : 0.2f);
    }
    return mb.data();
}

redline::MeshData buildArrowMesh()
{
    MeshBuilder mb;
    const glm::vec3 kShaft{0.05f, 0.05f, 0.055f};
    // Carbon shaft from the nock to the insert behind the broadhead.
    size_t from = mb.vertexCount();
    rod(mb, {0.0f, 0.0f, -kArrowLength}, {0.0f, 0.0f, -0.045f}, 0.0038f, kShaft, Material::Metal, 8, false);
    metal(mb, from, 0.4f);
    // The nock: a bright orange plastic cap with a slot.
    block(mb, {0.0f, 0.0f, -kArrowLength - 0.006f}, {0.0042f, 0.0042f, 0.007f}, 0.001f, {1.0f, 0.42f, 0.05f}, Material::Plain);
    // Three vanes near the nock, 120 degrees apart (one bright "cock" vane).
    for (int i = 0; i < 3; ++i) {
        const float a = float(i) * 2.0f * kPi / 3.0f;
        const glm::vec3 out{std::cos(a), std::sin(a), 0.0f};
        const glm::vec3 c = i == 0 ? glm::vec3(1.0f, 0.4f, 0.05f) : glm::vec3(0.93f, 0.93f, 0.9f);
        const glm::vec3 r0 = out * 0.0038f, r1 = out * 0.016f;
        const float z0 = -kArrowLength + 0.03f, z1 = -kArrowLength + 0.11f;
        const glm::vec3 a0{r0.x, r0.y, z0}, a1{r0.x, r0.y, z1}, b0{r1.x, r1.y, z0 + 0.012f}, b1{r1.x * 0.4f, r1.y * 0.4f, z1};
        mb.quad(a0, a1, b1, b0, c, Material::Plain);
        mb.quad(a0, b0, b1, a1, c, Material::Plain);
    }
    // Broadhead: a steel ferrule and three razor blades to the point.
    from = mb.vertexCount();
    rod(mb, {0.0f, 0.0f, -0.048f}, {0.0f, 0.0f, -0.025f}, 0.0045f, kSteel, Material::Metal, 8);
    for (int i = 0; i < 3; ++i) {
        const float a = float(i) * 2.0f * kPi / 3.0f + 0.5f;
        const glm::vec3 out{std::cos(a), std::sin(a), 0.0f};
        const glm::vec3 base0 = glm::vec3(0, 0, -0.03f), base1 = out * 0.014f + glm::vec3(0, 0, -0.03f);
        const glm::vec3 tip{0.0f, 0.0f, 0.0f};
        mb.triangle(base0, base1, tip, kSteel, Material::Metal);
        mb.triangle(base0, tip, base1, kSteel, Material::Metal);
    }
    metal(mb, from, 0.15f);
    return mb.data();
}

redline::MeshData buildMuzzleFlashMesh(bool big)
{
    MeshBuilder mb;
    const float len = big ? 0.34f : 0.2f, width = big ? 0.075f : 0.05f;
    const glm::vec3 hot{1.0f, 0.86f, 0.55f};
    // Four petals around the bore, plus a forward flame along it (both faces of each).
    for (int i = 0; i < 4; ++i) {
        const float a = float(i) * kPi * 0.5f + 0.4f;
        const glm::vec3 side(std::cos(a), std::sin(a), 0.0f);
        const glm::vec3 tip = side * (width * 1.2f) + glm::vec3(0, 0, 0.03f);
        const glm::vec3 w = glm::vec3(-side.y, side.x, 0.0f) * (width * 0.25f);
        mb.triangle(-w, w, tip, hot, Material::Emissive);
        mb.triangle(w, -w, tip, hot, Material::Emissive);
    }
    for (int i = 0; i < 3; ++i) {
        const float a = float(i) * kPi / 3.0f;
        const glm::vec3 side(std::cos(a) * width * 0.5f, std::sin(a) * width * 0.5f, 0.0f);
        const glm::vec3 tip(0.0f, 0.0f, len);
        const glm::vec3 mid = side * 1.4f + glm::vec3(0, 0, len * 0.35f);
        mb.quad(-side, -mid + glm::vec3(0, 0, len * 0.7f), tip, mid, hot, Material::Emissive);
        mb.quad(mid, tip, -mid + glm::vec3(0, 0, len * 0.7f), -side, hot, Material::Emissive);
    }
    return mb.data();
}

} // namespace sandbox::combat
