#pragma once
// Drawing blood and gore around the people (and animals) of Kaskaw:
//
//   * sprays: a mist back toward the shooter, a cone of drops out of exit
//     wounds that paints whatever's behind them, bursts and chunks when a
//     limb comes off or a head caves in;
//   * spurts: arterial wounds pump in time with the heart until it stops;
//   * drips: the walking wounded leave a trail;
//   * splats: every drop lands as a stain on the ground or a wall, glossy
//     while wet, drying darker over a few minutes;
//   * pools: under anyone lying and bleeding, a pool that grows with what
//     they lose, shaped to whatever it's on (kerbs, steps, floors, grass);
//   * stumps and bone: the ends of severed limbs, bone through the skin.
//
// The blood on the bodies themselves is BodyGore (painted into the skinned
// people by CrowdMeshes). Everything here respects the gore setting.

#include "gore/BodyGore.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <deque>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::gore {

class GoreView {
public:
    GoreView();
    ~GoreView();

    // Takes this frame's blood events from the simulation, moves the drops,
    // grows the pools. `dt` 0 while paused.
    void update(Simulation& sim, float dt, const glm::vec3& viewPos);
    void draw(const Simulation& sim, float blend, const glm::vec3& viewPos, const glm::vec3& viewForward,
              std::vector<redline::MeshInstance>& out);
    void clear();

    BodyGore& bodies() { return m_bodies; }
    size_t pools() const { return m_pools.size(); }
    size_t splats() const { return m_splats.size(); }
    float bloodOnGround() const; // litres

private:
    struct Drop {
        glm::vec3 position{0.0f}, velocity{0.0f};
        float size = 0.004f;
        float life = 0.0f, maxLife = 2.0f;
        float floor = -1e9f;
        float drag = 0.4f;
        glm::vec3 color{0.4f, 0.01f, 0.015f};
        uint8_t kind = 0; // 0 a drop, 1 mist, 2 a chunk
    };
    struct Splat {
        glm::vec3 position{0.0f}, normal{0.0f, 1.0f, 0.0f};
        glm::vec3 along{1.0f, 0.0f, 0.0f}; // the way it was flying (streaks)
        float size = 0.02f;
        float stretch = 1.0f;
        float born = 0.0f;
        uint32_t seed = 0;
        glm::vec3 color{0.42f, 0.012f, 0.018f};
    };
    struct Pool {
        uint32_t key = 0;
        glm::vec3 centre{0.0f};
        float volume = 0.0f;   // ml
        float drawn = 0.0f;    // radius the mesh was built at
        float born = 0.0f;
        float lastFed = 0.0f;
        uint32_t seed = 0;
        std::unique_ptr<redline::Mesh> mesh;
        bool seen = false;
    };

    void onEvent(Simulation& sim, const damage::BloodEvent& e);
    void spray(Simulation& sim, const glm::vec3& at, const glm::vec3& dir, int count, float speed, float spread,
               float sizeMin, float sizeMax, uint8_t kind, const glm::vec3& color);
    void wallSplat(Simulation& sim, const glm::vec3& from, const glm::vec3& dir, float reach, float size, int satellites);
    void addSplat(const glm::vec3& p, const glm::vec3& n, const glm::vec3& along, float size, float stretch,
                  const glm::vec3& color);
    void feedPool(Simulation& sim, uint32_t key, const glm::vec3& at, float ml);
    void buildPool(Simulation& sim, Pool& pool);
    void rebuildSplats();
    float floorUnder(Simulation& sim, const glm::vec3& p);
    float random() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }
    glm::vec3 randomDir();
    void drawBodyParts(const Simulation& sim, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);

    BodyGore m_bodies;
    std::vector<Drop> m_drops;
    std::deque<Splat> m_splats;
    std::vector<std::unique_ptr<Pool>> m_pools;
    std::unordered_map<uint32_t, float> m_dripTimer, m_spurtPhase;
    std::unique_ptr<redline::Mesh> m_splatMesh;
    glm::vec3 m_splatAnchor{0.0f};
    bool m_splatsDirty = false;
    float m_sinceSplatBuild = 0.0f;
    bool m_splatsWet = true;
    redline::MeshData m_dropData;
    std::unique_ptr<redline::Mesh> m_dropMesh;
    std::unique_ptr<redline::Mesh> m_stump, m_limbEnd, m_shard, m_skullBits, m_sheet;
    float m_time = 0.0f;
    std::mt19937 m_rng{777u};
};

} // namespace sandbox::gore
