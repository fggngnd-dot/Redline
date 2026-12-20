#pragma once
// How a fighter's body looks this instant: hands up in a guard, a jab
// snapping out, a round kick turning the hips over, knees in the clinch,
// kneeling on someone with a choke sunk in. FightSystem fills a Stance for
// the player and for every brawling pedestrian each step; Player and
// PedestrianSystem lay it over their walk (arm and leg IK on top).
//
// Small on purpose (no other fight headers) so Player.h and Pedestrians.h
// can carry one without pulling in the fight system.

#include <redline/physics/Humanoid.h>

#include <cstdint>
#include <glm/vec3.hpp>

namespace sandbox::fight {

struct Stance {
    enum class Mode : uint8_t {
        Off,       // not fighting: the walk is left alone
        Stand,     // on their feet: guard, strikes, kicks, blocks, slips
        Clinch,    // holding someone by the head (knees, throws, slams)
        Held,      // held in someone else's clinch: bent over, hands on their arms
        Ground,    // kneeling on someone who's down: ground strikes
        Choke,     // kneeling behind someone, arms locked round their neck
        Argue,     // squaring up, jabbing a finger
        Cheer,     // watching a fight: fists pumping
        Film,      // watching a fight: phone up, recording
        Struggle,  // two people wrestling over a weapon
        Dazed,     // rocked: hands low, wobbling
    };
    Mode mode = Mode::Off;
    uint8_t move = 0;          // fight::MoveId being thrown (when moveTime >= 0)
    float moveTime = -1.0f;    // seconds into it (-1: none)
    float windup = 0.2f, active = 0.1f, recovery = 0.25f; // its timing (scaled by the style's speed)
    float guard = 1.0f;        // 0 hands low .. 1 guard up
    float block = 0.0f;        // 0..1 arms up covering the head
    float slip = 0.0f;         // -1 slipping left .. 1 right (head movement)
    float duck = 0.0f;         // 0..1 dipping under a hook or a high kick (knees bend, head drops)
    float pull = 0.0f;         // 0..1 pulling the head back out of range
    float check = 0.0f;        // 0..1 lead shin raised to check a leg kick
    float wobble = 0.0f;       // 0..1 rocked: legs going, hands sinking
    float bounce = 0.0f;       // seconds (a boxer's bounce on the feet)
    float time = 0.0f;         // seconds, for idle motion
    float shake = 0.0f;        // 0..1 effort shaking the arms (struggling, choking)
    bool moving = false;       // feet are walking (keep the walk's legs)
    bool southpaw = false;     // right side leads (mirrors everything)
    uint8_t weapon = 0;        // 0 fists, 1 knife, 2 bat, 3 pistol (in the right hand)
    bool skipArms = false;     // the arms are posed elsewhere (the player's bat or knife: combat/WeaponPose)
    glm::vec3 reach{0.0f, 1.2f, 0.6f}; // Clinch/Choke/Struggle/Ground: where the hands go (model space: faces +Z, left +X)
};

// 0..1: how far out the move is at `moveTime` (chamber, snap out, hold, come back).
float extension(const Stance& s);

// Lays the stance over `pose` (a walk or idle). Nothing happens for Mode::Off.
void applyStance(redline::physics::HumanoidPose& pose, const Stance& s, const redline::physics::HumanoidRig& rig);

// Where the right palm is in model space after applyStance (to draw a held weapon), and which way the hand points.
void handFrame(const redline::physics::HumanoidPose& pose, const redline::physics::HumanoidRig& rig, glm::vec3& palm,
               glm::vec3& forward);

} // namespace sandbox::fight
