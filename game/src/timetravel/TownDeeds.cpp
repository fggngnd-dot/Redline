#include "timetravel/TownDeeds.h"

#include "Foliage.h"
#include "GroundMeshes.h"
#include "Random.h"
#include "Signs.h"
#include "StreetProps.h"
#include "Surfaces.h"
#include "WorldMeshes.h"
#include "springfield/Calendar.h"
#include "springfield/Springfield.h"
#include "springfield/Square.h"
#include "trees/Species.h"

#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

// clang-format off
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
// clang-format on

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::timetravel {

using redline::Material;
using redline::MeshBuilder;
using springfield::stamp;

namespace {

constexpr int kSeedlingsFrom = 19480401, kSeedlingsTo = 19691231; // the state nursery's first spring .. the plaza
constexpr float kReach = 2.0f;
constexpr float kDrawn = 420.0f; // the sign's neon, from down the street

// A year or two old: a whip with a few big leaves at the top, or bare in winter.
void whip(MeshBuilder& mb, float height, bool bare, const glm::vec3& tint, uint64_t seed)
{
    Random r(seed);
    mb.texture = surfaces().bark;
    const glm::vec3 lean{r.range(-0.05f, 0.05f), 1.0f, r.range(-0.05f, 0.05f)};
    std::vector<redline::LoftRing> rings;
    for (int i = 0; i <= 5; ++i) {
        const float t = float(i) / 5.0f, w = glm::mix(0.006f + height * 0.004f, 0.002f, t);
        rings.push_back({lean * (height * t) + glm::vec3(std::sin(t * 5.0f) * 0.012f * height, 0.0f, 0.0f), w, w});
    }
    mb.loft(rings, {1, 0, 0}, {0, 0, 1}, 7, Material::Plain);
    mb.texture = -1;
    if (!bare)
        leafMass(mb, lean * (height * 0.45f), glm::vec3(0.13f + height * 0.12f, height * 0.32f, 0.13f + height * 0.12f), seed, 1, 0.16f + 0.06f * height, tint,
                 14.0f / (4.19f * std::pow(0.13f + height * 0.12f, 2.0f) * height * 0.32f));
}

void oak(MeshBuilder& mb, float height, float trunk, trees::Season season, uint64_t seed, int lod)
{
    SpeciesLook look = trees::speciesLook(trees::Species::RedOak, season);
    if (height < 1.6f) {
        whip(mb, height, look.bare, look.leafTint, seed);
        return;
    }
    // Grown in the open: broad, its lowest limbs left on, and more so the older it is.
    const float old = std::clamp((height - 4.0f) / 14.0f, 0.0f, 1.0f);
    look.height = height;
    look.clearTrunk = glm::mix(0.26f, 0.17f, old);
    look.crownWidth = glm::mix(0.27f, 0.43f, old);
    look.crownSquash = glm::mix(1.2f, 0.88f, old);
    look.leader = glm::mix(0.9f, 0.45f, old);
    look.limbs = 4 + int(old * 4.0f);
    look.lean = 0.02f * height;
    look.trunkGirth = trunk / (0.10f + 0.016f * height);
    // The town's one big tree, looked at from under it: finer leaves than the woods' trees, and more of them.
    look.cardSize = glm::mix(0.45f, lod == 0 ? 0.58f : look.cardSize, std::clamp(height / 11.0f, 0.0f, 1.0f));
    look.density *= lod == 0 ? glm::mix(1.0f, 4.2f, old) : 1.25f;
    speciesTree(mb, glm::vec3(0.0f), look, seed, lod);
}

void bedMesh(MeshBuilder& mb, bool plaza)
{
    // Three metres square in a poured kerb, its corners cut; then turned earth, a little higher in the middle.
    const float h = 1.5f, w = 0.18f, top = plaza ? 0.42f : 0.16f, cut = 0.35f;
    const glm::vec2 out[8] = {{-h + cut, -h}, {h - cut, -h}, {h, -h + cut}, {h, h - cut}, {h - cut, h}, {-h + cut, h}, {-h, h - cut}, {-h, -h + cut}};
    mb.texture = plaza ? surfaces().brickRed : surfaces().concrete;
    const glm::vec3 kerb = plaza ? glm::vec3(0.95f, 0.88f, 0.84f) : glm::vec3(1.12f, 1.1f, 1.04f);
    auto at = [](glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); };
    for (int i = 0; i < 8; ++i) {
        const glm::vec2 a = out[i], b = out[(i + 1) % 8], ai = a * (1.0f - w / h), bi = b * (1.0f - w / h);
        mb.quad(at(b, 0.0f), at(a, 0.0f), at(a, top), at(b, top), kerb, Material::Concrete);
        mb.quad(at(a, top), at(ai, top), at(bi, top), at(b, top), kerb * 1.03f, Material::Concrete);
        mb.quad(at(ai, 0.02f), at(bi, 0.02f), at(bi, top), at(ai, top), kerb * 0.8f, Material::Concrete);
    }
    mb.texture = surfaces().sand;
    Random r(0xBED);
    constexpr int n = 10;
    glm::vec3 g[n + 1][n + 1];
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const glm::vec2 u = glm::vec2(float(i), float(j)) / float(n) * 2.0f - 1.0f;
            const float d = std::min(glm::length(u), 1.0f);
            glm::vec2 p = u * (h - w);
            const float over = std::abs(p.x) + std::abs(p.y) - (2.0f * h - cut - 2.0f * w); // the cut corners
            if (over > 0.0f)
                p -= glm::sign(p) * over * 0.5f;
            g[j][i] = {p.x, top - 0.07f + 0.10f * (1.0f - d * d) + (i % n && j % n ? r.range(-0.018f, 0.018f) : 0.0f), p.y};
        }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i)
            mb.quad(g[j][i], g[j + 1][i], g[j + 1][i + 1], g[j][i + 1], glm::vec3(0.40f, 0.30f, 0.22f) * r.range(0.9f, 1.08f), Material::Plain);
    mb.texture = -1;
}

// A slatted crate of balled seedlings and the nursery's board behind it.
void crateMesh(MeshBuilder& mb)
{
    Random r(0xC4A7E);
    const Surfaces& s = surfaces();
    const glm::vec3 pine{0.86f, 0.70f, 0.48f};
    mb.texture = s.wood;
    const float hx = 0.52f, hz = 0.34f;
    for (float x : {-hx, hx - 0.035f})
        for (float z : {-hz, hz - 0.035f})
            mb.box({x, 0.0f, z}, {x + 0.035f, 0.33f, z + 0.035f}, pine * 0.9f, Material::Plain);
    for (int k = 0; k < 3; ++k) {
        const float y = 0.02f + 0.108f * float(k), c = r.range(0.85f, 1.05f);
        mb.box({-hx - 0.012f, y, -hz - 0.012f}, {hx + 0.012f, y + 0.085f, -hz}, pine * c, Material::Plain, false);
        mb.box({-hx - 0.012f, y, hz}, {hx + 0.012f, y + 0.085f, hz + 0.012f}, pine * r.range(0.85f, 1.05f), Material::Plain, false);
        mb.box({-hx - 0.012f, y, -hz}, {-hx, y + 0.085f, hz}, pine * r.range(0.85f, 1.05f), Material::Plain, false);
        mb.box({hx, y, -hz}, {hx + 0.012f, y + 0.085f, hz}, pine * r.range(0.85f, 1.05f), Material::Plain, false);
    }
    // Burlap balls and what grows in them.
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 5; ++i) {
            const glm::vec3 p{-0.40f + 0.2f * float(i) + r.range(-0.02f, 0.02f), 0.2f, -0.21f + 0.21f * float(j) + r.range(-0.02f, 0.02f)};
            mb.texture = s.cotton;
            mb.ellipsoid(p, {0.085f, 0.10f, 0.085f}, glm::vec3(0.62f, 0.50f, 0.33f) * r.range(0.85f, 1.1f), Material::Plain, 10, 7);
            const size_t first = mb.vertexCount();
            whip(mb, r.range(0.30f, 0.46f), false, glm::vec3(0.9f, 1.0f, 0.75f), hashOf(0x5EEDull, uint64_t(j * 5 + i)));
            mb.transformFrom(first, glm::mat3(1.0f), p + glm::vec3(0.0f, 0.08f, 0.0f));
        }
    // The board on two stakes.
    mb.texture = s.wood;
    for (float x : {-0.62f, 0.58f})
        mb.box({x, 0.0f, -0.62f}, {x + 0.045f, 1.36f, -0.575f}, pine * 0.8f, Material::Plain, false);
    mb.box({-0.86f, 1.02f, -0.572f}, {0.86f, 1.26f, -0.55f}, glm::vec3(0.90f, 0.86f, 0.76f), Material::Plain, false);
    mb.box({-0.86f, 1.02f, -0.645f}, {0.86f, 1.26f, -0.622f}, glm::vec3(0.90f, 0.86f, 0.76f), Material::Plain, false);
    mb.texture = -1;
    if (const SignRef* sign = signNamed("FREE RED OAK SEEDLINGS")) {
        wallSign(mb, {0.0f, 1.14f, -0.545f}, {0, 0, 1}, 0.205f, *sign);
        wallSign(mb, {0.0f, 1.14f, -0.65f}, {0, 0, -1}, 0.205f, *sign);
    }
}

// A paper rack: a sheet steel box on a post with a sloped shelf of papers and a slot for the coin.
void rackMesh(MeshBuilder& mb)
{
    const Surfaces& s = surfaces();
    const glm::vec3 green{0.07f, 0.17f, 0.12f}, steel{0.5f, 0.5f, 0.49f}, paper{0.80f, 0.78f, 0.71f};
    mb.texture = s.metal;
    mb.box({-0.24f, 0.0f, -0.2f}, {0.24f, 0.035f, 0.2f}, green * 0.7f, Material::Metal);
    for (float x : {-0.21f, 0.18f})
        mb.box({x, 0.03f, -0.17f}, {x + 0.03f, 0.55f, -0.14f}, green, Material::Metal);
    mb.box({-0.25f, 0.50f, -0.19f}, {0.25f, 0.56f, 0.17f}, green, Material::Metal, false);
    mb.box({-0.25f, 0.56f, -0.19f}, {0.25f, 1.12f, -0.15f}, green, Material::Metal);
    for (float x : {-0.25f, 0.22f})
        mb.box({x, 0.56f, -0.15f}, {x + 0.03f, 0.80f, 0.17f}, green, Material::Metal);
    mb.box({0.10f, 0.94f, -0.15f}, {0.21f, 1.08f, -0.05f}, steel, Material::Metal, false); // the coin box
    mb.box({0.135f, 1.02f, -0.05f}, {0.175f, 1.028f, -0.047f}, glm::vec3(0.02f), Material::Plain);
    mb.texture = -1;
    // The papers, folded, standing back in the tray: the name, a headline, a picture and grey columns.
    const glm::vec3 o{-0.21f, 0.58f, 0.12f}, u{0.42f, 0.0f, 0.0f}, v{0.0f, 0.33f, -0.19f};
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    for (int k = 4; k >= 0; --k) {
        const glm::vec3 a = o - n * (0.013f * float(k)) + glm::vec3(0.003f * float(k % 2), 0, 0);
        mb.quad(a, a + u, a + u + v, a + v, paper * (1.0f - 0.03f * float(k)), Material::Plain);
        mb.quad(a + v, a + u + v, a + u + v - n * 0.012f, a + v - n * 0.012f, paper * 0.85f, Material::Plain);
    }
    auto bar = [&](float u0, float u1, float v0, float v1, float grey) {
        const glm::vec3 a = o + n * 0.0015f;
        mb.quad(a + u * u0 + v * v0, a + u * u1 + v * v0, a + u * u1 + v * v1, a + u * u0 + v * v1, glm::vec3(grey), Material::Plain);
    };
    bar(0.12f, 0.88f, 0.90f, 0.965f, 0.06f);
    bar(0.04f, 0.96f, 0.875f, 0.88f, 0.1f);
    bar(0.04f, 0.60f, 0.76f, 0.85f, 0.05f);
    bar(0.24f, 0.60f, 0.42f, 0.70f, 0.22f);
    bar(0.64f, 0.96f, 0.79f, 0.85f, 0.08f);
    for (int c = 0; c < 5; ++c)
        for (int l = 0; l < 12; ++l) {
            const float y = 0.04f + 0.057f * float(l);
            if (!((c == 1 || c == 2) && y > 0.36f))
                bar(0.04f + 0.187f * float(c), 0.04f + 0.187f * float(c) + 0.165f, y, y + 0.022f, 0.42f);
        }
}

} // namespace

glm::vec2 squareCentre(const World& w)
{
    return w.blockMin(springfield::kSquareLine, springfield::kSquareLine) - glm::vec2(w.roadWidth() * 0.5f);
}

glm::vec2 treeBed(const World& w) { return squareCentre(w) + glm::vec2(-23.6f, 21.1f); }

bool plantable(const World& w, glm::vec2 at)
{
    if (w.springfield() && glm::distance(at, treeBed(w)) < 1.6f)
        return true;
    const int bx = w.blockX(at.x), bz = w.blockZ(at.y);
    if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide())
        return false;
    const glm::vec2 lo = w.blockMin(bx, bz), in = at - lo;
    const float size = w.settings().blockSize;
    const BlockKind kind = w.blockKind(bx, bz);
    if (kind == BlockKind::Park)
        return in.x > 5.0f && in.y > 5.0f && in.x < size - 5.0f && in.y < size - 5.0f && std::abs(in.x - size * 0.5f) > 2.2f && std::abs(in.y - size * 0.5f) > 2.2f;
    if (kind == BlockKind::Rural)
        return true;
    if (kind != BlockKind::Urban)
        return false;
    const BlockPlan b = w.planBlock(bx, bz);
    auto inside = [&](const glm::vec4& r, float grow) { return at.x > r.x - grow && at.y > r.y - grow && at.x < r.z + grow && at.y < r.w + grow; };
    if (std::none_of(b.yards.begin(), b.yards.end(), [&](const glm::vec4& y) { return inside(y, -0.4f); }))
        return false;
    std::vector<BuildingBox> walls;
    for (const Lot& l : b.lots)
        buildingShape(l, b.density, walls, true);
    for (const Shed& s : b.sheds)
        if (inside({s.x0, s.z0, s.x1, s.z1}, 1.2f))
            return false;
    return std::none_of(walls.begin(), walls.end(), [&](const BuildingBox& x) { return inside({x.min.x, x.min.y, x.max.x, x.max.y}, 1.2f); }) &&
           std::none_of(b.drives.begin(), b.drives.end(), [&](const glm::vec4& d) { return inside(d, 0.4f); });
}

TownDeeds::~TownDeeds() = default;

std::unique_ptr<redline::Mesh> TownDeeds::make(redline::MeshBuilder& mb) const
{
    if (!drawing)
        return nullptr;
    mb.data().bounds = {};
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return std::make_unique<redline::Mesh>(mb.data());
}

void TownDeeds::leave(Simulation& sim)
{
    for (Oak& o : m_oaks)
        if (!o.trunk.IsInvalid())
            sim.physics().removeAndDestroy(o.trunk);
    m_oaks.clear();
}

std::vector<PlantedTree> TownDeeds::standing(const World& w, const Date& today) const
{
    std::vector<PlantedTree> out;
    for (const PlantedTree& t : record.trees()) {
        if (t.day > stamp(today))
            continue;
        // Something has been built there since?
        const int bx = w.blockX(t.at.x), bz = w.blockZ(t.at.y);
        std::vector<BuildingBox> walls;
        if (w.blockKind(bx, bz) == BlockKind::Urban) {
            const BlockPlan b = w.planBlock(bx, bz);
            for (const Lot& l : b.lots)
                buildingShape(l, b.density, walls, true);
        }
        if (std::none_of(walls.begin(), walls.end(), [&](const BuildingBox& b) {
                return t.at.x > b.min.x - 0.6f && t.at.x < b.max.x + 0.6f && t.at.y > b.min.y - 0.6f && t.at.y < b.max.y + 0.6f;
            }))
            out.push_back(t);
    }
    return out;
}

void TownDeeds::growTrees(Simulation& sim, const Date& today)
{
    leave(sim);
    m_grown = stamp(today);
    const World& w = sim.world();
    if (!w.springfield())
        return;
    const trees::Season season = trees::seasonForMonth(today.month);
    for (const PlantedTree& t : standing(w, today)) {
        Oak o;
        const float years = std::max(yearsBetween(t.day, today), 0.0f), trunk = trunkRadius(years);
        o.height = treeHeight(years);
        const bool inBed = glm::distance(t.at, treeBed(w)) < 1.6f;
        const float bed = !inBed ? 0.0f : today.year >= 1970 ? 0.43f : 0.17f;
        const bool town = w.blockKind(w.blockX(t.at.x), w.blockZ(t.at.y)) != BlockKind::Rural;
        o.foot = {t.at.x, (town ? w.settings().kerbHeight : w.groundHeight(t.at)) + bed, t.at.y};
        const uint64_t seed = hashOf(uint64_t(t.day), int(t.at.x * 10.0f), int(t.at.y * 10.0f));
        for (int lod = 0; lod < 3 && drawing; ++lod) {
            MeshBuilder mb;
            oak(mb, o.height, trunk, season, seed, lod);
            o.lod[lod] = make(mb);
        }
        if (trunk > 0.03f) { // something to walk, or drive, into
            const float half = std::min(o.height * 0.12f + 0.8f, 2.5f);
            o.trunk = sim.physics().addStatic(new JPH::CylinderShape(half, trunk * 1.05f, std::min(0.02f, trunk * 0.4f)), o.foot + glm::vec3(0.0f, half, 0.0f));
        }
        m_oaks.push_back(std::move(o));
    }
}

TownDeeds::Sign TownDeeds::sign(const Date& today) const
{
    const int day = stamp(today);
    if (!m_springfield || today.year < 1930)
        return Sign::None;
    const springfield::Changes c = record.changes(today);
    if (c.wrecked >> uint32_t(Front::WalkOver) & 1u)
        return Sign::None;
    using springfield::BootShop;
    if (c.bootShop == BootShop::Kept)
        return Sign::Lit;
    if (c.bootShop == BootShop::Boarded)
        return Sign::Dark;
    if (c.bootShop == BootShop::Gone || today.year >= 1970)
        return Sign::None;
    if (record.shopSaved() == day)
        return Sign::Dark; // off, until somebody has looked at the wiring
    if (record.shopSaved() != 0 && record.shopSaved() < day)
        return Sign::Lit;
    return day >= 19550101 && day < kShopFire ? Sign::Faulty : Sign::Lit;
}

void TownDeeds::enter(Simulation& sim, const Date& today)
{
    const World& w = sim.world();
    m_springfield = w.springfield();
    m_racks.clear();
    m_named.clear();
    m_sparks.clear();
    m_neonLit.reset();
    m_neonDark.reset();
    m_leverUp.reset();
    m_leverDown.reset();
    growTrees(sim, today);
    m_bedHere = m_crateHere = false;
    m_sign = Sign::None;
    if (!m_springfield)
        return;
    const float k = w.settings().kerbHeight;
    const glm::vec2 c = squareCentre(w), bed = treeBed(w);
    const int day = stamp(today), line = springfield::kSquareLine;
    m_bedAt = {bed.x, k + 0.03f, bed.y};
    m_crateAt = {bed.x + 2.6f, k + 0.03f, bed.y + 0.2f};
    const bool planted = record.treeNear(bed, 1.6f, day + 1) != nullptr;
    m_crateHere = day >= kSeedlingsFrom && day <= kSeedlingsTo;
    m_bedHere = m_crateHere || planted;
    {
        MeshBuilder mb;
        bedMesh(mb, today.year >= 1970);
        m_bed = make(mb);
    }
    if (!m_crate) {
        MeshBuilder crate, rack, seedling, spark;
        crateMesh(crate);
        m_crate = make(crate);
        rackMesh(rack);
        m_rack = make(rack);
        whip(seedling, 0.42f, false, glm::vec3(0.9f, 1.0f, 0.75f), 77);
        seedling.texture = surfaces().cotton;
        seedling.ellipsoid({0.0f, -0.05f, 0.0f}, {0.085f, 0.10f, 0.085f}, {0.62f, 0.50f, 0.33f}, Material::Plain, 12, 8);
        m_seedlingMesh = make(seedling);
        spark.box({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, {1.0f, 0.62f, 0.22f}, Material::Emissive, false);
        m_spark = make(spark);
    }
    // The square's buildings, by name.
    for (int z = line - 1; z <= line; ++z)
        for (int x = line - 1; x <= line; ++x) {
            const BlockPlan b = w.planBlock(x, z);
            for (const Lot& l : b.lots) {
                if (l.front == Front::None)
                    continue;
                m_named.push_back({l.front, l.seed});
                if (l.front != Front::WalkOver)
                    continue;
                const springfield::BootSignSpot spot = springfield::bootSignSpot(l, k);
                m_signAt = spot.middle;
                m_wires = spot.wires;
                m_lever = spot.lever;
                m_signOut = spot.out;
                MeshBuilder lit, dark, up, down;
                springfield::bootNeon(lit, l, k, true);
                springfield::bootNeon(dark, l, k, false);
                m_neonLit = make(lit);
                m_neonDark = make(dark);
                for (int on = 0; on < 2; ++on) { // the handle: up is on
                    MeshBuilder& mb = on ? up : down;
                    const glm::vec3 a = spot.lever + spot.out * 0.012f, e = glm::vec3(0.0f, on ? 0.10f : -0.10f, 0.0f) + spot.out * 0.055f;
                    mb.texture = -1;
                    mb.loft({{a - spot.out * 0.02f, 0.011f, 0.011f}, {a + e, 0.011f, 0.011f}}, spot.along, glm::vec3(0, 1, 0), 10, Material::Metal);
                    for (redline::Vertex& v : mb.data().vertices)
                        v.color = glm::vec3(0.16f);
                    mb.ellipsoid(a + e, glm::vec3(0.02f), glm::vec3(0.55f, 0.06f, 0.05f), Material::Plain, 12, 8);
                }
                m_leverUp = make(up);
                m_leverDown = make(down);
            }
        }
    m_sign = sign(today);
    // The paper: two racks on the square's pavement.
    m_racks.push_back({{c.x - 32.0f, k, c.y - 33.9f}, 0.0f});
    m_racks.push_back({{c.x + 38.9f, k, c.y + 27.6f}, -1.5707963f});
}

void TownDeeds::sparkBurst(int count)
{
    auto roll = [&](float lo, float hi) {
        m_roll = m_roll * 1664525u + 1013904223u;
        return lo + (hi - lo) * float(m_roll >> 8) / float(0xFFFFFF);
    };
    for (int i = 0; i < count && m_sparks.size() < 160; ++i) {
        Spark s;
        s.at = m_wires + m_signOut * 0.05f;
        s.v = m_signOut * roll(0.4f, 2.6f) + glm::vec3(roll(-1.6f, 1.6f), roll(-0.6f, 2.8f), roll(-1.6f, 1.6f));
        s.whole = s.life = roll(0.5f, 1.6f);
        m_sparks.push_back(s);
    }
    m_arc = 1.0f;
}

bool TownDeeds::update(Simulation& sim, const Date& today, float dt)
{
    m_clock += dt;
    if (!m_springfield)
        return false;
    if (m_grown != stamp(today)) { // past midnight, or somebody has just planted one
        const int was = m_grown;
        if (springfield::daysBetween(springfield::fromStamp(was), today) > 20 || record.trees().size() != m_oaks.size())
            growTrees(sim, today);
        m_grown = stamp(today);
        m_sign = sign(today);
    }
    // The sign: buzzing, dropping out, and every few seconds a shower of sparks.
    m_arc = std::max(m_arc - dt * 7.0f, 0.0f);
    m_glow = m_sign == Sign::Lit ? 1.0f : 0.0f;
    if (m_sign == Sign::Faulty) {
        const uint32_t beat = uint32_t(m_clock * 18.0f), spell = uint32_t(m_clock * 0.7f);
        const bool bad = hashOf(spell, 5ull) % 3u != 0u;
        m_glow = bad && hashOf(beat, 9ull) % 5u < 2u ? 0.0f : 1.0f;
        m_nextBurst -= dt;
        if (m_nextBurst <= 0.0f) {
            m_roll = m_roll * 1664525u + 1013904223u;
            m_nextBurst = 0.7f + 3.8f * float(m_roll >> 16) / 65535.0f;
            sparkBurst(14 + int((m_roll >> 8) & 15u));
            const glm::vec3 ear = sim.player().feet();
            const float d = glm::distance(ear, m_wires);
            if (sound && d < 60.0f)
                sound(DeedSound::Spark, 0.7f / (1.0f + d * d / 60.0f));
        }
    }
    const float floor = sim.world().settings().kerbHeight + 0.01f;
    for (Spark& s : m_sparks) {
        s.v.y -= 9.81f * dt;
        s.v *= std::exp(-0.9f * dt);
        s.at += s.v * dt;
        if (s.at.y < floor && s.v.y < 0.0f) { // they skip along the pavement
            s.at.y = floor;
            s.v = {s.v.x * 0.55f, -s.v.y * 0.38f, s.v.z * 0.55f};
        }
        s.life -= dt;
    }
    std::erase_if(m_sparks, [](const Spark& s) { return s.life <= 0.0f; });

    // Has a landmark come down?
    m_watch -= dt;
    if (m_watch > 0.0f)
        return false;
    m_watch = 1.0f;
    bool fell = false;
    std::vector<destruction::DestructionSystem::Ruin> ruins;
    if (!m_named.empty())
        ruins = sim.destruction().ruins();
    for (const Named& n : m_named) {
        const int already = record.wrecked(n.front);
        if (already != 0 && already <= stamp(today))
            continue;
        float left = 1.0f;
        for (const auto& r : ruins)
            if (r.id == n.seed)
                left = std::min(left, r.standing);
        if (const destruction::Skyscraper* s = sim.skyscrapers().tower(n.seed)) {
            int whole = 0, up = 0;
            for (destruction::TowerCell cell : s->cell) {
                whole += cell != destruction::TowerCell::None;
                up += cell == destruction::TowerCell::Standing;
            }
            if (whole > 0)
                left = std::min(left, float(up) / float(whole));
        }
        if (left < 0.55f && record.wreck(n.front, today)) {
            fell = true;
            m_news = springfield::frontTitle(n.front);
            if (n.front == Front::WalkOver)
                m_sign = Sign::None;
        }
    }
    return fell;
}

DeedAct TownDeeds::offer(const Simulation& sim, const Date& today, std::string& prompt) const
{
    if (!m_springfield)
        return DeedAct::None;
    const glm::vec3 feet = sim.player().feet();
    const glm::vec2 at{feet.x, feet.z};
    auto near = [&](const glm::vec3& p, float reach) { return glm::distance(at, glm::vec2(p.x, p.z)) < reach && std::abs(feet.y - m_bedAt.y) < 2.5f; };
    if (m_sign == Sign::Faulty && near(m_lever, kReach)) {
        prompt = "HOLD T: SHUT OFF THE SPARKING SIGN";
        return DeedAct::SwitchOff;
    }
    for (const Rack& r : m_racks)
        if (near(r.at, 1.5f)) {
            prompt = "HOLD T: TAKE TODAY'S PAPER";
            return DeedAct::TakePaper;
        }
    const int bx = sim.world().blockX(at.x), bz = sim.world().blockZ(at.y);
    if (today.year >= 1970) { // the street's own boxes
        std::vector<StreetProp> props;
        streetPropsForBlock(sim.world(), bx, bz, props);
        for (const StreetProp& p : props)
            if (p.kind == StreetPropKind::Newsboxes && near(p.position, 1.6f) && !streetPropKnocked(p)) {
                prompt = "HOLD T: TAKE TODAY'S PAPER";
                return DeedAct::TakePaper;
            }
    }
    if (!m_seedling) {
        if (m_crateHere && near(m_crateAt, 1.7f)) {
            prompt = "HOLD T: TAKE A RED OAK SEEDLING";
            return DeedAct::TakeSeedling;
        }
        return DeedAct::None;
    }
    // Where it would go: the bed if he's at it, or a step in front of him.
    if (m_bedHere && near(m_bedAt, 2.9f)) {
        if (record.treeNear({m_bedAt.x, m_bedAt.z}, 1.6f, stamp(today) + 1))
            return DeedAct::None;
        prompt = "HOLD T: PLANT THE OAK HERE";
        return DeedAct::Plant;
    }
    const float yaw = sim.player().yaw();
    const glm::vec2 spot = at + glm::vec2(std::sin(yaw), std::cos(yaw)) * 0.8f;
    if (plantable(sim.world(), spot) && !record.treeNear(spot, TownRecord::kTreeGap, stamp(today) + 1)) {
        prompt = "HOLD T: PLANT THE OAK HERE";
        return DeedAct::Plant;
    }
    return DeedAct::None;
}

void TownDeeds::act(DeedAct what, Simulation& sim, const Date& today)
{
    auto say = [&](DeedSound s, float gain) {
        if (sound)
            sound(s, gain);
    };
    const glm::vec3 feet = sim.player().feet();
    switch (what) {
    case DeedAct::SwitchOff:
        if (record.saveShop(today)) {
            sparkBurst(26);
            say(DeedSound::Switch, 0.8f);
            say(DeedSound::Spark, 0.4f);
            m_sign = sign(today);
        }
        break;
    case DeedAct::TakeSeedling:
        m_seedling = true;
        say(DeedSound::Leaves, 0.6f);
        break;
    case DeedAct::Plant: {
        const float yaw = sim.player().yaw();
        glm::vec2 spot = glm::vec2(feet.x, feet.z) + glm::vec2(std::sin(yaw), std::cos(yaw)) * 0.8f;
        if (m_bedHere && glm::distance(glm::vec2(feet.x, feet.z), glm::vec2(m_bedAt.x, m_bedAt.z)) < 2.9f)
            spot = {m_bedAt.x, m_bedAt.z};
        if (record.plant(spot, today)) {
            m_seedling = false;
            say(DeedSound::Dig, 0.8f);
            growTrees(sim, today);
        }
        break;
    }
    case DeedAct::TakePaper: say(DeedSound::Paper, 0.6f); break;
    case DeedAct::None: break;
    }
}

void TownDeeds::draw(const Simulation& sim, const glm::vec3& eye, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const
{
    if (!m_springfield)
        return;
    const glm::vec3 wind = sim.weather().windAt(eye);
    auto put = [&](const std::unique_ptr<redline::Mesh>& mesh, const glm::vec3& at, float yaw = 0.0f) {
        if (!mesh)
            return;
        redline::MeshInstance m;
        m.mesh = mesh.get();
        m.position = at;
        m.rotation = glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
        out.push_back(m);
    };
    for (const Oak& o : m_oaks) {
        const float d = glm::distance(eye, o.foot);
        if (d > 1600.0f)
            continue;
        redline::MeshInstance m;
        m.mesh = o.lod[d < 130.0f ? 0 : d < 380.0f ? 1 : 2].get();
        m.position = o.foot;
        m.params = {wind.x, wind.z, 0.0f, 1024.0f + 2048.0f};
        out.push_back(m);
    }
    if (m_bedHere)
        put(m_bed, m_bedAt);
    if (m_crateHere)
        put(m_crate, m_crateAt);
    for (const Rack& r : m_racks)
        put(m_rack, r.at, r.yaw);
    if (m_seedling && !sim.playerCar()) { // under his arm
        const float yaw = sim.player().yaw();
        const glm::vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)}, right{-fwd.z, 0.0f, fwd.x};
        put(m_seedlingMesh, sim.player().feet() + right * 0.30f + fwd * 0.16f + glm::vec3(0.0f, 1.02f, 0.0f), yaw);
    }
    if (m_sign != Sign::None && glm::distance(eye, m_signAt) < kDrawn) {
        const bool on = m_glow > 0.5f;
        put(on ? m_neonLit : m_neonDark, glm::vec3(0.0f));
        put(m_sign == Sign::Dark && record.shopSaved() != 0 ? m_leverDown : m_leverUp, glm::vec3(0.0f));
        if (on) {
            redline::LocalLight l;
            l.position = m_signAt + m_signOut * 0.2f;
            l.color = glm::vec3(1.0f, 0.62f, 0.16f) * 5.0f;
            l.radius = 11.0f;
            lights.push_back(l);
        }
    }
    if (m_arc > 0.05f) {
        redline::LocalLight l;
        l.position = m_wires + m_signOut * 0.3f;
        l.color = glm::vec3(0.75f, 0.85f, 1.0f) * (26.0f * m_arc);
        l.radius = 12.0f;
        lights.push_back(l);
    }
    for (const Spark& s : m_sparks) {
        const float speed = glm::length(s.v), heat = s.life / s.whole, w = 0.006f + 0.006f * heat;
        redline::MeshInstance m;
        m.mesh = m_spark.get();
        m.position = s.at;
        const glm::vec3 z = speed > 0.05f ? s.v / speed : glm::vec3(0, 1, 0);
        const glm::vec3 x = glm::normalize(glm::cross(std::abs(z.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), z));
        m.rotation = glm::mat3(x * w, glm::cross(z, x) * w, z * (0.012f + speed * 0.018f));
        out.push_back(m);
    }
}

void TownDeeds::save(story::StoryState& flags) const
{
    record.save(flags);
    flags.set("tt.seedling", m_seedling ? 1 : 0);
}

void TownDeeds::restore(const story::StoryState& flags)
{
    record.restore(flags);
    m_seedling = flags.get("tt.seedling") != 0;
}

} // namespace sandbox::timetravel
