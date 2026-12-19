#pragma once
// How people crouch round a dice game: squatting on their heels, down on one
// knee, sitting on a stoop or bending over for a look; shaking the dice,
// throwing them, putting money down, celebrating and cursing. Set by
// DiceSystem, applied over the standing pose by Pedestrians.cpp and Player.cpp.

#include <redline/physics/Humanoid.h>

#include <cstdint>

namespace sandbox::motion {
struct GripPair;
}

namespace sandbox::dice {

struct DiceStance {
    enum class Mode : uint8_t { Off, Squat, Kneel, Sit, Stand } mode = Mode::Off;
    float blend = 0.0f;   // 0 standing .. 1 all the way down
    float time = 0.0f;
    uint32_t seed = 0;    // everyone holds themselves a little differently
    float seat = 0.36f;   // Sit: the step's height above the feet
    // Each 0..1, eased by whoever sets them.
    float shake = 0.0f;   // the dice rattling in a fist by the ear
    float reach = 0.0f;   // leaning in, hand to the ground (money, the dice)
    float cheer = 0.0f;
    float groan = 0.0f;
    float cash = 0.0f;    // holding folded bills up in the left hand
    float throwT = -1.0f; // seconds into a throw (-1: not throwing)
    float look = 0.0f, lookDown = 0.45f; // the head: radians left (+) and down
};
constexpr float kThrowSeconds = 0.55f, kReleaseAt = 0.26f; // the dice leave the hand at kReleaseAt

void applyDiceStance(redline::physics::HumanoidPose& pose, const DiceStance& st, const redline::physics::HumanoidRig& rig);

// What their hands are closed round.
motion::GripPair gripsFor(const DiceStance& st);

} // namespace sandbox::dice
