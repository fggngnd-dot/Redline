#pragma once
// Wildlife W6: animals and roads. Where the nearest road is, when animals
// cross (deer-vehicle collisions by month and hour), which kinds freeze in
// headlights, which turn up dead by the road and which live in town.
//
// The numbers come from real records for the US Midwest:
//  - by month: state DOT deer-crash counts (Illinois, Michigan, Wisconsin, Pennsylvania)
//    peak hard in November (the rut, ~2x an average month) and October, with a smaller
//    rise in May and June (yearlings pushed out, does looking for fawning cover) and the
//    low in March and April;
//  - by hour: most deer crashes fall in the two hours after sunset, a second, smaller
//    peak in the hour around sunrise, few at midday;
//  - roadkill surveys (the Humane Society, road ecology counts along Midwest roads):
//    squirrels, opossums, raccoons, rabbits and skunks are hit far more often than deer,
//    turtles mostly in May and June when the females cross to lay their eggs.

#include "Species.h"

#include <glm/vec2.hpp>

namespace sandbox {
class World;
}

namespace sandbox::wildlife {

struct RoadSpot {
    bool found = false;
    glm::vec2 point{0.0f};   // nearest point on the road's centre line
    glm::vec2 along{1, 0};   // which way the road runs
    float halfWidth = 7.0f;  // centre line to the pavement's edge
    float distance = 1e9f;   // p to the centre line
    bool highway = false;    // an expressway or highway (roads/), not a grid road
    bool town = false;       // a town or city street
};

// The nearest road to p within maxDistance: grid roads (streets, country roads, bridges)
// and the highways. Viaducts and trenches don't count: nothing walks onto those.
RoadSpot nearestRoad(const World& world, glm::vec2 p, float maxDistance);
// On the pavement (or within margin of its edge).
bool onRoad(const World& world, glm::vec2 p, float margin = 0.0f);

// How likely deer are to be crossing roads this month: 1 = an average month (Nov ~2.2, Apr ~0.45).
float crossingMonth(SpeciesId id, float dayOfYear);
// ...and at this hour: 1 = an average hour (peaks just after sunset).
float crossingHour(SpeciesId id, float hour, float dayOfYear);
// The chance a wandering animal of this kind, near a road, sets off across it when it picks
// its next spot (0 for kinds that don't, or can't get to a road).
float crossingChance(SpeciesId id, float hour, float dayOfYear);

// Stands stock-still, staring into a car's lights, before it bolts.
bool freezesInLights(SpeciesId id);

// Kinds that live in towns as well as the country, and how bold they are there (0 = not at all).
// Raccoons, opossums, squirrels, skunks, coyotes, rabbits and foxes all live in Shy Town.
float townTolerance(SpeciesId id);
// How much of a town's density it will put up with (density 0 country .. 1 downtown).
float townDensityLimit(SpeciesId id);

// What gets found dead by the road this time of year (0 = never). Multiplied by
// how active the kind is (dormant ones aren't out to be hit).
float roadkillWeight(SpeciesId id, float dayOfYear, bool town);

} // namespace sandbox::wildlife
