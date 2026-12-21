#pragma once
// The zone layer: what kind of place a point is, beyond its buildings. Like
// the population zones of the big open-world games, every part of the map
// has a wealth level and a police presence, and the population table
// (Population.h) says how busy its streets and sidewalks are at each hour.
//
//   wealth   1 (the poorest blocks) .. 7 (the Mile, Gold Shore)
//   police   how often a patrol car comes by and how fast help arrives:
//            Patrolled (downtown and the rich lakefront), Normal, Thin
//            (the industrial south and the open country)
//
// Cheap: a point-in-polygon pass over a few dozen small district outlines,
// then table lookups. Nothing ray-casts. Fine to call many times a second,
// from any thread that may read the World.

#include "Population.h"

#include <cstdint>
#include <glm/vec2.hpp>

namespace sandbox {

class World;
struct District;

enum class PoliceCover : uint8_t { Thin, Normal, Patrolled };

struct Zone {
    const District* district = nullptr; // nullptr outside Shy Town
    PopDistrict kind = PopDistrict::Country;
    int wealth = 3;                     // 1..7
    PoliceCover police = PoliceCover::Normal;
    // How long the police take to answer a call here, times the city's
    // usual (Patrolled 0.75, Normal 1, Thin 1.6). For dispatch to scale by.
    float responseScale = 1.0f;
    const char* name() const;           // the district's name, else "Kaskaw County"
};

Zone zoneAt(const World& world, glm::vec2 p);
// A district's wealth (1..7) by its id ("gold", "austen", ...); 0 if it has none.
int districtWealth(const char* id);
const char* policeCoverName(PoliceCover c);

} // namespace sandbox
