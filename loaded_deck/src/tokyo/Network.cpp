#include "Network.h"

#include <algorithm>
#include <set>

namespace deck::tokyo {

glm::vec2 Arc::at(float s, glm::vec2* dir) const
{
    s = std::clamp(s, 0.0f, length);
    size_t k = size_t(std::upper_bound(along.begin(), along.end(), s) - along.begin());
    k = std::clamp<size_t>(k, 1, points.size() - 1);
    const glm::vec2 a = points[k - 1], b = points[k];
    const float l = std::max(along[k] - along[k - 1], 1e-4f);
    if (dir)
        *dir = (b - a) / l;
    return glm::mix(a, b, (s - along[k - 1]) / l);
}

Network::Network(const City& city)
{
    // Roads meet where they share a point; the map keeps those points exactly.
    std::map<std::pair<int, int>, int> uses, ids;
    auto key = [](glm::vec2 p) { return std::pair{int(std::lround(p.x * 2.0f)), int(std::lround(p.y * 2.0f))}; };
    auto drivable = [](const Road& r) { return r.cls < 6 && r.points.size() > 1; };
    for (const Road& r : city.roads)
        if (drivable(r))
            for (size_t i = 0; i < r.points.size(); ++i)
                uses[key(r.points[i])] += i == 0 || i + 1 == r.points.size() ? 2 : 1;
    auto node = [&](glm::vec2 p) {
        const auto [it, fresh] = ids.try_emplace(key(p), int(nodes.size()));
        if (fresh)
            nodes.push_back({p, {}, {}, -1});
        return it->second;
    };
    auto add = [&](int road, std::vector<glm::vec2> pts) {
        Arc a;
        const Road& r = city.roads[size_t(road)];
        a.road = road;
        a.width = r.width;
        a.oneWay = r.oneWay;
        a.tram = r.tram;
        a.cls = r.cls;
        a.from = node(pts.front());
        a.to = node(pts.back());
        for (const glm::vec2& p : pts) {
            if (!a.points.empty())
                a.length += glm::distance(a.points.back(), p);
            a.points.push_back(p);
            a.along.push_back(a.length);
        }
        const int me = int(arcs.size());
        nodes[size_t(a.from)].out.push_back(me);
        nodes[size_t(a.to)].in.push_back(me);
        for (const glm::vec2& p : a.points) {
            auto& g = m_grid[{int(std::floor(p.x / 64.0f)), int(std::floor(p.y / 64.0f))}];
            if (g.empty() || g.back() != me)
                g.push_back(me);
        }
        arcs.push_back(std::move(a));
        return me;
    };
    for (size_t i = 0; i < city.roads.size(); ++i) {
        const Road& r = city.roads[i];
        if (!drivable(r))
            continue;
        std::vector<glm::vec2> run{r.points[0]};
        for (size_t k = 1; k < r.points.size(); ++k) {
            if (glm::distance(run.back(), r.points[k]) > 0.05f)
                run.push_back(r.points[k]);
            if (run.size() < 2 || uses[key(r.points[k])] < 2)
                continue;
            const int one = add(int(i), run);
            if (!r.oneWay) {
                const int two = add(int(i), {run.rbegin(), run.rend()});
                arcs[size_t(one)].back = two;
                arcs[size_t(two)].back = one;
            }
            run = {r.points[k]};
        }
    }

    // Crossings of real streets get signals. The two halves of a split avenue
    // make several nodes a few metres apart: those share one set.
    std::vector<int> group(nodes.size());
    for (size_t i = 0; i < group.size(); ++i)
        group[i] = int(i);
    auto root = [&](int i) {
        while (group[size_t(i)] != i)
            i = group[size_t(i)] = group[size_t(group[size_t(i)])];
        return i;
    };
    for (const Arc& a : arcs)
        if (a.length < 26.0f && a.cls <= 3)
            group[size_t(root(a.from))] = root(a.to);
    struct Tally { std::vector<glm::vec2> arms; glm::vec2 sum{0.0f}; int n = 0, big = 9; float widest = 0.0f; glm::vec2 axis{1, 0}; };
    std::map<int, Tally> tally;
    for (size_t i = 0; i < nodes.size(); ++i) {
        Tally& t = tally[root(int(i))];
        t.sum += nodes[i].at;
        ++t.n;
    }
    for (const Arc& a : arcs) {
        if (a.cls > 3)
            continue;
        auto arm = [&](int n, glm::vec2 d) {
            Tally& t = tally[root(n)];
            if (root(a.from) == root(a.to))
                return;
            t.big = std::min(t.big, a.cls);
            if (a.width > t.widest) {
                t.widest = a.width;
                t.axis = d;
            }
            for (const glm::vec2& o : t.arms)
                if (glm::dot(o, d) > 0.85f)
                    return;
            t.arms.push_back(d);
        };
        arm(a.from, glm::normalize(a.points[1] - a.points[0]));
        arm(a.to, glm::normalize(a.points[a.points.size() - 2] - a.points.back()));
    }
    std::map<int, int> number;
    for (const auto& [r, t] : tally)
        if (t.arms.size() >= 3 && t.big <= 2) {
            number[r] = int(crossings.size());
            Crossing c;
            c.at = t.sum / float(t.n);
            c.axis = t.axis;
            c.arms = int(t.arms.size());
            c.offset = float((crossings.size() * 37) % 60);
            crossings.push_back(c);
        }
    for (size_t i = 0; i < nodes.size(); ++i)
        if (const auto it = number.find(root(int(i))); it != number.end())
            nodes[i].crossing = it->second;
}

Signal Network::signal(int crossing, glm::vec2 heading, float seconds) const
{
    const Crossing& c = crossings[size_t(crossing)];
    const bool main = std::abs(glm::dot(c.axis, heading)) > 0.70f;
    constexpr float kGo = 24.0f, kAmber = 3.0f, kAll = 3.0f, kHalf = kGo + kAmber + kAll;
    float t = std::fmod(seconds + c.offset, 2.0f * kHalf);
    if (!main)
        t = std::fmod(t + kHalf, 2.0f * kHalf);
    return t < kGo ? Signal::Green : t < kGo + kAmber ? Signal::Amber : Signal::Red;
}

bool Network::signalled(const Arc& a) const
{
    const int c = nodes[size_t(a.to)].crossing;
    return c >= 0 && a.cls <= 4 && nodes[size_t(a.from)].crossing != c && a.length > 16.0f;
}

Signal Network::ahead(const Arc& a, float seconds) const
{
    if (!signalled(a))
        return Signal::Green;
    const size_t n = a.points.size();
    return signal(nodes[size_t(a.to)].crossing, glm::normalize(a.points[n - 1] - a.points[n - 2]), seconds);
}

float Network::stopLine(const Arc& a) const
{
    float half = 3.0f;
    for (int o : nodes[size_t(a.to)].out)
        if (arcs[size_t(o)].road != a.road)
            half = std::max(half, arcs[size_t(o)].width * 0.5f);
    for (int o : nodes[size_t(a.to)].in)
        if (arcs[size_t(o)].road != a.road)
            half = std::max(half, arcs[size_t(o)].width * 0.5f);
    return std::min(half + 4.0f, a.length * 0.6f); // clear of the crossing people use
}

std::vector<int> Network::near(glm::vec2 p, float radius) const
{
    std::set<int> found;
    for (int x = int(std::floor((p.x - radius) / 64.0f)); x <= int(std::floor((p.x + radius) / 64.0f)); ++x)
        for (int z = int(std::floor((p.y - radius) / 64.0f)); z <= int(std::floor((p.y + radius) / 64.0f)); ++z)
            if (const auto it = m_grid.find({x, z}); it != m_grid.end())
                found.insert(it->second.begin(), it->second.end());
    return {found.begin(), found.end()};
}

} // namespace deck::tokyo
