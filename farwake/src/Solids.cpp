#include "Solids.h"

#include "destruction/Blast.h"

#include <redline/MeshBuilder.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <glm/geometric.hpp>

namespace farwake {

using namespace redline::physics;
namespace sd = sandbox::destruction;
using glm::vec3;

namespace {
constexpr float kTile = 32.0f;
JPH::Ref<JPH::Shape> hull(const sd::Chunk& c, const vec3& origin)
{
    JPH::Array<JPH::Vec3> p;
    for (const vec3& q : c.cell.corners(0.003f))
        p.push_back(toJolt(q - origin));
    JPH::ConvexHullShapeSettings s(p, 0.01f);
    const auto r = s.Create();
    if (r.IsValid())
        return r.Get();
    return new JPH::SphereShape(std::max(0.05f, c.radius * 0.5f)); // slivers Jolt won't take
}
glm::quat turnOf(const glm::mat3& m) { return glm::normalize(glm::quat_cast(m)); }
} // namespace

void Building::wake()
{
    if (structure)
        return;
    if (!coming.valid()) {
        coming = std::async(std::launch::async, [spec = spec, state = state] {
            auto made = std::make_unique<sd::Structure>(spec);
            if (!state.empty())
                made->loadState(state);
            return made;
        });
        return;
    }
    if (coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    structure = coming.get();
    dirty = true;
}

void Building::rebuildFrom()
{
    if (!structure && coming.valid())
        structure = coming.get();
    // Chunks keep their order when elements are only ever added at the end.
    std::vector<bool> stands;
    if (structure)
        for (const sd::Chunk& c : structure->chunks())
            stands.push_back(c.attached);
    structure = std::make_unique<sd::Structure>(spec);
    stands.resize(structure->chunks().size(), true);
    if (std::find(stands.begin(), stands.end(), false) != stands.end())
        structure->restore(stands);
    structure->settle();
    dirty = true;
}

redline::MeshData chunkMesh(const sd::Structure& s, const std::vector<int>& chunks, const vec3& origin)
{
    redline::MeshBuilder b;
    for (const int i : chunks) {
        const sd::Chunk& c = s.chunks()[size_t(i)];
        const sd::Element& e = s.spec().elements[size_t(c.element)];
        for (const sd::Face& f : c.cell.faces) {
            if (f.points.size() < 3)
                continue;
            const sd::Skin& k = f.tag >= 0 && size_t(f.tag) < e.skins.size() ? e.skins[size_t(f.tag)] : e.core;
            const vec3 color = k.tint * (1.0f - 0.8f * c.charred);
            std::vector<uint32_t> id;
            for (const vec3& p : f.points) // textured by where it is in the building, so whole walls match up
                id.push_back(b.vertex({p - origin, f.n, color, float(k.material), redline::MeshBuilder::planarUV(p, f.n), float(k.texture)}));
            for (size_t k2 = 1; k2 + 1 < id.size(); ++k2)
                b.addTriangle(id[0], id[k2], id[k2 + 1]);
        }
    }
    b.data().bounds = {};
    for (const redline::Vertex& v : b.data().vertices)
        b.data().bounds.include(v.position);
    return b.data();
}

Solids::Solids(const Globe& globe, const Frame& frame) : m_globe(globe), m_frame(frame)
{
    PhysicsSettings s;
    s.maxBodies = 8192;
    s.gravity = {0, -globe.planet().gravity, 0};
    m_world = std::make_unique<PhysicsWorld>(s);
    CharacterSettings c;
    c.maxSlopeDegrees = 52;
    m_walker = std::make_unique<CharacterController>(*m_world, c, vec3(0, 500, 0));
}
Solids::~Solids()
{
    clearBodies();
    m_walker.reset();
}

void Solids::clearBodies()
{
    for (const Tile& t : m_tiles)
        m_world->removeAndDestroy(t.body);
    for (const Debris& d : m_debris)
        m_world->removeAndDestroy(d.body);
    for (const Prop& p : m_props)
        m_world->removeAndDestroy(p.body);
    for (auto& b : m_buildings) {
        for (const JPH::BodyID id : b->bodies)
            if (!id.IsInvalid())
                m_world->removeAndDestroy(id);
        b->bodies.clear();
        b->solid = false;
    }
    for (auto& [k, v] : m_boxes)
        for (const JPH::BodyID id : v)
            m_world->removeAndDestroy(id);
    m_boxes.clear();
    m_tiles.clear();
    m_debris.clear();
    m_props.clear();
    m_propsAt = vec3(1e9f);
}

void Solids::reanchor(const Frame& f)
{
    clearBodies();
    m_frame = f;
}

void Solids::tile(const glm::ivec2& c)
{
    constexpr int n = int(kTile);
    JPH::VertexList v;
    v.reserve(size_t((n + 1) * (n + 1)));
    const Planet& p = m_globe.planet();
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const glm::dvec3 q = m_frame.toWorld({float(c.x * n + i), 0, float(c.y * n + j)});
            const vec3 l = m_frame.toLocal(m_globe.onGround(q));
            v.push_back(JPH::Float3(l.x, l.y, l.z));
        }
    JPH::IndexedTriangleList t;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const uint32_t a = uint32_t(j * (n + 1) + i), b = a + 1, d = a + uint32_t(n + 1), e = d + 1;
            t.push_back(JPH::IndexedTriangle(a, d, e));
            t.push_back(JPH::IndexedTriangle(a, e, b));
        }
    (void)p;
    JPH::MeshShapeSettings s(std::move(v), std::move(t));
    const auto r = s.Create();
    if (r.IsValid())
        m_tiles.push_back({m_world->addStatic(r.Get(), vec3(0)), c});
}

void Solids::groundChanged(const glm::dvec3& at, float radius)
{
    const vec3 l = m_frame.toLocal(m_globe.planet().center + at);
    std::vector<glm::ivec2> again;
    std::erase_if(m_tiles, [&](const Tile& t) {
        const vec3 mid((float(t.cell.x) + 0.5f) * kTile, 0, (float(t.cell.y) + 0.5f) * kTile);
        if (std::abs(mid.x - l.x) > kTile * 0.5f + radius || std::abs(mid.z - l.z) > kTile * 0.5f + radius)
            return false;
        again.push_back(t.cell);
        m_world->removeAndDestroy(t.body);
        return true;
    });
    for (const glm::ivec2& c : again) // at once: whoever stands there must not fall through
        tile(c);
}

void Solids::around(const vec3& at, const Flora& flora, const std::unordered_set<uint64_t>& gone)
{
    const glm::ivec2 here(int(std::floor(at.x / kTile)), int(std::floor(at.z / kTile)));
    for (size_t i = 0; i < m_tiles.size();)
        if (std::max(std::abs(m_tiles[i].cell.x - here.x), std::abs(m_tiles[i].cell.y - here.y)) > 3) {
            m_world->removeAndDestroy(m_tiles[i].body);
            m_tiles.erase(m_tiles.begin() + ptrdiff_t(i));
        } else
            ++i;
    int made = 0;
    for (int r = 0; r <= 2; ++r)
        for (int x = -r; x <= r; ++x)
            for (int y = -r; y <= r; ++y) {
                if (std::max(std::abs(x), std::abs(y)) != r || (r > 0 && made > 0))
                    continue;
                const glm::ivec2 c = here + glm::ivec2(x, y);
                if (std::none_of(m_tiles.begin(), m_tiles.end(), [&](const Tile& t) { return t.cell == c; })) {
                    tile(c);
                    ++made;
                }
            }
    if (glm::distance(at, m_propsAt) > 12.0f) { // trunks and boulders
        m_propsAt = at;
        for (const Prop& p : m_props)
            m_world->removeAndDestroy(p.body);
        m_props.clear();
        for (const Spot& s : flora.near(m_frame.toWorld(at), 45, gone)) {
            const Species& sp = flora.species()[size_t(s.species)];
            if (sp.solid <= 0)
                continue;
            const vec3 l = m_frame.toLocal(m_globe.planet().center + s.at);
            const float r = sp.solid * s.scale;
            const glm::quat q = turnOf(m_frame.rotToLocal(s.axes));
            if (sp.plant) {
                const float h = std::max(sp.height * s.scale * 0.5f, r);
                m_props.push_back({m_world->addStatic(new JPH::CapsuleShape(h, r), l + q * vec3(0, h, 0), q), s.id});
            } else
                m_props.push_back({m_world->addStatic(new JPH::SphereShape(r * 1.1f), l + q * vec3(0, r * 0.1f, 0), q), s.id});
        }
    }
    for (size_t i = 0; i < m_props.size();) // harvested or blown away
        if (gone.count(m_props[i].id)) {
            m_world->removeAndDestroy(m_props[i].body);
            m_props.erase(m_props.begin() + ptrdiff_t(i));
        } else
            ++i;
    wakeBuildings(at, true);
}

void Solids::wakeBuildings(const vec3& at, bool solid)
{
    int made = 0;
    for (auto& b : m_buildings) {
        const float d = glm::distance(m_frame.toLocal(m_globe.planet().center + b->at), at);
        if (d < 700 && !b->structure && made < 1) { // one a frame
            b->wake();
            made += b->structure ? 1 : 0;
        }
        if (!b->structure)
            continue;
        if (b->dirty)
            refresh(*b);
        if (solid && !b->solid && d < 220)
            embody(*b);
    }
}

Building& Solids::add(std::unique_ptr<Building> b)
{
    m_buildings.push_back(std::move(b));
    return *m_buildings.back();
}

void Solids::embody(Building& b)
{
    b.solid = true;
    const vec3 origin = m_frame.toLocal(m_globe.planet().center + b.at);
    const glm::quat q = turnOf(m_frame.rotToLocal(b.axes));
    const auto& chunks = b.structure->chunks();
    if (b.bodies.size() < chunks.size())
        b.bodies.resize(chunks.size());
    for (size_t i = 0; i < chunks.size(); ++i) {
        if (chunks[i].attached && b.bodies[i].IsInvalid())
            b.bodies[i] = m_world->addStatic(hull(chunks[i], vec3(0)), origin, q);
        else if (!chunks[i].attached && !b.bodies[i].IsInvalid()) {
            m_world->removeAndDestroy(b.bodies[i]);
            b.bodies[i] = JPH::BodyID();
        }
    }
}

void Solids::refresh(Building& b)
{
    b.dirty = false;
    std::vector<int> standing;
    for (size_t i = 0; i < b.structure->chunks().size(); ++i)
        if (b.structure->chunks()[i].attached)
            standing.push_back(int(i));
    b.mesh = standing.empty() ? nullptr : std::make_shared<redline::Mesh>(chunkMesh(*b.structure, standing, vec3(0)));
    if (b.solid)
        embody(b);
}

void Solids::drop(Building& b, const std::vector<int>& chunks, const vec3& velocity)
{
    if (chunks.empty())
        return;
    const auto& all = b.structure->chunks();
    vec3 mid(0);
    float mass = 0;
    for (const int i : chunks) {
        mid += all[size_t(i)].centroid * all[size_t(i)].mass;
        mass += all[size_t(i)].mass;
    }
    mid /= mass;
    float size = 0;
    for (const int i : chunks) {
        size = std::max(size, glm::distance(mid, all[size_t(i)].centroid) + all[size_t(i)].radius);
        if (size_t(i) < b.bodies.size() && !b.bodies[size_t(i)].IsInvalid()) {
            m_world->removeAndDestroy(b.bodies[size_t(i)]);
            b.bodies[size_t(i)] = JPH::BodyID();
        }
    }
    JPH::Ref<JPH::Shape> shape;
    if (chunks.size() == 1)
        shape = hull(all[size_t(chunks[0])], mid);
    else {
        JPH::StaticCompoundShapeSettings s;
        for (const int i : chunks)
            s.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), hull(all[size_t(i)], mid));
        const auto r = s.Create();
        if (!r.IsValid())
            return;
        shape = r.Get();
    }
    const glm::quat q = turnOf(m_frame.rotToLocal(b.axes));
    Debris d;
    d.body = m_world->addDynamic(shape, m_frame.toLocal(m_globe.planet().center + b.toPlanet(mid)), q, std::max(mass, 1.0f), 0.8f, 0.05f);
    m_world->bodies().SetLinearVelocity(d.body, toJolt(q * velocity));
    d.mesh = std::make_shared<redline::Mesh>(chunkMesh(*b.structure, chunks, mid));
    d.size = size;
    d.color = sd::materialInfo(all[size_t(chunks[0])].mat).dust;
    m_debris.push_back(d);
}

int Solids::blast(const glm::dvec3& at, float kg)
{
    int out = 0;
    for (auto& b : m_buildings) {
        if (!b->structure || glm::distance(b->at, at) > 120)
            continue;
        out += b->structure->blastCharge(b->toLocal(at), kg);
        b->dirty = true;
    }
    // Loose things are thrown.
    const vec3 l = m_frame.toLocal(m_globe.planet().center + at);
    for (const Debris& d : m_debris) {
        const vec3 p = toGlm(m_world->bodies().GetCenterOfMassPosition(d.body)) - l;
        const float r = glm::length(p), reach = 6.0f * std::cbrt(kg) + 2.0f;
        if (r < reach)
            m_world->bodies().AddLinearVelocity(d.body, toJolt((p / std::max(r, 0.3f) + vec3(0, 0.5f, 0)) * 9.0f * (1.0f - r / reach)));
    }
    return out;
}

void Solids::shot(const glm::dvec3& at, const vec3& dir, float energy)
{
    if (Building* b = buildingAt(at, 0.6f); b && b->structure) {
        b->structure->impact(b->toLocal(at), energy, glm::transpose(glm::mat3(b->axes)) * glm::vec3(m_frame.dirToWorld(dir)));
        b->dirty = true;
    }
}

Building* Solids::buildingAt(const glm::dvec3& at, float slack)
{
    for (auto& b : m_buildings) {
        const vec3 p = b->toLocal(at);
        if (p.x > b->spec.lo.x - slack && p.x < b->spec.hi.x + slack && p.z > b->spec.lo.y - slack && p.z < b->spec.hi.y + slack && p.y > b->spec.baseY - 2 && p.y < b->spec.topY + slack)
            return b.get();
    }
    return nullptr;
}

void Solids::setBoxes(int key, const glm::dvec3& at, const glm::dmat3& axes, const std::vector<std::pair<vec3, vec3>>& boxes)
{
    for (const JPH::BodyID id : m_boxes[key])
        m_world->removeAndDestroy(id);
    m_boxes[key].clear();
    const vec3 o = m_frame.toLocal(m_globe.planet().center + at);
    const glm::quat q = turnOf(m_frame.rotToLocal(axes));
    for (const auto& [lo, hi] : boxes)
        m_boxes[key].push_back(m_world->addStatic(new JPH::BoxShape(toJolt(glm::max((hi - lo) * 0.5f, vec3(0.06f)))), o + q * ((lo + hi) * 0.5f), q));
}

std::vector<FallNote> Solids::takeNotes() { return std::exchange(m_notes, {}); }

void Solids::step(float dt)
{
    m_left = std::min(m_left + dt, 0.1f);
    while (m_left >= 1.0f / 60.0f) {
        m_left -= 1.0f / 60.0f;
        m_world->step(1.0f / 60.0f);
    }
    for (auto& b : m_buildings) {
        if (!b->structure)
            continue;
        b->structure->step(dt);
        const sd::StructureEvents ev = b->structure->takeEvents();
        if (ev.smashed.empty() && ev.islands.empty() && ev.snapped.empty() && ev.creaking.empty())
            continue;
        const auto& chunks = b->structure->chunks();
        for (const auto& s : ev.smashed) {
            const sd::Chunk& c = chunks[size_t(s.chunk)];
            m_notes.push_back({FallNote::Smash, b->toPlanet(c.centroid), c.radius, sd::materialInfo(c.mat).dust});
            if (!s.crushed && m_debris.size() < 260)
                drop(*b, {s.chunk}, s.velocity);
        }
        for (const std::vector<int>& i : ev.islands) {
            vec3 mid(0);
            for (const int c : i)
                mid += chunks[size_t(c)].centroid / float(i.size());
            m_notes.push_back({FallNote::Fall, b->toPlanet(mid), std::sqrt(float(i.size())) * 1.5f, sd::materialInfo(chunks[size_t(i[0])].mat).dust});
            // Very big pieces come down in several.
            for (size_t k = 0; k < i.size(); k += 24)
                if (m_debris.size() < 260)
                    drop(*b, std::vector<int>(i.begin() + ptrdiff_t(k), i.begin() + ptrdiff_t(std::min(k + 24, i.size()))), vec3(0));
        }
        for (const vec3& p : ev.snapped)
            m_notes.push_back({FallNote::Snap, b->toPlanet(p), 0.6f});
        for (const vec3& p : ev.creaking)
            m_notes.push_back({FallNote::Creak, b->toPlanet(p), 0.6f});
        if (!ev.smashed.empty() || !ev.islands.empty())
            b->dirty = true;
    }
    for (Debris& d : m_debris) {
        d.age += dt;
        if (!d.landed && d.age > 0.25f && glm::length(toGlm(m_world->bodies().GetLinearVelocity(d.body))) < 1.0f) {
            d.landed = true;
            m_notes.push_back({FallNote::Smash, m_frame.toWorld(toGlm(m_world->bodies().GetCenterOfMassPosition(d.body))) - m_globe.planet().center, d.size * 0.6f, d.color});
        }
    }
    std::erase_if(m_debris, [&](const Debris& d) {
        if (d.age < 70.0f && toGlm(m_world->bodies().GetCenterOfMassPosition(d.body)).y > -400.0f)
            return false;
        m_world->removeAndDestroy(d.body);
        return true;
    });
}

void Solids::draw(const vec3& eye, std::vector<redline::MeshInstance>& out) const
{
    for (const auto& b : m_buildings) {
        if (!b->mesh)
            continue;
        redline::MeshInstance i;
        i.mesh = b->mesh.get();
        i.rotation = m_frame.rotToLocal(b->axes);
        i.position = m_frame.toLocal(m_globe.planet().center + b->at);
        if (glm::distance(i.position, eye) < 2500)
            out.push_back(i);
    }
    for (const Debris& d : m_debris) {
        redline::MeshInstance i;
        i.mesh = d.mesh.get();
        JPH::RVec3 p;
        JPH::Quat q;
        m_world->bodies().GetPositionAndRotation(d.body, p, q);
        const float sink = smooth(62.0f, 70.0f, d.age); // old rubble settles into the ground
        i.rotation = glm::mat3_cast(toGlm(q));
        i.position = toGlm(JPH::Vec3(p)) - vec3(0, sink * d.size * 1.5f, 0);
        out.push_back(i);
    }
}

} // namespace farwake
