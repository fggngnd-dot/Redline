#include "CityView.h"

#include "../Simulation.h"
#include "../OneOffCars.h"
#include "../Random.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <unordered_map>

namespace sandbox::city {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;

namespace {

constexpr float kPi = 3.14159265f;
const glm::vec3 kBuildYellowView{0.93f, 0.68f, 0.05f}; // (the boom truck's band, CarModels.cpp)

std::unique_ptr<Mesh> upload(const MeshData& d) { return std::make_unique<Mesh>(d); }

glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }
glm::mat3 pitchMat(float a) { return glm::mat3_cast(glm::angleAxis(a, glm::vec3(1, 0, 0))); }

// A 95-gallon wheeled cart: origin on the ground under its middle, +Z its front
// (the lid opens away from the handle), handle and wheels at the back (-Z).
MeshData buildCart(const glm::vec3& colour, bool open)
{
    MeshBuilder mb;
    const glm::vec3 dark = colour * 0.7f, axle{0.05f, 0.05f, 0.055f};
    const float hw = 0.34f, hd = 0.37f, h = 1.0f;
    // The tub: a little narrower at the bottom (two boxes stacked).
    mb.box({-hw + 0.04f, 0.10f, -hd + 0.05f}, {hw - 0.04f, 0.45f, hd - 0.04f}, colour, Material::Plain);
    mb.box({-hw, 0.45f, -hd}, {hw, h, hd}, colour, Material::Plain);
    // A rim round the top and ribs down the front.
    mb.box({-hw - 0.015f, h - 0.06f, -hd - 0.015f}, {hw + 0.015f, h, hd + 0.015f}, dark, Material::Plain);
    for (float x : {-0.18f, 0.0f, 0.18f})
        mb.box({x - 0.02f, 0.2f, hd - 0.02f}, {x + 0.02f, h - 0.08f, hd + 0.01f}, dark, Material::Plain);
    // Handle bar across the back, the axle and wheels under it.
    mb.box({-hw + 0.02f, h - 0.02f, -hd - 0.09f}, {hw - 0.02f, h + 0.03f, -hd - 0.03f}, dark, Material::Plain);
    mb.box({-hw, 0.10f, -hd - 0.06f}, {hw, 0.15f, -hd + 0.02f}, axle, Material::Plain);
    for (float sx : {-1.0f, 1.0f})
        mb.ellipsoid({sx * (hw + 0.02f), 0.13f, -hd + 0.0f}, {0.045f, 0.13f, 0.13f}, axle, Material::Plain, 14, 8);
    // The lid, hinged at the back: shut, or left hanging open a little after the truck.
    MeshBuilder lid;
    lid.box({-hw - 0.02f, 0.0f, 0.0f}, {hw + 0.02f, 0.05f, 2.0f * hd + 0.04f}, colour * 0.9f, Material::Plain);
    lid.box({-0.08f, -0.02f, 2.0f * hd + 0.02f}, {0.08f, 0.05f, 2.0f * hd + 0.06f}, dark, Material::Plain); // its lip
    const glm::mat3 lift = open ? pitchMat(-0.42f) : glm::mat3(1.0f);
    mb.append(lid.data(), lift, glm::vec3(0.0f, h, -hd - 0.02f));
    return mb.data();
}

} // namespace

CityView::CityView()
{
    const glm::vec3 colours[3] = {{0.035f, 0.036f, 0.04f}, {0.11f, 0.11f, 0.12f}, {0.06f, 0.17f, 0.09f}};
    for (int c = 0; c < 3; ++c)
        for (int o = 0; o < 2; ++o)
            m_cart[c][o] = upload(buildCart(colours[c], o == 1));
    {
        // A temporary "no parking" sign: orange card on a thin post, zip-tied to it.
        MeshBuilder mb;
        const glm::vec3 orange{0.98f, 0.42f, 0.04f}, white{0.95f, 0.95f, 0.93f}, metal{0.35f, 0.36f, 0.38f};
        mb.box({-0.025f, 0.0f, -0.025f}, {0.025f, 2.05f, 0.025f}, metal, Material::Metal);
        mb.box({-0.17f, 1.45f, 0.028f}, {0.17f, 1.95f, 0.034f}, orange, Material::Plain);
        mb.box({-0.15f, 1.80f, 0.034f}, {0.15f, 1.88f, 0.037f}, white, Material::Plain); // NO PARKING
        mb.box({-0.15f, 1.52f, 0.034f}, {0.15f, 1.56f, 0.037f}, white, Material::Plain); // TOW ZONE
        for (float y : {1.62f, 1.68f, 1.74f})
            mb.box({-0.12f, y, 0.034f}, {0.12f, y + 0.02f, 0.036f}, {0.08f, 0.05f, 0.03f}, Material::Plain); // the small print
        m_sign = upload(mb.data());
    }
    {
        // A ticket under the wiper.
        MeshBuilder mb;
        mb.box({-0.06f, 0.0f, -0.09f}, {0.06f, 0.004f, 0.09f}, {0.98f, 0.55f, 0.12f}, Material::Plain);
        mb.box({-0.055f, 0.004f, -0.08f}, {0.055f, 0.006f, -0.02f}, {0.95f, 0.95f, 0.92f}, Material::Plain);
        m_ticket = upload(mb.data());
    }
    {
        // A gutter broom: a disc of steel bristles.
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.46f, 0.07f, {0.28f, 0.27f, 0.25f}, Material::Plain, 18);
        mb.cylinder({0.0f, 0.07f, 0.0f}, 0.16f, 0.12f, {0.05f, 0.05f, 0.05f}, Material::Plain, 10);
        for (int k = 0; k < 6; ++k) {
            const float a = float(k) * kPi / 3.0f;
            mb.box({std::cos(a) * 0.3f - 0.03f, 0.065f, std::sin(a) * 0.3f - 0.03f},
                   {std::cos(a) * 0.3f + 0.03f, 0.075f, std::sin(a) * 0.3f + 0.03f}, {0.12f, 0.11f, 0.10f}, Material::Plain);
        }
        m_broom = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.5f}, {0.62f, 0.58f, 0.50f}, Material::Plain, 12, 8);
        m_dust = upload(mb.data());
    }
    {
        // A 28-inch traffic cone: orange, two white reflective collars, a square black base.
        MeshBuilder mb;
        const glm::vec3 orange{0.98f, 0.36f, 0.03f}, white{0.94f, 0.94f, 0.92f}, black{0.04f, 0.04f, 0.045f};
        mb.box({-0.19f, 0.0f, -0.19f}, {0.19f, 0.035f, 0.19f}, black, Material::Plain);
        const int rings = 7;
        for (int i = 0; i < rings; ++i) {
            const float y0 = 0.035f + float(i) * 0.09f, y1 = y0 + 0.09f;
            const float r = 0.14f - float(i) * 0.016f;
            const bool collar = i == 3 || i == 5;
            mb.cylinder({0.0f, y0, 0.0f}, r, y1 - y0, collar ? white : orange, Material::Plain, 14);
        }
        m_cone = upload(mb.data());
    }
    {
        // A pothole: a ragged dark hollow with loose stones round its lip (unit radius; scaled).
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 0.006f, {0.025f, 0.024f, 0.023f}, Material::Plain, 11);
        mb.cylinder({0.12f, 0.006f, -0.05f}, 0.62f, 0.002f, {0.012f, 0.012f, 0.012f}, Material::Plain, 9);
        for (int k = 0; k < 9; ++k) {
            const float a = float(k) * 0.7f + 0.3f, r = 1.05f + 0.12f * std::sin(float(k) * 2.3f);
            mb.box({std::cos(a) * r - 0.05f, 0.0f, std::sin(a) * r - 0.04f}, {std::cos(a) * r + 0.05f, 0.012f, std::sin(a) * r + 0.04f},
                   {0.22f, 0.21f, 0.2f}, Material::Plain);
        }
        m_hole = upload(mb.data());
    }
    {
        // A patch: a square of newer, blacker asphalt, a little proud of the road (unit half size).
        MeshBuilder mb;
        mb.box({-1.0f, 0.0f, -1.0f}, {1.0f, 0.006f, 1.0f}, {0.035f, 0.035f, 0.037f}, Material::Plain);
        m_patch = upload(mb.data());
        // Hot patch being raked in: a heap, steaming black (scaled by how much is in).
        MeshBuilder fill;
        fill.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.06f, 1.0f}, {0.03f, 0.03f, 0.03f}, Material::Plain, 12, 6);
        m_fill = upload(fill.data());
    }
    {
        // The arrow board's lamps: a row of amber lights pointing left (drawn lit, flashing).
        MeshBuilder mb;
        const glm::vec3 amber{1.0f, 0.55f, 0.08f};
        for (int i = 0; i < 6; ++i)
            mb.box({-0.75f + float(i) * 0.22f, -0.03f, 0.0f}, {-0.69f + float(i) * 0.22f, 0.03f, 0.02f}, amber, Material::Emissive);
        for (int i = 1; i < 3; ++i) {
            mb.box({-0.75f + float(i) * 0.12f, float(i) * 0.1f - 0.03f, 0.0f}, {-0.69f + float(i) * 0.12f, float(i) * 0.1f + 0.03f, 0.02f},
                   amber, Material::Emissive);
            mb.box({-0.75f + float(i) * 0.12f, -float(i) * 0.1f - 0.03f, 0.0f},
                   {-0.69f + float(i) * 0.12f, -float(i) * 0.1f + 0.03f, 0.02f}, amber, Material::Emissive);
        }
        m_arrow = upload(mb.data());
    }
    {
        // A catch pole: an aluminium pole with a cable loop at the end (along +Y, 0..1, scaled).
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.016f, 1.0f, {0.72f, 0.73f, 0.75f}, Material::Metal, 8);
        m_pole = upload(mb.data());
    }
    {
        // The line truck's turret: a white housing that turns on the pedestal (origin at its base).
        MeshBuilder mb;
        const glm::vec3 white{0.94f, 0.94f, 0.93f}, dark{0.12f, 0.12f, 0.13f};
        mb.box({-0.42f, 0.0f, -0.42f}, {0.42f, 0.45f, 0.42f}, white, Material::Paint);
        mb.box({-0.30f, 0.45f, -0.20f}, {0.30f, 0.75f, 0.30f}, white, Material::Paint);
        mb.box({-0.32f, 0.30f, 0.30f}, {0.32f, 0.70f, 0.38f}, dark, Material::Plain); // the boom's hinge pins
        m_turret = upload(mb.data());
        // Booms: unit length along +Z. The lower is steel, painted white; the upper is the
        // insulating fibreglass section (it reaches the live wires), with a yellow band.
        MeshBuilder lower;
        lower.box({-0.15f, -0.17f, 0.0f}, {0.15f, 0.17f, 1.0f}, white, Material::Paint);
        m_boomLower = upload(lower.data());
        MeshBuilder upper;
        upper.box({-0.11f, -0.13f, 0.0f}, {0.11f, 0.13f, 1.0f}, {0.88f, 0.88f, 0.86f}, Material::Plain);
        upper.box({-0.115f, -0.135f, 0.42f}, {0.115f, 0.135f, 0.5f}, {0.95f, 0.75f, 0.08f}, Material::Plain);
        m_boomUpper = upload(upper.data());
        // The bucket: a fibreglass basket (origin: the middle of its floor; +Z the way the boom faces).
        MeshBuilder bucket;
        const glm::vec3 glass{0.93f, 0.92f, 0.86f};
        bucket.box({-0.36f, 0.0f, -0.36f}, {0.36f, 1.05f, 0.36f}, glass, Material::Plain);
        bucket.box({-0.39f, 0.98f, -0.39f}, {0.39f, 1.08f, 0.39f}, dark, Material::Plain); // its rim
        bucket.box({-0.12f, 1.0f, -0.48f}, {0.12f, 1.3f, -0.36f}, dark, Material::Plain);   // the control head
        m_bucket = upload(bucket.data());
        // An outrigger: a steel leg (unit height, scaled) and its pad.
        MeshBuilder leg;
        leg.box({-0.09f, 0.0f, -0.09f}, {0.09f, 1.0f, 0.09f}, {0.08f, 0.08f, 0.09f}, Material::Metal);
        m_outrigger = upload(leg.data());
    }
    {
        // A Norway rat: brown-grey, a blunt nose, round ears, a long bare pinkish tail (+Z its front).
        MeshBuilder mb;
        const glm::vec3 fur{0.24f, 0.20f, 0.16f}, belly{0.36f, 0.32f, 0.27f}, tail{0.55f, 0.42f, 0.40f};
        mb.ellipsoid({0.0f, 0.055f, 0.0f}, {0.045f, 0.045f, 0.1f}, fur, Material::Plain, 10, 6);
        mb.ellipsoid({0.0f, 0.042f, 0.01f}, {0.038f, 0.03f, 0.08f}, belly, Material::Plain, 8, 5);
        mb.ellipsoid({0.0f, 0.06f, 0.11f}, {0.026f, 0.026f, 0.045f}, fur, Material::Plain, 8, 5);
        for (float sx : {-1.0f, 1.0f})
            mb.ellipsoid({sx * 0.02f, 0.088f, 0.095f}, {0.011f, 0.013f, 0.004f}, tail, Material::Plain, 6, 4);
        mb.box({-0.006f, 0.04f, -0.29f}, {0.006f, 0.05f, -0.09f}, tail, Material::Plain);
        m_rat = upload(mb.data());
        // A burrow: a dark hole in the dirt with the spoil kicked out of it.
        MeshBuilder hole;
        hole.cylinder({0.0f, 0.0f, 0.0f}, 0.17f, 0.012f, {0.22f, 0.17f, 0.12f}, Material::Plain, 10);
        hole.cylinder({0.0f, 0.012f, 0.0f}, 0.06f, 0.003f, {0.015f, 0.012f, 0.01f}, Material::Plain, 10);
        m_burrow = upload(hole.data());
        // Stamped shut, a few blue-green bait pellets spilled beside it.
        MeshBuilder bait;
        bait.cylinder({0.0f, 0.0f, 0.0f}, 0.15f, 0.015f, {0.3f, 0.23f, 0.16f}, Material::Plain, 10);
        for (int k = 0; k < 5; ++k) {
            const float a = float(k) * 1.3f;
            bait.box({std::cos(a) * 0.2f - 0.012f, 0.0f, std::sin(a) * 0.2f - 0.008f}, {std::cos(a) * 0.2f + 0.012f, 0.012f, std::sin(a) * 0.2f + 0.008f},
                     {0.15f, 0.45f, 0.42f}, Material::Plain);
        }
        m_bait = upload(bait.data());
    }
    buildSiteMeshes();
    {
        // The removal cot: an alloy frame on scissor legs and four castors, a black vinyl mattress,
        // along Z, 2 m long (origin: the middle of the mattress top).
        MeshBuilder mb;
        const glm::vec3 alloy{0.72f, 0.73f, 0.75f}, vinyl{0.035f, 0.035f, 0.04f}, rubber{0.02f, 0.02f, 0.02f};
        mb.box({-0.29f, -0.08f, -1.0f}, {0.29f, 0.0f, 1.0f}, vinyl, Material::Plain);
        for (float x : {-0.31f, 0.31f})
            mb.box({x - 0.02f, -0.11f, -1.04f}, {x + 0.02f, -0.07f, 1.04f}, alloy, Material::Metal); // side rails
        for (float z : {-0.75f, 0.75f})
            for (float x : {-0.22f, 0.22f}) {
                mb.box({x - 0.015f, -0.78f, z - 0.015f}, {x + 0.015f, -0.1f, z + 0.015f}, alloy, Material::Metal); // legs
                mb.ellipsoid({x, -0.76f, z}, {0.03f, 0.05f, 0.05f}, rubber, Material::Plain, 8, 4);            // castor
            }
        for (float z : {-0.75f, 0.75f})
            mb.box({-0.22f, -0.5f, z - 0.015f}, {0.22f, -0.47f, z + 0.015f}, alloy, Material::Metal); // cross braces
        mb.box({-0.29f, -0.1f, 1.04f}, {0.29f, -0.07f, 1.1f}, alloy, Material::Metal);   // handle at the foot
        mb.box({-0.29f, -0.1f, -1.1f}, {0.29f, -0.07f, -1.04f}, alloy, Material::Metal); // ... and the head
        m_cot = upload(mb.data());
    }
    {
        // A body bag: heavy black vinyl, the zip down the middle, two red straps over it.
        MeshBuilder mb;
        const glm::vec3 bag{0.03f, 0.03f, 0.033f}, zip{0.35f, 0.35f, 0.36f}, strap{0.55f, 0.06f, 0.05f};
        mb.ellipsoid({0.0f, 0.1f, -0.05f}, {0.27f, 0.12f, 0.88f}, bag, Material::Plain, 14, 8);
        mb.ellipsoid({0.0f, 0.13f, -0.78f}, {0.15f, 0.12f, 0.16f}, bag, Material::Plain, 10, 6); // the head end
        mb.box({-0.01f, 0.215f, -0.85f}, {0.01f, 0.225f, 0.75f}, zip, Material::Metal);
        for (float z : {-0.35f, 0.4f})
            mb.box({-0.3f, 0.0f, z - 0.03f}, {0.3f, 0.235f, z + 0.03f}, strap, Material::Plain);
        m_bodyBag = upload(mb.data());
    }
    {
        // The carrier's satchel: a navy canvas bag on a shoulder strap (on the left hip; origin
        // at the feet, +Z forward).
        MeshBuilder mb;
        const glm::vec3 canvas{0.10f, 0.13f, 0.24f}, flap{0.08f, 0.10f, 0.20f}, strap{0.05f, 0.06f, 0.10f};
        mb.box({0.17f, 0.78f, -0.14f}, {0.3f, 1.08f, 0.2f}, canvas, Material::Plain);
        mb.box({0.165f, 0.95f, -0.15f}, {0.305f, 1.1f, 0.21f}, flap, Material::Plain);
        mb.box({-0.14f, 1.05f, -0.03f}, {0.2f, 1.08f, 0.03f}, strap, Material::Plain); // up across the chest
        m_satchel = upload(mb.data());
    }
    buildYardMeshes();
    buildWinterMeshes();
    buildVendorMeshes();
    buildNewsMeshes();
}

namespace {

// A basis whose Y axis runs along `dir` (to stand an upright cylinder along a line).
glm::mat3 alongY(glm::vec3 dir)
{
    dir = glm::normalize(dir);
    glm::vec3 side = glm::cross(dir, glm::vec3(0, 0, 1));
    if (glm::length(side) < 1e-3f)
        side = glm::cross(dir, glm::vec3(1, 0, 0));
    side = glm::normalize(side);
    return glm::mat3(side, dir, glm::cross(side, dir));
}

// A round tube from a to b.
void tube(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float radius, const glm::vec3& colour, Material m)
{
    const size_t first = mb.vertexCount();
    mb.cylinder({0.0f, 0.0f, 0.0f}, radius, glm::length(b - a), colour, m, 8);
    mb.transformFrom(first, alongY(b - a), a);
}

} // namespace

// The school bus's lights and stop arm; the landscapers' trailer, mower, trimmer and blower.
void CityView::buildYardMeshes()
{
    {
        // One lit lens of the 8-way lights (the housings are in the bus's body, CarModels.cpp).
        MeshBuilder red, amber;
        red.box({-0.12f, -0.105f, -0.03f}, {0.12f, 0.105f, 0.03f}, {1.0f, 0.08f, 0.04f}, Material::Emissive);
        amber.box({-0.12f, -0.105f, -0.03f}, {0.12f, 0.105f, 0.03f}, {1.0f, 0.55f, 0.08f}, Material::Emissive);
        m_busRed = upload(red.data());
        m_busAmber = upload(amber.data());
    }
    {
        // The stop arm: a red octagon with a white rim and a white band for the lettering, on a
        // short bracket; hinged at the origin, the sign out along +X, its faces along +-Z.
        MeshBuilder mb;
        const glm::vec3 red{0.62f, 0.03f, 0.03f}, white{0.92f, 0.92f, 0.9f}, steel{0.1f, 0.1f, 0.11f};
        const glm::mat3 stand = glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(1, 0, 0)) * glm::angleAxis(kPi / 8.0f, glm::vec3(0, 1, 0)));
        size_t first = mb.vertexCount();
        mb.cylinder({0.0f, -0.008f, 0.0f}, 0.24f, 0.016f, white, Material::Paint, 8);
        mb.transformFrom(first, stand, {0.34f, 0.0f, 0.0f});
        first = mb.vertexCount();
        mb.cylinder({0.0f, -0.012f, 0.0f}, 0.215f, 0.024f, red, Material::Paint, 8);
        mb.transformFrom(first, stand, {0.34f, 0.0f, 0.0f});
        for (float z : {-0.0125f, 0.0105f})
            mb.box({0.18f, -0.045f, z}, {0.5f, 0.045f, z + 0.002f}, white, Material::Plain); // "STOP"
        for (float y : {0.16f, -0.16f})
            for (float z : {-0.016f, 0.012f})
                mb.cylinder({0.34f, y - 0.02f, z}, 0.035f, 0.004f, glm::vec3(0.2f, 0.02f, 0.02f), Material::Plain, 10); // lamp lenses
        mb.box({0.0f, -0.05f, -0.015f}, {0.12f, 0.05f, 0.015f}, steel, Material::Metal);
        m_stopArm = upload(mb.data());
        MeshBuilder lamp;
        lamp.box({-0.04f, -0.04f, -0.02f}, {0.04f, 0.04f, 0.02f}, {1.0f, 0.08f, 0.04f}, Material::Emissive);
        m_armLamp = upload(lamp.data());
    }
    {
        // A 6x12 open utility trailer: the A-frame tongue from the hitch (origin), a mesh-sided
        // steel deck on one axle with fenders, along -Z.
        MeshBuilder mb;
        const glm::vec3 black{0.04f, 0.04f, 0.045f}, deck{0.25f, 0.24f, 0.22f}, tyre{0.02f, 0.02f, 0.02f}, rim{0.5f, 0.5f, 0.52f};
        const float hw = 0.8f, z0 = -1.0f, z1 = -3.6f, top = 0.48f;
        tube(mb, {0.0f, 0.42f, 0.0f}, {-hw, 0.42f, z0 - 0.05f}, 0.045f, black, Material::Metal);
        tube(mb, {0.0f, 0.42f, 0.0f}, {hw, 0.42f, z0 - 0.05f}, 0.045f, black, Material::Metal);
        mb.box({-0.07f, 0.38f, -0.25f}, {0.07f, 0.5f, 0.08f}, black, Material::Metal); // coupler
        mb.cylinder({0.25f, 0.1f, -0.55f}, 0.035f, 0.42f, black, Material::Metal, 8);  // jack
        mb.box({-hw, top - 0.1f, z1}, {hw, top, z0}, deck, Material::Metal);
        for (float sx : {-1.0f, 1.0f}) {
            mb.box({sx * hw - 0.04f, top, z1}, {sx * hw + 0.04f, top + 0.06f, z0}, black, Material::Metal);         // bottom rail
            mb.box({sx * hw - 0.03f, top + 0.42f, z1}, {sx * hw + 0.03f, top + 0.47f, z0}, black, Material::Metal);  // top rail
            for (float z = z0; z >= z1 - 0.01f; z -= 0.65f)
                mb.box({sx * hw - 0.025f, top, z - 0.05f}, {sx * hw + 0.025f, top + 0.45f, z}, black, Material::Metal); // posts
            for (int k = 1; k < 4; ++k)
                mb.box({sx * hw - 0.008f, top + float(k) * 0.11f, z1}, {sx * hw + 0.008f, top + float(k) * 0.11f + 0.012f, z0}, black,
                       Material::Metal); // mesh
            const float x = sx * (hw + 0.16f);
            const size_t first = mb.vertexCount();
            mb.cylinder({0.0f, -0.1f, 0.0f}, 0.3f, 0.2f, tyre, Material::Plain, 16);
            mb.cylinder({0.0f, -0.105f, 0.0f}, 0.17f, 0.21f, rim, Material::Metal, 12);
            mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(0, 0, 1))), {x, 0.3f, -2.4f});
            mb.box({x - 0.13f, 0.62f, -2.85f}, {x + 0.13f, 0.66f, -1.95f}, black, Material::Metal); // fender
        }
        mb.box({-hw, top - 0.1f, z0 - 0.02f}, {hw, top + 0.45f, z0}, black, Material::Metal); // front wall
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx * (hw - 0.1f) - 0.06f, 0.3f, z1 - 0.03f}, {sx * (hw - 0.1f) + 0.06f, 0.38f, z1}, {0.6f, 0.05f, 0.04f}, Material::Plain);
        m_trailer = upload(mb.data());
        // The gate: a mesh ramp, hinged at the origin (the deck's back edge), up along +Y.
        MeshBuilder gate;
        for (float sx : {-1.0f, 1.0f})
            gate.box({sx * (hw - 0.05f) - 0.03f, 0.0f, -0.03f}, {sx * (hw - 0.05f) + 0.03f, 1.05f, 0.03f}, black, Material::Metal);
        for (int k = 0; k <= 7; ++k)
            gate.box({-hw + 0.05f, float(k) * 0.145f, -0.02f}, {hw - 0.05f, float(k) * 0.145f + 0.03f, 0.02f}, black, Material::Metal);
        m_trailerGate = upload(gate.data());
    }
    {
        // A commercial walk-behind mower: a red deck on four wheels, the engine on top, the
        // handlebars back and up (origin on the ground under the deck, +Z forward).
        MeshBuilder mb;
        const glm::vec3 red{0.62f, 0.08f, 0.05f}, black{0.035f, 0.035f, 0.04f}, alu{0.6f, 0.6f, 0.62f}, bag{0.12f, 0.13f, 0.1f};
        mb.box({-0.38f, 0.1f, -0.3f}, {0.38f, 0.28f, 0.42f}, red, Material::Paint);
        mb.box({-0.18f, 0.28f, -0.12f}, {0.18f, 0.55f, 0.2f}, black, Material::Plain);  // engine
        mb.cylinder({0.0f, 0.55f, 0.04f}, 0.12f, 0.05f, red * 0.8f, Material::Paint, 12); // fuel cap / shroud
        for (float sx : {-1.0f, 1.0f}) {
            for (float z : {-0.32f, 0.36f}) {
                const float r = z > 0.0f ? 0.11f : 0.15f;
                const size_t first = mb.vertexCount();
                mb.cylinder({0.0f, -0.04f, 0.0f}, r, 0.08f, black, Material::Plain, 10);
                mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(0, 0, 1))), {sx * 0.42f, r, z});
            }
            tube(mb, {sx * 0.25f, 0.28f, -0.28f}, {sx * 0.25f, 0.98f, -1.0f}, 0.016f, alu, Material::Metal);
        }
        tube(mb, {-0.27f, 0.98f, -1.0f}, {0.27f, 0.98f, -1.0f}, 0.018f, black, Material::Plain); // grip
        mb.box({-0.2f, 0.12f, -0.75f}, {0.2f, 0.55f, -0.32f}, bag, Material::Plain);            // grass bag
        m_mower = upload(mb.data());
    }
    {
        // A string trimmer in the right hand (people's -X), the head down in front of the feet
        // (origin at the feet, +Z forward).
        MeshBuilder mb;
        const glm::vec3 orange{0.85f, 0.38f, 0.05f}, black{0.035f, 0.035f, 0.04f}, shaft{0.55f, 0.55f, 0.57f};
        mb.box({-0.32f, 0.88f, -0.32f}, {-0.16f, 1.04f, -0.12f}, orange, Material::Paint); // engine at the back
        tube(mb, {-0.22f, 0.95f, -0.15f}, {-0.16f, 0.1f, 0.85f}, 0.016f, shaft, Material::Metal);
        tube(mb, {-0.4f, 0.98f, 0.12f}, {0.05f, 0.98f, 0.18f}, 0.012f, black, Material::Plain); // bike handle
        mb.cylinder({-0.16f, 0.04f, 0.88f}, 0.08f, 0.06f, orange, Material::Paint, 12);        // head
        mb.box({-0.13f, 0.06f, 0.92f}, {-0.0f, 0.12f, 1.04f}, black, Material::Plain);          // guard
        m_trimmer = upload(mb.data());
    }
    {
        // A backpack leaf blower: the engine on the back, the tube from under the right arm down
        // to a nozzle a foot off the ground.
        MeshBuilder mb;
        const glm::vec3 orange{0.85f, 0.38f, 0.05f}, black{0.035f, 0.035f, 0.04f}, grey{0.3f, 0.3f, 0.31f};
        mb.box({-0.2f, 0.82f, -0.48f}, {0.2f, 1.42f, -0.18f}, orange, Material::Paint);
        mb.box({-0.17f, 0.9f, -0.5f}, {0.17f, 1.25f, -0.46f}, black, Material::Plain);
        mb.box({-0.22f, 0.8f, -0.24f}, {0.22f, 0.84f, -0.14f}, black, Material::Plain); // waist strap
        tube(mb, {-0.2f, 0.95f, -0.25f}, {-0.3f, 0.92f, 0.1f}, 0.05f, black, Material::Plain);
        tube(mb, {-0.3f, 0.92f, 0.1f}, {-0.36f, 0.3f, 0.95f}, 0.04f, grey, Material::Plain);
        m_blower = upload(mb.data());
    }
    {
        // A fan rake (Autumn S11): ash handle, a spring-steel fan of 22 tines
        // splayed 60 cm wide, held in both hands with the head out front on the grass.
        MeshBuilder mb;
        const glm::vec3 wood{0.58f, 0.44f, 0.27f}, steel{0.18f, 0.2f, 0.17f};
        tube(mb, {0.12f, 1.02f, 0.15f}, {0.0f, 0.05f, 1.25f}, 0.014f, wood, Material::Plain);
        for (int t = 0; t < 22; ++t) {
            const float a = (float(t) / 21.0f - 0.5f) * 1.05f;
            const glm::vec3 from{0.0f, 0.06f, 1.24f};
            const glm::vec3 to = from + glm::vec3(std::sin(a) * 0.36f, -0.05f, std::cos(a) * 0.36f);
            tube(mb, from, to, 0.0035f, steel, Material::Metal);
        }
        tube(mb, {-0.2f, 0.035f, 1.5f}, {0.2f, 0.035f, 1.5f}, 0.004f, steel, Material::Metal); // the cross wire
        m_rake = upload(mb.data());
    }
    {
        // A kraft paper lawn bag (30 gal: ~40 x 30 cm, 90 cm tall), the top folded over.
        MeshBuilder mb;
        const glm::vec3 kraft{0.6f, 0.46f, 0.3f};
        mb.box({-0.2f, 0.0f, -0.15f}, {0.2f, 0.78f, 0.15f}, kraft, Material::Plain);
        mb.box({-0.21f, 0.74f, -0.16f}, {0.21f, 0.82f, 0.16f}, kraft * 0.9f, Material::Plain); // the rolled top
        mb.box({-0.17f, 0.82f, -0.05f}, {0.17f, 0.88f, 0.08f}, kraft * 0.85f, Material::Plain);
        mb.box({-0.201f, 0.25f, -0.06f}, {-0.2f, 0.5f, 0.06f}, glm::vec3(0.12f, 0.3f, 0.12f), Material::Plain); // printed panel
        m_leafBag = upload(mb.data());
    }
    {
        // A raked leaf pile: a low, lumpy mound of a few hundred leaves (radius 1 m, 45 cm high).
        MeshBuilder mb;
        Random r(77);
        static const glm::vec3 kCols[5] = {{0.62f, 0.42f, 0.06f}, {0.66f, 0.26f, 0.04f}, {0.48f, 0.08f, 0.04f}, {0.32f, 0.2f, 0.08f}, {0.42f, 0.3f, 0.1f}};
        for (int i = 0; i < 520; ++i) {
            const float a = r.range(0.0f, 2.0f * kPi), d = std::sqrt(r.range(0.0f, 1.0f));
            const float h = 0.45f * (1.0f - d * d) + r.range(-0.03f, 0.03f);
            const glm::vec3 p{std::cos(a) * d * 1.0f, std::max(0.01f, h), std::sin(a) * d * 0.85f};
            const glm::vec3 col = kCols[r.range(0, 4)] * r.range(0.75f, 1.1f);
            const float s = r.range(0.05f, 0.08f), yaw = r.range(0.0f, 2.0f * kPi);
            const glm::vec3 u{std::cos(yaw) * s, r.range(-0.03f, 0.03f), std::sin(yaw) * s}, v{-std::sin(yaw) * s * 0.7f, r.range(-0.02f, 0.02f), std::cos(yaw) * s * 0.7f};
            mb.quad(p - u, p - v, p + u, p + v, col, Material::Plain);
            mb.quad(p - u, p + v, p + u, p - v, col * 0.8f, Material::Plain);
        }
        m_leafPile = upload(mb.data());
    }
    {
        // A few leaves blown off the nozzle.
        MeshBuilder mb;
        const glm::vec3 cols[3] = {{0.7f, 0.45f, 0.06f}, {0.66f, 0.24f, 0.05f}, {0.36f, 0.22f, 0.09f}};
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 p{float(i - 1) * 0.25f, float(i % 2) * 0.15f, float((i * 7) % 3) * 0.2f};
            mb.quad(p + glm::vec3(-0.05f, 0.0f, 0.0f), p + glm::vec3(0.0f, 0.02f, 0.04f), p + glm::vec3(0.05f, 0.0f, 0.0f), p + glm::vec3(0.0f, -0.02f, -0.04f),
                    cols[i], Material::Plain);
            mb.quad(p + glm::vec3(-0.05f, 0.0f, 0.0f), p + glm::vec3(0.0f, -0.02f, -0.04f), p + glm::vec3(0.05f, 0.0f, 0.0f), p + glm::vec3(0.0f, 0.02f, 0.04f),
                    cols[i] * 0.8f, Material::Plain);
        }
        m_leafBits = upload(mb.data());
    }
}

namespace {

// A market umbrella: a pole from the origin up to `height`, a canopy of `ribs` panels taking
// turns between the colours, with a little scalloped valance.
MeshData buildUmbrella(float height, float radius, const std::vector<glm::vec3>& colours, int ribs, bool open)
{
    MeshBuilder mb;
    const glm::vec3 pole{0.75f, 0.75f, 0.77f};
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.022f, height + 0.08f, pole, Material::Metal, 8);
    if (!open) {
        // Furled: the panels wrapped round the top of the pole.
        mb.cylinder({0.0f, height - 1.15f, 0.0f}, 0.07f, 1.1f, colours.front(), Material::Plain, 8);
        return mb.data();
    }
    const float drop = radius * 0.32f;
    for (int i = 0; i < ribs; ++i) {
        const float a0 = 2.0f * kPi * float(i) / float(ribs), a1 = 2.0f * kPi * float(i + 1) / float(ribs);
        const glm::vec3 c = colours[size_t(i) % colours.size()];
        const glm::vec3 top{0.0f, height, 0.0f};
        const glm::vec3 e0{std::sin(a0) * radius, height - drop, std::cos(a0) * radius};
        const glm::vec3 e1{std::sin(a1) * radius, height - drop, std::cos(a1) * radius};
        // Both faces (seen from under it too).
        mb.triangle(top, e0, e1, c, Material::Plain);
        mb.triangle(top, e1, e0, c * 0.8f, Material::Plain);
        const glm::vec3 v0 = e0 - glm::vec3(0.0f, 0.12f, 0.0f), v1 = e1 - glm::vec3(0.0f, 0.12f, 0.0f);
        mb.triangle(e0, v0, v1, c, Material::Plain);
        mb.triangle(e0, v1, e1, c, Material::Plain);
        mb.triangle(e0, v1, v0, c * 0.8f, Material::Plain);
        mb.triangle(e0, e1, v1, c * 0.8f, Material::Plain);
        tube(mb, top - glm::vec3(0.0f, 0.03f, 0.0f), e0 - glm::vec3(0.0f, 0.02f, 0.0f), 0.008f, pole, Material::Metal); // rib
    }
    mb.cylinder({0.0f, height, 0.0f}, 0.03f, 0.1f, pole, Material::Metal, 8); // finial
    return mb.data();
}

// A small wheel standing on the ground at (x, z), its axle along X.
void wheel(MeshBuilder& mb, float x, float z, float r, float width, const glm::vec3& tyre, const glm::vec3& hub)
{
    const size_t first = mb.vertexCount();
    mb.cylinder({0.0f, -width * 0.5f, 0.0f}, r, width, tyre, Material::Plain, 14);
    mb.cylinder({0.0f, -width * 0.5f - 0.004f, 0.0f}, r * 0.45f, width + 0.008f, hub, Material::Metal, 10);
    mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(0, 0, 1))), {x, r, z});
}

} // namespace

// Street vendors' carts (city/StreetVendors.cpp). Origin on the ground under the middle of each,
// +Z the way it's pushed (the handle at -Z, where the vendor stands behind it).
void CityView::buildVendorMeshes()
{
    const glm::vec3 black{0.03f, 0.03f, 0.035f}, steel{0.72f, 0.73f, 0.75f}, chrome{0.85f, 0.86f, 0.88f}, white{0.92f, 0.92f, 0.9f};
    const glm::vec3 brass{0.78f, 0.6f, 0.22f};
    {
        // The paletero's cart: a white insulated freezer box on two bicycle wheels and a caster,
        // two round lids on top, pictures of the paletas down the sides (mango, strawberry, lime,
        // coconut, tamarind), the push bar at the back with its row of brass bells.
        MeshBuilder mb;
        const float hw = 0.32f, z0 = -0.48f, z1 = 0.48f, y0 = 0.36f, y1 = 0.98f;
        mb.box({-hw, y0, z0}, {hw, y1, z1}, white, Material::Paint);
        mb.box({-hw - 0.01f, y0, z0}, {hw + 0.01f, y0 + 0.06f, z1}, {0.12f, 0.32f, 0.62f}, Material::Paint); // blue skirt
        mb.box({-hw - 0.01f, y1 - 0.05f, z0}, {hw + 0.01f, y1, z1}, {0.12f, 0.32f, 0.62f}, Material::Paint);  // blue rim
        for (float z : {-0.22f, 0.22f}) {
            mb.cylinder({0.0f, y1, z}, 0.15f, 0.03f, {0.85f, 0.86f, 0.86f}, Material::Metal, 16);         // lids
            mb.box({-0.03f, y1 + 0.03f, z - 0.02f}, {0.03f, y1 + 0.06f, z + 0.02f}, black, Material::Plain); // knobs
        }
        const glm::vec3 flavours[5] = {{0.98f, 0.62f, 0.08f}, {0.86f, 0.12f, 0.2f}, {0.45f, 0.78f, 0.18f}, {0.93f, 0.9f, 0.82f}, {0.5f, 0.28f, 0.12f}};
        for (float sx : {-1.0f, 1.0f})
            for (int i = 0; i < 5; ++i) {
                const float z = z0 + 0.1f + float(i) * 0.18f;
                const float x = sx * (hw + 0.004f);
                mb.box({x - 0.003f, 0.55f, z}, {x + 0.003f, 0.8f, z + 0.12f}, flavours[i], Material::Plain);   // a paleta's picture
                mb.box({x - 0.004f, 0.5f, z + 0.05f}, {x + 0.004f, 0.56f, z + 0.07f}, {0.85f, 0.75f, 0.55f}, Material::Plain); // its stick
            }
        for (float sx : {-1.0f, 1.0f})
            wheel(mb, sx * (hw + 0.06f), 0.22f, 0.25f, 0.045f, black, steel);
        tube(mb, {-hw - 0.06f, 0.25f, 0.22f}, {hw + 0.06f, 0.25f, 0.22f}, 0.012f, steel, Material::Metal); // axle
        mb.box({-0.03f, 0.0f, -0.42f}, {0.03f, y0, -0.36f}, steel, Material::Metal);                      // caster leg
        wheel(mb, 0.0f, -0.39f, 0.07f, 0.035f, black, steel);
        // The push bar and its bells.
        for (float sx : {-1.0f, 1.0f})
            tube(mb, {sx * (hw - 0.04f), y1 - 0.1f, z0}, {sx * (hw - 0.04f), 1.02f, z0 - 0.3f}, 0.014f, chrome, Material::Metal);
        tube(mb, {-hw, 1.02f, z0 - 0.3f}, {hw, 1.02f, z0 - 0.3f}, 0.016f, chrome, Material::Metal);
        for (int i = 0; i < 5; ++i) {
            const float x = -0.2f + float(i) * 0.1f;
            mb.cylinder({x, 0.95f, z0 - 0.3f}, 0.025f, 0.06f, brass, Material::Metal, 10); // bell
            mb.cylinder({x, 1.0f, z0 - 0.3f}, 0.008f, 0.02f, brass, Material::Metal, 6);
        }
        m_paletaCart = upload(mb.data());
    }
    {
        // The elote cart: stainless, a tall steaming pot of corn at the front, a tray of esquites
        // cups, squeeze bottles (mayo, chile, lime), a shaker of cotija; two wheels at the front,
        // legs at the back, a handle.
        MeshBuilder mb;
        const float hw = 0.36f, z0 = -0.55f, z1 = 0.55f, top = 0.86f;
        mb.box({-hw, 0.3f, z0}, {hw, top, z1}, steel, Material::Metal);
        mb.box({-hw - 0.005f, 0.3f, z0}, {hw + 0.005f, 0.42f, z1}, {0.75f, 0.12f, 0.1f}, Material::Paint); // red band
        mb.cylinder({0.0f, top, 0.28f}, 0.2f, 0.36f, steel * 0.9f, Material::Metal, 18);                     // the pot
        mb.cylinder({0.0f, top + 0.36f, 0.28f}, 0.21f, 0.02f, steel, Material::Metal, 18);                   // its lid, ajar
        for (int i = 0; i < 6; ++i) {                                                                         // cobs poking out
            const float a = float(i) * 1.05f;
            tube(mb, {std::sin(a) * 0.09f, top + 0.3f, 0.28f + std::cos(a) * 0.09f}, {std::sin(a) * 0.12f, top + 0.46f, 0.28f + std::cos(a) * 0.12f}, 0.022f,
                 {0.93f, 0.8f, 0.3f}, Material::Plain);
        }
        for (int i = 0; i < 6; ++i)                                                                              // foam cups, stacked
            mb.cylinder({-0.2f + float(i % 2) * 0.1f, top, -0.3f + float(i / 2) * 0.1f}, 0.04f, 0.09f + float(i % 3) * 0.02f, white, Material::Plain, 10);
        const glm::vec3 bottles[3] = {{0.95f, 0.94f, 0.86f}, {0.72f, 0.1f, 0.06f}, {0.35f, 0.62f, 0.15f}};
        for (int i = 0; i < 3; ++i) {
            mb.cylinder({0.12f, top, -0.34f + float(i) * 0.1f}, 0.03f, 0.17f, bottles[i], Material::Plain, 8);
            mb.cylinder({0.12f, top + 0.17f, -0.34f + float(i) * 0.1f}, 0.008f, 0.04f, bottles[i] * 0.6f, Material::Plain, 6);
        }
        mb.cylinder({0.24f, top, -0.1f}, 0.035f, 0.1f, white, Material::Plain, 8); // cotija
        for (float sx : {-1.0f, 1.0f}) {
            wheel(mb, sx * (hw + 0.05f), 0.32f, 0.3f, 0.05f, black, steel);
            mb.box({sx * (hw - 0.06f) - 0.025f, 0.0f, z0 + 0.02f}, {sx * (hw - 0.06f) + 0.025f, 0.3f, z0 + 0.07f}, steel, Material::Metal); // legs
            tube(mb, {sx * (hw - 0.05f), top - 0.05f, z0}, {sx * (hw - 0.05f), 1.0f, z0 - 0.28f}, 0.014f, chrome, Material::Metal);
        }
        tube(mb, {-hw + 0.05f, 1.0f, z0 - 0.28f}, {hw - 0.05f, 1.0f, z0 - 0.28f}, 0.016f, black, Material::Plain);
        mb.cylinder({hw - 0.05f, 0.0f, 0.0f}, 0.016f, top, chrome, Material::Metal, 6); // the umbrella's holder (the umbrella's drawn on it)
        m_eloteCart = upload(mb.data());
    }
    {
        // The hot dog cart: a stainless steamer box with hinged wells (buns, dogs), condiment
        // pumps (mustard, relish, onion, sport peppers, tomato and pickle in a tray), a pair of
        // wheels and a handle at the back, a red skirt.
        MeshBuilder mb;
        const float hw = 0.4f, z0 = -0.72f, z1 = 0.72f, top = 0.9f;
        mb.box({-hw, 0.28f, z0}, {hw, top, z1}, chrome, Material::Metal);
        mb.box({-hw - 0.005f, 0.28f, z0}, {hw + 0.005f, 0.5f, z1}, {0.7f, 0.08f, 0.07f}, Material::Paint);
        for (float z : {-0.3f, 0.12f}) {                                                                 // the wells' lids
            mb.box({-0.3f, top, z}, {0.3f, top + 0.03f, z + 0.38f}, steel, Material::Metal);
            mb.box({-0.06f, top + 0.03f, z + 0.16f}, {0.06f, top + 0.05f, z + 0.22f}, black, Material::Plain);
        }
        const glm::vec3 pump[4] = {{0.92f, 0.78f, 0.08f}, {0.12f, 0.62f, 0.14f}, {0.95f, 0.95f, 0.92f}, {0.2f, 0.45f, 0.12f}};
        for (int i = 0; i < 4; ++i) {
            mb.cylinder({0.3f, top, -0.62f + float(i) * 0.1f}, 0.04f, 0.18f, pump[i], Material::Plain, 10);
            mb.box({0.29f, top + 0.18f, -0.63f + float(i) * 0.1f}, {0.31f, top + 0.24f, -0.61f + float(i) * 0.1f}, black, Material::Plain);
        }
        mb.box({-0.3f, top, 0.55f}, {0.1f, top + 0.05f, 0.68f}, {0.85f, 0.15f, 0.1f}, Material::Plain);  // tomato wedges
        mb.box({0.12f, top, 0.55f}, {0.3f, top + 0.05f, 0.68f}, {0.32f, 0.5f, 0.15f}, Material::Plain);  // pickle spears
        for (float sx : {-1.0f, 1.0f}) {
            wheel(mb, sx * (hw + 0.05f), -0.45f, 0.26f, 0.06f, black, steel);
            mb.box({sx * (hw - 0.06f) - 0.025f, 0.0f, z1 - 0.1f}, {sx * (hw - 0.06f) + 0.025f, 0.28f, z1 - 0.05f}, steel, Material::Metal);
            tube(mb, {sx * (hw - 0.05f), top - 0.05f, z0}, {sx * (hw - 0.05f), 1.0f, z0 - 0.25f}, 0.015f, chrome, Material::Metal);
        }
        tube(mb, {-hw + 0.05f, 1.0f, z0 - 0.25f}, {hw - 0.05f, 1.0f, z0 - 0.25f}, 0.016f, black, Material::Plain);
        mb.box({-0.18f, 0.0f, 0.1f}, {0.18f, 0.28f, 0.36f}, {0.1f, 0.25f, 0.55f}, Material::Plain); // the water jug under it
        m_hotDogCart = upload(mb.data());
    }
    {
        // The tamale man's red cooler with its white lid and handle (origin under its middle).
        MeshBuilder mb;
        const glm::vec3 red{0.68f, 0.06f, 0.05f};
        mb.box({-0.3f, 0.0f, -0.19f}, {0.3f, 0.32f, 0.19f}, red, Material::Paint);
        mb.box({-0.31f, 0.32f, -0.2f}, {0.31f, 0.38f, 0.2f}, white, Material::Paint);
        tube(mb, {-0.24f, 0.38f, 0.0f}, {-0.24f, 0.44f, 0.0f}, 0.012f, black, Material::Plain);
        tube(mb, {0.24f, 0.38f, 0.0f}, {0.24f, 0.44f, 0.0f}, 0.012f, black, Material::Plain);
        tube(mb, {-0.24f, 0.44f, 0.0f}, {0.24f, 0.44f, 0.0f}, 0.016f, black, Material::Plain);
        m_cooler = upload(mb.data());
    }
    {
        // The StreetWiser seller's canvas shoulder bag of papers, set down by their feet.
        MeshBuilder mb;
        mb.box({-0.2f, 0.0f, -0.08f}, {0.2f, 0.34f, 0.08f}, {0.32f, 0.3f, 0.24f}, Material::Plain);
        for (int i = 0; i < 4; ++i)
            mb.box({-0.15f + float(i) * 0.01f, 0.3f, -0.05f + float(i) * 0.02f}, {0.13f + float(i) * 0.01f, 0.44f - float(i) * 0.01f, -0.045f + float(i) * 0.02f},
                   i % 2 ? glm::vec3(0.85f, 0.2f, 0.15f) : glm::vec3(0.92f, 0.9f, 0.85f), Material::Plain); // the issues
        m_paperBag = upload(mb.data());
    }
    m_umbrellaElote = upload(buildUmbrella(2.2f, 1.05f, {{0.85f, 0.12f, 0.1f}, {0.95f, 0.78f, 0.1f}, {0.15f, 0.55f, 0.2f}, {0.92f, 0.9f, 0.85f}}, 8, true));
    m_umbrellaDog = upload(buildUmbrella(2.3f, 1.2f, {{0.85f, 0.12f, 0.1f}, {0.95f, 0.8f, 0.12f}}, 10, true));
    m_umbrellaShut = upload(buildUmbrella(2.2f, 1.0f, {{0.85f, 0.12f, 0.1f}}, 8, false));
}

void CityView::drawVendors(const Simulation& sim, float /*blend*/, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const PedestrianSystem& people = sim.pedestrians();
    const glm::vec2 eye{viewPos.x, viewPos.z};
    for (const auto& c : sim.city().crews()) {
        if (c->kind != CrewKind::Vendor || c->vendor == VendorKind::IceCream || glm::length(c->cartAt - eye) > 160.0f)
            continue;
        const Pedestrian* p = c->people.empty() ? nullptr : people.find(c->people.front());
        const float ground = people.groundHeight(w, c->cartAt);
        const glm::mat3 r = yawMat(c->cartYaw);
        const glm::vec3 at{c->cartAt.x, ground, c->cartAt.y};
        const bool setUp = c->phase == Crew::Phase::Working && c->closeAt <= 0.0f;
        switch (c->vendor) {
        case VendorKind::Paletero: {
            // A jiggle over the sidewalk's cracks while it's pushed.
            const bool rolling = p && glm::length(p->velocity) > 0.3f && !c->selling;
            const float bump = rolling ? 0.006f * std::sin(time * 23.0f + float(c->id)) : 0.0f;
            out.push_back({m_paletaCart.get(), r, at + glm::vec3(0.0f, bump, 0.0f)});
            break;
        }
        case VendorKind::Elotero: {
            out.push_back({m_eloteCart.get(), r, at});
            const glm::vec3 holder = at + r * glm::vec3(0.31f, 0.0f, 0.0f);
            out.push_back({setUp ? m_umbrellaElote.get() : m_umbrellaShut.get(), r, holder});
            // Steam off the pot.
            if (setUp)
                for (int i = 0; i < 3; ++i) {
                    const float life = 2.2f, age = std::fmod(time + float(i) * life / 3.0f + float(c->id), life) / life;
                    const glm::vec3 pot = at + r * glm::vec3(0.0f, 1.25f, 0.28f);
                    out.push_back({m_dust.get(), glm::mat3(0.15f + age * 0.45f), pot + glm::vec3(0.06f * age, age * 0.7f, 0.0f),
                                   glm::vec4(0.16f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
                }
            break;
        }
        case VendorKind::HotDog: {
            out.push_back({m_hotDogCart.get(), r, at});
            out.push_back({setUp ? m_umbrellaDog.get() : m_umbrellaShut.get(), r, at + r * glm::vec3(-0.32f, 0.0f, 0.0f)});
            if (setUp && c->serving > 0.0f)
                for (int i = 0; i < 2; ++i) {
                    const float life = 1.6f, age = std::fmod(time + float(i) * 0.8f, life) / life;
                    out.push_back({m_dust.get(), glm::mat3(0.12f + age * 0.35f), at + r * glm::vec3(0.0f, 0.95f + age * 0.5f, 0.0f),
                                   glm::vec4(0.14f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
                }
            break;
        }
        case VendorKind::TamaleMan: {
            if (c->selling || !p) {
                out.push_back({m_cooler.get(), r, at});
            } else {
                // Carried in front of him by its handle... in both hands, at the hips.
                const glm::vec3 hands = p->position + glm::vec3(std::sin(p->yaw) * 0.38f, 0.62f, std::cos(p->yaw) * 0.38f);
                out.push_back({m_cooler.get(), yawMat(p->yaw), hands});
            }
            break;
        }
        case VendorKind::StreetWiser:
            if (setUp && p) {
                const glm::vec2 side{std::cos(c->cartYaw), -std::sin(c->cartYaw)};
                const glm::vec2 bag = glm::vec2(p->position.x, p->position.z) + side * 0.45f;
                out.push_back({m_paperBag.get(), r, glm::vec3(bag.x, people.groundHeight(w, bag), bag.y)});
            }
            break;
        default: break;
        }
    }
}

// The building sites' machines (city/ConstructionCrews.cpp).
void CityView::buildSiteMeshes()
{
    const glm::vec3 catYellow{0.92f, 0.66f, 0.06f}, steel{0.20f, 0.20f, 0.21f}, black{0.035f, 0.035f, 0.04f};
    const glm::vec3 glass{0.10f, 0.13f, 0.15f}, white{0.94f, 0.94f, 0.93f};
    // Something round along +Z (a ram's barrel or rod, a pin): a cylinder built upright, laid down.
    auto tubeZ = [](redline::MeshBuilder& mb, glm::vec3 from, float radius, float length, glm::vec3 colour, Material m, int seg = 12) {
        const size_t first = mb.vertexCount();
        mb.cylinder({0.0f, 0.0f, 0.0f}, radius, length, colour, m, seg);
        mb.transformFrom(first, glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)), from);
    };
    // ... and across the arm (+X): a pin through a joint.
    auto pinX = [](redline::MeshBuilder& mb, glm::vec3 at, float radius, float width, glm::vec3 colour) {
        const size_t first = mb.vertexCount();
        mb.cylinder({0.0f, 0.0f, 0.0f}, radius, width, colour, Material::Metal, 10);
        mb.transformFrom(first, glm::mat3(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1)), at + glm::vec3(width * 0.5f, 0, 0));
    };
    const glm::vec3 rubberBlack{0.025f, 0.025f, 0.028f}, chrome{0.80f, 0.81f, 0.83f}, grime{0.30f, 0.27f, 0.22f};
    {
        // A Cattypillar 320 excavator's undercarriage: two track frames 4.45 m long on a 2.38 m
        // gauge, sprocket at the back and idler at the front, carrier and track rollers, the car
        // body and slewing ring between them. The shoes themselves run round separately (m_exShoes*).
        MeshBuilder mb;
        for (float sx : {-1.19f, 1.19f}) {
            mb.box({sx - 0.28f, 0.22f, -1.85f}, {sx + 0.28f, 0.72f, 1.85f}, catYellow, Material::Paint); // track frame
            mb.box({sx - 0.3f, 0.6f, -1.6f}, {sx + 0.3f, 0.66f, 1.6f}, grime, Material::Plain);          // mud caked on top of the frame
            for (float z : {-1.95f, 1.95f})
                for (float off : {-0.18f, 0.18f}) {
                    const size_t first = mb.vertexCount(); // sprocket / idler, two discs
                    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.42f, 0.12f, black, Material::Plain, 16);
                    mb.transformFrom(first, glm::mat3(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1)), {sx + off + 0.06f, 0.45f, z});
                }
            for (int r = 0; r < 7; ++r) // track rollers along the bottom
                pinX(mb, {sx, 0.2f, -1.45f + float(r) * 0.48f}, 0.11f, 0.5f, steel);
            for (float z : {-0.8f, 0.8f}) // carrier rollers on top
                pinX(mb, {sx, 0.79f, z}, 0.07f, 0.3f, steel);
            // The guards over the shoes at each end, and the step the operator puts his foot on.
            mb.box({sx - 0.42f, 0.76f, 1.7f}, {sx + 0.42f, 0.8f, 2.05f}, catYellow, Material::Paint);
        }
        mb.box({-0.9f, 0.5f, -0.9f}, {0.9f, 0.95f, 0.9f}, black, Material::Plain); // car body between the frames
        mb.cylinder({0.0f, 0.95f, 0.0f}, 0.95f, 0.1f, steel, Material::Metal, 20);    // the slewing ring
        m_exTracks = upload(mb.data());
        // The shoes, one track's worth along the top run and the bottom run (each drawn shifted by
        // how far that track has turned, so they run round as it drives).
        for (int run = 0; run < 2; ++run) {
            MeshBuilder sh;
            const float y0 = run == 0 ? 0.79f : 0.0f;
            for (int i = 0; i < 16; ++i) {
                const float z = -2.0f + float(i) * 0.25f;
                sh.box({-0.4f, y0, z}, {0.4f, y0 + 0.07f, z + 0.22f}, black, Material::Plain);
                sh.box({-0.4f, run == 0 ? y0 + 0.07f : y0 - 0.02f, z + 0.08f}, {0.4f, run == 0 ? y0 + 0.11f : y0, z + 0.13f}, steel,
                       Material::Metal); // the grouser bar
            }
            (run == 0 ? m_exShoesTop : m_exShoesBottom) = upload(sh.data());
        }
    }
    {
        // The house (origin on the ground under the slewing ring, +Z the way the arm reaches, +X
        // its left): the cab front left with its operator's seat, consoles and joysticks inside,
        // the engine hood and counterweight at the back, the boom foot front middle, hand rails
        // along the deck, the grab rail by the cab door, a mirror and work lights.
        MeshBuilder mb;
        const glm::vec3 cabGrey{0.16f, 0.16f, 0.17f}, seatBlack{0.06f, 0.06f, 0.065f};
        mb.box({-1.25f, 1.05f, -1.9f}, {1.25f, 1.95f, 1.25f}, catYellow, Material::Paint);             // deck and engine
        mb.box({-1.25f, 1.05f, -2.65f}, {1.25f, 2.25f, -1.9f}, {0.82f, 0.58f, 0.05f}, Material::Paint); // counterweight
        mb.box({-1.25f, 1.9f, -2.66f}, {1.25f, 1.96f, -2.64f}, black, Material::Plain);                  // the stripe on the counterweight
        for (int k = 0; k < 6; ++k)                                                                       // hood louvres
            mb.box({-1.15f + float(k) * 0.16f, 2.3f, -1.5f}, {-1.07f + float(k) * 0.16f, 2.32f, -0.55f}, black, Material::Plain);
        mb.box({-1.15f, 1.95f, -1.6f}, {-0.2f, 2.3f, -0.4f}, catYellow, Material::Paint);               // engine hood (right side)
        mb.cylinder({-0.85f, 2.3f, -1.2f}, 0.07f, 0.5f, black, Material::Plain, 8);                     // exhaust stack
        mb.box({-0.35f, 1.6f, 0.6f}, {0.35f, 2.15f, 1.35f}, catYellow, Material::Paint);                // boom foot
        // The cab: a frame of pillars round big glass, roof, the door's opening on the left side.
        const float x0 = 0.2f, x1 = 1.15f, z0 = 0.05f, z1 = 1.2f, y0 = 1.95f, y1 = 3.0f;
        mb.box({x0, y0, z0}, {x1, y0 + 0.08f, z1}, cabGrey, Material::Plain);              // floor
        mb.box({x0 - 0.02f, y1 - 0.08f, z0 - 0.02f}, {x1 + 0.02f, y1, z1 + 0.04f}, catYellow, Material::Paint); // roof
        for (float x : {x0, x1 - 0.06f})
            for (float z : {z0, z1 - 0.06f})
                mb.box({x, y0, z}, {x + 0.06f, y1, z + 0.06f}, cabGrey, Material::Paint);  // pillars
        mb.box({x0 + 0.06f, 2.15f, z1 - 0.02f}, {x1 - 0.06f, 2.9f, z1}, glass, Material::CarGlass);      // windscreen
        mb.box({x0 + 0.06f, y0 + 0.08f, z1 - 0.02f}, {x1 - 0.06f, 2.15f, z1}, glass, Material::CarGlass); // the lower front pane
        mb.box({x0, 2.15f, z0 + 0.06f}, {x0 + 0.02f, 2.9f, z1 - 0.06f}, glass, Material::CarGlass);       // right side glass
        mb.box({x0 + 0.06f, 2.15f, z0}, {x1 - 0.06f, 2.9f, z0 + 0.02f}, glass, Material::CarGlass);       // rear window
        mb.box({x0, y0, z0 + 0.06f}, {x0 + 0.03f, 2.15f, z1 - 0.06f}, catYellow, Material::Paint);        // right side panel under the glass
        // Inside: the seat (cushion, back, headrest), a console and joystick each side, the pedals, the monitor.
        mb.box({0.45f, 2.18f, 0.22f}, {0.92f, 2.32f, 0.68f}, seatBlack, Material::Plain);   // cushion
        mb.box({0.47f, 2.32f, 0.12f}, {0.9f, 2.95f, 0.26f}, seatBlack, Material::Plain);    // back
        mb.box({0.56f, 2.25f, 0.3f}, {0.81f, 2.3f, 0.6f}, {0.09f, 0.09f, 0.1f}, Material::Plain);
        for (float cx : {0.3f, 1.0f}) {
            mb.box({cx - 0.08f, 2.05f, 0.25f}, {cx + 0.08f, 2.42f, 0.8f}, cabGrey, Material::Plain); // console + armrest
            mb.cylinder({cx, 2.42f, 0.66f}, 0.018f, 0.1f, black, Material::Plain, 6);                // joystick stalk
            mb.ellipsoid({cx, 2.55f, 0.66f}, {0.03f, 0.05f, 0.035f}, black, Material::Plain, 8, 6);  // its grip
        }
        for (float px : {0.55f, 0.82f}) // travel pedals and levers
            mb.box({px - 0.05f, y0 + 0.08f, 0.95f}, {px + 0.05f, y0 + 0.3f, 1.05f}, black, Material::Plain);
        mb.box({0.95f, 2.4f, 0.95f}, {1.1f, 2.58f, 1.0f}, {0.02f, 0.03f, 0.04f}, Material::CarGlass); // the monitor
        // Outside: the grab rail up the cab's front pillar by the door, the deck rails, a mirror on its stalk.
        mb.box({1.2f, 2.0f, 1.12f}, {1.24f, 2.85f, 1.16f}, {0.9f, 0.9f, 0.88f}, Material::Paint);
        for (float y : {2.02f, 2.83f})
            mb.box({1.15f, y, 1.12f}, {1.24f, y + 0.03f, 1.16f}, {0.9f, 0.9f, 0.88f}, Material::Paint);
        for (float z : {-1.8f, -1.0f, -0.25f}) // the right deck's hand rail posts
            mb.box({-1.22f, 1.95f, z}, {-1.18f, 2.75f, z + 0.04f}, {0.9f, 0.9f, 0.88f}, Material::Paint);
        mb.box({-1.22f, 2.72f, -1.8f}, {-1.18f, 2.76f, -0.21f}, {0.9f, 0.9f, 0.88f}, Material::Paint);
        mb.box({1.19f, 2.6f, 1.15f}, {1.21f, 2.62f, 1.55f}, black, Material::Plain);                    // mirror stalk
        mb.box({1.15f, 2.45f, 1.5f}, {1.3f, 2.75f, 1.53f}, {0.3f, 0.35f, 0.4f}, Material::CarGlass);     // mirror
        for (float x : {0.35f, 1.0f})                                                                   // work lights on the cab roof
            mb.box({x - 0.07f, 3.0f, 1.05f}, {x + 0.07f, 3.1f, 1.2f}, {1.0f, 0.95f, 0.85f}, Material::Lamp);
        m_exHouse = upload(mb.data());
    }
    {
        // The cab door, hinged at its back edge (origin at the bottom of the hinge, +Z along the
        // door to its front edge): a framed glass panel with a handle; it swings out on the hinge.
        MeshBuilder mb;
        const glm::vec3 cabGrey{0.16f, 0.16f, 0.17f};
        mb.box({0.0f, 0.0f, 0.0f}, {0.04f, 0.2f, 0.96f}, catYellow, Material::Paint);       // bottom rail
        mb.box({0.0f, 0.97f, 0.0f}, {0.04f, 1.05f, 0.96f}, cabGrey, Material::Paint);       // top rail
        mb.box({0.0f, 0.0f, 0.0f}, {0.04f, 1.05f, 0.05f}, cabGrey, Material::Paint);        // hinge stile
        mb.box({0.0f, 0.0f, 0.91f}, {0.04f, 1.05f, 0.96f}, cabGrey, Material::Paint);       // front stile
        mb.box({0.01f, 0.2f, 0.05f}, {0.03f, 0.97f, 0.91f}, glass, Material::CarGlass);     // glass
        mb.box({0.04f, 0.42f, 0.78f}, {0.07f, 0.46f, 0.9f}, chrome, Material::Metal);       // handle
        m_exDoor = upload(mb.data());
    }
    {
        // The boom and stick: unit length along +Z (scaled), box sections with a cap plate on top,
        // the pins at their ends drawn as part of the joints (m_exPin).
        MeshBuilder boom;
        boom.box({-0.28f, -0.32f, 0.0f}, {0.28f, 0.32f, 1.0f}, catYellow, Material::Paint);
        boom.box({-0.3f, 0.32f, 0.05f}, {0.3f, 0.35f, 0.95f}, {0.82f, 0.58f, 0.05f}, Material::Paint);
        m_exBoom = upload(boom.data());
        MeshBuilder stick;
        stick.box({-0.2f, -0.24f, 0.0f}, {0.2f, 0.24f, 1.0f}, catYellow, Material::Paint);
        stick.box({-0.22f, 0.24f, 0.0f}, {0.22f, 0.27f, 0.9f}, {0.82f, 0.58f, 0.05f}, Material::Paint);
        m_exStick = upload(stick.data());
        // A ram: the barrel (unit length, drawn the barrel's fixed length) and the chrome rod that
        // slides out of it (unit length, drawn as far as it's out), both along +Z.
        MeshBuilder barrel;
        tubeZ(barrel, {0, 0, 0}, 0.1f, 1.0f, catYellow, Material::Paint);
        tubeZ(barrel, {0, 0, 0.94f}, 0.115f, 0.06f, black, Material::Plain); // the gland at the rod end
        m_exRamBarrel = upload(barrel.data());
        MeshBuilder rod;
        tubeZ(rod, {0, 0, 0}, 0.052f, 1.0f, chrome, Material::Metal);
        m_exRamRod = upload(rod.data());
        MeshBuilder pin;
        pinX(pin, {0, 0, 0}, 0.07f, 1.0f, steel);
        m_exPin = upload(pin.data());
        // The bucket: from its pivot (z 0) to the teeth (z 1), a 1.2 m wide scoop: back plate, sides, teeth.
        MeshBuilder bucket;
        bucket.box({-0.6f, -0.05f, 0.0f}, {0.6f, 0.05f, 1.0f}, steel, Material::Metal);       // the curved back (flat here)
        for (float sx : {-0.6f, 0.55f})
            bucket.box({sx, -0.05f, 0.05f}, {sx + 0.05f, 0.55f, 0.95f}, steel, Material::Metal); // side plates
        bucket.box({-0.6f, 0.0f, 0.0f}, {0.6f, 0.55f, 0.1f}, steel, Material::Metal);         // top, by the pivot
        bucket.box({-0.62f, -0.07f, 0.9f}, {0.62f, 0.07f, 0.98f}, {0.42f, 0.42f, 0.44f}, Material::Metal); // the cutting edge
        for (int t = 0; t < 5; ++t) {
            const float x = -0.5f + float(t) * 0.25f;
            bucket.box({x - 0.05f, -0.04f, 0.98f}, {x + 0.05f, 0.04f, 1.1f}, {0.55f, 0.55f, 0.57f}, Material::Metal);
        }
        m_exBucket = upload(bucket.data());
        // Earth or broken-up building in a bucket (and the spoil heap), unit size.
        MeshBuilder dirt;
        const glm::vec3 soil{0.33f, 0.26f, 0.19f}, rubble{0.48f, 0.45f, 0.42f};
        dirt.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.35f, 0.5f}, soil, Material::Plain, 9, 5);
        dirt.box({-0.2f, 0.1f, -0.15f}, {0.05f, 0.32f, 0.12f}, rubble, Material::Plain);
        dirt.box({0.08f, 0.05f, 0.0f}, {0.3f, 0.25f, 0.25f}, {0.55f, 0.3f, 0.22f}, Material::Plain); // a lump of brick
        m_dirt = upload(dirt.data());
    }
    {
        // A dump body: origin at its hinge (rear, bottom), reaching forward along +Z 5.0 m; 2.3 m wide,
        // steel sides, a headboard with a cab shield over the cab, the tailgate at the back.
        MeshBuilder mb;
        const glm::vec3 body{0.62f, 0.62f, 0.64f}, dark{0.38f, 0.38f, 0.40f};
        const float L = 5.0f, hw = 1.15f, h = 1.25f;
        mb.box({-hw, 0.0f, 0.0f}, {hw, 0.1f, L}, dark, Material::Metal);                 // floor
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx > 0 ? hw - 0.06f : -hw, 0.1f, 0.0f}, {sx > 0 ? hw : -hw + 0.06f, h, L}, body, Material::Metal);
        mb.box({-hw, 0.1f, L - 0.08f}, {hw, h + 0.3f, L}, body, Material::Metal);         // headboard
        mb.box({-hw, h + 0.25f, L - 0.08f}, {hw, h + 0.3f, L + 0.9f}, body, Material::Metal); // cab shield
        mb.box({-hw, 0.1f, -0.04f}, {hw, h, 0.04f}, dark, Material::Metal);               // tailgate
        for (int r = 0; r < 4; ++r) // side ribs
            for (float sx : {-1.0f, 1.0f})
                mb.box({sx * hw - 0.03f, 0.1f, 0.6f + float(r) * 1.2f}, {sx * hw + 0.03f, h, 0.7f + float(r) * 1.2f}, dark, Material::Metal);
        m_dumpBody = upload(mb.data());
        // Its load: rubble heaped in the body (unit height, scaled).
        MeshBuilder load;
        load.box({-hw + 0.08f, 0.0f, 0.15f}, {hw - 0.08f, 0.7f, L - 0.2f}, {0.42f, 0.38f, 0.34f}, Material::Plain);
        load.ellipsoid({0.0f, 0.7f, L * 0.5f}, {hw - 0.15f, 0.3f, L * 0.42f}, {0.45f, 0.40f, 0.36f}, Material::Plain, 10, 5);
        load.box({-0.4f, 0.75f, 1.2f}, {0.2f, 1.0f, 1.9f}, {0.55f, 0.30f, 0.22f}, Material::Plain); // broken brick
        load.box({0.3f, 0.7f, 3.0f}, {0.9f, 0.95f, 3.4f}, {0.30f, 0.22f, 0.15f}, Material::Plain);  // a splintered joist
        m_dumpLoad = upload(load.data());
    }
    {
        // A ready-mix drum (along +Y from its front, low end at 0 to its rear opening at 4.6 m; widest
        // in the middle), with white fins painted red down its length so you see it turn.
        MeshBuilder mb;
        const float radii[] = {0.70f, 0.95f, 1.10f, 1.15f, 1.10f, 0.95f, 0.72f, 0.48f};
        const int n = int(sizeof(radii) / sizeof(radii[0]));
        for (int i = 0; i < n; ++i)
            mb.cylinder({0.0f, float(i) * 4.6f / float(n), 0.0f}, radii[i], 4.6f / float(n), white, Material::Paint, 20);
        for (int k = 0; k < 4; ++k) {
            const float a = float(k) * kPi * 0.5f;
            for (int i = 1; i < n - 1; ++i) {
                const float r = radii[i] + 0.01f;
                const glm::vec3 c(std::cos(a + float(i) * 0.35f) * r, (float(i) + 0.5f) * 4.6f / float(n), std::sin(a + float(i) * 0.35f) * r);
                mb.box(c - glm::vec3(0.12f, 0.3f, 0.12f), c + glm::vec3(0.12f, 0.3f, 0.12f), {0.72f, 0.06f, 0.05f}, Material::Paint);
            }
        }
        m_drum = upload(mb.data());
        // The discharge chute: a steel trough from its pivot (z 0) out 2.6 m along +Z.
        MeshBuilder chute;
        chute.box({-0.25f, 0.0f, 0.0f}, {0.25f, 0.05f, 2.6f}, steel, Material::Metal);
        for (float sx : {-0.25f, 0.2f})
            chute.box({sx, 0.05f, 0.0f}, {sx + 0.05f, 0.25f, 2.6f}, steel, Material::Metal);
        m_chute = upload(chute.data());
    }
    {
        // The boom truck's crane: the turret (operator's seat and controls on it), a yellow
        // telescopic boom (unit length along +Z), the hook block, the wire rope (unit along +Y),
        // and a lift: a bundle of roof trusses strapped together.
        MeshBuilder t;
        t.cylinder({0.0f, 0.0f, 0.0f}, 0.6f, 0.25f, kBuildYellowView, Material::Paint, 14);
        t.box({-0.45f, 0.25f, -0.45f}, {0.45f, 0.9f, 0.45f}, kBuildYellowView, Material::Paint);
        t.box({0.5f, 0.25f, -0.3f}, {0.95f, 0.75f, 0.3f}, black, Material::Plain); // the seat and controls
        m_craneTurret = upload(t.data());
        MeshBuilder b;
        b.box({-0.24f, -0.3f, 0.0f}, {0.24f, 0.3f, 1.0f}, kBuildYellowView, Material::Paint);
        b.box({-0.25f, -0.31f, 0.96f}, {0.25f, 0.31f, 1.0f}, black, Material::Plain); // the sheave head
        m_craneBoom = upload(b.data());
        MeshBuilder h;
        h.box({-0.16f, -0.35f, -0.12f}, {0.16f, 0.0f, 0.12f}, kBuildYellowView, Material::Paint);
        h.box({-0.03f, -0.6f, -0.03f}, {0.03f, -0.35f, 0.03f}, steel, Material::Metal);
        m_hook = upload(h.data());
        MeshBuilder rope;
        rope.box({-0.012f, 0.0f, -0.012f}, {0.012f, 1.0f, 0.012f}, black, Material::Plain);
        m_rope = upload(rope.data());
        MeshBuilder lift;
        const glm::vec3 pine{0.72f, 0.58f, 0.38f};
        for (int i = 0; i < 6; ++i) { // trusses on edge, side by side
            const float x = -0.5f + float(i) * 0.2f;
            lift.box({x, -1.4f, -3.0f}, {x + 0.05f, -1.25f, 3.0f}, pine, Material::Plain); // bottom chord
            lift.box({x, -1.25f, -0.06f}, {x + 0.05f, -0.4f, 0.06f}, pine, Material::Plain); // king post
            lift.box({x, -1.25f, -3.0f}, {x + 0.05f, -1.1f, 0.0f}, pine, Material::Plain);
            lift.box({x, -1.25f, 0.0f}, {x + 0.05f, -1.1f, 3.0f}, pine, Material::Plain);
        }
        for (float z : {-1.5f, 1.5f})
            lift.box({-0.55f, -1.42f, z - 0.03f}, {0.75f, -1.08f, z + 0.03f}, {0.9f, 0.45f, 0.05f}, Material::Plain); // straps
        m_liftLoad = upload(lift.data());
    }
}

CityView::~CityView() = default;

void CityView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out, const OneOffDetail* detail)
{
    const World& w = sim.world();
    const CityServices& cs = sim.city();
    if (!cs.enabled)
        return;
    const glm::vec2 eye{viewPos.x, viewPos.z};
    auto ground = [&](glm::vec2 p) { return w.groundHeight(p) < -50.0f ? 0.0f : w.settings().kerbHeight; };

    // Carts: out at the kerb on collection day (lids up once emptied), beside the house the rest of the week.
    const int bx0 = w.blockX(eye.x - cartDistance), bx1 = w.blockX(eye.x + cartDistance);
    const int bz0 = w.blockZ(eye.y - cartDistance), bz1 = w.blockZ(eye.y + cartDistance);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            if (glm::length(mid - eye) > cartDistance + w.settings().blockSize)
                continue;
            for (const CartSpot& c : cs.carts(w, bx, bz)) {
                const CartLive* live = cs.cartLive(c.id);
                const bool emptied = cs.cartEmptied(w, c);
                const Mesh* mesh = m_cart[c.lid][emptied ? 1 : 0].get();
                if (live) {
                    glm::vec3 base(live->position.x, ground(live->position), live->position.y);
                    if (live->tip > 0.001f) {
                        // Hooked on the tipper by its handle edge and swung up and over into the hopper.
                        const glm::mat3 r = yawMat(live->tipYaw + kPi) * pitchMat(-2.55f * live->tip);
                        const glm::vec3 pivotLocal(0.0f, 1.0f, -0.42f);
                        const glm::mat3 r0 = yawMat(live->tipYaw + kPi);
                        const float k = std::clamp(live->tip * 1.4f, 0.0f, 1.0f);
                        const glm::vec3 pivot = glm::mix(base + r0 * pivotLocal, live->tipAt, k * k * (3.0f - 2.0f * k));
                        out.push_back({m_cart[c.lid][1].get(), r, pivot - r * pivotLocal});
                        continue;
                    }
                    // Tipped back on its wheels and rolled along.
                    const glm::mat3 r = yawMat(live->yaw) * (live->wheeling ? pitchMat(-0.42f) : glm::mat3(1.0f));
                    // (Tilting about the axle: lift the base so the wheels stay on the ground.)
                    const glm::vec3 axle(0.0f, 0.13f, -0.37f);
                    out.push_back({mesh, r, base + yawMat(live->yaw) * axle - r * axle});
                    continue;
                }
                const bool out_ = cs.cartOut(w, c);
                const glm::vec2 at = out_ ? c.kerb : c.home;
                if (glm::length(at - eye) > cartDistance)
                    continue;
                const float skew = emptied ? 0.35f * std::sin(float(c.id % 97u)) : 0.0f; // put back any old how
                out.push_back({mesh, yawMat(c.yaw + skew + (out_ ? 0.0f : kPi * 0.5f)), glm::vec3(at.x, ground(at), at.y)});
            }
        }

    // Orange signs along the sides of the street swept today or tomorrow (today's city only).
    if (w.settings().year == 0)
    for (int bz = w.blockZ(eye.y - signDistance); bz <= w.blockZ(eye.y + signDistance); ++bz)
        for (int bx = w.blockX(eye.x - signDistance); bx <= w.blockX(eye.x + signDistance); ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            for (int side = 0; side < 4; ++side) {
                const Face f{bx, bz, side};
                if (!sweepToday(w, f, cs.clock()) && !sweepTomorrow(w, f, cs.clock()))
                    continue;
                if (weekday(cs.clock()) >= 5 && !sweepTomorrow(w, f, cs.clock()))
                    continue;
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street || glm::length((g.from + g.to) * 0.5f - eye) > signDistance)
                    continue;
                const float yaw = std::atan2(g.out.x, g.out.y);
                for (float a = 7.0f; a < g.length() - 4.0f; a += 19.0f) {
                    const glm::vec2 p = g.kerb(a, 0.35f);
                    out.push_back({m_sign.get(), yawMat(yaw + kPi * 0.5f), glm::vec3(p.x, ground(p), p.y)});
                }
            }
        }

    // Tickets under wipers.
    for (const auto& car : sim.cars().cars()) {
        if (!cs.ticketed(car->id))
            continue;
        const glm::vec3 pos = glm::mix(car->previous.position, car->current.position, blend);
        if (glm::length(pos - viewPos) > 60.0f)
            continue;
        const CarDesign& d = carCatalogue()[size_t(car->model)];
        const glm::quat rot = glm::slerp(car->previous.rotation, car->current.rotation, blend);
        const glm::vec3 local(-0.35f, d.cowlHeight + 0.03f, d.length * 0.5f - d.windshieldBase - 0.08f);
        out.push_back({m_ticket.get(), glm::mat3_cast(rot) * pitchMat(-0.5f), pos + rot * local});
    }

    // Potholes: open ones (some with a crew's hot patch going in), filled ones as patches.
    for (int bz = w.blockZ(eye.y - potholeDistance); bz <= w.blockZ(eye.y + potholeDistance); ++bz)
        for (int bx = w.blockX(eye.x - potholeDistance); bx <= w.blockX(eye.x + potholeDistance); ++bx)
            for (const Pothole& h : cs.potholes(w, bx, bz)) {
                if (glm::length(h.at - eye) > potholeDistance)
                    continue;
                if (h.frost > cs.patchSeason())
                    continue; // spring S9: a frost one this year hasn't brought
                const float y = std::max(0.0f, w.groundHeight(h.at)) + 0.004f;
                const FaceGeometry g = faceGeometry(w, h.face);
                const float yaw = std::atan2(g.drive.x, g.drive.y);
                float fill = 0.0f;
                for (const auto& c : cs.crews())
                    if (c->kind == CrewKind::Pothole && c->pothole == h.id)
                        fill = c->patch;
                if (cs.potholeOpen(w, h) && fill < 1.0f) {
                    out.push_back({m_hole.get(), yawMat(yaw + float(h.id % 7u)) * glm::mat3(glm::vec3(h.radius, 0.0f, 0.0f),
                                                                                         glm::vec3(0.0f, 1.0f, 0.0f),
                                                                                         glm::vec3(0.0f, 0.0f, h.radius * 0.8f)),
                                   glm::vec3(h.at.x, y, h.at.y)});
                    if (fill > 0.0f)
                        out.push_back({m_fill.get(), yawMat(yaw) * glm::mat3(glm::vec3(h.radius * 0.95f, 0.0f, 0.0f),
                                                                             glm::vec3(0.0f, fill, 0.0f),
                                                                             glm::vec3(0.0f, 0.0f, h.radius * 0.8f)),
                                       glm::vec3(h.at.x, y, h.at.y)});
                } else {
                    // Cut square and filled.
                    const float half = h.radius + 0.2f;
                    out.push_back({m_patch.get(), yawMat(yaw) * glm::mat3(half), glm::vec3(h.at.x, y - 0.002f, h.at.y)});
                }
            }

    // Road crews' cones and arrow boards; animal control's catch pole.
    for (const auto& c : cs.crews()) {
        if (c->kind == CrewKind::Pothole) {
            for (int i = 0; i < c->conesOut && i < int(c->coneSpots.size()); ++i) {
                const glm::vec2 p = c->coneSpots[size_t(i)];
                if (glm::length(p - eye) > 150.0f)
                    continue;
                out.push_back({m_cone.get(), yawMat(float(i) * 0.9f), glm::vec3(p.x, std::max(0.0f, w.groundHeight(p)), p.y)});
            }
            if (c->phase != Crew::Phase::Working || std::fmod(time, 1.0f) > 0.6f)
                continue;
            for (const auto& ag : sim.traffic().agents()) {
                if (ag->id != c->agent)
                    continue;
                glm::vec3 pos = glm::mix(ag->previousPosition, ag->position, blend);
                glm::quat rot = glm::angleAxis(ag->yaw, glm::vec3(0, 1, 0));
                if (ag->car) {
                    pos = glm::mix(ag->car->previous.position, ag->car->current.position, blend);
                    rot = glm::slerp(ag->car->previous.rotation, ag->car->current.rotation, blend);
                }
                // On the back of the board behind the cab (CarModels: RoadCrew kit), facing back down the road.
                const CarDesign& d = carCatalogue()[size_t(ag->model)];
                if (d.reworked)
                    continue; // (its model's own board: crewGear)
                const float z = d.length * 0.5f - d.backlightBase - 0.2f - 0.13f;
                out.push_back({m_arrow.get(), glm::mat3_cast(rot) * yawMat(kPi), pos + rot * glm::vec3(0.0f, 2.75f, z)});
            }
        }
        if (c->kind == CrewKind::AnimalControl && c->dogOwner && !c->people.empty()) {
            const Pedestrian* owner = sim.pedestrians().find(c->dogOwner);
            const Pedestrian* officer = sim.pedestrians().find(c->people.front());
            if (!owner || !officer || !owner->dog || owner->dogHandler != officer->id)
                continue;
            const glm::vec3 from = officer->position + glm::vec3(0.0f, 0.95f, 0.0f);
            const glm::vec3 to = owner->dogPos + glm::vec3(0.0f, 0.45f, 0.0f);
            const glm::vec3 d = to - from;
            const float len = glm::length(d);
            if (len < 0.1f)
                continue;
            const glm::vec3 up = d / len;
            const glm::vec3 side = std::abs(up.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::normalize(glm::cross(up, glm::vec3(0, 1, 0)));
            const glm::vec3 fwd = glm::cross(side, up);
            out.push_back({m_pole.get(), glm::mat3(side, up * len, fwd), from});
        }
    }

    // ComEdy line trucks: the turret, booms and bucket (wherever the truck is, crew or not), the
    // outriggers down on the road, the cones.
    {
        // A modelled boom (BoomFit): the full one up close, else the light one.
        auto drawBoom = [&](int model, const glm::vec3& pos, const glm::quat& rot, const BoomPose& pose, float legs) {
            const CarModelData& data = sim.carModels()[size_t(model)];
            auto& light = m_booms[model];
            if (light.empty())
                for (const redline::MeshData& m : data.boomPieces)
                    light.push_back(m.empty() ? nullptr : std::make_unique<redline::Mesh>(m));
            const auto places = boomPlaces(data.boom, pose, legs);
            const bool close = detail && glm::length(pos - viewPos) < data.fullDistance + 4.0f; // (the boom reaches out past its truck)
            for (size_t k = 0; k < places.size(); ++k) {
                const redline::Mesh* m = close ? detail->boomPiece(model, BoomPiece(k)) : nullptr;
                if (!m)
                    m = light[k].get();
                if (m)
                    out.push_back({m, glm::mat3_cast(rot) * places[k].turn, pos + rot * places[k].move, glm::vec4(1.0f, 1.0f, 1.0f, 0.0f)});
            }
        };
        // Line trucks nobody in traffic has (the player's, one left at the kerb): stowed.
        for (const auto& c : sim.cars().cars()) {
            if (c->model < 0 || !carCatalogue()[size_t(c->model)].boom.fitted || glm::length(c->current.position - viewPos) > 220.0f)
                continue;
            if (std::any_of(sim.traffic().agents().begin(), sim.traffic().agents().end(), [&](const auto& ag) { return ag->car == c.get(); }))
                continue;
            const BoomShape shape = boomShapeOf(carCatalogue()[size_t(c->model)].boom);
            drawBoom(c->model, glm::mix(c->previous.position, c->current.position, blend), glm::slerp(c->previous.rotation, c->current.rotation, blend),
                     boomBetween(shape, boomReach(shape, {-3.6f, 8.4f, -1.5f}), boomUp), std::min(1.0f, boomUp * 4.0f));
        }
        for (const auto& ag : sim.traffic().agents()) {
            if (ag->model < 0 || carCatalogue()[size_t(ag->model)].livery != Livery::Utility)
                continue;
            glm::vec3 pos = glm::mix(ag->previousPosition, ag->position, blend);
            glm::quat rot = glm::angleAxis(ag->yaw, glm::vec3(0, 1, 0));
            if (ag->car) {
                pos = glm::mix(ag->car->previous.position, ag->car->current.position, blend);
                rot = glm::slerp(ag->car->previous.rotation, ag->car->current.rotation, blend);
            }
            if (glm::length(pos - viewPos) > 220.0f)
                continue;
            const BoomFit& fit = carCatalogue()[size_t(ag->model)].boom;
            const BoomShape shape = boomShapeOf(fit);
            BoomPose pose = shape.stowed;
            float legs = 0.0f;
            for (const auto& c : cs.crews())
                if (c->kind == CrewKind::LineCrew && c->agent == ag->id) {
                    pose = c->boom;
                    legs = c->outriggers;
                }
            if (fit.fitted) {
                drawBoom(ag->model, pos, rot, pose, legs);
                continue;
            }
            const glm::mat3 r = glm::mat3_cast(rot);
            auto at = [&](const glm::vec3& local) { return pos + rot * local; };
            const glm::vec3 t = boomTurret(shape);
            out.push_back({m_turret.get(), r * yawMat(pose.yaw), at(t - glm::vec3(0.0f, 0.55f, 0.0f))});
            glm::vec3 knuckle, tip;
            boomJoints(shape, pose, knuckle, tip);
            auto segment = [&](const Mesh* m, glm::vec3 a, glm::vec3 b) {
                const glm::vec3 d = b - a;
                const float len = glm::length(d);
                if (len < 1e-3f)
                    return;
                const glm::vec3 dir = d / len;
                glm::vec3 side = glm::cross(glm::vec3(0, 1, 0), dir);
                side = glm::length(side) < 1e-3f ? glm::vec3(1, 0, 0) : glm::normalize(side);
                const glm::vec3 up = glm::cross(dir, side);
                out.push_back({m, r * glm::mat3(side, up, dir * len), at(a)});
            };
            segment(m_boomLower.get(), t, knuckle);
            segment(m_boomUpper.get(), knuckle, tip);
            // The bucket hangs level beside the tip, on a short arm.
            const glm::vec3 floor = boomBucketFloor(shape, pose);
            segment(m_boomUpper.get(), tip, tip + boomSide(pose) * (shape.bucketSide - 0.36f));
            out.push_back({m_bucket.get(), r * yawMat(pose.yaw), at(floor)});
            // Outriggers: legs out of the housing under the back, down onto pads on the road.
            if (legs > 0.0f) {
                const CarDesign& d = carCatalogue()[size_t(ag->model)];
                const float zBack = -d.length * 0.5f + 0.55f, hw = d.width * 0.5f;
                for (float sx : {-1.0f, 1.0f}) {
                    const float x = sx * (hw + 0.25f + 0.35f * legs);
                    const float top = 0.6f, bottom = 0.6f - 0.6f * legs + 0.02f;
                    out.push_back({m_outrigger.get(), r * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, top - bottom, 0), glm::vec3(0, 0, 1)),
                                   at({x, bottom, zBack})});
                }
            }
        }
        for (const auto& c : cs.crews())
            if (c->kind == CrewKind::LineCrew)
                for (int i = 0; i < c->conesOut && i < int(c->coneSpots.size()); ++i) {
                    const glm::vec2 p = c->coneSpots[size_t(i)];
                    if (glm::length(p - eye) < 150.0f)
                        out.push_back({m_cone.get(), yawMat(float(i) * 0.9f), glm::vec3(p.x, std::max(0.0f, w.groundHeight(p)), p.y)});
                }
    }

    drawSites(sim, blend, viewPos, time, out);

    // The medical examiner's cot (out of the van) with the body bag on it once it's bagged; the
    // mail carrier's satchel.
    for (const auto& c : cs.crews()) {
        if (c->kind == CrewKind::Coroner && c->cotOut && glm::length(glm::vec2(c->cot.x, c->cot.z) - eye) < 150.0f) {
            out.push_back({m_cot.get(), yawMat(c->cotYaw), c->cot});
            if (c->bagged)
                out.push_back({m_bodyBag.get(), yawMat(c->cotYaw), c->cot});
        }
        if (c->kind == CrewKind::Mail)
            for (uint32_t id : c->people)
                if (const Pedestrian* p = sim.pedestrians().find(id); p && !p->hidden && glm::length(glm::vec2(p->position.x, p->position.z) - eye) < 120.0f)
                    out.push_back({m_satchel.get(), yawMat(p->yaw), p->position});
    }

    drawBusesAndYards(sim, blend, viewPos, time, out);
    drawWinter(sim, blend, viewPos, time, out);
    drawVendors(sim, blend, viewPos, time, out);
    drawNews(sim, blend, viewPos, time, out);

    // Rats, their burrows, and the baiter's bait.
    {
        const float burrowDistance = 45.0f;
        for (int bz = w.blockZ(eye.y - burrowDistance); bz <= w.blockZ(eye.y + burrowDistance); ++bz)
            for (int bx = w.blockX(eye.x - burrowDistance); bx <= w.blockX(eye.x + burrowDistance); ++bx)
                for (const glm::vec2& b : cs.ratBurrows(w, bx, bz)) {
                    if (glm::length(b - eye) > burrowDistance)
                        continue;
                    const float y = std::max(0.0f, w.groundHeight(b)) + 0.003f;
                    out.push_back({cs.burrowBaited(b) ? m_bait.get() : m_burrow.get(), yawMat(b.x * 1.7f), glm::vec3(b.x, y, b.y)});
                }
        for (const Rat& rt : cs.rats()) {
            if (rt.state == Rat::State::Hidden || glm::length(rt.position - eye) > 40.0f)
                continue;
            // Running: a quick bounding bob.
            const float bob = rt.speed > 0.2f ? 0.012f * std::abs(std::sin(rt.stride)) : 0.0f;
            const float y = std::max(0.0f, w.groundHeight(rt.position)) + bob;
            out.push_back({m_rat.get(), yawMat(rt.yaw), glm::vec3(rt.position.x, y, rt.position.y)});
        }
    }

    // Street sweepers: brooms spinning, dust off the gutter while they work.
    for (const auto& c : cs.crews()) {
        if (c->kind != CrewKind::Sweeper || !c->agent)
            continue;
        const TrafficAgent* a = nullptr;
        for (const auto& ag : sim.traffic().agents())
            if (ag->id == c->agent)
                a = ag.get();
        if (!a)
            continue;
        glm::vec3 pos;
        glm::quat rot;
        if (a->car) {
            pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
            rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
        } else {
            pos = glm::mix(a->previousPosition, a->position, blend);
            rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
        }
        if (glm::length(pos - viewPos) > 160.0f)
            continue;
        const CarDesign& d = carCatalogue()[size_t(a->model)];
        const glm::mat3 r = glm::mat3_cast(rot);
        const bool brushing = c->phase == Crew::Phase::Working;
        for (float sx : {-1.0f, 1.0f}) {
            if (d.reworked)
                break; // (its model's own brooms: crewGear)
            const glm::vec3 hub = pos + rot * glm::vec3(sx * (d.width * 0.5f + 0.05f), 0.05f, d.length * 0.5f + 0.05f);
            const float spin = brushing ? time * 9.0f * sx : 0.0f;
            out.push_back({m_broom.get(), r * yawMat(spin), hub + glm::vec3(0.0f, brushing ? 0.0f : 0.25f, 0.0f)});
        }
        if (brushing && a->speed > 0.3f) {
            // A thin haze of grit kicked up at the kerb side (the truck's right: -X in its frame).
            for (int i = 0; i < 6; ++i) {
                const float life = 2.2f, age = std::fmod(time + float(i) * life / 6.0f, life) / life;
                const glm::vec3 at = pos + rot * glm::vec3(-d.width * 0.5f - 0.2f - age * 0.8f, 0.2f + age * 1.4f,
                                                           d.length * 0.5f - age * 3.5f);
                const float size = 0.5f + age * 1.6f;
                out.push_back({m_dust.get(), glm::mat3(size), at, glm::vec4(0.28f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
            }
        }
    }
}

GearPose CityView::crewGear(const Crew& c, float time)
{
    GearPose g;
    g.time = time;
    float& back = g.open[size_t(GearControl::Back)];
    float& door = g.open[size_t(GearControl::FrontRight)];
    float& gear = g.open[size_t(GearControl::Equipment)];
    const bool working = c.phase == Crew::Phase::Working;
    switch (c.kind) {
    case CrewKind::Garbage: gear = working ? std::min(1.0f, std::fmod(time, 36.0f) / 12.0f) : 0.0f; break; // (a load packed in every so often; its cycle ends where it began)
    case CrewKind::Sweeper: case CrewKind::Pothole: gear = working ? 1.0f : 0.0f; break;
    case CrewKind::AnimalControl: case CrewKind::Mail: back = working ? 1.0f : 0.0f; break;
    case CrewKind::Coroner: back = working || c.cotOut ? 1.0f : 0.0f; break;
    case CrewKind::SchoolBus: gear = c.stopArm; door = c.stopArm; break;
    case CrewKind::SnowPlow: gear = c.blade; break;
    case CrewKind::Vendor: gear = c.selling ? 1.0f : 0.0f; break;
    case CrewKind::News: gear = c.mast; break;
    case CrewKind::Construction: gear = std::max({c.tip, c.chute, 0.3f * c.outriggers + 0.7f * c.rise}); g.load = c.bring == construction::Pour ? 1.0f : std::min(1.0f, float(c.loads) / float(CityServices::kTruckLoads)); break;
    default: break;
    }
    return g;
}

void CityView::drawBusesAndYards(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const CityServices& cs = sim.city();
    const glm::vec2 eye{viewPos.x, viewPos.z};
    auto pose = [&](const TrafficAgent* a, glm::vec3& pos, glm::quat& rot) {
        if (a->car) {
            pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
            rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
        } else {
            pos = glm::mix(a->previousPosition, a->position, blend);
            rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
        }
    };
    for (const auto& c : cs.crews()) {
        const TrafficAgent* a = c->agent ? sim.traffic().findAgent(c->agent) : nullptr;
        if (c->kind == CrewKind::SchoolBus && a && a->model >= 0) {
            glm::vec3 pos;
            glm::quat rot;
            pose(a, pos, rot);
            if (glm::length(pos - viewPos) > 250.0f)
                continue;
            const CarDesign& d = carCatalogue()[size_t(a->model)];
            if (d.reworked)
                continue; // its model has its own (main.cpp draws them: crewGear)
            const glm::mat3 r = glm::mat3_cast(rot);
            const float half = d.length * 0.5f, hw = d.width * 0.5f;
            const float zF = half - d.roofFront + 0.1f, zB = -half + 0.08f;
            // The 8-way lights: the ambers while it slows for a stop, the reds while it's
            // stopped, the two sides taking turns about 75 times a minute.
            const bool leftOn = std::fmod(time * 1.25f, 1.0f) < 0.5f;
            if (c->ambers || c->reds)
                for (float zEnd : {zF + 0.07f, zB - 0.07f})
                    for (float sx : {-1.0f, 1.0f}) {
                        if ((sx > 0.0f) != leftOn)
                            continue;
                        const float x = sx * (c->reds ? hw - 0.30f : hw - 0.62f);
                        out.push_back({c->reds ? m_busRed.get() : m_busAmber.get(), r, pos + rot * glm::vec3(x, 2.835f, zEnd)});
                    }
            // The stop arm on the driver's side (+X), under the driver's window: folded flat
            // along the side pointing back, out square to the bus while stopped.
            const glm::vec3 hinge{hw + 0.03f, 1.75f, zF - 1.25f};
            const glm::mat3 arm = r * glm::mat3_cast(glm::angleAxis((1.0f - c->stopArm) * kPi * 0.5f, glm::vec3(0, 1, 0)));
            out.push_back({m_stopArm.get(), arm, pos + rot * hinge});
            if (c->reds && c->stopArm > 0.5f)
                for (float y : {0.16f, -0.16f})
                    if ((y > 0.0f) == leftOn)
                        for (float z : {-0.022f, 0.022f})
                            out.push_back({m_armLamp.get(), arm, pos + rot * hinge + arm * glm::vec3(0.34f, y, z)});
        }
        if (c->kind == CrewKind::Landscaper) {
            glm::vec3 truck{0.0f};
            bool haveTruck = false;
            if (a) {
                glm::vec3 pos;
                glm::quat rot;
                pose(a, pos, rot);
                if (glm::length(pos - viewPos) < 220.0f) {
                    const glm::mat3 r = glm::mat3_cast(rot);
                    const glm::vec3 hitch = pos + rot * glm::vec3(0.0f, 0.0f, -a->halfLength);
                    out.push_back({m_trailer.get(), r, hitch});
                    // The gate: up, or let down as a ramp to the ground.
                    out.push_back({m_trailerGate.get(), r * pitchMat(-c->ramp * 2.03f), hitch + rot * glm::vec3(0.0f, 0.48f, -3.6f)});
                    truck = pos;
                    haveTruck = true;
                }
            }
            if (c->fall && c->bags == 0 && c->raked > 0.02f && glm::length(c->pileAt - eye) < 150.0f) {
                // The pile growing at the front of the lawn.
                const float s = std::sqrt(c->raked);
                out.push_back({m_leafPile.get(), glm::mat3(s), glm::vec3(c->pileAt.x, w.groundHeight(c->pileAt) + 0.02f, c->pileAt.y)});
            }
            if (glm::length(c->mowerAt - eye) < 150.0f && (c->mowerOff || haveTruck)) {
                float y = std::max(0.0f, w.groundHeight(c->mowerAt));
                if (!c->mowerOff)
                    y = truck.y + 0.48f;
                // A shiver while the engine runs.
                const float shake = c->mowing ? 0.004f * std::sin(time * 90.0f) : 0.0f;
                out.push_back({m_mower.get(), yawMat(c->mowerYaw), glm::vec3(c->mowerAt.x, y + shake, c->mowerAt.y)});
                if (c->mowing)
                    for (int i = 0; i < 3; ++i) {
                        const float life = 1.4f, age = std::fmod(time + float(i) * life / 3.0f, life) / life;
                        const glm::vec2 side{std::cos(c->mowerYaw), -std::sin(c->mowerYaw)};
                        const glm::vec2 at = c->mowerAt - side * (0.5f + age * 0.6f);
                        out.push_back({m_dust.get(), glm::mat3(0.3f + age * 0.6f), glm::vec3(at.x, y + 0.15f + age * 0.3f, at.y),
                                       glm::vec4(0.12f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
                    }
            }
            for (size_t i = 0; i < c->people.size(); ++i) {
                bool running = false;
                const int tool = CityServices::landscaperTool(*c, i, &running);
                if (!tool)
                    continue;
                const Pedestrian* p = sim.pedestrians().find(c->people[i]);
                if (!p || p->hidden || glm::length(glm::vec2(p->position.x, p->position.z) - eye) > 120.0f)
                    continue;
                // Working: the trimmer sweeps side to side, the blower's nozzle swings slower.
                if (tool == 3) {
                    // The rake: reach out, pull back toward the feet (~1.5 s a stroke), a little fan to each side.
                    const float stroke = 0.5f + 0.5f * std::sin(time * 4.2f + float(i));
                    const glm::mat3 r = yawMat(p->yaw + 0.25f * std::sin(time * 0.9f + float(i)));
                    out.push_back({m_rake.get(), r, p->position + r * glm::vec3(0.0f, 0.0f, -0.35f * stroke)});
                    continue;
                }
                const float sweep = running ? (tool == 1 ? 0.35f * std::sin(time * 2.6f) : 0.25f * std::sin(time * 1.3f)) : 0.0f;
                out.push_back({tool == 1 ? m_trimmer.get() : m_blower.get(), yawMat(p->yaw + sweep), p->position});
                if (running && tool == 2 && c->fall)
                    for (int k = 0; k < 5; ++k) {
                        // Leaves tumbling off ahead of the nozzle.
                        const float life = 0.9f, age = std::fmod(time + float(k) * life / 5.0f, life) / life;
                        const glm::mat3 spin = glm::mat3_cast(glm::angleAxis(age * 9.0f + float(k), glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f * float(k)))));
                        const glm::vec3 at = p->position + yawMat(p->yaw + sweep) * glm::vec3(-0.36f + 0.2f * std::sin(float(k) * 2.1f), 0.08f + 0.5f * age * (1.0f - age) * 2.0f, 1.1f + age * 2.6f);
                        out.push_back({m_leafBits.get(), spin, at});
                    }
                if (running && tool == 2)
                    for (int k = 0; k < 4; ++k) {
                        // Grit and clippings off the nozzle.
                        const float life = 1.2f, age = std::fmod(time + float(k) * life / 4.0f, life) / life;
                        const glm::vec3 nozzle = p->position + yawMat(p->yaw + sweep) * glm::vec3(-0.36f, 0.3f, 0.95f + age * 2.2f);
                        out.push_back({m_dust.get(), glm::mat3(0.3f + age * 1.2f), nozzle + glm::vec3(0.0f, age * 0.5f, 0.0f),
                                       glm::vec4(0.2f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
                    }
            }
        }
    }
    // Autumn S11: lawn bags of leaves at the kerbs, and what's left of each pile.
    for (const CityServices::LeafBags& b : sim.city().leafBags()) {
        if (glm::length(b.at - eye) > 140.0f)
            continue;
        const float yaw = std::atan2(b.along.x, b.along.y);
        for (int k = 0; k < b.count; ++k) {
            const glm::vec2 at = b.at + b.along * (0.55f * float(k)) + glm::vec2(std::sin(float(k) * 2.7f), std::cos(float(k) * 1.9f)) * 0.05f;
            out.push_back({m_leafBag.get(), yawMat(yaw + 0.15f * std::sin(float(k) * 3.1f)), glm::vec3(at.x, w.groundHeight(at), at.y)});
        }
        if (b.pile > 0.03f)
            out.push_back({m_leafPile.get(), glm::mat3(std::sqrt(b.pile)), glm::vec3(b.pileAt.x, w.groundHeight(b.pileAt) + 0.02f, b.pileAt.y)});
    }
}

namespace {

// Where a car's wheels stand on a rollback's deck.
float deckHeight(const CarModelData& truck)
{
    for (const PieceHinge& h : truck.hinges)
        if (h.piece == "part_bed_slide")
            return h.pivot.y + 0.01f; // (hinged at its floor)
    return 1.40f;
}

} // namespace

std::vector<CityView::Towed> CityView::towedCars(const Simulation& sim, float blend) const
{
    std::vector<Towed> out;
    for (const auto& c : sim.city().crews()) {
        if (c->kind != CrewKind::Tow || !c->loaded || c->towModel < 0)
            continue;
        for (const auto& a : sim.traffic().agents()) {
            if (a->id != c->agent)
                continue;
            glm::vec3 pos;
            glm::quat rot;
            if (a->car) {
                pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
                rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
            } else {
                pos = glm::mix(a->previousPosition, a->position, blend);
                rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
            }
            // On the deck behind the headboard (the truck's origin is at the road).
            const CarDesign& truck = carCatalogue()[size_t(a->model)];
            const CarDesign& d = carCatalogue()[size_t(c->towModel)];
            const float deckMid = 0.5f * (truck.length * 0.5f - truck.backlightBase - 0.2f) + 0.5f * (-truck.length * 0.5f);
            Towed t;
            t.model = c->towModel;
            t.paint = c->towPaint;
            t.rotation = rot;
            t.position = pos + rot * glm::vec3(0.0f, deckHeight(sim.carModels()[size_t(a->model)]), deckMid + std::max(0.0f, (truck.length * 0.6f - d.length) * 0.15f));
            out.push_back(t);
        }
    }
    // Rollbacks Teo drives (a repo job's `winch`): the car on the deck.
    for (const auto& car : sim.cars().cars()) {
        if (car->deckModel < 0 || car->deckModel >= int(carCatalogue().size()) || car->model < 0 ||
            car->model >= int(carCatalogue().size()))
            continue;
        const CarDesign& truck = carCatalogue()[size_t(car->model)];
        const CarDesign& d = carCatalogue()[size_t(car->deckModel)];
        const float deckMid = 0.5f * (truck.length * 0.5f - truck.backlightBase - 0.2f) + 0.5f * (-truck.length * 0.5f);
        Towed t;
        t.model = car->deckModel;
        t.paint = car->deckPaint;
        t.rotation = glm::slerp(car->previous.rotation, car->current.rotation, blend);
        glm::vec3 on(0.0f, deckHeight(sim.carModels()[size_t(car->model)]), deckMid + std::max(0.0f, (truck.length * 0.6f - d.length) * 0.15f));
        if (!car->crash && car->dents.empty()) { // (a wrecked truck is drawn with its bed stowed)
            const BedMove bed = bedMove(sim.carModels()[size_t(car->model)], car->controls.bed());
            on = bed.turn * on + bed.shift;
            t.rotation = t.rotation * glm::quat_cast(bed.turn);
        }
        t.position = glm::mix(car->previous.position, car->current.position, blend) +
                     glm::slerp(car->previous.rotation, car->current.rotation, blend) * on;
        out.push_back(t);
    }
    return out;
}

} // namespace sandbox::city

namespace sandbox::city {

void CityView::drawSites(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const CityServices& cs = sim.city();
    const glm::vec2 eye{viewPos.x, viewPos.z};
    const float dt = std::clamp(time - m_lastTime, 0.0f, 0.1f);
    m_lastTime = time;
    // A part from a to b, drawn with a unit-length (+Z) mesh.
    auto segment = [&](const Mesh* m, glm::vec3 a, glm::vec3 b, glm::vec3 upHint) {
        const glm::vec3 d = b - a;
        const float len = glm::length(d);
        if (len < 1e-3f)
            return;
        const glm::vec3 dir = d / len;
        glm::vec3 side = glm::cross(upHint, dir);
        side = glm::length(side) < 1e-3f ? glm::vec3(1, 0, 0) : glm::normalize(side);
        const glm::vec3 up = glm::cross(dir, side);
        out.push_back({m, glm::mat3(side, up, dir * len), a});
    };

    // Excavators: on the lots, parked, the player's.
    const ExcavatorShape shape;
    auto wrapRun = [](float run, float pitch) { return run - std::floor(run / pitch) * pitch; };
    for (const Excavator& e : cs.excavators()) {
        if (glm::length(e.position - eye) > 260.0f)
            continue;
        const glm::vec3 pos(e.position.x, std::max(0.0f, e.ground), e.position.y);
        const glm::quat tracks = glm::angleAxis(e.yaw, glm::vec3(0, 1, 0));
        const glm::quat swing = glm::angleAxis(e.swing, glm::vec3(0, 1, 0));
        const glm::quat house = tracks * swing;
        out.push_back({m_exTracks.get(), glm::mat3_cast(tracks), pos});
        // The shoes run round each track as it turns: the top run forward, the bottom one back.
        for (int side = 0; side < 2; ++side) {
            const float sx = side == 0 ? 1.19f : -1.19f;
            const float run = side == 0 ? e.trackL : e.trackR;
            out.push_back({m_exShoesTop.get(), glm::mat3_cast(tracks), pos + tracks * glm::vec3(sx, 0.0f, wrapRun(run, 0.25f) - 0.125f)});
            out.push_back({m_exShoesBottom.get(), glm::mat3_cast(tracks), pos + tracks * glm::vec3(sx, 0.0f, -wrapRun(run, 0.25f) + 0.125f)});
        }
        out.push_back({m_exHouse.get(), glm::mat3_cast(house), pos});
        // The cab door on its back hinge, swung out as far as it's open.
        const glm::quat doorRot = house * glm::angleAxis(e.door * 1.52f, glm::vec3(0, 1, 0));
        out.push_back({m_exDoor.get(), glm::mat3_cast(doorRot) * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0.9f, 0), glm::vec3(0, 0, 1)),
                       pos + house * glm::vec3(1.15f, 2.02f, 0.13f)});
        // The arm, in the house's frame: boom, stick (with its heel behind the boom tip), bucket.
        auto dir = [](float a) { return glm::vec3(0.0f, std::sin(a), std::cos(a)); };
        auto perp = [](float a) { return glm::vec3(0.0f, std::cos(a), -std::sin(a)); }; // the arm's top side
        const glm::vec3 f(0.0f, shape.footY, shape.footZ);
        const glm::vec3 b = f + dir(e.boom) * shape.boomLen;
        const glm::vec3 k = b + dir(e.stick) * shape.stickLen;
        const glm::vec3 t = k + dir(e.bucket) * shape.bucketLen;
        auto H = [&](const glm::vec3& local) { return pos + house * local; };
        const glm::vec3 side = glm::mat3_cast(house) * glm::vec3(1, 0, 0);
        const glm::vec3 up = glm::cross(glm::mat3_cast(house) * glm::vec3(0, 0, 1), side);
        segment(m_exBoom.get(), H(f), H(b), up);
        segment(m_exStick.get(), H(b - dir(e.stick) * 0.6f), H(k), up);
        segment(m_exBucket.get(), H(k), H(t), up);
        // The rams: a barrel of fixed length from its base pin, the chrome rod sliding out of it to
        // its other pin, so you see them extend and close as the arm moves.
        auto ram = [&](glm::vec3 a, glm::vec3 c, float barrel) {
            const glm::vec3 wa = H(a), wc = H(c);
            const float len = glm::length(wc - wa);
            if (len < 0.2f)
                return;
            const glm::vec3 u = (wc - wa) / len;
            const float bl = std::min(barrel, len - 0.12f);
            segment(m_exRamBarrel.get(), wa, wa + u * bl, up);
            segment(m_exRamRod.get(), wa + u * (bl - 0.06f), wc, up);
        };
        for (float x : {-0.36f, 0.36f}) // the two boom rams, under the boom from the house's front
            ram(glm::vec3(x, 1.32f, 1.42f), f + dir(e.boom) * (0.46f * shape.boomLen) - perp(e.boom) * 0.34f + glm::vec3(x, 0, 0), 1.75f);
        ram(f + dir(e.boom) * (0.52f * shape.boomLen) + perp(e.boom) * 0.42f, b - dir(e.stick) * 0.55f + perp(e.stick) * 0.3f, 1.9f); // the stick ram, on top of the boom
        const glm::vec3 linkPin = k - dir(e.stick) * 0.22f + perp(e.stick) * 0.34f;
        ram(b + dir(e.stick) * 0.4f + perp(e.stick) * 0.3f, linkPin, 1.25f); // the bucket ram, along the stick
        segment(m_exRamRod.get(), H(linkPin), H(k + dir(e.bucket) * 0.32f + perp(e.bucket) * 0.3f), up); // the link to the bucket
        segment(m_exRamRod.get(), H(linkPin), H(k - dir(e.stick) * 0.05f + perp(e.stick) * 0.12f), up);  // and the one to the stick
        for (const glm::vec3& joint : {f, b, k})
            out.push_back({m_exPin.get(), glm::mat3(side * 0.72f, up, glm::cross(side, up)), H(joint)});
        // Earth in the bucket: the site's buckets of spoil, or what the player has scooped.
        const bool scooped = e.phase == Excavator::Phase::Lift || e.phase == Excavator::Phase::Swing ||
                             (e.phase == Excavator::Phase::Scoop && e.timer > 1.2f);
        const float load = std::max(scooped ? 1.0f : 0.0f, e.load);
        if (load > 0.04f) {
            const glm::vec3 mid = glm::mix(H(k), H(t), 0.45f) + perp(e.bucket).y * glm::vec3(0.0f, 0.2f, 0.0f);
            out.push_back({m_dirt.get(), glm::mat3(1.1f * std::sqrt(load)), mid});
        }
        // The spoil heap beside a site's machine grows a little with each bucket (until the stage moves on).
        if (e.site != 0 && !e.parked) {
            const float heap = std::min(1.0f, 0.35f + 0.08f * float(e.cycles));
            out.push_back({m_dirt.get(), glm::mat3(glm::vec3(3.2f * heap, 0, 0), glm::vec3(0, 2.4f * heap, 0), glm::vec3(0, 0, 3.0f * heap)),
                           glm::vec3(e.dumpAt.x, pos.y, e.dumpAt.y)});
        }
    }
    // What the player has dug and dropped.
    for (const SpoilHeap& h : cs.spoilHeaps()) {
        if (glm::length(h.position - eye) > 220.0f || h.size <= 0.0f)
            continue;
        const float r = std::min(3.4f, 0.9f + 0.55f * std::sqrt(h.size));
        out.push_back({m_dirt.get(), glm::mat3(glm::vec3(r * 1.6f, 0, 0), glm::vec3(0, r * 0.9f, 0), glm::vec3(0, 0, r * 1.5f)),
                       glm::vec3(h.position.x, w.groundHeight(h.position), h.position.y)});
    }

    // The contractors' trucks: dump bodies (tipping, loaded), mixer drums (turning), boom truck cranes.
    for (const auto& ag : sim.traffic().agents()) {
        if (ag->model < 0)
            continue;
        const Livery livery = carCatalogue()[size_t(ag->model)].livery;
        if (livery != Livery::DumpTruck && livery != Livery::Mixer && livery != Livery::BoomTruck)
            continue;
        glm::vec3 pos = glm::mix(ag->previousPosition, ag->position, blend);
        glm::quat rot = glm::angleAxis(ag->yaw, glm::vec3(0, 1, 0));
        if (ag->car) {
            pos = glm::mix(ag->car->previous.position, ag->car->current.position, blend);
            rot = glm::slerp(ag->car->previous.rotation, ag->car->current.rotation, blend);
        }
        if (glm::length(pos - viewPos) > 240.0f)
            continue;
        const Crew* crew = nullptr;
        for (const auto& c : cs.crews())
            if (c->kind == CrewKind::Construction && c->agent == ag->id)
                crew = c.get();
        const CarDesign& d = carCatalogue()[size_t(ag->model)];
        const float half = d.length * 0.5f, zFront = half - d.backlightBase - 0.2f, zBack = -half + 0.05f;
        const glm::mat3 r = glm::mat3_cast(rot);
        auto at = [&](const glm::vec3& local) { return pos + rot * local; };
        if (d.reworked)
            continue; // (its model has its own: crewGear)
        if (livery == Livery::DumpTruck) {
            const float tip = crew ? crew->tip : 0.0f;
            const glm::mat3 body = r * pitchMat(-tip * 0.85f);
            const glm::vec3 hinge = at({0.0f, 1.22f, zBack + 0.2f});
            out.push_back({m_dumpBody.get(), body, hinge});
            const int loads = crew ? crew->loads : 0;
            if (loads > 0) {
                const float fill = std::min(1.0f, float(loads) / float(CityServices::kTruckLoads));
                // (Tipping: the load slides out of the back.)
                const float slide = std::clamp((tip - 0.35f) / 0.5f, 0.0f, 1.0f);
                if (slide < 1.0f)
                    out.push_back({m_dumpLoad.get(), body * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, fill * (1.0f - slide), 0), glm::vec3(0, 0, 1)),
                                   hinge + body * glm::vec3(0.0f, 0.1f, -slide * 3.0f)});
            }
            // The hoist's ram, from its foot to under the body's front.
            if (tip > 0.01f)
                segment(m_rope.get(), at({0.0f, 1.0f, zFront - 0.35f}), hinge + body * glm::vec3(0.0f, 0.0f, 4.7f), glm::vec3(1, 0, 0));
        } else if (livery == Livery::Mixer) {
            // Turning slowly on the road, fast backwards while it discharges.
            const bool pouring = crew && crew->chute > 0.9f && !crew->marked;
            float& angle = m_drumAngle[ag->id];
            angle += dt * (pouring ? -2.2f : 0.9f);
            const glm::vec3 front = at({0.0f, 1.95f, zFront - 0.3f}), rear = at({0.0f, 2.95f, zBack + 0.6f});
            const glm::vec3 axis = glm::normalize(rear - front);
            glm::vec3 side = glm::normalize(glm::cross(axis, r * glm::vec3(0, 1, 0)));
            const glm::vec3 up = glm::cross(side, axis);
            const glm::mat3 spin = glm::mat3_cast(glm::angleAxis(angle, axis));
            out.push_back({m_drum.get(), spin * glm::mat3(side, axis, up), front});
            // The chute: folded up behind, or swung out to the kerb side and down over the forms.
            const float out01 = crew ? crew->chute : 0.0f;
            glm::vec3 dirOut = r * glm::normalize(glm::vec3(0.0f, 0.75f, -0.4f));
            if (crew) {
                const FaceGeometry g = faceGeometry(w, crew->face);
                const glm::vec3 kerb = glm::normalize(glm::vec3(-g.out.x, 0.0f, -g.out.y) * 0.85f + r * glm::vec3(0.0f, 0.0f, -0.5f));
                dirOut = glm::normalize(glm::mix(dirOut, kerb + glm::vec3(0.0f, -0.3f, 0.0f), out01));
            }
            segment(m_chute.get(), at({0.0f, 2.2f, zBack - 0.35f}), at({0.0f, 2.2f, zBack - 0.35f}) + dirOut, glm::vec3(0, 1, 0));
        } else {
            // Boom truck: turret behind the cab, the telescoping boom (5 m in, 12 m out), the hook.
            const float slew = crew ? crew->slew : kPi, rise = crew ? crew->rise : 0.0f;
            const glm::vec3 turret = at({0.0f, 1.75f, zFront - 0.52f});
            out.push_back({m_craneTurret.get(), r * yawMat(slew), turret});
            const float elev = rise * 0.95f;
            const float len = 5.0f + 7.0f * std::clamp((rise - 0.3f) / 0.7f, 0.0f, 1.0f);
            const glm::vec3 local(std::sin(slew) * std::cos(elev), std::sin(elev), std::cos(slew) * std::cos(elev));
            const glm::vec3 pivot = turret + glm::vec3(0.0f, 0.65f, 0.0f);
            const glm::vec3 tip = pivot + r * local * len;
            segment(m_craneBoom.get(), pivot, tip, glm::vec3(0, 1, 0));
            if (rise > 0.3f) {
                // The hook hangs on its rope: over the deck to hook on, over the lot to land it.
                const float groundY = std::max(0.0f, w.groundHeight({tip.x, tip.z}));
                const float hookY = std::max(groundY + (crew && crew->hookLoaded ? 2.9f : 1.6f), tip.y - 8.0f);
                const glm::vec3 hook(tip.x, hookY, tip.z);
                segment(m_rope.get(), hook, tip, glm::vec3(1, 0, 0));
                out.push_back({m_hook.get(), r * yawMat(slew), hook});
                if (crew && crew->hookLoaded)
                    out.push_back({m_liftLoad.get(), r * yawMat(slew + kPi * 0.5f), hook - glm::vec3(0.0f, 0.6f, 0.0f)});
            } else {
                out.push_back({m_hook.get(), r * yawMat(slew), tip - glm::vec3(0.0f, 0.2f, 0.0f)});
            }
            // Outriggers out of the box behind the cab, down on pads.
            const float legs = crew ? crew->outriggers : 0.0f;
            if (legs > 0.0f) {
                const float hw = d.width * 0.5f;
                for (float sx : {-1.0f, 1.0f}) {
                    const float x = sx * (hw + 0.25f + 0.55f * legs);
                    const float top = 0.6f, bottom = 0.6f - 0.6f * legs + 0.02f;
                    out.push_back({m_outrigger.get(), r * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, top - bottom, 0), glm::vec3(0, 0, 1)),
                                   at({x, bottom, zFront - 0.6f})});
                }
            }
        }
    }
}

void CityView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, float time, bool hidden) const
{
    const float age = time - m_noticeTime;
    if (hidden || m_notice.empty() || age < 0.0f || age > 6.0f)
        return;
    const float s = float(size.y) / 1080.0f;
    const float alpha = std::clamp(age * 3.0f, 0.0f, 1.0f) * std::clamp(6.0f - age, 0.0f, 1.0f);
    const float px = 28.0f * s;
    const float w = hud.textWidth(m_notice, px) + 48.0f * s;
    const glm::vec2 at{float(size.x) * 0.5f, 150.0f * s};
    hud.rect({at.x - w * 0.5f, at.y - 34.0f * s}, {w, 46.0f * s}, redline::Rgba::black(0.5f * alpha));
    hud.shadowedText(m_notice, at, px, redline::Rgba{1.0f, 0.78f, 0.3f, alpha}, redline::TextAlign::Center);
}

void CityView::drawExcavatorHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, bool pad, bool hidden) const
{
    using Phase = ExcavatorRide::Phase;
    const ExcavatorRide& ride = sim.excavatorRide();
    if (hidden || ride.phase == Phase::None)
        return;
    const float s = float(size.y) / 1080.0f;
    const float W = float(size.x), H = float(size.y);
    // The name card, over the minimap: in as he climbs, out a few seconds after he's sat down.
    {
        const float age = ride.phase == Phase::ClimbIn ? ride.t : ride.phase == Phase::Seated ? ExcavatorRide::kClimbIn + ride.t : 99.0f;
        const float a = std::clamp(age * 2.5f, 0.0f, 1.0f) * std::clamp(6.0f - age, 0.0f, 1.0f);
        if (a > 0.0f) {
            const glm::vec2 at{40.0f * s, H - 372.0f * s};
            const float boxW = 326.0f * s;
            hud.rect({at.x, at.y - 52.0f * s}, {boxW, 74.0f * s}, redline::Rgba::black(0.55f * a));
            hud.rect({at.x, at.y - 52.0f * s}, {5.0f * s, 74.0f * s}, redline::Rgba{0.92f, 0.66f, 0.06f, a});
            hud.shadowedText("CATTYPILLAR 320", {at.x + 18.0f * s, at.y - 14.0f * s}, 30.0f * s, redline::Rgba::white(a));
            hud.shadowedText("Hydraulic excavator  ·  20 t", {at.x + 18.0f * s, at.y + 12.0f * s}, 17.0f * s, redline::Rgba::white(0.72f * a));
        }
    }
    // The levers, about a second after he's in the seat.
    if (ride.phase != Phase::Seated || ride.t < 1.0f)
        return;
    const float a = std::clamp((ride.t - 1.0f) * 3.0f, 0.0f, 1.0f);
    struct Line {
        const char* key;
        const char* what;
    };
    const Line padLines[] = {{"RB", "CURL BUCKET"}, {"LS UP / DOWN", "MOVE ARM"}, {"LS LEFT / RIGHT", "SWING CAB"}, {"LB", "OPEN BUCKET"},
                             {"RS UP / DOWN", "STICK IN / OUT"}, {"RT / LT", "TRACKS"}, {"RS LEFT / RIGHT", "TURN"}, {"Y", "CLIMB OUT"}};
    const Line keyLines[] = {{"LEFT MOUSE", "CURL BUCKET"}, {"MOUSE UP / DOWN  R V", "MOVE ARM"}, {"MOUSE SIDEWAYS  Q E", "SWING CAB"},
                             {"RIGHT MOUSE", "OPEN BUCKET"}, {"WHEEL  Z X", "STICK IN / OUT"}, {"W S", "TRACKS"}, {"A D", "TURN"}, {"F", "CLIMB OUT"}};
    const Line* lines = pad ? padLines : keyLines;
    const float th = 19.0f * s, row = 30.0f * s;
    const float right = W - 44.0f * s;
    float y = H - 60.0f * s - row * 7.0f;
    float keyW = 0.0f, whatW = 0.0f;
    for (int i = 0; i < 8; ++i) {
        keyW = std::max(keyW, hud.textWidth(lines[i].key, th));
        whatW = std::max(whatW, hud.textWidth(lines[i].what, th));
    }
    const float boxW = keyW + whatW + 64.0f * s;
    hud.rect({right - boxW, y - row + 4.0f * s}, {boxW + 14.0f * s, row * 8.0f + 12.0f * s}, redline::Rgba::black(0.42f * a));
    const sandbox::city::Excavator* e = sim.city().excavator(ride.id);
    for (int i = 0; i < 8; ++i) {
        // The two the footage shows first are lit brighter; the bucket's load shows by its line.
        const bool lead = i < 2;
        hud.shadowedText(lines[i].key, {right - whatW - 28.0f * s, y}, th, redline::Rgba{0.92f, 0.66f, 0.06f, a}, redline::TextAlign::Right);
        hud.shadowedText(lines[i].what, {right - whatW - 12.0f * s, y}, th, redline::Rgba::white((lead ? 1.0f : 0.78f) * a));
        y += row;
    }
    if (e && e->load > 0.02f) {
        const std::string full = e->load > 0.9f ? "BUCKET FULL" : "BUCKET " + std::to_string(int(e->load * 100.0f + 0.5f)) + "%";
        hud.shadowedText(full, {right, H - 60.0f * s - row * 8.2f}, th, redline::Rgba{0.85f, 0.75f, 0.55f, a}, redline::TextAlign::Right);
    }
}

} // namespace sandbox::city
