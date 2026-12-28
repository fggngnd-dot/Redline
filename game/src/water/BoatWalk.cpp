// Walking inside a boat drawn from a handed-over model (vvslov's 12-25 rule: every vehicle with an inside is
// walked through).
//
// The plain deck shape (BoatDeck.h) is a flat sole with the gunwales and a few boxes on it: it can't hold a cuddy
// cabin under the foredeck, a salon, the stairs down to a yacht's guest cabins or the flybridge over them. The
// model has all of those, so near the player a pack boat also gets its fixed body (LOD1, the windows with it,
// the doors and the companionway's hatch left out so their openings stay open) as a triangle mesh, on Layers::PeopleOnly: felt by
// people only, never by the water, the docks or other boats. It is kinematic and set onto the boat after every
// step with the boat's own speed and spin, so a walker standing on it rides along as on any moving ground.
// Inside the hull's box the walker passes through the plain deck shape (Simulation::stepAircraftBefore), and the
// walker's rigid copy takes riderGroup() so it doesn't push on the hull from inside.

#include "water/BoatPacks.h"
#include "water/Boats.h"

#include <redline/Log.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <glm/geometric.hpp>

#include <chrono>

namespace sandbox::water {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

bool fixedPart(const BoatPackInfo& info, const std::string& name)
{
    // "<piece>@1" or "<piece>_glass@1"; the body and the fixed pieces stay, moving ones (doors, hatches,
    // seats that slide, the wheel) are left out.
    const size_t at = name.rfind('@');
    if (at == std::string::npos || name.substr(at + 1) != "1")
        return false;
    std::string piece = name.substr(0, at);
    if (piece.size() > 6 && piece.compare(piece.size() - 6, 6, "_glass") == 0)
        piece.resize(piece.size() - 6);
    if (piece == "body")
        return true;
    const int i = info.piece(piece);
    if (i < 0 || info.pieces[size_t(i)].parentIndex >= 0)
        return false;
    if (info.pieces[size_t(i)].kind == BoatPiece::Kind::Fixed)
        return true;
    // Moving pieces you walk on as they lie: hatches let into a deck (engine, sun bed, anchor locker,
    // lazarette), the swim platform, the hull's garage door, a companionway's steps.
    for (const char* walkOn : {"engine_hatch", "sunbed_hatch", "anchor_hatch", "lazarette_hatch", "deck_hatch", "swim_platform",
                               "garage_door", "steps", "stairs", "ladder"})
        if (piece.find(walkOn) != std::string::npos)
            return true;
    return false; // doors, the companionway's hatch, seats, the wheel: their openings stay open
}

JPH::RefConst<JPH::Shape> buildWalkShape(const std::string& slug, glm::vec3 toHull)
{
    const BoatPackInfo* info = boatPackInfo(slug);
    if (!info)
        return nullptr;
    JPH::VertexList verts;
    JPH::IndexedTriangleList tris;
    for (const auto& [name, mesh] : readBoatPack(slug, false)) {
        if (!fixedPart(*info, name))
            continue;
        const uint32_t base = uint32_t(verts.size());
        for (const redline::Vertex& v : mesh.vertices) {
            const glm::vec3 p = v.position + toHull;
            verts.push_back(JPH::Float3(p.x, p.y, p.z));
        }
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            tris.push_back(JPH::IndexedTriangle(base + mesh.indices[i], base + mesh.indices[i + 1], base + mesh.indices[i + 2], 0));
    }
    if (tris.empty())
        return nullptr;
    JPH::MeshShapeSettings s(std::move(verts), std::move(tris));
    auto r = s.Create();
    if (!r.IsValid()) {
        redline::log::warn("Boat walk mesh for " + slug + ": " + std::string(r.GetError().c_str()));
        return nullptr;
    }
    return r.Get();
}

} // namespace

void BoatSystem::prepareWalks(const glm::vec3& p)
{
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        const BoatDesign& d = design(b);
        const float range = kWalkRange + 0.5f * d.hull.length;
        const glm::vec3 off = b.current.position - p;
        const float dist2 = glm::dot(off, off);
        if (!b.walk.IsInvalid()) {
            if (dist2 > (range + 15.0f) * (range + 15.0f) || b.sunk)
                dropWalk(b);
            continue;
        }
        if (d.pack.empty() || b.sunk || dist2 > range * range)
            continue;
        auto it = m_walkShapes.find(b.model);
        if (it == m_walkShapes.end()) {
            const BoatPackInfo* info = boatPackInfo(d.pack);
            if (!info)
                continue;
            const std::string slug = d.pack;
            const glm::vec3 toHull = info->packToHull(d.keel);
            it = m_walkShapes.emplace(b.model, std::async(std::launch::async, [slug, toHull] { return buildWalkShape(slug, toHull); }).share())
                     .first;
        }
        if (it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            continue;
        JPH::RefConst<JPH::Shape> shape = it->second.get();
        if (!shape)
            continue;
        JPH::BodyCreationSettings s(shape, toJolt(b.current.position), toJolt(b.current.rotation), JPH::EMotionType::Kinematic,
                                    redline::physics::Layers::PeopleOnly);
        s.mFriction = 0.9f;
        b.walk = m_physics.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
        placeWalk(b);
    }
}

void BoatSystem::placeWalk(Boat& b)
{
    if (b.walk.IsInvalid())
        return;
    // Where the boat is, moving as it moves (the point velocity of the boat at the mesh's centre of mass),
    // so whoever stands on it is carried: the step integrates it ahead, and the next one sets it back on.
    JPH::BodyInterface& bi = m_physics.bodies();
    bi.SetPositionAndRotation(b.walk, toJolt(b.current.position), toJolt(b.current.rotation), JPH::EActivation::Activate);
    const JPH::RVec3 com = bi.GetCenterOfMassPosition(b.walk);
    bi.SetLinearAndAngularVelocity(b.walk, bi.GetPointVelocity(b.body, com), toJolt(b.angularVelocity));
}

void BoatSystem::dropWalk(Boat& b)
{
    if (b.walk.IsInvalid())
        return;
    m_physics.removeAndDestroy(b.walk);
    b.walk = JPH::BodyID();
}

bool BoatSystem::walkInside(const Boat& b, const glm::vec3& p, float margin) const
{
    if (b.walk.IsInvalid())
        return false;
    const BoatDesign& d = design(b);
    const BoatPackInfo* info = boatPackInfo(d.pack);
    if (!info)
        return false;
    const glm::vec3 local = glm::inverse(b.current.rotation) * (p - b.current.position) - info->packToHull(d.keel);
    return local.x > info->boundsLo.x - margin && local.x < info->boundsHi.x + margin && local.y > info->boundsLo.y - margin &&
           local.y < info->boundsHi.y + margin && local.z > info->boundsLo.z - margin && local.z < info->boundsHi.z + margin;
}

JPH::CollisionGroup BoatSystem::riderGroup(const Boat& b) const
{
    return JPH::CollisionGroup(m_groups, JPH::CollisionGroup::GroupID(b.id), 1);
}

size_t BoatSystem::walkCount() const
{
    size_t n = 0;
    for (const auto& b : m_boats)
        n += b->walk.IsInvalid() ? 0 : 1;
    return n;
}

} // namespace sandbox::water
