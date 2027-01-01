#include "redline/Profiler.h"
#include "DamageView.h"
#include "../DoorCuts.h"
#include "../../OneOffCars.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <unordered_map>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>
#include <optional>

namespace sandbox::softbody {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

// Folds in crushed sheet metal. A real panel buckles in one or two big creases, wandering lines where it gave
// way, with smaller irregular wrinkles round them (the coordinator's round 3 note: the old product of two sine
// waves folded every hood in evenly spaced ridges, like corrugated sheet, and its steep slopes shone like foil).
struct Crease {
    float height;
    glm::vec3 slope;
};
float latticeHash(int x, int y, int z)
{
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return float(h & 0xFFFFFFu) / 16777215.0f;
}
// Value noise, 0..1, with its gradient (one lattice lookup gives both: the creases are bent per vertex, every frame).
float valueNoise(const glm::vec3& p, glm::vec3& grad)
{
    const glm::vec3 f = glm::floor(p), t = p - f, u = t * t * (3.0f - 2.0f * t), du = 6.0f * t * (1.0f - t);
    const int x = int(f.x), y = int(f.y), z = int(f.z);
    const float a = latticeHash(x, y, z), b = latticeHash(x + 1, y, z), c = latticeHash(x, y + 1, z), d = latticeHash(x + 1, y + 1, z);
    const float e = latticeHash(x, y, z + 1), g = latticeHash(x + 1, y, z + 1), h = latticeHash(x, y + 1, z + 1), k = latticeHash(x + 1, y + 1, z + 1);
    const float k1 = b - a, k2 = c - a, k3 = e - a, k4 = a - b - c + d, k5 = a - c - e + h, k6 = a - b - e + g, k7 = -a + b + c - d + e - g - h + k;
    grad = du * glm::vec3(k1 + k4 * u.y + k6 * u.z + k7 * u.y * u.z, k2 + k5 * u.z + k4 * u.x + k7 * u.z * u.x, k3 + k6 * u.x + k5 * u.y + k7 * u.x * u.y);
    return a + k1 * u.x + k2 * u.y + k3 * u.z + k4 * u.x * u.y + k5 * u.y * u.z + k6 * u.z * u.x + k7 * u.x * u.y * u.z;
}
Crease crease(const glm::vec3& p)
{
    // (Warped by a slow wave so the fold lines wander instead of following the noise lattice.)
    const glm::vec3 w(p.x + 0.35f * std::sin(p.y * 1.9f + p.z * 0.7f), p.y + 0.35f * std::sin(p.z * 1.7f + 1.3f),
                      p.z + 0.35f * std::sin(p.x * 1.6f + 2.1f));
    const float cx = 0.35f * std::cos(p.y * 1.9f + p.z * 0.7f), cy = 0.35f * std::cos(p.z * 1.7f + 1.3f), cz = 0.35f * std::cos(p.x * 1.6f + 2.1f);
    glm::vec3 gb, gs, gt;
    const float nb = valueNoise(w * 1.3f, gb), ns = valueNoise(w * 4.7f + 17.0f, gs), nt = valueNoise(p * 11.0f + 5.0f, gt);
    const float r = 2.0f * nb - 1.0f, ridge = 1.0f - std::abs(r); // a crest along each line where the noise crosses half
    const float big = ridge * ridge * ridge;                         // sharp crests, wide flats between: a few creases
    const glm::vec3 gw = gb * (1.3f * 1.6f * 3.0f * ridge * ridge * -2.0f * (r < 0.0f ? -1.0f : 1.0f)) + gs * (4.7f * 0.5f);
    // (Back through the warp: dw/dp.)
    const glm::vec3 g(gw.x + gw.z * 1.6f * cz, gw.y + gw.x * 1.9f * cx, gw.z + gw.x * 0.7f * cx + gw.y * 1.7f * cy);
    return {big * 1.6f - 0.4f + (ns - 0.5f) * 0.5f + (nt - 0.5f) * 0.15f, g + gt * (11.0f * 0.15f)};
}

float noise3(const glm::vec3& p)
{
    return 0.5f + 0.5f * std::sin(p.x * 5.3f + std::sin(p.y * 7.1f) * 2.0f) * std::sin(p.z * 4.7f + std::sin(p.x * 3.3f) * 1.7f);
}

const MeshData& variantOf(const CarModelData& md, int v) { return v == 0 ? md.body : v == 1 ? md.glass : md.bodyFar; }

redline::Bounds boundsOf(const std::vector<Vertex>& vs)
{
    redline::Bounds b;
    for (const Vertex& v : vs)
        b.include(v.position);
    return b;
}

} // namespace

DamageView::DamageView(const std::vector<CarModelData>& models, const CrashSystem& crashes)
    : m_models(models), m_crashes(crashes)
{
    m_split.resize(models.size());
    {
        // The engine bay you see with the hood open or gone, for a car whose own bay isn't at hand (OneOffDetail::bay:
        // not a handed-over car, or further than its full model is held): block, rocker covers, air box, battery,
        // the bay's floor. Nothing near black: a flat black box read as a hole with no shading (the PC check of
        // round 3).
        MeshBuilder mb;
        const glm::vec3 block{0.16f, 0.16f, 0.17f}, alloy{0.55f, 0.56f, 0.58f}, dark{0.07f, 0.07f, 0.075f};
        mb.box({-0.28f, -0.22f, -0.3f}, {0.28f, 0.2f, 0.3f}, block, Material::Metal);
        mb.box({-0.24f, 0.2f, -0.26f}, {-0.04f, 0.28f, 0.26f}, alloy, Material::Metal);
        mb.box({0.04f, 0.2f, -0.26f}, {0.24f, 0.28f, 0.26f}, alloy, Material::Metal);
        mb.box({0.34f, -0.05f, -0.2f}, {0.6f, 0.15f, 0.08f}, dark, Material::Plain);                     // battery
        mb.box({0.35f, 0.15f, -0.19f}, {0.59f, 0.17f, 0.07f}, {0.12f, 0.12f, 0.13f}, Material::Plain);  // its lid
        mb.box({-0.62f, -0.3f, -0.5f}, {0.62f, -0.24f, 0.55f}, dark, Material::Plain);                   // the bay's floor
        mb.cylinder({-0.4f, 0.0f, 0.0f}, 0.09f, 0.32f, alloy, Material::Metal);                          // air box
        m_engine = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // The stand-in's radiator, for a body without a cooling stack of its own: a grey frame round a core of fine
        // rows a few millimetres apart in depth (they catch the light row by row, as a real core's fins do), the
        // fan's round shroud behind.
        MeshBuilder mb;
        const glm::vec3 frame{0.24f, 0.24f, 0.25f}, finA{0.13f, 0.135f, 0.14f}, finB{0.19f, 0.195f, 0.2f};
        mb.box({-0.55f, -0.2f, 0.5f}, {0.55f, -0.17f, 0.55f}, frame, Material::Metal);
        mb.box({-0.55f, 0.25f, 0.5f}, {0.55f, 0.28f, 0.55f}, frame, Material::Metal);
        mb.box({-0.55f, -0.17f, 0.5f}, {-0.51f, 0.25f, 0.55f}, frame, Material::Metal);
        mb.box({0.51f, -0.17f, 0.5f}, {0.55f, 0.25f, 0.55f}, frame, Material::Metal);
        constexpr int kRows = 14;
        for (int k = 0; k < kRows; ++k) {
            const float y0 = -0.17f + 0.42f * float(k) / float(kRows), y1 = -0.17f + 0.42f * float(k + 1) / float(kRows);
            const float front = 0.536f + (k % 2 ? 0.004f : 0.0f);
            mb.box({-0.51f, y0, 0.505f}, {0.51f, y1 - 0.004f, front}, k % 2 ? finA : finB, Material::Metal);
        }
        {
            MeshBuilder fan; // (an upright cylinder, turned to face forward)
            fan.cylinder({0.0f, 0.0f, 0.0f}, 0.19f, 0.03f, {0.06f, 0.06f, 0.065f}, Material::Plain);
            mb.append(fan.data(), glm::mat3_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f))), {0.0f, 0.04f, 0.47f});
        }
        m_radiator = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0, 0, 0}, {0.5f, 0.42f, 0.5f}, {0.95f, 0.96f, 0.97f}, Material::Plain, 10, 7);
        m_steam = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0, 0, 0}, {0.5f, 0.42f, 0.5f}, {0.11f, 0.11f, 0.115f}, Material::Plain, 10, 7);
        m_smoke = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A fuel puddle: a thin dark film with a sheen, spread out in uneven lobes the way a spill runs (one round
        // disc read as a flat black plate on the floor), thinner and duller toward its edges.
        MeshBuilder mb;
        mb.ellipsoid({0, 0, 0}, {0.3f, 0.006f, 0.27f}, {0.016f, 0.015f, 0.018f}, Material::Metal, 16, 3);
        const glm::vec4 lobes[] = {{0.22f, 0.05f, 0.2f, 0.16f}, {-0.2f, 0.12f, 0.17f, 0.12f}, {0.05f, -0.24f, 0.15f, 0.18f},
                                   {-0.1f, -0.15f, 0.12f, 0.09f}, {0.3f, -0.12f, 0.08f, 0.07f}, {-0.3f, -0.02f, 0.1f, 0.13f}};
        for (const glm::vec4& l : lobes)
            mb.ellipsoid({l.x, -0.001f, l.y}, {l.z, 0.004f, l.w}, {0.03f, 0.028f, 0.03f}, Material::Metal, 12, 3);
        m_puddle = std::make_unique<redline::Mesh>(mb.data());
    }
    // Glass and bits: each a unit-sized piece the instance scales to the shard's size.
    {
        // A broken shard: an irregular four-sided slab, thin.
        auto slab = [](MeshBuilder& mb, const glm::vec3& col, Material m, float thick, const glm::vec3& at, float turn, float tilt) {
            const glm::vec2 c[4] = {{-0.5f, -0.28f}, {0.34f, -0.42f}, {0.46f, 0.3f}, {-0.22f, 0.44f}};
            const glm::mat3 r = glm::mat3_cast(glm::angleAxis(turn, glm::vec3(0, 1, 0)) * glm::angleAxis(tilt, glm::vec3(1, 0, 0)));
            glm::vec3 top[4], bot[4];
            for (int i = 0; i < 4; ++i) {
                top[i] = at + r * glm::vec3(c[i].x, thick * 0.5f, c[i].y);
                bot[i] = at + r * glm::vec3(c[i].x, -thick * 0.5f, c[i].y);
            }
            mb.quad(top[0], top[3], top[2], top[1], col, m);
            mb.quad(bot[0], bot[1], bot[2], bot[3], col, m);
            for (int i = 0; i < 4; ++i) {
                const int j = (i + 1) % 4;
                mb.quad(bot[i], top[i], top[j], bot[j], col, m);
            }
        };
        const glm::vec3 glass(0.52f, 0.66f, 0.6f);
        for (size_t k = 0; k < size_t(ShardKind::Count); ++k) {
            MeshBuilder mb;
            switch (ShardKind(k)) {
            case ShardKind::Glass:
                // Tempered glass: a clump of ~1 cm pebbles (the instance's size is the clump's).
                for (int i = 0; i < 6; ++i) {
                    const glm::vec3 at(0.32f * std::cos(float(i) * 2.4f), 0.0f, 0.32f * std::sin(float(i) * 2.4f));
                    const float e = 0.13f + 0.04f * float(i % 3);
                    mb.box(at - glm::vec3(e, e * 0.7f, e), at + glm::vec3(e, e * 0.7f, e), glass, Material::CarGlass, false);
                }
                break;
            case ShardKind::HeadLens: slab(mb, glm::vec3(0.78f, 0.8f, 0.82f), Material::CarGlass, 0.06f, glm::vec3(0.0f), 0.0f, 0.0f); break;
            case ShardKind::TailLens: slab(mb, glm::vec3(0.55f, 0.03f, 0.02f), Material::Plain, 0.06f, glm::vec3(0.0f), 0.0f, 0.0f); break;
            case ShardKind::Amber: slab(mb, glm::vec3(0.78f, 0.34f, 0.02f), Material::Plain, 0.06f, glm::vec3(0.0f), 0.0f, 0.0f); break;
            case ShardKind::Plastic:
                // Black grille and bumper plastic: a bent piece of slats.
                slab(mb, glm::vec3(0.03f), Material::Plain, 0.1f, glm::vec3(0.0f), 0.0f, 0.0f);
                slab(mb, glm::vec3(0.03f), Material::Plain, 0.1f, glm::vec3(0.3f, 0.1f, 0.1f), 0.5f, 0.6f);
                break;
            case ShardKind::Paint: slab(mb, glm::vec3(1.0f), Material::Paint, 0.04f, glm::vec3(0.0f), 0.0f, 0.0f); break;
            case ShardKind::Metal:
                slab(mb, glm::vec3(0.62f), Material::Metal, 0.05f, glm::vec3(0.0f), 0.0f, 0.0f);
                slab(mb, glm::vec3(0.62f), Material::Metal, 0.05f, glm::vec3(0.35f, 0.15f, 0.0f), 0.2f, 0.9f);
                break;
            default: break;
            }
            m_shardMesh[k] = std::make_unique<redline::Mesh>(mb.data());
        }
    }
    m_splitLocks = std::make_unique<std::mutex[]>(models.size());
    m_bending = std::make_unique<std::atomic<int>[]>(models.size());
    for (size_t m = 0; m < models.size(); ++m)
        m_bending[m] = 0;
    m_prewarm = std::thread([this] {
        for (size_t m = 0; m < m_split.size(); ++m)
            for (int v : {0, 2, 1}) {
                if (m_stopPrewarm)
                    return;
                // (A model read on demand is cut on the main thread at its first crash, once its mesh is in:
                // CarPacks fills it in there, so this thread mustn't read it.)
                if (!m_models[m].lazyPack)
                    build(int(m), v, false); // one thread: the worker pool belongs to the main thread
            }
    });
}

DamageView::~DamageView()
{
    m_stopPrewarm = true;
    if (m_prewarm.joinable())
        m_prewarm.join();
    // (Bends still being worked out read the pieces and structures this view and the crash system hold.)
    for (auto& [id, cm] : m_cars)
        for (BendJob& job : cm.jobs)
            if (job.done.valid())
                job.done.wait();
    for (BendJob& job : m_orphans)
        if (job.done.valid())
            job.done.wait();
}

namespace {

struct Islands {
    std::vector<uint32_t> parent;
    uint32_t find(uint32_t i)
    {
        while (parent[i] != i)
            i = parent[i] = parent[parent[i]];
        return i;
    }
    void join(uint32_t a, uint32_t b)
    {
        a = find(a);
        b = find(b);
        if (a != b)
            parent[std::max(a, b)] = std::min(a, b);
    }
};

// Where a part's panel is, along the car (and to which side), with a little room: a bit of mesh lying
// wholly inside it may go with it.
bool insideZone(const PartDef& p, const glm::vec3& lo, const glm::vec3& hi)
{
    constexpr float kRoom = 0.05f;
    switch (p.kind) {
    case PartKind::BumperFront:
        return lo.z > p.zMin - kRoom;
    case PartKind::BumperRear:
        return hi.z < p.zMax + kRoom;
    case PartKind::DoorFrontLeft:
    case PartKind::DoorFrontRight:
    case PartKind::DoorRearLeft:
    case PartKind::DoorRearRight:
        if ((p.side > 0 ? lo.x : -hi.x) < 0.2f)
            return false;
        [[fallthrough]];
    default:
        return lo.z > p.zMin - kRoom && hi.z < p.zMax + kRoom;
    }
}


// Splits every edge longer than `longest` (m) at its middle, over and over until none is, sharing each middle between
// the two triangles on that edge so no crack opens. Shape and shading as built stay exactly the same (each new corner
// is what the shaders blended there), but a dent now bends only the skin near it: a handed-over car's light body has
// triangles 2-3 m long, and one corner of such a triangle in the dent drew its turned normal and scraped paint all
// the way down the side (vvslov's 12-26 PC run: a front corner hit, the whole side wavy like liquid chrome).
constexpr float kLongestEdge = 0.25f; // (m) a dent's reach is ~0.3-0.6 m: its shading stays within a hand's width of it

void splitLongEdges(MeshData& d, float longest)
{
    const float limit2 = longest * longest;
    auto isLong = [&](uint32_t a, uint32_t b) {
        const glm::vec3 e = d.vertices[a].position - d.vertices[b].position;
        return glm::dot(e, e) > limit2;
    };
    for (int pass = 0; pass < 4; ++pass) { // (at most 16 times shorter: a trailer's 13 m side stays under a metre)
        // (Most of a built-in car's skin is already fine: a quick look first, and nothing more if none is long.)
        size_t longOnes = 0;
        for (size_t t = 0; t + 2 < d.indices.size(); t += 3)
            longOnes += size_t(isLong(d.indices[t], d.indices[t + 1])) + size_t(isLong(d.indices[t + 1], d.indices[t + 2])) +
                        size_t(isLong(d.indices[t + 2], d.indices[t]));
        if (longOnes == 0)
            break;
        std::unordered_map<uint64_t, uint32_t> middle;
        middle.reserve(longOnes);
        d.vertices.reserve(d.vertices.size() + longOnes);
        auto mid = [&](uint32_t a, uint32_t b) {
            const uint64_t key = (uint64_t(std::min(a, b)) << 32) | std::max(a, b);
            const auto it = middle.find(key);
            if (it != middle.end())
                return it->second;
            const Vertex& va = d.vertices[a];
            const Vertex& vb = d.vertices[b];
            Vertex m = va;
            m.position = (va.position + vb.position) * 0.5f;
            const glm::vec3 n = va.normal + vb.normal;
            m.normal = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : va.normal;
            m.color = (va.color + vb.color) * 0.5f;
            if (std::floor(va.material) == std::floor(vb.material))
                m.material = (va.material + vb.material) * 0.5f;
            m.uv = (va.uv + vb.uv) * 0.5f;
            const uint32_t at = uint32_t(d.vertices.size());
            d.vertices.push_back(m);
            middle.emplace(key, at);
            return at;
        };
        std::vector<uint32_t> out;
        out.reserve(d.indices.size());
        bool any = false;
        for (size_t t = 0; t + 2 < d.indices.size(); t += 3) {
            const uint32_t v[3] = {d.indices[t], d.indices[t + 1], d.indices[t + 2]};
            const bool cut[3] = {isLong(v[0], v[1]), isLong(v[1], v[2]), isLong(v[2], v[0])};
            const int n = int(cut[0]) + int(cut[1]) + int(cut[2]);
            if (n == 0) {
                out.insert(out.end(), v, v + 3);
                continue;
            }
            any = true;
            if (n == 3) {
                const uint32_t m01 = mid(v[0], v[1]), m12 = mid(v[1], v[2]), m20 = mid(v[2], v[0]);
                out.insert(out.end(), {v[0], m01, m20, m01, v[1], m12, m20, m12, v[2], m01, m12, m20});
                continue;
            }
            // Turned so the first cut edge runs from r[0] to r[1].
            int k = cut[0] ? 0 : cut[1] ? 1 : 2;
            if (n == 2 && k == 0 && cut[2])
                k = 2; // (edges 2 and 0 cut: start at edge 2 so the second cut is the next edge round)
            const uint32_t r[3] = {v[k], v[(k + 1) % 3], v[(k + 2) % 3]};
            const uint32_t ma = mid(r[0], r[1]);
            if (n == 1) {
                out.insert(out.end(), {r[0], ma, r[2], ma, r[1], r[2]});
            } else { // edges r0-r1 and r1-r2 cut
                const uint32_t mb = mid(r[1], r[2]);
                out.insert(out.end(), {ma, r[1], mb, r[0], ma, mb, r[0], mb, r[2]});
            }
        }
        d.indices.swap(out);
        if (!any)
            break;
    }
}

} // namespace

std::vector<int> pieceOfTriangles(const CarStructure& st, const CarShape& shape, const MeshData& src, bool glass, PieceStats* stats)
{
    const size_t triangles = src.indices.size() / 3;
    std::vector<int> pieceOf(triangles, -1);
    std::vector<float> area(triangles, 0.0f);
    // The body's outer skin at each end, on a 5 cm grid: how far forward (or back) anything reaches at each
    // height and width, and how far out at each height and length. A bumper takes only its skin and what lies
    // just behind it: a handed-over car's radiator, condenser and fans sit behind the grille facing forward like
    // the bumper's face, and went with the bumper when it came off (the black box the engine bay stand-in then
    // showed through the hole: the PC check of round 3).
    constexpr float kCell = 0.05f;
    struct Profile {
        float lo0, lo1;
        int n0 = 0, n1 = 0;
        std::vector<float> reach;
        float* at(float a, float b)
        {
            const int i = int((a - lo0) / kCell), j = int((b - lo1) / kCell);
            return i < 0 || j < 0 || i >= n0 || j >= n1 ? nullptr : &reach[size_t(i) * size_t(n1) + size_t(j)];
        }
    };
    const redline::Bounds sb = boundsOf(src.vertices);
    const glm::vec3 blo = sb.min + src.origin, bhi = sb.max + src.origin;
    auto makeProfile = [&](float lo0, float hi0, float lo1, float hi1) {
        Profile p;
        p.lo0 = lo0;
        p.lo1 = lo1;
        p.n0 = std::max(1, int((hi0 - lo0) / kCell) + 1);
        p.n1 = std::max(1, int((hi1 - lo1) / kCell) + 1);
        p.reach.assign(size_t(p.n0) * size_t(p.n1), -1e9f);
        return p;
    };
    Profile front = makeProfile(blo.x, bhi.x, blo.y, bhi.y), back = front, side = makeProfile(blo.y, bhi.y, blo.z, bhi.z);
    const bool profiles = !glass && src.vertices.size() > 0 && glm::all(glm::lessThan(blo, bhi));
    if (profiles)
        for (const Vertex& v : src.vertices) {
            const glm::vec3 q = v.position + src.origin;
            if (float* f = front.at(q.x, q.y))
                *f = std::max(*f, q.z);
            if (float* r = back.at(q.x, q.y))
                *r = std::max(*r, -q.z);
            if (float* w = side.at(q.y, q.z))
                *w = std::max(*w, std::abs(q.x));
        }
    auto nearSkin = [&](const glm::vec3& q, bool frontEnd) {
        constexpr float kBehind = 0.09f; // the fascia, its grille and the lamps' backs: not the cooling stack
        // (Checked over the cell and its neighbours: a grille's bars are thin.)
        float endReach = -1e9f, sideReach = -1e9f;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                if (float* e = (frontEnd ? front : back).at(q.x + float(dx) * kCell, q.y + float(dy) * kCell))
                    endReach = std::max(endReach, *e);
                if (float* w = side.at(q.y + float(dx) * kCell, q.z + float(dy) * kCell))
                    sideReach = std::max(sideReach, *w);
            }
        return (frontEnd ? q.z : -q.z) > endReach - kBehind || std::abs(q.x) > sideReach - kBehind;
    };
    for (size_t t = 0; t < triangles; ++t) {
        const size_t i = t * 3;
        const Vertex& a = src.vertices[src.indices[i]];
        const Vertex& b = src.vertices[src.indices[i + 1]];
        const Vertex& c = src.vertices[src.indices[i + 2]];
        const glm::vec3 centre = (a.position + b.position + c.position) / 3.0f + src.origin;
        glm::vec3 n = a.normal + b.normal + c.normal;
        n = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0, 1, 0);
        area[t] = 0.5f * glm::length(glm::cross(b.position - a.position, c.position - a.position));
        int part = st.partOf(shape, centre, n, glass);
        if (part >= 0 && profiles) {
            const PartKind kind = st.parts[size_t(part)].kind;
            if ((kind == PartKind::BumperFront || kind == PartKind::BumperRear) && !nearSkin(centre, kind == PartKind::BumperFront))
                part = -1; // (behind the bumper: the body's, the radiator and its kin)
        }
        if (part >= 0) {
            // A door takes only triangles wholly inside its span: a long sliver of the sill whose
            // middle happens to fall in it would swing out with the door like a blade.
            const PartDef& def = st.parts[size_t(part)];
            if (def.side != 0)
                for (const Vertex* v : {&a, &b, &c}) {
                    const float z = v->position.z + src.origin.z;
                    if (z < def.zMin - 0.01f || z > def.zMax + 0.01f) {
                        part = -1;
                        break;
                    }
                }
        }
        pieceOf[t] = part;
    }
    if (st.parts.empty() || triangles == 0)
        return pieceOf;

    // The separate bits of mesh: triangles that share a corner (by position: the mesh splits its vertices
    // at hard edges, which would cut a trim strip into its faces). Kept cheap (a flat hash, then arrays): it
    // runs for every model at start-up, on one thread beside the game.
    const size_t nv = src.vertices.size();
    size_t cap = 16;
    while (cap < nv * 2)
        cap <<= 1;
    std::vector<uint64_t> slotKey(cap, ~0ull);
    std::vector<uint32_t> slotSpot(cap);
    std::vector<uint32_t> spot(nv);
    uint32_t spots = 0;
    for (size_t v = 0; v < nv; ++v) {
        const glm::vec3 q = glm::round(src.vertices[v].position * 2000.0f); // 0.5 mm
        const uint64_t k = (uint64_t(uint32_t(int32_t(q.x)) & 0x1fffffu) << 42) | (uint64_t(uint32_t(int32_t(q.y)) & 0x1fffffu) << 21) |
                           uint64_t(uint32_t(int32_t(q.z)) & 0x1fffffu);
        size_t h = size_t((k * 0x9E3779B97F4A7C15ull) >> 20) & (cap - 1);
        while (slotKey[h] != ~0ull && slotKey[h] != k)
            h = (h + 1) & (cap - 1);
        if (slotKey[h] == ~0ull) {
            slotKey[h] = k;
            slotSpot[h] = spots++;
        }
        spot[v] = slotSpot[h];
    }
    Islands is;
    is.parent.resize(spots);
    for (uint32_t i = 0; i < spots; ++i)
        is.parent[i] = i;
    for (size_t i = 0; i + 2 < src.indices.size(); i += 3) {
        is.join(spot[src.indices[i]], spot[src.indices[i + 1]]);
        is.join(spot[src.indices[i]], spot[src.indices[i + 2]]);
    }
    // Which bits are cut between pieces.
    std::vector<uint32_t> bitOf(triangles);
    std::vector<int> firstPiece(spots, -2);
    std::vector<int> slot(spots, -1); // a mixed bit's place in `mixed`
    for (size_t t = 0; t < triangles; ++t) {
        const uint32_t r = is.find(spot[src.indices[t * 3]]);
        bitOf[t] = r;
        if (firstPiece[r] == -2)
            firstPiece[r] = pieceOf[t];
        else if (firstPiece[r] != pieceOf[t])
            slot[r] = 0;
    }
    const size_t pieces = st.parts.size() + 1;
    struct Mixed {
        glm::vec3 lo{1e9f}, hi{-1e9f};
        float total = 0.0f;
    };
    std::vector<Mixed> mixed;
    std::vector<float> share; // pieces per mixed bit
    for (uint32_t r = 0; r < spots; ++r)
        if (slot[r] == 0) {
            slot[r] = int(mixed.size());
            mixed.emplace_back();
        }
    if (mixed.empty())
        return pieceOf;
    share.assign(mixed.size() * pieces, 0.0f);
    for (size_t t = 0; t < triangles; ++t) {
        const int m = slot[bitOf[t]];
        if (m < 0)
            continue;
        Mixed& bit = mixed[size_t(m)];
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 p = src.vertices[src.indices[t * 3 + size_t(k)]].position + src.origin;
            bit.lo = glm::min(bit.lo, p);
            bit.hi = glm::max(bit.hi, p);
        }
        share[size_t(m) * pieces + size_t(pieceOf[t] + 1)] += area[t] + 1e-9f;
        bit.total += area[t] + 1e-9f;
    }
    constexpr float kSmall = 0.6f; // m across: trim, hinges, handles, mirrors, badges, lamps
    constexpr float kMost = 0.6f;  // a big bit goes whole to a part holding this much of it, inside its zone
    std::vector<int> wholeTo(mixed.size(), -2);
    for (size_t m = 0; m < mixed.size(); ++m) {
        const float* sh = &share[m * pieces];
        size_t best = 0;
        for (size_t p = 1; p < pieces; ++p)
            if (sh[p] > sh[best])
                best = p;
        const Mixed& bit = mixed[m];
        if (glm::length(bit.hi - bit.lo) < kSmall ||
            (best > 0 && sh[best] >= kMost * bit.total && insideZone(st.parts[best - 1], bit.lo, bit.hi))) {
            wholeTo[m] = int(best) - 1;
            if (stats)
                ++stats->bitsMadeWhole;
        }
    }
    for (size_t t = 0; t < triangles; ++t) {
        const int m = slot[bitOf[t]];
        if (m >= 0 && wholeTo[size_t(m)] != -2 && pieceOf[t] != wholeTo[size_t(m)]) {
            pieceOf[t] = wholeTo[size_t(m)];
            if (stats)
                ++stats->trianglesMoved;
        }
    }
    return pieceOf;
}

// How much of a model's own engine bay its body mesh has: the points of anything that isn't paint or glass in the
// space the engine takes up (between the wheel arches, from the engine's back to the radiator, round the engine's
// height). A handed-over car's bay (block, intake, battery, radiator) is hundreds or thousands of them; a body
// without one has a few inner-fender points at most.
static size_t bayPoints(const CarStructure& st, const MeshData& body, bool engineOnly = false)
{
    const glm::vec3 f = st.lattice.nodes[st.engineFront].rest, b = st.lattice.nodes[st.engineBack].rest;
    const float zLo = std::min(f.z, b.z) - 0.15f, zHi = std::max(f.z, b.z) + (engineOnly ? 0.05f : st.radiatorGap + 0.05f);
    const float yLo = std::min(f.y, b.y) - 0.3f, yHi = std::max(f.y, b.y) + 0.32f;
    size_t n = 0;
    for (const Vertex& v : body.vertices) {
        const glm::vec3 p = v.position + body.origin;
        const auto m = Material(int(v.material + 0.5f));
        if (m == Material::Paint || m == Material::CarGlass || m == Material::Lamp)
            continue;
        if (std::abs(p.x) < 0.42f && p.y > yLo && p.y < yHi && p.z > zLo && p.z < zHi)
            ++n;
    }
    return n;
}

bool DamageView::hasOwnCooling(int model)
{
    if (model < 0 || size_t(model) >= m_split.size())
        return false;
    if (m_ownCooling.size() != m_split.size())
        m_ownCooling.assign(m_split.size(), -1);
    int8_t& known = m_ownCooling[size_t(model)];
    if (known < 0) {
        // The light body's points in front of the engine, up to the radiator (its cooling stack), against those
        // round the engine itself: a few hundred is a radiator, condenser and fans of its own.
        const CarStructure& st = m_crashes.structure(model);
        const MeshData& body = variantOf(m_models[size_t(model)], 0);
        if (body.empty())
            return false; // (its light body isn't read yet: asked again later)
        known = bayPoints(st, body) > bayPoints(st, body, true) + 300 ? 1 : 0;
    }
    return known == 1;
}

void DamageView::build(int model, int variant, bool parallel)
{
    std::lock_guard<std::mutex> guard(m_splitLocks[size_t(model)]);
    Split& split = m_split[size_t(model)];
    const CarModelData& md = m_models[size_t(model)];
    // Cut again when the model's light copy has changed since (a supercar's read in, CarPacks.h), unless it has
    // only been let go: the pieces cut from it still stand for the car.
    const std::shared_ptr<const DoorCut> doors = doorsFor(model, variant);
    const int gen = doors ? doors->generation : 0;
    if (split.built[variant] && ((split.version[variant] == md.packVersion && split.doorGen[variant] == gen) || variantOf(md, variant).empty()))
        return;
    if (split.built[variant] && m_bending[size_t(model)] > 0)
        return; // (a bend is being worked out from its pieces: cut again later, by cutReady)
    std::optional<redline::profile::Scope> scope; // the profiler is main-thread only
    if (parallel)
        scope.emplace("car damage: split");
    // The near body is cut fine from the start (its long triangles split, splitLongEdges): cut coarse and split
    // only at the first hit, a crashed car showed its coarse cut for the second or so the fine one took in the
    // background, and in that second the side went wavy and dark like liquid chrome (the PC check of round 3:
    // 0.5 s after the hit, a white car dark grey all over). About half a megabyte a model.
    cutInto(split, m_crashes.structure(model), md.shape, variantOf(md, variant), variant, parallel, variant == 0, doors.get());
    split.built[variant] = true; // (only once it's all cut)
    split.version[variant] = md.packVersion;
    split.doorGen[variant] = gen;
    split.stamp[variant] = ++m_stamps;
    if (variant == 0)
        split.fine = true;
}

size_t cutTriangleCount(const MeshData& body)
{
    MeshData d;
    d.vertices = body.vertices;
    d.indices = body.indices;
    splitLongEdges(d, kLongestEdge);
    return d.indices.size() / 3;
}

std::shared_ptr<const DoorCut> DamageView::doorsFor(int model, int variant) const
{
    const CarModelData& md = m_models[size_t(model)];
    std::shared_ptr<const DoorCut> cut = doorCutWanted(md) ? doorCut(model) : nullptr;
    if (cut && (cut->packVersion != md.packVersion || cut->panel[size_t(variant)].size() * 3 != variantOf(md, variant).indices.size()))
        cut.reset(); // (matched against another light copy: the generic panels until it is matched again)
    return cut;
}

void DamageView::cutInto(Split& split, const CarStructure& st, const CarShape& shape, const MeshData& src, int variant, bool parallel,
                         bool fine, const DoorCut* doors)
{
    const bool glass = variant == 1;
    if (split.shell.size() < 3)
        split.shell.resize(3);
    if (split.parts.size() != st.parts.size())
        split.parts.assign(st.parts.size(), std::vector<Piece>(3));

    // Sort every triangle into the shell or a part.
    const size_t pieces = st.parts.size() + 1;
    std::vector<std::vector<uint32_t>> tris(pieces);
    {
        std::vector<int> pieceOf = pieceOfTriangles(st, shape, src, glass);
        if (doors) {
            // A handed-over car: its doors, hood and trunk take exactly the triangles of its real ones (DoorCuts.h),
            // nothing of the fender, sill or seats around them.
            int partOfKind[8];
            std::fill(std::begin(partOfKind), std::end(partOfKind), -1);
            for (size_t p = 0; p < st.parts.size(); ++p)
                if (size_t(st.parts[p].kind) < 8)
                    partOfKind[size_t(st.parts[p].kind)] = int(p);
            const std::vector<int8_t>& panel = doors->panel[size_t(variant)];
            for (size_t t = 0; t < pieceOf.size() && t < panel.size(); ++t) {
                const int was = pieceOf[t];
                const bool wasPanel = was >= 0 && st.parts[size_t(was)].kind <= PartKind::DoorRearRight;
                if (panel[t] >= 0 && doors->part[size_t(panel[t])] >= 0)
                    pieceOf[t] = partOfKind[size_t(panel[t])];
                else if (wasPanel && doors->part[size_t(st.parts[size_t(was)].kind)] >= 0)
                    pieceOf[t] = -1;
            }
        }
        for (size_t t = 0; t < pieceOf.size(); ++t)
            tris[size_t(pieceOf[t] + 1)].push_back(uint32_t(t * 3));
    }
    std::vector<int32_t> remap(src.vertices.size(), -1);
    for (size_t p = 0; p < pieces; ++p) {
        Piece& piece = p == 0 ? split.shell[size_t(variant)] : split.parts[p - 1][size_t(variant)];
        piece.glass = glass;
        MeshData& d = piece.data;
        d = MeshData{}; // (cut again from a model's new mesh: none of the old pieces stay)
        d.origin = src.origin;
        std::fill(remap.begin(), remap.end(), -1);
        for (uint32_t t : tris[p])
            for (int k = 0; k < 3; ++k) {
                const uint32_t o = src.indices[t + uint32_t(k)];
                if (remap[o] < 0) {
                    remap[o] = int32_t(d.vertices.size());
                    d.vertices.push_back(src.vertices[o]);
                }
                d.indices.push_back(uint32_t(remap[o]));
            }
        if (variant == 0 && fine)
            splitLongEdges(d, kLongestEdge); // (the near body: the far one is only seen from 60 m on)
        d.bounds = boundsOf(d.vertices);
        const std::vector<uint16_t>& candidates = p == 0 ? st.skinBody : st.parts[p - 1].nodes;
        piece.skin.resize(d.vertices.size());
        auto bindRange = [&](size_t b, size_t e) {
            for (size_t i = b; i < e; ++i)
                piece.skin[i] = bindPoint(st.lattice.nodes, candidates, d.vertices[i].position + d.origin);
        };
        if (parallel)
            WorkerPool::shared().parallelFor(d.vertices.size(), 4096, bindRange);
        else
            bindRange(0, d.vertices.size());
    }
}

bool DamageView::cutReady(int model, int variant, bool fine, bool recut)
{
    Split& split = m_split[size_t(model)];
    const CarModelData& md = m_models[size_t(model)];
    const MeshData& src = variantOf(md, variant);
    fine = fine && variant == 0;
    // A handed-over car's real panels matched since it was cut (DoorCuts.h): cut again in the background, the
    // older cut standing meanwhile (recut true: the car's own draws; a wreck is bent over from the new pieces).
    const std::shared_ptr<const DoorCut> doors = doorsFor(model, variant);
    const int gen = doors ? doors->generation : 0;
    bool older = false; // an older cut of it stands meanwhile (its pack or doors changed since, or it isn't split fine yet)
    {
        std::unique_lock<std::mutex> lock(m_splitLocks[size_t(model)], std::try_to_lock);
        if (!lock.owns_lock())
            return false; // the start-up thread is cutting this one right now: drawn as it was a moment longer
        const bool packOk = split.built[variant] && (split.version[variant] == md.packVersion || src.empty());
        const bool doorsOk = split.doorGen[variant] == gen || src.empty();
        if (packOk && (!fine || split.fine || src.empty()) && (doorsOk || !recut))
            return true;
        older = split.built[variant]; // (the coarse cut, or the last pack's, is drawn meanwhile)
    }
    // Not cut yet: on a thread of its own, from a copy of its mesh, so the hit doesn't stall the frame. A
    // handed-over car's pack is read on demand (vvslov's 12-26 drive log: 66-123 ms "split" on the main thread
    // at each new model's first hit), and a built-in one the start-up thread hasn't reached yet would otherwise
    // be cut here (a blast among eight cars in a fresh game: 470 ms in one frame, as in vvslov's dev room).
    Cut& job = m_cuts[size_t(model) * 3 + size_t(variant)];
    if (job.result.valid() && job.result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::unique_lock<std::mutex> lock(m_splitLocks[size_t(model)], std::try_to_lock);
        if (!lock.owns_lock())
            return older;
        if (m_bending[size_t(model)] > 0)
            return older; // (a bend is being worked out from the pieces that stand: put the new ones in after)
        const bool jobFine = job.fine;
        Split fresh = job.result.get();
        if (split.built[variant] && split.version[variant] == job.version && split.doorGen[variant] == job.doorGen &&
            (split.fine || !jobFine || variant != 0))
            return true; // (the start-up thread got there first; a fine cut is asked for again next time)
        if (split.shell.size() < 3)
            split.shell.resize(3);
        if (split.parts.size() != fresh.parts.size())
            split.parts.assign(fresh.parts.size(), std::vector<Piece>(3));
        split.shell[size_t(variant)] = std::move(fresh.shell[size_t(variant)]);
        for (size_t p = 0; p < fresh.parts.size(); ++p)
            split.parts[p][size_t(variant)] = std::move(fresh.parts[p][size_t(variant)]);
        split.built[variant] = true;
        split.version[variant] = job.version;
        split.doorGen[variant] = job.doorGen;
        split.stamp[variant] = ++m_stamps;
        if (variant == 0)
            split.fine = jobFine;
        return true; // (if the pack changed again meanwhile, the next call cuts again)
    }
    if (!job.result.valid() && !src.empty()) {
        job.version = md.packVersion;
        job.fine = variant == 0; // (always: see build)
        job.doorGen = gen;
        const CarStructure* st = &m_crashes.structure(model);
        job.result = std::async(std::launch::async, [st, shape = md.shape, mesh = src, variant, f = job.fine, doors]() {
            // One cut at a time: a blast among eight cars asks for eight at once, and eight threads cutting on a
            // four-core machine starved the frame (the blast-among-eight check: 80 ms frames while they ran).
            static std::mutex oneAtATime;
            std::lock_guard<std::mutex> turn(oneAtATime);
            Split out;
            cutInto(out, *st, shape, mesh, variant, false, f, doors.get()); // (the worker pool belongs to the main thread)
            return out;
        });
    }
    return older;
}

void DamageView::finishCuts()
{
    for (int tries = 0; tries < 20000; ++tries) { // (a few seconds at most: the start-up thread lets go of a model once it's cut)
        bool pending = false;
        for (auto& [key, job] : m_cuts)
            if (job.result.valid()) {
                job.result.wait();
                // (Taken whatever it was cut for: fine, or a door recut that was asked for.)
                pending |= !cutReady(int(key / 3), int(key % 3), job.fine, true);
            }
        if (!pending)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (auto& [id, cm] : m_cars)
        for (BendJob& job : cm.jobs)
            if (job.done.valid())
                job.done.wait();
}

void DamageView::bendPiece(const Piece& piece, const CarStructure& st, const DamageSnapshot& snap,
                           const std::vector<Dent>& dents, int part, Bent& out, bool* shatteredOut, const Changes* changes)
{
    size_t redone = 0;
    bendVertices(piece, st, snap, dents, part, out.vertices, out.mesh != nullptr, changes, true, shatteredOut, &redone);
    m_lastBendRedone += redone;
    m_lastBendVertices += piece.data.vertices.size();
    putIn(piece, out, redone > 0);
}

void DamageView::bendVertices(const Piece& piece, const CarStructure& st, const DamageSnapshot& snap, const std::vector<Dent>& dents,
                              int part, std::vector<Vertex>& vertices, bool keep, const Changes* changes, bool parallel,
                              bool* shatteredOut, size_t* redoneOut)
{
    const MeshData& src = piece.data;
    // Only what changed since the last bend, when there is a last bend of this same piece to keep.
    const bool partSwung = changes && part >= 0 && size_t(part) < changes->parts.size() && changes->parts[size_t(part)];
    const Changes* only = changes && !changes->all && !partSwung && vertices.size() == src.vertices.size() && keep ? changes : nullptr;
    vertices.resize(src.vertices.size());
    glm::mat3 rt(1.0f);
    glm::vec3 t(0.0f);
    if (part >= 0) {
        rt = glm::transpose(snap.partRot[size_t(part)]);
        t = snap.partPos[size_t(part)];
    }
    std::atomic<bool> shattered{false};
    std::atomic<size_t> redoneAll{0};
    auto range = [&](size_t b, size_t e) {
        bool broke = false;
        size_t redone = 0;
        for (size_t i = b; i < e; ++i) {
            if (only) {
                const SkinWeights& sw = piece.skin[i];
                bool redo = false;
                for (int k = 0; k < 4 && !redo; ++k)
                    redo = sw.weight[size_t(k)] > 0.0f && only->nodes[sw.node[size_t(k)]];
                if (!redo && !only->dents.empty()) {
                    const glm::vec3 at = src.vertices[i].position + src.origin;
                    for (const Dent& d : only->dents)
                        if (glm::length(at - d.point) < std::max(d.radius, d.shatter) + 0.01f) {
                            redo = true;
                            break;
                        }
                }
                if (!redo)
                    continue; // as bent last time
            }
            ++redone;
            Vertex v = src.vertices[i];
            glm::vec3 X = v.position + src.origin;
            glm::vec3 n = v.normal;
            // Small dents first (bullets, kerbs, light knocks), on the shape as built.
            float dentDepth = 0.0f;
            bool shot = false;
            for (const Dent& d : dents) {
                const glm::vec3 r = X - d.point;
                const float dist = glm::length(r);
                shot |= dist < d.shatter;
                if (dist >= d.radius || piece.glass)
                    continue;
                const float f = 1.0f - dist / d.radius;
                X += d.direction * (d.depth * f * f);
                if (dist > 1e-4f) {
                    const glm::vec3 nd = n - r / dist * (3.0f * d.depth * f / d.radius);
                    if (glm::dot(nd, nd) > 1e-12f)
                        n = glm::normalize(nd);
                }
                dentDepth = std::max(dentDepth, d.depth * f);
            }
            glm::mat3 f;
            glm::vec3 x = deformPoint(piece.skin[i], st.lattice.nodes, snap, X, &f);
            float crumple = 0.0f;
            for (int k = 0; k < 4; ++k)
                crumple += piece.skin[i].weight[size_t(k)] * snap.crumple[piece.skin[i].node[size_t(k)]];
            glm::mat3 cof = glm::transpose(glm::inverse(f));
            glm::vec3 nn = cof * n;
            n = glm::length(nn) > 1e-6f ? glm::normalize(nn) : n;
            const auto mat = Material(int(v.material + 0.5f));
            if (!piece.glass && crumple > 0.02f) {
                // Creases where it folded.
                const float amp = std::min(0.032f, crumple * 0.04f);
                const Crease c = crease(X);
                x += n * (amp * c.height);
                const glm::vec3 slope = c.slope - n * glm::dot(c.slope, n);
                const glm::vec3 nc = n - slope * amp * 0.85f;
                if (glm::dot(nc, nc) > 1e-12f)
                    n = glm::normalize(nc);
                // Paint scraped and cracked off where it folded hardest: how much, for the paint shader to break up
                // into ragged bare metal with scorched, cracked paint round it (uv.y 2..3). It used to swap whole
                // vertices to bare metal, which on a handed-over car's long triangles drew hard-edged black blocks
                // (vvslov's 12-26 dev room blasts).
                if (mat == Material::Paint && crumple > 0.2f && v.uv.y > -0.5f)
                    v.uv.y = 2.0f + glm::smoothstep(0.2f, 0.85f, crumple);
            }
            // Bare metal that folded (a door's inner skin, a bay's sheet, trim): scuffed and dull, not a chrome mirror
            // (uv.x is a Metal surface's roughness; vvslov's 12-26 PC run).
            // Only bright metal (chrome, polished alloy): a dark radiator or condenser core roughened like that went
            // a flat black slab with no shading (the PC check of round 3).
            if (mat == Material::Metal && crumple > 0.1f && v.color.r + v.color.g + v.color.b > 1.2f)
                v.uv.x = std::max(v.uv.x > 0.0f ? v.uv.x : 0.25f, 0.45f + 0.25f * glm::smoothstep(0.1f, 0.6f, crumple));
            if (mat == Material::Lamp && (crumple > 0.05f || dentDepth > 0.03f || shot)) {
                v.material = float(Material::Plain); // smashed light
                v.color = {0.05f, 0.05f, 0.05f};
            }
            if (mat == Material::CarGlass || piece.glass) {
                if (crumple > 0.04f || dentDepth > 0.035f || shot) {
                    if (part >= 0) {
                        broke = true; // a door's toughened glass: it all goes
                    } else {
                        // Windscreens are laminated: crazed white, still in the frame.
                        v.material = float(Material::Plain);
                        const float crack = 0.82f + 0.18f * noise3(X * 23.0f);
                        v.color = glm::vec3(0.58f, 0.62f, 0.64f) * crack;
                    }
                }
            }
            if (part >= 0) {
                x = rt * (x - t);
                n = rt * n;
            }
            // Never a NaN corner or normal (a crushed lattice cell, a zero-length tilt): the lit
            // shader turned one into a NaN pixel, and DLSS and bloom spread it into black boxes
            // round damaged cars (vvslov's 12-26 playtest). Such a vertex keeps its built shape.
            if (std::isfinite(x.x + x.y + x.z))
                v.position = x - src.origin;
            if (std::isfinite(n.x + n.y + n.z))
                v.normal = n;
            vertices[i] = v;
        }
        if (broke)
            shattered = true;
        redoneAll += redone;
    };
    if (parallel)
        WorkerPool::shared().parallelFor(src.vertices.size(), 4096, range);
    else
        range(0, src.vertices.size());
    if (shatteredOut && shattered)
        *shatteredOut = true;
    if (redoneOut)
        *redoneOut += redoneAll;
}

bool DamageView::settle(const Piece& piece, Bent& b, int& starts)
{
    if (b.settling.valid()) {
        if (b.settling.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        auto packed = b.settling.get();
        b.settling = {};
        if (b.still || !b.mesh || b.settleFor != b.putAt || b.indexCount != piece.data.indices.size())
            return false; // (bent again meanwhile: what was packed is out of date)
        // (Packed on another thread: only the copy is left, on the copy queue.)
        b.mesh = std::make_unique<redline::Mesh>(packed->first, std::move(packed->second));
        b.still = true;
        return true;
    }
    if (b.still || !b.mesh || b.vertices.empty() || b.indexCount != piece.data.indices.size() || m_now - b.putAt < kSettleAfter ||
        starts >= kSettleStarts)
        return false;
    ++starts;
    auto packed = std::make_shared<std::pair<redline::MeshData, std::unique_ptr<redline::PreparedUpload>>>();
    redline::MeshData& d = packed->first;
    d.vertices = b.vertices;
    d.indices = piece.data.indices;
    d.origin = piece.data.origin;
    d.bounds = boundsOf(b.vertices);
    b.settleFor = b.putAt;
    b.settling = std::async(std::launch::async, [packed]() {
                     packed->second = redline::prepareMeshUpload(packed->first); // (null: uploaded on the main thread)
                     return packed;
                 }).share();
    return false;
}

void DamageView::putIn(const Piece& piece, Bent& out, bool changed)
{
    const MeshData& src = piece.data;
    if (!changed && out.mesh && out.indexCount == src.indices.size())
        return; // (nothing in it moved: a loose panel swinging re-bends the car, not every piece of it)
    const redline::Bounds bounds = boundsOf(out.vertices);
    if (out.mesh && out.indexCount != src.indices.size())
        out.mesh.reset(); // (cut again since: other vertices, other triangles)
    out.indexCount = src.indices.size();
    if (out.still)
        out.mesh.reset(); // (bending again: a dynamic mesh once more)
    out.still = false;
    out.putAt = m_now;
    if (!out.mesh) {
        MeshData d;
        d.vertices = out.vertices;
        d.indices = src.indices;
        d.origin = src.origin;
        d.bounds = bounds;
        if (!d.indices.empty())
            out.mesh = std::make_unique<redline::Mesh>(d, redline::MeshUsage::Dynamic);
    } else {
        out.mesh->updateVertices(out.vertices, bounds);
    }
}

DamageView::Changes DamageView::changesSince(const Car& car, CarMeshes& cm, int variant)
{
    const DamageSnapshot& snap = car.crash->view();
    // What changed since this variant was last bent.
    CarMeshes::Basis& was = cm.basis[variant];
    Changes changes;
    const size_t nodes = snap.pos.size();
    changes.all = was.pos.size() != nodes || was.grad.size() != snap.grad.size() || was.crumple.size() != snap.crumple.size() ||
                  was.partRot.size() != snap.partRot.size() || was.partPos.size() != snap.partPos.size();
    if (!changes.all) {
        changes.nodes.assign(nodes, 0);
        size_t moved = 0;
        for (size_t i = 0; i < nodes; ++i) {
            bool d = glm::length(snap.pos[i] - was.pos[i]) > 1e-5f || std::abs(snap.crumple[i] - was.crumple[i]) > 1e-5f;
            for (int k = 0; k < 3 && !d && i < snap.grad.size(); ++k)
                d = glm::length(snap.grad[i][k] - was.grad[i][k]) > 1e-5f;
            changes.nodes[i] = d ? 1 : 0;
            moved += d ? 1 : 0;
        }
        changes.parts.assign(snap.partRot.size(), 0);
        for (size_t p = 0; p < snap.partRot.size(); ++p)
            for (int k = 0; k < 3; ++k)
                if (glm::length(snap.partRot[p][k] - was.partRot[p][k]) > 1e-5f || glm::length(snap.partPos[p] - was.partPos[p]) > 1e-5f)
                    changes.parts[p] = 1;
        auto same = [](const Dent& a, const Dent& b) {
            return a.point == b.point && a.direction == b.direction && a.depth == b.depth && a.radius == b.radius && a.shatter == b.shatter;
        };
        for (size_t k = 0; k < std::max(car.dents.size(), was.dents.size()); ++k) {
            const bool inNew = k < car.dents.size(), inOld = k < was.dents.size();
            if (inNew && inOld && same(car.dents[k], was.dents[k]))
                continue;
            if (inNew)
                changes.dents.push_back(car.dents[k]);
            if (inOld)
                changes.dents.push_back(was.dents[k]);
        }
        // Most of the car moved (a roll, a blast): no point picking vertices one by one.
        changes.all = moved * 5 > nodes * 4;
    }
    was.pos = snap.pos;
    was.grad = snap.grad;
    was.crumple = snap.crumple;
    was.partRot = snap.partRot;
    was.partPos = snap.partPos;
    was.dents = car.dents;
    cm.shapeVersion[variant] = snap.shapeVersion;
    cm.dentVersion[variant] = car.damageVersion;
    return changes;
}

void DamageView::bend(const Car& car, CarMeshes& cm, int variant)
{
    redline::profile::Scope scope("car damage: bend");
    const auto start = std::chrono::steady_clock::now();
    m_lastBendRedone = 0;
    m_lastBendVertices = 0;
    const CarStructure& st = car.crash->structure();
    const DamageSnapshot& snap = car.crash->view();
    Split& split = m_split[size_t(car.model)];
    const Changes changes = changesSince(car, cm, variant);
    bendPiece(split.shell[size_t(variant)], st, snap, car.dents, -1, cm.shell[variant], nullptr, &changes);
    for (size_t p = 0; p < st.parts.size(); ++p) {
        bool shattered = false;
        bendPiece(split.parts[p][size_t(variant)], st, snap, car.dents, int(p), cm.parts[p][size_t(variant)],
                  variant == 1 ? &shattered : nullptr, &changes);
        if (shattered)
            cm.shattered[p] = true;
    }
    m_lastBendMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

bool DamageView::startBend(const Car& car, CarMeshes& cm, int variant)
{
    BendJob& job = cm.jobs[variant];
    if (job.work)
        return false; // (one at a time: the next starts once this one is in)
    const CarStructure& st = car.crash->structure();
    const Split& split = m_split[size_t(car.model)];
    auto work = std::make_shared<BendWork>();
    work->model = car.model;
    work->variant = variant;
    work->snap = car.crash->view();
    work->dents = car.dents;
    work->changes = changesSince(car, cm, variant);
    // Last bend's vertices go with it (moved, not copied: drawn meanwhile from the meshes), to be kept where
    // nothing moved.
    const size_t pieces = st.parts.size() + 1;
    work->vertices.resize(pieces);
    work->keep.assign(pieces, 0);
    work->shattered.assign(st.parts.size(), 0);
    for (size_t p = 0; p < pieces; ++p) {
        Bent& b = p == 0 ? cm.shell[variant] : cm.parts[p - 1][size_t(variant)];
        work->keep[p] = b.mesh != nullptr;
        work->vertices[p] = std::move(b.vertices);
        b.vertices.clear();
    }
    ++m_bending[size_t(car.model)];
    std::atomic<int>* bending = &m_bending[size_t(car.model)];
    work->stamp = split.stamp[variant];
    job.work = work;
    job.next = 0;
    job.first = !cm.shell[variant].mesh;
    static const bool dynamicBends = [] {
        const char* e = std::getenv("REDLINE_BEND_DYNAMIC");
        return e && *e && *e != '0';
    }();
    if (!dynamicBends) {
        work->meshes.resize(pieces);
        work->prepared.resize(pieces);
        work->noRoom.assign(pieces, 0);
        work->behind.assign(pieces, 0);
        for (size_t p = 0; p < pieces; ++p)
            work->behind[p] = (p == 0 ? cm.shell[variant] : cm.parts[p - 1][size_t(variant)]).behind ? 1 : 0;
    }
    job.done = std::async(std::launch::async, [work, &st, &split, bending]() {
        const auto start = std::chrono::steady_clock::now();
        const int v = work->variant;
        for (size_t p = 0; p < work->vertices.size(); ++p) {
            const Piece& piece = p == 0 ? split.shell[size_t(v)] : split.parts[p - 1][size_t(v)];
            bool shattered = false;
            const size_t before = work->redone;
            // (On this thread alone: the worker pool belongs to the main thread and the crash jobs.)
            bendVertices(piece, st, work->snap, work->dents, int(p) - 1, work->vertices[p], work->keep[p] != 0, &work->changes, false,
                         v == 1 && p > 0 ? &shattered : nullptr, &work->redone);
            work->pieceRedone.push_back(work->redone - before);
            work->total += piece.data.vertices.size();
            if (p < work->meshes.size() && (work->redone > before || !work->keep[p] || work->behind[p]) && !piece.data.indices.empty()) {
                // A still mesh of its new shape, packed here (bendpc: making dynamic meshes and putting in their
                // vertices on the main thread still cost 30-340 ms in a frame after a blast on vvslov's PC).
                auto d = std::make_unique<redline::MeshData>();
                d->vertices = work->vertices[p];
                d->indices = piece.data.indices;
                d->origin = piece.data.origin;
                d->bounds = boundsOf(d->vertices);
                // (Only into room the geometry heaps have: bendpc2, a new heap reserved near the card's budget
                // right after a blast stalled the GPU 340-420 ms. Null: uploaded on the main thread.)
                work->prepared[p] = redline::prepareMeshUploadInRoom(*d);
                if (!work->prepared[p] && !work->keep[p])
                    // (A piece with no mesh yet, a first bend's: packed here all the same, into new room if need
                    // be, not on the main thread: bendpc7, one 16.7 MB piece packed there cost a 51 ms frame.)
                    work->prepared[p] = redline::prepareMeshUpload(*d);
                work->noRoom[p] = !work->prepared[p] && redline::meshUploadsPrepared() ? 1 : 0;
                work->meshes[p] = std::move(d);
            }
            if (p > 0 && shattered)
                work->shattered[p - 1] = 1;
        }
        work->ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        --*bending;
    });
    return true;
}

bool DamageView::finishBend(CarMeshes& cm, int variant)
{
    BendJob& job = cm.jobs[variant];
    if (!job.work)
        return false;
    if (job.done.valid()) {
        if (job.done.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        job.done.get();
    }
    redline::profile::Scope scope("car damage: bend");
    BendWork& work = *job.work;
    const Split& split = m_split[size_t(work.model)];
    if (split.stamp[variant] != work.stamp) {
        job = {}; // (its pieces were cut again since it started: bent again from the new ones)
        return false;
    }
    const size_t pieces = work.vertices.size();
    // A piece whose mesh is still to be made: one of those at a time while the frame's budget has room (a car's
    // first bend made a dozen meshes in one go: tens of ms on vvslov's PC, PC check 11). Updates all go in at
    // once (a few ms), so the body, its panels and its glass never stand from two different bends.
    while (job.next < pieces) {
        const size_t p = job.next;
        Bent& b = p == 0 ? cm.shell[variant] : cm.parts[p - 1][size_t(variant)];
        const Piece& piece = p == 0 ? split.shell[size_t(variant)] : split.parts[p - 1][size_t(variant)];
        const bool changed = p >= work.pieceRedone.size() || work.pieceRedone[p] > 0;
        // (A still piece that moved is made a dynamic mesh again: a make too. Updates count against the budget
        // as well: on vvslov's PC a blast's updates put in all at once still cost 50-340 ms in a frame, bendpc.)
        const bool make = !b.mesh || b.indexCount != piece.data.indices.size() || (b.still && changed);
        if (job.next > 0 && m_bendSpentMs >= kBendBudgetMs && (make || !job.first))
            return false; // (the rest next frame)
        // Bytes onto the card a frame, too (bendpc2: 17-19 new pieces, 47-49 MB, in one frame, 55-71 ms).
        const bool packed = p < work.meshes.size() && work.meshes[p];
        const size_t bytes = packed ? work.meshes[p]->vertices.size() * sizeof(redline::Vertex) + work.meshes[p]->indices.size() * 4 : 0;
        if (packed && m_bendBytes > 0 && m_bendBytes + bytes > kBendBytesPerFrame)
            return false;
        m_bendBytes += bytes;
        const auto start = std::chrono::steady_clock::now();
        b.vertices = std::move(work.vertices[p]);
        if (p < work.meshes.size() && work.meshes[p] && work.noRoom[p] && b.mesh && b.indexCount == piece.data.indices.size()) {
            // No room ready on the card for its new shape: the last one stands, and it's packed again at the next
            // bend (bendpc4: memory taken in a blast, with the card nearly full, had Windows page for 300-950 ms).
            b.behind = true;
            ++job.behind;
            work.meshes[p].reset();
        } else if (p < work.meshes.size() && work.meshes[p]) {
            // (A first bend, or cut again since, with no room: made here all the same, as before.)
            b.mesh = std::make_unique<redline::Mesh>(*work.meshes[p], std::move(work.prepared[p]));
            b.indexCount = piece.data.indices.size();
            b.still = true;
            b.behind = false;
            b.putAt = m_now;
            work.meshes[p].reset();
        } else {
            putIn(piece, b, changed);
        }
        if (p > 0 && work.shattered[p - 1])
            cm.shattered[p - 1] = true;
        m_bendSpentMs += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        ++job.next;
    }
    m_lastBendMs = work.ms;
    m_lastBendRedone = work.redone;
    m_lastBendVertices = work.total;
    cm.behind[variant] = job.behind;
    job = {};
    return true;
}

double DamageView::pieceArea(int model, int part) const
{
    if (model < 0 || size_t(model) >= m_split.size())
        return -1.0;
    const Split& split = m_split[size_t(model)];
    if (!split.built[0] || size_t(part) >= split.parts.size())
        return -1.0;
    const MeshData& d = split.parts[size_t(part)][0].data;
    double area = 0.0;
    for (size_t t = 0; t + 2 < d.indices.size(); t += 3)
        area += 0.5 * double(glm::length(glm::cross(d.vertices[d.indices[t + 1]].position - d.vertices[d.indices[t]].position,
                                                     d.vertices[d.indices[t + 2]].position - d.vertices[d.indices[t]].position)));
    return area;
}

bool DamageView::shellBuiltAndBent(const Car& car, std::vector<redline::Vertex>& built, std::vector<redline::Vertex>& bent,
                                   std::vector<uint32_t>& indices) const
{
    const auto it = m_cars.find(car.id);
    if (it == m_cars.end() || car.model < 0 || size_t(car.model) >= m_split.size())
        return false;
    const Piece& piece = m_split[size_t(car.model)].shell[0];
    const Bent& b = it->second.shell[0];
    if (b.vertices.size() != piece.data.vertices.size() || b.vertices.empty())
        return false;
    built = piece.data.vertices;
    bent = b.vertices;
    indices.assign(piece.data.indices.begin(), piece.data.indices.end());
    return true;
}

namespace {

// How far one panel of the car is swung open (car.door, the hood and trunk controls), in the car's frame:
// v' = pr * v + pp. On its real hinge where its real panel was cut out (DoorCuts.h): a handed-over car's from
// posePieces (partTurn, partShift), a Collection one-off's from its hinge; else on CarStructure's door edge.
void panelSwing(const Car& car, const CarStructure& st, const PartDef& def, bool scissor, const DoorCut* doors,
                const std::vector<glm::mat3>& partTurn, const std::vector<glm::vec3>& partShift, glm::mat3& pr, glm::vec3& pp)
{
    const int k = int(def.kind) - int(PartKind::DoorFrontLeft);
    const int own = doors && size_t(def.kind) < 6 ? doors->part[size_t(def.kind)] : -1;
    if (own >= 0 && doors->collection) {
        // A Collection one-off's panel, on its hinge as OneOffDetail::draw swings it up close.
        const PieceHinge& h = doors->hinge[size_t(def.kind)];
        const float open = std::clamp(k >= 0 && k < 4 ? car.door[size_t(k)] : def.kind == PartKind::Hood ? car.controls.hood() : car.controls.trunk(), 0.0f, 1.0f);
        const float angle = glm::radians(h.degrees) * open;
        if (std::abs(angle) > 1e-4f) {
            pr = glm::mat3_cast(glm::angleAxis(angle, h.axis));
            pp = h.pivot - pr * h.pivot;
        }
        if (k >= 0 && k < 4 && glm::dot(h.slide, h.slide) > 0.0f) // (sliding: out off its seal, then back)
            pp = h.slide * glm::vec3(std::min(1.0f, open * 3.0f), 1.0f, std::max(0.0f, (open - 0.2f) / 0.8f));
    } else if (own >= 0 && size_t(own) < partTurn.size()) {
        pr = partTurn[size_t(own)];
        pp = partShift[size_t(own)];
    } else if (k >= 0 && k < 4 && car.door[size_t(k)] > 0.0f && def.nodes.size() >= 4) {
        // The hinge line: the door's front edge, low node to high (CarStructure doors).
        const glm::vec3 lo = st.lattice.nodes[def.nodes[0]].rest, hi = st.lattice.nodes[def.nodes[3]].rest;
        const float open = car.door[size_t(k)];
        const float side = float(def.side);
        glm::quat q;
        if (scissor) {
            // Up and forward about an axis across the car at the A-pillar, leaning out a little
            // at the top so the door clears the roof rail.
            const float a = open * glm::radians(78.0f);
            q = glm::angleAxis(a, glm::normalize(glm::vec3(1.0f, 0.0f, 0.0f) + glm::vec3(0.0f, 0.0f, 0.12f * side))) *
                glm::angleAxis(-side * open * glm::radians(6.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        } else {
            // Out on two hinges (a front door ~65 degrees, a back door a little less).
            const float a = open * glm::radians(k < 2 ? 66.0f : 60.0f);
            q = glm::angleAxis(-side * a, glm::normalize(hi - lo));
        }
        pr = glm::mat3_cast(q);
        pp = lo - pr * lo;
    }
}

} // namespace

bool DamageView::drawOpenDoors(const Car& car, const glm::vec3& pos, const glm::quat& rot, const glm::vec4& params, bool near,
                               std::vector<redline::MeshInstance>& out)
{
    if (car.model < 0 || size_t(car.model) >= m_models.size())
        return false;
    const CarStructure& st = m_crashes.structure(car.model);
    if (m_rest.size() < m_models.size())
        m_rest.resize(m_models.size());
    RestMeshes& rest = m_rest[size_t(car.model)];
    if (rest.parts.size() != st.parts.size())
        rest.parts.resize(st.parts.size());
    // Always from the light body and its glass: the far body is too coarse to cut into panels (its long
    // triangles span the shut lines, and the car showed torn up past 32 m with a door open). Only a car with a
    // door, hood or trunk open is drawn this way, so the extra triangles are few.
    (void)near;
    near = true;
    const int body = 0;
    for (int v : {0, 1}) {
        if (v < 0)
            continue;
        if (!cutReady(car.model, v, false, true)) {
            if (v == body)
                return false; // (its pieces are still being cut: drawn whole, doors shut, this frame)
            continue;
        }
        const Split& split = m_split[size_t(car.model)];
        if (rest.version[v] != split.stamp[v]) {
            rest.shell[v].reset(); // cut again from the model's new mesh (a supercar's, read in since)
            for (auto& p : rest.parts)
                p[size_t(v)].reset();
            rest.version[v] = split.stamp[v];
        }
        auto upload = [](const Piece& piece, std::unique_ptr<redline::Mesh>& mesh) {
            if (!mesh && !piece.data.indices.empty())
                mesh = std::make_unique<redline::Mesh>(piece.data);
        };
        upload(split.shell[size_t(v)], rest.shell[v]);
        for (size_t p = 0; p < st.parts.size(); ++p)
            upload(split.parts[p][size_t(v)], rest.parts[p][size_t(v)]);
    }
    const glm::mat3 r = glm::mat3_cast(rot);
    const glm::vec4 glassParams(0.0f, 0.0f, 0.0f, 32.0f);
    if (rest.shell[body])
        out.push_back({rest.shell[body].get(), r, pos, params});
    if (near && rest.shell[1])
        out.push_back({rest.shell[1].get(), r, pos, glassParams});
    const CarModelData& md = m_models[size_t(car.model)];
    const bool scissor = md.scissorDoors;
    requestDoorCut(car.model, md); // (a handed-over car not yet matched: its real panels from the next cut on)
    // A handed-over car whose real panels were cut out: they swing on the pack's own hinges, as up close.
    const std::shared_ptr<const DoorCut> doors = m_split[size_t(car.model)].doorGen[body] ? doorsFor(car.model, body) : nullptr;
    std::vector<glm::mat3> partTurn;
    std::vector<glm::vec3> partShift;
    if (doors && !doors->collection) {
        OneOffPose pose;
        pose.doors = car.door;
        pose.hood = car.controls.hood();
        pose.trunk = car.controls.trunk();
        posePieces(md, pose, partTurn, partShift);
    }
    for (size_t p = 0; p < st.parts.size(); ++p) {
        const PartDef& def = st.parts[p];
        glm::mat3 pr(1.0f);
        glm::vec3 pp(0.0f);
        panelSwing(car, st, def, scissor, doors.get(), partTurn, partShift, pr, pp);
        const glm::mat3 wr = r * pr;
        const glm::vec3 wp = pos + r * pp;
        if (rest.parts[p][size_t(body)])
            out.push_back({rest.parts[p][size_t(body)].get(), wr, wp, params});
        if (near && rest.parts[p][1])
            out.push_back({rest.parts[p][1].get(), wr, wp, glassParams});
    }
    return true;
}

namespace {
constexpr float kWreckLightReach = 60.0f;
}

bool DamageView::drawBody(const Car& car, const glm::vec3& pos, const glm::quat& rot, const glm::vec4& params, bool near,
                          const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    if (!car.crash)
        return car.anyDoorOpen() && drawOpenDoors(car, pos, rot, params, near, out);
    const CarCrash& crash = *car.crash;
    const DamageSnapshot& snap = crash.view();
    const CarStructure& st = crash.structure();
    m_now = time;
    CarMeshes& cm = m_cars[car.id];
    cm.seen = true;
    if (cm.parts.size() != st.parts.size()) {
        cm.parts.resize(st.parts.size());
        cm.shattered.assign(st.parts.size(), false);
    }
    // Bent from the light body and its glass out to 60 m, as an undamaged car shows its middle body and clear
    // glass that far (main.cpp kCarMidReach): the far body is too coarse to cut into panels, so a wreck drawn
    // from it past 32 m showed long torn triangles across its shut lines.
    near = near || glm::length(pos - viewPos) < kWreckLightReach;
    const int variants[2] = {near ? 0 : 2, near ? 1 : -1};
    // Due a re-bend this frame (all its variants together, so the glass keeps up with the body)?
    const bool room = m_bendSpentMs < kBendBudgetMs; // (body and glass together: never one without the other)
    const bool due = (time - cm.bentAt >= kBendEvery || time < cm.bentAt) && room;
    bool bent = false;
    // A handed-over car crashed before anyone came near it: its real doors, hood and trunk are matched now
    // (DoorCuts.h), and its pieces cut again from them once they are; the wreck is bent over from those, so a
    // dented car keeps its real doors and a door torn off is the real door.
    requestDoorCut(car.model, m_models[size_t(car.model)]);
    for (int v : variants) {
        if (v < 0)
            continue;
        if (!cutReady(car.model, v, true, true)) { // (fine: the coarse cut stands while the fine one is made)
            if (v == variants[0])
                return false; // its pieces are still being cut: the car is drawn as it was a moment longer
            continue;
        }
        const int cut = m_split[size_t(car.model)].stamp[v];
        bool recut = false;
        if (cm.splitVersion[v] != cut) {
            // Bent from other pieces (its model's mesh came in since, or the near body was cut fine at the first
            // hit): bent again from the new ones, the old shape drawn until then.
            recut = cm.splitVersion[v] >= 0;
            cm.splitVersion[v] = cut;
            cm.basis[v] = {};
        }
        const bool stale = recut || cm.shapeVersion[v] != snap.shapeVersion || cm.dentVersion[v] != car.damageVersion || cm.behind[v] > 0;
        if (!inlineBends) {
            // Bent on a thread of its own, put in over the next frames (PC check 11: one car's bend was 60-90 ms
            // in a frame of the sports-car room's first blast). Until a car's first bend is all in, it's drawn
            // as it was; after that, its last shape stands until the next one is in.
            finishBend(cm, v);
            if (!cm.jobs[v].work && (!cm.shell[v].mesh || (stale && due)) && startBend(car, cm, v))
                bent = true;
            if (!cm.shell[v].mesh || (cm.jobs[v].work && cm.jobs[v].first)) {
                if (v == variants[0])
                    return false;
                continue;
            }
            continue;
        }
        // A first bend waits for room in this frame's budget too (a pile-up's first bends used to land in one
        // frame: 130-190 ms on vvslov's PC); until then the car is drawn as it was. Otherwise the last shape
        // stands a frame or two longer.
        const bool none = !cm.shell[v].mesh;
        if (none && !room) {
            if (v == variants[0])
                return false;
            continue;
        }
        if (none || (stale && due)) {
            bend(car, cm, v);
            m_bendSpentMs += m_lastBendMs;
            bent = true;
        }
    }
    if (bent)
        cm.bentAt = time;
    if (near) {
        cm.nearAt = time;
    } else if ((time - cm.nearAt > kForgetNearAfter || time < cm.nearAt) && (cm.shell[0].mesh || cm.shell[1].mesh)) {
        // Long out of reach of its near body: that and the glass go (not drawn this frame, nor in the last few).
        for (int v : {0, 1}) {
            cm.shell[v] = {};
            for (auto& p : cm.parts)
                p[size_t(v)] = {};
            cm.basis[v] = {};
            cm.shapeVersion[v] = cm.dentVersion[v] = 0;
        }
    }
    // A wreck that has stopped bending: its pieces become still meshes, a few a frame within the budget.
    for (int v : variants) {
        if (v < 0 || cm.jobs[v].work || m_bendSpentMs >= kBendBudgetMs)
            continue;
        const auto& split = m_split[size_t(car.model)];
        for (size_t p = 0; p <= cm.parts.size() && m_bendSpentMs < kBendBudgetMs; ++p) {
            Bent& b = p == 0 ? cm.shell[v] : cm.parts[p - 1][size_t(v)];
            const Piece* piece = p == 0 ? &split.shell[size_t(v)] : (p - 1 < split.parts.size() ? &split.parts[p - 1][size_t(v)] : nullptr);
            const auto start = std::chrono::steady_clock::now();
            if (piece)
                settle(*piece, b, m_settleStarts);
            m_bendSpentMs += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        }
    }
    const glm::mat3 r = glm::mat3_cast(rot);
    const glm::vec4 glassParams(0.0f, 0.0f, 0.0f, 32.0f);
    const int body = near ? 0 : 2;
    if (cm.shell[body].mesh)
        out.push_back({cm.shell[body].mesh.get(), r, pos, params});
    if (near && cm.shell[1].mesh)
        out.push_back({cm.shell[1].mesh.get(), r, pos, glassParams});
    // A wreck's doors still on their hinges open when someone opens them (Teo getting in or out of a dented car),
    // on the same hinges as the car's undamaged doors, from wherever the crash left the door.
    const CarModelData& md = m_models[size_t(car.model)];
    const std::shared_ptr<const DoorCut> doors = car.anyDoorOpen() && m_split[size_t(car.model)].doorGen[body] ? doorsFor(car.model, body) : nullptr;
    std::vector<glm::mat3> partTurn;
    std::vector<glm::vec3> partShift;
    if (doors && !doors->collection) {
        OneOffPose pose;
        pose.doors = car.door;
        posePieces(md, pose, partTurn, partShift);
    }
    bool hoodOpen = false;
    for (size_t p = 0; p < st.parts.size(); ++p) {
        const PartState state = snap.parts[p];
        if (st.parts[p].kind == PartKind::Hood && state != PartState::Shut)
            hoodOpen = true;
        if (state == PartState::Gone)
            continue;
        glm::mat3 pr = r * snap.partRot[p];
        glm::vec3 pp = pos + r * snap.partPos[p];
        const int k = int(st.parts[p].kind) - int(PartKind::DoorFrontLeft);
        if (state == PartState::Shut && k >= 0 && k < 4 && car.door[size_t(k)] > 0.0f) {
            glm::mat3 hr(1.0f);
            glm::vec3 hp(0.0f);
            panelSwing(car, st, st.parts[p], md.scissorDoors, doors.get(), partTurn, partShift, hr, hp);
            pp += pr * hp; // (the swing first, in the panel's own crash frame, then the crash's placing)
            pr = pr * hr;
        }
        if (cm.parts[p][size_t(body)].mesh)
            out.push_back({cm.parts[p][size_t(body)].mesh.get(), pr, pp, params});
        if (near && !cm.shattered[p] && cm.parts[p][1].mesh)
            out.push_back({cm.parts[p][1].mesh.get(), pr, pp, glassParams});
    }
    const float dist = glm::length(pos - viewPos);
    if (hoodOpen && dist < 120.0f) {
        const glm::vec3 e = 0.5f * (snap.pos[st.engineFront] + snap.pos[st.engineBack]);
        // The car's own bay when its full model is held (it moves with the engine as the nose is pushed in);
        // the stand-in otherwise, its radiator only for a body without a cooling stack of its own.
        const redline::Mesh* own = ownBay ? ownBay(car.model, dist) : nullptr;
        if (own) {
            const glm::vec3 rest = 0.5f * (st.lattice.nodes[st.engineFront].rest + st.lattice.nodes[st.engineBack].rest);
            out.push_back({own, r, pos + r * (e - rest), params});
        } else {
            out.push_back({m_engine.get(), r, pos + r * e});
            if (!hasOwnCooling(car.model))
                out.push_back({m_radiator.get(), r, pos + r * e});
        }
    }
    // Steam from a split radiator, then smoke as the engine cooks.
    // A split radiator steams as it drains; a cooking engine smokes like a wrecked one.
    float h = crash.engineHealth;
    if (crash.seized)
        h = std::min(h, 0.2f);
    else if (crash.heat > 0.8f)
        h = std::min(h, 0.58f - (crash.heat - 0.8f) * 0.6f);
    else if (crash.coolantLeak > 0.0f && crash.coolant > 0.0f)
        h = std::min(h, 0.58f - 0.2f * crash.coolantLeak);
    if (h < 0.6f && !crash.exploded && dist < 300.0f) {
        // A split radiator steams, pale and thin, for as long as there's coolant to boil off, however hard the
        // engine was hit: dark smoke only once the engine is cooking dry or seized (vvslov's 12-26 PC run: a fresh
        // crash's radiator steam came out as dark smoke).
        const bool steaming = crash.coolantLeak > 0.0f && crash.coolant > 0.0f && !crash.seized && crash.heat < 0.9f;
        const bool smoke = h < 0.3f && !steaming;
        const glm::vec3 top = snap.pos[st.engineFront] + glm::vec3(0.0f, 0.45f, 0.2f);
        const float seed = float(car.id) * 1.37f;
        const int puffs = smoke ? 14 : 22; // steam: many small, faint, overlapping wisps so it reads as one plume, not beads
        const float rate = smoke ? 0.5f + (0.3f - h) * 2.0f : 0.35f + (0.6f - h);
        for (int i = 0; i < puffs; ++i) {
            const float life = smoke ? 4.5f : 2.6f;
            const float age = std::fmod(time + float(i) * life / float(puffs) + seed, life) / life;
            const glm::vec3 drift{std::sin(float(i) * 2.1f + seed) * age * 0.9f, age * (smoke ? 5.5f : 2.8f),
                                  -age * 1.2f + std::cos(float(i) * 1.3f) * age * 0.6f};
            const glm::vec3 at = pos + r * top + drift;
            const float size = (smoke ? 0.25f + age * 1.8f : 0.18f + age * 0.9f) * rate * (1.0f - age * 0.45f);
            if (size < 0.04f)
                continue;
            // Flags 32 + 256: drawn see-through with soft edges, x = opacity, fading as the puff spreads.
            const float opacity = (smoke ? 0.85f : 0.2f) * (1.0f - age * age) * std::min(1.0f, age * 8.0f);
            // y: 2 = billowing smoke, 1 = a wisp (steam): plain puffs (y 0) read as smooth white balls in daylight.
            out.push_back({(smoke ? m_smoke : m_steam).get(), glm::mat3(glm::vec3(size * 1.3f, 0, 0), glm::vec3(0, size * (smoke ? 1.3f : 1.9f), 0), glm::vec3(0, 0, size * 1.3f)), at, glm::vec4(opacity, smoke ? 2.0f : 1.0f, 0, 288)});
        }
    }
    return true;
}

namespace {
// A panel that came off is a skin with nothing behind it: seen edge on it was a flat strip with no thickness
// (vvslov 12-26, a bumper). Give it a back (its unpainted inside, set `depth` in) and close its edges.
void giveThickness(MeshData& md, float depth)
{
    const size_t n = md.vertices.size(), tris = md.indices.size() / 3;
    if (n == 0 || tris == 0)
        return;
    md.vertices.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        Vertex v = md.vertices[i];
        v.position -= v.normal * depth;
        v.normal = -v.normal;
        v.color = {0.07f, 0.07f, 0.075f}; // the inside: bare black plastic, primer and seam sealer
        v.material = float(redline::Material::Plain);
        v.layer = -1.0f;
        md.vertices.push_back(v);
    }
    std::vector<uint32_t> back;
    back.reserve(md.indices.size());
    for (size_t t = 0; t < tris; ++t) {
        const uint32_t a = md.indices[t * 3], b = md.indices[t * 3 + 1], c = md.indices[t * 3 + 2];
        back.insert(back.end(), {uint32_t(a + n), uint32_t(c + n), uint32_t(b + n)});
    }
    // The open edges (by position: a mesh with hard edges has its corners split): one triangle each.
    auto key = [&](uint32_t i) {
        const glm::ivec3 q = glm::ivec3(glm::round(md.vertices[i].position * 2000.0f));
        return (uint64_t(uint32_t(q.x) & 0x1FFFFF) << 42) | (uint64_t(uint32_t(q.y) & 0x1FFFFF) << 21) | uint64_t(uint32_t(q.z) & 0x1FFFFF);
    };
    std::vector<uint64_t> k(n);
    for (size_t i = 0; i < n; ++i)
        k[i] = key(uint32_t(i));
    struct Edge { uint32_t a, b; int count; };
    std::unordered_map<uint64_t, Edge> edges;
    auto edgeKey = [](uint64_t x, uint64_t y) { return x < y ? x * 1000003ull ^ y : y * 1000003ull ^ x; };
    for (size_t t = 0; t < tris; ++t)
        for (int e = 0; e < 3; ++e) {
            const uint32_t a = md.indices[t * 3 + size_t(e)], b = md.indices[t * 3 + size_t((e + 1) % 3)];
            auto [it, fresh] = edges.try_emplace(edgeKey(k[a], k[b]), Edge{a, b, 0});
            ++it->second.count;
        }
    for (const auto& [ek, e] : edges) {
        if (e.count != 1)
            continue;
        // The rim: a strip from the outer edge back to the inner one, facing out of the panel's edge.
        const glm::vec3 pa = md.vertices[e.a].position, pb = md.vertices[e.b].position;
        const glm::vec3 nAvg = md.vertices[e.a].normal + md.vertices[e.b].normal;
        glm::vec3 out = glm::cross(pb - pa, nAvg);
        out = glm::length(out) > 1e-8f ? glm::normalize(out) : md.vertices[e.a].normal;
        const uint32_t base = uint32_t(md.vertices.size());
        for (uint32_t src : {e.a, e.b, uint32_t(e.b + n), uint32_t(e.a + n)}) {
            Vertex v = md.vertices[src];
            v.normal = out;
            v.color = {0.07f, 0.07f, 0.075f};
            v.material = float(redline::Material::Plain);
            v.layer = -1.0f;
            md.vertices.push_back(v);
        }
        // (Wound like the outer triangle that owns the edge, a -> b: the rim faces `out`.)
        back.insert(back.end(), {base, base + 3, base + 2, base, base + 2, base + 1});
    }
    md.indices.insert(md.indices.end(), back.begin(), back.end());
}

float panelDepth(PartKind kind)
{
    switch (kind) {
    case PartKind::BumperFront:
    // (Thin: a panel's own inner frame and trim are in its mesh already. Backing a skin by 2-4 cm put the dark
    // back of the frame up through the skin wherever the two lie closer than that: streaks on every thrown hood.)
    case PartKind::BumperRear: return 0.010f; // the plastic cover
    case PartKind::Hood:
    case PartKind::Trunk: return 0.006f;      // the skin (its inner frame is its own layer)
    default: return 0.012f;                   // a door's skin (its frame and card are their own layers)
    }
}

// A thrown panel's mesh from its piece as built: bent as it was when it tore off, then buckled and scraped (any thread).
MeshData debrisShape(MeshData md, const std::vector<SkinWeights>& skin, const std::vector<std::pair<uint16_t, glm::vec3>>& moved,
                     const glm::vec3& centre, uint32_t id, float depth)
{
    std::unordered_map<uint16_t, glm::vec3> shiftOf(moved.begin(), moved.end());
    for (size_t i = 0; i < md.vertices.size() && i < skin.size(); ++i) {
        glm::vec3 shift(0.0f);
        for (int k = 0; k < 4; ++k) {
            if (skin[i].weight[size_t(k)] <= 0.0f)
                continue;
            if (const auto it = shiftOf.find(skin[i].node[size_t(k)]); it != shiftOf.end())
                shift += skin[i].weight[size_t(k)] * it->second;
        }
        md.vertices[i].position += md.origin + shift - centre;
    }
    // A panel torn off is buckled and scraped, not a flat slab: ripples where it folded coming away, the paint
    // cracked along them and the edges ground on the road (uv.y 2..3: the paint shader's scraped metal), and a
    // bow across the whole of it, the way a door bends round what it hit. vvslov's 12-26 PC run: a cook-off
    // threw flat slabs.
    const float seed = float(id % 97u) * 1.37f;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Vertex& v : md.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    const float span = std::max(0.3f, glm::length(hi - lo));
    // (Bowed and twisted: a door torn off doesn't come away flat. Its long and short ways, from its spread.)
    const float bowBy = 0.12f * span * (0.6f + 0.4f * std::sin(seed));
    const float twistBy = 0.16f * span * (std::cos(seed * 1.7f) > 0.0f ? 1.0f : -1.0f);
    // One way to push the whole panel: its painted skin's mean facing. Pushed along each corner's own normal, the
    // skin (facing out) and its inner frame (facing in) bent opposite ways and crossed: streaks on thrown hoods.
    glm::vec3 facing(0.0f);
    for (size_t t = 0; t + 2 < md.indices.size(); t += 3) {
        const Vertex& a = md.vertices[md.indices[t]];
        if (Material(int(a.material + 0.5f)) == Material::Paint)
            facing += glm::cross(md.vertices[md.indices[t + 1]].position - a.position, md.vertices[md.indices[t + 2]].position - a.position);
    }
    const bool oneWay = glm::dot(facing, facing) > 1e-10f;
    if (oneWay)
        facing = glm::normalize(facing);
    for (Vertex& v : md.vertices) {
        const glm::vec3 X = v.position + glm::vec3(seed);
        const Crease c = crease(X);
        const float amp = 0.015f + 0.015f * noise3(X * 1.7f);
        const glm::vec3 rel = (v.position - (lo + hi) * 0.5f) / span;
        const glm::vec3 a = glm::abs(hi - lo);
        const int longAxis = a.x >= a.y && a.x >= a.z ? 0 : (a.y >= a.z ? 1 : 2);
        const int shortAxis = longAxis == 0 ? (a.y >= a.z ? 1 : 2) : (longAxis == 1 ? (a.x >= a.z ? 0 : 2) : (a.x >= a.y ? 0 : 1));
        v.position += (oneWay ? facing : v.normal) * (amp * c.height + bowBy * (glm::dot(rel, rel) - 0.08f) + twistBy * rel[longAxis] * rel[shortAxis]);
        const glm::vec3 slope = c.slope - v.normal * glm::dot(c.slope, v.normal);
        const glm::vec3 nn = v.normal - slope * amp * 0.85f;
        if (glm::dot(nn, nn) > 1e-12f)
            v.normal = glm::normalize(nn);
        if (Material(int(v.material + 0.5f)) == Material::Paint && v.uv.y > -0.5f)
            v.uv.y = 2.0f + glm::clamp(0.1f + 0.3f * noise3(X * 2.3f), 0.0f, 1.0f); // (crazed and sooty, a little bare steel)
    }
    md.origin = glm::vec3(0.0f);
    giveThickness(md, depth);
    md.bounds = boundsOf(md.vertices);
    return md;
}
} // namespace

void DamageView::drawDebris(float blend, const glm::vec3& viewPos, const std::vector<std::unique_ptr<Car>>& cars,
                            const std::vector<const redline::Mesh*>& wheelMeshes,
                            std::vector<redline::MeshInstance>& out)
{
    for (auto& kv : m_debris)
        kv.second.seen = false;
    for (const Debris& d : m_crashes.debris()) {
        const glm::vec3 pos = glm::mix(d.previous.position, d.current.position, blend);
        if (glm::length(pos - viewPos) > 250.0f)
            continue;
        const glm::quat rot = glm::slerp(d.previous.rotation, d.current.rotation, blend);
        glm::vec4 params(d.paint.linear, d.paint.metallic ? 8.0f : 0.0f);
        if (d.burnt > 0.0f) // scorched like the shell it came off (main.cpp's burnt cars): heat-browned, rusting through
            params = glm::vec4(glm::mix(glm::vec3(params), glm::vec3(0.085f, 0.06f, 0.042f), d.burnt * 0.94f),
                               float(d.burnt > 0.5f ? (1 << 22) : int(params.w))); // (light wear only: at its worst the peel and
                                                                                     // rust patches read as camouflage on a lone panel)
        if (d.wheel >= 0) {
            if (size_t(d.model) < wheelMeshes.size() && wheelMeshes[size_t(d.model)]) {
                const glm::quat flip = (d.wheel % 2) == 0 ? glm::quat(1, 0, 0, 0) : glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0));
                out.push_back({wheelMeshes[size_t(d.model)], glm::mat3_cast(rot * flip), pos});
            }
            continue;
        }
        DebrisMesh& dm = m_debris[d.id];
        dm.seen = true;
        if (!dm.mesh && dm.job.valid() && dm.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            MeshData md = dm.job.get();
            if (!md.indices.empty())
                dm.mesh = std::make_unique<redline::Mesh>(md);
        }
        if (!dm.mesh && !dm.job.valid()) {
            // A blast throws dozens of panels at once: a frame starts a few millisecond's worth of them, and the rest
            // follow over the next frames (vvslov's 12-26 dev room blasts: 95 ms of them in one frame). Each is
            // shaped on a thread of its own (a bumper with its grille, a quarter of a million corners, took ~60 ms).
            if (m_debrisSpentMs >= kDebrisBudgetMs)
                continue;
            if (!cutReady(d.model, 0, false, true))
                continue; // (drawn once its model's pieces are cut, a frame or two)
            const auto start = std::chrono::steady_clock::now();
            const Piece& piece = m_split[size_t(d.model)].parts[size_t(d.part)][0];
            const CarStructure& st = m_crashes.structure(d.model);
            const PartDef& def = st.parts[size_t(d.part)];
            std::vector<std::pair<uint16_t, glm::vec3>> moved; // node -> how far it was bent off its rest place
            moved.reserve(def.nodes.size());
            for (size_t j = 0; j < def.nodes.size() && j < d.nodes.size(); ++j)
                moved.emplace_back(def.nodes[j], d.nodes[j] - st.lattice.nodes[def.nodes[j]].rest);
            dm.job = std::async(std::launch::async, [data = piece.data, skin = piece.skin, moved = std::move(moved), centre = d.centre,
                                                     id = d.id, depth = panelDepth(def.kind)]() mutable {
                static std::mutex oneAtATime; // (one panel at a time, on one core, beside the cuts': see cutReady)
                std::lock_guard<std::mutex> turn(oneAtATime);
                return debrisShape(std::move(data), skin, moved, centre, id, depth);
            });
            m_debrisSpentMs += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        }
        if (dm.mesh)
            out.push_back({dm.mesh.get(), glm::mat3_cast(rot), pos, params});
    }
    for (auto it = m_debris.begin(); it != m_debris.end();)
        it = it->second.seen ? std::next(it) : m_debris.erase(it);
    // Glass and bits: tiny, so only near (one instanced mesh a kind keeps a big pile-up cheap).
    for (const Shard& sh : m_crashes.shards()) {
        const glm::vec3 d = sh.position - viewPos;
        if (glm::dot(d, d) > 70.0f * 70.0f)
            continue;
        const redline::Mesh* m = m_shardMesh[size_t(sh.kind)].get();
        if (!m)
            continue;
        const glm::vec4 params = sh.kind == ShardKind::Paint ? glm::vec4(sh.paint, 0.0f) : glm::vec4(0.0f);
        out.push_back({m, glm::mat3_cast(sh.rotation) * glm::mat3(sh.size), sh.position, params});
    }
    // Fuel on the road.
    for (const auto& c : cars) {
        if (!c->crash || c->crash->puddles.empty())
            continue;
        const auto& puddles = c->crash->puddles;
        for (size_t i = 0; i < puddles.size(); ++i) {
            if (glm::length(puddles[i] - viewPos) > 120.0f)
                continue;
            const float grow = 0.55f + 0.08f * float(std::min<size_t>(puddles.size() - i, 12));
            out.push_back({m_puddle.get(), glm::mat3(grow, 0, 0, 0, 1, 0, 0, 0, grow), puddles[i]});
        }
    }
}

void DamageView::endFrame()
{
    m_orphans.erase(std::remove_if(m_orphans.begin(), m_orphans.end(),
                                   [](BendJob& job) { return job.done.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }),
                    m_orphans.end());
    m_bendSpentMs = 0.0f;
    m_settleStarts = 0;
    m_bendBytes = 0;
    m_debrisSpentMs = 0.0f;
    for (auto it = m_cars.begin(); it != m_cars.end();) {
        if (!it->second.seen) {
            for (BendJob& job : it->second.jobs)
                if (job.done.valid())
                    m_orphans.push_back(std::move(job)); // (its future would wait for it on the spot)
            it = m_cars.erase(it);
            continue;
        }
        it->second.seen = false;
        ++it;
    }
}

} // namespace sandbox::softbody
