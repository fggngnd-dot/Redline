#include "Fleet.h"

#include <OneOffCars.h>
#include <bikes/BikePacks.h>
#include <redline/Log.h>
#include <redline/Textures.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include <glm/vector_relational.hpp>

namespace bay {

using glm::vec3;
using redline::Mesh;
using sandbox::VehicleClass;

// In the order they open.
enum { Everyday, Muscle, Tuners, Trucks, Quads, StreetBikes, Cruisers, DirtBikes, EuroSports, Classics, Luxury, Supercars, Vans, Emergency, Hypercars, CityCrew, Heavy, Collection };

const std::vector<Group>& groups()
{
    static const std::vector<Group> list{
        {"EVERYDAY", "SEDANS, WAGONS & COMPACTS", {0.16f, 0.50f, 0.73f}},
        {"MUSCLE", "BIG ENGINES, WIDE HOODS", {0.80f, 0.23f, 0.18f}},
        {"TUNERS", "KAZEHARA, MINATO & FRIENDS", {0.55f, 0.27f, 0.68f}},
        {"PICKUPS & 4X4", "BEDS, WINCHES, MUD", {0.58f, 0.38f, 0.16f}},
        {"ATVS & TRIKES", "QUADS, SIDE-BY-SIDES, 3 WHEELS", {0.45f, 0.62f, 0.14f}, true},
        {"STREET BIKES", "SUPERBIKES, NAKEDS & TOURERS", {0.90f, 0.30f, 0.10f}, true},
        {"CRUISERS", "BOBBERS, CHOPPERS & BAGGERS", {0.36f, 0.16f, 0.14f}, true},
        {"DIRT & SCOOTERS", "MOTOCROSS, ENDURO, TWIST-AND-GO", {0.66f, 0.50f, 0.28f}, true},
        {"SPORTS", "COUPES & TRACK CARS", {0.93f, 0.50f, 0.10f}},
        {"CLASSICS", "OLD GOLD", {0.12f, 0.52f, 0.47f}},
        {"LUXURY", "LIMOUSINES & GRAND SALOONS", {0.20f, 0.24f, 0.42f}},
        {"SUPERCARS", "VALDORO, SERAFINO & RIVALS", {0.86f, 0.16f, 0.36f}},
        {"VANS & TRANSIT", "TAXIS, VANS & BUSES", {0.84f, 0.64f, 0.08f}},
        {"EMERGENCY", "POLICE, FIRE & AMBULANCE", {0.11f, 0.32f, 0.78f}},
        {"HYPERCARS", "FALKE, LANCET, HALCYON, VARGR", {0.07f, 0.62f, 0.76f}},
        {"CITY CREW", "THE TRUCKS THAT RUN THE TOWN", {0.25f, 0.55f, 0.25f}},
        {"HEAVY WORK", "HAULERS, MIXERS & ARMOR", {0.42f, 0.42f, 0.45f}},
        {"ONE-OFFS", "ONLY ONE OF EACH", {0.72f, 0.55f, 0.20f}},
    };
    return list;
}

namespace {

constexpr int kBikes = 1000000;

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
    case VehicleClass::Work:
    case VehicleClass::Military:
    case VehicleClass::SemiTractor: return Heavy;
    case VehicleClass::Motorcycle:
    case VehicleClass::Quad: return Quads;
    case VehicleClass::Collection: return Collection;
    default: return -1; // trailers (nothing to drive), aircraft, the hidden time car
    }
}

const char* engineName(sandbox::EngineSound s)
{
    static const char* names[] = {"inline4", "v6", "v8", "flat6", "inline6", "electric", "diesel", "v10", "v12"};
    return names[int(s)];
}

std::shared_ptr<Mesh> up(const redline::MeshData& d)
{
    return d.empty() ? nullptr : std::shared_ptr<Mesh>(new Mesh(d));
}

// The same outline in one flat colour: a locked vehicle's black shape, a highlighted one's glow.
redline::MeshData flat(const redline::MeshData& from, const vec3& color, redline::Material material)
{
    redline::MeshData d = from;
    for (redline::Vertex& v : d.vertices) {
        v.color = color;
        v.material = float(material);
        v.uv = {0.0f, 0.0f};
        const float l = glm::length(v.normal);
        v.normal = l > 0.5f && l < 2.0f ? v.normal / l : vec3(0, 1, 0);
        v.layer = -1.0f;
    }
    return d;
}

} // namespace

Fleet::Fleet()
{
    const auto& list = sandbox::carCatalogue();
    std::set<std::string> seen;
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& d = list[i];
        const std::string slug = sandbox::carSlug(d);
        if (d.hidden || groupOf(d) < 0 || sandbox::trailerLivery(d.livery) || !seen.insert(slug).second)
            continue;
        if (redline::fileExists(redline::assetPath("vehicles/" + slug + "/" + slug + ".carpack")))
            m_wanted.push_back(int(i));
    }
    // Every motorbike with a pack. (No bicycles and no kick scooters: an engine or a battery drives these.)
    const auto& rides = sandbox::bikes::bikeCatalogue();
    for (size_t i = 0; i < rides.size(); ++i)
        if (sandbox::bikes::hasEngine(rides[i]) && sandbox::bikes::bikePackInfo(rides[i]) && seen.insert(rides[i].pack).second)
            m_wanted.push_back(kBikes + int(i));
    m_count = m_wanted.size();
    const unsigned n = std::clamp(std::thread::hardware_concurrency() / 2, 2u, 8u);
    for (unsigned i = 0; i < n; ++i)
        m_threads.emplace_back([this] { work(); });
}

Fleet::~Fleet()
{
    m_stop = true;
    m_room.notify_all();
    for (auto& t : m_threads)
        t.join();
}

void Fleet::work()
{
    for (size_t k; !m_stop && (k = m_next++) < m_wanted.size();) {
        auto m = std::make_unique<Model>();
        if (m_wanted[k] >= kBikes) {
            m->bike = m_wanted[k] - kBikes;
            readBike(*m);
        } else {
            m->catalogue = m_wanted[k];
            readCar(*m);
        }
        std::unique_lock<std::mutex> l(m_lock);
        m_room.wait(l, [&] { return m_stop || m_done.size() < 6; }); // (each is some 30 MB until it is on the card)
        m_done.push_back(std::move(m));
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

void Fleet::readBike(Model& m)
{
    const auto& d = sandbox::bikes::bikeCatalogue()[size_t(m.bike)];
    m.slug = d.pack;
    m.name = d.maker + " " + d.name;
    m.group = groupOfBike(d);
    m.electric = d.engine == sandbox::bikes::EngineLayout::Electric;
    m.paint = glm::vec4(glm::max(glm::pow(glm::max(d.frameColour, vec3(0.0f)), vec3(2.2f)), vec3(0.002f)), 0.0f);
    // Its farthest model in one piece (wheels put on their axles), for its size and its flat shapes.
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
    m.body = up(d.body);
    m.glass = up(d.glass);
    m.mid = up(d.bodyMid);
    m.far = up(d.bodyFar);
    m.wheel[0] = up(d.wheel);
    m.wheelFar[0] = up(d.wheelFar);
    m.wheel[1] = up(d.wheelRear);
    m.wheelFar[1] = up(d.wheelRearFar);
    m.shadow = up(flat(d.bodyFar, vec3(0.012f), redline::Material::Plain));
    m.glow = up(flat(d.bodyFar, vec3(0.10f, 0.95f, 0.35f), redline::Material::Emissive));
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
                m.pieces.push_back({p.level, up(p.mesh), turn[size_t(p.part)], shift[size_t(p.part)]});
    }
    for (redline::MeshData* x : {&d.body, &d.glass, &d.bodyMid, &d.bodyFar, &d.wheel, &d.wheelFar, &d.wheelRear, &d.wheelRearFar, &d.wheelRim,
                                 &d.wheelRimFar, &d.tyreFlat, &d.tyreFlatFar, &d.caliper, &d.caliperRear})
        *x = redline::MeshData{};
    d.lightPieces = {};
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
        m_loadingName = m->name;
        m_models.push_back(std::move(*m));
        ++m_taken;
    }
    if (m_taken < m_count || m_bikes.resident() < m_rides)
        return false;
    // The order the workers finished in is chance: back to the catalogue's.
    std::sort(m_models.begin(), m_models.end(), [](const Model& a, const Model& b) {
        return (a.bike >= 0 ? kBikes + a.bike : a.catalogue) < (b.bike >= 0 ? kBikes + b.bike : b.catalogue);
    });
    return true;
}

int Fleet::find(const std::string& slug) const
{
    for (size_t i = 0; i < m_models.size(); ++i)
        if (m_models[i].slug == slug)
            return int(i);
    return -1;
}

void Fleet::draw(std::vector<redline::MeshInstance>& out, const Model& m, const vec3& at, const glm::quat& turn, Look look, int lights,
                 const vec3& eye, const std::array<redline::physics::WheelState, 4>* wheels) const
{
    if (m.bike >= 0 && look == Look::Normal) {
        sandbox::bikes::BikePackPose stood;
        stood.standDown = true;
        return drawBike(out, m, at, turn, stood, lights, eye);
    }
    const auto& md = m.data;
    const float dist = std::max(0.0f, glm::length(at - eye) - std::max(0.0f, m.half.z - 2.5f));
    const glm::mat3 r = glm::mat3_cast(turn);
    const int level = dist < 14.0f ? 1 : dist < 70.0f && m.mid ? 2 : 3;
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
    if (look != Look::Normal) {
        add((look == Look::Shadow ? m.shadow : m.glow).get(), r, at, glm::vec4(0.0f));
        if (look == Look::Glow) // (the windows and trim keep the glow from hiding which car it is)
            add(level == 1 ? m.glass.get() : nullptr, r, at, {0, 0, 0, 32});
    } else {
        const glm::vec4 params(vec3(m.paint), m.paint.w + float(lights));
        const Mesh* body = (level == 1 && m.body ? m.body : level <= 2 && m.mid ? m.mid : m.far).get();
        if (auto* i = add(body, r, at, params); i && level == 1) {
            i->shadowMesh = (m.mid ? m.mid : m.far).get(); // (the modelled cabin is hidden in the shell)
            i->shadowMeshEverywhere = m.mid != nullptr;
        }
        if (level == 1)
            add(m.glass.get(), r, at, {0, 0, 0, 32});
        for (const auto& p : m.pieces)
            if (p.level == (body == m.body.get() ? 1 : body == m.mid.get() ? 2 : 3))
                add(p.mesh.get(), r * p.turn, at + r * p.shift, params);
    }
    if (dist > 220.0f || m.bike >= 0)
        return;
    const auto& ps = md.physics;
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
    m_bikes.draw(out, m.bike, at, turn, pose, glm::vec4(vec3(m.paint), float(lights)), glm::length(at - eye));
}

} // namespace bay
