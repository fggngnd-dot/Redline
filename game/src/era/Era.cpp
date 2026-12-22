#include "era/Era.h"

#include <algorithm>
#include <atomic>
#include <cctype>

namespace sandbox::era {

namespace {

const EraInfo kInfo[] = {
    {"today", "Today", 0, 0, 0, -1, "Today"},
    // A warm June night in the middle of the decade: Prohibition, jazz on the
    // South Side, the new towers going up downtown.
    {"1920s", "The 1920s", 1926, 6, 14, 21, "June 14, 1926"},
    // A dry October evening. The fire starts minutes after you land.
    {"1871", "1871", 1871, 10, 8, 20, "October 8, 1871"},
};

EraRules makeToday()
{
    return EraRules{}; // everything as it is
}

EraRules makeTwenties()
{
    EraRules r;
    // The 1923 zoning ordinance: a cornice line of about 264 ft (~22 storeys),
    // with a tower above it on part of the lot (the 1920s showpiece towers
    // reach 30-40 storeys). No glass curtain walls, no bare concrete boxes.
    r.maxFloors = 22;
    r.rareTowerFloors = 40;
    r.towerChance = 0.05f;
    r.glassTowers = false;
    r.modernStyles = false;
    r.expressways = false;  // the first expressways open in the 1950s
    r.elevatedTrains = true; // the L dates from 1892-1907
    r.motorCars = true;
    r.electricLight = true;
    r.neon = true;           // neon reached US shop signs in 1923
    r.modernPolice = false;  // call boxes, touring cars, the first radio cars at the end of the decade
    return r;
}

EraRules makeFire1871()
{
    EraRules r;
    // A city of ~300,000, two thirds wood: balloon-frame cottages and
    // clapboard shops, a few stone and brick blocks downtown of 4-6 storeys.
    r.maxFloors = 6;
    r.rareTowerFloors = 0;
    r.glassTowers = false;
    r.modernStyles = false;
    r.woodBuildings = true;
    r.expressways = false;
    r.elevatedTrains = false;
    r.motorCars = false;     // horses, wagons, omnibuses and horse cars
    r.electricLight = false; // gas lamps on the streets, oil and gas indoors
    r.neon = false;
    r.plankSidewalks = true;
    r.modernPolice = false;
    return r;
}

const EraRules kRules[] = {makeToday(), makeTwenties(), makeFire1871()};

std::atomic<uint8_t> g_current{0};

} // namespace

const EraInfo& info(Era e)
{
    return kInfo[std::min<size_t>(size_t(e), size_t(Era::Count) - 1)];
}

const EraRules& rules(Era e)
{
    return kRules[std::min<size_t>(size_t(e), size_t(Era::Count) - 1)];
}

bool parse(const std::string& text, Era& out)
{
    std::string t;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            t += char(std::tolower(static_cast<unsigned char>(c)));
    if (t == "today" || t == "now" || t == "present" || t == "2026") {
        out = Era::Today;
        return true;
    }
    if (t == "1920s" || t == "20s" || t == "twenties" || t == "roaring" || (t.size() == 4 && t.rfind("192", 0) == 0)) {
        out = Era::Twenties;
        return true;
    }
    if (t == "1871" || t == "fire" || t == "fire1871" || t == "1870s") {
        out = Era::Fire1871;
        return true;
    }
    return false;
}

Era current()
{
    return Era(g_current.load(std::memory_order_relaxed));
}

void setCurrent(Era e)
{
    g_current.store(uint8_t(e), std::memory_order_relaxed);
}

} // namespace sandbox::era
