#pragma once
// The game's texture layers: photo-scanned materials (Poly Haven, CC0, already
// downloaded for Redline) and everything printed, painted by LookFelts.cpp,
// LookPrint.cpp and LookRoom.cpp.
#include "Layout.h"
#include "Paint.h"

namespace deck {

struct Look {
    // Photo-scanned
    int panelling = -1, parquet = -1, marble = -1, leather = -1, wool = -1, darkWood = -1, plaster = -1, steel = -1, floorPlate = -1;
    // Painted
    int carpet = -1, baize = -1, lacquer = -1, frieze = -1, curtain = -1, brass = -1;
    int roulette = -1, craps = -1, blackjack = -1, wheelRing = -1;
    int cards = -1, chips = -1, reels = -1, dice = -1, coin = -1, signs = -1, clinometer = -1, paytable = -1;
};
// Adds every layer. Call once, before TextureLibrary::build.
void registerLook(redline::TextureLibrary& lib);
const Look& look();

// Where a card, chip face or sign sits in its atlas: (u0, v0, u1, v1), v down.
glm::vec4 cardUv(int index);
glm::vec4 chipUv(int denomIndex);
// The reel art: six columns, two to a reel (stops 0-10, then 11-21).
glm::vec4 reelUv(int reel, int stop);
// Printed signs, by name ("cashier", "crew", "ballast", "limits"...).
glm::vec4 signUv(const std::string& name, float* aspect = nullptr);

namespace art {
inline constexpr glm::vec3 kNavy = rgb(0x0b1c2c), kTeal = rgb(0x11464b), kGold = rgb(0xc9a24d), kCream = rgb(0xefe3c8), kCoral = rgb(0xc4523a),
                           kOxblood = rgb(0x5a1418), kInk = rgb(0x15161a), kRed = rgb(0xb01621), kBaize = rgb(0x0d5a43);
struct Fonts {
    redline::Font deco, slab, sans, script;
    Fonts();
};
int rouletteFelt(redline::TextureLibrary& lib, const Fonts& f);
int crapsFelt(redline::TextureLibrary& lib, const Fonts& f);
int blackjackFelt(redline::TextureLibrary& lib, const Fonts& f);
int wheelRing(redline::TextureLibrary& lib, const Fonts& f);
int cardAtlas(redline::TextureLibrary& lib, const Fonts& f);
int chipAtlas(redline::TextureLibrary& lib, const Fonts& f);
int reelArt(redline::TextureLibrary& lib);
int paytable(redline::TextureLibrary& lib, const Fonts& f);
int coinFace(redline::TextureLibrary& lib, const Fonts& f);
int diceFaces(redline::TextureLibrary& lib);
int clinometer(redline::TextureLibrary& lib, const Fonts& f);
int signSheet(redline::TextureLibrary& lib, const Fonts& f);
int carpet(redline::TextureLibrary& lib);
int frieze(redline::TextureLibrary& lib);
} // namespace art

} // namespace deck
