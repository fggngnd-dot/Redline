#pragma once
// Drawing crowds of thousands (crowds C1): every fan in every venue, as
// GPU-skinned copies of the street people's own bodies, in three tiers:
//
//   * near (within ~9 m, at most a dozen): the detailed body, its own bones
//     each frame, hands and hair included, as close as the street's people;
//   * mid (to ~55 m): the street's light body;
//   * far (beyond): a still lighter body (~a fifth of the triangles), no
//     shadow of its own (fans that far are a few pixels under a stand roof).
//
// Mid and far fans share baked poses: every crowd pose (CrowdPoses.h) is
// worked out once at load for every look, a few frames a second, as the
// bones' 3x4 rows the renderer's bone palette wants. Each frame only the
// poses someone is using are copied into the palette, and every fan in that
// pose points at the same copy, so 10,000 fans cost about as many bones as
// a few hundred people (GPU Gems 3 ch. 2's instanced crowd, on Redline's
// bone palette). The mid and far bodies are re-weighted onto the 14 main
// bones (fingers to their forearm, hair to the head) so a pose is 42 rows.

#include "crowds/Crowds.h"

#include <redline/Frustum.h>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>

#include <memory>
#include <vector>

namespace sandbox {
class CrowdMeshes;
class PedestrianSystem;
} // namespace sandbox

namespace sandbox::crowds {

class CrowdView {
public:
    // Builds the tiers' bodies from the street people's and bakes every pose
    // (a second or two). False if the people's bodies aren't loaded.
    bool load(const CrowdMeshes& meshes, const PedestrianSystem& people);
    bool loaded() const { return !m_looks.empty(); }

    void draw(const CrowdSystem& crowds, const glm::vec3& viewPos, const redline::Frustum& view,
              std::vector<redline::MeshInstance>& out, std::vector<glm::vec4>& palette);

    float nearDistance = 9.0f;
    int nearBodies = 12;
    float midDistance = 55.0f;
    float drawDistance = 700.0f;
    bool farShadows = false;

    struct Stats {
        size_t near = 0, mid = 0, far = 0, culled = 0, poses = 0, paletteRows = 0;
    };
    const Stats& stats() const { return m_stats; }
    size_t triangles(int tier) const; // per body: 0 near, 1 mid, 2 far

private:
    struct Look {
        const redline::SkinnedMeshData* full = nullptr;
        redline::SkinnedMeshData mid, far; // on the 14 main bones
        std::unique_ptr<redline::Mesh> fullGpu, midGpu, farGpu;
        int rig = 0;
        float scale = 1.0f;
        uint32_t firstPose = 0; // into m_baked (pose-major: pose, variant, frame)
    };
    std::vector<Look> m_looks;
    // Every look's every pose frame: 42 palette rows each (14 bones x 3).
    std::vector<glm::vec4> m_baked;
    std::vector<uint32_t> m_poseFirst; // per Pose: frames before it in one look's block (all variants)
    uint32_t m_posesPerLook = 0;
    // This frame: where each baked pose went in the palette (stamp-checked).
    std::vector<int32_t> m_placed;
    std::vector<uint32_t> m_placedStamp;
    uint32_t m_stamp = 0;
    std::vector<glm::mat4> m_bones;
    Stats m_stats;
    const PedestrianSystem* m_rigs = nullptr;

    uint32_t poseIndex(Pose p, int variant, int frame) const;
};

} // namespace sandbox::crowds
