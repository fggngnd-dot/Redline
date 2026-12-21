#include "props/Farms.h"

#include "Random.h"
#include "WorldMeshes.h"

#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::props {

void farmPropsForBlock(const World& world, int bx, int bz, std::vector<PlacedProp>& out)
{
    if (bx < 0 || bz < 0 || bx >= world.blocksPerSide() || bz >= world.blocksPerSide())
        return;
    const BlockPlan& block = world.planBlock(bx, bz);
    Farmstead fs;
    if (!farmsteadFor(world, block, fs))
        return;
    Random rng(hashOf(fs.seed, 7));
    auto put = [&](KitProp id, glm::vec2 p, float yaw) {
        out.push_back({id, {p.x, world.groundHeight(p), p.y}, yaw});
    };
    const glm::vec4& b = fs.barn; // x0, z0, x1, z1
    const float zm = (b.y + b.w) * 0.5f;
    // The silo and the bins: one silo (radius 2.75), bins after it.
    for (size_t i = 0; i < fs.towers.size(); ++i) {
        const glm::vec4& t = fs.towers[i];
        const bool silo = t.z < 3.0f;
        put(silo ? KitProp::StaveSilo : KitProp::GrainBin, {t.x, t.y}, rng.chance(0.5f) ? 0.0f : 3.1416f); // ladder and chute to the yard or the field
    }
    const bool siloNorth = !fs.towers.empty() && fs.towers[0].z < 3.0f && fs.towers[0].y > b.w;
    // Round bales in a line along the barn's north side, short of the silo if it stands there.
    const int bales = 3 + int(rng.next() % 8);
    float x = b.x + 0.8f + (siloNorth ? 6.6f : 0.0f);
    for (int i = 0; i < bales && x + 0.6f < b.z + 0.5f; ++i, x += 1.32f)
        put(KitProp::RoundBale, {x + 0.6f + rng.range(-0.05f, 0.05f), b.w + 1.9f + rng.range(-0.1f, 0.1f)}, rng.range(-0.06f, 0.06f));
    // Square bales stacked by the barn's west door, to one side of it.
    if (rng.chance(0.7f))
        put(KitProp::SquareBales, {b.x - 1.4f, zm + (rng.chance(0.5f) ? -3.7f : 3.7f)}, 1.5708f + rng.range(-0.1f, 0.1f));
    // The cattle: a feeder ring and a stock tank west of the barn.
    if (rng.chance(0.65f)) {
        put(KitProp::BaleFeeder, {b.x - 6.5f, b.y + 2.0f}, rng.range(0.0f, 6.28f));
        put(KitProp::StockTank, {b.x - 6.5f, b.y + 5.6f}, rng.range(-0.3f, 0.3f));
    }
    // Diesel for the tractor by the barn's east door, off to the south side.
    if (rng.chance(0.75f))
        put(KitProp::FuelTank, {b.z + 1.8f, b.y + 1.2f}, 1.5708f);
    // Propane for the house, on the side away from the road.
    if (rng.chance(0.85f))
        put(KitProp::PropaneTank, {fs.home.z + 3.0f, fs.home.y + 4.0f}, 1.5708f);
}

} // namespace sandbox::props
