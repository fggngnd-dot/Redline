#include "HelicopterModel.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::heli {

using redline::Material;
using redline::MeshBuilder;

namespace {

const glm::vec3 kWhite{0.82f, 0.83f, 0.84f}, kBlue{0.03f, 0.1f, 0.34f}, kBlack{0.02f, 0.02f, 0.022f}, kAlloy{0.55f, 0.56f, 0.58f};
const glm::vec3 X{1, 0, 0}, Y{0, 1, 0};

// A round bar between two points.
void bar(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& c, Material m)
{
    const glm::vec3 d = glm::normalize(b - a);
    const glm::vec3 side = glm::normalize(glm::cross(std::abs(d.y) > 0.9f ? X : Y, d));
    mb.loft({{a, r, r, c}, {b, r, r, c}}, glm::cross(d, side), side, 10, m);
}

// A flat fin standing in the Z/Y plane: its corners as (z, y), counter-clockwise seen from +X.
void fin(MeshBuilder& mb, const std::array<glm::vec2, 4>& zy, float half, const glm::vec3& c)
{
    auto at = [&](int i, float x) { return glm::vec3(x, zy[size_t(i)].y, zy[size_t(i)].x); };
    mb.quad(at(0, half), at(1, half), at(2, half), at(3, half), c, Material::Paint);
    mb.quad(at(3, -half), at(2, -half), at(1, -half), at(0, -half), c, Material::Paint);
    for (int i = 0; i < 4; ++i) {
        const int n = (i + 1) % 4;
        mb.quad(at(n, half), at(i, half), at(i, -half), at(n, -half), c, Material::Paint);
    }
}

} // namespace

namespace {
redline::MeshData build(bool army, const glm::vec3* paint, const glm::vec3* trim, const glm::vec3* stripe);
}

redline::MeshData body(bool army) { return build(army, nullptr, nullptr, nullptr); }
redline::MeshData newsBody(const glm::vec3& paint, const glm::vec3& trim, const glm::vec3& stripe) { return build(false, &paint, &trim, &stripe); }

namespace {
redline::MeshData build(bool army, const glm::vec3* paint, const glm::vec3* trim, const glm::vec3* stripe)
{
    MeshBuilder mb;
    const bool news = paint != nullptr;
    // The Guard's: olive drab over a darker belly and tail, no checkers. The news: the station's.
    const glm::vec3 kWhite = news ? *paint : army ? glm::vec3(0.24f, 0.26f, 0.13f) : heli::kWhite;
    const glm::vec3 kBlue = news ? *trim : army ? glm::vec3(0.11f, 0.12f, 0.065f) : heli::kBlue;
    // The cabin and tail boom, nose to tail.
    mb.loft({{{0, -0.42f, 2.62f}, 0.1f, 0.08f, kWhite},
             {{0, -0.4f, 2.45f}, 0.42f, 0.3f, kWhite},
             {{0, -0.3f, 2.0f}, 0.72f, 0.55f, kWhite},
             {{0, -0.16f, 1.3f}, 0.9f, 0.78f, kWhite},
             {{0, -0.06f, 0.4f}, 0.97f, 0.92f, kWhite},
             {{0, -0.04f, -0.6f}, 0.95f, 0.93f, kWhite},
             {{0, 0.04f, -1.4f}, 0.78f, 0.78f, kWhite},
             {{0, 0.2f, -2.1f}, 0.46f, 0.5f, kWhite},
             {{0, 0.3f, -2.7f}, 0.25f, 0.28f, kBlue},
             {{0, 0.4f, -4.6f}, 0.185f, 0.2f, kBlue},
             {{0, 0.5f, -6.95f}, 0.12f, 0.13f, kBlue},
             {{0, 0.5f, -7.1f}, 0.03f, 0.04f, kBlue}},
            X, Y, 28, Material::Paint);
    // A blue belly.
    mb.loft({{{0, -0.62f, 2.3f}, 0.3f, 0.12f, kBlue},
             {{0, -0.66f, 1.6f}, 0.68f, 0.32f, kBlue},
             {{0, -0.66f, 0.3f}, 0.8f, 0.36f, kBlue},
             {{0, -0.6f, -0.9f}, 0.74f, 0.35f, kBlue},
             {{0, -0.36f, -1.8f}, 0.42f, 0.24f, kBlue}},
            X, Y, 24, Material::Paint);
    // The bubble and the door windows, standing just proud of the skin.
    mb.ellipsoid({0, 0.06f, 1.42f}, {0.83f, 0.62f, 0.93f}, kBlack, Material::CarGlass, 28, 16);
    mb.box({-0.025f, -0.25f, 1.4f}, {0.025f, 0.705f, 1.5f}, kWhite, Material::Paint, false);
    for (float s : {-1.0f, 1.0f}) {
        mb.ellipsoid({s * 0.6f, 0.2f, 0.42f}, {0.39f, 0.4f, 0.42f}, kBlack, Material::CarGlass, 16, 12);
        mb.ellipsoid({s * 0.58f, 0.2f, -0.52f}, {0.39f, 0.38f, 0.4f}, kBlack, Material::CarGlass, 16, 12);
        mb.box({s * 0.94f - 0.03f, -0.4f, -0.08f}, {s * 0.94f + 0.03f, 0.35f, -0.02f}, kWhite, Material::Paint, false);
        mb.box({s * 0.97f - 0.02f, -0.14f, 0.0f}, {s * 0.97f + 0.02f, -0.11f, 0.14f}, kAlloy, Material::Metal, false);
    }
    // The engine deck, intakes, exhaust and the mast.
    mb.loft({{{0, 0.92f, 0.75f}, 0.2f, 0.1f, kWhite},
             {{0, 0.98f, 0.35f}, 0.46f, 0.3f, kWhite},
             {{0, 1.0f, -0.6f}, 0.5f, 0.34f, kWhite},
             {{0, 0.84f, -1.5f}, 0.36f, 0.3f, kWhite},
             {{0, 0.62f, -2.1f}, 0.12f, 0.1f, kWhite}},
            X, Y, 22, Material::Paint);
    for (float s : {-1.0f, 1.0f})
        mb.box({s * 0.42f - 0.06f, 0.92f, -0.25f}, {s * 0.42f + 0.06f, 1.14f, 0.2f}, kBlack, Material::Plain, false);
    mb.loft({{{0.0f, 1.0f, -1.3f}, 0.13f, 0.13f, kAlloy}, {{0.0f, 1.12f, -1.75f}, 0.14f, 0.14f, kBlack}}, X, Y, 16, Material::Metal);
    mb.cylinder({0, 1.25f, 0}, 0.16f, 0.16f, kAlloy, Material::Metal, 16);
    mb.cylinder({0, 1.4f, 0}, 0.055f, 0.42f, kAlloy, Material::Metal, 12);
    // The tail: fins above and below, the stabiliser with its end plates, the tail rotor's gearbox.
    fin(mb, {{{-6.35f, 0.55f}, {-7.05f, 0.55f}, {-7.55f, 1.55f}, {-7.15f, 1.55f}}}, 0.035f, kWhite);
    fin(mb, {{{-6.95f, -0.2f}, {-7.2f, -0.2f}, {-7.05f, 0.45f}, {-6.45f, 0.45f}}}, 0.035f, kBlue);
    mb.box({-1.05f, 0.38f, -5.35f}, {1.05f, 0.43f, -4.95f}, kWhite, Material::Paint, false);
    for (float s : {-1.0f, 1.0f})
        mb.box({s * 1.06f - 0.02f, 0.18f, -5.5f}, {s * 1.06f + 0.02f, 0.72f, -4.9f}, kBlue, Material::Paint, false);
    mb.ellipsoid({-0.12f, 0.6f, -6.85f}, {0.18f, 0.1f, 0.13f}, kAlloy, Material::Metal, 14, 10);
    // Skids on their bowed cross tubes, with steps.
    for (float s : {-1.0f, 1.0f}) {
        const float x = s * 1.08f;
        bar(mb, {x, -1.45f, 1.55f}, {x, -1.45f, -1.6f}, 0.05f, kAlloy, Material::Metal);
        bar(mb, {x, -1.45f, 1.55f}, {x, -1.2f, 1.95f}, 0.045f, kAlloy, Material::Metal);
        for (float z : {0.95f, -1.0f}) {
            bar(mb, {s * 0.45f, -0.85f, z}, {s * 0.9f, -1.05f, z}, 0.04f, kAlloy, Material::Metal);
            bar(mb, {s * 0.9f, -1.05f, z}, {x, -1.45f, z}, 0.04f, kAlloy, Material::Metal);
        }
        mb.box({x - 0.1f, -1.4f, -0.1f}, {x + 0.1f, -1.37f, 0.5f}, kBlack, Material::Plain, false);
    }
    // The checkered band every Shy Town police car wears, along the boom.
    for (int i = 0; i < (army || news ? 0 : 8); ++i)
        for (int row = 0; row < 2; ++row) {
            const float z = -2.95f - float(i) * 0.16f, r = 0.245f - float(i) * 0.0055f;
            const float y = 0.315f + float(i) * 0.0085f + (row ? 0.0f : -0.075f);
            for (float s : {-1.0f, 1.0f})
                mb.box({s * r - 0.012f, y, z - 0.16f}, {s * r + 0.012f, y + 0.075f, z}, (i + row) % 2 ? kBlue : kWhite, Material::Paint, false);
        }
    if (news) {
        // The station's stripe down the cabin and boom, the big camera ball (a gyro-stabilised
        // gimbal about 40 cm across) on its mount under the chin, and a nose-mounted aerial.
        for (float s : {-1.0f, 1.0f}) {
            mb.box({s * 0.955f - 0.012f, -0.3f, -1.3f}, {s * 0.955f + 0.012f, -0.15f, 1.0f}, *stripe, Material::Paint, false);
            mb.box({s * 0.2f - 0.012f, 0.3f, -6.2f}, {s * 0.2f + 0.012f, 0.4f, -2.8f}, *stripe, Material::Paint, false);
        }
        mb.box({-0.08f, -0.95f, 1.9f}, {0.08f, -0.86f, 2.2f}, kBlack, Material::Metal, false);
        mb.cylinder({0.0f, -1.0f, 2.05f}, 0.07f, 0.1f, kBlack, Material::Metal, 10);
        mb.ellipsoid(kNewsCamera, {0.21f, 0.21f, 0.21f}, glm::vec3(0.88f, 0.88f, 0.86f), Material::Paint, 18, 12);
        mb.ellipsoid(kNewsCamera + glm::vec3(0.0f, -0.02f, 0.17f), {0.09f, 0.09f, 0.06f}, kBlack, Material::CarGlass, 12, 8);
        bar(mb, {0.0f, -0.9f, 2.3f}, {0.0f, -0.98f, 2.75f}, 0.01f, kBlack, Material::Plain);
        bar(mb, {0.0f, 0.75f, -2.0f}, {0.0f, 1.35f, -2.35f}, 0.008f, kBlack, Material::Plain);
        return mb.data();
    }
    // Under the nose: the camera ball and the searchlight's housing.
    mb.cylinder({0.32f, -0.98f, 1.75f}, 0.05f, 0.16f, kBlack, Material::Metal, 10);
    mb.ellipsoid({0.32f, -1.06f, 1.75f}, {0.17f, 0.17f, 0.17f}, kBlack, Material::CarGlass, 16, 12);
    mb.cylinder({0.0f, -1.0f, 1.5f}, 0.05f, 0.14f, kBlack, Material::Metal, 10);
    mb.ellipsoid({0.0f, -1.04f, 1.5f}, {0.16f, 0.16f, 0.2f}, kBlack, Material::Plain, 16, 12);
    bar(mb, {0.0f, 0.75f, -2.0f}, {0.0f, 1.35f, -2.35f}, 0.008f, kBlack, Material::Plain); // a whip aerial
    if (army) {
        // Stub wings with a rocket pod each, and a rifle on a pintle in each door.
        const glm::vec3 kGun{0.03f, 0.03f, 0.03f};
        for (float s : {-1.0f, 1.0f}) {
            mb.box({s * 0.9f - (s > 0 ? 0.0f : 0.75f), -0.32f, -0.35f}, {s * 0.9f + (s > 0 ? 0.75f : 0.0f), -0.26f, 0.15f}, kBlue, Material::Paint, false);
            mb.loft({{{s * 1.5f, -0.55f, 0.55f}, 0.04f, 0.04f, kBlue},
                     {{s * 1.5f, -0.55f, 0.4f}, 0.17f, 0.17f, kBlue},
                     {{s * 1.5f, -0.55f, -0.7f}, 0.17f, 0.17f, kBlue},
                     {{s * 1.5f, -0.55f, -0.8f}, 0.1f, 0.1f, kBlack}},
                    X, Y, 14, Material::Paint);
            bar(mb, {s * 1.5f, -0.35f, -0.1f}, {s * 1.5f, -0.28f, -0.1f}, 0.03f, kBlue, Material::Metal);
            bar(mb, {s * 0.98f, -0.3f, -0.1f}, {s * 1.08f, -0.05f, -0.1f}, 0.025f, kGun, Material::Metal);
            mb.box({s * 1.1f - 0.05f, -0.1f, -0.45f}, {s * 1.1f + 0.05f, 0.0f, 0.05f}, kGun, Material::Metal, false);
            bar(mb, {s * 1.1f, -0.05f, 0.05f}, {s * 1.1f, -0.05f, 0.75f}, 0.018f, kGun, Material::Metal);
        }
    }
    return mb.data();
}
} // namespace

redline::MeshData mainRotor(unsigned blades)
{
    MeshBuilder mb;
    mb.cylinder({0, -0.06f, 0}, 0.2f, 0.14f, kAlloy, Material::Metal, 16);
    mb.ellipsoid({0, 0.08f, 0}, {0.13f, 0.08f, 0.13f}, kBlack, Material::Plain, 14, 8);
    for (int i = 0; i < 3; ++i) {
        if (!(blades & (1u << i))) {
            // Torn off: a stub of the grip, bent.
            const float a = float(i) * 2.0943951f;
            const glm::vec3 out{std::cos(a), 0.0f, std::sin(a)};
            bar(mb, out * 0.15f, out * 0.55f + Y * 0.08f, 0.045f, kAlloy, Material::Metal);
            continue;
        }
        const float a = float(i) * 2.0943951f;
        const glm::vec3 out{std::cos(a), 0.0f, std::sin(a)}, side{-std::sin(a), 0.0f, std::cos(a)};
        bar(mb, out * 0.15f, out * 0.75f, 0.045f, kAlloy, Material::Metal);
        // A blade: thin, coned up a little under load, white at the tip.
        auto at = [&](float r) { return out * r + Y * (r * 0.035f); };
        mb.loft({{at(0.7f), 0.15f, 0.018f, kBlack}, {at(4.9f), 0.15f, 0.018f, kBlack}, {at(4.91f), 0.15f, 0.018f, kWhite}, {at(5.35f), 0.13f, 0.014f, kWhite}},
                side, Y, 10, Material::Plain);
    }
    return mb.data();
}

redline::MeshData rotorBlade()
{
    // One blade torn off at the grip, along +X from its root (the grip's end at the origin).
    MeshBuilder mb;
    const glm::vec3 out{1.0f, 0.0f, 0.0f}, side{0.0f, 0.0f, 1.0f};
    bar(mb, out * 0.0f, out * 0.25f, 0.045f, kAlloy, Material::Metal);
    auto at = [&](float r) { return out * (r - 0.55f) + Y * (r * 0.035f); };
    mb.loft({{at(0.7f), 0.15f, 0.018f, kBlack}, {at(4.9f), 0.15f, 0.018f, kBlack}, {at(4.91f), 0.15f, 0.018f, kWhite}, {at(5.35f), 0.13f, 0.014f, kWhite}},
            side, Y, 10, Material::Plain);
    return mb.data();
}

redline::MeshData tailRotor()
{
    MeshBuilder mb;
    mb.ellipsoid({0, 0, 0}, {0.07f, 0.08f, 0.08f}, kAlloy, Material::Metal, 12, 8);
    for (float s : {-1.0f, 1.0f}) {
        mb.box({-0.012f, std::min(0.06f * s, 0.8f * s), -0.06f}, {0.012f, std::max(0.06f * s, 0.8f * s), 0.06f}, kBlack, Material::Plain, false);
        mb.box({-0.013f, std::min(0.8f * s, 0.93f * s), -0.06f}, {0.013f, std::max(0.8f * s, 0.93f * s), 0.06f}, kWhite, Material::Plain, false);
    }
    return mb.data();
}

redline::MeshData lamp(const glm::vec3& colour)
{
    MeshBuilder mb;
    mb.ellipsoid({0, 0, 0}, {1.0f, 1.0f, 1.0f}, colour, Material::Emissive, 12, 8);
    return mb.data();
}

} // namespace sandbox::heli
