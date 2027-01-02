#include "showroom/VehicleShowroom.h"

#include "CarPacks.h"
#include "Cars.h"
#include "Island.h"
#include "Simulation.h"
#include "Surfaces.h"
#include "bikes/Bikes.h"
#include "water/BoatMeshes.h"
#include "water/BoatPacks.h"
#include "water/Boats.h"

#include <redline/MeshBuilder.h>
#include <redline/Profiler.h>
#include <redline/Neon.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cctype>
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
constexpr int kMaxLamps = 40;        // spot lights from the nearest lamps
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
    std::string name = {}, detail = {};
    bool boat = false;
    glm::vec2 centre{0.0f}; // a boat: the middle of its footprint in its hull frame (x, z)
    float lift = 0.0f;      // a boat: how high its hull frame's origin stands off the floor
};

// The boats' sizes, from their drawn hulls (worked out once: building them takes a moment).
const std::vector<ShowroomLayout::BoatSize>& boatSizes()
{
    static std::vector<ShowroomLayout::BoatSize> sizes;
    if (sizes.empty())
        for (size_t m = 0; m < water::boatCatalogue().size(); ++m) {
            // The model's frame, in the hull frame (keel at 0), else the hull's numbers.
            const water::BoatDesign& d = water::boatCatalogue()[m];
            const water::BoatPackInfo* info = d.pack.empty() ? nullptr : water::boatPackInfo(d.pack);
            glm::vec3 lo(1e9f), hi(-1e9f);
            if (info) {
                lo = info->hullLo + info->packToHull(d.keel);
                hi = info->hullHi + info->packToHull(d.keel);
            } else {
                const water::HullShape& h = water::boatCatalogue()[m].hull;
                lo = {-h.beam * 0.5f, 0.0f, -h.length * 0.5f};
                hi = {h.beam * 0.5f, h.depth + h.sheerRise, h.length * 0.5f};
            }
            ShowroomLayout::BoatSize b{hi.x - lo.x, hi.z - lo.z, lo.y, hi.y, {(lo.x + hi.x) * 0.5f, (lo.z + hi.z) * 0.5f}};
            // The cradle's stations, 28% of the length either side of the middle, and how low the hull comes there
            // (its keel, not the shafts, props and rudders hanging below it aft).
            b.arm = std::min(b.width * 0.32f, 1.6f);
            for (int k = 0; k < 2; ++k) {
                b.stationZ[k] = b.centre.y + (k == 0 ? -0.28f : 0.28f) * b.length;
                // (From the hull the physics floats: the same shape as the model's below the waterline.)
                const water::HullModel& hull = water::boatHull(int(m));
                const float len = std::max(hull.shape.length, 0.1f);
                const water::HullModel::Station st = hull.station(std::clamp(b.stationZ[k] / len + 0.5f, 0.0f, 1.0f));
                float keel = st.keelY, bilge = 1e9f;
                for (float y = st.keelY; y <= st.sheerY && bilge > 1e8f; y += 0.02f)
                    if (water::HullModel::halfWidthAt(st, y) >= b.arm)
                        bilge = y;
                b.keelAt[k] = keel < 1e8f ? keel : lo.y;
                b.bilgeAt[k] = bilge < 1e8f ? bilge : b.keelAt[k];
            }
            sizes.push_back(b);
        }
    return sizes;
}

// A quad seen from both sides (the plaque's parts are thin: whichever way they're wound, they show).
void twoSided(redline::MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
              const glm::vec3& colour)
{
    mb.quad(a, b, c, d, colour, redline::Material::Interior);
    mb.quad(a, d, c, b, colour, redline::Material::Interior);
}

// Single-stroke capitals laid on a plate, each stroke a thin strip, `height` tall (shrunk to fit `maxWidth`),
// centred on `origin` (the line's bottom middle) along `right`, standing up along `up`, just proud along `normal`.
void letters(redline::MeshBuilder& mb, const std::string& text, float height, float maxWidth, const glm::vec3& origin,
             const glm::vec3& right, const glm::vec3& up, const glm::vec3& normal, const glm::vec3& colour)
{
    float w = 0.0f;
    const std::vector<std::vector<glm::vec3>> lines = redline::neon::strokeText(text, redline::neon::Lettering::Block, 1.0f, &w);
    if (w <= 0.0f)
        return;
    const float scale = std::min(height, maxWidth / w);
    const float half = std::max(0.07f * scale, 0.003f); // half the stroke's width
    const glm::vec3 base = origin + normal * 0.004f;
    for (const auto& line : lines)
        for (size_t i = 1; i < line.size(); ++i) {
            const glm::vec2 a = glm::vec2(line[i - 1].x - w * 0.5f, line[i - 1].y) * scale;
            const glm::vec2 b = glm::vec2(line[i].x - w * 0.5f, line[i].y) * scale;
            glm::vec2 d = b - a;
            const float len = glm::length(d);
            d = len > 1e-6f ? d / len : glm::vec2(1.0f, 0.0f);
            const glm::vec2 n(-d.y, d.x);
            auto at = [&](glm::vec2 p) { return base + right * p.x + up * p.y; };
            const glm::vec2 a0 = a - d * half, b0 = b + d * half; // ends pushed out, so strokes meet at corners
            // Front only (wound counter-clockwise seen along -normal): from behind the plate hides them, so no
            // mirror-writing shows through the back.
            mb.quad(at(a0 - n * half), at(b0 - n * half), at(b0 + n * half), at(a0 + n * half), colour, redline::Material::Interior);
        }
}

// A plaque on a post standing at `foot` (world, on the floor): a dark plate leaning back toward the row (+z),
// read from the aisle (looking +z, which puts +x on the reader's left), with a strip of the row's colour.
void addPlaque(redline::MeshBuilder& mb, const glm::vec3& foot, float width, const std::string& name, const std::string& detail,
               const glm::vec3& colour)
{
    const glm::vec3 metal(0.10f), plate(0.035f, 0.036f, 0.04f);
    mb.box(foot + glm::vec3(-0.15f, 0.0f, -0.12f), foot + glm::vec3(0.15f, 0.03f, 0.12f), metal, redline::Material::Interior);
    mb.box(foot + glm::vec3(-0.035f, 0.03f, -0.035f), foot + glm::vec3(0.035f, 0.92f, 0.035f), metal, redline::Material::Interior);
    const float tilt = glm::radians(40.0f), h = 0.36f; // leaning back from upright
    const glm::vec3 right(-1.0f, 0.0f, 0.0f), up(0.0f, std::cos(tilt), std::sin(tilt));
    const glm::vec3 normal = glm::cross(right, up); // toward the reader in the aisle, and up
    const glm::vec3 mid = foot + glm::vec3(0.0f, 0.95f, 0.0f);
    const glm::vec3 lo = mid - up * (h * 0.5f), hi = mid + up * (h * 0.5f), hw = right * (width * 0.5f);
    // The plate: a thin slab (front, back and edges), so it reads as a plaque from every side and nothing shows through.
    const glm::vec3 back = -normal * 0.025f;
    mb.quad(lo - hw, lo + hw, hi + hw, hi - hw, plate, redline::Material::Interior);                               // front
    mb.quad(lo + hw + back, lo - hw + back, hi - hw + back, hi + hw + back, plate, redline::Material::Interior);   // back
    mb.quad(hi - hw, hi + hw, hi + hw + back, hi - hw + back, plate, redline::Material::Interior);                 // top
    mb.quad(lo + hw, lo - hw, lo - hw + back, lo + hw + back, plate, redline::Material::Interior);                 // bottom
    mb.quad(lo + hw, lo + hw + back, hi + hw + back, hi + hw, plate, redline::Material::Interior);                 // ends
    mb.quad(lo - hw + back, lo - hw, hi - hw, hi - hw + back, plate, redline::Material::Interior);
    const glm::vec3 lift = normal * 0.003f, s0 = lo + up * 0.015f + lift, s1 = lo + up * 0.04f + lift, sw = hw * 0.94f;
    mb.quad(s0 - sw, s0 + sw, s1 + sw, s1 - sw, colour, redline::Material::Interior);
    const float inner = width - 0.12f;
    letters(mb, name, 0.11f, inner, lo + up * 0.19f, right, up, normal, glm::vec3(0.92f, 0.92f, 0.90f));
    letters(mb, detail, 0.07f, inner, lo + up * 0.07f, right, up, normal, glm::vec3(0.62f, 0.63f, 0.66f));
}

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
            items.push_back({false, int(m), std::max(d.length, 1.5f), std::max(d.width, 1.0f), d.make + " " + d.model,
                             vehicleClassName(VehicleClass(c))});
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
            (engine ? motor : pedal).push_back({true, int(m), len, std::max(0.7f, d.barWidth + 0.15f), bikes::displayName(d), d.style});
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
    {
        // Boats last, at the back of the hall: each up on a cradle, to look at (there's no water in here).
        out.boatSizes = boatSizes();
        std::vector<Item> boats;
        for (size_t m = 0; m < out.boatSizes.size(); ++m) {
            const ShowroomLayout::BoatSize& b = out.boatSizes[m];
            const water::BoatDesign& bd = water::boatCatalogue()[m];
            Item it{false, int(m), std::max(b.length, 1.5f), std::max(b.width, 0.8f), bd.name, bd.style};
            it.boat = true;
            it.centre = b.centre;
            // Its keel on the lower of its two keel blocks (whatever hangs below it, shafts and props, stays clear of
            // the floor: kCradle is more than any of them).
            it.lift = VehicleShowroom::kCradle - std::min(b.keelAt[0], b.keelAt[1]);
            tallest = std::max(tallest, it.lift + b.top);
            boats.push_back(it);
        }
        if (!boats.empty()) {
            groups.push_back({"Boats", std::move(boats)});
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
                s.boat = it.boat;
                s.model = it.model;
                // Nose toward the aisle (-z), the front of each vehicle lined up along the row's front edge.
                // (Turned round, a point at x, z of a boat's hull frame lands at -x, -z: its footprint's middle
                // goes to the middle of its place.)
                s.position = {x + it.width * 0.5f + it.centre.x, it.lift, row.z0 + it.length * 0.5f + it.centre.y};
                s.yaw = glm::pi<float>();
                s.name = it.name;
                s.detail = it.detail;
                s.plaqueX = x + it.width * 0.5f;
                s.plaqueZ = row.z0 - 1.0f; // a metre in front of its nose (any closer stood in some noses, 12-25)
                s.plaqueColour = row.colour;
                s.plaqueWidth = std::clamp(it.width + kSideGap - 0.5f, 0.9f, 1.5f);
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
        for (size_t k = 0; k < r.count; ++k) {
            out.slots[at + k].position.x += shift;
            out.slots[at + k].plaqueX += shift;
        }
        at += r.count;
    }
    return out;
}

VehicleShowroom::VehicleShowroom() = default;
VehicleShowroom::~VehicleShowroom() = default;

int VehicleShowroom::open(Simulation& sim)
{
    if (m_open)
        return int(m_layout.slots.size());
    redline::profile::Scope scope("showroom open");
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
        // (a centimetre or two up, not a couple of millimetres: from across the hall they flickered with the floor)
        mb.quadXZ(o.x + r.x0 - 1.0f, o.z + r.z0 - 1.8f, o.x + r.x1 + 1.0f, o.z + r.z0 - 1.4f, o.y + 0.02f, r.colour,
                  redline::Material::Interior);
        mb.quadXZ(o.x + r.x0 - 1.0f, o.z + r.z0 - 1.4f, o.x + r.x1 + 1.0f, o.z + r.z1 + 0.6f, o.y + 0.01f,
                  glm::vec3(0.36f, 0.37f, 0.39f), redline::Material::Interior);
    }
    // Boat cradles: at two stations along each hull, a steel base across it, a timber keel block on that and a
    // pair of padded arms reaching up toward the bilges.
    for (const ShowroomSlot& s : m_layout.slots) {
        if (!s.boat)
            continue;
        const ShowroomLayout::BoatSize& b = m_layout.boatSizes[size_t(s.model)];
        // The footprint's middle (world): the hull origin is turned round (yaw pi), so its middle sits at -centre.
        const float cx = o.x + s.position.x - b.centre.x;
        const glm::vec3 steel(0.18f, 0.34f, 0.60f), timber(0.42f, 0.28f, 0.16f), rubber(0.07f);
        for (int k = 0; k < 2; ++k) {
            // Turned round, the hull frame's z lands at -z about the slot.
            const float z = o.z + s.position.z - b.stationZ[k];
            const float keelTop = o.y + s.position.y + b.keelAt[k], padTop = o.y + s.position.y + b.bilgeAt[k];
            const float arm = b.arm;
            mb.box({cx - arm - 0.3f, o.y, z - 0.25f}, {cx + arm + 0.3f, o.y + 0.22f, z + 0.25f}, steel, redline::Material::Interior);
            mb.box({cx - 0.3f, o.y + 0.22f, z - 0.4f}, {cx + 0.3f, std::max(keelTop, o.y + 0.3f), z + 0.4f}, timber, redline::Material::Interior);
            if (padTop - o.y < 0.4f)
                continue; // a flat bottom: the keel blocks carry it
            for (float side : {-1.0f, 1.0f}) {
                const float px = cx + side * arm;
                mb.box({px - 0.09f, o.y + 0.22f, z - 0.09f}, {px + 0.09f, padTop - 0.08f, z + 0.09f}, steel, redline::Material::Interior);
                mb.box({px - 0.22f, padTop - 0.08f, z - 0.3f}, {px + 0.22f, padTop, z + 0.3f}, rubber, redline::Material::Interior);
            }
        }
    }
    // A plaque in front of every vehicle, in the aisle: a slanted plate on a post, with its name (as the dev
    // menu lists it) and its class or style, read by someone walking down the aisle.
    for (const ShowroomSlot& s : m_layout.slots)
        addPlaque(mb, o + glm::vec3(s.plaqueX, 0.0f, s.plaqueZ), s.plaqueWidth, s.name, s.detail, s.plaqueColour);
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
            mb.box({o.x + x - 2.4f, ly, o.z + zz - 0.35f}, {o.x + x + 2.4f, ly + 0.08f, o.z + zz + 0.35f}, glm::vec3(1.4f, 1.37f, 1.3f),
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
    // Each boat as a solid block (no walking through a hull), from the floor to just under its gunwale.
    m_boats = 0;
    for (const ShowroomSlot& s : m_layout.slots) {
        if (!s.boat)
            continue;
        const ShowroomLayout::BoatSize& b = m_layout.boatSizes[size_t(s.model)];
        const float cx = o.x + s.position.x - b.centre.x, cz = o.z + s.position.z - b.centre.y;
        addBox({cx - b.width * 0.42f, o.y, cz - b.length * 0.47f},
               {cx + b.width * 0.42f, o.y + s.position.y + b.keel + (b.top - b.keel) * 0.45f, cz + b.length * 0.47f});
        ++m_boats;
    }
    sim.physics().optimizeBroadPhase();

    m_open = true;
    m_ids.assign(m_layout.slots.size(), 0u);
    return int(m_layout.slots.size());
}

float VehicleShowroom::slotDistance(size_t slot, const glm::vec3& focus) const
{
    const glm::vec3 p = m_origin + m_layout.slots[slot].position;
    return glm::length(glm::vec2(p.x - focus.x, p.z - focus.z));
}

bool VehicleShowroom::spawnSlot(Simulation& sim, size_t i)
{
    const ShowroomSlot& s = m_layout.slots[i];
    const glm::vec3 at = m_origin + s.position + glm::vec3(0.0f, 0.05f, 0.0f);
    if (s.bike) {
        if (bikes::Bike* b = sim.bikes().spawnParked(s.model, at, s.yaw))
            m_ids[i] = b->id;
    } else if (Car* c = sim.cars().spawn(s.model, uint32_t(i * 7 + 3), at, s.yaw)) {
        c->keep = true; // never tidied away by traffic, however far the player drives
        c->dirt = 0.0f;
        c->age = 0; // as new
        m_ids[i] = c->id;
    }
    return m_ids[i] != 0;
}

void VehicleShowroom::removeSlot(Simulation& sim, size_t i)
{
    const uint32_t id = m_ids[i];
    if (!id)
        return;
    if (m_layout.slots[i].bike) {
        bikes::Bike* found = nullptr;
        for (const auto& b : sim.bikes().bikes())
            if (b->id == id)
                found = b.get();
        if (found == sim.playerBike() && found)
            return; // theirs now: it stays (and its place stays taken)
        if (found)
            sim.bikes().remove(found);
    } else {
        const Car* mine = sim.playerCar();
        Car* c = sim.cars().byId(id);
        if (c && (c == mine || (mine && c->hitch && sim.cars().coupledTo(*c) == mine)))
            return;
        if (c)
            sim.cars().remove(c);
    }
    m_ids[i] = 0;
}

void VehicleShowroom::update(Simulation& sim, const glm::vec3& focus)
{
    if (!m_open)
        return;
    redline::profile::Scope scope("showroom update");
    // Places whose vehicle has gone (wrecked and cleared away): free again.
    for (size_t i = 0; i < m_ids.size(); ++i) {
        if (!m_ids[i] || m_layout.slots[i].boat)
            continue;
        bool there = false;
        if (m_layout.slots[i].bike) {
            for (const auto& b : sim.bikes().bikes())
                there = there || b->id == m_ids[i];
        } else
            there = sim.cars().byId(m_ids[i]) != nullptr;
        if (!there)
            m_ids[i] = 0;
    }
    // Far ones away; near ones in, nearest first, a few a frame, each once its pack is in memory.
    std::vector<std::pair<float, size_t>> wanted;
    for (size_t i = 0; i < m_layout.slots.size(); ++i) {
        if (m_layout.slots[i].boat)
            continue;
        const float d = slotDistance(i, focus);
        if (m_ids[i] && d > kFar)
            removeSlot(sim, i);
        else if (!m_ids[i] && d < kNear)
            wanted.push_back({d, i});
    }
    std::sort(wanted.begin(), wanted.end());
    int budget = kPerFrame, asked = 0;
    for (const auto& [d, i] : wanted) {
        const ShowroomSlot& s = m_layout.slots[i];
        if (!s.bike && !carpacks::ready(s.model)) {
            if (asked++ < 8)
                carpacks::request(s.model); // read on a worker; it stands there a frame or two later
            continue;
        }
        if (budget <= 0)
            break;
        spawnSlot(sim, i);
        --budget;
    }
}

void VehicleShowroom::fill(Simulation& sim, const glm::vec3& focus, float radius)
{
    if (!m_open)
        return;
    for (size_t i = 0; i < m_layout.slots.size(); ++i)
        if (!m_layout.slots[i].boat && !m_ids[i] && slotDistance(i, focus) < radius)
            spawnSlot(sim, i);
}

int VehicleShowroom::standing() const
{
    int n = 0;
    for (uint32_t id : m_ids)
        n += id ? 1 : 0;
    return n;
}

void VehicleShowroom::removeAll(Simulation& sim)
{
    for (size_t i = 0; i < m_ids.size(); ++i)
        removeSlot(sim, i);
    m_ids.assign(m_layout.slots.size(), 0u);
}

void VehicleShowroom::close(Simulation& sim)
{
    if (!m_open)
        return;
    redline::profile::Scope scope("showroom close");
    removeAll(sim);
    // Its cars' light copies go at the next step, not a minute later (any still out on the streets stay).
    for (const ShowroomSlot& s : m_layout.slots)
        if (!s.boat && !s.bike)
            carpacks::letGoSoon(s.model);
    for (JPH::BodyID b : m_bodies)
        sim.physics().removeAndDestroy(b);
    m_bodies.clear();
    m_hall.reset();
    m_hallData = {};
    m_lamps.clear();
    m_boats = 0;
    m_open = false;
}

int VehicleShowroom::reset(Simulation& sim)
{
    if (!m_open)
        return 0;
    removeAll(sim);
    return int(m_layout.slots.size());
}

std::vector<VehicleShowroom::BoatOnShow> VehicleShowroom::boatsOnShow() const
{
    std::vector<BoatOnShow> out;
    if (m_open)
        for (const ShowroomSlot& s : m_layout.slots)
            if (s.boat)
                out.push_back({s.model, m_origin + s.position, s.yaw});
    return out;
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
    // By its name, or the name in plain letters and digits ("sedans-wagons" for "Sedans & wagons": one word on a
    // command line, as the README shot lists need).
    auto plain = [](const std::string& s) {
        std::string o;
        for (char c : s)
            if (std::isalnum(static_cast<unsigned char>(c)))
                o += char(std::tolower(static_cast<unsigned char>(c)));
        return o;
    };
    for (const ShowroomRow& r : m_layout.rows)
        if (r.name == name || plain(r.name) == plain(name)) {
            at = m_origin + glm::vec3((r.x0 + r.x1) * 0.5f, 0.05f, r.z0 - kAisle * 0.6f); // in the aisle, by the row's middle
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
    // A little past the walls and ceiling: their inner faces lie exactly on the hall's edge, where a
    // pixel fell in or out of the room by rounding, and the ones out were lit as if outside (the sun,
    // and the roof's shadow): black, speckled patches with straight edges on the walls (vvslov's 12-25
    // and 12-26 playtests).
    room.box.min = m_origin + glm::vec3(-0.5f, -0.5f, -0.5f);
    room.box.max = m_origin + m_layout.size + glm::vec3(0.5f);
    room.light = glm::vec3(1.0f, 0.96f, 0.9f) * 1.6f;
    rooms.insert(rooms.begin(), room);
    // The nearest few dozen lamps as spot lights (all ~130 within 90 m made every car's glass and seats sparkle
    // with highlights, and cost the GPU: 12-25 playtest); the room's light carries the rest.
    std::vector<std::pair<float, size_t>> near;
    for (size_t i = 0; i < m_lamps.size(); ++i) {
        const float d = glm::length(glm::vec2(m_lamps[i].x - camera.x, m_lamps[i].z - camera.z));
        if (d < 60.0f)
            near.push_back({d, i});
    }
    std::sort(near.begin(), near.end());
    for (size_t k = 0; k < near.size() && k < size_t(kMaxLamps); ++k) {
        const glm::vec3& p = m_lamps[near[k].second];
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
