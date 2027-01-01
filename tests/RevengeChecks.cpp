// Living city L7: the people round each resident, and what happens when Teo hurts one of them
// (memory/Ties.h, memory/Revenge.h).
//   * ties: everyone has a household, family elsewhere, friends, workmates and neighbours,
//     the same every run, strongest first;
//   * a killing reaches them: the household and family take it hardest (some for good),
//     a neighbour is shaken; a hurt reaches only family and close friends;
//   * resolve: the worst wrongs and the most nerve go furthest; fear holds people back;
//     time cools it (slowly for family); each failed try makes the next worse;
//   * the revenge fields and the memorials are saved and read back the same;
//   * memorials are cleared away after two weeks, their vigil falls the evening after;
//   * in the street: someone who wants revenge comes at him with a friend behind them; a
//     clerk with a grudge won't serve him; the family hold a vigil at the memorial.
#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "life/Census.h"
#include "life/Life.h"
#include "memory/Memory.h"
#include "memory/Revenge.h"
#include "memory/Ties.h"
#include "services/Wanted.h"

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

    // A resident with a family at home, on a busy block.
    life::ResidentId victim = 0;
    for (int bz = 90; bz < 140 && !victim; ++bz)
        for (int bx = 90; bx < 140 && !victim; ++bx)
            if (census.inside(bx, bz) && census.block(bx, bz).homes >= 6 && census.block(bx, bz).householdSize >= 2)
                victim = census.residentOn(bx, bz, 0);

    std::printf("Ties:\n");
    std::vector<Tie> ties = tiesOf(census, victim);
    {
        int kinds[int(TieKind::Count)] = {};
        bool sorted = true;
        for (size_t k = 0; k < ties.size(); ++k) {
            kinds[int(ties[k].kind)] += 1;
            if (k && ties[k].strength > ties[k - 1].strength + 1e-6f)
                sorted = false;
        }
        std::printf("    %s: %zu ties (household %d, kin %d, friends %d, workmates %d, neighbours %d)\n", census.resident(victim).name().c_str(),
                    ties.size(), kinds[0], kinds[1], kinds[2], kinds[3], kinds[4]);
        check(ties.size() >= 5 && ties.size() <= 16, "a handful of people close to them", double(ties.size()));
        check(kinds[int(TieKind::Household)] >= 1 && kinds[int(TieKind::Kin)] >= 1 && kinds[int(TieKind::Friend)] >= 1,
              "family at home and elsewhere, and friends", kinds[1]);
        check(sorted, "strongest first", sorted);
        const std::vector<Tie> again = tiesOf(census, victim);
        bool same = again.size() == ties.size();
        for (size_t k = 0; same && k < ties.size(); ++k)
            same = again[k].id == ties[k].id && again[k].kind == ties[k].kind;
        check(same, "the same every time (never saved)", same);
        bool valid = true;
        for (const Tie& t : ties)
            valid = valid && census.valid(t.id) && t.id != victim;
        check(valid, "all real residents, none of them themselves", valid);
        for (const Tie& t : ties)
            if (t.kind == TieKind::Household || t.kind == TieKind::Kin || t.kind == TieKind::Friend) {
                const std::string w = relationWord(census, t.id, victim, t.kind);
                std::printf("    %s calls them \"%s\" (%s)\n", census.resident(t.id).name().c_str(), w.c_str(), tieName(t.kind));
                check(!w.empty(), "with a word for how they're close", 1);
                break;
            }
        // Nerve: spread out, the same for a person every time.
        float lo = 1.0f, hi = 0.0f;
        for (int u = 0; u < 200; ++u) {
            const life::ResidentId id = census.residentOn(life::Census::blockXOf(victim), life::Census::blockZOf(victim), u % 6);
            const float n = nerveOf(census, id + uint32_t(u / 6) * 0);
            lo = std::min(lo, n), hi = std::max(hi, n);
        }
        for (const Tie& t : ties)
            lo = std::min(lo, nerveOf(census, t.id)), hi = std::max(hi, nerveOf(census, t.id));
        std::printf("    nerve from %.2f to %.2f\n", double(lo), double(hi));
        check(hi - lo > 0.2f && nerveOf(census, victim) == nerveOf(census, victim), "some will do something, some won't", hi - lo);
    }

    std::printf("Word of a killing:\n");
    const double now = sim.body().clock();
    MemoryStore mem;
    const int heard = spreadHarm(mem, census, victim, true, now, {10.0f, 20.0f}, 0xABCDu, 7);
    ResidentId family = 0, neighbour = 0;
    for (const Tie& t : ties) {
        if (!family && t.kind == TieKind::Household)
            family = t.id;
        if (!neighbour && t.kind == TieKind::Neighbour)
            neighbour = t.id;
    }
    {
        const PersonMemory* f = mem.find(family);
        const PersonMemory* n = neighbour ? mem.find(neighbour) : nullptr;
        std::printf("    %d heard; family: attitude %.2f grudge %d lost %u; neighbour: attitude %.2f\n", heard, f ? double(f->attitude) : 0.0,
                    f ? int(f->grudge) : -1, f ? f->lost : 0u, n ? double(n->attitude) : 0.0);
        check(heard >= int(ties.size()) - 1, "everyone close hears", heard);
        check(f && f->has(Deed::KinKilled) && f->lost == victim && f->hearsay, "the family hear he killed one of theirs", f ? 1 : 0);
        check(f && f->attitude < -0.6f, "and hate him for it", f ? f->attitude : 0.0f);
        check(f && f->outfit == 0xABCDu && mem.recognition(family, now + 1.0, 0xABCDu) > 0.3f, "and would know him by what he wore",
              mem.recognition(family, now + 1.0, 0xABCDu));
        if (n) {
            check(n->has(Deed::FriendKilled) && n->attitude > f->attitude, "a neighbour is shaken, less than family", n->attitude);
        }
        int grudges = 0;
        for (const Tie& t : ties)
            grudges += mem.find(t.id) && mem.find(t.id)->grudge;
        check(grudges >= 1, "some hold it for good", grudges);
        // A hurt reaches only family and close friends.
        MemoryStore hurt;
        const int heardHurt = spreadHarm(hurt, census, victim, false, now, {0, 0}, 1u);
        int workmates = 0;
        for (const Tie& t : ties)
            workmates += (t.kind == TieKind::Workmate || t.kind == TieKind::Neighbour) && hurt.find(t.id);
        check(heardHurt > 0 && heardHurt < heard && workmates == 0, "a beating reaches family and friends only", heardHurt);
    }

    std::printf("Resolve:\n");
    {
        PersonMemory m;
        m.id = 1;
        m.grudge = true;
        m.attitude = -0.9f;
        m.deeds.push_back({Deed::KinKilled, now});
        const float bold = revengeResolve(m, 0.9f, now + 24.0), timid = revengeResolve(m, 0.1f, now + 24.0);
        const float middling = revengeResolve(m, 0.4f, now + 24.0);
        m.fear = 0.9f;
        const float afraid = revengeResolve(m, 0.4f, now + 24.0);
        m.fear = 0.0f;
        const float yearOn = revengeResolve(m, 0.9f, now + 24.0 * 400.0);
        m.revengeTries = 2;
        const float tried = revengeResolve(m, 0.4f, now + 24.0);
        std::printf("    bold %.2f (%s), timid %.2f (%s), afraid %.2f, a year on %.2f, after two tries %.2f\n", double(bold),
                    revengeStageName(revengeStage(bold)), double(timid), revengeStageName(revengeStage(timid)), double(afraid), double(yearOn),
                    double(tried));
        check(revengeStage(bold) >= RevengeStage::Ambush, "a bold brother of the dead comes for him", bold);
        check(revengeStage(timid) <= RevengeStage::Confront && timid < bold, "a timid one less so", timid);
        check(afraid < middling * 0.5f, "fear holds them back", afraid);
        check(yearOn < bold && yearOn > bold * 0.3f, "a year cools it, but family don't let go", yearOn);
        check(tried > middling + 0.2f, "every try that fails makes the next worse", tried);
        PersonMemory n;
        n.grudge = true;
        n.attitude = -0.6f;
        n.deeds.push_back({Deed::Needled, now});
        check(revengeStage(revengeResolve(n, 0.9f, now)) <= RevengeStage::Shun, "a needling earns a cold shoulder, not a beating",
              revengeResolve(n, 0.9f, now));
        PersonMemory w;
        w.grudge = true;
        w.attitude = -0.8f;
        w.deeds.push_back({Deed::Hurt, now});
        check(revengeResolve(w, 0.6f, now + 24.0 * 200.0) < revengeResolve(w, 0.6f, now + 24.0) * 0.25f, "a beating is let go of in a season",
              revengeResolve(w, 0.6f, now + 24.0 * 200.0));
    }

    std::printf("The director:\n");
    {
        RevengeDirector dir;
        dir.reach = 1e9f;
        RevengePlan plan;
        const bool any = dir.next(mem, census, now + 24.0, {0, 0}, plan);
        std::printf("    %s: %s, %zu with them, weapon %d: \"%s\"\n", any ? census.resident(plan.avenger).name().c_str() : "nobody",
                    revengeStageName(plan.stage), plan.crew.size(), int(plan.weapon), plan.line.c_str());
        check(any && plan.stage >= RevengeStage::Confront, "someone close to the dead comes for him", int(plan.stage));
        check(!plan.line.empty(), "and says why", double(plan.line.size()));
        bool crewOk = true;
        for (ResidentId c : plan.crew)
            crewOk = crewOk && c != plan.avenger && c != victim;
        check(crewOk, "with the living", crewOk);
        if (any) {
            RevengeDirector::tried(mem, plan.avenger, now + 24.0);
            RevengePlan again;
            check(!dir.next(mem, census, now + 25.0, {0, 0}, again) || again.avenger != plan.avenger, "then they hold off a while", 0);
            check(mem.find(plan.avenger)->revengeTries == 1, "and the try is counted", mem.find(plan.avenger)->revengeTries);
        }
        RevengeDirector nearOnly;
        RevengePlan far;
        check(!nearOnly.next(mem, census, now + 48.0, {1e6f, 1e6f}, far), "nobody comes from across the island", 0);
    }

    std::printf("Saved:\n");
    {
        std::ostringstream out;
        mem.save(out);
        MemoryStore back;
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line))
            back.loadLine(line);
        const PersonMemory *a = mem.find(family), *b = back.find(family);
        check(a && b && a->lost == b->lost && a->lostTie == b->lostTie && a->revengeTries == b->revengeTries &&
                  std::abs(a->revengeAt - b->revengeAt) < 0.01 && b->has(Deed::KinKilled),
              "who they lost and their tries read back the same", b ? b->lost : 0);
        Memorials ms;
        ms.add(victim, "Dana Ruiz", {1.0f, 2.0f, 3.0f}, 0.5f, now);
        ms.add(victim + 1, "Lee Okafor", {100.0f, 2.0f, 3.0f}, 1.0f, now - 30.0).vigilHeld = true;
        std::ostringstream mo;
        ms.save(mo);
        Memorials mb;
        std::istringstream mi(mo.str());
        int lines = 0;
        while (std::getline(mi, line))
            lines += mb.loadLine(line);
        check(lines == 2 && mb.all().size() == 2 && mb.all()[0].name == "Dana Ruiz" && mb.all()[1].vigilHeld &&
                  std::abs(mb.all()[0].at.z - 3.0f) < 0.01f,
              "memorials read back the same", lines);
        // The vigil the evening after; cleared away after two weeks.
        Memorials v;
        v.add(victim, "Dana Ruiz", {0, 0, 0}, 0.0f, now);
        check(!v.vigilDue(now + 2.0, 14.0), "no vigil in the afternoon it happened", 0);
        check(v.vigilDue(now + 30.0, 20.0) != nullptr, "a vigil the next evening", 1);
        v.add(victim, "Dana Ruiz", {1, 0, 0}, 0.0f, now + 1.0);
        check(v.all().size() == 1, "a second death on the same spot joins the first memorial", double(v.all().size()));
        const int c0 = v.all()[0].candles;
        v.step(now + 72.0);
        check(v.all()[0].candles >= c0, "people bring candles", v.all()[0].candles);
        v.step(now + Memorials::kKeepHours + 24.0);
        check(v.all().empty(), "cleared away after two weeks", double(v.all().size()));
    }

    std::printf("In the street:\n");
    {
        SimInput idle;
        for (int i = 0; i < 60 * 3; ++i)
            sim.update(idle, Simulation::kStep);
        // Someone whose sister he killed, with nerve, not afraid: sent at him.
        MemoryStore& sm = sim.memory();
        spreadHarm(sm, census, victim, true, sim.body().clock() - 30.0, {0, 0}, memory::outfitHash(sim.describePlayer()));
        for (const Tie& t : ties)
            if (PersonMemory* m = sm.find(t.id)) {
                m->fear = 0.0f;
                if (t.kind == TieKind::Household || t.kind == TieKind::Kin)
                    m->grudge = true;
            }
        const bool sent = sim.sendAvenger();
        std::vector<uint32_t> av = sim.avengers();
        float nearest = 1e9f;
        for (uint32_t id : av)
            if (const Pedestrian* p = sim.pedestrians().find(id))
                nearest = std::min(nearest, glm::length(p->position - sim.player().feet()));
        std::printf("    sent %d: %zu came, nearest %.1f m\n", int(sent), av.size(), double(nearest));
        check(sent && !av.empty(), "someone comes for him", double(av.size()));
        check(nearest > 8.0f && nearest < 30.0f, "from up the street, not out of thin air beside him", nearest);
        bool fighting = false, shouted = false;
        for (int i = 0; i < 60 * 12 && !fighting; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const auto& b : sim.pedestrians().takeBarks())
                for (uint32_t id : av)
                    shouted = shouted || b.who == id;
            for (uint32_t id : av)
                if (const Pedestrian* p = sim.pedestrians().find(id))
                    fighting = fighting || p->state == Pedestrian::State::Fighting || glm::length(p->position - sim.player().feet()) < 3.0f;
        }
        check(shouted, "shouting why", shouted);
        check(fighting, "and comes at him", fighting);
        check(sim.revengeTries() == 1, "one try", sim.revengeTries());

        // A clerk at a stall who hates him won't serve him; one who doesn't, will.
        const glm::vec3 me = sim.player().feet();
        const glm::vec2 stall{me.x + 6.0f, me.z};
        Pedestrian& clerk = sim.pedestrians().spawnResident(*world, family, census.resident(family).look, stall, 0.0f, true);
        const glm::vec3 post = clerk.post;
        const uint32_t outfit = memory::outfitHash(sim.describePlayer());
        sm.saw(family, sim.body().clock(), {stall.x, stall.y}, outfit, 77);
        sm.find(family)->outfit = outfit;
        check(sim.refusesService(post), "a clerk whose family he killed won't serve him", sim.refusesService(post));
        sm.find(family)->grudge = false;
        sm.find(family)->attitude = 0.3f;
        sm.find(family)->deeds.clear();
        check(!sim.refusesService(post), "a clerk who doesn't mind him will", 0);

        // The vigil: family and friends round the memorial.
        const float yaw = sim.player().yaw();
        const int came = sim.stageMemorial(me + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 4.0f, yaw, true);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        int there = 0;
        for (uint32_t id : sim.mourners())
            if (const Pedestrian* p = sim.pedestrians().find(id); p && glm::length(p->position - sim.memorials().all().back().at) < 4.0f)
                ++there;
        std::printf("    vigil: %d came, %d standing round it; %zu memorials\n", came, there, sim.memorials().all().size());
        check(came >= 3 && there >= 3, "family and friends gather at the memorial", there);
    }

    std::printf("%s\n", g_failures == 0 ? "All revenge checks passed." : "SOME REVENGE CHECKS FAILED");
    return g_failures == 0 ? 0 : 1;
}
