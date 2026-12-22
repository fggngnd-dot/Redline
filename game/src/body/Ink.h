#pragma once
// Tattoo flash (LB3): every design a Shy Town parlour can put on Teo, where
// it's drawn in the atlas pages (tools/characters/build_tattoos.py), which
// spots it suits, what it costs and how a witness would put it into words.
//
// Designs 0-8 are the original C6 sheet (their ids are in old saves, so they
// never move); new ones are only ever appended. Knuckle words go on the
// knuckles alone, one word a hand. Scars and the red skin round fresh ink are
// drawn from the same atlas but are not designs: see the kScar / kFresh ids.

#include "body/Body.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::body {

enum class InkStyle : int { Traditional, BlackAndGrey, Japanese, Blackwork, FineLine, Lettering, ShyTown, Knuckles, Count };
const char* inkStyleName(InkStyle s);

enum class InkSize : int { Small, Medium, Large, Count };
const char* inkSizeName(InkSize s);
float inkSizeScale(InkSize s);    // how big against the spot's own size (0.72 / 1 / 1.3)
float inkSizePrice(InkSize s);    // price multiplier

// Groups of spots, as bits (1 << BodySpot).
constexpr uint32_t spotBit(BodySpot s) { return 1u << uint32_t(s); }
extern const uint32_t kSpotsSmall;   // face, behind the ear, throat, neck, hands
extern const uint32_t kSpotsLimbs;   // arms, forearms, legs, thighs
extern const uint32_t kSpotsTorso;   // chest, back, stomach, ribs
extern const uint32_t kSpotsKnuckles;

struct TattooDesignDef {
    const char* name;  // menu + save-friendly ("Koi fish")
    const char* word;  // a witness: "a koi fish"
    InkStyle style;
    int page;          // atlas page 0-3 (0 = the C6 sheet)
    int cell;          // 0-11 on pages 1-3 (0-7 on page 0); -1 = the band; knuckles: 0-3 = the word strip
    int price;         // dollars at medium size
    uint32_t spots;    // where it can go
    float distinct;    // how much it sticks in a witness's mind (0..1)
};
const std::vector<TattooDesignDef>& tattooTable();
int findTattoo(const char* name); // -1 if none
bool tattooFits(int design, BodySpot spot);
bool isKnuckleWord(int design);

// Atlas ids that are not designs (only the game's renderer sees them).
constexpr int kFreshInk = 1000;          // the sore red skin round new ink
constexpr int kScarBase = 1001;          // + int(ScarKind)

// A flash set: several designs in one sitting, 15% off.
struct FlashSet {
    const char* name;
    struct Piece { const char* design; BodySpot spot; InkSize size; };
    std::vector<Piece> pieces;
};
const std::vector<FlashSet>& flashSets();
int flashSetPrice(const FlashSet& s);

// Menu options for ItemId::Tattoo pack the design, the spot and the size;
// option < 256 is the old form (design only: the next free spot).
int tattooOption(int design, BodySpot spot, InkSize size, int tiltDegrees = 0);
struct TattooOrder { int design = 0; BodySpot spot = BodySpot::Count; InkSize size = InkSize::Medium; float tilt = 0.0f; };
TattooOrder decodeTattooOption(int option);
int tattooPrice(int design, InkSize size);

// Fresh ink heals over three game days (red and sore, glossy with ointment).
constexpr float kInkHealHours = 72.0f;

} // namespace sandbox::body
