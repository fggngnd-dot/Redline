#include "body/Ink.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sandbox::body {

using S = BodySpot;

const uint32_t kSpotsSmall = spotBit(S::Face) | spotBit(S::BehindEar) | spotBit(S::Throat) | spotBit(S::Neck) |
                             spotBit(S::LeftHand) | spotBit(S::RightHand);
const uint32_t kSpotsLimbs = spotBit(S::LeftArm) | spotBit(S::RightArm) | spotBit(S::LeftForearm) | spotBit(S::RightForearm) |
                             spotBit(S::LeftLeg) | spotBit(S::RightLeg) | spotBit(S::LeftThigh) | spotBit(S::RightThigh);
const uint32_t kSpotsTorso = spotBit(S::Chest) | spotBit(S::Back) | spotBit(S::Stomach) | spotBit(S::Ribs);
const uint32_t kSpotsKnuckles = spotBit(S::LeftKnuckles) | spotBit(S::RightKnuckles);

namespace {
const uint32_t kAnyBig = kSpotsLimbs | kSpotsTorso;
const uint32_t kAnyButFace = kAnyBig | spotBit(S::Neck) | spotBit(S::LeftHand) | spotBit(S::RightHand);
const uint32_t kAll = kAnyButFace | kSpotsSmall;
const uint32_t kFaceish = spotBit(S::Face) | spotBit(S::BehindEar) | spotBit(S::Neck) | spotBit(S::Throat);
} // namespace

const char* inkStyleName(InkStyle s)
{
    static const char* n[] = {"American traditional", "Black and grey", "Japanese", "Blackwork", "Fine line", "Lettering",
                              "Shy Town", "Knuckles"};
    return int(s) >= 0 && int(s) < int(InkStyle::Count) ? n[int(s)] : "?";
}

const char* inkSizeName(InkSize s)
{
    static const char* n[] = {"small", "medium", "large"};
    return int(s) >= 0 && int(s) < int(InkSize::Count) ? n[int(s)] : "?";
}
float inkSizeScale(InkSize s) { return s == InkSize::Small ? 0.72f : s == InkSize::Large ? 1.3f : 1.0f; }
float inkSizePrice(InkSize s) { return s == InkSize::Small ? 0.6f : s == InkSize::Large ? 1.7f : 1.0f; }

const std::vector<TattooDesignDef>& tattooTable()
{
    using I = InkStyle;
    static const std::vector<TattooDesignDef> t{
        // Page 0: the C6 sheet (ids fixed by old saves).
        {"Shy Town skyline", "the Shy Town skyline", I::ShyTown, 0, 0, 240, kAnyBig, 0.55f},
        {"Lake Kaskaw anchor", "an anchor", I::Traditional, 0, 1, 180, kAnyButFace, 0.45f},
        {"Rose and dagger", "a rose with a dagger", I::Traditional, 0, 2, 240, kAnyButFace, 0.5f},
        {"Skull with dice", "a skull with dice", I::Traditional, 0, 3, 300, kAnyButFace, 0.55f},
        {"\"MOM\" heart", "a MOM heart", I::Traditional, 0, 4, 120, kAll, 0.5f},
        {"Koi fish", "a koi fish", I::Japanese, 0, 5, 300, kAnyBig, 0.5f},
        {"Barbed wire band", "a barbed wire band", I::Blackwork, 0, -1, 180, kSpotsLimbs, 0.45f},
        {"Grubs bear cub", "a Grubs bear", I::ShyTown, 0, 6, 240, kAnyButFace, 0.55f},
        {"Red six-point star", "a red star", I::ShyTown, 0, 7, 180, kAll, 0.5f},
        // Page 1: traditional and Shy Town flash.
        {"Swallow", "a swallow", I::Traditional, 1, 0, 160, kAll, 0.45f},
        {"Panther head", "a panther", I::Traditional, 1, 1, 260, kAnyButFace, 0.55f},
        {"Eagle and banner", "an eagle", I::Traditional, 1, 2, 320, kAnyBig, 0.5f},
        {"Coiled snake", "a snake", I::Traditional, 1, 3, 240, kAnyButFace, 0.5f},
        {"Lucky horseshoe", "a horseshoe", I::Traditional, 1, 4, 160, kAnyButFace, 0.45f},
        {"Flaming heart", "a flaming heart", I::Traditional, 1, 5, 220, kAnyButFace, 0.5f},
        {"Lighthouse", "a lighthouse", I::Traditional, 1, 6, 240, kAnyBig, 0.5f},
        {"Nautical star", "a nautical star", I::Traditional, 1, 7, 120, kAll, 0.5f},
        {"Winged hourglass", "an hourglass", I::Traditional, 1, 8, 240, kAnyBig, 0.45f},
        {"Spider web", "a spider web", I::Blackwork, 1, 9, 180, kAnyButFace | kFaceish, 0.7f},
        {"The El", "an El train", I::ShyTown, 1, 10, 280, kAnyBig, 0.6f},
        {"Lake wave", "a big wave", I::Japanese, 1, 11, 280, kAnyBig, 0.5f},
        // Page 2: Japanese, black and grey, fine line, lettering.
        {"Peony", "a peony", I::Japanese, 2, 0, 260, kAnyBig, 0.45f},
        {"Cherry blossom branch", "cherry blossoms", I::Japanese, 2, 1, 220, kAnyBig, 0.4f},
        {"Dotwork mandala", "a mandala", I::Blackwork, 2, 2, 300, kAnyBig, 0.45f},
        {"Kaskaw peaks", "mountains in a triangle", I::Blackwork, 2, 3, 200, kAnyButFace, 0.4f},
        {"Pocket watch and rose", "a pocket watch", I::BlackAndGrey, 2, 4, 320, kAnyBig, 0.45f},
        {"Feather and birds", "a feather", I::FineLine, 2, 5, 140, kAll, 0.35f},
        {"\"Loyalty\" script", "the word Loyalty", I::Lettering, 2, 6, 120, kAnyButFace | kFaceish, 0.65f},
        {"\"No Regrets\" script", "the words No Regrets", I::Lettering, 2, 7, 140, kAnyButFace | kFaceish, 0.65f},
        {"Moth", "a moth", I::BlackAndGrey, 2, 8, 220, kAnyButFace | spotBit(S::Throat), 0.5f},
        {"Moon and stars", "a moon and stars", I::FineLine, 2, 9, 160, kAll, 0.4f},
        {"Lightning bolt", "a lightning bolt", I::Traditional, 2, 10, 120, kAll, 0.45f},
        {"Aces", "two aces", I::Traditional, 2, 11, 200, kAnyButFace, 0.5f},
        // Page 3: street.
        {"Money bag", "a money bag", I::Traditional, 3, 0, 200, kAnyButFace, 0.55f},
        {"Crossed six-shooters", "crossed pistols", I::Traditional, 3, 1, 260, kAnyBig, 0.6f},
        {"Teardrop", "a teardrop", I::Blackwork, 3, 2, 90, spotBit(S::Face), 0.95f},
        {"Barcode", "a barcode", I::Blackwork, 3, 3, 120, kAll, 0.7f},
        {"Mixtape", "a cassette tape", I::ShyTown, 3, 4, 200, kAnyBig, 0.45f},
        {"State of Kaskaw", "the state of Kaskaw", I::ShyTown, 3, 5, 160, kAnyButFace, 0.45f},
        // Knuckle words: one word, one hand (the strip under each page's cells).
        {"HOLD", "HOLD", I::Knuckles, 1, 0, 90, kSpotsKnuckles, 0.9f},
        {"FAST", "FAST", I::Knuckles, 1, 1, 90, kSpotsKnuckles, 0.9f},
        {"LOVE", "LOVE", I::Knuckles, 1, 2, 90, kSpotsKnuckles, 0.9f},
        {"HATE", "HATE", I::Knuckles, 1, 3, 90, kSpotsKnuckles, 0.9f},
        {"LAKE", "LAKE", I::Knuckles, 2, 0, 90, kSpotsKnuckles, 0.9f},
        {"SIDE", "SIDE", I::Knuckles, 2, 1, 90, kSpotsKnuckles, 0.9f},
        {"CASH", "CASH", I::Knuckles, 2, 2, 90, kSpotsKnuckles, 0.9f},
        {"ONLY", "ONLY", I::Knuckles, 2, 3, 90, kSpotsKnuckles, 0.9f},
        {"GOOD", "GOOD", I::Knuckles, 3, 0, 90, kSpotsKnuckles, 0.9f},
        {"LUCK", "LUCK", I::Knuckles, 3, 1, 90, kSpotsKnuckles, 0.9f},
        {"TRUE", "TRUE", I::Knuckles, 3, 2, 90, kSpotsKnuckles, 0.9f},
        {"GRIT", "GRIT", I::Knuckles, 3, 3, 90, kSpotsKnuckles, 0.9f},
    };
    return t;
}

int findTattoo(const char* name)
{
    const auto& t = tattooTable();
    for (size_t i = 0; i < t.size(); ++i)
        if (std::strcmp(t[i].name, name) == 0)
            return int(i);
    return -1;
}

bool isKnuckleWord(int design)
{
    const auto& t = tattooTable();
    return design >= 0 && design < int(t.size()) && t[size_t(design)].style == InkStyle::Knuckles;
}

bool tattooFits(int design, BodySpot spot)
{
    const auto& t = tattooTable();
    if (design < 0 || design >= int(t.size()) || int(spot) < 0 || spot >= BodySpot::Count)
        return false;
    return (t[size_t(design)].spots & spotBit(spot)) != 0;
}

const std::vector<FlashSet>& flashSets()
{
    using Z = InkSize;
    static const std::vector<FlashSet> s{
        {"Sailor's set", {{"Lake Kaskaw anchor", S::RightArm, Z::Medium}, {"Swallow", S::LeftArm, Z::Medium},
                          {"Nautical star", S::LeftHand, Z::Small}, {"HOLD", S::LeftKnuckles, Z::Medium},
                          {"FAST", S::RightKnuckles, Z::Medium}}},
        {"Shy Town set", {{"Shy Town skyline", S::Chest, Z::Large}, {"The El", S::RightForearm, Z::Medium},
                          {"Grubs bear cub", S::LeftArm, Z::Medium}, {"Red six-point star", S::Neck, Z::Small}}},
        {"Gambler's set", {{"Skull with dice", S::RightArm, Z::Medium}, {"Aces", S::LeftForearm, Z::Medium},
                           {"Lucky horseshoe", S::RightForearm, Z::Small}, {"CASH", S::LeftKnuckles, Z::Medium},
                           {"ONLY", S::RightKnuckles, Z::Medium}}},
        {"Irezumi set", {{"Koi fish", S::RightArm, Z::Large}, {"Peony", S::RightForearm, Z::Medium},
                         {"Lake wave", S::Back, Z::Large}, {"Cherry blossom branch", S::Ribs, Z::Medium}}},
        {"Blackwork set", {{"Dotwork mandala", S::Chest, Z::Medium}, {"Kaskaw peaks", S::LeftForearm, Z::Medium},
                           {"Barbed wire band", S::RightArm, Z::Medium}, {"Moth", S::Throat, Z::Small}}},
        {"Hard time set", {{"Teardrop", S::Face, Z::Small}, {"Spider web", S::LeftArm, Z::Medium},
                           {"Barcode", S::BehindEar, Z::Small}, {"\"Loyalty\" script", S::Stomach, Z::Large},
                           {"LOVE", S::LeftKnuckles, Z::Medium}, {"HATE", S::RightKnuckles, Z::Medium}}},
    };
    return s;
}

int tattooPrice(int design, InkSize size)
{
    const auto& t = tattooTable();
    const int base = design >= 0 && design < int(t.size()) ? t[size_t(design)].price : 150;
    return int(std::lround(float(base) * inkSizePrice(size) / 5.0f)) * 5;
}

int flashSetPrice(const FlashSet& s)
{
    int sum = 0;
    for (const FlashSet::Piece& p : s.pieces)
        sum += tattooPrice(findTattoo(p.design), p.size);
    return int(std::lround(float(sum) * 0.85f / 5.0f)) * 5;
}

int tattooOption(int design, BodySpot spot, InkSize size, int tiltDegrees)
{
    const int tilt = std::clamp((tiltDegrees + 30) / 15, 0, 4);
    return (design & 0xFF) | ((int(spot) + 1) & 0x1F) << 8 | (int(size) & 3) << 13 | tilt << 15;
}

TattooOrder decodeTattooOption(int option)
{
    TattooOrder o;
    o.design = option & 0xFF;
    const int spot = (option >> 8) & 0x1F;
    o.spot = spot == 0 ? BodySpot::Count : BodySpot(std::min(spot - 1, int(BodySpot::Count)));
    o.size = option < 256 ? InkSize::Medium : InkSize(std::clamp((option >> 13) & 3, 0, 2));
    o.tilt = option < 256 ? 0.0f : float(((option >> 15) & 7) * 15 - 30);
    return o;
}

} // namespace sandbox::body
