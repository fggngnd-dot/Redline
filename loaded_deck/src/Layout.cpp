#include "Layout.h"

#include <algorithm>

namespace deck::layout {
using K = RouletteBet::Kind;

Rect numberRect(int n)
{
    if (n == 0 || n == 37) { // 0 nearer the players
        const float half = 1.5f * kCellH, z = n == 0 ? kGridZ + half : kGridZ;
        return {{kGridX - kZeroW, z}, {kGridX, z + half}};
    }
    const int col = (n - 1) / 3, row = 2 - (n - 1) % 3; // 1, 4, 7... nearest the players
    const glm::vec2 lo{kGridX + float(col) * kCellW, kGridZ + float(row) * kCellH};
    return {lo, lo + glm::vec2(kCellW, kCellH)};
}

Rect outsideRect(const RouletteBet& b)
{
    if (b.kind == K::Column) {
        const float z = kGridZ + float(2 - b.index) * kCellH;
        return {{kGridRight, z}, {kGridRight + kCellW, z + kCellH}};
    }
    if (b.kind == K::Dozen) {
        const float x = kGridX + float(b.index) * 4.0f * kCellW;
        return {{x, kGridBottom}, {x + 4.0f * kCellW, kGridBottom + kOutH}};
    }
    static constexpr K order[] = {K::Low, K::Even, K::Red, K::Black, K::Odd, K::High};
    for (int i = 0; i < 6; ++i)
        if (order[i] == b.kind) {
            const float x = kGridX + float(i) * 2.0f * kCellW;
            return {{x, kGridBottom + kOutH}, {x + 2.0f * kCellW, kGridBottom + 2.0f * kOutH}};
        }
    return {};
}

glm::vec2 chipSpot(const RouletteBet& b)
{
    if (int(b.kind) > int(K::SixLine))
        return outsideRect(b).mid();
    if (b.kind == K::TopLine)
        return {kGridX, kGridBottom};
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (int n : b.numbers)
        if (n >= 0) {
            lo = glm::min(lo, numberRect(n).lo);
            hi = glm::max(hi, numberRect(n).hi);
        }
    glm::vec2 at = (lo + hi) * 0.5f;
    if (b.kind == K::Street || b.kind == K::SixLine)
        at.y = kGridBottom; // on the outside line
    return at;
}

std::optional<RouletteBet> rouletteAt(glm::vec2 p)
{
    auto inside = [](K kind, std::initializer_list<int> n) {
        RouletteBet b{kind};
        std::copy(n.begin(), n.end(), b.numbers.begin());
        std::sort(b.numbers.begin(), b.numbers.begin() + int(n.size()));
        return b;
    };
    constexpr float near = 0.022f; // a chip this close to a line is on it
    const bool line = std::abs(p.y - kGridBottom) < near;
    if (std::abs(p.x - kGridX) < near && line)
        return inside(K::TopLine, {0, 37, 1, 2, 3});
    if (p.x >= kGridX && p.x <= kGridRight && p.y >= kGridZ && p.y <= kGridBottom + near) {
        const float fx = (p.x - kGridX) / kCellW, fz = (std::min(p.y, kGridBottom - 0.001f) - kGridZ) / kCellH;
        const int col = std::clamp(int(fx), 0, 11), row = std::clamp(int(fz), 0, 2);
        const int n = col * 3 + 3 - row;
        // The nearest line between columns / between rows, if it's close.
        const int cl = int(std::round(fx)), rl = int(std::round(fz));
        const bool onCol = std::abs(fx - float(cl)) * kCellW < near && cl >= 1 && cl <= 11;
        const bool onRow = std::abs(fz - float(rl)) * kCellH < near && rl >= 1 && rl <= 2;
        if (line) {
            if (onCol) {
                const int a = (cl - 1) * 3 + 1;
                return inside(K::SixLine, {a, a + 1, a + 2, a + 3, a + 4, a + 5});
            }
            const int a = col * 3 + 1;
            return inside(K::Street, {a, a + 1, a + 2});
        }
        if (onCol && onRow) {
            const int a = (cl - 1) * 3 + 3 - rl; // the lower number of the row above the line
            return inside(K::Corner, {a, a + 1, a + 3, a + 4});
        }
        if (onCol)
            return inside(K::Split, {(cl - 1) * 3 + 3 - row, cl * 3 + 3 - row});
        if (onRow)
            return inside(K::Split, {col * 3 + 3 - rl, col * 3 + 4 - rl});
        return inside(K::Straight, {n});
    }
    for (int z : {0, 37})
        if (numberRect(z).has(p))
            return std::abs(p.y - (kGridZ + 1.5f * kCellH)) < near ? inside(K::Split, {0, 37}) : inside(K::Straight, {z});
    for (int k = int(K::Column); k <= int(K::High); ++k)
        for (int i = 0; i < (k <= int(K::Dozen) ? 3 : 1); ++i) {
            RouletteBet b{K(k)};
            b.index = i;
            if (outsideRect(b).has(p))
                return b;
        }
    return std::nullopt;
}

bool sameBet(const RouletteBet& a, const RouletteBet& b) { return a.kind == b.kind && a.numbers == b.numbers && a.index == b.index; }

std::string betName(const RouletteBet& b)
{
    std::string list;
    for (int n : b.numbers)
        if (n >= 0)
            list += (list.empty() ? "" : ", ") + std::string(numberName(n));
    static const char* ord[] = {"1st", "2nd", "3rd"};
    switch (b.kind) {
    case K::Straight: return "Straight up " + list;
    case K::Split: return "Split " + list;
    case K::Street: return "Street " + list;
    case K::Corner: return "Corner " + list;
    case K::TopLine: return "Top line " + list;
    case K::SixLine: return "Six line " + list;
    case K::Column: return std::string(ord[b.index]) + " column";
    case K::Dozen: return std::string(ord[b.index]) + " dozen";
    case K::Red: return "Red";
    case K::Black: return "Black";
    case K::Odd: return "Odd";
    case K::Even: return "Even";
    case K::Low: return "1 to 18";
    default: return "19 to 36";
    }
}

Rect crapsRect(CrapsBet b)
{
    constexpr float left = -1.44f, right = 1.44f, box = (right - left) / 6.0f;
    switch (b) {
    case CrapsBet::Pass: return {{left, 0.20f}, {right, 0.35f}};
    case CrapsBet::Odds: return {{left, 0.38f}, {right, 0.52f}};
    case CrapsBet::DontPass: return {{left, 0.04f}, {right, 0.17f}};
    case CrapsBet::Field: return {{left, -0.24f}, {right, 0.01f}};
    default: {
        const float x = left + float(int(b) - int(CrapsBet::Place4)) * box;
        return {{x, -0.52f}, {x + box, -0.27f}};
    }
    }
}
const char* crapsName(CrapsBet b)
{
    static const char* names[] = {"Pass line", "Don't pass", "Free odds", "Field", "Place the 4", "Place the 5",
                                  "Place the 6", "Place the 8", "Place the 9", "Place the 10"};
    return int(b) < int(CrapsBet::Count) ? names[int(b)] : "";
}

glm::vec2 blackjackSpot(int i)
{
    // As printed on the modelled table, from the dealer's right hand round.
    static constexpr glm::vec2 at[] = {{-0.6622f, -0.1033f}, {-0.5279f, 0.1343f}, {-0.2920f, 0.2981f}, {0.0f, 0.3564f}, {0.2920f, 0.2981f}, {0.5279f, 0.1343f}, {0.6622f, -0.1033f}};
    return at[i];
}
} // namespace deck::layout
