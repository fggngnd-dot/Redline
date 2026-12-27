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

enum class FeatureKind {
    Lighthouse, Pier, SeaArch, SeaCave,
    // Beaches (island shape milestone 5): on the barrier islands' sea side
    // and the island towns' beaches.
    LifeguardStand, // `at` on the sand, facing `seaward`
    DuneWalkover,   // a boardwalk from `at` (behind the dunes) out over them, `size` metres long
    SandFence,      // a run of slatted fence along the dune foot, `size` metres long, across `seaward`
    BeachUmbrellas, // a cluster of umbrellas and towels round `at`; `size` = how many
    // The Neverglades (map milestone 8, coast/GladesFeatures.cpp).
    AirboatDock,  // a floating dock on the Cedar River at Pike's Landing; `seaward` = toward the water, `size` = length
    LookoutTower, // the Grassriver Lookout: concrete tower with a spiral ramp; `size` = deck height
    Chickee,      // a thatched camping platform on stilts over a slough; `size` = 1 single, 2 double
    MissileSite,  // the abandoned missile battery on its filled hammock; `size` = half size
};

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
    void placeBeaches(const World& world);
    void index(const World& world);

    std::vector<Feature> m_features;
    std::vector<CliffWall> m_walls;
    // Block index (bz * n + bx) -> what to build there: walls' segments
    // (wall, segment) and features (-1, feature).
    std::unordered_map<int, std::vector<std::pair<int, int>>> m_byBlock;
    // Ground kept clear of trees and wild grass: capsules (a, b, radius),
    // and which of them touch each block.
    struct Clear {
        glm::vec2 a, b;
        float r;
    };
    std::vector<Clear> m_clear;
    std::unordered_map<int, std::vector<int>> m_clearByBlock;
    glm::vec2 m_origin{0.0f};
    float m_pitch = 78.0f;
    int m_n = 0;
};

} // namespace coast
} // namespace sandbox
