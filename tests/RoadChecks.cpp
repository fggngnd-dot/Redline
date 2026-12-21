// Headless checks for Kaskaw's road network (roads/RoadNetwork.h):
//
//   * every route in the plan is built, starts and ends on dry land, and is
//     long enough to be a road;
//   * curves are no tighter than the road's design speed allows (where the
//     plan leaves room) and slopes stay within its maximum grade;
//   * trenches only in Shy Town, bridges only over water, and the Kaskaw
//     Narrows Bridge high enough for ships;
//   * the named interchanges (The Tangle, The Junction) and service exits
//     onto the mile arterials are found;
//   * the street hierarchy: Stake and Madcap Streets are mile arterials,
//     about one line in eight is a mile arterial, about 9 in 10 residential
//     blocks have an alley.
//
// REDLINE_ROADS_PPM=file.ppm also writes a picture of the island with every
// route drawn by form (for checking the plan by eye); REDLINE_ROADS_JS=file.js
// writes the network in map units for the "Kaskaw and Shy Town map" artifact.
//
// Run RedlineRoadChecks; it prints what happened and returns non-zero if any check failed.

#include "World.h"
#include "roads/RoadNetwork.h"
#include "coast/CoastFeatures.h"
#include "GroundMeshes.h"
#include "WorldMeshes.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::roads;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void writePicture(const World& w, const RoadNetwork& net, const char* path)
{
    // REDLINE_ROADS_VIEW="x z metres" zooms in on a square of the world.
    int size = 1250;
    float mpp = w.sizeMetres() / float(size);
    glm::vec2 corner = w.origin();
    if (const char* v = std::getenv("REDLINE_ROADS_VIEW")) {
        float x = 0, z = 0, m = 0;
        if (std::sscanf(v, "%f %f %f", &x, &z, &m) == 3 && m > 0.0f) {
            corner = {x, z};
            mpp = m / float(size);
        }
    }
    std::vector<unsigned char> img(size_t(size) * size * 3);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const glm::vec2 p = corner + (glm::vec2(float(x), float(y)) + 0.5f) * mpp;
            const float h = w.groundHeight(p);
            unsigned char* c = &img[(size_t(y) * size + size_t(x)) * 3];
            if (h < kWaterLevel + 0.3f || w.island().inLake(p)) {
                c[0] = 30, c[1] = 52, c[2] = 84;
            } else {
                const float t = std::clamp(h / 700.0f, 0.0f, 1.0f);
                const bool city = w.districtAt(p) != nullptr;
                // Lit from the north-west, so valleys and ridges read.
                const float dx = w.groundHeight(p + glm::vec2(mpp, 0.0f)) - h;
                const float dz = w.groundHeight(p + glm::vec2(0.0f, mpp)) - h;
                const glm::vec3 nrm = glm::normalize(glm::vec3(-dx, mpp, -dz));
                const float lit = std::clamp(0.55f + 0.9f * glm::dot(nrm, glm::normalize(glm::vec3(-1.0f, 1.2f, -1.0f))) - 0.5f, 0.35f, 1.25f);
                c[0] = (unsigned char)std::min(255.0f, (city ? 70 : 52 + 120 * t) * lit);
                c[1] = (unsigned char)std::min(255.0f, (city ? 70 : 78 + 90 * t) * lit);
                c[2] = (unsigned char)std::min(255.0f, (city ? 76 : 50 + 110 * t) * lit);
            }
        }
    auto plot = [&](glm::vec2 p, int r, unsigned char R, unsigned char G, unsigned char B) {
        const glm::vec2 q = (p - corner) / mpp;
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                const int x = int(q.x) + dx, y = int(q.y) + dy;
                if (x < 0 || y < 0 || x >= size || y >= size)
                    continue;
                unsigned char* c = &img[(size_t(y) * size + size_t(x)) * 3];
                c[0] = R, c[1] = G, c[2] = B;
            }
    };
    // Zoomed in (under ~1.5 m a pixel) the pavement is drawn its real width,
    // lowest decks first so the bridges lie over what they cross.
    const bool wide = mpp < 1.5f;
    struct Piece { const Route* r; const RouteSample* s; };
    std::vector<Piece> pieces;
    for (const Route& r : net.routes())
        for (const RouteSample& s : r.samples)
            pieces.push_back({&r, &s});
    if (wide)
        std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.s->deck < b.s->deck; });
    for (const Piece& pc : pieces) {
        const Route& r = *pc.r;
        const RouteSample& s = *pc.s;
        const bool big = r.spec.kind != RouteKind::Highway;
        unsigned char R = 255, G = 220, B = 60;
        switch (s.form) {
        case RouteForm::Trench: R = 120, G = 200, B = 255; break;
        case RouteForm::Elevated: R = 255, G = 150, B = 60; break;
        case RouteForm::Bridge: R = 255, G = 90, B = 200; break;
        case RouteForm::Tunnel: R = 40, G = 40, B = 40; break;
        case RouteForm::Cut: R = 200, G = 200, B = 120; break;
        default:
            if (!big)
                R = 240, G = 240, B = 240;
            break;
        }
        if (!wide) {
            plot(s.p, big ? 1 : 0, R, G, B);
            continue;
        }
        if (r.spec.kind == RouteKind::Ramp) // ramps a shade paler
            R = (unsigned char)(R / 2 + 110), G = (unsigned char)(G / 2 + 110), B = (unsigned char)(B / 2 + 110);
        const glm::vec2 side{-s.dir.y, s.dir.x};
        for (float o = -r.halfWidth; o <= r.halfWidth; o += mpp * 0.7f) {
            const bool edge = std::abs(o) > r.halfWidth - 1.2f * mpp;
            for (float a = 0.0f; a < 8.0f; a += mpp * 0.7f) // to the next sample (kStep apart)
                plot(s.p + side * o + s.dir * a, 0, edge ? 20 : R, edge ? 20 : G, edge ? 20 : B);
        }
    }
    for (const Interchange& ic : net.interchanges())
        plot(ic.at, ic.system ? 4 : 2, ic.system ? 255 : 0, ic.system ? 40 : 230, ic.system ? 40 : 120);
    FILE* f = std::fopen(path, "wb");
    if (!f)
        return;
    std::fprintf(f, "P6\n%d %d\n255\n", size, size);
    std::fwrite(img.data(), 1, img.size(), f);
    std::fclose(f);
    std::printf("  wrote %s\n", path);
}

// The network for the "Kaskaw and Shy Town map" artifact, in its map units:
// const ROADS=[[name, shield, kind, lanes each way, median, [[x, y, form], ...]], ...];
// const XCH=[[name, x, y, system], ...];
void writeScript(const World& w, const RoadNetwork& net, const char* path)
{
    FILE* f = std::fopen(path, "w");
    if (!f)
        return;
    auto esc = [](const std::string& t) {
        std::string o;
        for (char c : t)
            o += c == '\'' ? std::string("\\'") : std::string(1, c);
        return o;
    };
    std::fprintf(f, "const ROADS=[");
    for (const Route& r : net.routes()) {
        std::fprintf(f, "['%s','%s','%s',%d,'%s',[", esc(r.spec.name).c_str(), esc(r.spec.shortName).c_str(), toString(r.spec.kind),
                     r.spec.lanesEachWay, esc(r.spec.median).c_str());
        float next = 0.0f;
        int lastForm = -1;
        for (size_t i = 0; i < r.samples.size(); ++i) {
            const RouteSample& s = r.samples[i];
            const bool last = i + 1 == r.samples.size();
            if (s.s < next && int(s.form) == lastForm && !last)
                continue;
            const glm::vec2 m = shytown::toMap(s.p, w.origin());
            std::fprintf(f, "[%.0f,%.0f,%d]%s", m.x, m.y, int(s.form), last ? "" : ",");
            next = s.s + 40.0f;
            lastForm = int(s.form);
        }
        std::fprintf(f, "]],\n");
    }
    std::fprintf(f, "];\nconst XCH=[");
    for (const Interchange& ic : net.interchanges()) {
        const glm::vec2 m = shytown::toMap(ic.at, w.origin());
        std::fprintf(f, "['%s',%.0f,%.0f,%d],", esc(ic.name).c_str(), m.x, m.y, ic.system ? 1 : 0);
    }
    // const RAIL=[[name, operator, intercity, [[x, y, form], ...], [[station, x, y, subway], ...]], ...];
    // (the El's lines are already drawn by the page: only their stations matter there)
    std::fprintf(f, "];\nconst RAIL=[");
    for (const RailLine& line : net.rail()) {
        std::fprintf(f, "['%s','%s',%d,[", esc(line.name).c_str(), esc(line.operatorName).c_str(), line.intercity ? 1 : 0);
        float next = 0.0f;
        const auto& sm = line.track.samples;
        for (size_t i = 0; i < sm.size() && line.intercity; ++i) {
            if (sm[i].s < next && i + 1 != sm.size())
                continue;
            const glm::vec2 m = shytown::toMap(sm[i].p, w.origin());
            std::fprintf(f, "[%.0f,%.0f,%d],", m.x, m.y, int(sm[i].form));
            next = sm[i].s + 40.0f;
        }
        std::fprintf(f, "],[");
        for (const Station& st : line.stations) {
            const glm::vec2 m = shytown::toMap(st.at, w.origin());
            std::fprintf(f, "['%s',%.0f,%.0f,%d],", esc(st.name).c_str(), m.x, m.y, st.subway ? 1 : 0);
        }
        std::fprintf(f, "]],\n");
    }
    // const FERRY=[[name, cars aboard, minutes, x1, y1, x2, y2], ...]; mainland dock first.
    std::fprintf(f, "];\nconst FERRY=[");
    for (const FerryLine& fl : RoadNetwork::ferries()) {
        const glm::vec2 a = shytown::toMap(fl.from, w.origin()), b = shytown::toMap(fl.to, w.origin());
        std::fprintf(f, "['%s',%d,%.0f,%.0f,%.0f,%.0f,%.0f],", esc(fl.name).c_str(), fl.carsAboard ? 1 : 0, fl.crossingMinutes,
                     a.x, a.y, b.x, b.y);
    }
    std::fprintf(f, "];\n");
    std::fclose(f);
    std::printf("  wrote %s\n", path);
}

} // namespace

int main()
{
    std::printf("Kaskaw road network checks\n");
    const auto t0 = std::chrono::steady_clock::now();
    World world{WorldSettings{}};
    const auto t1 = std::chrono::steady_clock::now();
    const RoadNetwork& net = world.roads();
    // Build it again on its own, to time just the roads.
    const auto t2 = std::chrono::steady_clock::now();
    RoadNetwork again(world);
    const auto t3 = std::chrono::steady_clock::now();
    const double buildMs = std::chrono::duration<double, std::milli>(t3 - t2).count();
    std::printf("  world %.0f ms, road network alone %.0f ms\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count(), buildMs);
    // (Finding the mountain routes over the land is most of it, one route a
    // thread: ~1 s here, ~2 s on CI's few-core Windows runner. Once, at load.)
    check(buildMs < 3000.0, "road network builds quickly (ms)", buildMs);

    std::printf("Routes\n");
    const size_t mains = size_t(std::count_if(net.routes().begin(), net.routes().end(),
                                              [](const Route& r) { return r.spec.kind != RouteKind::Ramp; }));
    check(mains == RoadNetwork::plan().size(), "every route in the plan is built", double(mains));
    float total = 0.0f;
    for (const Route& r : net.routes()) {
        if (r.spec.kind == RouteKind::Ramp)
            continue; // checked below
        total += r.length;
        const RouteSample& a = r.samples.front();
        const RouteSample& b = r.samples.back();
        float tightest = 1e9f, steepest = 0.0f;
        int tight = 0, unsigns = 0, trenchOutside = 0, bridgeDry = 0;
        float bridgeTop = 0.0f;
        for (size_t i = 0; i < r.samples.size(); ++i) {
            const RouteSample& s = r.samples[i];
            if (s.curvature > 0.0f) {
                tightest = std::min(tightest, 1.0f / s.curvature);
                tight += 1.0f / s.curvature < r.minRadius * 0.999f;
                if (std::getenv("REDLINE_ROADS_STEPS") && 1.0f / s.curvature < 30.0f)
                    std::printf("    tight: %s s=%.0f at (%.0f, %.0f) r %.1f\n", r.spec.name.c_str(), s.s, s.p.x, s.p.y, 1.0f / s.curvature);
                unsigns += 1.0f / s.curvature < r.minRadius * 0.999f && s.advisoryKmh <= 0.0f;
            }
            if (i > 0) {
                const RouteSample& p = r.samples[i - 1];
                steepest = std::max(steepest, std::abs(s.height - p.height) / std::max(s.s - p.s, 0.01f));
            }
            trenchOutside += s.form == RouteForm::Trench && world.districtAt(s.p) == nullptr;
            const bool wet = s.ground < kWaterLevel + 0.6f || world.island().inLake(s.p);
            bridgeDry += s.form == RouteForm::Bridge && !wet;
            if (s.form == RouteForm::Bridge)
                bridgeTop = std::max(bridgeTop, s.height);
        }
        const char* n = r.spec.name.c_str();
        float deepest = 0.0f;
        int deepCut = 0;
        for (const RouteSample& s : r.samples) {
            deepest = std::max(deepest, s.cut);
            deepCut += s.cut > 5.0f;
        }
        std::printf("  %s: cut up to %.1f m, %d m cut deeper than 5 m, %d legs found over the land (%d cramped), %d not\n", n,
                    deepest, deepCut * 8, r.legsRouted, r.legsCramped, r.legsUnrouted);
        check(r.legsUnrouted == 0, std::string(n) + ": every leg that would cut into the hills found a way over them (legs)", r.legsUnrouted);
        check(deepest <= 6.5f, std::string(n) + ": no deep cut into the land (m)", deepest);
        std::printf("  %s (%s, %s): %.1f km, %zu samples, tightest curve %.0f m (min %.0f), steepest %.1f%%, bridges up to %.0f m\n",
                    n, r.spec.shortName.c_str(), toString(r.spec.kind), r.length / 1000.0f, r.samples.size(),
                    tightest > 1e8f ? 0.0f : tightest, r.minRadius, steepest * 100.0f, bridgeTop);
        // A causeway out to an island is a short road; anything else a long one.
        check(r.length > (r.spec.isles.empty() ? 1500.0f : 500.0f), std::string(n) + ": long enough (km)", r.length / 1000.0f);
        check(a.ground > kWaterLevel && b.ground > kWaterLevel, std::string(n) + ": both ends on dry land (m)",
              std::min(a.ground, b.ground));
        check(steepest <= r.maxGrade + 0.001f, std::string(n) + ": within its maximum grade (%)", steepest * 100.0f);
        // Where the plan's corners are close together a curve can be tighter
        // than ideal (each curve only uses up to half of each straight); keep
        // that to a small share of the curves, and never below a third.
        // A road found over the land (LandRouter) bends as the hills make it:
        // its tight curves are signed with a speed instead, down to hairpins
        // on a pass road.
        const int curved = int(std::count_if(r.samples.begin(), r.samples.end(), [](const RouteSample& s) { return s.curvature > 0.0f; }));
        check(unsigns == 0, std::string(n) + ": every curve tighter than its design speed has a speed sign (samples)", unsigns);
        if (r.legsRouted == 0) {
            check(curved == 0 || tight <= curved / 3 + 2, std::string(n) + ": curves mostly as wide as its design speed wants (tight samples)", tight);
            check(tightest > r.minRadius / 3.0f, std::string(n) + ": no curve below a third of its minimum radius (m)", tightest > 1e8f ? 0.0 : tightest);
        } else {
            const float least = 12.0f; // a hairpin's half circle: 20 m and more round its middle
            check(tightest > least, std::string(n) + ": no bend tighter than a " + std::to_string(int(least)) + " m hairpin (m)",
                  tightest > 1e8f ? 0.0 : tightest);
        }
        check(trenchOutside == 0, std::string(n) + ": trenches only inside Shy Town", trenchOutside);
        // A road found over the land never runs back over itself.
        int overlaps = 0;
        for (size_t i = 0; i < r.samples.size(); i += 2)
            for (size_t k = i + 40; k < r.samples.size(); k += 2) {
                const float d = glm::distance(r.samples[i].p, r.samples[k].p);
                if (d < r.halfWidth * 2.0f + 2.0f && std::abs(r.samples[i].deck - r.samples[k].deck) < 6.0f) {
                    if (std::getenv("REDLINE_ROADS_STEPS"))
                        std::printf("    overlap: %s s=%.0f and s=%.0f at (%.0f, %.0f)\n", n, r.samples[i].s, r.samples[k].s,
                                    r.samples[i].p.x, r.samples[i].p.y);
                    ++overlaps;
                }
                if (d > 600.0f)
                    k += size_t(d / 8.0f) - 2; // far away: skip ahead
            }
        check(overlaps == 0, std::string(n) + ": never runs back over itself (sample pairs)", overlaps);
        check(bridgeDry == 0, std::string(n) + ": bridges only over water", bridgeDry);
    }
    std::printf("  %.0f km of expressway, tollway, parkway and highway in all\n", total / 1000.0f);

    std::printf("Ramps and trenches (R2)\n");
    {
        int ramps = 0, kennerlyRamps = 0, badGore = 0, badEnd = 0, steep = 0, gapsUnder = 0;
        float worst = 0.0f;
        for (const Route& r : net.routes()) {
            if (r.spec.kind != RouteKind::Ramp)
                continue;
            ++ramps;
            if (std::getenv("REDLINE_ROADS_STEPS"))
                std::printf("    ramp: %s from %.0f %.0f (deck %.1f) to %.0f %.0f (deck %.1f)\n", r.spec.name.c_str(), r.samples.front().p.x,
                            r.samples.front().p.y, r.samples.front().deck, r.samples.back().p.x, r.samples.back().p.y, r.samples.back().deck);
            const Route& parent = net.routes()[size_t(r.parent)];
            kennerlyRamps += parent.spec.name == "Kennerly Expressway";
            // One end level with its route, the other at the street (or the ground in the country).
            const RouteSample& f = r.samples.front();
            const RouteSample& b = r.samples.back();
            auto mainDeck = [&](glm::vec2 q) {
                float best = 1e9f, deck = 0.0f;
                for (size_t k = 0; k + 1 < parent.samples.size(); ++k) {
                    const glm::vec2 a = parent.samples[k].p, c = parent.samples[k + 1].p;
                    const glm::vec2 ab = c - a;
                    const float t = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                    const float d = glm::length(q - (a + ab * t));
                    if (d < best) {
                        best = d;
                        deck = glm::mix(parent.samples[k].deck, parent.samples[k + 1].deck, t);
                    }
                }
                return deck;
            };
            const float gf = std::abs(f.deck - mainDeck(f.p)), gb = std::abs(b.deck - mainDeck(b.p));
            const float level = world.districtAt(f.p) ? 0.0f : groundAt(world, (f.p + b.p) * 0.5f);
            const RouteSample& street = gf < gb ? b : f;
            badGore += std::min(gf, gb) > 0.05f;
            badEnd += r.joins < 0 && std::abs(street.deck - level) > 1.0f && world.districtAt(f.p) != nullptr;
            for (size_t i = 1; i < r.samples.size(); ++i) {
                const float g = std::abs(r.samples[i].deck - r.samples[i - 1].deck) / std::max(r.samples[i].s - r.samples[i - 1].s, 0.5f);
                worst = std::max(worst, g);
                steep += g > 0.095f;
                if (g > 0.095f && std::getenv("REDLINE_ROADS_STEPS"))
                    std::printf("    steep ramp: %s s=%.0f %.2f -> %.2f\n", r.spec.name.c_str(), r.samples[i].s, r.samples[i - 1].deck, r.samples[i].deck);
            }
        }
        // Under a street that crosses a trench there's room for a truck.
        for (const Route& r : net.routes())
            for (const RouteSample& s : r.samples)
                if (s.sunk && net.streetOverTrench(s.p) == RoadNetwork::Over::Bridge && s.deck > std::min(s.street, 0.0f) - 5.2f) {
                        ++gapsUnder;
                        if (std::getenv("REDLINE_ROADS_STEPS"))
                            std::printf("    low under a street: %s s=%.0f deck %.2f\n", r.spec.name.c_str(), s.s, s.deck);
                    }
        // Streets crossing a trench on slabs (2 m pieces), and stretches closed off at one.
        int bridged = 0, lids = 0;
        for (const Route& r : net.routes())
            for (const RouteSample& s : r.samples)
                if (s.sunk) {
                    const glm::vec2 side{-s.dir.y, s.dir.x};
                    for (float o = -r.halfWidth; o <= r.halfWidth; o += 2.0f) {
                        const auto over = net.streetOverTrench(s.p + side * o);
                        bridged += over == RoadNetwork::Over::Bridge;
                        lids += over == RoadNetwork::Over::Cut;
                        if (over == RoadNetwork::Over::Cut && std::getenv("REDLINE_ROADS_STEPS")) {
                            const glm::vec2 q = s.p + side * o, g = (q - world.origin()) / world.pitch();
                            const int bx = int(std::floor(g.x)), bz = int(std::floor(g.y));
                            std::printf("    lid: %s s=%.0f o=%.0f deck %.1f at %.1f %.1f kinds X %d Z %d I %d\n", r.spec.name.c_str(), s.s, o, s.deck,
                                        (g.x - float(bx)) * world.pitch(), (g.y - float(bz)) * world.pitch(), int(world.roadX(bx, bz)),
                                        int(world.roadZ(bx, bz)), int(world.intersectionKind(bx, bz)));
                        }
                    }
                }
        std::printf("  street pieces over trenches: %d on slabs; %d street stretches closed off\n", bridged, world.streetsClosed());
        check(lids == 0, "no street left lying too low over a trench (pieces)", lids);
        check(world.streetsClosed() > 0 && world.streetsClosed() < 200, "a few street stretches closed off at the trenches",
              world.streetsClosed());
        if (const Route* k = net.find("Kennerly Expressway"); k && std::getenv("REDLINE_ROADS_STEPS"))
            for (size_t i = 0; i < k->samples.size(); i += 25)
                std::printf("    kennerly s=%.0f at %.0f %.0f deck %.1f dir %.2f %.2f sunk %d\n", k->samples[i].s, k->samples[i].p.x,
                            k->samples[i].p.y, k->samples[i].deck, k->samples[i].dir.x, k->samples[i].dir.y, int(k->samples[i].sunk));
        int sunk = 0;
        if (const Route* k = net.find("Kennerly Expressway"))
            for (const RouteSample& s : k->samples)
                sunk += s.sunk;
        std::printf("  %d ramps (%d on the Kennerly), steepest %.1f%%, %d Kennerly samples below the streets\n", ramps,
                    kennerlyRamps, worst * 100.0f, sunk);
        check(ramps >= 16, "diamond ramps at the service interchanges", ramps);
        check(kennerlyRamps >= 8, "the Kennerly's trench has ramps up to its exits", kennerlyRamps);
        check(badGore == 0, "every ramp leaves or joins its route level with it", badGore);
        check(badEnd == 0, "every city ramp meets its street at street level", badEnd);
        check(steep == 0, "no ramp steeper than 9.5% (worst %)", worst * 100.0f);
        check(sunk > 100, "the Kennerly runs below the city streets in a real trench", sunk);
        check(gapsUnder == 0, "4.4 m of clearance under every street left crossing a trench (low samples)", gapsUnder);
    }
    check(total > 80000.0f, "a whole island's worth of main roads (km)", total / 1000.0f);

    if (const Route* coast = net.find("Kaskaw Coast Highway"))
        check(coast->length > 25000.0f, "the Coast Highway goes most of the way round the island (km)", coast->length / 1000.0f);
    else
        check(false, "the Coast Highway exists", 0);
    if (const Route* north = net.find("North Shore Tollway")) {
        float top = 0.0f;
        for (const RouteSample& s : north->samples)
            if (s.form == RouteForm::Bridge)
                top = std::max(top, s.height);
        check(top > 35.0f, "the Kaskaw Narrows Bridge stands high over the shipping channel (m)", top);
    }
    if (const Route* k = net.find("Kennerly Expressway")) {
        int trench = 0;
        for (const RouteSample& s : k->samples)
            trench += s.form == RouteForm::Trench;
        check(trench > int(k->samples.size()) / 2, "the Kennerly runs mostly in its trench through Shy Town (share)",
              double(trench) / double(k->samples.size()));
    }
    if (const Route* sky = net.find("Calder Skyway")) {
        int up = 0;
        for (const RouteSample& s : sky->samples)
            up += s.form == RouteForm::Elevated || s.form == RouteForm::Bridge;
        check(up > int(sky->samples.size()) / 2, "the Calder Skyway is up on its viaduct (share)", double(up) / double(sky->samples.size()));
    }

    std::printf("Interchanges\n");
    int system = 0, service = 0;
    bool tangle = false, junction = false;
    for (const Interchange& ic : net.interchanges()) {
        system += ic.system;
        service += !ic.system;
        tangle = tangle || ic.name == "The Tangle";
        junction = junction || ic.name == "The Junction";
    }
    for (const Interchange& ic : net.interchanges())
        if (ic.system)
            std::printf("  system: %s\n", ic.name.c_str());
    std::printf("  %d system interchanges, %d service interchanges and junctions\n", system, service);
    check(tangle, "The Tangle joins the Kennerly, Ironside and Ryland", tangle);
    check(junction, "The Junction joins the Kennerly and the Edems", junction);
    check(system >= 8, "the spokes, the beltway and the tollways meet at system interchanges", system);
    int kennerlyExits = 0;
    for (const Interchange& ic : net.interchanges())
        kennerlyExits += !ic.system && ic.routeA >= 0 && net.routes()[size_t(ic.routeA)].spec.name == "Kennerly Expressway";
    check(kennerlyExits >= 3, "the Kennerly has exits onto the mile arterials", kennerlyExits);
    // Every road out to the islands joins the rest of the network: no
    // island road you can't drive to.
    for (int i = 0; i < int(net.routes().size()); ++i) {
        const Route& r = net.routes()[size_t(i)];
        if (r.spec.isles.empty())
            continue;
        int joins = 0;
        float step = 0.0f;
        for (const Interchange& ic : net.interchanges()) {
            joins += ic.routeA == i || ic.routeB == i;
            // Where it ends on another road, the two meet level (a junction
            // at grade, not a bridge end hanging over the other road).
            if (ic.routeA == i && ic.routeB >= 0)
                step = std::max(step, std::abs(r.at(ic.sA).deck - net.routes()[size_t(ic.routeB)].at(ic.sB).deck));
        }
        check(joins > 0, r.spec.name + ": joined to the rest of the roads (junctions)", joins);
        check(step < 1.0f, r.spec.name + ": meets the road it joins level (m)", step);
    }

    std::printf("Ferries\n");
    for (const FerryLine& fl : RoadNetwork::ferries()) {
        // Each end at its pier, and a road down to the mainland dock.
        float landing = 1e9f, pier = 1e9f, road = 1e9f;
        for (const coast::Feature& ft : world.coast().features()) {
            if (ft.kind != coast::FeatureKind::Pier)
                continue;
            if (ft.name == fl.landing)
                landing = glm::distance(ft.at, fl.from);
            if (ft.name == fl.pier)
                pier = glm::distance(ft.at, fl.to);
        }
        for (const Route& r : net.routes())
            if (!r.samples.empty())
                road = std::min({road, glm::distance(r.samples.front().p, fl.from), glm::distance(r.samples.back().p, fl.from)});
        std::printf("  %s: %.1f km over the water, %.0f min%s\n", fl.name.c_str(), glm::distance(fl.from, fl.to) / 1000.0f,
                    fl.crossingMinutes, fl.carsAboard ? ", cars aboard" : ", foot and bikes only");
        check(landing < 150.0f, fl.name + ": leaves from its mainland dock (m)", landing);
        check(pier < 150.0f, fl.name + ": lands at the island's pier (m)", pier);
        check(road < 120.0f, fl.name + ": a road runs down to the dock (m)", road);
    }

    std::printf("Drivable roads (first pass)\n");
    {
        const int n = world.blocksPerSide();
        int under = 0, steps = 0, corridor = 0, urbanOnRoad = 0;
        float worstStep = 0.0f;
        for (const Route& r : net.routes())
            for (size_t i = 0; i < r.samples.size(); ++i) {
                const RouteSample& s = r.samples[i];
                const glm::vec2 side{-s.dir.y, s.dir.x};
                for (float o : {-r.halfWidth, 0.0f, r.halfWidth}) {
                    const float g = groundAt(world, s.p + side * o);
                    under += s.deck < g - 0.05f;
                    if (s.deck < g - 0.05f && std::getenv("REDLINE_ROADS_STEPS"))
                        std::printf("    under: %s s=%.0f (%.0f,%.0f) o=%.0f deck %.2f ground %.2f raised %d carved %d\n", r.spec.name.c_str(), s.s, s.p.x, s.p.y, o,
                                    s.deck, g, int(s.raised), int(s.carved));
                }
                if (i > 0) {
                    const float ds = s.s - r.samples[i - 1].s;
                    const float grade = std::abs(s.deck - r.samples[i - 1].deck) / std::max(ds, 0.5f);
                    worstStep = std::max(worstStep, grade);
                    steps += grade > 0.16f;
                    if (grade > 0.16f && std::getenv("REDLINE_ROADS_STEPS"))
                        std::printf("    steep: %s s=%.0f deck %.1f -> %.1f ground %.1f form %d\n", r.spec.name.c_str(), s.s,
                                    r.samples[i - 1].deck, s.deck, s.ground, int(s.form));
                }
            }
        check(under == 0, "the pavement is never under the ground across the road (points)", under);
        check(steps == 0, "no slope on a route steeper than 16% (worst %)", worstStep * 100.0f);
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                corridor += world.blockKind(bx, bz) == BlockKind::Corridor;
                urbanOnRoad += world.isUrban(bx, bz) && net.blockOnCorridor(bx, bz, 0.0f);
            }
        std::printf("  %d city and town blocks cleared for the routes\n", corridor);
        check(corridor > 50, "blocks are cleared where the expressways cut through the city", corridor);
        check(urbanOnRoad == 0, "no city block's buildings stand on a route", urbanOnRoad);
        // The chunk under the middle of the Kennerly has pavement you can collide with.
        if (const Route* k = net.find("Kennerly Expressway")) {
            const RouteSample& m = k->samples[k->samples.size() / 2];
            const int cx = int(std::floor((m.p.x - world.origin().x) / world.chunkSize()));
            const int cz = int(std::floor((m.p.y - world.origin().y) / world.chunkSize()));
            const redline::MeshData col = buildChunkCollision(world, cx, cz);
            int hits = 0;
            for (size_t i = 0; i + 2 < col.indices.size(); i += 3) {
                glm::vec3 v[3];
                for (int j = 0; j < 3; ++j)
                    v[j] = col.vertices[col.indices[i + size_t(j)]].position + col.origin;
                const glm::vec2 a{v[0].x, v[0].z}, b{v[1].x, v[1].z}, c{v[2].x, v[2].z};
                auto cr = [](glm::vec2 p, glm::vec2 q, glm::vec2 r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
                const float d0 = cr(a, b, m.p), d1 = cr(b, c, m.p), d2 = cr(c, a, m.p);
                const bool inside = (d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0);
                if (inside && std::abs(v[0].y - m.deck) < 0.3f)
                    ++hits;
            }
            check(hits > 0, "the Kennerly's pavement is in its chunk's collision", hits);
        }
    }

    std::printf("System interchanges (connectors)\n");
    {
        // Free-flowing ramps from one expressway to another: cloverleafs where
        // two cross, directional T's (left turns fly over) where one ends on another.
        auto deckOn = [](const Route& r, glm::vec2 q) {
            float best = 1e9f, deck = 0.0f;
            for (size_t k = 0; k + 1 < r.samples.size(); ++k) {
                const glm::vec2 a = r.samples[k].p, c = r.samples[k + 1].p, ab = c - a;
                const float t = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                const float d = glm::length(q - (a + ab * t));
                if (d < best) {
                    best = d;
                    deck = glm::mix(r.samples[k].deck, r.samples[k + 1].deck, t);
                }
            }
            return std::pair{best, deck};
        };
        int connectors = 0, loops = 0, flyovers = 0, offLevel = 0, clashes = 0, unposted = 0, onAir = 0;
        float steepest = 0.0f, tightest = 1e9f, highest = -1e9f;
        const auto& routes = net.routes();
        for (const Route& r : routes) {
            if (r.spec.kind != RouteKind::Ramp || r.joins < 0)
                continue;
            ++connectors;
            loops += r.spec.name.find("(loop)") != std::string::npos;
            flyovers += r.spec.name.find("(flyover)") != std::string::npos;
            const Route& from = routes[size_t(r.parent)];
            const Route& to = routes[size_t(r.joins)];
            const auto [df, kf] = deckOn(from, r.samples.front().p);
            const auto [dt, kt] = deckOn(to, r.samples.back().p);
            const bool bad = std::abs(kf - r.samples.front().deck) > 0.05f || std::abs(kt - r.samples.back().deck) > 0.05f ||
                             df > from.halfWidth + 5.6f || dt > to.halfWidth + 5.6f;
            offLevel += bad;
            if (bad)
                std::printf("    off level: %s (%.2f vs %.2f at %.0f m, %.2f vs %.2f at %.0f m)\n", r.spec.name.c_str(), r.samples.front().deck, kf, df,
                            r.samples.back().deck, kt, dt);
            for (size_t i = 1; i < r.samples.size(); ++i) {
                const RouteSample& q = r.samples[i];
                steepest = std::max(steepest, std::abs(q.deck - r.samples[i - 1].deck) / std::max(q.s - r.samples[i - 1].s, 0.5f));
                highest = std::max(highest, q.deck - q.ground);
                // Never left on the air: where the ground (as the roads left it) is well below
                // the pavement, it's on a slab with barriers (a trench dug beside it, a valley).
                if (!q.raised && !q.sunk && q.deck - world.groundHeight(q.p) > 3.0f) {
                    ++onAir;
                    if (std::getenv("REDLINE_ROADS_STEPS"))
                        std::printf("    on the air: %s s=%.0f deck %.1f ground %.1f\n", r.spec.name.c_str(), q.s, q.deck, world.groundHeight(q.p));
                }
                if (q.curvature > 1e-4f) {
                    tightest = std::min(tightest, 1.0f / q.curvature);
                    if (1.0f / q.curvature < 50.0f && std::getenv("REDLINE_ROADS_STEPS"))
                        std::printf("    tight: %s s=%.0f of %.0f radius %.0f\n", r.spec.name.c_str(), q.s, r.length, 1.0f / q.curvature);
                    unposted += 1.0f / q.curvature < 150.0f && q.advisoryKmh <= 0.0f;
                }
                // Nothing crosses it at its own level (away from where it splits off and joins).
                if (q.s < 60.0f || q.s > r.length - 60.0f)
                    continue;
                for (const Route& o : routes) {
                    if (&o == &r || o.spec.kind == RouteKind::Rail)
                        continue;
                    if (q.p.x < o.min.x - 5.0f || q.p.x > o.max.x + 5.0f || q.p.y < o.min.y - 5.0f || q.p.y > o.max.y + 5.0f)
                        continue;
                    if (o.spec.kind == RouteKind::Ramp &&
                        (glm::distance(o.samples.front().p, r.samples.front().p) < 80.0f || glm::distance(o.samples.back().p, r.samples.back().p) < 80.0f ||
                         glm::distance(o.samples.front().p, r.samples.back().p) < 80.0f || glm::distance(o.samples.back().p, r.samples.front().p) < 80.0f))
                        continue;
                    const auto [d, k] = deckOn(o, q.p);
                    if (d < o.halfWidth + 2.3f && std::abs(k - q.deck) < 5.5f) {
                        ++clashes;
                        if (std::getenv("REDLINE_ROADS_STEPS"))
                            std::printf("    clash: %s s=%.0f deck %.1f with %s deck %.1f (%.0f m)\n", r.spec.name.c_str(), q.s, q.deck, o.spec.name.c_str(), k, d);
                        break;
                    }
                }
            }
        }
        std::printf("  %d connector ramps (%d loops, %d flyovers), steepest %.1f%%, tightest %.0f m, up to %.1f m above the ground\n", connectors, loops,
                    flyovers, steepest * 100.0f, tightest, highest);
        check(connectors >= 30, "free-flowing connector ramps at the system interchanges", connectors);
        check(loops == 8, "two cloverleafs, four loops each", loops);
        check(flyovers >= 6, "left turns fly over at the T junctions", flyovers);
        check(offLevel == 0, "every connector leaves and joins its expressway level with it", offLevel);
        check(steepest <= 0.09f, "no connector steeper than 9% (worst %)", steepest * 100.0f);
        check(tightest >= 45.0f, "no connector curve much tighter than a 55 m loop (m)", tightest);
        check(unposted == 0, "a posted speed on every sharp connector curve (points)", unposted);
        check(clashes == 0, "no road crosses a connector at its own level (points)", clashes);
        check(onAir == 0, "no connector pavement left hanging over dug-out ground without a deck (points)", onAir);
        // The ending route of each T stops short of the road it joins (the connectors carry on).
        int crossings = 0;
        for (const Interchange& ic : net.interchanges())
            crossings += ic.system && ic.sA > 60.0f && ic.sA < routes[size_t(ic.routeA)].length - 60.0f && ic.sB > 60.0f &&
                         ic.sB < routes[size_t(ic.routeB)].length - 60.0f;
        check(crossings == 2, "two expressways cross mid-route (both cloverleafs)", crossings);
    }

    std::printf("Railways\n");
    {
        int elStations = 0, subwayStations = 0, lines = 0;
        for (const RailLine& line : net.rail()) {
            const Route& t = line.track;
            float steepest = 0.0f;
            int bridges = 0;
            for (size_t i = 1; i < t.samples.size(); ++i) {
                const float ds = t.samples[i].s - t.samples[i - 1].s;
                if (ds > 0.5f)
                    steepest = std::max(steepest, std::abs(t.samples[i].height - t.samples[i - 1].height) / ds);
                bridges += t.samples[i].form == RouteForm::Bridge;
            }
            if (line.intercity) {
                std::printf("  %s (%s): %.1f km, %zu stations, steepest %.1f%%, %d m of bridge\n", line.name.c_str(),
                            line.operatorName.c_str(), t.length / 1000.0f, line.stations.size(), steepest * 100.0f, bridges * 8);
                check(t.length > 25000.0f, line.name + ": goes round the island (km)", t.length / 1000.0f);
                check(line.stations.size() >= 10, line.name + ": stops at Union Terminal and every big town", double(line.stations.size()));
                check(steepest <= t.maxGrade + 0.001f, line.name + ": no grade a train can't climb (%)", steepest * 100.0f);
                int wet = 0;
                for (const Station& st : line.stations)
                    if (world.groundHeight(st.at) < kWaterLevel + 0.5f) {
                        ++wet;
                        std::printf("    wet station: %s %.2f at %.0f %.0f near %s\n", st.name.c_str(), world.groundHeight(st.at), st.at.x, st.at.y, net.nearest(st.at, 200.0f).route >= 0 ? net.routes()[size_t(net.nearest(st.at, 200.0f).route)].spec.name.c_str() : "-");
                    }
                check(wet == 0, line.name + ": every station on dry land", wet);
                for (const RailSpec& spec : RoadNetwork::railPlan())
                    if (spec.name == line.name)
                        for (size_t k = 0; k < spec.stations.size() && k < line.stations.size(); ++k) {
                            const float d = glm::distance(line.stations[k].at, shytown::toWorld(spec.stations[k].second, world.origin()));
                            check(d < 900.0f, line.name + ": " + spec.stations[k].first + " station is in town (m from its centre)", d);
                        }
            } else {
                ++lines;
                elStations += int(line.stations.size());
                for (const Station& st : line.stations)
                    subwayStations += st.subway;
            }
        }
        std::printf("  El: %d lines, %d stations (%d in the downtown subways)\n", lines, elStations, subwayStations);
        check(lines == int(shytown::elLines().size()), "every El line is in the rail plan", lines);
        check(elStations >= 40, "El stations all over Shy Town", elStations);
        check(subwayStations >= 2, "the Crimson and Blue Lines go underground downtown (subway stations)", subwayStations);
    }

    std::printf("Street hierarchy\n");
    const int n = world.blocksPerSide();
    const int zx = RoadNetwork::kZeroLineX, zz = RoadNetwork::kZeroLineZ;
    const int ringX = world.blockX(shytown::toWorld({690, 630}, world.origin()).x);
    const int ringZ = world.blockZ(shytown::toWorld({690, 630}, world.origin()).y);
    check(net.classZ(zx, ringZ) == StreetClass::Mile, "Stake Street (the north-south zero line) is a mile arterial", 0);
    check(net.classX(ringX, zz) == StreetClass::Mile, "Madcap Street (the east-west zero line) is a mile arterial", 0);
    int counts[5] = {0, 0, 0, 0, 0};
    for (int bz = 0; bz < n; ++bz)
        for (int lx = 1; lx < n; ++lx) {
            const glm::vec2 p = world.blockMin(lx, bz) - glm::vec2(world.roadWidth() * 0.5f, -world.settings().blockSize * 0.5f);
            if (world.districtAt(p) == nullptr)
                continue;
            ++counts[int(net.classZ(lx, bz))];
        }
    const int streets = counts[1] + counts[2] + counts[3];
    std::printf("  Shy Town north-south strips: %d side, %d half-mile, %d mile, %d county\n", counts[1], counts[2], counts[3], counts[4]);
    check(streets > 0 && std::abs(double(counts[3]) / streets - 0.125) < 0.04, "about one street in eight is a mile arterial (share)",
          streets ? double(counts[3]) / streets : 0.0);
    check(streets > 0 && std::abs(double(counts[2]) / streets - 0.125) < 0.04, "and one in eight a half-mile arterial (share)",
          streets ? double(counts[2]) / streets : 0.0);

    int residential = 0, withAlley = 0, downtown = 0, downtownAlley = 0, alongX = 0;
    for (int bz = 0; bz < n; ++bz)
        for (int bx = 0; bx < n; ++bx) {
            if (world.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const glm::vec2 c = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
            const District* d = world.districtAt(c);
            if (!d)
                continue;
            bool ax = false;
            const bool has = net.alley(bx, bz, &ax);
            if (d->kind == DistrictKind::Downtown) {
                ++downtown;
                downtownAlley += has;
            } else if (d->kind != DistrictKind::Industrial) {
                ++residential;
                withAlley += has;
                alongX += has && ax;
            }
        }
    const double share = residential ? double(withAlley) / residential : 0.0;
    std::printf("  %d of %d residential blocks have an alley (%d run east-west); %d of %d downtown blocks\n", withAlley,
                residential, alongX, downtownAlley, downtown);
    check(share > 0.85 && share < 0.95, "about 9 in 10 residential blocks have an alley (share)", share);
    check(alongX > withAlley / 5 && alongX < withAlley * 4 / 5, "alleys run both ways across the city, by neighbourhood (east-west share)",
          withAlley ? double(alongX) / withAlley : 0.0);

    if (const char* ppm = std::getenv("REDLINE_ROADS_PPM"))
        writePicture(world, net, ppm);
    if (const char* js = std::getenv("REDLINE_ROADS_JS"))
        writeScript(world, net, js);

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll road checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
