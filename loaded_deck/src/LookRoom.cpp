// The room's own patterns and signs, and the list of every texture layer.
#include "Look.h"

#include <algorithm>
#include <map>

namespace deck {

namespace {
Look g_look;
std::map<std::string, glm::vec4> g_signs;

int photo(redline::TextureLibrary& lib, const char* name, float tileMetres, glm::vec3 flat, float roughness = 1.0f, float normal = 1.0f)
{
    redline::TextureLayerDesc d;
    d.name = std::string("deck_") + name;
    const std::string dir = std::string("textures/") + name + "/" + name;
    d.albedo = redline::assetPath(dir + "_diff.jpg");
    d.normal = redline::assetPath(dir + "_nor_gl.jpg");
    d.arm = redline::assetPath(dir + "_arm.jpg");
    d.tileMetres = tileMetres;
    d.flatColor = flat;
    d.roughness = roughness;
    d.normalStrength = normal;
    return lib.add(d);
}

enum class Grain { Smooth, Brushed, Woven };
int plainFinish(redline::TextureLibrary& lib, const char* name, glm::vec3 col, float roughness, float metal, float tile, Grain grain)
{
    constexpr int N = 512;
    Canvas c(N, N, col);
    auto h = [grain](int x, int y) {
        if (grain == Grain::Brushed)
            return tileNoise(float(x) / 32.0f, float(y), 512, 51);
        if (grain == Grain::Woven)
            return 0.5f + 0.25f * std::sin(float(x) * kTau / 8.0f) * (((y / 8) & 1) ? 1.0f : -1.0f) +
                   0.4f * tileNoise(float(x) / 4.0f, float(y) / 4.0f, 128, 52);
        return tileNoise(float(x) / 32.0f, float(y) / 32.0f, 16, 53);
    };
    c.each([&](int x, int y, glm::vec3& p) { p *= 0.90f + 0.14f * h(x, y); });
    Finish f;
    f.roughness = roughness;
    f.metalness = metal;
    f.relief = grain == Grain::Brushed ? 0.12f : grain == Grain::Woven ? 1.2f : 0.05f;
    f.height = h;
    return addPainted(lib, name, c, tile, f);
}
} // namespace

namespace art {

Fonts::Fonts()
{
    deco.load(redline::assetPath("fonts/abrilfatface/AbrilFatface-Regular.ttf"));
    slab.load(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    sans.load(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    script.load(redline::assetPath("fonts/lobster/Lobster-Regular.ttf"));
}

// An Axminster carpet in the manner of 1950s liners: overlapping waves, with a
// compass rose at every crossing. Tiles over 2 m.
int carpet(redline::TextureLibrary& lib)
{
    constexpr int N = 2048;
    Canvas c(N, N, kNavy);
    const float R = N / 8.0f;
    c.each([&](int x, int y, glm::vec3& p) {
        // Seigaiha: rows of half circles, each row in front of the one above it.
        const float fx = float(x), fy = float(y);
        const int here = int(std::floor(fy / (R * 0.5f)));
        for (int row = here + 2; row >= here - 1; --row) {
            const float cy = float(row) * R * 0.5f, shift = (row & 1) ? R : 0.0f;
            const float cx = std::round((fx - shift) / (2.0f * R)) * 2.0f * R + shift;
            const float d = std::hypot(fx - cx, fy - cy) / R;
            if (d > 1.0f || fy > cy)
                continue;
            p = d > 0.94f   ? kGold * 0.75f
                : d > 0.72f ? kTeal * 0.95f
                : d > 0.68f ? rgb(0x2f8f8b) * 0.8f
                : d > 0.46f ? kNavy * 1.3f
                : d > 0.42f ? rgb(0x2f8f8b) * 0.7f
                : d > 0.20f ? kOxblood
                            : kGold * 0.6f;
            return;
        }
    });
    auto rose = [&](glm::vec2 at, float r) {
        c.ellipse(at, glm::vec2(r), {kNavy * 0.8f});
        c.ring(at, r * 0.92f, r, {kGold * 0.85f});
        c.ring(at, r * 0.70f, r * 0.74f, {kGold * 0.7f});
        c.star(at, r * 0.68f, r * 0.13f, 4, {kCoral * 0.8f}, kPi * 0.25f);
        c.star(at, r * 0.88f, r * 0.15f, 4, {kGold * 0.95f});
        c.ellipse(at, glm::vec2(r * 0.10f), {kOxblood});
    };
    for (float x : {0.0f, 1.0f})
        for (float y : {0.0f, 1.0f})
            rose({x * N, y * N}, N * 0.135f);
    rose({N * 0.5f, N * 0.5f}, N * 0.135f);
    // Yarn: each tuft its own shade.
    c.each([](int x, int y, glm::vec3& p) {
        const float n = tileNoise(float(x) / 4.0f, float(y) / 4.0f, 512, 3), w = tileNoise(float(x) / 64.0f, float(y) / 64.0f, 32, 9);
        p *= 0.72f + 0.42f * n + 0.10f * w;
    });
    Finish f;
    f.roughness = 0.96f;
    f.relief = 2.2f;
    f.height = [](int x, int y) {
        return tileNoise(float(x) / 4.0f, float(y) / 4.0f, 512, 3) + 0.5f * tileNoise(float(x) / 2.0f, float(y) / 2.0f, 1024, 5);
    };
    return addPainted(lib, "deck_carpet", c, 2.0f, f);
}

// The frieze over the panelling: gold waves and leaping fish on teal lacquer.
// Its uv is 0..1, laid 4 m long by 1 m high.
int frieze(redline::TextureLibrary& lib)
{
    constexpr int W = 2048, H = 512;
    const glm::vec3 ground = rgb(0x0c3238);
    Canvas c(W, H, ground);
    for (int row = 0; row < 3; ++row)
        for (int i = -1; i <= 16; ++i) {
            const glm::vec2 at((float(i) + (row % 2 ? 0.5f : 0.0f)) * 128.0f, 390.0f + 90.0f * float(row));
            for (int k = 0; k < 4; ++k)
                c.ring(at, 88.0f - 20.0f * float(k), 92.0f - 20.0f * float(k), {kGold, 0.9f - 0.15f * float(k)}, -kPi, 0.0f);
        }
    for (int i = 0; i < 90; ++i) // stars
        c.star({tileNoise(float(i) * 3.1f, 0.5f, 997, 41) * W, tileNoise(float(i) * 5.7f, 7.5f, 997, 42) * 220.0f}, 5.0f, 2.0f, 4, {kGold, 0.6f});
    for (int i = 0; i < 4; ++i) { // fish over the waves
        const glm::vec2 at(256.0f + 512.0f * float(i), 150.0f + (i % 2 ? 24.0f : 0.0f));
        std::vector<glm::vec2> body;
        for (int k = 0; k < 40; ++k) {
            const float t = float(k) / 40.0f * kTau, x = std::cos(t) * 118.0f, w = 36.0f * (0.62f + 0.38f * std::cos(t));
            body.push_back(at + glm::vec2(x, std::sin(t) * w + x * x * 0.0042f - 20.0f));
        }
        c.polygon(body, {kGold});
        c.polygon({at + glm::vec2(-104, 28), at + glm::vec2(-176, 16), at + glm::vec2(-150, 60), at + glm::vec2(-168, 104)}, {kGold});
        c.polygon({at + glm::vec2(-10, -50), at + glm::vec2(-60, -96), at + glm::vec2(-54, -34)}, {kGold});
        c.ellipse(at + glm::vec2(84, 0), glm::vec2(6.0f), {ground});
        for (int k = 0; k < 3; ++k)
            c.ring(at + glm::vec2(66.0f - 34.0f * float(k), -14.0f + 3.0f * float(k)), 15.0f, 18.0f, {ground, 0.8f}, -1.2f, 1.2f);
    }
    c.rect({0, 0}, {float(W), 12}, {kGold});
    c.rect({0, float(H) - 12}, {float(W), float(H)}, {kGold});
    auto gilt = std::make_shared<Canvas>(c);
    Finish fin;
    fin.roughness = 0.25f;
    fin.metal = [gilt](int x, int y) { return gilt->at(x, y).r > 0.4f ? 1.0f : 0.0f; };
    fin.rough = [gilt](int x, int y) { return gilt->at(x, y).r > 0.4f ? 0.34f : 0.16f; };
    fin.relief = 1.2f;
    fin.height = [gilt](int x, int y) { return gilt->at(x, y).r; };
    return addPainted(lib, "deck_frieze", c, 1.0f, fin);
}


int signSheet(redline::TextureLibrary& lib, const Fonts& f)
{
    constexpr int N = 2048;
    Canvas c(N, N, kInk);
    // A plate with a border; remembers where it is and returns its middle.
    auto plate = [&](const char* name, glm::vec2 lo, glm::vec2 size, glm::vec3 back, glm::vec3 edge) {
        c.rect(lo, lo + size, {back});
        c.frame(lo + 8.0f, lo + size - 8.0f, 5.0f, {edge});
        g_signs[name] = glm::vec4(lo, lo + size) / float(N);
        return lo + size * 0.5f;
    };
    glm::vec2 m = plate("cashier", {0, 0}, {1024, 200}, kNavy, kGold);
    c.text(f.deco, "CASHIER", m, 96.0f, {kGold});
    m = plate("crew", {1024, 0}, {1024, 200}, rgb(0x7d1218), kCream);
    c.text(f.slab, "CREW ONLY", m, 104.0f, {kCream});
    m = plate("ballast", {0, 200}, {1024, 200}, rgb(0xe9b820), kInk);
    c.text(f.slab, "HEELING PUMP  NO. 2", m + glm::vec2(0, -26), 70.0f, {kInk});
    c.text(f.sans, "Officer of the watch to be told before any transfer", m + glm::vec2(0, 52), 27.0f, {kInk});
    m = plate("purser", {1024, 200}, {1024, 200}, kNavy, kGold);
    c.text(f.deco, "PURSER", m, 90.0f, {kGold});
    m = plate("limits", {0, 400}, {512, 512}, kNavy, kGold);
    c.text(f.script, "The Fathom Club", m + glm::vec2(0, -180), 44.0f, {kGold});
    static const char* rules[] = {"PLEASE KEEP DRINKS OFF", "THE CLOTH IN A SEAWAY", "", "NO BETS AFTER THE BALL", "LEAVES THE RIM", "",
                                  "CHIPS THAT SLIDE", "ARE CHIPS THAT PLAY"};
    for (int i = 0; i < 8; ++i)
        c.text(f.slab, rules[i], m + glm::vec2(0, -100.0f + 42.0f * float(i)), 28.0f, {kCream});
    // A poster: the ship by night.
    m = plate("poster", {512, 400}, {512, 768}, rgb(0x0f3a49), kGold);
    auto P = [&](float x, float y) { return m + glm::vec2(x, y); };
    c.ellipse(P(120, -210), glm::vec2(70.0f), {rgb(0xf5dfa0)});
    for (int i = 0; i < 6; ++i)
        c.rect(P(-240, 164.0f + 28.0f * float(i)), P(240, 172.0f + 28.0f * float(i)), {rgb(0x1f6d78), 0.8f});
    c.polygon({P(-225, 60), P(225, 30), P(170, 160), P(-190, 160)}, {kInk});
    c.polygon({P(-222, 75), P(220, 45), P(214, 62), P(-216, 92)}, {kCream});
    c.rect(P(-140, -5), P(130, 50), {kCream});
    c.rect(P(-90, -45), P(90, -5), {kCream});
    for (float x : {-60.0f, 30.0f}) {
        c.polygon({P(x, -45), P(x - 14, -140), P(x + 34, -140), P(x + 48, -45)}, {kRed});
        c.polygon({P(x - 10, -112), P(x - 14, -140), P(x + 34, -140), P(x + 38, -112)}, {kInk});
    }
    for (int i = 0; i < 11; ++i)
        c.ellipse(P(-125.0f + 24.0f * float(i), 22), glm::vec2(5.0f), {rgb(0xf6c95a)});
    c.text(f.deco, "BELLWETHER", P(0, -320), 56.0f, {kGold});
    c.text(f.slab, "FIVE NIGHTS TO ANYWHERE", P(0, 352), 32.0f, {kCream});
    m = plate("weather", {1024, 400}, {512, 512}, rgb(0xeae2cc), kInk);
    c.text(f.slab, "MASTER'S NOTICE", m + glm::vec2(0, -195), 48.0f, {kRed});
    static const char* note[] = {"Wind and sea rising after eleven.", "Gale by one, storm by three.", "Stabilising fins are housed",
                                 "for repair this voyage.", "Passengers will hold the rails.", "", "Breakwater at six."};
    for (int i = 0; i < 7; ++i)
        c.text(f.sans, note[i], m + glm::vec2(0, -115.0f + 46.0f * float(i)), 25.0f, {kInk});
    m = plate("limit", {1536, 400}, {512, 256}, kInk, kGold);
    c.text(f.slab, "MINIMUM $5", m + glm::vec2(0, -45), 62.0f, {kGold});
    c.text(f.slab, "LIMIT AS CALLED", m + glm::vec2(0, 45), 46.0f, {kCream});
    m = plate("onpuck", {1536, 656}, {256, 256}, glm::vec3(0.96f), glm::vec3(0.96f));
    c.text(f.deco, "ON", m, 84.0f, {kInk});
    m = plate("gauge", {1024, 912}, {1024, 200}, rgb(0xefeadb), kInk);
    for (int i = 0; i <= 20; ++i)
        c.rect({1064.0f + 46.0f * float(i), 1080.0f - (i % 5 ? 20.0f : 44.0f)}, {1068.0f + 46.0f * float(i), 1080.0f}, {kInk});
    c.text(f.slab, "TONS OF WATER", m + glm::vec2(0, -50), 38.0f, {kInk});
    m = plate("captain", {0, 912}, {512, 200}, kNavy, kGold);
    c.text(f.deco, "CAPTAIN", m + glm::vec2(0, -18), 64.0f, {kGold});
    c.text(f.slab, "O. LINDQVIST, MASTER", m + glm::vec2(0, 52), 26.0f, {kCream});
    { // his chart of the bay: drawn by eye, not to steer by
        const glm::vec3 land = rgb(0xd9c48f), paper = rgb(0xe9e3cf), shoal = rgb(0xb9d3d6), line = rgb(0x3a3a36), magenta = rgb(0x9a2f6b);
        m = plate("chart", {0, 1180}, {1024, 680}, paper, line);
        auto C = [&](float x, float y) { return glm::vec2(20.0f + x * 984.0f, 1200.0f + y * 640.0f); }; // 0..1, north up
        auto coast = [&](std::vector<glm::vec2> p, glm::vec2 out) { // land, with shallow water along it
            std::vector<glm::vec2> wide, in;
            for (const glm::vec2& q : p) {
                in.push_back(C(q.x, q.y));
                const bool edge = q.x <= 0.0f || q.x >= 1.0f || q.y <= 0.0f || q.y >= 1.0f;
                wide.push_back(edge ? in.back() : in.back() + out);
            }
            c.polygon(wide, {shoal});
            c.polygon(in, {land});
            for (size_t i = 0; i + 1 < in.size(); ++i)
                c.line(in[i], in[i + 1], 2.5f, {line});
        };
        coast({{0, 0}, {0.44f, 0}, {0.42f, 0.10f}, {0.35f, 0.16f}, {0.33f, 0.26f}, {0.27f, 0.36f}, {0.29f, 0.45f}, {0.23f, 0.52f}, {0.25f, 0.62f}, {0.33f, 0.70f}, {0.30f, 0.80f}, {0.21f, 0.86f}, {0.18f, 1}, {0, 1}}, {17, 6});
        coast({{0.44f, 0}, {0.58f, 0.07f}, {0.66f, 0.17f}, {0.69f, 0.30f}, {0.63f, 0.42f}, {0.57f, 0.52f}, {0.50f, 0.60f}, {0.41f, 0.67f}, {0.46f, 0.74f}, {0.48f, 0.86f}, {0.55f, 1}, {1, 1}, {1, 0}}, {-17, 8});
        Rng r(24);
        for (int i = 0; i < 90; ++i) { // soundings, fathoms: deeper to the south
            const glm::vec2 q{r.range(0.24f, 0.66f), r.range(0.10f, 0.97f)};
            const float left = q.y < 0.5f ? glm::mix(0.40f, 0.31f, q.y * 2.0f) : 0.36f, right = q.y < 0.4f ? 0.62f : q.y < 0.7f ? 0.43f : 0.45f;
            if (q.x > left && q.x < right)
                c.text(f.sans, std::to_string(3 + int(q.y * q.y * 60.0f + r.range(0.0f, 5.0f))), C(q.x, q.y), 13.0f, {line});
        }
        for (int i = 0; i < 9; ++i) { // the course in, and where she lies
            const glm::vec2 a = glm::mix(glm::vec2(0.40f, 1.0f), glm::vec2(0.365f, 0.70f), float(i) / 9.0f), b = glm::mix(glm::vec2(0.40f, 1.0f), glm::vec2(0.365f, 0.70f), (float(i) + 0.6f) / 9.0f);
            c.line(C(a.x, a.y), C(b.x, b.y), 2.5f, {magenta});
            const glm::vec2 d = glm::mix(glm::vec2(0.365f, 0.70f), glm::vec2(0.46f, 0.16f), float(i) / 9.0f), e = glm::mix(glm::vec2(0.365f, 0.70f), glm::vec2(0.46f, 0.16f), (float(i) + 0.6f) / 9.0f);
            c.line(C(d.x, d.y), C(e.x, e.y), 2.5f, {magenta});
        }
        c.ring(C(0.46f, 0.15f), 9.0f, 12.0f, {magenta});
        for (int i = 1; i < 8; ++i) {
            c.line(C(float(i) / 8.0f, 0), C(float(i) / 8.0f, 1), 1.0f, {line, 0.45f});
            c.line(C(0, float(i) / 8.0f), C(1, float(i) / 8.0f), 1.0f, {line, 0.45f});
        }
        c.ring(C(0.80f, 0.70f), 78.0f, 80.0f, {magenta});
        c.ring(C(0.80f, 0.70f), 60.0f, 61.5f, {magenta});
        c.star(C(0.80f, 0.70f), 74.0f, 9.0f, 4, {magenta});
        c.text(f.slab, "TOKYO WAN", C(0.80f, 0.20f), 46.0f, {line});
        c.text(f.sans, "SOUNDINGS IN FATHOMS", C(0.80f, 0.28f), 19.0f, {line});
        c.text(f.sans, "TOKYO", C(0.27f, 0.10f), 24.0f, {line});
        c.text(f.sans, "YOKOHAMA", C(0.13f, 0.44f), 22.0f, {line});
    }
    Finish fin;
    fin.roughness = 0.35f;
    return addPainted(lib, "deck_signs", c, 1.0f, fin);
}

} // namespace art

const Look& look() { return g_look; }

void registerLook(redline::TextureLibrary& lib)
{
    const art::Fonts f;
    Look& l = g_look;
    l.panelling = photo(lib, "dark_paneled_wood", 2.4f, {0.24f, 0.13f, 0.08f}, 0.65f);
    l.parquet = photo(lib, "herringbone_parquet", 2.0f, {0.36f, 0.22f, 0.13f}, 0.95f);
    l.marble = photo(lib, "marble_01", 1.6f, {0.75f, 0.73f, 0.70f}, 0.45f);
    l.leather = photo(lib, "brown_leather", 0.6f, {0.25f, 0.13f, 0.08f}, 0.8f);
    l.wool = photo(lib, "poly_wool_herringbone", 0.4f, {0.3f, 0.3f, 0.3f});
    l.darkWood = photo(lib, "dark_wood", 1.5f, {0.22f, 0.12f, 0.07f}, 0.5f);
    l.plaster = photo(lib, "white_plaster_02", 3.0f, {0.85f, 0.82f, 0.76f}, 1.0f, 0.5f);
    l.steel = photo(lib, "painted_metal_shutter", 2.0f, {0.5f, 0.5f, 0.48f});
    l.floorPlate = photo(lib, "metal_plate", 1.5f, {0.42f, 0.42f, 0.44f});
    l.carpet = art::carpet(lib);
    l.baize = plainFinish(lib, "deck_baize", art::kBaize, 0.95f, 0.0f, 0.12f, Grain::Woven);
    l.lacquer = plainFinish(lib, "deck_lacquer", glm::vec3(1.0f), 0.34f, 0.0f, 1.0f, Grain::Smooth);
    l.curtain = plainFinish(lib, "deck_curtain", glm::vec3(1.0f), 0.92f, 0.0f, 0.10f, Grain::Woven);
    l.brass = plainFinish(lib, "deck_brass", glm::vec3(1.0f), 0.26f, 1.0f, 0.5f, Grain::Brushed);
    l.frieze = art::frieze(lib);
    l.craps = art::crapsFelt(lib, f);
    l.cards = art::cardAtlas(lib, f);
    l.chips = art::chipAtlas(lib, f);
    l.dice = art::diceFaces(lib);
    l.signs = art::signSheet(lib, f);
}

glm::vec4 cardUv(int i)
{
    const float w = 1.0f / layout::kCardCols, h = 1.0f / layout::kCardRows;
    const float u = float(i % layout::kCardCols) * w, v = float(i / layout::kCardCols) * h;
    return {u, v, u + w, v + h};
}
glm::vec4 chipUv(int i) { return {float(i % 4) * 0.25f, float(i / 4) * 0.5f, float(i % 4 + 1) * 0.25f, float(i / 4 + 1) * 0.5f}; }
glm::vec4 reelUv(int reel, int stop)
{
    const float u = float(reel * 2 + stop / 11) / 6.0f, v = float(stop % 11) / 11.0f;
    return {u, v, u + 1.0f / 6.0f, v + 1.0f / 11.0f};
}
glm::vec4 signUv(const std::string& name, float* aspect)
{
    const auto it = g_signs.find(name);
    const glm::vec4 r = it == g_signs.end() ? glm::vec4(0, 0, 0.01f, 0.01f) : it->second;
    if (aspect)
        *aspect = (r.z - r.x) / (r.w - r.y);
    return r;
}

} // namespace deck
