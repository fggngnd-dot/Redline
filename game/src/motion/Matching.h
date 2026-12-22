#pragma once
// Motion matching for everyday movement (engine anim/MotionMatching.h): the
// database built once from the "mm_*" takes in assets/motion (starts, stops,
// veers, turns, turning on the spot, backwards and sideways steps, jogs,
// runs) plus the walk/jog/run/sprint cycles, so every pace from a stroll to
// a flat-out sprint is covered.
//
// Used for upright, healthy movement on foot. Styled gaits (limps, drunk,
// crouched, carrying...) keep the phase-synced cycles in Motion.h.

#include <redline/anim/MotionMatching.h>

namespace sandbox::motion {

// The database, built on first use; null when the clips aren't there.
const redline::anim::MotionDatabase* matchingDatabase();

// Whether motion matching is on (dev menu PLAYER > Motion matching; on by
// default; REDLINE_MOTION_MATCHING=0 starts with it off, for comparisons).
bool matchingEnabled();
void setMatchingEnabled(bool on);

} // namespace sandbox::motion
