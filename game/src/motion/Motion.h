#pragma once
// Motion capture for people: the clip library (assets/motion, loaded once)
// and the locomotion built from it: idles, walks, jogs, runs and sprints
// blended by speed at a shared stride phase, in several styles (an older
// person's walk, a limp, drunk, crouched...).
//
// Everything in here falls back to the hand-made animation in Animation.cpp
// when the clips aren't there (e.g. a build without assets/motion).

#include <redline/anim/MotionClip.h>
#include <redline/physics/Humanoid.h>

#include <cstdint>

namespace sandbox::motion {

// The clips (loaded on first use from assets/motion).
const redline::anim::MotionLibrary& library();
const redline::anim::MotionClip* clip(const char* name);
bool available();

// How someone walks. The style replaces the everyday walk; past its pace
// (fleeing, say) they break into the everyday jog and run.
enum class Gait : uint8_t {
    Normal, Brisk, Lady, Old, Heavy, Drunk, HurtLeg, HurtLegLeft, HurtBelly, Scared, Crouch, Sneak,
    // Moods and walking with something (motion/Activities.h picks these for the crowd):
    Cool, Relaxed, Sad, Happy, Confident,
    Talk,     // walking along chatting with someone, hands moving
    Carry,    // a box held in front in both hands
    Suitcase, // a heavy case in one hand
    Count
};

// The standing-and-moving pose at `speed` (m/s), `phase` (0..1 through a
// stride cycle, 0 = left heel strike) and `time` (seconds, for the idle).
// `seed` picks between variants (which idle, which everyday walk).
// Returns false if there are no clips.
bool locomotion(Gait gait, float speed, float phase01, float time, uint32_t seed,
                redline::physics::HumanoidPose& out);
// Metres covered by one full stride cycle (two steps) at this speed.
float strideLength(Gait gait, float speed, uint32_t seed);

// Standing about: an idle clip picked by `seed`, at `time` seconds in.
bool idle(float time, uint32_t seed, redline::physics::HumanoidPose& out);
// Talking with someone (hands moving).
bool talking(float time, uint32_t seed, redline::physics::HumanoidPose& out);

} // namespace sandbox::motion
