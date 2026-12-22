#include "underground/UndergroundSystem.h"

#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "valuables/LootSystem.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <istream>
#include <ostream>
#include <redline/Renderer.h>
#include <redline/physics/PhysicsWorld.h>
#include <sstream>

namespace sandbox::underground {

namespace {

constexpr float kLiveRadius = 70.0f; // sites come alive (doors solid, valuables out) within this
constexpr float kDropRadius = 110.0f;

float hash01(uint64_t v)
{
    v ^= v >> 33;
    v *= 0xff51afd7ed558ccdull;
    v ^= v >> 33;
    return float(v & 0xffffff) / float(0xffffff);
}

// Doors that keep the weather and the world out (as opposed to the blast door inside).
// (Not the hidden shelf, nor a speakeasy's own doors inside.)
bool outerDoor(const Door& d)
{
    return d.kind != DoorKind::Blast && d.kind != DoorKind::Shelf && !(d.kind == DoorKind::Hinged && d.look != 0);
}

// A pair of leaves worked together (the second follows the first).
bool paired(DoorKind k) { return k == DoorKind::CellarLeaf || k == DoorKind::Pavement; }

} // namespace

UndergroundSystem::UndergroundSystem(const World& world) : m_world(world) {}
UndergroundSystem::~UndergroundSystem() = default;

void UndergroundSystem::doorTransform(const Site& s, const Door& d, float open, glm::mat3& rotation, glm::vec3& position)
{
    const float W = glm::length(d.across), H = glm::length(d.up);
    const glm::vec3 X = d.across / W, Y = d.up / H, Z = glm::cross(X, Y);
    const glm::quat swing = glm::angleAxis(d.openAngle * std::clamp(open, 0.0f, 1.0f), Y);
    rotation = s.rotation() * glm::mat3_cast(swing) * glm::mat3(X, Y, Z);
    position = s.toWorld(d.hinge);
}

UndergroundSystem::Saved& UndergroundSystem::saved(const Site& s)
{
    Saved& v = m_saved[s.id];
    if (v.door.size() != s.doors.size()) {
        v.door.assign(s.doors.size(), -1);
        v.unlocked.assign(s.doors.size(), false);
    }
    return v;
}

UndergroundSystem::Live* UndergroundSystem::liveFor(const Site& s)
{
    for (Live& l : m_live)
        if (l.site == &s)
            return &l;
    return nullptr;
}

bool UndergroundSystem::doorWanted(const Live& l, int door) const
{
    auto it = m_saved.find(l.site->id);
    const int8_t v = it != m_saved.end() && size_t(door) < it->second.door.size() ? it->second.door[size_t(door)] : int8_t(-1);
    return v < 0 ? l.site->doors[size_t(door)].startsOpen : v > 0;
}

void UndergroundSystem::setDoor(const Site& s, int door, bool open)
{
    Saved& v = saved(s);
    if (size_t(door) < v.door.size())
        v.door[size_t(door)] = open ? 1 : 0;
    if (open && size_t(door) < v.unlocked.size())
        v.unlocked[size_t(door)] = true;
}

void UndergroundSystem::setGenerator(const Site& s, bool on) { saved(s).generator = on; }
void UndergroundSystem::setLantern(const Site& s, bool lit) { saved(s).lantern = lit; }

float UndergroundSystem::nearestGenerator(const glm::vec3& view, glm::vec3& at) const
{
    float best = 1e9f, power = 0.0f;
    for (const Live& l : m_live)
        if (l.power > 0.0f && l.site->hasGenerator()) {
            const glm::vec3 p = l.site->toWorld(l.site->generator) + glm::vec3(0.0f, 0.7f, 0.0f);
            if (glm::length(p - view) < best)
                best = glm::length(p - view), at = p, power = l.power;
        }
    return power;
}

void UndergroundSystem::settle(const Site& s)
{
    Live* l = liveFor(s);
    if (!l)
        return;
    for (size_t i = 0; i < s.doors.size(); ++i)
        l->open[i] = doorWanted(*l, int(i)) ? 1.0f : 0.0f;
    l->generator = saved(s).generator;
    l->power = l->generator ? 1.0f : 0.0f;
}

void UndergroundSystem::sync(Simulation& sim, Live& l, float dt)
{
    const Site& s = *l.site;
    Saved& sv = saved(s);
    auto& physics = sim.physics();
    for (size_t i = 0; i < s.doors.size(); ++i) {
        const Door& d = s.doors[i];
        const bool want = doorWanted(l, int(i));
        const float before = l.open[i];
        l.open[i] = want ? std::min(1.0f, l.open[i] + dt * d.speed) : std::max(0.0f, l.open[i] - dt * d.speed);
        if (d.kind == DoorKind::Blast && before == (want ? 0.0f : 1.0f) && l.open[i] != before)
            m_sounds.push_back({UgSound::BlastSwing, s.toWorld(d.hinge)});
        if (d.kind == DoorKind::Blast && !want && before > 0.0f && l.open[i] == 0.0f)
            m_sounds.push_back({UgSound::BlastSeal, s.toWorld(d.hinge)});
        if (d.kind != DoorKind::Blast && !want && before > 0.0f && l.open[i] == 0.0f)
            m_sounds.push_back({d.kind == DoorKind::Hatch ? UgSound::HatchShut : UgSound::DoorShut, s.toWorld(d.hinge)});
        // Shut: a solid slab where the leaf lies.
        const bool solid = !want && l.open[i] < 0.02f;
        if (solid && l.blockers[i].IsInvalid()) {
            glm::mat3 R;
            glm::vec3 hinge;
            doorTransform(s, d, 0.0f, R, hinge);
            const float W = glm::length(d.across), H = glm::length(d.up);
            const float t = std::max(d.thickness, 0.08f);
            const float sign = glm::dot(glm::cross(d.across / W, d.up / H), d.inward) >= 0.0f ? 1.0f : -1.0f;
            const glm::vec3 centre = hinge + R * glm::vec3(W * 0.5f, H * 0.5f, sign * t * 0.5f);
            JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3(W * 0.5f, H * 0.5f, t * 0.5f), 0.02f);
            l.blockers[i] = physics.addStatic(shape, centre, glm::quat_cast(R));
        } else if (!solid && !l.blockers[i].IsInvalid()) {
            physics.removeAndDestroy(l.blockers[i]);
            l.blockers[i] = {};
        }
    }
    l.unlocked = sv.unlocked;
    l.lantern = sv.lantern;
    // The generator: the tubes stutter on over a couple of seconds, and die with it.
    if (sv.generator != l.generator)
        l.generator = sv.generator;
    l.power = l.generator ? std::min(1.0f, l.power + dt * 0.45f) : std::max(0.0f, l.power - dt * 2.5f);
    // The valuables: put out while you're near, unless already taken.
    if (m_loot) {
        if (l.lootIds.size() != s.loot.size())
            l.lootIds.assign(s.loot.size(), 0);
        for (size_t i = 0; i < s.loot.size(); ++i) {
            const std::string key = "ug:" + std::to_string(s.id) + ":" + std::to_string(i);
            if (l.lootIds[i] != 0) {
                if (!m_loot->item(l.lootIds[i]))
                    l.lootIds[i] = 0; // taken (or knocked off and gone)
                continue;
            }
            if (m_loot->wasTaken(key))
                continue;
            valuables::Pose pose;
            pose.position = s.toWorld(s.loot[i].at) + glm::vec3(0.0f, 0.01f, 0.0f);
            pose.rotation = glm::angleAxis(s.loot[i].yaw + float(s.turn) * 1.5707963f, glm::vec3(0, 1, 0));
            const uint32_t id = m_loot->spawn(s.loot[i].kind, pose, s.name);
            if (id != 0) {
                m_loot->setKey(id, key);
                l.lootIds[i] = id;
            } else {
                l.lootIds[i] = 0;
            }
        }
    }
}

void UndergroundSystem::update(Simulation& sim, const UndergroundInput& in, float dt)
{
    m_time += dt;
    m_messageAge += dt;
    const Player& player = sim.player();
    const glm::vec3 feet = player.feet();
    // Which sites are near: bring new ones alive, let far ones go.
    m_scratch.clear();
    sitesNear(m_world, {feet.x, feet.z}, kLiveRadius, m_scratch);
    for (const Site* s : m_scratch)
        if (!liveFor(*s)) {
            Live l;
            l.site = s;
            l.open.assign(s->doors.size(), 0.0f);
            l.blockers.assign(s->doors.size(), JPH::BodyID());
            for (size_t i = 0; i < s->doors.size(); ++i)
                l.open[i] = 0.0f;
            m_live.push_back(std::move(l));
            Live& added = m_live.back();
            for (size_t i = 0; i < s->doors.size(); ++i)
                added.open[i] = doorWanted(added, int(i)) ? 1.0f : 0.0f;
            added.generator = saved(*s).generator;
            added.power = added.generator ? 1.0f : 0.0f;
        }
    for (size_t i = 0; i < m_live.size();) {
        const redline::Bounds b = m_live[i].site->worldExtent();
        const glm::vec2 q = glm::clamp(glm::vec2(feet.x, feet.z), glm::vec2(b.min.x, b.min.z), glm::vec2(b.max.x, b.max.z));
        if (glm::length(q - glm::vec2(feet.x, feet.z)) > kDropRadius) {
            Live& l = m_live[i];
            for (JPH::BodyID& id : l.blockers)
                if (!id.IsInvalid())
                    sim.physics().removeAndDestroy(id);
            if (m_loot)
                for (uint32_t id : l.lootIds)
                    if (id != 0 && m_loot->item(id))
                        m_loot->remove(id);
            m_live.erase(m_live.begin() + long(i));
        } else {
            ++i;
        }
    }

    // Where the player is.
    const glm::vec3 chest = feet + glm::vec3(0.0f, 0.9f, 0.0f);
    m_inside = nullptr;
    m_room = -1;
    for (const Live& l : m_live) {
        const int r = l.site->roomAt(chest, 0.05f);
        if (r >= 0) {
            m_inside = l.site;
            m_room = r;
            break;
        }
    }
    m_where = m_inside ? m_inside->name + ": " + m_inside->rooms[size_t(m_room)].name : std::string();

    // What E does here.
    m_prompt.clear();
    enum class Act { None, Doors, Door, Lantern, Generator, ClimbUp, ClimbDown } act = Act::None;
    Live* target = nullptr;
    int door = -1;
    float best = 1e9f;
    if (in.onFoot)
        for (Live& l : m_live) {
            const Site& s = *l.site;
            const bool insideThis = m_inside == &s;
            const glm::vec3 local = s.toLocal(feet);
            for (size_t i = 0; i < s.doors.size(); ++i) {
                const Door& d = s.doors[i];
                if (d.kind == DoorKind::Hatch)
                    continue; // worked from the ladder
                if (paired(d.kind) && i > 0 && s.doors[i - 1].kind == d.kind)
                    continue; // the pair goes together
                const glm::vec3 h = d.handle;
                const float dist = glm::length(glm::vec2(local.x - h.x, local.z - h.z));
                const float dy = local.y - h.y;
                // From outside, at the doors; from inside a cellar, the rope on the leaves reaches the vault.
                float reach = 1.8f;
                if (d.kind == DoorKind::CellarLeaf && insideThis)
                    reach = 5.5f;
                if (d.kind == DoorKind::Blast)
                    reach = 1.9f;
                if (d.kind == DoorKind::Pavement)
                    reach = insideThis ? 4.2f : 2.0f; // from the stair, the rope on the leaves
                const float dyMax = d.kind == DoorKind::CellarLeaf || d.kind == DoorKind::Pavement ? 3.2f : 1.6f;
                if (dist > reach || std::abs(dy) > dyMax)
                    continue;
                // Never shut a leaf onto yourself: not while standing under the cellar doors or in a doorway.
                const bool open = doorWanted(l, int(i));
                if (open && d.kind == DoorKind::CellarLeaf && local.z > -0.3f && local.z < 2.4f && std::abs(local.x) < 0.95f && local.y > -2.5f &&
                    local.y < 0.5f && insideThis && local.z < 2.45f)
                    continue;
                if (open && d.kind == DoorKind::Pavement) {
                    // Standing on the stair under the leaves, or on them.
                    const Door& o = s.doors[i + 1];
                    const glm::vec3 a = glm::min(glm::min(d.hinge, d.hinge + d.up + d.across), glm::min(o.hinge, o.hinge + o.up + o.across));
                    const glm::vec3 b = glm::max(glm::max(d.hinge, d.hinge + d.up + d.across), glm::max(o.hinge, o.hinge + o.up + o.across));
                    if (local.x > a.x - 0.35f && local.x < b.x + 0.35f && local.z > a.z - 0.35f && local.z < b.z + 0.35f && local.y > -3.5f &&
                        local.y < 0.6f)
                        continue;
                }
                if (open && (d.kind == DoorKind::Blast || d.kind == DoorKind::Hinged || d.kind == DoorKind::Shelf)) {
                    const glm::vec3 c = d.hinge + d.across * 0.5f;
                    if (glm::length(glm::vec2(local.x - c.x, local.z - c.z)) < 0.75f)
                        continue;
                }
                if (dist < best) {
                    best = dist;
                    act = paired(d.kind) ? Act::Doors : Act::Door;
                    target = &l;
                    door = int(i);
                }
            }
            if (insideThis && s.lantern != glm::vec3(0.0f)) {
                const float dist = glm::length(local - s.lantern);
                if (dist < 1.9f && dist < best) {
                    best = dist;
                    act = Act::Lantern;
                    target = &l;
                }
            }
            if (insideThis && s.hasGenerator()) {
                const float dist = glm::length(glm::vec2(local.x - s.generator.x, local.z - s.generator.z));
                if (dist < 2.2f && dist < best) {
                    best = dist;
                    act = Act::Generator;
                    target = &l;
                }
            }
            for (size_t k = 0; k < s.ladders.size(); ++k) {
                const Ladder& lad = s.ladders[k];
                const float down = glm::length(local - lad.bottom);
                const float up = glm::length(glm::vec2(local.x - lad.top.x, local.z - lad.top.z));
                if (down < 1.3f && down < best) {
                    best = down;
                    act = Act::ClimbUp;
                    target = &l;
                    door = int(k);
                }
                if (up < 1.4f && std::abs(local.y - lad.top.y) < 1.5f && up < best) {
                    best = up;
                    act = Act::ClimbDown;
                    target = &l;
                    door = int(k);
                }
            }
        }
    if (target) {
        const Site& s = *target->site;
        switch (act) {
        case Act::Doors:
            if (s.doors[size_t(door)].kind == DoorKind::Pavement)
                m_prompt = doorWanted(*target, door) ? "E: Shut the sidewalk doors" : "E: Lift the sidewalk doors";
            else
                m_prompt = doorWanted(*target, door) ? "E: Pull the cellar doors shut" : "E: Open the cellar doors";
            break;
        case Act::Door:
            if (s.doors[size_t(door)].kind == DoorKind::Shelf)
                m_prompt = doorWanted(*target, door) ? "E: Swing the shelf back" : "E: Pull on the shelf unit";
            else if (s.doors[size_t(door)].kind == DoorKind::Blast)
                m_prompt = doorWanted(*target, door) ? "E: Swing the blast door shut" : "E: Spin the wheel and open the blast door";
            else
                m_prompt = doorWanted(*target, door) ? "E: Shut the door" : "E: Open the door";
            break;
        case Act::Lantern: m_prompt = saved(s).lantern ? "E: Put the lantern out" : "E: Light the lantern"; break;
        case Act::Generator: m_prompt = saved(s).generator ? "E: Stop the generator" : "E: Start the generator"; break;
        case Act::ClimbUp: m_prompt = "E: Climb the ladder"; break;
        case Act::ClimbDown: {
            const Ladder& lad = s.ladders[size_t(door)];
            m_prompt = lad.hatch >= 0 && !saved(s).unlocked[size_t(lad.hatch)]
                           ? (s.kind == SiteKind::Speakeasy ? "E: Try the coal hole's lid" : "E: Try the hatch")
                           : "E: Climb down the ladder";
            break;
        }
        default: break;
        }
    }
    if (in.interact && target) {
        const Site& s = *target->site;
        Saved& sv = saved(s);
        auto say = [&](const std::string& m) {
            m_message = m;
            m_messageAge = 0.0f;
        };
        switch (act) {
        case Act::Doors:
        case Act::Door: {
            const bool open = !doorWanted(*target, door);
            const bool firstTime = !sv.unlocked[size_t(door)];
            const int last = act == Act::Doors ? door + 1 : door;
            for (int i = door; i <= last; ++i)
                setDoor(s, i, open);
            const Door& d = s.doors[size_t(door)];
            if (d.kind != DoorKind::Blast && open)
                m_sounds.push_back({UgSound::DoorOpen, s.toWorld(d.hinge)});
            if (act == Act::Doors && !open && m_inside == &s)
                say(d.kind == DoorKind::Pavement ? "The sidewalk doors drop shut over your head."
                                                 : "Shut in. Nothing the storm throws can reach you down here.");
            if (d.kind == DoorKind::Blast && !open && m_inside == &s && m_room >= 2)
                say("The blast door's dogged shut. Nobody's following you down here.");
            if (d.kind == DoorKind::Shelf && open && firstTime)
                say("The whole shelf swings out on hidden hinges. There's a passage behind it.");
            if (d.kind == DoorKind::Shelf && !open && m_inside == &s && m_room >= s.hiddenFrom)
                say("The shelf's back in place. Upstairs, nobody knows this room is here.");
            break;
        }
        case Act::Lantern:
            sv.lantern = !sv.lantern;
            if (sv.lantern)
                m_sounds.push_back({UgSound::Match, s.toWorld(s.lantern)});
            break;
        case Act::Generator:
            sv.generator = !sv.generator;
            m_sounds.push_back({sv.generator ? UgSound::GenStart : UgSound::GenStop, s.toWorld(s.generator)});
            if (sv.generator && s.kind == SiteKind::Bunker)
                say("The diesel catches. The tubes stutter on down the tunnel.");
            break;
        case Act::ClimbUp: {
            const Ladder& lad = s.ladders[size_t(door)];
            if (lad.hatch >= 0) {
                setDoor(s, lad.hatch, true);
                m_sounds.push_back({UgSound::HatchOpen, s.toWorld(s.doors[size_t(lad.hatch)].hinge)});
            }
            sim.player().teleport(s.toWorld(lad.top) + glm::vec3(0, 0.05f, 0), player.yaw());
            m_sounds.push_back({UgSound::Climb, s.toWorld(lad.top)});
            if (s.kind == SiteKind::Bunker)
                say("Out through the escape hatch, into the woods.");
            if (s.kind == SiteKind::Speakeasy)
                say("Up through a coal hole, a street away from the bar.");
            break;
        }
        case Act::ClimbDown: {
            const Ladder& lad = s.ladders[size_t(door)];
            if (lad.hatch >= 0 && !sv.unlocked[size_t(lad.hatch)]) {
                say(s.kind == SiteKind::Speakeasy ? "Bolted from below. It only opens from underneath."
                                                  : "Rusted shut from this side. It only opens from below.");
                break;
            }
            if (lad.hatch >= 0 && !doorWanted(*target, lad.hatch)) {
                setDoor(s, lad.hatch, true);
                m_sounds.push_back({UgSound::HatchOpen, s.toWorld(s.doors[size_t(lad.hatch)].hinge)});
            }
            sim.player().teleport(s.toWorld(lad.bottom) + glm::vec3(0, 0.05f, 0), player.yaw());
            m_sounds.push_back({UgSound::Climb, s.toWorld(lad.bottom)});
            break;
        }
        default: break;
        }
    }

    for (Live& l : m_live)
        sync(sim, l, dt);

    // Sealed in? Every door to the outside shut (or, past the bunker's blast door, that one and the hatch).
    m_sealed = false;
    m_concealed = false;
    if (m_inside) {
        const Live* l = liveFor(*m_inside);
        if (l) {
            bool outerShut = true;
            for (size_t i = 0; i < m_inside->doors.size(); ++i)
                if (outerDoor(m_inside->doors[i]) && l->open[i] > 0.02f)
                    outerShut = false;
            bool beyondBlast = false;
            if (m_inside->kind == SiteKind::Bunker && m_room >= 2) {
                beyondBlast = true;
                for (size_t i = 0; i < m_inside->doors.size(); ++i)
                    if ((m_inside->doors[i].kind == DoorKind::Blast || m_inside->doors[i].kind == DoorKind::Hatch) && l->open[i] > 0.02f)
                        beyondBlast = false;
            }
            m_sealed = outerShut || beyondBlast;
            // Hidden: shut in anywhere, or deep in the bunker with nobody watching the stairs.
            // Or behind a hidden door that's shut (the speakeasy's shelf).
            bool hidden = false;
            if (m_inside->secretDoor >= 0 && m_inside->hiddenFrom >= 0 && m_room >= m_inside->hiddenFrom)
                hidden = l->open[size_t(m_inside->secretDoor)] < 0.02f;
            m_concealed = m_sealed || hidden || (m_inside->kind == SiteKind::Bunker && m_room >= 3);
        }
    }
    // A manhole lid off in the road: drivers steer round the hole (and whoever's climbing out of it).
    std::vector<TrafficObstacle> hazards;
    for (const Live& l : m_live)
        if (l.site->kind == SiteKind::FreightTunnel)
            for (size_t i = 0; i < l.site->doors.size(); ++i) {
                const Door& d = l.site->doors[i];
                if (d.kind != DoorKind::Hatch || l.open[i] < 0.02f)
                    continue;
                const glm::vec3 c = l.site->toWorld(d.handle);
                TrafficObstacle o;
                o.position = {c.x, c.z};
                // Lined up with the road (the lid sits out along one of the junction's arms, so the
                // road runs from the junction's middle to it). Just the hole and the lid standing
                // up at its edge: a box across the whole road had cars in the other lane stopping too.
                const glm::vec2 run{c.x - l.site->origin.x, c.z - l.site->origin.z};
                if (glm::length(run) > 0.5f)
                    o.forward = glm::normalize(run);
                o.halfLength = 0.9f;
                o.halfWidth = 0.65f;
                o.stalled = true;
                hazards.push_back(o);
            }
    const bool any = !hazards.empty();
    if (any || m_hadHazards)
        sim.setRoadHazards(std::move(hazards));
    m_hadHazards = any;
}

void UndergroundSystem::shutdown(Simulation& sim)
{
    for (Live& l : m_live) {
        for (JPH::BodyID& id : l.blockers)
            if (!id.IsInvalid())
                sim.physics().removeAndDestroy(id);
        if (m_loot)
            for (uint32_t id : l.lootIds)
                if (id != 0 && m_loot->item(id))
                    m_loot->remove(id);
    }
    m_live.clear();
    m_inside = nullptr;
}

bool UndergroundSystem::underRoof(const glm::vec3& p) const
{
    for (const Live& l : m_live) {
        const Site& s = *l.site;
        const int r = s.roomAt(p, 0.05f);
        if (r < 0)
            continue;
        // The battery's headhouse has a roof over it and its stair; only the jammed elevator's shaft is open.
        if (s.kind == SiteKind::Battery)
            return s.rooms[size_t(r)].name != "the elevator shaft";
        // A room whose top reaches the ground is a well under a door or hatch: the sky shows.
        const redline::Bounds b = s.worldBox(s.rooms[size_t(r)].box);
        return b.max.y < s.origin.y - 0.1f;
    }
    return false;
}

void UndergroundSystem::lighting(const glm::vec3& view, float time, float daylight, size_t maxVolumes,
                                 std::vector<redline::IndoorVolume>& volumes, std::vector<redline::LocalLight>& lights) const
{
    // Across all the sites near, only the rooms nearest the eye get a volume (the freight tunnels'
    // junctions each have a few, and a bore left out down the line would be lit by the sky).
    float cutoff = 1e9f;
    {
        std::vector<float> all;
        for (const Live& l : m_live)
            for (const Room& rm : l.site->rooms) {
                const redline::Bounds b = l.site->worldBox(rm.box);
                all.push_back(glm::length(glm::clamp(view, b.min, b.max) - view));
            }
        const size_t room = maxVolumes > volumes.size() ? maxVolumes - volumes.size() : 0;
        if (all.size() > room && room > 0) {
            std::nth_element(all.begin(), all.begin() + long(room - 1), all.end());
            cutoff = all[room - 1];
        }
    }
    for (const Live& l : m_live) {
        const Site& s = *l.site;
        const redline::Bounds e = s.worldExtent();
        const glm::vec3 q = glm::clamp(view, e.min, e.max);
        if (glm::length(q - view) > 80.0f)
            continue;
        const bool cellar = s.kind == SiteKind::StormCellar;
        // A kerosene flame: a slow sway with a quick shiver.
        const float flick = 0.86f + 0.08f * std::sin(time * 7.3f + float(s.id & 31)) + 0.06f * std::sin(time * 17.9f + 1.3f);
        bool outerOpen = false;
        for (size_t i = 0; i < s.doors.size(); ++i)
            outerOpen = outerOpen || (outerDoor(s.doors[i]) && l.open[i] > 0.05f);
        // The rooms nearest the eye first: a bunker has more rooms than its share of volumes,
        // and a room left out would be lit by the sky.
        std::vector<std::pair<float, size_t>> order;
        for (size_t r = 0; r < s.rooms.size(); ++r) {
            const redline::Bounds b = s.worldBox(s.rooms[r].box);
            order.push_back({glm::length(glm::clamp(view, b.min, b.max) - view), r});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [distance, r] : order) {
            if (distance > cutoff)
                break;
            if (volumes.size() >= maxVolumes)
                break;
            redline::IndoorVolume v;
            v.box = s.worldBox(s.rooms[r].box);
            v.box.min -= glm::vec3(0.08f); // the shell's own faces lie on the box
            v.box.max += glm::vec3(0.08f);
            glm::vec3 light(0.0f);
            if (s.kind == SiteKind::Speakeasy) {
                // On the mains: warm bulbs in the cellars, amber in the speakeasy; the day down the
                // sidewalk stair and through the prism lights into the vault.
                const bool bar = s.hiddenFrom >= 0 && int(r) >= s.hiddenFrom && s.rooms[r].name == "the speakeasy";
                light = bar ? glm::vec3(1.0f, 0.62f, 0.34f) * 0.22f : glm::vec3(1.0f, 0.80f, 0.56f) * 0.5f;
                if (s.rooms[r].name == "the coal tunnel" || s.rooms[r].name == "the coal hole")
                    light *= 0.45f;
                if (r == 0 || r == 1)
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * ((outerOpen ? 0.3f : 0.0f) + (r == 1 ? 0.08f : 0.0f));
            } else if (s.kind == SiteKind::FreightTunnel) {
                // Bulbs on the mains every 13 m: dim and warm between them; the day down the shaft.
                light = glm::vec3(1.0f, 0.93f, 0.82f) * 0.42f; // tungsten, but not gold: the whitewash should read white
                if (s.rooms[r].name == "the shaft" && outerOpen)
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * 0.25f;
            } else if (s.kind == SiteKind::Battery) {
                // Abandoned: no power for fifty years. The day down the stair and the jammed
                // elevator shaft, the explorers' battery lanterns; black between.
                const std::string& n = s.rooms[r].name;
                light = glm::vec3(0.02f, 0.021f, 0.022f);
                if (n == "the headhouse")
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * (outerOpen ? 0.3f : 0.03f);
                else if (n == "the crew stair")
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * (outerOpen ? 0.06f : 0.0f);
                else if (n == "the elevator shaft")
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * 0.28f;
                else if (n == "the magazine")
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * 0.09f + glm::vec3(1.0f, 0.86f, 0.66f) * 0.05f;
                else if (n == "the ready room")
                    light += glm::vec3(1.0f, 0.70f, 0.42f) * 0.06f;
            } else if (cellar) {
                // Daylight down the steps while the doors are open; the lantern's glow when lit.
                const float day = outerOpen ? daylight * (r == 0 ? 0.45f : 0.1f) : 0.0f;
                light = glm::vec3(0.85f, 0.88f, 0.95f) * day + (l.lantern ? glm::vec3(1.0f, 0.66f, 0.36f) * 0.75f * flick : glm::vec3(0.0f));
            } else {
                // The tubes, or the red battery lamps' faint glow; daylight only at the top.
                light = glm::vec3(0.82f, 0.88f, 0.92f) * 0.85f * l.power + glm::vec3(0.02f, 0.002f, 0.002f);
                if (r == 0 && outerOpen)
                    light += glm::vec3(0.85f, 0.88f, 0.95f) * daylight * 0.35f;
            }
            v.light = glm::max(light, glm::vec3(0.006f));
            volumes.push_back(v);
        }
        for (const Lamp& lamp : s.lamps) {
            redline::LocalLight L;
            L.position = s.toWorld(lamp.at);
            if (glm::length(L.position - view) > 60.0f)
                continue;
            L.radius = lamp.radius;
            L.cosInner = -5.0f; // indoors only: lights the rooms, no halo, never the yard
            if (lamp.shaded) {
                L.direction = {0.0f, -1.0f, 0.0f};
                L.cosOuter = 0.05f; // to just above level: the shade's rim
                L.cosInner = 0.6f;
            }
            switch (lamp.kind) {
            case LightKind::Lantern:
                if (!l.lantern)
                    continue;
                L.color = glm::vec3(1.0f, 0.62f, 0.3f) * 10.0f * flick;
                break;
            case LightKind::Tube: {
                if (l.power <= 0.01f)
                    continue;
                // Starting up, each tube blinks on in its own time.
                const float own = hash01(s.id ^ uint64_t(&lamp - s.lamps.data()) * 7919ull);
                float on = l.power >= 0.999f ? 1.0f : 0.0f;
                if (l.power < 0.999f) {
                    const float t = l.power * 2.2f - own;
                    on = t > 0.6f ? 1.0f : t > 0.0f ? (std::sin(time * 41.0f + own * 20.0f) > 0.2f ? 0.8f : 0.08f) : 0.0f;
                }
                if (on <= 0.0f)
                    continue;
                L.lineHalf = s.dirToWorld(lamp.lineHalf);
                L.color = glm::vec3(0.88f, 0.94f, 1.0f) * 11.0f * on;
                break;
            }
            case LightKind::Emergency: L.color = glm::vec3(1.0f, 0.08f, 0.05f) * 0.55f; break;
            case LightKind::Bulb:
                if (s.kind == SiteKind::Battery) {
                    // The explorers' lights: the LED work lamp (cold, aimed down the hall), their
                    // battery lanterns (warm, weak).
                    if (lamp.shaded) {
                        L.direction = glm::normalize(s.dirToWorld({0.08f, -0.1f, -1.0f}));
                        L.cosOuter = 0.62f;
                        L.cosInner = 0.9f;
                        L.color = glm::vec3(0.92f, 0.96f, 1.0f) * 260.0f;
                    } else {
                        L.color = glm::vec3(1.0f, 0.86f, 0.62f) * 9.0f;
                    }
                    break;
                }
                // The freight tunnels' mains bulbs on whitewash: warm, but a cooler warm than a cellar's.
                L.color = (s.kind == SiteKind::FreightTunnel ? glm::vec3(1.0f, 0.85f, 0.66f) : glm::vec3(1.0f, 0.74f, 0.44f)) * 8.0f;
                break;
            case LightKind::Sconce: L.color = glm::vec3(1.0f, 0.60f, 0.30f) * 5.0f; break;
            case LightKind::Daylight:
                // The sky through an open shaft: straight down, cool, only as bright as the day.
                if (daylight < 0.02f)
                    continue;
                // Only for eyes below ground: seen from the apron, the beams' haze would hang in the
                // shaft as a row of bright spikes (from up there the sun lights the shaft anyway).
                if (view.y > s.toWorld({0.0f, -0.3f, 0.0f}).y)
                    continue;
                // The afternoon comes in at a slant: the bright slab lands on the floor south of the
                // shaft, over the elevator rails, the cradle and the standing water.
                L.direction = glm::normalize(s.dirToWorld({0.1f, -1.0f, -0.3f}));
                L.cosOuter = 0.88f;
                L.cosInner = 0.97f;
                L.color = glm::vec3(0.9f, 0.93f, 1.0f) * 95.0f * daylight;
                break;
            default: continue;
            }
            lights.push_back(L);
        }
    }
}

void UndergroundSystem::save(std::ostream& out) const
{
    for (const auto& [id, v] : m_saved) {
        std::ostringstream line;
        bool any = v.generator || v.lantern;
        line << "underground " << id << " g" << (v.generator ? 1 : 0) << " l" << (v.lantern ? 1 : 0);
        for (size_t i = 0; i < v.door.size(); ++i) {
            line << " d" << int(v.door[i]) << (v.unlocked[i] ? "u" : "");
            any = any || v.door[i] >= 0 || v.unlocked[i];
        }
        if (any)
            out << line.str() << "\n";
    }
}

bool UndergroundSystem::loadLine(const std::string& line)
{
    if (line.rfind("underground ", 0) != 0)
        return false;
    std::istringstream in(line.substr(12));
    uint64_t id = 0;
    in >> id;
    Saved v;
    std::string tok;
    while (in >> tok) {
        if (tok.size() < 2)
            continue;
        if (tok[0] == 'g')
            v.generator = tok[1] == '1';
        else if (tok[0] == 'l')
            v.lantern = tok[1] == '1';
        else if (tok[0] == 'd') {
            const bool u = tok.back() == 'u';
            v.door.push_back(int8_t(std::atoi(tok.substr(1, tok.size() - (u ? 2 : 1)).c_str())));
            v.unlocked.push_back(u);
        }
    }
    m_saved[id] = v;
    return true;
}

void UndergroundSystem::clear()
{
    m_saved.clear();
    for (Live& l : m_live) {
        l.generator = false;
        l.power = 0.0f;
        l.lantern = false;
    }
}

} // namespace sandbox::underground
