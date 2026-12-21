#include "props/Billboards.h"

#include "Random.h"
#include "Surfaces.h"

#include <redline/Neon.h>

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>
#include <string>

namespace sandbox::props {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr int kSheet = 2048, kCols = 2, kRows = 6;
constexpr int kTileW = kSheet / kCols, kTileH = kSheet / kRows; // 1024 x 341

// A box between two corners in the billboard's own frame: u along, v up, w out (toward the street).
struct Frame {
    glm::vec3 o, t, n;
    glm::vec3 at(float u, float v, float w) const { return o + t * u + glm::vec3(0, v, 0) + n * w; }
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float w0, float w1, glm::vec3 c, Material m = Material::Plain) const
    {
        const glm::vec3 a = at(u0, v0, w0), b = at(u1, v1, w1);
        mb.box(glm::min(a, b), glm::max(a, b), c, m, false);
    }
};

} // namespace

void billboard(MeshBuilder& mb, const RoofBillboard& b, bool far, bool forCollision)
{
    const Frame f{b.base, {b.along.x, 0, b.along.y}, {b.out.x, 0, b.out.y}};
    const float hw = b.width * 0.5f, y0 = b.lift, y1 = b.lift + b.height;
    const glm::vec3 steel{0.2f, 0.21f, 0.22f}, paint{0.32f, 0.33f, 0.34f};
    const int texture = mb.texture;
    mb.texture = -1;
    if (forCollision) {
        f.box(mb, -hw, hw, y0 - 0.2f, y1 + 0.1f, -0.5f, 0.0f, glm::vec3(1.0f));
        for (const float u : {-4.6f, 4.6f})
            f.box(mb, u - 0.2f, u + 0.2f, 0.0f, y0, -0.9f, -0.5f, glm::vec3(1.0f));
        mb.texture = texture;
        return;
    }
    // The face: the ad's tile of the sheet, inset half a texel... a few, so mip levels don't bleed.
    mb.texture = surfaces().billboardAds;
    const int col = b.ad % kCols, row = (b.ad / kCols) % kRows;
    const float pad = 6.0f / float(kSheet);
    const float u0 = float(col) / kCols + pad, u1 = float(col + 1) / kCols - pad;
    const float v0 = float(row) / kRows + pad, v1 = float(row + 1) / kRows - pad;
    const size_t first = mb.vertexCount();
    mb.quad(f.at(-hw, y0, 0.0f), f.at(hw, y0, 0.0f), f.at(hw, y1, 0.0f), f.at(-hw, y1, 0.0f), glm::vec3(1.0f), Material::Plain);
    // quad() winds a..d counter-clockwise seen from the front: make sure that's the street side.
    {
        auto& v = mb.data().vertices;
        const glm::vec3 nn = glm::normalize(glm::cross(v[first + 1].position - v[first].position, v[first + 2].position - v[first].position));
        if (glm::dot(nn, f.n) < 0.0f) {
            mb.data().vertices.resize(first);
            mb.data().indices.resize(mb.data().indices.size() - 6);
            mb.quad(f.at(hw, y0, 0.0f), f.at(-hw, y0, 0.0f), f.at(-hw, y1, 0.0f), f.at(hw, y1, 0.0f), glm::vec3(1.0f), Material::Plain);
            const glm::vec2 uvs[4] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};  // left to right as you face it
            for (size_t k = 0; k < 4; ++k)
                mb.data().vertices[first + k].uv = uvs[k];
        } else {
            const glm::vec2 uvs[4] = {{u1, v1}, {u0, v1}, {u0, v0}, {u1, v0}};
            for (size_t k = 0; k < 4; ++k)
                mb.data().vertices[first + k].uv = uvs[k];
        }
    }
    mb.texture = -1;
    // The frame round the face and the panel behind it.
    f.box(mb, -hw - 0.12f, hw + 0.12f, y0 - 0.12f, y0, -0.35f, 0.04f, paint);
    f.box(mb, -hw - 0.12f, hw + 0.12f, y1, y1 + 0.12f, -0.35f, 0.04f, paint);
    f.box(mb, -hw - 0.12f, -hw, y0, y1, -0.35f, 0.04f, paint);
    f.box(mb, hw, hw + 0.12f, y0, y1, -0.35f, 0.04f, paint);
    f.box(mb, -hw, hw, y0, y1, -0.4f, -0.02f, paint * 0.8f);
    if (far) {
        for (const float u : {-4.6f, 4.6f})
            f.box(mb, u - 0.2f, u + 0.2f, 0.0f, y0, -0.9f, -0.5f, steel);
        mb.texture = texture;
        return;
    }
    // The back: horizontal stringers and the two posts with knee braces to the roof.
    for (const float v : {y0 + 0.6f, (y0 + y1) * 0.5f, y1 - 0.6f})
        f.box(mb, -hw, hw, v - 0.1f, v + 0.1f, -0.6f, -0.4f, steel);
    for (const float u : {-4.6f, 4.6f}) {
        f.box(mb, u - 0.18f, u + 0.18f, 0.0f, y1 - 0.2f, -0.86f, -0.6f, steel);                 // the post (an I-beam's flanges)
        f.box(mb, u - 0.05f, u + 0.05f, 0.0f, y1 - 0.2f, -0.6f, -0.4f, steel);                  // its web to the stringers
        f.box(mb, u - 0.3f, u + 0.3f, 0.0f, 0.06f, -1.2f, -0.3f, glm::vec3(0.4f));              // base plate on the roof
        // A brace from high on the post back down to the roof.
        const glm::vec3 a = f.at(u, y0 + 0.4f, -0.86f), c = f.at(u, 0.0f, -2.6f);
        const glm::vec3 d = glm::normalize(c - a), side = glm::normalize(glm::cross(d, f.t)) * 0.08f, w = f.t * 0.08f;
        mb.quad(a - w + side, c - w + side, c + w + side, a + w + side, steel, Material::Plain);
        mb.quad(a + w - side, c + w - side, c - w - side, a - w - side, steel, Material::Plain);
        mb.quad(a - w - side, c - w - side, c - w + side, a - w + side, steel, Material::Plain);
        mb.quad(a + w + side, c + w + side, c + w - side, a + w - side, steel, Material::Plain);
    }
    // The catwalk along the bottom of the face, its rail, and four gooseneck lamps over it.
    f.box(mb, -hw, hw, y0 - 0.22f, y0 - 0.16f, 0.04f, 0.95f, glm::vec3(0.25f));
    for (int i = 0; i <= 12; ++i) {
        const float u = -hw + b.width * float(i) / 12.0f;
        f.box(mb, u - 0.025f, u + 0.025f, y0 - 0.16f, y0 + 0.9f, 0.9f, 0.95f, steel);
    }
    f.box(mb, -hw, hw, y0 + 0.86f, y0 + 0.92f, 0.9f, 0.96f, steel);
    f.box(mb, -hw, hw, y0 + 0.4f, y0 + 0.44f, 0.9f, 0.95f, steel);
    for (int i = 0; i < 4; ++i) {
        const float u = -hw + b.width * (float(i) + 0.5f) / 4.0f;
        f.box(mb, u - 0.03f, u + 0.03f, y0 - 0.16f, y0 + 0.05f, 0.95f, 1.6f, steel);  // the arm out
        f.box(mb, u - 0.25f, u + 0.25f, y0 - 0.05f, y0 + 0.12f, 1.45f, 1.75f, glm::vec3(0.12f)); // the lamp head, aimed up
    }
    mb.texture = texture;
}

// ---- The ads ----------------------------------------------------------------------

namespace {

struct Ad {
    const char* headline;
    const char* tagline;
    redline::neon::Lettering headStyle, tagStyle;
    glm::vec3 bg, bg2, ink, accent;
    int motif; // 0 burst, 1 stripes, 2 circle, 3 band, 4 wave
};

// Our own products and places: food, snacks, soda, pharmacy and towns get the puns.
const Ad kAds[kBillboardAds] = {
    {"CRUNCHIES", "Loud on purpose", redline::neon::Lettering::Block, redline::neon::Lettering::Script,
     {0.95f, 0.45f, 0.08f}, {0.98f, 0.7f, 0.12f}, {1, 1, 1}, {0.55f, 0.1f, 0.05f}, 0},
    {"SIZZLE COLA", "Fizz you can hear", redline::neon::Lettering::Script, redline::neon::Lettering::Block,
     {0.7f, 0.04f, 0.06f}, {0.45f, 0.02f, 0.04f}, {1, 1, 1}, {0.95f, 0.85f, 0.75f}, 4},
    {"DOZEALL", "Sleep like you mean it. Ask your pharmacist.", redline::neon::Lettering::Roman, redline::neon::Lettering::Block,
     {0.08f, 0.18f, 0.42f}, {0.2f, 0.4f, 0.7f}, {1, 1, 1}, {0.75f, 0.85f, 1.0f}, 2},
    {"BIG BUN BURGERS", "Two patties. No regrets.", redline::neon::Lettering::Block, redline::neon::Lettering::Script,
     {0.98f, 0.8f, 0.1f}, {0.95f, 0.6f, 0.05f}, {0.45f, 0.12f, 0.05f}, {0.8f, 0.15f, 0.08f}, 2},
    {"VISIT ST. LOSE", "You'll win some.", redline::neon::Lettering::Roman, redline::neon::Lettering::Script,
     {0.05f, 0.45f, 0.48f}, {0.02f, 0.25f, 0.3f}, {1, 1, 1}, {0.95f, 0.75f, 0.3f}, 3},
    {"FRIDAY FISH FRY", "Lake perch since 1961", redline::neon::Lettering::Script, redline::neon::Lettering::Block,
     {0.06f, 0.12f, 0.28f}, {0.1f, 0.25f, 0.45f}, {1.0f, 0.95f, 0.8f}, {0.95f, 0.6f, 0.15f}, 4},
    {"ACHE-AWAY", "For the long shift", redline::neon::Lettering::Block, redline::neon::Lettering::Roman,
     {0.9f, 0.92f, 0.9f}, {0.75f, 0.85f, 0.78f}, {0.05f, 0.35f, 0.2f}, {0.05f, 0.5f, 0.3f}, 1},
    {"DEEP DISH DAN'S", "A pie you eat with a fork", redline::neon::Lettering::Script, redline::neon::Lettering::Block,
     {0.12f, 0.35f, 0.12f}, {0.08f, 0.22f, 0.08f}, {1, 1, 1}, {0.85f, 0.15f, 0.1f}, 1},
    {"FROSTY FREEZE", "Soft serve. Hard winters.", redline::neon::Lettering::Script, redline::neon::Lettering::Block,
     {0.6f, 0.85f, 0.95f}, {0.95f, 0.7f, 0.8f}, {0.1f, 0.2f, 0.45f}, {1, 1, 1}, 0},
    {"GRAB N GULP", "Gas. Coffee. More coffee.", redline::neon::Lettering::Block, redline::neon::Lettering::Script,
     {0.1f, 0.1f, 0.1f}, {0.25f, 0.25f, 0.25f}, {0.98f, 0.85f, 0.1f}, {0.98f, 0.3f, 0.1f}, 3},
    {"NAPLESS", "Wide awake. Mostly.", redline::neon::Lettering::Roman, redline::neon::Lettering::Script,
     {0.45f, 0.1f, 0.5f}, {0.7f, 0.2f, 0.55f}, {1, 1, 1}, {0.95f, 0.9f, 0.3f}, 2},
    {"CROOK COUNTY FAIR", "Rides. Pies. Pigs. August.", redline::neon::Lettering::Roman, redline::neon::Lettering::Script,
     {0.95f, 0.92f, 0.82f}, {0.85f, 0.75f, 0.55f}, {0.6f, 0.1f, 0.08f}, {0.1f, 0.3f, 0.6f}, 0},
};

struct Canvas {
    std::vector<uint8_t>& px;
    int x0, y0, w, h;
    void blend(int x, int y, glm::vec3 c, float a)
    {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f)
            return;
        uint8_t* p = px.data() + (size_t(y0 + y) * kSheet + size_t(x0 + x)) * 4;
        for (int k = 0; k < 3; ++k)
            p[k] = uint8_t(std::clamp(float(p[k]) * (1.0f - a) + c[k] * 255.0f * a, 0.0f, 255.0f));
    }
    // A thick line with round ends.
    void line(glm::vec2 a, glm::vec2 b, float r, glm::vec3 c)
    {
        const int xa = int(std::floor(std::min(a.x, b.x) - r - 1)), xb = int(std::ceil(std::max(a.x, b.x) + r + 1));
        const int ya = int(std::floor(std::min(a.y, b.y) - r - 1)), yb = int(std::ceil(std::max(a.y, b.y) + r + 1));
        const glm::vec2 d = b - a;
        const float dd = std::max(glm::dot(d, d), 1e-6f);
        for (int y = ya; y <= yb; ++y)
            for (int x = xa; x <= xb; ++x) {
                const glm::vec2 p{float(x) + 0.5f, float(y) + 0.5f};
                const float t = std::clamp(glm::dot(p - a, d) / dd, 0.0f, 1.0f);
                const float dist = glm::length(p - (a + d * t));
                blend(x, y, c, std::clamp(r + 0.5f - dist, 0.0f, 1.0f));
            }
    }
    // Text centred at (cx, baseline y), fitted into maxW px wide; returns the width used.
    void text(const std::string& s, redline::neon::Lettering style, float cap, float cx, float baseY, float maxW, float weight,
              glm::vec3 c, glm::vec3 shadow, bool drawShadow)
    {
        float width = 0.0f;
        auto strokes = redline::neon::strokeText(s, style, cap, &width);
        float k = 1.0f;
        if (width > maxW)
            k = maxW / width;
        const float r = cap * k * weight;
        const float left = cx - width * k * 0.5f;
        for (int pass = drawShadow ? 0 : 1; pass < 2; ++pass) {
            const glm::vec2 off = pass == 0 ? glm::vec2(r * 0.9f, r * 0.9f) : glm::vec2(0.0f);
            for (const auto& line_ : strokes)
                for (size_t i = 1; i < line_.size(); ++i) {
                    // Letters' y is up; the sheet's rows go down.
                    const glm::vec2 a{left + line_[i - 1].x * k, baseY - line_[i - 1].y * k};
                    const glm::vec2 b{left + line_[i].x * k, baseY - line_[i].y * k};
                    this->line(a + off, b + off, r, pass == 0 ? shadow : c);
                }
        }
    }
};

float hash01(uint32_t x)
{
    x ^= x >> 16, x *= 0x7feb352dU, x ^= x >> 15, x *= 0x846ca68bU, x ^= x >> 16;
    return float(x & 0xffffff) / float(0xffffff);
}

} // namespace

redline::TextureLayerDesc billboardAdSheet()
{
    auto colour = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(255));
    auto arm = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4);
    for (int i = 0; i < kBillboardAds; ++i) {
        const Ad& ad = kAds[i];
        Canvas cv{*colour, (i % kCols) * kTileW, (i / kCols) * kTileH, kTileW, kTileH};
        const float W = float(kTileW), H = float(kTileH);
        // Ground: a diagonal blend between the two colours, then the motif.
        for (int y = 0; y < kTileH; ++y)
            for (int x = 0; x < kTileW; ++x) {
                const float u = (float(x) + 0.5f) / W, v = (float(y) + 0.5f) / H;
                float t = std::clamp(u * 0.7f + v * 0.3f, 0.0f, 1.0f);
                glm::vec3 c = glm::mix(ad.bg, ad.bg2, t);
                const glm::vec2 p{(u - 0.82f) * W / H, v - 0.5f};
                switch (ad.motif) {
                case 0: { // a sunburst from the right
                    const float ang = std::atan2(p.y, p.x);
                    if (std::fmod(ang * 8.0f / 3.14159f + 16.0f, 2.0f) < 1.0f)
                        c = glm::mix(c, ad.bg2, 0.5f);
                    break;
                }
                case 1: // diagonal stripes along the bottom
                    if (v > 0.78f && std::fmod(float(x + y) / 28.0f, 2.0f) < 1.0f)
                        c = ad.accent;
                    break;
                case 2: // a big disc on the right (a bun, a pill, a moon)
                    if (glm::length(p) < 0.42f)
                        c = glm::mix(c, ad.accent, 0.85f);
                    if (std::abs(glm::length(p) - 0.42f) < 0.012f)
                        c = ad.ink;
                    break;
                case 3: // a band across the bottom
                    if (v > 0.8f)
                        c = ad.accent;
                    break;
                default: // waves
                    if (v > 0.72f + 0.05f * std::sin(u * 18.0f))
                        c = glm::mix(c, ad.accent, 0.6f);
                    break;
                }
                // Vinyl: faint panel seams every 1/8 of the width, a little fading and grime.
                if (x % (kTileW / 8) == 0)
                    c *= 0.82f;
                const float n = hash01(uint32_t(i * 7919 + y * kTileW + x));
                c *= 0.95f + 0.05f * n;
                c = glm::mix(c, glm::vec3(0.55f), 0.06f + 0.1f * v * v); // weathered toward the bottom
                cv.blend(x, y, c, 1.0f);
            }
        // The copy.
        const bool disc = ad.motif == 2 || ad.motif == 0;
        const float textW = disc ? W * 0.6f : W * 0.86f, cx = disc ? W * 0.36f : W * 0.5f;
        cv.text(ad.headline, ad.headStyle, H * 0.34f, cx, H * 0.55f, textW, 0.09f, ad.ink, glm::vec3(0.05f), true);
        cv.text(ad.tagline, ad.tagStyle, H * 0.12f, cx, H * 0.8f, textW, 0.08f, ad.ink, glm::vec3(0.05f), false);
        // ARM: matte vinyl, a little rougher where it's weathered.
        for (int y = 0; y < kTileH; ++y)
            for (int x = 0; x < kTileW; ++x) {
                uint8_t* m = arm->data() + (size_t(cv.y0 + y) * kSheet + size_t(cv.x0 + x)) * 4;
                m[0] = 255, m[1] = uint8_t(170 + 40.0f * float(y) / H), m[2] = 0, m[3] = 255;
            }
    }
    redline::TextureLayerDesc d;
    d.name = "billboard_ads";
    d.albedoPixels = colour;
    d.armPixels = arm;
    d.pixelsWidth = d.pixelsHeight = kSheet;
    d.tileMetres = 1.0f;
    d.flatColor = glm::vec3(0.7f);
    return d;
}

} // namespace sandbox::props
