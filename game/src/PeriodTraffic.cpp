#include "PeriodTraffic.h"

#include "Cars.h"
#include "PeriodStreets.h"
#include "Random.h"

#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = glm::pi<float>();

// The crossing's cycle (s): the streets along X go in the first half, along Z in the second.
// (1926: 48 s. Downtown's traffic officers held each street about 20 s, and a jammed platoon crawls through at
// 15-20 km/h: a block takes it the whole of its half.)
float cycleSeconds(int year) { return year < 1900 ? 52.0f : 48.0f; }

bool horseDrawn(PeriodKind k) { return k == PeriodKind::HorseCar || k == PeriodKind::Wagon || k == PeriodKind::Carriage; }

// What a street's slot carries, if anything.
bool pickKind(const World& w, bool railLine, uint64_t h, PeriodKind& kind, uint32_t& paint, bool busy = false)
{
    Random r(h);
    const int year = w.settings().year;
    paint = uint32_t(r.next());
    if (railLine) {
        if (!r.chance(busy ? 0.7f : year < 1890 ? 0.26f : 0.4f))
            return false;
        kind = trolleyWireIn(year) ? PeriodKind::Streetcar : PeriodKind::HorseCar;
        return true;
    }
    if (!r.chance(busy ? (year < 1900 ? 0.6f : 0.78f) : year < 1900 ? 0.34f : 0.46f))
        return false;
    const float u = r.unit();
    if (year < 1900)
        kind = u < 0.62f ? PeriodKind::Wagon : PeriodKind::Carriage;
    else // Chicago in the mid 1920s: motor traffic, a good share of it trucks, the last of the horse wagons
        kind = u < 0.42f ? PeriodKind::Tourer : u < 0.7f ? PeriodKind::Sedan : u < 0.88f ? PeriodKind::Truck : PeriodKind::Wagon;
    // Now and then a mounted officer among them: the squad rode downtown's streets from 1906 on.
    if (year >= 1906 && r.chance(0.035f))
        kind = PeriodKind::Mounted;
    return true;
}

// A road strip runs on grid line `line` past block `b` (along X: block column b of row `line`).
bool roadAt(const World& w, bool alongX, int b, int line)
{
    const RoadKind k = alongX ? w.roadX(b, line) : w.roadZ(line, b);
    return k == RoadKind::Street || k == RoadKind::Bridge;
}

} // namespace

bool periodStreetLife(const World& world)
{
    const WorldSettings& s = world.settings();
    return s.town == Town::ShyTown && s.year > 0 && s.year < 1950 && !world.springfield();
}

glm::vec3 periodHalfExtents(PeriodKind kind, float* forwardOffset)
{
    float off = 0.0f;
    glm::vec3 h{0.9f, 0.9f, 2.0f};
    switch (kind) {
    case PeriodKind::Streetcar: h = {1.32f, 1.75f, 7.1f}; break;
    case PeriodKind::HorseCar: h = {1.05f, 1.45f, 4.6f}, off = 1.4f; break;
    case PeriodKind::Tourer: h = {0.86f, 0.95f, 1.98f}; break;
    case PeriodKind::Sedan: h = {0.86f, 1.0f, 2.0f}; break;
    case PeriodKind::Truck: h = {0.98f, 1.2f, 2.9f}; break;
    case PeriodKind::Wagon: h = {0.9f, 1.15f, 3.6f}, off = 1.6f; break;
    case PeriodKind::Carriage: h = {0.85f, 1.1f, 3.1f}, off = 1.5f; break;
    case PeriodKind::Mounted: h = {0.42f, 1.25f, 1.3f}; break;
    default: break;
    }
    if (forwardOffset)
        *forwardOffset = off;
    return h;
}

void periodMovers(const World& w, glm::vec2 centre, float radius, double seconds, std::vector<PeriodMover>& out)
{
    out.clear();
    if (!periodStreetLife(w))
        return;
    const WorldSettings& s = w.settings();
    const float pitch = w.pitch(), rw = w.roadWidth(), size = s.blockSize, lane = s.laneWidth * 0.5f;
    const float T = cycleSeconds(s.year), move = T * 0.5f - 2.6f;
    const glm::vec2 o = w.origin();
    const int n = w.blocksPerSide();
    for (int axis = 0; axis < 2; ++axis) {
        const bool alongX = axis == 0;
        const float oc = alongX ? o.y : o.x, oa = alongX ? o.x : o.y; // across and along origins
        const float cc = alongX ? centre.y : centre.x, ca = alongX ? centre.x : centre.y;
        const int l0 = std::max(0, int(std::floor((cc - radius - oc) / pitch))), l1 = std::min(n, int(std::ceil((cc + radius - oc) / pitch)));
        const int b0 = std::max(0, int(std::floor((ca - radius - oa) / pitch)) - 1), b1 = std::min(n - 1, int(std::ceil((ca + radius - oa) / pitch)) + 1);
        // Where in the cycle this axis is: 0 waiting .. 1 a block on.
        const double t = seconds + (alongX ? 0.0 : -0.5 * double(T));
        const double cycles = std::floor(t / double(T));
        const float u = float(t - cycles * double(T));
        const int64_t turn = int64_t(cycles);
        for (int line = l0; line <= l1; ++line) {
            const bool rail = streetcarLine(w, alongX, line);
            const float mid = oc + float(line) * pitch + rw * 0.5f; // the road's middle across
            if (std::abs(mid - cc) > radius)
                continue;
            for (int dir = -1; dir <= 1; dir += 2) {
                // Right-hand traffic: along X the +across side heads +X; along Z the -across side heads +Z.
                const float across = mid + (alongX ? 1.0f : -1.0f) * float(dir) * (rail ? 1.8f : lane); // (on the tracks: PeriodStreets.cpp)
                const float yaw = alongX ? (dir > 0 ? kPi * 0.5f : -kPi * 0.5f) : (dir > 0 ? 0.0f : kPi);
                for (int b = b0; b <= b1; ++b) {
                    // A block can hold a queue: up to three motor cars nose to tail, two horse teams, one streetcar.
                    // Downtown (the busiest blocks) it's jammed: six cars, four teams, streetcars in pairs.
                    const glm::vec2 here = alongX ? glm::vec2(oa + (float(b) + 0.5f) * pitch, mid) : glm::vec2(mid, oa + (float(b) + 0.5f) * pitch);
                    const bool busy = w.density(here) >= 0.7f;
                    const int queue = rail ? (busy ? 2 : 1) : s.year < 1900 ? (busy ? 4 : 2) : (busy ? 6 : 3);
                    const float spacing = rail ? 16.0f : s.year < 1900 ? (busy ? 10.5f : 12.5f) : (busy ? 8.2f : 10.0f);
                    for (int q = 0; q < queue; ++q) {
                    // The slot standing at block b this turn: its own number stays with it as it goes.
                    const int64_t slot = int64_t(b) - int64_t(dir) * turn;
                    const uint64_t lead = hashOf(s.seed, 0x7e41, uint64_t(axis), legacyBlock(line), uint64_t(dir + 1), uint64_t(slot));
                    const uint64_t h = q == 0 ? lead : hashOf(s.seed, 0x7e42, uint64_t(axis), legacyBlock(line), uint64_t(dir + 1), uint64_t(slot), uint64_t(q));
                    PeriodMover m;
                    if (!pickKind(w, rail, h, m.kind, m.paint, busy))
                        continue;
                    const int next = b + dir;
                    if (!roadAt(w, alongX, b, line) || !roadAt(w, alongX, next, line))
                        continue;
                    // Off the line a little each: not all at once.
                    // (a queue moves off front first, each a beat after the one ahead)
                    // (all within the 2.6 s the cycle leaves spare, so the last of a long queue is through before the
                    // other street goes)
                    const float wait = busy ? float(lead >> 40 & 0xFF) / 255.0f * 0.5f + float(q) * 0.38f
                                            : float(lead >> 40 & 0xFF) / 255.0f * 1.2f + float(q) * 0.7f;
                    const float f = std::clamp((u - wait) / move, 0.0f, 1.0f);
                    const float e = f * f * (3.0f - 2.0f * f);
                    // Where it stands while the other street goes: mid-block, or downtown pulled up to the stop line
                    // with the queue behind it (which fills the block from there).
                    float forward = 0.0f;
                    const float halfLong = periodHalfExtents(m.kind, &forward).z + std::abs(forward);
                    // Its nose a step short of the crosswalk (the sidewalk's width out from the crossing), so the walkers
                    // crossing in front of it have the way clear.
                    const float stop = s.sidewalkWidth + 0.6f + halfLong;
                    const float head = busy ? (dir > 0 ? size - stop : stop) : size * 0.5f;
                    const float rest = oa + float(b) * pitch + rw + head - float(dir) * float(q) * spacing;
                    const float a = rest + float(dir) * e * pitch;
                    m.position = alongX ? glm::vec3(a, 0.0f, across) : glm::vec3(across, 0.0f, a);
                    const glm::vec2 p(m.position.x, m.position.z);
                    if (glm::dot(p - centre, p - centre) > radius * radius)
                        continue;
                    m.position.y = w.groundHeight(p);
                    m.yaw = yaw;
                    m.speed = f > 0.0f && f < 1.0f ? 6.0f * f * (1.0f - f) * pitch / move : 0.0f;
                    m.travelled = float(dir) * a;
                    m.id = h | 1u;
                    out.push_back(m);
                    }
                }
            }
        }
    }
    // 1926's parked cars, at the kerbs today's stand at.
    if (s.year < 1900)
        return;
    const float parkReach = std::min(radius, 220.0f);
    std::vector<ParkedSlot> slots;
    const int bx0 = w.blockX(centre.x - parkReach), bx1 = w.blockX(centre.x + parkReach);
    const int bz0 = w.blockZ(centre.y - parkReach), bz1 = w.blockZ(centre.y + parkReach);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            slots.clear();
            kerbSlotsForBlock(w, bx, bz, slots);
            for (const ParkedSlot& slot : slots) {
                Random r(slot.id);
                if (!r.chance(0.86f)) // downtown kerbs of the 1920s: parked nose to tail
                    continue;
                const glm::vec2 p(slot.position.x, slot.position.z);
                if (glm::dot(p - centre, p - centre) > parkReach * parkReach)
                    continue;
                PeriodMover m;
                const float k = r.unit();
                m.kind = k < 0.48f ? PeriodKind::Tourer : k < 0.9f ? PeriodKind::Sedan : PeriodKind::Truck;
                m.position = {p.x, w.groundHeight(p), p.y};
                m.yaw = slot.yaw;
                m.paint = slot.paint;
                m.id = slot.id ^ 0x5eed;
                m.parked = true;
                out.push_back(m);
            }
        }
}

std::vector<glm::vec2> trafficPosts(const World& world, glm::vec2 centre, float radius)
{
    std::vector<glm::vec2> out;
    const WorldSettings& s = world.settings();
    if (!periodStreetLife(world) || s.year < 1915)
        return out;
    const float pitch = world.pitch(), rw = world.roadWidth();
    const glm::vec2 o = world.origin();
    const int x0 = world.blockX(centre.x - radius), x1 = world.blockX(centre.x + radius) + 1;
    const int z0 = world.blockZ(centre.y - radius), z1 = world.blockZ(centre.y + radius) + 1;
    for (int lz = z0; lz <= z1; ++lz)
        for (int lx = x0; lx <= x1; ++lx) {
            if (!streetcarLine(world, true, lz) && !streetcarLine(world, false, lx))
                continue;
            const glm::vec2 c(o.x + float(lx) * pitch + rw * 0.5f, o.y + float(lz) * pitch + rw * 0.5f);
            if (glm::length(c - centre) > radius || world.density(c) < 0.55f)
                continue;
            if (roadAt(world, true, lx, lz) && roadAt(world, true, lx - 1, lz) && roadAt(world, false, lz, lx) && roadAt(world, false, lz - 1, lx))
                out.push_back(c);
        }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// The models. Each faces +Z with its wheels (or hooves) on y = 0; wheels and legs are their own meshes so they turn.

namespace {

const glm::vec3 kIron{0.06f, 0.06f, 0.06f}, kLeather{0.07f, 0.05f, 0.035f}, kBlack{0.03f, 0.03f, 0.032f};

// A lamp's lens: Material::Lamp reads its kind from uv.x (0 head, 1 tail).
void lamp(MeshBuilder& mb, const glm::vec3& lo, const glm::vec3& hi, int kind)
{
    const size_t first = mb.vertexCount();
    mb.box(lo, hi, kind == 0 ? glm::vec3(1.0f, 0.9f, 0.72f) : glm::vec3(0.9f, 0.1f, 0.06f), Material::Lamp, false);
    for (size_t i = first; i < mb.vertexCount(); ++i)
        mb.data().vertices[i].uv.x = float(kind);
}

void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& c, Material m = Material::Plain, int seg = 6)
{
    const glm::vec3 d = glm::normalize(b - a);
    const glm::vec3 side = glm::normalize(glm::abs(d.y) < 0.9f ? glm::cross(d, glm::vec3(0, 1, 0)) : glm::cross(d, glm::vec3(1, 0, 0)));
    const glm::vec3 up = glm::cross(side, d);
    mb.loft({{a, r, r, c}, {b, r, r, c}}, side, up, seg, m, true, true);
}

// A wheel of radius 1 and 0.1 wide, on the X axis: a tyre, a felloe, twelve spokes and a hub (scaled when drawn).
redline::MeshData spokedWheel(const glm::vec3& tyre, const glm::vec3& wood, int spokes)
{
    MeshBuilder mb;
    const glm::vec3 c{0.0f};
    mb.loft({{c - glm::vec3(0.05f, 0, 0), 1.0f, 1.0f, tyre}, {c + glm::vec3(0.05f, 0, 0), 1.0f, 1.0f, tyre}}, {0, 1, 0}, {0, 0, 1}, 22, Material::Plain,
            false, false);
    mb.loft({{c + glm::vec3(0.05f, 0, 0), 1.0f, 1.0f, tyre},
             {c + glm::vec3(0.05f, 0, 0), 0.82f, 0.82f, wood},
             {c - glm::vec3(0.05f, 0, 0), 0.82f, 0.82f, wood},
             {c - glm::vec3(0.05f, 0, 0), 1.0f, 1.0f, tyre}},
            {0, 1, 0}, {0, 0, 1}, 22, Material::Plain, false, false);
    for (int i = 0; i < spokes; ++i) {
        const float a = float(i) / float(spokes) * 2.0f * kPi;
        const glm::vec3 d{0.0f, std::cos(a), std::sin(a)};
        tube(mb, c + d * 0.16f, c + d * 0.84f, 0.04f, wood, Material::Plain, 5);
    }
    mb.loft({{c - glm::vec3(0.12f, 0, 0), 0.12f, 0.12f, wood}, {c + glm::vec3(0.12f, 0, 0), 0.2f, 0.2f, wood}, {c + glm::vec3(0.18f, 0, 0), 0.1f, 0.1f, kIron}},
            {0, 1, 0}, {0, 0, 1}, 10, Material::Metal, true, true);
    return std::move(mb.data());
}

// A seated figure in a coat and hat, facing +Z, the seat at `seat`. (Never seen up close: it is a driver.)
void driver(MeshBuilder& mb, const glm::vec3& seat, const glm::vec3& coat, bool cap)
{
    const glm::vec3 skin{0.55f, 0.4f, 0.32f};
    mb.loft({{seat + glm::vec3(0, 0.02f, -0.05f), 0.2f, 0.14f, coat}, {seat + glm::vec3(0, 0.35f, 0.0f), 0.2f, 0.13f, coat},
             {seat + glm::vec3(0, 0.6f, 0.02f), 0.21f, 0.12f, coat}, {seat + glm::vec3(0, 0.68f, 0.02f), 0.08f, 0.07f, coat}},
            {1, 0, 0}, {0, 0, 1}, 10, Material::Plain);
    mb.ellipsoid(seat + glm::vec3(0, 0.8f, 0.03f), {0.085f, 0.11f, 0.1f}, skin, Material::Skin, 10, 8);
    if (cap) // a flat cap
        mb.ellipsoid(seat + glm::vec3(0, 0.89f, 0.05f), {0.1f, 0.04f, 0.12f}, coat * 0.6f, Material::Plain, 10, 6);
    else { // a bowler
        mb.cylinder(seat + glm::vec3(0, 0.86f, 0.03f), 0.14f, 0.012f, kBlack, Material::Plain, 12);
        mb.ellipsoid(seat + glm::vec3(0, 0.9f, 0.03f), {0.095f, 0.075f, 0.1f}, kBlack, Material::Plain, 10, 6);
    }
    for (const float x : {-0.13f, 0.13f}) { // arms forward to the reins or the wheel
        tube(mb, seat + glm::vec3(x * 1.3f, 0.58f, 0.02f), seat + glm::vec3(x, 0.38f, 0.32f), 0.05f, coat);
        tube(mb, seat + glm::vec3(x * 0.6f, 0.05f, 0.05f), seat + glm::vec3(x * 0.6f, 0.08f, 0.45f), 0.07f, coat * 0.8f); // thigh
        tube(mb, seat + glm::vec3(x * 0.6f, 0.08f, 0.45f), seat + glm::vec3(x * 0.6f, -0.38f, 0.5f), 0.055f, coat * 0.8f);
    }
}

// The horse: barrel, neck, head and tail, a collar and saddle pad of harness. Legs are separate (pivots: horseHips).
redline::MeshData horseBody(const glm::vec3& coat, const glm::vec3& mane, bool saddled = false)
{
    MeshBuilder mb;
    mb.loft({{{0, 1.2f, -0.86f}, 0.18f, 0.2f, coat},
             {{0, 1.26f, -0.7f}, 0.27f, 0.31f, coat},
             {{0, 1.24f, -0.3f}, 0.3f, 0.36f, coat},
             {{0, 1.23f, 0.25f}, 0.3f, 0.37f, coat},
             {{0, 1.3f, 0.62f}, 0.25f, 0.33f, coat},
             {{0, 1.38f, 0.78f}, 0.17f, 0.24f, coat}},
            {1, 0, 0}, {0, 1, 0}, 14, Material::Plain);
    // The neck rises forward to the poll; the head hangs down from it.
    mb.loft({{{0, 1.42f, 0.66f}, 0.15f, 0.25f, coat}, {{0, 1.7f, 0.92f}, 0.11f, 0.17f, coat}, {{0, 1.92f, 1.08f}, 0.085f, 0.11f, coat}},
            {1, 0, 0}, glm::normalize(glm::vec3(0, 0.6f, -0.8f)), 12, Material::Plain);
    mb.loft({{{0, 1.98f, 1.06f}, 0.08f, 0.09f, coat}, {{0, 1.86f, 1.26f}, 0.07f, 0.08f, coat}, {{0, 1.66f, 1.44f}, 0.055f, 0.06f, coat},
             {{0, 1.6f, 1.48f}, 0.045f, 0.04f, coat * 0.6f}},
            {1, 0, 0}, glm::normalize(glm::vec3(0, 0.7f, 0.7f)), 12, Material::Plain);
    for (const float x : {-0.05f, 0.05f}) // ears
        mb.loft({{{x, 1.98f, 1.06f}, 0.025f, 0.02f, coat}, {{x * 1.2f, 2.1f, 1.04f}, 0.004f, 0.004f, coat}}, {1, 0, 0}, {0, 0, 1}, 5,
                Material::Plain);
    mb.box({-0.025f, 1.5f, 0.66f}, {0.025f, 2.0f, 1.05f}, mane, Material::Plain); // mane, a little crude
    mb.loft({{{0, 1.32f, -0.86f}, 0.06f, 0.06f, mane}, {{0, 1.05f, -1.0f}, 0.08f, 0.07f, mane}, {{0, 0.7f, -1.02f}, 0.05f, 0.04f, mane}},
            {1, 0, 0}, {0, 0, 1}, 8, Material::Plain);
    if (saddled) {
        // A riding horse's tack instead: the saddle on its blanket, the girth, a bridle and the reins back to the rider.
        mb.box({-0.3f, 1.5f, -0.35f}, {0.3f, 1.53f, 0.3f}, glm::vec3(0.1f, 0.11f, 0.18f), Material::Plain); // the blanket
        mb.loft({{{0, 1.55f, -0.3f}, 0.24f, 0.1f, kLeather}, {{0, 1.58f, 0.0f}, 0.23f, 0.08f, kLeather}, {{0, 1.62f, 0.22f}, 0.2f, 0.1f, kLeather}},
                {1, 0, 0}, {0, 1, 0}, 10, Material::Plain);
        mb.box({-0.31f, 1.0f, 0.05f}, {0.31f, 1.04f, 0.13f}, kLeather, Material::Plain);
        mb.loft({{{0, 1.86f, 1.22f}, 0.085f, 0.07f, kLeather}, {{0, 1.88f, 1.24f}, 0.085f, 0.07f, kLeather}}, {1, 0, 0},
                glm::normalize(glm::vec3(0, 0.7f, 0.7f)), 10, Material::Plain, false, false); // the noseband
        for (const float x : {-0.09f, 0.09f})
            tube(mb, {x, 1.72f, 1.42f}, {x * 1.5f, 1.68f, 0.35f}, 0.01f, kLeather, Material::Plain, 4);
        return std::move(mb.data());
    }
    // Harness: the collar round the neck's foot, a back pad and girth, traces running back.
    mb.loft({{{0, 1.5f, 0.74f}, 0.2f, 0.29f, kLeather}, {{0, 1.52f, 0.82f}, 0.18f, 0.27f, kLeather}}, {1, 0, 0},
            glm::normalize(glm::vec3(0, 0.6f, -0.8f)), 12, Material::Plain, false, false);
    mb.box({-0.2f, 1.56f, -0.05f}, {0.2f, 1.62f, 0.25f}, kLeather, Material::Plain);
    mb.box({-0.31f, 1.0f, 0.05f}, {0.31f, 1.06f, 0.15f}, kLeather, Material::Plain);
    for (const float x : {-0.3f, 0.3f})
        tube(mb, {x, 1.3f, 0.72f}, {x * 1.25f, 1.05f, -1.0f}, 0.018f, kLeather, Material::Plain, 4);
    return std::move(mb.data());
}

// A leg in two jointed pieces, so it bends as a horse's does. The upper piece runs from the top (the origin) to the
// knee in front or the hock behind, at y = -kUpperLeg: the forearm, or behind the gaskin with the point of the
// hock standing out at the back. The lower piece hangs from that joint: the cannon, the fetlock, the pastern and
// the hoof, whose sole is at y = -(1.12 - kUpperLeg).
constexpr float kUpperLeg = 0.5f;
redline::MeshData horseUpperLeg(const glm::vec3& coat, bool hind)
{
    MeshBuilder mb;
    if (hind) // the gaskin, muscled high and narrowing to the hock
        mb.loft({{{0, 0.0f, 0.0f}, 0.12f, 0.17f, coat},
                 {{0, -0.18f, -0.03f}, 0.085f, 0.12f, coat},
                 {{0, -0.36f, -0.03f}, 0.06f, 0.08f, coat},
                 {{0, -0.46f, -0.04f}, 0.055f, 0.085f, coat},
                 {{0, -kUpperLeg - 0.02f, -0.03f}, 0.05f, 0.06f, coat}},
                {1, 0, 0}, {0, 0, 1}, 8, Material::Plain);
    else // the forearm, thick under the chest, to a flat knee
        mb.loft({{{0, 0.0f, 0.0f}, 0.1f, 0.13f, coat},
                 {{0, -0.2f, 0.01f}, 0.075f, 0.09f, coat},
                 {{0, -0.4f, 0.0f}, 0.055f, 0.06f, coat},
                 {{0, -0.47f, 0.005f}, 0.06f, 0.065f, coat},
                 {{0, -kUpperLeg - 0.02f, 0.0f}, 0.055f, 0.06f, coat}},
                {1, 0, 0}, {0, 0, 1}, 8, Material::Plain);
    return std::move(mb.data());
}
redline::MeshData horseLowerLeg(const glm::vec3& coat)
{
    const float L = 1.12f - kUpperLeg;
    MeshBuilder mb;
    mb.loft({{{0, 0.02f, 0}, 0.05f, 0.058f, coat},
             {{0, -0.1f, 0.0f}, 0.04f, 0.048f, coat},
             {{0, -L + 0.24f, 0.0f}, 0.038f, 0.045f, coat},
             {{0, -L + 0.17f, 0.012f}, 0.05f, 0.055f, coat}, // the fetlock
             {{0, -L + 0.1f, 0.03f}, 0.042f, 0.045f, coat},  // the pastern slopes forward
             {{0, -L + 0.07f, 0.04f}, 0.06f, 0.065f, kBlack},
             {{0, -L, 0.05f}, 0.065f, 0.07f, kBlack}},
            {1, 0, 0}, {0, 0, 1}, 8, Material::Plain);
    return std::move(mb.data());
}

const std::array<glm::vec3, 4> kHips = {glm::vec3{-0.17f, 1.12f, 0.55f}, glm::vec3{0.17f, 1.12f, 0.55f}, glm::vec3{-0.17f, 1.14f, -0.62f},
                                        glm::vec3{0.17f, 1.14f, -0.62f}};

// The red car of the 1920s: a steel double-ended car, red below and cream round the windows, an arched roof,
// a trolley pole trailing up to the wire. 14.2 m.
redline::MeshData streetcar()
{
    MeshBuilder mb;
    const glm::vec3 red{0.46f, 0.07f, 0.05f}, cream{0.78f, 0.71f, 0.52f}, roof{0.16f, 0.16f, 0.15f}, glass{0.06f, 0.07f, 0.08f};
    const float L = 7.1f, W = 1.3f, floorY = 0.92f, belt = 1.9f, top = 3.05f;
    mb.box({-W, 0.55f, -L + 0.4f}, {W, belt, L - 0.4f}, red, Material::Paint);
    mb.box({-W + 0.02f, belt, -L + 0.5f}, {W - 0.02f, top, L - 0.5f}, cream, Material::Plain);
    // Rounded ends.
    for (const float s : {-1.0f, 1.0f}) {
        // Rounded in plan, straight up and down: the dash below the belt, the vestibule's windows above it.
        mb.loft({{{0, 0.55f, s * (L - 0.4f)}, W, 0.4f, red}, {{0, belt, s * (L - 0.4f)}, W, 0.4f, red}}, {1, 0, 0}, {0, 0, 1}, 20, Material::Paint,
                true, true);
        mb.loft({{{0, belt, s * (L - 0.5f)}, W - 0.02f, 0.44f, cream}, {{0, top, s * (L - 0.5f)}, W - 0.02f, 0.44f, cream}}, {1, 0, 0}, {0, 0, 1}, 20,
                Material::Plain, true, true);
        // The end windows and the headlamp under them, the fender (the "cowcatcher") low down.
        mb.box({-0.9f, belt + 0.12f, s * (L - 0.06f) - 0.03f}, {0.9f, top - 0.2f, s * (L - 0.06f) + 0.03f}, glass, Material::CarGlass);
        lamp(mb, {-0.13f, 1.5f, s * L - 0.05f}, {0.13f, 1.76f, s * L + 0.09f}, 0);
        mb.box({-1.0f, 0.18f, s * (L + 0.05f) - 0.15f}, {1.0f, 0.4f, s * (L + 0.05f) + 0.15f}, kIron, Material::Metal);
        mb.box({-0.7f, top - 0.18f, s * (L - 0.12f) - 0.04f}, {0.7f, top + 0.02f, s * (L - 0.12f) + 0.04f}, glm::vec3(0.85f, 0.82f, 0.7f),
               Material::Emissive); // the route sign
    }
    // A row of windows each side, with the posts between them.
    for (const float x : {-W - 0.01f, W - 0.03f})
        for (int i = 0; i < 11; ++i) {
            const float z0 = -L + 1.1f + float(i) * 1.11f;
            mb.box({x, belt + 0.12f, z0}, {x + 0.04f, top - 0.22f, z0 + 0.88f}, glass, Material::CarGlass);
        }
    mb.box({-W - 0.02f, belt - 0.05f, -L + 0.5f}, {W + 0.02f, belt + 0.03f, L - 0.5f}, cream * 0.8f, Material::Plain); // the belt rail
    // The roof: a low arch with its eaves, a centre board for the pole.
    mb.loft({{{0, top, -L + 0.3f}, W + 0.06f, 0.32f, roof}, {{0, top, L - 0.3f}, W + 0.06f, 0.32f, roof}}, {1, 0, 0}, {0, 1, 0}, 16, Material::Plain);
    mb.box({-0.3f, top + 0.3f, -4.0f}, {0.3f, top + 0.36f, 4.0f}, roof * 0.7f, Material::Plain);
    // The trolley pole: its base on the roof, trailing back up to the wire at 5.8 m, the wheel on its end.
    const glm::vec3 base{0, top + 0.42f, -2.6f}, tip{0, 5.8f, -6.4f};
    mb.box({-0.18f, top + 0.33f, -2.85f}, {0.18f, top + 0.48f, -2.35f}, kIron, Material::Metal);
    tube(mb, base, tip, 0.035f, kIron, Material::Metal);
    mb.cylinder(tip - glm::vec3(0.0f, 0.08f, 0.0f), 0.07f, 0.06f, kIron, Material::Metal, 10);
    // Trucks under each end: side frames and wheels behind the skirts.
    for (const float z : {-4.4f, 4.4f}) {
        mb.box({-1.0f, 0.3f, z - 1.0f}, {1.0f, 0.6f, z + 1.0f}, kIron, Material::Metal);
        for (const float zz : {z - 0.75f, z + 0.75f})
            for (const float x : {-0.75f, 0.68f})
                mb.loft({{{x, 0.34f, zz}, 0.34f, 0.34f, kIron}, {{x + 0.07f, 0.34f, zz}, 0.34f, 0.34f, kIron}}, {0, 1, 0}, {0, 0, 1}, 14, Material::Metal);
    }
    // Steps at the doors (front right, centre right; it runs both ways).
    for (const float z : {-L + 0.9f, L - 0.9f})
        for (const float x : {-W - 0.25f, W})
            mb.box({x, 0.35f, z - 0.5f}, {x + 0.25f, 0.42f, z + 0.5f}, kIron, Material::Metal);
    return std::move(mb.data());
}

// A horse car of 1871: a small closed car with open platforms at both ends, a clerestory roof, drawn by one horse.
redline::MeshData horseCar()
{
    MeshBuilder mb;
    const glm::vec3 body{0.62f, 0.5f, 0.2f}, trim{0.2f, 0.26f, 0.16f}, roof{0.55f, 0.52f, 0.46f}, glass{0.07f, 0.08f, 0.08f};
    const float L = 2.4f, W = 1.0f;
    mb.box({-W, 0.6f, -L}, {W, 1.5f, L}, body, Material::Paint);
    mb.box({-W + 0.02f, 1.5f, -L}, {W - 0.02f, 2.45f, L}, body * 0.92f, Material::Paint);
    for (const float x : {-W - 0.01f, W - 0.03f})
        for (int i = 0; i < 7; ++i) {
            const float z0 = -L + 0.2f + float(i) * 0.67f;
            mb.box({x, 1.62f, z0}, {x + 0.04f, 2.3f, z0 + 0.52f}, glass, Material::CarGlass);
        }
    mb.box({-W - 0.02f, 1.48f, -L}, {W + 0.02f, 1.55f, L}, trim, Material::Plain);
    // The roof and its raised clerestory, overhanging the platforms.
    mb.box({-W - 0.08f, 2.45f, -L - 0.9f}, {W + 0.08f, 2.52f, L + 0.9f}, roof, Material::Plain);
    mb.box({-0.55f, 2.52f, -L}, {0.55f, 2.75f, L}, roof * 0.9f, Material::Plain);
    mb.box({-0.6f, 2.75f, -L - 0.1f}, {0.6f, 2.8f, L + 0.1f}, roof, Material::Plain);
    for (const float s : {-1.0f, 1.0f}) {
        mb.box({-W, 0.55f, s > 0 ? L : -L - 0.9f}, {W, 0.62f, s > 0 ? L + 0.9f : -L}, trim, Material::Plain); // platform
        mb.box({-W, 0.62f, s * (L + 0.85f) - 0.04f}, {W, 1.45f, s * (L + 0.85f) + 0.04f}, trim, Material::Plain);   // dash
        for (const float x : {-W + 0.05f, W - 0.05f})
            tube(mb, {x, 0.62f, s * (L + 0.85f)}, {x, 2.45f, s * (L + 0.85f)}, 0.03f, kIron, Material::Metal);
    }
    for (const float z : {-1.3f, 1.3f})
        for (const float x : {-0.8f, 0.73f})
            mb.loft({{{x, 0.38f, z}, 0.38f, 0.38f, kIron}, {{x + 0.07f, 0.38f, z}, 0.38f, 0.38f, kIron}}, {0, 1, 0}, {0, 0, 1}, 14, Material::Metal);
    mb.box({-0.9f, 0.4f, -1.6f}, {0.9f, 0.6f, 1.6f}, kIron, Material::Metal);
    driver(mb, {0.0f, 0.62f, L + 0.55f}, glm::vec3(0.12f, 0.12f, 0.16f), true); // the driver stands at the front... near enough
    tube(mb, {-0.35f, 0.9f, L + 0.9f}, {-0.3f, 1.1f, L + 2.4f}, 0.03f, kLeather); // the pole to the horse's collar
    return std::move(mb.data());
}

// The tourer and the sedan of the Model T years: a tall square body on a high frame, an upright windscreen,
// round lamps on the fenders, running boards and a spare at the back. Paint by instance. 3.9 m.
redline::MeshData motorCar(bool closed)
{
    MeshBuilder mb;
    const glm::vec3 paint{1.0f}, top{0.05f, 0.05f, 0.05f}, glass{0.07f, 0.08f, 0.09f}, brass{0.5f, 0.38f, 0.16f};
    const float W = 0.78f;
    // The frame and running boards.
    mb.box({-0.45f, 0.45f, -1.9f}, {0.45f, 0.6f, 1.75f}, kBlack, Material::Plain);
    for (const float x : {-1.0f, 0.78f})
        mb.box({x, 0.5f, -0.75f}, {x + 0.22f, 0.54f, 0.75f}, kBlack, Material::Plain);
    // The bonnet, louvred, and the radiator shell at its front.
    mb.box({-0.42f, 0.62f, 0.75f}, {0.42f, 1.18f, 1.75f}, paint, Material::Paint);
    mb.box({-0.44f, 0.6f, 1.75f}, {0.44f, 1.25f, 1.85f}, kBlack, Material::Plain);
    mb.box({-0.36f, 0.68f, 1.84f}, {0.36f, 1.18f, 1.86f}, glm::vec3(0.12f, 0.12f, 0.12f), Material::Metal);
    mb.cylinder({0.0f, 1.25f, 1.8f}, 0.035f, 0.06f, brass, Material::Metal, 8); // the filler cap
    // Fenders: each a curved sheet over its wheel, the front ones running back into the boards.
    for (const float x : {-W - 0.1f, W - 0.12f})
        for (const float z : {1.25f, -1.25f}) {
            std::vector<LoftRing> arc;
            for (int i = 0; i <= 8; ++i) {
                const float a = kPi * (0.08f + 0.84f * float(i) / 8.0f);
                arc.push_back({{x + 0.11f, 0.38f + 0.5f * std::sin(a), z + 0.5f * std::cos(a)}, 0.13f, 0.012f, paint});
            }
            mb.loft(arc, {1, 0, 0}, {0, 1, 0}, 4, Material::Paint, true, true);
        }
    // The body tub: scuttle, doors and the rear seat, built square.
    mb.box({-W, 0.6f, -1.95f}, {W, 1.25f, 0.75f}, paint, Material::Paint);
    mb.box({-W, 1.25f, 0.55f}, {W, 1.3f, 0.75f}, paint, Material::Paint);
    // The windscreen, upright in its frame.
    mb.box({-W + 0.04f, 1.3f, 0.56f}, {W - 0.04f, 1.78f, 0.6f}, glass, Material::CarGlass);
    mb.box({-W, 1.78f, 0.54f}, {W, 1.82f, 0.62f}, kBlack, Material::Plain);
    if (closed) { // the sedan: a closed body with its own windows
        mb.box({-W, 1.25f, -1.95f}, {W, 1.92f, 0.56f}, paint, Material::Paint);
        for (const float x : {-W - 0.01f, W - 0.03f})
            for (const float z : {-1.6f, -0.65f})
                mb.box({x, 1.36f, z}, {x + 0.04f, 1.78f, z + 0.78f}, glass, Material::CarGlass);
        mb.box({-W - 0.03f, 1.92f, -2.0f}, {W + 0.03f, 1.98f, 0.66f}, top, Material::Plain);
    } else { // the tourer: a folding top on its bows, the side curtains rolled up
        mb.box({-W - 0.02f, 1.88f, -1.75f}, {W + 0.02f, 1.94f, 0.6f}, top, Material::Plain);
        for (const float x : {-W, W - 0.04f}) {
            tube(mb, {x + 0.02f, 1.25f, -1.85f}, {x + 0.02f, 1.9f, -1.7f}, 0.02f, top);
            tube(mb, {x + 0.02f, 1.25f, -0.6f}, {x + 0.02f, 1.9f, -0.75f}, 0.02f, top);
        }
        mb.box({-W, 1.25f, -1.95f}, {W, 1.75f, -1.85f}, top, Material::Plain); // the back curtain
        driver(mb, {0.38f, 0.9f, -0.2f}, glm::vec3(0.18f, 0.16f, 0.13f), true);
    }
    // Seats' tops, a steering wheel on its column (left-hand drive, as American cars were).
    mb.box({-W + 0.05f, 1.25f, -1.4f}, {W - 0.05f, 1.32f, -0.9f}, kLeather, Material::Plain);
    tube(mb, {-0.38f, 0.9f, 0.7f}, {-0.38f, 1.38f, 0.3f}, 0.02f, kBlack);
    mb.loft({{{-0.38f, 1.38f, 0.3f}, 0.2f, 0.2f, kBlack}, {{-0.38f, 1.4f, 0.28f}, 0.2f, 0.2f, kBlack}}, {1, 0, 0}, {0, 0.4f, 0.9f}, 14,
            Material::Plain, false, false);
    // Lamps: two round headlamps on a bar, small side and tail lamps. The spare tyre at the back.
    for (const float x : {-0.55f, 0.55f}) {
        mb.ellipsoid({x, 1.08f, 1.82f}, {0.11f, 0.11f, 0.08f}, kBlack, Material::Plain, 12, 8);
        lamp(mb, {x - 0.08f, 1.0f, 1.89f}, {x + 0.08f, 1.16f, 1.91f}, 0);
    }
    tube(mb, {-0.6f, 0.95f, 1.8f}, {0.6f, 0.95f, 1.8f}, 0.02f, kBlack);
    lamp(mb, {-0.62f, 0.95f, -1.99f}, {-0.52f, 1.05f, -1.95f}, 1);
    mb.loft({{{0, 1.05f, -2.05f}, 0.37f, 0.37f, kBlack}, {{0, 1.05f, -2.16f}, 0.37f, 0.37f, kBlack}}, {1, 0, 0}, {0, 1, 0}, 18, Material::Plain);
    return std::move(mb.data());
}

// A one-ton truck of the 1920s: the open cab, a stake bed with its sides boarded.
redline::MeshData motorTruck()
{
    MeshBuilder mb;
    const glm::vec3 paint{1.0f}, wood{0.42f, 0.32f, 0.2f}, glass{0.07f, 0.08f, 0.09f};
    mb.box({-0.5f, 0.5f, -2.9f}, {0.5f, 0.68f, 2.7f}, kBlack, Material::Plain);
    mb.box({-0.44f, 0.7f, 1.6f}, {0.44f, 1.3f, 2.65f}, paint, Material::Paint);
    mb.box({-0.46f, 0.68f, 2.65f}, {0.46f, 1.38f, 2.75f}, kBlack, Material::Plain);
    for (const float x : {-0.95f, 0.83f})
        for (const float z : {2.05f, -1.75f}) {
            std::vector<LoftRing> arc;
            for (int i = 0; i <= 8; ++i) {
                const float a = kPi * (0.08f + 0.84f * float(i) / 8.0f);
                arc.push_back({{x + 0.06f, 0.42f + 0.52f * std::sin(a), z + 0.52f * std::cos(a)}, 0.14f, 0.012f, kBlack});
            }
            mb.loft(arc, {1, 0, 0}, {0, 1, 0}, 4, Material::Plain, true, true);
        }
    // The cab: scuttle, a roof on posts, open sides.
    mb.box({-0.85f, 0.68f, 0.9f}, {0.85f, 1.35f, 1.6f}, paint, Material::Paint);
    mb.box({-0.8f, 1.35f, 1.5f}, {0.8f, 1.85f, 1.55f}, glass, Material::CarGlass);
    mb.box({-0.88f, 2.05f, 0.4f}, {0.88f, 2.12f, 1.65f}, paint * 0.8f, Material::Paint);
    for (const float x : {-0.84f, 0.8f})
        for (const float z : {0.42f, 1.55f})
            mb.box({x, 1.35f, z}, {x + 0.04f, 2.05f, z + 0.05f}, kBlack, Material::Plain);
    mb.box({-0.85f, 0.68f, 0.35f}, {0.85f, 1.8f, 0.45f}, paint, Material::Paint);
    driver(mb, {0.4f, 0.95f, 0.8f}, glm::vec3(0.22f, 0.2f, 0.16f), true);
    // The stake bed.
    mb.box({-0.98f, 0.7f, -2.95f}, {0.98f, 0.8f, 0.3f}, wood, Material::Plain);
    for (const float x : {-0.98f, 0.92f})
        mb.box({x, 0.8f, -2.95f}, {x + 0.06f, 1.5f, 0.3f}, wood * 0.9f, Material::Plain);
    mb.box({-0.98f, 0.8f, -2.95f}, {0.98f, 1.5f, -2.89f}, wood * 0.9f, Material::Plain);
    for (const float x : {-0.55f, 0.55f})
        lamp(mb, {x - 0.08f, 1.0f, 2.72f}, {x + 0.08f, 1.16f, 2.76f}, 0);
    // A load: crates and sacks under a tarpaulin.
    mb.box({-0.8f, 0.8f, -2.6f}, {0.8f, 1.35f, -0.4f}, glm::vec3(0.3f, 0.29f, 0.2f), Material::Plain);
    return std::move(mb.data());
}

// A delivery wagon on the move: a box bed with its board sides, the driver up on the seat, shafts up to the horse.
redline::MeshData wagon()
{
    MeshBuilder mb;
    const glm::vec3 body{1.0f}, gear{0.35f, 0.08f, 0.06f}, wood{0.36f, 0.27f, 0.17f};
    const float bedY = 0.95f;
    mb.box({-0.6f, bedY, -1.7f}, {0.6f, bedY + 0.06f, 1.35f}, body * 0.8f, Material::Paint);
    for (const float x : {-0.63f, 0.57f})
        mb.box({x, bedY + 0.06f, -1.7f}, {x + 0.06f, bedY + 0.55f, 1.35f}, body, Material::Paint);
    mb.box({-0.6f, bedY + 0.06f, 1.29f}, {0.6f, bedY + 0.7f, 1.35f}, body, Material::Paint);
    mb.box({-0.6f, bedY + 0.06f, -1.7f}, {0.6f, bedY + 0.5f, -1.64f}, body, Material::Paint);
    mb.box({-0.55f, bedY + 0.62f, 0.95f}, {0.55f, bedY + 0.68f, 1.28f}, wood, Material::Plain);
    driver(mb, {0.0f, bedY + 0.68f, 1.05f}, glm::vec3(0.2f, 0.17f, 0.12f), false);
    mb.box({-0.55f, bedY + 0.06f, -1.55f}, {0.55f, bedY + 0.5f, 0.5f}, glm::vec3(0.4f, 0.36f, 0.26f), Material::Plain); // the load
    mb.box({-0.8f, bedY - 0.12f, -1.12f}, {0.8f, bedY, -0.98f}, gear, Material::Plain);
    mb.box({-0.8f, bedY - 0.12f, 0.88f}, {0.8f, bedY, 1.02f}, gear, Material::Plain);
    mb.box({-0.04f, bedY - 0.2f, -1.05f}, {0.04f, bedY - 0.12f, 0.95f}, gear, Material::Plain);
    for (const float x : {-0.42f, 0.42f})
        tube(mb, {x, 0.55f, 1.0f}, {x * 0.95f, 1.15f, 3.4f}, 0.035f, wood); // the shafts, up to the horse's sides
    return std::move(mb.data());
}

// A buggy: a light black body on high wheels, the folding hood up, one horse.
redline::MeshData carriage()
{
    MeshBuilder mb;
    const glm::vec3 body{0.03f, 0.03f, 0.035f}, hood{0.04f, 0.035f, 0.03f}, wood{0.3f, 0.24f, 0.16f};
    mb.box({-0.55f, 0.9f, -0.9f}, {0.55f, 1.25f, 0.6f}, body, Material::Paint);
    mb.box({-0.55f, 1.25f, -0.9f}, {0.55f, 1.6f, -0.4f}, body, Material::Paint); // the seat back
    mb.box({-0.55f, 1.25f, 0.55f}, {0.55f, 1.45f, 0.62f}, body, Material::Paint); // the dash
    std::vector<LoftRing> top;
    for (int i = 0; i <= 6; ++i) {
        const float a = kPi * 0.5f * float(i) / 6.0f;
        top.push_back({{0.0f, 1.3f + 0.75f * std::sin(a), -0.9f + 0.85f * (1.0f - std::cos(a)) * 0.6f}, 0.6f, 0.02f, hood});
    }
    mb.loft(top, {1, 0, 0}, {0, 0, 1}, 4, Material::Plain);
    driver(mb, {-0.1f, 1.25f, -0.35f}, glm::vec3(0.1f, 0.1f, 0.12f), false);
    mb.box({-0.06f, 0.7f, -0.9f}, {0.06f, 0.9f, 0.9f}, body, Material::Plain);
    for (const float x : {-0.4f, 0.4f})
        tube(mb, {x, 0.7f, 0.6f}, {x * 0.95f, 1.15f, 3.0f}, 0.03f, wood);
    return std::move(mb.data());
}

struct WheelSet {
    glm::vec3 at; // the hub, in the model
    float radius;
    bool spoked;
};

// Where each kind's turning wheels are (none: hidden under skirts).
std::vector<WheelSet> wheelsOf(PeriodKind k)
{
    switch (k) {
    case PeriodKind::Tourer:
    case PeriodKind::Sedan: return {{{-0.82f, 0.38f, 1.25f}, 0.38f, true}, {{0.82f, 0.38f, 1.25f}, 0.38f, true}, {{-0.82f, 0.38f, -1.25f}, 0.38f, true}, {{0.82f, 0.38f, -1.25f}, 0.38f, true}};
    case PeriodKind::Truck: return {{{-0.87f, 0.42f, 2.05f}, 0.42f, true}, {{0.87f, 0.42f, 2.05f}, 0.42f, true}, {{-0.87f, 0.45f, -1.75f}, 0.45f, true}, {{0.87f, 0.45f, -1.75f}, 0.45f, true}};
    case PeriodKind::Wagon: return {{{-0.82f, 0.56f, -1.05f}, 0.56f, true}, {{0.82f, 0.56f, -1.05f}, 0.56f, true}, {{-0.82f, 0.42f, 0.95f}, 0.42f, true}, {{0.82f, 0.42f, 0.95f}, 0.42f, true}};
    case PeriodKind::Carriage: return {{{-0.72f, 0.7f, -0.75f}, 0.7f, true}, {{0.72f, 0.7f, -0.75f}, 0.7f, true}, {{-0.72f, 0.55f, 0.55f}, 0.55f, true}, {{0.72f, 0.55f, 0.55f}, 0.55f, true}};
    default: return {};
    }
}

// Where the horse stands, ahead of the vehicle's middle (none for motor and electric cars).
float horseAhead(PeriodKind k)
{
    switch (k) {
    case PeriodKind::HorseCar: return 5.3f;
    case PeriodKind::Wagon: return 3.0f;
    case PeriodKind::Carriage: return 2.7f;
    case PeriodKind::Mounted: return 0.0f;
    default: return -1.0f;
    }
}

glm::vec3 paintOf(PeriodKind k, uint32_t pick)
{
    // The 1920s' cars were mostly black, the rest dark: maroon, bottle green, navy, brown.
    static const glm::vec3 cars[] = {{0.02f, 0.02f, 0.022f}, {0.02f, 0.02f, 0.022f}, {0.02f, 0.02f, 0.022f}, {0.09f, 0.018f, 0.016f},
                                     {0.02f, 0.05f, 0.03f},    {0.018f, 0.022f, 0.06f},  {0.06f, 0.04f, 0.025f}};
    static const glm::vec3 wagons[] = {{0.2f, 0.26f, 0.16f}, {0.42f, 0.12f, 0.08f}, {0.16f, 0.2f, 0.3f}, {0.34f, 0.27f, 0.18f}, {0.5f, 0.42f, 0.2f}};
    switch (k) {
    case PeriodKind::Streetcar:
    case PeriodKind::HorseCar:
    case PeriodKind::Carriage: return glm::vec3(1.0f);
    case PeriodKind::Wagon: return wagons[pick % 5];
    default: return cars[pick % 7];
    }
}

} // namespace

// A 1920s traffic officer on his stand in the middle of a crossing: a round white-painted box, a dark
// blue tunic belted, buttons and badge, white gloves, a peaked cap; arms out along +-X to hold one street
// and wave the other on. Our own figure, after period photographs of downtown traffic police.
redline::MeshData trafficOfficer()
{
    MeshBuilder mb;
    const glm::vec3 blue{0.05f, 0.06f, 0.11f}, skin{0.55f, 0.4f, 0.32f}, glove{0.85f, 0.85f, 0.82f}, brass{0.55f, 0.43f, 0.16f};
    mb.cylinder({0, 0, 0}, 0.36f, 0.32f, glm::vec3(0.82f, 0.8f, 0.74f), Material::Plain, 20); // (narrow: the cars pass close by)
    mb.cylinder({0, 0.32f, 0}, 0.4f, 0.04f, glm::vec3(0.12f), Material::Plain, 20);
    const glm::vec3 f{0, 0.36f, 0}; // his feet
    for (const float x : {-0.1f, 0.1f}) {
        tube(mb, f + glm::vec3(x, 0.05f, 0.0f), f + glm::vec3(x, 0.88f, 0.0f), 0.075f, blue, Material::Plain, 8);
        mb.ellipsoid(f + glm::vec3(x, 0.05f, 0.06f), {0.06f, 0.05f, 0.13f}, kBlack, Material::Plain, 8, 5); // boots
    }
    mb.loft({{f + glm::vec3(0, 0.82f, 0), 0.2f, 0.13f, blue}, {f + glm::vec3(0, 1.1f, 0), 0.19f, 0.12f, blue}, {f + glm::vec3(0, 1.38f, 0), 0.22f, 0.13f, blue},
             {f + glm::vec3(0, 1.46f, 0), 0.08f, 0.07f, blue}},
            {1, 0, 0}, {0, 0, 1}, 12, Material::Plain);
    mb.loft({{f + glm::vec3(0, 1.0f, 0), 0.205f, 0.135f, kBlack}, {f + glm::vec3(0, 1.06f, 0), 0.205f, 0.135f, kBlack}}, {1, 0, 0}, {0, 0, 1}, 12,
            Material::Plain, false, false); // the belt
    for (int i = 0; i < 4; ++i) // brass buttons down the front, the star on his chest
        mb.ellipsoid(f + glm::vec3(0, 1.12f + float(i) * 0.08f, 0.13f), glm::vec3(0.013f), brass, Material::Metal, 6, 4);
    mb.ellipsoid(f + glm::vec3(-0.1f, 1.3f, 0.125f), {0.03f, 0.03f, 0.01f}, brass, Material::Metal, 6, 4);
    mb.ellipsoid(f + glm::vec3(0, 1.58f, 0.01f), {0.085f, 0.11f, 0.1f}, skin, Material::Skin, 10, 8);
    mb.cylinder(f + glm::vec3(0, 1.66f, -0.005f), 0.105f, 0.1f, blue, Material::Plain, 14); // the cap, its peak and band
    mb.cylinder(f + glm::vec3(0, 1.7f, -0.005f), 0.11f, 0.012f, kBlack, Material::Plain, 14);
    mb.box(f + glm::vec3(-0.08f, 1.665f, 0.07f), f + glm::vec3(0.08f, 1.675f, 0.16f), kBlack, Material::Plain);
    for (const float x : {-1.0f, 1.0f}) { // both arms straight out, gloved palms forward
        tube(mb, f + glm::vec3(x * 0.2f, 1.38f, 0), f + glm::vec3(x * 0.72f, 1.42f, 0.02f), 0.05f, blue, Material::Plain, 8);
        mb.ellipsoid(f + glm::vec3(x * 0.8f, 1.43f, 0.03f), {0.06f, 0.07f, 0.03f}, glove, Material::Plain, 8, 5);
    }
    return std::move(mb.data());
}

// A mounted policeman astride (his horse is drawn under him): tunic and cap as on the stand, breeches into
// tall black boots in the stirrups, reins in his left hand, the club at his side.
redline::MeshData mountedOfficer()
{
    MeshBuilder mb;
    const glm::vec3 blue{0.05f, 0.06f, 0.11f}, skin{0.55f, 0.4f, 0.32f}, brass{0.55f, 0.43f, 0.16f};
    const glm::vec3 seat{0, 1.62f, 0.0f};
    for (const float x : {-1.0f, 1.0f}) {
        tube(mb, seat + glm::vec3(x * 0.1f, 0.03f, -0.02f), seat + glm::vec3(x * 0.3f, -0.08f, 0.3f), 0.085f, blue, Material::Plain, 8); // thigh over the barrel
        tube(mb, seat + glm::vec3(x * 0.3f, -0.08f, 0.3f), seat + glm::vec3(x * 0.33f, -0.55f, 0.18f), 0.06f, kBlack, Material::Plain, 8); // the tall boot
        mb.ellipsoid(seat + glm::vec3(x * 0.33f, -0.6f, 0.24f), {0.05f, 0.045f, 0.12f}, kBlack, Material::Plain, 8, 5);
        mb.box(seat + glm::vec3(x * 0.33f - 0.05f, -0.66f, 0.17f), seat + glm::vec3(x * 0.33f + 0.05f, -0.63f, 0.29f), kIron, Material::Metal); // stirrup
    }
    mb.loft({{seat + glm::vec3(0, 0.0f, 0), 0.2f, 0.14f, blue}, {seat + glm::vec3(0, 0.28f, 0.01f), 0.19f, 0.12f, blue},
             {seat + glm::vec3(0, 0.56f, 0.0f), 0.22f, 0.13f, blue}, {seat + glm::vec3(0, 0.64f, 0), 0.08f, 0.07f, blue}},
            {1, 0, 0}, {0, 0, 1}, 12, Material::Plain);
    mb.loft({{seat + glm::vec3(0, 0.18f, 0), 0.205f, 0.135f, kBlack}, {seat + glm::vec3(0, 0.24f, 0), 0.205f, 0.135f, kBlack}}, {1, 0, 0}, {0, 0, 1}, 12,
            Material::Plain, false, false);
    for (int i = 0; i < 4; ++i)
        mb.ellipsoid(seat + glm::vec3(0, 0.3f + float(i) * 0.08f, 0.13f), glm::vec3(0.013f), brass, Material::Metal, 6, 4);
    mb.ellipsoid(seat + glm::vec3(-0.1f, 0.48f, 0.125f), {0.03f, 0.03f, 0.01f}, brass, Material::Metal, 6, 4);
    mb.ellipsoid(seat + glm::vec3(0, 0.76f, 0.01f), {0.085f, 0.11f, 0.1f}, skin, Material::Skin, 10, 8);
    mb.cylinder(seat + glm::vec3(0, 0.84f, -0.005f), 0.105f, 0.1f, blue, Material::Plain, 14);
    mb.cylinder(seat + glm::vec3(0, 0.88f, -0.005f), 0.11f, 0.012f, kBlack, Material::Plain, 14);
    mb.box(seat + glm::vec3(-0.08f, 0.845f, 0.07f), seat + glm::vec3(0.08f, 0.855f, 0.16f), kBlack, Material::Plain);
    for (const float x : {-1.0f, 1.0f}) { // arms down and forward to the reins
        tube(mb, seat + glm::vec3(x * 0.2f, 0.54f, 0), seat + glm::vec3(x * 0.22f, 0.3f, 0.12f), 0.05f, blue, Material::Plain, 8);
        tube(mb, seat + glm::vec3(x * 0.22f, 0.3f, 0.12f), seat + glm::vec3(x * 0.1f, 0.12f, 0.33f), 0.045f, blue, Material::Plain, 8);
        mb.ellipsoid(seat + glm::vec3(x * 0.09f, 0.1f, 0.37f), glm::vec3(0.045f), skin, Material::Skin, 8, 5);
    }
    tube(mb, seat + glm::vec3(0.22f, 0.2f, -0.05f), seat + glm::vec3(0.26f, -0.25f, -0.02f), 0.02f, glm::vec3(0.2f, 0.13f, 0.07f), Material::Plain, 6); // the club
    return std::move(mb.data());
}

struct PeriodTraffic::Meshes {
    std::array<std::unique_ptr<redline::Mesh>, size_t(PeriodKind::Count)> body;
    std::unique_ptr<redline::Mesh> wheelWood, wheelRubber;
    std::array<std::unique_ptr<redline::Mesh>, 3> horse, foreArm, gaskin, cannon, saddled;
    std::unique_ptr<redline::Mesh> officer;
};

void PeriodTraffic::load()
{
    if (m_meshes)
        return;
    auto m = std::make_shared<Meshes>();
    auto up = [](redline::MeshData d) {
        // Paint: solid, no flake; bare iron: rough (both read uv.x, which the boxes set to metres).
        for (redline::Vertex& v : d.vertices) {
            const int mat = int(v.material + 0.5f);
            if (mat == int(Material::Paint))
                v.uv.x = 0.0f;
            else if (mat == int(Material::Metal))
                v.uv.x = 0.7f;
        }
        return std::make_unique<redline::Mesh>(d);
    };
    m->body[size_t(PeriodKind::Streetcar)] = up(streetcar());
    m->body[size_t(PeriodKind::HorseCar)] = up(horseCar());
    m->body[size_t(PeriodKind::Tourer)] = up(motorCar(false));
    m->body[size_t(PeriodKind::Sedan)] = up(motorCar(true));
    m->body[size_t(PeriodKind::Truck)] = up(motorTruck());
    m->body[size_t(PeriodKind::Wagon)] = up(wagon());
    m->body[size_t(PeriodKind::Carriage)] = up(carriage());
    m->wheelWood = up(spokedWheel(kIron * 1.4f, glm::vec3(0.32f, 0.07f, 0.05f), 12));
    m->wheelRubber = up(spokedWheel(glm::vec3(0.035f), glm::vec3(0.3f, 0.23f, 0.15f), 12));
    // Bay, black and grey horses, their manes and tails darker.
    const glm::vec3 coats[3] = {{0.22f, 0.11f, 0.05f}, {0.04f, 0.035f, 0.03f}, {0.45f, 0.44f, 0.42f}};
    const glm::vec3 manes[3] = {{0.03f, 0.025f, 0.02f}, {0.02f, 0.02f, 0.02f}, {0.2f, 0.2f, 0.19f}};
    for (size_t i = 0; i < 3; ++i) {
        m->horse[i] = up(horseBody(coats[i], manes[i]));
        m->foreArm[i] = up(horseUpperLeg(coats[i], false));
        m->gaskin[i] = up(horseUpperLeg(coats[i], true));
        m->cannon[i] = up(horseLowerLeg(coats[i]));
        m->saddled[i] = up(horseBody(coats[i], manes[i], true));
    }
    m->body[size_t(PeriodKind::Mounted)] = up(mountedOfficer());
    m->officer = up(trafficOfficer());
    m_meshes = m;
}

void PeriodTraffic::clear(redline::physics::PhysicsWorld& physics)
{
    for (const auto& [id, body] : m_bodies)
        physics.removeAndDestroy(body);
    m_bodies.clear();
}

void PeriodTraffic::step(const World& world, redline::physics::PhysicsWorld& physics, glm::vec3 focus, double seconds, float dt)
{
    if (m_world != &world) {
        clear(physics);
        m_world = &world;
    }
    if (!periodStreetLife(world)) {
        if (!m_bodies.empty())
            clear(physics);
        return;
    }
    // Where they will be at the end of this step: the bodies get the velocity to get there.
    periodMovers(world, {focus.x, focus.z}, kBodyRadius, seconds + double(dt), m_scratch);
    std::unordered_map<uint64_t, JPH::BodyID> keep;
    static std::array<JPH::RefConst<JPH::Shape>, size_t(PeriodKind::Count)> shapes;
    for (const PeriodMover& m : m_scratch) {
        float ahead = 0.0f;
        const glm::vec3 half = periodHalfExtents(m.kind, &ahead);
        auto& shape = shapes[size_t(m.kind)];
        if (!shape)
            shape = new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z));
        const glm::quat rot = glm::angleAxis(m.yaw, glm::vec3(0, 1, 0));
        const glm::vec3 centre = m.position + glm::vec3(0, half.y + 0.05f, 0) + rot * glm::vec3(0, 0, ahead);
        auto it = m_bodies.find(m.id);
        if (it == m_bodies.end())
            keep[m.id] = physics.addKinematic(shape, centre, rot);
        else {
            physics.moveKinematic(it->second, centre, rot, dt);
            keep[m.id] = it->second;
            m_bodies.erase(it);
        }
    }
    for (const auto& [id, body] : m_bodies) // gone out of reach (or round a gap in the street)
        physics.removeAndDestroy(body);
    m_bodies.swap(keep);
}

void PeriodTraffic::draw(const World& world, glm::vec3 focus, double seconds, bool lights, std::vector<redline::MeshInstance>& out) const
{
    if (!m_meshes || !periodStreetLife(world))
        return;
    std::vector<PeriodMover> movers;
    periodMovers(world, {focus.x, focus.z}, kDrawRadius, seconds, movers);
    const Meshes& ms = *m_meshes;
    for (const PeriodMover& m : movers) {
        const glm::mat3 r = glm::mat3_cast(glm::angleAxis(m.yaw, glm::vec3(0, 1, 0)));
        redline::MeshInstance body;
        body.mesh = ms.body[size_t(m.kind)].get();
        body.rotation = r;
        body.position = m.position;
        body.params = glm::vec4(paintOf(m.kind, m.paint), lights && !m.parked ? 1.0f : 0.0f);
        out.push_back(body);
        const float d2 = glm::dot(m.position - focus, m.position - focus);
        if (d2 > 160.0f * 160.0f)
            continue; // far off: wheels and legs aren't worth drawing one by one
        const bool motor = m.kind == PeriodKind::Tourer || m.kind == PeriodKind::Sedan || m.kind == PeriodKind::Truck;
        for (const WheelSet& w : wheelsOf(m.kind)) {
            redline::MeshInstance wheel;
            wheel.mesh = (motor ? ms.wheelRubber : ms.wheelWood).get();
            const float turn = m.travelled / w.radius;
            const glm::mat3 spin = glm::mat3_cast(glm::angleAxis(turn, glm::vec3(1, 0, 0)));
            wheel.rotation = r * spin * glm::mat3(w.radius);
            wheel.position = m.position + r * w.at;
            out.push_back(wheel);
        }
        const float ahead = horseAhead(m.kind);
        if (ahead < 0.0f)
            continue;
        const size_t coat = size_t(m.id >> 20) % 3;
        const glm::vec3 at = m.position + r * glm::vec3(0, 0, ahead);
        redline::MeshInstance horse;
        horse.mesh = (m.kind == PeriodKind::Mounted ? ms.saddled : ms.horse)[coat].get();
        horse.rotation = r;
        horse.position = at;
        out.push_back(horse);
        // The legs. Walking it's four beats (left hind, left fore, right hind, right fore, a quarter apart); from
        // about 2.2 m/s a trot, the diagonal pairs together. Each leg swings from the top, and while it comes
        // forward the knee (or hock) folds and the hoof lifts. Stood still, a horse rests a hind leg: hip dropped,
        // the hoof tipped up on its toe.
        const float speed = m.parked ? 0.0f : m.speed;
        const bool trot = speed > 2.2f;
        const float stride = trot ? 2.8f : 1.7f;
        const float phase = m.travelled / stride * 2.0f * kPi;
        const float move = std::min(speed / (trot ? 4.0f : 1.6f), 1.0f);
        const float swing = move * (trot ? 0.42f : 0.32f), fold = move * (trot ? 1.15f : 0.7f);
        const size_t resting = 2 + (m.id >> 7) % 2; // the hind leg it rests when stopped
        // Order in kHips: 0 left fore, 1 right fore, 2 left hind, 3 right hind.
        const float walkBeat[4] = {0.25f, 0.75f, 0.0f, 0.5f}, trotBeat[4] = {0.0f, 0.5f, 0.5f, 0.0f};
        for (size_t i = 0; i < 4; ++i) {
            const bool hind = i >= 2;
            const float t = phase + 2.0f * kPi * (trot ? trotBeat[i] : walkBeat[i]);
            // Positive angles swing the hoof back. Behind, the gaskin slopes back down to the hock, the cannon upright.
            const float rest = hind ? 0.2f : 0.0f;
            float upper = rest + swing * std::sin(t);
            float lower = upper - rest + fold * std::max(0.0f, -std::cos(t)); // folds as the leg comes forward
            if (move < 0.05f && i == resting) {
                upper = rest + 0.06f;
                lower = 0.42f;
            }
            const glm::mat3 ru = r * glm::mat3_cast(glm::angleAxis(upper, glm::vec3(1, 0, 0)));
            const glm::vec3 top = at + r * kHips[i];
            redline::MeshInstance leg;
            leg.mesh = (hind ? ms.gaskin : ms.foreArm)[coat].get();
            leg.rotation = ru;
            leg.position = top;
            out.push_back(leg);
            redline::MeshInstance shank;
            shank.mesh = ms.cannon[coat].get();
            shank.rotation = r * glm::mat3_cast(glm::angleAxis(lower, glm::vec3(1, 0, 0)));
            shank.position = top + ru * glm::vec3(0, -kUpperLeg, 0);
            out.push_back(shank);
        }
    }
    // 1920s downtown: an officer on his stand where two car lines cross, arms out along the street he holds.
    const float T = cycleSeconds(world.settings().year);
    const bool xMoving = std::fmod(seconds, double(T)) < double(T) * 0.5;
    for (const glm::vec2 c : trafficPosts(world, {focus.x, focus.z}, 260.0f)) {
        redline::MeshInstance cop;
        cop.mesh = ms.officer.get();
        // Side-on to the moving street: his arms point along it, his front holds the other.
        cop.rotation = glm::mat3_cast(glm::angleAxis(xMoving ? 0.0f : kPi * 0.5f, glm::vec3(0, 1, 0)));
        cop.position = {c.x, world.groundHeight(c), c.y};
        out.push_back(cop);
    }
}

bool periodWalk(const World& world, bool crossingRoadAlongX, double seconds)
{
    // The streets along X move in the first half of the cycle, along Z in the second (periodMovers), each
    // platoon through a little before its half ends. Walk while the road's own traffic stands, from a beat
    // after it stopped to a few seconds before it moves again.
    const double T = double(cycleSeconds(world.settings().year));
    const double u = std::fmod(seconds + (crossingRoadAlongX ? 0.0 : -0.5 * T), T);
    const double v = u < 0.0 ? u + T : u;
    return v > 0.5 * T + 1.0 && v < T - 4.0;
}

} // namespace sandbox
