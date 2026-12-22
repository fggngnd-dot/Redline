// Headless checks of the living city (game/src/life/, milestone L1):
//
//   * the census: hundreds of thousands of residents in homes by district,
//     job slots by kind, most working-age people matched to a job, the same
//     census on every run, sensible commutes, names and looks that fit;
//   * day plans: everyone sleeps, workers are at work on their shift, the
//     island-wide share of workers at work follows the American Time Use
//     Survey's hour-by-hour curve (a morning climb, a lunch dip, an evening
//     fall, almost nobody at 3 AM), weekends differ from weekdays, bars run
//     to closing time, game days pull fans to the ballpark, beaches fill in
//     summer and stay empty in winter, Sunday mass;
//   * crowds: downtown is busy at weekday lunch and dead at 4 AM, a game day
//     packs the blocks round Lakeview Field, bars spill people out at 2 AM;
//   * the street: the people Teo sees are residents with names and homes,
//     most of them walking somewhere real, some going in through their doors,
//     and the same corner at the same time the next day has familiar faces;
//   * the cost of all of it stays small.
//
// Run RedlineLifeChecks; it returns non-zero if any check failed.

#include "Simulation.h"
#include "motion/Activities.h"
#include "weather/WeatherSystem.h"
#include "World.h"
#include "life/Census.h"
#include "life/Life.h"
#include "life/Routine.h"

#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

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

double ms(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// A sample of residents across the island (every n-th block with homes).
std::vector<Resident> sample(const Census& c, int want)
{
    std::vector<Resident> out;
    uint64_t h = 77;
    int guard = 0;
    while (int(out.size()) < want && ++guard < want * 200) {
        h = mixHash(h, 1);
        const int bx = int(h % uint64_t(c.side())), bz = int((h >> 20) % uint64_t(c.side()));
        const BlockCensus& b = c.block(bx, bz);
        if (b.homes == 0)
            continue;
        const Resident r = c.resident(c.residentOn(bx, bz, int((h >> 40) % b.homes)));
        if (r.id != kNobody)
            out.push_back(r);
    }
    return out;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);

    std::printf("Census:\n");
    const auto t0 = std::chrono::steady_clock::now();
    LifeSystem life(*world);
    const Census& census = life.census();
    const double buildMs = ms(t0);
    std::printf("    %d residents, %d jobs, %d employed, built in %.0f ms\n", census.residents(), census.jobs(),
                census.employed(), census.buildMs());
    check(census.residents() > 200000, "hundreds of thousands of residents", census.residents());
    check(census.jobs() > 100000, "job slots on the island", census.jobs());
    const double employment = double(census.employed()) / double(census.residents());
    check(employment > 0.4 && employment < 0.7, "share of residents with a job", employment);
    check(buildMs < 4000.0, "census builds quickly (ms)", buildMs);
    {
        LifeSystem again(*world);
        bool same = again.census().residents() == census.residents() && again.census().employed() == census.employed();
        const auto s1 = sample(census, 200);
        for (const Resident& r : s1) {
            const Resident o = again.census().resident(r.id);
            same = same && o.name() == r.name() && o.workBx == r.workBx && o.workBz == r.workBz && o.age == r.age &&
                   o.look == r.look && o.hobbies == r.hobbies;
        }
        check(same, "the same census every run", same ? 1.0 : 0.0);
    }

    const auto people = sample(census, 3000);
    {
        int adults = 0, kids = 0, retired = 0, withWork = 0, workersFound = 0, looksOk = 0;
        std::vector<float> commutes;
        std::map<Occupation, int> jobs;
        std::set<std::string> names;
        for (const Resident& r : people) {
            names.insert(r.name());
            const auto& looks = pedLooks();
            if (looks[size_t(r.look)].female == r.female)
                ++looksOk;
            if (r.age >= 18)
                ++adults;
            else
                ++kids;
            if (r.job == Occupation::Retired)
                ++retired;
            if (r.employed() && worksOutside(r.job)) {
                ++withWork;
                ++jobs[r.job];
                commutes.push_back(glm::length(r.work - r.home));
                const auto w = census.workersOn(r.workBx, r.workBz);
                if (std::find(w.first, w.first + w.second, r.id) != w.first + w.second)
                    ++workersFound;
            }
        }
        std::sort(commutes.begin(), commutes.end());
        const float median = commutes.empty() ? 0.0f : commutes[commutes.size() / 2];
        const float p90 = commutes.empty() ? 0.0f : commutes[commutes.size() * 9 / 10];
        std::printf("    sample: %d adults, %d under 18, %d retired, %d working; commute median %.0f m, 90%% %.0f m\n",
                    adults, kids, retired, withWork, median, p90);
        for (const auto& [o, n] : jobs)
            std::printf("      %-18s %d\n", occupationName(o), n);
        check(kids > int(people.size()) / 20 && kids < int(people.size()) / 3, "some children and teens", kids);
        check(retired > int(people.size()) / 25, "retirees", retired);
        check(workersFound == withWork, "every worker is on their workplace's list", double(withWork - workersFound));
        check(median > 400.0f && median < 7000.0f, "median commute (m)", median);
        check(jobs.size() >= 10, "many kinds of work", double(jobs.size()));
        check(looksOk == int(people.size()), "everyone's look is their own sex", looksOk);
        check(names.size() > people.size() * 7 / 10, "names vary", double(names.size()));
        const Resident& r = people[7];
        std::printf("    e.g. %s, %d, %s (%s), home block %d,%d, works at %d,%d, shift %.2f +%.2f h\n",
                    r.name().c_str(), r.age, occupationName(r.job), heritageName(r.heritage), r.homeBx, r.homeBz,
                    r.workBx, r.workBz, r.shiftStart, r.shiftLength);
    }

    std::printf("Day plans:\n");
    {
        // A Wednesday (day 2) in mid-May, dry and mild.
        DayContext wed;
        wed.day = 2;
        wed.weekday = 2;
        wed.dayOfYear = 135.0f;
        wed.tempC = 19.0f;
        DayContext tue = wed;
        tue.day = 1;
        tue.weekday = 1;
        int bad = 0, sleepShort = 0, checked = 0;
        std::vector<int> atWork(24, 0);
        int workersWorking = 0;
        const auto tp = std::chrono::steady_clock::now();
        int plans = 0;
        for (const Resident& r : people) {
            const DayPlan p = planDay(census, r, wed);
            ++plans;
            float last = p.wake;
            for (int i = 0; i < p.count; ++i) {
                const Stop& s = p.stops[size_t(i)];
                if (s.to < s.from - 1e-3f || s.from < last - 1e-2f)
                    ++bad;
                last = s.to;
            }
            if (r.job != Occupation::Child) {
                ++checked;
                const DayPlan prev = planDay(census, r, tue);
                const float sleep = p.wake + 24.0f - prev.bed;
                if (sleep < 4.0f || sleep > 13.0f)
                    ++sleepShort;
            }
            const bool worker = r.employed() && worksOutside(r.job) && r.worksOn(2) && r.job != Occupation::Stadium &&
                                !(r.workFromHomeFridays && false);
            if (worker) {
                ++workersWorking;
                for (int h = 0; h < 24; ++h) {
                    const Whereabouts w = whereAt(census, r, wed, tue, float(h) + 0.5f);
                    if (w.doing == Doing::Work)
                        ++atWork[size_t(h)];
                }
            }
        }
        const double perPlan = ms(tp) / double(plans * 2 + workersWorking * 48);
        check(bad == 0, "no stop runs backwards or overlaps", bad);
        check(sleepShort < checked / 20, "almost everyone sleeps 4-13 hours", sleepShort);
        auto share = [&](int h) { return double(atWork[size_t(h)]) / double(std::max(1, workersWorking)); };
        std::printf("    at work by hour:");
        for (int h = 0; h < 24; ++h)
            std::printf(" %d:%02.0f", h, share(h) * 100.0);
        std::printf("\n");
        // ATUS (2021-25, % of employed people working on days worked): 3 AM 2.4, 8 AM 52.6, 10 AM 72.5,
        // noon 56.3, 2 PM 70.4, 5 PM 31.9, 8 PM 10.9.
        check(share(3) < 0.12, "3 AM: few at work (ATUS 2.4%)", share(3));
        check(share(10) > 0.55, "10 AM: most at work (ATUS 72%)", share(10));
        check(share(12) < share(10) - 0.04, "the lunch dip at noon (ATUS 56% vs 72%)", share(10) - share(12));
        check(share(14) > share(12), "back after lunch (ATUS 70%)", share(14));
        check(share(17) < share(14) - 0.15, "5 PM: people heading home (ATUS 32%)", share(17));
        check(share(20) < 0.25, "8 PM: few at work (ATUS 11%)", share(20));
        check(perPlan < 0.05, "a day plan costs little (ms)", perPlan);

        // The weekend: offices empty, more people out at the park and shopping.
        DayContext sat = wed;
        sat.day = 5;
        sat.weekday = 5;
        DayContext fri = wed;
        fri.day = 4;
        fri.weekday = 4;
        int officeWed = 0, officeSat = 0, leisureWed = 0, leisureSat = 0;
        for (const Resident& r : people) {
            const Whereabouts a = whereAt(census, r, wed, tue, 11.0f);
            const Whereabouts b = whereAt(census, r, sat, fri, 11.0f);
            if (r.job == Occupation::Office) {
                officeWed += a.doing == Doing::Work;
                officeSat += b.doing == Doing::Work;
            }
            for (int h = 10; h <= 18; h += 2) {
                const Whereabouts x = whereAt(census, r, wed, tue, float(h));
                const Whereabouts y = whereAt(census, r, sat, fri, float(h));
                auto leisure = [](Doing d) {
                    return d == Doing::Park || d == Doing::Shopping || d == Doing::Lunch || d == Doing::Errand || d == Doing::Beach;
                };
                leisureWed += leisure(x.doing);
                leisureSat += leisure(y.doing);
            }
        }
        check(officeSat < officeWed / 8, "offices empty on Saturday", double(officeSat));
        check(leisureSat > leisureWed, "more people out and about on Saturday", double(leisureSat - leisureWed));

        // Friday night: bars full until closing, then home.
        DayContext thu = wed;
        thu.day = 3;
        thu.weekday = 3;
        int out23 = 0, out130 = 0, out230 = 0, out430 = 0;
        for (const Resident& r : people) {
            out23 += whereAt(census, r, fri, thu, 23.0f).doing == Doing::NightOut;
            out130 += whereAt(census, r, sat, fri, 1.5f).doing == Doing::NightOut;
            out230 += whereAt(census, r, sat, fri, 2.5f).doing == Doing::NightOut;
            out430 += whereAt(census, r, sat, fri, 4.5f).doing == Doing::NightOut;
        }
        std::printf("    Friday night out: 11 PM %d, 1:30 AM %d, 2:30 AM %d, 4:30 AM %d\n", out23, out130, out230, out430);
        check(out23 > 20, "Friday 11 PM: people out at bars and clubs", out23);
        check(out230 < out130 / 2, "2 AM: the bars close (only late bars and clubs after)", double(out230));
        check(out430 < out230 / 2 + 1, "4 AM: the late bars close too", double(out430));

        // Sunday: mass in the morning.
        DayContext sun = wed;
        sun.day = 6;
        sun.weekday = 6;
        int church = 0;
        for (const Resident& r : people)
            for (float h : {9.5f, 11.0f})
                church += whereAt(census, r, sun, sat, h).doing == Doing::Church;
        check(church > int(people.size()) / 60, "Sunday morning: people at church", church);

        // Summer vs winter at the beach (a warm Saturday in July, a cold one in January).
        DayContext july = sat;
        july.dayOfYear = 195.0f;
        july.tempC = 29.0f;
        DayContext jan = sat;
        jan.dayOfYear = 20.0f;
        jan.tempC = -4.0f;
        int beachJuly = 0, beachJan = 0;
        for (const Resident& r : people) {
            beachJuly += whereAt(census, r, july, fri, 15.0f).doing == Doing::Beach;
            beachJan += whereAt(census, r, jan, fri, 15.0f).doing == Doing::Beach;
        }
        check(beachJuly > int(people.size()) / 50 && beachJan == 0, "beaches full in July, empty in January", beachJuly);

        // A game day: fans at the ballpark.
        const GameDay g = [&] {
            for (int d = 0; d < 400; ++d) {
                const GameDay x = life.gameOn(d);
                if (x.on && !x.football)
                    return x;
            }
            return GameDay{};
        }();
        check(g.on, "the ballpark has home games", g.on ? 1.0 : 0.0);
        if (g.on) {
            DayContext game = sat;
            game.gameStart = g.start;
            game.gameEnd = g.end;
            game.gameBx = g.bx;
            game.gameBz = g.bz;
            int fans = 0;
            for (const Resident& r : people)
                fans += whereAt(census, r, game, fri, g.start + 1.0f).doing == Doing::Ballgame;
            check(fans > int(people.size()) / 150, "game day: fans in the ballpark", fans);
        }
    }

    std::printf("Crowds:\n");
    {
        // Downtown (the spot the game starts on) on a Wednesday in May.
        glm::vec3 spawn, look;
        world->findSpawn(spawn, look);
        const glm::vec2 dt{spawn.x, spawn.z};
        auto at = [&](int day, float hour, glm::vec2 p, float doy = 135.0f, float rain = 0.0f) {
            life.setTime(double(day) * 24.0 + double(hour), doy, rain);
            return life.outdoorsAt(p);
        };
        std::printf("    downtown by hour (Wed):");
        for (int h = 0; h < 24; ++h)
            std::printf(" %d:%.0f", h, at(2, float(h) + 0.4f, dt));
        std::printf("\n");
        const float noon = at(2, 12.4f, dt), four = at(2, 4.3f, dt), rush = at(2, 17.4f, dt);
        const float sunday = at(6, 8.5f, dt), wedMorning = at(2, 8.5f, dt);
        std::printf("    downtown outdoors per block: noon %.0f, 5:30 PM %.0f, 4:20 AM %.0f; 8:30 AM Wed %.0f vs Sun %.0f\n",
                    noon, rush, four, wedMorning, sunday);
        check(noon > four * 5.0f, "downtown: weekday lunch far busier than 4 AM", noon / std::max(0.1f, four));
        check(rush > four * 3.0f, "downtown: the evening rush", rush / std::max(0.1f, four));
        check(wedMorning > sunday, "downtown: busier on a weekday morning than Sunday morning", wedMorning - sunday);
        const float wet = at(2, 12.4f, dt, 135.0f, 4.0f);
        check(wet <= noon, "rain thins the crowd", noon - wet);
        const float crowd = life.crowdAt(dt);
        check(crowd > 0.0f && crowd <= 1.6f, "crowd factor in range", crowd);
    }

    std::printf("What's on (the city's calendar):\n");
    {
        auto find = [&](int day, float doy, HappeningKind k) -> const Happening* {
            life.setTime(double(day) * 24.0 + 12.0, doy, 0.0f);
            for (const Happening& e : life.happenings(day))
                if (e.kind == k)
                    return &e;
            return nullptr;
        };
        auto list = [&](int day, float doy) {
            life.setTime(double(day) * 24.0 + 12.0, doy, 0.0f);
            std::printf("    day %d (doy %.0f):", day, double(doy));
            for (const Happening& e : life.happenings(day))
                std::printf(" [%s %.1f-%.1f, %zu blocks]", e.name.c_str(), double(e.start), double(e.end), e.blocks.size());
            std::printf("\n");
        };
        // (Day 0 is a Monday: day 5 a Saturday, day 6 a Sunday, day 2 a Wednesday.)
        list(5, 75.0f);
        list(5, 190.0f);
        list(5, 228.0f);
        list(6, 283.0f);
        list(1, 340.0f);
        check(find(5, 75.0f, HappeningKind::Parade) != nullptr, "Kelly Green Day parade the Saturday before the 17th", 1);
        check(find(12, 82.0f, HappeningKind::Parade) == nullptr, "and not the Saturday after", 0);
        check(find(5, 190.0f, HappeningKind::FarmersMarket) != nullptr, "farmers markets on a July Saturday", 1);
        check(find(2, 200.0f, HappeningKind::FarmersMarket) != nullptr, "and a July Wednesday", 1);
        check(find(3, 201.0f, HappeningKind::FarmersMarket) == nullptr, "but not a Thursday", 0);
        check(find(5, 20.0f, HappeningKind::FarmersMarket) == nullptr, "nor in January", 0);
        check(find(5, 190.0f, HappeningKind::BlockParty) != nullptr, "block parties on summer weekends", 1);
        check(find(5, 228.0f, HappeningKind::AirShow) != nullptr, "the air show in mid-August", 1);
        check(find(6, 283.0f, HappeningKind::Marathon) != nullptr, "the marathon on the second Sunday in October", 1);
        check(find(1, 340.0f, HappeningKind::HolidayMarket) != nullptr, "the holiday market in December", 1);
        // Crowds: the parade route at 1 PM against the same block a week later.
        if (const Happening* pr = find(5, 75.0f, HappeningKind::Parade)) {
            const glm::ivec2 b = pr->blocks[pr->blocks.size() / 2];
            const glm::vec2 c = world->blockMin(b.x, b.y) + glm::vec2(world->settings().blockSize * 0.5f);
            const float during = (life.setTime(5.0 * 24.0 + 13.0, 75.0f, 0.0f), life.outdoorsAt(c));
            const float weekAfter = (life.setTime(12.0 * 24.0 + 13.0, 82.0f, 0.0f), life.outdoorsAt(c));
            const float morning = (life.setTime(5.0 * 24.0 + 9.0, 75.0f, 0.0f), life.outdoorsAt(c));
            std::printf("    parade route block: %.0f out at 1 PM, %.0f at 9 AM, %.0f the next Saturday\n", double(during), double(morning),
                        double(weekAfter));
            check(during > weekAfter * 2.0f, "crowds line the parade route", during / std::max(1.0f, weekAfter));
            life.setTime(5.0 * 24.0 + 13.0, 75.0f, 0.0f);
            check(life.happeningAt(b.x, b.y) == pr, "the route knows what's on", 1);
        }
    }

    std::printf("The street:\n");
    {
        // Downtown on a weekday (day 3, a Thursday) at lunch, then the same time the next day.
        auto streetIds = [&](int day, float hour, float seconds, int* residents, int* civilians, int* heading,
                             int* wentIn, double* msPerStep) {
            Simulation sim(world);
            sim.body().setClock(double(day) * 24.0 + double(hour));
            sim.pedestrians().hour = hour;
            SimInput idle;
            std::set<uint32_t> ids;
            const int steps = int(seconds * 60.0f);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < steps; ++i) {
                sim.update(idle, Simulation::kStep);
                if (i % 60 == 0)
                    for (const auto& p : sim.pedestrians().people())
                        if (p->resident)
                            ids.insert(p->resident);
            }
            *msPerStep = ms(t0) / double(steps);
            *residents = *civilians = *heading = 0;
            for (const auto& p : sim.pedestrians().people()) {
                if (p->role != Pedestrian::Role::Civilian || p->stationed || p->scene)
                    continue;
                ++*civilians;
                if (!p->resident && std::getenv("LIFE_DEBUG"))
                    std::printf("      stranger: state %d follow %u point %u activity %d dog %d stationed %d\n", int(p->state), p->follow, p->pointKey, int(p->activity), int(p->dog), int(p->stationed));
                if (p->resident)
                    ++*residents;
                if (p->hasDest)
                    ++*heading;
            }
            *wentIn = sim.pedestrians().wentInside();
            const auto& st = sim.life().stats();
            std::printf("    day %d %.1f h: %d on the street, %d residents, %d heading somewhere, %d went inside; "
                        "%d locals, %d passing through, %d misses; %.2f ms a step\n",
                        day, hour, *civilians, *residents, *heading, *wentIn, st.locals, st.passersBy, st.misses, *msPerStep);
            if (!sim.pedestrians().people().empty()) {
                for (const auto& p : sim.pedestrians().people())
                    if (p->resident && p->hasDest) {
                        const Resident r = sim.life().census().resident(p->resident);
                        std::printf("      e.g. %s, %d, %s, %s, walking to block %d,%d\n", r.name().c_str(), r.age,
                                    occupationName(r.job), doingName(Doing(p->doing)), p->destBx, p->destBz);
                        break;
                    }
            }
            return ids;
        };
        int res = 0, civ = 0, head = 0, in = 0;
        double perStep = 0.0;
        const auto today = streetIds(3, 12.5f, 90.0f, &res, &civ, &head, &in, &perStep);
        check(civ > 15, "people on the street downtown at lunch", civ);
        check(res >= civ * 8 / 10, "most of them are residents with names and homes", double(res) / std::max(1, civ));
        check(head >= res / 3, "many are walking somewhere real", double(head) / std::max(1, res));
        check(in > 0, "people go in through their doors", in);
        check(perStep < 25.0, "the street costs little (ms a step, all systems)", perStep);
        int res2 = 0, civ2 = 0, head2 = 0, in2 = 0;
        const auto tomorrow = streetIds(4, 12.5f, 90.0f, &res2, &civ2, &head2, &in2, &perStep);
        int same = 0;
        for (uint32_t id : tomorrow)
            same += today.count(id) ? 1 : 0;
        check(same >= 2, "the same corner the next day has familiar faces", same);
        int resN = 0, civN = 0, headN = 0, inN = 0;
        streetIds(3, 4.3f, 30.0f, &resN, &civN, &headN, &inN, &perStep);
        check(civN < civ, "4 AM: far fewer people out than at lunch", civN);
        // Out of their own front doors: 8 AM on a weekday in the neighbourhoods, people setting off.
        {
            Simulation sim(world);
            sim.body().setClock(3.0 * 24.0 + 8.0);
            sim.pedestrians().hour = 8.0f;
            SimInput idle;
            for (int i = 0; i < 60 * 40; ++i)
                sim.update(idle, Simulation::kStep);
            std::printf("    8 AM, 40 s: %d came out of a door, %d went in\n", sim.pedestrians().cameOut(), sim.pedestrians().wentInside());
            check(sim.pedestrians().cameOut() >= 2, "people come out of their doors in the morning", sim.pedestrians().cameOut());
        }
    }

    std::printf("Rain on the street:\n");
    {
        Simulation sim(world);
        sim.body().setClock(3.0 * 24.0 + 12.5);
        sim.pedestrians().hour = 12.5f;
        sim.weather().setRegime(weather::Regime::Rainy, true);
        SimInput idle;
        float rain = 0.0f;
        int umbrellas = 0, people = 0, overHead = 0;
        float dryPace = 0.0f, wetPace = 0.0f;
        int dryN = 0, wetN = 0;
        for (int i = 0; i < 60 * 40; ++i) {
            sim.update(idle, Simulation::kStep);
            if (i < 60 * 25 || i % 30)
                continue;
            rain = std::max(rain, sim.weather().at(sim.player().feet()).rainRate);
            umbrellas = people = 0;
            for (const auto& p : sim.pedestrians().people()) {
                if (p->role != Pedestrian::Role::Civilian || p->stationed || p->jogger || p->state != Pedestrian::State::Walking)
                    continue;
                ++people;
                umbrellas += p->umbrella;
                overHead += p->umbrella && PedestrianSystem::heldProp(*p) == motion::Prop::Umbrella &&
                            p->bones[redline::physics::ForeArmR].position.y > p->position.y + 0.95f;
                if (p->follow == 0 && p->loco.speed > 0.6f) {
                    (p->umbrella ? dryPace : wetPace) += p->loco.speed / std::max(0.5f, p->walkSpeed);
                    ++(p->umbrella ? dryN : wetN);
                }
            }
        }
        std::printf("    rain %.1f mm/h: %d of %d walkers under umbrellas; pace vs their own walk: %.2f under one, %.2f without\n",
                    double(rain), umbrellas, people, double(dryPace / std::max(1, dryN)), double(wetPace / std::max(1, wetN)));
        check(rain > 0.4f, "it's raining downtown", rain);
        check(umbrellas * 4 >= people && umbrellas * 4 <= people * 3, "a good share of walkers have umbrellas up", umbrellas);
        check(overHead > 0, "held up: hand at chest height or above", overHead);
        check(wetN == 0 || dryN == 0 || wetPace / wetN > dryPace / dryN, "those without one walk quicker", wetPace / std::max(1, wetN));
    }

    std::printf("    %d evaluations, %d picks\n", life.stats().evaluations, life.stats().picks);
    std::printf("%s\n", g_failures == 0 ? "All life checks passed." : "SOME LIFE CHECKS FAILED");
    return g_failures == 0 ? 0 : 1;
}
