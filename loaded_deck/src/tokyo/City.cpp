#include "City.h"

#include <redline/Log.h>

#include <algorithm>
#include <cstring>
#include <fstream>

namespace deck::tokyo {

namespace {
struct Reader {
    std::vector<char> d;
    size_t at = 0;
    bool ok = true;
    template <class T> T get()
    {
        T v{};
        if (at + sizeof(T) > d.size()) {
            ok = false;
            return v;
        }
        std::memcpy(&v, d.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
    glm::vec2 point()
    {
        const float x = get<float>(), z = get<float>();
        return {x, z};
    }
    uint32_t section(const char* tag)
    {
        ok = ok && at + 4 <= d.size() && std::memcmp(d.data() + at, tag, 4) == 0;
        at += 4;
        return ok ? get<uint32_t>() : 0;
    }
};
int cellOf(float v) { return int(std::floor(v / kChunk)); }
} // namespace

bool City::load(const std::string& file)
{
    std::ifstream in(file, std::ios::binary);
    Reader r;
    r.d.assign(std::istreambuf_iterator<char>(in), {});
    if (r.d.size() < 8 || std::memcmp(r.d.data(), "TKY1", 4) != 0) {
        redline::log::error("No city: " + file);
        return false;
    }
    r.at = 4;
    minCell = glm::ivec2(1 << 20);
    maxCell = -minCell;
    for (uint32_t n = r.section("GRND"); n-- && r.ok;) {
        const int x = r.get<int16_t>(), z = r.get<int16_t>();
        const auto kind = r.get<uint8_t>();
        const auto count = r.get<uint32_t>();
        auto& g = m_cells[key(x, z)].ground[std::min<int>(kind, 2)];
        for (uint32_t i = 0; i < count / 2 && r.ok; ++i)
            g.push_back(r.point());
        minCell = glm::min(minCell, glm::ivec2(x, z));
        maxCell = glm::max(maxCell, glm::ivec2(x, z));
    }
    for (uint32_t n = r.section("EDGE"); n-- && r.ok;) {
        Edge e;
        e.a = r.point();
        e.b = r.point();
        e.kind = r.get<uint8_t>();
        const glm::vec2 m = (e.a + e.b) * 0.5f;
        m_cells[key(cellOf(m.x), cellOf(m.y))].edges.push_back(e);
    }
    for (uint32_t n = r.section("LOTS"); n-- && r.ok;) {
        Lot l;
        l.district = District(std::min<int>(r.get<uint8_t>(), 6));
        l.kind = r.get<uint8_t>();
        l.height = r.get<float>();
        const int count = r.get<uint8_t>();
        for (int i = 0; i < count; ++i) {
            l.points.push_back(r.point());
            l.street.push_back(r.get<float>());
            l.middle += l.points.back() / float(count);
        }
        l.seed = uint32_t(lots.size()) * 2654435761u + 12345u;
        m_cells[key(cellOf(l.middle.x), cellOf(l.middle.y))].lots.push_back(int(lots.size()));
        lots.push_back(std::move(l));
    }
    for (uint32_t n = r.section("ROAD"); n-- && r.ok;) {
        Road q;
        q.cls = r.get<uint8_t>();
        const int f = r.get<uint8_t>();
        q.oneWay = f & 1;
        q.tram = f & 2;
        q.bridge = f & 4;
        q.width = r.get<float>();
        for (int i = r.get<uint8_t>(); i > 0; --i)
            q.name += r.get<char>();
        for (int i = r.get<uint16_t>(); i > 0; --i)
            q.points.push_back(r.point());
        roads.push_back(std::move(q));
    }
    for (uint32_t n = r.section("HIGH"); n-- && r.ok;) {
        Raised q;
        q.kind = r.get<uint8_t>();
        q.width = r.get<float>();
        for (int i = r.get<uint16_t>(); i > 0; --i)
            q.points.push_back(r.point());
        raised.push_back(std::move(q));
    }
    if (!r.ok) {
        redline::log::error("The city file is cut short: " + file);
        return false;
    }
    for (size_t i = 0; i < roads.size(); ++i)
        for (size_t s = 0; s + 1 < roads[i].points.size(); ++s) {
            const glm::vec2 m = (roads[i].points[s] + roads[i].points[s + 1]) * 0.5f;
            m_cells[key(cellOf(m.x), cellOf(m.y))].roadPieces.push_back({int(i), int(s)});
        }
    for (size_t i = 0; i < raised.size(); ++i)
        for (size_t s = 0; s + 1 < raised[i].points.size(); ++s) {
            const glm::vec2 m = (raised[i].points[s] + raised[i].points[s + 1]) * 0.5f;
            m_cells[key(cellOf(m.x), cellOf(m.y))].raisedPieces.push_back({int(i), int(s)});
        }
    placePosts();
    return true;
}

const City::Cell* City::cell(redline::ChunkCoord c) const
{
    const auto it = m_cells.find(key(c.x, c.z));
    return it == m_cells.end() ? nullptr : &it->second;
}

City::Near City::nearestRoad(glm::vec2 p, int maxClass) const
{
    Near best;
    const int cx = cellOf(p.x), cz = cellOf(p.y);
    for (int ring = 0; ring <= 6 && best.distance > float(ring - 1) * kChunk; ++ring)
        for (int x = cx - ring; x <= cx + ring; ++x)
            for (int z = cz - ring; z <= cz + ring; ++z) {
                if (std::max(std::abs(x - cx), std::abs(z - cz)) != ring)
                    continue;
                const Cell* c = cell({x, z});
                if (!c)
                    continue;
                for (auto [ri, s] : c->roadPieces) {
                    const Road& r = roads[size_t(ri)];
                    if (r.cls > maxClass)
                        continue;
                    const glm::vec2 a = r.points[size_t(s)], d = r.points[size_t(s) + 1] - a;
                    const float l2 = std::max(glm::dot(d, d), 1e-6f), t = glm::clamp(glm::dot(p - a, d) / l2, 0.0f, 1.0f);
                    const glm::vec2 q = a + d * t;
                    const float dist = glm::length(p - q);
                    if (dist < best.distance)
                        best = {ri, s, q, d / std::sqrt(l2), dist};
                }
            }
    return best;
}

std::vector<City::Pier> City::piers(int which, int s) const
{
    std::vector<Pier> out;
    const Raised& r = raised[size_t(which)];
    const glm::vec2 a = r.points[size_t(s)], b = r.points[size_t(s) + 1];
    const float l = glm::length(b - a), every = r.kind ? 9.0f : 17.0f;
    if (l < 0.05f)
        return out;
    const glm::vec2 t = (b - a) / l, right{-t.y, t.x};
    const glm::vec2 x = right * (r.kind ? (r.width * 0.5f + 0.3f) * 0.85f : 0.8f), z = t * (r.kind ? 1.1f : 0.6f);
    const int n = int(l / every);
    for (int k = 0; k <= n; ++k) {
        const glm::vec2 m = a + t * (l * (float(k) + 0.5f) / float(n + 1));
        if (l < every && int(std::floor((m.x + m.y) * 0.7f / every)) % 2)
            continue;
        for (float along : {0.0f, 1.5f, -1.5f, 3.0f, -3.0f, 4.5f, -4.5f}) // here, or a little further along
            if (!inTheRoad(m + t * along, x, z, 0.4f)) {
                out.push_back({m + t * along, x, z});
                break;
            }
    }
    return out;
}

bool City::inTheRoad(glm::vec2 m, glm::vec2 x, glm::vec2 z, float room) const
{
    const float reach = glm::length(x) + glm::length(z);
    const int cx = cellOf(m.x), cz = cellOf(m.y);
    for (int i = cx - 2; i <= cx + 2; ++i)
        for (int j = cz - 2; j <= cz + 2; ++j)
            if (const Cell* c = cell({i, j}))
                for (auto [ri, s] : c->roadPieces) {
                    const Road& r = roads[size_t(ri)];
                    if (r.cls >= 6)
                        continue;
                    const glm::vec2 a = r.points[size_t(s)], d = r.points[size_t(s) + 1] - a;
                    const float l2 = std::max(glm::dot(d, d), 1e-6f), half = r.width * 0.5f + room;
                    auto off = [&](glm::vec2 p) { return glm::length(p - a - d * glm::clamp(glm::dot(p - a, d) / l2, 0.0f, 1.0f)); };
                    if (off(m) > half + reach)
                        continue;
                    const int n = 1 + int(glm::length(x));
                    for (int u = -n; u <= n; ++u)
                        for (float v : {-1.0f, 0.0f, 1.0f})
                            if (off(m + x * (float(u) / float(n)) + z * v) < half)
                                return true;
                }
    return false;
}

City::Cell* City::cellFor(glm::vec2 p)
{
    const auto it = m_cells.find(key(cellOf(p.x), cellOf(p.y)));
    return it == m_cells.end() ? nullptr : &it->second;
}

int City::groundAt(glm::vec2 p) const
{
    const Cell* c = cellFor(p);
    if (!c)
        return -1;
    auto side = [](glm::vec2 a, glm::vec2 b, glm::vec2 q) { return (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x); };
    for (int k = 0; k < 3; ++k) {
        const std::vector<glm::vec2>& g = c->ground[k];
        for (size_t i = 0; i + 2 < g.size(); i += 3) {
            const float u = side(g[i], g[i + 1], p), v = side(g[i + 1], g[i + 2], p), w = side(g[i + 2], g[i], p);
            if ((u >= 0 && v >= 0 && w >= 0) || (u <= 0 && v <= 0 && w <= 0))
                return k;
        }
    }
    return -1;
}

bool City::pavement(glm::vec2 p) const
{
    if (groundAt(p) != 1)
        return false;
    for (int x = cellOf(p.x - 40); x <= cellOf(p.x + 40); ++x)
        for (int z = cellOf(p.y - 40); z <= cellOf(p.y + 40); ++z)
            if (const Cell* c = cell({x, z}))
                for (int i : c->lots) {
                    const Lot& l = lots[size_t(i)];
                    if (glm::distance(l.middle, p) > 60.0f)
                        continue;
                    bool in = false;
                    for (size_t a = 0, b = l.points.size() - 1; a < l.points.size(); b = a++) {
                        const glm::vec2 q = l.points[a], r = l.points[b];
                        if ((q.y > p.y) != (r.y > p.y) && p.x < (r.x - q.x) * (p.y - q.y) / (r.y - q.y) + q.x)
                            in = !in;
                    }
                    if (in)
                        return false;
                }
    return true;
}

District City::districtAt(glm::vec2 p) const
{
    District d = District::Elsewhere;
    float best = 1e9f;
    if (const Cell* c = cellFor(p))
        for (int i : c->lots)
            if (const float far = glm::distance(lots[size_t(i)].middle, p); far < best) {
                best = far;
                d = lots[size_t(i)].district;
            }
    return d;
}

void City::placePosts()
{
    // Avenue lamps down both sides of the wide streets; in the narrow ones,
    // poles down one side carrying everything: power, telephones and a lamp.
    for (size_t ri = 0; ri < roads.size(); ++ri) {
        const Road& r = roads[ri];
        if (r.cls == 6)
            continue;
        const bool avenue = r.cls <= 2 || r.width >= 9.0f;
        const float every = avenue ? 26.0f : 29.0f;
        float total = 0.0f, want = every * 0.5f;
        int last = -1, n = 0;
        for (size_t s = 0; s + 1 < r.points.size(); ++s) {
            const glm::vec2 a = r.points[s], d = r.points[s + 1] - a;
            const float l = glm::length(d);
            if (l < 0.01f)
                continue;
            const glm::vec2 t = d / l, right{-t.y, t.x};
            while (want < total + l) {
                const glm::vec2 on = a + t * (want - total);
                for (float side : {-1.0f, 1.0f}) {
                    if (!avenue && side != (ri % 2 ? 1.0f : -1.0f))
                        continue;
                    if (r.oneWay && avenue && side > 0 && r.cls <= 2)
                        continue; // the middle of a split avenue
                    const glm::vec2 at = on + right * side * (r.width * 0.5f + (avenue ? 0.55f : 0.25f));
                    // Not in a side street's mouth.
                    bool clear = !overWater(at);
                    for (int x = cellOf(at.x - 20); clear && x <= cellOf(at.x + 20); ++x)
                        for (int z = cellOf(at.y - 20); clear && z <= cellOf(at.y + 20); ++z)
                            if (const Cell* c = cell({x, z}))
                                for (auto [oi, os] : c->roadPieces) {
                                    if (oi == int(ri))
                                        continue;
                                    const Road& o = roads[size_t(oi)];
                                    const glm::vec2 oa = o.points[size_t(os)], od = o.points[size_t(os) + 1] - oa;
                                    const float u = glm::clamp(glm::dot(at - oa, od) / std::max(glm::dot(od, od), 1e-6f), 0.0f, 1.0f);
                                    if (glm::length(at - oa - od * u) < o.width * 0.5f + 0.2f) {
                                        clear = false;
                                        break;
                                    }
                                }
                    if (!clear) {
                        if (!avenue) last = -1;
                        continue;
                    }
                    Post p;
                    p.at = at;
                    p.toRoad = right * -side;
                    p.along = t;
                    p.kind = avenue ? 0 : (n % 3 == 1 ? 2 : 1);
                    const int me = int(posts.size());
                    if (!avenue) {
                        if (last >= 0) posts[size_t(last)].next = me;
                        last = me;
                    }
                    m_cells[key(cellOf(at.x), cellOf(at.y))].posts.push_back(me);
                    posts.push_back(p);
                }
                ++n;
                want += every;
            }
            total += l;
        }
    }
}

int City::clear(glm::vec2 at, float reach)
{
    return clear([&](const Lot& l) {
        bool in = glm::distance(l.middle, at) < reach;
        for (const glm::vec2& p : l.points)
            in = in || glm::distance(p, at) < reach;
        return in;
    });
}

int City::clear(const std::function<bool(const Lot&)>& goes)
{
    int gone = 0;
    std::vector<bool> down(lots.size(), false);
    for (size_t i = 0; i < lots.size(); ++i)
        if (lots[i].height > 0.0f && goes(lots[i])) {
            down[i] = true;
            lots[i].height = 0.0f; // wears no signs
            ++gone;
        }
    for (auto& [k, c] : m_cells)
        std::erase_if(c.lots, [&](int i) { return down[size_t(i)]; });
    return gone;
}

} // namespace deck::tokyo
