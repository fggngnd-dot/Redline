#include "fuel/Forecourt.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::fuel {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

namespace {

const glm::vec3 kConcrete{0.66f, 0.65f, 0.62f};
const glm::vec3 kSteel{0.55f, 0.57f, 0.58f};
const glm::vec3 kWhite{0.86f, 0.86f, 0.84f};
const glm::vec3 kDark{0.08f, 0.08f, 0.09f};
const glm::vec3 kYellow{0.95f, 0.78f, 0.08f};
const glm::vec3 kBurnt{0.05f, 0.045f, 0.04f};
const glm::vec3 kHose{0.04f, 0.04f, 0.045f};

struct BrandLook {
    glm::vec3 main, accent;
};
BrandLook look(Brand b)
{
    switch (b) {
    case Brand::Shill: return {{0.96f, 0.80f, 0.06f}, {0.80f, 0.08f, 0.05f}};
    case Brand::Speedweigh: return {{0.78f, 0.06f, 0.07f}, {0.92f, 0.92f, 0.90f}};
    case Brand::BigProfits: return {{0.05f, 0.45f, 0.20f}, {0.98f, 0.82f, 0.10f}};
    default: return {{0.08f, 0.22f, 0.62f}, {0.90f, 0.90f, 0.88f}};
    }
}

void roughness(MeshBuilder& mb, size_t first, float r)
{
    auto& v = mb.data().vertices;
    for (size_t i = first; i < v.size(); ++i)
        v[i].uv = {r, 0.0f};
}

// A square bar from a to b (hoses, cage wires, pipes).
void beam(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float width, const glm::vec3& color, Material mat)
{
    glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    d /= len;
    const glm::vec3 helper = std::abs(d.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 u = glm::normalize(glm::cross(d, helper)) * (width * 0.5f);
    const glm::vec3 v = glm::normalize(glm::cross(d, u)) * (width * 0.5f);
    const glm::vec3 c[4] = {u + v, -u + v, -u - v, u - v};
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 p = c[i], q = c[(i + 1) % 4];
        mb.quad(a + q, a + p, b + p, b + q, color, mat);
    }
}

} // namespace

Brand brandOf(const std::string& name)
{
    if (name.rfind("Shill", 0) == 0)
        return Brand::Shill;
    if (name.rfind("Speedweigh", 0) == 0)
        return Brand::Speedweigh;
    if (name.rfind("Big Profits", 0) == 0)
        return Brand::BigProfits;
    return Brand::Other;
}

const char* brandName(Brand b)
{
    switch (b) {
    case Brand::Shill: return "Shill";
    case Brand::Speedweigh: return "Speedweigh";
    case Brand::BigProfits: return "Big Profits";
    default: return "Fuel";
    }
}

ForecourtLayout forecourtLayout(const FuelSite& site)
{
    ForecourtLayout L;
    L.half = site.half;
    const float W = site.half.x * 2.0f, D = site.half.y * 2.0f;
    // The kiosk at the back, to one side.
    const float kw = std::clamp(W * 0.42f, 9.0f, 16.0f), kd = std::clamp(D * 0.28f, 7.0f, 9.5f);
    const float kx0 = -site.half.x + 1.5f, kz0 = -site.half.y + 1.0f;
    L.kioskMin = {kx0, 0.0f, kz0};
    L.kioskMax = {kx0 + kw, 4.4f, kz0 + kd};
    L.kioskDoor = {kx0 + kw * 0.5f, 0.0f, kz0 + kd};
    // The canopy between the kiosk and the street.
    const float zFront = kz0 + kd;
    const float room = site.half.y - zFront;
    const float cd = std::clamp(room - 6.5f, 7.0f, 12.0f);
    const float cw = std::min(W - 6.0f, 26.0f);
    const float cz = zFront + 3.5f + cd * 0.5f;
    L.canopyMin = {-cw * 0.5f, 4.9f, cz - cd * 0.5f};
    L.canopyMax = {cw * 0.5f, 5.8f, cz + cd * 0.5f};
    // Pump islands under it (long axis across the plot, toward the street).
    const int islands = cw >= 19.0f ? 3 : 2;
    for (int i = 0; i < islands; ++i) {
        const float x = -cw * 0.5f + cw * (float(i) + 0.5f) / float(islands);
        L.dispensers.push_back({x, 0.18f, cz});
        L.columns.push_back({x, 0.18f, cz - 2.1f});
        L.columns.push_back({x, 0.18f, cz + 2.1f});
    }
    // Buried tanks under the canopy's apron, lying along the street, 3 m
    // apart; fill caps in the pavement over one end of each.
    const int tanks = W >= 34.0f ? 3 : 2;
    L.tankLength = std::min(9.0f, cw - 2.0f);
    for (int t = 0; t < tanks; ++t) {
        const float z = cz + (float(t) - float(tanks - 1) * 0.5f) * 3.0f;
        L.tanks.push_back({0.0f, -2.4f, z});
        L.fillCaps.push_back({L.tankLength * 0.5f - 0.8f, 0.02f, z});
    }
    // Vent pipes: up the back corner, away from the kiosk.
    L.vents = {site.half.x - 1.2f, 0.0f, -site.half.y + 1.2f};
    // Propane exchange cage by the door.
    L.propaneCage = {std::min(L.kioskMax.x - 1.3f, L.kioskDoor.x + 3.0f), 0.0f, L.kioskMax.z + 0.55f};
    // A bulk propane tank in the back corner (if this station sells it).
    L.bulkTank = Random(hashOf(std::hash<std::string>{}(site.name), 977)).chance(0.35f) && site.half.x * 2.0f > L.kioskMax.x - L.kioskMin.x + 9.0f;
    L.bulkCentre = {site.half.x - 1.5f - L.bulkLength * 0.5f, 1.25f, -site.half.y + 3.0f};
    // Price sign at the street corner.
    L.sign = {site.half.x - 1.4f, 0.0f, site.half.y - 1.2f};
    return L;
}

float forecourtGround(const World& world) { return world.settings().kerbHeight; }

glm::mat3 forecourtRotation(const FuelSite& site) { return glm::mat3_cast(glm::angleAxis(site.yaw, glm::vec3(0, 1, 0))); }

glm::vec3 forecourtToWorld(const World& world, const FuelSite& site, const glm::vec3& local)
{
    return glm::vec3(site.centre.x, forecourtGround(world), site.centre.y) + forecourtRotation(site) * local;
}

glm::vec3 worldToForecourt(const World& world, const FuelSite& site, const glm::vec3& p)
{
    return glm::transpose(forecourtRotation(site)) * (p - glm::vec3(site.centre.x, forecourtGround(world), site.centre.y));
}

bool onForecourt(const World& world, const FuelSite& site, const glm::vec3& p, float margin)
{
    const glm::vec3 l = worldToForecourt(world, site, p);
    return std::abs(l.x) < site.half.x + margin && std::abs(l.z) < site.half.y + margin && l.y > -3.0f && l.y < 14.0f;
}

void forecourtColliders(const FuelSite& site, std::vector<redline::Bounds>& out)
{
    const ForecourtLayout L = forecourtLayout(site);
    auto box = [&](glm::vec3 a, glm::vec3 b) { out.push_back({a, b}); };
    box(L.kioskMin, L.kioskMax);
    box(L.canopyMin, L.canopyMax);
    for (const glm::vec3& c : L.columns)
        box(c - glm::vec3(0.22f, 0.0f, 0.22f), c + glm::vec3(0.22f, 4.75f, 0.22f));
    for (const glm::vec3& d : L.dispensers) {
        box(d - glm::vec3(0.55f, 0.18f, 2.8f), d + glm::vec3(0.55f, 0.0f, 2.8f)); // the island kerb
        box(d - glm::vec3(L.dispenserHalf.x, 0.0f, L.dispenserHalf.z), d + glm::vec3(L.dispenserHalf.x, L.dispenserHalf.y * 2.0f, L.dispenserHalf.z));
    }
    box(L.propaneCage - glm::vec3(L.propaneHalf.x, 0.0f, L.propaneHalf.z), L.propaneCage + glm::vec3(L.propaneHalf.x, L.propaneHalf.y * 2.0f, L.propaneHalf.z));
    box(L.vents - glm::vec3(0.35f, 0.0f, 0.15f), L.vents + glm::vec3(0.35f, 4.2f, 0.15f));
    box(L.sign - glm::vec3(0.18f, 0.0f, 0.18f), L.sign + glm::vec3(0.18f, 6.0f, 0.18f));
    if (L.bulkTank) // the fence round it
        box(L.bulkCentre - glm::vec3(L.bulkLength * 0.5f + 1.0f, L.bulkCentre.y, 1.4f),
            L.bulkCentre + glm::vec3(L.bulkLength * 0.5f + 1.0f, 2.0f - L.bulkCentre.y, 1.4f));
}

MeshData buildDispenser(Brand brand, bool burnt, int withoutHose)
{
    MeshBuilder mb;
    const BrandLook b = look(brand);
    const glm::vec3 hx{0.55f, 0.0f, 0.0f};
    const glm::vec3 body = burnt ? kBurnt : kWhite;
    // Plinth, lower cabinet (the hydraulics), the head with the displays, brand panel on top.
    mb.box({-0.55f, 0.0f, -0.38f}, {0.55f, 0.12f, 0.38f}, burnt ? kBurnt : kSteel * 0.6f, Material::Plain);
    mb.box({-0.5f, 0.12f, -0.34f}, {0.5f, 1.05f, 0.34f}, body, Material::Plain);
    mb.box({-0.52f, 1.05f, -0.36f}, {0.52f, 1.65f, 0.36f}, burnt ? kBurnt : b.main * 0.92f, Material::Plain);
    mb.box({-0.55f, 1.65f, -0.38f}, {0.55f, 1.9f, 0.38f}, burnt ? kBurnt : b.accent, Material::Plain);
    if (!burnt)
        for (int side = -1; side <= 1; side += 2) {
            const float x = 0.525f * float(side);
            // The price display and the card reader, each face.
            mb.box({x - 0.012f, 1.25f, -0.24f}, {x + 0.012f, 1.5f, 0.24f}, {0.05f, 0.35f, 0.25f}, Material::Emissive);
            mb.box({x - 0.02f, 0.85f, 0.12f}, {x + 0.02f, 1.0f, 0.28f}, kDark, Material::Plain);
            // Grade buttons.
            for (int g = 0; g < 3; ++g)
                mb.box({x - 0.015f, 0.72f, -0.22f + float(g) * 0.1f}, {x + 0.015f, 0.78f, -0.15f + float(g) * 0.1f},
                       g == 0 ? kWhite : g == 1 ? glm::vec3(0.1f, 0.3f, 0.8f) : glm::vec3(0.1f, 0.6f, 0.2f), Material::Plain);
            // The nozzle in its holster and the hose looping down to it.
            if (side == withoutHose)
                continue;
            const glm::vec3 holster{x * 1.04f, 0.95f, -0.28f};
            const size_t first = mb.vertexCount();
            mb.box(holster - glm::vec3(0.04f, 0.12f, 0.05f), holster + glm::vec3(0.04f, 0.05f, 0.05f), kSteel * 0.5f, Material::Metal);
            roughness(mb, first, 0.4f);
            beam(mb, {x * 0.98f, 1.55f, 0.0f}, {x * 1.25f, 0.55f, -0.05f}, 0.035f, kHose, Material::Plain);
            beam(mb, {x * 1.25f, 0.55f, -0.05f}, holster, 0.035f, kHose, Material::Plain);
        }
    (void)hx;
    return mb.data();
}

MeshData buildCylinder()
{
    // A 20 lb (9 kg) propane cylinder: 30.5 cm across, 46 cm tall, a collar round the valve.
    MeshBuilder mb;
    const glm::vec3 white{0.88f, 0.88f, 0.86f}, collar{0.82f, 0.82f, 0.80f};
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.13f, 0.06f, kSteel * 0.5f, Material::Plain, 12);           // foot ring
    mb.cylinder({0.0f, 0.04f, 0.0f}, 0.152f, 0.34f, white, Material::Plain, 14);                  // body
    mb.ellipsoid({0.0f, 0.38f, 0.0f}, {0.152f, 0.07f, 0.152f}, white, Material::Plain, 14, 6);    // dome
    mb.cylinder({0.0f, 0.42f, 0.0f}, 0.11f, 0.08f, collar, Material::Plain, 12);                  // collar
    const size_t first = mb.vertexCount();
    mb.cylinder({0.0f, 0.42f, 0.0f}, 0.03f, 0.05f, {0.7f, 0.6f, 0.3f}, Material::Metal, 8);       // brass valve
    roughness(mb, first, 0.3f);
    return mb.data();
}

MeshData buildCanopy(const FuelSite& site, bool burnt)
{
    const ForecourtLayout L = forecourtLayout(site);
    const BrandLook b = look(brandOf(site.name));
    MeshBuilder mb;
    const glm::vec3 lo = L.canopyMin, hi = L.canopyMax;
    mb.box(lo, {hi.x, lo.y + 0.12f, hi.z}, burnt ? kBurnt : kWhite * 0.95f, Material::Plain); // soffit
    mb.box({lo.x, lo.y + 0.12f, lo.z}, {hi.x, hi.y - 0.1f, hi.z}, burnt ? kBurnt : kSteel * 0.7f, Material::Plain);
    // The fascia band in the brand's colour, with a stripe.
    mb.box({lo.x - 0.05f, lo.y + 0.1f, lo.z - 0.05f}, {hi.x + 0.05f, hi.y, hi.z + 0.05f}, burnt ? kBurnt : b.main, Material::Plain);
    if (!burnt)
        mb.box({lo.x - 0.07f, lo.y + 0.18f, lo.z - 0.07f}, {hi.x + 0.07f, lo.y + 0.32f, hi.z + 0.07f}, b.accent, Material::Plain);
    return mb.data();
}

MeshData buildForecourt(const FuelSite& site, ForecourtPart part, int seed)
{
    const ForecourtLayout L = forecourtLayout(site);
    const Brand brand = brandOf(site.name);
    const BrandLook b = look(brand);
    MeshBuilder mb;
    Random rng(hashOf(uint64_t(seed), 919));
    if (part == ForecourtPart::Lights) {
        // Canopy downlights: rows of flat panels in the soffit.
        for (float x = L.canopyMin.x + 1.6f; x < L.canopyMax.x - 1.0f; x += 3.2f)
            for (float z = L.canopyMin.z + 1.5f; z < L.canopyMax.z - 1.0f; z += 3.0f)
                mb.box({x - 0.5f, L.canopyMin.y - 0.03f, z - 0.5f}, {x + 0.5f, L.canopyMin.y + 0.01f, z + 0.5f}, {1.0f, 0.97f, 0.9f},
                       Material::Emissive);
        // Price sign panel (both faces) and the kiosk's lit shop window.
        const glm::vec3 s = L.sign;
        for (int k = 0; k < 3; ++k)
            mb.box({s.x - 0.9f, 3.0f + float(k) * 0.55f, s.z - 0.08f}, {s.x + 0.9f, 3.42f + float(k) * 0.55f, s.z + 0.08f},
                   k == 2 ? b.accent : glm::vec3(1.0f, 0.4f, 0.1f), Material::Emissive);
        mb.box({L.kioskMin.x + 0.4f, 0.5f, L.kioskMax.z + 0.01f}, {L.kioskMax.x - 0.4f, 2.7f, L.kioskMax.z + 0.03f}, {0.95f, 0.92f, 0.82f},
               Material::Emissive);
        return mb.data();
    }
    // The concrete forecourt with expansion joints, a little above the street's kerb.
    mb.box({-L.half.x, -0.05f, -L.half.y}, {L.half.x, 0.03f, L.half.y}, kConcrete, Material::Concrete);
    for (float x = -L.half.x + 4.0f; x < L.half.x; x += 4.0f)
        mb.box({x - 0.015f, 0.03f, -L.half.y}, {x + 0.015f, 0.032f, L.half.y}, kConcrete * 0.6f, Material::Plain);
    if (part == ForecourtPart::Slab)
        return mb.data();
    // Kiosk: block walls, a glass front, a flat roof with the brand band.
    const glm::vec3 k0 = L.kioskMin, k1 = L.kioskMax;
    const glm::vec3 wall{0.72f, 0.68f, 0.62f};
    mb.box({k0.x, 0.0f, k0.z}, {k1.x, k1.y - 0.5f, k1.z - 0.3f}, wall, Material::Plain);
    mb.box({k0.x, 0.0f, k1.z - 0.3f}, {k1.x, 0.5f, k1.z}, wall * 0.9f, Material::Plain);
    mb.box({k0.x + 0.3f, 0.5f, k1.z - 0.12f}, {k1.x - 0.3f, 2.8f, k1.z - 0.02f}, {0.3f, 0.36f, 0.4f}, Material::Window);
    mb.box({k0.x, 2.8f, k1.z - 0.3f}, {k1.x, k1.y - 0.5f, k1.z}, wall * 0.9f, Material::Plain);
    mb.box({k0.x - 0.1f, k1.y - 0.5f, k0.z - 0.1f}, {k1.x + 0.1f, k1.y, k1.z + 0.4f}, b.main, Material::Plain);
    mb.box({k0.x - 0.12f, k1.y - 0.32f, k1.z + 0.4f}, {k1.x + 0.12f, k1.y - 0.18f, k1.z + 0.42f}, b.accent, Material::Plain);
    // Door (glass) and the ice chest beside it.
    mb.box({L.kioskDoor.x - 0.9f, 0.0f, k1.z - 0.04f}, {L.kioskDoor.x + 0.9f, 2.3f, k1.z + 0.01f}, {0.25f, 0.3f, 0.33f}, Material::Window);
    mb.box({L.kioskDoor.x - 3.2f, 0.0f, k1.z + 0.1f}, {L.kioskDoor.x - 1.6f, 1.2f, k1.z + 0.85f}, kWhite, Material::Plain);
    mb.box({L.kioskDoor.x - 3.15f, 0.75f, k1.z + 0.86f}, {L.kioskDoor.x - 1.65f, 1.05f, k1.z + 0.87f}, {0.1f, 0.35f, 0.8f}, Material::Plain);
    // Canopy columns (clad), islands (kerbs with yellow-tipped bollards).
    for (const glm::vec3& c : L.columns) {
        mb.box(c - glm::vec3(0.22f, 0.0f, 0.22f), c + glm::vec3(0.22f, L.canopyMin.y - c.y, 0.22f), kWhite * 0.9f, Material::Plain);
        mb.box(c - glm::vec3(0.24f, 0.0f, 0.24f), c + glm::vec3(0.24f, 1.0f, 0.24f), b.main, Material::Plain);
    }
    for (const glm::vec3& d : L.dispensers) {
        mb.box(d - glm::vec3(0.55f, 0.18f, 2.8f), d + glm::vec3(0.55f, 0.0f, 2.8f), kConcrete * 1.05f, Material::Concrete);
        for (int e = -1; e <= 1; e += 2) {
            const glm::vec3 p = d + glm::vec3(0.0f, 0.0f, 3.1f * float(e));
            mb.cylinder(p - glm::vec3(0.0f, 0.18f, 0.0f), 0.1f, 1.1f, kYellow, Material::Plain, 10);
        }
        // A trash can and a squeegee bucket by each dispenser.
        mb.cylinder(d + glm::vec3(0.0f, 0.0f, 1.3f), 0.24f, 0.9f, kDark * 2.0f, Material::Plain, 10);
        mb.cylinder(d + glm::vec3(0.0f, 0.0f, -1.3f), 0.18f, 0.5f, b.accent * 0.8f, Material::Plain, 10);
    }
    // Fill caps (colour-coded: white regular, red mid, blue premium) and the spill buckets round them.
    const glm::vec3 capColour[3] = {kWhite, {0.8f, 0.1f, 0.1f}, {0.15f, 0.3f, 0.85f}};
    for (size_t i = 0; i < L.fillCaps.size(); ++i) {
        const glm::vec3 c = L.fillCaps[i];
        mb.cylinder(c, 0.45f, 0.012f, kDark * 3.0f, Material::Plain, 16);
        mb.cylinder(c, 0.22f, 0.03f, capColour[i % 3], Material::Plain, 14);
    }
    // Vent pipes up the back corner (one per tank), with their caps.
    for (size_t i = 0; i < L.tanks.size(); ++i) {
        const glm::vec3 base = L.vents + glm::vec3((float(i) - 1.0f) * 0.22f, 0.0f, 0.0f);
        const size_t first = mb.vertexCount();
        mb.cylinder(base, 0.045f, 4.0f, kSteel, Material::Metal, 8);
        mb.cylinder(base + glm::vec3(0.0f, 4.0f, 0.0f), 0.08f, 0.12f, kSteel * 0.7f, Material::Metal, 8);
        roughness(mb, first, 0.5f);
    }
    // The propane cage: a steel mesh locker on legs, cylinders inside, a red-and-white sign.
    {
        const glm::vec3 c = L.propaneCage, h = L.propaneHalf;
        const glm::vec3 lo = c - glm::vec3(h.x, 0.0f, h.z), hi = c + glm::vec3(h.x, h.y * 2.0f, h.z);
        mb.box({lo.x, 0.15f, lo.z}, {hi.x, 0.2f, hi.z}, kSteel * 0.8f, Material::Plain);
        mb.box({lo.x, 0.9f, lo.z}, {hi.x, 0.95f, hi.z}, kSteel * 0.8f, Material::Plain);
        mb.box({lo.x, hi.y - 0.05f, lo.z}, {hi.x, hi.y, hi.z}, kSteel * 0.8f, Material::Plain);
        for (float x = lo.x; x <= hi.x + 0.01f; x += (hi.x - lo.x) / 8.0f) {
            beam(mb, {x, 0.0f, hi.z}, {x, hi.y, hi.z}, 0.02f, kSteel, Material::Plain);
            beam(mb, {x, 0.0f, lo.z}, {x, hi.y, lo.z}, 0.02f, kSteel, Material::Plain);
        }
        for (float z = lo.z; z <= hi.z + 0.01f; z += (hi.z - lo.z) / 3.0f) {
            beam(mb, {lo.x, 0.0f, z}, {lo.x, hi.y, z}, 0.02f, kSteel, Material::Plain);
            beam(mb, {hi.x, 0.0f, z}, {hi.x, hi.y, z}, 0.02f, kSteel, Material::Plain);
        }
        // (The cylinders themselves are drawn one by one: FuelView.)
        mb.box({c.x - 0.45f, hi.y - 0.45f, hi.z + 0.01f}, {c.x + 0.45f, hi.y - 0.12f, hi.z + 0.02f}, {0.85f, 0.1f, 0.1f}, Material::Plain);
    }
    // The price sign: a pole and a cabinet in the brand's colours.
    {
        const glm::vec3 s = L.sign;
        const size_t first = mb.vertexCount();
        mb.cylinder(s, 0.16f, 6.0f, kSteel * 0.7f, Material::Metal, 10);
        roughness(mb, first, 0.6f);
        mb.box({s.x - 1.0f, 2.9f, s.z - 0.12f}, {s.x + 1.0f, 4.75f, s.z + 0.12f}, kDark, Material::Plain);
        mb.box({s.x - 1.0f, 4.75f, s.z - 0.15f}, {s.x + 1.0f, 6.1f, s.z + 0.15f}, b.main, Material::Plain);
        mb.box({s.x - 0.85f, 5.05f, s.z - 0.16f}, {s.x + 0.85f, 5.8f, s.z + 0.16f}, b.accent, Material::Plain);
    }
    // The bulk propane tank: white, on two concrete saddles, inside a chain-link fence, with its placards.
    if (L.bulkTank) {
        const glm::vec3 c = L.bulkCentre;
        const float r = L.bulkRadius, len = L.bulkLength;
        for (int e = -1; e <= 1; e += 2)
            mb.box({c.x + float(e) * len * 0.3f - 0.25f, 0.0f, c.z - 0.5f}, {c.x + float(e) * len * 0.3f + 0.25f, c.y - r * 0.6f, c.z + 0.5f},
                   kConcrete, Material::Concrete);
        // The shell along x: a cylinder (built along y, turned) with domed heads.
        MeshBuilder t;
        t.cylinder({0.0f, -len * 0.5f + r * 0.4f, 0.0f}, r, len - r * 0.8f, kWhite, Material::Plain, 20);
        t.ellipsoid({0.0f, -len * 0.5f + r * 0.4f, 0.0f}, {r, r * 0.4f, r}, kWhite, Material::Plain, 20, 6);
        t.ellipsoid({0.0f, len * 0.5f - r * 0.4f, 0.0f}, {r, r * 0.4f, r}, kWhite, Material::Plain, 20, 6);
        const glm::mat3 toX(glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        mb.append(t.data(), toX, c);
        // Relief valve stack and the dome with the gauges on top.
        const size_t first = mb.vertexCount();
        mb.cylinder(c + glm::vec3(0.0f, r, 0.0f), 0.05f, 0.5f, kSteel, Material::Metal, 8);
        mb.cylinder(c + glm::vec3(0.6f, r - 0.05f, 0.0f), 0.18f, 0.2f, kSteel * 0.8f, Material::Metal, 12);
        roughness(mb, first, 0.4f);
        mb.box(c + glm::vec3(-0.3f, -0.2f, r + 0.01f), c + glm::vec3(0.3f, 0.2f, r + 0.02f), {0.8f, 0.1f, 0.1f}, Material::Plain);
        // Fence posts and mesh.
        const glm::vec3 lo = c - glm::vec3(len * 0.5f + 1.0f, c.y, 1.4f), hi = c + glm::vec3(len * 0.5f + 1.0f, 2.0f - c.y, 1.4f);
        for (float x = lo.x; x <= hi.x + 0.01f; x += (hi.x - lo.x) / 4.0f)
            for (float z : {lo.z, hi.z})
                beam(mb, {x, 0.0f, z}, {x, hi.y, z}, 0.05f, kSteel, Material::Plain);
        for (float z = lo.z; z <= hi.z + 0.01f; z += (hi.z - lo.z) / 2.0f)
            for (float x : {lo.x, hi.x})
                beam(mb, {x, 0.0f, z}, {x, hi.y, z}, 0.05f, kSteel, Material::Plain);
        for (float y : {0.1f, hi.y})
            for (float z : {lo.z, hi.z})
                beam(mb, {lo.x, y, z}, {hi.x, y, z}, 0.03f, kSteel, Material::Plain);
        for (float y : {0.1f, hi.y})
            for (float x : {lo.x, hi.x})
                beam(mb, {x, y, lo.z}, {x, y, hi.z}, 0.03f, kSteel, Material::Plain);
    }
    // An air pump and a phone-booth-sized vacuum at the side.
    mb.box({L.kioskMax.x + 0.6f, 0.0f, L.kioskMin.z + 1.0f}, {L.kioskMax.x + 1.2f, 1.4f, L.kioskMin.z + 1.6f}, {0.8f, 0.1f, 0.1f}, Material::Plain);
    (void)rng;
    return mb.data();
}

} // namespace sandbox::fuel
