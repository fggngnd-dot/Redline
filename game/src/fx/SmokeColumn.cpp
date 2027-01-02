#include "fx/SmokeColumn.h"

#include "fx/EffectBudget.h"
#include "fx/FireFlipbooks.h"

#include <redline/Mesh.h>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <map>
#include <memory>

namespace sandbox::fx {
namespace {
// The cards, made on first use. Never destroyed: as statics they'd go after the renderer and its
// graphics context at exit, and freeing their GPU buffers then crashed (the process frees all).
struct Cards {
    std::unique_ptr<redline::Mesh> black, grey, brown;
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
    c.brown.reset();
    if (layer < 0)
        return;
    c.black = buildCard(layer, glm::vec3(0.31f, 0.31f, 0.31f)); // thick soot as it looks lit: ~0.09 linear
    c.grey = buildCard(layer, glm::vec3(0.62f, 0.62f, 0.64f));  // a smoulder's, a fire put out, steam
    c.brown = buildCard(layer, glm::vec3(0.32f, 0.30f, 0.28f)); // a blast's: burnt fuel and dust, grey-brown in daylight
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

const redline::Mesh* smokePuffCard(int kind)
{
    ensureMeshes();
    Cards& c = cards();
    return (kind == 2 ? c.brown : kind == 1 ? c.grey : c.black).get();
}

const redline::Mesh* smokePuffCardTinted(const glm::vec3& colour)
{
    ensureMeshes();
    Cards& c = cards();
    if (c.layer < 0)
        return nullptr;
    static auto* tinted = new std::map<uint32_t, std::unique_ptr<redline::Mesh>>; // (never freed: see Cards)
    static int tintedLayer = -2;
    if (tintedLayer != c.layer) {
        tinted->clear();
        tintedLayer = c.layer;
    }
    const glm::ivec3 q = glm::clamp(glm::ivec3(glm::round(colour * 15.0f)), glm::ivec3(0), glm::ivec3(15));
    const uint32_t key = uint32_t(q.x) | uint32_t(q.y) << 4 | uint32_t(q.z) << 8;
    auto& mesh = (*tinted)[key];
    if (!mesh)
        mesh = buildCard(c.layer, glm::vec3(q) / 15.0f);
    return mesh.get();
}

void pushSmokePuff(const redline::Mesh* card, const glm::vec3& centre, float r, float opacity, float turn, float z,
                   const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    if (!card || opacity < 0.01f || r <= 0.01f)
        return;
    glm::vec3 toCam = viewPos - centre;
    toCam.y = 0.0f;
    const float d = glm::length(toCam);
    const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 right(face.z, 0.0f, -face.x);
    const glm::mat3 m(right * (2.0f * r), glm::vec3(0.0f, 2.0f * r, 0.0f), face);
    // (drawn at the smoke's front, as the column's cards were: it doesn't cut into a wall behind)
    const glm::vec3 front = face * std::min(0.6f * r, 0.35f * d);
    out.push_back({card, m, centre + front - glm::vec3(0.0f, r, 0.0f), glm::vec4(opacity, -(1.0f + turn), z, 32.0f + 256.0f + kFireFlag)});
}

namespace {
std::vector<redline::SmokeVolume>* g_volumeSink = nullptr;
}

void setSmokeVolumeSink(std::vector<redline::SmokeVolume>* sink) { g_volumeSink = sink; }
std::vector<redline::SmokeVolume>* smokeVolumeSink() { return g_volumeSink; }

bool smokeColumnReady()
{
    ensureMeshes();
    return cards().black != nullptr;
}

void drawSmokeColumn(const SmokeColumn& c, const glm::vec3& viewPos, const glm::vec3& wind, float time,
                     std::vector<redline::MeshInstance>& out)
{
    // Round puffs, each born at the fire at its own time and rising, growing and drifting apart.
    // Each faces the camera and turns slowly; the shader (flags 32 + 256 + 32768 with params.y < 0:
    // -(1 + its turn in radians)) gives it a soft outline with no edge of its own and cuts its lumps
    // from one field of turbulence in world space, so overlapping puffs read as one torn column.
    ensureMeshes();
    const redline::Mesh* card = (c.blast ? cards().brown : c.black ? cards().black : cards().grey).get();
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
    const float thick = std::clamp(c.thickness, 0.0f, c.blast ? 1.4f : 1.0f); // (a blast's cloud: denser puffs, so its front ones show their folds)
    const float roof = [&] {
        float r = 1e30f;
        for (const redline::Bounds& b : ceilings())
            if (c.base.x >= b.min.x && c.base.x <= b.max.x && c.base.z >= b.min.z && c.base.z <= b.max.z &&
                c.base.y >= b.min.y && c.base.y < b.max.y)
                r = std::min(r, b.max.y - 0.3f);
        return r;
    }();
    const bool indoors = roof < 1e29f;
    // A blast's column can be several metres across: past ~4.5 m its puffs only covered more of the
    // screen (under a roof, a black blob). Out in the open a blast's cloud spreads wider as it rises.
    const float width = std::min(c.width, c.blast && !indoors ? 6.5f : 4.5f);
    // How high it climbs before it has spread and thinned away, and where it starts: above the
    // flames, narrow (they must still read through it). Under a roof it climbs to the roof and
    // rolls along it, a little way past where it meets it.
    const float climb = width * 0.75f * float(c.segments); // (~18 m for a car: then it has thinned away)
    const float start = width * 0.4f;
    const float headroom = std::max(roof - c.base.y, 1.0f);
    const float climbHere = indoors ? headroom * 1.35f : climb;
    // Fewer puffs far off and when the frame's effects are over budget (fx::effectDetail): the ones
    // left grow a little and thicken, so the column keeps its shape instead of losing puffs at random.
    // A column costs its puffs' area: n x r^2, so n x (1/n^0.25)^2 = n^0.5 of what it was.
    if (g_volumeSink && !indoors) {
        // As soft volumes, ray-marched (smoke round 8): five segments up the column, widening and
        // thinning as they climb, leaning downwind; the march tears them from one field of noise, so
        // they read as one rolling column with no cards or outlines of their own.
        const glm::vec3 albedo = c.blast ? glm::vec3(0.16f, 0.145f, 0.13f) : c.black ? glm::vec3(0.05f, 0.046f, 0.043f) : glm::vec3(0.2f, 0.2f, 0.2f);
        const glm::vec3 aloft = c.black ? glm::vec3(0.13f, 0.125f, 0.12f) : albedo * 1.2f; // (thinned and greyed high up)
        static const float kAt[5] = {0.0f, 0.1f, 0.22f, 0.4f, 0.66f}; // (up the climb: crowded low, where it is thick and close)
        for (int s = 0; s < 5; ++s) {
            const float frac = kAt[s];
            const float y = start + climb * frac;
            redline::SmokeVolume v;
            v.radius = width * (0.5f + 0.9f * frac);
            v.stretch = 2.4f; // (tall, overlapping: one column, not a stack of balls)
            // Straight up out of the flames, then bending downwind as it climbs.
            const float lean = drift * 0.7f * y * y / (y + 6.0f);
            v.centre = c.base + dir * lean + across * (std::sin(time * 0.17f + c.seed * 5.0f + y * 0.08f) * 0.1f * y) +
                       glm::vec3(0.0f, y + v.radius * 1.4f, 0.0f);
            v.albedo = glm::mix(albedo, aloft, glm::smoothstep(0.0f, 0.66f, frac));
            v.density = 2.5f * thick * (1.0f - 0.6f * frac); // (a column's volumes are narrow: thicker soot to hide as much)
            v.edge = 0.8f - 1.6f * frac; // (an unbroken body for the first 10-15 m, wisps tearing off above)
            v.seed = c.seed * 3.1f + float(s) * 1.7f;
            v.glow = s == 0 ? std::clamp(c.glow, 0.0f, 1.0f) : 0.0f;
            if (v.density > 0.01f)
                g_volumeSink->push_back(v);
        }
        return;
    }
    const float dist = glm::length(viewPos - (c.base + glm::vec3(0.0f, std::min(climbHere, 20.0f) * 0.4f, 0.0f)));
    const float distLod = std::clamp(26.0f / std::max(dist, 1.0f), 0.12f, 1.0f);
    // (A blast's cloud keeps at least half its puffs: when other effects near the camera pinned the
    // budget, the steering cut it to three and the cloud was gone seconds early.)
    const float lod = std::clamp(effectDetail() * distLod, c.blast ? 0.5f * distLod : 0.12f, 1.0f);
    // (A blast's cloud: half as many, its puffs being the widest: with six a segment, 20-30 m off it
    // stacked nine screens of see-through smoke, the budget cut every effect to a fifth and the
    // cloud itself was all but gone by 8 s.)
    const int full = (indoors ? 8 : c.blast ? 3 : 6) * c.segments; // (at full detail: the budget thins it out when it must)
    const float want = std::max(3.0f, float(full) * lod);
    const int puffs = std::min(full, int(std::ceil(want)));
    const float last = want - std::floor(want); // the last puff fades in and out as the count changes
    // Far off, the puffs left grow to cover what the dropped ones did (n x r^2 kept: the column stays
    // whole, with no gaps between its puffs; it is small on screen, so this costs little); over budget
    // they grow only a little and thicken, so the frame does get cheaper.
    const float fewer = float(full) / want, farOff = std::min(fewer, 1.0f / distLod);
    const float grow = std::sqrt(farOff) * std::pow(fewer / farOff, 0.25f);
    const float thicken = std::min(1.6f, std::sqrt(fewer / farOff));
    for (int k = 0; k < puffs; ++k) {
        const float life = 9.0f + 5.0f * hash(k, 1); // (rising ~3 m/s off the fire, slowing as it spreads)
        const float a = std::fmod(time / life + hash(k, 2) + 100.0f, 1.0f); // 0 born .. 1 gone
        const float big = 0.8f + 0.4f * hash(k, 3);
        float r = width * (0.5f + 0.75f * a) * big * grow;                 // its radius (wide from its foot: the column is joined up there)
        float y = start + climbHere * std::pow(a, 1.1f) * (0.85f + 0.3f * hash(k, 4)); // (about 1.5 m/s: it fills the air just over the flames)
        glm::vec3 side = across * ((hash(k, 5) - 0.5f) * 2.0f * width * (0.2f + 1.2f * a)) +
                         dir * ((hash(k, 6) - 0.5f) * width * (0.5f + 1.0f * a));
        const glm::vec3 bend = dir * (drift * y * (0.25f + 0.9f * a)) +
                               across * (std::sin(time * 0.17f + c.seed * 5.0f + y * 0.08f) * 0.12f * y);
        float spreadOut = 1.0f;
        if (c.base.y + y + r * 0.45f > roof) {
            // Under a roof: it flattens against it and rolls outward all round from where the column
            // meets it (each puff its own way: no wind indoors), thinning as it spreads.
            const float over = c.base.y + y + r * 0.45f - roof;
            const float way = hash(k, 7) * 6.283f;
            const glm::vec2 out2 = glm::vec2(std::cos(way), std::sin(way)) * (over * 1.1f + r * 0.5f);
            side = glm::vec3(out2.x, 0.0f, out2.y) + side * 0.4f;
            r = std::min(r * (1.0f + 0.06f * over), std::max(width * 2.2f, headroom * 0.3f));
            // Its centre 0.85 r under the roof: the puff's cover is all but gone by then (its torn outer half), so what
            // crosses the ceiling is see-through. At 0.45 r each camera-facing card cut the ceiling along a
            // straight line where it was still thick, and the overlapping cuts drew square edges (PC smokeceil).
            y = roof - c.base.y - r * 0.85f;
            spreadOut = 1.0f / (1.0f + 0.12f * over);
        }
        const glm::vec3 centre = c.base + (indoors ? glm::vec3(0.0f) : bend) + side + glm::vec3(0.0f, y, 0.0f); // (no wind under a roof)
        // Fades in just above the flames, thick while young, thinning as it spreads.
        float opacity = thick * spreadOut * thicken * std::min(1.0f, a / 0.05f) * (1.0f - std::pow(a, indoors ? 2.0f : 1.4f)) * (0.95f - 0.35f * a);
        if (k == puffs - 1 && last > 0.0f)
            opacity *= last;
        const float turn = std::fmod(hash(k, 8) * 6.283f + time * (hash(k, 9) - 0.5f) * 0.5f + 628.3f, 6.283f);
        const float glow = std::clamp(c.glow, 0.0f, 1.0f) * flick * std::max(0.0f, 1.0f - a * 7.0f);
        pushSmokePuff(card, centre, r, opacity, turn, glow, viewPos, out);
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
