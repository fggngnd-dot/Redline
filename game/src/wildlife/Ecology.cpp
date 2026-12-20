#include "Ecology.h"

#include "body/Body.h"

#include <algorithm>
#include <cmath>

namespace sandbox::wildlife {

static_assert(kGameHourSeconds == body::kSecondsPerGameHour, "carcasses keep the body's clock");

const char* carcassStageName(CarcassStage s)
{
    switch (s) {
    case CarcassStage::Fresh: return "fresh";
    case CarcassStage::Bloated: return "bloated";
    case CarcassStage::Decaying: return "rotting";
    case CarcassStage::Remains: return "dried remains";
    case CarcassStage::Bones: return "bones";
    case CarcassStage::Gone: return "gone";
    }
    return "";
}

CarcassStage carcassStage(float h)
{
    if (h < kBloatHours)
        return CarcassStage::Fresh;
    if (h < kDecayHours)
        return CarcassStage::Bloated;
    if (h < kRemainsHours)
        return CarcassStage::Decaying;
    if (h < kBonesHours)
        return CarcassStage::Remains;
    if (h < kGoneHours)
        return CarcassStage::Bones;
    return CarcassStage::Gone;
}

float decayRate(float airC)
{
    // Q10 ~ 2.3 about 20 C; frozen solid below about -2 C barely changes (a little from
    // birds and sun on the hide), and it never runs faster than a hot July afternoon.
    if (airC <= -2.0f)
        return 0.02f;
    const float q = std::pow(2.3f, (std::min(airC, 38.0f) - 20.0f) / 10.0f);
    const float thaw = std::clamp((airC + 2.0f) / 6.0f, 0.0f, 1.0f); // ramps in through the freezing point
    return std::max(0.02f, q * thaw);
}

bool scavenges(SpeciesId id)
{
    switch (id) {
    case SpeciesId::Coyote:
    case SpeciesId::Wolf:
    case SpeciesId::RedFox:
    case SpeciesId::GrayFox:
    case SpeciesId::BlackBear:
    case SpeciesId::Grizzly:
    case SpeciesId::Raccoon:
    case SpeciesId::Opossum:
    case SpeciesId::Wolverine:
    case SpeciesId::Boar:
    case SpeciesId::Hyena:
    case SpeciesId::Badger:
        return true;
    default: return false;
    }
}

CarrionBirds carrionBirds(float day, float hour, float decayHours, float rnd)
{
    CarrionBirds out;
    const bool daylight = hour < 0.0f || (hour > 7.5f && hour < 18.5f); // vultures need the thermals
    if (!daylight)
        return out;
    // Turkey vultures are in Kaskaw from about the middle of March to the end of October,
    // and find carrion by smell, the riper the better (a few hours in).
    const bool vultureMonths = day < 0.0f || (day > 74.0f && day < 304.0f);
    if (vultureMonths && decayHours > 4.0f) {
        out.kind = BirdKind::Vulture;
        out.count = 3 + int(rnd * 6.0f);
        return out;
    }
    // In winter bald eagles come down off the rivers to a carcass; crows any time of year.
    if (!vultureMonths && rnd < 0.35f) {
        out.kind = BirdKind::BaldEagle;
        out.count = 1 + int(rnd * 5.0f);
        return out;
    }
    out.kind = BirdKind::Crow;
    out.count = 4 + int(rnd * 7.0f);
    return out;
}

float eatRate(SpeciesId eater)
{
    // A wolf can bolt 9 kg at a sitting; a coyote 2-3; a black bear a good 10; a fox ~1.
    switch (eater) {
    case SpeciesId::Wolf: return 9.0f;
    case SpeciesId::Grizzly: return 14.0f;
    case SpeciesId::BlackBear: return 10.0f;
    case SpeciesId::Coyote: return 3.0f;
    case SpeciesId::RedFox:
    case SpeciesId::GrayFox: return 1.0f;
    case SpeciesId::Raccoon:
    case SpeciesId::Opossum: return 0.6f;
    case SpeciesId::Boar: return 4.0f;
    case SpeciesId::Hyena: return 8.0f;
    case SpeciesId::Wolverine: return 3.0f;
    default: {
        const float m = species(eater).massKg;
        return std::clamp(m * 0.08f, 0.5f, 20.0f);
    }
    }
}

float carcassMeat(SpeciesId id, float massKg)
{
    (void)id;
    return std::max(0.5f, massKg * 0.6f);
}

} // namespace sandbox::wildlife
