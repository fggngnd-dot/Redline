#pragma once
// What people do with their arms when the dice are kind, over whatever else
// they are doing (Person::act). how: 0 not at all .. 1.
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

void brawl(Pose& p, float t, float how);  // guard up, and swinging

} // namespace deck::gesture
