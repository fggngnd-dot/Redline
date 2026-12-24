#pragma once
// Emotes: gestures Teo can make on the spot from the emote wheel (hold the
// middle mouse button, point at one, let go). Each is placed with two-bone
// arm IK (anim/PoseBlend.h): the hand goes to a spot relative to the body
// (above the shoulder for a wave, the brow for a salute, the hips...), the
// fingers take a grip (anim/Skeleton.h), and it eases in and out over the
// walk. Short ones play once; the stances (arms crossed, hands on hips)
// hold until you move.

#include "motion/Hands.h"

#include <redline/physics/Humanoid.h>

namespace sandbox::motion {

enum class Emote : uint8_t {
    Wave,
    ThumbsUp,
    Point,
    Shrug,
    Salute,
    CrossArms,
    HandsOnHips,
    Facepalm,
    Cheer,
    Beckon,
    Count
};
constexpr int kEmoteCount = int(Emote::Count);

struct EmoteInfo {
    const char* name;  // on the wheel
    float length;      // seconds (0: held until cancelled)
};
const EmoteInfo& emoteInfo(Emote e);

// One emote playing (or none).
struct EmotePlay {
    int emote = -1;      // Emote, or -1
    float time = 0.0f;   // seconds into it
    float blend = 0.0f;  // 0..1 how far it's faded in
    bool stopping = false;
    bool active() const { return emote >= 0; }
    void start(Emote e);
    void stop() { stopping = emote >= 0; }
    // Moves on; fades out at the end (or when stopped), then clears.
    void step(float dt);
};

// The emote's arms (and a little of the head and chest) over `pose`, for a
// body standing at `feet` turned by `facing`.
void applyEmote(const EmotePlay& play, const redline::physics::HumanoidRig& rig, redline::physics::HumanoidPose& pose,
                const glm::vec3& feet, const glm::quat& facing);
// The hands for it.
GripPair emoteGrips(Emote e, float time);

// Holding the phone up as a camera (phone/Phone.h's camera app). mode 1: the rear
// camera, both hands round it at eye height in front of the face, elbows in;
// mode 2: a selfie, the right arm out to `phoneAt` (world, where the game puts
// the camera) and the free left hand doing `gesture` (phone::SelfiePose: 0 smile,
// 1 peace, 2 thumbs up, 3 point, 4 tough, 5 wave), with the head turned to the lens.
// Holding a fishing rod (wildlife W8): the right hand round the reel seat at `reelHand`, the
// left on the reel's crank at `crankHand` (world), elbows down and in. `weight` 0..1.
void applyRodHold(const redline::physics::HumanoidRig& rig, redline::physics::HumanoidPose& pose, const glm::vec3& feet,
                  const glm::quat& facing, const glm::vec3& reelHand, const glm::vec3& crankHand, float weight);
void applyPhoneCamera(int mode, int gesture, float time, const glm::vec3& phoneAt, const redline::physics::HumanoidRig& rig,
                      redline::physics::HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing, float weight);
GripPair phoneCameraGrips(int mode, int gesture);

} // namespace sandbox::motion
