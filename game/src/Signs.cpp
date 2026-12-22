#include "Signs.h"
#include "buildings/Collection.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <redline/Font.h>
#include <redline/Log.h>
#include <vector>

namespace sandbox {

namespace {

enum class Face { Bold, Wide, Script, Serif, Tall };

struct Brand {
    const char* name;
    SignKind kind;
    uint32_t bg, fg; // 0xRRGGBB, sRGB
    Face face;
    uint32_t stripe = 0; // optional coloured band along the bottom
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
    {"THE TALLEST IN THE WORLD", SignKind::Landmark, 0x16181C, 0xFFFFFF, Face::Tall},
    {"BUILT HIGHER", SignKind::Landmark, 0x0B3B40, 0xF2F2F2, Face::Wide},
    // The Skydeck museum's case captions (buildings/SentinelBase.cpp): white on the green panels.
    {"NINE TUBES, ONE TOWER", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"TWIN COBS ON THE RIVER", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"BRACED AGAINST THE WIND", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"WHITE TERRA COTTA", SignKind::Landmark, 0x0E4A3F, 0xF2F2F2, Face::Wide},
    {"THE LEDGER", SignKind::Landmark, 0x1B1714, 0xF4EFE6, Face::Serif}, // the tower's base: food hall, shops, offices
    // The Ledger's food hall kiosks (buildings/SentinelBase.cpp).
    {"SUSHI-SHY", SignKind::Food, 0x111111, 0xF2F2F2, Face::Wide, 0xD7263D},
    {"THE BEEF STAND", SignKind::Food, 0x7A1E12, 0xF6E7C8, Face::Bold},
    {"LAKE EFFECT COFFEE", SignKind::Food, 0x1F3A4D, 0xEAF2F5, Face::Serif},
    {"DEEP DISH DYNASTY", SignKind::Food, 0x2A1A12, 0xF0B43C, Face::Script},
    {"TACO TERMINAL", SignKind::Food, 0x0F5E4E, 0xF7D046, Face::Bold},
    {"NOODLE DISTRICT", SignKind::Food, 0x141414, 0xE94F37, Face::Tall},
    {"PRAIRIE BAKERY", SignKind::Food, 0x2B2118, 0xF3E3C3, Face::Serif},
    {"RIVERSIDE RAMEN", SignKind::Food, 0x111111, 0xF2F2F2, Face::Tall, 0xD7263D},
    {"SOUTH SIDE SMOKEHOUSE", SignKind::Food, 0x2A1A12, 0xF0B43C, Face::Wide},
    {"LOOP DE LOOP DONUTS", SignKind::Food, 0xF4B6C2, 0x3A1F14, Face::Script},
    {"GREEN LINE GREENS", SignKind::Food, 0x0F5E3A, 0xEFF5E6, Face::Wide},
    {"SHY TOWN SLICE", SignKind::Food, 0x111111, 0xF2F2F2, Face::Bold, 0xD7263D},
    {"LAKESHORE POKE", SignKind::Food, 0x16324F, 0xF2F2F2, Face::Wide},
    {"FOOD HALL", SignKind::Food, 0x111111, 0xD7263D, Face::Tall}, // painted on the hall's mural wall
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
    {"TREAD-OVER BOOT SHOP", SignKind::Landmark, 0x14291A, 0xE9D9A6, Face::Serif},
    {"LEVI-WOLFE CLOTHING", SignKind::Landmark, 0x1F1A14, 0xEADFC4, Face::Serif},
    {"J. J. NEWBURIED CO.", SignKind::Landmark, 0x9C1512, 0xF8D25A, Face::Bold},
    {"F. W. WOOLYWORTH CO.", SignKind::Landmark, 0xA31612, 0xF6CF5B, Face::Wide},
    {"NOTIONAL SHIRT SHOPS", SignKind::Landmark, 0x1A336B, 0xFFFFFF, Face::Wide},
    {"NO QUESTIONS ASKED", SignKind::Landmark, 0x2B2B2B, 0xC9C2B0, Face::Tall},
};
constexpr int kFixedBrands = int(sizeof(kBrands) / sizeof(kBrands[0]));

// The fixed brands, then a plaque for every car in The Collection (buildings/Collection).
const std::vector<Brand>& allBrands()
{
    static const std::vector<Brand> all = [] {
        std::vector<Brand> v(kBrands, kBrands + kFixedBrands);
        for (const buildings::OneOff& c : buildings::collection())
            v.push_back({c.plaque, SignKind::Landmark, 0x2A2118, 0xE2B13C, Face::Serif});
        return v;
    }();
    return all;
}
const int kBrandCount = int(allBrands().size());

constexpr int kSheet = 2048;            // pixels per side of a sheet
constexpr int kCellW = 1024, kCellH = 128; // one sign: 8:1
constexpr int kPerSheet = (kSheet / kCellW) * (kSheet / kCellH); // 32

std::vector<SignRef> g_signs(allBrands().size());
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

void registerSigns(redline::TextureLibrary& library)
{
    const char* files[5] = {"fonts/anton/Anton-Regular.ttf", "fonts/archivoblack/ArchivoBlack-Regular.ttf",
                            "fonts/lobster/Lobster-Regular.ttf", "fonts/abrilfatface/AbrilFatface-Regular.ttf",
                            "fonts/bebasneue/BebasNeue-Regular.ttf"};
    std::array<redline::Font, 5> fonts;
    int loaded = 0;
    for (int i = 0; i < 5; ++i)
        loaded += fonts[size_t(i)].load(redline::assetPath(files[i])) ? 1 : 0;
    if (loaded < 5)
        redline::log::warn("Sign fonts missing (" + std::to_string(5 - loaded) +
                           " of 5): signs will be blank panels. Re-run CMake configure to download them.");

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
                float px = kCellH * (b.face == Face::Script ? 1.0f : 0.92f);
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
        g_byKind[size_t(allBrands()[i].kind)].push_back(i);
}

const SignRef& signFor(SignKind kind, uint64_t seed)
{
    static const SignRef none;
    const auto& list = g_byKind[size_t(kind)];
    if (list.empty())
        return none;
    return g_signs[size_t(list[size_t(seed % list.size())])];
}

const SignRef* signNamed(const std::string& name)
{
    for (int i = 0; i < kBrandCount; ++i)
        if (name == allBrands()[i].name)
            return g_signs[size_t(i)].layer >= 0 ? &g_signs[size_t(i)] : nullptr;
    return nullptr;
}

} // namespace sandbox
