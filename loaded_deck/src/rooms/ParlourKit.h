#pragma once
// The pieces of the pachinko parlour (Parlour.cpp). A machine's front is z = 0, its feet y = 0.
#include "../Geo.h"
#include "../Pachinko.h"

#include <redline/Mesh.h>

#include <memory>

namespace deck::rooms::parlour {

constexpr float kMid = 1.36f;     // the middle of the field over the floor
constexpr float kBoard = -0.030f; // the board, behind the glass
constexpr float kArt = 0.235f;    // half the printed board
constexpr float kBallZ = kBoard + 0.0062f;
constexpr glm::vec3 kLever{0.205f, 1.015f, 0.012f}; // what the lever turns about

struct Parts {
    // petal: left, right; lamp: off, on. box, glass at the machine; the rest about their own middles.
    std::unique_ptr<redline::Mesh> box[2], glass, lever, ball, petal[2], mill, lamp[2];
    void build();
};
std::unique_ptr<redline::Mesh> nailMesh(const Pachinko& p);
void flags(Geo& g, float half, float high);
void prizes(Geo& g, Geo& lit, float back, const Skin& tiled, const Skin& wood);

} // namespace deck::rooms::parlour
