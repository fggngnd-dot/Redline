// Headless checks of tornadoes, warnings and sirens (game/src/weather/Tornadoes, storm damage SD2):
//
//   * the EF scale and the record: ratings drawn in Chicago's proportions, path widths by rating;
//   * the vortex: fastest at the core's edge, counter-clockwise, worst on the right of the track,
//     EF0 winds at the edge of the damage path;
//   * a supercell with rotation gets a warning ahead of it (a polygon along its track, 90-character
//     WEA text); some warned storms put a tornado down after a lead time, most don't (false alarms);
//   * sirens inside the polygon sound for three minutes, the others stay quiet; the monthly test
//     sounds them all on the first Tuesday at 10 AM;
//   * the tornado brings down the trees in its path and leaves the rest; blocks loaded after it
//     passed show its track; saving and loading keeps it all;
//   * in the game: the warning reaches the phone's events, people out in it are knocked flat.
//
// Run RedlineTornadoChecks; non-zero exit if any check failed.

#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "WorldMeshes.h"
#include "trees/TreeSpots.h"
#include "weather/Felled.h"
#include "weather/StormDamage.h"
#include "weather/Tornadoes.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <sstream>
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

// The middle of a row of densely wooded countryside blocks (west to east), near `near`.
glm::vec2 findWoods(const World& w, glm::vec2 near)
{
    const int n = w.blocksPerSide();
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    int best = -1;
    size_t bestCount = 0;
    std::vector<trees::TreeSpot> spots;
    for (int r = 0; r < 60; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 2 || bz < 0 || bx + 2 >= n || bz >= n)
                    continue;
                size_t count = 0;
                for (int dx = -2; dx <= 2; ++dx) {
                    if (w.blockKind(bx + dx, bz) != BlockKind::Rural)
                        continue;
                    spots.clear();
                    trees::wildTreeSpots(w, w.planBlock(bx + dx, bz), spots);
                    count += spots.size();
                }
                if (count > bestCount) {
                    bestCount = count;
                    best = bz * n + bx;
                }
                if (bestCount > 400 && r > 2)
                    goto done;
            }
done:
    if (best < 0)
        return near;
    const int bx = best % n, bz = best / n;
    std::printf("    woods: blocks %d..%d,%d with %zu trees\n", bx - 2, bx + 2, bz, bestCount);
    return w.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * w.pitch();
}

// A tornado at full strength (mid-life) for the wind checks.
Tornado midLife(TornadoSystem& sys, int ef, glm::vec2 vel)
{
    sys.spawn(glm::vec2(0.0f), ef, vel, false, 400.0f);
    Tornado t = sys.tornadoes().back();
    t.age = 160.0f;
    return t;
}

} // namespace

int main()
{
    std::printf("The EF scale and the record\n");
    {
        float sum = 0.0f;
        for (int ef = 0; ef <= 5; ++ef)
            sum += efShare(ef);
        check(std::abs(sum - 1.0f) < 0.01f, "the shares add up", sum);
        check(efOf(28.0f) == -1 && efOf(30.0f) == 0 && efOf(45.0f) == 1 && efOf(55.0f) == 2 && efOf(65.0f) == 3 && efOf(80.0f) == 4 &&
                  efOf(95.0f) == 5,
              "winds rated EF0-EF5 at the scale's limits (65/86/111/136/166/200 mph)", 1.0);
        check(efPathWidth(4) > efPathWidth(2) && efPathWidth(2) > efPathWidth(0), "stronger tornadoes cut wider paths", efPathWidth(4));
        TornadoSystem sys(nullptr);
        int count[6] = {};
        const int n = 20000;
        for (int i = 0; i < n; ++i)
            ++count[sys.rollEf()];
        bool fits = true;
        for (int ef = 0; ef <= 5; ++ef)
            fits = fits && std::abs(float(count[ef]) / n - efShare(ef)) < 0.012f;
        std::printf("    EF0..EF5 per 100: %.1f %.1f %.1f %.1f %.1f %.2f\n", 100.0 * count[0] / n, 100.0 * count[1] / n, 100.0 * count[2] / n,
                    100.0 * count[3] / n, 100.0 * count[4] / n, 100.0 * count[5] / n);
        check(fits, "ratings come out in Chicago's proportions", float(count[1]) / n);
        check(count[0] + count[1] > n * 7 / 10, "three in four are weak (EF0-EF1)", double(count[0] + count[1]) / n);
    }

    std::printf("The vortex\n");
    {
        TornadoSystem sys(nullptr);
        const glm::vec2 vel(12.0f, 0.0f); // moving east
        const Tornado t = midLife(sys, 2, vel);
        std::printf("    EF2: vmax %.1f m/s, core %.1f m, damage radius %.1f m, life %.0f s\n", t.vmax, t.coreRadius, t.damageRadius, t.life);
        check(t.spinAt(t.coreRadius) > t.spinAt(t.coreRadius * 0.5f) && t.spinAt(t.coreRadius) > t.spinAt(t.coreRadius * 2.0f),
              "the spin is fastest at the core's edge", t.spinAt(t.coreRadius));
        // East of the centre the air is going north (-z): counter-clockwise from above.
        const glm::vec2 east = t.windAt(glm::vec2(t.coreRadius, 0.0f)) - vel * t.strength();
        check(east.y < -0.5f * glm::length(east), "it turns counter-clockwise", east.y);
        const float right = glm::length(t.windAt(glm::vec2(0.0f, t.coreRadius)));  // south: right of an eastbound track
        const float left = glm::length(t.windAt(glm::vec2(0.0f, -t.coreRadius)));
        check(right > left + 10.0f, "the right of the track gets the worst of it", right - left);
        check(right > efRange(2).lo - 3.0f && right < efRange(2).hi + 6.0f, "at peak it blows EF2 winds", right);
        const float edge = glm::length(t.windAt(glm::vec2(0.0f, t.damageRadius)));
        check(edge > 24.0f && edge < 36.0f, "about EF0 (29 m/s) at the edge of its damage path", edge);
        check(glm::length(t.windAt(glm::vec2(0.0f, t.damageRadius * 6.0f))) < 18.0f, "well outside, an ordinary storm wind",
              glm::length(t.windAt(glm::vec2(0.0f, t.damageRadius * 6.0f))));
        Tornado young = t;
        young.age = 2.0f;
        check(young.strength() < 0.2f && young.funnel() < 0.6f, "just touching down: the funnel still coming down", young.funnel());
        Tornado old = t;
        old.age = t.life * 0.97f;
        check(old.strength() < 0.4f, "weakening, roping out at the end", old.strength());
        check(t.liftAt(t.pos + glm::vec2(t.coreRadius, 0.0f)) > 15.0f, "air rising hard at the core's edge", t.liftAt(t.pos + glm::vec2(t.coreRadius, 0.0f)));
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    const glm::vec2 downtown(900.0f, -500.0f);

    std::printf("Warnings and storms\n");
    {
        int warned = 0, produced = 0, unwarned = 0;
        float leadSum = 0.0f;
        int leads = 0;
        size_t sirens = 0;
        for (int run = 0; run < 40; ++run) {
            WeatherSystem weather(1000 + uint64_t(run));
            weather.setRegime(Regime::Fair, true);
            weather.spawnStorm(downtown + glm::vec2(-4000.0f, 0.0f), CellKind::Supercell, 0.95f);
            TornadoSystem sys(world);
            sirens = sys.sirens().size();
            // Each run its own dice.
            for (int i = 0; i < run * 3; ++i)
                sys.rollEf();
            float warnedAt = -1.0f, downAt = -1.0f;
            bool upgradedSeen = false;
            for (int i = 0; i < 60 * 8; ++i) { // 8 minutes, half-second steps
                weather.step(0.5f, 15.0f, glm::vec3(downtown.x, 0.0f, downtown.y));
                sys.step(0.5f, weather, 15.0 + double(i) * 0.5 / 120.0);
                for (const TornadoEvent& e : sys.takeEvents()) {
                    if (e.kind == TornadoEvent::Kind::Warning && warnedAt < 0.0f)
                        warnedAt = sys.time();
                    if (e.kind == TornadoEvent::Kind::Touchdown && downAt < 0.0f)
                        downAt = sys.time();
                    upgradedSeen = upgradedSeen || e.kind == TornadoEvent::Kind::WarningUpgraded;
                }
            }
            if (downAt >= 0.0f && (warnedAt < 0.0f || warnedAt >= downAt - 0.01f))
                ++unwarned;
            else if (warnedAt >= 0.0f)
                ++warned;
            if (downAt >= 0.0f) {
                ++produced;
                if (warnedAt >= 0.0f && warnedAt < downAt - 0.01f) {
                    leadSum += downAt - warnedAt;
                    ++leads;
                }
            }
            (void)upgradedSeen;
        }
        std::printf("    40 supercells: %d warned ahead, %d tornadoes (%d with no warning ahead), mean lead %.0f s; %zu sirens\n", warned,
                    produced, unwarned, leads ? leadSum / leads : 0.0f, sirens);
        check(warned >= 30, "storms with rotation are warned for", double(warned));
        check(produced >= 6 && produced <= 26, "some put a tornado down, most don't (false alarms)", double(produced) / 40.0);
        check(leads == 0 || leadSum / float(leads) > 40.0f, "the warning comes well ahead (lead time)", leads ? leadSum / leads : 0.0);
        check(sirens >= 20, "the city has outdoor warning sirens", double(sirens));
    }

    std::printf("A tornado put down by hand under a supercell\n");
    {
        // What --tornado and the dev button do: tornado first, then the storm forms over it.
        TornadoSystem sys(world);
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        const glm::vec2 at = downtown + glm::vec2(-3000.0f, 0.0f);
        const glm::vec2 motion = weather.spawnSupercellOver(at, 0.95f, glm::vec2(13.0f, -4.0f));
        sys.spawn(at, 2, motion, true, 300.0f);
        check(!sys.clockKnown(), "before the first step it doesn't know the time yet", 0.0);
        sys.age(40.0f);
        int warnings = 0;
        for (int i = 0; i < 240; ++i) {
            weather.step(0.5f, 17.0f, glm::vec3(at.x, 0.0f, at.y));
            sys.step(0.5f, weather, 17.0 + i * 0.5 / 120.0); // 5 PM
            for (const TornadoEvent& e : sys.takeEvents())
                if (e.kind == TornadoEvent::Kind::Warning) {
                    ++warnings;
                    std::printf("    warning %u at step %d\n", e.id, i);
                }
        }
        check(sys.tornadoes().size() == 1, "the storm takes it as its own tornado, no second funnel", double(sys.tornadoes().size()));
        check(sys.warnings().size() == 1, "and its warning: one alert, not three", double(sys.warnings().size()));
        if (!sys.warnings().empty()) {
            const std::string text = sys.warnings().front().alertText();
            std::printf("    \"%s\"\n", text.c_str());
            // Issued at 5 PM on the game clock; 6 minutes of play is 3 hours of game clock.
            check(std::abs(sys.warnings().front().untilHour - 20.0f) < 0.1f, "the 'til' time is the game clock's (5 PM + 6 min of play)",
                  double(sys.warnings().front().untilHour));
        }
    }

    std::printf("The warning and the sirens\n");
    {
        TornadoSystem sys(world);
        WeatherSystem weather(3);
        weather.setRegime(Regime::Fair, true);
        sys.step(0.5f, weather, 14.0); // 2 PM on day 1
        const uint32_t id = sys.warn(downtown - glm::vec2(3000.0f, 0.0f), glm::vec2(13.0f, 0.0f));
        const TornadoWarning* wn = nullptr;
        for (const TornadoWarning& x : sys.warnings())
            if (x.id == id)
                wn = &x;
        check(wn != nullptr, "a warning is out", 1.0);
        if (wn) {
            check(wn->contains(downtown) && wn->contains(downtown - glm::vec2(3000.0f, 0.0f)), "it covers the storm and the city ahead", 1.0);
            check(!wn->contains(downtown + glm::vec2(0.0f, 9000.0f)) && !wn->contains(downtown - glm::vec2(9000.0f, 0.0f)),
                  "but not off to the side or behind", 1.0);
            const std::string text = wn->alertText();
            std::printf("    \"%s\"\n", text.c_str());
            check(text.size() <= 90 && text.find("TORNADO WARNING in this area til") != std::string::npos &&
                      text.find("Take shelter now") != std::string::npos,
                  "the phone alert reads like a real one (90 characters at most)", double(text.size()));
        }
        int sounding = 0, quietOutside = 0, inside = 0;
        for (const Siren& s : sys.sirens()) {
            const bool in = wn && wn->contains(s.pos);
            inside += in ? 1 : 0;
            sounding += s.sounding > 0.0f ? 1 : 0;
            quietOutside += (!in && s.sounding <= 0.0f) ? 1 : 0;
        }
        check(sounding > 0 && sounding >= inside, "the sirens in the polygon sound", double(sounding));
        check(quietOutside > 0, "the rest of the city's stay quiet", double(quietOutside));
        float dist = 0.0f;
        const Siren* loud = sys.loudestSiren(glm::vec3(downtown.x, 2.0f, downtown.y), &dist);
        check(loud != nullptr, "downtown hears one", dist);
        bool off = false;
        for (int i = 0; i < 400; ++i) {
            sys.step(0.5f, weather, 14.0 + i * 0.5 / 120.0);
            for (const TornadoEvent& e : sys.takeEvents())
                off = off || e.kind == TornadoEvent::Kind::SirensOff;
        }
        int still = 0;
        for (const Siren& s : sys.sirens())
            still += s.sounding > 0.0f ? 1 : 0;
        check(off && still == 0, "three minutes, then they wind down", double(still));
        // The monthly test: day 2 (a Tuesday), 2 January, 10 AM.
        TornadoSystem test(world);
        WeatherSystem jan(4);
        jan.setDayOfYear(1.0f);
        bool on = false;
        for (int i = 0; i < 40; ++i) {
            test.step(0.5f, jan, 24.0 + 9.98 + i * 0.002);
            for (const TornadoEvent& e : test.takeEvents())
                on = on || (e.kind == TornadoEvent::Kind::SirensOn && e.strength == 0.0f);
        }
        check(on, "the monthly test: first Tuesday, 10 AM", 1.0);
        TornadoSystem wed(world);
        bool wrong = false;
        for (int i = 0; i < 40; ++i) {
            wed.step(0.5f, jan, 48.0 + 9.98 + i * 0.002); // a Wednesday
            for (const TornadoEvent& e : wed.takeEvents())
                wrong = wrong || e.kind == TornadoEvent::Kind::SirensOn;
        }
        check(!wrong, "not on a Wednesday", 1.0);
    }

    std::printf("Damage along the track\n");
    {
        clearFelled();
        sandbox::trees::clearFelled();
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        StormDamage d(world);
        // Somewhere wooded, the tornado starting 300 m west of the middle and running east through it.
        const glm::vec2 woods = findWoods(w, glm::vec2(-2600.0f, 200.0f));
        const glm::vec2 start = woods - glm::vec2(300.0f, 0.0f);
        const glm::vec3 focus(woods.x, 0.0f, woods.y);
        for (int i = 0; i < 60; ++i)
            d.step(1.0f / 30.0f, weather, focus, focus);
        const size_t candidates = d.stats().candidates;
        d.tornadoes().spawn(start, 3, glm::vec2(12.0f, 0.0f), true, 60.0f);
        const float radius = d.tornadoes().tornadoes().back().damageRadius;
        for (int i = 0; i < 30 * 70; ++i)
            d.step(1.0f / 30.0f, weather, focus, focus);
        d.settle();
        size_t down = 0, inPath = 0, farOff = 0;
        for (const Downed& x : d.downed()) {
            ++down;
            const float off = std::abs(x.base.z - start.y);
            inPath += off < radius * 1.3f ? 1 : 0;
            farOff += off > radius * 3.5f ? 1 : 0;
        }
        std::printf("    EF3, damage radius %.0f m: %zu down of %zu candidates, %zu within the path, %zu far off it\n", radius, down, candidates,
                    inPath, farOff);
        check(down >= 10, "an EF3 through the woods brings trees down", double(down));
        check(inPath >= down * 8 / 10, "along its path", double(inPath) / std::max<size_t>(down, 1));
        check(farOff == 0, "and not far off it", double(farOff));
        check(!d.tornadoes().track().empty(), "its damage track is kept", double(d.tornadoes().track().size()));
        // A stretch the game hadn't loaded: blocks loaded afterwards show the track.
        StormDamage e(world);
        e.tornadoes().loadLine("tstate 10 99");
        std::stringstream f;
        d.save(f);
        std::string line;
        while (std::getline(f, line))
            if (line.rfind("ttrack", 0) == 0)
                e.loadLine(line);
        clearFelled();
        sandbox::trees::clearFelled();
        for (int i = 0; i < 90; ++i)
            e.step(1.0f / 30.0f, weather, focus, focus);
        size_t later = 0;
        for (const Downed& x : e.downed())
            later += (std::abs(x.base.z - start.y) < radius * 1.5f && x.landed) ? 1 : 0;
        check(later >= 5, "arriving after it passed: the trees are already down along its track", double(later));
        // Save and load.
        std::stringstream g;
        d.save(g);
        StormDamage h(world);
        size_t lines = 0;
        while (std::getline(g, line))
            lines += h.loadLine(line) ? 1 : 0;
        check(h.tornadoes().track().size() == d.tornadoes().track().size() && h.tornadoes().warnings().size() == d.tornadoes().warnings().size(),
              "saved and loaded: the track and the warnings", double(lines));
    }

    std::printf("In the game\n");
    {
        clearFelled();
        sandbox::trees::clearFelled();
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        sim.dropPlayerAt(downtown.x, downtown.y, 0.0f);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        const glm::vec3 me = sim.player().feet();
        const float before = sim.health();
        sim.stormDamage().tornadoes().spawn(glm::vec2(me.x - 240.0f, me.z), 3, glm::vec2(14.0f, 0.0f), true, 60.0f);
        bool warning = false, touchdown = false, sirens = false, floored = false;
        float lowest = before;
        for (int i = 0; i < 60 * 40; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const TornadoEvent& e : sim.takeTornadoEvents()) {
                warning = warning || e.kind == TornadoEvent::Kind::Warning;
                touchdown = touchdown || e.kind == TornadoEvent::Kind::Touchdown;
                sirens = sirens || e.kind == TornadoEvent::Kind::SirensOn;
            }
            floored = floored || sim.player().state() == Player::State::Ragdoll;
            lowest = std::min(lowest, sim.health());
        }
        check(warning && touchdown, "the warning and the touchdown reach the game", double(warning + touchdown));
        check(sirens, "the sirens go off", 1.0);
        check(floored, "caught outside as it passes, Teo is knocked flat", 1.0);
        check(lowest < before - 3.0f, "and hurt by the debris", before - lowest);
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "all tornado checks passed");
    return g_failures ? 1 : 0;
}
