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


// The number ring of the wheel, seen from above: a disc across its 0.56 m.

} // namespace deck::art
