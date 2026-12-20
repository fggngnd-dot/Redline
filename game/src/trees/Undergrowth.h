#pragma once
// The forest floor and the wild ground round it: ferns, shrubs, saplings,
// fallen leaves and needles, grass tufts. Like the trees, every plant is a
// copy of a small prepared library (kind x variant, dressed for the season)
// instead of being baked one by one into the chunks, so the woods can be
// much thicker underfoot for less memory, and turn with the year: bracken
// goes gold then rust and lies flat in winter, sumac and dogwood shrubs go
// scarlet, fresh leaf litter piles up red and orange in October.
//
// UndergrowthField draws the plants of the blocks round the camera out to
// ~110 m, thinning out (dithered) over the last 25 m, each in the wind
// where it stands. Rocks, logs and trails stay baked in the chunks
// (wild::wildBlockDetails): they're solid, the undergrowth you push through.

#include "trees/Coast.h"
#include "trees/Species.h"
#include "trees/TreeSpots.h"

#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

namespace sandbox {
class World;
struct BlockPlan;
} // namespace sandbox

namespace sandbox::trees {

enum class Plant : uint8_t {
    Fern,     // bracken and wood fern
    Shrub,    // a leafy understorey shrub (hazel, dogwood, sumac)
    Sapling,  // a young tree of the woods' species
    Litter,   // a drift of fallen leaves (or needles under conifers) on the ground
    Tuft,     // a tuft of wild grass
    // The coast's own (trees/CoastPlants.h), in CoastPlant's order.
    DuneGrass,
    Cordgrass,
    Bayberry,
    BeachPlum,
    RugosaRose,
    SeaGrape,
    // The towns' own (trees/CityPlants.h, trees/CityGreen.h), in CityPlant's order.
    Hedge,
    Foundation,
    Hydrangea,
    Perennial,
    Flowers,
    CrackWeed,
    TallWeeds,
    Ivy,
    // The wild meadows' own (trees/Meadows.h), in MeadowPlant's order.
    Bluestem,
    Switchgrass,
    Forb,
    Cattail,
    Bulrush,
    WaterLily,
    Count
};
constexpr int kPlants = int(Plant::Count);
constexpr int kPlantVariants = 4;

struct PlantSpot {
    glm::vec3 base{0.0f};
    Plant plant = Plant::Fern;
    uint8_t variant = 0;
    Species species = Species::SugarMaple; // saplings: which tree; litter: what fell (conifer = needles)
    float scale = 1.0f;
    float yaw = 0.0f;
    glm::vec2 slope{0.0f}; // ground rise per metre in x and z where it grows: litter lies along it
};

// The undergrowth of one countryside block (same result every call). Thick
// under the woods, a few shrubs and tufts in the open. City blocks get
// their yards, beds, ivy and weeds (trees/CityGreen.h).
void undergrowthSpots(const World& world, const BlockPlan& block, std::vector<PlantSpot>& out);
// The coast's plants in a block (part of undergrowthSpots): dune grass on
// the foredunes, shrub thickets behind them, cordgrass in the salt marsh,
// sea grape on the keys (trees/Coast.h zones).
void coastPlantSpots(const World& world, const BlockPlan& block, const CoastGrid& grid, glm::vec2 lo,
                     const std::vector<TreeSpot>& trees, std::vector<PlantSpot>& out);

// The prairie and freshwater marsh plants in a countryside block (part of
// undergrowthSpots; trees/Meadows.h zones).
void meadowPlantSpots(const World& world, const BlockPlan& block, glm::vec2 lo, const std::vector<TreeSpot>& trees,
                      std::vector<PlantSpot>& out);

// A prepared plant, in its own space (foot at the origin), dressed for the season.
redline::MeshData buildPlant(Plant plant, int variant, Season season, bool needleLitter = false);

class UndergrowthField {
public:
    static constexpr float kRange = 110.0f;  // drawn out to here
    static constexpr float kFadeBand = 25.0f; // thinning out over the last stretch

    void setSeason(Season season);
    // Works out the plants of blocks near `view` (up to `budget` blocks a frame).
    void update(const World& world, const glm::vec3& view, int budget);
    void draw(const glm::vec3& view, std::vector<redline::MeshInstance>& instances, float time = 0.0f,
              const glm::vec3* forcedWind = nullptr) const;
    void clear() { m_blocks.clear(); }

    struct Stats {
        size_t blocks = 0, plants = 0, drawn = 0;
    };
    const Stats& stats() const { return m_stats; }

private:
    void buildLibrary();
    const redline::Mesh* mesh(const PlantSpot& s) const;

    struct Block {
        std::vector<PlantSpot> spots;
        glm::vec2 lo{0.0f}, hi{0.0f};
    };
    // kind x variant, plus needle litter, plus one sapling per species.
    std::array<std::shared_ptr<redline::Mesh>, kPlants * kPlantVariants> m_plants;
    std::array<std::shared_ptr<redline::Mesh>, kPlantVariants> m_needles;
    std::array<std::shared_ptr<redline::Mesh>, kSpecies> m_saplings;
    Season m_season = Season::Summer;
    bool m_built = false;
    std::unordered_map<uint64_t, Block> m_blocks;
    mutable Stats m_stats;
};

} // namespace sandbox::trees
