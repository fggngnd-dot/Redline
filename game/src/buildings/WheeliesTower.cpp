#include "buildings/WheeliesTower.h"
#include "buildings/SentinelBase.h"
#include "buildings/TowerDraw.h"

#include "Foliage.h"
#include "Random.h"
#include "motion/Activities.h"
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

// Floors per tube: rows north..south, columns west..east. As the real bundled tube (SOM, Bruce
// Graham and Fazlur Khan, 1973): the northwest and southeast tubes stop at 50, the northeast and
// southwest at 66, the north, east and south at 90, and the west and centre tubes go on to 108.
const int kFloors[3][3] = {{50, 90, 66}, {108, 108, 90}, {66, 90, 50}};

const glm::vec3 kSkin{0.085f, 0.068f, 0.05f};     // bronze-tinted glass: reads near black, warm at sunset
const glm::vec3 kAlu{0.045f, 0.045f, 0.05f};      // black anodised aluminium (28 acres of it)
const glm::vec3 kBronzePane{0.66f, 0.55f, 0.43f}; // the see-through bronze glass seen from either side
const glm::vec3 kClearPane{0.80f, 0.88f, 0.90f};

// Mechanical floors behind black louvre bands, hiding the belt trusses (first floor, one past the
// last): 29-32, 64-65, 88-89 and 104-108.
const int kMech[4][2] = {{29, 33}, {64, 66}, {88, 90}, {104, 109}};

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
// The Franklin lobby's speed gates (franklinLobby): their line and length.
constexpr float kGateX = 18.0f, kGateLen = 1.6f;
std::vector<float> gateCabinets() // cabinets at +-0.75 (the wide lane between), then every 1.1 m
{
    std::vector<float> zs;
    for (int k = 4; k >= 0; --k)
        zs.push_back(-0.75f - 1.1f * float(k));
    for (int k = 0; k <= 4; ++k)
        zs.push_back(0.75f + 1.1f * float(k));
    return zs;
}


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
    // From the Skydeck experience two levels underground straight to 103, as the real tower's.
    banks[0].floors = {kFloorLL2, 103};
    banks[0].labels = {"LL2  Skydeck entrance", "103  Skydeck"};
    banks[0].heights = {kLL2};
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

using draw::Ctx;
using draw::quadFacing;
using draw::wallQuad;
using draw::boxL;
using draw::floorQuad;
using draw::signAt;
using draw::Rect;
using draw::subtractRects;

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
    {1, 0, 2, 0.5f, 22.36f}, // Wacky Drive (west): the main entrance, open across the tube's five bays
    {1, 2, 3, 9.4f, 13.4f},  // Franklin (east)
    {0, 1, 0, 9.4f, 13.4f},  // Adams (north)
    {2, 0, 1, 5.0f, 9.0f},   // through to the Ledger's Skydeck hall (inside the annex)
    {2, 1, 1, 8.5f, 14.4f},  // through to the Ledger's atrium
};

// The five Ledge boxes on the west face at floor 103 (local Z centres): one in each column bay.
// Each 3.2 m wide, 1.3 m (4.3 ft) out, 3.05 m (10 ft) high: three 12 mm low-iron lites laminated,
// a sacrificial 6 mm layer on the floor, hung from 5.5 m beams in the ceiling.
const float kLedgeZ[5] = {-kTube * 0.4f, -kTube * 0.2f, 0.0f, kTube * 0.2f, kTube * 0.4f};
constexpr float kLedgeWidth = 3.2f, kLedgeOut = 1.31f, kLedgeHeight = 3.05f;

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

void skydeckDressing(const Ctx& c);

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
    // Rooms (lit): each floor's tubes in as few boxes as cover them (runs along a row, rows
    // with the same run joined). One box per tube was 9 to a floor, and the renderer takes only
    // the nearest few: walking about, rooms dropped out and came back, and the columns and
    // floors at their edges flicked between room light and the sun's.
    for (const FloorPlan& p : plans()) {
        std::vector<glm::ivec3> runs; // (r0, q0, q1), then r1 in a second list
        std::vector<int> rowEnd;
        for (int r = 0; r < 3; ++r) {
            std::vector<int> qs;
            for (const glm::ivec2& t : p.tubes)
                if (t.x == r)
                    qs.push_back(t.y);
            std::sort(qs.begin(), qs.end());
            for (size_t i = 0; i < qs.size();) {
                size_t j = i;
                while (j + 1 < qs.size() && qs[j + 1] == qs[j] + 1)
                    ++j;
                bool joined = false;
                for (size_t k = 0; k < runs.size(); ++k)
                    if (rowEnd[k] == r - 1 && runs[k].y == qs[i] && runs[k].z == qs[j]) {
                        rowEnd[k] = r;
                        joined = true;
                        break;
                    }
                if (!joined) {
                    runs.push_back({r, qs[i], qs[j]});
                    rowEnd.push_back(r);
                }
                i = j + 1;
            }
        }
        for (size_t k = 0; k < runs.size(); ++k) {
            TowerRoom room;
            const glm::vec2 lo = tubeMin(runs[k].x, runs[k].y), hi = tubeMin(rowEnd[k], runs[k].z) + glm::vec2(kTube);
            room.box.include(F.local(lo.x, slabY(p.floor), lo.y));
            room.box.include(F.local(hi.x, slabY(p.floor) + p.ceil, hi.y));
            room.daylit = p.windows;
            room.name = towerFloorName(p.floor);
            if (p.floor == 103)
                room.light = {0.34f, 0.34f, 0.37f}; // dim: its windows, spots, screens and cove light light it
            L.rooms.push_back(room);
        }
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
    // The Skydeck's door on Jackson is in the Ledger's south face (SentinelBase.cpp: Plan).
    L.jacksonDoor = F.local(-27.0f, 0.0f, std::min(site->max.y - F.centre.y - 4.0f, kHalfBase + 27.0f) + 4.0f);
    L.skydeck = F.local(-12.0f, slabY(103), 6.0f);

    // Furniture.
    const float h = kPi * 0.5f;
    // The base: the Ledger, the basement, the Wacker gallery (SentinelBase.cpp).
    addBaseLayout(L, site->min - F.centre, site->max - F.centre);
    { // The Skydeck's lamps: draw its dressing once more into a scratch mesh, keeping the lights.
        MeshBuilder scratch;
        setLampSinks(&L.lamps, &L.dayLamps, &L.nightLamps);
        skydeckDressing(Ctx{scratch, F});
        setLampSinks(nullptr);
    }
    { // Skydeck visitors: a jump for the camera before the backdrop, people at the glass.
        const float y = slabY(103), q = kPi * 0.5f;
        auto visitor = [&](float x, float z, float yaw, int look, motion::Activity a) {
            TowerLayout::Visitor v;
            v.post.feet = F.local(x, y, z);
            v.post.yaw = yaw;
            v.post.look = look;
            v.activity = int(a);
            L.visitors.push_back(v);
        };
        visitor(4.9f, -2.3f, q, 6, motion::Activity::Wave);
        visitor(8.6f, -2.0f, -q, 19, motion::Activity::PhoneText);
        visitor(-3.0f, -10.0f, kPi, 27, motion::Activity::Wait);
        visitor(-16.0f, 10.0f, 0.0f, 12, motion::Activity::Talk);
        visitor(-15.2f, 10.2f, -0.5f, 35, motion::Activity::Listen);
        visitor(-30.0f, -4.0f, -q, 22, motion::Activity::PhoneText);
    }
    // Lobby plants.
    for (float x : {-8.0f, 18.0f})
        for (float z : {-28.0f, 28.0f})
            addFitting(L, FurnitureId::PlantCalathea, x, 0.0f, z, 0.0f);
    addFitting(L, FurnitureId::PlantFern, 30.5f, 0.0f, -8.5f, 0.0f); // either side of the Franklin doors
    addFitting(L, FurnitureId::PlantFern, 30.5f, 0.0f, 8.5f, 0.0f);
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
        addFitting(L, FurnitureId::ModernCoffeeTable, -16.0f, y, -5.0f, 0.0f); // (a carved teal one stood here)
        for (int i = 0; i < 5; ++i) {
            const float z = -9.0f + float(i) * 4.5f;
            addFitting(L, FurnitureId::OfficeDesk, -31.0f, y, z, -h);
            addFitting(L, FurnitureId::DiningChair, -32.3f, y, z, h);
            addFitting(L, FurnitureId::DeskLamp, -30.7f, y + 0.76f, z - 0.5f, -h);
        }
        // The firm's books along the blind north wall (they stood loose in a row mid-floor).
        for (int i = 0; i < 4; ++i)
            addFitting(L, FurnitureId::Bookshelf, -30.0f + float(i) * 1.42f, y, -10.9f, 0.0f); // clear of the fern at -24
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
    // 103: the Skydeck: nothing low by the glass (as the 2021 refit); a plant, the gift shop.
    {
        const float y = slabY(103);
        addFitting(L, FurnitureId::PlantCalathea, 10.0f, y, 10.0f, 0.0f);
        for (int i = 0; i < 3; ++i) // at the lounge's bar (skydeckDressing)
            addFitting(L, FurnitureId::BarStool, 7.75f, y, 4.2f + float(i) * 0.9f, h);
    }

    // Glass you can't walk through: the Franklin lobby's balustrades either side of the gates.
    for (float sgn : {-1.0f, 1.0f}) {
        Bounds g;
        g.include(F.local(kGateX - 0.05f, 0.0f, sgn * 5.25f));
        g.include(F.local(kGateX + 0.05f, 1.1f, sgn * (kTube * 0.5f)));
        L.glassSolids.push_back(g);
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

// The two broadcast masts on the roof of the twin top tubes, as the real tower's (added 1982; the
// west one lengthened in 2000): the west mast's tip 527 m above the street (1,729 ft), the east's
// 520 m. Each is a white steel tube stepping in as it climbs, ringed with platforms, a spiked
// lightning deterrent near the top, and aircraft strobes; floodlit in colours at night.
void mast(const Ctx& c, glm::vec2 at, float tip, bool far, uint64_t seed)
{
    const glm::vec3 white{0.78f, 0.79f, 0.8f}, steel{0.5f, 0.51f, 0.53f};
    const float roof = kRoofHeight + 1.0f;
    const int seg = far ? 6 : 16;
    // The base: a black steel plinth over the roof's plant, then the mast in four stages.
    boxL(c, {at.x - 3.2f, kRoofHeight - 0.6f, at.y - 3.2f}, {at.x + 3.2f, roof + 3.0f, at.y + 3.2f}, kAlu, Material::Plain);
    const float len = tip - roof - 3.0f;
    const float frac[4] = {0.34f, 0.28f, 0.22f, 0.16f};
    const float rad[4] = {1.45f, 1.05f, 0.68f, 0.32f};
    float y = roof + 3.0f;
    for (int i = 0; i < 4; ++i) {
        const float h = len * frac[i];
        c.mb.cylinder(c.P(at.x, y, at.y), rad[i], h, white, Material::Metal, seg, false, true);
        if (!far) {
            // A walkway ring at each step, and the climbing ladder's cage up one side.
            c.mb.cylinder(c.P(at.x, y + h - 0.25f, at.y), rad[i] + 0.55f, 0.18f, steel, Material::Metal, seg);
            boxL(c, {at.x + rad[i] - 0.05f, y, at.y - 0.25f}, {at.x + rad[i] + 0.35f, y + h, at.y + 0.25f}, steel, Material::Metal);
            // Dish and panel antennas bolted on the lower stages.
            if (i < 2)
                for (int k = 0; k < 3; ++k) {
                    const float a = float(k) * 2.094f + float(i) * 0.7f + float(seed % 7) * 0.3f;
                    const glm::vec2 d{std::cos(a), std::sin(a)};
                    const glm::vec2 p = at + d * (rad[i] + 0.35f);
                    c.mb.ellipsoid(c.P(p.x, y + h * 0.55f, p.y), glm::vec3(0.5f, 1.1f, 0.5f), white * 0.95f, Material::Plain, 8, 6);
                }
        }
        y += h;
    }
    if (!far) {
        // The spiked ring that keeps lightning off the strobes.
        const float ry = tip - 6.0f;
        c.mb.cylinder(c.P(at.x, ry, at.y), 1.6f, 0.12f, steel, Material::Metal, 20);
        for (int k = 0; k < 16; ++k) {
            const float a = float(k) * 0.3927f;
            const glm::vec2 p = at + glm::vec2(std::cos(a), std::sin(a)) * 1.6f;
            c.mb.cylinder(c.P(p.x, ry, p.y), 0.025f, 0.9f, steel, Material::Metal, 4);
        }
    }
    // Aircraft strobes: the tip, and a ring halfway up (red, seen at night from the whole city).
    c.mb.ellipsoid(c.P(at.x, tip + 0.2f, at.y), glm::vec3(0.35f), {1.0f, 0.95f, 0.9f}, Material::Emissive, 8, 5);
    for (float t : {0.5f, 0.78f}) {
        const float yy = roof + 3.0f + len * t;
        for (int k = 0; k < 4; ++k) {
            const float a = float(k) * 1.5708f;
            const glm::vec2 p = at + glm::vec2(std::cos(a), std::sin(a)) * (t < 0.6f ? 1.2f : 0.8f);
            c.mb.ellipsoid(c.P(p.x, yy, p.y), glm::vec3(0.22f), {1.0f, 0.06f, 0.04f}, Material::Emissive, 6, 4);
        }
    }
}

void antennas(const Ctx& c, bool far)
{
    // One mast on each of the two top tubes, standing a little in from the outer parapets.
    mast(c, {-kTube - 1.5f, 0.0f}, 527.0f, far, 1);
    mast(c, {1.5f, 0.0f}, 520.3f, far, 2);
}

// Robot window washers parked on the roofs (the real tower has six: two on the 50th-floor
// setbacks, two on the 66th, one on the 90th and one on top), each on rails round the edge.
void windowWasher(const Ctx& c, int r, int q)
{
    const glm::vec2 lo = tubeMin(r, q);
    const float top = tubeTop(r, q) + 0.9f;
    const glm::vec3 body{0.82f, 0.82f, 0.78f}, rail{0.3f, 0.3f, 0.32f};
    // It parks on the tube's outer (north or south) edge, its boom out over the drop.
    const float s = r == 2 ? -1.0f : 1.0f;           // +1: the edge is the tube's north side
    const float edge = r == 2 ? lo.y + kTube : lo.y;
    auto zz = [&](float in) { return edge + s * in; }; // in metres from the edge, inward
    auto zbox = [&](float x0, float y0, float in0, float x1, float y1, float in1, const glm::vec3& col, bool bottom) {
        boxL(c, {x0, y0, std::min(zz(in0), zz(in1))}, {x1, y1, std::max(zz(in0), zz(in1))}, col, Material::Plain, !bottom);
    };
    zbox(lo.x + 0.6f, top, 0.6f, lo.x + kTube - 0.6f, top + 0.15f, 0.9f, rail, false);
    zbox(lo.x + 0.6f, top, 3.4f, lo.x + kTube - 0.6f, top + 0.15f, 3.7f, rail, false);
    const float x = lo.x + 4.0f + float((r * 3 + q) % 3) * 4.0f;
    zbox(x, top + 0.15f, 0.4f, x + 3.2f, top + 2.6f, 3.9f, body, false);
    zbox(x + 1.2f, top + 2.6f, -1.6f, x + 2.0f, top + 3.0f, 3.6f, body * 0.9f, false);
    zbox(x + 0.2f, top - 1.6f, -1.9f, x + 3.0f, top - 0.6f, -1.2f, body, true);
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

    // Fins every 5 ft standing proud of the glass; heavier column covers every 15 ft.
    const float runFrom = from <= 0.01f ? 0.0f : from;
    for (int i = 0; i <= 15; ++i) {
        const bool column = i % 3 == 0;
        const float w = column ? 0.46f : 0.13f, d = column ? 0.42f : 0.3f;
        const glm::vec2 p = a + along * (float(i) * kTube / 15.0f);
        glm::vec2 lo2 = p - along * (w * 0.5f), hi2 = p + along * (w * 0.5f) + n2 * d;
        const glm::vec2 mn = glm::min(lo2, hi2), mx = glm::max(lo2, hi2);
        // At the Skydeck (floor 103) the light fins stop short: just a slim mullion between its
        // panes, so the glass reads wide and clear from inside (the real deck's big lights of glass).
        const float d0 = slabY(103) - 0.3f, d1 = slabY(104) - 0.42f; // (the fins below stop under the deck's floor: no stubs at the glass foot)
        // In the Wacker portal the light fins start over its head: nothing stands in front of the
        // grand stair but the big columns (as the real entrance).
        const float at = float(i) * kTube / 15.0f;
        const bool portal = r == 1 && q == 0 && side == 2 && !column && at > 0.1f && at < kTube - 0.1f;
        const float finFrom = portal ? 9.6f : runFrom;
        if (runFrom < d0 && top - 0.3f > d1) {
            boxL(c, {mn.x, finFrom, mn.y}, {mx.x, d0, mx.y}, kAlu, Material::Plain, true);
            boxL(c, {mn.x, d1, mn.y}, {mx.x, top - 0.3f, mx.y}, kAlu, Material::Plain, false);
            // (A column's cover goes on through, but shallow here, so it doesn't fill the view sideways.)
            const float half = column ? w * 0.5f : 0.025f, deep = column ? 0.1f : 0.06f;
            const glm::vec2 s0 = p - along * half, s1 = p + along * half + n2 * deep;
            boxL(c, {std::min(s0.x, s1.x), d0, std::min(s0.y, s1.y)}, {std::max(s0.x, s1.x), d1, std::max(s0.y, s1.y)}, kAlu * 0.6f, Material::Plain, true);
            continue;
        }
        boxL(c, {mn.x, finFrom, mn.y}, {mx.x, top - 0.3f, mx.y}, kAlu, Material::Plain, true);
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
    case 1: return {sf.wood, glm::vec3(0.5f, 0.56f, 0.7f)};       // oak boards (the wood sheet is orange: tinted cool to read as oak)
    case 2: return {-1, glm::vec3(0.3f, 0.32f, 0.36f)}; // carpet tile grey-blue (the linoleum sheet read brown)
    default: return {surfaces().concrete, glm::vec3(0.6f, 0.61f, 0.64f)}; // the Skydeck: worn grey concrete-look floor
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
    // The Skydeck floors (103 and the museum's lift lobby, LL2) are dark, as the 2021 refit: no
    // stone on the core there.
    const bool dark = floor == 103 || floor == kFloorLL2;
    const glm::vec3 panel = dark ? glm::vec3(0.06f, 0.06f, 0.07f) : glm::vec3(0.84f, 0.82f, 0.78f);
    for (const ShaftPlace& s : kShafts) {
        const int st = shaftAt(banks, s, floor);
        if (st == 0)
            continue;
        const float h = kShaft * 0.5f, t = kShaftWall;
        c.mb.texture = dark ? -1 : surfaces().travertine; // the 1973 vein-cut travertine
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
            // The hall lantern beside the head of the frame: a slim bronze case, its up and down
            // lenses (the up one green, the down one amber), as the tower's own lift lobbies.
            const float lx = s.x - 1.15f, fz2 = fz + s.side * 0.04f;
            boxL(c, {lx - 0.09f, y + 2.0f, std::min(fz, fz2)}, {lx + 0.09f, y + 2.55f, std::max(fz, fz2)}, glm::vec3(0.32f, 0.24f, 0.14f), Material::Metal);
            const float lz0 = std::min(fz2, fz2 + s.side * 0.005f), lz1 = std::max(fz2, fz2 + s.side * 0.005f);
            boxL(c, {lx - 0.05f, y + 2.31f, lz0}, {lx + 0.05f, y + 2.47f, lz1}, glm::vec3(0.3f, 0.75f, 0.4f) * 0.8f, Material::Emissive);
            boxL(c, {lx - 0.05f, y + 2.08f, lz0}, {lx + 0.05f, y + 2.24f, lz1}, glm::vec3(0.9f, 0.55f, 0.15f) * 0.5f, Material::Emissive);
            // On the lobby floors, the floors this car serves on a dark plate over the lantern.
            if (!dark && floor <= 2) {
                boxL(c, {lx - 0.16f, y + 2.62f, std::min(fz, fz2)}, {lx + 0.16f, y + 2.84f, std::max(fz, fz2)}, glm::vec3(0.05f), Material::Interior);
                boxL(c, {lx - 0.12f, y + 2.68f, lz0}, {lx + 0.12f, y + 2.78f, lz1}, glm::vec3(0.92f, 0.9f, 0.84f), Material::Emissive);
            }
        }
    }
}

// A column on a tube line inside a floor: black steel upstairs; in the street lobby cased in the
// same pale stone as the core's walls, on a dark steel base.
void lobbyColumn(const Ctx& c, int floor, float x, float z, float y, float ceil)
{
    if (floor != 1) {
        boxL(c, {x - 0.45f, y, z - 0.45f}, {x + 0.45f, y + ceil, z + 0.45f}, glm::vec3(0.07f), Material::Plain);
        return;
    }
    boxL(c, {x - 0.43f, y, z - 0.43f}, {x + 0.43f, y + 0.1f, z + 0.43f}, glm::vec3(0.05f, 0.05f, 0.055f), Material::Interior); // a dark steel base
    boxL(c, {x - 0.42f, y + 0.1f, z - 0.42f}, {x + 0.42f, y + ceil, z + 0.42f}, glm::vec3(0.35f, 0.33f, 0.3f), Material::Interior);
    const glm::vec3 trav{0.86f, 0.84f, 0.8f};
    const float r = 0.42f;
    const uint32_t seed = uint32_t(std::abs(x * 13.0f + z * 7.0f)) + 50u;
    stonePanels(c, {x - r, z + r}, {x + r, z + r}, y + 0.1f, y + ceil, {0, 0, 1}, trav, surfaces().travertine, 0.84f, 2.4f, seed);
    stonePanels(c, {x + r, z - r}, {x - r, z - r}, y + 0.1f, y + ceil, {0, 0, -1}, trav, surfaces().travertine, 0.84f, 2.4f, seed + 1u);
    stonePanels(c, {x + r, z + r}, {x + r, z - r}, y + 0.1f, y + ceil, {1, 0, 0}, trav, surfaces().travertine, 0.84f, 2.4f, seed + 2u);
    stonePanels(c, {x - r, z - r}, {x - r, z + r}, y + 0.1f, y + ceil, {-1, 0, 0}, trav, surfaces().travertine, 0.84f, 2.4f, seed + 3u);
}

void floorAt(const Ctx& c, const std::vector<BankSpec>& banks, const FloorPlan& p)
{
    const float y = slabY(p.floor);
    const Finish fin = floorFinish(p.floorTex);
    const Surfaces& sf = surfaces();
    const std::vector<Rect> slabHoles = holesAt(banks, p.floor, false);
    const std::vector<Rect> ceilHoles = holesAt(banks, p.floor, true);
    const glm::vec3 wallCol = p.floor == 103 ? glm::vec3(0.2f) : glm::vec3(0.86f, 0.84f, 0.8f);
    // The sky lobbies (33, 66) are the street lobby's upstairs copies: the same polished marble
    // squares underfoot and travertine on their blind walls, not an office plate's mosaic and paint.
    const bool stoneLobby = p.floor == 1 || p.floor == 33 || p.floor == 66;
    for (const glm::ivec2& t : p.tubes) {
        const glm::vec2 lo = tubeMin(t.x, t.y);
        const Rect r{lo.x, lo.y, lo.x + kTube, lo.y + kTube};
        std::vector<Rect> cells;
        subtractRects(r, slabHoles, cells);
        c.mb.texture = fin.tex;
        if (p.floor == 103) {
            // The Skydeck's worn floor: mottled, its grey drifting lighter and darker in soft clouds
            // across the plate (per-vertex tint on a 1 m grid over the concrete's own grain).
            auto mottle = [&](float x, float z) {
                const float a = std::sin(x * 0.53f + std::sin(z * 0.41f) * 1.7f) * std::sin(z * 0.37f - x * 0.11f + 0.6f);
                const float b = std::sin(x * 1.9f + z * 1.3f + std::sin(x * 0.8f) * 2.0f) * std::sin(z * 2.3f - x * 0.7f);
                return 1.08f + 0.3f * a + 0.12f * b;
            };
            for (const Rect& cell : cells)
                for (float x = cell.x0; x < cell.x1 - 1e-3f; x += 1.0f)
                    for (float z = cell.z0; z < cell.z1 - 1e-3f; z += 1.0f) {
                        const float xa = std::min(x + 1.0f, cell.x1), za = std::min(z + 1.0f, cell.z1);
                        const size_t first = c.mb.vertexCount();
                        floorQuad(c, x, z, xa, za, y, fin.color, Material::Interior);
                        auto& verts = c.mb.data().vertices;
                        for (size_t k = first; k < verts.size(); ++k) {
                            const glm::vec3 lp = verts[k].position - c.P(0.0f, 0.0f, 0.0f);
                            verts[k].color = fin.color * mottle(lp.x, lp.z);
                        }
                    }
        } else if (stoneLobby) {
            // The lobby floor: polished marble in 4 ft squares on the tube's own grid, each slab
            // cut from its own part of the block and a shade off its neighbours, fine dark joints
            // between (the setting bed showing). Polished, so the room shows in it.
            c.mb.texture = -1;
            const float tile = 1.2192f, joint = 0.004f;
            for (const Rect& cell : cells) {
                floorQuad(c, cell.x0, cell.z0, cell.x1, cell.z1, y, glm::vec3(0.22f, 0.21f, 0.2f), Material::Interior);
                const float gx0 = lo.x + std::floor((cell.x0 - lo.x) / tile) * tile, gz0 = lo.y + std::floor((cell.z0 - lo.y) / tile) * tile;
                for (float x = gx0; x < cell.x1 - 1e-3f; x += tile)
                    for (float z = gz0; z < cell.z1 - 1e-3f; z += tile) {
                        const float xa = std::max(x + joint, cell.x0), za = std::max(z + joint, cell.z0);
                        const float xb = std::min(x + tile - joint, cell.x1), zb = std::min(z + tile - joint, cell.z1);
                        if (xb <= xa || zb <= za)
                            continue;
                        const float n = std::sin(x * 12.9898f + z * 78.233f) * 43758.5453f;
                        const float v = n - std::floor(n); // 0..1 per slab
                        const float n2 = std::sin(x * 39.3f + z * 11.7f) * 24634.6345f;
                        const glm::vec3 col = glm::vec3(0.6f, 0.58f, 0.54f) * (0.93f + 0.1f * v);
                        c.mb.texture = sf.marbleWhite;
                        c.mb.textureOffset = {v * 7.0f, (n2 - std::floor(n2)) * 7.0f};
                        floorQuad(c, xa, za, xb, zb, y + 0.0015f, col, Material::Interior);
                        c.mb.texture = -1;
                        c.mb.textureOffset = {0.0f, 0.0f};
                    }
            }
        } else
            for (const Rect& cell : cells)
                floorQuad(c, cell.x0, cell.z0, cell.x1, cell.z1, y, fin.color, Material::Interior);
        // The slab's underside (a ceiling seen from the floor below, if anyone looks): plain, not
        // the floor's own finish.
        c.mb.texture = -1;
        for (const Rect& cell : cells)
            floorQuad(c, cell.x0, cell.z0, cell.x1, cell.z1, y - 0.3f, glm::vec3(0.5f), Material::Interior, true);
        cells.clear();
        subtractRects(r, ceilHoles, cells);
        c.mb.texture = -1; // smooth plaster everywhere (the tile sheet read as brown leather overhead)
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
            if (stoneLobby && p.floor != 1) {
                boxL(c, {mn.x, y, mn.y}, {mx.x, y + p.ceil, mx.y}, glm::vec3(0.35f, 0.33f, 0.3f), Material::Interior);
                const glm::vec3 inN = -kOut[side];
                // Its face toward the room, in book-matched travertine slabs over a dark steel base.
                const glm::vec2 fa = a + glm::vec2(inN.x, inN.z) * 0.201f, fb = b + glm::vec2(inN.x, inN.z) * 0.201f;
                const bool flip = glm::dot(glm::vec3(fb.x - fa.x, 0.0f, fb.y - fa.y), glm::cross(inN, glm::vec3(0, 1, 0))) < 0.0f;
                stonePanels(c, flip ? fb : fa, flip ? fa : fb, y + 0.1f, y + p.ceil, inN, glm::vec3(0.86f, 0.84f, 0.8f), sf.travertine, 1.22f, 2.4f,
                            uint32_t(p.floor * 31 + side * 7 + t.x * 3 + t.y));
                boxL(c, {mn.x, y, mn.y}, {mx.x, y + 0.1f, mx.y}, glm::vec3(0.05f, 0.05f, 0.055f), Material::Interior);
            } else {
                c.mb.texture = -1; // painted plaster (the plaster sheet read as a brown stain)
                boxL(c, {mn.x, y, mn.y}, {mx.x, y + p.ceil, mx.y}, wallCol * 0.95f, Material::Interior);
                c.mb.texture = -1;
            }
        }
        // Columns on the tube lines (the bundled tube's own frame shows inside).
        for (int side : {2, 3}) {
            const int nq = t.y + kDq[side];
            if (!inPlan(p, t.x, nq) || side == 2)
                continue;
            const float x = lo.x + kTube;
            for (int i = 1; i < 5; ++i) {
                const float z = lo.y + float(i) * kTube / 5.0f;
                lobbyColumn(c, p.floor, x, z, y, p.ceil);
            }
        }
        for (int side : {0, 1}) {
            const int nr = t.x + kDr[side];
            if (!inPlan(p, nr, t.y) || side == 0)
                continue;
            const float z = lo.y + kTube;
            for (int i = 1; i < 5; ++i) {
                const float x = lo.x + float(i) * kTube / 5.0f;
                lobbyColumn(c, p.floor, x, z, y, p.ceil);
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

// The Franklin Street lobby, in the east tube: the tenants' everyday way in (the Wacker lobby in
// the west tube is the grand one). Doors in the middle bay, a stone-clad security desk, a line of
// speed gates with glass balustrades either side, and past them the core's east face in the same
// 1973 travertine as the Wacker side, the directory and the banks' floor signs over the way into
// the lift lobby. (The real Franklin entrance is about 6 ft below the plaza, up a few steps; ours
// stays level with the street.) The glass parts are in franklinGlass().
void franklinLobby(const Ctx& c)
{
    const Surfaces& sf = surfaces();
    const glm::vec3 trav{0.86f, 0.84f, 0.8f}, granite{1.0f}, dark{0.05f, 0.052f, 0.06f};
    const glm::vec3 steel{0.56f, 0.57f, 0.6f}; // brushed stainless, lit as paint (metal ignores the room's lamps)
    const float east = kHalfBase, mid = kTube * 0.5f, ceil = 7.3f;
    // The way in: a dark entrance mat in a steel frame, stone piers framing the doors, a steel
    // header with the air curtain's grille over them.
    floorQuad(c, east - 2.6f, -2.2f, east - 0.15f, 2.2f, 0.006f, glm::vec3(0.07f, 0.07f, 0.075f), Material::Interior);
    for (float z : {-2.2f, 2.16f})
        boxL(c, {east - 2.62f, 0.0f, z}, {east - 0.15f, 0.012f, z + 0.04f}, steel, Material::Interior);
    for (float sgn : {-1.0f, 1.0f}) {
        const float zi = sgn * 2.05f, zo = sgn * 2.55f;
        boxL(c, {east - 2.8f, 0.0f, std::min(zi, zo)}, {east - 0.12f, 3.6f, std::max(zi, zo)}, trav * 0.5f, Material::Interior);
        stonePanels(c, {east - 0.12f, zi}, {east - 2.8f, zi}, 0.0f, 3.6f, {0.0f, 0.0f, -sgn}, trav, sf.travertine, 1.34f, 1.8f, sgn > 0 ? 11u : 12u);
        stonePanels(c, {east - 2.8f, std::min(zi, zo)}, {east - 2.8f, std::max(zi, zo)}, 0.0f, 3.6f, {-1.0f, 0.0f, 0.0f}, trav, sf.travertine, 0.5f, 1.8f, 13u);
    }
    boxL(c, {east - 2.8f, 3.25f, -2.05f}, {east - 0.12f, 3.6f, 2.05f}, dark, Material::Interior, false);
    for (float z = -1.9f; z < 1.9f; z += 0.08f)
        boxL(c, {east - 1.0f, 3.24f, z}, {east - 0.4f, 3.25f, z + 0.03f}, glm::vec3(0.02f), Material::Interior, false);
    // The security desk, south of the axis, facing the doors: book-matched travertine on its front
    // and ends over a dark recessed plinth with a strip of light, a black granite top with a
    // raised ledge for visitors, the guards' lower work top, screens, a phone, a sign-in tablet.
    {
        const float x0 = 24.4f, x1 = 25.3f, z0 = 3.4f, z1 = 8.2f, top = 1.08f;
        boxL(c, {x0 + 0.05f, 0.0f, z0 + 0.05f}, {x1 - 0.06f, 0.1f, z1 - 0.05f}, dark, Material::Interior); // the plinth, set back
        boxL(c, {x1 - 0.12f, 0.1f, z0}, {x1, top, z1}, trav * 0.5f, Material::Interior);
        boxL(c, {x0, 0.1f, z1 - 0.12f}, {x1, top, z1}, trav * 0.5f, Material::Interior);
        boxL(c, {x0, 0.1f, z0}, {x1, top, z0 + 0.12f}, trav * 0.5f, Material::Interior);
        stonePanels(c, {x1, z0}, {x1, z1}, 0.1f, top, {1, 0, 0}, trav, sf.travertine, 0.8f, 1.0f, 21u);
        stonePanels(c, {x1, z1}, {x0, z1}, 0.1f, top, {0, 0, 1}, trav, sf.travertine, 0.9f, 1.0f, 22u);
        stonePanels(c, {x0, z0}, {x1, z0}, 0.1f, top, {0, 0, -1}, trav, sf.travertine, 0.9f, 1.0f, 23u);
        boxL(c, {x1 + 0.004f, 0.08f, z0 + 0.1f}, {x1 + 0.01f, 0.1f, z1 - 0.1f}, glm::vec3(1.0f, 0.88f, 0.7f) * 1.2f, Material::Emissive); // the toe light
        c.mb.texture = sf.graniteBlack;
        boxL(c, {x1 - 0.32f, top, z0 - 0.04f}, {x1 + 0.08f, top + 0.05f, z1 + 0.04f}, granite, Material::Interior, false); // the ledge
        boxL(c, {x0, 0.72f, z0 + 0.12f}, {x1 - 0.12f, 0.76f, z1 - 0.12f}, granite, Material::Interior);                      // the work top
        c.mb.texture = -1;
        for (int k = 0; k < 3; ++k) { // screens on slim stands, toward the guards
            const float z = z0 + 0.9f + float(k) * 1.4f;
            boxL(c, {x0 + 0.42f, 0.76f, z - 0.1f}, {x0 + 0.5f, 0.775f, z + 0.1f}, dark, Material::Interior);
            boxL(c, {x0 + 0.45f, 0.775f, z - 0.02f}, {x0 + 0.47f, 0.86f, z + 0.02f}, dark, Material::Interior);
            boxL(c, {x0 + 0.4f, 0.84f, z - 0.29f}, {x0 + 0.44f, 1.2f, z + 0.29f}, glm::vec3(0.02f), Material::Interior);
            boxL(c, {x0 + 0.395f, 0.855f, z - 0.27f}, {x0 + 0.4f, 1.185f, z + 0.27f}, glm::vec3(0.22f, 0.34f, 0.45f) * (0.8f + 0.2f * float(k)),
                 Material::Emissive);
        }
        boxL(c, {x0 + 0.1f, 0.76f, z1 - 0.7f}, {x0 + 0.3f, 0.82f, z1 - 0.45f}, glm::vec3(0.03f), Material::Interior);              // the phone
        boxL(c, {x1 - 0.22f, top + 0.05f, z0 + 0.8f}, {x1 - 0.08f, top + 0.065f, z0 + 1.05f}, glm::vec3(0.02f), Material::Interior); // sign-in tablet
        boxL(c, {x1 - 0.2f, top + 0.065f, z0 + 0.82f}, {x1 - 0.1f, top + 0.066f, z0 + 1.03f}, glm::vec3(0.5f, 0.6f, 0.7f), Material::Emissive);
        addLamp(c, {x1 + 0.6f, ceil - 0.5f, (z0 + z1) * 0.5f}, glm::vec3(1.0f, 0.9f, 0.76f) * 4.0f, 5.0f, {0.0f, -1.0f, 0.0f}, 60.0f, {0.0f, 0.0f, 1.8f});
    }
    // The speed gates: ten cabinets with rounded ends and nine lanes between, the middle one wide
    // for wheelchairs and carts; brushed steel, a black glass top with the card reader glowing,
    // the lane lamps in the ends (green arrow in, red cross out). Their glass wings stand open
    // above the cabinets (in franklinGlass). Glass balustrades on to the walls either side.
    {
        const float gx = kGateX, len = kGateLen, w = 0.1f;
        const std::vector<float> zs = gateCabinets();
        for (float z : zs) {
            boxL(c, {gx - len * 0.5f + w, 0.0f, z - w}, {gx + len * 0.5f - w, 1.0f, z + w}, steel, Material::Interior);
            for (float e : {-1.0f, 1.0f}) // the rounded ends
                c.mb.cylinder(c.P(gx + e * (len * 0.5f - w), 0.0f, z), w, 1.0f, steel, Material::Interior, 14, false, true);
            boxL(c, {gx - len * 0.5f + w, 0.0f, z - w - 0.002f}, {gx + len * 0.5f - w, 0.06f, z + w + 0.002f}, dark, Material::Interior); // kick
            for (float sd : {-1.0f, 1.0f}) // the seam where the side panels meet the frame
                boxL(c, {gx - len * 0.5f + w, 0.62f, std::min(z + sd * w, z + sd * (w + 0.002f))}, {gx + len * 0.5f - w, 0.63f, std::max(z + sd * w, z + sd * (w + 0.002f))},
                     glm::vec3(0.2f), Material::Interior);
            c.mb.texture = sf.graniteBlack;
            boxL(c, {gx - len * 0.5f + w, 1.0f, z - w + 0.01f}, {gx + len * 0.5f - w, 1.012f, z + w - 0.01f}, glm::vec3(0.5f), Material::Interior, false);
            c.mb.texture = -1;
            boxL(c, {gx + len * 0.5f - 0.34f, 1.012f, z - 0.06f}, {gx + len * 0.5f - 0.18f, 1.015f, z + 0.06f}, glm::vec3(0.2f, 0.75f, 0.4f), Material::Emissive);
            boxL(c, {gx - len * 0.5f + 0.18f, 1.012f, z - 0.06f}, {gx - len * 0.5f + 0.34f, 1.015f, z + 0.06f}, glm::vec3(0.2f, 0.75f, 0.4f) * 0.6f, Material::Emissive);
            for (float e : {-1.0f, 1.0f}) { // the lane lamps
                const float ex = gx + e * (len * 0.5f + 0.001f);
                boxL(c, {std::min(ex, ex + e * 0.004f), 0.78f, z - 0.025f}, {std::max(ex, ex + e * 0.004f), 0.83f, z + 0.025f},
                     e > 0 ? glm::vec3(0.2f, 0.9f, 0.4f) : glm::vec3(0.9f, 0.15f, 0.1f) * 0.7f, Material::Emissive);
            }
        }
        for (float sgn : {-1.0f, 1.0f}) { // the balustrades' steel shoe and handrail (the glass in franklinGlass)
            const float za = sgn * (std::abs(zs.front()) + 0.1f), zb = sgn * (mid - 0.2f);
            const float lo = std::min(za, zb), hi = std::max(za, zb);
            boxL(c, {gx - 0.04f, 0.0f, lo}, {gx + 0.04f, 0.08f, hi}, steel, Material::Interior);
            boxL(c, {gx - 0.025f, 1.04f, lo}, {gx + 0.025f, 1.09f, hi}, steel, Material::Interior);
        }
    }
    // The core's east face: book-matched travertine either side of the way into the lift lobby and
    // over it, the directory (a lit board of tenants' lines in a bronze frame) on the south side,
    // the tower's name in cut letters on the north, and over the opening the banks' floor signs.
    {
        const float x = 5.12f, t = 0.18f, h = ceil, gap = kCorridor + 0.2f, edge = 5.4f, fx = x + t;
        boxL(c, {x, 0.0f, -edge}, {fx, h, -gap}, trav * 0.5f, Material::Interior);
        boxL(c, {x, 0.0f, gap}, {fx, h, edge}, trav * 0.5f, Material::Interior);
        boxL(c, {x, 3.4f, -gap}, {fx, h, gap}, trav * 0.5f, Material::Interior, false);
        stonePanels(c, {fx, -edge}, {fx, -gap}, 0.0f, h, {1, 0, 0}, trav, sf.travertine, 1.22f, 2.43f, 31u);
        stonePanels(c, {fx, gap}, {fx, edge}, 0.0f, h, {1, 0, 0}, trav, sf.travertine, 1.22f, 2.43f, 32u);
        stonePanels(c, {fx, -gap}, {fx, gap}, 3.4f, h, {1, 0, 0}, trav, sf.travertine, 1.0f, 1.95f, 33u);
        for (float sgn : {-1.0f, 1.0f}) // the opening's returns, in stone too
            stonePanels(c, {fx, sgn * gap}, {x, sgn * gap}, 0.0f, 3.4f, {0.0f, 0.0f, -sgn}, trav, sf.travertine, 0.18f, 1.7f, 34u);
        const float bz0 = 2.6f, bz1 = 4.6f;
        boxL(c, {fx, 0.9f, bz0}, {fx + 0.05f, 2.5f, bz1}, glm::vec3(0.4f, 0.29f, 0.16f), Material::Interior); // bronze frame
        boxL(c, {fx + 0.05f, 0.98f, bz0 + 0.08f}, {fx + 0.055f, 2.42f, bz1 - 0.08f}, glm::vec3(0.7f, 0.73f, 0.78f), Material::Emissive);
        for (int line = 0; line < 18; ++line) {
            const float y = 2.3f - float(line) * 0.072f, w = 0.6f + 0.5f * std::abs(std::sin(float(line) * 2.3f));
            for (int col = 0; col < 2; ++col) {
                const float z = bz0 + 0.18f + float(col) * 0.9f;
                boxL(c, {fx + 0.055f, y, z}, {fx + 0.058f, y + 0.026f, z + w * 0.7f}, glm::vec3(0.12f, 0.13f, 0.15f), Material::Interior);
            }
        }
        boxL(c, {fx + 0.055f, 2.35f, bz0 + 0.18f}, {fx + 0.058f, 2.39f, bz1 - 0.18f}, glm::vec3(0.1f), Material::Interior); // its heading
        signAt(c, "SENTINEL TOWER", {fx + 0.01f, 2.9f, -3.6f}, {1, 0, 0}, 0.32f, 3.0f);
        boxL(c, {fx, 2.9f, -gap + 0.1f}, {fx + 0.05f, 3.3f, gap - 0.1f}, dark, Material::Interior, false);
        for (int k = 0; k < 4; ++k) {
            const float z = -gap + 0.4f + float(k) * 0.95f;
            boxL(c, {fx + 0.05f, 3.03f, z}, {fx + 0.054f, 3.17f, z + 0.5f}, glm::vec3(0.95f, 0.92f, 0.85f), Material::Emissive);
        }
        // Wall washers in a slot in the ceiling before the stone: the travertine glows top to
        // bottom, as lobby stone is lit.
        boxL(c, {fx + 0.3f, ceil - 0.03f, -edge}, {fx + 0.45f, ceil - 0.01f, edge}, glm::vec3(1.0f, 0.92f, 0.8f) * 1.3f, Material::Emissive, false);
        for (float z : {-4.0f, 4.0f})
            addLamp(c, {fx + 0.5f, ceil - 0.3f, z}, glm::vec3(1.0f, 0.9f, 0.75f) * 3.5f, 8.0f, glm::normalize(glm::vec3(-0.35f, -1.0f, 0.0f)), 70.0f, {0.0f, 0.0f, 1.0f});
    }
    // Benches of honed stone along the north and south walls, between the gates and the desk, on
    // dark plinths so they seem to float.
    for (float s : {-1.0f, 1.0f}) {
        const float za = s * (mid - 0.25f), zb = s * (mid - 0.85f), lo = std::min(za, zb), hi = std::max(za, zb);
        boxL(c, {20.3f, 0.0f, lo + 0.08f}, {23.3f, 0.32f, hi - 0.08f}, dark, Material::Interior);
        c.mb.texture = sf.travertine;
        boxL(c, {20.0f, 0.32f, lo}, {23.6f, 0.46f, hi}, trav, Material::Interior);
        c.mb.texture = -1;
    }
    // The ceiling: plaster in large panels with fine reveals, lines of slot lights running east-
    // west between the column lines, round downlights with trim rings, a lit panel over the gates.
    for (float z = -mid + 2.29f; z < mid; z += 4.57f) // the slot lights
        boxL(c, {kTube * 0.5f + 1.0f, ceil - 0.025f, z - 0.04f}, {east - 1.2f, ceil - 0.005f, z + 0.04f}, glm::vec3(1.0f, 0.96f, 0.88f) * 1.1f,
             Material::Emissive, false);
    for (float x = kTube * 0.5f + 1.524f; x < east; x += 3.048f) // reveals between the panels
        boxL(c, {x - 0.006f, ceil - 0.004f, -mid}, {x + 0.006f, ceil - 0.001f, mid}, glm::vec3(0.55f), Material::Interior, false);
    // The lit panel over the gates: a dropped diffuser in a slim dark frame (the frame a ring round
    // its edge, the diffuser crossed by the thin bars that carry it).
    boxL(c, {16.6f, ceil - 0.09f, -5.4f}, {19.4f, ceil - 0.02f, 5.4f}, glm::vec3(1.0f, 0.97f, 0.9f) * 0.9f, Material::Emissive, false);
    boxL(c, {16.5f, ceil - 0.1f, -5.5f}, {16.6f, ceil - 0.02f, 5.5f}, dark, Material::Interior, false);
    boxL(c, {19.4f, ceil - 0.1f, -5.5f}, {19.5f, ceil - 0.02f, 5.5f}, dark, Material::Interior, false);
    boxL(c, {16.6f, ceil - 0.1f, -5.5f}, {19.4f, ceil - 0.02f, -5.4f}, dark, Material::Interior, false);
    boxL(c, {16.6f, ceil - 0.1f, 5.4f}, {19.4f, ceil - 0.02f, 5.5f}, dark, Material::Interior, false);
    for (float z = -5.4f + 1.2f; z < 5.35f; z += 1.2f)
        boxL(c, {16.6f, ceil - 0.096f, z - 0.012f}, {19.4f, ceil - 0.09f, z + 0.012f}, dark, Material::Interior, false);
    for (float x = 14.0f; x < east - 1.5f; x += 4.0f)
        for (float z = -mid + 4.5f; z < mid - 2.0f; z += 4.57f) {
            c.mb.cylinder(c.P(x, ceil - 0.012f, z), 0.13f, 0.01f, glm::vec3(0.75f), Material::Interior, 16, true, true); // trim ring
            c.mb.cylinder(c.P(x, ceil - 0.02f, z), 0.09f, 0.01f, glm::vec3(1.0f, 0.95f, 0.85f) * 1.4f, Material::Emissive, 16, true, true);
        }
    for (float x : {14.5f, 21.0f, 28.0f})
        for (float z : {-6.0f, 0.0f, 6.0f})
            addLamp(c, {x, ceil - 0.4f, z}, glm::vec3(1.0f, 0.9f, 0.74f) * 3.5f, 9.0f, {0.0f, -1.0f, 0.0f}, 110.0f);
    addLamp(c, {18.0f, ceil - 0.3f, 0.0f}, glm::vec3(1.0f, 0.96f, 0.9f) * 4.0f, 8.0f, {0.0f, -1.0f, 0.0f}, 120.0f, {0.0f, 0.0f, 4.5f});
}

// The Franklin lobby's glass: the speed gates' wings standing open above their cabinets, and the
// balustrades from the outer gates to the walls.
void franklinGlass(const Ctx& c)
{
    const glm::vec3 pane{0.78f, 0.86f, 0.88f};
    const float mid = kTube * 0.5f;
    for (float z : gateCabinets())
        for (float sd : {-1.0f, 1.0f}) {
            const float zz = z + sd * 0.06f;
            for (float face : {-1.0f, 1.0f})
                wallQuad(c, {kGateX - 0.28f, zz}, {kGateX + 0.28f, zz}, 1.0f, 1.62f, {0.0f, 0.0f, face}, pane, Material::Glass, face * 0.004f);
        }
    const std::vector<float> zs = gateCabinets();
    for (float sgn : {-1.0f, 1.0f}) {
        const float za = sgn * (std::abs(zs.front()) + 0.1f), zb = sgn * (mid - 0.2f);
        for (float face : {-1.0f, 1.0f})
            wallQuad(c, {kGateX, za}, {kGateX, zb}, 0.08f, 1.04f, {face, 0.0f, 0.0f}, pane, Material::Glass, face * 0.006f);
    }
}

void lobbyDressing(const Ctx& c)
{
    // Turnstiles (fingerprint readers) at the lift lobby's west end; the 1973 travertine restored
    // on the core's walls round them.
    for (int i = 0; i < 6; ++i) {
        const float z = -4.5f + float(i) * 1.8f;
        boxL(c, {-12.6f, 0.0f, z - 0.12f}, {-11.6f, 1.0f, z + 0.12f}, glm::vec3(0.75f), Material::Metal);
        boxL(c, {-12.4f, 0.85f, z - 0.02f}, {-11.8f, 0.92f, z + 0.02f}, glm::vec3(0.3f, 0.9f, 0.4f), Material::Emissive);
    }
    signAt(c, "SENTINEL TOWER", {-11.5f, 2.6f, -1.79f}, {0, 0, 1}, 0.35f);
    franklinLobby(c);
}

// Floor 103 as SOM left it in 2021: the dropped ceiling gone for an open black one with the lights
// and speakers hidden in it, dark metal piers inside the glass echoing the outside ones (touch
// screens set in them), nothing low in front of the windows, viewers, and the Ledge on the west.
void skydeckDressing(const Ctx& c)
{
    const float y = slabY(103), ceil = y + 3.7f;
    const glm::vec3 pier{0.07f, 0.07f, 0.075f};
    const float x0 = -kHalfBase, x1 = kTube * 0.5f, z0 = -kTube * 0.5f, z1 = kTube * 0.5f;
    int k = 0;
    auto pierAt = [&](float x, float z, glm::vec2 in) {
        const glm::vec2 lo = glm::vec2(x, z) - glm::vec2(std::abs(in.y), std::abs(in.x)) * 0.28f;
        const glm::vec2 hi = glm::vec2(x, z) + glm::vec2(std::abs(in.y), std::abs(in.x)) * 0.28f + in * 0.55f;
        boxL(c, {std::min(lo.x, hi.x), y, std::min(lo.y, hi.y)}, {std::max(lo.x, hi.x), ceil, std::max(lo.y, hi.y)}, pier * 2.6f, Material::Interior); // matte: lamps show on it
        if (++k % 2 == 0) { // a touch screen in its inner face
            const glm::vec2 f = glm::vec2(x, z) + in * 0.56f;
            const glm::vec2 a = f - glm::vec2(std::abs(in.y), std::abs(in.x)) * 0.2f, b = f + glm::vec2(std::abs(in.y), std::abs(in.x)) * 0.2f + in * 0.01f;
            boxL(c, {std::min(a.x, b.x), y + 1.05f, std::min(a.y, b.y)}, {std::max(a.x, b.x), y + 1.65f, std::max(a.y, b.y)},
                 glm::vec3(0.25f, 0.45f, 0.65f), Material::Emissive);
        }
    };
    for (int i = 0; i <= 10; ++i) {
        const float x = x0 + float(i) * kTube / 5.0f;
        pierAt(x, z0, {0.0f, 1.0f});
        pierAt(x, z1, {0.0f, -1.0f});
    }
    for (int i = 1; i < 5; ++i) {
        const float z = z0 + float(i) * kTube / 5.0f;
        pierAt(x0, z, {1.0f, 0.0f});
        pierAt(x1, z, {-1.0f, 0.0f});
    }
    // Blue cove light along the window heads (the evening look of the deck in vvslov's reference):
    // a thin glowing strip just under the ceiling, 0.7 m in from the glass.
    {
        const glm::vec3 blue{0.05f, 0.16f, 0.5f};
        const float cy0 = ceil - 0.12f, cy1 = ceil - 0.06f, in = 0.7f;
        (void)blue; (void)cy1; // no lit strip of its own (it showed by day too): the lamps below do the glow
        // After dark it washes the piers and the ceiling blue; by day the sun pools warm on the
        // floor along the glass instead.
        const glm::vec3 cove = glm::vec3(0.12f, 0.32f, 1.0f) * 5.0f, sun = glm::vec3(1.0f, 0.8f, 0.58f) * 6.5f;
        const float xm = (x0 + x1) * 0.5f, zm = (z0 + z1) * 0.5f;
        for (float zz : {z0 + in, z1 - in}) {
            for (int k = 0; k < 2; ++k) {
                const float xa = x0 + (x1 - x0) * (0.25f + 0.5f * float(k));
                addLamp(c, {xa, cy0 - 0.2f, zz}, cove, 5.5f, {}, 0.0f, {(x1 - x0) * 0.24f, 0.0f, 0.0f}, LampWhen::Night);
                addLamp(c, {xa, y + 1.1f, zz}, sun, 6.5f, {}, 0.0f, {(x1 - x0) * 0.24f, 0.0f, 0.0f}, LampWhen::Day);
            }
        }
        for (float xx : {x0 + in, x1 - in}) {
            addLamp(c, {xx, cy0 - 0.2f, zm}, cove, 5.5f, {}, 0.0f, {0.0f, 0.0f, (z1 - z0) * 0.45f}, LampWhen::Night);
            addLamp(c, {xx, y + 1.1f, zm}, sun, 6.5f, {}, 0.0f, {0.0f, 0.0f, (z1 - z0) * 0.45f}, LampWhen::Day);
        }
        (void)xm;
        // By day the sky through the glass fills the floor's outer strip with light: broad soft lamps
        // 3 m in from the glass (the photo's floor is bright all along the windows).
        for (float zz : {z0 + 3.0f, z1 - 3.0f})
            for (int k = 0; k < 5; ++k)
                addLamp(c, {x0 + (x1 - x0) * (0.1f + 0.2f * float(k)), ceil - 0.6f, zz}, glm::vec3(1.0f, 0.93f, 0.84f) * 7.0f, 9.0f,
                        {0.0f, -1.0f, 0.0f}, 140.0f, {}, LampWhen::Day);
        // And down low at every pier, after dark: blue light running down the column covers and out
        // across the floor (the evening deck's look, not only a line along the ceiling).
        for (int i = 1; i < 5; ++i) {
            const float z = z0 + float(i) * kTube / 5.0f;
            for (float xx : {x0 + 0.9f, x1 - 0.9f})
                addLamp(c, {xx, y + 2.2f, z}, glm::vec3(0.15f, 0.35f, 1.0f) * 12.0f, 5.5f, {}, 0.0f, {0.0f, 1.6f, 0.0f}, LampWhen::Night);
        }
        for (int i = 1; i < 7; ++i) {
            const float x = x0 + (x1 - x0) * float(i) / 7.0f;
            for (float zz : {z0 + 0.9f, z1 - 0.9f})
                addLamp(c, {x, y + 2.2f, zz}, glm::vec3(0.15f, 0.35f, 1.0f) * 8.0f, 5.5f, {}, 0.0f, {0.0f, 1.6f, 0.0f}, LampWhen::Night);
        }
    }
    // Teal-blue uplights at the head of every pier after dark, washing up onto the ceiling (the
    // evening deck's look).
    for (int i = 0; i <= 10; ++i)
        for (float zz : {z0 + 0.75f, z1 - 0.75f})
            addLamp(c, {x0 + float(i) * kTube / 5.0f, ceil - 0.75f, zz}, glm::vec3(0.1f, 0.75f, 1.0f) * 14.0f, 3.2f, {0.0f, 1.0f, 0.0f}, 120.0f, {},
                    LampWhen::Night);
    for (int i = 1; i < 5; ++i)
        for (float xx : {x0 + 0.75f, x1 - 0.75f})
            addLamp(c, {xx, ceil - 0.75f, z0 + float(i) * kTube / 5.0f}, glm::vec3(0.1f, 0.75f, 1.0f) * 14.0f, 3.2f, {0.0f, 1.0f, 0.0f}, 120.0f, {},
                    LampWhen::Night);
    // The lounge in the east bay, past the exhibit wall, facing the lake and the towers north of
    // it: a dropped ceiling of white tiles, a white bar, cocktail tables in floor-length cloths.
    {
        const float lx0 = 4.05f, lx1 = x1 - 0.2f, ly = ceil - 0.35f;
        floorQuad(c, lx0, z0 + 0.2f, lx1, z1 - 0.2f, ly, glm::vec3(0.86f, 0.86f, 0.85f), Material::Interior, true);
        for (float zz = z0 + 0.2f + 0.61f; zz < z1 - 0.3f; zz += 0.61f) // the tile grid
            boxL(c, {lx0, ly - 0.015f, zz - 0.012f}, {lx1, ly - 0.001f, zz + 0.012f}, glm::vec3(0.72f), Material::Interior, false);
        for (float xx = lx0 + 0.61f; xx < lx1 - 0.1f; xx += 1.22f)
            boxL(c, {xx - 0.012f, ly - 0.015f, z0 + 0.2f}, {xx + 0.012f, ly - 0.001f, z1 - 0.2f}, glm::vec3(0.72f), Material::Interior, false);
        for (float zz = z0 + 2.0f; zz < z1 - 1.0f; zz += 3.6f) // a few downlights, and air grilles
            for (float xx : {6.0f, 9.0f}) {
                c.mb.cylinder(c.P(xx, ly - 0.02f, zz), 0.09f, 0.02f, glm::vec3(1.0f, 0.95f, 0.85f) * 1.2f, Material::Emissive, 12, true, true);
                addLamp(c, {xx, ly - 0.1f, zz}, glm::vec3(1.0f, 0.88f, 0.7f) * 2.5f, 5.0f, {0.0f, -1.0f, 0.0f}, 70.0f);
            }
        for (float zz : {-8.0f, 0.5f, 7.5f})
            boxL(c, {7.0f, ly - 0.012f, zz}, {7.6f, ly - 0.002f, zz + 0.6f}, glm::vec3(0.45f), Material::Interior, false);
        // The bar: a white counter with rounded ends, a steel top, a lit shelf behind.
        const float bx0 = 6.6f, bx1 = 7.2f, bz0 = 3.8f, bz1 = 6.6f;
        boxL(c, {bx0, y, bz0}, {bx1, y + 1.05f, bz1}, glm::vec3(0.82f, 0.83f, 0.85f), Material::Interior);
        for (float zz : {bz0, bz1})
            c.mb.cylinder(c.P((bx0 + bx1) * 0.5f, y, zz), (bx1 - bx0) * 0.5f, 1.05f, glm::vec3(0.82f, 0.83f, 0.85f), Material::Interior, 18, false, true);
        boxL(c, {bx0 - 0.05f, y + 1.05f, bz0 - 0.3f}, {bx1 + 0.05f, y + 1.09f, bz1 + 0.3f}, glm::vec3(0.6f, 0.62f, 0.65f), Material::Interior);
        // The back bar against the exhibit wall: a dark cabinet to counter height, a mirror
        // back, two lit glass shelves on steel brackets and the bottles on them (bodies,
        // shoulders and necks, in green, amber and clear glass, a few lower in their bottles).
        {
            const float wx = 4.05f, cz0 = 3.8f, cz1 = 6.6f;
            boxL(c, {wx, y, cz0}, {wx + 0.5f, y + 0.95f, cz1}, glm::vec3(0.07f, 0.06f, 0.055f), Material::Interior);           // the cabinet
            boxL(c, {wx + 0.49f, y + 0.08f, cz0 + 0.05f}, {wx + 0.505f, y + 0.9f, cz1 - 0.05f}, glm::vec3(0.12f, 0.1f, 0.09f), Material::Interior);
            boxL(c, {wx, y + 0.95f, cz0 - 0.02f}, {wx + 0.55f, y + 0.99f, cz1 + 0.02f}, glm::vec3(0.6f, 0.62f, 0.65f), Material::Interior); // steel top
            boxL(c, {wx, y + 0.99f, cz0}, {wx + 0.012f, y + 2.3f, cz1}, glm::vec3(0.2f, 0.22f, 0.25f), Material::Interior);      // the mirror back
            Random brng(0xBA4BA4ull);
            for (float sy : {1.35f, 1.8f}) {
                boxL(c, {wx + 0.012f, y + sy - 0.02f, cz0 + 0.05f}, {wx + 0.3f, y + sy, cz1 - 0.05f}, glm::vec3(0.9f, 0.92f, 0.9f) * 0.7f,
                     Material::Emissive); // lit from its back edge, a frosted glass shelf
                for (float zz : {cz0 + 0.3f, (cz0 + cz1) * 0.5f, cz1 - 0.3f})
                    boxL(c, {wx + 0.012f, y + sy - 0.08f, zz - 0.01f}, {wx + 0.28f, y + sy - 0.02f, zz + 0.01f}, glm::vec3(0.5f), Material::Interior);
                for (float zz = cz0 + 0.18f; zz < cz1 - 0.15f; zz += brng.range(0.1f, 0.15f)) {
                    const float xx = wx + 0.1f + brng.range(0.0f, 0.1f), r = brng.range(0.035f, 0.045f), hb = brng.range(0.2f, 0.26f);
                    const int kind = int(brng.range(0.0f, 3.0f));
                    const glm::vec3 glass = kind == 0 ? glm::vec3(0.12f, 0.32f, 0.16f) : kind == 1 ? glm::vec3(0.45f, 0.26f, 0.08f) : glm::vec3(0.75f, 0.78f, 0.8f);
                    const float b0 = y + sy;
                    c.mb.loft({{c.P(xx, b0, zz), r, r, glass},
                               {c.P(xx, b0 + hb, zz), r, r, glass},
                               {c.P(xx, b0 + hb + 0.04f, zz), r * 0.4f, r * 0.4f, glass},
                               {c.P(xx, b0 + hb + 0.11f, zz), r * 0.3f, r * 0.3f, glass},
                               {c.P(xx, b0 + hb + 0.115f, zz), 0.0f, 0.0f, glass * 0.6f}},
                              {1, 0, 0}, {0, 0, 1}, 10, Material::Interior);
                }
            }
        }
        // Cocktail tables in floor-length cloths, pinched at the waist (the dressed event tables).
        const glm::vec3 cloth{0.78f, 0.8f, 0.9f};
        for (glm::vec2 t : {glm::vec2(9.0f, -2.5f), glm::vec2(9.6f, 1.6f), glm::vec2(6.4f, -6.2f), glm::vec2(9.2f, -8.6f), glm::vec2(8.4f, 8.6f)}) {
            std::vector<redline::LoftRing> rings;
            const float prof[][2] = {{0.0f, 0.5f}, {0.15f, 0.42f}, {0.45f, 0.24f}, {0.62f, 0.15f}, {0.8f, 0.2f}, {0.98f, 0.33f}, {1.08f, 0.37f}};
            for (const auto& q : prof)
                rings.push_back({c.P(t.x, y + q[0], t.y), q[1], q[1], cloth});
            c.mb.loft(rings, {1, 0, 0}, {0, 0, 1}, 20, Material::Interior);
            c.mb.cylinder(c.P(t.x, y + 1.08f, t.y), 0.37f, 0.012f, cloth * 1.05f, Material::Interior, 20, false, true);
        }
    }
    // Ducts and track lights in the open black ceiling.
    for (float z : {-6.5f, 6.5f}) {
        c.mb.loft({{c.P(x0 + 2.0f, ceil - 0.45f, z), 0.3f, 0.3f, glm::vec3(0.06f)}, {c.P(4.0f, ceil - 0.45f, z), 0.3f, 0.3f, glm::vec3(0.06f)}},
                  {0, 1, 0}, {0, 0, 1}, 10, Material::Interior);
        boxL(c, {x0 + 1.0f, ceil - 0.08f, z + 2.5f}, {3.9f, ceil - 0.02f, z + 2.56f}, glm::vec3(0.03f), Material::Metal);
        int n = 0;
        for (float x = x0 + 2.0f; x < 3.5f; x += 2.3f, ++n) {
            c.mb.cylinder(c.P(x, ceil - 0.32f, z + 2.53f), 0.07f, 0.24f, glm::vec3(0.03f), Material::Metal, 8, true, false);
            if (n % 2 == 0) // a warm pool on the floor below: together the deck's warm wash
                addLamp(c, {x, ceil - 0.35f, z + 2.53f}, glm::vec3(1.0f, 0.82f, 0.6f) * 5.5f, 7.5f, {0.0f, -1.0f, 0.0f}, 75.0f);
        }
    }
    // Viewers at the north and south glass: coin telescopes, as the deck's own: a pale grey
    // pedestal on a round foot, an arm curving up and out toward the glass, a rounded head with
    // its twin eyepieces toward you and the lens hood toward the view.
    for (glm::vec2 v : {glm::vec2(-27.0f, z0 + 1.6f), glm::vec2(-9.0f, z0 + 1.6f), glm::vec2(6.0f, z0 + 1.6f), glm::vec2(-20.0f, z1 - 1.6f),
                        glm::vec2(-2.0f, z1 - 1.6f), glm::vec2(8.0f, z1 - 1.6f)}) {
        const float out = v.y < 0.0f ? -1.0f : 1.0f;
        const glm::vec3 metal{0.22f, 0.23f, 0.24f}; // brushed steel, lit as paint so it doesn't mirror the dark
        const Material paint = Material::Interior;
        c.mb.cylinder(c.P(v.x, y, v.y), 0.24f, 0.05f, metal * 0.8f, paint, 20);
        c.mb.cylinder(c.P(v.x, y + 0.05f, v.y), 0.09f, 0.85f, metal, paint, 16);
        c.mb.ellipsoid(c.P(v.x, y + 0.9f, v.y), glm::vec3(0.11f, 0.08f, 0.11f), metal, paint, 14, 8);
        // The arm: a round tube bending from the post's top up and out.
        std::vector<redline::LoftRing> arm;
        for (int k = 0; k <= 6; ++k) {
            const float t = float(k) / 6.0f;
            const float ay = y + 0.92f + 0.38f * std::sin(t * 1.5708f), az = v.y + out * 0.32f * (1.0f - std::cos(t * 1.5708f));
            arm.push_back({c.P(v.x, ay, az), 0.042f, 0.042f, metal});
        }
        c.mb.loft(arm, {1, 0, 0}, glm::normalize(glm::vec3(0.0f, 1.0f, out)), 12, paint);
        const float hy = y + 1.36f, hz = v.y + out * 0.36f;
        c.mb.ellipsoid(c.P(v.x, hy, hz), glm::vec3(0.17f, 0.14f, 0.3f), metal * 1.05f, paint, 18, 12);
        c.mb.ellipsoid(c.P(v.x, hy + 0.01f, hz + out * 0.27f), glm::vec3(0.12f, 0.1f, 0.06f), glm::vec3(0.03f), Material::Metal, 14, 8); // lens hood
        for (float dx : {-0.065f, 0.065f}) // the eyepieces, black rubber cups
            c.mb.ellipsoid(c.P(v.x + dx, hy + 0.03f, hz - out * 0.3f), glm::vec3(0.04f, 0.04f, 0.05f), glm::vec3(0.02f), Material::Plain, 10, 6);
    }
    // An exhibit wall by the lifts: the city's transit map lit up (deep blue, the El's lines and
    // stations), and the jump-for-the-camera backdrop: the sky over the city from up here.
    boxL(c, {3.6f, y, -4.6f}, {4.0f, ceil, 4.6f}, glm::vec3(0.05f), Material::Interior);
    boxL(c, {4.0f, y + 0.9f, 0.6f}, {4.03f, y + 2.8f, 4.2f}, glm::vec3(0.05f, 0.09f, 0.32f), Material::Emissive);
    for (int i = 0; i < 9; ++i) { // the lines of the El across it, a station dot at each end
        const float h = y + 1.05f + float(i) * 0.19f, za = 0.9f + float(i % 3) * 0.35f, zb = 3.9f - float(i % 4) * 0.3f;
        boxL(c, {4.03f, h, za}, {4.035f, h + 0.015f, zb}, glm::vec3(0.3f, 0.65f, 1.0f), Material::Emissive);
        boxL(c, {4.03f, h - 0.02f, za - 0.03f}, {4.04f, h + 0.035f, za + 0.03f}, glm::vec3(0.9f), Material::Emissive);
    }
    boxL(c, {4.0f, y + 2.85f, 0.9f}, {4.035f, y + 2.95f, 2.2f}, glm::vec3(0.8f), Material::Emissive); // its title
    printPicture(c, "panorama.jpg", {4.02f, y + 0.2f, -0.5f}, {0.0f, 0.0f, -3.6f}, {0.0f, 3.1f, 0.0f}, {0.3f, 0.0f}, {0.62f, 0.95f}, 0.26f);
    // The wall's other face, toward the express lifts' doors: a sequin wall, thousands of loose
    // metal discs each hung at its own tilt, catching the lamps as you walk past. Gold below a
    // skyline running along it, silver sky above (our own pattern).
    {
        const float wx = 3.6f, step = 0.075f, half = 0.042f; // discs overlapping as scales: no dark gaps between them
        auto hash = [](float a, float b) {
            const float n = std::sin(a * 127.1f + b * 311.7f) * 43758.5453f;
            return n - std::floor(n);
        };
        auto skyline = [](float z) { // building tops along the wall, 1.0 - 2.4 m up
            const float b = std::floor(z / 0.42f);
            const float n = std::sin(b * 91.7f) * 1531.3f;
            const float r = n - std::floor(n);
            return 1.0f + 1.4f * r * r + (std::abs(z + 0.8f) < 0.25f ? 0.9f : 0.0f); // and one tall one with its masts
        };
        boxL(c, {wx - 0.02f, y + 0.1f, -4.45f}, {wx, y + 3.35f, 4.45f}, glm::vec3(0.3f, 0.26f, 0.2f), Material::Interior); // the mesh they hang on
        for (float z = -4.4f; z < 4.4f; z += step)
            for (float h = 0.16f; h < 3.3f; h += step) {
                const float zz = z + (int(h / step) % 2 ? step * 0.5f : 0.0f); // rows offset, as scales
                const float r0 = hash(zz, h), r1 = hash(h, zz);
                const glm::vec3 n = glm::normalize(glm::vec3(-1.0f, (r0 - 0.5f) * 0.5f, (r1 - 0.5f) * 0.5f));
                const glm::vec3 u = glm::normalize(glm::cross(n, glm::vec3(0, 1, 0))), v = glm::cross(u, n);
                const glm::vec3 o{wx - 0.03f, y + h, zz};
                const bool gold = h < skyline(zz);
                const float shine = 0.75f + 0.35f * r0 * r1; // (a wide spread read as gold-and-black noise from a few metres)
                const glm::vec3 col = (gold ? glm::vec3(0.72f, 0.55f, 0.26f) : glm::vec3(0.7f, 0.72f, 0.75f)) * shine;
                const glm::vec3 a = o - u * half - v * half, b = o + u * half - v * half, d = o + u * half + v * half, e = o - u * half + v * half;
                quadFacing(c.mb, c.P(a.x, a.y, a.z), c.P(b.x, b.y, b.z), c.P(d.x, d.y, d.z), c.P(e.x, e.y, e.z), n, col, Material::Interior);
            }
        // Grazing light down its face from the ceiling, so the discs flash in turn.
        for (float z : {-3.0f, 0.0f, 3.0f})
            addLamp(c, {wx - 1.2f, ceil - 0.4f, z}, glm::vec3(1.0f, 0.92f, 0.8f) * 3.0f, 5.0f, glm::normalize(glm::vec3(1.0f, -1.2f, 0.0f)), 70.0f);
    }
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
    skydeckDressing(c);
}

void ledgeFrames(const Ctx& c)
{
    const float y = slabY(103);
    const glm::vec3 steel{0.55f, 0.56f, 0.58f};
    for (float zc : kLedgeZ) {
        const float x0 = -kHalfBase - kLedgeOut, x1 = -kHalfBase, z0 = zc - kLedgeWidth * 0.5f, z1 = zc + kLedgeWidth * 0.5f;
        const float e = 0.06f;
        // The steel fittings: slim brushed-steel angles along the box's edges, through-bolted to
        // the glass (rows of bolt heads), a channel at the foot of each wall; above the glass roof
        // only the two slim beams it hangs from, running back in over the window head.
        const glm::vec3 fit{0.6f, 0.62f, 0.64f};
        boxL(c, {x0 - e, y - 0.1f, z0 - e}, {x1, y + 0.03f, z0}, fit, Material::Metal, false); // the foot channels
        boxL(c, {x0 - e, y - 0.1f, z1}, {x1, y + 0.03f, z1 + e}, fit, Material::Metal, false);
        boxL(c, {x0 - e, y - 0.1f, z0}, {x0, y + 0.03f, z1}, fit, Material::Metal, false);
        for (float z : {z0 - e, z1}) // the upright edges
            boxL(c, {x0 - e, y, z}, {x0 - e + 0.05f, y + kLedgeHeight, z + 0.05f}, fit, Material::Metal, false);
        boxL(c, {x0 - e, y + kLedgeHeight, z0 - e}, {x1, y + kLedgeHeight + 0.07f, z0 + 0.03f}, fit, Material::Metal, false); // roof angles
        boxL(c, {x0 - e, y + kLedgeHeight, z1 - 0.03f}, {x1, y + kLedgeHeight + 0.07f, z1 + e}, fit, Material::Metal, false);
        boxL(c, {x0 - e, y + kLedgeHeight, z0}, {x0 + 0.03f, y + kLedgeHeight + 0.07f, z1}, fit, Material::Metal, false);
        for (float z = z0 + 0.2f; z < z1 - 0.1f; z += 0.4f)
            c.mb.ellipsoid(c.P(x0 - e - 0.01f, y + kLedgeHeight + 0.035f, z), glm::vec3(0.025f), glm::vec3(0.8f), Material::Metal, 6, 4);
        for (float x = x0 + 0.2f; x < x1; x += 0.4f)
            for (float z : {z0 - e - 0.01f, z1 + e + 0.01f})
                c.mb.ellipsoid(c.P(x, y + kLedgeHeight + 0.035f, z), glm::vec3(0.025f), glm::vec3(0.8f), Material::Metal, 6, 4);
        for (float yy = y + 0.3f; yy < y + kLedgeHeight - 0.1f; yy += 0.45f) // bolts up the uprights
            for (float z : {z0 - e - 0.01f, z1 + e + 0.01f})
                c.mb.ellipsoid(c.P(x0 - e + 0.025f, yy, z), glm::vec3(0.02f), glm::vec3(0.8f), Material::Metal, 6, 4);
        for (float z : {z0 + 0.25f, z1 - 0.25f}) {
            boxL(c, {x0, y + kLedgeHeight + 0.07f, z - 0.05f}, {x0 + 5.5f, y + kLedgeHeight + 0.2f, z + 0.05f}, fit * 0.7f, Material::Metal, false);
            boxL(c, {x1, y, z - 0.08f}, {x1 + 1.3f, y + 0.02f, z + 0.08f}, steel, Material::Metal);
        }
        // Inflatable seal round the opening, black.
        boxL(c, {x1 - 0.05f, y, z0 - 0.12f}, {x1 + 0.05f, y + kLedgeHeight + 0.1f, z0}, glm::vec3(0.02f), Material::Plain);
        boxL(c, {x1 - 0.05f, y, z1}, {x1 + 0.05f, y + kLedgeHeight + 0.1f, z1 + 0.12f}, glm::vec3(0.02f), Material::Plain);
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
    buildBaseExterior(mb, c.F, site.min - c.F.centre, site.max - c.F.centre, far);
    if (far) {
        farTower(c);
        antennas(c, true);
        return;
    }
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q) {
            for (int side = 0; side < 4; ++side)
                tubeSide(c, r, q, side);
            tubeRoof(c, r, q);
        }
    antennas(c, false);
    for (glm::ivec2 t : {glm::ivec2(0, 0), glm::ivec2(2, 2), glm::ivec2(0, 2), glm::ivec2(2, 0), glm::ivec2(0, 1), glm::ivec2(1, 1)})
        windowWasher(c, t.x, t.y);
}

void buildWheeliesInteriors(MeshBuilder& mb, const World& world, const LandmarkPlacement& site)
{
    const Ctx c{mb, wheeliesFrame(world)};
    const std::vector<BankSpec> banks = bankSpecs();
    for (const FloorPlan& p : plans())
        floorAt(c, banks, p);
    coreAt(c, banks, kFloorLL2, kLL2, 4.4f); // the Skydeck express doors, two levels down
    buildBaseInteriors(mb, c.F, site.min - c.F.centre, site.max - c.F.centre);
    lobbyDressing(c);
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
    buildBaseGlass(mb, c.F, wheeliesPlacement(world)->min - c.F.centre, wheeliesPlacement(world)->max - c.F.centre);
    franklinGlass(c);
    // The Ledge: floor, three walls and a roof, all glass.
    const float y = slabY(103);
    for (float zc : kLedgeZ) {
        const float x0 = -kHalfBase - kLedgeOut, x1 = -kHalfBase, z0 = zc - kLedgeWidth * 0.5f, z1 = zc + kLedgeWidth * 0.5f;
        const glm::vec3 t{0.36f, 0.62f, 0.6f}; // laminated low-iron glass, three layers: blue-green on its edges and in the light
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
    const LandmarkPlacement* site = wheeliesPlacement(world);
    if (!site)
        return 0;
    const TowerFrame F = wheeliesFrame(world);
    // The base first: the basement under the tower and the Ledger, and the annex round it.
    if (const int level = baseLevelAt(F, site->min - F.centre, site->max - F.centre, p))
        return level;
    const glm::vec2 d{p.x - F.centre.x, p.z - F.centre.y};
    if (std::abs(d.x) > kHalfBase + kLedgeOut + 0.2f || std::abs(d.y) > kHalfBase)
        return 0;
    const float y = p.y - F.base;
    for (const FloorPlan& fp : plans()) {
        const float y0 = slabY(fp.floor);
        if (y > y0 - 0.6f && y < y0 + fp.ceil)
            return fp.floor;
    }
    return -3; // inside the tower, between the walkable floors (a lift car in its shaft)
}

const char* towerFloorName(int floor)
{
    switch (floor) {
    case kFloorLL2: return "Skydeck entrance";
    case kFloorLL1: return "The Ledger, lower level";
    case 1: return "Lobby";
    case 2: return "The Ledger";
    case 3: return "The Ledger";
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
