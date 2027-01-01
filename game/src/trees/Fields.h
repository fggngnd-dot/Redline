#pragma once
// Kaskaw's farmland: corn, soybeans, winter wheat and alfalfa hay on the
// flat open country, each field going through its real year.
//
// Where: open lowland (no woods, the forestCover noise's clearings), flat
// (a few metres of fall across a block at most), away from towns, rivers,
// the shore, roads' corridors, trails and the wild country's places. The
// fields are laid out on farm cells of 4 x 4 blocks (312 m, about a quarter-
// quarter section like the real Midwest's 40-acre fields); a cell's open
// blocks are one field, and the unused lanes between them are ploughed
// through, so a field runs on unbroken across them. A country road or a
// wood ends it; the lane round its edge stays a grass headland, with a
// fencerow of trees here and there (trees/TreeSpots).
//
// When (Illinois's crop calendar, each field a few days either way):
//   Corn:  planted late April to mid May, knee high by the Fourth of July,
//          tasselled at 2.5 m by mid July, dented and drying from late
//          August, brown in September, combined in October; stalks and
//          husks lie over the field till spring (some fields chisel-
//          ploughed black in the fall).
//   Soy:   planted in May, rows closed over by July, gold in mid September,
//          leaves dropped to bare brown pods a week later, combined late
//          September to mid October; a thin stubble.
//   Wheat: sown in early October, a green carpet of shoots through the
//          winter (under the snow), up and headed by late May, gold by mid
//          June, combined around the Fourth of July; golden straw stubble
//          after, some fields double-cropped with late soybeans.
//   Hay:   alfalfa, cut four times (late May, then every ~5 weeks), the cut
//          rows drying in swaths a few days, then round bales lying out
//          a week or two before they're hauled in; purple in bloom before
//          each cut; dormant brown in winter.
// Corn and soybean fields swap each year (the corn-soy rotation).
//
// The farmland is worked out once a block (cached), so the terrain, the
// grass, the woods and the crops can all ask about any point cheaply.

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox {
class World;
}

namespace sandbox::trees {

enum class Crop : uint8_t { Corn, Soy, Wheat, Hay, Count };

// The looks a field wears through the year: each has its own prepared row
// pieces (trees/Crops.h). Heights within a look scale continuously.
enum class CropLook : uint8_t {
    Bare,          // tilled soil: ploughed in the fall, worked in spring, just planted
    CornSprout,    // a few leaves in rows (to ~25 cm)
    CornKnee,      // knee to chest high, leaves arching
    CornTall,      // head high and more, no tassels yet
    CornTassel,    // full height, tassels and silk, ears on
    CornTurning,   // dented: lower leaves dead, the rest greying
    CornDry,       // brown and rattling, ears hanging down
    CornStubble,   // cut stalks and husks and leaves over the ground
    SoySprout,     // paired seed leaves in rows
    SoyBush,       // trifoliate bushes, rows still open
    SoyFull,       // a closed green canopy, knee to thigh high
    SoyYellow,     // the whole field gold
    SoyBare,       // leaves dropped: brown stems and fuzzy pods
    SoyStubble,    // short stems and a little chaff
    WheatShoots,   // a green carpet of tillers (fall to early spring)
    WheatJointing, // standing up, still leafy
    WheatHeaded,   // heads out, green
    WheatTurning,  // green going gold
    WheatRipe,     // golden, heads nodding
    WheatStubble,  // golden straw stubble, chopped straw in lines
    HayGrowing,    // alfalfa coming back after a cut
    HayBloom,      // in purple flower, ready to cut
    HaySwath,      // just cut: short stubble, the hay drying in windrows
    HayBales,      // short stubble and round bales lying out
    HayDormant,    // winter: low and brown-green
    Count
};
constexpr int kCropLooks = int(CropLook::Count);

const char* cropName(Crop c);
const char* cropLookName(CropLook l);

struct Field {
    int cellX = 0, cellZ = 0;  // its farm cell
    Crop crop = Crop::Corn;     // this year's crop (see cropFor)
    bool alongX = true;         // the rows run along X (else along Z)
    float rowSpacing = 0.76f;   // m between rows
    float rowPhase = 0.0f;      // where row 0 sits across the rows (m, world)
    glm::vec2 cellMin{0.0f}, cellMax{0.0f}; // the farm cell's extent (world m)
    uint64_t seed = 0;
    bool valid() const { return seed != 0; }
};

// A field on one day (and, for the harvest sweeping across it, at one place:
// `across` 0..1 is how far across the field the row is).
struct CropState {
    CropLook look = CropLook::Bare;
    float height = 0.0f;       // top of the crop over the ground (m)
    float cover = 0.0f;        // share of the ground the crop hides seen from above (0..1)
    glm::vec3 colour{0.2f};    // the crop's colour seen from far off (linear albedo)
    float grow = 1.0f;         // how far through its look (scales the row pieces' height)
    bool residue = false;      // last crop's leavings on the ground (stubble looks)
};

// Days of the year are 0 = 1 January .. 365.
CropState cropState(const Field& field, float dayOfYear, float across = 0.5f);

// The colour of the tilled soil (for the far crop sheet between the rows).
glm::vec3 soilColour();

// ---- The harvest, driven from outside (combines working a field) --------------------
//
// By default each corn, soy and wheat field is combined by the calendar, the
// cut sweeping across it over a day or two. Something that works the field
// itself (the seasons' combines) takes a farm cell over with setHarvested:
// `share` 0..1 is how far across the field the cut has reached, measured
// across the rows from the cell's low edge (cellMin.y when the rows run along
// X, cellMin.x when they run along Z). The crop stands ripe beyond it and is
// stubble behind it, whatever the calendar says, till clearHarvest hands the
// cell back. Thread-safe. Hay fields keep their own cutting.
void setHarvested(int cellX, int cellZ, float share);
void clearHarvest(int cellX, int cellZ);
float harvestedShare(int cellX, int cellZ); // -1: the calendar's
// Bumped on every change (all cells, and the one cell): the crops redraw
// the tiles of a cell whose count moved.
uint32_t harvestVersion();
uint32_t harvestVersion(int cellX, int cellZ);
// The calendar's harvest day for this field this year (day of year), or -1 (hay).
float harvestDay(const Field& field);
// Is the crop ripe and dry, waiting for the combine, on this day (by the
// calendar: from drying down till its own harvest is done)?
bool harvestDue(const Field& field, float dayOfYear);

class Farmland {
public:
    static constexpr int kCell = 4; // blocks per side of a farm cell

    explicit Farmland(const World& world);

    // Is this block part of a field?
    bool fieldBlock(int bx, int bz) const;
    // The field covering p (a block or a ploughed-through lane), or an invalid one.
    Field fieldAt(glm::vec2 p) const;
    // The field a block belongs to (invalid if it isn't one).
    Field fieldOfBlock(int bx, int bz) const;
    // Is the lane on the low-X (axis 1) / low-Z (axis 0) side of block bx, bz
    // ploughed through (both its neighbours in the same field, no road)?
    bool laneInField(int bx, int bz, int axis) const;
    // Is the open lane on the block's low side a field's grass edge (the
    // block on one side a field, the other not)?
    bool laneIsHeadland(int bx, int bz, int axis) const;

    // This year's crop of a farm cell (corn and soy swap year to year).
    Crop cropFor(int cellX, int cellZ, int year) const;
    int year() const { return m_year; }

private:
    bool evaluate(int bx, int bz) const;
    const World& m_world;
    int m_n = 0;
    int m_year = 2026;
    // -1 not worked out yet, 0 no, 1 a field. Filled lazily from any thread.
    std::unique_ptr<std::atomic<int8_t>[]> m_blocks;
};

// The world's farmland (worked out on first use; thread-safe).
const Farmland& farmland(const World& world);

} // namespace sandbox::trees
