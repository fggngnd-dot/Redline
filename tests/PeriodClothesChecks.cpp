// Headless checks for the clothes of the past (timetravel/PeriodClothes.h):
//
//   * both wardrobes of tools/characters/period/ load, every garment sound:
//     finite, near the body, riding on real body vertices with whole weights;
//   * in 1955 everyone wears real garments that exist in their wardrobe, shod
//     and covered top and bottom, and the same person the same things twice;
//   * the weather counts: coats in the cold, none in the heat;
//   * today's crowd, and the crime game's, is dressed as it always was.

#include "HumanDetail.h"
#include "Pedestrians.h"
#include "timetravel/PeriodClothes.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failed = 0;

void check(bool ok, const char* what, double value = 0.0)
{
    std::printf("[%s] %s (%.4g)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failed;
}

bool wears(const CharacterLook& c, std::initializer_list<const char*> any)
{
    for (const char* g : any)
        if (std::find(c.outfit.begin(), c.outfit.end(), g) != c.outfit.end())
            return true;
    return false;
}

void wardrobe(const char* name, size_t garments)
{
    const CharacterPack* p = characterPack(name);
    check(p != nullptr, name, p ? double(p->garments.size()) : 0.0);
    if (!p)
        return;
    check(p->garments.size() == garments, "has all its garments", double(p->garments.size()));
    int bad = 0, unpainted = 0;
    size_t triangles = 0;
    for (const Garment& g : p->garments) {
        unpainted += g.layer < 0;
        triangles += g.triangles.size();
        bad += g.vertices.empty() || g.triangles.empty() || g.coveredBy.size() != g.triangles.size();
        for (const GarmentVertex& v : g.vertices) {
            const float sum = v.weight.x + v.weight.y + v.weight.z;
            const bool finite = std::isfinite(v.position.x + v.position.y + v.position.z + v.normal.x + v.normal.y + v.normal.z + v.uv.x + v.uv.y);
            bad += !finite || std::abs(sum - 1.0f) > 0.01f || std::abs(v.position.y) > 12.0f || std::abs(v.position.x) > 12.0f || std::abs(v.position.z) > 6.0f ||
                   *std::min_element(v.body.begin(), v.body.end()) < 0 || v.loose < 0.0f || v.loose > 1.0f;
        }
        for (const auto& t : g.triangles)
            bad += *std::max_element(t.begin(), t.end()) >= g.vertices.size();
    }
    check(bad == 0, "every garment is sound", bad);
    check(unpainted == 0, "and has its cloth", unpainted);
    check(triangles > 20000 && triangles < 400000, "triangles in the whole wardrobe", double(triangles));
}

} // namespace

int main()
{
    // Before the wardrobes are loaded: nobody wears them, whatever the year says.
    setDressYear(0);
    const std::vector<PedLook> modern = dressedLooks(DressTier::Hot);
    check(!periodClothes(1955), "no clothes of the past without the wardrobes");

    addPeriodWardrobes();
    redline::TextureLibrary lib;
    registerHumanTextures(lib);
    wardrobe("fifties_men", 20);
    wardrobe("fifties_women", 18);

    check(periodClothes(1955) && periodClothes(1905) && !periodClothes(0) && !periodClothes(1966) && !periodClothes(2055), "worn before 1966 only");
    const std::vector<PedLook> today = dressedLooks(DressTier::Hot);
    int changed = 0;
    for (size_t i = 0; i < today.size(); ++i)
        changed += today[i].look.outfit != modern[i].look.outfit || today[i].look.wardrobe != modern[i].look.wardrobe;
    check(today.size() == modern.size() && changed == 0, "today's crowd is dressed as it was", changed);

    setDressYear(1955);
    for (DressTier tier : {DressTier::Hot, DressTier::Warm, DressTier::Mild, DressTier::Cool, DressTier::Cold}) {
        const std::vector<PedLook> then = dressedLooks(tier), again = dressedLooks(tier);
        int painted = 0, missing = 0, bare = 0, coats = 0, dressed = 0, differ = 0, tints = 0, older = 0;
        std::set<std::vector<std::string>> outfits;
        for (size_t i = 0; i < then.size(); ++i) {
            const CharacterLook& c = then[i].look;
            differ += c.outfit != again[i].look.outfit || c.outfitTint != again[i].look.outfitTint;
            if (c.wardrobe != "fifties_men" && c.wardrobe != "fifties_women") {
                ++painted; // soldiers and firefighters
                continue;
            }
            ++dressed;
            const CharacterPack* p = characterPack(c.wardrobe);
            for (const std::string& g : c.outfit)
                missing += !p || !p->garment(g);
            tints += c.outfit.size() != c.outfitTint.size();
            const bool top = wears(c, {"shirt", "sport_shirt", "plaid_shirt", "blouse", "dress", "dress_dots", "dress_gingham"});
            const bool bottom = wears(c, {"trousers", "jeans", "overalls", "full_skirt", "straight_skirt", "dress", "dress_dots", "dress_gingham"});
            const bool shod = wears(c, {"oxfords", "flats", "saddle_shoes"});
            bare += !top || !bottom || !shod || (c.wardrobe == "fifties_women") != then[i].female;
            coats += wears(c, {"overcoat"});
            older += wears(c, {"tunic", "frock", "helmet", "service_cap", "long_skirt", "bodice", "twenties_dress", "cloche"});
            outfits.insert(c.outfit);
        }
        std::printf("Tier %d: %d dressed, %zu different outfits\n", int(tier), dressed, outfits.size());
        check(painted == 5, "only the soldiers and firefighters keep their painted uniforms", painted);
        check(missing == 0 && tints == 0, "every garment they wear is in the wardrobe", missing + tints);
        check(bare == 0, "nobody is out without a top, a bottom or shoes", bare);
        check(differ == 0, "and they wear the same things each time", differ);
        check(tier >= DressTier::Cold ? coats == dressed : coats == 0, "overcoats when it is cold, and only then", coats);
        check(outfits.size() >= 10, "many different outfits", double(outfits.size()));
        check(older == 0, "nothing of 1926 or 1871 in 1955", older);
    }
    // Old Shy Town (the crime game's hidden time car): hats on nearly everyone, no fifties fashions, long coats in 1871.
    for (int year : {1926, 1871}) {
        setDressYear(year);
        int men = 0, hats = 0, modernish = 0, suits = 0, coatedSuits = 0, women = 0, womenHats = 0, longHair = 0;
        int officers = 0, uniformed = 0, floor = 0, lowWaist = 0, cloches = 0, wrongYear = 0, bareShins = 0;
        const std::vector<PedLook> looks = dressedLooks(DressTier::Mild);
        for (size_t i = 0; i < looks.size(); ++i) {
            const PedLook& l = looks[i];
            const CharacterLook& c = l.look;
            if (c.wardrobe != "fifties_men" && c.wardrobe != "fifties_women")
                continue;
            const int r = int(i) - kCivilianLooks;
            if (!l.female && (r == int(ResponderLook::OfficerMale) || r == int(ResponderLook::OfficerMale2))) {
                ++officers;
                uniformed += year == 1871 ? wears(c, {"frock"}) && wears(c, {"helmet"}) && wears(c, {"frock_brass"})
                                          : wears(c, {"tunic"}) && wears(c, {"service_cap"}) && wears(c, {"tunic_brass"});
            }
            wrongYear += year == 1871 ? wears(c, {"tunic", "service_cap", "twenties_dress", "cloche", "stockings"}) : wears(c, {"frock", "helmet", "long_skirt"});
            if (c.wardrobe == "fifties_women") {
                floor += wears(c, {"long_skirt"});
                lowWaist += wears(c, {"twenties_dress"});
                bareShins += wears(c, {"twenties_dress"}) && !wears(c, {"stockings"});
                cloches += wears(c, {"cloche"});
            }
            modernish += wears(c, {"jeans", "plaid_shirt", "sport_shirt", "bobby_socks", "saddle_shoes", "full_skirt"}) && !wears(c, {"overalls"});
            if (c.wardrobe == "fifties_men") {
                ++men;
                hats += c.hat != 0;
                const bool suit = wears(c, {"tie"}) && wears(c, {"jacket"});
                suits += suit;
                coatedSuits += suit && wears(c, {"overcoat"});
            } else {
                ++women;
                womenHats += c.hat != 0;
                longHair += c.hairLength >= 0.4f;
            }
        }
        const std::string y = std::to_string(year) + ": ";
        std::printf("%d: %d men (%d hats), %d women (%d hats)\n", year, men, hats, women, womenHats);
        check(modernish == 0, (y + "no jeans, sport shirts or bobby socks").c_str(), modernish);
        check(men > 0 && hats * 10 >= men * 8, (y + "hats on nearly every man").c_str(), hats);
        check(women > 0 && womenHats * 10 >= women * 7, (y + "and most women").c_str(), womenHats);
        check(officers >= 2 && uniformed == officers, (y + "the police in that year's uniform").c_str(), uniformed);
        check(wrongYear == 0, (y + "nothing from the other year").c_str(), wrongYear);
        if (year == 1926) {
            check(lowWaist * 3 >= women, "1926: the low-waisted dress on many women (the rest in uniform, or blouse and skirt)", lowWaist);
            check(cloches * 10 >= women * 3, "1926: cloches", cloches);
            check(bareShins == 0, "1926: stockings under every knee-length dress", bareShins);
        }
        if (year == 1871) {
            check(floor == women, "1871: every skirt to the instep", floor);
            check(suits > 0 && coatedSuits == suits, "1871: a long coat over every suit", coatedSuits);
            check(longHair * 10 >= women * 9, "1871: long hair, worn up", longHair);
        }
    }
    setDressYear(0);
    check(dressedLooks(DressTier::Hot)[0].look.outfit == modern[0].look.outfit, "and home again, their own clothes");

    std::printf(g_failed ? "%d checks failed\n" : "All period clothes checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
