#pragma once
// TrueType fonts, drawn into images on the CPU: for things like shop signs
// baked into a texture. (Uses stb_truetype; public domain.)

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace redline {

class Font {
public:
    Font();
    ~Font();
    Font(Font&&) noexcept;
    Font& operator=(Font&&) noexcept;

    // Loads a .ttf / .otf file. False if it is missing or not a font.
    bool load(const std::string& path);
    bool loaded() const { return m_info != nullptr; }

    // Width of a line of text (pixels) at a given pixel height (ascent to descent).
    float measure(const std::string& text, float pixelHeight) const;
    // Height above the baseline of the tallest letters, for a pixel height.
    float ascent(float pixelHeight) const;
    float descent(float pixelHeight) const; // below the baseline (a positive number)

    // Draws a line of text into an RGBA image (8 bits per channel), blended
    // over what's there in an sRGB colour. x is the left edge, baseline
    // the line the letters sit on.
    void draw(std::vector<uint8_t>& rgba, int width, int height, const std::string& text, float x, float baseline,
              float pixelHeight, const uint8_t color[3]) const;

private:
    struct Info;
    std::vector<unsigned char> m_data;
    std::unique_ptr<Info> m_info;
};

} // namespace redline
