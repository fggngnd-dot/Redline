#pragma once
// Haircuts and beards as lengths, the way a barber thinks of them.
//
// Hair is measured in six regions of the scalp (the same six the groom tool,
// tools/characters/build_groom.py, cuts by): the top, the front (fringe),
// the crown, the upper sides, the lower sides (where a fade starts) and the
// nape. A beard is four regions, as in a barber's chair: the chops (cheeks
// and sideburns), the chin, the mustache and the neck. Everything grows on
// its own (Body: about 0.6 cm of hair and 2.5 mm of beard a game day, about
// 17 times real speed, so a fade blurs in a few play sessions); a barber can
// only take length off, never add it.
//
// A style is a target length per region plus the way the hair lies (its
// "family": which base groom the game draws it with). Pure data: Body keeps
// the lengths, the barbershops cut them, the looks code describes them.

#include <array>
#include <string>
#include <vector>

namespace sandbox::body {

enum class HairRegion : int { Top, Front, Crown, SideTop, SideLow, Nape, Count };
constexpr int kHairRegions = int(HairRegion::Count);
enum class BeardRegion : int { Chops, Chin, Mustache, Neck, Count };
constexpr int kBeardRegions = int(BeardRegion::Count);

// How the hair lies: one base groom each (LB2 draws them).
enum class HairFamily : int { Shaved, Crop, SweptBack, SidePart, Curls, Coils, Braids, Locs, Long, Count };
const char* hairFamilyName(HairFamily f);
// The character pack groom a style is drawn with (CharacterLook::hairGroom):
// "" for the pack's own (Teo's textured crop, cut down for crops, fades and shaves).
const char* groomFamilyFor(int hairStyle);

struct HairStyleDef {
    const char* name;      // the barber's menu
    const char* word;      // how a witness says it ("buzzed", "a high fade", "braids")
    HairFamily family;
    std::array<float, kHairRegions> cm; // target length per region
    int price;             // dollars at an ordinary barber
};
struct BeardStyleDef {
    const char* name;
    const char* word;      // "a goatee", "a full beard", "" for clean-shaven
    std::array<float, kBeardRegions> mm;
    int price;
};

const std::vector<HairStyleDef>& hairStyleTable();
const std::vector<BeardStyleDef>& beardStyleTable();
int findHairStyle(const std::string& name);  // -1 if none
int findBeardStyle(const std::string& name);
// Teo's own cut at the start: the textured crop with a taper his groom was built with.
int defaultHairStyle();

// Hair colour from a bottle (LB2). It grows out from the roots: Grooming::dyeGrownCm
// says how much natural hair has come in under it since.
struct HairDyeDef {
    const char* name;            // the barber's menu ("Bleached blond")
    const char* word;            // a witness ("bleached blond"; "" for his own)
    std::array<float, 3> colour; // linear, like CharacterLook::hair
    int price;
};
const std::vector<HairDyeDef>& hairDyeTable(); // 0: his own colour
// How much of the dye is still on him (0..1): the share of the hair's length
// that hasn't grown in since (top of the head).
float dyeLeft(float topCm, float grownCm);

// What a barber can do with what's there: for each region, the style's length
// if there's enough hair, or what's there (it can't be made longer).
// Returns how many cm short the longest-needed region is (0: the cut works).
float cutTo(std::array<float, kHairRegions>& hair, const HairStyleDef& style);
float trimTo(std::array<float, kBeardRegions>& beard, const BeardStyleDef& style);

// How far the hair has grown out of its cut: 0 fresh .. 1 the cut is gone.
float grownOut(const std::array<float, kHairRegions>& hair, const HairStyleDef& style);

// The plain words for what's on his head and face now, for witnesses and the
// HUD: "short dark hair, a fading high fade", "stubble", "a full beard".
std::string hairWords(const std::array<float, kHairRegions>& hair, int style);
std::string beardWords(const std::array<float, kBeardRegions>& beard, int style);

} // namespace sandbox::body
