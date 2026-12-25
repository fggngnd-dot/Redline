#pragma once
// Volumetric clouds you can fly through (clouds C1).
//
// The clouds are a real 3D volume over the whole island, the same one the
// renderers ray-march and the game queries (can the police helicopter see
// through that cloud? is the plane inside one?). Its pieces:
//
//   * The weather map (CloudMap): a top-down picture of the island and the
//     sea round it, one texel every ~170 m, saying how much cloud there is
//     (cover), what kind (flat stratus .. heaped cumulus .. towering
//     cumulonimbus), how high its base is and how much rain it holds. The
//     game builds it from the weather system (storm cells, fronts, the
//     mountains) and hands it to Renderer::setCloudMap.
//   * Three noise textures made here in code (no images, no AI): a 2D
//     "placement" map of where individual heaps stand, a 128^3 shape volume
//     (Perlin-Worley, the billowy cauliflower) and a 32^3 detail volume
//     (Worley, the wisps that fray the edges). This is the method from
//     Guerrilla's Nubis (Horizon Zero Dawn, SIGGRAPH 2015/2017/2023) and
//     Frostbite's physically based clouds (Hillaire, SIGGRAPH 2016).
//   * density(): cloud density at any point, written to give exactly what
//     the shaders compute (GL GLShaders.inl cloudDensityAt, D3D12
//     D3D12Shaders.inl cloudDensityAt: change all three together).
//
// Everything here is plain CPU code with no graphics API, so tests and the
// game's queries run without a window.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace redline::clouds {

// Scales shared with the shaders (metres per texture repeat).
constexpr float kPlacementTile = 16000.0f; // the heaps' placement map repeats every 16 km
constexpr float kFieldScale = 2.4f;      // cloud fields are this many times the placement noise (big, merging masses)
constexpr float kShapeTile = 1800.0f;      // the shape volume: 1.8 km (14 m a voxel)
constexpr float kDetailTile = 290.0f;      // the detail volume: 290 m (9 m a voxel)
constexpr float kExtinction = 0.045f;      // per metre at density 1: ~65 m of sight inside a cumulus
constexpr float kLowestBase = 40.0f;       // m above sea level (fog banks, scud, a deck round the towers)
constexpr float kHighestBase = 2600.0f;
constexpr float kHighestTop = 12500.0f;    // the top of a cumulonimbus anvil

// A tiling noise volume (or image, with depth 1): RGBA8, mip 0 first, then
// each mip at half the size, all in `data`.
struct NoiseVolume {
    int size = 0;     // width = height (= depth for volumes)
    int depth = 1;
    int mips = 1;
    std::vector<uint8_t> data;
    size_t mipOffset(int mip) const;
    int mipSize(int mip) const { return std::max(size >> mip, 1); }
    int mipDepth(int mip) const { return std::max(depth >> mip, 1); }
    // Trilinear (bilinear for images), wrapping, mip 0: uvw in texture repeats.
    glm::vec4 sample(glm::vec3 uvw) const;
};

// The three noises, made on first use (a second or so, on several threads)
// and kept in the disk cache after that. Thread-safe.
const NoiseVolume& placementNoise(); // 512x512: R cumulus heaps, G stratocumulus cells, B broad variation, A cirrus streaks
const NoiseVolume& shapeNoise();     // 128^3: R Perlin-Worley, G/B/A Worley at 4, 8, 16 cells
const NoiseVolume& detailNoise();    // 32^3: R/G/B Worley at 2, 4, 8 cells, A curl-ish swirl

// The weather map: what kind of cloud is where. Texels are RGBA8:
//   R cover 0..1, G type (0 stratus, 0.5 cumulus, 1 cumulonimbus),
//   B base height 0..1 (kLowestBase .. kHighestBase), A water (dark, dense, raining).
struct CloudMap {
    int size = 0;
    glm::vec2 origin{0.0f}; // world X/Z of texel (0, 0)'s outer corner
    float extent = 0.0f;    // metres the map covers on each side
    std::vector<uint8_t> rgba;
    bool valid() const { return size > 0 && extent > 0.0f && rgba.size() >= size_t(size) * size * 4; }
    // Bilinear, clamped at the edge (the open sea keeps its weather).
    glm::vec4 sample(glm::vec2 xz) const;
    // The lowest base and highest top anywhere on the map (the ray-march's slab).
    glm::vec2 heightRange() const;
    // Any raining cloud (the march then reaches down to the ground for its rain shafts)?
    bool raining() const;
};

// A map with the same weather everywhere (no game, tests, or before the game
// sends its own): from the camera's cloud cover and storm (Environment::cloudCover,
// storm.x severity, storm.y towering, storm.z stratus deck, rainFx.y base).
CloudMap uniformMap(float cover, float severity, float towering, float stratus, float base);

// Packs one weather-map texel.
inline uint32_t packTexel(float cover, float type, float base, float water);
// What a texel's type means.
float baseHeight(const glm::vec4& texel);  // m above sea level
float thickness(const glm::vec4& texel);   // m from base to top

// Everything else density() needs from the frame.
struct Sky {
    glm::vec2 drift{0.0f}; // m the clouds have moved with the wind (x east, y = world z)
    float time = 0.0f;     // s, for the slow boil of the shape
    glm::vec4 storms[4]{}; // thunderheads (Environment::cloudStorms)
    glm::vec2 aloft{1.0f, 0.0f}; // the wind aloft's direction (Environment::cloudAloft)
};

// Cloud density at p (world metres): 0 clear air .. ~1.5 the heart of a storm.
// detail = also fray the edges with the detail noise (what you see up close).
float density(const CloudMap& map, const Sky& sky, glm::vec3 p, bool detail = true);
// How much light gets straight through from a to b (0 .. 1), marched every
// `step` metres. 1 = clear air.
float transmittance(const CloudMap& map, const Sky& sky, glm::vec3 a, glm::vec3 b, float step = 25.0f);

inline uint32_t packTexel(float cover, float type, float base, float water)
{
    auto b = [](float v) { return uint32_t(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); };
    return b(cover) | b(type) << 8 | b(base) << 16 | b(water) << 24;
}

} // namespace redline::clouds
