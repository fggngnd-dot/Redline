// Headless checks of lightning strikes (game/src/weather/Lightning, storm damage SD3):
//
//   * the numbers: peak current (median 31 kA, ~5% over 68 kA), strokes per flash (1 in 6
//     single, ~3.5 on average), Eriksson's attractive radius;
//   * what it hits: the tallest thing in reach beats the ground; in the woods it takes a tree,
//     downtown a tower (and nothing comes of it), on a pole line a pole;
//   * what it does: struck trees sometimes split and come down, a blown transformer darkens
//     the streets it feeds and wants a line crew, who put the power back;
//   * the bolt: a jagged channel from the cloud to the very point it struck, with branches that
//     stop short of the ground; strokes flicker and are gone in well under a second;
//   * in the game: a person standing alone in the open gets struck and goes down; saving keeps
//     a blown transformer.
//
// Run RedlineLightningChecks; non-zero exit if any check failed.

#include "Player.h"
#include "PowerLines.h"
#include "Simulation.h"
#include "World.h"
#include "trees/TreeSpots.h"
#include "weather/Felled.h"
#include "weather/Lightning.h"
#include "weather/StormDamage.h"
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

// A densely wooded countryside block near `near`.
glm::vec2 findWoods(const World& w, glm::vec2 near)
{
    const int n = w.blocksPerSide();
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    std::vector<trees::TreeSpot> spots;
    for (int r = 0; r < 60; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                if (w.blockKind(bx, bz) != BlockKind::Rural)
                    continue;
                spots.clear();
                trees::wildTreeSpots(w, w.planBlock(bx, bz), spots);
                if (spots.size() > 150)
                    return w.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * w.pitch();
            }
    return near;
}

// A pole with a transformer on a pole line, nearest `near`.
bool findTransformer(const World& w, glm::vec2 near, PoleSite& out)
{
    const int n = w.blocksPerSide();
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    std::vector<PoleSite> poles;
    for (int r = 0; r < 60; ++r)
        for (int bz = cz - r; bz <= cz + r; ++bz)
            for (int bx = cx - r; bx <= cx + r; ++bx) {
                if (std::max(std::abs(bx - cx), std::abs(bz - cz)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                poles.clear();
                polesForBlock(w, bx, bz, poles);
                for (const PoleSite& p : poles)
                    if (p.transformer && p.hasNext && p.hasPrev) {
                        out = p;
                        return true;
                    }
            }
    return false;
}

void stepFor(StormDamage& d, WeatherSystem& weather, float seconds, glm::vec3 focus, float dt = 1.0f / 30.0f)
{
    for (float t = 0.0f; t < seconds; t += dt) {
        weather.step(dt, 14.0f, focus);
        d.step(dt, weather, focus, focus);
    }
}

} // namespace

int main()
{
    std::printf("The numbers\n");
    {
        std::vector<float> ka;
        int over68 = 0, single = 0;
        double strokes = 0.0;
        const int n = 4000;
        for (int i = 0; i < n; ++i) {
            const float u = (float(i) + 0.5f) / float(n);
            ka.push_back(peakCurrentFor(u));
            over68 += ka.back() > 68.0f ? 1 : 0;
            const int s = strokesFor(std::fmod(u * 7.31f, 1.0f));
            single += s == 1 ? 1 : 0;
            strokes += s;
        }
        std::sort(ka.begin(), ka.end());
        check(std::abs(ka[n / 2] - 31.0f) < 1.0f, "median first-stroke peak current 31 kA", ka[n / 2]);
        check(over68 > n * 3 / 100 && over68 < n * 8 / 100, "about 5% over 68 kA", double(over68) / n);
        check(single > n * 14 / 100 && single < n * 20 / 100, "about one flash in six is a single stroke", double(single) / n);
        check(strokes / n > 3.0 && strokes / n < 4.2, "3-4 strokes on average", strokes / n);
        const float tree = attractiveRadius(30.0f, 31.0f), tower = attractiveRadius(300.0f, 31.0f);
        check(tree > 70.0f && tree < 100.0f, "a 30 m tree draws strikes from ~85 m round", tree);
        check(tower > 280.0f && tower < 380.0f, "a 300 m tower from ~330 m", tower);
        check(attractiveRadius(30.0f, 90.0f) > 1.8f * tree, "a big flash reaches further", attractiveRadius(30.0f, 90.0f));
    }

    std::printf("What it picks\n");
    {
        std::vector<StrikeTarget> t(3);
        t[0].top = glm::vec3(40.0f, 25.0f, 0.0f), t[0].height = 25.0f;   // a tall tree 40 m off
        t[1].top = glm::vec3(10.0f, 1.8f, 0.0f), t[1].height = 1.8f;    // a person 10 m off
        t[2].top = glm::vec3(300.0f, 12.0f, 0.0f), t[2].height = 12.0f; // a house far off
        check(pickTarget(t, glm::vec3(0.0f), 31.0f) == 0, "the tall tree 40 m away, not the person 10 m away", pickTarget(t, glm::vec3(0.0f), 31.0f));
        std::vector<StrikeTarget> alone(1);
        alone[0].top = glm::vec3(4.0f, 1.8f, 0.0f), alone[0].height = 1.8f;
        check(pickTarget(alone, glm::vec3(0.0f), 31.0f) == 0, "a person alone in a field, right under it, is struck", 0.0);
        check(pickTarget(alone, glm::vec3(60.0f, 0.0f, 0.0f), 31.0f) == -1, "60 m away, the ground takes it", 0.0);
    }

    std::printf("The bolt\n");
    {
        const glm::vec3 cloud(100.0f, 1200.0f, -50.0f), at(0.0f, 25.0f, 0.0f);
        const BoltPath p = boltPath(cloud, at, 7);
        const int mainEnd = p.branchStart.empty() ? int(p.points.size()) : p.branchStart.front();
        check(glm::length(p.points.front() - cloud) < 0.01f && glm::length(p.points[size_t(mainEnd - 1)] - at) < 0.01f,
              "the channel runs from the cloud to the point it struck", glm::length(p.points[size_t(mainEnd - 1)] - at));
        float pathLen = 0.0f;
        for (int i = 0; i + 1 < mainEnd; ++i)
            pathLen += glm::length(p.points[size_t(i + 1)] - p.points[size_t(i)]);
        check(pathLen > 1.15f * glm::length(at - cloud), "tortuous, not straight", pathLen / glm::length(at - cloud));
        bool aboveGround = true;
        for (size_t i = size_t(mainEnd); i < p.points.size(); ++i)
            aboveGround = aboveGround && p.points[i].y > at.y + 15.0f;
        check(!p.branchStart.empty() && aboveGround, "branches, all stopping short of the ground", double(p.branchStart.size()));
        Strike s;
        s.strokes = 4;
        s.strokeAt[0] = 0.0f, s.strokeAt[1] = 0.05f, s.strokeAt[2] = 0.11f, s.strokeAt[3] = 0.17f;
        check(boltBrightness(s, 0.001f) > 0.7f && boltBrightness(s, 0.03f) < 0.3f && boltBrightness(s, 0.0505f) > 0.7f,
              "each stroke flashes and fades: it flickers", boltBrightness(s, 0.03f));
        check(boltBrightness(s, 0.6f) < 0.05f, "gone in well under a second", boltBrightness(s, 0.6f));
        check(boltBrightness(s, 0.04f, 1.0f / 60.0f) < 0.5f && boltBrightness(s, 0.06f, 1.0f / 60.0f) > 0.99f,
              "a stroke inside the frame shows in it", boltBrightness(s, 0.06f, 1.0f / 60.0f));
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;

    std::printf("In the woods\n");
    {
        clearFelled();
        trees::clearFelled();
        const glm::vec2 woods = findWoods(w, {-2600.0f, 200.0f});
        const glm::vec3 here(woods.x, 0.0f, woods.y);
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        StormDamage d(world);
        stepFor(d, weather, 1.0f, here);
        int treeHits = 0, splits = 0;
        for (int i = 0; i < 60; ++i) {
            const glm::vec3 p = here + glm::vec3(float(i % 8) * 25.0f - 90.0f, 0.0f, float(i / 8) * 25.0f - 90.0f);
            const Strike& s = d.strikeAt(weather, p, 31.0f);
            treeHits += s.kind == StrikeKind::Tree ? 1 : 0;
            splits += s.split ? 1 : 0;
        }
        check(treeHits > 50, "in the woods, it comes down on trees", double(treeHits));
        check(splits > 0 && splits < 25, "some are blown apart, most only scarred", double(splits));
        d.settle();
        check(int(d.downed().size()) >= splits, "the split ones come down", double(d.downed().size()));
    }

    std::printf("Downtown\n");
    {
        clearFelled();
        trees::clearFelled();
        WeatherSystem weather(5);
        weather.setRegime(Regime::Fair, true);
        StormDamage d(world);
        const glm::vec3 loop(868.0f, 0.0f, -560.0f); // downtown's towers
        stepFor(d, weather, 1.0f, loop);
        int towers = 0;
        for (int i = 0; i < 20; ++i) {
            const Strike& s = d.strikeAt(weather, loop + glm::vec3(float(i % 5) * 30.0f - 60.0f, 0.0f, float(i / 5) * 30.0f - 45.0f), 31.0f);
            towers += s.kind == StrikeKind::Tower ? 1 : 0;
            if (i == 0)
                std::printf("    struck at %.0f m up\n", s.at.y);
        }
        check(towers >= 18, "among the towers, the towers take it", double(towers));
        bool fire = false;
        for (const Strike& s : d.strikes())
            fire = fire || (s.kind == StrikeKind::Tower && s.fire);
        check(!fire, "and their lightning rods carry it off: no fire", 0.0);
    }

    std::printf("A pole line\n");
    {
        clearFelled();
        trees::clearFelled();
        PoleSite pole;
        const bool found = findTransformer(w, {900.0f, -500.0f}, pole);
        check(found, "there's a pole-top transformer on a line", 1.0);
        if (found) {
            WeatherSystem weather(5);
            weather.setRegime(Regime::Fair, true);
            StormDamage d(world);
            stepFor(d, weather, 1.0f, pole.base);
            int hits = 0;
            for (int i = 0; i < 12 && d.transformers().empty(); ++i)
                hits += d.strikeAt(weather, pole.base + glm::vec3(0.5f, 0.0f, 0.5f), 40.0f).kind == StrikeKind::Pole ? 1 : 0;
            check(hits > 0, "right over the pole, the pole takes it", double(hits));
            check(!d.transformers().empty(), "sooner or later a transformer blows", double(d.transformers().size()));
            check(!d.outages().empty(), "the streets it feeds go dark", double(d.outages().size()));
            uint32_t job = 0;
            for (const StormJob& j : d.jobs())
                if (j.kind == StormJob::Kind::Transformer)
                    job = j.id;
            check(job != 0, "a line crew is wanted to hang a new one", double(job));
            std::ostringstream saved;
            d.save(saved);
            StormDamage e(world);
            std::istringstream in(saved.str());
            for (std::string line; std::getline(in, line);)
                e.loadLine(line);
            check(e.transformers().size() == d.transformers().size() && !e.outages().empty(), "saved and loaded, it's still out",
                  double(e.transformers().size()));
            check(d.finishJob(job) && d.transformers().empty() && d.outages().empty(), "the crew hangs a new one: power back", 1.0);
        }
    }

    std::printf("In the game\n");
    {
        clearFelled();
        trees::clearFelled();
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.weather().setRegime(Regime::Fair, true);
        SimInput idle;
        // An open field: nothing taller than you for a long way. (The block plan doesn't
        // know every hedge tree; a strike that finds one there means the field wasn't
        // clear, so try the next.)
        std::vector<glm::vec2> fields;
        for (int bz = 0; bz < w.blocksPerSide() && fields.size() < 8; bz += 3)
            for (int bx = 0; bx < w.blocksPerSide() && fields.size() < 8; bx += 3) {
                if (w.blockKind(bx, bz) != BlockKind::Rural)
                    continue;
                std::vector<trees::TreeSpot> spots;
                trees::wildTreeSpots(w, w.planBlock(bx, bz), spots);
                std::vector<PoleSite> poles;
                polesForBlock(w, bx, bz, poles);
                const glm::vec2 c = w.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * w.pitch();
                if (spots.empty() && poles.empty() && w.groundHeight(c) > 2.0f)
                    fields.push_back(c);
            }
        bool hitMe = false;
        float before = 0.0f;
        for (const glm::vec2& open : fields) {
            sim.dropPlayerAt(open.x, open.y, 0.0f);
            for (int i = 0; i < 60; ++i)
                sim.update(idle, Simulation::kStep);
            before = sim.health();
            const glm::vec3 me = sim.player().feet();
            const Strike& s = sim.stormDamage().strikeAt(sim.weather(), me + glm::vec3(2.0f, 0.0f, 0.0f), 31.0f);
            hitMe = s.kind == StrikeKind::Person && s.key == Simulation::kPlayerStrikeKey;
            std::printf("    open field at %.0f %.0f: hit %s\n", open.x, open.y, hitMe ? "you" : "something taller");
            if (hitMe)
                break;
        }
        check(hitMe, "standing alone in a field, you're the tallest thing: it hits you", hitMe ? 1.0 : 0.0);
        for (int i = 0; i < 30; ++i)
            sim.update(idle, Simulation::kStep);
        check(sim.health() < before - 40.0f && sim.health() > 0.0f, "it floors you and burns you, but you live", sim.health());
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "all lightning checks passed");
    return g_failures ? 1 : 0;
}
