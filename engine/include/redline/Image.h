#pragma once
// Plain pictures on disk: the phone camera's photos. RGBA, 8 bits a channel,
// top row first.

#include <cstdint>
#include <string>
#include <vector>

namespace redline::image {

struct Rgba {
    std::vector<uint8_t> pixels; // width * height * 4
    uint32_t width = 0, height = 0;
    bool empty() const { return width == 0 || height == 0; }
};

// Writes a JPEG (quality 1..100). Creates no folders. False if it couldn't.
bool writeJpeg(const std::string& path, const Rgba& image, int quality = 92);
// Reads a JPEG or PNG. Empty if the file is missing or not a picture.
Rgba read(const std::string& path);
// A smaller copy (box filter): `width` x `height`, the source cropped to that shape
// round its centre first, so nothing is squashed.
Rgba fit(const Rgba& source, uint32_t width, uint32_t height);
// Copies `source` into `target` at (x, y) (clipped to the target).
void blit(Rgba& target, const Rgba& source, uint32_t x, uint32_t y);

} // namespace redline::image
