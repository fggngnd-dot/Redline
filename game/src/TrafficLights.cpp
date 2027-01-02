#include "TrafficLights.h"
#include "Surfaces.h"
#include "springfield/StreetDressing.h"

#include <cmath>
#include <redline/MeshBuilder.h>

namespace sandbox {

using redline::Material;
using redline::MeshBuilder;

namespace {

// Where the pole stands relative to the approach lane's centre line: on the
// sidewalk corner, a metre in from the kerb.
float poleOffset(const World& w) { return w.roadWidth() * 0.5f + 1.0f; }

// The signal heads on one pole (local frame: x across to the left of the
// traffic, y up, z along the traffic; the heads face -z).
struct Head {
    glm::vec3 centre; // middle of the housing
};

std::vector<Head> heads(const World& w)
{
    const float lane = poleOffset(w) - streets::laneOffset(w); // pole to the middle of the lane
    return {
        {{lane, 5.05f, 0.0f}},          // over the lane, from the mast arm
        {{lane - 3.6f, 5.05f, 0.0f}},   // over the next lane
        {{0.32f, 3.0f, -0.05f}},        // on the pole, for whoever is first in line
    };
}

// Before mast arms (any town in a past year): one four-way signal over the middle of the junction.
bool hanging(const World& w) { return springfield::hangingSignals(w.settings().year); }

constexpr float kHeadW = 0.36f, kHeadH = 1.02f, kHeadD = 0.26f;
constexpr float kLensR = 0.12f;

} // namespace

void trafficLightsNear(const World& w, glm::vec3 centre, float radius, float time, std::vector<TrafficLightPlacement>& out)
{
    const float pitch = w.pitch();
    const int lx0 = int(std::floor((centre.x - radius - w.origin().x) / pitch));
    const int lx1 = int(std::floor((centre.x + radius - w.origin().x) / pitch)) + 1;
    const int lz0 = int(std::floor((centre.z - radius - w.origin().y) / pitch));
    const int lz1 = int(std::floor((centre.z + radius - w.origin().y) / pitch)) + 1;
    const float off = poleOffset(w);
    const float y = w.settings().kerbHeight;
    for (int lz = lz0; lz <= lz1; ++lz)
        for (int lx = lx0; lx <= lx1; ++lx) {
            const glm::vec2 c = streets::junctionCentre(w, lx, lz);
            if (glm::length(c - glm::vec2(centre.x, centre.z)) > radius || !streets::hasSignals(w, lx, lz))
                continue;
            for (Heading h : {Heading::PosX, Heading::NegX, Heading::PosZ, Heading::NegZ}) {
                // Traffic travelling `h` arrives from the road on the other side.
                if (streets::roadFrom(w, lx, lz, opposite(h)) == RoadKind::None)
                    continue;
                const glm::vec2 d = headingDir(h);
                const glm::vec2 p = c - d * off + rightOf(d) * off;
                TrafficLightPlacement t;
                t.position = {p.x, y, p.y};
                t.yaw = std::atan2(d.x, d.y);
                t.signal = streets::signalFor(w, lx, lz, alongX(h), time);
                t.lx = lx;
                t.lz = lz;
                t.corner = int(h);
                out.push_back(t);
            }
        }
}

redline::MeshData buildTrafficLightPole(const World& w)
{
    if (hanging(w))
        return springfield::buildHangingSignal(poleOffset(w), w.settings().year);
    MeshBuilder mb;
    const glm::vec3 steel{0.20f, 0.22f, 0.21f};   // Shy Town's dark green-grey signal paint
    const glm::vec3 housing{0.10f, 0.10f, 0.09f};
    const auto hs = heads(w);
    const float armLength = hs[0].centre.x + 0.6f;
    // The pole, its base and the mast arm.
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.2f, 0.35f, steel * 0.8f, Material::Metal, 12);
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.11f, 6.4f, steel, Material::Metal, 14);
    mb.ellipsoid({0.0f, 6.42f, 0.0f}, glm::vec3(0.13f, 0.08f, 0.13f), steel, Material::Metal, 10, 6);
    // The arm: a tapering tube out over the road (as a series of boxes).
    const int pieces = 6;
    for (int i = 0; i < pieces; ++i) {
        const float x0 = armLength * float(i) / float(pieces), x1 = armLength * float(i + 1) / float(pieces);
        const float r = 0.085f - 0.035f * float(i) / float(pieces);
        mb.box({x0, 5.95f - r, -r}, {x1, 5.95f + r, r}, steel, Material::Metal);
    }
    // A brace from the pole up to the arm.
    mb.quad({0.0f, 5.2f, -0.03f}, {1.6f, 5.88f, -0.03f}, {1.6f, 5.92f, -0.03f}, {0.0f, 5.28f, -0.03f}, steel, Material::Metal);
    mb.quad({1.6f, 5.88f, 0.03f}, {0.0f, 5.2f, 0.03f}, {0.0f, 5.28f, 0.03f}, {1.6f, 5.92f, 0.03f}, steel, Material::Metal);
    // The heads: housing, back plate, visors over the three lenses (dark when off).
    for (size_t i = 0; i < hs.size(); ++i) {
        const glm::vec3 c = hs[i].centre;
        if (i < 2) // hangers from the arm
            mb.box({c.x - 0.03f, c.y + kHeadH * 0.5f, -0.03f}, {c.x + 0.03f, 5.95f, 0.03f}, steel, Material::Metal);
        else       // a bracket to the pole
            mb.box({0.08f, c.y - 0.05f, -0.04f}, {c.x - kHeadW * 0.5f, c.y + 0.05f, 0.04f}, steel, Material::Metal);
        mb.box(c - glm::vec3(kHeadW, kHeadH, kHeadD) * 0.5f, c + glm::vec3(kHeadW, kHeadH, kHeadD) * 0.5f, housing,
               Material::Plain, false);
        // Back plate (the black board with a yellow edge that frames the lights).
        mb.box(c + glm::vec3(-0.36f, -0.62f, kHeadD * 0.5f), c + glm::vec3(0.36f, 0.62f, kHeadD * 0.5f + 0.02f),
               glm::vec3(0.05f), Material::Plain, false);
        mb.box(c + glm::vec3(-0.38f, -0.64f, kHeadD * 0.5f + 0.02f), c + glm::vec3(0.38f, 0.64f, kHeadD * 0.5f + 0.03f),
               glm::vec3(0.75f, 0.62f, 0.12f), Material::Plain, false);
        for (int k = 0; k < 3; ++k) {
            const float y = c.y + (1.0f - float(k)) * 0.32f;
            const float z = c.z - kHeadD * 0.5f;
            // Dark lens (a flat disc facing the traffic).
            const size_t first = mb.vertexCount();
            mb.cylinder({0, 0, 0}, kLensR, 0.02f, glm::vec3(0.06f, 0.06f, 0.06f), Material::Plain, 16);
            mb.transformFrom(first, glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0)), {c.x, y, z - 0.005f});
            // Visor: a hood over the top of the lens.
            mb.box({c.x - kLensR - 0.03f, y + kLensR, z - 0.2f}, {c.x + kLensR + 0.03f, y + kLensR + 0.025f, z},
                   housing, Material::Plain, false);
        }
    }
    return std::move(mb.data());
}

void trafficLightColliders(const World& w, std::vector<redline::Bounds>& out)
{
    auto add = [&](glm::vec3 lo, glm::vec3 hi) {
        redline::Bounds b;
        b.include(lo);
        b.include(hi);
        out.push_back(b);
    };
    if (hanging(w)) {
        add({-0.19f, 0.0f, -0.19f}, {0.19f, 7.8f, 0.19f});
        return;
    }
    add({-0.2f, 0.0f, -0.2f}, {0.2f, 0.35f, 0.2f});     // the base
    add({-0.12f, 0.0f, -0.12f}, {0.12f, 6.5f, 0.12f});  // the pole
    const auto hs = heads(w);
    add({0.0f, 5.86f, -0.09f}, {hs[0].centre.x + 0.6f, 6.04f, 0.09f}); // the mast arm
    for (const Head& h : hs)
        add(h.centre - glm::vec3(0.38f, 0.64f, kHeadD * 0.5f + 0.2f), h.centre + glm::vec3(0.38f, 0.64f, kHeadD * 0.5f + 0.03f));
}

redline::MeshData buildTrafficLightLamps(const World& w, Signal colour)
{
    MeshBuilder mb;
    const int k = colour == Signal::Red ? 0 : colour == Signal::Yellow ? 1 : 2;
    if (hanging(w))
        return springfield::buildHangingSignalLamp(poleOffset(w), k);
    const glm::vec3 lit = colour == Signal::Red ? glm::vec3(1.0f, 0.12f, 0.06f)
                        : colour == Signal::Yellow ? glm::vec3(1.0f, 0.62f, 0.08f) : glm::vec3(0.15f, 1.0f, 0.55f);
    for (const Head& h : heads(w)) {
        const glm::vec3 c = h.centre;
        const float y = c.y + (1.0f - float(k)) * 0.32f;
        const float z = c.z - kHeadD * 0.5f - 0.03f;
        mb.ellipsoid({c.x, y, z}, glm::vec3(kLensR * 0.95f, kLensR * 0.95f, 0.025f), lit, Material::Emissive, 14, 6);
    }
    return std::move(mb.data());
}

glm::vec3 trafficLightGlowPoint(const World& w)
{
    if (hanging(w))
        return springfield::hangingSignalGlowPoint(poleOffset(w));
    glm::vec3 sum(0.0f);
    int n = 0;
    for (const Head& h : heads(w)) {
        sum += h.centre;
        ++n;
    }
    const glm::vec3 c = n > 0 ? sum / float(n) : glm::vec3(0.0f, 5.0f, 0.0f);
    return {c.x, c.y, c.z - kHeadD * 0.5f - 0.6f};
}

glm::vec3 trafficLightGlowColour(Signal colour)
{
    const glm::vec3 lit = colour == Signal::Red ? glm::vec3(1.0f, 0.08f, 0.03f)
                        : colour == Signal::Yellow ? glm::vec3(1.0f, 0.55f, 0.05f) : glm::vec3(0.1f, 1.0f, 0.5f);
    return lit * 7.0f;
}

} // namespace sandbox
