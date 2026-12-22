#pragma once
// The shops of Springfield's past and the signs they hung out: a painted or
// enamelled board over the window with the shop's name on it, and from 1930
// real neon, glass tubes on a sheet-metal box out over the pavement.
//
// The names are shops that stood downtown and on Commercial Street, long
// closed, each in the years a source puts it there (docs/springfield/SOURCES.md).
// Which building each one is in is chance. National chains are parodies, as
// every brand in the game is.

#include "../Signs.h"

#include <redline/Neon.h>

#include <cstdint>
#include <glm/vec3.hpp>
#include <vector>

namespace sandbox::springfield {

enum class Trade : uint8_t {
    Drugs, Grocery, Fruit, Cafe, Tavern, Clothing, Dresses, Shoes, Jewelry, Department, DryGoods, Variety,
    Hardware, Furniture, Appliances, Paint, Camera, Harness, Bank, Gifts, Auto, Count
};
enum class Quarter : uint8_t { Downtown, Commercial, Both };

struct Shop {
    ShopBrand brand;
    Trade trade;
    Quarter where;
    int16_t from, to; // the years it is on the street, the last one included
};
const std::vector<Shop>& shops();
// Has every shop's name lettered with the game's signs. Call before registerSigns().
void addShopNames();

// Years with shops of their own: up to 1984. After that (and for 0, today) the street has the game's modern brands.
bool shopYear(int year);
// The shop for a front of this kind: the same one for the same seed for as long as it is in business.
// z: where the front is (world), which tells Commercial Street from downtown.
const Shop& shopFor(SignKind kind, uint64_t seed, int year, float z);

bool onCommercialStreet(float z);

// Neon came in the 1930s; most of it was gone or turned to plastic by the end of the 1960s.
bool neonYears(int year);

// A shop's front as the building draws it.
struct ShopFront {
    glm::vec3 origin{0.0f}, t{0.0f}, n{0.0f}; // the wall's left end at the pavement as you face it, along it, out of it
    float length = 0.0f, height = 0.0f;       // of the wall (metres)
    SignKind kind = SignKind::Street;
    uint64_t seed = 0; // shopFor's
    bool named = false; // one of the square's buildings, with a sign of its own
};
// The neon on one front: none, or a sign hung out over the pavement, seen from both ways along the street.
void shopNeon(const ShopFront& front, int year, std::vector<redline::neon::Sign>& out);

} // namespace sandbox::springfield
