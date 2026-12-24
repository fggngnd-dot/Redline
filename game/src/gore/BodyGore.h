#pragma once
// Wounds on the people themselves, drawn into their skinned bodies:
//
//   * blood soaking out from every wound into the skin and clothes, growing
//     with what the wound has bled and running down the body, glossy while
//     it's fresh; dark entry holes and ragged exit wounds; bruises;
//   * the back of someone lying in a pool soaked through;
//   * limbs cut off at the joint (the body's mesh split in two, each part
//     following its own bone) and heads caved in (the skull flattened).
//
// CrowdMeshes asks for the body to skin (skinFor) and paints each frame's
// skinned vertices (paint). Off when the gore setting is off.

#include "ClothSim.h"
#include "Pedestrians.h"

#include <redline/Skinning.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace sandbox::gore {

class BodyGore {
public:
    // The mesh to skin for this person: `base`, or a copy cut where a limb
    // came off / with the head crushed. The reference stays valid until forget().
    // `cloth`: the moving-clothes bones baked into `base` (bakeClothBones), so
    // a loose sleeve or trouser hem goes with the limb it hangs from.
    const redline::SkinnedMeshData& skinFor(const Pedestrian& p, const redline::SkinnedMeshData& base, bool detailed,
                                            const ClothBones* cloth = nullptr);
    // Which cut skinFor gives (severed limbs + crushed head; 0: none). When it
    // changes the cut skin is rebuilt in place, with a new triangle list, so a
    // mesh made from it must be made again.
    static uint32_t cutKey(const Pedestrian& p);
    // The physics bone each skin bone of `skin` moves with: the 14 as they
    // are, hands/fingers/toes with their limb, cloth bones with the body bone
    // they are a turned copy of, hair and face bones with the head.
    static std::vector<uint8_t> coreBones(const redline::SkinnedMeshData& skin, const ClothBones* cloth);
    // Exposed for the checks: the cut itself.
    static void cutBody(const Pedestrian& p, const redline::SkinnedMeshData& base, const ClothBones* cloth,
                        redline::SkinnedMeshData& out);
    // Changes whenever the painting would change (new wounds, blood spreading).
    uint64_t stamp(const Pedestrian& p) const;
    // Tints freshly skinned vertices (same order as skin.bindPose) with blood.
    // `anchor`: where the vertices are relative to (the pelvis, in the world);
    // `ground`: the floor under them (for the side lying in the pool).
    void paint(const Pedestrian& p, const redline::physics::HumanoidRig& rig, const redline::SkinnedMeshData& skin,
               bool detailed, const glm::vec3& anchor, float ground, std::vector<redline::Vertex>& vertices);
    // Drops what it keeps for people not drawn for a while.
    void endFrame();

private:
    struct Soak {
        uint64_t stamp = ~0ull;
        std::vector<float> blood;   // 0..1 per vertex
        std::vector<float> hole;    // 0..1 per vertex (dark, wet wound)
        std::vector<float> bruise;  // 0..1 per vertex
        bool fresh = true;
    };
    struct Cut {
        uint32_t key = 0;  // severed mask + crushed bit
        redline::SkinnedMeshData skin;
    };
    struct Entry {
        Soak soak[2];      // [detailed]
        Cut cut[2];
        bool seen = true;
        int unseen = 0;
    };
    void build(const Pedestrian& p, const redline::SkinnedMeshData& skin, Soak& soak);
    const redline::physics::HumanoidRig* m_rig = nullptr;
    std::vector<redline::Vertex> m_rest;
    std::vector<glm::mat4> m_restBones;
    std::unordered_map<uint32_t, Entry> m_people;
};

} // namespace sandbox::gore
