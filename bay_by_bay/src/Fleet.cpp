#include "Fleet.h"

#include <OneOffCars.h>
#include <bikes/BikePacks.h>
#include <redline/Log.h>
#include <redline/Textures.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>

#include <glm/vector_relational.hpp>

namespace bay {

using glm::vec3;
using redline::Mesh;
using sandbox::VehicleClass;

enum { Everyday, Muscle, Tuners, Trucks, Quads, StreetBikes, Cruisers, DirtBikes, EuroSports, Classics, Luxury, Supercars, Vans, Emergency, Hypercars, CityCrew, Heavy, Collection,
    Future, Machines, Farm, Campers, Airport, Transit, Semis, SemiTrailers, Trailers, Wide, Military };

const std::vector<Group>& groups()
{
    static const std::vector<Group> list{
        {"EVERYDAY", "SEDANS, WAGONS & COMPACTS", {0.16f, 0.50f, 0.73f}},
        {"MUSCLE", "BIG ENGINES, WIDE HOODS", {0.80f, 0.23f, 0.18f}},
        {"TUNERS", "KAZEHARA, MINATO & FRIENDS", {0.55f, 0.27f, 0.68f}},
        {"PICKUPS & 4X4", "BEDS, WINCHES, MUD", {0.58f, 0.38f, 0.16f}},
        {"ATVS & TRIKES", "QUADS, SIDE-BY-SIDES, 3 WHEELS", {0.45f, 0.62f, 0.14f}},
        {"STREET BIKES", "SUPERBIKES, NAKEDS & TOURERS", {0.90f, 0.30f, 0.10f}},
        {"CRUISERS", "BOBBERS, CHOPPERS & BAGGERS", {0.36f, 0.16f, 0.14f}},
        {"DIRT & SCOOTERS", "MOTOCROSS, ENDURO, TWIST-AND-GO", {0.66f, 0.50f, 0.28f}},
        {"SPORTS", "COUPES & TRACK CARS", {0.93f, 0.50f, 0.10f}},
        {"CLASSICS", "OLD GOLD", {0.12f, 0.52f, 0.47f}},
        {"LUXURY", "LIMOUSINES & GRAND SALOONS", {0.20f, 0.24f, 0.42f}},
        {"SUPERCARS", "VALDORO, SERAFINO & RIVALS", {0.86f, 0.16f, 0.36f}},
        {"VANS & TRANSIT", "TAXIS, VANS & BUSES", {0.84f, 0.64f, 0.08f}},
        {"EMERGENCY", "POLICE, FIRE & AMBULANCE", {0.11f, 0.32f, 0.78f}},
        {"HYPERCARS", "FALKE, LANCET, HALCYON, VARGR", {0.07f, 0.62f, 0.76f}},
        {"CITY CREW", "THE TRUCKS THAT RUN THE TOWN", {0.25f, 0.55f, 0.25f}},
        {"HEAVY WORK", "HAULERS, MIXERS & DUMPS", {0.42f, 0.42f, 0.45f}},
        {"ONE-OFFS", "ONLY ONE OF EACH", {0.72f, 0.55f, 0.20f}},
        {"FUTURE", "HYPERCARS FROM TOMORROW", {0.30f, 0.20f, 0.85f}},
        {"CONSTRUCTION", "DIGGERS, ROLLERS & LOADERS", {0.90f, 0.58f, 0.05f}},
        {"FARM & SNOW", "TRACTORS, CATS & SLEDS", {0.30f, 0.50f, 0.12f}},
        {"CAMPERS", "MOTORHOMES & CARAVANS", {0.62f, 0.44f, 0.30f}},
        {"AIRPORT", "GROUND CREW ONLY", {0.10f, 0.45f, 0.60f}},
        {"BUSES & RAIL", "COACHES, DECKERS & STREETCARS", {0.70f, 0.20f, 0.50f}},
        {"BIG RIGS", "SEMI TRACTORS OLD & NEW", {0.60f, 0.12f, 0.12f}},
        {"SEMI TRAILERS", "FORTY TO FIFTY-FIVE FEET", {0.30f, 0.34f, 0.40f}},
        {"SMALL TRAILERS", "FOR A HITCH BALL", {0.50f, 0.52f, 0.20f}},
        {"WIDE LOADS", "GIVE THEM ROOM", {0.82f, 0.36f, 0.04f}},
        {"MILITARY", "TANKS, CARRIERS & ARMY TRUCKS", {0.29f, 0.33f, 0.16f}},
    };
    return list;
}

namespace {

constexpr int kBikes = 1000000, kOwn = 500000;
constexpr size_t kNearMost = 40;     // models kept in full detail
constexpr float kNear = 24.0f, kAsk = 34.0f; // m: drawn in full, and read ahead of that

// A long trailer's nose passes over a kerb that stops anything else: solid down to just above the ground there.
void lowNose(redline::physics::VehicleSettings& p, vec3 half)
{
    if (half.z > 3.5f && !p.hullPoints.empty())
        for (float x : {-0.7f, 0.7f})
            p.hullPoints.push_back({x, 0.13f, half.z - 0.15f});
}

int groupNamed(const std::string& s)
{
    static const std::pair<const char*, int> names[] = {{"Future", Future}, {"Airport", Airport}, {"CityCrew", CityCrew}, {"Trailers", Trailers},
        {"Transit", Transit}, {"Emergency", Emergency}, {"Semis", Semis}, {"SemiTrailers", SemiTrailers}, {"Classics", Classics}, {"Luxury", Luxury},
        {"Heavy", Heavy}, {"Campers", Campers}, {"Military", Military}, {"Trucks", Trucks}, {"Vans", Vans}};
    for (const auto& [n, g] : names)
        if (s == n)
            return g;
    return Collection;
}

// A frame with an engine of its own for something that has none (a trailer), or whose own numbers nobody has written
// yet: `like`'s engine, gearbox, brakes and springs, sized to its weight.
redline::physics::VehicleSettings rig(const redline::physics::VehicleSettings& like, float mass, float height, float front, float rear, float track, float radiusFront, float radiusRear, float width, float steer, bool towed)
{
    auto p = like;
    const float k = mass / std::max(like.mass, 1.0f);
    p.mass = mass;
    for (float* x : {&p.engineTorque, &p.brakeTorque, &p.handbrakeTorque, &p.antiRollStiffness, &p.engineInertia})
        *x *= k;
    p.clutchStrength = (like.clutchStrength > 0 ? like.clutchStrength : 12.0f) * k;
    p.wheelbase = front - rear;
    p.axleCenter = (front + rear) * 0.5f;
    p.centerOfMassForward = (towed ? -0.15f : 0.0f) * p.wheelbase;
    p.centerOfMassHeight = std::min(like.centerOfMassHeight, height * 0.3f);
    p.frontTrack = p.rearTrack = track;
    p.finalDrive *= radiusRear / (like.rearWheelRadius > 0 ? like.rearWheelRadius : like.wheelRadius);
    p.wheelRadius = radiusFront;
    p.rearWheelRadius = radiusRear;
    p.wheelWidth = p.rearWheelWidth = width;
    p.wheelMass = std::max(8.0f, like.wheelMass * std::min(1.0f, k));
    p.rimRadius = 0;
    p.suspensionTravel = std::min(like.suspensionTravel, 0.16f);
    p.rideHeight = std::min(like.rideHeight, 0.07f);
    p.extraDroop = 0;
    p.axleLoadSprings = true;
    p.frontWheelLoad = p.rearWheelLoad = 0;
    p.liftFront = p.liftRear = p.lateralLimitG = p.landingGearReach = 0;
    p.rearAirRide = p.rearSteer = p.trailer = p.dolly = p.tracked = false;
    p.extraBoxes.clear();
    p.maxSteerDegrees = steer;
    return p;
}

int groupOfBike(const sandbox::bikes::BikeDesign& d)
{
    using sandbox::bikes::FrameStyle;
    switch (d.frame) {
    case FrameStyle::Cruiser: return Cruisers;
    case FrameStyle::StepThrough:
    case FrameStyle::Motocross:
    case FrameStyle::Enduro:
    case FrameStyle::MiniBike: return DirtBikes;
    default: return StreetBikes;
    }
}

int groupOf(const sandbox::CarDesign& d)
{
    const auto make = [&](std::initializer_list<const char*> names) {
        return std::any_of(names.begin(), names.end(), [&](const char* n) { return d.slug.rfind(n, 0) == 0; });
    };
    if (make({"volante-corse-salt-spear"})) // (ten metres of record breaker among quads of two)
        return Collection;
    if (make({"corvane-m-half", "corvane-duckling"}))
        return Military;
    if (make({"grizzard"}))
        return Machines;
    if (make({"hartland", "boreas"}))
        return Farm;
    if (make({"watchfire"}))
        return Emergency;
    if (d.transitBus || make({"alder-road-duchess", "grassland-silverliner", "blue-bored-vision", "prairie-coach-metroline"}))
        return Transit;
    switch (d.vehicleClass) {
    case VehicleClass::Compact:
    case VehicleClass::Sedan: return Everyday;
    case VehicleClass::Muscle: return Muscle;
    case VehicleClass::Sports: return make({"kazehara", "minato", "sorano", "hondont", "hoshida"}) ? Tuners : EuroSports;
    case VehicleClass::Supercar: return make({"falke", "lancet", "halcyon", "vargr", "sovrano"}) ? Hypercars : Supercars;
    case VehicleClass::Classic: return Classics;
    case VehicleClass::Luxury: return Luxury;
    case VehicleClass::OffRoad:
    case VehicleClass::Pickup: return Trucks;
    case VehicleClass::Van:
    case VehicleClass::Transit: return Vans;
    case VehicleClass::Emergency: return Emergency;
    case VehicleClass::CityService: return CityCrew;
    case VehicleClass::Military: return Military;
    case VehicleClass::Work: return Heavy;
    case VehicleClass::SemiTractor: return Semis;
    case VehicleClass::Trailer: return d.hitch ? Campers : d.drawbar ? Airport : SemiTrailers;
    case VehicleClass::Airport: return Airport;
    case VehicleClass::Camper: return Campers;
    case VehicleClass::Special:
    case VehicleClass::Motorcycle:
    case VehicleClass::Quad: return Quads;
    case VehicleClass::Collection: return Collection;
    default: return -1; // aircraft
    }
}

const char* engineName(sandbox::EngineSound s)
{
    static const char* names[] = {"inline4", "v6", "v8", "flat6", "inline6", "electric", "diesel", "v10", "v12", "steam"};
    return names[int(s)];
}

std::shared_ptr<Mesh> up(const redline::MeshData& d)
{
    return d.empty() ? nullptr : std::shared_ptr<Mesh>(new Mesh(d));
}

} // namespace

Fleet::Fleet()
{
    const auto& list = sandbox::carCatalogue();
    std::set<std::string> seen;
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& d = list[i];
        const std::string slug = sandbox::carSlug(d);
        if (groupOf(d) < 0 || !seen.insert(slug).second)
            continue;
        if (redline::fileExists(redline::assetPath("vehicles/" + slug + "/" + slug + ".carpack")))
            m_wanted.push_back(int(i));
    }
    // Every motorbike with a pack. (No bicycles and no kick scooters: an engine or a battery drives these.)
    const auto& rides = sandbox::bikes::bikeCatalogue();
    for (size_t i = 0; i < rides.size(); ++i)
        if (sandbox::bikes::hasEngine(rides[i]) && sandbox::bikes::bikePackInfo(rides[i]) && seen.insert(rides[i].pack).second)
            m_wanted.push_back(kBikes + int(i));
    std::error_code none;
    for (const auto& e : std::filesystem::directory_iterator(redline::assetPath("bay"), none))
        if (e.is_directory() && seen.insert(e.path().filename().string()).second)
            m_own.push_back(e.path().filename().string());
    std::sort(m_own.begin(), m_own.end());
    for (size_t i = 0; i < m_own.size(); ++i)
        m_wanted.push_back(kOwn + int(i));
    m_count = m_wanted.size();
    const unsigned n = std::clamp(std::thread::hardware_concurrency() / 2, 2u, 8u);
    for (unsigned i = 0; i < n; ++i)
        m_threads.emplace_back([this] { work(); });
}

Fleet::~Fleet()
{
    m_stop = true;
    m_room.notify_all();
    m_asked.notify_all();
    for (auto& t : m_threads)
        t.join();
}

void Fleet::work()
{
    for (size_t k; !m_stop && (k = m_next++) < m_wanted.size();) {
        auto m = std::make_unique<Model>();
        read(*m, m_wanted[k]);
        std::unique_lock<std::mutex> l(m_lock);
        m_room.wait(l, [&] { return m_stop || m_done.size() < 6; }); // (each is some 30 MB until it is on the card)
        m_done.push_back(std::move(m));
    }
    // From then on: whatever you come near, in full.
    while (!m_stop) {
        int which = -1, wanted = 0;
        {
            std::unique_lock<std::mutex> l(m_lock);
            m_asked.wait(l, [&] { return m_stop || (!m_ask.empty() && m_came.size() < 4); });
            if (m_stop)
                return;
            which = m_ask.front();
            m_ask.pop_front();
            wanted = m_models[size_t(which)].order;
        }
        auto m = std::make_unique<Model>();
        read(*m, wanted);
        std::lock_guard<std::mutex> l(m_lock);
        m_came.push_back({which, std::move(m)});
    }
}

// Made for a parking lot rather than its own trade: nothing crawls, nothing tips over, and everything turns.
static void handy(Model& m)
{
    auto& p = m.data.physics;
    if (p.gearRatios.empty())
        return;
    const float r = p.rearWheelRadius > 0 ? p.rearWheelRadius : p.wheelRadius, wanted = 7.0f; // m/s
    float top = p.redlineRpm * 0.10472f * r / std::max(0.01f, p.finalDrive * p.gearRatios.back());
    if (p.governedSpeed > 0)
        top = std::min(top, p.governedSpeed);
    if (top < wanted) {
        const float k = wanted / top;
        p.finalDrive /= k;
        p.engineTorque *= k;
        p.clutchStrength *= k;
        if (p.governedSpeed > 0)
            p.governedSpeed = wanted;
    }
    const float pull = p.engineTorque * p.finalDrive * p.gearRatios.front() / std::max(r, 0.1f) / p.mass;
    if (pull < 2.5f)
        p.engineTorque *= 2.5f / pull, p.clutchStrength *= 2.5f / pull;
    p.centerOfMassHeight = std::min(p.centerOfMassHeight, 0.22f * (p.frontTrack + (p.rearTrack > 0 ? p.rearTrack : p.frontTrack)));
    p.maxSteerDegrees = std::max(p.maxSteerDegrees, 30.0f);
}

const char* hitchName(Hitch h)
{
    static const char* names[] = {"nothing", "a hitch ball", "a fifth wheel in a pickup's bed", "a big rig's fifth wheel", "an airport tug's pin"};
    return names[int(h)];
}

bool Fleet::towPoint(const Model& by, const Model& t, vec3& at)
{
    if (t.takes == Hitch::None || by.bike >= 0)
        return false;
    if (t.takes == by.pulls) {
        at = by.pullsAt;
        return true;
    }
    if (by.trailer || by.pulls != Hitch::None)
        return false;
    const auto& p = by.data.physics;
    if (t.takes == Hitch::Bed) {
        at = {0, t.takesAt.y, p.axleCenter - 0.5f * p.wheelbase + 0.12f};
        return by.catalogue >= 0 && by.design().vehicleClass == VehicleClass::Pickup;
    }
    if (t.takes != Hitch::Ball || p.tracked || !by.tools.empty())
        return false;
    // A ball behind the bumper, for anything that would be sold with one and is heavy enough to hold the trailer.
    at = {0, t.takesAt.y, -by.half.z - 0.16f};
    switch (by.group) {
    case Trucks: case Vans: case CityCrew: case Heavy: case Farm: case Campers: case Emergency: case Quads: case Airport: case Wide: case Military:
        return t.towed.mass < p.mass * 1.6f;
    case Everyday: case Classics: case Luxury: case Muscle:
        return t.towed.mass < p.mass * 0.75f;
    default: return false;
    }
}

// What a machine came carrying: in the arena it picks up its own.
static bool sandboxLoad(const Model& m, int part)
{
    if (part < 0 || size_t(part) >= m.data.parts.size())
        return false;
    for (; part >= 0; part = m.data.parts[size_t(part)].parent)
        for (const char* w : {"container", "tarp", "gravel", "load_", "heap"})
            if (m.data.parts[size_t(part)].name.rfind(w, 0) == 0)
                return true;
    return false;
}

// A machine's moving gear as solid things of their own, and the rest of it as a few dozen boxes that leave the room
// under an arm, inside a bed or between tall legs open.
void Fleet::readTools(Model& m)
{
    using sandbox::PieceDriver;
    const auto& parts = m.data.parts;
    auto moves = [&](int i) {
        for (; i >= 0; i = parts[size_t(i)].parent)
            if (const auto& p = parts[size_t(i)]; p.driver == PieceDriver::Work && size_t(p.which) < m.data.workNames.size())
                if (const std::string& w = m.data.workNames[size_t(p.which)]; w.rfind("arm_", 0) == 0 || w == "hoist")
                    return true;
        return false;
    };
    for (const auto& piece : m.data.lightPieces) {
        if (piece.level != 2 || piece.part < 0 || piece.mesh.empty() || !moves(piece.part) || sandboxLoad(m, piece.part))
            continue;
        vec3 lo(1e9f), hi(-1e9f);
        JPH::VertexList v;
        JPH::IndexedTriangleList t;
        for (const auto& x : piece.mesh.vertices) {
            const vec3 q = x.position + piece.mesh.origin;
            lo = glm::min(lo, q), hi = glm::max(hi, q);
            v.push_back({q.x, q.y, q.z});
        }
        const std::string& name = parts[size_t(piece.part)].name;
        if (glm::length(hi - lo) < 0.45f || name.find("joystick") != std::string::npos || name.find("lever") != std::string::npos)
            continue;
        for (size_t k = 0; k + 2 < piece.mesh.indices.size(); k += 3) // (both sides: a bucket holds from within)
            t.push_back(JPH::IndexedTriangle(piece.mesh.indices[k], piece.mesh.indices[k + 1], piece.mesh.indices[k + 2], 0));
        if (auto r = JPH::MeshShapeSettings(std::move(v), std::move(t)).Create(); r.IsValid())
            m.tools.push_back({piece.part, (lo + hi) * 0.5f, r.Get()});
    }
    if (m.tools.empty())
        return;
    const auto& body = m.data.bodyMid.empty() ? m.data.body : m.data.bodyMid;
    vec3 lo(1e9f), hi(-1e9f);
    for (const auto& x : body.vertices)
        lo = glm::min(lo, x.position + body.origin), hi = glm::max(hi, x.position + body.origin);
    lo.y = std::max(lo.y, 0.35f);
    constexpr int nx = 3, ny = 4, nz = 9;
    std::vector<std::pair<vec3, vec3>> cell(size_t(nx * ny * nz), {vec3(1e9f), vec3(-1e9f)});
    const vec3 size = glm::max(hi - lo, vec3(0.1f)) / vec3(nx, ny, nz);
    for (size_t k = 0; k + 2 < body.indices.size(); k += 3) {
        const vec3 a = body.vertices[body.indices[k]].position + body.origin, b = body.vertices[body.indices[k + 1]].position + body.origin, c = body.vertices[body.indices[k + 2]].position + body.origin;
        const int n = std::clamp(int(std::max({glm::length(b - a), glm::length(c - a), glm::length(c - b)}) / 0.25f), 1, 24);
        for (int i = 0; i <= n; ++i)
            for (int j = 0; j <= n - i; ++j) {
                const vec3 q = a + (b - a) * (float(i) / float(n)) + (c - a) * (float(j) / float(n));
                if (q.y < lo.y)
                    continue;
                const glm::ivec3 g = glm::clamp(glm::ivec3((q - lo) / size), glm::ivec3(0), glm::ivec3(nx - 1, ny - 1, nz - 1));
                auto& e = cell[size_t((g.z * ny + g.y) * nx + g.x)];
                e.first = glm::min(e.first, q), e.second = glm::max(e.second, q);
            }
    }
    for (const auto& [a, b] : cell)
        if (a.x <= b.x && glm::length(b - a) > 0.2f)
            m.frame.push_back({(a + b) * 0.5f, glm::max((b - a) * 0.5f, vec3(0.06f))});
}

void Fleet::read(Model& m, int wanted)
{
    m.order = wanted;
    if (std::getenv("BAY_LOG"))
        redline::log::info("bay: reading " + (wanted >= kBikes ? std::string("bike") : wanted >= kOwn ? m_own[size_t(wanted - kOwn)] : sandbox::carSlug(sandbox::carCatalogue()[size_t(wanted)])));
    if (wanted >= kBikes) {
        m.bike = wanted - kBikes;
        readBike(m);
    } else if (wanted >= kOwn) {
        m.own = m_own[size_t(wanted - kOwn)];
        readOwn(m);
        handy(m);
    } else {
        m.catalogue = wanted;
        readCar(m);
        handy(m);
    }
}

void Fleet::readCar(Model& m)
{
    const auto& d = m.design();
    m.slug = sandbox::carSlug(d);
    m.name = d.make + " " + d.model;
    m.group = groupOf(d);
    m.electric = d.sound == sandbox::EngineSound::Electric;
    m.engine = d.engineTable.empty() ? engineName(d.sound) : d.engineTable;
    m.data = sandbox::buildCarModel(d);
    uint32_t pick = 2166136261u;
    for (char c : m.slug)
        pick = (pick ^ uint8_t(c)) * 16777619u;
    const sandbox::CarPaint p = sandbox::carPaint(d, pick);
    m.paint = glm::vec4(p.linear, p.metallic ? 8.0f : 0.0f);
    // How big it really is: the drawn body, not the design's round numbers.
    vec3 lo(1e9f), hi(-1e9f);
    int level = 0;
    for (const redline::MeshData* b : {&m.data.body, &m.data.bodyMid, &m.data.bodyFar}) {
        vec3 a(1e9f), z(-1e9f);
        for (const auto& v : b->vertices) {
            a = glm::min(a, v.position + b->origin);
            z = glm::max(z, v.position + b->origin);
        }
        ++level;
        if (b->empty())
            continue;
        if (lo.x > hi.x)
            lo = a, hi = z;
        else if (glm::length(z - hi) + glm::length(a - lo) > 1.0f) {
            char t[200];
            std::snprintf(t, sizeof t, "bay: %s: detail level %d reaches %.1f %.1f %.1f .. %.1f %.1f %.1f", m.slug.c_str(), level, double(a.x), double(a.y), double(a.z), double(z.x), double(z.y), double(z.z));
            redline::log::info(t);
        }
    }
    m.half = {std::max(-lo.x, hi.x), hi.y, std::max(-lo.z, hi.z)};
    // (Two far models have a corner flung metres away: leave out the triangles that reach it.)
    auto& away = m.data.bodyFar;
    std::vector<uint32_t> keep;
    for (size_t t = 0; t + 2 < away.indices.size(); t += 3) {
        bool in = true;
        for (size_t c = 0; c < 3; ++c) {
            const vec3 q = away.vertices[away.indices[t + c]].position + away.origin;
            in = in && glm::all(glm::greaterThan(q, lo - 0.6f)) && glm::all(glm::lessThan(q, hi + 0.6f));
        }
        if (in)
            keep.insert(keep.end(), {away.indices[t], away.indices[t + 1], away.indices[t + 2]});
    }
    away.indices = std::move(keep);
    if (m.half.x > 1.85f)
        m.group = Wide;
    readTools(m);
    const Hitch kind = m.data.drawbar ? Hitch::Pin : Hitch::Wheel;
    if (m.data.physics.trailer) {
        m.trailer = true;
        m.towed = m.data.physics;
        m.takes = d.hitch == 1 ? Hitch::Ball : d.hitch == 2 ? Hitch::Bed : kind;
        m.takesAt = m.data.coupling;
        if (m.data.rearPin.z != 0)
            m.pulls = Hitch::Pin, m.pullsAt = m.data.rearPin;
    } else if (m.data.coupling.z != 0)
        m.pulls = kind, m.pullsAt = m.data.coupling;
    // Its wheels stand where the trailer's do. (It could drive itself, steered from where its hitch would be held up.)
    if (m.data.physics.trailer) {
        auto& p = m.data.physics;
        const auto& all = sandbox::carCatalogue();
        const float mass = std::max(300.0f, p.mass - d.cargoMass);
        const auto like = std::find_if(all.begin(), all.end(), [&](const auto& x) { return x.slug == (mass > 4500 ? "freightlurker-roadhog-590" : "garland-haulmate-work-van"); });
        const float r = p.wheelRadius, rr = p.rearWheelRadius > 0 ? p.rearWheelRadius : r;
        const float a = p.axleCenter + p.wheelbase * 0.5f, b = p.axleCenter - p.wheelbase * 0.5f;
        if (!m.data.wheelsHidden) {
            m.spotData.push_back({m.data.wheel, m.data.wheelFar});
            if (!m.data.wheelRear.empty())
                m.spotData.push_back({m.data.wheelRear, m.data.wheelRearFar});
            for (int k = 0; k < 4; ++k) {
                const bool left = k % 2 == 0, back = k >= 2;
                if (m.data.singleAxle && back)
                    continue;
                const float z = m.data.singleAxle ? p.axleCenter : back ? b : a, x = 0.5f * (back ? p.rearTrack : p.frontTrack);
                const bool cart = p.dolly && !back;
                m.spots.push_back({back ? int(m.spotData.size()) - 1 : 0, {left ? x : -x, back ? rr : r, z}, left, cart ? k : left ? 2 : 3, cart, back ? rr : r});
            }
        }
        const float rear = p.dolly ? b : p.axleCenter, front = p.dolly ? a : std::clamp(m.half.z - 0.6f, rear + 1.0f, rear + 9.0f);
        const auto hull = p.hullPoints;
        p = rig(like->physics, mass, m.half.y, front, rear, std::max(p.frontTrack, p.rearTrack), p.dolly ? r : rr, rr, p.wheelWidth, 46, true);
        p.hullPoints = hull;
        lowNose(p, m.half);
        m.engine = engineName(like->sound);
        m.electric = false;
    }
    // Solid: the physics hull, or a box.
    JPH::Array<JPH::Vec3> pts;
    for (const vec3& q : m.data.physics.hullPoints)
        pts.push_back(redline::physics::toJolt(q));
    if (pts.size() >= 4) {
        auto r = JPH::ConvexHullShapeSettings(pts, 0.03f).Create();
        if (r.IsValid())
            m.shape = r.Get();
    }
    if (!m.shape)
        m.shape = JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, m.half.y * 0.5f + 0.1f, 0), JPH::Quat::sIdentity(),
                                                       new JPH::BoxShape(JPH::Vec3(m.half.x, std::max(0.1f, m.half.y * 0.5f - 0.1f), m.half.z)))
                       .Create()
                       .Get();
}

// One of ours (tools/make_packs.py): a light pack, and a page of words about it.
void Fleet::readOwn(Model& m)
{
    const std::string at = redline::assetPath("bay/" + m.own + "/" + m.own);
    m.slug = m.name = m.own;
    std::ifstream in(at + ".txt");
    std::string line, like = "garland-g-650-mover-26", pack = at + ".carpack";
    float mass = 2000, steer = 40, front = 1, rear = -1, track = 1.5f, tyres[3] = {0.35f, 0.35f, 0.25f};
    bool towed = false;
    float tracks = 0;
    std::vector<vec3> hull;
    std::vector<std::array<std::string, 2>> rides; // (a moving piece's parent and its control)
    static const char* const levers[4] = {"lift", "swing", "reach", "tilt"};
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string w;
        s >> w;
        if (w == "name")
            std::getline(s >> std::ws, m.name);
        else if (w == "group")
            s >> w, m.group = groupNamed(w);
        else if (w == "like")
            s >> like;
        else if (w == "pack")
            s >> w, pack = redline::assetPath(w);
        else if (w == "paint")
            for (int k = 0; k < 3; ++k) {
                s >> m.paint[k];
                m.paint[k] = toLinear(m.paint[k]);
            }
        else if (w == "mass")
            s >> mass;
        else if (w == "steer")
            s >> steer;
        else if (w == "axles")
            s >> front >> rear;
        else if (w == "track")
            s >> track;
        else if (w == "tyres")
            s >> tyres[0] >> tyres[1] >> tyres[2];
        else if (w == "towed")
            towed = true;
        else if (w == "tracked")
            s >> tracks;
        else if (w == "treads")
            s >> m.shoes >> m.treadX;
        else if (w == "tread") {
            float y, z;
            s >> y >> z;
            m.tread.push_back({z, y});
        } else if (w == "part") {
            sandbox::PiecePart q;
            std::array<std::string, 2> ride;
            s >> q.name >> ride[0] >> ride[1] >> q.pivot.x >> q.pivot.y >> q.pivot.z >> q.axis.x >> q.axis.y >> q.axis.z >> q.degrees >> q.slide;
            m.data.parts.push_back(q);
            rides.push_back(ride);
        } else if (w == "lever") {
            float low, high;
            s >> w >> low >> high;
            for (size_t k = 0; k < 4; ++k)
                if (w == levers[k]) {
                    m.data.levers = true;
                    m.data.leverLow[k] = low, m.data.leverHigh[k] = high;
                    std::getline(s >> std::ws, m.data.leverNames[k]);
                    if (k == 1 && low <= -1 && high >= 1)
                        m.data.swingWraps = true;
                    m.data.workNames.push_back("arm_" + w);
                }
        }
        else if (w == "takes" || w == "pulls") {
            std::string how;
            vec3 p;
            s >> how >> p.x >> p.y >> p.z;
            (w == "takes" ? m.takes : m.pulls) = how == "ball" ? Hitch::Ball : how == "pin" ? Hitch::Pin : Hitch::Wheel;
            (w == "takes" ? m.takesAt : m.pullsAt) = p;
        }
        else if (w == "wheel") {
            Model::Spot p;
            s >> p.kind >> p.at.x >> p.at.y >> p.at.z >> p.left >> p.corner >> p.steers >> p.radius;
            m.spots.push_back(p);
        } else if (w == "hull") {
            vec3 p;
            s >> p.x >> p.y >> p.z;
            hull.push_back(p);
        }
    }
    for (size_t i = 0; i < rides.size(); ++i) {
        auto& parts = m.data.parts;
        auto& p = parts[i];
        const auto named = [&](const std::string& n) {
            for (size_t k = 0; k < parts.size(); ++k)
                if (parts[k].name == n)
                    return int(k);
            return -1;
        };
        p.parent = named(rides[i][0]);
        const std::string& how = rides[i][1];
        if (how.rfind("aim:", 0) == 0)
            p.driver = sandbox::PieceDriver::Aim, p.which = named(how.substr(4));
        else if (how == "level")
            p.driver = sandbox::PieceDriver::Level;
        else
            for (size_t k = 0; k < m.data.workNames.size(); ++k)
                if (m.data.workNames[k] == "arm_" + how)
                    p.driver = sandbox::PieceDriver::Work, p.which = int(k);
    }
    for (size_t i = 0; i < m.tread.size(); ++i)
        m.treadLong += glm::distance(m.tread[i], m.tread[(i + 1) % m.tread.size()]);
    m.paint.w = m.group == Future ? 8.0f : 0.0f;
    auto join = [](redline::MeshData& to, redline::MeshData& from) {
        const uint32_t base = uint32_t(to.vertices.size());
        for (redline::Vertex v : from.vertices) {
            v.position += from.origin - to.origin;
            to.vertices.push_back(v);
        }
        for (uint32_t i : from.indices)
            to.indices.push_back(base + i);
    };
    auto& d = m.data;
    for (auto& [name, mesh] : sandbox::readOneOffPack(pack)) {
        if (name == "body")
            d.body = std::move(mesh);
        else if (name == "glass")
            d.glass = std::move(mesh);
        else if (name == "mid")
            d.bodyMid = std::move(mesh);
        else if (name == "shoe")
            m.shoeData = std::move(mesh);
        else if (const auto it = name.rfind("lp", 0) != 0 ? d.parts.end() : std::find_if(d.parts.begin(), d.parts.end(), [&](const auto& x) { return name.compare(4, std::string::npos, x.name) == 0; }); it != d.parts.end())
            d.lightPieces.push_back({it->name, int(it - d.parts.begin()), name[2] - '0', std::move(mesh)});
        else if (name.rfind("lp1:", 0) == 0) // (these come after the bodies)
            join(d.body, mesh);
        else if (name.rfind("lp2:", 0) == 0)
            join(d.bodyMid, mesh);
        else if (name.rfind("wheel", 0) == 0) {
            const bool far = name.find("_far") != std::string::npos;
            const size_t k = name.rfind("wheel_", 0) == 0 ? (name.rfind("wheel_rear", 0) == 0 ? 1 : 0) : size_t(std::atoi(name.c_str() + 5));
            if (m.spotData.size() <= k)
                m.spotData.resize(k + 1);
            m.spotData[k][far ? 1 : 0] = std::move(mesh);
        }
    }
    vec3 lo(1e9f), hi(-1e9f);
    for (const auto& v : d.bodyMid.vertices) {
        lo = glm::min(lo, v.position + d.bodyMid.origin);
        hi = glm::max(hi, v.position + d.bodyMid.origin);
    }
    for (const auto& piece : d.lightPieces)
        for (const auto& v : piece.mesh.vertices)
            lo = glm::min(lo, v.position + piece.mesh.origin), hi = glm::max(hi, v.position + piece.mesh.origin);
    m.half = {std::max(-lo.x, hi.x), hi.y, std::max(-lo.z, hi.z)};
    if (m.half.x > (m.group == Military ? 2.5f : 1.85f))
        m.group = Wide;
    if (hull.empty()) // the outermost points in some ninety directions, kept off the ground
        for (int k = 0; k < 90; ++k) {
            const float y = 1 - (float(k) + 0.5f) / 45.0f, a = 2.39996f * float(k), r = std::sqrt(1 - y * y);
            const vec3 way = vec3(std::cos(a) * r, y, std::sin(a) * r) / m.half;
            vec3 best(0.0f);
            float most = -1e9f;
            for (const auto& v : d.bodyMid.vertices)
                if (const vec3 q = glm::max(v.position + d.bodyMid.origin, vec3(-1e9f, 0.32f, -1e9f)); glm::dot(q, way) > most)
                    most = glm::dot(q, way), best = q;
            hull.push_back(best);
        }
    const auto& all = sandbox::carCatalogue();
    const auto it = std::find_if(all.begin(), all.end(), [&](const auto& x) { return sandbox::carSlug(x) == like; });
    const auto& base = it == all.end() ? all.front() : *it;
    d.physics = rig(base.physics, mass, m.half.y, front, rear, track, tyres[0], tyres[1], tyres[2], steer, towed);
    d.physics.hullPoints = hull;
    if (tracks > 0) {
        auto& p = d.physics;
        p.tracked = true;
        p.governedSpeed = tracks;
        p.rearTrack = p.frontTrack;
        p.engineTorque = mass * 18.0f / (p.redlineRpm * 0.10472f); // some 18 kW a tonne
    }
    if (towed) {
        m.trailer = true;
        // Towed, it rolls as the catalogue's trailers of its kind do, on its own axles.
        const char* kin = m.takes == Hitch::Wheel ? "great-drain-everlast-53-dry-van" : "halloran-payload-28";
        const auto like2 = std::find_if(all.begin(), all.end(), [&](const auto& x) { return sandbox::carSlug(x) == kin; });
        float a = -1e9f, b = 1e9f, r = tyres[1];
        for (const auto& w : m.spots)
            a = std::max(a, w.at.z), b = std::min(b, w.at.z), r = w.radius;
        if (m.takes == Hitch::None && a - b < 0.5f)
            a += 0.5f, b -= 0.5f;
        auto& t = m.towed = rig((like2 == all.end() ? base : *like2).physics, mass, m.half.y, std::max(a, (a + b) / 2 + 0.25f), std::min(b, (a + b) / 2 - 0.25f), track, r, r, tyres[2], 0, true);
        const float axle = t.axleCenter, share = m.takes == Hitch::Wheel ? 0.3f : m.takes == Hitch::None ? 0.0f : 0.12f;
        t.trailer = true;
        t.engineTorque = 1.0f;
        t.governedSpeed = 0;
        t.centerOfMassForward = share * (m.takesAt.z - axle);
        t.frontWheelLoad = t.rearWheelLoad = mass * (1 - share) * 0.25f;
        t.centerOfMassHeight = std::min(0.37f * m.half.y, 0.5f * track);
        t.hullPoints = hull;
        if (m.takes != Hitch::None) { // it stands on its legs or its jack when nothing holds its nose up
            const float y = std::max(0.35f, m.takesAt.y - 0.1f), z = m.takesAt.z - (m.takes == Hitch::Wheel ? 2.6f : 0.35f);
            t.extraBoxes.push_back({{0, y, z}, {m.takes == Hitch::Wheel ? 0.75f : 0.08f, 0.06f, 0.1f}});
            t.landingGearReach = y - 0.06f;
        }
        lowNose(d.physics, m.half);
    }
    d.driverDoor.z = towed ? 0.0f : front * 0.5f;
    m.engine = base.engineTable.empty() ? engineName(base.sound) : base.engineTable;
    m.electric = base.sound == sandbox::EngineSound::Electric;
    JPH::Array<JPH::Vec3> pts;
    for (const vec3& q : hull)
        pts.push_back(redline::physics::toJolt(q));
    if (auto r = JPH::ConvexHullShapeSettings(pts, 0.03f).Create(); r.IsValid())
        m.shape = r.Get();
    else
        m.shape = new JPH::BoxShape(JPH::Vec3(m.half.x, 0.5f, m.half.z));
}

void Fleet::readBike(Model& m)
{
    const auto& d = sandbox::bikes::bikeCatalogue()[size_t(m.bike)];
    m.slug = d.pack;
    m.name = d.maker + " " + d.name;
    m.group = groupOfBike(d);
    m.electric = d.engine == sandbox::bikes::EngineLayout::Electric;
    m.paint = glm::vec4(glm::max(glm::pow(glm::max(d.frameColour, vec3(0.0f)), vec3(2.2f)), vec3(0.002f)), 0.0f);
    // Its farthest model in one piece (wheels put on their axles), for its size.
    const auto* info = sandbox::bikes::bikePackInfo(d);
    vec3 lo(1e9f), hi(-1e9f);
    for (const auto& [name, mesh] : sandbox::bikes::readBikePack(d.pack, false)) {
        if (name.size() < 2 || name.substr(name.size() - 2) != "@3")
            continue;
        const vec3 shift = name.rfind("wheel_front", 0) == 0 ? info->wheelCentre[0] : name.rfind("wheel_rear", 0) == 0 ? info->wheelCentre[1] : vec3(0.0f);
        auto& all = m.data.bodyFar;
        const uint32_t base = uint32_t(all.vertices.size());
        for (redline::Vertex v : mesh.vertices) {
            v.position += shift + mesh.origin;
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
            all.vertices.push_back(v);
        }
        for (uint32_t i : mesh.indices)
            all.indices.push_back(base + i);
    }
    m.half = {std::max(-lo.x, hi.x), hi.y, std::max(-lo.z, hi.z)};
    m.shape = JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, m.half.y * 0.5f, 0), JPH::Quat::sIdentity(),
                                                  new JPH::BoxShape(JPH::Vec3(std::max(0.12f, m.half.x * 0.7f), m.half.y * 0.5f, m.half.z)))
                  .Create()
                  .Get();
}

void Fleet::finish(Model& m)
{
    auto& d = m.data;
    // Farther off, its separate pieces are part of the body (a digger has a hundred, and each would be a draw).
    if (!d.bodyMid.empty() && !d.lightPieces.empty()) {
        std::vector<glm::mat3> turn;
        std::vector<vec3> shift;
        sandbox::posePieces(d, sandbox::OneOffPose{}, turn, shift);
        for (const auto& p : d.lightPieces)
            if (p.level == 2 && p.part >= 0 && size_t(p.part) < turn.size()) {
                const uint32_t base = uint32_t(d.bodyMid.vertices.size());
                const glm::mat3& r = turn[size_t(p.part)];
                for (redline::Vertex v : p.mesh.vertices) {
                    v.position = r * (v.position + p.mesh.origin) + shift[size_t(p.part)] - d.bodyMid.origin;
                    v.normal = r * v.normal;
                    d.bodyMid.vertices.push_back(v);
                }
                for (uint32_t i : p.mesh.indices)
                    d.bodyMid.indices.push_back(base + i);
            }
    }
    m.mid = up(d.bodyMid);
    if (!m.mid) // (too small for two: always drawn in full)
        keepNear(m, m), m.near = {2, 1e18};
    m.wheelFar[0] = up(d.wheelFar.empty() ? d.wheel : d.wheelFar);
    m.wheelFar[1] = up(d.wheelRearFar.empty() ? d.wheelRear : d.wheelRearFar);
    for (auto& w : m.spotData)
        m.spotWheel.push_back({nullptr, up(w[1].empty() ? w[0] : w[1])});
    m.spotData.clear();
    if (!m.shoe && !m.shoeData.empty() && m.tread.size() > 2) // (a few dozen triangles: always here)
        m.shoe = up(m.shoeData);
    m.shoeData = {};
    if (m.bike >= 0) {
        d.bodyFar = redline::MeshData{};
        std::vector<redline::MeshInstance> none; // (asking to draw it is what reads it in)
        m_bikes.draw(none, m.bike, vec3(0.0f), glm::quat(1, 0, 0, 0), {}, m.paint, 100.0f);
        ++m_rides;
        return;
    }
    if (!d.lightPieces.empty()) {
        std::vector<glm::mat3> turn;
        std::vector<vec3> shift;
        sandbox::posePieces(d, sandbox::OneOffPose{}, turn, shift);
        for (const auto& p : d.lightPieces)
            if (p.part >= 0 && size_t(p.part) < turn.size())
                m.pieces.push_back({p.part, p.level, p.level == 1 && !m.mid ? up(p.mesh) : nullptr, turn[size_t(p.part)], shift[size_t(p.part)]});
    }
    for (redline::MeshData* x : {&d.body, &d.glass, &d.bodyMid, &d.bodyFar, &d.wheel, &d.wheelFar, &d.wheelRear, &d.wheelRearFar, &d.wheelRim,
                                 &d.wheelRimFar, &d.tyreFlat, &d.tyreFlatFar, &d.caliper, &d.caliperRear})
        *x = redline::MeshData{};
    d.lightPieces = {};
}

// The close-up meshes of `from` (the same model, just read) onto the card, as m's.
void Fleet::keepNear(Model& m, Model& from)
{
    auto& d = from.data;
    m.body = up(d.body);
    m.glass = up(d.glass);
    m.wheel[0] = up(d.wheel);
    m.wheel[1] = up(d.wheelRear);
    if (&m == &from)
        return;
    for (size_t k = 0; k < m.spotWheel.size() && k < from.spotData.size(); ++k)
        m.spotWheel[k][0] = up(from.spotData[k][0]);
    size_t k = 0;
    for (const auto& p : d.lightPieces)
        if (p.part >= 0 && p.part < int(d.parts.size()) && k < m.pieces.size()) {
            if (m.pieces[k].level == 1)
                m.pieces[k].mesh = up(p.mesh);
            ++k;
        }
}

void Fleet::update(float dt)
{
    m_bikes.update(dt);
    m_clock += dt;
    std::pair<int, std::unique_ptr<Model>> one{-1, nullptr}; // (one a frame: each takes a millisecond or two to put on the card)
    {
        std::lock_guard<std::mutex> l(m_lock);
        if (!m_came.empty()) {
            one = std::move(m_came.front());
            m_came.pop_front();
        }
    }
    if (!one.second)
        return;
    m_asked.notify_all();
    Model& m = m_models[size_t(one.first)];
    keepNear(m, *one.second);
    m.near.state = 2;
    size_t held = 0;
    Model* oldest = nullptr;
    for (Model& o : m_models)
        if (o.near.state == 2 && o.mid) {
            ++held;
            if (o.near.used < m_clock - 1 && (!oldest || o.near.used < oldest->near.used))
                oldest = &o;
        }
    if (held > kNearMost && oldest) {
        oldest->near.state = 0;
        oldest->body = oldest->glass = oldest->wheel[0] = oldest->wheel[1] = nullptr;
        for (auto& w : oldest->spotWheel)
            w[0] = nullptr;
        for (auto& p : oldest->pieces)
            if (p.level == 1)
                p.mesh = nullptr;
    }
}

bool Fleet::load()
{
    m_bikes.update(0.0f);
    for (int i = 0; i < 2; ++i) {
        std::unique_ptr<Model> m;
        {
            std::lock_guard<std::mutex> l(m_lock);
            if (!m_done.empty()) {
                m = std::move(m_done.front());
                m_done.pop_front();
            }
        }
        m_room.notify_one();
        if (!m)
            break;
        finish(*m);
        if (std::getenv("BAY_LOG"))
            redline::log::info("bay: in " + m->slug);
        m_loadingName = m->name;
        m_models.push_back(std::move(*m));
        ++m_taken;
    }
    if (m_taken < m_count || m_bikes.resident() < m_rides)
        return false;
    // The order the workers finished in is chance: back to the catalogue's.
    std::sort(m_models.begin(), m_models.end(), [](const Model& a, const Model& b) {
        return a.trailer != b.trailer ? b.trailer : a.order < b.order;
    });
    m_tidy = size_t(std::count_if(m_models.begin(), m_models.end(), [](const Model& m) { return !m.trailer; }));
    return true;
}

int Fleet::find(const std::string& slug) const
{
    for (size_t i = 0; i < m_models.size(); ++i)
        if (m_models[i].slug == slug)
            return int(i);
    return -1;
}

void Fleet::draw(std::vector<redline::MeshInstance>& out, const Model& m, const vec3& at, const glm::quat& turn, int lights,
                 const vec3& eye, const std::array<redline::physics::WheelState, 4>* wheels, bool isNear, const sandbox::OneOffPose* work, bool wheelsOnly, const std::vector<Moved>* moved) const
{
    if (m.bike >= 0) {
        sandbox::bikes::BikePackPose stood;
        stood.standDown = true;
        return drawBike(out, m, at, turn, stood, lights, eye);
    }
    const auto& md = m.data;
    const float dist = std::max(0.0f, glm::length(at - eye) - std::max(0.0f, m.half.z - 2.5f));
    const glm::mat3 r = glm::mat3_cast(turn);
    // Never the farthest model: on many it is torn.
    int level = !m.mid ? 1 : forceLevel ? std::min(forceLevel, 2) : dist < kNear || isNear ? 1 : 2;
    if (m.mid && (level == 1 || dist < kAsk) && forceLevel != 2) {
        m.near.used = m_clock;
        if (m.near.state == 0) {
            m.near.state = 1;
            std::lock_guard<std::mutex> l(m_lock);
            m_ask.push_back(int(&m - m_models.data()));
            m_asked.notify_one();
        }
    }
    if (m.near.state != 2)
        level = std::max(level, 2);
    auto add = [&](const Mesh* mesh, const glm::mat3& rot, const vec3& pos, const glm::vec4& params) -> redline::MeshInstance* {
        if (!mesh)
            return nullptr;
        redline::MeshInstance i;
        i.mesh = mesh;
        i.rotation = rot;
        i.position = pos;
        i.params = params;
        out.push_back(i);
        return &out.back();
    };
    const glm::vec4 params(vec3(m.paint), m.paint.w + float(lights));
    const bool posedWork = work && level == 1;
    const Mesh* body = (level == 1 && m.body ? m.body : m.mid).get();
    if (auto* i = wheelsOnly ? nullptr : add(body, r, at, params); i && level == 1) {
        i->shadowMesh = (m.mid ? m.mid : m.body).get(); // (the modelled cabin is hidden in the shell)
        i->shadowMeshEverywhere = m.mid != nullptr;
    }
    if (level == 1 && !wheelsOnly)
        add(m.glass.get(), r, at, {0, 0, 0, 32});
    // Its separate pieces; on the move, those that go with its wheels (a loader's wheels, a prop shaft) turn.
    std::vector<glm::mat3> turns;
    std::vector<vec3> shifts;
    if (wheels && !m.pieces.empty()) {
        sandbox::OneOffPose pose;
        if (posedWork)
            pose = *work;
        const glm::quat bars = glm::inverse(turn) * (*wheels)[0].steering;
        const vec3 f = bars * vec3(0, 0, 1);
        pose.steer = std::atan2(f.x, f.z);
        pose.wheelTurn = pose.driveTurn = std::fmod(glm::degrees((*wheels)[2].spinAngle), 360.0f);
        sandbox::posePieces(md, pose, turns, shifts);
    }
    for (const auto& p : m.pieces)
        if (!wheelsOnly && p.mesh && p.level == (body == m.body.get() ? 1 : 2) && !(work && sandboxLoad(m, p.part))) {
            const bool posed = size_t(p.part) < turns.size();
            add(p.mesh.get(), r * (posed ? turns[size_t(p.part)] : p.turn), at + r * (posed ? shifts[size_t(p.part)] : p.shift), params);
        }
    if (dist > 220.0f)
        return;
    const auto& ps = md.physics;
    if (level == 1 && m.shoe) // the tracks, shoe by shoe along their line, as far on as the wheels have rolled
        for (int side = 0; side < 2; ++side) {
            const float gone = wheels ? 0.5f * ((*wheels)[size_t(side)].spinAngle + (*wheels)[size_t(side + 2)].spinAngle) * ps.wheelRadius : 0.0f;
            const float pitch = m.treadLong / float(m.shoes);
            // (the line runs over the front and back along the ground, or the other way: forwards is backwards below)
            float area = 0;
            for (size_t i = 0; i < m.tread.size(); ++i) {
                const glm::vec2 a = m.tread[i], b = m.tread[(i + 1) % m.tread.size()];
                area += a.x * b.y - a.y * b.x;
            }
            const float way = area > 0 ? -1.0f : 1.0f; // (going round from z to y, the bottom runs forwards)
            float from = std::fmod(way * gone, pitch);
            if (from < 0)
                from += pitch;
            size_t i = 0;
            float passed = 0;
            for (int k = 0; k < m.shoes; ++k) {
                const float want = from + pitch * float(k);
                glm::vec2 a = m.tread[i], b = m.tread[(i + 1) % m.tread.size()];
                while (passed + glm::distance(a, b) < want && i + 1 < m.tread.size()) {
                    passed += glm::distance(a, b);
                    ++i;
                    a = m.tread[i], b = m.tread[(i + 1) % m.tread.size()];
                }
                const glm::vec2 t = (b - a) / std::max(glm::distance(a, b), 1e-5f), q = a + t * (want - passed);
                // A shoe lies flat with its outside down: along the line's bottom run it isn't turned at all.
                const glm::vec2 along = area > 0 ? t : -t;
                const float tip = -std::atan2(along.y, along.x);
                add(m.shoe.get(), glm::mat3_cast(turn * glm::angleAxis(tip, vec3(1, 0, 0))), at + turn * vec3(side == 0 ? m.treadX : -m.treadX, q.y, q.x), {vec3(0), 0});
            }
        }
    if (!m.spotWheel.empty()) {
        for (const auto& s : m.spots) {
            vec3 p = s.at;
            glm::quat way = turn;
            float spin = 0;
            if (wheels) {
                const auto& w = (*wheels)[size_t(s.corner)];
                const float own = s.corner >= 2 && ps.rearWheelRadius > 0 ? ps.rearWheelRadius : ps.wheelRadius;
                p.y += std::clamp((glm::inverse(turn) * (w.position - at)).y - own, -0.12f, 0.12f);
                spin = w.spinAngle * own / s.radius;
                if (s.steers)
                    way = w.steering;
            }
            const glm::quat flip = s.left ? glm::quat(1, 0, 0, 0) : glm::angleAxis(3.14159265f, vec3(0, 1, 0));
            if (moved) {
                const Moved& q = (*moved)[size_t(&s - m.spots.data())];
                p = q.turn * p + q.shift;
                way = way * glm::quat_cast(q.turn);
            }
            const auto& w = m.spotWheel[size_t(s.kind)];
            add((level == 1 && w[0] ? w[0] : w[1]).get(), glm::mat3_cast(way * flip * glm::angleAxis(s.left ? spin : -spin, vec3(1, 0, 0))), at + turn * p, m.group == Military || ps.tracked ? params : glm::vec4(0)); // (an army paints its wheels too)
        }
        return;
    }
    if (md.wheelsHidden)
        return;
    const vec3 along = turn * vec3(0, 0, 1);
    for (int i = 0; i < 4; ++i) {
        if (md.singleFront && i == 1)
            continue;
        const bool left = i % 2 == 0, rear = i >= 2;
        const float sizeR = rear && ps.rearWheelRadius > 0 ? ps.rearWheelRadius / ps.wheelRadius : 1.0f;
        const float sizeW = rear && ps.rearWheelWidth > 0 ? ps.rearWheelWidth / ps.wheelWidth : 1.0f;
        vec3 where;
        glm::quat steer = turn;
        float spin = 0.0f;
        if (wheels) {
            where = (*wheels)[size_t(i)].position;
            steer = (*wheels)[size_t(i)].steering;
            spin = (*wheels)[size_t(i)].spinAngle;
            if (md.singleFront && i == 0)
                where = 0.5f * (where + (*wheels)[1].position);
        } else {
            const float track = md.singleFront && !rear ? 0.0f : rear ? ps.rearTrack : ps.frontTrack;
            where = at + turn * vec3((left ? 0.5f : -0.5f) * track, ps.wheelRadius * sizeR, ps.axleCenter + (rear ? -0.5f : 0.5f) * ps.wheelbase);
        }
        const glm::quat flip = left ? glm::quat(1, 0, 0, 0) : glm::angleAxis(3.14159265f, vec3(0, 1, 0));
        const glm::quat roll = glm::angleAxis(left ? spin : -spin, vec3(1, 0, 0));
        const int a = rear && m.wheel[1] ? 1 : 0;
        const glm::mat3 size = rear && a == 0 ? glm::mat3(sizeW, 0, 0, 0, sizeR, 0, 0, 0, sizeR) : glm::mat3(1.0f);
        const Mesh* mesh = (level == 1 && m.wheel[a] ? m.wheel[a] : m.wheelFar[a]).get();
        const glm::mat3 rot = glm::mat3_cast(steer * flip * roll) * size;
        const glm::vec4 params(md.paintedWheels ? vec3(m.paint) : vec3(0.0f), 0.0f);
        const vec3 axle = turn * vec3(left ? 1.0f : -1.0f, 0, 0);
        const int axles = rear && md.tandemSpread > 0 ? 2 : 1;
        for (int k = 0; k < axles; ++k) {
            const vec3 p = axles == 2 ? where + along * ((k ? -0.5f : 0.5f) * md.tandemSpread) : where;
            if (md.duals && !md.twinWheels && md.tractor && rear) {
                add(mesh, rot, p + axle * 0.165f, params);
                add(mesh, rot, p - axle * 0.165f, params);
            } else
                add(mesh, rot, p, params);
        }
    }
}

void Fleet::drawBike(std::vector<redline::MeshInstance>& out, const Model& m, const vec3& at, const glm::quat& turn,
                     const sandbox::bikes::BikePackPose& pose, int lights, const vec3& eye) const
{
    m_bikes.draw(out, m.bike, at, turn, pose, glm::vec4(vec3(m.paint), float(lights)), forceLevel ? (forceLevel == 1 ? 5.0f : forceLevel == 2 ? 60.0f : 150.0f) : glm::length(at - eye));
}

} // namespace bay
