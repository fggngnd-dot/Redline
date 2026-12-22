#include "PeriodStreets.h"

#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

using redline::Material;
using redline::MeshBuilder;

bool streetcarRailsIn(int year) { return year != 0 && year >= kFirstStreetcarRails && year <= kLastStreetcar; }
bool trolleyWireIn(int year) { return year != 0 && year >= kFirstTrolleyWire && year <= kLastStreetcar; }
bool timberDocksIn(int year) { return year != 0 && year < 1885; }

bool streetcarLine(const World& world, bool alongX, int line)
{
    const WorldSettings& s = world.settings();
    if (s.town != Town::ShyTown || !streetcarRailsIn(s.year))
        return false;
    // About one street in three carried a line by the 1920s (the arterials every half
    // mile and many between); fewer horse-car lines in 1871, near the middle of town.
    const uint64_t h = hashOf(s.seed, alongX ? 0x5c41 : 0x5c42, legacyBlock(line));
    return h % (s.year < 1890 ? 6u : 3u) == 0;
}

namespace {

// A box along the street: from a0 to a1 along, c0..c1 across, y0..y1 up.
void along(MeshBuilder& mb, bool alongX, float centre, float a0, float a1, float c0, float c1, float y0, float y1,
           const glm::vec3& colour, Material m)
{
    if (alongX)
        mb.box({a0, y0, centre + c0}, {a1, y1, centre + c1}, colour, m, false);
    else
        mb.box({centre + c0, y0, a0}, {centre + c1, y1, a1}, colour, m, false);
}

glm::vec3 at(bool alongX, float centre, float a, float c, float y)
{
    return alongX ? glm::vec3(a, y, centre + c) : glm::vec3(centre + c, y, a);
}

} // namespace

void streetcarStreet(MeshBuilder& mb, const World& world, bool alongX, float centre, float a0, float a1, float y, bool poles,
                     uint64_t seed)
{
    const WorldSettings& s = world.settings();
    mb.texture = -1;
    // Standard gauge (1435 mm), track centres 3.4 m apart: the inside lane each way.
    const float gauge = 1.435f, half = gauge * 0.5f, tracks[2] = {-1.8f, 1.8f}; // track centres 3.6 m apart (room for the traffic officer's stand between)
    const glm::vec3 steel{0.36f, 0.35f, 0.34f}, groove{0.05f, 0.045f, 0.04f}, bed{0.26f, 0.25f, 0.24f};
    for (const float t : tracks) {
        // The paving the track was laid in: a darker band of setts or packed fill.
        if (s.year < 1880) // horse-car rails laid on plank ties in the dirt
            along(mb, alongX, centre, a0, a1, t - half - 0.45f, t + half + 0.45f, y - 0.004f, y + 0.002f, glm::vec3(0.30f, 0.24f, 0.17f),
                  Material::Plain);
        else { // granite setts between and beside the rails
            mb.texture = surfaces().setts;
            along(mb, alongX, centre, a0, a1, t - half - 0.5f, t + half + 0.5f, y - 0.004f, y + 0.003f,
                  mb.texture >= 0 ? glm::vec3(0.95f) : bed, Material::Plain);
            mb.texture = -1;
        }
        for (const float r : {t - half, t + half}) {
            along(mb, alongX, centre, a0, a1, r - 0.04f, r + 0.025f, y, y + 0.012f, steel, Material::Metal); // the head
            along(mb, alongX, centre, a0, a1, r - 0.075f, r - 0.04f, y, y + 0.006f, groove, Material::Plain); // its groove
        }
    }
    if (!trolleyWireIn(s.year))
        return;
    // The trolley wire 5.8 m up over each track (copper gone dark brown), hung every
    // ~35 m from a span wire between two steel poles at the kerbs.
    const float wireY = y + 5.8f;
    const glm::vec3 copper{0.12f, 0.08f, 0.05f}, wire{0.06f}, pole{0.10f, 0.12f, 0.11f};
    for (const float t : tracks)
        along(mb, alongX, centre, a0, a1, t - 0.006f, t + 0.006f, wireY - 0.006f, wireY + 0.006f, copper, Material::Metal);
    if (!poles)
        return;
    const float kerb = world.roadWidth() * 0.5f + 0.45f; // just inside the sidewalk
    const float len = a1 - a0;
    const int spans = std::max(1, int(std::round(len / 35.0f)));
    Random rng(seed);
    for (int i = 0; i < spans; ++i) {
        const float a = a0 + (float(i) + 0.5f) * len / float(spans) + rng.range(-1.5f, 1.5f);
        const float top = y + 7.4f;
        for (const float side : {-1.0f, 1.0f}) {
            const glm::vec3 b = at(alongX, centre, a, side * kerb, s.kerbHeight);
            // A tapered steel pole, slightly raked back against the pull of the span.
            mb.cylinder(b, 0.14f, 0.6f, pole, Material::Metal, 10);
            mb.cylinder(b + glm::vec3(0, 0.6f, 0), 0.1f, top - 0.6f - s.kerbHeight, pole, Material::Metal, 10);
            mb.cylinder(b + glm::vec3(0, top - s.kerbHeight, 0), 0.12f, 0.12f, pole * 0.8f, Material::Metal, 10); // its cap
        }
        // The span wire across, sagging to the trolley wires' hangers.
        const float sag = wireY + 0.3f;
        const glm::vec3 l = at(alongX, centre, a, -kerb, top - 0.4f), m0 = at(alongX, centre, a, tracks[0], sag),
                        m1 = at(alongX, centre, a, tracks[1], sag), r = at(alongX, centre, a, kerb, top - 0.4f);
        auto strand = [&](glm::vec3 p, glm::vec3 q) {
            // A sloped strand drawn as short level steps (a few centimetres each).
            const int n = std::max(1, int(glm::length(q - p) / 0.5f));
            for (int k = 0; k < n; ++k) {
                const glm::vec3 u = glm::mix(p, q, float(k) / float(n)), v = glm::mix(p, q, float(k + 1) / float(n));
                mb.box(glm::min(u, v) - glm::vec3(0.008f), glm::max(u, v) + glm::vec3(0.008f), wire, Material::Metal, false);
            }
        };
        strand(l, m0);
        strand(m0, m1);
        strand(m1, r);
        for (const glm::vec3& h : {m0, m1}) // the hangers down to the trolley wires
            mb.box(h - glm::vec3(0.02f, 0.3f, 0.02f), h + glm::vec3(0.02f, 0.0f, 0.02f), wire, Material::Metal, false);
    }
}

void hitchingPost(MeshBuilder& mb, const glm::vec3& base)
{
    mb.texture = -1;
    const glm::vec3 oak{0.30f, 0.22f, 0.14f}, iron{0.06f, 0.06f, 0.06f};
    std::vector<redline::LoftRing> post = {
        {base, 0.08f, 0.08f, oak}, {base + glm::vec3(0, 0.95f, 0), 0.065f, 0.065f, oak},
        {base + glm::vec3(0, 1.0f, 0), 0.085f, 0.085f, oak}, {base + glm::vec3(0, 1.08f, 0), 0.06f, 0.06f, oak},
        {base + glm::vec3(0, 1.16f, 0), 0.0f, 0.0f, oak}, // the turned knob on top
    };
    mb.loft(post, {1, 0, 0}, {0, 0, -1}, 8, Material::Plain, false, false);
    // The tie ring, a hand below the knob.
    std::vector<redline::LoftRing> ring;
    for (int i = 0; i <= 10; ++i) {
        const float a = float(i) / 10.0f * 6.2831853f;
        ring.push_back({base + glm::vec3(0.09f + 0.05f * std::cos(a), 0.85f - 0.05f * std::sin(a), 0.0f), 0.008f, 0.008f, iron});
    }
    mb.loft(ring, {0, 0, 1}, {0, 1, 0}, 4, Material::Metal, false, false);
}

void parkedWagon(MeshBuilder& mb, const glm::vec3& base, const glm::vec3& along, uint64_t seed)
{
    Random r(seed);
    mb.texture = -1;
    const size_t first = mb.vertexCount();
    // Built facing +Z, then turned to `along`.
    static const glm::vec3 kPaint[] = {{0.20f, 0.26f, 0.16f}, {0.42f, 0.12f, 0.08f}, {0.16f, 0.20f, 0.30f}, {0.34f, 0.27f, 0.18f}};
    const glm::vec3 body = kPaint[size_t(r.range(0, 3))] * r.range(0.8f, 1.05f), gear = glm::vec3(0.35f, 0.08f, 0.06f) * r.range(0.8f, 1.1f);
    const glm::vec3 wood{0.36f, 0.27f, 0.17f}, iron{0.07f};
    const float rf = 0.42f, rr = 0.56f, track = 0.78f; // front and rear wheel radii; half the track
    const float zf = 0.95f, zr = -1.05f, bedY = 0.95f;
    // The box bed and its plank sides.
    mb.box({-0.55f, bedY, -1.6f}, {0.55f, bedY + 0.06f, 1.35f}, body * 0.8f, Material::Plain);
    for (const float x : {-0.58f, 0.52f})
        mb.box({x, bedY + 0.06f, -1.6f}, {x + 0.06f, bedY + 0.5f, 1.35f}, body, Material::Plain);
    mb.box({-0.55f, bedY + 0.06f, 1.29f}, {0.55f, bedY + 0.62f, 1.35f}, body, Material::Plain); // front board, taller
    mb.box({-0.55f, bedY + 0.06f, -1.6f}, {0.55f, bedY + 0.45f, -1.54f}, body, Material::Plain); // tailgate
    mb.box({-0.5f, bedY + 0.62f, 1.05f}, {0.5f, bedY + 0.68f, 1.3f}, wood, Material::Plain);     // the seat board
    // Running gear: bolsters, the reach pole, axles.
    mb.box({-track, bedY - 0.12f, zr - 0.07f}, {track, bedY, zr + 0.07f}, gear, Material::Plain);
    mb.box({-track, bedY - 0.12f, zf - 0.07f}, {track, bedY, zf + 0.07f}, gear, Material::Plain);
    mb.box({-0.04f, bedY - 0.2f, zr}, {0.04f, bedY - 0.12f, zf}, gear, Material::Plain);
    mb.box({-track - 0.05f, rr - 0.04f, zr - 0.04f}, {track + 0.05f, rr + 0.04f, zr + 0.04f}, iron, Material::Metal);
    mb.box({-track - 0.05f, rf - 0.04f, zf - 0.04f}, {track + 0.05f, rf + 0.04f, zf + 0.04f}, iron, Material::Metal);
    // Wheels: an iron tyre on a wooden felloe, twelve spokes, a hub.
    auto wheel = [&](float x, float z, float rad) {
        const glm::vec3 c{x, rad, z};
        std::vector<redline::LoftRing> rim = {{c - glm::vec3(0.035f, 0, 0), rad, rad, iron}, {c + glm::vec3(0.035f, 0, 0), rad, rad, iron}};
        mb.loft(rim, {0, 1, 0}, {0, 0, 1}, 20, Material::Metal, false, false);
        std::vector<redline::LoftRing> felloe = {{c - glm::vec3(0.03f, 0, 0), rad - 0.015f, rad - 0.015f, gear},
                                                 {c + glm::vec3(0.03f, 0, 0), rad - 0.015f, rad - 0.015f, gear},
                                                 {c + glm::vec3(0.03f, 0, 0), rad - 0.07f, rad - 0.07f, gear},
                                                 {c - glm::vec3(0.03f, 0, 0), rad - 0.07f, rad - 0.07f, gear},
                                                 {c - glm::vec3(0.03f, 0, 0), rad - 0.015f, rad - 0.015f, gear}};
        mb.loft(felloe, {0, 1, 0}, {0, 0, 1}, 20, Material::Plain, false, false);
        for (int i = 0; i < 12; ++i) {
            const float a = float(i) / 12.0f * 6.2831853f;
            const glm::vec3 d{0.0f, std::cos(a), std::sin(a)}, n{0.0f, -std::sin(a), std::cos(a)};
            const glm::vec3 p0 = c + d * 0.08f, p1 = c + d * (rad - 0.06f);
            for (const float side : {-1.0f, 1.0f}) { // both faces of a flat spoke
                const glm::vec3 o{side * 0.012f, 0, 0};
                if (side > 0)
                    mb.quad(p0 + o - n * 0.02f, p1 + o - n * 0.015f, p1 + o + n * 0.015f, p0 + o + n * 0.02f, gear, Material::Plain);
                else
                    mb.quad(p0 + o + n * 0.02f, p1 + o + n * 0.015f, p1 + o - n * 0.015f, p0 + o - n * 0.02f, gear, Material::Plain);
            }
        }
        std::vector<redline::LoftRing> hub = {{c - glm::vec3(0.1f, 0, 0), 0.06f, 0.06f, gear}, {c + glm::vec3(0.1f, 0, 0), 0.09f, 0.09f, gear},
                                              {c + glm::vec3(0.14f, 0, 0), 0.05f, 0.05f, iron}};
        mb.loft(hub, {0, 1, 0}, {0, 0, 1}, 10, Material::Plain, true, true);
    };
    for (const float x : {-track, track}) {
        wheel(x, zr, rr);
        wheel(x, zf, rf);
    }
    // The shafts, resting on the ground ahead, the horse taken off to the livery.
    for (const float x : {-0.42f, 0.42f}) {
        const glm::vec3 a{x, rf, zf + 0.1f}, b{x * 1.15f, 0.04f, zf + 2.6f};
        const int n = 8;
        for (int k = 0; k < n; ++k) {
            const glm::vec3 u = glm::mix(a, b, float(k) / n), v = glm::mix(a, b, float(k + 1) / n);
            mb.box(glm::min(u, v) - glm::vec3(0.035f), glm::max(u, v) + glm::vec3(0.035f), wood, Material::Plain);
        }
    }
    // Sometimes a load: sacks or a couple of barrels.
    if (r.chance(0.6f)) {
        if (r.chance(0.5f))
            for (int i = 0; i < 4; ++i)
                mb.ellipsoid({r.range(-0.3f, 0.3f), bedY + 0.22f, r.range(-1.3f, 0.8f)}, {0.25f, 0.17f, 0.35f}, glm::vec3(0.62f, 0.55f, 0.42f),
                             Material::Plain, 10, 6);
        else
            for (const float z : {-1.0f, -0.3f})
                mb.cylinder({0.0f, bedY + 0.06f, z}, 0.28f, 0.8f, glm::vec3(0.40f, 0.28f, 0.17f), Material::Plain, 12);
    }
    const glm::vec3 fwd = glm::normalize(glm::vec3(along.x, 0.0f, along.z)), side{fwd.z, 0.0f, -fwd.x};
    mb.transformFrom(first, glm::mat3(side, glm::vec3(0, 1, 0), fwd), base);
}

void sidewalkGoods(MeshBuilder& mb, const glm::vec3& base, const glm::vec3& along, uint64_t seed, int year)
{
    Random r(seed);
    mb.texture = -1;
    const size_t first = mb.vertexCount();
    const glm::vec3 stave{0.42f, 0.3f, 0.18f}, hoop{0.08f, 0.08f, 0.08f}, pine{0.58f, 0.47f, 0.32f}, burlap{0.55f, 0.47f, 0.33f},
                    wicker{0.6f, 0.5f, 0.3f};
    // Built along +X (the wall's way) with the wall behind at +Z, then turned.
    auto barrel = [&](float x, float z, float tone) {
        const glm::vec3 c = stave * tone;
        const float h = 0.86f;
        std::vector<redline::LoftRing> rings = {{{x, 0.0f, z}, 0.25f, 0.25f, c}, {{x, h * 0.5f, z}, 0.3f, 0.3f, c}, {{x, h, z}, 0.25f, 0.25f, c}};
        mb.loft(rings, {1, 0, 0}, {0, 0, 1}, 14, Material::Plain, false, true);
        for (const float y : {0.1f, 0.3f, h - 0.3f, h - 0.1f}) { // the iron hoops
            const float rad = 0.25f + 0.05f * std::sin(y / h * 3.14159f) + 0.008f;
            mb.loft({{{x, y - 0.02f, z}, rad, rad, hoop}, {{x, y + 0.02f, z}, rad, rad, hoop}}, {1, 0, 0}, {0, 0, 1}, 14, Material::Metal, false, false);
        }
    };
    auto crate = [&](float x, float y, float z, float w, float h, float d) {
        const glm::vec3 c = pine * r.range(0.7f, 1.05f);
        mb.box({x - w, y, z - d}, {x + w, y + h, z + d}, c, Material::Plain);
        for (const float s : {-1.0f, 1.0f}) // the battens across its face
            mb.box({x - w - 0.01f, y + h * 0.5f - 0.03f, z + s * d - 0.012f}, {x + w + 0.01f, y + h * 0.5f + 0.03f, z + s * d + 0.012f}, c * 0.7f,
                   Material::Plain);
    };
    auto sack = [&](float x, float y, float z) {
        mb.ellipsoid({x, y + 0.22f, z}, {0.3f, 0.22f, 0.22f}, burlap * r.range(0.8f, 1.05f), Material::Plain, 10, 7);
    };
    const int kind = int(r.range(0.0f, year < 1900 ? 4.0f : 5.0f));
    switch (kind) {
    case 0: // barrels in a row, one stood on another now and then
        for (int i = 0, n = int(r.range(2.0f, 5.0f)); i < n; ++i)
            barrel(float(i) * 0.62f, 0.0f, r.range(0.75f, 1.05f));
        break;
    case 1: { // a stack of crates
        float x = 0.0f;
        for (int i = 0, n = int(r.range(2.0f, 5.0f)); i < n; ++i) {
            const float w = r.range(0.25f, 0.4f), h = r.range(0.3f, 0.5f), d = r.range(0.2f, 0.32f);
            crate(x, 0.0f, 0.0f, w, h, d);
            if (r.chance(0.5f))
                crate(x + r.range(-0.05f, 0.05f), h, 0.0f, w * 0.9f, h * 0.9f, d * 0.9f);
            x += w * 2.0f + 0.06f;
        }
        break;
    }
    case 2: // sacks of flour, grain or coffee piled against the wall
        for (int i = 0, n = int(r.range(3.0f, 7.0f)); i < n; ++i)
            sack(float(i % 3) * 0.5f, float(i / 3) * 0.35f, r.range(-0.05f, 0.05f));
        break;
    case 3: // a grocer's front: crates of produce tilted on trestles, baskets beside them
        mb.box({-0.1f, 0.0f, -0.35f}, {1.9f, 0.7f, 0.35f}, pine * 0.6f, Material::Plain);
        for (int i = 0; i < 3; ++i) {
            static const glm::vec3 produce[] = {{0.6f, 0.12f, 0.08f}, {0.3f, 0.45f, 0.12f}, {0.75f, 0.5f, 0.1f}, {0.45f, 0.3f, 0.15f}};
            const glm::vec3 c = produce[size_t(r.range(0.0f, 3.99f))];
            mb.box({float(i) * 0.64f, 0.7f, -0.3f}, {float(i) * 0.64f + 0.58f, 0.86f, 0.3f}, pine, Material::Plain);
            for (int k = 0; k < 6; ++k) // the fruit heaped in it
                mb.ellipsoid({float(i) * 0.64f + 0.1f + float(k % 3) * 0.18f, 0.9f, -0.15f + float(k / 3) * 0.3f}, glm::vec3(0.1f), c * r.range(0.8f, 1.1f),
                             Material::Plain, 6, 4);
        }
        mb.cylinder({2.3f, 0.0f, 0.0f}, 0.26f, 0.45f, wicker, Material::Plain, 12);
        break;
    default: { // 1920s: a newsstand, the day's papers in rows under stones, a board with the headline bill
        const glm::vec3 green{0.13f, 0.22f, 0.14f}, paper{0.82f, 0.8f, 0.74f};
        mb.box({0.0f, 0.0f, -0.4f}, {1.4f, 0.9f, 0.4f}, green, Material::Plain);
        mb.box({-0.05f, 0.9f, -0.45f}, {1.45f, 0.95f, 0.45f}, green * 0.8f, Material::Plain);
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 2; ++k) {
                mb.box({0.05f + float(i) * 0.34f, 0.95f, -0.38f + float(k) * 0.4f}, {0.35f + float(i) * 0.34f, 0.99f + r.range(0.0f, 0.04f), -0.02f + float(k) * 0.4f},
                       paper * r.range(0.9f, 1.02f), Material::Plain);
                mb.box({0.15f + float(i) * 0.34f, 1.0f, -0.25f + float(k) * 0.4f}, {0.22f + float(i) * 0.34f, 1.06f, -0.18f + float(k) * 0.4f},
                       glm::vec3(0.4f, 0.38f, 0.35f), Material::Plain); // the stone on the pile
            }
        mb.box({1.5f, 0.0f, -0.05f}, {2.15f, 1.0f, 0.0f}, paper * 0.95f, Material::Plain); // the bill board
        mb.box({1.48f, 0.0f, 0.0f}, {2.17f, 1.03f, 0.03f}, green, Material::Plain);
        break;
    }
    }
    const glm::vec3 x = along, z = glm::cross(along, glm::vec3(0, 1, 0)); // (+Z to the wall, a right-handed turn)
    mb.transformFrom(first, glm::mat3(x, glm::vec3(0, 1, 0), z), base);
}

} // namespace sandbox
