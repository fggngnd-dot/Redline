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
// How the species looks in a season (shape, bark, leaf colours).
SpeciesLook speciesLook(Species s, Season season);

// Which species grows at a spot: `conifer` (decided by the woods' old
// conifer/broadleaf mix) picks the group, the place picks within it.
// `pick` is a uniform 0..1 draw.
Species chooseSpecies(const World& world, glm::vec3 ground, bool conifer, bool lone, float pick);

} // namespace sandbox::trees
