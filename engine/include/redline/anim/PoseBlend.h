#pragma once
// Putting poses together: layers with bone masks, additive poses,
// inertialization and two-bone IK.
//
//   * Layers: one pose over another on a subset of bones (the arms texting
//     over a walk), each bone weighted by a mask.
//   * Additive: the difference between a pose and its reference, added on
//     top of anything (breathing, a flinch, a lean), scaled by a weight.
//   * Inertialization (Bollo, "Inertialization: High-Performance Animation
//     Transitions in Gears of War", GDC 2018; Holden's spring-damper form):
//     when a character switches to a new pose source, the new pose takes over
//     at once and the old pose's offset from it (and how fast that offset was
//     changing) decays to nothing over a short half-life. Only one source is
//     evaluated, and nothing snaps.
//   * Two-bone IK: turns a limb's two joints so its end lands on a target
//     (a hand on a door handle or a cup, a foot on a kerb), bending toward
//     a hint (elbows out and back, knees forward).

#include "redline/anim/Skeleton.h"
#include "redline/physics/Humanoid.h"

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace redline::anim {

// How much a layer drives each bone (0..1), and the pelvis offset.
struct BoneMask {
    std::array<float, physics::BoneCount> bone{};
    float pelvis = 0.0f;
    float leftHand = 0.0f, rightHand = 0.0f, toes = 0.0f; // detail bones (DetailPose)

    static BoneMask full();
    static BoneMask upperBody();    // spine up: chest, head, both arms (the spine half)
    static BoneMask arms();         // both arms and hands
    static BoneMask arm(Side s);    // one arm and its hand
    static BoneMask head();         // head (and a little chest)
    static BoneMask legs();         // pelvis offset, thighs, shins, feet
};

// Blends `overlay` into `base` bone by bone: base = slerp(base, overlay, mask * weight).
void layerPose(physics::HumanoidPose& base, const physics::HumanoidPose& overlay, const BoneMask& mask, float weight);
void layerDetail(DetailPose& base, const DetailPose& overlay, const BoneMask& mask, float weight);

// An additive pose: each bone's rotation relative to a reference pose
// (delta = inverse(reference) * pose), the pelvis offset as a difference.
void makeAdditive(const physics::HumanoidPose& pose, const physics::HumanoidPose& reference, physics::HumanoidPose& delta);
// base = base * delta^weight (per bone, masked).
void addAdditive(physics::HumanoidPose& base, const physics::HumanoidPose& delta, float weight,
                 const BoneMask& mask = BoneMask::full());

// Inertialization of a whole pose (14 bones, pelvis offset, hands and toes).
class PoseInertializer {
public:
    float halflife = 0.12f; // seconds for the leftover offset to halve (0.08 snappy .. 0.2 soft)

    // The character switches source: from now on update() is given the new
    // pose, and the old one (the last output) fades out of it.
    void transition();
    // Adds what's left of the old pose to `pose` (the new source's pose this
    // frame) and remembers the result. Call once per frame with the frame's dt.
    void update(physics::HumanoidPose& pose, float dt, DetailPose* detail = nullptr);
    // Forgets everything (a teleport, a respawn).
    void reset();
    bool active() const { return m_active; }

private:
    struct Track {
        std::array<glm::vec3, physics::BoneCount> x{}, v{}; // offset (rotation vector) and its rate
        glm::vec3 px{0.0f}, pv{0.0f};                        // pelvis offset and its rate
        std::array<glm::vec3, kPosedCount> dx{}, dv{};       // detail bones
    } m_offset;
    physics::HumanoidPose m_last, m_prev;
    DetailPose m_lastDetail, m_prevDetail;
    float m_lastDt = 1.0f / 60.0f;
    bool m_haveLast = false, m_havePrev = false, m_pending = false, m_active = false;
};

// Two-bone IK on the rig's arms and legs, in place on a pose standing at
// `feet` turned by `facing`. `target`: where the wrist (arms) or ankle
// (legs) should be, world space. `hint`: a point the elbow / knee bends
// toward. `weight` 0..1. Returns how far (metres) the end still is from the
// target afterwards (0 = reached; > 0 = out of reach, stretched as far as it goes).
float solveArmIK(const physics::HumanoidRig& rig, physics::HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing,
                 Side side, const glm::vec3& target, const glm::vec3& hint, float weight,
                 const DetailRig& detail = defaultDetailRig());
float solveLegIK(const physics::HumanoidRig& rig, physics::HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing,
                 Side side, const glm::vec3& target, const glm::vec3& hint, float weight);

// The generic solver: joints a (root), b (middle), c (end) with world
// rotations aRot, bRot and local rotations aLocal, bLocal; turns the locals
// (by the smallest turns) so c reaches t, the middle joint bending toward
// the world point `hint`. Out of reach: the limb straightens toward t.
void twoBoneIK(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& t, const glm::vec3& hint,
               const glm::quat& aRot, const glm::quat& bRot, glm::quat& aLocal, glm::quat& bLocal);

} // namespace redline::anim
