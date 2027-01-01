#include "interiors/InteriorSystem.h"

#include <cstdlib>
#include <ostream>
#include <sstream>
#include "interiors/Furnish.h"
#include "interiors/Business.h"
#include "interiors/LandmarkInteriors.h"

#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "places/PlaceDesign.h"
#include "places/Furniture.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <glm/gtc/quaternion.hpp>

using redline::Material;

namespace sandbox::interiors {

namespace {

constexpr float kExtInset = 0.32f; // the inside face of an outside wall (InteriorMeshes)
constexpr float kHalfWall = 0.06f;
constexpr float kOpenAngle = 1.66f; // about 95 degrees

int blockIndex(float coord, float origin, float pitch) { return int(std::floor((coord - origin) / pitch)); }

std::string clockText(float h)
{
    h = std::fmod(std::fmod(h, 24.0f) + 24.0f, 24.0f);
    int hh = int(h), mm = int(std::lround((h - float(hh)) * 60.0f));
    if (mm == 60)
        hh = (hh + 1) % 24, mm = 0;
    const int h12 = hh % 12 == 0 ? 12 : hh % 12;
    char buf[24];
    if (mm)
        std::snprintf(buf, sizeof buf, "%d:%02d %s", h12, mm, hh < 12 ? "AM" : "PM");
    else
        std::snprintf(buf, sizeof buf, "%d %s", h12, hh < 12 ? "AM" : "PM");
    return buf;
}

// Who may come through a door, and when (doors that work).
void setLock(DoorLeaf& leaf, const FloorPlan& p, const Door& d)
{
    using buildings::Use;
    const bool office = p.use == Use::Office || p.use == Use::OfficeTower;
    const bool hotel = p.use == Use::Hotel;
    auto unitKind = [&](int room) {
        const int u = p.rooms[size_t(room)].unit;
        return u >= 0 && size_t(u) < p.units.size() ? p.units[size_t(u)].kind : UnitKind::Flat;
    };
    switch (d.kind) {
    case DoorKind::Street: {
        const Room& in = p.rooms[size_t(d.a)];
        leaf.strength = 4; // a proper front door with a deadbolt
        if (in.kind == RoomKind::ShopFloor) {
            const Business b = businessFor(p, in.unit);
            businessHours(b, leaf.openFrom, leaf.openTo);
            leaf.strength = 3; // glass and an aluminium frame
            leaf.sign = businessName(p, in.unit) + ": closed, opens at " + clockText(leaf.openFrom);
        } else if (hotel) {
            leaf.openFrom = leaf.openTo = 0.0f; // the front desk never closes
        } else if (office) {
            leaf.openFrom = 7.0f, leaf.openTo = 20.0f;
            leaf.sign = "Building closed: opens at 7 AM";
        } else if (in.kind == RoomKind::Workshop || in.kind == RoomKind::Warehouse) {
            leaf.openFrom = 7.0f, leaf.openTo = 18.0f;
            leaf.sign = "Closed: opens at 7 AM";
        } else {
            leaf.openFrom = 6.0f, leaf.openTo = 23.0f; // residents' hours; after that it's the buzzer
            leaf.sign = "Locked: the buzzer's for residents";
        }
        break;
    }
    case DoorKind::Unit: {
        const int flatSide = d.b >= 0 ? d.b : d.a;
        switch (unitKind(flatSide)) {
        case UnitKind::Flat:
        case UnitKind::Loft:
            leaf.keyed = true;
            leaf.strength = 3;
            leaf.sign = "Locked";
            break;
        case UnitKind::HotelRoom:
            leaf.openFrom = leaf.openTo = -1.0f; // keycard only: always locked
            leaf.strength = 3;
            leaf.sign = "Locked: the reader wants a keycard";
            break;
        default: // office suites, workshops: working hours
            leaf.openFrom = 7.5f, leaf.openTo = 19.0f;
            leaf.strength = 3;
            leaf.sign = "Locked: closed for the day";
            break;
        }
        break;
    }
    case DoorKind::Rear:
        if (d.b < 0) { // the back door out to the yard or the alley
            leaf.keyed = true;
            leaf.strength = 2; // a wood door and a hook-and-eye as often as not
            leaf.sign = "Locked";
        }
        break; // a flat's own back porch door: never locked
    default:
        break;
    }
    // I11b: closed-down shops, empty flats and burnt-out buildings stay shut
    // (a derelict building's doors are old and give easily; burnt ones are boarded).
    const int room = d.b >= 0 && d.kind == DoorKind::Unit ? d.b : d.a;
    const int unit = room >= 0 ? p.rooms[size_t(room)].unit : -1;
    const Condition c = unitCondition(p, unit);
    if (c.burnt || c.vacant) {
        leaf.keyed = false;
        leaf.openFrom = leaf.openTo = -1.0f;
        leaf.strength = c.burnt ? 5 : c.upkeep == Upkeep::Derelict ? 1 : leaf.strength;
        const bool shop = unit >= 0 && size_t(unit) < p.units.size() && p.units[size_t(unit)].kind == UnitKind::Shop;
        leaf.sign = c.burnt ? "Boarded up: fire damage, keep out" : shop ? "Closed down: space for lease" : "Empty: nobody's home";
    }
}

} // namespace

glm::mat3 DoorLeaf::rotation() const
{
    const float a = open * kOpenAngle;
    const glm::vec3 x = along * std::cos(a) + into * std::sin(a);
    const glm::vec3 z = into * std::cos(a) - along * std::sin(a);
    return glm::mat3(x, glm::vec3(0, 1, 0), z);
}

InteriorSystem::InteriorSystem(const World& world) : m_world(world) {}

InteriorSystem::~InteriorSystem()
{
    dropBodies();
    if (m_job.valid())
        m_job.wait();
}

namespace {

// The spots for people in one building, placed in the world, and its homes (I10b).
void addPeoplePlaces(InteriorSystem::PeoplePlaces& out, const PlacedPlan& pp, const std::vector<Piece>& pieces,
                     int building)
{
    const FloorPlan& p = pp.plan;
    const Frame& fr = pp.frame;
    const size_t first = out.spots.size();
    for (const Spot& s : planSpots(p, pieces)) {
        const Condition cond = unitCondition(p, s.unit);
        if (cond.vacant || cond.burnt)
            continue; // closed down: no staff, no customers, nobody home
        InteriorSystem::PlacedSpot ps;
        ps.spot = s;
        ps.feet = fr.P(s.at.x, s.at.y, p.floorY(s.floor) + (s.kind == Spot::Kind::Bed ? s.seat : 0.0f));
        const glm::vec3 f = fr.dir(s.face.x, s.face.y);
        ps.yaw = std::atan2(f.x, f.z);
        ps.building = building;
        ps.piece = fr.P(s.piece.x, s.piece.y, p.floorY(s.floor) + (s.kind == Spot::Kind::Bed ? s.seat : 0.0f));
        if (s.customer) {
            const Business b = businessFor(p, s.unit);
            businessHours(b, ps.open, ps.close);
            ps.place = businessName(p, s.unit);
            ps.business = int(b);
        }
        if (s.workPost() && s.kind == Spot::Kind::Counter) {
            if (s.unit >= 0 && p.units[size_t(s.unit)].kind == UnitKind::Shop) {
                const Business b = businessFor(p, s.unit);
                businessHours(b, ps.open, ps.close);
                ps.place = businessName(p, s.unit);
            } else if (s.unit < 0) {
                ps.open = 7.0f; // the lobby's front desk
                ps.close = 21.0f;
                ps.place = "the front desk";
            }
        }
        if (s.workPost())
            out.posts.push_back(int(out.spots.size()));
        out.spots.push_back(ps);
    }
    out.buildings.push_back(pp.lotSeed);
    for (const Unit& u : p.units) {
        if (u.kind != UnitKind::Flat && u.kind != UnitKind::Loft)
            continue;
        if (unitCondition(p, u.id).vacant || p.condition.burnt)
            continue; // nobody's home to lease
        HomeSlot h;
        h.building = building;
        h.unit = u.id;
        h.bedrooms = u.bedrooms;
        for (size_t i = first; i < out.spots.size(); ++i)
            if (out.spots[i].spot.unit == u.id && out.spots[i].spot.kind == Spot::Kind::Bed)
                ++h.beds;
        out.homes.push_back(h);
        out.unitLabels.push_back(u.label);
    }
}

} // namespace

std::shared_ptr<const InteriorSystem::BlockContents> InteriorSystem::buildBlock(const World& w, int bx, int bz)
{
    auto out = std::make_shared<BlockContents>();
    out->people.bx = bx;
    out->people.bz = bz;
    // Every fitting gets a key, so whatever breaks one can say which (I10a).
    auto keyed = [bx, bz](std::shared_ptr<BlockContents>& c) {
        c->furnitureKeys.resize(c->furniture.size());
        for (size_t i = 0; i < c->furniture.size(); ++i)
            c->furnitureKeys[i] = hashOf(0xF0F17ull, uint64_t(int64_t(bx)), uint64_t(int64_t(bz)), uint64_t(i));
        for (size_t i = 0; i < c->fixtures.size(); ++i)
            c->fixtures[i].key = hashOf(0xF17C5ull, uint64_t(int64_t(bx)), uint64_t(int64_t(bz)), uint64_t(i));
        return std::shared_ptr<const BlockContents>(c);
    };
    BlockContents& bc = *out;
    const int n = w.blocksPerSide();
    const float kerb = w.settings().kerbHeight;
    // The landmarks' rooms (I8): Wheelie's Tower's floors, Marina Pity's penthouse.
    const LandmarkDressing lm = landmarkDressing(w, bx, bz);
    bc.furniture.insert(bc.furniture.end(), lm.furniture.begin(), lm.furniture.end());
    for (const LandmarkKit& k : lm.kit)
        bc.fixtures.push_back({k.kit, k.basis, k.position});
    for (const LandmarkProp& lp : lm.props) {
        PropInstance inst{lp.prop, lp.basis, lp.position};
        inst.key = lp.key;
        inst.value = lp.value;
        inst.count = lp.count;
        bc.props.push_back(inst);
    }
    if (bx < 0 || bz < 0 || bx >= n || bz >= n || w.blockKind(bx, bz) != BlockKind::Urban)
        return keyed(out);
    const BlockPlan block = w.planBlock(bx, bz);
        for (const Lot& lot : block.lots) {
            Building b;
            if (!planForLot(block, lot, kerb, b.pp))
                continue;
            b.firstDoor = bc.doors.size();
            const FloorPlan& p = b.pp.plan;
            const Frame& fr = b.pp.frame;
            for (size_t di = 0; di < p.doors.size(); ++di) {
                const Door& d = p.doors[di];
                if (d.kind != DoorKind::Street && d.kind != DoorKind::Unit && d.kind != DoorKind::Rear)
                    continue;
                DoorLeaf leaf;
                leaf.kind = d.kind;
                leaf.outer = d.b < 0;
                leaf.look = hashOf(lot.seed, 0xD00, di);
                leaf.width = d.width() - 0.02f;
                leaf.height = d.height - 0.01f;
                // Which way it swings: into room b (a flat off the stair, the porch off the
                // kitchen), or into the building (room a) for an outside door.
                const int toward = d.b >= 0 ? d.b : d.a;
                const glm::vec2 c = p.rooms[size_t(toward)].r.centre();
                const float sgn = d.alongU ? (c.y > d.line ? 1.0f : -1.0f) : (c.x > d.line ? 1.0f : -1.0f);
                // The leaf sits at the wall's face on the side it swings to.
                float face;
                if (d.b < 0) {
                    const float len = d.alongU ? p.shell.D : p.shell.W;
                    face = d.line < 0.5f ? kExtInset : len - kExtInset;
                    face -= sgn * 0.045f;
                } else {
                    face = d.line + sgn * (kHalfWall - 0.025f);
                }
                const float y = p.floorY(d.floor) + 0.005f;
                if (d.alongU) {
                    leaf.hinge = fr.P(d.t0 + 0.01f, face, y);
                    leaf.along = fr.dir(1.0f, 0.0f);
                    leaf.into = fr.dir(0.0f, sgn);
                } else {
                    leaf.hinge = fr.P(face, d.t0 + 0.01f, y);
                    leaf.along = fr.dir(0.0f, 1.0f);
                    leaf.into = fr.dir(sgn, 0.0f);
                }
                setLock(leaf, p, d);
                bc.doors.push_back(leaf);
            }
            b.doorCount = bc.doors.size() - b.firstDoor;
            const std::vector<Piece> pieces = furnishPlan(p, lot.seed);
            for (const Piece& pc : pieces) {
                if (pc.fixture != Fixture::None)
                    continue;
                const glm::vec3 w = fr.dir(pc.front().x, pc.front().y);
                bc.furniture.push_back({pc.shown(), fr.P(pc.at.x, pc.at.y, p.floorY(pc.floor)), std::atan2(w.x, w.z)});
            }
            const glm::vec3 du = fr.dir(1.0f, 0.0f), dv = fr.dir(0.0f, 1.0f);
            const std::vector<KitPart> kit = buildingKit(p, pieces);
            for (const KitPart& kp : kit)
                bc.fixtures.push_back({kp.kit, kitMatrix(kp, du, dv), fr.P(kp.at.x, kp.at.y, p.floorY(kp.floor) + kp.y)});
            addPeoplePlaces(bc.people, b.pp, pieces, int(bc.near.size()));
            const std::vector<PropPart> props = dressPlan(p, pieces, kit);
            for (size_t i = 0; i < props.size(); ++i) {
                const PropPart& pr = props[i];
                PropInstance inst{pr.prop, propMatrix(pr, du, dv), fr.P(pr.at.x, pr.at.y, p.floorY(pr.floor) + pr.y)};
                inst.key = hashOf(lot.seed, 0x7A4E, uint64_t(i), uint64_t(pr.prop));
                if (propLoot(pr.prop) != Loot::None) {
                    const int unit = pr.room >= 0 ? p.rooms[size_t(pr.room)].unit : -1;
                    const float w = householdFor(p, unit).wealth;
                    Random r(inst.key);
                    const float luck = r.range(0.5f, 1.5f);
                    switch (propLoot(pr.prop)) {
                    case Loot::Cash: inst.value = int((120.0f + 900.0f * w) * luck); break;
                    case Loot::Wallet: inst.value = int((15.0f + 160.0f * w) * luck); break;
                    case Loot::Phone: inst.value = int((40.0f + 160.0f * w) * luck); break;
                    case Loot::Watch: inst.value = int((60.0f + 700.0f * w * w) * luck); break;
                    case Loot::Jewelry: inst.value = int((150.0f + 2200.0f * w * w) * luck); break;
                    case Loot::Pills: inst.count = r.range(1, 3); break;
                    case Loot::Beer: inst.count = r.range(1, 3); break;
                    default: break;
                    }
                }
                bc.props.push_back(inst);
            }
            b.portals = std::make_shared<const PortalGraph>(portalGraph(b.pp));
            bc.near.push_back(std::move(b));
        }
    return keyed(out);
}

void InteriorSystem::gather(int cbx, int cbz)
{
    // The 3 x 3 blocks round the player: from the cache, or built (in the
    // background in the game, where furnishing a block would stutter a frame).
    for (int bz = cbz - 1; bz <= cbz + 1; ++bz)
        for (int bx = cbx - 1; bx <= cbx + 1; ++bx) {
            const auto key = std::make_pair(bx, bz);
            if (m_cache.count(key) || (m_job.valid() && m_jobBlock == key))
                continue;
            if (!m_background || (bx == cbx && bz == cbz)) { // the block you're in: now (a teleport)
                m_cache[key] = buildBlock(m_world, bx, bz);
                continue;
            }
            if (std::find(m_pending.begin(), m_pending.end(), key) == m_pending.end())
                m_pending.push_back(key);
        }
    // Nearest first.
    std::sort(m_pending.begin(), m_pending.end(), [&](const auto& a, const auto& b) {
        return std::max(std::abs(a.first - cbx), std::abs(a.second - cbz)) < std::max(std::abs(b.first - cbx), std::abs(b.second - cbz));
    });
    startJob();
    assemble();
}

void InteriorSystem::startJob()
{
    if (m_job.valid() || m_pending.empty())
        return;
    m_jobBlock = m_pending.front();
    m_pending.erase(m_pending.begin());
    const World* world = &m_world;
    const auto key = m_jobBlock;
    m_job = std::async(std::launch::async, [world, key] { return buildBlock(*world, key.first, key.second); });
}

void InteriorSystem::pollJob()
{
    if (!m_job.valid() || m_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    m_cache[m_jobBlock] = m_job.get();
    // Drop blocks long behind (keep about two rings' worth).
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        if (std::max(std::abs(it->first.first - m_bx), std::abs(it->first.second - m_bz)) > 3)
            it = m_cache.erase(it);
        else
            ++it;
    }
    // Pending ones that are no longer near: forget them.
    m_pending.erase(std::remove_if(m_pending.begin(), m_pending.end(),
                                   [&](const auto& k) { return std::max(std::abs(k.first - m_bx), std::abs(k.second - m_bz)) > 1; }),
                    m_pending.end());
    startJob();
    assemble();
}

void InteriorSystem::assemble()
{
    // Doors keep how open they were.
    struct Was {
        float open, target;
        int kicks;
    };
    std::map<uint64_t, Was> was;
    for (const DoorLeaf& d : m_doors)
        was[d.look] = {d.open, d.target, d.kicks};
    const PlacedPlan* in = inside();
    const uint64_t inSeed = in ? in->lotSeed : 0;
    m_near.clear();
    m_outViews.clear(); // (worked out again by see())
    m_doors.clear();
    m_furniture.clear();
    m_furnitureKeys.clear();
    m_furnitureBasis.clear();
    m_fixtures.clear();
    m_props.clear();
    m_inside = -1;
    m_viewBuilding = -1;
    for (int bz = m_bz - 1; bz <= m_bz + 1; ++bz)
        for (int bx = m_bx - 1; bx <= m_bx + 1; ++bx) {
            const auto it = m_cache.find({bx, bz});
            if (it == m_cache.end())
                continue;
            const BlockContents& c = *it->second;
            const size_t doorBase = m_doors.size();
            for (Building b : c.near) {
                b.firstDoor += doorBase;
                if (inSeed && b.pp.lotSeed == inSeed)
                    m_inside = int(m_near.size());
                m_near.push_back(std::move(b));
            }
            for (DoorLeaf d : c.doors) {
                const auto w = was.find(d.look);
                if (w != was.end()) {
                    d.open = w->second.open;
                    d.target = w->second.target;
                    d.kicks = w->second.kicks;
                }
                d.broken = m_broken.count(d.look) > 0;
                m_doors.push_back(d);
            }
            for (size_t i = 0; i < c.furniture.size(); ++i) {
                const uint64_t key = c.furnitureKeys[i];
                if (m_brokenPieces.count(key))
                    continue;
                Fitting f = c.furniture[i];
                const float cy = std::cos(f.yaw), sy = std::sin(f.yaw);
                glm::mat3 basis(glm::vec3(cy, 0, -sy), glm::vec3(0, 1, 0), glm::vec3(sy, 0, cy));
                if (const auto m = m_moved.find(key); m != m_moved.end()) {
                    basis = m->second.basis;
                    f.position = m->second.position;
                }
                m_furniture.push_back(f);
                m_furnitureKeys.push_back(key);
                m_furnitureBasis.push_back(basis);
            }
            for (KitInstance k : c.fixtures) {
                if (m_brokenPieces.count(k.key))
                    continue;
                if (const auto m = m_moved.find(k.key); m != m_moved.end())
                    k.basis = m->second.basis, k.position = m->second.position;
                m_fixtures.push_back(k);
            }
            for (PropInstance p : c.props) {
                if (m_taken.count(p.key) || m_brokenPieces.count(p.key))
                    continue;
                if (const auto m = m_moved.find(p.key); m != m_moved.end())
                    p.basis = m->second.basis, p.position = m->second.position;
                m_props.push_back(p);
            }
        }
    std::vector<const PlacedPlan*> plans;
    for (const Building& b : m_near)
        plans.push_back(&b.pp);
    m_lifts.sync(plans);
}

void InteriorSystem::update(const glm::vec3& feet, float dt, const std::vector<glm::vec3>* people)
{
    const World& w = m_world;
    const int bx = blockIndex(feet.x, w.origin().x, w.pitch()), bz = blockIndex(feet.z, w.origin().y, w.pitch());
    if (bx != m_bx || bz != m_bz) {
        m_bx = bx;
        m_bz = bz;
        gather(bx, bz);
    }
    pollJob();
    // Where the player is.
    m_inside = m_floor = m_room = -1;
    for (size_t i = 0; i < m_near.size() && m_inside < 0; ++i) {
        const PlacedPlan& pp = m_near[i].pp;
        const glm::vec2 q = pp.frame.toPlan({feet.x, feet.z});
        if (q.x < 0.0f || q.y < 0.0f || q.x > pp.plan.shell.W || q.y > pp.plan.shell.D)
            continue;
        const float y = feet.y - pp.frame.baseY;
        for (int f = 0; f < pp.plan.floors; ++f)
            if (y > pp.plan.floorY(f) - 0.6f && y < pp.plan.floorY(f) + pp.plan.storeyHeight(f) - 0.6f) {
                m_inside = int(i);
                m_floor = f;
                m_room = pp.plan.roomAt(f, q);
                break;
            }
    }
    // Doors: open for anyone close on either side, shut again behind them.
    auto near = [&](const DoorLeaf& d, const glm::vec3& at) {
        const glm::vec3 c = d.hinge + d.along * (d.width * 0.5f);
        const glm::vec3 to = at - c;
        return std::abs(to.y) < 1.4f && to.x * to.x + to.z * to.z < kOpenRange * kOpenRange;
    };
    updateLocks();
    for (DoorLeaf& d : m_doors) {
        // A locked door still opens from inside: the thumb-turn on the deadbolt.
        const bool insideSide = glm::dot(feet - d.hinge, d.into) > 0.0f;
        bool open = near(d, feet) && (!d.locked || insideSide);
        if (!open && people && !d.locked)
            for (const glm::vec3& p : *people)
                if (near(d, p)) {
                    open = true;
                    break;
                }
        // A kicked-in door hangs off its splintered frame: it never shuts again.
        d.target = open ? 1.0f : d.broken ? 0.18f : 0.0f;
        // Swing at a person's pace (about 0.6 s), a little slower shutting (a door closer).
        const float rate = d.target > d.open ? 1.8f : 1.1f;
        d.open += std::clamp(d.target - d.open, -rate * dt, rate * dt);
    }
    updateBodies(feet, dt);
    updatePieceBodies(feet);
}

void InteriorSystem::updateLocks()
{
    for (DoorLeaf& d : m_doors) {
        if (d.broken) {
            d.locked = false;
        } else if (d.keyed) {
            // Locked overnight; by day whenever nobody's in, which changes every few hours.
            const bool night = !withinHours(m_hour, 7.0f, 22.5f);
            const int shift = int(std::floor(m_hour / 3.0f));
            const bool out = hashOf(d.look, 0x10C, uint64_t(shift)) % 100 < 45;
            d.locked = night || out;
        } else if (d.openFrom < 0.0f) {
            d.locked = true;
        } else {
            d.locked = !withinHours(m_hour, d.openFrom, d.openTo);
        }
    }
}

void InteriorSystem::setPhysics(redline::physics::PhysicsWorld* physics)
{
    dropBodies();
    m_physics = physics;
    m_lifts.setPhysics(physics);
}

void InteriorSystem::dropBodies()
{
    if (m_physics) {
        for (const auto& b : m_bodies)
            m_physics->removeAndDestroy(JPH::BodyID(b.second));
        for (const auto& b : m_pieceBodies)
            m_physics->removeAndDestroy(JPH::BodyID(b.second));
    }
    m_bodies.clear();
    m_pieceBodies.clear();
}

// ---- Pieces (I10a) ----

std::vector<InteriorPiece> InteriorSystem::pieces() const
{
    std::vector<InteriorPiece> out;
    out.reserve(m_furniture.size() + m_fixtures.size() + m_props.size());
    for (size_t i = 0; i < m_furniture.size(); ++i) {
        const Fitting& f = m_furniture[i];
        const glm::vec3 sz = furnitureSize(f.model);
        InteriorPiece p;
        p.key = m_furnitureKeys[i];
        p.source = InteriorPiece::Source::Furniture;
        p.basis = m_furnitureBasis[i];
        p.half = sz * 0.5f;
        p.centre = f.position + p.basis[1] * p.half.y;
        p.kind = furnitureInfo(f.model).name;
        p.material = furnitureMaterial(f.model);
        p.mass = furnitureMass(f.model);
        p.solid = sz.y > 0.3f && f.model != FurnitureId::CeilingLamp && f.model != FurnitureId::Chandelier &&
                  f.model != FurnitureId::PendantLamp && f.model != FurnitureId::FluorescentLight;
        out.push_back(p);
    }
    for (const KitInstance& k : m_fixtures) {
        const glm::vec3 sz = kitSize(k.kit);
        InteriorPiece p;
        p.key = k.key;
        p.source = InteriorPiece::Source::Fixture;
        // kitMatrix scales x/y for a narrower set: keep the axes unit, the scale in the half extents.
        const float sx = glm::length(k.basis[0]), sy = glm::length(k.basis[1]);
        p.basis = glm::mat3(k.basis[0] / std::max(sx, 1e-4f), k.basis[1] / std::max(sy, 1e-4f), glm::normalize(k.basis[2]));
        p.half = glm::vec3(sz.x * sx, sz.y * sy, sz.z) * 0.5f;
        p.centre = k.position + p.basis[1] * p.half.y;
        p.kind = kitNodeName(k.kit);
        p.material = kitMaterial(k.kit);
        p.mass = kitMass(k.kit);
        p.solid = false; // the fitting it belongs to is solid in the building's own collision
        out.push_back(p);
    }
    for (const PropInstance& pr : m_props) {
        const glm::vec3 sz = propSize(pr.prop);
        InteriorPiece p;
        p.key = pr.key;
        p.source = InteriorPiece::Source::Prop;
        p.basis = pr.basis;
        p.half = sz * 0.5f;
        p.centre = pr.position + p.basis[1] * p.half.y;
        p.kind = propName(pr.prop);
        p.material = propMaterial(pr.prop);
        p.mass = propMass(pr.prop);
        p.solid = propSolid(pr.prop);
        out.push_back(p);
    }
    return out;
}

void InteriorSystem::markBroken(uint64_t key)
{
    if (!m_brokenPieces.insert(key).second)
        return;
    if (const auto b = m_pieceBodies.find(key); b != m_pieceBodies.end()) {
        if (m_physics)
            m_physics->removeAndDestroy(JPH::BodyID(b->second));
        m_pieceBodies.erase(b);
    }
    if (!m_cache.empty())
        assemble();
}

void InteriorSystem::setPieceTransform(uint64_t key, const glm::mat3& basis, const glm::vec3& position)
{
    m_moved[key] = {basis, position};
    if (const auto b = m_pieceBodies.find(key); b != m_pieceBodies.end()) {
        if (m_physics)
            m_physics->removeAndDestroy(JPH::BodyID(b->second)); // made again where it lies
        m_pieceBodies.erase(b);
    }
    if (!m_cache.empty())
        assemble();
}

std::vector<std::shared_ptr<const InteriorSystem::PeoplePlaces>> InteriorSystem::peoplePlaces() const
{
    std::vector<std::shared_ptr<const PeoplePlaces>> out;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const auto it = m_cache.find({m_bx + dx, m_bz + dz});
            if (it == m_cache.end() || !it->second)
                continue;
            auto alias = std::shared_ptr<const PeoplePlaces>(it->second, &it->second->people);
            if (dx == 0 && dz == 0)
                out.insert(out.begin(), alias);
            else
                out.push_back(alias);
        }
    return out;
}

InteriorSystem::PeoplePlaces InteriorSystem::placesFor(const World& world, int bx, int bz)
{
    return buildBlock(world, bx, bz)->people;
}

std::vector<const PlacedPlan*> InteriorSystem::buildings() const
{
    std::vector<const PlacedPlan*> out;
    for (const Building& b : m_near)
        out.push_back(&b.pp);
    return out;
}

void InteriorSystem::updatePieceBodies(const glm::vec3& feet)
{
    if (!m_physics)
        return;
    // The furniture and the bigger things on the floor within reach stand solid
    // (they used to be baked into the building's collision; now they can go).
    constexpr float kReachBodies = 20.0f;
    std::set<uint64_t> want;
    auto solidBox = [&](uint64_t key, const glm::mat3& basis, const glm::vec3& base, glm::vec3 size, float cap) {
        const glm::vec3 d = base - feet;
        if (std::abs(d.y) > 5.0f || d.x * d.x + d.z * d.z > kReachBodies * kReachBodies)
            return;
        want.insert(key);
        if (m_pieceBodies.count(key))
            return;
        size.y = std::min(size.y, cap);
        const glm::vec3 half = glm::max(size * 0.5f - glm::vec3(0.01f), glm::vec3(0.03f));
        const glm::vec3 c = base + basis[1] * half.y;
        glm::mat3 r(glm::normalize(basis[0]), glm::normalize(basis[1]), glm::normalize(basis[2]));
        const JPH::Shape* box = new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.01f);
        m_pieceBodies[key] = m_physics->addKinematic(box, c, glm::quat_cast(r)).GetIndexAndSequenceNumber();
    };
    for (size_t i = 0; i < m_furniture.size(); ++i) {
        const Fitting& f = m_furniture[i];
        const glm::vec3 sz = furnitureSize(f.model);
        if (sz.y < 0.3f || f.model == FurnitureId::CeilingLamp || f.model == FurnitureId::Chandelier ||
            f.model == FurnitureId::PendantLamp || f.model == FurnitureId::FluorescentLight || f.model == FurnitureId::DeskLamp)
            continue;
        solidBox(m_furnitureKeys[i], m_furnitureBasis[i], f.position, sz, 2.0f);
    }
    for (const PropInstance& pr : m_props)
        if (propSolid(pr.prop))
            solidBox(pr.key, pr.basis, pr.position, propSize(pr.prop), 1.6f);
    for (auto it = m_pieceBodies.begin(); it != m_pieceBodies.end();) {
        if (want.count(it->first)) {
            ++it;
            continue;
        }
        m_physics->removeAndDestroy(JPH::BodyID(it->second));
        it = m_pieceBodies.erase(it);
    }
}

void InteriorSystem::updateBodies(const glm::vec3& feet, float dt)
{
    if (!m_physics)
        return;
    // Only the leaves round the player are solid, and only at rest (shut, or wide open
    // against the wall): a leaf mid-swing would shove the player about as it opens for them.
    constexpr float kSolidReach = 10.0f;
    std::set<uint64_t> want;
    for (const DoorLeaf& d : m_doors) {
        const glm::vec3 to = d.centre() - feet;
        if (std::abs(to.y) > 4.0f || to.x * to.x + to.z * to.z > kSolidReach * kSolidReach)
            continue;
        if (d.open > 0.03f && d.open < 0.97f && !(d.broken && std::abs(d.open - d.target) < 0.01f))
            continue;
        want.insert(d.look);
        const glm::mat3 r = d.rotation();
        const glm::vec3 c = d.hinge + r * glm::vec3(d.width * 0.5f, d.height * 0.5f, 0.0f);
        const glm::quat q = glm::quat_cast(r);
        auto it = m_bodies.find(d.look);
        if (it == m_bodies.end()) {
            const JPH::Shape* box =
                new JPH::BoxShape(JPH::Vec3(d.width * 0.5f - 0.01f, d.height * 0.5f - 0.01f, 0.022f), 0.005f);
            const JPH::BodyID id = m_physics->addKinematic(box, c, q);
            m_bodies[d.look] = id.GetIndexAndSequenceNumber();
        } else {
            m_physics->moveKinematic(JPH::BodyID(it->second), c, q, std::max(dt, 1e-3f));
        }
    }
    for (auto it = m_bodies.begin(); it != m_bodies.end();) {
        if (want.count(it->first)) {
            ++it;
            continue;
        }
        m_physics->removeAndDestroy(JPH::BodyID(it->second));
        it = m_bodies.erase(it);
    }
}

const DoorLeaf* InteriorSystem::lockedDoorAt(const glm::vec3& feet, const glm::vec3& forward) const
{
    const DoorLeaf* best = nullptr;
    float bestD = 1.5f;
    for (const DoorLeaf& d : m_doors) {
        if (!d.locked || d.open > 0.05f)
            continue;
        const glm::vec3 mid = d.hinge + d.along * (d.width * 0.5f);
        glm::vec3 to = mid - feet;
        if (std::abs(to.y) > 1.0f)
            continue;
        to.y = 0.0f;
        const float dist = glm::length(to);
        if (dist >= bestD || dist < 1e-3f)
            continue;
        if (glm::dot(feet - d.hinge, d.into) > 0.0f) // inside: you'd just turn the lock
            continue;
        if (glm::dot(glm::normalize(to), glm::normalize(glm::vec3(forward.x, 0.0f, forward.z))) < 0.4f)
            continue;
        best = &d;
        bestD = dist;
    }
    return best;
}

InteriorSystem::Kick InteriorSystem::kick(const DoorLeaf& target)
{
    Kick k;
    for (DoorLeaf& d : m_doors) {
        if (d.look != target.look)
            continue;
        k.at = d.hinge + d.along * (d.width * 0.5f) + glm::vec3(0.0f, 1.0f, 0.0f);
        k.home = d.keyed;
        if (!d.locked)
            return k;
        ++d.kicks;
        k.left = std::max(0, d.strength - d.kicks);
        if (k.left == 0) {
            d.broken = true;
            d.locked = false;
            d.target = 1.0f;
            m_broken.insert(d.look);
            k.broke = true; // the cached blocks don't know; assemble() reads m_broken
        }
        return k;
    }
    return k;
}

std::string InteriorSystem::whereText() const
{
    const PlacedPlan* pp = inside();
    if (!pp || m_room < 0)
        return "";
    const Room& r = pp->plan.rooms[size_t(m_room)];
    std::string s;
    if (r.kind == RoomKind::ShopFloor)
        return businessName(pp->plan, r.unit) + " (" + businessKind(businessFor(pp->plan, r.unit)) + ")";
    if (r.unit >= 0 && size_t(r.unit) < pp->plan.units.size())
        s = pp->plan.units[size_t(r.unit)].label + ", ";
    return s + roomName(r.kind);
}

void InteriorSystem::litRooms(const glm::vec3& around, float reach, std::vector<redline::Bounds>& out) const
{
    auto box = [&](const PlacedPlan& pp, int f) {
        const Shell& s = pp.plan.shell;
        // Just inside the outside walls' inner face: the glass and the street door's leaf
        // (0.2-0.28 m in) stay lit as outdoors.
        const glm::vec3 a = pp.frame.P(0.3f, 0.3f, pp.plan.floorY(f) - 0.1f);
        const glm::vec3 b = pp.frame.P(s.W - 0.3f, s.D - 0.3f, pp.plan.floorY(f) + pp.plan.storeyHeight(f) - 0.05f);
        redline::Bounds bb;
        bb.min = glm::min(a, b);
        bb.max = glm::max(a, b);
        out.push_back(bb);
    };
    // The building the player is in: this floor, then the ones above and below.
    if (const PlacedPlan* pp = inside()) {
        box(*pp, m_floor);
        if (m_floor + 1 < pp->plan.floors)
            box(*pp, m_floor + 1);
        if (m_floor > 0)
            box(*pp, m_floor - 1);
    }
    // The nearest others: their ground floors (you look in through the door and shop glass).
    std::vector<std::pair<float, int>> order;
    for (size_t i = 0; i < m_near.size(); ++i) {
        if (int(i) == m_inside)
            continue;
        const PlacedPlan& pp = m_near[i].pp;
        const glm::vec3 c = pp.frame.P(pp.plan.shell.W * 0.5f, pp.plan.shell.D * 0.5f, 0.0f);
        const float d = glm::length(glm::vec2(c.x - around.x, c.z - around.z));
        if (d < reach)
            order.push_back({d, int(i)});
    }
    std::sort(order.begin(), order.end());
    for (size_t k = 0; k < order.size() && k < 3; ++k)
        box(m_near[size_t(order[k].second)].pp, 0);
}

namespace {

// The colour of a building's ceiling light: warm incandescent-like LEDs at
// home, neutral white at work.
glm::vec3 lightColour(buildings::Use use)
{
    switch (use) {
    case buildings::Use::Office:
    case buildings::Use::OfficeTower: return {1.0f, 0.96f, 0.9f};
    case buildings::Use::Warehouse: return {1.0f, 0.92f, 0.8f};
    case buildings::Use::Hotel: return {1.0f, 0.86f, 0.68f};
    case buildings::Use::Loft: return {1.0f, 0.88f, 0.72f};
    default: return {1.0f, 0.84f, 0.64f};
    }
}

} // namespace

bool InteriorSystem::nearSleeper(const glm::vec3& p, float reach) const
{
    for (const glm::vec3& s : m_sleepers) {
        const glm::vec3 d = p - s;
        if (d.x * d.x + d.z * d.z < reach * reach && d.y > -1.5f && d.y < 2.6f)
            return true;
    }
    return false;
}

void InteriorSystem::roomLighting(const glm::vec3& around, float reach, float night, std::vector<LitRoom>& rooms,
                                  std::vector<redline::LocalLight>& lamps) const
{
    // A lift car you're in or by: its own ceiling panel, whatever floor it's between.
    std::vector<redline::Bounds> cars;
    m_lifts.litCars(around, 12.0f, cars);
    for (const redline::Bounds& b : cars)
        rooms.push_back({b, glm::vec3(1.0f, 0.93f, 0.84f)});
    std::vector<redline::Bounds> boxes;
    litRooms(around, reach, boxes);
    // Which building each box is (litRooms adds the one you're in first, then neighbours).
    for (const redline::Bounds& b : boxes) {
        const glm::vec3 c = (b.min + b.max) * 0.5f;
        buildings::Use use = buildings::Use::TwoFlat;
        for (const Building& bd : m_near) {
            const glm::vec3 a = bd.pp.frame.P(0.0f, 0.0f, 0.0f), z = bd.pp.frame.P(bd.pp.plan.shell.W, bd.pp.plan.shell.D, 0.0f);
            if (c.x >= std::min(a.x, z.x) && c.x <= std::max(a.x, z.x) && c.z >= std::min(a.z, z.z) && c.z <= std::max(a.z, z.z)) {
                use = bd.pp.info.use;
                break;
            }
        }
        // By day the windows still bring most of it in; at night the lamps carry the room.
        // Seen from the dark street (you're not inside), a lit room would blow out the
        // eye's night exposure: keep it a warm glow.
        const float n = std::clamp(night, 0.0f, 1.0f);
        float flat = 1.05f * (1.0f - (m_inside >= 0 ? 0.6f : 0.85f) * n);
        // Someone asleep in here: lights out, only the street glow through the blinds.
        for (const glm::vec3& s : m_sleepers)
            if (s.x > b.min.x && s.x < b.max.x && s.z > b.min.z && s.z < b.max.z && s.y > b.min.y - 0.5f && s.y < b.max.y) {
                flat *= 1.0f - 0.75f * n;
                break;
            }
        for (const Building& bd : m_near) {
            const Condition& cond = bd.pp.plan.condition;
            if (!(cond.burnt || cond.vacant) || !bd.portals)
                continue;
            const redline::Bounds& bb = bd.portals->box;
            if (c.x > bb.min.x && c.x < bb.max.x && c.z > bb.min.z && c.z < bb.max.z) {
                flat *= 0.5f * (1.0f - n) + 0.04f; // no power: only what comes in through the windows
                break;
            }
        }
        rooms.push_back({b, lightColour(use) * flat});
    }
    // The fittings' lamps: the ones on floors near you, nearest first.
    std::vector<std::pair<float, size_t>> near;
    for (size_t i = 0; i < m_fixtures.size(); ++i) {
        const KitInstance& f = m_fixtures[i];
        if (!kitIsLight(f.kit) || lightsOut(f.position - glm::vec3(0.0f, 0.3f, 0.0f)))
            continue;
        const glm::vec3 d = f.position - around;
        if (std::abs(d.y) > 5.0f)
            continue;
        const float dd = d.x * d.x + d.z * d.z;
        if (dd < 24.0f * 24.0f)
            near.push_back({dd, i});
    }
    // Table and floor lamps: small warm pools (they come on at dusk).
    const float n = std::clamp(night, 0.0f, 1.0f);
    if (n > 0.05f) {
        std::vector<std::pair<float, size_t>> lampsNear;
        for (size_t i = 0; i < m_props.size(); ++i) {
            const PropInstance& pr = m_props[i];
            if (pr.prop != Prop::TableLamp && pr.prop != Prop::FloorLamp && pr.prop != Prop::DeskLamp)
                continue;
            if (lightsOut(pr.position + glm::vec3(0.0f, 0.05f, 0.0f))) // someone's asleep in here, or nobody pays the bill
                continue;
            const glm::vec3 d = pr.position - around;
            if (std::abs(d.y) > 5.0f)
                continue;
            const float dd = d.x * d.x + d.z * d.z;
            if (dd < 16.0f * 16.0f)
                lampsNear.push_back({dd, i});
        }
        std::sort(lampsNear.begin(), lampsNear.end());
        for (size_t k = 0; k < lampsNear.size() && k < 24; ++k) {
            const PropInstance& pr = m_props[lampsNear[k].second];
            redline::LocalLight l;
            const float h = pr.prop == Prop::FloorLamp ? 1.45f : pr.prop == Prop::TableLamp ? 0.42f : 0.3f;
            l.position = pr.position + glm::vec3(0.0f, h, 0.0f);
            l.radius = pr.prop == Prop::FloorLamp ? 4.5f : 3.2f;
            l.color = glm::vec3(1.0f, 0.74f, 0.46f) * (pr.prop == Prop::FloorLamp ? 0.9f : 0.6f) * n;
            if (m_inside < 0)
                l.color *= 0.5f;
            l.cosInner = -5.0f;
            lamps.push_back(l);
        }
    }
    std::sort(near.begin(), near.end());
    for (size_t k = 0; k < near.size() && k < 96; ++k) {
        const KitInstance& f = m_fixtures[near[k].second];
        redline::LocalLight l;
        l.position = f.position + glm::vec3(0.0f, f.kit == Kit::LightPendant ? 0.02f : 0.0f, 0.0f);
        switch (f.kit) {
        case Kit::LightTroffer: l.radius = 7.5f; l.color = glm::vec3(1.0f, 0.96f, 0.9f) * 1.8f; break;
        case Kit::LightShop: l.radius = 10.0f; l.color = glm::vec3(1.0f, 0.9f, 0.74f) * 3.3f; break;
        case Kit::LightPendant: l.radius = 6.0f; l.color = glm::vec3(1.0f, 0.82f, 0.6f) * 1.05f; break;
        default: l.radius = 6.5f; l.color = glm::vec3(1.0f, 0.83f, 0.62f) * 1.5f; break;
        }
        if (m_inside < 0)
            l.color *= 1.0f - 0.6f * std::clamp(night, 0.0f, 1.0f);
        l.cosInner = -5.0f; // a room lamp: lights the room's surfaces, not the street's
        lamps.push_back(l);
    }
}

const InteriorSystem::PropInstance* InteriorSystem::lootAt(const glm::vec3& feet, const glm::vec3& forward) const
{
    const PropInstance* best = nullptr;
    float bestScore = 1e9f;
    const glm::vec2 fw = glm::length(glm::vec2(forward.x, forward.z)) > 1e-3f ? glm::normalize(glm::vec2(forward.x, forward.z))
                                                                             : glm::vec2(0.0f, -1.0f);
    for (const PropInstance& p : m_props) {
        if (propLoot(p.prop) == Loot::None)
            continue;
        const glm::vec3 d = p.position - feet;
        if (d.y < -0.3f || d.y > 1.7f)
            continue;
        const glm::vec2 h{d.x, d.z};
        const float dist = glm::length(h);
        if (dist > 1.35f)
            continue;
        const float ahead = dist > 0.05f ? glm::dot(h / dist, fw) : 1.0f;
        if (ahead < 0.25f)
            continue;
        const float score = dist - 0.5f * ahead;
        if (score < bestScore) {
            bestScore = score;
            best = &p;
        }
    }
    return best;
}

InteriorSystem::PropInstance InteriorSystem::take(const PropInstance& p)
{
    const PropInstance copy = p;
    m_taken.insert(p.key);
    for (size_t i = 0; i < m_props.size(); ++i)
        if (m_props[i].key == p.key) {
            m_props.erase(m_props.begin() + std::ptrdiff_t(i));
            break;
        }
    return copy;
}

void InteriorSystem::save(std::ostream& f) const
{
    for (uint64_t k : m_taken)
        f << "interior_taken " << k << "\n";
    for (uint64_t k : m_broken)
        f << "interior_broken " << k << "\n";
    for (uint64_t k : m_brokenPieces)
        f << "interior_broken_piece " << k << "\n";
    for (const auto& [k, m] : m_moved) {
        f << "interior_moved_piece " << k;
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r)
                f << ' ' << m.basis[c][r];
        f << ' ' << m.position.x << ' ' << m.position.y << ' ' << m.position.z << "\n";
    }
}

bool InteriorSystem::loadLine(const std::string& line)
{
    static const std::string brokenPiece = "interior_broken_piece ", moved = "interior_moved_piece ";
    if (line.compare(0, brokenPiece.size(), brokenPiece) == 0) {
        try {
            m_brokenPieces.insert(std::stoull(line.substr(brokenPiece.size())));
        } catch (...) {
        }
        if (!m_cache.empty())
            assemble();
        return true;
    }
    if (line.compare(0, moved.size(), moved) == 0) {
        std::istringstream in(line.substr(moved.size()));
        uint64_t k = 0;
        Moved m{glm::mat3(1.0f), glm::vec3(0.0f)};
        in >> k;
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r)
                in >> m.basis[c][r];
        in >> m.position.x >> m.position.y >> m.position.z;
        if (in)
            m_moved[k] = m;
        if (!m_cache.empty())
            assemble();
        return true;
    }
    static const std::string broken = "interior_broken ";
    if (line.compare(0, broken.size(), broken) == 0) {
        try {
            const uint64_t k = std::stoull(line.substr(broken.size()));
            m_broken.insert(k);
            for (DoorLeaf& d : m_doors)
                if (d.look == k)
                    d.broken = true;
        } catch (...) {
        }
        return true;
    }
    static const std::string tag = "interior_taken ";
    if (line.compare(0, tag.size(), tag) != 0)
        return false;
    try {
        m_taken.insert(std::stoull(line.substr(tag.size())));
    } catch (...) {
    }
    if (!m_cache.empty())
        assemble(); // without it
    return true;
}

bool InteriorSystem::find(const World& w, int n, PlacedPlan& out)
{
    const int side = w.blocksPerSide();
    // Out from the middle of Shy Town (the Loop), ring by ring.
    const glm::vec2 centre = w.origin() + glm::vec2(w.sizeMetres() * 0.5f);
    const int cx = blockIndex(centre.x, w.origin().x, w.pitch()), cz = blockIndex(centre.y, w.origin().y, w.pitch());
    const float kerb = w.settings().kerbHeight;
    int count = 0;
    for (int r = 0; r < side; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= side || bz >= side)
                    continue;
                if (w.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                const BlockPlan block = w.planBlock(bx, bz);
                for (const Lot& lot : block.lots)
                    if (planForLot(block, lot, kerb, out) && count++ == n)
                        return true;
            }
    return false;
}

glm::vec3 InteriorSystem::entry(const PlacedPlan& pp, int floor, float& yawDegrees)
{
    const FloorPlan& p = pp.plan;
    glm::vec2 at{p.shell.W * 0.5f, 1.4f};
    if (p.streetDoor >= 0)
        at = p.doors[size_t(p.streetDoor)].centre() + glm::vec2(0.0f, 1.3f);
    floor = std::clamp(floor, 0, std::max(0, p.floors - 1));
    if (floor > 0 && !p.stairs.empty()) {
        // On the stair landing of that floor, by the flats' doors.
        for (const Stair& s : p.stairs)
            if (s.floor == std::min(floor, p.floors - 2)) {
                at = {(s.hall.u0 + s.hall.u1) * 0.5f, s.hall.v0 + 0.7f};
                break;
            }
    }
    const glm::vec3 w = pp.frame.P(at.x, at.y, p.floorY(floor));
    const glm::vec3 in = pp.frame.dir(0.0f, 1.0f);
    yawDegrees = glm::degrees(std::atan2(in.x, -in.z));
    return w;
}

redline::MeshData doorLeafMesh(const DoorLeaf& leaf)
{
    redline::MeshBuilder mb;
    const Surfaces& s = surfaces();
    const PlaceSurfaceIds e = placeSurfaceIds();
    Random rng(leaf.look);
    const float W = leaf.width, H = leaf.height, T = leaf.kind == DoorKind::Street ? 0.055f : 0.045f;
    // Its paint: street doors stained oak or a deep colour, flat doors painted, back doors plain.
    static const glm::vec3 streetPaints[] = {{0.42f, 0.27f, 0.16f}, {0.1f, 0.18f, 0.14f}, {0.32f, 0.07f, 0.07f},
                                             {0.08f, 0.1f, 0.17f},  {0.55f, 0.38f, 0.22f}, {0.12f, 0.12f, 0.12f}};
    static const glm::vec3 flatPaints[] = {{0.85f, 0.83f, 0.78f}, {0.5f, 0.33f, 0.2f}, {0.22f, 0.28f, 0.33f}, {0.7f, 0.7f, 0.68f}};
    glm::vec3 paint;
    int tex = -1;
    switch (leaf.kind) {
    case DoorKind::Street:
        paint = streetPaints[rng.next() % 6];
        tex = paint.r > 0.4f ? s.wood : -1;
        break;
    case DoorKind::Unit:
        paint = flatPaints[rng.next() % 4];
        tex = paint.r < 0.6f && paint.r > 0.45f ? s.wood : -1;
        break;
    default:
        paint = {0.78f, 0.78f, 0.74f};
        break;
    }
    const Material m = leaf.outer ? Material::Plain : Material::Interior;
    auto box = [&](float x0, float x1, float y0, float y1, float z0, float z1, glm::vec3 c, int t, Material mat) {
        mb.texture = t;
        mb.box({x0, y0, z0}, {x1, y1, z1}, c, mat, false);
        mb.texture = -1;
    };
    const float h = T * 0.5f;
    // Stiles and rails round the edge, panels set back between them.
    const float stile = std::min(0.12f, W * 0.15f), top = 0.12f, bottom = 0.22f, lock = 0.18f;
    const float lockY = 0.95f;
    box(0.0f, stile, 0.0f, H, -h, h, paint, tex, m);
    box(W - stile, W, 0.0f, H, -h, h, paint, tex, m);
    box(stile, W - stile, H - top, H, -h, h, paint, tex, m);
    box(stile, W - stile, 0.0f, bottom, -h, h, paint, tex, m);
    box(stile, W - stile, lockY - lock * 0.5f, lockY + lock * 0.5f, -h, h, paint, tex, m);
    const glm::vec3 panel = paint * 0.93f;
    const float inset = h * 0.45f;
    // Lower panel.
    box(stile, W - stile, bottom, lockY - lock * 0.5f, -inset, inset, panel, tex, m);
    // Upper: glazed on street and back doors (a lit hall shows through), panelled on flats.
    if (leaf.kind == DoorKind::Unit) {
        const float mid = (W) * 0.5f;
        box(stile, W - stile, lockY + lock * 0.5f, H - top, -inset, inset, panel, tex, m);
        box(mid - 0.04f, mid + 0.04f, lockY + lock * 0.5f, H - top, -h, h, paint, tex, m); // muntin
        // Peephole, number plate.
        box(mid - 0.012f, mid + 0.012f, 1.52f, 1.548f, -h - 0.008f, h + 0.008f, {0.75f, 0.6f, 0.28f}, -1, Material::Metal);
        box(mid - 0.06f, mid + 0.06f, 1.62f, 1.7f, -h - 0.004f, h + 0.004f, {0.8f, 0.64f, 0.3f}, -1, Material::Metal);
    } else {
        const float g0 = lockY + lock * 0.5f, g1 = H - top;
        box(stile, W - stile, g0, g1, -0.006f, 0.006f, {0.3f, 0.36f, 0.4f}, -1, Material::CarGlass);
        if (leaf.kind == DoorKind::Street) {
            // Divided lights.
            const float mid = W * 0.5f;
            box(mid - 0.025f, mid + 0.025f, g0, g1, -h * 0.6f, h * 0.6f, paint, tex, m);
            box(stile, W - stile, (g0 + g1) * 0.5f - 0.02f, (g0 + g1) * 0.5f + 0.02f, -h * 0.6f, h * 0.6f, paint, tex, m);
            // Brass kick plate, push plate, letter slot.
            box(stile * 0.5f, W - stile * 0.5f, 0.02f, 0.2f, -h - 0.003f, h + 0.003f, {0.78f, 0.6f, 0.28f}, -1, Material::Metal);
            box(mid - 0.14f, mid + 0.14f, lockY - 0.02f, lockY + 0.02f, -h - 0.006f, h + 0.006f, {0.75f, 0.58f, 0.27f}, -1,
                Material::Metal);
        }
    }
    // Handle: a lever on both faces, by the latch edge; a lock above it.
    const glm::vec3 brass{0.8f, 0.63f, 0.3f};
    const glm::vec3 steel{0.62f, 0.63f, 0.64f};
    const glm::vec3 hw = leaf.kind == DoorKind::Rear ? steel : brass;
    const float hx = W - 0.075f;
    for (float side : {-1.0f, 1.0f}) {
        const float z0 = side * h, z1 = side * (h + 0.055f);
        box(hx - 0.02f, hx + 0.02f, lockY - 0.08f, lockY + 0.08f, std::min(z0, side * (h + 0.008f)), std::max(z0, side * (h + 0.008f)), hw, -1,
            Material::Metal); // rose plate
        box(hx - 0.12f, hx + 0.01f, lockY - 0.012f, lockY + 0.012f, std::min(z1 - side * 0.012f, z1), std::max(z1 - side * 0.012f, z1), hw, -1,
            Material::Metal); // lever
        box(hx - 0.008f, hx + 0.008f, lockY - 0.012f, lockY + 0.012f, std::min(z0, z1), std::max(z0, z1), hw, -1, Material::Metal);
        box(hx - 0.02f, hx + 0.02f, lockY + 0.2f, lockY + 0.24f, std::min(z0, side * (h + 0.012f)), std::max(z0, side * (h + 0.012f)), hw, -1,
            Material::Metal); // deadbolt
    }
    // Three hinge knuckles.
    for (float y : {0.25f, H * 0.5f, H - 0.25f})
        box(-0.012f, 0.012f, y - 0.05f, y + 0.05f, -h - 0.006f, h + 0.006f, hw, -1, Material::Metal);
    (void)e;
    return mb.data();
}

} // namespace sandbox::interiors

namespace sandbox::interiors {

void InteriorSystem::see(const glm::vec3& eye, const glm::mat4& viewProj)
{
    m_viewBuilding = -1;
    m_view = PortalView{};
    m_outViews.assign(m_near.size(), PortalView{});
    for (size_t i = 0; i < m_near.size(); ++i) {
        const Building& b = m_near[i];
        if (!b.portals)
            continue;
        const redline::Bounds& box = b.portals->box;
        if (eye.x < box.min.x || eye.z < box.min.z || eye.x > box.max.x || eye.z > box.max.z || eye.y < box.min.y || eye.y > box.max.y)
            continue;
        const int room = roomContaining(b.pp, eye);
        if (room < 0)
            continue;
        const PortalGraph& g = *b.portals;
        auto open = [&](int door) {
            const Door& d = b.pp.plan.doors[size_t(door)];
            if (d.kind == DoorKind::Street)
                return true; // glazed: the street shows through it shut
            const int leaf = g.leafOf[size_t(door)];
            if (leaf < 0)
                return true; // cased openings; room doors stand open
            const size_t li = b.firstDoor + size_t(leaf);
            if (li >= m_doors.size() || size_t(leaf) >= b.doorCount)
                return true;
            const DoorLeaf& l = m_doors[li];
            return l.open > 0.04f || l.target > 0.04f || l.broken;
        };
        m_view = seeFrom(b.pp, g, room, eye, viewProj, open);
        m_viewBuilding = int(i);
        return;
    }
    // Outside: each near building's rooms as its windows show them.
    static const bool noOutside = std::getenv("REDLINE_NO_PORTALS_OUTSIDE") != nullptr;
    if (noOutside)
        return;
    for (size_t i = 0; i < m_near.size(); ++i) {
        const Building& b = m_near[i];
        if (!b.portals)
            continue;
        const redline::Bounds& box = b.portals->box;
        const glm::vec3 nearest = glm::clamp(eye, box.min, box.max);
        if (glm::length(nearest - eye) > kOutsideViewReach)
            continue;
        const PortalGraph& g = *b.portals;
        auto open = [&](int door) {
            const Door& d = b.pp.plan.doors[size_t(door)];
            if (d.kind == DoorKind::Street)
                return true;
            const int leaf = g.leafOf[size_t(door)];
            if (leaf < 0)
                return true;
            const size_t li = b.firstDoor + size_t(leaf);
            if (li >= m_doors.size() || size_t(leaf) >= b.doorCount)
                return true;
            const DoorLeaf& l = m_doors[li];
            return l.open > 0.04f || l.target > 0.04f || l.broken;
        };
        m_outViews[i] = seeInFrom(b.pp, g, eye, viewProj, open);
    }
}

bool InteriorSystem::hiddenFromView(const glm::vec3& p) const
{
    if (m_viewBuilding < 0) {
        // Outside (portals P3): in a room of a near building that no window on screen shows.
        for (size_t i = 0; i < m_outViews.size() && i < m_near.size(); ++i) {
            const PortalView& v = m_outViews[i];
            if (v.seen.empty() || !m_near[i].portals)
                continue;
            const redline::Bounds& box = m_near[i].portals->box;
            if (p.x < box.min.x || p.x > box.max.x || p.z < box.min.z || p.z > box.max.z || p.y < box.min.y - 0.5f ||
                p.y > box.max.y)
                continue;
            const int room = roomContaining(m_near[i].pp, p);
            if (room < 0 || size_t(room) >= v.seen.size())
                return false; // in a wall, on the stairs' edge: keep it
            return !v.seen[size_t(room)];
        }
        return false;
    }
    const Building& b = m_near[size_t(m_viewBuilding)];
    const redline::Bounds& box = b.portals->box;
    const bool in = p.x >= box.min.x && p.x <= box.max.x && p.z >= box.min.z && p.z <= box.max.z && p.y >= box.min.y - 0.5f &&
                    p.y <= box.max.y;
    if (!in)
        return !m_view.outside;
    const int room = roomContaining(b.pp, p);
    if (room < 0)
        return false; // in a wall, on the stairs' edge: keep it
    return !m_view.seen[size_t(room)];
}

const redline::Bounds* InteriorSystem::viewBuildingBox() const
{
    if (m_viewBuilding < 0 || !m_near[size_t(m_viewBuilding)].portals)
        return nullptr;
    return &m_near[size_t(m_viewBuilding)].portals->box;
}

void InteriorSystem::viewOccluders(const glm::vec3& eye, size_t maxBoxes, std::vector<redline::OccluderBox>& out) const
{
    if (m_viewBuilding < 0)
        return;
    const Building& b = m_near[size_t(m_viewBuilding)];
    wallOccluders(b.pp, *b.portals, m_view, eye, maxBoxes, out);
}

} // namespace sandbox::interiors

namespace sandbox::interiors {

bool InteriorSystem::unpowered(const glm::vec3& p) const
{
    for (const Building& b : m_near) {
        if (!b.portals)
            continue;
        const redline::Bounds& box = b.portals->box;
        if (p.x < box.min.x || p.x > box.max.x || p.z < box.min.z || p.z > box.max.z || p.y < box.min.y || p.y > box.max.y)
            continue;
        const Condition& c = b.pp.plan.condition;
        if (c.burnt || c.vacant)
            return true;
        const int room = roomContaining(b.pp, p);
        if (room < 0)
            return false;
        const Condition u = unitCondition(b.pp.plan, b.pp.plan.rooms[size_t(room)].unit);
        return u.vacant || u.burnt;
    }
    return false;
}

const std::vector<float>* InteriorSystem::pieceOpen(size_t i, const std::vector<float>& rest) const
{
    if (i < m_furnitureKeys.size())
        if (auto it = m_pieceOpen.find(m_furnitureKeys[i]); it != m_pieceOpen.end() && it->second.size() == rest.size())
            return &it->second;
    return &rest;
}

void InteriorSystem::setPieceOpen(size_t i, std::vector<float> open)
{
    if (i < m_furnitureKeys.size())
        m_pieceOpen[m_furnitureKeys[i]] = std::move(open);
}

} // namespace sandbox::interiors
