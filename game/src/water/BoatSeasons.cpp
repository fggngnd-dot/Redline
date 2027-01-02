#include "water/BoatSeasons.h"

#include "Random.h"
#include "water/Boats.h"

#include <algorithm>
#include <cmath>

namespace sandbox::water {

WinterKind winterKind(int model)
{
    switch (BoatModel(model)) {
    // Working boats built or kept for the ice.
    case BoatModel::OreDog:    // the Bulwark: an icebreaking harbour tug
    case BoatModel::Brannigan: // the fireboat stays on call
    case BoatModel::SkirlH6:   // a hovercraft rides the ice like the water
    case BoatModel::Kystvagt45:  // the coast guard keeps a boat on call
    case BoatModel::Isbjorn28:   // an ice-class tug
    case BoatModel::Fjordland62: // the island ferry runs all winter
        return WinterKind::YearRound;
    // Too big for a road trailer: laid up away for the winter.
    case BoatModel::Lightning39:
    case BoatModel::GoldCoast42:
    case BoatModel::WaterTaxi:
    case BoatModel::Stormcrow41:
    case BoatModel::Libeccio33:
    case BoatModel::Solenne40:
    case BoatModel::Fulgore118:
    case BoatModel::RiverCat31:
    case BoatModel::Riverlight98: // the tour season ends in October
    case BoatModel::Laker730:     // lakers lay up when the locks close
    case BoatModel::PaddleDuck: // (racked in a garage)
        return WinterKind::Away;
    default:
        return WinterKind::Trailer;
    }
}

BoatCalendar boatCalendar(uint64_t seed)
{
    Random rng(hashOf(seed, 0x5EA5));
    BoatCalendar c;
    // Out: most through October, bunched toward the end of it (the last good weekends); one in seven
    // leaves it into November while the water stays open.
    const float u = rng.unit();
    c.haul = rng.chance(0.14f) ? kHaulBy + 1.0f + u * (kLastOut - kHaulBy - 1.0f) : kHaulFrom + std::pow(u, 0.7f) * (kHaulBy - kHaulFrom);
    // In: from late April, most in the first half of May, the last by June.
    const float v = rng.unit();
    c.launch = kLaunchFrom + std::pow(v, 1.3f) * (kLaunchBy - kLaunchFrom);
    return c;
}

bool inSeason(int model, const BoatCalendar& cal, float day, float iceCover, float waterC)
{
    if (iceCover > 0.05f)
        return false;
    if (winterKind(model) == WinterKind::YearRound)
        return true;
    day = std::fmod(std::fmod(day, 365.0f) + 365.0f, 365.0f);
    if (day >= std::min(cal.haul, kLastOut) || day < cal.launch)
        return false;
    // A cold spring holds everyone back.
    if (day < kLaunchBy + 30.0f && waterC < kLaunchWaterC)
        return false;
    return true;
}

} // namespace sandbox::water
