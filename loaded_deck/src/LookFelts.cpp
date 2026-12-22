// The cloths: roulette, craps and blackjack layouts, and the wheel's number ring.
#include "Look.h"

#include <utility>

namespace deck::art {

namespace {
// Wool baize: a felted nap over a faint weave.
Finish baizeFinish()
{
    Finish f;
    f.roughness = 0.94f;
    f.relief = 0.9f;
    f.height = [](int x, int y) {
        return tileNoise(float(x) / 3.0f, float(y) / 5.0f, 2048, 11) + 0.6f * tileNoise(float(x) / 9.0f, float(y) / 3.0f, 2048, 12);
    };
    return f;
}
void nap(Canvas& c)
{
    c.each([](int x, int y, glm::vec3& p) {
        const float n = tileNoise(float(x) / 2.5f, float(y) / 4.0f, 2048, 21), m = tileNoise(float(x) / 90.0f, float(y) / 90.0f, 64, 22);
        p *= 0.86f + 0.18f * n + 0.10f * m;
    });
}

// A felt's pixels from its metres. Felts are stretched to a square image, so
// lettering is squeezed the other way.
struct FeltMap {
    glm::vec2 size;
    float n;
    glm::vec2 operator()(glm::vec2 p) const { return (p / size + 0.5f) * n; }
    float w(float metres) const { return metres / size.x * n; }
    float h(float metres) const { return metres / size.y * n; }
    float stretch() const { return size.y / size.x; }
};
// An outline as thick one way as the other once it's on the table.
void box(Canvas& c, const FeltMap& m, const layout::Rect& r, float metres, Ink ink)
{
    const glm::vec2 a = m(r.lo), b = m(r.hi), w(m.w(metres) * 0.5f, m.h(metres) * 0.5f);
    c.rect(a - w, {b.x + w.x, a.y + w.y}, ink);
    c.rect({a.x - w.x, b.y - w.y}, b + w, ink);
    c.rect({a.x - w.x, a.y + w.y}, {a.x + w.x, b.y - w.y}, ink);
    c.rect({b.x - w.x, a.y + w.y}, {b.x + w.x, b.y - w.y}, ink);
}
} // namespace

int rouletteFelt(redline::TextureLibrary& lib, const Fonts& f)
{
    using K = RouletteBet::Kind;
    constexpr int N = 2048;
    Canvas c(N, N, kBaize);
    const FeltMap m{layout::kRouletteSize, float(N)};
    const float stretch = m.stretch();
    const Ink cream{kCream, 0.95f};
    for (int n = 0; n < 38; ++n) {
        const layout::Rect r = layout::numberRect(n);
        const bool zero = n == 0 || n == 37;
        if (!zero)
            c.ellipse(m(r.mid()), {m.w(0.040f), m.h(0.056f)}, {isRed(n) ? kRed : kInk});
        c.text(f.deco, numberName(n), m(r.mid()), m.h(zero ? 0.050f : 0.046f), cream, 0.0f, stretch);
        box(c, m, r, 0.0045f, cream);
    }
    static const char* dozens[] = {"1ST 12", "2ND 12", "3RD 12"};
    for (int i = 0; i < 3; ++i) {
        RouletteBet d{K::Dozen}, col{K::Column};
        d.index = col.index = i;
        c.text(f.slab, dozens[i], m(layout::outsideRect(d).mid()), m.h(0.050f), cream, 0.0f, stretch);
        box(c, m, layout::outsideRect(d), 0.0045f, cream);
        c.text(f.slab, "2 TO 1", m(layout::outsideRect(col).mid()), m.h(0.030f), cream, 0.0f, stretch);
        box(c, m, layout::outsideRect(col), 0.0045f, cream);
    }
    const std::pair<K, const char*> outs[] = {{K::Low, "1 TO 18"}, {K::Even, "EVEN"}, {K::Red, ""},
                                              {K::Black, ""},      {K::Odd, "ODD"},   {K::High, "19 TO 36"}};
    for (const auto& [kind, name] : outs) {
        const layout::Rect r = layout::outsideRect({kind});
        if (kind == K::Red || kind == K::Black) {
            const glm::vec2 at = m(r.mid()), a{m.w(0.078f), 0}, b{0, m.h(0.042f)};
            c.polygon({at - a, at - b, at + a, at + b}, {kind == K::Red ? kRed : kInk});
        } else
            c.text(f.slab, name, m(r.mid()), m.h(0.044f), cream, 0.0f, stretch);
        box(c, m, r, 0.0045f, cream);
    }
    // The house's name along the far rail, and a gold line round the cloth.
    c.text(f.script, "The Fathom Club", m({0.42f, -0.46f}), m.h(0.060f), {kGold, 0.9f}, 0.0f, stretch);
    c.text(f.slab, "S.S. BELLWETHER", m({0.42f, -0.375f}), m.h(0.022f), {kGold, 0.75f}, 0.0f, stretch);
    box(c, m, {{-1.24f, -0.565f}, {1.24f, 0.565f}}, 0.004f, {kGold, 0.65f});
    nap(c);
    return addPainted(lib, "deck_roulette", c, 1.0f, baizeFinish());
}

int crapsFelt(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int N = 2048;
    Canvas c(N, N, kBaize);
    const FeltMap m{layout::kCrapsSize, float(N)};
    const float stretch = m.stretch();
    const Ink cream{kCream, 0.95f}, gold{kGold, 0.95f}, red{rgb(0xd23a33), 0.95f};
    static const char* points[] = {"4", "5", "SIX", "8", "NINE", "10"};
    static const char* odds[] = {"9 TO 5", "7 TO 5", "7 TO 6", "7 TO 6", "7 TO 5", "9 TO 5"};
    for (int i = 0; i < 6; ++i) {
        const layout::Rect r = layout::crapsRect(CrapsBet(int(CrapsBet::Place4) + i));
        c.text(f.deco, points[i], m(r.mid() + glm::vec2(0, -0.025f)), m.h(0.110f), red, 0.0f, stretch);
        c.text(f.slab, odds[i], m(r.mid() + glm::vec2(0, 0.088f)), m.h(0.030f), gold, 0.0f, stretch);
        box(c, m, r, 0.006f, cream);
    }
    const layout::Rect field = layout::crapsRect(CrapsBet::Field);
    c.text(f.deco, "FIELD", m(field.mid() + glm::vec2(0, 0.068f)), m.h(0.062f), gold, 0.0f, stretch);
    static const char* rolls[] = {"2", "3", "4", "9", "10", "11", "12"};
    for (int i = 0; i < 7; ++i) {
        const glm::vec2 p{-1.05f + 0.35f * float(i), field.mid().y - 0.055f}, at = m(p);
        if (i == 0 || i == 6) {
            c.ellipse(at, {m.w(0.058f), m.h(0.058f)}, cream);
            c.ellipse(at, {m.w(0.053f), m.h(0.053f)}, {kBaize});
            c.text(f.slab, i ? "TRIPLE" : "DOUBLE", m(p + glm::vec2(0, 0.084f)), m.h(0.018f), cream, 0.0f, stretch);
        }
        c.text(f.deco, rolls[i], at, m.h(0.060f), cream, 0.0f, stretch);
    }
    box(c, m, field, 0.006f, cream);
    const layout::Rect dont = layout::crapsRect(CrapsBet::DontPass), pass = layout::crapsRect(CrapsBet::Pass), odd = layout::crapsRect(CrapsBet::Odds);
    c.text(f.slab, "DON'T PASS BAR", m(dont.mid() - glm::vec2(0.12f, 0)), m.h(0.062f), red, 0.0f, stretch);
    for (int d = 0; d < 2; ++d) { // the barred twelve
        const glm::vec2 at{dont.mid().x + 0.62f + 0.115f * float(d), dont.mid().y};
        c.roundRect(m(at - 0.040f), m(at + 0.040f), 8.0f, cream);
        for (int i = 0; i < 6; ++i)
            c.ellipse(m(at + glm::vec2(i % 2 ? 0.020f : -0.020f, float(i / 2 - 1) * 0.024f)), {m.w(0.008f), m.h(0.008f)}, {kInk});
    }
    box(c, m, dont, 0.006f, cream);
    c.text(f.deco, "PASS LINE", m(pass.mid()), m.h(0.085f), cream, 0.0f, stretch);
    box(c, m, pass, 0.006f, cream);
    c.text(f.slab, "FREE ODDS   3-4-5 TIMES   PAID TRUE", m(odd.mid()), m.h(0.040f), gold, 0.0f, stretch);
    box(c, m, odd, 0.006f, cream);
    nap(c);
    return addPainted(lib, "deck_craps", c, 1.0f, baizeFinish());
}

int blackjackFelt(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int W = 2048, H = 1208; // the table's own shape, so arcs stay round
    Canvas c(W, H, rgb(0x12404f));
    const float s = float(W) / layout::kBlackjackSize.x;
    auto m = [&](glm::vec2 p) { return (p + layout::kBlackjackSize * 0.5f) * s; };
    const glm::vec2 mid = m({0.0f, layout::kArcZ});
    c.textArc(f.deco, "BLACKJACK PAYS 3 TO 2", mid, 0.42f * s, kPi * 0.5f, 0.046f * s, {kGold, 0.95f}, false);
    c.textArc(f.slab, "DEALER STANDS ON ALL 17s", mid, 0.525f * s, kPi * 0.5f, 0.026f * s, {kCream, 0.85f}, false);
    c.ring(mid, 0.575f * s, 0.578f * s, {kCream, 0.8f}, 0.35f, kPi - 0.35f);
    for (int i = 0; i < 7; ++i) {
        const glm::vec2 at = m(layout::blackjackSpot(i));
        c.ring(at, 0.052f * s, 0.056f * s, {kCream, 0.95f});
        c.star(at, 0.040f * s, 0.008f * s, 4, {kGold, 0.55f});
    }
    c.frame(m({-0.12f, -0.40f}), m({0.12f, -0.20f}), 3.0f, {kGold, 0.35f});
    nap(c);
    return addPainted(lib, "deck_blackjack", c, 1.0f, baizeFinish());
}

// The number ring of the wheel, seen from above: a disc across its 0.56 m.
int wheelRing(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int N = 2048;
    constexpr float R = 0.28f;
    Canvas c(N, N, rgb(0x3a1d10));
    const glm::vec2 mid(N * 0.5f);
    const float s = N * 0.5f / R, pitch = kTau / kPockets;
    for (int i = 0; i < kPockets; ++i) {
        const int n = kWheelOrder[size_t(i)];
        const glm::vec3 col = n == 0 || n == 37 ? rgb(0x0c6b3c) : isRed(n) ? kRed : kInk;
        const float a0 = float(i) * pitch, a1 = a0 + pitch, a = (a0 + a1) * 0.5f;
        c.ring(mid, 0.170f * s, RouletteWheel::kRotorR * s, {col}, a0, a1);
        c.text(f.deco, numberName(n), mid + glm::vec2(std::cos(a), std::sin(a)) * 0.243f * s, 0.0165f * s, {kCream}, a + kPi * 0.5f);
    }
    for (int i = 0; i < kPockets; ++i) {
        const glm::vec2 u(std::cos(float(i) * pitch), std::sin(float(i) * pitch));
        c.line(mid + u * RouletteWheel::kPocketOut * s, mid + u * RouletteWheel::kRotorR * s, 3.0f, {kGold});
    }
    c.ring(mid, (RouletteWheel::kPocketOut - 0.001f) * s, (RouletteWheel::kPocketOut + 0.001f) * s, {kGold});
    c.ring(mid, (RouletteWheel::kRotorR - 0.003f) * s, RouletteWheel::kRotorR * s, {kGold});
    Finish fin;
    fin.roughness = 0.28f;
    return addPainted(lib, "deck_wheel_ring", c, 1.0f, fin);
}

} // namespace deck::art
