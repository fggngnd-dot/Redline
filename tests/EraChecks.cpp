// The right things for the year, and what the street makes of the time car: a
// real 1955 afternoon downtown and one today. In 1955 nobody holds a phone or
// films, they take the car in the air for a flying saucer, point, run and now
// and then faint (and come round), traffic stops, a witness has to find a
// telephone, and the money of 2026 is no good; today they get their phones out.
// RedlineEraChecks [rules|1955|witnesses|today] runs one part (all of them without).

#include "Pedestrians.h"
#include "ShockingEvents.h"
#include "Simulation.h"
#include "Traffic.h"
#include "World.h"
#include "city/CityServices.h"
#include "encounters/EncounterLines.h"
#include "motion/Activities.h"
#include "story/StoryState.h"
#include "timetravel/Era.h"
#include "timetravel/Purse.h"
#include "timetravel/TimeCarParts.h"
#include "timetravel/TimeTravelGame.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/geometric.hpp>
#include <map>
#include <memory>
#include <set>
#include <string>

using namespace sandbox;
using namespace sandbox::timetravel;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool says(Shock kind, int date, const char* word)
{
    for (const char* line : era::lines(kind, date))
        if (std::strstr(line, word))
            return true;
    return false;
}

void rules()
{
    std::printf("What people say, and when\n");
    constexpr Shock fly = Shock::FlyingCar;
    check(!says(fly, 19470625, "saucer") && says(fly, 19470626, "saucer") && says(fly, 19551105, "saucer"), "a flying saucer from the day the papers had the word");
    check(!says(fly, 19550822, "Kentucky") && says(fly, 19550823, "Kentucky"), "little men in Kentucky once the papers had them");
    check(says(fly, 19400601, "Martians") && !says(fly, 19300601, "Martians"), "Martians after the broadcast, not before");
    check(says(fly, 0, "drone") && !says(fly, 19551105, "drone") && !says(fly, 19551105, "movie"), "drones are today's word");
    bool modern = false;
    for (int date : {19050601, 19350601, 19430601, 19460601, 19551105, 19680601})
        for (Shock s : {Shock::OddCar, Shock::OutOfNowhere, fly})
            for (const char* w : {"film", "phone", "video", "getting this", "drone", "concept"})
                modern |= says(s, date, w);
    check(!modern, "nothing said before 1970 needs a phone to make sense");
    int silent = 0;
    for (int y = 1900; y <= 2099; ++y)
        for (Shock s : {Shock::OddCar, Shock::OutOfNowhere, fly})
            silent += era::lines(s, y * 10000 + 615).empty();
    check(silent == 0, "somebody has something to say in every year there is", silent);

    std::printf("How they react\n");
    int filmed = 0;
    for (int y : {1900, 1941, 1953, 1955, 1985, 2007})
        for (size_t s = 0; s < size_t(Shock::Count); ++s)
            filmed += shockInfo(Shock(s), y).weights[size_t(ShockReaction::Film)] > 0.0f;
    check(filmed == 0, "nobody films anything before 2008", filmed);
    for (Shock s : {Shock::Crash, Shock::Fight, Shock::CarFire})
        check(shockInfo(s, 0).weights[size_t(ShockReaction::Film)] > 0.0f, std::string("today they film ") + shockInfo(s).name);
    auto share = [](const ShockInfo& i, ShockReaction r) {
        float sum = 0.0f;
        for (float w : i.weights)
            sum += w;
        return i.weights[size_t(r)] / sum;
    };
    check(share(shockInfo(fly, 1955), ShockReaction::Flee) > 4.0f * share(shockInfo(fly, 0), ShockReaction::Flee), "1955 runs far more than today",
          share(shockInfo(fly, 1955), ShockReaction::Flee));

    std::printf("What there was\n");
    check(!era::mobileCalls(1955) && era::mobileCalls(1996) && era::mobileCalls(0), "phones in the street from 1996");
    check(!era::emergencyNumber(1967) && era::emergencyNumber(1968), "no 911 before 1968");
    check(era::said("My phone's dead, my car's dead. Can you drive me to a station?", 1955) == "My car's dead. Can you drive me to a station?" &&
              era::said("911: a crash", 1955) == "Police: a crash" && era::said("911: a crash", 1975) == "911: a crash" && era::said("I'm calling 911! Stay with him!", 0) == "I'm calling 911! Stay with him!",
          "a stranded driver in 1955 doesn't say his phone's dead");
    int leftovers = 0;
    for (const encounters::LineDef& l : encounters::allLines()) {
        std::string t = era::said(l.text, 1955);
        std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        for (const char* w : {"phone", "911", "video", "internet", "online", "text me", "credit card"})
            if (t.find(w) != std::string::npos) {
                std::printf("  \"%s\"\n", l.text);
                ++leftovers;
            }
    }
    check(leftovers == 0, "nor does anybody else in the street mention one", leftovers);
    using V = city::VendorKind;
    int vendors = 0;
    for (int k = 0; k < int(V::Count); ++k) {
        vendors += city::CityServices::vendorInYear(V(k), 1955);
        check(city::CityServices::vendorInYear(V(k), 0), std::string("today: ") + city::vendorName(V(k)));
    }
    check(vendors == 1, "in 1955 only the hot dog cart", vendors);
    check(city::CityServices::vendorMenu(V::HotDog, 1955)[0].price == 1 && city::CityServices::vendorMenu(V::HotDog)[0].price > 4, "a hot dog for a dollar bill, and change he can keep",
          city::CityServices::vendorMenu(V::HotDog)[0].price);

    std::printf("Money\n");
    check(era::priceLevel(0) == 1.0f && std::abs(era::priceLevel(1955) - 0.0804f) < 0.001f, "a dollar's worth in 1955 was eight cents of today's", era::priceLevel(1955));
    bool rising = true;
    for (int y = 1948; y < 2026; ++y)
        rising &= era::priceLevel(y + 1) >= era::priceLevel(y);
    check(rising, "prices only climb from the war to now");
    check(era::price(1500, 1955) == 121 && era::price(3, 1955) == 1 && era::price(0, 1955) == 0 && era::price(60, 0) == 60, "whole dollars, never nothing for something", era::price(1500, 1955));
    Purse p;
    const int start = p.begin(2026);
    check(start == 240, "a night out's worth to start with, not a fortune", start);
    check(p.travel(1955) == 0 && p.fromLater() == 240, "none of it is any good in 1955", p.fromLater());
    p.settle(30); // earned there
    check(p.good() == 30, "what he earns there is", p.good());
    check(p.travel(2026) == 270 && p.fromLater() == 0, "and all of it is good at home", p.good());
    p.settle(100); // spent 170: this year's first
    check(p.travel(1955) == 30, "he spends the new bills first, so the old ones go back with him", p.good());
    p.settle(0);
    check(p.travel(1941) == 0 && p.travel(2026) == 70, "spent is spent", p.good());
    p.travel(1955);
    p.settle(12);
    story::StoryState flags;
    p.save(flags);
    Purse q;
    q.restore(flags, 1955);
    check(q.good() == 12 && q.fromLater() == 70 && q.travel(2026) == 82, "a save remembers which is which", q.good());
    p.begin(1955);
    check(p.good() > 15 && p.good() < 25, "a new game that starts in 1955 starts with 1955's money", p.good());
}

// One street, downtown at half past two, with the time car on it.
struct Street {
    std::shared_ptr<const World> world;
    Simulation sim;
    TimeTravelGame game;
    std::set<std::string> phonesSeen;
    std::set<uint32_t> fainted;
    int recovered = 0, ran = 0, lookedUp = 0;
    float armUp = 0.0f;
    std::map<std::string, int> heard;

    Street(Date date) : world(std::make_shared<const World>(WorldSettings::springfield(1987, worldEpoch(date.year)))), sim(world), game(nullptr)
    {
        game.circuits.present = date;
        sim.wildlifeEnabled = false;
        sim.pedestrians().hour = 14.5f;
        sim.beforePhysicsStep = [this](float s) { game.step(sim, s); };
        game.placeCar(sim, sim.player().feet());
    }
    void run(float seconds)
    {
        for (float t = 0.0f; t < seconds; t += Simulation::kStep) {
            sim.update({}, Simulation::kStep);
            for (const PedestrianSystem::Bark& b : sim.pedestrians().takeBarks())
                ++heard[b.line];
            for (const auto& p : sim.pedestrians().people()) {
                using A = motion::Activity;
                if (p->activity == A::PhoneText || p->activity == A::Water || (p->activity == A::PhoneCall && !p->onBoothPhone))
                    phonesSeen.insert(motion::activityName(p->activity));
                if (p->outColdUntil > 0.0f && fainted.insert(p->id).second)
                    std::printf("  (someone faints at %.0f s, %.0f m away)\n", double(sim.time()), double(glm::length(p->position - sim.cars().byId(game.carId)->current.position)));
                armUp = std::max(armUp, p->pointing);
            }
        }
    }
    int did(Shock s, ShockReaction r) const { return const_cast<Simulation&>(sim).pedestrians().shockReactions(s, r); }
    int all(Shock s) const
    {
        int n = 0;
        for (size_t r = 0; r < size_t(ShockReaction::Count); ++r)
            n += did(s, ShockReaction(r));
        return n;
    }
    void tell(Shock s) const
    {
        std::printf("  %s:", shockInfo(s, const_cast<Simulation&>(sim).pedestrians().year()).name);
        for (size_t r = 0; r < size_t(ShockReaction::Count); ++r)
            std::printf(" %s %d", shockReactionName(ShockReaction(r)), did(s, ShockReaction(r)));
        std::printf("\n");
    }
    // Into the car, up, and `seconds` of everyone looking at it.
    void hover(float seconds)
    {
        Car* car = sim.cars().byId(game.carId);
        sim.putPlayerInCar(*car);
        run(0.5f);
        game.toggleHover();
        run(seconds);
    }
};

void past()
{
    std::printf("Downtown, half past two on June 15 1955\n");
    Street s({1955, 6, 15, 14, 30});
    s.run(25.0f);
    check(s.sim.pedestrians().people().size() > 25, "a street full of people", double(s.sim.pedestrians().people().size()));
    for (int i = 0; i < 8 && s.all(Shock::OddCar) < 6; ++i)
        s.run(10.0f); // (until enough of them have come by)
    s.tell(Shock::OddCar);
    check(s.all(Shock::OddCar) > 5, "the car at the kerb gets looks", s.all(Shock::OddCar));
    check(s.game.saucerDay == 0, "but nobody's called it a saucer");
    int joggers = 0;
    for (const auto& p : s.sim.pedestrians().people())
        joggers += p->jogger;
    check(joggers == 0, "nobody's out jogging", joggers);
    s.game.arrived(false); // (as if it had just come out here)
    s.run(8.0f);
    s.tell(Shock::OutOfNowhere);
    check(s.all(Shock::OutOfNowhere) > 5, "a thunderclap turns every head", s.all(Shock::OutOfNowhere));

    s.hover(9.0f);
    int gaping = 0, running = 0;
    for (const auto& p : s.sim.pedestrians().people())
        if (p->shockUntil > s.sim.time()) {
            gaping += p->state == Pedestrian::State::Idle;
            running += p->state == Pedestrian::State::Fleeing;
        }
    check(gaping > running, "nine seconds in, more stand and gape than run", gaping - running);
    s.run(26.0f);
    constexpr Shock fly = Shock::FlyingCar;
    using R = ShockReaction;
    s.tell(fly);
    check(s.all(fly) > 15, "off the ground, the whole street reacts", s.all(fly));
    check(s.did(fly, R::Watch) > 0 && s.did(fly, R::Point) > 0 && s.did(fly, R::Flee) > 0, "some stare, some point, some run", s.did(fly, R::Flee));
    check(s.armUp > 0.95f, "an arm goes out at it", s.armUp);
    check(s.did(fly, R::Film) == 0, "nobody films it", s.did(fly, R::Film));
    check(s.game.saucerDay == 19550615, "and the town will remember the day", s.game.saucerDay);
    check(s.sim.traffic().gawkers() > 0, "drivers stop where they are to look", s.sim.traffic().gawkers());
    int saucers = 0;
    for (const auto& [line, n] : s.heard) {
        std::printf("  \"%s\" x%d\n", line.c_str(), n);
        saucers += line.find("saucer") != std::string::npos || line.find("Air Force") != std::string::npos || line.find("wings") != std::string::npos;
    }
    check(saucers > 0, "the word's out", saucers);

    // Everyone near enough to be frightened out of their wits, until one drops. (Down again first, and long
    // enough for the street to settle: while it's up there they've eyes for nothing else, and they've had
    // their fright from it.)
    if (s.fainted.empty()) {
        s.game.toggleHover();
        s.run(30.0f);
    }
    for (int i = 0; i < 60 && s.fainted.empty(); ++i) { // (it takes someone right beside it: few stand that close)
        s.game.circuits.history.push_back({}); // (another arrival: fresh news to everyone)
        s.game.arrived(false);
        s.run(8.0f);
    }
    s.tell(Shock::OutOfNowhere);
    check(!s.fainted.empty(), "sooner or later somebody faints", double(s.fainted.size()));
    s.run(24.0f);
    int down = 0, hurt = 0;
    for (const auto& p : s.sim.pedestrians().people())
        if (s.fainted.count(p->id) && s.sim.time() > p->outColdUntil + 6.0f) {
            down += p->state == Pedestrian::State::Ragdoll;
            hurt += p->wounds.dead || p->wounds.hurt();
        }
    check(down == 0 && hurt == 0, "and comes round none the worse", down + hurt);
    std::string phones;
    for (const std::string& a : s.phonesSeen)
        phones += " " + a;
    check(s.phonesSeen.empty(), "in all that time nobody had a phone or a bottle of water out:" + phones, double(s.phonesSeen.size()));
}

// Twelve people who've just seen something the police should know about: how long until each has rung,
// how many went for a booth, and whether any held a phone of their own.
void witnesses()
{
    std::printf("Calling the police\n");
    auto ring = [](Date date, int& booths, int& pocket) {
        Street s(date);
        s.run(8.0f);
        std::printf("  %zu people\n", s.sim.pedestrians().people().size());
        std::vector<uint32_t> who;
        for (const auto& p : s.sim.pedestrians().people()) {
            if (who.size() == 12)
                break;
            if (p->role != Pedestrian::Role::Civilian || (p->state != Pedestrian::State::Walking && p->state != Pedestrian::State::Idle) || p->hidden || p->keep)
                continue;
            p->willCall = true;
            p->called = false;
            p->state = Pedestrian::State::CallingPolice;
            p->stateTime = 0.0f;
            who.push_back(p->id);
        }
        booths = pocket = 0;
        std::set<uint32_t> toBooth, own, rung;
        float mean = 0.0f;
        for (float t = 0.0f; t < 60.0f && rung.size() < who.size(); t += 0.25f) {
            s.run(0.25f);
            for (uint32_t id : who) {
                const Pedestrian* p = s.sim.pedestrians().find(id);
                if (!p || rung.count(id)) {
                    if (!p)
                        rung.insert(id); // (walked out of the neighbourhood)
                    continue;
                }
                if (p->toBooth)
                    toBooth.insert(id);
                else if (p->state == Pedestrian::State::CallingPolice && !toBooth.count(id))
                    own.insert(id);
                if (p->called && p->callAt == 0.0f) {
                    rung.insert(id);
                    mean += t / float(who.size());
                }
            }
        }
        booths = int(toBooth.size());
        pocket = int(own.size());
        check(who.size() == 12 && rung.size() == who.size(), "every witness gets through in the end", double(rung.size()));
        return mean;
    };
    int booths = 0, pocket = 0;
    const float then = ring({1955, 6, 15, 14, 30}, booths, pocket);
    std::printf("  1955: %.0f s on average, %d ran to a booth\n", double(then), booths);
    check(booths > 0 && booths < 6, "some ran to a booth, one to each", booths);
    check(pocket == 0, "nobody in 1955 pulls one out of their pocket", pocket);
    const float now = ring({2026, 6, 15, 14, 30}, booths, pocket);
    std::printf("  today: %.0f s\n", double(now));
    check(pocket == 12 && booths == 0, "everybody does today", pocket);
    check(then > now + 8.0f, "and the police hear later for it, s", then - now);
}

void today()
{
    std::printf("The same corner today\n");
    Street s({2026, 6, 15, 14, 30});
    s.run(20.0f);
    s.hover(30.0f);
    constexpr Shock fly = Shock::FlyingCar;
    s.tell(Shock::OddCar);
    s.tell(fly);
    for (const auto& [line, n] : s.heard)
        std::printf("  \"%s\" x%d\n", line.c_str(), n);
    using R = ShockReaction;
    check(s.all(fly) > 15, "the street reacts", s.all(fly));
    check(s.did(fly, R::Film) > s.did(fly, R::Flee) && s.did(fly, R::Film) > 3, "most of them film it", s.did(fly, R::Film));
    check(!s.phonesSeen.empty(), "phones in hands again", double(s.phonesSeen.size()));
    check(s.game.saucerDay == 0, "nobody calls it a flying saucer now");
}

} // namespace

int main(int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    addTimeCarToCatalogue();
    if (only.empty() || only == "rules")
        rules();
    if (only.empty() || only == "1955")
        past();
    if (only.empty() || only == "witnesses")
        witnesses();
    if (only.empty() || only == "today")
        today();
    std::printf(g_failures ? "%d checks failed\n" : "All era checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
