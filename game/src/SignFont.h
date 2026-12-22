#pragma once
// The lettering of every painted sign in Kaskaw, picked in one place: shop
// and landmark signs (Signs.cpp) and the boards, posters and notices inside
// places (places/PlaceArt.cpp). Printed goods (packets, banknotes) keep their
// own type. Menus and subtitles have their own fonts (ui/).

#include <array>
#include <redline/Font.h>
#include <redline/Textures.h>
#include <string>

namespace sandbox {

// One font for all signs (vvslov's rule). To change it, change this path (and
// list the new font in tools/make_asset_list.py). Left empty, each sign goes
// back to the face it names below.
inline constexpr const char* kSignFont = "fonts/oswald/Oswald-SemiBold.ttf";

enum Face { Bold, Wide, Script, Serif, Tall };
inline constexpr int kFaceCount = 5;
inline constexpr std::array<const char*, kFaceCount> kFaceFonts = {
    "fonts/anton/Anton-Regular.ttf", "fonts/archivoblack/ArchivoBlack-Regular.ttf", "fonts/lobster/Lobster-Regular.ttf",
    "fonts/abrilfatface/AbrilFatface-Regular.ttf", "fonts/bebasneue/BebasNeue-Regular.ttf"};

inline constexpr bool kOneSignFont = kSignFont[0] != '\0';

using FaceFonts = std::array<redline::Font, kFaceCount>;

// Loads a font per face: the sign font for them all, or (signs = false, or no
// sign font picked) each face's own. Returns how many could not be loaded.
inline int loadFaces(FaceFonts& fonts, bool signs = true)
{
    int missing = 0;
    for (size_t i = 0; i < fonts.size(); ++i)
        missing += fonts[i].load(redline::assetPath(signs && kOneSignFont ? kSignFont : kFaceFonts[i])) ? 0 : 1;
    return missing;
}

} // namespace sandbox
