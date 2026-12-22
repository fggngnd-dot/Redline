#pragma once
// Printed things inside the hand-built places: menu boards, product
// packaging, posters, notices, banknotes, safe-deposit doors, framed
// pictures, a TV picture. Every brand is a parody (vvslov's rule). They are
// painted once at startup, with the sign fonts, into one texture sheet.

#include <glm/vec2.hpp>
#include <redline/Textures.h>

namespace sandbox {

enum class ArtId : int {
    // Portly's Italian Beef
    MenuBeef, MenuDogs, MenuSides, PortlysPoster, PennantGrubs, PennantBores, PennantStox, PennantBullies,
    // 7-Elevated
    SlurrpeePoster, LottoPoster, Open24, NoLoitering, AtmSign, CigaretteRack, HotDogPoster,
    // Product labels (front of a box, bag, can or bottle)
    LabelLazys, LabelDoritnos, LabelCheatos, LabelPringgles, LabelSnackers, LabelMMmm, LabelKitKot, LabelTwinkles,
    LabelColada, LabelPepsy, LabelDooom, LabelPepperoni, LabelRedBully, LabelAquafinal, LabelGatoraid, LabelMonstrous,
    LabelCereal, LabelDetergent, LabelMotorOil, LabelBread,
    // Union Lake Bank
    ChasedLogo, BankPosterLoans, BankPosterChecking, Teller1, Teller2, Teller3, Teller4, StaffOnly, VaultSign,
    DepositBoxes, CashBand, CashTop,
    // Homes
    ForSale, Sold, ReservedUnit2, HouseNumber, PaintingA, PaintingB, PaintingC, TvPicture, Calendar,
    Count
};

struct ArtRef {
    int layer = -1;             // texture layer (-1: textures off or not made)
    glm::vec2 uv0{0.0f}, uv1{1.0f}; // corners on the sheet: top left, bottom right
    float aspect = 1.0f;        // width / height
};

// Paints the sheet and adds it to the texture library (call once, at startup,
// after registerSigns and before the library is built).
void registerPlaceArt(redline::TextureLibrary& library);
const ArtRef& placeArt(ArtId id);

// The label art for a product on a shelf (cycles through the labels by index).
ArtId productLabel(int index);
constexpr int kProductLabelCount = int(ArtId::LabelBread) - int(ArtId::LabelLazys) + 1;

} // namespace sandbox
