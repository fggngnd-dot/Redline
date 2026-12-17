#include "redline/Font.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace redline {

struct Font::Info {
    stbtt_fontinfo font;
};

Font::Font() = default;
Font::~Font() = default;
Font::Font(Font&&) noexcept = default;
Font& Font::operator=(Font&&) noexcept = default;

bool Font::load(const std::string& path)
{
    m_info.reset();
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return false;
    m_data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    if (m_data.empty())
        return false;
    auto info = std::make_unique<Info>();
    const int offset = stbtt_GetFontOffsetForIndex(m_data.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&info->font, m_data.data(), offset))
        return false;
    m_info = std::move(info);
    return true;
}

float Font::measure(const std::string& text, float pixelHeight) const
{
    if (!m_info)
        return 0.0f;
    const float scale = stbtt_ScaleForPixelHeight(&m_info->font, pixelHeight);
    float w = 0.0f;
    for (size_t i = 0; i < text.size(); ++i) {
        const int c = static_cast<unsigned char>(text[i]);
        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&m_info->font, c, &advance, &lsb);
        w += float(advance) * scale;
        if (i + 1 < text.size())
            w += float(stbtt_GetCodepointKernAdvance(&m_info->font, c, static_cast<unsigned char>(text[i + 1]))) * scale;
    }
    return w;
}

float Font::ascent(float pixelHeight) const
{
    if (!m_info)
        return 0.0f;
    int a = 0, d = 0, g = 0;
    stbtt_GetFontVMetrics(&m_info->font, &a, &d, &g);
    return float(a) * stbtt_ScaleForPixelHeight(&m_info->font, pixelHeight);
}

float Font::descent(float pixelHeight) const
{
    if (!m_info)
        return 0.0f;
    int a = 0, d = 0, g = 0;
    stbtt_GetFontVMetrics(&m_info->font, &a, &d, &g);
    return -float(d) * stbtt_ScaleForPixelHeight(&m_info->font, pixelHeight);
}

void Font::draw(std::vector<uint8_t>& rgba, int width, int height, const std::string& text, float x, float baseline,
                float pixelHeight, const uint8_t color[3]) const
{
    if (!m_info)
        return;
    const float scale = stbtt_ScaleForPixelHeight(&m_info->font, pixelHeight);
    float pen = x;
    std::vector<unsigned char> glyph;
    for (size_t i = 0; i < text.size(); ++i) {
        const int c = static_cast<unsigned char>(text[i]);
        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&m_info->font, c, &advance, &lsb);
        const float shift = pen - std::floor(pen);
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBitmapBoxSubpixel(&m_info->font, c, scale, scale, shift, 0.0f, &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0) {
            glyph.assign(size_t(gw) * size_t(gh), 0);
            stbtt_MakeCodepointBitmapSubpixel(&m_info->font, glyph.data(), gw, gh, gw, scale, scale, shift, 0.0f, c);
            const int ox = int(std::floor(pen)) + x0, oy = int(std::lround(baseline)) + y0;
            for (int gy = 0; gy < gh; ++gy)
                for (int gx = 0; gx < gw; ++gx) {
                    const int px = ox + gx, py = oy + gy;
                    if (px < 0 || py < 0 || px >= width || py >= height)
                        continue;
                    const float a = float(glyph[size_t(gy) * size_t(gw) + size_t(gx)]) / 255.0f;
                    if (a <= 0.0f)
                        continue;
                    uint8_t* d = &rgba[(size_t(py) * size_t(width) + size_t(px)) * 4];
                    for (int k = 0; k < 3; ++k)
                        d[k] = uint8_t(std::lround(float(d[k]) * (1.0f - a) + float(color[k]) * a));
                    d[3] = 255;
                }
        }
        pen += float(advance) * scale;
        if (i + 1 < text.size())
            pen += float(stbtt_GetCodepointKernAdvance(&m_info->font, c, static_cast<unsigned char>(text[i + 1]))) * scale;
    }
}

} // namespace redline
