#pragma once

// Cloud-to-ground lightning (storm damage SD3): what a flash hits and what
// it does there.
//
// The weather (WeatherSystem::lightningStrikes) says where a ground flash
// comes down. As the stepped leader nears the ground, the tallest things
// close by send up connecting streamers; the one whose reach (its
// "attractive radius") takes in the leader's path wins. Eriksson's radius,
// R = 0.84 I^0.74 h^0.6 (m, with I the peak current in kA and h the height
// in m), makes a 30 m tree pull in strikes from ~85 m round and a 300 m
// tower from ~340 m: towers get hit, lone trees in fields get hit, the
// ground between them rarely does.
//
// Numbers: peak current log-normal, median 31 kA (CIGRE / Berger first
// strokes), 3-4 return strokes on average 40-60 ms apart (about one flash
// in six is a single stroke), the channel ~2-3 cm across but glowing a few
// metres wide; about 90% of people struck live; a struck tree is usually
// scarred, sometimes split; dry wood and roofs catch fire now and then.

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace sandbox::weather {

enum class StrikeKind : uint8_t {
    Ground,   // open ground or a road
    Tree,     // a tree: scarred, sometimes split (felled), now and then set burning
    Pole,     // a power pole: a transformer may blow (outage), the crossarm may splinter
    Building, // a roof: houses and walk-ups can catch fire
    Tower,    // a tall building with a lightning protection system: nothing happens
    Car,      // the metal body carries it round the people inside; electronics may die
    Person,   // knocked down and burnt, most live
    Water,    // the lake: it spreads out over the surface
};

// A thing that could take the strike (from the storm's own lists, the city's
// lots, or the simulation's people and cars).
struct StrikeTarget {
    StrikeKind kind = StrikeKind::Ground;
    glm::vec3 top{0.0f};   // where the channel would attach
    float height = 0.0f;   // above the ground round it (m)
    uint64_t key = 0;      // the thing's own id (tree/pole key, car id, person index)
    bool transformer = false; // poles: a can transformer on it
};

struct Strike {
    uint32_t id = 0;
    StrikeKind kind = StrikeKind::Ground;
    uint64_t key = 0;
    glm::vec3 at{0.0f};       // where it attached
    glm::vec3 ground{0.0f};   // the ground under it
    glm::vec3 cloud{0.0f};    // where the channel leaves the cloud base
    float peakKA = 30.0f;
    int strokes = 3;
    float strokeAt[8]{};      // seconds after `time` of each return stroke
    float time = 0.0f;        // StormDamage's clock when it struck
    uint32_t seed = 0;
    bool fire = false;        // it set something burning (tree, roof, crossarm)
    float burnFor = 0.0f;     // a tree or crossarm fire: seconds it burns (roofs: the building's own fire)
    bool split = false;       // a tree blown apart (felled)
    bool transformer = false; // a transformer blew (sparks, bang, outage)
    bool near = false;        // within reach of the effects (otherwise just seen and heard)
};

// Eriksson's attractive radius (m) of a thing `heightM` tall for a first
// stroke of `peakKA` kA.
float attractiveRadius(float heightM, float peakKA);
// A first-stroke peak current (kA) from a uniform 0..1 (log-normal, median 31).
float peakCurrentFor(float u);
// How many return strokes (1..8) from a uniform 0..1 (mean ~3.5, 1 in 6 single).
int strokesFor(float u);

// Which target a leader coming down at `p` (ground point) attaches to: the
// one whose attractive radius reaches furthest past its distance from `p`.
// -1: the ground at p.
int pickTarget(const std::vector<StrikeTarget>& targets, glm::vec3 p, float peakKA);

// The channel's shape: a jagged path from `cloud` to `at` (tortuous, ~10 m
// steps, mostly downward) and a few branches that die out short of the
// ground. Points in order; `branchStart[i]` is the first point of branch i
// (the main channel runs from 0 to branchStart[0]-1, or to the end).
struct BoltPath {
    std::vector<glm::vec3> points;
    std::vector<int> branchStart;  // index of each branch's first point
    std::vector<int> branchParent; // the main-channel point each branch leaves from
};
BoltPath boltPath(glm::vec3 cloud, glm::vec3 at, uint32_t seed);

// How bright the channel is `t` seconds after the flash began (0..1): a
// flash at each return stroke falling off in a millisecond or two, with a
// fainter glow between strokes (continuing current) and nothing after.
// `window`: the frame's length, so a stroke that began and faded inside the frame still shows.
float boltBrightness(const Strike& s, float t, float window = 0.0f);

} // namespace sandbox::weather
