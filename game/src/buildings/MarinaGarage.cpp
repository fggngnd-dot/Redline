#include "buildings/MarinaGarage.h"

#include "CarModels.h"
#include "Cars.h"
#include "Signs.h"
#include "Simulation.h"
#include "Surfaces.h"
#include "World.h"
#include "buildings/Collection.h"
#include "buildings/MarinaPity.h"
#include "buildings/TowerDraw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <ostream>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>
#include <sstream>

namespace sandbox::buildings {

using redline::Material;
using redline::MeshBuilder;
using namespace garage;
using draw::boxL;
using draw::Ctx;
using draw::floorQuad;
using draw::quadFacing;
using draw::Rect;
using draw::wallQuad;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kStreet = -0.18f;   // the street beside the site (the kerb is 0.18 m: the plaza is at 0)
constexpr float kWall = 0.3f;       // wall thickness
constexpr float kParapet = 1.1f;    // the open ramp's parapets, over the plaza
constexpr float kCobZone = 11.5f;   // no bays within this of a cob's middle (its core, columns, the lift lobby)
constexpr float kTurnLane = 58.0f;  // bays stop here: the lanes at both ends join the two aisles
constexpr float kShaftHole = 1.75f; // a cob's lift shaft (MarinaPity.cpp kShaftHalf 1.7), with room
constexpr float kStairX0 = -67.0f, kStairX1 = -58.4f, kStairZ0 = 24.4f; // the stair well (to kSouth)

const glm::vec3 kFloorCol{0.56f, 0.55f, 0.53f};
const glm::vec3 kCeilingCol{0.66f, 0.65f, 0.62f};
const glm::vec3 kWallCol{0.74f, 0.73f, 0.7f};
const glm::vec3 kBandCol{0.2f, 0.27f, 0.34f};     // the painted dado: deep slate blue
const glm::vec3 kYellow{0.92f, 0.72f, 0.12f};
const glm::vec3 kWhite{0.9f, 0.9f, 0.86f};
const glm::vec3 kBlack{0.035f, 0.035f, 0.035f};
const glm::vec3 kGreen{0.09f, 0.27f, 0.15f};
const glm::vec3 kLed{1.0f, 0.96f, 0.88f};

float smooth01(float t) { return t * t * (3.0f - 2.0f * t); }

// ---- The bays ---------------------------------------------------------------------------------

struct Built {
    std::vector<GarageBay> bays;
    int wash = -1;
};

std::mutex g_mutex;
std::map<const World*, Built> g_built;

std::vector<std::pair<float, float>> bandSegments()
{
    // The pull-through band, west to east, minus the cobs' zones.
    const float cx = std::abs(cobCentre(0).x);
    return {{-kTurnLane, -cx - kCobZone}, {-cx + kCobZone, cx - kCobZone}, {cx + kCobZone, kTurnLane}};
}

Built build(const World& world)
{
    Built b;
    const LandmarkPlacement* site = marinaPlacement(world);
    if (!site)
        return b;
    const TowerFrame F = marinaLayout(world).frame;
    auto add = [&](GarageBay::Kind k, float x, float z, float yaw, float len, float wid) {
        GarageBay g;
        g.kind = k;
        g.at = F.local(x, kFloor, z);
        g.yaw = yaw;
        g.length = len;
        g.width = wid;
        b.bays.push_back(g);
        return int(b.bays.size()) - 1;
    };
    const float bandZ = (kAisleN + kAisleS) * 0.5f, bandLen = kAisleS - kAisleN;
    int number = 0;
    for (const auto& seg : bandSegments()) {
        const float w = seg.second - seg.first;
        const int n = std::max(1, int(w / kBayWidth));
        const float bw = w / float(n);
        for (int i = 0; i < n; ++i) {
            const float x = seg.first + bw * (float(i) + 0.5f);
            const bool wash = b.wash < 0 && seg.first < -kTurnLane + 1.0f; // the west end's lone bay: the wash
            const int k = add(wash ? GarageBay::Kind::Wash : GarageBay::Kind::PullThrough, x, bandZ, 0.0f, bandLen, bw);
            if (wash)
                b.wash = k;
            else
                b.bays[size_t(k)].number = ++number;
        }
    }
    // The school bus's own bay: the pull-through in the middle, painted for it.
    int middle = -1;
    for (size_t i = 0; i < b.bays.size(); ++i)
        if (b.bays[i].kind == GarageBay::Kind::PullThrough &&
            (middle < 0 || std::abs(b.bays[i].at.x - F.centre.x) < std::abs(b.bays[size_t(middle)].at.x - F.centre.x)))
            middle = int(i);
    if (middle >= 0)
        b.bays[size_t(middle)].reserved = "school-bus";
    // Along the south wall: long bays (coaches, RVs) and, near the east cob's lift, the Collection's long cars.
    const float longZ = (kLongBayN + kSouth) * 0.5f;
    for (float x0 : {-54.0f, -38.0f, -22.0f, 18.0f, 34.0f})
        b.bays[size_t(add(GarageBay::Kind::Long, x0 + 8.0f, longZ - 0.2f, kPi * 0.5f, 16.0f, 4.0f))].number = ++number;
    std::vector<int> collectionBays;
    for (int i = 0; i < 6; ++i)
        collectionBays.push_back(add(GarageBay::Kind::PullThrough, -6.0f + 4.0f * (float(i) + 0.5f), (22.0f + kSouth) * 0.5f, 0.0f, 8.0f, 4.0f));
    size_t next = 0;
    for (const OneOff& c : collection()) {
        const int m = collectionModel(c);
        if (m < 0 || next >= collectionBays.size())
            continue;
        const CarDesign& d = carCatalogue()[size_t(m)];
        if (tooBigForTheCobs(d.length, d.width))
            b.bays[size_t(collectionBays[next++])].reserved = c.id;
    }
    for (int k : collectionBays)
        if (b.bays[size_t(k)].reserved.empty())
            b.bays[size_t(k)].number = ++number; // spare: anyone's
    return b;
}

const Built& built(const World& world)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_built.find(&world);
    if (it == g_built.end())
        it = g_built.emplace(&world, build(world)).first;
    return it->second;
}

// A digit painted on the floor, stencil style (seven bars), reading toward `up` (local x/z), `h` tall.
void floorDigit(const Ctx& c, glm::vec2 at, glm::vec2 up, float h, int d, float y, const glm::vec3& col)
{
    static const uint8_t segs[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const glm::vec2 right(-up.y, up.x);
    const float w = h * 0.55f, t = h * 0.13f;
    // a top, b top-right, c bottom-right, d bottom, e bottom-left, f top-left, g middle
    struct S { float x0, y0, x1, y1; };
    const S s[7] = {{-w / 2, h / 2 - t, w / 2, h / 2},  {w / 2 - t, 0, w / 2, h / 2}, {w / 2 - t, -h / 2, w / 2, 0}, {-w / 2, -h / 2, w / 2, -h / 2 + t},
                    {-w / 2, -h / 2, -w / 2 + t, 0}, {-w / 2, 0, -w / 2 + t, h / 2},  {-w / 2, -t / 2, w / 2, t / 2}};
    for (int i = 0; i < 7; ++i) {
        if (!(segs[d % 10] & (1 << i)))
            continue;
        const float g = t * 0.25f; // stencil gaps at the bars' ends
        const glm::vec2 a = at + right * (s[i].x0 + g) + up * (s[i].y0 + g), b = at + right * (s[i].x1 - g) + up * (s[i].y0 + g);
        const glm::vec2 cc = at + right * (s[i].x1 - g) + up * (s[i].y1 - g), dd = at + right * (s[i].x0 + g) + up * (s[i].y1 - g);
        quadFacing(c.mb, c.P(a.x, y, a.y), c.P(b.x, y, b.y), c.P(cc.x, y, cc.y), c.P(dd.x, y, dd.y), {0, 1, 0}, col, Material::Plain);
    }
}

void floorNumber(const Ctx& c, glm::vec2 at, glm::vec2 up, float h, int n, const glm::vec3& col)
{
    const glm::vec2 right(-up.y, up.x);
    const std::string s = std::to_string(n);
    const float step = h * 0.72f;
    for (size_t i = 0; i < s.size(); ++i)
        floorDigit(c, at + right * (step * (float(i) - float(s.size() - 1) * 0.5f)), up, h, s[i] - '0', kFloor + 0.016f, col);
}

// A painted line on the floor between two local points.
void floorLine(const Ctx& c, glm::vec2 a, glm::vec2 b, float w, const glm::vec3& col, float y = kFloor + 0.014f)
{
    const glm::vec2 d = glm::normalize(b - a), n(-d.y * w * 0.5f, d.x * w * 0.5f);
    quadFacing(c.mb, c.P(a.x - n.x, y, a.y - n.y), c.P(b.x - n.x, y, b.y - n.y), c.P(b.x + n.x, y, b.y + n.y), c.P(a.x + n.x, y, a.y + n.y),
               {0, 1, 0}, col, Material::Plain);
}

// An arrow painted on the floor pointing along `dir`.
void floorArrow(const Ctx& c, glm::vec2 at, glm::vec2 dir, float len, float y = kFloor + 0.015f)
{
    const glm::vec2 side(-dir.y, dir.x);
    const glm::vec2 tail = at - dir * (len * 0.5f), neck = at + dir * (len * 0.15f), tip = at + dir * (len * 0.5f);
    floorLine(c, tail, neck, len * 0.14f, kWhite, y);
    const glm::vec2 l = neck + side * (len * 0.22f), r = neck - side * (len * 0.22f);
    c.mb.triangle(c.P(l.x, y, l.y), c.P(tip.x, y, tip.y), c.P(r.x, y, r.y), kWhite, Material::Plain);
    c.mb.triangle(c.P(r.x, y, r.y), c.P(tip.x, y, tip.y), c.P(l.x, y, l.y), kWhite, Material::Plain);
}

// A column on the floor: concrete, a yellow-and-black guard band, the bay's light strip.
void column(const Ctx& c, float x, float z, float half)
{
    const Surfaces& sf = surfaces();
    c.mb.texture = sf.concrete;
    boxL(c, {x - half, kFloor, z - half}, {x + half, kCeiling, z + half}, kWallCol, Material::Concrete);
    c.mb.texture = -1;
    const float e = half + 0.012f;
    boxL(c, {x - e, kFloor, z - e}, {x + e, kFloor + 1.1f, z + e}, kYellow, Material::Plain);
    for (float y = kFloor + 0.16f; y < kFloor + 1.0f; y += 0.3f)
        boxL(c, {x - e - 0.004f, y, z - e - 0.004f}, {x + e + 0.004f, y + 0.13f, z + e + 0.004f}, kBlack, Material::Plain);
}

// Lamps: LED battens under the slab (local), rows along x.
struct Batten {
    glm::vec3 at;
    bool alongX;
};

std::vector<Batten> battens()
{
    std::vector<Batten> v;
    auto row = [&](float z, float x0, float x1, float step) {
        for (float x = x0; x <= x1 + 0.01f; x += step)
            v.push_back({{x, kCeiling - kBeam - 0.06f, z}, true});
    };
    row(-16.2f, -63.0f, 63.0f, 6.0f);  // the north aisle
    row(-25.0f, -63.0f, 9.0f, 6.0f);   // ...wider west of the ramp's foot
    row(-5.0f, -62.0f, 62.0f, 5.0f);   // over the bays
    row(7.0f, -62.0f, 62.0f, 5.0f);
    row(18.0f, -63.0f, 63.0f, 6.0f);   // the south aisle
    row(27.6f, -54.0f, 63.0f, 6.0f);   // the long bays
    // None in the lift shafts' way.
    v.erase(std::remove_if(v.begin(), v.end(), [](const Batten& b) {
                for (int cob = 0; cob < 2; ++cob)
                    if (std::abs(b.at.x - cobCentre(cob).x) < kShaftHole + 0.8f && std::abs(b.at.z - cobCentre(cob).y) < kShaftHole + 0.3f)
                        return true;
                return false;
            }),
            v.end());
    return v;
}

} // namespace

// ---- Public: the layout --------------------------------------------------------------------

float garageRampY(float x)
{
    const float t = std::clamp((kRampTop - x) / (kRampTop - kRampFoot), 0.0f, 1.0f);
    return kStreet + (kFloor - kStreet) * smooth01(t);
}

bool tooBigForTheCobs(float length, float width) { return length > 6.2f || width > 2.45f; }

const std::vector<GarageBay>& marinaGarageBays(const World& world) { return built(world).bays; }

bool inMarinaGarage(const World& world, const glm::vec3& p)
{
    if (!marinaPlacement(world))
        return false;
    const TowerFrame F = marinaLayout(world).frame;
    const float x = p.x - F.centre.x, z = p.z - F.centre.y, y = p.y - F.base;
    const bool onRamp = x > kRampFoot && x < kRampStreet && z > kNorth && z < kRampSouth && y > garageRampY(x) - 1.0f && y < garageRampY(x) + 5.0f;
    const bool under = x > -kHalfX && x < kHalfX && z > kNorth && z < kSouth && y > kFloor - 1.0f && y < kCeiling + 0.2f &&
                       !(x > kRampRoof && z < kRampSouth + kWall);
    return onRamp || under;
}

int marinaGarageBayAt(const World& world, const glm::vec3& p, float margin)
{
    const auto& bays = marinaGarageBays(world);
    for (size_t i = 0; i < bays.size(); ++i) {
        const GarageBay& b = bays[i];
        if (std::abs(p.y - b.at.y) > 2.5f)
            continue;
        const glm::vec2 f(std::sin(b.yaw), std::cos(b.yaw)), s(f.y, -f.x), d(p.x - b.at.x, p.z - b.at.z);
        if (std::abs(glm::dot(d, f)) <= b.length * 0.5f + margin && std::abs(glm::dot(d, s)) <= b.width * 0.5f + margin)
            return int(i);
    }
    return -1;
}

int marinaGarageReserved(const World& world, const std::string& id)
{
    const auto& bays = marinaGarageBays(world);
    for (size_t i = 0; i < bays.size(); ++i)
        if (bays[i].reserved == id)
            return int(i);
    return -1;
}

void addMarinaGarageLayout(TowerLayout& L)
{
    const TowerFrame& F = L.frame;
    TowerRoom room; // indoors: no rain or snow down here, lit
    // A little past the walls and up to the plaza: a wall standing exactly on the box's edge
    // flickered in and out of it pixel column by pixel column, half of it lit by the sun.
    constexpr float kPad = 0.4f;
    // Two boxes: west of the ramp roof's edge the whole width, east of it only south of the
    // ramp (the ramp's open cut gets the rain).
    room.light = {1.0f, 0.96f, 0.9f};
    room.name = "Big-vehicle garage";
    room.box.include(F.local(-kHalfX - kPad, kFloor, kNorth - kPad));
    room.box.include(F.local(kRampRoof, 0.0f, kSouth + kPad));
    L.rooms.push_back(room);
    room.box = {};
    room.box.include(F.local(kRampRoof, kFloor, kRampSouth));
    room.box.include(F.local(kHalfX + kPad, 0.0f, kSouth + kPad));
    L.rooms.push_back(room);
    for (const Batten& b : battens()) {
        redline::LocalLight l;
        l.position = F.local(b.at.x, b.at.y - 0.05f, b.at.z);
        // Down onto the floor 4.8 m below: a bright pool under each, falling off between them.
        l.radius = 11.0f;
        l.color = kLed * 4.5f;
        l.direction = {0, -1, 0};
        l.cosOuter = std::cos(glm::radians(62.0f));
        l.cosInner = std::cos(glm::radians(28.0f));
        L.lamps.push_back(l);
    }
    // The roofed end of the ramp, and the wash bay's own bright lights.
    for (float x : {5.0f, 11.0f}) {
        redline::LocalLight l;
        l.position = F.local(x, kCeiling - 0.1f, (kNorth + kRampSouth) * 0.5f);
        l.radius = 10.0f;
        l.color = kLed * 3.0f;
        L.lamps.push_back(l);
    }
}

// ---- The geometry --------------------------------------------------------------------------

void buildMarinaGarage(MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far)
{
    const Surfaces& sf = surfaces();
    const TowerFrame F = marinaLayout(world).frame;
    Ctx c{mb, F};
    const glm::vec2 lo = site.min - F.centre, hi = site.max - F.centre;
    const Rect cut{kRampRoof, kNorth - kWall, hi.x + 0.01f, kRampSouth + kWall}; // the ramp's open cut through the plaza
    const Rect well{kStairX0 - kWall, kStairZ0 - kWall, kStairX1, kSouth + kWall};
    // The cobs' lift shafts come down through the plaza and the slab to the garage: holes for them.
    std::vector<Rect> shafts;
    for (int cob = 0; cob < 2; ++cob) {
        const glm::vec2 o = cobCentre(cob);
        shafts.push_back({o.x - kShaftHole, o.y - kShaftHole, o.x + kShaftHole, o.y + kShaftHole});
    }

    // The plaza over it all (with the cut and the stair well open), and its kerb round the site's edge.
    {
        std::vector<Rect> top;
        std::vector<Rect> holes = shafts;
        holes.push_back(cut);
        holes.push_back(well);
        draw::subtractRects({lo.x, lo.y, hi.x, hi.y}, holes, top);
        c.mb.texture = sf.sidewalk;
        for (const Rect& r : top)
            floorQuad(c, r.x0, r.z0, r.x1, r.z1, 0.0f, glm::vec3(0.8f, 0.78f, 0.74f), Material::Concrete);
        c.mb.texture = sf.concrete;
        const glm::vec3 kerb(0.88f);
        wallQuad(c, {lo.x, lo.y}, {hi.x, lo.y}, kStreet, 0.0f, {0, 0, -1}, kerb, Material::Concrete);
        wallQuad(c, {lo.x, hi.y}, {hi.x, hi.y}, kStreet, 0.0f, {0, 0, 1}, kerb, Material::Concrete);
        wallQuad(c, {lo.x, lo.y}, {lo.x, hi.y}, kStreet, 0.0f, {-1, 0, 0}, kerb, Material::Concrete);
        wallQuad(c, {hi.x, lo.y}, {hi.x, kNorth - kWall}, kStreet, 0.0f, {1, 0, 0}, kerb, Material::Concrete);
        wallQuad(c, {hi.x, kRampSouth + kWall}, {hi.x, hi.y}, kStreet, 0.0f, {1, 0, 0}, kerb, Material::Concrete);
        c.mb.texture = -1;
    }
    if (far)
        return;

    // The ramp: surface, kerbs, walls, parapets, the clearance bar, lamps on the parapets.
    {
        const float z0 = kNorth, z1 = kRampSouth, kerbW = 0.35f, kerbH = 0.15f;
        c.mb.texture = sf.concrete;
        for (float x = kRampFoot; x < kRampStreet - 0.01f; x += 1.0f) {
            const float x1 = std::min(x + 1.0f, kRampStreet);
            const float ya = garageRampY(x), yb = garageRampY(x1);
            quadFacing(c.mb, c.P(x, ya, z0), c.P(x1, yb, z0), c.P(x1, yb, z1), c.P(x, ya, z1), {0, 1, 0}, glm::vec3(0.6f, 0.59f, 0.57f),
                       Material::Concrete);
            // Kerbs along both walls (where it's below the street: the mouth is level with the road).
            if (x < kRampTop - 1.0f)
                for (float zk : {z0, z1 - kerbW}) {
                    quadFacing(c.mb, c.P(x, ya + kerbH, zk), c.P(x1, yb + kerbH, zk), c.P(x1, yb + kerbH, zk + kerbW), c.P(x, ya + kerbH, zk + kerbW),
                               {0, 1, 0}, glm::vec3(0.7f), Material::Concrete);
                    const float face = zk == z0 ? zk + kerbW : zk;
                    quadFacing(c.mb, c.P(x, ya, face), c.P(x1, yb, face), c.P(x1, yb + kerbH, face), c.P(x, ya + kerbH, face),
                               {0, 0, zk == z0 ? 1.0f : -1.0f}, glm::vec3(0.7f), Material::Concrete);
                }
            // The walls: up to the plaza (the slab's underside where it's roofed), and the parapets over the open part.
            const float topA = x < kRampRoof ? kCeiling : 0.0f;
            c.mb.texture = sf.concrete;
            quadFacing(c.mb, c.P(x, ya, z0), c.P(x1, yb, z0), c.P(x1, topA, z0), c.P(x, topA, z0), {0, 0, 1}, kWallCol, Material::Concrete);
            if (x >= kRampRoof - 0.01f)
                quadFacing(c.mb, c.P(x, ya, z1), c.P(x1, yb, z1), c.P(x1, 0.0f, z1), c.P(x, 0.0f, z1), {0, 0, -1}, kWallCol, Material::Concrete);
            // The dado band, painted where you'd scrape it.
            c.mb.texture = -1;
            for (float zz : {z0 + 0.004f, z1 - 0.004f})
                if (zz < z1 - 0.1f || x >= kRampRoof - 0.01f) {
                    const float n = zz < z1 - 0.1f ? 1.0f : -1.0f;
                    quadFacing(c.mb, c.P(x, ya, zz), c.P(x1, yb, zz), c.P(x1, yb + 1.0f, zz), c.P(x, ya + 1.0f, zz), {0, 0, n}, kBandCol, Material::Plain);
                    quadFacing(c.mb, c.P(x, ya + 1.0f, zz), c.P(x1, yb + 1.0f, zz), c.P(x1, yb + 1.12f, zz), c.P(x, ya + 1.12f, zz), {0, 0, n}, kYellow,
                               Material::Plain);
                }
            c.mb.texture = sf.concrete;
            // Its centre line: double yellow (two-way).
            for (float dz : {-0.12f, 0.12f}) {
                const float zc = (z0 + z1) * 0.5f + dz;
                quadFacing(c.mb, c.P(x, ya + 0.006f, zc - 0.05f), c.P(x1, yb + 0.006f, zc - 0.05f), c.P(x1, yb + 0.006f, zc + 0.05f),
                           c.P(x, ya + 0.006f, zc + 0.05f), {0, 1, 0}, kYellow, Material::Plain);
            }
        }
        c.mb.texture = -1;
        // Where the ramp's foot stands proud of the garage floor (west of the roof line): its edge, and a rail.
        for (float x = kRampFoot; x < kRampRoof; x += 1.0f) {
            const float ya = garageRampY(x), yb = garageRampY(x + 1.0f);
            quadFacing(c.mb, c.P(x, kFloor, z1), c.P(x + 1.0f, kFloor, z1), c.P(x + 1.0f, yb, z1), c.P(x, ya, z1), {0, 0, 1}, glm::vec3(0.62f),
                       Material::Concrete);
        }
        for (float x = 7.0f; x <= kRampRoof; x += 2.33f)
            boxL(c, {x - 0.05f, kFloor, z1 + 0.05f}, {x + 0.05f, garageRampY(x) + 1.0f, z1 + 0.15f}, kYellow, Material::Metal);
        for (float h : {0.5f, 1.0f})
            for (float x = 7.0f; x < kRampRoof; x += 1.0f)
                quadFacing(c.mb, c.P(x, garageRampY(x) + h, z1 + 0.15f), c.P(x + 1.0f, garageRampY(x + 1.0f) + h, z1 + 0.15f),
                           c.P(x + 1.0f, garageRampY(x + 1.0f) + h + 0.08f, z1 + 0.15f), c.P(x, garageRampY(x) + h + 0.08f, z1 + 0.15f), {0, 0, 1},
                           kYellow, Material::Metal);
        // Parapets along the open cut (the sidewalk crossing at the mouth left open).
        c.mb.texture = sf.concrete;
        boxL(c, {kRampRoof, 0.0f, z0 - kWall}, {hi.x - 5.0f, kParapet, z0}, kWallCol, Material::Concrete);
        boxL(c, {kRampRoof, 0.0f, z1}, {hi.x - 5.0f, kParapet, z1 + kWall}, kWallCol, Material::Concrete);
        // The slab's edge over the roofed end, facing up the ramp.
        wallQuad(c, {kRampRoof, z0}, {kRampRoof, z1}, kCeiling, kParapet, {1, 0, 0}, kWallCol, Material::Concrete);
        boxL(c, {kRampRoof - 0.3f, 0.0f, z0}, {kRampRoof, kParapet, z1}, kWallCol, Material::Concrete);
        c.mb.texture = -1;
        // The clearance bar: a yellow-and-black beam on chains from a gantry, 4.9 m over the ramp.
        {
            const float x = 17.0f, y = garageRampY(x) + 4.9f;
            boxL(c, {x - 0.15f, kParapet, z0 - kWall}, {x + 0.15f, kParapet + 0.25f, z1 + kWall}, glm::vec3(0.12f), Material::Metal);
            for (float z : {z0 - 0.15f, z1 + 0.15f})
                boxL(c, {x - 0.12f, 0.0f, z - 0.12f}, {x + 0.12f, kParapet + 0.25f, z + 0.12f}, glm::vec3(0.12f), Material::Metal);
            for (float z : {z0 + 1.0f, z1 - 1.0f})
                boxL(c, {x - 0.015f, y + 0.25f, z - 0.015f}, {x + 0.015f, kParapet, z + 0.015f}, glm::vec3(0.3f), Material::Metal);
            const float n = 10.0f;
            for (int i = 0; i < int(n); ++i) {
                const float za = z0 + 0.4f + (z1 - z0 - 0.8f) * float(i) / n, zb = z0 + 0.4f + (z1 - z0 - 0.8f) * float(i + 1) / n;
                boxL(c, {x - 0.1f, y, za}, {x + 0.1f, y + 0.25f, zb}, i % 2 ? kBlack : kYellow, Material::Plain);
            }
            draw::signAt(c, "CLEARANCE 4.9 M", {x + 0.16f, kParapet + 0.9f, (z0 + z1) * 0.5f}, {1, 0, 0}, 0.6f);
            boxL(c, {x - 0.05f, kParapet + 0.25f, (z0 + z1) * 0.5f - 2.6f}, {x + 0.15f, kParapet + 1.25f, (z0 + z1) * 0.5f + 2.6f}, glm::vec3(0.1f),
                 Material::Metal);
        }
        draw::signAt(c, "BIG VEHICLE GARAGE", {hi.x - 4.0f, kParapet + 1.0f, z1 + kWall + 0.02f}, {0, 0, 1}, 0.55f);
        draw::signAt(c, "BIG VEHICLE GARAGE", {hi.x - 4.0f, kParapet + 1.0f, z0 - kWall - 0.02f}, {0, 0, -1}, 0.55f);
        for (float x : {hi.x - 4.0f}) { // the sign's posts
            for (float z : {z1 + kWall + 0.02f, z0 - kWall - 0.02f})
                for (float dx : {-1.9f, 1.9f})
                    boxL(c, {x + dx - 0.04f, 0.0f, z - 0.04f}, {x + dx + 0.04f, kParapet + 1.3f, z + 0.04f}, glm::vec3(0.1f), Material::Metal);
        }
        // Lamps over the open ramp, on the parapets.
        for (float x = 24.0f; x < hi.x - 6.0f; x += 12.0f) {
            boxL(c, {x - 0.05f, kParapet, z1 + 0.1f}, {x + 0.05f, kParapet + 3.2f, z1 + 0.2f}, glm::vec3(0.15f), Material::Metal);
            boxL(c, {x - 0.3f, kParapet + 3.1f, z1 - 0.6f}, {x + 0.3f, kParapet + 3.2f, z1 + 0.2f}, glm::vec3(0.15f), Material::Metal);
            boxL(c, {x - 0.25f, kParapet + 3.08f, z1 - 0.55f}, {x + 0.25f, kParapet + 3.1f, z1 + 0.1f}, kLed, Material::Emissive);
        }
        floorArrow(c, {40.0f, (z0 + z1) * 0.5f + 2.3f}, {-1, 0}, 4.0f, garageRampY(40.0f) + 0.012f);
        floorArrow(c, {40.0f, (z0 + z1) * 0.5f - 2.3f}, {1, 0}, 4.0f, garageRampY(40.0f) + 0.012f);
    }

    // The garage: floor, slab, beams, walls.
    {
        std::vector<Rect> floors;
        draw::subtractRects({-kHalfX, kNorth, kRampRoof, kSouth}, {{kRampFoot, kNorth, kRampRoof, kRampSouth}}, floors);
        floors.push_back({kRampRoof, kRampSouth + kWall, kHalfX, kSouth});
        c.mb.texture = sf.polished;
        for (const Rect& r : floors)
            floorQuad(c, r.x0, r.z0, r.x1, r.z1, kFloor, kFloorCol, Material::Concrete);
        c.mb.texture = sf.concrete;
        std::vector<Rect> ceil, holes = shafts;
        holes.push_back(well);
        draw::subtractRects({-kHalfX, kNorth, kRampRoof, kSouth}, holes, ceil);
        draw::subtractRects({kRampRoof, kRampSouth + kWall, kHalfX, kSouth}, holes, ceil);
        for (const Rect& r : ceil)
            floorQuad(c, r.x0, r.z0, r.x1, r.z1, kCeiling, kCeilingCol, Material::Concrete, true);
        // Beams: north-south on the bay lines every 10 m, east-west over the aisles' edges.
        const float yb = kCeiling - kBeam;
        for (float x = -60.0f; x <= 60.0f; x += 10.0f) {
            const float zn = x < kRampRoof ? kNorth : kRampSouth + kWall;
            bool split = false;
            for (const Rect& h : shafts)
                if (x + 0.25f > h.x0 && x - 0.25f < h.x1) { // round the shaft, not through it
                    boxL(c, {x - 0.25f, yb, zn}, {x + 0.25f, kCeiling, h.z0}, kCeilingCol, Material::Concrete);
                    boxL(c, {x - 0.25f, yb, h.z1}, {x + 0.25f, kCeiling, kSouth}, kCeilingCol, Material::Concrete);
                    split = true;
                }
            if (!split)
                boxL(c, {x - 0.25f, yb, zn}, {x + 0.25f, kCeiling, kSouth}, kCeilingCol, Material::Concrete);
        }
        for (float z : {kAisleN, 1.0f, kAisleS, kLongBayN - 4.0f})
            boxL(c, {-kHalfX, yb, z - 0.25f}, {kHalfX, kCeiling, z + 0.25f}, kCeilingCol, Material::Concrete);
        // Walls (the dado band painted on them).
        c.mb.texture = sf.concrete;
        struct W { glm::vec2 a, b; glm::vec3 n; };
        const W walls[] = {{{-kHalfX, kNorth}, {-kHalfX, kSouth}, {1, 0, 0}},
                           {{kHalfX, kRampSouth + kWall}, {kHalfX, kSouth}, {-1, 0, 0}},
                           {{-kHalfX, kSouth}, {kHalfX, kSouth}, {0, 0, -1}},
                           {{-kHalfX, kNorth}, {kRampFoot, kNorth}, {0, 0, 1}},
                           {{kRampRoof, kRampSouth + kWall}, {kHalfX, kRampSouth + kWall}, {0, 0, 1}}};
        for (const W& w : walls)
            wallQuad(c, w.a, w.b, kFloor, kCeiling, w.n, kWallCol, Material::Concrete);
        c.mb.texture = -1;
        for (const W& w : walls) {
            wallQuad(c, w.a, w.b, kFloor, kFloor + 1.2f, w.n, kBandCol, Material::Plain, 0.006f);
            wallQuad(c, w.a, w.b, kFloor + 1.2f, kFloor + 1.32f, w.n, kYellow, Material::Plain, 0.006f);
        }
        // Columns on every other bay line, at both ends of the bays and in their middle; four round each cob's core.
        for (const auto& seg : bandSegments())
            for (float x = seg.first; x <= seg.second + 0.01f; x += kBayWidth * 2.0f)
                for (float z : {kAisleN + 0.35f, 1.0f, kAisleS - 0.35f})
                    column(c, x, z, 0.3f);
        for (int cob = 0; cob < 2; ++cob) {
            const glm::vec2 o = cobCentre(cob);
            for (float dx : {-6.5f, 6.5f})
                for (float dz : {-6.5f, 6.5f})
                    column(c, o.x + dx, o.y + dz, 0.45f);
        }
        // Pilasters along the south wall between the long bays.
        for (float x : {-54.0f, -38.0f, -22.0f, -6.0f, 18.0f, 34.0f, 50.0f})
            column(c, x, kSouth - 0.3f, 0.3f);
    }

    // Painted: bay lines and numbers, aisle arrows, the lift walkways, the wash bay, the Collection's bays.
    {
        const auto& bays = marinaGarageBays(world);
        for (const GarageBay& b : bays) {
            const glm::vec2 m(b.at.x - F.centre.x, b.at.z - F.centre.y);
            const glm::vec2 f(std::sin(b.yaw), std::cos(b.yaw)), s(f.y, -f.x);
            const glm::vec3 lineCol = b.reserved == "school-bus" ? kYellow : kWhite;
            for (float side : {-1.0f, 1.0f})
                floorLine(c, m + s * (side * b.width * 0.5f) - f * (b.length * 0.5f), m + s * (side * b.width * 0.5f) + f * (b.length * 0.5f), 0.12f, lineCol);
            if (b.kind == GarageBay::Kind::Long)
                floorLine(c, m - s * (b.width * 0.5f) - f * (b.length * 0.5f), m - s * (b.width * 0.5f) + f * (b.length * 0.5f), 0.12f, lineCol);
            if (b.kind != GarageBay::Kind::Long && b.length < 10.0f) // the Collection's bays: a closed end at the wall
                floorLine(c, m + f * (b.length * 0.5f) - s * (b.width * 0.5f), m + f * (b.length * 0.5f) + s * (b.width * 0.5f), 0.12f, lineCol);
            if (b.number > 0) {
                const glm::vec2 up = b.kind == GarageBay::Kind::Long ? glm::vec2(0, -1) : glm::vec2(0, -1);
                if (b.kind == GarageBay::Kind::Long)
                    floorNumber(c, m - glm::vec2(0, -0.4f), up, 1.2f, b.number, kWhite);
                else {
                    // Read from the aisle at each end: the far end of the bay is "up".
                    floorNumber(c, m - f * (b.length * 0.5f - 1.4f), -up, 1.3f, b.number, kWhite);
                    if (b.length > 10.0f)
                        floorNumber(c, m + f * (b.length * 0.5f - 1.4f), up, 1.3f, b.number, kWhite);
                }
            }
            if (b.reserved == "school-bus") {
                // Its own bay, marked like a bus stop: yellow hatching at both ends, a yellow box down the middle.
                for (float e : {-1.0f, 1.0f})
                    for (int k = 0; k < 4; ++k) {
                        const glm::vec2 a = m + f * (e * (b.length * 0.5f - 0.6f - float(k) * 0.9f)) - s * (b.width * 0.42f);
                        floorLine(c, a, a + s * (b.width * 0.84f) + f * (e * -0.5f), 0.22f, kYellow);
                    }
                floorLine(c, m - f * 5.8f - s * 1.5f, m + f * 5.8f - s * 1.5f, 0.1f, kYellow);
                floorLine(c, m - f * 5.8f + s * 1.5f, m + f * 5.8f + s * 1.5f, 0.1f, kYellow);
                draw::signAt(c, "SCHOOL BUS", {m.x, kCeiling - kBeam - 0.5f, kAisleN - 0.02f}, {0, 0, -1}, 0.45f);
                boxL(c, {m.x - 1.5f, kCeiling - kBeam - 0.78f, kAisleN}, {m.x + 1.5f, kCeiling - kBeam - 0.22f, kAisleN + 0.04f}, kBlack, Material::Metal);
            }
            if (b.kind == GarageBay::Kind::Wash) {
                // The wash bay: a blue epoxy floor falling to a grated drain down the middle, two brush
                // columns and a spray arch, a hose reel on the column, the sign over it.
                floorQuad(c, m.x - b.width * 0.5f + 0.1f, m.y - b.length * 0.5f, m.x + b.width * 0.5f - 0.1f, m.y + b.length * 0.5f, kFloor + 0.01f,
                          glm::vec3(0.16f, 0.3f, 0.42f), Material::Plain);
                for (float z = m.y - b.length * 0.5f + 1.0f; z < m.y + b.length * 0.5f - 1.0f; z += 0.5f)
                    boxL(c, {m.x - 0.25f, kFloor + 0.012f, z}, {m.x + 0.25f, kFloor + 0.02f, z + 0.3f}, glm::vec3(0.05f), Material::Metal);
                const float arch = m.y + 2.0f;
                for (float side : {-1.0f, 1.0f}) {
                    const float x = m.x + side * (b.width * 0.5f - 0.45f);
                    boxL(c, {x - 0.08f, kFloor, arch - 0.08f}, {x + 0.08f, kCeiling - kBeam - 0.3f, arch + 0.08f}, glm::vec3(0.75f), Material::Metal);
                    for (float z : {arch - 2.2f, arch + 2.2f}) {
                        c.mb.cylinder(c.P(x, kFloor + 0.2f, z), 0.32f, 3.4f, glm::vec3(0.12f, 0.35f, 0.78f), Material::Plain, 16);
                        boxL(c, {x - 0.05f, kFloor, z - 0.05f}, {x + 0.05f, kFloor + 3.9f, z + 0.05f}, glm::vec3(0.7f), Material::Metal);
                    }
                }
                boxL(c, {m.x - b.width * 0.5f + 0.37f, kCeiling - kBeam - 0.45f, arch - 0.08f},
                     {m.x + b.width * 0.5f - 0.37f, kCeiling - kBeam - 0.3f, arch + 0.08f}, glm::vec3(0.75f), Material::Metal);
                for (float x = m.x - b.width * 0.5f + 0.8f; x < m.x + b.width * 0.5f - 0.6f; x += 0.55f)
                    boxL(c, {x - 0.03f, kCeiling - kBeam - 0.52f, arch - 0.03f}, {x + 0.03f, kCeiling - kBeam - 0.45f, arch + 0.03f}, glm::vec3(0.2f),
                         Material::Metal);
                draw::signAt(c, "WASH BAY", {m.x, kCeiling - kBeam - 0.45f, kAisleN - 0.02f}, {0, 0, -1}, 0.45f);
                boxL(c, {m.x - 1.4f, kCeiling - kBeam - 0.72f, kAisleN}, {m.x + 1.4f, kCeiling - kBeam - 0.18f, kAisleN + 0.04f}, kBlack, Material::Metal);
                // The hose reel on the wall at the turn lane.
                const float hx = -kHalfX + 0.02f;
                c.mb.cylinder(c.P(hx + 0.15f, kFloor + 1.3f, m.y - 0.35f), 0.35f, 0.06f, glm::vec3(0.75f, 0.1f, 0.08f), Material::Plain, 16);
                boxL(c, {hx, kFloor + 0.9f, m.y - 0.45f}, {hx + 0.12f, kFloor + 1.7f, m.y + 0.45f}, glm::vec3(0.6f), Material::Metal);
            }
            if (!b.reserved.empty() && b.reserved != "school-bus") {
                // A Collection car's bay: its plaque on a post at the aisle end, a dark floor inset.
                floorQuad(c, m.x - b.width * 0.5f + 0.1f, m.y - b.length * 0.5f + 0.1f, m.x + b.width * 0.5f - 0.1f, m.y + b.length * 0.5f - 0.1f,
                          kFloor + 0.01f, glm::vec3(0.12f, 0.12f, 0.13f), Material::Plain);
                for (const OneOff& car : collection())
                    if (b.reserved == car.id) {
                        const glm::vec3 at = c.P(m.x + b.width * 0.5f - 0.4f, kFloor + 1.05f, m.y - b.length * 0.5f - 0.25f);
                        c.mb.box(at + glm::vec3(-0.04f, -1.05f, 0.02f), at + glm::vec3(0.04f, -0.12f, 0.1f), glm::vec3(0.03f), Material::Metal);
                        c.mb.box(at + glm::vec3(-0.62f, -0.13f, 0.04f), at + glm::vec3(0.62f, 0.13f, 0.08f), glm::vec3(0.05f, 0.04f, 0.03f), Material::Metal);
                        if (const SignRef* s = signNamed(car.plaque))
                            wallSign(c.mb, at, {0, 0, -1}, 0.15f, *s, 1.2f);
                    }
            }
        }
        // Aisle arrows: one way round (east along the north aisle into the bays, west along the south aisle).
        // One way round, the way you come off the ramp: west along the north aisle (turning left, south, into
        // the bays), east along the south aisle, south down the west end, north up the east end.
        for (float x = -50.0f; x <= 50.0f; x += 20.0f) {
            floorArrow(c, {x, -16.2f}, {-1, 0}, 3.0f);
            floorArrow(c, {x, 18.0f}, {1, 0}, 3.0f);
        }
        floorArrow(c, {-4.0f, -25.0f}, {-1, 0}, 3.0f);
        for (float z : {-6.0f, 8.0f}) {
            floorArrow(c, {-62.5f, z}, {0, 1}, 3.0f);
            floorArrow(c, {62.5f, z}, {0, -1}, 3.0f);
        }
        // The lifts' walkways: green, from each cob's lift door down to the south aisle, edged in white.
        for (int cob = 0; cob < 2; ++cob) {
            const glm::vec2 o = cobCentre(cob);
            const float z0 = o.y + 1.9f;
            floorQuad(c, o.x - 1.2f, z0, o.x + 1.2f, kAisleS, kFloor + 0.01f, kGreen, Material::Plain);
            floorLine(c, {o.x - 1.25f, z0}, {o.x - 1.25f, kAisleS}, 0.1f, kWhite);
            floorLine(c, {o.x + 1.25f, z0}, {o.x + 1.25f, kAisleS}, 0.1f, kWhite);
            for (float z = kAisleS + 0.6f; z < 22.0f; z += 0.9f) // a zebra across the south aisle
                floorQuad(c, o.x - 1.4f, z, o.x + 1.4f, z + 0.45f, kFloor + 0.012f, kWhite, Material::Plain);
            draw::signAt(c, "TO THE TOWERS", {o.x, kCeiling - kBeam - 0.45f, kAisleS + 0.02f}, {0, 0, 1}, 0.4f);
        }
    }

    // The workshop corner by the east cob: a long bench, a red tool chest, a tyre rack, a compressor, drums.
    {
        const glm::vec2 o = cobCentre(1);
        const float x0 = o.x + 2.5f, z = o.y + 8.2f; // south of the core, between its columns and the aisle
        c.mb.texture = sf.wood;
        boxL(c, {x0, kFloor + 0.88f, z}, {x0 + 3.6f, kFloor + 0.94f, z + 0.8f}, glm::vec3(0.5f, 0.36f, 0.22f), Material::Plain);
        c.mb.texture = -1;
        for (float dx : {0.05f, 3.5f})
            boxL(c, {x0 + dx, kFloor, z + 0.05f}, {x0 + dx + 0.06f, kFloor + 0.88f, z + 0.75f}, glm::vec3(0.2f), Material::Metal);
        boxL(c, {x0 + 0.1f, kFloor + 0.25f, z + 0.1f}, {x0 + 3.5f, kFloor + 0.28f, z + 0.7f}, glm::vec3(0.25f), Material::Metal);
        boxL(c, {x0, kFloor + 0.94f, z}, {x0 + 3.6f, kFloor + 2.1f, z + 0.04f}, glm::vec3(0.55f, 0.5f, 0.42f), Material::Plain); // pegboard
        for (int i = 0; i < 14; ++i) { // tools on it
            const float tx = x0 + 0.2f + float(i) * 0.24f, ty = kFloor + 1.2f + float((i * 7) % 5) * 0.14f;
            boxL(c, {tx, ty, z + 0.04f}, {tx + 0.04f, ty + 0.28f + float(i % 3) * 0.06f, z + 0.07f}, i % 4 == 0 ? glm::vec3(0.7f, 0.08f, 0.06f) : glm::vec3(0.45f),
                 Material::Metal);
        }
        boxL(c, {x0 + 0.3f, kFloor + 0.94f, z + 0.2f}, {x0 + 0.75f, kFloor + 1.2f, z + 0.55f}, glm::vec3(0.12f, 0.3f, 0.6f), Material::Plain); // a vice block
        // The tool chest: red, drawers, on castors.
        boxL(c, {x0 + 4.0f, kFloor + 0.1f, z}, {x0 + 5.0f, kFloor + 1.05f, z + 0.5f}, glm::vec3(0.62f, 0.05f, 0.04f), Material::Plain);
        for (float y = kFloor + 0.2f; y < kFloor + 1.0f; y += 0.12f)
            boxL(c, {x0 + 4.05f, y, z + 0.5f}, {x0 + 4.95f, y + 0.015f, z + 0.515f}, glm::vec3(0.75f), Material::Metal);
        // The tyre rack against the core's columns: two rows of truck tyres.
        for (int i = 0; i < 4; ++i)
            for (int r = 0; r < 2; ++r)
                c.mb.cylinder(c.P(o.x - 6.0f + float(i) * 1.05f, kFloor + 0.05f + float(r) * 1.12f, z + 0.5f), 0.5f, 0.3f, glm::vec3(0.035f), Material::Plain, 18);
        boxL(c, {o.x - 6.6f, kFloor, z + 0.1f}, {o.x - 2.0f, kFloor + 0.05f, z + 0.9f}, glm::vec3(0.3f), Material::Metal);
        // A compressor and oil drums.
        c.mb.cylinder(c.P(x0 + 5.6f, kFloor + 0.1f, z + 0.35f), 0.25f, 0.9f, glm::vec3(0.9f, 0.55f, 0.08f), Material::Plain, 16);
        for (int i = 0; i < 3; ++i)
            c.mb.cylinder(c.P(o.x - 8.6f + float(i) * 0.62f, kFloor, z + 0.4f), 0.29f, 0.88f, i == 1 ? glm::vec3(0.1f, 0.25f, 0.55f) : glm::vec3(0.18f, 0.18f, 0.2f),
                          Material::Plain, 16);
        draw::signAt(c, "WORKSHOP", {x0 + 1.8f, kFloor + 2.5f, z + 0.02f}, {0, 0, 1}, 0.35f);
        // Its lamp.
        boxL(c, {x0 + 0.5f, kFloor + 2.9f, z + 0.3f}, {x0 + 3.1f, kFloor + 2.95f, z + 0.42f}, kLed, Material::Emissive);
    }

    // The stairs up to the plaza (southwest corner): two flights round a landing, a glass-and-steel head-house.
    {
        const int steps = 18;
        const float rise = (0.0f - kFloor) / float(2 * steps), run = 0.28f;
        const float xMid = kStairX1 - float(steps) * run; // the flights' west ends
        const float zSplit0 = kStairZ0 + 2.6f, zSplit1 = zSplit0 + 0.4f;
        c.mb.texture = sf.concrete;
        // Flight up from the garage floor (south half), going west.
        for (int i = 0; i < steps; ++i) {
            const float xa = kStairX1 - float(i + 1) * run;
            boxL(c, {xa, kFloor, zSplit1}, {xa + run, kFloor + rise * float(i + 1), kSouth}, glm::vec3(0.7f), Material::Concrete);
        }
        // The landing, then the flight back east (north half) up to the plaza.
        boxL(c, {kStairX0, kFloor, kStairZ0}, {xMid, kFloor + rise * float(steps), kSouth}, glm::vec3(0.7f), Material::Concrete);
        for (int i = 0; i < steps; ++i) {
            const float xa = xMid + float(i) * run;
            boxL(c, {xa, kFloor, kStairZ0}, {xa + run, kFloor + rise * float(steps + i + 1), zSplit0}, glm::vec3(0.7f), Material::Concrete);
        }
        // The wall between the flights, and the well's north wall on the garage side.
        c.mb.texture = sf.concrete;
        boxL(c, {xMid, kFloor, zSplit0}, {kStairX1, 1.0f, zSplit1}, kWallCol, Material::Concrete);
        boxL(c, {kStairX0, kFloor, kStairZ0 - kWall}, {kStairX1, kCeiling, kStairZ0}, kWallCol, Material::Concrete);
        boxL(c, {kStairX1, kFloor + rise * float(2 * steps) - 0.9f, kStairZ0}, {kStairX1 + kWall, kCeiling, zSplit0}, kWallCol, Material::Concrete);
        c.mb.texture = -1;
        // A handrail up the outside of each flight.
        for (int i = 0; i < steps; ++i) {
            const float xa = kStairX1 - float(i + 1) * run;
            boxL(c, {xa, kFloor + rise * float(i + 1) + 0.9f, kSouth - 0.12f}, {xa + run, kFloor + rise * float(i + 1) + 0.95f, kSouth - 0.07f},
                 glm::vec3(0.75f), Material::Metal);
            const float xb = xMid + float(i) * run;
            boxL(c, {xb, kFloor + rise * float(steps + i + 1) + 0.9f, kStairZ0 + 0.07f},
                 {xb + run, kFloor + rise * float(steps + i + 1) + 0.95f, kStairZ0 + 0.12f}, glm::vec3(0.75f), Material::Metal);
        }
        // The head-house over the well: steel frame, glass panes (drawn as tinted panels), a flat roof, the door east.
        const float roof = 3.0f;
        const glm::vec3 steel(0.16f);
        for (float x : {kStairX0 - kWall, kStairX1})
            for (float z : {kStairZ0 - kWall, kSouth + kWall - 0.12f})
                boxL(c, {x, 0.0f, z}, {x + 0.12f, roof, z + 0.12f}, steel, Material::Metal);
        boxL(c, {kStairX0 - kWall, roof, kStairZ0 - kWall}, {kStairX1 + 0.12f, roof + 0.25f, kSouth + kWall}, glm::vec3(0.3f), Material::Concrete);
        c.mb.texture = sf.concrete;
        boxL(c, {kStairX0 - kWall, 0.0f, kStairZ0 - kWall}, {kStairX0, roof, kSouth + kWall}, kWallCol, Material::Concrete);
        boxL(c, {kStairX0, 0.0f, kStairZ0 - kWall}, {kStairX1, 1.0f, kStairZ0}, kWallCol, Material::Concrete);
        boxL(c, {kStairX0, 0.0f, kSouth}, {kStairX1, 1.0f, kSouth + kWall}, kWallCol, Material::Concrete);
        boxL(c, {kStairX1, 0.0f, zSplit1}, {kStairX1 + 0.12f, roof, kSouth + kWall}, kWallCol, Material::Concrete);
        c.mb.texture = -1;
        boxL(c, {kStairX1 - 0.02f, 2.3f, kStairZ0}, {kStairX1 + 0.14f, roof, zSplit0}, steel, Material::Metal); // over the door
        draw::signAt(c, "BIG VEHICLE GARAGE", {(kStairX0 + kStairX1) * 0.5f, roof - 0.45f, kStairZ0 - kWall - 0.02f}, {0, 0, -1}, 0.4f);
        draw::signAt(c, "STAIRS", {kStairX1 + 0.15f, 2.6f, kStairZ0 + 1.3f}, {1, 0, 0}, 0.3f);
        draw::signAt(c, "STAIRS", {kStairX1 - 1.0f, kCeiling - kBeam - 0.4f, kSouth - 0.4f}, {1, 0, 0}, 0.3f);
        boxL(c, {kStairX0 + 0.5f, roof - 0.06f, kStairZ0 + 0.5f}, {kStairX1 - 0.5f, roof - 0.02f, kStairZ0 + 0.7f}, kLed, Material::Emissive);
    }

    // The battens' fittings (their lights are TowerLayout lamps: addMarinaGarageLayout).
    for (const Batten& b : battens()) {
        // A 1.5 m LED batten: a grey steel body with sloped sides and end caps, an opal diffuser under it,
        // hung on two rods from a strut channel, its cable to a junction box on the slab.
        const float x0 = b.at.x - 0.75f, x1 = b.at.x + 0.75f, y = b.at.y, z = b.at.z;
        const glm::vec3 body(0.72f, 0.73f, 0.74f);
        boxL(c, {x0, y + 0.02f, z - 0.075f}, {x1, y + 0.09f, z + 0.075f}, body, Material::Metal);
        for (float sz : {-1.0f, 1.0f}) // the sloped sides down to the diffuser
            quadFacing(c.mb, c.P(x0, y + 0.02f, z + sz * 0.075f), c.P(x1, y + 0.02f, z + sz * 0.075f), c.P(x1, y - 0.015f, z + sz * 0.05f),
                       c.P(x0, y - 0.015f, z + sz * 0.05f), {0, -0.6f, sz}, body, Material::Metal);
        for (float x : {x0, x1})
            boxL(c, {x - 0.012f, y - 0.018f, z - 0.078f}, {x + 0.012f, y + 0.092f, z + 0.078f}, glm::vec3(0.35f), Material::Metal);
        boxL(c, {x0 + 0.012f, y - 0.02f, z - 0.05f}, {x1 - 0.012f, y - 0.012f, z + 0.05f}, kLed, Material::Emissive);
        for (float x : {x0 + 0.25f, x1 - 0.25f})
            boxL(c, {x - 0.006f, y + 0.09f, z - 0.006f}, {x + 0.006f, kCeiling - kBeam + 0.05f, z + 0.006f}, glm::vec3(0.45f), Material::Metal);
        boxL(c, {x0 - 0.1f, kCeiling - kBeam + 0.05f, z - 0.021f}, {x1 + 0.1f, kCeiling - kBeam + 0.092f, z + 0.021f}, glm::vec3(0.5f), Material::Metal);
        for (float x = x0 - 0.1f; x < x1 + 0.1f; x += 0.38f) // the strut's own hangers up to the slab
            boxL(c, {x - 0.006f, kCeiling - kBeam + 0.09f, z - 0.006f}, {x + 0.006f, kCeiling, z + 0.006f}, glm::vec3(0.45f), Material::Metal);
        boxL(c, {x1 + 0.14f, kCeiling - 0.1f, z - 0.06f}, {x1 + 0.26f, kCeiling, z + 0.06f}, glm::vec3(0.62f), Material::Metal);
    }
    // Exit signs, lit green, and the level's name on the walls.
    draw::signAt(c, "EXIT", {kRampFoot + 2.0f, kCeiling - kBeam - 0.35f, kRampSouth + kWall + 0.02f}, {0, 0, 1}, 0.3f);
    for (float x : {-40.0f, 0.0f, 40.0f})
        draw::signAt(c, "BIG VEHICLE GARAGE", {x, kFloor + 2.6f, kSouth - 0.02f}, {0, 0, -1}, 0.5f);
    for (float z : {-6.0f, 8.0f}) {
        draw::signAt(c, "BUSES TRUCKS RVS", {-kHalfX + 0.02f, kFloor + 2.6f, z}, {1, 0, 0}, 0.45f);
        draw::signAt(c, "BUSES TRUCKS RVS", {kHalfX - 0.02f, kFloor + 2.6f, z}, {-1, 0, 0}, 0.45f);
    }
}

// ---- Keeping what's left in the bays -------------------------------------------------------

namespace {
Car* carById(Simulation& sim, uint32_t id)
{
    if (!id)
        return nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}
float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
// A kept vehicle back where it was left (a semi with its trailer coupled behind it), straight onto the floor.
Car* spawnKept(Simulation& sim, const MarinaGarageKeeper::Kept& k)
{
    const glm::vec3 at = k.position + glm::vec3(0.0f, 0.15f, 0.0f);
    if (k.trailer >= 0 && k.trailer < int(carCatalogue().size()))
        return sim.cars().spawnRig(k.model, k.trailer, k.paint, at, k.yaw);
    return sim.cars().spawn(k.model, k.paint, at, k.yaw);
}
} // namespace

void MarinaGarageKeeper::reset()
{
    for (Kept& k : m_kept)
        k.carId = 0;
}

void MarinaGarageKeeper::clear() { m_kept.clear(); }

uint32_t MarinaGarageKeeper::park(Simulation& sim, int bay, int model, uint32_t paint, float along, int trailer)
{
    const auto& bays = marinaGarageBays(m_world);
    if (bay < 0 || bay >= int(bays.size()) || model < 0 || model >= int(carCatalogue().size()))
        return 0;
    const GarageBay& b = bays[size_t(bay)];
    Kept k;
    k.bay = bay;
    k.model = model;
    k.paint = paint;
    k.position = b.at + glm::vec3(std::sin(b.yaw), 0.0f, std::cos(b.yaw)) * along;
    k.yaw = b.yaw;
    k.trailer = trailer;
    if (Car* car = spawnKept(sim, k)) {
        k.carId = car->id;
        k.paint = car->paintPick;
    }
    m_kept.push_back(k);
    return k.carId;
}

bool MarinaGarageKeeper::update(Simulation& sim, std::vector<std::string>& messages)
{
    if (!marinaPlacement(m_world))
        return false;
    const auto& bays = marinaGarageBays(m_world);
    const TowerFrame F = marinaLayout(m_world).frame;
    const Car* driving = sim.playerCar();
    const glm::vec3 me = driving ? driving->current.position : sim.player().feet();
    const glm::vec3 centre(F.centre.x, F.base, F.centre.y);
    bool changed = false;

    // Too big for the spirals: the towers' drive-in sends you down to the garage.
    if (driving) {
        const CarDesign& d = carCatalogue()[size_t(driving->model)];
        const glm::vec3 p = driving->current.position - centre;
        const bool atEntry = std::abs(p.x) < 26.0f && p.z > -4.0f && p.z < 8.0f && p.y > -1.0f && p.y < 3.0f;
        if (atEntry && !m_toldTooBig && (tooBigForTheCobs(d.length, d.width) || driving->hitch)) {
            messages.push_back("Too big for the towers' spirals: the big-vehicle garage is down the ramp off the east street.");
            m_toldTooBig = true;
        } else if (!atEntry && (std::abs(p.x) > 80.0f || std::abs(p.z) > 50.0f)) {
            m_toldTooBig = false;
        }
    }

    // Kept vehicles still in their bays? Driven out (or towed away): no longer kept.
    for (size_t i = 0; i < m_kept.size();) {
        Kept& k = m_kept[i];
        if (k.carId) {
            const Car* car = carById(sim, k.carId);
            if (!car) {
                k.carId = 0; // tidied away with the player far off: back when they come near
            } else if (flat(car->current.position, k.position) > 4.0f && marinaGarageBayAt(m_world, car->current.position, 0.5f) != k.bay) {
                m_kept.erase(m_kept.begin() + std::ptrdiff_t(i));
                changed = true;
                continue;
            } else {
                k.damage = car->damage;
                k.miles = car->miles;
            }
        }
        ++i;
    }
    const float near = flat(me, centre);
    if (near < kRange)
        for (Kept& k : m_kept)
            if (!k.carId)
                if (Car* car = spawnKept(sim, k)) {
                    k.carId = car->id;
                    car->damage = k.damage;
                    if (k.miles >= 0.0)
                        car->miles = k.miles;
                }
    // A vehicle left standing in a bay (not the Collection's or the school bus's own) is now kept.
    if (near < kRange && inMarinaGarage(m_world, me + glm::vec3(0.0f, 0.5f, 0.0f)))
        for (const auto& c : sim.cars().cars()) {
            if (c.get() == driving || c->traffic || c->driven || c->keep)
                continue;
            if (c->hitch && c->hitch->coupled() && c->hitch->trailer == c->id)
                continue; // a coupled trailer is kept with its tractor
            const glm::vec3 at = c->current.position;
            const int bay = marinaGarageBayAt(m_world, at, 0.3f);
            if (bay < 0 || !bays[size_t(bay)].reserved.empty() || bays[size_t(bay)].kind == GarageBay::Kind::Wash)
                continue;
            if (glm::length(c->current.position - c->previous.position) > 0.01f)
                continue; // still rolling
            if (std::any_of(m_kept.begin(), m_kept.end(), [&](const Kept& k) { return k.carId == c->id; }))
                continue;
            const glm::vec3 fwd = c->current.rotation * glm::vec3(0, 0, 1);
            Kept k;
            k.bay = bay;
            k.model = c->model;
            k.paint = c->paintPick;
            k.position = at;
            k.yaw = std::atan2(fwd.x, fwd.z);
            k.damage = c->damage;
            k.miles = c->miles;
            k.carId = c->id;
            if (c->hitch && c->hitch->coupled() && c->hitch->tractor == c->id)
                if (const Car* t = sim.cars().coupledTo(*c))
                    k.trailer = t->model;
            m_kept.push_back(k);
            changed = true;
            const CarDesign& d = carCatalogue()[size_t(c->model)];
            messages.push_back(carTitle(d) + " kept in the big-vehicle garage, bay " + std::to_string(bays[size_t(bay)].number) + ".");
        }
    return changed;
}

void MarinaGarageKeeper::save(std::ostream& out) const
{
    for (const Kept& k : m_kept) {
        char line[256];
        const std::string trailer = k.trailer >= 0 ? carCatalogue()[size_t(k.trailer)].slug : std::string("-");
        std::snprintf(line, sizeof line, "biggarage %d %s %u %.3f %.3f %.3f %.4f %.3f %s %.1f\n", k.bay, carCatalogue()[size_t(k.model)].slug.c_str(),
                      k.paint, k.position.x, k.position.y, k.position.z, k.yaw, k.damage, trailer.c_str(), k.miles);
        out << line;
    }
}

bool MarinaGarageKeeper::loadLine(const std::string& line)
{
    if (line.rfind("biggarage ", 0) != 0)
        return false;
    std::istringstream in(line.substr(10));
    Kept k;
    std::string slug, trailer;
    if (in >> k.bay >> slug >> k.paint >> k.position.x >> k.position.y >> k.position.z >> k.yaw >> k.damage) {
        if (!(in >> trailer))
            trailer = "-";
        else if (!(in >> k.miles)) // (saves before the odometer)
            k.miles = -1.0;
        const auto& cat = carCatalogue();
        k.model = -1;
        for (size_t i = 0; i < cat.size(); ++i) {
            if (cat[i].slug == slug)
                k.model = int(i);
            if (cat[i].slug == trailer)
                k.trailer = int(i);
        }
        if (k.model >= 0) // (a vehicle since taken out of the game is dropped)
            m_kept.push_back(k);
    }
    return true;
}

} // namespace sandbox::buildings
