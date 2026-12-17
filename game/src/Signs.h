#pragma once
// Shop and landmark signs: every brand in Kaskaw is a playful parody of a
// real one (vvslov's rule). The signs are lettered once at startup with
// real fonts into a couple of texture sheets, then any wall can show one.

#include <cstdint>
#include <glm/vec2.hpp>
#include <redline/Textures.h>
#include <string>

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

// Letters every sign and adds the sheets to the texture library. Call once
// at startup, before the texture library is built.
void registerSigns(redline::TextureLibrary& library);

// A brand for a shop of this kind, picked by a seed (same seed, same brand).
const SignRef& signFor(SignKind kind, uint64_t seed);
// A named sign (landmarks, the El): nullptr if there's no such sign.
const SignRef* signNamed(const std::string& name);

} // namespace sandbox
