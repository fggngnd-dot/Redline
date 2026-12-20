#pragma once
// The coast's plant zones (after the islands thread's shape: keys, barrier
// islands, bluff isles, the salt marsh behind the Outer Blanks, the sandy
// ocean shore). From the water up:
//
//   Keys:      a red mangrove fringe standing in the shallows on prop roots,
//              then buttonwood and sea grape on the low coral rock.
//   Beach:     bare sand below the wrack line (h < 1.2 m, < 80 m from the sea).
//   Foredune:  American beachgrass binding the dunes, rugosa rose at the back.
//   Back dune: thickets of bayberry, beach plum and rugosa rose, then a
//              maritime wood of pitch pine and salt-pruned red cedar, cut
//              lower and more wedge-shaped the nearer the sea.
//   Marsh:     smooth cordgrass meadows on the low shore behind the barriers.
//   Bluff:     salt-pruned cedar and bayberry on the cliff tops.
//
// Lake Kaskaw's islands and shores are inland country: no salt there.
#include "IslandShape.h"

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::trees {

enum class CoastZone : uint8_t { None, Beach, Foredune, BackDune, Marsh, KeyFringe, KeyUpland, Bluff };

struct CoastHere {
    CoastZone zone = CoastZone::None;
    float shore = 1e9f;          // m to the sea (negative: in the water)
    float marsh = 0.0f;          // Island::saltMarsh
    glm::vec2 seaward{0.0f, 0.0f}; // unit, toward the nearest open water
    int isle = -1;
};

// What coast this is (h: the ground height there).
// `withSeaward`: also work out `seaward` (four more shore lookups; it's
// worked out anyway on barrier islands, which need it).
CoastHere coastAt(const World& world, glm::vec2 p, float h, bool withSeaward = true);
// Toward the nearest open water from p (unit).
glm::vec2 seawardAt(const World& world, glm::vec2 p);
// Could a block centred here have any salt coast at all? (A cheap test
// before working anything out: within ~1 km of the sea or a sea island.)
bool nearSaltCoast(const World& world, glm::vec2 p);

// coastAt worked out once on a grid over an area (a block and its lanes),
// for code that asks about hundreds of points in it.
class CoastGrid {
public:
    CoastGrid() = default;
    CoastGrid(const World& world, glm::vec2 lo, glm::vec2 hi, float cell = 6.0f);
    CoastHere at(glm::vec2 p) const;
    bool any() const { return m_any; }

private:
    glm::vec2 m_lo{0.0f};
    float m_cell = 5.0f;
    int m_nx = 0, m_nz = 0;
    std::vector<CoastHere> m_cells;
    bool m_any = false;
};
// The yaw that turns a salt-pruned library tree (crown pushed to +x) away from the sea.
float leeYaw(glm::vec2 seaward);
const char* coastZoneName(CoastZone z);

} // namespace sandbox::trees
