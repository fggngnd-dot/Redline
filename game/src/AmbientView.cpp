#include "AmbientView.h"

#include <redline/anim/Skeleton.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline;
using namespace redline::physics;
using motion::Activity;
using motion::Prop;

namespace {

std::unique_ptr<Mesh> upload(const MeshData& d) { return std::make_unique<Mesh>(d); }

glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

// A basis whose Y is `y` (normalised), X as close to `hintX` as it can be.
glm::mat3 basisY(glm::vec3 y, glm::vec3 hintX)
{
    y = glm::normalize(y);
    glm::vec3 z = glm::cross(hintX, y);
    if (glm::length(z) < 1e-4f)
        z = glm::cross(glm::vec3(0, 0, 1), y);
    z = glm::normalize(z);
    return glm::mat3(glm::cross(y, z), y, z);
}

// A basis whose Z is `z`, Y as close to `hintY` as it can be.
glm::mat3 basisZ(glm::vec3 z, glm::vec3 hintY)
{
    z = glm::normalize(z);
    glm::vec3 x = glm::cross(hintY, z);
    if (glm::length(x) < 1e-4f)
        x = glm::cross(glm::vec3(1, 0, 0), z);
    x = glm::normalize(x);
    return glm::mat3(x, glm::cross(z, x), z);
}

// A stick built along +Y, held in a fist: it points out of the front of the fist (the bone's +Z).
glm::mat3 stickInFist(const glm::quat& fore)
{
    return glm::mat3(fore * glm::vec3(1, 0, 0), fore * glm::vec3(0, 0, 1), fore * glm::vec3(0, -1, 0));
}

// A straight run from a to b, for a mesh built along +Y from 0 to 1 (handles, leads).
glm::mat3 spanY(const glm::vec3& a, const glm::vec3& b, float thickness)
{
    const glm::vec3 d = b - a;
    const glm::mat3 m = basisY(d, glm::vec3(1, 0, 0));
    return glm::mat3(m[0] * thickness, m[1] * glm::length(d), m[2] * thickness);
}

void can(MeshBuilder& mb, float r, float h, glm::vec3 body, glm::vec3 top, Material m = Material::Plain)
{
    mb.cylinder({0.0f, -h * 0.5f, 0.0f}, r, h, body, m, 14);
    mb.cylinder({0.0f, h * 0.5f - 0.004f, 0.0f}, r * 0.9f, 0.008f, top, Material::Metal, 14);
}


} // namespace

AmbientView::AmbientView()
{
    const glm::vec3 white{0.92f, 0.91f, 0.88f}, black{0.03f, 0.03f, 0.035f}, wood{0.45f, 0.30f, 0.17f}, steel{0.6f, 0.61f, 0.63f};
    auto make = [&](Prop p, auto&& build) {
        MeshBuilder mb;
        build(mb);
        m_props[size_t(p)] = upload(mb.data());
    };
    // In-hand props: origin at the grip.
    make(Prop::Phone, [&](MeshBuilder& mb) {
        // Screen on +Z, long side along +Y.
        mb.box({-0.036f, -0.075f, -0.0045f}, {0.036f, 0.075f, 0.0045f}, black, Material::Plain, false);
        mb.box({-0.032f, -0.068f, 0.0045f}, {0.032f, 0.068f, 0.0052f}, {0.55f, 0.68f, 0.85f}, Material::Emissive, true);
        mb.box({-0.02f, 0.05f, -0.0052f}, {-0.006f, 0.066f, -0.0045f}, {0.15f, 0.15f, 0.16f}, Material::Metal, true); // camera
    });
    make(Prop::Cup, [&](MeshBuilder& mb) {
        mb.cylinder({0.0f, -0.07f, 0.0f}, 0.038f, 0.15f, white, Material::Plain, 16);
        mb.cylinder({0.0f, -0.03f, 0.0f}, 0.041f, 0.06f, {0.55f, 0.38f, 0.22f}, Material::Plain, 16); // sleeve
        mb.cylinder({0.0f, 0.08f, 0.0f}, 0.043f, 0.016f, {0.12f, 0.12f, 0.12f}, Material::Plain, 16);  // lid
    });
    make(Prop::Can, [&](MeshBuilder& mb) { can(mb, 0.033f, 0.122f, {0.72f, 0.06f, 0.05f}, steel); });
    make(Prop::Bottle, [&](MeshBuilder& mb) {
        mb.cylinder({0.0f, -0.1f, 0.0f}, 0.033f, 0.17f, {0.62f, 0.78f, 0.88f}, Material::Plain, 14);
        mb.cylinder({0.0f, 0.07f, 0.0f}, 0.016f, 0.04f, {0.62f, 0.78f, 0.88f}, Material::Plain, 10);
        mb.cylinder({0.0f, 0.105f, 0.0f}, 0.017f, 0.018f, {0.1f, 0.35f, 0.8f}, Material::Plain, 10);
        mb.cylinder({0.0f, -0.04f, 0.0f}, 0.034f, 0.05f, {0.9f, 0.9f, 0.95f}, Material::Plain, 14); // label
    });
    make(Prop::BeerBag, [&](MeshBuilder& mb) {
        // A tall can in a brown paper bag, its top showing.
        mb.cylinder({0.0f, -0.12f, 0.0f}, 0.045f, 0.2f, {0.55f, 0.41f, 0.25f}, Material::Plain, 10);
        mb.cylinder({0.0f, 0.08f, 0.0f}, 0.033f, 0.05f, {0.7f, 0.72f, 0.75f}, Material::Metal, 14);
    });
    make(Prop::Sandwich, [&](MeshBuilder& mb) {
        mb.box({-0.06f, -0.03f, -0.02f}, {0.06f, 0.03f, -0.006f}, {0.82f, 0.64f, 0.38f}, Material::Plain, false);
        mb.box({-0.062f, -0.028f, -0.006f}, {0.062f, 0.028f, 0.006f}, {0.45f, 0.62f, 0.25f}, Material::Plain, false);
        mb.box({-0.06f, -0.03f, 0.006f}, {0.06f, 0.03f, 0.02f}, {0.82f, 0.64f, 0.38f}, Material::Plain, false);
        mb.box({-0.065f, -0.05f, -0.024f}, {0.065f, -0.01f, 0.024f}, {0.92f, 0.9f, 0.84f}, Material::Plain, false); // wrapper
    });
    make(Prop::FoodBox, [&](MeshBuilder& mb) {
        mb.box({-0.055f, -0.05f, -0.05f}, {0.055f, 0.04f, 0.05f}, white, Material::Plain, false);
        mb.box({-0.056f, 0.0f, -0.051f}, {0.056f, 0.012f, 0.051f}, {0.7f, 0.08f, 0.06f}, Material::Plain, true);
        mb.box({-0.04f, 0.04f, -0.035f}, {0.04f, 0.055f, 0.035f}, {0.86f, 0.62f, 0.3f}, Material::Plain, true); // noodles
    });
    make(Prop::Cigarette, [&](MeshBuilder& mb) {
        // Along +Y (stickInFist), tip glowing.
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.0042f, 0.065f, {0.95f, 0.94f, 0.9f}, Material::Plain, 6);
        mb.cylinder({0.0f, -0.022f, 0.0f}, 0.0044f, 0.022f, {0.8f, 0.52f, 0.25f}, Material::Plain, 6); // filter
        mb.cylinder({0.0f, 0.065f, 0.0f}, 0.0045f, 0.006f, {1.0f, 0.35f, 0.05f}, Material::Emissive, 6);
    });
    make(Prop::Hammer, [&](MeshBuilder& mb) {
        mb.cylinder({0.0f, -0.05f, 0.0f}, 0.014f, 0.32f, wood, Material::Plain, 8);
        mb.box({-0.018f, 0.25f, -0.06f}, {0.018f, 0.29f, 0.07f}, steel, Material::Metal, false);
    });
    make(Prop::Frisbee, [&](MeshBuilder& mb) {
        mb.cylinder({0.0f, -0.01f, 0.0f}, 0.13f, 0.022f, {0.95f, 0.55f, 0.08f}, Material::Plain, 20);
    });
    make(Prop::Football, [&](MeshBuilder& mb) {
        mb.ellipsoid({0.0f, 0.06f, 0.0f}, {0.058f, 0.14f, 0.058f}, {0.42f, 0.22f, 0.12f}, Material::Plain, 12, 8);
    });
    make(Prop::TrafficWand, [&](MeshBuilder& mb) {
        mb.cylinder({0.0f, -0.05f, 0.0f}, 0.018f, 0.12f, black, Material::Plain, 8);
        mb.cylinder({0.0f, 0.07f, 0.0f}, 0.022f, 0.34f, {1.0f, 0.42f, 0.05f}, Material::Emissive, 10);
    });
    make(Prop::ShoppingBag, [&](MeshBuilder& mb) {
        // Hanging from the hand at the origin.
        const glm::vec3 paper{0.66f, 0.5f, 0.32f};
        mb.box({-0.16f, -0.42f, -0.07f}, {0.16f, -0.08f, 0.07f}, paper, Material::Plain, false);
        mb.box({-0.07f, -0.09f, -0.008f}, {-0.055f, 0.0f, 0.008f}, paper * 0.8f, Material::Plain);
        mb.box({0.055f, -0.09f, -0.008f}, {0.07f, 0.0f, 0.008f}, paper * 0.8f, Material::Plain);
        mb.box({-0.07f, -0.01f, -0.008f}, {0.07f, 0.005f, 0.008f}, paper * 0.8f, Material::Plain);
        mb.box({-0.161f, -0.3f, -0.071f}, {0.161f, -0.22f, 0.071f}, {0.12f, 0.32f, 0.2f}, Material::Plain, false); // logo band
    });
    make(Prop::Suitcase, [&](MeshBuilder& mb) {
        // Its long side along X (the way they walk), hanging from the handle.
        mb.box({-0.32f, -0.56f, -0.09f}, {0.32f, -0.07f, 0.09f}, {0.13f, 0.17f, 0.24f}, Material::Plain, false);
        mb.box({-0.07f, -0.075f, -0.015f}, {0.07f, -0.0f, 0.015f}, black, Material::Plain);
        mb.box({-0.33f, -0.57f, -0.02f}, {0.33f, -0.54f, 0.02f}, black, Material::Plain);
    });
    // An open umbrella, the handle at the origin and the shaft up +Y: eight ribs, the cloth
    // sagging a little between them, a tip and a crook handle.
    auto umbrella = [&](MeshBuilder& mb, glm::vec3 cloth) {
        constexpr int kRibs = 8;
        constexpr float kPi2 = 6.2831853f;
        const glm::vec3 apex{0.0f, 0.97f, 0.0f};
        mb.cylinder({0.0f, -0.02f, 0.0f}, 0.007f, 1.03f, steel * 0.6f, Material::Metal, 6);   // shaft and tip
        mb.cylinder({0.0f, -0.11f, 0.0f}, 0.016f, 0.11f, black, Material::Plain, 8);           // the grip
        mb.box({-0.006f, -0.135f, -0.05f}, {0.006f, -0.11f, 0.0f}, black, Material::Plain);    // its crook
        for (int i = 0; i < kRibs; ++i) {
            const float a0 = kPi2 * float(i) / kRibs, a1 = kPi2 * float(i + 1) / kRibs, am = (a0 + a1) * 0.5f;
            auto rim = [&](float a, float r, float y) { return glm::vec3(std::sin(a) * r, y, std::cos(a) * r); };
            // Rib tips at 0.53 m out, the cloth between them sagging in and down a touch.
            const glm::vec3 mid0 = rim(a0, 0.3f, 0.9f), mid1 = rim(a1, 0.3f, 0.9f), midS = rim(am, 0.29f, 0.885f);
            const glm::vec3 tip0 = rim(a0, 0.53f, 0.74f), tip1 = rim(a1, 0.53f, 0.74f), tipS = rim(am, 0.5f, 0.735f);
            const glm::vec3 shade = cloth * (i % 2 ? 0.92f : 1.0f);
            for (bool under : {false, true}) {
                auto tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
                    if (under)
                        mb.triangle(a, c, b, shade * 0.55f, Material::Plain);
                    else
                        mb.triangle(a, b, c, shade, Material::Plain);
                };
                tri(apex, mid0, midS);
                tri(apex, midS, mid1);
                tri(mid0, tip0, tipS);
                tri(mid0, tipS, midS);
                tri(midS, tipS, tip1);
                tri(midS, tip1, mid1);
            }
            // The rib under the cloth, and its little cap at the tip.
            mb.box(tip0 - glm::vec3(0.006f), tip0 + glm::vec3(0.006f, 0.012f, 0.006f), steel * 0.5f, Material::Metal);
        }
    };
    make(Prop::Umbrella, [&](MeshBuilder& mb) { umbrella(mb, black * 3.0f); });
    {
        const glm::vec3 cloths[5] = {{0.03f, 0.03f, 0.035f}, {0.06f, 0.09f, 0.2f}, {0.45f, 0.06f, 0.07f}, {0.12f, 0.2f, 0.12f}, {0.55f, 0.48f, 0.36f}};
        for (int k = 0; k < 5; ++k) {
            MeshBuilder mb;
            umbrella(mb, cloths[k]);
            m_umbrellas[k] = upload(mb.data());
        }
    }
    make(Prop::Box, [&](MeshBuilder& mb) {
        // A cardboard box centred between the hands.
        mb.box({-0.24f, -0.17f, -0.18f}, {0.24f, 0.17f, 0.18f}, {0.62f, 0.46f, 0.28f}, Material::Plain, false);
        mb.box({-0.241f, 0.13f, -0.03f}, {0.241f, 0.171f, 0.03f}, {0.75f, 0.68f, 0.5f}, Material::Plain, false); // tape
    });
    // Street food from the vendors (origin at the grip).
    make(Prop::Paleta, [&](MeshBuilder& mb) {
        // A mango paleta dusted with chile, on a wooden stick (up along +Y).
        mb.box({-0.003f, -0.03f, -0.0015f}, {0.003f, 0.03f, 0.0015f}, {0.82f, 0.7f, 0.5f}, Material::Plain, false);
        mb.box({-0.024f, 0.03f, -0.011f}, {0.024f, 0.115f, 0.011f}, {0.98f, 0.62f, 0.12f}, Material::Plain, false);
        mb.box({-0.0245f, 0.07f, -0.0115f}, {0.0245f, 0.115f, 0.0115f}, {0.75f, 0.18f, 0.08f}, Material::Plain, false); // chile
    });
    make(Prop::Elote, [&](MeshBuilder& mb) {
        // A foam cup of esquites, cheese and chile on top, a plastic spoon standing in it.
        mb.cylinder({0.0f, -0.05f, 0.0f}, 0.043f, 0.1f, white, Material::Plain, 16);
        mb.cylinder({0.0f, 0.048f, 0.0f}, 0.041f, 0.012f, {0.96f, 0.86f, 0.42f}, Material::Plain, 16);
        mb.cylinder({0.012f, 0.058f, 0.006f}, 0.018f, 0.004f, {0.85f, 0.22f, 0.1f}, Material::Plain, 8); // chile
        mb.box({-0.004f, 0.05f, -0.015f}, {0.004f, 0.13f, -0.008f}, white, Material::Plain, false);       // spoon
    });
    make(Prop::HotDog, [&](MeshBuilder& mb) {
        // Poppy seed bun along X, the dog, a pickle spear and tomato on top, in its paper.
        const glm::vec3 bun{0.84f, 0.6f, 0.3f};
        mb.box({-0.075f, -0.02f, -0.025f}, {0.075f, 0.012f, -0.006f}, bun, Material::Plain, false);
        mb.box({-0.075f, -0.02f, 0.006f}, {0.075f, 0.012f, 0.025f}, bun, Material::Plain, false);
        mb.box({-0.09f, -0.004f, -0.009f}, {0.09f, 0.02f, 0.009f}, {0.62f, 0.25f, 0.15f}, Material::Plain, false);
        mb.box({-0.06f, 0.018f, -0.006f}, {0.04f, 0.026f, 0.003f}, {0.3f, 0.55f, 0.2f}, Material::Plain, false);  // pickle
        mb.box({0.042f, 0.018f, -0.008f}, {0.07f, 0.03f, 0.008f}, {0.8f, 0.12f, 0.08f}, Material::Plain, false);  // tomato
        mb.box({-0.065f, 0.02f, 0.003f}, {0.06f, 0.026f, 0.009f}, {0.95f, 0.78f, 0.1f}, Material::Plain, false);  // mustard
        mb.box({-0.07f, -0.03f, -0.03f}, {0.07f, -0.005f, 0.03f}, {0.93f, 0.92f, 0.88f}, Material::Plain, false); // paper
    });
    make(Prop::IceCream, [&](MeshBuilder& mb) {
        // A taco-shaped ice cream bar: a wafer shell, vanilla, a chocolate cap.
        mb.box({-0.003f, -0.035f, -0.015f}, {0.003f, 0.0f, 0.015f}, {0.93f, 0.92f, 0.88f}, Material::Plain, false); // wrapper end
        mb.ellipsoid({0.0f, 0.06f, 0.0f}, {0.018f, 0.065f, 0.045f}, {0.78f, 0.56f, 0.28f}, Material::Plain, 10, 8);
        mb.ellipsoid({0.0f, 0.085f, 0.0f}, {0.02f, 0.04f, 0.04f}, {0.3f, 0.17f, 0.08f}, Material::Plain, 10, 6);
    });
    make(Prop::Magazine, [&](MeshBuilder& mb) {
        // A StreetWiser held by its edge: cover on +Z, a bright masthead.
        mb.box({-0.105f, -0.14f, -0.003f}, {0.105f, 0.14f, 0.003f}, {0.9f, 0.88f, 0.82f}, Material::Plain, false);
        mb.box({-0.105f, 0.08f, 0.003f}, {0.105f, 0.14f, 0.004f}, {0.85f, 0.12f, 0.1f}, Material::Plain, true);
        mb.box({-0.09f, -0.12f, 0.003f}, {0.09f, 0.06f, 0.004f}, {0.25f, 0.4f, 0.55f}, Material::Plain, true);
    });
    // The news crews' gear (city/NewsCrews.cpp).
    make(Prop::Microphone, [&](MeshBuilder& mb) {
        // A hand mic up along +Y: the black handle, the grey ball, the station's square flag.
        mb.cylinder({0.0f, -0.09f, 0.0f}, 0.016f, 0.19f, black, Material::Plain, 10);
        mb.ellipsoid({0.0f, 0.125f, 0.0f}, {0.03f, 0.033f, 0.03f}, {0.32f, 0.33f, 0.35f}, Material::Metal, 12, 8);
        mb.box({-0.032f, 0.03f, -0.032f}, {0.032f, 0.08f, 0.032f}, {0.05f, 0.12f, 0.42f}, Material::Plain, false);
        mb.box({-0.033f, 0.045f, -0.033f}, {0.033f, 0.062f, 0.033f}, white, Material::Plain, false);
    });
    make(Prop::NewsCamera, [&](MeshBuilder& mb) {
        // A shoulder-mount camera hanging from its top handle (the origin), lens along +Z:
        // the body, the lens and its hood, the viewfinder out on the left, the V-mount battery at
        // the back, the shoulder pad underneath, a small LED light and the shotgun mic on top.
        const glm::vec3 grey{0.16f, 0.16f, 0.17f};
        mb.box({-0.065f, -0.26f, -0.2f}, {0.065f, -0.06f, 0.16f}, grey, Material::Plain, false);
        mb.box({-0.07f, -0.24f, -0.31f}, {0.07f, -0.08f, -0.2f}, black, Material::Plain, false);     // battery
        mb.box({-0.05f, -0.3f, -0.12f}, {0.05f, -0.26f, 0.1f}, black, Material::Plain, false);       // shoulder pad
        mb.box({-0.012f, -0.06f, -0.12f}, {0.012f, 0.0f, -0.08f}, black, Material::Plain, false);   // handle posts
        mb.box({-0.012f, -0.06f, 0.06f}, {0.012f, 0.0f, 0.1f}, black, Material::Plain, false);
        mb.box({-0.014f, -0.005f, -0.12f}, {0.014f, 0.015f, 0.1f}, black, Material::Plain, false);  // the handle
        mb.loft({{{0.0f, -0.16f, 0.16f}, 0.05f, 0.05f, black}, {{0.0f, -0.16f, 0.36f}, 0.045f, 0.045f, black},
                 {{0.0f, -0.16f, 0.42f}, 0.065f, 0.055f, black}},
                glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 12, Material::Plain);
        mb.ellipsoid({0.0f, -0.16f, 0.415f}, {0.04f, 0.04f, 0.008f}, {0.05f, 0.08f, 0.12f}, Material::CarGlass, 10, 6);
        mb.box({0.065f, -0.12f, 0.08f}, {0.1f, -0.07f, 0.2f}, black, Material::Plain, false);       // viewfinder (left)
        mb.box({-0.03f, 0.0f, 0.1f}, {0.03f, 0.04f, 0.14f}, {0.2f, 0.2f, 0.2f}, Material::Plain, false);  // LED light
        mb.box({-0.028f, 0.005f, 0.141f}, {0.028f, 0.035f, 0.143f}, {1.0f, 0.97f, 0.9f}, Material::Plain, false);
        mb.loft({{{-0.05f, -0.03f, 0.0f}, 0.011f, 0.011f, black}, {{-0.05f, -0.03f, 0.24f}, 0.011f, 0.011f, black}},
                glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 8, Material::Plain);                       // shotgun mic
        mb.box({0.066f, -0.2f, -0.15f}, {0.067f, -0.1f, -0.02f}, {0.05f, 0.12f, 0.42f}, Material::Plain, false); // station sticker
    });
    make(Prop::StopPaddle, [&](MeshBuilder& mb) {
        // A school crossing guard's STOP paddle, upright from the fist (origin): a
        // grey handle and pole, then an 18-inch red octagon, white rim and lettering,
        // facing +Z (retro-reflective, but not lit: nothing glows in daylight).
        const glm::vec3 grey{0.55f, 0.56f, 0.58f};
        mb.cylinder({0.0f, -0.1f, 0.0f}, 0.016f, 0.62f, grey, Material::Metal, 10);
        mb.cylinder({0.0f, -0.1f, 0.0f}, 0.019f, 0.14f, black, Material::Plain, 10); // the grip
        const auto octagon = [&](float r, float depth, float z, glm::vec3 col) {
            const size_t first = mb.vertexCount();
            mb.cylinder({0.0f, 0.0f, 0.0f}, r, depth, col, Material::Plain, 8);
            // Upright cylinder -> a flat disc facing +Z, turned 22.5 degrees so the top edge is flat.
            const float a = 0.3927f;
            const glm::mat3 spin(glm::vec3(std::cos(a), 0.0f, std::sin(a)), glm::vec3(0, 1, 0), glm::vec3(-std::sin(a), 0.0f, std::cos(a)));
            const glm::mat3 face(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));
            mb.transformFrom(first, face * spin, {0.0f, 0.72f, z});
        };
        octagon(0.235f, 0.008f, 0.0f, white);                    // the white rim
        octagon(0.215f, 0.004f, 0.009f, {0.78f, 0.05f, 0.06f});  // the red face
        // "STOP": four white letters across the middle.
        for (int i = 0; i < 4; ++i) {
            const float x0 = -0.15f + float(i) * 0.078f;
            mb.box({x0, 0.675f, 0.0135f}, {x0 + 0.06f, 0.765f, 0.016f}, white, Material::Plain, true);
            mb.box({x0 + 0.014f, 0.69f, 0.0136f}, {x0 + 0.046f, 0.75f, 0.0165f}, {0.78f, 0.05f, 0.06f}, Material::Plain, true);
        }
    });
    make(Prop::Violin, [&](MeshBuilder& mb) {
        // From the chin (origin) along +Z to the scroll; the top faces +Y.
        const glm::vec3 varnish{0.5f, 0.22f, 0.07f};
        mb.ellipsoid({0.0f, 0.0f, 0.09f}, {0.1f, 0.035f, 0.1f}, varnish, Material::Plain, 14, 8);
        mb.ellipsoid({0.0f, 0.0f, 0.24f}, {0.085f, 0.033f, 0.085f}, varnish, Material::Plain, 14, 8);
        mb.box({-0.016f, 0.0f, 0.3f}, {0.016f, 0.03f, 0.55f}, black, Material::Plain, false); // neck
        mb.ellipsoid({0.0f, 0.02f, 0.57f}, {0.02f, 0.025f, 0.03f}, varnish, Material::Plain, 8, 6);
    });
    {
        MeshBuilder mb;
        mb.cylinder({0.0f, -0.12f, 0.0f}, 0.004f, 0.74f, {0.3f, 0.18f, 0.1f}, Material::Plain, 6);
        mb.box({-0.003f, -0.1f, 0.006f}, {0.003f, 0.6f, 0.01f}, {0.92f, 0.9f, 0.84f}, Material::Plain, false); // hair
        m_bow = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.cylinder({0.0f, -0.04f, 0.0f}, 0.008f, 0.4f, {0.85f, 0.75f, 0.55f}, Material::Plain, 6);
        m_sticks = upload(mb.data());
    }
    {
        // A unit handle along +Y (scaled to length and thickness when drawn).
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, wood, Material::Plain, 8);
        m_handle = upload(mb.data());
    }
    {
        MeshBuilder mb; // broom head at the origin, bristles down
        mb.box({-0.2f, 0.0f, -0.035f}, {0.2f, 0.05f, 0.035f}, {0.18f, 0.18f, 0.2f}, Material::Plain, false);
        mb.box({-0.2f, -0.09f, -0.04f}, {0.2f, 0.0f, 0.04f}, {0.62f, 0.5f, 0.24f}, Material::Plain, false);
        m_broomHead = upload(mb.data());
    }
    {
        MeshBuilder mb; // mop: a tangle of grey strands
        mb.ellipsoid({0.0f, -0.05f, 0.0f}, {0.16f, 0.07f, 0.16f}, {0.72f, 0.7f, 0.65f}, Material::Plain, 10, 6);
        m_mopHead = upload(mb.data());
    }
    {
        MeshBuilder mb; // rake: a fan of tines
        for (int i = -6; i <= 6; ++i) {
            const float a = float(i) * 0.09f;
            const glm::vec3 tip(std::sin(a) * 0.3f, -0.02f, std::cos(a) * 0.3f);
            mb.box({tip.x - 0.006f, -0.03f, tip.z * 0.2f}, {tip.x + 0.006f, 0.0f, tip.z}, {0.2f, 0.45f, 0.2f}, Material::Plain, false);
        }
        m_rakeHead = upload(mb.data());
    }
    {
        MeshBuilder mb; // hoe: a steel blade square to the handle on a bent neck
        mb.box({-0.08f, -0.13f, 0.09f}, {0.08f, 0.0f, 0.096f}, {0.32f, 0.31f, 0.3f}, Material::Metal, false);
        mb.box({-0.007f, -0.012f, -0.02f}, {0.007f, 0.006f, 0.095f}, {0.2f, 0.19f, 0.18f}, Material::Metal, false);
        m_hoeHead = upload(mb.data());
    }
    {
        // A snare on a stand and an upturned bucket beside it (the drummer's kit), standing on the ground.
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.62f, 0.0f}, 0.18f, 0.14f, {0.85f, 0.85f, 0.88f}, Material::Plain, 18);
        mb.cylinder({0.0f, 0.62f, 0.0f}, 0.185f, 0.03f, steel, Material::Metal, 18);
        mb.cylinder({0.0f, 0.73f, 0.0f}, 0.185f, 0.03f, steel, Material::Metal, 18);
        for (int i = 0; i < 3; ++i) {
            const float a = float(i) * 2.094f;
            const glm::vec3 foot(std::sin(a) * 0.22f, 0.0f, std::cos(a) * 0.22f);
            mb.box(glm::min(foot, glm::vec3(0, 0.6f, 0)) - glm::vec3(0.008f), glm::max(foot, glm::vec3(0, 0.6f, 0)) + glm::vec3(0.008f),
                   steel, Material::Metal, false);
        }
        mb.cylinder({0.46f, 0.0f, 0.1f}, 0.15f, 0.36f, {0.9f, 0.55f, 0.08f}, Material::Plain, 16); // bucket
        mb.cylinder({0.46f, 0.36f, 0.1f}, 0.155f, 0.012f, {0.2f, 0.2f, 0.2f}, Material::Plain, 16);
        m_drumKit = upload(mb.data());
    }
    {
        MeshBuilder mb; // a tip bucket with a few bills in it
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.13f, 0.24f, {0.85f, 0.86f, 0.88f}, Material::Plain, 14, true, false);
        mb.box({-0.08f, 0.2f, -0.03f}, {0.06f, 0.245f, 0.03f}, {0.45f, 0.62f, 0.4f}, Material::Plain, false);
        m_tipBucket = upload(mb.data());
    }
    {
        MeshBuilder mb; // an open violin case on the ground, lined in red velvet
        mb.box({-0.13f, 0.0f, -0.38f}, {0.13f, 0.08f, 0.38f}, black, Material::Plain, false);
        mb.box({-0.11f, 0.06f, -0.36f}, {0.11f, 0.081f, 0.36f}, {0.5f, 0.05f, 0.08f}, Material::Plain, false);
        mb.box({-0.13f, 0.08f, 0.36f}, {0.13f, 0.3f, 0.39f}, black, Material::Plain, false); // the lid, up
        mb.box({-0.05f, 0.082f, -0.1f}, {0.05f, 0.09f, 0.05f}, {0.45f, 0.62f, 0.4f}, Material::Plain, false); // bills
        m_violinCase = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.box({-1.0f, 0.0f, -1.0f}, {1.0f, 1.0f, 1.0f}, {0.5f, 0.06f, 0.06f}, Material::Plain, false);
        m_leash = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.7f, 0.7f, 0.72f}, Material::Plain, 10, 6);
        m_smoke = upload(mb.data());
    }
    // Dogs: three builds on the canid body (a golden, a black lab, a brown-and-white mutt).
    const glm::vec3 tints[3] = {{1.3f, 1.05f, 0.62f}, {0.24f, 0.23f, 0.23f}, {1.05f, 0.82f, 0.66f}};
    const float scales[3] = {1.0f, 1.05f, 0.82f};
    for (int i = 0; i < 3; ++i) {
        wildlife::AnimalLook look;
        look.species = wildlife::SpeciesId::Coyote;
        look.male = i != 2;
        look.scale = scales[i];
        look.tint = tints[i];
        look.seed = uint32_t(0xD06 + i);
        Dog d;
        d.skeleton = wildlife::AnimalSkeleton(look);
        d.full = wildlife::buildAnimalMesh(d.skeleton, true);
        d.light = wildlife::buildAnimalMesh(d.skeleton, false);
        m_dogs.push_back(std::move(d));
    }
}

AmbientView::~AmbientView() = default;

void AmbientView::draw(const PedestrianSystem& people, float blend, float time, const glm::vec3& viewPos,
                       const Frustum& view, std::vector<MeshInstance>& out)
{
    for (auto& kv : m_dogSlots)
        kv.second.seen = false;
    int dogsDetailed = 0;
    for (const auto& pp : people.people()) {
        const Pedestrian& p = *pp;
        if (p.hidden)
            continue;
        const float dist = glm::length(p.position - viewPos);
        if (dist > std::max(drawDistance, dogDistance))
            continue;
        Bounds bb;
        bb.include(p.position - glm::vec3(3.0f));
        bb.include(p.position + glm::vec3(3.0f, 4.0f, 3.0f));
        if (!view.intersects(bb))
            continue;
        auto bone = [&](int b) {
            const auto& prev = p.drawPreviousBones();
            const auto& now = p.drawBones();
            return BoneTransform{glm::mix(prev[size_t(b)].position, now[size_t(b)].position, blend),
                                 glm::slerp(prev[size_t(b)].rotation, now[size_t(b)].rotation, blend)};
        };
        const HumanoidRig& rig = people.rigOf(p);
        // The middle of each closed hand (anim::gripSocket), turned as the hand is.
        std::array<BoneTransform, redline::physics::BoneCount> core;
        for (int b = 0; b < redline::physics::BoneCount; ++b)
            core[size_t(b)] = bone(b);
        const redline::anim::DetailRig handRig = redline::anim::defaultDetailRig().scaled(rig.scale());
        std::array<BoneTransform, redline::anim::DetailCount> detail;
        redline::anim::detailTransforms(core, p.hands.pose(handRig), handRig, detail);
        auto handOf = [&](int fore, glm::quat& rot) {
            const BoneTransform g =
                redline::anim::gripSocket(detail, fore == ForeArmL ? redline::anim::Side::Left : redline::anim::Side::Right, handRig);
            rot = g.rotation;
            return g.position;
        };
        const BoneTransform head = bone(Head);
        const glm::vec3 mouth = head.position + head.rotation * glm::vec3(0.0f, 0.1f, 0.09f);
        const glm::vec3 eyes = head.position + head.rotation * glm::vec3(0.0f, 0.15f, 0.08f);
        const Prop held = PedestrianSystem::heldProp(p);
        const bool activityProp = p.activity != Activity::None && held == motion::activityInfo(p.activity).prop;
        const bool left = activityProp && motion::mirrored(p.activity, uint32_t(p.seed));
        glm::quat rR, rL;
        const glm::vec3 handR = handOf(ForeArmR, rR), handL = handOf(ForeArmL, rL);
        const glm::vec3 hand = left ? handL : handR;
        const glm::quat hrot = left ? rL : rR;
        const glm::vec3 otherHand = left ? handR : handL;
        const glm::quat orot = left ? rR : rL;
        const glm::vec3 fwd(std::sin(p.yaw), 0.0f, std::cos(p.yaw));

        if (dist < drawDistance && held != Prop::None) {
            const Mesh* mesh = m_props[size_t(held)].get();
            switch (held) {
            case Prop::Phone: {
                // The screen toward their eyes; its top along the forearm.
                const glm::vec3 toEyes = eyes - hand;
                const glm::vec3 along = hrot * glm::vec3(0.0f, -1.0f, 0.0f);
                out.push_back({mesh, basisZ(toEyes, along), hand + hrot * glm::vec3(0.0f, 0.0f, 0.01f)});
                break;
            }
            case Prop::Cup: case Prop::Can: case Prop::Bottle: case Prop::BeerBag: case Prop::FoodBox: case Prop::Elote: {
                // Kept upright, tipped toward the mouth when it's raised to it.
                const float nearMouth = std::clamp(1.0f - (glm::length(mouth - hand) - 0.1f) / 0.18f, 0.0f, 1.0f);
                glm::vec3 toFace = mouth - hand;
                toFace.y = 0.0f;
                toFace = glm::length(toFace) > 1e-3f ? glm::normalize(toFace) : fwd;
                const glm::vec3 axis = glm::normalize(glm::mix(glm::vec3(0, 1, 0), toFace + glm::vec3(0, 0.25f, 0), nearMouth * 0.85f));
                const glm::vec3 at = held == Prop::FoodBox ? otherHand + glm::vec3(0, 0.05f, 0) : hand + hrot * glm::vec3(0.0f, 0.0f, 0.03f);
                out.push_back({mesh, basisY(axis, hrot * glm::vec3(1, 0, 0)), at});
                break;
            }
            case Prop::Cigarette: case Prop::Hammer: case Prop::Frisbee: case Prop::Football: case Prop::Sandwich:
            case Prop::Paleta: case Prop::HotDog: case Prop::IceCream: case Prop::Magazine: {
                glm::mat3 m = stickInFist(hrot);
                glm::vec3 at = hand;
                if (held == Prop::Cigarette)
                    at = hand + hrot * glm::vec3(0.0f, -0.02f, 0.03f);
                if (held == Prop::Frisbee || held == Prop::Sandwich || held == Prop::HotDog || held == Prop::Magazine)
                    m = glm::mat3_cast(hrot);
                out.push_back({mesh, m, at});
                if (held == Prop::Cigarette && dist < 30.0f) {
                    // A thin wisp from the tip.
                    const glm::vec3 tip = at + m * glm::vec3(0.0f, 0.068f, 0.0f);
                    for (int i = 0; i < 4; ++i) {
                        const float age = std::fmod(time * 0.45f + float(i) * 0.25f + float(p.id % 13u) * 0.07f, 1.0f);
                        const glm::vec3 at2 = tip + glm::vec3(std::sin(age * 5.0f + float(i)) * 0.04f * age, age * 0.45f,
                                                              std::cos(age * 4.0f + float(i)) * 0.04f * age);
                        const float size = 0.02f + age * 0.09f;
                        out.push_back({m_smoke.get(), glm::mat3(size), at2, glm::vec4(0.22f * (1.0f - age), 0, 0, 288)});
                    }
                }
                break;
            }
            case Prop::TrafficWand:
                out.push_back({mesh, stickInFist(rR), handR});
                out.push_back({mesh, stickInFist(rL), handL});
                break;
            case Prop::DrumSticks: {
                out.push_back({m_sticks.get(), stickInFist(rR), handR});
                out.push_back({m_sticks.get(), stickInFist(rL), handL});
                // The kit in front of them, at their feet.
                out.push_back({m_drumKit.get(), yawMat(p.yaw), p.position + fwd * 0.42f});
                if (!p.stationed) // (a band on a stage isn't playing for tips)
                    out.push_back({m_tipBucket.get(), glm::mat3(1.0f), p.position + fwd * 1.25f + glm::vec3(fwd.z, 0, -fwd.x) * 0.5f});
                break;
            }
            case Prop::Violin: {
                // Under the chin at the left shoulder, the neck out to the left hand; the bow in the right.
                const glm::vec3 chin = head.position + head.rotation * glm::vec3(0.06f, 0.0f, 0.06f);
                out.push_back({mesh, basisZ(handL - chin, glm::vec3(0, 1, 0)), chin});
                out.push_back({m_bow.get(), stickInFist(rR), handR});
                if (!p.stationed)
                    out.push_back({m_violinCase.get(), yawMat(p.yaw + 0.3f), p.position + fwd * 1.2f});
                break;
            }
            case Prop::Broom: case Prop::Mop: case Prop::Rake: case Prop::Squeegee: {
                // The handle through both hands, on down to the ground (the squeegee: up to the window).
                const glm::vec3 top = handR.y > handL.y ? handR : handL, low = handR.y > handL.y ? handL : handR;
                glm::vec3 dir = low - top;
                if (glm::length(dir) < 0.05f)
                    dir = glm::vec3(0, -1, 0);
                dir = glm::normalize(dir);
                if (held == Prop::Squeegee) {
                    const glm::vec3 up = glm::normalize(top - p.position + glm::vec3(0, 0.6f, 0) + fwd * 0.4f);
                    const glm::vec3 end = top + up * 0.35f;
                    out.push_back({m_handle.get(), spanY(top - up * 0.1f, end, 0.013f), top - up * 0.1f});
                    out.push_back({m_broomHead.get(), basisY(-up, glm::cross(up, fwd)) * glm::mat3(0.7f, 0, 0, 0, 0.5f, 0, 0, 0, 0.4f), end});
                    break;
                }
                if (dir.y > -0.25f)
                    dir = glm::normalize(dir + glm::vec3(0, -0.6f, 0));
                const float ground = p.position.y + 0.02f;
                const float run = std::clamp((low.y - ground) / std::max(-dir.y, 0.2f), 0.1f, 1.6f);
                const glm::vec3 start = top - dir * 0.15f, end = low + dir * run;
                out.push_back({m_handle.get(), spanY(start, end, 0.014f), start});
                const glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f));
                const Mesh* headMesh = held == Prop::Mop ? m_mopHead.get() : held == Prop::Rake ? (p.carry == Prop::Hoe ? m_hoeHead : m_rakeHead).get() : m_broomHead.get();
                glm::mat3 m = basisY(glm::vec3(0, 1, 0), side);
                if (held == Prop::Rake)
                    m = basisY(glm::vec3(0, 1, 0), side) * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1));
                out.push_back({headMesh, m, end});
                break;
            }
            case Prop::Hoe: {
                // Stood beside them, the blade on the ground.
                const glm::vec3 foot{handR.x + fwd.x * 0.06f, p.position.y, handR.z + fwd.z * 0.06f};
                const glm::vec3 up = glm::normalize(handR - foot), end = foot + up * 1.45f;
                out.push_back({m_handle.get(), spanY(foot, end, 0.014f), foot});
                out.push_back({m_hoeHead.get(), basisY(up, glm::cross(up, fwd)), foot + up * 0.03f});
                break;
            }
            case Prop::Microphone: {
                // Held up under the chin, the ball toward the mouth.
                glm::vec3 up = mouth - hand;
                if (glm::length(up) < 0.05f)
                    up = glm::vec3(0, 1, 0);
                out.push_back({mesh, basisY(glm::normalize(glm::mix(glm::normalize(up), glm::vec3(0, 1, 0), 0.3f)), hrot * glm::vec3(1, 0, 0)), hand});
                break;
            }
            case Prop::NewsCamera: {
                if (p.activity == Activity::ShootVideo) {
                    // Up on the right shoulder, the lens the way the head looks, the eyepiece at the right eye.
                    const BoneTransform sh = bone(UpperArmR);
                    glm::vec3 look = head.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
                    look.y = std::clamp(look.y, -0.3f, 0.2f);
                    look = glm::length(look) > 1e-3f ? glm::normalize(look) : fwd;
                    const glm::vec3 at = sh.position + glm::vec3(0.0f, 0.3f, 0.0f) + look * 0.02f;
                    out.push_back({mesh, basisZ(look, glm::vec3(0, 1, 0)), at});
                } else {
                    // Carried at the side by the top handle.
                    out.push_back({mesh, basisZ(fwd, glm::vec3(0, 1, 0)), hand});
                }
                break;
            }
            case Prop::StopPaddle:
                // Held upright, the sign facing the way they face (toward the street).
                out.push_back({mesh, basisZ(fwd, glm::vec3(0, 1, 0)), hand});
                break;
            case Prop::ShoppingBag: case Prop::Suitcase: {
                const glm::vec3 h = (p.carry == held && activityProp == false && p.activity != Activity::None) ? otherHand : handR;
                out.push_back({mesh, yawMat(p.yaw + 1.5708f), h});
                break;
            }
            case Prop::Umbrella: {
                // Upright over their head whatever the wrist does, leaning a touch into the
                // way they walk (and into the wind of it); a bag in the other hand.
                const Mesh* u = m_umbrellas[(p.seed >> 41) % 5].get();
                const glm::vec3 up = glm::normalize(glm::vec3(0, 1, 0) + fwd * (0.08f + 0.05f * std::min(p.loco.speed, 1.6f)));
                out.push_back({u ? u : mesh, basisY(up, glm::cross(up, fwd)), handR + glm::vec3(0.0f, 0.04f, 0.0f)});
                if (p.carry == Prop::ShoppingBag && PedestrianSystem::onFootCarry(p))
                    out.push_back({m_props[size_t(Prop::ShoppingBag)].get(), yawMat(p.yaw + 1.5708f), handL});
                break;
            }
            case Prop::Box: {
                const glm::vec3 mid = (handR + handL) * 0.5f + fwd * 0.12f + glm::vec3(0, 0.08f, 0);
                out.push_back({mesh, yawMat(p.yaw), mid});
                break;
            }
            default:
                break;
            }
            // A bag in the other hand while they text or sip.
            if (activityProp && (p.carry == Prop::ShoppingBag) && PedestrianSystem::onFootCarry(p))
                out.push_back({m_props[size_t(Prop::ShoppingBag)].get(), yawMat(p.yaw + 1.5708f), otherHand});
            (void)orot;
        }

        // Their dog, on a lead.
        if (p.dog && dist < dogDistance && !m_dogs.empty()) {
            const Dog& dog = m_dogs[size_t(p.dogBuild) % m_dogs.size()];
            wildlife::AnimalMotion m;
            m.phase = p.dogPhase;
            m.speed = p.dogSpeed;
            m.time = time + float(p.id);
            m.graze = p.dogSpeed < 0.3f ? 0.6f + 0.3f * std::sin(time * 0.7f + float(p.id)) : 0.15f;
            m.alert = 0.1f;
            m.tailUp = 0.7f;
            wildlife::AnimalPose pose;
            wildlife::animate(dog.skeleton, m, pose);
            wildlife::AnimalBones bones;
            wildlife::poseToWorld(dog.skeleton, pose, p.dogPos, glm::angleAxis(p.dogYaw, glm::vec3(0, 1, 0)), bones);
            const bool detailed = dist < 25.0f && dogsDetailed < 4;
            dogsDetailed += detailed ? 1 : 0;
            const SkinnedMeshData& skin = detailed ? dog.full : dog.light;
            DogSlot& slot = m_dogSlots[p.id];
            slot.seen = true;
            if (!slot.mesh || slot.detailed != detailed) {
                slot.mesh = std::make_unique<Mesh>(skin.bindPose, MeshUsage::Dynamic);
                slot.detailed = detailed;
            }
            const glm::vec3 anchor = bones[wildlife::Chest].position;
            wildlife::animalSkinMatrices(dog.skeleton, bones, anchor, m_bones);
            Bounds bounds;
            skinVertices(skin, m_bones, m_vertices, bounds);
            slot.mesh->updateVertices(m_vertices, bounds);
            out.push_back({slot.mesh.get(), glm::mat3(1.0f), anchor});
            // The lead: from the hand that's free to the dog's collar, sagging a little.
            const glm::vec3 from = (activityProp && !left) ? handL : handR;
            const glm::vec3 collar = bones[wildlife::Neck].position;
            const glm::vec3 mid = (from + collar) * 0.5f - glm::vec3(0.0f, 0.12f, 0.0f);
            for (const auto& seg : {std::pair<glm::vec3, glm::vec3>{from, mid}, {mid, collar}}) {
                const glm::vec3 d = seg.second - seg.first;
                if (glm::length(d) < 1e-3f)
                    continue;
                const glm::mat3 b = basisZ(d, glm::vec3(0, 1, 0));
                out.push_back({m_leash.get(), glm::mat3(b[0] * 0.006f, b[1] * 0.006f, b[2] * (glm::length(d) * 0.5f)),
                               (seg.first + seg.second) * 0.5f});
            }
        }
    }
    for (auto it = m_dogSlots.begin(); it != m_dogSlots.end();)
        it = it->second.seen ? std::next(it) : m_dogSlots.erase(it);

    // Things dropped in a panic.
    for (const PedestrianSystem::DroppedProp& d : people.dropped()) {
        if (glm::length(d.position - viewPos) > drawDistance)
            continue;
        const Mesh* mesh = m_props[size_t(d.prop)].get();
        if (!mesh)
            continue;
        const glm::mat3 m = yawMat(d.yaw) * glm::mat3_cast(glm::angleAxis(d.tilt, glm::vec3(1, 0, 0)));
        out.push_back({mesh, m, d.position});
    }
}

} // namespace sandbox
