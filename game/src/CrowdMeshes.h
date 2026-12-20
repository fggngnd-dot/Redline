#pragma once
// Drawing the people on the streets: every look in pedLooks() gets the
// realistic MakeHuman body (HumanBody.h) with its own shape and clothes,
// plus a lighter copy for people further away. Each person on screen gets
// their own copy skinned to their skeleton every frame (on the CPU, like
// the player's body): the detailed body for the few nearest, the light one
// for everyone else.

#include "Pedestrians.h"
#include "gore/BodyGore.h"
#include "HairSim.h"

#include <redline/Frustum.h>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox {

class CrowdMeshes {
public:
    // Builds every look's bodies (a second or two). False if the body files are missing.
    // `tier`: the weather they dress for (winter S6); load again when it changes.
    bool load(const PedestrianSystem& people, DressTier tier = DressTier::Mild);
    bool loaded() const { return !m_looks.empty(); }
    DressTier tier() const { return m_tier; }

    // Adds an instance for everyone in view. `blend`: how far between the
    // last two simulation steps this frame is.
    void draw(const PedestrianSystem& people, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
              std::vector<redline::MeshInstance>& out);

    // The weather for everyone's hair: set each frame (seconds of game clock,
    // 0..1 rain). The wind comes from windAt() where each person stands.
    float hairClock = 0.0f;
    float hairWetness = 0.0f;
    float hairDistance = 45.0f;
    const glm::vec3* hairWind = nullptr; // if set: this wind everywhere instead (--wind) // hair is simulated this close; further, it just follows the head

    // Wounds drawn on the bodies (blood, holes, severed limbs); null for none.
    gore::BodyGore* gore = nullptr;
    // GPU skinning: the renderer's bone palette. Set, everyone unhurt shares
    // one mesh per look and is bent by their bones on the GPU (and people of
    // the same look are drawn together). Null = skin every body on the CPU.
    std::vector<glm::vec4>* bonePalette = nullptr;
    bool gpuSkinning = true;

    int nearBodies = 8;            // the detailed body for at most this many
    float nearDistance = 16.0f;    // metres
    float drawDistance = 140.0f;
    float handDistance = 30.0f;    // fingers posed (grips) this close; further out, hands at rest

    size_t triangles(bool detailed) const;

    // A look's bodies, for the mass crowds (crowds/CrowdView builds its own
    // tiers from these): the detailed one and the light one. Null if not loaded.
    int lookCount() const { return int(m_looks.size()); }
    const redline::SkinnedMeshData* fullBody(int look) const
    {
        return look >= 0 && look < int(m_looks.size()) ? &m_looks[size_t(look)].full : nullptr;
    }
    const redline::SkinnedMeshData* lightBody(int look) const
    {
        return look >= 0 && look < int(m_looks.size()) ? &m_looks[size_t(look)].light : nullptr;
    }

    // Screenshot helper (--lineup): the given looks standing in a row in
    // their rest pose, `spacing` metres apart along +X (turned by `yaw`),
    // detailed bodies, built once.
    // lineupGrips >= 0 (--lineup-grips G): their forearms raised in front of
    // them showing hand shapes, person i grip G + i (anim::Grip).
    void drawLineup(const PedestrianSystem& people, const std::vector<int>& looks, const glm::vec3& start, float yaw,
                    float spacing, std::vector<redline::MeshInstance>& out);
    int lineupGrips = -1;

private:
    DressTier m_tier = DressTier::Mild;
    struct Look {
        redline::SkinnedMeshData full, light;
        HairRig hair; // the guides both bodies' hair is bound to
        std::unique_ptr<redline::Mesh> fullGpu, lightGpu; // shared GPU-skinned copies (made on first use)
    };
    struct Slot {
        bool detailed = false;
        std::unique_ptr<redline::Mesh> mesh;
        bool seen = false;
        bool still = false; // lying still: skinned once, kept
        const redline::SkinnedMeshData* skin = nullptr; // what the mesh was made from
        uint64_t goreStamp = 0;
        HairState hair;
        float hairClock = -1.0f;
    };
    std::vector<Look> m_looks;
    std::unordered_map<uint32_t, Slot> m_slots;
    std::vector<std::unique_ptr<redline::Mesh>> m_lineup;
    std::vector<glm::vec3> m_lineupAt;
    std::vector<HairState> m_lineupHair;
    float m_lineupClock = -1.0f;
    std::vector<redline::Vertex> m_vertices;
    std::vector<glm::mat4> m_bones;
};

} // namespace sandbox
