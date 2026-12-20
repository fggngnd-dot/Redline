#include "bikes/BikeMeshes.h"

#include "bikes/Bikes.h"

#include <redline/MeshBuilder.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

// Fleet F1: every bicycle built in code to its real proportions. Frames are
// drawn as real tubes (butted and tapered where real ones are), wheels have
// every spoke laced from the hub flanges to the rim, tyres carry their tread,
// the drivetrain has a toothed chainring, cassette, derailleur and a chain of
// links, and the brakes, cables, saddle rails, grips, bell, lamps, reflectors,
// fenders, racks and baskets are all there.

namespace sandbox::bikes {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

namespace {

constexpr float kPi = 3.14159265f;

const glm::vec3 kRubber{0.035f, 0.035f, 0.037f};
const glm::vec3 kTanwall{0.55f, 0.4f, 0.24f};
const glm::vec3 kAlloy{0.72f, 0.73f, 0.75f};
const glm::vec3 kSteel{0.6f, 0.61f, 0.63f};
const glm::vec3 kBlackAlloy{0.07f, 0.07f, 0.08f};
const glm::vec3 kChain{0.28f, 0.28f, 0.3f};
const glm::vec3 kSaddle{0.05f, 0.05f, 0.055f};
const glm::vec3 kWhite{1.0f, 1.0f, 1.0f};

// Sets the material parameter (uv.x) on everything built since `first`: roughness for Metal,
// flake for Paint.
void finish(MeshBuilder& mb, size_t first, float value)
{
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i)
        v[i].uv = glm::vec2(value, 0.0f);
}

// Two unit vectors at right angles to `dir` (and to each other).
void basis(const glm::vec3& dir, glm::vec3& a, glm::vec3& b)
{
    const glm::vec3 ref = std::abs(dir.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    a = glm::normalize(glm::cross(dir, ref));
    b = glm::normalize(glm::cross(dir, a));
}

// A tube from a to b, radius r0 at a and r1 at b (butted and tapered tubes).
void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r0, float r1, const glm::vec3& colour, Material m,
          int seg = 10, bool caps = true)
{
    const glm::vec3 d = b - a;
    if (glm::dot(d, d) < 1e-10f)
        return;
    glm::vec3 sa, sb;
    basis(glm::normalize(d), sa, sb);
    std::vector<LoftRing> rings{{a, r0, r0, colour}, {b, r1, r1, colour}};
    mb.loft(rings, sa, sb, seg, m, caps, caps);
}
void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& colour, Material m, int seg = 10)
{
    tube(mb, a, b, r, r, colour, m, seg);
}

// A bent tube through `pts` (smooth: one loft, rings at each point, turned to follow the bend).
void bentTube(MeshBuilder& mb, const std::vector<glm::vec3>& pts, float r, const glm::vec3& colour, Material m, int seg = 10)
{
    if (pts.size() < 2)
        return;
    // Lofts take one pair of side axes; for a gentle bend in one plane that is fine as long as the
    // axes are perpendicular to the plane of the bend and to the mean direction.
    const glm::vec3 mean = glm::normalize(pts.back() - pts.front());
    glm::vec3 sa, sb;
    basis(mean, sa, sb);
    // Prefer X as one axis when the bend is in the bike's centre plane.
    if (std::abs(mean.x) < 0.5f) {
        sa = glm::vec3(1, 0, 0);
        sb = glm::normalize(glm::cross(mean, sa));
    }
    std::vector<LoftRing> rings;
    for (const glm::vec3& p : pts)
        rings.push_back({p, r, r, colour});
    mb.loft(rings, sa, sb, seg, m, true, true);
}

// A ring around the X axis (a tyre, a rim): `R` from the axle to the middle of the section,
// the section `ra` wide (along X) and `rb` deep (toward the axle and away).
void torusX(MeshBuilder& mb, const glm::vec3& c, float R, float ra, float rb, const glm::vec3& colour, Material m, int around = 64,
            int section = 10, float sectionFrom = 0.0f, float sectionTo = 2.0f * kPi)
{
    const uint32_t base = uint32_t(mb.vertexCount());
    for (int i = 0; i <= around; ++i) {
        const float t = 2.0f * kPi * float(i) / float(around);
        const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
        for (int j = 0; j <= section; ++j) {
            const float p = sectionFrom + (sectionTo - sectionFrom) * float(j) / float(section);
            redline::Vertex v{};
            v.position = c + d * (R + rb * std::cos(p)) + glm::vec3(ra * std::sin(p), 0.0f, 0.0f);
            v.normal = glm::normalize(d * (std::cos(p) / std::max(rb, 1e-4f)) + glm::vec3(std::sin(p) / std::max(ra, 1e-4f), 0.0f, 0.0f));
            v.color = colour;
            v.material = float(m);
            mb.vertex(v);
        }
    }
    const uint32_t row = uint32_t(section + 1);
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < section; ++j) {
            const uint32_t a = base + uint32_t(i) * row + uint32_t(j), b = a + row;
            mb.addTriangle(a, b, a + 1);
            mb.addTriangle(a + 1, b, b + 1);
        }
}

// A flat ring in the YZ plane at x (a chainring, a brake rotor, a hub flange), both faces.
void ringX(MeshBuilder& mb, const glm::vec3& c, float r0, float r1, float thick, const glm::vec3& colour, Material m, int around = 48)
{
    const uint32_t base = uint32_t(mb.vertexCount());
    for (int side = 0; side < 2; ++side) {
        const float x = c.x + (side ? 0.5f : -0.5f) * thick;
        for (int i = 0; i <= around; ++i) {
            const float t = 2.0f * kPi * float(i) / float(around);
            const glm::vec3 d(0.0f, std::cos(t), std::sin(t));
            for (int k = 0; k < 2; ++k) {
                redline::Vertex v{};
                v.position = glm::vec3(x, c.y, c.z) + d * (k ? r1 : r0);
                v.normal = glm::vec3(side ? 1.0f : -1.0f, 0.0f, 0.0f);
                v.color = colour;
                v.material = float(m);
                mb.vertex(v);
            }
        }
    }
    const uint32_t per = uint32_t(around + 1) * 2;
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = base + uint32_t(side) * per + uint32_t(i) * 2;
            if (side) {
                mb.addTriangle(a, a + 2, a + 1);
                mb.addTriangle(a + 1, a + 2, a + 3);
            } else {
                mb.addTriangle(a, a + 1, a + 2);
                mb.addTriangle(a + 1, a + 3, a + 2);
            }
        }
    // The outer edge.
    for (int i = 0; i < around; ++i) {
        const uint32_t a = base + uint32_t(i) * 2 + 1, b = base + per + uint32_t(i) * 2 + 1;
        mb.addTriangle(a, a + 2, b);
        mb.addTriangle(b, a + 2, b + 2);
    }
}

// A box with its own axes (centre, three half-extent vectors).
void obox(MeshBuilder& mb, const glm::vec3& c, const glm::vec3& ax, const glm::vec3& ay, const glm::vec3& az, const glm::vec3& colour,
          Material m)
{
    const size_t first = mb.vertexCount();
    mb.box(glm::vec3(-1.0f), glm::vec3(1.0f), colour, m, false);
    glm::mat3 r(ax, ay, az);
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i) {
        v[i].position = c + r * v[i].position;
        v[i].normal = glm::normalize(glm::transpose(glm::inverse(r)) * v[i].normal);
    }
}

// A toothed ring (chainring, cog): `teeth` square teeth round a disc of radius r.
void sprocket(MeshBuilder& mb, const glm::vec3& c, float r, int teeth, float thick, const glm::vec3& colour, Material m, float inner)
{
    ringX(mb, c, inner, r - 0.003f, thick, colour, m, std::max(24, teeth));
    for (int i = 0; i < teeth; ++i) {
        const float t = 2.0f * kPi * (float(i) + 0.5f) / float(teeth);
        const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
        const float toothW = kPi * r / float(teeth) * 0.55f;
        obox(mb, c + d * (r + 0.0005f), glm::vec3(thick * 0.45f, 0, 0), d * 0.0035f, tang * (toothW * 0.5f), colour, m);
    }
}

// --- Wheels ---

struct WheelLook {
    float radius = 0.35f;    // outside of the tyre
    float width = 0.04f;     // tyre width
    int spokes = 32;
    bool knobbly = false;    // off-road knobs
    bool slick = false;      // road slick (a centre line only)
    bool tanwall = false;
    bool disc = false;       // a brake rotor on the left of the hub
    float discRadius = 0.08f;
    bool rear = false;       // a cassette (or hub gear) on the right
    int cogs = 0;            // 0 = internal hub gear
    bool deepRim = false;    // an aero rim
    glm::vec3 rimColour = kAlloy;
    float hubWidth = 0.1f;
    bool reflector = false;  // spoke reflectors (town bikes)
};

MeshData wheelMesh(const WheelLook& w)
{
    MeshBuilder mb;
    const glm::vec3 c(0.0f);
    const float tyreDepth = w.width * 0.95f;
    const float rimR = w.radius - tyreDepth;                  // the rim's outer edge (bead seat)
    const float rimDepth = w.deepRim ? 0.045f : 0.022f;
    // Tyre: a round section on the rim, the casing a little narrower at the bead.
    torusX(mb, c, rimR + tyreDepth * 0.5f, w.width * 0.5f, tyreDepth * 0.5f, kRubber, Material::Plain, 96, 12);
    if (w.tanwall) {
        // Gum sidewalls: a second, slightly smaller ring in tan, showing below the tread's shoulders.
        torusX(mb, c, rimR + tyreDepth * 0.42f, w.width * 0.505f, tyreDepth * 0.38f, kTanwall, Material::Plain, 96, 8, 0.6f * kPi, 1.4f * kPi);
    }
    // Tread.
    if (w.knobbly) {
        const int n = int(2.0f * kPi * w.radius / 0.018f);
        for (int row = 0; row < 3; ++row)
            for (int i = 0; i < n; ++i) {
                const float t = 2.0f * kPi * (float(i) + (row == 1 ? 0.5f : 0.0f)) / float(n);
                const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
                const float x = (float(row) - 1.0f) * w.width * 0.33f;
                const float lift = row == 1 ? 0.0f : -0.004f;
                obox(mb, c + d * (w.radius - 0.002f + lift) + glm::vec3(x, 0.0f, 0.0f), glm::vec3(w.width * 0.13f, 0, 0), d * 0.004f,
                     tang * 0.0045f, kRubber, Material::Plain);
            }
    } else if (!w.slick) {
        // Town tread: shallow blocks either side of a smooth centre strip.
        const int n = int(2.0f * kPi * w.radius / 0.02f);
        for (int s = -1; s <= 1; s += 2)
            for (int i = 0; i < n; ++i) {
                const float t = 2.0f * kPi * (float(i) + (s > 0 ? 0.5f : 0.0f)) / float(n);
                const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
                obox(mb, c + d * (w.radius - 0.0035f) + glm::vec3(float(s) * w.width * 0.27f, 0.0f, 0.0f), glm::vec3(w.width * 0.12f, 0, 0),
                     d * 0.0018f, tang * 0.0055f, kRubber, Material::Plain);
            }
    }
    // Rim: the two walls and the well between them; a braking track would sit on the walls.
    {
        const size_t first = mb.vertexCount();
        torusX(mb, c, rimR - rimDepth * 0.5f, w.width * 0.42f, rimDepth * 0.5f, w.rimColour, Material::Metal, 96, 10);
        finish(mb, first, 0.35f);
    }
    // Valve stem.
    {
        const size_t first = mb.vertexCount();
        tube(mb, c + glm::vec3(0.0f, rimR - rimDepth, 0.0f), c + glm::vec3(0.0f, rimR - rimDepth - 0.03f, 0.0f), 0.003f, kSteel, Material::Metal, 6);
        finish(mb, first, 0.25f);
    }
    // Hub: the shell and its two flanges.
    const float half = w.hubWidth * 0.5f;
    {
        const size_t first = mb.vertexCount();
        tube(mb, glm::vec3(-half, 0, 0), glm::vec3(half, 0, 0), w.cogs == 0 && w.rear ? 0.03f : 0.016f, kAlloy, Material::Metal, 16);
        ringX(mb, glm::vec3(-half * 0.8f, 0, 0), 0.01f, 0.03f, 0.004f, kAlloy, Material::Metal, 24);
        ringX(mb, glm::vec3(half * 0.8f, 0, 0), 0.01f, 0.03f, 0.004f, kAlloy, Material::Metal, 24);
        // Axle ends and lock nuts.
        tube(mb, glm::vec3(-half - 0.012f, 0, 0), glm::vec3(half + 0.012f, 0, 0), 0.0045f, kSteel, Material::Metal, 8);
        finish(mb, first, 0.3f);
    }
    // Spokes: laced two-cross, half from each flange, alternate spokes leading and trailing.
    {
        const size_t first = mb.vertexCount();
        const int n = w.spokes;
        for (int i = 0; i < n; ++i) {
            const float side = (i % 2) ? 1.0f : -1.0f;
            const float rimT = 2.0f * kPi * float(i) / float(n);
            const float cross = ((i / 2) % 2 ? 1.0f : -1.0f) * 2.0f * (2.0f * kPi / float(n)) * 2.0f;
            const float hubT = rimT + cross;
            const glm::vec3 atRim = c + glm::vec3(side * 0.004f, std::cos(rimT) * (rimR - rimDepth), std::sin(rimT) * (rimR - rimDepth));
            const glm::vec3 atHub = c + glm::vec3(side * half * 0.8f, std::cos(hubT) * 0.026f, std::sin(hubT) * 0.026f);
            tube(mb, atHub, atRim, 0.00105f, kSteel, Material::Metal, 4);
            // Nipple at the rim.
            tube(mb, atRim, atRim + glm::normalize(atHub - atRim) * 0.012f, 0.0019f, kSteel, Material::Metal, 5);
        }
        finish(mb, first, 0.2f);
    }
    if (w.reflector) {
        const float rr = (rimR - rimDepth) * 0.62f;
        obox(mb, c + glm::vec3(0.0f, rr, 0.0f), glm::vec3(0.004f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, 0.035f),
             glm::vec3(0.95f, 0.55f, 0.05f), Material::Lamp);
        finish(mb, mb.vertexCount() - 24, 3.0f); // an amber reflector (the lamp shader's indicator lens, unlit)
    }
    // Brake rotor: a ring with cooling holes, bolted to the hub on a spider.
    if (w.disc) {
        const size_t first = mb.vertexCount();
        const float x = -half - 0.004f;
        ringX(mb, glm::vec3(x, 0, 0), w.discRadius - 0.017f, w.discRadius, 0.0018f, glm::vec3(0.68f, 0.69f, 0.7f), Material::Metal, 64);
        for (int k = 0; k < 6; ++k) {
            const float t = 2.0f * kPi * float(k) / 6.0f;
            const glm::vec3 d(0.0f, std::cos(t), std::sin(t)), tang(0.0f, -std::sin(t), std::cos(t));
            obox(mb, glm::vec3(x, 0, 0) + d * (w.discRadius * 0.55f), glm::vec3(0.0012f, 0, 0), d * (w.discRadius * 0.32f), tang * 0.004f,
                 glm::vec3(0.62f, 0.63f, 0.64f), Material::Metal);
        }
        ringX(mb, glm::vec3(x, 0, 0), 0.012f, 0.024f, 0.003f, kBlackAlloy, Material::Metal, 24); // centre-lock ring
        finish(mb, first, 0.15f);
    }
    // Cassette (cogs from 11 to ~36 teeth) or a hub gear's shell.
    if (w.rear && w.cogs > 0) {
        const size_t first = mb.vertexCount();
        for (int k = 0; k < w.cogs; ++k) {
            const int teeth = 11 + int(std::round(float(k) * (w.cogs > 9 ? 40.0f : 25.0f) / float(std::max(w.cogs - 1, 1))));
            const float r = 0.00635f * float(teeth) / kPi + 0.003f; // pitch circle of a 1/2 in chain
            sprocket(mb, glm::vec3(half + 0.006f - float(k) * 0.0038f, 0, 0), r, teeth, 0.0018f, glm::vec3(0.55f, 0.56f, 0.58f), Material::Metal,
                     0.017f);
        }
        finish(mb, first, 0.22f);
    } else if (w.rear) {
        const size_t first = mb.vertexCount();
        sprocket(mb, glm::vec3(half + 0.006f, 0, 0), 0.00635f * 20.0f / kPi + 0.003f, 20, 0.0025f, kSteel, Material::Metal, 0.02f);
        finish(mb, first, 0.3f);
    }
    return mb.data();
}

// The chain: links along the top and bottom runs between the chainring and the rear cog.
void chain(MeshBuilder& mb, const glm::vec3& bb, float ringR, const glm::vec3& axle, float cogR, float x)
{
    const size_t first = mb.vertexCount();
    const glm::vec3 a(x, bb.y, bb.z), b(x, axle.y, axle.z);
    const glm::vec3 d = glm::normalize(b - a);
    const glm::vec3 up = glm::normalize(glm::cross(glm::vec3(1, 0, 0), d)); // perpendicular in the bike's plane
    const glm::vec3 runs[2][2] = {{a + up * ringR, b + up * cogR}, {a - up * ringR, b - up * cogR}};
    for (const auto& run : runs) {
        const glm::vec3 dir = run[1] - run[0];
        const float len = glm::length(dir);
        const int links = int(len / 0.0127f);
        const glm::vec3 u = dir / len;
        const glm::vec3 n = glm::normalize(glm::cross(glm::vec3(1, 0, 0), u));
        for (int i = 0; i < links; ++i) {
            const glm::vec3 p = run[0] + u * (0.0127f * (float(i) + 0.5f));
            const float plate = (i % 2) ? 0.0042f : 0.0032f; // outer and inner plates
            obox(mb, p + glm::vec3(plate, 0, 0), glm::vec3(0.0006f, 0, 0), n * 0.0045f, u * 0.0075f, kChain, Material::Metal);
            obox(mb, p - glm::vec3(plate, 0, 0), glm::vec3(0.0006f, 0, 0), n * 0.0045f, u * 0.0075f, kChain, Material::Metal);
        }
    }
    // Wrapped round the ring and cog: arcs of links.
    auto arc = [&](const glm::vec3& c, float r, float from, float to) {
        const int links = int(std::abs(to - from) * r / 0.0127f);
        for (int i = 0; i < links; ++i) {
            const float t = from + (to - from) * (float(i) + 0.5f) / float(std::max(links, 1));
            const glm::vec3 dd = std::cos(t) * up + std::sin(t) * glm::normalize(glm::cross(up, glm::vec3(1, 0, 0)));
            const glm::vec3 tang = -std::sin(t) * up + std::cos(t) * glm::normalize(glm::cross(up, glm::vec3(1, 0, 0)));
            obox(mb, glm::vec3(x, c.y, c.z) + dd * r, glm::vec3(0.0045f, 0, 0), dd * 0.0045f, tang * 0.0065f, kChain, Material::Metal);
        }
    };
    // The run direction d points rearward; the ring wraps the front half, the cog the rear half.
    arc(a, ringR, 0.0f, kPi);
    arc(b, cogR, kPi, 2.0f * kPi);
    finish(mb, first, 0.3f);
}

// A brake caliper (disc) or a rim brake (U-brake, V-brake) where the wheel's brake is.
void caliper(MeshBuilder& mb, const glm::vec3& at, const glm::vec3& radial, const glm::vec3& colour)
{
    const size_t first = mb.vertexCount();
    const glm::vec3 tang = glm::normalize(glm::cross(glm::vec3(1, 0, 0), radial));
    obox(mb, at, glm::vec3(0.011f, 0, 0), radial * 0.016f, tang * 0.03f, colour, Material::Metal);
    obox(mb, at + glm::vec3(0.012f, 0, 0), glm::vec3(0.002f, 0, 0), radial * 0.01f, tang * 0.022f, glm::vec3(0.12f), Material::Metal);
    finish(mb, first, 0.4f);
}

// The saddle: shell, padding and rails, nose forward.
void saddle(MeshBuilder& mb, const glm::vec3& top, float width, float length, bool comfort)
{
    std::vector<LoftRing> rings;
    const int n = 7;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n); // 0 rear .. 1 nose
        const float w = width * (comfort ? (1.0f - 0.55f * t * t) : (1.0f - 0.75f * std::pow(t, 0.8f)));
        const float h = (comfort ? 0.045f : 0.03f) * (1.0f - 0.3f * t);
        rings.push_back({top + glm::vec3(0.0f, -h * 0.5f - 0.004f * std::sin(t * kPi), (t - 0.45f) * length), w * 0.5f, h * 0.5f, kSaddle});
    }
    mb.loft(rings, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 14, Material::Plain);
    const size_t first = mb.vertexCount();
    for (int s = -1; s <= 1; s += 2)
        bentTube(mb, {top + glm::vec3(float(s) * 0.022f, -0.035f, -0.45f * length + 0.03f), top + glm::vec3(float(s) * 0.022f, -0.055f, 0.0f),
                      top + glm::vec3(float(s) * 0.012f, -0.04f, 0.5f * length - 0.03f)},
                 0.0035f, kSteel, Material::Metal, 6);
    finish(mb, first, 0.3f);
}

} // namespace

BikeMeshes bikeMeshes(int model)
{
    const BikeDesign& d = bikeCatalogue()[size_t(std::clamp(model, 0, int(bikeCatalogue().size()) - 1))];
    BikeMeshes out;
    const float fr = d.frontRadius, rr = d.rearRadius;
    const glm::vec3 frontAxle(0.0f, fr, 0.5f * d.wheelbase), rearAxle(0.0f, rr, -0.5f * d.wheelbase);
    const float rake = d.rakeDegrees * kPi / 180.0f;
    const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, std::cos(rake), -std::sin(rake))); // up the steerer, leaning back
    // The physics steers the front wheel about an axis through its axle; so do we.
    out.steerPivot = frontAxle;
    out.steerAxis = axis;
    out.bottomBracket = d.bottomBracket;
    out.crankLength = d.crankLength;
    out.rearAxleRest = rearAxle;
    const bool dock = d.frame == FrameStyle::DockBike;
    const bool bmx = d.frame == FrameStyle::Bmx;
    const bool mtb = d.frame == FrameStyle::Mountain;
    const bool road = d.frame == FrameStyle::Road;
    const bool cargo = d.frame == FrameStyle::CargoBox;
    const bool electric = d.kind == BikeKind::EBike;

    // Where the head tube is along the steering axis: a crown a fork's length above the axle, up to
    // just below the stem. On a cargo bike the front "head tube" is the far end of the long frame.
    auto onAxis = [&](float y) { return frontAxle + axis * ((y - fr) / std::cos(rake)); };
    const float crownY = fr + (mtb ? 0.47f : bmx ? 0.27f : cargo ? 0.2f : 0.33f * fr / 0.35f + 0.04f);
    const glm::vec3 htBottom = onAxis(crownY + 0.015f);
    const float htTopY = cargo ? crownY + 0.12f : std::max(crownY + (bmx ? 0.11f : 0.13f), d.grips.y - (road ? 0.12f : 0.1f));
    const glm::vec3 htTop = onAxis(htTopY);
    const glm::vec3 bb = d.bottomBracket;
    const glm::vec3 seatTop = d.saddle + glm::vec3(0.0f, -0.075f, 0.02f);
    const glm::vec3 seatDir = glm::normalize(seatTop - bb);
    const float seatTubeLen = glm::length(seatTop - bb) * (bmx ? 0.55f : mtb ? 0.62f : 0.72f);
    const glm::vec3 seatCluster = bb + seatDir * seatTubeLen;

    // --- Frame ---
    {
        MeshBuilder mb;
        const glm::vec3 paint = kWhite; // painted with the instance's colour (params rgb)
        const Material P = Material::Paint;
        const float big = road ? 0.019f : mtb ? 0.024f : bmx ? 0.019f : 0.017f;
        size_t paintFirst = mb.vertexCount();
        // Head tube.
        tube(mb, htBottom - axis * 0.01f, htTop + axis * 0.005f, big * 1.05f, big * 0.95f, paint, P, 14);
        if (dock) {
            // Step-through: a big curved down tube swooping low to the bottom bracket, and a twin below it.
            bentTube(mb, {htBottom + axis * 0.04f, htBottom + glm::vec3(0, -0.17f, -0.12f), glm::vec3(0, bb.y + 0.12f, bb.z + 0.26f),
                          glm::vec3(0, bb.y + 0.03f, bb.z + 0.06f)},
                     0.026f, paint, P, 14);
            bentTube(mb, {htBottom + axis * 0.1f, htBottom + glm::vec3(0, -0.07f, -0.2f), glm::vec3(0, bb.y + 0.25f, bb.z + 0.18f),
                          seatCluster - seatDir * 0.32f},
                     0.019f, paint, P, 12);
        } else if (cargo) {
            // Long-john: two low rails from the rider's frame forward to the front head tube, a box between.
            const glm::vec3 rearHead(0.0f, d.grips.y - 0.2f, d.grips.z + 0.02f);
            tube(mb, rearHead, glm::vec3(0, bb.y + 0.05f, bb.z + 0.1f), 0.022f, paint, P, 12);
            tube(mb, rearHead + glm::vec3(0, 0.12f, 0), seatCluster, 0.02f, paint, P, 12);
            for (int s = -1; s <= 1; s += 2) {
                tube(mb, glm::vec3(float(s) * 0.03f, bb.y + 0.03f, bb.z + 0.1f), glm::vec3(float(s) * 0.25f, 0.24f, bb.z + 0.35f), 0.018f, paint, P, 10);
                tube(mb, glm::vec3(float(s) * 0.25f, 0.24f, bb.z + 0.35f), glm::vec3(float(s) * 0.25f, 0.24f, frontAxle.z - 0.32f), 0.018f, paint, P, 10);
                tube(mb, glm::vec3(float(s) * 0.25f, 0.24f, frontAxle.z - 0.32f), htBottom + glm::vec3(float(s) * 0.02f, 0.02f, 0.0f), 0.018f, paint, P, 10);
            }
            // The bar headset (a short tube) the bars turn in.
            tube(mb, rearHead - glm::vec3(0, 0.04f, 0), rearHead + glm::vec3(0, 0.12f, 0), 0.02f, paint, P, 12);
            out.barPivot = rearHead;
            out.barAxis = glm::vec3(0, 1, 0);
        } else {
            // Diamond: top tube (sloping on mountain and BMX frames), down tube, seat tube.
            tube(mb, htTop - axis * 0.02f, seatCluster, big * 0.85f, big * 0.8f, paint, P, 12);
            tube(mb, htBottom + axis * 0.02f, bb + glm::vec3(0.0f, 0.01f, 0.02f), big * 1.15f, big * 1.3f, paint, P, 14);
        }
        if (!cargo || true)
            tube(mb, bb, seatCluster + seatDir * 0.02f, big * (mtb ? 1.1f : 0.95f), big * 0.85f, paint, P, 12);
        // Bottom bracket shell.
        tube(mb, bb - glm::vec3(0.035f, 0, 0), bb + glm::vec3(0.035f, 0, 0), 0.021f, paint, P, 14);
        if (mtb) {
            // Rear shock between the top tube and the seat tube (air can, stanchion, red rebound knob).
            const glm::vec3 a = glm::mix(htTop, seatCluster, 0.62f) + glm::vec3(0, -0.03f, 0);
            const glm::vec3 b = bb + seatDir * 0.16f + glm::vec3(0, 0, -0.02f);
            const size_t m0 = mb.vertexCount();
            tube(mb, a, glm::mix(a, b, 0.55f), 0.019f, kBlackAlloy, Material::Metal, 14);
            tube(mb, glm::mix(a, b, 0.5f), b, 0.008f, glm::vec3(0.8f, 0.6f, 0.2f), Material::Metal, 10);
            finish(mb, m0, 0.25f);
            tube(mb, a + glm::vec3(0.022f, -0.01f, 0.0f), a + glm::vec3(0.036f, -0.01f, 0.0f), 0.007f, glm::vec3(0.75f, 0.08f, 0.06f), Material::Plain, 8);
        }
        finish(mb, paintFirst, 0.35f);
        // Accent: a decal band and the maker's head badge.
        obox(mb, htTop - axis * 0.06f + glm::vec3(0, 0, big + 0.001f), glm::vec3(0.012f, 0, 0), axis * 0.02f, glm::vec3(0, 0, 0.0015f), d.accentColour,
             Material::Plain);
        // Seat post and saddle.
        {
            const size_t first = mb.vertexCount();
            tube(mb, seatCluster - seatDir * 0.05f, seatTop, big * 0.7f, big * 0.7f, mtb ? kBlackAlloy : kAlloy, Material::Metal, 12);
            finish(mb, first, 0.3f);
            if (dock) // quick-release seat clamp with the height scale
                tube(mb, seatCluster + glm::vec3(-0.03f, 0.0f, 0.0f), seatCluster + glm::vec3(0.03f, 0.0f, 0.0f), 0.008f, glm::vec3(0.9f, 0.85f, 0.1f),
                     Material::Plain, 8);
            saddle(mb, d.saddle, dock || cargo ? 0.21f : bmx ? 0.13f : road ? 0.14f : 0.15f, dock ? 0.25f : 0.27f, dock || cargo);
        }
        // Water bottle cage on road and hybrid frames.
        if (road || d.frame == FrameStyle::Hybrid) {
            const glm::vec3 dt0 = glm::mix(htBottom, bb, 0.45f) + glm::vec3(0.0f, big + 0.035f, 0.0f);
            const size_t first = mb.vertexCount();
            tube(mb, dt0 + glm::vec3(0, 0, 0.08f), dt0 + glm::vec3(0, 0, -0.09f), 0.036f, glm::vec3(0.85f, 0.85f, 0.88f), Material::Plain, 14);
            finish(mb, first, 0.0f);
        }
        // Kickstand (left side, folded up; parked bikes show it down in the lean they rest at).
        if (dock || cargo || d.frame == FrameStyle::Hybrid) {
            const size_t first = mb.vertexCount();
            tube(mb, bb + glm::vec3(0.04f, -0.01f, -0.06f), bb + glm::vec3(0.13f, -0.24f, -0.25f), 0.009f, kSteel, Material::Metal, 8);
            finish(mb, first, 0.4f);
        }
        if (dock) {
            // Front carrier on the head tube with its elastic cord, the share company's plate and dock
            // lock tab, dynamo front lamp under the carrier, chain guard over the whole chain.
            const glm::vec3 c = htTop + glm::vec3(0.0f, -0.02f, 0.2f);
            const size_t first = mb.vertexCount();
            tube(mb, htTop + glm::vec3(0, -0.06f, 0.01f), c + glm::vec3(0, -0.04f, -0.05f), 0.008f, kBlackAlloy, Material::Metal, 8);
            for (int s = -1; s <= 1; s += 2) {
                tube(mb, c + glm::vec3(float(s) * 0.17f, 0, -0.14f), c + glm::vec3(float(s) * 0.17f, 0, 0.14f), 0.006f, kBlackAlloy, Material::Metal, 6);
                tube(mb, c + glm::vec3(-0.17f, 0, float(s) * 0.14f), c + glm::vec3(0.17f, 0, float(s) * 0.14f), 0.006f, kBlackAlloy, Material::Metal, 6);
                tube(mb, c + glm::vec3(float(s) * 0.17f, 0, 0.14f), c + glm::vec3(float(s) * 0.17f, 0.11f, 0.15f), 0.005f, kBlackAlloy, Material::Metal, 6);
            }
            tube(mb, c + glm::vec3(-0.17f, 0.11f, 0.15f), c + glm::vec3(0.17f, 0.11f, 0.15f), 0.005f, kBlackAlloy, Material::Metal, 6);
            finish(mb, first, 0.5f);
            obox(mb, c + glm::vec3(0, 0.002f, 0), glm::vec3(0.168f, 0, 0), glm::vec3(0, 0.004f, 0), glm::vec3(0, 0, 0.138f), glm::vec3(0.12f), Material::Plain);
            tube(mb, c + glm::vec3(-0.15f, 0.012f, -0.12f), c + glm::vec3(0.15f, 0.012f, 0.12f), 0.004f, glm::vec3(0.1f, 0.1f, 0.12f), Material::Plain, 6);
            // Share plate: white, the company name, a number.
            obox(mb, c + glm::vec3(0.0f, 0.06f, 0.155f), glm::vec3(0.12f, 0, 0), glm::vec3(0, 0.05f, 0), glm::vec3(0, 0, 0.003f), glm::vec3(0.96f),
                 Material::Plain);
            obox(mb, c + glm::vec3(0.0f, 0.07f, 0.159f), glm::vec3(0.1f, 0, 0), glm::vec3(0, 0.015f, 0), glm::vec3(0, 0, 0.001f), d.frameColour,
                 Material::Plain);
            // Front lamp (lit at night by the instance's headlight bit).
            obox(mb, c + glm::vec3(0.0f, -0.06f, 0.15f), glm::vec3(0.03f, 0, 0), glm::vec3(0, 0.025f, 0), glm::vec3(0, 0, 0.02f), glm::vec3(0.95f),
                 Material::Lamp);
            finish(mb, mb.vertexCount() - 24, 0.0f);
            // Dock tab: a steel tongue at the front of the carrier that locks into the dock.
            {
                const size_t f2 = mb.vertexCount();
                obox(mb, htBottom + glm::vec3(0, 0.02f, 0.06f), glm::vec3(0.01f, 0, 0), glm::vec3(0, 0.03f, 0), glm::vec3(0, 0, 0.04f), kSteel,
                     Material::Metal);
                finish(mb, f2, 0.3f);
            }
            // Chain guard: a full case over the chain on the right.
            obox(mb, glm::vec3(-0.07f, 0.5f * (bb.y + rr), 0.5f * (bb.z + rearAxle.z)), glm::vec3(0.012f, 0, 0), glm::vec3(0, 0.09f, 0),
                 glm::vec3(0, 0, 0.5f * (bb.z - rearAxle.z) + 0.1f), glm::vec3(0.09f), Material::Plain);
            // Rear lamp on the rear fender stay end.
            obox(mb, rearAxle + glm::vec3(0.0f, rr * 0.75f, -rr * 0.7f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, 0.01f),
                 glm::vec3(0.9f, 0.05f, 0.04f), Material::Lamp);
            finish(mb, mb.vertexCount() - 24, 1.0f);
            if (electric) {
                // The battery pack on the down tube, and the hub motor's cable.
                obox(mb, glm::vec3(0.0f, bb.y + 0.2f, bb.z + 0.2f), glm::vec3(0.045f, 0, 0), glm::vec3(0, 0.06f, 0.0f), glm::vec3(0, 0.04f, 0.16f),
                     glm::vec3(0.12f, 0.12f, 0.13f), Material::Plain);
                obox(mb, glm::vec3(0.046f, bb.y + 0.22f, bb.z + 0.2f), glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.018f, 0), glm::vec3(0, 0, 0.1f),
                     d.frameColour, Material::Plain);
            }
        }
        if (d.frame == FrameStyle::Hybrid) {
            // Rear rack and a rear light on it; front reflector.
            const glm::vec3 top = rearAxle + glm::vec3(0, rr + 0.07f, 0.02f);
            const size_t first = mb.vertexCount();
            for (int s = -1; s <= 1; s += 2) {
                tube(mb, top + glm::vec3(float(s) * 0.07f, 0, 0.17f), top + glm::vec3(float(s) * 0.07f, 0, -0.2f), 0.005f, kBlackAlloy, Material::Metal, 6);
                tube(mb, top + glm::vec3(float(s) * 0.07f, 0, -0.18f), rearAxle + glm::vec3(float(s) * 0.07f, 0.0f, -0.01f), 0.005f, kBlackAlloy, Material::Metal, 6);
                tube(mb, top + glm::vec3(float(s) * 0.07f, 0, 0.16f), seatCluster + glm::vec3(float(s) * 0.025f, -0.02f, -0.01f), 0.004f, kBlackAlloy,
                     Material::Metal, 6);
            }
            for (int k = 0; k < 4; ++k)
                tube(mb, top + glm::vec3(-0.07f, 0, 0.15f - 0.11f * float(k)), top + glm::vec3(0.07f, 0, 0.15f - 0.11f * float(k)), 0.004f, kBlackAlloy,
                     Material::Metal, 6);
            finish(mb, first, 0.45f);
            obox(mb, top + glm::vec3(0.0f, -0.02f, -0.215f), glm::vec3(0.03f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.01f),
                 glm::vec3(0.9f, 0.05f, 0.04f), Material::Lamp);
            finish(mb, mb.vertexCount() - 24, 1.0f);
        }
        if (cargo) {
            // The cargo box: plywood sides and floor, a bench seat for a passenger with its belt.
            const float z0 = bb.z + 0.38f, z1 = frontAxle.z - 0.3f;
            const glm::vec3 wood(0.62f, 0.45f, 0.27f);
            mb.box(glm::vec3(-0.24f, 0.25f, z0), glm::vec3(0.24f, 0.27f, z1), wood, Material::Plain, false);
            mb.box(glm::vec3(-0.25f, 0.27f, z0), glm::vec3(-0.235f, 0.6f, z1), wood, Material::Plain, false);
            mb.box(glm::vec3(0.235f, 0.27f, z0), glm::vec3(0.25f, 0.6f, z1), wood, Material::Plain, false);
            mb.box(glm::vec3(-0.25f, 0.27f, z1 - 0.015f), glm::vec3(0.25f, 0.6f, z1), wood, Material::Plain, false);
            mb.box(glm::vec3(-0.25f, 0.27f, z0), glm::vec3(0.25f, 0.45f, z0 + 0.015f), wood, Material::Plain, false);
            mb.box(glm::vec3(-0.22f, 0.27f, z0 + 0.02f), glm::vec3(0.22f, 0.4f, z0 + 0.2f), glm::vec3(0.2f, 0.22f, 0.25f), Material::Plain, false);
            // Steering rod from the bars down to the front fork.
            const size_t first = mb.vertexCount();
            tube(mb, out.barPivot + glm::vec3(0.0f, -0.08f, 0.0f), htBottom + glm::vec3(0.0f, 0.0f, -0.03f), 0.006f, kSteel, Material::Metal, 6);
            finish(mb, first, 0.3f);
        }
        if (bmx) {
            // Rear pegs.
            const size_t first = mb.vertexCount();
            tube(mb, rearAxle + glm::vec3(-0.07f, 0, 0), rearAxle + glm::vec3(-0.17f, 0, 0), 0.019f, kSteel, Material::Metal, 12);
            tube(mb, rearAxle + glm::vec3(0.07f, 0, 0), rearAxle + glm::vec3(0.17f, 0, 0), 0.019f, kSteel, Material::Metal, 12);
            finish(mb, first, 0.35f);
        }
        out.frame = mb.data();
    }

    // --- Rear stays (swing about the bottom bracket, or the main pivot on a full-suspension frame) ---
    {
        MeshBuilder mb;
        out.rearPivot = mtb ? bb + glm::vec3(0.0f, 0.06f, -0.04f) : bb;
        const glm::vec3 paint = kWhite;
        const float r = mtb ? 0.015f : 0.0105f;
        const size_t first = mb.vertexCount();
        for (int s = -1; s <= 1; s += 2) {
            const float x = float(s) * 0.065f;
            tube(mb, glm::vec3(float(s) * 0.03f, out.rearPivot.y, out.rearPivot.z - 0.03f), rearAxle + glm::vec3(x, 0.0f, 0.01f), r * 1.2f, r, paint,
                 Material::Paint, 10);
            const glm::vec3 seatStayTop = mtb ? glm::mix(seatCluster, bb, 0.35f) + glm::vec3(float(s) * 0.02f, 0, -0.02f)
                                              : seatCluster + glm::vec3(float(s) * 0.02f, -0.02f, -0.015f);
            tube(mb, seatStayTop, rearAxle + glm::vec3(x, 0.01f, 0.0f), r * 0.95f, r * 0.8f, paint, Material::Paint, 10);
            // Dropouts.
            obox(mb, rearAxle + glm::vec3(x, 0.0f, 0.0f), glm::vec3(0.004f, 0, 0), glm::vec3(0, 0.022f, 0), glm::vec3(0, 0, 0.025f), paint, Material::Paint);
        }
        finish(mb, first, 0.35f);
        // Rear brake: disc caliper on the left stay, or a rim brake bridging the seat stays.
        if (mtb || road || electric || d.frame == FrameStyle::Hybrid)
            caliper(mb, rearAxle + glm::vec3(0.07f, 0.05f, 0.075f), glm::normalize(glm::vec3(0, 0.6f, 0.8f)), mtb ? glm::vec3(0.1f) : kAlloy);
        else
            caliper(mb, rearAxle + glm::vec3(0.0f, rr - 0.02f, 0.06f), glm::vec3(0, 1, 0), kAlloy);
        // Derailleur hanging under the cassette, its jockey wheels and cage.
        if (d.gears.size() > 3 && !cargo) {
            const size_t f2 = mb.vertexCount();
            const glm::vec3 hanger = rearAxle + glm::vec3(-0.07f, -0.02f, 0.0f);
            obox(mb, hanger + glm::vec3(-0.012f, -0.03f, 0.005f), glm::vec3(0.008f, 0, 0), glm::vec3(0, 0.025f, 0), glm::vec3(0, 0, 0.02f),
                 mtb ? kBlackAlloy : glm::vec3(0.3f), Material::Metal);
            ringX(mb, hanger + glm::vec3(-0.018f, -0.05f, 0.01f), 0.004f, 0.017f, 0.006f, kBlackAlloy, Material::Metal, 16);
            ringX(mb, hanger + glm::vec3(-0.018f, -0.11f, 0.0f), 0.004f, 0.017f, 0.006f, kBlackAlloy, Material::Metal, 16);
            obox(mb, hanger + glm::vec3(-0.024f, -0.08f, 0.005f), glm::vec3(0.002f, 0, 0), glm::vec3(0, 0.045f, 0), glm::vec3(0, 0, 0.015f),
                 kBlackAlloy, Material::Metal);
            finish(mb, f2, 0.3f);
        }
        // The chain (on the right, x < 0), from the chainring round the cog.
        const int ringTeeth = bmx ? 25 : mtb ? 32 : road ? 50 : dock ? 38 : 44;
        const float ringR = 0.00635f * float(ringTeeth) / kPi;
        const float cogR = 0.00635f * (bmx ? 9.0f : mtb ? 18.0f : 16.0f) / kPi;
        if (!dock) // the dock bike's chain is in its guard
            chain(mb, bb - glm::vec3(0.0f, 0.0f, 0.0f), ringR, rearAxle, cogR, -0.045f);
        if (dock || cargo) {
            // Rear fender on its stays.
            const size_t f3 = mb.vertexCount();
            torusX(mb, rearAxle, rr + 0.025f, 0.035f, 0.004f, kWhite, Material::Paint, 48, 6, 0.0f, 2.0f * kPi);
            finish(mb, f3, 0.2f);
        }
        out.rear = mb.data();
        // A fender drawn full circle would cut through the ground: keep the top 200 degrees only.
        if (dock || cargo) {
            auto& v = out.rear.vertices;
            auto& idx = out.rear.indices;
            std::vector<uint32_t> kept;
            for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                const glm::vec3 c = (v[idx[i]].position + v[idx[i + 1]].position + v[idx[i + 2]].position) / 3.0f;
                const glm::vec3 rel = c - rearAxle;
                const bool fenderTri = std::abs(glm::length(glm::vec2(rel.y, rel.z)) - (rr + 0.025f)) < 0.006f && std::abs(rel.x) < 0.04f;
                if (fenderTri && (rel.y < -0.05f || (rel.z > 0.05f && rel.y < 0.12f)))
                    continue;
                kept.insert(kept.end(), {idx[i], idx[i + 1], idx[i + 2]});
            }
            idx = kept;
        }
    }

    // --- Front: fork, stem, bars (all turn with the steering) ---
    {
        MeshBuilder mb;
        const glm::vec3 paint = kWhite;
        // Steerer above the head tube, the stem and its cap.
        const glm::vec3 steerTop = htTop + axis * 0.035f;
        const glm::vec3 grips = cargo ? glm::vec3(0.0f) : d.grips;
        {
            const size_t first = mb.vertexCount();
            tube(mb, htTop, steerTop, 0.016f, kBlackAlloy, Material::Metal, 12); // spacers
            finish(mb, first, 0.3f);
        }
        if (mtb) {
            // Suspension fork: crown, two stanchions into lowers, arch, axle.
            const size_t first = mb.vertexCount();
            obox(mb, htBottom - axis * 0.02f, glm::vec3(0.075f, 0, 0), axis * 0.015f, glm::vec3(0, -0.02f, 0.0f) * 0.0f + glm::cross(glm::vec3(1, 0, 0), axis) * 0.025f,
                 kBlackAlloy, Material::Metal);
            for (int s = -1; s <= 1; s += 2) {
                const glm::vec3 top = htBottom - axis * 0.02f + glm::vec3(float(s) * 0.058f, 0, 0);
                const glm::vec3 bottom = frontAxle + glm::vec3(float(s) * 0.058f, 0.0f, 0.0f);
                tube(mb, top, glm::mix(top, bottom, 0.45f), 0.018f, glm::vec3(0.85f, 0.6f, 0.2f), Material::Metal, 12); // gold stanchions
                tube(mb, glm::mix(top, bottom, 0.4f), bottom, 0.022f, 0.02f, kBlackAlloy, Material::Metal, 12);
            }
            tube(mb, glm::mix(htBottom, frontAxle, 0.55f) + glm::vec3(-0.058f, 0, 0.03f), glm::mix(htBottom, frontAxle, 0.55f) + glm::vec3(0.058f, 0, 0.03f),
                 0.012f, kBlackAlloy, Material::Metal, 10);
            finish(mb, first, 0.3f);
        } else {
            // Rigid fork: crown and two blades tapering to the dropouts.
            const size_t first = mb.vertexCount();
            obox(mb, htBottom - axis * 0.012f, glm::vec3(0.05f, 0, 0), axis * 0.012f, glm::cross(glm::vec3(1, 0, 0), axis) * 0.02f, paint, Material::Paint);
            for (int s = -1; s <= 1; s += 2)
                tube(mb, htBottom - axis * 0.02f + glm::vec3(float(s) * 0.042f, 0, 0), frontAxle + glm::vec3(float(s) * 0.05f, 0, 0), road ? 0.014f : 0.015f,
                     0.008f, paint, Material::Paint, 10);
            finish(mb, first, 0.35f);
        }
        // Front brake: disc caliper on the left fork leg, or a rim brake / a roller brake on the hub.
        if (d.frontBrakeTorque > 0.0f) {
            if (mtb || road || electric || d.frame == FrameStyle::Hybrid)
                caliper(mb, frontAxle + glm::vec3(0.06f, 0.055f, -0.06f), glm::normalize(glm::vec3(0, 0.7f, -0.7f)), mtb ? glm::vec3(0.1f) : kAlloy);
            else
                caliper(mb, frontAxle + glm::vec3(0.06f, 0.0f, 0.0f), glm::vec3(0, 1, 0), kSteel);
        }
        // Front fender.
        if (dock || cargo || d.frame == FrameStyle::Hybrid) {
            MeshBuilder f;
            torusX(f, frontAxle, fr + 0.025f, 0.033f, 0.004f, kWhite, Material::Paint, 48, 6);
            MeshData fd = f.data();
            std::vector<uint32_t> kept;
            for (size_t i = 0; i + 2 < fd.indices.size(); i += 3) {
                const glm::vec3 c = (fd.vertices[fd.indices[i]].position + fd.vertices[fd.indices[i + 1]].position + fd.vertices[fd.indices[i + 2]].position) / 3.0f;
                const glm::vec3 rel = c - frontAxle;
                const float a = std::atan2(rel.z, rel.y); // 0 = straight up, + forward
                if (a < -1.7f || a > 1.0f)
                    continue;
                kept.insert(kept.end(), {fd.indices[i], fd.indices[i + 1], fd.indices[i + 2]});
            }
            fd.indices = kept;
            for (auto& v : fd.vertices)
                v.uv = glm::vec2(0.2f, 0.0f);
            mb.append(fd, glm::mat3(1.0f), glm::vec3(0.0f));
        }
        // Bars (on the fork for everything but the cargo bike).
        auto buildBars = [&](MeshBuilder& bm, const glm::vec3& centre, const glm::vec3& from) {
            const size_t first = bm.vertexCount();
            const float hw = d.barWidth * 0.5f;
            // Stem.
            tube(bm, from, centre + glm::vec3(0.0f, -0.005f, 0.0f), 0.017f, 0.016f, mtb || bmx ? kBlackAlloy : kAlloy, Material::Metal, 12);
            if (road) {
                // Drop bars: tops, curving forward and down into the drops, with brake hoods.
                for (int s = -1; s <= 1; s += 2) {
                    std::vector<glm::vec3> pts;
                    for (int i = 0; i <= 8; ++i) {
                        const float t = float(i) / 8.0f * kPi;
                        pts.push_back(centre + glm::vec3(float(s) * (0.06f + hw * 0.7f * std::min(1.0f, float(i) * 0.5f)), -0.07f * (1.0f - std::cos(t)),
                                                         0.08f * std::sin(t) - (i == 8 ? 0.04f : 0.0f)));
                    }
                    bentTube(bm, pts, 0.0125f, kBlackAlloy, Material::Plain, 10);
                    // Brake hood and lever.
                    obox(bm, centre + glm::vec3(float(s) * (hw * 0.75f + 0.06f), -0.01f, 0.08f), glm::vec3(0.014f, 0, 0), glm::vec3(0, 0.02f, 0),
                         glm::vec3(0, 0, 0.035f), glm::vec3(0.06f), Material::Plain);
                    tube(bm, centre + glm::vec3(float(s) * (hw * 0.75f + 0.06f), -0.02f, 0.1f),
                         centre + glm::vec3(float(s) * (hw * 0.75f + 0.06f), -0.11f, 0.09f), 0.005f, kAlloy, Material::Metal, 6);
                }
                tube(bm, centre + glm::vec3(-0.06f, 0, 0), centre + glm::vec3(0.06f, 0, 0), 0.0159f, kBlackAlloy, Material::Plain, 10);
            } else {
                const float rise = bmx ? 0.2f : dock ? 0.07f : 0.02f;
                const float sweep = dock ? -0.12f : bmx ? -0.03f : -0.02f;
                for (int s = -1; s <= 1; s += 2)
                    bentTube(bm, {centre, centre + glm::vec3(float(s) * hw * 0.5f, rise * 0.6f, sweep * 0.3f), centre + glm::vec3(float(s) * hw, rise, sweep)},
                             0.011f, mtb || bmx ? kBlackAlloy : kAlloy, Material::Metal, 10);
                if (bmx) // crossbar
                    tube(bm, centre + glm::vec3(-hw * 0.4f, rise * 0.7f, 0.0f), centre + glm::vec3(hw * 0.4f, rise * 0.7f, 0.0f), 0.009f, kBlackAlloy, Material::Metal, 8);
                // Grips, brake levers, the share bike's bell and gear twister.
                for (int s = -1; s <= 1; s += 2) {
                    const glm::vec3 g = centre + glm::vec3(float(s) * hw, rise, sweep);
                    tube(bm, g - glm::vec3(float(s) * 0.12f, 0, 0), g, 0.0155f, mtb ? glm::vec3(0.1f, 0.1f, 0.1f) : glm::vec3(0.05f), Material::Plain, 10);
                    tube(bm, g - glm::vec3(float(s) * 0.13f, 0.0f, 0.0f), g - glm::vec3(float(s) * 0.05f, 0.0f, -0.05f), 0.005f, kAlloy, Material::Metal, 6);
                }
                if (dock || d.frame == FrameStyle::Hybrid) {
                    const size_t b0 = bm.vertexCount();
                    bm.ellipsoid(centre + glm::vec3(0.1f, 0.03f, -0.01f), glm::vec3(0.022f, 0.012f, 0.022f), kSteel, Material::Metal, 12, 6);
                    finish(bm, b0, 0.1f);
                }
            }
            finish(bm, first, 0.3f);
            // Cables: brake and gear housing looping from the levers back to the frame.
            for (int s = -1; s <= 1; s += 2)
                bentTube(bm, {centre + glm::vec3(float(s) * hw * 0.6f, 0.0f, 0.0f), centre + glm::vec3(float(s) * 0.08f, -0.06f, 0.1f),
                              from + glm::vec3(float(s) * 0.03f, -0.12f, 0.02f)},
                         0.0025f, glm::vec3(0.04f), Material::Plain, 5);
        };
        if (!cargo)
            buildBars(mb, grips, steerTop);
        out.front = mb.data();
        if (cargo) {
            MeshBuilder bm;
            buildBars(bm, d.grips, out.barPivot + glm::vec3(0.0f, 0.12f, 0.0f));
            out.bars = bm.data();
        }
    }

    // --- Wheels ---
    {
        WheelLook w;
        w.radius = fr;
        w.width = d.tyreWidth;
        w.spokes = road ? 24 : bmx ? 36 : mtb ? 28 : 32;
        w.knobbly = mtb || bmx;
        w.slick = road;
        w.tanwall = mtb;
        w.disc = mtb || road || electric || d.frame == FrameStyle::Hybrid;
        w.discRadius = mtb ? 0.1f : 0.08f;
        w.deepRim = road;
        w.rimColour = road || mtb || bmx ? kBlackAlloy : kAlloy;
        w.reflector = dock || d.frame == FrameStyle::Hybrid;
        out.wheelFront = wheelMesh(w);
        w.radius = rr;
        w.rear = true;
        w.cogs = dock || cargo || bmx ? 0 : int(d.gears.size());
        w.hubWidth = mtb ? 0.148f : 0.13f;
        w.spokes = road ? 28 : w.spokes;
        out.wheelRear = wheelMesh(w);
    }

    // --- Cranks and pedals ---
    {
        MeshBuilder mb;
        const glm::vec3 c(0.0f);
        const int ringTeeth = bmx ? 25 : mtb ? 32 : road ? 50 : dock ? 38 : 44;
        const float ringR = 0.00635f * float(ringTeeth) / kPi;
        size_t first = mb.vertexCount();
        sprocket(mb, c + glm::vec3(-0.045f, 0, 0), ringR, ringTeeth, 0.003f, mtb ? kBlackAlloy : kAlloy, Material::Metal, ringR * 0.55f);
        if (road) // inner ring (34)
            sprocket(mb, c + glm::vec3(-0.04f, 0, 0), 0.00635f * 34.0f / kPi, 34, 0.003f, kAlloy, Material::Metal, ringR * 0.5f);
        // Spider arms.
        for (int k = 0; k < 4; ++k) {
            const float t = 2.0f * kPi * float(k) / 4.0f + 0.4f;
            const glm::vec3 dd(0.0f, std::cos(t), std::sin(t));
            obox(mb, c + glm::vec3(-0.043f, 0, 0) + dd * (ringR * 0.45f), glm::vec3(0.003f, 0, 0), dd * (ringR * 0.38f), glm::cross(glm::vec3(1, 0, 0), dd) * 0.006f,
                 kAlloy, Material::Metal);
        }
        // Spindle and the two arms (right arm pointing down at angle 0, left arm up).
        tube(mb, c + glm::vec3(-0.06f, 0, 0), c + glm::vec3(0.06f, 0, 0), 0.012f, kSteel, Material::Metal, 10);
        for (int s = -1; s <= 1; s += 2) {
            const float x = float(-s) * 0.06f;
            const glm::vec3 tip(x, float(s) * -d.crankLength, 0.0f);
            tube(mb, glm::vec3(x, 0, 0), tip, 0.012f, 0.009f, mtb || bmx ? kBlackAlloy : kAlloy, Material::Metal, 10);
        }
        finish(mb, first, 0.3f);
        out.crank = mb.data();
        out.pedalOffset = 0.06f + 0.05f;
        MeshBuilder pm;
        first = pm.vertexCount();
        if (bmx || mtb) {
            // Flat platform pedal with pins.
            obox(pm, glm::vec3(0.0f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.008f, 0), glm::vec3(0, 0, 0.05f), kBlackAlloy, Material::Metal);
            for (int i = 0; i < 4; ++i)
                for (int sgn = -1; sgn <= 1; sgn += 2)
                    tube(pm, glm::vec3(-0.035f + 0.023f * float(i), float(sgn) * 0.008f, 0.042f), glm::vec3(-0.035f + 0.023f * float(i), float(sgn) * 0.013f, 0.042f),
                         0.002f, kSteel, Material::Metal, 4);
        } else if (road) {
            obox(pm, glm::vec3(0.0f), glm::vec3(0.035f, 0, 0), glm::vec3(0, 0.009f, 0), glm::vec3(0, 0, 0.04f), glm::vec3(0.06f), Material::Metal);
        } else {
            // Town pedal: rubber block on a cage, amber reflectors front and back.
            obox(pm, glm::vec3(0.0f), glm::vec3(0.045f, 0, 0), glm::vec3(0, 0.011f, 0), glm::vec3(0, 0, 0.035f), glm::vec3(0.07f), Material::Plain);
            obox(pm, glm::vec3(0.0f, 0.0f, 0.036f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.007f, 0), glm::vec3(0, 0, 0.0015f), glm::vec3(0.95f, 0.55f, 0.05f),
                 Material::Lamp);
            obox(pm, glm::vec3(0.0f, 0.0f, -0.036f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.007f, 0), glm::vec3(0, 0, 0.0015f), glm::vec3(0.95f, 0.55f, 0.05f),
                 Material::Lamp);
        }
        finish(pm, first, bmx || mtb ? 0.35f : 3.0f);
        out.pedal = pm.data();
    }
    return out;
}

BikeDockMeshes bikeDockMeshes()
{
    // Sized round the Divvy-Up: its front tyre ends at wheelbase/2 + radius ahead of the middle.
    const BikeDesign& d = bikeCatalogue()[size_t(BikeModel::DivvyUp)];
    const float tyreFront = 0.5f * d.wheelbase + d.frontRadius;
    const glm::vec3 dockGrey{0.32f, 0.33f, 0.35f};
    BikeDockMeshes out;
    {
        MeshBuilder mb;
        size_t first = mb.vertexCount();
        // Base plate: a ribbed steel slab 0.8 m wide running under the front of the bikes, bolted down.
        const float z0 = tyreFront - 0.55f, z1 = tyreFront + 0.45f;
        obox(mb, glm::vec3(0.0f, 0.012f, 0.5f * (z0 + z1)), glm::vec3(0.4f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.5f * (z1 - z0)),
             dockGrey, Material::Metal);
        for (int r = 0; r < 6; ++r) {
            const float z = z0 + 0.08f + float(r) * (z1 - z0 - 0.16f) / 5.0f;
            obox(mb, glm::vec3(0.0f, 0.026f, z), glm::vec3(0.39f, 0, 0), glm::vec3(0, 0.003f, 0), glm::vec3(0, 0, 0.012f), dockGrey * 1.15f, Material::Metal);
        }
        for (int bx = -1; bx <= 1; bx += 2)
            for (float bz : {z0 + 0.05f, z1 - 0.05f})
                mb.cylinder(glm::vec3(float(bx) * 0.34f, 0.024f, bz), 0.012f, 0.008f, kSteel, Material::Metal, 8);
        // Wheel guide: a channel the front tyre rolls into.
        for (int s = -1; s <= 1; s += 2)
            obox(mb, glm::vec3(float(s) * 0.045f, 0.06f, tyreFront - 0.25f), glm::vec3(0.006f, 0, 0), glm::vec3(0, 0.04f, 0), glm::vec3(0, 0, 0.3f),
                 dockGrey, Material::Metal);
        finish(mb, first, 0.45f);
        // The post: a cast pillar leaning back toward the bike, its head holding the lock jaw at basket height.
        first = mb.vertexCount();
        const glm::vec3 foot(0.0f, 0.024f, tyreFront + 0.22f), head(0.0f, 0.78f, tyreFront + 0.12f);
        tube(mb, foot, head, 0.075f, 0.06f, dockGrey, Material::Metal, 16);
        obox(mb, head + glm::vec3(0.0f, 0.03f, -0.02f), glm::vec3(0.07f, 0, 0), glm::vec3(0, 0.09f, 0.0f), glm::vec3(0, 0, 0.085f), dockGrey * 0.85f,
             Material::Metal);
        // Lock jaw facing the bike, with the slot the carrier's tab goes into.
        obox(mb, head + glm::vec3(0.0f, 0.0f, -0.11f), glm::vec3(0.05f, 0, 0), glm::vec3(0, 0.045f, 0), glm::vec3(0, 0, 0.025f), kBlackAlloy,
             Material::Metal);
        obox(mb, head + glm::vec3(0.0f, 0.0f, -0.137f), glm::vec3(0.012f, 0, 0), glm::vec3(0, 0.032f, 0), glm::vec3(0, 0, 0.002f), glm::vec3(0.01f),
             Material::Plain);
        finish(mb, first, 0.35f);
        // Status lights (green: bike locked and charged) and the bay number plate.
        obox(mb, head + glm::vec3(-0.03f, 0.1f, -0.086f), glm::vec3(0.008f, 0, 0), glm::vec3(0, 0.008f, 0), glm::vec3(0, 0, 0.002f),
             glm::vec3(0.1f, 0.95f, 0.25f), Material::Plain);
        obox(mb, head + glm::vec3(0.03f, 0.1f, -0.086f), glm::vec3(0.008f, 0, 0), glm::vec3(0, 0.008f, 0), glm::vec3(0, 0, 0.002f),
             glm::vec3(0.35f, 0.05f, 0.04f), Material::Plain);
        obox(mb, head + glm::vec3(0.0f, 0.16f, -0.075f), glm::vec3(0.04f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, 0.002f), d.frameColour,
             Material::Plain);
        out.bay = mb.data();
    }
    {
        MeshBuilder mb;
        size_t first = mb.vertexCount();
        // The kiosk stands on its own plate where the row ends, facing the sidewalk (+Z side is the block).
        const glm::vec3 c(0.0f, 0.0f, tyreFront - 0.1f);
        obox(mb, c + glm::vec3(0.0f, 0.012f, 0.0f), glm::vec3(0.45f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, 0, 0.45f), dockGrey, Material::Metal);
        // Body: a tall slim cabinet.
        obox(mb, c + glm::vec3(0.0f, 0.86f, 0.0f), glm::vec3(0.26f, 0, 0), glm::vec3(0, 0.84f, 0), glm::vec3(0, 0, 0.17f), dockGrey, Material::Metal);
        finish(mb, first, 0.4f);
        // The brand stripe and the map board on the street side (-Z), the pay screen and card reader on the sidewalk side.
        obox(mb, c + glm::vec3(0.0f, 1.45f, -0.172f), glm::vec3(0.262f, 0, 0), glm::vec3(0, 0.07f, 0), glm::vec3(0, 0, 0.003f), d.frameColour,
             Material::Plain);
        obox(mb, c + glm::vec3(0.0f, 0.95f, -0.173f), glm::vec3(0.22f, 0, 0), glm::vec3(0, 0.38f, 0), glm::vec3(0, 0, 0.002f), glm::vec3(0.86f, 0.87f, 0.82f),
             Material::Plain);
        // A street map, drawn as blocks and a lake.
        for (int i = 0; i < 5; ++i)
            for (int j = 0; j < 7; ++j)
                obox(mb, c + glm::vec3(-0.17f + 0.07f * float(i), 0.66f + 0.075f * float(j), -0.1755f), glm::vec3(0.028f, 0, 0), glm::vec3(0, 0.03f, 0),
                     glm::vec3(0, 0, 0.0005f), (i + j) % 5 == 0 ? glm::vec3(0.45f, 0.62f, 0.38f) : glm::vec3(0.7f, 0.7f, 0.68f), Material::Plain);
        obox(mb, c + glm::vec3(0.19f, 0.95f, -0.1755f), glm::vec3(0.025f, 0, 0), glm::vec3(0, 0.36f, 0), glm::vec3(0, 0, 0.0005f), glm::vec3(0.3f, 0.5f, 0.75f),
             Material::Plain);
        obox(mb, c + glm::vec3(0.0f, 1.2f, 0.172f), glm::vec3(0.16f, 0, 0), glm::vec3(0, 0.11f, 0), glm::vec3(0, 0, 0.004f), glm::vec3(0.02f), Material::Plain);
        obox(mb, c + glm::vec3(0.0f, 1.2f, 0.176f), glm::vec3(0.14f, 0, 0), glm::vec3(0, 0.09f, 0), glm::vec3(0, 0, 0.001f), glm::vec3(0.08f, 0.3f, 0.5f),
             Material::Lamp); // the screen, lit at night with the lamp bit
        finish(mb, mb.vertexCount() - 24, 0.0f);
        obox(mb, c + glm::vec3(0.0f, 1.0f, 0.19f), glm::vec3(0.07f, 0, 0), glm::vec3(0, 0.05f, 0), glm::vec3(0, 0, 0.02f), glm::vec3(0.05f), Material::Plain);
        obox(mb, c + glm::vec3(0.0f, 1.0f, 0.211f), glm::vec3(0.035f, 0, 0), glm::vec3(0, 0.003f, 0), glm::vec3(0, 0, 0.002f), glm::vec3(0.01f), Material::Plain);
        // Solar panel roof, tilted to the south (-Z in the city's frame isn't south, but near enough for a tilt).
        first = mb.vertexCount();
        tube(mb, c + glm::vec3(0.0f, 1.7f, 0.0f), c + glm::vec3(0.0f, 1.95f, 0.0f), 0.03f, dockGrey, Material::Metal, 10);
        finish(mb, first, 0.4f);
        const glm::vec3 tilt = glm::normalize(glm::vec3(0.0f, 0.94f, -0.34f));
        const glm::vec3 across = glm::normalize(glm::cross(tilt, glm::vec3(1, 0, 0)));
        obox(mb, c + glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.42f, 0, 0), tilt * 0.02f, across * 0.32f, glm::vec3(0.25f), Material::Plain);
        obox(mb, c + glm::vec3(0.0f, 2.0f, 0.0f) + tilt * 0.021f, glm::vec3(0.4f, 0, 0), tilt * 0.001f, across * 0.3f, glm::vec3(0.03f, 0.05f, 0.12f),
             Material::Metal);
        finish(mb, mb.vertexCount() - 24, 0.12f);
        out.kiosk = mb.data();
    }
    return out;
}

} // namespace sandbox::bikes
