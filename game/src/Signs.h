#pragma once
// Shop and landmark signs: every brand in Kaskaw is a playful parody of a
// real one (vvslov's rule). The signs are lettered once at startup with
// real fonts into a couple of texture sheets, then any wall can show one.

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Textures.h>
#include <string>
#include <vector>

namespace sandbox {

enum class SignKind {
    Store,    // corner stores, pharmacies, groceries (enterable)
    Food,     // diners, beef stands, donuts, coffee (enterable)
    Clothing, // clothes, shoes, jewellery (enterable)
    Street,   // everything else along the street: banks, phones, cash advance...
    Landmark, // names on landmarks, El stations
};

struct SignRef {
    int layer = -1;          // texture layer (-1: textures off / not made)
    glm::vec2 uv0{0}, uv1{1}; // the sign's corner in the sheet (top left, bottom right)
    float aspect = 8.0f;     // width / height of its panel
    const char* name = "";
};

// One of a period's own shops (springfield/ShopSigns.h), lettered with the rest.
struct ShopBrand {
    const char* name;
    uint32_t bg, fg;     // 0xRRGGBB, sRGB
    int face;            // 0 bold, 1 wide, 2 script, 3 serif, 4 tall
};
// Adds shops to letter. Call before registerSigns(). (The crime game has none.)
void addShopBrands(const std::vector<ShopBrand>& shops);

// Letters every sign and adds the sheets to the texture library. Call once
// at startup, before the texture library is built.
void registerSigns(redline::TextureLibrary& library);

// A brand for a shop of this kind, picked by a seed (same seed, same brand).
// A past year (0 = today) picks from that year's own shops: painted names of the
// trade and the owner, no chains.
const SignRef& signFor(SignKind kind, uint64_t seed, int year = 0);
// The name signFor letters for a past year's shop (nullptr: the year has none of its own).
const char* periodShopName(SignKind kind, uint64_t seed, int year);
// A named sign (landmarks, the El): nullptr if there's no such sign.
const SignRef* signNamed(const std::string& name);
// A sign's brand colours as stored (sRGB 0..1: vertex colours are sRGB): its ground and its lettering.
// False for a sign that isn't one of the lettered ones (nothing set).
bool signColours(const SignRef& sign, glm::vec3& ground, glm::vec3& letters);

} // namespace sandbox
