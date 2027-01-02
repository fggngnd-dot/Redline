#include "PowerLines.h"
#include "GroundMeshes.h"
#include "Random.h"
#include "ShyTown.h"
#include "props/StreetKit.h"
#include "weather/Felled.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

float poleHeight() { return streetkit::polesReady() ? streetkit::kKitPoleHeight : kPoleHeight; }

namespace {

const glm::vec3 kWood{0.26f, 0.2f, 0.15f};      // creosoted, sun-greyed pine
const glm::vec3 kArm{0.3f, 0.25f, 0.19f};
const glm::vec3 kGlass{0.36f, 0.42f, 0.38f};    // greenish glass insulators
const glm::vec3 kGalv{0.48f, 0.49f, 0.5f};      // galvanised steel
const glm::vec3 kWire{0.07f, 0.07f, 0.075f};

// Streets in these districts have poles; downtown and the brick
// neighbourhoods carry their wires in the alleys or underground.
bool linedBlock(const World& w, int bx, int bz)
{
    if (w.blockKind(bx, bz) != BlockKind::Urban)
        return false;
    const glm::vec2 c = w.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * w.pitch();
    const District* d = w.districtAt(c);
    if (!d)
        return w.density(c) < 0.45f; // small towns: poles on the streets
    return d->kind == DistrictKind::Industrial || d->kind == DistrictKind::Bungalow;
}

// Does the road strip along X at block column bx, grid line lineZ carry poles?
bool polesX(const World& w, int bx, int lineZ)
{
    const RoadKind k = w.roadX(bx, lineZ);
    if (k == RoadKind::Country)
        return true;
    return k == RoadKind::Street && (linedBlock(w, bx, lineZ) || linedBlock(w, bx, lineZ - 1));
}

bool polesZ(const World& w, int lineX, int bz)
{
    const RoadKind k = w.roadZ(lineX, bz);
    if (k == RoadKind::Country)
        return true;
    return k == RoadKind::Street && (linedBlock(w, lineX, bz) || linedBlock(w, lineX - 1, bz));
}

// Where a strip's poles stand, across the road: on the high-side block's
// sidewalk (or verge), or the low side's if only that one is a city block.
float acrossOffset(const World& w, RoadKind kind, bool highIsUrban, bool lowIsUrban)
{
    const float rw = w.roadWidth();
    if (kind == RoadKind::Country)
        return rw + 1.3f;
    if (highIsUrban)
        return rw + 0.65f;
    return lowIsUrban ? -0.65f : rw + 1.3f;
}

struct PoleSpot {
    glm::vec3 base;  // on the ground
    glm::vec3 along; // the road's direction (+X or +Z)
};

float groundFor(const World& w, RoadKind kind, glm::vec2 p)
{
    if (kind == RoadKind::Street)
        return w.settings().kerbHeight;
    return groundAt(w, p);
}

// The pole-top attachment points: three power lines on the crossarm, and
// the cable lower down on the road side.
void attachPoints(const PoleSpot& s, glm::vec3 out[4])
{
    const glm::vec3 across = glm::cross(s.along, glm::vec3(0, 1, 0)); // horizontal, across the road
    if (streetkit::polesReady()) {
        // vvslov's pole: its `# wire` hang points (its X along the line, Z across, as streetkit::poleAt turns it).
        glm::vec3 hang[4];
        streetkit::poleWirePoints(hang);
        for (int i = 0; i < 4; ++i)
            out[i] = s.base + s.along * hang[i].x + glm::vec3(0.0f, hang[i].y, 0.0f) + across * hang[i].z;
        return;
    }
    const float H = poleHeight();
    const float top = s.base.y + H;
    out[0] = s.base + across * -1.05f + glm::vec3(0, H - 0.62f, 0);
    out[1] = s.base + across * 1.05f + glm::vec3(0, H - 0.62f, 0);
    out[2] = glm::vec3(s.base.x, top + 0.22f, s.base.z); // the pole-top pin
    out[3] = s.base + across * 0.16f + glm::vec3(0, H - 3.4f, 0);
}

void pole(MeshBuilder& mb, const PoleSpot& s, Random& rng, bool far, bool forCollision)
{
    const float H = poleHeight();
    const glm::vec3 b = s.base;
    const glm::vec3 across = glm::cross(s.along, glm::vec3(0, 1, 0));
    // (vvslov's poles stand upright, and the simple one further off stands where they do.)
    const glm::vec3 lean = glm::vec3(rng.range(-0.06f, 0.06f), 0.0f, rng.range(-0.06f, 0.06f)) * (streetkit::polesReady() ? 0.0f : 1.0f);
    const glm::vec3 tint = kWood * rng.range(0.85f, 1.15f);
    const glm::vec3 top = b + glm::vec3(0, H, 0);
    if (far || forCollision) {
        mb.cylinder(b - glm::vec3(0, 0.3f, 0), 0.15f, H + 0.3f, tint, Material::Plain, far ? 5 : 8);
        if (far)
            mb.box(top - across * 1.2f + glm::vec3(0, -0.75f, 0) - s.along * 0.05f,
                   top + across * 1.2f + glm::vec3(0, -0.62f, 0) + s.along * 0.05f, kArm, Material::Plain);
        return;
    }
    // The pole: tapered, a little out of true.
    mb.loft({{b - glm::vec3(0, 0.3f, 0), 0.165f, 0.165f, tint * 0.8f},
             {b + glm::vec3(0, 0.35f, 0), 0.16f, 0.16f, tint * 0.85f}, // darker where the grass and rain reach
             {b + glm::vec3(0, 2.0f, 0) + lean * 0.2f, 0.155f, 0.155f, tint},
             {top + lean, 0.12f, 0.12f, tint * 1.05f}},
            {1, 0, 0}, {0, 0, -1}, 10, Material::Plain, false, true);
    // Climbing-step holes and tags: a numbered aluminium tag at eye height.
    const glm::vec3 face = -across; // toward the road... or away; either way it's seen
    mb.box(b + glm::vec3(0, 1.55f, 0) + face * 0.16f - s.along * 0.04f, b + glm::vec3(0, 1.68f, 0) + face * 0.17f + s.along * 0.04f,
           glm::vec3(0.7f, 0.7f, 0.68f), Material::Metal);
    // The crossarm, its two braces, and the insulators on it.
    const glm::vec3 armY = top + lean + glm::vec3(0, -0.75f, 0);
    mb.box(armY - across * 1.25f - s.along * 0.05f - glm::vec3(0, 0.05f, 0), armY + across * 1.25f + s.along * 0.05f + glm::vec3(0, 0.05f, 0),
           kArm * rng.range(0.85f, 1.1f), Material::Plain);
    for (float side : {-1.0f, 1.0f}) {
        const glm::vec3 a = armY + across * (0.65f * side) - glm::vec3(0, 0.05f, 0);
        const glm::vec3 c = top + lean + glm::vec3(0, -1.45f, 0);
        const glm::vec3 w = s.along * 0.02f;
        mb.quad(c - w, c + w, a + w, a - w, kGalv, Material::Metal);
        mb.quad(c + w, c - w, a - w, a + w, kGalv, Material::Metal);
    }
    for (float side : {-1.05f, 1.05f}) {
        const glm::vec3 base = armY + across * side + glm::vec3(0, 0.05f, 0);
        mb.cylinder(base, 0.012f, 0.06f, kGalv, Material::Metal, 6);
        mb.cylinder(base + glm::vec3(0, 0.05f, 0), 0.05f, 0.1f, kGlass, Material::Plain, 10);
        mb.cylinder(base + glm::vec3(0, 0.08f, 0), 0.065f, 0.02f, kGlass * 1.1f, Material::Plain, 10);
    }
    // The pole-top pin insulator.
    mb.cylinder(top + lean, 0.05f, 0.14f, kGlass, Material::Plain, 10);
    mb.cylinder(top + lean + glm::vec3(0, 0.1f, 0), 0.066f, 0.02f, kGlass * 1.1f, Material::Plain, 10);
    // The cable's clamp lower down.
    mb.box(b + across * 0.1f + glm::vec3(-0.05f, H - 3.46f, -0.05f) + lean * 0.7f,
           b + across * 0.2f + glm::vec3(0.05f, H - 3.36f, 0.05f) + lean * 0.7f, kGalv * 0.6f, Material::Metal);
    // Every few poles: a transformer drum, its bushings and the drop wire.
    if (rng.chance(0.28f)) {
        const glm::vec3 c = b - across * 0.42f + glm::vec3(0, H - 2.6f, 0) + lean * 0.75f;
        mb.cylinder(c, 0.3f, 1.05f, glm::vec3(0.42f, 0.44f, 0.43f), Material::Metal, 14);
        mb.cylinder(c + glm::vec3(0, 1.05f, 0), 0.31f, 0.05f, glm::vec3(0.36f), Material::Metal, 14);
        mb.cylinder(c + glm::vec3(0, 1.1f, 0), 0.04f, 0.16f, glm::vec3(0.25f, 0.27f, 0.28f), Material::Plain, 8);
        mb.box(c + across * 0.26f + glm::vec3(-0.06f, 0.3f, -0.06f), c + across * 0.36f + glm::vec3(0.06f, 0.75f, 0.06f),
               glm::vec3(0.35f), Material::Metal); // the mounting bracket
    }
}

// One wire from a to b, sagging `sag` metres in the middle: a chain of thin
// crossed strips (seen from any side).
void wire(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float sag, float thick, const glm::vec3& color)
{
    const int segs = 12;
    const glm::vec3 d = b - a;
    glm::vec3 side = glm::cross(glm::normalize(d), glm::vec3(0, 1, 0));
    if (glm::length(side) < 1e-3f)
        side = {1, 0, 0};
    side = glm::normalize(side) * (thick * 0.5f);
    const glm::vec3 up(0, thick * 0.5f, 0);
    glm::vec3 prev = a;
    for (int i = 1; i <= segs; ++i) {
        const float t = float(i) / float(segs);
        const glm::vec3 p = a + d * t - glm::vec3(0, sag * 4.0f * t * (1.0f - t), 0);
        mb.quad(prev - side, p - side, p + side, prev + side, color, Material::Plain);
        mb.quad(prev + side, p + side, p - side, prev - side, color, Material::Plain);
        mb.quad(prev - up, prev + up, p + up, p - up, color, Material::Plain);
        mb.quad(prev + up, prev - up, p - up, p + up, color, Material::Plain);
        prev = p;
    }
}

// One road strip's poles (two of them) and the wires from each to the next.
void strip(MeshBuilder& mb, const World& w, RoadKind kind, glm::vec2 corner, bool alongX, float acrossOff, bool nextHasPoles,
           uint64_t seed, bool far, bool forCollision, bool kitPoles)
{
    const float rw = w.roadWidth();
    const glm::vec3 along = alongX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    auto spotAt = [&](float a) {
        const glm::vec2 p = alongX ? glm::vec2(corner.x + a, corner.y + acrossOff) : glm::vec2(corner.x + acrossOff, corner.y + a);
        return PoleSpot{{p.x, groundFor(w, kind, p), p.y}, along};
    };
    const float first = rw + 19.5f;
    for (int k = 0; k < 2; ++k) {
        const float a = first + kPoleSpacing * float(k);
        const PoleSpot s = spotAt(a);
        Random rng(hashOf(seed, 3, k));
        // Out in the country, check the pole isn't standing in a river or the lake.
        if (kind == RoadKind::Country && s.base.y < 0.4f)
            continue;
        const uint64_t id = hashOf(seed, 0x701e, k);
        const bool down = anyFelled() && felled(FelledKind::Pole, id);
        if (!down && !kitPoles) // a pole a storm brought down is drawn lying where it fell (weather/StormDamageView)
            pole(mb, s, rng, far, forCollision);
        if (far || forCollision)
            continue;
        if (anyFelled() && felled(FelledKind::Span, id))
            continue; // its wires are down
        if (k == 1 && !nextHasPoles)
            continue; // the line ends here
        const PoleSpot n = spotAt(a + kPoleSpacing);
        if (kind == RoadKind::Country && n.base.y < 0.4f)
            continue;
        glm::vec3 pa[4], pb[4];
        attachPoints(s, pa);
        attachPoints(n, pb);
        // (The older pole's points are its insulators' feet; vvslov's are where the wire sits.)
        const glm::vec3 lift(0.0f, streetkit::polesReady() ? 0.0f : 0.12f, 0.0f);
        for (int i = 0; i < 3; ++i)
            wire(mb, pa[i] + lift, pb[i] + lift, 0.75f + 0.08f * float(i), 0.03f, kWire);
        wire(mb, pa[3], pb[3], 1.05f, 0.045f, kWire * 0.8f); // the phone / cable line: heavier, sags more
    }
}

// The poles of one strip, without building anything (the same spots, lean and
// transformer drums as strip() and pole() make).
void stripSites(const World& w, RoadKind kind, glm::vec2 corner, bool alongX, float acrossOff, uint64_t seed, bool nextHasPoles,
                uint64_t nextSeed, bool prevHasPoles, uint64_t prevSeed, std::vector<PoleSite>& out)
{
    const float rw = w.roadWidth();
    const float H = poleHeight();
    const bool kit = streetkit::polesReady(); // vvslov's poles stand upright (the model isn't leant)
    const glm::vec3 along = alongX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    // The road's middle is at rw / 2 across the strip.
    const float toRoadSign = acrossOff > rw * 0.5f ? -1.0f : 1.0f;
    for (int k = 0; k < 2; ++k) {
        const float a = rw + 19.5f + kPoleSpacing * float(k);
        const glm::vec2 p = alongX ? glm::vec2(corner.x + a, corner.y + acrossOff) : glm::vec2(corner.x + acrossOff, corner.y + a);
        PoleSite s;
        s.base = {p.x, groundFor(w, kind, p), p.y};
        if (kind == RoadKind::Country && s.base.y < 0.4f)
            continue;
        Random rng(hashOf(seed, 3, k));
        const glm::vec3 lean(rng.range(-0.06f, 0.06f), 0.0f, rng.range(-0.06f, 0.06f));
        (void)rng.range(0.85f, 1.15f); // tint
        (void)rng.range(0.85f, 1.1f);  // crossarm tint
        s.transformer = rng.chance(0.28f);
        s.id = hashOf(seed, 0x701e, k);
        s.top = s.base + glm::vec3(0.0f, H, 0.0f) + (kit ? glm::vec3(0.0f) : lean);
        s.along = along;
        s.toRoad = alongX ? glm::vec2(0.0f, toRoadSign) : glm::vec2(toRoadSign, 0.0f);
        s.street = kind == RoadKind::Street;
        // The span on to the next pole (as strip() hangs it).
        if (k == 0 || nextHasPoles) {
            const float an = a + kPoleSpacing;
            const glm::vec2 pn = alongX ? glm::vec2(corner.x + an, corner.y + acrossOff) : glm::vec2(corner.x + acrossOff, corner.y + an);
            const glm::vec3 nb{pn.x, groundFor(w, kind, pn), pn.y};
            if (!(kind == RoadKind::Country && nb.y < 0.4f)) {
                s.hasNext = true;
                s.nextId = k == 0 ? hashOf(seed, 0x701e, 1) : hashOf(nextSeed, 0x701e, 0);
                s.nextBase = nb;
                Random nr(k == 0 ? hashOf(seed, 3, 1) : hashOf(nextSeed, 3, 0));
                const glm::vec3 nlean(nr.range(-0.06f, 0.06f), 0.0f, nr.range(-0.06f, 0.06f));
                s.nextTop = nb + glm::vec3(0.0f, H, 0.0f) + (kit ? glm::vec3(0.0f) : nlean);
            }
        }
        // The span coming in from the pole before.
        if (k == 1) {
            const glm::vec2 pp = alongX ? glm::vec2(corner.x + a - kPoleSpacing, corner.y + acrossOff)
                                        : glm::vec2(corner.x + acrossOff, corner.y + a - kPoleSpacing);
            if (!(kind == RoadKind::Country && groundFor(w, kind, pp) < 0.4f)) {
                s.hasPrev = true;
                s.prevId = hashOf(seed, 0x701e, 0);
            }
        } else if (prevHasPoles) {
            const glm::vec2 pp = alongX ? glm::vec2(corner.x + a - kPoleSpacing, corner.y + acrossOff)
                                        : glm::vec2(corner.x + acrossOff, corner.y + a - kPoleSpacing);
            if (!(kind == RoadKind::Country && groundFor(w, kind, pp) < 0.4f)) {
                s.hasPrev = true;
                s.prevId = hashOf(prevSeed, 0x701e, 1);
            }
        }
        out.push_back(s);
    }
}

uint64_t blockPoleSeed(const World& w, int bx, int bz)
{
    return hashOf(w.settings().seed, 0x9013, legacyBlock(bx), legacyBlock(bz));
}

// Does the X strip at (bx, bz) carry on into the one at (bx + 1, bz) (same side of the road)?
bool continuesX(const World& w, int bx, int bz)
{
    if (!polesX(w, bx, bz) || !polesX(w, bx + 1, bz))
        return false;
    const float off = acrossOffset(w, w.roadX(bx, bz), w.blockKind(bx, bz) == BlockKind::Urban, w.blockKind(bx, bz - 1) == BlockKind::Urban);
    return acrossOffset(w, w.roadX(bx + 1, bz), w.blockKind(bx + 1, bz) == BlockKind::Urban, w.blockKind(bx + 1, bz - 1) == BlockKind::Urban) == off;
}

bool continuesZ(const World& w, int bx, int bz)
{
    if (!polesZ(w, bx, bz) || !polesZ(w, bx, bz + 1))
        return false;
    const float off = acrossOffset(w, w.roadZ(bx, bz), w.blockKind(bx, bz) == BlockKind::Urban, w.blockKind(bx - 1, bz) == BlockKind::Urban);
    return acrossOffset(w, w.roadZ(bx, bz + 1), w.blockKind(bx, bz + 1) == BlockKind::Urban, w.blockKind(bx - 1, bz + 1) == BlockKind::Urban) == off;
}

} // namespace

void poleAttachPoints(const glm::vec3& base, const glm::vec3& along, glm::vec3 out[4])
{
    attachPoints(PoleSpot{base, along}, out);
}

void polesForBlock(const World& w, int bx, int bz, std::vector<PoleSite>& out)
{
    const int n = w.blocksPerSide();
    if (bx < 1 || bz < 1 || bx >= n - 1 || bz >= n - 1 || w.blockKind(bx, bz) == BlockKind::Landmark)
        return;
    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * w.pitch();
    const uint64_t seed = blockPoleSeed(w, bx, bz);
    if (polesX(w, bx, bz)) {
        const RoadKind kind = w.roadX(bx, bz);
        const float off = acrossOffset(w, kind, w.blockKind(bx, bz) == BlockKind::Urban, w.blockKind(bx, bz - 1) == BlockKind::Urban);
        // (bx - 1 is never below 0 here: polesForBlock starts at block 1)
        stripSites(w, kind, c, true, off, hashOf(seed, 1), continuesX(w, bx, bz), hashOf(blockPoleSeed(w, bx + 1, bz), 1),
                   continuesX(w, bx - 1, bz), hashOf(blockPoleSeed(w, bx - 1, bz), 1), out);
    }
    if (polesZ(w, bx, bz)) {
        const RoadKind kind = w.roadZ(bx, bz);
        const float off = acrossOffset(w, kind, w.blockKind(bx, bz) == BlockKind::Urban, w.blockKind(bx - 1, bz) == BlockKind::Urban);
        stripSites(w, kind, c, false, off, hashOf(seed, 2), continuesZ(w, bx, bz), hashOf(blockPoleSeed(w, bx, bz + 1), 2),
                   continuesZ(w, bx, bz - 1), hashOf(blockPoleSeed(w, bx, bz - 1), 2), out);
    }
}

void powerLinesForBlock(MeshBuilder& mb, const World& w, int bx, int bz, bool far, bool forCollision, bool kitPoles)
{
    kitPoles = kitPoles && !far && !forCollision && streetkit::polesReady();
    const int n = w.blocksPerSide();
    if (bx < 1 || bz < 1 || bx >= n - 1 || bz >= n - 1)
        return;
    if (w.blockKind(bx, bz) == BlockKind::Landmark)
        return;
    const float pitch = w.pitch();
    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * pitch;
    const uint64_t seed = hashOf(w.settings().seed, 0x9013, legacyBlock(bx), legacyBlock(bz));
    const size_t firstVertex = mb.vertexCount();
    if (polesX(w, bx, bz)) {
        const RoadKind kind = w.roadX(bx, bz);
        const float off = acrossOffset(w, kind, w.blockKind(bx, bz) == BlockKind::Urban, w.blockKind(bx, bz - 1) == BlockKind::Urban);
        const bool nextSame =
            polesX(w, bx + 1, bz) &&
            acrossOffset(w, w.roadX(bx + 1, bz), w.blockKind(bx + 1, bz) == BlockKind::Urban, w.blockKind(bx + 1, bz - 1) == BlockKind::Urban) == off;
        strip(mb, w, kind, c, true, off, nextSame, hashOf(seed, 1), far, forCollision, kitPoles);
    }
    if (polesZ(w, bx, bz)) {
        const RoadKind kind = w.roadZ(bx, bz);
        const float off = acrossOffset(w, kind, w.blockKind(bx, bz) == BlockKind::Urban, w.blockKind(bx - 1, bz) == BlockKind::Urban);
        const bool nextSame =
            polesZ(w, bx, bz + 1) &&
            acrossOffset(w, w.roadZ(bx, bz + 1), w.blockKind(bx, bz + 1) == BlockKind::Urban, w.blockKind(bx - 1, bz + 1) == BlockKind::Urban) == off;
        strip(mb, w, kind, c, false, off, nextSame, hashOf(seed, 2), far, forCollision, kitPoles);
    }
    // Metal's texture coordinate x is its roughness: dull galvanised steel.
    for (size_t i = firstVertex; i < mb.vertexCount(); ++i) {
        redline::Vertex& v = mb.data().vertices[i];
        if (int(v.material + 0.5f) == int(Material::Metal))
            v.uv.x = 0.55f;
    }
}

} // namespace sandbox
