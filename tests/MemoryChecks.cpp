// Living city L3: what Shy Town's residents remember of Teo (memory/Memory.h).
//   * a stranger passed once fades within a day or two; meeting again and again
//     makes it last (the spacing effect); being robbed or hurt is never forgotten;
//   * a change of clothes throws a casual acquaintance, not someone who knows him;
//   * deeds move attitude and fear; the faded and unremarkable are dropped;
//   * the save lines read back the same;
//   * in the street: needling a resident is remembered, and a resident who knows
//     him waves and says hello when they see him, by name if they know it.
#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "memory/Memory.h"
#include "memory/Social.h"
#include "life/Life.h"
#include "fight/FightSystem.h"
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
    std::printf("Forgetting:\n");
    {
        MemoryStore m;
        m.saw(1, 0.0, {0, 0}, 7, 100);
        const float day1 = m.find(1)->recall(24.0), week = m.find(1)->recall(24.0 * 7);
        std::printf("    passed once: %.2f after a day, %.3f after a week\n", double(day1), double(week));
        check(day1 < 0.45f, "a stranger passed once is half forgotten by tomorrow", day1);
        check(week < 0.01f, "and gone in a week", week);
        // The barista: every weekday morning for three weeks.
        for (int d = 0; d < 21; ++d)
            if (d % 7 < 5)
                m.saw(2, double(d) * 24.0 + 8.0, {0, 0}, 7, 200 + d);
        const PersonMemory* b = m.find(2);
        const float later = b->recall(20.0 * 24.0 + 8.0 + 24.0 * 14.0);
        std::printf("    15 mornings: %u meetings, recall two weeks after the last %.2f (strength %.0f h)\n", unsigned(b->meetings),
                    double(later), double(b->strength));
        check(b->meetings == 15, "each morning a separate meeting", b->meetings);
        check(later > 0.6f, "someone he sees every morning still knows him two weeks on", later);
        // Robbed once at gunpoint.
        m.note(3, Deed::Robbed, 0.0, {0, 0});
        const float year = m.find(3)->recall(24.0 * 365.0);
        check(year > 0.5f, "a robbery is remembered a year on", year);
        check(m.find(3)->attitude < -0.5f && m.find(3)->fear > 0.5f, "and leaves them hating and afraid of him", m.find(3)->attitude);
        // The same meeting doesn't count twice; a quick return is the same meeting.
        m.saw(4, 0.0, {0, 0}, 7, 400);
        m.saw(4, 0.1, {0, 0}, 7, 400);
        m.saw(4, 0.2, {0, 0}, 7, 401);
        check(m.find(4)->meetings == 1, "walking round the block and back is one meeting", m.find(4)->meetings);
        // Clothes: two meetings in one outfit, then a new one.
        m.saw(5, 0.0, {0, 0}, 7, 500);
        m.saw(5, 10.0, {0, 0}, 7, 501);
        const float same = m.recognition(5, 12.0, 7), changed = m.recognition(5, 12.0, 99);
        check(changed < same * 0.7f, "a change of clothes throws a casual acquaintance", changed / std::max(0.01f, same));
        m.find(2)->knowsName = true;
        check(m.recognition(2, 21.0 * 24.0, 99) > 0.7f, "but not someone who knows him", m.recognition(2, 21.0 * 24.0, 99));
        // Forgetting drops the faded strangers, keeps the rest.
        m.forget(24.0 * 30.0);
        check(!m.find(1) && !m.find(4), "faded strangers are dropped", double(m.size()));
        check(m.find(2) && m.find(3), "the barista and the robbery victim stay", double(m.size()));
        // Save and load.
        std::ostringstream out;
        m.save(out);
        MemoryStore back;
        std::istringstream in(out.str());
        std::string line;
        int lines = 0;
        while (std::getline(in, line))
            lines += back.loadLine(line);
        const PersonMemory *a = m.find(3), *c = back.find(3);
        check(lines == int(m.size()) && c && c->deeds.size() == a->deeds.size() && std::abs(c->attitude - a->attitude) < 0.01f &&
                  std::abs(c->strength - a->strength) < 0.1f && back.find(2)->knowsName,
              "saved and loaded the same", lines);
    }

    std::printf("Outfits:\n");
    {
        SuspectDescription a, b;
        a.set(Trait::Top, "grey bomber jacket", 1.0f, 0.0f);
        a.set(Trait::Bottoms, "blue jeans", 1.0f, 0.0f);
        b = a;
        check(outfitHash(a) == outfitHash(b), "same clothes, same outfit", 1);
        b.set(Trait::Top, "red hoodie", 1.0f, 0.0f);
        check(outfitHash(a) != outfitHash(b), "a new top, a new outfit", 0);
    }

    std::printf("In the street:\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation sim(world);
        sim.body().setClock(3.0 * 24.0 + 12.5);
        sim.pedestrians().hour = 12.5f;
        SimInput idle;
        for (int i = 0; i < 60 * 3; ++i)
            sim.update(idle, Simulation::kStep);
        // Two residents walking along near Teo: one he needles, one who knows him.
        auto pick = [&](uint32_t notThis) -> Pedestrian* {
            const glm::vec3 me = sim.player().feet();
            Pedestrian* best = nullptr;
            float bd = 1e30f;
            for (const auto& p : sim.pedestrians().people()) {
                if (!p->resident || p->id == notThis || p->scene || p->follow || p->seatHeight >= 0.0f ||
                    p->state != Pedestrian::State::Walking || p->role != Pedestrian::Role::Civilian || p->stationed)
                    continue;
                const float d = glm::length(p->position - me);
                if (d < bd)
                    bd = d, best = p.get();
            }
            return best;
        };
        auto standBefore = [&](const Pedestrian& p, float dist) {
            const glm::vec2 fwd{std::sin(p.yaw), std::cos(p.yaw)};
            const glm::vec3 at = p.position + glm::vec3(fwd.x, 0.0f, fwd.y) * dist;
            sim.spawnPlayer(at + glm::vec3(0.0f, 0.05f, 0.0f), std::atan2(p.position.x - at.x, p.position.z - at.z));
        };
        Pedestrian* rude = pick(0);
        check(rude != nullptr, "a resident walking by", rude ? 1 : 0);
        if (rude) {
            const uint32_t rid = rude->resident;
            standBefore(*rude, 1.6f);
            const auto e = sim.playerSpeaks(true);
            for (int i = 0; i < 60; ++i)
                sim.update(idle, Simulation::kStep);
            const PersonMemory* m = sim.memory().find(rid);
            std::printf("    needled %s: \"%s\"; remembers: %s, attitude %.2f, meetings %u\n", e.who == rude->id ? "them" : "someone else",
                        e.reply.c_str(), m ? (m->has(Deed::Needled) ? "the needling" : "only meeting him") : "nothing",
                        m ? double(m->attitude) : 0.0, m ? unsigned(m->meetings) : 0u);
            if (e.who == rude->id)
                check(m && m->has(Deed::Needled) && m->attitude < 0.0f, "they remember being needled", m ? m->attitude : 0.0f);
        }
        Pedestrian* friendly = pick(rude ? rude->id : 0);
        if (friendly) {
            // Someone who's seen him most mornings for a month and knows his name: as if just arrived.
            const uint32_t fid = friendly->resident;
            const double now = sim.body().clock();
            for (int d = 30; d >= 1; --d)
                sim.memory().saw(fid, now - 24.0 * d, {0, 0}, memory::outfitHash(sim.describePlayer()), 9000 + d);
            sim.memory().note(fid, Deed::Greeted, now - 24.0, {0, 0});
            sim.memory().find(fid)->knowsName = true;
            friendly->memoryApplied = false;
            friendly->acknowledged = false;
            standBefore(*friendly, 4.0f);
            sim.pedestrians().takeBarks();
            std::string said;
            for (int i = 0; i < 60 && said.empty(); ++i) {
                sim.update(idle, Simulation::kStep);
                for (const auto& b : sim.pedestrians().takeBarks())
                    if (b.who == friendly->id)
                        said = b.line;
            }
            const Pedestrian* f = sim.pedestrians().find(friendly->id);
            std::printf("    a regular: mood %.2f, acknowledged %d, said \"%s\", activity %d\n", f ? double(f->playerMood) : 0.0,
                        f ? int(f->acknowledged) : -1, said.c_str(), f ? int(f->activity) : -1);
            check(f && f->playerMood > 0.1f, "someone who likes him brings it with them", f ? f->playerMood : 0.0f);
            check(f && f->acknowledged, "and reacts on seeing him", f ? f->acknowledged : 0);
        }
        std::printf("    %zu residents remember him\n", sim.memory().size());

        std::printf("Word gets round:\n");
        const life::Census& census = sim.life().census();
        const double now = sim.body().clock();
        const uint32_t outfit = memory::outfitHash(sim.describePlayer());
        // Someone with a family he robs: their household hears, and knows him by his clothes.
        life::ResidentId victim = 0;
        std::vector<life::ResidentId> family;
        for (int bz = 90; bz < 130 && !victim; ++bz)
            for (int bx = 90; bx < 130 && !victim; ++bx) {
                if (!census.inside(bx, bz) || census.block(bx, bz).homes < 4 || census.block(bx, bz).householdSize < 2)
                    continue;
                const life::ResidentId id = census.residentOn(bx, bz, 0);
                family = memory::householdOf(census, id);
                if (!family.empty())
                    victim = id;
            }
        check(victim != 0, "a resident with a family", double(family.size()));
        if (victim) {
            MemoryStore& mem = sim.memory();
            mem.note(victim, Deed::Robbed, now, {0, 0}).outfit = outfit;
            const int heard = memory::gossip(mem, census, now, 7);
            const PersonMemory* k = mem.find(family[0]);
            std::printf("    robbed one: %d heard about it; their %s: attitude %.2f, hearsay %d\n", heard, "housemate",
                        k ? double(k->attitude) : 0.0, k ? int(k->hearsay) : -1);
            check(k && k->hearsay && k->attitude < -0.2f, "the family hears and holds it against him", k ? k->attitude : 0.0f);
            check(mem.recognition(family[0], now + 1.0, outfit) > 0.4f, "they'd know him by the clothes they were told about",
                  mem.recognition(family[0], now + 1.0, outfit));
            check(mem.recognition(family[0], now + 1.0, outfit ^ 0x55u) == 0.0f, "but not in other clothes", 0);
            const int again = memory::gossip(mem, census, now + 1.0, 7);
            check(again == 0, "a tale is told once", again);
        }
        // His standing in a district: a few dozen people there he's been good to.
        {
            MemoryStore mem;
            int bx0 = -1, bz0 = -1, n = 0;
            for (int bz = 100; bz < 140 && n < 40; ++bz)
                for (int bx = 100; bx < 140 && n < 40; ++bx)
                    if (census.inside(bx, bz) && census.block(bx, bz).district >= 0 && census.block(bx, bz).homes > 0) {
                        if (bx0 < 0)
                            bx0 = bx, bz0 = bz;
                        if (census.block(bx, bz).district != census.block(bx0, bz0).district)
                            continue;
                        for (int u = 0; u < census.block(bx, bz).homes && n < 40; u += 3, ++n)
                            mem.note(census.residentOn(bx, bz, u), Deed::Helped, now, {0, 0});
                    }
            memory::Reputation rep;
            rep.rebuild(mem, census, now);
            const memory::DistrictStanding& d = rep.at(census, bx0, bz0);
            std::printf("    district %d: standing %.2f, fame %.2f, %d people\n", int(census.block(bx0, bz0).district), double(d.standing),
                        double(d.fame), d.people);
            check(d.standing > 0.3f && d.fame > 0.5f, "a good name round there", d.standing);
        }
        // Witnesses: someone who likes him is far less likely to call it in.
        if (victim && !family.empty()) {
            Pedestrian liked, hates;
            liked.resident = census.residentOn(life::Census::blockXOf(victim), life::Census::blockZOf(victim), 3);
            for (int k = 0; k < 4; ++k)
                sim.memory().note(liked.resident, Deed::Helped, now, {0, 0});
            hates.resident = family[0];
            liked.position = hates.position = sim.player().feet();
            if (liked.resident) {
                const float bl = sim.pedestrians().callBias(liked), bh = sim.pedestrians().callBias(hates);
                std::printf("    call bias: a friend %.2f, the robbed man's family %.2f\n", double(bl), double(bh));
                check(bl < 0.7f, "a friend didn't see anything", bl);
            }
        }
        // A grudge in the street: someone he hurt, not afraid of him, sees him again.
        Pedestrian* g = nullptr;
        {
            float bd = 1e30f;
            for (const auto& p : sim.pedestrians().people())
                if (p->resident && p->state == Pedestrian::State::Walking && !p->scene && !p->follow && p->seatHeight < 0.0f &&
                    p->role == Pedestrian::Role::Civilian && !p->stationed && (!friendly || p->id != friendly->id) &&
                    sim.fight().temper(*p) != fight::Temper::Coward && glm::length(p->position - sim.player().feet()) < bd)
                    bd = glm::length(p->position - sim.player().feet()), g = p.get();
        }
        if (g) {
            const uint32_t gid = g->id;
            PersonMemory& m = sim.memory().note(g->resident, Deed::Hurt, now - 48.0, {0, 0});
            m.fear = 0.1f;
            m.meetings = 4;
            m.outfit = outfit;
            g->memoryApplied = false;
            g->acknowledged = false;
            standBefore(*g, 4.0f);
            std::string said;
            for (int i = 0; i < 90; ++i) {
                sim.update(idle, Simulation::kStep);
                for (const auto& b : sim.pedestrians().takeBarks())
                    if (b.who == gid && said.empty())
                        said = b.line;
            }
            const Pedestrian* q = sim.pedestrians().find(gid);
            std::printf("    the man he hurt: \"%s\", state %d\n", said.c_str(), q ? int(q->state) : -1);
            check(q && q->confronted && !said.empty(), "comes at him", q ? q->confronted : 0);
            check(sim.memory().find(q ? q->resident : 0) && sim.memory().find(q->resident)->grudge, "and holds a grudge", 1);
        }
    }

    std::printf("%s\n", g_failures == 0 ? "All memory checks passed." : "SOME MEMORY CHECKS FAILED");
    return g_failures == 0 ? 0 : 1;
}
