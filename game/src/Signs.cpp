#include "Signs.h"
#include "SignFont.h"
#include "buildings/Collection.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <redline/Log.h>
#include <vector>

namespace sandbox {

namespace {

struct Brand {
    const char* name;
    SignKind kind;
    uint32_t bg, fg; // 0xRRGGBB, sRGB
    Face face; // used only when SignFont.h picks no single sign font
    uint32_t stripe = 0; // optional coloured band along the bottom
    int from = 0, until = 0; // a past year's shop: hangs in years [from, until) only (0: today's streets)
};

// Parodies only: the names and colours nod at the real brands, the
// lettering is plain type (no real logos).
const Brand kBrands[] = {
    // Corner stores, pharmacies, groceries.
    {"7-Elevated", SignKind::Store, 0xFFFFFF, 0x0E7A3E, Face::Wide, 0xF26B21},
    {"Circle Kay-O", SignKind::Store, 0xD8202A, 0xFFFFFF, Face::Bold},
    {"Wallgreed", SignKind::Store, 0xFFFFFF, 0xD41F2B, Face::Script},
    {"CVSad", SignKind::Store, 0xFFFFFF, 0xCC0A1E, Face::Wide},
    {"Jewel-Oh-No", SignKind::Store, 0xE31B23, 0xFFFFFF, Face::Script},
    {"Traitor Joe's", SignKind::Store, 0xFAF3E3, 0xB0151E, Face::Serif},
    {"Dollar Depot", SignKind::Store, 0xFFD500, 0x111111, Face::Bold},
    {"Whole Paycheck", SignKind::Store, 0x0B4D2C, 0xF2F2E6, Face::Serif},
    // Food.
    {"Drunkin' Donuts", SignKind::Food, 0xFFFFFF, 0xF0198C, Face::Wide, 0xFF6A13},
    {"Portly's Italian Beef", SignKind::Food, 0x1D3E8A, 0xFFE14D, Face::Bold},
    {"McDongle's", SignKind::Food, 0xDA291C, 0xFFC72C, Face::Bold},
    {"Subwait", SignKind::Food, 0x00843D, 0xFFD200, Face::Wide},
    {"Taco Hell", SignKind::Food, 0x5B2A86, 0xFFFFFF, Face::Bold},
    {"Fourbucks Coffee", SignKind::Food, 0x00573D, 0xFFFFFF, Face::Serif},
    {"Garrote Popcorn", SignKind::Food, 0x1A1A1A, 0xF5C542, Face::Serif},
    {"Harlan's Chicken Shack", SignKind::Food, 0xF6E7C8, 0x9E1B1B, Face::Script},
    {"Lou Malnutrition's", SignKind::Food, 0x111111, 0xF4F1E8, Face::Script},
    {"Giordon't's", SignKind::Food, 0x0F6E35, 0xFFFFFF, Face::Script},
    {"Jimmy Cons", SignKind::Food, 0xFFFFFF, 0xD2112C, Face::Wide},
    {"KFSee", SignKind::Food, 0xA3080C, 0xFFFFFF, Face::Bold},
    // Clothes and jewels.
    {"Sneaker Vault", SignKind::Clothing, 0x111111, 0xFFFFFF, Face::Wide, 0xD9D9D9},
    {"Statehouse Department Store", SignKind::Clothing, 0x0D3B2E, 0xE9E4D4, Face::Serif},
    {"Halstead & Crane", SignKind::Clothing, 0x111111, 0xFFFFFF, Face::Serif},
    {"Maison Lavelle", SignKind::Clothing, 0x3A2A1C, 0xE8D7A9, Face::Serif},
    {"Thornfield & Co.", SignKind::Clothing, 0x81D8D0, 0x1D1D1D, Face::Serif},
    {"Harlow & Wynn", SignKind::Clothing, 0x101010, 0xD9C27E, Face::Serif},
    {"Vance", SignKind::Clothing, 0x006039, 0xD4B66A, Face::Serif},
    // Everything else on a busy street.
    {"Union Lake Bank", SignKind::Street, 0x117ACA, 0xFFFFFF, Face::Wide},
    {"Lakefront National Bank", SignKind::Street, 0x012169, 0xFFFFFF, Face::Bold, 0xE31837},
    {"Westbrook Savings", SignKind::Street, 0xD71E28, 0xFFCD41, Face::Serif},
    {"QuickCash Loans", SignKind::Street, 0x1F6E2E, 0xFFFFFF, Face::Bold},
    {"Payday Advance Center", SignKind::Street, 0x0B3C7D, 0xFFFFFF, Face::Bold, 0xC8102E},
    {"TechWorld", SignKind::Street, 0x0046BE, 0xFFE000, Face::Bold},
    {"Orbit Store", SignKind::Street, 0xF5F5F7, 0x1D1D1F, Face::Tall},
    {"Auto Parts Depot", SignKind::Street, 0xF26722, 0xFFFFFF, Face::Bold},
    {"Kush & Barrel", SignKind::Street, 0xFFFFFF, 0x111111, Face::Tall},
    {"Binge's", SignKind::Street, 0xE21836, 0xFFFFFF, Face::Script},
    {"Ring Cinema", SignKind::Street, 0x111111, 0xE7222E, Face::Wide},
    {"Second Floor Comedy", SignKind::Street, 0x1A1A1A, 0xF2C230, Face::Serif},
    {"Mainstreet Superstore", SignKind::Street, 0xFFFFFF, 0xCC0000, Face::Wide},
    {"Home Supply Depot", SignKind::Street, 0xF96302, 0xFFFFFF, Face::Bold},
    {"Cragmore Storage", SignKind::Street, 0xF26522, 0xFFFFFF, Face::Bold},
    {"Redline Customs", SignKind::Street, 0x111111, 0xE0201B, Face::Wide},
    // Landmarks and the El.
    {"SHY TOWN POLICE", SignKind::Landmark, 0x0D2240, 0xFFFFFF, Face::Tall},
    {"1st DISTRICT", SignKind::Landmark, 0x0D2240, 0xE8E3D3, Face::Serif},
    {"911 COMMUNICATIONS", SignKind::Landmark, 0x15181C, 0x7FD0FF, Face::Wide},
    {"NAVEL PIER", SignKind::Landmark, 0x0E2D5C, 0xFFFFFF, Face::Tall},
    {"LAKEVIEW FIELD", SignKind::Landmark, 0xB01E23, 0xFFFFFF, Face::Tall},
    {"HOME OF THE SHY TOWN IVIES", SignKind::Landmark, 0xB01E23, 0xFFFFFF, Face::Tall},
    {"SHY TOWN MUSEUM OF NATURAL HISTORY", SignKind::Landmark, 0xE9E4D8, 0x2B2B2B, Face::Serif},
    {"LAKEFRONT AQUARIUM", SignKind::Landmark, 0xE9E4D8, 0x1F4E79, Face::Serif},
    {"SHY TOWN PLANETARIUM", SignKind::Landmark, 0x1B1B2F, 0xE8D49A, Face::Serif},
    {"SHY TOWN CENTRAL LIBRARY", SignKind::Landmark, 0x5A1E14, 0xF2E6D0, Face::Serif},
    {"LAKEFRONT STADIUM", SignKind::Landmark, 0x0B162A, 0xFFFFFF, Face::Tall, 0xC83803},
    {"CLOCKTOWER", SignKind::Landmark, 0xF4F1EA, 0x1E2A4A, Face::Serif},
    {"HERALD TOWER", SignKind::Landmark, 0xD8CFC0, 0x2B2B2B, Face::Serif},
    {"Shy Town Transit Authority", SignKind::Landmark, 0x1B4C8C, 0xFFFFFF, Face::Wide},
    {"THE PIER WHEEL", SignKind::Landmark, 0x0E2D5C, 0xF6D04D, Face::Tall},
    {"KASKAW POINT NUCLEAR GENERATING STATION", SignKind::Landmark, 0xF2F2EE, 0x1D3557, Face::Wide, 0xC8102E},
    {"Lakeshore Electric", SignKind::Landmark, 0x1D3557, 0xFFFFFF, Face::Bold},
    {"PROTECTED AREA - AUTHORIZED PERSONNEL ONLY", SignKind::Landmark, 0xF4F1E8, 0xB00020, Face::Tall},
    {"LEAD FOOT RACEWAY", SignKind::Landmark, 0x121212, 0xF4C20D, Face::Wide, 0xE0201B},
    {"GRINDHOUSE", SignKind::Landmark, 0x0E0E10, 0xFF3EA5, Face::Tall, 0x2EE6D6},
    {"WHEEL BITE", SignKind::Landmark, 0xF2C21B, 0x111111, Face::Bold, 0xE0201B},
    // Sentinel Tower (buildings/WheeliesTower.cpp).
    {"SENTINEL TOWER", SignKind::Landmark, 0x16181C, 0xFFFFFF, Face::Wide, 0xC8102E},
    {"SKYDECK SHY TOWN", SignKind::Landmark, 0x16181C, 0xF2F2F2, Face::Tall, 0xC8102E},
    {"THE LEDGE", SignKind::Landmark, 0x111111, 0xFFFFFF, Face::Wide},
    {"SKY LOBBY 33", SignKind::Landmark, 0x2A2C30, 0xE9E6DF, Face::Tall},
    {"SKY LOBBY 66", SignKind::Landmark, 0x2A2C30, 0xE9E6DF, Face::Tall},
    {"BRINKLEY & VANE LLP", SignKind::Landmark, 0x1E2530, 0xD9C58A, Face::Serif},
    {"TRIPLE WITCHING TRADING", SignKind::Landmark, 0x0D1B2A, 0x5FD3F3, Face::Wide},
    {"THE SKY ROOM", SignKind::Landmark, 0x1A1410, 0xE7C77B, Face::Script},
    {"THE GREAT FIRE", SignKind::Landmark, 0x2B1A12, 0xF0C27A, Face::Serif},
    {"BLUES ON THE SOUTH SIDE", SignKind::Landmark, 0x0F2240, 0xE8E3D3, Face::Script},
    {"THE RIVER RUNS BACKWARD", SignKind::Landmark, 0x061A2A, 0xBFE8F2, Face::Serif},
    {"THE LATE SHIFT", SignKind::Landmark, 0x14080A, 0xF2D37A, Face::Script},
    {"SKYDECK LOUNGE", SignKind::Landmark, 0x0B0B0C, 0xE8D49A, Face::Wide},
    // The shut schools and the scrapyards (schools/ShutSchools.cpp), painted, not lit, and faded
    // where they hang (the vertex colour dims them).
    {"STEINHAUS HIGH SCHOOL", SignKind::Landmark, 0xD9D2C2, 0x3A352E, Face::Serif},
    {"RAVENWOOD TECH HIGH SCHOOL", SignKind::Landmark, 0xD9D2C2, 0x3A352E, Face::Serif},
    {"AG SCIENCE HIGH SCHOOL", SignKind::Landmark, 0xD9D2C2, 0x3A352E, Face::Serif},
    {"SHY TOWN CHILDREN'S MUSEUM", SignKind::Landmark, 0xE6E0D2, 0x2F5D7C, Face::Bold},
    {"ERECTED 1926", SignKind::Landmark, 0xD9D2C2, 0x3A352E, Face::Serif},
    {"GYMNASIUM", SignKind::Landmark, 0xD9D2C2, 0x3A352E, Face::Serif},
    {"CLOSED", SignKind::Landmark, 0xF2F0EA, 0x1E1E1E, Face::Bold},
    {"NO TRESPASSING - CITY PROPERTY", SignKind::Landmark, 0xF2F0EA, 0xB0161B, Face::Tall},
    {"CITY OF SHY TOWN - NOTICE", SignKind::Landmark, 0xF2F0EA, 0x1D3557, Face::Wide},
    {"PLAY EQUIPMENT REMOVED BY CITY ORDER", SignKind::Landmark, 0xF2F0EA, 0x1E1E1E, Face::Tall},
    {"THIS LOT IS CLOSED - NO TRESPASSING", SignKind::Landmark, 0xF2F0EA, 0xB0161B, Face::Tall},
    {"PARKS AND SCHOOLS OFFICE", SignKind::Landmark, 0xF2F0EA, 0x1D3557, Face::Serif},
    {"SCHOOL BUS", SignKind::Landmark, 0xC99A1E, 0x111111, Face::Bold},
    {"BUSES ONLY", SignKind::Landmark, 0x2A2A2C, 0xE8E4D8, Face::Tall},
    {"CISNEY SALVAGE & CRUSHER", SignKind::Landmark, 0xE3DCC8, 0x7A1E12, Face::Bold},
    {"ASHBY SCRAP & METAL", SignKind::Landmark, 0xE3DCC8, 0x1D3557, Face::Bold},
    {"ARCHWAY PICK-N-PULL", SignKind::Landmark, 0xF2C21B, 0x111111, Face::Wide},
    {"STEEL HARBOR SCRAP & RECYCLING", SignKind::Landmark, 0xE3DCC8, 0x2B2B2B, Face::Tall},
    {"CALDER AUTO CRUSHER", SignKind::Landmark, 0xE3DCC8, 0x7A1E12, Face::Wide},
    {"THE TALLEST IN THE WORLD", SignKind::Landmark, 0x16181C, 0xFFFFFF, Face::Tall},
    {"BUILT HIGHER", SignKind::Landmark, 0x0B3B40, 0xF2F2F2, Face::Wide},
    // The Skydeck museum's case captions (buildings/SentinelBase.cpp): white on the green panels.
    {"NINE TUBES, ONE TOWER", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"TWIN COBS ON THE RIVER", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"BRACED AGAINST THE WIND", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"WHITE TERRA COTTA", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"THE LEDGER", SignKind::Landmark, 0x1B1714, 0xF4EFE6, Face::Serif}, // the tower's base: food hall, shops, offices
    // The Ledger's food hall kiosks (buildings/SentinelBase.cpp, by name). Landmark, not Food: they
    // hang only in the hall, never on the city's diners (which pick from the Food list).
    {"SUSHI-SHY", SignKind::Landmark, 0x111111, 0xF2F2F2, Face::Wide, 0xD7263D},
    {"THE BEEF STAND", SignKind::Landmark, 0x7A1E12, 0xF6E7C8, Face::Bold},
    {"LAKE EFFECT COFFEE", SignKind::Landmark, 0x1F3A4D, 0xEAF2F5, Face::Serif},
    {"DEEP DISH DYNASTY", SignKind::Landmark, 0x2A1A12, 0xF0B43C, Face::Script},
    {"TACO TERMINAL", SignKind::Landmark, 0x0F5E4E, 0xF7D046, Face::Bold},
    {"NOODLE DISTRICT", SignKind::Landmark, 0x141414, 0xE94F37, Face::Tall},
    {"PRAIRIE BAKERY", SignKind::Landmark, 0x2B2118, 0xF3E3C3, Face::Serif},
    {"RIVERSIDE RAMEN", SignKind::Landmark, 0x111111, 0xF2F2F2, Face::Tall, 0xD7263D},
    {"SOUTH SIDE SMOKEHOUSE", SignKind::Landmark, 0x2A1A12, 0xF0B43C, Face::Wide},
    {"LOOP DE LOOP DONUTS", SignKind::Landmark, 0xF4B6C2, 0x3A1F14, Face::Script},
    {"GREEN LINE GREENS", SignKind::Landmark, 0x0F5E3A, 0xEFF5E6, Face::Wide},
    {"SHY TOWN SLICE", SignKind::Landmark, 0x111111, 0xF2F2F2, Face::Bold, 0xD7263D},
    {"LAKESHORE POKE", SignKind::Landmark, 0x16324F, 0xF2F2F2, Face::Wide},
    {"FOOD HALL", SignKind::Landmark, 0x111111, 0xD7263D, Face::Tall}, // painted on the hall's mural wall
    // Marina Towers (buildings/MarinaPity.cpp).
    {"MARINA TOWERS", SignKind::Landmark, 0xF3EFE6, 0x2B2B2B, Face::Wide, 0xD9A400},
    {"THE COLLECTION", SignKind::Landmark, 0x111111, 0xE2B13C, Face::Serif},
    {"THE HUSK", SignKind::Landmark, 0x1A1712, 0xE2B13C, Face::Script},
    // The wild country.
    {"IRONBACK OUTDOOR WORLD", SignKind::Landmark, 0x2E3B1F, 0xF2E3B3, Face::Wide, 0xC8102E},
    {"IRONBACK STATE FOREST", SignKind::Landmark, 0x5B3A1E, 0xF3E7C9, Face::Serif},
    {"SASQUATCH CROSSING", SignKind::Landmark, 0xF5C400, 0x111111, Face::Bold},
    {"IRONBACK CONSOLIDATED - KEEP OUT", SignKind::Landmark, 0x8A1C12, 0xF4F1E8, Face::Tall},
    {"NO POACHING - KASKAW DEPT OF NATURAL RESOURCES", SignKind::Landmark, 0xF4F1E8, 0x0E5C2E, Face::Tall},
    // The body's places (body/BodyShops.cpp): food, drink, fitness, grooming, care.
    {"SHADY DOG", SignKind::Landmark, 0xF6C21A, 0xB3121B, Face::Bold},
    {"The Dry Heave Tavern", SignKind::Landmark, 0x14281C, 0xF3D98B, Face::Script, 0x8C1C13},
    {"IRON LUNG GYM", SignKind::Landmark, 0x111111, 0xE8E8E8, Face::Wide, 0xD62828},
    {"INK & CLIPPERS", SignKind::Landmark, 0x1A1A1A, 0xE9C46A, Face::Serif, 0xC1121F},
    {"SECOND WIND COMMUNITY CLINIC", SignKind::Landmark, 0xF4F7F5, 0x1D6FA3, Face::Wide, 0x2A9D8F},
    {"Purr-gatory Cat Cafe", SignKind::Landmark, 0xFBE3E8, 0x5B2A86, Face::Script},
    // Springfield's square (springfield/Square.cpp): its own stores, long closed, and parodies of the chains.
    {"HEERS", SignKind::Landmark, 0xA5191D, 0xFFFFFF, Face::Wide},
    {"BAKER BLOCK", SignKind::Landmark, 0x241A12, 0xD9C58A, Face::Serif},
    {"LANDERS BUILDING", SignKind::Landmark, 0x1A1A17, 0xE2C27A, Face::Serif},
    {"HOLLAND BUILDING", SignKind::Landmark, 0x1A1714, 0xEADFC4, Face::Serif},
    {"NATHAN CLOTHING CO.", SignKind::Landmark, 0x1F3324, 0xF0E4C0, Face::Serif},
    {"BARTHOLOMEW'S", SignKind::Landmark, 0x1F3324, 0xF0E4C0, Face::Script},
    {"STATE SAVINGS & TRUST", SignKind::Landmark, 0x1A2033, 0xE2C27A, Face::Serif},
    {"QUEEN CITY BANK", SignKind::Landmark, 0x26231E, 0xE2C27A, Face::Serif},
    {"ELECTRIC THEATER", SignKind::Landmark, 0xF1EAD2, 0x8E1B18, Face::Wide},
    {"REPS DRY GOODS CO.", SignKind::Landmark, 0x1A1A1F, 0xF2EAD6, Face::Serif},
    {"J. C. PENNILESS", SignKind::Landmark, 0x15151A, 0xF4C84A, Face::Bold},
    {"DIXIE FROCK SHOP", SignKind::Landmark, 0x661A33, 0xF7E7EA, Face::Script},
    {"WEAVER SHOE CO.", SignKind::Landmark, 0x1A294D, 0xF4F1E8, Face::Bold},
    {"PARKING BY THE HOUR", SignKind::Landmark, 0xF2C230, 0x141414, Face::Wide}, // where a landmark was (springfield/Square.cpp)
    {"FREE RED OAK SEEDLINGS", SignKind::Landmark, 0xE8DFC4, 0x1E3A22, Face::Serif}, // on the state nursery's crate (timetravel/TownDeeds.cpp)
    {"TREAD-OVER BOOT SHOP", SignKind::Landmark, 0x14291A, 0xE9D9A6, Face::Serif},
    {"LEVI-WOLFE CLOTHING", SignKind::Landmark, 0x1F1A14, 0xEADFC4, Face::Serif},
    {"J. J. NEWBURIED CO.", SignKind::Landmark, 0x9C1512, 0xF8D25A, Face::Bold},
    {"F. W. WOOLYWORTH CO.", SignKind::Landmark, 0xA31612, 0xF6CF5B, Face::Wide},
    {"NOTIONAL SHIRT SHOPS", SignKind::Landmark, 0x1A336B, 0xFFFFFF, Face::Wide},
    {"NO QUESTIONS ASKED", SignKind::Landmark, 0x2B2B2B, 0xC9C2B0, Face::Tall},

    // Shy Town in the 1920s (from 1885 to the 1950s, the time car): independent shops under
    // painted boards and gilt lettering on black, the trade and the owner's
    // name (made-up people); chain stores were few. Food keeps its puns.
    {"Halloran's Drug Store", SignKind::Store, 0x111111, 0xD9B45A, Face::Serif, 0, 1885, 1960},
    {"KOWALCZYK GROCERY", SignKind::Store, 0x1F3A2A, 0xF0E6CC, Face::Tall, 0, 1885, 1960},
    {"Lindqvist Delicatessen", SignKind::Store, 0xEDE3C8, 0x5A1A14, Face::Script, 0, 1885, 1960},
    {"DOLAN & SONS HARDWARE", SignKind::Store, 0x5A1A14, 0xF0E6CC, Face::Wide, 0, 1885, 1960},
    {"5 AND 10 CENT STORE", SignKind::Store, 0x8C1C13, 0xE8C766, Face::Tall, 0, 1885, 1960},
    {"CIGARS - TOBACCO", SignKind::Store, 0x111111, 0xE8DCC0, Face::Tall, 0, 1885, 1960},
    {"Vitale Bros. Fruit", SignKind::Store, 0x2B4A2E, 0xF3E9CF, Face::Serif, 0, 1885, 1960},
    {"LUNCH ROOM", SignKind::Food, 0xF0E6CC, 0x111111, Face::Tall, 0x8C1C13, 1885, 1960},
    {"Papadakis Candies & Ice Cream", SignKind::Food, 0x2F1B12, 0xF3D9A4, Face::Script, 0, 1885, 1960},
    {"KELLY'S CHOP HOUSE", SignKind::Food, 0x111111, 0xD9B45A, Face::Wide, 0, 1885, 1960},
    {"SODA FOUNTAIN", SignKind::Food, 0xF2F2EA, 0x1C4E80, Face::Tall, 0x8C1C13, 1885, 1960},
    {"Moe's Oysters & Chowder", SignKind::Food, 0x16324F, 0xF0E6CC, Face::Serif, 0, 1885, 1960},
    {"Weiss Haberdashery", SignKind::Clothing, 0x111111, 0xD9B45A, Face::Script, 0, 1885, 1960},
    {"MILLINERY - HATS", SignKind::Clothing, 0x4A2B3A, 0xF0E6CC, Face::Wide, 0, 1885, 1960},
    {"Rosen Fine Furs", SignKind::Clothing, 0x1A1A1A, 0xEDE3C8, Face::Serif, 0, 1885, 1960},
    {"SHOES SHINED - REPAIRED", SignKind::Clothing, 0xF0E6CC, 0x3B2416, Face::Tall, 0, 1885, 1960},
    {"BARBER SHOP", SignKind::Street, 0xF2F2EA, 0x8C1C13, Face::Tall, 0x1C4E80, 1885, 1960},
    {"LOANS - PAWNBROKER", SignKind::Street, 0x111111, 0xD9B45A, Face::Tall, 0, 1885, 1960},
    {"TELEGRAPH OFFICE", SignKind::Street, 0xE8C766, 0x111111, Face::Wide, 0, 1885, 1960},
    {"BILLIARDS - BOWLING", SignKind::Street, 0x1F3A2A, 0xF0E6CC, Face::Wide, 0, 1885, 1960},
    {"ROOMS BY THE WEEK", SignKind::Street, 0xEDE3C8, 0x3B2416, Face::Tall, 0, 1885, 1960},
    {"Brannigan Savings Bank", SignKind::Street, 0x1E2530, 0xD9C58A, Face::Serif, 0, 1885, 1960},
    {"DANCING NIGHTLY", SignKind::Street, 0x1A1410, 0xE7C77B, Face::Tall, 0, 1885, 1960},
    {"GARAGE - GASOLINE - OIL", SignKind::Street, 0xF0E6CC, 0x8C1C13, Face::Tall, 0, 1885, 1960},
    {"Novak Undertaking Parlor", SignKind::Street, 0x111111, 0xBFBFBF, Face::Serif, 0, 1885, 1960},
    // Shy Town in the gaslight years (before 1885), October 1871: lettered boards, black on cream, signwriters' serifs.
    {"DRY GOODS", SignKind::Store, 0xEDE3C8, 0x111111, Face::Serif, 0, 1, 1885},
    {"GROCERIES & PROVISIONS", SignKind::Store, 0xEDE3C8, 0x111111, Face::Tall, 0, 1, 1885},
    {"HARDWARE & STOVES", SignKind::Store, 0x111111, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"O'Rourke - Druggist", SignKind::Store, 0xEDE3C8, 0x2B1A12, Face::Serif, 0, 1, 1885},
    {"OYSTER SALOON", SignKind::Food, 0x2B1A12, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"Bakery - Muller", SignKind::Food, 0xEDE3C8, 0x5A1A14, Face::Serif, 0, 1, 1885},
    {"LAGER BEER HALL", SignKind::Food, 0x1F3A2A, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"TAILOR", SignKind::Clothing, 0xEDE3C8, 0x111111, Face::Serif, 0, 1, 1885},
    {"BOOTS & SHOES", SignKind::Clothing, 0x111111, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"LIVERY & FEED STABLE", SignKind::Street, 0xEDE3C8, 0x5A1A14, Face::Tall, 0, 1, 1885},
    {"HARNESS MAKER", SignKind::Street, 0x111111, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"PHOTOGRAPH GALLERY", SignKind::Street, 0xEDE3C8, 0x111111, Face::Tall, 0, 1, 1885},
    {"SALOON", SignKind::Street, 0x5A1A14, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"LUMBER & SHINGLES", SignKind::Street, 0xEDE3C8, 0x2B1A12, Face::Tall, 0, 1, 1885},
    // More of the business blocks' trades, painted across the fronts and on the roof boards (Lake and Clark
    // Streets' stereographs, 1860s): wholesale houses, merchants' names, a dozen trades to a block.
    {"WHOLESALE DRY GOODS", SignKind::Store, 0x111111, 0xEDE3C8, Face::Wide, 0, 1, 1885},
    {"Hartigan & Co. Crockery", SignKind::Store, 0xEDE3C8, 0x16324F, Face::Serif, 0, 1, 1885},
    {"CARPETS & OIL CLOTHS", SignKind::Store, 0x5A1A14, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"Brandt Bros. Jewelers", SignKind::Store, 0x111111, 0xD9B45A, Face::Serif, 0, 1, 1885},
    {"BOOKS & STATIONERY", SignKind::Store, 0xEDE3C8, 0x111111, Face::Tall, 0, 1, 1885},
    {"Kessler Pianos & Organs", SignKind::Store, 0x1F3A2A, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"GUNS & SPORTING GOODS", SignKind::Store, 0xEDE3C8, 0x5A1A14, Face::Wide, 0, 1, 1885},
    {"Fenwick & Ames Wholesale Grocers", SignKind::Store, 0x111111, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"CHINA, GLASS & QUEENSWARE", SignKind::Store, 0xEDE3C8, 0x2B1A12, Face::Tall, 0, 1, 1885},
    {"TRUNKS & VALISES", SignKind::Store, 0x2B1A12, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"WALL PAPER & WINDOW SHADES", SignKind::Store, 0xEDE3C8, 0x1F3A2A, Face::Tall, 0, 1, 1885},
    {"COFFEE & SPICE MILLS", SignKind::Food, 0x5A1A14, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"Schaefer's Restaurant", SignKind::Food, 0xEDE3C8, 0x111111, Face::Serif, 0, 1, 1885},
    {"CONFECTIONERY", SignKind::Food, 0xEDE3C8, 0x5A1A14, Face::Serif, 0, 1, 1885},
    {"WINES & LIQUORS", SignKind::Food, 0x111111, 0xD9B45A, Face::Tall, 0, 1, 1885},
    {"HATS, CAPS & FURS", SignKind::Clothing, 0xEDE3C8, 0x111111, Face::Wide, 0, 1, 1885},
    {"Gallagher Clothier", SignKind::Clothing, 0x16324F, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"MILLINERY & STRAW GOODS", SignKind::Clothing, 0xEDE3C8, 0x5A1A14, Face::Tall, 0, 1, 1885},
    {"GENTS' FURNISHING GOODS", SignKind::Clothing, 0x111111, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"Lowe & Dunn Boots", SignKind::Clothing, 0xEDE3C8, 0x2B1A12, Face::Serif, 0, 1, 1885},
    {"COMMISSION MERCHANTS", SignKind::Street, 0xEDE3C8, 0x111111, Face::Wide, 0, 1, 1885},
    {"Thayer & Webb Bankers", SignKind::Street, 0x111111, 0xD9B45A, Face::Serif, 0, 1, 1885},
    {"FIRE & MARINE INSURANCE", SignKind::Street, 0xEDE3C8, 0x16324F, Face::Tall, 0, 1, 1885},
    {"STEAM PRINTING HOUSE", SignKind::Street, 0x111111, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"J. Doyle Attorney at Law", SignKind::Street, 0xEDE3C8, 0x111111, Face::Serif, 0, 1, 1885},
    {"BILLIARD HALL", SignKind::Street, 0x1F3A2A, 0xEDE3C8, Face::Wide, 0, 1, 1885},
    {"MARSH HOUSE HOTEL", SignKind::Street, 0xEDE3C8, 0x5A1A14, Face::Wide, 0, 1, 1885},
    {"DENTAL ROOMS", SignKind::Street, 0x111111, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    {"SEWING MACHINES", SignKind::Street, 0xEDE3C8, 0x2B1A12, Face::Tall, 0, 1, 1885},
    {"Pruitt Wagon Works", SignKind::Street, 0x5A1A14, 0xEDE3C8, Face::Serif, 0, 1, 1885},
    {"TELEGRAPH & EXPRESS", SignKind::Street, 0xEDE3C8, 0x111111, Face::Wide, 0, 1, 1885},
    {"REAL ESTATE & LOANS", SignKind::Street, 0x16324F, 0xEDE3C8, Face::Tall, 0, 1, 1885},
    // Marina Towers' big-vehicle garage (buildings/MarinaGarage.cpp).
    {"BIG VEHICLE GARAGE", SignKind::Landmark, 0x1B2733, 0xF2F0E6, Face::Wide},
    {"CLEARANCE 4.9 M", SignKind::Landmark, 0xF2C230, 0x141414, Face::Wide},
    {"BUSES TRUCKS RVS", SignKind::Landmark, 0x1B2733, 0xF2C230, Face::Wide},
    {"SCHOOL BUS", SignKind::Landmark, 0xF2B705, 0x141414, Face::Wide},
    {"WASH BAY", SignKind::Landmark, 0x1E4F7A, 0xF2F0E6, Face::Wide},
    {"TO THE TOWERS", SignKind::Landmark, 0x1F4A33, 0xF2F0E6, Face::Wide},
    {"WORKSHOP", SignKind::Landmark, 0x2A2A2A, 0xF2C230, Face::Wide},
    {"STAIRS", SignKind::Landmark, 0x1F4A33, 0xF2F0E6, Face::Wide},
    {"EXIT", SignKind::Landmark, 0x0E6B2E, 0xF2F0E6, Face::Wide},
};
constexpr int kFixedBrands = int(sizeof(kBrands) / sizeof(kBrands[0]));

std::vector<ShopBrand> g_shops; // a period's own (addShopBrands)

// The fixed brands, then the period's shops, then a plaque for every car in The Collection (buildings/Collection).
const std::vector<Brand>& allBrands()
{
    static const std::vector<Brand> all = [] {
        std::vector<Brand> v(kBrands, kBrands + kFixedBrands);
        for (const ShopBrand& b : g_shops)
            v.push_back({b.name, SignKind::Landmark, b.bg, b.fg, Face(b.face)});
        for (const buildings::OneOff& c : buildings::collection())
            v.push_back({c.plaque, SignKind::Landmark, 0x2A2118, 0xE2B13C, Face::Serif});
        // The clues at the cars' spots (a garage's board over its door, a yard's gate sign, a sign at a kerb),
        // each lettered once however many spots share it.
        std::vector<std::string> clues;
        for (const buildings::OneOff& c : buildings::collection()) {
            if (!c.clue || std::find(clues.begin(), clues.end(), c.clue) != clues.end())
                continue;
            clues.push_back(c.clue);
            using S = buildings::OneOff::Spot;
            if (c.spot == S::Garage)
                v.push_back({c.clue, SignKind::Landmark, 0x16324F, 0xEDE3C8, Face::Tall});
            else if (c.spot == S::Yard)
                v.push_back({c.clue, SignKind::Landmark, 0xEDE3C8, 0x7A1F14, Face::Wide});
            else
                v.push_back({c.clue, SignKind::Landmark, 0xF2F0E6, 0x1F4A33, Face::Wide});
        }
        return v;
    }();
    return all;
}
int brandCount() { return int(allBrands().size()); }

constexpr int kSheet = 2048;            // pixels per side of a sheet
constexpr int kCellW = 1024, kCellH = 128; // one sign: 8:1
constexpr int kPerSheet = (kSheet / kCellW) * (kSheet / kCellH); // 32

std::vector<SignRef> g_signs; // as allBrands(), once lettered
std::array<std::vector<int>, 5> g_byKind;

void fill(std::vector<uint8_t>& img, int x0, int y0, int x1, int y1, uint32_t rgb)
{
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            uint8_t* p = &img[(size_t(y) * kSheet + size_t(x)) * 4];
            p[0] = uint8_t(rgb >> 16);
            p[1] = uint8_t(rgb >> 8);
            p[2] = uint8_t(rgb);
            p[3] = 255;
        }
}

} // namespace

void addShopBrands(const std::vector<ShopBrand>& shops) { g_shops = shops; }

void registerSigns(redline::TextureLibrary& library)
{
    const int kBrandCount = brandCount();
    g_signs.assign(size_t(kBrandCount), SignRef{});
    FaceFonts fonts;
    if (loadFaces(fonts) > 0)
        redline::log::warn("Sign font missing: signs will be blank panels. Re-run CMake configure to download it.");

    const int sheets = (kBrandCount + kPerSheet - 1) / kPerSheet;
    for (int sheet = 0; sheet < sheets; ++sheet) {
        auto pixels = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(0));
        std::vector<uint8_t>& img = *pixels;
        fill(img, 0, 0, kSheet, kSheet, 0x202020);
        for (int slot = 0; slot < kPerSheet; ++slot) {
            const int index = sheet * kPerSheet + slot;
            if (index >= kBrandCount)
                break;
            const Brand& b = allBrands()[index];
            const int cx = (slot % (kSheet / kCellW)) * kCellW, cy = (slot / (kSheet / kCellW)) * kCellH;
            fill(img, cx, cy, cx + kCellW, cy + kCellH, b.bg);
            if (b.stripe)
                fill(img, cx, cy + kCellH - 16, cx + kCellW, cy + kCellH - 4, b.stripe);
            // A thin darker frame round the panel.
            const uint32_t edge = ((b.bg >> 1) & 0x7F7F7F);
            fill(img, cx, cy, cx + kCellW, cy + 4, edge);
            fill(img, cx, cy + kCellH - 4, cx + kCellW, cy + kCellH, edge);
            fill(img, cx, cy, cx + 4, cy + kCellH, edge);
            fill(img, cx + kCellW - 4, cy, cx + kCellW, cy + kCellH, edge);

            const redline::Font& font = fonts[size_t(b.face)];
            if (font.loaded()) {
                // As big as fits: 80% of the panel's height, 92% of its width.
                float px = kCellH * (!kOneSignFont && b.face == Face::Script ? 1.0f : 0.92f);
                const float maxW = kCellW * 0.9f;
                const float w = font.measure(b.name, px);
                if (w > maxW)
                    px *= maxW / w;
                const float tw = font.measure(b.name, px);
                const float asc = font.ascent(px), desc = font.descent(px);
                const float textH = asc + desc;
                const float baseline = float(cy) + (float(kCellH) - (b.stripe ? 14.0f : 0.0f) - textH) * 0.5f + asc;
                const uint8_t col[3] = {uint8_t(b.fg >> 16), uint8_t(b.fg >> 8), uint8_t(b.fg)};
                font.draw(img, kSheet, kSheet, b.name, float(cx) + (float(kCellW) - tw) * 0.5f, baseline, px, col);
            }
        }
        redline::TextureLayerDesc d;
        d.name = "signs_" + std::to_string(sheet);
        d.albedoPixels = pixels;
        d.pixelsWidth = d.pixelsHeight = kSheet;
        d.tileMetres = 1.0f; // uv is the position on the sheet
        d.flatRoughness = 0.35f;
        d.normalStrength = 0.0f;
        const int layer = library.add(d);
        for (int slot = 0; slot < kPerSheet; ++slot) {
            const int index = sheet * kPerSheet + slot;
            if (index >= kBrandCount)
                break;
            const int cx = (slot % (kSheet / kCellW)) * kCellW, cy = (slot / (kSheet / kCellW)) * kCellH;
            SignRef& r = g_signs[size_t(index)];
            r.layer = layer;
            const float inset = 3.0f;
            r.uv0 = {(float(cx) + inset) / kSheet, (float(cy) + inset) / kSheet};
            r.uv1 = {(float(cx + kCellW) - inset) / kSheet, (float(cy + kCellH) - inset) / kSheet};
            r.aspect = float(kCellW) / float(kCellH);
            r.name = allBrands()[index].name;
        }
    }
    for (auto& v : g_byKind)
        v.clear();
    for (int i = 0; i < kBrandCount; ++i)
        if (allBrands()[i].from == 0) // a past year's shops hang only in their years (signFor)
            g_byKind[size_t(allBrands()[i].kind)].push_back(i);
}

namespace {
// A past year's own brand for this kind of shop (an index into kBrands), or -1.
int periodBrand(SignKind kind, uint64_t seed, int year)
{
    if (year == 0)
        return -1;
    int n = 0;
    for (int i = 0; i < kFixedBrands; ++i)
        n += kBrands[i].kind == kind && kBrands[i].from != 0 && year >= kBrands[i].from && year < kBrands[i].until;
    if (n == 0)
        return -1;
    int pick = int(seed % uint64_t(n));
    for (int i = 0; i < kFixedBrands; ++i)
        if (kBrands[i].kind == kind && kBrands[i].from != 0 && year >= kBrands[i].from && year < kBrands[i].until && pick-- == 0)
            return i;
    return -1;
}
} // namespace

const SignRef& signFor(SignKind kind, uint64_t seed, int year)
{
    static const SignRef none;
    if (const int i = periodBrand(kind, seed, year); i >= 0) // a past year: its own shops
        return size_t(i) < g_signs.size() ? g_signs[size_t(i)] : none;
    const auto& list = g_byKind[size_t(kind)];
    if (list.empty())
        return none;
    return g_signs[size_t(list[size_t(seed % list.size())])];
}

const char* periodShopName(SignKind kind, uint64_t seed, int year)
{
    const int i = periodBrand(kind, seed, year);
    return i >= 0 ? kBrands[i].name : nullptr;
}

const SignRef* signNamed(const std::string& name)
{
    for (size_t i = 0; i < g_signs.size(); ++i)
        if (name == allBrands()[i].name)
            return g_signs[i].layer >= 0 ? &g_signs[i] : nullptr;
    return nullptr;
}

bool signColours(const SignRef& sign, glm::vec3& ground, glm::vec3& letters)
{
    if (g_signs.empty() || &sign < g_signs.data() || &sign >= g_signs.data() + g_signs.size())
        return false;
    const size_t i = size_t(&sign - g_signs.data());
    if (i >= allBrands().size())
        return false;
    const Brand& b = allBrands()[i];
    auto rgb = [](uint32_t c) { return glm::vec3(float((c >> 16) & 255), float((c >> 8) & 255), float(c & 255)) / 255.0f; };
    ground = rgb(b.bg);
    letters = rgb(b.fg);
    return true;
}

} // namespace sandbox
