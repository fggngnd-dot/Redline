#include "redline/Profiler.h"
#include "DamageView.h"
#include "../DoorCuts.h"
#include "../../OneOffCars.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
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

// Folds in crushed sheet metal: ridges whose height and slope we know exactly.
struct Crease {
    float height;
    glm::vec3 slope;
};
Crease crease(const glm::vec3& p)
{
    const glm::vec3 a1{17.0f, 9.0f, 13.0f}, a2{-11.0f, 21.0f, 7.5f};
    const float s1 = std::sin(glm::dot(p, a1) + 0.7f * std::sin(p.z * 5.0f)), c1 = std::cos(glm::dot(p, a1));
    const float s2 = std::sin(glm::dot(p, a2)), c2 = std::cos(glm::dot(p, a2));
    return {s1 * s2, c1 * s2 * a1 + s1 * c2 * a2};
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
        // The engine bay you see with the hood open or gone: block, rocker covers, radiator, battery.
        MeshBuilder mb;
        const glm::vec3 block{0.16f, 0.16f, 0.17f}, alloy{0.55f, 0.56f, 0.58f}, black{0.025f, 0.025f, 0.028f};
        mb.box({-0.28f, -0.22f, -0.3f}, {0.28f, 0.2f, 0.3f}, block, Material::Metal);
        mb.box({-0.24f, 0.2f, -0.26f}, {-0.04f, 0.28f, 0.26f}, alloy, Material::Metal);
        mb.box({0.04f, 0.2f, -0.26f}, {0.24f, 0.28f, 0.26f}, alloy, Material::Metal);
        mb.box({-0.55f, -0.2f, 0.48f}, {0.55f, 0.28f, 0.54f}, black, Material::Plain);  // radiator
        mb.box({0.34f, -0.05f, -0.2f}, {0.6f, 0.17f, 0.08f}, black, Material::Plain);   // battery
        mb.box({-0.62f, -0.3f, -0.5f}, {0.62f, -0.24f, 0.55f}, black, Material::Plain); // the bay's floor
        mb.cylinder({-0.4f, 0.0f, 0.0f}, 0.09f, 0.32f, alloy, Material::Metal);          // air box
        m_engine = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0, 0, 0}, {0.5f, 0.42f, 0.5f}, {0.86f, 0.87f, 0.88f}, Material::Plain, 10, 7);
        m_steam = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0, 0, 0}, {0.5f, 0.42f, 0.5f}, {0.11f, 0.11f, 0.115f}, Material::Plain, 10, 7);
        m_smoke = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A fuel puddle: a thin dark film with a sheen.
        MeshBuilder mb;
        mb.ellipsoid({0, 0, 0}, {0.42f, 0.006f, 0.42f}, {0.018f, 0.017f, 0.02f}, Material::Metal, 16, 3);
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

} // namespace

std::vector<int> pieceOfTriangles(const CarStructure& st, const CarShape& shape, const MeshData& src, bool glass, PieceStats* stats)
{
    const size_t triangles = src.indices.size() / 3;
    std::vector<int> pieceOf(triangles, -1);
    std::vector<float> area(triangles, 0.0f);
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
    std::optional<redline::profile::Scope> scope; // the profiler is main-thread only
    if (parallel)
        scope.emplace("car damage: split");
    cutInto(split, m_crashes.structure(model), md.shape, variantOf(md, variant), variant, parallel, doors.get());
    split.built[variant] = true; // (only once it's all cut)
    split.version[variant] = md.packVersion;
    split.doorGen[variant] = gen;
    split.stamp[variant] = ++m_stamps;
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
                         const DoorCut* doors)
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

bool DamageView::cutReady(int model, int variant, bool recut)
{
    Split& split = m_split[size_t(model)];
    const CarModelData& md = m_models[size_t(model)];
    // A handed-over car's real panels matched since it was cut (DoorCuts.h): cut again in the background, the
    // older cut standing meanwhile (recut true: the car's own draws; a wreck is bent over from the new pieces).
    const std::shared_ptr<const DoorCut> matched = doorsFor(model, variant);
    const bool doorsDue = split.built[variant] && split.version[variant] == md.packVersion && split.doorGen[variant] != (matched ? matched->generation : 0);
    if (doorsDue && !recut)
        return true;
    if (!md.lazyPack && !doorsDue) { // (cut at start-up by the prewarm thread: build() takes its lock, so this waits for it
        build(model, variant); // if it's cutting this one right now, and is free once it's done)
        return true;
    }
    const MeshData& src = variantOf(md, variant);
    std::shared_ptr<const DoorCut> doors = matched;
    const int gen = doors ? doors->generation : 0;
    if (split.built[variant] && ((split.version[variant] == md.packVersion && split.doorGen[variant] == gen) || src.empty()))
        return true;
    // A model read on demand (a handed-over car's detailed pack): cut on a thread of its own from a copy of
    // its mesh, so the first crash doesn't stall the frame (vvslov's 12-26 drive log: 66-123 ms "split" on
    // the main thread at each new model's first hit). Meanwhile an older cut, if any, still stands.
    Cut& job = m_cuts[size_t(model) * 3 + size_t(variant)];
    if (job.result.valid() && job.result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        Split fresh = job.result.get();
        std::lock_guard<std::mutex> guard(m_splitLocks[size_t(model)]);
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
        return true; // (if the pack changed again meanwhile, the next call cuts again)
    }
    if (!job.result.valid() && !src.empty()) {
        job.version = md.packVersion;
        job.doorGen = gen;
        const CarStructure* st = &m_crashes.structure(model);
        job.result = std::async(std::launch::async, [st, shape = md.shape, mesh = src, variant, doors]() {
            Split out;
            cutInto(out, *st, shape, mesh, variant, false, doors.get()); // (the worker pool belongs to the main thread)
            return out;
        });
    }
    return split.built[variant];
}

void DamageView::finishCuts()
{
    for (auto& [key, job] : m_cuts)
        if (job.result.valid()) {
            job.result.wait();
            cutReady(int(key / 3), int(key % 3), true); // (a door recut too: it was asked for, so it's taken)
        }
}

void DamageView::bendPiece(const Piece& piece, const CarStructure& st, const DamageSnapshot& snap,
                           const std::vector<Dent>& dents, int part, Bent& out, bool* shatteredOut, const Changes* changes)
{
    const MeshData& src = piece.data;
    // Only what changed since the last bend, when there is a last bend of this same piece to keep.
    const bool partSwung = changes && part >= 0 && size_t(part) < changes->parts.size() && changes->parts[size_t(part)];
    const Changes* only = changes && !changes->all && !partSwung && out.vertices.size() == src.vertices.size() && out.mesh ? changes : nullptr;
    out.vertices.resize(src.vertices.size());
    glm::mat3 rt(1.0f);
    glm::vec3 t(0.0f);
    if (part >= 0) {
        rt = glm::transpose(snap.partRot[size_t(part)]);
        t = snap.partPos[size_t(part)];
    }
    std::atomic<bool> shattered{false};
    WorkerPool::shared().parallelFor(src.vertices.size(), 4096, [&](size_t b, size_t e) {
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
                if (dist > 1e-4f)
                    n = glm::normalize(n - r / dist * (3.0f * d.depth * f / d.radius));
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
                n = glm::normalize(n - slope * amp * 0.85f);
                // Paint scraped and cracked off where it folded hardest.
                if (mat == Material::Paint && crumple > 0.25f && noise3(X * 3.0f) > 1.05f - crumple * 0.7f) {
                    v.material = float(Material::Metal);
                    v.color = {0.46f, 0.46f, 0.48f};
                    v.uv.x = 0.55f;
                }
            }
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
            v.position = x - src.origin;
            v.normal = n;
            out.vertices[i] = v;
        }
        if (broke)
            shattered = true;
        m_lastBendRedone += redone;
    });
    m_lastBendVertices += src.vertices.size();
    if (shatteredOut && shattered)
        *shatteredOut = true;
    const redline::Bounds bounds = boundsOf(out.vertices);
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

void DamageView::bend(const Car& car, CarMeshes& cm, int variant)
{
    redline::profile::Scope scope("car damage: bend");
    const auto start = std::chrono::steady_clock::now();
    m_lastBendRedone = 0;
    m_lastBendVertices = 0;
    const CarStructure& st = car.crash->structure();
    const DamageSnapshot& snap = car.crash->view();
    Split& split = m_split[size_t(car.model)];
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
    bendPiece(split.shell[size_t(variant)], st, snap, car.dents, -1, cm.shell[variant], nullptr, &changes);
    for (size_t p = 0; p < st.parts.size(); ++p) {
        bool shattered = false;
        bendPiece(split.parts[p][size_t(variant)], st, snap, car.dents, int(p), cm.parts[p][size_t(variant)],
                  variant == 1 ? &shattered : nullptr, &changes);
        if (shattered)
            cm.shattered[p] = true;
    }
    was.pos = snap.pos;
    was.grad = snap.grad;
    was.crumple = snap.crumple;
    was.partRot = snap.partRot;
    was.partPos = snap.partPos;
    was.dents = car.dents;
    cm.shapeVersion[variant] = snap.shapeVersion;
    cm.dentVersion[variant] = car.damageVersion;
    m_lastBendMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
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
        if (!cutReady(car.model, v, true)) {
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
        if (!cutReady(car.model, v, true)) {
            if (v == variants[0])
                return false; // its pieces are still being cut: the car is drawn as it was a moment longer
            continue;
        }
        const int cut = m_split[size_t(car.model)].stamp[v];
        if (cm.splitVersion[v] != cut) {
            // Bent from other pieces (its model's mesh came in since): start these over from the new ones.
            cm.shell[v] = {};
            for (auto& p : cm.parts)
                p[size_t(v)] = {};
            cm.splitVersion[v] = cut;
        }
        const bool stale = cm.shapeVersion[v] != snap.shapeVersion || cm.dentVersion[v] != car.damageVersion;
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
        out.push_back({m_engine.get(), r, pos + r * e});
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
        const bool smoke = h < 0.3f;
        const glm::vec3 top = snap.pos[st.engineFront] + glm::vec3(0.0f, 0.45f, 0.2f);
        const float seed = float(car.id) * 1.37f;
        const int puffs = smoke ? 12 : 8;
        const float rate = smoke ? 0.5f + (0.3f - h) * 2.0f : 0.35f + (0.6f - h);
        for (int i = 0; i < puffs; ++i) {
            const float life = smoke ? 4.5f : 2.6f;
            const float age = std::fmod(time + float(i) * life / float(puffs) + seed, life) / life;
            const glm::vec3 drift{std::sin(float(i) * 2.1f + seed) * age * 0.9f, age * (smoke ? 5.5f : 2.8f),
                                  -age * 1.2f + std::cos(float(i) * 1.3f) * age * 0.6f};
            const glm::vec3 at = pos + r * top + drift;
            const float size = (0.25f + age * (smoke ? 1.8f : 1.1f)) * rate * (1.0f - age * 0.45f);
            if (size < 0.04f)
                continue;
            // Flags 32 + 256: drawn see-through with soft edges, x = opacity, fading as the puff spreads.
            const float opacity = (smoke ? 0.85f : 0.6f) * (1.0f - age * age) * std::min(1.0f, age * 8.0f);
            out.push_back({(smoke ? m_smoke : m_steam).get(), glm::mat3(size * 1.3f), at, glm::vec4(opacity, 0, 0, 288)});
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
    case PartKind::BumperRear: return 0.05f; // the cover over its foam and beam
    case PartKind::Hood:
    case PartKind::Trunk: return 0.03f;      // skin on its inner frame
    default: return 0.07f;                   // a door: skin, frame, the window channel
    }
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
        const glm::vec4 params(d.paint.linear, d.paint.metallic ? 8.0f : 0.0f);
        if (d.wheel >= 0) {
            if (size_t(d.model) < wheelMeshes.size() && wheelMeshes[size_t(d.model)]) {
                const glm::quat flip = (d.wheel % 2) == 0 ? glm::quat(1, 0, 0, 0) : glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0));
                out.push_back({wheelMeshes[size_t(d.model)], glm::mat3_cast(rot * flip), pos});
            }
            continue;
        }
        DebrisMesh& dm = m_debris[d.id];
        dm.seen = true;
        if (!dm.mesh) {
            if (!cutReady(d.model, 0))
                continue; // (drawn once its model's pieces are cut, a frame or two)
            const Piece& piece = m_split[size_t(d.model)].parts[size_t(d.part)][0];
            const CarStructure& st = m_crashes.structure(d.model);
            const PartDef& def = st.parts[size_t(d.part)];
            MeshData md = piece.data;
            for (size_t i = 0; i < md.vertices.size(); ++i) {
                glm::vec3 x = md.vertices[i].position + piece.data.origin;
                glm::vec3 shift(0.0f);
                for (int k = 0; k < 4; ++k) {
                    const uint16_t node = piece.skin[i].node[size_t(k)];
                    for (size_t j = 0; j < def.nodes.size(); ++j)
                        if (def.nodes[j] == node)
                            shift += piece.skin[i].weight[size_t(k)] * (d.nodes[j] - st.lattice.nodes[node].rest);
                }
                md.vertices[i].position = x + shift - d.centre;
            }
            md.origin = glm::vec3(0.0f);
            giveThickness(md, panelDepth(def.kind));
            md.bounds = boundsOf(md.vertices);
            if (!md.indices.empty())
                dm.mesh = std::make_unique<redline::Mesh>(md);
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
    m_bendSpentMs = 0.0f;
    for (auto it = m_cars.begin(); it != m_cars.end();) {
        if (!it->second.seen) {
            it = m_cars.erase(it);
            continue;
        }
        it->second.seen = false;
        ++it;
    }
}

} // namespace sandbox::softbody
