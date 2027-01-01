#pragma once
// Gig offers from the mission files: picks one of an app's jobs (missions
// with `app "DoorDosh"` and so on), rolls a run of it from where Teo is, and
// fills in the offer card's places, names and distances.

#include "gigs/GigBoard.h"

#include <random>

namespace sandbox {
class Simulation;
}
namespace sandbox::story {
class MissionSystem;
class StoryState;
} // namespace sandbox::story

namespace sandbox::gigs {

// The jobs (mission indices) an app can offer right now.
std::vector<int> jobsFor(const story::MissionSystem& missions, const story::StoryState& story, App app);

// Rolls an offer for `app`: false if the app has no job open (story flags) or
// nowhere fitted. `teo` is where he is now (x z).
bool rollOffer(story::MissionSystem& missions, Simulation& sim, const story::StoryState& story, App app, Offer& out,
               std::mt19937& rng);

// Fills an offer's places from its rolled run (first random marker = pickup,
// last = drop-off, stops = markers named stop*).
void describe(Offer& o, glm::vec2 teo);

} // namespace sandbox::gigs
