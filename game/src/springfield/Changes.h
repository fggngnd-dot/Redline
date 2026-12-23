#pragma once
// What the player's past did to the town, as far as its buildings go. Part of
// WorldSettings, so a town with a building gone is its own town to every cache.
// timetravel/TownRecord.h works it out from what was done and when; all zero is
// the town as history left it.

#include <compare>
#include <cstdint>

namespace sandbox::springfield {

// The Tread-Over Boot Shop on the square's east side (Front::WalkOver).
enum class BootShop : uint8_t {
    AsBuilt,  // whatever its year says (Square.cpp's frontLook)
    Boarded,  // just burnt out: sheets of plywood and soot
    Gone,     // the building mended and let to somebody else
    Kept,     // never burnt: still the boot shop, its sign still lit
};

struct Changes {
    uint32_t wrecked = 0; // a bit for each Front that was knocked down: a car park since
    BootShop bootShop = BootShop::AsBuilt;

    auto operator<=>(const Changes&) const = default;
    bool any() const { return wrecked != 0 || bootShop != BootShop::AsBuilt; }
    // Mixed into WorldSettings::key(): 0 when nothing was changed.
    uint64_t mark() const
    {
        const uint64_t v = uint64_t(wrecked) << 8 | uint64_t(bootShop);
        return v * 0x9E3779B97F4A7C15ull;
    }
};

} // namespace sandbox::springfield
