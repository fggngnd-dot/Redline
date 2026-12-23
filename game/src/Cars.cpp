#include "Cars.h"
#include "PeriodTraffic.h"
#include "Random.h"
#include "springfield/Square.h"
#include "vehicles/softbody/CrashSystem.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <cmath>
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

void applyDents(const redline::MeshData& original, const std::vector<Dent>& dents, redline::MeshData& out)
{
    out.vertices = original.vertices;
    if (out.indices.size() != original.indices.size())
        out.indices = original.indices;
    out.origin = original.origin;
    out.bounds = original.bounds;
    for (redline::Vertex& v : out.vertices) {
        glm::vec3 offset(0.0f), tilt(0.0f);
        float worst = 0.0f;
        bool shattered = false;
        for (const Dent& d : dents) {
            const glm::vec3 r = v.position - d.point;
            const float dist = glm::length(r);
            shattered |= dist < d.shatter;
            if (dist >= d.radius)
                continue;
            const float f = 1.0f - dist / d.radius;
            offset += d.direction * (d.depth * f * f);
            // The panel now slopes into the dent: tilt the normal toward its middle.
            if (dist > 1e-4f)
                tilt -= r / dist * (2.0f * d.depth * f / d.radius);
            worst = std::max(worst, d.depth * f);
        }
        if (worst <= 0.0f && !shattered)
            continue;
        if (worst > 0.0f) {
            v.position += offset;
            v.normal = glm::normalize(v.normal + tilt * 1.5f);
        }
        const auto mat = redline::Material(int(v.material + 0.5f));
        if (mat == redline::Material::CarGlass && (worst > 0.035f || shattered)) {
            v.material = float(redline::Material::Plain); // shattered safety glass: milky and crazed
            v.color = {0.42f, 0.45f, 0.47f};
        } else if (mat == redline::Material::Lamp && (worst > 0.03f || shattered)) {
            v.material = float(redline::Material::Plain); // smashed light
            v.color = {0.05f, 0.05f, 0.05f};
        }
    }
}

CarSystem::CarSystem(PhysicsWorld& physics, const std::vector<CarModelData>& models)
    : m_physics(physics), m_models(models)
{
    m_crash = std::make_unique<softbody::CrashSystem>(physics, models);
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
    m_slots.clear();
    m_slotCar.clear();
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
    // A service vehicle whose own model has them (tools/cars/reworked/gear.py): the back doors, and what it works.
    if (d.reworked)
        switch (d.livery) {
        case Livery::AnimalControl: case Livery::NewsVan: case Livery::IceCream: case Livery::RoadCrew: case Livery::SnowPlow: case Livery::SchoolBus: case Livery::Sweeper: case Livery::FireEngine: case Livery::Garbage: case Livery::Army: case Livery::ArmyApc:
            c |= kEquipment;
            [[fallthrough]];
        case Livery::Ambulance: case Livery::Mail: case Livery::Coroner:
            c = (c & ~kTrunk & ~kTailgate) | kRearDoors;
            break;
        case Livery::DumpTruck: case Livery::Mixer: case Livery::BoomTruck:
            c = (c & ~kTrunk & ~kTailgate) | kEquipment;
            break;
        default: break;
        }
    return c;
}

vehicles::VehicleControls carControls(const CarDesign& d)
{
    vehicles::VehicleControls c(vehicles::VehicleClass::Car, carCapabilities(d), d.twoDoors ? 2 : 4, d.roofSeconds);
    vehicles::Workings w;
    switch (d.livery) {
    case Livery::AnimalControl: w.gear = "Kennels"; w.in = "Closed"; w.out = "Open"; w.putOut = "OPEN"; w.putIn = "CLOSE"; w.powered = false; break;
    case Livery::NewsVan:
        w.gear = d.liveryVariant == 3 ? "Satellite dish" : "Mast"; // (KTV 32's truck has the dish)
        w.in = "Down"; w.out = "Up"; w.putOut = "RAISE"; w.putIn = "LOWER"; w.gearSeconds = 18.0f;
        break;
    case Livery::IceCream: w.gear = "Serving window"; w.in = "Closed"; w.out = "Open"; w.putOut = "OPEN"; w.putIn = "CLOSE"; w.powered = false; break;
    case Livery::RoadCrew: w.rear = "Box lids"; w.rearSeconds = 5.0f; w.gear = "Arrow board"; w.in = "Folded"; w.out = "Up"; w.putOut = "RAISE"; w.putIn = "FOLD"; break;
    case Livery::SnowPlow: w.rear = "Load covers"; w.rearSeconds = 5.0f; w.gear = "Plow and wing"; w.in = "Up"; w.out = "Down"; w.putOut = "LOWER"; w.putIn = "RAISE"; w.moving = true; break;
    case Livery::SchoolBus: w.rear = "Emergency door"; w.gear = "Stop arm"; w.in = "Folded"; w.putOut = "SWING OUT"; w.putIn = "FOLD"; w.gearSeconds = 1.5f; break;
    case Livery::FireEngine: w.rear = "Lockers"; w.rearSeconds = 3.0f; w.gear = "Ladder rack"; w.in = "Up"; w.out = "Down"; w.putOut = "LOWER"; w.putIn = "RAISE"; w.gearSeconds = 7.0f; break;
    case Livery::DumpTruck: w.gear = "Dump body"; w.in = "Down"; w.out = "Tipped"; w.putOut = "TIP"; w.putIn = "LOWER"; w.gearSeconds = 16.0f; break;
    case Livery::Mixer: w.gear = "Chute"; w.in = "Folded"; w.out = "Out"; w.putOut = "SWING OUT"; w.putIn = "FOLD"; w.gearSeconds = 9.0f; break;
    case Livery::ArmyApc: w.gear = "Door ram"; w.in = "Up"; w.out = "Out"; w.putOut = "LOWER"; w.putIn = "RAISE"; w.gearSeconds = 6.0f; break;
    case Livery::Army: w.rear = "Tailgate"; w.gear = "Roof hatch"; w.in = "Closed"; w.out = "Open"; w.putOut = "OPEN"; w.putIn = "CLOSE"; w.gearSeconds = 3.0f; w.powered = false; break;
    case Livery::BoomTruck: w.gear = "Crane"; w.in = "Stowed"; w.out = "Up"; w.putOut = "SET UP"; w.putIn = "STOW"; w.gearSeconds = 40.0f; break;
    case Livery::Garbage: w.rear = "Tailgate"; w.rearSeconds = 14.0f; w.gear = "Packer"; w.in = "Ready"; w.out = "Packed"; w.putOut = "PACK"; w.putIn = "BACK"; w.gearSeconds = 12.0f; break;
    case Livery::Sweeper: w.rear = "Hopper"; w.rearSeconds = 12.0f; w.gear = "Brooms"; w.in = "Up"; w.out = "Sweeping"; w.putOut = "LOWER"; w.putIn = "RAISE"; w.gearSeconds = 2.0f; w.moving = true; break;
    default: break;
    }
    c.setWorkings(w);
    return c;
}

Car::~Car()
{
    // The coupling joins this car's body to the other one's: undo it while both still exist.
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
    const glm::vec3 kingpin = position + rot * glm::vec3(0.0f, tm.coupling.y, tm.coupling.z);
    const glm::vec3 trailerAt = position + rot * glm::vec3(0.0f, 0.0f, tm.coupling.z - rm.coupling.z);
    Car* tractor = spawn(tractorModel, paint, position, yaw);
    Car* trailer = spawn(trailerModel, paint / 5u, trailerAt, yaw);
    if (!tractor || !trailer)
        return tractor;
    auto hitch = std::make_shared<Hitch>();
    hitch->tractor = tractor->id;
    hitch->trailer = trailer->id;
    hitch->joint = std::make_unique<redline::physics::FifthWheel>(m_physics, *tractor->vehicle, *trailer->vehicle, kingpin);
    tractor->hitch = hitch;
    trailer->hitch = hitch;
    if (rm.tankFill > 0.0f && rm.tankLoad > 0.0f)
        trailer->slosh = std::make_unique<redline::physics::TankSlosh>(rm.tankLoad, rm.tankFill, rm.tankWidth, rm.tankCentre);
    return tractor;
}

void CarSystem::uncouple(Car& car)
{
    if (!car.hitch)
        return;
    // Wind the landing gear down first, as a driver does before pulling out from under it.
    if (Car* trailer = byId(car.hitch->trailer); trailer && trailer->vehicle)
        trailer->vehicle->lowerLandingGear(true);
    car.hitch->joint.reset();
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
        // The Collection's cars are kept: washed, waxed, not a speck of rust.
        if (d.oneOff) {
            car->age = 0;
            car->dirt = 0.0f;
        }
    }
    car->slot = slot;
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    car->vehicle = std::make_unique<Vehicle>(m_physics, m_models[size_t(model)].physics, position, rot);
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
    for (;;) {
        size_t worst = m_cars.size();
        float worstD = -1.0f;
        int wrecks = 0;
        for (size_t i = 0; i < m_cars.size(); ++i) {
            const Car& c = *m_cars[i];
            if (!c.crash || c.damage < kWreckDamage || c.driven || c.traffic || c.keep || c.id == playerCarId ||
                c.id == lastCarId)
                continue;
            ++wrecks;
            const float d = glm::length(c.current.position - centre);
            if (d > worstD) {
                worstD = d;
                worst = i;
            }
        }
        if (wrecks <= kMaxWrecks || worst >= m_cars.size())
            break;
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

void CarSystem::beforePhysics(Car* driven, const DriverInput& input, float dt)
{
    ++m_stepCount;
    for (auto& c : m_cars) {
        c->previous = c->current;
        c->previousWheels = c->wheels;
        // A trailer's legs wind down in a second and a half (and stand that way when nothing's pulling it).
        c->legsDown = std::clamp(c->legsDown + (c->vehicle->landingGearDown() ? dt : -dt) / 1.5f, 0.0f, 1.0f);
        const bool player = c.get() == driven;
        if (player)
            c->aiDriving = false;
        if (c->isTrailer() && c->hitch->coupled()) {
            // A trailer: its brakes on the tractor's air line.
            c->aiDriving = false;
            c->driven = false;
            if (Car* t = byId(c->hitch->tractor))
                c->vehicle->tow(*t->vehicle, dt);
            else
                c->vehicle->park();
            if (c->slosh)
                c->slosh->update(m_physics, c->vehicle->body(), dt);
            c->headlights = false;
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
            if (!vc.engineRunning())
                in.throttle = 0.0f;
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
    d.direction = glm::normalize(inv * worldDirection);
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
            e.direction = glm::normalize(e.direction + d.direction);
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
        if (trailerLivery(d.livery))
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

} // namespace sandbox
