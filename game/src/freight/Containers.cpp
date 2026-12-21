#include "freight/Containers.h"

#include <redline/Neon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace sandbox::freight {

namespace {

using redline::Material;
using redline::MeshBuilder;

// The lines (parodies, not the real companies): name, owner code, the box colour, the letters'.
const ShippingLine kLines[] = {
    {"MERSK", "MRK", {0.36f, 0.62f, 0.76f}, {0.97f, 0.97f, 0.96f}, 0.25f},
    {"EVERGRIN", "EGR", {0.13f, 0.40f, 0.23f}, {0.96f, 0.96f, 0.94f}, 0.35f},
    {"UNO", "UNO", {0.78f, 0.11f, 0.45f}, {0.97f, 0.97f, 0.97f}, 0.30f},
    {"HAPLESS LINES", "HPL", {0.86f, 0.40f, 0.11f}, {0.97f, 0.96f, 0.94f}, 0.30f},
    {"CMA CGNO", "CMC", {0.10f, 0.20f, 0.46f}, {0.92f, 0.16f, 0.14f}, 0.25f},
    {"CASKO SHIPPING", "CSK", {0.88f, 0.89f, 0.88f}, {0.10f, 0.24f, 0.55f}, 0.15f},
    {"TRYTON", "TRY", {0.55f, 0.56f, 0.56f}, {0.98f, 0.55f, 0.10f}, 0.20f},
    {"TEXTAINED", "TXD", {0.70f, 0.62f, 0.50f}, {0.20f, 0.18f, 0.16f}, 0.40f},
};
constexpr int kLineCount = int(sizeof(kLines) / sizeof(kLines[0]));

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float unit(uint32_t& s) // 0..1
{
    s = hash(s + 0x9e3779b9u);
    return float(s & 0xffffff) / float(0x1000000);
}

// A rectangle p, p+u, p+u+v, p+v facing `out` (whichever way round u and v are given).
void rect(MeshBuilder& mb, const glm::vec3& p, const glm::vec3& u, const glm::vec3& v, const glm::vec3& out, const glm::vec3& c,
          Material m)
{
    if (glm::dot(glm::cross(u, v), out) >= 0.0f)
        mb.quad(p, p + u, p + u + v, p + v, c, m);
    else
        mb.quad(p, p + v, p + u + v, p + u, c, m);
}
void part(MeshBuilder& mb, const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& c, Material m = Material::Plain, float u = 0.0f)
{
    const size_t first = mb.vertexCount();
    mb.box(lo, hi, c, m, false);
    for (size_t i = first; i < mb.vertexCount(); ++i)
        mb.data().vertices[i].uv = {u, 0.0f};
}

// Corrugation of the side walls (ISO 1496 boxes, Corten 1.6 mm): a trapezoid every 278 mm, 36 mm deep:
// outer flat 72, slope 68, inner flat 70, slope 68 (along the wall).
constexpr float kPitch = 0.278f, kOuter = 0.072f, kSlope = 0.068f, kInner = 0.070f, kDepth = 0.036f;
// How far in from the outer face the wall is at `s` along a corrugated run (0 = outer flat).
float corrugation(float s)
{
    float t = std::fmod(s, kPitch);
    if (t < 0.0f)
        t += kPitch;
    if (t < kOuter)
        return 0.0f;
    t -= kOuter;
    if (t < kSlope)
        return kDepth * t / kSlope;
    t -= kSlope;
    if (t < kInner)
        return kDepth;
    t -= kInner;
    return kDepth * (1.0f - t / kSlope);
}

// A dent: pushed in by up to `depth` round a spot on a wall (along, up), `r` across.
struct Dent {
    float along, up, r, depth;
};
float dentAt(const std::vector<Dent>& dents, float along, float up)
{
    float d = 0.0f;
    for (const Dent& k : dents) {
        const float q = ((along - k.along) * (along - k.along) + (up - k.up) * (up - k.up)) / (k.r * k.r);
        if (q < 4.0f)
            d += k.depth * std::exp(-q * 1.6f);
    }
    return d;
}

// A corrugated wall. `origin` is the wall's outer face at the run's start and the bottom; `along`
// and `in` unit vectors (the run, and into the box); rows split it up the wall so dents can bend it.
void corrugatedWall(MeshBuilder& mb, const glm::vec3& origin, const glm::vec3& along, const glm::vec3& in, float run, float y0, float y1,
                    float phase, const glm::vec3& c, const std::vector<Dent>& dents, int rows)
{
    // The breaks in the profile along the run.
    std::vector<float> s{0.0f};
    for (float base = -phase; base < run; base += kPitch)
        for (float k : {kOuter, kOuter + kSlope, kOuter + kSlope + kInner, kPitch})
            if (base + k > 1e-4f && base + k < run - 1e-4f)
                s.push_back(base + k);
    s.push_back(run);
    std::sort(s.begin(), s.end());
    const glm::vec3 up{0, 1, 0};
    const glm::vec3 out = -in;
    auto at = [&](float a, float y) {
        const float depth = corrugation(a + phase) + dentAt(dents, a, y);
        return origin + along * a + in * depth + up * y;
    };
    // Rows of shared vertices: (s.size()) x (rows + 1).
    const uint32_t first = uint32_t(mb.vertexCount());
    const size_t cols = s.size();
    for (int r = 0; r <= rows; ++r) {
        const float y = y0 + (y1 - y0) * float(r) / float(rows);
        for (size_t i = 0; i < cols; ++i) {
            // The normal from the neighbours along the run (flat facets: per-facet shading looks right
            // enough with the neighbours' average at the breaks).
            const float a = s[i];
            const float a0 = s[i > 0 ? i - 1 : i], a1 = s[i + 1 < cols ? i + 1 : i];
            glm::vec3 t = at(a1, y) - at(a0, y);
            if (glm::dot(t, t) < 1e-10f)
                t = along;
            glm::vec3 n = glm::normalize(glm::cross(up, t));
            if (glm::dot(n, out) < 0.0f)
                n = -n;
            redline::Vertex v;
            v.position = at(a, y);
            v.normal = n;
            v.color = c;
            v.material = float(Material::Plain);
            v.uv = {0.0f, 0.0f};
            mb.vertex(v);
        }
    }
    for (int r = 0; r < rows; ++r)
        for (size_t i = 0; i + 1 < cols; ++i) {
            const uint32_t a = first + uint32_t(r * cols + i), b = a + 1, cc = a + uint32_t(cols), d = cc + 1;
            // Facing `out`: check the winding with the first triangle's normal.
            const glm::vec3 pa = mb.data().vertices[a].position, pb = mb.data().vertices[b].position, pc = mb.data().vertices[cc].position;
            if (glm::dot(glm::cross(pb - pa, pc - pa), out) >= 0.0f) {
                mb.addTriangle(a, b, cc);
                mb.addTriangle(b, d, cc);
            } else {
                mb.addTriangle(a, cc, b);
                mb.addTriangle(b, cc, d);
            }
        }
}

// Painted letters: Hershey single-stroke capitals widened into flat strokes, laid on a surface.
// `place(s, t)` maps a point in the lettering's own plane (s along the line, t up, metres) to the
// surface; `out` is the surface's outward direction there.
template <class Place>
void paintText(MeshBuilder& mb, const std::string& text, float height, float weight, const glm::vec3& c, Place place,
               const glm::vec3& out, float* widthOut = nullptr, float centreOn = -1.0f, float maxWidth = 1e9f)
{
    float width = 0.0f;
    auto lines = redline::neon::strokeText(text, redline::neon::Lettering::Block, height, &width);
    if (width > maxWidth) { // too long for the space: smaller letters
        height *= maxWidth / width;
        lines = redline::neon::strokeText(text, redline::neon::Lettering::Block, height, &width);
    }
    if (widthOut)
        *widthOut = width;
    const float shift = centreOn >= 0.0f ? centreOn - 0.5f * width : 0.0f;
    const float w = height * weight * 0.5f;
    for (const auto& line : lines) {
        for (size_t i = 0; i + 1 < line.size(); ++i) {
            const glm::vec2 a{line[i].x + shift, line[i].y}, b{line[i + 1].x + shift, line[i + 1].y};
            const glm::vec2 d = b - a;
            const float len = glm::length(d);
            if (len < 1e-5f)
                continue;
            const glm::vec2 dir = d / len, side{-dir.y, dir.x};
            // Short pieces, so the letters follow the corrugation (and overhang each end a little to
            // close the joins).
            const int n = std::max(1, int(std::ceil(len / 0.012f)));
            for (int k = 0; k < n; ++k) {
                const glm::vec2 p0 = a + d * (float(k) / float(n)) - (k == 0 ? dir * w : glm::vec2(0.0f));
                const glm::vec2 p1 = a + d * (float(k + 1) / float(n)) + (k == n - 1 ? dir * w : glm::vec2(0.0f));
                const glm::vec3 q0 = place(p0.x + side.x * w, p0.y + side.y * w), q1 = place(p1.x + side.x * w, p1.y + side.y * w),
                                q2 = place(p1.x - side.x * w, p1.y - side.y * w), q3 = place(p0.x - side.x * w, p0.y - side.y * w);
                if (glm::dot(glm::cross(q1 - q0, q3 - q0), out) >= 0.0f)
                    mb.quad(q0, q1, q2, q3, c, Material::Plain);
                else
                    mb.quad(q0, q3, q2, q1, c, Material::Plain);
            }
        }
    }
}

int letterValue(char ch)
{
    // ISO 6346: A = 10 and on, skipping 11, 22 and 33 (multiples of eleven).
    int v = 10;
    for (char c = 'A'; c < ch; ++c) {
        ++v;
        if (v % 11 == 0)
            ++v;
    }
    return v;
}

} // namespace

BoxDims boxDims(BoxSize s)
{
    switch (s) {
    case BoxSize::Twenty: return {6.058f, 2.438f, 2.591f};
    case BoxSize::Forty: return {12.192f, 2.438f, 2.591f};
    case BoxSize::FortyHighCube: return {12.192f, 2.438f, 2.896f};
    }
    return {12.192f, 2.438f, 2.591f};
}
const char* isoTypeCode(BoxSize s) { return s == BoxSize::Twenty ? "22G1" : s == BoxSize::Forty ? "42G1" : "45G1"; }
float tareKg(BoxSize s) { return s == BoxSize::Twenty ? 2230.0f : s == BoxSize::Forty ? 3750.0f : 3900.0f; }
float maxGrossKg(BoxSize s) { return s == BoxSize::Twenty ? 30480.0f : 32500.0f; }

int shippingLineCount() { return kLineCount; }
const ShippingLine& shippingLine(int i) { return kLines[((i % kLineCount) + kLineCount) % kLineCount]; }

int checkDigit(const std::string& ownerSerial)
{
    int sum = 0;
    for (size_t i = 0; i < ownerSerial.size() && i < 10; ++i) {
        const char ch = ownerSerial[i];
        const int v = (ch >= 'A' && ch <= 'Z') ? letterValue(ch) : ch - '0';
        sum += v << i;
    }
    return (sum % 11) % 10;
}

std::string boxNumber(int line, uint32_t serial)
{
    char digits[8];
    std::snprintf(digits, sizeof(digits), "%06u", serial % 1000000u);
    const std::string code = std::string(shippingLine(line).owner) + "U" + digits;
    return std::string(shippingLine(line).owner) + "U " + digits + " " + std::to_string(checkDigit(code));
}

redline::MeshData buildContainer(BoxSize size, int line, uint32_t seed, bool far)
{
    MeshBuilder mb;
    const ShippingLine& ln = shippingLine(line);
    const BoxDims dim = boxDims(size);
    const float L = dim.length, W = dim.width, H = dim.height;
    const float hl = 0.5f * L, hw = 0.5f * W;
    uint32_t rng = hash(seed * 2654435761u + uint32_t(line) * 97u + uint32_t(size));
    // The paint: the line's, sun-bleached toward a chalky grey by its age.
    const float age = unit(rng);
    const glm::vec3 chalk{0.78f, 0.77f, 0.75f};
    const glm::vec3 paint = glm::mix(ln.paint, chalk, ln.fade * (0.15f + 0.5f * age)) * (0.92f + 0.08f * unit(rng));
    const glm::vec3 frame = paint * 0.82f;            // rails and posts: the same paint, grubbier
    const glm::vec3 dark{0.05f, 0.05f, 0.055f}, rust{0.33f, 0.17f, 0.08f}, rustDark{0.20f, 0.10f, 0.05f};
    const glm::vec3 steel{0.36f, 0.36f, 0.37f}, rubber{0.02f, 0.02f, 0.02f};
    const float rail = 0.16f;  // bottom side rail height
    const float topRail = 0.10f;
    const float post = 0.12f;  // corner posts' depth along the box
    const bool highCube = size == BoxSize::FortyHighCube;
    const std::string number = boxNumber(line, hash(seed + 11u) % 1000000u);

    if (far) {
        // A box of the colour, rails picked out, the name on the sides.
        part(mb, {-hw, rail, -hl + 0.02f}, {hw, H - topRail, hl - 0.02f}, paint);
        part(mb, {-hw - 0.01f, 0.0f, -hl}, {hw + 0.01f, rail, hl}, frame);
        part(mb, {-hw - 0.01f, H - topRail, -hl}, {hw + 0.01f, H, hl}, frame);
        for (float sx : {-1.0f, 1.0f}) {
            const float x = sx * (hw + 0.012f);
            const float th = size == BoxSize::Twenty ? 0.55f : 0.85f;
            paintText(mb, ln.name, th, 0.16f, ln.lettering,
                      [&](float s, float t) { return glm::vec3(x, H * 0.5f - th * 0.45f + t, -sx * (s)); },
                      {sx, 0.0f, 0.0f}, nullptr, 0.0f);
        }
        return std::move(mb.data());
    }

    // ---- The side walls: corrugated, between the corner posts, from the bottom rail to the top rail ----
    std::vector<Dent> dentsL, dentsR, dentsF;
    for (auto* dv : {&dentsL, &dentsR}) {
        const int n = int(unit(rng) * 3.0f);
        for (int i = 0; i < n; ++i)
            dv->push_back({0.3f + unit(rng) * (L - 0.6f), rail + 0.2f + unit(rng) * (H - 0.6f), 0.15f + 0.35f * unit(rng),
                           0.006f + 0.02f * unit(rng)});
    }
    const float run = L - 2.0f * post;
    for (float sx : {-1.0f, 1.0f}) {
        // Run from the front post toward the doors on the left (+X: the run goes -Z), from the door
        // post toward the front on the right, so "in" is always into the box.
        const glm::vec3 origin{sx * hw, 0.0f, sx > 0 ? hl - post : -hl + post};
        const glm::vec3 along{0.0f, 0.0f, sx > 0 ? -1.0f : 1.0f};
        corrugatedWall(mb, origin, along, {-sx, 0.0f, 0.0f}, run, rail, H - topRail, 0.0f, paint, sx > 0 ? dentsL : dentsR, 4);
    }
    // The front wall (+Z): corrugated across, between the front posts.
    {
        const int n = int(unit(rng) * 2.0f);
        for (int i = 0; i < n; ++i)
            dentsF.push_back({0.3f + unit(rng) * (W - 0.6f), rail + 0.3f + unit(rng) * (H - 0.8f), 0.2f, 0.01f + 0.015f * unit(rng)});
        corrugatedWall(mb, {hw - 0.11f, 0.0f, hl}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, W - 0.22f, rail, H - topRail, 0.02f, paint,
                       dentsF, 3);
    }
    // The roof: 2 mm sheet with shallow transverse ribs, a little below the top rails; it sags and
    // pools water, so it's a shade darker and grubbier than the sides.
    {
        const glm::vec3 roofPaint = glm::mix(paint, glm::vec3(0.30f, 0.27f, 0.24f), 0.25f);
        part(mb, {-hw + 0.03f, H - 0.03f, -hl + 0.05f}, {hw - 0.03f, H - 0.012f, hl - 0.05f}, roofPaint);
        for (float z = -hl + 0.3f; z < hl - 0.2f; z += 0.45f)
            part(mb, {-hw + 0.05f, H - 0.012f, z - 0.05f}, {hw - 0.05f, H - 0.004f, z + 0.05f}, roofPaint * 0.95f);
        // Rust in the low spots of the roof.
        for (int i = 0; i < 4; ++i) {
            const float z = -hl + 0.6f + unit(rng) * (L - 1.2f), x = -hw + 0.4f + unit(rng) * (W - 0.8f);
            const float r = 0.15f + 0.3f * unit(rng);
            part(mb, {x - r, H - 0.0035f, z - r * 0.6f}, {x + r, H - 0.003f, z + r * 0.6f}, glm::mix(roofPaint, rust, 0.6f));
        }
    }
    // Top and bottom side rails (the bottom ones a C channel, the top a square tube), in the frame colour.
    for (float sx : {-1.0f, 1.0f}) {
        const float xo = sx * (hw + 0.004f), xi = sx * (hw - 0.05f);
        part(mb, {std::min(xo, xi), 0.0f, -hl + post}, {std::max(xo, xi), rail, hl - post}, frame);
        part(mb, {std::min(xo, xi), H - topRail, -hl + post}, {std::max(xo, xi), H, hl - post}, frame);
        // The channel's lip: a dark line where the wall meets the rail (grime lives there).
        part(mb, {std::min(xo, sx * (hw + 0.006f)), rail - 0.012f, -hl + post}, {std::max(xo, sx * (hw + 0.006f)), rail, hl - post},
             frame * 0.6f);
    }
    // Front and rear bottom cross rails and the front top rail.
    part(mb, {-hw + 0.05f, 0.0f, hl - 0.12f}, {hw - 0.05f, rail, hl}, frame);
    part(mb, {-hw + 0.05f, H - topRail, hl - 0.12f}, {hw - 0.05f, H, hl}, frame);
    // Underneath: cross members, the floor, a 40 ft's gooseneck tunnel at the front, a 20 ft's
    // forklift pockets.
    part(mb, {-hw + 0.05f, 0.10f, -hl + 0.1f}, {hw - 0.05f, 0.16f, hl - 0.1f}, {0.22f, 0.16f, 0.10f}); // the hardwood floor's underside
    for (float z = -hl + 0.3f; z < hl - 0.2f; z += 0.32f)
        part(mb, {-hw + 0.05f, 0.0f, z - 0.025f}, {hw - 0.05f, 0.11f, z + 0.025f}, dark);
    if (size == BoxSize::Twenty) {
        for (float z : {-1.025f, 1.025f})
            for (float sx : {-1.0f, 1.0f}) {
                // A pocket's mouth in the bottom rail: a dark hole with a frame.
                const float xo = sx * (hw + 0.006f);
                part(mb, {std::min(xo, sx * hw), 0.01f, z - 0.18f}, {std::max(xo, sx * hw), 0.11f, z + 0.18f}, dark);
                part(mb, {-hw + 0.05f, 0.0f, z - 0.2f}, {hw - 0.05f, 0.012f, z + 0.2f}, frame);
            }
    } else {
        part(mb, {-0.55f, 0.0f, hl - 3.15f}, {0.55f, 0.12f, hl - 0.12f}, dark); // tunnel (its roof)
    }
    // ---- Corner posts and the ISO 1161 corner castings, oval holes in their faces ----
    const glm::vec3 castC = frame * 0.9f;
    for (float sx : {-1.0f, 1.0f})
        for (float sz : {-1.0f, 1.0f}) {
            const float x0 = sx * hw, x1 = sx * (hw - 0.15f);
            const float z0 = sz * hl, z1 = sz * (hl - post);
            part(mb, {std::min(x0, x1), 0.118f, std::min(z0, z1)}, {std::max(x0, x1), H - 0.118f, std::max(z0, z1)}, frame);
            for (float yc : {0.0f, H - 0.118f}) {
                const float cx0 = sx * (hw + 0.002f), cx1 = sx * (hw - 0.162f);
                const float cz0 = sz * (hl + 0.002f), cz1 = sz * (hl - 0.178f);
                part(mb, {std::min(cx0, cx1), yc, std::min(cz0, cz1)}, {std::max(cx0, cx1), yc + 0.118f, std::max(cz0, cz1)}, castC);
                // The holes: on the side, on the end, and on the top or bottom (where the twistlocks go).
                const float hy = yc + 0.059f;
                part(mb, {std::min(cx0, sx * (hw + 0.004f)), hy - 0.03f, sz * (hl - 0.089f) - 0.04f},
                     {std::max(cx0, sx * (hw + 0.004f)), hy + 0.03f, sz * (hl - 0.089f) + 0.04f}, dark);
                part(mb, {sx * (hw - 0.081f) - 0.03f, hy - 0.025f, std::min(cz0, sz * (hl + 0.004f))},
                     {sx * (hw - 0.081f) + 0.03f, hy + 0.025f, std::max(cz0, sz * (hl + 0.004f))}, dark);
                const float yy = yc > 0.0f ? H + 0.001f : -0.002f;
                part(mb, {sx * (hw - 0.081f) - 0.031f, std::min(yy, yy + 0.002f), sz * (hl - 0.089f) - 0.062f},
                     {sx * (hw - 0.081f) + 0.031f, std::max(yy, yy + 0.002f) + 0.001f, sz * (hl - 0.089f) + 0.062f}, dark);
            }
        }

    // ---- The door end (-Z) ----
    const float zd = -hl;                 // the frame's face
    const float doorY0 = 0.24f, doorY1 = H - 0.25f; // the opening
    const float doorX = hw - 0.13f;       // each leaf from the middle out to here
    const float zLeaf = zd + 0.018f;      // the leaves sit a little back in the frame
    part(mb, {-hw + 0.05f, H - 0.25f, zd}, {hw - 0.05f, H - 0.118f, zd + 0.15f}, frame);  // header
    part(mb, {-hw + 0.05f, 0.118f, zd}, {hw - 0.05f, doorY0, zd + 0.15f}, frame);         // sill
    for (float sx : {-1.0f, 1.0f}) {
        // A leaf: a steel frame round a panel with four horizontal ribs pressed into it.
        const float xa = sx > 0 ? 0.004f : -doorX, xb = sx > 0 ? doorX : -0.004f;
        part(mb, {xa, doorY0, zLeaf}, {xb, doorY1, zLeaf + 0.04f}, paint);
        part(mb, {xa, doorY0, zLeaf - 0.012f}, {xb, doorY0 + 0.07f, zLeaf}, frame);
        part(mb, {xa, doorY1 - 0.07f, zLeaf - 0.012f}, {xb, doorY1, zLeaf}, frame);
        part(mb, {sx > 0 ? xb - 0.06f : xa, doorY0, zLeaf - 0.012f}, {sx > 0 ? xb : xa + 0.06f, doorY1, zLeaf}, frame);
        part(mb, {sx > 0 ? xa : xb - 0.05f, doorY0, zLeaf - 0.012f}, {sx > 0 ? xa + 0.05f : xb, doorY1, zLeaf}, frame);
        const float span = doorY1 - doorY0 - 0.2f;
        for (int r = 0; r < 4; ++r) {
            const float yc = doorY0 + 0.1f + span * (float(r) + 0.5f) / 4.0f;
            part(mb, {xa + 0.07f, yc - 0.16f, zLeaf - 0.022f}, {xb - 0.07f, yc + 0.16f, zLeaf - 0.002f}, paint * 0.97f);
            part(mb, {xa + 0.07f, yc - 0.17f, zLeaf - 0.004f}, {xb - 0.07f, yc - 0.16f, zLeaf}, paint * 0.7f);
        }
        // Gaskets: black rubber showing round the leaf, and up the middle where the leaves meet.
        part(mb, {xa, doorY1, zLeaf + 0.005f}, {xb, doorY1 + 0.012f, zLeaf + 0.03f}, rubber);
        part(mb, {sx > 0 ? xb : xa - 0.012f, doorY0, zLeaf + 0.005f}, {sx > 0 ? xb + 0.012f : xa, doorY1, zLeaf + 0.03f}, rubber);
        // Hinges: four blades on the post, pins and the leaf's straps.
        for (int i = 0; i < 4; ++i) {
            const float y = doorY0 + 0.25f + (doorY1 - doorY0 - 0.55f) * float(i) / 3.0f;
            const float xh = sx * (doorX + 0.03f);
            part(mb, {xh - 0.05f, y, zd - 0.035f}, {xh + 0.05f, y + 0.09f, zd + 0.005f}, frame * 0.85f);
            mb.cylinder({xh, y - 0.01f, zd - 0.02f}, 0.014f, 0.11f, steel, Material::Metal, 8);
            part(mb, {sx > 0 ? xh - 0.32f : xh, y + 0.02f, zLeaf - 0.03f}, {sx > 0 ? xh : xh + 0.32f, y + 0.07f, zLeaf - 0.012f}, frame * 0.85f);
        }
        // Two lock rods a leaf: guides, the cams at the ends turning into keepers on the header and
        // the sill, and the handle half way up in its retainer.
        for (float rx : {0.30f, 0.82f}) {
            const float x = sx * rx;
            const float zr = zLeaf - 0.055f;
            {
                const size_t first = mb.vertexCount();
                mb.cylinder({x, doorY0 - 0.06f, zr}, 0.0135f, doorY1 - doorY0 + 0.12f, steel, Material::Metal, 8);
                for (size_t i = first; i < mb.vertexCount(); ++i)
                    mb.data().vertices[i].uv = {0.6f, 0.0f};
            }
            for (float y : {doorY0 + 0.35f, 0.5f * (doorY0 + doorY1) + 0.25f, doorY1 - 0.35f})
                part(mb, {x - 0.035f, y, zr - 0.02f}, {x + 0.035f, y + 0.05f, zLeaf - 0.002f}, frame * 0.8f);
            for (float y : {doorY0 - 0.09f, doorY1 + 0.01f}) {
                part(mb, {x - 0.03f, y, zr - 0.025f}, {x + 0.03f, y + 0.08f, zr + 0.025f}, steel, Material::Metal, 0.5f); // cam
                part(mb, {x - 0.05f, y - 0.01f, zd - 0.045f}, {x + 0.05f, y + 0.09f, zd - 0.005f}, frame * 0.8f);       // keeper
            }
            // The handle: from the rod toward the leaf's outer edge, lying flat in its retainer.
            const float hy = 1.05f;
            const float hx0 = x, hx1 = x + sx * 0.36f;
            part(mb, {std::min(hx0, hx1), hy - 0.02f, zr - 0.03f}, {std::max(hx0, hx1), hy + 0.02f, zr - 0.005f}, steel, Material::Metal, 0.5f);
            part(mb, {hx1 - 0.04f, hy - 0.05f, zr - 0.04f}, {hx1 + 0.04f, hy + 0.05f, zLeaf - 0.002f}, frame * 0.8f);
        }
    }
    // The customs seal: a bolt seal through the right-hand leaf's inner handle (plastic coated, yellow).
    {
        const float x = -0.30f - 0.18f, y = 1.05f, z = zLeaf - 0.1f;
        part(mb, {x - 0.006f, y - 0.07f, z - 0.006f}, {x + 0.006f, y + 0.03f, z + 0.006f}, steel, Material::Metal, 0.3f);
        part(mb, {x - 0.02f, y - 0.11f, z - 0.015f}, {x + 0.02f, y - 0.07f, z + 0.015f}, {0.95f, 0.80f, 0.08f});
    }
    // The CSC safety approval plate on the left leaf: a small aluminium plate, riveted.
    part(mb, {0.55f, 1.35f, zLeaf - 0.006f}, {0.80f, 1.52f, zLeaf}, {0.70f, 0.71f, 0.72f}, Material::Metal, 0.4f);

    // ---- Markings ----
    const glm::vec3 letters = ln.lettering;
    // The line's name across each side, big.
    for (float sx : {-1.0f, 1.0f}) {
        const float th = size == BoxSize::Twenty ? 0.62f : 0.95f;
        const float y0 = H * 0.5f - th * 0.42f;
        // Reading left to right as you face the side: the +X side reads toward -Z, the -X side toward +Z.
        const float centre = 0.0f;
        const auto& dents = sx > 0 ? dentsL : dentsR;
        paintText(
            mb, ln.name, th, 0.15f, letters,
            [&](float s, float t) {
                const float z = -sx * s;
                // The wall's depth there: along the run from its start (the posts) and the dents.
                const float a = sx > 0 ? (hl - post - z) : (z + hl - post);
                const float depth = corrugation(a) + dentAt(dents, a, y0 + t);
                return glm::vec3(sx * (hw + 0.003f - depth), y0 + t, z);
            },
            {sx, 0.0f, 0.0f}, nullptr, centre, run * 0.78f);
        // The number and type code up in the corner by the doors.
        const float nh = 0.11f;
        const float zStart = -hl + post + 0.25f; // the code reads toward the doors' corner
        paintText(
            mb, number, nh, 0.17f, letters,
            [&](float s, float t) {
                const float z = sx > 0 ? (-hl + post + 2.2f) - s : zStart + s;
                const float a = sx > 0 ? (hl - post - z) : (z + hl - post);
                return glm::vec3(sx * (hw + 0.003f - corrugation(a)), H - 0.36f + t, z);
            },
            {sx, 0.0f, 0.0f});
        paintText(
            mb, isoTypeCode(size), nh, 0.17f, letters,
            [&](float s, float t) {
                const float z = sx > 0 ? (-hl + post + 2.2f) - s : zStart + s;
                const float a = sx > 0 ? (hl - post - z) : (z + hl - post);
                return glm::vec3(sx * (hw + 0.003f - corrugation(a)), H - 0.56f + t, z);
            },
            {sx, 0.0f, 0.0f});
    }
    // On the doors: the line's name over the top, the number and type code on the right leaf, the
    // weights on the left (read from behind, right is -X).
    const float zText = zLeaf - 0.024f;
    paintText(mb, ln.name, 0.20f, 0.15f, letters, [&](float s, float t) { return glm::vec3(-s, doorY1 - 0.42f + t, zText); },
              {0, 0, -1}, nullptr, 0.0f, W - 0.5f);
    paintText(mb, number, 0.10f, 0.17f, letters, [&](float s, float t) { return glm::vec3(-0.12f - s, doorY1 - 0.75f + t, zText); },
              {0, 0, -1}, nullptr, -1.0f, doorX - 0.2f);
    paintText(mb, isoTypeCode(size), 0.10f, 0.17f, letters,
              [&](float s, float t) { return glm::vec3(-0.12f - s, doorY1 - 0.95f + t, zText); }, {0, 0, -1});
    {
        char buf[3][40];
        const float tare = tareKg(size), gross = maxGrossKg(size);
        std::snprintf(buf[0], sizeof(buf[0]), "MAX GROSS %d KG", int(gross));
        std::snprintf(buf[1], sizeof(buf[1]), "TARE %d KG", int(tare));
        std::snprintf(buf[2], sizeof(buf[2]), "NET %d KG", int(gross - tare));
        for (int i = 0; i < 3; ++i)
            paintText(mb, buf[i], 0.05f, 0.18f, letters,
                      [&](float s, float t) { return glm::vec3(doorX - 0.12f - s, 1.95f - 0.09f * float(i) + t, zText); }, {0, 0, -1});
    }
    // A high cube's warning stripes: yellow and black, along the top of the door frame and the sides'
    // top corners (low bridges, low doors).
    if (highCube) {
        const glm::vec3 yellow{0.96f, 0.78f, 0.06f};
        for (int i = 0; i < 16; ++i) {
            const float x0 = -hw + 0.1f + float(i) * 0.14f;
            part(mb, {x0, H - 0.24f, zd - 0.004f}, {x0 + 0.14f, H - 0.16f, zd}, (i & 1) ? dark : yellow);
        }
        for (float sx : {-1.0f, 1.0f})
            for (float zc : {-hl + post, hl - post - 1.2f})
                for (int i = 0; i < 8; ++i) {
                    const float z0 = zc + float(i) * 0.15f;
                    const float xo = sx * (hw + 0.006f);
                    part(mb, {std::min(xo, sx * hw), H - 0.094f, z0}, {std::max(xo, sx * hw), H - 0.01f, z0 + 0.15f}, (i & 1) ? dark : yellow);
                }
    }

    // ---- Weathering: rust weeping from the top rail and the seams, scrapes along the bottom ----
    for (float sx : {-1.0f, 1.0f}) {
        const int streaks = 6 + int(unit(rng) * 10.0f * (0.4f + age));
        for (int i = 0; i < streaks; ++i) {
            // On an outer flat, so it sits on the wall.
            const float a = std::floor(unit(rng) * (run / kPitch)) * kPitch + 0.01f;
            const float z = sx > 0 ? hl - post - a - 0.05f : -hl + post + a + 0.01f;
            const float len = 0.15f + unit(rng) * (0.4f + 1.2f * age), wdt = 0.012f + 0.03f * unit(rng);
            const float top = unit(rng) < 0.7f ? H - topRail : rail + 0.3f + unit(rng) * (H - 1.0f);
            const float x = sx * (hw + 0.0015f);
            const glm::vec3 c = glm::mix(rust, rustDark, unit(rng));
            rect(mb, {x, top - len, z}, {0.0f, len, 0.0f}, {0.0f, 0.0f, wdt}, {sx, 0, 0}, glm::mix(paint, c, 0.55f + 0.4f * unit(rng)),
                 Material::Plain);
        }
        // Scrapes and rust along the bottom rail (twistlocks and chassis bump it).
        for (int i = 0; i < 5; ++i) {
            const float z = -hl + 0.5f + unit(rng) * (L - 1.0f), len = 0.3f + unit(rng) * 1.2f;
            const float x = sx * (hw + 0.0055f);
            rect(mb, {x, 0.02f + unit(rng) * 0.06f, z}, {0.0f, 0.04f, 0.0f}, {0.0f, 0.0f, std::min(len, hl - z - 0.2f)}, {sx, 0, 0},
                 glm::mix(rust, steel, 0.3f), Material::Plain);
        }
    }
    // Rust down from the door's cams and hinges.
    for (int i = 0; i < 6; ++i) {
        const float x = -hw + 0.2f + unit(rng) * (W - 0.4f), len = 0.1f + unit(rng) * 0.5f;
        rect(mb, {x, doorY1 - 0.1f - len, zLeaf - 0.0025f}, {0.0f, len, 0.0f}, {0.015f, 0.0f, 0.0f}, {0, 0, -1},
             glm::mix(paint, rust, 0.7f), Material::Plain);
    }
    return std::move(mb.data());
}

} // namespace sandbox::freight
