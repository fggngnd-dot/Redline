#include "gear/Gear.h"

namespace sandbox::gear {

const char* categoryName(Category c)
{
    switch (c) {
    case Category::Optics: return "Optics";
    case Category::Light: return "Light";
    case Category::Bag: return "Bag";
    case Category::Audio: return "Audio";
    case Category::Tool: return "Tool";
    case Category::Disguise: return "Disguise";
    case Category::Search: return "Search";
    case Category::Entry: return "Entry";
    case Category::Electronics: return "Electronics";
    case Category::Outdoors: return "Outdoors";
    case Category::Medical: return "Medical";
    case Category::Climb: return "Climb";
    }
    return "Gear";
}

namespace {

using C = Category;
using H = Carry;
using S = Stow;
using W = Power;
using B = Shop;

// Real-world numbers: weights and runtimes from the real class of tool, street prices rounded.
// Noise: how far a person notices it working in a quiet street (a cut-off wheel on steel is
// over 100 dB at the tool; the snap gun is a sharp click like a stapler).
const std::array<GearInfo, kGearCount> kGear = {{
    {GearId::Binoculars, "binoculars", "Binoculars", "Hawkeye 10x42 LRF",
     "10x zoom with a laser rangefinder. Tag people and cars to keep track of them.", C::Optics, H::Hand, S::Belt,
     W::Battery, B::Outdoors, 329, 0.75f, 1.5f, false, 0.0f, 72000.0f, 0, nullptr, "binoculars", 0},
    {GearId::Flashlight, "flashlight", "Flashlight", "Lumenator 1200",
     "1,200 lumens, 200 m throw. Click for on/off, double-click to strobe someone's eyes.", C::Light, H::Hand, S::Belt,
     W::Battery, B::Hardware, 79, 0.17f, 0.3f, false, 0.0f, 14400.0f, 0, nullptr, "flashlight", 1},
    {GearId::Duffel, "duffel", "Duffel bag", "Haulmark 90 L",
     "Carries loot and the big tools. Heavy when full, and people remember a man with a black bag.", C::Bag, H::Worn,
     S::Back, W::None, B::Outdoors, 59, 1.4f, 0.0f, false, 0.0f, 0.0f, 0, nullptr, "duffel", 2},
    {GearId::Headphones, "headphones", "Headphones", "Boze QuietRiot",
     "Noise cancelling: the city goes quiet and the music plays. So do sirens behind you.", C::Audio, H::Worn, S::Bag,
     W::Battery, B::Electronics, 349, 0.25f, 1.5f, false, 0.0f, 108000.0f, 0, nullptr, "headphones", 3},
    {GearId::PryBar, "prybar", "Pry bar", "Standoff 36\" wrecking bar",
     "Pries doors, windows, crates and drop safes. Loud, quick, leaves marks. Hits hard.", C::Tool, H::Hand, S::Back,
     W::None, B::Hardware, 39, 2.4f, 2.0f, true, 25.0f, 0.0f, 0, nullptr, "prybar", 4},
    {GearId::Mask, "mask", "Mask", "Assorted",
     "Hides your face from witnesses and cameras. Scares people in daylight.", C::Disguise, H::Worn, S::Pocket,
     W::None, B::Pawn, 25, 0.1f, 0.3f, false, 0.0f, 0.0f, 0, nullptr, "mask_balaclava", 5},
    {GearId::MetalDetector, "metaldetector", "Metal detector", "Garrot DeepDiver",
     "Sweep it over sand, grass or the lake bed. Tones rise as you close in. Dig.", C::Search, H::Hand, S::Back,
     W::Battery, B::Outdoors, 899, 1.9f, 6.0f, false, 8.0f, 90000.0f, 0, nullptr, "metaldetector", 6},
    {GearId::SlimJim, "slimjim", "Slim jim", "Lockout Larry's",
     "Slides down the window to the lock rods. Opens older cars (before 2000) in seconds.", C::Entry, H::Hand, S::Belt,
     W::None, B::Pawn, 35, 0.2f, 0.3f, true, 2.0f, 0.0f, 0, nullptr, "slimjim", 7},
    {GearId::SnapGun, "snapgun", "Snap gun", "Klikmaster SG-7",
     "Snaps every pin at once. Opens pin-tumbler doors and padlocks silently. Not high-security.", C::Entry, H::Hand,
     S::Pocket, W::None, B::Fence, 129, 0.25f, 0.3f, true, 6.0f, 0.0f, 0, nullptr, "snapgun", 8},
    {GearId::CutOffTool, "cutoff", "Cut-off tool", "Milwaukeen Fuelish 3\"",
     "20,000 rpm abrasive wheel. Through padlocks, chains and container lock bars. Very loud.", C::Entry, H::Hand,
     S::Bag, W::Battery, B::Hardware, 199, 1.1f, 2.5f, false, 60.0f, 240.0f, 5, "wheel", "cutoff", 9},
    {GearId::KeyCloner, "keycloner", "Key cloner", "Kopykat Pro",
     "Reads an exotic car's key fob from a few metres. The car is yours to open and start, silently.", C::Entry,
     H::Hand, S::Pocket, W::Battery, B::Fence, 2500, 0.3f, 0.4f, true, 0.0f, 28800.0f, 0, nullptr, "keycloner", 10},
    {GearId::DyePackJammer, "jammer", "Dye pack jammer", "Inkognito DP-3",
     "Switch it on before you leave the bank: the dye packs in the cash stay dead.", C::Electronics, H::Switch,
     S::Bag, W::Consumable, B::Fence, 1200, 0.4f, 0.5f, true, 0.0f, 0.0f, 3, "charge", "jammer", 11},
    {GearId::Camera, "camera", "Camera", "Canin EOZ R",
     "A real camera: 24-105 mm zoom. Scouting, evidence, wildlife. Photos go to your phone.", C::Optics, H::Hand,
     S::Bag, W::Battery, B::Electronics, 1799, 1.2f, 2.0f, false, 3.0f, 10800.0f, 0, nullptr, "camera", 12},
    {GearId::FishingRod, "fishingrod", "Fishing rod", "Shakesfear Ugly Stik",
     "Cast, wait for the bite, play the fish without snapping the line.", C::Outdoors, H::Hand, S::Back,
     W::Consumable, B::Outdoors, 89, 0.6f, 3.0f, false, 0.0f, 0.0f, 20, "bait", "fishingrod", 13},
    {GearId::LockPicks, "lockpicks", "Lock pick set", "Pickpocket Pro 12-piece",
     "Slow and silent. Works where the snap gun is too rough.", C::Entry, H::Hand, S::Pocket, W::None, B::Pawn, 45,
     0.1f, 0.2f, true, 0.0f, 0.0f, 0, nullptr, "lockpicks", 14},
    {GearId::ThermalDrill, "thermaldrill", "Thermal drill", "Sizzler TX-9",
     "Mounts on a safe and drills the lock in a minute or two. Hot, bright, loud.", C::Entry, H::Hand, S::Bag,
     W::Consumable, B::Fence, 3800, 9.0f, 12.0f, true, 45.0f, 0.0f, 3, "bit", "thermaldrill", 15},
    {GearId::GlassCutter, "glasscutter", "Glass cutter", "Clear Exit",
     "Cuts a hand-size hole in a window or a display case. No shatter, no glass alarm.", C::Entry, H::Hand,
     S::Pocket, W::None, B::Hardware, 19, 0.15f, 0.3f, false, 1.0f, 0.0f, 0, nullptr, "glasscutter", 16},
    {GearId::ZipTies, "zipties", "Zip ties", "Grip-Lok 14\"",
     "Tie up a hostage or a guard.", C::Tool, H::Hand, S::Pocket, W::Consumable, B::Hardware, 12, 0.1f, 0.2f, false,
     1.0f, 0.0f, 20, "tie", "zipties", 17},
    {GearId::NightVision, "nightvision", "Night vision", "Owlsight G2",
     "See in the dark in green. Bright lights blind it.", C::Optics, H::Worn, S::Bag, W::Battery, B::Fence, 3200,
     0.6f, 2.0f, false, 0.0f, 144000.0f, 0, nullptr, "nightvision", 18},
    {GearId::Scanner, "scanner", "Police scanner", "Uniblab ScanCat",
     "Listen to police dispatch. Hear them coming before they do.", C::Electronics, H::Switch, S::Pocket, W::Battery,
     B::Electronics, 399, 0.3f, 0.4f, false, 0.0f, 43200.0f, 0, nullptr, "scanner", 19},
    {GearId::Drone, "drone", "Mini drone", "DJ-Eye Mini",
     "Fly it up to 300 m out. Scout and tag from the sky. People hear the buzz.", C::Electronics, H::Hand, S::Bag,
     W::Battery, B::Electronics, 799, 0.25f, 2.0f, false, 35.0f, 1800.0f, 0, nullptr, "drone", 20},
    {GearId::GpsTracker, "gpstracker", "GPS tracker", "TagAlong",
     "Stick it under a car or a cash truck and follow it on the map.", C::Electronics, H::Hand, S::Pocket,
     W::Consumable, B::Electronics, 49, 0.1f, 0.1f, false, 0.0f, 0.0f, 2, "tracker", "gpstracker", 21},
    {GearId::Laptop, "laptop", "Hacking laptop", "Roughbook R-31",
     "Loop cameras, open card-reader doors, wipe an ATM's logs.", C::Electronics, H::Hand, S::Bag, W::Battery,
     B::Fence, 1900, 2.6f, 4.0f, true, 0.0f, 28800.0f, 0, nullptr, "laptop", 22},
    {GearId::Grapple, "grapple", "Grappling hook", "Scale-Up",
     "Throw it onto a low roof or over a fence and climb.", C::Climb, H::Hand, S::Bag, W::None, B::Outdoors, 149, 2.8f,
     6.0f, false, 10.0f, 0.0f, 0, nullptr, "grapple", 23},
    {GearId::FirstAid, "firstaid", "First aid kit", "Patch-Up",
     "Stops bleeding and patches wounds in a few seconds.", C::Medical, H::Hand, S::Bag, W::Consumable, B::Pharmacy, 35,
     0.6f, 2.0f, false, 0.0f, 0.0f, 6, "dressing", "firstaid", 24},
    {GearId::JerryCan, "jerrycan", "Jerry can", "Gaspard 20 L",
     "Fill a car, pour a fuel trail, start a fire.", C::Tool, H::Hand, S::Bag, W::Fuel, B::Hardware, 45, 3.5f, 22.0f,
     false, 0.0f, 0.0f, 20, "litre", "jerrycan", 25},
    {GearId::Lighter, "lighter", "Lighter", "Zappo",
     "Lights fuel, a fuse, a cigarette, or the dark.", C::Tool, H::Hand, S::Pocket, W::Fuel, B::Hardware, 25, 0.06f,
     0.05f, false, 0.0f, 0.0f, 0, nullptr, "lighter", 26},
    {GearId::BoltCutters, "boltcutters", "Bolt cutters", "Snapjaw 24\"",
     "The quiet way through a chain or a small padlock. Slower and harder than the cut-off tool.", C::Entry, H::Hand,
     S::Back, W::None, B::Hardware, 49, 2.5f, 3.0f, false, 5.0f, 0.0f, 0, nullptr, "boltcutters", 27},
    {GearId::Scuba, "scuba", "Scuba set", "AquaLunge",
     "Tank, mask and fins: about 45 minutes under water. The metal detector works down there.", C::Outdoors, H::Worn,
     S::Back, W::Air, B::Outdoors, 1500, 18.0f, 0.0f, false, 0.0f, 2700.0f, 0, nullptr, "scuba", 28},
}};

const std::array<MaskInfo, kMaskCount> kMasks = {{
    {MaskKind::Balaclava, "balaclava", "Black ski mask", "a black ski mask", "mask_balaclava", 25, 0.95f, 0.9f},
    {MaskKind::Hockey, "hockey", "Hockey mask", "a white hockey mask", "mask_hockey", 40, 1.0f, 1.0f},
    {MaskKind::Bandana, "bandana", "Red bandana", "a red bandana over the face", "mask_bandana", 8, 0.55f, 0.45f},
    {MaskKind::Clown, "clown", "Clown mask", "a rubber clown mask", "mask_clown", 45, 1.0f, 0.8f},
}};

} // namespace

const GearInfo& gearInfo(GearId id)
{
    const int i = int(id);
    return kGear[size_t(i >= 0 && i < kGearCount ? i : 0)];
}

GearId gearByKey(const std::string& key)
{
    for (const GearInfo& g : kGear)
        if (key == g.key)
            return g.id;
    return GearId::Count;
}

const MaskInfo& maskInfo(MaskKind k)
{
    const int i = int(k);
    return kMasks[size_t(i >= 0 && i < kMaskCount ? i : 0)];
}

} // namespace sandbox::gear
