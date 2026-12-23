#pragma once
// Scenario points (perf/feel step 9): the spots on a street where people
// stop and do something, worked out from the street furniture and the shops
// of each block, so the same corner always has the same payphone call or
// smoke break. Someone walking by may step over and use one (a call, a look
// in the shop window, a newspaper, a seat), and scenes start people already
// using them (Ambient.cpp). Each kind of point has its hours: smoke breaks by
// the dumpsters in working hours, smokers outside the diners at night,
// people hanging round the lamp posts late in the quiet neighbourhoods.

#include "Population.h"
#include "motion/Activities.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <vector>

namespace sandbox {

class World;

enum class PointKind : uint8_t {
    Bench,        // sit a while: a coffee, the phone, lunch
    Payphone,     // a call
    Newsboxes,    // a look at the papers
    ParkingMeter, // feeding the meter
    Mailbox,      // posting a letter
    BikeRack,     // locking up a bike
    SmokeBreak,   // by a dumpster or the trash bags: a smoke, a coffee
    ShopWindow,   // looking in a shop window
    NightDoor,    // outside a diner or a corner store at night: smokes and beers
    LampPost,     // hanging round under a lamp late at night
    Fountain,     // a while standing in a park: at a fountain's rim, at a food cart's counter
    Lawn,         // open lawn in a park (picnics, games: Ambient's lawn scenes, never a Point scene)
    Vendor,       // behind a park food cart's counter, serving
    Count
};

struct PointInfo {
    const char* name;
    float open, close;              // hours it's used (close < open: past midnight)
    motion::Activity acts[3];       // what people do there (None-terminated)
    float stayMin, stayMax;         // seconds
    float seat;                     // seat height (< 0: they stand)
    uint8_t capacity;               // people at once
    float use;                      // chance a passer-by stops (times the row's `stops`)
};
const PointInfo& pointInfo(PointKind k);

struct ScenarioPoint {
    PointKind kind = PointKind::Bench;
    glm::vec2 at{0.0f};   // where they stand (or sit)
    glm::vec2 face{0.0f, 1.0f}; // which way they face
    float spread = 0.0f;  // a second person stands this far to the side (along the kerb)
    uint32_t key = 0;     // the same point always has the same key
};

// The points of one city block (none for blocks without a sidewalk), or of a landmark's park
// (its benches and fountain).
void scenarioPointsForBlock(const World& world, int bx, int bz, std::vector<ScenarioPoint>& out);
// Whether the point is in use at this hour, in this kind of district.
bool pointOpen(PointKind k, float hour, PopDistrict d);

} // namespace sandbox
