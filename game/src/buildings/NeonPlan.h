#pragma once
// Where Shy Town's neon goes: every glass-tube sign in the city, as data.
//
// Real neon is bent from 8-15 mm glass tube over a full-size pattern, held
// 4-8 cm off its backing on glass stand-offs, with the jumps between letters
// blacked out with paint. Each tube is one colour: clear glass filled with
// neon (red-orange) or argon and mercury (blue), or a phosphor coat inside the
// glass on an argon tube (pink, gold, green, turquoise, white...). Signs come
// in a handful of forms, and this file picks the form, the words, the colours
// and the condition of every one:
//
//   Fascia   the name across the shopfront, above the windows
//   Window   a small sign hung inside the glass: OPEN, COLD BEER, ATM...
//   Blade    a projecting sign, out from the wall over the pavement, read up
//            and down the street (bars, hotels, Lantern Quarter's whole street)
//   Marquee  a theatre's canopy: the name in big tubes, chaser bulbs, a bill
//   Rooftop  big letters on a steel frame on a roof, read from blocks away
//
// Each district has its own character (NeonStyle): the Upturn theatre row in
// gold and pink serif letters, Lantern Quarter's red and gold blades, Gold
// Shore's nightlife strip glowing pink and violet end to end, the South Side
// arterials' liquor and pawn shops in plain red and blue capitals, some of them
// half dead. Every name is Shy Town's own.
//
// The engine draws the tubes (redline/Neon.h); signs are built from these spots.
#include "World.h"
#include "buildings/Catalog.h"

#include <glm/glm.hpp>
#include <redline/Neon.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::buildings {

// What the sign is for (the business behind it).
enum class NeonBiz : uint8_t {
    Open,        // just a window OPEN sign
    CornerStore,
    Diner,
    Tavern,      // the neighbourhood corner tap
    Bar,         // a cocktail bar
    Lounge,      // a cocktail lounge or club
    Club,
    Liquor,
    Pawn,
    Tattoo,
    Barber,
    Laundromat,
    Pizzeria,
    Bakery,
    Pharmacy,
    Takeout,     // noodles, tacos, chicken: by district
    Boutique,
    Hardware,
    Motel,
    Hotel,
    Theatre,
    Ballroom,
    Advert,      // a rooftop advertisement on its frame
    Count
};
const char* neonBizName(NeonBiz biz);

enum class NeonMount : uint8_t { Fascia, Window, Blade, Marquee, Rooftop, Count };
const char* neonMountName(NeonMount mount);

// One sign. The frame is on the wall face at the sign's centre: `along` reads
// left to right as you face it from the street, `out` points at you, up is +Y.
struct NeonSpot {
    NeonBiz biz = NeonBiz::Open;
    NeonMount mount = NeonMount::Fascia;
    std::string text;          // the main line
    std::string sub;           // a smaller second line ("COCKTAILS", "VACANCY"), may be empty
    redline::neon::Lettering lettering = redline::neon::Lettering::Block;
    redline::neon::Gas gas = redline::neon::Gas::Neon;    // the letters
    redline::neon::Gas accent = redline::neon::Gas::Neon; // border, arrow, second line
    redline::neon::State state = redline::neon::State::On;
    redline::neon::Backing backing = redline::neon::Backing::None;
    glm::vec3 centre{0.0f};    // world, on the wall face (the tubes stand 4-8 cm in front)
    glm::vec3 along{1.0f, 0.0f, 0.0f};
    glm::vec3 out{0.0f, 0.0f, 1.0f};
    float capHeight = 0.4f;    // metres
    float maxWidth = 3.0f;     // the letters fit inside this
    bool border = false;       // a tube round the edge
    bool arrow = false;        // a pointing arrow (motels, bars down the side street)
    bool martini = false;      // a cocktail glass
    bool star = false;
    bool chaser = false;       // marquee bulbs running round
    bool blinks = false;       // a blinking word (OPEN, VACANCY)
    bool vertical = false;     // blades: letters stacked top to bottom (theatres, hotels) instead of across
    glm::vec3 cabinet{0.05f};  // the painted sheet metal of a box, blade or marquee (linear rgb)
    float onHour = 18.0f, offHour = 2.0f; // equal = always on
    int lot = -1;              // index into the block's lots
};

// The built parts that carry the bigger signs (the engine draws only tubes and thin backings):
// marquee canopies with their bulb-lit soffits and letter boards, blade cabinets on brackets,
// rooftop sign frames with a catwalk. Sizes, in the spot's frame (x along, y up, z out):
struct NeonBuild {
    static constexpr float marqueeDepth = 3.4f;  // how far a canopy reaches over the pavement
    static constexpr float marqueeY0 = 4.3f;     // its underside, above the doors
    static constexpr float marqueeY1 = 5.3f;     // the top of its letter board
    static constexpr float crownH = 1.3f;        // the name band standing on its front edge
    static constexpr float bladeGap = 0.3f;      // blades stand this far off the wall on their brackets
    static constexpr float bladeDepth = 0.36f;   // a blade cabinet's thickness
    static constexpr float roofFrameUp = 0.6f;   // a rooftop sign's letters start this high above the roof
};

// A district's neon character.
struct NeonStyle {
    const char* district = "";     // shytown::districts() id, "" = the default for its kind
    float shopSigns = 0.5f;        // chance a ground-floor business has a lit sign at all
    float blades = 0.1f;           // chance it's a projecting blade (else across the fascia)
    float windowSigns = 0.6f;      // chance of an extra small window sign
    float failing = 0.06f;         // share of signs with a dying or flickering tube
    float rooftops = 0.0f;         // chance a tall building carries a rooftop sign
    float theatres = 0.0f;         // chance a big street-front building is a theatre or ballroom
    float nightlife = 0.0f;        // chance a shop unit is a bar, lounge or club instead
    float motels = 0.0f;           // chance a low building on a wide lot is a motel
    float strip = 0.0f;            // 0..1, how much of a neon strip it is: bigger blades, tall stacked
                                   // club signs, signs upstairs too (Gold Shore and Lantern Quarter = 1)
    redline::neon::Gas palette[4] = {redline::neon::Gas::Neon, redline::neon::Gas::Argon, redline::neon::Gas::Green,
                                     redline::neon::Gas::Gold};
    redline::neon::Lettering lettering = redline::neon::Lettering::Block;
};
const NeonStyle& neonStyle(const BlockPlan& block);

// Every neon sign on a city block, the same every run.
std::vector<NeonSpot> neonSpots(const BlockPlan& block);

// Where a sign's letters sit (their centre, world): on the marquee's crown, on a blade's face
// (side = +1 / -1 for the two faces), on a roof frame, or on the wall / behind the glass.
glm::vec3 neonFaceCentre(const NeonSpot& s, int side = 1);

// The engine signs for a spot (blades give two, one per face), lifted to street level baseY.
std::vector<redline::neon::Sign> neonSigns(const NeonSpot& s, float baseY);

} // namespace sandbox::buildings

namespace redline { class MeshBuilder; }

namespace sandbox::buildings {

// Builds the marquees, blade cabinets and rooftop frames of a block's signs (near detail).
// `skipLot` leaves out lots that are gone (blown up, fallen down).
void neonStructures(redline::MeshBuilder& mb, const BlockPlan& block, float baseY, bool (*skipLot)(uint64_t seed));

} // namespace sandbox::buildings
