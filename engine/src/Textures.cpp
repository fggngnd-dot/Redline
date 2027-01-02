#include "redline/Textures.h"
#include "redline/DiskCache.h"
#include "redline/Log.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_WRITE
#include "../third_party/stb_image.h"
#define STB_DXT_IMPLEMENTATION
#include "../third_party/stb_dxt.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace redline {

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Where assets live

const std::string& assetRoot()
{
    static const std::string root = [] {
        if (const char* env = std::getenv("REDLINE_ASSETS"); env && *env)
            return std::string(env);
        fs::path exeDir;
#if defined(_WIN32)
        wchar_t buf[MAX_PATH * 2];
        const DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(std::size(buf)));
        if (n > 0)
            exeDir = fs::path(std::wstring(buf, n)).parent_path();
#else
        std::error_code ec;
        const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
        if (!ec)
            exeDir = exe.parent_path();
#endif
        for (const fs::path& candidate : {exeDir / "assets", fs::current_path() / "assets"}) {
            std::error_code ec2;
            if (!candidate.empty() && fs::is_directory(candidate, ec2))
                return candidate.generic_string();
        }
        return (exeDir / "assets").generic_string();
    }();
    return root;
}

std::string assetPath(const std::string& relative) { return assetRoot() + "/" + relative; }

bool inflateZlib(const void* data, size_t size, size_t expected, std::vector<uint8_t>& out)
{
    if (size > size_t(INT32_MAX))
        return false;
    int len = 0;
    char* raw = stbi_zlib_decode_malloc_guesssize(static_cast<const char*>(data), int(size),
                                                  expected > 0 && expected < size_t(INT32_MAX) ? int(expected) : int(size) * 4,
                                                  &len);
    if (!raw)
        return false;
    out.assign(reinterpret_cast<uint8_t*>(raw), reinterpret_cast<uint8_t*>(raw) + len);
    STBI_FREE(raw);
    return true;
}

bool fileExists(const std::string& path)
{
    std::error_code ec;
    return !path.empty() && fs::is_regular_file(fs::path(reinterpret_cast<const char8_t*>(path.c_str())), ec);
}

// ---------------------------------------------------------------------------
// Library

int TextureLibrary::add(const TextureLayerDesc& desc)
{
    if (const int existing = find(desc.name); existing >= 0)
        return existing;
    if (int(m_layers.size()) >= kMaxLayers) {
        log::warn("Too many texture sets; " + desc.name + " left out");
        return -1;
    }
    m_layers.push_back(desc);
    return int(m_layers.size()) - 1;
}

AtlasPlace TextureLibrary::addToAtlas(const TextureLayerDesc& desc, const std::string& group, int grid)
{
    grid = std::clamp(grid, 2, 4);
    for (const auto& [name, place] : m_atlased)
        if (name == desc.name)
            return place;
    // The group's last layer, if it has room left.
    int layer = -1;
    for (int i = int(m_layers.size()) - 1; i >= 0; --i)
        if (!m_layers[size_t(i)].quarters.empty() && m_layers[size_t(i)].name.rfind(group + " atlas ", 0) == 0) {
            if (int(m_layers[size_t(i)].quarters.size()) < grid * grid && m_layers[size_t(i)].atlasGrid == grid)
                layer = i;
            break;
        }
    if (layer < 0) {
        int count = 0;
        for (const TextureLayerDesc& d : m_layers)
            count += d.name.rfind(group + " atlas ", 0) == 0 ? 1 : 0;
        TextureLayerDesc atlas;
        atlas.name = group + " atlas " + std::to_string(count + 1);
        atlas.tileMetres = desc.tileMetres;
        atlas.normalStrength = desc.normalStrength;
        atlas.roughness = desc.roughness;
        atlas.metalness = desc.metalness;
        atlas.atlasGrid = grid;
        atlas.quarters.push_back(desc); // (marks it as an atlas; replaced below)
        layer = add(atlas);
        if (layer < 0)
            return {};
        m_layers[size_t(layer)].quarters.clear();
    }
    TextureLayerDesc& atlas = m_layers[size_t(layer)];
    const int q = int(atlas.quarters.size());
    atlas.quarters.push_back(desc);
    atlas.quarters.back().quarters.clear();
    AtlasPlace place;
    place.layer = layer;
    const float cell = 1.0f / float(grid);
    place.scale = cell - 2.0f * kAtlasBorder;
    place.offsetX = float(q % grid) * cell + kAtlasBorder;
    place.offsetY = float(q / grid) * cell + kAtlasBorder;
    m_atlased.emplace_back(desc.name, place);
    return place;
}

int TextureLibrary::find(const std::string& name) const
{
    for (size_t i = 0; i < m_layers.size(); ++i)
        if (m_layers[i].name == name)
            return int(i);
    return -1;
}

size_t TextureSetData::mipBytes(uint32_t size, uint32_t mip, uint32_t bytesPerBlock)
{
    const uint32_t s = std::max(size >> mip, 4u);
    return size_t(s / 4) * size_t(s / 4) * bytesPerBlock;
}

size_t TextureSetData::layerBytes(uint32_t bytesPerBlock) const
{
    size_t total = 0;
    for (uint32_t m = 0; m < mipCount; ++m)
        total += mipBytes(size, m, bytesPerBlock);
    return total;
}

namespace {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba; // 4 bytes per pixel
};

bool loadImage(const std::string& path, Image& out)
{
    if (!fileExists(path))
        return false;
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!px)
        return false;
    out.w = w;
    out.h = h;
    out.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}

Image flatImage(uint32_t size, uint8_t r, uint8_t g, uint8_t b)
{
    Image img;
    img.w = img.h = int(size);
    img.rgba.resize(size_t(size) * size * 4);
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        img.rgba[i] = r;
        img.rgba[i + 1] = g;
        img.rgba[i + 2] = b;
        img.rgba[i + 3] = 255;
    }
    return img;
}

// sRGB <-> linear for averaging colours correctly when shrinking.
float toLinear(uint8_t c)
{
    static const auto table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const float v = float(i) / 255.0f;
            t[size_t(i)] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table[c];
}

uint8_t toSrgb(float v)
{
    v = std::clamp(v, 0.0f, 1.0f);
    const float s = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    return uint8_t(std::lround(s * 255.0f));
}

// Scales an image to size x size (bilinear when growing, box-averaged when shrinking).
Image resample(const Image& src, uint32_t size, bool srgb)
{
    if (src.w == int(size) && src.h == int(size))
        return src;
    Image dst;
    dst.w = dst.h = int(size);
    dst.rgba.resize(size_t(size) * size * 4);
    const float sx = float(src.w) / float(size), sy = float(src.h) / float(size);
    auto fetch = [&](int x, int y, int c) {
        x = ((x % src.w) + src.w) % src.w; // tiling textures wrap around
        y = ((y % src.h) + src.h) % src.h;
        const uint8_t v = src.rgba[(size_t(y) * size_t(src.w) + size_t(x)) * 4 + size_t(c)];
        return srgb && c < 3 ? toLinear(v) : float(v) / 255.0f;
    };
    const int boxX = std::max(1, int(std::ceil(sx))), boxY = std::max(1, int(std::ceil(sy)));
    for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size; ++x)
            for (int c = 0; c < 4; ++c) {
                float v = 0.0f;
                if (sx <= 1.0f && sy <= 1.0f) { // grow: bilinear
                    const float fx = (float(x) + 0.5f) * sx - 0.5f, fy = (float(y) + 0.5f) * sy - 0.5f;
                    const int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
                    const float tx = fx - float(x0), ty = fy - float(y0);
                    v = (fetch(x0, y0, c) * (1 - tx) + fetch(x0 + 1, y0, c) * tx) * (1 - ty) +
                        (fetch(x0, y0 + 1, c) * (1 - tx) + fetch(x0 + 1, y0 + 1, c) * tx) * ty;
                } else { // shrink: average the source pixels underneath
                    const int x0 = int(float(x) * sx), y0 = int(float(y) * sy);
                    for (int j = 0; j < boxY; ++j)
                        for (int i = 0; i < boxX; ++i)
                            v += fetch(x0 + i, y0 + j, c);
                    v /= float(boxX * boxY);
                }
                dst.rgba[(size_t(y) * size + x) * 4 + size_t(c)] =
                    srgb && c < 3 ? toSrgb(v) : uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
            }
    return dst;
}

// Half size (2x2 average). Normal maps are renormalised.
Image halve(const Image& src, bool srgb, bool normalMap)
{
    Image dst;
    dst.w = std::max(1, src.w / 2);
    dst.h = std::max(1, src.h / 2);
    dst.rgba.resize(size_t(dst.w) * size_t(dst.h) * 4);
    for (int y = 0; y < dst.h; ++y)
        for (int x = 0; x < dst.w; ++x) {
            float acc[4] = {};
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i) {
                    const size_t s = (size_t(std::min(y * 2 + j, src.h - 1)) * size_t(src.w) + size_t(std::min(x * 2 + i, src.w - 1))) * 4;
                    for (int c = 0; c < 4; ++c)
                        acc[c] += srgb && c < 3 ? toLinear(src.rgba[s + size_t(c)]) : float(src.rgba[s + size_t(c)]) / 255.0f;
                }
            for (float& a : acc)
                a *= 0.25f;
            if (normalMap) {
                float nx = acc[0] * 2 - 1, ny = acc[1] * 2 - 1, nz = acc[2] * 2 - 1;
                const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (len > 1e-4f) {
                    nx /= len;
                    ny /= len;
                    nz /= len;
                }
                acc[0] = nx * 0.5f + 0.5f;
                acc[1] = ny * 0.5f + 0.5f;
                acc[2] = nz * 0.5f + 0.5f;
            }
            const size_t d = (size_t(y) * size_t(dst.w) + size_t(x)) * 4;
            for (int c = 0; c < 4; ++c)
                dst.rgba[d + size_t(c)] =
                    srgb && c < 3 ? toSrgb(acc[c]) : uint8_t(std::lround(std::clamp(acc[c], 0.0f, 1.0f) * 255.0f));
        }
    return dst;
}

enum class Codec { BC1, BC5 };

// Compresses one image into 4x4 blocks.
void compress(const Image& img, Codec codec, uint8_t* out)
{
    const int bw = std::max(1, img.w / 4), bh = std::max(1, img.h / 4);
    uint8_t block[16 * 4];
    uint8_t rg[16 * 2];
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            for (int j = 0; j < 4; ++j)
                for (int i = 0; i < 4; ++i) {
                    const int x = std::min(bx * 4 + i, img.w - 1), y = std::min(by * 4 + j, img.h - 1);
                    const uint8_t* p = &img.rgba[(size_t(y) * size_t(img.w) + size_t(x)) * 4];
                    std::memcpy(&block[(j * 4 + i) * 4], p, 4);
                    rg[(j * 4 + i) * 2] = p[0];
                    rg[(j * 4 + i) * 2 + 1] = p[1];
                }
            if (codec == Codec::BC1) {
                stb_compress_dxt_block(out, block, 0, STB_DXT_HIGHQUAL);
                out += 8;
            } else {
                stb_compress_bc5_block(out, rg);
                out += 16;
            }
        }
}

// Shrinks/grows to `size`, then writes every mip level, compressed, at `out`.
void encodeChain(Image img, uint32_t size, uint32_t mips, Codec codec, bool srgb, bool normalMap, uint8_t* out)
{
    img = resample(img, size, srgb);
    const uint32_t bpb = codec == Codec::BC1 ? 8u : 16u;
    for (uint32_t m = 0; m < mips; ++m) {
        if (m > 0)
            img = halve(img, srgb, normalMap);
        Image padded = img;
        if (img.w < 4) { // the last levels are still stored as one 4x4 block
            padded = resample(img, 4, srgb);
        }
        compress(padded, codec, out);
        out += TextureSetData::mipBytes(size, m, bpb);
    }
}

} // namespace

namespace {

// What a texture set's compressed pixels depend on: its source files (path,
// size and time, so a re-downloaded or edited image misses), or the game's
// own pixels, its stand-ins, the size and the encoder.
cache::Key layerKey(const TextureLayerDesc& d, uint32_t size, uint32_t mips)
{
    cache::Hasher h;
    h.add("texture set v1: stb_dxt high quality, BC1 + BC5 + BC1, sRGB-aware mips").addU64(size).addU64(mips);
    auto file = [&](const std::string& path) {
        h.add(path);
        std::error_code ec;
        const fs::path p(reinterpret_cast<const char8_t*>(path.c_str()));
        const auto bytes = fs::file_size(p, ec);
        h.addU64(ec ? ~0ull : uint64_t(bytes));
        const auto when = fs::last_write_time(p, ec);
        h.addU64(ec ? 0ull : uint64_t(when.time_since_epoch().count()));
    };
    auto pixels = [&](const std::shared_ptr<const std::vector<uint8_t>>& px) {
        h.addU64(px ? px->size() : 0);
        if (px && !px->empty())
            h.add(px->data(), px->size());
    };
    file(d.albedo);
    file(d.normal);
    file(d.arm);
    h.addU64(uint64_t(d.pixelsWidth)).addU64(uint64_t(d.pixelsHeight));
    pixels(d.albedoPixels);
    pixels(d.normalPixels);
    pixels(d.armPixels);
    h.add(&d.flatColor, sizeof d.flatColor).add(&d.flatRoughness, sizeof d.flatRoughness);
    if (!d.quarters.empty()) {
        h.add("atlas, border").add(&TextureLibrary::kAtlasBorder, sizeof(float)).addU64(d.quarters.size()).addU64(uint64_t(d.atlasGrid));
        for (const TextureLayerDesc& q : d.quarters) {
            const cache::Key k = layerKey(q, size, mips);
            h.add(k.hex());
        }
    }
    return h.key();
}

// One set's three images: the game's own pixels, its files, or flat
// stand-ins (false when a file it names is missing).
bool loadSet(const TextureLayerDesc& d, Image& albedo, Image& normal, Image& arm)
{
    bool ok = true;
    if (d.albedoPixels && d.pixelsWidth > 0 && d.pixelsHeight > 0 &&
        d.albedoPixels->size() >= size_t(d.pixelsWidth) * size_t(d.pixelsHeight) * 4) {
        albedo.w = d.pixelsWidth;
        albedo.h = d.pixelsHeight;
        albedo.rgba = *d.albedoPixels;
    } else if (!loadImage(d.albedo, albedo)) {
        if (!d.albedo.empty())
            ok = false;
        albedo = flatImage(8, toSrgb(d.flatColor.r), toSrgb(d.flatColor.g), toSrgb(d.flatColor.b));
    }
    const size_t pixelBytes = size_t(std::max(d.pixelsWidth, 0)) * size_t(std::max(d.pixelsHeight, 0)) * 4;
    auto fromPixels = [&](const std::shared_ptr<const std::vector<uint8_t>>& px, Image& img) {
        if (!px || pixelBytes == 0 || px->size() < pixelBytes)
            return false;
        img.w = d.pixelsWidth;
        img.h = d.pixelsHeight;
        img.rgba = *px;
        return true;
    };
    if (fromPixels(d.normalPixels, normal)) {
    } else if (!loadImage(d.normal, normal)) {
        if (!d.normal.empty())
            ok = false;
        normal = flatImage(8, 128, 128, 255);
    }
    if (fromPixels(d.armPixels, arm)) {
    } else if (!loadImage(d.arm, arm)) {
        if (!d.arm.empty())
            ok = false;
        arm = flatImage(8, 255, uint8_t(d.flatRoughness * 255.0f), 0);
    }
    return ok;
}

} // namespace

TextureSetData TextureLibrary::build(uint32_t size, const ElsewhereProbe& elsewhere) const
{
    TextureSetData out;
    size = std::clamp(size, 64u, 4096u);
    uint32_t pow2 = 64;
    while (pow2 * 2 <= size)
        pow2 *= 2;
    size = pow2;
    out.size = size;
    out.mipCount = 1;
    while ((size >> out.mipCount) >= 4)
        ++out.mipCount;
    out.layerCount = uint32_t(m_layers.size());
    if (m_layers.empty())
        return out;

    const size_t bc1 = out.layerBytes(8), bc5 = out.layerBytes(16);
    out.albedo.resize(bc1 * out.layerCount);
    out.normal.resize(bc5 * out.layerCount);
    out.arm.resize(bc1 * out.layerCount);
    out.params.resize(out.layerCount);
    out.cacheIds.resize(out.layerCount);
    out.loadedElsewhere.assign(out.layerCount, 0);
    std::atomic<uint32_t> elsewhereCount{0};

    std::atomic<size_t> next{0};
    std::mutex logMutex;
    std::vector<std::string> missing;
    auto worker = [&] {
        for (size_t i = next++; i < m_layers.size(); i = next++) {
            const TextureLayerDesc& d = m_layers[i];
            TextureLayerParams& p = out.params[i];
            p.uvScale = d.tileMetres > 0.0f ? 1.0f / d.tileMetres : 1.0f;
            p.normalStrength = d.normalStrength;
            p.roughness = d.roughness;
            p.metalness = d.metalness;

            // Built before (same files, same size)? Read it back: the slow
            // part of start-up (decoding and compressing) is skipped.
            const cache::Key key = layerKey(d, size, out.mipCount);
            const std::string id = key.hex();
            if (elsewhere && cache::enabled() && elsewhere(id)) {
                out.cacheIds[i] = id;
                out.loadedElsewhere[i] = 1;
                ++elsewhereCount;
                continue;
            }
            {
                std::vector<uint8_t> cached;
                if (cache::load("textures", key, cached) && cached.size() == bc1 * 2 + bc5) {
                    std::memcpy(out.albedo.data() + bc1 * i, cached.data(), bc1);
                    std::memcpy(out.normal.data() + bc5 * i, cached.data() + bc1, bc5);
                    std::memcpy(out.arm.data() + bc1 * i, cached.data() + bc1 + bc5, bc1);
                    out.cacheIds[i] = id;
                    continue;
                }
            }

            Image albedo, normal, arm;
            bool ok = true;
            if (d.quarters.empty()) {
                ok = loadSet(d, albedo, normal, arm);
            } else {
                // An atlas: each set shrunk into its quarter, its edge pixels
                // carried out over the border.
                // (Cells start on whole pixels: the coordinates the game was given round the same way, to within a pixel.)
                const int grid = std::max(d.atlasGrid, 2), border = std::max(1, int(float(size) * kAtlasBorder));
                albedo = flatImage(size, 128, 128, 128);
                normal = flatImage(size, 128, 128, 255);
                arm = flatImage(size, 255, 128, 0);
                for (size_t q = 0; q < d.quarters.size() && q < size_t(grid * grid); ++q) {
                    Image qa, qn, qr;
                    ok = loadSet(d.quarters[q], qa, qn, qr) && ok;
                    const int cx = int(q) % grid, cy = int(q) / grid;
                    const int ox = int(std::lround(float(size) * float(cx) / float(grid))), oy = int(std::lround(float(size) * float(cy) / float(grid)));
                    const int ex = int(std::lround(float(size) * float(cx + 1) / float(grid))), ey = int(std::lround(float(size) * float(cy + 1) / float(grid)));
                    const int inner = int(std::lround(float(size) * (1.0f / float(grid) - 2.0f * kAtlasBorder)));
                    auto paste = [&](const Image& src, bool srgb, Image& dst) {
                        const Image s = resample(src, uint32_t(inner), srgb);
                        for (int y = oy; y < ey; ++y)
                            for (int x = ox; x < ex; ++x) {
                                const int sx = std::clamp(x - ox - border, 0, inner - 1), sy = std::clamp(y - oy - border, 0, inner - 1);
                                std::memcpy(&dst.rgba[(size_t(y) * size + size_t(x)) * 4], &s.rgba[(size_t(sy) * size_t(inner) + size_t(sx)) * 4], 4);
                            }
                    };
                    paste(qa, true, albedo);
                    paste(qn, false, normal);
                    paste(qr, false, arm);
                }
            }
            if (!ok) {
                std::lock_guard lock(logMutex);
                missing.push_back(d.name);
            }
            encodeChain(std::move(albedo), size, out.mipCount, Codec::BC1, true, false, out.albedo.data() + bc1 * i);
            encodeChain(std::move(normal), size, out.mipCount, Codec::BC5, false, true, out.normal.data() + bc5 * i);
            encodeChain(std::move(arm), size, out.mipCount, Codec::BC1, false, false, out.arm.data() + bc1 * i);
            if (ok)
                out.cacheIds[i] = id;
            if (ok && cache::enabled()) {
                // (A set with missing files isn't kept: it'll be built properly once they arrive.)
                std::vector<uint8_t> entry(bc1 * 2 + bc5);
                std::memcpy(entry.data(), out.albedo.data() + bc1 * i, bc1);
                std::memcpy(entry.data() + bc1, out.normal.data() + bc5 * i, bc5);
                std::memcpy(entry.data() + bc1 + bc5, out.arm.data() + bc1 * i, bc1);
                cache::store("textures", key, entry.data(), entry.size());
            }
        }
    };
    const cache::Counters before = cache::counters("textures");
    const auto start = std::chrono::steady_clock::now();
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 12u);
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < threads; ++t)
        pool.emplace_back(worker);
    worker();
    for (std::thread& t : pool)
        t.join();
    {
        const cache::Counters after = cache::counters("textures");
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        char line[200];
        std::snprintf(line, sizeof line,
                      "Texture cache: %u of %u sets read back, %u left to the renderer's own cache, %u built and saved (%.1f s, %u threads)",
                      after.hits - before.hits, out.layerCount, elsewhereCount.load(), after.stored - before.stored, secs, threads);
        log::info(line);
    }

    if (!missing.empty()) {
        std::string list;
        for (size_t i = 0; i < missing.size() && i < 8; ++i)
            list += (i ? ", " : "") + missing[i];
        if (missing.size() > 8)
            list += ", ...";
        log::warn(std::to_string(missing.size()) + " texture set(s) missing files, using plain stand-ins (" + list +
                  "). Re-run CMake configure to download assets. Looked in: " + assetRoot());
    }
    return out;
}

} // namespace redline
