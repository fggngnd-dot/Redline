#include "buildings/NeonPlan.h"

#include "Random.h"
#include "ShyTown.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sandbox::buildings {

using redline::neon::Backing;
using redline::neon::Gas;
using redline::neon::Lettering;
using redline::neon::State;

namespace {

constexpr float kGroundH = 4.2f; // as WorldMeshes: the shop floor
constexpr float kFloorH = 3.4f;
constexpr float kStandOff = 0.06f; // tubes stand 4-8 cm proud of the wall

// ---- District characters ----------------------------------------------------

NeonStyle style(const char* id, float shop, float blade, float window, float failing, float roof, float theatre,
                float night, float motel, Gas a, Gas b, Gas c, Gas d, Lettering l)
{
    NeonStyle s;
    s.district = id;
    s.shopSigns = shop;
    s.blades = blade;
    s.windowSigns = window;
    s.failing = failing;
    s.rooftops = roof;
    s.theatres = theatre;
    s.nightlife = night;
    s.motels = motel;
    s.palette[0] = a;
    s.palette[1] = b;
    s.palette[2] = c;
    s.palette[3] = d;
    s.lettering = l;
    return s;
}

std::vector<NeonStyle> withStrips(std::vector<NeonStyle> list)
{
    // How much of a strip each district is (see NeonStyle::strip).
    static const struct { const char* id; float strip; } strips[] = {
        {"upturn", 0.7f},
        {"lantern", 1.0f},
        {"gold", 1.0f},
        {"wicker", 0.8f},
        {"ivy", 0.6f},
        {"villita", 0.5f},
        {"pilsner", 0.5f},
        {"mile", 0.3f},
        {"ring", 0.3f},
        {"rivermark", 0.6f},
        {"bronze", 0.2f},
        {"midway", 0.2f},
        {"westgate", 0.2f},
    };
    for (NeonStyle& s : list)
        for (const auto& e : strips)
            if (std::strcmp(s.district, e.id) == 0)
                s.strip = e.strip;
    return list;
}

const std::vector<NeonStyle>& styles()
{
    // Shy Town's own neon map. The busiest: the Upturn theatre and ballroom
    // row, Lantern Quarter, Gold Shore's nightlife strip and Wicker Row's bars.
    static const std::vector<NeonStyle> list = withStrips({
        // Upturn: grand old marquees, ballrooms, jazz rooms. Gold and pink serifs.
        style("upturn", 0.85f, 0.35f, 0.7f, 0.05f, 0.12f, 0.16f, 0.35f, 0.0f, Gas::Gold, Gas::Pink, Gas::White, Gas::Neon,
              Lettering::Roman),
        // Lantern Quarter: a street of blades, red neon and gold, turquoise for the tea rooms.
        style("lantern", 0.95f, 0.7f, 0.8f, 0.06f, 0.05f, 0.02f, 0.25f, 0.0f, Gas::Neon, Gas::Gold, Gas::Turquoise, Gas::Green,
              Lettering::Block),
        // Gold Shore: the late-night strip, pink, violet and ice blue script.
        style("gold", 0.9f, 0.3f, 0.75f, 0.03f, 0.15f, 0.04f, 0.6f, 0.0f, Gas::Pink, Gas::Purple, Gas::IceBlue, Gas::White,
              Lettering::Script),
        // Wicker Row: dive bars, tattoo parlours, record shops; black light and pink, some half dead.
        style("wicker", 0.85f, 0.25f, 0.8f, 0.14f, 0.0f, 0.02f, 0.45f, 0.0f, Gas::Pink, Gas::Uv, Gas::Turquoise, Gas::Neon,
              Lettering::Script),
        // Ivy Heights: sports bars and taverns round the ballpark streets, beer signs in every window.
        style("ivy", 0.7f, 0.2f, 0.9f, 0.07f, 0.02f, 0.01f, 0.4f, 0.0f, Gas::Neon, Gas::Argon, Gas::Green, Gas::Gold,
              Lettering::Block),
        // La Villita and Pilsner: taquerias, panaderias, taverns; green, pink and red script.
        style("villita", 0.8f, 0.2f, 0.8f, 0.08f, 0.0f, 0.01f, 0.2f, 0.0f, Gas::Green, Gas::Pink, Gas::Neon, Gas::Gold,
              Lettering::Script),
        style("pilsner", 0.75f, 0.2f, 0.75f, 0.08f, 0.0f, 0.01f, 0.25f, 0.0f, Gas::Neon, Gas::Green, Gas::Gold, Gas::Pink,
              Lettering::Script),
        // The Mile and The Ring: hotels on the skyline, steakhouses and theatres at street level, white and gold.
        style("mile", 0.55f, 0.3f, 0.4f, 0.02f, 0.3f, 0.06f, 0.2f, 0.0f, Gas::White, Gas::Gold, Gas::IceBlue, Gas::Neon,
              Lettering::Roman),
        style("ring", 0.5f, 0.3f, 0.35f, 0.02f, 0.25f, 0.08f, 0.15f, 0.0f, Gas::White, Gas::Gold, Gas::Neon, Gas::IceBlue,
              Lettering::Roman),
        // Rivermark: lofts turned bars and clubs, turquoise and violet.
        style("rivermark", 0.7f, 0.25f, 0.6f, 0.04f, 0.1f, 0.03f, 0.45f, 0.0f, Gas::Turquoise, Gas::Purple, Gas::White, Gas::Pink,
              Lettering::Block),
        // The South and West Side arterials: liquor, pawn, chicken and fish, plain capitals, the tired ones flickering.
        style("bronze", 0.75f, 0.15f, 0.85f, 0.18f, 0.0f, 0.01f, 0.1f, 0.08f, Gas::Neon, Gas::Argon, Gas::Green, Gas::Gold,
              Lettering::Block),
        style("midway", 0.75f, 0.15f, 0.85f, 0.16f, 0.0f, 0.02f, 0.1f, 0.06f, Gas::Neon, Gas::Argon, Gas::Gold, Gas::Green,
              Lettering::Block),
        style("westgate", 0.7f, 0.15f, 0.8f, 0.15f, 0.0f, 0.02f, 0.12f, 0.05f, Gas::Neon, Gas::Argon, Gas::Green, Gas::Pink,
              Lettering::Block),
    });
    return list;
}

const NeonStyle& kindDefault(DistrictKind k)
{
    // The rest of the city by its kind: neighbourhood corner taps, motels and diners out on the edge.
    static const NeonStyle neighbour = style("", 0.6f, 0.15f, 0.75f, 0.1f, 0.0f, 0.01f, 0.18f, 0.03f, Gas::Neon, Gas::Argon,
                                             Gas::Green, Gas::Gold, Lettering::Script);
    static const NeonStyle midrise = style("", 0.6f, 0.2f, 0.6f, 0.06f, 0.06f, 0.03f, 0.22f, 0.0f, Gas::Neon, Gas::White,
                                           Gas::Pink, Gas::Argon, Lettering::Block);
    static const NeonStyle downtown = style("", 0.45f, 0.3f, 0.35f, 0.02f, 0.2f, 0.04f, 0.15f, 0.0f, Gas::White, Gas::Gold,
                                            Gas::IceBlue, Gas::Neon, Lettering::Roman);
    static const NeonStyle edge = style("", 0.45f, 0.2f, 0.7f, 0.2f, 0.0f, 0.0f, 0.08f, 0.15f, Gas::Neon, Gas::Argon,
                                        Gas::Green, Gas::Gold, Lettering::Block);
    switch (k) {
    case DistrictKind::Downtown: return downtown;
    case DistrictKind::Midrise: return midrise;
    case DistrictKind::Neighbour: return neighbour;
    default: return edge;
    }
}

// ---- Names: every one Shy Town's own ----------------------------------------

template <size_t N>
const char* pickName(Random& rng, const char* const (&list)[N])
{
    return list[rng.range(0, int(N) - 1)];
}

const char* const kDiners[] = {"DINER", "EAT", "Gristle's", "The Greasy Fork", "Night Owl Diner", "Short Stack",
                               "Midnight Skillet", "Hash House", "Sunny Side", "Lunch-O-Matic", "The Blue Plate",
                               "Bottomless Cup"};
const char* const kTaverns[] = {"TAVERN", "Corner Tap", "The Lager Lout", "Polka Dot Tap", "Sully's", "The Wet Whistle",
                                "Last Stop Tap", "The Broken Stool", "Bottom Shelf", "Kowal's Tap", "The Leaky Keg"};
const char* const kBars[] = {"COCKTAILS", "The Rusty Nail", "Last Call", "Dew Drop Out", "The Hangover", "Shady's",
                             "The Tipsy Pigeon", "Happy Hour", "The Pickled Liver", "No Regrets", "Bad Decisions"};
const char* const kLounges[] = {"The Low Light", "Moonlight Lounge", "Sapphire Room", "The Smoky Sax", "Velvet Hour",
                                "The Gilded Lily", "Nightcap", "The Starling Room", "Blue Hour"};
const char* const kClubs[] = {"VOLT", "HYPNOS", "AFTERGLOW", "STROBE", "BASSMENT", "SUBZERO", "INSOMNIA", "ECHO",
                              "VELVET RUIN", "PULSE", "NOCTURNE", "STATIC"};
const char* const kLiquor[] = {"LIQUORS", "LIQUOR", "Booze Barn", "Liquid Courage", "Spirits & Sorrows",
                               "The Bottle Shop", "Discount Liquor", "Corner Liquors", "Bottoms Up"};
const char* const kPawn[] = {"PAWN", "Pawn Again", "Hock Shop", "Gold & Regret", "Cash 4 Junk", "Second Chances Pawn"};
const char* const kTattoo[] = {"TATTOO", "Ink Or Swim", "Needle Point", "Regret Ink", "Skin Deep", "Black Lung Tattoo"};
const char* const kBarbers[] = {"BARBER", "Clip Joint", "Shear Madness", "Fade Away", "Sharp Edges"};
const char* const kLaundry[] = {"LAUNDROMAT", "Suds City", "Spin Cycle", "Wash & Fold", "Lint Trap"};
const char* const kPizza[] = {"PIZZA", "Deep Dish Dan's", "Slice Of Life", "Crust Fund", "Pie Hole", "Za Za's"};
const char* const kBakery[] = {"BAKERY", "Rise & Grind", "Panaderia La Estrella", "Kolache Korner", "Flour Power"};
const char* const kPharmacy[] = {"PHARMACY", "DRUGS", "Pill Hill Drugs", "Kwik Kure"};
const char* const kHardware[] = {"HARDWARE", "Nuts & Bolts", "Handy Andy's"};
const char* const kBoutique[] = {"Threadbare", "Second Skin", "Hand Me Up", "Velvet Rag", "Dressed To Kill"};
const char* const kStores[] = {"FOOD & LIQUOR", "MINI MART", "Kwik Pik", "Lucky Corner", "Shop & Go", "Grab N Dash"};
const char* const kMotels[] = {"Starlite Motor Inn", "No-Tell Motel", "Sleepy Hollow Inn", "The Wayward Inn",
                               "Snooze Inn", "Lakeview Motel", "Crossroads Motel", "Moonglow Motor Lodge"};
const char* const kHotels[] = {"HOTEL", "HOTEL KASKAW", "THE GRAND SHY", "HOTEL CROOK", "THE LAKESIDE", "HOTEL LAKEFRONT",
                               "THE CARDINAL", "HOTEL ASTORIAN"};
const char* const kTheatres[] = {"THE REGALIA", "THE MARQUIS", "THE PARAMOUNTAIN", "THE UPTURN", "THE BIJOU",
                                 "THE ORPHIC", "THE GRAND VELVET", "THE LUXOR LAKE"};
const char* const kBallrooms[] = {"STARLIGHT BALLROOM", "MOONBEAM BALLROOM", "THE AURORA", "GLASS SLIPPER BALLROOM"};
const char* const kNoodles[] = {"Lucky Noodle", "Jade Garden", "Wok This Way", "Red Lantern", "Double Happiness",
                                "Golden Bowl", "Dim Sum Fun", "Noodle Doodle"};
const char* const kTacos[] = {"Tacos Locos", "Taqueria La Villita", "El Gordo Feliz", "Taco Loco", "La Esquina",
                              "Tortas Tito"};
const char* const kChicken[] = {"CHICKEN & FISH", "Wing Ding", "Fry Daddy's", "Crispy Crook", "Hot Box"};
const char* const kAdverts[] = {"DRINK LAKEBRAU", "KASKAW LAGER", "SHY LITE", "CROOK COUNTY PILS", "THE DAILY SHY",
                                "KSHY RADIO", "LOOP DE LOOP SODA", "FIZZWHIZ", "WHEELIE'S SAVINGS", "OLD GRUDGE"};
// Upstairs: the businesses over the shops that light their windows too.
const char* const kUpstairs[] = {"PSYCHIC", "PALM READING", "POOL", "BILLIARDS", "KARAOKE", "DANCE", "HAIR & NAILS",
                                 "TATTOO", "LIVE MUSIC", "JAZZ", "BOXING", "ROOMS", "DENTIST", "LAWYER", "TAILOR"};
// Window signs: the small stuff behind the glass.
const char* const kBeers[] = {"Lakebrau", "Kaskaw Lager", "Crook County Pils", "Shy Lite", "Old Grudge"};

const char* bizName(Random& rng, NeonBiz biz, const char* district)
{
    const bool lantern = std::strcmp(district, "lantern") == 0;
    const bool villita = std::strcmp(district, "villita") == 0 || std::strcmp(district, "pilsner") == 0;
    switch (biz) {
    case NeonBiz::Diner: return pickName(rng, kDiners);
    case NeonBiz::Tavern: return pickName(rng, kTaverns);
    case NeonBiz::Bar: return pickName(rng, kBars);
    case NeonBiz::Lounge: return pickName(rng, kLounges);
    case NeonBiz::Club: return pickName(rng, kClubs);
    case NeonBiz::Liquor: return pickName(rng, kLiquor);
    case NeonBiz::Pawn: return pickName(rng, kPawn);
    case NeonBiz::Tattoo: return pickName(rng, kTattoo);
    case NeonBiz::Barber: return pickName(rng, kBarbers);
    case NeonBiz::Laundromat: return pickName(rng, kLaundry);
    case NeonBiz::Pizzeria: return pickName(rng, kPizza);
    case NeonBiz::Bakery: return pickName(rng, kBakery);
    case NeonBiz::Pharmacy: return pickName(rng, kPharmacy);
    case NeonBiz::Hardware: return pickName(rng, kHardware);
    case NeonBiz::Boutique: return pickName(rng, kBoutique);
    case NeonBiz::CornerStore: return pickName(rng, kStores);
    case NeonBiz::Takeout:
        return lantern ? pickName(rng, kNoodles) : villita ? pickName(rng, kTacos) : pickName(rng, kChicken);
    case NeonBiz::Motel: return pickName(rng, kMotels);
    case NeonBiz::Hotel: return pickName(rng, kHotels);
    case NeonBiz::Theatre: return pickName(rng, kTheatres);
    case NeonBiz::Ballroom: return pickName(rng, kBallrooms);
    default: return "OPEN";
    }
}

// The second line and the little extras each kind of business puts up.
const char* bizSub(Random& rng, NeonBiz biz)
{
    switch (biz) {
    case NeonBiz::Diner: return rng.chance(0.5f) ? "OPEN 24 HRS" : "BREAKFAST ALL DAY";
    case NeonBiz::Tavern: return rng.chance(0.5f) ? "COLD BEER" : "ON TAP";
    case NeonBiz::Bar: return "COCKTAILS";
    case NeonBiz::Lounge: return rng.chance(0.5f) ? "LIVE MUSIC" : "COCKTAILS";
    case NeonBiz::Liquor: return "BEER  WINE  SPIRITS";
    case NeonBiz::Pawn: return "WE BUY GOLD";
    case NeonBiz::Tattoo: return "WALK-INS";
    case NeonBiz::CornerStore: return "ATM  LOTTO";
    case NeonBiz::Motel: return "VACANCY";
    case NeonBiz::Laundromat: return "OPEN 24 HRS";
    case NeonBiz::Takeout: return "CARRY OUT";
    default: return "";
    }
}

// Which form of lettering suits a kind of business (else the district's own).
Lettering bizLettering(NeonBiz biz, Lettering district, Random& rng)
{
    switch (biz) {
    case NeonBiz::Diner:
    case NeonBiz::Lounge:
    case NeonBiz::Bakery:
    case NeonBiz::Boutique: return Lettering::Script;
    case NeonBiz::Liquor:
    case NeonBiz::Pawn:
    case NeonBiz::Pharmacy:
    case NeonBiz::Hardware:
    case NeonBiz::Laundromat:
    case NeonBiz::Club: return Lettering::Block;
    case NeonBiz::Theatre:
    case NeonBiz::Ballroom:
    case NeonBiz::Hotel: return Lettering::Roman;
    default: return rng.chance(0.65f) ? district : Lettering::Script;
    }
}

// The usual colour for a kind of business, else one from the district's palette.
Gas bizGas(NeonBiz biz, const NeonStyle& s, Random& rng)
{
    const Gas own = s.palette[rng.range(0, 3)];
    if (rng.chance(0.55f))
        return own;
    switch (biz) {
    case NeonBiz::Liquor:
    case NeonBiz::Pawn:
    case NeonBiz::Takeout: return Gas::Neon;
    case NeonBiz::Pharmacy:
    case NeonBiz::Laundromat: return Gas::Argon;
    case NeonBiz::Club: return rng.chance(0.5f) ? Gas::Purple : Gas::Uv;
    case NeonBiz::Lounge: return Gas::Turquoise;
    case NeonBiz::Tattoo: return Gas::Pink;
    case NeonBiz::Diner: return rng.chance(0.5f) ? Gas::Neon : Gas::Turquoise;
    case NeonBiz::Motel: return Gas::Neon;
    default: return own;
    }
}

bool nightlife(NeonBiz b)
{
    return b == NeonBiz::Bar || b == NeonBiz::Lounge || b == NeonBiz::Club || b == NeonBiz::Tavern;
}

// ---- Geometry ---------------------------------------------------------------

struct Face {
    int side = 0;            // 0 -Z, 1 +Z, 2 -X, 3 +X (the lot's wall on that side)
    glm::vec3 a{0.0f}, b{0.0f}; // the wall's ends at street level, left to right seen from outside
    glm::vec3 out{0.0f};
    float length = 0.0f;
};

Face faceOf(const Lot& lot, int side)
{
    Face f;
    f.side = side;
    switch (side) {
    case 0: f.out = {0, 0, -1}; f.a = {lot.x1, 0, lot.z0}; f.b = {lot.x0, 0, lot.z0}; break;
    case 1: f.out = {0, 0, 1}; f.a = {lot.x0, 0, lot.z1}; f.b = {lot.x1, 0, lot.z1}; break;
    case 2: f.out = {-1, 0, 0}; f.a = {lot.x0, 0, lot.z0}; f.b = {lot.x0, 0, lot.z1}; break;
    default: f.out = {1, 0, 0}; f.a = {lot.x1, 0, lot.z1}; f.b = {lot.x1, 0, lot.z0}; break;
    }
    f.length = glm::length(f.b - f.a);
    return f;
}

// Which of a lot's walls face a street: the ones on the outside row of the block's lots
// (the block's sidewalk runs along them).
std::vector<int> streetSides(const BlockPlan& block, const Lot& lot)
{
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (const Lot& l : block.lots) {
        x0 = std::min(x0, l.x0);
        z0 = std::min(z0, l.z0);
        x1 = std::max(x1, l.x1);
        z1 = std::max(z1, l.z1);
    }
    std::vector<int> sides;
    constexpr float eps = 0.6f;
    if (std::abs(lot.z0 - z0) < eps) sides.push_back(0);
    if (std::abs(lot.z1 - z1) < eps) sides.push_back(1);
    if (std::abs(lot.x0 - x0) < eps) sides.push_back(2);
    if (std::abs(lot.x1 - x1) < eps) sides.push_back(3);
    return sides;
}

NeonSpot spotOn(const Face& f, float t, float y, NeonMount mount)
{
    NeonSpot s;
    s.mount = mount;
    const glm::vec3 along = glm::normalize(f.b - f.a);
    s.along = along;
    s.out = f.out;
    s.centre = f.a + along * (f.length * t) + glm::vec3(0, y, 0);
    return s;
}

int floorsOf(const BuildingInfo& info)
{
    return std::max(1, info.floors);
}

float heightOf(const BuildingInfo& info)
{
    return kGroundH + float(floorsOf(info) - 1) * kFloorH + 0.6f;
}

} // namespace

const char* neonBizName(NeonBiz biz)
{
    static const char* names[] = {"open sign", "corner store", "diner", "tavern", "bar", "lounge", "club",
                                  "liquor", "pawn", "tattoo", "barber", "laundromat", "pizzeria", "bakery",
                                  "pharmacy", "takeout", "boutique", "hardware", "motel", "hotel", "theatre",
                                  "ballroom", "advert"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(NeonBiz::Count));
    return names[size_t(biz)];
}

const char* neonMountName(NeonMount mount)
{
    static const char* names[] = {"fascia", "window", "blade", "marquee", "rooftop"};
    return names[size_t(mount)];
}

glm::vec3 neonFaceCentre(const NeonSpot& s, int side)
{
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    switch (s.mount) {
    case NeonMount::Marquee:
        return s.centre + s.out * (NeonBuild::marqueeDepth + 0.05f) + up * (NeonBuild::marqueeY1 + NeonBuild::crownH * 0.5f);
    case NeonMount::Blade: {
        const float reach = s.vertical ? 1.3f : s.maxWidth;
        return s.centre + s.out * (NeonBuild::bladeGap + reach * 0.5f) +
               s.along * (float(side) * (NeonBuild::bladeDepth * 0.5f + 0.05f));
    }
    case NeonMount::Rooftop:
        return s.centre - s.out * 1.15f + up * (NeonBuild::roofFrameUp + s.capHeight * 0.5f);
    default:
        return s.centre;
    }
}

const NeonStyle& neonStyle(const BlockPlan& block)
{
    if (block.district >= 0 && block.district < int(shytown::districts().size())) {
        const char* id = shytown::districts()[size_t(block.district)].id;
        for (const NeonStyle& s : styles())
            if (std::strcmp(s.district, id) == 0)
                return s;
    }
    return kindDefault(block.style);
}

// The business behind a ground-floor shopfront.
// TODO(interiors Business.h): take it from businessAt(info.plan, 0) once that lands, so the
// sign always names the shop inside. Until then, the shop lots' own kind, and for the
// flats-over-shops a pick by the district.
static NeonBiz groundFloorBusiness(const Lot& lot, const BuildingInfo& info, const NeonStyle& s, Random& rng)
{
    switch (lot.shop) {
    case ShopKind::Diner: return NeonBiz::Diner;
    case ShopKind::CornerStore: return NeonBiz::CornerStore;
    case ShopKind::Clothing: return NeonBiz::Boutique;
    default: break;
    }
    // Flats over shops have a shop floor; on a strip the walk-ups, apartment blocks and lofts
    // let their ground floors to bars and shops too (a strip is shopfronts end to end).
    const bool stripFront = s.strip >= 0.5f && !info.glass &&
                            (info.use == Use::Walkup || info.use == Use::Apartments || info.use == Use::Loft || info.use == Use::Office ||
                             info.use == Use::Greystone || info.use == Use::TwoFlat);
    if (info.use != Use::MixedUse && !(stripFront && rng.chance(s.strip * 0.85f)))
        return NeonBiz::Count;
    if (rng.chance(s.nightlife)) {
        const float r = rng.unit();
        return r < 0.4f ? NeonBiz::Tavern : r < 0.7f ? NeonBiz::Bar : r < 0.88f ? NeonBiz::Lounge : NeonBiz::Club;
    }
    static const NeonBiz rest[] = {NeonBiz::Liquor, NeonBiz::Pawn, NeonBiz::Tattoo, NeonBiz::Barber, NeonBiz::Laundromat,
                                   NeonBiz::Pizzeria, NeonBiz::Bakery, NeonBiz::Pharmacy, NeonBiz::Takeout,
                                   NeonBiz::Takeout, NeonBiz::Hardware, NeonBiz::CornerStore, NeonBiz::Boutique};
    return rest[rng.range(0, int(sizeof(rest) / sizeof(rest[0])) - 1)];
}

std::vector<NeonSpot> neonSpots(const BlockPlan& block)
{
    std::vector<NeonSpot> spots;
    if (block.kind != BlockKind::Urban || block.district < 0)
        return spots;
    const NeonStyle& st = neonStyle(block);

    for (size_t li = 0; li < block.lots.size(); ++li) {
        const Lot& lot = block.lots[li];
        if (lot.house || lot.utility || lot.fuel || lot.place != PlaceId::None)
            continue;
        const std::vector<int> sides = streetSides(block, lot);
        if (sides.empty())
            continue;
        const BuildingInfo info = catalogEntry(block, lot);
        if (info.use == Use::Yard || info.use == Use::Place || info.use == Use::House)
            continue;
        Random rng(hashOf(lot.seed, 0x4e454f4eu)); // "NEON": its own stream, the buildings' rolls untouched

        // The front: the shop's door side, else the longest street wall.
        int front = sides[0];
        if (lot.shop != ShopKind::None)
            front = lot.facing;
        else
            for (int sd : sides)
                if (faceOf(lot, sd).length > faceOf(lot, front).length)
                    front = sd;
        const Face face = faceOf(lot, front);
        if (face.length < 5.0f)
            continue;

        auto finish = [&](NeonSpot s, NeonBiz biz) {
            s.biz = biz;
            s.lot = int(li);
            if (s.mount == NeonMount::Fascia)
                s.centre += s.out * kStandOff;
            if (s.backing == Backing::Box && s.mount != NeonMount::Fascia) {
                // Blades and marquees are built (neonStructures): the tubes go on their faces.
                static const glm::vec3 paints[] = {{0.02f, 0.02f, 0.02f}, {0.25f, 0.02f, 0.02f}, {0.55f, 0.45f, 0.30f},
                                                   {0.02f, 0.12f, 0.12f}, {0.30f, 0.30f, 0.32f}, {0.06f, 0.03f, 0.12f}};
                s.cabinet = paints[rng.range(0, 5)];
                s.backing = Backing::None;
            }
            if (rng.chance(st.failing))
                s.state = rng.chance(0.55f) ? State::Flicker : (rng.chance(0.75f) ? State::Failing : State::Dead);
            else if (rng.chance(0.04f))
                s.state = State::Buzz;
            spots.push_back(s);
        };

        // Whole buildings first: theatres and ballrooms, hotels, motels.
        const int floors = floorsOf(info);
        if (floors >= 3 && floors <= 8 && face.length >= 16.0f && info.use != Use::OfficeTower &&
            lot.shop == ShopKind::None && rng.chance(st.theatres)) {
            const NeonBiz biz = rng.chance(0.75f) ? NeonBiz::Theatre : NeonBiz::Ballroom;
            NeonSpot m = spotOn(face, 0.5f, 0.0f, NeonMount::Marquee);
            m.text = bizName(rng, biz, st.district);
            m.sub = biz == NeonBiz::Theatre ? (rng.chance(0.5f) ? "TONIGHT" : "NOW SHOWING") : "DANCING NIGHTLY";
            m.lettering = Lettering::Roman;
            m.gas = rng.chance(0.5f) ? Gas::Gold : st.palette[0];
            m.accent = rng.chance(0.5f) ? Gas::Pink : Gas::White;
            m.backing = Backing::Box;
            m.capHeight = 0.9f;
            m.maxWidth = std::min(face.length - 2.0f, 18.0f);
            m.chaser = true;
            m.border = true;
            finish(m, biz);
            // The tall vertical blade above it, read from up and down the street.
            // Starts above the marquee's crown, stops short of the roof.
            const float bladeH = std::clamp(heightOf(info) - 8.0f, 3.5f, 14.0f);
            NeonSpot v = spotOn(face, rng.chance(0.5f) ? 0.2f : 0.8f, 7.0f + bladeH * 0.5f, NeonMount::Blade);
            v.text = m.text;
            v.lettering = Lettering::Block;
            v.gas = m.accent;
            v.accent = m.gas;
            v.backing = Backing::Box;
            v.capHeight = 0.85f;
            v.vertical = true;
            v.maxWidth = bladeH; // a vertical blade's height
            v.chaser = true;
            finish(v, biz);
            continue;
        }
        if (info.use == Use::Hotel || (floors >= 6 && floors <= 11 && rng.chance(st.rooftops))) {
            if (floors <= 11 && rng.chance(info.use == Use::Hotel ? 0.8f : 1.0f)) {
                NeonSpot r = spotOn(face, 0.5f, heightOf(info), NeonMount::Rooftop);
                // A hotel's own name, else a big advertisement on a frame.
                const NeonBiz biz = info.use == Use::Hotel ? NeonBiz::Hotel : NeonBiz::Advert;
                r.text = biz == NeonBiz::Hotel ? bizName(rng, biz, st.district) : pickName(rng, kAdverts);
                r.lettering = rng.chance(0.6f) ? Lettering::Block : Lettering::Roman;
                r.gas = st.palette[rng.range(0, 1)];
                r.accent = st.palette[2];
                r.capHeight = std::clamp(face.length * 0.08f, 1.6f, 3.2f);
                r.maxWidth = face.length * 0.9f;
                r.onHour = 17.0f; // rooftop signs burn all night

                r.offHour = 6.0f;
                finish(r, biz);
            }
            if (info.use == Use::Hotel) {
                NeonSpot b = spotOn(face, 0.15f, 7.5f, NeonMount::Blade);
                b.text = "HOTEL";
                b.vertical = true;
                b.lettering = Lettering::Block;
                b.gas = st.palette[0];
                b.backing = Backing::Box;
                b.capHeight = 0.7f;
                b.maxWidth = 5.0f;
                finish(b, NeonBiz::Hotel);
                continue;
            }
        }
        if (floors <= 3 && face.length >= 18.0f && lot.shop == ShopKind::None && rng.chance(st.motels)) {
            NeonSpot b = spotOn(face, 0.12f, 6.2f, NeonMount::Blade);
            b.text = bizName(rng, NeonBiz::Motel, st.district);
            b.sub = "VACANCY";
            b.lettering = Lettering::Script;
            b.gas = Gas::Neon;
            b.accent = rng.chance(0.5f) ? Gas::Turquoise : Gas::Green;
            b.backing = Backing::Box;
            b.capHeight = 0.75f;
            b.maxWidth = 4.5f;
            b.arrow = true;
            b.star = rng.chance(0.5f);
            b.blinks = true;
            b.onHour = 17.0f;
            b.offHour = 7.0f;
            finish(b, NeonBiz::Motel);
            continue;
        }

        // A ground-floor business.
        const NeonBiz biz = groundFloorBusiness(lot, info, st, rng);
        if (biz == NeonBiz::Count)
            continue;
        const bool shopLot = lot.shop != ShopKind::None; // these have a printed fascia already
        const float big = 1.0f + 0.5f * st.strip;        // strips go bigger
        if (rng.chance(st.shopSigns + 0.3f * st.strip) || (nightlife(biz) && rng.chance(0.8f))) {
            const bool blade = shopLot || rng.chance(st.blades) || (nightlife(biz) && rng.chance(0.4f));
            const bool both = !shopLot && rng.chance(0.5f * st.strip); // on a strip: a fascia and a blade
            const std::string name = bizName(rng, biz, st.district);
            if (blade || both) {
                // On a strip the clubs and bars hang a tall blade, the name stacked letter over letter.
                const float tallH = std::min(std::clamp(float(name.size()) * 0.75f, 3.0f, 7.0f), heightOf(info) - 5.4f);
                const bool tall = nightlife(biz) && rng.chance(0.65f * st.strip) && name.size() <= 12 && tallH >= 2.5f;
                NeonSpot b = spotOn(face, rng.chance(0.5f) ? 0.08f : 0.92f, tall ? 4.9f + tallH * 0.5f : 5.4f, NeonMount::Blade);
                b.text = name;
                b.lettering = tall ? Lettering::Block : bizLettering(biz, st.lettering, rng);
                b.gas = bizGas(biz, st, rng);
                b.accent = st.palette[rng.range(0, 3)];
                b.backing = Backing::Box;
                b.vertical = tall;
                b.capHeight = tall ? 0.55f : 0.42f * big;
                b.maxWidth = tall ? tallH : std::clamp(float(name.size()) * 0.3f * big, 1.2f, 2.2f * big);
                b.border = rng.chance(0.6f);
                b.chaser = tall && rng.chance(0.4f);
                b.martini = (biz == NeonBiz::Bar || biz == NeonBiz::Lounge) && rng.chance(0.5f);
                b.star = biz == NeonBiz::Club && rng.chance(0.4f);
                b.onHour = nightlife(biz) ? 16.0f : 17.0f;
                finish(b, biz);
            }
            if (!blade || both) {
                NeonSpot f = spotOn(face, 0.5f, kGroundH - 0.55f, NeonMount::Fascia);
                f.text = name;
                f.sub = bizSub(rng, biz);
                f.lettering = bizLettering(biz, st.lettering, rng);
                f.gas = bizGas(biz, st, rng);
                f.accent = st.palette[rng.range(0, 3)];
                f.backing = rng.chance(0.5f) ? Backing::Raceway : Backing::Wall;
                f.capHeight = 0.5f * (1.0f + 0.3f * st.strip);
                f.maxWidth = std::min(face.length - 1.5f, 9.0f);
                f.border = rng.chance(0.35f + 0.3f * st.strip);
                f.martini = (biz == NeonBiz::Bar || biz == NeonBiz::Lounge) && rng.chance(0.4f);
                f.star = biz == NeonBiz::Club && rng.chance(0.5f);
                f.arrow = nightlife(biz) && rng.chance(0.15f);
                f.onHour = nightlife(biz) ? 16.0f : 17.0f;
                finish(f, biz);
            }
        }
        // Upstairs, over the shop: a psychic, a pool hall, a karaoke bar lighting its windows.
        if (floors >= 2 && rng.chance(0.08f + 0.45f * st.strip)) {
            NeonSpot u = spotOn(face, rng.range(0.25f, 0.75f), kGroundH + 1.7f, NeonMount::Window);
            u.centre -= face.out * 0.3f;
            u.text = pickName(rng, kUpstairs);
            u.lettering = rng.chance(0.5f) ? Lettering::Script : Lettering::Block;
            u.gas = st.palette[rng.range(0, 3)];
            u.accent = st.palette[rng.range(0, 3)];
            u.capHeight = 0.26f;
            u.maxWidth = 1.5f;
            u.border = rng.chance(0.5f);
            u.star = u.text == "PSYCHIC" || u.text == "PALM READING";
            u.onHour = 17.0f;
            u.offHour = 1.0f;
            finish(u, biz);
        }
        // The small signs hung inside the glass.
        for (int ws = 0; ws < (rng.chance(st.strip * 0.6f) ? 2 : 1); ++ws)
        if (rng.chance(st.windowSigns)) {
            NeonSpot w = spotOn(face, rng.range(0.2f, 0.8f), 1.75f, NeonMount::Window);
            w.out = face.out;
            w.centre -= face.out * 0.3f; // inside the glass
            static const char* const extras[] = {"OPEN", "OPEN", "OPEN", "ATM", "OPEN 24 HRS"};
            static const char* const storeExtras[] = {"OPEN", "ATM", "COLD BEER", "LOTTO", "OPEN 24 HRS"};
            if (nightlife(biz) && rng.chance(0.7f))
                w.text = std::string(pickName(rng, kBeers)) + (rng.chance(0.5f) ? "" : " ON TAP");
            else if (biz == NeonBiz::Tattoo)
                w.text = "TATTOO";
            else if (biz == NeonBiz::Liquor || biz == NeonBiz::CornerStore)
                w.text = pickName(rng, storeExtras);
            else
                w.text = pickName(rng, extras);
            w.lettering = w.text == "OPEN" && rng.chance(0.5f) ? Lettering::Script : Lettering::Block;
            w.gas = w.text == "OPEN" ? Gas::Neon : st.palette[rng.range(0, 3)];
            w.accent = rng.chance(0.5f) ? Gas::Argon : st.palette[rng.range(0, 3)];
            w.capHeight = 0.18f;
            w.maxWidth = 0.9f;
            w.border = w.text == "OPEN" && rng.chance(0.7f);
            w.blinks = w.text == "OPEN" && rng.chance(0.15f);
            w.onHour = 7.0f; // shops leave the window sign lit from opening to late
            w.offHour = 2.0f;
            finish(w, biz);
        }
    }
    return spots;
}

} // namespace sandbox::buildings
