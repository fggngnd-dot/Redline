#pragma once
// Draws what GlassSystem broke: each broken pane a dark hole with jagged
// glass left round the frame, boarded ones plywood, and the glass coming
// down: shards that tumble, glint and lie on the sidewalk for a while.

#include "destruction/GlassSystem.h"

#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

#include <map>
#include <memory>
#include <vector>

namespace sandbox::destruction {

class GlassView {
public:
    GlassView();
    ~GlassView();
    void update(float dt);
    void draw(const GlassSystem& glass, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void clear();
    size_t shardCount() const { return m_shards.size(); }

    static constexpr size_t kMaxShards = 700;
    // Broken windows are drawn out to this far (further, the city draws its far facades).
    static constexpr float kDrawDistance = 320.0f;
    // A pane's mesh (tests): hole + jagged edges, or plywood. Relative to `origin`.
    static void paneMesh(redline::MeshBuilder& mb, const WindowPane& p, PaneState state, uint64_t seed, const glm::vec3& origin);

private:
    struct Built {
        uint32_t version = ~0u;
        std::vector<PaneState> seen;
        std::unique_ptr<redline::Mesh> mesh;
        glm::vec3 origin{0.0f};
        bool used = false;
    };
    struct Shard {
        glm::vec3 position{0.0f}, velocity{0.0f};
        glm::vec3 axis{1.0f, 0.0f, 0.0f};
        float angle = 0.0f, spin = 0.0f, size = 0.05f;
        float length = 1.0f; // a dagger of plate glass is this many times longer than wide
        float floor = 0.0f;
        float age = 0.0f, life = 40.0f;
        bool resting = false;
        uint32_t shape = 0;
    };
    void spawn(const WindowPane& p, float ground, uint32_t seed);

    std::map<uint64_t, Built> m_built;
    std::vector<Shard> m_shards;
    redline::MeshData m_shardData;
    std::unique_ptr<redline::Mesh> m_shardMesh;
    uint32_t m_seed = 77;
};

} // namespace sandbox::destruction
