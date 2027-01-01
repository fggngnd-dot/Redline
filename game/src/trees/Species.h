#pragma once
// Kaskaw's trees, species by species (the ecology table in the trees and
// terrain plan): which grow where, how each one is shaped, and how its
// leaves change colour through the year.
//
// Lowlands borrow Illinois' woods (oak-hickory uplands, maples on cool
// slopes, cottonwood and silver maple in the river bottoms, bur oaks alone
// on the prairie, red cedar on dry ground); the Ironback Mountains, which
// Illinois doesn't have, carry a northern forest (white pine and hemlock in
// the foothills, spruce up high, paper birch in clearings).

#include "Foliage.h"

#include <cstdint>

namespace sandbox {
class World;
}

namespace sandbox::trees {

enum class Species : uint8_t {
    // Conifers
    WhitePine,
    Spruce,
    Hemlock,
    RedCedar,
    // Broad-leaved
    WhiteOak,
    RedOak,
    BurOak,
    ShagbarkHickory,
    SugarMaple,
    SilverMaple,
    Cottonwood,
    PaperBirch,
    // The coast (after the islands thread's keys, barrier islands and marsh)
    PitchPine,   // conifer: the barrier islands' and sandy shore's pine, open and crooked
    SaltCedar,   // conifer: red cedar on the sea front, salt-pruned into a wind-swept wedge
    RedMangrove, // broad, evergreen: the keys' shore fringe on arching prop roots
    Buttonwood,  // broad, evergreen: a crooked, grey-green shrub tree just above the mangroves
    // The towns and Shy Town's streets, yards and parks (trees/CityGreen.h)
    HoneyLocust,   // the downtown street tree: airy fern-like leaves, gold in fall, a light dappled shade
    Linden,        // littleleaf linden: a dense, neat pyramid on boulevards and parkways
    AmericanElm,   // the old parkway elm: a tall vase of upswept limbs arching over the street
    LondonPlane,   // big, broad, camouflage-mottled bark; parks and wide avenues
    NorwayMaple,   // dense, dark, round; the old neighbourhood street tree, yellow late in fall
    CalleryPear,   // a tight white-blossomed oval in April, deep wine-red in November
    Crabapple,     // a small spreading yard tree, pink in blossom, small red fruit
    Arborvitae,    // conifer: a narrow green column, planted in rows as a screen along yards
    BlueSpruce,    // conifer: the front-yard spruce, silver-blue and stiff
    TreeOfHeaven,  // ailanthus: the weed tree of alleys, rail banks and vacant lots
    Count
};
constexpr int kSpecies = int(Species::Count);

enum class Season : uint8_t {
    Spring,    // April-May: fresh, light green
    Summer,    // June-August
    EarlyFall, // September: the first maples turn
    PeakFall,  // October: maples red and orange, hickories gold, oaks russet
    LateFall,  // November: maples and birches bare, oaks hold on brown
    Winter,    // December-March: bare broadleaves
    Count
};
Season seasonForMonth(int month); // 1..12

const char* speciesName(Species s);
bool isConifer(Species s);
// Planted (street, yard and park) species: they never seed into the woods.
bool isCityTree(Species s);
// How the species looks in a season (shape, bark, leaf colours).
SpeciesLook speciesLook(Species s, Season season);

// How much of a full summer crown of leaves a species has on day `dayOfYear`
// (1..365), smoothly: leafing out in spring (silver maple first, oaks and
// honey locust last), dropping in fall (honey locust, cottonwood and tree of
// heaven first; Norway maple, London plane and Callery pear holding on into
// November; oaks last and only part way, keeping a few dead leaves all
// winter). Evergreens are always 1. For falling-leaf effects: the drop per
// day is the fall in this curve.
float leafShare(Species s, int dayOfYear);

// Coast species stand in salt wind: their library trees lean their crowns
// toward +x (the lee). Turn them so +x points away from the sea.
bool isSaltPruned(Species s);
// The coast's own trees there, if any (Count if the place isn't coast):
// keys, barrier islands, the sandy mainland shore and bluff tops.
Species coastSpecies(const World& world, glm::vec3 ground, float pick);

// Which species grows at a spot: `conifer` (decided by the woods' old
// conifer/broadleaf mix) picks the group, the place picks within it.
// `pick` is a uniform 0..1 draw.
Species chooseSpecies(const World& world, glm::vec3 ground, bool conifer, bool lone, float pick);

} // namespace sandbox::trees
