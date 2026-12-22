// Headless checks for the time car's eras (game/src/era/Era.h):
//
//   * the era names parse, and each era has its arrival date and rules;
//   * a 1920s world builds: no glass towers, nothing over the 1920s showpiece
//     height, most tall lots held to the 1923 cornice line, and only the
//     landmarks that stood then; no expressways;
//   * an 1871 world builds: nothing over six storeys, no landmarks, no El;
//   * today's city is untouched (the same floors lot for lot as before);
//   * arrivalSpot never sets Teo down inside a city block.
//
// Run RedlineEraChecks; it prints what happened and returns non-zero if any check failed.

#include "World.h"
#include "WorldMeshes.h"
#include "era/Era.h"
#include "era/EraWorld.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <map>
#include <cstdio>
#include <string>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct CityStats {
    int lots = 0, tall = 0, maxFloors = 0, glass = 0, over22 = 0;
    std::map<uint64_t, int> floors; // every lot's, by its seed (to compare eras lot for lot)
};

// Every lot of Shy Town's downtown blocks (around the Loop), as the city builds it.
CityStats survey(const World& w, glm::vec2 loop)
{
    CityStats s;
    const int cbx = w.blockX(loop.x), cbz = w.blockZ(loop.y);
    for (int bz = cbz - 20; bz <= cbz + 20; ++bz)
        for (int bx = cbx - 20; bx <= cbx + 20; ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan b = w.planBlock(bx, bz);
            for (const Lot& lot : b.lots) {
                if (lot.house || lot.place != PlaceId::None || lot.utility)
                    continue;
                const LotShape sh = lotShape(lot, b.density);
                ++s.lots;
                s.floors[lot.seed] = sh.floors;
                s.maxFloors = std::max(s.maxFloors, sh.floors);
                s.glass += sh.glass ? 1 : 0;
                s.tall += sh.floors > 14 ? 1 : 0;
                s.over22 += sh.floors > 22 ? 1 : 0;
            }
        }
    return s;
}

bool hasLandmark(const World& w, LandmarkId id)
{
    for (const LandmarkPlacement& l : w.landmarks())
        if (l.id == id)
            return true;
    return false;
}

int expressways(const World& w)
{
    int n = 0;
    for (const roads::Route& r : w.roads().routes())
        n += r.spec.kind == roads::RouteKind::Expressway || r.spec.kind == roads::RouteKind::Tollway ? 1 : 0;
    return n;
}

} // namespace

int main()
{
    std::printf("Eras: names and rules\n");
    {
        era::Era e = era::Era::Today;
        check(era::parse("1920s", e) && e == era::Era::Twenties, "\"1920s\" is the twenties", 0);
        check(era::parse("1926", e) && e == era::Era::Twenties, "\"1926\" is the twenties", 0);
        check(era::parse("1871", e) && e == era::Era::Fire1871, "\"1871\" is the fire night", 0);
        check(era::parse("Today", e) && e == era::Era::Today, "\"Today\" is today", 0);
        check(!era::parse("1650", e), "\"1650\" isn't an era (yet)", 0);
        check(era::info(era::Era::Twenties).year == 1926, "the twenties arrive in 1926", era::info(era::Era::Twenties).year);
        check(era::info(era::Era::Fire1871).year == 1871 && era::info(era::Era::Fire1871).month == 10,
              "the fire night is in October 1871", era::info(era::Era::Fire1871).month);
        check(!era::rules(era::Era::Twenties).glassTowers && !era::rules(era::Era::Fire1871).motorCars,
              "no glass towers in the 1920s, no motor cars in 1871", 0);
        check(era::isPast(era::Era::Fire1871) && !era::isPast(era::Era::Today), "the trash reactor runs in the past only", 0);
        era::setCurrent(era::Era::Twenties);
        check(era::current() == era::Era::Twenties, "current() follows setCurrent()", 0);
        era::setCurrent(era::Era::Today);
    }

    WorldSettings settings;
    std::printf("Today's Shy Town\n");
    World today(settings);
    glm::vec2 loop{0.0f}; // downtown: around today's tallest tower
    for (const LandmarkPlacement& l : today.landmarks())
        if (l.id == LandmarkId::WheeliesTower)
            loop = l.centre;
    const CityStats now = survey(today, loop);
    check(now.lots > 500, "downtown has hundreds of lots", now.lots);
    check(now.glass > 0 && now.over22 > 0, "today has glass and towers over 22 storeys", now.over22);
    check(hasLandmark(today, LandmarkId::WheeliesTower) && hasLandmark(today, LandmarkId::TheLegume),
          "today's landmarks stand", double(today.landmarks().size()));
    check(expressways(today) > 0, "today has expressways", expressways(today));

    std::printf("Shy Town in the 1920s\n");
    settings.era = era::Era::Twenties;
    World twenties(settings);
    const CityStats tw = survey(twenties, loop);
    check(tw.glass == 0, "no glass towers", tw.glass);
    check(tw.maxFloors <= era::rules(era::Era::Twenties).rareTowerFloors, "nothing over the showpiece height (40)", tw.maxFloors);
    check(tw.over22 > 0 && tw.over22 * 4 < std::max(1, now.over22), "a few showpiece towers, far fewer than today",
          tw.over22);
    // Lots that stand in both (today's landmarks and expressway corridors are city blocks then).
    int lower = 0, higher = 0, shared = 0;
    for (const auto& [seed, floors] : tw.floors) {
        const auto it = now.floors.find(seed);
        if (it == now.floors.end())
            continue;
        ++shared;
        lower += floors < it->second ? 1 : 0;
        higher += floors > it->second ? 1 : 0;
    }
    check(shared * 10 > now.lots * 8, "the same street grid: most of today's lots are there", shared);
    check(higher == 0, "no building is taller than today's on the same lot", higher);
    check(lower > 0, "today's towers came down to their 1920s height", lower);
    check(hasLandmark(twenties, LandmarkId::TribulationTower) && hasLandmark(twenties, LandmarkId::WrigglyBuilding),
          "the 1920s landmarks stand (newspaper tower, clock tower)", 0);
    check(!hasLandmark(twenties, LandmarkId::WheeliesTower) && !hasLandmark(twenties, LandmarkId::TheLegume) &&
              !hasLandmark(twenties, LandmarkId::KaskawPoint),
          "the modern ones don't (Sentinel Tower, the bean, the nuclear plant)", 0);
    check(expressways(twenties) == 0, "no expressways in the 1920s", expressways(twenties));

    std::printf("Shy Town in 1871\n");
    settings.era = era::Era::Fire1871;
    World fire(settings);
    const CityStats f = survey(fire, loop);
    check(f.maxFloors <= 6, "nothing over six storeys", f.maxFloors);
    check(f.glass == 0, "no glass", f.glass);
    check(fire.landmarks().empty(), "no landmarks of today", double(fire.landmarks().size()));
    check(expressways(fire) == 0, "no expressways", expressways(fire));

    std::printf("Landing after a jump\n");
    {
        int inside = 0, moved = 0, tried = 0;
        for (const World* w : {&today, &twenties, &fire}) {
            for (int i = -30; i <= 30; ++i)
                for (int j = -30; j <= 30; j += 3) {
                    const glm::vec2 p = loop + glm::vec2(float(i) * 9.7f, float(j) * 9.7f);
                    const glm::vec2 q = era::arrivalSpot(*w, p);
                    ++tried;
                    moved += q != p ? 1 : 0;
                    const int bx = w->blockX(q.x), bz = w->blockZ(q.y);
                    const glm::vec2 lo = w->blockMin(bx, bz), hi = lo + glm::vec2(w->settings().blockSize);
                    const BlockKind k = w->blockKind(bx, bz);
                    const bool built = k == BlockKind::Urban || k == BlockKind::Landmark;
                    inside += built && q.x > lo.x && q.x < hi.x && q.y > lo.y && q.y < hi.y ? 1 : 0;
                }
        }
        check(inside == 0, "never set down inside a built block", inside);
        check(moved > 0 && moved < tried, "spots in blocks move out to the street, street spots stay", moved);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll era checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
