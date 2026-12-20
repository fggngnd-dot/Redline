#pragma once
// The poses of a crowd (crowds C1): what thousands of fans in the stands, and
// later people on a dance floor or along a parade route, do with their bodies.
//
// Each pose is a short loop built on the motion-capture clips (sitting,
// standing about) with the arms and head layered on by hand: clapping,
// both arms up cheering, cupped hands booing, hands on the head groaning,
// rising for the wave, swaying through the seventh-inning stretch. The
// mass crowd (CrowdView) bakes every pose at a few frames a second once at
// load, so a pose costs its bones once a frame however many fans share it.

#include <redline/physics/Humanoid.h>

#include <cstdint>

namespace sandbox::crowds {

enum class Pose : uint8_t {
    // In a seat.
    Sit,        // watching, shifting now and then
    SitTalk,    // turned to a neighbour, talking
    SitClap,    // clapping along
    SitCheer,   // fists up, still sitting
    SitBoo,     // hands cupped round the mouth
    SitGroan,   // hands on the head
    SitDrink,   // a beer or a soda to the mouth now and then
    // On their feet.
    Stand,      // standing in front of the seat, weight shifting
    StandClap,
    StandCheer, // both arms up, pumping
    StandBoo,
    StandGroan,
    StandWave,  // the wave: up with both arms high
    StandSing,  // the seventh-inning stretch: swaying, singing along
    StandPoint, // one arm out at the field (heckling, "he's out!")
    Dance,      // clubs, block parties
    Count
};

struct PoseInfo {
    const char* name;
    bool standing;
    int frames;     // baked frames in one loop
    float seconds;  // one loop
};
const PoseInfo& poseInfo(Pose p);
inline bool standingPose(Pose p) { return poseInfo(p).standing; }

// Variants of each pose (different clips, timing, a left-handed version).
constexpr int kPoseVariants = 3;

// The body `time` seconds into a pose (it loops). `seatHeight` is the seat's
// height above the feet (sitting poses), `scale` the body's height / 1.78 m.
// False if the motion clips are missing (no assets): a hand-built fallback is
// written instead, so crowds still stand and sit.
bool crowdPose(Pose p, float time, int variant, float seatHeight, float scale, redline::physics::HumanoidPose& out);

} // namespace sandbox::crowds
