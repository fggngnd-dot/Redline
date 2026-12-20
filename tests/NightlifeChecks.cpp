// Headless checks of Shy Town's nightlife (game/src/crowds/Nightlife.*, milestone C2):
//
//   * the venues: the map's bars, taverns, lounges and clubs (and the bar
//     strip's run of bars) each have a door on the building line, facing the
//     street;
//   * the hours: Chicago's licences (2 AM, 3 AM on Saturday night; the late
//     licence 4 AM and 5 AM), clubs dark Monday to Wednesday, beer gardens
//     only in summer;
//   * the crowd: Friday beats Tuesday, clubs peak after one in the morning,
//     the bars round Wriggly Field fill before a game, rain keeps people in;
//   * the street: outside a club on Saturday night there's a doorman and a
//     line down the wall, and he lets people in; outside a bar on a Friday
//     night, smokers stand 15 feet from the door; people come and go; at
//     closing time the place empties onto the sidewalk.
//
// Run RedlineNightlifeChecks; it returns non-zero if any check failed.

#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "crowds/Club.h"
#include "crowds/Crowds.h"
#include "crowds/Nightlife.h"
#include "life/Life.h"
#include "places/PlaceDesign.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::crowds;

namespace {

int g_failures = 0;

glm::vec2 flat2(const glm::vec3& p) { return {p.x, p.z}; }

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

const NightVenue* byName(const Nightlife& n, const std::string& name)
{
    for (const NightVenue& v : n.venues())
        if (v.name == name)
            return &v;
    return nullptr;
}

const NightVenue* firstOf(const Nightlife& n, NightVenue::Kind k, bool street, bool late)
{
    for (const NightVenue& v : n.venues())
        if (v.kind == k && (!street || v.street) && v.lateLicence == late && !v.outdoor && !v.sports && v.type != "Brewpub" &&
            v.type != "Beer hall" && v.type != "Lodge" && v.type != "Hotel bar")
            return &v;
    return nullptr;
}

struct Street {
    int staff = 0, line = 0, smokers = 0, talkers = 0;
    float nearestSmoker = 1e9f;
    int admitted = 0, arrived = 0, left = 0, spilled = 0, drunk = 0;
    double ms = 0.0;
};

// Teo outside venue `name` at `clock` hours for `seconds`.
Street outside(std::shared_ptr<const World> world, const std::string& name, double clock, float seconds, float laterHour = -1.0f)
{
    Street s;
    Simulation sim(world);
    sim.body().setClock(clock);
    sim.pedestrians().hour = float(std::fmod(clock, 24.0));
    Nightlife& night = sim.crowds().nightlife();
    const NightVenue* v = byName(night, name);
    if (!v)
        return s;
    const size_t index = size_t(v - night.venues().data());
    const glm::vec3 at = v->door + glm::vec3(v->out.x, 0.0f, v->out.y) * 5.0f;
    sim.player().teleport(at, std::atan2(-v->out.x, -v->out.y));
    SimInput idle;
    const int steps = int(seconds * 60.0f);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < steps; ++i) {
        if (laterHour >= 0.0f && i == steps / 3) // (the clock only moves in the game itself)
            sim.pedestrians().hour = laterHour;
        sim.update(idle, Simulation::kStep);
    }
    s.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / double(steps);
    const DoorLife* d = night.doorLife(index);
    s.staff = int(d->staff.size());
    s.line = int(d->line.size());
    s.smokers = int(d->smokers.size());
    s.talkers = int(d->talkers.size());
    for (uint32_t id : d->smokers)
        if (const Pedestrian* p = sim.pedestrians().find(id); p && !p->toPoint)
            s.nearestSmoker = std::min(s.nearestSmoker, glm::length(glm::vec2(p->position.x - v->door.x, p->position.z - v->door.z)));
    const auto& st = night.stats();
    s.admitted = st.admitted;
    s.arrived = st.arrived;
    s.left = st.left;
    s.spilled = st.spilled;
    s.drunk = st.drunk;
    std::printf("    %s (%s) at %.2f h: crowd %.2f, %d doormen, %d in line, %d smokers, %d talking; %d let in, %d walked in, %d "
                "came out, %d at closing, %d unsteady; %.2f ms a step\n",
                v->name.c_str(), nightKindName(v->kind), std::fmod(clock, 24.0), double(v->crowd), s.staff, s.line, s.smokers,
                s.talkers, s.admitted, s.arrived, s.left, s.spilled, s.drunk, s.ms);
    return s;
}

} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    life::LifeSystem life(*world);
    Nightlife night(*world, &life);

    std::printf("Venues:\n");
    int clubs = 0, street = 0, onLine = 0;
    for (const NightVenue& v : night.venues()) {
        clubs += v.kind == NightVenue::Kind::Club ? 1 : 0;
        if (!v.street)
            continue;
        ++street;
        // The door is on the back of the sidewalk: a sidewalk's width in from the kerb.
        const BlockPlan b = world->planBlock(v.bx, v.bz);
        const float toKerb = std::abs(v.out.x) > 0.5f ? (v.out.x < 0.0f ? v.door.x - b.x0 : b.x1 - v.door.x)
                                                      : (v.out.y < 0.0f ? v.door.z - b.z0 : b.z1 - v.door.z);
        onLine += std::abs(toKerb - settings.sidewalkWidth) < 0.3f ? 1 : 0;
    }
    for (const NightVenue& v : night.venues())
        std::printf("    %-28s %-12s %-6s door (%.0f, %.0f) out (%.0f, %.0f) block %d,%d%s cap %d%s\n", v.name.c_str(), v.type.c_str(), nightKindName(v.kind),
                    v.door.x, v.door.z, v.out.x, v.out.y, v.bx, v.bz, v.street ? "" : " NO SIDEWALK", v.capacity, v.lateLicence ? " late licence" : "");
    check(night.venues().size() >= 25, "the map's bars, taverns, lounges and clubs are all there", double(night.venues().size()));
    check(clubs >= 2, "two dance clubs or more", clubs);
    check(street >= int(night.venues().size()) * 3 / 4, "most have a sidewalk at the door", street);
    check(onLine == street, "every door is on the building line", onLine);

    std::printf("Hours (Chicago licences):\n");
    {
        const NightVenue* tavern = firstOf(night, NightVenue::Kind::Tavern, true, false);
        const NightVenue* club = firstOf(night, NightVenue::Kind::Club, true, true);
        check(tavern && club, "a corner tavern and a club with a sidewalk", 0);
        if (!tavern || !club)
            return 1;
        float o, c;
        night.hoursFor(*tavern, 2, o, c);
        check(std::abs(c - 26.0f) < 0.01f, tavern->name + ": Wednesday night, last call 2 AM", c);
        night.hoursFor(*tavern, 5, o, c);
        check(std::abs(c - 27.0f) < 0.01f, tavern->name + ": Saturday night, 3 AM", c);
        night.hoursFor(*club, 0, o, c);
        check(c <= o, club->name + ": dark on a Monday", c - o);
        night.hoursFor(*club, 4, o, c);
        check(std::abs(o - 22.0f) < 0.01f && std::abs(c - 28.0f) < 0.01f, club->name + ": Friday 10 PM to 4 AM (late licence)", c);
        night.hoursFor(*club, 5, o, c);
        check(std::abs(c - 29.0f) < 0.01f, club->name + ": Saturday night to 5 AM", c);
        for (const NightVenue& v : night.venues())
            if (v.outdoor) {
                int summer = -1, winter = -1;
                for (int d = 0; d < 400 && (summer < 0 || winter < 0); ++d) {
                    const float doy = life.context(d).dayOfYear;
                    if (doy > 170.0f && doy < 220.0f && summer < 0)
                        summer = d;
                    if ((doy < 60.0f || doy > 330.0f) && winter < 0)
                        winter = d;
                }
                float o1, c1, o2, c2;
                night.hoursFor(v, summer, o1, c1);
                night.hoursFor(v, winter, o2, c2);
                check(c1 > o1 && c2 <= o2, v.name + ": open in summer, shut in winter", c1 - o1);
                break;
            }
    }

    std::printf("Crowds:\n");
    {
        const NightVenue* bar = firstOf(night, NightVenue::Kind::Bar, true, false);
        const NightVenue* club = firstOf(night, NightVenue::Kind::Club, true, true);
        const NightVenue* tavern = firstOf(night, NightVenue::Kind::Tavern, true, false);
        // Several weeks, to see past one night's luck.
        float fri = 0, tue = 0, clubPeak = 0, clubEarly = 0, bar18 = 0, bar15 = 0, after3 = 0;
        for (int w = 0; w < 6; ++w) {
            fri += night.crowdAt(*bar, 4 + 7 * w, 23.5f);
            tue += night.crowdAt(*bar, 1 + 7 * w, 23.5f);
            clubPeak += night.crowdAt(*club, 6 + 7 * w, 1.5f); // (Saturday night, Sunday 1:30 AM)
            clubEarly += night.crowdAt(*club, 5 + 7 * w, 22.3f);
            bar18 += night.crowdAt(*bar, 2 + 7 * w, 18.5f);
            bar15 += night.crowdAt(*bar, 2 + 7 * w, 16.2f);
            after3 += night.crowdAt(*tavern, 6 + 7 * w, 3.2f);
        }
        std::printf("    %s: Friday 11:30 PM %.2f, Tuesday %.2f; %s Saturday 1:30 AM %.2f, 10:20 PM %.2f\n", bar->name.c_str(),
                    fri / 6, tue / 6, club->name.c_str(), clubPeak / 6, clubEarly / 6);
        check(fri > tue * 1.4f, "Friday night is busier than Tuesday", fri / std::max(0.01f, tue));
        check(clubPeak / 6 > 0.6f, "the club's packed at 1:30 on a Saturday night", clubPeak / 6);
        check(clubEarly < clubPeak * 0.4f, "and empty-ish at 10:20", clubEarly / std::max(0.01f, clubPeak));
        check(bar18 > bar15, "after work beats mid-afternoon", bar18 / std::max(0.01f, bar15));
        check(after3 == 0.0f, "nobody's drinking at a tavern at 3:12 AM on Sunday (closed at 3)", after3);
        check(night.crowdAt(*club, 1, 0.5f) == 0.0f && night.crowdAt(*club, 2, 0.5f) == 0.0f, "no club on a Tuesday", 0);
        // Rain: a wet Friday vs a dry one.
        float wet = 0, dry = 0;
        int nw = 0, nd = 0;
        for (int d = 4; d < 4 + 7 * 40; d += 7) {
            const float c = night.crowdAt(*bar, d, 22.5f);
            if (life.context(d).wet) {
                wet += c;
                ++nw;
            } else {
                dry += c;
                ++nd;
            }
        }
        if (nw && nd) {
            std::printf("    wet Fridays %.2f (%d), dry %.2f (%d)\n", wet / nw, nw, dry / nd, nd);
            check(wet / nw < dry / nd, "rain keeps people home", (wet / nw) / (dry / nd));
        }
        // Game day: a sports bar near Wriggly Field before first pitch.
        for (const NightVenue& v : night.venues()) {
            if (!v.sports)
                continue;
            float game = 0, none = 0;
            int ng = 0, nn = 0;
            for (int d = 0; d < 200; ++d) {
                const life::DayContext c = life.context(d);
                if (c.weekday != 2)
                    continue;
                if (c.gameStart >= 0.0f && std::abs(float(v.bx - c.gameBx)) + std::abs(float(v.bz - c.gameBz)) <= 8.0f) {
                    game += night.crowdAt(v, d, c.gameStart - 1.2f);
                    ++ng;
                } else if (c.gameStart < 0.0f) {
                    none += night.crowdAt(v, d, 18.0f);
                    ++nn;
                }
            }
            if (ng && nn) {
                std::printf("    %s before a game %.2f (%d days), a plain Wednesday 6 PM %.2f\n", v.name.c_str(), game / ng, ng, none / nn);
                check(game / ng > none / nn + 0.15f, v.name + " fills before first pitch", game / ng);
            }
            break;
        }
    }

    std::printf("The street:\n");
    {
        const NightVenue* club = firstOf(night, NightVenue::Kind::Club, true, true);
        const Street c = outside(world, club->name, 6.0 * 24.0 + 0.6, 75.0f); // Saturday night, 12:36 AM Sunday
        check(c.staff >= 1, "a bouncer on the club door", c.staff);
        check(c.line >= 6, "a line down the wall", c.line);
        check(c.admitted >= 2, "he lets people in", c.admitted);
        check(c.ms < 30.0, "the street costs little (ms a step, all systems)", c.ms);
        const NightVenue* bar = firstOf(night, NightVenue::Kind::Dive, true, false);
        if (!bar)
            bar = firstOf(night, NightVenue::Kind::Bar, true, false);
        const Street b = outside(world, bar->name, 4.0 * 24.0 + 23.4, 75.0f); // Friday 11:24 PM
        check(b.smokers >= 1, "smokers outside the bar", b.smokers);
        check(b.nearestSmoker >= 4.3f, "15 feet from the door (Smoke Free Illinois)", b.nearestSmoker);
        check(b.left + b.arrived >= 2, "people come and go", b.left + b.arrived);
        // Closing: Wednesday 1:57 AM (Thursday), last call at 2.
        const NightVenue* tavern = firstOf(night, NightVenue::Kind::Tavern, true, false);
        const Street t = outside(world, tavern->name, 3.0 * 24.0 + 1.96, 45.0f, 2.02f);
        check(t.spilled >= 3, "at 2 AM the tavern empties onto the sidewalk", t.spilled);
    }


    std::printf("Inside Prism (C2b):\n");
    {
        const NightVenue* prism = byName(night, "Prism");
        check(prism && prism->place == PlaceId::Prism, "Prism is the hand-built club", prism ? double(int(prism->place)) : -1.0);
        if (prism) {
            const ClubLayout L = clubLayout(*world, world->placeSite(PlaceId::Prism));
            check(L.valid && glm::length(flat2(L.door) - flat2(prism->door)) < 0.5f, "its street line forms at the building's own door",
                  L.valid ? glm::length(flat2(L.door) - flat2(prism->door)) : -1.0f);
        }
        Simulation sim(world);
        const double clock = 5.0 * 24.0 + 24.5; // Saturday night, 12:30 AM (Sunday)
        sim.body().setClock(clock);
        sim.pedestrians().hour = float(std::fmod(clock, 24.0));
        Clubs& clubs = sim.crowds().clubs();
        check(clubs.floors().size() == 1, "one club with a dance floor", double(clubs.floors().size()));
        if (!clubs.floors().empty()) {
            const ClubFloor& c = clubs.floors()[0];
            std::printf("    spots: %u on the floor, %u at the bar, %u in the booths, %u on the VIP rail\n", c.spots[0], c.spots[1], c.spots[2],
                        c.spots[3]);
            check(c.spots[0] >= 150 && c.spots[0] <= 600, "a floor for a big club's crowd (150-300 at 2-3 a square metre)", c.spots[0]);
            check(c.spots[1] >= 12 && c.spots[2] >= 12 && c.spots[3] >= 10, "the bar, booths and VIP rail have room", c.spots[1] + c.spots[2] + c.spots[3]);
            // Inside, on the floor, as full as Saturday makes it.
            const glm::vec3 inHall = c.layout.floorA + (c.layout.floorB - c.layout.floorA) * 0.5f + (c.layout.floorC - c.layout.floorA) * 0.08f;
            sim.player().teleport(inHall + glm::vec3(0.0f, 0.05f, 0.0f), 0.0f);
            SimInput idle;
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 120; ++i)
                sim.update(idle, Simulation::kStep);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 120.0;
            Clubs::Stats st = clubs.stats();
            std::printf("    Saturday 12:30 AM: night crowd %.2f, room %.2f full: %d people, %d dancing; %s at %.0f BPM; %.2f ms a step\n",
                        double(sim.crowds().nightlife().venues()[size_t(c.night)].crowd), double(c.fill), st.people, st.dancing,
                        setPartName(c.part), double(c.bpm), ms);
            check(st.people >= 150, "a packed Saturday floor", st.people);
            check(st.dancing >= 100, "most of them dancing", st.dancing);
            check(std::abs(c.crowd.danceRate - c.bpm / 120.0f) < 0.01f, "the dancers' loops run at the DJ's tempo", c.crowd.danceRate);
            // The drop: hands go up.
            clubs.cue(SetPart::Drop);
            for (int i = 0; i < 30; ++i)
                sim.update(idle, Simulation::kStep);
            st = clubs.stats();
            check(c.part == SetPart::Drop, "the DJ drops it", int(c.part));
            check(st.armsUp >= st.people / 3, "hands up on the drop", st.armsUp);
            clubs.cue(SetPart::Breakdown);
            for (int i = 0; i < 30; ++i)
                sim.update(idle, Simulation::kStep);
            check(c.part == SetPart::Breakdown && c.energy < 0.8f, "the breakdown hushes the room", c.energy);
            // Teo walks into the crowd: the dancers in his way step aside.
            int closest = -1;
            float best = 1e9f;
            for (const Fan& f : c.crowd.fans)
                if (c.kinds[f.seat] == ClubSpot::Floor) {
                    const float d = glm::length(c.home[f.seat] - (inHall + (c.layout.floorC - c.layout.floorA) * 0.3f));
                    if (d < best) {
                        best = d;
                        closest = int(f.seat);
                    }
                }
            if (closest >= 0) {
                const glm::vec3 at = c.home[size_t(closest)] + glm::vec3(0.0f, 0.05f, 0.0f);
                sim.player().teleport(at, 0.0f);
                for (int i = 0; i < 60; ++i)
                    sim.update(idle, Simulation::kStep);
                const glm::vec3 teo = sim.player().feet();
                float nearest = 1e9f;
                for (const Fan& f : c.crowd.fans)
                    if (c.kinds[f.seat] != ClubSpot::Booth)
                        nearest = std::min(nearest, glm::length(glm::vec2(c.crowd.seats[f.seat].feet.x - teo.x, c.crowd.seats[f.seat].feet.z - teo.z)));
                check(nearest > clubs.shoveRadius * 0.75f, "they make room for Teo", nearest);
            }
            // The radio's song drives the clock.
            clubs.follow("Prism", 124.0f, 30.0f, 180.0f);
            sim.update(idle, Simulation::kStep);
            check(std::abs(c.bpm - 124.0f) < 0.01f && std::abs(c.beats - 62.0f) < 1.0f, "the lights follow the song really playing", c.beats);
            check(ms < 30.0, "a full club costs little (ms a step, all systems)", ms);
        }
        // Monday: dark.
        Simulation mon(world);
        mon.body().setClock(0.0 * 24.0 + 23.5);
        mon.pedestrians().hour = 23.5f;
        SimInput idle;
        for (int i = 0; i < 20; ++i)
            mon.update(idle, Simulation::kStep);
        check(mon.crowds().clubs().stats().people == 0, "Monday night the club is dark", mon.crowds().clubs().stats().people);
    }

    std::printf(g_failures ? "\nFAILED: %d check(s) failed\n" : "\nPASSED: %d check(s) failed\n", g_failures);
    return g_failures ? 1 : 0;
}
