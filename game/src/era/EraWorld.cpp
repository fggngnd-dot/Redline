#include "era/EraWorld.h"

#include "World.h"

#include <algorithm>
#include <cmath>

namespace sandbox::era {

glm::vec2 arrivalSpot(const World& world, glm::vec2 p)
{
    const int bx = world.blockX(p.x), bz = world.blockZ(p.y);
    const int n = world.blocksPerSide();
    if (bx < 0 || bz < 0 || bx >= n || bz >= n)
        return p;
    const BlockKind kind = world.blockKind(bx, bz);
    const bool built = kind == BlockKind::Urban || kind == BlockKind::Landmark;
    const glm::vec2 lo = world.blockMin(bx, bz);
    const float size = world.settings().blockSize;
    const glm::vec2 hi = lo + glm::vec2(size);
    const bool inside = p.x > lo.x && p.x < hi.x && p.y > lo.y && p.y < hi.y;
    if (!built || !inside)
        return p; // on a street, in a park, a field or the shore
    // Out to the middle of the road on the nearest side.
    const float half = world.roadWidth() * 0.5f;
    const float dl = p.x - lo.x, dr = hi.x - p.x, dn = p.y - lo.y, ds = hi.y - p.y;
    const float m = std::min({dl, dr, dn, ds});
    if (m == dl) return {lo.x - half, p.y};
    if (m == dr) return {hi.x + half, p.y};
    if (m == dn) return {p.x, lo.y - half};
    return {p.x, hi.y + half};
}

} // namespace sandbox::era
