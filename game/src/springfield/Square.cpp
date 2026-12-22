#include "Square.h"

#include "../GroundMeshes.h"
#include "../Random.h"
#include "../Signs.h"
#include "../Surfaces.h"
#include "HouseSurfaces.h"
#include "Springfield.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <vector>

namespace sandbox::springfield {

using redline::Material;
using redline::MeshBuilder;

namespace {

using buildings::Facade;

const glm::vec3 kCream{0.86f, 0.80f, 0.68f};     // glazed terra cotta
const glm::vec3 kPaleStone{1.55f, 1.52f, 1.42f}; // limestone (its texture is dark)
const glm::vec3 kWhiteTrim{0.93f, 0.90f, 0.83f};
const glm::vec3 kDarkFrame{0.12f, 0.15f, 0.13f};

// A wall of a lot in its own coordinates: u along it from its left end as you face it, v up, d out.
struct Face {
    glm::vec3 o{0.0f}, t{0.0f}, n{0.0f};
    float len = 0.0f;
    glm::vec3 at(float u, float v, float d) const { return o + t * u + glm::vec3(0, v, 0) + n * d; }
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 c, Material m = Material::Plain) const
    {
        const glm::vec3 a = at(u0, v0, d0), b = at(u1, v1, d1);
        mb.box(glm::min(a, b), glm::max(a, b), c, m, false);
    }
};

Face faceOf(glm::vec4 r, int side, float y)
{
    switch (side) {
    case 0: return {{r.z, y, r.y}, {-1, 0, 0}, {0, 0, -1}, r.z - r.x};
    case 1: return {{r.x, y, r.w}, {1, 0, 0}, {0, 0, 1}, r.z - r.x};
    case 2: return {{r.x, y, r.y}, {0, 0, 1}, {-1, 0, 0}, r.w - r.y};
    default: return {{r.z, y, r.w}, {0, 0, -1}, {1, 0, 0}, r.w - r.y};
    }
}

// A sign cut close round its lettering (its panel is eight times as wide as it is high).
void nameOn(MeshBuilder& mb, const char* name, const Face& f, float u, float v, float d, float height, float aspect)
{
    const SignRef* s = signNamed(name);
    if (!s)
        return;
    SignRef cut = *s;
    if (aspect < cut.aspect) {
        const float mid = (cut.uv0.x + cut.uv1.x) * 0.5f, half = (cut.uv1.x - cut.uv0.x) * 0.5f * aspect / cut.aspect;
        cut.uv0.x = mid - half;
        cut.uv1.x = mid + half;
        cut.aspect = aspect;
    }
    wallSign(mb, f.at(u, v, d), f.n, height, cut);
}

// Neon came to the square in the 1930s and most of it was gone by the plaza.
bool neonYears(int year) { return year >= 1930 && year < 1968; }

// Glass tube: a thin bar that glows (the shader lights it four times over by day and twelve by night).
void tube(MeshBuilder& mb, const Face& f, float u0, float u1, float v0, float v1, float d, glm::vec3 c)
{
    mb.texture = -1;
    f.box(mb, u0, u1, v0, v1, d, d + 0.03f, c, Material::Emissive);
}

void tubeRing(MeshBuilder& mb, const Face& f, float u0, float u1, float v0, float v1, float d, glm::vec3 c)
{
    const float w = 0.035f;
    tube(mb, f, u0, u1, v0, v0 + w, d, c);
    tube(mb, f, u0, u1, v1 - w, v1, d, c);
    tube(mb, f, u0, u0 + w, v0, v1, d, c);
    tube(mb, f, u1 - w, u1, v0, v1, d, c);
}

const glm::vec3 kNeonRed{0.55f, 0.06f, 0.04f}, kNeonBlue{0.06f, 0.16f, 0.55f}, kNeonGreen{0.05f, 0.5f, 0.14f}, kNeonGold{0.55f, 0.32f, 0.05f};

// A tube along a drawn line (metres along and up the wall), bent like the real ones: six-sided, a glow on every side.
void tubeLine(MeshBuilder& mb, const Face& f, const std::vector<glm::vec2>& line, float d, float r, glm::vec3 c, bool closed, Material m)
{
    mb.texture = -1;
    const size_t n = line.size();
    for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
        const glm::vec3 a = f.at(line[i].x, line[i].y, d), b = f.at(line[(i + 1) % n].x, line[(i + 1) % n].y, d);
        const glm::vec3 along = glm::normalize(b - a), side = glm::cross(along, f.n);
        for (int k = 0; k < 6; ++k) {
            const float t0 = float(k) * 1.0471976f, t1 = float(k + 1) * 1.0471976f;
            const glm::vec3 p = (side * std::cos(t0) + f.n * std::sin(t0)) * r, q = (side * std::cos(t1) + f.n * std::sin(t1)) * r;
            mb.quad(a + p, b + p, b + q, a + q, c, m);
        }
    }
}

// The boot shop's sign, hung out over the pavement: a sheet metal box on brackets. Its glass is drawn apart
// (bootNeon), because it flickers, goes out and comes back.
constexpr float kBlade0 = 4.35f, kBlade1 = 7.15f, kBladeIn = 0.32f, kBladeOut = 1.72f, kBladeHalf = 0.13f;

void bootBlade(MeshBuilder& mb, const Face& f)
{
    const float mid = f.len * 0.5f;
    mb.texture = surfaces().metal;
    f.box(mb, mid - kBladeHalf, mid + kBladeHalf, kBlade0, kBlade1, kBladeIn, kBladeOut, glm::vec3(0.08f, 0.16f, 0.10f));
    for (float v : {kBlade0 + 0.35f, kBlade1 - 0.35f}) // the brackets it hangs on
        f.box(mb, mid - 0.03f, mid + 0.03f, v - 0.03f, v + 0.03f, 0.0f, kBladeIn, glm::vec3(0.12f));
    f.box(mb, mid - 0.02f, mid + 0.02f, kBlade1, kBlade1 + 0.04f, 0.0f, kBladeOut, glm::vec3(0.12f)); // the stay along the top
    // The switch beside the door, and the pipe its wires go up in.
    f.box(mb, 0.13f, 0.37f, 1.28f, 1.62f, 0.0f, 0.11f, glm::vec3(0.42f, 0.44f, 0.43f));
    f.box(mb, 0.155f, 0.345f, 1.31f, 1.59f, 0.11f, 0.12f, glm::vec3(0.52f, 0.54f, 0.52f));
    f.box(mb, 0.235f, 0.265f, 1.62f, 4.1f, 0.0f, 0.03f, glm::vec3(0.36f));
    f.box(mb, 0.235f, mid, 4.07f, 4.1f, 0.0f, 0.03f, glm::vec3(0.36f));
    f.box(mb, mid - 0.015f, mid + 0.015f, 4.07f, kBlade0 + 0.33f, 0.0f, 0.03f, glm::vec3(0.36f));
    mb.texture = -1;
}

// After a fire: sheets of plywood over every opening, and soot up the wall above each.
void boardedUp(MeshBuilder& mb, const Face& f, float roofV, uint64_t seed)
{
    const Surfaces& s = surfaces();
    Random r(hashOf(seed, 0xF13E));
    auto sheet = [&](float u0, float u1, float v0, float v1, float d) {
        const float wide = 1.22f; // four feet
        for (float u = u0; u < u1 - 0.05f; u += wide) {
            const float e = std::min(u + wide, u1), lift = r.range(-0.03f, 0.03f);
            mb.texture = s.wood;
            f.box(mb, u + 0.006f, e - 0.006f, v0 + lift, v1 + lift, d, d + 0.02f, glm::vec3(0.80f, 0.66f, 0.46f) * r.range(0.82f, 1.05f));
        }
        mb.texture = -1;
    };
    auto soot = [&](float u0, float u1, float v, float h) {
        const int n = 9;
        std::vector<glm::vec2> top;
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / float(n), bow = std::sin(3.1415927f * t);
            top.push_back({glm::mix(u0 - 0.1f, u1 + 0.1f, t), v + h * (0.25f + 0.75f * bow) * r.range(0.75f, 1.1f)});
        }
        mb.texture = s.plaster;
        for (int i = 0; i < n; ++i) {
            const glm::vec2 a = top[size_t(i)], b = top[size_t(i + 1)];
            const float ma = v + (a.y - v) * 0.55f, mb2 = v + (b.y - v) * 0.55f;
            mb.quad(f.at(a.x, v, 0.012f), f.at(b.x, v, 0.012f), f.at(b.x, mb2, 0.012f), f.at(a.x, ma, 0.012f), glm::vec3(0.045f), Material::Plain);
            mb.quad(f.at(a.x, ma, 0.010f), f.at(b.x, mb2, 0.010f), f.at(b.x, b.y, 0.010f), f.at(a.x, a.y, 0.010f), glm::vec3(0.17f, 0.16f, 0.15f), Material::Plain);
        }
        mb.texture = -1;
    };
    sheet(0.42f, f.len - 0.42f, 0.05f, 2.98f, 0.03f);
    soot(0.5f, f.len - 0.5f, 3.6f, 1.5f);
    for (float v = 5.35f; v + 2.0f < roofV; v += 3.6f)
        for (float u : {f.len * 0.25f, f.len * 0.75f}) {
            sheet(u - 0.72f, u + 0.72f, v - 0.55f, v + 1.75f, 0.05f);
            soot(u - 0.66f, u + 0.66f, v + 1.78f, 1.2f);
        }
}

// A canvas awning along a shop front, striped.
void awning(MeshBuilder& mb, const Face& f, float u0, float u1, float v, glm::vec3 a, glm::vec3 b)
{
    mb.texture = surfaces().cotton;
    const int n = std::max(2, int((u1 - u0) / 0.35f));
    const float w = (u1 - u0) / float(n);
    for (int i = 0; i < n; ++i) {
        const float x0 = u0 + w * float(i), x1 = x0 + w;
        const glm::vec3 c = i % 2 ? a : b;
        mb.quad(f.at(x0, v - 0.65f, 1.35f), f.at(x1, v - 0.65f, 1.35f), f.at(x1, v, 0.06f), f.at(x0, v, 0.06f), c, Material::Plain);
        mb.quad(f.at(x1, v - 0.66f, 1.35f), f.at(x0, v - 0.66f, 1.35f), f.at(x0, v - 0.01f, 0.06f), f.at(x1, v - 0.01f, 0.06f), c * 0.7f, Material::Plain);
        f.box(mb, x0, x1, v - 0.88f, v - 0.65f, 1.33f, 1.36f, c);
    }
    mb.texture = -1;
}

// Heer's tower: white brick over 40 ft high, a red band round its top with the name on every side.
void heersTower(MeshBuilder& mb, const Lot& lot, float roofY, bool far)
{
    const float h = 12.4f, half = 4.2f;
    const glm::vec2 c{lot.x1 - 9.5f, (lot.z0 + lot.z1) * 0.5f};
    const glm::vec4 r{c.x - half, c.y - half, c.x + half, c.y + half};
    const Surfaces& s = surfaces();
    mb.texture = houseSurfaces().paint; // brick, painted white
    mb.box({r.x, roofY, r.y}, {r.z, roofY + h, r.w}, glm::vec3(0.93f, 0.92f, 0.88f), Material::Plain);
    mb.texture = s.plaster;
    mb.box({r.x - 0.15f, roofY + h - 3.2f, r.y - 0.15f}, {r.z + 0.15f, roofY + h - 2.95f, r.w + 0.15f}, kCream, Material::Plain, false);
    mb.texture = s.metal;
    mb.box({r.x - 0.1f, roofY + h - 2.7f, r.y - 0.1f}, {r.z + 0.1f, roofY + h - 0.25f, r.w + 0.1f}, glm::vec3(0.62f, 0.09f, 0.08f), Material::Plain, false);
    mb.texture = -1;
    for (int side = 0; side < 4; ++side) {
        const Face f = faceOf(r, side, roofY);
        nameOn(mb, "HEERS", f, f.len * 0.5f, h - 1.48f, 0.13f, 1.75f, 4.6f);
        if (far)
            continue;
        // The observation room's windows under the band.
        for (int i = 0; i < 3; ++i) {
            const float u = f.len * (0.2f + 0.3f * float(i));
            f.box(mb, u - 0.6f, u + 0.6f, h - 5.4f, h - 3.6f, 0.0f, 0.05f, glm::vec3(0.86f));
            f.box(mb, u - 0.5f, u + 0.5f, h - 5.3f, h - 3.7f, 0.05f, 0.06f, glm::vec3(0.16f, 0.19f, 0.21f));
        }
        if (neonYears(lot.year))
            tubeRing(mb, f, 0.1f, f.len - 0.1f, h - 2.55f, h - 0.4f, 0.13f, kNeonRed);
    }
    // The flagpole.
    mb.texture = s.metal;
    mb.cylinder({c.x, roofY + h, c.y}, 0.06f, 7.0f, glm::vec3(0.8f), Material::Plain, 8);
    mb.texture = -1;
}

// 1960s: orange panels between white ribs, arched under a deep overhang, over all of Heer's old front.
void heersScreen(MeshBuilder& mb, const Lot& lot, float baseY, float roofY)
{
    const glm::vec4 r{lot.x0, lot.z0, lot.x1, lot.z1};
    for (int side : {3, 1}) {
        const Face f = faceOf(r, side, baseY);
        const float v0 = 5.0f, v1 = roofY - baseY + 0.4f;
        const int n = std::max(4, int(f.len / 1.9f));
        const float w = f.len / float(n);
        mb.texture = surfaces().metal;
        for (int i = 0; i < n; ++i)
            f.box(mb, w * float(i) + 0.16f, w * float(i + 1) - 0.16f, v0, v1 - 0.8f, 0.45f, 0.5f, glm::vec3(0.85f, 0.36f, 0.09f));
        mb.texture = surfaces().concrete;
        for (int i = 0; i <= n; ++i) {
            const float u = w * float(i);
            f.box(mb, std::max(u - 0.16f, 0.0f), std::min(u + 0.16f, f.len), v0 - 0.3f, v1, 0.4f, 0.8f, glm::vec3(1.25f));
            if (i < n) // the arch between two ribs, in steps
                for (int k = 0; k < 3; ++k) {
                    const float in = 0.16f + 0.22f * float(k), drop = 0.7f - 0.25f * float(k);
                    f.box(mb, u + in, u + in + 0.22f, v1 - 0.8f - drop, v1, 0.42f, 0.7f, glm::vec3(1.25f));
                    f.box(mb, u + w - in - 0.22f, u + w - in, v1 - 0.8f - drop, v1, 0.42f, 0.7f, glm::vec3(1.25f));
                }
        }
        f.box(mb, 0.0f, f.len, v1, v1 + 0.6f, 0.0f, 1.8f, glm::vec3(1.25f));
    }
    mb.texture = -1;
}

// The Electric: a tall blank front with bands running round it, a marquee over the pavement, the box office between its doors.
void electric(MeshBuilder& mb, const Lot& lot, float baseY, float roofY, bool far)
{
    const Face f = faceOf({lot.x0, lot.z0, lot.x1, lot.z1}, lot.facing, baseY);
    const Surfaces& s = surfaces();
    const float top = roofY - baseY + 1.0f, mid = f.len * 0.5f;
    const bool moderne = lot.year == 0 || lot.year >= 1930;
    if (!moderne) { // as it opened in 1916
        nameOn(mb, "ELECTRIC THEATER", f, mid, 5.6f, 0.02f, 0.9f, 8.0f);
        return;
    }
    mb.texture = houseSurfaces().paint;
    f.box(mb, 0.0f, f.len, 4.0f, top + 1.6f, 0.0f, 0.3f, glm::vec3(0.93f, 0.89f, 0.78f));
    mb.texture = s.metal;
    for (float v = 6.6f; v < top + 1.2f; v += 0.75f)
        f.box(mb, 0.0f, f.len, v, v + 0.16f, 0.3f, 0.36f, glm::vec3(0.50f, 0.13f, 0.11f));
    // The fin up the middle.
    f.box(mb, mid - 0.9f, mid + 0.9f, 4.0f, top + 4.2f, 0.3f, 0.75f, glm::vec3(0.16f, 0.34f, 0.36f));
    // The marquee, its ends rounded in steps.
    const bool lit = lot.year != 0 && lot.year < 1980;
    const glm::vec3 marquee{0.90f, 0.86f, 0.74f};
    for (int k = 0; k < 4; ++k) {
        const float in = 0.35f * float(k * k) * 0.45f;
        f.box(mb, 1.2f + in, f.len - 1.2f - in, 3.35f, 4.55f, 0.3f + 0.62f * float(k), 0.3f + 0.62f * float(k + 1), marquee);
    }
    nameOn(mb, "ELECTRIC THEATER", f, mid, 3.97f, 2.8f, 0.85f, 8.0f);
    if (far)
        return;
    if (lit) {
        const float e = 1.2f + 0.35f * 9.0f * 0.45f;
        for (float v : {3.38f, 4.48f})
            tube(mb, f, e, f.len - e, v, v + 0.04f, 2.79f, kNeonRed);
        for (float u : {mid - 0.95f, mid + 0.9f})
            tube(mb, f, u, u + 0.05f, 4.8f, top + 4.1f, 0.76f, kNeonGreen);
        for (float v = 6.5f; v < top + 1.2f; v += 1.5f) {
            tube(mb, f, 0.2f, mid - 1.0f, v, v + 0.04f, 0.37f, kNeonBlue);
            tube(mb, f, mid + 1.0f, f.len - 0.2f, v, v + 0.04f, 0.37f, kNeonBlue);
        }
        // Bulbs under the marquee.
        for (float u = 2.6f; u < f.len - 2.4f; u += 0.7f)
            for (float d = 0.7f; d < 2.7f; d += 0.65f)
                f.box(mb, u - 0.05f, u + 0.05f, 3.29f, 3.36f, d - 0.05f, d + 0.05f, glm::vec3(0.34f, 0.24f, 0.10f), Material::Emissive);
    }
    // The box office, out in front of the doors.
    mb.texture = s.metal;
    f.box(mb, mid - 0.8f, mid + 0.8f, 0.0f, 1.0f, 0.05f, 1.1f, glm::vec3(0.16f, 0.34f, 0.36f));
    f.box(mb, mid - 0.85f, mid + 0.85f, 2.3f, 2.6f, 0.05f, 1.15f, glm::vec3(0.75f, 0.75f, 0.72f));
    mb.texture = -1;
    f.box(mb, mid - 0.72f, mid + 0.72f, 1.0f, 2.3f, 0.1f, 1.02f, glm::vec3(0.20f, 0.24f, 0.25f));
    // Poster cases either side.
    for (float u : {1.0f, f.len - 1.0f}) {
        f.box(mb, u - 0.45f, u + 0.45f, 0.8f, 2.4f, 0.0f, 0.08f, glm::vec3(0.72f, 0.70f, 0.62f));
        f.box(mb, u - 0.36f, u + 0.36f, 0.9f, 2.3f, 0.08f, 0.09f, glm::vec3(0.55f, 0.20f, 0.12f));
    }
}

} // namespace

FrontLook frontLook(const Lot& lot)
{
    FrontLook f;
    const int year = lot.year == 0 ? 2024 : lot.year;
    const bool classic = year < 1970; // its own shop is still there
    switch (lot.front) {
    case Front::Heers: // 1915: seven floors in cream terra cotta, red granite at the pavement
        f = {7, Facade::Plaster, kCream, kCream, kDarkFrame, {0.32f, 0.12f, 0.10f}, 3.9f, 3.1f, 2.35f, true, false, "HEERS"};
        break;
    case Front::HeersAnnex: // 1951, flat walls in tan brick
        f = {2, Facade::YellowBrick, {1.1f, 1.02f, 0.92f}, kCream, {0.75f, 0.76f, 0.75f}, {0.62f, 0.09f, 0.08f}, 4.4f, 2.2f, 1.5f, false, false, "HEERS"};
        break;
    case Front::BakerBlock: // 1887, the first lift in town
        f = {5, Facade::RedBrick, {1.0f, 0.94f, 0.9f}, {0.72f, 0.66f, 0.56f}, {0.3f, 0.2f, 0.14f}, {0.14f, 0.1f, 0.07f}, 2.6f, 1.15f, 2.3f, true, false, "BAKER BLOCK"};
        break;
    case Front::Landers: // 1915, ten floors
        f = {10, Facade::YellowBrick, {1.12f, 1.06f, 0.98f}, kWhiteTrim, kDarkFrame, {0.1f, 0.1f, 0.09f}, 3.2f, 2.0f, 2.1f, true, false, "LANDERS BUILDING"};
        break;
    case Front::Nathan: // 1914, Craftsman, a band of many-paned windows
        f = {2, Facade::DarkBrick, glm::vec3(1.0f), kCream, {0.86f, 0.85f, 0.78f}, {0.12f, 0.2f, 0.14f}, 2.4f, 2.05f, 2.2f, true, false,
             year < 1935 ? "NATHAN CLOTHING CO." : classic ? "BARTHOLOMEW'S" : nullptr};
        break;
    case Front::StateSavings:
        f = {2, Facade::Plaster, kCream, kCream, kDarkFrame, {0.1f, 0.12f, 0.2f}, 4.4f, 3.0f, 2.2f, true, false, year < 1935 ? "STATE SAVINGS & TRUST" : nullptr};
        break;
    case Front::QueenCity:
        f = {2, Facade::Limestone, kPaleStone, {0.95f, 0.94f, 0.9f}, kDarkFrame, {0.15f, 0.14f, 0.12f}, 4.4f, 2.8f, 2.2f, true, false, year < 1935 ? "QUEEN CITY BANK" : nullptr};
        break;
    case Front::Electric:
        f = {2, Facade::RedBrick, glm::vec3(0.95f), kWhiteTrim, kDarkFrame, {0.16f, 0.05f, 0.05f}, 3.0f, 1.5f, 2.0f, year < 1930, true, "ELECTRIC THEATER"};
        break;
    case Front::Reps: // three floors of big windows in pale terra cotta; a chain store after 1939
        f = {3, Facade::Plaster, {0.87f, 0.83f, 0.75f}, kCream, kDarkFrame, {0.1f, 0.1f, 0.12f}, 3.4f, 2.7f, 2.3f, true, false,
             year < 1939 ? "REPS DRY GOODS CO." : classic ? "J. C. PENNILESS" : nullptr};
        break;
    case Front::Holland: // 1914, five floors of brick and terra cotta, wide banks of sashes
        f = {5, Facade::RedBrick, {1.05f, 1.0f, 0.96f}, kCream, {0.9f, 0.89f, 0.84f}, {0.1f, 0.09f, 0.08f}, 3.3f, 2.5f, 2.1f, true, false, "HOLLAND BUILDING"};
        break;
    case Front::Dixie: // two banks' halves, stuccoed over since
        f = {3, Facade::Plaster, {0.88f, 0.84f, 0.76f}, kWhiteTrim, kDarkFrame, {0.4f, 0.1f, 0.2f}, 2.2f, 1.1f, 2.0f, true, false, classic && year >= 1930 ? "DIXIE FROCK SHOP" : nullptr};
        break;
    case Front::Weaver:
        f = {3, Facade::Plaster, {0.82f, 0.85f, 0.84f}, kWhiteTrim, kDarkFrame, {0.1f, 0.16f, 0.3f}, 2.2f, 1.1f, 2.0f, true, false, classic && year >= 1930 ? "WEAVER SHOE CO." : nullptr};
        break;
    case Front::WalkOver:
        f = {3, Facade::Limestone, kPaleStone, {0.95f, 0.94f, 0.9f}, kDarkFrame, {0.08f, 0.16f, 0.1f}, 2.2f, 1.3f, 2.1f, true, false, lot.bootShop == BootShop::Kept || (classic && lot.bootShop != BootShop::Gone) ? "TREAD-OVER BOOT SHOP" : nullptr};
        if (lot.bootShop == BootShop::Boarded)
            f.tint *= 0.62f; // smoke
        break;
    case Front::LeviWolfe:
        f = {3, Facade::Plaster, kCream * 0.97f, kCream, kDarkFrame, {0.12f, 0.1f, 0.08f}, 3.2f, 2.5f, 2.2f, true, false, year < 1935 ? "LEVI-WOLFE CLOTHING" : nullptr};
        break;
    case Front::Newberry:
        f = {2, Facade::RedBrick, glm::vec3(1.0f), kWhiteTrim, kDarkFrame, {0.5f, 0.07f, 0.06f}, 3.0f, 1.5f, 1.9f, true, false, classic && year >= 1930 ? "J. J. NEWBURIED CO." : nullptr};
        break;
    case Front::Woolworth: // 1954, a low modern box
        f = {2, Facade::YellowBrick, {1.15f, 1.08f, 0.98f}, {0.8f, 0.8f, 0.78f}, {0.75f, 0.76f, 0.75f}, {0.55f, 0.07f, 0.06f}, 5.5f, 2.6f, 1.2f, false, true, classic ? "F. W. WOOLYWORTH CO." : nullptr};
        break;
    case Front::ShirtShop: // enamel panels and stucco, about 1939 and 1952
        f = {2, Facade::Plaster, {0.86f, 0.87f, 0.83f}, {0.8f, 0.8f, 0.78f}, {0.75f, 0.76f, 0.75f}, {0.1f, 0.2f, 0.42f}, 3.0f, 1.5f, 1.6f, false, true, classic ? "NOTIONAL SHIRT SHOPS" : nullptr};
        break;
    case Front::Modern: // the 1970s' concrete along the south side
        f = {4, Facade::Concrete, glm::vec3(1.0f), glm::vec3(1.0f), {0.1f, 0.1f, 0.1f}, {0.15f, 0.15f, 0.16f}, 3.0f, 2.3f, 2.2f, false, false, nullptr};
        break;
    default: break;
    }
    f.stucco = lot.front == Front::Dixie || lot.front == Front::Weaver || lot.front == Front::ShirtShop;
    f.glazed = f.facade == Facade::Plaster && !f.stucco;
    return f;
}

namespace {
struct FrontName {
    const char *id, *title;
};
const std::array<FrontName, size_t(Front::Modern) + 1> kFrontNames{{
    {"", ""}, {"heers", "Heer's"}, {"annex", "the Heer's annex"}, {"baker", "the Baker Block"}, {"landers", "the Landers Building"},
    {"nathan", "the Nathan building"}, {"state", "the State Savings building"}, {"queen", "the old Queen City Bank"},
    {"electric", "the Electric Theater"}, {"reps", "the Reps building"}, {"holland", "the Holland Building"},
    {"dixie", "the Dixie building"}, {"weaver", "the Weaver building"}, {"bootshop", "the Tread-Over Boot Shop"},
    {"levi", "the Levi-Wolfe building"}, {"newburied", "the Newburied store"}, {"woolyworth", "Woolyworth's"},
    {"shirt", "the shirt shop"}, {"modern", "the south side offices"},
}};
} // namespace

const char* frontTitle(Front f) { return size_t(f) < kFrontNames.size() ? kFrontNames[size_t(f)].title : ""; }
const char* frontId(Front f) { return size_t(f) < kFrontNames.size() ? kFrontNames[size_t(f)].id : ""; }

BootSignSpot bootSignSpot(const Lot& lot, float baseY)
{
    const Face f = faceOf({lot.x0, lot.z0, lot.x1, lot.z1}, lot.facing, baseY);
    return {f.at(f.len * 0.5f, (kBlade0 + kBlade1) * 0.5f, (kBladeIn + kBladeOut) * 0.5f), f.at(f.len * 0.5f, kBlade0 + 0.33f, 0.05f), f.at(0.25f, 1.45f, 0.12f), f.n, f.t};
}

void bootNeon(MeshBuilder& mb, const Lot& lot, float baseY, bool lit)
{
    // The boot's outline, in a box one wide and one high, its toe out over the street.
    static const std::vector<glm::vec2> kBoot{
        {0.17f, 0.93f}, {0.36f, 0.90f}, {0.55f, 0.93f}, {0.545f, 0.72f}, {0.55f, 0.53f}, {0.60f, 0.43f}, {0.70f, 0.36f}, {0.83f, 0.31f},
        {0.92f, 0.25f}, {0.945f, 0.18f}, {0.93f, 0.13f}, {0.52f, 0.13f}, {0.46f, 0.14f}, {0.41f, 0.12f}, {0.39f, 0.05f}, {0.17f, 0.05f},
        {0.155f, 0.16f}, {0.18f, 0.30f}, {0.20f, 0.46f}, {0.18f, 0.70f}};
    const Face f = faceOf({lot.x0, lot.z0, lot.x1, lot.z1}, lot.facing, baseY);
    const float mid = f.len * 0.5f, v0 = kBlade0, v1 = kBlade1, d0 = kBladeIn, d1 = kBladeOut;
    const glm::vec3 dead{0.62f, 0.60f, 0.55f}; // glass with nothing lit in it
    for (float e : {-1.0f, 1.0f}) {
        const Face side{f.at(mid + kBladeHalf * e, 0.0f, 0.0f), f.n, f.t * e, d1};
        auto line = [&](const std::vector<glm::vec2>& pts, float r, glm::vec3 c, bool closed) {
            tubeLine(mb, side, pts, 0.035f, r, lit ? c : dead, closed, lit ? Material::Emissive : Material::Plain);
        };
        std::vector<glm::vec2> boot = kBoot, ring;
        for (glm::vec2& p : boot)
            p = {d0 + 0.10f + p.x * (d1 - d0 - 0.18f), v0 + 0.32f + p.y * 1.85f};
        line(boot, 0.022f, kNeonGold, true);
        for (int corner = 0; corner < 4; ++corner) // round corners
            for (int k = 0; k <= 4; ++k) {
                const float a = 1.5707963f * (float(corner) + float(k) / 4.0f), r = 0.14f;
                const glm::vec2 c{corner == 0 || corner == 3 ? d1 - 0.05f - r : d0 + 0.05f + r, corner < 2 ? v1 - 0.05f - r : v0 + 0.05f + r};
                ring.push_back(c + glm::vec2(std::cos(a), std::sin(a)) * r);
            }
        line(ring, 0.018f, kNeonGreen, true);
        for (int k = 0; k < 3; ++k) // laces
            line({{boot[2].x - 0.34f, v0 + 1.42f + 0.2f * float(k)}, {boot[2].x - 0.05f, v0 + 1.50f + 0.2f * float(k)}}, 0.014f, kNeonRed, false);
    }
}

bool onSquare(int bx, int bz)
{
    return (bx == kSquareLine || bx == kSquareLine - 1) && (bz == kSquareLine || bz == kSquareLine - 1);
}

void squareLots(BlockPlan& b, float roadHalf, int year, const Changes& changed)
{
    const bool east = b.bx == kSquareLine, south = b.bz == kSquareLine;
    // The middle of the crossing, and everything below in metres east and south of it.
    const glm::vec2 c{east ? b.x0 - roadHalf : b.x1 + roadHalf, south ? b.z0 - roadHalf : b.z1 + roadHalf};
    const float in = roadHalf + 4.2f, out = roadHalf + (b.x1 - b.x0) - 4.2f; // inside the pavements
    const int now = year == 0 ? 2024 : year;
    enum { N = 1, S = 2, W = 4, E = 8 };
    int count = 0;
    auto lot = [&](Front front, float x0, float z0, float x1, float z1, int open = 0, int facing = -1) {
        Lot l{c.x + x0, c.y + z0, c.x + x1, c.y + z1, hashOf(b.seed, 0x5A, count++)};
        l.front = front;
        l.open = uint8_t(open);
        l.year = int16_t(year);
        l.masonry = true;
        // The streets behind the square: two and three floors, a few of four since the First World War.
        Random r(hashOf(l.seed, 1));
        l.maxFloors = now >= 1914 && r.chance(0.3f) ? 4 : r.chance(0.6f) ? 3 : 2;
        for (int i = 0; i < 4 && facing < 0; ++i)
            if (open & (1 << i))
                facing = i;
        l.facing = std::max(facing, 0);
        if (front == Front::WalkOver)
            l.bootShop = changed.bootShop;
        if (front != Front::None && (changed.wrecked >> uint32_t(front) & 1u)) { // gone: paved, and let by the hour
            b.parking.push_back({l.x0, l.z0, l.x1, l.z1});
            l.front = Front::None;
            l.utility = true;
        }
        b.lots.push_back(l);
    };
    auto since = [&](int from, Front f) { return now >= from ? f : Front::None; };
    const float X = kSquareHalfX + 0.2f, Z = kSquareHalfZ + 0.2f;
    const Front modern = since(1970, Front::Modern);
    if (!east && !south) {
        lot(since(1914, Front::Heers), -76.8f, -kSquareHalfZ, -X, -in, E | S, 3);
        if (now < 1951)
            lot(Front::BakerBlock, -58.0f, -out, -X, -Z, E | N, 0);
        else
            lot(Front::HeersAnnex, -62.0f, -out, -X, -Z, E | N, 0);
        lot(since(1914, Front::Landers), -39.9f, -63.0f, -26.0f, -Z, S);
        lot(Front::None, -25.8f, -63.0f, -in, -Z, S | E);
        lot(Front::None, -39.9f, -out, -25.8f, -63.3f, N);
        lot(Front::None, -25.6f, -out, -in, -63.3f, N | E);
        lot(Front::None, -out, -out, -62.3f, -63.0f, N | W);
        lot(Front::None, -out, -34.0f, -77.1f, -in, S | W);
        b.parking.push_back({c.x - out, c.y - 62.5f, c.x - 62.5f, c.y - 35.5f});
    } else if (east && !south) {
        lot(since(1914, Front::Nathan), in, -60.0f, 18.5f, -Z, S | W, 1);
        lot(since(1914, Front::StateSavings), 18.7f, -60.0f, 23.2f, -Z, S);
        lot(since(1914, Front::QueenCity), 23.4f, -60.0f, 27.9f, -Z, S);
        lot(since(1914, Front::Electric), 28.1f, -70.0f, 43.3f, -Z, S);
        lot(since(1914, Front::Reps), X, -kSquareHalfZ, 62.0f, -in, W | S, 2);
        lot(Front::None, in, -out, 27.9f, -60.3f, N | W);
        lot(Front::None, 28.1f, -out, 43.3f, -70.3f, N);
        lot(Front::None, 43.6f, -out, 62.0f, -62.5f, N);
        lot(Front::None, 62.3f, -out, out, -63.0f, N | E);
        lot(Front::None, 62.3f, -62.7f, out, -37.5f, E);
        lot(Front::None, 62.3f, -37.2f, out, -in, E | S);
        b.parking.push_back({c.x + 43.8f, c.y - 62.0f, c.x + 61.8f, c.y - 35.5f});
    } else if (east) {
        lot(since(1914, Front::Holland), X, in, 60.0f, 21.4f, W | N, 2);
        lot(Front::Dixie, X, 21.6f, 58.0f, 26.0f, W);
        lot(Front::Weaver, X, 26.2f, 58.0f, 30.5f, W);
        lot(Front::WalkOver, X, 30.7f, 58.0f, kSquareHalfZ, W);
        lot(Front::LeviWolfe, 28.4f, Z, 42.0f, 60.0f, N);
        if (modern == Front::Modern) {
            lot(modern, in, Z, 28.2f, 60.0f, N | W);
        } else {
            lot(Front::None, in, Z, 19.6f, 60.0f, N | W);
            lot(Front::None, 19.8f, Z, 28.2f, 60.0f, N);
        }
        lot(Front::None, in, 60.3f, 28.0f, out, S | W);
        lot(Front::None, 28.3f, 60.3f, 44.0f, out, S);
        lot(Front::None, 44.3f, 60.3f, 62.0f, out, S);
        lot(Front::None, 62.3f, in, out, 36.0f, N | E);
        lot(Front::None, 62.3f, 36.3f, out, 62.0f, E);
        lot(Front::None, 62.3f, 62.3f, out, out, S | E);
        b.parking.push_back({c.x + 42.5f, c.y + 35.5f, c.x + 61.8f, c.y + 60.0f});
    } else {
        lot(since(1939, Front::ShirtShop), -60.0f, in, -X, 16.9f, E | N, 3);
        lot(since(1953, Front::Woolworth), -62.0f, 17.1f, -X, kSquareHalfZ, E);
        if (modern == Front::Modern) {
            lot(modern, -39.9f, Z, -in, 60.0f, N | E);
        } else {
            lot(since(1930, Front::Newberry), -39.9f, Z, -24.6f, 60.0f, N);
            lot(Front::None, -24.4f, Z, -in, 60.0f, N | E);
        }
        lot(Front::None, -28.0f, 60.3f, -in, out, S | E);
        lot(Front::None, -44.0f, 60.3f, -28.3f, out, S);
        lot(Front::None, -62.0f, 60.3f, -44.3f, out, S);
        lot(Front::None, -out, in, -62.3f, 36.0f, N | W);
        lot(Front::None, -out, 36.3f, -62.3f, 62.0f, W);
        lot(Front::None, -out, 62.3f, -62.3f, out, S | W);
        b.parking.push_back({c.x - 61.8f, c.y + 35.5f, c.x - 40.3f, c.y + 60.0f});
    }
    // The corner itself, inside the pavement along the streets and the one in front of the shops.
    const float px = kSquareHalfX - 4.0f, pz = kSquareHalfZ - 4.0f;
    const glm::vec4 corner{c.x + (east ? in : -px), c.y + (south ? in : -pz), c.x + (east ? px : -in), c.y + (south ? pz : -in)};
    if (now < 1970) {
        b.parking.push_back(corner);
    } else {
        b.plaza = corner;
        for (glm::vec2 t : {glm::vec2(0.14f, 0.16f), glm::vec2(0.5f, 0.12f), glm::vec2(0.86f, 0.18f), glm::vec2(0.13f, 0.84f), glm::vec2(0.87f, 0.84f)})
            b.yardTrees.push_back({glm::mix(corner.x, corner.z, t.x), glm::mix(corner.y, corner.w, t.y)});
    }
}

void drawFront(MeshBuilder& mb, const Lot& lot, float baseY, float roofY, bool far, bool solid)
{
    switch (lot.front) {
    case Front::Heers:
        heersTower(mb, lot, roofY, far || solid);
        if (lot.year >= 1965 && lot.year < 2001)
            heersScreen(mb, lot, baseY, roofY);
        break;
    case Front::Electric: electric(mb, lot, baseY, roofY, far || solid); break;
    default: break;
    }
    if (far || solid)
        return;
    const FrontLook look = frontLook(lot);
    const Face f = faceOf({lot.x0, lot.z0, lot.x1, lot.z1}, lot.facing, baseY);
    // Neon round the sign band, each shop its own colour.
    const bool bootShop = lot.front == Front::WalkOver && look.sign != nullptr;
    const bool lit = bootShop ? lot.bootShop == BootShop::Kept || (neonYears(lot.year) && lot.bootShop == BootShop::AsBuilt) : neonYears(lot.year);
    if (look.sign && lit && lot.front != Front::Electric) {
        const std::array<glm::vec3, 4> colours{kNeonRed, kNeonBlue, kNeonGreen, kNeonGold};
        tubeRing(mb, f, 0.5f, f.len - 0.5f, 2.98f, 3.57f, 0.10f, colours[size_t(lot.front) % colours.size()]);
    }
    if (bootShop && (lot.year == 0 || lot.year >= 1930))
        bootBlade(mb, f);
    if (lot.bootShop == BootShop::Boarded)
        boardedUp(mb, f, roofY - baseY, lot.seed);
    switch (lot.front) {
    case Front::Holland:
    case Front::Landers:
    case Front::HeersAnnex: break;
    case Front::Heers: { // a thin flat canopy along College Street
        const Face s = faceOf({lot.x0, lot.z0, lot.x1, lot.z1}, 1, baseY);
        mb.texture = surfaces().metal;
        s.box(mb, 1.0f, s.len - 1.0f, 2.85f, 2.97f, 0.0f, 1.9f, glm::vec3(0.72f));
        mb.texture = -1;
        break;
    }
    case Front::Nathan:
        if (lot.year != 0 && lot.year < 1960) // the frame for the sign on its roof
            for (float u = 0.8f; u < f.len; u += 1.4f)
                f.box(mb, u - 0.04f, u + 0.04f, roofY - baseY, roofY - baseY + 3.2f, -1.2f, -1.1f, glm::vec3(0.14f));
        [[fallthrough]];
    case Front::Dixie:
    case Front::WalkOver:
    case Front::LeviWolfe:
        if (((lot.year != 0 && lot.year < 1965) || lot.bootShop == BootShop::Kept) && lot.bootShop != BootShop::Boarded) {
            const bool green = lot.front == Front::WalkOver || lot.front == Front::Nathan;
            awning(mb, f, 0.5f, f.len - 0.5f, 2.95f, green ? glm::vec3(0.14f, 0.30f, 0.17f) : glm::vec3(0.55f, 0.14f, 0.12f), glm::vec3(0.88f, 0.85f, 0.76f));
        }
        break;
    default: break;
    }
}

void drawParkingBooth(MeshBuilder& mb, const Lot& lot, float k)
{
    const bool alongX = lot.x1 - lot.x0 >= lot.z1 - lot.z0;
    if (std::min(lot.x1 - lot.x0, lot.z1 - lot.z0) < 12.0f)
        return; // a gap between two shops: room for the cars and no more
    // In two of its stalls, at the end by the square (parkedCarsForBlock leaves them empty).
    const bool high = lot.facing == (alongX ? 3 : 1);
    const float in = high ? -3.6f : 3.6f, past = high ? -1.9f : 1.9f;
    const glm::vec2 c = alongX ? glm::vec2((high ? lot.x1 : lot.x0) + in, lot.z0 + 2.4f) : glm::vec2(lot.x0 + 2.4f, (high ? lot.z1 : lot.z0) + in);
    const Surfaces& s = surfaces();
    const float h = 0.95f;
    const glm::vec4 r{c.x - h, c.y - h, c.x + h, c.y + h};
    const glm::vec3 enamel{0.90f, 0.87f, 0.76f}, green{0.13f, 0.28f, 0.20f};
    mb.texture = s.concrete;
    mb.box({r.x - 0.25f, k, r.y - 0.25f}, {r.z + 0.25f, k + 0.14f, r.w + 0.25f}, glm::vec3(1.1f), Material::Concrete);
    mb.texture = s.metal;
    mb.box({r.x, k + 0.14f, r.y}, {r.z, k + 1.05f, r.w}, enamel, Material::Plain);
    mb.box({r.x - 0.3f, k + 2.35f, r.y - 0.3f}, {r.z + 0.3f, k + 2.5f, r.w + 0.3f}, green, Material::Plain, false);
    mb.texture = -1;
    for (int side = 0; side < 4; ++side) {
        const Face f = faceOf(r, side, k);
        f.box(mb, 0.0f, 0.09f, 1.05f, 2.35f, -0.09f, 0.0f, enamel);
        f.box(mb, f.len - 0.09f, f.len, 1.05f, 2.35f, -0.09f, 0.0f, enamel);
        f.box(mb, f.len * 0.5f - 0.025f, f.len * 0.5f + 0.025f, 1.05f, 2.35f, -0.06f, -0.01f, enamel);
        f.box(mb, 0.09f, f.len - 0.09f, 1.05f, 2.35f, -0.05f, -0.045f, glm::vec3(0.17f, 0.20f, 0.21f)); // glass, and dark inside
        f.box(mb, 0.0f, f.len, 0.98f, 1.06f, 0.0f, 0.12f, green);
    }
    // The sign, over the cars.
    const glm::vec2 p = c + (alongX ? glm::vec2(past * 0.75f, 0.0f) : glm::vec2(0.0f, past * 0.75f));
    mb.texture = s.metal;
    mb.cylinder({p.x, k, p.y}, 0.06f, 4.6f, glm::vec3(0.5f), Material::Plain, 12);
    const glm::vec3 half = alongX ? glm::vec3(0.05f, 0.24f, 1.75f) : glm::vec3(1.75f, 0.24f, 0.05f);
    const glm::vec3 at{p.x, k + 4.3f, p.y}, n = alongX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    mb.box(at - half, at + half, glm::vec3(0.85f, 0.66f, 0.12f), Material::Plain, false);
    mb.texture = -1;
    if (const SignRef* sign = signNamed("PARKING BY THE HOUR"))
        for (float e : {-1.0f, 1.0f})
            wallSign(mb, at + n * (0.055f * e), n * e, 0.42f, *sign);
}

void drawPlaza(MeshBuilder& mb, const BlockPlan& b, float k, bool far)
{
    const glm::vec4 p = b.plaza;
    if (p.z - p.x < 1.0f)
        return;
    const Surfaces& s = surfaces();
    const bool east = b.bx == kSquareLine, south = b.bz == kSquareLine;
    mb.texture = s.brickRed;
    mb.quadXZ(p.x, p.y, p.z, p.w, k + 0.03f, glm::vec3(0.95f, 0.88f, 0.84f), Material::Concrete);
    if (far) {
        mb.texture = -1;
        return;
    }
    // Grass terraces along the two sides toward the shops, in concrete steps.
    const float wx = p.z - p.x, wz = p.w - p.y;
    for (int i = 0; i < 3; ++i) {
        const float h = 0.42f * float(3 - i), d = 1.5f * float(i);
        const float z0 = p.y + wz * (south ? 0.2f : 0.05f);
        const float x0 = east ? p.z - 1.5f * float(i + 1) : p.x + d, x1 = east ? p.z - d : p.x + 1.5f * float(i + 1);
        mb.texture = s.concrete;
        mb.box({x0, k, z0}, {x1, k + h, z0 + wz * 0.7f}, glm::vec3(1.05f), Material::Concrete);
        mb.texture = s.grass;
        if (i < 2)
            mb.quadXZ(x0 + 0.25f, z0 + 0.25f, x1 - 0.25f, z0 + wz * 0.7f - 0.25f, k + h + 0.02f, glm::vec3(0.52f, 0.68f, 0.38f), Material::Foliage);
    }
    // The fountain: broken ledges like the limestone along the James, water lying on them.
    if (!east && !south) {
        const glm::vec2 c{p.z - wx * 0.36f, p.w - wz * 0.42f};
        Random r(hashOf(b.seed, 0xF0));
        for (int i = 0; i < 4; ++i) {
            const float hx = 4.6f - 1.05f * float(i), hz = 3.8f - 0.85f * float(i), h = 0.36f * float(i + 1);
            const glm::vec2 o{r.range(-0.4f, 0.4f), r.range(-0.4f, 0.4f)};
            mb.texture = s.limestone;
            mb.box({c.x + o.x - hx, k, c.y + o.y - hz}, {c.x + o.x + hx, k + h, c.y + o.y + hz}, glm::vec3(1.45f, 1.4f, 1.28f), Material::Plain);
            mb.texture = -1;
            mb.quadXZ(c.x + o.x - hx + 0.3f, c.y + o.y - hz + 0.3f, c.x + o.x + hx - 0.3f, c.y + o.y + hz - 0.3f, k + h + 0.02f, glm::vec3(0.16f, 0.24f, 0.26f), Material::Water);
        }
    }
    // Benches facing the middle.
    mb.texture = s.wood;
    for (int i = 0; i < 3; ++i) {
        const float x = p.x + wx * (0.3f + 0.2f * float(i)), z = south ? p.y + 1.2f : p.w - 1.2f;
        mb.box({x - 0.9f, k + 0.38f, z - 0.24f}, {x + 0.9f, k + 0.46f, z + 0.24f}, glm::vec3(0.62f, 0.48f, 0.34f), Material::Plain, false);
        for (float e : {-0.7f, 0.7f})
            mb.box({x + e - 0.08f, k, z - 0.2f}, {x + e + 0.08f, k + 0.38f, z + 0.2f}, glm::vec3(0.5f), Material::Plain);
    }
    mb.texture = -1;
}

} // namespace sandbox::springfield
