#include "ShopSigns.h"

#include "../Random.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <string>

namespace sandbox::springfield {

namespace {

enum { Bold, Wide, Script, Serif, Tall }; // Signs.cpp's faces

SignKind kindOf(Trade t)
{
    switch (t) {
    case Trade::Drugs: case Trade::Grocery: case Trade::Fruit: return SignKind::Store;
    case Trade::Cafe: case Trade::Tavern: return SignKind::Food;
    case Trade::Clothing: case Trade::Dresses: case Trade::Shoes: case Trade::Jewelry: return SignKind::Clothing;
    default: return SignKind::Street;
    }
}

} // namespace

const std::vector<Shop>& shops()
{
    using T = Trade;
    constexpr Quarter D = Quarter::Downtown, C = Quarter::Commercial, B = Quarter::Both;
    static const std::vector<Shop> list = {
        // Drugs and groceries.
        {{"PETERSON'S DRUG GOODS CO.", 0x123A6B, 0xF4F1E8, Wide}, T::Drugs, D, 1920, 1965},
        {{"J. W. CRANK DRUG STORE", 0x1C4A2E, 0xF2E6B8, Serif}, T::Drugs, B, 1900, 1968},
        {{"CROWNED DRUGS", 0x9C1512, 0xFFF3D0, Bold}, T::Drugs, B, 1935, 1960},
        {{"BRIDGER GROCERY", 0x2A3A22, 0xF1E7C6, Serif}, T::Grocery, C, 1915, 1940},
        {{"KROAKER GROCERY & BAKING", 0xF3E6B4, 0x8E1B18, Bold}, T::Grocery, B, 1925, 1984},
        {{"BURGIN FRUIT CO.", 0xF1E9D2, 0x1F5B32, Wide}, T::Fruit, D, 1925, 1960},
        // Something to eat, and from 1933 to drink.
        {{"Osborn's Cafe", 0x7A1C18, 0xF8E7B0, Script}, T::Cafe, D, 1930, 1965},
        {{"TRAIL CAFE", 0x1E3F33, 0xF4DE9A, Bold}, T::Cafe, D, 1926, 1965},
        {{"QUICK LUNCH", 0xF1EAD2, 0x8E1B18, Wide}, T::Cafe, B, 1900, 1984},
        {{"PIONEER TAVERN", 0x2B1D13, 0xE6B24C, Serif}, T::Tavern, D, 1933, 1970},
        {{"Arch's Tavern", 0x14281C, 0xF3D98B, Script}, T::Tavern, B, 1933, 1970},
        {{"ALEXANDER'S TAP ROOM", 0x3A1212, 0xF0D9A0, Serif}, T::Tavern, D, 1933, 1960},
        // Clothes, shoes and jewellery.
        {{"RUBENSTEIN'S", 0x15151A, 0xF2EAD6, Serif}, T::Clothing, D, 1910, 1970},
        {{"SCHWAB'S CLOTHING CO.", 0x1A294D, 0xF4F1E8, Bold}, T::Clothing, D, 1920, 1960},
        {{"ED V. WILLIAMS CLOTHING", 0x20301F, 0xEFE2B8, Serif}, T::Clothing, C, 1920, 1961},
        {{"Killingsworth's", 0xE9DFCB, 0x5A1730, Script}, T::Dresses, B, 1940, 1965},
        {{"Milton's", 0x5A1730, 0xF7E7EA, Script}, T::Dresses, C, 1950, 1965},
        {{"Mademoiselle Shop", 0xF0E4DC, 0x3A2A44, Script}, T::Dresses, C, 1948, 1954},
        {{"SQUIBB JEWELRY", 0x111418, 0xE7C77B, Serif}, T::Jewelry, D, 1930, 1965},
        {{"SASS JEWELRY CO.", 0x26231E, 0xE2C27A, Serif}, T::Jewelry, D, 1935, 1975},
        {{"ZIMAN'S", 0x18223A, 0xF1D88C, Bold}, T::Jewelry, D, 1935, 1965},
        {{"GAMMON JEWELRY CO.", 0x14281C, 0xEAD9A0, Serif}, T::Jewelry, C, 1953, 1970},
        {{"DAVIS JEWELER & OPTOMETRIST", 0x1A1A17, 0xE2C27A, Serif}, T::Jewelry, C, 1925, 1942},
        {{"IKE MARTIN", 0x3A2412, 0xF0D48C, Serif}, T::Jewelry, D, 1935, 1965},
        // The rest of the street.
        {{"BUSY BEE DEPARTMENT STORE", 0x111111, 0xF4C84A, Wide}, T::Department, D, 1925, 1955},
        {{"TURNER'S", 0xC9A77A, 0x2B1A10, Wide}, T::Department, D, 1920, 1965},
        {{"JONES DEPARTMENT STORE", 0x1A336B, 0xFFFFFF, Bold}, T::Department, C, 1945, 1957},
        {{"SEERS, ROWBOAT & CO.", 0x14301F, 0xF4F1E8, Serif}, T::Department, D, 1928, 1984},
        {{"SPRINGFIELD DRY GOODS", 0x2B2320, 0xEFE2C0, Serif}, T::DryGoods, D, 1925, 1960},
        {{"KEET & ROUNTREE DRY GOODS CO.", 0x1D1A17, 0xEADFC4, Serif}, T::DryGoods, D, 1900, 1934},
        {{"CONKLING DRY GOODS", 0x2C2A24, 0xEADFC4, Serif}, T::DryGoods, C, 1920, 1946},
        {{"TAYLOR'S DRY GOODS", 0x23304A, 0xF0E8D2, Bold}, T::DryGoods, C, 1950, 1960},
        {{"HUNTER'S 5 CENTS TO $1 STORE", 0xA31612, 0xF6CF5B, Bold}, T::Variety, B, 1935, 1967},
        {{"YENCER HARDWARE", 0xE9B93A, 0x1A1A1A, Bold}, T::Hardware, D, 1925, 1965},
        {{"PEER HARDWARE CO.", 0x8E1B18, 0xF7F0DC, Bold}, T::Hardware, D, 1945, 1984},
        {{"ROGERS & BALDWIN HARDWARE", 0x1E2A22, 0xE8D9AC, Serif}, T::Hardware, D, 1900, 1956},
        {{"WHEELER FURNITURE", 0x4A2A16, 0xF1DFB4, Serif}, T::Furniture, D, 1930, 1970},
        {{"SHERWOOD-WEBB FURNITURE", 0x23364A, 0xF2E9D0, Wide}, T::Furniture, D, 1938, 1960},
        {{"BLUE'S HOME APPLIANCES", 0x1B4C8C, 0xFFFFFF, Wide}, T::Appliances, D, 1940, 1965},
        {{"STANDARD APPLIANCE", 0xF2F0E8, 0x9C1512, Wide}, T::Appliances, C, 1943, 1960},
        {{"McCURDY PAINT CO.", 0xF4F0E0, 0x14507A, Bold}, T::Paint, C, 1930, 1945},
        {{"HARRIS SUPPLY CO. PAINTS", 0x1F5B32, 0xF7EFC8, Bold}, T::Paint, C, 1925, 1955},
        {{"OZARK CAMERA CO.", 0xD9A520, 0x1A1410, Wide}, T::Camera, D, 1948, 1984},
        {{"POWELL'S HARNESS CO.", 0x3A2212, 0xE9D2A0, Serif}, T::Harness, D, 1900, 1952},
        {{"FARMERS & MERCHANTS BANK", 0x26231E, 0xE2C27A, Serif}, T::Bank, D, 1900, 1965},
        {{"CITIZENS BANK", 0x1A2033, 0xE2C27A, Serif}, T::Bank, C, 1935, 1958},
        {{"Lee's Gift Shop", 0x2C5A52, 0xF7EEDC, Script}, T::Gifts, C, 1955, 1966},
        {{"WESTBOUND AUTO", 0xB3121B, 0xFFFFFF, Wide}, T::Auto, B, 1935, 1984},
    };
    return list;
}

void addShopNames()
{
    std::vector<ShopBrand> names;
    for (const Shop& s : shops())
        names.push_back(s.brand);
    addShopBrands(names);
}

bool shopYear(int year) { return year > 0 && year <= 1984; }

bool onCommercialStreet(float z) { return z < -2150.0f && z > -2500.0f; } // the blocks either side of line -23

const Shop& shopFor(SignKind kind, uint64_t seed, int year, float z)
{
    const Quarter here = onCommercialStreet(z) ? Quarter::Commercial : Quarter::Downtown;
    // Everyone who could ever have this front, in an order of its own; the first one in business has it. So a
    // front changes hands only when a shop opens or closes.
    const Shop* best = nullptr;
    uint64_t rank = 0;
    int off = 1 << 20;
    const std::vector<Shop>& all = shops();
    for (size_t i = 0; i < all.size(); ++i) {
        const Shop& s = all[i];
        if (kindOf(s.trade) != kind || (s.where != Quarter::Both && s.where != here))
            continue;
        const int away = year < s.from ? s.from - year : year > s.to ? year - s.to : 0; // none open: the nearest in time
        const uint64_t r = hashOf(seed, 0x5109, i);
        if (!best || away < off || (away == off && r < rank)) {
            best = &s;
            rank = r;
            off = away;
        }
    }
    return best ? *best : all.front();
}

bool neonYears(int year) { return year >= 1930 && year < 1968; }

namespace {

using namespace redline::neon;

// What the sign over the pavement says, one letter under another.
const char* tradeWord(Trade t, bool other)
{
    switch (t) {
    case Trade::Drugs: return "DRUGS";
    case Trade::Grocery: return "MARKET";
    case Trade::Fruit: return "FRUIT";
    case Trade::Cafe: return other ? "EAT" : "CAFE";
    case Trade::Tavern: return other ? "BEER" : "TAVERN";
    case Trade::Clothing: return other ? "SUITS" : "HATS";
    case Trade::Dresses: return "DRESSES";
    case Trade::Shoes: return "SHOES";
    case Trade::Jewelry: return other ? "WATCHES" : "JEWELRY";
    case Trade::Department: return "STORE";
    case Trade::DryGoods: return "SALE";
    case Trade::Variety: return "5-10-25";
    case Trade::Hardware: return "TOOLS";
    case Trade::Furniture: return "RUGS";
    case Trade::Appliances: return other ? "RADIO" : "STOVES";
    case Trade::Paint: return "PAINT";
    case Trade::Camera: return "CAMERAS";
    case Trade::Harness: return "SADDLES";
    case Trade::Bank: return "BANK";
    case Trade::Gifts: return "GIFTS";
    default: return "TIRES";
    }
}

// Red neon was by far the most common, then mercury blue; the rest came with fluorescent coats.
Gas letterGas(Random& r)
{
    const float x = r.unit();
    return x < 0.52f ? Gas::Neon : x < 0.70f ? Gas::Argon : x < 0.80f ? Gas::Green : x < 0.90f ? Gas::Gold : x < 0.96f ? Gas::White : Gas::Turquoise;
}

void write(Sign& s, const std::string& text, Lettering style, float height, Gas gas, float x, float y)
{
    float w = 0.0f;
    const auto lines = strokeText(text, style, height, &w);
    addTubes(s, lines, gas, 0, glm::translate(glm::mat4(1.0f), glm::vec3(x - w * 0.5f, y - height * 0.5f, 0.0f)));
}

void shape(Sign& s, const std::vector<std::vector<glm::vec3>>& lines, Gas gas, float x, float y, uint32_t group = 0)
{
    addTubes(s, lines, gas, group, glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)));
}

} // namespace

void shopNeon(const ShopFront& f, int year, std::vector<Sign>& out)
{
    Random r(hashOf(f.seed, 0x4E30));
    if (!neonYears(year) || f.named || f.length < 5.0f || r.unit() > 0.38f)
        return;
    const Shop& shop = shopFor(f.kind, f.seed, year, f.origin.z);
    const bool cafe = shop.trade == Trade::Cafe || shop.trade == Trade::Tavern;
    const std::string word = tradeWord(shop.trade, r.chance(0.5f));
    const Gas gas = letterGas(r), rim = r.chance(0.5f) ? (gas == Gas::Neon ? Gas::Argon : Gas::Neon) : gas;
    // Enamel on sheet metal, in the dark colours that show the tubes off (linear).
    static const glm::vec3 kEnamel[] = {{0.012f, 0.035f, 0.10f}, {0.13f, 0.010f, 0.010f}, {0.010f, 0.055f, 0.030f}, {0.015f, 0.015f, 0.017f}, {0.42f, 0.36f, 0.24f}};
    const glm::vec3 enamel = kEnamel[r.next() % 5];

    // Upright with a letter to a line (a price to a line on "5-10-25"), or level, for a short word.
    std::vector<std::string> lines;
    if (shop.trade == Trade::Variety)
        lines = {"5", "10", "25"};
    else
        for (const char c : word)
            lines.emplace_back(1, c);
    const bool upright = lines.size() != word.size() || word.size() > 5 || r.chance(0.6f);
    const float top = f.height - 0.4f, bottom = 3.75f; // the lowest a sign may hang over the pavement is about 3 m
    glm::vec2 size;
    float letter = 0.0f, pitch = 0.0f;
    if (upright) {
        const float room = top - bottom - 0.4f;
        pitch = std::min(0.56f, room / float(lines.size()));
        letter = pitch * 0.76f;
        size = {letter * (lines.size() < word.size() ? 1.6f : 1.0f) + 0.42f, pitch * float(lines.size()) + 0.34f};
        if (letter < 0.24f)
            return; // no room for it
    } else {
        letter = 0.44f;
        float w = 0.0f;
        strokeText(word, Lettering::Block, letter, &w);
        size = {w + 0.44f, letter + 0.44f + (cafe ? 0.42f : 0.0f)};
        if (bottom + size.y > top)
            return;
    }
    const float gap = 0.30f; // off the wall, on brackets
    const float along = f.length * (r.chance(0.5f) ? 0.14f : 0.86f);
    const glm::vec3 centre = f.origin + f.t * along + f.n * (gap + size.x * 0.5f) + glm::vec3(0.0f, bottom + size.y * 0.5f, 0.0f);

    const float seedState = r.unit();
    const State state = seedState < 0.04f ? State::Flicker : seedState < 0.12f ? State::Buzz : State::On;
    const float half = 0.15f; // the box is 20 cm deep, the glass 5 cm off it
    for (const float side : {1.0f, -1.0f}) {
        // One face of the box: +Z along the street, and +X to the right as you read it.
        Sign s;
        const glm::vec3 z = f.t * side, y(0.0f, 1.0f, 0.0f), x = glm::cross(y, z);
        s.transform[0] = glm::vec4(x, 0.0f);
        s.transform[1] = glm::vec4(y, 0.0f);
        s.transform[2] = glm::vec4(z, 0.0f);
        s.transform[3] = glm::vec4(centre + z * half, 1.0f);
        if (upright)
            for (size_t i = 0; i < lines.size(); ++i)
                write(s, lines[i], Lettering::Block, letter, gas, 0.0f, (float(lines.size() - 1) * 0.5f - float(i)) * pitch);
        else
            write(s, word, Lettering::Block, letter, gas, 0.0f, cafe ? 0.21f : 0.0f);
        if (!upright && cafe) { // an arrow that blinks toward the door
            const auto points = arrow(std::min(0.8f, size.x - 0.4f));
            const float in = glm::dot(x, f.n) > 0.0f ? -1.0f : 1.0f; // the wall's side of the sign
            addTubes(s, points, Gas::Gold, 1, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.30f, 0.0f)) * glm::rotate(glm::mat4(1.0f), in > 0.0f ? 0.0f : 3.14159265f, glm::vec3(0, 0, 1)));
            s.blink.push_back({1, 1.4f, 0.6f, r.unit()});
        }
        shape(s, border(size - glm::vec2(0.12f), 0.12f), rim, 0.0f, 0.0f);
        for (size_t i = 0; i < s.tubes.size(); ++i) {
            s.tubes[i].radius = 0.0075f; // 15 mm glass, for the bigger letters
            s.tubes[i].seed = uint32_t(hashOf(f.seed, i, side > 0.0f));
            s.tubes[i].state = i == 0 ? state : State::On;
        }
        s.backing = side > 0.0f ? Backing::Box : Backing::None; // one box for the two faces
        s.backingColor = enamel;
        s.backingSize = size;
        s.onHour = 17.0f;
        s.offHour = cafe ? 1.0f : 22.5f;
        if (side < 0.0f) { // the brackets back to the wall, and the stay above: black pipe
            const float in = glm::dot(x, f.n) > 0.0f ? -1.0f : 1.0f;
            const float e = size.x * 0.5f, h = size.y * 0.5f;
            auto pipe = [&](glm::vec3 a, glm::vec3 b, float radius) {
                Tube p;
                p.points = {a, b};
                p.radius = radius;
                p.painted = true;
                s.tubes.push_back(p);
            };
            const float mid = -half;
            pipe({in * (e - 0.02f), h - 0.18f, mid}, {in * (e + gap), h - 0.18f, mid}, 0.022f);
            pipe({in * (e - 0.02f), -h + 0.18f, mid}, {in * (e + gap), -h + 0.18f, mid}, 0.022f);
        }
        out.push_back(std::move(s));
    }
}

} // namespace sandbox::springfield
