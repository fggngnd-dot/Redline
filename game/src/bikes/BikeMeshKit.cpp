#include "bikes/BikeMeshKit.h"

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::bikes::kit {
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
          int seg, bool caps)
{
    const glm::vec3 d = b - a;
    if (glm::dot(d, d) < 1e-10f)
        return;
    glm::vec3 sa, sb;
    basis(glm::normalize(d), sa, sb);
    std::vector<LoftRing> rings{{a, r0, r0, colour}, {b, r1, r1, colour}};
    mb.loft(rings, sa, sb, seg, m, caps, caps);
}
void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& colour, Material m, int seg)
{
    tube(mb, a, b, r, r, colour, m, seg);
}

// A bent tube through `pts` (smooth: one loft, rings at each point, turned to follow the bend).
void bentTube(MeshBuilder& mb, const std::vector<glm::vec3>& pts, float r, const glm::vec3& colour, Material m, int seg)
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
void torusX(MeshBuilder& mb, const glm::vec3& c, float R, float ra, float rb, const glm::vec3& colour, Material m, int around,
            int section, float sectionFrom, float sectionTo)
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
void ringX(MeshBuilder& mb, const glm::vec3& c, float r0, float r1, float thick, const glm::vec3& colour, Material m, int around)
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
        tube(mb, glm::vec3(-half, 0, 0), glm::vec3(half, 0, 0), w.hubMotor ? 0.072f : w.cogs == 0 && w.rear ? 0.03f : 0.016f,
             w.hubMotor ? kBlackAlloy : kAlloy, Material::Metal, w.hubMotor ? 36 : 16);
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
            const float flange = w.hubMotor ? 0.068f : 0.026f;
            const glm::vec3 atHub = c + glm::vec3(side * half * 0.8f, std::cos(hubT) * flange, std::sin(hubT) * flange);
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

} // namespace sandbox::bikes::kit
