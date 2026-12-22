#include "Awnings.h"

#include "../Night.h"

#include <algorithm>
#include <array>
#include <cstdio>

namespace deck::tokyo {

namespace {
constexpr float kDrawn = 205.0f, kMoving = 28.0f, kPatch = 26.0f;
constexpr float kOut = 1.0f, kFall = 0.45f, kValance = 0.20f; // an awning's reach, drop and hanging edge
constexpr float kCurtain = 0.58f;
constexpr int kRoofRows = 4, kEdgeRows = 3, kRows = kRoofRows + kEdgeRows + 1; // points down it; the fold is shared
constexpr int kCurtainRows = 5;
const float kSlope = std::sqrt(kOut * kOut + kFall * kFall);

int stripesOf(const Awning& a) { return a.kind == Awning::Kind::Curtain ? 4 : std::max(2, int((a.u1 - a.u0) / 0.35f)); }
int rowsOf(const Awning& a) { return a.kind == Awning::Kind::Curtain ? kCurtainRows : kRows; }
} // namespace

void Awnings::again()
{
    m_patches.clear();
    m_worst = 0.0f;
    m_torn = m_frame = 0;
}

void Awnings::build(Patch& p)
{
    Builder iron;
    std::vector<redline::Vertex> cloth;
    std::vector<uint32_t> index;
    auto skin = [](const glm::vec3& c) {
        redline::Vertex v{};
        v.color = c;
        v.material = float(redline::Material::Plain);
        v.normal = {0, 1, 0};
        return v;
    };
    for (One& o : p.all) {
        const Awning& a = o.a;
        const int n = stripesOf(a), rows = rowsOf(a);
        o.from = cloth.size();
        for (int k = 0; k < n; ++k) {
            const glm::vec3 c = a.kind == Awning::Kind::Curtain || k % 2 == 0 ? a.dye : glm::vec3(0.80f, 0.77f, 0.68f);
            for (int side = 0; side < 2; ++side) {
                const uint32_t base = uint32_t(cloth.size());
                for (int r = 0; r < rows; ++r)
                    for (int e = 0; e < 2; ++e)
                        cloth.push_back(skin(c * (side ? 0.8f : 1.0f)));
                for (int r = 0; r + 1 < rows; ++r) {
                    const uint32_t i = base + uint32_t(r) * 2;
                    if (side == 0)
                        index.insert(index.end(), {i, i + 2, i + 1, i + 1, i + 2, i + 3});
                    else
                        index.insert(index.end(), {i, i + 1, i + 2, i + 1, i + 3, i + 2});
                }
            }
        }
        // What holds it: a rail along the front, an arm at each end, a pole for the curtains.
        const Skin grey = paint({0.16f, 0.16f, 0.17f});
        auto at = [&](float u, float v, float d) { return a.wall.at(u, v, d) - p.middle; };
        if (a.kind == Awning::Kind::Shop) {
            iron.bar({at(a.u0, a.top - kFall - 0.02f, 0.05f + kOut), at(a.u1, a.top - kFall - 0.02f, 0.05f + kOut)}, 0.014f, grey, 6);
            for (float u : {a.u0 + 0.02f, a.u1 - 0.02f}) {
                iron.bar({at(u, a.top - 0.03f, 0.03f), at(u, a.top - kFall - 0.02f, 0.05f + kOut)}, 0.012f, grey, 6);
                iron.bar({at(u, a.top - kFall - 0.35f, 0.02f), at(u, a.top - kFall - 0.02f, 0.05f + kOut)}, 0.010f, grey, 6);
            }
        }
    }
    p.data = {};
    p.data.vertices = std::move(cloth);
    p.data.indices = std::move(index);
    const redline::MeshData& i = iron.data();
    const uint32_t base = uint32_t(p.data.vertices.size());
    p.data.vertices.insert(p.data.vertices.end(), i.vertices.begin(), i.vertices.end());
    for (uint32_t k : i.indices)
        p.data.indices.push_back(base + k);
    for (One& o : p.all)
        shape(p, o);
    // Room for a sheet streaming any way off the wall.
    p.data.bounds = {};
    for (const redline::Vertex& v : p.data.vertices) {
        p.data.bounds.include(v.position - glm::vec3(1.3f));
        p.data.bounds.include(v.position + glm::vec3(1.3f));
    }
    p.mesh = std::make_unique<redline::Mesh>(p.data);
}

void Awnings::shape(Patch& p, One& o)
{
    const Awning& a = o.a;
    const Frame& w = a.wall;
    const bool curtain = a.kind == Awning::Kind::Curtain;
    const int n = stripesOf(a), rows = rowsOf(a), across = curtain ? n * 2 : n + 1;
    const float seed = float(o.seed % 628u) * 0.01f, wide = (a.u1 - a.u0) / float(n);
    const glm::vec3 slope = glm::normalize(w.n * kOut - glm::vec3(0, kFall, 0)), lift = glm::normalize(w.n * kFall + glm::vec3(0, kOut, 0)), down{0, -1, 0};
    // Off its rail, the whole sheet lies along what the wind and its weight make between them.
    glm::vec3 air = o.blows * (glm::length(o.blows) * 0.075f);
    air -= w.n * std::min(glm::dot(air, w.n), 0.0f); // it can't go into the wall
    const glm::vec3 stream = glm::normalize(down + air + w.n * 0.12f), flutter = glm::normalize(glm::cross(w.t, stream) + glm::vec3(1e-4f));
    m_grid.resize(size_t(across * rows));
    for (int c = 0; c < across; ++c) {
        const float u = curtain ? a.u0 + wide * float(c / 2) + (c % 2 ? wide - 0.012f : 0.012f) : a.u0 + wide * float(c);
        for (int r = 0; r < rows; ++r) {
            glm::vec3 q;
            if (curtain) {
                const float s = kCurtain * float(r) / float(rows - 1), t = float(r) / float(rows - 1);
                const float swing = std::clamp(o.cloth.hang, -0.9f, 1.2f) + 1.4f * o.cloth.wave(t, float(c / 2) * 0.8f, seed);
                q = w.at(u, a.top, 0.035f) + (down * std::cos(swing) + w.n * std::sin(swing)) * s;
            } else {
                const bool edge = r > kRoofRows;
                const float t = float(std::min(r, kRoofRows)) / float(kRoofRows), hang = float(std::max(r - kRoofRows, 0)) / float(kEdgeRows);
                q = w.at(u, a.top, 0.05f) + slope * (kSlope * t) + lift * (std::sin(kPi * t) * (o.cloth.belly - 0.02f + 0.05f * o.cloth.wave(1.0f, u, seed)));
                if (edge) {
                    const float swing = std::clamp(o.cloth.hang, -0.7f, 1.5f) + 1.3f * o.cloth.wave(hang, u, seed);
                    q += (down * std::cos(swing) + w.n * std::sin(swing)) * (kValance * hang);
                }
                if (o.rip > 0.0f) {
                    const float s = kSlope * t + kValance * hang, far = s / (kSlope + kValance);
                    glm::vec3 loose = w.at(u, a.top, 0.05f) + stream * s + flutter * (0.75f * o.cloth.wave(far, u, seed));
                    loose += w.n * std::max(0.03f - glm::dot(loose - w.o, w.n), 0.0f);
                    q = glm::mix(q, loose, o.rip);
                }
            }
            m_grid[size_t(c * rows + r)] = q - p.middle;
        }
    }
    auto grid = [&](int c, int r) -> const glm::vec3& { return m_grid[size_t(c * rows + r)]; };
    size_t v = o.from;
    for (int k = 0; k < n; ++k) {
        const int c = curtain ? k * 2 : k;
        for (int side = 0; side < 2; ++side)
            for (int r = 0; r < rows; ++r) {
                // The fold at the rail stays sharp enough: each row leans on its neighbours.
                const glm::vec3 d = grid(c, std::min(r + 1, rows - 1)) - grid(c, std::max(r - 1, 0)), t = grid(c + 1, r) - grid(c, r);
                glm::vec3 normal = glm::cross(d, t);
                const float l = glm::length(normal);
                normal = l > 1e-8f ? normal / l : lift;
                for (int e = 0; e < 2; ++e, ++v) {
                    p.data.vertices[v].position = grid(c + e, r);
                    p.data.vertices[v].normal = side ? -normal : normal;
                }
            }
    }
}

void Awnings::update(float dt, const glm::vec3& eye, const glm::vec3& ahead, float hour)
{
    m_eye = eye;
    ++m_frame;
    if (m_worst == 0.0f)
        for (float t = kNightFrom; t < hour; t += 0.25f)
            m_worst = std::max(m_worst, weatherAt(t, 0.0f).wind);
    m_worst = std::max(m_worst, m_wind.mean());
    const int cx = int(std::floor(eye.x / kChunk)), cz = int(std::floor(eye.z / kChunk)), reach = int(kDrawn / kChunk) + 1;
    std::erase_if(m_patches, [&](const auto& p) { return std::abs(p.first.first - cx) > reach + 1 || std::abs(p.first.second - cz) > reach + 1; });
    for (int x = cx - reach; x <= cx + reach; ++x)
        for (int z = cz - reach; z <= cz + reach; ++z) {
            if (m_patches.count({x, z}))
                continue;
            const std::vector<Awning>* listed = awningsListed({x, z});
            if (!listed)
                continue;
            // Sorted into patches a few shops wide.
            std::map<std::pair<int, int>, Patch> by;
            for (const Awning& a : *listed) {
                const glm::vec3 m = a.wall.at((a.u0 + a.u1) * 0.5f, a.top, 0.5f);
                if (std::any_of(built.begin(), built.end(), [&](const glm::vec3& d) { return glm::distance(glm::vec2(d.x, d.z), glm::vec2(m.x, m.z)) < 2.8f; }))
                    continue;
                One o;
                o.a = a;
                o.seed = uint32_t(int(m.x * 16.0f)) * 2654435761u ^ uint32_t(int(m.z * 16.0f)) * 40503u;
                o.cloth.phase = float(o.seed % 400u) * 0.1f;
                Rng rng(uint64_t(o.seed) + 3u);
                // New canvas well laced holds in anything Tokyo gets; old canvas doesn't.
                o.tears = a.kind == Awning::Kind::Curtain ? 99.0f : rng.range(17.0f, 42.0f);
                const glm::vec3 s = m_wind.share(m + a.wall.n, m_wind.toward());
                if (m_worst * 1.4f * glm::length(s) > o.tears)
                    o.rip = 1.0f, ++m_torn;
                by[{int(std::floor(m.x / kPatch)), int(std::floor(m.z / kPatch))}].all.push_back(o);
            }
            std::vector<Patch>& out = m_patches[{x, z}];
            for (auto& [key, p] : by) {
                for (const One& o : p.all)
                    p.middle += o.a.wall.at((o.a.u0 + o.a.u1) * 0.5f, o.a.top, 0.5f) / float(p.all.size());
                out.push_back(std::move(p));
            }
        }
    // One mesh a frame, the nearest first; a few at the start, while the picture is still black.
    for (int k = m_frame < 60 ? 5 : 1; k > 0; --k) {
        Patch* next = nullptr;
        float nearest = kDrawn + 20.0f;
        for (auto& [key, patches] : m_patches)
            for (Patch& p : patches)
                if (const float far = glm::distance(p.middle, eye); !p.mesh && far < nearest)
                    nearest = far, next = &p;
        if (!next)
            break;
        build(*next);
    }
    for (auto& [key, patches] : m_patches)
        for (Patch& p : patches) {
            const float far = glm::distance(p.middle, eye);
            if (!p.mesh)
                continue;
            if (far > kMoving * 3.0f)
                p.live.reset();
            // Every frame close by, every third further off, not at all beyond that or behind you.
            const bool behind = far > 8.0f && glm::dot(p.middle - eye, ahead) < 0.0f;
            if (far > kMoving * 2.2f || ((far > kMoving || behind) && (m_frame + int(std::abs(p.middle.x))) % 3 != 0) || (behind && far > kMoving)) {
                ++p.stale;
                continue;
            }
            const float passed = dt * float(std::min(p.stale + 1, 3));
            p.stale = 0;
            for (One& o : p.all) {
                const Frame& w = o.a.wall;
                o.blows = m_wind.at(w.at((o.a.u0 + o.a.u1) * 0.5f, o.a.top - 0.2f, 0.8f));
                const float v = glm::length(o.blows), out = glm::dot(o.blows, w.n);
                // Wind along or up a wall gets under an awning and lifts it, whichever way it blows.
                o.cloth.step(passed, o.a.kind == Awning::Kind::Curtain ? out : 0.35f * v + 0.5f * out, v);
                if (o.rip > 0.0f)
                    o.rip = std::min(o.rip + passed * 3.0f, 1.0f);
                else if (v > o.tears) {
                    o.rip = 0.01f;
                    ++m_torn;
                    m_cues.push_back({"cloth/crack", w.at((o.a.u0 + o.a.u1) * 0.5f, o.a.top, 0.8f)});
                }
                shape(p, o);
            }
            if (!p.live)
                p.live = std::make_unique<redline::Mesh>(p.data, redline::MeshUsage::Dynamic);
            p.live->updateVertices(p.data.vertices, p.data.bounds);
        }
}

void Awnings::draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const
{
    for (const auto& [key, patches] : m_patches)
        for (const Patch& p : patches) {
            const float far = glm::distance(p.middle, eye);
            if (!p.mesh || far > kDrawn)
                continue;
            redline::MeshInstance i;
            i.mesh = p.live ? p.live.get() : p.mesh.get();
            i.position = p.middle;
            if (far > kDrawn - 25.0f)
                i.fade = std::max((kDrawn - far) / 25.0f, 0.01f);
            out.push_back(i);
        }
}

void Awnings::sound(Sound& s)
{
    for (const auto& [name, at] : m_cues)
        s.once(name, at, 0.8f, 9.0f);
    m_cues.clear();
    // The three nearest that are working hard.
    std::array<std::pair<float, const One*>, 3> near{};
    near.fill({1e9f, nullptr});
    for (const auto& [key, patches] : m_patches)
        for (const Patch& p : patches)
            if (glm::distance(p.middle, m_eye) < 40.0f)
                for (const One& o : p.all) {
                    const float loud = o.cloth.flap * (o.rip > 0.0f ? 1.6f : 0.6f), d = glm::distance(o.a.wall.at((o.a.u0 + o.a.u1) * 0.5f, o.a.top, 0.8f), m_eye) / std::max(loud, 0.05f);
                    if (loud > 0.12f && d < near[2].first) {
                        near[2] = {d, &o};
                        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                    }
                }
    for (const auto& [d, o] : near)
        if (o)
            s.from("cloth/flapping_1", o->seed, o->a.wall.at((o->a.u0 + o->a.u1) * 0.5f, o->a.top, 0.8f), std::min(o->cloth.flap * (o->rip > 0.0f ? 1.6f : 0.6f), 0.8f), 4.0f, 0.9f + 0.25f * float(o->seed % 97u) / 97.0f);
}

std::string Awnings::roll() const
{
    size_t n = 0, moving = 0, patches = 0, verts = 0;
    float torn = 1e9f;
    glm::vec3 there(0.0f);
    for (const auto& [key, all] : m_patches)
        for (const Patch& p : all) {
            n += p.all.size();
            ++patches;
            for (const One& o : p.all)
                if (const glm::vec3 at = o.a.wall.at((o.a.u0 + o.a.u1) * 0.5f, o.a.top, 6.0f); o.rip > 0.0f && glm::distance(at, m_eye) < torn)
                    torn = glm::distance(at, m_eye), there = at;
            if (glm::distance(p.middle, m_eye) < kMoving)
                moving += p.all.size(), verts += p.data.vertices.size();
        }
    char line[160];
    std::snprintf(line, sizeof line, "Awnings: %zu about in %zu patches, %zu moving (%zu vertices), %d torn, the nearest faces %.1f %.1f", n, patches, moving, verts, m_torn, double(there.x), double(there.z));
    return line;
}

} // namespace deck::tokyo
