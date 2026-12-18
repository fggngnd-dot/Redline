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
//
// Run RedlineDestructionChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "Pedestrians.h"
#include "World.h"
#include "services/Services.h"
#include "WorldMeshes.h"
#include "destruction/BuildingFire.h"
#include "destruction/Convex.h"
#include "destruction/DestructionSystem.h"
#include "destruction/DestructionView.h"
#include "destruction/Structure.h"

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

int main()
{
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

    // A house fire: the fire department is called, comes and puts it out.
    // (A plain fire near a firehouse is out before flashover: tested above with BuildingFire.)
    {
        Simulation fire(world); // with traffic and people: the engines drive in from the firehouse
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

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll destruction checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
