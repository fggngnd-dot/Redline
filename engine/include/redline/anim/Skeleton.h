#pragma once
// Skeleton v2: the 14 physics bones (physics/Humanoid.h) plus 38 "detail"
// bones that only animation and drawing use, 52 in all, laid out like the
// Mixamo / MakeHuman game skeletons:
//
//   * 4 helper bones between physics bones (spine1, neck, both clavicles).
//     Nothing poses them directly: each turns part of the way between its
//     neighbours so the belly, neck and shoulders bend smoothly instead of
//     creasing at one joint (the "corrective" bones of AAA rigs).
//   * a hand and 15 finger joints per side (thumb, index, middle, ring,
//     little; three joints each), and a toe per foot. These are posed:
//     by clips that carry hand data, and by grips (gripPose) that close
//     the fingers round whatever is held.
//
// The ragdoll and every physics-side system keep using the 14 bones. The
// detail bones ride on them: their world placement is worked out from the
// physics bones' world transforms (detailTransforms), so a ragdoll's hands
// still hang off its forearms, curled the way they were.
//
// Conventions as in Humanoid.h: metres, Y up, the character faces +Z, its
// left is +X. At rest every detail bone has the same orientation as its
// parent (local rotation = identity) and sits at DetailRig::offset from it.

#include "redline/physics/Humanoid.h"

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace redline::anim {

enum DetailBone : int {
    // Helpers (placed and turned from their neighbours, never posed).
    Spine1, Neck, ClavicleL, ClavicleR,
    // Left hand: the hand, then thumb, index, middle, ring and little finger, 3 joints each.
    HandL,
    ThumbL1, ThumbL2, ThumbL3, IndexL1, IndexL2, IndexL3, MiddleL1, MiddleL2, MiddleL3,
    RingL1, RingL2, RingL3, PinkyL1, PinkyL2, PinkyL3,
    HandR,
    ThumbR1, ThumbR2, ThumbR3, IndexR1, IndexR2, IndexR3, MiddleR1, MiddleR2, MiddleR3,
    RingR1, RingR2, RingR3, PinkyR1, PinkyR2, PinkyR3,
    ToeL, ToeR,
    DetailCount
};
constexpr int kHelperCount = 4;                          // Spine1 .. ClavicleR
constexpr int kPosedCount = DetailCount - kHelperCount;  // hands, fingers, toes: what clips and grips set
constexpr int kSkeletonBones = int(physics::BoneCount) + int(DetailCount); // 52
constexpr int kFingers = 5, kFingerJoints = 3;

enum class Side : uint8_t { Left, Right };
inline int handBone(Side s) { return s == Side::Left ? HandL : HandR; }
// finger 0 = thumb .. 4 = little; joint 0 = knuckle .. 2 = tip.
inline int fingerBone(Side s, int finger, int joint) { return handBone(s) + 1 + finger * kFingerJoints + joint; }

struct DetailBoneInfo {
    const char* name;   // Mixamo's name without the "mixamorig:" prefix
    int parent;         // in skeleton numbering: < BoneCount a physics bone, else BoneCount + detail bone
    bool helper;
};
const DetailBoneInfo& detailBone(int d);
// Name of any of the 52 bones (physics bones by their Mixamo names too).
const char* skeletonBoneName(int b);
// The physics bone a skeleton bone moves with (itself for the 14; a finger's
// is its forearm, a toe's its foot). Anything past the skeleton (hair guide
// bones on a skin) counts as the head.
int coreBoneOf(int skeletonBone);

// Where the detail bones sit at rest, relative to their parents, for one
// body. Read from a skinned mesh's bind matrices (fromInverseBind) or the
// built-in layout of a 1.78 m person (defaultDetailRig).
struct DetailRig {
    std::array<glm::vec3, DetailCount> offset{}; // joint, in the parent bone's space (metres)
    // Bending axes in hand space (for the left hand; the right hand is mirrored).
    glm::vec3 curlAxis{0.0f, 0.0f, -1.0f};       // fingers closing into the palm
    glm::vec3 thumbCurlAxis{0.0f, 0.0f, -1.0f};  // the thumb folding across it
    glm::vec3 spreadAxis{-1.0f, 0.0f, 0.0f};     // fingers fanning apart (the palm's normal)
    std::array<glm::vec3, 5> fingerCurlAxis{};   // each finger's own hinge (they fan out, so each differs a little)
    float scale = 1.0f;                          // the body's height / 1.78 m
    bool valid = false;

    // From a skin whose bone b (b >= firstDetail) has inverse bind matrix
    // inverseBind[firstDetail + d] = translate(-offset[d]) * inverseBind[parent].
    // The same hand for a bigger or smaller person (offsets times s).
    DetailRig scaled(float s) const;
    static DetailRig fromInverseBind(const std::vector<glm::mat4>& inverseBind, int firstDetail, float scale);
};
const DetailRig& defaultDetailRig();

// One hand: the wrist and every finger joint (local rotations).
struct HandPose {
    glm::quat hand{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<glm::quat, kFingers * kFingerJoints> finger;
    HandPose() { finger.fill(glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); }
};

// The posed detail bones (hands and toes). Helpers aren't here: they follow.
struct DetailPose {
    HandPose left, right;
    glm::quat toeL{1.0f, 0.0f, 0.0f, 0.0f}, toeR{1.0f, 0.0f, 0.0f, 0.0f};
    HandPose& hand(Side s) { return s == Side::Left ? left : right; }
    const HandPose& hand(Side s) const { return s == Side::Left ? left : right; }
    // Local rotation of a posed detail bone (HandL .. ToeR), or identity for a helper.
    glm::quat local(int d) const;
    void setLocal(int d, const glm::quat& q);
};

// Hand shapes: how the fingers close round what's held.
enum class Grip : uint8_t {
    Relaxed,   // hanging loose, fingers gently curled
    Fist,
    Open,      // flat, fingers together (a wave, a shove, pushing a door)
    Spread,    // fingers wide (surprise, hands up)
    Point,     // index out
    ThumbsUp,
    Phone,     // a phone held to read or text: fingers round its back, thumb free over the screen
    PhoneEar,  // a phone at the ear
    Cup,       // round a cup or can (wide cylinder)
    Bottle,    // round a bottle neck or a beer can in a bag (narrow cylinder)
    Cigarette, // between index and middle finger
    Pinch,     // thumb and index together (a pen, a fork, a card)
    Pistol,    // trigger finger along the frame
    Rifle,     // support hand under a handguard
    Handle,    // a tool shaft, broom, bag handle, rail, steering wheel
    Flat,      // a palm flat on something (a table, a wall)
    Peace,     // index and middle up in a V, thumb over the other two (a selfie)
    Run,       // a runner's loose half fist, the thumb resting along the index finger
    Count
};
const char* gripName(Grip g);
HandPose gripPose(Grip g, Side s, const DetailRig& rig = defaultDetailRig());

// One hand easing from one grip to the next (a few bytes, for every person).
struct GripState {
    Grip from = Grip::Relaxed, to = Grip::Relaxed;
    float t = 1.0f; // 0 = from .. 1 = to
    // Starts closing toward g (nothing if it's already heading there).
    void set(Grip g);
    // Moves on by dt seconds; `seconds` is about how long a change takes.
    void step(float dt, float seconds = 0.18f);
    HandPose pose(Side s, const DetailRig& rig = defaultDetailRig()) const;
};
struct HandGrips {
    GripState left, right;
    GripState& hand(Side s) { return s == Side::Left ? left : right; }
    void set(Grip l, Grip r) { left.set(l); right.set(r); }
    void step(float dt) { left.step(dt); right.step(dt); }
    DetailPose pose(const DetailRig& rig = defaultDetailRig()) const;
};

// a -> b by t (0..1), shortest way round per joint.
void blendHand(HandPose& a, const HandPose& b, float t);
void blendDetail(DetailPose& a, const DetailPose& b, float t);
// Mirrors left <-> right (for left-handed versions of clips).
void mirrorDetail(DetailPose& pose);

// World placement of every detail bone from the physics bones' world transforms.
void detailTransforms(const std::array<physics::BoneTransform, physics::BoneCount>& core, const DetailPose& pose,
                      const DetailRig& rig, std::array<physics::BoneTransform, DetailCount>& out);

// Where a held thing's grip point is: the middle of the closed hand, its
// axes those of the hand bone (+Y along the fingers' length toward the wrist
// is -Y; +X toward the thumb side for the left hand). From detail transforms.
physics::BoneTransform gripSocket(const std::array<physics::BoneTransform, DetailCount>& detail, Side s,
                                  const DetailRig& rig = defaultDetailRig());

} // namespace redline::anim
