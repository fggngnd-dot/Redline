#include "bikes/BikeMeshes.h"

#include "bikes/BikeMeshKit.h"
#include "bikes/Bikes.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

// Fleet F3: every motorbike built in code to its real proportions, from the same
// numbers the physics rides on (wheel sizes, wheelbase, rake, seat, bars, pegs).
// Wheels are cast (Y-spokes) or laced (36 spokes, nipples, a hub with its
// flanges), with the tyre's own tread (sport grooves, knobblies, scooter siping),
// floating discs on their carriers and buttons, and the sprocket with its teeth
// and cush-drive hub. Forks are upside-down or conventional, with radial or axial
// calipers, brake lines, triple clamps, clip-ons or a bar in risers, levers and
// their reservoirs, switchgear, grips and bar-end weights. Engines are built to
// their layout (inline four, L-twin, 45-degree pushrod V-twin, boxer, singles
// four- and two-stroke, an electric motor and pack) with crankcases, cylinders,
// heads, cam covers, fins, clutch and alternator covers, oil filters, radiators
// and fans, header pipes, collectors, silencers and fishtails. Bodywork (tank,
// seat with its stitching, tail, fairings and screens, leg shields, cases and top
// boxes) is lofted in sections; lamps carry the lamp material (head, tail and
// brake, indicators, plate lamp) and the dash is a display lit while the engine
// runs. Police bikes carry their light bars, siren speakers and radio box.

namespace sandbox::bikes {

using namespace kit;

namespace {

const glm::vec3 kBlack{0.02f, 0.02f, 0.022f};
const glm::vec3 kDarkGrey{0.08f, 0.085f, 0.09f};
const glm::vec3 kCastAlloy{0.55f, 0.56f, 0.58f};
const glm::vec3 kChrome{0.9f, 0.9f, 0.92f};
const glm::vec3 kGold{0.78f, 0.58f, 0.2f};
const glm::vec3 kTitanium{0.42f, 0.4f, 0.38f};
const glm::vec3 kDisc{0.62f, 0.63f, 0.64f};
const glm::vec3 kHeat{0.32f, 0.22f, 0.16f};  // heat-blued, browned header pipes
const glm::vec3 kSeat{0.03f, 0.03f, 0.032f};
const glm::vec3 kRadiator{0.06f, 0.06f, 0.065f};
const glm::vec3 kAmber{0.95f, 0.5f, 0.03f};

float rad(float d) { return d * kPi / 180.0f; }

// A loft along +Z through cross-sections (z, y centre, half width, half height): tanks, seats, fairings,
// tails, the step-through's body. Each section is an ellipse in the XY plane.
struct Section {
    float z, y, w, h;
};
void bodyLoft(MeshBuilder& mb, const std::vector<Section>& s, const glm::vec3& colour, Material m, int seg = 20, float x = 0.0f)
{
    std::vector<LoftRing> rings;
    for (const Section& q : s)
        rings.push_back({glm::vec3(x, q.y, q.z), q.w, q.h, colour});
    mb.loft(rings, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), seg, m, true, true);
}

// A loft along +Y (a vertical part: a cylinder barrel, a fork leg's shape seen from the side).
void upLoft(MeshBuilder& mb, const std::vector<LoftRing>& rings, Material m, int seg = 16)
{
    mb.loft(rings, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), seg, m, true, true);
}

// A bolt head (hex, flat) facing `n`.
void bolt(MeshBuilder& mb, const glm::vec3& at, const glm::vec3& n, float r, const glm::vec3& colour = kSteel)
{
    tube(mb, at, at + n * (r * 0.7f), r, r, colour, Material::Metal, 6);
}

// A lamp lens (lamp material, `kind` = 0 head, 1 tail/brake, 3 indicator; 4 = a display lit by flag 4096).
void lens(MeshBuilder& mb, const glm::vec3& c, const glm::vec3& ax, const glm::vec3& ay, const glm::vec3& az, float kind, const glm::vec3& colour)
{
    const size_t first = mb.vertexCount();
    obox(mb, c, ax, ay, az, colour, Material::Lamp);
    for (size_t i = first; i < mb.data().vertices.size(); ++i)
        mb.data().vertices[i].uv = glm::vec2(kind, 0.0f);
}
void roundLens(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, float kind, const glm::vec3& colour)
{
    const size_t first = mb.vertexCount();
    tube(mb, a, b, r, r, colour, Material::Lamp, 24);
    for (size_t i = first; i < mb.data().vertices.size(); ++i)
        mb.data().vertices[i].uv = glm::vec2(kind, 0.0f);
}

// An indicator: a stalk and an amber lens.
void indicator(MeshBuilder& mb, const glm::vec3& root, const glm::vec3& out, float len)
{
    const glm::vec3 tip = root + out * len;
    tube(mb, root, tip, 0.006f, kBlack, Material::Plain, 8);
    roundLens(mb, tip, tip + out * 0.03f + glm::vec3(0, 0, 0.0f), 0.013f, 3.0f, kAmber);
}

// A mirror: stalk, housing and glass, facing back.
void mirror(MeshBuilder& mb, const glm::vec3& root, const glm::vec3& head, float w, float h, const glm::vec3& housing, Material hm)
{
    const size_t first = mb.vertexCount();
    tube(mb, root, head, 0.0055f, kBlack, Material::Metal, 8);
    finish(mb, first, 0.4f);
    bodyLoft(mb, {{head.z - 0.025f, head.y, w * 0.85f, h * 0.85f}, {head.z, head.y, w, h}, {head.z + 0.012f, head.y, w * 0.7f, h * 0.6f}}, housing, hm, 14,
             head.x);
    const size_t g = mb.vertexCount();
    obox(mb, head + glm::vec3(0, 0, -0.027f), glm::vec3(w * 0.88f, 0, 0), glm::vec3(0, h * 0.82f, 0), glm::vec3(0, 0, 0.002f), glm::vec3(0.75f),
         Material::Metal);
    finish(mb, g, 0.02f);
}

// --- Wheels ---

struct MotoWheel {
    float radius = 0.3f;   // outside of the tyre
    float width = 0.12f;   // tyre section
    float rimInches = 17.0f;
    bool knobbly = false;
    bool scooter = false;  // small wheel, siped tread
    bool spoked = false;   // laced: 36 spokes to a hub
    int spokes = 5;        // cast: Y-pairs or plain spokes
    bool ySpokes = true;
    int discs = 1;         // floating discs (0 = drum)
    float discRadius = 0.16f;
    bool wave = false;     // petal (wave) rotors
    bool sprocket = false; // the rear sprocket on the left (+X)
    int teeth = 42;
    bool pulley = false;   // a toothed belt pulley instead
    bool shaftHub = false; // a shaft drive's hub on the left
    glm::vec3 rimColour = kBlack;
    bool rimStripe = false;
};

MeshData motoWheel(const MotoWheel& w)
{
    MeshBuilder mb;
    const glm::vec3 c(0.0f);
    const float rimR = 0.5f * w.rimInches * 0.0254f;      // the bead seat
    const float tyreH = w.radius - rimR;
    // Tyre: a rounded casing (round crown on a road tyre, squarer on a knobbly), and the bead into the rim.
    torusX(mb, c, rimR + tyreH * 0.5f, w.width * 0.5f, tyreH * 0.5f, kRubber, Material::Plain, 120, 14);
    if (w.knobbly) {
        // Knobblies: staggered blocks across the crown and down the shoulders.
        const int n = int(2.0f * kPi * w.radius / 0.032f);
        for (int i = 0; i < n; ++i) {
            const float t = 2.0f * kPi * float(i) / float(n);
            const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
            const bool odd = i % 2;
            const float xs[3] = {-0.36f, 0.0f, 0.36f};
            for (int k = 0; k < 3; ++k) {
                if (odd && k == 1)
                    continue;
                if (!odd && k != 1 && i % 4 == 0)
                    continue;
                const float x = xs[k] * w.width;
                const float drop = std::abs(xs[k]) > 0.1f ? 0.012f : 0.0f;
                obox(mb, c + d * (w.radius - 0.004f - drop) + glm::vec3(x, 0, 0), glm::vec3(w.width * (k == 1 ? 0.16f : 0.11f), 0, 0), d * 0.009f,
                     tang * 0.011f, kRubber, Material::Plain);
            }
        }
    } else {
        // Road tread: angled grooves either side of a plain centre (a sport tyre's few long cuts), or
        // a scooter's finer siping.
        const int n = w.scooter ? 40 : 18;
        const glm::vec3 grooveColour(0.012f, 0.012f, 0.013f);
        for (int i = 0; i < n; ++i)
            for (int s = -1; s <= 1; s += 2) {
                const float t = 2.0f * kPi * (float(i) + (s > 0 ? 0.5f : 0.0f)) / float(n);
                const float len = w.scooter ? 0.035f : 0.09f;
                const float t1 = t + len / w.radius;
                const float x0 = float(s) * w.width * 0.12f, x1 = float(s) * w.width * (w.scooter ? 0.3f : 0.38f);
                const glm::vec3 a = c + glm::vec3(x0, std::cos(t), std::sin(t)) * glm::vec3(1.0f, w.radius - 0.0008f, w.radius - 0.0008f);
                const glm::vec3 b = c + glm::vec3(x1, std::cos(t1), std::sin(t1)) * glm::vec3(1.0f, w.radius - 0.012f, w.radius - 0.012f);
                tube(mb, a, b, 0.0025f, grooveColour, Material::Plain, 4);
            }
    }
    // Rim: flanges each side and the well, in the rim's colour; a pinstripe on the flange if asked.
    {
        const size_t first = mb.vertexCount();
        for (int s = -1; s <= 1; s += 2)
            torusX(mb, c + glm::vec3(float(s) * w.width * 0.36f, 0, 0), rimR - 0.004f, 0.006f, 0.012f, w.spoked ? kAlloy : w.rimColour,
                   w.spoked ? Material::Metal : Material::Metal, 96, 8);
        torusX(mb, c, rimR - 0.02f, w.width * 0.34f, 0.012f, w.spoked ? kAlloy : w.rimColour, Material::Metal, 96, 8);
        finish(mb, first, w.spoked ? 0.25f : 0.45f);
        if (w.rimStripe)
            for (int s = -1; s <= 1; s += 2)
                torusX(mb, c + glm::vec3(float(s) * (w.width * 0.36f + 0.006f), 0, 0), rimR - 0.008f, 0.0008f, 0.004f, glm::vec3(0.9f, 0.9f, 0.92f),
                       Material::Plain, 96, 4);
    }
    // Valve stem.
    tube(mb, c + glm::vec3(0.0f, rimR - 0.03f, 0.0f), c + glm::vec3(0.0f, rimR - 0.05f, 0.012f), 0.004f, kSteel, Material::Metal, 6);
    const float hubR = w.spoked ? 0.05f : 0.06f, hubHalf = w.width * 0.32f;
    {
        const size_t first = mb.vertexCount();
        tube(mb, glm::vec3(-hubHalf, 0, 0), glm::vec3(hubHalf, 0, 0), hubR, w.spoked ? kAlloy : w.rimColour, Material::Metal, 24);
        tube(mb, glm::vec3(-hubHalf - 0.03f, 0, 0), glm::vec3(hubHalf + 0.03f, 0, 0), 0.012f, kSteel, Material::Metal, 12); // axle
        finish(mb, first, 0.35f);
    }
    if (w.spoked) {
        // 36 spokes laced from two flanges, crossing three times, nipples at the rim.
        const size_t first = mb.vertexCount();
        for (int s = -1; s <= 1; s += 2)
            ringX(mb, glm::vec3(float(s) * hubHalf * 0.85f, 0, 0), hubR, hubR + 0.022f, 0.006f, kAlloy, Material::Metal, 32);
        const int n = 36;
        for (int i = 0; i < n; ++i) {
            const float side = (i % 2) ? 1.0f : -1.0f;
            const float rimT = 2.0f * kPi * float(i) / float(n);
            const float hubT = rimT + ((i / 2) % 2 ? 1.0f : -1.0f) * 3.0f * (2.0f * kPi / float(n));
            const glm::vec3 atRim(side * 0.006f, std::cos(rimT) * (rimR - 0.03f), std::sin(rimT) * (rimR - 0.03f));
            const glm::vec3 atHub(side * hubHalf * 0.85f, std::cos(hubT) * (hubR + 0.016f), std::sin(hubT) * (hubR + 0.016f));
            tube(mb, atHub, atRim, 0.0022f, kSteel, Material::Metal, 5);
            tube(mb, atRim, atRim + glm::normalize(atHub - atRim) * 0.018f, 0.0035f, kSteel, Material::Metal, 6);
        }
        finish(mb, first, 0.22f);
    } else {
        // Cast spokes: each a tapered blade from the hub to the rim (in pairs for the Y-spoke look).
        const size_t first = mb.vertexCount();
        for (int i = 0; i < w.spokes; ++i) {
            const float t = 2.0f * kPi * float(i) / float(w.spokes);
            const glm::vec3 d0(0.0f, std::cos(t), std::sin(t));
            if (w.ySpokes) {
                for (int k = -1; k <= 1; k += 2) {
                    const float tt = t + float(k) * 0.13f;
                    const glm::vec3 d1(0.0f, std::cos(tt), std::sin(tt));
                    const glm::vec3 a = d0 * (hubR + 0.04f), b = d1 * (rimR - 0.02f);
                    tube(mb, a, b, 0.011f, 0.0075f, w.rimColour, Material::Metal, 8);
                }
                tube(mb, d0 * hubR * 0.9f, d0 * (hubR + 0.045f), 0.016f, 0.013f, w.rimColour, Material::Metal, 8);
            } else {
                tube(mb, d0 * hubR * 0.9f, d0 * (rimR - 0.02f), 0.015f, 0.009f, w.rimColour, Material::Metal, 8);
            }
        }
        finish(mb, first, 0.45f);
    }
    // Floating discs: the steel rotor on its alloy carrier, held by buttons, cross-drilled (or a wave edge).
    for (int k = 0; k < w.discs; ++k) {
        const float x = (w.discs == 2 ? (k ? 1.0f : -1.0f) : -1.0f) * (hubHalf + 0.012f);
        const size_t first = mb.vertexCount();
        ringX(mb, glm::vec3(x, 0, 0), w.discRadius - 0.032f, w.discRadius, 0.005f, kDisc, Material::Metal, 72);
        if (w.wave) {
            for (int i = 0; i < 12; ++i) {
                const float t = 2.0f * kPi * (float(i) + 0.5f) / 12.0f;
                const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
                obox(mb, glm::vec3(x, 0, 0) + d * (w.discRadius - 0.001f), glm::vec3(0.0028f, 0, 0), d * 0.004f, tang * 0.022f, kRubber, Material::Plain);
            }
        }
        // Drilled holes (dark dots on both faces).
        for (int i = 0; i < 36; ++i) {
            const float t = 2.0f * kPi * float(i) / 36.0f;
            const float rr = w.discRadius - 0.01f - 0.012f * float(i % 2);
            const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
            tube(mb, glm::vec3(x - 0.0032f, 0, 0) + d * rr, glm::vec3(x + 0.0032f, 0, 0) + d * rr, 0.0028f, kBlack, Material::Plain, 6);
        }
        finish(mb, first, 0.18f);
        const size_t carrier = mb.vertexCount();
        ringX(mb, glm::vec3(x, 0, 0), hubR * 0.7f, w.discRadius - 0.03f, 0.004f, kCastAlloy, Material::Metal, 48);
        for (int i = 0; i < 10; ++i) { // buttons
            const float t = 2.0f * kPi * float(i) / 10.0f;
            const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
            tube(mb, glm::vec3(x - 0.004f, 0, 0) + d * (w.discRadius - 0.031f), glm::vec3(x + 0.004f, 0, 0) + d * (w.discRadius - 0.031f), 0.006f,
                 kGold, Material::Metal, 8);
        }
        for (int i = 0; i < 5; ++i) { // carrier bolts
            const float t = 2.0f * kPi * (float(i) + 0.5f) / 5.0f;
            bolt(mb, glm::vec3(x, 0, 0) + glm::vec3(0, std::cos(t), std::sin(t)) * (hubR * 0.85f), glm::vec3(x < 0 ? -1.0f : 1.0f, 0, 0), 0.005f);
        }
        finish(mb, carrier, 0.35f);
    }
    if (w.discs == 0) {
        // A drum: the brake plate on the left.
        const size_t first = mb.vertexCount();
        tube(mb, glm::vec3(-hubHalf - 0.025f, 0, 0), glm::vec3(-hubHalf + 0.005f, 0, 0), 0.075f, 0.072f, kCastAlloy, Material::Metal, 28);
        finish(mb, first, 0.5f);
    }
    if (w.sprocket || w.pulley) {
        // The rear sprocket (or the belt pulley) on its cush-drive carrier on the left (+X).
        const float x = hubHalf + 0.018f;
        const size_t first = mb.vertexCount();
        const float pitchR = w.pulley ? 0.15f : 0.0159f * float(w.teeth) / (2.0f * kPi); // 5/8 in pitch chain
        if (w.pulley) {
            ringX(mb, glm::vec3(x, 0, 0), 0.07f, pitchR, 0.028f, kCastAlloy, Material::Metal, 72);
            for (int i = 0; i < 70; ++i) {
                const float t = 2.0f * kPi * float(i) / 70.0f;
                const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
                obox(mb, glm::vec3(x, 0, 0) + d * pitchR, glm::vec3(0.013f, 0, 0), d * 0.002f, tang * 0.003f, kCastAlloy, Material::Metal);
            }
            for (int i = 0; i < 5; ++i) { // lightening holes
                const float t = 2.0f * kPi * float(i) / 5.0f;
                const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
                tube(mb, glm::vec3(x - 0.015f, 0, 0) + d * 0.11f, glm::vec3(x + 0.015f, 0, 0) + d * 0.11f, 0.022f, kBlack, Material::Plain, 12);
            }
        } else {
            sprocket(mb, glm::vec3(x, 0, 0), pitchR, w.teeth, 0.006f, glm::vec3(0.66f, 0.66f, 0.62f), Material::Metal, hubR + 0.01f);
            for (int i = 0; i < 6; ++i) {
                const float t = 2.0f * kPi * float(i) / 6.0f;
                const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
                tube(mb, glm::vec3(x - 0.004f, 0, 0) + d * (pitchR * 0.62f), glm::vec3(x + 0.004f, 0, 0) + d * (pitchR * 0.62f), pitchR * 0.17f, kBlack,
                     Material::Plain, 12);
                bolt(mb, glm::vec3(x + 0.003f, 0, 0) + glm::vec3(0, std::cos(t + 0.5f), std::sin(t + 0.5f)) * (hubR + 0.016f), glm::vec3(1, 0, 0), 0.0055f);
            }
        }
        tube(mb, glm::vec3(hubHalf - 0.005f, 0, 0), glm::vec3(x, 0, 0), hubR + 0.014f, kCastAlloy, Material::Metal, 24); // cush-drive carrier
        finish(mb, first, 0.3f);
    }
    if (w.shaftHub) {
        const size_t first = mb.vertexCount();
        tube(mb, glm::vec3(hubHalf, 0, 0), glm::vec3(hubHalf + 0.03f, 0, 0), 0.09f, 0.085f, kCastAlloy, Material::Metal, 28);
        for (int i = 0; i < 5; ++i) {
            const float t = 2.0f * kPi * float(i) / 5.0f;
            bolt(mb, glm::vec3(hubHalf + 0.03f, 0, 0) + glm::vec3(0, std::cos(t), std::sin(t)) * 0.055f, glm::vec3(1, 0, 0), 0.008f);
        }
        finish(mb, first, 0.4f);
    }
    return mb.data();
}

// --- Engines. `e` is the crank's centre in the bike frame (the crank axis runs along X). ---

// Cooling fins round a barrel from a to b: thin rings, a little bigger than the barrel.
void fins(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, float out, int n, const glm::vec3& colour)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    const glm::vec3 u = d / len;
    for (int i = 0; i < n; ++i) {
        const glm::vec3 p = a + u * (len * (float(i) + 0.5f) / float(n));
        tube(mb, p - u * 0.0016f, p + u * 0.0016f, r + out, r + out, colour, Material::Metal, 20);
    }
}

// A cylinder (barrel + head + cover) from the crankcase at `base` along `dir`; `finned` = air-cooled.
void cylinder(MeshBuilder& mb, const glm::vec3& base, const glm::vec3& dir, float bore, float barrel, float head, bool finned, const glm::vec3& metal,
              const glm::vec3& cover, Material coverMat)
{
    const size_t first = mb.vertexCount();
    const glm::vec3 top = base + dir * barrel, cap = top + dir * head;
    tube(mb, base, top, bore * 0.62f, bore * 0.6f, metal, Material::Metal, 20);
    if (finned)
        fins(mb, base + dir * 0.01f, top, bore * 0.6f, bore * 0.22f, int(barrel / 0.011f), metal);
    // Head: a squarer block, with its own fins on an air-cooled engine.
    glm::vec3 sa, sb;
    basis(dir, sa, sb);
    obox(mb, top + dir * (head * 0.5f), glm::vec3(bore * 0.66f, 0, 0), dir * (head * 0.5f), glm::cross(glm::vec3(1, 0, 0), dir) * (bore * 0.7f), metal,
         Material::Metal);
    if (finned)
        for (int i = 0; i < 5; ++i)
            obox(mb, top + dir * (head * (0.15f + 0.17f * float(i))), glm::vec3(bore * 0.86f, 0, 0), dir * 0.0018f,
                 glm::cross(glm::vec3(1, 0, 0), dir) * (bore * 0.9f), metal, Material::Metal);
    finish(mb, first, 0.5f);
    // Rocker (cam) cover with its bolts.
    const size_t c = mb.vertexCount();
    obox(mb, cap + dir * 0.012f, glm::vec3(bore * 0.6f, 0, 0), dir * 0.014f, glm::cross(glm::vec3(1, 0, 0), dir) * (bore * 0.62f), cover, coverMat);
    finish(mb, c, 0.25f);
    for (int i = 0; i < 4; ++i) {
        const float sx = (i % 2 ? 1.0f : -1.0f) * bore * 0.5f, sz = (i / 2 ? 1.0f : -1.0f) * bore * 0.5f;
        bolt(mb, cap + dir * 0.026f + glm::vec3(sx, 0, 0) + glm::cross(glm::vec3(1, 0, 0), dir) * sz, dir, 0.004f);
    }
    // Spark plug cap and lead.
    tube(mb, cap + dir * 0.02f, cap + dir * 0.05f + glm::vec3(0.0f, 0.0f, 0.0f), 0.009f, kBlack, Material::Plain, 8);
}

// A side cover (clutch, alternator, sprocket) as a shallow dome on the crankcase side.
void sideCover(MeshBuilder& mb, const glm::vec3& c, float side, float r, const glm::vec3& colour, Material m, int bolts = 8)
{
    const size_t first = mb.vertexCount();
    tube(mb, c, c + glm::vec3(side * 0.025f, 0, 0), r, r * 0.88f, colour, m, 28);
    finish(mb, first, 0.2f);
    for (int i = 0; i < bolts; ++i) {
        const float t = 2.0f * kPi * float(i) / float(bolts);
        bolt(mb, c + glm::vec3(side * 0.02f, std::cos(t) * r * 0.92f, std::sin(t) * r * 0.92f), glm::vec3(side, 0, 0), 0.0042f);
    }
}

// A radiator core with its tanks and a fan behind (facing forward, centred at c).
void radiator(MeshBuilder& mb, const glm::vec3& c, float halfW, float halfH, float tiltBack, bool fan)
{
    const glm::vec3 up = glm::normalize(glm::vec3(0.0f, 1.0f, -std::tan(tiltBack)));
    const glm::vec3 fwd = glm::normalize(glm::cross(glm::vec3(1, 0, 0), up));
    obox(mb, c, glm::vec3(halfW, 0, 0), up * halfH, fwd * 0.02f, kRadiator, Material::Metal);
    // Fins: fine horizontal slats across the core, and the side tanks.
    const size_t first = mb.vertexCount();
    for (int i = 0; i < int(halfH / 0.006f); ++i)
        obox(mb, c + fwd * 0.021f + up * (-halfH + 0.012f * float(i) + 0.006f), glm::vec3(halfW * 0.97f, 0, 0), up * 0.0007f, fwd * 0.001f,
             glm::vec3(0.12f), Material::Metal);
    for (int s = -1; s <= 1; s += 2)
        obox(mb, c + glm::vec3(float(s) * (halfW + 0.012f), 0, 0), glm::vec3(0.012f, 0, 0), up * halfH, fwd * 0.024f, kBlack, Material::Plain);
    finish(mb, first, 0.6f);
    if (fan) {
        const glm::vec3 fc = c - fwd * 0.045f;
        tube(mb, fc + fwd * 0.02f, fc - fwd * 0.02f, std::min(halfW, halfH) * 0.85f, kBlack, Material::Plain, 28);
        tube(mb, fc - fwd * 0.02f, fc - fwd * 0.05f, 0.035f, kDarkGrey, Material::Metal, 16);
    }
}

// An exhaust silencer: a can (round or hexagonal) with an end cap and a tip.
void silencer(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& colour, int seg, bool carbonCap)
{
    const size_t first = mb.vertexCount();
    tube(mb, a, b, r * 0.85f, r, colour, Material::Metal, seg);
    const glm::vec3 u = glm::normalize(b - a);
    tube(mb, b, b + u * 0.03f, r, r * 0.8f, carbonCap ? kDarkGrey : colour, Material::Metal, seg);
    tube(mb, b + u * 0.03f, b + u * 0.045f, r * 0.36f, r * 0.34f, kTitanium, Material::Metal, 16);
    tube(mb, b + u * 0.046f, b + u * 0.047f, r * 0.3f, r * 0.3f, kBlack, Material::Plain, 16); // the hole
    finish(mb, first, 0.18f);
}

struct EngineOut {
    glm::vec3 exhaustFrom{0.0f};  // where the collector leaves for the silencer
};

void inlineEngine(MeshBuilder& mb, const glm::vec3& e, const BikeDesign& d, int cyl)
{
    const float W = cyl >= 4 ? 1.0f : 0.72f; // a twin is narrower
    const float lean = rad(38.0f); // the block leans forward
    const glm::vec3 dir(0.0f, std::cos(lean), std::sin(lean));
    // Crankcase: a long rounded block, the gearbox behind it, sump below.
    const size_t first = mb.vertexCount();
    obox(mb, e + glm::vec3(0.0f, -0.02f, -0.06f), glm::vec3(0.2f * W, 0, 0), glm::vec3(0, 0.09f, 0), glm::vec3(0, 0, 0.17f), kDarkGrey, Material::Metal);
    tube(mb, e + glm::vec3(-0.2f * W, 0, 0), e + glm::vec3(0.2f * W, 0, 0), 0.09f, kDarkGrey, Material::Metal, 24);
    obox(mb, e + glm::vec3(0.0f, -0.13f, -0.02f), glm::vec3(0.12f, 0, 0), glm::vec3(0, 0.035f, 0), glm::vec3(0, 0, 0.12f), kCastAlloy, Material::Metal);
    for (int i = 0; i < 8; ++i) // sump fins
        obox(mb, e + glm::vec3(-0.1f + 0.028f * float(i), -0.17f, -0.02f), glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.008f, 0), glm::vec3(0, 0, 0.11f),
             kCastAlloy, Material::Metal);
    finish(mb, first, 0.45f);
    // The block of four: one casting, then head and the cam cover (in the accent colour, a nod to race engines).
    const glm::vec3 base = e + dir * 0.06f;
    obox(mb, base + dir * 0.07f, glm::vec3(0.19f * W, 0, 0), dir * 0.07f, glm::cross(glm::vec3(1, 0, 0), dir) * 0.075f, kDarkGrey, Material::Metal);
    obox(mb, base + dir * 0.17f, glm::vec3(0.2f * W, 0, 0), dir * 0.035f, glm::cross(glm::vec3(1, 0, 0), dir) * 0.085f, kCastAlloy, Material::Metal);
    const size_t cover = mb.vertexCount();
    obox(mb, base + dir * 0.225f, glm::vec3(0.19f * W, 0, 0), dir * 0.022f, glm::cross(glm::vec3(1, 0, 0), dir) * 0.075f, d.accentColour, Material::Paint);
    finish(mb, cover, 0.2f);
    const float pitch = cyl >= 4 ? 0.09f : 0.14f, x0 = -0.5f * pitch * float(cyl - 1);
    for (int i = 0; i < cyl; ++i) {
        const float x = x0 + pitch * float(i);
        tube(mb, base + dir * 0.247f + glm::vec3(x, 0, 0), base + dir * 0.27f + glm::vec3(x, 0, 0), 0.011f, kBlack, Material::Plain, 8); // coil caps
    }
    // Covers: clutch (right), alternator (left), sprocket cover (left, behind).
    sideCover(mb, e + glm::vec3(-0.205f * W, 0.0f, -0.05f), -1.0f, 0.085f, kDarkGrey, Material::Metal, 10);
    sideCover(mb, e + glm::vec3(0.205f * W, 0.01f, 0.02f), 1.0f, 0.065f, kDarkGrey, Material::Metal, 8);
    sideCover(mb, e + glm::vec3(0.16f * W, -0.0f, -0.2f), 1.0f, 0.05f, kBlack, Material::Plain, 4);
    // Oil filter at the front-bottom.
    tube(mb, e + glm::vec3(0.06f, -0.06f, 0.12f), e + glm::vec3(0.06f, -0.03f, 0.2f), 0.035f, kBlack, Material::Plain, 16);
    // Radiator and fan ahead of the block, curved round the front wheel.
    radiator(mb, e + glm::vec3(0.0f, 0.26f, 0.3f), 0.2f * W, 0.13f, rad(-15.0f), true);
    for (int s = -1; s <= 1; s += 2) // hoses
        bentTube(mb, {e + glm::vec3(float(s) * 0.15f, 0.2f, 0.28f), e + glm::vec3(float(s) * 0.16f, 0.13f, 0.18f), e + glm::vec3(float(s) * 0.12f, 0.1f, 0.1f)},
                 0.012f, kBlack, Material::Plain, 8);
    // Four headers from the front of the head, down past the oil filter, into a 4-2-1 under the engine.
    const size_t pipes = mb.vertexCount();
    for (int i = 0; i < cyl; ++i) {
        const float x = x0 + pitch * float(i);
        const glm::vec3 port = base + dir * 0.14f + glm::cross(glm::vec3(1, 0, 0), dir) * 0.08f + glm::vec3(x, 0, 0);
        bentTube(mb, {port, port + glm::vec3(0.0f, -0.08f, 0.06f), e + glm::vec3(x * 0.8f, -0.12f, 0.17f), e + glm::vec3(x * 0.35f, -0.2f, 0.05f),
                      e + glm::vec3(x * 0.15f, -0.21f, -0.1f)},
                 0.019f, kHeat, Material::Metal, 12);
    }
    tube(mb, e + glm::vec3(0.0f, -0.21f, -0.1f), e + glm::vec3(-0.06f, -0.17f, -0.3f), 0.04f, 0.036f, kTitanium, Material::Metal, 16); // collector
    finish(mb, pipes, 0.3f);
}

void vTwin(MeshBuilder& mb, const glm::vec3& e, const BikeDesign& d, bool cruiser)
{
    // Crankcase: the cruiser's round cases with a chrome primary cover on the left; the L-twin's compact block.
    const size_t first = mb.vertexCount();
    tube(mb, e + glm::vec3(-0.11f, 0, 0), e + glm::vec3(0.11f, 0, 0), cruiser ? 0.13f : 0.11f, kDarkGrey, Material::Metal, 28);
    obox(mb, e + glm::vec3(0.0f, -0.03f, -0.15f), glm::vec3(0.1f, 0, 0), glm::vec3(0, 0.09f, 0), glm::vec3(0, 0, 0.14f), kDarkGrey, Material::Metal);
    finish(mb, first, 0.45f);
    const float a0 = cruiser ? rad(22.5f) : rad(-20.0f); // the front cylinder's lean from vertical (forward)
    const float vee = cruiser ? rad(45.0f) : rad(90.0f);
    const glm::vec3 fdir(0.0f, std::cos(a0), std::sin(a0));
    const glm::vec3 rdir(0.0f, std::cos(a0 - vee), std::sin(a0 - vee));
    const float bore = cruiser ? 0.102f : 0.094f;
    const glm::vec3 metal = cruiser ? kBlack : kCastAlloy;
    const glm::vec3 cover = cruiser ? kChrome : d.accentColour;
    const Material coverMat = cruiser ? Material::Metal : Material::Paint;
    // (L-twin: the front cylinder lies almost flat, its head in front of the crank.)
    const glm::vec3 fd = cruiser ? fdir : glm::normalize(glm::vec3(0.0f, 0.3f, 1.0f));
    const glm::vec3 rd = cruiser ? rdir : glm::normalize(glm::vec3(0.0f, 1.0f, -0.25f));
    cylinder(mb, e + fd * 0.08f, fd, bore, cruiser ? 0.15f : 0.11f, 0.08f, cruiser, metal, cover, coverMat);
    cylinder(mb, e + rd * 0.08f, rd, bore, cruiser ? 0.15f : 0.11f, 0.08f, cruiser, metal, cover, coverMat);
    if (cruiser) {
        // Pushrod tubes up the right of each cylinder, the cam cover (timer) on the right, the big round air cleaner,
        // and the polished primary cover on the left running back to the gearbox.
        for (const glm::vec3& dd : {fd, rd})
            for (int k = 0; k < 2; ++k)
                tube(mb, e + glm::vec3(-0.07f - 0.012f * float(k), 0.02f, 0.0f) + dd * 0.08f, e + glm::vec3(-0.07f - 0.012f * float(k), 0, 0) + dd * 0.31f,
                     0.008f, kChrome, Material::Metal, 8);
        sideCover(mb, e + glm::vec3(-0.11f, -0.02f, 0.06f), -1.0f, 0.06f, kChrome, Material::Metal, 6);
        const glm::vec3 ac = e + glm::vec3(-0.15f, 0.29f, 0.02f);
        const size_t c = mb.vertexCount();
        tube(mb, ac, ac + glm::vec3(-0.035f, 0, 0), 0.1f, 0.095f, kChrome, Material::Metal, 36);
        finish(mb, c, 0.05f);
        bolt(mb, ac + glm::vec3(-0.035f, 0, 0), glm::vec3(-1, 0, 0), 0.012f, kChrome);
        // Primary: a long oval case on the left from the crank to the gearbox.
        const size_t p = mb.vertexCount();
        bodyLoft(mb, {{e.z + 0.09f, e.y - 0.02f, 0.02f, 0.07f}, {e.z + 0.05f, e.y - 0.02f, 0.03f, 0.1f}, {e.z - 0.2f, e.y - 0.03f, 0.03f, 0.1f},
                      {e.z - 0.32f, e.y - 0.03f, 0.025f, 0.08f}, {e.z - 0.36f, e.y - 0.03f, 0.015f, 0.05f}},
                 kChrome, Material::Metal, 20, 0.13f);
        finish(mb, p, 0.06f);
        // Oil cooler down the front of the frame.
        radiator(mb, e + glm::vec3(0.0f, -0.04f, 0.27f), 0.1f, 0.06f, rad(10.0f), false);
    } else {
        // Dry clutch cover on the right, belt covers on the cylinders' left (desmo cam belts), radiator ahead.
        sideCover(mb, e + glm::vec3(-0.105f, -0.03f, -0.08f), -1.0f, 0.085f, kBlack, Material::Plain, 6);
        for (const glm::vec3& dd : {fd, rd})
            obox(mb, e + dd * 0.17f + glm::vec3(0.07f, 0, 0), glm::vec3(0.012f, 0, 0), dd * 0.09f, glm::cross(glm::vec3(1, 0, 0), dd) * 0.04f, kBlack,
                 Material::Plain);
        radiator(mb, e + glm::vec3(0.0f, 0.24f, 0.32f), 0.15f, 0.12f, rad(-20.0f), true);
    }
    // Header pipes: front and rear cylinders to the right side.
    const size_t pipes = mb.vertexCount();
    const glm::vec3 fport = e + fd * 0.2f + glm::cross(glm::vec3(1, 0, 0), fd) * 0.05f;
    const glm::vec3 rport = e + rd * 0.2f + glm::cross(glm::vec3(1, 0, 0), rd) * -0.05f;
    if (cruiser) {
        bentTube(mb, {fport, fport + glm::vec3(-0.06f, -0.05f, 0.05f), e + glm::vec3(-0.15f, -0.12f, 0.05f), e + glm::vec3(-0.16f, -0.13f, -0.3f)}, 0.026f,
                 kChrome, Material::Metal, 14);
        bentTube(mb, {rport, rport + glm::vec3(-0.08f, -0.06f, -0.02f), e + glm::vec3(-0.17f, -0.05f, -0.25f), e + glm::vec3(-0.17f, -0.07f, -0.33f)},
                 0.026f, kChrome, Material::Metal, 14);
        // Heat shields over the headers.
        tube(mb, e + glm::vec3(-0.17f, -0.1f, 0.0f), e + glm::vec3(-0.17f, -0.11f, -0.25f), 0.032f, kChrome, Material::Metal, 14);
    } else {
        bentTube(mb, {fport, fport + glm::vec3(-0.02f, -0.1f, 0.02f), e + glm::vec3(-0.06f, -0.16f, 0.0f), e + glm::vec3(-0.08f, -0.17f, -0.22f)}, 0.022f,
                 kHeat, Material::Metal, 12);
        bentTube(mb, {rport, rport + glm::vec3(-0.06f, 0.02f, -0.06f), e + glm::vec3(-0.09f, -0.05f, -0.22f)}, 0.022f, kHeat, Material::Metal, 12);
    }
    finish(mb, pipes, cruiser ? 0.04f : 0.3f);
}

void boxer(MeshBuilder& mb, const glm::vec3& e, const BikeDesign& d)
{
    // Flat twin: the crankcase along the bike, cylinders out each side tilted up a touch, liquid-cooled heads
    // with their valve covers (and crash bars), the gearbox and shaft behind.
    const size_t first = mb.vertexCount();
    obox(mb, e + glm::vec3(0.0f, 0.0f, -0.04f), glm::vec3(0.12f, 0, 0), glm::vec3(0, 0.12f, 0), glm::vec3(0, 0, 0.2f), kCastAlloy, Material::Metal);
    finish(mb, first, 0.45f);
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 dir = glm::normalize(glm::vec3(float(s), 0.12f, 0.06f));
        const glm::vec3 base = e + glm::vec3(float(s) * 0.11f, 0.02f, 0.06f);
        const size_t c = mb.vertexCount();
        tube(mb, base, base + dir * 0.13f, 0.062f, 0.06f, kCastAlloy, Material::Metal, 20);
        fins(mb, base + dir * 0.01f, base + dir * 0.12f, 0.06f, 0.01f, 8, kCastAlloy);
        finish(mb, c, 0.5f);
        const glm::vec3 head = base + dir * 0.16f;
        obox(mb, head, glm::vec3(0.035f, 0, 0), glm::vec3(0, 0.075f, 0), glm::vec3(0, 0, 0.08f), kCastAlloy, Material::Metal);
        const size_t v = mb.vertexCount();
        obox(mb, head + glm::vec3(float(s) * 0.045f, 0.0f, 0.0f), glm::vec3(0.014f, 0, 0), glm::vec3(0, 0.07f, 0), glm::vec3(0, 0, 0.075f), kBlack,
             Material::Plain);
        obox(mb, head + glm::vec3(float(s) * 0.062f, 0.0f, 0.0f), glm::vec3(0.004f, 0, 0), glm::vec3(0, 0.05f, 0), glm::vec3(0, 0, 0.055f),
             d.accentColour, Material::Plain); // a protector plate
        finish(mb, v, 0.3f);
        // Headers: from under each head, forward and down into the collector.
        const size_t p = mb.vertexCount();
        bentTube(mb, {head + glm::vec3(0, -0.06f, 0.04f), head + glm::vec3(-float(s) * 0.02f, -0.15f, 0.08f), e + glm::vec3(float(s) * 0.06f, -0.2f, 0.0f),
                      e + glm::vec3(0.0f, -0.22f, -0.15f)},
                 0.022f, kSteel, Material::Metal, 12);
        finish(mb, p, 0.15f);
        // Crash bar round the cylinder.
        bentTube(mb, {e + glm::vec3(float(s) * 0.12f, 0.18f, 0.12f), e + glm::vec3(float(s) * 0.34f, 0.08f, 0.1f), e + glm::vec3(float(s) * 0.33f, -0.08f, 0.0f),
                      e + glm::vec3(float(s) * 0.12f, -0.12f, -0.05f)},
                 0.012f, kBlack, Material::Metal, 8);
    }
    radiator(mb, e + glm::vec3(0.0f, 0.22f, 0.25f), 0.14f, 0.1f, rad(-10.0f), true);
}

void single(MeshBuilder& mb, const glm::vec3& e, const BikeDesign& d, bool twoStroke, bool horizontal)
{
    const size_t first = mb.vertexCount();
    obox(mb, e + glm::vec3(0.0f, -0.01f, -0.05f), glm::vec3(0.085f, 0, 0), glm::vec3(0, 0.085f, 0), glm::vec3(0, 0, 0.13f), kCastAlloy, Material::Metal);
    tube(mb, e + glm::vec3(-0.09f, 0, 0), e + glm::vec3(0.09f, 0, 0), 0.085f, kCastAlloy, Material::Metal, 24);
    finish(mb, first, 0.45f);
    const glm::vec3 dir = horizontal ? glm::normalize(glm::vec3(0.0f, 0.25f, 1.0f)) : glm::normalize(glm::vec3(0.0f, 1.0f, twoStroke ? 0.25f : -0.08f));
    const float bore = d.displacement > 300.0f ? 0.096f : d.displacement > 200.0f ? 0.072f : 0.052f;
    cylinder(mb, e + dir * 0.07f, dir, bore, twoStroke ? 0.12f : 0.1f, twoStroke ? 0.04f : 0.08f, horizontal || twoStroke, horizontal ? kCastAlloy : kDarkGrey,
             horizontal ? kCastAlloy : d.accentColour, horizontal ? Material::Metal : Material::Paint);
    sideCover(mb, e + glm::vec3(-0.09f, -0.02f, -0.02f), -1.0f, 0.07f, kCastAlloy, Material::Metal, 8);
    sideCover(mb, e + glm::vec3(0.09f, 0.0f, 0.04f), 1.0f, 0.06f, kDarkGrey, Material::Metal, 6);
    if (!horizontal) {
        // Off-road: radiators on both sides behind the shrouds; the kick- or electric-start bits; a skid plate.
        for (int s = -1; s <= 1; s += 2)
            radiator(mb, e + glm::vec3(float(s) * 0.11f, 0.24f, 0.17f), 0.035f, 0.12f, rad(-10.0f), false);
        obox(mb, e + glm::vec3(0.0f, -0.11f, 0.0f), glm::vec3(0.07f, 0, 0), glm::vec3(0, 0.004f, 0), glm::vec3(0, 0, 0.14f), kBlack, Material::Plain);
        tube(mb, e + glm::vec3(-0.1f, 0.0f, -0.1f), e + glm::vec3(-0.12f, -0.1f, -0.16f), 0.008f, kSteel, Material::Metal, 8); // kickstarter
    }
    const glm::vec3 port = e + dir * 0.15f + glm::cross(glm::vec3(1, 0, 0), dir) * 0.05f;
    const size_t p = mb.vertexCount();
    if (twoStroke) {
        // The expansion chamber: out of the front of the barrel, round the front of the engine, a fat belly along the
        // right, then the stinger into the silencer.
        std::vector<LoftRing> rings;
        const std::vector<glm::vec3> path{port, port + glm::vec3(-0.01f, -0.06f, 0.07f), e + glm::vec3(-0.06f, -0.06f, 0.16f), e + glm::vec3(-0.11f, -0.04f, 0.06f),
                                          e + glm::vec3(-0.13f, 0.03f, -0.12f), e + glm::vec3(-0.12f, 0.12f, -0.3f)};
        const float rs[6] = {0.02f, 0.026f, 0.042f, 0.055f, 0.045f, 0.018f};
        for (size_t i = 0; i + 1 < path.size(); ++i)
            tube(mb, path[i], path[i + 1], rs[i], rs[i + 1], kDarkGrey, Material::Metal, 16);
    } else if (horizontal) {
        bentTube(mb, {port, port + glm::vec3(-0.02f, -0.1f, 0.0f), e + glm::vec3(-0.05f, -0.12f, -0.05f), e + glm::vec3(-0.12f, -0.09f, -0.22f)}, 0.017f, kHeat,
                 Material::Metal, 10);
    } else {
        bentTube(mb, {port, port + glm::vec3(-0.03f, 0.0f, 0.08f), e + glm::vec3(-0.07f, 0.16f, 0.1f), e + glm::vec3(-0.11f, 0.16f, -0.08f),
                      e + glm::vec3(-0.12f, 0.22f, -0.3f)},
                 0.019f, kHeat, Material::Metal, 12);
    }
    finish(mb, p, 0.3f);
}

void electric(MeshBuilder& mb, const glm::vec3& e, const BikeDesign& d)
{
    // The pack: a finned alloy box where an engine would be (its fins cool it), the motor below and behind it with the
    // belt pulley on the right, the controller on top.
    const size_t first = mb.vertexCount();
    obox(mb, e + glm::vec3(0.0f, 0.07f, 0.04f), glm::vec3(0.15f, 0, 0), glm::vec3(0, 0.17f, 0), glm::vec3(0, 0, 0.24f), kDarkGrey, Material::Metal);
    for (int i = 0; i < 14; ++i)
        for (int s = -1; s <= 1; s += 2)
            obox(mb, e + glm::vec3(float(s) * 0.158f, -0.06f + 0.019f * float(i), 0.04f), glm::vec3(0.008f, 0, 0), glm::vec3(0, 0.0025f, 0),
                 glm::vec3(0, 0, 0.22f), kCastAlloy, Material::Metal);
    finish(mb, first, 0.4f);
    const glm::vec3 motor = e + glm::vec3(0.0f, -0.08f, -0.26f);
    const size_t m = mb.vertexCount();
    tube(mb, motor + glm::vec3(-0.1f, 0, 0), motor + glm::vec3(0.1f, 0, 0), 0.085f, kBlack, Material::Metal, 28);
    for (int i = 0; i < 10; ++i)
        tube(mb, motor + glm::vec3(-0.09f + 0.02f * float(i), 0, 0), motor + glm::vec3(-0.088f + 0.02f * float(i), 0, 0), 0.093f, kDarkGrey, Material::Metal, 28);
    finish(mb, m, 0.35f);
    // Orange high-voltage cables from the pack to the motor.
    for (int k = 0; k < 3; ++k)
        bentTube(mb, {e + glm::vec3(0.06f - 0.03f * float(k), -0.1f, -0.15f), motor + glm::vec3(0.06f - 0.03f * float(k), 0.08f, 0.03f)}, 0.008f,
                 glm::vec3(0.95f, 0.35f, 0.02f), Material::Plain, 8);
    obox(mb, e + glm::vec3(0.0f, 0.26f, -0.12f), glm::vec3(0.08f, 0, 0), glm::vec3(0, 0.03f, 0), glm::vec3(0, 0, 0.08f), kBlack, Material::Plain); // controller
    (void)d;
}

// A box-section beam from a to b (half sizes across: x and height).
void beam(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float halfX, float halfH, const glm::vec3& colour, Material m)
{
    const glm::vec3 az = 0.5f * (b - a);
    const glm::vec3 up = glm::normalize(glm::cross(az, glm::vec3(1, 0, 0)));
    const glm::vec3 side = glm::normalize(glm::cross(up, az));
    obox(mb, 0.5f * (a + b), side * halfX, up * halfH, az, colour, m);
}

// A coil-over shock from a (body end) to b (shaft end): the body, the shaft, the spring and its collars.
void shock(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float springR, const glm::vec3& springColour, bool reservoir)
{
    const glm::vec3 u = glm::normalize(b - a);
    const float len = glm::length(b - a);
    const size_t first = mb.vertexCount();
    tube(mb, a, a + u * (len * 0.55f), springR * 0.55f, kDarkGrey, Material::Metal, 14);
    tube(mb, a + u * (len * 0.5f), b, springR * 0.22f, kChrome, Material::Metal, 10);
    tube(mb, a - u * 0.012f, a + u * 0.012f, springR * 0.4f, kCastAlloy, Material::Metal, 10); // eyes
    tube(mb, b - u * 0.012f, b + u * 0.012f, springR * 0.4f, kCastAlloy, Material::Metal, 10);
    if (reservoir)
        tube(mb, a + glm::vec3(0.035f, 0.0f, 0.0f), a + glm::vec3(0.035f, 0.0f, 0.0f) + u * (len * 0.35f), springR * 0.42f, kGold, Material::Metal, 12);
    finish(mb, first, 0.2f);
    // The spring: a helix of wire between two collars.
    glm::vec3 p, q;
    basis(u, p, q);
    const glm::vec3 s0 = a + u * (len * 0.12f), s1 = a + u * (len * 0.82f);
    tube(mb, s0 - u * 0.006f, s0 + u * 0.004f, springR * 1.05f, kCastAlloy, Material::Metal, 16);
    tube(mb, s1 - u * 0.004f, s1 + u * 0.006f, springR * 1.05f, kCastAlloy, Material::Metal, 16);
    std::vector<glm::vec3> coil;
    const int turns = 8, per = 12;
    for (int i = 0; i <= turns * per; ++i) {
        const float t = float(i) / float(turns * per);
        const float a1 = 2.0f * kPi * float(i) / float(per);
        coil.push_back(glm::mix(s0, s1, t) + (p * std::cos(a1) + q * std::sin(a1)) * springR);
    }
    const size_t sp = mb.vertexCount();
    bentTube(mb, coil, springR * 0.14f, springColour, Material::Metal, 6);
    finish(mb, sp, 0.3f);
}

// A crowned band round a wheel at c, radius R, from angle t0 to t1 (0 = straight up, +pi/2 = forward): fenders, huggers.
void fender(MeshBuilder& mb, const glm::vec3& c, float R, float halfW, float t0, float t1, const glm::vec3& colour, Material m, int n = 36)
{
    const uint32_t base = uint32_t(mb.vertexCount());
    const int k = 8;
    for (int i = 0; i <= n; ++i) {
        const float t = t0 + (t1 - t0) * float(i) / float(n);
        const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
        for (int j = 0; j <= k; ++j) {
            const float u = -1.0f + 2.0f * float(j) / float(k);
            redline::Vertex v{};
            v.position = c + d * (R + halfW * 0.3f * (1.0f - u * u)) + glm::vec3(u * halfW, 0.0f, 0.0f);
            v.normal = glm::normalize(d + glm::vec3(u * 0.8f, 0.0f, 0.0f));
            v.color = colour;
            v.material = float(m);
            mb.vertex(v);
        }
    }
    const uint32_t row = uint32_t(k + 1);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < k; ++j) {
            const uint32_t a = base + uint32_t(i) * row + uint32_t(j), b = a + row;
            mb.addTriangle(a, b, a + 1);
            mb.addTriangle(a + 1, b, b + 1);
            mb.addTriangle(a, a + 1, b); // and the inside
            mb.addTriangle(a + 1, b + 1, b);
        }
}

// Where things are on a motorbike of a given style (bike frame).
struct Layout {
    glm::vec3 frontAxle, rearAxle, axis;
    float rake = 0.0f;
    glm::vec3 htTop, htBot;     // the steering head (top and bottom clamps sit here)
    glm::vec3 pivot;            // swingarm pivot
    glm::vec3 engine;           // crank centre
    float seatY = 0.8f;         // seat surface under the rider
    float tankFront = 0.3f, tankBack = 0.0f, tankTop = 1.0f;
    float tailEnd = -0.8f;      // the back of the bodywork
    float forkX = 0.1f;         // fork legs either side
    float legR = 0.027f;        // fork stanchion radius
    bool usd = true;
    float frontW = 0.12f;       // front tyre section
    glm::vec3 onAxis(float y) const { return frontAxle + axis * ((y - frontAxle.y) / std::cos(rake)); }
};

Layout layoutFor(const BikeDesign& d)
{
    Layout L;
    const float fr = d.frontRadius, rr = d.rearRadius, wb = d.wheelbase;
    L.frontAxle = glm::vec3(0.0f, fr, 0.5f * wb);
    L.rearAxle = glm::vec3(0.0f, rr, -0.5f * wb);
    L.rake = rad(d.rakeDegrees);
    L.axis = glm::normalize(glm::vec3(0.0f, std::cos(L.rake), -std::sin(L.rake)));
    L.seatY = d.saddle.y - 0.07f;
    float top = d.grips.y - 0.1f, len = 0.18f, swing = 0.58f, pivotY = rr + 0.1f;
    switch (d.frame) {
    case FrameStyle::Supersport: top = d.grips.y + 0.045f; len = 0.16f; swing = 0.58f; pivotY = rr + 0.11f; break;
    case FrameStyle::Naked:
    case FrameStyle::ElectricNaked: top = d.grips.y - 0.1f; swing = 0.6f; break;
    case FrameStyle::Cruiser: top = d.grips.y - 0.27f; len = 0.2f; swing = 0.6f; pivotY = rr + 0.07f; L.usd = false; L.legR = 0.0245f; break;
    case FrameStyle::Tourer: top = d.grips.y - 0.13f; len = 0.2f; swing = 0.6f; L.usd = false; L.legR = 0.0225f; break;
    case FrameStyle::Motocross:
    case FrameStyle::Enduro: top = d.grips.y - 0.11f; len = 0.2f; swing = 0.58f; pivotY = rr + 0.1f; L.legR = 0.024f; break;
    case FrameStyle::MiniBike: top = d.grips.y - 0.1f; len = 0.14f; swing = 0.44f; pivotY = rr + 0.06f; L.legR = 0.02f; break;
    case FrameStyle::StepThrough: top = d.grips.y - 0.14f; len = 0.2f; swing = 0.44f; pivotY = rr + 0.02f; L.usd = false; L.legR = 0.018f; break;
    default: break;
    }
    L.htTop = L.onAxis(top);
    L.htBot = L.onAxis(top - len);
    L.pivot = glm::vec3(0.0f, pivotY, L.rearAxle.z + swing);
    L.frontW = d.frontTyreWidth > 0.0f ? d.frontTyreWidth : 0.12f;
    L.forkX = L.frontW * 0.5f + (d.frame == FrameStyle::StepThrough ? 0.03f : 0.075f);
    // The engine sits low between the wheels, ahead of the swingarm pivot.
    L.engine = glm::vec3(0.0f, std::max(fr, rr) + 0.06f, L.pivot.z + (d.frame == FrameStyle::Cruiser ? 0.32f : 0.26f));
    if (d.frame == FrameStyle::Motocross || d.frame == FrameStyle::Enduro)
        L.engine.y += 0.03f;
    if (d.frame == FrameStyle::MiniBike)
        L.engine = glm::vec3(0.0f, rr + 0.12f, L.pivot.z + 0.16f);
    L.tankFront = L.htTop.z - 0.06f;
    L.tankBack = d.saddle.z + 0.16f;
    L.tankTop = std::max(L.htTop.y, L.seatY + 0.12f);
    L.tailEnd = L.rearAxle.z + (d.frame == FrameStyle::Cruiser ? -0.05f : 0.08f);
    return L;
}

// --- The front end: fork legs, axle, calipers and lines, clamps, bars, levers, switches, grips, mirrors on the
// bars, the lamp and dash where they ride on the forks, the front fender. Turns about the steering axis. ---
void frontEnd(MeshBuilder& mb, const BikeDesign& d, const Layout& L)
{
    const glm::vec3& A = L.frontAxle;
    const glm::vec3 up = L.axis;
    const glm::vec3 fwd = glm::normalize(glm::cross(glm::vec3(1, 0, 0), up));
    const bool sport = d.frame == FrameStyle::Supersport;
    const bool mx = d.frame == FrameStyle::Motocross || d.frame == FrameStyle::Enduro;
    const bool cruiser = d.frame == FrameStyle::Cruiser;
    const bool scooter = d.frame == FrameStyle::StepThrough;
    const float lenTop = glm::dot(L.htTop - A, up);
    const float travel = d.frontTravel;
    // Fork legs: upside-down (fat outer tube up top in the clamps, the thin gold-coloured slider below into the axle foot),
    // or conventional (chrome stanchion up top, the alloy slider below).
    const int legs = scooter ? 1 : 2;
    for (int k = 0; k < legs; ++k) {
        const float x = scooter ? L.forkX : (k ? 1.0f : -1.0f) * L.forkX;
        const glm::vec3 foot = A + glm::vec3(x, 0, 0) - up * 0.01f;
        const glm::vec3 topEnd = A + glm::vec3(x, 0, 0) + up * (lenTop + 0.015f);
        const float split = scooter ? 0.12f : L.usd ? travel + 0.11f : lenTop - travel - 0.12f; // where the tubes meet
        const glm::vec3 mid = A + glm::vec3(x, 0, 0) + up * split;
        const size_t first = mb.vertexCount();
        if (L.usd) {
            tube(mb, foot, mid + up * 0.03f, L.legR * 0.78f, L.legR * 0.78f, kGold, Material::Metal, 20);     // slider (coated)
            tube(mb, mid, topEnd, L.legR * 1.18f, L.legR * 1.18f, mx ? kCastAlloy : kDarkGrey, Material::Metal, 20); // outer tube
            tube(mb, mid - up * 0.006f, mid + up * 0.008f, L.legR * 1.24f, L.legR * 1.24f, kBlack, Material::Plain, 20); // dust seal
            // Axle foot (the bottom of the slider): a clamp block with two pinch bolts.
            obox(mb, foot + up * 0.02f, glm::vec3(0.022f, 0, 0), up * 0.045f, fwd * 0.03f, kDarkGrey, Material::Metal);
            for (int b = 0; b < 2; ++b)
                bolt(mb, foot + up * (0.005f + 0.025f * float(b)) + fwd * 0.03f, fwd, 0.004f);
            if (mx) // fork guards over the sliders
                obox(mb, foot + up * 0.16f + fwd * 0.02f, glm::vec3(0.025f, 0, 0), up * 0.12f, fwd * 0.012f, kWhite, Material::Plain);
        } else {
            tube(mb, mid - up * 0.04f, topEnd, L.legR, L.legR, kChrome, Material::Metal, 20); // stanchion
            tube(mb, foot, mid, L.legR * 1.35f, L.legR * 1.3f, cruiser ? kChrome : kCastAlloy, Material::Metal, 20); // slider
            tube(mb, mid - up * 0.01f, mid + up * 0.008f, L.legR * 1.32f, L.legR * 1.32f, kBlack, Material::Plain, 20);
            if (cruiser) // fork covers (the chrome "tins") above the lower clamp
                tube(mb, L.htBot + glm::vec3(x, 0, 0) - up * 0.06f, L.htBot + glm::vec3(x, 0, 0) + up * 0.01f, L.legR * 1.55f, L.legR * 1.5f, kChrome, Material::Metal,
                     20);
        }
        finish(mb, first, 0.08f);
        // Fork cap with its preload adjuster.
        tube(mb, topEnd, topEnd + up * 0.012f, L.legR * 1.05f, L.legR * 0.9f, kGold, Material::Metal, 12);
        // Caliper (radial four-pot) behind the leg at the disc's rim, and its line to the master cylinder.
        if (!scooter || k == 0) {
            const float discR = scooter ? 0.1f : mx ? 0.13f : 0.16f;
            const float side = x < 0.0f ? -1.0f : 1.0f;
            const glm::vec3 at = A + glm::vec3(side * (L.frontW * 0.32f + 0.012f + 0.004f), 0, 0) - fwd * (discR - 0.012f) * 0.75f + up * (discR - 0.012f) * 0.6f;
            if (scooter || mx || cruiser || side > 0.0f || d.frame != FrameStyle::MiniBike) {
                const size_t c = mb.vertexCount();
                const glm::vec3 radial = glm::normalize(at - A - glm::vec3(at.x - A.x, 0, 0));
                const glm::vec3 tang = glm::normalize(glm::cross(glm::vec3(1, 0, 0), radial));
                obox(mb, at, glm::vec3(0.016f, 0, 0), radial * 0.022f, tang * 0.05f, sport ? kGold : mx ? kDarkGrey : kBlack, Material::Metal);
                obox(mb, at + glm::vec3(side * 0.017f, 0, 0), glm::vec3(0.002f, 0, 0), radial * 0.014f, tang * 0.04f, glm::vec3(0.85f), Material::Plain); // a logo plate
                for (int b = 0; b < 2; ++b)
                    bolt(mb, at + tang * (b ? 0.045f : -0.045f) + radial * 0.02f, radial, 0.0045f);
                finish(mb, c, 0.35f);
                bentTube(mb, {at + radial * 0.02f, at + up * 0.12f + fwd * 0.01f, A + glm::vec3(x * 0.9f, 0, 0) + up * (lenTop * 0.7f) + fwd * 0.05f,
                              L.htTop + glm::vec3(side * 0.03f, 0.03f, 0.04f)},
                         0.0042f, kBlack, Material::Plain, 6);
            }
        }
    }
    // Axle.
    tube(mb, A + glm::vec3(-L.forkX - 0.02f, 0, 0), A + glm::vec3(L.forkX + 0.02f, 0, 0), 0.011f, kSteel, Material::Metal, 12);
    // Clamps: lower and upper (forged, with pinch bolts), the steering stem nut on top.
    for (int k = 0; k < 2; ++k) {
        const glm::vec3 c = k ? L.htTop : L.htBot;
        const size_t first = mb.vertexCount();
        obox(mb, c + fwd * 0.03f, glm::vec3(L.forkX + L.legR * 1.3f, 0, 0), up * (k ? 0.012f : 0.022f), fwd * 0.06f, kCastAlloy, Material::Metal);
        for (int s = -1; s <= 1; s += 2)
            bolt(mb, c + glm::vec3(float(s) * (L.forkX + L.legR * 1.3f), 0, 0) + fwd * 0.03f, glm::vec3(float(s), 0, 0), 0.004f);
        finish(mb, first, 0.3f);
    }
    tube(mb, L.htTop + up * 0.012f, L.htTop + up * 0.024f, 0.017f, kCastAlloy, Material::Metal, 6);
    // Handlebars.
    const glm::vec3 g = d.grips;
    const float hw = d.barWidth * 0.5f;
    if (sport) {
        // Clip-ons: a stub off each fork tube under the top clamp, angled down and back.
        for (int s = -1; s <= 1; s += 2) {
            const glm::vec3 clamp = L.htTop + glm::vec3(float(s) * L.forkX, 0, 0) - up * 0.035f;
            obox(mb, clamp, glm::vec3(0.028f, 0, 0), up * 0.018f, fwd * 0.03f, kBlack, Material::Metal);
            tube(mb, clamp, glm::vec3(float(s) * hw, g.y, g.z), 0.011f, kBlack, Material::Metal, 10);
        }
    } else {
        // A one-piece bar in risers on the top clamp, swept back to the grips.
        const glm::vec3 riser = L.htTop + up * (cruiser ? 0.1f : 0.04f) + fwd * 0.01f;
        for (int s = -1; s <= 1; s += 2)
            tube(mb, L.htTop + glm::vec3(float(s) * 0.035f, 0, 0), riser + glm::vec3(float(s) * 0.035f, 0, 0), cruiser ? 0.014f : 0.012f,
                 cruiser ? kChrome : kBlack, Material::Metal, 10);
        bentTube(mb, {glm::vec3(-hw, g.y, g.z), glm::vec3(-hw * 0.6f, riser.y + 0.01f, riser.z - 0.02f), glm::vec3(0.0f, riser.y + 0.015f, riser.z),
                      glm::vec3(hw * 0.6f, riser.y + 0.01f, riser.z - 0.02f), glm::vec3(hw, g.y, g.z)},
                 0.0111f, cruiser ? kChrome : mx ? kCastAlloy : kBlack, Material::Metal, 10);
        if (mx) // the bar pad
            tube(mb, glm::vec3(-0.08f, riser.y + 0.02f, riser.z), glm::vec3(0.08f, riser.y + 0.02f, riser.z), 0.022f, d.accentColour, Material::Plain, 12);
    }
    // Grips, bar-end weights, levers, switchgear, the right-hand master cylinder and the throttle.
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 inner(float(s) * (hw - 0.13f), g.y, g.z), outer(float(s) * hw, g.y, g.z);
        tube(mb, inner, outer, 0.0165f, kBlack, Material::Plain, 12);
        for (int r = 0; r < 6; ++r) // grip ribs
            tube(mb, glm::mix(inner, outer, 0.1f + 0.15f * float(r)) - glm::vec3(0.002f, 0, 0), glm::mix(inner, outer, 0.1f + 0.15f * float(r)) + glm::vec3(0.002f, 0, 0),
                 0.0175f, kBlack, Material::Plain, 12);
        tube(mb, outer, outer + glm::vec3(float(s) * 0.025f, 0, 0), 0.016f, 0.015f, kChrome, Material::Metal, 12);
        // Switch pod just inboard of the grip.
        obox(mb, inner - glm::vec3(float(s) * 0.025f, 0.0f, 0.0f), glm::vec3(0.022f, 0, 0), glm::vec3(0, 0.025f, 0), glm::vec3(0, 0, 0.028f), kBlack, Material::Plain);
        lens(mb, inner - glm::vec3(float(s) * 0.025f, -0.026f, 0.0f), glm::vec3(0.008f, 0, 0), glm::vec3(0, 0.002f, 0), glm::vec3(0, 0, 0.01f), 3.0f,
             glm::vec3(0.8f, 0.1f, 0.05f)); // the starter / kill switch
        // Lever: pivot ahead of the grip, blade curving out along it.
        const glm::vec3 piv = inner + glm::vec3(-float(s) * 0.01f, 0.0f, 0.04f);
        bentTube(mb, {piv, piv + glm::vec3(float(s) * 0.07f, -0.005f, 0.035f), piv + glm::vec3(float(s) * 0.17f, -0.01f, 0.03f)}, 0.0055f, kCastAlloy,
                 Material::Metal, 6);
        obox(mb, piv, glm::vec3(0.018f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, 0.02f), kBlack, Material::Metal);
        if (s < 0) { // right: front brake master cylinder and its reservoir
            tube(mb, piv + glm::vec3(0.03f, 0.02f, 0.0f), piv + glm::vec3(0.03f, 0.06f, -0.01f), 0.016f, glm::vec3(0.12f), Material::Plain, 12);
            tube(mb, piv + glm::vec3(0.03f, 0.06f, -0.01f), piv + glm::vec3(0.03f, 0.065f, -0.01f), 0.0165f, kCastAlloy, Material::Metal, 12);
        }
        if (!sport && !d.police && d.frame != FrameStyle::Tourer && !(mx && d.frame == FrameStyle::Motocross)) {
            // Mirrors on the bars.
            const glm::vec3 root = inner + glm::vec3(-float(s) * 0.03f, 0.02f, 0.03f);
            mirror(mb, root, root + glm::vec3(float(s) * 0.1f, scooter ? 0.15f : 0.12f, -0.01f), mx ? 0.035f : 0.055f, mx ? 0.025f : 0.035f, scooter ? kChrome : kBlack,
                   scooter ? Material::Metal : Material::Plain);
        }
    }
    // Front fender: on the sliders (road), or high on the lower clamp (motocross).
    {
        const float fR = d.frontRadius + (mx ? 0.11f : 0.035f);
        const size_t first = mb.vertexCount();
        if (mx) {
            const glm::vec3 c = L.htBot - up * 0.03f + fwd * 0.05f;
            bodyLoft(mb, {{c.z - 0.25f, c.y + 0.01f, 0.05f, 0.012f}, {c.z - 0.05f, c.y - 0.02f, 0.085f, 0.03f}, {c.z + 0.15f, c.y - 0.03f, 0.08f, 0.03f},
                          {c.z + 0.32f, c.y - 0.06f, 0.05f, 0.012f}},
                     kWhite, Material::Plain, 16);
        } else if (!scooter) {
            fender(mb, A, fR, L.frontW * 0.6f, cruiser ? -0.3f * kPi : -0.22f * kPi, cruiser ? 0.42f * kPi : 0.3f * kPi, kWhite, Material::Paint);
        }
        finish(mb, first, 0.3f);
    }
    // Lamp and dash where they ride on the forks: a naked bike's round lamp, the enduro's number-plate mask, the mini's
    // angular lamp, the cruiser's batwing fairing, the scooter's lamp in the bar cowl; the dash on top.
    const glm::vec3 lampAt = L.htBot + fwd * (d.frame == FrameStyle::MiniBike ? 0.14f : 0.17f) + up * 0.04f;
    if (d.frame == FrameStyle::Naked || d.frame == FrameStyle::ElectricNaked) {
        for (int s = -1; s <= 1; s += 2) // brackets from the fork legs
            tube(mb, L.htBot + glm::vec3(float(s) * L.forkX, 0, 0) + up * 0.02f, lampAt + glm::vec3(float(s) * 0.07f, 0, -0.04f), 0.006f, kBlack, Material::Metal, 8);
        const size_t first = mb.vertexCount();
        tube(mb, lampAt - fwd * 0.07f, lampAt + fwd * 0.01f, 0.085f, 0.09f, kBlack, Material::Paint, 32); // shell
        finish(mb, first, 0.4f);
        roundLens(mb, lampAt + fwd * 0.01f, lampAt + fwd * 0.022f, 0.08f, 0.0f, glm::vec3(1.0f));
        // The DRL ring round it.
        for (int i = 0; i < 24; ++i) {
            const float t = 2.0f * kPi * float(i) / 24.0f;
            lens(mb, lampAt + fwd * 0.024f + glm::vec3(std::cos(t) * 0.066f, std::sin(t) * 0.066f, 0.0f), glm::vec3(0.006f, 0, 0), glm::vec3(0, 0.006f, 0),
                 glm::vec3(0, 0, 0.002f), 0.0f, glm::vec3(1.0f));
        }
        // Small fly screen and the dash above the lamp.
        obox(mb, lampAt + up * 0.12f - fwd * 0.02f, glm::vec3(0.09f, 0, 0), up * 0.06f, fwd * 0.003f, kBlack, Material::Plain);
    } else if (d.frame == FrameStyle::Enduro || d.frame == FrameStyle::MiniBike) {
        const size_t first = mb.vertexCount();
        bodyLoft(mb, {{lampAt.z - 0.04f, lampAt.y, 0.1f, 0.12f}, {lampAt.z + 0.02f, lampAt.y + 0.01f, 0.11f, 0.13f}, {lampAt.z + 0.035f, lampAt.y, 0.09f, 0.1f}},
                 d.frame == FrameStyle::MiniBike ? kBlack : kWhite, d.frame == FrameStyle::MiniBike ? Material::Paint : Material::Plain, 6);
        finish(mb, first, 0.3f);
        lens(mb, lampAt + fwd * 0.04f + up * 0.01f, glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.03f, 0), glm::vec3(0, 0, 0.006f), 0.0f, glm::vec3(1.0f));
    } else if (d.frame == FrameStyle::Motocross) {
        // The front number plate, in the accent colour with a white number panel.
        const glm::vec3 c = L.htTop + fwd * 0.12f - up * 0.06f;
        obox(mb, c, glm::vec3(0.11f, 0, 0), up * 0.12f, fwd * 0.006f, kWhite, Material::Plain);
        obox(mb, c + fwd * 0.007f, glm::vec3(0.07f, 0, 0), up * 0.05f, fwd * 0.002f, d.accentColour, Material::Plain);
    } else if (cruiser) {
        // The batwing: a broad fairing on the forks with a short screen, the headlamp in its nose, the gauges inside.
        const float y = L.htTop.y - 0.02f, z = L.htTop.z + 0.08f;
        const size_t first = mb.vertexCount();
        bodyLoft(mb, {{z - 0.05f, y + 0.02f, 0.38f, 0.16f}, {z + 0.06f, y, 0.36f, 0.17f}, {z + 0.15f, y - 0.03f, 0.25f, 0.14f}, {z + 0.2f, y - 0.05f, 0.1f, 0.08f}},
                 kWhite, Material::Paint, 28);
        finish(mb, first, 0.6f);
        bodyLoft(mb, {{z + 0.1f, y + 0.14f, 0.3f, 0.008f}, {z + 0.05f, y + 0.22f, 0.28f, 0.008f}, {z + 0.01f, y + 0.29f, 0.24f, 0.006f}}, glm::vec3(0.2f),
                 Material::CarGlass, 24); // screen
        roundLens(mb, glm::vec3(0.0f, y - 0.02f, z + 0.18f), glm::vec3(0.0f, y - 0.02f, z + 0.215f), 0.085f, 0.0f, glm::vec3(1.0f));
        for (int s = -1; s <= 1; s += 2)
            roundLens(mb, glm::vec3(float(s) * 0.2f, y - 0.07f, z + 0.12f), glm::vec3(float(s) * 0.2f, y - 0.07f, z + 0.15f), 0.04f, 0.0f, glm::vec3(1.0f));
        // Gauges: four round dials and the infotainment screen in the inner fairing.
        for (int i = 0; i < 4; ++i)
            roundLens(mb, glm::vec3(-0.21f + 0.14f * float(i), y + 0.06f, z - 0.08f), glm::vec3(-0.21f + 0.14f * float(i), y + 0.065f, z - 0.085f), 0.035f, 4.0f,
                      glm::vec3(0.9f, 0.85f, 0.7f));
        lens(mb, glm::vec3(0.0f, y + 0.02f, z - 0.08f), glm::vec3(0.07f, 0, 0), glm::vec3(0, 0.04f, 0), glm::vec3(0, 0, 0.004f), 4.0f, glm::vec3(0.3f, 0.5f, 0.9f));
        for (int s = -1; s <= 1; s += 2)
            indicator(mb, glm::vec3(float(s) * 0.27f, y - 0.12f, z + 0.08f), glm::normalize(glm::vec3(float(s) * 0.5f, 0.0f, 1.0f)), 0.04f);
    } else if (scooter) {
        // The bar cowl: the headset cover with the lamp in its nose and the speedo behind.
        const glm::vec3 c = L.htTop + up * 0.08f;
        const size_t first = mb.vertexCount();
        bodyLoft(mb, {{c.z - 0.1f, c.y, 0.12f, 0.06f}, {c.z, c.y + 0.01f, 0.16f, 0.07f}, {c.z + 0.1f, c.y, 0.12f, 0.06f}, {c.z + 0.14f, c.y - 0.01f, 0.06f, 0.04f}},
                 kWhite, Material::Paint, 20);
        finish(mb, first, 0.5f);
        roundLens(mb, glm::vec3(0.0f, c.y, c.z + 0.12f), glm::vec3(0.0f, c.y, c.z + 0.155f), 0.055f, 0.0f, glm::vec3(1.0f));
        roundLens(mb, glm::vec3(0.0f, c.y + 0.065f, c.z - 0.05f), glm::vec3(0.0f, c.y + 0.072f, c.z - 0.06f), 0.05f, 4.0f, glm::vec3(0.9f, 0.85f, 0.75f));
        // The front fender rides on the fork here (it turns with the bars) and the leg shield's horn grille.
        fender(mb, A, d.frontRadius + 0.03f, L.frontW * 0.62f, -0.2f * kPi, 0.32f * kPi, kWhite, Material::Paint);
        for (int s = -1; s <= 1; s += 2)
            indicator(mb, glm::vec3(float(s) * 0.16f, c.y - 0.02f, c.z + 0.04f), glm::vec3(float(s), 0, 0.3f), 0.02f);
    }
    // Dash for the nakeds, minis, off-roaders (a small TFT or LCD on the top clamp or bar).
    if (d.frame == FrameStyle::Naked || d.frame == FrameStyle::ElectricNaked || d.frame == FrameStyle::MiniBike || d.frame == FrameStyle::Enduro) {
        const glm::vec3 c = L.htTop + up * 0.07f + fwd * 0.01f;
        obox(mb, c, glm::vec3(0.075f, 0, 0), glm::vec3(0, 0.045f, -0.012f), glm::vec3(0, 0.01f, 0.012f), kBlack, Material::Plain);
        lens(mb, c - glm::vec3(0, -0.004f, 0.013f), glm::vec3(0.066f, 0, 0), glm::vec3(0, 0.038f, -0.01f), glm::vec3(0, 0.0005f, 0.0005f), 4.0f,
             d.frame == FrameStyle::ElectricNaked ? glm::vec3(0.3f, 0.9f, 1.0f) : glm::vec3(0.9f, 0.9f, 0.95f));
    }
    // Indicators on the fork for nakeds and minis, enduro too.
    if (d.frame == FrameStyle::Naked || d.frame == FrameStyle::ElectricNaked || d.frame == FrameStyle::MiniBike || d.frame == FrameStyle::Enduro)
        for (int s = -1; s <= 1; s += 2)
            indicator(mb, L.htBot + glm::vec3(float(s) * (L.forkX + 0.03f), 0.0f, 0.0f) + fwd * 0.05f, glm::vec3(float(s), 0, 0), 0.05f);
}

// --- Rear end: the swingarm and everything that rides on it. Swings about the pivot. ---

int rearTeeth(const BikeDesign& d) { return std::clamp(int(std::lround(d.finalRatio * 15.0f)), 30, 56); }

void swingarm(MeshBuilder& mb, const BikeDesign& d, const Layout& L)
{
    const glm::vec3 P = L.pivot, A = L.rearAxle;
    const float tw = d.tyreWidth;
    const bool mx = d.frame == FrameStyle::Motocross || d.frame == FrameStyle::Enduro;
    const bool cruiser = d.frame == FrameStyle::Cruiser;
    const bool sport = d.frame == FrameStyle::Supersport;
    const float hubHalf = tw * 0.32f;
    if (d.frame == FrameStyle::StepThrough) {
        // A scooter's engine is its swingarm: the single lies almost flat ahead of the wheel, the CVT case runs back on the
        // left to the axle, the air box sits on the case, the silencer on the right, the shock on the right.
        const glm::vec3 e = P + glm::vec3(0.0f, -0.04f, -0.06f);
        single(mb, e, d, false, true);
        const size_t first = mb.vertexCount();
        const glm::vec3 caseA = e + glm::vec3(0.075f, 0.0f, 0.02f), caseB = A + glm::vec3(hubHalf + 0.05f, 0.0f, 0.0f);
        beam(mb, caseA, caseB, 0.035f, 0.085f, kCastAlloy, Material::Metal);
        for (int i = 0; i < 6; ++i) // the case's cooling fins at the front
            obox(mb, caseA + glm::vec3(0.037f, -0.06f + 0.022f * float(i), -0.02f), glm::vec3(0.004f, 0, 0), glm::vec3(0, 0.004f, 0), glm::vec3(0, 0, 0.05f),
                 kCastAlloy, Material::Metal);
        for (int i = 0; i < 8; ++i) // case bolts round its edge
            bolt(mb, glm::mix(caseA, caseB, float(i % 4) / 3.0f) + glm::vec3(0.036f, i < 4 ? 0.075f : -0.075f, 0.0f), glm::vec3(1, 0, 0), 0.005f);
        finish(mb, first, 0.5f);
        obox(mb, glm::mix(caseA, caseB, 0.45f) + glm::vec3(0.0f, 0.13f, 0.0f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.045f, 0), glm::vec3(0, 0, 0.13f), kBlack,
             Material::Plain); // air box
        tube(mb, A + glm::vec3(-hubHalf - 0.03f, 0, 0), A + glm::vec3(hubHalf + 0.06f, 0, 0), 0.012f, kSteel, Material::Metal, 10);
        // Exhaust: from the head under the engine into a black can with its chrome guard beside the wheel.
        const glm::vec3 x0 = e + glm::vec3(-0.12f, -0.09f, -0.22f), x1 = A + glm::vec3(-tw * 0.5f - 0.09f, 0.05f, 0.08f);
        tube(mb, x0, x0 + glm::vec3(-0.02f, 0.01f, -0.04f), 0.018f, kHeat, Material::Metal, 10);
        silencer(mb, x0 + glm::vec3(-0.02f, 0.01f, -0.04f), x1, 0.05f, kBlack, 20, false);
        const size_t g = mb.vertexCount();
        tube(mb, glm::mix(x0, x1, 0.2f) + glm::vec3(-0.035f, 0.025f, 0.0f), glm::mix(x0, x1, 0.8f) + glm::vec3(-0.035f, 0.025f, 0.0f), 0.025f, kChrome,
             Material::Metal, 12);
        finish(mb, g, 0.05f);
        // The rear shock on the right, up to the body; the left one on the case.
        shock(mb, A + glm::vec3(-hubHalf - 0.05f, 0.02f, 0.05f), A + glm::vec3(-hubHalf - 0.05f, 0.3f, 0.16f), 0.024f, glm::vec3(0.75f, 0.1f, 0.08f), false);
        shock(mb, caseB + glm::vec3(0.0f, 0.06f, 0.03f), caseB + glm::vec3(0.0f, 0.32f, 0.12f), 0.024f, glm::vec3(0.75f, 0.1f, 0.08f), false);
        // The hugger (inner rear fender) on the case.
        fender(mb, A, d.rearRadius + 0.025f, tw * 0.55f, 0.05f * kPi, 0.4f * kPi, kBlack, Material::Plain);
        return;
    }
    const float armX = tw * 0.5f + 0.045f;
    const glm::vec3 armColour = cruiser ? kBlack : mx ? kCastAlloy : (sport ? kCastAlloy : kDarkGrey);
    const Material armM = Material::Metal;
    const size_t first = mb.vertexCount();
    for (int s = -1; s <= 1; s += 2) {
        const float x = float(s) * armX;
        const glm::vec3 a = P + glm::vec3(float(s) * (armX + 0.015f), 0.0f, 0.0f), b = A + glm::vec3(x, 0.0f, 0.0f);
        if (cruiser) {
            tube(mb, a, b, 0.024f, kBlack, Material::Metal, 14);
        } else if (d.shaftDrive && s > 0) {
            // The shaft's tube on the left, ending in the bevel box at the hub.
            tube(mb, a, b + glm::vec3(0.0f, 0.0f, 0.12f), 0.038f, 0.034f, kCastAlloy, Material::Metal, 20);
            tube(mb, b + glm::vec3(0.01f, 0, 0), b + glm::vec3(0.06f, 0, 0), 0.075f, 0.065f, kCastAlloy, Material::Metal, 24);
            for (int i = 0; i < 6; ++i)
                bolt(mb, b + glm::vec3(0.06f, 0, 0) + glm::vec3(0, std::cos(float(i)), std::sin(float(i))) * 0.05f, glm::vec3(1, 0, 0), 0.006f);
            // The torque rod (the parallelogram link) under it.
            tube(mb, a + glm::vec3(0.0f, -0.09f, -0.02f), b + glm::vec3(0.0f, -0.07f, 0.06f), 0.011f, kDarkGrey, Material::Metal, 10);
        } else {
            // A tapered box arm, tallest at the pivot; a sport bike's is braced underneath.
            const glm::vec3 mid = glm::mix(a, b, 0.5f);
            beam(mb, a, mid, 0.02f, mx ? 0.045f : 0.055f, armColour, armM);
            beam(mb, mid, b + glm::vec3(0.0f, 0.0f, -0.03f), 0.018f, mx ? 0.033f : 0.04f, armColour, armM);
            if (sport)
                beam(mb, a + glm::vec3(0.0f, -0.05f, -0.03f), mid + glm::vec3(0.0f, -0.04f, 0.0f), 0.015f, 0.02f, armColour, armM);
        }
        // Axle block and chain adjuster at the end.
        obox(mb, b + glm::vec3(float(s) * 0.006f, 0.0f, -0.01f), glm::vec3(0.012f, 0, 0), glm::vec3(0, 0.022f, 0), glm::vec3(0, 0, 0.03f), kBlack, Material::Metal);
        bolt(mb, b + glm::vec3(float(s) * 0.02f, 0, 0), glm::vec3(float(s), 0, 0), 0.012f, kCastAlloy);
        if (sport) // paddock-stand bobbins
            tube(mb, b + glm::vec3(float(s) * 0.02f, 0.0f, 0.12f), b + glm::vec3(float(s) * 0.045f, 0.0f, 0.12f), 0.012f, d.accentColour, Material::Plain, 12);
    }
    // Cross brace, pivot shaft and its nuts, the axle.
    beam(mb, P + glm::vec3(-armX, 0.0f, -0.12f), P + glm::vec3(armX, 0.0f, -0.12f), 0.02f, 0.03f, armColour, armM);
    tube(mb, P + glm::vec3(-armX - 0.04f, 0, 0), P + glm::vec3(armX + 0.04f, 0, 0), 0.013f, kSteel, Material::Metal, 12);
    for (int s = -1; s <= 1; s += 2)
        bolt(mb, P + glm::vec3(float(s) * (armX + 0.04f), 0, 0), glm::vec3(float(s), 0, 0), 0.016f);
    tube(mb, A + glm::vec3(-armX - 0.02f, 0, 0), A + glm::vec3(armX + 0.02f, 0, 0), 0.0125f, kSteel, Material::Metal, 12);
    finish(mb, first, cruiser ? 0.25f : 0.35f);
    // Drive: the chain (or the belt) on the left, from the gearbox sprocket just ahead of the pivot to the wheel's.
    const float x = hubHalf + 0.018f;
    const glm::vec3 C = glm::vec3(x, P.y + 0.012f, P.z + 0.075f);
    if (d.beltDrive) {
        const float rR = 0.15f, fR = 0.045f;
        const glm::vec3 dir = glm::normalize(glm::vec3(0.0f, A.y - C.y, A.z - C.z));
        const glm::vec3 n = glm::normalize(glm::cross(glm::vec3(1, 0, 0), dir));
        for (int s = -1; s <= 1; s += 2) {
            const glm::vec3 a = C + n * (float(s) * fR), b = glm::vec3(x, A.y, A.z) + n * (float(s) * rR);
            obox(mb, 0.5f * (a + b), glm::vec3(0.014f, 0, 0), n * 0.003f, 0.5f * (b - a), kRubber, Material::Plain);
        }
        tube(mb, C - glm::vec3(0.014f, 0, 0), C + glm::vec3(0.014f, 0, 0), fR, kCastAlloy, Material::Metal, 20);
        // The belt guard over the top run.
        obox(mb, glm::mix(C, glm::vec3(x, A.y, A.z), 0.55f) + n * (rR + 0.02f) + glm::vec3(0.008f, 0, 0), glm::vec3(0.022f, 0, 0), n * 0.004f,
             0.32f * (glm::vec3(x, A.y, A.z) - C), cruiser ? kChrome : kBlack, Material::Metal);
    } else if (!d.shaftDrive) {
        const float pitchR = 0.0159f * float(rearTeeth(d)) / (2.0f * kPi);
        const float frontR = 0.0159f * (d.frame == FrameStyle::MiniBike ? 14.0f : 15.0f) / (2.0f * kPi);
        chain(mb, C, frontR, glm::vec3(x, A.y, A.z), pitchR, x);
        sprocket(mb, C, frontR, d.frame == FrameStyle::MiniBike ? 14 : 15, 0.006f, glm::vec3(0.4f), Material::Metal, 0.012f);
        // Chain guard over the top run, the slider on the arm by the pivot.
        const glm::vec3 dir = glm::normalize(glm::vec3(0.0f, A.y - C.y, A.z - C.z));
        const glm::vec3 n = glm::normalize(glm::cross(glm::vec3(1, 0, 0), dir));
        obox(mb, glm::mix(C, glm::vec3(x, A.y, A.z), 0.55f) + n * (pitchR * 0.9f + 0.02f), glm::vec3(0.02f, 0, 0), n * 0.003f, 0.3f * (glm::vec3(x, A.y, A.z) - C),
             kBlack, Material::Plain);
        obox(mb, C + glm::vec3(0.0f, 0.0f, -0.12f) + n * 0.012f, glm::vec3(0.016f, 0, 0), n * 0.012f, dir * 0.08f, kBlack, Material::Plain);
        if (mx) // the chain guide under the arm
            obox(mb, glm::mix(C, glm::vec3(x, A.y, A.z), 0.6f) - n * (pitchR + 0.012f), glm::vec3(0.02f, 0, 0), n * 0.03f, dir * 0.06f, kBlack, Material::Plain);
    }
    // Rear brake: the caliper on its hanger at the disc on the right, ahead of the axle below the arm; its line along the arm.
    {
        const float discR = mx ? 0.11f : d.frame == FrameStyle::MiniBike ? 0.1f : 0.12f;
        const float t = 0.72f * kPi;
        const glm::vec3 radial(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
        const glm::vec3 at = A + glm::vec3(-(hubHalf + 0.012f), 0, 0) + radial * (discR - 0.014f);
        const size_t c = mb.vertexCount();
        obox(mb, at, glm::vec3(0.016f, 0, 0), radial * 0.02f, tang * 0.035f, kBlack, Material::Metal);
        beam(mb, A + glm::vec3(-armX + 0.01f, 0, 0), at + glm::vec3(-0.012f, 0.0f, 0.0f), 0.004f, 0.018f, kCastAlloy, Material::Metal); // hanger
        finish(mb, c, 0.35f);
        bentTube(mb, {at + radial * 0.02f, glm::mix(at, P, 0.4f) + glm::vec3(-armX + 0.03f, 0.05f, 0.0f), P + glm::vec3(-armX + 0.03f, 0.06f, 0.06f)}, 0.004f,
                 kBlack, Material::Plain, 6);
    }
    // Hugger over the front of the tyre (road bikes), or nothing (the dirt bike's fender is on the frame).
    if (!mx && !cruiser)
        fender(mb, A, d.rearRadius + 0.03f, tw * 0.56f, 0.02f * kPi, 0.42f * kPi, kBlack, Material::Plain);
    // Twin shocks on the cruiser, from the arm ends up under the bags.
    if (cruiser)
        for (int s = -1; s <= 1; s += 2)
            shock(mb, A + glm::vec3(float(s) * armX, 0.03f, 0.08f), A + glm::vec3(float(s) * armX, 0.29f, 0.2f), 0.028f, kChrome, false);
}

// --- The chassis: frame, engine, exhaust, tank, seat, bodywork, lamps, pegs, stands, plate, cases. ---

// A seat: a lofted pad with its piping along the top edges and a darker panel down the sides.
void motoSeat(MeshBuilder& mb, const std::vector<Section>& s, bool stitched)
{
    bodyLoft(mb, s, kSeat, Material::Plain, 20);
    if (!stitched || s.size() < 2)
        return;
    for (int side = -1; side <= 1; side += 2) {
        std::vector<glm::vec3> line;
        for (const Section& q : s)
            line.push_back(glm::vec3(float(side) * q.w * 0.72f, q.y + q.h * 0.7f, q.z));
        bentTube(mb, line, 0.0025f, glm::vec3(0.18f, 0.18f, 0.19f), Material::Plain, 4);
    }
}

// A licence plate on its hanger, the plate lamp above it and the rear indicators beside it.
void plate(MeshBuilder& mb, const glm::vec3& c, float tiltBack, bool indicators)
{
    const glm::vec3 up(0.0f, std::cos(tiltBack), -std::sin(tiltBack)), back(0.0f, -std::sin(tiltBack) * 0.0f - std::sin(tiltBack), -std::cos(tiltBack));
    (void)back;
    obox(mb, c, glm::vec3(0.1f, 0, 0), up * 0.06f, glm::vec3(0, 0, 0.004f), kBlack, Material::Plain);
    obox(mb, c - glm::vec3(0, 0, 0.005f), glm::vec3(0.092f, 0, 0), up * 0.052f, glm::vec3(0, 0, 0.0015f), glm::vec3(0.92f, 0.92f, 0.88f), Material::Sign);
    lens(mb, c + up * 0.07f - glm::vec3(0, 0, 0.01f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.006f, 0), glm::vec3(0, 0, 0.008f), 0.0f, glm::vec3(1.0f));
    if (indicators)
        for (int s = -1; s <= 1; s += 2)
            indicator(mb, c + up * 0.07f + glm::vec3(float(s) * 0.03f, 0.0f, 0.0f), glm::normalize(glm::vec3(float(s), 0.1f, -0.2f)), 0.09f);
}

// A rounded box (a superellipsoid: e near 0 is a box, 1 an ellipsoid): panniers, top boxes, batteries, airboxes.
void softBox(MeshBuilder& mb, const glm::vec3& c, const glm::vec3& half, const glm::vec3& colour, Material m, float e = 0.25f, int nu = 14, int nv = 28)
{
    auto pw = [](float v, float k) { return std::copysign(std::pow(std::abs(v), k), v); };
    const uint32_t base = uint32_t(mb.vertexCount());
    for (int i = 0; i <= nu; ++i) {
        const float u = -0.5f * kPi + kPi * float(i) / float(nu);
        for (int j = 0; j <= nv; ++j) {
            const float v = -kPi + 2.0f * kPi * float(j) / float(nv);
            redline::Vertex vt{};
            vt.position = c + glm::vec3(half.x * pw(std::cos(u), e) * pw(std::cos(v), e), half.y * pw(std::sin(u), e), half.z * pw(std::cos(u), e) * pw(std::sin(v), e));
            const glm::vec3 n(pw(std::cos(u), 2.0f - e) * pw(std::cos(v), 2.0f - e) / half.x, pw(std::sin(u), 2.0f - e) / half.y,
                              pw(std::cos(u), 2.0f - e) * pw(std::sin(v), 2.0f - e) / half.z);
            vt.normal = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0.0f, u > 0.0f ? 1.0f : -1.0f, 0.0f);
            vt.color = colour;
            vt.material = float(m);
            mb.vertex(vt);
        }
    }
    const uint32_t row = uint32_t(nv + 1);
    for (int i = 0; i < nu; ++i)
        for (int j = 0; j < nv; ++j) {
            const uint32_t a = base + uint32_t(i) * row + uint32_t(j), b = a + row;
            mb.addTriangle(a, a + 1, b);
            mb.addTriangle(a + 1, b + 1, b);
        }
}

// A hard case (a pannier or a top box): a rounded box in the paint, its lid line, hinges and lock.
void hardCase(MeshBuilder& mb, const glm::vec3& c, const glm::vec3& half, bool paint)
{
    const size_t first = mb.vertexCount();
    softBox(mb, c, half, paint ? kWhite : kDarkGrey, paint ? Material::Paint : Material::Plain, 0.3f);
    finish(mb, first, 0.5f);
    // The lid seam: a dark band round it a third of the way down; the lock and the hinges on the outside.
    softBox(mb, c + glm::vec3(0.0f, half.y * 0.3f, 0.0f), glm::vec3(half.x * 1.01f, 0.004f, half.z * 1.01f), kBlack, Material::Plain, 0.3f, 4, 28);
    const float out = c.x > 0.0f ? 1.0f : c.x < 0.0f ? -1.0f : 0.0f;
    const glm::vec3 face = out != 0.0f ? glm::vec3(out * half.x, half.y * 0.32f, 0.0f) : glm::vec3(0.0f, half.y * 0.32f, -half.z);
    const glm::vec3 n = out != 0.0f ? glm::vec3(out, 0, 0) : glm::vec3(0, 0, -1);
    const size_t lock = mb.vertexCount();
    tube(mb, c + face, c + face + n * 0.01f, 0.012f, kChrome, Material::Metal, 12);
    finish(mb, lock, 0.05f);
}

// The exhaust's silencer (and the link pipe to it) on the right for each engine.
void exhaust(MeshBuilder& mb, const BikeDesign& d, const Layout& L)
{
    const glm::vec3& e = L.engine;
    const glm::vec3& P = L.pivot;
    const float rr = d.rearRadius;
    const size_t first = mb.vertexCount();
    switch (d.engine) {
    case EngineLayout::InlineFour:
    case EngineLayout::ParallelTwin: {
        // Collector under the engine, a link pipe up past the pivot, a short hexagonal can by the wheel.
        const glm::vec3 from = e + glm::vec3(-0.06f, -0.17f, -0.3f);
        const glm::vec3 link = glm::vec3(-0.14f, rr + 0.0f, P.z - 0.04f);
        bentTube(mb, {from, glm::mix(from, link, 0.5f) + glm::vec3(0.0f, -0.03f, 0.0f), link}, 0.034f, kTitanium, Material::Metal, 14);
        silencer(mb, link, glm::vec3(-0.17f, rr + 0.13f, P.z - (d.engine == EngineLayout::InlineFour ? 0.34f : 0.4f)), 0.06f,
                 d.engine == EngineLayout::InlineFour ? kTitanium : kBlack, 6, true);
        break;
    }
    case EngineLayout::VTwin:
        if (d.frame == FrameStyle::Cruiser) {
            // Two slash-cut mufflers low on the right, under the bag.
            const glm::vec3 a0 = e + glm::vec3(-0.16f, -0.13f, -0.3f), a1 = e + glm::vec3(-0.17f, -0.07f, -0.33f);
            silencer(mb, a0, glm::vec3(-0.19f, rr - 0.04f, L.rearAxle.z - 0.22f), 0.045f, kChrome, 24, false);
            silencer(mb, a1, glm::vec3(-0.2f, rr + 0.08f, L.rearAxle.z - 0.2f), 0.045f, kChrome, 24, false);
        } else {
            // The L-twin's stacked pair of short cans low on the right.
            const glm::vec3 a0 = e + glm::vec3(-0.08f, -0.17f, -0.22f), a1 = e + glm::vec3(-0.09f, -0.05f, -0.22f);
            const glm::vec3 j = glm::vec3(-0.13f, rr - 0.08f, P.z - 0.02f);
            bentTube(mb, {a0, j}, 0.026f, kHeat, Material::Metal, 12);
            bentTube(mb, {a1, a1 + glm::vec3(-0.03f, -0.08f, -0.05f), j}, 0.026f, kHeat, Material::Metal, 12);
            silencer(mb, j, j + glm::vec3(-0.02f, 0.06f, -0.33f), 0.05f, kBlack, 20, true);
            silencer(mb, j + glm::vec3(0.0f, 0.1f, 0.0f), j + glm::vec3(-0.02f, 0.16f, -0.33f), 0.045f, kBlack, 20, true);
        }
        break;
    case EngineLayout::Boxer: {
        const glm::vec3 from = e + glm::vec3(0.0f, -0.22f, -0.15f);
        const glm::vec3 link = glm::vec3(-0.16f, rr - 0.04f, P.z - 0.06f);
        bentTube(mb, {from, glm::mix(from, link, 0.5f) + glm::vec3(0.0f, -0.04f, 0.0f), link}, 0.035f, kSteel, Material::Metal, 14);
        silencer(mb, link, glm::vec3(-0.2f, rr + 0.12f, P.z - 0.5f), 0.065f, kSteel, 24, false);
        break;
    }
    case EngineLayout::TwoStroke: {
        const glm::vec3 from = e + glm::vec3(-0.12f, 0.12f, -0.3f);
        silencer(mb, from, glm::vec3(-0.13f, d.saddle.y - 0.12f, L.rearAxle.z + 0.05f), 0.042f, kCastAlloy, 20, true);
        break;
    }
    case EngineLayout::Single:
        if (d.frame == FrameStyle::MiniBike) {
            const glm::vec3 from = e + glm::vec3(-0.12f, -0.09f, -0.22f);
            silencer(mb, from + glm::vec3(-0.01f, 0.02f, -0.03f), glm::vec3(-0.15f, rr + 0.12f, L.rearAxle.z + 0.12f), 0.05f, kBlack, 20, false);
            bentTube(mb, {from, from + glm::vec3(-0.01f, 0.02f, -0.03f)}, 0.02f, kHeat, Material::Metal, 10);
        } else if (d.frame != FrameStyle::StepThrough) {
            const glm::vec3 from = e + glm::vec3(-0.12f, 0.22f, -0.3f);
            silencer(mb, from, glm::vec3(-0.13f, d.saddle.y - 0.06f, L.rearAxle.z + 0.0f), 0.048f, kCastAlloy, 20, true);
        }
        break;
    default:
        break;
    }
    finish(mb, first, 0.25f);
}

// Footpegs (knurled, on their hangers), the gear lever (left) and brake pedal (right), the pillion pegs.
void controlsAndPegs(MeshBuilder& mb, const BikeDesign& d, const Layout& L)
{
    const glm::vec3 pg = d.pegs;
    const bool cruiser = d.frame == FrameStyle::Cruiser;
    const bool mx = d.frame == FrameStyle::Motocross || d.frame == FrameStyle::Enduro;
    if (d.frame == FrameStyle::StepThrough) {
        // The floor: rubber strips on the flat board; the passenger's fold-out pegs under the seat.
        for (int i = 0; i < 6; ++i)
            obox(mb, glm::vec3(-0.08f + 0.032f * float(i), pg.y + 0.012f, pg.z), glm::vec3(0.008f, 0, 0), glm::vec3(0, 0.004f, 0), glm::vec3(0, 0, 0.16f), kRubber,
                 Material::Plain);
        for (int s = -1; s <= 1; s += 2)
            tube(mb, glm::vec3(float(s) * 0.16f, pg.y + 0.02f, d.saddle.z + 0.05f), glm::vec3(float(s) * 0.21f, pg.y + 0.02f, d.saddle.z + 0.03f), 0.01f, kBlack,
                 Material::Plain, 8);
        return;
    }
    for (int s = -1; s <= 1; s += 2) {
        const float side = float(s);
        if (cruiser) {
            // Floorboards on their rubber mounts.
            obox(mb, glm::vec3(side * pg.x, pg.y, pg.z), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.14f), kChrome, Material::Metal);
            for (int i = 0; i < 5; ++i)
                obox(mb, glm::vec3(side * pg.x, pg.y + 0.013f, pg.z - 0.1f + 0.05f * float(i)), glm::vec3(0.046f, 0, 0), glm::vec3(0, 0.004f, 0),
                     glm::vec3(0, 0, 0.012f), kRubber, Material::Plain);
            tube(mb, glm::vec3(side * (pg.x - 0.05f), pg.y, pg.z), glm::vec3(side * 0.1f, pg.y + 0.02f, pg.z - 0.04f), 0.012f, kChrome, Material::Metal, 8);
        } else {
            const glm::vec3 peg(side * pg.x, pg.y, pg.z);
            tube(mb, peg - glm::vec3(side * 0.04f, 0, 0), peg + glm::vec3(side * 0.05f, 0, 0), mx ? 0.014f : 0.011f, mx ? kSteel : kCastAlloy, Material::Metal, 10);
            for (int r = 0; r < 5; ++r) // knurling / cleats
                tube(mb, peg + glm::vec3(side * (-0.02f + 0.015f * float(r)), 0, 0), peg + glm::vec3(side * (-0.017f + 0.015f * float(r)), 0, 0),
                     mx ? 0.017f : 0.013f, kDarkGrey, Material::Metal, 6);
            // The hanger plate up to the frame (the rearset on a sport bike, with its heel guard).
            beam(mb, peg - glm::vec3(side * 0.04f, 0, 0), glm::vec3(side * (pg.x - 0.05f), pg.y + 0.11f, pg.z - 0.03f), 0.004f, 0.025f,
                 d.frame == FrameStyle::Supersport ? kCastAlloy : kBlack, Material::Metal);
            if (d.frame == FrameStyle::Supersport || d.frame == FrameStyle::Naked)
                obox(mb, peg + glm::vec3(-side * 0.035f, 0.05f, -0.06f), glm::vec3(0.003f, 0, 0), glm::vec3(0, 0.04f, 0), glm::vec3(0, 0, 0.045f), kCastAlloy,
                     Material::Metal);
        }
        // Gear lever ahead of the left peg; brake pedal ahead of the right one (a heel-toe shifter on the cruiser).
        const glm::vec3 root(side * (pg.x - 0.04f), pg.y + 0.02f, pg.z + (cruiser ? -0.05f : 0.0f));
        const glm::vec3 tip(side * (pg.x + 0.02f), pg.y + (s > 0 ? 0.04f : 0.0f), pg.z + (cruiser ? 0.2f : 0.17f));
        bentTube(mb, {root, glm::mix(root, tip, 0.6f) + glm::vec3(0.0f, -0.015f, 0.0f), tip}, 0.006f, mx ? kSteel : kCastAlloy, Material::Metal, 8);
        tube(mb, tip - glm::vec3(side * 0.005f, 0, 0), tip + glm::vec3(side * 0.035f, 0, 0), 0.008f, kBlack, Material::Plain, 8);
        if (s < 0) // the rear master cylinder behind the brake pedal
            tube(mb, root + glm::vec3(0.02f, 0.05f, -0.02f), root + glm::vec3(0.02f, 0.11f, -0.04f), 0.01f, kDarkGrey, Material::Metal, 10);
        if (d.pillion && !cruiser) {
            const glm::vec3 pp(side * (pg.x + 0.02f), pg.y + 0.09f, pg.z - 0.34f);
            tube(mb, pp - glm::vec3(side * 0.03f, 0, 0), pp + glm::vec3(side * 0.05f, 0, 0), 0.01f, kBlack, Material::Plain, 8);
            beam(mb, pp - glm::vec3(side * 0.03f, 0, 0), glm::vec3(side * (pg.x - 0.03f), pp.y + 0.12f, pp.z - 0.04f), 0.004f, 0.018f, kDarkGrey, Material::Metal);
        }
    }
    // The side stand, folded up under the left peg.
    tube(mb, glm::vec3(0.1f, pg.y - 0.03f, pg.z + 0.08f), glm::vec3(0.15f, pg.y - 0.07f, pg.z - 0.2f), 0.011f, kBlack, Material::Metal, 8);
    obox(mb, glm::vec3(0.15f, pg.y - 0.07f, pg.z - 0.21f), glm::vec3(0.02f, 0, 0), glm::vec3(0, 0.004f, 0), glm::vec3(0, 0, 0.025f), kBlack, Material::Metal);
}

// A steel trellis: two rails (top and bottom) each side and the triangles between them.
void trellis(MeshBuilder& mb, const glm::vec3& head0, const glm::vec3& head1, const glm::vec3& backTop, const glm::vec3& backBottom, int bays,
             const glm::vec3& colour, Material m)
{
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 side(float(s), 1.0f, 1.0f);
        const glm::vec3 t0 = head0 + glm::vec3(float(s) * 0.035f, 0, 0), b0 = head1 + glm::vec3(float(s) * 0.035f, 0, 0);
        const glm::vec3 t1 = backTop * side, b1 = backBottom * side;
        tube(mb, t0, t1, 0.013f, colour, m, 10);
        tube(mb, b0, b1, 0.013f, colour, m, 10);
        for (int i = 0; i < bays; ++i) {
            const glm::vec3 a = glm::mix(t0, t1, float(i) / float(bays)), b = glm::mix(b0, b1, (float(i) + 0.5f) / float(bays));
            const glm::vec3 c = glm::mix(t0, t1, float(i + 1) / float(bays));
            tube(mb, a, b, 0.011f, colour, m, 8);
            tube(mb, b, c, 0.011f, colour, m, 8);
        }
    }
    // Cross tubes across the back.
    tube(mb, backTop * glm::vec3(-1, 1, 1), backTop, 0.012f, colour, m, 8);
}

void chassis(MeshBuilder& mb, const BikeDesign& d, const Layout& L)
{
    const FrameStyle f = d.frame;
    const bool sport = f == FrameStyle::Supersport;
    const bool naked = f == FrameStyle::Naked || f == FrameStyle::ElectricNaked;
    const bool cruiser = f == FrameStyle::Cruiser;
    const bool tourer = f == FrameStyle::Tourer;
    const bool mx = f == FrameStyle::Motocross || f == FrameStyle::Enduro;
    const bool mini = f == FrameStyle::MiniBike;
    const bool scooter = f == FrameStyle::StepThrough;
    const glm::vec3& e = L.engine;
    const glm::vec3& P = L.pivot;
    const glm::vec3& A = L.rearAxle;
    const float rr = d.rearRadius, tw = d.tyreWidth;
    const float seatY = L.seatY;
    const glm::vec3 W = kWhite; // painted parts are white, tinted by the frame colour per instance
    const Material PT = Material::Paint;

    // Head tube.
    {
        const size_t first = mb.vertexCount();
        tube(mb, L.htBot - L.axis * 0.01f, L.htTop - L.axis * 0.012f, 0.033f, sport || mx ? kCastAlloy : kBlack, Material::Metal, 18);
        finish(mb, first, 0.4f);
    }

    // Frame.
    {
        const size_t first = mb.vertexCount();
        const glm::vec3 hMid = glm::mix(L.htBot, L.htTop, 0.5f);
        if (sport || tourer) {
            // Twin aluminium spars from the head round the engine to the pivot plates; the subframe back to the tail.
            const glm::vec3 spar = sport ? kCastAlloy : kDarkGrey;
            for (int s = -1; s <= 1; s += 2) {
                const float x = float(s) * (tourer ? 0.15f : 0.12f);
                const glm::vec3 a = hMid + glm::vec3(float(s) * 0.04f, 0.0f, -0.02f);
                const glm::vec3 m = glm::vec3(x, e.y + 0.28f, e.z + 0.05f);
                const glm::vec3 b = glm::vec3(x, P.y + 0.13f, P.z + 0.03f);
                beam(mb, a, m, 0.02f, 0.055f, spar, Material::Metal);
                beam(mb, m, b, 0.02f, 0.05f, spar, Material::Metal);
                beam(mb, b + glm::vec3(0, 0.03f, 0), glm::vec3(x, P.y - 0.12f, P.z + 0.01f), 0.022f, 0.045f, spar, Material::Metal); // pivot plate
                // Engine hanger down to the front of the crankcase.
                beam(mb, a + glm::vec3(0, -0.04f, -0.02f), e + glm::vec3(float(s) * 0.1f, 0.1f, 0.12f), 0.01f, 0.02f, spar, Material::Metal);
                // Subframe: two rails back under the seat to the tail.
                tube(mb, b + glm::vec3(0, 0.03f, -0.02f), glm::vec3(x * 0.55f, seatY - 0.06f, L.tailEnd + 0.18f), 0.011f, kDarkGrey, Material::Metal, 8);
                tube(mb, glm::vec3(x, P.y - 0.02f, P.z - 0.02f), glm::vec3(x * 0.6f, seatY - 0.1f, d.saddle.z - 0.15f), 0.01f, kDarkGrey, Material::Metal, 8);
            }
        } else if (naked) {
            trellis(mb, L.htTop - L.axis * 0.03f, L.htBot + L.axis * 0.01f, glm::vec3(0.12f, seatY - 0.07f, P.z + 0.06f), glm::vec3(0.13f, P.y + 0.12f, P.z + 0.05f), 4,
                    f == FrameStyle::ElectricNaked ? kBlack : W, f == FrameStyle::ElectricNaked ? Material::Metal : PT);
            // The subframe (cast alloy) back to the tail.
            for (int s = -1; s <= 1; s += 2)
                beam(mb, glm::vec3(float(s) * 0.11f, seatY - 0.07f, P.z + 0.04f), glm::vec3(float(s) * 0.06f, seatY - 0.03f, L.tailEnd + 0.15f), 0.008f, 0.02f, kBlack,
                     Material::Metal);
            // Pivot plates on the engine.
            for (int s = -1; s <= 1; s += 2)
                beam(mb, glm::vec3(float(s) * 0.13f, P.y + 0.14f, P.z + 0.04f), glm::vec3(float(s) * 0.13f, P.y - 0.1f, P.z), 0.015f, 0.035f, kCastAlloy, Material::Metal);
        } else if (cruiser) {
            // The steel cradle: a backbone under the tank, twin down tubes, rails under the engine back to the pivot, the
            // rear frame up to the fender struts.
            tube(mb, L.htTop - L.axis * 0.02f, glm::vec3(0.0f, seatY - 0.05f, d.saddle.z + 0.12f), 0.024f, kBlack, Material::Metal, 12);
            for (int s = -1; s <= 1; s += 2) {
                const float x = float(s) * 0.09f;
                bentTube(mb, {L.htBot + glm::vec3(x * 0.4f, 0, 0), glm::vec3(x, e.y - 0.05f, e.z + 0.3f), glm::vec3(x, e.y - 0.2f, e.z + 0.15f),
                              glm::vec3(x, e.y - 0.21f, P.z + 0.05f), glm::vec3(x * 1.3f, P.y, P.z)},
                         0.017f, kBlack, Material::Metal, 10);
                tube(mb, glm::vec3(x * 1.3f, P.y, P.z), glm::vec3(x * 0.5f, seatY - 0.06f, d.saddle.z + 0.1f), 0.017f, kBlack, Material::Metal, 10);
                tube(mb, glm::vec3(x * 0.5f, seatY - 0.06f, d.saddle.z + 0.1f), glm::vec3(float(s) * (tw * 0.6f + 0.03f), rr + 0.18f, A.z - 0.05f), 0.014f, kBlack,
                     Material::Metal, 10);
            }
            // Highway bar round the front of the engine.
            bentTube(mb, {glm::vec3(-0.08f, e.y + 0.18f, e.z + 0.32f), glm::vec3(-0.3f, e.y + 0.1f, e.z + 0.34f), glm::vec3(-0.3f, e.y - 0.12f, e.z + 0.28f),
                          glm::vec3(-0.09f, e.y - 0.2f, e.z + 0.2f)},
                     0.016f, kChrome, Material::Metal, 12);
            bentTube(mb, {glm::vec3(0.08f, e.y + 0.18f, e.z + 0.32f), glm::vec3(0.3f, e.y + 0.1f, e.z + 0.34f), glm::vec3(0.3f, e.y - 0.12f, e.z + 0.28f),
                          glm::vec3(0.09f, e.y - 0.2f, e.z + 0.2f)},
                     0.016f, kChrome, Material::Metal, 12);
        } else if (mx) {
            // A perimeter frame: twin spars from the head to the pivot, a single down tube splitting under the engine,
            // the cradle rails back up to the pivot; the subframe in alloy back to the fender.
            const glm::vec3 fc = f == FrameStyle::Enduro ? W : kCastAlloy;
            const Material fm = f == FrameStyle::Enduro ? PT : Material::Metal;
            tube(mb, L.htBot, glm::vec3(0.0f, e.y - 0.05f, e.z + 0.2f), 0.018f, fc, fm, 12);
            for (int s = -1; s <= 1; s += 2) {
                const float x = float(s) * 0.11f;
                beam(mb, hMid + glm::vec3(float(s) * 0.03f, 0, 0), glm::vec3(x, P.y + 0.15f, P.z + 0.05f), 0.014f, 0.032f, fc, fm);
                beam(mb, glm::vec3(x, P.y + 0.17f, P.z + 0.05f), glm::vec3(x, P.y - 0.1f, P.z + 0.02f), 0.017f, 0.04f, fc, fm);
                bentTube(mb, {glm::vec3(0.0f, e.y - 0.05f, e.z + 0.2f), glm::vec3(x * 0.6f, e.y - 0.15f, e.z + 0.12f), glm::vec3(x * 0.6f, e.y - 0.15f, P.z + 0.06f),
                              glm::vec3(x, P.y - 0.1f, P.z + 0.02f)},
                         0.014f, fc, fm, 10);
                tube(mb, glm::vec3(x, P.y + 0.15f, P.z + 0.04f), glm::vec3(float(s) * 0.07f, seatY - 0.06f, L.tailEnd + 0.12f), 0.011f, kCastAlloy, Material::Metal, 8);
                tube(mb, glm::vec3(x, P.y + 0.0f, P.z + 0.0f), glm::vec3(float(s) * 0.07f, seatY - 0.1f, d.saddle.z - 0.2f), 0.01f, kCastAlloy, Material::Metal, 8);
            }
            // The skid plate under the frame rails.
            obox(mb, glm::vec3(0.0f, e.y - 0.17f, e.z - 0.02f), glm::vec3(0.075f, 0, 0), glm::vec3(0, 0.004f, 0), glm::vec3(0, 0, 0.17f), kBlack, Material::Plain);
        } else if (mini) {
            // A pressed-steel backbone: one deep box from the head down to the pivot, the engine hung under it.
            beam(mb, hMid, glm::vec3(0.0f, P.y + 0.18f, P.z + 0.08f), 0.035f, 0.06f, W, PT);
            beam(mb, glm::vec3(0.0f, P.y + 0.2f, P.z + 0.08f), glm::vec3(0.0f, P.y - 0.03f, P.z + 0.02f), 0.06f, 0.04f, W, PT);
            for (int s = -1; s <= 1; s += 2)
                tube(mb, glm::vec3(float(s) * 0.05f, P.y + 0.14f, P.z + 0.06f), glm::vec3(float(s) * 0.06f, seatY - 0.05f, L.tailEnd + 0.12f), 0.011f, kBlack,
                     Material::Metal, 8);
        } else if (scooter) {
            // An underbone hidden in the body: only the bit at the head shows; the engine mount at the floor's back.
            tube(mb, L.htBot, glm::vec3(0.0f, d.pegs.y - 0.03f, L.htBot.z - 0.18f), 0.02f, kBlack, Material::Metal, 10);
        }
        finish(mb, first, 0.35f);
    }

    // The engine (a scooter's is on its swingarm), its exhaust, the monoshock.
    if (!scooter) {
        switch (d.engine) {
        case EngineLayout::InlineFour: inlineEngine(mb, e, d, 4); break;
        case EngineLayout::ParallelTwin: inlineEngine(mb, e, d, 2); break;
        case EngineLayout::VTwin: vTwin(mb, e, d, cruiser); break;
        case EngineLayout::Boxer: boxer(mb, e, d); break;
        case EngineLayout::Single: single(mb, e, d, false, mini); break;
        case EngineLayout::TwoStroke: single(mb, e, d, true, false); break;
        case EngineLayout::Electric: electric(mb, e, d); break;
        default: break;
        }
        exhaust(mb, d, L);
        if (!cruiser)
            shock(mb, glm::vec3(0.0f, P.y + (mx ? 0.27f : 0.22f), P.z + 0.0f), glm::vec3(0.0f, P.y - 0.06f, P.z - 0.12f), mx ? 0.03f : 0.026f,
                  mx ? glm::vec3(0.75f, 0.1f, 0.08f) : sport ? glm::vec3(0.85f, 0.75f, 0.1f) : glm::vec3(0.75f, 0.1f, 0.08f), sport || mx);
    }
    controlsAndPegs(mb, d, L);

    // Bodywork.
    const float tf = L.tankFront, tb = L.tankBack;
    const float tankY = L.tankTop;
    if (sport || tourer) {
        // Tank under its cover, the seat and pillion, the tail with its slim lamp.
        const size_t first = mb.vertexCount();
        bodyLoft(mb, {{tf, tankY - 0.1f, 0.1f, 0.05f}, {tf - 0.08f, tankY - 0.07f, 0.15f, 0.08f}, {0.5f * (tf + tb), tankY - 0.08f, 0.16f, 0.09f},
                      {tb, seatY - 0.01f, 0.13f, 0.06f}},
                 W, PT, 24);
        // Fairing: the nose with the screen, the side panels down to the belly pan.
        const float z0 = L.htTop.z - 0.02f, y0 = L.htTop.y - 0.04f;
        const float wide = tourer ? 1.35f : 1.0f;
        // The fairing as one shell: the nose, out over the radiator, back along the engine's sides to behind the cylinders;
        // the belly pan under it on the sport bike.
        bodyLoft(mb, {{z0 + (tourer ? 0.33f : 0.36f), y0 - 0.14f, 0.05f * wide, 0.04f}, {z0 + 0.26f, y0 - 0.1f, 0.14f * wide, 0.11f},
                      {z0 + 0.12f, y0 - 0.09f, 0.2f * wide, 0.17f}, {z0 - 0.02f, y0 - 0.17f, 0.225f * wide, 0.26f}, {e.z + 0.2f, e.y + 0.17f, 0.23f * wide, 0.24f},
                      {e.z + 0.0f, e.y + 0.19f, 0.215f * wide, 0.2f}, {e.z - 0.12f, e.y + 0.25f, 0.15f * wide, 0.1f}},
                 W, PT, 32);
        if (sport) // belly pan
            bodyLoft(mb, {{e.z + 0.3f, e.y - 0.05f, 0.15f, 0.07f}, {e.z + 0.05f, e.y - 0.17f, 0.15f, 0.07f}, {e.z - 0.2f, e.y - 0.14f, 0.1f, 0.05f}}, W, PT, 18);
        // Tail.
        bodyLoft(mb, {{tb + 0.04f, seatY - 0.12f, 0.13f, 0.1f}, {d.saddle.z - 0.02f, seatY - 0.08f, 0.14f, 0.1f}, {L.tailEnd + 0.25f, seatY + 0.0f, 0.11f, 0.08f}, {L.tailEnd + 0.04f, seatY + 0.06f, 0.06f, 0.05f},
                      {L.tailEnd, seatY + 0.07f, 0.03f, 0.03f}},
                 W, PT, 20);
        finish(mb, first, 0.6f);
        // Vents in the fairing's flanks.
        for (int s = -1; s <= 1; s += 2) {
            // Vents in the side panel.
            for (int i = 0; i < 3; ++i)
                obox(mb, glm::vec3(float(s) * (tourer ? 0.305f : 0.226f), e.y + 0.12f - 0.035f * float(i), e.z + 0.2f - 0.02f * float(i)),
                     glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.008f, 0), glm::vec3(0, 0, 0.07f), kBlack, Material::Plain);
        }
        // Screen: a tinted bubble over the nose.
        bodyLoft(mb, {{z0 + 0.25f, y0 - 0.0f, 0.08f * wide, 0.008f}, {z0 + 0.14f, y0 + (tourer ? 0.14f : 0.06f), 0.13f * wide, 0.01f},
                      {z0 + 0.04f, y0 + (tourer ? 0.3f : 0.12f), 0.14f * wide, 0.008f}},
                 glm::vec3(0.25f, 0.27f, 0.3f), Material::CarGlass, 20);
        // Headlamps in the nose: twin slim LED units (the Raiden's slit DRLs over the projector in the intake).
        for (int s = -1; s <= 1; s += 2) {
            lens(mb, glm::vec3(float(s) * (tourer ? 0.12f : 0.075f), y0 - 0.1f, z0 + (tourer ? 0.32f : 0.3f)), glm::vec3(tourer ? 0.07f : 0.05f, 0, 0),
                 glm::vec3(0, 0.018f, 0.0f), glm::vec3(0, -0.006f, 0.02f), 0.0f, glm::vec3(1.0f));
            if (!tourer)
                indicator(mb, glm::vec3(float(s) * 0.18f, y0 - 0.06f, z0 + 0.1f), glm::vec3(float(s), 0, 0.3f), 0.0f);
            else
                lens(mb, glm::vec3(float(s) * 0.33f, y0 - 0.12f, z0 + 0.12f), glm::vec3(0.015f, 0, 0), glm::vec3(0, 0.015f, 0), glm::vec3(0, 0, 0.03f), 3.0f, kAmber);
            // Fairing mirrors.
            const glm::vec3 root(float(s) * (tourer ? 0.32f : 0.17f), y0 + (tourer ? 0.05f : 0.04f), z0 + 0.06f);
            mirror(mb, root, root + glm::vec3(float(s) * 0.07f, 0.04f, 0.0f), tourer ? 0.075f : 0.06f, tourer ? 0.045f : 0.035f, W, PT);
        }
        if (sport) // the central air intake
            obox(mb, glm::vec3(0.0f, y0 - 0.15f, z0 + 0.36f), glm::vec3(0.035f, 0, 0), glm::vec3(0, 0.025f, 0), glm::vec3(0, 0, 0.01f), kBlack, Material::Plain);
        // Dash: a TFT behind the screen.
        lens(mb, glm::vec3(0.0f, y0 + 0.05f, z0 - 0.02f), glm::vec3(tourer ? 0.1f : 0.06f, 0, 0), glm::vec3(0, 0.04f, -0.01f), glm::vec3(0, 0.002f, 0.003f), 4.0f,
             glm::vec3(0.85f, 0.88f, 0.95f));
        motoSeat(mb, {{tb + 0.02f, seatY + 0.0f, 0.13f, 0.03f}, {d.saddle.z, seatY - 0.01f, 0.13f, 0.035f}, {d.saddle.z - 0.2f, seatY + 0.03f, 0.1f, 0.035f},
                      {d.saddle.z - 0.32f, seatY + 0.05f, 0.08f, 0.03f}},
                 true);
        lens(mb, glm::vec3(0.0f, seatY + 0.02f, L.tailEnd - 0.004f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.01f), 1.0f,
             glm::vec3(0.9f, 0.05f, 0.04f));
        plate(mb, glm::vec3(0.0f, rr + 0.25f, A.z - 0.16f), 0.35f, true);
        bentTube(mb, {glm::vec3(0.0f, seatY - 0.07f, L.tailEnd + 0.2f), glm::vec3(0.0f, rr + 0.33f, A.z - 0.12f)}, 0.01f, kBlack, Material::Plain, 8); // hanger
    } else if (naked) {
        const size_t first = mb.vertexCount();
        bodyLoft(mb, {{tf, tankY - 0.09f, 0.1f, 0.05f}, {tf - 0.08f, tankY - 0.05f, 0.15f, 0.09f}, {0.5f * (tf + tb), tankY - 0.06f, 0.16f, 0.1f},
                      {tb, seatY + 0.0f, 0.12f, 0.06f}},
                 W, PT, 24);
        // Radiator / tank shrouds sweeping forward at the tank's front corners.
        for (int s = -1; s <= 1; s += 2)
            bodyLoft(mb, {{tf - 0.12f, tankY - 0.08f, 0.015f, 0.06f}, {tf + 0.0f, tankY - 0.12f, 0.02f, 0.08f}, {tf + 0.06f, tankY - 0.17f, 0.012f, 0.05f}}, W, PT, 12,
                     float(s) * 0.17f);
        bodyLoft(mb, {{d.saddle.z - 0.08f, seatY - 0.05f, 0.11f, 0.06f}, {L.tailEnd + 0.15f, seatY + 0.02f, 0.08f, 0.05f}, {L.tailEnd, seatY + 0.04f, 0.04f, 0.03f}},
                 W, PT, 18);
        finish(mb, first, 0.6f);
        motoSeat(mb, {{tb + 0.02f, seatY, 0.14f, 0.035f}, {d.saddle.z, seatY - 0.005f, 0.14f, 0.04f}, {d.saddle.z - 0.22f, seatY + 0.04f, 0.1f, 0.035f},
                      {L.tailEnd + 0.1f, seatY + 0.06f, 0.06f, 0.03f}},
                 true);
        lens(mb, glm::vec3(0.0f, seatY + 0.03f, L.tailEnd - 0.002f), glm::vec3(0.035f, 0, 0), glm::vec3(0, 0.014f, 0), glm::vec3(0, 0, 0.008f), 1.0f,
             glm::vec3(0.9f, 0.05f, 0.04f));
        plate(mb, glm::vec3(0.0f, rr + 0.22f, A.z - 0.12f), 0.3f, true);
        bentTube(mb, {glm::vec3(0.0f, seatY - 0.05f, L.tailEnd + 0.1f), glm::vec3(0.0f, rr + 0.3f, A.z - 0.08f)}, 0.01f, kBlack, Material::Plain, 8);
    } else if (cruiser) {
        const size_t first = mb.vertexCount();
        // The fat tank with its chrome console, the deep rear fender and its struts, the hard bags.
        bodyLoft(mb, {{tf, tankY - 0.08f, 0.12f, 0.07f}, {tf - 0.1f, tankY - 0.02f, 0.19f, 0.12f}, {0.5f * (tf + tb), tankY - 0.03f, 0.2f, 0.13f},
                      {tb, seatY + 0.04f, 0.14f, 0.08f}},
                 W, PT, 28);
        fender(mb, A, rr + 0.045f, tw * 0.55f + 0.03f, -0.72f * kPi, 0.08f * kPi, W, PT);
        if (d.panniers)
            for (int s = -1; s <= 1; s += 2)
                hardCase(mb, glm::vec3(float(s) * (tw * 0.5f + 0.17f), rr + 0.2f, A.z - 0.12f), glm::vec3(0.1f, 0.16f, 0.29f), true);
        finish(mb, first, 0.7f);
        const size_t chrome = mb.vertexCount();
        obox(mb, glm::vec3(0.0f, tankY + 0.1f, 0.5f * (tf + tb)), glm::vec3(0.04f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.17f), kChrome, Material::Metal);
        tube(mb, glm::vec3(0.0f, tankY + 0.11f, 0.5f * (tf + tb) + 0.1f), glm::vec3(0.0f, tankY + 0.12f, 0.5f * (tf + tb) + 0.1f), 0.03f, kChrome, Material::Metal, 18);
        for (int s = -1; s <= 1; s += 2) // fender struts and the bag guards
            bentTube(mb, {glm::vec3(float(s) * (tw * 0.6f + 0.035f), rr + 0.18f, A.z + 0.15f), glm::vec3(float(s) * (tw * 0.6f + 0.035f), rr + 0.22f, A.z - 0.25f)},
                     0.012f, kChrome, Material::Metal, 10);
        finish(mb, chrome, 0.03f);
        motoSeat(mb, {{tb + 0.03f, seatY + 0.02f, 0.13f, 0.04f}, {d.saddle.z + 0.05f, seatY - 0.02f, 0.19f, 0.05f}, {d.saddle.z - 0.12f, seatY + 0.04f, 0.17f, 0.05f},
                      {d.saddle.z - 0.25f, seatY + 0.05f, 0.13f, 0.04f}, {d.saddle.z - 0.48f, seatY + 0.06f, 0.12f, 0.035f}},
                 true);
        // Tail lamp on the fender; the bags' LED strips; the plate on the fender's side.
        lens(mb, glm::vec3(0.0f, rr + 0.09f, A.z - rr - 0.04f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, 0.012f), 1.0f,
             glm::vec3(0.9f, 0.05f, 0.04f));
        if (d.panniers)
            for (int s = -1; s <= 1; s += 2)
                lens(mb, glm::vec3(float(s) * (tw * 0.5f + 0.17f), rr + 0.2f, A.z - 0.413f), glm::vec3(0.06f, 0, 0), glm::vec3(0, 0.008f, 0), glm::vec3(0, 0, 0.006f),
                     1.0f, glm::vec3(0.9f, 0.05f, 0.04f));
        plate(mb, glm::vec3(0.0f, rr - 0.02f, A.z - rr - 0.08f), 0.15f, true);
    } else if (mx) {
        const size_t first = mb.vertexCount();
        // The slim tank under the seat's nose, the radiator shrouds, the side number boards, the long rear fender.
        bodyLoft(mb, {{tf - 0.02f, tankY - 0.07f, 0.1f, 0.06f}, {tf - 0.12f, tankY - 0.05f, 0.13f, 0.08f}, {tb + 0.05f, seatY - 0.02f, 0.1f, 0.06f}}, W, PT, 18);
        for (int s = -1; s <= 1; s += 2) {
            bodyLoft(mb, {{tf - 0.18f, tankY - 0.05f, 0.012f, 0.05f}, {tf - 0.05f, tankY - 0.1f, 0.016f, 0.11f}, {tf + 0.05f, tankY - 0.17f, 0.012f, 0.09f}}, W, PT, 12,
                     float(s) * 0.15f);
            bodyLoft(mb, {{d.saddle.z - 0.05f, seatY - 0.12f, 0.01f, 0.07f}, {d.saddle.z - 0.25f, seatY - 0.08f, 0.012f, 0.09f}, {d.saddle.z - 0.42f, seatY - 0.04f, 0.01f, 0.06f}},
                     W, PT, 10, float(s) * 0.11f);
        }
        bodyLoft(mb, {{d.saddle.z - 0.1f, seatY - 0.06f, 0.1f, 0.02f}, {A.z + 0.05f, seatY - 0.04f, 0.11f, 0.02f}, {A.z - 0.15f, seatY - 0.05f, 0.08f, 0.015f},
                      {A.z - 0.24f, seatY - 0.1f, 0.05f, 0.01f}},
                 kWhite, Material::Plain, 16);
        // The air box under the seat between the subframe rails.
        softBox(mb, glm::vec3(0.0f, seatY - 0.15f, d.saddle.z - 0.02f), glm::vec3(0.075f, 0.08f, 0.14f), kBlack, Material::Plain, 0.35f);
        finish(mb, first, 0.45f);
        // Graphics: the accent band along the shrouds.
        for (int s = -1; s <= 1; s += 2)
            obox(mb, glm::vec3(float(s) * 0.168f, tankY - 0.1f, tf - 0.05f), glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.03f, 0), glm::vec3(0, 0, 0.09f), d.accentColour,
                 Material::Plain);
        motoSeat(mb, {{tf - 0.08f, tankY - 0.0f, 0.06f, 0.025f}, {tb, seatY + 0.01f, 0.1f, 0.035f}, {d.saddle.z - 0.2f, seatY + 0.0f, 0.1f, 0.035f},
                      {A.z + 0.05f, seatY - 0.01f, 0.08f, 0.03f}},
                 false);
        if (f == FrameStyle::Enduro) {
            lens(mb, glm::vec3(0.0f, seatY - 0.09f, A.z - 0.21f), glm::vec3(0.03f, 0, 0), glm::vec3(0, 0.01f, 0), glm::vec3(0, 0, 0.01f), 1.0f, glm::vec3(0.9f, 0.05f, 0.04f));
            plate(mb, glm::vec3(0.0f, seatY - 0.19f, A.z - 0.23f), 0.2f, true);
        }
    } else if (mini) {
        const size_t first = mb.vertexCount();
        bodyLoft(mb, {{tf, tankY - 0.06f, 0.1f, 0.06f}, {tf - 0.1f, tankY - 0.03f, 0.15f, 0.09f}, {tb, seatY + 0.02f, 0.11f, 0.06f}}, W, PT, 22);
        // The cover over the backbone down to the engine, and the side covers under the seat.
        bodyLoft(mb, {{L.htBot.z - 0.03f, L.htBot.y + 0.02f, 0.06f, 0.08f}, {tf - 0.12f, P.y + 0.3f, 0.1f, 0.11f}, {tb + 0.02f, P.y + 0.22f, 0.1f, 0.1f}}, W, PT, 20);
        bodyLoft(mb, {{tb + 0.02f, seatY - 0.11f, 0.11f, 0.09f}, {d.saddle.z - 0.1f, seatY - 0.08f, 0.11f, 0.08f}, {L.tailEnd + 0.15f, seatY - 0.03f, 0.08f, 0.05f}}, kBlack,
                 Material::Plain, 18);
        for (int s = -1; s <= 1; s += 2)
            bodyLoft(mb, {{tf - 0.12f, tankY - 0.06f, 0.012f, 0.05f}, {tf - 0.02f, tankY - 0.11f, 0.016f, 0.08f}, {tf + 0.04f, tankY - 0.16f, 0.01f, 0.05f}}, kBlack,
                     Material::Plain, 12, float(s) * 0.15f);
        bodyLoft(mb, {{d.saddle.z - 0.08f, seatY - 0.05f, 0.1f, 0.06f}, {L.tailEnd + 0.12f, seatY + 0.0f, 0.07f, 0.05f}, {L.tailEnd, seatY + 0.02f, 0.04f, 0.03f}}, W, PT,
                 18);
        finish(mb, first, 0.6f);
        motoSeat(mb, {{tb, seatY, 0.12f, 0.035f}, {d.saddle.z, seatY - 0.005f, 0.12f, 0.04f}, {L.tailEnd + 0.12f, seatY + 0.03f, 0.08f, 0.03f}}, true);
        lens(mb, glm::vec3(0.0f, seatY + 0.0f, L.tailEnd - 0.002f), glm::vec3(0.035f, 0, 0), glm::vec3(0, 0.015f, 0), glm::vec3(0, 0, 0.008f), 1.0f,
             glm::vec3(0.9f, 0.05f, 0.04f));
        plate(mb, glm::vec3(0.0f, rr + 0.18f, A.z - 0.12f), 0.3f, true);
    } else if (scooter) {
        // The step-through body: leg shield, the flat floor, the round rear body with the seat over the engine.
        const float floorY = d.pegs.y;
        const size_t first = mb.vertexCount();
        const float shieldZ = L.htBot.z - 0.06f;
        const float yc = 0.5f * (floorY + L.htTop.y), hh = 0.5f * (L.htTop.y - floorY) + 0.02f;
        bodyLoft(mb, {{shieldZ - 0.07f, yc, 0.15f, hh * 0.95f}, {shieldZ, yc, 0.21f, hh}, {shieldZ + 0.05f, yc - 0.02f, 0.18f, hh * 0.9f}}, W, PT, 28);
        obox(mb, glm::vec3(0.0f, floorY - 0.02f, 0.5f * (shieldZ - 0.07f + d.saddle.z + 0.22f)), glm::vec3(0.15f, 0, 0), glm::vec3(0, 0.03f, 0),
             glm::vec3(0, 0, 0.5f * (shieldZ - 0.07f - d.saddle.z - 0.22f)), W, PT);
        bodyLoft(mb, {{d.saddle.z + 0.25f, floorY + 0.06f, 0.15f, 0.07f}, {d.saddle.z + 0.1f, seatY - 0.15f, 0.21f, 0.16f}, {d.saddle.z - 0.15f, seatY - 0.14f, 0.21f, 0.16f},
                      {L.tailEnd + 0.05f, seatY - 0.12f, 0.13f, 0.1f}, {L.tailEnd - 0.03f, seatY - 0.12f, 0.06f, 0.05f}},
                 W, PT, 28);
        finish(mb, first, 0.75f);
        motoSeat(mb, {{d.saddle.z + 0.2f, seatY + 0.0f, 0.13f, 0.035f}, {d.saddle.z, seatY + 0.0f, 0.15f, 0.045f}, {d.saddle.z - 0.25f, seatY + 0.03f, 0.14f, 0.045f},
                      {L.tailEnd + 0.08f, seatY + 0.04f, 0.1f, 0.03f}},
                 true);
        // Chrome grab rail and the rack behind the seat; the round tail lamp; the plate under it.
        const size_t c = mb.vertexCount();
        bentTube(mb, {glm::vec3(-0.15f, seatY - 0.02f, d.saddle.z - 0.15f), glm::vec3(-0.12f, seatY + 0.02f, L.tailEnd + 0.06f),
                      glm::vec3(0.12f, seatY + 0.02f, L.tailEnd + 0.06f), glm::vec3(0.15f, seatY - 0.02f, d.saddle.z - 0.15f)},
                 0.009f, kChrome, Material::Metal, 10);
        finish(mb, c, 0.04f);
        roundLens(mb, glm::vec3(0.0f, seatY - 0.12f, L.tailEnd - 0.07f), glm::vec3(0.0f, seatY - 0.12f, L.tailEnd - 0.09f), 0.04f, 1.0f, glm::vec3(0.9f, 0.05f, 0.04f));
        for (int s = -1; s <= 1; s += 2)
            indicator(mb, glm::vec3(float(s) * 0.1f, seatY - 0.12f, L.tailEnd - 0.04f), glm::normalize(glm::vec3(float(s), 0.0f, -0.4f)), 0.0f);
        plate(mb, glm::vec3(0.0f, seatY - 0.25f, L.tailEnd - 0.04f), 0.25f, false);
        // The rear fender under the body.
        fender(mb, A, rr + 0.03f, tw * 0.6f, -0.45f * kPi, -0.05f * kPi, kBlack, Material::Plain);
        // The centre stand, folded.
        bentTube(mb, {glm::vec3(-0.12f, floorY - 0.07f, d.saddle.z + 0.1f), glm::vec3(-0.12f, 0.1f, d.saddle.z - 0.05f), glm::vec3(0.12f, 0.1f, d.saddle.z - 0.05f),
                      glm::vec3(0.12f, floorY - 0.07f, d.saddle.z + 0.1f)},
                 0.012f, kBlack, Material::Metal, 8);
    }
    // Fuel cap (not on the electric), the plate lamp's light; the keys in the ignition by the head.
    if (d.engine != EngineLayout::Electric && !scooter) {
        const glm::vec3 cap(0.0f, tankY + (sport || tourer ? 0.012f : naked ? 0.042f : mx ? 0.03f : mini ? 0.06f : 0.1f), tf - 0.1f);
        if (!cruiser)
            tube(mb, cap - glm::vec3(0, 0.01f, 0), cap + glm::vec3(0, 0.004f, 0), 0.038f, kCastAlloy, Material::Metal, 20);
    }
    // Tourer cases.
    if (tourer) {
        const size_t first = mb.vertexCount();
        if (d.panniers)
            for (int s = -1; s <= 1; s += 2)
                hardCase(mb, glm::vec3(float(s) * (tw * 0.5f + 0.18f), rr + 0.22f, A.z - 0.02f), glm::vec3(0.1f, 0.18f, 0.25f), true);
        if (d.topBox)
            hardCase(mb, glm::vec3(0.0f, seatY + 0.2f, L.tailEnd + 0.05f), glm::vec3(0.19f, 0.14f, 0.17f), true);
        finish(mb, first, 0.6f);
        for (int s = -1; s <= 1; s += 2) // engine protection bars round the cylinders
            bentTube(mb, {glm::vec3(float(s) * 0.1f, e.y + 0.18f, e.z + 0.18f), glm::vec3(float(s) * 0.38f, e.y + 0.08f, e.z + 0.12f),
                          glm::vec3(float(s) * 0.38f, e.y - 0.08f, e.z + 0.0f), glm::vec3(float(s) * 0.1f, e.y - 0.15f, e.z - 0.05f)},
                     0.012f, kBlack, Material::Metal, 10);
    }
}

// Police kit: the light bar on its mast behind the top box, lamps in the fairing and on the crash bars, the siren speaker
// and the radio box. Returned as two meshes (red and blue) so they can flash in turn; the fixed kit is in the frame.
void policeKit(MeshBuilder& frame, MeshBuilder& red, MeshBuilder& blue, const BikeDesign& d, const Layout& L)
{
    const float topY = L.seatY + 0.36f, z = L.tailEnd + 0.0f;
    tube(frame, glm::vec3(0.0f, L.seatY + 0.3f, z - 0.05f), glm::vec3(0.0f, topY + 0.25f, z - 0.08f), 0.012f, kBlack, Material::Metal, 8); // mast
    obox(frame, glm::vec3(0.0f, topY + 0.27f, z - 0.08f), glm::vec3(0.12f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, 0.03f), kBlack, Material::Plain);
    const glm::vec3 r(0.85f, 0.05f, 0.04f), b(0.08f, 0.25f, 1.0f);
    for (int s = -1; s <= 1; s += 2) {
        MeshBuilder& m = s > 0 ? red : blue;
        const glm::vec3 c = s > 0 ? r : b;
        lens(m, glm::vec3(float(s) * 0.065f, topY + 0.3f, z - 0.08f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.017f, 0), glm::vec3(0, 0, 0.028f), 4.0f, c);
        // Fairing-front pursuit lamps and the crash-bar lamps.
        const float y0 = L.htTop.y - 0.04f, z0 = L.htTop.z - 0.02f;
        lens(m, glm::vec3(float(s) * 0.2f, y0 - 0.1f, z0 + 0.27f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.006f), 4.0f, c);
        lens(m, glm::vec3(float(s) * 0.36f, L.engine.y + 0.06f, L.engine.z + 0.1f), glm::vec3(0.015f, 0, 0), glm::vec3(0, 0.015f, 0), glm::vec3(0, 0, 0.018f), 4.0f, c);
        // Rear-facing pair on the top box.
        lens(m, glm::vec3(float(s) * 0.12f, L.seatY + 0.28f, L.tailEnd - 0.12f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.006f), 4.0f, c);
    }
    // Siren speaker on the left crash bar; the radio box on the tank (a handset clipped on it).
    tube(frame, glm::vec3(0.37f, L.engine.y - 0.04f, L.engine.z + 0.02f), glm::vec3(0.37f, L.engine.y - 0.04f, L.engine.z + 0.12f), 0.05f, 0.055f, kBlack, Material::Plain,
         20);
    obox(frame, glm::vec3(0.0f, L.tankTop + 0.05f, L.tankFront - 0.12f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.03f, 0), glm::vec3(0, 0, 0.06f), kBlack, Material::Plain);
    // Livery: the "POLICE" panels (accent-coloured) along the fairing side and on the bags.
    for (int s = -1; s <= 1; s += 2) {
        obox(frame, glm::vec3(float(s) * 0.31f, L.engine.y + 0.3f, L.engine.z + 0.2f), glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.035f, 0), glm::vec3(0, 0, 0.14f),
             d.accentColour, Material::Plain);
        obox(frame, glm::vec3(float(s) * (d.tyreWidth * 0.5f + 0.283f), d.rearRadius + 0.2f, L.rearAxle.z - 0.02f), glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.04f, 0),
             glm::vec3(0, 0, 0.18f), d.accentColour, Material::Plain);
    }
}

} // namespace

BikeMeshes motoMeshes(const BikeDesign& d)
{
    BikeMeshes out;
    const Layout L = layoutFor(d);
    out.steerPivot = L.frontAxle;
    out.steerAxis = L.axis;
    out.rearAxleRest = L.rearAxle;
    out.rearPivot = L.pivot;
    out.bottomBracket = L.engine;
    out.crankLength = 0.0f;
    const bool mx = d.frame == FrameStyle::Motocross || d.frame == FrameStyle::Enduro;
    const bool scooter = d.frame == FrameStyle::StepThrough;
    const bool cruiser = d.frame == FrameStyle::Cruiser;
    // Wheels.
    MotoWheel fw, rw;
    fw.radius = d.frontRadius;
    rw.radius = d.rearRadius;
    fw.width = L.frontW;
    rw.width = d.tyreWidth;
    fw.rimInches = d.frontRimInches > 0.0f ? d.frontRimInches : 17.0f;
    rw.rimInches = d.rearRimInches > 0.0f ? d.rearRimInches : 17.0f;
    fw.knobbly = rw.knobbly = d.knobbly;
    fw.scooter = rw.scooter = scooter;
    fw.spoked = rw.spoked = mx;
    const bool twinFront = d.frame == FrameStyle::Supersport && d.cylinders >= 4 ? true
                           : d.frame == FrameStyle::Naked || d.frame == FrameStyle::Tourer || cruiser || d.frame == FrameStyle::ElectricNaked;
    fw.discs = twinFront ? 2 : 1;
    fw.discRadius = mx ? 0.13f : scooter ? 0.1f : d.frame == FrameStyle::MiniBike ? 0.11f : d.cylinders >= 2 || d.engine == EngineLayout::Electric ? 0.16f : 0.155f;
    rw.discs = scooter ? 0 : 1;
    rw.discRadius = mx ? 0.11f : d.frame == FrameStyle::MiniBike ? 0.1f : 0.12f;
    fw.wave = rw.wave = mx || d.frame == FrameStyle::MiniBike;
    rw.sprocket = !d.beltDrive && !d.shaftDrive && !scooter;
    rw.teeth = rearTeeth(d);
    rw.pulley = d.beltDrive;
    rw.shaftHub = d.shaftDrive;
    fw.spokes = rw.spokes = cruiser ? 9 : d.frame == FrameStyle::Supersport ? 5 : 6;
    fw.ySpokes = rw.ySpokes = !cruiser && !scooter;
    fw.rimColour = rw.rimColour = cruiser ? kDarkGrey : mx ? kBlack : d.frame == FrameStyle::Supersport ? kBlack : scooter ? kCastAlloy : kBlack;
    fw.rimStripe = rw.rimStripe = d.frame == FrameStyle::Supersport || d.frame == FrameStyle::ElectricNaked;
    out.wheelFront = motoWheel(fw);
    out.wheelRear = motoWheel(rw);

    MeshBuilder front, rear, frame;
    frontEnd(front, d, L);
    swingarm(rear, d, L);
    chassis(frame, d, L);
    if (d.police) {
        MeshBuilder red, blue;
        policeKit(frame, red, blue, d, L);
        out.beaconA = red.data();
        out.beaconB = blue.data();
    }
    out.front = front.data();
    out.rear = rear.data();
    out.frame = frame.data();
    return out;
}

} // namespace sandbox::bikes
