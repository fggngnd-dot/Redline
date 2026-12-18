#include "power/Substations.h"

namespace sandbox::power {

const std::vector<SubstationDef>& substationDefs()
{
    // From the map draft (redline/mile-city): each district's box, and the
    // spot where the draft marks its substation.
    static const std::vector<SubstationDef> defs = {
        {"Substation 01", "Kowal Park", {280, 120}, {150, 0}, {430, 240}, false},
        {"Substation 02", "the far North Side", {620, 80}, {430, 0}, {1000, 170}, false},
        {"Substation 03", "Logan Fields", {340, 330}, {250, 240}, {430, 400}, false},
        {"Substation 04", "the West Side", {300, 630}, {200, 560}, {430, 690}, false},
        {"Substation 05", "The Ring", {700, 600}, {565, 560}, {1000, 690}, false},
        {"Substation 06", "the Stockyards", {330, 930}, {250, 840}, {400, 1030}, false},
        {"Substation 07", "Midway Park", {800, 1050}, {640, 980}, {1000, 1110}, false},
        {"Substation 08", "Steel Harbor", {700, 1300}, {500, 1220}, {1000, 1400}, false},
        {"Substation 09", "Lark County", {100, -300}, {-500, -560}, {560, -60}, true},
        {"Substation 10", "Ironwood County", {-350, 450}, {-1040, -120}, {-180, 1450}, true},
        {"Substation 11", "Saltmarsh County", {1600, 700}, {1350, 150}, {2000, 1300}, true},
    };
    return defs;
}

} // namespace sandbox::power
