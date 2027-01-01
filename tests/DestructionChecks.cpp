// Headless checks of breakable buildings (destruction/) on the real island.
//
//   * the maths: cutting a box keeps its volume; Voronoi shards fill a piece
//     exactly, the same way every run;
//   * a house and a low walk-up from the city turn into pieces that match
//     their size, held by bonds, standing on anchors, and stand up on their
//     own (no bond near failing) for as long as nobody touches them;
//   * knocking out one wall pier holds (the load finds another way down);
//     knocking out the whole ground floor brings the building down;
//   * the same damage gives the same ruin (deterministic), and a ruin saves
//     and loads as a few hex digits;
//   * in the game: a blast next to a house wakes it and blows a hole in it,
//     a demolished house comes down, its pieces never pass the 200-body
//     budget, everything settles into rubble, the city's baked copy of the
//     building is struck off, and falling masonry hurts people.
//   * gas stations (fuel/): shooting a pump does nothing much; a car taking one
//     out spills fuel; a lit spill is a pool fire with real flame heights and
//     radiant heat; the propane cylinders vent and some rocket; the buried
//     tanks never explode; a bulk propane tank with fire on it BLEVEs only
//     after minutes, never if it's kept cool, and at once with a charge on it;
//     a burnt-out station saves and loads; in the game the fire department
//     comes and foams it out.
//
// Run RedlineDestructionChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "Pedestrians.h"
#include "World.h"
#include "services/Services.h"
#include "city/CityServices.h"
#include "WorldMeshes.h"
#include "destruction/BuildingFire.h"
#include "destruction/Convex.h"
#include "destruction/DestructionSystem.h"
#include "destruction/Blast.h"
#include "destruction/DestructionView.h"
#include "destruction/Structure.h"
#include "fuel/Forecourt.h"
#include "fuel/FuelSystem.h"
#include "nuclear/Reactor.h"
#include "construction/Construction.h"
#include "construction/ConstructionView.h"
#include "destruction/HeroBake.h"
#include "destruction/HeroModels.h"
#include "destruction/HeroSystem.h"
#include "destruction/HeroView.h"
#include "destruction/PropKnocks.h"
#include "destruction/Spans.h"
#include "destruction/Skyscrapers.h"
#include "destruction/Craters.h"
#include "destruction/Facades.h"
#include "destruction/TowerFire.h"
#include "Grass.h"
#include "GroundMeshes.h"
#include "Streets.h"
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include "StreetProps.h"
#include <redline/physics/PhysicsWorld.h>

#include <redline/Textures.h>
#include <filesystem>
#include <thread>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::destruction;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct Found {
    int bx = -1, bz = -1, lot = -1;
    Lot l{};
    BlockPlan plan;
};

// The first breakable lot of the kind wanted, searching out from the middle of Shy Town.
Found findLot(const World& w, bool house)
{
    Found f;
    const int n = w.blocksPerSide();
    for (int r = 0; r < n; ++r)
        for (int bz = n / 2 - r; bz <= n / 2 + r; ++bz)
            for (int bx = n / 2 - r; bx <= n / 2 + r; ++bx) {
                if (std::max(std::abs(bx - n / 2), std::abs(bz - n / 2)) != r || bx < 0 || bz < 0 || bx >= n || bz >= n)
                    continue;
                if (w.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                const BlockPlan plan = w.planBlock(bx, bz);
                for (size_t i = 0; i < plan.lots.size(); ++i)
                    if (plan.lots[i].house == house && breakableBuilding(plan, plan.lots[i], 0.0f, nullptr)) {
                        f.bx = bx;
                        f.bz = bz;
                        f.lot = int(i);
                        f.l = plan.lots[i];
                        f.plan = plan;
                        return f;
                    }
            }
    return f;
}

float maxStress(const Structure& s)
{
    float m = 0.0f;
    for (const Bond& b : s.bonds())
        if (!b.broken)
            m = std::max(m, b.stress);
    return m;
}

void run(Structure& s, float seconds)
{
    for (int i = 0; i < int(seconds * 60.0f); ++i)
        s.step(1.0f / 60.0f);
}

// Every ground-floor wall/column/partition chunk.
std::vector<int> groundFloor(const Structure& s, float height, const char* onlyRole = nullptr)
{
    std::vector<int> out;
    for (size_t i = 0; i < s.chunks().size(); ++i) {
        const Chunk& c = s.chunks()[i];
        const std::string& role = s.spec().elements[size_t(c.element)].role;
        if (c.centroid.y > s.spec().baseY + height)
            continue;
        if (onlyRole ? role == onlyRole : (role == "wall" || role == "column" || role == "partition" || role == "chimney"))
            out.push_back(int(i));
    }
    return out;
}

void structureChecks(const char* name, const StructureSpec& spec, float groundHeight)
{
    std::printf("%s:\n", name);
    const auto t0 = std::chrono::steady_clock::now();
    Structure s(spec);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    size_t anchors = 0;
    float volume = 0.0f, specVolume = 0.0f;
    for (const Chunk& c : s.chunks()) {
        anchors += c.anchor ? 1 : 0;
        volume += c.volume;
    }
    for (const Element& e : spec.elements)
        specVolume += e.shape.volume();
    float tonnes = 0.0f;
    for (const Chunk& c : s.chunks())
        tonnes += c.mass / 1000.0f;
    std::printf("    %zu pieces -> %zu chunks, %zu bonds, %zu anchors, %.0f t, fractured in %.1f ms\n", spec.elements.size(),
                s.chunks().size(), s.bonds().size(), anchors, tonnes, ms);
    check(s.chunks().size() >= 40 && s.chunks().size() <= 2500, "a sensible number of chunks", double(s.chunks().size()));
    check(std::abs(volume - specVolume) < specVolume * 0.01f, "the chunks fill the pieces exactly", volume / specVolume);
    check(s.bonds().size() > s.chunks().size(), "chunks are bonded to their neighbours", double(s.bonds().size()));
    check(anchors >= 8, "it stands on the ground", double(anchors));
    check(s.attachedCount() == s.chunks().size(), "untouched, every chunk is connected to the ground", double(s.attachedCount()));
    check(maxStress(s) < 0.75f, "untouched, no bond is near failing", maxStress(s));
    if (std::getenv("REDLINE_DESTRUCTION_DEBUG")) {
        std::vector<int> order(s.bonds().size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = int(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return s.bonds()[size_t(a)].stress > s.bonds()[size_t(b)].stress; });
        for (size_t k = 0; k < 8 && k < order.size(); ++k) {
            const Bond& b = s.bonds()[size_t(order[k])];
            const Chunk& ca = s.chunks()[size_t(b.a)];
            const Chunk& cb = s.chunks()[size_t(b.b)];
            std::printf("    stress %.2f  %s(y %.1f) -> %s(y %.1f)  n (%.2f %.2f %.2f) area %.3f\n", b.stress,
                        spec.elements[size_t(ca.element)].role.c_str(), ca.centroid.y, spec.elements[size_t(cb.element)].role.c_str(),
                        cb.centroid.y, b.normal.x, b.normal.y, b.normal.z, b.area);
        }
    }
    run(s, 5.0f);
    check(s.standingFraction() > 0.999f, "left alone for 5 s, it stays up", s.standingFraction());

    {
        Structure one(spec);
        const auto walls = groundFloor(one, groundHeight * 0.6f, "wall");
        if (!walls.empty())
            one.smash(walls[walls.size() / 2]);
        one.settle();
        run(one, 4.0f);
        check(one.standingFraction() > 0.93f, "one wall chunk knocked out: the rest holds", one.standingFraction());
    }
    {
        Structure gone(spec);
        for (int i : groundFloor(gone, groundHeight))
            gone.smash(i);
        gone.settle();
        run(gone, 6.0f);
        const auto ev = gone.takeEvents();
        check(gone.collapsed(), "the whole ground floor knocked out: it comes down", gone.standingFraction());
        check(!ev.islands.empty(), "what came down fell as pieces (islands)", double(ev.islands.size()));

        Structure again(spec);
        for (int i : groundFloor(again, groundHeight))
            again.smash(i);
        again.settle();
        run(again, 6.0f);
        check(again.saveState() == gone.saveState(), "the same damage gives the same ruin", 1.0);

        Structure loaded(spec);
        const bool ok = loaded.loadState(gone.saveState());
        check(ok && loaded.attachedCount() == gone.attachedCount(), "a ruin saves and loads", double(gone.saveState().size()));
        check(loaded.takeEvents().islands.empty(), "loading a ruin drops nothing new", 0.0);
    }
    {
        // Half the ground floor (the walls nearest one corner): part of it, not all, comes down.
        Structure half(spec);
        const glm::vec3 corner{spec.lo.x, spec.baseY, spec.lo.y};
        auto walls = groundFloor(half, groundHeight);
        std::sort(walls.begin(), walls.end(), [&](int a, int b) {
            return glm::length(half.chunks()[size_t(a)].centroid - corner) < glm::length(half.chunks()[size_t(b)].centroid - corner);
        });
        // Two thirds by weight (small pieces round the windows don't count for much).
        float total = 0.0f, gone = 0.0f;
        for (int w : walls)
            total += half.chunks()[size_t(w)].mass;
        for (size_t k = 0; k < walls.size() && gone < total * 2.0f / 3.0f; ++k) {
            gone += half.chunks()[size_t(walls[k])].mass;
            half.smash(walls[k]);
        }
        half.settle();
        run(half, 12.0f); // it creaks and goes by stages, not all at once
        std::printf("    two thirds of the ground floor out from one corner: %.0f%% still standing\n", half.standingFraction() * 100.0f);
        check(half.standingFraction() < 0.9f, "losing most of a ground floor brings part of it down", half.standingFraction());
    }
}

} // namespace


// Burns a building room by room (BuildingFire on a bare Structure). Returns the
// seconds it took; `until` stops early.
template <class F>
float burn(Structure& s, BuildingFire& fire, float seconds, std::vector<FireEvent>* events, F until)
{
    const float dt = 0.25f;
    float t = 0.0f;
    for (; t < seconds; t += dt) {
        fire.step(dt, s);
        s.step(dt);
        s.takeEvents();
        for (const FireEvent& e : fire.takeEvents())
            if (events)
                events->push_back(e);
        if (until())
            break;
    }
    return t;
}

float standingOf(const Structure& s, const char* role)
{
    float total = 0.0f, standing = 0.0f;
    for (const Chunk& c : s.chunks())
        if (s.spec().elements[size_t(c.element)].role == role) {
            total += c.mass;
            standing += c.attached ? c.mass : 0.0f;
        }
    return total > 0.0f ? standing / total : 1.0f;
}

void fireChecks(const char* name, StructureSpec spec)
{
    std::printf("%s on fire:\n", name);
    {
        Structure s(spec);
        BuildingFire fire(s);
        const auto& rooms = fire.rooms();
        int withWindows = 0, withCeiling = 0;
        for (const FireRoom& r : rooms) {
            withWindows += r.openings.empty() ? 0 : 1;
            withCeiling += r.ceiling.empty() ? 0 : 1;
        }
        std::printf("    %zu rooms (%d with windows, %d with a ceiling), %zu openings, %s joists\n", rooms.size(), withWindows, withCeiling,
                    spec.openings.size(), spec.engineered ? "engineered" : "sawn");
        if (std::getenv("FIRE_DBG")) {
            for (const FireRoom& r : rooms)
                std::printf("      room y %.2f-%.2f x %.1f-%.1f z %.1f-%.1f win %zu walls %zu ceil %zu\n", r.lo.y, r.hi.y, r.lo.x, r.hi.x, r.lo.z, r.hi.z,
                            r.openings.size(), r.walls.size(), r.ceiling.size());
            for (const auto& o : spec.openings)
                std::printf("      open %.1f %.2f %.1f\n", o.centre.x, o.centre.y, o.centre.z);
        }
        check(rooms.size() >= (spec.house ? 3u : 8u), "it has rooms", double(rooms.size()));
        check(withWindows >= int(rooms.size()) - 1, "the rooms have windows (the attic may not)", withWindows);
        check(withCeiling >= int(rooms.size()) - 1, "and something over them that can burn through", withCeiling);
    }
    // A modern room: smoke alarm, then flashover in about 3-5 minutes (UL).
    int first = -1;
    {
        Structure s(spec);
        BuildingFire fire(s);
        for (size_t i = 0; i < fire.rooms().size(); ++i)
            if (fire.rooms()[i].floor == 0 && fire.rooms()[i].growTime < 400.0f) {
                first = int(i);
                break;
            }
        check(first >= 0, "a ground-floor room with today's furniture", first);
        if (first < 0)
            return;
        fire.igniteRoom(first, false);
        std::vector<FireEvent> ev;
        const float flashover = burn(s, fire, 900.0f, &ev, [&] { return fire.rooms()[size_t(first)].stage == FireStage::FullyDeveloped; });
        bool alarm = false;
        for (const FireEvent& e : ev)
            alarm = alarm || (e.kind == FireEvent::Kind::SmokeAlarm && e.room == first);
        std::printf("    flashover %.0f s after it caught\n", flashover);
        check(alarm, "the smoke alarm goes off first", 1.0);
        check(flashover > 180.0f && flashover < 360.0f, "flashover in 3-6 minutes (synthetic furniture)", flashover);
        check(fire.alarm() >= 2, "a working fire: still and box", fire.alarm());

        // Nobody comes: it spreads, the floors burn through, it burns out.
        float t = flashover;
        int spreadAt = -1;
        float firstFall = -1.0f;
        const float slabBefore = standingOf(s, spec.house ? "slab" : "slab");
        while (t < 5400.0f) {
            t += burn(s, fire, 30.0f, &ev, [] { return false; });
            if (spreadAt < 0 && fire.roomsAlight() >= 2)
                spreadAt = int(t);
            if (firstFall < 0.0f && standingOf(s, "slab") < slabBefore - 0.02f)
                firstFall = t - flashover;
            if (!fire.burning())
                break;
        }
        std::printf("    spread to a 2nd room at %d s; first floor gave way %.0f s after flashover; out after %.0f min; "
                    "standing %.2f (walls %.2f, floors %.2f)\n",
                    spreadAt, firstFall, t / 60.0f, s.standingFraction(), standingOf(s, "wall"), standingOf(s, "slab"));
        check(spreadAt > 0 && spreadAt < flashover + 400.0f, "it spreads to the next room within minutes", spreadAt);
        if (spec.house && spec.engineered)
            check(firstFall > 120.0f && firstFall < 900.0f, "engineered floor over it gives way ~6 min after flashover", firstFall);
        else
            check(firstFall > 400.0f && firstFall < 2400.0f, "sawn-joist floor lasts ~15-25 min", firstFall);
        check(!fire.burning(), "left alone, it burns itself out", t);
        bool wood = false;
        for (const Element& e : spec.elements)
            wood = wood || (e.role == "wall" && e.mat == StructMat::WoodFrame);
        if (wood)
            check(s.standingFraction() < 0.35f, "a wood-frame house left to burn comes down", s.standingFraction());
        else
            check(standingOf(s, "wall") > 0.5f && standingOf(s, "slab") < 0.6f, "a brick walk-up: floors in, the shell stands",
                  standingOf(s, "wall"));
        float black = 0.0f;
        int n = 0;
        for (const Chunk& c : s.chunks())
            if (c.attached) {
                black += c.charred;
                ++n;
            }
        check(n == 0 || black / float(n) > 0.4f, "what's left is blackened", n ? black / float(n) : 0.0);

        // Saved and loaded: still a burnt-out shell.
        const std::string saved = fire.save();
        const std::string ruin = s.saveState();
        Structure again(spec);
        again.loadState(ruin);
        BuildingFire fire2(again);
        check(fire2.load(saved, again), "the burnt rooms load back", 1.0);
        float black2 = 0.0f;
        for (const Chunk& c : again.chunks())
            if (c.attached)
                black2 += c.charred;
        check(n == 0 || std::abs(black2 - black) < 0.05f * float(n) + 0.5f, "as black as before", black2);
        check(!fire2.burning(), "and not burning again", 1.0);
    }
    // Petrol: flashover in about a minute.
    {
        Structure s(spec);
        BuildingFire fire(s);
        fire.igniteRoom(first, true);
        const float flashover = burn(s, fire, 600.0f, nullptr, [&] { return fire.rooms()[size_t(first)].stage == FireStage::FullyDeveloped; });
        check(flashover < 100.0f, "with an accelerant: flashover in about a minute", flashover);
    }
    // Firefighters: three hose lines through the windows knock it down.
    {
        Structure s(spec);
        BuildingFire fire(s);
        fire.igniteRoom(first, false);
        burn(s, fire, 900.0f, nullptr, [&] { return fire.rooms()[size_t(first)].stage == FireStage::FullyDeveloped; });
        glm::vec3 at;
        float t = 0.0f;
        while (fire.burning() && t < 600.0f) {
            if (fire.hottest(at))
                for (int k = 0; k < 3; ++k)
                    fire.hose(at, 0.25f);
            t += burn(s, fire, 0.25f, nullptr, [] { return false; }) + 0.25f;
        }
        std::printf("    three hose lines: out %.0f s after flashover, standing %.3f\n", t, s.standingFraction());
        check(!fire.burning() && t < 240.0f, "hoses put it out in a few minutes", t);
        check(s.standingFraction() > 0.95f, "caught early, the building stands", s.standingFraction());
    }
}

// ---- Kaskaw Point Unit 0 (nuclear/) -----------------------------------------------
// Timings from Fukushima Daiichi Unit 1 (station blackout at 15:37 on 11 March
// 2011, core uncovered ~3 h later, fuel damage ~4 h, the reactor building's
// hydrogen explosion the next afternoon: Unit 0 is smaller and goes faster)
// and the NRC's emergency classifications.
void reactorChecks(const std::shared_ptr<const World>& world)
{
    const World& w = *world;
    using namespace sandbox::nuclear;
    std::printf("\nKaskaw Point Unit 0\n");
    const glm::vec3 wind(5.0f, 0.0f, 0.0f); // 5 m/s toward +X
    Reactor r(w);
    r.timeScale = 1.0f;
    check(r.plant().valid, "the plant is in the world", 1.0);
    const glm::vec3 u0 = r.unit0Position();
    const glm::vec3 down1k = u0 + glm::vec3(1000.0f, 1.5f, 0.0f), up3k = u0 + glm::vec3(-3000.0f, 1.5f, 0.0f);
    for (int i = 0; i < 600; ++i)
        r.step(1.0f, wind);
    check(r.phase() == Phase::Sealed && r.ecl() == Ecl::None, "sealed, nothing happens", double(r.phase()));
    check(r.doseRate(down1k) < 2.0f * Reactor::kBackground, "sealed: only background radiation", r.doseRate(down1k));

    r.unseal();
    float loop = -1.0f, sbo = -1.0f, uncovered = -1.0f, damage = -1.0f, boom = -1.0f;
    float at[5] = {-1.0f, -1.0f, -1.0f, -1.0f, -1.0f};
    int sirens = 0, alerts = 0;
    size_t longestAlert = 0;
    float peakDown = 0.0f, upAtPeak = 0.0f;
    for (int i = 0; i < 9 * 3600; ++i) {
        r.step(1.0f, wind);
        const float t = r.sinceStart();
        for (const ReactorEvent& e : r.takeEvents()) {
            using K = ReactorEvent::Kind;
            switch (e.kind) {
            case K::Scram: loop = float(i); break;
            case K::DieselsFailed: sbo = t; break;
            case K::CoreUncovered: uncovered = t; break;
            case K::CoreDamage: damage = t; break;
            case K::HydrogenExplosion: boom = t; break;
            case K::Sirens: ++sirens; break;
            case K::PhoneAlert: ++alerts; longestAlert = std::max(longestAlert, e.text.size()); break;
            case K::Classification: if (e.value >= 1 && e.value <= 4) at[e.value] = t; break;
            default: break;
            }
        }
        const float d = r.doseRate(down1k);
        if (d > peakDown) {
            peakDown = d;
            upAtPeak = r.doseRate(up3k);
        }
    }
    std::printf("    offsite power lost %.0f s after waking; blackout %.0f s, uncovered %.1f h, fuel damage %.1f h, explosion %.1f h\n", loop,
                sbo, uncovered / 3600.0f, damage / 3600.0f, boom / 3600.0f);
    std::printf("    UE %.0f s, Alert %.0f s, SAE %.0f s, GE %.1f h; peak 1 km downwind %.2f mSv/h (3 km upwind %.4f mSv/h)\n", at[1], at[2], at[3],
                at[4] / 3600.0f, peakDown * 1e3f, upAtPeak * 1e3f);
    check(loop > 60.0f && loop < 300.0f, "awake, the grid drops it within minutes", loop);
    check(at[1] >= 0.0f && at[1] < 60.0f, "Unusual Event as soon as offsite power is lost", at[1]);
    check(sbo > 300.0f && sbo < 3600.0f, "the diesels run a while, then fail: station blackout", sbo);
    check(at[2] >= sbo && at[2] < sbo + 60.0f, "Alert at the station blackout", at[2]);
    check(at[3] > sbo + 600.0f && at[3] < sbo + 1200.0f, "Site Area Emergency ~15 min without cooling", at[3] - sbo);
    check(uncovered > 1.5f * 3600.0f && uncovered < 4.5f * 3600.0f, "the core is uncovered after 1.5-4.5 h", uncovered / 3600.0f);
    check(damage > uncovered && damage < uncovered + 2.0f * 3600.0f, "fuel damage within 2 h of uncovery", (damage - uncovered) / 3600.0f);
    check(at[4] >= damage && at[4] < damage + 60.0f, "General Emergency with the fuel damage", at[4] - damage);
    check(boom > damage && boom < damage + 4.0f * 3600.0f, "the hydrogen blows the building open", (boom - damage) / 3600.0f);
    check(r.buildingBlown(), "the building stays blown", 1.0);
    check(sirens == 2, "sirens at the Site Area and the General Emergency", sirens);
    check(alerts >= 2 && longestAlert <= 90, "phone alerts fit the 90-character limit", double(longestAlert));
    check(peakDown > 1.0e-3f && peakDown < 0.2f, "1 km downwind: 1-200 mSv/h at worst", peakDown);
    check(upAtPeak < peakDown * 0.01f, "upwind it's a small fraction of that", upAtPeak / std::max(peakDown, 1e-12f));
    check(r.groundActivity({u0.x + 1500.0f, u0.z}) > 100.0f * std::max(1.0f, r.groundActivity({u0.x - 1500.0f, u0.z})),
          "fallout lands downwind", r.groundActivity({u0.x + 1500.0f, u0.z}));
    check(r.inEvacuationZone({u0.x + 2000.0f, u0.z + 1000.0f}) && r.inEvacuationZone({u0.x + 6000.0f, u0.z}) &&
              !r.inEvacuationZone({u0.x - 6000.0f, u0.z}) && !r.inEvacuationZone({u0.x + 9000.0f, u0.z}),
          "evacuate: 2-mile ring + 5 miles downwind", 1.0);

    // Save and load.
    std::stringstream saved;
    r.save(saved);
    Reactor back(w);
    std::string line;
    int lines = 0;
    while (std::getline(saved, line))
        lines += back.loadLine(line) ? 1 : 0;
    check(lines >= 1 && back.phase() == r.phase() && back.ecl() == r.ecl() && back.buildingBlown(), "the meltdown saves and loads", lines);
    const float a = r.doseRate(down1k), b = back.doseRate(down1k);
    check(std::abs(a - b) <= 0.02f * a + 1e-9f, "the same radiation after loading", b / std::max(a, 1e-12f));
    back.clear();
    check(back.phase() == Phase::Sealed && back.doseRate(down1k) < 2.0f * Reactor::kBackground, "clear() puts it back as it was", 1.0);

    // Water back in before the fuel fails: no damage, no explosion.
    Reactor saved1(w);
    saved1.timeScale = 1.0f;
    saved1.startAccident();
    bool injected = false, melted = false;
    for (int i = 0; i < 9 * 3600; ++i) {
        saved1.step(1.0f, wind);
        if (!injected && saved1.waterAboveCore() < 2.0f && saved1.phase() == Phase::StationBlackout) {
            saved1.inject(1);
            injected = saved1.injecting();
        }
        for (const ReactorEvent& e : saved1.takeEvents())
            melted |= e.kind == ReactorEvent::Kind::CoreDamage || e.kind == ReactorEvent::Kind::HydrogenExplosion;
    }
    check(injected, "the emergency cooling valve can be opened in the blackout", 1.0);
    check(!melted && saved1.coreDamage() < 0.01f, "water in time: no fuel damage", saved1.coreDamage());
    check(saved1.phase() == Phase::Stabilised, "and it's stabilised", double(saved1.phase()));

    // Skipping ahead (dev menu / --meltdown-skip) lands where stepping does.
    Reactor skip(w);
    skip.startAccident();
    skip.advance(2.0f * 3600.0f);
    check(skip.phase() == Phase::StationBlackout || skip.phase() == Phase::CoreUncovering, "skipping 2 h: in the blackout", double(skip.phase()));
    // In the game: the valve by Unit 0's annex door, and the fire department.
    {
        const PlantLayout& pl = r.plant();
        const glm::vec2 door{pl.unit0Annex.x, pl.unit0Annex.y + pl.unit0AnnexHalf.y + 0.8f};
        SimInput idle;
        Simulation g(world);
        g.dropPlayerAt(door.x, door.y, 0.0f);
        for (int i = 0; i < 20; ++i)
            g.update(idle, Simulation::kStep);
        g.reactor().timeScale = 60.0f;
        g.reactor().startAccident();
        std::string prompt;
        for (int i = 0; i < 60 * 60 && !g.reactor().injecting(); ++i) {
            SimInput in;
            if (prompt.empty())
                prompt = g.reactorPrompt();
            in.reactorValve = !prompt.empty();
            g.update(in, Simulation::kStep);
        }
        check(!prompt.empty(), "at the annex door in the blackout: the valve prompt", double(prompt.size()));
        check(g.reactor().injecting(), "E opens it: water goes back in", 1.0);
        check(g.radiationRate() >= Reactor::kBackground * 0.5f, "the dosimeter reads at least background", g.radiationRate());
        bool told = false;
        for (const std::string& m : g.takeMessages())
            told |= m.find("Kaskaw Point") != std::string::npos || m.find("Unit 0") != std::string::npos;
        check(told, "the player is told what's happening", 1.0);

        // Nobody at the valve: the Site Area Emergency brings the fire department,
        // who pump lake water in (Fukushima's fire engines, 12 March 2011).
        Simulation f(world);
        f.dropPlayerAt(pl.gate.x, pl.gate.y + 60.0f, 0.0f); // outside the main gate
        for (int i = 0; i < 20; ++i)
            f.update(idle, Simulation::kStep);
        f.reactor().startAccident();
        float sae = -1.0f, onScene = -1.0f, inject = -1.0f;
        for (int i = 0; i < 60 * 60 * 40 && inject < 0.0f; ++i) {
            f.update(idle, Simulation::kStep);
            const float t = float(i) * Simulation::kStep;
            if (sae < 0.0f && int(f.reactor().ecl()) >= int(Ecl::SiteAreaEmergency))
                sae = t;
            for (const auto& u : f.services().units())
                if (u->kind == UnitKind::FireEngine && u->phase == ServiceUnit::Phase::OnScene && onScene < 0.0f && sae >= 0.0f)
                    onScene = t;
            if (f.reactor().injecting())
                inject = t;
        }
        std::printf("    fire department: Site Area Emergency at %.0f s, engine on scene %.0f s, pumping %.0f s (reactor %.1f h, %s)\n", sae,
                    onScene, inject, f.reactor().sinceStart() / 3600.0f, phaseName(f.reactor().phase()));
        check(sae > 0.0f, "the Site Area Emergency is declared", sae);
        check(onScene > sae, "a fire engine gets to Unit 0", onScene);
        check(inject > 0.0f && f.reactor().injecting(), "the firefighters get water into it", inject);
        const float hours = f.reactor().sinceStart() / 3600.0f;
        check(hours > 2.5f && hours < 4.5f, "but it takes them hours (a race with the core)", hours);
    }
}

// ---- Construction: wrecks rebuilt over in-game days (construction/) ------------
void constructionChecks(const std::shared_ptr<const World>& world, const Found& house)
{
    using namespace sandbox::construction;
    std::printf("\nConstruction\n");
    const World& w = *world;
    const float kerb = w.settings().kerbHeight;
    using CS = ConstructionSystem;
    check(std::abs(CS::workingHoursBetween(8.0, 10.0) - 2.0f) < 1e-4f, "8 to 10 AM: two working hours", CS::workingHoursBetween(8.0, 10.0));
    check(std::abs(CS::workingHoursBetween(16.0, 32.0) - 2.0f) < 1e-4f, "4 PM to 8 AM next day: two (the night doesn't count)",
          CS::workingHoursBetween(16.0, 32.0));
    check(std::abs(CS::workingHoursBetween(0.0, 72.0) - 30.0f) < 1e-3f, "three whole days: 30", CS::workingHoursBetween(0.0, 72.0));

    const glm::vec2 lo(house.l.x0, house.l.z0), hi(house.l.x1, house.l.z1);
    // A two-storey house from its ruin, worked through on the clock alone.
    {
        CS cs(w);
        cs.cityWork = false;
        const uint32_t id = cs.addBuilding(house.l.seed, lo, hi, kerb, kerb + 6.5f, 2, true, false);
        check(id != 0 && cs.sites().size() == 1 && cs.sites()[0].stage == Stage::Debris, "a destroyed house becomes a site: debris first", 1.0);
        check(cs.addBuilding(house.l.seed, lo, hi, kerb, kerb + 6.5f, 2, true, false) == id && cs.sites().size() == 1, "only one site per lot",
              double(cs.sites().size()));
        std::vector<Stage> seen; // (the first event is the site opening at Debris)
        double clock = 8.0, doneAt = -1.0;
        cs.step(clock);
        double nightCheck = -1.0;
        float beforeNight = 0.0f;
        while (clock < 24.0 * 40.0 && doneAt < 0.0) {
            clock += 0.25;
            if (nightCheck < 0.0 && std::fmod(clock, 24.0) == 18.0 && !cs.sites().empty()) {
                nightCheck = clock, beforeNight = cs.sites()[0].hours + float(cs.sites()[0].stage) * 1000.0f;
            }
            cs.step(clock);
            for (const ConstructionEvent& e : cs.takeEvents())
                if (e.site == id) {
                    seen.push_back(e.stage);
                    if (e.stage == Stage::Done)
                        doneAt = clock;
                }
            if (nightCheck > 0.0 && clock == nightCheck + 12.0 && !cs.sites().empty()) { // 6 AM next morning
                const float now = cs.sites()[0].hours + float(cs.sites()[0].stage) * 1000.0f;
                check(now == beforeNight, "no work done overnight", double(now - beforeNight));
                nightCheck = 1e9;
            }
        }
        bool ordered = seen.size() == 8;
        for (size_t i = 0; ordered && i < seen.size(); ++i)
            ordered = seen[i] == Stage(i);
        std::string order;
        for (Stage st : seen)
            order += std::string(stageName(st)) + " ";
        std::printf("    house rebuild: %s; open again on day %d at %02d:00\n", order.c_str(), int(doneAt / 24.0) + 1, int(std::fmod(doneAt, 24.0)));
        check(ordered, "every stage, in order: debris, cleared, fenced, foundation, frame, enclosed, finishing, done", double(seen.size()));
        const double days = (doneAt - 8.0) / 24.0;
        check(days > 8.0 && days < 20.0, "a house takes about two working weeks of game time", days);
        check(cs.sites().empty(), "a finished site is gone", double(cs.sites().size()));
    }
    // Damaged but standing: the short way, scaffolding.
    {
        CS cs(w);
        cs.cityWork = false;
        cs.addBuilding(house.l.seed, lo, hi, kerb, kerb + 6.5f, 2, true, true);
        std::vector<Stage> seen;
        for (double clock = 8.0; clock < 24.0 * 20.0 && !cs.sites().empty(); clock += 0.5) {
            cs.step(clock);
            for (const ConstructionEvent& e : cs.takeEvents())
                seen.push_back(e.stage);
        }
        check(seen.size() == 4 && seen[0] == Stage::Fenced && seen[1] == Stage::Enclosed && seen[2] == Stage::Finishing && seen[3] == Stage::Done,
              "a repair: fenced, scaffolding, finishing, done", double(seen.size()));
    }
    // Waiting on city services' crews.
    {
        CS cs(w);
        cs.cityWork = false;
        cs.selfServe = false;
        const uint32_t id = cs.addBuilding(house.l.seed, lo, hi, kerb, kerb + 6.5f, 2, true, false);
        cs.step(8.0);
        cs.step(16.0);
        check(cs.sites()[0].stage == Stage::Debris && cs.sites()[0].hours == 0.0f, "no crews, no progress", cs.sites()[0].hours);
        const uint8_t needs = cs.sites()[0].needs;
        check((needs & Haul) && (needs & Dig), "clearing debris wants dump trucks and an excavator", double(needs));
        for (Need n : {Haul, Dig, Pour, Lift, Crew})
            cs.markWorkDone(id, n);
        cs.step(24.0 + 12.0);
        check(cs.sites()[0].stage > Stage::Debris || cs.sites()[0].hours > 0.0f, "crews there: work goes on", cs.sites()[0].hours);
        // Saved and loaded mid-job.
        std::ostringstream os;
        cs.save(os);
        CS back(w);
        std::istringstream in(os.str());
        std::string line;
        while (std::getline(in, line))
            back.loadLine(line);
        check(back.sites().size() == 1 && back.sites()[0].stage == cs.sites()[0].stage && std::abs(back.sites()[0].hours - cs.sites()[0].hours) < 0.01f,
              "a site saves and loads with its stage and hours", back.sites().empty() ? -1.0 : double(back.sites()[0].hours));
        std::printf("    save line: %s", os.str().c_str());
    }
    // The city's own work.
    {
        CS cs(w);
        const glm::vec3 around(house.l.x0, kerb, house.l.z0);
        cs.keepCityBusy(around, 8.0);
        int reno = 0, fresh = 0, bridge = 0;
        bool far = true;
        for (const Site& s : cs.sites()) {
            reno += s.kind == SiteKind::Renovation;
            fresh += s.kind == SiteKind::NewBuild;
            bridge += s.kind == SiteKind::Bridge;
            const float d = glm::distance(s.centre, glm::vec2(around.x, around.z));
            far = far && (s.kind == SiteKind::Bridge || (d > 250.0f && d < 1700.0f));
        }
        std::printf("    the city's own: %d renovations, %d new buildings, %d bridge repairs\n", reno, fresh, bridge);
        check(reno >= 2, "renovations going on around town", reno);
        check(fresh >= 1, "a new building going up", fresh);
        check(far, "started out of sight, not on top of the player", 1.0);
        int stages = 0;
        bool drawable = true;
        for (const Site& s : cs.sites()) {
            Site t = s;
            for (int st = int(Stage::Fenced); st <= int(Stage::Finishing); ++st) {
                t.stage = Stage(st);
                const redline::MeshData m = ConstructionView::siteMesh(t, w);
                drawable = drawable && !m.indices.empty();
                ++stages;
            }
        }
        check(drawable, "every kind of site draws at every stage", stages);
    }

    // In the game: blow the house down, wait for the dust, and rebuild it.
    {
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.construction().cityWork = false;
        SimInput idle;
        const glm::vec2 mid = (lo + hi) * 0.5f;
        sim.dropPlayerAt(mid.x, house.l.z0 - 9.0f, 0.0f);
        for (int i = 0; i < 30; ++i)
            sim.update(idle, Simulation::kStep);
        DestructionSystem& d = sim.destruction();
        d.demolishNear({mid.x, kerb, mid.y}, 4.0f, 1.0f);
        float siteAt = -1.0f;
        for (int i = 0; i < 60 * 90 && siteAt < 0.0f; ++i) {
            sim.update(idle, Simulation::kStep);
            if (sim.construction().siteFor(house.l.seed, false))
                siteAt = float(i) * Simulation::kStep;
        }
        std::printf("    the house came down; its site opened %.0f s later\n", siteAt);
        check(siteAt > 30.0f, "once the dust settles the wreck becomes a site", siteAt);
        const Site* s = sim.construction().siteFor(house.l.seed, false);
        check(s && s->kind == SiteKind::Rebuild && s->stage == Stage::Debris, "a rebuild, starting with the debris", s ? int(s->stage) : -1);
        sim.takeChunkRebuilds();
        // Debris hauled away.
        sim.finishNearestConstructionStage(40.0f);
        check(d.structures().empty() && d.pieces().empty(), "cleared: the ruin and its rubble are gone", double(d.structures().size()));
        check(lotRemoved(house.l.seed), "cleared: a bare lot", 1.0);
        check(!sim.takeChunkRebuilds().empty(), "the chunks are rebuilt without it", 1.0);
        // A load mid-job puts the bare lot back.
        std::ostringstream os;
        sim.construction().save(os);
        for (int k = 0; k < 4; ++k)
            sim.finishNearestConstructionStage(40.0f); // fenced, foundation, frame, enclosed
        s = sim.construction().siteFor(house.l.seed, false);
        check(s && s->stage == Stage::Enclosed && lotRemoved(house.l.seed), "framed and closed in: still not the old building", s ? int(s->stage) : -1);
        sim.finishNearestConstructionStage(40.0f); // finishing
        check(!lotRemoved(house.l.seed), "finishing: the house stands again (scaffolding on it)", 1.0);
        check(d.structures().empty(), "and it's the plain building again, not a woken one", double(d.structures().size()));
        sim.finishNearestConstructionStage(40.0f); // done
        check(!sim.construction().siteFor(house.l.seed, false), "done: the site is gone, the house open", 1.0);
        check(d.wakeNear({mid.x, kerb, mid.y}, 4.0f) >= 0, "and it can be broken again", double(d.structures().size()));
        {
            Simulation loaded(world);
            loaded.construction().cityWork = false;
            std::istringstream in(os.str());
            std::string line;
            while (std::getline(in, line))
                loaded.construction().loadLine(line);
            setLotRemoved(house.l.seed, false); // as a fresh start would have it
            loaded.applyConstructionLots();
            check(lotRemoved(house.l.seed), "loaded mid-rebuild: the lot is bare again", 1.0);
            setLotRemoved(house.l.seed, false);
        }
    }

    // A wrecked gas station: rebuilt from the slab up, then open as new.
    {
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        sim.construction().cityWork = false;
        const FuelSite& fs = w.fuelSites()[0];
        sim.dropPlayerAt(fs.centre.x, fs.centre.y + fs.half.y + 12.0f, 0.0f);
        SimInput idle;
        for (int i = 0; i < 10; ++i)
            sim.update(idle, Simulation::kStep);
        sim.setNearestPumpOnFire(120.0f);
        const uint32_t id = sim.startGasRebuildNear(120.0f, int(Stage::Foundation));
        check(id != 0, "a gas station rebuild starts", double(id));
        const Site* s = nullptr;
        for (const Site& o : sim.construction().sites())
            if (o.id == id)
                s = &o;
        const int station = s ? int(s->building) : -1;
        check(station >= 0 && sim.fuel().rebuildStage(station) == int(Stage::Foundation), "the forecourt shows the rebuild's stage",
              station >= 0 ? sim.fuel().rebuildStage(station) : -9);
        for (int k = 0; k < 3; ++k)
            sim.finishNearestConstructionStage(120.0f); // frame, (no enclosed), finishing, ...
        bool stationGone = true;
        for (const fuel::Station& st : sim.fuel().stations())
            stationGone = stationGone && st.site != station;
        check(stationGone, "finished: pumps, canopy and kiosk as new (the damage is gone)", 1.0);
        while (!sim.construction().sites().empty())
            sim.finishNearestConstructionStage(120.0f);
        check(station >= 0 && sim.fuel().rebuildStage(station) == -1, "open again: no site left", station >= 0 ? sim.fuel().rebuildStage(station) : -9);
    }
}

// ---- Hero collapses: cooling towers, stacks, chimneys, water towers ----------
void heroChecks(const std::shared_ptr<const World>& world)
{
    std::printf("\nHero collapses\n");
    const World& w = *world;
    SimInput idle;
    // The bakes in assets/ match today's models (else re-run RedlineBakeHeroes).
    for (int k = 0; k < int(HeroKind::Count); ++k) {
        const HeroKind kind = HeroKind(k);
        HeroBake b;
        const bool ok = b.read(redline::assetPath(heroFile(kind)));
        const size_t cells = heroModel(kind).cells.size();
        std::printf("    %s: %zu pieces, %zu frames (%.1f s), %zu events\n", heroName(kind), b.pieces.size(), size_t(b.frames), b.duration(),
                    b.events.size());
        check(ok && b.pieces.size() == cells, std::string("the ") + heroName(kind) + " bake loads and matches its model", double(b.pieces.size()));
        bool settled = ok;
        for (size_t i = 0; settled && i < b.pieces.size(); ++i)
            settled = b.sample(i, b.duration()).position.y < heroHeight(kind) * 0.5f;
        check(settled, std::string("the ") + heroName(kind) + " ends on the ground", 1.0);
        bool collapse = false;
        for (const HeroBakeEvent& e : b.events)
            collapse = collapse || e.kind == HeroBakeEvent::Kind::Collapse;
        check(collapse, "with a collapse moment for the dust and the roar", 1.0);
    }
    // A bake written and read back is the same (the water tower bakes in well under a second).
    {
        const HeroBake b = bakeHero(HeroKind::WaterTower, 7);
        const std::string path = (std::filesystem::temp_directory_path() / "redline_check.hero").string();
        HeroBake back;
        const bool ok = b.write(path) && back.read(path);
        std::filesystem::remove(path);
        bool same = ok && back.pieces.size() == b.pieces.size() && back.events.size() == b.events.size();
        float worst = 0.0f;
        for (size_t i = 0; same && i < b.pieces.size(); ++i)
            for (float t : {0.0f, b.duration() * 0.3f, b.duration()}) {
                const HeroKey x = b.sample(i, t), y = back.sample(i, t);
                worst = std::max(worst, glm::distance(x.position, y.position));
                worst = std::max(worst, 1.0f - std::abs(glm::dot(x.rotation, y.rotation)));
            }
        check(same && worst < 0.01f, "a bake writes and reads back the same", worst);
        bool tank = false;
        for (const HeroBakeEvent& e : b.events)
            tank = tank || e.kind == HeroBakeEvent::Kind::Splash;
        check(tank, "the water tower's tank bursts", 1.0);
        const redline::MeshData ruin = HeroView::ruinMesh(b);
        check(!ruin.indices.empty() && ruin.bounds.max.y < heroHeight(HeroKind::WaterTower) * 0.5f, "its ruin makes a low heap to draw",
              ruin.bounds.max.y);
    }

    const std::vector<HeroSite> sites = heroSites(w);
    int towers = 0, stacks = 0, chimneys = 0, tanks = 0;
    for (const HeroSite& s : sites) {
        towers += s.kind == HeroKind::CoolingTower;
        stacks += s.kind == HeroKind::PlantStack;
        chimneys += s.kind == HeroKind::Smokestack;
        tanks += s.kind == HeroKind::WaterTower;
    }
    std::printf("    %d cooling towers, %d vent stack, %d smokestacks, %d water towers\n", towers, stacks, chimneys, tanks);
    check(towers == 2 && stacks == 1, "Kaskaw Point's two cooling towers and its vent stack", towers);
    check(chimneys >= 3 && tanks >= 2, "old chimneys and water towers in the industrial districts", chimneys + tanks);

    Simulation::deterministic = true;
    // A cooling tower: a small blast at its foot isn't enough; a big one is.
    {
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        const HeroSite* tower = nullptr;
        for (const HeroSite& s : sim.heroes().sites())
            if (s.kind == HeroKind::CoolingTower && !tower)
                tower = &s;
        if (!tower)
            return;
        const uint64_t id = tower->id;
        const glm::vec3 base = tower->base;
        sim.dropPlayerAt(base.x - 120.0f, base.z - 160.0f, 0.0f);
        for (int i = 0; i < 20; ++i)
            sim.update(idle, Simulation::kStep);
        const glm::vec3 foot = base + glm::vec3(-heroRadius(HeroKind::CoolingTower) - 1.0f, 1.0f, 0.0f);
        sim.blastAt(foot, 9.0f, 16.0f); // a car going up beside a leg
        check(sim.heroes().site(id)->state == HeroSite::State::Standing, "a car bomb by one leg: the tower stands", sim.heroes().site(id)->damage);
        sim.blastAt(foot, 30.0f, 400.0f); // demolition charges
        const HeroSite* s = sim.heroes().site(id);
        check(s->state == HeroSite::State::Falling, "charges at its foot: it comes down", s->damage);
        check(lotRemoved(id), "the plant's baked tower is struck off", 1.0);
        float peakSpeed = 0.0f;
        for (int i = 0; i < 60 * 30 && s->state == HeroSite::State::Falling; ++i)
            sim.update(idle, Simulation::kStep);
        std::printf("    the tower came down in %.1f s\n", s->t);
        check(s->state == HeroSite::State::Down, "it settles into a ruin", int(s->state));
        check(!s->ruin.IsInvalid(), "the heap is solid", 1.0);
        (void)peakSpeed;
        std::ostringstream os;
        sim.heroes().save(os);
        const std::string line = os.str().substr(0, os.str().find('\n'));
        std::printf("    save line: %s\n", line.c_str());
        check(line.rfind("hero ", 0) == 0, "a fallen tower saves in one line", double(line.size()));
        // Rebuilt: a site opens on the heap once it's been quiet; cleared, then standing again.
        for (int i = 0; i < 60 * 35; ++i)
            sim.update(idle, Simulation::kStep);
        const construction::Site* site = sim.construction().siteFor(id, false);
        check(site && site->kind == construction::SiteKind::Hero, "half a minute later the heap is a building site", site ? 1.0 : 0.0);
        if (site) {
            const uint32_t sid = site->id;
            const construction::Stage first = site->stage;
            check(first == construction::Stage::Debris, "debris first", int(first));
            const redline::MeshData mesh = construction::ConstructionView::siteMesh(*site, w);
            check(!mesh.indices.empty(), "the site draws", double(mesh.indices.size()));
            bool cleared = false, framed = false, restored = false;
            for (int k = 0; k < 12 && sim.construction().siteFor(id, false); ++k) {
                sim.construction().advance(sid);
                sim.update(idle, Simulation::kStep);
                const HeroSite* h = sim.heroes().site(id);
                cleared = cleared || h->state == HeroSite::State::Cleared;
                if (const construction::Site* now = sim.construction().siteFor(id, false))
                    if (now->stage == construction::Stage::Frame)
                        framed = !construction::ConstructionView::siteMesh(*now, w).indices.empty();
                restored = restored || h->state == HeroSite::State::Standing;
            }
            check(cleared, "the heap is hauled away", 1.0);
            check(framed, "the shell goes back up", 1.0);
            check(restored && !lotRemoved(id), "and the tower stands again", 1.0);
        }
        // (Last: a second game shares the struck-off list, and its end puts the tower back.)
        {
            Simulation fresh(world);
            fresh.heroes().loadLine(line);
            const HeroSite* f = fresh.heroes().site(id);
            check(f && f->state == HeroSite::State::Down && !f->ruin.IsInvalid() && lotRemoved(id), "loaded: the ruin is back", 1.0);
            check(fresh.heroes().takeEvents().empty(), "loaded: no dust or thunder", 0.0);
        }
    }
    // A brick chimney falling on someone.
    {
        Simulation sim(world);
        sim.trafficEnabled = false;
        sim.pedestriansEnabled = false;
        const HeroSite* chimney = nullptr;
        for (const HeroSite& s : sim.heroes().sites())
            if (s.kind == HeroKind::Smokestack && !chimney)
                chimney = &s;
        if (chimney) {
            const uint64_t id = chimney->id;
            const glm::vec3 base = chimney->base;
            sim.dropPlayerAt(base.x + 24.0f, base.z, 0.0f);
            for (int i = 0; i < 30; ++i)
                sim.update(idle, Simulation::kStep);
            const float before = sim.health();
            const glm::vec3 me = base + glm::vec3(24.0f, 0.0f, 0.0f);
            check(!sim.heroes().site(id)->intact.IsInvalid(), "a standing chimney is solid", 1.0);
            check(sim.heroes().bringDown(id, &me), "a chimney brought down toward the player", 1.0);
            for (int i = 0; i < 60 * 12; ++i)
                sim.update(idle, Simulation::kStep);
            std::printf("    standing 24 m off as a 52 m chimney falls on them: health %.0f -> %.0f\n", before, sim.health());
            check(sim.health() < before, "it hurts whoever it lands on", sim.health());
            check(sim.heroes().site(id)->intact.IsInvalid(), "the standing collider is gone", 1.0);
        }
    }
}

// Whole towers coming down (destruction/Skyscrapers.h).
namespace {

int countCells(const Skyscraper& s, TowerCell what)
{
    return int(std::count(s.cell.begin(), s.cell.end(), what));
}

const Skyscraper* newest(const SkyscraperSystem& sys)
{
    const Skyscraper* best = nullptr;
    for (const auto& t : sys.towers())
        if (t->phase != Skyscraper::Phase::Damaged && (!best || t->t < best->t))
            best = t.get();
    return best;
}

struct TowerRun {
    float seconds = 0.0f;     // till nothing moves
    float firstGround = -1.0f; // the first block reaching the ground
    float worstMs = 0.0f, meanMs = 0.0f;
    float systemWorstMs = 0.0f, systemMeanMs = 0.0f; // the tower code alone, physics step not counted
    int peakChunks = 0;
};

TowerRun runTowers(redline::physics::PhysicsWorld& physics, SkyscraperSystem& sys, const glm::vec3& player, float limit)
{
    TowerRun r;
    float damage = 0.0f;
    glm::vec3 push(0.0f);
    double total = 0.0, system = 0.0;
    int steps = 0;
    for (; r.seconds < limit; r.seconds += 1.0f / 60.0f, ++steps) {
        const auto t0 = std::chrono::steady_clock::now();
        physics.step(1.0f / 60.0f);
        const auto t1 = std::chrono::steady_clock::now();
        sys.step(1.0f / 60.0f, nullptr, player, damage, push);
        const auto t2 = std::chrono::steady_clock::now();
        const float ms = std::chrono::duration<float, std::milli>(t2 - t0).count();
        const float own = std::chrono::duration<float, std::milli>(t2 - t1).count();
        r.worstMs = std::max(r.worstMs, ms);
        r.systemWorstMs = std::max(r.systemWorstMs, own);
        system += own;
        total += ms;
        r.peakChunks = std::max(r.peakChunks, sys.activeChunks());
        if (r.firstGround < 0.0f)
            for (const auto& t : sys.towers())
                for (const TowerBlock& b : t->blocks)
                    if (b.done)
                        r.firstGround = r.seconds;
        if (!sys.busy())
            break;
    }
    r.meanMs = steps ? float(total / steps) : 0.0f;
    r.systemMeanMs = steps ? float(system / steps) : 0.0f;
    return r;
}

} // namespace

void skyscraperChecks(const std::shared_ptr<const World>& world)
{
    std::printf("\nSkyscrapers\n");
    redline::physics::PhysicsWorld physics;
    JPH::Ref<JPH::Shape> ground = new JPH::BoxShape(JPH::Vec3(20000.0f, 1.0f, 20000.0f));
    physics.addStatic(ground.GetPtr(), {0.0f, -1.0f, 0.0f});
    SkyscraperSystem sys(physics, world);
    sys.synchronous = true;
    const glm::vec3 tallest{962.0f, 0.0f, -422.0f}; // the city's tallest (56 storeys)

    // Small charges do nothing to a tower.
    sys.blast(tallest + glm::vec3(0.0f, 1.0f, 0.0f), kGrenadeKg, true);
    sys.blast(tallest + glm::vec3(0.0f, 1.0f, 0.0f), kStickyKg, true);
    check(!newest(sys), "a grenade or a sticky bomb at a tower's foot brings nothing down", 0.0);

    // The whole thing: every column of a storey a third of the way up.
    const std::string what = sys.bringDownNearest(tallest, 200.0f, "whole");
    std::printf("    %s\n", what.c_str());
    check(!what.empty(), "the tallest tower can be brought down", 1.0);
    const Skyscraper* s = newest(sys);
    if (!s)
        return;
    const float height = s->height();
    const uint64_t tallestSeed = s->seed;
    const int before = countCells(*s, TowerCell::Standing) + countCells(*s, TowerCell::Falling);
    check(s->phase == Skyscraper::Phase::Live && !s->blocks.empty(), "it goes live: the floors over the failure are one falling block",
          double(s->blocks.size()));
    check(s->mesh && !SkyscraperView::standingMesh(*s, 0).indices.empty(), "the city's own building, cut into its cells, draws",
          s->mesh ? double(s->mesh->cells.size()) : 0.0);
    const glm::vec3 far = s->origin + glm::vec3(900.0f, 0.0f, 0.0f);
    const TowerRun run = runTowers(physics, sys, s->origin + glm::vec3(0.0f, 0.0f, 120.0f), 120.0f);
    const float freeFall = std::sqrt(2.0f * height / 9.81f);
    float maxPile = 0.0f;
    for (float p : s->pile)
        maxPile = std::max(maxPile, p);
    std::printf("    %d storeys, %.0f m: first block down after %.1f s (free fall of the whole height %.1f s), quiet after %.1f s\n",
                s->floors, double(height), double(run.firstGround), double(freeFall), double(run.seconds));
    std::printf("    pile %.1f m (%.0f%% of the height), %d chunks moving at most, step %.2f ms mean, %.2f ms worst (tower code alone %.2f / %.2f)\n",
                double(maxPile), double(100.0f * maxPile / height), run.peakChunks, double(run.meanMs), double(run.worstMs),
                double(run.systemMeanMs), double(run.systemWorstMs));
    check(run.firstGround > freeFall * 0.9f && run.firstGround < freeFall * 2.6f,
          "it comes down in about real time (free fall of its height plus the crush and the groan first)", run.firstGround / freeFall);
    check(!sys.busy() && s->phase == Skyscraper::Phase::Down, "then it lies still (a static ruin)", double(run.seconds));
    check(countCells(*s, TowerCell::Standing) < before / 4, "most of it is gone", double(countCells(*s, TowerCell::Standing)) / before);
    check(maxPile > 0.05f * height && maxPile < 0.25f * height, "the pile is 5-25% of its height (real: 10-20%)", maxPile / height);
    check(run.peakChunks <= SkyscraperSystem::kMaxActiveChunks, "thrown chunks stay within the physics budget", double(run.peakChunks));
    check(run.meanMs < 2.5f, "a 56-storey collapse costs little per frame on average (whole physics step included)", run.meanMs);
    check(run.systemWorstMs < 4.0f, "and the tower code itself never stalls a frame (worst step)", run.systemWorstMs);
    check(!SkyscraperView::rubbleMesh(*s).indices.empty(), "the rubble draws", 1.0);
    bool groan = false, smash = false, collapse = false;
    for (const DestructionEvent& e : sys.takeEvents()) {
        groan = groan || e.kind == DestructionEvent::Kind::Creak || e.kind == DestructionEvent::Kind::Snap;
        smash = smash || e.kind == DestructionEvent::Kind::Smash;
        collapse = collapse || e.kind == DestructionEvent::Kind::Collapse;
    }
    check(groan && smash && collapse, "it groans, smashes floor by floor and comes down in a cloud (sounds, dust)", groan + smash + collapse);
    check(!sys.takeChunkRebuilds().empty(), "the city's chunks drop the baked building", 1.0);
    check(!sys.takeMessages().empty(), "the player is told to get clear", 1.0);

    // Saves.
    {
        std::ostringstream saved;
        sys.save(saved);
        const uint64_t seed = s->seed;
        const int gone = countCells(*s, TowerCell::Gone);
        SkyscraperSystem back(physics, world);
        back.synchronous = true;
        std::istringstream in(saved.str());
        std::string line;
        int lines = 0;
        while (std::getline(in, line))
            lines += back.loadLine(line) ? 1 : 0;
        float d = 0.0f;
        glm::vec3 p(0.0f);
        for (int i = 0; i < 4; ++i)
            back.step(1.0f / 60.0f, nullptr, far, d, p);
        const Skyscraper* l = back.tower(seed);
        check(lines >= 1 && l && countCells(*l, TowerCell::Gone) == gone && l->phase == Skyscraper::Phase::Down, "a fallen tower saves and loads",
              lines);
        check(l && !back.busy(), "and loads as a still ruin (nothing falls again)", 1.0);
        back.clear();
    }

    // A corner off the next tower: that corner comes down, the rest stands.
    {
        const std::string c = sys.bringDownNearest(tallest + glm::vec3(300.0f, 0.0f, 0.0f), 600.0f, "corner", -1, 20);
        std::printf("    %s\n", c.c_str());
        const Skyscraper* t = newest(sys);
        if (!c.empty() && t && t != s) {
            const int all = countCells(*t, TowerCell::Standing) + countCells(*t, TowerCell::Falling);
            runTowers(physics, sys, far, 90.0f);
            const float left = float(countCells(*t, TowerCell::Standing)) / float(all);
            std::printf("    %.0f%% left standing\n", double(100.0f * left));
            check(left > 0.5f && left < 0.98f, "a corner's columns at the foot: that corner falls, most of the tower stands", left);
        } else {
            check(false, "a corner's columns at the foot: that corner falls, most of the tower stands", 0.0);
        }
    }
    // One bay at the foot (a truck bomb against one column line): that bay drops, the rest stands.
    {
        const std::string c = sys.bringDownNearest(tallest + glm::vec3(0.0f, 0.0f, -300.0f), 800.0f, "slot", -1, 15);
        std::printf("    %s\n", c.c_str());
        const Skyscraper* t = newest(sys);
        if (!c.empty() && t) {
            const int all = countCells(*t, TowerCell::Standing) + countCells(*t, TowerCell::Falling);
            runTowers(physics, sys, far, 90.0f);
            const float left = float(countCells(*t, TowerCell::Standing)) / float(all);
            std::printf("    %.0f%% left standing\n", double(100.0f * left));
            check(left > 0.4f && left < 0.98f, "one bay's columns at the foot: a slot comes down, the rest stands (Murrah)", left);
        } else {
            check(false, "one bay's columns at the foot: a slot comes down, the rest stands (Murrah)", 0.0);
        }
    }
    // Car bomb vs truck bomb at the foot of a mid-rise.
    {
        const glm::vec3 spot = tallest + glm::vec3(300.0f, 0.0f, 300.0f);
        uint64_t seed = 0;
        glm::vec3 kerb(0.0f);
        for (int bz = world->blockZ(spot.z - 400.0f); bz <= world->blockZ(spot.z + 400.0f) && !seed; ++bz)
            for (int bx = world->blockX(spot.x - 400.0f); bx <= world->blockX(spot.x + 400.0f) && !seed; ++bx) {
                if (bx < 0 || bz < 0 || bx >= world->blocksPerSide() || bz >= world->blocksPerSide())
                    continue;
                const BlockPlan plan = world->planBlock(bx, bz);
                for (const Lot& lot : plan.lots) {
                    if (!framedBuilding(plan, lot) || sys.tower(lot.seed) || lotRemoved(lot.seed) || breakableBuilding(plan, lot, 0.0f, nullptr))
                        continue;
                    const int floors = lotShape(lot, plan.density).floors;
                    if (floors < 6 || floors > 12 || lot.x1 - lot.x0 < 20.0f || lot.z1 - lot.z0 < 20.0f)
                        continue;
                    seed = lot.seed;
                    kerb = {0.5f * (lot.x0 + lot.x1), 1.0f, lot.z0 - 2.0f};
                    break;
                }
            }
        check(seed != 0, "a mid-rise framed block to bomb", 1.0);
        if (seed) {
            sys.blast(kerb, 200.0f, true);
            const Skyscraper* t = sys.tower(seed);
            check(!t || t->phase == Skyscraper::Phase::Damaged, "a 200 kg car bomb at the kerb: the frame stands (the facade goes)", t ? double(t->phase) : 0.0);
            sys.blast(kerb, 1800.0f, true);
            t = sys.tower(seed);
            if (t) {
                float worst = 0.0f;
                for (float d : t->damage)
                    worst = std::max(worst, d);
                std::printf("    truck bomb at a %d-storey block (%dx%d bays): worst bay %.2f damaged\n", t->floors, t->gx, t->gz, double(worst));
            }
            check(t && t->phase != Skyscraper::Phase::Damaged, "a 1,800 kg truck bomb there (Murrah): columns go", t ? double(t->phase) : 0.0);
            if (t && t->phase != Skyscraper::Phase::Damaged) {
                const int all = countCells(*t, TowerCell::Standing) + countCells(*t, TowerCell::Falling) + countCells(*t, TowerCell::Gone);
                runTowers(physics, sys, far, 90.0f);
                const float left = float(countCells(*t, TowerCell::Standing)) / float(all);
                std::printf("    truck bomb: %.0f%% left standing\n", double(100.0f * left));
                check(left > 0.2f && left < 0.98f, "and part of it comes down, the rest stands", left);
            }
        }
    }
    // Sideways: one face goes, it leans as it comes down.
    {
        const std::string c = sys.bringDownNearest(tallest + glm::vec3(-300.0f, 0.0f, 0.0f), 800.0f, "side", -1, 20);
        std::printf("    %s\n", c.c_str());
        const Skyscraper* t = newest(sys);
        float lean = 0.0f;
        if (t && !c.empty()) {
            float d = 0.0f;
            glm::vec3 p(0.0f);
            for (int i = 0; i < 60 * 20 && sys.busy(); ++i) {
                physics.step(1.0f / 60.0f);
                sys.step(1.0f / 60.0f, nullptr, far, d, p);
                for (const TowerBlock& b : t->blocks)
                    lean = std::max(lean, 2.0f * std::acos(std::min(1.0f, std::abs(b.rotation.w))));
            }
            runTowers(physics, sys, far, 90.0f);
        }
        std::printf("    leaned %.1f degrees\n", double(glm::degrees(lean)));
        check(lean > glm::radians(1.5f), "one face's columns gone: it leans over as it comes down", glm::degrees(lean));
    }
    // A truck into a column does nothing to a tower.
    {
        const size_t n = sys.towers().size();
        sys.hit(tallest + glm::vec3(0.0f, 1.0f, 400.0f), 0.5f * 20000.0f * 25.0f * 25.0f);
        check(sys.towers().size() >= n && !sys.busy(), "a truck at 90 km/h into its columns: it stands", 1.0);
    }
    // Fire: a storey burnt past what its frame is rated for.
    {
        // The nearest tower of 10+ storeys to a spot well away from the others.
        const glm::vec3 spot = tallest + glm::vec3(0.0f, 0.0f, 600.0f);
        int found = -1;
        const Skyscraper* t = nullptr;
        for (int bz = world->blockZ(spot.z - 300.0f); bz <= world->blockZ(spot.z + 300.0f) && found < 0; ++bz)
            for (int bx = world->blockX(spot.x - 300.0f); bx <= world->blockX(spot.x + 300.0f) && found < 0; ++bx) {
                if (bx < 0 || bz < 0 || bx >= world->blocksPerSide() || bz >= world->blocksPerSide())
                    continue;
                const BlockPlan plan = world->planBlock(bx, bz);
                for (size_t li = 0; li < plan.lots.size() && found < 0; ++li) {
                    const Lot& lot = plan.lots[li];
                    if (!framedBuilding(plan, lot) || sys.tower(lot.seed))
                        continue;
                    const LotShape m = lotShape(lot, plan.density);
                    if (m.floors < 12)
                        continue;
                    const int floor = 3;
                    for (int r = 0; r < 60 * 30 && !t; ++r) {
                        for (float x = lot.x0; x <= lot.x1; x += 4.0f)
                            for (float z = lot.z0; z <= lot.z1; z += 4.0f)
                                sys.fireExposure(lot.seed, bx, bz, {x, Skyscraper::storeyY(floor) + 1.5f, z}, floor, 0.02f * float(r));
                        t = sys.tower(lot.seed);
                        if (t && t->phase == Skyscraper::Phase::Damaged)
                            t = nullptr;
                    }
                    found = int(li);
                }
            }
        check(t != nullptr, "a storey burnt well past its frame's rating brings the tower down (fire alone)", found);
        if (t) {
            runTowers(physics, sys, far, 90.0f);
            check(countCells(*t, TowerCell::Gone) > 0, "and it falls", countCells(*t, TowerCell::Gone));
        }
    }
    sys.clear();
    check(sys.towers().empty() && !lotRemoved(tallestSeed), "clear() stands every tower back up", double(sys.towers().size()));
}

int main()
{
    // REDLINE_DESTRUCTION_ONLY=skyscrapers: just that block (while working on it).
    if (const char* only = std::getenv("REDLINE_DESTRUCTION_ONLY"); only && std::string(only) == "skyscrapers") {
        skyscraperChecks(std::make_shared<const World>(WorldSettings{}));
        std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll skyscraper checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    std::printf("Cutting:\n");
    {
        ConvexCell box = ConvexCell::box({0, 0, 0}, {2, 3, 4});
        check(std::abs(box.volume() - 24.0f) < 1e-3f, "a box's volume", box.volume());
        box.clip({glm::normalize(glm::vec3(1, 1, 0)), glm::dot(glm::normalize(glm::vec3(1, 1, 0)), glm::vec3(1, 1.5f, 0)), -2});
        check(std::abs(box.volume() - 12.0f) < 1e-2f, "cut through its middle: half", box.volume());
        const ConvexCell piece = ConvexCell::box({0, 0, 0}, {3, 2.5f, 0.3f});
        const auto seeds = jitteredSeeds({0, 0, 0}, {3, 2.5f, 0.3f}, {1.0f, 1.0f, 1.0f}, 0.3f, 42);
        const auto shards = voronoiFracture(piece, seeds);
        float total = 0.0f;
        size_t n = 0;
        for (const ConvexCell& c : shards) {
            total += c.volume();
            n += c.empty() ? 0 : 1;
        }
        check(std::abs(total - piece.volume()) < piece.volume() * 0.002f, "Voronoi shards fill the wall exactly", total / piece.volume());
        check(n == seeds.size(), "every seed gets a shard", double(n));
        const auto again = voronoiFracture(piece, jitteredSeeds({0, 0, 0}, {3, 2.5f, 0.3f}, {1.0f, 1.0f, 1.0f}, 0.3f, 42));
        bool same = again.size() == shards.size();
        for (size_t i = 0; same && i < again.size(); ++i)
            same = std::abs(again[i].volume() - shards[i].volume()) < 1e-6f;
        check(same, "the same seed cuts the same shards", 1.0);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    const float kerb = w.settings().kerbHeight;

    const Found house = findLot(w, true);
    const Found walkup = findLot(w, false);
    check(house.lot >= 0, "the city has breakable houses", double(house.lot));
    check(walkup.lot >= 0, "the city has breakable walk-ups", double(walkup.lot));
    if (house.lot >= 0) {
        StructureSpec spec;
        breakableBuilding(house.plan, house.l, kerb, &spec);
        structureChecks("A house", spec, 2.6f);
        fireChecks("A house", spec);
        // The same house in wood frame with engineered (I-joist) floors.
        StructureSpec wood = spec;
        wood.engineered = true;
        for (Element& e : wood.elements)
            if (e.mat == StructMat::Brick && (e.role == "wall" || e.role == "partition"))
                e.mat = StructMat::WoodFrame;
        fireChecks("A wood-frame house, engineered floors", wood);
        const redline::MeshData mesh = DestructionView::chunkMesh(Structure(spec), {0, 1, 2}, {}, glm::quat(1, 0, 0, 0));
        check(!mesh.indices.empty(), "chunks make drawable geometry", double(mesh.indices.size() / 3));
    }
    if (walkup.lot >= 0) {
        StructureSpec spec;
        breakableBuilding(walkup.plan, walkup.l, kerb, &spec);
        structureChecks("A walk-up", spec, 3.8f);
        fireChecks("A walk-up", spec);
        Structure cols(spec);
        for (int i : groundFloor(cols, 3.8f, "column"))
            cols.smash(i);
        cols.settle();
        run(cols, 4.0f);
        check(cols.standingFraction() > 0.9f, "walk-up: losing the columns, the walls still carry it", cols.standingFraction());
    }

    if (house.lot < 0)
        return g_failures ? 1 : 0;

    std::printf("In the game:\n");
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.trafficEnabled = false;
    sim.pedestriansEnabled = false;
    SimInput idle;
    const glm::vec2 mid{(house.l.x0 + house.l.x1) * 0.5f, (house.l.z0 + house.l.z1) * 0.5f};
    std::printf("    house lot %.1f..%.1f x %.1f..%.1f (facing %d); walk-up lot %.1f..%.1f x %.1f..%.1f\n", house.l.x0, house.l.x1, house.l.z0,
                house.l.z1, int(house.l.facing), walkup.l.x0, walkup.l.x1, walkup.l.z0, walkup.l.z1);
    // Stand in the street, a little way off.
    sim.dropPlayerAt(mid.x, house.l.z0 - 9.0f, 0.0f);
    for (int i = 0; i < 30; ++i)
        sim.update(idle, Simulation::kStep);
    DestructionSystem& d = sim.destruction();

    // A car-sized explosion by the wall.
    sim.blastAt({mid.x, kerb + 0.5f, house.l.z0 + 0.6f}, 9.0f, 16.0f);
    check(d.structures().size() == 1, "a blast by the house wakes it", double(d.structures().size()));
    check(lotRemoved(house.l.seed), "the city's baked copy is struck off", 1.0);
    for (int i = 0; i < 60 * 3; ++i)
        sim.update(idle, Simulation::kStep);
    const float afterBlast = d.structures().empty() ? 1.0f : d.structures()[0].structure->standingFraction();
    check(afterBlast < 0.995f && afterBlast > 0.4f, "the blast blows a hole, the house still stands", afterBlast);
    check(d.structures().empty() || d.structures()[0].live, "its pieces are live once the collision is rebuilt", 1.0);
    const auto rebuilt = sim.takeChunkRebuilds();
    check(!rebuilt.empty(), "the chunks under it are rebuilt for drawing", double(rebuilt.size()));

    // Now bring it down.
    d.demolishNear({mid.x, kerb, mid.y}, 4.0f, 1.0f);
    size_t peak = 0;
    bool overBudget = false;
    double worstMs = 0.0;
    for (int i = 0; i < 60 * 40; ++i) {
        sim.update(idle, Simulation::kStep);
        peak = std::max(peak, d.pieces().size());
        overBudget = overBudget || d.pieces().size() > DestructionSystem::kMaxPieces;
        worstMs = std::max(worstMs, double(d.stats().stepMs));
    }
    const LiveStructure& ls = d.structures()[0];
    std::printf("    peak %zu falling pieces, %zu at rest in the rubble, worst step %.2f ms (cloud CPU)\n", peak, ls.rubble.size(), worstMs);
    check(ls.structure->collapsed(), "demolished: the house comes down", ls.structure->standingFraction());
    check(peak > 5, "it falls as real pieces", double(peak));
    check(!overBudget, "never more than 200 falling pieces", double(peak));
    check(d.pieces().empty(), "40 s later everything has settled", double(d.pieces().size()));
    check(ls.rubble.size() > 20, "and lies there as rubble", double(ls.rubble.size()));
    check(!ls.rubbleBody.IsInvalid(), "the rubble is solid", 1.0);

    // Saved and loaded: the ruin comes back.
    std::ostringstream saved;
    d.save(saved);
    const std::string line = saved.str().substr(0, saved.str().find('\n'));
    std::printf("    save line: %s\n", line.c_str());
    check(line.rfind("ruin ", 0) == 0 && line.size() < 200, "a ruin saves in one short line", double(line.size()));
    {
        Simulation fresh(world);
        fresh.destruction().loadLine(line);
        for (int i = 0; i < 10; ++i)
            fresh.update(idle, Simulation::kStep);
        const auto& st = fresh.destruction().structures();
        check(st.size() == 1 && st[0].structure->collapsed(), "loaded: the ruin is back", st.empty() ? 1.0 : st[0].structure->standingFraction());
        check(!st.empty() && st[0].rubble.size() > 20, "loaded: with its rubble heaped up", st.empty() ? 0.0 : double(st[0].rubble.size()));
        check(fresh.destruction().pieces().empty(), "loaded: nothing falls", double(fresh.destruction().pieces().size()));
    }

    // Falling masonry hurts.
    {
        Simulation hurt(world);
        hurt.trafficEnabled = false;
        hurt.pedestriansEnabled = false;
        const Found other = walkup;
        if (other.lot >= 0) {
            const glm::vec2 m2{(other.l.x0 + other.l.x1) * 0.5f, (other.l.z0 + other.l.z1) * 0.5f};
            hurt.dropPlayerAt(m2.x, m2.y, 0.0f, kerb + 2.0f); // on the ground floor, under it all
            for (int i = 0; i < 20; ++i)
                hurt.update(idle, Simulation::kStep);
            const float before = hurt.health();
            hurt.destruction().demolishNear({m2.x, kerb, m2.y}, 4.0f, 1.0f);
            for (int i = 0; i < 60 * 8; ++i)
                hurt.update(idle, Simulation::kStep);
            std::printf("    standing inside a walk-up as it falls: health %.0f -> %.0f\n", before, hurt.health());
            check(hurt.health() < before, "standing under it as it falls hurts", hurt.health());
        }
    }

    // Explosives in play (D8): grenades, sticky charges and rockets go
    // through the same blast path, sized by their charge.
    {
        std::printf("Explosives:\n");
        check(overpressureKpa(0.25f, 19.0f) > 3.0f && overpressureKpa(0.25f, 19.0f) < 4.5f, "a grenade breaks glass out to ~19 m",
              overpressureKpa(0.25f, 19.0f));
        check(std::abs(rangeForKpa(chargeForRadius(9.0f), 20.0f) - 9.0f) < 0.05f, "the old 9 m car blast round-trips through the charge",
              rangeForKpa(chargeForRadius(9.0f), 20.0f));
        check(rangeForKpa(200.0f, kWallsFail) > 20.0f, "a car bomb fails walls 20+ m away", rangeForKpa(200.0f, kWallsFail));
        Simulation ex(world);
        ex.trafficEnabled = false;
        ex.pedestriansEnabled = false;
        // A clear line to a building's wall: from 25 m out on each side, the first that hits its footprint.
        auto clearShot = [&](const Found& f, glm::vec3& from, glm::vec3& at) {
            StructureSpec sp;
            breakableBuilding(f.plan, f.l, kerb, &sp);
            const glm::vec2 c = (sp.lo + sp.hi) * 0.5f;
            const glm::vec2 dirs[4] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
            for (const glm::vec2& d : dirs) {
                const glm::vec3 a{c.x + d.x * 25.0f, sp.baseY + 3.0f, c.y + d.y * 25.0f};
                const glm::vec3 b{c.x, sp.baseY + 3.0f, c.y};
                const redline::physics::RayHit h = ex.physics().castRay(a, b);
                if (!h.hit)
                    continue;
                const glm::vec2 hp{h.point.x, h.point.z};
                const glm::vec2 q = glm::clamp(hp, sp.lo, sp.hi);
                if (glm::length(hp - q) < 0.6f) {
                    from = a;
                    at = h.point;
                    return true;
                }
            }
            return false;
        };
        ex.dropPlayerAt(mid.x, house.l.z0 - 30.0f, 0.0f);
        for (int i = 0; i < 30; ++i)
            ex.update(idle, Simulation::kStep);
        DestructionSystem& xd = ex.destruction();
        glm::vec3 from, at;
        if (clearShot(house, from, at)) {
            const glm::vec3 out = glm::normalize(from - at);
            // A grenade lobbed to land ~8 m short of the wall: it goes off in ~4-5 s and breaks no walls.
            const glm::vec3 land = at + out * 8.0f;
            ex.combat().launch(combat::WeaponId::Grenade, land + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f));
            int steps = 0;
            while (!ex.combat().ordnance().empty() && steps < 60 * 8) {
                ex.update(idle, Simulation::kStep);
                ++steps;
            }
            const float fuse = float(steps) / 60.0f;
            check(fuse > 3.9f && fuse < 5.0f, "a grenade goes off 4-5 s after it leaves the hand", fuse);
            check(xd.structures().empty(), "8 m from a house it breaks no walls", double(xd.structures().size()));
            // A sticky charge thrown at the wall from 4 m: it sticks, waits, and G sets it off.
            ex.combat().launch(combat::WeaponId::Sticky, at + out * 4.0f, -out * 9.0f + glm::vec3(0.0f, 1.0f, 0.0f));
            for (int i = 0; i < 60; ++i)
                ex.update(idle, Simulation::kStep);
            check(ex.combat().stickiesPlaced() == 1 && !ex.combat().ordnance().empty() && ex.combat().ordnance()[0].stuck,
                  "a sticky charge sticks to the wall", double(ex.combat().stickiesPlaced()));
            SimInput boom;
            boom.combat.detonate = true;
            ex.update(boom, Simulation::kStep);
            check(ex.combat().stickiesPlaced() == 0, "the detonator sets it off", double(ex.combat().stickiesPlaced()));
            for (int i = 0; i < 60 * 3; ++i)
                ex.update(idle, Simulation::kStep);
            const float after = xd.structures().empty() ? 1.0f : xd.structures()[0].structure->standingFraction();
            std::printf("    sticky on the house wall: %zu woken, standing %.3f\n", xd.structures().size(), after);
            check(xd.structures().size() == 1 && after < 0.99f, "a charge on the wall blows a hole in the house", after);
            size_t scorch = 0, pocks = 0;
            for (const BlastMark& m : xd.marks().marks()) {
                scorch += m.kind == MarkKind::Scorch ? 1 : 0;
                pocks += m.kind == MarkKind::Pocks ? 1 : 0;
            }
            std::printf("    marks round it: %zu (%zu soot, %zu fragment pocks)\n", xd.marks().marks().size(), scorch, pocks);
            check(scorch > 0, "the blast leaves soot on the ground and walls round it", double(scorch));
            check(pocks > 0, "and fragment pocks", double(pocks));
        } else {
            check(false, "a clear line to the house's wall", 0.0);
        }
        bool walkupShot = false;
        if (walkup.lot >= 0) {
            // Over to the walk-up (its streets have to stream in before anything can hit them).
            ex.dropPlayerAt((walkup.l.x0 + walkup.l.x1) * 0.5f, walkup.l.z0 - 30.0f, 0.0f);
            for (int i = 0; i < 60; ++i)
                ex.update(idle, Simulation::kStep);
            walkupShot = clearShot(walkup, from, at);
            check(walkupShot, "a clear line to the walk-up's wall", walkupShot ? 1.0 : 0.0);
        }
        if (walkupShot) {
            const size_t before = xd.structures().size();
            const glm::vec3 dir = glm::normalize(at - from);
            ex.combat().launch(combat::WeaponId::Rocket, from, dir * 117.0f);
            for (int i = 0; i < 60 * 3; ++i)
                ex.update(idle, Simulation::kStep);
            float after = 1.0f;
            for (const LiveStructure& s : xd.structures())
                if (s.structure->spec().id == walkup.l.seed)
                    after = s.structure->standingFraction();
            std::printf("    rocket into the walk-up: %zu -> %zu woken, standing %.3f\n", before, xd.structures().size(), after);
            check(xd.structures().size() > before && after < 0.995f, "a rocket blows a hole in a walk-up", after);
            check(after > 0.6f, "one rocket doesn't bring a walk-up down", after);
        }
    }

    // Storm hook (for the weather thread's tornadoes): wind over a house by EF scale.
    {
        std::printf("Wind:\n");
        Simulation wx(world);
        wx.trafficEnabled = false;
        wx.pedestriansEnabled = false;
        StructureSpec sp;
        breakableBuilding(walkup.plan, walkup.l, kerb, &sp);
        const glm::vec3 c{(sp.lo.x + sp.hi.x) * 0.5f, sp.baseY, (sp.lo.y + sp.hi.y) * 0.5f};
        wx.dropPlayerAt(c.x, c.z - 60.0f, 0.0f);
        for (int i = 0; i < 30; ++i)
            wx.update(idle, Simulation::kStep);
        DestructionSystem& wd = wx.destruction();
        check(wd.windDamage(c + glm::vec3(30.0f, 0.0f, 0.0f), 40.0f, 33.0f) == 0 && wd.structures().empty(),
              "an EF0 gust (33 m/s) brings no house down", double(wd.structures().size()));
        const int woke = wd.windDamage(c + glm::vec3(30.0f, 0.0f, 0.0f), 40.0f, 55.0f);
        check(woke >= 1, "an EF2 core (55 m/s) gets to work on the walk-up", double(woke));
        check(wd.windDamage(c + glm::vec3(30.0f, 0.0f, 0.0f), 40.0f, 55.0f) == 0, "each house at most once every 2 s", 0.0);
        for (int i = 0; i < 60 * 4; ++i)
            wx.update(idle, Simulation::kStep);
        {
            // Wind is not a point blast: no windows go far outside the path.
            int far = 0, near = 0;
            const glm::vec2 core{c.x + 30.0f, c.z};
            for (const auto& [key, lg] : wd.glass().lots()) {
                const float d = glm::length(glm::vec2(lg->centre.x, lg->centre.z) - core);
                (d > 40.0f * 1.5f + 40.0f ? far : near) += lg->broken;
            }
            std::printf("    EF2 glass: %d panes in the path, %d far outside it\n", near, far);
            check(far == 0, "a tornado breaks no windows a block past its path", double(far));
        }
        float standing = 1.0f;
        for (const LiveStructure& l : wd.structures())
            if (l.structure->spec().id == walkup.l.seed)
                standing = l.structure->standingFraction();
        std::printf("    EF2 over the walk-up: %.0f%% still standing\n", standing * 100.0f);
        check(standing < 0.97f && standing > 0.5f, "EF2 takes the roof off but leaves the walls", standing);
        for (int k = 0; k < 4; ++k) {
            wd.windDamage(c + glm::vec3(10.0f, 0.0f, 0.0f), 40.0f, 85.0f);
            for (int i = 0; i < 60 * 3; ++i)
                wx.update(idle, Simulation::kStep);
        }
        float after = 1.0f;
        for (const LiveStructure& l : wd.structures())
            if (l.structure->spec().id == walkup.l.seed)
                after = l.structure->standingFraction();
        std::printf("    then EF4 (85 m/s) for 12 s: %.0f%% still standing\n", after * 100.0f);
        check(after < standing * 0.7f, "EF4 brings the walls down", after);
    }

    // Windows on every building (GlassSystem).
    {
        std::printf("Glass:\n");
        // A shop or office building near the middle of town (not one of the breakable ones the tests above blew up).
        std::vector<WindowPane> panes;
        Found gl;
        const int nb = w.blocksPerSide();
        for (int r = 0; r < nb && gl.lot < 0; ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r && gl.lot < 0; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r && gl.lot < 0; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 0 || bz < 0 || bx >= nb || bz >= nb ||
                        w.blockKind(bx, bz) != BlockKind::Urban)
                        continue;
                    const BlockPlan plan = w.planBlock(bx, bz);
                    for (size_t i = 0; i < plan.lots.size() && gl.lot < 0; ++i) {
                        if (plan.lots[i].house || breakableBuilding(plan, plan.lots[i], kerb, nullptr))
                            continue;
                        windowPanes(plan, plan.lots[i], kerb, panes);
                        if (panes.size() > 20) {
                            gl.bx = bx;
                            gl.bz = bz;
                            gl.lot = int(i);
                            gl.l = plan.lots[i];
                            gl.plan = plan;
                        }
                    }
                }
        check(panes.size() > 20, "a city building's windows are found as panes", double(panes.size()));
        if (!panes.empty()) {
            const WindowPane& p = panes[0];
            const glm::vec3 c = (p.corner[0] + p.corner[2]) * 0.5f;
            const float front = GlassSystem::loadOn(p, c + p.normal * 10.0f, 1.0f);
            const float back = GlassSystem::loadOn(p, c - p.normal * 10.0f, 1.0f);
            check(front > back * 3.0f, "a pane facing the blast takes far more than one behind its building", front / std::max(back, 1e-3f));
            float lo = 99.0f, hi = 0.0f;
            for (size_t i = 0; i < panes.size(); ++i) {
                lo = std::min(lo, GlassSystem::strengthOf(panes[i], gl.l.seed, i));
                hi = std::max(hi, GlassSystem::strengthOf(panes[i], gl.l.seed, i));
            }
            std::printf("    %zu panes, they fail between %.1f and %.1f kPa\n", panes.size(), lo, hi);
            check(lo >= 1.5f && hi <= 11.0f && hi > lo + 1.0f, "window glass fails at a spread of a few kPa", hi - lo);
            {
                // Painted rooms behind the glass (interior mapping): the panes hold (Sunday night playtest).
                GlassSystem fake(world);
                const int shotThrough = fake.strike(c, 0.04f, c + p.normal * 20.0f);
                fake.blast(c + p.normal * 12.0f + glm::vec3(0.0f, -c.y + kerb + 0.5f, 0.0f), chargeForRadius(9.0f));
                for (int k = 0; k < 120; ++k)
                    fake.step(1.0f / 60.0f, c);
                check(shotThrough == 0 && fake.brokenPanes() == 0, "windows with painted rooms behind them don't break or vanish",
                      double(fake.brokenPanes() + shotThrough));
            }
            GlassSystem::fakeRoomsBreak = true; // (the glass model itself, below)
            GlassSystem gs(world);
            // A 2.5 kg charge going off 12 m out from the facade.
            gs.blast(c + p.normal * 12.0f + glm::vec3(0.0f, -c.y + kerb + 0.5f, 0.0f), chargeForRadius(9.0f));
            int steps = 0;
            double worst = 0.0;
            while (gs.busy() && steps < 600) {
                const auto t0 = std::chrono::steady_clock::now();
                gs.step(1.0f / 60.0f, c);
                worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                ++steps;
            }
            const int broken = gs.brokenPanes();
            std::printf("    a 2.5 kg charge 12 m out: %d panes broken around it in %d steps, worst step %.2f ms\n", broken, steps, worst);
            check(broken > 3, "a charge across the street blows windows in", double(broken));
            check(gs.takeBreaks().size() >= 1, "...and says where (sound, falling glass)", 1.0);
            std::ostringstream out;
            gs.save(out);
            GlassSystem loaded(world);
            std::istringstream in(out.str());
            std::string line;
            while (std::getline(in, line))
                loaded.loadLine(line);
            check(loaded.brokenPanes() == broken, "broken windows are saved and loaded", double(loaded.brokenPanes()));
            const glm::vec3 far = c + glm::vec3(500.0f, 0.0f, 0.0f);
            gs.step(GlassSystem::kBoardAfter + 5.0f, c); // watched: nothing changes close by
            auto boardedNear = [&](bool nearOnly) {
                int b = 0;
                for (const auto& kv : gs.lots()) {
                    const glm::vec3 d = kv.second->centre - c;
                    if (nearOnly && glm::length(glm::vec2(d.x, d.z)) >= GlassSystem::kOutOfSight)
                        continue;
                    for (PaneState st : kv.second->state)
                        b += st == PaneState::Boarded ? 1 : 0;
                }
                return b;
            };
            check(boardedNear(true) == 0, "nobody boards up windows while you watch", double(boardedNear(true)));
            gs.step(1.0f, far);
            check(boardedNear(false) == broken, "out of sight, the holes are boarded up", double(boardedNear(false)));
            gs.step(GlassSystem::kGlazeAfter, far);
            check(gs.brokenPanes() == 0, "and later the glass is put back", double(gs.brokenPanes()));
            // A car bomb downtown-size charge: lots of glass, still within the frame budget. As in the
            // game: panes built on a worker ahead of the front, steps paced at 60 frames a second.
            const glm::vec3 bomb = c + p.normal * 20.0f + glm::vec3(0.0f, -c.y + kerb + 0.8f, 0.0f);
            GlassSystem big(world);
            big.buildInBackground(true);
            big.blast(bomb, 200.0f);
            steps = 0;
            worst = 0.0;
            auto frame = std::chrono::steady_clock::now();
            while (big.busy() && steps < 1200) {
                const auto t0 = std::chrono::steady_clock::now();
                big.step(1.0f / 60.0f, c);
                worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                ++steps;
                frame += std::chrono::microseconds(16667);
                std::this_thread::sleep_until(frame);
            }
            std::printf("    a 200 kg car bomb: %d panes on %zu lots in %.1f s, worst step %.2f ms\n", big.brokenPanes(), big.lots().size(),
                        float(steps) / 60.0f, worst);
            check(big.brokenPanes() > broken * 4, "a car bomb blows out windows for blocks", double(big.brokenPanes()));
            // Under 1 ms alone on the cloud CPU; shared CI runners run slower and in bursts, so this only catches a real stall.
            check(worst < 30.0, "without a stall (worst step under 30 ms, ~1 ms on an idle cloud CPU)", worst);
            check(!big.busy() && steps < 600, "and the front gets through the city in under 10 s", float(steps) / 60.0f);
            // Built in the step instead (tests, headless runs): the very same windows go.
            GlassSystem inStep(world);
            inStep.blast(bomb, 200.0f);
            for (int k = 0; k < 1200 && inStep.busy(); ++k)
                inStep.step(1.0f / 60.0f, c);
            check(inStep.brokenPanes() == big.brokenPanes(), "the same panes break with or without the worker", double(inStep.brokenPanes()));
            // One round through one window; a miss in front of the building; a car into the shop front.
            GlassSystem shot(world);
            const WindowPane& q = panes[panes.size() / 2];
            const glm::vec3 qc = (q.corner[0] + q.corner[2]) * 0.5f;
            const int one = shot.strike(qc - q.normal * 0.02f, 0.04f, qc + q.normal * 25.0f);
            check(one == 1 && shot.brokenPanes() == 1, "a bullet through a window breaks that pane and no other", double(one));
            check(shot.strike(qc + q.normal * 2.0f, 0.04f, qc + q.normal * 25.0f) == 0, "a round passing in front breaks nothing", 0.0);
            check(shot.strike(qc - q.normal * 0.02f, 0.04f, qc) == 0, "a second round through the same hole breaks nothing new", 0.0);
            size_t low = 0;
            for (size_t i = 0; i < panes.size(); ++i)
                if (std::min(panes[i].corner[0].y, panes[i].corner[3].y) < std::min(panes[low].corner[0].y, panes[low].corner[3].y))
                    low = i;
            const WindowPane& sf = panes[low];
            const glm::vec3 bottom = (sf.corner[0] + sf.corner[1]) * 0.5f;
            const float lowest = std::min(sf.corner[0].y, sf.corner[3].y) - kerb;
            std::printf("    lowest pane %.2f m off the kerb\n", lowest);
            if (lowest < 1.2f) {
                const int car = shot.strike(glm::vec3(bottom.x, kerb + 0.9f, bottom.z) + sf.normal * 0.3f, 1.3f, bottom + sf.normal * 3.0f);
                check(car >= 1, "a car into the shop front takes the glass out", double(car));
            }
        }
    }

    // Bridges and the El coming down (Spans).
    {
        std::printf("Bridges and the El:\n");
        // Two bridge strips (different bridges) and an El strip over a street, nearest the middle.
        struct Strip {
            int axis = 0, line = 0, i = 0;
        };
        std::vector<Strip> bridges;
        Strip el{};
        bool haveEl = false;
        const int nb = w.blocksPerSide();
        for (int r = 0; r < nb && (bridges.size() < 2 || !haveEl); ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 1 || bz < 1 || bx >= nb - 1 || bz >= nb - 1)
                        continue;
                    for (int ax = 0; ax < 2; ++ax) {
                        const int ln = ax == 0 ? bz : bx, k = ax == 0 ? bx : bz;
                        const RoadKind kind = ax == 0 ? w.roadX(k, ln) : w.roadZ(ln, k);
                        const bool isEl = ax == 0 ? w.elX(k, ln) : w.elZ(ln, k);
                        if (kind == RoadKind::Bridge && !isEl && bridges.size() < 2) {
                            bool far = true; // a different bridge: not next to the first
                            for (const Strip& b : bridges)
                                far = far && (b.axis != ax || b.line != ln || std::abs(b.i - k) > 3);
                            if (far)
                                bridges.push_back({ax, ln, k});
                        }
                        if (kind == RoadKind::Street && isEl && !haveEl && !elStationAt(w, ax == 0 ? k : ln, ax == 0 ? ln : k, ax)) {
                            el = {ax, ln, k};
                            haveEl = true;
                        }
                    }
                }
        check(bridges.size() == 2, "the city has bridges", double(bridges.size()));
        check(haveEl, "and the El over its streets", double(haveEl));
        if (bridges.size() == 2 && haveEl) {
            redline::physics::PhysicsWorld physics;
            // The ground under everything (the city's own collision isn't loaded here).
            JPH::Ref<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(20000.0f, 1.0f, 20000.0f));
            SpanSystem spans(physics, world);
            auto stripMid = [&](const Strip& st, float y) {
                Span probe;
                probe.axis = st.axis;
                glm::vec2 lo, hi;
                const glm::vec2 o = w.origin();
                const float p = w.pitch(), rw = w.roadWidth();
                if (st.axis == 0) {
                    lo = o + glm::vec2(float(st.i) * p + rw, float(st.line) * p);
                    hi = o + glm::vec2(float(st.i + 1) * p, float(st.line) * p + rw);
                } else {
                    lo = o + glm::vec2(float(st.line) * p, float(st.i) * p + rw);
                    hi = o + glm::vec2(float(st.line) * p + rw, float(st.i + 1) * p);
                }
                probe.lo = lo;
                probe.hi = hi;
                return probe.toWorld({0.0f, y, 0.0f});
            };
            const Strip& b0 = bridges[0];
            const float deck0 = b0.axis == 0 ? w.bridgeDeckX(b0.i, b0.line) : w.bridgeDeckZ(b0.line, b0.i);
            const glm::vec3 onDeck = stripMid(b0, deck0 + 0.05f) + glm::vec3(3.0f, 0.0f, 3.0f) * 0.0f;
            const float bed0 = w.island().heightAt({onDeck.x, onDeck.z});
            physics.addStatic(floor.GetPtr(), {onDeck.x, deck0 - 8.0f, onDeck.z}); // a river bed 7 m down
            std::printf("    bridge %d %d %d: deck %.1f m, bed %.1f m\n", b0.axis, b0.line, b0.i, double(deck0), double(bed0));

            spans.blast(onDeck, kGrenadeKg, true);
            const Span* s0 = spans.span(spanId(b0.axis, b0.line, b0.i));
            check(!s0 || s0->deckDamage < 0.05f, "a grenade on a bridge deck barely scratches the steel", s0 ? double(s0->deckDamage) : 0.0);
            int stickies = 0;
            while (stickies < 20 && (b0.axis == 0 ? w.roadX(b0.i, b0.line) : w.roadZ(b0.line, b0.i)) == RoadKind::Bridge) {
                spans.blast(onDeck, kStickyKg, true);
                ++stickies;
            }
            std::printf("    sticky bombs to drop the deck: %d\n", stickies);
            check(stickies >= 3 && stickies <= 6, "3-6 sticky bombs on the deck bring a bridge down", double(stickies));
            s0 = spans.span(spanId(b0.axis, b0.line, b0.i));
            check(s0 && s0->state == Span::State::Falling && s0->deckDown, "the deck is falling", 1.0);
            check((b0.axis == 0 ? w.roadX(b0.i, b0.line) : w.roadZ(b0.line, b0.i)) == RoadKind::None,
                  "the city sees the gap (no road there for meshes, collision, traffic)", 0.0);
            {
                const Heading h = b0.axis == 0 ? Heading::PosX : Heading::PosZ;
                const int lx = b0.axis == 0 ? b0.i : b0.line, lz = b0.axis == 0 ? b0.line : b0.i;
                check(streets::roadFrom(w, lx, lz, h) == RoadKind::None, "no car turns onto it", 0.0);
            }
            check(!spans.takeChunkRebuilds().empty(), "its chunks are rebuilt", 1.0);
            bool snapped = false, collapse = false;
            for (const DestructionEvent& e : spans.takeEvents()) {
                snapped = snapped || e.kind == DestructionEvent::Kind::SteelSnap;
                collapse = collapse || e.kind == DestructionEvent::Kind::Collapse;
            }
            check(snapped && collapse, "with a snap of steel and a collapse (sound, dust)", double(snapped + collapse));
            const size_t pieces = s0->pieces.size();
            check(pieces >= 2, "the deck breaks into pieces (two halves and lumps of slab, or the whole deck)", double(pieces));
            float dummyDamage = 0.0f;
            glm::vec3 dummyPush(0.0f);
            int steps = 0;
            for (; steps < 60 * 32 && spans.span(s0->id)->state == Span::State::Falling; ++steps) {
                physics.step(1.0f / 60.0f);
                spans.step(1.0f / 60.0f, nullptr, onDeck + glm::vec3(500.0f, 0.0f, 0.0f), dummyDamage, dummyPush);
            }
            s0 = spans.span(spanId(b0.axis, b0.line, b0.i));
            float lowest = 1e9f;
            for (const SpanPiece& p : s0->pieces)
                if (p.kind == SpanPiece::Kind::Deck)
                    lowest = std::min(lowest, (p.position + p.rotation * glm::vec3(0.0f, deck0 - 1.0f, 0.0f)).y);
            std::printf("    settled after %.1f s, the deck's middle now %.1f m (was %.1f)\n", double(steps) / 60.0, double(lowest), double(deck0 - 1.0f));
            check(s0->state == Span::State::Down, "it comes to rest (static ruins)", double(steps) / 60.0);
            check(lowest < deck0 - 2.5f, "the deck lies down in the gap", double(lowest));
            check(s0->ruins.size() == s0->pieces.size(), "every piece is a static ruin for cars and people", double(s0->ruins.size()));
            bool landed = false;
            for (const DestructionEvent& e : spans.takeEvents())
                landed = landed || e.kind == DestructionEvent::Kind::Land || e.kind == DestructionEvent::Kind::Splash;
            check(landed, "it lands with a thud or a splash", double(landed));
            check(!SpansView::pieceMesh(s0->pieces.front()).indices.empty(), "pieces draw (torn ends and all)", 1.0);

            // Saves.
            std::ostringstream saved;
            spans.save(saved);
            spans.clear();
            check((b0.axis == 0 ? w.roadX(b0.i, b0.line) : w.roadZ(b0.line, b0.i)) == RoadKind::Bridge, "clear() puts the bridge back", 0.0);
            {
                std::istringstream in(saved.str());
                std::string line;
                while (std::getline(in, line))
                    spans.loadLine(line);
            }
            const Span* l0 = spans.span(spanId(b0.axis, b0.line, b0.i));
            check(l0 && l0->state == Span::State::Down && l0->pieces.size() == pieces && l0->ruins.size() == pieces,
                  "a save brings the ruin back where it lay", l0 ? double(l0->pieces.size()) : 0.0);
            check((b0.axis == 0 ? w.roadX(b0.i, b0.line) : w.roadZ(b0.line, b0.i)) == RoadKind::None, "and the gap with it", 0.0);
            spans.clearRuin(l0->id);
            check(spans.span(l0->id)->ruins.empty(), "construction hauls the wreck out", 0.0);
            spans.restore(l0->id);
            check(!spans.span(spanId(b0.axis, b0.line, b0.i)) &&
                      (b0.axis == 0 ? w.roadX(b0.i, b0.line) : w.roadZ(b0.line, b0.i)) == RoadKind::Bridge,
                  "and the rebuilt bridge carries again", 1.0);
            spans.takeEvents();

            // A car bomb on another bridge: down at once.
            const Strip& b1 = bridges[1];
            const float deck1 = b1.axis == 0 ? w.bridgeDeckX(b1.i, b1.line) : w.bridgeDeckZ(b1.line, b1.i);
            spans.blast(stripMid(b1, deck1 + 0.6f), 20.0f, true);
            check((b1.axis == 0 ? w.roadX(b1.i, b1.line) : w.roadZ(b1.line, b1.i)) == RoadKind::None, "a 20 kg car bomb on a deck drops it", 0.0);
            // A burning car (a fuel fireball, ~2.6 kg) on it: steel shrugs it off.
            spans.clear();
            spans.blast(stripMid(b1, deck1 + 0.6f), chargeForRadius(9.0f), false);
            const Span* s1 = spans.span(spanId(b1.axis, b1.line, b1.i));
            check(!s1 || s1->deckDamage < 0.25f, "a car going up on a bridge doesn't drop it", s1 ? double(s1->deckDamage) : 0.0);
            spans.clear();

            // The El: columns at the kerbs every 16 m.
            Span elProbe;
            elProbe.axis = el.axis;
            {
                const glm::vec3 m = stripMid(el, 0.0f);
                elProbe.lo = glm::vec2(m.x, m.z) - (el.axis == 0 ? glm::vec2(32.0f, 7.0f) : glm::vec2(7.0f, 32.0f));
                elProbe.hi = glm::vec2(m.x, m.z) + (el.axis == 0 ? glm::vec2(32.0f, 7.0f) : glm::vec2(7.0f, 32.0f));
            }
            const float L = 64.0f;
            const glm::vec3 column = elProbe.toWorld({elBentAt(-L * 0.5f, 1), 0.3f, kElColumnOffset - 0.3f});
            physics.addStatic(floor.GetPtr(), {column.x, -1.0f, column.z});
            spans.blast(column, kStickyKg, true);
            const uint8_t afterOne = el.axis == 0 ? w.elBentsDown(0, el.line, el.i) : w.elBentsDown(1, el.line, el.i);
            check(afterOne == 0, "one sticky bomb on an El column doesn't cut it", double(afterOne));
            spans.blast(column, kStickyKg, true);
            const uint8_t afterTwo = el.axis == 0 ? w.elBentsDown(0, el.line, el.i) : w.elBentsDown(1, el.line, el.i);
            check(afterTwo == 0x02, "two do: that bent is down", double(afterTwo));
            check(el.axis == 0 ? w.closedX(el.i, el.line) : w.closedZ(el.line, el.i), "the street under it is closed to traffic", 1.0);
            const Span* se = spans.span(spanId(el.axis, el.line, el.i));
            int elSpans = 0, columns = 0, girders = 0, hinged = 0;
            for (const SpanPiece& p : se->pieces) {
                elSpans += p.kind == SpanPiece::Kind::ElSpan;
                columns += p.kind == SpanPiece::Kind::Column;
                girders += p.kind == SpanPiece::Kind::CrossGirder;
                hinged += p.hinge != nullptr;
            }
            check(elSpans == 2 && columns == 2 && girders == 1, "the spans either side, both columns and the cross girder come down",
                  double(elSpans * 100 + columns * 10 + girders));
            check(hinged == 2, "each span swinging down on its seat at the far bent", double(hinged));
            float elLowest = 1e9f;
            for (int k = 0; k < 60 * 30 && spans.span(se->id)->state == Span::State::Falling; ++k) {
                physics.step(1.0f / 60.0f);
                spans.step(1.0f / 60.0f, nullptr, column + glm::vec3(500.0f, 0.0f, 0.0f), dummyDamage, dummyPush);
            }
            se = spans.span(spanId(el.axis, el.line, el.i));
            for (const SpanPiece& p : se->pieces)
                if (p.kind == SpanPiece::Kind::ElSpan) {
                    const float h = (p.a1 - p.a0) * 0.5f;
                    for (float a : {-h, h})
                        elLowest = std::min(elLowest, (p.position + p.rotation * glm::vec3(a, 6.4f, 0.0f)).y);
                }
            std::printf("    the El's spans: torn ends down to %.1f m\n", double(elLowest));
            check(se->state == Span::State::Down && elLowest < 1.5f, "the torn ends lie in the street", double(elLowest));
            // A car into another column at 108 km/h: dented. A loaded semi at 72 km/h: it goes.
            const glm::vec3 col2 = elProbe.toWorld({elBentAt(-L * 0.5f, 3), 0.8f, -kElColumnOffset + 0.4f});
            spans.carImpact(col2, 30.0f, 1500.0f, glm::vec3(1, 0, 0));
            check(!((el.axis == 0 ? w.elBentsDown(0, el.line, el.i) : w.elBentsDown(1, el.line, el.i)) & 0x08),
                  "a car at 108 km/h dents an El column", 0.0);
            spans.carImpact(col2, 20.0f, 15000.0f, glm::vec3(1, 0, 0));
            check(((el.axis == 0 ? w.elBentsDown(0, el.line, el.i) : w.elBentsDown(1, el.line, el.i)) & 0x08) != 0,
                  "a loaded semi at 72 km/h knocks it out", 1.0);
            spans.clear();
            check(!w.anySpansDown(), "clear() stands everything back up", 0.0);
        }
    }

    // Street furniture knocked over by cars (PropKnocks).
    {
        std::printf("Street furniture:\n");
        StreetProp meter{}, lamp{};
        bool haveMeter = false, haveLamp = false;
        const int nb = w.blocksPerSide();
        for (int r = 0; r < nb && !(haveMeter && haveLamp); ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 0 || bz < 0 || bx >= nb || bz >= nb)
                        continue;
                    std::vector<StreetProp> props;
                    streetPropsForBlock(w, bx, bz, props);
                    for (const StreetProp& p : props) {
                        if (!haveMeter && p.kind == StreetPropKind::ParkingMeter) {
                            meter = p;
                            haveMeter = true;
                        }
                        if (!haveLamp && p.kind == StreetPropKind::Lamp) {
                            lamp = p;
                            haveLamp = true;
                        }
                    }
                }
        check(haveMeter && haveLamp, "parking meters and lamp posts line the streets", double(haveMeter + haveLamp));
        if (haveMeter && haveLamp) {
            redline::physics::PhysicsWorld physics;
            PropKnocks knocks(world, physics);
            auto car = [](const StreetProp& p, float speed) {
                PropKnocker k;
                k.rotation = glm::angleAxis(0.0f, glm::vec3(0, 1, 0)); // facing +z
                k.position = p.position - glm::vec3(0.0f, 0.0f, 2.0f);  // its bumper on the post
                k.velocity = {0.0f, 0.0f, speed};
                return k;
            };
            knocks.step(1.0f / 60.0f, {car(meter, 1.5f)}, meter.position);
            check(knocks.knocked().empty(), "nudged at walking pace, a meter stays put", double(knocks.knocked().size()));
            knocks.step(1.0f / 60.0f, {car(meter, 6.0f)}, meter.position);
            check(knocks.knocked().size() == 1 && streetPropKnocked(meter), "hit at 20 km/h, the meter snaps off its base", double(knocks.knocked().size()));
            check(knocks.takeEvents().size() == 1, "...with a clang (an event for the sound)", 1.0);
            check(knocks.takeCollisionRebuilds().empty(), "meters were never solid: no collision to rebuild", 0.0);
            knocks.step(1.0f / 60.0f, {car(lamp, 6.0f)}, lamp.position);
            check(!streetPropKnocked(lamp), "a lamp post stops a car at 20 km/h", 0.0);
            knocks.step(1.0f / 60.0f, {car(lamp, 13.0f)}, lamp.position);
            check(streetPropKnocked(lamp), "at 45 km/h the lamp post's breakaway base goes", 1.0);
            check(knocks.takeCollisionRebuilds().size() == 1, "and its box leaves the chunk's collision", 1.0);
            glm::vec3 lo, hi;
            streetPropCollider(lamp, lo, hi);
            const glm::vec3 from = knocks.knocked().back().position;
            for (int i = 0; i < 60; ++i) {
                physics.step(1.0f / 60.0f);
                knocks.step(1.0f / 60.0f, {}, lamp.position);
            }
            const KnockedProp& thrown = knocks.knocked().back();
            const float moved = glm::length(thrown.position - from);
            const float tipped = glm::degrees(std::acos(std::clamp((thrown.rotation * glm::vec3(0, 1, 0)).y, -1.0f, 1.0f)));
            std::printf("    the lamp post a second later: %.1f m on, tipped %.0f degrees\n", moved, tipped);
            check(moved > 3.0f && tipped > 20.0f, "it's thrown on ahead of the car and topples", moved);
            for (int i = 0; i < 60 * 31; ++i)
                knocks.step(1.0f / 60.0f, {}, lamp.position);
            check(thrown.body.IsInvalid(), "once it's done moving it gives up its body (lies there, drawn only)", 1.0);
            knocks.step(PropKnocks::kPutBackAfter - 5.0f, {}, lamp.position + glm::vec3(1000.0f, 0.0f, 0.0f));
            check(knocks.knocked().size() == 2, "not put back in under ten minutes", double(knocks.knocked().size()));
            knocks.step(10.0f, {}, lamp.position + glm::vec3(1000.0f, 0.0f, 0.0f));
            check(knocks.knocked().empty() && !streetPropKnocked(lamp) && !streetPropKnocked(meter),
                  "out of sight long enough, the city puts them back", double(knocks.knocked().size()));
            check(knocks.takeCollisionRebuilds().size() == 1, "the lamp post's collision comes back with it", 1.0);
        }
    }

    // A house fire: the fire department is called, comes and puts it out.
    // (A plain fire near a firehouse is out before flashover: tested above with BuildingFire.)
    {
        Simulation fire(world); // with traffic and people: the engines drive in from the firehouse
        fire.city().scheduledRuns = false; // (no school bus or landscapers' rig in the engines' way: not what's checked here)
        fire.dropPlayerAt(mid.x, house.l.z0 - 9.0f, 0.0f);
        for (int i = 0; i < 20; ++i)
            fire.update(idle, Simulation::kStep);
        DestructionSystem& fd = fire.destruction();
        fd.fireTimeScale = 3.0f; // flashover in ~1.5 min instead of ~4
        // Arson: petrol through the front room. It's going before anyone calls.
        check(fire.setNearestBuildingOnFire(30.0f, true), "petrol and a match set the house alight", 1.0);
        float calledAt = -1.0f, engineAt = -1.0f, hoseAt = -1.0f, outAt = -1.0f;
        int maxAlarm = 0, maxEngines = 0;
        bool saved = false;
        for (int i = 0; i < 60 * 60 * 9 && outAt < 0.0f; ++i) {
            fire.update(idle, Simulation::kStep);
            const float t = float(i) * Simulation::kStep;
            const auto sites = fd.fireSites();
            for (const FireSite& f : sites)
                maxAlarm = std::max(maxAlarm, f.alarm);
            int engines = 0, onScene = 0;
            for (const auto& u : fire.services().units())
                if (u->kind == UnitKind::FireEngine) {
                    ++engines;
                    onScene += u->phase == ServiceUnit::Phase::OnScene ? 1 : 0;
                }
            maxEngines = std::max(maxEngines, engines);
            for (const Incident& inc : fire.services().incidents())
                if (inc.structureFire && calledAt < 0.0f)
                    calledAt = t;
            if (onScene && engineAt < 0.0f)
                engineAt = t;
            if (!saved && !sites.empty() && sites[0].alarm >= 2) {
                std::ostringstream os;
                fd.save(os);
                saved = os.str().find("burn ") != std::string::npos;
            }
            if (engineAt > 0.0f && hoseAt < 0.0f) {
                for (const auto& u : fire.services().units())
                    for (uint32_t id : u->crew)
                        if (const Pedestrian* m = fire.pedestrians().find(id))
                            if (m->orders.action == Pedestrian::Action::Hose)
                                hoseAt = t;
            }
            if (calledAt > 0.0f && !sites.empty() && !sites[0].burning)
                outAt = t;
        }
        const float standing = fd.structures().empty() ? 1.0f : fd.structures()[0].structure->standingFraction();
        std::printf("    house fire: called in at %.0f s, engines %d (alarm %d), first on scene %.0f s, hoses %.0f s, out %.0f s, standing %.2f\n",
                    calledAt, maxEngines, maxAlarm, engineAt, hoseAt, outAt, standing);
        check(calledAt > 0.0f, "someone calls it in", calledAt);
        check(maxEngines >= 2, "fire showing: struck to a still and box, more than one engine", maxEngines);
        check(engineAt > 0.0f, "an engine gets there", engineAt);
        check(hoseAt > 0.0f, "the crew put water on it", hoseAt);
        check(outAt > 0.0f, "they put it out", outAt);
        check(standing > 0.5f, "and most of the house is still standing", standing);
        check(saved, "a burning building saves its fire", 1.0);
    }

    // ---- Gas stations (fuel/) ------------------------------------------------
    {
        using namespace sandbox::fuel;
        const auto& sites = w.fuelSites();
        check(sites.size() >= 3, "Shy Town has gas stations", double(sites.size()));
        int bulkSite = -1, plainSite = -1;
        bool sane = true;
        for (size_t i = 0; i < sites.size(); ++i) {
            const ForecourtLayout L = forecourtLayout(sites[i]);
            if (L.bulkTank && bulkSite < 0)
                bulkSite = int(i);
            if (!L.bulkTank && plainSite < 0)
                plainSite = int(i);
            sane = sane && L.dispensers.size() >= 2 && L.tanks.size() >= 2 && L.propaneCylinders > 0;
            for (const glm::vec3& d : L.dispensers) {
                const bool ok = std::abs(d.x) < L.half.x && std::abs(d.z) < L.half.y && d.x > L.canopyMin.x && d.x < L.canopyMax.x &&
                                d.z > L.canopyMin.z && d.z < L.canopyMax.z;
                if (!ok && sane)
                    std::printf("    %s: pump at %.1f %.1f, plot half %.1f %.1f, canopy %.1f..%.1f x %.1f..%.1f, %d pumps %d tanks\n",
                                sites[i].name.c_str(), d.x, d.z, L.half.x, L.half.y, L.canopyMin.x, L.canopyMax.x, L.canopyMin.z,
                                L.canopyMax.z, int(L.dispensers.size()), int(L.tanks.size()));
                sane = sane && ok;
            }
        }
        check(sane, "every station has pumps under its canopy, buried tanks and a propane cage", 1.0);
        check(plainSite >= 0 && bulkSite >= 0, "some stations also have a bulk propane tank, most don't", double(bulkSite));
        if (plainSite >= 0) {
            const FuelSite& site = sites[size_t(plainSite)];
            const ForecourtLayout L = forecourtLayout(site);
            auto at = [&](const glm::vec3& local) { return forecourtToWorld(w, site, local); };
            auto has = [](const std::vector<FuelEvent>& ev, FuelEvent::Kind k) {
                return std::any_of(ev.begin(), ev.end(), [k](const FuelEvent& e) { return e.kind == k; });
            };
            // Shooting a pump: no spark, no bang.
            {
                FuelSystem f(w);
                for (int i = 0; i < 30; ++i)
                    f.bulletHit(at(L.dispensers[0] + glm::vec3(0.0f, 1.0f + 0.02f * float(i), 0.0f)), 28.0f);
                std::vector<FuelEvent> ev;
                for (int i = 0; i < 600; ++i) {
                    f.step(0.1f);
                    for (const FuelEvent& e : f.takeEvents())
                        ev.push_back(e);
                }
                check(f.takeBlasts().empty() && !has(ev, FuelEvent::Kind::Ignite) && f.fireSites().empty(),
                      "30 rounds into a pump: no fire, no explosion", double(ev.size()));
            }
            // A car taking a pump out: the shear valve, a spill.
            {
                FuelSystem f(w);
                f.carImpact(at(L.dispensers[1] + glm::vec3(0.0f, 0.5f, 0.0f)), 15.0f);
                std::vector<FuelEvent> ev = f.takeEvents();
                for (int i = 0; i < 100; ++i)
                    f.step(0.1f);
                float litres = 0.0f;
                for (const Pool& p : f.stations().empty() ? std::vector<Pool>{} : f.stations()[0].pools)
                    litres += p.litres;
                check(has(ev, FuelEvent::Kind::PumpBroken) && litres > 5.0f, "a car through a pump: it breaks and fuel spills", litres);
            }
            // The pool fire, and how it escalates when nobody comes.
            {
                FuelSystem f(w);
                const int st = f.pumpFireNear(at(L.dispensers[0]), 5.0f);
                check(st == plainSite, "a pump knocked over and lit", double(st));
                float area = 0.0f, height = 0.0f;
                for (int i = 0; i < 300; ++i)
                    f.step(0.1f);
                const sandbox::fuel::Station& s = f.stations()[0];
                const Pool* big = nullptr;
                for (const Pool& p : s.pools)
                    if (p.burning && (!big || p.area() > big->area()))
                        big = &p;
                if (big) {
                    area = big->area();
                    height = big->flameHeight();
                }
                std::printf("    pool fire after 30 s: %.0f m2, flames %.1f m\n", area, height);
                check(area > 10.0f && area < 400.0f, "the spill spreads into a pool fire", area);
                check(height > 3.0f && height < 16.0f, "flames a few metres high (Heskestad)", height);
                const glm::vec3 c = big ? at(big->centre) : at(glm::vec3(0.0f));
                const float r = big ? big->radius() : 1.0f;
                const float qNear = f.heatAt(c + glm::vec3(r + 3.0f, 1.0f, 0.0f)), qFar = f.heatAt(c + glm::vec3(r + 60.0f, 1.0f, 0.0f));
                std::printf("    radiant heat: %.1f kW/m2 3 m from the edge, %.2f at 60 m\n", qNear, qFar);
                check(qNear > 5.0f, "3 m from the flames: too hot to stand (>5 kW/m2)", qNear);
                check(qFar < 1.6f, "60 m away: safe (<1.6 kW/m2)", qFar);
                check(!f.fireSites().empty() && f.fireSites()[0].alarm >= 1, "the fire department can see it", 1.0);
                std::vector<FuelEvent> ev;
                bool canopy = false, bleveSeen = false;
                int vented = 0, rockets = 0;
                float outAt = -1.0f;
                for (int i = 0; i < 10 * 60 * 40 && outAt < 0.0f; ++i) {
                    f.step(0.1f);
                    for (const FuelEvent& e : f.takeEvents()) {
                        ev.push_back(e);
                        vented += e.kind == FuelEvent::Kind::Venting;
                        rockets += e.kind == FuelEvent::Kind::CylinderRocket;
                        bleveSeen = bleveSeen || e.kind == FuelEvent::Kind::Bleve;
                        if (e.kind == FuelEvent::Kind::Out)
                            outAt = float(i) * 0.1f;
                    }
                    canopy = canopy || f.stations()[0].canopyDown;
                    f.takeBlasts();
                }
                std::printf("    left to burn: shut off %d, cylinders venting %d, rocketing %d, canopy %s, out after %.0f s\n",
                            int(has(ev, FuelEvent::Kind::Shutoff)), vented, rockets, canopy ? "down" : "up", outAt);
                check(has(ev, FuelEvent::Kind::Shutoff), "the clerk hits the emergency stop", 1.0);
                check(!bleveSeen, "the buried tanks don't explode", 1.0);
                check(outAt > 0.0f, "with the pumps off it burns out", outAt);
                // A burnt-out station saves and loads.
                std::ostringstream os;
                f.save(os);
                FuelSystem g(w);
                std::istringstream is(os.str());
                std::string line;
                while (std::getline(is, line))
                    g.loadLine(line);
                bool same = g.stations().size() == 1;
                if (same) {
                    const sandbox::fuel::Station& a = f.stations()[0];
                    const sandbox::fuel::Station& b = g.stations()[0];
                    same = a.canopyDown == b.canopyDown && a.kioskBurnt == b.kioskBurnt;
                    for (size_t i = 0; i < a.dispensers.size(); ++i)
                        same = same && a.dispensers[i].burnt == b.dispensers[i].burnt;
                    for (size_t i = 0; i < a.cylinders.size(); ++i)
                        same = same && a.cylinders[i].gone == b.cylinders[i].gone;
                    same = same && b.alarm == 0 && b.pools.empty();
                }
                check(same, "the burnt-out station saves and loads (and isn't burning again)", double(os.str().size()));
            }
        }
        // A car burning against the propane cage: the relief valves open, the jets light, some cylinders rocket.
        if (plainSite >= 0) {
            const FuelSite& site = sites[size_t(plainSite)];
            const ForecourtLayout L = forecourtLayout(site);
            FuelSystem f(w);
            const glm::vec3 cage = forecourtToWorld(w, site, L.propaneCage);
            float ventAt = -1.0f, jetAt = -1.0f;
            int rockets = 0;
            for (int i = 0; i < 10 * 60 * 8; ++i) {
                if (i % 10 == 0 && i < 10 * 60 * 6)
                    f.flameAt(cage, 1.5f);
                f.step(0.1f);
                for (const FuelEvent& e : f.takeEvents()) {
                    if (e.kind == FuelEvent::Kind::Venting && ventAt < 0.0f)
                        ventAt = float(i) * 0.1f;
                    if (e.kind == FuelEvent::Kind::JetFire && jetAt < 0.0f)
                        jetAt = float(i) * 0.1f;
                    rockets += e.kind == FuelEvent::Kind::CylinderRocket;
                }
                f.takeBlasts();
            }
            std::printf("    car burning against the propane cage: first relief valve %.0f s, lit %.0f s, %d of %d cylinders rocketed\n", ventAt,
                        jetAt, rockets, L.propaneCylinders);
            check(ventAt > 20.0f && ventAt < 240.0f, "the cylinders' relief valves open within minutes", ventAt);
            check(jetAt >= ventAt, "and the gas coming out catches", jetAt);
            check(rockets >= 1 && rockets < L.propaneCylinders, "some cylinders rupture and rocket, not all", rockets);
        }
        if (bulkSite >= 0) {
            const FuelSite& site = sites[size_t(bulkSite)];
            const ForecourtLayout L = forecourtLayout(site);
            const glm::vec3 tank = forecourtToWorld(w, site, L.bulkCentre);
            // A charge on the bulk tank: it fails at once.
            {
                FuelSystem f(w);
                f.blast(tank + glm::vec3(0.0f, 0.8f, 0.0f), 6.0f, 20.0f);
                bool bleveSeen = false;
                for (const FuelEvent& e : f.takeEvents())
                    bleveSeen = bleveSeen || e.kind == FuelEvent::Kind::Bleve;
                const float radius = f.fireballs().empty() ? 0.0f : f.fireballs()[0].radius;
                const float dur = f.fireballs().empty() ? 0.0f : f.fireballs()[0].duration;
                std::printf("    BLEVE: fireball %.0f m radius for %.1f s, %d pieces flying\n", radius, dur, int(f.flyers().size()));
                check(bleveSeen, "a charge on the bulk tank: BLEVE", 1.0);
                check(radius > 28.0f && radius < 38.0f && dur > 4.0f && dur < 6.0f, "fireball ~33 m radius, ~5 s (CCPS, 1,500 kg)", radius);
                check(!f.flyers().empty() && !f.takeBlasts().empty(), "a blast, and pieces of tank thrown", double(f.flyers().size()));
                check(f.heatAt(tank + glm::vec3(45.0f, 2.0f, 0.0f)) > 35.0f, "45 m away, inside a second: deadly heat", f.heatAt(tank + glm::vec3(45.0f, 2.0f, 0.0f)));
                float furthest = 0.0f;
                for (int i = 0; i < 300; ++i) {
                    f.step(0.05f);
                    for (const Flyer& fl : f.flyers())
                        furthest = std::max(furthest, glm::length(glm::vec2(fl.position.x - tank.x, fl.position.z - tank.z)));
                }
                check(furthest > 60.0f, "pieces land far off", furthest);
            }
            // A car burning against the tank: it takes minutes, and cooling water stops it.
            auto burnTank = [&](bool cool, float& bleveAt, float& firstContact) {
                FuelSystem f(w);
                f.pumpFireNear(tank, 40.0f);
                bleveAt = firstContact = -1.0f;
                for (int i = 0; i < 10 * 60 * 30 && bleveAt < 0.0f; ++i) {
                    const float t = float(i) * 0.1f;
                    // A car burning against the tank (Simulation calls this once a second per burning car).
                    if (i % 10 == 0)
                        f.flameAt(tank + glm::vec3(0.0f, 0.0f, 0.0f), 2.0f);
                    if (cool && !f.fireSites().empty())
                        f.hose(f.fireSites()[0].station, tank, 0.1f);
                    f.step(0.1f);
                    if (firstContact < 0.0f && !f.stations().empty() && f.stations()[0].bulk.contact > 0.0f)
                        firstContact = t;
                    for (const FuelEvent& e : f.takeEvents())
                        if (e.kind == FuelEvent::Kind::Bleve)
                            bleveAt = t;
                    f.takeBlasts();
                }
            };
            float bleveAt = 0.0f, contact = 0.0f;
            burnTank(false, bleveAt, contact);
            std::printf("    car burning against the bulk tank: flame on it from %.0f s, BLEVE at %.0f s\n", contact, bleveAt);
            check(contact >= 0.0f, "a car fire against the tank heats its shell", contact);
            if (contact >= 0.0f) {
                check(bleveAt - contact > 420.0f && bleveAt - contact < 1300.0f, "it BLEVEs after ~8-20 minutes (Kingman, Albert City)", bleveAt - contact);
                float cooledAt = 0.0f, contact2 = 0.0f;
                burnTank(true, cooledAt, contact2);
                check(cooledAt < 0.0f, "hose streams on the tank: no BLEVE in 30 min", cooledAt);
            }
        }
    }

    // A gas station fire in the game: called in, engines come, foam puts it out.
    {
        const auto& sites = w.fuelSites();
        int pick = -1;
        for (size_t i = 0; i < sites.size() && pick < 0; ++i)
            if (!sandbox::fuel::forecourtLayout(sites[i]).bulkTank)
                pick = int(i);
        if (pick >= 0) {
            const sandbox::fuel::ForecourtLayout L = sandbox::fuel::forecourtLayout(sites[size_t(pick)]);
            const glm::vec3 front = sandbox::fuel::forecourtToWorld(w, sites[size_t(pick)], glm::vec3(0.0f, 0.0f, L.half.y + 25.0f));
            const glm::vec2 c = sites[size_t(pick)].centre;
            std::printf("    %s gas station at %.0f %.0f (yaw %.2f), player at %.0f %.0f\n", sites[size_t(pick)].name.c_str(), c.x, c.y,
                        sites[size_t(pick)].yaw, front.x, front.z);
            Simulation g(world);
            // (No school bus or landscapers' rig set off by itself here: since they came in the first
            // engine got slower and slower to the forecourt on Windows, 128 s -> 194 s -> never, and
            // left alone the fire burns out at ~225 s. The engines' run is what's checked.)
            g.city().scheduledRuns = false;
            g.dropPlayerAt(front.x, front.z, 0.0f);
            for (int i = 0; i < 20; ++i)
                g.update(idle, Simulation::kStep);
            const int st = g.setNearestPumpOnFire(80.0f);
            check(st == pick, "the dev button lights the nearest pump", double(st));
            float calledAt = -1.0f, engineAt = -1.0f, outAt = -1.0f;
            int maxAlarm = 0;
            for (int i = 0; i < 60 * 60 * 12 && outAt < 0.0f; ++i) {
                g.update(idle, Simulation::kStep);
                const float t = float(i) * Simulation::kStep;
                const auto fs = g.fuel().fireSites();
                for (const auto& f : fs)
                    maxAlarm = std::max(maxAlarm, f.alarm);
                for (const Incident& inc : g.services().incidents())
                    if (inc.structureFire && calledAt < 0.0f)
                        calledAt = t;
                for (const auto& u : g.services().units())
                    if (u->kind == UnitKind::FireEngine && u->phase == ServiceUnit::Phase::OnScene && engineAt < 0.0f)
                        engineAt = t;
                if (calledAt > 0.0f && fs.empty())
                    outAt = t;
            }
            std::printf("    gas station fire: called in at %.0f s (alarm %d), engine on scene %.0f s, out %.0f s, health %.0f\n", calledAt,
                        maxAlarm, engineAt, outAt, g.health());
            check(calledAt >= 0.0f && calledAt < 30.0f, "a forecourt fire is called in at once", calledAt);
            check(engineAt > 0.0f, "an engine gets there", engineAt);
            check(outAt > 0.0f, "the fire is out", outAt);
            check(g.health() > 99.0f, "25 m off, the player isn't burned", g.health());
        }
    }


    // Craters in the ground under big high-explosive charges.
    {
        std::printf("Craters:\n");
        // Sizes against field data (Ambrosini et al. 2002; the Murrah building's truck bomb).
        const CraterSize okc = craterSize(1500.0f, 0.5f, true);
        std::printf("    1.5 t on soil: %.1f m across, %.2f m deep\n", okc.radius * 2.0f, okc.depth);
        check(okc.radius * 2.0f > 7.5f && okc.radius * 2.0f < 10.5f, "a 1.5 t truck bomb: a crater ~9 m across", okc.radius * 2.0f);
        check(okc.depth > 1.8f && okc.depth < 3.0f, "and ~2.4 m deep", okc.depth);
        check(craterSize(0.25f, 0.05f, false).radius == 0.0f, "a grenade only marks a street", craterSize(0.25f, 0.05f, false).radius);
        check(craterSize(1.3f, 0.0f, true).radius > 0.3f, "a sticky bomb scoops out a lawn", craterSize(1.3f, 0.0f, true).radius);
        const CraterSize car = craterSize(20.0f, 0.6f, false);
        check(car.radius * 2.0f > 1.1f && car.radius * 2.0f < 1.7f, "a 20 kg car bomb opens the road ~1.4 m", car.radius * 2.0f);
        check(craterSize(20.0f, 4.5f, false).radius == 0.0f, "the same charge up on a balcony: no crater", craterSize(20.0f, 4.5f, false).radius);

        // A street (not a bridge, not under the El) near the middle of town.
        const int nb = w.blocksPerSide();
        glm::vec2 street{0.0f}, field{0.0f};
        bool haveStreet = false, haveField = false;
        for (int r = 0; r < nb / 2 && (!haveStreet || !haveField); ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 1 || bz < 1)
                        continue;
                    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * w.pitch();
                    if (!haveStreet && w.roadX(bx, bz) == RoadKind::Street && !w.elX(bx, bz) && w.blockKind(bx, bz) == BlockKind::Urban &&
                        std::abs(groundAt(w, c + glm::vec2(39.0f, 7.0f))) < 0.05f) {
                        street = c + glm::vec2(w.roadWidth() + 32.0f, w.roadWidth() * 0.5f);
                        haveStreet = true;
                    }
                    if (!haveField && w.blockKind(bx, bz) == BlockKind::Rural && r > 6) {
                        const glm::vec2 p = c + glm::vec2(w.pitch() * 0.55f);
                        if (groundAt(w, p) > 1.0f && groundAt(w, p) < 60.0f) {
                            field = p;
                            haveField = true;
                        }
                    }
                }
        check(haveStreet, "found a street", double(haveStreet));
        check(haveField, "and a field", double(haveField));
        if (haveStreet) {
            Simulation cs(world);
            cs.trafficEnabled = false;
            cs.pedestriansEnabled = false;
            cs.dropPlayerAt(street.x, street.y - 70.0f, 0.0f);
            SimInput idle;
            for (int i = 0; i < 30; ++i)
                cs.update(idle, Simulation::kStep);
            const std::string what = cs.blowCraterAt(street, 50.0f, 0);
            std::printf("    50 kg in the street: %s\n", what.c_str());
            CraterSystem& cr = cs.destruction().craters();
            check(cr.craters().size() == 1 && !cr.craters()[0].soil, "a 50 kg charge blows a crater in the street", double(cr.craters().size()));
            if (cr.craters().size() == 1) {
                const GroundCrater c = cr.craters()[0];
                check(cr.roadHoles().size() == 1, "traffic sees the hole and goes round", double(cr.roadHoles().size()));
                const float cs0 = w.chunkSize();
                const int cx = int(std::floor((c.centre.x - w.origin().x) / cs0)), cz = int(std::floor((c.centre.y - w.origin().y) / cs0));
                auto lowestNear = [&](const redline::MeshData& m, float within, int* flatAtTop) {
                    float low = 1e30f;
                    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
                        const glm::vec3 a = m.vertices[m.indices[t]].position + m.origin, b = m.vertices[m.indices[t + 1]].position + m.origin,
                                        d = m.vertices[m.indices[t + 2]].position + m.origin;
                        const glm::vec3 mid = (a + b + d) / 3.0f;
                        if (glm::length(glm::vec2(mid.x, mid.z) - c.centre) > within)
                            continue;
                        low = std::min(low, mid.y);
                        if (flatAtTop && std::min({a.y, b.y, d.y}) > c.surfaceY - 0.02f && std::max({a.y, b.y, d.y}) < c.surfaceY + 0.05f)
                            ++*flatAtTop;
                    }
                    return low;
                };
                int flat = 0;
                const redline::MeshData mesh = buildChunk(w, cx, cz, LayerDetailed);
                const float low = lowestNear(mesh, c.radius * 0.3f, &flat);
                std::printf("    the ground there now: %.2f m below the street (crater %.2f deep)\n", c.surfaceY - low, c.depth);
                check(c.surfaceY - low > c.depth * 0.7f, "the drawn ground goes down into the hole", c.surfaceY - low);
                check(flat == 0, "and no street is left lying across it", double(flat));
                const redline::MeshData solid = buildChunkCollision(w, cx, cz);
                check(c.surfaceY - lowestNear(solid, c.radius * 0.3f, nullptr) > c.depth * 0.7f, "the solid ground too", 0.0);
                // Watertight: rays all round the cut land on ground.
                for (int i = 0; i < 120; ++i)
                    cs.update(idle, Simulation::kStep);
                int misses = 0;
                float bottom = 0.0f;
                for (int k = 0; k < 64; ++k) {
                    const float a = float(k) * 0.3927f + 0.13f, rr = craterReach(c) * (0.85f + 0.3f * float(k % 4) / 3.0f);
                    const glm::vec2 q = c.centre + rr * glm::vec2(std::cos(a), std::sin(a));
                    const auto h = cs.physics().castRay({q.x, c.surfaceY + 3.0f, q.y}, {q.x, c.surfaceY - 3.0f, q.y}, true);
                    misses += h.hit ? 0 : 1;
                    if (!h.hit)
                        std::printf("    (no ground at %.2f %.2f, %.2f m out)\n", q.x, q.y, rr);
                }
                const auto mid = cs.physics().castRay({c.centre.x, c.surfaceY + 3.0f, c.centre.y}, {c.centre.x, c.surfaceY - 4.0f, c.centre.y}, true);
                bottom = mid.hit ? c.surfaceY - mid.point.y : -1.0f;
                check(misses == 0, "no gaps round the cut (64 rays land on ground)", double(misses));
                check(bottom > c.depth * 0.7f, "a ray down the middle finds the bottom", bottom);
                // A crate dropped in rolls to the bottom.
                {
                    JPH::BodyCreationSettings bs(new JPH::BoxShape(JPH::Vec3(0.15f, 0.15f, 0.15f)), JPH::RVec3(c.centre.x + c.radius * 0.4f, c.surfaceY + 1.0f, c.centre.y),
                                                 JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, redline::physics::Layers::Moving);
                    JPH::BodyInterface& bi = cs.physics().bodies();
                    const JPH::BodyID box = bi.CreateAndAddBody(bs, JPH::EActivation::Activate);
                    for (int i = 0; i < 240; ++i)
                        cs.update(idle, Simulation::kStep);
                    const float y = float(bi.GetPosition(box).GetY());
                    std::printf("    a crate dropped in lies %.2f m below the street\n", c.surfaceY - y);
                    check(y < c.surfaceY - c.depth * 0.3f, "a crate dropped in ends up in the hole", c.surfaceY - y);
                    bi.RemoveBody(box);
                    bi.DestroyBody(box);
                }
                // The city's response, stage by stage, once nobody's standing over it.
                const glm::vec3 away{c.centre.x + 500.0f, 0.0f, c.centre.y};
                const double t0 = cs.body().clock();
                cr.step(t0, away);
                cr.step(t0 + CraterSystem::kConedHours + 0.1, away);
                check(cr.craters()[0].stage == GroundCrater::Stage::Coned, "coned off within the hour", double(int(cr.craters()[0].stage)));
                cr.step(t0 + CraterSystem::kPlatedHours + 0.1, away);
                check(cr.craters()[0].stage == GroundCrater::Stage::Plated, "then plated over", double(int(cr.craters()[0].stage)));
                check(cr.roadHoles().empty(), "and open to traffic again", double(cr.roadHoles().size()));
                {
                    const redline::MeshData m = buildChunkCollision(w, cx, cz);
                    int plate = 0;
                    for (const redline::Vertex& v : m.vertices) {
                        const glm::vec3 p = v.position + m.origin;
                        if (int(v.material + 0.5f) == int(redline::Material::Concrete) && v.layer < 0.0f &&
                            glm::length(glm::vec2(p.x, p.z) - c.centre) < c.radius * 3.0f && p.y > c.surfaceY + 0.035f && p.y < c.surfaceY + 0.06f)
                            ++plate;
                    }
                    check(plate >= 8, "steel road plates over the hole carry the cars", double(plate));
                }
                cr.step(t0 + CraterSystem::kPatchedHours + 0.1, away);
                check(cr.craters()[0].stage == GroundCrater::Stage::Patched, "then patched", double(int(cr.craters()[0].stage)));
                {
                    const redline::MeshData m = buildChunk(w, cx, cz, LayerDetailed);
                    const float l = lowestNear(m, c.radius * 0.3f, nullptr);
                    check(std::abs(l - c.surfaceY) < 0.03f, "the patch is flush with the street", l - c.surfaceY);
                }
                // Saved and loaded.
                std::ostringstream out;
                cs.destruction().save(out);
                CraterSystem back(world);
                std::istringstream in(out.str());
                std::string line;
                int lines = 0;
                while (std::getline(in, line))
                    lines += back.loadLine(line) && line.rfind("crater", 0) == 0 ? 1 : 0;
                check(lines == 1 && back.craters().size() == 1 && std::abs(back.craters()[0].radius - c.radius) < 1e-3f &&
                          back.craters()[0].stage == GroundCrater::Stage::Patched,
                      "saved and loaded", double(lines));
                // A second charge in the patched hole opens a bigger one.
                cs.blowCraterAt(street + glm::vec2(0.4f, 0.0f), 50.0f, 0);
                check(cr.craters().size() == 1 && cr.craters()[0].radius > c.radius && cr.craters()[0].stage == GroundCrater::Stage::Open,
                      "a second charge in the same spot makes one bigger hole", cr.craters().empty() ? 0.0 : cr.craters()[0].radius);
                back.clear();
                world->setCraters(cr.craters());
            }
        }
        if (haveField) {
            Simulation fs(world);
            fs.trafficEnabled = false;
            fs.pedestriansEnabled = false;
            fs.dropPlayerAt(field.x, field.y - 40.0f, 0.0f);
            SimInput idle;
            for (int i = 0; i < 30; ++i)
                fs.update(idle, Simulation::kStep);
            // Open ground: what's solid there is the terrain itself (not a barn, a rock or a tree).
            bool open = false;
            for (int k = 0; k < 64 && !open; ++k) {
                const glm::vec2 q = field + glm::vec2(float(k % 8) - 3.5f, float(k / 8) - 3.5f) * 4.0f;
                const auto h = fs.physics().castRay({q.x, groundAt(w, q) + 30.0f, q.y}, {q.x, groundAt(w, q) - 5.0f, q.y}, true);
                if (h.hit && h.normal.y > 0.93f && std::abs(h.point.y - groundAt(w, q)) < 0.2f) {
                    field = q;
                    open = true;
                }
            }
            check(open, "open ground in the field", double(open));
            const std::string what = fs.blowCraterAt(field, 20.0f, 0);
            std::printf("    20 kg in a field: %s\n", what.c_str());
            const auto& all = fs.destruction().craters().craters();
            check(all.size() == 1 && all[0].soil, "a charge in a field digs into the soil", double(all.size()));
            if (all.size() == 1) {
                const GroundCrater c = all[0];
                check(c.radius > craterSize(20.0f, 0.1f, false).radius * 1.4f, "soil gives a bigger hole than pavement", c.radius);
                const int gx = int(std::floor((c.centre.x - w.origin().x) / GrassField::kCell)),
                          gz = int(std::floor((c.centre.y - w.origin().y) / GrassField::kCell));
                int tufts = 0;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const redline::MeshData g = grassCell(w, gx + dx, gz + dz, false);
                        for (const redline::Vertex& v : g.vertices)
                            tufts += glm::length(glm::vec2(v.position.x, v.position.z) - c.centre) < c.radius * 0.9f ? 1 : 0;
                    }
                check(tufts == 0, "no grass in the fresh hole", double(tufts));
                const glm::vec3 away{c.centre.x + 500.0f, 0.0f, c.centre.y};
                fs.destruction().craters().step(fs.body().clock() + 340.0, away);
                check(all[0].stage == GroundCrater::Stage::Patched, "two weeks on the grass has grown back in", double(int(all[0].stage)));
            }
        }
        check(!world->anyCraters(), "a finished game leaves the world's ground as it was", double(world->anyCraters()));
    }

    {
        std::printf("Facades:\n");
        // A framed building facing a street near the middle of town: its bays, nearest the street.
        const int nb = w.blocksPerSide();
        const float kerb = w.settings().kerbHeight;
        BlockPlan plan;
        Lot lot{};
        std::vector<FacadeBay> bays;
        FacadeBay target{};
        bool found = false;
        for (int r = 0; r < nb / 2 && !found; ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r && !found; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r && !found; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || w.blockKind(bx, bz) != BlockKind::Urban)
                        continue;
                    const BlockPlan p = w.planBlock(bx, bz);
                    for (const Lot& l : p.lots) {
                        if (l.house || l.place != PlaceId::None || l.utility || breakableBuilding(p, l, 0.0f, nullptr))
                            continue;
                        std::vector<FacadeBay> b;
                        facadeBays(p, l, kerb, b);
                        if (b.size() < 24)
                            continue;
                        // A first-floor bay (not the shop below) on a face with nothing in front for 10 m.
                        for (const FacadeBay& f : b) {
                            if (f.floor != 1 || f.glass)
                                continue;
                            const glm::vec3 out = f.centre + f.normal * 6.0f;
                            glm::vec2 lo{1e9f}, hi{-1e9f};
                            for (const Lot& q : p.lots)
                                lo = glm::min(lo, glm::vec2(q.x0, q.z0)), hi = glm::max(hi, glm::vec2(q.x1, q.z1));
                            // Out past the block's own lots: the sidewalk and the street.
                            const bool street = out.x < lo.x - 1.0f || out.x > hi.x + 1.0f || out.z < lo.y - 1.0f || out.z > hi.y + 1.0f;
                            if (!street || std::abs(groundAt(w, {out.x, out.z})) > 0.3f)
                                continue;
                            plan = p, lot = l, bays = b, target = f, found = true;
                            break;
                        }
                        if (found)
                            break;
                    }
                }
        check(found, "found a framed building on a street", double(found));
        if (found) {
            std::printf("    lot %llu: %zu bays; target bay %d at %.1f %.1f %.1f (%s)\n", (unsigned long long)lot.seed, bays.size(), target.pane,
                        target.centre.x, target.centre.y, target.centre.z, target.shop ? "shop" : "masonry");
            Simulation fs(world);
            fs.trafficEnabled = false;
            fs.pedestriansEnabled = false;
            const glm::vec3 standOff = target.centre + target.normal * 60.0f;
            fs.dropPlayerAt(standOff.x, standOff.z, 0.0f);
            SimInput idle;
            for (int i = 0; i < 60; ++i)
                fs.update(idle, Simulation::kStep);
            FacadeDamage& fd = fs.destruction().facades();
            // A 100 kg car bomb at the kerb, 5 m out from the face, under the first-floor bay.
            const glm::vec3 charge = glm::vec3(target.centre.x, kerb + 0.6f, target.centre.z) + target.normal * 5.0f;
            fs.blastAt(charge, 6.58f * std::cbrt(100.0f), 14.0f, true);
            const std::vector<FacadeWound> wounds = fd.wounds();
            std::printf("    100 kg at the kerb: %zu bays out\n", wounds.size());
            check(wounds.size() >= 6, "a 100 kg car bomb takes out a run of bays", double(wounds.size()));
            bool hitTarget = false;
            int behind = 0, slabs = 0, high = 0;
            for (const FacadeWound& wd : wounds) {
                hitTarget = hitTarget || (wd.lot == lot.seed && wd.pane == target.pane);
                behind += glm::dot(charge - wd.centre, wd.normal) < 0.0f ? 1 : 0;
                slabs += wd.slab ? 1 : 0;
                high += wd.y0 > 15.0f ? 1 : 0;
            }
            check(hitTarget, "including the bay right over it", double(hitTarget));
            check(behind == 0, "no bay on a face turned away goes", double(behind));
            check(high == 0, "masonry five floors up holds", double(high));
            std::printf("    %d with the floor above blown through\n", slabs);
            // The glass in them is gone, not boarded later.
            int gone = 0, goneWanted = 0;
            for (const auto& kv : fs.destruction().glass().lots())
                for (const FacadeWound& wd : wounds)
                    if (kv.first == wd.lot && size_t(wd.pane) < kv.second->state.size()) {
                        ++goneWanted;
                        gone += kv.second->state[size_t(wd.pane)] == PaneState::Gone ? 1 : 0;
                    }
            check(goneWanted > 0 && gone == goneWanted, "their windows are gone with them", double(gone));
            // The chunk: the wall cut, the room drawn.
            const FacadeWound tw = *std::find_if(wounds.begin(), wounds.end(), [&](const FacadeWound& wd) { return wd.lot == lot.seed && wd.pane == target.pane; });
            const float cs0 = w.chunkSize();
            const int cx = int(std::floor((tw.centre.x - w.origin().x) / cs0)), cz = int(std::floor((tw.centre.z - w.origin().y) / cs0));
            const redline::MeshData mesh = buildChunk(w, cx, cz, LayerDetailed);
            int inHole = 0, roomBack = 0;
            for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
                const glm::vec3 a = mesh.vertices[mesh.indices[t]].position + mesh.origin, b = mesh.vertices[mesh.indices[t + 1]].position + mesh.origin,
                                d = mesh.vertices[mesh.indices[t + 2]].position + mesh.origin;
                const glm::vec3 mid = (a + b + d) / 3.0f, rel = mid - tw.centre;
                const float out = glm::dot(rel, tw.normal), along = glm::dot(rel, tw.right);
                // Anything left across the middle of the opening, in the wall's plane.
                if (std::abs(out) < 0.05f && std::abs(along) < tw.halfWidth * 0.5f && mid.y > tw.y0 + 0.6f && mid.y < tw.y1 - 0.6f &&
                    std::abs(glm::dot(mesh.vertices[mesh.indices[t]].normal, tw.normal)) > 0.9f)
                    ++inHole;
                if (out < -tw.depth + 0.3f && out > -tw.depth - 0.3f && std::abs(along) < tw.halfWidth && mid.y > tw.y0 && mid.y < tw.y1)
                    ++roomBack;
            }
            check(inHole == 0, "no wall left across the opening", double(inHole));
            check(roomBack > 0, "the room's back wall is drawn", double(roomBack));
            for (int i = 0; i < 150; ++i)
                fs.update(idle, Simulation::kStep);
            const glm::vec3 eye = tw.centre + tw.normal * 3.0f;
            const auto through = fs.physics().castRay(eye, tw.centre - tw.normal * (tw.depth + 2.0f), true);
            const float reach = through.hit ? glm::dot(eye - through.point, tw.normal) : 99.0f;
            std::printf("    a ray in through the hole stops %.2f m in from the street\n", reach);
            check(through.hit && reach > tw.depth + 2.0f, "you can walk in through the hole, to the room's back wall", reach);
            // The pier between it and the next bay along (the frame's column line).
            float next = 1e9f;
            for (const FacadeBay& f : bays)
                if (f.floor == target.floor && glm::dot(f.normal, target.normal) > 0.99f && f.pane != target.pane) {
                    const float along = glm::dot(f.centre - target.centre, target.right);
                    if (along > 0.1f && along < next && std::abs(glm::dot(f.centre - target.centre, target.normal)) < 0.2f)
                        next = along;
                }
            const float pierAt = next < 1e8f ? next * 0.5f : tw.halfWidth + 0.35f;
            const glm::vec3 pier = tw.centre + tw.right * pierAt;
            std::printf("    the pier: %.2f m along (bay half width %.2f)\n", pierAt, tw.halfWidth);
            const auto wall = fs.physics().castRay(pier + tw.normal * 3.0f, pier - tw.normal * 1.0f, true);
            check(wall.hit && wall.fraction < 0.8f, "the pier beside it still stands", double(wall.fraction));
            const glm::vec3 floorAt = tw.centre - tw.normal * (tw.depth * 0.5f);
            const auto floor = fs.physics().castRay(floorAt + glm::vec3(0, 1.0f, 0), floorAt - glm::vec3(0, 2.0f, 0), true);
            check(floor.hit && std::abs(floor.point.y - tw.y0) < 0.3f, "and its floor holds you", floor.hit ? floor.point.y - tw.y0 : -9.0);
            // Debris: thrown, landed, at rest.
            for (int i = 0; i < 1600; ++i)
                fs.update(idle, Simulation::kStep);
            const auto& debris = fd.debris();
            int moving = 0;
            for (const FacadeDebris& d : debris)
                moving += d.body.IsInvalid() ? 0 : 1;
            check(!debris.empty() && moving == 0, "lumps of wall come down and lie in the street", double(debris.size()));
            float lowest = 1e9f;
            for (const FacadeDebris& d : debris)
                lowest = std::min(lowest, d.position.y);
            check(lowest < kerb + 0.6f, "on the ground", lowest);
            // Save and load.
            std::stringstream saved;
            fd.save(saved);
            fd.clear();
            check(fd.wounds().empty() && !world->anyWounds(), "clear puts the walls back", double(fd.wounds().size()));
            std::string line;
            while (std::getline(saved, line))
                fd.loadLine(line);
            check(fd.wounds().size() == wounds.size(), "a saved game keeps every hole", double(fd.wounds().size()));
            check(std::abs(fd.wounds()[0].centre.x - wounds[0].centre.x) < 0.01f && fd.wounds()[0].pane == wounds[0].pane, "in the same place",
                  fd.wounds()[0].centre.x);
            // Boarded up, then rebuilt, out of sight.
            const glm::vec3 away = tw.centre + glm::vec3(600.0f, 0.0f, 0.0f);
            const double t0 = fs.body().clock();
            fd.upkeep(t0, away);
            fd.upkeep(t0 + 9.0, away);
            int boarded = 0;
            for (const FacadeWound& wd : fd.wounds())
                boarded += wd.stage == FacadeWound::Stage::Boarded ? 1 : 0;
            check(boarded == int(fd.wounds().size()), "boarded up overnight", double(boarded));
            fd.upkeep(t0 + 140.0, away);
            check(fd.wounds().empty(), "rebuilt within a week", double(fd.wounds().size()));
            int stillGone = 0;
            for (const auto& kv : fs.destruction().glass().lots())
                for (PaneState st : kv.second->state)
                    stillGone += st == PaneState::Gone ? 1 : 0;
            check(stillGone == 0, "with new windows in", double(stillGone));
            // A car through a shop front.
            const FacadeBay* shopBay = nullptr;
            for (const FacadeBay& f : bays)
                if (f.shop && f.floor == 0) {
                    shopBay = &f;
                    break;
                }
            if (shopBay) {
                const glm::vec3 at = shopBay->centre + shopBay->normal * 0.5f + glm::vec3(0.0f, kerb + 0.5f - shopBay->centre.y, 0.0f);
                check(fd.impact(at, -shopBay->normal, 0.5f * 1500.0f * 4.0f * 4.0f) == 0, "a car nosing in at 15 km/h: just glass", 0.0);
                check(fd.impact(at, -shopBay->normal, 0.5f * 1500.0f * 12.0f * 12.0f) == 1, "at 43 km/h it goes through the shop front",
                      double(fd.wounds().size()));
                check(fd.impact(at + shopBay->right * 0.1f, shopBay->right, 0.5f * 1500.0f * 20.0f * 20.0f) == 0, "a scrape along it doesn't", 0.0);
            }
            // The tower next door isn't touched by a grenade.
            fd.clear();
            fs.blastAt(charge, 6.58f * std::cbrt(0.25f), 14.0f, true);
            check(fd.wounds().empty(), "a grenade in the street leaves the walls up", double(fd.wounds().size()));
            fd.clear();
        }
        check(!world->anyWounds(), "a finished game leaves the buildings whole", double(world->anyWounds()));
    }

    {
        std::printf("Tower fires:\n");
        // A framed building with sprinklers and one without, near the middle of town.
        const int nb = w.blocksPerSide();
        const float kerb = w.settings().kerbHeight;
        BlockPlan wetPlan, dryPlan;
        Lot wetLot{}, dryLot{};
        bool haveWet = false, haveDry = false;
        for (int r = 0; r < nb / 2 && !(haveWet && haveDry); ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || w.blockKind(bx, bz) != BlockKind::Urban)
                        continue;
                    const BlockPlan p = w.planBlock(bx, bz);
                    for (const Lot& l : p.lots) {
                        if (l.house || l.place != PlaceId::None || l.utility || breakableBuilding(p, l, 0.0f, nullptr))
                            continue;
                        std::vector<FacadeBay> b;
                        facadeBays(p, l, kerb, b);
                        int upper = 0;
                        for (const FacadeBay& f : b)
                            upper += f.floor >= 2 ? 1 : 0;
                        if (upper < 12)
                            continue;
                        const bool wet = TowerFire::sprinklered(p, l);
                        if (wet && !haveWet)
                            wetPlan = p, wetLot = l, haveWet = true;
                        if (!wet && !haveDry)
                            dryPlan = p, dryLot = l, haveDry = true;
                    }
                }
        check(haveWet && haveDry, "found framed buildings with and without sprinklers", double(haveWet) + double(haveDry));
        auto zoneOn = [](const TowerFire& f, int floor) {
            for (size_t i = 0; i < f.zones().size(); ++i)
                if (f.zones()[i].room.floor == floor && !f.zones()[i].room.neighbours.empty() && !f.zones()[i].room.above.empty())
                    return int(i);
            return -1;
        };
        if (haveDry) {
            // Unsprinklered, left alone: flashover, the floor, the floor above.
            TowerFire f(dryPlan, dryLot, kerb);
            std::printf("    no sprinklers: %zu zones on %d floors\n", f.zones().size(), f.floors());
            check(f.valid() && !f.sprinklersWorking(), "a building without sprinklers zones up", double(f.zones().size()));
            const int start = zoneOn(f, 1);
            check(start >= 0, "a first-floor zone with a neighbour and one above", double(start));
            if (start >= 0) {
                f.igniteZone(start, false);
                float flashover = -1.0f, windows = -1.0f, neighbour = -1.0f, above = -1.0f, firstOut = -1.0f, peak = 0.0f;
                int maxAlarm = 0, maxFloors = 0;
                const FireRoom& r0 = f.zones()[size_t(start)].room;
                for (int t = 1; t <= 7200; ++t) {
                    f.step(1.0f);
                    for (const FireEvent& e : f.takeEvents()) {
                        if (e.kind == FireEvent::Kind::Flashover && e.room == start && flashover < 0.0f)
                            flashover = float(t);
                        if (e.kind == FireEvent::Kind::WindowOut && e.room == start && windows < 0.0f)
                            windows = float(t);
                        if (e.kind == FireEvent::Kind::Out && e.room == start && firstOut < 0.0f)
                            firstOut = float(t);
                    }
                    for (int n : r0.neighbours)
                        if (neighbour < 0.0f && f.zones()[size_t(n)].room.stage != FireStage::None)
                            neighbour = float(t);
                    for (int n : r0.above)
                        if (above < 0.0f && f.zones()[size_t(n)].room.stage != FireStage::None)
                            above = float(t);
                    peak = std::max(peak, r0.heat);
                    maxAlarm = std::max(maxAlarm, f.alarm());
                    maxFloors = std::max(maxFloors, f.floorsAlight());
                }
                std::printf("    flashover %.0f s, windows %.0f s, next zone %.0f s, floor above %.0f s, first zone out %.0f s, peak %.1f MW\n",
                            flashover, windows, neighbour, above, firstOut, peak);
                check(flashover > 180.0f && flashover < 520.0f, "flashover 3-8 minutes in (modern contents)", flashover);
                check(windows >= flashover && windows < flashover + 60.0f, "the windows go with it", windows - flashover);
                check(neighbour > flashover && neighbour < flashover + 480.0f, "the next zone catches within minutes", neighbour - flashover);
                check(above > flashover && above < flashover + 1500.0f, "it climbs the outside to the floor above", above - flashover);
                check(firstOut > flashover + 600.0f && firstOut < flashover + 4800.0f, "a zone burns out in 10-80 min", (firstOut - flashover) / 60.0f);
                check(peak > 4.0f && peak < 45.0f, "a few to tens of MW out of its windows", peak);
                check(maxAlarm >= 3 && maxFloors >= 2, "two floors alight: a 2-11", double(maxAlarm));
            }
        }
        if (haveWet) {
            TowerFire f(wetPlan, wetLot, kerb);
            check(f.sprinklersWorking(), "the sprinklered one has them", 1.0);
            const int start = zoneOn(f, 1);
            if (start >= 0) {
                f.igniteZone(start, false);
                bool knocked = false, full = false;
                int spread = 0;
                float out = -1.0f;
                for (int t = 1; t <= 3600 && out < 0.0f; ++t) {
                    f.step(1.0f);
                    for (const FireEvent& e : f.takeEvents()) {
                        knocked = knocked || e.kind == FireEvent::Kind::KnockedDown;
                        spread += e.kind == FireEvent::Kind::Spread ? 1 : 0;
                        if (e.kind == FireEvent::Kind::Out)
                            out = float(t);
                    }
                    full = full || f.zones()[size_t(start)].room.stage == FireStage::FullyDeveloped;
                }
                check(knocked && !full && spread == 0, "sprinklers hold it to the room it started in", double(knocked) - double(full) - double(spread));
                check(out > 0.0f && out < 1800.0f, "and it's out within half an hour", out);
                // A bomb that takes out the street-level bays breaks the riser.
                TowerFire g(wetPlan, wetLot, kerb);
                std::vector<int> street;
                for (const TowerZone& z : g.zones())
                    if (z.room.floor == 0)
                        street.insert(street.end(), z.bays.begin(), z.bays.end());
                g.blastDamage(street);
                check(!g.sprinklersWorking(), "a blast that guts the ground floor puts the whole system out", 0.0);
            }
        }
        if (haveDry) {
            // The fire department: the standpipe attack gets going and puts it out, floor by floor.
            TowerFire alone(dryPlan, dryLot, kerb), fought(dryPlan, dryLot, kerb);
            const int start = zoneOn(alone, 1);
            if (start >= 0) {
                alone.igniteZone(start, true);
                fought.igniteZone(start, true);
                for (int t = 1; t <= 5400; ++t) {
                    alone.step(1.0f);
                    fought.step(1.0f);
                    if (t > 240)
                        fought.hose(fought.centre() + glm::vec3(0.0f, 1.0f, 0.0f), 1.0f); // crews on scene at 4 min
                }
                int burntAlone = 0, burntFought = 0;
                for (size_t i = 0; i < alone.zones().size(); ++i) {
                    burntAlone += alone.zones()[i].room.stage != FireStage::None ? 1 : 0;
                    burntFought += fought.zones()[i].room.stage != FireStage::None ? 1 : 0;
                }
                std::printf("    90 min: %d zones caught left alone, %d with the fire department\n", burntAlone, burntFought);
                check(burntFought < burntAlone, "firefighters keep it to fewer zones", double(burntFought));
                check(!fought.burning(), "and have it out in 90 minutes", double(fought.zonesAlight()));
                // Save and load mid-fire.
                const std::string saved = alone.save();
                TowerFire back(dryPlan, dryLot, kerb);
                check(back.load(saved), "a saved fire loads", 1.0);
                int same = 0;
                for (size_t i = 0; i < back.zones().size(); ++i)
                    same += back.zones()[i].room.stage == alone.zones()[i].room.stage ? 1 : 0;
                check(same == int(back.zones().size()), "every zone as it was", double(same));
            }
            // Fireproofing blown off: the floor over a burning zone gives way.
            TowerFire f(dryPlan, dryLot, kerb);
            const int z = zoneOn(f, 1);
            if (z >= 0) {
                f.blastDamage(f.zones()[size_t(z)].bays);
                f.igniteZone(z, true);
                float fell = -1.0f;
                for (int t = 1; t <= 7200 && fell < 0.0f; ++t) {
                    f.step(1.0f);
                    f.takeEvents();
                    if (!f.takeSlabFailures().empty())
                        fell = float(t);
                }
                std::printf("    stripped steel: the floor over it fell after %.0f min\n", fell / 60.0f);
                check(fell > 600.0f && fell < 3600.0f, "stripped of fireproofing, the floor over it falls in under an hour", fell / 60.0f);
            }
        }
        if (haveDry) {
            // In the game: a petrol bomb at the shop front, the fire department called, the windows going.
            Simulation ts(world);
            ts.trafficEnabled = false;
            ts.pedestriansEnabled = false;
            const glm::vec3 mid{(dryLot.x0 + dryLot.x1) * 0.5f, kerb, (dryLot.z0 + dryLot.z1) * 0.5f};
            ts.dropPlayerAt(mid.x + 80.0f, mid.z, 0.0f);
            SimInput idle;
            for (int i = 0; i < 30; ++i)
                ts.update(idle, Simulation::kStep);
            ts.destruction().fireTimeScale = 20.0f;
            std::vector<FacadeBay> b;
            facadeBays(dryPlan, dryLot, kerb, b);
            const FacadeBay* g = nullptr;
            for (const FacadeBay& f : b)
                if (f.floor == 0) {
                    g = &f;
                    break;
                }
            if (g) {
                const int idx = ts.destruction().igniteNear(g->centre + g->normal * 0.8f, 3.0f, true);
                check(idx >= DestructionSystem::kTowerFire, "a fire at a framed building's front catches it", double(idx));
                bool site = false;
                for (const FireSite& fs : ts.destruction().fireSites())
                    site = site || fs.id == dryLot.seed;
                check(site, "the fire department hears of it", double(site));
                int glassOut = 0;
                for (int i = 0; i < 1500; ++i) {
                    ts.update(idle, Simulation::kStep);
                    for (const DestructionEvent& e : ts.destruction().takeEvents())
                        glassOut += e.kind == DestructionEvent::Kind::GlassOut ? 1 : 0;
                }
                check(glassOut > 0, "the heat breaks its windows", double(glassOut));
                ts.destruction().clear(true);
                check(ts.destruction().towerFires().empty(), "clear puts it out", double(ts.destruction().towerFires().size()));
            }
        }
    }

    {
        std::printf("Chain reactions:\n");
        // A row of parked cars along a street; a grenade lands against the first.
        const int nb = w.blocksPerSide();
        glm::vec2 street{0.0f};
        bool have = false;
        for (int r = 0; r < nb / 2 && !have; ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r && !have; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r && !have; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 1 || bz < 1)
                        continue;
                    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * w.pitch();
                    if (w.roadX(bx, bz) == RoadKind::Street && !w.elX(bx, bz) && w.blockKind(bx, bz) == BlockKind::Urban &&
                        std::abs(groundAt(w, c + glm::vec2(39.0f, 7.0f))) < 0.05f) {
                        street = c + glm::vec2(w.roadWidth() + 20.0f, w.roadWidth() * 0.5f - 4.5f);
                        have = true;
                    }
                }
        check(have, "found a street to park on", double(have));
        if (have) {
            Simulation cs(world);
            cs.trafficEnabled = true; // (the fire department only runs with the city running)
            cs.pedestriansEnabled = true;
            cs.dropPlayerAt(street.x - 60.0f, street.y, 0.0f);
            SimInput idle;
            for (int i = 0; i < 30; ++i)
                cs.update(idle, Simulation::kStep);
            std::vector<uint32_t> row;
            for (int k = 0; k < 4; ++k) {
                const glm::vec3 at{street.x + float(k) * 6.0f, groundAt(w, {street.x + float(k) * 6.0f, street.y}) + 0.4f, street.y};
                if (Car* c = cs.spawnCar(k % 3, 0x808080u, at, 1.5708f))
                    row.push_back(c->id);
            }
            check(row.size() == 4, "four cars parked nose to tail, 6 m apart", double(row.size()));
            for (int i = 0; i < 60; ++i)
                cs.update(idle, Simulation::kStep);
            const glm::vec3 g{street.x - 2.1f, groundAt(w, street) + 0.15f, street.y + 0.3f};
            cs.blastAt(g, 6.58f * std::cbrt(0.25f), 14.0f, true); // a grenade by the first car's tail
            std::vector<float> when(row.size(), -1.0f);
            for (int i = 0; i < 6 * 60; ++i) {
                cs.update(idle, Simulation::kStep);
                for (size_t k = 0; k < row.size(); ++k)
                    for (const CarFire& f : cs.services().fires())
                        if (f.carId == row[k] && f.exploded && when[k] < 0.0f)
                            when[k] = float(i + 1) * Simulation::kStep;
            }
            std::printf("    went up at %.2f %.2f %.2f %.2f s\n", when[0], when[1], when[2], when[3]);
            check(when[0] > 0.05f && when[0] < 0.7f, "the first car goes up a moment after the grenade", when[0]);
            int chain = 0;
            for (size_t k = 1; k < when.size(); ++k)
                if (when[k] > when[k - 1] + 0.15f && when[k] < when[k - 1] + 1.2f && when[k - 1] > 0.0f)
                    ++chain;
                else
                    break;
            check(chain >= 1, "and the next one catches from it, a fraction of a second later", double(chain));
        }
    }

    {
        std::printf("Fire heat (fire/FireHeat.h):\n");
        // A car fully alight, a second car parked side by side 1.2 m from it, a third 14 m off.
        const int nb = w.blocksPerSide();
        glm::vec2 street{0.0f};
        bool have = false;
        for (int r = 0; r < nb / 2 && !have; ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r && !have; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r && !have; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 1 || bz < 1)
                        continue;
                    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * w.pitch();
                    if (w.roadX(bx, bz) == RoadKind::Street && !w.elX(bx, bz) && w.blockKind(bx, bz) == BlockKind::Urban &&
                        std::abs(groundAt(w, c + glm::vec2(39.0f, 7.0f))) < 0.05f) {
                        street = c + glm::vec2(w.roadWidth() + 20.0f, w.roadWidth() * 0.5f - 4.5f);
                        have = true;
                    }
                }
        if (have) {
            Simulation hs(world);
            hs.trafficEnabled = true;
            hs.pedestriansEnabled = false;
            hs.dropPlayerAt(street.x - 60.0f, street.y, 0.0f);
            SimInput idle;
            for (int i = 0; i < 30; ++i)
                hs.update(idle, Simulation::kStep);
            Car* burner = hs.spawnCar(0, 0x808080u, {street.x, groundAt(w, street) + 0.4f, street.y}, 1.5708f);
            // (Heading +x: the car's side faces z. Its neighbour alongside, a car's width + 1.2 m over.)
            const float beside = burner ? 2.0f * hs.carModels()[size_t(burner->model)].halfExtents.x + 1.2f : 3.0f;
            Car* next = hs.spawnCar(0, 0x808080u, {street.x, groundAt(w, street) + 0.4f, street.y + beside}, 1.5708f);
            Car* far = hs.spawnCar(0, 0x808080u, {street.x + 14.0f, groundAt(w, street) + 0.4f, street.y}, 1.5708f);
            check(burner && next && far, "three cars parked", burner && next && far ? 1.0 : 0.0);
            if (burner && next && far) {
                const uint32_t nextId = next->id, farId = far->id;
                for (int i = 0; i < 30; ++i)
                    hs.update(idle, Simulation::kStep);
                hs.services().igniteCar(*burner, 0.0f);
                hs.services().ageCarFires(110.0f, false); // fully alight, past the blast (a burning shell)
                auto scorchOf = [&](uint32_t id) {
                    float r = 0.0f;
                    for (const auto& c : hs.cars().cars())
                        if (c->id == id)
                            for (const Dent& d : c->dents)
                                r = std::max(r, d.scorch);
                    return r;
                };
                const glm::vec3 side = next->current.position + glm::vec3(0.0f, 0.7f, -beside * 0.5f + 0.6f);
                float qSide = 0.0f, charredAt = -1.0f, caughtAt = -1.0f;
                for (int i = 0; i < 120 * 60; ++i) {
                    hs.update(idle, Simulation::kStep);
                    const float t = float(i + 1) * Simulation::kStep;
                    if (i == 60)
                        qSide = hs.fireHeatAt(side);
                    if (charredAt < 0.0f && scorchOf(nextId) > 0.0f)
                        charredAt = t;
                    if (caughtAt < 0.0f && hs.services().hasFire(nextId))
                        caughtAt = t;
                    if (caughtAt > 0.0f)
                        break;
                }
                const float farHeat = hs.fireHeatAt(far->current.position + glm::vec3(0.0f, 0.7f, 0.0f));
                std::printf("    (cars %u burning, %u beside, %u off)\n", burner->id, nextId, farId);
                std::printf("    heat on the neighbour's side %.1f kW/m2, 14 m off %.2f; neighbour charred at %.1f s, caught at %.1f s; far car scorch %.2f\n",
                            qSide, farHeat, charredAt, caughtAt, scorchOf(farId));
                check(qSide > 20.0f && qSide < 100.0f, "a burning car heats the side of the next car over to 20-100 kW/m2", qSide);
                check(farHeat < 5.0f, "and one 14 m off under 5", farHeat);
                check(charredAt > 5.0f && charredAt < 60.0f, "the next car's paint chars on the side facing the fire", charredAt);
                check(caughtAt > charredAt && caughtAt < 120.0f, "and in the end it catches", caughtAt);
                check(scorchOf(farId) <= 0.0f, "the car 14 m off is untouched", scorchOf(farId));
            }
        }
    }

    {
        std::printf("People and fire (Pedestrians heat/stepBurning):\n");
        // A car fully alight in the street; four people walking by it: one right at its side (in the flames), one
        // 3 m off, one 6 m, one 16 m.
        const int nb = w.blocksPerSide();
        glm::vec2 street{0.0f};
        bool have = false;
        for (int r = 0; r < nb / 2 && !have; ++r)
            for (int bz = nb / 2 - r; bz <= nb / 2 + r && !have; ++bz)
                for (int bx = nb / 2 - r; bx <= nb / 2 + r && !have; ++bx) {
                    if (std::max(std::abs(bx - nb / 2), std::abs(bz - nb / 2)) != r || bx < 1 || bz < 1)
                        continue;
                    const glm::vec2 c = w.origin() + glm::vec2(float(bx), float(bz)) * w.pitch();
                    if (w.roadX(bx, bz) == RoadKind::Street && !w.elX(bx, bz) && w.blockKind(bx, bz) == BlockKind::Urban &&
                        std::abs(groundAt(w, c + glm::vec2(39.0f, 7.0f))) < 0.05f) {
                        street = c + glm::vec2(w.roadWidth() + 20.0f, w.roadWidth() * 0.5f - 4.5f);
                        have = true;
                    }
                }
        if (have) {
            Simulation ps(world);
            ps.trafficEnabled = false;
            ps.pedestriansEnabled = true;
            ps.dropPlayerAt(street.x - 60.0f, street.y, 0.0f);
            SimInput idle;
            for (int i = 0; i < 30; ++i)
                ps.update(idle, Simulation::kStep);
            Car* burner = ps.spawnCar(0, 0x808080u, {street.x, groundAt(w, street) + 0.4f, street.y}, 1.5708f);
            check(burner != nullptr, "a car to set alight", burner ? 1.0 : 0.0);
            if (burner) {
                for (int i = 0; i < 30; ++i)
                    ps.update(idle, Simulation::kStep);
                ps.services().igniteCar(*burner, 0.0f);
                ps.services().ageCarFires(110.0f, false); // fully alight, past the blast
                const float half = ps.carModels()[size_t(burner->model)].halfExtents.x;
                const glm::vec2 c{burner->current.position.x, burner->current.position.z};
                const float off[5] = {half + 0.25f, half + 3.0f, half + 6.0f, half + 16.0f, half + 0.3f};
                uint32_t id[5] = {};
                for (int k = 0; k < 5; ++k) // (beside it, facing along it: walking past; the last one knocked down there)
                    id[k] = ps.pedestrians().spawnResident(w, 0, k % 8, c + glm::vec2(k == 4 ? 1.0f : 0.0f, k == 4 ? -off[k] : off[k]), 1.5708f, false).id;
                if (Pedestrian* down = ps.pedestrians().find(id[4]))
                    ps.pedestrians().injure(*down, glm::vec3(0.0f), 0.9f); // (hurt: stays down beside it)
                // And one set alight out on the pavement, 25 m off (a fireball caught them).
                const uint32_t lit = ps.pedestrians().spawnResident(w, 0, 5, c + glm::vec2(25.0f, 8.0f), 0.0f, false).id;
                if (Pedestrian* p = ps.pedestrians().find(lit))
                    ps.pedestrians().setAlight(*p, 12.0f);
                bool caught0 = false, fled0 = false, fled3 = false, caught3 = false, caughtDown = false, litRan = false, litFell = false, litOut = false;
                float q[5] = {}, start3 = 0.0f, end3 = 0.0f, dose0 = 0.0f, char16 = 0.0f, charDown = 0.0f, litChar = 0.0f, litFlail = 0.0f;
                for (int i = 0; i < 20 * 60; ++i) {
                    ps.update(idle, Simulation::kStep);
                    for (int k = 0; k < 5; ++k) {
                        const Pedestrian* p = ps.pedestrians().find(id[k]);
                        if (!p)
                            continue;
                        if (i == 40)
                            q[k] = p->heatQ;
                        const float d = glm::length(glm::vec2(p->position.x, p->position.z) - c);
                        if (k == 0) {
                            caught0 |= p->burning > 0.0f;
                            fled0 |= p->state == Pedestrian::State::Fleeing;
                            dose0 = p->heatDose;
                        } else if (k == 1) {
                            if (i == 0)
                                start3 = d;
                            end3 = i < 8 * 60 ? d : end3;
                            fled3 |= p->state == Pedestrian::State::Fleeing;
                            caught3 |= p->burning > 0.0f;
                        } else if (k == 3) {
                            char16 = std::max(char16, p->charred + p->burning);
                        } else if (k == 4) {
                            caughtDown |= p->burning > 0.0f;
                            charDown = p->charred;
                        }
                    }
                    if (const Pedestrian* p = ps.pedestrians().find(lit)) {
                        const bool up = p->state == Pedestrian::State::Fleeing;
                        litRan |= up && p->burning > 0.0f && glm::length(glm::vec2(p->velocity)) > 2.0f;
                        litFlail = std::max(litFlail, p->flail);
                        litFell |= litRan && (p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Down);
                        litOut |= litFell && p->burning <= 0.0f;
                        litChar = p->charred;
                    }
                }
                std::printf("    heat on them %.1f / %.1f / %.1f / %.2f kW/m2 (lying beside it %.1f); passing at its side: ran %d, caught %d, dose %.0f;"
                            " 3 m off: ran %d (%.1f m -> %.1f m), caught %d; lying beside it: caught %d, charred %.2f;"
                            " set alight: ran %d flailing %.2f, fell %d, flames out %d, charred %.2f\n",
                            q[0], q[1], q[2], q[3], q[4], int(fled0), int(caught0), dose0, int(fled3), start3, end3, int(caught3), int(caughtDown),
                            charDown, int(litRan), litFlail, int(litFell), int(litOut), litChar);
                check(fled0 && !caught0 && dose0 < 350.0f, "walking right past a car fire, they run from it before their clothes catch (dose)", dose0);
                check(fled3 && end3 > start3 + 3.0f, "someone 3 m off runs from the heat", end3 - start3);
                check(!caught3, "...without catching fire", double(caught3));
                check(q[3] < 1.0f && char16 <= 0.0f, "someone 16 m off feels next to nothing (kW/m2)", q[3]);
                check(caughtDown, "someone lying hurt beside it catches fire", double(caughtDown));
                check(charDown > 0.3f, "...and is blackened", charDown);
                check(litRan && litFlail > 0.8f, "someone set alight runs, beating at the flames", litFlail);
                check(litFell && litOut, "...then goes down, and the flames go out", double(litFell && litOut));
                check(litChar > 0.2f, "...blackened by it", litChar);
            }
        }
    }

    reactorChecks(world);
    constructionChecks(world, house);
    heroChecks(world);
    skyscraperChecks(world);

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll destruction checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
