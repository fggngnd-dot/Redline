#include "CityGlow.h"

#include "StreetProps.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <redline/Photometry.h>

namespace sandbox {

namespace {

using redline::photometry::Fixture;

// Share of a luminaire's light sent above the horizontal (upward light output
// ratio): unshielded lanterns are the worst, full-cutoff cobra heads none.
float upwardRatio(Fixture f)
{
    switch (f) {
    case Fixture::HpsPostTop70W: return 0.20f;
    case Fixture::HpsCobra150W: return 0.02f;
    case Fixture::LedPostTop3000K: return 0.03f;
    case Fixture::LedPostTop4000K: return 0.03f;
    case Fixture::LedCobra4000K: return 0.0f;
    case Fixture::CeramicMetalHalide: return 0.10f;
    case Fixture::MercuryVapour175W: return 0.20f;
    case Fixture::LowPressureSodium90W: return 0.05f;
    case Fixture::Incandescent60W: return 0.30f;
    case Fixture::FluorescentT8: return 0.10f;
    case Fixture::IncandescentPostTop: return 0.35f; // a bare globe shines all ways
    case Fixture::GasFlatFlame: return 0.25f;        // the lantern's roof holds some in
    default: return 0.1f;
    }
}

constexpr float kStreetReflectance = 0.12f; // asphalt and pavement, wet or dry, roughly
constexpr float kLampSpacing = 22.0f;       // StreetProps.cpp: lamps every 22 m
constexpr float kWindowLumensPerKm2 = 6.0e6f; // up from lit windows at the densest downtown

} // namespace

glm::vec4 CityGlow::at(glm::vec2 p) const
{
    if (cells <= 0)
        return glm::vec4(0.0f);
    const glm::vec2 g = (p - origin) / cellSize - 0.5f;
    const int x0 = int(std::floor(g.x)), z0 = int(std::floor(g.y));
    const float fx = g.x - float(x0), fz = g.y - float(z0);
    auto cell = [&](int x, int z) {
        return x < 0 || z < 0 || x >= cells || z >= cells ? glm::vec4(0.0f) : grid[size_t(z) * size_t(cells) + size_t(x)];
    };
    const glm::vec4 a = glm::mix(cell(x0, z0), cell(x0 + 1, z0), fx);
    const glm::vec4 b = glm::mix(cell(x0, z0 + 1), cell(x0 + 1, z0 + 1), fx);
    glm::vec4 c = glm::mix(a, b, fz);
    // Keep the colour at luminance 1 (it was mixed weighted equally, not by lumens: fine at this size).
    const float l = 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
    if (l > 1e-5f)
        c = glm::vec4(glm::vec3(c) / l, c.a);
    return c;
}

CityGlow buildCityGlow(const World& world, float cellSize)
{
    CityGlow out;
    out.origin = world.origin();
    out.cellSize = cellSize;
    out.cells = std::max(1, int(std::ceil(world.sizeMetres() / cellSize)));
    std::vector<glm::vec3> rgbLumens(size_t(out.cells) * size_t(out.cells), glm::vec3(0.0f));

    const float pitch = world.pitch(), block = world.settings().blockSize, road = world.roadWidth();
    const int n = world.blocksPerSide();
    const float lampsPerEdge = block / kLampSpacing;
    const glm::vec3 windowColor = redline::photometry::kelvinToRgb(3000.0f);
    for (int bz = 0; bz < n; ++bz)
        for (int bx = 0; bx < n; ++bx) {
            const BlockKind kind = world.blockKind(bx, bz);
            if (kind == BlockKind::Water || kind == BlockKind::River || kind == BlockKind::Rural || kind == BlockKind::Corridor)
                continue;
            const glm::vec2 lo = world.origin() + glm::vec2(float(bx), float(bz)) * pitch + road;
            const glm::vec2 c = lo + block * 0.5f;
            glm::vec3 up(0.0f);
            // Lamps round the block: one fixture sampled per edge stands for that edge's lamps.
            const glm::vec2 edges[4] = {{c.x, lo.y - 1.0f}, {c.x, lo.y + block + 1.0f}, {lo.x - 1.0f, c.y}, {lo.x + block + 1.0f, c.y}};
            for (const glm::vec2& e : edges) {
                const StreetLampFixture fx = streetLampFixture(world, glm::vec3(e.x, 0.0f, e.y));
                const redline::photometry::FixtureInfo& info = redline::photometry::fixtureInfo(fx.fixture);
                const float ulr = upwardRatio(fx.fixture);
                const float lumensUp = lampsPerEdge * info.lumens * (ulr + kStreetReflectance * (1.0f - ulr));
                up += redline::photometry::chromaticityToRgb(info.x, info.y) * lumensUp;
            }
            if (kind == BlockKind::Urban || kind == BlockKind::Landmark) {
                const float d = std::clamp(world.density(c), 0.0f, 1.0f);
                up += windowColor * (kWindowLumensPerKm2 * std::pow(d, 1.5f) * (block * block * 1e-6f));
            }
            const int cx = std::clamp(int((c.x - out.origin.x) / cellSize), 0, out.cells - 1);
            const int cz = std::clamp(int((c.y - out.origin.y) / cellSize), 0, out.cells - 1);
            rgbLumens[size_t(cz) * size_t(out.cells) + size_t(cx)] += up;
        }

    const float cellKm2 = cellSize * cellSize * 1e-6f;
    out.grid.resize(rgbLumens.size());
    for (size_t i = 0; i < rgbLumens.size(); ++i) {
        const glm::vec3 v = rgbLumens[i];
        const float l = 0.2126f * v.r + 0.7152f * v.g + 0.0722f * v.b; // colours are luminance 1, so this is the lumens
        out.grid[i] = l > 0.0f ? glm::vec4(v / l, l / cellKm2) : glm::vec4(0.0f);
    }
    return out;
}

} // namespace sandbox
