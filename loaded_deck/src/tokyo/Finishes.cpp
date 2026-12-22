// What Tokyo is made of: photo-scanned ground and concrete (Poly Haven, CC0),
// and the finishes no library had, painted here: small glazed wall tiles, black
// weatherboard, grey clay roof tiles, corrugated tin, tram setts.
#include "../Paint.h"
#include "City.h"

#include <algorithm>

namespace deck::tokyo {

namespace {
Finishes g_f;

int photo(redline::TextureLibrary& lib, const char* name, float tile, glm::vec3 flat, float roughness = 1.0f, float normal = 1.0f)
{
    redline::TextureLayerDesc d;
    d.name = std::string("tokyo_") + name;
    const std::string dir = std::string("textures/") + name + "/" + name;
    d.albedo = redline::assetPath(dir + "_diff.jpg");
    d.normal = redline::assetPath(dir + "_nor_gl.jpg");
    d.arm = redline::assetPath(dir + "_arm.jpg");
    d.tileMetres = tile;
    d.flatColor = flat;
    d.roughness = roughness;
    d.normalStrength = normal;
    return lib.add(d);
}

// Rows of rectangles with joints: glazed tile, boards, setts. gap in pixels.
int rows(redline::TextureLibrary& lib, const char* name, int across, int down, float gap, bool brickwork, glm::vec3 a, glm::vec3 b, glm::vec3 joint,
         float tileMetres, float roughness, float relief, float dirt)
{
    constexpr int N = 1024;
    Canvas c(N, N, a);
    const float w = float(N) / float(across), h = float(N) / float(down);
    auto edge = [=](int x, int y) { // 0 in the joint .. 1 on the face
        const int row = int(float(y) / h);
        const float fx = std::fmod(float(x) + (brickwork && row % 2 ? w * 0.5f : 0.0f), w), fy = std::fmod(float(y), h);
        const float d = std::min(std::min(fx, w - fx), std::min(fy, h - fy));
        return glm::clamp((d - gap * 0.5f) / 2.5f, 0.0f, 1.0f);
    };
    c.each([&](int x, int y, glm::vec3& p) {
        const int row = int(float(y) / h), col = int((float(x) + (brickwork && row % 2 ? w * 0.5f : 0.0f)) / w) % across;
        const float r = tileNoise(float(col) + 0.5f, float(row) + 0.5f, 4096, 71), n = tileNoise(float(x) / 32.0f, float(y) / 32.0f, 32, 72);
        const float streak = tileNoise(float(x) / 8.0f, float(y) / 128.0f, 128, 73);
        p = glm::mix(joint, glm::mix(a, b, r), edge(x, y)) * (1.0f - dirt * (0.6f * n + 0.4f * streak));
    });
    Finish f;
    f.roughness = roughness;
    f.relief = relief;
    f.height = [=](int x, int y) { return edge(x, y); };
    f.rough = [=](int x, int y) { return glm::mix(0.95f, roughness, edge(x, y)); };
    return addPainted(lib, name, c, tileMetres, f);
}

// Sangawara: pan-and-roll clay tiles, smoked silver grey, each course lapping the one below.
int kawara(redline::TextureLibrary& lib)
{
    constexpr int N = 1024, across = 6, down = 7;
    auto height = [](int x, int y) {
        const float fx = std::fmod(float(x) / N * across, 1.0f), fy = std::fmod(float(y) / N * down, 1.0f);
        const float roll = fx < 0.30f ? std::sin(fx / 0.30f * kPi) * 0.9f : -0.35f * std::sin((fx - 0.30f) / 0.70f * kPi);
        return roll + fy * 0.7f;
    };
    Canvas c(N, N, rgb(0x5b6066));
    c.each([&](int x, int y, glm::vec3& p) {
        const float gx = float(x) / N * across, gy = float(y) / N * down, fy = std::fmod(gy, 1.0f);
        const float r = tileNoise(std::floor(gx) + 0.5f, std::floor(gy) + 0.5f, 512, 81), n = tileNoise(float(x) / 16.0f, float(y) / 16.0f, 64, 82);
        p = glm::mix(rgb(0x454a50), rgb(0x777c82), r) * (0.75f + 0.35f * n) * (fy > 0.94f ? 0.35f : 1.0f);
    });
    Finish f;
    f.roughness = 0.46f;
    f.relief = 9.0f;
    f.height = height;
    return addPainted(lib, "tokyo_kawara", c, 1.62f, f);
}

int tin(redline::TextureLibrary& lib)
{
    constexpr int N = 1024;
    auto wave = [](int x, int) { return 0.5f + 0.5f * std::sin(float(x) / N * kTau * 16.0f); };
    Canvas c(N, N, glm::vec3(0.62f));
    c.each([&](int x, int y, glm::vec3& p) {
        const float n = tileNoise(float(x) / 24.0f, float(y) / 48.0f, 128, 91), big = tileNoise(float(x) / 128.0f, float(y) / 256.0f, 8, 92);
        const float rust = glm::smoothstep(0.62f, 0.85f, 0.55f * n + 0.45f * big + (y % 512 < 14 ? 0.15f : 0.0f));
        p = glm::mix(p * (0.8f + 0.3f * n), rgb(0x6e3b1f) * (0.6f + 0.6f * n), rust) * (0.93f + 0.07f * wave(x, y)); // the light does the rest: a deeper stripe shimmers far off
    });
    Finish f;
    f.roughness = 0.6f;
    f.relief = 2.8f;
    f.height = wave;
    return addPainted(lib, "tokyo_tin", c, 1.22f, f);
}
} // namespace

const Finishes& finishes() { return g_f; }

void registerFinishes(redline::TextureLibrary& lib)
{
    Finishes& f = g_f;
    f.asphalt = photo(lib, "asphalt_02", 4.0f, {0.13f, 0.13f, 0.14f});
    f.paving = photo(lib, "concrete_pavement", 2.0f, {0.45f, 0.44f, 0.42f});
    f.granite = photo(lib, "granite_tile", 1.5f, {0.5f, 0.48f, 0.46f});
    f.grass = photo(lib, "leafy_grass", 3.0f, {0.16f, 0.22f, 0.09f});
    f.concrete = photo(lib, "concrete_wall_004", 3.0f, {0.5f, 0.49f, 0.47f});
    f.mortar = photo(lib, "beige_wall_001", 2.5f, {0.58f, 0.53f, 0.44f});
    f.stucco = photo(lib, "white_plaster_02", 3.0f, {0.8f, 0.78f, 0.72f});
    f.brick = photo(lib, "red_brick_03", 1.6f, {0.36f, 0.16f, 0.11f});
    f.stone = photo(lib, "large_sandstone_blocks", 2.4f, {0.55f, 0.5f, 0.42f});
    f.setts = rows(lib, "tokyo_setts", 10, 18, 9.0f, true, rgb(0x6a6864), rgb(0x8a8680), rgb(0x2a2826), 2.0f, 0.62f, 2.2f, 0.35f);
    // Kogushi tile, 108 x 60 mm: what the fifties faced everything with.
    f.tile[0] = rows(lib, "tokyo_tile_cream", 16, 28, 5.0f, true, rgb(0xb9ad93), rgb(0xcfc5ac), rgb(0x77705f), 1.80f, 0.22f, 1.2f, 0.28f);
    f.tile[1] = rows(lib, "tokyo_tile_brown", 16, 28, 5.0f, true, rgb(0x6b4632), rgb(0x8a5f45), rgb(0x3f342c), 1.80f, 0.24f, 1.2f, 0.28f);
    f.tile[2] = rows(lib, "tokyo_tile_teal", 16, 28, 5.0f, true, rgb(0x5f8182), rgb(0x86a5a2), rgb(0x4e5a58), 1.80f, 0.16f, 1.2f, 0.25f);
    f.boards = rows(lib, "tokyo_boards", 1, 8, 4.0f, false, rgb(0x3a2f27), rgb(0x574639), rgb(0x100d0b), 1.44f, 0.85f, 3.0f, 0.45f);
    f.kawara = kawara(lib);
    f.tin = tin(lib);
}

} // namespace deck::tokyo
