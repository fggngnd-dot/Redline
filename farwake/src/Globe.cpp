#include "Globe.h"

#include <glm/geometric.hpp>

namespace farwake {

Workers::Workers(int threads)
{
    for (int i = 0; i < threads; ++i)
        m_threads.emplace_back([this] { loop(); });
}
Workers::~Workers()
{
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
        m_jobs.clear();
    }
    m_wake.notify_all();
    for (std::thread& t : m_threads)
        t.join();
}
void Workers::run(std::function<void()> job, bool urgent)
{
    {
        std::lock_guard lock(m_mutex);
        if (urgent)
            m_jobs.push_front(std::move(job));
        else
            m_jobs.push_back(std::move(job));
    }
    m_wake.notify_one();
}
size_t Workers::waiting() const
{
    std::lock_guard lock(m_mutex);
    return m_jobs.size();
}
void Workers::loop()
{
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [&] { return m_stop || !m_jobs.empty(); });
            if (m_stop)
                return;
            job = std::move(m_jobs.front());
            m_jobs.pop_front();
        }
        job();
    }
}

namespace {
struct FaceAxes {
    glm::dvec3 n, u, v; // u x v = n: counter-clockwise from outside
};
const FaceAxes kFaces[6] = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},
                            {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}};
constexpr int kGrid = 32;
} // namespace

glm::dvec3 cubeToSphere(int face, double u, double v)
{
    const FaceAxes& f = kFaces[face]; // tan: squares near the corners stay nearly the size of the middle ones
    return glm::normalize(f.n + f.u * std::tan(u * kPi / 4.0) + f.v * std::tan(v * kPi / 4.0));
}
int sphereToCube(const glm::dvec3& d, double& u, double& v)
{
    int best = 0;
    double m = -1;
    for (int f = 0; f < 6; ++f)
        if (const double c = glm::dot(d, kFaces[f].n); c > m) {
            m = c;
            best = f;
        }
    u = std::atan(glm::dot(d, kFaces[best].u) / m) * 4.0 / kPi;
    v = std::atan(glm::dot(d, kFaces[best].v) / m) * 4.0 / kPi;
    return best;
}

Globe::Globe(const Planet& p, Workers& workers, const LookLayers& layers)
    : m_terrain(std::make_shared<Terrain>(p)), m_workers(workers), m_layers(layers)
{
    const double edge = p.radius * kPi / 2.0;
    m_deepest = std::clamp(int(std::ceil(std::log2(edge / (kGrid * 1.05)))), 4, 14);
    for (int f = 0; f < 6; ++f) { // the six faces, now: there is always something to draw
        Patch& r = patch({f, 0, 0, 0});
        float lo = 0, hi = 0;
        const Built b = build(*m_terrain, *m_edits, r.key, m_layers, lo, hi);
        r.ground = std::make_unique<redline::Mesh>(b.ground);
        if (!b.water.empty())
            r.water = std::make_unique<redline::Mesh>(b.water);
        r.lowest = lo;
        r.highest = hi;
        r.ready = true;
    }
}
Globe::~Globe() = default;

glm::dvec3 Globe::onGround(const glm::dvec3& at, double over) const
{
    const glm::dvec3 up = planet().up(at);
    return planet().center + up * (planet().radius + double(m_terrain->height(up, m_edits.get())) + over);
}

Globe::Patch& Globe::patch(const PatchKey& k)
{
    const auto [it, fresh] = m_patches.try_emplace(k.packed());
    Patch& p = it->second;
    if (fresh) {
        p.key = k;
        const double s = 2.0 / double(1u << k.level);
        const glm::dvec3 dir = cubeToSphere(k.face, -1.0 + (k.x + 0.5) * s, -1.0 + (k.y + 0.5) * s);
        p.center = dir * planet().radius;
        p.size = planet().radius * kPi / 2.0 / double(1u << k.level);
        const glm::dvec3 w = p.center - glm::floor(p.center / 2400.0) * 2400.0;
        p.offset = {glm::vec3(w), 0.0f};
        p.used = m_frame;
    }
    return p;
}

void Globe::request(Patch& p, bool urgent)
{
    if (p.building)
        return;
    p.building = true;
    p.stale = false;
    ++m_building;
    m_workers.run([terrain = m_terrain, edits = m_edits, key = p.key, layers = m_layers, inbox = m_inbox, version = m_version] {
        Finished f{key.packed(), std::make_shared<Built>(), 0, 0, version};
        *f.built = build(*terrain, *edits, key, layers, f.lowest, f.highest);
        std::lock_guard lock(inbox->mutex);
        inbox->done.push_back(std::move(f));
    }, urgent);
}

void Globe::setEdits(EditsPtr edits)
{
    m_edits = std::move(edits);
    ++m_version;
    for (auto& [k, p] : m_patches)
        p.stale = true;
}

void Globe::addEdit(const Edit& e)
{
    auto next = std::make_shared<Edits>(*m_edits);
    next->add(e);
    m_edits = next;
    ++m_version;
    for (auto& [k, p] : m_patches)
        if (glm::distance(p.center, e.at) < p.size * 0.75 + e.radius * 2.0 + 800.0 && p.size < 4000.0) {
            const double reach = p.size * 0.75 + e.radius * 2.2;
            const glm::dvec3 d = glm::normalize(e.at) * planet().radius - p.center;
            if (glm::length(d) < reach) {
                p.stale = true;
                if (p.ready && m_frame - p.used < 3)
                    request(p, true);
            }
        }
}

void Globe::collect(int most)
{
    std::vector<Finished> done;
    {
        std::lock_guard lock(m_inbox->mutex);
        const size_t n = std::min(size_t(most), m_inbox->done.size());
        done.assign(std::make_move_iterator(m_inbox->done.begin()), std::make_move_iterator(m_inbox->done.begin() + ptrdiff_t(n)));
        m_inbox->done.erase(m_inbox->done.begin(), m_inbox->done.begin() + ptrdiff_t(n));
    }
    for (Finished& f : done) {
        --m_building;
        const auto it = m_patches.find(f.key);
        if (it == m_patches.end())
            continue;
        Patch& p = it->second;
        p.building = false;
        p.ground = std::make_unique<redline::Mesh>(f.built->ground);
        p.water = f.built->water.empty() ? nullptr : std::make_unique<redline::Mesh>(f.built->water);
        p.lowest = f.lowest;
        p.highest = f.highest;
        p.ready = true;
    }
}

void Globe::show(Patch& p)
{
    p.used = m_frame;
    if (p.stale)
        request(p, true);
    m_shown.push_back(&p);
}

void Globe::visit(const PatchKey& k, const glm::dvec3& eye)
{
    Patch& p = patch(k);
    p.used = m_frame;
    // Over the horizon: nothing on it can be seen.
    const double R = planet().radius, top = 1800.0;
    const double de = glm::length(eye), half = p.size * 0.75;
    if (de > R * 0.98) {
        const double reach = std::acos(std::min(1.0, R / std::max(de, R))) + std::acos(R / (R + top));
        const double angle = std::acos(std::clamp(glm::dot(eye / de, p.center / R), -1.0, 1.0)) - half / R;
        if (angle > reach + 0.01)
            return;
    }
    const glm::dvec3 mid = p.center * (1.0 + double(p.lowest + p.highest) * 0.5 / R);
    const double away = std::max(glm::distance(eye, mid) - half * 0.6, 1.0);
    if (k.level < m_deepest && away < p.size * 1.9) {
        bool all = true;
        for (uint32_t c = 0; c < 4; ++c) {
            Patch& q = patch({k.face, k.level + 1, k.x * 2 + (c & 1), k.y * 2 + (c >> 1)});
            q.used = m_frame;
            if (!q.ready) {
                all = false;
                request(q, away < p.size * 0.8);
            }
        }
        if (all) {
            for (uint32_t c = 0; c < 4; ++c)
                visit({k.face, k.level + 1, k.x * 2 + (c & 1), k.y * 2 + (c >> 1)}, eye);
            return;
        }
    }
    show(p);
}

void Globe::draw(const glm::dvec3& eye, const Frame& frame, std::vector<redline::MeshInstance>& out)
{
    ++m_frame;
    collect(10);
    m_shown.clear();
    const glm::dvec3 rel = eye - planet().center;
    for (int f = 0; f < 6; ++f)
        visit({f, 0, 0, 0}, rel);
    const glm::mat3 turn = frame.rotToLocal(glm::dmat3(1.0));
    for (Patch* p : m_shown) {
        redline::MeshInstance i;
        i.mesh = p->ground.get();
        i.rotation = turn;
        i.position = frame.toLocal(planet().center + p->center);
        i.params = p->offset;
        if (p->size > 700.0)
            i.params.w = 16.0f; // far ground: casts no shadow
        out.push_back(i);
        if (p->water) {
            i.mesh = p->water.get();
            i.params.w = 16.0f;
            out.push_back(i);
        }
    }
    if (m_patches.size() > 1400)
        for (auto it = m_patches.begin(); it != m_patches.end();)
            it = it->second.key.level > 0 && !it->second.building && m_frame - it->second.used > 600 ? m_patches.erase(it) : std::next(it);
}

Globe::Built Globe::build(const Terrain& t, const Edits& e, const PatchKey& k, const LookLayers& layers, float& lowest, float& highest)
{
    const Planet& pl = t.planet();
    const double s = 2.0 / double(1u << k.level), R = pl.radius;
    const double cell = R * kPi / 2.0 / double(1u << k.level) / kGrid;
    const glm::dvec3 center = cubeToSphere(k.face, -1.0 + (k.x + 0.5) * s, -1.0 + (k.y + 0.5) * s) * R;
    constexpr int N = kGrid + 3; // one more all round, for the normals
    std::vector<glm::dvec3> dir(size_t(N * N));
    std::vector<float> h(size_t(N * N));
    lowest = 1e9f;
    highest = -1e9f;
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const size_t at = size_t(j * N + i);
            dir[at] = cubeToSphere(k.face, -1.0 + (k.x + double(i - 1) / kGrid) * s, -1.0 + (k.y + double(j - 1) / kGrid) * s);
            h[at] = t.height(dir[at], &e, float(cell));
            lowest = std::min(lowest, h[at]);
            highest = std::max(highest, h[at]);
        }
    Built b;
    auto& gv = b.ground.vertices;
    gv.reserve(size_t((kGrid + 1) * (kGrid + 5)));
    const float soil = float(layers.soil[size_t(std::clamp(pl.soilTexture, 0, 3))]);
    const bool wet = pl.sea != 0 && lowest < 0.5f;
    auto surface = [&](size_t at) { // under the sea, far off, sink it a little so the two never fight
        const float hh = wet && h[at] < 0 ? h[at] - float(cell) * 0.06f : h[at];
        return glm::vec3(dir[at] * (R + double(hh)) - center);
    };
    for (int j = 1; j <= kGrid + 1; ++j)
        for (int i = 1; i <= kGrid + 1; ++i) {
            const size_t at = size_t(j * N + i);
            const glm::vec3 du = surface(at + 1) - surface(at - 1), dv = surface(at + N) - surface(at - N);
            const glm::vec3 n = glm::normalize(glm::cross(du, dv));
            const float slope = 1.0f - glm::dot(n, glm::vec3(dir[at]));
            const GroundLook g = t.look(dir[at], h[at], slope, &e);
            gv.push_back({surface(at), n, g.color, float(redline::Material::PlanetGround), {g.rocky, g.glow}, soil});
        }
    auto id = [&](int i, int j) { return uint32_t(j * (kGrid + 1) + i); };
    auto& gi = b.ground.indices;
    for (int j = 0; j < kGrid; ++j)
        for (int i = 0; i < kGrid; ++i)
            gi.insert(gi.end(), {id(i, j), id(i + 1, j), id(i + 1, j + 1), id(i, j), id(i + 1, j + 1), id(i, j + 1)});
    // Skirts hide the cracks between patches of different sizes.
    auto skirt = [&](redline::MeshData& m, float drop) {
        auto edge = [&](auto at) {
            const uint32_t first = uint32_t(m.vertices.size());
            for (int i = 0; i <= kGrid; ++i) {
                redline::Vertex v = m.vertices[at(i)];
                v.position -= glm::vec3(glm::normalize(center + glm::dvec3(v.position))) * drop;
                m.vertices.push_back(v);
            }
            for (int i = 0; i < kGrid; ++i) {
                const uint32_t a = at(i), c = at(i + 1), d = first + uint32_t(i);
                m.indices.insert(m.indices.end(), {a, d, d + 1, a, d + 1, c});
            }
        };
        edge([&](int i) { return id(i, 0); });
        edge([&](int i) { return id(kGrid, i); });
        edge([&](int i) { return id(kGrid - i, kGrid); });
        edge([&](int i) { return id(0, kGrid - i); });
    };
    skirt(b.ground, float(cell) * 1.6f + 0.2f);
    for (const redline::Vertex& v : gv)
        b.ground.bounds.include(v.position);
    if (wet) {
        auto& wv = b.water.vertices;
        for (int j = 1; j <= kGrid + 1; ++j)
            for (int i = 1; i <= kGrid + 1; ++i) {
                const glm::dvec3& d = dir[size_t(j * N + i)];
                // Shallows are lighter: the water's colour is linear-in-sRGB like the ground's.
                const float deep = smooth(0.0f, -30.0f, h[size_t(j * N + i)]);
                const glm::vec3 c = pl.sea == 2 ? pl.water : glm::mix(glm::mix(pl.water, pl.shore, 0.35f), pl.water, deep);
                wv.push_back({glm::vec3(d * R - center), glm::vec3(d), c, float(redline::Material::Water), {pl.sea == 2 ? 1.0f : 0.0f, 0.0f}, -1.0f});
            }
        // Only where there is water under it.
        auto& wi = b.water.indices;
        for (int j = 0; j < kGrid; ++j)
            for (int i = 0; i < kGrid; ++i) {
                float low = 1e9f;
                for (int c = 0; c < 4; ++c)
                    low = std::min(low, h[size_t((j + 1 + (c >> 1)) * N + i + 1 + (c & 1))]);
                if (low < 0.3f)
                    wi.insert(wi.end(), {id(i, j), id(i + 1, j), id(i + 1, j + 1), id(i, j), id(i + 1, j + 1), id(i, j + 1)});
            }
        skirt(b.water, float(cell) * 0.4f);
        for (const redline::Vertex& v : wv)
            b.water.bounds.include(v.position);
    }
    return b;
}

} // namespace farwake
