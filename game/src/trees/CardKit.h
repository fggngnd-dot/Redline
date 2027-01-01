#pragma once
// Painted plant cards and the thin-geometry pieces the field and meadow
// builders share (trees/Crops, trees/Meadows): a 1024 x 1024 canvas of eight
// 256 x 512 cells, plants rooted along each cell's bottom edge, painted in
// code (no image files), and upright cards, stalks, strap leaves and strips
// built from them.

#include "Random.h"

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Mesh.h>

namespace sandbox::trees::cardkit {

constexpr int kAtlas = 1024;
constexpr int kCellW = 256, kCellH = 512;

// Linear colour, coverage and a bent normal per pixel.
struct Canvas {
    std::vector<float> cover, r, g, b, nx, ny;
    Canvas();
    void put(int x, int y, float a, glm::vec3 c, glm::vec2 n);
};

struct Box {
    glm::ivec2 lo, hi;
};
// Cell 0..7: four across, two down.
Box cellBox(int cell);

// A stroke from `a` curving through to `b` (bend sideways at its middle),
// `w0` wide at a, `w1` at b, coloured from ca to cb, rounded.
void stroke(Canvas& cv, const Box& box, glm::vec2 a, glm::vec2 b, float bend, float w0, float w1, glm::vec3 ca, glm::vec3 cb);
// An oval: a grain, a leaflet, a floret. `along` its long axis.
void oval(Canvas& cv, const Box& box, glm::vec2 c, glm::vec2 along, float length, float width, glm::vec3 colour);
// A stem from the cell's bottom: up `height` px, leaning `lean` px at the top. Returns the top.
glm::vec2 stem(Canvas& cv, const Box& box, float x, float height, float lean, float width, glm::vec3 foot, glm::vec3 top, float bend = 0.0f);
// A grass-like leaf off a stem at `at`, arching out to one side.
void leaf(Canvas& cv, const Box& box, glm::vec2 at, float side, float length, float width, glm::vec3 base, glm::vec3 tip, Random& rng);
// Fills each cell's uncovered pixels with its average colour (no dark fringes when filtered).
void fillGaps(Canvas& cv);
// RGBA bytes: which 0 = albedo (sRGB), 1 = normal, 2 = ARM (R = cut-out cover, G = roughness).
std::shared_ptr<std::vector<uint8_t>> toBytes(const Canvas& cv, int which);

// Both windings of a quad (thin leaves seen from either side).
void bothSides(redline::MeshBuilder& mb, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
// An upright card of atlas `layer`: foot centre `foot`, half-width `right`, `height` tall.
void card(redline::MeshBuilder& mb, int layer, glm::vec3 foot, glm::vec3 right, float height, int cell, glm::vec3 tint,
          glm::vec3 lean = glm::vec3(0.0f));
// A stalk: an n-sided tapering tube from `a` to `b`.
void tube(redline::MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r0, float r1, int sides, glm::vec3 c0, glm::vec3 c1,
          redline::Material mat = redline::Material::Foliage);
// A strap leaf: from `base` heading out along `out` (horizontal unit), rising
// at `rise` (radians up from horizontal), arching over and drooping by
// `droop`, `length` long, `width` at its widest. Both sides.
void strapLeaf(redline::MeshBuilder& mb, glm::vec3 base, glm::vec3 out, float rise, float droop, float length, float width, glm::vec3 c0,
               glm::vec3 c1, int segments, float twist = 0.0f);
// A thin strip (a stem, a tassel branch, a piece of straw), both sides.
void strip(redline::MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float width, glm::vec3 c0, glm::vec3 c1,
           redline::Material mat = redline::Material::Foliage);
// A flat piece lying on the ground (a husk, a dead leaf, chaff).
void lying(redline::MeshBuilder& mb, glm::vec3 c, float yaw, float length, float width, glm::vec3 colour, float tilt = 0.0f);

} // namespace sandbox::trees::cardkit
