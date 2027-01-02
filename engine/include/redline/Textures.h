#pragma once
// Surface textures: physically based (PBR) texture sets, each a colour map,
// a normal map and an "ARM" map (ambient occlusion, roughness, metalness),
// like the ones Poly Haven and ambientCG publish.
//
// Every set becomes one layer of three texture arrays on the graphics card,
// all the same size, compressed (BC1 colour, BC5 normals, BC1 ARM: 4-8x
// smaller than raw pixels) with a full chain of mipmaps. A vertex picks its
// layer with Vertex::layer.

#include <cstddef>
#include <cstdint>
#include <glm/vec3.hpp>
#include <memory>
#include <functional>
#include <string>
#include <vector>

namespace redline {

struct TextureLayerDesc {
    std::string name;   // unique; adding the same name twice gives the same layer
    std::string albedo; // image files (JPG / PNG). Missing or empty: a flat stand-in
    std::string normal; // tangent-space normal map, OpenGL convention (green = up)
    std::string arm;    // R = ambient occlusion, G = roughness, B = metalness
    // Or a colour map made by the game itself (e.g. a sheet of shop signs):
    // RGBA, 8 bits each, sRGB. Used instead of the albedo file when set.
    std::shared_ptr<const std::vector<uint8_t>> albedoPixels;
    int pixelsWidth = 0, pixelsHeight = 0;
    // Same for the normal map (RGB = tangent-space normal) and the ARM map,
    // same size as albedoPixels. Used instead of the files when set.
    std::shared_ptr<const std::vector<uint8_t>> normalPixels, armPixels;
    // How many metres one repeat of the texture covers on world surfaces,
    // whose texture coordinates are in metres. 1 for models (their own UVs).
    float tileMetres = 1.0f;
    float normalStrength = 1.0f;
    float roughness = 1.0f; // multiplies the roughness map
    float metalness = 1.0f; // multiplies the metalness map
    // Stand-ins, used when a file is missing.
    glm::vec3 flatColor{0.6f};
    float flatRoughness = 0.8f;
    // A layer shared by up to grid x grid sets that each cover the 0-1 square
    // once (a face, a shirt), each in a cell of it, with a border so smaller
    // mips don't bleed into the next one (TextureLibrary::addToAtlas fills
    // these; the files above are then unused).
    std::vector<TextureLayerDesc> quarters;
    int atlasGrid = 2;
};

// Where a set put in an atlas landed: its layer, and how to move its
// texture coordinates into its quarter (uv * scale + offset).
struct AtlasPlace {
    int layer = -1;
    float offsetX = 0.0f, offsetY = 0.0f, scale = 1.0f;
};

// Per-layer numbers the shaders read (16 bytes, matches the GPU layout).
struct TextureLayerParams {
    float uvScale = 1.0f; // 1 / tileMetres
    float normalStrength = 1.0f;
    float roughness = 1.0f;
    float metalness = 1.0f;
};

// Everything the renderer needs to put the texture arrays on the GPU.
struct TextureSetData {
    uint32_t size = 0;      // width = height of mip 0, a power of two
    uint32_t mipCount = 0;  // down to 4x4
    uint32_t layerCount = 0;
    // Compressed pixels, layer after layer, each layer's mips largest first.
    std::vector<uint8_t> albedo; // BC1 (colour; stored as sRGB values)
    std::vector<uint8_t> normal; // BC5 (x, y; z is rebuilt in the shader)
    std::vector<uint8_t> arm;    // BC1
    std::vector<TextureLayerParams> params;
    // Per layer: the texture cache's id for exactly these pixels (32 hex
    // digits; empty when a file was missing, so it isn't cached), and whether
    // the pixels were left out because the renderer said it keeps this layer
    // in a cache of its own (loadedElsewhere: its bytes above are zeros).
    std::vector<std::string> cacheIds;
    std::vector<uint8_t> loadedElsewhere;

    static size_t mipBytes(uint32_t size, uint32_t mip, uint32_t bytesPerBlock); // one mip of one layer
    size_t layerBytes(uint32_t bytesPerBlock) const;                             // all mips of one layer
    bool empty() const { return layerCount == 0; }
};

class TextureLibrary {
public:
    static constexpr int kMaxLayers = 512; // GL 4 drivers allow 2048 array layers (256 guaranteed), D3D12 2048; layer ids travel as half floats (exact to 2048). The terrain packs its rock and sand ids into one number (terrainLayerPair, Mesh.h: rock + 1024 x sand), so any layer works there.

    // Adds a texture set (or finds it by name). Returns its layer, or -1
    // when the library is full.
    int add(const TextureLayerDesc& desc);
    int find(const std::string& name) const;
    // Adds a set whose texture coordinates stay inside 0-1 to an atlas of
    // grid x grid cells (see TextureLayerDesc::quarters) named after `group`:
    // 1/4 of the memory for a grid of 2, 1/9 for 3. Adding the same name twice
    // gives the same place.
    AtlasPlace addToAtlas(const TextureLayerDesc& desc, const std::string& group, int grid = 2);
    static constexpr float kAtlasBorder = 1.0f / 64.0f; // of the layer's width, round each cell
    size_t size() const { return m_layers.size(); }
    const TextureLayerDesc& layer(int i) const { return m_layers[size_t(i)]; }

    // Loads every image, scales it to `size` x `size`, makes mipmaps and
    // compresses them, on several threads. Missing files are reported once
    // and replaced by flat stand-ins, so a missing download never stops the game.
    //
    // `elsewhere`, when given, is asked (from several threads at once) about
    // each layer that is already in the texture cache: true means the
    // renderer has these exact pixels in a cache of its own (Direct3D 12's
    // DirectStorage copies) and will load them itself, so they aren't read.
    using ElsewhereProbe = std::function<bool(const std::string& cacheId)>;
    TextureSetData build(uint32_t size, const ElsewhereProbe& elsewhere = {}) const;

private:
    std::vector<TextureLayerDesc> m_layers;
    std::vector<std::pair<std::string, AtlasPlace>> m_atlased; // set name, place
};

// The folder the game's downloaded assets live in ("assets" next to the
// executable, or the REDLINE_ASSETS environment variable).
const std::string& assetRoot();
std::string assetPath(const std::string& relative);
bool fileExists(const std::string& path);
// Unpacks zlib-compressed bytes (RFC 1950, as Python's zlib.compress writes them). `expected` is
// the unpacked size, if known (0: guess). False if the data is damaged.
bool inflateZlib(const void* data, size_t size, size_t expected, std::vector<uint8_t>& out);

} // namespace redline
