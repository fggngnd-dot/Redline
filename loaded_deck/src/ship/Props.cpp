#include "../Geo.h"
#include "Games.h"

#include <algorithm>

namespace deck {
using namespace finish;
using namespace layout;
using redline::Material;

void Night::collect(int amount, int stake)
{
    cash += amount;
    const int gain = amount - stake;
    if (gain > 0) {
        won += gain;
        // The house minds a big win more than a small one.
        heat = std::min(100.0f, heat + 9.0f * float(gain) / float(tableMax()));
    } else
        lost -= gain;
}

bool Table::pointAt(const Hands& h, float y, glm::vec2& out) const
{
    const glm::vec3 o = toTable(h.eye), d = turnToTable(h.ray);
    if (d.y > -1e-3f)
        return false;
    const glm::vec3 p = o + d * ((y - o.y) / d.y);
    out = {p.x, p.z};
    return true;
}

void Table::chooseChip(const Hands& h, Night& night)
{
    if (h.scroll != 0.0f)
        night.chip = std::clamp(night.chip + (h.scroll > 0 ? 1 : -1), 0, kDenoms - 1);
}

namespace {
void chipMesh(Geo& g, int i)
{
    static const glm::vec3 body[] = {{0.80f, 0.78f, 0.70f}, {0.46f, 0.014f, 0.022f}, {0.012f, 0.19f, 0.065f}, {0.011f, 0.011f, 0.014f}, {0.10f, 0.028f, 0.24f}, {0.75f, 0.12f, 0.011f}};
    static const glm::vec3 spot[] = {{0.022f, 0.075f, 0.27f}, {0.86f, 0.81f, 0.67f}, {0.86f, 0.81f, 0.67f}, {0.69f, 0.40f, 0.042f}, {0.80f, 0.47f, 0.64f}, {0.011f, 0.011f, 0.014f}};
    const glm::vec4 uv = chipUv(i);
    const glm::vec2 mid{(uv.x + uv.z) * 0.5f, (uv.y + uv.w) * 0.5f};
    const Skin face = cloth(look().chips);
    // The atlas is twice as wide as high, so the picture's circle is an oval in it.
    for (int e = 0; e < 2; ++e) {
        const float y = e ? 0.0f : kChipThick;
        const glm::vec3 up(0, e ? -1.0f : 1.0f, 0);
        const uint32_t c = g.put({0, y, 0}, up, face, mid);
        for (int k = 0; k < 40; ++k) {
            const float a = float(k) * kTau / 40;
            g.put({kChipR * std::cos(a), y, kChipR * std::sin(a)}, up, face, mid + glm::vec2(std::cos(a) * (uv.z - uv.x), std::sin(a) * (uv.w - uv.y)) * 0.495f);
        }
        for (uint32_t k = 0; k < 40; ++k)
            e ? g.addTriangle(c, c + 1 + k, c + 1 + (k + 1) % 40) : g.addTriangle(c, c + 1 + (k + 1) % 40, c + 1 + k);
    }
    for (int k = 0; k < 40; ++k) { // the edge, with its eight inserts
        const float a = float(k) * kTau / 40, b = float(k + 1) * kTau / 40;
        const Skin s = cloth(look().lacquer, k % 5 == 0 || k % 5 == 4 ? spot[i] : body[i]);
        const glm::vec3 na{std::cos(a), 0, std::sin(a)}, nb{std::cos(b), 0, std::sin(b)};
        const uint32_t q = g.put(nb * kChipR, nb, s, {0, 0});
        g.put(na * kChipR, na, s, {0.01f, 0});
        g.put(na * kChipR + glm::vec3(0, kChipThick, 0), na, s, {0.01f, 0.01f});
        g.put(nb * kChipR + glm::vec3(0, kChipThick, 0), nb, s, {0, 0.01f});
        g.addTriangle(q, q + 1, q + 2);
        g.addTriangle(q, q + 2, q + 3);
    }
}

// Lying face up, its top edge toward -z, corners rounded.
void cardMesh(Geo& g, int index)
{
    auto corner = roundedOutline({kCardW * 0.5f, kCardH * 0.5f}, 0.0035f, 4);
    for (int e = 0; e < 2; ++e) {
        const glm::vec4 uv = cardUv(e ? kCardBack : index);
        const float y = e ? 0.0f : 0.0004f;
        const glm::vec3 up(0, e ? -1.0f : 1.0f, 0);
        const Skin s = cloth(look().cards);
        auto at = [&](glm::vec2 p) {
            const glm::vec2 t{(e ? -p.x : p.x) / kCardW + 0.5f, p.y / kCardH + 0.5f};
            return glm::vec2(glm::mix(uv.x, uv.z, t.x), glm::mix(uv.y, uv.w, t.y));
        };
        const uint32_t c = g.put({0, y, 0}, up, s, at({0, 0}));
        for (const glm::vec2& p : corner)
            g.put({p.x, y, p.y}, up, s, at(p));
        const auto n = uint32_t(corner.size());
        for (uint32_t k = 0; k < n; ++k)
            e ? g.addTriangle(c, c + 1 + (k + 1) % n, c + 1 + k) : g.addTriangle(c, c + 1 + k, c + 1 + (k + 1) % n);
    }
}

void dieMesh(Geo& g)
{
    constexpr float h = TableDice::kSize * 0.5f, b = 0.0006f;
    const Skin s = cloth(look().dice);
    for (int n = 1; n <= 6; ++n) {
        const glm::vec3 up = TableDice::faceNormal(n), a = std::abs(up.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), c = glm::cross(up, a);
        const glm::vec2 lo{float((n - 1) % 3) / 3.0f, float((n - 1) / 3) * 0.5f};
        const glm::vec3 m = up * h, x = a * (h - b), y = c * (h - b);
        g.picture(m - x - y, m + x - y, m + x + y, m - x + y, s, {lo.x + 0.004f, lo.y + 0.006f, lo.x + 0.329f, lo.y + 0.494f});
        for (const glm::vec3& e : {a, c}) { // bevels along the edges shared with the next faces
            for (float side : {-1.0f, 1.0f}) {
                const glm::vec3 out = e * side, along = glm::cross(up, out) * (h - b), p = up * h + out * (h - b), q = up * (h - b) + out * h;
                g.face(p + along, p - along, q - along, q + along, cloth(look().lacquer, {0.43f, 0.005f, 0.013f}));
            }
        }
    }
}

void coinMesh(Geo& g)
{
    constexpr float r = CoinPusher::kCoinR, h = CoinPusher::kCoinThick * 0.5f;
    g.disc({0, h, 0}, r, cloth(look().coin), 28, {0.5f, 0.5f}, 0.5f);
    g.disc({0, -h, 0}, r, cloth(look().coin), 28, {0.5f, 0.5f}, 0.5f, true);
    g.turned({0, -h, 0}, {{r, 0.0f}, {r, 2 * h}}, metal({0.80f, 0.79f, 0.75f}, 0.3f), 28);
}

// A printed cloth cut to an outline (anticlockwise from above), the print filling `size`.
void felt(Geo& g, const std::vector<glm::vec2>& cut, glm::vec2 size, float y, int layer)
{
    const Skin s = cloth(layer);
    const uint32_t c = g.put({0, y, 0}, {0, 1, 0}, s, {0.5f, 0.5f});
    for (const glm::vec2& p : cut)
        g.put({p.x, y, p.y}, {0, 1, 0}, s, p / size + 0.5f);
    const auto n = uint32_t(cut.size());
    for (uint32_t k = 0; k < n; ++k)
        g.addTriangle(c, c + 1 + k, c + 1 + (k + 1) % n);
}
std::vector<glm::vec2> blackjackCut()
{
    const float X = kBlackjackSize.x * 0.5f, Z = kBlackjackSize.y * 0.5f;
    std::vector<glm::vec2> o{{X - 0.04f, -Z + 0.03f}, {-X + 0.04f, -Z + 0.03f}};
    for (int i = 0; i <= 32; ++i) {
        const float a = kPi - float(i) / 32.0f * kPi;
        o.push_back({(X - 0.04f) * std::cos(a), -Z + 0.18f + (2 * Z - 0.22f) * std::pow(std::sin(a), 0.75f)});
    }
    return o;
}
} // namespace

const redline::Mesh* Props::keep(redline::MeshData& d)
{
    m_all.push_back(std::make_unique<redline::Mesh>(d));
    return m_all.back().get();
}

Props::Props()
{
    for (int i = 0; i < kDenoms; ++i) {
        Geo g;
        chipMesh(g, i);
        m_chips.push_back(std::make_unique<redline::Mesh>(g.data()));
    }
    for (int i = 0; i <= kCardBack; ++i) {
        Geo g;
        cardMesh(g, i);
        m_cards.push_back(std::make_unique<redline::Mesh>(g.data()));
    }
    auto make = [&](auto&& build) {
        Geo g;
        build(g);
        return keep(g.data());
    };
    die = make(dieMesh);
    coin = make(coinMesh);
    ball = make([](Geo& g) { g.ellipsoid({0, 0, 0}, glm::vec3(RouletteWheel::kBallR), {0.90f, 0.87f, 0.78f}, Material::Gem, 24, 16); });
    marker = make([](Geo& g) { // the brass dolly on a winning number
        g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.016f, 0.0f}, {0.017f, 0.004f}, {0.008f, 0.010f}, {0.006f, 0.030f}, {0.012f, 0.040f}, {0.010f, 0.052f}, {0.0f, 0.058f}}, brass(), 24);
    });
    for (int k = 0; k < 2; ++k)
        puck[k] = make([k](Geo& g) { // the ON / OFF puck
            g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.036f, 0.0f}, {0.038f, 0.003f}, {0.036f, 0.012f}}, cloth(look().lacquer, k ? glm::vec3(0.8f) : glm::vec3(0.02f)), 32);
            if (k) {
                const glm::vec4 uv = signUv("onpuck");
                g.disc({0, 0.0122f, 0}, 0.036f, cloth(look().signs), 32, {(uv.x + uv.z) * 0.5f, (uv.y + uv.w) * 0.5f}, (uv.z - uv.x) * 0.5f);
            } else
                g.disc({0, 0.012f, 0}, 0.036f, cloth(look().lacquer, glm::vec3(0.02f)), 32);
        });
    ring = make([](Geo& g) { // the soft ring round what you're pointing at
        g.turned({0, 0, 0}, {{0.030f, 0.0f}, {0.033f, 0.0f}, {0.033f, 0.0015f}, {0.030f, 0.0015f}}, glow({0.9f, 0.62f, 0.25f}), 36);
    });
    rouletteFelt = make([](Geo& g) { felt(g, roundedOutline(kRouletteSize * 0.5f - 0.02f, 0.10f), kRouletteSize, kRouletteFelt + 0.0015f, look().roulette); });
    crapsFelt = make([](Geo& g) { felt(g, roundedOutline(kCrapsSize * 0.5f, 0.10f), kCrapsSize, kCrapsBed + 0.0015f, look().craps); });
    blackjackFelt = make([](Geo& g) { felt(g, blackjackCut(), kBlackjackSize, kBlackjackFelt + 0.0015f, look().blackjack); });
}

void Props::stack(const Stage& s, const glm::vec3& p, const glm::mat3& r, int amount) const
{
    int n = 0;
    for (int i = kDenoms - 1; i >= 0; --i)
        for (; amount >= kDenom[i]; amount -= kDenom[i], ++n) {
            const int pile = n / 20, k = n % 20; // no pile over twenty high
            const float wob = float((n * 7919) % 100) / 100.0f;
            const glm::vec3 side = r * glm::vec3(float(pile % 3) * 0.042f, 0, -float(pile / 3) * 0.042f);
            s.put(chip(i), p + side + glm::vec3((wob - 0.5f) * 0.0012f, float(k) * kChipThick, (0.5f - wob) * 0.0011f), r * yawed(wob * kTau));
            if (n > 120)
                return;
        }
}

} // namespace deck
