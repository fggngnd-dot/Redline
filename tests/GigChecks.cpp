// Headless checks of the gig apps (game/src/gigs/):
//
//   * demand: lunch and dinner for food, the commute and bar close for rides,
//     daytime blocks for parcels;
//   * pricing: DoorDosh base pay stays in $2..$14 and grows with distance;
//     peak pay at dinner and in the rain; RideLine surges at bar close;
//   * offers: they ping only while online and free, count down 12 s, and
//     letting one run out counts as a decline; accepting starts the run;
//   * settling a run: stars from how it went (late, rough, spilled, crashed),
//     tips that follow the stars, streak bonuses, the daily challenge;
//   * ratings: the warning under 4.2, the account paused under 4.0;
//   * the ride: smooth driving keeps comfort, harsh braking drains it and
//     tips drinks, a crash counts;
//   * saving and loading the apps;
//   * real runs in the city: an offer rolled from the mission files, accepted,
//     played through (the mission's autopilot), paid and rated, for each app;
//     the apps refuse Teo until the story lets him sign up.
//
// Run RedlineGigChecks; it returns non-zero if any check failed.

#include "Simulation.h"
#include "World.h"
#include "gigs/GigBoard.h"
#include "gigs/GigRide.h"
#include "gigs/GigSession.h"
#include "story/Missions.h"
#include "story/StoryState.h"

#include <redline/Textures.h>

#include <memory>

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::gigs;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A board whose offers are made up here: a pickup and a drop `metres` apart.
struct Rig {
    GigBoard board;
    GigContext ctx;
    float metres = 2000.0f;
    int paid = 0;
    std::vector<std::string> notes;
    Rig()
    {
        board.seed(42);
        ctx.clock = 18.5; // day 0, 6:30 PM: the dinner rush
        board.roll = [this](App app, Offer& o) {
            o.run.mission = app == App::RideLine ? "lyft_ride" : "dash_food";
            o.pickup = "Big Bun Burgers";
            o.drop = "1540 W Grand";
            o.metres = metres;
            o.toPickup = 600.0f;
            return true;
        };
        board.pay = [this](int d) { paid += d; };
        board.notify = [this](const std::string& t, const std::string& x) { notes.push_back(t + ": " + x); };
    }
    // Steps until an offer shows (or `seconds` pass).
    bool waitForOffer(float seconds = 200.0f)
    {
        for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
            ctx.time += 1.0f / 60.0f;
            board.step(ctx, 1.0f / 60.0f);
            if (board.offer())
                return true;
        }
        return false;
    }
    void run(int stars5Quality = 1)
    {
        board.forceOfferSoon();
        if (!waitForOffer())
            return;
        board.accept(ctx);
        RunQuality q;
        q.timeLeft = stars5Quality ? 80.0f : 2.0f;
        q.timeTotal = 100.0f;
        q.comfort = stars5Quality ? 1.0f : 0.3f;
        q.spills = stars5Quality ? 0 : 2;
        board.finish(true, q, ctx);
    }
};

} // namespace

int main()
{
    std::printf("Demand\n");
    check(demand(App::DoorDosh, 18.5f) > 0.9f && demand(App::DoorDosh, 4.5f) < 0.1f, "food: dinner busy, 4:30 AM dead",
          demand(App::DoorDosh, 18.5f));
    check(demand(App::DoorDosh, 12.5f) > demand(App::DoorDosh, 15.5f), "food: lunch beats mid-afternoon");
    check(demand(App::RideLine, 2.0f) > demand(App::RideLine, 11.0f) && demand(App::RideLine, 8.0f) > 0.8f, "rides: bar close and the commute");
    check(demand(App::ParcelRun, 23.0f) == 0.0f && demand(App::ParcelRun, 10.0f) > 0.9f, "parcels: day blocks only");

    std::printf("Pricing\n");
    {
        GigBoard b;
        GigContext ctx;
        ctx.clock = 15.0; // quiet afternoon
        float lo = 1e9f, hi = 0.0f;
        for (int i = 0; i < 200; ++i) {
            Offer o;
            o.id = uint32_t(i + 1);
            o.app = App::DoorDosh;
            o.metres = 300.0f + float(i) * 40.0f;
            o.toPickup = 500.0f;
            b.price(o, ctx);
            lo = std::min(lo, o.basePay);
            hi = std::max(hi, o.basePay);
        }
        check(lo >= 2.0f && hi <= 14.0f * 1.6f + 0.01f, "DoorDosh base pay stays in $2..$14 (premium x1.6)", hi);
        Offer near, far;
        near.id = far.id = 7;
        near.app = far.app = App::DoorDosh;
        near.metres = 500.0f;
        far.metres = 6000.0f;
        b.price(near, ctx);
        b.price(far, ctx);
        check(far.basePay > near.basePay + 3.0f, "a far drop pays more", far.basePay - near.basePay);
        GigContext dinner = ctx, rain = ctx, bar = ctx;
        dinner.clock = 18.5;
        rain.rain = 4.0f;
        bar.clock = 2.0;
        check(b.peakNow(App::DoorDosh, ctx) == 0.0f && b.peakNow(App::DoorDosh, dinner) >= 2.5f, "peak pay at dinner, none mid-afternoon",
              b.peakNow(App::DoorDosh, dinner));
        std::string why;
        check(b.peakNow(App::DoorDosh, rain, &why) >= 2.0f && why == "Rain", "peak pay in the rain");
        check(b.surgeNow(bar) >= 1.7f && b.surgeNow(ctx) < 1.2f, "RideLine surges at bar close", b.surgeNow(bar));
        Offer ride;
        ride.id = 9;
        ride.app = App::RideLine;
        ride.metres = 4000.0f;
        b.price(ride, bar);
        Offer calm = ride;
        b.price(calm, ctx);
        check(ride.basePay > calm.basePay * 1.5f, "the surge is in the fare", ride.basePay / calm.basePay);
    }

    std::printf("Offers\n");
    {
        Rig r;
        r.ctx.time = 0.0f;
        check(!r.waitForOffer(120.0f), "offline: no offers");
        r.board.setOnline(App::DoorDosh, true, r.ctx);
        check(r.waitForOffer(), "online: an offer pings", r.ctx.time);
        const Offer* o = r.board.offer();
        check(o && o->app == App::DoorDosh && std::abs(o->expiresAt - o->shownAt - 12.0f) < 0.01f, "a 12 s countdown");
        check(!r.notes.empty() && r.notes.back().find("offer") != std::string::npos, "it shows on the phone");
        for (int f = 0; f < 60 * 13; ++f) {
            r.ctx.time += 1.0f / 60.0f;
            r.board.step(r.ctx, 1.0f / 60.0f);
        }
        check(!r.board.offer() || r.board.offer()->id != o->id, "left alone, it runs out");
        check(r.board.state(App::DoorDosh).acceptance() < 1.0f, "an expired offer counts as a decline",
              r.board.state(App::DoorDosh).acceptance());
        r.board.forceOfferSoon();
        GigContext busy = r.ctx;
        busy.free = false;
        bool pinged = false;
        for (int f = 0; f < 60 * 30; ++f) {
            busy.time += 1.0f / 60.0f;
            r.board.step(busy, 1.0f / 60.0f);
            pinged = pinged || r.board.offer();
        }
        check(!pinged, "no offers while Teo's busy (a mission, wanted)");
        r.ctx.time = busy.time;
        r.board.forceOfferSoon();
        check(r.waitForOffer(), "free again: offers");
        const Offer* taken = r.board.accept(r.ctx);
        check(taken && r.board.active() && !r.board.offer(), "accepting starts the run");
        r.board.forceOfferSoon();
        check(!r.waitForOffer(30.0f), "no new offers during a run");
    }

    std::printf("Settling runs\n");
    {
        Rig r;
        r.board.setOnline(App::DoorDosh, true, r.ctx);
        r.run(1);
        const RunRecord* last = r.board.lastRun();
        check(last && last->completed && last->stars >= 4, "a quick, smooth run: 4-5 stars", last ? last->stars : 0);
        check(r.paid > 0 && last && std::abs(float(r.paid) - (last->pay + last->tip + last->bonus)) < 1.0f, "paid base + peak + tip",
              r.paid);
        GigBoard b;
        RunQuality good, late, rough, crash;
        good.timeLeft = 80;
        good.timeTotal = 100;
        late = good;
        late.timeLeft = 3;
        rough = good;
        rough.comfort = 0.3f;
        rough.spills = 2;
        crash = good;
        crash.crashes = 1;
        check(b.starsFor(good, 50) == 5, "good run: 5 stars");
        check(b.starsFor(late, 50) == 3, "nearly cold: 3 stars", b.starsFor(late, 50));
        check(b.starsFor(rough, 50) == 1, "rough ride and spills: 1 star", b.starsFor(rough, 50));
        check(b.starsFor(crash, 50) == 3, "a crash: 3 stars");
        check(b.starsFor(good, 3) == 4, "some people never give five");
        Offer o;
        o.app = App::DoorDosh;
        o.tip = 6.0f;
        check(b.tipFor(o, good, 5) > 6.0f && b.tipFor(o, good, 2) == 0.0f, "tips follow the stars (extra for hot food, none for 2)");
        Offer ride;
        ride.app = App::RideLine;
        ride.basePay = 7.2f;
        check(b.tipFor(ride, good, 5) > 1.5f && b.tipFor(ride, good, 3) == 0.0f, "riders tip after, by the stars");

        Rig s;
        s.board.setOnline(App::DoorDosh, true, s.ctx);
        for (int i = 0; i < 3; ++i)
            s.run(1);
        check(s.board.state(App::DoorDosh).streak == 3, "three in a row: a streak", s.board.state(App::DoorDosh).streak);
        check(s.board.lastRun() && s.board.lastRun()->bonus >= 3.0f, "the streak pays $3", s.board.lastRun() ? s.board.lastRun()->bonus : 0);
        const Challenge& ch = s.board.state(App::DoorDosh).challenge;
        check(ch.target >= 4 && ch.done == 3, "the daily challenge counts runs", ch.done);
        for (int i = 0; i < 8 && !s.board.state(App::DoorDosh).challenge.paid; ++i)
            s.run(1);
        check(s.board.state(App::DoorDosh).challenge.paid, "the challenge pays once it's done");

        Rig c;
        c.board.setOnline(App::DoorDosh, true, c.ctx);
        c.board.forceOfferSoon();
        c.waitForOffer();
        c.board.accept(c.ctx);
        c.board.finish(false, RunQuality{}, c.ctx);
        check(c.paid == 0 && c.board.state(App::DoorDosh).completion() < 1.0f, "a cancelled run pays nothing and dents completion");
    }

    std::printf("Ratings\n");
    {
        Rig r;
        r.board.setOnline(App::DoorDosh, true, r.ctx);
        bool warned = false, paused = false;
        for (int i = 0; i < 40 && !paused; ++i) {
            r.run(0);
            for (const std::string& n : r.notes) {
                warned = warned || n.find("under 4.2") != std::string::npos;
                paused = paused || n.find("paused for a day") != std::string::npos;
            }
            r.notes.clear();
        }
        check(warned, "bad runs: the warning under 4.2");
        check(paused && !r.board.online(App::DoorDosh) && r.board.locked(App::DoorDosh, r.ctx.clock), "under 4.0: paused, offline",
              r.board.state(App::DoorDosh).rating());
        r.board.setOnline(App::DoorDosh, true, r.ctx);
        check(!r.board.online(App::DoorDosh), "can't go back online while paused");
        GigContext tomorrow = r.ctx;
        tomorrow.clock += 25.0;
        check(!r.board.locked(App::DoorDosh, tomorrow.clock), "a day later it's lifted");
    }

    std::printf("The ride\n");
    {
        GigRide smooth, harsh;
        // Smooth: 0 to 13 m/s over 8 s, a gentle stop over 8 s.
        for (int f = 0; f < 60 * 16; ++f) {
            const float t = float(f) / 60.0f;
            const float v = t < 8.0f ? t * 1.6f : std::max(0.0f, 12.8f - (t - 8.0f) * 1.6f);
            smooth.sample({0.0f, 0.0f, v}, 1.0f / 60.0f, true);
        }
        check(smooth.comfort() > 0.95f && smooth.spills() == 0 && smooth.harsh() == 0, "smooth driving keeps comfort", smooth.comfort());
        // Harsh: 20 m/s to a stop in 2.5 s (0.8 g), three times.
        for (int k = 0; k < 3; ++k) {
            for (int f = 0; f < 60 * 3; ++f)
                harsh.sample({0.0f, 0.0f, 20.0f}, 1.0f / 60.0f, true);
            for (int f = 0; f < 150; ++f)
                harsh.sample({0.0f, 0.0f, 20.0f - float(f) * 20.0f / 150.0f}, 1.0f / 60.0f, true);
            for (int f = 0; f < 60 * 2; ++f)
                harsh.sample({0.0f, 0.0f, 0.0f}, 1.0f / 60.0f, true);
        }
        check(harsh.harsh() >= 3 && harsh.spills() >= 2 && harsh.comfort() < 0.75f, "hard braking drains comfort and spills drinks",
              harsh.comfort());
        GigRide crash;
        for (int f = 0; f < 60; ++f)
            crash.sample({0.0f, 0.0f, 18.0f}, 1.0f / 60.0f, true);
        crash.sample({0.0f, 0.0f, 0.0f}, 1.0f / 60.0f, true);
        check(crash.crashes() == 1, "a wall at 18 m/s is a crash");
        GigRide empty;
        for (int f = 0; f < 150; ++f)
            empty.sample({0.0f, 0.0f, 20.0f - float(f) * 20.0f / 150.0f}, 1.0f / 60.0f, false);
        check(empty.comfort() == 1.0f && empty.spills() == 0, "nobody aboard: nothing to spill");
        // Physics steps that skip frames don't read as jolts.
        GigRide steps;
        for (int f = 0; f < 60 * 6; ++f) {
            const float v = float(f / 2) * 2.0f / 60.0f * 1.2f; // changes every other frame, 1.2 m/s^2
            steps.sample({v, 0.0f, 0.0f}, 1.0f / 60.0f, true);
        }
        check(steps.harsh() == 0 && steps.comfort() > 0.95f, "uneven physics steps aren't jolts", steps.worst());
    }

    std::printf("Saving\n");
    {
        Rig r;
        r.board.setOnline(App::RideLine, true, r.ctx);
        r.run(1);
        r.run(1);
        std::stringstream io;
        r.board.save(io);
        GigBoard b;
        std::string line;
        int lines = 0;
        while (std::getline(io, line))
            lines += b.loadLine(line) ? 1 : 0;
        check(lines == kAppCount, "one line per app", lines);
        check(b.state(App::RideLine).lifetimeRuns == r.board.state(App::RideLine).lifetimeRuns &&
                  std::abs(b.state(App::RideLine).rating() - r.board.state(App::RideLine).rating()) < 0.001f &&
                  std::abs(b.state(App::RideLine).lifetimeEarned - r.board.state(App::RideLine).lifetimeEarned) < 0.01f,
              "runs, ratings and earnings come back", b.state(App::RideLine).lifetimeRuns);
        check(!b.loadLine("body hunger 3"), "other lines aren't ours");
    }

    std::printf("Real runs in the city\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation::deterministic = true;
        const App apps[] = {App::DoorDosh, App::RideLine, App::ParcelRun};
        for (App app : apps) {
            Simulation sim(world);
            sim.godMode = true;
            sim.fight().ambient = false;
            story::MissionSystem ms(*world);
            ms.load(redline::assetPath("missions"));
            ms.seed(7);
            story::StoryState story;
            GigSession gs;
            int cash = 0;
            std::vector<std::string> notes;
            gs.pay = [&](int d) { cash += d; };
            gs.notify = [&](const std::string& t, const std::string& x) { notes.push_back(t + ": " + x); };
            gs.hook(ms, story, sim);
            auto frame = [&](const story::MissionInput& in) {
                sim.update(SimInput{}, Simulation::kStep);
                ms.update(sim, story, in, Simulation::kStep);
                gs.frame(sim, ms, story, true, Simulation::kStep);
                ms.takeLines();
                sim.takeMessages();
                sim.takeRadio();
            };
            frame({});
            gs.goOnline(app);
            const std::string name = appName(app);
            if (app == App::DoorDosh)
                check(!gs.board.online(app) && !notes.empty() && notes.back().find("background check") != std::string::npos,
                      "before the story lets him: the background check is still processing");
            story.set("done.out", 1);
            // ParcelRun's station opens at 6 AM: the game starts at 8.
            gs.goOnline(app);
            check(gs.board.online(app), name + ": online");
            gs.board.forceOfferSoon();
            for (int f = 0; f < 600 && !gs.board.offer(); ++f)
                frame({});
            const Offer* o = gs.board.offer();
            check(o && !o->pickup.empty() && !o->drop.empty() && o->metres > 50.0f, name + ": an offer from real places",
                  o ? o->metres : 0.0f);
            if (!o)
                continue;
            std::printf("      %s > %s, %.1f km, %s\n", o->pickup.c_str(), o->drop.c_str(), double(o->metres / 1000.0f),
                        ("$" + std::to_string(o->guaranteed())).c_str());
            const glm::vec2 pickupAt = o->pickupAt;
            const std::string mission = o->run.mission;
            check(gs.acceptOffer(sim, ms, story) && ms.active() && ms.current()->id == mission, name + ": accepting starts its mission");
            const story::Mission* m = ms.current();
            bool same = false;
            for (const story::Marker& k : m->markers)
                if (k.category >= 0) {
                    same = glm::length(k.at - pickupAt) < 0.5f;
                    break;
                }
            check(same, name + ": the run goes where the card said");
            int frames = 0;
            for (; frames < 60 * 60 * 14 && ms.active(); ++frames) {
                if (ms.failed())
                    break;
                story::MissionInput in;
                ms.autopilot(sim, in, 1);
                frame(in);
            }
            const RunRecord* last = gs.board.lastRun();
            check(!ms.active() && last && last->completed && cash > 0, name + ": played through and paid", cash);
            check(gs.board.state(app).lifetimeRuns == 1 && last && last->stars >= 1, name + ": rated",
                  last ? double(last->stars) : 0.0);
            check(!gs.board.active(), name + ": free for the next offer");
            std::printf("      %.0f s, $%d, %d stars\n", frames / 60.0, cash, last ? last->stars : 0);
        }
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll gig checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
