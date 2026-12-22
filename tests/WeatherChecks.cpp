// Headless checks of Kaskaw's weather (game/src/weather/WeatherSystem):
//
//   * the same seed gives the same weather, step for step;
//   * the regime chain: a month of July weather has fair days, rain and
//     thunderstorms, never jumps from fair straight to steady rain, and rains
//     a believable share of the time;
//   * a thunderstorm's life: towers first, then heavy rain, lightning and a
//     gust front running ahead, then it dies away;
//   * weather has a place: a storm over the Ironbacks while Shy Town is dry;
//   * a squall line crosses the island with violent gusts and heavy rain;
//   * lake effect: bands lie downwind of Lake Kaskaw, on land, after a long fetch;
//   * the ground soaks in rain and dries afterwards;
//   * lightning: flashes, a quarter or so to the ground, thunder arriving at 343 m/s;
//   * the physics helpers (rain visibility, road water film) and saving.
//
// Run RedlineWeatherChecks; non-zero exit if any check failed.

#include "weather/WeatherSystem.h"
#include "weather/WindShelter.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <sstream>
#include <string>

using namespace sandbox::weather;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

constexpr float kStep = 1.0f / 60.0f;

void run(WeatherSystem& w, float gameSeconds, float hour = 15.0f, float step = 0.5f)
{
    for (float t = 0.0f; t < gameSeconds; t += step)
        w.step(step, hour, glm::vec3(0.0f));
}

const glm::vec3 kShyTown{900.0f, 0.0f, -500.0f};    // downtown (The Ring), on the lake's west shore
const glm::vec3 kIronbacks{-5200.0f, 0.0f, 0.0f};   // up in the mountains

} // namespace

int main()
{
    std::printf("Determinism\n");
    {
        WeatherSystem a(42), b(42);
        a.setRegime(Regime::Thunderstorms, true);
        b.setRegime(Regime::Thunderstorms, true);
        for (int i = 0; i < 60 * 600; ++i) {
            a.step(kStep, 15.0f, glm::vec3(0.0f));
            b.step(kStep, 15.0f, glm::vec3(0.0f));
        }
        const WeatherHere ha = a.at(kShyTown), hb = b.at(kShyTown);
        check(a.cells().size() == b.cells().size() && a.regime() == b.regime(), "same seed, same cells and regime", double(a.cells().size()));
        check(ha.rainRate == hb.rainRate && ha.cloudCover == hb.cloudCover && ha.wind == hb.wind, "same seed, same weather in Shy Town", ha.cloudCover);
        WeatherSystem c(43);
        c.setRegime(Regime::Thunderstorms, true);
        run(c, 600.0f);
        bool differs = c.cells().size() != a.cells().size();
        for (size_t i = 0; !differs && i < c.cells().size(); ++i)
            differs = c.cells()[i].pos != a.cells()[i].pos;
        check(differs, "another seed, other storms", double(c.cells().size()));
    }

    std::printf("A month of July\n");
    {
        WeatherSystem w(7);
        w.setMonth(7);
        int seen[int(Regime::Count)] = {};
        int fairToRainy = 0;
        Regime last = w.regime();
        int rainySamples = 0, samples = 0, heavy = 0;
        float maxRain = 0.0f;
        // 30 days of weather = 30*24*3600/8 game seconds, in 4 s steps.
        const float total = 30.0f * 24.0f * 3600.0f / w.timeScale;
        for (float t = 0.0f; t < total; t += 4.0f) {
            const float hour = std::fmod(t * w.timeScale / 3600.0f, 24.0f);
            w.step(4.0f, hour, glm::vec3(0.0f));
            if (w.regime() != last) {
                if (last == Regime::Fair && w.regime() == Regime::Rainy)
                    ++fairToRainy;
                last = w.regime();
            }
            ++seen[int(w.regime())];
            const float r = w.at(kShyTown).rainRate;
            ++samples;
            rainySamples += r > 0.5f ? 1 : 0;
            heavy += r > 20.0f ? 1 : 0;
            maxRain = std::max(maxRain, r);
        }
        check(seen[int(Regime::Fair)] > 0 && seen[int(Regime::Thunderstorms)] > 0 && seen[int(Regime::Overcast)] > 0,
              "fair, overcast and thunderstorm days all happen", double(seen[int(Regime::Thunderstorms)]) / samples);
        check(seen[int(Regime::LakeEffect)] == 0, "no lake effect in July", seen[int(Regime::LakeEffect)]);
        check(fairToRainy == 0, "never fair straight to steady rain (clouds build first)", fairToRainy);
        const double share = double(rainySamples) / samples;
        check(share > 0.02 && share < 0.3, "it rains in Shy Town a believable share of the time (2-30%)", share);
        check(heavy > 0 && maxRain > 25.0f, "and now and then it pours", maxRain);
    }

    std::printf("A thunderstorm's life\n");
    {
        WeatherSystem w(11);
        w.setRegime(Regime::Fair, true);
        w.timeScale = 8.0f;
        w.spawnStorm({0.0f, 0.0f}, CellKind::Thunderstorm, 0.8f);
        // Wind the storm back to its start to watch it grow.
        WeatherSystem young(11);
        young.setRegime(Regime::Fair, true);
        std::ostringstream save;
        w.save(save);
        std::string text = save.str();
        // (spawnStorm makes it mature: check the mature storm first.)
        const Cell c = w.cells().front();
        const glm::vec3 centre{c.pos.x, 0.0f, c.pos.y};
        const WeatherHere core = w.at(centre);
        check(core.rainRate > 30.0f, "mature storm: heavy rain at the core (mm/h)", core.rainRate);
        check(core.cloudCover > 0.9f && core.towering > 0.5f, "under a storm tower", core.towering);
        check(core.severity > 0.5f, "a storm's severity", core.severity);
        check(core.cloudBase < 600.0f, "the cloud base comes right down in the downpour (m)", core.cloudBase);
        const glm::vec2 move = glm::normalize(c.vel);
        const float ring = c.radius * (0.8f + 0.5f * c.strength());
        const glm::vec3 ahead = centre + glm::vec3(move.x, 0.0f, move.y) * ring;
        const glm::vec3 behind = centre - glm::vec3(move.x, 0.0f, move.y) * ring;
        WeatherSystem calm(11);
        calm.setRegime(Regime::Fair, true);
        const float base = glm::length(calm.at(ahead).wind);
        const float gust = glm::length(w.at(ahead).wind);
        check(w.at(ahead).gustFront > 0.2f && gust > base + 6.0f, "a gust front runs ahead of it (m/s)", gust);
        check(w.at(ahead).gustFront > w.at(behind).gustFront, "stronger ahead than behind", w.at(behind).gustFront);
        int flashes = 0, ground = 0;
        float minutes = 0.0f;
        size_t heard = 0;
        for (int i = 0; i < 60 * 600 && !w.cells().empty(); ++i) { // until it dies (at most 10 game minutes)
            const float before = w.clock() / w.timeScale;
            w.step(kStep, 15.0f, glm::vec3(0.0f));
            minutes += kStep / 60.0f;
            for (const Flash& f : w.lightningStrikes()) {
                ++flashes;
                ground += f.ground ? 1 : 0;
            }
            heard += w.thunderBetween(centre + glm::vec3(3430.0f, 0.0f, 0.0f), before, w.clock() / w.timeScale).size();
        }
        const double perMinute = minutes > 0.0f ? flashes / minutes : 0.0;
        check(perMinute > 1.0 && perMinute < 10.0, "lightning: a few flashes a minute while it lasts", perMinute);
        const double share = flashes ? double(ground) / flashes : 0.0;
        check(share > 0.08 && share < 0.55, "a share of them strike the ground", share);
        check(heard > 0 && heard <= size_t(flashes), "their thunder reaches a listener 3.4 km off", double(heard));
        run(w, c.life / w.timeScale + 10.0f);
        bool gone = true;
        for (const Cell& k : w.cells())
            gone = gone && k.kind != CellKind::Thunderstorm;
        check(gone, "and then the storm dies away", double(w.cells().size()));
        // A storm starting from scratch: towers, then rain.
        Cell s;
        s.kind = CellKind::Thunderstorm;
        s.life = 3000.0f;
        s.age = 300.0f;
        const float early = s.strength();
        s.age = 1200.0f;
        const float mature = s.strength();
        s.age = 2900.0f;
        const float dying = s.strength();
        check(early > 0.0f && early < mature && dying < mature && mature > 0.99f, "grows, matures, dies (life cycle)", early);
        (void)text;
    }

    std::printf("Weather has a place\n");
    {
        WeatherSystem w(5);
        w.setRegime(Regime::Fair, true);
        w.spawnStorm({kIronbacks.x, kIronbacks.z}, CellKind::Supercell, 0.95f);
        const WeatherHere hills = w.at(kIronbacks), town = w.at(kShyTown);
        check(hills.rainRate > 40.0f && hills.severity > 0.7f, "a supercell over the Ironbacks...", hills.rainRate);
        check(town.rainRate < 0.5f && town.severity < 0.1f, "...while Shy Town stays dry", town.rainRate);
        check(w.flashAt(kShyTown) <= w.flashAt(kIronbacks) + 1e-6f, "its lightning brightest close by", w.flashAt(kIronbacks));
    }

    std::printf("A supercell's shape: rain core ahead, rain-free base behind\n");
    {
        WeatherSystem w(5);
        w.setRegime(Regime::Fair, true);
        const glm::vec2 over(kIronbacks.x, kIronbacks.z);
        const glm::vec2 motion = w.spawnSupercellOver(over, 0.95f, glm::vec2(13.0f, -4.0f));
        const Cell& c = w.cells().back();
        check(glm::length(c.updraft() - over) < 1.0f, "placed with its updraft where asked", glm::length(c.updraft() - over));
        const glm::vec2 d = glm::normalize(motion), left(d.y, -d.x);
        const auto rainAt = [&](glm::vec2 p) { return w.at(glm::vec3(p.x, 0.0f, p.y)).rainRate; };
        const float base = rainAt(over);
        const float core = rainAt(c.pos + (0.25f * d + 0.15f * left) * c.radius);
        check(base < 3.0f, "under the updraft: the rain-free base (mm/h)", base);
        check(core > 50.0f, "ahead and left: the heavy core (mm/h)", core);
        {
            const auto baseAt = [&](glm::vec2 p) { return w.at(glm::vec3(p.x, 0.0f, p.y)).cloudBase; };
            const float wall = baseAt(over), flank = baseAt(over - d * (0.4f * c.radius));
            std::printf("    cloud base under the updraft %.0f m, out on the rear flank %.0f m\n", wall, flank);
            check(wall < flank - 150.0f && wall >= 250.0f, "the wall cloud hangs lower under the updraft (m)", wall);
        }
        float hook = 0.0f;
        for (int a = 0; a < 36; ++a) {
            const float t = float(a) * 6.2832f / 36.0f;
            hook = std::max(hook, rainAt(over + glm::vec2(std::cos(t), std::sin(t)) * 0.17f * c.radius));
        }
        check(hook > 8.0f && hook < core, "a thin curtain of rain wraps round it (the hook)", hook);
        check(w.at(glm::vec3(over.x, 0.0f, over.y)).tornadic > 0.5f, "and that's where it looks tornadic (green only here)",
              w.at(glm::vec3(over.x, 0.0f, over.y)).tornadic);
    }

    std::printf("A squall line crossing the island\n");
    {
        WeatherSystem w(9);
        w.setRegime(Regime::Squall, true);
        bool line = false;
        for (const Cell& c : w.cells())
            line = line || c.kind == CellKind::SquallLine;
        check(line, "a squall line comes in", double(w.cells().size()));
        float peakRain = 0.0f, peakWind = 0.0f, peakGust = 0.0f;
        const glm::vec3 east{4000.0f, 0.0f, 4500.0f}; // out east, on the far side of the island
        for (float t = 0.0f; t < 1500.0f; t += 1.0f) {
            w.step(1.0f, 16.0f, glm::vec3(0.0f));
            const WeatherHere h = w.at(east);
            peakRain = std::max(peakRain, h.rainRate);
            peakWind = std::max(peakWind, glm::length(h.wind));
            peakGust = std::max(peakGust, h.gustFront);
        }
        check(peakRain > 40.0f, "it pours as it passes (mm/h)", peakRain);
        check(peakWind > 20.0f && peakWind < 42.0f && peakGust > 0.4f, "violent gusts in its gust front, derecho strength (m/s)", peakWind);
    }

    std::printf("Lake effect\n");
    {
        WeatherSystem w(3);
        w.setMonth(12);
        w.setRegime(Regime::LakeEffect, true);
        run(w, 1200.0f, 10.0f);
        int bands = 0;
        bool onShore = true;
        for (const Cell& c : w.cells())
            if (c.kind == CellKind::LakeBand) {
                ++bands;
                // The band's inland end is on land, downwind of the lake.
                const glm::vec2 inland = c.pos + c.axis * (0.4f * c.length);
                const bool lake = inland.x > 1050.0f && inland.x < 5200.0f && inland.y > -7800.0f && inland.y < 2700.0f;
                onShore = onShore && !lake;
            }
        check(bands > 0, "bands form off the lake", bands);
        check(onShore, "and come ashore downwind", bands);
    }

    std::printf("The ground's water\n");
    {
        WeatherSystem w(1);
        w.setRegime(Regime::Fair, true);
        w.spawnStorm({0.0f, 0.0f}, CellKind::Thunderstorm, 0.7f);
        w.frozen = false;
        run(w, 120.0f, 15.0f, 0.25f); // 16 weather minutes
        const GroundWater soaked = w.groundAt(glm::vec3(0.0f));
        check(soaked.wet > 0.95f, "surfaces soak in a downpour", soaked.wet);
        check(soaked.puddles > 0.3f, "puddles fill", soaked.puddles);
        check(soaked.film > 0.2f, "a film of water runs over the road (mm)", soaked.film);
        run(w, 3.0f * 3600.0f / 8.0f + 400.0f, 13.0f, 2.0f); // the storm passes; 3 weather hours of sun
        const GroundWater later = w.groundAt(glm::vec3(0.0f));
        check(later.wet < 0.3f && later.film < 0.05f, "and dries again in the sun", later.wet);
        check(later.puddles < soaked.puddles, "puddles shrink more slowly", later.puddles);
        check(soaked.porous > 0.9f && soaked.glass > 0.9f && soaked.humid > 0.9f, "brick and glass soaked, the air saturated in the storm",
              soaked.porous);
        check(later.porous > later.wet, "soaked-in water outlasts the road's shine (brick stays dark)", later.porous);
        check(later.glass < 0.2f, "drops on glass evaporate in sun", later.glass);
        check(later.humid < soaked.humid, "the air dries after the rain", later.humid);
    }

    std::printf("Evaporation (wetness W5)\n");
    {
        // Penman: a hot, sunny, breezy afternoon dries open water at ~0.4-0.8 mm/h,
        // grey damp mornings a tenth of that, calm humid nights almost nothing.
        const float sunny = evaporationRate(28.0f, 0.45f, 4.0f, sunIrradiance(0.95f, 0.1f), 0.1f);
        const float grey = evaporationRate(12.0f, 0.9f, 1.5f, sunIrradiance(0.5f, 0.95f), 0.95f);
        const float night = evaporationRate(15.0f, 0.95f, 0.5f, 0.0f, 0.2f);
        check(sunny > 0.4f && sunny < 0.9f, "hot sunny breezy afternoon: ~0.5 mm/h", sunny);
        check(grey > 0.02f && grey < sunny * 0.4f, "grey damp morning: much slower", grey);
        check(night < 0.03f, "humid night: hardly any", night);
        check(evaporationRate(20.0f, 0.5f, 8.0f, 0.0f, 1.0f) > evaporationRate(20.0f, 0.5f, 1.0f, 0.0f, 1.0f), "wind dries faster", sunny);
        check(sunIrradiance(1.0f, 0.0f) > 900.0f && sunIrradiance(1.0f, 1.0f) < 300.0f && sunIrradiance(0.0f, 0.0f) == 0.0f,
              "sunshine: ~1 kW/m2 at noon, a quarter under overcast, none at night", sunIrradiance(1.0f, 1.0f));
        // A 0.4 mm film on the road at 0.5 mm/h: dry in under an hour; a full puddle (6 mm) takes all day.
        check(0.4f / sunny < 1.0f && 6.0f / sunny > 6.0f, "road dries in under an hour, a full puddle takes most of the day", 0.4f / sunny);
    }

    std::printf("Dew (wetness W5)\n");
    {
        WeatherSystem w(5);
        w.setMonth(8);
        w.setRegime(Regime::Fair, true);
        w.frozen = false;
        run(w, 6.0f * 3600.0f / 8.0f, 1.0f, 2.0f); // a clear night, 1-7 AM
        const GroundWater g = w.groundAt(glm::vec3(0.0f));
        check(g.humid > 0.8f, "the night air turns humid", g.humid);
        check(g.glass > 0.1f || glm::length(w.at(glm::vec3(0.0f)).wind) > 3.0f || w.at(glm::vec3(0.0f)).cloudCover > 0.6f,
              "dew forms on glass on a clear, calm night", g.glass);
    }

    std::printf("Physics helpers\n");
    {
        const float v50 = rainVisibility(50.0f), v10 = rainVisibility(10.0f), v100 = rainVisibility(100.0f);
        check(v50 > 800.0f && v50 < 1300.0f, "50 mm/h: about 1 km of sight (Shipley)", v50);
        check(v10 > 3000.0f && v100 < 700.0f, "10 mm/h ~3.4 km, 100 mm/h ~0.6 km", v100);
        check(roadFilmDepth(5.0f) == 0.0f && roadFilmDepth(50.0f) > 0.5f && roadFilmDepth(100.0f) > roadFilmDepth(50.0f),
              "road film: none in light rain, ~1 mm in a downpour (Gallaway)", roadFilmDepth(50.0f));
        Regime r;
        check(regimeFromName("Thunderstorms", r) && r == Regime::Thunderstorms && regimeFromName("lake-effect", r) &&
                  r == Regime::LakeEffect && !regimeFromName("snowball", r),
              "weather names parse", 0.0);
    }

    std::printf("Saving\n");
    {
        WeatherSystem a(21);
        a.setRegime(Regime::Thunderstorms, true);
        a.spawnStorm({100.0f, 200.0f});
        run(a, 300.0f);
        std::ostringstream out;
        a.save(out);
        WeatherSystem b(999);
        std::istringstream in(out.str());
        std::string line;
        int lines = 0;
        while (std::getline(in, line))
            lines += b.loadLine(line) ? 1 : 0;
        const glm::vec3 p{100.0f, 0.0f, 200.0f};
        check(b.regime() == a.regime() && b.cells().size() == a.cells().size(), "regime and storms come back", lines);
        check(std::abs(b.at(p).rainRate - a.at(p).rainRate) < 0.01f * (1.0f + a.at(p).rainRate) &&
                  std::abs(b.groundAt(p).wet - a.groundAt(p).wet) < 1e-3f,
              "the same rain and wet ground after loading", a.at(p).rainRate);
        run(a, 200.0f);
        run(b, 200.0f);
        check(a.cells().size() == b.cells().size(), "and the weather carries on the same", double(b.cells().size()));
    }

    std::printf("\nScripted weather (missions and set pieces)\n");
    {
        WeatherSystem w(11);
        w.setRegime(Regime::Thunderstorms, true);
        w.spawnStorm({0.0f, 0.0f}, CellKind::Thunderstorm, 0.9f);
        // A dry, hot, gusty south-west wind and not a drop, storm or no storm.
        w.script.rain = 0.0f;
        w.script.temperature = 27.0f;
        w.script.dewPoint = 8.0f;
        w.script.windSet = true;
        w.script.wind = {9.0f, -9.0f}; // from the south-west: blowing north-east (world z south)
        w.script.gustiness = 0.8f;
        float lo = 1e9f, hi = 0.0f;
        glm::vec2 mean(0.0f);
        for (int i = 0; i < 400; ++i) {
            w.step(0.25f, 15.0f, glm::vec3(0.0f));
            const WeatherHere h = w.at(glm::vec3(0.0f));
            const float u = glm::length(glm::vec2(h.wind.x, h.wind.z));
            lo = std::min(lo, u);
            hi = std::max(hi, u);
            mean += glm::vec2(h.wind.x, h.wind.z);
        }
        mean /= 400.0f;
        const WeatherHere h = w.at(glm::vec3(0.0f));
        std::printf("    under the storm: rain %.1f mm/h, %.1f C, humidity %.0f%%; wind %.1f-%.1f m/s, mean %.1f %.1f\n", h.rainRate, h.temperature,
                    h.humidity * 100.0f, lo, hi, mean.x, mean.y);
        check(h.rainRate == 0.0f && h.hail == 0.0f, "the script holds the rain off under a storm", h.rainRate);
        check(std::abs(h.temperature - 27.0f) < 0.01f && h.humidity < 0.35f, "hot and dry as scripted (humidity)", h.humidity);
        check(mean.x > 4.0f && mean.y < -4.0f, "the wind blows the scripted way (north-east)", mean.x);
        check(hi > 1.5f * lo + 4.0f, "and it gusts", hi - lo);
        w.script = {};
        check(w.at(glm::vec3(0.0f)).rainRate > 5.0f, "cleared, the storm rains again (mm/h)", w.at(glm::vec3(0.0f)).rainRate);
    }

    std::printf("\nRough air for aircraft (local weather W6e)\n");
    {
        WeatherSystem w(11);
        w.setRegime(Regime::Fair, true);
        w.spawnStorm({0.0f, 0.0f}, CellKind::Thunderstorm, 0.9f);
        const float clear = w.turbulenceAt({20000.0f, 900.0f, 20000.0f}).edr;
        const float core = w.turbulenceAt({0.0f, 3000.0f, 0.0f}).edr;
        const float edge = w.turbulenceAt({w.cells().front().radius * 1.5f, 3000.0f, 0.0f}).edr;
        const float cumulus = w.turbulenceAt({20000.0f, 900.0f, 20000.0f}, 1.0f).edr;
        float rms = 0.0f, rmsClear = 0.0f;
        for (int i = 0; i < 200; ++i) {
            const glm::vec3 p(float(i) * 37.0f - 3700.0f, 3000.0f, 0.0f);
            rms += glm::dot(w.turbulenceAt(p).gust, w.turbulenceAt(p).gust);
            const glm::vec3 q(20000.0f + float(i) * 37.0f, 900.0f, 20000.0f);
            rmsClear += glm::dot(w.turbulenceAt(q).gust, w.turbulenceAt(q).gust);
        }
        rms = std::sqrt(rms / 200.0f);
        rmsClear = std::sqrt(rmsClear / 200.0f);
        std::printf("    EDR clear %.2f, in cumulus %.2f, storm edge %.2f, storm core %.2f; gusts %.1f vs %.1f m/s rms\n", clear, cumulus, edge, core, rms, rmsClear);
        check(clear < 0.1f, "clear air far from the storm: smooth (EDR < 0.1)", clear);
        check(cumulus > 0.1f && cumulus < 0.5f, "flying through a fair-weather cloud: light to moderate", cumulus);
        check(core > 0.5f, "inside a severe storm: severe (EDR > 0.5)", core);
        check(edge > clear && edge < core, "and less at its edge", edge);
        check(rms > 2.0f && rms > 4.0f * rmsClear, "the gusts there knock an aircraft about (m/s rms)", rms);
    }

    std::printf("\nWind round buildings (local weather W6a)\n");
    {
        using sandbox::weather::WindShelter;
        // A made-up block: one 20 m building (x 0..20, z -30..30); further east a
        // street running east-west between two rows of 30 m buildings (z 10..40
        // and -40..-10, x 300..700).
        const auto town = [](glm::vec2 p) {
            if (p.x >= 0.0f && p.x < 20.0f && std::abs(p.y) < 30.0f)
                return 20.0f;
            if (p.x >= 300.0f && p.x < 700.0f && std::abs(p.y) >= 10.0f && std::abs(p.y) < 40.0f)
                return 30.0f;
            return 0.0f;
        };
        WindShelter ws;
        ws.obstacleAt = town;
        for (int i = 0; i < 200; ++i)
            ws.step({200.0f, 0.0f}, 400);
        check(ws.knownCells() == WindShelter::kN * WindShelter::kN, "the shelter grid looks at every cell", ws.knownCells());
        const glm::vec2 west(8.0f, 0.0f); // blowing east
        const auto speed = [&](float x, float z, float h, glm::vec2 open) { return ws.speedFactor({x, 0.0f, z}, h, open); };
        const glm::vec2 inLee = ws.windAt({28.0f, 0.0f, 0.0f}, 1.5f, west);
        std::printf("    open ground %.2f; behind the 20 m building at 8 m %.2f (x wind %.1f m/s), 180 m %.2f, 330 m %.2f; on its roofline +12 m %.2f\n",
                    speed(-150.0f, 80.0f, 1.5f, west), glm::length(inLee) / 8.0f, inLee.x, speed(200.0f, 0.0f, 1.5f, west),
                    speed(-150.0f + 480.0f, 80.0f, 1.5f, west), speed(28.0f, 0.0f, 32.0f, west));
        check(std::abs(speed(-150.0f, 80.0f, 1.5f, west) - 1.0f) < 0.01f, "out in the open the wind is the open wind", speed(-150.0f, 80.0f, 1.5f, west));
        check(glm::length(inLee) < 0.4f * 8.0f, "right behind a building it's nearly calm (share of the open wind)", glm::length(inLee) / 8.0f);
        check(inLee.x < 0.0f, "and the eddy there blows back toward the wall (m/s east)", inLee.x);
        check(speed(200.0f, 0.0f, 1.5f, west) > 0.75f, "ten heights downwind it is mostly back (windbreaks: ~80-90%)", speed(200.0f, 0.0f, 1.5f, west));
        check(speed(28.0f, 0.0f, 32.0f, west) > 0.97f, "above the roofline the wind isn't held", speed(28.0f, 0.0f, 32.0f, west));
        const float along = speed(500.0f, 0.0f, 1.5f, west);
        std::printf("    in the street lined up with the wind: %.2f\n", along);
        check(along > 1.05f && along < 1.3f, "a street canyon lined up with the wind channels it a little faster", along);
        const glm::vec2 oblique = glm::normalize(glm::vec2(1.0f, 1.0f)) * 8.0f;
        const glm::vec2 turned = ws.windAt({500.0f, 0.0f, 0.0f}, 1.5f, oblique);
        std::printf("    wind 45 deg across the street: %.1f, %.1f m/s at the bottom\n", turned.x, turned.y);
        check(std::abs(turned.y) < 0.25f * glm::length(turned) && turned.x > 0.0f, "wind across a street turns to run along it",
              std::abs(turned.y) / std::max(glm::length(turned), 0.01f));
        const glm::vec2 across(0.0f, 8.0f);
        const float skim = speed(500.0f, 0.0f, 1.5f, across);
        std::printf("    wind square across the street (H/W 1.5): %.2f\n", skim);
        check(skim < 0.4f, "wind square across a narrow street skims over it", skim);
        // The grid follows the player.
        ws.step({2000.0f, 0.0f}, 400);
        check(ws.placed() && std::abs(ws.origin().x + WindShelter::kHalf - 2000.0f) < WindShelter::kCell * 2.0f, "the grid moves with the player",
              ws.origin().x);
    }

    std::printf(g_failures ? "\n%d weather check(s) FAILED\n" : "\nAll weather checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
