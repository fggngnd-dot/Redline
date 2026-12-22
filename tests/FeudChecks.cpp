// Living city L13: residents' own feuds (memory/Feuds.h).
//   * feuds come from the census ties: a few percent of people, the same every run and the
//     same from either side, causes that fit the tie (neighbours: noise, parking, dogs);
//   * heat: words when it simmers, blows when it's bad; not twice in a day; it cools back
//     over days; after a fight or two some let it go; a dead or departed one ends it;
//   * saved and read back the same;
//   * in the street: two who are at odds meet, one walks over and they have it out (subtitled
//     lines, both arguing), then go their ways; a bad one comes to fists.
#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "fight/FightSystem.h"
#include "life/Census.h"
#include "life/Life.h"
#include "memory/Feuds.h"
#include "memory/Ties.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

using namespace sandbox;
using namespace sandbox::memory;

namespace {
int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}
} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation sim(world);
    sim.body().setClock(3.0 * 24.0 + 12.5);
    sim.pedestrians().hour = 12.5f;
    const life::Census& census = sim.life().census();
    FeudBook& book = sim.feuds();
    const double now = sim.body().clock();

    std::printf("Who's at odds:\n");
    ResidentId hot = 0, hotFoe = 0; // a pair that'd clash today
    {
        int people = 0, feuding = 0, symmetric = 0, pairs = 0, causeFits = 0, stable = 0;
        int causes[int(FeudCause::Count)] = {};
        for (int bz = 90; bz < 150; bz += 3)
            for (int bx = 90; bx < 150; bx += 3) {
                if (!census.inside(bx, bz) || census.block(bx, bz).homes < 2)
                    continue;
                const ResidentId id = census.residentOn(bx, bz, 0);
                if (!id)
                    continue;
                ++people;
                const std::vector<Feud> fs = book.feudsOf(id, now);
                feuding += fs.empty() ? 0 : 1;
                const std::vector<Tie> ties = tiesOf(census, id);
                for (const Feud& f : fs) {
                    ++pairs;
                    ++causes[int(f.cause)];
                    const ResidentId foe = f.a == id ? f.b : f.a;
                    const Feud back = book.feud(foe, id, now);
                    symmetric += (back.cause == f.cause && std::abs(back.heat - f.heat) < 1e-5f) ? 1 : 0;
                    for (const Tie& t : ties)
                        if (t.id == foe) {
                            const bool neighbourly = f.cause == FeudCause::Noise || f.cause == FeudCause::Parking || f.cause == FeudCause::Dog;
                            const bool fits = t.kind == TieKind::Neighbour ? neighbourly
                                              : t.kind == TieKind::Workmate ? (f.cause == FeudCause::Work || f.cause == FeudCause::Money)
                                              : t.kind == TieKind::Kin     ? (f.cause == FeudCause::Family || f.cause == FeudCause::Money)
                                                                           : (f.cause == FeudCause::Ex || f.cause == FeudCause::Money);
                            causeFits += fits ? 1 : 0;
                        }
                    if (!hot && book.clashKind(f, now) != Clash::None && !census.resident(foe).gone) {
                        hot = id;
                        hotFoe = foe;
                    }
                }
                const std::vector<Feud> again = book.feudsOf(id, now);
                stable += again.size() == fs.size() ? 1 : 0;
            }
        const double share = people ? double(feuding) / people : 0.0;
        std::printf("    %d people, %d at odds with someone (%.1f%%), %d feuds: noise %d, parking %d, dogs %d, exes %d, money %d, family %d, work %d\n",
                    people, feuding, share * 100.0, pairs, causes[0], causes[1], causes[2], causes[3], causes[4], causes[5], causes[6]);
        check(people > 200, "a good sample of residents", people);
        check(share > 0.03 && share < 0.15, "some people are at odds with someone, most aren't", share);
        check(pairs > 0 && symmetric == pairs, "the same feud from either side", double(symmetric) / std::max(1, pairs));
        check(pairs > 0 && causeFits == pairs, "over things that fit who they are to each other", double(causeFits) / std::max(1, pairs));
        check(causes[int(FeudCause::Noise)] + causes[int(FeudCause::Parking)] + causes[int(FeudCause::Dog)] > 0, "neighbours over noise, parking, dogs",
              causes[1]);
        check(stable == people, "the same every time (never saved)", stable);
        check(hot != 0, "someone who'd have it out today", hot);
    }

    std::printf("Heat:\n");
    {
        // A pair of neighbours by hand: simmering (words), then bad (blows).
        const ResidentId a = census.residentOn(120, 120, 0), b = census.residentOn(120, 120, 1);
        book.start(a, b, FeudCause::Parking, 0.3f, now);
        Feud f = book.feud(a, b, now);
        check(book.feuding(a, b, now) && book.feuding(b, a, now), "started by hand: at odds both ways", f.heat);
        check(book.clashKind(f, now) == Clash::Words, "simmering: words", f.heat);
        book.record(a, b, Clash::Words, now);
        f = book.feud(a, b, now);
        check(f.heat > 0.3f && f.clashes == 1, "each clash stokes it", f.heat);
        check(book.clashKind(f, now + 2.0) == Clash::None, "not twice in one day", 2.0);
        check(book.clashKind(book.feud(a, b, now + 20.0), now + 20.0) == Clash::Words, "the day after: at it again", 20.0);
        const float later = book.feud(a, b, now + 24.0 * 30.0).heat;
        check(later < f.heat - 0.01f && later >= 0.0f, "a month on it has cooled back", later);
        book.start(a, b, FeudCause::Parking, 0.9f, now);
        check(book.clashKind(book.feud(a, b, now), now) == Clash::Blows, "when it's bad: blows", 0.9);
        // Fights until one lets it go (35% each time after the second): never forever.
        double t = now;
        int fights = 0;
        while (!book.feud(a, b, t).settled && fights < 40) {
            book.record(a, b, Clash::Blows, t);
            t += 24.0;
            ++fights;
        }
        check(book.feud(a, b, t).settled && fights >= 1 && fights < 40, "after a fight or two, someone lets it go", fights);
        check(book.clashKind(book.feud(a, b, t + 48.0), t + 48.0) == Clash::None, "made up: no more", 0);
        book.settle(hot, hotFoe, now);
        check(!book.feuding(hot, hotFoe, now), "settled (a death, a move): over", 0);
    }

    std::printf("Saving:\n");
    {
        std::string s;
        book.save(s);
        FeudBook other(census);
        std::istringstream in(s);
        std::string line;
        int lines = 0;
        while (std::getline(in, line))
            lines += other.loadLine(line) ? 1 : 0;
        std::string s2;
        other.save(s2);
        check(lines == book.touched() && lines >= 2, "feud lines read back", lines);
        check(s.size() == s2.size(), "and save the same again", double(s2.size()));
        check(!other.loadLine("memorial 1 2 3"), "other lines aren't ours", 0);
        book.clear();
        book.loadLine(s.substr(0, s.find('\n')));
    }

    std::printf("In the street:\n");
    {
        SimInput idle;
        for (int i = 0; i < 60 * 3; ++i)
            sim.update(idle, Simulation::kStep);
        sim.fight().ambient = false; // (strangers' fights would muddle it)
        const bool staged = sim.stageFeud(false);
        const Simulation::FeudScene sc = sim.feudScene();
        check(staged && sc.a && sc.b, "two residents near Teo fall out", staged);
        bool arguing = false, both = false, over = false;
        int lines = 0;
        float met = -1.0f;
        for (int i = 0; i < 60 * 60 && !over; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const auto& bk : sim.pedestrians().takeBarks())
                lines += (bk.who == sc.a || bk.who == sc.b) ? 1 : 0;
            const Pedestrian* a = sim.pedestrians().find(sc.a);
            const Pedestrian* b = sim.pedestrians().find(sc.b);
            if (a && b && a->activity == motion::Activity::Argue && b->activity == motion::Activity::Argue) {
                both = true;
                if (met < 0.0f)
                    met = glm::length(a->position - b->position);
            }
            arguing |= sim.feudScene().stage == 1;
            over = sim.feudScene().a == 0;
        }
        std::printf("    face to face at %.1f m, %d lines\n", double(met), lines);
        check(arguing, "one walks over and they have it out", arguing);
        check(both && met > 0.6f && met < 2.6f, "face to face, both going at it", met);
        check(lines >= 3, "back and forth (subtitles)", lines);
        check(over, "then it's over and they go their ways", over);
        const Pedestrian* a = sim.pedestrians().find(sc.a);
        check(!a || !a->keep, "back to their day", 0);
        check(book.feud(sc.ra, sc.rb, sim.body().clock()).clashes >= 1, "it's on the record (saved)", 0);

        // A bad one: fists.
        for (int i = 0; i < 60 * 5; ++i)
            sim.update(idle, Simulation::kStep);
        const bool fight = sim.stageFeud(true);
        const Simulation::FeudScene sf = sim.feudScene();
        bool swinging = false;
        for (int i = 0; i < 60 * 20 && !swinging; ++i) {
            sim.update(idle, Simulation::kStep);
            const Pedestrian* x = sim.pedestrians().find(sf.a);
            const Pedestrian* y = sim.pedestrians().find(sf.b);
            swinging = x && y && x->inFight && y->inFight;
        }
        check(fight && swinging, "a bad one comes to fists", swinging);

        // Left to itself: a feuding pair who run into each other.
        for (int i = 0; i < 60 * 150 && sim.feudScene().a; ++i)
            sim.update(idle, Simulation::kStep);
        // (No clash comes straight after another: wait that out first, or the pair have long
        // walked their separate ways by the time anyone looks.)
        for (int i = 0; i < 60 * 50; ++i)
            sim.update(idle, Simulation::kStep);
        const int before = sim.feudClashes();
        const ResidentId p1 = hot, p2 = hotFoe;
        book.start(p1, p2, FeudCause::Noise, 0.35f, sim.body().clock() - 48.0);
        const glm::vec3 me = sim.player().feet();
        int already = 0;
        for (const auto& pp : sim.pedestrians().people())
            already += pp->resident == p1 || pp->resident == p2;
        const uint32_t id1 = sim.pedestrians().spawnResident(*world, p1, census.resident(p1).look, {me.x + 6.0f, me.z + 3.0f}, 0.0f, false).id;
        const uint32_t id2 = sim.pedestrians().spawnResident(*world, p2, census.resident(p2).look, {me.x + 6.0f, me.z + 12.0f}, 3.1f, false).id;
        std::printf("    already out %d, spawned %u %u\n", already, id1, id2);
        bool found = false;
        for (int i = 0; i < 60 * 90 && !found; ++i) {
            sim.update(idle, Simulation::kStep);
            const Simulation::FeudScene& s = sim.feudScene();
            found = s.a && ((s.ra == p1 && s.rb == p2) || (s.ra == p2 && s.rb == p1));
        }
        std::printf("    still here: %d %d\n", sim.pedestrians().find(id1) != nullptr, sim.pedestrians().find(id2) != nullptr);
        std::printf("    clashes so far %d, stars %d, scene %u\n", sim.feudClashes(), sim.services().wanted().stars(), sim.feudScene().a);
        for (const auto& pp : sim.pedestrians().people())
            if (pp->resident == p1 || pp->resident == p2)
                std::printf("    resident %u: state %d keep %d stationed %d hidden %d inFight %d hurt %d at %.1f %.1f (Teo %.1f m)\n", pp->resident,
                            int(pp->state), int(pp->keep), int(pp->stationed), int(pp->hidden), int(pp->inFight), int(pp->wounds.hurt()),
                            double(pp->position.x), double(pp->position.z), double(glm::length(pp->position - sim.player().feet())));
        {
            const memory::Feud f = book.feud(p1, p2, sim.body().clock());
            std::printf("    their feud: heat %.2f clashes %d settled %d, kind now %d\n", double(f.heat), f.clashes, int(f.settled), int(book.clashKind(f, sim.body().clock())));
        }
        check(found && sim.feudClashes() > before, "two at odds run into each other: it comes out by itself", sim.feudClashes() - before);
    }

    if (g_failures)
        std::printf("\n%d feud check(s) FAILED\n", g_failures);
    else
        std::printf("\nAll feud checks passed\n");
    return g_failures ? 1 : 0;
}
