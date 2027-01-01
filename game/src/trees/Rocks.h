#pragma once
// The wild rocks of Kaskaw: boulders strewn through the woods and fields,
// tilted slabs on the hillsides, scree below the crags, and the crags and
// cliff bands of the Ironback Mountains themselves.
//
// Like the trees and the undergrowth, every rock is a copy of a small
// prepared library (kind x variant x level of detail) instead of being baked
// one by one into the chunks. The library's rocks are cut, not blown up like
// balloons: each starts as a ball, is sliced by a handful of random fracture
// planes (the flat faces and sharp edges of broken stone), layered into
// ledges where it is sedimentary (slabs and crags: the Ironbacks are old
// folded sandstone and shale), then weathered with a little noise. They are
// painted in the world by Material::Rock (the rock texture projected from
// all three directions, so nothing stretches and no UVs are needed), mossy
// on their tops in the damp woods (MeshInstance params.x), lichen-spotted,
// darker where they sit in the ground.
//
// RockField works out the rocks of the blocks round the camera (crags out to
// ~1.3 km, boulders ~400 m, scree ~80 m), draws them, and gives each chunk's
// collision the solid ones (appendRockCollision).

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

namespace sandbox {
class World;
struct BlockPlan;
} // namespace sandbox

namespace sandbox::trees {

enum class RockKind : uint8_t {
    Boulder, // a rounded, broken lump: glacial erratics in the lowlands, fallen blocks up high
    Slab,    // a flat, layered plate lying with the hillside
    Crag,    // a tall, ledged block of the mountain itself: side by side they make cliff bands
    Scree,   // a small sharp stone, in drifts below the crags (and cobbles on gravel bars and gully floors)
    Shelf,   // a broad, thin ledge of a harder bed jutting out over the softer rock worn back under it: a rock shelter
    Count
};
constexpr int kRockKinds = int(RockKind::Count);
constexpr int kRockVariants = 6;
constexpr int kRockLods = 3;

struct RockSpot {
    glm::vec3 base{0.0f};     // where it sits (world metres; the rock is sunk into the ground below this)
    RockKind kind = RockKind::Boulder;
    uint8_t variant = 0;
    float size = 1.0f;        // metres across (the library's rocks are 1 m across)
    float yaw = 0.0f;
    glm::vec2 lean{0.0f};     // tilt toward x / z (slabs lie with the slope, crags lean out of it)
    float moss = 0.0f;        // 0 bare .. 1 thick moss on its top
};

// The rocks of one countryside block and the open lanes beside it (same
// result every call). Rural blocks only.
void wildRockSpots(const World& world, const BlockPlan& block, std::vector<RockSpot>& out);

// A prepared rock in its own space: about 1 m across, its foot at the origin
// (a fifth of it below, to sit in the ground). lod 0 finest .. 2 coarsest;
// kRockLods = the coarse shape used for collision.
redline::MeshData buildRock(RockKind kind, int variant, int lod);

// Where a rock's library copy goes: its rotation (with size) for a MeshInstance.
glm::mat3 rockFrame(const RockSpot& s);

// The solid rocks of a block (all but scree), and its cliff faces, into a
// chunk's collision mesh.
void appendRockCollision(redline::MeshBuilder& mb, const World& world, const BlockPlan& block);

// The cliff faces of a block: wherever the mountainside is steeper than
// about 37 degrees, a skin of rock laid over the terrain on a fine grid
// (`step` metres), standing proud of it in ledges along the bedding (harder
// beds jut out, soft partings are cut back), split by vertical gullies, and
// tucked back under the ground at its edges. Positions are relative to
// `origin`. Empty where nothing is steep. Same result every call.
redline::MeshData cliffFaces(const World& world, const BlockPlan& block, float step, glm::vec3& origin);

class RockField {
public:
    static constexpr float kCragRange = 1300.0f;   // crags drawn out to here
    static constexpr float kBoulderRange = 420.0f; // boulders and slabs
    static constexpr float kScreeRange = 80.0f;
    static constexpr float kFadeBand = 30.0f;

    void update(const World& world, const glm::vec3& view, int budget);
    // Builds cliff faces for blocks round the camera (a few a frame).
    void draw(const glm::vec3& view, std::vector<redline::MeshInstance>& instances) const;
    void clear() { m_blocks.clear(); }

    struct Stats {
        size_t blocks = 0, rocks = 0, drawn = 0, crags = 0, cliffs = 0;
    };
    const Stats& stats() const { return m_stats; }

private:
    void buildLibrary();
    struct Block {
        std::vector<RockSpot> spots;
        glm::vec2 lo{0.0f}, hi{0.0f};
        bool mountain = false;
        int bx = 0, bz = 0;
        // Cliff faces: fine (2 m) near, coarse (4 m) far; built when first needed.
        std::shared_ptr<redline::Mesh> cliff[2];
        glm::vec3 cliffOrigin[2]{};
        bool cliffTried[2] = {false, false};
    };
    static constexpr float kCliffFineRange = 260.0f;
    std::array<std::shared_ptr<redline::Mesh>, kRockKinds * kRockVariants * kRockLods> m_rocks;
    bool m_built = false;
    std::unordered_map<uint64_t, Block> m_blocks;
    // Blocks past the boulders with no mountain in them (nothing to show there):
    // remembered, so the noise isn't asked again every frame.
    std::unordered_map<uint64_t, bool> m_flat;
    // How far above the ground the camera was at the last update (beyond a rooftop's
    // height): distances count it, so from a plane the boulders below drop out.
    float m_lift = 0.0f;
    float slant(float d) const { return m_lift > 0.0f ? std::sqrt(d * d + m_lift * m_lift) : d; }
    mutable Stats m_stats;
};

} // namespace sandbox::trees
