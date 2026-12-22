#include "body/Style.h"

#include <algorithm>
#include <cmath>

namespace sandbox::body {

const char* groomFamilyFor(int hairStyle)
{
    const auto& t = hairStyleTable();
    if (hairStyle < 0 || hairStyle >= int(t.size()))
        return "";
    const HairStyleDef& s = t[size_t(hairStyle)];
    switch (s.family) {
    case HairFamily::SweptBack: return "sweptback";
    case HairFamily::SidePart: return "sidepart";
    case HairFamily::Curls: return "curls";
    case HairFamily::Coils: return "coils";
    case HairFamily::Braids: return std::string(s.name) == "Cornrows" ? "cornrows" : "braids";
    case HairFamily::Locs: return "locs";
    case HairFamily::Long: return "long";
    default: return "";
    }
}

const char* hairFamilyName(HairFamily f)
{
    switch (f) {
    case HairFamily::Shaved: return "shaved";
    case HairFamily::Crop: return "crop";
    case HairFamily::SweptBack: return "swept back";
    case HairFamily::SidePart: return "side part";
    case HairFamily::Curls: return "curls";
    case HairFamily::Coils: return "coils";
    case HairFamily::Braids: return "braids";
    case HairFamily::Locs: return "locs";
    case HairFamily::Long: return "long";
    default: return "?";
    }
}

const std::vector<HairStyleDef>& hairStyleTable()
{
    //                                                              top  front crown sideT sideL nape
    static const std::vector<HairStyleDef> t{
        {"Shaved head", "a shaved head", HairFamily::Shaved, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}, 15},
        {"Buzz cut", "a buzz cut", HairFamily::Crop, {0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f}, 15},
        {"Crew cut", "a crew cut", HairFamily::Crop, {2.5f, 3.0f, 2.0f, 1.2f, 0.6f, 0.6f}, 20},
        {"High and tight", "a high and tight", HairFamily::Crop, {2.0f, 2.5f, 1.5f, 0.2f, 0.1f, 0.1f}, 22},
        {"Low fade", "a low fade", HairFamily::Crop, {5.0f, 5.5f, 4.0f, 2.5f, 0.3f, 0.3f}, 30},
        {"Mid fade", "a mid fade", HairFamily::Crop, {5.0f, 5.5f, 4.0f, 1.5f, 0.1f, 0.2f}, 30},
        {"High fade", "a high fade", HairFamily::Crop, {5.0f, 5.5f, 4.0f, 0.3f, 0.05f, 0.1f}, 32},
        {"Taper", "a taper", HairFamily::Crop, {5.0f, 5.5f, 4.0f, 2.5f, 0.8f, 0.8f}, 28},
        {"Textured crop", "", HairFamily::Crop, {6.5f, 7.0f, 4.5f, 3.0f, 0.6f, 0.8f}, 30},
        {"Caesar", "a Caesar cut", HairFamily::Crop, {2.5f, 2.0f, 2.5f, 1.0f, 0.5f, 0.5f}, 22},
        {"Curly top fade", "a curly top", HairFamily::Curls, {7.0f, 7.0f, 6.0f, 1.0f, 0.1f, 0.2f}, 35},
        {"360 waves", "waves", HairFamily::Coils, {1.5f, 1.5f, 1.5f, 1.0f, 0.5f, 0.5f}, 28},
        {"Twists", "twists", HairFamily::Coils, {8.0f, 8.0f, 8.0f, 6.0f, 2.0f, 2.0f}, 60},
        {"Short afro", "a short afro", HairFamily::Coils, {5.0f, 5.0f, 5.0f, 4.0f, 3.0f, 3.0f}, 25},
        {"Cornrows", "cornrows", HairFamily::Braids, {10.0f, 10.0f, 10.0f, 8.0f, 6.0f, 6.0f}, 80},
        {"Box braids", "braids", HairFamily::Braids, {30.0f, 30.0f, 30.0f, 25.0f, 20.0f, 20.0f}, 150},
        {"Locs", "locs", HairFamily::Locs, {25.0f, 25.0f, 25.0f, 22.0f, 20.0f, 20.0f}, 90},
        {"Slick back", "slicked-back hair", HairFamily::SweptBack, {12.0f, 14.0f, 10.0f, 4.0f, 1.0f, 1.5f}, 35},
        {"Pompadour", "a pompadour", HairFamily::SweptBack, {10.0f, 12.0f, 8.0f, 2.0f, 0.5f, 0.8f}, 40},
        {"Quiff", "a quiff", HairFamily::SweptBack, {8.0f, 10.0f, 6.0f, 2.0f, 0.5f, 0.8f}, 35},
        {"Side part", "a side part", HairFamily::SidePart, {6.0f, 7.0f, 5.0f, 2.0f, 0.8f, 1.0f}, 30},
        {"Curtains", "curtains", HairFamily::SidePart, {12.0f, 14.0f, 10.0f, 8.0f, 6.0f, 6.0f}, 35},
        {"Mullet", "a mullet", HairFamily::Long, {4.0f, 5.0f, 6.0f, 2.0f, 1.0f, 15.0f}, 30},
        {"Man bun", "a man bun", HairFamily::Long, {30.0f, 30.0f, 30.0f, 1.0f, 0.2f, 0.5f}, 35},
        {"Long and loose", "long hair", HairFamily::Long, {35.0f, 30.0f, 35.0f, 30.0f, 30.0f, 30.0f}, 30},
    };
    return t;
}

const std::vector<BeardStyleDef>& beardStyleTable()
{
    //                                                     chops chin  must. neck
    static const std::vector<BeardStyleDef> t{
        {"Clean shaven", "", {0.0f, 0.0f, 0.0f, 0.0f}, 15},
        {"Five o'clock shadow", "stubble", {1.0f, 1.0f, 1.0f, 0.5f}, 12},
        {"Stubble", "stubble", {2.5f, 2.5f, 2.5f, 2.0f}, 12},
        {"Short boxed beard", "a short beard", {8.0f, 10.0f, 8.0f, 0.0f}, 20},
        {"Full beard", "a full beard", {25.0f, 35.0f, 20.0f, 10.0f}, 25},
        {"Goatee", "a goatee", {0.0f, 15.0f, 10.0f, 0.0f}, 18},
        {"Van Dyke", "a Van Dyke beard", {0.0f, 25.0f, 12.0f, 0.0f}, 22},
        {"Chin strap", "a chin strap beard", {5.0f, 5.0f, 0.0f, 0.0f}, 18},
        {"Horseshoe mustache", "a horseshoe mustache", {0.0f, 20.0f, 15.0f, 0.0f}, 20},
        {"Mustache", "a mustache", {0.0f, 0.0f, 12.0f, 0.0f}, 15},
        {"Mutton chops", "mutton chops", {15.0f, 0.0f, 0.0f, 0.0f}, 20},
    };
    return t;
}

int findHairStyle(const std::string& name)
{
    const auto& t = hairStyleTable();
    for (size_t i = 0; i < t.size(); ++i)
        if (name == t[i].name)
            return int(i);
    return -1;
}

int findBeardStyle(const std::string& name)
{
    const auto& t = beardStyleTable();
    for (size_t i = 0; i < t.size(); ++i)
        if (name == t[i].name)
            return int(i);
    return -1;
}

int defaultHairStyle()
{
    static const int i = findHairStyle("Textured crop");
    return i;
}

float cutTo(std::array<float, kHairRegions>& hair, const HairStyleDef& style)
{
    float short_ = 0.0f;
    for (int r = 0; r < kHairRegions; ++r) {
        const float want = style.cm[size_t(r)];
        // Braids, locs and twists need the length to work with; a fade only needs less.
        if (hair[size_t(r)] + 0.05f < want)
            short_ = std::max(short_, want - hair[size_t(r)]);
        hair[size_t(r)] = std::min(hair[size_t(r)], want);
    }
    return short_;
}

float trimTo(std::array<float, kBeardRegions>& beard, const BeardStyleDef& style)
{
    float short_ = 0.0f;
    for (int r = 0; r < kBeardRegions; ++r) {
        const float want = style.mm[size_t(r)];
        if (beard[size_t(r)] + 0.2f < want)
            short_ = std::max(short_, want - beard[size_t(r)]);
        beard[size_t(r)] = std::min(beard[size_t(r)], want);
    }
    return short_;
}

float grownOut(const std::array<float, kHairRegions>& hair, const HairStyleDef& style)
{
    // A fade is gone once the short sides have doubled plus a centimetre; a longer cut takes proportionally longer.
    float worst = 0.0f;
    for (int r = 0; r < kHairRegions; ++r) {
        const float want = style.cm[size_t(r)];
        const float slack = 1.0f + want; // cm of growth before the shape is lost
        worst = std::max(worst, (hair[size_t(r)] - want) / slack);
    }
    return std::clamp(worst, 0.0f, 1.0f);
}

const std::vector<HairDyeDef>& hairDyeTable()
{
    // Linear colours, as CharacterLook::hair (Teo's own is about 0.13, 0.09, 0.06).
    static const std::vector<HairDyeDef> v{
        {"His own colour", "", {0.0f, 0.0f, 0.0f}, 45},
        {"Jet black", "jet black", {0.025f, 0.022f, 0.022f}, 55},
        {"Bleached blond", "bleached blond", {0.62f, 0.5f, 0.3f}, 90},
        {"Platinum", "platinum blond", {0.78f, 0.76f, 0.7f}, 120},
        {"Silver fox", "silver", {0.55f, 0.56f, 0.58f}, 110},
        {"Copper red", "copper red", {0.42f, 0.12f, 0.04f}, 70},
        {"Cherry red", "bright red", {0.45f, 0.02f, 0.03f}, 75},
        {"Electric blue", "electric blue", {0.02f, 0.12f, 0.55f}, 85},
        {"Bubblegum pink", "pink", {0.7f, 0.2f, 0.38f}, 85},
        {"Toxic green", "neon green", {0.12f, 0.55f, 0.05f}, 85},
    };
    return v;
}

float dyeLeft(float topCm, float grownCm)
{
    if (topCm <= 0.05f)
        return 0.0f;
    return std::clamp(1.0f - grownCm / topCm, 0.0f, 1.0f);
}

std::string hairWords(const std::array<float, kHairRegions>& hair, int style)
{
    const auto& t = hairStyleTable();
    const HairStyleDef* s = style >= 0 && style < int(t.size()) ? &t[size_t(style)] : nullptr;
    const float top = std::max(hair[size_t(HairRegion::Top)], hair[size_t(HairRegion::Crown)]);
    const float longest = *std::max_element(hair.begin(), hair.end());
    std::string length;
    if (longest < 0.25f)
        return "a shaved head";
    if (top < 1.2f)
        length = "buzzed";
    else if (top < 4.0f)
        length = "short";
    else if (top < 10.0f)
        length = "medium-length";
    else if (top < 22.0f)
        length = "long";
    else
        length = "very long";
    std::string out = length;
    // The shape: only while it still shows.
    if (s && *s->word && grownOut(hair, *s) < 0.5f) {
        if (s->family == HairFamily::Braids || s->family == HairFamily::Locs)
            return s->word; // the length goes without saying
        out += std::string(" (") + s->word + ")";
    }
    return out;
}

std::string beardWords(const std::array<float, kBeardRegions>& beard, int style)
{
    const auto& t = beardStyleTable();
    const float longest = *std::max_element(beard.begin(), beard.end());
    if (longest < 0.8f)
        return "clean-shaven";
    // A shaped beard keeps its name while it's still the shape.
    if (style >= 0 && style < int(t.size()) && *t[size_t(style)].word) {
        const BeardStyleDef& s = t[size_t(style)];
        float off = 0.0f;
        for (int r = 0; r < kBeardRegions; ++r)
            off = std::max(off, beard[size_t(r)] - s.mm[size_t(r)]);
        if (off < 4.0f + 0.3f * *std::max_element(s.mm.begin(), s.mm.end()))
            return s.word;
    }
    if (longest < 4.0f)
        return "stubble";
    if (longest < 12.0f)
        return "a short scruffy beard";
    return "a long scruffy beard";
}

} // namespace sandbox::body
