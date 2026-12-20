#pragma once
// Piercings and jewelry (LB4): what Teo can have put through his skin at a
// tattoo parlour or buy at Jewelers Throw, what it's made of, what it costs
// and how a witness puts it. How it hangs and swings is looks/JewelryRig.h.
//
// Ids only ever grow at the end (they're in saves as "body jewel" lines).

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::body {

enum class JewelPiece : int {
    // Piercings (through the skin; the parlours do them, a fresh one heals in two days).
    LobeStudL, LobeStudR, LobeHoopL, LobeHoopR, HelixHoopR, BrowBar, NoseStud, NoseRing, Septum, LipRing,
    // Jewelry (worn: on and off any time).
    CubanChain, RopeChain, TagChain, Watch, PinkyRing, SignetRing, ChainBracelet,
    Count
};
constexpr int kJewelPieces = int(JewelPiece::Count);

enum class JewelMetal : int { Gold, Silver, Black, Count };
const char* jewelMetalName(JewelMetal m);

struct JewelDef {
    const char* name;     // "Cuban link chain"
    const char* word;     // a witness: "a chain"
    bool piercing;        // through the skin
    bool face;            // shows on the face (sticks in a witness's mind)
    int price;            // dollars, in silver (gold x4, black steel x0.6)
    int slot;             // pieces sharing a slot replace each other (the left lobe takes one thing)
    float distinct;       // how much a witness remembers it
};
const std::vector<JewelDef>& jewelTable();
const JewelDef& jewelDef(JewelPiece p);
int jewelPrice(JewelPiece p, JewelMetal m);
std::string jewelName(JewelPiece p, JewelMetal m); // "gold Cuban link chain"

struct Jewel {
    JewelPiece piece = JewelPiece::CubanChain;
    JewelMetal metal = JewelMetal::Gold;
    float ageHours = 1e6f; // piercings: game hours since the needle (fresh under 48)
    bool fresh() const { return ageHours < 48.0f; }
};

// Menu options for ItemId::Jewel / ItemId::Piercing / ItemId::TakeOff: piece | metal << 8.
inline int jewelOption(JewelPiece p, JewelMetal m) { return int(p) | int(m) << 8; }
inline JewelPiece jewelOptionPiece(int option) { return JewelPiece(option & 0xFF); }
inline JewelMetal jewelOptionMetal(int option) { return JewelMetal((option >> 8) & 3); }

} // namespace sandbox::body
