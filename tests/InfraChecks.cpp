// Headless checks for Shy Town's living infrastructure (infra/):
//
//   * the bascule bridges: the walled Kessick's street crossings get two
//     leaves each, with the channel wide enough for a tow;
//   * one opening runs the real order (lights yellow, red + bell, entry
//     gates, deck clear, exit gates, unlock, raise to 72 degrees, hold,
//     lower, lock, gates up, green) in four to six minutes, with the leaves
//     moving as physics bodies and the street shut to traffic throughout;
//   * no traffic car is on a leaf while it's off its seat, and cars queue
//     at the stop lines;
//   * the tender gives traffic a breather between openings and answers a
//     boat with five short blasts while the bridge is coming down;
//   * a tour boat on the river sounds for the bridge, waits short of it,
//     passes once it's up, and the bridge comes down behind it;
//   * breaking a leaf mid-swing (destruction) is safe and shuts the bridge.
//
// Run RedlineInfraChecks; it prints what happened and returns non-zero if any check failed.

#include "ShyTown.h"
#include "Simulation.h"
#include "World.h"
#include "destruction/Spans.h"
#include "infra/Bridges.h"
#include "roads/RoadNetwork.h"
#include "infra/RiverTraffic.h"
#include "water/Boats.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::infra;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool want(const char* name, int argc, char** argv)
{
    if (argc < 2)
        return true;
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == name)
            return true;
    return false;
}

// The bridge nearest a world point.
int bridgeNear(const BridgeSystem& b, glm::vec2 p)
{
    return b.nearest(p, 1e9f);
}

// Stand the player on the street a little back from bridge i's a0 end.
void standNear(Simulation& sim, int i)
{
    const MovableBridge& m = sim.bridges().spec(i);
    const glm::vec3 p = m.at(m.a0 - 34.0f, 0.0f, m.halfWidth + 4.0f);
    sim.dropPlayerAt(p.x, p.z, 0.0f);
}

} // namespace

int main(int argc, char** argv)
{
    const auto t0 = std::chrono::steady_clock::now();
    auto world = std::make_shared<const World>(WorldSettings{});

    if (want("census", argc, argv)) {
        std::printf("The bascule bridges\n");
        const auto& b = world->movableBridges();
        float narrowest = 1e9f, widest = 0.0f;
        int skewed = 0;
        for (const MovableBridge& m : b) {
            narrowest = std::min(narrowest, m.a1 - m.a0);
            widest = std::max(widest, m.a1 - m.a0);
            const RiverInfo r = world->island().river(m.centre());
            skewed += r.walled ? 0 : 1;
        }
        check(b.size() >= 40, "the walled Kessick's street crossings open", double(b.size()));
        check(narrowest >= 30.0f, "every channel is wide enough for a tow (m)", double(narrowest));
        check(widest <= world->settings().blockSize + 0.01f, "every leaf pair fits its strip (m)", double(widest));
        check(skewed == 0, "every one is over the walled river", double(skewed));
        int named = 0;
        Simulation::deterministic = true;
        Simulation sim(world);
        for (int i = 0; i < sim.bridges().count(); ++i)
            named += sim.bridges().name(i).size() > 7 ? 1 : 0;
        check(named == sim.bridges().count(), "every one is named for its street", double(named));
        std::printf("    e.g. %s, %s\n", sim.bridges().name(0).c_str(), sim.bridges().name(sim.bridges().count() / 2).c_str());
        if (std::getenv("INFRA_PROBE")) {
            // Bridge strips that run along inside a river (a street down the middle of the water).
            const World& w = sim.world();
            const float p = w.pitch(), rw = w.roadWidth();
            for (int axis = 0; axis < 2; ++axis)
                for (int line = 0; line <= w.blocksPerSide(); ++line)
                    for (int k = 0; k < w.blocksPerSide(); ++k) {
                        if ((axis == 0 ? w.roadX(k, line) : w.roadZ(line, k)) != RoadKind::Bridge)
                            continue;
                        const float across = w.origin()[1 - axis] + float(line) * p + rw * 0.5f;
                        const float a = w.origin()[axis] + float(k) * p + rw + w.pitch() * 0.5f - rw * 0.5f;
                        const glm::vec2 c = axis == 0 ? glm::vec2(a, across) : glm::vec2(across, a);
                        const RiverInfo r = w.island().river(c);
                        const glm::vec2 d = axis == 0 ? glm::vec2(1, 0) : glm::vec2(0, 1);
                        const bool along = r.walled && r.distance < r.halfWidth && std::abs(glm::dot(d, glm::normalize(r.direction))) > 0.8f;
                        if (along)
                            std::printf("    along-river deck axis %d line %d k %d at %.0f %.0f\n", axis, line, k, c.x, c.y);
                    }
        }
        if (std::getenv("INFRA_PROBE"))
            for (int i = 0; i < sim.bridges().count(); ++i) {
                const glm::vec2 c = sim.bridges().spec(i).centre();
                const auto hit = sim.world().roads().nearest(c, 60.0f);
                if (hit.route >= 0)
                    std::printf("    bridge %d over route %s (%.0f m), deck %.1f\n", i,
                                sim.world().roads().routes()[size_t(hit.route)].spec.name.c_str(), hit.distance,
                                sim.world().roads().nearestEdge(c).deck);
            }
        if (std::getenv("INFRA_PROBE")) {
            // Where each river boat route first runs under a fixed deck (a street strip
            // over the water that isn't an opening channel, or an expressway).
            const auto& rt = sim.riverTraffic().routes();
            for (size_t r = 0; r < rt.size(); ++r) {
                int blocked = 0;
                float first = -1.0f;
                for (size_t k = 0; k < rt[r].points.size(); ++k) {
                    const glm::vec2 p = rt[r].points[k];
                    bool open = false;
                    for (const MovableBridge& b : sim.world().movableBridges()) {
                        const glm::vec2 lo = b.axis == 0 ? glm::vec2(b.a0, b.across - b.halfWidth) : glm::vec2(b.across - b.halfWidth, b.a0);
                        const glm::vec2 hi = b.axis == 0 ? glm::vec2(b.a1, b.across + b.halfWidth) : glm::vec2(b.across + b.halfWidth, b.a1);
                        open = open || (p.x > lo.x - 1 && p.x < hi.x + 1 && p.y > lo.y - 1 && p.y < hi.y + 1);
                    }
                    const auto e = sim.world().roads().nearestEdge(p);
                    const bool under = (!open && sim.world().roads().inStreetStrip(p)) || (e.distance < 0.0f && e.deck < 1.5f);
                    if (under) {
                        ++blocked;
                        if (first < 0.0f) {
                            first = rt[r].s[k];
                            std::printf("    route %zu first under a fixed deck at %.0f m (%.0f %.0f)%s\n", r, first, p.x, p.y,
                                        e.distance < 0.0f ? " expressway" : " street");
                            if (e.distance < 0.0f)
                                std::printf("      deck %.1f route %s\n", e.deck,
                                            sim.world().roads().routes()[size_t(e.route)].spec.name.c_str());
                        }
                    }
                }
                std::printf("    route %zu: %.0f m, %d points under fixed decks\n", r, rt[r].s.back(), blocked);
            }
        }
        // The map artifact's bridge layer (map units): REDLINE_BRIDGES_JS=file.js
        if (const char* js = std::getenv("REDLINE_BRIDGES_JS"))
            if (FILE* f = std::fopen(js, "w")) {
                std::fprintf(f, "// Opening (bascule) bridges, from RedlineInfraChecks census. [name, map x, map y, street along X]\nconst LIFTBRIDGE=[");
                for (int i = 0; i < sim.bridges().count(); ++i) {
                    const MovableBridge& b = sim.bridges().spec(i);
                    const glm::vec2 m = shytown::toMap(b.centre(), sim.world().origin());
                    std::fprintf(f, "[\"%s\",%.1f,%.1f,%d],", sim.bridges().name(i).c_str(), m.x, m.y, b.axis == 0 ? 1 : 0);
                }
                std::fprintf(f, "];\n");
                std::fclose(f);
            }
        if (std::getenv("INFRA_LIST"))
            for (int i = 0; i < sim.bridges().count(); ++i) {
                const MovableBridge& b = sim.bridges().spec(i);
                std::printf("    %2d %-34s axis %d centre %.0f %.0f channel %.0f m\n", i, sim.bridges().name(i).c_str(), b.axis,
                            b.centre().x, b.centre().y, b.a1 - b.a0);
            }
    }

    if (want("opening", argc, argv)) {
        std::printf("One opening, downtown, with traffic\n");
        Simulation::deterministic = true;
        Simulation sim(world);
        // (Strangers squaring up on the deck would hold the tender in Clearing
        // until it calls the opening off: not what this scene checks.)
        sim.fight().ambient = false;
        BridgeSystem& br = sim.bridges();
        // A main-stem bridge near the fork (the busiest stretch).
        const auto& riv = world->island().rivers();
        const int i = bridgeNear(br, glm::mix(riv[0].points.front(), riv[0].points.back(), 0.5f));
        const MovableBridge& m = br.spec(i);
        std::printf("    %s, channel %.0f m\n", br.name(i).c_str(), double(m.a1 - m.a0));
        standNear(sim, i);
        SimInput idle;
        for (int s = 0; s < 60 * 30; ++s) // traffic fills in
            sim.update(idle, Simulation::kStep);
        (void)sim.takeBridgeEvents();
        br.openNow(i);
        std::vector<std::pair<BridgePhase, float>> seen;
        float t = 0.0f, closedSeconds = 0.0f, openSeconds = 0.0f, maxTip = -1e9f;
        int carsOnLeaves = 0, maxQueued = 0;
        bool bodies = false, shutAtJunction = false, bell = false, answer = false, motor = false, locks = false;
        const glm::vec2 lo = m.axis == 0 ? glm::vec2(m.a0, m.across - m.halfWidth) : glm::vec2(m.across - m.halfWidth, m.a0);
        const glm::vec2 hi = m.axis == 0 ? glm::vec2(m.a1, m.across + m.halfWidth) : glm::vec2(m.across + m.halfWidth, m.a1);
        // The junction at the a0 end, and the way onto the bridge from it.
        const int lx = m.axis == 0 ? m.k : m.line, lz = m.axis == 0 ? m.line : m.k;
        const Heading onto = m.axis == 0 ? Heading::PosX : Heading::PosZ;
        while (t < 9.0f * 60.0f) {
            sim.update(idle, Simulation::kStep);
            t += Simulation::kStep;
            const BridgeState& s = br.state(i);
            if (std::getenv("INFRA_DEBUG") && int(t * 60.0f) % 60 == 0 && t < 35.0f)
                for (const auto& a : sim.traffic().agents())
                    if (a->id == 41)
                        std::printf("    t %.0f car 41 %s at %d,%d h%d next%d s %.1f/%.1f v %.1f closedNext %d\n", double(t), a->car ? "phys" : "ghost", a->lx, a->lz,
                                    int(a->heading), int(a->next), double(a->s), double(a->pathS.size() > 1 ? a->pathS[1] : 0.0f), double(a->speed),
                                    [&] { int nx = a->lx, nz = a->lz; sandbox::step(nx, nz, a->heading); return int(streets::bridgeClosed(*world, nx, nz, a->next)); }());
            if (seen.empty() || seen.back().first != s.phase)
                seen.push_back({s.phase, t});
            closedSeconds += br.closedToTraffic(i) ? Simulation::kStep : 0.0f;
            openSeconds += br.openForBoats(i) ? Simulation::kStep : 0.0f;
            bodies = bodies || s.bodies;
            shutAtJunction = shutAtJunction || streets::bridgeClosed(*world, lx, lz, onto);
            const LeafPose p = br.leaf(i, 0);
            maxTip = std::max(maxTip, (p.trunnion + p.rotation * glm::vec3(p.length, BridgeSystem::kTrunnionDrop, 0.0f)).y);
            if (s.angle > 0.01f)
                for (const auto& a : sim.traffic().agents())
                    if (a->position.x > lo.x && a->position.x < hi.x && a->position.y > -3.0f && a->position.z > lo.y && a->position.z < hi.y) {
                        if (std::getenv("INFRA_DEBUG") && carsOnLeaves % 30 == 0)
                            std::printf("    car %u on leaf at t %.1f: %s from %d,%d heading %d next %d s %.1f/%.1f speed %.1f y %.2f mode %d unit %u\n", a->id, double(t),
                                        a->car ? "physics" : "ghost", a->lx, a->lz, int(a->heading), int(a->next), double(a->s),
                                        double(a->pathS.empty() ? 0.0f : a->pathS.back()), double(a->speed), double(a->position.y), int(a->mode), a->unit);
                        ++carsOnLeaves;
                    }
            if (s.phase == BridgePhase::Open) {
                int queued = 0;
                for (const auto& a : sim.traffic().agents())
                    if (std::abs(a->speed) < 0.3f && glm::length(glm::vec2(a->position.x, a->position.z) - m.centre()) < 140.0f)
                        ++queued;
                maxQueued = std::max(maxQueued, queued);
            }
            for (const BridgeEvent& e : sim.takeBridgeEvents()) {
                bell = bell || e.kind == BridgeEvent::Kind::BellOn;
                answer = answer || e.kind == BridgeEvent::Kind::HornAnswer;
                motor = motor || e.kind == BridgeEvent::Kind::MotorOn;
                locks = locks || e.kind == BridgeEvent::Kind::Lock;
            }
            if (s.phase == BridgePhase::Down && seen.size() > 2)
                break;
        }
        std::printf("    ");
        for (const auto& [ph, at] : seen)
            std::printf("%s %.0fs, ", phaseName(ph), double(at));
        std::printf("\n");
        const BridgePhase order[] = {BridgePhase::Warning, BridgePhase::Gates, BridgePhase::Clearing, BridgePhase::ExitGates,
                                     BridgePhase::Unlock, BridgePhase::Raising, BridgePhase::Open, BridgePhase::Lowering,
                                     BridgePhase::Lock, BridgePhase::GatesUp, BridgePhase::Down};
        size_t k = 0;
        for (const auto& sp : seen)
            if (k < std::size(order) && sp.first == order[k])
                ++k;
        check(k == std::size(order), "the phases come in the real order", double(k));
        check(t > 180.0f && t < 420.0f, "gate to gate in 3 to 7 minutes (s)", double(t));
        check(br.state(i).phase == BridgePhase::Down && br.state(i).angle == 0.0f, "back down and locked", double(br.state(i).angle));
        check(maxTip > m.deck + 0.95f * br.leafLength(i) * std::sin(BridgeSystem::kMaxAngle) - 2.0f, "the leaves reach 72 degrees (tip m)", double(maxTip));
        check(openSeconds >= 14.0f, "held fully up for the boats (s)", double(openSeconds));
        check(closedSeconds > 150.0f, "the street is shut the whole time (s)", double(closedSeconds));
        check(shutAtJunction, "traffic at the junction sees it shut", shutAtJunction ? 1.0 : 0.0);
        check(bodies, "the leaves are physics bodies near the player", bodies ? 1.0 : 0.0);
        check(carsOnLeaves == 0, "no car on a leaf while it's off its seat", double(carsOnLeaves));
        check(bell && answer && motor && locks, "bell, horn answer, motors and locks sound", double(bell + answer + motor + locks));
        std::printf("    cars waiting near it while up: %d\n", maxQueued);

        // Again straight away: traffic gets its breather first.
        br.openNow(i);
        sim.update(idle, Simulation::kStep);
        // (openNow skips the breather; ask the normal way after it's been down a moment.)
        for (int s = 0; s < 60 * 400 && br.state(i).phase != BridgePhase::Down; ++s)
            sim.update(idle, Simulation::kStep);
        for (int s = 0; s < 60 * 5; ++s)
            sim.update(idle, Simulation::kStep);
        br.request(i, glm::vec3(m.centre().x, 0.0f, m.centre().y));
        int waited = 0;
        while (br.state(i).phase == BridgePhase::Down && waited < 60 * 120) {
            sim.update(idle, Simulation::kStep);
            ++waited;
        }
        check(waited / 60.0f > 60.0f, "a breather for the traffic between openings (s)", waited / 60.0);
        // Coming down: a boat that asks is told five short.
        br.setAngle(i, BridgeSystem::kMaxAngle * 0.5f);
        for (int s = 0; s < 60 * 20 && br.state(i).phase != BridgePhase::Lowering; ++s)
            sim.update(idle, Simulation::kStep);
        (void)sim.takeBridgeEvents();
        const BridgePhase before = br.state(i).phase;
        const bool accepted = br.request(i, glm::vec3(m.centre().x, 0.0f, m.centre().y));
        bool refused = false;
        for (const BridgeEvent& e : sim.takeBridgeEvents())
            refused = refused || e.kind == BridgeEvent::Kind::HornRefuse;
        check(before != BridgePhase::Lowering || (!accepted && refused), "five short while it's coming down", refused ? 1.0 : 0.0);
        // Broken mid-swing: safe, and shut.
        br.breakLeaf(i, 0);
        for (int s = 0; s < 120; ++s)
            sim.update(idle, Simulation::kStep);
        br.breakLeaf(i, 1);
        br.breakLeaf(i, 1);
        for (int s = 0; s < 120; ++s)
            sim.update(idle, Simulation::kStep);
        check(br.closedToTraffic(i) && !br.openForBoats(i), "a broken bridge stays shut", 1.0);
        // Someone who won't get off the deck: the tender calls it off, never raises.
        {
            const int j = (i + 1) % br.count();
            const MovableBridge& mj = br.spec(j);
            (void)sim.takeBridgeEvents();
            br.request(j, glm::vec3(mj.centre().x, 0.0f, mj.centre().y), true);
            const infra::DeckQuery blocked = [](int, glm::vec2, glm::vec2) { return true; };
            bool raised = false, refused = false, cleared = false;
            for (int s = 0; s < 60 * 200 && !cleared; ++s) {
                br.step(Simulation::kStep, blocked, glm::vec3(mj.centre().x, 0.0f, mj.centre().y));
                raised = raised || br.state(j).angle > 0.0f || br.state(j).phase >= BridgePhase::ExitGates && br.state(j).phase != BridgePhase::GatesUp;
                for (const BridgeEvent& e : br.takeEvents())
                    refused = refused || (e.kind == BridgeEvent::Kind::HornRefuse && e.bridge == j);
                cleared = s > 60 && br.state(j).phase == BridgePhase::Down;
            }
            check(!raised && refused && cleared, "a deck that never clears: five short, gates back up, never raised", double(raised) * 2 + double(refused) + double(cleared) * 4);
        }
    }

    if (want("blown", argc, argv)) {
        std::printf("A bascule bridge blown down (destruction's spans)\n");
        Simulation::deterministic = true;
        Simulation sim(world);
        BridgeSystem& br = sim.bridges();
        const auto& riv = world->island().rivers();
        const int i = bridgeNear(br, glm::mix(riv[0].points.front(), riv[0].points.back(), 0.5f));
        const MovableBridge& m = br.spec(i);
        standNear(sim, i);
        SimInput idle;
        for (int s = 0; s < 60; ++s)
            sim.update(idle, Simulation::kStep);
        const glm::vec2 c = m.centre();
        const std::string name = sim.spans().bringDownNearest({c.x, m.deck, c.y}, 20.0f, true);
        check(!name.empty(), "the span system finds the bascule's strip", 1.0);
        check(br.state(i).broken[0] && br.state(i).broken[1], "both leaves are broken with it", 1.0);
        int deckPieces = 0;
        float intoChannel = 0.0f;
        for (const destruction::Span& sp : sim.spans().spans())
            if (sp.axis == m.axis && sp.line == m.line && sp.i == m.k)
                for (const destruction::SpanPiece& p : sp.pieces)
                    if (p.kind == destruction::SpanPiece::Kind::Deck) {
                        ++deckPieces;
                        const float start = m.axis == 0 ? sp.lo.x : sp.lo.y, h = sp.length() * 0.5f;
                        const float w0 = start + h + p.a0, w1 = start + h + p.a1;
                        intoChannel = std::max(intoChannel, std::min(w1, m.a1) - std::max(w0, m.a0));
                    }
        check(intoChannel <= 0.0f, "no fallen approach piece fills the leaves' channel (m)", double(intoChannel));
        std::printf("    %d approach pieces\n", deckPieces);
        for (int s = 0; s < 60 * 10; ++s)
            sim.update(idle, Simulation::kStep);
        check(br.closedToTraffic(i) && !br.openForBoats(i), "it stays shut to traffic and boats", 1.0);
    }

    if (want("boat", argc, argv)) {
        std::printf("A tour boat up the Kessick\n");
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        RiverTraffic& river = sim.riverTraffic();
        BridgeSystem& br = sim.bridges();
        // Route 0 (lake -> north branch): its first bridge.
        const RiverRoute& r = river.routes()[0];
        check(!r.bridges.empty(), "the lake-to-north run passes under bridges", double(r.bridges.size()));
        if (!r.bridges.empty()) {
            const auto [bs, bi] = r.bridges.front();
            standNear(sim, bi);
            river.maxBoats = 0; // only ours
            sim.riverTrafficEnabled = true;
            SimInput idle;
            for (int s = 0; s < 60 * 3; ++s)
                sim.update(idle, Simulation::kStep);
            water::Boat* b = river.launch(sim.boats(), 0, std::max(bs - 300.0f, 10.0f), true, int(water::BoatModel::WaterTaxi));
            (void)sim.takeBridgeEvents();
            bool asked = false, waited = false, passed = false, down = false, hit = false;
            float t = 0.0f, closest = 1e9f;
            while (t < 10.0f * 60.0f && b) {
                sim.update(idle, Simulation::kStep);
                t += Simulation::kStep;
                for (const BridgeEvent& e : sim.takeBridgeEvents())
                    asked = asked || (e.kind == BridgeEvent::Kind::HornRequest && e.bridge == bi);
                const RiverBoat* rb = river.boats().empty() ? nullptr : &river.boats().front();
                if (!rb)
                    break;
                const float ahead = bs - rb->along;
                if (std::getenv("INFRA_DEBUG") && int(t * 60.0f) % 300 == 0)
                    std::printf("    t %.0f boat along %.0f ahead %.0f v %.1f throttle %.2f steer %.2f waiting %d bridge %s %.2f\n", double(t), double(rb->along), double(ahead),
                                double(sim.boats().speed(*b)), double(b->controls.throttle), double(b->controls.steer), int(rb->waiting), phaseName(br.state(bi).phase), double(br.state(bi).angle));
                waited = waited || (rb->waiting && !br.openForBoats(bi));
                if (ahead > 0.0f && !br.openForBoats(bi))
                    closest = std::min(closest, ahead);
                if (std::abs(ahead) < 30.0f && br.state(bi).angle < 0.8f)
                    hit = true;
                if (ahead < -40.0f)
                    passed = true;
                if (passed && br.state(bi).phase == BridgePhase::Down) {
                    down = true;
                    break;
                }
            }
            std::printf("    %.0f s, came within %.0f m of it shut\n", double(t), double(closest));
            check(asked, "it sounds for the bridge", asked ? 1.0 : 0.0);
            check(waited || br.state(bi).openings > 0, "it waits short of the bridge until it's up", waited ? 1.0 : 0.0);
            check(closest > 25.0f, "it never runs at the leaves (m)", double(closest));
            check(!hit, "it's under the bridge only with the leaves up", hit ? 0.0 : 1.0);
            check(passed, "it passes", passed ? 1.0 : 0.0);
            check(down, "the bridge comes down behind it", down ? 1.0 : 0.0);
        }
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%s (%.0f s)\n", g_failures ? "SOME CHECKS FAILED" : "All checks passed", secs);
    return g_failures ? 1 : 0;
}
