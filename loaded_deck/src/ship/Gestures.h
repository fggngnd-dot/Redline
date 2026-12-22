#pragma once
// What people do with their arms when the dice are kind, over whatever else
// they are doing (Person::act). how: 0 not at all .. 1.
#include "Handwork.h"

#include <redline/physics/Humanoid.h>

namespace deck::gesture {

using Pose = redline::physics::HumanoidPose;
void clap(Pose& p, float t, float how);
void cheer(Pose& p, float t, float how);  // both fists up
void groan(Pose& p, float t, float how);  // shoulders down, shaking the head
void watch(Pose& p, float t, float how);  // bent toward the table
void behind(Pose& p, float t, float how); // hands behind the back: the pit boss
void carry(Pose& p, float t, float how);  // a glass in the right hand
void offer(Pose& p, float t, float how);  // the same glass, held out

// A dealer at work: the back, arms, wrists and head that put the hands where
// they're wanted. Person::act carries no more than a pose, so whoever is about
// to be drawn is set down here first (drawing is on one thread).
struct Work {
    const Handwork* hands = nullptr;
    float scale = 1.0f;                             // their height / 1.78 m
    glm::quat level{1, 0, 0, 0};                    // the table's frame into theirs: people stand upright while she rolls
    glm::quat wrist[2]{{1, 0, 0, 0}, {1, 0, 0, 0}}; // out: the hands' own rotations, left and right
};
extern Work* working;
void work(Pose& p, float t, float how);

void brawl(Pose& p, float t, float how);  // guard up, and swinging

} // namespace deck::gesture
