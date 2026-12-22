// The city's cellars (underground/Underground.h): few, each placed and dressed by
// hand. First, Kelly's Tap in Pilsner: a corner tavern's cellars and the
// Prohibition speakeasy hidden behind them.
//
// What it's built from (research, own layout and names): Chicago's old
// downtown and neighbourhood buildings sit on brick foundations under timber
// floors, with vaults out under the sidewalk reached through steel doors in the
// pavement and lit by glass prism lights set in it. Prohibition-era bars hid
// their back rooms behind thick doors with a peephole and a way out through
// the basements and coal tunnels next door.

#include "underground/UgBuild.h"

#include "Random.h"
#include "Surfaces.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::underground::build {

namespace {

// Kelly's Tap's numbers. Plan coordinates: a across the lot from its west side
// (0 .. 17.5 m), d back from the building's front (0 .. 25.6 m; the sidewalk
// in front is d < 0), y up from the sidewalk. The site's own frame has its
// origin at the top of the sidewalk stair: local = (a - kOa, y, -d - kOd).
namespace kt {
constexpr float kOa = 16.0f, kOd = 0.9f; // the way in: on the sidewalk, 0.9 m out from the front
constexpr float kLotW = 17.5f, kLotD = 25.6f;
constexpr float F = -2.9f;  // the cellar floor (2.7 m below the street)
constexpr float C = -0.35f; // the underside of the ground floor's boards
constexpr float kRiser = -F / 13.0f, kTread = 0.235f;
// The sidewalk doors and the stair under them, running down toward -a.
constexpr float kHatchA0 = 12.85f, kHatchA1 = 16.2f, kHatchD0 = -1.55f, kHatchD1 = -0.25f;
// The coal tunnel's far end, under the next street's sidewalk.
constexpr float kCoalD0 = 57.0f, kCoalD1 = 57.9f;
// The speakeasy's café tables (a, d).
const glm::vec2 kTables[] = {{4.0f, 21.2f}, {7.4f, 21.0f}, {10.8f, 21.3f}, {13.0f, 22.6f}};
} // namespace kt

glm::vec3 L(float a, float y, float d) { return {a - kt::kOa, y, -d - kt::kOd}; }

Box B(float a0, float y0, float d0, float a1, float y1, float d1)
{
    const glm::vec3 p = L(a0, y0, d0), q = L(a1, y1, d1);
    return {glm::min(p, q), glm::max(p, q)};
}

// The plan's frame: (a, y, -d), the same as the site's but for a shift (no mirror).
glm::vec3 P(float a, float y, float d) { return {a, y, -d}; }

Box PB(float a0, float y0, float d0, float a1, float y1, float d1)
{
    const glm::vec3 p = P(a0, y0, d0), q = P(a1, y1, d1);
    return {glm::min(p, q), glm::max(p, q)};
}

void S(MeshBuilder& mb, float a0, float y0, float d0, float a1, float y1, float d1, const glm::vec3& c, int tex = -1,
       Material m = Material::Plain)
{
    const Box b = PB(a0, y0, d0, a1, y1, d1);
    solid(mb, b.lo, b.hi, c, m, tex);
}

// Where Kelly's Tap stands: the lot at the corner of the Pilsner block that the
// interiors (interiors/, --interior 9) dress as the tavern. Found by its place,
// then checked: an ordinary town lot, as big as the plan, its front on the street.
bool findKellys(const World& w, Lot& out, BlockPlan& plan)
{
    if (w.settings().town != Town::ShyTown || (w.settings().year != 0 && w.settings().year < 1911))
        return false;
    const glm::vec2 at{-189.85f, -17.0f};
    const int bx = w.blockX(at.x), bz = w.blockZ(at.y);
    if (w.blockKind(bx, bz) != BlockKind::Urban)
        return false;
    plan = w.planBlock(bx, bz);
    for (const Lot& l : plan.lots)
        if (at.x > l.x0 && at.x < l.x1 && at.y > l.z0 && at.y < l.z1) {
            if (l.place != PlaceId::None || l.utility || l.fuel || l.house)
                return false;
            if (l.x1 - l.x0 < kt::kLotW - 0.1f || l.z1 - l.z0 < kt::kLotD - 0.1f)
                return false;
            // The street is in front (+z): the block's edge, the sidewalk's width away.
            if (plan.z1 - l.z1 > w.settings().sidewalkWidth + 0.6f)
                return false;
            out = l;
            return true;
        }
    return false;
}

Site makeKellys(const World& w, const Lot& lot, const BlockPlan& plan)
{
    using namespace kt;
    Site s;
    s.kind = SiteKind::Speakeasy;
    s.id = 0x4B311E5ull;
    s.name = "Kelly's Tap";
    const float k = w.settings().kerbHeight;
    // The plan sits on the lot's west side and front.
    s.origin = {lot.x0 + kOa, k, lot.z1 + kOd};
    s.turn = 0;
    s.floor = F;
    s.paved = true;
    const bool tunnel = lot.z1 - (kCoalD1 + 0.6f) > plan.z0; // the block runs back far enough for the coal tunnel
    // Rooms (their order matters: from 5 on they're hidden behind the shelf).
    s.rooms.push_back({B(kHatchA0, C, kHatchD0, kHatchA1, 0.05f, kHatchD1), "the sidewalk doors"}); // 0
    s.rooms.push_back({B(10.6f, F, -3.6f, 16.6f, C, -0.05f), "the vault"});                           // 1
    s.rooms.push_back({B(0.35f, F, 0.3f, 17.15f, C, 8.7f), "the beer cellar"});                       // 2
    s.rooms.push_back({B(0.35f, F, 9.0f, 9.3f, C, 16.6f), "the boiler room"});                        // 3
    s.rooms.push_back({B(9.6f, F, 9.0f, 17.15f, C, 16.6f), "the storeroom"});                         // 4
    s.rooms.push_back({B(13.9f, F, 16.9f, 15.3f, C, 19.6f), "the passage"});                          // 5
    s.rooms.push_back({B(0.35f, F, 19.9f, 17.15f, C, 25.3f), "the speakeasy"});                       // 6
    if (tunnel) {
        s.rooms.push_back({B(0.9f, F, 25.6f, 2.0f, F + 2.15f, 56.9f), "the coal tunnel"}); // 7
        s.rooms.push_back({B(0.9f, F, 56.9f, 2.0f, 0.05f, 58.0f), "the coal hole"});     // 8
    }
    // The peephole door's opening through the wall: lit as the speakeasy, so the door's room side
    // (it shuts inside the wall's thickness) takes the room's lamplight and not the dark outside.
    s.rooms.push_back({B(14.15f, F, 19.55f, 15.1f, F + 2.1f, 19.95f), "the speakeasy"});
    s.hiddenFrom = 5;
    // Holes: the sidewalk doors, the coal hole.
    s.cuts.push_back(B(kHatchA0, 0.0f, kHatchD0, kHatchA1, 0.0f, kHatchD1));
    if (tunnel)
        s.cuts.push_back(B(1.0f, 0.0f, kCoalD0, 1.9f, 0.0f, kCoalD1));

    // 0, 1: the sidewalk doors, a pair of diamond-plate leaves hinged on their long edges.
    const float hatchLen = kHatchA1 - kHatchA0, half = (kHatchD1 - kHatchD0) * 0.5f;
    for (int side = 0; side < 2; ++side) {
        Door d;
        d.kind = DoorKind::Pavement;
        d.hinge = L(kHatchA0, 0.004f, side == 0 ? kHatchD1 : kHatchD0);
        d.up = {hatchLen, 0.0f, 0.0f};
        d.across = {0.0f, 0.0f, side == 0 ? half : -half}; // toward the middle
        d.inward = {0.0f, -1.0f, 0.0f};
        d.thickness = 0.012f;
        d.openAngle = side == 0 ? -1.62f : 1.62f; // up past upright, onto their stays
        d.speed = 1.0f;
        d.handle = L((kHatchA0 + kHatchA1) * 0.5f, 0.0f, (kHatchD0 + kHatchD1) * 0.5f);
        d.colour = {0.22f, 0.23f, 0.23f};
        s.doors.push_back(d);
    }
    // 2: the shelf unit across the storeroom's back wall, on hidden hinges at its west end.
    {
        Door d;
        d.kind = DoorKind::Shelf;
        d.hinge = L(13.9f, F, 16.28f);
        d.across = {1.4f, 0.0f, 0.0f};
        d.up = {0.0f, 2.2f, 0.0f};
        d.inward = {0.0f, 0.0f, -1.0f}; // its depth: back toward the wall
        d.thickness = 0.32f;
        d.openAngle = -1.75f; // out into the storeroom
        d.speed = 0.7f;
        d.handle = L(14.6f, F, 15.7f);
        d.colour = {0.42f, 0.44f, 0.50f};
        s.doors.push_back(d);
        s.secretDoor = 2;
    }
    // 3: the speakeasy's door: oak planks over a steel sheet, a sliding peephole.
    {
        Door d;
        d.kind = DoorKind::Hinged;
        d.look = 1;
        d.hinge = L(14.15f, F, 19.6f);
        d.across = {0.95f, 0.0f, 0.0f};
        d.up = {0.0f, 2.05f, 0.0f};
        d.inward = {0.0f, 0.0f, -1.0f};
        d.thickness = 0.08f;
        d.openAngle = 1.5f; // into the speakeasy
        d.speed = 0.9f;
        d.handle = L(14.6f, F, 19.2f);
        d.colour = {0.30f, 0.22f, 0.16f};
        s.doors.push_back(d);
    }
    if (tunnel) {
        // 4: the low door to the coal tunnel, panelled like the wainscot round it.
        Door d;
        d.kind = DoorKind::Hinged;
        d.look = 2;
        d.hinge = L(1.0f, F, 25.3f);
        d.across = {0.85f, 0.0f, 0.0f};
        d.up = {0.0f, 1.86f, 0.0f};
        d.inward = {0.0f, 0.0f, -1.0f};
        d.thickness = 0.05f;
        d.openAngle = -1.5f; // into the room
        d.speed = 1.2f;
        d.handle = L(1.45f, F, 24.8f);
        d.colour = {0.26f, 0.15f, 0.10f};
        s.doors.push_back(d);
        // 5: the coal hole's iron lid, bolted from below.
        Door h;
        h.kind = DoorKind::Hatch;
        h.hinge = L(1.0f, 0.01f, kCoalD0);
        h.across = {0.9f, 0.0f, 0.0f};
        h.up = {0.0f, 0.0f, -(kCoalD1 - kCoalD0)};
        h.inward = {0.0f, -1.0f, 0.0f};
        h.thickness = 0.04f;
        h.openAngle = -1.75f;
        h.speed = 1.0f;
        h.openFromOutside = false;
        h.handle = L(1.45f, 0.0f, (kCoalD0 + kCoalD1) * 0.5f);
        h.colour = {0.22f, 0.21f, 0.20f};
        s.doors.push_back(h);
        Ladder lad;
        lad.bottom = L(1.45f, F, 56.2f);
        lad.top = L(1.45f, 0.0f, 56.0f);
        lad.hatch = 5;
        s.ladders.push_back(lad);
    }

    // Lights: bare bulbs on the mains in the cellars, shaded sconces and pendants in the speakeasy.
    auto lamp = [&](LightKind kind, float a, float y, float d, int room, float radius, bool shaded = false) {
        Lamp l;
        l.shaded = shaded;
        l.kind = kind;
        l.at = L(a, y, d);
        l.room = room;
        l.radius = radius;
        s.lamps.push_back(l);
    };
    lamp(LightKind::Bulb, 12.2f, C - 0.32f, -1.9f, 1, 5.5f);
    lamp(LightKind::Bulb, 4.6f, C - 0.42f, 4.4f, 2, 7.0f);
    lamp(LightKind::Bulb, 12.6f, C - 0.42f, 4.4f, 2, 7.0f);
    lamp(LightKind::Bulb, 4.8f, C - 0.42f, 12.8f, 3, 6.5f);
    lamp(LightKind::Bulb, 13.4f, C - 0.42f, 12.8f, 4, 6.5f);
    lamp(LightKind::Bulb, 14.6f, C - 0.3f, 18.2f, 5, 3.5f);
    for (float a : {2.6f, 7.0f, 11.4f, 15.8f})
        lamp(LightKind::Sconce, a, F + 1.85f, 20.08f, 6, 3.6f);
    for (float a : {3.2f, 6.2f, 9.2f})
        lamp(LightKind::Sconce, a, C - 0.7f, 23.55f, 6, 4.2f, true);
    // The little shaded lamps on the tables and in the booths: pools of light low down.
    for (const glm::vec2& t : kTables)
        lamp(LightKind::Sconce, t.x - 0.12f, F + 0.755f + 0.29f, t.y - 0.1f, 6, 2.6f);
    for (int b = 0; b < 3; ++b)
        lamp(LightKind::Sconce, 16.85f, F + 0.76f + 0.29f, 19.9f + 0.5f + 1.65f * float(b) + 0.775f, 6, 2.4f);
    if (tunnel)
        for (float d : {33.0f, 46.0f})
            lamp(LightKind::Bulb, 1.75f, F + 2.0f, d, 7, 5.0f); // in a cage against the crown

    // What's worth taking: the night's takings in the till, the piano player's tips, two old coins in the cash box.
    s.loot.push_back({"strap_20", L(6.2f, F + 0.92f, 23.95f), 0.2f});
    s.loot.push_back({"strap_20", L(0.6f, F + 1.37f, 22.0f), 1.4f});
    s.loot.push_back({"old_coin", L(16.6f, F + 1.0f, 12.0f), 0.0f});
    s.loot.push_back({"old_coin", L(16.7f, F + 1.0f, 12.05f), 0.9f});
    finishSite(s);
    return s;
}

// ---- Fittings ------------------------------------------------------------------------------

const glm::vec3 kWhitewash{0.78f, 0.77f, 0.71f};
const glm::vec3 kGrimeBand{0.44f, 0.41f, 0.37f};
const glm::vec3 kJoist{0.40f, 0.36f, 0.34f}; // old pine, dark with a century of coal smoke (tinted wood texture)
const glm::vec3 kCastIron{0.17f, 0.17f, 0.17f};
const glm::vec3 kCopper{0.62f, 0.36f, 0.22f};
const glm::vec3 kWalnut{0.30f, 0.23f, 0.19f};     // dark stained wood (tinted wood texture)
const glm::vec3 kOxblood{0.26f, 0.07f, 0.06f};
const glm::vec3 kGreenLeather{0.12f, 0.20f, 0.15f};

// The timber floor overhead: boards on joists, the joists running across the shorter span.
void joistCeiling(MeshBuilder& mb, float a0, float d0, float a1, float d1, float c, int tex)
{
    S(mb, a0 - 0.02f, c, d0 - 0.02f, a1 + 0.02f, c + 0.04f, d1 + 0.02f, kJoist * 0.8f, tex);
    const bool alongD = (d1 - d0) < (a1 - a0); // the joists span the short way
    const float span0 = alongD ? a0 : d0, span1 = alongD ? a1 : d1;
    for (float t = span0 + 0.2f; t < span1 - 0.1f; t += 0.406f) // 16 in centres
        if (alongD)
            S(mb, t - 0.025f, c - 0.24f, d0, t + 0.025f, c, d1, kJoist, tex);
        else
            S(mb, a0, c - 0.24f, t - 0.025f, a1, c, t + 0.025f, kJoist, tex);
}

// A bare bulb on a cord from a porcelain rose, with a pull chain.
void bulbFitting(MeshBuilder& mb, glm::vec3 at, float ceiling)
{
    cylinderAlong(mb, {at.x, at.y + 0.05f, at.z}, {at.x, ceiling, at.z}, 0.004f, {0.1f, 0.1f, 0.1f}, Material::Plain, 4);
    mb.cylinder({at.x, ceiling - 0.03f, at.z}, 0.045f, 0.03f, {0.85f, 0.84f, 0.80f}, Material::Plain, 10);
    mb.cylinder({at.x, at.y + 0.03f, at.z}, 0.018f, 0.05f, {0.55f, 0.45f, 0.25f}, Material::Plain, 8); // brass lampholder
    cylinderAlong(mb, {at.x + 0.015f, at.y + 0.04f, at.z}, {at.x + 0.015f, at.y - 0.25f, at.z}, 0.002f, {0.6f, 0.5f, 0.3f},
                  Material::Plain, 3);
}

// A wall sconce: a brass arm and a fluted amber shade open at the top.
void sconceFitting(MeshBuilder& mb, glm::vec3 at, glm::vec3 out)
{
    const glm::vec3 wall = at - out * 0.16f;
    mb.cylinder(wall - glm::vec3(0, 0.08f, 0) + out * 0.005f, 0.05f, 0.16f, kBrass * 0.8f, Material::Plain, 10);
    cylinderAlong(mb, wall + glm::vec3(0, -0.02f, 0), at - glm::vec3(0, 0.08f, 0), 0.01f, kBrass, Material::Plain, 6);
    // The shade: a short cone, wide at the top.
    const int n = 24;
    const float r0 = 0.045f, r1 = 0.085f, h = 0.13f;
    const glm::vec3 base = at - glm::vec3(0, 0.07f, 0);
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        const glm::vec3 a{std::cos(t0), 0, std::sin(t0)}, b{std::cos(t1), 0, std::sin(t1)};
        const glm::vec3 n0 = glm::normalize(a + glm::vec3(0, -0.3f, 0)), n1 = glm::normalize(b + glm::vec3(0, -0.3f, 0));
        const glm::vec3 shade = glm::vec3(0.30f, 0.17f, 0.07f) * (k % 2 ? 1.0f : 0.85f); // fluted amber glass, the bulb through it
        faceQuad(mb, base + a * r0, base + b * r0, base + b * r1 + glm::vec3(0, h, 0), base + a * r1 + glm::vec3(0, h, 0),
                 (n0 + n1) * 0.5f, shade, Material::Emissive);
        faceQuad(mb, base + a * r1 + glm::vec3(0, h, 0), base + b * r1 + glm::vec3(0, h, 0), base + b * r0, base + a * r0,
                 -(n0 + n1) * 0.5f, glm::vec3(0.55f, 0.32f, 0.12f), Material::Emissive); // lit from within
    }
}

// A pendant over the bar: a cord, a brass gallery and a green-cased shade, the bulb showing below.
void pendantFitting(MeshBuilder& mb, glm::vec3 at, float ceiling)
{
    cylinderAlong(mb, {at.x, at.y + 0.1f, at.z}, {at.x, ceiling, at.z}, 0.005f, {0.1f, 0.09f, 0.08f}, Material::Plain, 4);
    mb.cylinder({at.x, ceiling - 0.025f, at.z}, 0.05f, 0.025f, kBrass, Material::Plain, 24);
    mb.cylinder({at.x, at.y + 0.06f, at.z}, 0.03f, 0.06f, kBrass, Material::Plain, 20);
    const int n = 32;
    const glm::vec3 c{at.x, at.y + 0.02f, at.z};
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        const glm::vec3 a{std::cos(t0), 0, std::sin(t0)}, b{std::cos(t1), 0, std::sin(t1)};
        const float rTop = 0.05f, rBot = 0.16f, h = 0.12f;
        const glm::vec3 nrm = glm::normalize((a + b) * 0.5f + glm::vec3(0, 0.9f, 0));
        faceQuad(mb, c + a * rBot - glm::vec3(0, h, 0), c + b * rBot - glm::vec3(0, h, 0), c + b * rTop, c + a * rTop, nrm,
                 {0.10f, 0.26f, 0.16f}, Material::Plain);
        faceQuad(mb, c + a * rTop, c + b * rTop, c + b * rBot - glm::vec3(0, h, 0), c + a * rBot - glm::vec3(0, h, 0), -nrm,
                 {0.95f, 0.92f, 0.82f}, Material::Plain);
    }
}

// A wooden beer keg on its side in a cradle (the kit's when it has one).
void keg(MeshBuilder& mb, glm::vec3 foot, bool upright, uint64_t seed)
{
    Random r(seed);
    if (prop(mb, upright ? "keg_upright" : "keg", foot, upright ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0)))
        return;
    const glm::vec3 wood = glm::vec3(0.50f, 0.36f, 0.24f) * (0.85f + 0.2f * r.unit());
    if (upright) {
        mb.cylinder(foot, 0.25f, 0.58f, wood, Material::Plain, 14);
        for (float y : {0.06f, 0.29f, 0.52f})
            mb.cylinder(foot + glm::vec3(0, y - 0.02f, 0), 0.255f, 0.04f, kCastIron, Material::Plain, 14);
    } else {
        const glm::vec3 c = foot + glm::vec3(0, 0.26f, 0);
        cylinderAlong(mb, c - glm::vec3(0.29f, 0, 0), c + glm::vec3(0.29f, 0, 0), 0.25f, wood, Material::Plain, 14);
        for (float x : {-0.23f, 0.0f, 0.23f})
            cylinderAlong(mb, c + glm::vec3(x - 0.02f, 0, 0), c + glm::vec3(x + 0.02f, 0, 0), 0.255f, kCastIron, Material::Plain, 14);
    }
}

// Bottles in a row on a shelf (the kit's: plain labels, no brands).
void bottles(MeshBuilder& mb, glm::vec3 from, glm::vec3 to, uint64_t seed, glm::vec3 facing)
{
    Random r(seed);
    const glm::vec3 run = to - from;
    const float len = glm::length(run);
    if (len < 0.1f)
        return;
    const glm::vec3 dir = run / len;
    static const char* kinds[] = {"bottle_rye", "bottle_gin", "bottle_brandy", "bottle_square", "bottle_green", "bottle_clear"};
    float t = 0.05f;
    while (t < len - 0.05f) {
        const int kind = int(r.unit() * 6.0f) % 6;
        const glm::vec3 at = from + dir * t;
        if (!prop(mb, kinds[kind], at, facing)) {
            static const glm::vec3 glass[] = {{0.35f, 0.20f, 0.08f}, {0.55f, 0.60f, 0.55f}, {0.30f, 0.12f, 0.06f},
                                              {0.40f, 0.30f, 0.12f}, {0.10f, 0.22f, 0.10f}, {0.70f, 0.72f, 0.68f}};
            mb.cylinder(at, 0.038f, 0.21f, glass[kind], Material::Plain, 8);
            mb.cylinder(at + glm::vec3(0, 0.21f, 0), 0.013f, 0.08f, glass[kind], Material::Plain, 6);
        }
        t += 0.085f + 0.03f * r.unit();
        if (r.chance(0.12f))
            t += 0.12f; // a gap where one was taken down
    }
}

// A wooden bentwood chair, seat at 0.46 m, facing `f`.
void chair(MeshBuilder& mb, glm::vec3 foot, glm::vec3 f, const glm::vec3& wood, int tex)
{
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), f));
    mb.cylinder(foot + glm::vec3(0, 0.44f, 0), 0.2f, 0.03f, wood, Material::Plain, 32);
    for (int k = 0; k < 4; ++k) {
        const float ang = kPi * 0.25f + kPi * 0.5f * float(k);
        const glm::vec3 o = side * std::cos(ang) * 0.15f + f * std::sin(ang) * 0.15f;
        cylinderAlong(mb, foot + o * 1.15f, foot + o + glm::vec3(0, 0.44f, 0), 0.013f, wood, Material::Plain, 5);
    }
    const glm::vec3 back = foot - f * 0.17f;
    for (float s : {-1.0f, 1.0f})
        cylinderAlong(mb, back + side * (0.13f * s) + glm::vec3(0, 0.45f, 0), back + side * (0.13f * s) - f * 0.03f + glm::vec3(0, 0.88f, 0),
                      0.012f, wood, Material::Plain, 5);
    const glm::vec3 top = back - f * 0.03f + glm::vec3(0, 0.84f, 0);
    cylinderAlong(mb, top - side * 0.14f, top + side * 0.14f, 0.02f, wood, Material::Plain, 6);
    (void)tex;
}

// A round café table on a cast-iron pedestal.
void cafeTable(MeshBuilder& mb, glm::vec3 foot, int tex)
{
    const glm::vec3 up{0, 1, 0};
    mb.loft({{foot, 0.24f, 0.24f, kCastIron}, {foot + up * 0.02f, 0.23f, 0.23f, kCastIron}, {foot + up * 0.06f, 0.10f, 0.10f, kCastIron},
             {foot + up * 0.12f, 0.045f, 0.045f, kCastIron}, {foot + up * 0.66f, 0.035f, 0.035f, kCastIron},
             {foot + up * 0.70f, 0.08f, 0.08f, kCastIron}, {foot + up * 0.705f, 0.08f, 0.08f, kCastIron}},
            {1, 0, 0}, {0, 0, -1}, 28, Material::Plain, true, true);
    mb.texture = tex;
    mb.cylinder(foot + glm::vec3(0, 0.705f, 0), 0.38f, 0.05f, kWalnut * 1.3f, Material::Plain, 48);
    mb.texture = -1;
    // A rounded edge band, a shade darker where hands have worn it.
    mb.loft({{foot + up * 0.705f, 0.381f, 0.381f, kWalnut * 1.05f}, {foot + up * 0.73f, 0.388f, 0.388f, kWalnut * 1.1f},
             {foot + up * 0.755f, 0.381f, 0.381f, kWalnut * 1.2f}},
            {1, 0, 0}, {0, 0, -1}, 48, Material::Plain, false, false);
}

// A glass tumbler: a thick bright base, thin walls that show the dark of the room through them,
// a bright rim, and whatever's in it (fill 0..1 of the height). Upturned = drying on the towel.
void tumbler(MeshBuilder& mb, glm::vec3 foot, float r, float h, const glm::vec3& drink, float fill, bool upturned)
{
    const glm::vec3 wall{0.48f, 0.53f, 0.51f}, thick{0.62f, 0.70f, 0.67f}, rim{0.95f, 0.97f, 0.95f};
    const glm::vec3 wet = glm::mix(wall, drink, 0.8f);
    const glm::vec3 up{0, 1, 0};
    std::vector<redline::LoftRing> rings;
    if (!upturned) {
        rings = {{foot, r * 0.9f, r * 0.9f, thick},
                 {foot + up * 0.012f, r * 0.92f, r * 0.92f, thick},
                 {foot + up * 0.016f, r * 0.93f, r * 0.93f, fill > 0.0f ? wet : wall}};
        if (fill > 0.0f) {
            const float y = 0.016f + (h - 0.02f) * fill;
            rings.push_back({foot + up * y, r * (0.93f + 0.07f * y / h), r * (0.93f + 0.07f * y / h), wet});
            rings.push_back({foot + up * (y + 0.002f), r * (0.93f + 0.07f * y / h), r * (0.93f + 0.07f * y / h), wall});
        }
        rings.push_back({foot + up * (h - 0.004f), r, r, wall});
        rings.push_back({foot + up * h, r, r, rim});
        mb.loft(rings, {1, 0, 0}, {0, 0, -1}, 20, Material::Plain, true, false);
        // Looking in: the drink's surface, or the far wall's dark through the glass.
        const float y = fill > 0.0f ? 0.016f + (h - 0.02f) * fill : 0.014f;
        mb.cylinder(foot + up * y, r * (0.9f + 0.07f * y / h), 0.002f, fill > 0.0f ? drink * 1.15f : wall * 0.6f, Material::Plain, 20, false, true);
    } else {
        rings = {{foot, r, r, rim}, {foot + up * 0.004f, r, r, wall}, {foot + up * (h - 0.016f), r * 0.93f, r * 0.93f, wall},
                 {foot + up * (h - 0.012f), r * 0.92f, r * 0.92f, thick}, {foot + up * h, r * 0.9f, r * 0.9f, thick}};
        mb.loft(rings, {1, 0, 0}, {0, 0, -1}, 20, Material::Plain, false, true);
    }
    // The window of light down one side that makes it read as glass.
    const glm::vec3 side = glm::normalize(glm::vec3(0.5f, 0, 0.85f));
    const glm::vec3 t = glm::normalize(glm::cross(up, side));
    const glm::vec3 o = foot + side * (r * 1.004f);
    faceQuad(mb, o - t * (r * 0.12f) + up * 0.02f, o + t * (r * 0.12f) + up * 0.02f, o + t * (r * 0.12f) + up * (h - 0.012f),
             o - t * (r * 0.12f) + up * (h - 0.012f), side, glm::vec3(0.82f, 0.86f, 0.84f), Material::Plain);
}

// A bar stool: a turned pedestal, a footring, a round leather seat.
void stool(MeshBuilder& mb, glm::vec3 foot)
{
    const glm::vec3 up{0, 1, 0};
    // A domed cast-iron foot and a turned column, swelling under the seat.
    mb.loft({{foot, 0.19f, 0.19f, kCastIron}, {foot + up * 0.02f, 0.185f, 0.185f, kCastIron}, {foot + up * 0.05f, 0.11f, 0.11f, kCastIron},
             {foot + up * 0.09f, 0.04f, 0.04f, kCastIron}, {foot + up * 0.62f, 0.03f, 0.03f, kCastIron},
             {foot + up * 0.70f, 0.06f, 0.06f, kCastIron}, {foot + up * 0.74f, 0.09f, 0.09f, kCastIron}},
            {1, 0, 0}, {0, 0, -1}, 28, Material::Plain, true, true);
    // The footring: a brass hoop on three spokes.
    const glm::vec3 ring = foot + up * 0.31f;
    const int n = 32;
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        cylinderAlong(mb, ring + glm::vec3(std::cos(t0), 0, std::sin(t0)) * 0.15f, ring + glm::vec3(std::cos(t1), 0, std::sin(t1)) * 0.15f, 0.009f,
                      kBrass * 0.9f, Material::Plain, 6);
    }
    for (int k = 0; k < 3; ++k) {
        const float t = 2.0f * kPi * float(k) / 3.0f;
        cylinderAlong(mb, ring, ring + glm::vec3(std::cos(t), 0, std::sin(t)) * 0.15f, 0.007f, kBrass * 0.8f, Material::Plain, 6);
    }
    // The seat: a buttoned leather cushion with a rolled edge on a brass-banded pan.
    const glm::vec3 s = foot + up * 0.74f;
    const glm::vec3 leather = kOxblood * 1.2f;
    mb.loft({{s, 0.17f, 0.17f, kBrass * 0.7f}, {s + up * 0.02f, 0.185f, 0.185f, kBrass * 0.8f}, {s + up * 0.022f, 0.188f, 0.188f, leather * 0.8f},
             {s + up * 0.045f, 0.195f, 0.195f, leather}, {s + up * 0.065f, 0.185f, 0.185f, leather * 1.05f},
             {s + up * 0.075f, 0.15f, 0.15f, leather * 1.1f}, {s + up * 0.08f, 0.0f, 0.0f, leather * 0.95f}},
            {1, 0, 0}, {0, 0, -1}, 32, Material::Plain, true, false);
}

// ---- Wear and clutter: stains, drains, hoses, valves, coal ---------------------------------

// A flat, ragged patch on the floor (a stain, a wet patch, coal dust): a fan of `n` points round
// (a, d), its radii ra x rd, each point pulled in or out a little.
void floorPatch(MeshBuilder& mb, float a, float d, float ra, float rd, const glm::vec3& colour, uint64_t seed, float lift = 0.002f)
{
    Random r(seed);
    const int n = 14;
    std::vector<glm::vec3> rim;
    for (int k = 0; k < n; ++k) {
        const float ang = 2.0f * kPi * float(k) / float(n), j = r.range(0.7f, 1.15f);
        rim.push_back(P(a + std::cos(ang) * ra * j, kt::F + lift, d + std::sin(ang) * rd * j));
    }
    const glm::vec3 c = P(a, kt::F + lift, d);
    // On the floor's own concrete texture, tinted: a stain darker than the floor's grey, a clean patch lighter.
    mb.texture = surfaces().concrete;
    for (int k = 0; k < n; ++k)
        faceQuad(mb, c, rim[size_t(k)], rim[size_t((k + 1) % n)], c, {0, 1, 0}, colour, Material::Plain);
    mb.texture = -1;
}

// A round cast-iron floor drain: the rim, the grate's bars, a rust ring round it.
void floorDrain(MeshBuilder& mb, float a, float d, uint64_t seed)
{
    floorPatch(mb, a, d, 0.55f, 0.48f, {0.30f, 0.27f, 0.24f}, seed, 0.0015f);
    floorPatch(mb, a, d, 0.26f, 0.24f, {0.26f, 0.17f, 0.11f}, seed + 1, 0.0025f);
    mb.cylinder(P(a, kt::F, d), 0.13f, 0.006f, {0.10f, 0.10f, 0.10f}, Material::Plain, 16);
    for (int k = -3; k <= 3; ++k)
        S(mb, a + 0.032f * float(k) - 0.009f, kt::F + 0.006f, d - 0.1f + 0.03f * std::abs(float(k)) * 0.3f, a + 0.032f * float(k) + 0.009f,
          kt::F + 0.009f, d + 0.1f - 0.03f * std::abs(float(k)) * 0.3f, {0.16f, 0.15f, 0.14f});
}

// A red cast handwheel on a valve stem: rim, four spokes, the hub. `axis` is the stem's way out.
void handwheel(MeshBuilder& mb, glm::vec3 at, glm::vec3 axis, float r)
{
    const glm::vec3 u = glm::normalize(glm::cross(axis, std::abs(axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::vec3 v = glm::cross(axis, u);
    const glm::vec3 red{0.50f, 0.08f, 0.06f};
    const int n = 12;
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        cylinderAlong(mb, at + (u * std::cos(t0) + v * std::sin(t0)) * r, at + (u * std::cos(t1) + v * std::sin(t1)) * r, r * 0.12f, red,
                      Material::Plain, 5);
    }
    for (int k = 0; k < 4; ++k) {
        const float t = kPi * 0.5f * float(k) + 0.4f;
        cylinderAlong(mb, at, at + (u * std::cos(t) + v * std::sin(t)) * r, r * 0.08f, red, Material::Plain, 4);
    }
    cylinderAlong(mb, at - axis * 0.08f, at + axis * 0.02f, r * 0.2f, kCastIron, Material::Plain, 8);
}

// A pipe from a to b with its fittings: a collar every metre or so, a flange at each end.
void pipeRun(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& colour, float bandEvery = 0.9f,
             const glm::vec3& band = glm::vec3(-1.0f))
{
    cylinderAlong(mb, a, b, r, colour, Material::Plain, 10);
    const glm::vec3 bc = band.x < 0.0f ? colour * 0.6f : band;
    const float len = glm::length(b - a);
    const glm::vec3 dir = (b - a) / std::max(len, 1e-4f);
    for (float t = 0.0f; t <= len + 0.01f; t += bandEvery) {
        const float tt = std::min(t, len - 0.03f);
        cylinderAlong(mb, a + dir * std::max(0.0f, tt - 0.02f), a + dir * (tt + 0.02f), r * 1.12f, bc, Material::Plain, 10);
    }
}

// A garden hose coiled on a hook (the coil's face toward `out`), and its tail to the floor.
void hoseCoil(MeshBuilder& mb, glm::vec3 hook, glm::vec3 out, const glm::vec3& colour)
{
    const glm::vec3 u = glm::normalize(glm::cross(out, glm::vec3(0, 1, 0))), v{0, 1, 0};
    const glm::vec3 c = hook - v * 0.2f;
    for (int ring = 0; ring < 5; ++ring) {
        const float rr = 0.19f + 0.012f * float(ring % 3), off = 0.025f * float(ring);
        const int n = 14;
        for (int k = 0; k < n; ++k) {
            const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
            const glm::vec3 p0 = c + out * off + (u * std::cos(t0) + v * std::sin(t0) * 1.1f) * rr;
            const glm::vec3 p1 = c + out * off + (u * std::cos(t1) + v * std::sin(t1) * 1.1f) * rr;
            cylinderAlong(mb, p0, p1, 0.013f, colour * (0.9f + 0.05f * float(ring % 2)), Material::Plain, 5);
        }
    }
    cylinderAlong(mb, hook - out * 0.02f, hook + out * 0.16f, 0.012f, kCastIron, Material::Plain, 5);
}

// A hose lying on the floor from a to b in lazy S-bends.
void hoseOnFloor(MeshBuilder& mb, glm::vec2 a, glm::vec2 b, const glm::vec3& colour, uint64_t seed)
{
    Random r(seed);
    const glm::vec2 d = b - a;
    const glm::vec2 side = glm::normalize(glm::vec2(-d.y, d.x));
    const int n = 24;
    const float wig = r.range(0.15f, 0.35f), phase = r.range(0.0f, 6.0f);
    glm::vec3 prev(0.0f);
    for (int k = 0; k <= n; ++k) {
        const float t = float(k) / float(n);
        const glm::vec2 p = a + d * t + side * (std::sin(t * 7.0f + phase) * wig * std::sin(t * kPi));
        const glm::vec3 q = P(p.x, kt::F + 0.013f, p.y);
        if (k > 0)
            cylinderAlong(mb, prev, q, 0.013f, colour, Material::Plain, 5);
        prev = q;
    }
}

// Coal: a heap against the corner (height falling off from `peak` out to the ellipse ra x rd), a
// skin of lumps over it, lumps spilt past its foot and a black dust round it.
void coalHeap(MeshBuilder& mb, glm::vec2 peak, float ra, float rd, float height, glm::vec2 lo, glm::vec2 hi, uint64_t seed)
{
    Random r(seed);
    auto h = [&](float a, float d) {
        const float e = std::sqrt((a - peak.x) * (a - peak.x) / (ra * ra) + (d - peak.y) * (d - peak.y) / (rd * rd));
        if (e >= 1.0f)
            return 0.0f;
        const float n = 0.06f * std::sin(a * 9.1f + d * 3.7f) + 0.04f * std::sin(a * 4.3f - d * 11.0f);
        return std::max(0.0f, height * std::pow(1.0f - e, 0.85f) * (1.0f + n));
    };
    // The dust and the spill first, out past the heap.
    floorPatch(mb, peak.x + ra * 0.55f, peak.y + rd * 0.5f, ra * 0.85f, rd * 0.8f, {0.07f, 0.07f, 0.07f}, seed + 3);
    floorPatch(mb, peak.x + ra * 0.95f, peak.y + rd * 0.75f, ra * 0.4f, rd * 0.35f, {0.05f, 0.05f, 0.05f}, seed + 4, 0.003f);
    // The heap's body: a height field on a 0.12 m grid.
    const float step = 0.12f;
    for (float a = lo.x; a < hi.x - 1e-3f; a += step)
        for (float d = lo.y; d < hi.y - 1e-3f; d += step) {
            const float a1 = std::min(a + step, hi.x), d1 = std::min(d + step, hi.y);
            const float h00 = h(a, d), h10 = h(a1, d), h11 = h(a1, d1), h01 = h(a, d1);
            if (h00 + h10 + h11 + h01 <= 0.0f)
                continue;
            const float g = 0.045f + 0.025f * r.unit();
            faceQuad(mb, P(a, kt::F + h00, d), P(a1, kt::F + h10, d), P(a1, kt::F + h11, d1), P(a, kt::F + h01, d1), {0, 1, 0},
                     {g, g, g * 1.04f}, Material::Plain);
        }
    // Lumps over it: fist-sized and smaller, some glinting a little greyer.
    for (int i = 0; i < 420; ++i) {
        const float a = r.range(lo.x, hi.x), d = r.range(lo.y, hi.y);
        const float y = h(a, d);
        if (y <= 0.01f)
            continue;
        const float s = r.range(0.025f, 0.065f);
        const float g = r.chance(0.2f) ? r.range(0.12f, 0.16f) : r.range(0.04f, 0.08f);
        mb.ellipsoid(P(a, kt::F + y + s * 0.2f, d), {s * r.range(0.8f, 1.3f), s * r.range(0.6f, 0.9f), s * r.range(0.8f, 1.3f)},
                     {g, g, g * 1.05f}, Material::Plain, 6, 3);
    }
    // The spill: lumps rolled off the foot of the heap.
    for (int i = 0; i < 90; ++i) {
        const float ang = r.range(-0.3f, 1.9f), e = r.range(1.0f, 1.45f);
        const float a = peak.x + std::cos(ang) * ra * e, d = peak.y + std::sin(ang) * rd * e;
        if (a < lo.x || d < lo.y || (d > hi.y - 0.05f && a < 2.7f) || a > 3.45f)
            continue; // not through the bin's boards, not into the doorway
        const float s = r.range(0.02f, 0.05f), g = r.range(0.04f, 0.09f);
        mb.ellipsoid(P(a, kt::F + s * 0.4f, d), {s * 1.1f, s * 0.7f, s}, {g, g, g}, Material::Plain, 6, 3);
    }
}

// ---- Pictures on the speakeasy's walls: oils of our own (no people, no makes, no places one could name) ----

// A flat patch of paint on the wall plane a = wall, from (d0, y0) to (d1, y1); `z` lifts it off the canvas.
void dab(MeshBuilder& mb, float wall, float d0, float y0, float d1, float y1, const glm::vec3& c, float z)
{
    faceQuad(mb, P(wall + z, y0, d0), P(wall + z, y0, d1), P(wall + z, y1, d1), P(wall + z, y1, d0), {1, 0, 0}, c,
             Material::Plain);
}

// A round dab (a sun, a fruit, a puff of smoke).
void dabRound(MeshBuilder& mb, float wall, float d, float y, float rd, float ry, const glm::vec3& c, float z)
{
    const int n = 12;
    const glm::vec3 m = P(wall + z, y, d);
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        faceQuad(mb, m, P(wall + z, y + std::sin(t0) * ry, d + std::cos(t0) * rd), P(wall + z, y + std::sin(t1) * ry, d + std::cos(t1) * rd), m,
                 {1, 0, 0}, c, Material::Plain);
    }
}

// A picture from the speakeasy's sheet (Surfaces::speakeasy, tools/underground/make_speakeasy_sheet.py)
// on a flat quad: bl..tl the corners as seen (bottom left first), uv the cell (u0, v top, u1, v bottom).
// False when the sheet isn't there (the old flat colours stay then).
bool sheetQuad(MeshBuilder& mb, glm::vec3 bl, glm::vec3 br, glm::vec3 tr, glm::vec3 tl, glm::vec4 uv, const glm::vec3& c)
{
    const int layer = surfaces().speakeasy;
    if (layer < 0)
        return false;
    const glm::vec3 n = glm::normalize(glm::cross(br - bl, tl - bl));
    const glm::vec3 at[4] = {bl, br, tr, tl};
    const glm::vec2 t[4] = {{uv.x, uv.w}, {uv.z, uv.w}, {uv.z, uv.y}, {uv.x, uv.y}};
    const uint32_t base = uint32_t(mb.vertexCount());
    for (int k = 0; k < 4; ++k) {
        redline::Vertex v;
        v.position = at[k];
        v.normal = n;
        v.color = c;
        v.material = float(Material::Plain);
        v.uv = t[k];
        v.layer = float(layer);
        mb.vertex(v);
    }
    mb.addTriangle(base, base + 1, base + 2);
    mb.addTriangle(base, base + 2, base + 3);
    return true;
}

// Where each picture sits on the sheet (u0, v top, u1, v bottom).
constexpr glm::vec4 kSheetGilt{0.0f, 0.0f, 1.0f, 0.125f}, kSheetNorth{0.0f, 0.125f, 1.0f, 0.25f}, kSheetBack{0.0f, 0.25f, 1.0f, 0.375f};
constexpr glm::vec4 kSheetPainting[3] = {{0.0f, 0.375f, 0.5f, 0.6875f}, {0.5f, 0.375f, 1.0f, 0.6875f}, {0.0f, 0.6875f, 0.5f, 1.0f}};
// Mirror glass: the reflection a shade brighter than the room's own light gives a flat card.
const glm::vec3 kMirrorGlass{1.05f, 1.05f, 1.05f};

// A gilt frame and a painting on the west wall: 0 a lake at dusk with a sail, 1 a lake steamer
// off a breakwater, 2 a bowl of fruit.
void painting(MeshBuilder& mb, float wall, float d0, float d1, float y0, float y1, int scene, uint64_t seed)
{
    Random r(seed);
    const glm::vec3 gilt{0.42f, 0.32f, 0.15f};
    const float fw = 0.07f;
    S(mb, wall, y0 - fw, d0 - fw, wall + 0.045f, y0, d1 + fw, gilt);
    S(mb, wall, y1, d0 - fw, wall + 0.045f, y1 + fw, d1 + fw, gilt);
    S(mb, wall, y0, d0 - fw, wall + 0.045f, y1, d0, gilt);
    S(mb, wall, y0, d1, wall + 0.045f, y1, d1 + fw, gilt);
    S(mb, wall, y0 - fw + 0.015f, d0 - fw + 0.015f, wall + 0.055f, y0 - fw + 0.03f, d1 + fw - 0.015f, gilt * 1.25f); // the bead
    // The canvas, painted stroke by stroke and varnished, from the sheet; the flat dabs below if it's missing.
    if (sheetQuad(mb, P(wall + 0.02f, y0, d0), P(wall + 0.02f, y0, d1), P(wall + 0.02f, y1, d1), P(wall + 0.02f, y1, d0), kSheetPainting[scene],
                  glm::vec3(1.0f)))
        return;
    const float w = wall + 0.02f, W = d1 - d0, H = y1 - y0;
    auto at = [&](float u, float v) { return glm::vec2(d0 + u * W, y0 + v * H); };
    auto band = [&](float u0, float v0, float u1, float v1, glm::vec3 c, float z) {
        const glm::vec2 p = at(u0, v0), q = at(u1, v1);
        dab(mb, w, p.x, p.y, q.x, q.y, c, z);
    };
    if (scene == 0) {
        const glm::vec3 sky[] = {{0.12f, 0.13f, 0.24f}, {0.26f, 0.20f, 0.30f}, {0.52f, 0.30f, 0.28f}, {0.78f, 0.48f, 0.26f}};
        for (int k = 0; k < 4; ++k)
            band(0.0f, 1.0f - 0.13f * float(k + 1), 1.0f, 1.0f - 0.13f * float(k), sky[k], 0.001f);
        band(0.0f, 0.42f, 1.0f, 0.48f, {0.86f, 0.58f, 0.30f}, 0.001f);
        for (int k = 0; k < 9; ++k) // the far shore's trees, ragged
            band(0.11f * float(k), 0.42f, 0.11f * float(k) + 0.13f, 0.44f + r.range(0.01f, 0.07f), {0.08f, 0.08f, 0.10f}, 0.002f);
        band(0.0f, 0.0f, 1.0f, 0.42f, {0.16f, 0.17f, 0.25f}, 0.001f);
        band(0.55f, 0.05f, 0.62f, 0.41f, {0.55f, 0.36f, 0.24f}, 0.002f); // the low sun's path on the water
        const glm::vec2 s = at(0.6f, 0.47f);
        dabRound(mb, w, s.x, s.y, 0.035f * W, 0.035f * W, {0.95f, 0.72f, 0.38f}, 0.0025f);
        band(0.25f, 0.18f, 0.36f, 0.21f, {0.06f, 0.05f, 0.05f}, 0.003f); // a sailboat
        band(0.30f, 0.21f, 0.31f, 0.40f, {0.06f, 0.05f, 0.05f}, 0.003f);
        band(0.31f, 0.23f, 0.35f, 0.37f, {0.80f, 0.72f, 0.60f}, 0.003f);
    } else if (scene == 1) {
        band(0.0f, 0.55f, 1.0f, 1.0f, {0.56f, 0.60f, 0.62f}, 0.001f);
        band(0.0f, 0.38f, 1.0f, 0.55f, {0.66f, 0.64f, 0.56f}, 0.001f);
        band(0.0f, 0.0f, 1.0f, 0.38f, {0.20f, 0.28f, 0.30f}, 0.001f);
        band(0.0f, 0.30f, 0.45f, 0.36f, {0.34f, 0.30f, 0.27f}, 0.002f); // the breakwater and its light
        band(0.08f, 0.36f, 0.12f, 0.52f, {0.80f, 0.78f, 0.72f}, 0.002f);
        band(0.08f, 0.52f, 0.12f, 0.55f, {0.50f, 0.12f, 0.08f}, 0.002f);
        band(0.50f, 0.30f, 0.92f, 0.40f, {0.10f, 0.09f, 0.09f}, 0.002f); // the steamer's hull, upperworks, funnel
        band(0.56f, 0.40f, 0.86f, 0.47f, {0.86f, 0.84f, 0.78f}, 0.003f);
        band(0.66f, 0.47f, 0.71f, 0.62f, {0.18f, 0.14f, 0.12f}, 0.003f);
        band(0.66f, 0.57f, 0.71f, 0.60f, {0.62f, 0.20f, 0.10f}, 0.004f);
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 c = at(0.62f - 0.07f * float(k), 0.68f + 0.05f * float(k));
            dabRound(mb, w, c.x, c.y, (0.05f + 0.015f * float(k)) * W, (0.035f + 0.01f * float(k)) * W, glm::vec3(0.40f + 0.04f * float(k)),
                     0.003f + 0.0005f * float(k));
        }
        for (int k = 0; k < 6; ++k) // the chop
            band(r.unit() * 0.9f, 0.05f + 0.04f * float(k), r.unit() * 0.9f + 0.12f, 0.06f + 0.04f * float(k), {0.32f, 0.40f, 0.42f}, 0.002f);
    } else {
        band(0.0f, 0.0f, 1.0f, 1.0f, {0.10f, 0.08f, 0.07f}, 0.001f);
        band(0.0f, 0.0f, 1.0f, 0.28f, {0.30f, 0.18f, 0.10f}, 0.002f); // the table's edge
        const glm::vec2 b = at(0.5f, 0.36f);
        dabRound(mb, w, b.x, b.y, 0.30f * W, 0.11f * H, {0.62f, 0.60f, 0.52f}, 0.003f); // the bowl
        const glm::vec3 fruit[] = {{0.55f, 0.10f, 0.07f}, {0.72f, 0.50f, 0.12f}, {0.40f, 0.48f, 0.14f}, {0.62f, 0.30f, 0.08f}, {0.35f, 0.12f, 0.25f}};
        for (int k = 0; k < 6; ++k) {
            const glm::vec2 c = at(0.30f + 0.08f * float(k) + r.range(-0.02f, 0.02f), 0.47f + 0.07f * float(k % 2));
            dabRound(mb, w, c.x, c.y, 0.07f * W, 0.07f * W, fruit[k % 5], 0.004f + 0.0004f * float(k));
        }
        const glm::vec2 g = at(0.82f, 0.32f); // a pear lying on the table
        dabRound(mb, w, g.x, g.y, 0.06f * W, 0.08f * W, {0.66f, 0.62f, 0.22f}, 0.003f);
    }
}

// A little shaded lamp on a table: a turned brass foot, the stem, a pleated amber shade lit from inside.
void tableLamp(MeshBuilder& mb, glm::vec3 top)
{
    mb.loft({{top, 0.07f, 0.07f, kBrass * 0.8f}, {top + glm::vec3(0, 0.015f, 0), 0.068f, 0.068f, kBrass * 0.9f},
             {top + glm::vec3(0, 0.03f, 0), 0.03f, 0.03f, kBrass}, {top + glm::vec3(0, 0.045f, 0), 0.013f, 0.013f, kBrass}},
            {1, 0, 0}, {0, 0, -1}, 24, Material::Plain, true, true);
    cylinderAlong(mb, top + glm::vec3(0, 0.02f, 0), top + glm::vec3(0, 0.27f, 0), 0.012f, kBrass, Material::Plain, 10);
    const int n = 24;
    const glm::vec3 base = top + glm::vec3(0, 0.22f, 0);
    const float r0 = 0.12f, r1 = 0.06f, h = 0.12f;
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        const glm::vec3 a{std::cos(t0), 0, std::sin(t0)}, b{std::cos(t1), 0, std::sin(t1)};
        const glm::vec3 nr = glm::normalize((a + b) * 0.5f + glm::vec3(0, 0.5f, 0));
        const glm::vec3 pleat = (k % 2 ? glm::vec3(0.30f, 0.15f, 0.05f) : glm::vec3(0.26f, 0.13f, 0.045f));
        faceQuad(mb, base + a * r0, base + b * r0, base + b * r1 + glm::vec3(0, h, 0), base + a * r1 + glm::vec3(0, h, 0), nr, pleat,
                 Material::Emissive);
        faceQuad(mb, base + a * r1 + glm::vec3(0, h, 0), base + b * r1 + glm::vec3(0, h, 0), base + b * r0, base + a * r0, -nr,
                 glm::vec3(0.6f, 0.35f, 0.12f), Material::Emissive);
    }
}

} // namespace

std::vector<Site> makeCitySites(const World& w)
{
    std::vector<Site> out;
    Lot lot{};
    BlockPlan plan;
    if (findKellys(w, lot, plan))
        out.push_back(makeKellys(w, lot, plan));
    for (Site& t : makeFreightTunnels(w))
        out.push_back(std::move(t));
    for (Site& t : makeBatterySites(w))
        out.push_back(std::move(t));
    return out;
}

void buildSpeakeasy(MeshBuilder& mb, const World& w, const Site& s, bool far)
{
    using namespace kt;
    (void)w;
    if (far)
        return; // nothing of it shows from afar but the doors
    const Surfaces& sf = surfaces();
    const size_t first = mb.vertexCount();
    const bool tunnel = s.rooms.size() > 7;
    auto openingsFor = [&]() {
        std::vector<Box> o;
        o.push_back(PB(kHatchA0, C - 0.01f, kHatchD0, kHatchA1, 0.02f, kHatchD1)); // the hatch well through the vault's roof
        o.push_back(PB(10.95f, F, -0.1f, 12.15f, F + 2.15f, 0.35f));                // vault -> beer cellar
        o.push_back(PB(3.6f, F, 8.65f, 4.75f, F + 2.1f, 9.05f));                     // beer cellar -> boiler room
        o.push_back(PB(13.8f, F, 8.65f, 14.95f, F + 2.1f, 9.05f));                   // beer cellar -> storeroom
        o.push_back(PB(9.25f, F, 10.2f, 9.65f, F + 2.0f, 11.3f));                    // boiler room -> storeroom
        o.push_back(PB(13.9f, F, 16.55f, 15.3f, F + 2.2f, 16.95f));                  // storeroom -> passage (the shelf)
        o.push_back(PB(14.15f, F, 19.55f, 15.1f, F + 2.05f, 19.95f));                // passage -> speakeasy
        if (tunnel) {
            o.push_back(PB(1.0f, F, 25.25f, 1.85f, F + 1.86f, 25.65f)); // speakeasy -> coal tunnel
            o.push_back(PB(0.9f, F, 56.85f, 2.0f, F + 2.15f, 56.95f));  // tunnel -> coal hole
        }
        return o;
    };
    const std::vector<Box> openings = openingsFor();

    // ---- The sidewalk doors and the stair --------------------------------------------------
    Paint conc;
    conc.wallLow = kGrimeBand;
    conc.wallHigh = kRawConcrete;
    conc.ceiling = kRawConcrete;
    conc.floor = kFloorGrey;
    conc.dado = 0.0f;
    conc.wallTex = sf.concrete;
    conc.floorTex = sf.concrete;
    // The well under the leaves: concrete sides from the vault's roof up to the pavement.
    shell(mb, PB(kHatchA0, C, kHatchD0, kHatchA1, 0.0f, kHatchD1), openings, conc, false, (1u << 2) | (1u << 3));
    // The steel curb frame round the opening, flush with the pavement.
    for (const glm::vec4& r : {glm::vec4(kHatchA0 - 0.06f, kHatchD0 - 0.06f, kHatchA1 + 0.06f, kHatchD0),
                               glm::vec4(kHatchA0 - 0.06f, kHatchD1, kHatchA1 + 0.06f, kHatchD1 + 0.06f),
                               glm::vec4(kHatchA0 - 0.06f, kHatchD0, kHatchA0, kHatchD1), glm::vec4(kHatchA1, kHatchD0, kHatchA1 + 0.06f, kHatchD1)})
        S(mb, r.x, -0.12f, r.y, r.z, 0.003f, r.w, kSteel * 0.9f);
    // The stair: 13 risers down toward -a, each tread a solid block (nothing under a stair to fall into).
    for (int i = 0; i < 12; ++i) {
        const float y = -kRiser * float(i + 1);
        const float aHi = kOa - kTread * float(i), aLo = kOa - kTread * float(i + 1);
        S(mb, aLo, F, kHatchD0 + 0.02f, aHi, y, kHatchD1 - 0.02f, kFloorGrey, sf.concrete);
        S(mb, aLo + kTread - 0.035f, y - 0.002f, kHatchD0 + 0.02f, aHi, y + 0.004f, kHatchD1 - 0.02f, kSteel * 1.2f); // steel nosing
    }
    S(mb, kOa, -0.32f, kHatchD0, kHatchA1, -0.001f, kHatchD1, kRawConcrete, sf.concrete); // the top landing, under the curb
    // A pipe handrail on the wall side, starting below the pavement (nothing sticks up when the leaves are shut).
    const float railD = kHatchD1 - 0.06f, railA0 = kOa - kTread * 5.0f, railA1 = kOa - kTread * 12.0f;
    for (float a : {railA0, kOa - kTread * 8.5f, railA1}) {
        const float stepY = -kRiser * std::ceil((kOa - a) / kTread);
        cylinderAlong(mb, P(a, stepY, railD), P(a, stepY + 0.9f, railD), 0.016f, kSteel, Material::Plain, 6);
    }
    cylinderAlong(mb, P(railA0, -kRiser * 5.0f + 0.9f, railD), P(railA1, -kRiser * 12.0f + 0.9f, railD), 0.021f, kSteel, Material::Plain, 8);

    // ---- The vault under the sidewalk: brick jack arches on steel beams, prism lights --------
    {
        Paint v = conc;
        v.wallLow = kGrimeBand * 1.1f;
        v.wallHigh = glm::vec3(0.86f, 0.70f, 0.62f);
        v.dado = 0.5f;
        v.wallTex = sf.brickRed;
        shell(mb, PB(10.6f, F, -3.6f, 16.6f, C, -0.05f), openings, v, false, 1u << 3);
        // The roof: steel beams across, every 1.5 m, with shallow brick arches between (three facets each).
        for (float a = 10.6f; a < 16.6f - 0.01f; a += 1.5f) {
            const float a1 = std::min(a + 1.5f, 16.6f);
            const float rise = 0.12f;
            const float mid0 = a + (a1 - a) * 0.3f, mid1 = a + (a1 - a) * 0.7f;
            const float yS = C - 0.02f, yT = C + rise - 0.02f;
            const bool hatchHere = a1 > kHatchA0 && a < kHatchA1;
            auto facet = [&](float x0, float y0, float x1, float y1, float dd0, float dd1) {
                const glm::vec3 n = glm::normalize(glm::vec3(-(y1 - y0), x1 - x0, 0.0f)) * -1.0f;
                mb.texture = sf.brickRed;
                faceQuad(mb, P(x0, y0, dd0), P(x1, y1, dd0), P(x1, y1, dd1), P(x0, y0, dd1), n, glm::vec3(0.86f, 0.72f, 0.64f),
                         Material::Plain);
                mb.texture = -1;
            };
            auto arch = [&](float dd0, float dd1) {
                facet(a, yS, mid0, yT, dd0, dd1);
                facet(mid0, yT, mid1, yT, dd0, dd1);
                facet(mid1, yT, a1, yS, dd0, dd1);
            };
            if (hatchHere) {
                arch(-3.6f, kHatchD0);
                arch(kHatchD1, -0.05f);
            } else {
                arch(-3.6f, -0.05f);
            }
            if (a1 > kHatchA0 - 0.1f && a1 < kHatchA1 + 0.1f) { // framed round the stair's opening
                S(mb, a1 - 0.05f, C - 0.14f, -3.6f, a1 + 0.05f, C + 0.02f, kHatchD0, kSteel * 0.75f);
                S(mb, a1 - 0.05f, C - 0.14f, kHatchD1, a1 + 0.05f, C + 0.02f, -0.05f, kSteel * 0.75f);
            } else {
                S(mb, a1 - 0.05f, C - 0.14f, -3.6f, a1 + 0.05f, C + 0.02f, -0.05f, kSteel * 0.75f);
            }
        }
        // The brick carried up to the arches' crowns round the walls, so no gap shows over them.
        const glm::vec3 fill{0.86f, 0.72f, 0.64f};
        S(mb, 10.6f, C - 0.01f, -3.62f, 16.6f, C + 0.16f, -3.6f, fill, sf.brickRed);
        S(mb, 10.6f, C - 0.01f, -0.05f, 16.6f, C + 0.16f, -0.03f, fill, sf.brickRed);
        S(mb, 10.58f, C - 0.01f, -3.6f, 10.6f, C + 0.16f, -0.05f, fill, sf.brickRed);
        S(mb, 16.6f, C - 0.01f, -3.6f, 16.62f, C + 0.16f, -0.05f, fill, sf.brickRed);
        // The trimmers along the opening's long sides, carrying the cut beams.
        for (float d : {kHatchD0 - 0.1f, kHatchD1})
            S(mb, kHatchA0 - 0.05f, C - 0.14f, d, kHatchA1, C + 0.02f, d + 0.1f, kSteel * 0.75f);
        // Prism lights: a cast-iron grid of glass lenses let the day in through the sidewalk.
        const float pa0 = 10.9f, pa1 = 13.3f, pd0 = -2.85f, pd1 = -1.95f;
        S(mb, pa0, -0.008f, pd0, pa1, 0.004f, pd1, kCastIron * 1.4f);
        S(mb, pa0, C + 0.02f, pd0, pa1, C + 0.1f, pd1, kCastIron);
        for (float a = pa0 + 0.075f; a < pa1; a += 0.15f)
            for (float d = pd0 + 0.075f; d < pd1; d += 0.15f) {
                mb.cylinder(P(a, 0.003f, d), 0.036f, 0.0035f, {0.50f, 0.47f, 0.58f}, Material::Plain, 8); // lilac with age
                mb.cylinder(P(a, C - 0.01f, d), 0.03f, 0.025f, {0.95f, 0.9f, 1.05f}, Material::Plain, 8);
            }
        // An old delivery chute and empty crates.
        for (int k = 0; k < 3; ++k)
            S(mb, 10.7f, F + 0.32f * float(k), -3.5f, 11.3f, F + 0.32f * float(k) + 0.3f, -3.0f, glm::vec3(0.55f, 0.45f, 0.36f) * (0.9f + 0.05f * float(k)), sf.wood);
    }

    // ---- Walls and ceilings of the cellars ---------------------------------------------------
    Paint wash;
    wash.wallLow = kGrimeBand;
    wash.wallHigh = kWhitewash * glm::vec3(1.05f, 1.0f, 0.95f);
    wash.floor = kFloorGrey;
    wash.dado = 0.35f;
    wash.wallTex = sf.brickRed;
    wash.floorTex = sf.concrete;
    shell(mb, PB(0.35f, F, 0.3f, 17.15f, C, 8.7f), openings, wash, false, 1u << 3);
    joistCeiling(mb, 0.35f, 0.3f, 17.15f, 8.7f, C, sf.wood);
    Paint boiler = wash;
    boiler.wallHigh = glm::vec3(0.82f, 0.62f, 0.52f); // bare brick, sooty
    boiler.wallLow = glm::vec3(0.30f, 0.27f, 0.25f);
    boiler.dado = 0.6f;
    shell(mb, PB(0.35f, F, 9.0f, 9.3f, C, 16.6f), openings, boiler, false, 1u << 3);
    joistCeiling(mb, 0.35f, 9.0f, 9.3f, 16.6f, C, sf.wood);
    shell(mb, PB(9.6f, F, 9.0f, 17.15f, C, 16.6f), openings, wash, false, 1u << 3);
    joistCeiling(mb, 9.6f, 9.0f, 17.15f, 16.6f, C, sf.wood);
    Paint pass = boiler;
    pass.wallHigh = glm::vec3(0.78f, 0.60f, 0.50f);
    shell(mb, PB(13.9f, F, 16.9f, 15.3f, C, 19.6f), openings, pass, false, 1u << 3);
    joistCeiling(mb, 13.9f, 16.9f, 15.3f, 19.6f, C, sf.wood);
    // The doorways' reveals through the brick.
    for (size_t i = 1; i < openings.size(); ++i)
        reveal(mb, openings[i], glm::vec3(0.52f, 0.40f, 0.34f), sf.brickRed);
    // Cast-iron columns under the main beam down the beer cellar, a steel beam over them.
    for (float a : {4.6f, 8.75f, 12.9f}) {
        mb.cylinder(P(a, F, 4.5f), 0.14f, 0.12f, kCastIron, Material::Plain, 12);
        cylinderAlong(mb, P(a, F + 0.12f, 4.5f), P(a, C - 0.3f, 4.5f), 0.1f, kCastIron * 1.2f, Material::Plain, 12);
        S(mb, a - 0.17f, C - 0.32f, 4.33f, a + 0.17f, C - 0.24f, 4.67f, kCastIron);
    }
    S(mb, 0.35f, C - 0.3f, 4.38f, 17.15f, C - 0.0f, 4.62f, kSteel * 0.8f);

    // ---- The beer cellar --------------------------------------------------------------------
    {
        // Keg racks along the west wall: two tiers of kegs on their sides, timber rails.
        for (int tier = 0; tier < 2; ++tier) {
            const float y = F + 0.12f + float(tier) * 0.62f;
            S(mb, 0.52f, y - 0.1f, 0.6f, 0.62f, y, 7.9f, kJoist * 1.2f, sf.wood);
            S(mb, 0.98f, y - 0.1f, 0.6f, 1.08f, y, 7.9f, kJoist * 1.2f, sf.wood);
            for (float d = 1.0f; d < 7.6f; d += 0.66f)
                keg(mb, P(0.8f, y, d), false, hashOf(s.id, 100 + tier, uint64_t(d * 10.0f)));
        }
        for (float d : {0.7f, 7.9f})
            for (float a : {0.57f, 1.03f})
                S(mb, a - 0.05f, F, d - 0.05f, a + 0.05f, F + 0.75f, d + 0.05f, kJoist * 1.2f, sf.wood);
        // Upright kegs waiting by the door, two on a sack truck.
        for (int i = 0; i < 5; ++i)
            keg(mb, P(6.4f + 0.55f * float(i % 3), F, 1.0f + 0.55f * float(i / 3)), true, hashOf(s.id, 200 + i));
        // The walk-in cooler in the front corner, east of the vault's door: oak-faced in framed panels,
        // a heavy door on the west side with a lever latch and three strap hinges, a dial thermometer.
        {
            const glm::vec3 oak{0.46f, 0.33f, 0.21f}, stile = oak * 0.78f;
            const float ca0 = 13.6f, cd1 = 3.6f, top = C - 0.02f;
            S(mb, ca0, F, 0.35f, 17.1f, top, cd1, oak * 0.85f, sf.wood);
            // Framed panels on the west face (either side of the door) and the north face.
            auto panelsAlongD = [&](float e0, float e1) {
                for (float y : {F + 0.12f, F + 1.0f, top - 0.18f})
                    S(mb, ca0 - 0.03f, y, e0, ca0, y + 0.09f, e1, stile, sf.wood);
                for (float e = e0; e <= e1 + 0.01f; e += (e1 - e0) / 2.0f)
                    S(mb, ca0 - 0.03f, F + 0.12f, std::max(e0, e - 0.045f), ca0, top - 0.09f, std::min(e1, e + 0.045f), stile, sf.wood);
            };
            panelsAlongD(0.4f, 1.3f);
            panelsAlongD(2.7f, cd1 - 0.05f);
            for (float y : {F + 0.12f, F + 1.0f, top - 0.18f})
                S(mb, ca0, y, cd1, 17.1f, y + 0.09f, cd1 + 0.03f, stile, sf.wood);
            for (float a = ca0 + 0.05f; a < 17.1f; a += 0.86f)
                S(mb, a, F + 0.12f, cd1, a + 0.09f, top - 0.09f, cd1 + 0.03f, stile, sf.wood);
            S(mb, ca0 - 0.06f, top - 0.1f, 0.35f, ca0, top, cd1 + 0.06f, oak * 0.65f, sf.wood); // the cornice
            S(mb, ca0 - 0.06f, top - 0.1f, cd1, 17.1f, top, cd1 + 0.06f, oak * 0.65f, sf.wood);
            // The door: thick, in a heavy frame, its own panels.
            S(mb, ca0 - 0.1f, F, 1.3f, ca0, F + 2.08f, 1.38f, stile * 0.9f, sf.wood);
            S(mb, ca0 - 0.1f, F, 2.62f, ca0, F + 2.08f, 2.7f, stile * 0.9f, sf.wood);
            S(mb, ca0 - 0.1f, F + 2.0f, 1.3f, ca0, F + 2.08f, 2.7f, stile * 0.9f, sf.wood);
            S(mb, ca0 - 0.09f, F + 0.02f, 1.38f, ca0 - 0.02f, F + 2.0f, 2.62f, oak * 1.05f, sf.wood);
            for (float y : {F + 0.15f, F + 1.05f, F + 1.85f})
                S(mb, ca0 - 0.12f, y, 1.42f, ca0 - 0.09f, y + 0.08f, 2.58f, stile, sf.wood);
            // Strap hinges on the north edge, the lever latch and its keeper on the south.
            for (float y : {F + 0.35f, F + 1.0f, F + 1.65f}) {
                S(mb, ca0 - 0.125f, y, 1.32f, ca0 - 0.095f, y + 0.07f, 1.95f, kCastIron * 1.4f);
                cylinderAlong(mb, P(ca0 - 0.12f, y - 0.02f, 1.34f), P(ca0 - 0.12f, y + 0.09f, 1.34f), 0.02f, kCastIron * 1.6f, Material::Plain, 6);
            }
            S(mb, ca0 - 0.14f, F + 0.98f, 2.3f, ca0 - 0.1f, F + 1.2f, 2.42f, kBrass * 0.9f);
            cylinderAlong(mb, P(ca0 - 0.15f, F + 1.12f, 2.36f), P(ca0 - 0.15f, F + 1.12f, 2.05f), 0.016f, kBrass, Material::Plain, 6);
            S(mb, ca0 - 0.13f, F + 1.0f, 2.7f, ca0 - 0.1f, F + 1.2f, 2.82f, kBrass * 0.7f);
            // The dial thermometer by the door, a chalk tally board.
            cylinderAlong(mb, P(ca0 - 0.02f, F + 1.55f, 3.05f), P(ca0 - 0.05f, F + 1.55f, 3.05f), 0.07f, kBrass, Material::Plain, 14);
            cylinderAlong(mb, P(ca0 - 0.05f, F + 1.55f, 3.05f), P(ca0 - 0.052f, F + 1.55f, 3.05f), 0.06f, {0.90f, 0.88f, 0.80f}, Material::Plain, 14);
            S(mb, ca0 - 0.055f, F + 1.55f, 3.04f, ca0 - 0.053f, F + 1.6f, 3.06f, {0.1f, 0.1f, 0.1f});
            S(mb, ca0 - 0.03f, F + 1.15f, 0.6f, ca0 - 0.01f, F + 1.65f, 1.15f, {0.08f, 0.09f, 0.08f});
            for (int k = 0; k < 9; ++k) // the tally: kegs in, kegs out
                S(mb, ca0 - 0.035f, F + 1.5f - 0.04f * float(k / 5) - (k % 5 == 4 ? 0.0f : 0.0f), 0.68f + 0.035f * float(k % 5),
                  ca0 - 0.031f, F + 1.58f - 0.04f * float(k / 5), 0.69f + 0.035f * float(k % 5), {0.80f, 0.80f, 0.76f});
        }
        // The beer lines: bare copper, four side by side out of the cooler's wall, clipped under the
        // joists to the taps' risers by the bar's place upstairs; a drip loop where they leave.
        {
            const glm::vec3 copper{0.25f, 0.135f, 0.075f}; // old copper, dulled
            const float y = C - 0.31f;
            for (int i = 0; i < 4; ++i) {
                const float d = 2.95f + 0.06f * float(i);
                cylinderAlong(mb, P(13.62f, y - 0.35f, d), P(13.3f, y - 0.35f, d), 0.012f, copper, Material::Plain, 6);
                cylinderAlong(mb, P(13.3f, y - 0.35f, d), P(13.1f, y, d), 0.012f, copper, Material::Plain, 6);
                cylinderAlong(mb, P(13.1f, y, d), P(6.0f, y, d), 0.012f, copper, Material::Plain, 6);
                cylinderAlong(mb, P(6.0f, y, d), P(6.0f, C + 0.02f, d), 0.012f, copper, Material::Plain, 6);
            }
            S(mb, 13.6f, y - 0.42f, 2.88f, 13.64f, y - 0.28f, 3.2f, kCastIron * 1.4f); // the gland plate
            for (float a = 12.4f; a > 6.3f; a -= 0.81f) // clips on every second joist
                S(mb, a - 0.02f, y - 0.025f, 2.9f, a + 0.02f, C - 0.24f, 3.18f, kCastIron * 1.5f);
        }
        // A water main along the north wall with a gate valve, down to the slop sink and the hose bib.
        pipeRun(mb, P(0.5f, C - 0.45f, 0.42f), P(13.5f, C - 0.45f, 0.42f), 0.03f, {0.36f, 0.35f, 0.33f});
        handwheel(mb, P(2.0f, C - 0.45f, 0.5f), {0, 0, -1}, 0.07f);
        // Electric: a conduit along the main beam to the bulbs, a switch box by the vault's door.
        cylinderAlong(mb, P(0.5f, C - 0.33f, 4.3f), P(17.0f, C - 0.33f, 4.3f), 0.011f, kSteel * 0.8f, Material::Plain, 5);
        S(mb, 12.3f, F + 1.3f, 0.3f, 12.55f, F + 1.62f, 0.4f, kSteel * 0.7f);
        cylinderAlong(mb, P(12.42f, F + 1.62f, 0.36f), P(12.42f, C, 0.36f), 0.011f, kSteel * 0.8f, Material::Plain, 5);
        // The slop sink on the south wall: glazed fireclay, a brass tap, a bucket and brush under it.
        {
            S(mb, 9.8f, F + 0.62f, 8.1f, 10.75f, F + 0.86f, 8.68f, {0.56f, 0.54f, 0.49f}); // crazed and yellowed
            S(mb, 9.87f, F + 0.84f, 8.17f, 10.68f, F + 0.87f, 8.62f, {0.32f, 0.31f, 0.29f}); // its well, stained
            for (float a : {9.85f, 10.7f})
                S(mb, a - 0.03f, F, 8.5f, a + 0.03f, F + 0.62f, 8.62f, kCastIron * 1.3f);
            pipeRun(mb, P(10.3f, C - 0.45f, 8.6f), P(10.3f, F + 1.15f, 8.6f), 0.015f, kBrass * 0.8f, 2.0f);
            cylinderAlong(mb, P(10.3f, F + 1.15f, 8.6f), P(10.3f, F + 1.12f, 8.45f), 0.014f, kBrass, Material::Plain, 6);
            handwheel(mb, P(10.3f, F + 1.2f, 8.58f), {0, 1, 0}, 0.035f);
            mb.cylinder(P(10.25f, F, 8.3f), 0.15f, 0.3f, {0.42f, 0.44f, 0.43f}, Material::Plain, 12);
            mb.cylinder(P(10.25f, F + 0.29f, 8.3f), 0.155f, 0.015f, {0.30f, 0.31f, 0.30f}, Material::Plain, 12);
            S(mb, 10.55f, F, 7.9f, 10.95f, F + 0.06f, 8.05f, {0.55f, 0.42f, 0.28f}, sf.wood); // a scrubbing brush
        }
        // The hose on its hook by the sink and its tail across to the drain.
        hoseCoil(mb, P(11.25f, F + 1.25f, 8.66f), {0, 0, 1}, {0.16f, 0.20f, 0.15f});
        hoseOnFloor(mb, {11.25f, 8.4f}, {8.9f, 6.2f}, {0.16f, 0.20f, 0.15f}, hashOf(s.id, 61));
        floorDrain(mb, 8.75f, 6.2f, hashOf(s.id, 62));
        // Wet patches and old rings where kegs stood and lines were drained.
        floorPatch(mb, 8.3f, 6.6f, 1.1f, 0.7f, {0.36f, 0.35f, 0.33f}, hashOf(s.id, 63));
        floorPatch(mb, 7.0f, 1.6f, 0.6f, 0.45f, {0.40f, 0.37f, 0.33f}, hashOf(s.id, 64));
        floorPatch(mb, 3.0f, 5.5f, 0.5f, 0.8f, {0.42f, 0.40f, 0.37f}, hashOf(s.id, 65));
        floorPatch(mb, 12.9f, 2.4f, 0.45f, 0.5f, {0.38f, 0.36f, 0.33f}, hashOf(s.id, 66));
        // A sack truck parked by the upright kegs, a second stack of empties by the boiler-room door.
        {
            const glm::vec3 red{0.36f, 0.10f, 0.07f};
            for (float a : {8.35f, 8.75f})
                cylinderAlong(mb, P(a, F + 0.12f, 1.65f), P(a, F + 1.25f, 1.95f), 0.016f, red, Material::Plain, 6);
            cylinderAlong(mb, P(8.3f, F + 1.25f, 1.95f), P(8.8f, F + 1.25f, 1.95f), 0.016f, red, Material::Plain, 6);
            S(mb, 8.3f, F, 1.45f, 8.8f, F + 0.012f, 1.7f, kSteel * 0.45f);
            for (float a : {8.22f, 8.88f}) {
                cylinderAlong(mb, P(a - 0.03f, F + 0.12f, 1.72f), P(a + 0.03f, F + 0.12f, 1.72f), 0.12f, {0.08f, 0.08f, 0.08f}, Material::Plain, 12);
                cylinderAlong(mb, P(a - 0.035f, F + 0.12f, 1.72f), P(a + 0.035f, F + 0.12f, 1.72f), 0.05f, red, Material::Plain, 8);
            }
        }
        for (int i = 0; i < 7; ++i) {
            const float a = 5.3f + 0.47f * float(i % 2), y = F + 0.3f * float(i / 2), d = 7.75f + (i % 3 == 2 ? 0.05f : 0.0f);
            S(mb, a, y, d, a + 0.45f, y + 0.29f, d + 0.35f, kWood * (0.9f + 0.07f * float(i % 3)), sf.wood);
        }
        // Shelving on the south wall: spare taps and couplers, tins of line cleaner, rags, a crate of glasses.
        shelves(mb, P(6.2f, F, 8.66f), P(8.9f, F + 1.8f, 8.2f), 4, hashOf(s.id, 67), kMixed, {0, 0, 1});
        // CO2 cylinders chained to the wall, the regulator.
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 base = P(12.4f - 0.3f * float(i), F, 8.45f);
            mb.cylinder(base, 0.11f, 1.3f, {0.30f, 0.32f, 0.30f}, Material::Plain, 12);
            mb.ellipsoid(base + glm::vec3(0, 1.3f, 0), {0.11f, 0.06f, 0.11f}, {0.30f, 0.32f, 0.30f}, Material::Plain, 10, 5);
        }
        cylinderAlong(mb, P(11.9f, F + 0.95f, 8.67f), P(12.6f, F + 0.95f, 8.67f), 0.008f, kSteel, Material::Plain, 4);
        // Crates of empties stacked by the vault doorway.
        for (int i = 0; i < 6; ++i) {
            const float a = 8.2f + 0.47f * float(i % 3), y = F + 0.3f * float(i / 3);
            S(mb, a, y, 0.4f, a + 0.45f, y + 0.29f, 0.75f, kWood * 1.05f, sf.wood);
            for (int b = 0; b < 3; ++b)
                mb.cylinder(P(a + 0.08f + 0.14f * float(b), y + 0.29f, 0.57f), 0.03f, 0.04f, {0.22f, 0.13f, 0.05f}, Material::Plain, 6);
        }
    }

    // ---- The boiler room --------------------------------------------------------------------
    {
        // The sectional boiler (cast iron, firebox door, the flue up into the chimney breast).
        const glm::vec3 bf = P(4.6f, F, 13.6f);
        if (!prop(mb, "boiler", bf, {0, 0, 1})) {
            S(mb, 3.6f, F, 12.2f, 5.6f, F + 1.6f, 15.0f, kCastIron * 1.3f);
            for (float d = 12.4f; d < 15.0f; d += 0.3f)
                S(mb, 3.55f, F + 0.15f, d, 5.65f, F + 1.5f, d + 0.06f, kCastIron);
            S(mb, 4.2f, F + 0.35f, 11.96f, 5.0f, F + 0.95f, 12.2f, kCastIron * 0.6f);
        }
        cylinderAlong(mb, P(4.6f, F + 1.55f, 14.6f), P(4.6f, C - 0.6f, 14.6f), 0.18f, kCastIron * 1.1f, Material::Plain, 12);
        cylinderAlong(mb, P(4.6f, C - 0.6f, 14.6f), P(4.6f, C - 0.6f, 16.5f), 0.18f, kCastIron * 1.1f, Material::Plain, 12);
        S(mb, 3.4f, F, 16.15f, 5.8f, C, 16.58f, glm::vec3(0.62f, 0.42f, 0.34f), sf.brickRed); // the chimney breast
        // Steam mains up from the boiler's top, lagged in old canvas gone the colour of the room, banded
        // every few feet, a gate valve on each.
        const glm::vec3 lag{0.36f, 0.34f, 0.30f}, lagBand{0.20f, 0.19f, 0.17f};
        for (float a : {3.9f, 5.3f}) {
            pipeRun(mb, P(a, F + 1.5f, 13.0f), P(a, C - 0.3f, 13.0f), 0.075f, lag, 0.45f, lagBand);
            mb.ellipsoid(P(a, C - 0.3f, 13.0f), glm::vec3(0.085f), lag * 0.95f, Material::Plain, 10, 5); // the elbow
            pipeRun(mb, P(a, C - 0.3f, 13.0f), P(a, C - 0.3f, 9.3f), 0.075f, lag, 0.6f, lagBand);
            handwheel(mb, P(a + 0.16f, F + 1.95f, 13.0f), {1, 0, 0}, 0.11f);
            S(mb, a + 0.07f, F + 1.9f, 12.94f, a + 0.11f, F + 2.0f, 13.06f, kCastIron); // the valve's bonnet
        }
        // The expansion tank slung under the joists, on straps; the hot-water tank by the east wall.
        cylinderAlong(mb, P(6.3f, C - 0.55f, 15.6f), P(8.6f, C - 0.55f, 15.6f), 0.26f, {0.30f, 0.30f, 0.28f}, Material::Plain, 16);
        for (float a : {6.6f, 8.3f})
            S(mb, a - 0.025f, C - 0.82f, 15.33f, a + 0.025f, C - 0.24f, 15.87f, kCastIron * 1.4f);
        pipeRun(mb, P(6.3f, C - 0.55f, 15.6f), P(5.0f, C - 0.55f, 15.6f), 0.025f, {0.36f, 0.35f, 0.33f}, 2.0f);
        mb.cylinder(P(8.55f, F, 14.2f), 0.32f, 1.55f, {0.34f, 0.36f, 0.33f}, Material::Plain, 16);
        mb.ellipsoid(P(8.55f, F + 1.55f, 14.2f), {0.32f, 0.1f, 0.32f}, {0.34f, 0.36f, 0.33f}, Material::Plain, 14, 4);
        pipeRun(mb, P(8.55f, F + 1.62f, 14.2f), P(8.55f, C - 0.4f, 14.2f), 0.022f, kCopper * 0.8f, 2.0f);
        handwheel(mb, P(8.55f, F + 0.4f, 13.86f), {0, 0, 1}, 0.05f);
        floorPatch(mb, 8.4f, 13.7f, 0.35f, 0.3f, {0.30f, 0.20f, 0.13f}, hashOf(s.id, 71)); // a rusty weep from its drain cock
        // The coal chute from the sidewalk's coal plate, down into the bin.
        {
            const glm::vec3 a = P(0.75f, C - 0.05f, 9.15f), b = P(1.35f, F + 1.2f, 10.0f);
            const glm::vec3 run = b - a, side = glm::normalize(glm::cross(run, glm::vec3(0, 1, 0))) * 0.22f;
            const glm::vec3 down = glm::normalize(glm::cross(side, run)) * 0.0f + glm::vec3(0, -0.02f, 0);
            faceQuad(mb, a - side + down, a + side + down, b + side + down, b - side + down, {0, 1, 0}, kSteel * 0.6f, Material::Plain);
            faceQuad(mb, a - side, b - side, b - side + glm::vec3(0, 0.12f, 0), a - side + glm::vec3(0, 0.12f, 0), -side, kSteel * 0.55f, Material::Plain);
            faceQuad(mb, a + side, b + side, b + side + glm::vec3(0, 0.12f, 0), a + side + glm::vec3(0, 0.12f, 0), side, kSteel * 0.55f, Material::Plain);
        }
        // The coal bin: plank walls, the heap of lumps with its dust and spill, a shovel and a scuttle.
        S(mb, 0.4f, F, 9.05f, 0.5f, F + 1.2f, 12.0f, glm::vec3(0.40f, 0.33f, 0.26f), sf.wood);
        S(mb, 0.4f, F, 11.9f, 2.6f, F + 1.2f, 12.0f, glm::vec3(0.40f, 0.33f, 0.26f), sf.wood);
        for (float y : {F + 0.35f, F + 0.8f})
            S(mb, 2.5f, y, 11.85f, 2.6f, y + 0.08f, 12.05f, glm::vec3(0.34f, 0.28f, 0.22f), sf.wood);
        coalHeap(mb, {0.9f, 9.6f}, 2.1f, 2.5f, 1.05f, {0.5f, 9.05f}, {3.2f, 11.9f}, hashOf(s.id, 72));
        cylinderAlong(mb, P(2.95f, F + 0.02f, 10.9f), P(3.15f, F + 1.0f, 11.3f), 0.015f, glm::vec3(0.45f, 0.36f, 0.25f), Material::Plain, 5);
        S(mb, 2.82f, F, 10.66f, 3.08f, F + 0.04f, 10.98f, kSteel);
        mb.cylinder(P(3.4f, F, 11.6f), 0.17f, 0.32f, {0.13f, 0.13f, 0.13f}, Material::Plain, 12); // the scuttle
        mb.ellipsoid(P(3.4f, F + 0.32f, 11.6f), {0.14f, 0.05f, 0.14f}, {0.06f, 0.06f, 0.06f}, Material::Plain, 8, 3);
        // Coal dust trodden from the bin to the fire door, ash by the ash pit.
        floorPatch(mb, 3.3f, 11.3f, 0.9f, 0.55f, {0.16f, 0.15f, 0.14f}, hashOf(s.id, 73));
        floorPatch(mb, 4.5f, 11.8f, 0.7f, 0.35f, {0.20f, 0.19f, 0.18f}, hashOf(s.id, 74));
        floorPatch(mb, 4.6f, 11.6f, 0.4f, 0.2f, {0.42f, 0.41f, 0.38f}, hashOf(s.id, 75), 0.003f);
        floorDrain(mb, 6.3f, 12.6f, hashOf(s.id, 76));
        // The ash cans, galvanised and dented.
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 c = P(7.0f + 0.55f * float(i), F, 15.9f);
            mb.cylinder(c, 0.24f, 0.68f, glm::vec3(0.17f, 0.17f, 0.16f) * (0.9f + 0.12f * float(i)), Material::Plain, 14);
            for (float y : {0.2f, 0.45f})
                mb.cylinder(c + glm::vec3(0, y, 0), 0.245f, 0.03f, glm::vec3(0.12f, 0.12f, 0.115f), Material::Plain, 14);
            if (i != 1)
                mb.ellipsoid(c + glm::vec3(0, 0.66f, 0), {0.2f, 0.06f, 0.2f}, {0.14f, 0.14f, 0.13f}, Material::Plain, 10, 4);
            else
                mb.ellipsoid(c + glm::vec3(0, 0.6f, 0), {0.21f, 0.08f, 0.21f}, {0.40f, 0.39f, 0.36f}, Material::Plain, 10, 4); // full of ash, lid off
        }
        // Shelving on the east wall: oil cans, tins of boiler compound, rags, spare gauge glasses.
        shelves(mb, P(8.93f, F, 15.2f), P(9.28f, F + 1.8f, 11.7f), 4, hashOf(s.id, 77), kMixed, {-1, 0, 0});
        // An old kitchen chair by the boiler for the man who stokes it.
        chair(mb, P(2.6f, F, 13.9f), glm::normalize(P(1.0f, 0.0f, -0.6f)), glm::vec3(0.36f, 0.27f, 0.2f), sf.wood);
        // A workbench and a vise.
        S(mb, 7.6f, F + 0.85f, 9.1f, 9.2f, F + 0.9f, 9.8f, glm::vec3(0.45f, 0.38f, 0.30f), sf.wood);
        for (float a : {7.65f, 9.1f})
            S(mb, a, F, 9.15f, a + 0.06f, F + 0.85f, 9.75f, glm::vec3(0.40f, 0.33f, 0.26f), sf.wood);
        S(mb, 8.9f, F + 0.9f, 9.15f, 9.1f, F + 1.05f, 9.35f, kSteel);
        // A board of tools over it: wrenches, a saw, a hammer, a coil of wire; on the bench a pipe wrench and an oil can.
        S(mb, 7.65f, F + 1.05f, 9.0f, 9.15f, F + 1.85f, 9.03f, glm::vec3(0.42f, 0.36f, 0.27f), sf.wood);
        for (int k = 0; k < 4; ++k)
            S(mb, 7.8f + 0.1f * float(k), F + 1.45f - 0.05f * float(k), 9.03f, 7.83f + 0.1f * float(k), F + 1.75f, 9.05f, kSteel * 0.7f);
        S(mb, 8.3f, F + 1.15f, 9.03f, 8.95f, F + 1.32f, 9.045f, {0.55f, 0.56f, 0.55f}); // the saw blade
        S(mb, 8.85f, F + 1.15f, 9.03f, 9.0f, F + 1.32f, 9.07f, glm::vec3(0.45f, 0.34f, 0.22f), sf.wood);
        cylinderAlong(mb, P(8.4f, F + 1.75f, 9.06f), P(8.4f, F + 1.45f, 9.06f), 0.012f, glm::vec3(0.45f, 0.34f, 0.22f), Material::Plain, 5);
        S(mb, 8.33f, F + 1.73f, 9.04f, 8.47f, F + 1.78f, 9.08f, kCastIron * 1.5f);
        mb.ellipsoid(P(8.75f, F + 1.6f, 9.06f), {0.1f, 0.1f, 0.02f}, {0.45f, 0.30f, 0.18f}, Material::Plain, 10, 4); // the wire
        cylinderAlong(mb, P(7.9f, F + 0.92f, 9.5f), P(8.35f, F + 0.92f, 9.6f), 0.018f, {0.32f, 0.12f, 0.08f}, Material::Plain, 6);
        S(mb, 8.32f, F + 0.9f, 9.52f, 8.42f, F + 0.95f, 9.68f, kCastIron * 1.4f);
        mb.cylinder(P(8.6f, F + 0.9f, 9.45f), 0.05f, 0.1f, {0.20f, 0.30f, 0.20f}, Material::Plain, 10);
        cylinderAlong(mb, P(8.6f, F + 1.0f, 9.45f), P(8.66f, F + 1.12f, 9.38f), 0.006f, {0.20f, 0.30f, 0.20f}, Material::Plain, 4);
        floorPatch(mb, 8.4f, 9.9f, 0.5f, 0.3f, {0.25f, 0.24f, 0.22f}, hashOf(s.id, 78)); // oil under the bench
    }

    // ---- The storeroom ----------------------------------------------------------------------
    {
        // Free-standing shelving down the east wall and both sides of the hidden one, so it's one of many.
        shelves(mb, P(16.65f, F, 15.9f), P(17.1f, F + 2.1f, 9.3f), 5, hashOf(s.id, 31), kMixed, {-1, 0, 0});
        shelves(mb, P(15.35f, F, 16.55f), P(17.1f, F + 2.1f, 16.1f), 5, hashOf(s.id, 32), kMixed, {0, 0, 1});
        shelves(mb, P(11.4f, F, 16.55f), P(13.85f, F + 2.1f, 16.1f), 5, hashOf(s.id, 33), kMixed, {0, 0, 1});
        // The one clue: the hidden unit's free end has dragged the same arcs in the floor's grime a
        // thousand times (its hinge at a 13.9, its far corner 1.4 m out), and the floor in front of it
        // is cleaner than in front of the others.
        {
            const glm::vec2 hinge{13.9f, 16.28f};
            const glm::vec3 scrape{0.88f, 0.86f, 0.82f};
            for (const float rr : {1.30f, 1.355f, 1.41f}) {
                const int n = 20;
                for (int k = 0; k < n; ++k) {
                    const float t0 = 0.06f + 1.55f * float(k) / float(n), t1 = 0.06f + 1.55f * float(k + 1) / float(n);
                    const float w = 0.012f + 0.006f * std::sin(float(k) * 1.7f + rr * 9.0f);
                    auto at = [&](float t, float rad) { return P(hinge.x + std::cos(t) * rad, F + 0.003f, hinge.y - std::sin(t) * rad); };
                    mb.texture = sf.concrete;
                    faceQuad(mb, at(t0, rr - w), at(t1, rr - w), at(t1, rr + w), at(t0, rr + w), {0, 1, 0}, scrape, Material::Plain);
                    mb.texture = -1;
                }
            }
            floorPatch(mb, 14.5f, 15.6f, 0.75f, 0.55f, {0.60f, 0.59f, 0.56f}, hashOf(s.id, 34), 0.0018f);
            floorPatch(mb, 12.6f, 15.7f, 0.9f, 0.4f, {0.30f, 0.29f, 0.27f}, hashOf(s.id, 35), 0.0016f); // the grime in front of the others
            floorPatch(mb, 16.2f, 13.0f, 0.4f, 1.6f, {0.31f, 0.30f, 0.28f}, hashOf(s.id, 36), 0.0016f);
        }
        // Cases of tonic and soda in the middle (today's legal stock), a cash box on the shelf end.
        for (int i = 0; i < 8; ++i) {
            const float a = 12.2f + 0.48f * float(i % 4), y = F + 0.3f * float(i / 4);
            S(mb, a, y, 12.6f, a + 0.46f, y + 0.29f, 13.0f, kWood * (0.95f + 0.06f * float(i % 3)), sf.wood);
            if (i >= 4) // the top row's open: the caps of two dozen bottles
                for (int b = 0; b < 12; ++b)
                    mb.cylinder(P(a + 0.06f + 0.07f * float(b % 6), y + 0.29f, 12.7f + 0.13f * float(b / 6) + 0.03f), 0.016f, 0.012f,
                                b % 5 == 2 ? glm::vec3(0.5f, 0.1f, 0.08f) : glm::vec3(0.55f, 0.52f, 0.45f), Material::Plain, 6);
        }
        S(mb, 16.4f, F + 0.97f, 11.85f, 16.9f, F + 1.0f, 12.2f, glm::vec3(0.18f, 0.25f, 0.2f));
        // A broom against the wall, a mop bucket.
        cylinderAlong(mb, P(9.75f, F, 9.2f), P(9.75f, F + 1.35f, 9.4f), 0.013f, glm::vec3(0.6f, 0.5f, 0.35f), Material::Plain, 5);
        mb.cylinder(P(10.1f, F, 9.4f), 0.16f, 0.3f, {0.5f, 0.52f, 0.5f}, Material::Plain, 12);
    }

    // ---- The passage --------------------------------------------------------------------
    {
        // Behind the shelf: bare brick, a bulb, the steel door at the end with its slot at eye height.
        // The doorman's stool and a bucket of sand.
        stool(mb, P(15.05f, F, 18.9f));
        mb.cylinder(P(14.15f, F, 17.3f), 0.14f, 0.28f, {0.55f, 0.18f, 0.12f}, Material::Plain, 12);
    }

    // ---- The speakeasy ----------------------------------------------------------------------
    {
        const float a0 = 0.35f, a1 = 17.15f, d0 = 19.9f, d1 = 25.3f;
        Paint sp;
        sp.wallLow = kWalnut;
        sp.wallHigh = glm::vec3(0.30f, 0.085f, 0.07f); // oxblood paper
        sp.floor = glm::vec3(0.50f, 0.47f, 0.42f);
        sp.ceiling = glm::vec3(0.30f, 0.25f, 0.18f);
        sp.dado = 1.05f;
        sp.wallTex = -1; // paper above; the wainscot's own boards below (see the paper)
        sp.floorTex = sf.floorTiles;
        sp.material = Material::Plain;
        shell(mb, PB(a0, F, d0, a1, C - 0.1f, d1), openings, sp, false, 1u << 3);
        // The pressed-tin ceiling: 2 ft plates, each embossed as a raised field with a sunk square inside
        // it and a small rosette at the centre, in 6 in repeats; painted, then browned by a century of smoke.
        S(mb, a0, C - 0.1f, d0, a1, C - 0.06f, d1, glm::vec3(0.10f, 0.085f, 0.06f));
        const glm::vec3 tin{0.14f, 0.115f, 0.08f};
        for (float a = a0 + 0.3f; a < a1 - 0.2f; a += 0.6f)
            for (float d = d0 + 0.3f; d < d1 - 0.2f; d += 0.6f) {
                const float shade = 0.94f + 0.1f * Random(hashOf(s.id, uint64_t(a * 10.0f), uint64_t(d * 10.0f))).unit();
                S(mb, a - 0.28f, C - 0.112f, d - 0.28f, a + 0.28f, C - 0.1f, d + 0.28f, tin * shade);
                // Four 6 in squares in each quarter, a bead round each.
                for (float ua : {-0.15f, 0.15f})
                    for (float ud : {-0.15f, 0.15f}) {
                        S(mb, a + ua - 0.12f, C - 0.122f, d + ud - 0.12f, a + ua + 0.12f, C - 0.112f, d + ud + 0.12f, tin * shade * 1.12f);
                        S(mb, a + ua - 0.07f, C - 0.126f, d + ud - 0.07f, a + ua + 0.07f, C - 0.122f, d + ud + 0.07f, tin * shade * 0.9f);
                    }
                mb.ellipsoid(P(a, C - 0.112f, d), {0.035f, 0.012f, 0.035f}, tin * shade * 1.2f, Material::Plain, 6, 2);
            }
        for (const glm::vec4& r : {glm::vec4(a0, d0, a1, d0 + 0.12f), glm::vec4(a0, d1 - 0.12f, a1, d1), glm::vec4(a0, d0, a0 + 0.12f, d1),
                                   glm::vec4(a1 - 0.12f, d0, a1, d1)})
            S(mb, r.x, C - 0.25f, r.y, r.z, C - 0.1f, r.w, glm::vec3(0.34f, 0.28f, 0.19f));
        // The wainscot's cap rail (broken at the two doors).
        {
            const float gap0a = 14.05f, gap0b = 15.2f, gap1a = tunnel ? 0.95f : -1.0f, gap1b = tunnel ? 1.9f : -1.0f;
            const glm::vec3 rail = kWalnut * 0.85f;
            S(mb, a0, F + 1.02f, d0, gap0a, F + 1.1f, d0 + 0.05f, rail, sf.wood);
            S(mb, gap0b, F + 1.02f, d0, a1, F + 1.1f, d0 + 0.05f, rail, sf.wood);
            if (tunnel) {
                S(mb, a0, F + 1.02f, d1 - 0.05f, gap1a, F + 1.1f, d1, rail, sf.wood);
                S(mb, gap1b, F + 1.02f, d1 - 0.05f, a1, F + 1.1f, d1, rail, sf.wood);
            } else {
                S(mb, a0, F + 1.02f, d1 - 0.05f, a1, F + 1.1f, d1, rail, sf.wood);
            }
            S(mb, a0, F + 1.02f, d0, a0 + 0.05f, F + 1.1f, d1, rail, sf.wood);
            S(mb, a1 - 0.05f, F + 1.02f, d0, a1, F + 1.1f, d1, rail, sf.wood);
        }
        // The paper: a narrow stripe in a darker red every 15 cm above the wainscot, under a picture rail.
        {
            const glm::vec3 stripe = glm::vec3(0.30f, 0.085f, 0.07f) * 0.62f, railC = kWalnut * 0.9f;
            // The wainscot: walnut boards in panels to the cap rail, all round but the doors.
            const glm::vec3 board = kWalnut, stile = kWalnut * 0.72f;
            auto wainscotA = [&](float x0, float x1, float d, float out) { // along a, its face toward +d * out
                S(mb, x0, F, d, x1, F + 1.02f, d + 0.012f * out, board, sf.wood);
                for (float x = x0; x < x1 - 0.05f; x += 0.7f)
                    S(mb, x, F + 0.1f, d, std::min(x + 0.06f, x1), F + 0.98f, d + 0.022f * out, stile, sf.wood);
                for (float y : {F + 0.1f, F + 0.92f})
                    S(mb, x0, y, d, x1, y + 0.06f, d + 0.022f * out, stile, sf.wood);
            };
            auto wainscotD = [&](float e0, float e1, float a, float out) {
                S(mb, a, F, e0, a + 0.012f * out, F + 1.02f, e1, board, sf.wood);
                for (float e = e0; e < e1 - 0.05f; e += 0.7f)
                    S(mb, a, F + 0.1f, e, a + 0.022f * out, F + 0.98f, std::min(e + 0.06f, e1), stile, sf.wood);
                for (float y : {F + 0.1f, F + 0.92f})
                    S(mb, a, y, e0, a + 0.022f * out, y + 0.06f, e1, stile, sf.wood);
            };
            wainscotA(a0, 14.05f, d0, 1.0f);
            wainscotA(15.2f, a1, d0, 1.0f);
            if (tunnel) {
                wainscotA(a0, 0.95f, d1, -1.0f);
                wainscotA(1.9f, a1, d1, -1.0f);
            } else {
                wainscotA(a0, a1, d1, -1.0f);
            }
            wainscotD(d0, d1, a0, 1.0f);
            wainscotD(d0, d1, a1, -1.0f);
            // A fine gold pinstripe between the broad stripes.
            for (float d = d0 + 0.175f; d < d1 - 0.05f; d += 0.15f) {
                S(mb, a0, F + 1.1f, d, a0 + 0.005f, C - 0.27f, d + 0.006f, {0.36f, 0.26f, 0.10f});
                S(mb, a1 - 0.005f, F + 1.1f, d, a1, C - 0.27f, d + 0.006f, {0.36f, 0.26f, 0.10f});
            }
            const float y0 = F + 1.1f, y1 = C - 0.27f;
            for (float d = d0 + 0.1f; d < d1 - 0.05f; d += 0.15f) { // the west wall
                S(mb, a0, y0, d, a0 + 0.004f, y1, d + 0.035f, stripe);
                S(mb, a1 - 0.004f, y0, d, a1, y1, d + 0.035f, stripe);
            }
            for (float a = a0 + 0.1f; a < a1 - 0.05f; a += 0.15f)
                if (a + 0.035f < 14.0f || a > 15.25f) // not across the door
                    S(mb, a, y0, d0, a + 0.035f, y1, d0 + 0.004f, stripe);
            S(mb, a0, F + 2.0f, d0, a0 + 0.035f, F + 2.04f, d1, railC, sf.wood);
            S(mb, a1 - 0.035f, F + 2.0f, d0, a1, F + 2.04f, d1, railC, sf.wood);
            S(mb, a0, F + 2.0f, d0, 14.0f, F + 2.04f, d0 + 0.035f, railC, sf.wood);
            S(mb, 15.25f, F + 2.0f, d0, a1, F + 2.04f, d0 + 0.035f, railC, sf.wood);
        }
        // The west wall: a gilt mirror over the piano, three oils of our own on the rail, a clock.
        {
            const float w = a0 + 0.006f;
            const glm::vec3 gilt{0.42f, 0.32f, 0.15f};
            S(mb, w, F + 1.42f, 20.75f, w + 0.06f, F + 2.0f, 22.45f, gilt);
            // The glass, the room behind you in it (fixed, softened, the silver going at the edges).
            if (!sheetQuad(mb, P(w + 0.066f, F + 1.5f, 20.83f), P(w + 0.066f, F + 1.5f, 22.37f), P(w + 0.066f, F + 1.92f, 22.37f),
                           P(w + 0.066f, F + 1.92f, 20.83f), kSheetGilt, kMirrorGlass))
                S(mb, w + 0.04f, F + 1.5f, 20.83f, w + 0.065f, F + 1.92f, 22.37f, {0.13f, 0.14f, 0.15f});
            else
                S(mb, w + 0.04f, F + 1.5f, 20.83f, w + 0.065f, F + 1.92f, 22.37f, {0.05f, 0.05f, 0.05f});
            S(mb, w + 0.06f, F + 1.94f, 21.4f, w + 0.09f, F + 2.0f, 21.8f, gilt * 1.2f); // a cartouche on the top rail
            painting(mb, w, 22.9f, 24.0f, F + 1.35f, F + 1.95f, 0, hashOf(s.id, 81));
            painting(mb, w, 24.25f, 25.0f, F + 1.25f, F + 1.75f, 2, hashOf(s.id, 82));
            painting(mb, w, 19.95f + 0.25f, 20.55f, F + 1.3f, F + 1.75f, 1, hashOf(s.id, 83));
            for (float d : {23.45f, 24.62f, 20.37f}) // the cords from the rail
                cylinderAlong(mb, P(w + 0.01f, F + 1.97f, d - 0.1f), P(w + 0.01f, F + 2.0f, d), 0.003f, {0.2f, 0.16f, 0.1f}, Material::Plain, 3);
        }
        // The north wall either side of the door: a long mirror and a pair of small pictures.
        {
            const float w = d0 + 0.006f;
            S(mb, 3.0f, F + 1.3f, w, 6.0f, F + 1.95f, w + 0.05f, {0.42f, 0.32f, 0.15f});
            S(mb, 3.07f, F + 1.37f, w + 0.03f, 5.93f, F + 1.88f, w + 0.055f, {0.13f, 0.14f, 0.15f});
            sheetQuad(mb, P(5.93f, F + 1.37f, w + 0.056f), P(3.07f, F + 1.37f, w + 0.056f), P(3.07f, F + 1.88f, w + 0.056f),
                      P(5.93f, F + 1.88f, w + 0.056f), kSheetNorth, kMirrorGlass);
        }
        // A black-and-white hex tile border.
        S(mb, a0, F, d0, a1, F + 0.004f, d0 + 0.25f, {0.08f, 0.08f, 0.08f}, sf.floorTiles);
        S(mb, a0, F, d1 - 0.25f, a1, F + 0.004f, d1, {0.08f, 0.08f, 0.08f}, sf.floorTiles);
        // The bar: along the back wall, the west end turned; mahogany front, a brass foot rail, a zinc top.
        const float barA0 = 2.4f, barA1 = 11.0f, barD = 23.55f;
        S(mb, barA0, F, barD - 0.62f, barA1, F + 1.05f, barD, kWalnut * 1.25f, sf.wood);
        // The top: a thick mahogany board, oiled, its front a rounded bullnose rubbed pale by a
        // thousand elbows; glass rings in the finish, cork coasters by the stools.
        S(mb, barA0 - 0.05f, F + 1.05f, barD - 0.62f, barA1 + 0.05f, F + 1.1f, barD + 0.05f, kWalnut * 1.55f, sf.wood);
        cylinderAlong(mb, P(barA0 - 0.05f, F + 1.075f, barD - 0.64f), P(barA1 + 0.05f, F + 1.075f, barD - 0.64f), 0.03f, kWalnut * 0.95f,
                      Material::Plain, 16);
        cylinderAlong(mb, P(barA0 - 0.05f, F + 1.078f, barD - 0.655f), P(barA1 + 0.05f, F + 1.078f, barD - 0.655f), 0.024f, kWalnut * 1.2f,
                      Material::Plain, 16); // the worn crest of the edge
        {
            Random wr(hashOf(s.id, 91));
            for (int k = 0; k < 26; ++k) { // rings where wet glasses stood
                const float a = wr.range(barA0 + 0.2f, barA1 - 0.2f), d = wr.range(barD - 0.55f, barD - 0.15f), r = wr.range(0.028f, 0.042f);
                const int n = 24;
                const glm::vec3 c = kWalnut * (wr.chance(0.5f) ? 0.38f : 0.5f);
                for (int i = 0; i < n; ++i) {
                    if (wr.chance(0.18f))
                        continue; // a broken ring
                    const float t0 = 2.0f * kPi * float(i) / float(n), t1 = 2.0f * kPi * float(i + 1) / float(n);
                    const float y = F + 1.1f + 0.0008f;
                    faceQuad(mb, P(a + std::cos(t0) * r, y, d + std::sin(t0) * r), P(a + std::cos(t1) * r, y, d + std::sin(t1) * r),
                             P(a + std::cos(t1) * (r - 0.004f), y, d + std::sin(t1) * (r - 0.004f)),
                             P(a + std::cos(t0) * (r - 0.004f), y, d + std::sin(t0) * (r - 0.004f)), {0, 1, 0}, c, Material::Plain);
                }
            }
            for (float a = barA0 + 0.75f; a < barA1 - 0.4f; a += 0.75f) // the coasters, one a stool
                if (!wr.chance(0.25f)) {
                    const float cd = barD - 0.42f + wr.range(-0.04f, 0.04f), ca = a + wr.range(-0.06f, 0.06f);
                    mb.cylinder(P(ca, F + 1.1f, cd), 0.045f, 0.004f, glm::vec3(0.33f, 0.25f, 0.17f) * wr.range(0.85f, 1.05f), Material::Plain, 24);
                }
        }
        for (float a = barA0 + 0.6f; a < barA1 - 0.3f; a += 1.2f)
            S(mb, a - 0.03f, F + 0.1f, barD - 0.64f, a + 0.03f, F + 0.98f, barD - 0.62f, kWalnut * 0.8f, sf.wood); // panel stiles
        cylinderAlong(mb, P(barA0 - 0.05f, F + 0.2f, barD - 0.82f), P(barA1 + 0.05f, F + 0.2f, barD - 0.82f), 0.025f, kBrass, Material::Plain, 8);
        for (float a = barA0 + 0.3f; a < barA1; a += 1.6f)
            cylinderAlong(mb, P(a, F + 0.2f, barD - 0.82f), P(a, F + 0.2f, barD - 0.62f), 0.012f, kBrass, Material::Plain, 5);
        // The till at the east end of the bar, a row of glasses, a soda siphon.
        if (!prop(mb, "cash_register", P(10.05f, F + 1.1f, barD - 0.3f), {0, 0, -1})) {
            S(mb, 9.8f, F + 1.1f, barD - 0.5f, 10.3f, F + 1.42f, barD - 0.1f, kBrass * 0.85f);
            S(mb, 9.85f, F + 1.42f, barD - 0.35f, 10.25f, F + 1.52f, barD - 0.2f, kBrass);
        }
        // Glasses upside down on a bar towel, drying; a few more left out along the bar.
        S(mb, 3.0f, F + 1.1f, barD - 0.3f, 4.6f, F + 1.104f, barD - 0.06f, {0.30f, 0.29f, 0.26f});
        for (int k = 0; k < 18; ++k)
            tumbler(mb, P(3.1f + 0.085f * float(k % 9), F + 1.104f, barD - 0.24f + 0.1f * float(k / 9)), 0.028f + 0.004f * float(k % 2),
                    0.085f + 0.03f * float(k % 3 == 0), glm::vec3(0.0f), 0.0f, true);
        // Left out along the bar: a rye with a finger gone, a beer half down, an empty.
        tumbler(mb, P(5.6f, F + 1.1f, barD - 0.42f), 0.03f, 0.09f, {0.42f, 0.20f, 0.05f}, 0.35f, false);
        tumbler(mb, P(8.3f, F + 1.1f, barD - 0.42f), 0.034f, 0.13f, {0.62f, 0.40f, 0.08f}, 0.55f, false);
        tumbler(mb, P(9.1f, F + 1.1f, barD - 0.45f), 0.03f, 0.11f, glm::vec3(0.0f), 0.0f, false);
        mb.cylinder(P(7.2f, F + 1.1f, barD - 0.3f), 0.045f, 0.26f, {0.20f, 0.35f, 0.42f}, Material::Plain, 10);
        // The back bar against the wall: cabinets, an arched mirror between columns, shelves of bottles.
        S(mb, barA0, F, d1 - 0.5f, barA1, F + 0.95f, d1 - 0.02f, kWalnut * 1.15f, sf.wood);
        S(mb, barA0 - 0.03f, F + 0.95f, d1 - 0.55f, barA1 + 0.03f, F + 1.0f, d1 - 0.02f, kWalnut * 0.9f, sf.wood);
        S(mb, barA0 + 0.3f, F + 1.15f, d1 - 0.04f, barA1 - 0.3f, F + 2.0f, d1 - 0.02f, {0.16f, 0.17f, 0.18f}); // the mirror
        sheetQuad(mb, P(barA0 + 0.3f, F + 1.15f, d1 - 0.041f), P(barA1 - 0.3f, F + 1.15f, d1 - 0.041f), P(barA1 - 0.3f, F + 2.0f, d1 - 0.041f),
                  P(barA0 + 0.3f, F + 2.0f, d1 - 0.041f), kSheetBack, kMirrorGlass);
        for (float a = barA0; a <= barA1 + 0.01f; a += (barA1 - barA0) / 4.0f) {
            S(mb, a - 0.1f, F + 1.0f, d1 - 0.2f, a + 0.1f, F + 2.2f, d1 - 0.02f, kWalnut * 1.1f, sf.wood);
        }
        S(mb, barA0 - 0.1f, F + 2.2f, d1 - 0.3f, barA1 + 0.1f, F + 2.32f, d1 - 0.02f, kWalnut * 1.0f, sf.wood); // the cornice
        for (float y : {F + 1.0f, F + 1.42f}) {
            S(mb, barA0 + 0.1f, y + 0.0f, d1 - 0.26f, barA1 - 0.1f, y + 0.025f, d1 - 0.05f, glm::vec3(0.72f, 0.74f, 0.72f)); // glass shelves
            bottles(mb, P(barA0 + 0.2f, y + 0.025f, d1 - 0.15f), P(barA1 - 0.2f, y + 0.025f, d1 - 0.15f), hashOf(s.id, 41, uint64_t(y * 100.0f)),
                    {0, 0, 1});
        }
        // Pendants over the bar.
        for (const Lamp& l : s.lamps)
            // (The wall sconces hang at the same height: told apart by which wall they're on.)
            if (l.kind == LightKind::Sconce && l.room == 6 && std::abs(l.at.y - (C - 0.7f)) < 0.01f && -l.at.z - kOd > 22.0f) {
                const glm::vec3 plan = l.at + glm::vec3(kOa, 0.0f, 0.0f);
                pendantFitting(mb, {plan.x, l.at.y, -(-l.at.z - kOd)}, C - 0.115f);
            }
        // Stools along the bar.
        for (float a = barA0 + 0.5f; a < barA1 - 0.2f; a += 0.75f)
            stool(mb, P(a, F, barD - 1.15f));
        // Booths down the east wall: high-backed, green leather, a table between each pair of benches.
        for (int b = 0; b < 3; ++b) {
            const float bd0 = d0 + 0.5f + 1.65f * float(b), bd1 = bd0 + 1.55f;
            for (float e : {bd0, bd1 - 0.55f}) {
                S(mb, 15.3f, F, e, a1 - 0.02f, F + 0.45f, e + 0.55f, kWalnut * 1.1f, sf.wood);
                S(mb, 15.35f, F + 0.45f, e + 0.03f, a1 - 0.05f, F + 0.55f, e + 0.52f, kGreenLeather);
            }
            for (float e : {bd0, bd1 - 0.08f})
                S(mb, 15.3f, F, e, a1 - 0.02f, F + 1.35f, e + 0.08f, kWalnut * 1.0f, sf.wood);
            S(mb, 15.5f, F + 0.72f, bd0 + 0.62f, a1 - 0.08f, F + 0.76f, bd1 - 0.62f, kWalnut * 1.4f, sf.wood);
            cylinderAlong(mb, P(16.3f, F, (bd0 + bd1) * 0.5f), P(16.3f, F + 0.72f, (bd0 + bd1) * 0.5f), 0.04f, kCastIron, Material::Plain, 8);
            tumbler(mb, P(16.3f, F + 0.76f, (bd0 + bd1) * 0.5f - 0.1f), 0.033f, 0.11f, {0.55f, 0.30f, 0.06f}, 0.5f, false); // a glass
            mb.cylinder(P(16.5f, F + 0.76f, (bd0 + bd1) * 0.5f + 0.1f), 0.06f, 0.01f, {0.85f, 0.84f, 0.80f}, Material::Plain, 10); // an ashtray
            tableLamp(mb, P(16.85f, F + 0.76f, (bd0 + bd1) * 0.5f));
        }
        // Café tables and bentwood chairs in the middle.
        Random r(hashOf(s.id, 51));
        for (const glm::vec2& t : kTables) {
            cafeTable(mb, P(t.x, F, t.y), sf.wood);
            tableLamp(mb, P(t.x - 0.12f, F + 0.755f, t.y - 0.1f));
            for (int c = 0; c < 3; ++c) {
                const float ang = r.unit() * 0.5f + 2.0f * kPi * float(c) / 3.0f;
                const glm::vec3 off{std::cos(ang) * 0.62f, 0.0f, std::sin(ang) * 0.62f};
                chair(mb, P(t.x, F, t.y) + off, -glm::normalize(off), kWalnut * 1.3f, sf.wood);
            }
            mb.cylinder(P(t.x + 0.1f, F + 0.755f, t.y), 0.03f, 0.1f, {0.75f, 0.55f, 0.25f}, Material::Plain, 8); // a highball
        }
        // The upright piano against the west wall, its stool, the player's tip jar.
        if (!prop(mb, "piano", P(0.71f, F, 21.6f), {1, 0, 0})) {
            S(mb, 0.4f, F, 20.85f, 1.0f, F + 1.3f, 22.35f, {0.10f, 0.06f, 0.05f}, sf.wood);
            S(mb, 1.0f, F + 0.7f, 20.9f, 1.25f, F + 0.75f, 22.3f, {0.08f, 0.05f, 0.04f}, sf.wood);
            S(mb, 1.0f, F + 0.75f, 20.95f, 1.2f, F + 0.77f, 22.25f, {0.92f, 0.9f, 0.84f});
        }
        S(mb, 1.55f, F + 0.47f, 21.3f, 1.9f, F + 0.52f, 21.9f, {0.10f, 0.06f, 0.05f}, sf.wood);
        for (float d : {21.35f, 21.85f})
            for (float a : {1.6f, 1.85f})
                S(mb, a - 0.02f, F, d - 0.02f, a + 0.02f, F + 0.47f, d + 0.02f, {0.10f, 0.06f, 0.05f}, sf.wood);
        mb.cylinder(P(0.75f, F + 1.36f, 21.65f), 0.06f, 0.16f, {0.80f, 0.82f, 0.80f}, Material::Plain, 10);
        // The fittings.
        for (const Lamp& l : s.lamps)
            if (l.kind == LightKind::Sconce && l.room == 6 && std::abs(l.at.y - (F + 1.85f)) < 0.01f && -l.at.z - kOd < 21.0f)
                sconceFitting(mb, {l.at.x + kOa, l.at.y, -(-l.at.z - kOd)}, {0, 0, -1});
        // The peephole door's frame on this side, a coat rack by it.
        S(mb, 14.05f, F, d0 + 0.0f, 14.15f, F + 2.15f, d0 + 0.05f, kWalnut * 0.8f, sf.wood);
        S(mb, 15.1f, F, d0 + 0.0f, 15.2f, F + 2.15f, d0 + 0.05f, kWalnut * 0.8f, sf.wood);
        S(mb, 14.05f, F + 2.05f, d0, 15.2f, F + 2.15f, d0 + 0.05f, kWalnut * 0.8f, sf.wood);
        cylinderAlong(mb, P(12.8f, F + 0.06f, 20.25f), P(12.8f, F + 1.8f, 20.25f), 0.025f, kWalnut * 0.6f, Material::Plain, 12);
        mb.ellipsoid(P(12.8f, F + 1.82f, 20.25f), {0.035f, 0.04f, 0.035f}, kWalnut * 0.6f, Material::Plain, 12, 6); // the finial
        for (int k = 0; k < 4; ++k) { // four splayed feet
            const float ang = kPi * 0.25f + kPi * 0.5f * float(k);
            const glm::vec3 tip = P(12.8f + std::cos(ang) * 0.26f, F + 0.012f, 20.25f + std::sin(ang) * 0.26f);
            cylinderAlong(mb, P(12.8f, F + 0.22f, 20.25f), tip, 0.016f, kWalnut * 0.6f, Material::Plain, 8);
            mb.ellipsoid(tip, {0.022f, 0.012f, 0.022f}, kBrass * 0.7f, Material::Plain, 8, 4);
        }
        // Hats on two hooks (a fedora and a homburg), an overcoat on a third.
        for (int k : {0, 2}) {
            const float ang = kPi * 0.5f * float(k);
            const glm::vec3 c = P(12.8f + std::cos(ang) * 0.2f, F + 1.76f, 20.25f + std::sin(ang) * 0.2f);
            const glm::vec3 felt = k == 0 ? glm::vec3(0.07f, 0.06f, 0.05f) : glm::vec3(0.09f, 0.09f, 0.085f);
            mb.loft({{c, 0.15f, 0.13f, felt * 0.8f}, {c + glm::vec3(0, 0.012f, 0), 0.155f, 0.135f, felt}, {c + glm::vec3(0, 0.016f, 0), 0.09f, 0.08f, felt},
                     {c + glm::vec3(0, 0.04f, 0), 0.092f, 0.082f, felt * 0.45f}, // the band
                     {c + glm::vec3(0, 0.045f, 0), 0.09f, 0.08f, felt}, {c + glm::vec3(0, 0.11f, 0), 0.08f, 0.065f, felt},
                     {c + glm::vec3(0, 0.12f, 0), 0.03f, 0.02f, felt * 0.9f}},
                    {1, 0, 0}, {0, 0, -1}, 24, Material::Plain, true, true);
        }
        {
            const glm::vec3 hook = P(12.8f, F + 1.72f, 20.25f + 0.2f);
            // Hung by its loop: the collar up round the hook, shoulders slumped, the skirt hanging.
            const glm::vec3 wool{0.055f, 0.05f, 0.05f};
            mb.loft({{hook + glm::vec3(0, -0.01f, -0.02f), 0.035f, 0.025f, wool * 0.8f},
                     {hook + glm::vec3(0, -0.07f, -0.04f), 0.09f, 0.05f, wool},
                     {hook + glm::vec3(0, -0.15f, -0.06f), 0.17f, 0.07f, wool * 1.1f},
                     {hook + glm::vec3(0, -0.35f, -0.08f), 0.16f, 0.08f, wool},
                     {hook + glm::vec3(0, -0.7f, -0.09f), 0.15f, 0.08f, wool},
                     {hook + glm::vec3(0, -1.0f, -0.1f), 0.17f, 0.09f, wool * 0.9f}},
                    {1, 0, 0}, {0, 0, -1}, 24, Material::Plain, false, true);
            for (float y : {-0.3f, -0.45f, -0.6f}) // the buttons
                mb.ellipsoid(hook + glm::vec3(0.0f, y, -0.09f - 0.08f), {0.012f, 0.012f, 0.006f}, {0.03f, 0.03f, 0.03f}, Material::Plain, 6, 3);
        }
        for (int k = 0; k < 4; ++k) {
            const float ang = kPi * 0.5f * float(k);
            cylinderAlong(mb, P(12.8f, F + 1.7f, 20.25f), P(12.8f + std::cos(ang) * 0.18f, F + 1.78f, 20.25f + std::sin(ang) * 0.18f), 0.01f,
                          kBrass, Material::Plain, 6);
        }
    }
    // ---- The coal tunnel ----------------------------------------------------------------------
    if (tunnel) {
        Paint t = boiler;
        t.wallLow = glm::vec3(0.22f, 0.20f, 0.19f);
        t.wallHigh = glm::vec3(0.55f, 0.42f, 0.36f);
        t.ceiling = glm::vec3(0.45f, 0.36f, 0.30f);
        t.dado = 0.3f;
        t.floorTex = sf.concrete;
        t.floor = glm::vec3(0.22f, 0.21f, 0.20f); // coal dust
        shell(mb, PB(0.9f, F, 25.6f, 2.0f, F + 2.15f, 56.9f), openings, t);
        shell(mb, PB(0.9f, F, 56.9f, 2.0f, 0.0f, 58.0f), openings, t, false, 1u << 3);
        S(mb, 0.9f, -0.2f, 56.9f, 2.0f, 0.0f, kCoalD0, kRawConcrete, sf.concrete); // the slab round the coal hole
        S(mb, 0.9f, -0.2f, kCoalD1, 2.0f, 0.0f, 58.0f, kRawConcrete, sf.concrete);
        S(mb, 0.9f, -0.2f, kCoalD0, 1.0f, 0.0f, kCoalD1, kRawConcrete, sf.concrete);
        S(mb, 1.9f, -0.2f, kCoalD0, 2.0f, 0.0f, kCoalD1, kRawConcrete, sf.concrete);
        ladder(mb, P(1.45f, F, 57.85f), {0.45f, 0.0f, 0.0f}, -F + 0.05f, {0.25f, 0.24f, 0.22f});
        // Old rails for the coal cart down the middle, a cart left halfway.
        for (float a : {1.2f, 1.7f})
            S(mb, a - 0.02f, F, 25.7f, a + 0.02f, F + 0.06f, 56.8f, kSteel * 0.9f);
        for (float d = 26.0f; d < 56.8f; d += 0.8f)
            S(mb, 1.05f, F, d, 1.85f, F + 0.03f, d + 0.14f, glm::vec3(0.30f, 0.25f, 0.20f), sf.wood);
        // A coal sack slumped by the wall, a dropped shovel.
        mb.ellipsoid(P(1.88f, F, 40.4f), {0.12f, 0.3f, 0.28f}, {0.30f, 0.26f, 0.20f}, Material::Plain, 10, 5);
        cylinderAlong(mb, P(1.0f, F + 0.02f, 44.0f), P(1.1f, F + 0.04f, 45.1f), 0.015f, glm::vec3(0.45f, 0.36f, 0.25f), Material::Plain, 5);
        for (const Lamp& l : s.lamps)
            if (l.room == 7)
                bulbFitting(mb, {l.at.x + kOa, l.at.y, -(-l.at.z - kOd)}, F + 2.15f);
    }
    // The bulbs.
    for (const Lamp& l : s.lamps)
        if (l.kind == LightKind::Bulb && l.room != 7)
            bulbFitting(mb, {l.at.x + kOa, l.at.y, -(-l.at.z - kOd)}, l.room == 1 ? C + 0.1f : C - 0.24f);
    // A slab under everything, so no seam ever shows the sea's plane below.
    for (const Room& rm : s.rooms) {
        const Box b = rm.box;
        const glm::vec3 lo = b.lo + glm::vec3(kOa, 0.0f, kOd), hi = b.hi + glm::vec3(kOa, 0.0f, kOd);
        solid(mb, {lo.x - 0.35f, F - 0.3f, lo.z - 0.35f}, {hi.x + 0.35f, F - 0.015f, hi.z + 0.35f}, kRawConcrete, Material::Plain, -1);
    }
    // Into the site's frame.
    mb.transformFrom(first, glm::mat3(1.0f), {-kOa, 0.0f, -kOd});
}

} // namespace sandbox::underground::build
