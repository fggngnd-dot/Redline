#include "aircraft/AircraftView.h"
#include "VehicleMemory.h"

#include "bikes/BikeMeshKit.h"

#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <chrono>
#include <cmath>

namespace sandbox::aircraft {

namespace {

using Pack = std::vector<std::pair<std::string, redline::MeshData>>;
using redline::Material;

constexpr float kNear = 70.0f;     // the full model inside this (or from inside the cabin)
constexpr float kLod1 = 260.0f;    // LOD1 (~150,000 triangles) inside this, LOD2 (~40,000) to kLod2, then LOD3
constexpr float kLod2 = 900.0f;
constexpr double kForget = 90.0;   // s a model stays in memory after it was last drawn
constexpr float kPreload = 450.0f; // the full model is read and uploaded from this far (it's drawn inside kNear)
constexpr double kUploadBudget = 0.003; // s of mesh uploads a frame (an airliner's 89 MB takes ~15 frames)
constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kBeat = 60.0f / 124.0f; // the lounge's music: 124 beats a minute

struct Xf {
    glm::quat q{1, 0, 0, 0};
    glm::vec3 t{0.0f};
    Xf operator*(const Xf& b) const { return {q * b.q, q * b.t + t}; }
};
Xf about(const glm::vec3& pivot, const glm::vec3& axis, float radians)
{
    const glm::quat q = glm::angleAxis(radians, glm::normalize(axis));
    return {q, pivot - q * pivot};
}

// The end of a piece's travel away from rest (the limit that isn't 0, or the larger one).
float farEnd(const AirPiece& p) { return std::abs(p.hi) >= std::abs(p.lo) ? p.hi : p.lo; }

// How far each piece is turned (radians) or slid (0..1 of its travel) for this aircraft's state.
float pieceValue(const AirPiece& p, const Aircraft& a, const AircraftDesign& d)
{
    const FlightState& s = a.state;
    const std::string& n = p.name;
    auto starts = [&](const char* w) { return n.rfind(w, 0) == 0; };
    auto ends = [&](const char* w) {
        const size_t k = std::char_traits<char>::length(w);
        return n.size() >= k && n.compare(n.size() - k, k, w) == 0;
    };
    const bool left = ends("_L");
    const float lim = farEnd(p) * kDeg;
    auto clampDeg = [&](float deg) { return std::clamp(deg, std::min(p.lo, p.hi), std::max(p.lo, p.hi)) * kDeg; };
    if (p.kind == AirPiece::Kind::Spin) {
        if (starts("engine_fan_")) {
            const int e = n.back() == 'L' ? 0 : n.back() == 'R' ? 1 : n.back() - '1'; // (a twin's are L and R)
            return e >= 0 && e < 4 ? s.fanAngle[size_t(e)] : 0.0f;
        }
        if (n == "mirror_ball")
            return a.mirrorBall;
        if (n == "main_rotor_hub")
            return s.rotorAngle;
        if (n == "tail_rotor" || n == "tail_fan")
            return s.tailRotorAngle;
        // Two rotors (side by side, or meshing): they turn opposite ways, the right one backwards.
        if (n == "left_rotor_hub")
            return s.rotorAngle;
        if (n == "right_rotor_hub")
            return -s.rotorAngle;
        // A piston helicopter's cooling fan, its engine's shafts and belt pulleys turn at the engine's speed (a
        // whole number of times the rotor's, so the turn stays smooth as the rotor's angle wraps); the rotor's
        // own upright shaft and the drive shafts out to the rotors with it.
        if (d.kind == AircraftKind::Helicopter) {
            if (starts("cooling_fan") || n == "engine_fan" || starts("drive_pulley_lower") || starts("pod_shaft_"))
                return std::fmod(s.rotorAngle * 7.0f, 6.2831853f);
            if (starts("drive_pulley_upper") || starts("wing_shaft_") || starts("drive_shaft"))
                return std::fmod(s.rotorAngle * 3.0f, 6.2831853f);
            if (n == "upright_shaft")
                return s.rotorAngle;
        }
        if (starts("propeller_"))
            return s.fanAngle[left ? 0 : 1];
        if (n == "propeller")
            return s.fanAngle[0];
        // Wheels: the leg they hang on.
        for (size_t k = 0; k < d.legs.size(); ++k) {
            const auto& leg = d.legs[k];
            if (leg.wheels.empty()) // (a skid)
                continue;
            const bool sameSide = leg.piece.back() == n.back() || leg.steers;
            if (starts(leg.wheels.c_str()) && (sameSide || n.find("nose") != std::string::npos))
                return a.legs[k].wheelAngle;
        }
        return 0.0f;
    }
    if (p.kind == AirPiece::Kind::Path || p.kind == AirPiece::Kind::Slide) {
        if (starts("cabin_door_") || n == "gondola_door" || n == d.door)
            return a.door;
        for (const std::string& w : d.doorsWith)
            if (n == w)
                return a.door;
        if (n == "wheel_fork")
            return 0.0f;
        return 0.0f;
    }
    if (p.kind != AirPiece::Kind::Turn)
        return 0.0f;
    // Rotorcraft: the blades droop at rest and cone up with the thrust; the collective and cyclic sticks.
    if (starts("main_blade_") || starts("left_blade_") || starts("right_blade_")) {
        const float w = d.flight ? d.flight->mass * 9.81f : 1.0f;
        return clampDeg(s.rotorSpeed < 0.4f ? p.lo * (1.0f - s.rotorSpeed / 0.4f) : 1.5f + 3.0f * s.thrust / w);
    }
    if (starts("collective_"))
        return clampDeg(p.lo + (p.hi - p.lo) * s.collective);
    if (starts("cyclic_") || n == "control_stick")
        return clampDeg(-a.input.pitch * 8.0f);
    if (n == "collective_lever")
        return clampDeg(p.lo + (p.hi - p.lo) * s.collective);
    for (const std::string& w : d.doorsWith)
        if (n == w)
            return a.door * lim;
    // A helicopter's other wheels' forks caster with the nosewheel; the big lifter's main legs fold up into its
    // engine pods.
    if (n == "nose_wheel_fork" || (starts("front_wheel_") && ends("_fork")))
        return clampDeg(-s.nosewheel / kDeg);
    if (starts("main_leg_") && d.kind == AircraftKind::Helicopter && d.flight && !d.flight->fixedGear)
        return (1.0f - s.gear) * lim;
    if (starts("door_front_") || n == "boarding_ladder")
        return a.door * lim;
    if (n == "wing_L" || n == "wing_R") // the swing-wing bomber's outer wings: spread slow, swept back past Mach 0.5
        return std::clamp((s.mach - 0.5f) / 0.35f, 0.0f, 1.0f) * lim;
    if (starts("aileron"))
        return -(left ? s.aileronL : s.aileronR) / 0.35f * 20.0f * kDeg; // (- = trailing edge down)
    if (starts("spoilers_"))
        return std::max(s.spoilers, left ? s.spoilerRollL : s.spoilerRollR) * lim;
    if (starts("slats"))
        return s.slats * lim;
    if (starts("flap_")) {
        const float full = d.flight && !d.flight->detents.empty() ? float(d.flight->detents.back().degrees) : 30.0f;
        return std::clamp(s.flapDegrees / std::max(1.0f, full), 0.0f, 1.0f) * lim;
    }
    if (starts("spoiler_")) // (one panel a wing)
        return std::max(s.spoilers, left ? s.spoilerRollL : s.spoilerRollR) * lim;
    // (A pack that mirrors a pair's hinge axes, as the Cumulus's left/right elevators and upper/lower rudders, gets
    // the angle mirrored too, so the pair moves together.)
    if (starts("elevon_tab") || starts("trim_flap_"))
        return 0.0f;
    if (starts("elevon_")) // (a tailless wing's: elevator and aileron in one, trailing edge up +)
        return clampDeg(-(s.elevator + s.pitchTrim) / kDeg - (left ? s.aileronL : s.aileronR) / 0.35f * 20.0f) *
               (p.axis.x < 0.0f ? -1.0f : 1.0f);
    if (starts("elevator_wheel")) // the blimp's elevator hand wheel: turned a good way for full elevator
        return clampDeg(-s.elevator / 0.52f * 240.0f);
    if (starts("elevator"))
        return clampDeg(-(s.elevator + s.pitchTrim) / kDeg) * (p.axis.x < 0.0f ? -1.0f : 1.0f); // (+ = trailing edge up)
    if (n == "tailplane")
        return 0.0f;
    if (n == "rudder_pedals")
        return clampDeg(-s.rudder / 0.31f * 14.0f);
    if (n == "door_L" || n == "door_R") // a light aircraft's cabin doors
        return a.door * lim;
    // The aerobatic two-seater's canopy, tail wheel, sticks, pedals, levers and G meter.
    if (n == "canopy")
        return a.door * lim;
    if (n == "tail_wheel_fork") // (turned against the nose's way: the tail swings out)
        return clampDeg(s.nosewheel / kDeg);
    if (starts("stick_"))
        return clampDeg(a.input.pitch * (a.input.pitch > 0.0f ? p.lo : p.hi));
    if (starts("pedal_front_") || starts("pedal_rear_"))
        return clampDeg((left ? 1.0f : -1.0f) * s.rudder / 0.52f * 14.0f);
    if (n == "throttle")
        return clampDeg(p.lo + (p.hi - p.lo) * s.throttleLever);
    if (n == "propeller_lever" || n == "mixture_lever") // fine pitch, full rich
        return clampDeg(p.hi);
    if (n == "g_meter_needle") {
        const float w = d.flight ? d.flight->mass * 9.81f : 1.0f;
        return clampDeg((s.lift / w - 1.0f) * 25.0f);
    }
    if (n == "nose_gear" && d.flight && d.flight->fixedGear) // a fixed nose leg: it steers
        return clampDeg(-s.nosewheel / kDeg);
    if (starts("rudder_pedal_"))
        return clampDeg((left ? 1.0f : -1.0f) * s.rudder / 0.52f * 14.0f);
    if (starts("rudder"))
        return clampDeg(-s.rudder / 0.35f * 30.0f) * (p.axis.y < 0.0f ? -1.0f : 1.0f);
    if (n == "gondola_door")
        return a.door * lim;
    if (starts("throttle_")) { // the blimp's two throttles and propeller levers
        return clampDeg(p.lo + (p.hi - p.lo) * s.throttleLever);
    }
    if (starts("propeller_lever_"))
        return clampDeg(s.reverse > 0.5f ? p.lo : p.hi);
    if (n == "nose_gear_steering" || n == "nose_fork")
        return clampDeg(-s.nosewheel / kDeg);
    if (ends("_gear_L") || ends("_gear_R") || n == "nose_gear")
        return (1.0f - s.gear) * lim;
    if (starts("body_bogie"))
        return (1.0f - s.gear) * lim;
    if (n.find("gear_door") != std::string::npos || n.find("leg_door") != std::string::npos || n.find("wheel_door") != std::string::npos)
        return s.gearDoors * lim;
    if (starts("thrust_lever_")) {
        const int e = n.back() - '1';
        (void)e;
        return clampDeg(s.throttleLever * p.hi - s.reverse * std::abs(p.lo));
    }
    if (starts("yoke_"))
        return clampDeg(-a.input.roll * 60.0f);
    if (starts("control_column"))
        return clampDeg(a.input.pitch * (a.input.pitch > 0.0f ? p.hi : -p.lo) * -1.0f);
    if (starts("pedals_"))
        return clampDeg(a.input.yaw * 14.0f);
    if (n == "gear_lever")
        return s.gearLeverDown ? p.hi * kDeg : 0.0f;
    if (n == "door_L1_arm")
        return a.door * p.lo * kDeg;
    if (n == "door_L1" || n == d.door) // (out and round against the skin: the far end of its swing, whichever way it's signed)
        return a.door * lim;
    if (n == "main_cargo_door") // the freighter's big side door: up over the deck with the crew door, parked
        return a.door * lim;
    if (n == "door_upper" || n == "door_lower") // the business jet's two-part door: up, and down onto its steps
        return a.door * lim;
    return 0.0f; // belly hold doors, cowls, wipers: shut and parked
}

// The airstairs (stair frame: +X away from the door, +Y up, origin on the sill): a platform with a hand rail,
// the flight of steps on two stringers with rails, on a small tow truck's chassis.
redline::MeshData stairsMesh()
{
    namespace kit = sandbox::bikes::kit;
    redline::MeshBuilder mb;
    const float h = AircraftSystem::kStairRise, rise = AircraftSystem::kStairStep, tread = AircraftSystem::kStairTread;
    const float w = AircraftSystem::kStairWidth * 0.5f, plat = AircraftSystem::kStairPlatform;
    const int n = int(std::round(h / rise));
    const float run = float(n) * tread;
    const glm::vec3 grey(0.78f, 0.79f, 0.80f), dark(0.18f, 0.19f, 0.2f), yellow(0.86f, 0.66f, 0.10f), rubber(0.05f);
    mb.box({0.05f, -0.12f, -w}, {plat, 0.0f, w}, grey, Material::Metal);
    for (int i = 0; i < n; ++i) {
        const float x0 = plat + float(i) * tread, y = -float(i + 1) * rise;
        mb.box({x0, y - 0.04f, -w + 0.06f}, {x0 + tread + 0.02f, y, w - 0.06f}, grey, Material::Metal);
        mb.box({x0, y - 0.006f, -w + 0.08f}, {x0 + 0.06f, y + 0.004f, w - 0.08f}, yellow, Material::Plain); // nosing stripe
    }
    for (int side = -1; side <= 1; side += 2) {
        const float z = float(side) * (w - 0.03f);
        // Stringers, posts and rails.
        kit::obox(mb, {plat + run * 0.5f, -h * 0.5f - 0.15f, z}, glm::normalize(glm::vec3(run, -h, 0.0f)) * (std::sqrt(run * run + h * h) * 0.5f),
                  glm::normalize(glm::vec3(h, run, 0.0f)) * 0.14f, {0, 0, 0.03f}, dark, Material::Metal);
        kit::tube(mb, {0.1f, 1.05f, z}, {plat, 1.05f, z}, 0.025f, grey, Material::Metal);
        kit::tube(mb, {plat, 1.05f, z}, {plat + run, 1.05f - h, z}, 0.025f, grey, Material::Metal);
        for (int k = 0; k <= 6; ++k) {
            const float x = plat + run * float(k) / 6.0f, y = -h * float(k) / 6.0f;
            kit::tube(mb, {x, y - 0.1f, z}, {x, y + 1.05f, z}, 0.02f, grey, Material::Metal, 8);
        }
        kit::tube(mb, {0.1f, 0.0f, z}, {0.1f, 1.05f, z}, 0.022f, grey, Material::Metal, 8);
    }
    // The truck under it: a chassis, a cab at the bottom end, four wheels.
    const float gy = -h - 0.05f; // the ground
    mb.box({plat - 0.2f, gy + 0.45f, -1.05f}, {plat + run + 1.6f, gy + 0.85f, 1.05f}, yellow, Material::Paint);
    mb.box({plat + run - 0.2f, gy + 0.85f, -1.05f}, {plat + run + 1.6f, gy + 2.3f, 1.05f}, yellow, Material::Paint);
    mb.box({plat + run + 1.0f, gy + 1.5f, -1.0f}, {plat + run + 1.62f, gy + 2.2f, 1.0f}, glm::vec3(0.1f, 0.12f, 0.14f), Material::CarGlass);
    for (int k = 0; k < 2; ++k)
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 c(k ? plat + run + 0.8f : plat + 0.6f, gy + 0.42f, float(side) * 1.05f);
            kit::tube(mb, c - glm::vec3(0, 0, 0.14f), c + glm::vec3(0, 0, 0.14f), 0.42f, rubber, Material::Plain, 18);
        }
    // Stabiliser legs down at the top end (it's parked).
    for (int side = -1; side <= 1; side += 2)
        kit::tube(mb, {plat + 0.3f, gy + 0.5f, float(side) * 0.95f}, {plat + 0.3f, gy + 0.02f, float(side) * 0.95f}, 0.06f, dark,
                  Material::Metal, 8);
    redline::MeshData m = std::move(mb.data());
    for (redline::Vertex& v : m.vertices)
        if (v.material == float(Material::Paint))
            v.uv.x = -1.0f; // a fixed colour (the instance doesn't tint it)
    for (const redline::Vertex& v : m.vertices)
        m.bounds.include(v.position);
    return m;
}

redline::MeshData lampMesh(const glm::vec3& colour)
{
    redline::MeshBuilder mb;
    mb.ellipsoid(glm::vec3(0.0f), glm::vec3(0.14f), colour, Material::Emissive, 10, 6);
    redline::MeshData m = std::move(mb.data());
    for (const redline::Vertex& v : m.vertices)
        m.bounds.include(v.position);
    return m;
}

} // namespace

struct AircraftView::Slot {
    std::string slug;
    std::future<Pack> light, near;
    bool lightReady = false, nearReady = false;
    // Asked for and not on the card yet (read, or going up a few a frame): not asked for again meanwhile. (Asked
    // again while the first copy went up, the second replaced its meshes while the draws still held them: the
    // 12-26 crash on taking over the Solstice.)
    bool lightAsked = false, nearAsked = false;
    // Meshes put out of use (replaced, or the full model forgotten): freed at the next update, after the frame that
    // may still draw them is on the screen.
    std::vector<std::unique_ptr<redline::Mesh>> retired;
    int retireWait = 0;
    // Read and waiting to go onto the card, a few a frame (`pendingNear`: those are the full model's).
    Pack pending;
    size_t pendingAt = 0;
    bool pendingNear = false;
    std::map<std::string, std::unique_ptr<redline::Mesh>> meshes;
    // Per piece (AirPackInfo::pieces order, then the body), its meshes by level: [piece][lod][glass].
    std::vector<std::array<std::array<const redline::Mesh*, 2>, 4>> byPiece;
    const redline::Mesh* body[4][2]{};
    struct Tile {
        const redline::Mesh *on = nullptr, *off = nullptr;
    };
    std::vector<Tile> tiles;
    double lastUsed = 0.0, nearUsed = 0.0;

    const redline::Mesh* mesh(const std::string& name) const
    {
        auto it = meshes.find(name);
        return it == meshes.end() ? nullptr : it->second.get();
    }
    // Uploads what's waiting until `budget` seconds are spent (at least one mesh); true once all are on.
    bool upload(double budget)
    {
        const auto start = std::chrono::steady_clock::now();
        redline::MeshKind kind("aircraft");
        while (pendingAt < pending.size()) {
            auto& e = pending[pendingAt++];
            if (!e.second.indices.empty() && e.first != "collide@0") {
                std::unique_ptr<redline::Mesh>& at = meshes[e.first];
                if (at)
                    retired.push_back(std::move(at));
                at = std::make_unique<redline::Mesh>(e.second);
            }
            e.second = {};
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > budget)
                break;
        }
        if (pendingAt < pending.size())
            return false;
        pending.clear();
        pendingAt = 0;
        return true;
    }
    void index(const AirPackInfo& info)
    {
        byPiece.assign(info.pieces.size(), {});
        for (size_t i = 0; i < info.pieces.size(); ++i)
            for (int lod = 0; lod < 4; ++lod)
                for (int g = 0; g < 2; ++g)
                    byPiece[i][size_t(lod)][size_t(g)] =
                        mesh(info.pieces[i].name + (g ? "_glass@" : "@") + std::to_string(lod));
        for (int lod = 0; lod < 4; ++lod)
            for (int g = 0; g < 2; ++g)
                body[lod][g] = mesh(std::string(g ? "body_glass@" : "body@") + std::to_string(lod));
        tiles.clear();
        for (char c = 'a'; c <= 'z'; ++c) {
            Tile t;
            t.on = mesh(std::string("dance_tile_") + c + "@0");
            t.off = mesh(std::string("dance_tile_") + c + "_off@0");
            if (t.on || t.off)
                tiles.push_back(t);
        }
    }
};

AircraftView::AircraftView()
{
    m_stairs = std::make_unique<redline::Mesh>(stairsMesh());
    m_lamps[0] = std::make_unique<redline::Mesh>(lampMesh({1.0f, 0.05f, 0.03f}));
    m_lamps[1] = std::make_unique<redline::Mesh>(lampMesh({0.05f, 1.0f, 0.2f}));
    m_lamps[2] = std::make_unique<redline::Mesh>(lampMesh({1.0f, 1.0f, 1.0f}));
}

AircraftView::~AircraftView() { finishLoads(); }

AircraftView::Slot* AircraftView::slot(int model, bool wantNear)
{
    const auto& cat = aircraftCatalogue();
    if (model < 0 || size_t(model) >= cat.size() || !airPackInfo(cat[size_t(model)].slug))
        return nullptr;
    std::unique_ptr<Slot>& s = m_slots[model];
    if (!s) {
        s = std::make_unique<Slot>();
        s->slug = cat[size_t(model)].slug;
    }
    s->lastUsed = m_clock;
    if (m_memory)
        m_memory->use(m_memoryGroup, uint64_t(model));
    if (!s->lightReady && !s->lightAsked) {
        s->lightAsked = true;
        s->light = std::async(std::launch::async, [slug = s->slug] { return readAirPack(slug, false); });
    }
    if (wantNear) {
        s->nearUsed = m_clock;
        if (!s->nearReady && !s->nearAsked) {
            s->nearAsked = true;
            s->near = std::async(std::launch::async, [slug = s->slug] { return readAirPack(slug, true); });
        }
    }
    return s.get();
}

void AircraftView::update(float seconds) { update(seconds, kUploadBudget); }

void AircraftView::update(float seconds, double budget)
{
    m_clock += double(seconds);
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        Slot& s = *it->second;
        using namespace std::chrono_literals;
        // (Once the draws have moved on to the new meshes and a frame drawing the old ones has been rendered.)
        if (!s.retired.empty() && s.pending.empty() && s.retireWait-- <= 0)
            s.retired.clear();
        bool changed = false;
        // One pack at a time onto the card: the light one first (the aircraft shows), then the full one.
        if (s.pending.empty()) {
            if (s.light.valid() && s.light.wait_for(0s) == std::future_status::ready) {
                s.pending = s.light.get();
                s.pendingNear = false;
            } else if (s.lightReady && s.near.valid() && s.near.wait_for(0s) == std::future_status::ready) {
                s.pending = s.near.get();
                s.pendingNear = true;
            }
        }
        if (!s.pending.empty() || s.pendingAt > 0) {
            const bool near = s.pendingNear;
            if (s.upload(budget)) {
                (near ? s.nearReady : s.lightReady) = true;
                (near ? s.nearAsked : s.lightAsked) = false;
                changed = true;
            }
        }
        if (s.nearReady && m_clock - s.nearUsed > kForget) {
            for (auto m = s.meshes.begin(); m != s.meshes.end();) {
                if (m->first.size() > 2 && m->first.compare(m->first.size() - 2, 2, "@0") == 0) {
                    s.retired.push_back(std::move(m->second));
                    m = s.meshes.erase(m);
                } else {
                    ++m;
                }
            }
            s.nearReady = false;
            changed = true;
        }
        if (changed) {
            if (const AirPackInfo* info = airPackInfo(s.slug))
                s.index(*info);
            s.retireWait = 1;
            if (m_memory) {
                size_t bytes = 0;
                for (const auto& [name, mesh] : s.meshes)
                    bytes += mesh ? mesh->gpuBytes() : 0;
                m_memory->hold(m_memoryGroup, uint64_t(it->first), bytes);
            }
        }
        if (m_clock - s.lastUsed > kForget && !s.light.valid() && !s.near.valid() && s.pending.empty()) {
            if (m_memory)
                m_memory->release(m_memoryGroup, uint64_t(it->first));
            it = m_slots.erase(it);
        } else
            ++it;
    }
}

void AircraftView::useMemory(VehicleMemory* memory)
{
    m_memory = memory;
    if (!memory)
        return;
    // Asked to go: forgotten at the next update, as if not drawn for kForget.
    m_memoryGroup = memory->addGroup("aircraft", [this](uint64_t model) {
        const auto it = m_slots.find(int(model));
        if (it != m_slots.end())
            it->second->lastUsed = it->second->nearUsed = m_clock - 1e9;
    });
}

void AircraftView::prefetch(int model)
{
    if (slot(model, true))
        finishLoads();
}

void AircraftView::drawDebris(std::vector<redline::MeshInstance>& out, const AircraftSystem& sys, const glm::vec3& viewPos)
{
    for (const AircraftSystem::Debris& db : sys.debris()) {
        if (glm::length(db.centre - viewPos) > 1500.0f)
            continue;
        Slot* s = slot(db.model, false);
        if (!s || !s->lightReady)
            continue;
        const AirPackInfo* info = airPackInfo(aircraftCatalogue()[size_t(db.model)].slug);
        if (!info || db.piece < 0 || size_t(db.piece) >= info->pieces.size() || size_t(db.piece) >= s->byPiece.size())
            continue;
        const int lod = glm::length(db.centre - viewPos) < kNear && s->nearReady ? 0 : 1;
        // The piece and the ones under it, as they lie in the model, turned about the piece's pivot.
        for (size_t i = 0; i < info->pieces.size(); ++i) {
            bool under = false;
            for (int k = int(i); k >= 0; k = info->pieces[size_t(k)].parentIndex)
                if (k == db.piece) {
                    under = true;
                    break;
                }
            if (!under)
                continue;
            for (int g = 0; g < 2; ++g) {
                const redline::Mesh* m = s->byPiece[i][size_t(lod)][size_t(g)];
                if (!m)
                    continue;
                redline::MeshInstance inst;
                inst.mesh = m;
                inst.rotation = glm::mat3_cast(db.rotation);
                inst.position = db.centre - db.rotation * db.pivot;
                inst.params = g ? glm::vec4(0.0f, 0.0f, 0.0f, 32.0f) : glm::vec4(0.0f);
                out.push_back(inst);
            }
        }
    }
}

bool AircraftView::fullModelReady(int model) const
{
    auto it = m_slots.find(model);
    return it != m_slots.end() && it->second->nearReady;
}

void AircraftView::finishLoads()
{
    // Everything asked for, read and on the card now (the checks, and a load screen).
    for (int pass = 0; pass < 4; ++pass) {
        for (auto& e : m_slots) {
            if (e.second->light.valid())
                e.second->light.wait();
            if (e.second->near.valid())
                e.second->near.wait();
        }
        update(0.0f, 1.0e9);
    }
}

int AircraftView::resident() const
{
    int n = 0;
    for (const auto& e : m_slots)
        n += e.second->lightReady ? 1 : 0;
    return n;
}

bool AircraftView::draw(std::vector<redline::MeshInstance>& out, const AircraftSystem& sys, const Aircraft& a, float dist,
                        bool inside, float time, bool aboard)
{
    Slot* s = slot(a.model, inside || aboard || dist < kPreload);
    if (!s || !s->lightReady)
        return false;
    const AirPackInfo* info = sys.info(a);
    if (!info)
        return false;
    const AircraftDesign& d = sys.design(a);
    const int lod = (inside || aboard || dist < kNear) && s->nearReady ? 0 : dist < kLod1 ? 1 : dist < kLod2 ? 2 : 3;
    // Every piece's move, parents first (a parent may be listed after its child: resolve by recursion).
    const size_t n = info->pieces.size();
    std::vector<Xf> xf(n);
    std::vector<char> done(n, 0);
    std::function<const Xf&(size_t)> solve = [&](size_t i) -> const Xf& {
        if (done[i])
            return xf[i];
        done[i] = 1; // (guards a loop in a broken file)
        const AirPiece& p = info->pieces[i];
        const float v = pieceValue(p, a, d);
        Xf local = p.kind == AirPiece::Kind::Slide ? Xf{{1, 0, 0, 0}, p.slide * v} : about(p.pivot, p.axis, v);
        if (p.kind == AirPiece::Kind::Path && p.path.size() >= 2) {
            // Along its points (a door out and then back along the side), v of the way.
            const float at = std::clamp(v, 0.0f, 1.0f) * float(p.path.size() - 1);
            const size_t k = std::min(size_t(at), p.path.size() - 2);
            local = Xf{{1, 0, 0, 0}, glm::mix(p.path[k], p.path[k + 1], at - float(k))};
        }
        xf[i] = p.parentIndex >= 0 ? solve(size_t(p.parentIndex)) * local : local;
        return xf[i];
    };
    const glm::mat3 R = glm::mat3_cast(a.rotation);
    glm::vec3 fromPos = a.position; // (the pose it's drawn from: its own, or where it last stood)
    glm::quat fromRot = a.rotation;
    auto put = [&](const redline::Mesh* m, const Xf& x, bool glass, const redline::Mesh* shadow) {
        if (!m)
            return;
        redline::MeshInstance inst;
        inst.mesh = m;
        inst.rotation = glm::mat3_cast(fromRot * x.q);
        inst.position = fromPos + fromRot * x.t;
        // (Its snow is its own, laid in its frame: see MeshInstance::params, z = -2 - load. None seen from inside:
        // the cabin's floor and seats face up too.)
        // A wreck goes black as it burns (2 x soot steps on top of the snow, see the scene shader's ownSoot):
        // scorched by the blast at once, burnt out over the next minute.
        const float snow = inside ? 0.0f : std::clamp(a.snowLoad, 0.0f, 0.99f);
        const float soot = a.wrecked && a.wreckedAt >= 0.0f && a.wreckedBy != "into the water"
                               ? std::clamp(0.4f + 0.6f * (time - a.wreckedAt) / 60.0f, 0.4f, 1.0f) : 0.0f;
        const float sootSteps = std::floor(soot * 20.0f + 0.5f);
        inst.params = glass ? glm::vec4(0.0f, 0.0f, 0.0f, 32.0f) : glm::vec4(0.0f, 0.0f, -2.0f - snow - 2.0f * sootSteps, 0.0f);
        if (lod <= 1 && !glass && shadow) {
            inst.shadowMesh = shadow;
            inst.shadowMeshEverywhere = true;
        }
        out.push_back(inst);
    };
    (void)R;
    put(s->body[lod][0], {}, false, s->body[2][0]);
    put(s->body[lod][1], {}, true, nullptr);
    // Dropped wheels (a trolley let go in the air) aren't drawn till they're fitted again; what's left behind
    // (a launch rail) is drawn where it last stood, while that's near.
    auto listed = [&](size_t i, const std::vector<std::string>& names) {
        for (int k = int(i); k >= 0; k = info->pieces[size_t(k)].parentIndex)
            if (std::find(names.begin(), names.end(), info->pieces[size_t(k)].name) != names.end())
                return true;
        return false;
    };
    const bool trolleyOff = d.flight && d.flight->dropsGear && a.state.gear < 0.5f;
    for (size_t i = 0; i < n; ++i) {
        const Xf& x = solve(i);
        if (trolleyOff && !d.dropped.empty() && listed(i, d.dropped))
            continue;
        // (Torn off: flying on its own, drawn by drawDebris.)
        if (!a.lost.empty() && listed(i, a.lost))
            continue;
        if (!d.leftBehind.empty() && listed(i, d.leftBehind)) {
            if (!a.stood || glm::length(a.stoodAt - a.position) > 400.0f)
                continue;
            fromPos = a.stoodAt;
            fromRot = a.stoodRotation;
            put(s->byPiece[i][size_t(lod)][0], x, false, s->byPiece[i][2][0]);
            put(s->byPiece[i][size_t(lod)][1], x, true, nullptr);
            fromPos = a.position;
            fromRot = a.rotation;
            continue;
        }
        put(s->byPiece[i][size_t(lod)][0], x, false, s->byPiece[i][2][0]);
        put(s->byPiece[i][size_t(lod)][1], x, true, nullptr);
    }
    // The lounge's dance floor: two of its colours lit on each beat, in a pattern that walks round.
    if (lod == 0 && !s->tiles.empty()) {
        const int beat = int(std::floor(a.partyTime / kBeat));
        for (size_t k = 0; k < s->tiles.size(); ++k) {
            const uint32_t h = uint32_t(beat) * 2654435761u + uint32_t(k) * 40503u;
            const bool lit = a.partyOn && (((h >> 13) & 3u) < 2u);
            put(lit ? s->tiles[k].on : s->tiles[k].off, {}, false, nullptr);
        }
    }
    // The airstairs.
    if (a.stairsAt > 0.0f) {
        glm::vec3 at;
        glm::quat q;
        sys.stairs(a, at, q);
        // Driving up: along its own length from 14 m out.
        const glm::vec3 out3 = q * glm::vec3(1.0f, 0.0f, 0.0f);
        redline::MeshInstance inst;
        inst.mesh = m_stairs.get();
        inst.rotation = glm::mat3_cast(q);
        inst.position = at + out3 * (1.0f - a.stairsAt) * 14.0f;
        inst.params = glm::vec4(0.9f, 0.9f, 0.9f, 0.0f);
        out.push_back(inst);
    }
    // Lamps: red left, green right and white tail position lights always; the red beacons with an engine
    // turning; the white strobes in the air.
    const bool engines = a.state.n1[0] > 0.01f || a.state.throttleLever > 0.0f || a.piloted || a.pilot.engaged();
    const float strobe = std::fmod(time, 1.2f), beacon = std::fmod(time + 0.3f, 1.0f);
    // (The lamp's size goes with the aircraft's: a 28 cm globe at an airliner's wingtip, a few centimetres at a
    // jet trainer's; the renderer's halo gives it its soft glow. At full size on a small aircraft it read as a
    // big solid ball.)
    const AircraftDesign& design = sys.design(a);
    const float lampScale = std::clamp((design.flight ? design.flight->span : 20.0f) / 64.0f, 0.22f, 1.0f);
    auto lampAt = [&](const glm::vec3& local, int colour) { // 0 red, 1 green, 2 white
        redline::MeshInstance inst;
        inst.mesh = m_lamps[colour].get();
        inst.rotation = glm::mat3_cast(a.rotation) * lampScale;
        inst.position = a.toWorld(local);
        out.push_back(inst);
    };
    if (const glm::vec3* p = info->point("light_nav_red"))
        lampAt(*p, 0);
    if (const glm::vec3* p = info->point("light_nav_green"))
        lampAt(*p, 1);
    if (engines && beacon < 0.12f) {
        if (const glm::vec3* p = info->point("light_beacon_1"))
            lampAt(*p, 0);
        if (const glm::vec3* p = info->point("light_beacon_2"))
            lampAt(*p, 0);
    }
    if (!a.state.onGround && (strobe < 0.05f || (strobe > 0.12f && strobe < 0.16f))) {
        for (const char* n2 : {"light_nav_red", "light_nav_green"})
            if (const glm::vec3* p = info->point(n2))
                lampAt(*p + glm::vec3(0.0f, 0.0f, -0.4f), 2);
    }
    return true;
}

void AircraftView::lamps(std::vector<Lamp>& out, const AircraftSystem& sys, const Aircraft& a, float time) const
{
    const AirPackInfo* info = sys.info(a);
    if (!info)
        return;
    // The lounge's party light over the dance floor (its colour follows the tiles' beat).
    if (const glm::vec3* p = info->point("seat_lounge")) {
        const int beat = int(std::floor(a.partyTime / kBeat));
        static const glm::vec3 colours[4] = {{1.0f, 0.1f, 0.5f}, {0.1f, 0.6f, 1.0f}, {1.0f, 0.45f, 0.05f}, {0.4f, 0.1f, 1.0f}};
        out.push_back({a.toWorld(*p + glm::vec3(0.0f, 0.3f, 1.5f)), colours[size_t(beat) & 3u] * 2.0f, 7.0f});
    }
    (void)time;
}

} // namespace sandbox::aircraft
