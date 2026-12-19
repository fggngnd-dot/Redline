#include "phone/PhoneWorld.h"

#include "World.h"

#include <algorithm>

namespace sandbox::phone {

int signalBars(const World& world, const glm::vec3& at)
{
    const glm::vec2 p(at.x, at.z);
    const float ground = world.groundHeight(p);
    // Underground or under water: nothing gets through.
    if (at.y < ground - 4.0f || at.y < kWaterLevel - 1.5f)
        return 0;
    const float shore = world.island().shoreDistance(p);
    const float density = world.density(p);
    int bars = density > 0.25f ? 4 : density > 0.06f ? 3 : 2;
    // Out on the water: the towers are on the shore.
    if (shore < 0.0f)
        bars = std::min(bars, shore > -600.0f ? 3 : shore > -2500.0f ? 2 : 1);
    // Up in the mountains, the valleys between the peaks.
    if (ground > 600.0f)
        bars -= 2;
    else if (ground > 300.0f)
        bars -= 1;
    return std::clamp(bars, at.y > ground + 120.0f ? 1 : 0, 4);
}

} // namespace sandbox::phone
