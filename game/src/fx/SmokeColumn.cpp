#include "fx/SmokeColumn.h"

#include "fx/FireFlipbooks.h"

#include <redline/Mesh.h>

#include <algorithm>
#include <cstdint>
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
    // Separate round puffs, each born at the fire at its own time and rising, growing and drifting
    // apart: a lumpy outline, not the two straight edges of stacked cards. Each faces the camera,
    // turns slowly, and is lit from the sun's side by the shader (flags 32 + 256 + 32768 with
    // params.y < 0: -(1 + its turn in radians)).
    ensureMeshes();
    const redline::Mesh* card = (c.black ? cards().black : cards().grey).get();
    if (!card || c.segments <= 0 || c.width <= 0.01f)
        return;
    auto hash = [&](int k, int salt) {
        uint32_t h = uint32_t(k) * 0x9E3779B1u ^ (uint32_t(salt) * 0x85EBCA77u) ^ uint32_t(int(c.seed * 977.0f)) * 0xC2B2AE3Du;
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        return float(h & 0xFFFFFFu) / float(0xFFFFFF);
    };
    const float windSpeed = glm::length(glm::vec2(wind.x, wind.z));
    const glm::vec3 dir = windSpeed > 0.3f ? glm::vec3(wind.x, 0.0f, wind.z) / windSpeed : glm::vec3(0.94f, 0.0f, 0.34f);
    const glm::vec3 across(-dir.z, 0.0f, dir.x);
    const float drift = std::min(0.85f, 0.12f + windSpeed * 0.05f);
    const float flick = 0.72f + 0.16f * std::sin(time * 9.3f + c.seed) + 0.12f * std::sin(time * 14.7f + c.seed * 3.1f);
    const float thick = std::clamp(c.thickness, 0.0f, 1.0f);
    // How high it climbs before it has spread and thinned away, and where it starts: above the
    // flames, narrow (they must still read through it).
    const float climb = c.width * 0.75f * float(c.segments); // (~18 m for a car: then it has thinned away)
    const float start = c.width * 0.4f;
    const float roof = [&] {
        float r = 1e30f;
        for (const redline::Bounds& b : ceilings())
            if (c.base.x >= b.min.x && c.base.x <= b.max.x && c.base.z >= b.min.z && c.base.z <= b.max.z &&
                c.base.y >= b.min.y && c.base.y < b.max.y)
                r = std::min(r, b.max.y - 0.3f);
        return r;
    }();
    // Under a roof it doesn't thin away in the open air: it climbs to the roof and rolls along it.
    const float climbHere = roof < 1e29f ? std::max(climb, (roof - c.base.y) * 1.5f) : climb;
    const int puffs = (roof < 1e29f ? 7 : 4) * c.segments; // (inside the effect budget with several cars alight; more under a roof, where it gathers)
    for (int k = 0; k < puffs; ++k) {
        const float life = 9.0f + 5.0f * hash(k, 1); // (rising ~3 m/s off the fire, slowing as it spreads)
        const float a = std::fmod(time / life + hash(k, 2) + 100.0f, 1.0f); // 0 born .. 1 gone
        const float big = 0.75f + 0.5f * hash(k, 3);
        float r = c.width * (0.3f + 0.85f * a) * big;                      // its radius
        float y = start + climbHere * std::pow(a, 1.1f) * (0.85f + 0.3f * hash(k, 4)); // (about 1.5 m/s: it fills the air just over the flames)
        glm::vec3 side = across * ((hash(k, 5) - 0.5f) * 2.0f * c.width * (0.35f + 1.3f * a)) +
                         dir * ((hash(k, 6) - 0.5f) * c.width * (0.5f + 1.2f * a));
        const glm::vec3 bend = dir * (drift * y * (0.25f + 0.9f * a)) +
                               across * (std::sin(time * 0.17f + c.seed * 5.0f + y * 0.08f) * 0.12f * y);
        float spreadOut = 1.0f;
        if (c.base.y + y + r * 0.45f > roof) {
            // Under a roof: it flattens against it and rolls outward, thinning towards the edge.
            const float over = c.base.y + y + r * 0.45f - roof;
            y = roof - c.base.y - r * 0.45f;
            glm::vec2 out2(side.x + bend.x, side.z + bend.z);
            if (glm::length(out2) < 0.2f)
                out2 = glm::vec2(std::cos(hash(k, 7) * 6.283f), std::sin(hash(k, 7) * 6.283f));
            out2 = glm::normalize(out2) * over * 0.9f;
            side += glm::vec3(out2.x, 0.0f, out2.y);
            r *= 1.0f + 0.14f * over;
            spreadOut = 1.0f / (1.0f + 0.025f * over);
        }
        const glm::vec3 centre = c.base + bend + side + glm::vec3(0.0f, y, 0.0f);
        glm::vec3 toCam = viewPos - centre;
        toCam.y = 0.0f;
        const float d = glm::length(toCam);
        const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 right(face.z, 0.0f, -face.x);
        const glm::mat3 m(right * (2.0f * r), glm::vec3(0.0f, 2.0f * r, 0.0f), face);
        // Fades in just above the flames, thick while young, thinning as it spreads.
        const float opacity = thick * spreadOut * std::min(1.0f, a / 0.04f) * (1.0f - std::pow(a, roof < 1e29f ? 3.0f : 1.4f)) * (0.95f - 0.35f * a);
        if (opacity < 0.01f)
            continue;
        const float turn = std::fmod(hash(k, 8) * 6.283f + time * (hash(k, 9) - 0.5f) * 0.5f + 628.3f, 6.283f);
        const float glow = std::clamp(c.glow, 0.0f, 1.0f) * flick * std::max(0.0f, 1.0f - a * 7.0f);
        // (drawn at the smoke's front, as the column's cards were: it doesn't cut into a wall behind)
        const glm::vec3 front = face * std::min(0.6f * r, 0.35f * d);
        out.push_back({card, m, centre + front - glm::vec3(0.0f, r, 0.0f), glm::vec4(opacity, -(1.0f + turn), glow, 32.0f + 256.0f + kFireFlag)});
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
