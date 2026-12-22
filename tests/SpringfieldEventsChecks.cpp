// Headless checks for Springfield's calendar (no window):
//
//   * the days: weekdays, when each event is on, the weekly show from any day of the week;
//   * the paper: nothing about an event before it happens;
//   * August 1953: no cobra on the 14th, one on Olive Street on the 15th with the neighbors round it, which
//     strikes back, can be killed, and stays dead when the day is visited again; one that's left is dealt with;
//   * 5 October 1953: the loudspeaker car drives the length of its street;
//   * 5 November 1955: the truck, the line, the open doors, the show and the stage, none of it on the 4th;
//   * leaving takes everyone and everything away again.
//
// Run RedlineSpringfieldEventsChecks; it returns non-zero if any check failed.

#include "Simulation.h"
#include "World.h"
#include "springfield/DatedEvents.h"
#include "springfield/Springfield.h"
#include "timetravel/TimeTravelGame.h"
#include "wildlife/Wildlife.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>

using namespace sandbox;
using namespace sandbox::springfield;
using timetravel::Date;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

Date day(int y, int m, int d, int hour = 10, int minute = 0)
{
    Date t;
    t.year = y;
    t.month = m;
    t.day = d;
    t.hour = hour;
    t.minute = minute;
    return t;
}

std::shared_ptr<const World> town(int year) { return std::make_shared<const World>(WorldSettings::springfield(1987, timetravel::worldEpoch(year))); }

void step(Simulation& sim, DatedEvents& e, const Date& d, story::StoryState& flags, float seconds)
{
    for (float t = 0.0f; t < seconds; t += Simulation::kStep) {
        sim.update({}, Simulation::kStep);
        e.update(sim, d, flags, Simulation::kStep);
    }
}

void days()
{
    std::printf("Days\n");
    check(weekday(day(1953, 8, 15)) == 6 && weekday(day(1955, 11, 5)) == 6, "both are Saturdays");
    const TownEvent& show = *event("tv_night");
    int wrong = 0;
    Date d = day(1955, 7, 2);
    for (int i = 0; i < 2000; ++i, d.addDays(1)) { // every day of the run and after
        const Date s = latestStart(show, d);
        const int age = daysBetween(s, d);
        const bool over = daysBetween(show.last, d) > 0;
        wrong += weekday(s) != 6 || age < 0 || (!over && age > 6);
        wrong += showNight(d) != (weekday(d) == 6 && !over);
    }
    check(wrong == 0, "the last show, from any day of the week", wrong);
    const FlagLookup none = [](const std::string&) { return 0; };
    check(!editionFor(*event("cobras"), day(1953, 8, 15), none), "no paper about cobras on the first morning");
    check(editionFor(*event("cobras"), day(1953, 8, 16), none) != nullptr, "one the day after");
}

void cobraScare()
{
    std::printf("The cobra scare\n");
    const auto w = town(1953);
    std::set<std::pair<int, int>> places;
    for (int i = 0; i < int(cobras().size()); ++i) {
        const auto s = cobraSpot(*w, i, false);
        check(s.has_value(), std::string("a yard on ") + cobras()[size_t(i)].street);
        if (s)
            places.insert({int(s->at.x), int(s->at.z)});
    }
    check(places.size() == cobras().size(), "each in its own yard", double(places.size()));

    Simulation sim(w);
    story::StoryState flags;
    DatedEvents e;
    const CobraSpot spot = *cobraSpot(*w, 0, false);
    const glm::vec3 pavement = spot.at + spot.house.n * 7.0f;
    sim.player().teleport(pavement, spot.house.yawIn());
    step(sim, e, day(1953, 8, 14), flags, 1.0f);
    check(e.snakes() == 0 && e.people() == 0 && !e.mark(), "the 14th: nothing", e.people());
    step(sim, e, day(1953, 8, 15), flags, 3.0f);
    check(e.snakes() >= 1, "the 15th: a cobra", e.snakes());
    check(e.people() >= 6, "and the neighbors", e.people());
    check(e.mark() && e.mark()->label == "COBRA" && glm::distance(e.mark()->at, spot.at) < 1.0f, "marked on the map");
    check(!e.takeNews().empty(), "and in the news");
    const wildlife::Snake* cobra = nullptr;
    for (const auto& s : sim.wildlife().snakes())
        if (glm::distance(glm::vec2(s.points[0].x, s.points[0].z), glm::vec2(spot.at.x, spot.at.z)) < 2.5f)
            cobra = &s;
    check(cobra && cobra->kind == wildlife::SnakeKind::MonocledCobra, "it's a monocled cobra, where it should be");
    check(cobra && cobra->state != wildlife::SnakeState::Dead && cobra->cornered, "up at the man with the hoe");
    if (!cobra)
        return;
    const uint32_t id = cobra->id;
    sim.wildlife().hurtSnake(id, 100.0f);
    step(sim, e, day(1953, 8, 15), flags, 0.3f);
    check(flags.get(cobraFlag(0)) == 19530815, "killed by Teo: remembered", flags.get(cobraFlag(0)));
    e.leave(sim);
    check(e.people() == 0 && !sim.wildlife().findSnake(id), "leaving clears the street");
    step(sim, e, day(1953, 8, 15), flags, 1.0f);
    const auto again = cobraOn(0, day(1953, 8, 15), [&](const std::string& k) { return flags.get(k); });
    check(again == CobraDay::Gone, "and it isn't there a second time");

    // Left alone, the neighbors deal with it.
    e.leave(sim);
    story::StoryState fresh;
    step(sim, e, day(1953, 8, 15), fresh, 52.0f);
    check(fresh.get(cobraFlag(0)) == 0, "left alone, nobody credits Teo");
    int alive = 0;
    for (const auto& s : sim.wildlife().snakes())
        alive += s.kind == wildlife::SnakeKind::MonocledCobra && s.state != wildlife::SnakeState::Dead && glm::distance(glm::vec2(s.points[0].x, s.points[0].z), glm::vec2(spot.at.x, spot.at.z)) < 2.5f;
    check(alive == 0, "and it's dead all the same", alive);

    // The car with the loudspeakers.
    e.leave(sim);
    const glm::vec2 b = w->blockMin(kSquareLine + 18, kSquareLine - 1);
    sim.player().teleport({b.x + 20.0f, w->settings().kerbHeight, b.y + 1.5f}, 0.0f);
    auto music = [&]() -> const Car* {
        for (const auto& c : sim.cars().cars())
            if (c->keep && carCatalogue()[size_t(c->model)].slug == "garland-fleetway")
                return c.get();
        return nullptr;
    };
    step(sim, e, day(1953, 10, 4, 11), fresh, 0.5f);
    check(!music(), "no loudspeaker car on 4 October");
    step(sim, e, day(1953, 10, 5, 11), fresh, 1.0f);
    const Car* c = music();
    check(c != nullptr, "one on the 5th");
    if (c) {
        const glm::vec3 from = c->current.position;
        step(sim, e, day(1953, 10, 5, 11), fresh, 25.0f);
        const glm::vec3 to = c->current.position;
        check(to.x - from.x > 40.0f && to.x - from.x < 90.0f, "along the street at a walk, m in 25 s", to.x - from.x);
        check(std::abs(to.z - from.z) < 0.6f, "straight", to.z - from.z);
    }
    e.leave(sim);
    check(!music(), "gone with the day");
}

void tvNight()
{
    std::printf("Live television\n");
    check(!downtownLot(*town(1970), Front::Theater), "no theater by 1970");
    const auto w = town(1955);
    const auto lot = downtownLot(*w, Front::Theater);
    check(lot.has_value(), "the theater stands in 1955");
    if (!lot)
        return;
    const Frame f = frameOf(*lot, w->settings().kerbHeight);
    Simulation sim(w);
    story::StoryState flags;
    DatedEvents e;
    sim.player().teleport(f.at(12.0f, 0.0f, 3.0f), f.yawIn());
    step(sim, e, day(1955, 11, 4, 18, 45), flags, 1.0f);
    check(!e.truckHere() && !e.doorsOpen() && !e.onAir() && e.people() == 0 && !e.mark(), "the 4th: shut, and nobody", e.people());
    step(sim, e, day(1955, 11, 5, 8, 0), flags, 1.0f);
    check(e.truckHere() && e.people() >= 5 && !e.doorsOpen(), "the 5th at 8 in the morning: the truck, and the first in line", e.people());
    step(sim, e, day(1955, 11, 5, 18, 0), flags, 1.0f);
    check(e.doorsOpen() && e.people() >= 20, "at 6: the doors open and the line down the block", e.people());

    // In through the doors and up on the stage on his own feet.
    step(sim, e, day(1955, 11, 5, 18, 45), flags, 1.0f);
    check(e.onAir() && e.people() > 60, "at 6:45: on the air, a full house", e.people());
    sim.player().teleport(f.at(7.0f, 0.02f, 1.5f), f.yawIn());
    const glm::vec2 way[] = {{7.0f, -3.0f}, {7.2f, -9.5f}, {7.2f, -33.4f}, {3.2f, -34.2f}, {2.3f, -34.0f}, {2.3f, -38.2f}, {4.5f, -40.0f}};
    size_t at = 0;
    glm::vec3 me = sim.player().feet();
    for (float t = 0.0f; t < 60.0f && at < std::size(way); t += Simulation::kStep) {
        const glm::vec3 to = f.at(way[at].x, 0.0f, way[at].y);
        me = sim.player().feet();
        const glm::vec2 d{to.x - me.x, to.z - me.z};
        if (glm::length(d) < 0.5f) {
            ++at;
            continue;
        }
        SimInput in;
        in.move = glm::vec2(d.x, -d.y) / glm::length(d); // (the camera looks north)
        sim.update(in, Simulation::kStep);
        e.update(sim, day(1955, 11, 5, 18, 45), flags, Simulation::kStep);
    }
    const glm::vec3 local = f.local(sim.player().feet());
    check(at == std::size(way), "he can walk in from the street and up on the stage, legs done", double(at));
    std::printf("    he's at u %.2f, up %.2f, d %.2f\n", local.x, local.y, local.z);
    check(flags.get(kStageFlag) == 19551105, "the whole country saw him", flags.get(kStageFlag));
    step(sim, e, day(1955, 11, 5, 21, 0), flags, 1.0f);
    check(!e.doorsOpen() && !e.onAir() && e.people() < 5, "at 9 it's over", e.people());
    e.leave(sim);
    check(e.people() == 0 && !e.truckHere(), "leaving clears the street");
}

} // namespace

int main(int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    addTimeCarToCatalogue();
    if (only.empty() || only == "days")
        days();
    if (only.empty() || only == "cobras")
        cobraScare();
    if (only.empty() || only == "tv")
        tvNight();
    std::printf(g_failures ? "%d checks failed\n" : "All Springfield event checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
