// The Kestrel Point battery: a Cold War air-defence missile magazine under the lakefront park,
// built in 1958 and given up in 1974. On top, a cracked concrete apron behind what's left of
// the fence: two pairs of flush steel elevator doors (one leaf jammed half open, the day falling
// down the shaft) and a squat headhouse over the crew's stair. Seven metres down, the magazine:
// a long, dark, wet hall with rails in the floor, the empty cradles the missiles rode on, a
// rusted tug, water standing on the floor and rust running down the walls; the crew's ready room
// (stripped bunk frames, toppled lockers) and the pump room off it. Nobody's used it in fifty
// years but the kids who climb in: their camp by the stair, their words on the walls.
//
// Frame: origin on the ground at the headhouse door, +z into the headhouse; the apron and the
// magazine under it lie toward -z.

#include "underground/UgBuild.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>

namespace sandbox::underground::build {

namespace {

using redline::Vertex;

namespace kb {
constexpr float F = -7.0f;                          // the magazine's floor
constexpr float kHouseX = 1.9f, kHouseZ1 = 7.85f;   // the headhouse: x -1.9..1.9, z 0..7.85
constexpr float kIn = 1.65f, kInZ0 = 0.25f, kInZ1 = 7.6f; // inside its walls (and the stair shaft's)
constexpr float kTopLanding = 1.2f;                 // the top landing: z 0.25..1.2
constexpr float kMid = -3.5f;                       // the half landing, z 6.06..7.6
constexpr int kTreads = 18;
constexpr float kRiser = 3.5f / 18.0f, kTread = 0.27f;
constexpr float kFlightEnd = kTopLanding + kTread * float(kTreads); // 6.06
constexpr float kHallX = 8.0f, kHallZ0 = -32.0f, kHallZ1 = -4.0f, kHallH = 5.0f;
constexpr float kElevX0 = 1.4f, kElevX1 = 4.6f, kElevMid = 3.0f;
constexpr float kElevA0 = -14.6f, kElevA1 = -7.4f, kElevB0 = -26.6f, kElevB1 = -19.4f;
constexpr float kApronX = 9.5f, kApronZ0 = -35.0f, kApronZ1 = -0.15f;
constexpr float kFenceX = 12.5f, kFenceZ0 = -38.0f, kFenceZ1 = 10.5f;
constexpr float kRoomX0 = -14.0f, kRoomX1 = -8.1f; // (a thin wall: a gap outside every room would be lit by the sky)
const glm::vec3 kRust{0.15f, 0.085f, 0.05f}; // (untextured colours render bright: these are dark on purpose)
const glm::vec3 kOldPaint{0.17f, 0.19f, 0.13f}; // army green gone grey
const glm::vec3 kDamp{0.36f, 0.36f, 0.34f};
} // namespace kb

Box bx(float x0, float y0, float z0, float x1, float y1, float z1)
{
    return {glm::min(glm::vec3(x0, y0, z0), glm::vec3(x1, y1, z1)), glm::max(glm::vec3(x0, y0, z0), glm::vec3(x1, y1, z1))};
}

void S(MeshBuilder& mb, float x0, float y0, float z0, float x1, float y1, float z1, const glm::vec3& c, int tex = -1)
{
    const Box b = bx(x0, y0, z0, x1, y1, z1);
    solid(mb, b.lo, b.hi, c, Material::Plain, tex);
}

// Standing water: a ragged flat puddle, glossy (the wet-blood material's sheen: wet, dark, a mirror's
// hint of the light), laid a hair over the floor.
void puddle(MeshBuilder& mb, glm::vec3 c, float rx, float rz, uint64_t seed, const glm::vec3& colour = {0.08f, 0.08f, 0.075f},
            Material m = Material::Blood)
{
    Random r(seed);
    const int n = 18;
    std::vector<glm::vec3> rim;
    for (int k = 0; k < n; ++k) {
        const float a = 2.0f * kPi * float(k) / float(n), j = r.range(0.75f, 1.12f);
        rim.push_back(c + glm::vec3(std::cos(a) * rx * j, 0.0f, std::sin(a) * rz * j));
    }
    for (int k = 0; k < n; ++k) // (triangles: a quad with two equal corners has no normal)
        mb.triangle(c, rim[size_t((k + 1) % n)], rim[size_t(k)], colour, m);
}

// Rust or lime bleeding down a wall from a crack: a few streaks, darker at the top, on a wall
// facing `n` (its plane through `top`).
void streaks(MeshBuilder& mb, glm::vec3 top, glm::vec3 n, float width, float length, const glm::vec3& colour, uint64_t seed)
{
    // Each streak a strip of cells fading out (cell by cell toward the wall's own colour is beyond a
    // vertex colour on a textured wall, so: narrowing, and paler toward the foot).
    Random r(seed);
    const glm::vec3 along = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n));
    // (Untextured: on the wall texture these came out black.)
    const int saved = mb.texture;
    mb.texture = -1;
    for (int k = 0; k < 6; ++k) {
        const float u = r.range(-0.5f, 0.5f) * width, w = r.range(0.04f, 0.14f), len = length * r.range(0.35f, 1.0f);
        const glm::vec3 a = top + along * u + n * (0.004f + 0.001f * float(k));
        const int cells = 6;
        for (int i = 0; i < cells; ++i) {
            const float t0 = float(i) / cells, t1 = float(i + 1) / cells;
            const float w0 = w * (1.0f - 0.7f * t0), w1 = w * (1.0f - 0.7f * t1);
            const float wob0 = std::sin(t0 * 7.0f + float(k)) * 0.02f, wob1 = std::sin(t1 * 7.0f + float(k)) * 0.02f;
            const glm::vec3 p0 = a + along * wob0 - glm::vec3(0, len * t0, 0), p1 = a + along * wob1 - glm::vec3(0, len * t1, 0);
            faceQuad(mb, p0 - along * w0, p0 + along * w0, p1 + along * w1, p1 - along * w1, n,
                     glm::mix(colour, kRawConcrete * 0.42f, 0.2f + 0.6f * t0) * r.range(0.9f, 1.05f), Material::Plain);
        }
    }
    mb.texture = saved;
}

// A missile cradle on its dolly: two long rails on cross members, four flanged wheels, rust through
// the paint. `tipped`: knocked off the track onto its side.
void cradle(MeshBuilder& mb, glm::vec3 c, bool tipped, uint64_t seed)
{
    using namespace kb;
    Random r(seed);
    const glm::vec3 paint = glm::mix(kOldPaint, kRust, r.range(0.3f, 0.7f)) * 0.75f;
    const size_t first = mb.vertexCount();
    const int saved = mb.texture;
    mb.texture = surfaces().metal;
    const glm::vec3 o{0.0f};
    for (float x : {-0.42f, 0.42f})
        solid(mb, o + glm::vec3(x - 0.06f, 0.22f, -2.4f), o + glm::vec3(x + 0.06f, 0.38f, 2.4f), paint);
    for (float z : {-2.1f, -0.7f, 0.7f, 2.1f})
        solid(mb, o + glm::vec3(-0.5f, 0.2f, z - 0.06f), o + glm::vec3(0.5f, 0.3f, z + 0.06f), paint * 0.85f);
    for (float z : {-1.4f, 1.4f}) // the saddles the missile lay in
        for (float x : {-0.28f, 0.28f})
            solid(mb, o + glm::vec3(x - 0.08f, 0.38f, z - 0.12f), o + glm::vec3(x + 0.08f, 0.52f + 0.08f * std::abs(x) * 3.0f, z + 0.12f), paint * 0.7f);
    for (float x : {-0.6f, 0.6f})
        for (float z : {-1.9f, 1.9f}) {
            cylinderAlong(mb, o + glm::vec3(x - 0.05f, 0.14f, z), o + glm::vec3(x + 0.05f, 0.14f, z), 0.14f, kRust * 0.7f, Material::Plain, 16);
            cylinderAlong(mb, o + glm::vec3(x - 0.07f, 0.14f, z), o + glm::vec3(x - 0.05f, 0.14f, z), 0.17f, kRust * 0.6f, Material::Plain, 16);
        }
    glm::mat3 R(1.0f);
    if (tipped) {
        const float a = 1.45f;
        R = glm::mat3(glm::vec3(std::cos(a), std::sin(a), 0), glm::vec3(-std::sin(a), std::cos(a), 0), glm::vec3(0, 0, 1));
        R = glm::mat3(glm::vec3(std::cos(0.3f), 0, -std::sin(0.3f)), glm::vec3(0, 1, 0), glm::vec3(std::sin(0.3f), 0, std::cos(0.3f))) * R;
    }
    mb.texture = saved;
    mb.transformFrom(first, R, c + (tipped ? glm::vec3(0.0f, 0.62f, 0.0f) : glm::vec3(0.0f)));
}

// A steel locker, standing or fallen on its face.
void locker(MeshBuilder& mb, glm::vec3 foot, glm::vec3 facing, bool fallen, uint64_t seed)
{
    Random r(seed);
    const size_t first = mb.vertexCount();
    const glm::vec3 c = glm::mix(kb::kOldPaint, kb::kRust, r.range(0.1f, 0.5f));
    solid(mb, {-0.22f, 0.0f, -0.25f}, {0.22f, 1.8f, 0.25f}, c);
    solid(mb, {-0.2f, 0.06f, 0.25f}, {0.2f, 1.76f, 0.27f}, c * 0.9f); // the door
    for (float y : {1.6f, 1.55f, 1.5f})
        solid(mb, {-0.12f, y, 0.27f}, {0.12f, y + 0.015f, 0.272f}, c * 0.4f); // vents
    solid(mb, {0.14f, 0.9f, 0.27f}, {0.17f, 1.02f, 0.3f}, kSteel * 0.6f);
    glm::mat3 R = facingTurn(facing);
    glm::vec3 at = foot;
    if (fallen) {
        const glm::mat3 down(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0)); // onto its back
        R = R * down;
        at += glm::vec3(0, 0.25f, 0);
    }
    mb.transformFrom(first, R, at);
}

// A bunk frame with its springs gone: two tiers of steel tube.
void bunkFrame(MeshBuilder& mb, glm::vec3 lo, glm::vec3 along, const glm::vec3& c)
{
    const glm::vec3 across = glm::normalize(glm::cross(glm::vec3(0, 1, 0), along));
    const float L = 1.95f, W = 0.85f;
    for (float a : {0.0f, L})
        for (float b : {0.0f, W})
            cylinderAlong(mb, lo + along * a + across * b, lo + along * a + across * b + glm::vec3(0, 1.6f, 0), 0.02f, c, Material::Plain, 8);
    for (float y : {0.4f, 1.3f}) {
        for (float b : {0.0f, W})
            cylinderAlong(mb, lo + across * b + glm::vec3(0, y, 0), lo + along * L + across * b + glm::vec3(0, y, 0), 0.018f, c, Material::Plain, 8);
        for (float a : {0.0f, L})
            cylinderAlong(mb, lo + along * a + glm::vec3(0, y, 0), lo + along * a + across * W + glm::vec3(0, y, 0), 0.018f, c, Material::Plain, 8);
        for (float a = 0.25f; a < L; a += 0.25f) // a few straps left of the spring
            if (int(a * 8.0f) % 3 != 1)
                cylinderAlong(mb, lo + along * a + glm::vec3(0, y, 0), lo + along * a + across * W + glm::vec3(0, y - 0.04f, 0), 0.004f, c * 0.8f,
                              Material::Plain, 3);
    }
}

// The explorers' battery lantern: a squat plastic body, a frosted globe round the bulb (the bulb is
// the lamp's own glow), a wire bail.
void campLantern(MeshBuilder& mb, glm::vec3 foot, const glm::vec3& body)
{
    mb.loft({{foot, 0.065f, 0.065f, body}, {foot + glm::vec3(0, 0.07f, 0), 0.06f, 0.06f, body}, {foot + glm::vec3(0, 0.075f, 0), 0.045f, 0.045f, body * 0.8f}},
            {1, 0, 0}, {0, 0, -1}, 20, Material::Plain, true, true);
    mb.loft({{foot + glm::vec3(0, 0.075f, 0), 0.042f, 0.042f, {1.6f, 1.45f, 1.2f}}, {foot + glm::vec3(0, 0.15f, 0), 0.046f, 0.046f, {1.6f, 1.45f, 1.2f}},
             {foot + glm::vec3(0, 0.2f, 0), 0.03f, 0.03f, {1.5f, 1.35f, 1.1f}}},
            {1, 0, 0}, {0, 0, -1}, 20, Material::Emissive, false, false);
    mb.cylinder(foot + glm::vec3(0, 0.2f, 0), 0.05f, 0.02f, body, Material::Plain, 20);
    cylinderAlong(mb, foot + glm::vec3(-0.05f, 0.22f, 0), foot + glm::vec3(0, 0.29f, 0), 0.004f, kSteel, Material::Plain, 4);
    cylinderAlong(mb, foot + glm::vec3(0, 0.29f, 0), foot + glm::vec3(0.05f, 0.22f, 0), 0.004f, kSteel, Material::Plain, 4);
}

// Ground height under a local point (local y).
float groundLocal(const World& w, const Site& s, glm::vec3 local)
{
    const glm::vec3 p = s.toWorld({local.x, 0.0f, local.z});
    return groundAt(w, {p.x, p.z}) - s.origin.y;
}

Site makeBattery(const World& w, glm::vec3 origin, int turn)
{
    using namespace kb;
    (void)w;
    Site s;
    s.kind = SiteKind::Battery;
    s.id = 0xBA77E5ull;
    s.name = "the Kestrel Point battery";
    s.origin = origin;
    s.turn = turn;
    s.floor = F;
    s.paved = true; // (its floors and treads lie flat below the street: keep them solid, as the city's cellars)
    s.rooms.push_back({bx(-kIn, 0.0f, kInZ0, kIn, 2.5f, kInZ1), "the headhouse"});                 // 0
    s.rooms.push_back({bx(-kIn, F, kInZ0, kIn, 0.0f, kInZ1), "the crew stair"});                    // 1
    s.rooms.push_back({bx(-1.6f, F, kHallZ1, -0.3f, F + 2.4f, kInZ0), "the passage"});              // 2
    s.rooms.push_back({bx(-kHallX, F, kHallZ0, kHallX, F + kHallH, kHallZ1), "the magazine"});      // 3
    s.rooms.push_back({bx(kElevX0, F + kHallH, kElevA0, kElevX1, 0.0f, kElevA1), "the elevator shaft"}); // 4
    s.rooms.push_back({bx(kElevX0, F + kHallH, kElevB0, kElevX1, 0.0f, kElevB1), "the second elevator"}); // 5
    s.rooms.push_back({bx(kRoomX0, F, -14.0f, kRoomX1, F + 2.6f, -6.0f), "the ready room"});         // 6
    s.rooms.push_back({bx(kRoomX0, F, -28.0f, kRoomX1, F + 2.8f, -17.0f), "the pump room"});         // 7

    // The ground opened for the headhouse, the apron and its two elevator pits.
    s.cuts.push_back(bx(-kHouseX, 0, 0.0f, kHouseX, 0, kHouseZ1));
    s.cuts.push_back(bx(-kApronX, 0, kApronZ0, kApronX, 0, kApronZ1));

    // The headhouse door: steel, rust through the paint, still swings.
    Door top;
    top.kind = DoorKind::Hinged;
    top.hinge = {-0.5f, 0.0f, 0.0f};
    top.across = {1.0f, 0.0f, 0.0f};
    top.up = {0.0f, 2.1f, 0.0f};
    top.inward = {0.0f, 0.0f, 1.0f};
    top.thickness = 0.06f;
    top.openAngle = 1.6f; // out onto the apron
    top.speed = 0.9f;
    top.handle = {0.3f, 0.0f, -0.15f};
    top.colour = glm::mix(kOldPaint, kRust, 0.55f);
    top.startsOpen = true; // the kids left it open
    s.doors.push_back(top);

    // Light: the day down the jammed elevator; the explorers' lanterns by the stair and in the
    // ready room. Nothing else has worked since 1974.
    Lamp day;
    day.kind = LightKind::Daylight;
    day.radius = 14.0f;
    day.room = 4;
    for (float z : {kElevA0 + 1.6f, (kElevA0 + kElevA1) * 0.5f, kElevA1 - 1.6f}) { // a sheet of light, not a cone: three along the opening
        day.at = {(kElevX0 + kElevX1) * 0.5f, F + kHallH - 0.3f, z};
        s.lamps.push_back(day);
    }
    Lamp camp;
    camp.kind = LightKind::Bulb;
    camp.radius = 5.5f;
    camp.room = 3;
    camp.at = {-5.6f, F + 0.62f + 0.14f, -6.1f};
    s.lamps.push_back(camp);
    // Their work lamp on its tripod, aimed down the hall: the one real light in the place.
    Lamp work;
    work.kind = LightKind::Bulb;
    work.at = {-2.2f, F + 1.62f, -8.2f};
    work.radius = 16.0f;
    work.room = 3;
    work.shaded = true;
    s.lamps.push_back(work);
    // A trail of their lanterns down the stair: on the half landing and at the foot.
    camp.radius = 4.0f;
    camp.room = 1;
    camp.at = {1.25f, kMid + 0.14f, 7.25f};
    s.lamps.push_back(camp);
    camp.room = 2;
    camp.at = {-1.35f, F + 0.14f, -0.6f};
    s.lamps.push_back(camp);
    camp.room = 7; // one left on the diesel, nearly flat
    camp.radius = 4.5f;
    camp.at = {-12.0f, F + 1.1f + 0.14f, -18.7f};
    s.lamps.push_back(camp);
    camp.room = 6;
    camp.at = {-11.9f, F + 0.75f + 0.14f, -10.6f};
    s.lamps.push_back(camp);
    // Whatever the kids missed: an ammunition can in the pump room's sump pit, a roll of old notes in it.
    s.loot.push_back({"strap_20", {-12.6f, F + 0.18f, -26.9f}, 0.3f});
    finishSite(s);
    return s;
}

// The battery's place: a stretch of the lakefront park, off the beach and the parkway, flat enough
// for the apron, high enough to dig seven metres into.
struct Spot {
    bool found = false;
    glm::vec3 origin{0.0f};
    int turn = 0;
};

Spot findBattery(const World& w)
{
    Spot out;
    if (w.springfield() || w.settings().town != Town::ShyTown || (w.settings().year != 0 && w.settings().year < 1958))
        return out;
    const int n = w.settings().chunksPerSide * w.settings().blocksPerChunk;
    const bool dump = std::getenv("UG_BATTERY_DUMP") != nullptr;
    // South along the lakefront from downtown, past the harbour: the nearest fit to the mark.
    const glm::vec2 target{1250.0f, -2250.0f};
    float best = 1e30f;
    for (int bz = 1; bz < n - 1; ++bz)
        for (int bxk = 1; bxk < n - 1; ++bxk) {
            if (w.blockKind(bxk, bz) != BlockKind::Shore)
                continue;
            const BlockPlan plan = w.planBlock(bxk, bz);
            const glm::vec2 mid{(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f};
            const float d = glm::length(mid - target);
            if (d > best)
                continue;
            for (int turn = 0; turn < 4; ++turn)
                for (float ox : {-12.0f, 0.0f, 12.0f})
                    for (float oz : {-12.0f, 0.0f, 12.0f}) {
                        Site probe;
                        probe.turn = turn;
                        const glm::vec2 at = mid + glm::vec2(ox, oz);
                        probe.origin = {at.x, groundAt(w, at), at.y};
                        if (probe.origin.y < -0.15f) // (the park lies at street level; not on the sand)
                            continue;
                        bool ok = true;
                        // Everything from the fence in: off the beach and the parkway, level within 0.35 m.
                        for (float x = -kb::kFenceX; x <= kb::kFenceX + 0.01f && ok; x += 2.5f)
                            for (float z = kb::kFenceZ0; z <= kb::kFenceZ1 + 0.01f && ok; z += 2.5f) {
                                const glm::vec3 p = probe.toWorld({x, 0.0f, z});
                                const glm::vec2 q{p.x, p.z};
                                if (w.blockKind(w.blockX(q.x), w.blockZ(q.y)) != BlockKind::Shore || w.island().shoreDistance(q) < 30.0f ||
                                    w.roads().onCorridor(q, 6.0f) || std::abs(groundAt(w, q) - probe.origin.y) > 0.35f)
                                    ok = false;
                            }
                        if (!ok)
                            continue;
                        if (dump)
                            std::printf("    battery fits at %.1f %.1f %.1f turn %d (%.0f m from the mark)\n", double(probe.origin.x),
                                        double(probe.origin.y), double(probe.origin.z), turn, double(d));
                        if (d < best) {
                            best = d;
                            out.found = true;
                            out.origin = probe.origin;
                            out.turn = turn;
                        }
                    }
        }
    return out;
}

} // namespace

std::vector<Site> makeBatterySites(const World& w)
{
    std::vector<Site> out;
    const Spot spot = findBattery(w);
    if (spot.found)
        out.push_back(makeBattery(w, spot.origin, spot.turn));
    return out;
}

void buildBattery(MeshBuilder& mb, const World& w, const Site& s, bool far)
{
    using namespace kb;
    const Surfaces& sf = surfaces();
    Random r(s.id);
    auto g = [&](float x, float z) { return groundLocal(w, s, {x, 0.0f, z}); };

    // ---- On top ----------------------------------------------------------------------------------
    // The apron: slabs poured in bays, cracked and heaved, moss in the joints, a skirt down into the
    // grass round its edge.
    {
        const float y = 0.12f; // (above 0.1: lower, a flat Plain face would be taken for road paint and not walked on)
        mb.texture = sf.concrete;
        for (float z = kApronZ0; z < kApronZ1 - 0.01f; z += 4.0f)
            for (float x = -kApronX; x < kApronX - 0.01f; x += 4.75f) {
                const float z1 = std::min(z + 4.0f, kApronZ1), x1 = std::min(x + 4.75f, kApronX);
                // (Leave the elevator pits.)
                std::vector<glm::vec4> holes{{kElevX0, kElevA0, kElevX1, kElevA1}, {kElevX0, kElevB0, kElevX1, kElevB1}};
                auto inHole = [&](float px, float pz) {
                    for (const glm::vec4& h : holes)
                        if (px > h.x - 0.01f && px < h.z + 0.01f && pz > h.y - 0.01f && pz < h.w + 0.01f)
                            return true;
                    return false;
                };
                const float tilt = r.range(-0.03f, 0.03f), shade = r.range(0.66f, 0.82f);
                // Cut each bay round the pits on a 0.4 m grid (the pits' edges fall on it).
                for (float zz = z; zz < z1 - 0.01f; zz += 0.4f)
                    for (float xx = x; xx < x1 - 0.01f; xx += 0.4f) {
                        const float xe = std::min(xx + 0.4f, x1), ze = std::min(zz + 0.4f, z1);
                        if (inHole((xx + xe) * 0.5f, (zz + ze) * 0.5f))
                            continue;
                        const float h0 = y + tilt * (xx - x) * 0.2f, h1 = y + tilt * (xe - x) * 0.2f;
                        faceQuad(mb, {xx, h0, zz}, {xe, h1, zz}, {xe, h1, ze}, {xx, h0, ze}, {0, 1, 0}, kRawConcrete * shade, Material::Plain);
                    }
            }
        mb.texture = -1;
        // The joints between bays, dark with moss and grass.
        for (float z = kApronZ0 + 4.0f; z < kApronZ1 - 0.1f; z += 4.0f)
            faceQuad(mb, {-kApronX, y + 0.003f, z - 0.04f}, {kApronX, y + 0.003f, z - 0.04f}, {kApronX, y + 0.003f, z + 0.04f}, {-kApronX, y + 0.003f, z + 0.04f},
                     {0, 1, 0}, {0.05f, 0.06f, 0.03f}, Material::Plain);
        for (float x = -kApronX + 4.75f; x < kApronX - 0.1f; x += 4.75f)
            faceQuad(mb, {x - 0.04f, y + 0.003f, kApronZ0}, {x + 0.04f, y + 0.003f, kApronZ0}, {x + 0.04f, y + 0.003f, kApronZ1}, {x - 0.04f, y + 0.003f, kApronZ1},
                     {0, 1, 0}, {0.05f, 0.06f, 0.03f}, Material::Plain);
        // Cracks wandering across, and patches of moss.
        for (int k = 0; k < 26; ++k) {
            glm::vec3 p{r.range(-kApronX, kApronX), y + 0.004f, r.range(kApronZ0, kApronZ1)};
            float a = r.range(0.0f, 2.0f * kPi);
            for (int i = 0; i < 6; ++i) {
                const glm::vec3 q = p + glm::vec3(std::cos(a), 0, std::sin(a)) * r.range(0.3f, 0.9f);
                const glm::vec3 side = glm::normalize(glm::cross(q - p, glm::vec3(0, 1, 0))) * 0.012f;
                faceQuad(mb, p - side, p + side, q + side, q - side, {0, 1, 0}, {0.06f, 0.06f, 0.055f}, Material::Plain);
                p = q;
                a += r.range(-0.7f, 0.7f);
            }
        }
        mb.texture = sf.grass; // moss in the hollows (textured: a plain colour shines like wet paint in low sun)
        for (int k = 0; k < 40; ++k)
            puddle(mb, {r.range(-kApronX + 0.5f, kApronX - 0.5f), y + 0.005f, r.range(kApronZ0 + 0.5f, kApronZ1 - 0.5f)}, r.range(0.2f, 0.7f),
                   r.range(0.15f, 0.5f), r.next(), glm::vec3(0.30f, 0.34f, 0.22f) * r.range(0.7f, 1.1f), Material::Plain); // moss
        mb.texture = -1;
        // The skirt: the slab's edge, down to the grass.
        auto skirt = [&](glm::vec3 a, glm::vec3 b, glm::vec3 n) {
            mb.texture = sf.concrete;
            faceQuad(mb, a + glm::vec3(0, y, 0), b + glm::vec3(0, y, 0), b + glm::vec3(0, g(b.x, b.z) - 0.4f, 0), a + glm::vec3(0, g(a.x, a.z) - 0.4f, 0), n,
                     kRawConcrete * 0.6f, Material::Plain);
            mb.texture = -1;
        };
        for (float x = -kApronX; x < kApronX - 0.01f; x += 2.0f) {
            skirt({x + 2.0f, 0, kApronZ0}, {x, 0, kApronZ0}, {0, 0, -1});
            skirt({x, 0, kApronZ1}, {x + 2.0f, 0, kApronZ1}, {0, 0, 1});
        }
        for (float z = kApronZ0; z < kApronZ1 - 0.01f; z += 2.0f) {
            const float z1 = std::min(z + 2.0f, kApronZ1);
            skirt({-kApronX, 0, z}, {-kApronX, 0, z1}, {-1, 0, 0});
            skirt({kApronX, 0, z1}, {kApronX, 0, z}, {1, 0, 0});
        }
        // The elevator pits' steel frames, and the doors: two leaves each, hinged along the long sides.
        // Elevator 1's west leaf stuck half open (its ram seized), the day falling down past it.
        for (const glm::vec2& e : {glm::vec2(kElevA0, kElevA1), glm::vec2(kElevB0, kElevB1)}) {
            for (float x : {kElevX0 - 0.15f, kElevX1})
                S(mb, x, -0.25f, e.x - 0.15f, x + 0.15f, y + 0.02f, e.y + 0.15f, kRust * 0.8f);
            for (float z : {e.x - 0.15f, e.y})
                S(mb, kElevX0, -0.25f, z, kElevX1, y + 0.02f, z + 0.15f, kRust * 0.8f);
        }
        auto leaf = [&](float hingeX, float dir, float z0, float z1, float angle) {
            // A plate 1.6 m across, 0.12 thick, ribbed underneath, painted once, rusted since. Built
            // out from its hinge along `dir` (+x or -x), then turned up about the hinge line (along z).
            const size_t first = mb.vertexCount();
            const float W = kElevMid - kElevX0;
            const float xa = dir > 0.0f ? 0.0f : -W, xb = dir > 0.0f ? W : 0.0f;
            mb.texture = sf.metal;
            solid(mb, {xa, -0.12f, z0}, {xb, 0.0f, z1}, glm::mix(kOldPaint, kRust, 0.6f));
            mb.texture = -1;
            for (float z = z0 + 0.6f; z < z1 - 0.3f; z += 1.2f)
                solid(mb, {xa + 0.05f, -0.3f, z - 0.05f}, {xb - 0.05f, -0.12f, z + 0.05f}, kRust * 0.6f);
            for (float z = z0 + 0.4f; z < z1; z += 0.8f) // the tread pattern's raised bars, worn
                solid(mb, {xa + 0.1f, 0.0f, z - 0.02f}, {xb - 0.1f, 0.012f, z + 0.02f}, kRust * 0.9f);
            const float a = angle * dir, c = std::cos(a), sn = std::sin(a);
            const glm::mat3 R(glm::vec3(c, sn, 0.0f), glm::vec3(-sn, c, 0.0f), glm::vec3(0, 0, 1));
            mb.transformFrom(first, R, {hingeX, y + 0.02f, 0.0f});
        };
        leaf(kElevX0, 1.0f, kElevA0, kElevA1, 1.15f); // jammed open (about 66 degrees)
        leaf(kElevX1, -1.0f, kElevA0, kElevA1, 0.0f);
        leaf(kElevX0, 1.0f, kElevB0, kElevB1, 0.0f);
        leaf(kElevX1, -1.0f, kElevB0, kElevB1, 0.0f);
        // The seized ram under the open leaf, and rust run down from its hinge pins.
        cylinderAlong(mb, {kElevX0 + 0.2f, -1.6f, (kElevA0 + kElevA1) * 0.5f}, {kElevX0 + 0.55f, y + 0.5f, (kElevA0 + kElevA1) * 0.5f}, 0.06f, kRust * 0.7f,
                      Material::Plain, 10);
        // A keep-off line beside each pit, half worn away.
        for (const glm::vec2& e : {glm::vec2(kElevA0, kElevA1), glm::vec2(kElevB0, kElevB1)})
            for (float z = e.x - 0.9f; z < e.y + 0.9f; z += 0.6f)
                if (r.chance(0.7f))
                    faceQuad(mb, {kElevX0 - 0.95f, y + 0.005f, z}, {kElevX0 - 0.85f, y + 0.005f, z}, {kElevX0 - 0.85f, y + 0.005f, z + 0.35f},
                             {kElevX0 - 0.95f, y + 0.005f, z + 0.35f}, {0, 1, 0}, glm::vec3(0.62f, 0.56f, 0.24f) * r.range(0.5f, 0.9f), Material::Plain);
    }
    // The headhouse: poured concrete, a flat roof, a vent hood, the steel door.
    {
        mb.texture = sf.concreteWall;
        const glm::vec3 wall = kRawConcrete * 0.7f;
        S(mb, -kHouseX, 0.0f, kHouseZ1 - 0.25f, kHouseX, 2.7f, kHouseZ1, wall);
        S(mb, -kHouseX, 0.0f, 0.0f, -kIn, 2.7f, kHouseZ1, wall);
        S(mb, kIn, 0.0f, 0.0f, kHouseX, 2.7f, kHouseZ1, wall);
        S(mb, -kIn, 0.0f, 0.0f, -0.55f, 2.7f, kInZ0, wall);
        S(mb, 0.55f, 0.0f, 0.0f, kIn, 2.7f, kInZ0, wall);
        S(mb, -0.55f, 2.15f, 0.0f, 0.55f, 2.7f, kInZ0, wall);
        S(mb, -kHouseX - 0.1f, 2.7f, -0.1f, kHouseX + 0.1f, 2.95f, kHouseZ1 + 0.1f, wall * 0.9f); // the roof slab
        // Down to the ground all round (the ground's not quite level).
        for (float x : {-kHouseX, kHouseX - 0.01f})
            S(mb, x, std::min({g(x, 0.0f), g(x, kHouseZ1), 0.0f}) - 0.4f, 0.0f, x + 0.01f, 0.0f, kHouseZ1, wall * 0.8f);
        S(mb, -kHouseX, std::min(g(0.0f, kHouseZ1), 0.0f) - 0.4f, kHouseZ1 - 0.01f, kHouseX, 0.0f, kHouseZ1, wall * 0.8f);
        mb.texture = -1;
        S(mb, -0.8f, 2.95f, 5.2f, 0.4f, 3.5f, 6.4f, kRust * 0.8f); // the vent hood
        S(mb, -0.9f, 3.45f, 5.1f, 0.5f, 3.55f, 6.5f, kRust * 0.65f);
        S(mb, -0.6f, 0.0f, -0.05f, -0.55f, 2.15f, 0.0f, kRust * 0.7f); // the door frame
        S(mb, 0.55f, 0.0f, -0.05f, 0.6f, 2.15f, 0.0f, kRust * 0.7f);
        S(mb, -0.6f, 2.15f, -0.05f, 0.6f, 2.2f, 0.0f, kRust * 0.7f);
        // (No run-off streaks out here: in the sun the plain colour reads as a glossy black.)
        // What's written on it: the army's stencil, and everyone since.
        paint(mb, {-1.25f, 1.55f, -0.002f}, {0, 0, -1}, "RESTRICTED", 0.11f, {0.80f, 0.78f, 0.70f});
        paint(mb, {-1.25f, 1.36f, -0.002f}, {0, 0, -1}, "AREA", 0.11f, {0.80f, 0.78f, 0.70f});
        paint(mb, {1.25f, 1.4f, -0.002f}, {0, 0, -1}, "NOBODY", 0.16f, {0.75f, 0.12f, 0.10f}, redline::neon::Lettering::Script);
        paint(mb, {1.25f, 1.15f, -0.002f}, {0, 0, -1}, "HOME", 0.16f, {0.75f, 0.12f, 0.10f}, redline::neon::Lettering::Script);
        paint(mb, {-kHouseX - 0.002f, 1.2f, 3.9f}, {-1, 0, 0}, "KESTREL 59-74", 0.2f, {0.82f, 0.82f, 0.86f});
        paint(mb, {kHouseX + 0.002f, 1.0f, 3.9f}, {1, 0, 0}, "J + M", 0.22f, {0.20f, 0.36f, 0.72f}, redline::neon::Lettering::Script);
    }
    // What's left of the fence: concrete-footed posts, leaning; three strands of barbed wire,
    // cut and curled back where people get in.
    {
        std::vector<glm::vec3> line;
        for (float x = -kFenceX; x < kFenceX; x += 3.0f)
            line.push_back({x, 0.0f, kFenceZ0});
        for (float z = kFenceZ0; z < kFenceZ1; z += 3.0f)
            line.push_back({kFenceX, 0.0f, z});
        for (float x = kFenceX; x > -kFenceX; x -= 3.0f)
            line.push_back({x, 0.0f, kFenceZ1});
        for (float z = kFenceZ1; z > kFenceZ0; z -= 3.0f)
            line.push_back({-kFenceX, 0.0f, z});
        std::vector<glm::vec3> tops;
        for (const glm::vec3& p : line) {
            const float base = g(p.x, p.z);
            const glm::vec3 lean{r.range(-0.12f, 0.12f), 0.0f, r.range(-0.12f, 0.12f)};
            const glm::vec3 foot = p + glm::vec3(0, base, 0);
            const glm::vec3 top = foot + glm::vec3(0, 2.1f, 0) + lean;
            mb.cylinder(foot - glm::vec3(0, 0.1f, 0), 0.12f, 0.16f, kRawConcrete * 0.6f, Material::Plain, 10);
            cylinderAlong(mb, foot, top, 0.035f, kSteel * 0.55f, Material::Plain, 8);
            tops.push_back(top);
        }
        for (size_t i = 0; i < tops.size(); ++i) {
            const glm::vec3 a = tops[i], b = tops[(i + 1) % tops.size()];
            if (i % 7 == 3)
                continue; // a gap: the wire cut and pulled back
            for (float h : {0.0f, -0.35f, -0.7f})
                cylinderAlong(mb, a + glm::vec3(0, h, 0), b + glm::vec3(0, h - 0.08f, 0), 0.004f, kSteel * 0.45f, Material::Plain, 3);
        }
        // A sign on the post by the gap.
        if (tops.size() > 4) {
            const glm::vec3 t = tops[3] - glm::vec3(0, 0.6f, 0);
            S(mb, t.x - 0.35f, t.y - 0.25f, t.z - 0.04f, t.x + 0.35f, t.y + 0.25f, t.z - 0.02f, {0.62f, 0.60f, 0.54f});
            paint(mb, {t.x, t.y + 0.06f, t.z - 0.045f}, {0, 0, -1}, "KEEP OUT", 0.09f, {0.62f, 0.10f, 0.08f});
            paint(mb, {t.x, t.y - 0.1f, t.z - 0.045f}, {0, 0, -1}, "NO TRESPASSING", 0.06f, {0.12f, 0.12f, 0.12f});
        }
    }
    if (far)
        return;

    // ---- Below -----------------------------------------------------------------------------------
    Paint stair;
    stair.wallLow = kDamp * 0.55f;
    stair.wallHigh = kRawConcrete * 0.62f;
    stair.floor = kRawConcrete * 0.5f;
    stair.ceiling = kRawConcrete * 0.55f;
    stair.dado = 1.1f;
    stair.wallTex = sf.concreteWall;
    stair.floorTex = sf.concrete;
    // The headhouse's inside (its walls are the solids above; this is the floor over the lower flight).
    mb.texture = sf.concrete;
    S(mb, -kIn, -0.25f, kInZ0, kIn, 0.0f, kTopLanding, kRawConcrete * 0.5f);
    S(mb, -kIn, -0.25f, kTopLanding, -0.1f, 0.0f, kInZ1, kRawConcrete * 0.5f);
    mb.texture = -1;
    S(mb, -kIn, 2.45f, kInZ0, kIn, 2.7f, kInZ1, kRawConcrete * 0.45f); // its ceiling
    for (float z = kTopLanding; z < kInZ1; z += 1.6f) // the railing over the upper flight
        cylinderAlong(mb, {-0.05f, 0.0f, z}, {-0.05f, 1.0f, z}, 0.02f, kRust * 0.7f, Material::Plain, 6);
    cylinderAlong(mb, {-0.05f, 1.0f, kTopLanding}, {-0.05f, 1.0f, kInZ1 - 0.05f}, 0.024f, kRust * 0.7f, Material::Plain, 8);
    // The stair shaft and its two flights, a wall between.
    shell(mb, s.rooms[1].box, {bx(-1.5f, F, kInZ0 - 0.1f, -0.4f, F + 2.15f, kInZ0 + 0.1f)}, stair, false, 1u << 3);
    flight(mb, 0.1f, kIn, kTopLanding, 0.0f, 1.0f, kTreads, kRiser, kTread, 0.25f, kRawConcrete * 0.5f, sf.concrete);
    mb.texture = sf.concrete;
    S(mb, -kIn, kMid - 0.25f, kFlightEnd, kIn, kMid, kInZ1, kRawConcrete * 0.5f); // the half landing
    mb.texture = -1;
    flight(mb, -kIn, -0.1f, kFlightEnd, kMid, -1.0f, kTreads, kRiser, kTread, 0.25f, kRawConcrete * 0.5f, sf.concrete);
    mb.texture = sf.concreteWall;
    S(mb, -0.1f, F, kTopLanding, 0.1f, -0.25f, kFlightEnd, kRawConcrete * 0.55f);
    mb.texture = -1;
    for (const glm::vec3& h : {glm::vec3(kIn - 0.05f, -1.0f, 3.5f), glm::vec3(-kIn + 0.05f, kMid - 1.0f, 3.5f)}) // the handrails
        cylinderAlong(mb, h + glm::vec3(0, 0.95f, -2.3f * (h.x > 0 ? 1.0f : -1.0f)), h + glm::vec3(0, -0.15f, 2.3f * (h.x > 0 ? 1.0f : -1.0f)), 0.022f,
                      kRust * 0.7f, Material::Plain, 8);
    streaks(mb, {kIn - 0.003f, -0.4f, 4.4f}, {-1, 0, 0}, 1.2f, 2.6f, kRust * 0.8f, r.next());
    streaks(mb, {-kIn + 0.003f, kMid - 0.3f, 2.4f}, {1, 0, 0}, 1.6f, 2.4f, glm::vec3(0.40f, 0.40f, 0.37f), r.next()); // lime
    paint(mb, {-kIn + 0.004f, kMid - 1.6f, 3.3f}, {1, 0, 0}, "TURN BACK", 0.18f, {0.70f, 0.70f, 0.72f});
    paint(mb, {kIn - 0.004f, -1.9f, 3.8f}, {-1, 0, 0}, "DOWN HERE", 0.14f, {0.85f, 0.70f, 0.10f});
    puddle(mb, {-0.9f, F + 0.003f, 0.7f}, 0.6f, 0.35f, r.next());
    campLantern(mb, {1.25f, kMid, 7.25f}, {0.12f, 0.12f, 0.13f});
    campLantern(mb, {-1.35f, F, -0.6f}, {0.10f, 0.28f, 0.14f});

    // The passage under the apron to the magazine's door.
    Paint passage = stair;
    shell(mb, s.rooms[2].box, {}, passage, false, (1u << 4) | (1u << 5));
    for (float z = kHallZ1 + 0.6f; z < kInZ0; z += 1.4f) // conduit on hangers along the ceiling
        cylinderAlong(mb, {-0.5f, F + 2.25f, z}, {-0.5f, F + 2.4f, z}, 0.008f, kRust * 0.6f, Material::Plain, 4);
    cylinderAlong(mb, {-0.5f, F + 2.25f, kHallZ1}, {-0.5f, F + 2.25f, kInZ0}, 0.025f, kRust * 0.75f, Material::Plain, 8);
    puddle(mb, {-0.95f, F + 0.003f, -2.2f}, 0.5f, 0.9f, r.next());

    // The magazine.
    Paint hall = stair;
    hall.wallLow = kDamp * 0.5f;
    hall.wallHigh = kRawConcrete * 0.58f;
    hall.dado = 1.4f;
    const float top = F + kHallH;
    std::vector<Box> holes{bx(-1.6f, F, kHallZ1 - 0.05f, -0.3f, F + 2.4f, kHallZ1 + 0.05f),
                           bx(kElevX0, top - 0.05f, kElevA0, kElevX1, top + 0.05f, kElevA1),
                           bx(kElevX0, top - 0.05f, kElevB0, kElevX1, top + 0.05f, kElevB1),
                           bx(-kHallX - 0.05f, F, -9.6f, -kHallX + 0.05f, F + 2.15f, -8.5f),
                           bx(-kHallX - 0.05f, F, -21.0f, -kHallX + 0.05f, F + 2.15f, -19.9f)};
    shell(mb, s.rooms[3].box, holes, hall);
    for (const Box& o : {bx(kRoomX1, F, -9.6f, -kHallX, F + 2.15f, -8.5f), bx(kRoomX1, F, -21.0f, -kHallX, F + 2.15f, -19.9f)})
        reveal(mb, o, kRawConcrete * 0.5f, sf.concreteWall);
    // The roof's beams, spanning the hall every 3 m (but not across the shafts).
    for (float z = kHallZ0 + 1.0f; z < kHallZ1; z += 3.0f) {
        const bool shaft = (z > kElevA0 - 0.3f && z < kElevA1 + 0.3f) || (z > kElevB0 - 0.3f && z < kElevB1 + 0.3f);
        const glm::vec3 c = glm::mix(kSteel, kRust, 0.6f) * 0.7f;
        if (shaft) {
            S(mb, -kHallX, top - 0.5f, z - 0.15f, kElevX0, top, z + 0.15f, c);
            S(mb, kElevX1, top - 0.5f, z - 0.15f, kHallX, top, z + 0.15f, c);
        } else {
            S(mb, -kHallX, top - 0.5f, z - 0.15f, kHallX, top, z + 0.15f, c);
        }
    }
    // The shafts: concrete up to the doors; elevator 2's shut, its leaves' undersides overhead.
    Paint shaftP = stair;
    shaftP.wallLow = shaftP.wallHigh = kRawConcrete * 0.55f;
    shell(mb, s.rooms[4].box, {}, shaftP, false, (1u << 2) | (1u << 3));
    shell(mb, s.rooms[5].box, {}, shaftP, false, (1u << 2) | (1u << 3));
    streaks(mb, {kElevX0 + 0.003f, -0.1f, (kElevA0 + kElevA1) * 0.5f}, {1, 0, 0}, 5.0f, 4.5f, kRust * 0.75f, r.next());
    streaks(mb, {kElevX1 - 0.003f, -0.1f, (kElevB0 + kElevB1) * 0.5f}, {-1, 0, 0}, 5.0f, 3.5f, kRust * 0.75f, r.next());
    // The elevator platforms, down, flush with the floor; the rails along the hall and across to
    // the storage line on the west side.
    for (const glm::vec2& e : {glm::vec2(kElevA0, kElevA1), glm::vec2(kElevB0, kElevB1)}) {
        mb.texture = sf.metal;
        S(mb, kElevX0, F, e.x, kElevX1, F + 0.02f, e.y, glm::mix(kOldPaint, kRust, 0.55f) * 0.8f);
        mb.texture = -1;
        for (float z = e.x; z < e.y; z += 0.5f) { // the yellow and black at its edge, scuffed
            const glm::vec3 c = int((z - e.x) * 2.0f) % 2 ? glm::vec3(0.06f) : glm::vec3(0.55f, 0.46f, 0.12f);
            for (float x : {kElevX0, kElevX1 - 0.12f})
                S(mb, x, F + 0.02f, z, x + 0.12f, F + 0.024f, z + 0.5f, c * r.range(0.6f, 1.0f));
        }
    }
    auto rails = [&](glm::vec3 a, glm::vec3 b, float gauge) {
        const glm::vec3 d = glm::normalize(b - a), side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d)) * (gauge * 0.5f);
        for (float sgn : {-1.0f, 1.0f}) {
            const glm::vec3 p = a + side * sgn, q = b + side * sgn;
            const glm::vec3 w = glm::normalize(glm::cross(glm::vec3(0, 1, 0), d)) * 0.035f;
            solid(mb, glm::min(p - w, q + w) + glm::vec3(0, 0.0f, 0), glm::max(p - w, q + w) + glm::vec3(0, 0.05f, 0), kRust * 0.55f);
        }
    };
    rails({kElevMid, F + 0.02f, kHallZ0 + 0.5f}, {kElevMid, F + 0.02f, kHallZ1 - 0.5f}, 1.2f);
    rails({-4.0f, F, kHallZ0 + 0.5f}, {-4.0f, F, kHallZ1 - 1.5f}, 1.2f);
    for (float z : {(kElevA0 + kElevA1) * 0.5f, (kElevB0 + kElevB1) * 0.5f})
        rails({-3.3f, F, z}, {kElevX0 - 0.1f, F, z}, 1.2f);
    // The cradles: three on the storage line, one by elevator 1, one knocked off onto its side.
    cradle(mb, {-4.0f, F + 0.05f, -28.0f}, false, r.next());
    cradle(mb, {-4.0f, F + 0.05f, -16.5f}, false, r.next());
    cradle(mb, {-4.0f, F + 0.05f, -8.0f}, false, r.next());
    cradle(mb, {kElevMid, F + 0.07f, -17.0f}, false, r.next());
    cradle(mb, {-6.2f, F, -22.4f}, true, r.next());
    // The tug that hauled them: a low box on four solid tyres, a seat, a steering column.
    {
        const glm::vec3 t{5.9f, F, -5.6f};
        const glm::vec3 body = glm::mix(glm::vec3(0.45f, 0.38f, 0.12f), kRust, 0.5f) * 0.7f;
        mb.texture = sf.metal;
        S(mb, t.x - 0.6f, t.y + 0.3f, t.z - 1.2f, t.x + 0.6f, t.y + 0.85f, t.z + 1.2f, body);
        S(mb, t.x - 0.5f, t.y + 0.85f, t.z + 0.2f, t.x + 0.5f, t.y + 1.2f, t.z + 1.1f, body * 0.85f); // the engine cover
        mb.texture = -1;
        S(mb, t.x - 0.25f, t.y + 0.85f, t.z - 0.9f, t.x + 0.25f, t.y + 0.95f, t.z - 0.45f, {0.10f, 0.09f, 0.08f}); // the seat
        cylinderAlong(mb, {t.x, t.y + 0.85f, t.z - 0.1f}, {t.x, t.y + 1.35f, t.z - 0.35f}, 0.025f, kSteel * 0.5f, Material::Plain, 8);
        cylinderAlong(mb, {t.x - 0.17f, t.y + 1.36f, t.z - 0.36f}, {t.x + 0.17f, t.y + 1.36f, t.z - 0.36f}, 0.018f, {0.08f, 0.08f, 0.08f}, Material::Plain, 8);
        for (float x : {-0.66f, 0.66f})
            for (float z : {-0.8f, 0.8f}) {
                cylinderAlong(mb, {t.x + x - 0.1f, t.y + 0.3f, t.z + z}, {t.x + x + 0.1f, t.y + 0.3f, t.z + z}, 0.3f, {0.07f, 0.07f, 0.07f}, Material::Plain, 20);
                cylinderAlong(mb, {t.x + x - 0.11f, t.y + 0.3f, t.z + z}, {t.x + x + 0.11f, t.y + 0.3f, t.z + z}, 0.14f, kRust * 0.6f, Material::Plain, 12);
            }
        paint(mb, {t.x + 0.602f, t.y + 0.55f, t.z}, {1, 0, 0}, "M-4", 0.1f, {0.75f, 0.72f, 0.62f});
    }
    // Water standing where the floor sank, the drips that feed it, rust down the walls.
    puddle(mb, {0.5f, F + 0.004f, -20.5f}, 3.4f, 2.6f, r.next());
    puddle(mb, {-5.5f, F + 0.004f, -29.0f}, 2.0f, 2.2f, r.next());
    puddle(mb, {6.0f, F + 0.004f, -26.5f}, 1.4f, 3.0f, r.next());
    puddle(mb, {kElevMid, F + 0.025f, (kElevA0 + kElevA1) * 0.5f}, 1.2f, 2.8f, r.next()); // rain down the open shaft
    for (int k = 0; k < 12; ++k) {
        const bool west = k % 2 == 0;
        const float z = r.range(kHallZ0 + 1.0f, kHallZ1 - 1.0f);
        streaks(mb, {west ? -kHallX + 0.003f : kHallX - 0.003f, top - 0.55f, z}, {west ? 1.0f : -1.0f, 0, 0}, 1.4f, 3.6f,
                k % 3 == 0 ? glm::vec3(0.40f, 0.40f, 0.37f) : kRust * 0.75f, r.next());
    }
    for (int k = 0; k < 5; ++k)
        streaks(mb, {r.range(-6.0f, 6.0f), top - 0.4f, kHallZ0 + 0.003f}, {0, 0, 1}, 1.2f, 3.0f, kRust * 0.7f, r.next());
    // A fallen run of conduit and its light fittings, hanging off one hanger; the rest on the floor.
    cylinderAlong(mb, {-2.0f, top - 0.6f, -12.0f}, {-1.4f, F + 0.06f, -18.0f}, 0.03f, kRust * 0.6f, Material::Plain, 8);
    S(mb, -1.75f, F, -16.4f, -1.25f, F + 0.12f, -15.1f, kSteel * 0.6f);
    for (int k = 0; k < 9; ++k) { // chunks of spalled concrete
        const glm::vec3 p{r.range(-7.0f, 7.0f), F, r.range(kHallZ0 + 1.0f, kHallZ1 - 1.0f)};
        const float sz = r.range(0.08f, 0.25f);
        mb.texture = sf.concrete;
        solid(mb, p + glm::vec3(-sz, 0.0f, -sz * 0.7f), p + glm::vec3(sz, sz * 0.6f, sz * 0.7f), kRawConcrete * 0.5f);
        mb.texture = -1;
    }
    // The army's stencils, and the visitors' words.
    paint(mb, {0.0f, F + 3.4f, kHallZ0 + 0.004f}, {0, 0, 1}, "MAGAZINE", 0.32f, {0.78f, 0.76f, 0.68f});
    paint(mb, {kHallX - 0.004f, F + 2.6f, (kElevA0 + kElevA1) * 0.5f}, {-1, 0, 0}, "ELEVATOR 1", 0.22f, {0.78f, 0.76f, 0.68f});
    paint(mb, {kHallX - 0.004f, F + 2.6f, (kElevB0 + kElevB1) * 0.5f}, {-1, 0, 0}, "ELEVATOR 2", 0.22f, {0.78f, 0.76f, 0.68f});
    paint(mb, {kHallX - 0.004f, F + 1.9f, -10.0f}, {-1, 0, 0}, "NO SMOKING WITHIN 50 FT", 0.12f, {0.70f, 0.18f, 0.12f});
    paint(mb, {-kHallX + 0.004f, F + 1.7f, -14.0f}, {1, 0, 0}, "WE WERE HERE", 0.3f, {0.20f, 0.55f, 0.75f}, redline::neon::Lettering::Script);
    paint(mb, {-kHallX + 0.004f, F + 1.3f, -27.0f}, {1, 0, 0}, "DON'T DRINK THE WATER", 0.18f, {0.85f, 0.85f, 0.85f});
    paint(mb, {3.0f, F + 1.5f, kHallZ1 - 0.004f}, {0, 0, -1}, "IT'S ALL GONE", 0.24f, {0.78f, 0.12f, 0.12f});
    paint(mb, {5.5f, F + 2.2f, kHallZ0 + 0.004f}, {0, 0, 1}, "R + T 09", 0.26f, {0.88f, 0.70f, 0.10f}, redline::neon::Lettering::Script);
    // The magazine's door: a steel blast door, seized half open on the passage.
    {
        const size_t first = mb.vertexCount();
        mb.texture = sf.metal;
        solid(mb, {0.0f, 0.0f, -0.1f}, {1.3f, 2.4f, 0.1f}, glm::mix(kOldPaint, kRust, 0.5f) * 0.8f);
        mb.texture = -1;
        for (float y : {0.3f, 1.2f, 2.1f})
            solid(mb, {-0.06f, y - 0.12f, -0.14f}, {0.1f, y + 0.12f, 0.14f}, kRust * 0.6f); // the hinges
        solid(mb, {1.05f, 1.05f, 0.1f}, {1.2f, 1.25f, 0.2f}, kSteel * 0.5f);
        const float a = -1.05f; // swung back into the hall, stuck there
        const glm::mat3 R(glm::vec3(std::cos(a), 0, std::sin(a)), glm::vec3(0, 1, 0), glm::vec3(-std::sin(a), 0, std::cos(a)));
        mb.transformFrom(first, R, {-1.6f, F, kHallZ1 - 0.12f});
    }
    // The kids' camp by the door: a mattress, a sleeping bag, a crate for a table, a lantern, cans.
    {
        const glm::vec3 c{-5.6f, F, -6.6f};
        S(mb, c.x - 1.0f, F, c.z - 0.5f, c.x + 0.95f, F + 0.16f, c.z + 0.45f, {0.42f, 0.38f, 0.30f}); // the mattress
        S(mb, c.x - 0.9f, F + 0.16f, c.z - 0.35f, c.x + 0.6f, F + 0.24f, c.z + 0.3f, {0.12f, 0.20f, 0.30f}); // the bag
        mb.texture = sf.wood;
        S(mb, c.x - 0.25f, F, c.z + 0.6f, c.x + 0.25f, F + 0.62f, c.z + 1.0f, kWood * 0.7f); // the crate
        mb.texture = -1;
        campLantern(mb, {c.x, F + 0.62f, c.z + 0.5f}, {0.10f, 0.28f, 0.14f});
        for (int k = 0; k < 6; ++k) {
            const glm::vec3 p{c.x + r.range(-1.2f, 1.2f), F, c.z + r.range(0.6f, 1.6f)};
            if (r.chance(0.5f))
                mb.cylinder(p, 0.033f, 0.12f, glm::vec3(0.5f, 0.12f, 0.1f) * r.range(0.6f, 1.2f), Material::Plain, 12);
            else
                cylinderAlong(mb, p + glm::vec3(0, 0.033f, 0), p + glm::vec3(0.1f, 0.033f, 0.04f), 0.033f, glm::vec3(0.6f, 0.6f, 0.62f), Material::Plain, 12);
        }
        puddle(mb, {c.x + 0.5f, F + 0.004f, c.z + 1.3f}, 0.3f, 0.25f, r.next(), {0.06f, 0.05f, 0.04f}); // wax and soot where candles stood
    }

    // The work lamp: a tripod of thin legs, a square LED head tipped down the hall, its battery
    // pack on the floor and the lead between.
    {
        const glm::vec3 head{-2.2f, F + 1.7f, -8.2f};
        for (int k = 0; k < 3; ++k) {
            const float a = 2.0f * kPi * float(k) / 3.0f + 0.4f;
            cylinderAlong(mb, head - glm::vec3(0, 0.12f, 0), glm::vec3(head.x + std::cos(a) * 0.55f, F, head.z + std::sin(a) * 0.55f), 0.012f,
                          {0.10f, 0.10f, 0.10f}, Material::Plain, 6);
        }
        cylinderAlong(mb, head - glm::vec3(0, 0.12f, 0), head, 0.016f, {0.1f, 0.1f, 0.1f}, Material::Plain, 8);
        const size_t first = mb.vertexCount();
        solid(mb, {-0.17f, -0.13f, -0.05f}, {0.17f, 0.13f, 0.05f}, {0.55f, 0.40f, 0.06f}); // the housing, site-yellow
        solid(mb, {-0.15f, -0.11f, -0.052f}, {0.15f, 0.11f, -0.05f}, {3.2f, 3.2f, 3.0f}, Material::Emissive); // the LED face
        for (float x = -0.14f; x < 0.15f; x += 0.035f)
            solid(mb, {x, -0.11f, 0.05f}, {x + 0.012f, 0.11f, 0.075f}, {0.06f, 0.06f, 0.06f}); // its fins
        const float tip = 0.25f; // aimed down the hall (-z) and down a little
        const glm::mat3 R(glm::vec3(1, 0, 0), glm::vec3(0, std::cos(tip), std::sin(tip)), glm::vec3(0, -std::sin(tip), std::cos(tip)));
        mb.transformFrom(first, R, head + glm::vec3(0, 0.1f, 0));
        S(mb, -1.75f, F, -7.3f, -1.45f, F + 0.2f, -7.05f, {0.08f, 0.08f, 0.09f}); // the battery pack
        cylinderAlong(mb, {-1.6f, F + 0.1f, -7.2f}, {-1.9f, F + 0.02f, -7.6f}, 0.006f, {0.05f, 0.05f, 0.05f}, Material::Plain, 4);
        cylinderAlong(mb, {-1.9f, F + 0.02f, -7.6f}, head - glm::vec3(0, 0.6f, 0) + glm::vec3(0.05f, 0, 0.05f), 0.006f, {0.05f, 0.05f, 0.05f}, Material::Plain, 4);
    }

    // The ready room: stripped bunk frames, lockers knocked over, a table and a roster board.
    {
        Paint room = stair;
        shell(mb, s.rooms[6].box, {bx(kRoomX1 - 0.05f, F, -9.6f, kRoomX1 + 0.05f, F + 2.15f, -8.5f)}, room);
        for (int k = 0; k < 3; ++k)
            bunkFrame(mb, {kRoomX0 + 0.15f, F, -13.8f + 2.4f * float(k)}, {1, 0, 0}, glm::mix(kOldPaint, kRust, 0.5f));
        locker(mb, {kRoomX1 - 0.35f, F, -13.2f}, {-1, 0, 0}, false, r.next());
        locker(mb, {kRoomX1 - 0.35f, F, -12.6f}, {-1, 0, 0}, false, r.next());
        locker(mb, {kRoomX1 - 1.5f, F, -11.6f}, {0, 0, 1}, true, r.next());
        locker(mb, {kRoomX1 - 0.35f, F, -6.6f}, {-1, 0, 0}, false, r.next());
        mb.texture = sf.wood;
        S(mb, -12.4f, F + 0.72f, -11.0f, -11.2f, F + 0.76f, -9.9f, kWood * 0.6f);
        for (float x : {-12.35f, -11.25f})
            for (float z : {-10.95f, -9.95f})
                S(mb, x - 0.02f, F, z - 0.02f, x + 0.02f, F + 0.72f, z + 0.02f, kWood * 0.5f);
        mb.texture = -1;
        campLantern(mb, {-11.9f, F + 0.76f, -10.6f}, {0.55f, 0.22f, 0.08f}); // (its lamp is the site's third)
        S(mb, kRoomX0 + 0.003f, F + 1.1f, -9.2f, kRoomX0 + 0.03f, F + 1.9f, -7.6f, {0.08f, 0.10f, 0.09f}); // the roster board
        paint(mb, {kRoomX0 + 0.035f, F + 1.7f, -8.4f}, {1, 0, 0}, "DUTY", 0.08f, {0.72f, 0.72f, 0.68f}, redline::neon::Lettering::Script);
        paint(mb, {kRoomX0 + 0.035f, F + 1.45f, -8.4f}, {1, 0, 0}, "CREW 2  0600", 0.06f, {0.72f, 0.72f, 0.68f}, redline::neon::Lettering::Script);
        paint(mb, {kRoomX0 + 0.004f, F + 1.5f, -12.0f}, {1, 0, 0}, "LAST ONE OUT", 0.14f, {0.80f, 0.80f, 0.80f});
        puddle(mb, {-10.0f, F + 0.003f, -7.3f}, 0.8f, 0.6f, r.next());
        streaks(mb, {-11.0f, F + 2.55f, -14.0f + 0.003f}, {0, 0, 1}, 2.0f, 1.8f, kRust * 0.7f, r.next());
    }
    // The pump room: the sump pumps that kept the lake out (they lost), a dead diesel, deeper water.
    {
        Paint room = stair;
        shell(mb, s.rooms[7].box, {bx(kRoomX1 - 0.05f, F, -21.0f, kRoomX1 + 0.05f, F + 2.15f, -19.9f)}, room);
        for (float z : {-25.5f, -22.5f}) {
            const glm::vec3 p{-12.6f, F, z};
            mb.cylinder(p, 0.45f, 0.25f, kRawConcrete * 0.45f, Material::Plain, 20); // the plinth
            mb.cylinder(p + glm::vec3(0, 0.25f, 0), 0.32f, 0.7f, glm::mix(kOldPaint, kRust, 0.6f), Material::Plain, 24); // the pump
            mb.cylinder(p + glm::vec3(0, 0.95f, 0), 0.22f, 0.4f, kRust * 0.7f, Material::Plain, 20); // its motor
            cylinderAlong(mb, p + glm::vec3(0.3f, 0.6f, 0), {kRoomX1 - 0.1f, F + 0.6f, z}, 0.09f, kRust * 0.65f, Material::Plain, 16);
            cylinderAlong(mb, p + glm::vec3(0, 1.35f, 0), p + glm::vec3(0, 2.75f, 0), 0.07f, kRust * 0.65f, Material::Plain, 14);
        }
        // The diesel set: a skid, the engine block with its row of six heads and rocker covers,
        // a flywheel and the generator behind it, the radiator at the front. Textured iron.
        {
            const glm::vec3 iron = glm::mix(kOldPaint, kRust, 0.45f);
            mb.texture = sf.metal;
            S(mb, -13.9f, F, -19.7f, -11.5f, F + 0.18f, -17.5f, kRust * 0.6f);                  // the skid
            S(mb, -13.55f, F + 0.18f, -19.4f, -12.55f, F + 1.05f, -18.0f, iron);                // the block
            for (int k = 0; k < 6; ++k) {                                                       // the heads
                const float x = -13.5f + 0.155f * float(k);
                S(mb, x, F + 1.05f, -19.35f, x + 0.14f, F + 1.22f, -18.05f, iron * 0.85f);
            }
            S(mb, -13.52f, F + 1.22f, -19.25f, -12.6f, F + 1.32f, -18.15f, kRust * 0.55f);       // the rocker cover
            S(mb, -12.5f, F + 0.18f, -19.3f, -11.6f, F + 1.1f, -18.1f, iron * 0.9f);            // the generator
            mb.texture = -1;
            cylinderAlong(mb, {-12.58f, F + 0.75f, -18.7f}, {-12.5f, F + 0.75f, -18.7f}, 0.55f, kRust * 0.55f, Material::Plain, 28); // the flywheel
            for (float z = -19.3f; z < -18.0f; z += 0.06f) // the radiator's fins, at the front (-x)
                S(mb, -13.8f, F + 0.25f, z, -13.6f, F + 1.15f, z + 0.025f, kRust * 0.45f);
            S(mb, -13.82f, F + 0.2f, -19.35f, -13.58f, F + 0.25f, -17.95f, kRust * 0.5f);
            S(mb, -13.82f, F + 1.15f, -19.35f, -13.58f, F + 1.22f, -17.95f, kRust * 0.5f);
            for (int k = 0; k < 6; ++k) // the exhaust manifold's stubs into one pipe
                cylinderAlong(mb, {-13.43f + 0.155f * float(k), F + 0.95f, -19.4f}, {-13.43f + 0.155f * float(k), F + 0.95f, -19.55f}, 0.035f, kRust * 0.5f,
                              Material::Plain, 8);
            cylinderAlong(mb, {-13.5f, F + 0.95f, -19.56f}, {-12.6f, F + 0.95f, -19.56f}, 0.06f, kRust * 0.5f, Material::Plain, 10);
            cylinderAlong(mb, {-12.6f, F + 0.95f, -19.56f}, {-12.6f, F + 2.75f, -19.56f}, 0.07f, kRust * 0.5f, Material::Plain, 10);
        }
        campLantern(mb, {-12.0f, F + 1.1f, -18.7f}, {0.12f, 0.12f, 0.13f}); // on the generator
        S(mb, -13.0f, F - 0.4f, -27.6f, -12.2f, F + 0.003f, -26.4f, {0.03f, 0.03f, 0.03f}); // the sump pit
        S(mb, -12.85f, F + 0.003f, -27.3f, -12.35f, F + 0.18f, -26.6f, kOldPaint * 0.7f);    // the ammunition can in it
        puddle(mb, {-11.0f, F + 0.004f, -23.5f}, 2.6f, 4.4f, r.next());
        paint(mb, {kRoomX0 + 0.004f, F + 1.8f, -21.0f}, {1, 0, 0}, "PUMPS ON AT ALL TIMES", 0.1f, {0.78f, 0.76f, 0.68f});
        streaks(mb, {kRoomX0 + 0.003f, F + 2.75f, -24.0f}, {1, 0, 0}, 3.0f, 2.2f, kRust * 0.75f, r.next());
    }
}

} // namespace sandbox::underground::build
