#pragma once
// Everything the body system sells or uses: food, drinks, smokes, drugs,
// medicine, and services (a gym session, therapy, a haircut...). Pure data:
// the shops (BodyShops) put prices on the counter, Body::use() applies it.
//
// Every brand is a playful parody, like the rest of Kaskaw.

#include <cstdint>

namespace sandbox::body {

enum class Substance : int { Nicotine, Alcohol, Rush, Haze, Painkillers, Count };
constexpr int kSubstanceCount = int(Substance::Count);
const char* substanceName(Substance s);   // "nicotine", "alcohol", "Rush"...
const char* cravingLine(Substance s);     // "You'd kill for a cigarette."

enum class ItemKind {
    Food,     // eaten on the spot
    Drink,    // coffee, energy drinks, beer at the bar (on the spot)
    Pocket,   // kept in your pocket and used later (U): smokes, pills, bandages, patches, drugs
    Service,  // done there and then: workouts, therapy, haircuts, treatment
};

enum class ItemId : int {
    // Street food and shop snacks
    ItalianBeef, BeefCombo, PolishSausage, CheeseFries,           // Portly's
    ShadyDog, ChiliCheeseFries, MysteryGyro,                      // Shady Dog cart
    Hoagie, Donut, CandyBar, ChipsBag, Banana, Coffee, EnergyDrink, // 7-Elevated
    ProteinShake, Salad,                                           // gym bar
    // Drinks with a kick
    Beer, Whiskey, Malice,
    // Pocket items
    Cigarettes, NicotinePatch, ColdMedicine, Painkillers, Bandage, Rush, Haze, Vial9,
    // Services
    Workout, Meeting, Therapy, Rehab, CatCafe, Jukebox, Haircut, BeardTrim, Shave, Tattoo,
    HospitalCare, AlleyPatchUp,
    TattooRemoval, // option = the BodySpot it comes off
    // The city's street vendors (city/StreetVendors.cpp): carts, coolers and the ice cream truck
    Paleta, Elote, Esquites, Tamales, ChampurradoCup, ChicagoDog, IceCreamBar, SnoCone, StreetWiser,
    // Looks and body (LB1): a shower (home, the gym, a motel) and surgery on an old break
    Shower, Surgery,
    // Piercings and jewelry (LB4): option = body::jewelOption(piece, metal) (body/Jewels.h)
    Piercing, Jewel, TakeOff,
    // Barbers (LB2): hair colour, option = index into body::hairDyeTable() (0 = back to his own)
    HairDye,
    Count
};
constexpr int kItemCount = int(ItemId::Count);

struct ItemInfo {
    ItemId id;
    const char* name;
    int price;            // dollars (0: free)
    ItemKind kind;
    float kcal;           // food energy
    float healthCore;     // added to the cores (0..100 scale)
    float staminaCore;
    float focusCore;
    Substance substance;  // what it carries (dose 0: nothing)
    float dose;
    float poisonChance;   // chance of food poisoning (shady street food)
    float stress;         // added to stress right away (negative calms you down)
    int pocketCount;      // pocket items: how many you get (a pack of 20, a box of 8 patches...)
    const char* line;     // what the HUD says when you have it
};

const ItemInfo& itemInfo(ItemId id);

} // namespace sandbox::body
