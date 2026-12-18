#pragma once
#include "WorldMeshes.h"

#include <redline/Occlusion.h>
#include <redline/WorldStreamer.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace sandbox {

// Picks this frame's occluders for the renderer's occlusion culling: the
// solid insides of the city's buildings near the camera (WorldMeshes
// occluderShapes), only where their chunk is on screen already, nearest
// first. Blocks are planned once and kept while they are near.
class CityOccluders {
public:
    float radius = 420.0f;  // metres: further away a building hides little
    size_t maxBoxes = 900;

    void collect(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& camera,
                 std::vector<redline::OccluderBox>& out);

private:
    std::unordered_map<uint64_t, std::vector<BuildingBox>> m_blocks;
    std::vector<std::pair<float, redline::OccluderBox>> m_sorted;
};

} // namespace sandbox
