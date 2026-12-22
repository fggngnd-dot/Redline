// Small printed things: cards, chips, reels, the slot's glass, the coin, dice.
#include "Look.h"

#include <algorithm>
#include <utility>

namespace deck::art {

namespace {
const char* rankName(int r)
{
    static const char* n[] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    return n[r - 1];
}

// A court card's half figure, drawn once each way up: hat, face, hair, coat.
void court(Canvas& c, glm::vec2 lo, glm::vec2 hi, int rank, int suit, bool down)
{
    const glm::vec2 mid = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    const float turn = down ? -1.0f : 1.0f;
    auto P = [&](float x, float y) { return mid + turn * glm::vec2(x, y) * h; };
    auto poly = [&](std::initializer_list<glm::vec2> pts, glm::vec3 col) {
        std::vector<glm::vec2> v;
        for (glm::vec2 p : pts)
            v.push_back(P(p.x, p.y));
        c.polygon(v, {col});
    };
    const bool red = suit == 1 || suit == 2;
    const glm::vec3 a = red ? kRed : rgb(0x1a2f5e), b = kGold, dark = kInk,
                    hair = rank == 12 ? rgb(0x7a3b18) : rank == 13 ? rgb(0xb9b2a5) : rgb(0x3a2415);
    // Coat: a wide chevron with bands and buttons.
    poly({{-0.95f, 0.0f}, {-0.80f, -0.30f}, {-0.25f, -0.42f}, {0.25f, -0.42f}, {0.80f, -0.30f}, {0.95f, 0.0f}}, a);
    for (float s : {-1.0f, 1.0f}) {
        poly({{s * 0.70f, 0.0f}, {s * 0.30f, -0.40f}, {s * 0.16f, -0.40f}, {s * 0.44f, 0.0f}}, b);
        poly({{s * 0.92f, 0.0f}, {s * 0.78f, -0.28f}, {s * 0.70f, -0.30f}, {s * 0.82f, 0.0f}}, kCream * 0.95f);
    }
    poly({{-0.20f, 0.0f}, {-0.12f, -0.38f}, {0.12f, -0.38f}, {0.20f, 0.0f}}, kCream * 0.97f);
    for (int i = 0; i < 3; ++i)
        c.ellipse(P(0.0f, -0.08f - 0.10f * float(i)), h * glm::vec2(0.045f, 0.022f), {dark});
    // Hair, face, features.
    c.ellipse(P(0.0f, -0.60f), h * glm::vec2(rank == 11 ? 0.34f : 0.40f, rank == 11 ? 0.17f : 0.21f), {hair});
    if (rank != 11)
        for (float s : {-1.0f, 1.0f})
            poly({{s * 0.40f, -0.60f}, {s * 0.44f, -0.40f}, {s * 0.24f, -0.42f}, {s * 0.24f, -0.60f}}, hair);
    c.ellipse(P(0.0f, -0.57f), h * glm::vec2(0.25f, 0.165f), {rgb(0xf3d9bd)});
    for (float x : {-0.10f, 0.10f}) {
        c.ellipse(P(x, -0.60f), h * glm::vec2(0.036f, 0.012f), {dark});
        c.line(P(x - 0.06f, -0.635f), P(x + 0.06f, -0.635f), 1.6f, {hair});
    }
    c.line(P(0.0f, -0.60f), P(0.03f, -0.545f), 1.4f, {rgb(0xb98c69)});
    c.line(P(-0.06f, -0.500f), P(0.06f, -0.500f), 2.2f, {kRed});
    // King: a beard and a crown. Queen: a tiara and pearls. Jack: an officer's cap.
    if (rank == 13) {
        poly({{-0.22f, -0.52f}, {-0.10f, -0.485f}, {0.10f, -0.485f}, {0.22f, -0.52f}, {0.10f, -0.36f}, {-0.10f, -0.36f}}, hair);
        poly({{-0.36f, -0.72f}, {-0.44f, -0.94f}, {-0.20f, -0.82f}, {0.0f, -0.98f}, {0.20f, -0.82f}, {0.44f, -0.94f}, {0.36f, -0.72f}}, b);
        poly({{-0.36f, -0.72f}, {-0.37f, -0.755f}, {0.37f, -0.755f}, {0.36f, -0.72f}}, a);
    } else if (rank == 12) {
        poly({{-0.30f, -0.73f}, {-0.18f, -0.82f}, {0.0f, -0.93f}, {0.18f, -0.82f}, {0.30f, -0.73f}}, b);
        c.ellipse(P(0.0f, -0.82f), h * glm::vec2(0.06f, 0.035f), {a});
        for (int i = -3; i <= 3; ++i)
            c.ellipse(P(float(i) * 0.055f, -0.40f + 0.004f * float(i * i)), h * glm::vec2(0.026f, 0.014f), {glm::vec3(0.98f)});
    } else {
        c.ellipse(P(0.0f, -0.77f), h * glm::vec2(0.36f, 0.085f), {a});
        poly({{-0.31f, -0.70f}, {-0.31f, -0.745f}, {0.31f, -0.745f}, {0.31f, -0.70f}}, dark);
        c.star(P(0.0f, -0.775f), h.y * 0.05f, h.y * 0.02f, 5, {b});
    }
}

// A reel symbol in a box -1..1; k = its half size in pixels.
void symbol(Canvas& c, Symbol s, glm::vec2 at, glm::vec2 k)
{
    auto P = [&](float x, float y) { return at + glm::vec2(x, y) * k; };
    auto E = [&](float x, float y, float rx, float ry, glm::vec3 col) { c.ellipse(P(x, y), k * glm::vec2(rx, ry), {col}); };
    auto poly = [&](std::initializer_list<glm::vec2> pts, glm::vec3 col) {
        std::vector<glm::vec2> v;
        for (glm::vec2 p : pts)
            v.push_back(P(p.x, p.y));
        c.polygon(v, {col});
    };
    const float pen = k.y * 0.16f;
    const glm::vec3 blue = rgb(0x1a2f5e), leaf = rgb(0x2e7d3a);
    switch (s) {
    case Symbol::Anchor:
        c.line(P(0, -0.55f), P(0, 0.8f), pen * 1.3f, {blue});
        c.line(P(-0.4f, -0.30f), P(0.4f, -0.30f), pen, {blue});
        E(0, -0.72f, 0.20f, 0.20f, blue);
        E(0, -0.72f, 0.09f, 0.09f, kCream);
        for (float d : {-1.0f, 1.0f}) {
            c.line(P(0, 0.8f), P(d * 0.45f, 0.62f), pen * 1.2f, {blue});
            c.line(P(d * 0.45f, 0.62f), P(d * 0.72f, 0.20f), pen * 1.1f, {blue});
            poly({{d * 0.90f, 0.28f}, {d * 0.52f, 0.24f}, {d * 0.74f, -0.06f}}, blue);
        }
        break;
    case Symbol::Lemon:
        E(0, 0, 0.80f, 0.60f, rgb(0xd9a514));
        E(0.86f, 0, 0.14f, 0.16f, rgb(0xd9a514));
        E(-0.05f, -0.06f, 0.70f, 0.48f, rgb(0xf2cc2e));
        E(-0.30f, -0.24f, 0.22f, 0.10f, rgb(0xfbeb9a));
        poly({{-0.75f, -0.1f}, {-0.98f, -0.55f}, {-0.45f, -0.45f}}, leaf);
        break;
    case Symbol::Gull:
        poly({{-0.98f, -0.45f}, {-0.45f, -0.62f}, {0.0f, -0.02f}, {0.45f, -0.62f}, {0.98f, -0.45f}, {0.45f, -0.36f}, {0.10f, 0.34f},
              {-0.10f, 0.34f}, {-0.45f, -0.36f}}, rgb(0x8ea4b3));
        for (float d : {-1.0f, 1.0f})
            poly({{d * 0.98f, -0.45f}, {d * 0.72f, -0.54f}, {d * 0.60f, -0.40f}}, kInk);
        E(0, 0.18f, 0.20f, 0.40f, glm::vec3(0.99f));
        E(0, -0.20f, 0.13f, 0.17f, glm::vec3(0.99f));
        poly({{-0.05f, -0.30f}, {0.05f, -0.30f}, {0.0f, -0.52f}}, rgb(0xe88a1a));
        poly({{-0.16f, 0.5f}, {0.16f, 0.5f}, {0.0f, 0.86f}}, rgb(0xb6c4ce));
        break;
    case Symbol::Bell:
        poly({{-0.66f, 0.48f}, {-0.44f, 0.15f}, {-0.36f, -0.42f}, {-0.16f, -0.66f}, {0.16f, -0.66f}, {0.36f, -0.42f}, {0.44f, 0.15f}, {0.66f, 0.48f}}, rgb(0xd49a1f));
        poly({{-0.24f, 0.36f}, {-0.24f, -0.35f}, {-0.10f, -0.55f}, {-0.02f, -0.55f}, {-0.10f, 0.36f}}, rgb(0xf7d873));
        c.line(P(-0.70f, 0.50f), P(0.70f, 0.50f), pen, {rgb(0x9a6a10)});
        E(0, 0.72f, 0.16f, 0.16f, rgb(0x9a6a10));
        E(0, -0.76f, 0.11f, 0.11f, rgb(0x9a6a10));
        break;
    case Symbol::Cherry:
        c.line(P(-0.42f, 0.25f), P(0.10f, -0.75f), pen * 0.6f, {leaf});
        c.line(P(0.45f, 0.30f), P(0.10f, -0.75f), pen * 0.6f, {leaf});
        poly({{0.10f, -0.75f}, {0.50f, -0.95f}, {0.92f, -0.72f}, {0.52f, -0.58f}}, leaf);
        for (float d : {-0.42f, 0.45f}) {
            E(d, 0.42f, 0.42f, 0.42f, rgb(0x9a0f1c));
            E(d - 0.03f, 0.38f, 0.35f, 0.35f, rgb(0xd21f2d));
            E(d - 0.14f, 0.24f, 0.10f, 0.08f, rgb(0xffb0a8));
        }
        break;
    case Symbol::Wheel: { // the ship's wheel
        const float r = std::min(k.x, k.y);
        for (int i = 0; i < 8; ++i) {
            const glm::vec2 d{std::cos(float(i) * kPi / 4), std::sin(float(i) * kPi / 4)};
            c.line(at + d * r * 0.15f, at + d * r * 0.98f, r * 0.11f, {rgb(0x7c2f12)});
            c.ellipse(at + d * r * 0.93f, glm::vec2(r * 0.09f), {rgb(0xc9641f)});
        }
        c.ring(at, r * 0.56f, r * 0.76f, {rgb(0xa8481a)});
        c.ring(at, r * 0.63f, r * 0.68f, {kGold});
        c.ellipse(at, glm::vec2(r * 0.24f), {kGold});
        c.star(at, r * 0.20f, r * 0.08f, 5, {kRed});
        break;
    }
    default: break;
    }
}
} // namespace

int cardAtlas(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int W = 2048, H = 2048;
    Canvas c(W, H, glm::vec3(0.96f, 0.95f, 0.92f));
    const glm::vec2 cell(float(W) / layout::kCardCols, float(H) / layout::kCardRows);
    const float sx = cell.x / layout::kCardW, sy = cell.y / layout::kCardH, stretch = sx / sy;
    auto cellAt = [&](int i) { return glm::vec2(float(i % layout::kCardCols), float(i / layout::kCardCols)) * cell; };
    for (int s = 0; s < 4; ++s)
        for (int r = 1; r <= 13; ++r) {
            const glm::vec2 mid = cellAt(s * 13 + r - 1) + cell * 0.5f;
            const Ink ink{s == 1 || s == 2 ? kRed : kInk};
            for (int e = 0; e < 2; ++e) { // both corners
                const float w = e ? -1.0f : 1.0f;
                c.text(f.deco, rankName(r), mid + w * glm::vec2(-cell.x * 0.385f, -cell.y * 0.405f), 0.0085f * sy, ink, e ? kPi : 0.0f,
                       stretch * (r == 10 ? 0.8f : 1.0f));
                c.suit(s, mid + w * glm::vec2(-cell.x * 0.385f, -cell.y * 0.295f), 0.0075f * sy, ink, e == 1);
            }
            if (r > 10) {
                const glm::vec2 lo = mid - cell * glm::vec2(0.275f, 0.40f), hi = mid + cell * glm::vec2(0.275f, 0.40f);
                court(c, lo, hi, r, s, false);
                court(c, lo, hi, r, s, true);
                c.frame(lo, hi, 2.0f, {rgb(0x1a2f5e)});
                c.suit(s, lo + cell * glm::vec2(0.09f, 0.065f), 0.010f * sy, ink);
                c.suit(s, hi - cell * glm::vec2(0.09f, 0.065f), 0.010f * sy, ink, true);
                continue;
            }
            // The pips, laid out as on every deck: rows by thirds and quarters.
            std::vector<glm::vec2> at;
            const auto pair = [&](float y) {
                at.push_back({-0.18f, y});
                at.push_back({0.18f, y});
            };
            if (r == 2 || r == 3) {
                at.push_back({0, -0.32f});
                at.push_back({0, 0.32f});
            }
            if (r >= 4) {
                pair(-0.32f);
                pair(0.32f);
            }
            if (r == 1 || r == 3 || r == 5 || r == 9) at.push_back({0, 0});
            if (r >= 6 && r <= 8) pair(0.0f);
            if (r == 7 || r == 8) at.push_back({0, -0.16f});
            if (r == 8) at.push_back({0, 0.16f});
            if (r >= 9) {
                pair(-0.107f);
                pair(0.107f);
            }
            if (r == 10) {
                at.push_back({0, -0.213f});
                at.push_back({0, 0.213f});
            }
            for (glm::vec2 p : at)
                c.suit(s, mid + p * cell, (r == 1 ? 0.030f : 0.0145f) * sy, ink, p.y > 0.01f);
        }
    // The back: waves and a compass rose in a white border.
    const glm::vec2 o = cellAt(layout::kCardBack), mid = o + cell * 0.5f, lo = o + cell * 0.06f, hi = o + cell * 0.94f;
    c.rect(lo, hi, {kOxblood});
    for (int i = 0; i < 20; ++i)
        for (int j = 0; j < 12; ++j) {
            const glm::vec2 p = lo + (hi - lo) * glm::vec2((float(j) + (i % 2 ? 0.5f : 0.0f)) / 11.5f, (float(i) + 0.5f) / 20.0f);
            c.ring(p, 5.0f, 6.5f, {kGold, 0.55f}, -kPi, 0.0f);
        }
    c.ellipse(mid, {0.018f * sx, 0.018f * sy}, {kNavy});
    c.star(mid, 0.0165f * sx, 0.003f * sx, 8, {kGold});
    c.frame(lo, hi, 3.0f, {kGold});
    Finish fin;
    fin.roughness = 0.42f; // plastic-coated stock
    return addPainted(lib, "deck_cards", c, 1.0f, fin);
}

int chipAtlas(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int W = 2048, H = 1024;
    Canvas c(W, H, rgb(0x222222));
    const glm::vec3 body[] = {rgb(0xe9e6dc), rgb(0xb5202a), rgb(0x1d7a49), rgb(0x1b1b1f), rgb(0x5a2f87), rgb(0xe2611c)};
    const glm::vec3 spot[] = {rgb(0x2a4d8f), rgb(0xefe9d6), rgb(0xefe9d6), rgb(0xd9a93a), rgb(0xe7b7d2), rgb(0x1b1b1f)};
    static const char* value[] = {"$1", "$5", "$25", "$100", "$500", "$1000"};
    for (int i = 0; i < layout::kDenoms; ++i) {
        const glm::vec2 mid(float(i % 4) * 512.0f + 256.0f, float(i / 4) * 512.0f + 256.0f);
        c.rect(mid - 256.0f, mid + 256.0f, {body[i]});
        for (int k = 0; k < 8; ++k) {
            const float a = float(k) * kTau / 8.0f;
            c.ring(mid, 188.0f, 255.0f, {spot[i]}, a - 0.15f, a + 0.15f);
            c.ellipse(mid + 218.0f * glm::vec2(std::cos(a + kPi / 8), std::sin(a + kPi / 8)), glm::vec2(9.0f), {spot[i]});
        }
        c.ring(mid, 178.0f, 184.0f, {spot[i]});
        c.ellipse(mid, glm::vec2(160.0f), {kCream});
        c.ring(mid, 148.0f, 152.0f, {body[i] * 0.8f});
        c.textArc(f.slab, "THE FATHOM CLUB", mid, 122.0f, -kPi * 0.5f, 27.0f, {kInk});
        c.textArc(f.slab, "S.S. BELLWETHER", mid, 122.0f, kPi * 0.5f, 27.0f, {kInk}, false);
        c.text(f.deco, value[i], mid, i > 3 ? 58.0f : 76.0f, {kInk}, 0.0f, i == 5 ? 0.85f : 1.0f);
    }
    Finish fin;
    fin.roughness = 0.55f; // pressed clay
    fin.relief = 0.35f;
    fin.height = [](int x, int y) { return tileNoise(float(x) / 3.0f, float(y) / 3.0f, 700, 31); };
    return addPainted(lib, "deck_chips", c, 1.0f, fin);
}

int reelArt(redline::TextureLibrary& lib)
{
    constexpr int W = 2048, H = 2048;
    Canvas c(W, H, kCream * 0.98f);
    const glm::vec2 cell(W / 6.0f, H / 11.0f);
    for (int r = 0; r < 3; ++r)
        for (int s = 0; s < Slot::kStops; ++s) {
            const glm::vec2 at((float(r * 2 + s / 11) + 0.5f) * cell.x, (float(s % 11) + 0.5f) * cell.y);
            symbol(c, Slot::strip(r)[size_t(s)], at, {cell.x * 0.30f, cell.y * 0.52f});
        }
    for (int i = 0; i <= 6; ++i)
        c.line({float(i) * cell.x, 0}, {float(i) * cell.x, float(H)}, 8.0f, {kGold * 0.8f});
    Finish fin;
    fin.roughness = 0.4f;
    return addPainted(lib, "deck_reels", c, 1.0f, fin);
}

int paytable(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int W = 1024, H = 1024;
    Canvas c(W, H, kOxblood);
    c.each([](int, int y, glm::vec3& p) { p = glm::mix(rgb(0x7d1a1f), rgb(0x2a0a14), float(y) / float(H)); });
    const glm::vec2 sun(512, 1180);
    for (int i = 0; i < 24; ++i) { // a sunburst
        const float a = float(i) * kTau / 24.0f;
        c.polygon({sun, sun + 1500.0f * glm::vec2(std::cos(a), std::sin(a)), sun + 1500.0f * glm::vec2(std::cos(a + 0.13f), std::sin(a + 0.13f))},
                  {rgb(0xd0562c), 0.22f});
    }
    c.text(f.script, "Loaded Deck", {512, 130}, 105.0f, {rgb(0xffd977)});
    const std::pair<Symbol, const char*> rows[] = {{Symbol::Wheel, "5000"}, {Symbol::Cherry, "1000"}, {Symbol::Bell, "200"},
                                                   {Symbol::Gull, "100"},   {Symbol::Lemon, "50"},    {Symbol::Anchor, "25"}};
    for (int i = 0; i < 6; ++i) {
        const float y = 285.0f + 98.0f * float(i);
        c.roundRect({90, y - 43}, {934, y + 43}, 20.0f, {kCream, 0.92f});
        for (int k = 0; k < 3; ++k)
            symbol(c, rows[i].first, {170.0f + 110.0f * float(k), y}, {42, 36});
        c.text(f.deco, rows[i].second, {760, y}, 52.0f, {kOxblood});
    }
    c.text(f.slab, "ANY TWO CHERRIES 10      ANY CHERRY 2", {512, 880}, 40.0f, {rgb(0xffd977)});
    c.text(f.slab, "ONE DOLLAR      CENTRE LINE PAYS", {512, 960}, 34.0f, {kCream});
    c.frame({14, 14}, {float(W) - 14, float(H) - 14}, 9.0f, {kGold});
    Finish fin;
    fin.roughness = 0.2f;
    return addPainted(lib, "deck_paytable", c, 1.0f, fin);
}

int coinFace(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int N = 512;
    auto relief = std::make_shared<Canvas>(N, N, glm::vec3(0.0f)); // white stands proud
    const glm::vec2 mid(N * 0.5f);
    relief->ring(mid, 238.0f, 256.0f, {glm::vec3(1.0f)});
    for (int i = 0; i < 72; ++i)
        relief->ellipse(mid + 230.0f * glm::vec2(std::cos(float(i) * kTau / 72), std::sin(float(i) * kTau / 72)), glm::vec2(4.0f), {glm::vec3(0.8f)});
    relief->textArc(f.deco, "S.S. BELLWETHER", mid, 190.0f, -kPi * 0.5f, 34.0f, {glm::vec3(0.8f)});
    relief->textArc(f.deco, "ONE DOLLAR", mid, 190.0f, kPi * 0.5f, 34.0f, {glm::vec3(0.8f)}, false);
    symbol(*relief, Symbol::Wheel, mid, glm::vec2(128.0f));
    Canvas c(N, N, rgb(0xd6d3cb));
    c.each([&](int x, int y, glm::vec3& p) { p *= 0.72f + 0.28f * std::min(1.0f, relief->at(x, y).r * 1.2f); }); // dirt in the low parts
    Finish fin;
    fin.roughness = 0.30f;
    fin.metalness = 1.0f;
    fin.relief = 1.6f;
    fin.height = [relief](int x, int y) { return relief->at(x, y).r; };
    return addPainted(lib, "deck_coin", c, 1.0f, fin);
}

int diceFaces(redline::TextureLibrary& lib)
{
    Canvas c(768, 512, rgb(0xb0101e));
    for (int n = 1; n <= 6; ++n) {
        const glm::vec2 mid(float((n - 1) % 3) * 256.0f + 128.0f, float((n - 1) / 3) * 256.0f + 128.0f);
        auto pip = [&](float x, float y) { c.ellipse(mid + glm::vec2(x, y) * 66.0f, glm::vec2(27.0f), {glm::vec3(0.97f)}); };
        if (n % 2) pip(0, 0);
        if (n >= 2) { pip(-1, -1); pip(1, 1); }
        if (n >= 4) { pip(1, -1); pip(-1, 1); }
        if (n == 6) { pip(-1, 0); pip(1, 0); }
    }
    Finish fin;
    fin.roughness = 0.12f; // polished cellulose, pips flush
    return addPainted(lib, "deck_dice", c, 1.0f, fin);
}

} // namespace deck::art
