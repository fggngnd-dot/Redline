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
//   * Kaskaw is untouched by any of it;
//   * saving and loading across states: a save made in Misery names Misery
//     and loads Teo back there, older saves load into Kaskaw, and the homes
//     he owns in Kaskaw come back when he returns, while the cash he
//     carries is never counted twice.
//
// Run RedlineStateChecks; it prints what happened and returns non-zero if any check failed.

#include "Simulation.h"
#include "World.h"
#include "places/PlaceSystem.h"
#include "roads/RoadNetwork.h"
#include "states/StateStash.h"
#include "story/SaveGame.h"
#include "story/StoryState.h"
#include "states/StateAtlas.h"
#include "states/StateGround.h"
#include "trees/Coast.h"
#include "trees/Species.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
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

int countLines(const std::vector<std::string>& lines, const char* prefix)
{
    int n = 0;
    for (const std::string& l : lines)
        n += l.rfind(prefix, 0) == 0;
    return n;
}

std::vector<std::string> placeLines(const PlaceSystem& p)
{
    std::ostringstream f;
    p.writeLines(f);
    std::vector<std::string> out;
    std::istringstream in(f.str());
    for (std::string l; std::getline(in, l);)
        out.push_back(l);
    return out;
}

void stepFor(Simulation& sim, int frames)
{
    const SimInput none{};
    for (int i = 0; i < frames; ++i)
        sim.update(none, 1.0f / 60.0f);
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
        if (const char* dir = std::getenv("REDLINE_COUNTY_PPM")) {
            // A picture of the counties (shaded by height, rivers blue) to look the borders over.
            const int N = 500;
            const float half0 = w->sizeMetres() * 0.5f;
            std::FILE* f = std::fopen((std::string(dir) + "/" + name + "-counties.ppm").c_str(), "wb");
            std::fprintf(f, "P6 %d %d 255\n", N, N);
            const unsigned char pal[8][3] = {{230, 90, 90}, {90, 170, 230}, {120, 200, 110}, {230, 190, 80}, {180, 120, 220}, {90, 210, 200}, {240, 140, 200}, {160, 160, 160}};
            for (int j = 0; j < N; ++j)
                for (int i = 0; i < N; ++i) {
                    const glm::vec2 p{-half0 + (i + 0.5f) * w->sizeMetres() / N, -half0 + (j + 0.5f) * w->sizeMetres() / N};
                    unsigned char c[3] = {30, 60, 110};
                    const float h = is.heightAt(p);
                    if (h > kWaterLevel) {
                        const int k = w->countyAt(p) & 7;
                        const float shade = 0.6f + 0.4f * std::clamp(h / 400.0f, 0.0f, 1.0f);
                        for (int q = 0; q < 3; ++q)
                            c[q] = (unsigned char)(pal[k][q] * shade);
                        const RiverInfo r = is.river(p);
                        if (r.distance < r.halfWidth + 20.0f)
                            c[0] = 20, c[1] = 40, c[2] = 200;
                    }
                    std::fwrite(c, 1, 3, f);
                }
            std::fclose(f);
        }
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
        // Every road the map draws is on land, or up on a bridge or causeway over the water.
        int wet = 0;
        for (const roads::Route& r : w->roads().routes())
            for (const roads::RouteSample& q : r.samples)
                if (!q.raised && is.heightAt(q.p) < kWaterLevel - 0.5f && is.shoreDistance(q.p) < -15.0f)
                    ++wet;
        check(wet == 0, name + ": every road point on land or a bridge (points in the sea)", wet);
        // Counties are the state's own, grown from their towns: every town stands in its own
        // county (the name the map's corner shows there), and each county holds real land.
        int homeless = 0;
        for (const Settlement& t : w->settlements())
            if (w->countyAt(t.centre) != t.county) {
                std::printf("        %s is in %s, not %s\n", t.name.c_str(), w->counties()[size_t(w->countyAt(t.centre))].name.c_str(),
                            w->counties()[size_t(t.county)].name.c_str());
                ++homeless;
            }
        check(homeless == 0, name + ": every town inside its own county's border", homeless);
        std::vector<double> countyLand(w->counties().size(), 0.0);
        for (float y = -half; y < half; y += 200.0f)
            for (float x = -half; x < half; x += 200.0f)
                if (land(is, {x, y}))
                    countyLand[size_t(w->countyAt({x, y}))] += 200.0 * 200.0;
        check(*std::min_element(countyLand.begin(), countyLand.end()) > 12e6, name + ": every county has its own land (smallest, km2)",
              *std::min_element(countyLand.begin(), countyLand.end()) / 1e6);
        if (w->state() == State::Misery) {
            check(top > 260.0f && top < 520.0f, "Misery: the plateau stands high (top, m)", top);
            const glm::vec2 heel{6400, 7600};
            check(land(is, heel) && is.heightAt(heel) < 6.0f, "Misery: the Heel is low and flat (m)", is.heightAt(heel));
            const RiverInfo r = is.river({4400, -2000});
            check(r.halfWidth > 80.0f && r.distance < 200.0f, "Misery: the Big Muddy is wide (half width, m)", r.halfWidth);
            // St. Lose's lanes out into the country: each house block on one has its lane built.
            int laneBlocks = 0, laneBuilt = 0;
            for (int bz = 0; bz < w->blocksPerSide(); ++bz)
                for (int bx = 0; bx < w->blocksPerSide(); ++bx) {
                    const int f = w->ribbonFace(bx, bz);
                    if (f < 0)
                        continue;
                    ++laneBlocks;
                    const RoadKind k = f == 0 ? w->roadX(bx, bz) : f == 1 ? w->roadX(bx, bz + 1) : f == 2 ? w->roadZ(bx, bz) : w->roadZ(bx + 1, bz);
                    laneBuilt += k != RoadKind::None ? 1 : 0;
                }
            check(laneBlocks >= 8, "Misery: St. Lose has houses along lanes out of town (blocks)", laneBlocks);
            check(laneBuilt == laneBlocks, "Misery: every one of them has its lane (blocks with a road)", laneBuilt);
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

    std::printf("Each state's towns\n");
    for (const auto& w : {misery, mitt}) {
        int towns = 0, built = 0, low = 0, streets = 0, country = 0, worstBlocks = 1 << 30;
        std::string worst;
        for (const Settlement& t : w->settlements()) {
            if (t.radius <= 0.0f)
                continue;
            ++towns;
            int blocks = 0;
            for (int bz = w->blockZ(t.centre.y - t.radius); bz <= w->blockZ(t.centre.y + t.radius); ++bz)
                for (int bx = w->blockX(t.centre.x - t.radius); bx <= w->blockX(t.centre.x + t.radius); ++bx)
                    blocks += w->blockKind(bx, bz) == BlockKind::Urban;
            built += blocks >= 8;
            if (blocks < worstBlocks) {
                worstBlocks = blocks;
                worst = t.name;
            }
            low += std::abs(w->island().heightAt(t.centre)) < 0.5f;
            if (std::getenv("REDLINE_CITY_HEIGHTS") && t.isCity)
                for (float z = -2400; z <= 2400; z += 400) {
                    for (float x = -2400; x <= 2400; x += 400)
                        std::printf("%6.1f", w->island().heightAt(t.centre + glm::vec2(x, z)));
                    std::printf("\n");
                }
        }
        const int n = w->blocksPerSide();
        for (int line = 1; line < n; ++line)
            for (int k = 0; k < n; ++k) {
                for (RoadKind r : {w->roadX(k, line), w->roadZ(line, k)}) {
                    streets += r == RoadKind::Street;
                    country += r == RoadKind::Country;
                }
            }
        const std::string name(states::info(w->state()).name);
        check(towns >= 7 && built == towns, name + ": every town has streets of buildings (fewest: " + worst + ")", double(worstBlocks));
        check(low == towns, name + ": every town sits at street level, on low ground it settled on", double(low));
        check(streets > 300 && country > 100, name + ": town streets and country roads", double(streets + country));
        float km = 0.0f;
        int highways = 0;
        for (const roads::Route& r : w->roads().routes())
            if (r.spec.kind == roads::RouteKind::Highway) {
                ++highways;
                km += r.samples.empty() ? 0.0f : r.samples.back().s / 1000.0f;
            }
        int corridor = 0;
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx)
                corridor += w->blockKind(bx, bz) == BlockKind::Corridor;
        check(highways >= towns / 2 && km > 20.0f, name + ": state highways join its towns (km)", double(km));
        check(corridor < 40, name + ": the highways stop at the towns' edges (town blocks cleared)", double(corridor));
        // Walk the road network: every highway's ends run into a town street, a country road or
        // another route, never into a field.
        const float pitch = w->pitch(), half = w->roadWidth() * 0.5f;
        auto onGrid = [&](glm::vec2 p) {
            const glm::vec2 g = (p - w->origin() - glm::vec2(half)) / pitch;
            const int lx = int(std::lround(g.x)), lz = int(std::lround(g.y));
            const float dx = std::abs(g.x - float(lx)) * pitch, dz = std::abs(g.y - float(lz)) * pitch;
            const int bx = int(std::floor(g.x)), bz = int(std::floor(g.y));
            if (dx < half + 2.0f && dz < half + 2.0f && w->intersection(lx, lz))
                return true;
            if (dx < half + 2.0f && w->roadAlongZ(lx, bz))
                return true;
            return dz < half + 2.0f && w->roadAlongX(bx, lz);
        };
        int loose = 0;
        const auto& routes = w->roads().routes();
        for (size_t i = 0; i < routes.size(); ++i) {
            const roads::Route& r = routes[i];
            if (r.samples.empty())
                continue;
            for (const glm::vec2 end : {r.samples.front().p, r.samples.back().p}) {
                bool joined = onGrid(end);
                for (size_t j = 0; j < routes.size() && !joined; ++j)
                    if (j != i)
                        for (const roads::RouteSample& sm : routes[j].samples)
                            if (glm::distance(sm.p, end) < 12.0f) {
                                joined = true;
                                break;
                            }
                if (!joined) {
                    ++loose;
                    std::printf("      loose end: %s at (%.0f, %.0f)\n", r.spec.name.c_str(), end.x, end.y);
                }
            }
        }
        check(loose == 0, name + ": every road's ends join another road (loose ends)", double(loose));
    }

    std::printf("Each state's own ground cover and woods\n");
    {
        // Mittengan's Dune Wall: open sand with marram on the crests and the face, pine behind.
        int open = 0, held = 0, foredune = 0, kaskawDunes = 0;
        for (float z = -4000.0f; z <= 7400.0f; z += 100.0f)
            for (float x = -8000.0f; x <= -4600.0f; x += 50.0f) {
                const glm::vec2 p{x, z};
                const float d = mitt->island().dune(p);
                if (d <= 0.0f || mitt->island().heightAt(p) < 1.5f)
                    continue;
                open += d > 0.6f;
                held += d > 0.0f && d <= 0.6f;
                foredune += d > 0.6f && trees::coastAt(*mitt, p, mitt->island().heightAt(p), false).zone == trees::CoastZone::Foredune;
            }
        for (float z = -9000.0f; z <= 9000.0f; z += 500.0f)
            for (float x = -9000.0f; x <= 9000.0f; x += 500.0f)
                kaskawDunes += kaskaw->island().dune({x, z}) > 0.0f || misery->island().dune({x, z}) > 0.0f;
        check(open > 200 && held > 200, "the Dune Wall: open blowing sand and dunes held by plants (samples)", double(open + held));
        check(foredune > open * 9 / 10, "its open sand counts as foredune (marram, no meadow, no trees)", double(foredune));
        check(kaskawDunes == 0, "no inland dunes on Kaskaw or Misery", double(kaskawDunes));
        // Woods: Mittengan has jack pine; Misery is oak and hickory with red cedar, no northern conifers.
        int jack = 0, northern = 0, miseryConifers = 0, n = 0;
        for (int i = 0; i < 400; ++i) {
            const float pick = (float(i) + 0.5f) / 400.0f;
            jack += trees::chooseSpecies(*mitt, {-200.0f, 30.0f, 2600.0f}, true, false, pick) == trees::Species::JackPine;
            const trees::Species s = trees::chooseSpecies(*misery, {-2000.0f, 200.0f, 0.0f}, i % 2 == 0, false, pick);
            northern += s == trees::Species::Spruce || s == trees::Species::Hemlock || s == trees::Species::WhitePine ||
                        s == trees::Species::JackPine || s == trees::Species::PaperBirch;
            ++n;
        }
        for (float x = -6000.0f; x <= 6000.0f; x += 1000.0f)
            miseryConifers += trees::coniferShare(*misery, {x, 0.0f}, 250.0f, 0.0f) > 0.35f;
        check(jack > 100, "Mittengan's lowland pines include jack pine (of 400)", double(jack));
        check(northern == 0, "Misery's woods: no spruce, hemlock, white or jack pine, or birch", double(northern));
        check(miseryConifers == 0, "Misery stays broadleaved even up on the plateau", double(miseryConifers));
        check(trees::coniferShare(*kaskaw, {0.0f, 0.0f}, 200.0f, 0.0f) > 0.8f, "Kaskaw's woods unchanged (conifers up high)", 0.0);
    }
    {
        // Debtroit's half-wheel: avenues on the slant out from Circus Park, both ends on the grid,
        // and no building standing on them.
        std::printf("Debtroit\n");
        const glm::vec2 circus = mitt->circusPark();
        std::printf("    waterfront (%.0f, %.0f), Circus Park (%.0f, %.0f)\n", mitt->cityFront().x, mitt->cityFront().y, circus.x, circus.y);
        int spokes = 0, shore = 0;
        float shortest = 1e9f;
        for (const roads::Route& r : mitt->roads().routes()) {
            if (!r.spec.throughBlocks)
                continue;
            std::printf("    %s: %.0f m\n", r.spec.shortName.c_str(), r.length);
            if (std::getenv("REDLINE_AVENUE_SAMPLES"))
                for (size_t i = 0; i < r.samples.size() && i < 40; ++i)
                    std::printf("      (%.0f, %.0f) ground %.2f deck %.2f height %.2f street %.2f island %.2f\n", r.samples[i].p.x, r.samples[i].p.y,
                                r.samples[i].ground, r.samples[i].deck, r.samples[i].height, r.samples[i].street, mitt->island().heightAt(r.samples[i].p));
            if (r.spec.shortName == "Shore Avenue")
                ++shore;
            else if (glm::distance(r.samples.front().p, circus) < World::kCircusRadius + 120.0f) {
                ++spokes;
                shortest = std::min(shortest, r.length);
            }
        }
        check(spokes >= 3 && shortest > 500.0f, "Debtroit: avenues fan out from Circus Park (shortest, m)", shortest);
        check(shore == 1, "Debtroit: Shore Avenue runs along the water", double(shore));
        {
            // The loop: a closed rectangle of El strips round downtown, at least 2.5 km round.
            const glm::ivec4 L = mitt->loopLines();
            int strips = 0, open = 0;
            for (int x = L.x; x < L.z; ++x)
                for (const int z : {L.y, L.w}) {
                    strips += mitt->elX(x, z) ? 1 : 0;
                    open += mitt->roadX(x, z) != RoadKind::None ? 1 : 0;
                }
            for (int z = L.y; z < L.w; ++z)
                for (const int x : {L.x, L.z}) {
                    strips += mitt->elZ(x, z) ? 1 : 0;
                    open += mitt->roadZ(x, z) != RoadKind::None ? 1 : 0;
                }
            const int want = 2 * ((L.z - L.x) + (L.w - L.y));
            const glm::vec2 lo = mitt->origin() + glm::vec2(L.x, L.y) * mitt->pitch() + glm::vec2(mitt->roadWidth() * 0.5f);
            const glm::vec2 hi = mitt->origin() + glm::vec2(L.z, L.w) * mitt->pitch() + glm::vec2(mitt->roadWidth() * 0.5f);
            std::printf("    loop lines x %d..%d z %d..%d (streets x %.0f..%.0f, z %.0f..%.0f): %d strips, %.0f m\n", L.x, L.z, L.y, L.w, lo.x, hi.x, lo.y,
                        hi.y, strips, double(want) * double(mitt->pitch()));
            for (int z = L.y; z < L.w; ++z)
                if ((z - L.y) % 4 == 2)
                    std::printf("      station on the west side: strip z %.0f..%.0f\n", mitt->origin().y + float(z) * mitt->pitch() + mitt->roadWidth(),
                                mitt->origin().y + float(z + 1) * mitt->pitch());
            check(want > 0 && strips == want && open == want && double(want) * double(mitt->pitch()) >= 2500.0,
                  "Debtroit: the elevated loop runs all the way round downtown on open streets (m)", double(strips) * double(mitt->pitch()));
        }
        int under = 0;
        for (const roads::Route& r : mitt->roads().routes())
            if (r.spec.throughBlocks)
                for (const roads::RouteSample& q : r.samples) {
                    const BlockPlan plan = mitt->planBlock(mitt->blockX(q.p.x), mitt->blockZ(q.p.y));
                    for (const Lot& lot : plan.lots)
                        if (q.p.x > lot.x0 + 1.0f && q.p.x < lot.x1 - 1.0f && q.p.y > lot.z0 + 1.0f && q.p.y < lot.z1 - 1.0f)
                            ++under;
                }
        check(under == 0, "Debtroit: no building stands on an avenue (avenue points inside a lot)", under);
    }

    std::printf("Saving and loading across states\n");
    {
        namespace fs = std::filesystem;
        using namespace story;
        const fs::path dir = fs::temp_directory_path() / "redline-state-save-checks";
        fs::remove_all(dir);
#if defined(_WIN32)
        _putenv_s("REDLINE_SAVE_DIR", dir.string().c_str());
#else
        setenv("REDLINE_SAVE_DIR", dir.string().c_str(), 1);
#endif
        // Kaskaw: every home his, some cash on him.
        Simulation sim(kaskaw);
        sim.city().scheduledRuns = false;
        sim.fight().ambient = false;
        auto places = std::make_unique<PlaceSystem>(*kaskaw);
        places->ownAllHomes();
        places->addCash(4321);
        const int cash = places->cash();
        const int homes = countLines(placeLines(*places), "home ");
        check(homes > 0, "Kaskaw homes owned before setting off", homes);
        stepFor(sim, 10);

        // Off to Misery, the way the game crosses: Kaskaw's lines kept, then the new state's places.
        states::StateStash stash;
        {
            std::ostringstream f;
            places->writeLines(f);
            stash.keep(State::Kaskaw, f.str());
        }
        check(stash.lineCount(State::Kaskaw) > 0 && countLines(stash.take(State::Misery), "") == 0,
              "Kaskaw's lines kept, nothing for Misery", double(stash.lineCount(State::Kaskaw)));
        bool cashKept = false;
        for (const std::string& l : stash.saveLines())
            cashKept = cashKept || l.find(" cash ") != std::string::npos;
        check(!cashKept, "the cash he carries isn't kept with the state", 0.0);
        sim.enterState(misery, states::info(State::Misery).centre);
        places = std::make_unique<PlaceSystem>(*misery);
        places->addCash(cash - places->cash());
        const glm::vec2 spot = misery->settlements().front().centre;
        sim.dropPlayerAt(spot.x, spot.y, 0.0f);
        stepFor(sim, 120); // (the simulation runs in the new state: nothing falls over)
        const glm::vec3 saved = sim.player().feet();
        check(misery->island().heightAt({saved.x, saved.z}) > kWaterLevel, "Teo standing on Misery's ground", saved.y);

        StoryState story;
        story.set("done.out", 1);
        SaveExtras extras;
        extras.place = "St. Lose";
        extras.state = std::string(states::info(State::Misery).key);
        extras.elsewhere = stash.saveLines();
        check(writeSave(slotPath(3), sim, *places, story, extras), "saved in Misery", 0.0);
        check(readStateKey(slotPath(3)) == "misery", "the save says Misery", 0.0);
        check(readStateKey(slotPath(5)).empty(), "an empty slot names no state", 0.0);
        {
            // A save from before there were states: Kaskaw.
            std::ifstream in(slotPath(3));
            std::ofstream out(slotPath(4));
            for (std::string l; std::getline(in, l);)
                if (l.rfind("state ", 0) != 0 && l.rfind("elsewhere ", 0) != 0)
                    out << l << "\n";
        }
        check(readStateKey(slotPath(4)) == "kaskaw", "an older save loads into Kaskaw", 0.0);

        // A new session: the game starts in Kaskaw, sees the save is Misery's, crosses, then loads.
        Simulation fresh(kaskaw);
        fresh.city().scheduledRuns = false;
        fresh.fight().ambient = false;
        auto freshPlaces = std::make_unique<PlaceSystem>(*kaskaw);
        const auto key = states::fromKey(readStateKey(slotPath(3)));
        check(key && *key == State::Misery, "loading picks Misery first", 0.0);
        fresh.enterState(misery, states::info(State::Misery).centre);
        freshPlaces = std::make_unique<PlaceSystem>(*misery);
        StoryState backStory;
        SaveExtras back;
        check(readSave(slotPath(3), fresh, *freshPlaces, backStory, back), "the Misery save loads", 0.0);
        const float off = glm::distance(glm::vec2(fresh.player().feet().x, fresh.player().feet().z), glm::vec2(saved.x, saved.z));
        check(off < 3.0f, "Teo back where he saved in Misery (m off)", off);
        check(freshPlaces->cash() == cash, "his cash back, once", freshPlaces->cash());
        check(back.state == "misery" && backStory.get("done.out") == 1, "the state and the story back", 0.0);
        states::StateStash backStash;
        backStash.readSaveLines(back.elsewhere, State::Misery);
        check(backStash.lineCount(State::Kaskaw) == stash.lineCount(State::Kaskaw) && !backStash.has(State::Misery),
              "Kaskaw's kept lines back, line for line", double(backStash.lineCount(State::Kaskaw)));
        stepFor(fresh, 60);

        // Home again: Kaskaw's homes are his.
        fresh.enterState(kaskaw, states::info(State::Kaskaw).centre);
        const int carried = freshPlaces->cash();
        freshPlaces = std::make_unique<PlaceSystem>(*kaskaw);
        freshPlaces->addCash(carried - freshPlaces->cash());
        for (const std::string& l : backStash.take(State::Kaskaw))
            freshPlaces->readLine(l);
        check(countLines(placeLines(*freshPlaces), "home ") == homes, "every Kaskaw home his again", countLines(placeLines(*freshPlaces), "home "));
        check(freshPlaces->cash() == cash, "and the same cash", freshPlaces->cash());
        stepFor(fresh, 60);
        fs::remove_all(dir);
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All state checks passed");
    return g_failures ? 1 : 0;
}
