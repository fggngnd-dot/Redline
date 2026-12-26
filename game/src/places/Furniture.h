#pragma once
// Furniture and fittings: photo-scanned Poly Haven models (CC0, see
// assets/CREDITS.md). The same catalogue furnishes the businesses (bank
// desks, beef-stand stools, garage shelves) and is the shop for decorating
// a home you own: every piece has a price and a category.
//
// Each model is one mesh on the graphics card, drawn wherever it stands
// (like the street props). If a model's files are missing, a plain box of
// the right size stands in, so the game always runs.

#include <array>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <string>
#include <vector>

namespace sandbox {

enum class FurnitureId : int {
    Sofa,           // Sofa_01: three-seat fabric sofa
    SofaChesterfield, // sofa_02
    SofaSectional,  // sofa_03: big modern sofa
    ArmChair,       // ArmChair_01
    ModernArmChair, // modern_arm_chair_01
    LoungeChair,    // mid_century_lounge_chair
    Ottoman,        // Ottoman_01
    CoffeeTable,    // CoffeeTable_01
    ModernCoffeeTable, // modern_coffee_table_01
    IndustrialTable,   // industrial_coffee_table
    DiningTable,    // dining_table
    DiningChair,    // dining_chair_02
    RoundTable,     // round_wooden_table_01
    WoodenChair,    // dining_chair_02 too (WoodenChair_01 is a 2.3 m hall chair)
    Bed,            // GothicBed_01
    Nightstand,     // ClassicNightstand_01
    Dresser,        // drawer_cabinet
    Sideboard,      // modern_wooden_cabinet
    VintageCabinet, // vintage_cabinet_01
    Bookshelf,      // wooden_bookshelf_worn
    SideTable,      // side_table_01
    WallShelf,      // Shelf_01
    BarStool,       // bar_chair_round_01
    MetalStool,     // metal_stool_01
    SteelShelves,   // steel_frame_shelves_01
    ToolCart,       // tool_cart
    ToolChest,      // metal_tool_chest
    OfficeDesk,     // metal_office_desk
    DeskLamp,       // desk_lamp_arm_01
    CeilingLamp,    // modern_ceiling_lamp_01
    Chandelier,     // Chandelier_01
    PendantLamp,    // hanging_industrial_lamp
    FluorescentLight, // mounted_fluorescent_lights
    PlantCalathea,  // calathea_orbifolia_01
    PlantAnthurium, // anthurium_botany_01
    PlantFern,      // fern_02
    CardboardBox,   // cardboard_box_01
    DisplayShelves, // wooden_display_shelves_01
    Crate,          // plastic_crate_01
    Toolbox,        // metal_toolbox
    Count
};
constexpr int kFurnitureCount = int(FurnitureId::Count);

enum class FurnitureCategory { Seating, Tables, Beds, Storage, Lighting, Plants, Garage, Decor };

struct FurnitureInfo {
    FurnitureId id;
    const char* name;     // as the shop lists it
    std::string file;     // under assets/
    std::vector<std::string> nodes; // the parts to use (some files hold several variants)
    FurnitureCategory category;
    int price;            // dollars (0: not for sale, fittings only)
    glm::vec3 size;       // metres (x wide, y tall, z deep), used until the model is loaded
    float yawOffset;      // radians: turns the model so its front faces +Z
    bool hangs = false;   // hangs from the ceiling (lamps)
    // Where a person's seat bones go, sitting on it: the top of the seat (a cushion as it gives under
    // them), measured off the model's own file. Below 0: not a seat.
    float seat = -1.0f;
    float footrest = -1.0f; // a stool's footring, its height (below 0: none)
    // A model whose file is the right piece at the wrong size for its use (the round pedestal table is
    // a 1.0 m high table): drawn scaled to the catalogue's height.
    bool toHeight = false;
};

const FurnitureInfo& furnitureInfo(FurnitureId id);
const char* furnitureCategoryName(FurnitureCategory c);

// Pieces that join the catalogue as the game starts (the hand-built ones: furniture/FurnitureStock.h). Their ids
// follow the built-in ones, and furnitureInfo, furnitureSize and furnitureDrop know them; each says which built-in
// piece it is `like`, so a rule written for "a bed" holds for every bed: switch on furnitureLike(id), not on id.
// Their numbers depend on what is installed: never save one (furnitureInfo(id).file names the piece).
// Add them all before anything reads the catalogue from another thread.
FurnitureId addFurniture(FurnitureInfo info, FurnitureId like);
int furnitureCount();                       // the built-in ones and those added
inline bool furnitureAdded(FurnitureId id) { return int(id) >= kFurnitureCount; }
FurnitureId furnitureLike(FurnitureId id);  // a built-in piece is like itself
void clearAddedFurniture();                 // tests

// Loads every model (registering their textures: call before the texture
// library is built). Index = FurnitureId. Also records each model's real
// size, for furnitureSize() and the physics boxes.
std::vector<redline::MeshData> loadFurnitureModels(redline::TextureLibrary& textures);

// The model's footprint and height once loaded (else the catalogue's size).
// The model stands with its base centre at its position, its front toward +Z
// before it is turned. Safe to call from any thread after loading.
glm::vec3 furnitureSize(FurnitureId id);
// The seat height of a piece to sit on (FurnitureInfo::seat; below 0: not a seat), the hand-built ones' from
// their own seat points (interiors::handBuiltSeats).
float furnitureSeat(FurnitureId id);
float furnitureFootrest(FurnitureId id); // a stool's ring (below 0: none known)
// Lowest point of a hanging model below its mount, ceiling to bottom (metres).
float furnitureDrop(FurnitureId id);

} // namespace sandbox
