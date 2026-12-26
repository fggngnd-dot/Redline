#include "fx/SmokeColumn.h"

#include "fx/FireFlipbooks.h"

#include <redline/Mesh.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <memory>

namespace sandbox::fx {
namespace {
// The cards, made on first use. Never destroyed: as statics they'd go after the renderer and its
// graphics context at exit, and freeing their GPU buffers then crashed (the process frees all).
struct Cards {
    std::unique_ptr<redline::Mesh> black, grey;
    int layer = -2;
    std::unique_ptr<redline::Mesh> flames[size_t(FireSim::Count)];
    int flameLayers[size_t(FireSim::Count)] = {-2, -2, -2, -2, -2};
};
Cards& cards()
{
    static Cards* c = new Cards;
    return *c;
}

// A card standing on its foot (x -0.5..0.5, y 0..1, facing +z), cut into rows; uv 0..1 across
// one flipbook frame (v down). The vertex colour is the soot's, as it looks lit (sRGB).
std::unique_ptr<redline::Mesh> buildCard(int layer, const glm::vec3& colour)
{
    redline::MeshData d;
    constexpr int kRows = 8;
    for (int r = 0; r <= kRows; ++r) {
        const float y = float(r) / float(kRows);
        for (int c = 0; c < 2; ++c) {
            redline::Vertex v{};
            v.position = glm::vec3(float(c) - 0.5f, y, 0.0f);
            v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
            v.color = colour;
            v.material = float(redline::Material::Plain);
            v.uv = glm::vec2(float(c), 1.0f - y);
            v.layer = float(layer);
            d.vertices.push_back(v);
        }
    }
    d.bounds.include(glm::vec3(-0.5f, 0.0f, -0.5f)); // (as deep as wide: it turns to the camera and leans)
    d.bounds.include(glm::vec3(0.5f, 1.0f, 0.5f));
    for (uint32_t r = 0; r < uint32_t(kRows); ++r) {
        const uint32_t a = r * 2;
        for (uint32_t idx : {a, a + 1, a + 3, a, a + 3, a + 2, a, a + 3, a + 1, a, a + 2, a + 3}) // both faces
            d.indices.push_back(idx);
    }
    return std::make_unique<redline::Mesh>(d);
}

void ensureMeshes()
{
    Cards& c = cards();
    const int layer = fireFlipbookLayer(FireSim::Plume);
    if (layer == c.layer)
        return;
    c.layer = layer;
    c.black.reset();
    c.grey.reset();
    if (layer < 0)
        return;
    c.black = buildCard(layer, glm::vec3(0.31f, 0.31f, 0.31f)); // thick soot as it looks lit: ~0.09 linear
    c.grey = buildCard(layer, glm::vec3(0.62f, 0.62f, 0.64f));  // a smoulder's, a fire put out, steam
}
} // namespace

const redline::Mesh* flameCard(FireSim sim)
{
    Cards& c = cards();
    const size_t i = size_t(sim);
    const int layer = fireFlipbookLayer(sim);
    if (layer != c.flameLayers[i]) {
        c.flameLayers[i] = layer;
        c.flames[i] = layer >= 0 ? buildCard(layer, glm::vec3(1.0f)) : nullptr;
    }
    return c.flames[i].get();
}

namespace {
std::vector<redline::Bounds>& ceilings()
{
    static auto* v = new std::vector<redline::Bounds>; // (never freed: see Cards)
    return *v;
}
} // namespace

void setSmokeCeilings(const std::vector<redline::Bounds>& rooms) { ceilings() = rooms; }

bool smokeColumnReady()
{
    ensureMeshes();
    return cards().black != nullptr;
}

void drawSmokeColumn(const SmokeColumn& c, const glm::vec3& viewPos, const glm::vec3& wind, float time,
                     std::vector<redline::MeshInstance>& out)
{
    ensureMeshes();
    const redline::Mesh* card = (c.black ? cards().black : cards().grey).get();
    if (!card || c.segments <= 0 || c.width <= 0.01f)
        return;
    const float windSpeed = glm::length(glm::vec2(wind.x, wind.z));
    const glm::vec3 dir = windSpeed > 0.3f ? glm::vec3(wind.x, 0.0f, wind.z) / windSpeed : glm::vec3(0.94f, 0.0f, 0.34f);
    // Even in still air a column wanders: a slow sideways meander, more the higher it is.
    const glm::vec3 across(-dir.z, 0.0f, dir.x);
    const float drift = std::min(0.85f, 0.12f + windSpeed * 0.05f);
    // The glow from the flames under it flickers with them.
    const float flick = 0.72f + 0.16f * std::sin(time * 9.3f + c.seed) + 0.12f * std::sin(time * 14.7f + c.seed * 3.1f);
    float y = 0.0f;
    glm::vec3 bend(0.0f); // how far over the column has come so far: it curves, rather than tilts
    const float thick = std::clamp(c.thickness, 0.0f, 1.0f);
    // Under a roof: up to its underside, then out flat beneath it (a ceiling jet).
    float roof = 1e30f;
    for (const redline::Bounds& b : ceilings())
        if (c.base.x >= b.min.x && c.base.x <= b.max.x && c.base.z >= b.min.z && c.base.z <= b.max.z &&
            c.base.y >= b.min.y && c.base.y < b.max.y)
            roof = std::min(roof, b.max.y - 0.5f);
    int spread = 0;
    for (int k = 0; k < c.segments; ++k) {
        const float up = c.segments > 1 ? float(k) / float(c.segments - 1) : 0.0f;
        float w = c.width * (1.0f + 2.1f * std::pow(up, 1.3f));
        float h = 2.0f * w;
        float lean = drift * (0.15f + 1.2f * up);
        float wander = std::sin(time * 0.17f + float(k) * 0.8f + c.seed * 5.0f) * 0.35f * w * up;
        if (c.base.y + y + h * 0.75f > roof) {
            // Flattened against the roof and spreading wider with each card, the last few cards only.
            if (spread >= 4)
                break;
            ++spread;
            w = std::max(w, c.width * 2.0f) * (1.0f + 0.9f * float(spread));
            // Hanging from the roof: the bake's soot fills the lower 0.63 of a card, so the card's top
            // half goes up into the roof (hidden) and its soot hangs a few metres under it.
            h = std::min(std::max(6.0f, w * 0.7f), 2.0f * (roof - c.base.y));
            y = std::max(0.0f, roof - c.base.y - h * 0.62f);
            lean = 0.0f;
            wander = 0.0f;
        }
        const glm::vec3 foot = c.base + bend + across * wander + glm::vec3(0.0f, y, 0.0f);
        glm::vec3 toCam = viewPos - foot;
        toCam.y = 0.0f;
        const float d = glm::length(toCam);
        const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 right(face.z, 0.0f, -face.x);
        const bool mirror = (k + int(c.seed * 7.0f)) % 2 == 1;
        const glm::mat3 m(right * (mirror ? -w : w), glm::vec3(0.0f, h, 0.0f) + dir * (lean * h), face);
        const float clock = std::fmod(time * kPlumeFps + c.seed * 11.0f + float(k) * 9.7f, float(kFireFrames) * 1000.0f);
        // Thick where it leaves the fire, thinning only high up.
        const float opacity = spread > 0 ? thick * 0.7f : thick * (1.0f - 0.6f * std::pow(up, 1.6f)); // (a layer under a roof stays thick)
        const float glow = k < 2 && spread == 0 ? std::clamp(c.glow, 0.0f, 1.0f) * flick * (k == 0 ? 1.0f : 0.35f) : 0.0f;
        // (the bake's source sits at the frame's foot: lowered so it starts inside the last card)
        // Drawn at the front of the smoke, not through its middle: a flat card down the column's
        // centre cut into any wall it leaned against, and the wall showed through it in blocks.
        const glm::vec3 front = face * std::min(0.45f * w, 0.35f * d);
        out.push_back({card, m, foot + front - glm::vec3(0.0f, 0.04f * h, 0.0f), glm::vec4(opacity, clock, glow, 32.0f + 256.0f + kFireFlag)});
        // The next one starts well inside this one, fading in: no seams. (The bake's soot fills only
        // the lower 0.63 of each frame: spaced wider than 0.3, light showed through between cards.)
        bend += dir * (lean * h * 0.3f);
        y += h * 0.3f;
    }
}

bool drawFireCard(FireSim sim, const glm::vec3& foot, float scale, float phase, bool mirror, const glm::vec3& lean,
                  float opacity, float bright, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    const redline::Mesh* mesh = sim == FireSim::Plume ? nullptr : flameCard(sim);
    if (!mesh)
        return false;
    if (scale <= 0.02f)
        return true;
    const float w = fireSimWidth(sim) * scale, h = 2.0f * w;
    glm::vec3 toCam = viewPos - foot;
    toCam.y = 0.0f;
    const float d = glm::length(toCam);
    const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 right(face.z, 0.0f, -face.x);
    glm::mat3 m(right * (mirror ? -w : w), glm::vec3(0.0f, h, 0.0f), face);
    m[1] += lean * h;
    const float clock = std::fmod(time * kFireFps + phase, float(kFireFrames) * 1000.0f);
    // The simulation's source sits about 0.11 of the frame's width up from its foot.
    out.push_back({mesh, m, foot - glm::vec3(0.0f, 0.11f * w, 0.0f), glm::vec4(opacity, clock, bright, 32.0f + 512.0f + kFireFlag)});
    return true;
}

} // namespace sandbox::fx
