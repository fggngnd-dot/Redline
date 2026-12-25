#include "showroom/VehicleShowroom.h"

#include "Cars.h"
#include "Island.h"
#include "Simulation.h"
#include "Surfaces.h"
#include "bikes/Bikes.h"

#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace sandbox::showroom {

namespace {

// The hall's numbers (metres).
constexpr float kMaxRow = 150.0f;    // a row wraps onto the next past this width
constexpr float kSideGap = 2.4f;     // between two vehicles side by side (doors open, walk between)
constexpr float kAisle = 11.0f;      // the drive lane in front of each row
constexpr float kMargin = 16.0f;     // the lane all round, inside the walls
constexpr float kFrontApron = 26.0f; // the open floor by the doors
constexpr float kWall = 1.0f;        // wall and roof thickness
constexpr float kLampStep = 14.0f;   // the ceiling lamps' grid
// How high over the water the floor is: well above anything on the lake, well under the clouds.
constexpr float kFloorAboveWater = 160.0f;

glm::vec3 rowColour(size_t i)
{
    // A stripe colour for each row (cycled), so a row is easy to tell from the next one across the hall.
    static const glm::vec3 c[] = {{0.85f, 0.18f, 0.16f}, {0.95f, 0.62f, 0.10f}, {0.20f, 0.62f, 0.30f}, {0.16f, 0.42f, 0.86f},
                                  {0.62f, 0.26f, 0.78f}, {0.10f, 0.70f, 0.72f}, {0.90f, 0.40f, 0.62f}, {0.80f, 0.80f, 0.80f}};
    return c[i % (sizeof c / sizeof c[0])];
}

struct Item {
    bool bike;
    int model;
    float length, width;
};

} // namespace

ShowroomLayout layoutShowroom()
{
    ShowroomLayout out;
    const std::vector<CarDesign>& cat = carCatalogue();
    // The groups: each vehicle class in the enum's order, then bicycles and scooters, then motorbikes.
    std::vector<std::pair<std::string, std::vector<Item>>> groups;
    std::vector<VehicleClass> groupClass;
    float tallest = 0.0f;
    for (int c = 1; c < int(VehicleClass::Count); ++c) {
        std::vector<Item> items;
        for (size_t m = 0; m < cat.size(); ++m) {
            const CarDesign& d = cat[m];
            if (int(d.vehicleClass) != c || d.hidden || d.slug == "reserved")
                continue;
            items.push_back({false, int(m), std::max(d.length, 1.5f), std::max(d.width, 1.0f)});
            tallest = std::max(tallest, d.roofHeight);
        }
        if (!items.empty()) {
            groups.push_back({vehicleClassName(VehicleClass(c)), std::move(items)});
            groupClass.push_back(VehicleClass(c));
        }
    }
    {
        const auto& bikes = bikes::bikeCatalogue();
        std::vector<Item> pedal, motor;
        for (size_t m = 0; m < bikes.size(); ++m) {
            const bikes::BikeDesign& d = bikes[m];
            const bool engine = d.kind == bikes::BikeKind::Moped || d.kind == bikes::BikeKind::Motorbike || d.kind == bikes::BikeKind::DirtBike;
            const float len = std::max(1.2f, d.wheelbase + d.frontRadius + d.rearRadius);
            (engine ? motor : pedal).push_back({true, int(m), len, std::max(0.7f, d.barWidth + 0.15f)});
        }
        if (!pedal.empty()) {
            groups.push_back({"Bicycles & scooters", std::move(pedal)});
            groupClass.push_back(VehicleClass::None);
        }
        if (!motor.empty()) {
            groups.push_back({"Motorbikes", std::move(motor)});
            groupClass.push_back(VehicleClass::None);
        }
    }
    // Rows from the front of the hall (z = kFrontApron) back: each vehicle side by side, nose to the aisle in
    // front of its row (toward -z), centred in the row's depth.
    float z = kFrontApron;
    float width = 0.0f;
    for (size_t g = 0; g < groups.size(); ++g) {
        const std::vector<Item>& items = groups[g].second;
        size_t i = 0;
        int part = 0;
        while (i < items.size()) {
            // As many as fit across.
            size_t j = i;
            float x = kMargin, depth = 0.0f;
            while (j < items.size() && (j == i || x + items[j].width <= kMargin + kMaxRow)) {
                x += items[j].width + kSideGap;
                depth = std::max(depth, items[j].length);
                ++j;
            }
            ShowroomRow row;
            row.name = groups[g].first;
            if (part > 0)
                row.name += " (" + std::to_string(part + 1) + ")";
            row.vehicleClass = groupClass[g];
            row.colour = rowColour(g);
            z += kAisle;
            row.z0 = z;
            row.z1 = z + depth;
            x = kMargin;
            for (size_t k = i; k < j; ++k) {
                const Item& it = items[k];
                ShowroomSlot s;
                s.bike = it.bike;
                s.model = it.model;
                // Nose toward the aisle (-z), the front of each vehicle lined up along the row's front edge.
                s.position = {x + it.width * 0.5f, 0.0f, row.z0 + it.length * 0.5f};
                s.yaw = glm::pi<float>();
                out.slots.push_back(s);
                x += it.width + kSideGap;
            }
            row.x1 = x - kSideGap;
            row.count = j - i;
            width = std::max(width, row.x1);
            out.rows.push_back(row);
            z = row.z1;
            i = j;
            ++part;
        }
    }
    out.size = {std::max(width, 60.0f) + kMargin, std::max(14.0f, tallest + 9.0f), z + kAisle + kMargin};
    // Each row centred across the hall (a short row sits in the middle, by the doors' line of sight).
    size_t at = 0;
    for (ShowroomRow& r : out.rows) {
        const float shift = std::floor((out.size.x - kMargin - r.x1) * 0.5f);
        r.x0 = kMargin + shift;
        r.x1 += shift;
        for (size_t k = 0; k < r.count; ++k)
            out.slots[at + k].position.x += shift;
        at += r.count;
    }
    return out;
}

VehicleShowroom::VehicleShowroom() = default;
VehicleShowroom::~VehicleShowroom() = default;

int VehicleShowroom::open(Simulation& sim)
{
    if (m_open)
        return int(m_cars.size() + m_bikes.size());
    m_layout = layoutShowroom();
    const glm::vec3 size = m_layout.size;
    // Where: the spot in Lake Kaskaw furthest from any shore, within 9 km of the middle of the map (far out
    // there floats lose their precision: lights and shadows go blocky).
    const Island& island = sim.world().island();
    glm::vec2 best{0.0f};
    float bestShore = 0.0f;
    for (float x = -9000.0f; x <= 9000.0f; x += 250.0f)
        for (float zz = -9000.0f; zz <= 9000.0f; zz += 250.0f) {
            const glm::vec2 p{x, zz};
            if (!island.inLake(p))
                continue;
            const float d = -island.shoreDistance(p);
            if (d > bestShore) {
                bestShore = d;
                best = p;
            }
        }
    m_origin = {best.x - size.x * 0.5f, kWaterLevel + kFloorAboveWater, best.y - size.z * 0.5f};

    // The hall: polished concrete floor, a stripe and a pad for every row, plain walls, a ceiling of lamp panels.
    const Surfaces& sf = surfaces();
    redline::MeshBuilder mb;
    const glm::vec3 o = m_origin;
    mb.texture = sf.concrete; // (polished concrete mirrors every lamp panel as a white slab)
    mb.quadXZ(o.x, o.z, o.x + size.x, o.z + size.z, o.y, glm::vec3(0.55f, 0.56f, 0.58f), redline::Material::Interior);
    mb.texture = -1;
    for (const ShowroomRow& r : m_layout.rows) {
        // A painted stripe along the front of the row, and the row's pad a shade darker than the floor.
        mb.quadXZ(o.x + r.x0 - 1.0f, o.z + r.z0 - 0.9f, o.x + r.x1 + 1.0f, o.z + r.z0 - 0.5f, o.y + 0.004f, r.colour,
                  redline::Material::Interior);
        mb.quadXZ(o.x + r.x0 - 1.0f, o.z + r.z0 - 0.5f, o.x + r.x1 + 1.0f, o.z + r.z1 + 0.6f, o.y + 0.002f,
                  glm::vec3(0.36f, 0.37f, 0.39f), redline::Material::Interior);
    }
    mb.texture = sf.concreteWall;
    const glm::vec3 wallColour(0.78f, 0.78f, 0.80f);
    mb.box({o.x - kWall, o.y - 0.5f, o.z - kWall}, {o.x, o.y + size.y, o.z + size.z + kWall}, wallColour, redline::Material::Interior);
    mb.box({o.x + size.x, o.y - 0.5f, o.z - kWall}, {o.x + size.x + kWall, o.y + size.y, o.z + size.z + kWall}, wallColour,
           redline::Material::Interior);
    mb.box({o.x, o.y - 0.5f, o.z - kWall}, {o.x + size.x, o.y + size.y, o.z}, wallColour, redline::Material::Interior);
    mb.box({o.x, o.y - 0.5f, o.z + size.z}, {o.x + size.x, o.y + size.y, o.z + size.z + kWall}, wallColour, redline::Material::Interior);
    mb.texture = sf.ceiling;
    mb.box({o.x - kWall, o.y + size.y, o.z - kWall}, {o.x + size.x + kWall, o.y + size.y + kWall, o.z + size.z + kWall},
           glm::vec3(0.62f, 0.62f, 0.64f), redline::Material::Interior, false);
    mb.texture = -1;
    // A dark skirting band round the walls.
    mb.box({o.x, o.y, o.z}, {o.x + 0.06f, o.y + 0.9f, o.z + size.z}, glm::vec3(0.12f), redline::Material::Interior);
    mb.box({o.x + size.x - 0.06f, o.y, o.z}, {o.x + size.x, o.y + 0.9f, o.z + size.z}, glm::vec3(0.12f), redline::Material::Interior);
    mb.box({o.x, o.y, o.z}, {o.x + size.x, o.y + 0.9f, o.z + 0.06f}, glm::vec3(0.12f), redline::Material::Interior);
    mb.box({o.x, o.y, o.z + size.z - 0.06f}, {o.x + size.x, o.y + 0.9f, o.z + size.z}, glm::vec3(0.12f), redline::Material::Interior);
    // Lamp panels on a grid, each a glowing slab just under the ceiling.
    m_lamps.clear();
    const float ly = o.y + size.y - 0.08f;
    for (float x = kLampStep * 0.5f; x < size.x; x += kLampStep)
        for (float zz = kLampStep * 0.5f; zz < size.z; zz += kLampStep) {
            mb.box({o.x + x - 2.4f, ly, o.z + zz - 0.35f}, {o.x + x + 2.4f, ly + 0.08f, o.z + zz + 0.35f}, glm::vec3(2.0f, 1.95f, 1.85f),
                   redline::Material::Emissive, false);
            m_lamps.push_back({o.x + x, ly - 0.3f, o.z + zz});
        }
    m_hallData = std::move(mb.data());
    m_hall.reset();

    // Solid: the floor, the four walls and the roof.
    auto addBox = [&](const glm::vec3& lo, const glm::vec3& hi) {
        JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3((hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f));
        m_bodies.push_back(sim.physics().addStatic(shape.GetPtr(), (lo + hi) * 0.5f));
    };
    addBox({o.x - kWall, o.y - 1.0f, o.z - kWall}, {o.x + size.x + kWall, o.y, o.z + size.z + kWall});
    addBox({o.x - kWall, o.y, o.z - kWall}, {o.x, o.y + size.y, o.z + size.z + kWall});
    addBox({o.x + size.x, o.y, o.z - kWall}, {o.x + size.x + kWall, o.y + size.y, o.z + size.z + kWall});
    addBox({o.x, o.y, o.z - kWall}, {o.x + size.x, o.y + size.y, o.z});
    addBox({o.x, o.y, o.z + size.z}, {o.x + size.x, o.y + size.y, o.z + size.z + kWall});
    addBox({o.x - kWall, o.y + size.y, o.z - kWall}, {o.x + size.x + kWall, o.y + size.y + kWall, o.z + size.z + kWall});
    sim.physics().optimizeBroadPhase();

    m_open = true;
    spawnAll(sim);
    return int(m_cars.size() + m_bikes.size());
}

void VehicleShowroom::spawnAll(Simulation& sim)
{
    for (size_t i = 0; i < m_layout.slots.size(); ++i) {
        const ShowroomSlot& s = m_layout.slots[i];
        const glm::vec3 at = m_origin + s.position + glm::vec3(0.0f, 0.05f, 0.0f);
        if (s.bike) {
            if (bikes::Bike* b = sim.bikes().spawnParked(s.model, at, s.yaw))
                m_bikes.push_back(b->id);
        } else if (Car* c = sim.cars().spawn(s.model, uint32_t(i * 7 + 3), at, s.yaw)) {
            c->keep = true; // never tidied away, however far the player drives
            c->dirt = 0.0f;
            c->age = 0; // as new
            m_cars.push_back(c->id);
        }
    }
}

void VehicleShowroom::removeAll(Simulation& sim)
{
    const Car* mine = sim.playerCar();
    for (uint32_t id : m_cars)
        if (Car* c = sim.cars().byId(id); c && c != mine && !(mine && c->hitch && sim.cars().coupledTo(*c) == mine))
            sim.cars().remove(c);
    m_cars.clear();
    const bikes::Bike* myBike = sim.playerBike();
    for (uint32_t id : m_bikes) {
        bikes::Bike* found = nullptr;
        for (const auto& b : sim.bikes().bikes())
            if (b->id == id)
                found = b.get();
        if (found && found != myBike)
            sim.bikes().remove(found);
    }
    m_bikes.clear();
}

void VehicleShowroom::close(Simulation& sim)
{
    if (!m_open)
        return;
    removeAll(sim);
    for (JPH::BodyID b : m_bodies)
        sim.physics().removeAndDestroy(b);
    m_bodies.clear();
    m_hall.reset();
    m_hallData = {};
    m_lamps.clear();
    m_open = false;
}

int VehicleShowroom::reset(Simulation& sim)
{
    if (!m_open)
        return 0;
    removeAll(sim);
    spawnAll(sim);
    return int(m_cars.size() + m_bikes.size());
}

bool VehicleShowroom::contains(const glm::vec3& p) const
{
    if (!m_open)
        return false;
    const glm::vec3 l = p - m_origin;
    return l.x >= 0.0f && l.z >= 0.0f && l.x <= m_layout.size.x && l.z <= m_layout.size.z && l.y >= -2.0f && l.y <= m_layout.size.y;
}

glm::vec3 VehicleShowroom::entrance() const { return m_origin + glm::vec3(m_layout.size.x * 0.5f, 0.05f, 6.0f); }

float VehicleShowroom::entranceYaw() const { return 0.0f; }

bool VehicleShowroom::rowSpot(const std::string& name, glm::vec3& at, float& yaw) const
{
    for (const ShowroomRow& r : m_layout.rows)
        if (r.name == name) {
            at = m_origin + glm::vec3(std::max(r.x0 - 3.0f, 3.0f), 0.05f, r.z0 - kAisle * 0.5f);
            yaw = 0.0f; // facing the row
            return true;
        }
    return false;
}

void VehicleShowroom::draw(const glm::vec3& camera, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
                           std::vector<redline::IndoorVolume>& rooms) const
{
    if (!m_open)
        return;
    if (!m_hall)
        m_hall = std::make_unique<redline::Mesh>(m_hallData);
    redline::MeshInstance hall;
    hall.mesh = m_hall.get();
    out.push_back(hall);
    if (!contains(camera))
        return; // from outside (flying by) only the box: nobody should see it anyway
    // Inside: the room's light in place of the sun and sky, and the lamps nearest the camera.
    redline::IndoorVolume room;
    room.box.min = m_origin + glm::vec3(0.0f, -0.5f, 0.0f);
    room.box.max = m_origin + m_layout.size;
    room.light = glm::vec3(1.0f, 0.96f, 0.9f) * 1.6f;
    rooms.insert(rooms.begin(), room);
    for (const glm::vec3& p : m_lamps) {
        if (glm::length(glm::vec2(p.x - camera.x, p.z - camera.z)) > 90.0f)
            continue;
        redline::LocalLight l;
        l.position = p;
        l.radius = m_layout.size.y + 8.0f;
        l.color = glm::vec3(1.0f, 0.95f, 0.88f) * 2.2f;
        l.direction = {0.0f, -1.0f, 0.0f};
        l.cosOuter = std::cos(glm::radians(75.0f));
        l.cosInner = std::cos(glm::radians(40.0f));
        lights.push_back(l);
    }
}

} // namespace sandbox::showroom
