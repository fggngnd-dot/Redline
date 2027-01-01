#include "timetravel/PeriodClothes.h"

#include "Population.h"
#include "Random.h"

#include <algorithm>

namespace sandbox {

namespace {

bool g_wardrobes = false;
int g_year = 0;

// Older Shy Towns than these garments' own years wear what of them fits (timetravel/TimeCarEgg.h):
// the twenties (suits and hats on nearly every man, short hair and cloche-like hats on women, no
// teenage fashions of the fifties) and the city of 1871 (long coats over suits, hats on everyone).
bool twenties() { return g_year != 0 && g_year < 1935 && g_year >= 1885; }
bool gaslit() { return g_year != 0 && g_year < 1885; }

using Dye = glm::vec3; // sRGB; the garments are woven pale grey

// Suits: grey first, then brown, blue and near black (the Gentleman's Gazette's order for the 1950s).
const Dye kSuits[] = {{0.47f, 0.48f, 0.50f}, {0.36f, 0.37f, 0.40f}, {0.58f, 0.57f, 0.55f}, {0.42f, 0.34f, 0.27f},
                      {0.24f, 0.28f, 0.38f}, {0.53f, 0.46f, 0.37f}, {0.22f, 0.22f, 0.24f}};
const Dye kTrousers[] = {{0.50f, 0.47f, 0.41f}, {0.40f, 0.41f, 0.44f}, {0.44f, 0.36f, 0.28f}, {0.62f, 0.56f, 0.45f}, {0.27f, 0.30f, 0.38f},
                         {0.35f, 0.38f, 0.34f}};
const Dye kShirts[] = {{1.02f, 1.02f, 1.0f}, {1.02f, 1.02f, 1.0f}, {1.02f, 1.02f, 1.0f}, {0.82f, 0.90f, 1.0f}, {1.0f, 0.96f, 0.84f}};
const Dye kWork[] = {{0.52f, 0.62f, 0.76f}, {0.62f, 0.60f, 0.50f}, {0.56f, 0.58f, 0.60f}, {0.72f, 0.66f, 0.52f}, {0.45f, 0.50f, 0.44f}};
const Dye kSport[] = {{0.86f, 0.80f, 0.62f}, {0.52f, 0.70f, 0.72f}, {0.84f, 0.56f, 0.46f}, {0.62f, 0.74f, 0.58f}, {0.95f, 0.93f, 0.86f},
                      {0.50f, 0.56f, 0.72f}, {0.76f, 0.70f, 0.42f}};
const Dye kPlaids[] = {{0.86f, 0.30f, 0.24f}, {0.36f, 0.56f, 0.42f}, {0.40f, 0.52f, 0.78f}, {0.82f, 0.66f, 0.36f}, {0.66f, 0.42f, 0.36f}};
const Dye kTies[] = {{0.56f, 0.12f, 0.14f}, {0.18f, 0.24f, 0.42f}, {0.26f, 0.38f, 0.28f}, {0.60f, 0.42f, 0.20f}, {0.36f, 0.20f, 0.32f}, {0.30f, 0.30f, 0.32f}};
const Dye kHats[] = {{0.46f, 0.43f, 0.40f}, {0.36f, 0.30f, 0.25f}, {0.26f, 0.26f, 0.28f}, {0.62f, 0.55f, 0.46f}};
const Dye kShoes[] = {{0.12f, 0.10f, 0.10f}, {0.34f, 0.20f, 0.13f}, {0.26f, 0.15f, 0.10f}, {0.46f, 0.29f, 0.18f}};
// Dresses, skirts and knits: pastels, teal, red, blue, and quiet greys and browns on older women.
const Dye kDresses[] = {{0.52f, 0.72f, 0.72f}, {0.94f, 0.70f, 0.72f}, {0.66f, 0.76f, 0.92f}, {0.96f, 0.88f, 0.60f}, {0.80f, 0.24f, 0.26f},
                        {0.70f, 0.82f, 0.66f}, {0.76f, 0.66f, 0.84f}, {0.34f, 0.44f, 0.62f}};
const Dye kQuiet[] = {{0.42f, 0.46f, 0.56f}, {0.56f, 0.48f, 0.44f}, {0.50f, 0.54f, 0.50f}, {0.46f, 0.36f, 0.44f}, {0.62f, 0.62f, 0.64f}};
const Dye kSkirts[] = {{0.36f, 0.42f, 0.58f}, {0.62f, 0.26f, 0.28f}, {0.34f, 0.34f, 0.37f}, {0.38f, 0.52f, 0.46f}, {0.60f, 0.52f, 0.42f}, {0.88f, 0.66f, 0.70f}};
const Dye kKnits[] = {{0.90f, 0.58f, 0.62f}, {0.66f, 0.80f, 0.90f}, {0.94f, 0.90f, 0.80f}, {0.70f, 0.28f, 0.30f}, {0.36f, 0.42f, 0.56f}, {0.72f, 0.84f, 0.70f}};
const Dye kCoats[] = {{0.48f, 0.38f, 0.28f}, {0.38f, 0.38f, 0.41f}, {0.24f, 0.26f, 0.34f}, {0.62f, 0.52f, 0.40f}, {0.22f, 0.21f, 0.22f}};
const Dye kLadiesCoats[] = {{0.68f, 0.24f, 0.26f}, {0.72f, 0.60f, 0.46f}, {0.32f, 0.38f, 0.54f}, {0.44f, 0.54f, 0.48f}, {0.36f, 0.35f, 0.38f}};
const Dye kWhite{1.0f, 1.0f, 1.0f};

template <size_t N>
Dye pick(const Dye (&from)[N], Random& rng)
{
    // A shade either way, so two people in the same cloth don't match.
    return from[size_t(rng.range(0, int(N) - 1))] * rng.range(0.92f, 1.06f);
}

struct Outfit {
    CharacterLook& c;
    void wear(const char* garment, const Dye& dye = kWhite)
    {
        c.outfit.push_back(garment);
        c.outfitTint.push_back(dye);
    }
};

void dressMan(PedLook& l, LookStyle style, DressTier tier, Random& rng)
{
    CharacterLook& c = l.look;
    Outfit o{c};
    const Dye shoes = pick(kShoes, rng);
    const float r = rng.range(0.0f, 1.0f);
    const bool cold = tier >= DressTier::Cold, cool = tier >= DressTier::Cool, hot = tier == DressTier::Hot;
    enum { Suit, Work, Sport, Plaid, Overalls } kind = Work;
    switch (style) {
    case LookStyle::Office: kind = Suit; break;
    case LookStyle::Older: kind = r < 0.50f ? Suit : r < 0.75f ? Overalls : Work; break;
    case LookStyle::Sporty: kind = r < 0.55f ? Plaid : Sport; break;
    default: kind = r < 0.22f ? Suit : r < 0.42f ? Plaid : r < 0.66f ? Sport : r < 0.80f ? Overalls : Work; break;
    }
    if (twenties() || gaslit()) // no jeans, plaid or sport shirts yet: a suit, or work clothes
        kind = style == LookStyle::Office || r < 0.55f ? Suit : r < 0.85f ? Work : Overalls;
    // Nobody goes out in shirt sleeves in the cold: it is a coat or a jacket over a long-sleeved shirt.
    // (Jeans stay on under it.)
    const bool jeans = kind == Plaid;
    if (cool && (kind == Sport || kind == Overalls || (kind == Plaid && !cold)))
        kind = Work;
    o.wear("socks", pick(kTrousers, rng) * 0.6f);
    o.wear("oxfords", shoes);
    const Dye cloth = pick(kSuits, rng);
    switch (kind) {
    case Suit:
        o.wear("shirt", pick(kShirts, rng));
        o.wear("tie", pick(kTies, rng));
        o.wear("trousers", cloth);
        if (!cold && !(hot && rng.chance(0.5f)))
            o.wear("jacket", cloth);
        break;
    case Work:
        o.wear("shirt", pick(kWork, rng));
        if (jeans)
            o.wear("jeans");
        else
            o.wear("trousers", pick(kTrousers, rng));
        if (cool && !cold)
            o.wear("jacket", cloth);
        break;
    case Sport:
        o.wear("sport_shirt", pick(kSport, rng));
        o.wear("trousers", pick(kTrousers, rng));
        break;
    case Plaid:
        o.wear("plaid_shirt", pick(kPlaids, rng));
        o.wear("jeans");
        break;
    case Overalls:
        o.wear("sport_shirt", pick(kWork, rng));
        o.wear("overalls");
        break;
    }
    // 1871: the frock coat or the sack coat's long cousin over the suit, whatever the weather.
    if (cold || (gaslit() && kind == Suit))
        o.wear("overcoat", pick(kCoats, rng));
    // Hats: most men in a suit, farmers' straws, workmen's caps; bare heads among the young.
    // (In the twenties and before, a man out of doors without a hat was a rare sight.)
    float hat = kind == Suit ? (l.older ? 0.95f : 0.70f) : l.older ? 0.75f : kind == Sport || kind == Plaid ? 0.12f : 0.45f;
    if (twenties() || gaslit())
        hat = 0.96f;
    if (rng.chance(cold ? std::max(hat, 0.85f) : hat)) {
        c.hat = 1; // no hair where the hat sits
        if (kind == Overalls || (hot && kind != Plaid))
            o.wear("straw_hat");
        else if (kind == Suit)
            o.wear("fedora", pick(kHats, rng));
        else
            o.wear("cap", pick(kSuits, rng));
    }
    c.hairLength = c.hat == 0 && rng.chance(0.2f) ? 0.15f : 0.0f; // short back and sides; some longer on top
    c.stubble = false;
}

void dressWoman(PedLook& l, LookStyle style, DressTier tier, Random& rng)
{
    CharacterLook& c = l.look;
    Outfit o{c};
    const bool cold = tier >= DressTier::Cold, cool = tier >= DressTier::Cool, mild = tier >= DressTier::Mild;
    // Bobby socks and saddle shoes are the fifties' own: no girls in them before.
    const bool girl = !twenties() && !gaslit() && (style == LookStyle::Sporty || (style == LookStyle::Casual && rng.chance(0.45f)));
    const float r = rng.range(0.0f, 1.0f);
    const Dye shoes = pick(kShoes, rng);
    if (girl && !cold) {
        o.wear("bobby_socks");
        o.wear("saddle_shoes");
        o.wear("blouse", rng.chance(0.6f) ? kWhite : pick(kDresses, rng));
        o.wear("full_skirt", pick(kSkirts, rng));
        if (mild || rng.chance(0.15f))
            o.wear("cardigan", pick(kKnits, rng));
    } else if (!gaslit() && !(twenties() && !l.older) && (cool || style == LookStyle::Office || r < 0.2f)) {
        if (girl) { // socks and saddle shoes all year
            o.wear("bobby_socks");
            o.wear("saddle_shoes");
        } else {
            o.wear("flats", shoes);
        }
        o.wear("blouse", rng.chance(0.7f) ? kWhite : pick(kDresses, rng));
        o.wear("straight_skirt", pick(kSuits, rng));
        if (cold)
            o.wear("overcoat", l.older ? pick(kCoats, rng) : pick(kLadiesCoats, rng));
        else if (cool || rng.chance(mild ? 0.7f : 0.15f))
            o.wear("cardigan", pick(kKnits, rng));
    } else if (gaslit()) {
        // 1871: a fitted bodice over a full skirt to the instep, drawn back over the first bustle.
        o.wear("flats", shoes);
        o.wear("bodice", rng.chance(0.35f) ? kWhite * 0.96f : l.older ? pick(kQuiet, rng) * 0.8f : pick(kDresses, rng) * 0.85f);
        o.wear("long_skirt", l.older ? pick(kCoats, rng) : rng.chance(0.5f) ? pick(kQuiet, rng) * 0.8f : pick(kSkirts, rng));
        if (cool)
            o.wear("overcoat", l.older ? pick(kCoats, rng) : pick(kLadiesCoats, rng));
    } else if (twenties() && (!l.older || rng.chance(0.75f))) {
        // 1926: the low-waisted dress, straight from the shoulders, its skirt just below the knee, over
        // stockings: rayon or silk in "nude" beiges and tans, grey or black for the older (own dice).
        static const Dye kStockings[] = {{0.86f, 0.7f, 0.58f}, {0.8f, 0.62f, 0.5f}, {0.74f, 0.58f, 0.48f}, {0.9f, 0.76f, 0.64f}};
        Random hose(hashOf(uint64_t(Random(rng).next()), 0x5704)); // (a copy: the outfit's own dice are untouched)
        o.wear("stockings", l.older && hose.chance(0.5f) ? (hose.chance(0.5f) ? Dye{0.14f, 0.13f, 0.13f} : Dye{0.32f, 0.31f, 0.3f})
                                                         : kStockings[hose.next() % 4]);
        o.wear("flats", shoes);
        o.wear("twenties_dress", l.older ? pick(kQuiet, rng) : pick(kDresses, rng));
        if (cold)
            o.wear("overcoat", l.older ? pick(kCoats, rng) : pick(kLadiesCoats, rng));
        else if (cool && rng.chance(0.5f))
            o.wear("cardigan", pick(kKnits, rng));
    } else {
        o.wear("flats", shoes);
        const float p = rng.range(0.0f, 1.0f);
        if (p < 0.22f && !gaslit())
            o.wear("dress_dots");
        else if (p < 0.42f && !l.older && !gaslit())
            o.wear("dress_gingham");
        else
            o.wear("dress", l.older ? pick(kQuiet, rng) : pick(kDresses, rng));
    }
    // Hats and white gloves for going into town: older women nearly always, the young sometimes.
    // Before the fifties nearly every woman out of doors had a hat on.
    const bool town = !girl && rng.chance(twenties() || gaslit() ? 0.92f : l.older ? 0.75f : style == LookStyle::Office ? 0.45f : 0.25f);
    if (town || (cold && rng.chance(0.6f))) {
        c.hat = 1;
        // The twenties' close felt cloche on nearly everyone under fifty.
        o.wear(twenties() && (!l.older || rng.chance(0.4f)) ? "cloche" : "hat", rng.chance(0.5f) ? pick(kQuiet, rng) : pick(kLadiesCoats, rng));
    }
    if (town || cold)
        o.wear("gloves");
    c.hairLength = girl ? rng.range(0.38f, 0.55f) : rng.range(0.18f, 0.35f); // pageboys and ponytails; short curls
    if (twenties())
        c.hairLength = l.older ? rng.range(0.3f, 0.45f) : rng.range(0.12f, 0.2f); // the bob, and older women's hair up
    else if (gaslit())
        c.hairLength = rng.range(0.4f, 0.55f); // long hair, worn up
}

// The people in uniform, and at work.
void dressWorker(PedLook& l, ResponderLook job, DressTier tier, Random& rng)
{
    CharacterLook& c = l.look;
    Outfit o{c};
    const bool cold = tier >= DressTier::Cold;
    const Dye black{0.10f, 0.09f, 0.09f}, navy{0.17f, 0.20f, 0.32f}, postal{0.44f, 0.50f, 0.62f};
    Dye shirt = pick(kWork, rng), legs = pick(kTrousers, rng), coat = pick(kCoats, rng);
    const char* hat = nullptr;
    Dye hatDye = kWhite;
    bool tie = false, overalls = false, jacket = false;
    switch (job) {
    case ResponderLook::OfficerMale: case ResponderLook::OfficerFemale: case ResponderLook::OfficerMale2:
    case ResponderLook::SwatMale: case ResponderLook::SwatMale2:
        shirt = {0.40f, 0.48f, 0.62f}, legs = coat = navy, tie = true, hat = "cap", hatDye = navy;
        break;
    case ResponderLook::ParamedicMale: case ResponderLook::ParamedicFemale:
        shirt = kWhite, legs = kWhite * 0.95f, coat = navy;
        break;
    case ResponderLook::MailCarrier: case ResponderLook::MailCarrierFemale:
        shirt = {0.72f, 0.78f, 0.86f}, legs = coat = postal * 0.8f, tie = true, hat = "cap", hatDye = postal * 0.8f;
        break;
    case ResponderLook::Coroner: case ResponderLook::CoronerFemale: case ResponderLook::Reporter: case ResponderLook::ReporterFemale:
    case ResponderLook::DetectiveMale: case ResponderLook::DetectiveFemale:
        shirt = kWhite, legs = pick(kSuits, rng), tie = jacket = true, hat = "fedora", hatDye = pick(kHats, rng);
        break;
    case ResponderLook::MournerOldMan: case ResponderLook::MournerMan: case ResponderLook::MournerMan2: case ResponderLook::MournerMan3:
    case ResponderLook::MournerOldWoman: case ResponderLook::MournerWoman: case ResponderLook::MournerOldWoman2: case ResponderLook::MournerWoman2:
        shirt = kWhite, legs = coat = {0.17f, 0.17f, 0.18f}, tie = jacket = true;
        break;
    case ResponderLook::HotDogVendor: case ResponderLook::IceCreamDriver:
        shirt = legs = kWhite, hat = "cap";
        break;
    case ResponderLook::SanitationMale: case ResponderLook::SanitationMale2: case ResponderLook::SanitationFemale: case ResponderLook::RoadCrew:
    case ResponderLook::Builder: case ResponderLook::Lineworker: case ResponderLook::Landscaper: case ResponderLook::TowDriver:
        overalls = !cold, hat = "cap", hatDye = pick(kSuits, rng);
        break;
    default:
        break;
    }
    const bool officer = job == ResponderLook::OfficerMale || job == ResponderLook::OfficerFemale || job == ResponderLook::OfficerMale2;
    if (officer && (twenties() || gaslit()) && !l.female) {
        // The patrolman of 1926: a navy tunic to mid-thigh buttoned to the throat, a peaked cap, the star and
        // a black belt. Of 1871: the double-breasted frock coat to the knee and the tall felt helmet.
        const Dye blue{0.15f, 0.18f, 0.32f};
        o.wear("socks", black * 1.5f);
        o.wear("oxfords", black);
        o.wear("shirt", kWhite * 0.95f);
        o.wear("trousers", blue * 0.9f);
        o.wear(gaslit() ? "frock" : "tunic", blue);
        o.wear(gaslit() ? "frock_brass" : "tunic_brass");
        c.hat = 1;
        o.wear(gaslit() ? "helmet" : "service_cap", blue);
        c.hairLength = 0.0f;
        c.stubble = false;
        return;
    }
    const bool old = twenties() || gaslit(); // a hat on everyone out of doors
    if (old && !hat)
        hat = jacket || tie ? "fedora" : "cap", hatDye = jacket || tie ? pick(kHats, rng) : pick(kSuits, rng);
    if (l.female) { // skirts, where a woman did the job
        o.wear("flats", black);
        if (gaslit()) {
            o.wear("bodice", shirt);
            o.wear("long_skirt", legs);
        } else {
            o.wear("blouse", shirt);
            o.wear("straight_skirt", legs);
        }
        if (cold)
            o.wear("overcoat", coat);
        if (old) {
            c.hat = 1;
            o.wear("hat", pick(kQuiet, rng));
        }
        c.hairLength = gaslit() ? 0.45f : 0.4f;
        return;
    }
    o.wear("socks", black * 1.5f);
    o.wear("oxfords", black);
    o.wear(overalls ? "sport_shirt" : "shirt", shirt);
    if (tie)
        o.wear("tie", job <= ResponderLook::OfficerMale2 || jacket ? black * 1.6f : navy);
    if (overalls)
        o.wear("overalls");
    else
        o.wear("trousers", legs);
    if (jacket && !cold)
        o.wear("jacket", legs);
    if (cold || (gaslit() && jacket))
        o.wear("overcoat", coat);
    if (hat) {
        c.hat = 1;
        o.wear(hat, hatDye);
    }
    c.hairLength = 0.0f;
    c.stubble = false;
}

} // namespace

void addPeriodWardrobes() { g_wardrobes = true; }
bool periodWardrobes() { return g_wardrobes; }
void setDressYear(int year) { g_year = year; }
int dressYear() { return g_year; }
bool periodClothes(int year) { return g_wardrobes && year != 0 && year < 1966; }

void dressForPeriod(PedLook& l, int index, DressTier tier)
{
    CharacterLook& c = l.look;
    // Soldiers and firefighters keep their painted uniforms until they have their own.
    const int job = index - kCivilianLooks;
    if (job == int(ResponderLook::Soldier) || job == int(ResponderLook::Soldier2) || job == int(ResponderLook::SoldierFemale) ||
        job == int(ResponderLook::Firefighter) || job == int(ResponderLook::Firefighter2))
        return;
    const LookStyle style = lookStyle(l); // before their modern clothes go
    c.outfit.clear();
    c.outfitTint.clear();
    c.wardrobe = l.female ? "fifties_women" : "fifties_men";
    c.wearsJacket = c.shorts = c.boots = c.scarf = c.gloves = c.shortSleeves = false;
    c.coatLength = 0.0f;
    c.hat = 0;
    Random rng(hashOf(0x1955, index));
    if (job >= 0)
        dressWorker(l, ResponderLook(job), tier, rng);
    else if (l.female)
        dressWoman(l, style, tier, rng);
    else
        dressMan(l, style, tier, rng);
}

} // namespace sandbox
