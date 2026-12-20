#pragma once
// Drawing the wildlife: every animal build's skinned body (a detailed one
// up close, a light one further off), skinned to its skeleton every frame
// on the CPU like the people; carcasses skinned once and kept; birds as a
// body and two flapping wings; and the tracks and blood on the ground.

#include "BirdParts.h"
#include "Wildlife.h"

#include <redline/Frustum.h>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::wildlife {

class AnimalMeshes {
public:
    AnimalMeshes();
    ~AnimalMeshes();

    void draw(const WildlifeSystem& wildlife, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
              std::vector<redline::MeshInstance>& out);
    // Prints and blood near `around` (rebuilt a few times a second). `highlight`: the
    // hunter's eye is on (tracks stand out, fresh ones brightest).
    void drawTracks(const WildlifeSystem& wildlife, const World& world, const glm::vec3& around, bool highlight,
                    std::vector<redline::MeshInstance>& out);

    // Fur (wildlife W1): coats are drawn as the undercoat plus shells (layers of hair tips)
    // up close: up to `furShells` of them within `furDistance` metres, fewer further off.
    int furShells = 16;
    float furDistance = 22.0f;
    // How far into winter it is (0 high summer .. 1 the depth of winter): coats grow
    // longer and thicker for the cold (set from the calendar).
    float winter = 1.0f;
    int nearBodies = 6;
    float nearDistance = 45.0f;
    float drawDistance = 330.0f;
    // For the log: triangles in each build's detailed body.
    size_t triangles(int build) const;

private:
    struct Body {
        redline::SkinnedMeshData full, light;
    };
    struct Slot {
        bool detailed = false;
        std::unique_ptr<redline::Mesh> mesh;
        bool seen = false;
        bool still = false;
        bool skinned = false;
        int decayKey = -1; // W5: which look of a carcass it was skinned with
    };
    void ensureBodies(const WildlifeSystem& wildlife);

    std::vector<Body> m_bodies;
    std::unordered_map<uint32_t, Slot> m_slots;
    std::vector<redline::Vertex> m_vertices;
    std::vector<glm::mat4> m_bones;
    // Birds: body, left wing, right wing, leg, display fan, per kind.
    std::unique_ptr<BirdParts> m_birdLook;
    // Snakes: the body segments, the head and a cobra's hood, per kind.
    std::vector<std::unique_ptr<redline::Mesh>> m_snakeParts;
    // Tracks.
    std::unique_ptr<redline::Mesh> m_tracks;
    float m_tracksBuiltAt = -100.0f;
    bool m_tracksHighlight = false;
    glm::vec3 m_tracksAround{0.0f};
};

} // namespace sandbox::wildlife
