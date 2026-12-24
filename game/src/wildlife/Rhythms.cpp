#include "Rhythms.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sandbox::wildlife {
namespace {

constexpr float kPi = 3.14159265f;

// Month starts (day of the year), for writing the table in dates.
constexpr int Jan = 1, Feb = 32, Mar = 60, Apr = 91, May = 121, Jun = 152, Jul = 182, Aug = 213, Sep = 244, Oct = 274,
              Nov = 305, Dec = 335;

Rhythm make(SpeciesId id)
{
    Rhythm r;
    switch (id) {
    // --- Deer and their kin: crepuscular, a fall rut, spotted young in June. ---
    case SpeciesId::Whitetail:
        // Rut late Oct to early Dec, peak ~Nov 12 (Illinois DNR); fawns ~June 1, twins common,
        // spotted for 3-4 months. Yards up in conifers in deep snow. Does live in about a square mile.
        r = {Activity::Crepuscular, Oct + 20, Nov + 11, Dec + 8, true, Jun, 2, 110, 14};
        r.yards = true;
        r.homeRange = 700.0f;
        break;
    case SpeciesId::MuleDeer:
        r = {Activity::Crepuscular, Nov + 5, Nov + 27, Dec + 20, true, Jun + 14, 2, 110, 14};
        r.descends = true;
        r.homeRange = 1600.0f;
        break;
    case SpeciesId::Elk:
        // Bulls bugle from late August, peak about Sep 25, done by mid October; calves ~June 1.
        r = {Activity::Crepuscular, Aug + 28, Sep + 24, Oct + 18, true, Jun, 1, 120, 10};
        r.descends = true;
        r.homeRange = 2600.0f;
        break;
    case SpeciesId::Moose:
        r = {Activity::Crepuscular, Sep + 10, Oct, Oct + 25, true, May + 24, 1, 150, 4};
        r.homeRange = 2400.0f;
        break;
    case SpeciesId::Pronghorn:
        r = {Activity::Diurnal, Sep, Sep + 18, Oct + 5, true, May + 30, 2, 90, 10};
        r.descends = true;
        r.homeRange = 3000.0f;
        break;
    case SpeciesId::Bison:
        // The bison rut is high summer: bulls wallow, bellow and butt heads in late July.
        r = {Activity::Diurnal, Jul + 5, Jul + 31, Sep + 1, true, May, 1, 120, 1};
        r.homeRange = 5000.0f;
        break;
    case SpeciesId::Bighorn:
        // Rams clash head-on in November and December; lambs in late May. They winter low.
        r = {Activity::Diurnal, Nov + 10, Dec, Dec + 25, true, May + 20, 1, 100, 3};
        r.descends = true;
        r.homeRange = 2000.0f;
        break;
    case SpeciesId::MountainGoat:
        r = {Activity::Diurnal, Oct + 31, Nov + 18, Dec + 10, true, May + 27, 1, 100, 2};
        r.descends = true;
        r.homeRange = 1800.0f;
        break;
    case SpeciesId::WildHorse:
    case SpeciesId::Burro:
        r = {Activity::Diurnal, Apr + 15, May + 20, Jul + 15, true, Apr + 25, 1, 120, 0};
        r.homeRange = 4000.0f;
        break;
    case SpeciesId::Boar:
        // Feral hogs go nocturnal where they're hunted; striped piglets most of the year (peak spring).
        r = {Activity::Nocturnal, Nov + 15, Dec + 15, Jan + 31, true, Mar + 20, 5, 75, 10};
        r.homeRange = 1500.0f;
        break;
    // --- Bears: den up all winter, cubs come out with their mothers in April. ---
    case SpeciesId::BlackBear:
        // Illinois/Wisconsin: denning late Nov to late Mar; cubs born in the den in January, out in April.
        r = {Activity::Diurnal, Jun, Jun + 24, Jul + 20, false, Jan + 20, 2, 300, 80};
        r.dormancy = Dormancy::Hibernates;
        r.denFrom = Nov + 25;
        r.denTo = Mar + 28;
        r.homeRange = 3000.0f;
        break;
    case SpeciesId::Grizzly:
        r = {Activity::Diurnal, May + 15, Jun + 10, Jul + 10, false, Jan + 25, 2, 300, 90};
        r.dormancy = Dormancy::Hibernates;
        r.denFrom = Nov + 10;
        r.denTo = Apr + 12;
        r.homeRange = 8000.0f;
        break;
    // --- Wild dogs: winter breeding, pups at the den in spring, out with the pack by late summer. ---
    case SpeciesId::Wolf:
        r = {Activity::Cathemeral, Jan + 25, Feb + 18, Mar + 10, false, Apr + 20, 3, 200, 75};
        r.homeRange = 9000.0f;
        break;
    case SpeciesId::Coyote:
        r = {Activity::Nocturnal, Jan + 20, Feb + 10, Mar + 5, false, Apr + 15, 3, 150, 60};
        r.homeRange = 2500.0f;
        break;
    case SpeciesId::RedFox:
        r = {Activity::Nocturnal, Dec + 20, Jan + 25, Feb + 28, false, Mar + 25, 3, 120, 35};
        r.homeRange = 1200.0f;
        break;
    case SpeciesId::GrayFox:
        r = {Activity::Nocturnal, Jan + 25, Feb + 20, Mar + 15, false, Apr + 10, 3, 120, 35};
        r.homeRange = 1000.0f;
        break;
    // --- Cats. ---
    case SpeciesId::Cougar: r = {Activity::Crepuscular}; r.homeRange = 7000.0f; break;
    case SpeciesId::Bobcat:
        r = {Activity::Crepuscular, Feb, Feb + 25, Mar + 25, false, May, 2, 120, 50};
        r.homeRange = 2000.0f;
        break;
    case SpeciesId::Lynx:
        r = {Activity::Nocturnal, Mar, Mar + 20, Apr + 10, false, May + 25, 2, 120, 50};
        r.homeRange = 3000.0f;
        break;
    // --- Small mammals. ---
    case SpeciesId::Cottontail: r = {Activity::Crepuscular}; r.homeRange = 150.0f; break;
    case SpeciesId::Jackrabbit: r = {Activity::Nocturnal}; r.homeRange = 600.0f; break;
    case SpeciesId::Squirrel: r = {Activity::Diurnal}; r.homeRange = 120.0f; break;
    case SpeciesId::Raccoon:
        r = {Activity::Nocturnal, Feb, Feb + 25, Mar + 25, false, May, 3, 110, 60};
        r.dormancy = Dormancy::Torpor;
        r.coldBelow = -6.0f;
        r.homeRange = 600.0f;
        break;
    case SpeciesId::Opossum:
        r = {Activity::Nocturnal};
        r.dormancy = Dormancy::Torpor;
        r.coldBelow = -7.0f;
        r.homeRange = 500.0f;
        break;
    case SpeciesId::Skunk:
        // Kits trail their mother in single file in June.
        r = {Activity::Nocturnal, Feb + 15, Mar, Mar + 20, false, May + 10, 4, 80, 45};
        r.dormancy = Dormancy::Torpor;
        r.coldBelow = -4.0f;
        r.homeRange = 600.0f;
        break;
    case SpeciesId::Badger:
        r = {Activity::Nocturnal};
        r.dormancy = Dormancy::Torpor;
        r.coldBelow = -8.0f;
        r.homeRange = 1200.0f;
        break;
    case SpeciesId::Armadillo:
        r = {Activity::Nocturnal};
        r.dormancy = Dormancy::Torpor;
        r.coldBelow = 2.0f; // no fat to speak of: a hard freeze keeps them in
        r.homeRange = 400.0f;
        break;
    case SpeciesId::Groundhog:
        // True hibernators: in by late October, out in February (Groundhog Day) or March.
        r = {Activity::Diurnal, Mar, Mar + 15, Apr, false, Apr + 20, 4, 70, 40};
        r.dormancy = Dormancy::Hibernates;
        r.denFrom = Oct + 20;
        r.denTo = Feb + 25;
        r.homeRange = 250.0f;
        break;
    case SpeciesId::Porcupine: r = {Activity::Nocturnal}; r.homeRange = 600.0f; break;
    case SpeciesId::Beaver:
        r = {Activity::Nocturnal};
        r.dormancy = Dormancy::Torpor; // in the lodge under the ice, living off the food pile
        r.coldBelow = -3.0f;
        r.homeRange = 500.0f;
        break;
    case SpeciesId::Otter: r = {Activity::Cathemeral}; r.homeRange = 2500.0f; break;
    case SpeciesId::Wolverine: r = {Activity::Cathemeral}; r.homeRange = 9000.0f; break;
    // --- Cold-blooded. ---
    case SpeciesId::Alligator:
        // Gators bellow in a chorus in April and May; they go still and sink low below ~13 C.
        r = {Activity::Diurnal, Apr + 5, Apr + 30, May + 31, false, 0, 0, 0, 0};
        r.dormancy = Dormancy::Brumates;
        r.coldBelow = 13.0f;
        r.homeRange = 900.0f;
        break;
    case SpeciesId::Crocodile:
    case SpeciesId::Komodo:
    case SpeciesId::Iguana:
        r = {Activity::Diurnal};
        r.dormancy = Dormancy::Brumates;
        r.coldBelow = 14.0f;
        r.homeRange = 800.0f;
        break;
    case SpeciesId::SnappingTurtle:
        r = {Activity::Diurnal};
        r.dormancy = Dormancy::Brumates;
        r.coldBelow = 9.0f;
        r.homeRange = 400.0f;
        break;
    // --- Big Ernie's escapees: their own clocks, no seasons to speak of. ---
    case SpeciesId::Tiger:
    case SpeciesId::Jaguar:
    case SpeciesId::Hyena: r = {Activity::Nocturnal}; r.homeRange = 6000.0f; break;
    case SpeciesId::Lion: r = {Activity::Nocturnal}; r.homeRange = 6000.0f; break;
    case SpeciesId::SnowLeopard: r = {Activity::Crepuscular}; r.homeRange = 6000.0f; break;
    case SpeciesId::Hippo: r = {Activity::Nocturnal}; r.homeRange = 1500.0f; break; // in the water by day, grazing at night
    case SpeciesId::Capybara: r = {Activity::Crepuscular}; r.homeRange = 600.0f; break;
    case SpeciesId::Kangaroo: r = {Activity::Crepuscular}; r.homeRange = 1500.0f; break;
    default: r = {Activity::Diurnal}; r.homeRange = 3000.0f; break; // zebra, giraffe, elephant, rhino, buffalo, camel, llama
    }
    return r;
}

const std::array<Rhythm, kSpeciesCount>& table()
{
    static const std::array<Rhythm, kSpeciesCount> t = [] {
        std::array<Rhythm, kSpeciesCount> a{};
        for (int i = 0; i < kSpeciesCount; ++i)
            a[size_t(i)] = make(SpeciesId(i));
        return a;
    }();
    return t;
}

// Signed days from `from` to `to` around the year, -182..182.
float dayDelta(float from, float to)
{
    float d = std::fmod(to - from, 365.0f);
    if (d > 182.5f)
        d -= 365.0f;
    if (d < -182.5f)
        d += 365.0f;
    return d;
}

bool inSpan(float day, int from, int to)
{
    if (from <= to)
        return day >= float(from) && day < float(to) + 1.0f;
    return day >= float(from) || day < float(to) + 1.0f; // wraps over the new year
}

float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

const Rhythm& rhythm(SpeciesId id) { return table()[size_t(std::clamp(int(id), 0, kSpeciesCount - 1))]; }

// Kaskaw at ~42 N on Central time, with the clocks never changed (the game keeps standard time):
// sunrise ~7:15 at the winter solstice, ~4:15 at the summer one; sunset ~16:25 .. ~19:30.
float sunrise(float day) { return 5.75f - 1.5f * std::cos(2.0f * kPi * (day - 172.0f) / 365.0f); }
float sunset(float day) { return 17.95f + 1.55f * std::cos(2.0f * kPi * (day - 172.0f) / 365.0f); }

float activityAt(SpeciesId id, float hour, float day)
{
    const Rhythm& r = rhythm(id);
    const float rise = sunrise(day), set = sunset(day);
    auto near = [&](float centre, float width) {
        float d = std::abs(hour - centre);
        d = std::min(d, 24.0f - d);
        return std::exp(-0.5f * (d / width) * (d / width));
    };
    // Daylight 0..1 with an hour of twilight each end.
    const float light = smooth((hour - (rise - 0.5f)) / 1.0f) * smooth(((set + 0.5f) - hour) / 1.0f);
    switch (r.activity) {
    case Activity::Diurnal:
        // Busy all day, with a lull in the heat of the afternoon and the best of it after sunrise.
        return std::clamp(0.06f + 0.8f * light + 0.15f * near(rise + 1.5f, 1.5f) - 0.15f * near(13.5f, 1.5f), 0.0f, 1.0f);
    case Activity::Crepuscular: {
        // Peaks at first and last light, feeding on and off through the night, bedded at midday.
        const float peaks = std::max(near(rise + 0.3f, 1.2f), near(set - 0.2f, 1.3f));
        const float night = 1.0f - light;
        return std::clamp(0.12f + 0.88f * peaks + 0.33f * night * (1.0f - peaks), 0.0f, 1.0f);
    }
    case Activity::Nocturnal: {
        const float dusk = near(set + 1.5f, 2.0f);
        return std::clamp(0.05f + 0.75f * (1.0f - light) + 0.2f * dusk, 0.0f, 1.0f);
    }
    case Activity::Cathemeral:
    default:
        // Bouts round the clock, a bit livelier at dawn and dusk.
        return std::clamp(0.45f + 0.35f * std::max(near(rise, 1.5f), near(set, 1.5f)) +
                              0.12f * std::sin(hour * 2.0f * kPi / 6.0f + float(id)),
                          0.0f, 1.0f);
    }
}

float rutAt(SpeciesId id, float day)
{
    const Rhythm& r = rhythm(id);
    if (r.rutPeak == 0)
        return 0.0f;
    const float d = dayDelta(float(r.rutPeak), day);
    const float before = std::max(1.0f, dayDelta(float(r.rutFrom), float(r.rutPeak)));
    const float after = std::max(1.0f, dayDelta(float(r.rutPeak), float(r.rutTo)));
    const float x = d < 0.0f ? 1.0f + d / before : 1.0f - d / after;
    if (x <= 0.0f)
        return 0.0f;
    return smooth(x) * (0.35f + 0.65f * x); // the run-up builds slowly; the peak is the peak
}

float daysSinceBirth(SpeciesId id, float day)
{
    const Rhythm& r = rhythm(id);
    if (r.birth == 0)
        return -1000.0f;
    float d = std::fmod(day - float(r.birth) + 365.0f, 365.0f);
    if (d > 185.0f)
        d -= 365.0f;
    return d;
}

float youngAge(SpeciesId id, float day)
{
    const Rhythm& r = rhythm(id);
    if (r.birth == 0 || r.litterMax == 0)
        return -1.0f;
    float d = std::fmod(day - float(r.birth) + 365.0f, 365.0f); // 0..365 since the last birthing
    if (d < float(r.emerge) || d > float(r.youngDays))
        return -1.0f;
    return d;
}

float youngScale(SpeciesId id, float ageDays)
{
    const Rhythm& r = rhythm(id);
    if (r.youngDays <= 0)
        return 1.0f;
    // Newborn whitetail fawns stand ~45% of a doe's shoulder height; they close most of the gap in a summer.
    const float t = std::clamp(ageDays / float(r.youngDays), 0.0f, 1.0f);
    const float born = id == SpeciesId::Whitetail || id == SpeciesId::MuleDeer || id == SpeciesId::Elk ||
                               id == SpeciesId::Moose || id == SpeciesId::Pronghorn || id == SpeciesId::WildHorse ||
                               id == SpeciesId::Burro || id == SpeciesId::Bison || id == SpeciesId::Bighorn ||
                               id == SpeciesId::MountainGoat
                           ? 0.45f
                           : 0.3f; // cubs, pups and kits come out of the den small
    return born + (0.82f - born) * std::sqrt(t);
}

float dormant(SpeciesId id, float day, float airC)
{
    const Rhythm& r = rhythm(id);
    switch (r.dormancy) {
    case Dormancy::Hibernates: {
        if (!inSpan(day, r.denFrom, r.denTo))
            return 0.0f;
        // A week each side where some are in and some still about.
        const float in = smooth(dayDelta(float(r.denFrom), day) / 10.0f + 0.3f);
        const float out = smooth(dayDelta(day, float(r.denTo)) / 10.0f + 0.3f);
        return std::min(in, out);
    }
    case Dormancy::Torpor:
    case Dormancy::Brumates: return smooth((r.coldBelow + 2.0f - airC) / 4.0f);
    case Dormancy::None:
    default: return 0.0f;
    }
}

float antlerGrowth(SpeciesId id, float day, bool& velvet)
{
    velvet = false;
    int castFrom, growFrom, grown, clean;
    switch (id) {
    // Whitetail bucks drop their antlers Jan-Mar, start again in April, full by mid August,
    // and rub the velvet off in early September (Illinois DNR, Penn State extension).
    case SpeciesId::Whitetail: castFrom = Jan + 25, growFrom = Apr, grown = Aug + 15, clean = Sep + 5; break;
    case SpeciesId::MuleDeer: castFrom = Feb + 10, growFrom = Apr + 10, grown = Aug + 20, clean = Sep + 10; break;
    // Bull elk cast in March, grow ~1 inch a day through summer, shed the velvet in late August.
    case SpeciesId::Elk: castFrom = Mar + 10, growFrom = Apr + 5, grown = Aug + 5, clean = Aug + 25; break;
    // Moose cast earliest, in December and January.
    case SpeciesId::Moose: castFrom = Dec + 15, growFrom = Apr + 10, grown = Aug + 15, clean = Sep + 1; break;
    default: return 1.0f;
    }
    // Days from the cast date, wrapping round the year.
    const float sinceCast = std::fmod(day - float(castFrom) + 365.0f, 365.0f);
    const float growStart = std::fmod(float(growFrom - castFrom) + 365.0f, 365.0f);
    const float growEnd = std::fmod(float(grown - castFrom) + 365.0f, 365.0f);
    const float cleanAt = std::fmod(float(clean - castFrom) + 365.0f, 365.0f);
    if (sinceCast < growStart)
        return 0.0f;
    if (sinceCast < cleanAt)
        velvet = true;
    if (sinceCast < growEnd)
        return std::clamp((sinceCast - growStart) / (growEnd - growStart), 0.0f, 1.0f);
    return 1.0f;
}

float winterPull(float day, float snowDepth)
{
    // By the calendar: from late November to early April, deepest in February.
    const float cal = smooth(0.5f + 0.75f * std::cos(2.0f * kPi * (day - 40.0f) / 365.0f));
    const float snow = smooth(snowDepth / 0.45f); // half a metre of snow drives everything down
    return std::clamp(std::max(cal * 0.8f, snow), 0.0f, 1.0f);
}

} // namespace sandbox::wildlife
