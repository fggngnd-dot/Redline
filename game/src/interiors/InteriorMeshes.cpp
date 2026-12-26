#include "interiors/Interiors.h"
#include "interiors/Business.h"
#include "interiors/Clutter.h"
#include "interiors/FixtureKit.h"
#include "interiors/Furnish.h"

#include "Random.h"
#include <mutex>
#include <unordered_map>
#include "interiors/Wear.h"
#include "Surfaces.h"
#include "WorldMeshes.h"
#include "places/PlaceDesign.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>

using redline::Material;
using redline::MeshBuilder;

namespace sandbox::interiors {

Frame frameFor(const Lot& lot, int facing, float baseY)
{
    Frame f;
    f.baseY = baseY;
    f.facing = facing;
    switch (facing) {
    case 0: f.origin = {lot.x0, lot.z0}; f.u = {1, 0}; f.v = {0, 1}; break;
    case 1: f.origin = {lot.x1, lot.z1}; f.u = {-1, 0}; f.v = {0, -1}; break;
    case 2: f.origin = {lot.x0, lot.z1}; f.u = {0, -1}; f.v = {1, 0}; break;
    default: f.origin = {lot.x1, lot.z0}; f.u = {0, 1}; f.v = {-1, 0}; break;
    }
    return f;
}

int worldSide(int facing, int planSide)
{
    // Rows: facing; columns: plan side 0 front, 1 back, 2 low u, 3 high u.
    static const int table[4][4] = {{0, 1, 2, 3}, {1, 0, 3, 2}, {2, 3, 1, 0}, {3, 2, 0, 1}};
    return table[facing & 3][planSide & 3];
}

// The building's upkeep. STAND-IN until the buildings thread's B4 lands
// (Catalog.h: BuildingInfo::upkeep / grime / burnt, from districtStanding()):
// then this just copies those, so the facade's grime and boarded windows and
// the rooms behind them always agree. Same inputs (block, lot, seed) either way.
Condition buildingCondition(const BlockPlan& block, const Lot& lot, const buildings::BuildingInfo& info)
{
    Random r(hashOf(lot.seed, 0x0B7));
    float standing = 0.5f;
    if (block.district >= 0)
        standing = 0.25f + 0.5f * float(hashOf(uint64_t(block.district), 0x57A1D) % 1000u) / 1000.0f;
    using U = buildings::Use;
    switch (info.use) {
    case U::Office: case U::OfficeTower: case U::Hotel: standing += 0.15f; break;
    case U::Loft: case U::Greystone: standing += 0.08f; break;
    case U::Walkup: case U::Warehouse: standing -= 0.1f; break;
    default: break;
    }
    const float v = std::clamp(standing + r.range(-0.35f, 0.35f), 0.0f, 0.999f);
    // About 6% derelict, 14% run-down, 30% worn, 32% kept, 13% smart, 5% luxury round the middle.
    static const float cuts[] = {0.14f, 0.3f, 0.52f, 0.78f, 0.93f};
    int u = 0;
    while (u < 5 && v > cuts[u])
        ++u;
    if (info.glass)
        u = std::max(u, int(Upkeep::Worn)); // glass towers are never let go that far
    Condition c;
    c.upkeep = Upkeep(u);
    c.grime = std::clamp(0.95f - 0.19f * float(u) + r.range(-0.1f, 0.1f), 0.0f, 1.0f);
    c.burnt = c.upkeep == Upkeep::Derelict && r.chance(0.25f);
    c.vacant = c.upkeep == Upkeep::Derelict;
    return c;
}

namespace {
std::mutex& overrideMutex()
{
    static std::mutex m;
    return m;
}
std::unordered_map<uint64_t, Condition>& overrides()
{
    static std::unordered_map<uint64_t, Condition> m;
    return m;
}
} // namespace

void setConditionOverride(uint64_t lotSeed, const Condition& c)
{
    std::lock_guard<std::mutex> lock(overrideMutex());
    overrides()[lotSeed] = c;
}

void clearConditionOverride(uint64_t lotSeed)
{
    std::lock_guard<std::mutex> lock(overrideMutex());
    overrides().erase(lotSeed);
}

bool conditionOverride(uint64_t lotSeed, Condition& out)
{
    std::lock_guard<std::mutex> lock(overrideMutex());
    const auto it = overrides().find(lotSeed);
    if (it == overrides().end())
        return false;
    out = it->second;
    return true;
}

bool planForLot(const BlockPlan& block, const Lot& lot, float baseY, PlacedPlan& out)
{
    out = PlacedPlan{};
    const buildings::BuildingInfo info = buildings::catalogEntry(block, lot);
    if (info.access != buildings::Access::Interior || !plannable(info.use))
        return false;
    Shell shell;
    int facing = 0;
    if (!interiorShell(block, lot, baseY, info, shell, facing))
        return false;
    // A very big building: the plan takes the front part, in whole window
    // bays (a fire wall behind it; the rest keeps the window shader's rooms).
    // Flats run about 20 m deep at most (two rooms off a light court in real
    // Chicago blocks); offices, hotels, lofts and warehouses go deeper.
    const bool homes = info.use == buildings::Use::TwoFlat || info.use == buildings::Use::Greystone ||
                       info.use == buildings::Use::Walkup || info.use == buildings::Use::MixedUse ||
                       info.use == buildings::Use::Apartments;
    // Hotels: rooms both sides of a corridor, about 8 m deep each (a deeper cut left 16 m bedrooms).
    const bool hotel = info.use == buildings::Use::Hotel;
    const float maxD = homes ? 22.0f : hotel ? 20.5f : 34.0f, maxW = homes ? 18.5f : 40.0f;
    auto cut = [&](int side, float len, float max, float& full, float& size) {
        if (len <= max + 0.5f)
            return false;
        const float bay = len / float(std::max(1, shell.bays[side]));
        const int keep = std::max(2, int(std::floor(max / bay)));
        full = len;
        size = bay * float(keep);
        return true;
    };
    if (cut(2, shell.D, maxD, shell.fullD, shell.D)) {
        // The back is now a fire wall: no windows, doors or shopfront of ours there.
        shell.windows[1] = 0;
        shell.street[1] = false;
        shell.storefront[1] = false;
    }
    if (cut(0, shell.W, maxW, shell.fullW, shell.W)) {
        shell.windows[3] = 0;
        shell.street[3] = false;
        shell.storefront[3] = false;
    }
    FloorPlan plan = planBuilding(info.use, shell, info.plan, kMaxRealFloors);
    if (!plan.valid() || !checkPlan(plan).empty())
        return false;
    if (!conditionOverride(lot.seed, plan.condition))
        plan.condition = buildingCondition(block, lot, info);
    out.plan = std::move(plan);
    out.frame = frameFor(lot, facing, baseY);
    out.info = info;
    out.lotSeed = lot.seed;
    return true;
}

bool interiorReady(const BlockPlan& block, const Lot& lot, float baseY)
{
    PlacedPlan pp;
    if (!planForLot(block, lot, baseY, pp))
        return false;
    const std::vector<Piece> pieces = furnishPlan(pp.plan, pp.lotSeed);
    if (!checkFurnishing(pp.plan, pieces).empty())
        return false;
    return checkClutter(pp.plan, pieces, dressPlan(pp.plan, pieces, buildingKit(pp.plan, pieces))).empty();
}

BlockSummary blockSummary(const BlockPlan& block, float baseY)
{
    BlockSummary s;
    for (const Lot& lot : block.lots) {
        PlacedPlan pp;
        if (!planForLot(block, lot, baseY, pp))
            continue;
        const FloorPlan& p = pp.plan;
        glm::vec3 street{0.0f};
        if (p.streetDoor >= 0) {
            const glm::vec2 c = p.doors[size_t(p.streetDoor)].centre();
            street = pp.frame.P(c.x, c.y - 0.8f, 0.0f);
        }
        for (const Unit& u : p.units) {
            UnitSummary us;
            us.building = lot.seed;
            us.unit = u.id;
            us.kind = u.kind;
            us.label = u.label;
            us.door = pp.frame.P(u.door.x, u.door.y, p.floorY(u.floor));
            us.street = street;
            us.floor = u.floor;
            us.bedrooms = u.bedrooms;
            if (u.kind == UnitKind::Shop)
                us.business = businessName(p, u.id) + ", a " + businessKind(businessFor(p, u.id));
            s.units.push_back(us);
            switch (u.kind) {
            case UnitKind::Flat:
            case UnitKind::Loft:
                ++s.homes;
                s.beds += std::max(1, u.bedrooms * 2);
                break;
            case UnitKind::Shop: s.jobPosts += 3; break;
            case UnitKind::Office: s.jobPosts += 10; break;
            case UnitKind::HotelRoom: s.jobPosts += 0; break;
            case UnitKind::Workshop: s.jobPosts += 2; break;
            case UnitKind::Warehouse: s.jobPosts += 4; break;
            }
        }
        if (pp.info.use == buildings::Use::Hotel)
            s.jobPosts += 6; // desk, bar, housekeeping
    }
    return s;
}

namespace {

constexpr float kExtInset = 0.32f;  // the inside face of an outside wall, in from the facade
constexpr float kGlassDepth = 0.2f; // the facade's glass sits this far in
constexpr float kHalfWall = 0.06f;  // partitions: each face this far from the line

struct Finish {
    int tex = -1;
    glm::vec3 color{1.0f};
    Material mat = Material::Interior;
};

// The look of one unit (or the common parts): wall paint, trim, floors.
struct Palette {
    Finish wall, trim, ceiling, wood, tile, bathTile, carpet, concrete, marble, kitchen, brick, metal;
};

Palette paletteFor(const PlacedPlan& pp, int unit)
{
    const Surfaces& s = surfaces();
    const PlaceSurfaceIds e = placeSurfaceIds();
    Random rng(hashOf(pp.lotSeed, 0x1A7, unit + 2));
    // Paint: warm whites and greys most of the time, a few bolder rooms.
    static const glm::vec3 paints[] = {{1.32f, 1.28f, 1.2f},  {1.25f, 1.24f, 1.22f}, {1.3f, 1.22f, 1.08f},
                                       {1.12f, 1.18f, 1.1f},  {1.05f, 1.12f, 1.2f},  {1.28f, 1.15f, 1.02f},
                                       {0.95f, 1.05f, 0.95f}, {1.2f, 1.1f, 1.12f},   {1.18f, 1.18f, 1.18f}};
    const bool flat = unit >= 0 && size_t(unit) < pp.plan.units.size() &&
                      (pp.plan.units[size_t(unit)].kind == UnitKind::Flat || pp.plan.units[size_t(unit)].kind == UnitKind::HotelRoom);
    glm::vec3 paint = flat ? paints[rng.next() % 9] : paints[rng.next() % 3];
    const Condition cond = unitCondition(pp.plan, unit);
    if (cond.upkeep >= Upkeep::Smart && flat) {
        // Done up: deeper, considered colours (greige, sage, a dark accent now and then).
        static const glm::vec3 smart[] = {{1.12f, 1.06f, 0.96f}, {0.86f, 0.95f, 0.84f}, {0.62f, 0.7f, 0.78f},
                                          {1.18f, 1.12f, 1.02f}, {0.42f, 0.5f, 0.46f},  {0.95f, 0.9f, 0.86f}};
        paint = smart[rng.next() % 6];
    }
    // Grime greys and yellows the paint (old, unwashed, a smoker's walls go tan).
    paint = glm::mix(paint, paint * glm::vec3(0.86f, 0.8f, 0.66f), std::clamp(cond.grime * 0.9f, 0.0f, 1.0f));
    if (cond.burnt)
        paint = glm::vec3(0.5f, 0.47f, 0.43f); // heat-browned under the soot
    Palette p;
    p.wall = {s.plaster, paint, Material::Interior};
    p.ceiling = {s.plaster, {1.36f, 1.34f, 1.3f}, Material::Interior};
    const bool darkTrim = pp.info.use == buildings::Use::Greystone || rng.chance(0.25f);
    p.trim = darkTrim ? Finish{s.wood, {0.75f, 0.62f, 0.5f}, Material::Interior} : Finish{-1, {0.92f, 0.91f, 0.88f}, Material::Interior};
    const bool parquet = pp.info.use == buildings::Use::Greystone && e.parquet >= 0;
    p.wood = parquet ? Finish{e.parquet, {1.0f, 1.0f, 1.0f}, Material::Interior}
                     : Finish{e.plank >= 0 ? e.plank : s.wood, glm::vec3(rng.range(0.85f, 1.15f)), Material::Interior};
    p.tile = {s.floorTiles >= 0 ? s.floorTiles : s.linoleum, {1.05f, 1.05f, 1.05f}, Material::Interior};
    p.bathTile = {e.bathTile >= 0 ? e.bathTile : s.floorTiles, {1.08f, 1.08f, 1.08f}, Material::Interior};
    p.carpet = {e.wool >= 0 ? e.wool : s.cotton, {0.75f, 0.76f, 0.8f}, Material::Interior};
    p.concrete = {e.garageFloor >= 0 ? e.garageFloor : s.concrete, {1.0f, 1.0f, 1.0f}, Material::Interior};
    p.marble = {e.marble >= 0 ? e.marble : s.marble, {1.05f, 1.04f, 1.0f}, Material::Interior};
    p.kitchen = {s.linoleum >= 0 ? s.linoleum : s.floorTiles, {1.0f, 1.0f, 1.0f}, Material::Interior};
    p.brick = {s.brickFactory >= 0 ? s.brickFactory : s.brickRed, {0.95f, 0.9f, 0.88f}, Material::Interior};
    p.metal = {s.metal, {0.55f, 0.56f, 0.58f}, Material::Interior};
    // I11b: the finishes follow the upkeep. Luxury: parquet, stained wood trim, stone in the
    // kitchen. Run down: tired floors, grubby carpet. Burnt: everything charred dark.
    if (cond.upkeep >= Upkeep::Worn && !cond.burnt) {
        // Smooth paint: a skim coat with no patches (the plaster texture is mottled and
        // stained, which reads as old: only run-down and derelict places keep it). beige_wall's mean albedo differs from white_plaster's, so
        // the tint is rescaled to keep the same colours.
        if (e.beigeWall >= 0) {
            const glm::vec3 rescale{0.9f, 0.967f, 1.02f};
            p.wall = {e.beigeWall, paint * rescale, Material::Interior};
            p.ceiling = {e.beigeWall, glm::vec3(1.36f, 1.34f, 1.3f) * rescale * glm::vec3(1.0f, 1.03f, 1.08f), Material::Interior};
        }
    }
    if (cond.upkeep == Upkeep::Luxury) {
        if (e.parquet >= 0)
            p.wood = {e.parquet, {0.58f, 0.5f, 0.44f}, Material::Interior}; // oiled, darker oak
        p.trim = {s.wood, {0.62f, 0.48f, 0.36f}, Material::Interior};
        p.kitchen = p.marble;
    } else if (cond.upkeep <= Upkeep::Rundown) {
        p.wood.color *= glm::vec3(0.78f, 0.74f, 0.68f);
        p.carpet.color *= glm::vec3(0.8f, 0.74f, 0.64f);
        p.kitchen.color *= glm::vec3(0.85f, 0.8f, 0.7f);
        p.trim.color *= glm::vec3(0.85f, 0.82f, 0.75f);
    }
    if (cond.burnt) {
        for (Finish* f : {&p.trim, &p.wood, &p.carpet, &p.kitchen, &p.tile, &p.bathTile})
            f->color *= glm::vec3(0.35f, 0.32f, 0.3f);
        p.ceiling.color = {0.3f, 0.28f, 0.26f};
    }
    return p;
}

// ---- Geometry helpers in the plan's frame ----

class Builder {
public:
    Builder(MeshBuilder& m, const PlacedPlan& placed, bool collision) : mb(m), pp(placed), plan(placed.plan), fr(placed.frame), col(collision) {}

    MeshBuilder& mb;
    const PlacedPlan& pp;
    const FloorPlan& plan;
    const Frame& fr;
    bool col;

    glm::vec3 P(float u, float v, float y) const { return fr.P(u, v, y); }

    void quadFacing(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& n, const Finish& f)
    {
        if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f)
            std::swap(b, d);
        mb.texture = col ? -1 : f.tex;
        mb.quad(a, b, c, d, f.color, f.mat);
        mb.texture = -1;
    }
    // A box in plan coordinates (u0..u1, v0..v1, y0..y1 above the ground floor).
    void box(float u0, float u1, float v0, float v1, float y0, float y1, const Finish& f, bool bottom = false)
    {
        const glm::vec3 a = P(u0, v0, y0), b = P(u1, v1, y1);
        mb.texture = col ? -1 : f.tex;
        mb.box(glm::min(a, b), glm::max(a, b), f.color, f.mat, !bottom);
        mb.texture = -1;
    }
    // A horizontal rectangle facing up (or down).
    void flat(float u0, float u1, float v0, float v1, float y, bool up, const Finish& f)
    {
        if (u1 - u0 < 1e-3f || v1 - v0 < 1e-3f)
            return;
        quadFacing(P(u0, v0, y), P(u1, v0, y), P(u1, v1, y), P(u0, v1, y), glm::vec3(0, up ? 1.0f : -1.0f, 0), f);
    }
    // A beam from a to b (plan u, v, y), w wide and h tall, square to the ground.
    void beam(glm::vec3 a, glm::vec3 b, float w, float h, const Finish& f)
    {
        const glm::vec3 A = P(a.x, a.y, a.z), B = P(b.x, b.y, b.z);
        glm::vec3 along = B - A;
        glm::vec3 flatDir{along.x, 0.0f, along.z};
        if (glm::length(flatDir) < 1e-4f)
            flatDir = {1, 0, 0};
        const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), flatDir)) * (w * 0.5f);
        const glm::vec3 up{0.0f, h, 0.0f};
        const glm::vec3 c[8] = {A - side, A + side, A + side + up, A - side + up, B - side, B + side, B + side + up, B - side + up};
        const glm::vec3 mid = (A + B) * 0.5f + up * 0.5f;
        auto face = [&](int i0, int i1, int i2, int i3) {
            const glm::vec3 centre = (c[i0] + c[i1] + c[i2] + c[i3]) * 0.25f;
            quadFacing(c[i0], c[i1], c[i2], c[i3], centre - mid, f);
        };
        face(0, 1, 2, 3);
        face(4, 5, 6, 7);
        face(0, 1, 5, 4);
        face(3, 2, 6, 7);
        face(0, 3, 7, 4);
        face(1, 2, 6, 5);
    }
};

struct Hole {
    float t0, t1, y0, y1;
    bool window = false;
    bool door = false;
    bool court = false; // a window onto a light court (no facade outside it)
};


bool onOutside(const FloorPlan& p, const Rect& r, int side)
{
    const float e = 0.03f;
    switch (side) {
    case 0: return r.v0 < e;
    case 1: return r.v1 > p.shell.D - e;
    case 2: return r.u0 < e;
    default: return r.u1 > p.shell.W - e;
    }
}

// What the floor of a room is finished in.
Finish floorFinish(const Palette& pal, const PlacedPlan& pp, RoomKind k)
{
    using U = buildings::Use;
    const U use = pp.info.use;
    switch (k) {
    case RoomKind::Kitchen: return pal.kitchen;
    case RoomKind::Bath:
    case RoomKind::Washroom: return pal.bathTile;
    case RoomKind::Lobby: return pal.marble;
    case RoomKind::StairHall:
    case RoomKind::Vestibule: return use == U::Office || use == U::Hotel || use == U::Apartments ? pal.marble : pal.tile;
    case RoomKind::OpenOffice:
    case RoomKind::Office:
    case RoomKind::Meeting:
    case RoomKind::HotelRoom: return pal.carpet;
    case RoomKind::Corridor: return use == U::Hotel || use == U::Office ? pal.carpet : pal.tile;
    case RoomKind::Breakroom:
    case RoomKind::ShopFloor: return pal.tile;
    case RoomKind::StockRoom:
    case RoomKind::Utility:
    case RoomKind::Warehouse:
    case RoomKind::Workshop:
    case RoomKind::LiftShaft:
    case RoomKind::BackOffice: return pal.concrete;
    case RoomKind::Loft: return use == U::Loft ? pal.wood : pal.concrete;
    default: return pal.wood;
    }
}

// Rooms whose outside walls show their brick (lofts, warehouses).
bool exposedBrick(RoomKind k)
{
    return k == RoomKind::Loft || k == RoomKind::Warehouse || k == RoomKind::Workshop || k == RoomKind::StockRoom ||
           k == RoomKind::Utility;
}

class InteriorBuilder : public Builder {
public:
    InteriorBuilder(MeshBuilder& m, const PlacedPlan& placed, bool collision) : Builder(m, placed, collision)
    {
        common = paletteFor(placed, -1);
        units.reserve(plan.units.size());
        for (size_t i = 0; i < plan.units.size(); ++i)
            units.push_back(paletteFor(placed, int(i)));
    }

    Palette common;
    std::vector<Palette> units;

    const Palette& pal(const Room& r) const { return r.unit >= 0 && size_t(r.unit) < units.size() ? units[size_t(r.unit)] : common; }

    const Stair* stairFrom(int floor, const Rect& hall) const
    {
        for (const Stair& s : plan.stairs)
            if (s.floor == floor && std::abs(s.hall.u0 - hall.u0) < 0.01f && std::abs(s.hall.v0 - hall.v0) < 0.01f)
                return &s;
        return nullptr;
    }

    void build()
    {
        for (size_t i = 0; i < plan.rooms.size(); ++i)
            room(int(i));
        for (const Door& d : plan.doors)
            door(d);
        for (const Stair& s : plan.stairs)
            stair(s);
        // The furniture (I2): fitted fixtures here; the catalogue models are
        // drawn by InteriorSystem's view.
        const std::vector<Piece> pieces = furnishPlan(plan, pp.lotSeed);
        for (const Piece& pc : pieces)
            piece(pc);
        // How it's been lived in (I11b): scuffs, damp, leaks, cracks; soot and char if it burned.
        if (!col)
            addWear(mb.data(), pp, surfaces().interiorWear);
        // The catalogue furniture and the bigger things on the floor stand solid as
        // InteriorSystem's own bodies near the player, so they can be broken or knocked over.
    }

    // ---- Furniture ----
    // A box in a piece's own frame: x across its width (centred), z from its
    // back (0) to its front (depth), y up from its floor.
    void pbox(const Piece& pc, float x0, float x1, float z0, float z1, float y0, float y1, const Finish& f)
    {
        const glm::vec2 fw = pc.front(), rt{fw.y, -fw.x};
        const glm::vec2 back = pc.at - fw * (pc.size.y * 0.5f);
        const glm::vec2 a = back + rt * x0 + fw * z0, b = back + rt * x1 + fw * z1;
        const float yb = plan.floorY(pc.floor);
        box(std::min(a.x, b.x), std::max(a.x, b.x), std::min(a.y, b.y), std::max(a.y, b.y), yb + y0, yb + y1, f);
    }

    void piece(const Piece& pc)
    {
        const float w = pc.size.x, d = pc.size.y, h = pc.height;
        if (col) {
            // Solid: its footprint to its height (a rug and the wall-hung mailboxes are not in the way).
            if (pc.fixture == Fixture::Rug || pc.fixture == Fixture::Mailboxes || pc.fixture == Fixture::None || h < 0.05f)
                return;
            const Finish solid{-1, glm::vec3(0.5f), Material::Interior};
            if (pc.fixture == Fixture::KitchenRun)
                pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.0f, 0.92f, solid); // the wall cabinets are overhead
            else
                pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.0f, std::min(h, 2.0f), solid);
            return;
        }
        if (pc.fixture == Fixture::None)
            return;
        const Surfaces& sf = surfaces();
        const PlaceSurfaceIds e = placeSurfaceIds();
        Random rng(pc.seed);
        const Finish chrome{-1, {0.9f, 0.9f, 0.92f}, Material::Interior};
        const Finish black{-1, {0.05f, 0.05f, 0.055f}, Material::Interior};
        const Finish cardboard{-1, {0.62f, 0.46f, 0.28f}, Material::Interior};
        auto productColour = [&]() {
            static const glm::vec3 kColours[] = {{0.85f, 0.15f, 0.12f}, {0.95f, 0.75f, 0.1f}, {0.15f, 0.45f, 0.85f}, {0.2f, 0.65f, 0.3f},
                                                 {0.95f, 0.95f, 0.92f}, {0.9f, 0.45f, 0.1f},  {0.5f, 0.2f, 0.55f},  {0.1f, 0.1f, 0.12f}};
            return Finish{-1, kColours[rng.next() % 8] * rng.range(0.75f, 1.1f), Material::Interior};
        };
        // What the shelves hold: bottles behind a bar and in a liquor store, small
        // tonic and product bottles at a barber's or a tattoo parlour, boxes and
        // packets everywhere else.
        enum class Stock { Boxes, Liquor, Toiletries };
        Stock kind = Stock::Boxes;
        if (pc.room >= 0 && plan.rooms[size_t(pc.room)].unit >= 0 &&
            plan.units[size_t(plan.rooms[size_t(pc.room)].unit)].kind == UnitKind::Shop) {
            switch (businessFor(plan, plan.rooms[size_t(pc.room)].unit)) {
            case Business::Tavern:
            case Business::Lounge:
            case Business::Liquor: kind = Stock::Liquor; break;
            case Business::Barber:
            case Business::Tattoo: kind = Stock::Toiletries; break;
            default: break;
            }
        }
        // A bottle standing at x (its left side), on shelf height y: body, shoulder, neck, cap.
        auto bottle = [&](float x, float z0, float z1, float y, float bw, float bh, const Finish& glass, const Finish& cap) {
            const float zc = (z0 + z1) * 0.5f, nw = bw * 0.32f;
            pbox(pc, x, x + bw, zc - bw * 0.5f, zc + bw * 0.5f, y, y + bh, glass);
            pbox(pc, x + bw * 0.18f, x + bw * 0.82f, zc - bw * 0.32f, zc + bw * 0.32f, y + bh, y + bh + bw * 0.35f, glass);
            pbox(pc, x + (bw - nw) * 0.5f, x + (bw + nw) * 0.5f, zc - nw * 0.5f, zc + nw * 0.5f, y + bh + bw * 0.35f,
                 y + bh + bw * 0.35f + bh * 0.32f, glass);
            pbox(pc, x + (bw - nw) * 0.5f - 0.003f, x + (bw + nw) * 0.5f + 0.003f, zc - nw * 0.5f - 0.003f, zc + nw * 0.5f + 0.003f,
                 y + bh + bw * 0.35f + bh * 0.32f, y + bh + bw * 0.35f + bh * 0.32f + 0.018f, cap);
            // The label.
            pbox(pc, x - 0.002f, x + bw + 0.002f, zc - bw * 0.5f - 0.002f, zc + bw * 0.5f + 0.002f, y + bh * 0.3f, y + bh * 0.72f,
                 Finish{-1, glm::vec3(rng.range(0.75f, 0.98f), rng.range(0.7f, 0.92f), rng.range(0.55f, 0.85f)), Material::Interior});
        };
        auto liquor = [&](float x0, float x1, float z0, float z1, float y) {
            static const glm::vec3 kGlass[] = {{0.42f, 0.22f, 0.06f}, {0.12f, 0.3f, 0.12f}, {0.7f, 0.72f, 0.7f},
                                               {0.55f, 0.3f, 0.1f},  {0.08f, 0.08f, 0.1f}, {0.6f, 0.45f, 0.15f}};
            static const glm::vec3 kCaps[] = {{0.75f, 0.6f, 0.25f}, {0.1f, 0.1f, 0.1f}, {0.6f, 0.08f, 0.06f}, {0.85f, 0.85f, 0.85f}};
            for (float x = x0 + 0.02f; x < x1 - 0.1f;) {
                const float bw = rng.range(0.065f, 0.09f), bh = rng.range(0.17f, 0.24f);
                if (x + bw > x1 - 0.02f)
                    break;
                const Finish glass{-1, kGlass[rng.next() % 6] * rng.range(0.85f, 1.1f), Material::Interior};
                const Finish cap{-1, kCaps[rng.next() % 4], Material::Interior};
                if (rng.chance(0.93f))
                    bottle(x, z0, z1, y, bw, bh, glass, cap);
                x += bw + rng.range(0.012f, 0.035f);
            }
        };
        auto toiletries = [&](float x0, float x1, float z0, float z1, float y) {
            for (float x = x0 + 0.02f; x < x1 - 0.06f;) {
                const float bw = rng.range(0.04f, 0.06f), bh = rng.range(0.09f, 0.15f);
                if (x + bw > x1 - 0.02f)
                    break;
                const Finish body = rng.chance(0.5f) ? productColour()
                                                     : Finish{-1, glm::vec3(rng.range(0.8f, 0.97f)), Material::Interior};
                if (rng.chance(0.85f))
                    bottle(x, z0, z1, y, bw, bh, body, Finish{-1, glm::vec3(0.12f), Material::Interior});
                x += bw + rng.range(0.01f, 0.03f);
            }
        };
        // A shelf's worth of products, front edge at z.
        auto stock = [&](float x0, float x1, float z0, float z1, float y) {
            if (kind == Stock::Liquor)
                return liquor(x0, x1, z0, z1, y);
            if (kind == Stock::Toiletries)
                return toiletries(x0, x1, z0, z1, y);
            for (float x = x0 + 0.02f; x < x1 - 0.08f;) {
                const float pw = rng.range(0.07f, 0.22f), ph = rng.range(0.12f, 0.32f);
                if (x + pw > x1 - 0.02f)
                    break;
                if (rng.chance(0.9f))
                    pbox(pc, x, x + pw, z0 + 0.02f, z1 - rng.range(0.0f, 0.08f), y, y + ph, productColour());
                x += pw + rng.range(0.005f, 0.03f);
            }
        };
        switch (pc.fixture) {
        case Fixture::KitchenRun: {
            // The cabinets and appliances are the fixture kit's (FixtureKit); the
            // tiled backsplash between worktop and wall cabinets is the wall's.
            const Finish tile{e.bathTile >= 0 ? e.bathTile : sf.floorTiles, {1.15f, 1.15f, 1.15f}, Material::Interior};
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, 0.012f, 0.91f, 1.45f, tile);
            break;
        }
        case Fixture::Tub: {
            std::vector<KitPart> parts;
            kitParts(plan, pc, parts);
            if (!parts.empty() && parts.front().kit == Kit::TubAlcove) {
                // A tiled surround to shower height, and the curtain half drawn.
                const Finish tile{e.bathTile >= 0 ? e.bathTile : sf.floorTiles, {1.2f, 1.2f, 1.18f}, Material::Interior};
                pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, 0.01f, 0.5f, 2.0f, tile);
                const Finish curtain{sf.cotton, glm::vec3(rng.range(0.6f, 1.2f), rng.range(0.6f, 1.2f), rng.range(0.7f, 1.3f)), Material::Interior};
                pbox(pc, -w * 0.5f, -w * 0.5f + w * 0.35f, d - 0.03f, d - 0.01f, 0.7f, 1.94f, curtain);
            }
            break;
        }
        case Fixture::Toilet:
        case Fixture::Vanity:
        case Fixture::Washer:
            break; // the fixture kit's
        case Fixture::Wardrobe: {
            // A rail of clothes and a shelf of boxes over it.
            pbox(pc, -w * 0.5f, w * 0.5f, d * 0.5f - 0.01f, d * 0.5f + 0.01f, 1.74f, 1.76f, chrome);
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 1.86f, 1.88f, Finish{sf.wood, glm::vec3(0.9f), Material::Interior});
            for (float x = -w * 0.5f + 0.06f; x < w * 0.5f - 0.06f; x += rng.range(0.05f, 0.11f)) {
                if (!rng.chance(0.85f))
                    continue;
                const float len = rng.range(0.6f, 1.25f);
                const Finish cloth{rng.chance(0.4f) ? sf.denim : sf.cotton, glm::vec3(rng.range(0.25f, 1.2f), rng.range(0.25f, 1.1f), rng.range(0.25f, 1.2f)),
                                   Material::Interior};
                pbox(pc, x, x + 0.035f, d * 0.5f - 0.22f, d * 0.5f + 0.22f, 1.74f - len, 1.73f, cloth);
            }
            for (float x = -w * 0.5f + 0.05f; x < w * 0.5f - 0.35f; x += rng.range(0.4f, 0.7f))
                pbox(pc, x, x + 0.32f, 0.05f, d - 0.05f, 1.88f, 1.88f + rng.range(0.15f, 0.3f), cardboard);
            for (float x = -w * 0.5f + 0.1f; x < w * 0.5f - 0.3f; x += rng.range(0.3f, 0.6f))
                if (rng.chance(0.6f))
                    pbox(pc, x, x + 0.28f, d - 0.32f, d - 0.05f, 0.0f, 0.11f, Finish{sf.leather, glm::vec3(rng.range(0.3f, 0.9f)), Material::Interior});
            break;
        }
        case Fixture::TvStand: {
            const Finish wood{sf.wood, glm::vec3(rng.range(0.4f, 0.9f)), Material::Interior};
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.06f, kTvStandTop, wood);
            pbox(pc, -w * 0.5f + 0.05f, w * 0.5f - 0.05f, 0.02f, d - 0.04f, 0.0f, 0.06f, black);
            // The set on top is the fixture kit's.
            break;
        }
        case Fixture::Rug: {
            static const glm::vec3 kRugs[] = {{0.55f, 0.18f, 0.14f}, {0.2f, 0.28f, 0.45f}, {0.6f, 0.52f, 0.4f}, {0.3f, 0.38f, 0.3f}, {0.5f, 0.45f, 0.5f}};
            const glm::vec3 base = kRugs[rng.next() % 5];
            const int tex = e.wool >= 0 ? e.wool : sf.cotton;
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.0f, 0.008f, Finish{tex, base * 0.7f, Material::Interior});
            pbox(pc, -w * 0.5f + 0.15f, w * 0.5f - 0.15f, 0.15f, d - 0.15f, 0.0f, 0.011f, Finish{tex, base * 1.25f, Material::Interior});
            pbox(pc, -w * 0.5f + 0.35f, w * 0.5f - 0.35f, 0.35f, d - 0.35f, 0.0f, 0.012f, Finish{tex, base, Material::Interior});
            break;
        }
        case Fixture::Mailboxes: {
            const Finish brass{-1, {0.82f, 0.64f, 0.3f}, Material::Interior};
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d * 0.6f, 1.0f, 1.6f, brass);
            const int cols = std::max(2, int(w / 0.22f)), rows = 2;
            for (int c = 0; c < cols; ++c)
                for (int r = 0; r < rows; ++r) {
                    const float x0 = -w * 0.5f + 0.03f + float(c) * (w - 0.06f) / float(cols), x1 = x0 + (w - 0.06f) / float(cols) - 0.02f;
                    const float y0 = 1.05f + float(r) * 0.27f;
                    pbox(pc, x0, x1, d * 0.6f, d * 0.6f + 0.01f, y0, y0 + 0.24f, Finish{-1, {0.7f, 0.52f, 0.22f}, Material::Interior});
                    pbox(pc, x0 + 0.03f, x1 - 0.03f, d * 0.6f + 0.01f, d * 0.6f + 0.014f, y0 + 0.17f, y0 + 0.2f, black); // name card slot
                }
            pbox(pc, -w * 0.5f - 0.02f, -w * 0.5f + 0.25f, d * 0.6f, d * 0.6f + 0.02f, 1.62f, 1.72f, Finish{-1, {0.15f, 0.15f, 0.16f}, Material::Interior}); // buzzer panel
            break;
        }
        case Fixture::ShopShelf:
        case Fixture::WallShelf: {
            const bool both = pc.fixture == Fixture::ShopShelf;
            const Finish frame{-1, {0.85f, 0.86f, 0.88f}, Material::Interior};
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.0f, 0.12f, Finish{-1, {0.2f, 0.2f, 0.22f}, Material::Interior});
            pbox(pc, -w * 0.5f, w * 0.5f, d * 0.5f - 0.02f, d * 0.5f + 0.02f, 0.12f, h, frame); // back panel
            for (float x : {-w * 0.5f, w * 0.5f - 0.04f})
                pbox(pc, x, x + 0.04f, 0.0f, d, 0.0f, h, frame);
            const int shelves = 4;
            for (int k = 0; k < shelves; ++k) {
                const float y = 0.12f + float(k) * (h - 0.3f) / float(shelves - 1);
                pbox(pc, -w * 0.5f, w * 0.5f, both ? 0.0f : d * 0.5f, d, y - 0.02f, y, frame);
                stock(-w * 0.5f + 0.05f, w * 0.5f - 0.05f, d * 0.5f + 0.03f, d - 0.02f, y);
                if (both) {
                    pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d * 0.5f, y - 0.02f, y, frame);
                    stock(-w * 0.5f + 0.05f, w * 0.5f - 0.05f, 0.02f, d * 0.5f - 0.03f, y);
                }
            }
            break;
        }
        case Fixture::Counter: {
            const Finish body{e.panelWood >= 0 ? e.panelWood : sf.wood, glm::vec3(0.85f), Material::Interior};
            const Finish top{e.granite >= 0 ? e.granite : sf.marble, glm::vec3(1.0f), Material::Interior};
            if (std::abs(h - kBarTop) < 0.005f) {
                // A bar: the front recessed under the top for the knees, a kick plate, a brass foot rail.
                const float fr = d - kBarOverhang;
                pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, fr, 0.0f, h - 0.04f, body);
                pbox(pc, -w * 0.5f, w * 0.5f, fr, fr + 0.03f, 0.0f, 0.12f, Finish{-1, {0.08f, 0.07f, 0.06f}, Material::Interior});
                const Finish rail{-1, {0.62f, 0.49f, 0.29f}, Material::Interior};
                pbox(pc, -w * 0.5f + 0.05f, w * 0.5f - 0.05f, fr + 0.13f, fr + 0.18f, 0.2f, 0.25f, rail);
                for (float x = -w * 0.5f + 0.15f; x < w * 0.5f - 0.1f; x += 1.2f) // its brackets
                    pbox(pc, x - 0.015f, x + 0.015f, fr, fr + 0.16f, 0.21f, 0.24f, rail);
                pbox(pc, -w * 0.5f - 0.03f, w * 0.5f + 0.03f, -0.02f, d + 0.04f, h - 0.05f, h, top);
            } else {
                pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.0f, h - 0.04f, body);
                pbox(pc, -w * 0.5f - 0.03f, w * 0.5f + 0.03f, -0.02f, d + 0.04f, h - 0.04f, h, top);
            }
            // The till: a screen on a stand, a cash drawer, a card reader.
            pbox(pc, -0.25f, 0.15f, 0.1f, 0.45f, h, h + 0.1f, black);
            pbox(pc, -0.12f, 0.02f, 0.2f, 0.26f, h + 0.1f, h + 0.25f, black);
            pbox(pc, -0.2f, 0.1f, 0.22f, 0.24f, h + 0.25f, h + 0.45f, Finish{-1, {0.15f, 0.35f, 0.5f}, Material::Emissive});
            pbox(pc, 0.3f, 0.4f, 0.3f, 0.45f, h, h + 0.05f, black);
            break;
        }
        case Fixture::PalletRack: {
            const Finish upright{-1, {0.15f, 0.3f, 0.6f}, Material::Interior};
            const Finish beam{-1, {0.95f, 0.45f, 0.08f}, Material::Interior};
            const Finish pallet{sf.wood, {0.75f, 0.62f, 0.45f}, Material::Interior};
            const int bays = std::max(1, int(w / 2.7f));
            const float bw = w / float(bays);
            for (int b = 0; b <= bays; ++b) {
                const float x = -w * 0.5f + float(b) * bw;
                for (float z : {0.0f, d - 0.08f})
                    pbox(pc, std::min(x, w * 0.5f - 0.08f), std::min(x + 0.08f, w * 0.5f), z, z + 0.08f, 0.0f, h, upright);
            }
            for (float y : {0.1f, 1.5f, 2.9f}) {
                if (y > 0.2f)
                    for (float z : {0.0f, d - 0.06f})
                        pbox(pc, -w * 0.5f, w * 0.5f, z, z + 0.06f, y - 0.12f, y, beam);
                for (int b = 0; b < bays; ++b) {
                    const float x0 = -w * 0.5f + float(b) * bw + 0.15f;
                    for (int k = 0; k < 2; ++k) {
                        const float px = x0 + float(k) * (bw * 0.5f - 0.05f), pw = bw * 0.5f - 0.2f;
                        if (!rng.chance(0.8f))
                            continue;
                        pbox(pc, px, px + pw, 0.05f, d - 0.05f, y, y + 0.14f, pallet);
                        const float load = rng.range(0.5f, 1.15f);
                        pbox(pc, px + 0.03f, px + pw - 0.03f, 0.08f, d - 0.08f, y + 0.14f, y + 0.14f + load,
                             rng.chance(0.7f) ? cardboard : Finish{-1, {0.85f, 0.88f, 0.9f}, Material::Interior});
                    }
                }
            }
            break;
        }
        case Fixture::Boiler: {
            const Finish iron{-1, {0.22f, 0.24f, 0.26f}, Material::Interior};
            const Finish copper{-1, {0.78f, 0.45f, 0.28f}, Material::Interior};
            pbox(pc, -w * 0.5f, w * 0.5f, 0.0f, d, 0.0f, 1.5f, iron);
            pbox(pc, -w * 0.5f + 0.1f, -w * 0.5f + 0.4f, d, d + 0.02f, 0.3f, 0.6f, Finish{-1, {0.9f, 0.4f, 0.1f}, Material::Emissive}); // the flame window
            for (float x : {-0.2f, 0.2f})
                pbox(pc, x - 0.05f, x + 0.05f, d * 0.5f - 0.05f, d * 0.5f + 0.05f, 1.5f, 3.2f, copper);
            pbox(pc, 0.3f, 0.36f, d - 0.15f, d - 0.05f, 1.0f, 1.25f, Finish{-1, {0.9f, 0.88f, 0.8f}, Material::Interior}); // gauge
            break;
        }
        default: break;
        }
    }

    // ---- Rooms ----
    void room(int index)
    {
        const Room& r = plan.rooms[size_t(index)];
        const Palette& pl = pal(r);
        const Rect in = innerRect(plan, r.r);
        const float y0 = plan.floorY(r.floor), y1 = plan.ceilingY(r.floor);
        const bool shaft = r.kind == RoomKind::LiftShaft;
        if (r.kind == RoomKind::LightCourt) {
            court(index, r, in, pl);
            return;
        }
        // Floor and ceiling (a stair hall leaves its stairwell open).
        const Finish fl = floorFinish(pl, pp, r.kind);
        if (r.kind == RoomKind::StairHall) {
            stairHallFloor(r, in, y0, fl);
            stairHallCeiling(r, in, y1, pl.ceiling);
        } else if (!shaft) {
            // (The ground floor drawn 12 mm up: the street paving runs under some buildings at the same height.)
            flat(in.u0, in.u1, in.v0, in.v1, y0 + (!col && r.floor == 0 ? 0.012f : 0.0f), true, fl);
            if (!col)
                flat(in.u0, in.u1, in.v0, in.v1, y1, false, ceilingFinish(r, pl));
            else
                flat(in.u0, in.u1, in.v0, in.v1, y0 - 0.02f, false, fl); // slab underside, solid from below
        }
        // Walls.
        for (int side = 0; side < 4; ++side)
            wall(index, r, in, side, y0, y1, pl);
        if (col || shaft)
            return;
        // Its light fittings are the fixture kit's (FixtureKit roomLights).
    }

    // A light court: brick walls the full height of each storey (the slabs
    // hidden), the rooms' windows in them; a gravel roof at its foot (over the
    // shop or the ground-floor flat below) and a wired-glass skylight on top.
    void court(int index, const Room& r, const Rect& in, const Palette& pl)
    {
        auto courtOn = [&](int f) {
            for (const Room& o : plan.rooms)
                if (o.floor == f && o.kind == RoomKind::LightCourt && std::abs(o.r.u0 - r.r.u0) < 0.05f &&
                    std::abs(o.r.v0 - r.r.v0) < 0.05f && std::abs(o.r.u1 - r.r.u1) < 0.05f && std::abs(o.r.v1 - r.r.v1) < 0.05f)
                    return true;
            return false;
        };
        const float y0 = plan.floorY(r.floor), top = plan.floorY(r.floor) + plan.storeyHeight(r.floor);
        const bool bottom = !courtOn(r.floor - 1), last = !courtOn(r.floor + 1);
        if (bottom) {
            // Gravel and tar over the room below, a drain in the middle.
            const Finish gravel{surfaces().concrete, {0.55f, 0.53f, 0.5f}, Material::Interior};
            flat(in.u0, in.u1, in.v0, in.v1, y0 + 0.02f, true, gravel);
            if (!col) {
                const glm::vec2 c = in.centre();
                box(c.x - 0.12f, c.x + 0.12f, c.y - 0.12f, c.y + 0.12f, y0 + 0.02f, y0 + 0.05f, Finish{-1, glm::vec3(0.12f), Material::Interior});
            }
        }
        const float y1 = last ? top - plan.shell.slab : top;
        if (last) {
            // The skylight: daylight through wired glass between steel glazing bars.
            if (col) {
                flat(in.u0, in.u1, in.v0, in.v1, y1, false, pl.metal);
            } else {
                const Finish sky{-1, {0.62f, 0.7f, 0.78f}, Material::Emissive};
                const Finish bar{-1, {0.2f, 0.21f, 0.22f}, Material::Interior};
                flat(in.u0, in.u1, in.v0, in.v1, y1 + 0.05f, false, sky);
                for (float v = in.v0; v <= in.v1 + 0.01f; v += std::max(0.6f, (in.v1 - in.v0) / std::ceil((in.v1 - in.v0) / 0.9f)))
                    box(in.u0, in.u1, std::max(in.v0, v - 0.025f), std::min(in.v1, v + 0.025f), y1 - 0.06f, y1 + 0.05f, bar);
                box(in.u0, in.u1, in.v0, in.v1, y1 - 0.004f, y1, Finish{-1, glm::vec3(0.0f), Material::Interior});
            }
        }
        for (int side = 0; side < 4; ++side)
            wall(index, r, in, side, bottom ? y0 : y0 - 0.01f, y1, pl);
    }

    Finish ceilingFinish(const Room& r, const Palette& pl) const
    {
        if (r.kind == RoomKind::Warehouse || r.kind == RoomKind::Workshop || r.kind == RoomKind::StockRoom)
            return {pl.concrete.tex, {0.8f, 0.8f, 0.8f}, Material::Interior};
        return pl.ceiling;
    }

    // A stair hall's floor: whole on the ground floor; higher up only the
    // landing (and over the flight from below on the top floor).
    void stairHallFloor(const Room& r, const Rect& in, float y0, const Finish& fl)
    {
        const Stair* below = r.floor > 0 ? stairFrom(r.floor - 1, r.r) : nullptr;
        if (!below) {
            flat(in.u0, in.u1, in.v0, in.v1, y0, true, fl);
            return;
        }
        const Stair* up = stairFrom(r.floor, r.r);
        const float mid = (in.u0 + in.u1) * 0.5f;
        // Halves: the first flight's half (low or high u) and the second.
        const float aU0 = below->firstOnLow ? in.u0 : mid, aU1 = below->firstOnLow ? mid : in.u1;
        const float bU0 = below->firstOnLow ? mid : in.u0, bU1 = below->firstOnLow ? in.u1 : mid;
        const float arrive = r.r.v0 + below->landing; // the flight from below tops out here (on the second half)
        flat(in.u0, in.u1, in.v0, arrive, y0, true, fl);
        // The first half: up to where this floor's own first flight starts, or all the way on the top floor.
        const float aEnd = up ? r.r.v0 + up->landing : in.v1;
        if (aEnd > arrive)
            flat(aU0, aU1, arrive, aEnd, y0, true, fl);
        // Underside of the landing (seen from the stair below) and its edge.
        const Finish under{common.ceiling.tex, {1.2f, 1.18f, 1.14f}, Material::Interior};
        flat(in.u0, in.u1, in.v0, arrive, y0 - plan.shell.slab, false, under);
        if (aEnd > arrive)
            flat(aU0, aU1, arrive, aEnd, y0 - plan.shell.slab, false, under);
        // Slab edges facing the well.
        quadFacing(P(bU0, arrive, y0 - plan.shell.slab), P(bU1, arrive, y0 - plan.shell.slab), P(bU1, arrive, y0), P(bU0, arrive, y0),
                   fr.dir(0, 1), fl);
        if (aEnd > arrive && aEnd < in.v1 - 0.01f)
            quadFacing(P(aU0, aEnd, y0 - plan.shell.slab), P(aU1, aEnd, y0 - plan.shell.slab), P(aU1, aEnd, y0), P(aU0, aEnd, y0),
                       fr.dir(0, 1), fl);
        if (!up) {
            // Top floor: a guard along the open well (the second half beyond the landing).
            const float gu = below->firstOnLow ? mid : mid;
            guard({gu, arrive, y0}, {gu, in.v1, y0});
        }
        (void)bU0;
    }
    void stairHallCeiling(const Room& r, const Rect& in, float y1, const Finish& c)
    {
        if (col)
            return;
        const Stair* up = stairFrom(r.floor, r.r);
        if (!up) {
            flat(in.u0, in.u1, in.v0, in.v1, y1, false, c);
            return;
        }
        // The landing above covers the front; the rest is open up the well (the floor above draws its slab).
        (void)c;
    }

    // A guard rail (a 1 m balustrade) along a line on the floor.
    void guard(glm::vec3 a, glm::vec3 b)
    {
        const Finish rail{-1, {0.18f, 0.12f, 0.08f}, Material::Interior};
        if (col) {
            beam(a, b, 0.05f, 1.0f, rail);
            return;
        }
        beam(a + glm::vec3(0, 0, 0.92f), b + glm::vec3(0, 0, 0.92f), 0.06f, 0.07f, rail);
        const float len = glm::length(glm::vec2(b - a));
        const int n = std::max(1, int(len / 0.12f));
        for (int i = 0; i <= n; ++i) {
            const glm::vec3 p = glm::mix(a, b, float(i) / float(n));
            beam(p - glm::vec3(0.0f, 0.0f, 0.0f), p + glm::vec3(0.001f, 0.001f, 0.0f), 0.025f, 0.92f, rail);
        }
    }

    // Curtains at a window: a rod over it, a pinch-pleated panel drawn back each side (hotel rooms
    // always, floor length; homes most often, the same cloth all through a flat; sill length over a
    // radiator). None in derelict, burnt or empty places, bathrooms, kitchens and halls.
    void curtains(int index, const Room& r, const Hole& h, int side, float line, float inward, float y0, float y1,
                  const std::vector<Hole>& holes, float a0, float a1, bool radiator)
    {
        const bool hotel = r.kind == RoomKind::HotelRoom;
        const bool home = r.kind == RoomKind::Bedroom || r.kind == RoomKind::Living || r.kind == RoomKind::Dining;
        if ((!hotel && !home) || r.unit < 0 || plan.condition.burnt || h.t1 - h.t0 < 0.6f)
            return;
        const Condition c = unitCondition(plan, r.unit);
        if (c.vacant || c.burnt || c.upkeep == Upkeep::Derelict)
            return;
        // One cloth per hotel (its fit-out), per flat elsewhere.
        Random cloth(hashOf(pp.lotSeed, 0xC0A7, hotel ? -1 : r.unit));
        if (!hotel && cloth.unit() > (c.upkeep >= Upkeep::Worn ? 0.75f : 0.4f))
            return;
        static const glm::vec3 cloths[] = {
            {0.62f, 0.57f, 0.5f},  // oatmeal linen
            {0.36f, 0.4f, 0.45f},  // slate
            {0.2f, 0.24f, 0.36f},  // deep blue
            {0.55f, 0.3f, 0.2f},   // rust
            {0.82f, 0.79f, 0.72f}, // cream
            {0.3f, 0.36f, 0.28f},  // moss
            {0.48f, 0.24f, 0.26f}, // wine
        };
        const glm::vec3 colour = cloths[cloth.next() % std::size(cloths)] * (surfaces().cotton >= 0 ? 1.7f : 1.0f);
        const float rodY = std::min(h.y1 + 0.13f, y1 - 0.04f);
        const float bottom = radiator ? h.y0 - 0.1f : y0 + 0.015f;
        const bool alongU = side <= 1;
        auto plan3 = [&](float t, float d, float y) { return alongU ? P(t, line + inward * d, y) : P(line + inward * d, t, y); };
        const glm::vec3 nIn = alongU ? fr.dir(0, inward) : fr.dir(inward, 0);
        const glm::vec3 tdir = alongU ? fr.dir(1, 0) : fr.dir(0, 1);
        // Clear of the doors in this wall and the face's ends.
        float lo = a0 + 0.02f, hi = a1 - 0.02f;
        for (const Hole& o : holes)
            if (o.door) {
                if (o.t1 <= h.t0) lo = std::max(lo, o.t1 + 0.1f);
                if (o.t0 >= h.t1) hi = std::min(hi, o.t0 - 0.1f);
            }
        const float r0 = std::max(lo, h.t0 - 0.24f), r1 = std::min(hi, h.t1 + 0.24f);
        // The rod, its brackets and finials (dark bronze).
        const Finish rod{-1, {0.16f, 0.13f, 0.1f}, Material::Interior};
        auto pbox3 = [&](float t0, float t1, float d0, float d1, float yy0, float yy1, const Finish& f) {
            const float m0 = line + inward * d0, m1 = line + inward * d1;
            if (alongU) box(t0, t1, std::min(m0, m1), std::max(m0, m1), yy0, yy1, f);
            else box(std::min(m0, m1), std::max(m0, m1), t0, t1, yy0, yy1, f);
        };
        pbox3(r0, r1, 0.1f, 0.12f, rodY - 0.01f, rodY + 0.01f, rod);
        for (float t : {r0 + 0.06f, r1 - 0.06f})
            pbox3(t - 0.012f, t + 0.012f, 0.0f, 0.11f, rodY - 0.006f, rodY + 0.006f, rod);
        pbox3(r0 - 0.03f, r0, 0.095f, 0.125f, rodY - 0.016f, rodY + 0.016f, rod);
        pbox3(r1, r1 + 0.03f, 0.095f, 0.125f, rodY - 0.016f, rodY + 0.016f, rod);
        // A panel: pleats 11 cm apart, the cloth hanging in deeper folds towards the hem.
        const int layer = surfaces().cotton;
        auto panel = [&](float t0, float t1, float phase) {
            if (t1 - t0 < 0.15f)
                return;
            // Five columns a pleat and seven rows: enough for the folds' shading, and light in the shadow maps.
            const int cols = std::max(8, int((t1 - t0) / 0.022f)), rows = 7;
            const float top = rodY - 0.025f;
            for (int face = 0; face < 2; ++face) {
                const uint32_t base = uint32_t(mb.vertexCount());
                for (int j = 0; j <= rows; ++j) {
                    const float fy = float(j) / float(rows), y = top + (bottom - top) * fy;
                    const float amp = 0.022f + 0.016f * fy;
                    for (int i = 0; i <= cols; ++i) {
                        const float t = t0 + (t1 - t0) * float(i) / float(cols);
                        const float k = 6.2832f / 0.11f;
                        const float a = (t - t0) * k + phase + fy * 0.6f * std::sin((t - t0) * 9.0f);
                        const float d = 0.09f + amp * std::sin(a);
                        const float slope = amp * k * std::cos(a);
                        redline::Vertex v{};
                        v.position = plan3(t, d - (face ? 0.004f : 0.0f), y);
                        v.normal = glm::normalize(nIn - tdir * slope) * (face ? -1.0f : 1.0f);
                        v.color = colour * (face ? 0.85f : 1.0f);
                        v.material = float(uint32_t(Material::Interior));
                        v.uv = glm::vec2(t * 1.6f, y * 1.6f);
                        v.layer = float(layer);
                        mb.vertex(v);
                    }
                }
                const uint32_t w = uint32_t(cols + 1);
                for (int j = 0; j < rows; ++j)
                    for (int i = 0; i < cols; ++i) {
                        const uint32_t q = base + uint32_t(j) * w + uint32_t(i);
                        // Wound to face into the room (face 0) or the window (face 1).
                        const glm::vec3 A = mb.data().vertices[q].position, B = mb.data().vertices[q + 1].position,
                                        C = mb.data().vertices[q + w].position;
                        const bool ccw = glm::dot(glm::cross(B - A, C - A), face ? -nIn : nIn) > 0.0f;
                        if (ccw) {
                            mb.addTriangle(q, q + 1, q + w + 1);
                            mb.addTriangle(q, q + w + 1, q + w);
                        } else {
                            mb.addTriangle(q, q + w + 1, q + 1);
                            mb.addTriangle(q, q + w, q + w + 1);
                        }
                    }
            }
        };
        panel(r0 + 0.02f, std::min(h.t0 + 0.16f, (h.t0 + h.t1) * 0.5f), 0.0f);
        panel(std::max(h.t1 - 0.16f, (h.t0 + h.t1) * 0.5f), r1 - 0.02f, 1.3f);
        (void)index;
    }

    // One wall face of a room, with its door and window openings.
    void wall(int index, const Room& r, const Rect& in, int side, float y0, float y1, const Palette& pl)
    {
        const bool outside = onOutside(plan, r.r, side);
        const bool alongU = side <= 1;
        const float line = side == 0 ? in.v0 : side == 1 ? in.v1 : side == 2 ? in.u0 : in.u1;
        const float planLine = side == 0 ? r.r.v0 : side == 1 ? r.r.v1 : side == 2 ? r.r.u0 : r.r.u1;
        const float a0 = alongU ? in.u0 : in.v0, a1 = alongU ? in.u1 : in.v1;
        // The face's normal points into the room.
        const glm::vec3 n = side == 0 ? fr.dir(0, 1) : side == 1 ? fr.dir(0, -1) : side == 2 ? fr.dir(1, 0) : fr.dir(-1, 0);
        std::vector<Hole> holes;
        for (const Door& d : plan.doors) {
            if (d.floor != r.floor || d.alongU != alongU || std::abs(d.line - planLine) > 0.03f)
                continue;
            if (d.a != index && d.b != index)
                continue;
            holes.push_back({d.t0, d.t1, y0, y0 + d.height, false, true});
        }
        if (!col && side >= 2) {
            // Windows onto a light court (in collision the wall stays whole: no falling in).
            const float wy0 = plan.floorY(r.floor) + plan.shell.sill;
            float sy0, sy1;
            windowSpan(plan, r.floor, sy0, sy1);
            const float wy1 = plan.floorY(r.floor) + sy1;
            const float ww = std::min(plan.shell.windowW, plan.shell.bay(2) - 0.5f) * 0.5f;
            for (float c : courtWindows(plan, index, side)) {
                Hole h{c - ww, c + ww, wy0, wy1, true, false};
                h.court = true;
                holes.push_back(h);
            }
        }
        if (outside) {
            const int ps = side; // plan side numbering matches
            const float wy0 = y0 + plan.shell.sill;
            float sy0, sy1;
            windowSpan(plan, r.floor, sy0, sy1);
            const float wy1 = std::min(y0 + sy1, y1 - 0.02f);
            const float ww = std::min(plan.shell.windowW, plan.shell.bay(ps) - 0.5f) * 0.5f;
            for (float c : windowCentres(plan.shell, ps, r.floor)) {
                if (c - ww < a0 - kExtInset - 0.01f || c + ww > a1 + kExtInset + 0.01f)
                    continue;
                bool blocked = false;
                for (const Hole& h : holes)
                    blocked = blocked || (h.door && c + ww > h.t0 && c - ww < h.t1);
                if (!blocked)
                    holes.push_back({c - ww, c + ww, wy0, wy1, true, false});
            }
            if (r.floor == 0 && plan.shell.storefront[ps]) {
                // A glass storefront: the whole front between its end piers.
                const float len = plan.shell.sideLength(ps);
                const float s0 = std::max(0.45f, a0), s1 = std::min(len - 0.45f, a1);
                std::vector<Hole> keep;
                for (const Hole& h : holes)
                    if (h.door) keep.push_back(h);
                // Glass either side of each door.
                float t = s0;
                std::sort(keep.begin(), keep.end(), [](const Hole& x, const Hole& y) { return x.t0 < y.t0; });
                std::vector<Hole> glass;
                for (const Hole& h : keep) {
                    if (h.t0 - t > 0.3f) glass.push_back({t, h.t0 - 0.08f, y0 + 0.55f, y0 + 3.0f, true, false});
                    t = h.t1 + 0.08f;
                }
                if (s1 - t > 0.3f) glass.push_back({t, s1, y0 + 0.55f, y0 + 3.0f, true, false});
                holes = keep;
                holes.insert(holes.end(), glass.begin(), glass.end());
            }
        }
        std::sort(holes.begin(), holes.end(), [](const Hole& x, const Hole& y) { return x.t0 < y.t0; });
        // Clip holes to the face.
        for (Hole& h : holes) {
            h.t0 = std::max(h.t0, a0);
            h.t1 = std::min(h.t1, a1);
        }
        Finish face = pl.wall;
        if (outside && exposedBrick(r.kind))
            face = pl.brick;
        const bool courtRoom = r.kind == RoomKind::LightCourt;
        if (courtRoom)
            face = {pl.brick.tex, pl.brick.color * 0.8f, Material::Interior};
        if (r.kind == RoomKind::Warehouse || r.kind == RoomKind::Utility || r.kind == RoomKind::StockRoom || r.kind == RoomKind::LiftShaft)
            face = outside ? pl.brick : Finish{surfaces().concreteWall, {1.0f, 1.0f, 1.0f}, Material::Interior};
        auto at = [&](float t, float y) { return alongU ? P(t, line, y) : P(line, t, y); };
        auto rect = [&](float t0, float t1, float ry0, float ry1, const Finish& f) {
            if (t1 - t0 < 1e-3f || ry1 - ry0 < 1e-3f)
                return;
            quadFacing(at(t0, ry0), at(t1, ry0), at(t1, ry1), at(t0, ry1), n, f);
        };
        // Bathrooms: tiled to 1.2 m, painted above.
        const bool wet = r.kind == RoomKind::Bath || r.kind == RoomKind::Washroom;
        const float split = wet && !col ? y0 + 1.2f : y0;
        auto band = [&](float t0, float t1, float ry0, float ry1) {
            if (split > ry0 && split < ry1) {
                rect(t0, t1, ry0, split, pl.bathTile);
                rect(t0, t1, split, ry1, face);
            } else {
                rect(t0, t1, ry0, ry1, ry1 <= split ? pl.bathTile : face);
            }
        };
        float t = a0;
        for (const Hole& h : holes) {
            if (h.t1 <= h.t0)
                continue;
            band(t, h.t0, y0, y1);
            band(h.t0, h.t1, y0, h.y0);
            band(h.t0, h.t1, h.y1, y1);
            t = std::max(t, h.t1);
        }
        band(t, a1, y0, y1);
        if (col)
            return;
        // Window reveals, inner sill and a radiator under it (pre-war flats).
        const bool oldFlat = pp.info.use == buildings::Use::TwoFlat || pp.info.use == buildings::Use::Greystone ||
                             pp.info.use == buildings::Use::Walkup || pp.info.use == buildings::Use::MixedUse;
        for (const Hole& h : holes) {
            if (!h.window || courtRoom)
                continue; // the court's side of a court window: the room draws its reveals
            const float outer = h.court ? planLine + (planLine - line)
                              : alongU ? (side == 0 ? kGlassDepth : plan.shell.D - kGlassDepth) : (side == 2 ? kGlassDepth : plan.shell.W - kGlassDepth);
            if (h.court) {
                // A double-hung sash in the opening: frame, meeting rail, no glass to see (like the facade's up close).
                const Finish sash{-1, {0.9f, 0.89f, 0.85f}, Material::Interior};
                const float m0 = std::min(planLine, outer), m1 = std::max(planLine, outer);
                const float ym = (h.y0 + h.y1) * 0.5f;
                auto bar = [&](float t0, float t1, float yy0, float yy1) {
                    if (alongU) box(t0, t1, m0, m1, yy0, yy1, sash);
                    else box(m0, m1, t0, t1, yy0, yy1, sash);
                };
                bar(h.t0, h.t0 + 0.05f, h.y0, h.y1);
                bar(h.t1 - 0.05f, h.t1, h.y0, h.y1);
                bar(h.t0, h.t1, h.y1 - 0.05f, h.y1);
                bar(h.t0, h.t1, ym - 0.03f, ym + 0.03f);
            }
            auto atd = [&](float tt, float y, float d) { return alongU ? P(tt, d, y) : P(d, tt, y); };
            const Finish rev = face;
            const glm::vec3 tdir = alongU ? fr.dir(1, 0) : fr.dir(0, 1);
            quadFacing(atd(h.t0, h.y0, line), atd(h.t0, h.y1, line), atd(h.t0, h.y1, outer), atd(h.t0, h.y0, outer), tdir, rev);
            quadFacing(atd(h.t1, h.y0, line), atd(h.t1, h.y1, line), atd(h.t1, h.y1, outer), atd(h.t1, h.y0, outer), -tdir, rev);
            quadFacing(atd(h.t0, h.y1, line), atd(h.t1, h.y1, line), atd(h.t1, h.y1, outer), atd(h.t0, h.y1, outer), glm::vec3(0, -1, 0), rev);
            // The stool (inner sill board), a little proud of the wall.
            const float inward = side == 0 || side == 2 ? 1.0f : -1.0f;
            const float d0 = outer, d1 = line + inward * 0.05f;
            const float lo = std::min(d0, d1), hi = std::max(d0, d1);
            if (alongU) box(h.t0 - 0.05f, h.t1 + 0.05f, lo, hi, h.y0 - 0.03f, h.y0, pl.trim);
            else box(lo, hi, h.t0 - 0.05f, h.t1 + 0.05f, h.y0 - 0.03f, h.y0, pl.trim);
            const bool radiator = oldFlat && h.y0 - y0 > 0.7f && r.kind != RoomKind::Bath && r.kind != RoomKind::Kitchen &&
                                  r.kind != RoomKind::StairHall && h.t1 - h.t0 > 0.8f;
            if (!h.court)
                curtains(index, r, h, side, line, inward, y0, y1, holes, a0, a1, radiator);
            if (radiator) {
                // A cast-iron radiator under the window.
                const Finish iron{-1, plan.condition.burnt ? glm::vec3(0.16f, 0.14f, 0.12f) : glm::vec3(0.62f, 0.61f, 0.57f), Material::Interior};
                const float rw = std::min(1.0f, h.t1 - h.t0 - 0.1f), c = (h.t0 + h.t1) * 0.5f;
                const float r0 = line + inward * 0.04f, r1 = line + inward * 0.2f;
                const int fins = int(rw / 0.07f);
                for (int k = 0; k < fins; ++k) {
                    const float f0 = c - rw * 0.5f + float(k) * 0.07f, f1 = f0 + 0.05f;
                    if (alongU) box(f0, f1, std::min(r0, r1), std::max(r0, r1), y0 + 0.1f, y0 + 0.68f, iron);
                    else box(std::min(r0, r1), std::max(r0, r1), f0, f1, y0 + 0.1f, y0 + 0.68f, iron);
                }
            }
        }
        // Baseboard along the bottom, broken by doors.
        const Finish& trim = pl.trim;
        float bt = a0;
        const float inward = side == 0 || side == 2 ? 1.0f : -1.0f;
        const float b0 = line, b1 = line + inward * 0.018f;
        auto skirting = [&](float t0, float t1) {
            if (t1 - t0 < 0.02f || r.kind == RoomKind::Warehouse || r.kind == RoomKind::StairHall || r.kind == RoomKind::LightCourt)
                return;
            if (alongU) box(t0, t1, std::min(b0, b1), std::max(b0, b1), y0, y0 + 0.12f, trim);
            else box(std::min(b0, b1), std::max(b0, b1), t0, t1, y0, y0 + 0.12f, trim);
        };
        for (const Hole& h : holes) {
            if (!h.door)
                continue;
            skirting(bt, h.t0 - 0.07f);
            bt = h.t1 + 0.07f;
        }
        skirting(bt, a1);
        // Crown moulding in a greystone's front rooms.
        if (pp.info.use == buildings::Use::Greystone && (r.kind == RoomKind::Living || r.kind == RoomKind::Dining)) {
            const float c0 = line, c1 = line + inward * 0.09f;
            if (alongU) box(a0, a1, std::min(c0, c1), std::max(c0, c1), y1 - 0.12f, y1, pl.trim);
            else box(std::min(c0, c1), std::max(c0, c1), a0, a1, y1 - 0.12f, y1, pl.trim);
        }
    }

    // ---- Doors: frames, and leaves for the room doors ----
    void door(const Door& d)
    {
        const Room& A = plan.rooms[size_t(d.a)];
        const float y0 = plan.floorY(d.floor);
        const bool outside = d.b < 0;
        // Wall thickness the frame spans: across the partition, or the outside wall.
        float n0, n1;
        if (outside) {
            const int side = d.alongU ? (d.line < 0.5f ? 0 : 1) : (d.line < 0.5f ? 2 : 3);
            const float len = d.alongU ? plan.shell.D : plan.shell.W;
            n0 = (side == 0 || side == 2) ? 0.0f : len - kExtInset - 0.02f;
            n1 = (side == 0 || side == 2) ? kExtInset + 0.02f : len;
        } else {
            n0 = d.line - kHalfWall - 0.018f;
            n1 = d.line + kHalfWall + 0.018f;
        }
        const Palette& pl = pal(A);
        auto frameBox = [&](float t0, float t1, float yy0, float yy1, float m0, float m1, const Finish& f) {
            if (d.alongU) box(t0, t1, m0, m1, yy0, yy1, f);
            else box(m0, m1, t0, t1, yy0, yy1, f);
        };
        if (col)
            return; // lift landing doors are solid while shut (InteriorLifts' kinematic panels)
        const float cw = 0.07f; // casing width
        const Finish casing = d.kind == DoorKind::Lift ? Finish{-1, {0.4f, 0.41f, 0.43f}, Material::Interior} : pl.trim;
        if (d.kind != DoorKind::Cased || true) {
            frameBox(d.t0 - cw, d.t0, y0, y0 + d.height + cw, n0, n1, casing);
            frameBox(d.t1, d.t1 + cw, y0, y0 + d.height + cw, n0, n1, casing);
            frameBox(d.t0, d.t1, y0 + d.height, y0 + d.height + cw, n0, n1, casing);
        }
        // Threshold.
        frameBox(d.t0, d.t1, y0, y0 + 0.012f, n0 + 0.02f, n1 - 0.02f, d.kind == DoorKind::Street ? common.marble : pl.wood);
        switch (d.kind) {
        case DoorKind::Interior: {
            // The leaf stands open against the wall, in room a.
            const glm::vec2 ca = A.r.centre();
            const float into = d.alongU ? (ca.y > d.line ? 1.0f : -1.0f) : (ca.x > d.line ? 1.0f : -1.0f);
            const float w = d.width() - 0.02f, th = 0.04f;
            const float hinge = d.t0 + 0.01f;
            const float face = d.line + into * (kHalfWall + 0.02f);
            const Finish leaf{pl.trim.tex, pl.trim.color * 0.98f, Material::Interior};
            // Swung ~90 degrees: it lies along the normal, at the hinge.
            const float l0 = std::min(face, face + into * w), l1 = std::max(face, face + into * w);
            if (d.alongU) box(hinge, hinge + th, l0, l1, y0 + 0.01f, y0 + d.height - 0.01f, leaf);
            else box(l0, l1, hinge, hinge + th, y0 + 0.01f, y0 + d.height - 0.01f, leaf);
            // Knob.
            const float kn = into * (w - 0.07f);
            // Knobs, one each face: a round rose on the leaf, a neck, a turned ball (aged brass).
            if (!col) {
                const glm::vec3 brass(0.62f, 0.49f, 0.29f);
                const float ky = y0 + 0.955f;
                auto at = [&](float t, float n) { return d.alongU ? P(t, n, ky) : P(n, t, ky); };
                const glm::vec3 across = glm::normalize(at(hinge + 1.0f, face + kn) - at(hinge, face + kn));
                const glm::vec3 sideA = glm::normalize(glm::cross(across, glm::vec3(0.0f, 1.0f, 0.0f))), sideB(0.0f, 1.0f, 0.0f);
                for (float side : {-1.0f, 1.0f}) {
                    const glm::vec3 o = at(side < 0.0f ? hinge : hinge + th, face + kn), out = across * side;
                    // (Few rings and sides: every door in a block has two, and they're drawn into the shadow maps.)
                    static const float prof[][2] = {{0.0f, 0.0f},   {0.0f, 0.027f},  {0.008f, 0.024f}, {0.011f, 0.01f},
                                                    {0.03f, 0.008f}, {0.042f, 0.022f}, {0.058f, 0.027f}, {0.07f, 0.016f},
                                                    {0.074f, 0.0f}};
                    std::vector<redline::LoftRing> rings;
                    for (const auto& r : prof)
                        rings.push_back({o + out * r[0], r[1], r[1], brass});
                    mb.loft(rings, sideA, sideB, 10, Material::Interior, false, false);
                }
            }
            break;
        }
        case DoorKind::Lift: {
            // The landing doors slide (InteriorLifts draws them); the call button beside them.
            const Finish panel{-1, {0.15f, 0.15f, 0.16f}, Material::Interior};
            const Finish glow{-1, {1.0f, 0.75f, 0.35f}, Material::Emissive};
            frameBox(d.t1 + 0.2f, d.t1 + 0.32f, y0 + 0.95f, y0 + 1.2f, n0 - 0.01f, n1 + 0.01f, panel);
            frameBox(d.t1 + 0.24f, d.t1 + 0.28f, y0 + 1.05f, y0 + 1.09f, n0 - 0.02f, n1 + 0.02f, glow);
            // The floor indicator over the doors.
            frameBox((d.t0 + d.t1) * 0.5f - 0.2f, (d.t0 + d.t1) * 0.5f + 0.2f, y0 + d.height + 0.12f, y0 + d.height + 0.24f,
                     n0 - 0.01f, n1 + 0.01f, panel);
            frameBox((d.t0 + d.t1) * 0.5f - 0.06f, (d.t0 + d.t1) * 0.5f + 0.06f, y0 + d.height + 0.15f, y0 + d.height + 0.21f,
                     n0 - 0.02f, n1 + 0.02f, Finish{-1, {1.0f, 0.3f, 0.12f}, Material::Emissive});
            break;
        }
        default:
            break; // cased openings stay open; unit, street and rear doors move (InteriorSystem)
        }
    }

    // ---- Stairs ----
    void stair(const Stair& s)
    {
        const Rect in = innerRect(plan, s.hall);
        const float mid = (in.u0 + in.u1) * 0.5f;
        const float y0 = plan.floorY(s.floor);
        const float half = s.rise * float(s.risers);
        const float vL = s.hall.v0 + s.landing; // the first step's front edge
        const float run = s.flightRun();
        const float aU0 = s.firstOnLow ? in.u0 : mid + 0.05f, aU1 = s.firstOnLow ? mid - 0.05f : in.u1;
        const float bU0 = s.firstOnLow ? mid + 0.05f : in.u0, bU1 = s.firstOnLow ? in.u1 : mid - 0.05f;
        const Finish tread = pal(plan.rooms[size_t(std::max(0, plan.roomAt(s.floor, s.hall.centre())))]).wood;
        const Finish riser{-1, {0.9f, 0.89f, 0.86f}, Material::Interior};
        const Finish under{surfaces().plaster, {1.25f, 1.23f, 1.18f}, Material::Interior};
        const Finish rail{surfaces().wood, {0.5f, 0.36f, 0.24f}, Material::Interior};
        const float hlV0 = vL + run, hlV1 = in.v1;
        // Half landing across the back.
        box(in.u0, in.u1, hlV0, hlV1, y0 + half - 0.22f, y0 + half, tread, true);
        if (col) {
            // Ramps: flight one up the first half, flight two down... up the second half to the next floor.
            ramp(aU0, aU1, vL, hlV0, y0, y0 + half);
            ramp(bU0, bU1, vL, hlV0, y0 + half * 2.0f, y0 + half);
            // The well between the flights: a rail you can't fall through.
            beam({mid, vL, y0}, {mid, hlV0, y0 + half}, 0.1f, 1.0f, rail);
            beam({mid, vL, y0 + 2.0f * half}, {mid, hlV0, y0 + half}, 0.1f, 1.0f, rail);
            return;
        }
        // Flight one: rising from vL to hlV0 on the first half.
        for (int k = 1; k < s.risers; ++k) {
            const float top = y0 + s.rise * float(k);
            const float a = vL + float(k - 1) * s.tread, b = a + s.tread;
            box(aU0, aU1, a, b, top - 0.04f, top, tread);                    // the tread
            box(aU0, aU1, a, a + 0.02f, top - s.rise, top - 0.04f, riser);  // the riser
        }
        // Flight two: from the half landing back toward the front.
        for (int k = 1; k < s.risers; ++k) {
            const float top = y0 + half + s.rise * float(k);
            const float b = hlV0 - float(k - 1) * s.tread, a = b - s.tread;
            box(bU0, bU1, a, b, top - 0.04f, top, tread);
            box(bU0, bU1, b - 0.02f, b, top - s.rise, top - 0.04f, riser);
        }
        // Soffits (the plastered undersides) and stringers.
        auto soffit = [&](float u0, float u1, float va, float ya, float vb, float yb) {
            quadFacing(P(u0, va, ya - 0.2f), P(u1, va, ya - 0.2f), P(u1, vb, yb - 0.2f), P(u0, vb, yb - 0.2f), glm::vec3(0, -1, 0), under);
            // Close the sides between the steps and the soffit.
            for (float u : {u0, u1}) {
                quadFacing(P(u, va, ya - 0.2f), P(u, vb, yb - 0.2f), P(u, vb, yb), P(u, va, ya),
                           fr.dir(u == u0 ? -1.0f : 1.0f, 0.0f), riser);
            }
        };
        soffit(aU0, aU1, vL, y0 + s.rise * 0.5f, hlV0, y0 + half);
        soffit(bU0, bU1, hlV0, y0 + half, vL, y0 + 2.0f * half - s.rise * 0.5f);
        // Handrails and balusters on the well side of each flight, and newel posts.
        const float railH = 0.9f;
        const float ua = s.firstOnLow ? aU1 - 0.04f : aU0 + 0.04f;
        const float ub = s.firstOnLow ? bU0 + 0.04f : bU1 - 0.04f;
        beam({ua, vL, y0 + railH}, {ua, hlV0, y0 + half + railH}, 0.06f, 0.07f, rail);
        beam({ub, hlV0, y0 + half + railH}, {ub, vL, y0 + 2.0f * half + railH}, 0.06f, 0.07f, rail);
        const Finish spindle{-1, {0.88f, 0.86f, 0.8f}, Material::Interior};
        for (int k = 1; k < s.risers; ++k) {
            const float va = vL + (float(k) - 0.5f) * s.tread;
            const float ya = y0 + s.rise * float(k);
            beam({ua, va, ya}, {ua + 0.0005f, va + 0.0005f, ya}, 0.03f, railH + s.rise * 0.5f, spindle);
            const float vb = hlV0 - (float(k) - 0.5f) * s.tread;
            const float yb = y0 + half + s.rise * float(k);
            beam({ub, vb, yb}, {ub + 0.0005f, vb + 0.0005f, yb}, 0.03f, railH + s.rise * 0.5f, spindle);
        }
        for (const glm::vec3 post : {glm::vec3(ua, vL - 0.05f, y0), glm::vec3(ub, vL - 0.05f, y0 + 2.0f * half)})
            box(post.x - 0.06f, post.x + 0.06f, post.y - 0.06f, post.y + 0.06f, post.z, post.z + railH + 0.15f, rail);
        // A rail across the half landing's open side.
        beam({ua, hlV0, y0 + half + railH}, {ub, hlV0, y0 + half + railH}, 0.06f, 0.07f, rail);
    }
    void ramp(float u0, float u1, float va, float vb, float ya, float yb)
    {
        const Finish f{-1, glm::vec3(1.0f), Material::Interior};
        quadFacing(P(u0, va, ya), P(u1, va, ya), P(u1, vb, yb), P(u0, vb, yb), glm::vec3(0, 1, 0), f);
    }
};

} // namespace

void buildInterior(MeshBuilder& mb, const PlacedPlan& placed, bool collision)
{
    if (!placed.valid())
        return;
    InteriorBuilder b(mb, placed, collision);
    b.build();
}

} // namespace sandbox::interiors
