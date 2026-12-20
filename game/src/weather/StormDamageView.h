#pragma once
// Drawing storm damage (weather/StormDamage): trees lying where they fell
// (or still going over), their root plates and stumps, utility poles down
// with their crossarms, wires hanging from the poles to the ground, and
// the blue-white arcing of live wires (sparks and a flash that lights the
// street).

#include "weather/StormDamage.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox::trees {
class TreeLibrary;
}

namespace sandbox::weather {

class StormDamageView {
public:
    StormDamageView();
    ~StormDamageView();

    // What happened (StormDamage / Simulation::takeStormEvents): sparks, leaves, dust.
    void addEvents(const std::vector<StormEvent>& events);
    void update(float dt, const glm::vec3& wind);
    void draw(const StormDamage& damage, const trees::TreeLibrary& library, const glm::vec3& viewPos,
              std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights);
    void clear();
    // Tornadoes (SD2): the condensation funnel down from the cloud base, the debris cloud whirling at its
    // foot, boards and shingles orbiting in it. `cloudBase` m above the ground.
    void drawTornadoes(const TornadoSystem& tornadoes, const glm::vec3& viewPos, float cloudBase,
                       std::vector<redline::MeshInstance>& out) const;
    size_t tornadoPuffs() const { return m_tornadoPuffs; }
    // Lightning (SD3): the bolts while their strokes light them, the ground flash, struck
    // trees burning. `frameDt` so a stroke shorter than a frame still shows.
    void drawLightning(const StormDamage& damage, const glm::vec3& viewPos, float frameDt,
                       std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights) const;
    size_t boltSegments() const { return m_boltSegments; }
    // Hail (SD3): stones falling round the camera at their terminal speed, bouncing, and lying
    // white on the ground (building up while it hails, melting after). `hail` = the biggest
    // stones falling here (mm), `air` C, `ground(x, z)` the ground height.
    void drawHail(float hail, float air, const glm::vec3& viewPos, float dt, const std::function<float(glm::vec2)>& ground,
                  std::vector<redline::MeshInstance>& out);
    float hailCover() const { return m_hailCover; }
    void setHailCover(float cover, float maxD) { m_hailCover = cover, m_hailMaxD = maxD; }

    // The rotation that tips something standing on its origin over by `angle` toward `dir`.
    static glm::mat3 tipOver(glm::vec2 dir, float angle);
    // A fallen pole (local: standing at the origin, up +Y), and the wires of a downed span.
    static redline::MeshData poleMesh(bool transformer);
    static redline::MeshData spanMesh(const DownedSpan& span, const std::vector<Downed>& downed);

    size_t particleCount() const { return m_bits.size(); }
    static constexpr size_t kMaxParticles = 600;
    static constexpr float kDrawDistance = 600.0f;

private:
    struct Bit {
        glm::vec3 position{0.0f}, velocity{0.0f};
        float age = 0.0f, life = 0.5f, size = 0.05f;
        int kind = 0; // 0 spark, 1 leaf, 2 dust
        float spin = 0.0f;
    };
    struct Flash {
        glm::vec3 position{0.0f};
        float age = 0.0f, life = 0.12f, strength = 1.0f;
    };
    struct SpanMesh {
        bool live = true;
        size_t downedCount = 0;
        std::unique_ptr<redline::Mesh> mesh;
    };
    const redline::Mesh* streetTree(const Downed& d);

    std::unordered_map<uint64_t, std::unique_ptr<redline::Mesh>> m_streetTrees; // by tree key
    std::unordered_map<uint64_t, SpanMesh> m_spans;                            // by span id
    std::unique_ptr<redline::Mesh> m_pole, m_poleDrum, m_rootPlate, m_stump, m_log, m_spark, m_leaf, m_dust;
    std::vector<Bit> m_bits;
    std::vector<Flash> m_flashes;
    glm::vec3 m_wind{0.0f};
    float m_clock = 0.0f;
    mutable size_t m_tornadoPuffs = 0;
    std::unique_ptr<redline::Mesh> m_funnelPuff, m_debrisPuff, m_wallPuff, m_board, m_boltSeg, m_firePuff, m_smokePuff;
    mutable std::unordered_map<uint32_t, BoltPath> m_boltPaths;
    mutable size_t m_boltSegments = 0;
    std::unique_ptr<redline::Mesh> m_hailStone;
    float m_hailCover = 0.0f, m_hailClock = 0.0f, m_hailMaxD = 0.0f;
    std::vector<float> m_groundGrid;
    glm::ivec2 m_groundCell{0};
    uint32_t m_seed = 7;
};

} // namespace sandbox::weather
