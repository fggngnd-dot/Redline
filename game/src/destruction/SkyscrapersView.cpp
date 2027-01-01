// Drawing the towers that have woken (destruction/Skyscrapers.h): what still
// stands, storey by storey, with its broken faces open; the blocks coming
// down; the core left standing; the chunks; the rubble.

#include "destruction/Skyscrapers.h"

#include "Random.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <map>

namespace sandbox::destruction {

namespace {

const glm::vec3 kSlab{0.52f, 0.51f, 0.49f};     // the floor slab's broken edge
const glm::vec3 kRoom{0.09f, 0.085f, 0.08f};    // the dark inside of a gutted storey
const glm::vec3 kCeiling{0.3f, 0.29f, 0.28f};
const glm::vec3 kRubble{0.48f, 0.46f, 0.43f};

void quad(redline::MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, glm::vec3 col)
{
    const uint32_t first = uint32_t(m.vertices.size());
    for (const glm::vec3& p : {a, b, c, d}) {
        redline::Vertex v{};
        v.position = p;
        v.normal = n;
        v.color = col;
        v.material = float(redline::Material::Plain);
        v.layer = -1.0f;
        m.vertices.push_back(v);
    }
    // Wind it to face n.
    const bool flip = glm::dot(glm::cross(b - a, c - a), n) < 0.0f;
    const uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    for (int k = 0; k < 6; ++k)
        m.indices.push_back(first + (flip ? idx[5 - k] : idx[k]));
}

// The open face of a cell toward a neighbour that's gone: the slab's edge at
// the floor and the ceiling, the dark room between, a column at each end.
void openFace(redline::MeshData& m, const glm::vec3& lo, const glm::vec3& hi, int dir)
{
    // dir: 0 +X, 1 -X, 2 +Z, 3 -Z, 4 up (top), 5 down (underside).
    const float slab = 0.32f;
    if (dir == 4) {
        quad(m, {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}, {0, 1, 0}, kSlab * 0.9f);
        return;
    }
    if (dir == 5) {
        quad(m, {lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}, {0, -1, 0}, kCeiling);
        return;
    }
    glm::vec3 n(0.0f), a, b;
    float plane = 0.0f;
    if (dir < 2) {
        n.x = dir == 0 ? 1.0f : -1.0f;
        plane = dir == 0 ? hi.x : lo.x;
        a = {plane, 0.0f, lo.z};
        b = {plane, 0.0f, hi.z};
    } else {
        n.z = dir == 2 ? 1.0f : -1.0f;
        plane = dir == 2 ? hi.z : lo.z;
        a = {lo.x, 0.0f, plane};
        b = {hi.x, 0.0f, plane};
    }
    auto at = [&](const glm::vec3& p, float y, float in) { return glm::vec3(p.x, y, p.z) - n * in; };
    // Floor slab edge and the ceiling's.
    quad(m, at(a, lo.y, 0.0f), at(b, lo.y, 0.0f), at(b, lo.y + slab, 0.0f), at(a, lo.y + slab, 0.0f), n, kSlab);
    quad(m, at(a, hi.y - slab, 0.0f), at(b, hi.y - slab, 0.0f), at(b, hi.y, 0.0f), at(a, hi.y, 0.0f), n, kSlab * 0.95f);
    // The room behind, set back a little.
    quad(m, at(a, lo.y + slab, 0.6f), at(b, lo.y + slab, 0.6f), at(b, hi.y - slab, 0.6f), at(a, hi.y - slab, 0.6f), n, kRoom);
    // Its floor and ceiling up to the edge.
    quad(m, at(a, lo.y + slab, 0.0f), at(b, lo.y + slab, 0.0f), at(b, lo.y + slab, 0.6f), at(a, lo.y + slab, 0.6f), {0, 1, 0}, kCeiling);
    quad(m, at(a, hi.y - slab, 0.0f), at(b, hi.y - slab, 0.0f), at(b, hi.y - slab, 0.6f), at(a, hi.y - slab, 0.6f), {0, -1, 0}, kCeiling * 0.7f);
    // A column at each end of the bay.
    const glm::vec3 along = glm::normalize(b - a);
    for (const glm::vec3& p : {a, b}) {
        const glm::vec3 side = (p == a ? along : -along) * 0.5f;
        quad(m, at(p, lo.y + slab, 0.05f), at(p + side, lo.y + slab, 0.05f), at(p + side, hi.y - slab, 0.05f), at(p, hi.y - slab, 0.05f), n,
             kSlab * 0.85f);
    }
}

void appendSlice(redline::MeshData& m, const TowerSlice& sl)
{
    const uint32_t first = uint32_t(m.vertices.size());
    m.vertices.insert(m.vertices.end(), sl.vertices.begin(), sl.vertices.end());
    for (uint32_t i : sl.indices)
        m.indices.push_back(first + i);
}

// Is the neighbour of c in direction d part of the same piece?
int neighbour(const Skyscraper& s, int c, int d)
{
    const int i = c % s.gx, j = (c / s.gx) % s.gz, k = c / (s.gx * s.gz);
    const int di[6] = {1, -1, 0, 0, 0, 0}, dj[6] = {0, 0, 1, -1, 0, 0}, dk[6] = {0, 0, 0, 0, 1, -1};
    const int ii = i + di[d], jj = j + dj[d], kk = k + dk[d];
    if (ii < 0 || jj < 0 || kk < 0 || ii >= s.gx || jj >= s.gz || kk >= s.floors)
        return -1;
    return s.index(ii, jj, kk);
}

// Cells `in` (for which sameGroup(n) says whether a neighbour belongs with
// them) on storey k: their slices plus the faces left open.
template <typename Same>
redline::MeshData groupMesh(const Skyscraper& s, int k, Same sameGroup, bool wantCell(const Skyscraper&, int))
{
    redline::MeshData m;
    const int per = s.gx * s.gz;
    for (int col = 0; col < per; ++col) {
        const int c = k * per + col;
        if (!wantCell(s, c))
            continue;
        if (s.mesh && size_t(c) < s.mesh->cells.size())
            appendSlice(m, s.mesh->cells[size_t(c)]);
        glm::vec3 lo, hi;
        s.cellBox(c, lo, hi);
        for (int d = 0; d < 6; ++d) {
            const int n = neighbour(s, c, d);
            if (n < 0) {
                if (d == 5 && k > 0)
                    continue;
                continue; // the building's own outside: its facade is in the slice
            }
            if (s.cell[size_t(n)] == TowerCell::None)
                continue;
            if (sameGroup(n))
                continue;
            openFace(m, lo, hi, d);
        }
    }
    return m;
}

bool standingCell(const Skyscraper& s, int c) { return s.cell[size_t(c)] == TowerCell::Standing; }

} // namespace

redline::MeshData SkyscraperView::standingMesh(const Skyscraper& s, int k)
{
    return groupMesh(s, k, [&](int n) { return s.cell[size_t(n)] == TowerCell::Standing; }, standingCell);
}

redline::MeshData SkyscraperView::rubbleMesh(const Skyscraper& s)
{
    redline::MeshData m;
    Random r(hashOf(s.seed, 0x2B8B1E));
    const int per = s.gx * s.gz;
    // A heap on every bay that has rubble on it: a lumpy grid, highest in the middle.
    constexpr int kN = 5;
    for (int col = 0; col < per; ++col) {
        const float h = s.pile[size_t(col)];
        if (h < 0.15f || s.cell[size_t(col)] == TowerCell::Standing)
            continue;
        glm::vec3 lo, hi;
        s.cellBox(col, lo, hi);
        const float pad = 1.2f;
        lo.x -= pad;
        lo.z -= pad;
        hi.x += pad;
        hi.z += pad;
        glm::vec3 grid[kN + 1][kN + 1];
        for (int a = 0; a <= kN; ++a)
            for (int b = 0; b <= kN; ++b) {
                const float u = float(a) / kN, v = float(b) / kN;
                const float edge = std::min({u, 1.0f - u, v, 1.0f - v}) * 2.0f;
                const float y = h * std::min(1.0f, 0.25f + edge * 1.6f) * (0.75f + 0.5f * r.unit());
                grid[a][b] = {lo.x + (hi.x - lo.x) * u + r.range(-0.4f, 0.4f), y, lo.z + (hi.z - lo.z) * v + r.range(-0.4f, 0.4f)};
            }
        for (int a = 0; a < kN; ++a)
            for (int b = 0; b < kN; ++b) {
                const glm::vec3 p0 = grid[a][b], p1 = grid[a + 1][b], p2 = grid[a + 1][b + 1], p3 = grid[a][b + 1];
                glm::vec3 n = glm::cross(p3 - p0, p1 - p0);
                n = glm::length(n) > 1e-5f ? glm::normalize(n) : glm::vec3(0, 1, 0);
                if (n.y < 0.0f)
                    n = -n;
                const float g = 0.8f + 0.35f * r.unit();
                quad(m, p0, p1, p2, p3, n, kRubble * g);
            }
        // Lumps of slab sticking out of it.
        const int lumps = int(h * 2.0f) + 2;
        for (int l = 0; l < lumps; ++l) {
            const glm::vec3 c{r.range(lo.x, hi.x), r.range(0.2f, h * 0.9f), r.range(lo.z, hi.z)};
            const float sx = r.range(0.6f, 2.2f), sz = r.range(0.5f, 1.8f), sy = r.range(0.15f, 0.35f);
            const float tilt = r.range(-0.6f, 0.6f);
            const glm::vec3 up = glm::normalize(glm::vec3(tilt, 1.0f, r.range(-0.5f, 0.5f)));
            const glm::vec3 ax = glm::normalize(glm::cross(up, glm::vec3(0, 0, 1)));
            const glm::vec3 az = glm::cross(ax, up);
            const glm::vec3 col3 = kSlab * (0.85f + 0.3f * r.unit());
            const glm::vec3 t = c + up * sy, bt = c - up * sy;
            quad(m, t - ax * sx - az * sz, t + ax * sx - az * sz, t + ax * sx + az * sz, t - ax * sx + az * sz, up, col3);
            quad(m, t - ax * sx - az * sz, t + ax * sx - az * sz, bt + ax * sx - az * sz, bt - ax * sx - az * sz, -az, col3 * 0.8f);
            quad(m, t - ax * sx + az * sz, t + ax * sx + az * sz, bt + ax * sx + az * sz, bt - ax * sx + az * sz, az, col3 * 0.8f);
        }
    }
    // What spilled into the street: a slope out from the walls.
    if (s.spill > 0.15f) {
        const glm::vec2 half{(s.hi.x - s.lo.x) * 0.5f, (s.hi.y - s.lo.y) * 0.5f};
        const float out = std::min(14.0f, 2.0f + s.spill * 1.4f), h = s.spill * 0.7f;
        for (int side = 0; side < 4; ++side) {
            const int n = 8;
            for (int a = 0; a < n; ++a) {
                const float u0 = float(a) / n, u1 = float(a + 1) / n;
                auto at = [&](float u, float o, float y) {
                    // Along side `side` at u (0..1), o metres out, y up.
                    if (side == 0)
                        return glm::vec3(-half.x - o + (2 * half.x + 2 * o) * u, y, -half.y - o);
                    if (side == 1)
                        return glm::vec3(-half.x - o + (2 * half.x + 2 * o) * u, y, half.y + o);
                    if (side == 2)
                        return glm::vec3(-half.x - o, y, -half.y + 2 * half.y * u);
                    return glm::vec3(half.x + o, y, -half.y + 2 * half.y * u);
                };
                const float j0 = h * (0.7f + 0.6f * r.unit()), j1 = h * (0.7f + 0.6f * r.unit());
                const glm::vec3 nrm = side == 0 ? glm::vec3(0, 0.6f, -0.8f) : side == 1 ? glm::vec3(0, 0.6f, 0.8f) : side == 2 ? glm::vec3(-0.8f, 0.6f, 0) : glm::vec3(0.8f, 0.6f, 0);
                quad(m, at(u0, -0.5f, j0), at(u1, -0.5f, j1), at(u1, out * (0.8f + 0.4f * r.unit()), 0.02f), at(u0, out * (0.8f + 0.4f * r.unit()), 0.02f),
                     nrm, kRubble * (0.85f + 0.25f * r.unit()));
            }
        }
    }
    return m;
}

namespace {

redline::MeshInstance inst(const redline::Mesh* mesh, const glm::mat3& rotation, const glm::vec3& position, const glm::vec4& params = glm::vec4(0.0f))
{
    redline::MeshInstance i;
    i.mesh = mesh;
    i.rotation = rotation;
    i.position = position;
    i.params = params;
    return i;
}

std::unique_ptr<redline::Mesh> upload(redline::MeshData& md)
{
    if (md.indices.empty())
        return nullptr;
    md.bounds = {};
    for (const redline::Vertex& v : md.vertices)
        md.bounds.include(v.position);
    return std::make_unique<redline::Mesh>(md);
}

} // namespace

struct SkyscraperView::Impl {
    struct Storey {
        uint32_t version = 0;
        std::unique_ptr<redline::Mesh> mesh;
    };
    struct BlockMeshes {
        uint32_t version = 0;
        std::vector<std::unique_ptr<redline::Mesh>> storeys; // by storey
    };
    struct Tower {
        uint64_t seed = 0;
        std::vector<Storey> storeys;
        std::map<int, BlockMeshes> blocks;
        std::map<int, BlockMeshes> spires;
        uint32_t rubbleVersion = 0;
        std::unique_ptr<redline::Mesh> rubble;
        bool seen = false;
    };
    std::vector<Tower> towers;
    std::unique_ptr<redline::Mesh> chunk[3];
};

SkyscraperView::SkyscraperView() : m(std::make_unique<Impl>()) {}
SkyscraperView::~SkyscraperView() = default;

void SkyscraperView::clear() { m->towers.clear(); }

size_t SkyscraperView::meshCount() const
{
    size_t n = 0;
    for (const Impl::Tower& t : m->towers) {
        for (const auto& st : t.storeys)
            n += st.mesh ? 1 : 0;
        for (const auto& [id, b] : t.blocks)
            for (const auto& me : b.storeys)
                n += me ? 1 : 0;
        n += t.rubble ? 1 : 0;
    }
    return n;
}

void SkyscraperView::draw(const SkyscraperSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    for (Impl::Tower& t : m->towers)
        t.seen = false;
    if (!m->chunk[0]) {
        const glm::vec3 cols[3] = {{0.62f, 0.6f, 0.57f}, {0.45f, 0.44f, 0.42f}, {0.27f, 0.31f, 0.34f}};
        for (int k = 0; k < 3; ++k) {
            redline::MeshData box;
            for (int d = 0; d < 6; ++d) {
                glm::vec3 n(0.0f);
                n[d / 2] = (d & 1) ? -1.0f : 1.0f;
                const int a = (d / 2 + 1) % 3, b = (d / 2 + 2) % 3;
                glm::vec3 c = n;
                glm::vec3 ua(0.0f), ub(0.0f);
                ua[a] = 1.0f;
                ub[b] = 1.0f;
                quad(box, c - ua - ub, c + ua - ub, c + ua + ub, c - ua + ub, n, cols[k]);
            }
            m->chunk[k] = upload(box);
        }
    }
    for (const auto& tp : system.towers()) {
        const Skyscraper& s = *tp;
        if (s.phase != Skyscraper::Phase::Live && s.phase != Skyscraper::Phase::Down)
            continue;
        const float dist = glm::distance(glm::vec2(viewPos.x, viewPos.z), glm::vec2(s.origin.x, s.origin.z));
        if (dist > 4000.0f)
            continue;
        Impl::Tower* t = nullptr;
        for (Impl::Tower& k : m->towers)
            if (k.seed == s.seed)
                t = &k;
        if (!t) {
            m->towers.push_back({});
            t = &m->towers.back();
            t->seed = s.seed;
        }
        t->seen = true;
        if (t->storeys.size() != size_t(s.floors))
            t->storeys.resize(size_t(s.floors));
        const glm::vec4 world(0.0f, 0.0f, 0.0f, 64.0f); // lit windows on the city's grid, like the city's own mesh
        // What stands, storey by storey.
        for (int k = 0; k < s.floors; ++k) {
            Impl::Storey& st = t->storeys[size_t(k)];
            if (st.version != s.storeyVersion[size_t(k)]) {
                st.version = s.storeyVersion[size_t(k)];
                redline::MeshData md = standingMesh(s, k);
                st.mesh = upload(md);
            }
            if (st.mesh)
                out.push_back(inst(st.mesh.get(), glm::mat3(1.0f), s.origin, world));
        }
        // The falling blocks.
        for (size_t bi = 0; bi < s.blocks.size(); ++bi) {
            const TowerBlock& b = s.blocks[bi];
            Impl::BlockMeshes& bm = t->blocks[int(bi)];
            if (b.done) {
                bm.storeys.clear();
                continue;
            }
            if (bm.version != b.version || bm.storeys.empty()) {
                bm.version = b.version;
                const int id = int(bi);
                {
                    bm.storeys.clear();
                    bm.storeys.resize(size_t(s.floors));
                    for (int k = b.lowest; k < s.floors; ++k) {
                        redline::MeshData md;
                        const int per = s.gx * s.gz;
                        for (int col = 0; col < per; ++col) {
                            const int c = k * per + col;
                            if (s.cell[size_t(c)] != TowerCell::Falling || s.owner[size_t(c)] != id)
                                continue;
                            if (s.mesh)
                                appendSlice(md, s.mesh->cells[size_t(c)]);
                            glm::vec3 lo, hi;
                            s.cellBox(c, lo, hi);
                            for (int d = 0; d < 6; ++d) {
                                const int n = neighbour(s, c, d);
                                if (n < 0 || s.cell[size_t(n)] == TowerCell::None)
                                    continue;
                                if (s.cell[size_t(n)] == TowerCell::Falling && s.owner[size_t(n)] == id)
                                    continue;
                                openFace(md, lo, hi, d);
                            }
                        }
                        bm.storeys[size_t(k)] = upload(md);
                    }
                }
            }
            const glm::mat4 tr = blockTransform(s, b);
            const glm::mat3 rot(tr);
            // Mesh positions are in the tower frame: world = tr * local.
            for (const auto& me : bm.storeys)
                if (me)
                    out.push_back(inst(me.get(), rot, glm::vec3(tr[3]), world));
        }
        // The core left standing (and going over).
        for (size_t si = 0; si < s.spires.size(); ++si) {
            const TowerSpire& sp = s.spires[si];
            if (!sp.falling || sp.down)
                continue;
            Impl::BlockMeshes& bm = t->spires[int(si)];
            if (bm.storeys.empty()) {
                redline::MeshData md;
                for (int c : sp.cells) {
                    if (s.mesh)
                        appendSlice(md, s.mesh->cells[size_t(c)]);
                    glm::vec3 lo, hi;
                    s.cellBox(c, lo, hi);
                    for (int d = 0; d < 6; ++d) {
                        const int n = neighbour(s, c, d);
                        if (n < 0 || std::find(sp.cells.begin(), sp.cells.end(), n) != sp.cells.end())
                            continue;
                        if (s.cell[size_t(n)] == TowerCell::None)
                            continue;
                        openFace(md, lo, hi, d);
                    }
                }
                if (auto me = upload(md))
                    bm.storeys.push_back(std::move(me));
            }
            const glm::mat4 tr = spireTransform(s, sp);
            for (const auto& me : bm.storeys)
                out.push_back(inst(me.get(), glm::mat3(tr), glm::vec3(tr[3]), world));
        }
        // Rubble.
        if (t->rubbleVersion != s.rubbleVersion) {
            t->rubbleVersion = s.rubbleVersion;
            redline::MeshData md = rubbleMesh(s);
            t->rubble = upload(md);
        }
        if (t->rubble)
            out.push_back(inst(t->rubble.get(), glm::mat3(1.0f), s.origin));
        // Chunks (close up only).
        if (dist < 600.0f)
            for (size_t ci = 0; ci < s.chunks.size(); ++ci) {
                const TowerChunk& ch = s.chunks[ci];
                const int kind = ch.colour.b > ch.colour.r ? 2 : (ch.colour.r > 0.55f ? 0 : 1);
                const glm::mat3 r = glm::mat3_cast(ch.rotation) * glm::mat3(glm::scale(glm::mat4(1.0f), ch.half));
                out.push_back(inst(m->chunk[kind].get(), r, ch.position));
            }
    }
    m->towers.erase(std::remove_if(m->towers.begin(), m->towers.end(), [](const Impl::Tower& t) { return !t.seen; }), m->towers.end());
}

} // namespace sandbox::destruction
