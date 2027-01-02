#include "Cars.h"
#include "buildings/Collection.h"

#include "CarPacks.h"
#include "OneOffCars.h"
#include "PeriodTraffic.h"
#include "Weather.h"

#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>

#include <cstdlib>
#include "Random.h"
#include "springfield/Square.h"
#include "vehicles/softbody/CrashSystem.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

std::string plateOf(uint32_t carId)
{
    uint32_t h = carId * 2654435761u + 0x9E3779B9u;
    auto next = [&](uint32_t n) {
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        return h % n;
    };
    // No I, O or Q (they read as 1 and 0 on a plate).
    static const char kLetters[] = "ABCDEFGHJKLMNPRSTUVWXYZ";
    std::string p;
    p += char('1' + next(9));
    for (int i = 0; i < 3; ++i)
        p += kLetters[next(sizeof kLetters - 1)];
    for (int i = 0; i < 3; ++i)
        p += char('0' + next(10));
    return p;
}


using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;

// How common each model is on Shy Town's streets (same order as the catalogue).
int pickModel(Random& rng)
{
    static const float weights[] = {5.0f, 4.0f, 2.0f, 3.0f, 2.2f, 0.6f, 1.5f, 1.2f};
    const size_t n = std::min(carCatalogue().size(), sizeof(weights) / sizeof(weights[0]));
    float total = 0.0f;
    for (size_t i = 0; i < n; ++i)
        total += weights[i];
    float r = rng.range(0.0f, total);
    for (size_t i = 0; i < n; ++i) {
        if (r < weights[i])
            return int(i);
        r -= weights[i];
    }
    return 0;
}

} // namespace

namespace {
ParkingFilter g_parkingFilter = nullptr;
const void* g_parkingContext = nullptr;
bool g_parkedShown = true;
} // namespace

void setParkedCarsShown(bool shown) { g_parkedShown = shown; }
static std::atomic<float> g_clearX{0.0f}, g_clearZ{0.0f}, g_clearRadius{0.0f};
void keepKerbClear(const glm::vec3& at, float radius)
{
    g_clearX = at.x;
    g_clearZ = at.z;
    g_clearRadius = radius;
}

void setParkingFilter(ParkingFilter filter, const void* context)
{
    g_parkingFilter = filter;
    g_parkingContext = context;
}

namespace {
void kerbSlots(const World& world, int bx, int bz, std::vector<ParkedSlot>& out, bool any);
} // namespace

void parkedCarsForBlock(const World& world, int bx, int bz, std::vector<ParkedSlot>& out)
{
    const WorldSettings& s = world.settings();
    // Nobody in town owned a motor car before about 1900: the kerbs stay clear. Old Shy Town's kerbs
    // have their own period cars (PeriodTraffic.h).
    if (!g_parkedShown || (s.year > 0 && s.year < 1900) || periodStreetLife(world))
        return;
    kerbSlots(world, bx, bz, out, false);
}

void kerbSlotsForBlock(const World& world, int bx, int bz, std::vector<ParkedSlot>& out)
{
    kerbSlots(world, bx, bz, out, true);
}

namespace {
void kerbSlots(const World& world, int bx, int bz, std::vector<ParkedSlot>& out, bool any)
{
    const WorldSettings& s = world.settings();
    const float rw = world.roadWidth(), pitch = world.pitch();
    const float cx = world.origin().x + float(bx) * pitch, cz = world.origin().y + float(bz) * pitch;
    const float kerbSide = rw * 0.5f - 1.25f; // car centre: a hand's width off the kerb

    auto road = [&](bool alongX, int which) {
        // Only on city and town streets (not bridges or country roads), beside buildings.
        const bool street = alongX ? world.roadX(bx, bz) == RoadKind::Street : world.roadZ(bx, bz) == RoadKind::Street;
        const bool town = alongX ? (world.isUrban(bx, bz) || world.isUrban(bx, bz - 1))
                                 : (world.isUrban(bx, bz) || world.isUrban(bx - 1, bz));
        if (!street || !town)
            return;
        Random rng(hashOf(s.seed, 77, legacyBlock(bx), legacyBlock(bz), which));
        const float centre = (alongX ? cz : cx) + rw * 0.5f;
        const float a0 = (alongX ? cx : cz) + rw, a1 = (alongX ? cx : cz) + pitch;
        int index = 0;
        for (float a = a0 + 11.0f; a < a1 - 11.0f; a += 6.4f, ++index)
            for (int side = 0; side < 2; ++side) {
                if (!rng.chance(0.42f))
                    continue;
                // Right-hand traffic: on roads along X the +across side heads +X;
                // on roads along Z the -across side heads +Z.
                const float c = side == 0 ? kerbSide : -kerbSide;
                float yaw;
                if (alongX)
                    yaw = c > 0.0f ? kPi * 0.5f : -kPi * 0.5f;
                else
                    yaw = c < 0.0f ? 0.0f : kPi;
                ParkedSlot slot;
                slot.id = hashOf(s.seed, 78, legacyBlock(bx), legacyBlock(bz), which, index, side) | 1u;
                const float along = a + rng.range(-0.6f, 0.6f) + (side ? 3.0f : 0.0f);
                const float across = centre + c + rng.range(-0.12f, 0.12f);
                slot.position = alongX ? glm::vec3(along, 0.0f, across) : glm::vec3(across, 0.0f, along);
                slot.yaw = yaw + rng.range(-0.03f, 0.03f);
                slot.model = world.springfield() ? periodCarModel(s.year, rng.range(0.0f, 1.0f)) : pickModel(rng);
                if (slot.model < 0)
                    continue; // before the game's first car
                if (!world.springfield()) // now and then a supercar at the kerb in the wealthy districts
                    if (const int ex = exoticModelAt(world, {slot.position.x, slot.position.z}, rng.range(0.0f, 1.0f), 1.0f / 150.0f); ex >= 0)
                        slot.model = ex;
                // Now and then a quad, the trike or the side-by-side (Shy Town's summer street riders), picked by the
                // spot itself so the kerb's other cars keep their draw.
                if (!world.springfield())
                    if (const int ps = powersportModelAt(slot.position); ps >= 0)
                        slot.model = ps;
                slot.paint = rng.next();
                // Keep the kerb clear in front of the hand-built places (driveways, entrances).
                bool blocked = false;
                for (const PlaceSite& site : world.placeSites())
                    if (site.valid() && slot.position.x > site.x0 - 14.0f && slot.position.x < site.x1 + 14.0f &&
                        slot.position.z > site.z0 - 14.0f && slot.position.z < site.z1 + 14.0f)
                        blocked = true;
                if (blocked)
                    continue;
                // The block face it's against: the +across side of a road at line bz (or bx) is
                // block (bx, bz)'s low side; the other is the high side of the block before it.
                if (alongX) {
                    slot.faceBx = bx;
                    slot.faceBz = c > 0.0f ? bz : bz - 1;
                    slot.faceSide = c > 0.0f ? 0 : 1;
                } else {
                    slot.faceBx = c > 0.0f ? bx : bx - 1;
                    slot.faceBz = bz;
                    slot.faceSide = c > 0.0f ? 2 : 3;
                }
                if (const float r = g_clearRadius; !any && r > 0.0f && glm::length(glm::vec2(slot.position.x - g_clearX, slot.position.z - g_clearZ)) < r)
                    continue;
                if (!any && buildings::collectionKeepsClear(world, {slot.position.x, slot.position.z}, 2.6f))
                    continue; // a Collection car's kerb, or the way out of its garage or yard (buildings/Collection.h)
                if (!any && g_parkingFilter && !g_parkingFilter(g_parkingContext, slot))
                    continue;
                out.push_back(slot);
            }
    };
    if (world.roadAlongX(bx, bz))
        road(true, 0);
    if (world.roadAlongZ(bx, bz))
        road(false, 1);
    // Where a landmark of Springfield's square was knocked down, the lot that took its place, about two thirds full.
    if (!world.springfield() || !springfield::onSquare(bx, bz))
        return;
    const BlockPlan plan = world.planBlock(bx, bz);
    for (const Lot& lot : plan.lots) {
        if (!lot.utility)
            continue;
        const bool alongX = lot.x1 - lot.x0 >= lot.z1 - lot.z0; // the stalls as WorldMeshes paints them
        const float u0 = (alongX ? lot.x0 : lot.z0) + 1.0f, u1 = (alongX ? lot.x1 : lot.z1) - 1.0f;
        const float v0 = (alongX ? lot.z0 : lot.x0) + 0.6f, v1 = (alongX ? lot.z1 : lot.x1) - 0.6f;
        const bool boothHigh = lot.facing == (alongX ? 3 : 1); // the attendant's booth is at the square's end
        Random rng(hashOf(lot.seed, 0xCA2));
        int index = 0;
        for (float u = u0; u + 2.7f < u1; u += 2.7f)
            for (int row = 0; row < 2; ++row, ++index) {
                const bool taken = rng.chance(0.64f), noseIn = rng.chance(0.8f);
                const float off = rng.range(-0.15f, 0.15f), deep = rng.range(-0.25f, 0.25f), turn = rng.range(-0.035f, 0.035f), pick = rng.unit();
                const uint32_t paint = rng.next();
                if (!taken || v1 - v0 <= 11.5f + 5.5f * float(row) || (row == 0 && (boothHigh ? u + 2.7f > u1 - 4.4f : index < 4)))
                    continue;
                ParkedSlot slot;
                slot.id = hashOf(lot.seed, 79, index) | 1u;
                const float across = (row == 0 ? v0 + 2.75f : v1 - 2.75f) + deep, along = u + 1.4f + off;
                slot.position = alongX ? glm::vec3(along, s.kerbHeight, across) : glm::vec3(across, s.kerbHeight, along);
                const bool low = (row == 0) == noseIn; // nose toward the low side
                slot.yaw = (alongX ? (low ? kPi : 0.0f) : (low ? -kPi * 0.5f : kPi * 0.5f)) + turn;
                slot.model = periodCarModel(s.year, pick);
                slot.paint = paint;
                slot.faceBx = bx;
                slot.faceBz = bz;
                if (slot.model >= 0)
                    out.push_back(slot);
            }
    }
}
} // namespace

redline::physics::HumanoidPose seatedPose()
{
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[Spine] = glm::angleAxis(glm::radians(-12.0f), X);   // leaning back into the seat
    p.local[Chest] = glm::angleAxis(glm::radians(4.0f), X);
    p.local[Head] = glm::angleAxis(glm::radians(8.0f), X);
    p.local[ThighL] = glm::angleAxis(glm::radians(-82.0f), X) * glm::angleAxis(glm::radians(-4.0f), Z);
    p.local[ThighR] = glm::angleAxis(glm::radians(-82.0f), X) * glm::angleAxis(glm::radians(4.0f), Z);
    p.local[ShinL] = p.local[ShinR] = glm::angleAxis(glm::radians(70.0f), X);
    p.local[FootL] = p.local[FootR] = glm::angleAxis(glm::radians(5.0f), X);
    // Hands on the wheel at ten to two.
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-55.0f), X) * glm::angleAxis(glm::radians(-12.0f), Z);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-55.0f), X) * glm::angleAxis(glm::radians(12.0f), Z);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-35.0f), X) * glm::angleAxis(glm::radians(-20.0f), Z);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-35.0f), X) * glm::angleAxis(glm::radians(20.0f), Z);
    return p;
}

redline::physics::HumanoidPose passengerSeatedPose()
{
    HumanoidPose p = seatedPose();
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    // Upper arms hang a little forward, forearms along the thighs: the palms land on top of each thigh about
    // a third of the way to the knee (worked from the rig's joints: the palm 0-1 cm above the thigh's top,
    // 12 cm out from the middle, wrists apart). The forearms turn the palms down onto the legs.
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-20.0f), X);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-20.0f), X);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-24.0f), X) * glm::angleAxis(glm::radians(-12.0f), Z) *
                        glm::angleAxis(glm::radians(-80.0f), Y);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-24.0f), X) * glm::angleAxis(glm::radians(12.0f), Z) *
                        glm::angleAxis(glm::radians(80.0f), Y);
    return p;
}

namespace {
// Smooth 3D value noise (0..1) for burn patterns: patches with soft edges, not a grid of cells.
float burnHash(const glm::vec3& c)
{
    return std::fmod(std::abs(std::sin(glm::dot(c, glm::vec3(12.9898f, 78.233f, 37.719f))) * 43758.5453f), 1.0f);
}
float burnNoise(const glm::vec3& p)
{
    const glm::vec3 i = glm::floor(p), f = p - i;
    const glm::vec3 u = f * f * (3.0f - 2.0f * f);
    auto h = [&](float x, float y, float z) { return burnHash(i + glm::vec3(x, y, z)); };
    const float a = glm::mix(glm::mix(h(0, 0, 0), h(1, 0, 0), u.x), glm::mix(h(0, 1, 0), h(1, 1, 0), u.x), u.y);
    const float b = glm::mix(glm::mix(h(0, 0, 1), h(1, 0, 1), u.x), glm::mix(h(0, 1, 1), h(1, 1, 1), u.x), u.y);
    return glm::mix(a, b, u.z);
}
} // namespace

void applyDents(const redline::MeshData& original, const std::vector<Dent>& dents, redline::MeshData& out)
{
    out.vertices = original.vertices;
    if (out.indices.size() != original.indices.size())
        out.indices = original.indices;
    out.origin = original.origin;
    out.bounds = original.bounds;
    float gutted = 0.0f;
    for (const Dent& d : dents)
        gutted = std::max(gutted, d.gutted);
    for (redline::Vertex& v : out.vertices) {
        glm::vec3 offset(0.0f), tilt(0.0f);
        float worst = 0.0f, burnt = gutted > 0.0f ? 0.5f + 0.5f * gutted : 0.0f;
        bool shattered = false;
        for (const Dent& d : dents) {
            const glm::vec3 r = v.position - d.point;
            const float dist = glm::length(r);
            shattered |= dist < d.shatter;
            if (dist < d.scorch)
                burnt = std::max(burnt, 1.0f - dist / d.scorch);
            if (dist >= d.radius)
                continue;
            const float f = 1.0f - dist / d.radius;
            offset += d.direction * (d.depth * f * f);
            // The panel now slopes into the dent: tilt the normal toward its middle.
            if (dist > 1e-4f)
                tilt -= r / dist * (2.0f * d.depth * f / d.radius);
            worst = std::max(worst, d.depth * f);
        }
        if (worst <= 0.0f && !shattered && burnt <= 0.0f)
            continue;
        if (worst > 0.0f && std::isfinite(offset.x + offset.y + offset.z)) { // (never a NaN corner: see addDent)
            v.position += offset;
            // (a hard dent can tilt a normal right round to nothing: a NaN there lit the panel
            // NaN, and DLSS and bloom spread it into black boxes round the car, 12-26 playtest)
            const glm::vec3 n = v.normal + tilt * 1.5f;
            if (glm::dot(n, n) > 1e-12f)
                v.normal = glm::normalize(n);
        }
        const auto mat = redline::Material(int(v.material + 0.5f));
        if (burnt > 0.0f) {
            // Fire: a ragged edge (patches catch before the paint round them), blistered dark
            // brown paint behind it, then soot black, flaked to grey ash and bare rusting steel
            // where it burnt longest. A patch per few centimetres, not per vertex.
            const glm::vec3 cell = glm::floor(v.position * 9.0f);
            const float n = std::fmod(std::abs(std::sin(glm::dot(cell, glm::vec3(12.9898f, 78.233f, 37.719f))) * 43758.5453f), 1.0f);
            const float edge = burnt + 0.16f * (n - 0.5f);
            if (edge > 0.12f) {
                if (mat == redline::Material::CarGlass) {
                    shattered = true;
                } else if (mat != redline::Material::Lamp) {
                    glm::vec3 c = glm::mix(glm::vec3(0.16f, 0.1f, 0.06f), glm::vec3(0.075f, 0.05f, 0.035f), std::min(1.0f, (edge - 0.12f) * 5.0f)); // blistered brown
                    if (edge > 0.4f)
                        c = glm::mix(c, glm::vec3(0.03f, 0.028f, 0.026f), std::min(1.0f, (edge - 0.4f) * 6.0f)); // soot
                    if (edge > 0.85f && n > 0.8f)
                        c = glm::vec3(0.17f, 0.165f, 0.16f); // ash, where it burnt longest
                    else if (edge > 0.8f && n < 0.15f)
                        c = glm::vec3(0.2f, 0.085f, 0.04f); // the steel underneath, rusting
                    if (gutted > 0.3f) {
                        // Burnt out: the paint gone to grey-white ash and orange-brown rust in big
                        // drifts, soot left in the creases and low down.
                        const float m = burnNoise(v.position * 2.2f) * 0.65f + burnNoise(v.position * 7.0f + 3.1f) * 0.35f;
                        const float k = std::min(1.0f, (gutted - 0.3f) * 2.0f);
                        const glm::vec3 ash(0.36f, 0.34f, 0.31f), rust(0.25f, 0.115f, 0.05f), soot(0.05f, 0.045f, 0.04f);
                        glm::vec3 shell = glm::mix(ash, rust, glm::smoothstep(0.38f, 0.52f, m)); // ash drifts, rust between
                        shell = glm::mix(shell, soot, glm::smoothstep(0.66f, 0.78f, m));        // soot left in places
                        shell *= 0.85f + 0.3f * burnNoise(v.position * 19.0f);
                        c = glm::mix(c, shell, k * (v.normal.y < -0.3f ? 0.4f : 1.0f));
                    }
                    if (mat == redline::Material::Paint && edge < 0.32f && gutted <= 0.3f) {
                        // The first scorch: still the car's own paint (tinted), going dark brown.
                        // The switch to fixed colours below then falls inside dark paint, where it
                        // doesn't show as a line.
                        v.color *= glm::mix(glm::vec3(1.0f), glm::vec3(0.3f, 0.2f, 0.13f), glm::smoothstep(0.12f, 0.32f, edge));
                    } else if (mat == redline::Material::Paint) {
                        v.color = c;
                        // Still paint, so the burn doesn't cut the body into triangles of two
                        // materials (a material is one per triangle: that left pale, jagged
                        // islands of untouched paint in the soot). uv.x -1: a fixed colour the
                        // car's paint doesn't tint; uv.y -1: a dull satin coat, no clear-coat shine.
                        v.uv = glm::vec2(-1.0f, -1.0f);
                    } else {
                        v.color = c;
                        v.material = float(redline::Material::Plain);
                        v.uv = glm::vec2(0.0f);
                        v.layer = -1.0f;
                    }
                }
                if (mat == redline::Material::Lamp)
                    shattered = true;
            }
        }
        if (mat == redline::Material::CarGlass && gutted > 0.5f) {
            v.material = float(redline::Material::Plain); // the glass gone: an open, burnt-black hole
            v.color = {0.02f, 0.018f, 0.017f};
        } else if (mat == redline::Material::CarGlass && (worst > 0.035f || shattered)) {
            v.material = float(redline::Material::Plain); // shattered safety glass: milky and crazed
            v.color = {0.42f, 0.45f, 0.47f};
        } else if (mat == redline::Material::Lamp && (worst > 0.03f || shattered)) {
            v.material = float(redline::Material::Plain); // smashed light
            v.color = {0.05f, 0.05f, 0.05f};
        }
    }
}

namespace {
// A standing trailer's kingpin plate: about an inch over the highest fifth wheel, as a driver cranks the legs
// so the plate slides in under it. kStandLift: what the sand shoes already lift its nose (CarModels.cpp).
constexpr float kStandAbovePlate = 0.06f;
constexpr float kStandLift = 0.04f;
} // namespace

CarSystem::CarSystem(PhysicsWorld& physics, const std::vector<CarModelData>& models)
    : m_physics(physics), m_models(models)
{
    m_crash = std::make_unique<softbody::CrashSystem>(physics, models);
    for (const CarModelData& md : models)
        if (!md.physics.trailer && md.coupling.z != 0.0f)
            m_highestPlate = std::max(m_highestPlate, md.coupling.y);
}

CarSystem::~CarSystem()
{
    clear();
    m_crash.reset();
}

void CarSystem::clear()
{
    if (m_crash)
        m_crash->finish(m_cars);
    m_cars.clear();
    for (LoadHeap& h : m_heaps)
        if (!h.body.IsInvalid())
            m_physics.removeAndDestroy(h.body);
    m_heaps.clear();
    m_slots.clear();
    m_slotCar.clear();
    m_passing.clear();
    m_crashes.clear();
    m_remembered.active = false;
    lastCarId = 0;
}

vehicles::Capabilities carCapabilities(const CarDesign& d)
{
    using namespace vehicles;
    Capabilities c = kHasEngine | kHeadlights | kHighBeams | kSignals | kWindows | kHood | kInteriorLight | kLocks | kCruise |
                     kParkingBrake;
    c |= d.bed ? kTailgate : kTrunk;
    if (d.sound == EngineSound::Electric)
        c |= kElectric;
    if (d.convertible)
        c |= kConvertible;
    if (d.nitrous)
        c |= kNitrous;
    const Livery service = serviceOf(d);
    if (service == Livery::Police || service == Livery::Ambulance || service == Livery::FireEngine)
        c |= kSiren;
    else if (cityLivery(d.livery))
        c |= kBeacons;
    if (heavyLivery(d.livery))
        c |= kAirHorn;
    if (d.livery == Livery::TowTruck)
        c = (c & ~kTrunk & ~kTailgate) | kTowFlatbed | kWinch;
    // Box bodies, buses and the army's trucks have no trunk lid to pop (their doors are their own).
    if (d.livery == Livery::Ambulance || d.livery == Livery::FireEngine || d.livery == Livery::Garbage ||
        d.livery == Livery::Mixer || d.livery == Livery::SchoolBus || armyLivery(d.livery) || d.livery == Livery::Coroner ||
        d.livery == Livery::Mail || d.livery == Livery::AnimalControl || d.livery == Livery::SnowPlow || d.livery == Livery::Sweeper)
        c &= ~(kTrunk | kTailgate);
    // A quad, the trike or the side-by-side: no windows, hood, dome light, locks or trunk lid. The touring trike
    // keeps its trunk, signals and cruise control; the quads and the side-by-side have none of those.
    if (d.powersport) {
        c &= ~(kWindows | kHood | kInteriorLight | kLocks | kTrunk | kTailgate);
        if (d.frontTrack < 0.1f)
            c |= kTrunk;
        else
            c &= ~(kSignals | kCruise);
    }
    return c;
}

vehicles::VehicleControls carControls(const CarDesign& d)
{
    return vehicles::VehicleControls(vehicles::VehicleClass::Car, carCapabilities(d), d.twoDoors ? 2 : 4, d.roofSeconds);
}

Car::~Car()
{
    // The coupling joins this car's body to the other one's: undo it while both still exist.
    if (towing)
        towing->joint.reset();
    if (hitch)
        hitch->joint.reset();
}

Car* CarSystem::spawnRig(int tractorModel, int trailerModel, uint32_t paint, const glm::vec3& position, float yaw)
{
    if (tractorModel < 0 || tractorModel >= int(m_models.size()) || trailerModel < 0 || trailerModel >= int(m_models.size()))
        return nullptr;
    const CarModelData& tm = m_models[size_t(tractorModel)];
    const CarModelData& rm = m_models[size_t(trailerModel)];
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    // The trailer's kingpin over the tractor's fifth wheel, the two lined up.
    // (A pickup's ball or bed hitch for a caravan: towPoint.)
    const glm::vec3 plateAt = towPoint(tm, rm);
    const glm::vec3 kingpin = position + rot * glm::vec3(0.0f, plateAt.y, plateAt.z);
    const glm::vec3 trailerAt = position + rot * glm::vec3(0.0f, 0.0f, plateAt.z - rm.coupling.z);
    Car* tractor = spawn(tractorModel, paint, position, yaw);
    Car* trailer = spawn(trailerModel, paint / 5u, trailerAt, yaw);
    if (!tractor || !trailer)
        return tractor;
    auto hitch = std::make_shared<Hitch>();
    hitch->tractor = tractor->id;
    hitch->trailer = trailer->id;
    trailer->vehicle->lowerLandingGear(false); // on the road, wound up
    hitch->joint = std::make_unique<redline::physics::FifthWheel>(m_physics, *tractor->vehicle, *trailer->vehicle, kingpin);
    tractor->hitch = hitch;
    trailer->hitch = hitch;
    if (rm.tankFill > 0.0f && rm.tankLoad > 0.0f)
        trailer->slosh = std::make_unique<redline::physics::TankSlosh>(rm.tankLoad, rm.tankFill, rm.tankWidth, rm.tankCentre);
    // A train: each further cart behind the last, its drawbar's eye on the last one's tail pin.
    Car* last = trailer;
    for (int k = 1; k < rm.train && rm.rearPin.z != 0.0f; ++k) {
        const glm::vec3 at = last->current.position + rot * glm::vec3(0.0f, 0.0f, rm.rearPin.z - rm.coupling.z);
        Car* next = spawn(trailerModel, paint / 5u + uint32_t(k), at, yaw);
        if (!next || !couple(*last, *next))
            break;
        last = next;
    }
    return tractor;
}

void CarSystem::uncouple(Car& car)
{
    if (!car.hitch)
        return;
    // Wind the landing gear down first, as a driver does before pulling out from under it.
    if (Car* trailer = byId(car.hitch->trailer); trailer && trailer->vehicle)
        trailer->vehicle->lowerLandingGear(true);
    if (car.hitch->coupled())
        m_letGo.push_back({car.hitch->tractor, car.hitch->trailer});
    car.hitch->joint.reset();
}

bool CarSystem::couple(Car& tractor, Car& trailer)
{
    // (A cart in a train pulls the next by its tail pin: that coupling is its `towing`, its `hitch` the one ahead.)
    const bool cart = tractor.isTrailer();
    const std::shared_ptr<Hitch>& busy = cart ? tractor.towing : tractor.hitch;
    if (!tractor.vehicle || !trailer.vehicle || (busy && busy->coupled()) || (trailer.hitch && trailer.hitch->coupled()))
        return false;
    const CarModelData& tm = m_models[size_t(tractor.model)];
    const CarModelData& rm = m_models[size_t(trailer.model)];
    if ((tm.physics.trailer && tm.rearPin.z == 0.0f) || !rm.physics.trailer)
        return false;
    // Wherever they let each other through for the backing in, the joint's group takes over now.
    for (size_t i = 0; i < m_passing.size(); ++i)
        if (m_passing[i].first == tractor.id || m_passing[i].second == trailer.id) {
            Car* a = byId(m_passing[i].first);
            Car* b = byId(m_passing[i].second);
            if (a && b && a->vehicle && b->vehicle)
                redline::physics::letPassUnder(m_physics, *a->vehicle, *b->vehicle, false);
            m_passing.erase(m_passing.begin() + std::ptrdiff_t(i--));
        }
    // The jaws close on the kingpin over the plate: the joint at the tractor's plate, where the trailer is now.
    const glm::vec3 plate = tractor.current.position + tractor.current.rotation * towPoint(tm, rm);
    auto hitch = std::make_shared<Hitch>();
    hitch->tractor = tractor.id;
    hitch->trailer = trailer.id;
    hitch->joint = std::make_unique<redline::physics::FifthWheel>(m_physics, *tractor.vehicle, *trailer.vehicle, plate);
    (cart ? tractor.towing : tractor.hitch) = hitch;
    trailer.hitch = hitch;
    trailer.vehicle->lowerLandingGear(false); // the driver winds the legs up and pulls away
    if (!trailer.slosh && rm.tankFill > 0.0f && rm.tankLoad > 0.0f)
        trailer.slosh = std::make_unique<redline::physics::TankSlosh>(rm.tankLoad, rm.tankFill, rm.tankWidth, rm.tankCentre);
    return true;
}

void CarSystem::stepCoupling()
{
    // A tractor backing under a standing trailer, the way a driver does it: lined up behind it (within
    // about 20 degrees and half a metre either side), the plate a little under the trailer's kingpin
    // plate. From the moment its tail reaches the trailer's nose the two let each other through; the
    // jaws lock when the kingpin is over the plate's slot, rolling back at walking pace or less.
    std::vector<std::pair<uint32_t, uint32_t>> passing;
    for (auto& t : m_cars) {
        if (!t->vehicle || (t->hitch && t->hitch->coupled()))
            continue;
        const CarModelData& tm = m_models[size_t(t->model)];
        // (A pickup backs onto a caravan's coupler with its ball, or under a fifth wheel's pin box: towPoint.)
        const bool pickup = carCatalogue()[size_t(t->model)].vehicleClass == VehicleClass::Pickup;
        if (tm.physics.trailer || (tm.coupling.z == 0.0f && !pickup))
            continue;
        const glm::vec3 tFwd = t->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
        for (auto& r : m_cars) {
            if (!r->vehicle || r.get() == t.get() || (r->hitch && r->hitch->coupled()))
                continue;
            const CarModelData& rm = m_models[size_t(r->model)];
            if (!rm.physics.trailer || rm.coupling.z == 0.0f || (pickup && tm.coupling.z == 0.0f && rm.hitch == 0) ||
                (tm.coupling.z != 0.0f && rm.hitch != 0))
                continue;
            const glm::vec3 at = towPoint(tm, rm);
            const glm::vec3 plate = t->current.position + t->current.rotation * at;
            // How far behind the plate the tractor's tail reaches (its frame: half its length back from the middle).
            const float tailBehind = at.z + tm.halfExtents.z;
            if (glm::length(plate - r->current.position) > rm.halfExtents.z + tailBehind + 4.0f)
                continue;
            const glm::vec3 rFwd = r->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
            if (glm::dot(tFwd, rFwd) < 0.94f)
                continue;
            // The plate in the trailer's frame: ahead of the kingpin (+) or past it (-), off its line, below it (+).
            const glm::vec3 q = glm::inverse(r->current.rotation) * (plate - r->current.position);
            const float ahead = q.z - rm.coupling.z, off = q.x - rm.coupling.x, under = rm.coupling.y - q.y;
            // (The tail meets the trailer's nose, which overhangs the kingpin, before it's under the kingpin.)
            const float noseAhead = std::max(rm.halfExtents.z + rm.center.z - rm.coupling.z, 0.0f);
            if (std::abs(off) > 0.5f || ahead < -0.6f || ahead > tailBehind + noseAhead + 0.6f || under < -0.12f || under > 0.4f)
                continue;
            passing.push_back({t->id, r->id});
            const glm::vec3 rel = t->vehicle->state().velocity - r->vehicle->state().velocity;
            const bool letGo = std::find(m_letGo.begin(), m_letGo.end(), passing.back()) != m_letGo.end();
            if (!letGo && std::abs(ahead) < 0.08f && std::abs(off) < 0.3f && glm::length(rel) < 2.5f) {
                couple(*t, *r);
                passing.pop_back();
                break;
            }
        }
    }
    // A pair just let go of couples again only once it has parted (driven off, then backed on again).
    m_letGo.erase(std::remove_if(m_letGo.begin(), m_letGo.end(),
                                 [&](const std::pair<uint32_t, uint32_t>& p) { return std::find(passing.begin(), passing.end(), p) == passing.end(); }),
                  m_letGo.end());
    // New pairs let each other through; pairs that drove apart (or coupled) find each other again.
    for (const auto& p : passing)
        if (std::find(m_passing.begin(), m_passing.end(), p) == m_passing.end()) {
            Car* a = byId(p.first);
            Car* b = byId(p.second);
            redline::physics::letPassUnder(m_physics, *a->vehicle, *b->vehicle, true);
        }
    for (const auto& p : m_passing)
        if (std::find(passing.begin(), passing.end(), p) == passing.end()) {
            Car* a = byId(p.first);
            Car* b = byId(p.second);
            const bool joined = a && a->hitch && a->hitch->coupled();
            if (a && b && a->vehicle && b->vehicle && !joined)
                redline::physics::letPassUnder(m_physics, *a->vehicle, *b->vehicle, false);
        }
    m_passing = std::move(passing);
}

Car* CarSystem::coupledTo(const Car& car)
{
    if (!car.hitch || !car.hitch->coupled())
        return nullptr;
    return byId(car.hitch->tractor == car.id ? car.hitch->trailer : car.hitch->tractor);
}

Car* CarSystem::byId(uint32_t id)
{
    for (auto& c : m_cars)
        if (c->id == id)
            return c.get();
    return nullptr;
}

Car* CarSystem::spawn(int model, uint32_t paint, const glm::vec3& position, float yaw, uint64_t slot)
{
    if (model < 0 || model >= int(m_models.size()))
        return nullptr;
    carpacks::loadNow(model); // (a supercar picked straight out: a dev spawn, a car show, a save)
    auto car = std::make_unique<Car>();
    car->id = m_nextId++;
    car->model = model;
    car->paint = carPaint(carCatalogue()[size_t(model)], paint);
    car->paintPick = paint;
    {
        // How dirty it is: most cars a bit (a week of driving), a few just washed, a few filthy.
        uint32_t h = car->id * 2654435761u ^ paint * 40503u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        const float u = float(h & 0xffffu) / 65535.0f;
        car->dirt = u < 0.15f ? 0.0f : std::min(1.0f, 0.12f + 0.75f * u * u);
        // How old and worn: the city's cars are a mix (US cars average ~12 years on the road), a fleet is
        // kept up, and nobody lets a supercar rust.
        h ^= h >> 7;
        h *= 3266489917u;
        h ^= h >> 16;
        const float v = float(h & 0xffffu) / 65535.0f;
        const CarDesign& d = carCatalogue()[size_t(model)];
        car->age = v < 0.3f ? 0 : v < 0.65f ? 1 : v < 0.88f ? 2 : 3;
        if (d.scissorDoors)
            car->age = 0;
        else if (d.livery != Livery::None)
            car->age = std::min(car->age, 1);
        // vvslov's new line: a recent car is clean to lightly used (at most sun-faded and chipped, never rusty or
        // caked); only the old ones (model year before 1990) keep the city's full spread.
        if (d.piecePack && (d.year == 0 || d.year >= 1990)) {
            car->age = std::min(car->age, 1);
            car->dirt = std::min(car->dirt, 0.3f);
        }
        // vvslov's heavy trucks are fleet-kept: road dust, but their chrome and polished tanks clean and
        // smooth (age 1's pitting reads as white specks on big bright metal).
        if (m_models[size_t(model)].heavy)
            car->age = 0;
        // A working machine: its own wear (a little spread, so two diggers side by side differ).
        if (d.workDirt >= 0.0f) {
            car->dirt = std::clamp(d.workDirt * (0.92f + 0.16f * u), 0.0f, 1.0f);
            car->age = std::max(d.workAge, 0);
        }
        // The Collection's cars are kept: washed, waxed, not a speck of rust.
        if (d.oneOff) {
            car->age = 0;
            car->dirt = 0.0f;
        }
    }
    car->slot = slot;
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    const CarModelData& md = m_models[size_t(model)];
    if (md.physics.trailer && md.physics.landingGearReach > 0.0f) {
        // A trailer stands on its landing gear, cranked so its kingpin plate waits just above the highest
        // fifth wheel (vvslov 12-26: wound up, its nose sat on the legs' stubs, too low for any tractor).
        redline::physics::VehicleSettings s = md.physics;
        // (A caravan's jack holds its coupler where it's built, just over its pickup's ball: towPoint.)
        if (!md.hitch)
            s.landingGearReach += std::max(0.0f, m_highestPlate + kStandAbovePlate - (md.coupling.y + kStandLift));
        car->vehicle = std::make_unique<Vehicle>(m_physics, s, position, rot);
        car->vehicle->lowerLandingGear(true);
    } else {
        car->vehicle = std::make_unique<Vehicle>(m_physics, md.physics, position, rot);
    }
    car->current = car->previous = {position, rot};
    car->wheels = car->previousWheels = car->vehicle->wheels();
    car->spawnPosition = position;
    car->controls = carControls(carCatalogue()[size_t(model)]);
    if (slot) {
        m_slots.insert(slot);
        m_slotCar[slot] = car->id;
    }
    m_cars.push_back(std::move(car));
    return m_cars.back().get();
}

void CarSystem::remove(Car* car)
{
    for (size_t i = 0; i < m_cars.size(); ++i)
        if (m_cars[i].get() == car) {
            if (car->slot)
                m_slotCar.erase(car->slot);
            m_cars.erase(m_cars.begin() + std::ptrdiff_t(i));
            return;
        }
}

void CarSystem::setView(const glm::vec3& position, const glm::vec3& forward) { m_crash->setView(position, forward); }

void CarSystem::updateParked(const World& world, const glm::vec3& centre)
{
    m_focus = centre;
    // Tidy away cars far from the player.
    for (size_t i = 0; i < m_cars.size();) {
        Car& c = *m_cars[i];
        if (c.isTrailer() && c.hitch->coupled()) {
            ++i; // goes with its tractor (uncoupled when the tractor goes, then tidied like any car)
            continue;
        }
        const glm::vec3 p = c.current.position;
        const float d = glm::length(glm::vec2(p.x - centre.x, p.z - centre.z));
        const bool lost = p.y < -30.0f;
        if (!c.driven && !c.traffic && !c.keep && c.id == lastCarId && !lost && d > kDespawnRange) {
            // Your last car: remembered where you left it (no collision out here to keep it
            // standing), and put back when you come back for it.
            m_remembered.active = true;
            m_remembered.model = c.model;
            m_remembered.paint = c.paintPick;
            m_remembered.position = p;
            const glm::vec3 f = c.current.rotation * glm::vec3(0, 0, 1);
            m_remembered.yaw = std::atan2(f.x, f.z);
            m_remembered.damage = c.damage;
            if (c.slot)
                m_slotCar.erase(c.slot);
            m_cars.erase(m_cars.begin() + std::ptrdiff_t(i));
            lastCarId = 0;
            continue;
        }
        if (!c.driven && !c.traffic && !c.keep && c.id != playerCarId && (d > kDespawnRange || lost)) {
            if (c.slot) {
                m_slotCar.erase(c.slot);
                // Untouched: the spot shows its parked car again. Moved or dented: it stays empty.
                if (glm::length(p - c.spawnPosition) < 1.0f && c.dents.empty() && !c.crash)
                    m_slots.erase(c.slot);
            }
            m_cars.erase(m_cars.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    // Like GTA, only a handful of wrecks stay around: past kMaxWrecks, the
    // wreck furthest from the player is tidied away (never a car someone is
    // in, a traffic or mission car, or your own last car). Without this a
    // pile-up heap kept growing until the game ran at 2 fps.
    // A wreck in view never vanishes: the furthest out of sight goes, and only past kHardMaxWrecks
    // (all of them in view) the furthest of all.
    for (;;) {
        size_t worst = m_cars.size(), worstSeen = m_cars.size();
        float worstD = -1.0f, worstSeenD = -1.0f;
        int wrecks = 0;
        for (size_t i = 0; i < m_cars.size(); ++i) {
            const Car& c = *m_cars[i];
            if (!c.crash || c.damage < kWreckDamage || c.driven || c.traffic || c.keep || c.id == playerCarId ||
                c.id == lastCarId)
                continue;
            ++wrecks;
            const float d = glm::length(c.current.position - centre);
            if (m_crash->inSight(c.current.position)) {
                if (d > worstSeenD) {
                    worstSeenD = d;
                    worstSeen = i;
                }
            } else if (d > worstD) {
                worstD = d;
                worst = i;
            }
        }
        if (wrecks <= kMaxWrecks)
            break;
        if (worst >= m_cars.size()) {
            if (wrecks <= kHardMaxWrecks || worstSeen >= m_cars.size())
                break;
            worst = worstSeen;
        }
        Car& c = *m_cars[worst];
        if (c.slot)
            m_slotCar.erase(c.slot);
        m_cars.erase(m_cars.begin() + std::ptrdiff_t(worst));
    }
    if (m_slots.size() > 6000) { // wandered a long way: forget old empty spots
        std::unordered_set<uint64_t> keep;
        for (const auto& kv : m_slotCar)
            keep.insert(kv.first);
        m_slots.swap(keep);
    }

    // Spawn the parked cars that have come into range (checked a few times a second).
    if (!parkedCars || --m_scanCountdown > 0)
        return;
    m_scanCountdown = 15;
    const float reach = kPhysicsRange, pitch = world.pitch();
    if (m_remembered.active &&
        glm::length(glm::vec2(m_remembered.position.x - centre.x, m_remembered.position.z - centre.z)) < reach) {
        const glm::vec3 at = m_remembered.position;
        const RayHit hit = m_physics.castRay(at + glm::vec3(0, 3.0f, 0), at - glm::vec3(0, 2.0f, 0));
        if (hit.hit) {
            if (Car* c = spawn(m_remembered.model, m_remembered.paint, glm::vec3(at.x, hit.point.y + 0.05f, at.z), m_remembered.yaw)) {
                c->damage = m_remembered.damage;
                lastCarId = c->id;
            }
            m_remembered.active = false;
        }
    }
    const int maxBlock = world.blocksPerSide() - 1;
    const int bx0 = std::max(int(std::floor((centre.x - reach - world.origin().x) / pitch)), 0);
    const int bx1 = std::min(int(std::floor((centre.x + reach - world.origin().x) / pitch)), maxBlock);
    const int bz0 = std::max(int(std::floor((centre.z - reach - world.origin().y) / pitch)), 0);
    const int bz1 = std::min(int(std::floor((centre.z + reach - world.origin().y) / pitch)), maxBlock);
    int spawned = 0;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            m_scratch.clear();
            parkedCarsForBlock(world, bx, bz, m_scratch);
            for (const ParkedSlot& s : m_scratch) {
                if (m_slots.count(s.id))
                    continue;
                if (glm::length(glm::vec2(s.position.x - centre.x, s.position.z - centre.z)) > reach)
                    continue;
                // Only once the street under it is solid.
                const RayHit hit = m_physics.castRay(s.position + glm::vec3(0, 3.0f, 0), s.position - glm::vec3(0, 1.0f, 0));
                if (!hit.hit || hit.point.y < -0.5f)
                    continue;
                spawn(s.model, s.paint, glm::vec3(s.position.x, hit.point.y + 0.03f, s.position.z), s.yaw, s.id);
                if (++spawned >= 12)
                    return; // spread the work over a few steps
            }
        }
}

std::string& heavyWorkOverride()
{
    static std::string list;
    return list;
}

// Where a job control sits in a model's list (-1: it has none of that name).
static int workIndex(const CarModelData& md, const char* name)
{
    for (size_t k = 0; k < md.workNames.size() && k < 8; ++k)
        if (md.workNames[k] == name)
            return int(k);
    return -1;
}

void CarSystem::stepWork(Car& c, float dt)
{
    const CarModelData& md = m_models[size_t(c.model)];
    if (!md.heavy || !c.vehicle)
        return;
    const auto& vs = c.vehicle->state();
    // The fan on the crank's pulley (about 1.2 times engine speed); the shafts at the wheels' speed through the
    // axle ratio. Wrapped, so they never run out of float.
    if (c.controls.engineRunning())
        c.engineTurn = std::fmod(c.engineTurn + vs.rpm / 60.0f * 360.0f * 1.2f * dt, 360.0f);
    const float wheelRad = vs.forwardSpeed / std::max(md.physics.wheelRadius, 0.2f);
    c.driveTurn = std::fmod(c.driveTurn + glm::degrees(wheelRad) * md.physics.finalDrive * dt + 360.0f, 360.0f);
    // (wrapped only every hundred turns: a track's shoes and rollers run at their own ratios to it, and any wrap shows
    // as a jump of theirs)
    c.wheelTurn = std::fmod(c.wheelTurn + glm::degrees(wheelRad) * dt + 36000.0f, 36000.0f);
    c.wheelRun += double(glm::degrees(wheelRad)) * double(dt);
    // Stills and checks: REDLINE_HEAVY_WORK="loading=1,trunk=1" sets those controls' targets on every heavy car.
    static const char* env = std::getenv("REDLINE_HEAVY_WORK");
    const char* fixed = !heavyWorkOverride().empty() ? heavyWorkOverride().c_str() : env;
    const std::array<float, 8> before = c.work;
    for (size_t k = 0; k < md.workNames.size() && k < c.work.size(); ++k) {
        const std::string& name = md.workNames[k];
        if (name.rfind("arm_", 0) == 0) {
            // A machine's working gear on its levers (-1..1, 0 the rest the files give): the boom, the stick and
            // the bucket about four seconds end to end, an excavator's swing a turn in six (and round and round).
            static const char* kLevers[6] = {"arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2"};
            int lever = 0;
            while (lever < 5 && name != kLevers[lever])
                ++lever;
            const bool wraps = lever == 1 && md.swingWraps;
            c.work[k] += std::clamp(c.levers[size_t(lever)], -1.0f, 1.0f) * (wraps ? 1.0f / 3.0f : 0.5f) * dt;
            if (wraps)
                c.work[k] -= 2.0f * std::floor((c.work[k] + 1.0f) * 0.5f);
            else
                c.work[k] = std::clamp(c.work[k], md.leverLow[size_t(lever)], md.leverHigh[size_t(lever)]);
            if (fixed) {
                const std::string list = fixed;
                const size_t at = list.find(name + "=");
                if (at != std::string::npos && (at == 0 || list[at - 1] == ','))
                    c.work[k] = std::clamp(std::strtof(list.c_str() + at + name.size() + 1, nullptr), -1.0f, 1.0f);
            }
            continue;
        }
        float target = c.workTarget[k], rate = 1.0f / 3.0f;
        if (name == "landing") {
            // The legs stand the trailer up whenever it's off the fifth wheel; about six seconds of cranking.
            target = c.isTrailer() && c.hitch->coupled() && !c.vehicle->landingGearDown() ? 0.0f : 1.0f;
            if (!c.hitch)
                target = 1.0f;
            rate = 1.0f / 6.0f;
        } else if (name == "fifth") {
            // The plate rocks on its trunnions to sit flat under the trailer: its nose-up pitch against the tractor's.
            target = 0.0f;
            if (Car* t = c.hitch && c.hitch->coupled() && !c.isTrailer() ? byId(c.hitch->trailer) : nullptr) {
                const glm::quat rel = glm::conjugate(c.current.rotation) * t->current.rotation;
                const glm::vec3 f = rel * glm::vec3(0.0f, 0.0f, 1.0f);
                float degrees = 9.0f;
                for (const PiecePart& p : md.parts)
                    if (p.driver == PieceDriver::Work && p.which == int(k))
                        degrees = std::max(p.degrees, 1.0f);
                target = std::clamp(glm::degrees(std::atan2(f.y, f.z)) / degrees, -1.0f, 1.0f);
            }
            rate = 4.0f;
        } else if (name == "hoist") {
            // A dump body: up while its trunk switch is on (the lever in the cab), once the tarp is rolled off.
            const auto job = c.jobs.find(name);
            target = job != c.jobs.end() ? job->second : c.controls.trunk() > 0.5f ? 1.0f : 0.0f;
            if (const int t = workIndex(md, "tarp"); t >= 0 && c.work[size_t(t)] > 0.05f)
                target = std::min(target, c.work[k]);
            rate = 1.0f / 14.0f; // (about fourteen seconds to full tip on a tandem's hoist)
        } else if (name == "tarp") {
            // Over the load whenever it's carrying one and the body is down (the law on gravel); off to tip.
            const int h = workIndex(md, "hoist"), f = workIndex(md, "fill");
            const auto fj = c.jobs.find("fill");
            const bool loaded = f < 0 || (fj != c.jobs.end() ? fj->second > 0.1f : !c.dumped);
            const auto job = c.jobs.find("hoist");
            const bool wanted = job != c.jobs.end() ? job->second > 0.01f : c.controls.trunk() > 0.5f;
            const bool tipping = h >= 0 && (wanted || c.work[size_t(h)] > 0.01f);
            target = loaded && !tipping ? 1.0f : 0.0f;
            rate = 1.0f / 8.0f;
        } else if (name == "chute") {
            // A mixer's chute: unfolded, swung to the kerb and lowered while its trunk switch is on (or its crew pours).
            target = c.controls.trunk() > 0.5f ? 1.0f : 0.0f;
            rate = 1.0f / 10.0f;
        } else if (name == "drum") {
            // The drum (its turn, 0..1 wrapped): ~3 rpm carrying, ~12 rpm backwards to pour down the chute.
            const int ch = workIndex(md, "chute");
            const bool pouring = ch >= 0 && c.work[size_t(ch)] > 0.95f;
            const auto job = c.jobs.find("drum_rpm");
            const float rpm = job != c.jobs.end() ? job->second : pouring ? -12.0f : c.controls.engineRunning() ? 3.0f : 0.0f;
            c.work[k] = c.work[k] + rpm / 60.0f * dt;
            c.work[k] -= std::floor(c.work[k]);
            continue;
        } else if (name.rfind("spin_", 0) == 0) {
            // Brooms, augers, a spinner, a winch drum, a siren's rotor (their turn, 0..1 wrapped): as fast as the
            // crew runs them (revolutions a minute; a still's --heavy-work sets the turn itself).
            const auto job = c.jobs.find(name);
            const float rpm = job != c.jobs.end() ? job->second : 0.0f;
            if (fixed) {
                const std::string list = fixed;
                const size_t at = list.find(name + "=");
                if (at != std::string::npos && (at == 0 || list[at - 1] == ',')) {
                    c.work[k] = std::strtof(list.c_str() + at + name.size() + 1, nullptr);
                    continue;
                }
            }
            c.work[k] = c.work[k] + rpm / 60.0f * dt;
            c.work[k] -= std::floor(c.work[k]);
            continue;
        } else if (name == "lift") {
            // A pusher axle: down under a load, up when it's empty (and the tyres spared).
            const int f = workIndex(md, "fill");
            target = f >= 0 && c.work[size_t(f)] < 0.25f ? 1.0f : 0.0f;
            rate = 1.0f / 4.0f;
        } else if (name == "fill") {
            // The load: out over the tail once the body's well up, and the truck's that much lighter.
            if (const int h = workIndex(md, "hoist"); h >= 0 && c.work[size_t(h)] > 0.7f && c.workStarted)
                c.dumped = true; // (a new truck comes loaded, whatever its body's doing)
            target = c.dumped ? 0.0f : 1.0f;
            rate = 1.0f / 15.0f; // (a tandem's load of stone runs out in about fifteen seconds once it breaks loose)
            if (const int ch = workIndex(md, "chute"); ch >= 0) {
                // A mixer: the drum empties down the chute, eight yards in about three minutes.
                target = !c.workStarted ? 1.0f : c.work[size_t(ch)] > 0.95f ? 0.0f : c.work[k];
                rate = 1.0f / 180.0f;
            }
        }
        if (const auto it = c.jobs.find(name); it != c.jobs.end() && name != "hoist") {
            target = it->second;
            rate = std::max(rate, 1.0f / 3.0f);
        }
        if (name == "outriggers" || name == "boom" || name == "slew" || name == "reach") {
            // A crane, in a safe order: beams out and jacks down before the boom leaves its rest, the boom up
            // past 27 degrees before it swings (over the cab), sections in and the turret home before it comes
            // down, and the boom down before the legs come up. Its trunk switch sets it to work; a crew drives it.
            const auto job = c.jobs.find(name);
            const bool wanted = c.jobs.count("outriggers") ? c.jobs["outriggers"] > 0.5f : c.controls.trunk() > 0.5f;
            auto at = [&](const char* n) { const int i = workIndex(md, n); return i >= 0 ? c.work[size_t(i)] : 0.0f; };
            target = job != c.jobs.end() ? job->second : 0.0f;
            rate = 1.0f / 8.0f;
            if (name == "outriggers") {
                target = wanted || at("boom") > 0.01f ? 1.0f : 0.0f;
                rate = 1.0f / 6.0f;
            } else if (name == "boom") {
                if (job == c.jobs.end())
                    target = wanted ? 0.53f : 0.0f;
                if (at("outriggers") < 0.98f)
                    target = 0.0f;
                if (target < c.work[k] && (std::abs(at("slew")) > 0.01f || at("reach") > 0.01f))
                    target = c.work[k];
                rate = 1.0f / 12.0f;
            } else if (name == "slew") {
                if (job != c.jobs.end() && !wanted)
                    target = 0.0f;
                if (at("boom") < 27.0f / 76.0f || at("reach") > 0.05f && job == c.jobs.end())
                    target = c.work[k];
                rate = 1.0f / 20.0f; // (a turn in twenty seconds)
            } else {
                if (job == c.jobs.end())
                    target = wanted && std::abs(at("slew")) < 0.01f ? 0.3f : 0.0f;
                if (at("boom") < 0.1f)
                    target = 0.0f;
                rate = 1.0f / 10.0f;
            }
        }
        if (fixed) {
            const std::string list = fixed;
            const size_t at = list.find(name + "=");
            if (at != std::string::npos && (at == 0 || list[at - 1] == ',')) {
                target = std::strtof(list.c_str() + at + name.size() + 1, nullptr);
                rate = 1000.0f; // (a still: there at once)
            }
        }
        if (name == "pack")
            rate = 1000.0f; // (a garbage truck's packing cycle: its crew runs the stroke, 1 is back at rest like 0)
        c.work[k] += std::clamp(target - c.work[k], -rate * dt, rate * dt);
        if (!c.workStarted)
            c.work[k] = target; // (a new truck: as it is, not winding there)
    }
    c.levers = {};
    // A bus kneeling at a stop: its front kerb-side (right) corner let down on its air bag, the body lowered by
    // raising where that wheel's spring meets it. (Not on a crashed bus: its wheel mounts are bent already.)
    if (const int kn = workIndex(md, "kneel"); kn >= 0 && md.kneel > 0.0f && !c.crash && c.vehicle) {
        const float down = md.kneel * c.work[size_t(kn)];
        if (std::abs(down - c.kneeled) > 0.002f || (down == 0.0f && c.kneeled != 0.0f)) {
            c.vehicle->setWheelAlignment(1, glm::vec3(0.0f, down, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            c.vehicle->setWheelAlignment(0, glm::vec3(0.0f, down * 0.35f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            c.kneeled = down;
        }
    }
    // What left the body this step goes out over the tail (or down the chute) and onto the road.
    c.pourRate = 0.0f;
    if (const int f = workIndex(md, "fill"); f >= 0) {
        const float fill = c.work[size_t(f)];
        if (c.workStarted && c.lastFill > fill + 1e-6f && dt > 0.0f)
            pour(c, (c.lastFill - fill) * carCatalogue()[size_t(c.model)].pourVolume, dt);
        c.lastFill = fill;
    }
    c.workStarted = true;
    // A body's load gone (or put in): the physics carries what's in it, in steps of a quarter.
    if (const int f = workIndex(md, "fill"); f >= 0) {
        const CarDesign& d = carCatalogue()[size_t(c.model)];
        const float fill = std::round(c.work[size_t(f)] * 4.0f) / 4.0f;
        if (d.cargoMass > 0.0f && std::abs(fill - c.loadCarried) > 0.01f) {
            const float empty = d.physics.mass - d.cargoMass, load = d.cargoMass * fill, mass = empty + load;
            c.vehicle->setLoad(mass, (empty * d.emptyComHeight + load * d.loadComHeight) / mass,
                               (empty * d.emptyComForward + load * d.loadComForward) / mass);
            c.loadCarried = fill;
        }
    }
    // A lever stops when the tool would go into the ground, a wall or a car: each of its corners from where it was
    // to where it's going, against everything but the machine itself (stills set the pose outright).
    if (md.levers && !md.toolTips.empty() && !fixed && c.work != before) {
        OneOffPose was, now;
        for (size_t k = 0; k < was.work.size(); ++k) {
            was.work[k] = before[k];
            now.work[k] = c.work[k];
        }
        std::vector<glm::mat3> t0, t1;
        std::vector<glm::vec3> s0, s1;
        posePieces(md, was, t0, s0);
        posePieces(md, now, t1, s1);
        std::vector<JPH::BodyID> self{c.vehicle->body()};
        for (const auto& [piece, at] : md.toolTips) {
            if (size_t(piece) >= t0.size() || size_t(piece) >= t1.size())
                continue;
            const glm::vec3 from = c.current.position + c.current.rotation * (t0[size_t(piece)] * at + s0[size_t(piece)]);
            const glm::vec3 to = c.current.position + c.current.rotation * (t1[size_t(piece)] * at + s1[size_t(piece)]);
            if (glm::dot(to - from, to - from) <= 1e-8f)
                continue;
            // A centimetre short of anything (so the car settling never leaves it just inside a face).
            const glm::vec3 reach = to + glm::normalize(to - from) * 0.01f;
            RayHit hit = m_physics.castBullet(from, reach, self);
            // A corner already in something may come out of it: up out of the ground under it (a blade resting a
            // little into the dirt; past the ground, the rest of the way still counts), or back out of a wall.
            const size_t own = self.size();
            for (int tries = 0; hit.hit && hit.fraction <= 1e-4f && tries < 3; ++tries) {
                const RayHit down = m_physics.castBullet(from + glm::vec3(0.0f, 0.5f, 0.0f), from, self);
                const bool ground = down.hit && down.fraction > 1e-4f && down.body == hit.body && to.y >= from.y - 1e-4f;
                if (!ground) {
                    const RayHit back = m_physics.castBullet(reach, from, self);
                    if (!(back.hit && back.fraction > 1e-4f && back.body == hit.body))
                        break; // (still in it, or further in)
                }
                self.push_back(hit.body);
                hit = m_physics.castBullet(from, reach, self);
            }
            self.resize(own);
            if (hit.hit) {
                for (size_t k = 0; k < md.workNames.size() && k < c.work.size(); ++k)
                    if (md.workNames[k].rfind("arm_", 0) == 0)
                        c.work[k] = before[k];
                break;
            }
        }
    }
}

// A hook on its rope: a weight on a line that only pulls (it swings, and slackens if it's pushed up), in the
// wind, bumping off whatever it meets (the ground, a wall, its own machine, a car driving into it, which shoves
// it along). Its top is wherever the pose has carried the rope's end (the boom tip), so it swings when the
// machine drives, turns, or moves its boom.
void CarSystem::stepSway(Car& c, float dt)
{
    const CarModelData& md = m_models[size_t(c.model)];
    if (md.dangles <= 0 || md.parts.empty() || dt <= 0.0f)
        return;
    OneOffPose pose;
    for (size_t k = 0; k < pose.work.size(); ++k)
        pose.work[k] = c.work[k];
    pose.steer = c.wheels[0].steerAngle;
    std::vector<glm::mat3> turn;
    std::vector<glm::vec3> shift;
    posePieces(md, pose, turn, shift);
    const size_t n = size_t(md.dangles);
    const bool fresh = c.swayAt.size() != n;
    if (fresh) {
        c.swayAt.assign(n, glm::vec3(0.0f));
        c.swayWas.assign(n, glm::vec3(0.0f));
        c.sway.assign(n, glm::vec3(0.0f, -1.0f, 0.0f));
    }
    const glm::vec3 pos = c.current.position;
    const glm::quat rot = c.current.rotation;
    const float time = float(m_stepCount) * dt;
    for (size_t i = 0; i < md.parts.size(); ++i) {
        const PiecePart& q = md.parts[i];
        if (q.driver != PieceDriver::Dangle || q.which < 0 || size_t(q.which) >= n || i >= turn.size())
            continue;
        const size_t k = size_t(q.which);
        const float rope = glm::length(q.hang - q.pivot);
        if (rope < 1e-3f)
            continue;
        const glm::vec3 top = pos + rot * (turn[i] * q.pivot + shift[i]); // (its own turn keeps its pivot put)
        glm::vec3& at = c.swayAt[k];
        glm::vec3& was = c.swayWas[k];
        if (fresh || glm::length(at - top) > rope * 3.0f + 5.0f) {
            at = was = top + glm::vec3(0.0f, -rope, 0.0f); // (a new car, or one moved bodily: hanging still)
        }
        // Gravity, and the wind dragging it toward the air's own speed (a block of about half a tonne: slow).
        const glm::vec3 v = (at - was) / dt;
        const glm::vec3 wind = windAt(at, time);
        const glm::vec3 accel = glm::vec3(0.0f, -9.81f, 0.0f) + 0.06f * (wind - v);
        glm::vec3 next = at + (at - was) * 0.9985f + accel * (dt * dt);
        // The rope: no longer than it is (it doesn't stretch; it slackens).
        glm::vec3 d = next - top;
        if (glm::length(d) > rope)
            next = top + glm::normalize(d) * rope;
        // What it meets on the way, or along its rope (a car come into it): it stops at the surface, and rebounds a
        // little off it, carried along by whatever was moving into it.
        glm::vec3 newWas = at;
        auto bump = [&](const redline::physics::RayHit& hit) {
            const glm::vec3 nrm = glm::dot(hit.normal, hit.normal) > 1e-6f ? glm::normalize(hit.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
            glm::vec3 vel = (next - at) / dt;
            glm::vec3 push(0.0f);
            if (!hit.body.IsInvalid())
                push = toGlm(m_physics.bodies().GetLinearVelocity(hit.body));
            const float into = glm::dot(vel - push, nrm);
            if (into < 0.0f)
                vel -= 1.25f * into * nrm;
            next = hit.point + nrm * 0.12f;
            newWas = next - vel * dt;
        };
        const redline::physics::RayHit move = m_physics.castBullet(at, next);
        if (move.hit && move.fraction > 1e-4f)
            bump(move);
        else {
            const redline::physics::RayHit line = m_physics.castBullet(top, next);
            if (line.hit && line.fraction > 0.05f && line.fraction < 0.999f)
                bump(line);
        }
        d = next - top;
        if (glm::length(d) > rope)
            next = top + glm::normalize(d) * rope;
        was = newWas;
        at = next;
        const glm::vec3 hang = glm::conjugate(rot) * (at - top);
        c.sway[k] = glm::length(hang) > 1e-4f ? glm::normalize(hang) : glm::vec3(0.0f, -1.0f, 0.0f);
    }
}

// A cone of loose stone stands at its angle of repose (crushed stone about 37 degrees); wet concrete (a 4 in slump)
// spreads out about 12 cm deep, a little more as it piles.
float LoadHeap::radius() const
{
    if (kind == 2)
        return std::sqrt(std::max(volume, 0.0f) / (3.14159265f * 0.12f)) * 0.9f + 0.1f;
    return std::cbrt(3.0f * std::max(volume, 0.0f) / (3.14159265f * 0.754f));
}

float LoadHeap::height() const
{
    return kind == 2 ? 0.12f : radius() * 0.754f; // (tan 37)
}

void CarSystem::pour(Car& c, float volume, float dt)
{
    const CarModelData& md = m_models[size_t(c.model)];
    const CarDesign& d = carCatalogue()[size_t(c.model)];
    if (d.pourKind == 0 || volume <= 0.0f)
        return;
    OneOffPose pose;
    for (size_t k = 0; k < pose.work.size(); ++k)
        pose.work[k] = c.work[k];
    std::vector<glm::mat3> turn;
    std::vector<glm::vec3> shift;
    posePieces(md, pose, turn, shift);
    auto pieceIndex = [&](const std::string& n) {
        for (size_t i = 0; i < md.parts.size(); ++i)
            if (md.parts[i].name == n)
                return int(i);
        return -1;
    };
    const int p = pieceIndex(d.pourPiece);
    if (p < 0 || size_t(p) >= turn.size())
        return;
    const glm::quat rot = c.current.rotation;
    auto world = [&](int piece, const glm::vec3& at) { return c.current.position + rot * (turn[size_t(piece)] * at + shift[size_t(piece)]); };
    const glm::vec3 local = turn[size_t(p)] * d.pourPoint + shift[size_t(p)];
    c.pourAt = c.current.position + rot * local;
    c.pourRate = volume / dt;
    if (d.pourKind == 1) {
        // Off the end of the floor, down its slope: a body at 35-49 degrees lets it go at about a metre a second.
        const glm::vec3 slope = turn[size_t(p)] * glm::vec3(0.0f, 0.0f, -1.0f);
        c.pourVelocity = rot * (slope * 1.2f);
    } else {
        // Down the chute: from the drum's mouth, over the chute's hinges, off its lip at walking pace.
        const int c1 = pieceIndex("chute_1"), c2 = pieceIndex("chute_2");
        c.pourPath[0] = c1 >= 0 ? world(c1, md.parts[size_t(c1)].pivot) : c.pourAt;
        c.pourPath[1] = c2 >= 0 ? world(c2, md.parts[size_t(c2)].pivot) : c.pourAt;
        // (The lip: the chute's far end as handed over, unfolded straight on from the first length. The second
        // length is modelled folded back over the first, so its own pose would put the lip at the hinge.)
        if (c2 >= 0) {
            const glm::vec3 run = c.pourPath[1] - c.pourPath[0];
            const float reach = glm::length(d.pourPoint - md.parts[size_t(c2)].pivot);
            if (glm::length(run) > 1e-3f)
                c.pourAt = c.pourPath[1] + glm::normalize(run) * reach;
        }
        c.pourPath[2] = c.pourAt;
        const glm::vec3 run = c.pourPath[2] - c.pourPath[1];
        c.pourVelocity = glm::length(run) > 1e-3f ? glm::normalize(run) * 1.0f : glm::vec3(0.0f);
    }
    // Where it lands: below the lip, the heap leaning away from the truck (it builds out behind as it runs).
    const glm::vec3 back = rot * glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 below(c.pourAt.x, c.current.position.y, c.pourAt.z);
    for (LoadHeap& h : m_heaps)
        if (h.kind == d.pourKind && glm::length(glm::vec2(h.at.x - below.x, h.at.z - below.z)) < std::max(h.radius() * 1.3f, 1.6f)) {
            h.volume += volume;
            h.age = 0.0f;
            return;
        }
    LoadHeap h;
    h.kind = d.pourKind;
    h.volume = volume;
    h.at = below + back * (d.pourKind == 1 ? 1.5f : 0.3f);
    if (m_heaps.size() >= 12) {
        if (!m_heaps.front().body.IsInvalid())
            m_physics.removeAndDestroy(m_heaps.front().body);
        m_heaps.erase(m_heaps.begin());
    }
    m_heaps.push_back(h);
}

void CarSystem::stepHeaps(float dt)
{
    for (LoadHeap& h : m_heaps)
        h.age += dt;
    for (auto it = m_heaps.begin(); it != m_heaps.end();)
        if (it->age > LoadHeap::kStays) {
            if (!it->body.IsInvalid())
                m_physics.removeAndDestroy(it->body);
            it = m_heaps.erase(it);
        } else
            ++it;
    // A stone heap is solid: a cone (its foot a little inside the drawn one's rough edge). Made once it has grown a
    // fifth past its last body, and not while it still touches the truck that's tipping it (it would shove it).
    for (LoadHeap& h : m_heaps) {
        if (h.kind != 1 || h.volume < 0.05f || h.volume < h.bodyVolume * 1.2f)
            continue;
        const float r = h.radius(), height = h.height();
        bool clear = true;
        for (const auto& c : m_cars) {
            const float reach = m_models[size_t(c->model)].halfExtents.z + 0.5f;
            if (glm::length(glm::vec2(c->current.position.x - h.at.x, c->current.position.z - h.at.z)) < reach + r)
                for (float t : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
                    const glm::vec3 q = c->current.position + c->current.rotation * glm::vec3(0.0f, 0.0f, t * (reach - 0.5f));
                    if (glm::length(glm::vec2(q.x - h.at.x, q.z - h.at.z)) < r + m_models[size_t(c->model)].halfExtents.x)
                        clear = false;
                }
        }
        if (!clear && h.age < 0.5f)
            continue; // (still pouring onto it, against the truck: wait)
        if (!clear)
            continue;
        JPH::Array<JPH::Vec3> points;
        for (int i = 0; i < 12; ++i) {
            const float a = float(i) * 6.2831853f / 12.0f;
            points.push_back(JPH::Vec3(std::cos(a) * r * 0.92f, 0.0f, std::sin(a) * r * 0.92f));
            points.push_back(JPH::Vec3(std::cos(a) * r * 0.35f, height * 0.62f, std::sin(a) * r * 0.35f));
        }
        points.push_back(JPH::Vec3(0.0f, height * 0.95f, 0.0f));
        const auto shape = JPH::ConvexHullShapeSettings(points, 0.02f).Create();
        if (shape.HasError())
            continue;
        if (!h.body.IsInvalid())
            m_physics.removeAndDestroy(h.body);
        h.body = m_physics.addStatic(shape.Get(), h.at);
        h.bodyVolume = h.volume;
    }
}

void CarSystem::beforePhysics(Car* driven, const DriverInput& input, float dt)
{
    ++m_stepCount;
    stepHeaps(dt);
    stepCoupling();
    for (auto& c : m_cars) {
        c->previous = c->current;
        c->previousWheels = c->wheels;
        stepWork(*c, dt);
        stepSway(*c, dt);
        const bool player = c.get() == driven;
        if (player)
            c->aiDriving = false;
        if (c->isTrailer() && c->hitch->coupled()) {
            // A trailer: its brakes on the tractor's air line.
            c->aiDriving = false;
            c->driven = false;
            if (Car* t = byId(c->hitch->tractor))
                c->vehicle->tow(*t->vehicle, dt); // (a cart on a drawbar turns its front axle as it's pulled)
            else
                c->vehicle->park();
            if (c->slosh)
                c->slosh->update(m_physics, c->vehicle->body(), dt);
            c->headlights = false; // (its lamps are on the tractor's circuit: main.cpp's draw)
            continue;
        }
        c->driven = player || c->aiDriving;
        if (c->slosh)
            c->slosh->update(m_physics, c->vehicle->body(), dt);
        vehicles::VehicleControls& vc = c->controls;
        if (c->aiDriving && !vc.engineRunning())
            vc.setRunning(true); // traffic drives with its engine on
        const auto& vs = c->vehicle->state();
        if (player || c->aiDriving || vc.engineRunning() || vc.hazards() || vc.signal() != 0) {
            // The switches: motors, the flasher, the engine catching, the automatic headlights.
            vehicles::ControlStepInput ci;
            ci.dt = dt;
            ci.speed = vs.forwardSpeed;
            ci.steer = player ? input.steer : c->aiInput.steer;
            ci.reversing = vs.reversing;
            ci.driverIn = c->driven;
            ci.playerDriving = player;
            ci.ambientLight = m_daylight;
            ci.heavyRain = m_heavyRain;
            ci.covered = covered && (player || c->aiDriving) ? covered(c->current.position) : false;
            ci.engineHealth = 1.0f - std::clamp(c->damage, 0.0f, 1.0f);
            ci.seed = c->id * 7919u + uint32_t(m_stepCount);
            vc.step(ci);
        }
        if (player) {
            // The engine must be running to drive: no power otherwise (the car still rolls and steers).
            DriverInput in = input;
            // Pressing the throttle in a car that's switched off turns the key (as in a push-button car
            // with the foot on the pedal): it cranks, catches, then drives. A stalled one needs the key again.
            if (vc.engine() == vehicles::EngineState::Off && input.throttle > 0.3f && vc.has(vehicles::kHasEngine)) {
                vc.command(vehicles::Command::EngineStart);
            }
            if (!vc.engineRunning()) {
                in.throttle = 0.0f;
                in.noPower = true; // nor backwards on the brake key (vvslov 12-26: it reversed before the engine caught)
            }
            // Cruise control holds the speed until the brake (or a crash) cancels it.
            if (vc.cruiseSpeed() > 0.0f) {
                if (in.brake > 0.05f || in.handbrake)
                    vc.cancelCruise();
                else if (in.throttle < 0.05f)
                    in.throttle = std::clamp((vc.cruiseSpeed() - vs.forwardSpeed) * 0.35f + 0.18f, 0.0f, 1.0f);
            }
            c->vehicle->drive(in, dt);
        } else if (c->aiDriving)
            c->vehicle->drive(c->aiInput, dt);
        else
            c->vehicle->park();
        // Headlights: the player's (and a car left running) follow its switch, traffic switches on at dusk.
        if (player || (!c->aiDriving && vc.engineRunning()))
            c->headlights = vc.headlightsOn();
        else if (!c->aiDriving && vc.lightMode() == vehicles::LightMode::On)
            c->headlights = true; // switched on and left parked: lit, engine or not (VehicleControls)
        else
            c->headlights = c->driven && m_night;
    }
}

void CarSystem::finishCrashes() { m_crash->finish(m_cars); }
void CarSystem::rebuildCrashStructures() { m_crash->rebuildStructures(m_cars); }

void CarSystem::bulletHit(Car& car, const glm::vec3& localPoint) { m_crash->bullet(car, localPoint); }

void CarSystem::afterPhysics(float dt)
{
    for (auto& c : m_cars) {
        c->vehicle->afterPhysics();
        const VehicleState& s = c->vehicle->state();
        c->current = {s.position, s.rotation};
        c->wheels = c->vehicle->wheels();
        // Road grime builds up with the miles (filthy in a few hundred km of town driving).
        c->dirt = std::min(1.0f, c->dirt + std::abs(s.forwardSpeed) * dt / 400000.0f);
        // The doors: a damped swing toward open or shut (a hand pushing it, the check strap
        // slowing it at the end), then held a moment before swinging shut again.
        for (size_t k = 0; k < 4; ++k) {
            if (c->doorHold[k] > 0.0f && (c->doorHold[k] -= dt) <= 0.0f)
                c->doorTarget[k] = 0.0f;
            const float stiff = 38.0f, damp = 2.0f * 0.85f * std::sqrt(stiff);
            c->doorSpeed[k] += ((c->doorTarget[k] - c->door[k]) * stiff - c->doorSpeed[k] * damp) * dt;
            c->door[k] = std::clamp(c->door[k] + c->doorSpeed[k] * dt, 0.0f, 1.0f);
            if (c->door[k] <= 0.0f && c->doorSpeed[k] < 0.0f)
                c->doorSpeed[k] = 0.0f; // shut: it lands on the latch
        }
        for (const redline::physics::TyreEvent& e : c->vehicle->takeTyreEvents())
            if (m_tyreEvents.size() < 64)
                m_tyreEvents.push_back({c->id, e});
    }
    m_stepCrashes.clear();
    for (const Impact& hit : m_physics.takeImpacts()) {
        Car* a = find(hit.a);
        Car* b = find(hit.b);
        if (!a && !b)
            continue;
        // A person (a walking stand-in moved by hand, or a ragdoll) can't crumple a car: a teleported or
        // shoved stand-in reads as a massless wall closing at tens of m/s and would tear the car apart.
        const auto person = [&](JPH::BodyID id) {
            if (id.IsInvalid())
                return false;
            const JPH::ObjectLayer l = m_physics.bodies().GetObjectLayer(id);
            return l == Layers::Character || l == Layers::Ragdoll;
        };
        if ((a && person(hit.b)) || (b && person(hit.a)))
            continue;
        if (a)
            addDent(*a, hit.point, -hit.normal, hit.speed);
        if (b)
            addDent(*b, hit.point, hit.normal, hit.speed);
        // The big picture: the soft-body crash (crumple zones, parts, wheels, engine).
        if (a)
            m_crash->impact(*a, hit.point, hit.normal, hit.relativeVelocity, hit.speed, hit.massB, hit.b);
        if (b)
            m_crash->impact(*b, hit.point, -hit.normal, -hit.relativeVelocity, hit.speed, hit.massA, hit.a);
        CrashEvent e;
        e.position = hit.point;
        e.speed = hit.speed;
        e.glass = hit.speed > 11.0f;
        e.involvesPlayer = (a && a->id == playerCarId) || (b && b->id == playerCarId);
        e.carA = a ? a->id : 0;
        e.carB = b ? b->id : 0;
        if (m_crashes.size() < 64)
            m_crashes.push_back(e);
        m_stepCrashes.push_back(e);
    }
    m_crash->update(m_cars, m_focus, dt);
    for (const CrashEvent& e : m_crash->takeEvents())
        if (m_crashes.size() < 64)
            m_crashes.push_back(e);
}

void CarSystem::addDent(Car& car, const glm::vec3& worldPoint, const glm::vec3& worldDirection, float speed)
{
    if (speed < 2.5f)
        return; // a nudge: no mark
    const glm::quat inv = glm::inverse(car.current.rotation);
    Dent d;
    d.point = inv * (worldPoint - car.current.position);
    const glm::vec3 dir = inv * worldDirection;
    if (!(glm::dot(dir, dir) > 1e-12f) || !std::isfinite(d.point.x + d.point.y + d.point.z))
        return; // no direction (or a bad contact): a NaN dent would poison every vertex near it
    d.direction = glm::normalize(dir);
    d.depth = std::clamp(0.009f * (speed - 2.0f), 0.004f, 0.17f);
    d.radius = std::clamp(0.3f + 0.035f * speed, 0.3f, 0.85f);
    if (speed > 4.0f) { // the soft-body crash does the big shapes: this is just the local crease
        d.depth = std::min(d.depth, 0.045f);
        d.radius = std::min(d.radius, 0.5f);
    }
    for (Dent& e : car.dents)
        if (glm::length(e.point - d.point) < 0.25f) {
            e.depth = std::min(std::max(e.depth, d.depth) + 0.3f * std::min(e.depth, d.depth), 0.22f);
            e.radius = std::max(e.radius, d.radius);
            const glm::vec3 both = e.direction + d.direction; // (two opposite hits cancel out: keep the first)
            if (glm::dot(both, both) > 1e-6f)
                e.direction = glm::normalize(both);
            d.depth = 0.0f;
            break;
        }
    if (d.depth > 0.0f) {
        if (car.dents.size() >= 32) {
            auto smallest = std::min_element(car.dents.begin(), car.dents.end(),
                                             [](const Dent& x, const Dent& y) { return x.depth < y.depth; });
            *smallest = d;
        } else {
            car.dents.push_back(d);
        }
    }
    car.damage = std::min(1.0f, car.damage + d.depth * 2.5f + 0.004f * speed);
    ++car.damageVersion;
}

Car* CarSystem::nearest(const glm::vec3& point, float reach)
{
    Car* best = nullptr;
    float bestD = reach;
    for (auto& c : m_cars) {
        // Distance to the car's footprint, not its centre (a pickup is 6 m long).
        const CarDesign& d = carCatalogue()[size_t(c->model)];
        if (trailerLivery(d.livery) || d.physics.trailer)
            continue; // nothing to get into

        const glm::vec3 local = glm::inverse(c->current.rotation) * (point - c->current.position);
        const glm::vec2 q{std::max(std::abs(local.x) - d.width * 0.5f, 0.0f), std::max(std::abs(local.z) - d.length * 0.5f, 0.0f)};
        const float dist = glm::length(q);
        if (dist < bestD && std::abs(local.y) < 3.0f) {
            bestD = dist;
            best = c.get();
        }
    }
    return best;
}

Car* CarSystem::find(JPH::BodyID body)
{
    if (body.IsInvalid())
        return nullptr;
    for (auto& c : m_cars)
        if (c->vehicle->body() == body)
            return c.get();
    return nullptr;
}

std::vector<CarTyreEvent> CarSystem::takeTyreEvents()
{
    std::vector<CarTyreEvent> out;
    out.swap(m_tyreEvents);
    return out;
}

std::vector<CrashEvent> CarSystem::takeCrashes()
{
    std::vector<CrashEvent> out;
    out.swap(m_crashes);
    return out;
}

int powersportModelAt(const glm::vec3& at)
{
    static const std::vector<int> models = [] {
        std::vector<int> out;
        const auto& cat = carCatalogue();
        for (size_t i = 0; i < cat.size(); ++i)
            if (cat[i].powersport && !cat[i].hidden)
                out.push_back(int(i));
        return out;
    }();
    if (models.empty())
        return -1;
    // One kerb spot in ~250 (a hash of where it is, metre by metre).
    uint32_t h = uint32_t(int32_t(std::floor(at.x))) * 73856093u ^ uint32_t(int32_t(std::floor(at.z))) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    if (h % 250u != 0u)
        return -1;
    return models[(h / 250u) % models.size()];
}

int commercialModelAt(float u, float chance)
{
    if (u >= chance)
        return -1;
    static const std::vector<int> vans = [] {
        std::vector<int> out;
        const auto& cat = carCatalogue();
        for (size_t i = 0; i < cat.size(); ++i)
            if (cat[i].commercial && !cat[i].hidden)
                out.push_back(int(i));
        return out;
    }();
    if (vans.empty())
        return -1;
    const int m = vans[std::min(size_t(u / chance * float(vans.size())), vans.size() - 1)];
    if (!carpacks::ready(m)) {
        carpacks::request(m);
        return -1;
    }
    return m;
}

int exoticModelAt(const World& world, glm::vec2 p, float u, float chance)
{
    if (u >= chance)
        return -1;
    const District* d = world.districtAt(p);
    if (!d)
        return -1;
    static const char* const wealthy[] = {"mile", "ring", "gold", "linden", "beverly"};
    if (std::none_of(std::begin(wealthy), std::end(wealthy), [&](const char* id) { return std::strcmp(id, d->id) == 0; }))
        return -1;
    static const std::vector<int> exotics = [] {
        std::vector<int> out;
        const auto& cat = carCatalogue();
        for (size_t i = 0; i < cat.size(); ++i)
            if (cat[i].exotic && !cat[i].hidden)
                out.push_back(int(i));
        return out;
    }();
    if (exotics.empty())
        return -1;
    const int m = exotics[std::min(size_t(u / chance * float(exotics.size())), exotics.size() - 1)];
    // Its light copy is read on a worker the first time one is picked; until it is in, an everyday car stands in.
    if (!carpacks::ready(m)) {
        carpacks::request(m);
        return -1;
    }
    return m;
}

} // namespace sandbox
