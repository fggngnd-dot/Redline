#include "Floor.h"

#include "../Core.h"
#include "../Layout.h"
#include "Pool.h"

#include <algorithm>
#include <queue>

namespace deck {
using hall::Thing;

namespace {
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
float toYaw(glm::vec2 d) { return std::atan2(d.x, d.y); }
// Nobody stops where you step in from the deck.
bool doorway(glm::vec2 p) { return glm::distance(p, glm::vec2(pool::kDoorIn.x, pool::kDoorIn.z)) < 1.1f; }
} // namespace

Floor::Floor()
{
    using namespace hall;
    m_boxes.push_back({{-5.25f, -kHalfZ}, {5.25f, -kHalfZ + 0.6f}}); // the back bar
    for (const glm::vec3& c : kHallColumns)
        m_discs.push_back({flat(c), 0.40f});
    for (const Spot& s : spots()) {
        if (s.thing == Thing::CrewDoor || s.thing == Thing::Gangway || s.thing == Thing::DeckDoor || s.thing == Thing::Pool || s.thing == Thing::CabinDoor || s.thing == Thing::Stud) // doors, and what's out on deck or the Captain's
            continue;
        const glm::vec2 h = std::abs(std::sin(s.yaw)) > 0.7f ? glm::vec2(s.half.z, s.half.x) : glm::vec2(s.half.x, s.half.z);
        m_boxes.push_back({flat(s.at) - h, flat(s.at) + h});
        auto stool = [&](float x, float z) { m_discs.push_back({flat(s.at + yawed(s.yaw) * glm::vec3(x, 0, z)), 0.21f}); };
        if (s.thing == Thing::Bar)
            for (int k = 0; k < 4; ++k)
                stool(-1.8f + 1.2f * float(k), 0.85f);
        if (s.thing == Thing::Blackjack)
            for (int i : {0, 1, 2, 4, 5, 6})
                stool(layout::blackjackSpot(i).x * 1.45f, layout::blackjackSpot(i).y + 0.62f);
    }
    m_shut.resize(size_t(kW * kH));
    m_dear.resize(size_t(kW * kH));
    for (int c = 0; c < kW * kH; ++c) {
        m_shut[size_t(c)] = !clear(middle(c), kBody + 0.03f);
        m_dear[size_t(c)] = clear(middle(c), 0.50f) ? 0.0f : 0.8f;
    }

    for (const Spot& s : spots()) {
        std::vector<Slot>& out = m_watching.emplace_back();
        const glm::mat3 turn = yawed(s.yaw);
        auto add = [&](float x, float z, glm::vec2 look, int row) {
            const glm::vec2 p = flat(s.at + turn * glm::vec3(x, 0, z));
            // Room for the elbows as well.
            if (clear(p, kBody + 0.02f) && !doorway(p))
                out.push_back({p, s.yaw + toYaw(look - glm::vec2(x, z)), row});
        };
        if (s.thing == Thing::Roulette || s.thing == Thing::Craps) {
            const float x1 = s.half.x + 0.34f, z1 = s.half.z + 0.34f;
            for (int row = 0; row < 3; ++row) {
                const float z = z1 + 0.66f * float(row), shift = row == 1 ? 0.33f : 0.0f;
                for (float x = -x1 + shift; x <= x1 + 0.01f; x += 0.66f)
                    add(x, z, {x * 0.6f, 0.0f}, row);
            }
            for (float side : {-1.0f, 1.0f})
                for (float z : {-0.71f, -0.05f, 0.62f})
                    add(side * x1, z, {0.0f, 0.0f}, 0);
        } else if (s.thing == Thing::Blackjack) { // behind the stools
            for (int row = 0; row < 3; ++row)
                for (int k = -2; k <= 2; ++k) {
                    const float a = float(k) * (row == 2 ? 0.24f : row ? 0.30f : 0.42f) + (row == 1 ? 0.15f : 0.0f), r = 1.62f + 0.66f * float(row);
                    add(std::sin(a) * r, std::cos(a) * r - 0.05f, {0.0f, 0.0f}, row);
                }
        } else if (s.thing == Thing::Slot || s.thing == Thing::Pusher) {
            for (float x : {-0.72f, 0.72f, -1.34f, 1.34f})
                add(x, s.half.z + 0.95f, {0.0f, 0.1f}, 0);
            for (float x : {-0.36f, 0.36f})
                add(x, s.half.z + 1.62f, {0.0f, 0.1f}, 1);
            for (float x : {-1.45f, 1.45f}) // off your shoulder, for whoever wants a look at you
                add(x, s.half.z + 1.75f, {0.0f, 0.1f}, 2);
        } else if (s.thing == Thing::Bar)
            for (int k = 0; k < 3; ++k)
                add(-1.2f + 1.2f * float(k), 0.92f, {-1.2f + 1.2f * float(k), 0.0f}, 0);
    }

    for (float side : {-1.0f, 1.0f})
        for (float z : kWindowZ)
            m_idling.push_back({{side * (kHalfX - 0.62f), z}, side * kPi * 0.5f, 0}); // out at the sea
    const glm::vec3 more[] = {{-5.2f, -13.2f, 2.6f}, {5.2f, -13.2f, -2.6f}, {-0.6f, -9.2f, 0.4f}, {3.2f, -7.6f, -0.5f}, {-3.6f, -7.0f, 0.6f},
                              {3.4f, 9.3f, 2.6f},    {-6.0f, 8.0f, 2.2f},   {2.2f, 17.4f, 2.8f},  {-2.6f, 17.2f, 0.4f}, {8.9f, 6.4f, -2.0f}, {-8.8f, 6.0f, 1.2f}};
    for (const glm::vec3& m : more)
        m_idling.push_back({{m.x, m.y}, m.z, 0});
    std::erase_if(m_idling, [&](const Slot& s) { return !clear(s.at, kBody + 0.05f) || doorway(s.at); });
}

bool Floor::clear(glm::vec2 p, float r) const
{
    if (std::abs(p.x) > hall::kHalfX - r - 0.10f || std::abs(p.y) > hall::kHalfZ - r - 0.10f)
        return false;
    for (const Box& b : m_boxes)
        if (glm::distance(p, glm::clamp(p, b.lo, b.hi)) < r)
            return false;
    for (const Disc& d : m_discs)
        if (glm::distance(p, d.at) < r + d.r)
            return false;
    return true;
}

int Floor::cellAt(glm::vec2 p)
{
    const int x = std::clamp(int((p.x + hall::kHalfX) / kCell), 0, kW - 1), z = std::clamp(int((p.y + hall::kHalfZ) / kCell), 0, kH - 1);
    return z * kW + x;
}

int Floor::nearestOpen(glm::vec2 p, const std::vector<char>& shut, const std::vector<Disc>& people) const
{
    const int c = cellAt(p), x = c % kW, z = c / kW;
    int best = -1;
    float d = 1.3f;
    for (int j = std::max(0, z - 6); j <= std::min(kH - 1, z + 6); ++j)
        for (int i = std::max(0, x - 6); i <= std::min(kW - 1, x + 6); ++i) {
            const int k = j * kW + i;
            if (shut[size_t(k)])
                continue;
            const glm::vec2 q = middle(k);
            float e = glm::distance(q, p);
            if (e >= d)
                continue;
            for (const Disc& o : people) { // and nobody in between
                const float t = std::clamp(glm::dot(o.at - p, q - p) / std::max(e * e, 1e-6f), 0.0f, 1.0f);
                if (t > 0.0f && glm::distance(glm::mix(p, q, t), o.at) < 0.52f)
                    e += 0.6f;
            }
            if (e < d) {
                d = e;
                best = k;
            }
        }
    return best;
}

bool Floor::route(glm::vec2 from, glm::vec2 to, const std::vector<Disc>& people, std::vector<glm::vec2>& way) const
{
    std::vector<char> shut = m_shut;
    for (const Disc& d : people) {
        if (glm::distance(d.at, from) < 0.05f || glm::distance(d.at, to) < 0.05f)
            continue;
        const int r = int(d.r / kCell) + 1, c = cellAt(d.at), x = c % kW, z = c / kW;
        for (int j = std::max(0, z - r); j <= std::min(kH - 1, z + r); ++j)
            for (int i = std::max(0, x - r); i <= std::min(kW - 1, x + r); ++i)
                if (glm::distance(middle(j * kW + i), d.at) < d.r)
                    shut[size_t(j * kW + i)] = 1;
    }
    const int a = nearestOpen(from, shut, people), b = nearestOpen(to, shut, people);
    way.clear();
    if (a < 0 || b < 0)
        return false;
    std::vector<float> cost(size_t(kW * kH), 1e9f);
    std::vector<int> back(size_t(kW * kH), -1);
    using Open = std::pair<float, int>;
    std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
    cost[size_t(a)] = 0.0f;
    open.push({0.0f, a});
    const glm::vec2 goal = middle(b);
    while (!open.empty()) {
        const auto [f, c] = open.top();
        open.pop();
        if (c == b)
            break;
        if (f > cost[size_t(c)] + glm::distance(middle(c), goal) + 1e-3f)
            continue;
        const int x = c % kW, z = c / kW;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                if ((!i && !j) || x + i < 0 || x + i >= kW || z + j < 0 || z + j >= kH)
                    continue;
                const int n = (z + j) * kW + x + i;
                if (shut[size_t(n)] || (i && j && (shut[size_t(z * kW + x + i)] || shut[size_t((z + j) * kW + x)])))
                    continue;
                const float to2 = cost[size_t(c)] + (i && j ? 1.4142f : 1.0f) * kCell * (1.0f + m_dear[size_t(n)]);
                if (to2 < cost[size_t(n)] - 1e-5f) {
                    cost[size_t(n)] = to2;
                    back[size_t(n)] = c;
                    open.push({to2 + glm::distance(middle(n), goal), n});
                }
            }
    }
    if (a != b && back[size_t(b)] < 0)
        return false;
    std::vector<glm::vec2> cells;
    for (int c = b; c >= 0; c = back[size_t(c)])
        cells.push_back(middle(c));
    std::reverse(cells.begin(), cells.end());
    // Straight wherever it can be.
    auto sees = [&](glm::vec2 p, glm::vec2 q) {
        const int n = std::max(1, int(glm::distance(p, q) / 0.08f));
        for (int k = 0; k <= n; ++k)
            if (const int c = cellAt(glm::mix(p, q, float(k) / float(n))); shut[size_t(c)] || m_dear[size_t(c)] > 0.0f)
                return false;
        return true;
    };
    for (size_t i = 0; i < cells.size();) {
        way.push_back(cells[i]);
        size_t next = i + 1;
        for (size_t j = std::min(cells.size() - 1, i + 60); j > i + 1; --j)
            if (sees(cells[i], cells[j])) {
                next = j;
                break;
            }
        i = next;
    }
    way.push_back(to);
    return true;
}

} // namespace deck
