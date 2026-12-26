#pragma once
// Draws the ice on the water (winter S5): squares of the map round the camera,
// finer close in, rebuilt a few a frame (nearest first) when the ice changes.

#include "weather/LakeIce.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox::weather {

class LakeIceView {
public:
    static constexpr float kChunk = 128.0f;  // m
    static constexpr float kRange = 2600.0f; // m: past this the ice is too thin a line to matter

    void draw(const LakeIce& ice, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // The fishing camps and the shore's warning signs (within ~1.2 km).
    void drawCamps(const std::vector<IceCamp>& camps, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // Spring S9: the floes of a river's ice run, moving downstream with the
    // current near the camera (`time` in game seconds; jams are in the squares).
    void drawFloes(const LakeIce& ice, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    // How many ice squares are built (logs, checks).
    size_t built() const { return m_chunks.size(); }

private:
    struct Chunk {
        std::unique_ptr<redline::Mesh> mesh;
        float step = 0.0f;
        uint32_t version = 0;
        uint64_t signature = 0;
        glm::vec3 origin{0.0f};
        int frame = 0;
    };
    std::unordered_map<uint64_t, Chunk> m_chunks;
    // A square's old mesh, rebuilt after it was put in this frame's list: freed at the next draw, once that frame
    // is on the screen (freed at once, the renderer read freed memory: the 12-26 crash on taking over a plane).
    std::vector<std::unique_ptr<redline::Mesh>> m_retired;
    // One mesh per kind of thing (and colour): [kind][variant].
    std::unique_ptr<redline::Mesh> m_things[5][3];
    std::unique_ptr<redline::Mesh> m_flagDown;
    std::unique_ptr<redline::Mesh> m_floes[4];
    std::vector<LakeIce::RiverIce> m_runNear;
    void buildThings();
    int m_frame = 0;
};

// Sample spacing (m) for an ice square whose nearest point is `distance` away.
float iceStepFor(float distance);

} // namespace sandbox::weather
