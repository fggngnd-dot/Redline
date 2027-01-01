// The testing arena: reading the map, the vehicles on it, the hitches, the arms, the boost, the laps.
#include "Arena.h"

#include <redline/Log.h>
#include <redline/Profiler.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace bay {

using glm::quat;
using glm::vec2;
using glm::vec3;
using redline::Key;
using redline::Rgba;
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {
constexpr float kPi = 3.14159265f, kStep = 1.0f / 60.0f;
const Rgba kGood{0.36f, 0.93f, 0.45f, 1}, kBad{1.0f, 0.42f, 0.36f, 1}, kGold{1.0f, 0.82f, 0.30f, 1}, kPlain{1, 1, 1, 1};
quat turnOf(float yaw) { return glm::angleAxis(yaw, vec3(0, 1, 0)); }
quat turnOf(float yaw, float pitch, float roll) { return turnOf(yaw) * glm::angleAxis(-pitch, vec3(1, 0, 0)) * glm::angleAxis(roll, vec3(0, 0, 1)); }
float yawOf(const quat& q)
{
    const vec3 f = q * vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}

redline::physics::WheelSurface surfaceNamed(const std::string& s)
{
    if (s == "gravel") return {0.72f, 0.025f};
    if (s == "dirt") return {0.78f, 0.02f};
    if (s == "grass") return {0.62f, 0.03f};
    if (s == "mud") return {0.50f, 0.07f};
    if (s == "sand") return {0.55f, 0.07f};
    if (s == "wet") return {0.28f, 0.0f};
    if (s == "steel") return {0.95f, 0.0f};
    return {1.0f, 0.0f};
}

JPH::RefConst<JPH::Shape> solidMesh(const redline::MeshData& d)
{
    JPH::VertexList v;
    JPH::IndexedTriangleList t;
    for (const auto& x : d.vertices)
        v.push_back({x.position.x, x.position.y, x.position.z});
    for (size_t k = 0; k + 2 < d.indices.size(); k += 3)
        t.push_back(JPH::IndexedTriangle(d.indices[k], d.indices[k + 1], d.indices[k + 2], 0));
    auto r = JPH::MeshShapeSettings(std::move(v), std::move(t)).Create();
    return r.IsValid() ? r.Get() : nullptr;
}

JPH::RefConst<JPH::Shape> solidHull(const redline::MeshData& d)
{
    JPH::Array<JPH::Vec3> p;
    for (const auto& x : d.vertices)
        p.push_back(toJolt(x.position));
    auto r = JPH::ConvexHullShapeSettings(p, 0.02f).Create();
    return r.IsValid() ? r.Get() : nullptr;
}

// A body of any shape that goes where it is told and takes the rest with it.
JPH::BodyID carried(redline::physics::PhysicsWorld& w, const JPH::Shape* shape, const vec3& at, const quat& turn, float friction)
{
    JPH::BodyCreationSettings s(shape, toJolt(at), toJolt(turn), JPH::EMotionType::Kinematic, redline::physics::Layers::Moving);
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    s.mMassPropertiesOverride.mMass = 1000;
    s.mMassPropertiesOverride.mInertia = JPH::Mat44::sScale(1000.0f);
    s.mFriction = friction;
    s.mAllowSleeping = false;
    return w.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
}

void keepWhole(redline::physics::Vehicle& v)
{
    for (int i = 0; i < 4; ++i)
        if (v.tyre(i).condition != redline::physics::TyreCondition::Inflated)
            v.setTyreCondition(i, redline::physics::TyreCondition::Inflated);
    v.takeTyreEvents();
}

std::string clockOf(double s)
{
    char t[32];
    std::snprintf(t, sizeof t, "%d:%05.2f", int(s / 60), std::fmod(s, 60.0));
    return t;
}
} // namespace

std::vector<int> arenaTextures(redline::TextureLibrary& lib)
{
    std::vector<int> out;
    std::ifstream f(redline::assetPath("arena/arena.txt"));
    for (std::string line; std::getline(f, line);) {
        std::istringstream s(line);
        std::string w, name;
        float tile;
        if (!(s >> w >> name >> tile) || w != "texture")
            continue;
        redline::TextureLayerDesc d;
        const std::string at = "textures/" + name + "/" + name;
        d.name = "arena_" + name;
        d.albedo = redline::assetPath(at + "_diff.jpg");
        d.normal = redline::assetPath(at + "_nor_gl.jpg");
        d.arm = redline::assetPath(at + "_arm.jpg");
        d.tileMetres = tile;
        out.push_back(lib.add(d));
    }
    return out;
}

// --- The map -------------------------------------------------------------------

void Arena::read(const std::vector<int>& layers)
{
    std::ifstream f(redline::assetPath("arena/arena.pack"), std::ios::binary);
    char magic[8];
    uint32_t count = 0;
    if (!f.read(magic, 8) || std::memcmp(magic, "BAYPACK1", 8) != 0) {
        redline::log::error("bay: no arena (assets/arena/arena.pack)");
        return;
    }
    f.read(reinterpret_cast<char*>(&count), 4);
    std::map<std::string, redline::MeshData> models;
    for (uint32_t k = 0; k < count && f; ++k) {
        uint32_t n = 0, nv = 0, ni = 0;
        f.read(reinterpret_cast<char*>(&n), 4);
        std::string name(n, ' ');
        f.read(name.data(), n);
        f.read(reinterpret_cast<char*>(&nv), 4);
        f.read(reinterpret_cast<char*>(&ni), 4);
        redline::MeshData d;
        d.vertices.resize(nv);
        d.indices.resize(ni);
        f.read(reinterpret_cast<char*>(d.vertices.data()), std::streamsize(nv * sizeof(redline::Vertex)));
        f.read(reinterpret_cast<char*>(d.indices.data()), std::streamsize(ni * 4));
        vec3 lo(1e9f), hi(-1e9f);
        for (auto& v : d.vertices) {
            if (v.layer >= 0)
                v.layer = size_t(v.layer) < layers.size() ? float(layers[size_t(v.layer)]) : -1.0f;
            lo = glm::min(lo, v.position), hi = glm::max(hi, v.position);
        }
        d.bounds.min = lo, d.bounds.max = hi;
        if (name.rfind("p:", 0) == 0) {
            models[name.substr(2)] = std::move(d);
            continue;
        }
        m_static.push_back(std::shared_ptr<redline::Mesh>(new redline::Mesh(d)));
        if (name.rfind("s:", 0) == 0) {
            const size_t e = name.find(':', 2);
            if (auto shape = solidMesh(d))
                m_ground[m_world->addStatic(shape, vec3(0.0f)).GetIndexAndSequenceNumber()] = surfaceNamed(name.substr(2, e - 2));
        }
    }
    std::ifstream t(redline::assetPath("arena/arena.txt"));
    std::map<std::string, std::vector<std::pair<vec3, vec3>>> boxes;
    for (std::string line; std::getline(t, line);) {
        std::istringstream s(line);
        std::string w, name;
        s >> w;
        if (w == "shape") {
            vec3 a, b;
            s >> name >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z;
            boxes[name].push_back({a, b});
        } else if (w == "thing") {
            std::string kind;
            Thing x;
            s >> name >> kind >> x.mass >> x.friction;
            const auto& d = models[name];
            x.kind = kind == "prop" ? Thing::Prop : kind == "fixed" ? Thing::Fixed : kind == "mover" ? Thing::Mover : Thing::Look;
            x.mesh = std::shared_ptr<redline::Mesh>(new redline::Mesh(d));
            x.reach = glm::length(glm::max(glm::abs(d.bounds.min), glm::abs(d.bounds.max)));
            if (x.kind == Thing::Prop || x.kind == Thing::Mover)
                x.hull = solidHull(d);
            if (x.kind == Thing::Fixed || x.kind == Thing::Mover)
                x.shape = solidMesh(d);
            m_named[name] = int(m_things.size());
            m_things.push_back(std::move(x));
        } else if (w == "put") {
            vec3 at;
            float yaw, pitch, roll, scale;
            s >> name >> at.x >> at.y >> at.z >> yaw >> pitch >> roll >> scale;
            Thing& x = m_things[size_t(m_named[name])];
            if (const auto b = boxes.find(name); b != boxes.end()) { // its own boxes, not its outline
                JPH::StaticCompoundShapeSettings c;
                for (const auto& [m, h] : b->second)
                    c.AddShape(toJolt(m), JPH::Quat::sIdentity(), new JPH::BoxShape(toJolt(h), 0.005f));
                if (auto r = c.Create(); r.IsValid())
                    x.hull = r.Get();
                boxes.erase(b);
            }
            const quat q = turnOf(yaw, pitch, roll);
            if (x.kind == Thing::Prop && x.hull)
                m_props.push_back({m_named[name], m_world->addDynamic(x.hull, at, q, x.mass, x.friction, 0.15f), at, q, at, q});
            else {
                m_standing.push_back({m_named[name], at, q, scale});
                if (x.kind == Thing::Fixed && x.shape)
                    m_ground[m_world->addStatic(scale == 1 ? x.shape.GetPtr() : new JPH::ScaledShape(x.shape, JPH::Vec3::sReplicate(scale)), at, q).GetIndexAndSequenceNumber()] = surfaceNamed("dirt");
            }
        } else if (w == "spin" || w == "swing" || w == "slide" || w == "seesaw") {
            Mover m{};
            s >> name >> m.at.x >> m.at.y >> m.at.z;
            m.thing = m_named[name];
            m.kind = w == "spin" ? Mover::Spin : w == "swing" ? Mover::Swing : w == "slide" ? Mover::Slide : Mover::Seesaw;
            if (m.kind == Mover::Spin) s >> m.amount;
            if (m.kind == Mover::Swing) s >> m.yaw >> m.amount >> m.period >> m.phase;
            if (m.kind == Mover::Slide) s >> m.way.x >> m.way.y >> m.way.z >> m.period >> m.phase;
            if (m.kind == Mover::Seesaw) s >> m.yaw >> m.amount;
            const Thing& x = m_things[size_t(m.thing)];
            m.nowAt = m.at;
            m.now = turnOf(m.yaw);
            if (m.kind == Mover::Seesaw) {
                m.body = m_world->addDynamic(x.hull, m.at, m.now, x.mass, 0.9f);
                JPH::HingeConstraintSettings h;
                h.mPoint1 = h.mPoint2 = JPH::RVec3(toJolt(m.at));
                h.mHingeAxis1 = h.mHingeAxis2 = toJolt(m.now * vec3(1, 0, 0));
                h.mNormalAxis1 = h.mNormalAxis2 = JPH::Vec3(0, 1, 0);
                h.mLimitsMin = -m.amount, h.mLimitsMax = m.amount;
                h.mMaxFrictionTorque = 900;
                JPH::BodyInterface& bi = m_world->bodies();
                m_hinges[0] = bi.CreateConstraint(&h, JPH::BodyID(), m.body);
                m_world->system().AddConstraint(m_hinges[0]);
            } else if (x.shape)
                m.body = carried(*m_world, x.shape, m.at, m.now, 0.5f);
            m_movers.push_back(m);
        } else if (w == "place") {
            Place p;
            s >> p.at.x >> p.at.y >> p.at.z >> p.yaw;
            std::getline(s >> std::ws, p.name);
            m_places.push_back(p);
        } else if (w == "trailer") {
            vec3 a; // (x, z, which way)
            s >> name >> a.x >> a.y >> a.z;
            m_trailerSpots.push_back({name, a});
        } else if (w == "light" || w == "course") {
            vec3 a;
            s >> a.x >> a.y >> a.z;
            (w == "light" ? m_lamps : m_course).push_back(a);
        } else if (w == "length")
            s >> m_courseLength;
    }
}

Arena::Arena(redline::Window& window, redline::Renderer& renderer, const std::vector<int>& layers, Fleet& fleet, const Options& options)
    : m_window(window), m_renderer(renderer), m_fleet(fleet), m_options(options)
{
    m_savePath = options.savePath.empty() ? "" : (std::filesystem::path(options.savePath).parent_path() / (options.script ? "arena-test.txt" : "arena.txt")).string();
    m_world = std::make_unique<redline::physics::PhysicsWorld>();
    m_bikes = std::make_unique<sandbox::bikes::BikeSystem>(*m_world);
    read(layers);
    m_world->allowContact = [this](const JPH::Body& a, const JPH::Body& b, const vec3&) {
        // A machine never pushes itself with its own arm, nor what it is pulling.
        const auto x = m_owner.find(a.GetID().GetIndexAndSequenceNumber()), y = m_owner.find(b.GetID().GetIndexAndSequenceNumber());
        const auto i = m_holds.find(a.GetID().GetIndexAndSequenceNumber()), j = m_holds.find(b.GetID().GetIndexAndSequenceNumber());
        if ((i != m_holds.end() && y != m_owner.end() && i->second == y->second) || (j != m_holds.end() && x != m_owner.end() && j->second == x->second))
            return false; // (nor what it is holding)
        if (x == m_owner.end() || y == m_owner.end() || a.IsDynamic() == b.IsDynamic())
            return true;
        return x->second != y->second && x->second->pulls != y->second && y->second->pulls != x->second;
    };
    // Let the heaps of stone fall together; where things come to rest is where "tidy up" puts them back.
    m_world->optimizeBroadPhase();
    for (int k = 0; k < 240; ++k)
        m_world->step(kStep);
    m_world->takeImpacts();
    for (Prop& p : m_props) {
        JPH::RVec3 at;
        JPH::Quat q;
        m_world->bodies().GetPositionAndRotation(p.body, at, q);
        p.home = p.at = toGlm(JPH::Vec3(at));
        p.homeTurn = p.turn = toGlm(q);
    }
    for (const auto& [slug, a] : m_trailerSpots)
        if (const int i = fleet.find(slug); i >= 0)
            spawn(i, {a.x, 0.1f, a.y}, a.z);
        else
            redline::log::error("bay: no trailer called " + slug);

    std::ifstream f(m_savePath);
    for (std::string w, slug; f >> w;)
        if (double t; w == "best" && f >> slug >> t)
            m_best[slug] = t;
        else if (w == "last" && f >> slug)
            m_group = fleet.find(slug) >= 0 ? fleet.models()[size_t(fleet.find(slug))].group : 0;

    m_hud.loadFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    m_bold = std::max(0, m_hud.addFont(redline::assetPath("fonts/archivoblack/ArchivoBlack-Regular.ttf"), {22, 40, 72}));
    renderer.setOverlayImage(m_hud.imageWidth(), m_hud.imageHeight(), m_hud.image());

    m_audio = std::make_unique<redline::audio::AudioDevice>(!options.mute);
    m_bikeSound = std::make_unique<sandbox::bikes::BikeAudio>(*m_audio);
    auto loop = [&](const char* name) {
        auto v = std::make_shared<redline::audio::LoopVoice>(redline::audio::SoundBank::shared().get(name));
        m_audio->add(v);
        return v;
    };
    m_road = loop("cars/road");
    m_squeal = loop("cars/tyre_squeal");
    m_horn = loop("cars/horn_hold");
    m_wind = loop("amb/park");
    m_jet = loop("aircraft/jet_roar");
    m_oil = loop("city/hydraulic");
    m_beeper = loop("city/beeper");
    for (auto& v : {m_road, m_squeal, m_horn, m_jet, m_oil, m_beeper})
        v->gain = 0;
    m_wind->gain = 0.15f;
    int first = fleet.find("toyoyo-supreme");
    for (size_t i = 0; i < fleet.models().size() && first < 0; ++i)
        if (!fleet.models()[i].trailer && fleet.models()[i].bike < 0)
            first = int(i);
    if (!m_places.empty()) {
        m_me = spawn(first, m_places[0].at + vec3(0, 0.05f, 0), m_places[0].yaw);
        m_yaw = m_places[0].yaw;
        m_freeAt = m_places[0].at + vec3(0, 6, -12);
    }
    setPanel(options.script ? Panel::None : Panel::Pick);
    char line[200];
    std::snprintf(line, sizeof line, "bay: arena: %zu still meshes, %zu kinds of thing, %zu standing, %zu loose, %zu moving, %zu places, course %.0f m", m_static.size(), m_things.size(), m_standing.size(), m_props.size(), m_movers.size(), m_places.size(), double(m_courseLength));
    redline::log::info(line);
}

Arena::~Arena()
{
    m_engine.reset();
    m_bikeSound.reset();
    m_me = nullptr;
    while (!m_units.empty())
        remove(m_units.back().get());
    for (auto& h : m_hinges)
        if (h)
            m_world->system().RemoveConstraint(h);
    m_bikes.reset();
}

void Arena::save()
{
    if (m_savePath.empty())
        return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(m_savePath).parent_path(), ec);
    std::ofstream f(m_savePath);
    for (const auto& [slug, t] : m_best)
        f << "best " << slug << ' ' << t << '\n';
    if (m_me)
        f << "last " << model(*m_me).slug << '\n';
}

void Arena::tidyUp()
{
    for (auto& u : m_units)
        if (u->grip)
            grabKey(*u);
    for (Prop& p : m_props) {
        m_world->bodies().SetPositionAndRotation(p.body, toJolt(p.home), toJolt(p.homeTurn), JPH::EActivation::Activate);
        m_world->bodies().SetLinearAndAngularVelocity(p.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    }
    note("Everything is back where it was", kGood);
}

// --- Vehicles --------------------------------------------------------------------

Arena::Motion Arena::motion(const Unit& u) const
{
    Motion r;
    if (u.vehicle) {
        const auto& s = u.vehicle->state();
        r = {s.position, s.velocity, s.rotation, s.forwardSpeed};
    } else if (u.bike)
        r = {u.bike->current.position, u.bike->velocity, u.bike->current.rotation, m_bikes->speed(*u.bike)};
    return r;
}

Arena::Unit* Arena::spawn(int which, const vec3& at, float yaw)
{
    auto u = std::make_unique<Unit>();
    u->model = which;
    const Model& m = model(*u);
    if (m.bike >= 0) {
        u->bike = m_bikes->spawn(m.bike, at, yaw);
        m_units.push_back(std::move(u));
        return m_units.back().get();
    }
    auto s = m.trailer ? m.towed : m.data.physics;
    if (!m.frame.empty()) { // a working machine: room under its arm, and its arm solid by itself
        const float x = m.half.x * 0.5f, a = s.axleCenter - s.wheelbase * 0.5f, b = s.axleCenter + s.wheelbase * 0.5f;
        s.hullPoints.clear();
        // (One that straddles its load has nothing down there, between its legs: that box goes up under its roof.)
        bool open = true;
        for (const auto& [mid, h] : m.frame)
            open &= std::abs(mid.x) - h.x > 0.4f || mid.y - h.y > 2.2f;
        const float low = open ? m.half.y - 1.5f : 0.45f;
        for (int k = 0; k < 8; ++k)
            s.hullPoints.push_back({k & 1 ? x : -x, k & 2 ? low + 0.35f : low, k & 4 ? a : b});
        s.extraBoxes = m.frame;
    }
    u->vehicle = std::make_unique<redline::physics::Vehicle>(*m_world, s, at, turnOf(yaw));
    u->vehicle->setBulletproofTyres(true);
    u->vehicle->afterPhysics();
    if (m.trailer)
        u->vehicle->lowerLandingGear(true);
    m_units.push_back(std::move(u));
    Unit* p = m_units.back().get();
    m_owner[p->vehicle->body().GetIndexAndSequenceNumber()] = p;
    for (size_t k = 0; k < m.data.workNames.size() && k < 8; ++k)
        if (m.data.workNames[k] == "landing")
            p->pose.work[k] = p->wanted[k] = 1;
    for (const auto& t : m.tools) {
        p->tools.push_back(carried(*m_world, t.shape, at, turnOf(yaw), 1.0f));
        m_owner[p->tools.back().GetIndexAndSequenceNumber()] = p;
    }
    p->vehicle->ignoreForWheels(p->tools);
    stepWork(*p, kStep, true);
    return p;
}

void Arena::remove(Unit* u)
{
    m_shows.clear(); // (a demonstration ends with a change of vehicles)
    if (u->pulls)
        uncouple(*u);
    if (u->pulledBy)
        uncouple(*u->pulledBy);
    if (m_passing && (m_passing == u || u == m_me)) {
        if (m_me && m_me->vehicle && m_passing->vehicle)
            redline::physics::letPassUnder(*m_world, *m_me->vehicle, *m_passing->vehicle, false);
        m_passing = nullptr;
    }
    if (u->grip)
        grabKey(*u);
    for (const auto& t : u->tools) {
        m_owner.erase(t.GetIndexAndSequenceNumber());
        m_world->removeAndDestroy(t);
    }
    if (u->vehicle)
        m_owner.erase(u->vehicle->body().GetIndexAndSequenceNumber());
    if (u->bike)
        m_bikes->remove(u->bike);
    if (u == m_me)
        m_me = nullptr;
    std::erase_if(m_units, [&](const auto& x) { return x.get() == u; });
}

void Arena::putAlone(Unit& u, const vec3& at, const quat& turn)
{
    if (u.vehicle) {
        u.vehicle->teleport(at, turn);
        u.vehicle->afterPhysics();
        stepWork(u, kStep, true);
    } else if (u.bike) {
        const int kind = u.bike->model;
        const bool mine = &u == m_me;
        m_bikes->remove(u.bike);
        u.bike = m_bikes->spawn(kind, at, yawOf(turn));
        if (mine)
            m_bikes->take(*u.bike), m_bikes->takeEvents();
        m_bars = 0;
    }
}

void Arena::put(Unit& u, const vec3& at, float yaw)
{
    std::vector<Unit*> train;
    for (Unit* t = &u; t; t = t->pulls)
        train.push_back(t);
    for (Unit* t : train)
        if (t->pulls)
            t->pulls->joint.reset(), t->pulls->pulledBy = nullptr, t->pulls = nullptr;
    putAlone(u, at, turnOf(yaw));
    for (size_t k = 1; k < train.size(); ++k)
        couple(*train[k - 1], *train[k], true);
    m_airTime = 0;
}

// Another vehicle where this one is. `beside`: this one stays here (a truck to load, with a loader to load it).
void Arena::choose(int which, bool beside)
{
    m_shows.clear(); // (a demonstration ends with a change of vehicles)
    const Model& m = m_fleet.models()[size_t(which)];
    vec3 at = m_places.empty() ? vec3(0, 0.1f, 0) : m_places[0].at;
    float yaw = m_places.empty() ? 0 : m_places[0].yaw, long0 = 0, wide0 = 0;
    if (m_me) {
        const Motion s = motion(*m_me);
        at = s.at, yaw = yawOf(s.turn), long0 = model(*m_me).half.z, wide0 = model(*m_me).half.x;
    }
    const vec3 f = turnOf(yaw) * vec3(0, 0, 1), left = turnOf(yaw) * vec3(1, 0, 0);
    auto ground = [&](vec3 p, float clear) {
        const auto hit = m_world->castRay(p + vec3(0, 5, 0), p - vec3(0, 30, 0));
        p.y = (hit.hit ? hit.point.y : p.y) + clear;
        return p;
    };
    if (m.trailer) { // behind you, and on your hitch if it goes there
        vec3 hitch;
        const bool fits = m_me && Fleet::towPoint(model(*m_me), m, hitch);
        if (fits && m_me->pulls)
            remove(m_me->pulls);
        Unit* t = spawn(which, ground(fits || !m_me ? at - f * (long0 + m.half.z + 2) : at + left * (wide0 + m.half.x + 2.0f), 0.1f), yaw);
        if (fits && couple(*m_me, *t, true))
            note(m.name + " is hitched up.  X lets it go", kGood);
        else
            note(m.name + (m.takes == Hitch::None ? " has no hitch: push it" : std::string(" needs ") + hitchName(m.takes) + ": pick something that has one, back up to it, press X"), kPlain);
    } else {
        if (m_me && m_me->bike && !m_me->pulls)
            beside = false;
        Unit* load = nullptr;
        if (m_me && !beside) {
            load = m_me->pulls;
            remove(m_me);
            at += f * (m.half.z - long0);
        } else if (m_me) {
            if (m_me->vehicle)
                m_me->vehicle->park();
            at -= left * (wide0 + m.half.x + 1.6f);
        }
        m_me = nullptr;
        m_engine.reset();
        Unit* u = spawn(which, ground(at, m.bike >= 0 ? 0.01f : 0.06f), yaw);
        m_me = u;
        if (u->bike)
            m_bikes->take(*u->bike);
        else
            m_engine = std::make_unique<sandbox::EnginePlayer>(*m_audio, m.engine, m.electric, m.data.physics.redlineRpm, uint32_t(which));
        if (vec3 p; load && Fleet::towPoint(m, model(*load), p))
            couple(*u, *load, true);
        play("vehicle/fob_chirp_1", 0.4f);
        m_bars = 0;
        m_lap = -1;
        m_hints = 14;
        m_group = m.group;
    }
    // (What was left about: the ten newest stay, and the map's own trailers.)
    for (size_t k = m_trailerSpots.size(), spare = m_units.size() > m_trailerSpots.size() + 10 ? 1 : 0; spare && k < m_units.size(); ++k)
        if (Unit* u = m_units[k].get(); u != m_me && !u->pulledBy && !u->pulls) {
            remove(u);
            break;
        }
}

// --- Hitches -----------------------------------------------------------------------

bool Arena::couple(Unit& by, Unit& t, bool bring)
{
    vec3 p;
    if (!by.vehicle || !t.vehicle || by.pulls || t.pulledBy || &by == &t || !Fleet::towPoint(model(by), model(t), p))
        return false;
    const Motion s = motion(by);
    const vec3 plate = s.at + s.turn * p;
    if (m_passing == &t && m_me) {
        redline::physics::letPassUnder(*m_world, *m_me->vehicle, *t.vehicle, false);
        m_passing = nullptr;
    }
    if (bring) // (its coupler to the hitch, the way it already points if that is near enough)
        putAlone(t, plate - s.turn * model(t).takesAt, s.turn);
    const bool ball = model(t).takes == Hitch::Ball || model(t).takes == Hitch::Pin;
    t.vehicle->lowerLandingGear(false);
    t.joint = std::make_unique<redline::physics::FifthWheel>(*m_world, *by.vehicle, *t.vehicle, plate, ball ? 25.0f : 15.0f, ball ? 20.0f : 4.0f);
    by.pulls = &t;
    t.pulledBy = &by;
    return true;
}

void Arena::uncouple(Unit& by)
{
    Unit* t = by.pulls;
    if (!t)
        return;
    t->joint.reset();
    t->pulledBy = nullptr;
    by.pulls = nullptr;
    t->vehicle->lowerLandingGear(true);
    if (&by == m_me) { // they still overlap: let each other through until we have driven clear
        m_passing = t;
        m_letGo = true;
        redline::physics::letPassUnder(*m_world, *by.vehicle, *t->vehicle, true);
    }
}

Arena::Unit* Arena::nearestTrailer(float within, bool fits) const
{
    Unit* best = nullptr;
    const Motion s = motion(*m_me);
    for (const auto& u : m_units) {
        const Model& m = model(*u);
        vec3 p = vec3(0, 0.5f, -model(*m_me).half.z);
        if (!m.trailer || u->pulledBy || u.get() == m_me || (Fleet::towPoint(model(*m_me), m, p) != fits))
            continue;
        const Motion r = motion(*u);
        if (const float d = glm::distance(r.at + r.turn * m.takesAt, s.at + s.turn * p); d < within)
            within = d, best = u.get();
    }
    return best;
}

void Arena::hitchKey()
{
    if (!m_me || !m_me->vehicle)
        return note("Two wheels pull nothing", kPlain);
    // (The last one in the train lets go first.)
    Unit* last = m_me;
    while (last->pulls && last->pulls->pulls)
        last = last->pulls;
    if (last->pulls) {
        uncouple(*last);
        play("bikes/kickstand", 0.7f);
        return note("Let go", kPlain);
    }
    if (Unit* t = nearestTrailer(5.0f, true)) {
        m_letGo = false;
        if (couple(*m_me, *t, true)) {
            play("vehicle/lock", 0.9f, 0.7f);
            return note(model(*t).name + " is on.  X lets it go", kGood);
        }
    }
    if (Unit* t = nearestTrailer(8.0f, false))
        return note(model(*t).name + " needs " + hitchName(model(*t).takes), kBad);
    note("Back up to a trailer first, or pick one with Tab", kPlain);
}

// Backing onto one by hand: the two pass through each other near the hitch, and it locks when it is over it.
void Arena::stepHitch()
{
    if (!m_me || !m_me->vehicle || (m_me->pulls && !m_passing))
        return;
    Unit* t = m_passing ? m_passing : nearestTrailer(4.5f, true);
    if (!t)
        return;
    vec3 p;
    if (!Fleet::towPoint(model(*m_me), model(*t), p))
        return;
    const Motion s = motion(*m_me), r = motion(*t);
    const vec3 q = glm::inverse(r.turn) * (s.at + s.turn * p - r.at) - model(*t).takesAt;
    const float straight = glm::dot(s.turn * vec3(0, 0, 1), r.turn * vec3(0, 0, 1)), nose = std::max(0.0f, model(*t).half.z - model(*t).takesAt.z);
    const bool close = std::abs(q.x) < 0.9f && q.z > -0.8f && q.z < 3.0f + nose + p.z + model(*m_me).half.z && straight > 0.85f && std::abs(q.y) < 0.5f;
    if (!close) {
        if (m_passing)
            redline::physics::letPassUnder(*m_world, *m_me->vehicle, *t->vehicle, false);
        m_passing = nullptr;
        m_letGo = false;
        return;
    }
    if (!m_passing) {
        m_passing = t;
        redline::physics::letPassUnder(*m_world, *m_me->vehicle, *t->vehicle, true);
    }
    if (!m_letGo && !m_me->pulls && std::abs(q.z) < 0.12f && std::abs(q.x) < 0.3f && glm::length(s.velocity) < 2.5f && couple(*m_me, *t, false)) {
        play("vehicle/lock", 0.9f, 0.7f);
        note("Hitched: " + model(*t).name + ".  X lets it go", kGood);
    }
}

// --- Working gear --------------------------------------------------------------------

void Arena::stepWork(Unit& u, float dt, bool snap)
{
    const Model& m = model(u);
    const auto& md = m.data;
    if (!u.vehicle)
        return;
    static const char* const names[6] = {"arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2"};
    const bool mine = &u == m_me;
    const auto& vs = u.vehicle->state();
    const float turned = glm::degrees(vs.forwardSpeed / std::max(md.physics.wheelRadius, 0.2f)) * dt;
    u.pose.engineTurn = std::fmod(u.pose.engineTurn + vs.rpm * 6.0f * 1.2f * dt, 360.0f);
    u.pose.driveTurn = std::fmod(u.pose.driveTurn + turned * md.physics.finalDrive + 360.0f, 360.0f);
    const auto before = u.pose.work;
    for (size_t k = 0; k < md.workNames.size() && k < 8; ++k) {
        const std::string& n = md.workNames[k];
        float& w = u.pose.work[k];
        int lever = -1;
        for (int i = 0; i < 6; ++i)
            if (n == names[i])
                lever = i;
        if (lever >= 0) {
            const float pull = mine && !snap ? m_ask.levers[size_t(lever)] : 0.0f;
            const bool wraps = lever == 1 && md.swingWraps;
            if (std::abs(pull) > 0.05f)
                m_working = true;
            w += pull * (wraps ? 1.0f / 3.0f : 0.4f) * dt;
            w = wraps ? w - 2.0f * std::floor((w + 1.0f) * 0.5f) : std::clamp(w, md.leverLow[size_t(lever)], md.leverHigh[size_t(lever)]);
            continue;
        }
        float to = u.atWork ? 1.0f : 0.0f, rate = 1.0f / 3.0f;
        if (n == "hoist")
            rate = 1.0f / 8.0f;
        else if (n == "landing")
            to = u.pulledBy ? 0.0f : 1.0f, rate = 0.4f;
        else if (n == "drum" || n.rfind("spin_", 0) == 0) {
            w += (u.atWork ? 0.5f : 0.0f) * dt;
            w -= std::floor(w);
            continue;
        } else if (n == "fifth") {
            to = 0;
            if (u.pulls) {
                const vec3 f = glm::inverse(vs.rotation) * motion(*u.pulls).turn * vec3(0, 0, 1);
                to = std::clamp(glm::degrees(std::atan2(f.y, f.z)) / 9.0f, -1.0f, 1.0f);
            }
            rate = 4;
        } else if (n == "fill" || n == "tarp" || n == "lift")
            to = n == "lift" ? 1.0f : 0.0f; // (it is empty, until you load it)
        if (mine && n != "landing" && n != "fifth" && std::abs(to - w) > 0.01f)
            m_working = true;
        w = snap ? to : w + std::clamp(to - w, -rate * dt, rate * dt);
    }
    if (m.tools.empty())
        return;
    if (mine && !snap && u.pose.work != before) { // an arm coming down on something stops there: it doesn't press it into the ground
        const auto after = u.pose.work;
        const float now = pressing(u);
        if (now > 0.03f) {
            u.pose.work = before;
            if (now > pressing(u) + 0.0005f || (u.held >= 0 && m_ask.levers[0] < 0))
                m_working = false;
            else
                u.pose.work = after;
        }
    }
    std::vector<glm::mat3> turn;
    std::vector<vec3> shift;
    sandbox::posePieces(md, u.pose, turn, shift);
    for (size_t k = 0; k < m.tools.size(); ++k) {
        const size_t p = size_t(m.tools[k].part);
        const vec3 at = vs.position + vs.velocity * (snap ? 0.0f : dt) + vs.rotation * shift[p];
        const quat q = glm::normalize(vs.rotation * glm::quat_cast(turn[p]));
        if (snap)
            m_world->bodies().SetPositionAndRotation(u.tools[k], toJolt(at), toJolt(q), JPH::EActivation::Activate);
        else
            m_world->moveKinematic(u.tools[k], at, q, dt);
    }
}

// How deep its arm, as it is posed, pushes down into something loose (m).
float Arena::pressing(const Unit& u) const
{
    struct Loose : JPH::BodyFilter {
        const Arena& a;
        explicit Loose(const Arena& x) : a(x) {}
        bool ShouldCollide(const JPH::BodyID& id) const override
        {
            return !a.m_owner.count(id.GetIndexAndSequenceNumber()) && !a.m_holds.count(id.GetIndexAndSequenceNumber());
        }
        bool ShouldCollideLocked(const JPH::Body& b) const override { return b.IsDynamic(); }
    } loose(*this);
    struct Deepest : JPH::CollideShapeCollector {
        float depth = 0;
        void AddHit(const JPH::CollideShapeResult& r) override
        {
            if (r.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero()).GetY() < -0.7f)
                depth = std::max(depth, r.mPenetrationDepth);
        }
    } deepest;
    const Model& m = model(u);
    const auto& s = u.vehicle->state();
    std::vector<glm::mat3> turn;
    std::vector<vec3> shift;
    sandbox::posePieces(m.data, u.pose, turn, shift);
    for (const auto& t : m.tools) {
        const vec3 at = s.position + s.rotation * shift[size_t(t.part)];
        const quat q = glm::normalize(s.rotation * glm::quat_cast(turn[size_t(t.part)]));
        m_world->system().GetNarrowPhaseQuery().CollideShape(t.shape, JPH::Vec3::sReplicate(1), JPH::RMat44::sRotationTranslation(toJolt(q), toJolt(at)).PreTranslated(t.shape->GetCenterOfMass()), {}, JPH::RVec3::sZero(), deepest, {},
                                                             JPH::SpecifiedObjectLayerFilter(redline::physics::Layers::Moving), loose);
    }
    if (u.held >= 0) { // (nor what it holds)
        const Prop& h = m_props[size_t(u.held)];
        const auto& bi = m_world->bodies();
        struct Others : JPH::BodyFilter {
            const Arena& a;
            const Unit& u;
            JPH::BodyID held;
            Others(const Arena& x, const Unit& y, JPH::BodyID z) : a(x), u(y), held(z) {}
            bool ShouldCollide(const JPH::BodyID& id) const override
            {
                const auto o = a.m_owner.find(id.GetIndexAndSequenceNumber());
                return id != held && (o == a.m_owner.end() || o->second != &u);
            }
        } others(*this, u, h.body);
        m_world->system().GetNarrowPhaseQuery().CollideShape(bi.GetShape(h.body), JPH::Vec3::sReplicate(1), bi.GetCenterOfMassTransform(h.body), {}, JPH::RVec3::sZero(), deepest, {}, {}, others);
    }
    return deepest.depth;
}

// Takes hold of the nearest loose thing at the end of the arm, or lets it go.
void Arena::grabKey(Unit& u)
{
    if (u.grip) {
        m_world->system().RemoveConstraint(u.grip);
        u.grip = nullptr;
        m_holds.erase(m_props[size_t(u.held)].body.GetIndexAndSequenceNumber());
        if (u.held >= 0)
            m_world->bodies().ActivateBody(m_props[size_t(u.held)].body);
        u.held = -1;
        play("bikes/kickstand", 0.6f);
        return;
    }
    const Model& m = model(u);
    if (m.tools.empty())
        return note("Nothing on this one to pick things up with", kPlain);
    std::vector<glm::mat3> turn;
    std::vector<vec3> shift;
    sandbox::posePieces(m.data, u.pose, turn, shift);
    const Motion s = motion(u);
    float best = 1e9f;
    size_t tool = 0;
    int which = -1;
    vec3 from;
    // Only what the levers lift counts, when there is such a part: not a leg or a bumper that happens to be nearer.
    // And a part that only rides up before one that turns as it does (a pulley).
    std::vector<float> lifts(m.tools.size(), 0.0f), spins(m.tools.size(), 0.0f);
    for (size_t w = 0; w < m.data.workNames.size() && w < 8; ++w)
        if (m.data.workNames[w].rfind("arm_", 0) == 0)
            for (size_t k = 0; k < m.tools.size(); ++k) {
                float y[2];
                glm::mat3 way[2];
                for (int e = 0; e < 2; ++e) {
                    sandbox::OneOffPose q = u.pose;
                    q.work[w] = e ? 1.0f : m.data.workNames[w] == "arm_lift" ? m.data.leverLow[0] : 0.0f;
                    std::vector<glm::mat3> t2;
                    std::vector<vec3> s2;
                    sandbox::posePieces(m.data, q, t2, s2);
                    way[e] = t2[size_t(m.tools[k].part)];
                    y[e] = (t2[size_t(m.tools[k].part)] * m.tools[k].middle + s2[size_t(m.tools[k].part)]).y;
                }
                lifts[k] = std::max(lifts[k], std::abs(y[1] - y[0]));
                if (m.data.workNames[w] == "arm_lift")
                    spins[k] = glm::distance(way[0][0], way[1][0]) + glm::distance(way[0][1], way[1][1]) + glm::distance(way[0][2], way[1][2]);
            }
    const float most = *std::max_element(lifts.begin(), lifts.end());
    for (size_t k = 0; k < m.tools.size(); ++k) {
        if (most > 1.0f && lifts[k] < most * 0.5f)
            continue;
        const size_t p = size_t(m.tools[k].part);
        std::vector<vec3> tips{m.tools[k].middle};
        for (const auto& [part, at] : m.data.toolTips)
            if (part == m.tools[k].part)
                tips.push_back(at);
        for (const vec3& tip : tips) {
            const vec3 at = s.at + s.turn * (turn[p] * tip + shift[p]);
            for (size_t i = 0; i < m_props.size(); ++i) {
                const auto box = m_world->bodies().GetTransformedShape(m_props[i].body).GetWorldSpaceBounds();
                const vec3 near = glm::clamp(at, toGlm(box.mMin), toGlm(box.mMax));
                if (const float d = glm::distance(near, at), cost = d + spins[k]; d < 2.2f && cost < best)
                    best = cost, which = int(i), tool = k, from = at;
            }
        }
    }
    if (which < 0)
        return note("Nothing within reach of the arm", kPlain);
    JPH::FixedConstraintSettings f;
    f.mAutoDetectPoint = true;
    u.grip = m_world->bodies().CreateConstraint(&f, u.tools[tool], m_props[size_t(which)].body);
    m_world->system().AddConstraint(u.grip);
    m_world->bodies().ActivateBody(m_props[size_t(which)].body);
    u.held = which;
    m_holds[m_props[size_t(which)].body.GetIndexAndSequenceNumber()] = &u;
    play("vehicle/lock", 0.8f, 0.8f);
    note("Got it.  B lets go", kGood);
}

// --- The demonstration -----------------------------------------------------------------

Show* Arena::showing(const Unit& u) const
{
    return !m_shows.empty() && m_shows.front().first == &u ? m_shows.front().second.get() : nullptr;
}

void Arena::showKey()
{
    if (!m_me)
        return;
    if (!m_shows.empty()) {
        m_shows.erase(m_shows.begin() + 1, m_shows.end());
        m_shows.front().second->stop();
        return;
    }
    for (Unit* u = m_me; u; u = u->pulls)
        m_shows.push_back({u, std::make_unique<Show>(model(*u), u->pose.work, u->pulls || u->pulledBy)});
    note(m_free ? "Showing everything it can do.  Enter stops it" : "Showing everything it can do.  C for the free camera, Enter stops it", kPlain);
}

void Arena::stepShow(float dt)
{
    if (m_shows.empty())
        return;
    bool mine = m_me == m_shows.front().first;
    for (Unit* u = m_me; u && !mine; u = u->pulls)
        mine = u == m_shows.front().first;
    for (const auto& [u, s] : m_shows) // (gone, or something else now)
        mine &= std::any_of(m_units.begin(), m_units.end(), [&, p = u](const auto& x) { return x.get() == p; });
    if (!mine) {
        m_shows.clear();
        return;
    }
    Show& s = *m_shows.front().second;
    // It stands still for it.
    m_ask.ahead = 0;
    m_ask.boost = false;
    m_ask.handbrake = true;
    m_ask.side = -s.steer();
    m_ask.levers = {};
    if (s.ready() && std::abs(motion(*m_me).ahead) < 0.6f)
        s.step(dt);
    if (s.over()) {
        const bool all = s.time() >= s.length();
        m_shows.erase(m_shows.begin());
        if (m_shows.empty() && all)
            note("That is everything it can do", kGood);
    }
}

void Arena::stepMovers(float dt)
{
    for (Mover& m : m_movers) {
        if (m.kind == Mover::Seesaw) {
            JPH::RVec3 at;
            JPH::Quat q;
            m_world->bodies().GetPositionAndRotation(m.body, at, q);
            m.nowAt = toGlm(JPH::Vec3(at)), m.now = toGlm(q);
            continue;
        }
        const float t = float(std::fmod(m_time, 3600.0));
        if (m.kind == Mover::Spin)
            m.now = turnOf(std::fmod(m.amount * t, 2 * kPi));
        else if (m.kind == Mover::Swing)
            m.now = turnOf(m.yaw) * glm::angleAxis(m.amount * std::sin(2 * kPi * t / m.period + m.phase), vec3(1, 0, 0));
        else
            m.nowAt = m.at + m.way * std::sin(2 * kPi * t / m.period + m.phase);
        m_world->moveKinematic(m.body, m.nowAt, m.now, dt);
    }
}

// --- Driving ---------------------------------------------------------------------------

void Arena::surfaces(Unit& u)
{
    const vec3 up = u.vehicle->state().rotation * vec3(0, 1, 0);
    m_surfaceRoll = 0;
    for (int i = 0; i < 4; ++i) {
        const auto& w = u.vehicle->wheels()[size_t(i)];
        if (!w.onGround)
            continue;
        const auto hit = m_world->castRay(w.contactPoint + up * 0.3f, w.contactPoint - up * 0.25f);
        const auto g = hit.hit ? m_ground.find(hit.body.GetIndexAndSequenceNumber()) : m_ground.end();
        const auto s = g == m_ground.end() ? redline::physics::WheelSurface{} : g->second;
        m_surfaceRoll = std::max(m_surfaceRoll, s.rolling);
        u.vehicle->setWheelSurface(i, s);
    }
}

void Arena::drive(Unit& u)
{
    const Ask& c = m_ask;
    const Model& m = model(u);
    const Motion s = motion(u);
    auto& bi = m_world->bodies();
    const JPH::BodyID body = u.vehicle ? u.vehicle->body() : u.bike->body;
    float weight = u.vehicle ? u.vehicle->settings().mass : m_bikes->design(*u.bike).mass + m_bikes->design(*u.bike).riderMass;
    for (const Unit* t = u.pulls; t; t = t->pulls)
        weight += t->vehicle->settings().mass;
    bool grounded = true;
    if (u.vehicle) {
        redline::physics::DriverInput in;
        in.steer = c.side;
        in.handbrake = c.handbrake;
        in.throttle = std::max(0.0f, c.ahead);
        in.brake = std::max(0.0f, -c.ahead);
        if (std::abs(c.ahead) < 0.02f && std::abs(s.ahead) < 0.7f && !c.boost)
            in.handbrake = true;
        u.vehicle->drive(in, kStep);
        grounded = u.vehicle->state().wheelsOnGround > 0;
    } else {
        auto& b = u.bike->controls;
        const auto& d = m_bikes->design(*u.bike);
        const float v = s.ahead, most = std::atan(d.wheelbase * 9.81f * std::tan(0.72f) / std::max(v * v, 0.1f)) / (d.maxSteerDegrees * kPi / 180);
        m_bars += std::clamp(c.side * std::min(1.0f, most) - m_bars, -4.0f * kStep, 4.0f * kStep);
        b = {};
        b.steer = m_bars;
        if (c.ahead > 0)
            b.pedal = c.ahead;
        else if (c.ahead < 0 && v > 0.5f)
            b.brake = -c.ahead * std::clamp(1.3f - std::abs(u.bike->lean) * 1.6f, 0.3f, 1.0f);
        else if (c.ahead < 0)
            bi.AddForce(body, toJolt(-(s.turn * vec3(0, 0, 1)) * (std::clamp((2.4f + v) * 2.5f, -3.0f, 3.0f) * -c.ahead * weight)));
        if (c.handbrake)
            b.rearBrake = 1;
    }
    m_boost = std::clamp(m_boost + (c.boost ? 5.0f : -4.0f) * kStep, 0.0f, 1.0f);
    if (c.boost) {
        // A shove along its nose, the same for a scooter and a road train; it fades out at 400 km/h.
        const float push = (u.bike ? 9.0f : 14.0f) * std::clamp((111.0f - s.ahead) / 20.0f, 0.0f, 1.0f);
        bi.ActivateBody(body);
        bi.AddForce(body, toJolt(s.turn * vec3(0, 0, 1) * (push * weight)));
    }
    if (u.vehicle && grounded && std::abs(s.ahead) > 11 && (s.turn * vec3(0, 1, 0)).y < 0.6f) // (a little help to stay on the loop and the walls)
        bi.AddForce(body, toJolt(s.turn * vec3(0, -6.0f * u.vehicle->settings().mass, 0)));
    if (u.vehicle && !grounded && !u.pulls && u.vehicle->state().position.y > 0.3f) { // in the air the sticks turn it
        const vec3 w = toGlm(bi.GetAngularVelocity(body)), local = glm::inverse(s.turn) * w;
        const vec3 want(c.ahead * 1.6f, 0.0f, c.side * 2.0f);
        vec3 add(0.0f);
        if (std::abs(c.ahead) > 0.1f)
            add.x = std::clamp(want.x - local.x, -1.0f, 1.0f);
        if (std::abs(c.side) > 0.1f)
            add.z = std::clamp(want.z - local.z, -1.0f, 1.0f);
        bi.SetAngularVelocity(body, toJolt(w + s.turn * add * (2.6f * kStep)));
    }
    // How far and how long a jump was.
    bool air = !grounded;
    if (u.bike)
        air = !u.bike->wheels[0].onGround && !u.bike->wheels[1].onGround;
    if (air) {
        if (m_airTime == 0)
            m_airFrom = s.at;
        m_airTime += kStep;
    } else {
        if (m_airTime > 0.55f && glm::distance(m_airFrom, s.at) > 4) {
            char t[80];
            std::snprintf(t, sizeof t, "Jump: %.0f m, %.1f s in the air", double(glm::distance(m_airFrom, s.at)), double(m_airTime));
            note(t, kGold);
        }
        m_airTime = 0;
    }
    (void)m;
}

void Arena::stepLap(float dt)
{
    const int n = int(m_course.size());
    if (!m_me || n < 10)
        return;
    const vec3 at = motion(*m_me).at;
    auto near = [&](int k, float r) { return glm::distance(vec2(at.x, at.z), vec2(m_course[size_t(k % n)].x, m_course[size_t(k % n)].z)) < r; };
    if (m_lap < 0) {
        if (near(0, 9) && motion(*m_me).velocity.x * (m_course[1].x - m_course[0].x) + motion(*m_me).velocity.z * (m_course[1].z - m_course[0].z) > 0)
            m_lap = 0, m_lapTime = 0;
        return;
    }
    m_lapTime += dt;
    for (int k = m_lap + 4; k > m_lap; --k) // (a corner cut by more than that is not a lap)
        if (k <= n && near(k, k == n ? 9.0f : 14.0f)) {
            m_lap = k;
            break;
        }
    if (m_lap >= n) {
        const std::string& slug = model(*m_me).slug;
        const auto b = m_best.find(slug);
        const bool better = b == m_best.end() || m_lapTime < b->second;
        note("Lap " + clockOf(m_lapTime) + (better ? "  best in this one!" : "  best " + clockOf(b->second)), better ? kGold : kPlain);
        play(better ? "ui/sting_hit" : "ui/confirm", 0.5f);
        if (better)
            m_best[slug] = m_lapTime;
        m_lastLap = m_lapTime;
        ++m_lapsDone;
        m_lap = 0;
        m_lapTime = 0;
        if (!m_options.script)
            save();
    } else if (!near(m_lap, 120))
        m_lap = -1, note("Lap ended: too far off the track", kPlain);
}

void Arena::step(float dt)
{
    m_time += dt;
    m_world->step(dt);
    m_bikes->afterPhysics(dt);
    for (auto& e : m_bikes->takeEvents())
        if (m_bikeEvents.size() < 64)
            m_bikeEvents.push_back(e);
    m_thudIn -= dt;
    for (const auto& hit : m_world->takeImpacts())
        if (hit.speed > 1.8f && m_thudIn <= 0 && glm::distance(hit.point, m_eye) < 90) {
            play(hit.speed > 9 ? "cars/crash_heavy" : hit.speed > 4 ? "cars/crash_light_1" : "cars/crash_light_2", std::min(0.7f, hit.speed * 0.05f) / (1 + glm::distance(hit.point, m_eye) * 0.03f));
            m_thudIn = 0.3f;
        }
    m_working = false;
    for (auto& u : m_units)
        if (u->vehicle) {
            u->vehicle->afterPhysics();
            keepWhole(*u->vehicle);
        }
    stepShow(dt);
    for (auto& p : m_units) {
        Unit& u = *p;
        if (!u.vehicle)
            continue;
        if (&u == m_me)
            surfaces(u), drive(u);
        else if (u.pulledBy)
            surfaces(u), u.vehicle->tow(*u.pulledBy->vehicle, dt);
        else
            u.vehicle->park();
        stepWork(u, dt, false);
        if (u.vehicle->state().position.y < -15 && !u.pulledBy)
            put(u, m_places[0].at + vec3(0, 0.3f, 0), 0);
    }
    if (m_me && m_me->bike) {
        drive(*m_me);
        if (!m_me->bike->ridden || m_me->bike->down || m_me->bike->current.position.y < -15) { // nobody stays on the floor here
            const Motion s = motion(*m_me);
            vec3 at = s.at;
            const auto hit = m_world->castRay(at + vec3(0, 1, 0), at - vec3(0, 30, 0));
            at.y = (hit.hit ? hit.point.y : 0.0f) + 0.01f;
            putAlone(*m_me, at, turnOf(yawOf(s.turn)));
        }
    }
    m_bikes->beforePhysics(dt);
    stepHitch();
    stepMovers(dt);
    stepLap(dt);
}

// --- Input --------------------------------------------------------------------------------

Arena::Ask Arena::ask(float)
{
    if (m_options.script) {
        Ask c = m_scripted;
        Ask& s = m_scripted; // presses last a frame, held things stay
        s.show = s.hitch = s.grab = s.work = s.swap = s.reset = s.free = s.freeze = s.view = s.pick = s.map = s.help = s.back = s.clock = s.tidy = s.next = s.previous = false;
        s.look = vec2(0.0f);
        return c;
    }
    using namespace redline::input;
    Ask c;
    const auto& w = m_window;
    auto two = [&](Key a, Key b) { return float(w.isKeyDown(a)) - float(w.isKeyDown(b)); };
    const vec2 ls = w.padStick(false), rs = w.padStick(true);
    const bool levers = w.rawDown(pad(PadLB));
    c.ahead = std::clamp(two(Key::W, Key::S) + two(Key::Up, Key::Down) + float(w.rawDown(padAxis(RightTrigger, true))) - float(w.rawDown(padAxis(LeftTrigger, true))) - (m_free ? ls.y : 0.0f), -1.0f, 1.0f);
    c.side = std::clamp(two(Key::D, Key::A) + two(Key::Right, Key::Left) + (levers ? 0.0f : ls.x), -1.0f, 1.0f);
    const vec2 d = w.mouseDelta();
    if (w.isCursorCaptured() || w.gamepadConnected())
        c.look = vec2(d.x, -d.y) * 0.0021f;
    c.levers = {two(Key::I, Key::K), two(Key::J, Key::L), two(Key::T, Key::G), two(Key::U, Key::O), two(Key::Y, Key::H), two(Key::P, Key::Comma)};
    if (levers) { // held, the sticks are the levers
        c.levers[0] -= ls.y, c.levers[1] -= ls.x, c.levers[2] -= rs.y, c.levers[3] -= rs.x;
        c.look = vec2(0.0f);
    }
    c.up = two(Key::E, Key::Q) + float(w.rawDown(pad(PadRB))) - float(levers);
    c.fast = w.isKeyDown(Key::LeftShift) || w.rawDown(pad(PadLS));
    c.boost = !m_free && (w.isKeyDown(Key::LeftShift) || w.rawDown(pad(PadB)));
    c.handbrake = !m_free && (w.isKeyDown(Key::Space) || w.rawDown(pad(PadA)));
    c.freeze = m_free && (w.wasKeyPressed(Key::Space) || w.rawPressed(pad(PadA)));
    c.horn = w.isKeyDown(Key::V) || w.rawDown(pad(PadLS));
    c.hitch = w.wasKeyPressed(Key::X) || w.rawPressed(pad(PadX));
    c.show = w.wasKeyPressed(Key::Enter) || (levers && w.rawPressed(pad(PadY)));
    c.grab = w.wasKeyPressed(Key::B) || w.rawPressed(pad(PadRB));
    c.work = w.wasKeyPressed(Key::F) || w.rawPressed(pad(PadDown));
    c.swap = !m_free && w.wasKeyPressed(Key::E);
    c.reset = w.wasKeyPressed(Key::R) || w.rawPressed(pad(PadUp));
    c.free = w.wasKeyPressed(Key::C) || w.rawPressed(pad(PadRS));
    c.view = w.wasKeyPressed(Key::Z);
    c.pick = w.wasKeyPressed(Key::Tab) || (!levers && w.rawPressed(pad(PadY)));
    c.map = w.wasKeyPressed(Key::M) || w.rawPressed(pad(PadBack));
    c.help = w.wasKeyPressed(Key::F1);
    c.back = w.wasKeyPressed(Key::Escape) || w.rawPressed(pad(PadStart));
    c.clock = w.wasKeyPressed(Key::N);
    c.next = w.rawPressed(pad(PadRight)) || w.wasKeyPressed(Key::Num2);
    c.previous = w.rawPressed(pad(PadLeft)) || w.wasKeyPressed(Key::Num1);
    c.zoom = w.scrollDelta();
    return c;
}

void Arena::setPanel(Panel p)
{
    m_panel = p;
    m_scroll = 0;
    if (!m_options.script)
        m_window.setCursorCaptured(p == Panel::None);
}

void Arena::frame(float dt)
{
    dt = std::min(dt, 0.1f);
    m_click = !m_options.script && m_window.rawPressed(redline::input::mouse(redline::MouseButton::Left));
    m_rightClick = !m_options.script && m_window.rawPressed(redline::input::mouse(redline::MouseButton::Right));
    m_ask = ask(dt);
    Ask& c = m_ask;
    if (!m_options.script && m_window.focusLost() && m_panel == Panel::None)
        setPanel(Panel::Pause);
    auto toggle = [&](Panel p) { setPanel(m_panel == p ? Panel::None : p); };
    if (c.back) setPanel(m_panel == Panel::None ? Panel::Pause : Panel::None);
    else if (c.pick) toggle(Panel::Pick);
    else if (c.map) toggle(Panel::Map);
    else if (c.help) toggle(Panel::Help);
    const bool held = m_panel == Panel::Pause || m_panel == Panel::Help;
    if (m_panel != Panel::None) {
        const float z = c.zoom;
        c = Ask{};
        m_scroll = std::max(0, m_scroll - int(z > 0 ? 1 : z < 0 ? -1 : 0));
    }
    m_hints -= dt;
    if (c.clock)
        m_clock = (m_clock + 1) % int(redline::Environment::TimeOfDay::Count), m_renderer.resetExposure = true;
    if (c.view)
        m_above = !m_above;
    if (c.free) {
        m_free = !m_free;
        m_frozen = false;
        if (m_free) {
            m_freeAt = m_eye;
            const vec3 to = -vec3(glm::transpose(glm::mat3(m_camera.view))[2]);
            m_yaw = std::atan2(to.x, to.z);
            m_pitch = std::asin(std::clamp(to.y, -1.0f, 1.0f));
        }
        note(m_free ? "Free camera.  Space stops time, C goes back" : "Back to driving", kPlain);
    }
    if (c.freeze)
        m_frozen = !m_frozen;
    if (c.show)
        showKey();
    if (!m_shows.empty() && (c.hitch || c.grab || c.work || c.reset || (!m_free && std::abs(c.ahead) > 0.3f))) // (you want it back)
        for (auto& [u, s] : m_shows)
            s->stop();
    if (c.hitch)
        hitchKey();
    if (c.grab && m_me)
        grabKey(*m_me);
    if (c.work && m_me)
        m_me->atWork = !m_me->atWork;
    if (c.next || c.previous) {
        const int n = int(m_fleet.tidy()), i = m_me ? m_me->model : 0;
        choose((i + (c.next ? 1 : n - 1)) % n, false);
    }
    if (c.swap && m_me) { // into the nearest other one
        Unit* best = nullptr;
        float d = 25;
        for (auto& u : m_units)
            if (u.get() != m_me && !model(*u).trailer)
                if (const float e = glm::distance(motion(*u).at, motion(*m_me).at); e < d)
                    d = e, best = u.get();
        if (best) {
            if (m_passing && m_me->vehicle)
                redline::physics::letPassUnder(*m_world, *m_me->vehicle, *m_passing->vehicle, false);
            m_passing = nullptr;
            if (m_me->bike)
                m_bikes->leave(*m_me->bike);
            m_me = best;
            m_lap = -1;
            const Model& m = model(*best);
            m_engine.reset();
            if (best->bike)
                m_bikes->take(*best->bike);
            else
                m_engine = std::make_unique<sandbox::EnginePlayer>(*m_audio, m.engine, m.electric, m.data.physics.redlineRpm, uint32_t(best->model));
            play("doors/close_1", 0.5f);
            m_hints = 14;
        } else
            note("No other vehicle near. In the picker, right click brings one alongside", kPlain);
    }
    if (c.reset && m_me) {
        const Motion s = motion(*m_me);
        const auto hit = m_world->castRay(s.at + vec3(0, 2, 0), s.at - vec3(0, 40, 0));
        put(*m_me, {s.at.x, (hit.hit ? hit.point.y : 0.0f) + 0.25f, s.at.z}, yawOf(s.turn));
    }
    Ask walk = c;
    if (m_free)
        c.ahead = c.side = 0, c.boost = false, c.handbrake = std::abs(m_me ? motion(*m_me).ahead : 0.0f) < 1;
    if (!held && !m_frozen) {
        m_left += dt;
        for (int n = 0; m_left >= kStep && n < 6; ++n, m_left -= kStep)
            step(kStep);
        if (m_left > kStep)
            m_left = 0;
    }
    for (Prop& p : m_props) {
        JPH::RVec3 at;
        JPH::Quat q;
        if (!m_world->bodies().IsActive(p.body) && !p.awake)
            continue;
        p.awake = m_world->bodies().IsActive(p.body);
        m_world->bodies().GetPositionAndRotation(p.body, at, q);
        p.at = toGlm(JPH::Vec3(at)), p.turn = toGlm(q);
        if (p.at.y < -20) {
            m_world->bodies().SetPositionAndRotation(p.body, toJolt(p.home), toJolt(p.homeTurn), JPH::EActivation::Activate);
            m_world->bodies().SetLinearAndAngularVelocity(p.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        }
    }
    for (Note& n : m_notes)
        n.age += dt;
    std::erase_if(m_notes, [](const Note& n) { return n.age > 4.0f; });
    const Ask driven = c;
    m_ask = walk;
    camera(dt);
    m_ask = driven;
    sounds();
    draw(dt);
}

// --- Sound ----------------------------------------------------------------------------------

void Arena::play(const std::string& clip, float gain, float pitch)
{
    if (auto c = redline::audio::SoundBank::shared().get(clip)) {
        redline::audio::OneShotVoice::Params p;
        p.gain = gain;
        p.pitch = pitch;
        m_audio->add(std::make_shared<redline::audio::OneShotVoice>(c, p));
    }
}

void Arena::sounds()
{
    const bool quiet = m_panel == Panel::Pause || m_panel == Panel::Help || m_frozen || !m_me;
    const Motion s = m_me ? motion(*m_me) : Motion{};
    const float away = m_me ? 1.0f / (1.0f + std::max(0.0f, glm::distance(s.at, m_eye) - 15.0f) * 0.04f) : 0.0f;
    const vec3 ear = glm::transpose(glm::mat3(m_camera.view))[0];
    m_bikeSound->update(*m_bikes, m_me ? m_me->bike : nullptr, m_bikeEvents, m_eye, ear, quiet);
    m_bikeEvents.clear();
    float slide = 0;
    if (m_me && m_me->vehicle && m_engine) {
        const auto& v = m_me->vehicle->state();
        const float revs = m_shows.empty() ? 0.0f : m_shows.front().second->engine();
        m_engine->set(std::max(v.rpm, revs * 0.7f * model(*m_me).data.physics.redlineRpm), std::max(v.throttle, revs), quiet ? 0.0f : 0.55f * away, 0.0f);
        for (const auto& w : m_me->vehicle->wheels())
            if (w.onGround && glm::length(v.velocity) > 2.5f)
                slide = std::max(slide, std::clamp((std::abs(w.lateralSlip) - 0.16f) * 2.5f, 0.0f, 0.5f));
        if (m_ask.handbrake && std::abs(v.forwardSpeed) > 3)
            slide = std::max(slide, 0.35f);
        if (m_surfaceRoll > 0)
            slide *= 0.15f; // (loose ground doesn't squeal)
    }
    const float k = quiet ? 0.0f : away;
    m_road->gain = k * (m_airTime > 0 ? 0.0f : std::min(0.4f, std::abs(s.ahead) * 0.014f));
    m_road->pitch = std::min(1.8f, 0.7f + std::abs(s.ahead) * 0.015f);
    m_squeal->gain = k * slide;
    m_horn->gain = k * (m_ask.horn ? 0.5f : 0.0f);
    m_jet->gain = k * m_boost * 0.6f;
    m_jet->pitch = 0.9f + 0.25f * m_boost;
    m_oil->gain = k * (m_working ? 0.35f : 0.0f);
    m_beeper->gain = k * (m_me && m_me->vehicle && s.ahead < -0.4f && m_me->vehicle->settings().mass > 5500 ? 0.22f : 0.0f);
}

void Arena::note(const std::string& text, Rgba color)
{
    if (!m_notes.empty() && m_notes.back().text == text && m_notes.back().age < 1)
        return;
    m_notes.push_back({text, color, 0});
    if (m_notes.size() > 4)
        m_notes.erase(m_notes.begin());
}

// --- Tests -----------------------------------------------------------------------------------

bool Arena::command(const std::string& line)
{
    std::istringstream s(line);
    std::string w, a;
    s >> w;
    auto say = [](const std::string& t) { redline::log::info("bay: " + t); };
    auto run = [&](float seconds) {
        for (int k = 0; k < int(seconds * 60); ++k)
            m_ask = m_scripted, step(kStep);
    };
    auto place = [&](const std::string& n) -> const Place* {
        for (const Place& p : m_places)
            if (p.name == n)
                return &p;
        return nullptr;
    };
    if (w == "take" || w == "bring") {
        s >> a;
        const int i = m_fleet.find(a);
        if (i < 0)
            return false;
        choose(i, w == "bring");
    } else if (w == "go") {
        std::getline(s >> std::ws, a);
        const Place* p = place(a);
        if (!p || !m_me)
            return false;
        put(*m_me, p->at + vec3(0, 0.06f, 0), p->yaw);
        m_yaw = p->yaw;
        m_orbit = 0;
    } else if (w == "put") {
        vec3 p;
        float yaw;
        s >> p.x >> p.y >> p.z >> yaw;
        put(*m_me, p, yaw);
        m_yaw = yaw;
    } else if (w == "controls") {
        m_scripted.ahead = m_scripted.side = 0;
        m_scripted.handbrake = m_scripted.boost = false;
        s >> m_scripted.ahead >> m_scripted.side >> m_scripted.handbrake >> m_scripted.boost;
    } else if (w == "levers") {
        for (float& x : m_scripted.levers)
            x = 0, s >> x;
    } else if (w == "press") {
        s >> a;
        Ask& c = m_scripted;
        (a == "show" ? c.show : a == "hitch" ? c.hitch : a == "grab" ? c.grab : a == "work" ? c.work : a == "swap" ? c.swap : a == "reset" ? c.reset : a == "free" ? c.free : a == "view" ? c.view : a == "clock" ? c.clock : a == "next" ? c.next : a == "freeze" ? c.freeze : c.help) = true;
    } else if (w == "showat") { // `showat seconds`: the demonstration from there
        float t;
        s >> t;
        for (int k = 0; k < 400 && !m_shows.empty() && !m_shows.front().second->ready(); ++k)
            m_shows.front().second->load(1000), std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!m_shows.empty())
            m_shows.front().second->jump(t);
    } else if (w == "showscene") { // `showscene 0..1`: so far through what it shows, with that open
        float f;
        s >> f;
        for (int k = 0; k < 400 && !m_shows.empty() && !m_shows.front().second->ready(); ++k)
            m_shows.front().second->load(1000), std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!m_shows.empty()) {
            Show& x = *m_shows.front().second;
            const auto& l = x.lines();
            const size_t k = size_t(f * float(l.size() - 1) + 0.5f);
            x.jump(0.5f * (l[k].from + (k + 1 < l.size() ? l[k + 1].from : x.length())));
        }
    } else if (w == "showlist") {
        if (!m_shows.empty())
            for (const auto& l : m_shows.front().second->lines())
                say("show " + std::to_string(l.from).substr(0, 6) + " " + l.text);
    } else if (w == "showtest") { // every vehicle there is: does everything move, and go back?
        int bad = 0;
        for (const Model& m : m_fleet.models()) {
            Show x(m, {}, false);
            const std::string t = x.check();
            bad += t.find("BAD") != std::string::npos;
            say("showtest " + m.slug + ": " + t);
        }
        say("showtest done: " + std::to_string(m_fleet.models().size()) + " vehicles, " + std::to_string(bad) + " bad");
    } else if (w == "run") {
        float t;
        s >> t;
        run(t);
    } else if (w == "free") {
        m_free = true;
        s >> m_freeAt.x >> m_freeAt.y >> m_freeAt.z >> m_yaw >> m_pitch;
    } else if (w == "orbit") {
        s >> m_orbit >> m_orbitPitch >> m_zoom;
        m_orbitIdle = -1e6f;
    } else if (w == "follow") {
        m_free = false;
    } else if (w == "shadows") {
        s >> m_renderer.shadowDistance;
    } else if (w == "hide") {
        s >> m_hide >> m_from >> m_to;
    } else if (w == "tidy") {
        tidyUp();
    } else if (w == "nonotes") {
        m_notes.clear();
        m_hints = 0;
    } else if (w == "panel") {
        int n;
        s >> n >> m_group;
        setPanel(Panel(n));
    } else if (w == "times") {
        std::string out = "times";
        for (const auto& x : redline::profile::averages())
            if (x.ms > 0.15)
                out += " " + std::string(x.name) + " " + std::to_string(x.ms).substr(0, 5) + ";";
        say(out);
    } else if (w == "state") {
        const Motion z = motion(*m_me);
        const vec3 e = glm::eulerAngles(z.turn);
        char out[300];
        std::snprintf(out, sizeof out, "state %s at %.1f %.2f %.1f yaw %.2f up %.2f speed %.1f lap %d/%zu %.1f laps %d pulls %s held %d work %.2f %.2f %.2f %.2f boost %.1f pitch %.2f", model(*m_me).slug.c_str(), double(z.at.x), double(z.at.y), double(z.at.z), double(yawOf(z.turn)),
                      double((z.turn * vec3(0, 1, 0)).y), double(z.ahead * 3.6f), m_lap, m_course.size(), m_lapTime, m_lapsDone, m_me->pulls ? model(*m_me->pulls).slug.c_str() : "-", m_me->held, double(m_me->pose.work[0]), double(m_me->pose.work[1]), double(m_me->pose.work[2]),
                      double(m_me->pose.work[3]), double(m_boost), double(e.x));
        if (m_me->held >= 0) {
            const vec3 h = m_props[size_t(m_me->held)].at;
            say("held thing at " + std::to_string(h.x) + " " + std::to_string(h.y) + " " + std::to_string(h.z));
        }
        say(out + std::string(m_notes.empty() ? "" : " note: " + m_notes.back().text));
    } else if (w == "props") { // how many loose things have left their place
        int moved = 0;
        for (const Prop& p : m_props)
            moved += glm::distance(toGlm(JPH::Vec3(m_world->bodies().GetPosition(p.body))), p.home) > 0.3f;
        say("props moved " + std::to_string(moved) + " of " + std::to_string(m_props.size()) + ", awake " + std::to_string(m_world->activeBodyCount()));
    } else if (w == "laptest") { // drives a whole lap by itself: `laptest top-speed-kmh`
        float top = 80;
        s >> top;
        const int n = int(m_course.size()), had = m_lapsDone;
        put(*m_me, place("Racetrack")->at + vec3(0, 0.06f, 0), place("Racetrack")->yaw);
        m_lap = -1;
        int k = n - 2;
        float off = 0, low = 1;
        double t = 0;
        for (; t < 420 && m_lapsDone == had; t += kStep) {
            const Motion z = motion(*m_me);
            while (glm::distance(vec2(z.at.x, z.at.z), vec2(m_course[size_t(k % n)].x, m_course[size_t(k % n)].z)) < 11 + model(*m_me).half.z * 0.5f)
                ++k;
            const vec3 to = glm::inverse(z.turn) * (m_course[size_t(k % n)] - z.at), on = m_course[size_t((k + 3) % n)] - m_course[size_t((k + 1) % n)], in = m_course[size_t((k + 1) % n)] - m_course[size_t((k + n - 1) % n)];
            const float bend = std::abs(std::remainder(std::atan2(on.x, on.z) - std::atan2(in.x, in.z), 2 * kPi)), want = std::min(top / 3.6f, std::sqrt(5.0f * 24.0f / std::max(bend, 0.01f)));
            m_ask = Ask{};
            m_ask.side = std::clamp(-std::atan2(to.x, to.z) * 2.2f, -1.0f, 1.0f);
            if (std::fmod(t, 20.0) < kStep)
                redline::log::info("bay: lap at " + std::to_string(t).substr(0, 5) + " point " + std::to_string(k) + " x " + std::to_string(z.at.x) + " z " + std::to_string(z.at.z) + " speed " + std::to_string(z.ahead) + " rpm " + std::to_string(m_me->vehicle ? m_me->vehicle->state().rpm : 0.0f));
            m_ask.ahead = z.ahead < want ? 1.0f : z.ahead > want + 2 ? -0.6f : 0.0f;
            step(kStep);
            float d = 1e9f;
            for (const vec3& p : m_course)
                d = std::min(d, glm::distance(vec2(p.x, p.z), vec2(z.at.x, z.at.z)));
            off = std::max(off, d);
            low = std::min(low, (z.turn * vec3(0, 1, 0)).y);
            if (m_lap < 0 && t > 30)
                break;
        }
        m_scripted = {};
        char out[200];
        std::snprintf(out, sizeof out, "laptest %s %s in %.1f s, farthest from the line %.1f m, upright at least %.2f%s", model(*m_me).slug.c_str(), m_lapsDone > had ? "ok" : "BAD", m_lapsDone > had ? m_lastLap : t, double(off), double(low), m_me->pulls ? (" pulling " + model(*m_me->pulls).slug).c_str() : "");
        say(out);
    } else if (w == "spawntest") { // every vehicle on the hub: stands, drives off, boosts?
        int from = 0, by = 1, n = 0, bad = 0;
        s >> from >> by;
        for (int i = from; i < int(m_fleet.tidy()); i += by, ++n) {
            choose(i, false);
            put(*m_me, vec3(0, 0.06f, -192), 0);
            m_scripted = {};
            run(1);
            const float rest = motion(*m_me).at.y, up = (motion(*m_me).turn * vec3(0, 1, 0)).y;
            m_scripted.ahead = 1;
            run(2);
            const float v = motion(*m_me).ahead * 3.6f;
            m_scripted.boost = true;
            run(1);
            const float b = motion(*m_me).ahead * 3.6f, up2 = (motion(*m_me).turn * vec3(0, 1, 0)).y;
            m_scripted = {};
            const bool ok = std::abs(rest) < 0.25f && up > 0.97f && v > 6 && b > v + 15 && up2 > 0.9f;
            if (!ok) {
                ++bad;
                char out[200];
                std::snprintf(out, sizeof out, "BAD %-34s rest %.2f up %.2f speed %.0f boosted %.0f up %.2f", model(*m_me).slug.c_str(), double(rest), double(up), double(v), double(b), double(up2));
                say(out);
            }
        }
        say("spawntest " + std::to_string(n) + " vehicles, " + std::to_string(bad) + " bad");
    } else if (w == "towtest") { // every trailer behind the first thing that can pull it: away, round a bend, stop
        int n = 0, bad = 0;
        s >> a;
        for (size_t i = m_fleet.tidy(); i < m_fleet.models().size(); ++i) {
            const Model& t = m_fleet.models()[i];
            if (t.takes == Hitch::None)
                continue;
            int by = -1, can = 0;
            vec3 p;
            for (size_t k = 0; k < m_fleet.tidy(); ++k)
                if (Fleet::towPoint(m_fleet.models()[k], t, p))
                    ++can, by = by < 0 || (a == "big" && m_fleet.models()[k].data.physics.mass > m_fleet.models()[size_t(by)].data.physics.mass) ? int(k) : by;
            if (by < 0) {
                say("BAD nothing can pull " + t.slug);
                ++bad;
                continue;
            }
            choose(by, false);
            put(*m_me, {6, 0.06f, -170}, 0);
            choose(int(i), false);
            Unit* load = m_me->pulls;
            m_scripted = {};
            run(1);
            auto gap = [&] {
                const Motion x = motion(*m_me), y = motion(*load);
                Fleet::towPoint(model(*m_me), t, p);
                return glm::distance(x.at + x.turn * p, y.at + y.turn * t.takesAt);
            };
            const float g0 = load ? gap() : 99;
            m_scripted.ahead = 1;
            run(3);
            const float v = motion(*m_me).ahead * 3.6f;
            m_scripted.ahead = 0.4f, m_scripted.side = 0.6f;
            run(2.5f);
            m_scripted.side = 0, m_scripted.ahead = -0.7f;
            float up = 1, g1 = g0;
            for (int k = 0; k < 20 && load; ++k)
                run(0.1f), up = std::min(up, (motion(*load).turn * vec3(0, 1, 0)).y), g1 = std::max(g1, gap());
            m_scripted = {};
            const bool ok = load && v > 5 && up > 0.9f && g1 < 0.35f;
            bad += !ok, ++n;
            char out[240];
            std::snprintf(out, sizeof out, "%s %-34s (%s) behind %-30s of %d: gap %.2f then %.2f, %.0f km/h, up %.2f", ok ? "ok " : "BAD", t.slug.c_str(), hitchName(t.takes), model(*m_me).slug.c_str(), can, double(g0), double(g1), double(v), double(up));
            say(out);
            if (load)
                remove(load);
        }
        say("towtest " + std::to_string(n) + " trailers, " + std::to_string(bad) + " bad");
    } else if (w == "backtest") { // reverses onto the nearest trailer that fits, by the pedals alone
        Unit* t = nearestTrailer(200, true);
        if (!t)
            return false;
        vec3 p;
        Fleet::towPoint(model(*m_me), model(*t), p);
        const Motion r = motion(*t);
        const vec3 f = r.turn * vec3(0, 0, 1), at = r.at + r.turn * model(*t).takesAt - r.turn * vec3(0, 0, p.z) + f * 7.0f;
        put(*m_me, {at.x, 0.06f, at.z}, yawOf(r.turn));
        m_scripted = {};
        run(1);
        for (int k = 0; k < 900 && !m_me->pulls; ++k) {
            m_ask = {};
            m_ask.ahead = motion(*m_me).ahead > -1.2f ? -0.5f : 0.0f;
            step(kStep);
        }
        const Motion z = motion(*m_me), y = motion(*t);
        const vec3 q = glm::inverse(y.turn) * (z.at + z.turn * p - y.at) - model(*t).takesAt;
        char out[120];
        std::snprintf(out, sizeof out, ", off by %.2f %.2f %.2f", double(q.x), double(q.y), double(q.z));
        say("backtest " + model(*m_me).slug + (m_me->pulls ? " hitched " : " BAD missed ") + model(*t).slug + out);
    } else if (w == "names") {
        for (const Model& m : m_fleet.models())
            say("name " + std::to_string(m.group) + " " + m.slug + " | " + m.name);
    } else if (w == "moves") { // what each model has that moves
        for (const Model& m : m_fleet.models()) {
            std::map<int, int> n;
            for (const auto& q : m.data.parts)
                ++n[int(q.driver)];
            std::string t = "moves " + m.slug + " own " + std::to_string(!m.own.empty()) + " bike " + std::to_string(m.bike) + " near " + std::to_string(!m.data.nearPack.empty()) + " hinges " + std::to_string(m.data.hinges.size()) + " light " + std::to_string(m.pieces.size()) + " :";
            for (const auto& [d, k] : n)
                t += " " + std::to_string(d) + "x" + std::to_string(k);
            t += " |";
            for (const auto& x : m.data.workNames)
                t += " " + x;
            say(t);
        }
    } else if (w == "levertest") { // which way each lever takes the end of the arm
        for (size_t i = 0; i < m_fleet.tidy(); ++i) {
            const Model& m = m_fleet.models()[i];
            if (m.tools.empty() || !m.data.levers)
                continue;
            std::string out = m.slug;
            static const char* const names[6] = {"arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2"};
            for (size_t k = 0; k < m.data.workNames.size() && k < 8; ++k)
                for (size_t n = 0; n < 6; ++n)
                    if (m.data.workNames[k] == names[n]) {
                        out += std::string("; ") + m.data.leverNames[n] + " " + std::to_string(m.data.leverLow[n]).substr(0, 5) + ".." + std::to_string(m.data.leverHigh[n]).substr(0, 4);
                        for (const float v : {m.data.leverLow[n], 0.0f, m.data.leverHigh[n]}) {
                            sandbox::OneOffPose p;
                            p.work[k] = v;
                            std::vector<glm::mat3> turn;
                            std::vector<vec3> shift;
                            sandbox::posePieces(m.data, p, turn, shift);
                            const int part = m.data.toolTips.empty() ? m.tools.back().part : m.data.toolTips[0].first;
                            const vec3 t = turn[size_t(part)] * (m.data.toolTips.empty() ? m.tools.back().middle : m.data.toolTips[0].second) + shift[size_t(part)];
                            char b[60];
                            std::snprintf(b, sizeof b, " (%.1f %.1f %.1f)", double(t.x), double(t.y), double(t.z));
                            out += b;
                        }
                    }
            say(out);
        }
    } else if (w == "worktest") { // every machine: all its levers end to end, its bed up and down
        int n = 0, bad = 0;
        for (size_t i = 0; i < m_fleet.tidy(); ++i) {
            const Model& m = m_fleet.models()[i];
            if (m.tools.empty())
                continue;
            choose(int(i), false);
            put(*m_me, {0, 0.06f, -150}, 0);
            m_scripted = {};
            run(1);
            float up = 1, far = 0;
            const vec3 from = motion(*m_me).at;
            for (float way : {1.0f, -1.0f}) {
                m_scripted.levers.fill(way);
                m_me->atWork = way > 0;
                for (int k = 0; k < 50; ++k)
                    run(0.1f), up = std::min(up, (motion(*m_me).turn * vec3(0, 1, 0)).y), far = std::max(far, glm::distance(from, motion(*m_me).at));
            }
            m_scripted = {};
            const bool ok = up > 0.96f && far < 0.6f;
            bad += !ok, ++n;
            char out[200];
            std::snprintf(out, sizeof out, "%s %-38s %zu moving parts, %zu boxes, up %.2f, shifted %.2f", ok ? "ok " : "BAD", m.slug.c_str(), m.tools.size(), m.frame.size(), double(up), double(far));
            say(out + std::string(m.frame.empty() ? "" : " low box " + std::to_string(m_me->vehicle->settings().hullPoints[0].y)));
        }
        say("worktest " + std::to_string(n) + " machines, " + std::to_string(bad) + " bad");
    } else
        return false;
    return true;
}

} // namespace bay
