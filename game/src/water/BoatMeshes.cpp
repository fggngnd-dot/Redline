#include "water/BoatMeshes.h"

#include "water/Boats.h"

#include <redline/MeshBuilder.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace sandbox::water {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

// Four corners, wound so the face looks toward `outward`.
void face(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& colour, Material m,
          const glm::vec3& outward)
{
    const glm::vec3 n = glm::cross(b - a, c - a) + glm::cross(c - a, d - a);
    if (glm::dot(n, n) < 1e-12f)
        return;
    if (glm::dot(n, outward) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, colour, m);
}

// A round tube from a to b.
void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& colour, Material m, int seg = 10)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    const size_t first = mb.vertexCount();
    mb.cylinder(glm::vec3(0.0f), r, len, colour, m, seg, false, false);
    const glm::vec3 dir = d / len;
    const float c = glm::clamp(dir.y, -1.0f, 1.0f);
    glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), dir);
    const float al = glm::length(axis);
    const glm::quat q = al < 1e-6f ? (c > 0.0f ? glm::quat(1, 0, 0, 0) : glm::angleAxis(glm::pi<float>(), glm::vec3(1, 0, 0)))
                                   : glm::angleAxis(std::acos(c), axis / al);
    mb.transformFrom(first, glm::mat3_cast(q), a);
}

} // namespace

BoatMeshes boatMeshes(int model)
{
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    const HullModel& hull = boatHull(model);
    BoatMeshes out;
    MeshBuilder mb;

    const glm::vec3 white = d.hullColour, stripe = d.stripeColour, bottom = d.bottomColour, deck = d.deckColour;
    const glm::vec3 steel(0.78f, 0.79f, 0.80f), rubber(0.07f, 0.07f, 0.075f), navy(0.08f, 0.12f, 0.22f);
    const glm::vec3 upholstery(0.90f, 0.89f, 0.84f);

    // --- The hull's outside, in bands: antifouling below the waterline, the boot stripe, gelcoat above ---
    const float waterline = 0.47f, stripeTop = 0.60f;
    std::vector<float> levels = {-1.0f, 0.06f, 0.14f, 0.24f, 0.34f, waterline, stripeTop, 0.74f, 0.9f, 1.05f, 1.2f, 1.35f, 9.0f};
    const int stations = 48;
    struct Ring { std::vector<glm::vec3> pts; HullModel::Station st; };
    std::vector<Ring> rings(size_t(stations + 1));
    for (int i = 0; i <= stations; ++i) {
        const float t = float(i) / float(stations);
        Ring& r = rings[size_t(i)];
        r.st = hull.station(t);
        for (float lv : levels) {
            const float y = std::clamp(lv, r.st.keelY, r.st.sheerY);
            r.pts.push_back({HullModel::halfWidthAt(r.st, y), y, r.st.z});
        }
    }
    for (int i = 0; i < stations; ++i)
        for (size_t j = 0; j + 1 < levels.size(); ++j) {
            const glm::vec3 colour = levels[j] < waterline - 0.01f ? bottom : levels[j] < stripeTop - 0.01f ? stripe : white;
            const Material m = levels[j] < waterline - 0.01f ? Material::Plain : Material::Paint;
            for (float side : {-1.0f, 1.0f}) {
                const glm::vec3 s(side, 1.0f, 1.0f);
                const glm::vec3 a = rings[size_t(i)].pts[j] * s, b = rings[size_t(i)].pts[j + 1] * s;
                const glm::vec3 c = rings[size_t(i + 1)].pts[j + 1] * s, e = rings[size_t(i + 1)].pts[j] * s;
                const glm::vec3 mid = (a + b + c + e) * 0.25f;
                const float centreY = (rings[size_t(i)].st.keelY + rings[size_t(i)].st.sheerY) * 0.5f;
                face(mb, a, b, c, e, colour, m, glm::vec3(mid.x, mid.y - centreY, 0.0f) + glm::vec3(side * 0.01f, 0, 0));
            }
        }
    // The transom, outside and the splash well inside.
    {
        const Ring& r = rings[0];
        for (size_t j = 0; j + 1 < levels.size(); ++j) {
            const glm::vec3 colour = levels[j] < waterline - 0.01f ? bottom : levels[j] < stripeTop - 0.01f ? stripe : white;
            const glm::vec3 a = r.pts[j], b = r.pts[j + 1];
            face(mb, a * glm::vec3(-1, 1, 1), a, b, b * glm::vec3(-1, 1, 1), colour, Material::Paint, {0, 0, -1});
        }
    }

    // --- Inside: the liner from the cockpit sole up to the gunwale, the cap, the sole ---
    const float liner = 0.07f;
    auto inner = [&](const HullModel::Station& st, float y) { return std::max(HullModel::halfWidthAt(st, y) - liner, 0.0f); };
    for (int i = 0; i < stations; ++i) {
        const HullModel::Station &s0 = rings[size_t(i)].st, &s1 = rings[size_t(i + 1)].st;
        const float deck0 = d.deckY + std::max(s0.keelY + 0.35f - d.deckY, 0.0f);
        const float deck1 = d.deckY + std::max(s1.keelY + 0.35f - d.deckY, 0.0f);
        for (float side : {-1.0f, 1.0f}) {
            // Liner wall.
            const glm::vec3 a(side * inner(s0, deck0), deck0, s0.z), b(side * inner(s0, s0.sheerY), s0.sheerY, s0.z);
            const glm::vec3 c(side * inner(s1, s1.sheerY), s1.sheerY, s1.z), e(side * inner(s1, deck1), deck1, s1.z);
            face(mb, a, b, c, e, white * 0.97f, Material::Paint, {-side, 0, 0});
            // Gunwale cap.
            const glm::vec3 o0(side * s0.sheer, s0.sheerY, s0.z), o1(side * s1.sheer, s1.sheerY, s1.z);
            face(mb, b, o0, o1, c, white, Material::Paint, {0, 1, 0});
            // Rub rail: a dark rubber strip just under the cap.
            const glm::vec3 r0 = o0 + glm::vec3(side * 0.025f, -0.02f, 0.0f), r1 = o1 + glm::vec3(side * 0.025f, -0.02f, 0.0f);
            face(mb, r0 + glm::vec3(0, -0.07f, 0), r0, r1, r1 + glm::vec3(0, -0.07f, 0), rubber, Material::Plain, {side, 0, 0});
            face(mb, o0, r0, r1, o1, rubber, Material::Plain, {0, 1, 0});
        }
        // Non-skid sole.
        const glm::vec3 a(-inner(s0, deck0), deck0, s0.z), b(inner(s0, deck0), deck0, s0.z);
        const glm::vec3 c(inner(s1, deck1), deck1, s1.z), e(-inner(s1, deck1), deck1, s1.z);
        face(mb, a, b, c, e, deck, Material::Plain, {0, 1, 0});
    }
    // Inside of the transom (splash well wall), and the bow's last bit closed off.
    {
        const HullModel::Station& s0 = rings[0].st;
        const float z = s0.z + liner;
        face(mb, {-inner(s0, d.deckY), d.deckY, z}, {inner(s0, d.deckY), d.deckY, z}, {inner(s0, s0.sheerY), s0.sheerY, z},
             {-inner(s0, s0.sheerY), s0.sheerY, z}, white * 0.96f, Material::Paint, {0, 0, 1});
        face(mb, {-s0.sheer, s0.sheerY, s0.z}, {s0.sheer, s0.sheerY, s0.z}, {inner(s0, s0.sheerY), s0.sheerY, z},
             {-inner(s0, s0.sheerY), s0.sheerY, z}, white, Material::Paint, {0, 1, 0});
    }

    // --- Centre console, windscreen, wheel, leaning post ---
    const float y0 = d.deckY;
    const float cz0 = -0.15f, cz1 = 0.85f, cw = 0.58f;
    mb.box({-cw, y0, cz0}, {cw, y0 + 0.98f, cz1}, white, Material::Paint, true);
    // Dash: sloped panel toward the helm, black.
    face(mb, {-cw + 0.04f, y0 + 0.98f, cz0}, {cw - 0.04f, y0 + 0.98f, cz0}, {cw - 0.04f, y0 + 1.1f, cz0 + 0.35f},
         {-cw + 0.04f, y0 + 1.1f, cz0 + 0.35f}, glm::vec3(0.05f), Material::Plain, {0, 1, -1});
    mb.box({-cw, y0 + 0.98f, cz0 + 0.35f}, {cw, y0 + 1.12f, cz1}, white, Material::Paint, true);
    // Windscreen.
    face(mb, {-cw - 0.02f, y0 + 1.12f, cz1 - 0.05f}, {cw + 0.02f, y0 + 1.12f, cz1 - 0.05f}, {cw - 0.05f, y0 + 1.55f, cz1 - 0.35f},
         {-cw + 0.05f, y0 + 1.55f, cz1 - 0.35f}, glm::vec3(0.55f, 0.62f, 0.66f), Material::CarGlass, {0, 0.5f, 1});
    face(mb, {-cw - 0.02f, y0 + 1.12f, cz1 - 0.06f}, {cw + 0.02f, y0 + 1.12f, cz1 - 0.06f}, {cw - 0.05f, y0 + 1.55f, cz1 - 0.36f},
         {-cw + 0.05f, y0 + 1.55f, cz1 - 0.36f}, glm::vec3(0.55f, 0.62f, 0.66f), Material::CarGlass, {0, -0.5f, -1});
    tube(mb, {-cw - 0.02f, y0 + 1.12f, cz1 - 0.05f}, {-cw + 0.05f, y0 + 1.56f, cz1 - 0.35f}, 0.012f, steel, Material::Metal, 6);
    tube(mb, {cw + 0.02f, y0 + 1.12f, cz1 - 0.05f}, {cw - 0.05f, y0 + 1.56f, cz1 - 0.35f}, 0.012f, steel, Material::Metal, 6);
    tube(mb, {-cw + 0.05f, y0 + 1.56f, cz1 - 0.35f}, {cw - 0.05f, y0 + 1.56f, cz1 - 0.35f}, 0.012f, steel, Material::Metal, 6);
    // The wheel: a ring on a short stalk, tipped toward the helmsman.
    {
        const glm::vec3 hub(0.0f, y0 + 1.05f, cz0 + 0.12f);
        const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, 0.55f, -1.0f));
        const glm::vec3 u(1, 0, 0), v = glm::normalize(glm::cross(axis, u));
        const int n = 18;
        const float r = 0.19f;
        for (int k = 0; k < n; ++k) {
            const float a0 = glm::two_pi<float>() * float(k) / float(n), a1 = glm::two_pi<float>() * float(k + 1) / float(n);
            tube(mb, hub + (u * std::cos(a0) + v * std::sin(a0)) * r, hub + (u * std::cos(a1) + v * std::sin(a1)) * r, 0.014f,
                 glm::vec3(0.06f), Material::Plain, 6);
        }
        for (int k = 0; k < 3; ++k) {
            const float a = glm::two_pi<float>() * float(k) / 3.0f + 0.5f;
            tube(mb, hub, hub + (u * std::cos(a) + v * std::sin(a)) * r, 0.01f, steel, Material::Metal, 6);
        }
        tube(mb, hub, hub + axis * 0.1f, 0.03f, glm::vec3(0.05f), Material::Plain, 8);
    }
    // Throttle box with its lever, starboard side of the dash.
    mb.box({-cw + 0.06f, y0 + 1.0f, cz0 + 0.1f}, {-cw + 0.2f, y0 + 1.12f, cz0 + 0.28f}, glm::vec3(0.08f), Material::Plain, true);
    tube(mb, {-cw + 0.13f, y0 + 1.1f, cz0 + 0.18f}, {-cw + 0.13f, y0 + 1.3f, cz0 + 0.1f}, 0.012f, steel, Material::Metal, 6);
    // Leaning post with a bolster seat.
    {
        const float pz0 = -1.15f, pz1 = -0.6f;
        mb.box({-0.5f, y0, pz0}, {0.5f, y0 + 0.5f, pz1}, white, Material::Paint, true);
        mb.box({-0.52f, y0 + 0.5f, pz0 - 0.02f}, {0.52f, y0 + 0.62f, pz1 + 0.02f}, upholstery, Material::Plain, true);
        mb.box({-0.52f, y0 + 0.62f, pz0 - 0.02f}, {0.52f, y0 + 1.0f, pz0 + 0.12f}, upholstery, Material::Plain, true);
        // Cooler under the bolster's front: the lake's essential gear.
        mb.box({-0.32f, y0, pz1 + 0.02f}, {0.32f, y0 + 0.42f, pz1 + 0.4f}, {0.85f, 0.18f, 0.12f}, Material::Plain, true);
    }
    // T-top: four steel legs and a hard top.
    {
        const float topY = y0 + 2.12f;
        const glm::vec3 legs[4] = {{-0.55f, y0 + 1.0f, cz0 + 0.05f}, {0.55f, y0 + 1.0f, cz0 + 0.05f},
                                   {-0.55f, y0 + 1.0f, cz1 - 0.08f}, {0.55f, y0 + 1.0f, cz1 - 0.08f}};
        for (const glm::vec3& l : legs) {
            const glm::vec3 top(l.x * 1.15f, topY, l.z + (l.z > 0.3f ? 0.2f : -0.35f));
            tube(mb, l, top, 0.024f, steel, Material::Metal, 10);
        }
        mb.box({-0.85f, topY, cz0 - 0.65f}, {0.85f, topY + 0.09f, cz1 + 0.25f}, white, Material::Paint, false);
        mb.box({-0.86f, topY - 0.03f, cz0 - 0.66f}, {0.86f, topY, cz1 + 0.26f}, navy, Material::Plain, false);
        // Rod holders across the back of the top, rods standing in them.
        for (int k = 0; k < 4; ++k) {
            const float x = -0.6f + 0.4f * float(k);
            tube(mb, {x, topY + 0.09f, cz0 - 0.6f}, {x * 1.1f, topY + 0.25f, cz0 - 0.75f}, 0.02f, steel, Material::Metal, 6);
        }
    }
    // Bow rail on stanchions, along the foredeck.
    {
        std::vector<glm::vec3> port, stbd;
        for (int i = 0; i <= 10; ++i) {
            const float t = 0.55f + 0.42f * float(i) / 10.0f;
            const HullModel::Station st = hull.station(t);
            const float x = std::max(inner(st, st.sheerY) - 0.02f, 0.04f);
            port.push_back({x, st.sheerY + 0.62f, st.z});
            stbd.push_back({-x, st.sheerY + 0.62f, st.z});
            if (i % 3 == 0)
                for (float sx : {1.0f, -1.0f})
                    tube(mb, {sx * x, st.sheerY, st.z}, {sx * x, st.sheerY + 0.62f, st.z}, 0.014f, steel, Material::Metal, 8);
        }
        for (size_t i = 0; i + 1 < port.size(); ++i) {
            tube(mb, port[i], port[i + 1], 0.016f, steel, Material::Metal, 8);
            tube(mb, stbd[i], stbd[i + 1], 0.016f, steel, Material::Metal, 8);
        }
        tube(mb, port.back(), stbd.back(), 0.016f, steel, Material::Metal, 8);
        // Navigation lights: red to port (+X), green to starboard, on the bow.
        const HullModel::Station st = hull.station(0.93f);
        mb.box({0.06f, st.sheerY, st.z - 0.06f}, {0.14f, st.sheerY + 0.06f, st.z + 0.06f}, {1.0f, 0.1f, 0.08f}, Material::Emissive, true);
        mb.box({-0.14f, st.sheerY, st.z - 0.06f}, {-0.06f, st.sheerY + 0.06f, st.z + 0.06f}, {0.1f, 1.0f, 0.3f}, Material::Emissive, true);
        // Cleats on the gunwale, bow and quarters.
        for (float t : {0.9f, 0.08f})
            for (float sx : {1.0f, -1.0f}) {
                const HullModel::Station c = hull.station(t);
                const float x = sx * (c.sheer - 0.06f);
                mb.box({x - 0.025f, c.sheerY, c.z - 0.1f}, {x + 0.025f, c.sheerY + 0.05f, c.z + 0.1f}, steel, Material::Metal, true);
            }
    }
    out.hull = std::move(mb.data());

    // --- The outboard: cowling, midsection, gearcase, propeller (pivot at the transom bracket) ---
    MeshBuilder eb;
    {
        const HullModel::Station s0 = hull.station(0.0f);
        const glm::vec3 pivot(0.0f, s0.sheerY - 0.15f, s0.z - 0.12f);
        out.enginePivot = pivot;
        const glm::vec3 cowl(0.0f, s0.sheerY + 0.3f, s0.z - 0.42f);
        const glm::vec3 black(0.05f, 0.05f, 0.055f), grey(0.18f, 0.18f, 0.2f);
        eb.ellipsoid(cowl - pivot, {0.32f, 0.42f, 0.42f}, white, Material::Paint, 18, 12);
        eb.box(glm::vec3(-0.3f, -0.18f, -0.38f) + cowl - pivot, glm::vec3(0.3f, -0.05f, 0.32f) + cowl - pivot, black, Material::Plain, false);
        // Midsection and the bracket.
        eb.box(glm::vec3(-0.12f, d.propeller.y + 0.25f, cowl.z - 0.2f) - pivot, glm::vec3(0.12f, cowl.y - 0.2f, cowl.z + 0.18f) - pivot, black,
               Material::Plain, false);
        eb.box(glm::vec3(-0.18f, s0.sheerY - 0.5f, s0.z - 0.2f) - pivot, glm::vec3(0.18f, s0.sheerY - 0.05f, s0.z - 0.02f) - pivot, grey,
               Material::Plain, false);
        // Gearcase torpedo, skeg, anti-ventilation plate.
        const glm::vec3 prop = d.propeller - pivot;
        std::vector<LoftRing> torpedo;
        for (int k = 0; k <= 8; ++k) {
            const float u = float(k) / 8.0f;
            const float rr = 0.085f * std::sin(glm::pi<float>() * (0.08f + 0.84f * u));
            torpedo.push_back({prop + glm::vec3(0.0f, 0.0f, -0.05f + 0.5f * u), rr, rr, grey});
        }
        eb.loft(torpedo, {1, 0, 0}, {0, 1, 0}, 14, Material::Plain, true, true);
        eb.box(prop + glm::vec3(-0.015f, -0.28f, 0.05f), prop + glm::vec3(0.015f, -0.05f, 0.4f), grey, Material::Plain, false);
        eb.box(prop + glm::vec3(-0.2f, 0.2f, -0.05f), prop + glm::vec3(0.2f, 0.23f, 0.45f), grey, Material::Plain, false);
        // Three-blade stainless prop behind the torpedo.
        for (int k = 0; k < 3; ++k) {
            const float a = glm::two_pi<float>() * float(k) / 3.0f;
            const size_t first = eb.vertexCount();
            eb.box({-0.03f, 0.02f, -0.012f}, {0.03f, 0.2f, 0.012f}, steel, Material::Metal, false);
            const glm::mat3 r = glm::mat3_cast(glm::angleAxis(a, glm::vec3(0, 0, 1)) * glm::angleAxis(0.5f, glm::vec3(0, 1, 0)));
            eb.transformFrom(first, r, prop + glm::vec3(0.0f, 0.0f, -0.1f));
        }
    }
    out.engine = std::move(eb.data());
    return out;
}

} // namespace sandbox::water
