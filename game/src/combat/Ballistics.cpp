#include "Ballistics.h"

#include <redline/Mesh.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::combat {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kGravity = 9.81f;

// Cost per cm (pine = 1), thickness when it can't be measured, solid past this, critical
// grazing angle for ricochet, deflection going through.
// Tuned to the Box O' Truth anchors (9 mm through 8 boards of 3/4" pine, 12 sheets of 5/8"
// drywall; .223 through 12 boards and on), see the plan doc's Ballistics table.
const std::array<SurfaceInfo, size_t(SurfaceKind::Count)> kSurfaces = {{
    {"generic", 1.5f, 4.0f, 60.0f, 0.0f, 4.0f},
    {"drywall", 0.35f, 2.5f, 30.0f, 0.0f, 3.0f},
    {"wood", 1.0f, 4.0f, 60.0f, 8.0f, 4.0f},
    {"glass", 0.6f, 0.6f, 5.0f, 5.0f, 4.0f},
    {"car glass", 1.5f, 0.6f, 5.0f, 10.0f, 8.0f},
    {"sheet metal", 50.0f, 0.08f, 1.5f, 15.0f, 6.0f},
    {"brick", 18.0f, 23.0f, 60.0f, 12.0f, 0.0f},
    {"concrete", 30.0f, 20.0f, 60.0f, 15.0f, 0.0f},
    {"asphalt", 25.0f, 10.0f, 30.0f, 12.0f, 0.0f},
    {"steel", 60.0f, 1.0f, 5.0f, 25.0f, 0.0f},
    {"soil", 6.0f, 50.0f, 100.0f, 6.0f, 0.0f},
    {"water", 3.0f, 200.0f, 1000.0f, 7.0f, 0.0f},
    {"foliage", 0.15f, 30.0f, 300.0f, 0.0f, 6.0f},
    {"flesh", 0.5f, 25.0f, 60.0f, 0.0f, 5.0f},
    {"rubber", 8.0f, 10.0f, 30.0f, 0.0f, 0.0f},
    {"ice", 3.0f, 20.0f, 100.0f, 10.0f, 2.0f},
}};

// Rounds per weapon (typical published loads; the plan doc's roster table).
const RoundSpec kNineMil{"9x19mm 124 gr FMJ", 0.0080f, 0.00901f, 360.0f, 0.150f, DragModel::G1, 18.0f, 25.0f, false, 0.022f};
const RoundSpec kNineMilSmg{"9x19mm 124 gr FMJ", 0.0080f, 0.00901f, 400.0f, 0.150f, DragModel::G1, 20.0f, 50.0f, false, 0.045f};
const RoundSpec kSevenSixTwo{"7.62x39mm 123 gr FMJ", 0.0080f, 0.00792f, 715.0f, 0.290f, DragModel::G1, 45.0f, 100.0f, false, 0.055f};
// 00 buckshot: nine 8.4 mm lead balls of ~3.5 g. A sphere is draggy: BC ~0.05 (G1).
const RoundSpec kBuckshot{"12 ga 00 buck pellet", 0.0035f, 0.00838f, 400.0f, 0.050f, DragModel::G1, 6.0f, 25.0f, false, 0.015f};
// .30-06 150 gr soft point, zeroed at 200 m for the 4x scope.
const RoundSpec kThirtyOught{".30-06 150 gr SP", 0.0097f, 0.00782f, 860.0f, 0.420f, DragModel::G1, 50.0f, 200.0f, true, 0.038f};

// The standard drag functions (Mach, Cd): the Ingalls/BRL G1 and G7 tables.
struct DragPoint {
    float mach, cd;
};
const DragPoint kG1[] = {
    {0.00f, 0.2629f}, {0.05f, 0.2558f}, {0.10f, 0.2487f}, {0.15f, 0.2413f}, {0.20f, 0.2344f}, {0.25f, 0.2278f},
    {0.30f, 0.2214f}, {0.35f, 0.2155f}, {0.40f, 0.2104f}, {0.45f, 0.2061f}, {0.50f, 0.2032f}, {0.55f, 0.2020f},
    {0.60f, 0.2034f}, {0.70f, 0.2165f}, {0.725f, 0.2230f}, {0.75f, 0.2313f}, {0.775f, 0.2417f}, {0.80f, 0.2546f},
    {0.825f, 0.2706f}, {0.85f, 0.2901f}, {0.875f, 0.3136f}, {0.90f, 0.3415f}, {0.925f, 0.3734f}, {0.95f, 0.4084f},
    {0.975f, 0.4448f}, {1.00f, 0.4805f}, {1.025f, 0.5136f}, {1.05f, 0.5427f}, {1.075f, 0.5677f}, {1.10f, 0.5883f},
    {1.125f, 0.6053f}, {1.15f, 0.6191f}, {1.20f, 0.6393f}, {1.25f, 0.6518f}, {1.30f, 0.6589f}, {1.35f, 0.6621f},
    {1.40f, 0.6625f}, {1.45f, 0.6607f}, {1.50f, 0.6573f}, {1.55f, 0.6528f}, {1.60f, 0.6474f}, {1.65f, 0.6413f},
    {1.70f, 0.6347f}, {1.75f, 0.6280f}, {1.80f, 0.6210f}, {1.85f, 0.6141f}, {1.90f, 0.6072f}, {1.95f, 0.6003f},
    {2.00f, 0.5934f}, {2.10f, 0.5804f}, {2.20f, 0.5685f}, {2.30f, 0.5577f}, {2.40f, 0.5481f}, {2.50f, 0.5397f},
    {2.60f, 0.5325f}, {2.70f, 0.5264f}, {2.80f, 0.5211f}, {2.90f, 0.5168f}, {3.00f, 0.5133f},
};
const DragPoint kG7[] = {
    {0.00f, 0.1198f}, {0.10f, 0.1196f}, {0.20f, 0.1193f}, {0.30f, 0.1194f}, {0.40f, 0.1193f}, {0.50f, 0.1194f},
    {0.60f, 0.1194f}, {0.65f, 0.1197f}, {0.70f, 0.1202f}, {0.725f, 0.1207f}, {0.75f, 0.1215f}, {0.775f, 0.1226f},
    {0.80f, 0.1242f}, {0.825f, 0.1266f}, {0.85f, 0.1306f}, {0.875f, 0.1368f}, {0.90f, 0.1464f}, {0.925f, 0.1660f},
    {0.95f, 0.2054f}, {0.975f, 0.2993f}, {1.00f, 0.3803f}, {1.025f, 0.4015f}, {1.05f, 0.4043f}, {1.075f, 0.4034f},
    {1.10f, 0.4014f}, {1.125f, 0.3987f}, {1.15f, 0.3955f}, {1.20f, 0.3884f}, {1.25f, 0.3810f}, {1.30f, 0.3732f},
    {1.35f, 0.3657f}, {1.40f, 0.3580f}, {1.50f, 0.3440f}, {1.60f, 0.3315f}, {1.70f, 0.3209f}, {1.80f, 0.3120f},
    {1.90f, 0.3042f}, {2.00f, 0.2970f}, {2.20f, 0.2840f}, {2.40f, 0.2730f}, {2.60f, 0.2630f}, {2.80f, 0.2550f},
    {3.00f, 0.2480f},
};

template <size_t N>
float lookup(const DragPoint (&t)[N], float mach)
{
    if (mach <= t[0].mach)
        return t[0].cd;
    for (size_t i = 1; i < N; ++i)
        if (mach <= t[i].mach) {
            const float f = (mach - t[i - 1].mach) / (t[i].mach - t[i - 1].mach);
            return t[i - 1].cd + (t[i].cd - t[i - 1].cd) * f;
        }
    return t[N - 1].cd;
}

// Flies a round along a vertical plane (x along, y up) from the origin at an
// elevation until x reaches `distance` (or it's been in the air too long).
FlightSample fly(const RoundSpec& round, float elevation, float distance, const Atmosphere& air)
{
    Projectile p;
    p.position = glm::vec3(0.0f, -round.sightHeightM, 0.0f); // the line of sight is y = 0
    p.velocity = glm::vec3(std::cos(elevation), std::sin(elevation), 0.0f) * round.muzzleSpeed;
    float t = 0.0f;
    const float dt = 1.0f / 1000.0f;
    glm::vec3 prev = p.position;
    float prevT = 0.0f;
    while (p.position.x < distance && t < 10.0f && glm::length(p.velocity) > 1.0f) {
        prev = p.position;
        prevT = t;
        integrate(round, p, air, dt);
        t += dt;
    }
    FlightSample s;
    const float span = p.position.x - prev.x;
    const float f = span > 1e-6f ? std::clamp((distance - prev.x) / span, 0.0f, 1.0f) : 1.0f;
    s.drop = -(prev.y + (p.position.y - prev.y) * f);
    s.time = prevT + (t - prevT) * f;
    s.speed = glm::length(p.velocity);
    return s;
}

} // namespace

const SurfaceInfo& surfaceInfo(SurfaceKind kind) { return kSurfaces[size_t(std::min(kind, SurfaceKind::Ice))]; }

SurfaceKind surfaceOfMaterial(uint32_t renderMaterial, float measuredThicknessCm)
{
    using M = redline::Material;
    switch (M(renderMaterial)) {
    case M::Facade: return SurfaceKind::Brick;
    case M::Asphalt: return SurfaceKind::Asphalt;
    case M::Concrete: return SurfaceKind::Concrete;
    case M::Foliage:
    case M::Leaves: return SurfaceKind::Foliage;
    case M::Glass:
    case M::Window: return SurfaceKind::Glass;
    case M::CarGlass: return SurfaceKind::CarGlass;
    case M::Interior:
        // Rooms: thin partitions are plasterboard on studs; anything thicker is a slab or a bearing wall.
        return measuredThicknessCm >= 0.0f && measuredThicknessCm <= 18.0f ? SurfaceKind::Drywall : SurfaceKind::Concrete;
    case M::Metal: return SurfaceKind::Steel;
    case M::Paint:
    case M::Sign: return SurfaceKind::SheetMetal;
    case M::Terrain: return SurfaceKind::Soil;
    case M::Rock: return SurfaceKind::Concrete;
    case M::Water: return SurfaceKind::Water;
    case M::Ice: return SurfaceKind::Ice;
    default: return SurfaceKind::Generic;
    }
}

const RoundSpec& roundOf(WeaponId id)
{
    switch (id) {
    case WeaponId::Smg: return kNineMilSmg;
    case WeaponId::Rifle: return kSevenSixTwo;
    case WeaponId::Shotgun: return kBuckshot;
    case WeaponId::HuntingRifle: return kThirtyOught;
    default: return kNineMil;
    }
}

float dragCoefficient(DragModel model, float mach)
{
    return model == DragModel::G7 ? lookup(kG7, mach) : lookup(kG1, mach);
}

Atmosphere Atmosphere::at(float altitudeM, float temperatureC, const glm::vec3& wind)
{
    Atmosphere a;
    const float tK = temperatureC + 273.15f;
    // Pressure falls about 12% per km near the ground; density = p / (R T).
    const float pressure = 101325.0f * std::exp(-altitudeM / 8434.0f);
    a.density = pressure / (287.05f * tK);
    a.speedOfSound = 20.05f * std::sqrt(tK);
    a.wind = wind;
    return a;
}

glm::vec3 acceleration(const RoundSpec& round, const glm::vec3& velocity, const Atmosphere& air)
{
    const glm::vec3 rel = velocity - air.wind;
    const float v = glm::length(rel);
    glm::vec3 a(0.0f, -kGravity, 0.0f);
    if (v < 1e-3f)
        return a;
    const float bcSI = std::max(round.bc, 0.01f) * 703.07f; // lb/in² -> kg/m²
    const float cd = dragCoefficient(round.model, v / air.speedOfSound);
    const float drag = (kPi / 8.0f) * air.density * v * v * cd / bcSI;
    return a - rel * (drag / v);
}

void integrate(const RoundSpec& round, Projectile& p, const Atmosphere& air, float dt)
{
    // Midpoint (RK2): the drag at rifle speeds changes a lot within a 1/60 s step.
    const glm::vec3 a1 = acceleration(round, p.velocity, air);
    const glm::vec3 vMid = p.velocity + a1 * (dt * 0.5f);
    const glm::vec3 a2 = acceleration(round, vMid, air);
    p.position += vMid * dt;
    p.velocity += a2 * dt;
    p.age += dt;
}

float penetrationBudget(const RoundSpec& round, float speed, float budgetScale)
{
    const float r = speed / std::max(round.muzzleSpeed, 1.0f);
    return round.penetrationCm * budgetScale * r * r;
}

float speedAfter(float speed, float budgetCm, float costCm)
{
    if (budgetCm <= 0.0f || costCm >= budgetCm)
        return 0.0f;
    return speed * std::sqrt(1.0f - costCm / budgetCm);
}

float ricochetChance(SurfaceKind kind, float grazingDeg)
{
    const float crit = surfaceInfo(kind).criticalAngleDeg;
    if (crit <= 0.0f || grazingDeg >= crit)
        return 0.0f;
    return 0.92f * std::pow(1.0f - std::max(grazingDeg, 0.0f) / crit, 0.6f);
}

float zeroAngle(const RoundSpec& round)
{
    // Secant on the drop at the zero distance.
    float a0 = 0.0f, a1 = 0.002f;
    float d0 = fly(round, a0, round.zeroMetres, {}).drop;
    float d1 = fly(round, a1, round.zeroMetres, {}).drop;
    for (int i = 0; i < 12 && std::abs(d1) > 1e-5f; ++i) {
        if (std::abs(d1 - d0) < 1e-9f)
            break;
        const float a2 = a1 - d1 * (a1 - a0) / (d1 - d0);
        a0 = a1;
        d0 = d1;
        a1 = a2;
        d1 = fly(round, a1, round.zeroMetres, {}).drop;
    }
    return a1;
}

float boreTiltToward(const RoundSpec& round, float targetDistance)
{
    // The muzzle-to-target line and the line of sight meet at the target, so the bore must
    // point lower than the zero's elevation by the angle the sight height subtends there.
    return zeroAngle(round) - round.sightHeightM / std::max(targetDistance, 0.5f);
}

FlightSample flightAt(const RoundSpec& round, float distance, const Atmosphere& air)
{
    return fly(round, zeroAngle(round), distance, air);
}

} // namespace sandbox::combat
