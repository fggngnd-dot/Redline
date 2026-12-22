#include "Expressway.h"

#include "Wall.h"

#include <redline/Log.h>
#include <redline/Mesh.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <array>
#include <functional>
#include <queue>
#include <set>

namespace deck::tokyo {
using namespace finish;
using redline::Material;

namespace {
constexpr float kTop = kDeck[0];
constexpr float kSlipHalf = 2.75f, kSlipLong = 104.0f, kMergeLong = 46.0f;
constexpr float kStep = 3.0f;      // metres between cross-sections
constexpr float kTurnRoom = 13.0f; // clear deck beyond the end of the barrier
const glm::vec2 kShiba{-1816.0f, 1861.0f}, kNorth{-244.0f, 959.0f}, kNorthBack{-237.0f, 963.0f}, kWest{-2300.0f, 1782.0f};

glm::vec2 rightOf(glm::vec2 t) { return {-t.y, t.x}; }
glm::vec3 up(glm::vec2 p, float y) { return {p.x, y, p.y}; }

// Through every surveyed point, without the corners.
Way smooth(const std::vector<glm::vec2>& p)
{
    Way w;
    const int n = int(p.size());
    for (int i = 0; i + 1 < n; ++i) {
        const glm::vec2 b = p[size_t(i)], c = p[size_t(i + 1)], a = i > 0 ? p[size_t(i - 1)] : b * 2.0f - c, d = i + 2 < n ? p[size_t(i + 2)] : c * 2.0f - b;
        // Centripetal Catmull-Rom: no loops where the points crowd.
        const float t1 = std::sqrt(glm::distance(a, b)), t2 = t1 + std::sqrt(glm::distance(b, c)), t3 = t2 + std::sqrt(glm::distance(c, d));
        const int steps = std::max(1, int(glm::distance(b, c) / kStep + 0.5f));
        for (int k = i ? 1 : 0; k <= steps; ++k) {
            const float t = glm::mix(t1, t2, float(k) / float(steps));
            const glm::vec2 a1 = (a * (t1 - t) + b * t) / t1, a2 = (b * (t2 - t) + c * (t - t1)) / (t2 - t1), a3 = (c * (t3 - t) + d * (t - t2)) / (t3 - t2);
            const glm::vec2 b1 = (a1 * (t2 - t) + a2 * t) / t2, b2 = (a2 * (t3 - t) + a3 * (t - t1)) / (t3 - t1);
            w.add((b1 * (t2 - t) + b2 * (t - t1)) / (t2 - t1));
        }
    }
    return w;
}
} // namespace

void Way::add(glm::vec2 p)
{
    if (!points.empty() && glm::distance(points.back(), p) < 0.02f)
        return;
    along.push_back(points.empty() ? 0.0f : along.back() + glm::distance(points.back(), p));
    points.push_back(p);
}

glm::vec2 Way::at(float s, glm::vec2* dir) const
{
    const size_t k = std::clamp<size_t>(size_t(std::upper_bound(along.begin(), along.end(), s) - along.begin()), 1, points.size() - 1);
    const glm::vec2 a = points[k - 1], b = points[k], t = (b - a) / (along[k] - along[k - 1]);
    if (dir) { // turning evenly between the points
        const glm::vec2 before = k > 1 ? glm::normalize(a - points[k - 2]) : t, after = k + 1 < points.size() ? glm::normalize(points[k + 1] - b) : t;
        const float u = std::clamp((s - along[k - 1]) / (along[k] - along[k - 1]), 0.0f, 1.0f);
        *dir = glm::normalize(glm::mix(glm::normalize(before + t), glm::normalize(t + after), u));
    }
    return a + t * (s - along[k - 1]);
}

float Way::nearest(glm::vec2 p, float* off) const
{
    float best = 1e18f, s = 0.0f;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const glm::vec2 a = points[i], d = points[i + 1] - a;
        const float u = std::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0f, 1.0f);
        const glm::vec2 r = p - (a + d * u);
        if (const float q = glm::dot(r, r); q < best) {
            best = q;
            s = along[i] + u * (along[i + 1] - along[i]);
            if (off)
                *off = std::sqrt(q) * (glm::dot(r, rightOf(d)) < 0.0f ? -1.0f : 1.0f);
        }
    }
    return s;
}

Expressway::Expressway(City& city) : m_city(city)
{
    // Which decks hang together with the one at Shiba.
    const auto& raised = city.raised;
    auto key = [](glm::vec2 p) { return std::pair{int(std::lround(p.x)), int(std::lround(p.y))}; };
    std::map<std::pair<int, int>, std::vector<int>> at;
    for (size_t i = 0; i < raised.size(); ++i)
        if (raised[i].kind == 0)
            for (const glm::vec2& p : raised[i].points)
                at[key(p)].push_back(int(i));
    std::set<int> mine;
    std::vector<int> todo;
    float best = 1e9f;
    for (const glm::vec2& near : {kShiba, kNorth, kNorthBack}) {
        int first = -1;
        best = 1e9f;
        for (size_t i = 0; i < raised.size(); ++i)
            if (raised[i].kind == 0)
                for (size_t k = 0; k + 1 < raised[i].points.size(); ++k) {
                    const glm::vec2 a = raised[i].points[k], d = raised[i].points[k + 1] - a;
                    const float q = glm::distance(near, a + d * std::clamp(glm::dot(near - a, d) / glm::dot(d, d), 0.0f, 1.0f));
                    if (q < best) {
                        best = q;
                        first = int(i);
                    }
                }
        if (first >= 0)
            todo.push_back(first);
    }
    while (!todo.empty()) {
        const int i = todo.back();
        todo.pop_back();
        if (!mine.insert(i).second)
            continue;
        for (const glm::vec2& p : raised[size_t(i)].points)
            for (int o : at[key(p)])
                todo.push_back(o);
    }
    // The shortest way along them, the way the traffic will run.
    auto route = [&](glm::vec2 from, glm::vec2 to) {
        std::map<std::pair<int, int>, std::vector<std::pair<glm::vec2, float>>> next;
        std::map<std::pair<int, int>, glm::vec2> where;
        for (int i : mine)
            for (size_t k = 0; k < raised[size_t(i)].points.size(); ++k) {
                const glm::vec2 p = raised[size_t(i)].points[k];
                where[key(p)] = p;
                if (k + 1 < raised[size_t(i)].points.size())
                    next[key(p)].push_back({raised[size_t(i)].points[k + 1], glm::distance(p, raised[size_t(i)].points[k + 1])});
            }
        auto closest = [&](glm::vec2 p) {
            std::pair<int, int> k{};
            float d = 1e9f;
            for (const auto& [n, q] : where)
                if (glm::distance(p, q) < d) {
                    d = glm::distance(p, q);
                    k = n;
                }
            return k;
        };
        const auto a = closest(from), b = closest(to);
        std::map<std::pair<int, int>, float> cost{{a, 0.0f}};
        std::map<std::pair<int, int>, std::pair<int, int>> by;
        std::priority_queue<std::pair<float, std::pair<int, int>>, std::vector<std::pair<float, std::pair<int, int>>>, std::greater<>> q;
        q.push({0.0f, a});
        while (!q.empty()) {
            const auto [c, n] = q.top();
            q.pop();
            if (n == b)
                break;
            if (c > cost[n])
                continue;
            for (const auto& [p, l] : next[n])
                if (const auto it = cost.find(key(p)); it == cost.end() || c + l < it->second) {
                    cost[key(p)] = c + l;
                    by[key(p)] = n;
                    q.push({c + l, key(p)});
                }
        }
        std::vector<glm::vec2> way;
        if (!cost.count(b))
            return way;
        for (auto n = b;; n = by[n]) {
            way.push_back(where[n]);
            if (n == a)
                break;
        }
        std::reverse(way.begin(), way.end());
        return way;
    };
    const auto there = route({-2300.0f, 1778.0f}, kNorth), home = route(kNorthBack, kWest);
    if (there.size() < 3 || home.size() < 3) {
        redline::log::error("The Shiba expressway doesn't join up");
        m_out.add(kShiba);
        m_out.add(kNorth);
        m_back.add(kNorthBack);
        m_back.add(kWest);
        m_slip = m_out;
        return;
    }
    m_out = smooth(there);
    m_back = smooth(home);
    std::set<std::pair<int, int>> used;
    for (const auto* w : {&there, &home})
        for (const glm::vec2& p : *w)
            used.insert(key(p));
    m_decks.push_back({m_out, true});
    m_decks.push_back({m_back, true});
    for (int i : mine) {
        const auto& p = raised[size_t(i)].points;
        if (!std::all_of(p.begin(), p.end(), [&](glm::vec2 q) { return used.count(key(q)) > 0; }))
            m_decks.push_back({smooth(p), false});
        for (size_t s = 0; s + 1 < p.size(); ++s)
            if (City::Cell* c = city.cellFor((p[s] + p[s + 1]) * 0.5f))
                std::erase(c->raisedPieces, std::pair{i, int(s)});
    }
    m_turn = m_out.length() - kTurnRoom;

    // The slip road: from the pavement on the far side of the big crossing at
    // Shiba, up beside the deck and into it.
    const float street = m_out.nearest({-1774.0f, 1876.0f});
    m_mergeFrom = street + kSlipLong - kMergeLong;
    m_mergeTo = street + kSlipLong;
    m_cross = m_mergeTo + 6.0f;
    for (float s = 0.0f; s <= kSlipLong; s += 2.0f) {
        glm::vec2 t;
        const glm::vec2 p = m_out.at(street + s, &t);
        const float in = glm::smoothstep(kSlipLong - kMergeLong + 8.0f, kSlipLong, s);
        m_slip.add(p - rightOf(t) * glm::mix(kHalf + kSlipHalf + 0.25f, 1.2f, in));
    }
    // What stands in its way on the ground goes.
    for (float s = -6.0f; s < kSlipLong; s += 3.0f) {
        const glm::vec2 p = m_slip.at(s);
        for (float x : {-6.0f, 6.0f})
            for (float z : {-6.0f, 6.0f})
                if (City::Cell* c = city.cellFor(p + glm::vec2(x, z))) {
                    std::erase_if(c->sets, [&](const City::Set& q) { return glm::distance(glm::vec2(q.at.x, q.at.z), p) < 4.2f; });
                    std::erase_if(c->blocks, [&](const City::Block& q) { return glm::distance(q.at, p) < 4.0f + glm::length(q.half); });
                    std::erase_if(c->posts, [&](int q) { return glm::distance(city.posts[size_t(q)].at, p) < 4.2f; });
                }
        city.clear(p, 3.6f);
    }
    for (const Way* w : {&m_out, &m_back})
        for (float s = 20.0f; s < w->length() - 8.0f; s += 36.0f) {
            glm::vec2 t;
            const glm::vec2 p = w->at(s, &t), l = -rightOf(t);
            if (w == &m_out && s > m_mergeFrom - 4.0f && s < m_mergeTo + 4.0f)
                continue;
            m_lamps.push_back({up(p + l * (kHalf - 0.10f), kTop + 0.85f), up(-l, 0.0f), int(s / 36.0f) % 2 == 0});
        }
}

float Expressway::slipHeight(float s) const
{
    // Eased in at the foot and out at the top: a 1:9 climb between.
    const float u = std::clamp(s / (kSlipLong - kMergeLong + 22.0f), 0.0f, 1.0f), ease = 0.16f;
    const float raw = u < ease ? u * u / (2.0f * ease) : u > 1.0f - ease ? (1.0f - ease) - (1.0f - u) * (1.0f - u) / (2.0f * ease) : u - ease * 0.5f;
    return kPave + 0.02f + (kTop - kPave - 0.02f) * raw / (1.0f - ease);
}

bool Expressway::on(const glm::vec3& p) const
{
    if (p.y < kTop - 1.0f)
        return false;
    float a = 0.0f, b = 0.0f;
    m_out.nearest({p.x, p.z}, &a);
    m_back.nearest({p.x, p.z}, &b);
    return std::min(std::abs(a), std::abs(b)) < kHalf + 0.5f;
}

// Two decks in one are one deck: no wall down the middle of it.
bool Expressway::gapAt(const Deck& d, float s, float side) const
{
    glm::vec2 t;
    const glm::vec2 p = d.way.at(s, &t), edge = p + rightOf(t) * side * (kHalf - 0.1f);
    const bool goes = &d == &m_decks[0], comes = &d == &m_decks[1];
    if (goes && side < 0.0f && s > m_mergeFrom && s < m_mergeTo - 2.0f)
        return true;
    if ((goes || comes) && side > 0.0f) { // through the barrier: by the slip road, and at the turn
        const float o = goes ? s : m_out.nearest(p);
        return (o > m_cross && o < m_cross + 17.0f) || o > m_turn;
    }
    if (!d.route)
        for (size_t k = 0; k < 2; ++k) {
            float off = 0.0f;
            m_decks[k].way.nearest(edge, &off);
            if (std::abs(off) < kHalf + 0.15f)
                return true;
        }
    for (const Deck& o : m_decks) {
        if (&o == &d || (d.route && !o.route) || (d.route && o.route))
            continue;
        float off = 0.0f;
        const float q = o.way.nearest(edge, &off);
        if (q > 0.5f && q < o.way.length() - 0.5f && std::abs(off) < kHalf - 0.25f)
            return true;
    }
    return false;
}

void Expressway::ribbon(const Deck& d, bool solid, bool fine, std::map<std::pair<int, int>, Builder>& into) const
{
    const Finishes& f = finishes();
    const Skin top{glm::vec3(0.62f), Material::Asphalt, f.asphalt}, wall = tex(f.concrete, glm::vec3(0.92f)), dark = tex(f.concrete, glm::vec3(0.55f));
    const Skin white{{0.80f, 0.79f, 0.74f}, Material::Asphalt, -1}, steel = metal({0.42f, 0.41f, 0.40f}, 0.45f);
    const Way& w = d.way;
    const bool goes = &d == &m_decks[0];
    float pier = 6.0f;
    for (float s = 0.0f; s < w.length() - 0.05f;) {
        const float e = std::min(w.length(), s + (solid || fine ? kStep : kStep * 2.0f)), mid = (s + e) * 0.5f, l = e - s;
        glm::vec2 t0, t1, tm;
        const glm::vec2 a = w.at(s, &t0), b = w.at(e, &t1), m = w.at(mid, &tm), r0 = rightOf(t0), r1 = rightOf(t1);
        bool hidden = false;
        if (!d.route)
            for (size_t k = 0; k < 2 && !hidden; ++k) {
                float off = 0.0f;
                m_decks[k].way.nearest(m, &off);
                hidden = std::abs(off) < kHalf * 0.7f;
            }
        Builder& g = into[{int(std::floor(m.x / kChunk)), int(std::floor(m.y / kChunk))}];
        auto across = [&](float x0, float x1, float y, const Skin& k, bool down = false) {
            const glm::vec3 p[4] = {up(a + r0 * x0, y), up(b + r1 * x0, y), up(b + r1 * x1, y), up(a + r0 * x1, y)};
            const glm::vec3 n(0, down ? -1.0f : 1.0f, 0);
            const auto q = uint32_t(g.vertexCount());
            for (const glm::vec3& v : p)
                g.put(v, n, k, {v.x, -v.z});
            if (down) {
                g.addTriangle(q, q + 1, q + 2);
                g.addTriangle(q, q + 2, q + 3);
            } else {
                g.addTriangle(q, q + 2, q + 1);
                g.addTriangle(q, q + 3, q + 2);
            }
        };
        if (!hidden) {
            across(-kHalf, kHalf, kTop, top);
            if (!solid)
                across(-2.6f, 2.6f, kTop - 1.35f, dark, true);
            for (float side : {-1.0f, 1.0f}) {
                const bool open = gapAt(d, mid, side);
                // The cross-section on this side, outermost first: a haunch under the edge, the
                // parapet with its sloped inner face. x outward, y over the deck.
                std::vector<glm::vec2> line{{2.6f, -1.35f}, {kHalf, -0.42f}, {kHalf, 0.0f}};
                if (!open)
                    line = {{2.6f, -1.35f}, {kHalf, -0.42f}, {kHalf + 0.03f, 0.82f}, {kHalf - 0.17f, 0.82f}, {kHalf - 0.22f, 0.28f}, {kHalf - 0.34f, 0.0f}};
                if (solid)
                    line = open ? std::vector<glm::vec2>{} : std::vector<glm::vec2>{{kHalf + 0.03f, -0.5f}, {kHalf + 0.03f, 1.0f}, {kHalf - 0.17f, 1.0f}, {kHalf - 0.24f, 0.0f}};
                float v = 0.0f;
                for (size_t i = 0; i + 1 < line.size(); ++i) {
                    const glm::vec2 p = line[i], q = line[i + 1], dir = q - p;
                    const float h = glm::length(dir);
                    const glm::vec2 out = glm::vec2(dir.y, -dir.x) / h;
                    const glm::vec3 n = up(rightOf(tm) * side * out.x, out.y);
                    const glm::vec3 c[4] = {up(a + r0 * side * p.x, kTop + p.y), up(b + r1 * side * p.x, kTop + p.y), up(b + r1 * side * q.x, kTop + q.y), up(a + r0 * side * q.x, kTop + q.y)};
                    const auto o = uint32_t(g.vertexCount());
                    for (int k = 0; k < 4; ++k)
                        g.put(c[k], n, wall, {(k == 1 || k == 2) ? e : s, -(v + (k > 1 ? h : 0.0f))});
                    if (side > 0.0f) {
                        g.addTriangle(o, o + 2, o + 1);
                        g.addTriangle(o, o + 3, o + 2);
                    } else {
                        g.addTriangle(o, o + 1, o + 2);
                        g.addTriangle(o, o + 2, o + 3);
                    }
                    v += h;
                }
                if (!solid && !open) {
                    if (fine) { // a steel rail on the wall
                        const glm::vec2 o = glm::vec2(kHalf - 0.07f, 0.0f);
                        g.bar({up(a + r0 * side * o.x, kTop + 1.06f), up(b + r1 * side * o.x, kTop + 1.06f)}, 0.032f, steel, 6);
                        g.bar({up(a + r0 * side * o.x, kTop + 0.80f), up(a + r0 * side * o.x, kTop + 1.06f)}, 0.024f, steel, 5);
                    }
                    if (d.route)
                        across(side > 0 ? 3.42f : -3.54f, side > 0 ? 3.54f : -3.42f, kTop + 0.007f, white); // the edge line
                }
            }
            if (!solid && d.route) {
                if (std::fmod(s, 12.0f) < 6.0f - 0.01f)
                    across(-0.07f, 0.07f, kTop + 0.007f, white);
                if (fine && std::fmod(s, 27.0f) < kStep - 0.01f) { // an expansion joint
                    const glm::vec2 q = t0 * 0.09f;
                    auto V = [&](glm::vec2 p) { return up(p, kTop + 0.006f); };
                    g.quad4(V(a + r0 * 3.8f), V(a + q + r0 * 3.8f), V(a + q - r0 * 3.8f), V(a - r0 * 3.8f), {0, 1, 0}, steel, 0.09f, 7.6f);
                }
            }
        }
        // A pier: one column with a spreading head, wherever there is no street to block.
        if ((pier -= l) <= 0.0f) {
            const City::Near road = m_city.nearestRoad(m, 5);
            const bool clear = road.road < 0 || road.distance > m_city.roads[size_t(road.road)].width * 0.5f + 1.1f;
            if (hidden)
                pier = 6.0f;
            else if (clear) {
                pier = 24.0f;
                const glm::vec2 r = rightOf(tm);
                auto ring = [&](float x, float z, float y) { return std::array<glm::vec3, 4>{up(m - r * x - tm * z, y), up(m + r * x - tm * z, y), up(m + r * x + tm * z, y), up(m - r * x + tm * z, y)}; };
                const float low = m_city.overWater(m) ? kSea - 3.0f : -0.3f;
                const std::array<std::array<glm::vec3, 4>, 4> rings{ring(0.85f, 0.62f, low), ring(0.85f, 0.62f, kTop - 3.1f), ring(2.7f, 0.72f, kTop - 1.95f), ring(2.7f, 0.72f, kTop - 1.34f)};
                for (size_t i = 0; i + 1 < rings.size(); ++i)
                    for (size_t k = 0; k < 4; ++k) {
                        const glm::vec3 &p = rings[i][k], &q = rings[i][(k + 1) % 4], &q2 = rings[i + 1][(k + 1) % 4], &p2 = rings[i + 1][k];
                        glm::vec3 n = glm::normalize(glm::cross(q - p, p2 - p));
                        const bool flip = glm::dot(n, (p + q) * 0.5f - up(m, p.y)) < 0.0f;
                        if (flip)
                            g.quad4(q, p, p2, q2, -n, wall, glm::distance(p, q), glm::distance(p, p2));
                        else
                            g.quad4(p, q, q2, p2, n, wall, glm::distance(p, q), glm::distance(p, p2));
                    }
            }
        }
        s = e;
    }
    if (!d.route)
        return;
    // Where the work stops, a wall across; and at the turn the two decks are one.
    for (float s : {0.0f, w.length()}) {
        glm::vec2 t;
        const glm::vec2 p = w.at(s, &t), r = rightOf(t), in = s > 0.0f ? -t : t;
        Builder& g = into[{int(std::floor(p.x / kChunk)), int(std::floor(p.y / kChunk))}];
        const Frame q = s > 0.0f ? Frame::between(p + r * (kHalf + 0.6f), p - r * (kHalf + 0.6f)) : Frame::between(p - r * (kHalf + 0.6f), p + r * (kHalf + 0.6f));
        const float way = glm::dot(glm::vec2(q.n.x, q.n.z), in) > 0.0f ? 1.0f : -1.0f;
        g.bar3(q, 0, q.length, kTop - 1.3f, kTop + 1.0f, way > 0 ? 0.0f : -0.3f, way > 0 ? 0.3f : 0.0f, wall);
    }
    if (goes)
        for (const auto& [from, to] : {std::pair{m_cross, m_cross + 17.0f}, std::pair{m_turn, w.length()}})
            for (float s = from; s < to - 0.05f; s += 1.0f) {
                const float e = std::min(to, s + 1.0f);
                glm::vec2 t0, t1;
                const glm::vec2 a = w.at(s, &t0), b = w.at(e, &t1);
                auto far = [&](glm::vec2 p) {
                    glm::vec2 t;
                    const glm::vec2 q = m_back.at(m_back.nearest(p), &t);
                    return q + rightOf(t) * (kHalf - 0.3f);
                };
                const glm::vec2 a0 = a + rightOf(t0) * (kHalf - 0.3f), b0 = b + rightOf(t1) * (kHalf - 0.3f), a1 = far(a0), b1 = far(b0);
                if (glm::dot(a1 - a0, rightOf(t0)) < 0.02f)
                    continue; // they already touch
                Builder& g = into[{int(std::floor(a.x / kChunk)), int(std::floor(a.y / kChunk))}];
                const auto q = uint32_t(g.vertexCount());
                for (const glm::vec2& p : {a0, b0, b1, a1})
                    g.put(up(p, kTop - 0.001f), {0, 1, 0}, top, {p.x, -p.y});
                g.addTriangle(q, q + 2, q + 1);
                g.addTriangle(q, q + 3, q + 2);
            }
}

void Expressway::slipRoad(bool solid, bool fine, std::map<std::pair<int, int>, Builder>& into) const
{
    const Finishes& f = finishes();
    const Skin top{glm::vec3(0.62f), Material::Asphalt, f.asphalt}, wall = tex(f.concrete, glm::vec3(0.92f)), white{{0.80f, 0.79f, 0.74f}, Material::Asphalt, -1};
    for (float s = -1.6f; s < kSlipLong - 0.05f; s += 2.0f) {
        const float e = std::min(kSlipLong, s + 2.0f);
        glm::vec2 t0, t1;
        const glm::vec2 a = m_slip.at(s, &t0), b = m_slip.at(e, &t1), r0 = rightOf(t0), r1 = rightOf(t1);
        const float y0 = s < 0.0f ? 0.0f : slipHeight(s), y1 = slipHeight(e), mid = (s + e) * 0.5f;
        Builder& g = into[{int(std::floor(a.x / kChunk)), int(std::floor(a.y / kChunk))}];
        const bool merging = mid > kSlipLong - kMergeLong;
        // Where it runs into the deck it is a hair lower, and the deck covers it.
        const float drop = merging ? 0.004f : 0.0f;
        auto across = [&](float x0, float x1, float lift, const Skin& k) {
            const auto q = uint32_t(g.vertexCount());
            const glm::vec3 n = glm::normalize(glm::vec3(-(y1 - y0) * t0.x, e - s, -(y1 - y0) * t0.y));
            for (const glm::vec3& v : {up(a + r0 * x0, y0 + lift), up(b + r1 * x0, y1 + lift), up(b + r1 * x1, y1 + lift), up(a + r0 * x1, y0 + lift)})
                g.put(v, n, k, {v.x, -v.z});
            g.addTriangle(q, q + 2, q + 1);
            g.addTriangle(q, q + 3, q + 2);
        };
        across(-kSlipHalf, kSlipHalf + (merging ? 0.6f : 0.0f), -drop, top);
        if (!solid && s > 2.0f)
            across(-2.42f, -2.30f, 0.007f, white);
        for (float side : {-1.0f, 1.0f}) {
            if (s < 0.0f)
                continue;
            const float x = side * kSlipHalf;
            float off = 0.0f;
            m_out.nearest((a + b) * 0.5f + r0 * x, &off);
            if (side > 0.0f && merging)
                continue; // it opens onto the deck
            if (side < 0.0f && off > -kHalf + 0.05f)
                continue; // the deck's own wall has taken over
            const Frame w = side > 0.0f ? Frame::between(a + r0 * x, b + r1 * x) : Frame::between(b + r1 * x, a + r0 * x);
            const float l0 = side > 0.0f ? y0 : y1, l1 = side > 0.0f ? y1 : y0, lip = 0.82f, thick = 0.2f;
            const float under = std::max(y0, y1) < 2.6f ? -0.2f : -1e9f; // solid at the foot, a slab higher up
            const float b0 = std::max(under, l0 - 1.1f), b1 = std::max(under, l1 - 1.1f);
            const float bottom0 = under > -1.0f ? -0.2f : b0, bottom1 = under > -1.0f ? -0.2f : b1;
            const float L = w.length;
            g.quad4(w.at(0, bottom0, 0), w.at(L, bottom1, 0), w.at(L, l1 + lip, 0), w.at(0, l0 + lip, 0), w.n, wall, L, l0 + lip - bottom0);
            g.quad4(w.at(L, l1 - 0.01f, -thick), w.at(0, l0 - 0.01f, -thick), w.at(0, l0 + lip, -thick), w.at(L, l1 + lip, -thick), -w.n, wall, L, lip);
            g.quad4(w.at(0, l0 + lip, 0), w.at(L, l1 + lip, 0), w.at(L, l1 + lip, -thick), w.at(0, l0 + lip, -thick), {0, 1, 0}, wall, L, thick);
            if (s < 0.5f)
                g.quad4(w.at(side > 0 ? 0.0f : L, -0.2f, -thick), w.at(side > 0 ? 0.0f : L, -0.2f, 0), w.at(side > 0 ? 0.0f : L, (side > 0 ? l0 : l1) + lip, 0), w.at(side > 0 ? 0.0f : L, (side > 0 ? l0 : l1) + lip, -thick),
                        up(-t0, 0), wall, thick, lip);
            if (fine)
                g.bar({w.at(0, l0 + lip + 0.24f, -0.1f), w.at(L, l1 + lip + 0.24f, -0.1f)}, 0.03f, metal({0.42f, 0.41f, 0.40f}, 0.45f), 6);
        }
        if (!solid && std::min(y0, y1) > 1.2f) { // its underside, and columns
            const glm::vec3 c[4] = {up(a - r0 * kSlipHalf, y0 - 1.1f), up(b - r1 * kSlipHalf, y1 - 1.1f), up(b + r1 * kSlipHalf, y1 - 1.1f), up(a + r0 * kSlipHalf, y0 - 1.1f)};
            g.quad4(c[0], c[1], c[2], c[3], {0, -1, 0}, tex(f.concrete, glm::vec3(0.5f)), 2.0f, 2 * kSlipHalf);
        }
        if (std::min(y0, y1) > 2.4f && int(s + 100.0f) % 14 < 2 && !merging)
            for (float x : {-1.6f, 1.6f}) {
                const glm::vec2 p = a + r0 * x;
                g.turned(up(p, -0.2f), {{0.36f, 0.0f}, {0.36f, y0 - 0.95f}, {0.0f, y0 - 0.95f}}, wall, solid ? 8 : 18);
            }
    }
}

void Expressway::furniture(std::map<std::pair<int, int>, Builder>& into) const
{
    const Skin pole = metal({0.50f, 0.51f, 0.50f}, 0.5f), shell = paint({0.30f, 0.33f, 0.34f});
    auto at = [&](const glm::vec3& p) -> Builder& { return into[{int(std::floor(p.x / kChunk)), int(std::floor(p.z / kChunk))}]; };
    for (const Lamp& l : m_lamps) { // a tapered pole with a cobra's neck, 8 m up
        Builder& g = at(l.at);
        g.turned(l.at - glm::vec3(0, 0.05f, 0), {{0.17f, 0.0f}, {0.17f, 0.04f}, {0.085f, 0.06f}, {0.05f, 6.6f}, {0.0f, 6.62f}}, pole, 12);
        const glm::vec3 t = l.at + glm::vec3(0, 6.5f, 0);
        g.bar({t, t + glm::vec3(0, 0.7f, 0) + l.toRoad * 0.18f, t + glm::vec3(0, 1.2f, 0) + l.toRoad * 0.75f, t + glm::vec3(0, 1.35f, 0) + l.toRoad * 1.7f}, 0.042f, pole, 8);
        const glm::vec3 head = t + glm::vec3(0, 1.36f, 0) + l.toRoad * 2.0f;
        g.ellipsoid(head, {0.20f + 0.18f * std::abs(l.toRoad.x), 0.085f, 0.20f + 0.18f * std::abs(l.toRoad.z)}, shell.color, Material::Plain, 14, 8);
        if (l.lit)
            g.ellipsoid(head - glm::vec3(0, 0.05f, 0), {0.13f + 0.12f * std::abs(l.toRoad.x), 0.065f, 0.13f + 0.12f * std::abs(l.toRoad.z)}, glm::vec3(1.5f, 1.75f, 1.65f), Material::Emissive, 12, 6);
    }
}

void Expressway::solid(redline::physics::PhysicsWorld& physics) const
{
    if (m_decks.empty())
        return;
    std::map<std::pair<int, int>, Builder> parts;
    for (const Deck& d : m_decks)
        ribbon(d, true, false, parts);
    slipRoad(true, false, parts);
    JPH::TriangleList tris;
    for (auto& [k, g] : parts) {
        const redline::MeshData& m = g.data();
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            JPH::Float3 v[3];
            for (size_t c = 0; c < 3; ++c) {
                const glm::vec3 p = m.vertices[m.indices[i + c]].position;
                v[c] = JPH::Float3(p.x, p.y, p.z);
            }
            tris.push_back(JPH::Triangle(v[0], v[1], v[2]));
        }
    }
    const auto shape = JPH::MeshShapeSettings(tris).Create();
    if (shape.HasError())
        redline::log::error(std::string("Expressway: ") + shape.GetError().c_str());
    else
        physics.addStatic(shape.Get(), glm::vec3(0.0f));
}

void Expressway::upload(redline::physics::PhysicsWorld& physics)
{
    if (m_decks.empty())
        return;
    solid(physics);
    std::map<std::pair<int, int>, Builder> fine, far;
    for (const Deck& d : m_decks) {
        ribbon(d, false, true, fine);
        ribbon(d, false, false, far);
    }
    slipRoad(false, true, fine);
    slipRoad(false, false, far);
    furniture(fine);
    for (auto& [k, g] : fine) {
        Chunk c;
        c.middle = {(float(k.first) + 0.5f) * kChunk, kTop, (float(k.second) + 0.5f) * kChunk};
        redline::MeshData n = std::move(g.data()), w = std::move(far[k].data());
        for (redline::MeshData* m : {&n, &w}) { // round their own middle, for an instance to put back
            for (redline::Vertex& v : m->vertices)
                v.position -= c.middle;
            m->bounds.min -= c.middle;
            m->bounds.max -= c.middle;
        }
        c.near = std::make_unique<redline::Mesh>(n);
        if (!w.indices.empty())
            c.far = std::make_unique<redline::Mesh>(w);
        m_chunks.push_back(std::move(c));
    }
}

void Expressway::draw(const glm::vec3& eye, float, float nightLights, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const
{
    for (const Chunk& c : m_chunks) {
        const float d = std::max(std::abs(eye.x - c.middle.x), std::abs(eye.z - c.middle.z)) - kChunk * 0.5f;
        if (d > 1600.0f)
            continue;
        redline::MeshInstance i;
        i.mesh = d < 190.0f || !c.far ? c.near.get() : c.far.get();
        i.position = c.middle;
        out.push_back(i);
    }
    if (nightLights > 0.02f)
        for (const Lamp& l : m_lamps) {
            const float d = glm::distance(l.at, eye);
            if (!l.lit || d > 210.0f)
                continue;
            redline::LocalLight q; // mercury vapour: a cold blue-green white
            q.position = l.at + glm::vec3(0, 7.65f, 0) + l.toRoad * 2.0f;
            q.direction = {0, -1, 0};
            q.color = glm::vec3(0.74f, 1.0f, 0.90f) * (30.0f * nightLights * (1.0f - glm::smoothstep(150.0f, 210.0f, d)));
            q.radius = 26.0f;
            q.cosOuter = 0.24f;
            q.cosInner = 0.80f;
            lights.push_back(q);
        }
}

} // namespace deck::tokyo
