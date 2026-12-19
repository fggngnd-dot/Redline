#include "buildings/WheeliesTower.h"

#include "Foliage.h"
#include "GroundMeshes.h"
#include "Signs.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <mutex>
#include <redline/MeshBuilder.h>

namespace sandbox::buildings {

namespace {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

constexpr float kPi = 3.14159265f;

// Floors per tube: rows north..south, columns west..east. Shy Town's own stepped pinwheel: every
// tube stops at a different height, climbing round the twin tubes that carry the Wheel.
const int kFloors[3][3] = {{56, 92, 74}, {108, 108, 84}, {74, 96, 56}};

const glm::vec3 kSkin{0.07f, 0.085f, 0.10f};      // graphite glass, a blue-grey cast
const glm::vec3 kAlu{0.24f, 0.25f, 0.27f};        // brushed steel fins and caps
const glm::vec3 kRedline{0.62f, 0.09f, 0.04f};    // the red stripe round the sky lobbies
const glm::vec3 kBronzePane{0.55f, 0.62f, 0.68f}; // the see-through glass seen from either side
const glm::vec3 kClearPane{0.80f, 0.88f, 0.90f};

// Mechanical floors: black louvre bands (first floor, one past the last).
const int kMech[4][2] = {{29, 32}, {62, 65}, {86, 89}, {104, 109}};

float slabY(int floor) { return float(floor - 1) * kFloorHeight; }

bool inGrid(int r, int q) { return r >= 0 && r < 3 && q >= 0 && q < 3; }

// Height of a tube's top (above the street).
float tubeTop(int r, int q)
{
    if (!inGrid(r, q))
        return 0.0f;
    const int f = kFloors[r][q];
    return f == kTopFloor ? kRoofHeight : slabY(f + 1) + 2.2f;
}

glm::vec2 tubeMin(int r, int q) { return {-kHalfBase + float(q) * kTube, -kHalfBase + float(r) * kTube}; }

// Sides: 0 north (-Z), 1 south (+Z), 2 west (-X), 3 east (+X).
const int kDr[4] = {-1, 1, 0, 0}, kDq[4] = {0, 0, -1, 1};
const glm::vec3 kOut[4] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};

// A tube side's line (local X/Z): from a to b, running along +X or +Z.
void sideLine(int r, int q, int side, glm::vec2& a, glm::vec2& b)
{
    const glm::vec2 lo = tubeMin(r, q), hi = lo + glm::vec2(kTube);
    switch (side) {
    case 0: a = {lo.x, lo.y}; b = {hi.x, lo.y}; break;
    case 1: a = {lo.x, hi.y}; b = {hi.x, hi.y}; break;
    case 2: a = {lo.x, lo.y}; b = {lo.x, hi.y}; break;
    default: a = {hi.x, lo.y}; b = {hi.x, hi.y}; break;
    }
}

struct FloorPlan {
    int floor;
    std::vector<glm::ivec2> tubes; // (r, q)
    float ceil;                    // clear height to the ceiling
    bool windows;                  // see-through glass on its outside walls
    int floorTex;                  // which floor finish (index into a small table below)
};

const std::vector<FloorPlan>& plans()
{
    static const std::vector<FloorPlan> list = {
        {1, {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2}}, 7.3f, true, 0},
        {3, {{1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2}}, 3.6f, false, 1},
        {33, {{1, 1}}, 3.4f, false, 0},
        {40, {{1, 1}, {1, 0}}, 3.0f, true, 2},
        {66, {{1, 1}}, 3.4f, false, 0},
        {70, {{1, 1}, {1, 0}, {0, 1}}, 3.0f, true, 2},
        {99, {{1, 1}, {1, 0}}, 3.4f, true, 1},
        {103, {{1, 1}, {1, 0}}, 3.7f, true, 3},
    };
    return list;
}

bool inPlan(const FloorPlan& p, int r, int q)
{
    for (const glm::ivec2& t : p.tubes)
        if (t.x == r && t.y == q)
            return true;
    return false;
}

// ---- Elevators ----------------------------------------------------------------

// The six shafts in the centre tube's core (local X/Z of the shaft's middle).
struct ShaftPlace {
    int bank, car;
    float x, z;
    float side; // doors face +Z (+1) or -Z (-1)
};
constexpr float kShaft = 3.4f;     // shaft, wall to wall
constexpr float kShaftWall = 0.15f;
constexpr float kCorridor = 1.8f;  // half width of the lift lobby between the two rows

const ShaftPlace kShafts[6] = {
    {0, 0, -6.8f, -3.5f, 1.0f}, // Skydeck express A
    {0, 1, -3.4f, -3.5f, 1.0f}, // Skydeck express B
    {1, 0, 0.0f, -3.5f, 1.0f},  // shuttle A to the sky lobbies
    {1, 1, 3.4f, -3.5f, 1.0f},  // shuttle B
    {2, 0, -3.4f, 3.5f, -1.0f}, // low-rise local (33 -> 40)
    {3, 0, 0.0f, 3.5f, -1.0f},  // high-rise local (66 -> 70, 99)
};

std::vector<BankSpec> bankSpecs()
{
    std::vector<BankSpec> banks(4);
    banks[0].name = "Skydeck express";
    banks[0].floors = {3, 103};
    banks[0].labels = {"Skydeck entrance", "103  Skydeck"};
    banks[0].cars = 2;
    banks[0].motion.maxSpeed = 8.1f; // 1,600 ft/min
    banks[0].motion.dwell = 9.0f;
    banks[1].name = "Sky lobby shuttle";
    banks[1].floors = {1, 33, 66};
    banks[1].labels = {"Lobby", "33  Sky lobby", "66  Sky lobby"};
    banks[1].cars = 2;
    banks[1].motion.maxSpeed = 7.0f;
    banks[2].name = "Floors 33-40";
    banks[2].floors = {33, 40};
    banks[2].labels = {"33  Sky lobby", "40  Brinkley & Vane"};
    banks[2].motion.maxSpeed = 4.0f;
    banks[3].name = "Floors 66-99";
    banks[3].floors = {66, 70, 99};
    banks[3].labels = {"66  Sky lobby", "70  Triple Witching", "99  The Sky Room"};
    banks[3].motion.maxSpeed = 6.0f;
    return banks;
}

// What a shaft does at a floor: 0 nothing, 1 the car passes (walled in), 2 it stops there.
int shaftAt(const std::vector<BankSpec>& banks, const ShaftPlace& s, int floor)
{
    const std::vector<int>& f = banks[size_t(s.bank)].floors;
    if (std::find(f.begin(), f.end(), floor) != f.end())
        return 2;
    return floor > f.front() && floor < f.back() ? 1 : 0;
}

// ---- Drawing helpers ------------------------------------------------------------

struct Ctx {
    MeshBuilder& mb;
    TowerFrame F;
    glm::vec3 P(float x, float y, float z) const { return F.local(x, y, z); }
};

void quadFacing(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& n,
                const glm::vec3& color, Material m)
{
    if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, color, m);
}

// A vertical rectangle on a line (local), facing n, from y0 to y1 (above the street).
void wallQuad(const Ctx& c, glm::vec2 a, glm::vec2 b, float y0, float y1, const glm::vec3& n, const glm::vec3& color,
              Material m, float push = 0.0f)
{
    const glm::vec2 o = glm::vec2(n.x, n.z) * push;
    quadFacing(c.mb, c.P(a.x + o.x, y0, a.y + o.y), c.P(b.x + o.x, y0, b.y + o.y), c.P(b.x + o.x, y1, b.y + o.y),
               c.P(a.x + o.x, y1, a.y + o.y), n, color, m);
}

void boxL(const Ctx& c, glm::vec3 lo, glm::vec3 hi, const glm::vec3& color, Material m, bool skipBottom = true)
{
    c.mb.box(c.P(lo.x, lo.y, lo.z), c.P(hi.x, hi.y, hi.z), color, m, skipBottom);
}

void floorQuad(const Ctx& c, float x0, float z0, float x1, float z1, float y, const glm::vec3& color, Material m, bool down = false)
{
    quadFacing(c.mb, c.P(x0, y, z0), c.P(x1, y, z0), c.P(x1, y, z1), c.P(x0, y, z1), {0, down ? -1.0f : 1.0f, 0}, color, m);
}

void signAt(const Ctx& c, const char* name, glm::vec3 local, const glm::vec3& out, float height, float maxWidth = 1e9f)
{
    if (const SignRef* s = signNamed(name))
        wallSign(c.mb, c.P(local.x, local.y, local.z), out, height, *s, maxWidth);
}

// Rectangle minus holes: the pieces left over (grid cut at every hole edge).
struct Rect {
    float x0, z0, x1, z1;
};
void subtractRects(const Rect& r, const std::vector<Rect>& holes, std::vector<Rect>& out)
{
    std::vector<float> xs{r.x0, r.x1}, zs{r.z0, r.z1};
    for (const Rect& h : holes) {
        if (h.x1 <= r.x0 || h.x0 >= r.x1 || h.z1 <= r.z0 || h.z0 >= r.z1)
            continue;
        xs.push_back(std::clamp(h.x0, r.x0, r.x1));
        xs.push_back(std::clamp(h.x1, r.x0, r.x1));
        zs.push_back(std::clamp(h.z0, r.z0, r.z1));
        zs.push_back(std::clamp(h.z1, r.z0, r.z1));
    }
    std::sort(xs.begin(), xs.end());
    std::sort(zs.begin(), zs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    zs.erase(std::unique(zs.begin(), zs.end()), zs.end());
    for (size_t i = 0; i + 1 < xs.size(); ++i)
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            const float mx = (xs[i] + xs[i + 1]) * 0.5f, mz = (zs[j] + zs[j + 1]) * 0.5f;
            bool hole = false;
            for (const Rect& h : holes)
                hole = hole || (mx > h.x0 && mx < h.x1 && mz > h.z0 && mz < h.z1);
            if (!hole && xs[i + 1] - xs[i] > 1e-3f && zs[j + 1] - zs[j] > 1e-3f)
                out.push_back({xs[i], zs[j], xs[i + 1], zs[j + 1]});
        }
}

// ---- What's see-through ----------------------------------------------------------

// The window bands (local heights) on a tube's side: the walkable floors' outside walls.
struct Band {
    float y0, y1;
    int floor;
};
std::vector<Band> windowBands(int r, int q, int side)
{
    std::vector<Band> out;
    const int nr = r + kDr[side], nq = q + kDq[side];
    for (const FloorPlan& p : plans()) {
        if (!p.windows || !inPlan(p, r, q))
            continue;
        const float y0 = slabY(p.floor), y1 = y0 + p.ceil;
        if (tubeTop(nr, nq) > y1 - 0.01f)
            continue; // a neighbouring tube stands there: an inside wall
        out.push_back({y0, y1, p.floor});
    }
    return out;
}

// Gaps in the lobby's glass: the doors (local, along the side's line).
struct Door {
    int r, q, side;
    float a0, a1; // along the side, from its low end (metres)
};
const Door kDoors[] = {
    {1, 0, 2, 9.4f, 13.4f},  // Wacky Drive (west), main tenant entrance
    {0, 0, 2, 9.4f, 13.4f},  // Wacky Drive, north
    {2, 0, 1, 5.0f, 9.0f},   // Jackson (south): the Skydeck entrance
    {1, 2, 3, 9.4f, 13.4f},  // Franklin (east)
    {0, 1, 0, 9.4f, 13.4f},  // Adams (north)
};

// The five Ledge boxes on the west face at floor 103 (local Z centres).
const float kLedgeZ[5] = {-8.4f, -4.2f, 0.0f, 4.2f, 8.4f};
constexpr float kLedgeWidth = 3.05f, kLedgeOut = 1.31f, kLedgeHeight = 3.05f;

// The grand stair from the lobby up to the Skydeck museum (local).
constexpr float kStairX0 = -30.0f, kStairX1 = -25.0f, kStairTopZ = 16.2f, kStairFootZ = 31.0f;

std::vector<std::pair<float, float>> bandSpans(int r, int q, int side, int floor);

// ---- Layout -------------------------------------------------------------------------

void addFitting(TowerLayout& L, FurnitureId id, float x, float y, float z, float yaw)
{
    Fitting f;
    f.model = id;
    f.position = L.frame.local(x, y, z);
    f.yaw = yaw;
    L.fittings.push_back(f);
}

TowerLayout makeLayout(const World& world)
{
    TowerLayout L;
    L.glass = [&world] { return wheeliesGlass(world); };
    const LandmarkPlacement* site = wheeliesPlacement(world);
    if (!site)
        return L;
    L.frame = wheeliesFrame(world);
    const TowerFrame& F = L.frame;
    L.banks = bankSpecs();
    for (const ShaftPlace& s : kShafts) {
        ShaftSpec sp;
        sp.bank = s.bank;
        sp.car = s.car;
        sp.doorSide = s.side;
        // The car sits toward its doors so its sill meets the landing's.
        sp.centre = F.centre + glm::vec2(s.x, s.z + s.side * 0.13f);
        L.shafts.push_back(sp);
    }
    // Rooms (lit).
    for (const FloorPlan& p : plans())
        for (const glm::ivec2& t : p.tubes) {
            TowerRoom room;
            const glm::vec2 lo = tubeMin(t.x, t.y);
            room.box.include(F.local(lo.x, slabY(p.floor), lo.y));
            room.box.include(F.local(lo.x + kTube, slabY(p.floor) + p.ceil, lo.y + kTube));
            room.daylit = p.windows;
            room.name = towerFloorName(p.floor);
            if (p.floor == 103)
                room.light = {0.95f, 0.95f, 1.0f};
            if (p.floor == 3)
                room.light = {1.0f, 0.86f, 0.7f};
            L.rooms.push_back(room);
        }
    // The Ledge.
    for (float zc : kLedgeZ) {
        LedgeBox b;
        const float y = slabY(103);
        b.floorMin = F.local(-kHalfBase - kLedgeOut, y - 0.04f, zc - kLedgeWidth * 0.5f);
        b.floorMax = F.local(-kHalfBase, y, zc + kLedgeWidth * 0.5f);
        b.height = kLedgeHeight;
        L.ledge.push_back(b);
    }
    L.wackerDoor = F.local(-kHalfBase - 4.0f, 0.0f, 0.0f);
    L.jacksonDoor = F.local(-23.0f, 0.0f, kHalfBase + 4.0f);
    L.skydeck = F.local(-12.0f, slabY(103), 6.0f);

    // Furniture.
    const float h = kPi * 0.5f;
    // Lobby: security desk sofas and plants; ticket hall chairs.
    for (int i = 0; i < 4; ++i)
        addFitting(L, FurnitureId::SofaSectional, -27.0f, 0.0f, -20.0f + float(i) * 5.0f, h);
    for (float x : {-18.0f, 18.0f})
        for (float z : {-28.0f, 28.0f})
            addFitting(L, FurnitureId::PlantCalathea, x, 0.0f, z, 0.0f);
    addFitting(L, FurnitureId::PlantFern, 26.0f, 0.0f, -6.0f, 0.0f);
    addFitting(L, FurnitureId::PlantFern, 26.0f, 0.0f, 6.0f, 0.0f);
    // Sky lobbies: benches.
    for (int fl : {33, 66}) {
        addFitting(L, FurnitureId::Sofa, -8.5f, slabY(fl), 8.8f, kPi);
        addFitting(L, FurnitureId::Sofa, 6.0f, slabY(fl), 8.8f, kPi);
        addFitting(L, FurnitureId::PlantAnthurium, 9.5f, slabY(fl), -9.5f, 0.0f);
        addFitting(L, FurnitureId::PlantAnthurium, -9.5f, slabY(fl), -9.5f, 0.0f);
    }
    // 40: Brinkley & Vane, attorneys: reception, then desks along the west windows.
    {
        const float y = slabY(40);
        addFitting(L, FurnitureId::SofaChesterfield, -14.5f, y, -7.0f, h);
        addFitting(L, FurnitureId::ArmChair, -14.5f, y, -3.0f, h);
        addFitting(L, FurnitureId::CoffeeTable, -16.0f, y, -5.0f, 0.0f);
        for (int i = 0; i < 5; ++i) {
            const float z = -9.0f + float(i) * 4.5f;
            addFitting(L, FurnitureId::OfficeDesk, -31.0f, y, z, -h);
            addFitting(L, FurnitureId::DiningChair, -32.3f, y, z, h);
            addFitting(L, FurnitureId::DeskLamp, -30.7f, y + 0.76f, z - 0.5f, -h);
            addFitting(L, FurnitureId::Bookshelf, -21.5f, y, z, h);
        }
        addFitting(L, FurnitureId::PlantFern, -24.0f, y, -10.0f, 0.0f);
    }
    // 70: Triple Witching Trading: rows of desks.
    {
        const float y = slabY(70);
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i < 6; ++i) {
                const float x = -31.0f + float(i) * 3.4f, z = -8.0f + float(row) * 4.4f;
                addFitting(L, FurnitureId::OfficeDesk, x, y, z, 0.0f);
                addFitting(L, FurnitureId::DiningChair, x, y, z + 0.9f, kPi);
            }
        for (int i = 0; i < 5; ++i)
            addFitting(L, FurnitureId::OfficeDesk, -6.0f + float(i) * 3.0f, y, -30.0f, 0.0f);
    }
    // 99: The Sky Room: round tables, a bar.
    {
        const float y = slabY(99);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) {
                const float x = -30.0f + float(i) * 6.5f, z = -7.0f + float(j) * 7.0f;
                addFitting(L, FurnitureId::RoundTable, x, y, z, 0.0f);
                for (int s = 0; s < 4; ++s) {
                    const float a = float(s) * h + 0.4f;
                    addFitting(L, FurnitureId::DiningChair, x + std::sin(a) * 1.1f, y, z + std::cos(a) * 1.1f, a + kPi);
                }
            }
        for (int i = 0; i < 5; ++i)
            addFitting(L, FurnitureId::BarStool, 6.0f, y, -9.0f + float(i) * 1.0f, -h);
    }
    // 103: the Skydeck: benches facing the glass, plants.
    {
        const float y = slabY(103);
        for (float z : {-9.0f, 9.0f})
            addFitting(L, FurnitureId::LoungeChair, -14.0f, y, z, z < 0.0f ? kPi : 0.0f);
        addFitting(L, FurnitureId::Ottoman, -20.0f, y, -9.8f, 0.0f);
        addFitting(L, FurnitureId::Ottoman, -24.0f, y, 9.8f, 0.0f);
        addFitting(L, FurnitureId::PlantCalathea, 10.0f, y, 10.0f, 0.0f);
        addFitting(L, FurnitureId::DisplayShelves, 9.5f, y, 4.0f, -h);  // gift shop
        addFitting(L, FurnitureId::DisplayShelves, 9.5f, y, 6.5f, -h);
    }

    // Glass you can't walk through: window bands, the lobby's walls, the Ledge.
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q)
            for (int side = 0; side < 4; ++side) {
                glm::vec2 a, b;
                sideLine(r, q, side, a, b);
                const glm::vec3 n = kOut[side];
                for (const Band& band : windowBands(r, q, side)) {
                    const auto spans = bandSpans(r, q, side, band.floor);
                    for (auto s : spans) {
                        const glm::vec2 dir = glm::normalize(b - a);
                        const glm::vec2 p0 = a + dir * s.first, p1 = a + dir * s.second;
                        Bounds g;
                        const glm::vec2 inward = -glm::vec2(n.x, n.z) * 0.25f;
                        g.include(F.local(p0.x, band.y0, p0.y) + glm::vec3(inward.x, 0, inward.y) * 0.2f);
                        g.include(F.local(p1.x, band.y1, p1.y) + glm::vec3(inward.x, 0, inward.y));
                        L.glassSolids.push_back(g);
                    }
                }
            }
    for (const LedgeBox& b : L.ledge) {
        const glm::vec3 lo = b.floorMin, hi = b.floorMax;
        Bounds fl;
        fl.include(lo - glm::vec3(0, 0.1f, 0));
        fl.include(hi);
        L.glassSolids.push_back(fl);
        Bounds outer, s0, s1, roof;
        outer.include({lo.x - 0.05f, hi.y, lo.z});
        outer.include({lo.x, hi.y + b.height, hi.z});
        s0.include({lo.x, hi.y, lo.z - 0.05f});
        s0.include({hi.x, hi.y + b.height, lo.z});
        s1.include({lo.x, hi.y, hi.z});
        s1.include({hi.x, hi.y + b.height, hi.z + 0.05f});
        roof.include({lo.x, hi.y + b.height, lo.z});
        roof.include({hi.x, hi.y + b.height + 0.05f, hi.z});
        for (const Bounds& x : {outer, s0, s1, roof})
            L.glassSolids.push_back(x);
    }
    return L;
}


// The stretches of a window band that are glass (doors and Ledge boxes cut out), along the side.
std::vector<std::pair<float, float>> bandSpans(int r, int q, int side, int floor)
{
    glm::vec2 a, b;
    sideLine(r, q, side, a, b);
    std::vector<std::pair<float, float>> spans{{0.0f, kTube}};
    auto cut = [&](float c0, float c1) {
        std::vector<std::pair<float, float>> next;
        for (auto s : spans) {
            if (c1 <= s.first || c0 >= s.second) {
                next.push_back(s);
                continue;
            }
            if (c0 > s.first)
                next.push_back({s.first, c0});
            if (c1 < s.second)
                next.push_back({c1, s.second});
        }
        spans = next;
    };
    if (floor == 1)
        for (const Door& d : kDoors)
            if (d.r == r && d.q == q && d.side == side)
                cut(d.a0, d.a1);
    if (floor == 103 && side == 2 && q == 0)
        for (float zc : kLedgeZ)
            cut(zc - kLedgeWidth * 0.5f - a.y, zc + kLedgeWidth * 0.5f - a.y);
    return spans;
}

// ---- The outside -------------------------------------------------------------------

void farTower(const Ctx& c)
{
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q) {
            const glm::vec2 lo = tubeMin(r, q);
            const float top = tubeTop(r, q);
            boxL(c, {lo.x, 0.0f, lo.y}, {lo.x + kTube, top, lo.y + kTube}, kSkin, Material::Glass);
            for (const auto& m : kMech) {
                const float y0 = slabY(m[0]), y1 = std::min(slabY(m[1]), top);
                if (y0 < top - 1.0f)
                    boxL(c, {lo.x - 0.2f, y0, lo.y - 0.2f}, {lo.x + kTube + 0.2f, y1, lo.y + kTube + 0.2f}, kAlu, Material::Plain);
            }
        }
}

// A square-section ring standing upright in the X/Y plane (local), centre ctr, radius R.
void ring(const Ctx& c, glm::vec3 ctr, float R, float t, float depth, const glm::vec3& color, Material m, int segs)
{
    for (int i = 0; i < segs; ++i) {
        const float a0 = 2.0f * kPi * float(i) / float(segs), a1 = 2.0f * kPi * float(i + 1) / float(segs);
        const glm::vec3 d0{std::cos(a0), std::sin(a0), 0.0f}, d1{std::cos(a1), std::sin(a1), 0.0f};
        const glm::vec3 o0 = ctr + d0 * (R + t), o1 = ctr + d1 * (R + t), i0 = ctr + d0 * (R - t), i1 = ctr + d1 * (R - t);
        const glm::vec3 zf{0, 0, depth}, mid = (d0 + d1) * 0.5f;
        auto q = [&](glm::vec3 a, glm::vec3 b, glm::vec3 cc, glm::vec3 d, glm::vec3 n) {
            quadFacing(c.mb, c.P(a.x, a.y, a.z), c.P(b.x, b.y, b.z), c.P(cc.x, cc.y, cc.z), c.P(d.x, d.y, d.z), n, color, m);
        };
        q(o0 - zf, o1 - zf, o1 + zf, o0 + zf, mid);   // outer rim
        q(i0 - zf, i1 - zf, i1 + zf, i0 + zf, -mid);  // inner rim
        q(i0 + zf, i1 + zf, o1 + zf, o0 + zf, {0, 0, 1});
        q(i0 - zf, i1 - zf, o1 - zf, o0 - zf, {0, 0, -1});
    }
}

// The crown: "the Wheel", a 34 m steel ring standing on the twin top tubes, spoked, lit red, with a
// single spire off its hub. Locals' nickname for the tower comes from the way it catches the sunset.
void crown(const Ctx& c, bool far)
{
    const float R = 17.0f, cy = kRoofHeight + R + 2.5f;
    const glm::vec3 ctr{-kTube * 0.5f, cy, 0.0f};
    const int segs = far ? 16 : 48;
    ring(c, ctr, R, 0.7f, 1.1f, kAlu * 1.3f, Material::Metal, segs);
    if (!far) {
        ring(c, ctr + glm::vec3(0, 0, 1.15f), R - 0.2f, 0.12f, 0.05f, kRedline * 1.3f, Material::Emissive, segs);
        ring(c, ctr - glm::vec3(0, 0, 1.15f), R - 0.2f, 0.12f, 0.05f, kRedline * 1.3f, Material::Emissive, segs);
        ring(c, ctr, 2.2f, 0.5f, 0.9f, kAlu, Material::Metal, 16); // the hub
        for (int i = 0; i < 12; ++i) {                              // spokes
            const float a = 2.0f * kPi * float(i) / 12.0f;
            const glm::vec3 d{std::cos(a), std::sin(a), 0.0f}, side{-d.y, d.x, 0.0f};
            const glm::vec3 p0 = ctr + d * 2.6f, p1 = ctr + d * (R - 0.6f);
            const float w = 0.18f;
            quadFacing(c.mb, c.P(p0.x - side.x * w, p0.y - side.y * w, 0.0f), c.P(p1.x - side.x * w, p1.y - side.y * w, 0.0f),
                       c.P(p1.x + side.x * w, p1.y + side.y * w, 0.0f), c.P(p0.x + side.x * w, p0.y + side.y * w, 0.0f), {0, 0, 1},
                       kAlu, Material::Metal);
            quadFacing(c.mb, c.P(p0.x - side.x * w, p0.y - side.y * w, 0.0f), c.P(p1.x - side.x * w, p1.y - side.y * w, 0.0f),
                       c.P(p1.x + side.x * w, p1.y + side.y * w, 0.0f), c.P(p0.x + side.x * w, p0.y + side.y * w, 0.0f), {0, 0, -1},
                       kAlu, Material::Metal);
        }
        // Two A-frame legs carry the ring to the roof.
        for (float x : {-R * 0.55f, R * 0.55f})
            boxL(c, {ctr.x + x - 0.6f, kRoofHeight, -1.0f}, {ctr.x + x + 0.6f, cy - R * 0.82f, 1.0f}, kAlu, Material::Metal);
    }
    // The spire, up from the top of the ring.
    c.mb.cylinder(c.P(ctr.x, cy + R, 0.0f), 0.9f, 8.0f, glm::vec3(0.8f), Material::Metal, far ? 6 : 12);
    c.mb.cylinder(c.P(ctr.x, cy + R + 8.0f, 0.0f), 0.45f, 26.0f, glm::vec3(0.85f), Material::Metal, far ? 5 : 8);
    c.mb.ellipsoid(c.P(ctr.x, cy + R + 34.3f, 0.0f), glm::vec3(0.55f), {1.0f, 0.08f, 0.05f}, Material::Emissive, 8, 5);
}

void plazaGround(const Ctx& c, const LandmarkPlacement& site)
{
    const Surfaces& sf = surfaces();
    const glm::vec2 lo = site.min, hi = site.max;
    c.mb.texture = sf.concrete;
    c.mb.box({lo.x, 0.0f, lo.y}, {hi.x, c.F.base - 0.01f, hi.y}, glm::vec3(0.9f), Material::Concrete);
    // Pink granite round the tower (not under it: the lobby has its own floor there).
    c.mb.texture = sf.sidewalk;
    const glm::vec3 granite{0.82f, 0.74f, 0.72f};
    const float x0 = c.F.centre.x - kHalfBase, x1 = c.F.centre.x + kHalfBase, z0 = c.F.centre.y - kHalfBase, z1 = c.F.centre.y + kHalfBase;
    c.mb.quadXZ(lo.x, lo.y, hi.x, z0, c.F.base, granite, Material::Concrete);
    c.mb.quadXZ(lo.x, z1, hi.x, hi.y, c.F.base, granite, Material::Concrete);
    c.mb.quadXZ(lo.x, z0, x0, z1, c.F.base, granite, Material::Concrete);
    c.mb.quadXZ(x1, z0, hi.x, z1, c.F.base, granite, Material::Concrete);
    c.mb.texture = -1;
}

void plazaDressing(const Ctx& c, const LandmarkPlacement& site)
{
    // Trees in granite planters round the tower, and the name in letters by the Wacky Drive door.
    const glm::vec2 lo = site.min - c.F.centre, hi = site.max - c.F.centre;
    int n = 0;
    for (float t = 0.12f; t < 0.95f; t += 0.16f) {
        const glm::vec2 spots[4] = {{lo.x + 6.0f, lo.y + (hi.y - lo.y) * t}, {hi.x - 6.0f, lo.y + (hi.y - lo.y) * t},
                                    {lo.x + (hi.x - lo.x) * t, lo.y + 6.0f}, {lo.x + (hi.x - lo.x) * t, hi.y - 6.0f}};
        for (const glm::vec2& p : spots) {
            if (std::abs(p.x) < kHalfBase + 5.0f && std::abs(p.y) < kHalfBase + 5.0f)
                continue;
            c.mb.texture = surfaces().limestone;
            boxL(c, {p.x - 1.4f, 0.0f, p.y - 1.4f}, {p.x + 1.4f, 0.55f, p.y + 1.4f}, glm::vec3(0.8f, 0.72f, 0.7f), Material::Concrete);
            c.mb.texture = -1;
            broadleafTree(c.mb, c.P(p.x, 0.55f, p.y), 0x57EE1ull + uint64_t(++n) * 7919ull, 0.85f, false);
        }
    }
    signAt(c, "WHEELIE'S TOWER", {-kHalfBase - 9.0f, 1.2f, -kTube * 0.5f - 6.0f}, {-1, 0, 0}, 1.1f);
    signAt(c, "SKYDECK SHY TOWN", {-24.0f, 9.4f, kHalfBase + 0.35f}, {0, 0, 1}, 1.6f);
    // Canopies over the doors.
    for (const Door& d : kDoors) {
        glm::vec2 a, b;
        sideLine(d.r, d.q, d.side, a, b);
        const glm::vec2 dir = glm::normalize(b - a), n{kOut[d.side].x, kOut[d.side].z};
        const glm::vec2 p0 = a + dir * (d.a0 - 0.6f), p1 = a + dir * (d.a1 + 0.6f);
        const glm::vec2 q0 = p0 + n * 3.2f, q1 = p1 + n * 3.2f;
        boxL(c, {std::min({p0.x, p1.x, q0.x, q1.x}), 4.6f, std::min({p0.y, p1.y, q0.y, q1.y})},
             {std::max({p0.x, p1.x, q0.x, q1.x}), 4.9f, std::max({p0.y, p1.y, q0.y, q1.y})}, kAlu, Material::Metal, false);
    }
}

// One side of one tube, from the street (or the top of the tube next door) up to its own top.
void tubeSide(const Ctx& c, int r, int q, int side)
{
    const float top = tubeTop(r, q);
    const float from = tubeTop(r + kDr[side], q + kDq[side]);
    if (top <= from + 0.01f)
        return;
    glm::vec2 a, b;
    sideLine(r, q, side, a, b);
    const glm::vec3 n = kOut[side];
    const glm::vec2 n2{n.x, n.z};
    const glm::vec2 along = glm::normalize(b - a);
    const std::vector<Band> bands = windowBands(r, q, side);

    // The skin: glass between the window bands.
    std::vector<std::pair<float, float>> runs{{from, top}};
    for (const Band& band : bands) {
        std::vector<std::pair<float, float>> next;
        for (auto s : runs) {
            if (band.y1 <= s.first || band.y0 >= s.second) {
                next.push_back(s);
                continue;
            }
            if (band.y0 > s.first)
                next.push_back({s.first, band.y0});
            if (band.y1 < s.second)
                next.push_back({band.y1, s.second});
        }
        runs = next;
    }
    for (auto s : runs)
        wallQuad(c, a, b, s.first, s.second, n, kSkin, Material::Glass);
    // Window band sills and heads: the slab edge, in black.
    for (const Band& band : bands) {
        wallQuad(c, a, b, band.y0 - 0.02f, band.y0 + 0.12f, n, kAlu, Material::Plain, 0.05f);
        // Inside: the band's reveal back to the glass line.
    }

    // Louvres at the mechanical floors.
    c.mb.texture = surfaces().shutter;
    for (const auto& m : kMech) {
        const float y0 = std::max(slabY(m[0]), from), y1 = std::min(slabY(m[1]), top - 0.6f);
        if (y1 > y0 + 0.5f)
            wallQuad(c, a, b, y0, y1, n, kAlu * 1.4f, Material::Plain, 0.06f);
    }
    c.mb.texture = -1;

    // Spandrels: a dark line at every floor.
    for (int f = 2; f <= kTopFloor + 1; ++f) {
        const float y = slabY(f);
        if (y <= from + 0.3f || y >= top - 0.8f)
            continue;
        bool inBand = false;
        for (const Band& band : bands)
            inBand = inBand || (y > band.y0 - 0.2f && y < band.y1 + 0.2f);
        bool inMech = false;
        for (const auto& m : kMech)
            inMech = inMech || (y >= slabY(m[0]) - 0.1f && y <= slabY(m[1]) + 0.1f);
        if (!inBand && !inMech)
            wallQuad(c, a, b, y - 0.42f, y + 0.18f, n, kAlu * 0.8f, Material::Plain, 0.03f);
    }

    // The redline: a lit red stripe at each sky lobby, the tower's signature at night.
    for (int f : {33, 66})
        if (slabY(f) > from + 0.3f && slabY(f) < top - 1.0f)
            wallQuad(c, a, b, slabY(f) - 0.9f, slabY(f) - 0.1f, n, kRedline, Material::Emissive, 0.08f);

    // Fins every 5 ft standing proud of the glass; heavier column covers every 15 ft.
    const float runFrom = from <= 0.01f ? 0.0f : from;
    for (int i = 0; i <= 15; ++i) {
        const bool column = i % 3 == 0;
        const float w = column ? 0.46f : 0.13f, d = column ? 0.42f : 0.3f;
        const glm::vec2 p = a + along * (float(i) * kTube / 15.0f);
        glm::vec2 lo2 = p - along * (w * 0.5f), hi2 = p + along * (w * 0.5f) + n2 * d;
        const glm::vec2 mn = glm::min(lo2, hi2), mx = glm::max(lo2, hi2);
        boxL(c, {mn.x, runFrom, mn.y}, {mx.x, top - 0.3f, mx.y}, kAlu, Material::Plain, true);
    }
}

void tubeRoof(const Ctx& c, int r, int q)
{
    const glm::vec2 lo = tubeMin(r, q);
    const float top = tubeTop(r, q);
    const Surfaces& sf = surfaces();
    c.mb.texture = sf.roofGravel;
    floorQuad(c, lo.x, lo.y, lo.x + kTube, lo.y + kTube, top, glm::vec3(0.55f), Material::Plain);
    c.mb.texture = -1;
    // Parapet (the black cap) and a window-washing rig on the tallest roofs.
    boxL(c, {lo.x - 0.3f, top - 0.6f, lo.y - 0.3f}, {lo.x + kTube + 0.3f, top + 0.9f, lo.y + 0.25f}, kAlu, Material::Plain);
    boxL(c, {lo.x - 0.3f, top - 0.6f, lo.y + kTube - 0.25f}, {lo.x + kTube + 0.3f, top + 0.9f, lo.y + kTube + 0.3f}, kAlu, Material::Plain);
    boxL(c, {lo.x - 0.3f, top - 0.6f, lo.y}, {lo.x + 0.25f, top + 0.9f, lo.y + kTube}, kAlu, Material::Plain);
    boxL(c, {lo.x + kTube - 0.25f, top - 0.6f, lo.y}, {lo.x + kTube + 0.3f, top + 0.9f, lo.y + kTube}, kAlu, Material::Plain);
    // Roof plant on the setbacks.
    if (kFloors[r][q] < kTopFloor) {
        c.mb.texture = sf.metal;
        boxL(c, {lo.x + 5.0f, top, lo.y + 6.0f}, {lo.x + 11.0f, top + 2.6f, lo.y + 13.0f}, glm::vec3(0.5f), Material::Plain);
        boxL(c, {lo.x + 13.0f, top, lo.y + 4.0f}, {lo.x + 17.5f, top + 1.8f, lo.y + 8.0f}, glm::vec3(0.55f), Material::Plain);
        c.mb.texture = -1;
    } else {
        // Window-washing rig on rails along the edge.
        boxL(c, {lo.x + 2.0f, top + 0.9f, lo.y + 1.0f}, {lo.x + 6.0f, top + 3.4f, lo.y + 3.2f}, glm::vec3(0.75f, 0.72f, 0.2f), Material::Plain);
        boxL(c, {lo.x + 3.6f, top + 3.4f, lo.y - 1.2f}, {lo.x + 4.4f, top + 3.9f, lo.y + 3.2f}, glm::vec3(0.7f, 0.68f, 0.2f), Material::Plain);
    }
}

// ---- Inside -------------------------------------------------------------------------

struct Finish {
    int tex;
    glm::vec3 color;
};

Finish floorFinish(int which)
{
    const Surfaces& sf = surfaces();
    switch (which) {
    case 0: return {sf.marble, glm::vec3(0.62f, 0.6f, 0.58f)};    // grey stone
    case 1: return {sf.wood, glm::vec3(0.75f, 0.62f, 0.5f)};      // oak boards
    case 2: return {sf.linoleum, glm::vec3(0.36f, 0.38f, 0.42f)}; // carpet tile grey-blue
    default: return {sf.floorTiles, glm::vec3(0.34f, 0.33f, 0.32f)}; // the Skydeck: dark stone
    }
}

// The holes a floor's slab and ceiling need: lift shafts that pass or stop, and the stair.
std::vector<Rect> holesAt(const std::vector<BankSpec>& banks, int floor, bool ceilingHoles)
{
    std::vector<Rect> holes;
    for (const ShaftPlace& s : kShafts) {
        const int st = shaftAt(banks, s, floor);
        // The slab is open where a car passes; where it stops, the car's floor meets the slab's, and a
        // ceiling needs a hole too (the car goes on up).
        const bool open = st == 1 || (st == 2 && (ceilingHoles ? floor != banks[size_t(s.bank)].floors.back()
                                                                : floor != banks[size_t(s.bank)].floors.front()));
        if (open) {
            const float h = kShaft * 0.5f - kShaftWall;
            holes.push_back({s.x - h, s.z - h, s.x + h, s.z + h});
        }
    }
    if (floor == 3 && !ceilingHoles)
        holes.push_back({kStairX0, kStairTopZ, kStairX1, kStairFootZ});
    return holes;
}

// A wall along X (at z) from x0 to x1, thick t toward +z, with door openings (x ranges up to doorH).
void wallX(const Ctx& c, float z, float x0, float x1, float y0, float y1, float t, std::vector<std::pair<float, float>> doors,
           float doorH, const glm::vec3& color, Material m)
{
    std::sort(doors.begin(), doors.end());
    float x = x0;
    for (auto d : doors) {
        if (d.first > x)
            boxL(c, {x, y0, z}, {d.first, y1, z + t}, color, m);
        boxL(c, {d.first, y0 + doorH, z}, {d.second, y1, z + t}, color, m);
        x = d.second;
    }
    if (x1 > x)
        boxL(c, {x, y0, z}, {x1, y1, z + t}, color, m);
}
void wallZ(const Ctx& c, float x, float z0, float z1, float y0, float y1, float t, const glm::vec3& color, Material m)
{
    boxL(c, {x, y0, z0}, {x + t, y1, z1}, color, m);
}

void coreAt(const Ctx& c, const std::vector<BankSpec>& banks, int floor, float y, float ceil)
{
    const glm::vec3 panel{0.72f, 0.7f, 0.66f};
    const Surfaces& sf = surfaces();
    for (const ShaftPlace& s : kShafts) {
        const int st = shaftAt(banks, s, floor);
        if (st == 0)
            continue;
        const float h = kShaft * 0.5f, t = kShaftWall;
        c.mb.texture = sf.marble;
        // Back and side walls.
        const float back = s.z - s.side * h;
        wallX(c, s.side > 0 ? back : back - t, s.x - h, s.x + h, y, y + ceil, t, {}, 0.0f, panel, Material::Interior);
        wallZ(c, s.x - h, s.z - h, s.z + h, y, y + ceil, t, panel, Material::Interior);
        wallZ(c, s.x + h - t, s.z - h, s.z + h, y, y + ceil, t, panel, Material::Interior);
        // Front, onto the lift lobby, with the doorway if it stops here.
        const float front = s.z + s.side * h;
        std::vector<std::pair<float, float>> doors;
        if (st == 2)
            doors.push_back({s.x - 0.7f, s.x + 0.7f});
        wallX(c, s.side > 0 ? front - t : front, s.x - h, s.x + h, y, y + ceil, t, doors, 2.4f, panel, Material::Interior);
        c.mb.texture = -1;
        if (st == 2) {
            // Steel door frame, call button, the floor indicator above.
            const float fz = front + s.side * 0.02f;
            boxL(c, {s.x - 0.82f, y, std::min(fz, fz + s.side * 0.06f)}, {s.x - 0.7f, y + 2.52f, std::max(fz, fz + s.side * 0.06f)},
                 glm::vec3(0.8f), Material::Metal);
            boxL(c, {s.x + 0.7f, y, std::min(fz, fz + s.side * 0.06f)}, {s.x + 0.82f, y + 2.52f, std::max(fz, fz + s.side * 0.06f)},
                 glm::vec3(0.8f), Material::Metal);
            boxL(c, {s.x - 0.82f, y + 2.4f, std::min(fz, fz + s.side * 0.06f)}, {s.x + 0.82f, y + 2.52f, std::max(fz, fz + s.side * 0.06f)},
                 glm::vec3(0.8f), Material::Metal);
            boxL(c, {s.x + 1.0f, y + 1.0f, std::min(fz, fz + s.side * 0.03f)}, {s.x + 1.12f, y + 1.25f, std::max(fz, fz + s.side * 0.03f)},
                 glm::vec3(0.9f, 0.85f, 0.6f), Material::Emissive);
            boxL(c, {s.x - 0.35f, y + 2.62f, std::min(fz, fz + s.side * 0.03f)}, {s.x + 0.35f, y + 2.84f, std::max(fz, fz + s.side * 0.03f)},
                 glm::vec3(0.9f, 0.35f, 0.1f), Material::Emissive);
        }
    }
}

void floorAt(const Ctx& c, const std::vector<BankSpec>& banks, const FloorPlan& p)
{
    const float y = slabY(p.floor);
    const Finish fin = floorFinish(p.floorTex);
    const Surfaces& sf = surfaces();
    const std::vector<Rect> slabHoles = holesAt(banks, p.floor, false);
    const std::vector<Rect> ceilHoles = holesAt(banks, p.floor, true);
    const glm::vec3 wallCol = p.floor == 103 ? glm::vec3(0.2f) : glm::vec3(0.86f, 0.84f, 0.8f);
    for (const glm::ivec2& t : p.tubes) {
        const glm::vec2 lo = tubeMin(t.x, t.y);
        const Rect r{lo.x, lo.y, lo.x + kTube, lo.y + kTube};
        std::vector<Rect> cells;
        subtractRects(r, slabHoles, cells);
        c.mb.texture = fin.tex;
        for (const Rect& cell : cells) {
            floorQuad(c, cell.x0, cell.z0, cell.x1, cell.z1, y, fin.color, Material::Interior);
            // The slab's underside (a ceiling seen from the floor below, if anyone looks).
            floorQuad(c, cell.x0, cell.z0, cell.x1, cell.z1, y - 0.3f, glm::vec3(0.5f), Material::Interior, true);
        }
        cells.clear();
        subtractRects(r, ceilHoles, cells);
        c.mb.texture = p.floor == 103 ? -1 : sf.ceiling;
        for (const Rect& cell : cells)
            floorQuad(c, cell.x0, cell.z0, cell.x1, cell.z1, y + p.ceil, p.floor == 103 ? glm::vec3(0.16f) : glm::vec3(0.9f),
                      Material::Interior, true);
        c.mb.texture = -1;
        // Walls where the plate ends: a tube next door that isn't part of this floor, or a blank outside wall.
        for (int side = 0; side < 4; ++side) {
            const int nr = t.x + kDr[side], nq = t.y + kDq[side];
            if (inPlan(p, nr, nq))
                continue;
            const bool neighbour = tubeTop(nr, nq) > y + p.ceil - 0.01f;
            if (!neighbour && p.windows)
                continue; // glass
            glm::vec2 a, b;
            sideLine(t.x, t.y, side, a, b);
            const glm::vec2 in = -glm::vec2(kOut[side].x, kOut[side].z) * 0.2f;
            const glm::vec2 mn = glm::min(a, b + in), mx = glm::max(a, b + in);
            c.mb.texture = sf.plaster;
            boxL(c, {mn.x, y, mn.y}, {mx.x, y + p.ceil, mx.y}, wallCol, Material::Interior);
            c.mb.texture = -1;
        }
        // Columns on the tube lines (the bundled tube's own frame shows inside).
        for (int side : {2, 3}) {
            const int nq = t.y + kDq[side];
            if (!inPlan(p, t.x, nq) || side == 2)
                continue;
            const float x = lo.x + kTube;
            for (int i = 1; i < 5; ++i) {
                const float z = lo.y + float(i) * kTube / 5.0f;
                boxL(c, {x - 0.45f, y, z - 0.45f}, {x + 0.45f, y + p.ceil, z + 0.45f}, glm::vec3(0.07f), Material::Plain);
            }
        }
        for (int side : {0, 1}) {
            const int nr = t.x + kDr[side];
            if (!inPlan(p, nr, t.y) || side == 0)
                continue;
            const float z = lo.y + kTube;
            for (int i = 1; i < 5; ++i) {
                const float x = lo.x + float(i) * kTube / 5.0f;
                boxL(c, {x - 0.45f, y, z - 0.45f}, {x + 0.45f, y + p.ceil, z + 0.45f}, glm::vec3(0.07f), Material::Plain);
            }
        }
    }
    coreAt(c, banks, p.floor, y, p.ceil);
    // Inside face of the window bands: a black sill.
    if (p.windows && p.floor != 1)
        for (const glm::ivec2& t : p.tubes)
            for (int side = 0; side < 4; ++side) {
                bool band = false;
                for (const Band& b : windowBands(t.x, t.y, side))
                    band = band || b.floor == p.floor;
                if (!band)
                    continue;
                glm::vec2 a, b;
                sideLine(t.x, t.y, side, a, b);
                const glm::vec2 in = -glm::vec2(kOut[side].x, kOut[side].z) * 0.2f;
                const glm::vec2 mn = glm::min(a, b + in), mx = glm::max(a, b + in);
                boxL(c, {mn.x, y, mn.y}, {mx.x, y + 0.08f, mx.y}, glm::vec3(0.05f), Material::Plain);
            }
}

void stair(const Ctx& c)
{
    // 45 risers of 18 cm, two flights with a landing, from the ticket hall up to the museum.
    const Surfaces& sf = surfaces();
    const int steps = 45;
    const float rise = slabY(3) / float(steps), tread = 0.3f;
    float z = kStairFootZ, yTop = 0.0f;
    c.mb.texture = sf.marble;
    for (int i = 0; i < steps; ++i) {
        yTop = rise * float(i + 1);
        float z0 = z - tread;
        if (i == 22)
            z0 = z - 1.6f; // the landing
        boxL(c, {kStairX0, 0.0f, z0}, {kStairX1, yTop, z}, glm::vec3(0.7f, 0.68f, 0.66f), Material::Interior);
        z = z0;
    }
    c.mb.texture = -1;
    // Glass-and-steel balustrades up both sides, rails round the hole upstairs.
    for (float x : {kStairX0 - 0.08f, kStairX1})
        for (int i = 0; i < 6; ++i) {
            const float t0 = float(i) / 6.0f, t1 = float(i + 1) / 6.0f;
            const float za = kStairFootZ + (kStairTopZ - kStairFootZ) * t0, zb = kStairFootZ + (kStairTopZ - kStairFootZ) * t1;
            boxL(c, {x, slabY(3) * t0 + 0.9f, std::min(za, zb)}, {x + 0.08f, slabY(3) * t1 + 1.0f, std::max(za, zb)}, glm::vec3(0.75f),
                 Material::Metal);
        }
    const float y = slabY(3);
    boxL(c, {kStairX0 - 0.1f, y, kStairTopZ}, {kStairX0, y + 1.05f, kStairFootZ}, glm::vec3(0.75f), Material::Metal);
    boxL(c, {kStairX1, y, kStairTopZ}, {kStairX1 + 0.1f, y + 1.05f, kStairFootZ}, glm::vec3(0.75f), Material::Metal);
    boxL(c, {kStairX0, y, kStairFootZ}, {kStairX1, y + 1.05f, kStairFootZ + 0.1f}, glm::vec3(0.75f), Material::Metal);
}

void lobbyDressing(const Ctx& c)
{
    const Surfaces& sf = surfaces();
    // Security desk and turnstiles in front of the lifts (west side of the core).
    c.mb.texture = sf.marble;
    boxL(c, {-17.0f, 0.0f, -4.0f}, {-15.6f, 1.1f, 4.0f}, glm::vec3(0.25f, 0.22f, 0.2f), Material::Interior);
    c.mb.texture = -1;
    for (int i = 0; i < 6; ++i) {
        const float z = -4.5f + float(i) * 1.8f;
        boxL(c, {-12.6f, 0.0f, z - 0.12f}, {-11.6f, 1.0f, z + 0.12f}, glm::vec3(0.75f), Material::Metal);
        boxL(c, {-12.4f, 0.85f, z - 0.02f}, {-11.8f, 0.92f, z + 0.02f}, glm::vec3(0.3f, 0.9f, 0.4f), Material::Emissive);
    }
    // The ticket hall on the Jackson side: counter, queue posts, the Skydeck sign.
    boxL(c, {-20.0f, 0.0f, 22.0f}, {-14.0f, 1.1f, 23.0f}, glm::vec3(0.12f), Material::Interior);
    for (int i = 0; i < 7; ++i)
        boxL(c, {-23.5f + float(i) * 1.2f, 0.0f, 27.5f}, {-23.4f + float(i) * 1.2f, 1.0f, 27.6f}, glm::vec3(0.8f), Material::Metal);
    signAt(c, "SKYDECK SHY TOWN", {-17.0f, 2.6f, 22.0f - 0.02f}, {0, 0, -1}, 0.8f);
    signAt(c, "SKYDECK SHY TOWN", {-17.0f, 2.6f, 23.0f + 0.02f}, {0, 0, 1}, 0.8f);
    signAt(c, "WHEELIE'S TOWER", {-16.9f, 0.6f, 0.0f}, {-1, 0, 0}, 0.4f);
}

void museumDressing(const Ctx& c)
{
    const float y = slabY(3);
    // The ten-foot deep-dish pizza.
    c.mb.cylinder(c.P(10.0f, y, 22.0f), 1.6f, 0.9f, glm::vec3(0.45f, 0.4f, 0.4f), Material::Interior, 24);
    c.mb.cylinder(c.P(10.0f, y + 0.9f, 22.0f), 1.52f, 0.42f, glm::vec3(0.72f, 0.48f, 0.22f), Material::Interior, 32);
    c.mb.cylinder(c.P(10.0f, y + 1.32f, 22.0f), 1.4f, 0.05f, glm::vec3(0.62f, 0.08f, 0.04f), Material::Interior, 32);
    // A hallway made like an El car: seats both sides, poles, windows painted with the city.
    for (float x : {-8.0f, 4.0f}) {
        boxL(c, {x, y, 12.2f}, {x + 12.0f, y + 0.45f, 12.8f}, glm::vec3(0.3f, 0.3f, 0.35f), Material::Interior);
        boxL(c, {x, y, 18.0f}, {x + 12.0f, y + 0.45f, 18.6f}, glm::vec3(0.3f, 0.3f, 0.35f), Material::Interior);
    }
    for (int i = 0; i < 6; ++i)
        c.mb.cylinder(c.P(-6.0f + float(i) * 3.5f, y, 15.4f), 0.03f, 2.3f, glm::vec3(0.85f), Material::Metal, 6);
    boxL(c, {-8.0f, y + 2.5f, 12.0f}, {16.0f, y + 2.6f, 18.8f}, glm::vec3(0.85f), Material::Interior);
    signAt(c, "Constantly Tardy Authority", {4.0f, y + 2.0f, 12.0f}, {0, 0, 1}, 0.32f);
    // Exhibit walls.
    signAt(c, "THE GREAT FIRE", {-20.0f, y + 2.0f, -11.2f}, {0, 0, 1}, 0.6f);
    signAt(c, "BLUES ON THE SOUTH SIDE", {20.0f, y + 2.0f, -11.2f}, {0, 0, 1}, 0.5f);
    signAt(c, "THE TALLEST IN THE WORLD", {33.9f, y + 2.0f, 8.0f}, {-1, 0, 0}, 0.5f);
    // Model of the city on a plinth.
    boxL(c, {20.0f, y, 20.0f}, {28.0f, y + 0.9f, 28.0f}, glm::vec3(0.2f), Material::Interior);
    for (int i = 0; i < 12; ++i) {
        const float bx = 20.6f + float(i % 4) * 1.9f, bz = 20.6f + float(i / 4) * 2.4f, hh = 0.2f + float((i * 7) % 5) * 0.18f;
        boxL(c, {bx, y + 0.9f, bz}, {bx + 1.2f, y + 0.9f + hh, bz + 1.5f}, glm::vec3(0.85f), Material::Interior);
    }
    boxL(c, {23.7f, y + 0.9f, 23.7f}, {24.5f, y + 2.4f, 24.5f}, glm::vec3(0.1f), Material::Interior); // the tower itself
}

void upperDressing(const Ctx& c)
{
    // Sky lobby signs, the tenants' names, the Skydeck's look.
    signAt(c, "SKY LOBBY 33", {0.0f, slabY(33) + 2.2f, -11.2f}, {0, 0, 1}, 0.7f);
    signAt(c, "SKY LOBBY 66", {0.0f, slabY(66) + 2.2f, -11.2f}, {0, 0, 1}, 0.7f);
    signAt(c, "BRINKLEY & VANE LLP", {-11.2f, slabY(40) + 1.7f, -8.0f}, {-1, 0, 0}, 0.45f);
    signAt(c, "TRIPLE WITCHING TRADING", {-11.2f, slabY(70) + 2.0f, 6.0f}, {-1, 0, 0}, 0.45f);
    signAt(c, "THE SKY ROOM", {-11.2f, slabY(99) + 2.2f, 6.0f}, {-1, 0, 0}, 0.55f);
    // Trading floor: two monitors per desk, glowing.
    const float y70 = slabY(70);
    for (int row = 0; row < 4; ++row)
        for (int i = 0; i < 6; ++i) {
            const float x = -31.0f + float(i) * 3.4f, z = -8.0f + float(row) * 4.4f;
            for (float dx : {-0.35f, 0.35f})
                boxL(c, {x + dx - 0.27f, y70 + 0.8f, z - 0.32f}, {x + dx + 0.27f, y70 + 1.15f, z - 0.29f}, glm::vec3(0.25f, 0.55f, 0.7f),
                     Material::Emissive);
        }
    // The Sky Room's bar.
    const float y99 = slabY(99);
    boxL(c, {6.8f, y99, -10.0f}, {7.8f, y99 + 1.1f, -4.0f}, glm::vec3(0.12f, 0.08f, 0.06f), Material::Interior);
    // The Skydeck: touchscreens on the columns, the gift shop counter, the Ledge signs.
    const float y = slabY(103);
    for (int i = 1; i < 5; ++i) {
        const float z = -kTube * 0.5f + float(i) * kTube / 5.0f;
        boxL(c, {-11.43f - 0.5f, y + 1.0f, z - 0.3f}, {-11.43f - 0.46f, y + 1.6f, z + 0.3f}, glm::vec3(0.3f, 0.45f, 0.6f), Material::Emissive);
    }
    boxL(c, {7.0f, y, 8.0f}, {10.5f, y + 1.0f, 9.0f}, glm::vec3(0.1f), Material::Interior);
    signAt(c, "THE LEDGE", {-24.0f, y + 3.2f, 0.0f}, {1, 0, 0}, 0.35f);
    signAt(c, "SKYDECK SHY TOWN", {5.2f, y + 2.6f, 1.75f}, {0, 0, -1}, 0.45f);
}

void ledgeFrames(const Ctx& c)
{
    const float y = slabY(103);
    for (float zc : kLedgeZ) {
        const float x0 = -kHalfBase - kLedgeOut, x1 = -kHalfBase, z0 = zc - kLedgeWidth * 0.5f, z1 = zc + kLedgeWidth * 0.5f;
        const float e = 0.06f;
        // The steel frame: the box's edges.
        boxL(c, {x0 - e, y - 0.12f, z0 - e}, {x1, y, z0}, kAlu, Material::Metal, false);
        boxL(c, {x0 - e, y - 0.12f, z1}, {x1, y, z1 + e}, kAlu, Material::Metal, false);
        boxL(c, {x0 - e, y - 0.12f, z0}, {x0, y, z1}, kAlu, Material::Metal, false);
        boxL(c, {x0 - e, y + kLedgeHeight, z0 - e}, {x1, y + kLedgeHeight + e, z1 + e}, kAlu * 0.6f, Material::Metal, false);
        for (float z : {z0 - e, z1})
            boxL(c, {x0 - e, y, z}, {x0, y + kLedgeHeight, z + e}, kAlu, Material::Metal, false);
    }
}

} // namespace

// ---- Public -------------------------------------------------------------------------

int tubeFloors(int r, int q) { return inGrid(r, q) ? kFloors[r][q] : 0; }
bool tubeAt(int r, int q, int floor) { return inGrid(r, q) && floor <= kFloors[r][q]; }

const LandmarkPlacement* wheeliesPlacement(const World& world)
{
    for (const LandmarkPlacement& l : world.landmarks())
        if (l.id == LandmarkId::WheeliesTower)
            return &l;
    return nullptr;
}

TowerFrame wheeliesFrame(const World& world)
{
    TowerFrame f;
    if (const LandmarkPlacement* l = wheeliesPlacement(world)) {
        f.centre = (l->min + l->max) * 0.5f;
        f.base = world.settings().kerbHeight;
    }
    return f;
}

const TowerLayout& wheeliesLayout(const World& world)
{
    // One layout per world (worlds are few and live long); built on first use, from any thread.
    static std::mutex lock;
    static std::vector<std::pair<const World*, std::unique_ptr<TowerLayout>>> cache;
    std::lock_guard<std::mutex> g(lock);
    for (auto& e : cache)
        if (e.first == &world)
            return *e.second;
    cache.push_back({&world, std::make_unique<TowerLayout>(makeLayout(world))});
    return *cache.back().second;
}

void buildWheeliesTower(MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far)
{
    const Ctx c{mb, wheeliesFrame(world)};
    plazaGround(c, site);
    if (far) {
        farTower(c);
        crown(c, true);
        return;
    }
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q) {
            for (int side = 0; side < 4; ++side)
                tubeSide(c, r, q, side);
            tubeRoof(c, r, q);
        }
    crown(c, false);
    plazaDressing(c, site);
}

void buildWheeliesInteriors(MeshBuilder& mb, const World& world, const LandmarkPlacement& site)
{
    (void)site;
    const Ctx c{mb, wheeliesFrame(world)};
    const std::vector<BankSpec> banks = bankSpecs();
    for (const FloorPlan& p : plans())
        floorAt(c, banks, p);
    stair(c);
    lobbyDressing(c);
    museumDressing(c);
    upperDressing(c);
    ledgeFrames(c);
}

MeshData wheeliesGlass(const World& world)
{
    MeshBuilder mb;
    if (!wheeliesPlacement(world))
        return std::move(mb.data());
    const Ctx c{mb, wheeliesFrame(world)};
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q)
            for (int side = 0; side < 4; ++side) {
                glm::vec2 a, b;
                sideLine(r, q, side, a, b);
                const glm::vec2 along = glm::normalize(b - a);
                const glm::vec3 n = kOut[side];
                for (const Band& band : windowBands(r, q, side))
                    for (auto s : bandSpans(r, q, side, band.floor)) {
                        const glm::vec2 p0 = a + along * s.first, p1 = a + along * s.second;
                        const glm::vec3 tint = band.floor == 1 ? kClearPane : kBronzePane;
                        wallQuad(c, p0, p1, band.y0, band.y1, n, tint, Material::Glass);
                        wallQuad(c, p0, p1, band.y0, band.y1, -n, tint, Material::Glass, -0.01f);
                    }
            }
    // The Ledge: floor, three walls and a roof, all glass.
    const float y = slabY(103);
    for (float zc : kLedgeZ) {
        const float x0 = -kHalfBase - kLedgeOut, x1 = -kHalfBase, z0 = zc - kLedgeWidth * 0.5f, z1 = zc + kLedgeWidth * 0.5f;
        const glm::vec3 t = kClearPane;
        for (float s : {1.0f, -1.0f}) {
            floorQuad(c, x0, z0, x1, z1, y, t, Material::Glass, s < 0.0f);
            floorQuad(c, x0, z0, x1, z1, y + kLedgeHeight, t, Material::Glass, s > 0.0f);
            wallQuad(c, {x0, z0}, {x0, z1}, y, y + kLedgeHeight, glm::vec3(-1, 0, 0) * s, t, Material::Glass);
            wallQuad(c, {x0, z0}, {x1, z0}, y, y + kLedgeHeight, glm::vec3(0, 0, -1) * s, t, Material::Glass);
            wallQuad(c, {x0, z1}, {x1, z1}, y, y + kLedgeHeight, glm::vec3(0, 0, 1) * s, t, Material::Glass);
        }
    }
    return std::move(mb.data());
}

void wheeliesColliders(const World& world, std::vector<Bounds>& out)
{
    if (!wheeliesPlacement(world))
        return;
    const TowerLayout& L = wheeliesLayout(world);
    out.insert(out.end(), L.glassSolids.begin(), L.glassSolids.end());
    for (const Fitting& f : L.fittings) {
        Bounds b = fittingBounds(f);
        if (furnitureInfo(f.model).hangs)
            continue;
        b.max.y = std::min(b.max.y, b.min.y + 2.2f);
        out.push_back(b);
    }
}

int towerFloorAt(const World& world, const glm::vec3& p)
{
    if (!wheeliesPlacement(world))
        return 0;
    const TowerFrame F = wheeliesFrame(world);
    const glm::vec2 d{p.x - F.centre.x, p.z - F.centre.y};
    if (std::abs(d.x) > kHalfBase + kLedgeOut + 0.2f || std::abs(d.y) > kHalfBase)
        return 0;
    const float y = p.y - F.base;
    for (const FloorPlan& fp : plans()) {
        const float y0 = slabY(fp.floor);
        if (y > y0 - 0.6f && y < y0 + fp.ceil)
            return fp.floor;
    }
    return -1; // inside the tower, between the walkable floors (a lift car in its shaft)
}

const char* towerFloorName(int floor)
{
    switch (floor) {
    case 1: return "Lobby";
    case 3: return "Skydeck entrance";
    case 33: return "Sky lobby 33";
    case 40: return "Brinkley & Vane LLP";
    case 66: return "Sky lobby 66";
    case 70: return "Triple Witching Trading";
    case 99: return "The Sky Room";
    case 103: return "Skydeck";
    default: return "";
    }
}

} // namespace sandbox::buildings
