#pragma once
// Teo's equipment: every tool and gadget he can carry for jobs and crimes,
// with what the real thing weighs, costs, runs on and sounds like. Each one
// is Redline's own design under a parody brand (the snap gun is a Klikmaster
// SG-7, the cut-off tool a Milwaukeen Fuelish 3"). The ids are stable: the
// weapon wheel's icons and the save file use them, so only ever add to the end.
//
// Plan doc: https://claude.ai/artifact/Y3KQwjnjacecvP8pGLAq9z

#include <array>
#include <cstdint>
#include <string>

namespace sandbox::gear {

enum class GearId : uint8_t {
    Binoculars,
    Flashlight,
    Duffel,
    Headphones,
    PryBar,
    Mask,
    MetalDetector,
    SlimJim,
    SnapGun,
    CutOffTool,
    KeyCloner,
    DyePackJammer,
    Camera,
    FishingRod,
    LockPicks,
    ThermalDrill,
    GlassCutter,
    ZipTies,
    NightVision,
    Scanner,
    Drone,
    GpsTracker,
    Laptop,
    Grapple,
    FirstAid,
    JerryCan,
    Lighter,
    BoltCutters,
    Scuba,
    Count
};
constexpr int kGearCount = int(GearId::Count);

// How it's carried and used.
enum class Carry : uint8_t {
    Hand,   // taken out into the hands (puts the gun away): binoculars, tools
    Worn,   // put on and left on (a mask, headphones, the duffel): works with a gun out
    Switch, // switched on and left in a pocket (the jammer, the scanner)
};

// Where it lives when it isn't in his hands (what the body shows).
enum class Stow : uint8_t { Pocket, Belt, Back, Bag };

// What it runs on.
enum class Power : uint8_t {
    None,
    Battery,    // drains while on/working; recharged at home or swapped (a spare costs money)
    Consumable, // each use takes one (zip ties, cut-off wheels, bait, jammer charges, film...)
    Fuel,       // the jerry can's petrol, the lighter's
    Air,        // the scuba tank
};

// Which shops stock it (gear/GearShops; nothing is sold everywhere).
enum class Shop : uint8_t { Hardware, Outdoors, Electronics, Pawn, Fence, Pharmacy, None };

// The weapon wheel groups equipment by this (HUD thread's ITEMS tab, teal names).
enum class Category : uint8_t { Optics, Light, Bag, Audio, Tool, Disguise, Search, Entry, Electronics, Outdoors, Medical, Climb };
const char* categoryName(Category c);

struct GearInfo {
    GearId id;
    const char* key;      // save file / dev menu / flags ("snapgun")
    const char* name;     // "Snap gun"
    const char* brand;    // "Klikmaster SG-7"
    const char* blurb;    // one line on the wheel
    Category category;
    Carry carry;
    Stow stow;
    Power power;
    Shop shop;
    int price;            // dollars (real street price, rounded)
    float weightKg;
    float volumeL;        // room it takes in the duffel
    bool crimeTool;       // seen in use = a crime; on you when searched = a charge (possession of burglary tools)
    float noiseMetres;    // how far people hear it working (0 = silent)
    float runtimeSeconds; // Battery: on/working time from full; Air: seconds of air
    int startCount;       // Consumable: how many come with it (and a refill pack adds)
    const char* unit;     // Consumable: what one is ("wheel", "tie", "charge")
    const char* node;     // gear_kit.gltf node (Blender: tools/blender/make_gear_kit.py)
    int icon;             // stable wheel icon index (== int(id))
};

const GearInfo& gearInfo(GearId id);
// By key ("snapgun"); Count if there's none.
GearId gearByKey(const std::string& key);

// Masks: worn over the face. Each changes how Teo is described and how people react.
enum class MaskKind : uint8_t { Balaclava, Hockey, Bandana, Clown, Count };
constexpr int kMaskCount = int(MaskKind::Count);
struct MaskInfo {
    MaskKind kind;
    const char* key;
    const char* name;         // "black ski mask"
    const char* description;  // the suspect description's words ("a black ski mask")
    const char* node;         // gear_kit.gltf
    int price;
    float hidesFace;          // 0..1: how much of the face it hides (a bandana leaves the eyes and hair)
    float alarming;           // 0..1: how much it scares people who see it in the street
};
const MaskInfo& maskInfo(MaskKind k);

} // namespace sandbox::gear
