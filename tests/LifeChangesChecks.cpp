// Living city L12: lives that move on (life/Changes.h).
//   * the city's own turnover: in a fortnight a few people in a thousand move, change jobs,
//     lose one, retire or have a baby; the same every run; nothing in the first fortnight;
//   * moves and new jobs show in who the census says they are now (home, work);
//   * the dead stay dead: never picked to walk the street again; a funeral at the nearest
//     church five to eight days on; people who leave town are gone from the day they go;
//   * a clerk who quits is no longer at the till;
//   * the neighbourhood news lists all of it; saved and read back the same;
//   * in the street: a resident killed in a fight stays dead; their funeral gathers family
//     and friends outside the church.
#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "life/Census.h"
#include "life/Changes.h"
#include "life/Life.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

using namespace sandbox;
using namespace sandbox::life;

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
    sim.body().setClock(3.0 * 24.0 + 9.0);
    sim.pedestrians().hour = 9.0f;
    LifeSystem& life = sim.life();
    const Census& census = life.census();
    LifeChanges& ch = life.changes();

    // Adults on a run of blocks downtown-ish.
    std::vector<ResidentId> people;
    for (int bz = 100; bz < 130 && people.size() < 20000; ++bz)
        for (int bx = 100; bx < 130 && people.size() < 20000; ++bx)
            if (census.inside(bx, bz))
                for (int u = 0; u < census.block(bx, bz).homes; ++u)
                    if (census.baseResident(census.residentOn(bx, bz, u)).age >= 18)
                        people.push_back(census.residentOn(bx, bz, u));
    std::printf("Turnover (%zu adults):\n", people.size());
    {
        int counts[int(LifeEventKind::Count)] = {};
        int first = 0;
        for (ResidentId id : people) {
            LifeEventKind k;
            int bx, bz;
            first += turnoverOf(census, id, 0, k, bx, bz);
            if (turnoverOf(census, id, 5, k, bx, bz))
                counts[int(k)] += 1;
        }
        const double n = double(people.size());
        std::printf("    a fortnight: %d moved, %d new jobs, %d lost jobs, %d retired, %d babies\n", counts[0], counts[1], counts[2], counts[3],
                    counts[4]);
        check(first == 0, "nothing changes in the first fortnight", first);
        check(counts[0] / n > 0.002 && counts[0] / n < 0.008, "about one in two hundred moves house a fortnight", counts[0] / n);
        check(counts[1] > 0 && counts[2] > 0 && counts[4] > 0, "jobs come and go, babies are born", counts[4]);
        // The same every run.
        bool same = true;
        for (size_t i = 0; i < people.size() && i < 3000; ++i) {
            LifeEventKind a, b;
            int ax = 0, az = 0, bx = 0, bz = 0;
            const bool x = turnoverOf(census, people[i], 7, a, ax, az), y = turnoverOf(census, people[i], 7, b, bx, bz);
            same = same && x == y && (!x || (a == b && ax == bx && az == bz));
        }
        check(same, "the same every run", same);
    }

    std::printf("Who they are now:\n");
    {
        // Someone who moved in fortnight 3: by fortnight 4 the census has them at the new place.
        ResidentId mover = 0, jobber = 0;
        int mx = 0, mz = 0, jx = 0, jz = 0;
        for (ResidentId id : people) {
            LifeEventKind k;
            int bx, bz;
            if (!mover && turnoverOf(census, id, 3, k, bx, bz) && k == LifeEventKind::Moved)
                mover = id, mx = bx, mz = bz;
            if (!jobber && turnoverOf(census, id, 3, k, bx, bz) && k == LifeEventKind::NewJob)
                jobber = id, jx = bx, jz = bz;
        }
        ch.setClock(LifeChanges::kEpochHours * 2.5);
        const Resident before = census.resident(mover);
        ch.setClock(LifeChanges::kEpochHours * 4.5);
        const Resident after = census.resident(mover), job = census.resident(jobber);
        std::printf("    %s: block %d,%d -> %d,%d\n", after.name().c_str(), before.homeBx, before.homeBz, after.homeBx, after.homeBz);
        bool movedAgain = false;
        for (int e = 4; e <= 4; ++e) {
            LifeEventKind k;
            int bx, bz;
            movedAgain = turnoverOf(census, mover, e, k, bx, bz) && k == LifeEventKind::Moved;
        }
        check(mover && !before.moved && after.moved && (movedAgain || (after.homeBx == mx && after.homeBz == mz)), "a mover lives at the new place",
              after.homeBx);
        check(after.name() == before.name() && after.age == before.age, "and is still the same person", 1);
        check(jobber && job.newJob && job.workBx >= 0, "someone with a new job works at the new place", jx * 1000 + jz);
        ch.setClock(sim.body().clock());
    }

    std::printf("The dead and the leavers:\n");
    const ResidentId victim = people[people.size() / 2];
    const double now = sim.body().clock();
    {
        ch.died(victim, now);
        check(census.resident(victim).gone == 1, "the dead are dead", census.resident(victim).gone);
        check(!life.whereNow(census.resident(victim)).outside, "and never out on the street", 0);
        const LifeChanges::Funeral* f = ch.funeralFor(victim);
        const double days = f ? (f->day - now) / 24.0 : 0.0;
        std::printf("    funeral in %.1f days at block %d,%d\n", days, f ? f->churchBx : -1, f ? f->churchBz : -1);
        check(f && days >= 4.0 && days <= 10.0, "a funeral five to eight days on", days);
        check(f && f->churchBx >= 0 && (census.block(f->churchBx, f->churchBz).amenities & AmChurch), "at a church", 1);
        check(f && int(f->day / 24.0) % 7 != 6, "not on a Sunday", f ? int(f->day / 24.0) % 7 : -1);
        check(!ch.funeralAt(f->day + 8.0) && ch.funeralAt(f->day + 11.0) == ch.funerals().data(), "in the late morning", 1);
        const ResidentId leaver = people[people.size() / 3];
        ch.leaveTown(leaver, now + 48.0);
        check(census.resident(leaver).gone == 0, "a leaver is still about while they pack", 0);
        ch.setClock(now + 49.0);
        check(census.resident(leaver).gone == 2 && ch.leavers(now + 49.0) == 1, "and gone once they've left", census.resident(leaver).gone);
        ch.setClock(now);
        // The walker picker never puts the dead on the street.
        const Resident v = census.resident(victim);
        int seen = 0;
        std::vector<ResidentId> none;
        for (int k = 0; k < 400; ++k) {
            Walker w;
            if (life.pickWalker(v.home, uint64_t(k) * 7919u, none, w) && w.who.id == victim)
                ++seen;
        }
        check(seen == 0, "nobody meets a dead man in the street", seen);
        // A clerk who quits.
        ResidentId clerk = 0;
        for (ResidentId id : people)
            if (census.resident(id).employed() && census.resident(id).job != Occupation::Student) {
                clerk = id;
                break;
            }
        ch.quitJob(clerk, now - 1.0);
        check(!census.resident(clerk).employed() && census.resident(clerk).job == Occupation::Unemployed, "a clerk who quits isn't at work", 0);
    }

    std::printf("News and saves:\n");
    {
        const Resident v = census.baseResident(victim);
        const auto news = ch.news(census, now - 24.0 * 60.0, now + 1.0, v.homeBx, v.homeBz, 3);
        bool hasDeath = false;
        for (const LifeEvent& e : news)
            hasDeath = hasDeath || (e.kind == LifeEventKind::Died && e.who == victim);
        std::printf("    %zu bits of neighbourhood news\n", news.size());
        check(hasDeath, "the neighbourhood hears who was killed", hasDeath);
        std::ostringstream out;
        ch.save(out);
        LifeChanges back;
        std::istringstream in(out.str());
        std::string line;
        int lines = 0;
        while (std::getline(in, line))
            lines += back.loadLine(line);
        check(lines >= 4 && back.dead(victim) && back.funeralFor(victim) && back.funeralFor(victim)->churchBx == ch.funeralFor(victim)->churchBx &&
                  back.leavers(now + 49.0) == 1,
              "saved and read back the same", lines);
    }

    std::printf("In the street:\n");
    {
        SimInput idle;
        for (int i = 0; i < 60 * 2; ++i)
            sim.update(idle, Simulation::kStep);
        // A resident on the sidewalk dies (in a fight that wasn't his): they stay dead.
        Pedestrian* d = nullptr;
        for (const auto& p : sim.pedestrians().people())
            if (p->resident && p->role == Pedestrian::Role::Civilian && !p->stationed && !life.changes().dead(p->resident)) {
                d = p.get();
                break;
            }
        check(d != nullptr, "a resident in the street", d ? 1 : 0);
        if (d) {
            const ResidentId rid = d->resident;
            d->wounds.dead = true;
            for (int i = 0; i < 60; ++i)
                sim.update(idle, Simulation::kStep);
            check(life.changes().dead(rid), "a resident who dies is dead for good", life.changes().dead(rid));
        }
        // A funeral: family and friends outside the church.
        const int came = sim.holdFuneral(victim);
        const LifeChanges::Funeral* f = life.changes().funeralFor(victim);
        for (int i = 0; i < 30; ++i)
            sim.update(idle, Simulation::kStep);
        int there = 0;
        for (uint32_t id : sim.funeralGoers())
            if (const Pedestrian* p = sim.pedestrians().find(id); p && f && glm::length(glm::vec2(p->position.x, p->position.z) - f->door) < 8.0f)
                ++there;
        std::printf("    funeral: %d came, %d outside the church\n", came, there);
        check(came >= 3 && there >= 3, "family and friends gather at the church", there);
        bool noneGone = true;
        for (uint32_t id : sim.funeralGoers())
            if (const Pedestrian* p = sim.pedestrians().find(id))
                noneGone = noneGone && !life.changes().gone(p->resident, sim.body().clock()) && p->resident != victim;
        check(noneGone, "the living, not the dead or the departed", noneGone);
    }

    std::printf("%s\n", g_failures == 0 ? "All life-changes checks passed." : "SOME LIFE-CHANGES CHECKS FAILED");
    return g_failures == 0 ? 0 : 1;
}
