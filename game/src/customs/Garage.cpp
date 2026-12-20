#include "customs/Garage.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "Signs.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::customs {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

namespace {

constexpr float kWall = 0.3f;
constexpr float kParapet = 0.7f;

const glm::vec3 kBlock{0.56f, 0.55f, 0.53f};     // painted block, charcoal-grey
const glm::vec3 kBand{0.08f, 0.08f, 0.09f};      // the black fascia
const glm::vec3 kRed{0.80f, 0.07f, 0.06f};       // Redline red
const glm::vec3 kInside{0.6f, 0.6f, 0.58f};     // white-painted block inside
const glm::vec3 kEpoxy{0.3f, 0.31f, 0.32f};      // the bays' grey epoxy floor
const glm::vec3 kConcrete{0.62f, 0.61f, 0.58f};
const glm::vec3 kYellow{0.93f, 0.76f, 0.08f};
const glm::vec3 kSteel{0.55f, 0.57f, 0.58f};
const glm::vec3 kDark{0.07f, 0.07f, 0.08f};
const glm::vec3 kRubber{0.05f, 0.05f, 0.055f};

struct Builder : MeshBuilder {
    void box(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, Material m) { MeshBuilder::box(a, b, c, m, false); }
};

void metal(MeshBuilder& mb, size_t first, float rough)
{
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i)
        v[i].uv = {rough, 0.0f};
}

// A tyre lying flat or standing (axis along `axis`): a fat cylinder with a darker tread band.
void tyre(Builder& mb, const glm::vec3& c, float r, float w, bool standing)
{
    if (!standing) {
        mb.cylinder(c, r, w, kRubber, Material::Plain, 16);
        mb.cylinder(c + glm::vec3(0.0f, w - 0.002f, 0.0f), r * 0.62f, 0.004f, kRubber * 0.5f, Material::Plain, 14);
        return;
    }
    // Standing tyres on the rack: a short cylinder turned on its side (built along y, swapped to x).
    const size_t first = mb.vertexCount();
    mb.cylinder({0.0f, -w * 0.5f, 0.0f}, r, w, kRubber, Material::Plain, 16);
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i) {
        v[i].position = c + glm::vec3(v[i].position.y, v[i].position.x, v[i].position.z);
        v[i].normal = glm::vec3(v[i].normal.y, v[i].normal.x, v[i].normal.z);
    }
}

} // namespace

glm::mat3 garageRotation(const ModShopSite& site) { return glm::mat3_cast(glm::angleAxis(site.yaw, glm::vec3(0, 1, 0))); }

glm::vec3 garageToWorld(const World& world, const ModShopSite& site, const glm::vec3& local)
{
    return glm::vec3(site.centre.x, world.settings().kerbHeight, site.centre.y) + garageRotation(site) * local;
}

glm::vec3 worldToGarage(const World& world, const ModShopSite& site, const glm::vec3& p)
{
    return glm::transpose(garageRotation(site)) * (p - glm::vec3(site.centre.x, world.settings().kerbHeight, site.centre.y));
}

bool onGarageLot(const World& world, const ModShopSite& site, const glm::vec3& p, float margin)
{
    const glm::vec3 l = worldToGarage(world, site, p);
    return std::abs(l.x) < site.half.x + margin && std::abs(l.z) < site.half.y + margin && l.y > -3.0f && l.y < 12.0f;
}

GarageLayout garageLayout(const ModShopSite& site)
{
    GarageLayout g;
    g.half = site.half;
    const float W = std::clamp(site.half.x * 2.0f - 3.0f, 18.0f, 27.0f);
    const float D = std::clamp(site.half.y * 2.0f - 11.0f, 12.0f, 16.0f);
    const float x0 = -site.half.x + 1.5f, z0 = -site.half.y + 1.0f;
    g.shellMin = {x0, 0.0f, z0};
    g.shellMax = {x0 + W, GarageLayout::kHeight, z0 + D};
    g.officeX1 = x0 + 5.5f;
    const float bx0 = g.officeX1 + 0.2f, bx1 = g.shellMax.x - kWall;
    const int n = bx1 - bx0 >= 19.0f ? 3 : 2;
    const float bw = (bx1 - bx0) / float(n);
    for (int i = 0; i < n; ++i) {
        GarageBay b;
        b.x0 = bx0 + bw * float(i);
        b.x1 = b.x0 + bw;
        b.doorX = (b.x0 + b.x1) * 0.5f;
        b.car = {b.doorX, 0.05f, z0 + D * 0.5f + 0.4f};
        b.apron = {b.doorX, 0.03f, g.shellMax.z + 4.5f};
        g.bays.push_back(b);
    }
    const float officeMid = (x0 + kWall + g.officeX1) * 0.5f;
    g.counter = {officeMid, 0.05f, z0 + D * 0.42f + 1.0f};
    g.officeDoor = {officeMid + 0.6f, 0.0f, g.shellMax.z};
    g.sign = {-site.half.x + 1.0f, 0.0f, site.half.y - 1.0f};
    return g;
}

void garageColliders(const ModShopSite& site, std::vector<Bounds>& out)
{
    const GarageLayout g = garageLayout(site);
    auto box = [&](glm::vec3 a, glm::vec3 b) { out.push_back({a, b}); };
    const glm::vec3 s0 = g.shellMin, s1 = g.shellMax;
    const float top = GarageLayout::kHeight + kParapet;
    box({s0.x, 0.0f, s0.z}, {s1.x, top, s0.z + kWall});            // back
    box({s0.x, 0.0f, s0.z}, {s0.x + kWall, top, s1.z});            // left (office side)
    box({s1.x - kWall, 0.0f, s0.z}, {s1.x, top, s1.z});            // right
    box({s0.x, GarageLayout::kHeight - 0.4f, s0.z}, {s1.x, top, s1.z}); // roof
    // Front: the office's glass front with its door, then piers between the bay doors.
    const float od = g.officeDoor.x;
    box({s0.x, 0.0f, s1.z - kWall}, {od - 0.5f, top, s1.z});
    box({od + 0.5f, 0.0f, s1.z - kWall}, {g.officeX1 + 0.2f, top, s1.z});
    box({od - 0.5f, 2.13f, s1.z - kWall}, {od + 0.5f, top, s1.z});
    float x = g.officeX1 + 0.2f;
    for (const GarageBay& b : g.bays) {
        const float d0 = b.doorX - GarageLayout::kDoorW * 0.5f, d1 = b.doorX + GarageLayout::kDoorW * 0.5f;
        box({x, 0.0f, s1.z - kWall}, {d0, top, s1.z});
        box({d0, GarageLayout::kDoorH, s1.z - kWall}, {d1, top, s1.z});
        x = d1;
    }
    box({x, 0.0f, s1.z - kWall}, {s1.x, top, s1.z});
    // The office's back wall to the bays, a door through it at the back.
    box({g.officeX1, 0.0f, s0.z + 1.6f}, {g.officeX1 + 0.2f, GarageLayout::kHeight, s1.z});
    // The parts counter.
    box({s0.x + kWall, 0.0f, g.counter.z - 1.6f}, {g.officeX1 - 1.0f, 1.0f, g.counter.z - 0.9f});
    for (const GarageBay& b : g.bays) {
        // Lift columns, and the benches and chests along the back wall.
        for (int s = -1; s <= 1; s += 2) {
            const glm::vec3 c{b.doorX + float(s) * 1.7f, 0.0f, b.car.z};
            box(c - glm::vec3(0.2f, 0.0f, 0.25f), c + glm::vec3(0.2f, 3.7f, 0.25f));
        }
        box({b.x0 + 0.4f, 0.0f, s0.z + kWall}, {b.x1 - 0.4f, 1.0f, s0.z + kWall + 0.75f});
    }
    // The pole sign.
    box(g.sign - glm::vec3(0.2f, 0.0f, 0.2f), g.sign + glm::vec3(0.2f, 7.0f, 0.2f));
}

MeshData buildDoorCurtain()
{
    Builder mb;
    const float w = GarageLayout::kDoorW * 0.5f + 0.08f;
    // Steel slats, 3 in tall, ribbed: alternating light and shadowed bands.
    for (int i = 0; i < 13; ++i) {
        const float y0 = float(i) / 13.0f, y1 = float(i + 1) / 13.0f;
        mb.box({-w, y0, -0.03f - (i % 2) * 0.006f}, {w, y1, 0.0f}, i % 2 ? glm::vec3(0.70f, 0.71f, 0.72f) : glm::vec3(0.62f, 0.63f, 0.64f), Material::Plain);
    }
    // The bottom bar with its rubber seal, and a handle.
    mb.box({-w, 0.0f, -0.05f}, {w, 0.05f, 0.02f}, kSteel * 0.7f, Material::Plain);
    mb.box({-0.12f, 0.08f, 0.0f}, {0.12f, 0.12f, 0.04f}, kDark, Material::Plain);
    return mb.data();
}

MeshData buildLiftArms()
{
    Builder mb;
    // Two carriages (one per column) and two swing arms each, reaching in under the car.
    for (int s = -1; s <= 1; s += 2) {
        const float x = float(s) * 1.7f;
        mb.box({x - 0.16f, 0.0f, -0.18f}, {x + 0.16f, 0.45f, 0.18f}, kRed * 0.85f, Material::Plain);
        for (int e = -1; e <= 1; e += 2) {
            const glm::vec3 a{x - float(s) * 0.1f, 0.06f, float(e) * 0.12f};
            const glm::vec3 b{x - float(s) * 1.05f, 0.06f, float(e) * 1.15f};
            const glm::vec3 d = b - a;
            const float len = glm::length(glm::vec2(d.x, d.z));
            const glm::vec3 side = glm::normalize(glm::vec3(-d.z, 0.0f, d.x)) * 0.06f;
            const glm::vec3 lo{0.0f, -0.04f, 0.0f}, hi{0.0f, 0.04f, 0.0f};
            mb.quad(a + side + hi, b + side + hi, b - side + hi, a - side + hi, kSteel * 0.6f, Material::Plain);
            mb.quad(a - side + lo, b - side + lo, b + side + lo, a + side + lo, kSteel * 0.5f, Material::Plain);
            mb.quad(a + side + lo, b + side + lo, b + side + hi, a + side + hi, kSteel * 0.55f, Material::Plain);
            mb.quad(a - side + hi, b - side + hi, b - side + lo, a - side + lo, kSteel * 0.55f, Material::Plain);
            (void)len;
            // The rubber pad on its screw-up stem at the end.
            mb.cylinder(b + glm::vec3(0.0f, 0.04f, 0.0f), 0.04f, 0.1f, kSteel, Material::Plain, 8);
            mb.cylinder(b + glm::vec3(0.0f, 0.14f, 0.0f), 0.08f, 0.03f, kRubber * 3.0f, Material::Plain, 10);
        }
    }
    return mb.data();
}

MeshData buildGarage(const ModShopSite& site, const GarageLayout& g, GaragePart part)
{
    Builder mb;
    Random rng(hashOf(std::hash<std::string>{}(site.name), 0xC057));
    const glm::vec3 s0 = g.shellMin, s1 = g.shellMax;
    const float H = GarageLayout::kHeight, top = H + kParapet;
    const glm::vec2 hf = g.half;

    if (part == GaragePart::Lights) {
        // 4 ft LED strip fixtures over each bay, in two rows either side of the lift.
        for (const GarageBay& b : g.bays)
            for (int s = -1; s <= 1; s += 2)
                for (float z = s0.z + 1.5f; z < s1.z - 1.0f; z += 2.6f) {
                    const float x = b.doorX + float(s) * 1.9f;
                    mb.box({x - 0.06f, H - 0.72f, z - 0.6f}, {x + 0.06f, H - 0.7f, z + 0.6f}, {1.0f, 0.99f, 0.95f}, Material::Emissive);
                }
        // The office's 2x2 ceiling panels.
        for (float x = s0.x + 1.4f; x < g.officeX1 - 0.6f; x += 1.8f)
            for (float z = s0.z + 1.4f; z < s1.z - 0.8f; z += 1.8f)
                mb.box({x - 0.3f, 2.99f, z - 0.3f}, {x + 0.3f, 3.0f, z + 0.3f}, {1.0f, 0.98f, 0.92f}, Material::Emissive);
        // Wall packs over each door, lighting the apron.
        for (const GarageBay& b : g.bays)
            mb.box({b.doorX - 0.18f, GarageLayout::kDoorH + 0.45f, s1.z + 0.02f}, {b.doorX + 0.18f, GarageLayout::kDoorH + 0.62f, s1.z + 0.2f},
                   {1.0f, 0.95f, 0.85f}, Material::Emissive);
        // A red neon tube along the fascia's foot, the whole width.
        mb.box({s0.x + 0.3f, H - 0.43f, s1.z + 0.1f}, {s1.x - 0.3f, H - 0.41f, s1.z + 0.12f}, {0.55f, 0.04f, 0.03f}, Material::Emissive);
        // OPEN in the office window.
        const float ox = (s0.x + g.officeDoor.x - 0.5f) * 0.5f;
        mb.box({ox - 0.4f, 1.55f, s1.z - kWall - 0.04f}, {ox + 0.4f, 1.85f, s1.z - kWall - 0.02f}, {1.0f, 0.1f, 0.08f}, Material::Emissive);
        return mb.data();
    }

    // The plot: concrete apron, darker where cars stand, painted bay lines, oil stains.
    mb.box({-hf.x, -0.05f, -hf.y}, {hf.x, 0.03f, hf.y}, kConcrete, Material::Concrete);
    for (float x = -hf.x + 4.0f; x < hf.x; x += 4.0f)
        mb.box({x - 0.012f, 0.03f, -hf.y}, {x + 0.012f, 0.032f, hf.y}, kConcrete * 0.6f, Material::Plain);
    for (const GarageBay& b : g.bays) {
        for (int s = -1; s <= 1; s += 2)
            mb.box({b.doorX + float(s) * 1.95f - 0.05f, 0.03f, s1.z + 0.3f}, {b.doorX + float(s) * 1.95f + 0.05f, 0.035f, s1.z + 7.0f}, kYellow,
                   Material::Plain);
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 c{b.doorX + rng.range(-0.8f, 0.8f), 0.031f, s1.z + rng.range(1.5f, 6.5f)};
            const float r = rng.range(0.15f, 0.45f);
            mb.cylinder(c, r, 0.002f, kConcrete * 0.35f, Material::Plain, 12);
        }
    }
    // Customer parking along the office side, three stalls.
    for (int k = 0; k <= 3; ++k) {
        const float x = s0.x + float(k) * 2.75f;
        mb.box({x - 0.05f, 0.03f, s1.z + 1.5f}, {x + 0.05f, 0.035f, s1.z + 6.5f}, {0.92f, 0.92f, 0.9f}, Material::Plain);
    }
    // Inside: epoxy in the bays (yellow lines between them and round each lift), tile in the office.
    mb.box({g.officeX1 + 0.2f, 0.03f, s0.z + kWall}, {s1.x - kWall, 0.05f, s1.z - kWall}, kEpoxy, Material::Plain);
    for (size_t i = 0; i + 1 < g.bays.size(); ++i)
        mb.box({g.bays[i].x1 - 0.05f, 0.05f, s0.z + kWall}, {g.bays[i].x1 + 0.05f, 0.052f, s1.z - kWall}, kYellow, Material::Plain);
    for (float x = s0.x + kWall; x < g.officeX1 - 0.01f; x += 0.6f)
        for (float z = s0.z + kWall; z < s1.z - kWall - 0.01f; z += 0.6f) {
            const bool dark = (int((x - s0.x) / 0.6f) + int((z - s0.z) / 0.6f)) % 2 == 1;
            mb.box({x, 0.03f, z}, {std::min(x + 0.6f, g.officeX1), 0.05f, std::min(z + 0.6f, s1.z - kWall)},
                   dark ? glm::vec3(0.22f, 0.22f, 0.23f) : glm::vec3(0.62f, 0.62f, 0.6f), Material::Plain);
        }

    // Walls: painted block outside with a black band and a red stripe at the top; white inside.
    mb.box({s0.x, 0.0f, s0.z}, {s1.x, top, s0.z + kWall - 0.05f}, kBlock, Material::Plain);
    mb.box({s0.x, 0.0f, s0.z}, {s0.x + kWall - 0.05f, top, s1.z}, kBlock, Material::Plain);
    mb.box({s1.x - kWall + 0.05f, 0.0f, s0.z}, {s1.x, top, s1.z}, kBlock, Material::Plain);
    mb.box({s0.x + kWall - 0.05f, 0.05f, s0.z + kWall - 0.05f}, {s1.x - kWall + 0.05f, H, s0.z + kWall}, kInside, Material::Plain);
    mb.box({s0.x + kWall - 0.05f, 0.05f, s0.z + kWall}, {s0.x + kWall, H, s1.z - kWall}, kInside, Material::Plain);
    mb.box({s1.x - kWall, 0.05f, s0.z + kWall}, {s1.x - kWall + 0.05f, H, s1.z - kWall}, kInside, Material::Plain);
    // Front wall: piers between the openings, headers over them, the office's storefront.
    const float od = g.officeDoor.x;
    auto front = [&](float x0, float x1, float y0, float y1) {
        mb.box({x0, y0, s1.z - kWall}, {x1, y1, s1.z}, kBlock, Material::Plain);
    };
    front(s0.x, s0.x + 0.4f, 0.0f, top);
    front(g.officeX1 - 0.2f, g.officeX1 + 0.4f, 0.0f, top);
    front(s0.x, g.officeX1 + 0.4f, 3.0f, top);
    front(s0.x + 0.4f, od - 0.5f, 0.0f, 0.5f);
    front(od + 0.5f, g.officeX1 - 0.2f, 0.0f, 0.5f);
    front(od - 0.5f, od + 0.5f, 2.13f, 3.0f);
    float px = g.officeX1 + 0.4f;
    for (const GarageBay& b : g.bays) {
        const float d0 = b.doorX - GarageLayout::kDoorW * 0.5f, d1 = b.doorX + GarageLayout::kDoorW * 0.5f;
        front(px, d0, 0.0f, top);
        front(d0, d1, GarageLayout::kDoorH, top);
        // The door's steel jamb guides and the coil box over the opening (inside).
        for (float x : {d0, d1 - 0.08f})
            mb.box({x, 0.0f, s1.z - kWall - 0.12f}, {x + 0.08f, GarageLayout::kDoorH + 0.1f, s1.z - kWall}, kSteel * 0.7f, Material::Plain);
        mb.box({d0 - 0.1f, GarageLayout::kDoorH, s1.z - kWall - 0.55f}, {d1 + 0.1f, GarageLayout::kDoorH + 0.55f, s1.z - kWall}, kSteel * 0.8f,
               Material::Plain);
        // Yellow bollards guarding the jambs.
        for (float x : {d0 - 0.25f, d1 + 0.25f})
            mb.cylinder({x, 0.0f, s1.z + 0.35f}, 0.11f, 1.1f, kYellow, Material::Plain, 12);
        px = d1;
    }
    front(px, s1.x, 0.0f, top);
    // The fascia band and red stripe round the parapet, the sign over the doors.
    mb.box({s0.x - 0.05f, H - 0.4f, s1.z}, {s1.x + 0.05f, top, s1.z + 0.08f}, kBand, Material::Plain);
    mb.box({s0.x - 0.06f, top - 0.22f, s1.z + 0.08f}, {s1.x + 0.06f, top - 0.12f, s1.z + 0.09f}, kRed, Material::Plain);
    if (const SignRef* sg = signNamed("Redline Customs"))
        wallSign(mb, {(g.officeX1 + s1.x) * 0.5f, H + 0.05f, s1.z + 0.1f}, {0.0f, 0.0f, 1.0f}, 0.95f, *sg, s1.x - g.officeX1 - 1.0f);
    // The office storefront: aluminium frame, dark glass (opaque here: the office is lit inside).
    {
        const size_t first = mb.vertexCount();
        for (float x : {s0.x + 0.4f, od - 0.55f, od + 0.5f, g.officeX1 - 0.25f})
            mb.box({x, 0.5f, s1.z - 0.2f}, {x + 0.05f, 3.0f, s1.z - 0.1f}, kSteel, Material::Metal);
        mb.box({s0.x + 0.4f, 2.13f, s1.z - 0.2f}, {g.officeX1 - 0.2f, 2.19f, s1.z - 0.1f}, kSteel, Material::Metal);
        metal(mb, first, 0.35f);
        mb.box({s0.x + 0.45f, 0.5f, s1.z - 0.16f}, {od - 0.55f, 2.95f, s1.z - 0.14f}, {0.05f, 0.065f, 0.075f}, Material::Metal);
        mb.box({od + 0.55f, 0.5f, s1.z - 0.16f}, {g.officeX1 - 0.25f, 2.95f, s1.z - 0.14f}, {0.05f, 0.065f, 0.075f}, Material::Metal);
        mb.box({od - 0.45f, 0.02f, s1.z - 0.16f}, {od + 0.45f, 2.1f, s1.z - 0.14f}, {0.05f, 0.065f, 0.075f}, Material::Metal);
    }
    // Roof deck, and the office's drop ceiling under it.
    mb.box({s0.x, H - 0.4f, s0.z}, {s1.x, H, s1.z}, kBlock * 0.7f, Material::Plain);
    mb.box({s0.x + kWall, 3.0f, s0.z + kWall}, {g.officeX1, 3.02f, s1.z - kWall}, {0.86f, 0.86f, 0.84f}, Material::Plain);
    // Steel joists across the bays under the deck.
    for (float x = g.officeX1 + 1.0f; x < s1.x - 0.5f; x += 1.8f)
        mb.box({x - 0.04f, H - 0.75f, s0.z + kWall}, {x + 0.04f, H - 0.4f, s1.z - kWall}, kSteel * 0.75f, Material::Plain);
    // The wall between the office and the bays (a doorway at the back), with a window into the shop.
    mb.box({g.officeX1, 0.05f, s0.z + 1.6f}, {g.officeX1 + 0.2f, H - 0.4f, s1.z - kWall}, kInside, Material::Plain);
    mb.box({g.officeX1 - 0.01f, 1.1f, s0.z + 4.0f}, {g.officeX1 + 0.21f, 2.2f, s0.z + 6.5f}, {0.05f, 0.065f, 0.075f}, Material::Metal);

    // The office: the parts counter (laminate top, a screen and a card reader), waiting chairs,
    // a rack of oil and wiper blades, a wheel-catalogue poster.
    {
        const float cz0 = g.counter.z - 1.6f, cz1 = g.counter.z - 0.9f, cx0 = s0.x + kWall, cx1 = g.officeX1 - 1.0f;
        mb.box({cx0, 0.05f, cz0}, {cx1, 0.95f, cz1}, {0.18f, 0.18f, 0.2f}, Material::Plain);
        mb.box({cx0, 0.95f, cz0 - 0.03f}, {cx1 + 0.03f, 1.0f, cz1 + 0.05f}, {0.78f, 0.76f, 0.72f}, Material::Plain);
        mb.box({cx0, 0.05f, cz1}, {cx1, 0.15f, cz1 + 0.02f}, kRed, Material::Plain);
        const float sx = (cx0 + cx1) * 0.5f;
        mb.box({sx - 0.25f, 1.0f, cz0 + 0.2f}, {sx + 0.25f, 1.38f, cz0 + 0.24f}, kDark, Material::Plain);
        mb.box({sx - 0.22f, 1.03f, cz0 + 0.241f}, {sx + 0.22f, 1.35f, cz0 + 0.243f}, {0.25f, 0.45f, 0.6f}, Material::Emissive);
        mb.box({sx + 0.5f, 1.0f, cz1 - 0.2f}, {sx + 0.6f, 1.12f, cz1 - 0.12f}, kDark, Material::Plain);
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 c{s0.x + 0.9f + float(k) * 0.6f, 0.05f, s1.z - 1.2f};
            mb.box(c + glm::vec3(-0.24f, 0.42f, -0.22f), c + glm::vec3(0.24f, 0.47f, 0.22f), kDark, Material::Plain);
            mb.box(c + glm::vec3(-0.24f, 0.47f, -0.24f), c + glm::vec3(0.24f, 0.9f, -0.2f), kDark, Material::Plain);
            for (int l = 0; l < 4; ++l)
                mb.box(c + glm::vec3(l % 2 ? 0.2f : -0.22f, 0.0f, l / 2 ? 0.16f : -0.2f), c + glm::vec3(l % 2 ? 0.22f : -0.2f, 0.42f, l / 2 ? 0.18f : -0.18f),
                       kSteel, Material::Plain);
        }
        const glm::vec3 rack{s0.x + kWall + 0.25f, 0.05f, s0.z + 2.4f};
        mb.box(rack, rack + glm::vec3(0.4f, 1.9f, 1.8f), kSteel * 0.6f, Material::Plain);
        for (int sh = 0; sh < 4; ++sh)
            for (int k = 0; k < 9; ++k)
                mb.box(rack + glm::vec3(0.42f, 0.25f + float(sh) * 0.45f, 0.08f + float(k) * 0.19f),
                       rack + glm::vec3(0.5f, 0.5f + float(sh) * 0.45f, 0.22f + float(k) * 0.19f),
                       sh % 2 ? glm::vec3(0.1f, 0.25f, 0.7f) : glm::vec3(0.95f, 0.75f, 0.1f), Material::Plain);
        mb.box({s0.x + kWall + 0.01f, 1.3f, s1.z - 3.5f}, {s0.x + kWall + 0.02f, 2.3f, s1.z - 2.2f}, {0.85f, 0.1f, 0.08f}, Material::Plain);
    }

    // The bays: lift columns with their overhead beam, a red tool chest and bench at the back,
    // pegboard over the bench, a compressor in the far corner, tyres racked on the far wall.
    for (size_t i = 0; i < g.bays.size(); ++i) {
        const GarageBay& b = g.bays[i];
        for (int s = -1; s <= 1; s += 2) {
            const glm::vec3 c{b.doorX + float(s) * 1.7f, 0.05f, b.car.z};
            mb.box(c - glm::vec3(0.32f, 0.0f, 0.35f), c + glm::vec3(0.32f, 0.02f, 0.35f), kSteel * 0.5f, Material::Plain); // base plate
            mb.box(c - glm::vec3(0.18f, 0.0f, 0.22f), c + glm::vec3(0.18f, 3.7f, 0.22f), kRed, Material::Plain);
            mb.box(c + glm::vec3(-0.06f, 0.4f, 0.22f), c + glm::vec3(0.06f, 3.6f, 0.24f), kDark, Material::Plain); // the carriage slot
            mb.box(c + glm::vec3(float(s) * 0.18f, 0.2f, -0.12f), c + glm::vec3(float(s) * 0.38f, 0.8f, 0.12f), kSteel * 0.6f, Material::Plain); // power unit
        }
        mb.box({b.doorX - 1.9f, 3.7f, b.car.z - 0.15f}, {b.doorX + 1.9f, 3.9f, b.car.z + 0.15f}, kRed * 0.9f, Material::Plain);
        // Tool chest (roll cab + top box) with drawer lines and chrome handles.
        const glm::vec3 tc{b.x0 + 0.55f, 0.05f, s0.z + kWall + 0.02f};
        mb.box(tc, tc + glm::vec3(1.4f, 1.0f, 0.62f), kRed, Material::Plain);
        mb.box(tc + glm::vec3(0.0f, 1.0f, 0.0f), tc + glm::vec3(1.4f, 1.5f, 0.5f), kRed * 0.92f, Material::Plain);
        for (int d = 0; d < 7; ++d) {
            const float y = 0.15f + float(d) * (d < 5 ? 0.17f : 0.16f) + (d >= 5 ? 0.18f : 0.0f);
            mb.box(tc + glm::vec3(0.05f, y, d < 5 ? 0.621f : 0.501f), tc + glm::vec3(1.35f, y + 0.008f, d < 5 ? 0.63f : 0.51f), kDark, Material::Plain);
            mb.box(tc + glm::vec3(0.3f, y + 0.04f, d < 5 ? 0.62f : 0.5f), tc + glm::vec3(1.1f, y + 0.06f, d < 5 ? 0.66f : 0.54f), kSteel * 1.3f, Material::Plain);
        }
        for (int w = 0; w < 4; ++w)
            mb.cylinder(tc + glm::vec3(0.1f + float(w % 2) * 1.2f, 0.0f, 0.1f + float(w / 2) * 0.42f), 0.05f, 0.08f, kRubber, Material::Plain, 8);
        // Workbench with a vise, pegboard above it with tools on hooks.
        const glm::vec3 wb{tc.x + 1.6f, 0.05f, tc.z};
        const float wbl = std::min(2.2f, b.x1 - 0.4f - wb.x);
        if (wbl > 0.8f) {
            mb.box(wb + glm::vec3(0.0f, 0.86f, 0.0f), wb + glm::vec3(wbl, 0.92f, 0.7f), {0.55f, 0.4f, 0.24f}, Material::Plain);
            for (float x : {0.05f, wbl - 0.1f})
                for (float z : {0.05f, 0.6f})
                    mb.box(wb + glm::vec3(x, 0.0f, z), wb + glm::vec3(x + 0.05f, 0.86f, z + 0.05f), kSteel * 0.6f, Material::Plain);
            mb.box(wb + glm::vec3(0.0f, 0.15f, 0.05f), wb + glm::vec3(wbl, 0.18f, 0.65f), kSteel * 0.6f, Material::Plain);
            mb.box(wb + glm::vec3(wbl - 0.35f, 0.92f, 0.5f), wb + glm::vec3(wbl - 0.1f, 1.08f, 0.72f), {0.15f, 0.3f, 0.6f}, Material::Plain);
            mb.box(wb + glm::vec3(0.0f, 1.1f, -0.01f), wb + glm::vec3(wbl, 2.3f, 0.0f), {0.72f, 0.62f, 0.45f}, Material::Plain);
            for (int t = 0; t < 14; ++t) {
                const glm::vec3 p = wb + glm::vec3(0.12f + rng.range(0.0f, wbl - 0.24f), rng.range(1.25f, 2.15f), 0.01f);
                const glm::vec3 hs{rng.range(0.01f, 0.03f), rng.range(0.08f, 0.2f), 0.015f};
                mb.box(p - hs, p + hs, rng.chance(0.5f) ? kSteel * 1.2f : kRed * 0.6f, Material::Plain);
            }
        }
        // A rolling oil drain and a floor jack by the lift.
        const glm::vec3 dr{b.x1 - 0.55f, 0.05f, s0.z + kWall + 1.5f};
        if (b.x1 - b.x0 > 5.5f) {
            mb.cylinder(dr, 0.3f, 0.85f, {0.85f, 0.7f, 0.1f}, Material::Plain, 14);
            mb.cylinder(dr + glm::vec3(0.0f, 0.85f, 0.0f), 0.32f, 0.04f, kDark, Material::Plain, 14);
            mb.box(dr + glm::vec3(-0.02f, 0.85f, -0.02f), dr + glm::vec3(0.02f, 1.6f, 0.02f), kSteel, Material::Plain);
        }
        mb.box({b.doorX - 2.6f, 0.05f, b.car.z + 2.8f}, {b.doorX - 2.3f, 0.2f, b.car.z + 3.8f}, kRed * 0.8f, Material::Plain);
        // A hose reel on the wall between bays.
        mb.cylinder({b.x1 - 0.2f, 2.2f, s1.z - 2.0f}, 0.22f, 0.12f, {0.85f, 0.1f, 0.08f}, Material::Plain, 12);
    }
    {
        // The compressor (an 80 gal upright tank with its motor and belt guard) in the back corner.
        const glm::vec3 cp{s1.x - kWall - 0.5f, 0.05f, s0.z + kWall + 0.5f};
        mb.cylinder(cp, 0.33f, 1.8f, {0.2f, 0.32f, 0.62f}, Material::Plain, 16);
        mb.box(cp + glm::vec3(-0.25f, 1.8f, -0.2f), cp + glm::vec3(0.25f, 2.1f, 0.2f), kDark, Material::Plain);
        mb.box(cp + glm::vec3(-0.3f, 1.8f, 0.2f), cp + glm::vec3(0.3f, 2.2f, 0.28f), {0.85f, 0.1f, 0.08f}, Material::Plain);
        // Tyres racked along the far wall, three high, standing.
        const GarageBay& last = g.bays.back();
        for (int row = 0; row < 3; ++row) {
            const float y = 0.35f + float(row) * 0.75f;
            mb.box({s1.x - kWall - 0.5f, y - 0.36f, s0.z + 2.0f}, {s1.x - kWall - 0.05f, y - 0.33f, s0.z + 6.0f}, kSteel * 0.6f, Material::Plain);
            for (int k = 0; k < 6; ++k)
                tyre(mb, {s1.x - kWall - 0.28f, y, s0.z + 2.35f + float(k) * 0.62f}, 0.33f, 0.24f, true);
        }
        (void)last;
        // A stack of tyres on the floor of the first bay, by the wall.
        for (int k = 0; k < 4; ++k)
            tyre(mb, {g.bays.front().x0 + 0.5f, 0.05f + float(k) * 0.22f, s1.z - 1.2f}, 0.33f, 0.21f, false);
    }
    // Fire extinguishers by each door, a first-aid box, a "NO SMOKING" plate.
    for (const GarageBay& b : g.bays)
        mb.cylinder({b.doorX + GarageLayout::kDoorW * 0.5f + 0.35f, 1.0f, s1.z - kWall - 0.12f}, 0.08f, 0.5f, {0.8f, 0.06f, 0.05f}, Material::Plain, 10);

    // The pole sign at the street corner: a steel pole, a black box with the name on both faces.
    {
        const glm::vec3 p = g.sign;
        mb.box(p - glm::vec3(0.6f, 0.0f, 0.6f), p + glm::vec3(0.6f, 0.4f, 0.6f), kConcrete * 0.9f, Material::Concrete);
        mb.box(p - glm::vec3(0.12f, 0.0f, 0.12f), p + glm::vec3(0.12f, 5.2f, 0.12f), kSteel * 0.7f, Material::Plain);
        mb.box(p + glm::vec3(-2.0f, 5.2f, -0.3f), p + glm::vec3(2.0f, 6.8f, 0.3f), kBand, Material::Plain);
        mb.box(p + glm::vec3(-2.02f, 5.2f, -0.32f), p + glm::vec3(2.02f, 5.3f, 0.32f), kRed, Material::Plain);
        if (const SignRef* sg = signNamed("Redline Customs")) {
            wallSign(mb, p + glm::vec3(0.0f, 6.05f, 0.31f), {0.0f, 0.0f, 1.0f}, 0.9f, *sg, 3.8f);
            wallSign(mb, p + glm::vec3(0.0f, 6.05f, -0.31f), {0.0f, 0.0f, -1.0f}, 0.9f, *sg, 3.8f);
        }
    }
    return mb.data();
}

} // namespace sandbox::customs
