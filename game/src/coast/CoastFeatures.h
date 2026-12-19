#pragma once
// Kaskaw's coast landmarks (island shape milestone 3): the sheer rock faces
// of the Ironback sea cliffs and the north-shore bluffs, sea arches standing
// off the headlands, a sea cave you can take a boat into, lighthouses on the
// capes and islands, and piers at the island harbours.
//
// Everything is worked out once from the island's ground when the world is
// made (Coast's constructor), then each block's share is built into its
// chunk mesh (buildForBlock), so it is drawn, shadowed and collides like the
// rest of the world.

#include <glm/vec2.hpp>
#include <redline/MeshBuilder.h>

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sandbox {

class World;
class Island;

namespace coast {

enum class FeatureKind { Lighthouse, Pier, SeaArch, SeaCave };

struct Feature {
    FeatureKind kind = FeatureKind::Lighthouse;
    std::string name;
    glm::vec2 at{0.0f};       // world metres: a lighthouse's tower, a pier's root on the shore,
                              // an arch's middle, a cave's mouth
    glm::vec2 seaward{1, 0};  // unit: toward open water
    float ground = 0.0f;      // ground height at `at`
    float size = 0.0f;        // tower height, pier length, arch height, cave depth (metres)
};

// A run of sheer rock face along the shore: one column per point.
struct CliffWall {
    std::vector<glm::vec2> points;   // on the waterline
    std::vector<glm::vec2> out;      // unit, toward the sea
    std::vector<float> top;          // the cliff top's height behind each point
    std::vector<float> bottom;       // where the face starts (under water, or above a cave mouth)
};

class Coast {
public:
    // Finds every feature from the world's island (and keeps clear of its roads).
    explicit Coast(const World& world);

    const std::vector<Feature>& features() const { return m_features; }
    const std::vector<CliffWall>& walls() const { return m_walls; }
    const Feature* find(const std::string& name) const;
    // Round a lighthouse or a pier's root: no trees or wild grass here.
    bool clearing(glm::vec2 p) const;

    // Cuts the sea cave's channel into the ground. Call once, before anything
    // else reads the ground from other threads.
    void carve(Island& island) const;

    // Builds everything whose anchor lies in block (bx, bz).
    void buildForBlock(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool far) const;

private:
    void traceWalls(const World& world);
    void placeFeatures(const World& world);
    void index(const World& world);

    std::vector<Feature> m_features;
    std::vector<CliffWall> m_walls;
    // Block index (bz * n + bx) -> what to build there: walls' segments
    // (wall, segment) and features (-1, feature).
    std::unordered_map<int, std::vector<std::pair<int, int>>> m_byBlock;
};

} // namespace coast
} // namespace sandbox
