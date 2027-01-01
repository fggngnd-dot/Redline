#include "Lot.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace bay {

using glm::vec2;

vec2 Box::along() const { return {std::sin(yaw), std::cos(yaw)}; }
vec2 Box::across() const { return {std::cos(yaw), -std::sin(yaw)}; }
vec2 Box::local(const vec2& p) const { return {glm::dot(p - at, across()), glm::dot(p - at, along())}; }

bool overlap(const Box& a, const Box& b, float gap)
{
    const vec2 d = b.at - a.at;
    for (const vec2& axis : {a.along(), a.across(), b.along(), b.across()}) {
        auto reach = [&](const Box& x) { return std::abs(glm::dot(x.along(), axis)) * x.half.y + std::abs(glm::dot(x.across(), axis)) * x.half.x; };
        if (std::abs(glm::dot(d, axis)) > reach(a) + reach(b) + gap)
            return false;
    }
    return true;
}

void Lot::build(const std::vector<Size>& sizes, const std::vector<bool>& always)
{
    constexpr float kMedian = 2.4f, kAisle = 15.0f, kCross = 15.0f, kWidth = 190.0f, kEdge = 20.0f;
    sections.clear();
    bays.clear();
    int groupCount = 0;
    for (const Size& s : sizes)
        groupCount = std::max(groupCount, s.group + 1);
    std::vector<vec2> baySize;
    for (int g = 0; g < groupCount; ++g) {
        Section s;
        s.group = g;
        vec2 big(0.0f);
        for (const Size& z : sizes)
            if (z.group == g) {
                ++s.total;
                big = glm::max(big, z.half * 2.0f);
            }
        if (!s.total)
            continue;
        s.narrow = big.x < 1.25f;
        sections.push_back(s);
        baySize.push_back({s.narrow ? big.x + 0.85f : std::max(big.x + 1.15f, 2.6f), big.y + 1.3f});
    }
    // The first four are open; each later one opens when two thirds of everything before it is parked.
    int before = 0;
    for (size_t i = 0; i < sections.size(); ++i) {
        if (always[size_t(sections[i].group)])
            continue; // (and the others don't wait for it)
        sections[i].opensAt = i < 4 ? 0 : int(std::lround(before * 0.66));
        before += sections[i].total;
    }
    // Blocks on shelves: the deepest first, so a shelf wastes little.
    std::vector<size_t> order(sections.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return baySize[a].y > baySize[b].y; });
    struct Shelf { float width = 0, depth = 0; std::vector<size_t> blocks; };
    std::vector<Shelf> shelves;
    auto blockSize = [&](size_t i) { return vec2(float((sections[i].total + 1) / 2) * baySize[i].x, 2.0f * baySize[i].y + kMedian); };
    for (size_t i : order) {
        const vec2 z = blockSize(i);
        if (shelves.empty() || shelves.back().width + kCross + z.x > kWidth)
            shelves.push_back({});
        Shelf& s = shelves.back();
        s.width += (s.blocks.empty() ? 0.0f : kCross) + z.x;
        s.depth = std::max(s.depth, z.y);
        s.blocks.push_back(i);
    }
    float widest = 0, depth = -kAisle;
    for (const Shelf& s : shelves) {
        widest = std::max(widest, s.width);
        depth += s.depth + kAisle;
    }
    half = vec2(widest, depth) * 0.5f + kEdge;
    float z = -depth * 0.5f;
    for (const Shelf& s : shelves) {
        // Spread a short shelf over the whole width.
        const float gap = s.blocks.size() > 1 ? kCross + (widest - s.width) / float(s.blocks.size() - 1) : 0.0f;
        float x = s.blocks.size() > 1 ? -widest * 0.5f : -s.width * 0.5f;
        for (size_t i : s.blocks) {
            const vec2 b = baySize[i], size = blockSize(i);
            Section& sec = sections[i];
            sec.block = {{x + size.x * 0.5f, z + s.depth * 0.5f}, 0.0f, size * 0.5f};
            sec.median = {sec.block.at, 0.0f, {size.x * 0.5f, kMedian * 0.5f}};
            for (int k = 0; k < sec.total; ++k) {
                const bool far = k % 2 == 1;
                Bay y;
                y.section = int(i);
                y.box.half = b * 0.5f;
                y.box.at = {x + (float(k / 2) + 0.5f) * b.x, sec.block.at.y + (far ? 1.0f : -1.0f) * (kMedian + b.y) * 0.5f};
                y.box.yaw = far ? 3.14159265f : 0.0f;
                sec.bays.push_back(int(bays.size()));
                bays.push_back(y);
            }
            x += size.x + gap;
        }
        z += s.depth + kAisle;
    }
    start = {0.0f, -half.y + 7.0f};
}

int Lot::sectionOfGroup(int group) const
{
    for (size_t i = 0; i < sections.size(); ++i)
        if (sections[i].group == group)
            return int(i);
    return -1;
}

int Lot::bayAt(const vec2& p) const
{
    for (size_t i = 0; i < bays.size(); ++i) {
        const vec2 q = glm::abs(bays[i].box.local(p));
        if (q.x <= bays[i].box.half.x && q.y <= bays[i].box.half.y)
            return int(i);
    }
    return -1;
}

bool Lot::scatter(std::mt19937& rng, int section, const vec2& size, const std::vector<Box>& taken, Box& out) const
{
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    const bool locked = sections[size_t(section)].opensAt > 0;
    for (int go = 0; go < 4000; ++go) {
        Box b;
        b.half = size;
        b.yaw = u(rng) * 3.14159265f;
        const float reach = glm::length(size) + 2.0f;
        b.at = {u(rng) * (half.x - reach), u(rng) * (half.y - reach)};
        if (glm::length(b.at - start) < reach + 7.0f)
            continue;
        // Never already in its own block; and a locked one never on bays that open before it does (it
        // couldn't be moved off them). Early tries keep off everyone's bays, so the aisles fill first.
        bool bad = false;
        for (size_t s = 0; s < sections.size() && !bad; ++s) {
            const Section& o = sections[s];
            const bool keepOff = int(s) == section || (locked && o.opensAt <= sections[size_t(section)].opensAt) || go < 25;
            bad = overlap(b, keepOff ? o.block : o.median, 0.6f);
        }
        const float gap = go < 1500 ? 1.9f : 1.2f;
        for (size_t i = 0; i < taken.size() && !bad; ++i)
            bad = overlap(b, taken[i], gap);
        if (!bad) {
            out = b;
            return true;
        }
    }
    return false;
}

} // namespace bay
