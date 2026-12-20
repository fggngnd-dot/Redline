#include "redline/Image.h"

#include <algorithm>
#include <cstdio>

// stb_image is built in Textures.cpp (JPEG + PNG); only its declarations here.
#include "../third_party/stb_image.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace redline::image {

bool writeJpeg(const std::string& path, const Rgba& image, int quality)
{
    if (image.empty() || image.pixels.size() < size_t(image.width) * image.height * 4)
        return false;
    return stbi_write_jpg(path.c_str(), int(image.width), int(image.height), 4, image.pixels.data(),
                          std::clamp(quality, 1, 100)) != 0;
}

Rgba read(const std::string& path)
{
    Rgba out;
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!px)
        return out;
    out.width = uint32_t(w);
    out.height = uint32_t(h);
    out.pixels.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return out;
}

Rgba fit(const Rgba& src, uint32_t width, uint32_t height)
{
    Rgba out;
    if (src.empty() || width == 0 || height == 0)
        return out;
    out.width = width;
    out.height = height;
    out.pixels.assign(size_t(width) * height * 4, 0);
    // The biggest centred part of the source with the target's shape.
    const double aim = double(width) / double(height);
    double cw = double(src.width), ch = double(src.height);
    if (cw / ch > aim)
        cw = ch * aim;
    else
        ch = cw / aim;
    const double x0 = (double(src.width) - cw) * 0.5, y0 = (double(src.height) - ch) * 0.5;
    const double sx = cw / double(width), sy = ch / double(height);
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t ya = uint32_t(y0 + y * sy), yb = std::max(ya + 1, uint32_t(y0 + (y + 1) * sy));
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t xa = uint32_t(x0 + x * sx), xb = std::max(xa + 1, uint32_t(x0 + (x + 1) * sx));
            uint32_t sum[4] = {0, 0, 0, 0}, count = 0;
            for (uint32_t v = ya; v < yb && v < src.height; ++v)
                for (uint32_t u = xa; u < xb && u < src.width; ++u) {
                    const uint8_t* p = &src.pixels[(size_t(v) * src.width + u) * 4];
                    for (int c = 0; c < 4; ++c)
                        sum[c] += p[c];
                    ++count;
                }
            uint8_t* d = &out.pixels[(size_t(y) * width + x) * 4];
            for (int c = 0; c < 4; ++c)
                d[c] = uint8_t(count ? sum[c] / count : 0);
        }
    }
    return out;
}

void blit(Rgba& target, const Rgba& source, uint32_t x, uint32_t y)
{
    for (uint32_t v = 0; v < source.height && y + v < target.height; ++v) {
        const uint32_t n = x < target.width ? std::min(source.width, target.width - x) : 0;
        if (n)
            std::copy_n(&source.pixels[size_t(v) * source.width * 4], size_t(n) * 4,
                        &target.pixels[(size_t(y + v) * target.width + x) * 4]);
    }
}

} // namespace redline::image
