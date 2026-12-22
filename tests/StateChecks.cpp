// Headless checks for the three island states (states/StateAtlas.h,
// states/StateGround.h):
//
//   * the atlas: local <-> atlas round trips, the offset between frames,
//     who owns a point either side of a border (with its give, so turning
//     round on the line doesn't flip back), and the approach that starts
//     the next state's build;
//   * Misery and Mittengan are islands of their own: about Kaskaw's size,
//     clear of their World's edge, with their rivers at sea level and
//     their cities and towns on dry land;
//   * each strait is open sea about 8 km wide, coast to coast, with the
//     border line in the middle of it, well clear of both coasts;
//   * the ground is natural: no steps between neighbouring height samples
//     except on the bluffs, and each state looks like itself (Misery's
//     plateau stands high, Mittengan's mitten stays low, its dunes tall);
//   * Kaskaw is untouched by any of it.
//
// Run RedlineStateChecks; it prints what happened and returns non-zero if any check failed.

#include "World.h"
#include "states/StateAtlas.h"
#include "states/StateGround.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <memory>
#include <string>

using namespace sandbox;
using states::State;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool land(const Island& is, glm::vec2 p) { return is.heightAt(p) > kWaterLevel + 0.1f; }

// The coast crossed walking along atlas y = `y` from `fromX` toward `toX`:
// the first land (in that state's own frame), as an atlas x.
double firstLand(const World& w, double y, double fromX, double toX)
{
    const double step = fromX < toX ? 20.0 : -20.0;
    for (double x = fromX; (toX - x) * step > 0.0; x += step)
        if (land(w.island(), states::toLocal(w.state(), {x, y})))
            return x;
    return toX;
}

std::shared_ptr<World> build(State s, double* seconds)
{
    WorldSettings ws;
    ws.state = s;
    const auto t0 = std::chrono::steady_clock::now();
    auto w = std::make_shared<World>(ws);
    *seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return w;
}

} // namespace

int main()
{
    std::printf("The atlas\n");
    {
        const glm::vec2 p{1234.5f, -6789.25f};
        const glm::vec2 back = states::toLocal(State::Misery, states::toAtlas(State::Misery, p));
        check(glm::distance(back, p) < 1e-3f, "local -> atlas -> local comes back exactly", glm::distance(back, p));
        const glm::vec2 inMitt = p + states::offset(State::Kaskaw, State::Mittengan);
        const glm::dvec2 a = states::toAtlas(State::Kaskaw, p), b = states::toAtlas(State::Mittengan, inMitt);
        check(glm::length(a - b) < 1e-3, "offset() moves a point into the other frame", glm::length(a - b));
        for (const auto& bd : states::borders()) {
            const glm::dvec2 justEast{bd.x + 100.0, 0.0}, wellEast{bd.x + states::kBorderGive + 50.0, 0.0};
            const glm::dvec2 justWest{bd.x - 100.0, 0.0}, wellWest{bd.x - states::kBorderGive - 50.0, 0.0};
            check(states::owner(justEast, bd.west) == bd.west, std::string("just over the ") + std::string(states::info(bd.east).name) +
                  " border going east: still " + std::string(states::info(bd.west).name), 100.0);
            check(states::owner(wellEast, bd.west) == bd.east, "past the give: the swap", states::kBorderGive + 50.0);
            check(states::owner(justWest, bd.east) == bd.east, "turning back over the line: no swap back yet", 100.0);
            check(states::owner(wellWest, bd.east) == bd.west, "past the give going west: swap back", states::kBorderGive + 50.0);
        }
        // Heading west 2 km short of Misery's border's swap point: build Misery.
        const double swapX = states::borders()[0].x - states::kBorderGive;
        const glm::vec2 near = states::toLocal(State::Kaskaw, {swapX + 2000.0, 0.0});
        const auto ap = states::approaching(State::Kaskaw, near, {-20.0f, 0.0f}, 3000.0f);
        check(ap && ap->next == State::Misery && std::abs(ap->distance - 2000.0f) < 1.0f, "heading west 2 km out: Misery comes next",
              ap ? ap->distance : -1.0);
        check(!states::approaching(State::Kaskaw, near, {20.0f, 0.0f}, 3000.0f), "heading away: nothing to build", 0.0);
        check(states::fromKey("MITTENGAN") == State::Mittengan && !states::fromKey("ohio"), "states by name", 0.0);
    }

    double tK = 0, tM = 0, tN = 0;
    auto kaskaw = build(State::Kaskaw, &tK);
    auto misery = build(State::Misery, &tM);
    auto mitt = build(State::Mittengan, &tN);
    std::printf("Worlds built: Kaskaw %.1f s, Misery %.1f s, Mittengan %.1f s\n", tK, tM, tN);

    std::printf("Kaskaw is untouched\n");
    {
        const Island& is = kaskaw->island();
        check(kaskaw->kaskaw() && !kaskaw->neighbourState() && is.ground() == nullptr, "Kaskaw builds its own island", 0.0);
        check(is.shoreDistance({-8000, 0}) > 0.0f && is.shoreDistance({8000, 0}) < 0.0f, "its coasts where they were", is.shoreDistance({-8000, 0}));
        check(!kaskaw->districts().empty() && kaskaw->settlements().front().name == "Shy Town", "Shy Town and its districts", double(kaskaw->districts().size()));
    }

    for (const auto& w : {misery, mitt}) {
        const Island& is = w->island();
        const std::string name(states::info(w->state()).name);
        std::printf("%s\n", name.c_str());
        check(w->neighbourState() && is.ground() != nullptr && w->districts().empty(), name + " is its own ground, with none of Shy Town's districts", 0.0);
        double area = 0.0, edgeLand = 0.0;
        float top = -1e9f;
        const float half = w->sizeMetres() * 0.5f;
        for (float y = -half; y < half; y += 50.0f)
            for (float x = -half; x < half; x += 50.0f) {
                const float h = is.heightAt({x, y});
                if (h <= kWaterLevel + 0.1f)
                    continue;
                area += 2500.0;
                top = std::max(top, h);
                if (std::abs(x) > half - 400.0f || std::abs(y) > half - 400.0f)
                    edgeLand += 2500.0;
            }
        check(area > 120e6 && area < 260e6, name + ": about Kaskaw's size (km2)", area / 1e6);
        check(edgeLand == 0.0, name + ": open sea all round the edge of its square (km2 of land there)", edgeLand / 1e6);
        // The rivers run at sea level from source to mouth.
        float worst = -1e9f;
        for (const Island::River& r : is.rivers())
            for (size_t k = 0; k < r.points.size(); k += 3)
                if (is.shoreDistance(r.points[k]) > r.halfWidth + 50.0f)
                    worst = std::max(worst, is.heightAt(r.points[k]));
        check(worst < kWaterLevel, name + ": rivers are water all the way (highest bed, m)", worst);
        // Its places stand on dry land.
        int dry = 0;
        for (const Settlement& t : w->settlements())
            dry += land(is, t.centre) ? 1 : 0;
        check(dry == int(w->settlements().size()), name + ": every city and town on land", dry);
        // Natural ground: no cliffs between 8 m samples, except on the coast bluffs.
        int steps = 0, samples = 0;
        for (float y = -half + 200.0f; y < half - 200.0f; y += 97.0f)
            for (float x = -half + 200.0f; x < half - 200.0f; x += 97.0f) {
                const glm::vec2 p{x, y};
                const float h = is.heightAt(p);
                if (h < 0.0f)
                    continue;
                ++samples;
                const float dh = std::max(std::abs(is.heightAt(p + glm::vec2(8, 0)) - h), std::abs(is.heightAt(p + glm::vec2(0, 8)) - h));
                if (dh > 8.0f * 1.6f && is.cliffHeight(p) < 2.0f) // steeper than ~58 degrees off the bluffs
                    ++steps;
            }
        check(steps < samples / 400, name + ": no sheer steps in the ground (count)", steps);
        if (w->state() == State::Misery) {
            check(top > 260.0f && top < 520.0f, "Misery: the plateau stands high (top, m)", top);
            const glm::vec2 heel{6400, 7600};
            check(land(is, heel) && is.heightAt(heel) < 6.0f, "Misery: the Heel is low and flat (m)", is.heightAt(heel));
            const RiverInfo r = is.river({4400, -2000});
            check(r.halfWidth > 80.0f && r.distance < 200.0f, "Misery: the Big Muddy is wide (half width, m)", r.halfWidth);
        } else {
            float dune = 0.0f;
            for (float y = -2000.0f; y < 5000.0f; y += 40.0f)
                for (float x = -7900.0f; x < -6000.0f; x += 40.0f)
                    dune = std::max(dune, is.heightAt({x, y}));
            check(dune > 80.0f, "Mittengan: the Dune Wall stands tall over the shore (m)", dune);
            float mitten = 0.0f;
            for (float y = -4000.0f; y < 7000.0f; y += 100.0f)
                for (float x = -3000.0f; x < 3000.0f; x += 100.0f)
                    mitten = std::max(mitten, is.heightAt({x, y}));
            check(mitten < 150.0f, "Mittengan: the mitten's middle stays low (m)", mitten);
            check(!land(is, {-500, -6700}) && land(is, {-500, -8300}), "Mittengan: open water before the Upper, the Upper beyond", 0.0);
        }
    }

    std::printf("The straits\n");
    {
        // Along several lines across each strait: coast to coast, and the border in between.
        const auto& bw = states::borders()[0];
        const auto& be = states::borders()[1];
        double narrowW = 1e9, narrowE = 1e9, clearW = 1e9, clearE = 1e9;
        for (double y = -4000.0; y <= 4000.0; y += 1000.0) {
            const double kWest = firstLand(*kaskaw, y, bw.x, 0.0), mEast = firstLand(*misery, y, bw.x, -30000.0);
            const double kEast = firstLand(*kaskaw, y, be.x, 0.0), nWest = firstLand(*mitt, y, be.x, 30000.0);
            narrowW = std::min(narrowW, kWest - mEast);
            narrowE = std::min(narrowE, nWest - kEast);
            clearW = std::min({clearW, kWest - bw.x, bw.x - mEast});
            clearE = std::min({clearE, nWest - be.x, be.x - kEast});
        }
        check(narrowW > 6500.0 && narrowW < 10500.0, "Kaskaw-Misery strait about 8 km at its narrowest (m)", narrowW);
        check(narrowE > 6500.0 && narrowE < 10500.0, "Kaskaw-Mittengan strait about 8 km at its narrowest (m)", narrowE);
        check(clearW > 3000.0, "the Misery border is at least 3 km off both coasts (m)", clearW);
        check(clearE > 3000.0, "the Mittengan border is at least 3 km off both coasts (m)", clearE);
        // At the swap point the sea is open water in both frames.
        for (const auto& bd : states::borders())
            for (double side : {-states::kBorderGive, states::kBorderGive})
                for (const auto& w : {kaskaw, misery, mitt}) {
                    const glm::vec2 l = states::toLocal(w->state(), {bd.x + side, 0.0});
                    if (std::abs(l.x) > 16000.0f)
                        continue;
                    check(w->island().heightAt(l) < kWaterLevel - 5.0f, std::string("deep water at the swap, seen from ") + std::string(states::info(w->state()).name),
                          w->island().heightAt(l));
                }
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All state checks passed");
    return g_failures ? 1 : 0;
}
