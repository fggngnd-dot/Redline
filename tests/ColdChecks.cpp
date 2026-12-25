// Headless checks of people in the cold (winter S6: weather/Breath,
// weather/BodyCold, the crowd's winter dress in Pedestrians).
//
//   * breath: the physics of mixing warm wet air into cold air: breath shows at
//     -5 C, barely at 7 C in damp air, never at 18 C; colder makes it thicker;
//     car exhaust steams below freezing but not on a warm day; a breath puff
//     clears on its own, sooner in dry air; a running engine leaves a trail;
//   * wind chill: the NWS table's values (-10 C at 30 km/h feels -20);
//     frostbite times from Environment Canada;
//   * dress: shorts in summer, coats, hats, scarves, gloves and boots on
//     most people when it's bitter; uniforms get the winter issue; the same
//     person always picks the same coat;
//   * Teo's body: comfortable indoors and walking on a cool day, chilled
//     standing in a bitter wind, faster soaked, ~1 C in 15 minutes of icy
//     water; he warms up in a heated car; bitter wind chill gives frostnip in the time the
//     tables say;
//   * in the game: he gets cold out in a January blizzard and says so.
//
// Run RedlineColdChecks; non-zero exit if any check failed.

#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "city/OpenHydrants.h"
#include "weather/BodyCold.h"
#include "weather/Breath.h"
#include "weather/WeatherSystem.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::weather;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

OutsideAir air(float t, float rh, glm::vec3 wind = glm::vec3(0.0f))
{
    OutsideAir a;
    a.temperature = t;
    a.humidity = rh;
    a.wind = wind;
    return a;
}

// Seconds a lone breath stays white (puffs alive after one exhale).
float breathLife(const OutsideAir& a, float* thickest = nullptr)
{
    BreathSystem b;
    float alive = 0.0f;
    for (int i = 0; i < 60 * 12; ++i) {
        b.begin();
        if (i < 60 * 3) // one breath or so
            b.person(1, glm::vec3(0.0f, 1.6f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f), 0.0f);
        b.step(1.0f / 60.0f, a);
        if (b.puffs() > 0)
            alive = float(i) / 60.0f;
        if (thickest)
            *thickest = std::max(*thickest, b.thickest());
    }
    return alive;
}

ColdState expose(ColdInput in, float minutes, ColdState s = {})
{
    for (int i = 0; i < int(minutes * 60.0f); ++i)
        stepCold(s, in, 1.0f);
    return s;
}

} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0); // a crash still shows the section it was in
    std::printf("Breath you can see\n");
    {
        check(saturationVapour(0.0f) > 4.7f && saturationVapour(0.0f) < 5.0f, "saturation at 0 C is ~4.85 g/m^3",
              saturationVapour(0.0f));
        check(saturationVapour(33.0f) > 35.0f && saturationVapour(33.0f) < 37.5f, "and at 33 C ~36 g/m^3 (breath)",
              saturationVapour(33.0f));
        const float cold = BreathSystem::breathShows(air(-5.0f, 0.75f));
        const float bitter = BreathSystem::breathShows(air(-20.0f, 0.75f));
        const float raw = BreathSystem::breathShows(air(7.0f, 0.95f));
        const float dry7 = BreathSystem::breathShows(air(7.0f, 0.5f));
        const float warm = BreathSystem::breathShows(air(18.0f, 0.7f));
        check(cold > 0.15f, "breath shows plainly at -5 C", cold);
        check(bitter > cold, "thicker at -20 C", bitter);
        check(raw > 0.0f && raw < cold, "less on a damp 7 C day", raw);
        check(dry7 < raw, "less in drier air at the same temperature", dry7);
        check(warm == 0.0f, "never at 18 C", warm);
        const float exhaustCold = mostCondensed(air(-5.0f, 0.75f), 80.0f, 76.0f);
        const float exhaustWarm = mostCondensed(air(22.0f, 0.5f), 80.0f, 76.0f);
        check(exhaustCold > 1.0f, "car exhaust steams below freezing (g/m^3 condensed)", exhaustCold);
        check(exhaustWarm == 0.0f, "but not on a warm day", exhaustWarm);
        float thick = 0.0f;
        const float lifeCold = breathLife(air(-10.0f, 0.8f), &thick);
        check(thick > 0.25f && thick < 0.9f, "a breath at -10 C is a plain white wisp, not a solid ball (opacity)", thick);
        const float lifeMild = breathLife(air(3.0f, 0.6f));
        const float lifeWarm = breathLife(air(20.0f, 0.6f));
        check(lifeCold > 2.0f && lifeCold < 11.0f, "at -10 C the breaths hang a moment and clear (last puff, s)", lifeCold);
        check(lifeMild < lifeCold, "they clear sooner at 3 C", lifeMild);
        check(lifeWarm == 0.0f, "nothing at all at 20 C", lifeWarm);
        // A running engine: a steady plume, swept downwind.
        BreathSystem b;
        const OutsideAir a = air(-8.0f, 0.8f, glm::vec3(3.0f, 0.0f, 0.0f));
        for (int i = 0; i < 120; ++i) {
            b.begin();
            b.exhaust(7, glm::vec3(0.0f, 0.3f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f), 15.0f, 75.0f);
            b.step(1.0f / 60.0f, a);
        }
        check(b.puffs() > 15, "an idling car on a -8 C day trails a plume (puffs)", double(b.puffs()));
    }

    std::printf("Wind chill and frostbite\n");
    {
        const float wc = windChillC(-10.0f, 30.0f / 3.6f);
        check(std::abs(wc - (-19.5f)) < 1.0f, "-10 C in a 30 km/h wind feels like ~-20 (NWS)", wc);
        check(windChillC(5.0f, 0.5f) == 5.0f, "no wind, no chill", windChillC(5.0f, 0.5f));
        check(windChill(-10.0f, 30.0f / 3.6f) == wc, "the crowd uses the same formula", windChill(-10.0f, 30.0f / 3.6f));
        check(frostbiteMinutes(-20.0f) > 1e5f, "no frostbite risk at -20", frostbiteMinutes(-20.0f));
        check(std::abs(frostbiteMinutes(-28.0f) - 28.5f) < 3.0f, "~30 minutes at -28", frostbiteMinutes(-28.0f));
        check(frostbiteMinutes(-45.0f) > 4.0f && frostbiteMinutes(-45.0f) < 10.0f, "5-10 minutes at -45", frostbiteMinutes(-45.0f));
    }

    std::printf("Dressing for the weather\n");
    {
        auto count = [](DressTier t, auto pred) {
            int n = 0;
            const std::vector<PedLook> looks = dressedLooks(t);
            for (int i = 0; i < kCivilianLooks; ++i)
                n += pred(looks[size_t(i)].look) ? 1 : 0;
            return n;
        };
        check(dressTierFor(25.0f) == DressTier::Warm && dressTierFor(-15.0f) == DressTier::Bitter, "tiers by the feels-like",
              double(int(dressTierFor(-15.0f))));
        const int shortsSummer = count(DressTier::Warm, [](const CharacterLook& c) { return c.shorts; });
        const int shortsWinter = count(DressTier::Cold, [](const CharacterLook& c) { return c.shorts; });
        check(shortsSummer > 0 && shortsWinter == 0, "shorts in summer, none in the cold", shortsSummer);
        // Summer S10: a muggy heat wave.
        check(dressTierFor(32.0f) == DressTier::Hot, "a 32 C heat index is a heat-wave day", double(int(dressTierFor(32.0f))));
        const int shortsHot = count(DressTier::Hot, [](const CharacterLook& c) { return c.shorts; });
        const int jacketsHot = count(DressTier::Hot, [](const CharacterLook& c) { return c.wearsJacket; });
        const int jacketsWarm = count(DressTier::Warm, [](const CharacterLook& c) { return c.wearsJacket; });
        check(shortsHot > shortsSummer && shortsHot >= kCivilianLooks / 3, "in the heat, shorts everywhere", shortsHot);
        check(jacketsHot < jacketsWarm / 2 + 1, "and the jackets come off", jacketsHot);
        const int coats = count(DressTier::Bitter, [](const CharacterLook& c) { return c.coatLength > 0.0f; });
        const int hats = count(DressTier::Bitter, [](const CharacterLook& c) { return c.hat > 0; });
        const int gloves = count(DressTier::Bitter, [](const CharacterLook& c) { return c.gloves; });
        const int scarves = count(DressTier::Bitter, [](const CharacterLook& c) { return c.scarf; });
        const int boots = count(DressTier::Bitter, [](const CharacterLook& c) { return c.boots; });
        check(coats >= 21, "bitter cold: nearly everyone in a winter coat", coats);
        check(hats >= 16 && gloves >= 18 && scarves >= 14 && boots >= 15, "most in hats, gloves, scarves and boots",
              hats + gloves + scarves + boots);
        const int coolHats = count(DressTier::Cool, [](const CharacterLook& c) { return c.hat > 0; });
        check(coolHats < hats / 2, "on a cool day only a few hats", coolHats);
        const std::vector<PedLook> a = dressedLooks(DressTier::Cold), b = dressedLooks(DressTier::Cold);
        bool same = true;
        for (size_t i = 0; i < a.size(); ++i)
            same = same && a[i].look.coatLength == b[i].look.coatLength && a[i].look.hat == b[i].look.hat;
        check(same, "the same people pick the same coats every time", same ? 1.0 : 0.0);
        const std::vector<PedLook> bitterLooks = dressedLooks(DressTier::Bitter); // kept: a reference into a temporary dangles
        const PedLook& cop = bitterLooks[size_t(responderLook(ResponderLook::OfficerMale))];
        check(cop.look.coatClosed && cop.look.gloves, "officers get the winter issue: closed coat and gloves", cop.look.gloves);
    }

    std::printf("Teo's body in the cold\n");
    {
        ColdInput indoors;
        indoors.airC = -10.0f;
        indoors.sheltered = true;
        check(expose(indoors, 60.0f).chill < 0.05f, "an hour indoors: fine", expose(indoors, 60.0f).chill);
        ColdInput cool;
        cool.airC = 8.0f;
        cool.windMs = 3.0f;
        cool.speed = 1.4f;
        check(expose(cool, 60.0f).chill < 0.3f, "an hour's walk on an 8 C day: fine", expose(cool, 60.0f).chill);
        ColdInput bitter;
        bitter.airC = -12.0f;
        bitter.windMs = 6.0f;
        const ColdState still = expose(bitter, 30.0f);
        check(still.chill > 0.5f && still.chill < 2.0f, "half an hour standing in -12 C and a stiff wind: cold, shivering",
              still.chill);
        check(still.shiver > 0.1f, "and shivering", still.shiver);
        ColdInput walking = bitter;
        walking.speed = 1.5f;
        check(expose(walking, 30.0f).chill < still.chill, "walking keeps him warmer", expose(walking, 30.0f).chill);
        ColdState soaked;
        soaked.wet = 1.0f;
        check(expose(bitter, 30.0f, soaked).chill > still.chill * 1.35f, "soaked through, far colder",
              expose(bitter, 30.0f, soaked).chill);
        ColdInput swim;
        swim.swimming = true;
        swim.waterC = 2.0f;
        const ColdState icy = expose(swim, 15.0f);
        check(icy.chill > 0.6f && icy.chill < 2.0f, "15 minutes in 2 C water: core down ~1 C (2-4 C an hour, clothed)", icy.chill);
        ColdInput car = bitter;
        car.inCar = true;
        const ColdState warmed = expose(car, 20.0f, icy);
        check(warmed.chill < icy.chill - 0.3f, "20 minutes in a heated car warms him back up (shivering helps)", warmed.chill);
        check(warmed.wet < icy.wet, "and dries him out", warmed.wet);
        ColdInput arctic;
        arctic.airC = -30.0f;
        arctic.windMs = 8.0f;
        const float wcA = windChillC(-30.0f, 8.0f * 1.4f);
        const ColdState nip = expose(arctic, frostbiteMinutes(wcA) * 1.05f);
        check(nip.frost >= 1.0f, "bitter wind chill: frostnip on bare skin in the tables' time", nip.frost);
    }

    std::printf("Heat (summer S10)\n");
    {
        check(maxEvaporation(35.0f, 0.75f, 1.0f) < 0.5f * maxEvaporation(35.0f, 0.2f, 1.0f),
              "sweat dries far slower in humid air", maxEvaporation(35.0f, 0.75f, 1.0f));
        ColdInput muggy;
        muggy.airC = 35.0f;
        muggy.humidity = 0.6f;
        muggy.windMs = 1.0f;
        muggy.speed = 1.4f;
        muggy.sun = 1.0f;
        muggy.clo = 0.5f;
        const ColdState walked = expose(muggy, 120.0f);
        std::printf("    two hours' walk at 35 C, 60%%, full sun: core +%.2f K, sweat %.2f\n", double(walked.heat), double(walked.sweat));
        check(walked.heat > 1.0f && walked.heat < 2.5f, "two hours' walk in a muggy 35 C sun: heat exhaustion, not yet stroke", walked.heat);
        ColdInput run = muggy;
        run.speed = 3.2f;
        check(expose(run, 45.0f).heat > 1.0f, "running in it gets him there in 45 minutes", expose(run, 45.0f).heat);
        check(walked.sweat > 0.8f && walked.chill == 0.0f, "drenched in sweat", walked.sweat);
        ColdInput dry = muggy;
        dry.humidity = 0.15f;
        dry.sun = 0.15f;
        check(expose(dry, 60.0f).heat < 0.3f, "the same heat dry and in the shade: he copes", expose(dry, 60.0f).heat);
        ColdInput warmDay = muggy;
        warmDay.airC = 26.0f;
        warmDay.humidity = 0.5f;
        check(expose(warmDay, 60.0f).heat < 0.3f, "a 26 C summer day: fine", expose(warmDay, 60.0f).heat);
        ColdInput car = muggy;
        car.inCar = true;
        const ColdState cooled = expose(car, 30.0f, walked);
        check(cooled.heat < walked.heat - 0.5f, "half an hour in an air-conditioned car brings him down", cooled.heat);
    }

    std::printf("Open hydrants (summer S10)\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        check(city::OpenHydrants::openOdds(26.0f) == 0.0f && city::OpenHydrants::openOdds(38.0f) > 0.3f,
              "nobody opens hydrants on a mild day; plenty do in a heat wave", city::OpenHydrants::openOdds(38.0f));
        auto openAt = [&](glm::vec3 p, float heat) {
            city::OpenHydrants h(world);
            int most = 0;
            for (float hour = 11.0f; hour < 22.0f; hour += 0.25f) {
                h.step(double(hour), heat, p);
                most = std::max(most, int(h.open().size()));
            }
            return most;
        };
        const int hot = openAt({-64.0f, 0.0f, -50.0f}, 38.0f), mild = openAt({-64.0f, 0.0f, -50.0f}, 25.0f);
        const int downtown = openAt({1012.0f, 0.0f, -530.0f}, 38.0f);
        std::printf("    two-flat streets in a heat wave: %d open at once; mild %d; downtown %d\n", hot, mild, downtown);
        check(hot >= 3, "a heat wave opens the two-flat streets' hydrants", hot);
        check(mild == 0, "not on a mild day", mild);
        check(downtown <= hot / 3, "hardly any downtown", downtown);
        city::OpenHydrants h(world);
        h.step(15.0, 38.0f, {-64.0f, 0.0f, -50.0f});
        bool kerbward = !h.open().empty();
        for (const city::OpenHydrant& o : h.open())
            kerbward = kerbward && std::abs(glm::length(o.out) - 1.0f) < 1e-3f;
        check(kerbward || h.open().empty(), "each outlet faces the street", kerbward ? 1.0 : 0.0);
    }

    std::printf("In the game\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.holdWhenWasted = true;
        sim.weather().setDayOfYear(20.0f);
        sim.weather().setRegime(Regime::Blizzard, true);
        sim.weather().pushAnomaly(-12.0f);
        SimInput idle;
        std::vector<std::string> said;
        for (int i = 0; i < 60 * 60 * 6; ++i) { // six minutes standing out in it
            sim.update(idle, Simulation::kStep);
            for (std::string& m : sim.takeMessages())
                said.push_back(std::move(m));
        }
        bool cold = false;
        for (const std::string& m : said)
            cold = cold || m.find("cold") != std::string::npos;
        const WeatherHere here = sim.weather().at(sim.player().feet());
        std::printf("    (%.1f C, wind %.1f m/s, chill %.2f, sheltered %d)\n", double(here.temperature),
                    double(glm::length(here.wind)), double(sim.bodyCold().chill), sim.sheltered() ? 1 : 0);
        check(sim.sheltered() || sim.bodyCold().chill > 0.05f, "out in a January blizzard, Teo starts to chill", sim.bodyCold().chill);
        check(sim.sheltered() || sim.bodyCold().chill < 0.45f || cold, "and says so once it bites", cold ? 1.0 : 0.0);
    }

    std::printf(g_failures == 0 ? "All cold checks passed.\n" : "%d cold check(s) FAILED.\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
