#include "trees/Species.h"

#include "Island.h"
#include "trees/Coast.h"
#include "World.h"

#include <algorithm>
#include <cmath>

namespace sandbox::trees {

Season seasonForMonth(int m)
{
    if (m >= 4 && m <= 5) return Season::Spring;
    if (m >= 6 && m <= 8) return Season::Summer;
    if (m == 9) return Season::EarlyFall;
    if (m == 10) return Season::PeakFall;
    if (m == 11) return Season::LateFall;
    return Season::Winter;
}

const char* speciesName(Species s)
{
    switch (s) {
    case Species::WhitePine: return "eastern white pine";
    case Species::Spruce: return "spruce";
    case Species::Hemlock: return "hemlock";
    case Species::RedCedar: return "red cedar";
    case Species::WhiteOak: return "white oak";
    case Species::RedOak: return "red oak";
    case Species::BurOak: return "bur oak";
    case Species::ShagbarkHickory: return "shagbark hickory";
    case Species::SugarMaple: return "sugar maple";
    case Species::SilverMaple: return "silver maple";
    case Species::Cottonwood: return "cottonwood";
    case Species::PaperBirch: return "paper birch";
    case Species::PitchPine: return "pitch pine";
    case Species::SaltCedar: return "salt-pruned red cedar";
    case Species::RedMangrove: return "red mangrove";
    case Species::Buttonwood: return "buttonwood";
    case Species::JackPine: return "jack pine";
    default: return "tree";
    }
}

bool isConifer(Species s)
{
    return s == Species::WhitePine || s == Species::Spruce || s == Species::Hemlock || s == Species::RedCedar ||
           s == Species::PitchPine || s == Species::SaltCedar || s == Species::JackPine;
}

bool isSaltPruned(Species s)
{
    return s == Species::SaltCedar || s == Species::PitchPine || s == Species::Buttonwood;
}

namespace {

// Leaf colours: multipliers on the leaf atlas's green.
const glm::vec3 kGreen{1.0f, 1.0f, 1.0f};
const glm::vec3 kFresh{1.25f, 1.25f, 0.9f};     // spring
const glm::vec3 kRed{3.4f, 0.55f, 0.35f};       // sugar maple at its peak
const glm::vec3 kOrange{3.6f, 1.25f, 0.3f};
const glm::vec3 kGold{3.6f, 1.75f, 0.35f};      // hickory, birch, cottonwood
const glm::vec3 kRusset{2.4f, 0.9f, 0.45f};     // oaks
const glm::vec3 kBrown{1.9f, 0.95f, 0.6f};      // oaks holding dead leaves into winter
const glm::vec3 kTurning{1.6f, 1.2f, 0.6f};     // yellowing green

void broadSeason(SpeciesLook& L, Season season, glm::vec3 fall1, glm::vec3 fall2, bool holdsLeaves)
{
    switch (season) {
    case Season::Spring: L.leafTint = kFresh; L.leafTint2 = kFresh * 0.9f; L.density *= 0.85f; break;
    case Season::Summer: L.leafTint = kGreen; L.leafTint2 = kGreen * 0.9f; break;
    case Season::EarlyFall: L.leafTint = kGreen; L.leafTint2 = glm::mix(kTurning, fall1, 0.5f); break;
    case Season::PeakFall: L.leafTint = fall1; L.leafTint2 = fall2; break;
    case Season::LateFall:
        if (holdsLeaves) {
            L.leafTint = kBrown;
            L.leafTint2 = kRusset;
            L.leafShare = 0.7f;
        } else {
            L.bare = true;
        }
        break;
    case Season::Winter:
        if (holdsLeaves) { // oaks keep a few dead leaves (marcescence): mostly the
                           // young ones and the lower limbs; dull, papery tan by January
            L.leafTint = kBrown * 0.72f;
            L.leafTint2 = kBrown * 0.62f;
            L.leafShare = 0.12f;
        } else {
            L.bare = true;
        }
        break;
    default: break;
    }
}

} // namespace

SpeciesLook speciesLook(Species s, Season season)
{
    SpeciesLook L;
    switch (s) {
    case Species::WhitePine: // tall, open tiers of long soft needles, the top flattening with age
        L.conifer = true; L.height = 22.0f; L.coniferWidth = 0.24f; L.droop = 0.08f; L.whorlGap = 0.07f;
        L.tierSkip = 0.35f; L.topRound = 0.6f; L.sprayWidth = 0.55f; L.leafCell = 2; L.leafTint = {0.85f, 1.05f, 1.0f};
        L.pineBark = true; L.barkTint = {0.85f, 0.8f, 0.8f};
        break;
    case Species::Spruce: // a narrow, dense spire, branches sweeping down
        L.conifer = true; L.height = 18.0f; L.coniferWidth = 0.17f; L.droop = 0.32f; L.whorlGap = 0.05f;
        L.sprayWidth = 0.4f; L.leafCell = 2; L.leafTint = {0.7f, 0.82f, 0.95f}; L.sprayDark = 0.85f; L.pineBark = true;
        break;
    case Species::Hemlock: // soft, feathery, drooping tips, broad at the base
        L.conifer = true; L.height = 16.0f; L.coniferWidth = 0.25f; L.droop = 0.4f; L.whorlGap = 0.045f;
        L.topRound = 0.15f; L.sprayWidth = 0.5f; L.leafCell = 2; L.leafTint = {0.8f, 0.95f, 0.85f}; L.sprayDark = 0.9f;
        L.pineBark = true; L.barkTint = {0.9f, 0.75f, 0.7f};
        break;
    case Species::RedCedar: // a dense, dark flame of scale leaves on dry ground and old fields
        L.conifer = true; L.height = 9.0f; L.coniferWidth = 0.16f; L.droop = 0.05f; L.whorlGap = 0.04f;
        L.topRound = 0.25f; L.sprayWidth = 0.7f; L.leafCell = 3; L.leafTint = {0.75f, 0.85f, 0.7f}; L.sprayDark = 0.75f;
        L.pineBark = true; L.barkTint = {1.0f, 0.75f, 0.65f};
        break;
    case Species::WhiteOak: // broad, spreading, stout limbs; russet in fall, holds dead leaves
        L.height = 18.0f; L.clearTrunk = 0.28f; L.crownWidth = 0.42f; L.crownSquash = 0.8f; L.crownFlare = 0.15f;
        L.leader = 0.2f; L.limbs = 6; L.limbRise = 0.55f; L.trunkGirth = 1.35f; L.leafCell = 1; L.cardSize = 1.3f;
        L.barkTint = {1.05f, 1.05f, 1.05f};
        broadSeason(L, season, kRusset, kRed * 0.7f, true);
        break;
    case Species::RedOak: // taller, rounder, red-brown in fall
        L.height = 20.0f; L.clearTrunk = 0.35f; L.crownWidth = 0.34f; L.crownSquash = 0.9f; L.crownFlare = 0.05f;
        L.leader = 0.4f; L.limbs = 6; L.limbRise = 0.75f; L.trunkGirth = 1.2f; L.leafCell = 1;
        broadSeason(L, season, kRed * 0.8f, kRusset, true);
        break;
    case Species::BurOak: // the prairie's lone tree: massive, wide, gnarled, low limbs
        L.height = 16.0f; L.clearTrunk = 0.22f; L.crownWidth = 0.5f; L.crownSquash = 0.72f; L.crownFlare = 0.2f;
        L.leader = 0.1f; L.limbs = 7; L.limbRise = 0.4f; L.trunkGirth = 1.6f; L.lean = 0.4f; L.leafCell = 1; L.cardSize = 1.4f;
        L.barkTint = {0.85f, 0.85f, 0.85f};
        broadSeason(L, season, kBrown, kRusset, true);
        break;
    case Species::ShagbarkHickory: // tall, straight, narrow oval; gold in fall
        L.height = 20.0f; L.clearTrunk = 0.42f; L.crownWidth = 0.24f; L.crownSquash = 1.2f; L.crownFlare = -0.25f;
        L.leader = 0.85f; L.limbs = 6; L.limbRise = 0.9f; L.trunkGirth = 0.9f; L.leafCell = 0;
        L.barkTint = {0.8f, 0.78f, 0.76f};
        broadSeason(L, season, kGold, kOrange, false);
        break;
    case Species::SugarMaple: // dense oval dome; the red-orange of fall
        L.height = 18.0f; L.clearTrunk = 0.25f; L.crownWidth = 0.33f; L.crownSquash = 1.1f; L.crownFlare = -0.1f;
        L.leader = 0.75f; L.limbs = 7; L.limbRise = 1.0f; L.density = 1.35f; L.leafCell = 0;
        broadSeason(L, season, kRed, kOrange, false);
        break;
    case Species::SilverMaple: // river bottoms: a vase of upswept limbs, airy, pale undersides
        L.height = 17.0f; L.clearTrunk = 0.2f; L.crownWidth = 0.38f; L.crownSquash = 0.95f; L.crownFlare = 0.35f;
        L.leader = 0.15f; L.limbs = 5; L.limbRise = 1.2f; L.density = 0.75f; L.leafCell = 0;
        L.leafTint = {1.15f, 1.15f, 1.05f}; L.barkTint = {0.9f, 0.9f, 0.95f};
        broadSeason(L, season, kGold * 0.9f, kTurning, false);
        if (season == Season::Summer) L.leafTint2 = {1.3f, 1.35f, 1.3f}; // the silver flash of the leaves' backs
        break;
    case Species::Cottonwood: // huge riverside giant, forked, open crown, gold in fall
        L.height = 24.0f; L.clearTrunk = 0.3f; L.crownWidth = 0.36f; L.crownSquash = 0.85f; L.crownFlare = 0.3f;
        L.leader = 0.2f; L.limbs = 5; L.limbRise = 1.05f; L.trunkGirth = 1.5f; L.density = 0.8f; L.leafCell = 0; L.cardSize = 1.4f;
        L.barkTint = {0.85f, 0.82f, 0.8f};
        broadSeason(L, season, kGold, kGold * 0.85f, false);
        break;
    case Species::PaperBirch: // slim, white bark, light airy crown, bright yellow in fall
        L.height = 14.0f; L.clearTrunk = 0.35f; L.crownWidth = 0.22f; L.crownSquash = 1.25f; L.crownFlare = -0.2f;
        L.leader = 0.8f; L.limbs = 6; L.limbRise = 1.1f; L.trunkGirth = 0.6f; L.lean = 0.35f; L.density = 0.7f;
        L.cardSize = 1.0f; L.leafCell = 3; L.paleBark = true; L.leafTint = {1.2f, 1.2f, 0.9f};
        broadSeason(L, season, kGold * 1.1f, kGold, false);
        break;
    case Species::PitchPine: // sandy coast pine: crooked, open, irregular tufts, a flat wind-cut top
        // Stout, upturned limbs ending in tufts, the lower trunk bare and plated.
        L.conifer = true; L.height = 12.0f; L.coniferWidth = 0.34f; L.droop = -0.14f; L.whorlGap = 0.11f;
        L.tierSkip = 0.3f; L.topRound = 0.9f; L.sprayWidth = 0.8f; L.leafCell = 2; L.leafTint = {0.95f, 1.05f, 0.8f};
        L.sprayDark = 0.95f; L.pineBark = true; L.barkTint = {0.75f, 0.6f, 0.55f}; L.trunkGirth = 1.3f; L.windswept = 0.35f;
        L.coniferClear = 0.4f;
        break;
    case Species::SaltCedar: // red cedar on the sea front: low, dense, pruned by salt spray into a wedge
        L.conifer = true; L.height = 6.0f; L.coniferWidth = 0.26f; L.droop = 0.02f; L.whorlGap = 0.04f;
        L.topRound = 0.7f; L.sprayWidth = 0.8f; L.leafCell = 3; L.leafTint = {0.7f, 0.8f, 0.6f}; L.sprayDark = 0.7f;
        L.pineBark = true; L.barkTint = {1.0f, 0.75f, 0.65f}; L.trunkGirth = 1.3f; L.windswept = 0.85f;
        break;
    case Species::RedMangrove: // dense, dark, glossy crown on a tangle of arching prop roots; evergreen
        L.height = 6.0f; L.clearTrunk = 0.3f; L.crownWidth = 0.55f; L.crownSquash = 0.65f; L.crownFlare = 0.1f;
        L.leader = 0.1f; L.limbs = 6; L.limbRise = 0.6f; L.trunkGirth = 0.8f; L.lean = 0.4f; L.density = 1.25f;
        L.cardSize = 1.0f; L.leafCell = 1; L.leafTint = {0.72f, 0.95f, 0.6f}; L.leafTint2 = {0.62f, 0.85f, 0.5f};
        L.barkTint = {0.75f, 0.62f, 0.55f}; L.propRoots = 14;
        if (season == Season::Spring) L.leafTint2 = {0.95f, 1.1f, 0.6f};
        break;
    case Species::Buttonwood: // crooked, many-stemmed, grey-green leaves (silver buttonwood); evergreen
        L.height = 7.0f; L.clearTrunk = 0.2f; L.crownWidth = 0.45f; L.crownSquash = 0.75f; L.crownFlare = 0.2f;
        L.leader = 0.05f; L.limbs = 5; L.limbRise = 0.7f; L.trunkGirth = 0.85f; L.lean = 0.9f; L.density = 0.9f;
        L.cardSize = 0.9f; L.leafCell = 3; L.leafTint = {0.95f, 1.05f, 0.95f}; L.leafTint2 = {1.15f, 1.2f, 1.15f};
        L.barkTint = {0.6f, 0.55f, 0.5f}; L.windswept = 0.4f;
        break;
    case Species::JackPine: // scrubby and open: crooked limbs, short twisted yellow-green needles in sparse
        // tufts, a ragged top, dead lower limbs and the trunk bare a long way up
        L.conifer = true; L.height = 13.0f; L.coniferWidth = 0.22f; L.droop = -0.06f; L.whorlGap = 0.1f;
        L.tierSkip = 0.45f; L.topRound = 0.45f; L.sprayWidth = 0.5f; L.leafCell = 2; L.leafTint = {1.05f, 1.08f, 0.72f};
        L.sprayDark = 0.92f; L.pineBark = true; L.barkTint = {0.62f, 0.55f, 0.5f}; L.trunkGirth = 0.85f; L.windswept = 0.12f;
        L.coniferClear = 0.45f;
        break;
    default: break;
    }
    return L;
}

Species coastSpecies(const World& world, glm::vec3 g, float pick)
{
    const CoastHere c = coastAt(world, {g.x, g.z}, g.y, false);
    if (world.settings().state == states::State::Mittengan) {
        // Fresh water: no salt spray. Jack pine holds the dunes, white pine and birch behind.
        if (c.zone == CoastZone::BackDune || c.zone == CoastZone::Bluff)
            return pick < 0.7f ? Species::JackPine : pick < 0.85f ? Species::WhitePine : Species::Count;
        return Species::Count;
    }
    switch (c.zone) {
    case CoastZone::KeyFringe: return Species::RedMangrove;
    case CoastZone::KeyUpland: return pick < 0.85f ? Species::Buttonwood : Species::SaltCedar;
    case CoastZone::Bluff: return pick < 0.6f ? Species::SaltCedar : Species::PitchPine;
    case CoastZone::BackDune: {
        // Pruned hardest on the front; back from the shore the ordinary woods take over.
        const float front = std::clamp(1.0f - (c.shore - 120.0f) / 360.0f, 0.0f, 1.0f);
        // Further back the maritime wood mixes with the ordinary woods.
        if (pick > 1.0f - 0.6f * std::clamp((c.shore - 200.0f) / 300.0f, 0.0f, 1.0f))
            return Species::Count;
        return pick < 0.2f + 0.45f * front ? Species::SaltCedar : Species::PitchPine;
    }
    default: return Species::Count;
    }
}

float coniferShare(const World& world, glm::vec2 p, float h, float mountain)
{
    switch (world.settings().state) {
    case states::State::Misery: // oak and hickory, red cedar on the glades: few conifers even up high
        return 0.2f + 0.1f * std::clamp((h - 120.0f) / 140.0f, 0.0f, 1.0f);
    case states::State::Mittengan: // northern hardwoods and pine; the Upper darker with spruce
        return p.y < -6700.0f ? 0.6f : h > 90.0f ? 0.4f : 0.3f;
    default: return mountain > 0.1f || h > 90.0f ? 0.88f : 0.25f;
    }
}

Species chooseSpecies(const World& world, glm::vec3 g, bool conifer, bool lone, float pick)
{
    const glm::vec2 p{g.x, g.z};
    const Island& isl = world.island();
    const float mountain = isl.mountainAmount(p);
    const float h = g.y;
    const RiverInfo river = isl.river(p);
    const bool bottoms = (river.distance < river.halfWidth + 120.0f && !river.walled) || (h < 25.0f && isl.shoreDistance(p) < 250.0f);
    auto pickFrom = [&](std::initializer_list<std::pair<Species, float>> table) {
        float total = 0.0f;
        for (const auto& e : table)
            total += e.second;
        float x = pick * total;
        for (const auto& e : table) {
            if (x < e.second)
                return e.first;
            x -= e.second;
        }
        return table.begin()->first;
    };
    // The other states' own woods.
    const states::State state = world.settings().state;
    if (state == states::State::Misery) {
        // An oak-hickory plateau: white and red oak, shagbark hickory; red cedar on the thin-soiled
        // glades and old fields, a few pines on the ridges; cottonwood and silver maple in the bottoms.
        if (conifer)
            return h > 120.0f ? pickFrom({{Species::RedCedar, 0.6f}, {Species::PitchPine, 0.4f}}) : Species::RedCedar;
        if (lone)
            return pickFrom({{Species::BurOak, 0.5f}, {Species::WhiteOak, 0.3f}, {Species::Cottonwood, 0.2f}});
        if (bottoms)
            return pickFrom({{Species::Cottonwood, 0.45f}, {Species::SilverMaple, 0.4f}, {Species::BurOak, 0.15f}});
        return pickFrom({{Species::WhiteOak, 0.32f},
                         {Species::ShagbarkHickory, 0.28f},
                         {Species::RedOak, 0.22f},
                         {Species::BurOak, 0.1f},
                         {Species::SugarMaple, 0.08f}});
    }
    if (state == states::State::Mittengan) {
        // Northern woods: sugar maple, birch and oak; white pine, and jack pine on the sand plains;
        // spruce, hemlock and birch on the Upper.
        const bool upper = p.y < -6700.0f;
        if (conifer) {
            if (upper)
                return pickFrom({{Species::Spruce, 0.4f}, {Species::WhitePine, 0.25f}, {Species::Hemlock, 0.2f}, {Species::JackPine, 0.15f}});
            return pickFrom({{Species::WhitePine, 0.45f}, {Species::JackPine, 0.4f}, {Species::RedCedar, 0.15f}});
        }
        if (upper)
            return pickFrom({{Species::PaperBirch, 0.45f}, {Species::SugarMaple, 0.4f}, {Species::RedOak, 0.15f}});
        if (lone)
            return pickFrom({{Species::BurOak, 0.4f}, {Species::WhiteOak, 0.3f}, {Species::SugarMaple, 0.3f}});
        if (bottoms)
            return pickFrom({{Species::SilverMaple, 0.45f}, {Species::Cottonwood, 0.3f}, {Species::SugarMaple, 0.15f}, {Species::PaperBirch, 0.1f}});
        return pickFrom({{Species::SugarMaple, 0.35f},
                         {Species::RedOak, 0.2f},
                         {Species::PaperBirch, 0.15f},
                         {Species::WhiteOak, 0.12f},
                         {Species::ShagbarkHickory, 0.1f},
                         {Species::SilverMaple, 0.08f}});
    }
    if (conifer) {
        if (h > 380.0f || mountain > 0.6f)
            return pickFrom({{Species::Spruce, 0.75f}, {Species::WhitePine, 0.1f}, {Species::Hemlock, 0.15f}});
        if (mountain > 0.1f || h > 90.0f)
            return pickFrom({{Species::WhitePine, 0.45f}, {Species::Hemlock, 0.25f}, {Species::Spruce, 0.3f}});
        // Lowland conifers: red cedar on old fields and dunes, a few planted white pines.
        return pickFrom({{Species::RedCedar, 0.7f}, {Species::WhitePine, 0.3f}});
    }
    if (mountain > 0.1f || h > 90.0f)
        return pickFrom({{Species::PaperBirch, 0.45f}, {Species::SugarMaple, 0.35f}, {Species::RedOak, 0.2f}});
    if (lone)
        return pickFrom({{Species::BurOak, 0.65f}, {Species::WhiteOak, 0.2f}, {Species::Cottonwood, 0.15f}});
    if (bottoms)
        return pickFrom({{Species::Cottonwood, 0.35f}, {Species::SilverMaple, 0.4f}, {Species::SugarMaple, 0.1f}, {Species::RedOak, 0.15f}});
    return pickFrom({{Species::WhiteOak, 0.27f},
                     {Species::RedOak, 0.2f},
                     {Species::ShagbarkHickory, 0.2f},
                     {Species::SugarMaple, 0.2f},
                     {Species::BurOak, 0.08f},
                     {Species::SilverMaple, 0.05f}});
}

} // namespace sandbox::trees
