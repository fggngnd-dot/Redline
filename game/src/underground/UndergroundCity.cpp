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
    auto lamp = [&](LightKind kind, float a, float y, float d, int room, float radius) {
        Lamp l;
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
        lamp(LightKind::Sconce, a, F + 1.85f, 20.08f, 6, 5.0f);
    for (float a : {3.2f, 6.2f, 9.2f})
        lamp(LightKind::Sconce, a, C - 0.55f, 23.55f, 6, 4.5f);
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
    const int n = 12;
    const float r0 = 0.045f, r1 = 0.085f, h = 0.13f;
    const glm::vec3 base = at - glm::vec3(0, 0.07f, 0);
    for (int k = 0; k < n; ++k) {
        const float t0 = 2.0f * kPi * float(k) / float(n), t1 = 2.0f * kPi * float(k + 1) / float(n);
        const glm::vec3 a{std::cos(t0), 0, std::sin(t0)}, b{std::cos(t1), 0, std::sin(t1)};
        const glm::vec3 n0 = glm::normalize(a + glm::vec3(0, -0.3f, 0)), n1 = glm::normalize(b + glm::vec3(0, -0.3f, 0));
        const glm::vec3 shade{1.0f, 0.70f, 0.38f};
        faceQuad(mb, base + a * r0, base + b * r0, base + b * r1 + glm::vec3(0, h, 0), base + a * r1 + glm::vec3(0, h, 0),
                 (n0 + n1) * 0.5f, shade, Material::Plain);
        faceQuad(mb, base + a * r1 + glm::vec3(0, h, 0), base + b * r1 + glm::vec3(0, h, 0), base + b * r0, base + a * r0,
                 -(n0 + n1) * 0.5f, shade * 0.9f, Material::Plain);
    }
}

// A pendant over the bar: a cord, a brass gallery and a green-cased shade, the bulb showing below.
void pendantFitting(MeshBuilder& mb, glm::vec3 at, float ceiling)
{
    cylinderAlong(mb, {at.x, at.y + 0.1f, at.z}, {at.x, ceiling, at.z}, 0.005f, {0.1f, 0.09f, 0.08f}, Material::Plain, 4);
    mb.cylinder({at.x, ceiling - 0.025f, at.z}, 0.05f, 0.025f, kBrass, Material::Plain, 12);
    mb.cylinder({at.x, at.y + 0.06f, at.z}, 0.03f, 0.06f, kBrass, Material::Plain, 10);
    const int n = 16;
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
    mb.cylinder(foot + glm::vec3(0, 0.44f, 0), 0.2f, 0.03f, wood, Material::Plain, 14);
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
    mb.cylinder(foot, 0.22f, 0.03f, kCastIron, Material::Plain, 12);
    cylinderAlong(mb, foot + glm::vec3(0, 0.03f, 0), foot + glm::vec3(0, 0.72f, 0), 0.035f, kCastIron, Material::Plain, 8);
    mb.texture = tex;
    mb.cylinder(foot + glm::vec3(0, 0.72f, 0), 0.38f, 0.035f, kWalnut * 1.3f, Material::Plain, 18);
    mb.texture = -1;
}

// A bar stool: a turned pedestal, a footring, a round leather seat.
void stool(MeshBuilder& mb, glm::vec3 foot)
{
    mb.cylinder(foot, 0.18f, 0.03f, kCastIron, Material::Plain, 12);
    cylinderAlong(mb, foot + glm::vec3(0, 0.03f, 0), foot + glm::vec3(0, 0.74f, 0), 0.03f, kCastIron, Material::Plain, 8);
    mb.cylinder(foot + glm::vec3(0, 0.30f, 0), 0.15f, 0.018f, kBrass * 0.9f, Material::Plain, 14);
    mb.cylinder(foot + glm::vec3(0, 0.74f, 0), 0.19f, 0.06f, kOxblood * 1.2f, Material::Plain, 16);
}

} // namespace

std::vector<Site> makeCitySites(const World& w)
{
    std::vector<Site> out;
    Lot lot{};
    BlockPlan plan;
    if (findKellys(w, lot, plan))
        out.push_back(makeKellys(w, lot, plan));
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
        reveal(mb, openings[i], glm::vec3(0.70f, 0.55f, 0.46f), sf.brickRed);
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
        // The walk-in cooler in the front corner, east of the vault's door: cork-lined, oak-faced, its door
        // on the west side with a heavy latch and strap hinges.
        S(mb, 13.6f, F, 0.35f, 17.1f, C - 0.02f, 3.6f, glm::vec3(0.27f, 0.29f, 0.36f), sf.wood);
        S(mb, 13.56f, F + 0.05f, 1.4f, 13.6f, F + 2.0f, 2.6f, glm::vec3(0.33f, 0.35f, 0.42f), sf.wood);
        S(mb, 13.52f, F + 1.0f, 2.42f, 13.56f, F + 1.12f, 2.5f, kBrass * 0.7f);
        for (float y : {F + 0.4f, F + 1.65f})
            S(mb, 13.53f, y, 1.38f, 13.57f, y + 0.06f, 1.75f, kCastIron * 1.5f);
        // The beer lines: copper pipes from the cooler along the ceiling, up to the taps overhead.
        for (int i = 0; i < 4; ++i) {
            const float d = 2.6f + 0.08f * float(i);
            cylinderAlong(mb, P(13.6f, C - 0.12f, d), P(6.0f, C - 0.12f, d), 0.011f, kCopper, Material::Plain, 6);
            cylinderAlong(mb, P(6.0f, C - 0.12f, d), P(6.0f, C + 0.02f, d), 0.011f, kCopper, Material::Plain, 6);
        }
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
            S(mb, a, y, 0.4f, a + 0.45f, y + 0.29f, 0.75f, glm::vec3(0.58f, 0.46f, 0.32f), sf.wood);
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
        // Steam mains up through the floor, lagged in white asbestos-era wrapping.
        for (float a : {3.9f, 5.3f}) {
            cylinderAlong(mb, P(a, F + 1.6f, 13.0f), P(a, C - 0.15f, 13.0f), 0.07f, {0.82f, 0.80f, 0.74f}, Material::Plain, 10);
            cylinderAlong(mb, P(a, C - 0.15f, 13.0f), P(a, C - 0.15f, 9.3f), 0.07f, {0.82f, 0.80f, 0.74f}, Material::Plain, 10);
        }
        // The coal bin: plank walls, the heap, a shovel; ash cans.
        S(mb, 0.4f, F, 9.05f, 0.5f, F + 1.2f, 12.0f, glm::vec3(0.40f, 0.33f, 0.26f), sf.wood);
        S(mb, 0.4f, F, 11.9f, 2.6f, F + 1.2f, 12.0f, glm::vec3(0.40f, 0.33f, 0.26f), sf.wood);
        mb.ellipsoid(P(1.3f, F, 10.2f), {1.0f, 0.75f, 1.1f}, {0.06f, 0.06f, 0.065f}, Material::Plain, 12, 6);
        mb.ellipsoid(P(1.9f, F, 11.2f), {0.7f, 0.35f, 0.6f}, {0.07f, 0.07f, 0.075f}, Material::Plain, 10, 5);
        cylinderAlong(mb, P(2.7f, F + 0.02f, 10.0f), P(3.0f, F + 1.0f, 10.3f), 0.015f, glm::vec3(0.45f, 0.36f, 0.25f), Material::Plain, 5);
        S(mb, 2.62f, F, 9.82f, 2.86f, F + 0.04f, 10.12f, kSteel);
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 c = P(7.0f + 0.55f * float(i), F, 15.9f);
            mb.cylinder(c, 0.24f, 0.68f, glm::vec3(0.20f, 0.21f, 0.20f) * (0.9f + 0.1f * float(i)), Material::Plain, 14);
            mb.ellipsoid(c + glm::vec3(0, 0.66f, 0), {0.2f, 0.06f, 0.2f}, {0.26f, 0.26f, 0.25f}, Material::Plain, 10, 4);
        }
        // A workbench and a vise.
        S(mb, 7.6f, F + 0.85f, 9.1f, 9.2f, F + 0.9f, 9.8f, glm::vec3(0.45f, 0.38f, 0.30f), sf.wood);
        for (float a : {7.65f, 9.1f})
            S(mb, a, F, 9.15f, a + 0.06f, F + 0.85f, 9.75f, glm::vec3(0.40f, 0.33f, 0.26f), sf.wood);
        S(mb, 8.9f, F + 0.9f, 9.15f, 9.1f, F + 1.05f, 9.35f, kSteel);
    }

    // ---- The storeroom ----------------------------------------------------------------------
    {
        // Free-standing shelving down the east wall and both sides of the hidden one, so it's one of many.
        shelves(mb, P(16.65f, F, 15.9f), P(17.1f, F + 2.1f, 9.3f), 5, hashOf(s.id, 31), true, {-1, 0, 0});
        shelves(mb, P(15.35f, F, 16.55f), P(17.1f, F + 2.1f, 16.1f), 5, hashOf(s.id, 32), true, {0, 0, 1});
        shelves(mb, P(11.4f, F, 16.55f), P(13.85f, F + 2.1f, 16.1f), 5, hashOf(s.id, 33), true, {0, 0, 1});
        // Cases of tonic and soda in the middle (today's legal stock), a cash box on the shelf end.
        for (int i = 0; i < 8; ++i) {
            const float a = 12.2f + 0.48f * float(i % 4), y = F + 0.3f * float(i / 4);
            S(mb, a, y, 12.6f, a + 0.46f, y + 0.29f, 13.0f, glm::vec3(0.58f, 0.46f, 0.32f) * (0.9f + 0.04f * float(i % 3)), sf.wood);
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
        sp.wallHigh = glm::vec3(0.40f, 0.14f, 0.12f); // oxblood paper
        sp.floor = glm::vec3(0.50f, 0.47f, 0.42f);
        sp.ceiling = glm::vec3(0.30f, 0.25f, 0.18f);
        sp.dado = 1.05f;
        sp.wallTex = sf.wood;
        sp.floorTex = sf.floorTiles;
        sp.material = Material::Plain;
        shell(mb, PB(a0, F, d0, a1, C - 0.1f, d1), openings, sp, false, 1u << 3);
        // The pressed-tin ceiling: a grid of squares with a raised boss in each, a cornice round the edge.
        S(mb, a0, C - 0.1f, d0, a1, C - 0.06f, d1, glm::vec3(0.30f, 0.25f, 0.18f));
        const glm::vec3 tin{0.38f, 0.31f, 0.21f}; // painted tin, browned by eighty years of smoke
        for (float a = a0 + 0.3f; a < a1 - 0.2f; a += 0.6f)
            for (float d = d0 + 0.3f; d < d1 - 0.2f; d += 0.6f) {
                S(mb, a - 0.27f, C - 0.115f, d - 0.27f, a + 0.27f, C - 0.1f, d + 0.27f, tin);
                mb.ellipsoid(P(a, C - 0.115f, d), {0.09f, 0.025f, 0.09f}, tin * 1.08f, Material::Plain, 8, 3);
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
        // A black-and-white hex tile border.
        S(mb, a0, F, d0, a1, F + 0.004f, d0 + 0.25f, {0.08f, 0.08f, 0.08f}, sf.floorTiles);
        S(mb, a0, F, d1 - 0.25f, a1, F + 0.004f, d1, {0.08f, 0.08f, 0.08f}, sf.floorTiles);
        // The bar: along the back wall, the west end turned; mahogany front, a brass foot rail, a zinc top.
        const float barA0 = 2.4f, barA1 = 11.0f, barD = 23.55f;
        S(mb, barA0, F, barD - 0.62f, barA1, F + 1.05f, barD, kWalnut * 1.25f, sf.wood);
        S(mb, barA0 - 0.05f, F + 1.05f, barD - 0.7f, barA1 + 0.05f, F + 1.1f, barD + 0.05f, {0.30f, 0.31f, 0.30f}); // zinc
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
        for (float a = 3.0f; a < 6.0f; a += 0.13f)
            mb.cylinder(P(a, F + 1.1f, barD - 0.15f), 0.032f, 0.1f, {0.85f, 0.88f, 0.86f}, Material::Plain, 8);
        mb.cylinder(P(7.2f, F + 1.1f, barD - 0.3f), 0.045f, 0.26f, {0.20f, 0.35f, 0.42f}, Material::Plain, 10);
        // The back bar against the wall: cabinets, an arched mirror between columns, shelves of bottles.
        S(mb, barA0, F, d1 - 0.5f, barA1, F + 0.95f, d1 - 0.02f, kWalnut * 1.15f, sf.wood);
        S(mb, barA0 - 0.03f, F + 0.95f, d1 - 0.55f, barA1 + 0.03f, F + 1.0f, d1 - 0.02f, kWalnut * 0.9f, sf.wood);
        S(mb, barA0 + 0.3f, F + 1.15f, d1 - 0.04f, barA1 - 0.3f, F + 2.0f, d1 - 0.02f, {0.55f, 0.60f, 0.62f}); // the mirror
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
            if (l.kind == LightKind::Sconce && l.room == 6 && std::abs(l.at.y - (C - 0.55f)) < 0.01f) {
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
            mb.cylinder(P(16.3f, F + 0.76f, (bd0 + bd1) * 0.5f - 0.1f), 0.035f, 0.11f, {0.85f, 0.88f, 0.86f}, Material::Plain, 8); // a glass
            mb.cylinder(P(16.5f, F + 0.76f, (bd0 + bd1) * 0.5f + 0.1f), 0.06f, 0.01f, {0.85f, 0.84f, 0.80f}, Material::Plain, 10); // an ashtray
        }
        // Café tables and bentwood chairs in the middle.
        Random r(hashOf(s.id, 51));
        for (const glm::vec2& t : {glm::vec2(4.0f, 21.2f), glm::vec2(7.4f, 21.0f), glm::vec2(10.8f, 21.3f), glm::vec2(13.0f, 22.6f)}) {
            cafeTable(mb, P(t.x, F, t.y), sf.wood);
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
            if (l.kind == LightKind::Sconce && l.room == 6 && std::abs(l.at.y - (F + 1.85f)) < 0.01f)
                sconceFitting(mb, {l.at.x + kOa, l.at.y, -(-l.at.z - kOd)}, {0, 0, -1});
        // The peephole door's frame on this side, a coat rack by it.
        S(mb, 14.05f, F, d0 + 0.0f, 14.15f, F + 2.15f, d0 + 0.05f, kWalnut * 0.8f, sf.wood);
        S(mb, 15.1f, F, d0 + 0.0f, 15.2f, F + 2.15f, d0 + 0.05f, kWalnut * 0.8f, sf.wood);
        S(mb, 14.05f, F + 2.05f, d0, 15.2f, F + 2.15f, d0 + 0.05f, kWalnut * 0.8f, sf.wood);
        cylinderAlong(mb, P(12.8f, F, 20.25f), P(12.8f, F + 1.8f, 20.25f), 0.025f, kWalnut, Material::Plain, 6);
        for (int k = 0; k < 4; ++k) {
            const float ang = kPi * 0.5f * float(k);
            cylinderAlong(mb, P(12.8f, F + 1.7f, 20.25f), P(12.8f + std::cos(ang) * 0.18f, F + 1.78f, 20.25f + std::sin(ang) * 0.18f), 0.01f,
                          kBrass, Material::Plain, 4);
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
