#pragma once
// The shape of the State of Kaskaw: the mainland's outline and every island
// off its coasts, as authored data in world metres (x east, y south; the
// world spans -9984..9984 on both axes since the 20 km grow; Shy Town's Ring is near 945, -516).
//
// The outline borrows Illinois's logic, not its literal border: a straighter
// north shore, a long west coast bulging out where the Ironback Mountains
// meet the sea (the Mississippi bluffs' spot), and a pointed southern toe
// where the Cedar River meets the sea (Cairo's confluence). Lake Kaskaw cuts
// into the north-east, as Lake Michigan does.
//
// Offshore (research and plan: "Reshaping Kaskaw: coasts, keys and islands"):
//   - The Lost Keys: a coral-rock key chain trailing east off the toe, low
//     (1-2 m), mangrove-fringed, with Loose Change Bay behind it, ending at
//     Master Key (the end of the road).
//   - The Outer Blanks: barrier islands off Saltmarsh County's ocean coast
//     with dunes on the sea side, marsh on the back side, Saltmarsh Sound
//     behind them and an inlet in front of Port Halcyon.
//   - The Many-Two Islands: dolomite islands in Lake Kaskaw along a drowned
//     escarpment (bluffs facing north-west, gentle the other way), led by
//     Eager Beaver Island, plus Snack Island in the Narrows.
//   - The Molars and Hermit's Thumb: sea stacks and a rocky islet off the
//     Ironback coast.

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {

enum class IsleKind {
    Key,     // low coral rock, 1-2 m, mangroves, very shallow flats round it
    Barrier, // sand: beach and dunes on the sea side, flats and marsh behind
    Bluff,   // dolomite: a cliff on one side, a gentle slope on the other
    Rock,    // a sea stack or rocky islet: steep all round
};

struct IsleSpec {
    std::string name;
    std::string group; // the chain it belongs to ("The Lost Keys"...), or ""
    IsleKind kind = IsleKind::Key;
    std::vector<glm::vec2> spine;  // centre line (one point = a round island)
    std::vector<float> halfWidth;  // half width at each spine point (metres)
    glm::vec2 seaward{0.0f, 0.0f}; // Barrier: the open-sea side; Bluff: the cliff side
    float top = 2.0f;              // highest ground above the water (metres)
};

namespace islandshape {

// The mainland's outline polygons (clockwise on the map, world metres). The
// first is the main body; Lake Kaskaw is cut out of it afterwards. The rest
// are pieces the lake or the sea cut off (the Saltmarsh spit).
const std::vector<std::vector<glm::vec2>>& mainland();
// Every island.
const std::vector<IsleSpec>& isles();

} // namespace islandshape

} // namespace sandbox
