#pragma once

// Winter look: snow lying on cars. A car left at the kerb through a storm
// carries what fell on it, the same as the ground beside it: a white blanket
// over the roof, bonnet, boot and windscreen, rounded at the edges where it
// overhangs, thin on the steep glass. Shy Town's plows then throw the road's
// snow against its street side, so a car parked a few days is half buried.
// A car that drives off sheds it bit by bit (wind under the edges, braking).
//
// The cap is built from the car's own shape: the upward faces of its body
// are rasterised into a height map in the car's frame, the snow laid on top
// with the bridging and slumping real snow does, then meshed (see
// buildCarSnowCap). One mesh per model and depth step, made when first seen.

#include "../CarModels.h"

#include <redline/Mesh.h>

#include <array>
#include <map>
#include <memory>
#include <vector>

namespace sandbox::weather {

// The depth steps a cap is built at (m of snow on the roof); a car is drawn
// with the nearest one.
constexpr std::array<float, 6> kCarSnowSteps{0.02f, 0.05f, 0.1f, 0.18f, 0.3f, 0.45f};

// The snow on a car of this shape, `depth` m deep on flat panels, in the car's
// frame (drawn with the body's rotation and position). Empty if the body has
// nothing facing up.
redline::MeshData buildCarSnowCap(const redline::MeshData& body, float depth, uint32_t seed);

// One segment of snow the plows threw against a parked car: 1 m wide, 1 m
// high (scaled per car), `length` m long along +Z. Grey and gritty on the
// side facing the road, whiter on top.
redline::MeshData buildPlowBank(float length, uint32_t seed);

// How much snow a car carries (`depth`, m; -1 = not known yet), stepped
// through time. `parkedLong`: a car that has stood here since before the snow
// (a parked car the game just woke): it starts with what's on the ground.
// `speed` m/s, `snowRate` mm/h (water) falling here, `groundDepth` m on open
// ground beside it, `air` degrees C.
void stepCarSnow(float& depth, bool parkedLong, float speed, float snowRate, float groundDepth, float air, float dt);

// The meshes, made per model when first needed (call from the render thread).
class CarSnowMeshes {
public:
    explicit CarSnowMeshes(const std::vector<CarModelData>* models) : m_models(models) {}
    // The cap for this model nearest `depth`, or nullptr if there's too little to show.
    const redline::Mesh* cap(int model, float depth);
    // The plowed bank pushed against a car (length = the car's length).
    const redline::Mesh* bank(int model);
    // How high (m) the plows have piled snow against parked cars, from the
    // tile's kerb berm (mm water): packed ~500 kg/m3, heaped about as high as wide.
    static float bankHeight(float bermMM);

private:
    const std::vector<CarModelData>* m_models;
    std::map<int, std::unique_ptr<redline::Mesh>> m_caps; // model * 8 + step
    std::map<int, std::unique_ptr<redline::Mesh>> m_banks;
};

} // namespace sandbox::weather
