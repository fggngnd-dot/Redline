#include "StreetMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace deck::tokyo {
using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kGrain = 24.0f; // metres: how finely the land is coloured in
constexpr Rgba kLand{0.88f, 0.83f, 0.70f, 1.0f}, kWater{0.50f, 0.62f, 0.64f, 1.0f}, kPark{0.68f, 0.74f, 0.52f, 1.0f}, kInk{0.20f, 0.16f, 0.13f, 1.0f},
    kMark{0.72f, 0.14f, 0.12f, 1.0f};

std::string howFar(float m)
{
    char s[24];
    if (m < 100.0f)
        std::snprintf(s, sizeof s, "%d m", int(m + 0.5f));
    else if (m < 1000.0f)
        std::snprintf(s, sizeof s, "%d m", int(m / 10.0f + 0.5f) * 10);
    else
        std::snprintf(s, sizeof s, "%.1f km", double(m) / 1000.0);
    return s;
}

// The part of a line inside a box (Liang-Barsky); false if none of it is.
bool clip(glm::vec2& a, glm::vec2& b, const glm::vec2& lo, const glm::vec2& hi)
{
    const glm::vec2 d = b - a;
    float t0 = 0.0f, t1 = 1.0f;
    for (int k = 0; k < 2; ++k) {
        if (std::abs(d[k]) < 1e-6f) {
            if (a[k] < lo[k] || a[k] > hi[k])
                return false;
            continue;
        }
        float in = (lo[k] - a[k]) / d[k], out = (hi[k] - a[k]) / d[k];
        if (in > out)
            std::swap(in, out);
        t0 = std::max(t0, in);
        t1 = std::min(t1, out);
    }
    if (t0 >= t1)
        return false;
    const glm::vec2 from = a;
    a = from + d * t0;
    b = from + d * t1;
    return true;
}
} // namespace

StreetMap::StreetMap(const City& city) : m_city(city), m_lo(glm::vec2(city.minCell) * kChunk), m_hi(glm::vec2(city.maxCell + 1) * kChunk)
{
    for (float z = m_lo.y; z < m_hi.y; z += kGrain) {
        int was = -1;
        for (float x = m_lo.x; x < m_hi.x; x += kGrain) {
            const int g = city.groundAt({x + kGrain * 0.5f, z + kGrain * 0.5f}), kind = g < 0 ? -1 : g == 2 ? 1 : 0;
            if (kind >= 0) {
                std::vector<Run>& runs = kind ? m_parks : m_land;
                if (kind == was)
                    runs.back().size.x += kGrain;
                else
                    runs.push_back({{x, z}, glm::vec2(kGrain)});
            }
            was = kind;
        }
    }
    for (int x = city.minCell.x; x <= city.maxCell.x; ++x)
        for (int z = city.minCell.y; z <= city.maxCell.y; ++z)
            if (const City::Cell* c = city.cell({x, z}))
                for (const Edge& e : c->edges)
                    if (e.kind == 1)
                        m_quays.push_back({e.a, e.b});
    // Each quarter's name goes in the middle of it.
    const char* names[] = {"GINZA", "MARUNOUCHI", "SHIMBASHI", "TSUKIJI", "SHIBA", "THE DOCKS"};
    std::array<glm::dvec2, 6> sum{};
    std::array<int, 6> count{};
    for (const Lot& l : city.lots)
        if (size_t(l.district) < sum.size()) {
            sum[size_t(l.district)] += glm::dvec2(l.middle);
            ++count[size_t(l.district)];
        }
    for (size_t i = 0; i < sum.size(); ++i)
        if (count[i])
            m_places.push_back({names[i], glm::vec2(sum[i] / double(count[i]))});
}

void StreetMap::compass(Hud& h, glm::vec2 you, float yaw, const std::vector<Mark>& marks) const
{
    const float mid = h.width() * 0.5f;
    constexpr float half = 330.0f, y = 62.0f, sight = 1.15f; // radians either side
    h.rect({mid - half, y}, {half * 2.0f, 2.0f}, {0.93f, 0.88f, 0.76f, 0.45f});
    auto across = [&](float bearing) { return std::remainder(bearing - yaw, 2.0f * kPi) / sight; };
    const char* points[] = {"N", "", "E", "", "S", "", "W", ""};
    for (int k = 0; k < 24; ++k) {
        const float x = across(float(k) * kPi / 12.0f);
        if (std::abs(x) > 1.0f)
            continue;
        const float a = std::min(1.0f, (1.0f - std::abs(x)) * 4.0f);
        const bool named = k % 6 == 0;
        h.rect({mid + x * half - 1.0f, y - (named ? 12.0f : 6.0f)}, {2.0f, named ? 12.0f : 6.0f}, Hud::kCream.withAlpha(0.7f * a));
        if (named)
            h.text(points[k / 3], {mid + x * half, y - 17.0f}, 24.0f, Hud::kCream.withAlpha(a), TextAlign::Center);
    }
    // The one you're facing is named; the rest are pips, held at the ends when they're behind you.
    int facing = -1;
    float best = 0.16f;
    for (size_t i = 0; i < marks.size(); ++i) {
        const glm::vec2 d = marks[i].at - you;
        const float x = std::clamp(across(std::atan2(d.x, -d.y)), -1.0f, 1.0f), px = mid + x * half;
        h.disc({px, y + 1.0f}, 7.5f, {0.02f, 0.02f, 0.03f, 0.7f});
        h.disc({px, y + 1.0f}, 5.0f, Hud::kGold);
        if (std::abs(x) < best) {
            best = std::abs(x);
            facing = int(i);
        }
    }
    if (facing >= 0) {
        const Mark& m = marks[size_t(facing)];
        const glm::vec2 d = m.at - you;
        h.text(m.name + ", " + howFar(glm::length(d)), {mid + across(std::atan2(d.x, -d.y)) * half, y + 34.0f}, 24.0f, Hud::kGold, TextAlign::Center);
    }
}

void StreetMap::draw(Hud& h, glm::vec2 you, float yaw, float zoom, const std::vector<Mark>& marks) const
{
    // All of it at zoom 0; closing in brings you to the middle, never past the sheet's edge.
    const glm::vec2 span = m_hi - m_lo;
    const glm::vec2 paper{std::min(h.width() - 160.0f, 920.0f * span.x / span.y), 920.0f}, corner{(h.width() - paper.x) * 0.5f, 70.0f};
    const float all = std::min(paper.x / span.x, paper.y / span.y), scale = all * std::exp2(zoom);
    const glm::vec2 view = paper / scale, room = glm::max((span - view) * 0.5f, glm::vec2(0.0f)), middle = (m_lo + m_hi) * 0.5f;
    const glm::vec2 centre = glm::clamp(you, middle - room, middle + room);
    const glm::vec2 lo = centre - view * 0.5f, hi = centre + view * 0.5f;
    auto on = [&](glm::vec2 p) { return corner + (p - lo) * scale; };
    h.rect({0, 0}, {h.width(), 1080.0f}, {0, 0, 0, 0.45f});
    h.rect(corner - 14.0f, paper + 28.0f, {0.93f, 0.89f, 0.78f, 1.0f});
    h.rect(corner, paper, kWater);
    auto runs = [&](const std::vector<Run>& all_, Rgba c) {
        for (const Run& r : all_) {
            const glm::vec2 a = glm::max(r.at, lo), b = glm::min(r.at + r.size, hi);
            if (a.x < b.x && a.y < b.y)
                h.rect(on(a), (b - a) * scale + 0.4f, c);
        }
    };
    runs(m_land, kLand);
    runs(m_parks, kPark);
    auto stroke = [&](glm::vec2 a, glm::vec2 b, float w, Rgba c) {
        if (clip(a, b, lo, hi))
            h.line(on(a), on(b), w, c);
    };
    for (const auto& [a, b] : m_quays)
        stroke(a, b, 1.6f, {0.28f, 0.36f, 0.38f, 1.0f});
    // Edges first and then the middles, so junctions run together.
    const int least = scale > 0.42f ? 5 : 4;
    for (int pass = 0; pass < 2; ++pass)
        for (int cls = least; cls >= 0; --cls)
            for (const Road& r : m_city.roads) {
                if (r.cls != cls)
                    continue;
                const float w = std::max(r.width * scale, cls <= 1 ? 4.0f : cls <= 3 ? 2.4f : 1.0f);
                if (pass == 0 && cls > 3 && scale < 0.42f)
                    continue;
                const Rgba c = pass == 0 ? Rgba{0.45f, 0.38f, 0.30f, 1.0f} : cls <= 1 ? Rgba{0.93f, 0.70f, 0.38f, 1.0f} : cls <= 3 ? Rgba{0.97f, 0.88f, 0.62f, 1.0f}
                                                                         : scale < 0.42f ? Rgba{0.66f, 0.59f, 0.48f, 1.0f} : Rgba{0.98f, 0.96f, 0.90f, 1.0f};
                for (size_t i = 0; i + 1 < r.points.size(); ++i)
                    stroke(r.points[i], r.points[i + 1], pass == 0 ? w + 1.6f : w, c);
            }
    for (const Raised& r : m_city.raised)
        for (size_t i = 0; i + 1 < r.points.size(); ++i) {
            stroke(r.points[i], r.points[i + 1], std::max(r.width * scale, 2.6f), r.kind ? kInk : Rgba{0.56f, 0.40f, 0.44f, 1.0f});
            if (r.kind)
                stroke(r.points[i], r.points[i + 1], 1.0f, {0.93f, 0.89f, 0.78f, 1.0f});
        }
    auto inside = [&](glm::vec2 p, float margin) { return glm::all(glm::greaterThan(p, lo + margin / scale)) && glm::all(glm::lessThan(p, hi - margin / scale)); };
    for (const Mark& m : m_places)
        if (inside(m.at, 60.0f))
            h.ink(m.name, on(m.at), 26.0f, kInk.withAlpha(0.8f), TextAlign::Center);
    // What matters to you is always on the sheet, at its edge if need be.
    std::vector<glm::vec2> named; // next-door places: one name under the other
    for (const Mark& m : marks) {
        const glm::vec2 at = on(glm::clamp(m.at, lo + 16.0f / scale, hi - 16.0f / scale));
        h.disc(at, 9.0f, {0.95f, 0.92f, 0.84f, 1.0f});
        h.disc(at, 6.5f, kMark);
        const bool left = at.x > corner.x + paper.x - 330.0f;
        glm::vec2 name = at + glm::vec2(left ? -15.0f : 15.0f, 8.0f);
        for (bool moved = true; moved;) {
            moved = false;
            for (const glm::vec2& n : named)
                if (std::abs(n.x - name.x) < 130.0f && std::abs(n.y - name.y) < 23.0f) {
                    name.y = n.y + 24.0f;
                    moved = true;
                }
        }
        named.push_back(name);
        h.ink(m.name, name, 25.0f, kMark, left ? TextAlign::Right : TextAlign::Left);
    }
    // You, and the way you're facing.
    const glm::vec2 at = on(glm::clamp(you, lo + 16.0f / scale, hi - 16.0f / scale)), f{std::sin(yaw), -std::cos(yaw)}, r{-f.y, f.x};
    h.triangle(at + f * 21.0f, at + r * 13.0f - f * 14.0f, at - r * 13.0f - f * 14.0f, {0.95f, 0.92f, 0.84f, 1.0f});
    h.triangle(at + f * 16.0f, at + r * 9.0f - f * 10.5f, at - r * 9.0f - f * 10.5f, {0.10f, 0.28f, 0.52f, 1.0f});
    h.ink("N", corner + glm::vec2(paper.x - 34.0f, 72.0f), 30.0f, kInk, TextAlign::Center);
    h.triangle(corner + glm::vec2(paper.x - 34.0f, 16.0f), corner + glm::vec2(paper.x - 25.0f, 44.0f), corner + glm::vec2(paper.x - 43.0f, 44.0f), kInk);
    // A scale bar of a round length.
    const float metres = scale > 1.2f ? 100.0f : scale > 0.4f ? 250.0f : 500.0f;
    const glm::vec2 bar = corner + glm::vec2(26.0f, paper.y - 26.0f);
    h.rect(bar, {metres * scale, 4.0f}, kInk);
    h.ink(howFar(metres), bar + glm::vec2(0, -9.0f), 22.0f, kInk, TextAlign::Left);
}

} // namespace deck::tokyo
