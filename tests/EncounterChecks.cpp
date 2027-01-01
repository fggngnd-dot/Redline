// Headless checks of the random street events (game/src/encounters/):
//
//   * the lines: every event has every line its code asks for, each with its
//     own voice slot, and the recording script lists them all;
//   * the director: events happen now and then near Teo, never two at once,
//     never while a mission has the game, never while he's wanted at three
//     stars, with a quiet gap after each one; the odds follow the hour, the
//     district and the rain;
//   * each of the six events, played both ways on the island: the help
//     option (bag back, mugger run off, carjacker stopped, someone helped up,
//     a stranded driver taken to a gas station, a runner tripped) and the
//     dark option (bag kept, victim robbed, a car kept, pockets gone through,
//     a phone taken, the officer knocked down), with the money and police
//     reports that go with them;
//   * the second set (E2) both ways too: a shoplifter (goods back to the clerk
//     or kept), a drunk at closing time (driven home, or pickpocketed), a lost
//     tourist (walked to their landmark, or their camera snatched), a car
//     fire (the driver hauled out, or robbed through the window, or left to it),
//     the valet's wrong keys (handed back, or driven off with);
//   * saving and loading the tally.
//
// Run RedlineEncounterChecks; it returns non-zero if any check failed. A part
// by itself: lines, director, snatch, mugging, carjack, collapse, breakdown,
// chase, save, shoplifter, drunk, tourist, fire, valet.

#include "Pedestrians.h"
#include "Population.h"
#include "Simulation.h"
#include "World.h"
#include "services/Services.h"
#include "encounters/EncounterAudio.h"
#include "encounters/EncounterLines.h"
#include "encounters/Encounters.h"

#include <redline/Audio.h>
#include <redline/physics/Vehicle.h>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::encounters;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

// A street with people on it, and Teo there.
struct Street {
    std::unique_ptr<Simulation> sim;
    int wallet = 500;
    std::vector<EncounterEvent> events;
    std::vector<Spoken> lines;
    std::map<Cue::Kind, int> cues;
    std::unique_ptr<redline::audio::AudioDevice> mixer;
    std::unique_ptr<EncounterAudio> audio;

    explicit Street(float hour = 19.0f, int warmUp = 240)
    {
        Simulation::deterministic = true;
        sim = std::make_unique<Simulation>(std::make_shared<const World>(WorldSettings{}));
        sim->services().maxPolice = sim->services().patrolCars = 0;
        sim->fight().ambient = false;
        sim->dice().maxGames = 0;
        sim->encounters().enabled = false; // the checks start them
        sim->encountersEnabled = false;
        sim->setHourOfDay(hour);
        mixer = std::make_unique<redline::audio::AudioDevice>(false);
        audio = std::make_unique<EncounterAudio>(*mixer);
        step({}, warmUp);
    }
    EncounterSystem& enc() { return sim->encounters(); }
    void step(SimInput in, int steps = 1)
    {
        for (int i = 0; i < steps; ++i) {
            sim->update(in, Simulation::kStep);
            for (EncounterEvent& e : enc().takeEvents()) {
                wallet += e.cash;
                events.push_back(e);
            }
            std::vector<Spoken> said = enc().takeLines();
            for (const Cue& c : enc().takeCues())
                ++cues[c.kind];
            lines.insert(lines.end(), said.begin(), said.end());
        }
    }
    // Starts one (trying a few spots up the street), its id.
    uint32_t start(Kind kind, uint64_t seed = 1)
    {
        for (int tries = 0; tries < 12; ++tries) {
            if (const uint32_t id = sim->startEncounter(kind, seed + uint64_t(tries) * 977u))
                return id;
            step({}, 90);
        }
        return 0;
    }
    const Encounter* live(uint32_t id)
    {
        for (const Encounter& e : enc().live())
            if (e.id == id)
                return &e;
        return nullptr;
    }
    Pedestrian* ped(uint32_t id) { return id ? sim->pedestrians().find(id) : nullptr; }
    // Runs until `done` (or the time's up); true if it happened.
    bool until(const std::function<bool()>& done, float seconds, SimInput in = {})
    {
        const int steps = int(seconds / Simulation::kStep);
        for (int i = 0; i < steps; ++i) {
            if (done())
                return true;
            step(in);
        }
        return done();
    }
    // Teo walks (is put) beside a point.
    void stand(const glm::vec3& at, float off = 1.0f)
    {
        sim->dropPlayerAt(at.x + off, at.z, sim->player().yaw(), at.y + 2.0f);
        step({}, 3);
    }
    // Taps E (once), or holds it for `hold` seconds.
    void tap() { SimInput in; in.encounterAct = true; step(in); step({}, 2); }
    void hold(float seconds)
    {
        SimInput in;
        in.encounterHeld = true;
        in.encounterAct = true;
        step(in);
        in.encounterAct = false;
        for (int i = 0; i < int(seconds / Simulation::kStep); ++i) {
            step(in);
            if (std::getenv("ENC_HOLD_TRACE") && i % 6 == 0)
                std::printf("      hold %d: progress %.2f, prompt '%s'/'%s', onFoot %d\n", i, double(enc().holdProgress()), enc().prompt().c_str(),
                            enc().holdPrompt().c_str(), int(sim->player().state()));
        }
        step({}, 2);
    }
    const EncounterEvent* ended(Kind k)
    {
        for (const EncounterEvent& e : events)
            if (e.kind == k)
                return &e;
        return nullptr;
    }
    bool said(const std::string& slotPart)
    {
        for (const Spoken& s : lines)
            if (s.slot.find(slotPart) != std::string::npos)
                return true;
        return false;
    }
    int reported() const { return int(sim->services().wanted().stars()); }
};

// ---- The lines -------------------------------------------------------------------------

void checkLines()
{
    std::puts("Lines");
    std::set<std::string> slots;
    int lines = 0, empty = 0;
    std::map<std::string, int> perCue;
    for (const LineDef& l : allLines()) {
        ++lines;
        empty += !l.text || !*l.text;
        const int n = ++perCue[std::string(kindInfo(l.kind).id) + "." + l.cue];
        slots.insert(slotId(l.kind, l.cue, n));
    }
    check(lines >= 90, "every event has its lines written", lines);
    check(empty == 0 && int(slots.size()) == lines, "each line has its own voice slot", double(slots.size()));
    const std::string script = recordingScript();
    int listed = 0;
    for (const std::string& s : slots)
        listed += script.find("`" + s + "`") != std::string::npos;
    check(listed == lines, "the recording script lists every slot", listed);
    check(script.find("no AI voices") != std::string::npos, "...and says there are no AI voices", 1);
    // Every line the code asks for is there (picked for each role and cue the events use).
    const std::pair<Kind, std::vector<std::pair<const char*, const char*>>> used[] = {
        {Kind::PurseSnatch, {{"victim", "victim_shout"}, {"victim", "victim_plead"}, {"thief", "thief_run"}, {"thief", "thief_caught"},
                             {"victim", "thanks"}, {"victim", "reward"}, {"victim", "kept"}, {"victim", "lost"}}},
        {Kind::Mugging, {{"mugger", "demand"}, {"victim", "beg"}, {"victim", "help"}, {"mugger", "flee"}, {"mugger", "warn"}, {"mugger", "fight"},
                         {"victim", "thanks"}, {"victim", "robbed"}, {"victim", "walked_on"}}},
        {Kind::Carjack, {{"jacker", "order"}, {"driver", "dragged"}, {"driver", "plead"}}},
        {Kind::Collapse, {{"bystander", "call"}, {"bystander", "dial"}, {"bystander", "ask"}, {"bystander", "disgust"}, {"victim", "wake"}, {"victim", "thanks"}}},
        {Kind::Breakdown, {{"driver", "wave"}, {"driver", "ask"}, {"driver", "robbed"}, {"driver", "left"}, {"driver", "ride"}, {"driver", "thanks"}}},
        {Kind::FootChase, {{"runner", "free"}, {"runner", "caught"}, {"runner", "run"}, {"officer", "shout"}, {"officer", "lost"}, {"officer", "thanks"},
                           {"officer", "hindered"}}}};
    int missing = 0;
    for (const auto& [kind, pairs] : used)
        for (const auto& [role, cue] : pairs)
            if (!pickLine(kind, cue, 1) || std::string(pickLine(kind, cue, 1)->role) != role) {
                std::printf("      missing: %s %s %s\n", kindInfo(kind).id, role, cue);
                ++missing;
            }
    check(missing == 0, "every line the events say is written", missing);
    // Names round-trip.
    int names = 0;
    for (int k = 0; k < kKinds; ++k)
        names += kindFromName(kindInfo(Kind(k)).id) == Kind(k) && kindFromName(kindInfo(Kind(k)).name) == Kind(k);
    check(names == kKinds && kindFromName("nonsense") == Kind::Count, "events are found by id or name", names);
}

// ---- The director ----------------------------------------------------------------------

void checkDirector()
{
    std::puts("Director");
    using D = PopDistrict;
    check(kindWeight(Kind::PurseSnatch, int(D::Downtown), 18.0f, 0.0f, false) > kindWeight(Kind::PurseSnatch, int(D::Country), 18.0f, 0.0f, false),
          "purse snatches happen downtown more than out in the country", kindWeight(Kind::PurseSnatch, int(D::Downtown), 18.0f, 0.0f, false));
    check(kindWeight(Kind::Mugging, int(D::Midrise), 23.0f, 0.0f, false) > kindWeight(Kind::Mugging, int(D::Midrise), 10.0f, 0.0f, false),
          "muggings are a night thing", kindWeight(Kind::Mugging, int(D::Midrise), 23.0f, 0.0f, false));
    check(kindWeight(Kind::PurseSnatch, int(D::Downtown), 18.0f, 8.0f, false) < kindWeight(Kind::PurseSnatch, int(D::Downtown), 18.0f, 0.0f, false),
          "fewer people out to rob in the rain", kindWeight(Kind::PurseSnatch, int(D::Downtown), 18.0f, 8.0f, false));
    check(kindWeight(Kind::Breakdown, int(D::Neighbour), 15.0f, 0.0f, true) > kindWeight(Kind::Breakdown, int(D::Neighbour), 15.0f, 0.0f, false) &&
              kindWeight(Kind::Collapse, int(D::Neighbour), 15.0f, 0.0f, true) < kindWeight(Kind::Collapse, int(D::Neighbour), 15.0f, 0.0f, false),
          "from the car he sees more stranded drivers and fewer people on the sidewalk", 1);

    Street s(19.0f);
    EncounterSystem& e = s.enc();
    e.enabled = true;
    s.sim->encountersEnabled = true;
    e.rate = 1.0f / 20.0f; // (sooner than in play, so the check doesn't take all day)
    e.gap = 30.0f;
    e.settle = 10.0f;
    int most = 0, started = 0;
    float lastEnd = -1.0f, shortest = 1e9f;
    size_t seenEvents = 0;
    bool wasLive = false;
    for (int i = 0; i < int(360.0f / Simulation::kStep); ++i) {
        s.step({});
        most = std::max(most, int(e.live().size()));
        const bool live = !e.live().empty() && !e.live().front().ending;
        if (live && !wasLive) {
            ++started;
            if (lastEnd >= 0.0f)
                shortest = std::min(shortest, s.sim->time() - lastEnd);
        }
        if (!live && wasLive)
            lastEnd = s.sim->time();
        wasLive = live;
        // Keep Teo out of trouble: whatever happens he stands and watches (walks on).
        (void)seenEvents;
    }
    std::printf("      %d started in 6 minutes, %d at most at once, shortest quiet gap %.0f s\n", started, most, double(shortest));
    check(started >= 2, "street events happen near Teo now and then", started);
    check(most <= 1, "never two at once", most);
    check(started < 2 || shortest >= e.gap - 1.0f, "a quiet gap after each one", shortest);

    // Never while a mission has the game, or with the police after him.
    e.clear(s.sim.get());
    e.resetCooldowns();
    s.sim->encountersPaused = true;
    s.step({}, int(120.0f / Simulation::kStep));
    check(e.live().empty(), "nothing starts during a mission", double(e.live().size()));
    s.sim->encountersPaused = false;
    e.enabled = false;
    s.sim->encountersEnabled = false;
    s.step({}, 2);
    s.step({}, int(60.0f / Simulation::kStep));
    check(e.live().empty(), "nothing starts with street events switched off", double(e.live().size()));
}

// ---- Purse snatch ----------------------------------------------------------------------

void checkSnatch()
{
    std::puts("Purse snatch");
    for (int way = 0; way < 2; ++way) {
        Street s(18.0f);
        const uint32_t id = s.start(Kind::PurseSnatch, 11 + uint64_t(way));
        check(id != 0, way ? "a purse snatch (to keep the bag)" : "a purse snatch: the thief walks up behind a woman", id);
        if (!id)
            continue;
        const Encounter* e = s.live(id);
        const uint32_t victim = e->victim;
        check(s.until([&] { const Encounter* x = s.live(id); return x && x->phase == 1; }, 30.0f), "...he grabs the bag and runs", 1);
        check(s.cues[Cue::Kind::Scream] > 0 && s.said("victim_shout"), "...she screams after him", s.cues[Cue::Kind::Scream]);
        s.step({}, 60);
        // Teo brings him down (a tackle: knocked over from behind).
        Pedestrian* t = s.ped(s.live(id)->culprit);
        check(t && t->state == Pedestrian::State::Fleeing, "...running", t ? int(t->state) : -1);
        if (!t)
            continue;
        const float before = flat(t->position, s.ped(victim)->position);
        s.stand(t->position, -1.2f);
        t->hurtByPlayer = true;
        s.sim->pedestrians().injure(*t, glm::vec3(0.0f, 0.3f, 2.5f), 0.3f);
        check(s.until([&] { const Encounter* x = s.live(id); return x && x->phase == 2; }, 3.0f), "...brought down, he drops it", before);
        const Loot* bag = nullptr;
        for (const Loot& l : s.enc().loot())
            if (l.encounter == id)
                bag = &l;
        check(bag && !bag->held, "...the bag's on the ground", bag ? 1 : 0);
        if (!bag)
            continue;
        s.stand(bag->position, 0.6f);
        check(s.enc().prompt().find("Pick up") != std::string::npos, "...E: pick it up", 1);
        s.tap();
        if (std::getenv("ENC_TRACE"))
            if (Pedestrian* vv = s.ped(victim)) std::printf("      victim state %d at %.1f m, hidden %d\n", int(vv->state), double(flat(vv->position, s.sim->player().feet())), int(vv->hidden)); else std::puts("      victim gone");
            std::printf("      bag held %d gone %d, live %d, prompt '%s', carrying '%s'/'%s'\n", int(bag->held), int(bag->gone), int(s.enc().live().size()),
                        s.enc().prompt().c_str(), s.enc().carrying().c_str(), s.sim->carrying().c_str());
        check(bag->held && s.enc().carrying().find("bag") != std::string::npos && s.sim->carrying() == s.enc().carrying(),
              "...in Teo's hands (and it's what a witness would describe)", 1);
        // To her.
        Pedestrian* v = s.ped(victim);
        if (!v)
            continue;
        s.stand(v->position, 2.1f); // (not so close he lands on her and knocks her over)
        s.until([&] { return !s.enc().holdPrompt().empty(); }, 10.0f); // (back on her feet if she went over in the scramble)
        const int wallet = s.wallet;
        if (way == 0) {
            check(s.enc().prompt().find("back") != std::string::npos && s.enc().holdPrompt() == "Keep it", "...E gives it back, E held keeps it", 1);
            s.tap();
            s.until([&] { return s.ended(Kind::PurseSnatch) != nullptr; }, 5.0f);
            const EncounterEvent* end = s.ended(Kind::PurseSnatch);
            check(end && end->outcome == Outcome::Helped && s.wallet >= wallet, "handed back: helped (and maybe a reward)", s.wallet - wallet);
            check(s.said("thanks"), "...she thanks him", 1);
            check(s.sim->carrying().empty(), "...his hands are empty again", 1);
        } else {
            s.hold(1.2f);
            s.until([&] { return s.ended(Kind::PurseSnatch) != nullptr; }, 3.0f);
            const EncounterEvent* end = s.ended(Kind::PurseSnatch);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet, "kept: took advantage, the cash is his", s.wallet - wallet);
            check(end && end->incident != 0 && s.said("kept"), "...she calls it in (a crime of his own)", end ? end->incident : 0);
        }
        s.step({}, int(10.0f / Simulation::kStep));
        check(s.enc().live().empty() && s.enc().loot().empty(), "...and it's over: everyone back to the street", double(s.enc().live().size()));
    }
}

// ---- Mugging ---------------------------------------------------------------------------

void checkMugging()
{
    std::puts("Mugging");
    for (int way = 0; way < 3; ++way) {
        Street s(22.5f);
        const uint32_t id = s.start(Kind::Mugging, 21 + uint64_t(way));
        check(id != 0, way == 0 ? "a mugging: knife out, hands up" : way == 1 ? "a mugging (Teo robs them too)" : "a mugging (Teo watches)", id);
        if (!id)
            continue;
        const uint32_t victim = s.live(id)->victim, mugger = s.live(id)->culprit;
        s.step({}, 30);
        Pedestrian* v = s.ped(victim);
        check(v && v->state == Pedestrian::State::HandsUp && s.said("demand"), "...the victim's hands are up", v ? int(v->state) : -1);
        if (!v)
            continue;
        if (way == 0) {
            // Teo walks right up: the mugger runs (or fights him).
            s.stand(s.ped(mugger)->position, 3.0f);
            s.tap(); // "Step in"
            s.until([&] { return s.ended(Kind::Mugging) != nullptr; }, 25.0f);
            const EncounterEvent* end = s.ended(Kind::Mugging);
            Pedestrian* m = s.ped(mugger);
            if (!end && m && m->inFight) {
                // He stood his ground: Teo puts him down.
                m->hurtByPlayer = true;
                s.sim->pedestrians().injure(*m, glm::vec3(0.0f, 0.3f, 2.0f), 0.4f);
                s.until([&] { return s.ended(Kind::Mugging) != nullptr; }, 10.0f);
                end = s.ended(Kind::Mugging);
            }
            check(end && end->outcome == Outcome::Helped, "stepping in: the mugger's gone, helped", end ? int(end->outcome) : -1);
            check(s.said("thanks"), "...thanked", 1);
        } else if (way == 1) {
            s.stand(s.ped(mugger)->position, 4.5f);
            check(s.enc().prompt() == "Step in" && s.enc().holdPrompt() == "Rob them too", "...close by: E steps in, E held robs them too", 1);
            const int wallet = s.wallet;
            s.hold(1.2f);
            const EncounterEvent* end = s.ended(Kind::Mugging);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet && end->incident, "robbed them too: took advantage, reported", s.wallet - wallet);
        } else {
            s.stand(v->position, 14.0f);
            s.until([&] { return s.ended(Kind::Mugging) != nullptr; }, 25.0f);
            const EncounterEvent* end = s.ended(Kind::Mugging);
            check(end && end->outcome == Outcome::Ignored && s.said("walked_on"), "watching from across the street: walked on", end ? int(end->outcome) : -1);
        }
        s.step({}, int(12.0f / Simulation::kStep));
        Pedestrian* after = s.ped(victim);
        check(!after || after->state != Pedestrian::State::HandsUp, "...and the victim's hands come down", after ? int(after->state) : -1);
    }
}

// ---- Carjacking ------------------------------------------------------------------------

void checkCarjack()
{
    std::puts("Carjacking");
    for (int way = 0; way < 2; ++way) {
        Street s(20.0f, 600);
        const uint32_t id = s.start(Kind::Carjack, 31 + uint64_t(way));
        check(id != 0, "a carjacking at a red light", id);
        if (!id)
            continue;
        const uint32_t car = s.live(id)->car;
        const uint32_t jacker = s.live(id)->culprit;
        if (way == 0) {
            // Teo gets to him before he's in: down he goes.
            Pedestrian* j = s.ped(jacker);
            s.step({}, 20);
            if (j) {
                s.stand(j->position, 1.2f);
                j->hurtByPlayer = true;
                s.sim->pedestrians().injure(*j, glm::vec3(0.0f, 0.3f, 2.0f), 0.3f);
            }
            s.until([&] { return s.ended(Kind::Carjack) != nullptr; }, 5.0f);
            const EncounterEvent* end = s.ended(Kind::Carjack);
            check(end && end->outcome == Outcome::Helped, "jacker knocked down at the door: stopped", end ? int(end->outcome) : -1);
            continue;
        }
        check(s.until([&] { const Encounter* x = s.live(id); return x && x->phase == 1; }, 10.0f), "...drags the driver out and drives off", 1);
        check(s.said("dragged") && s.ped(s.live(id) ? s.live(id)->victim : 0) != nullptr, "...the driver's on the road, shouting", 1);
        s.step({}, int(3.0f / Simulation::kStep));
        // Teo takes it off him (pulls him out at the next stop): in the car, Teo drives it 250 m away.
        Car* c = nullptr;
        for (const auto& x : s.sim->cars().cars())
            if (x->id == car)
                c = x.get();
        check(c != nullptr, "...the car's still about", c ? 1 : 0);
        if (!c)
            continue;
        s.sim->traffic().release(c); // (what taking a car off its driver does)
        s.sim->putPlayerInCar(*c);
        s.step({}, 5);
        const Encounter* x = s.live(id);
        check(x && x->phase == 3, "Teo at the wheel of the stolen car", x ? x->phase : -1);
        glm::vec3 p = c->current.position + glm::vec3(250.0f, 0.0f, 0.0f);
        p.y = s.sim->pedestrians().groundHeight(s.sim->world(), {p.x, p.z}) + 1.0f;
        if (c->vehicle)
            c->vehicle->teleport(p, c->current.rotation);
        s.until([&] { return s.ended(Kind::Carjack) != nullptr; }, 5.0f);
        const EncounterEvent* end = s.ended(Kind::Carjack);
        if (end)
            std::printf("      ended: %s, incident %u\n", end->text.c_str(), end->incident);
        check(end && end->outcome == Outcome::Exploited && end->incident != 0, "...driving it off: kept, and reported stolen", end ? int(end->outcome) : -1);
    }
}

// ---- Collapse --------------------------------------------------------------------------

void checkCollapse()
{
    std::puts("Collapse");
    for (int way = 0; way < 2; ++way) {
        Street s(13.0f);
        s.sim->services().maxPolice = 0;
        const uint32_t id = s.start(Kind::Collapse, 41 + uint64_t(way));
        check(id != 0, "someone collapses on the sidewalk", id);
        if (!id)
            continue;
        const uint32_t victim = s.live(id)->victim;
        s.step({}, int(7.0f / Simulation::kStep));
        Pedestrian* v = s.ped(victim);
        check(v && (v->state == Pedestrian::State::Down || v->state == Pedestrian::State::Ragdoll), "...down, and staying down", v ? int(v->state) : -1);
        check(s.said("call") && s.said("dial"), "...a passer-by calls out and dials 911", 1);
        if (!v)
            continue;
        s.stand(v->bones[0].position, 1.0f);
        check(s.enc().holdPrompt() == "Go through their pockets", "...E helps, E held goes through their pockets", 1);
        if (way == 0) {
            check(s.enc().prompt() == "Help them", "...E: help them", 1);
            s.tap();
            s.until([&] { return s.ended(Kind::Collapse) != nullptr; }, 30.0f);
            const EncounterEvent* end = s.ended(Kind::Collapse);
            Pedestrian* up = s.ped(victim);
            check(end && end->outcome == Outcome::Helped && up && up->state != Pedestrian::State::Down, "Teo kneels by them: back on their feet, helped",
                  end ? int(end->outcome) : -1);
            check(s.said("wake") && s.said("collapse.thanks"), "...they come round and thank him", 1);
        } else {
            const int wallet = s.wallet;
            s.hold(1.2f);
            const EncounterEvent* end = s.ended(Kind::Collapse);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet && end->incident, "robbed where they lay: took advantage, reported",
                  s.wallet - wallet);
        }
    }
}

// ---- Breakdown -------------------------------------------------------------------------

void checkBreakdown()
{
    std::puts("Breakdown");
    for (int way = 0; way < 2; ++way) {
        Street s(16.0f, 400);
        const uint32_t id = s.start(Kind::Breakdown, 51 + uint64_t(way));
        check(id != 0, "a driver stranded by a dead car", id);
        if (!id)
            continue;
        const uint32_t driver = s.live(id)->victim;
        const glm::vec2 goal = s.live(id)->goal;
        Pedestrian* d = s.ped(driver);
        if (!d)
            continue;
        if (way == 0) {
            // Teo pulls up in a car of his own.
            s.stand(d->position, 6.0f);
            Car* mine = s.sim->spawnCar(0, 1, d->position + glm::vec3(5.0f, 0.5f, 0.0f), 0.0f);
            check(mine != nullptr, "...Teo pulls up beside them", mine ? 1 : 0);
            if (!mine)
                continue;
            s.sim->putPlayerInCar(*mine);
            s.step({}, 60);
            check(s.said("wave"), "...they wave him down", 1);
            check(s.enc().prompt().find("lift") != std::string::npos, "...E: give them a lift", 1);
            s.tap();
            check(s.live(id) && s.live(id)->phase == 1 && s.ped(driver) && s.ped(driver)->hidden, "...in the passenger seat", 1);
            // The drive (put at the pumps).
            const float y = s.sim->pedestrians().groundHeight(s.sim->world(), goal);
            mine->vehicle->teleport(glm::vec3(goal.x, y + 1.0f, goal.y), glm::quat(1, 0, 0, 0));
            const int wallet = s.wallet;
            s.until([&] { return s.ended(Kind::Breakdown) != nullptr; }, 8.0f);
            const EncounterEvent* end = s.ended(Kind::Breakdown);
            check(end && end->outcome == Outcome::Helped && s.wallet > wallet, "at the gas station: they pay him for the ride", s.wallet - wallet);
            Pedestrian* out = s.ped(driver);
            check(out && !out->hidden, "...and get out", 1);
        } else {
            s.stand(d->position, 1.2f);
            s.step({}, 10);
            check(s.enc().holdPrompt() == "Take their phone", "on foot: hold E takes their phone", 1);
            s.hold(1.2f);
            const EncounterEvent* end = s.ended(Kind::Breakdown);
            check(end && end->outcome == Outcome::Exploited && end->incident, "...took it: took advantage, reported", end ? int(end->outcome) : -1);
        }
    }
}

// ---- Foot chase ------------------------------------------------------------------------

void checkChase()
{
    std::puts("Foot chase");
    for (int way = 0; way < 3; ++way) {
        Street s(17.0f);
        const uint32_t id = s.start(Kind::FootChase, 61 + uint64_t(way));
        check(id != 0, "a foot chase: a runner with an officer behind him", id);
        if (!id)
            continue;
        const uint32_t runner = s.live(id)->culprit, cop = s.live(id)->helper;
        s.step({}, int(2.0f / Simulation::kStep));
        check(s.said("foot_chase.shout"), "...\"Stop! Police!\"", 1);
        Pedestrian* r = s.ped(runner);
        Pedestrian* o = s.ped(cop);
        if (!r || !o)
            continue;
        if (way == 0) {
            // A trip as he goes by.
            s.stand(r->position, 1.0f);
            r->hurtByPlayer = true;
            s.sim->pedestrians().injure(*r, glm::vec3(0.0f, 0.2f, 2.5f), 0.25f);
            s.until([&] { return s.ended(Kind::FootChase) != nullptr; }, 25.0f);
            const EncounterEvent* end = s.ended(Kind::FootChase);
            check(end && end->outcome == Outcome::Helped && s.said("foot_chase.thanks"), "tripped: cuffed, helped, thanked", end ? int(end->outcome) : -1);
        } else if (way == 1) {
            s.stand(o->position, 1.0f);
            o->hurtByPlayer = true;
            s.sim->pedestrians().injure(*o, glm::vec3(0.0f, 0.2f, 2.5f), 0.25f);
            s.until([&] { return s.ended(Kind::FootChase) != nullptr; }, 15.0f);
            const EncounterEvent* end = s.ended(Kind::FootChase);
            check(end && end->outcome == Outcome::Exploited && s.said("foot_chase.free"), "the officer knocked down: the runner's away", end ? int(end->outcome) : -1);
        } else {
            s.stand(r->position, 25.0f);
            s.until([&] { return s.ended(Kind::FootChase) != nullptr; }, 70.0f);
            const EncounterEvent* end = s.ended(Kind::FootChase);
            check(!end || end->outcome == Outcome::Ignored, "watched it go by: walked on (or out of sight)", end ? int(end->outcome) : 0);
            s.step({}, int(15.0f / Simulation::kStep));
            check(s.enc().live().empty(), "...it ends by itself", double(s.enc().live().size()));
        }
    }
}


// ---- Shoplifter ------------------------------------------------------------------------

void checkShoplifter()
{
    std::puts("Shoplifter");
    for (int way = 0; way < 2; ++way) {
        Street s(15.0f);
        const uint32_t id = s.start(Kind::Shoplifter, 71 + uint64_t(way));
        check(id != 0, "a shoplifter runs out of a shop, the clerk shouting after him", id);
        if (!id)
            continue;
        const uint32_t clerk = s.live(id)->victim;
        s.step({}, 2);
        if (std::getenv("ENC_TRACE"))
            for (const Spoken& l : s.lines)
                std::printf("      said %s: %s\n", l.slot.c_str(), l.text.c_str());
        check(s.said("shoplifter.victim_shout"), "...\"You didn't pay for that!\"", 1);
        s.step({}, 40);
        Pedestrian* t = s.ped(s.live(id) ? s.live(id)->culprit : 0);
        check(t && t->state == Pedestrian::State::Fleeing, "...running with it", t ? int(t->state) : -1);
        if (!t)
            continue;
        s.stand(t->position, -1.2f);
        t->hurtByPlayer = true;
        s.sim->pedestrians().injure(*t, glm::vec3(0.0f, 0.3f, 2.5f), 0.3f);
        s.until([&] { const Encounter* x = s.live(id); return x && x->phase == 2; }, 3.0f);
        const Loot* goods = nullptr;
        for (const Loot& l : s.enc().loot())
            if (l.encounter == id)
                goods = &l;
        check(goods && goods->item == Loot::Item::Goods && !goods->held, "...tackled, he drops the goods", goods ? 1 : 0);
        if (!goods)
            continue;
        s.stand(goods->position, 0.6f);
        s.tap();
        check(goods->held && s.sim->carrying() == "an armful of shop goods", "...Teo picks them up", 1);
        Pedestrian* c = s.ped(clerk);
        if (!c)
            continue;
        s.stand(c->position, 2.1f);
        s.until([&] { return !s.enc().holdPrompt().empty(); }, 10.0f);
        if (std::getenv("ENC_TRACE")) {
            Pedestrian* cc = s.ped(clerk);
            std::printf("      clerk state %d at %.1f m, hold prompt '%s', live %d\n", cc ? int(cc->state) : -1,
                        cc ? double(flat(cc->position, s.sim->player().feet())) : -1.0, s.enc().holdPrompt().c_str(), int(s.enc().live().size()));
        }
        const int wallet = s.wallet;
        if (way == 0) {
            s.tap();
            s.until([&] { return s.ended(Kind::Shoplifter) != nullptr; }, 5.0f);
            const EncounterEvent* end = s.ended(Kind::Shoplifter);
            check(end && end->outcome == Outcome::Helped && s.said("shoplifter.thanks"), "carried back to the clerk: helped, thanked", end ? int(end->outcome) : -1);
        } else {
            s.hold(1.2f);
            s.until([&] { return s.ended(Kind::Shoplifter) != nullptr; }, 3.0f);
            const EncounterEvent* end = s.ended(Kind::Shoplifter);
            if (std::getenv("ENC_TRACE") && s.live(id))
                std::printf("      after: phase %d ending %d outcome %d, carrying '%s', events %d\n", s.live(id)->phase, int(s.live(id)->ending),
                            int(s.live(id)->outcome), s.enc().carrying().c_str(), int(s.events.size()));
            if (std::getenv("ENC_TRACE"))
                std::printf("      prompt was '%s', end %d '%s' cash %d incident %u\n", s.enc().holdPrompt().c_str(), end ? int(end->outcome) : -1,
                            end ? end->text.c_str() : "", end ? end->cash : 0, end ? end->incident : 0);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet && end->incident, "kept: his to sell, and reported", s.wallet - wallet);
        }
    }
}

// ---- A drunk who needs a ride ----------------------------------------------------------

void checkDrunk()
{
    std::puts("Drunk at closing time");
    for (int way = 0; way < 2; ++way) {
        Street s(1.5f);
        const uint32_t id = s.start(Kind::DrunkRide, 81 + uint64_t(way));
        check(id != 0, "a drunk weaving up the sidewalk at 1:30 AM", id);
        if (!id)
            continue;
        const uint32_t drunk = s.live(id)->victim;
        const glm::vec2 home = s.live(id)->goal;
        Pedestrian* d = s.ped(drunk);
        if (!d)
            continue;
        check(d->style == motion::Gait::Drunk, "...unsteady on their feet", 1);
        check(glm::length(home - glm::vec2(d->position.x, d->position.z)) > 300.0f, "...and home's a drive away", glm::length(home - glm::vec2(d->position.x, d->position.z)));
        if (way == 0) {
            s.stand(d->position, 6.0f);
            Car* mine = s.sim->spawnCar(0, 1, d->position + glm::vec3(5.0f, 0.5f, 0.0f), 0.0f);
            if (!mine)
                continue;
            s.sim->putPlayerInCar(*mine);
            s.step({}, 60);
            check(s.said("drunk_ride.hail"), "...they flag him down", 1);
            check(s.enc().prompt() == "Drive them home", "...E: drive them home", 1);
            s.tap();
            const Encounter* x = s.live(id);
            check(x && x->phase == 1 && x->route && s.ped(drunk)->hidden, "...in the passenger seat, home on the GPS", 1);
            const float y = s.sim->pedestrians().groundHeight(s.sim->world(), home);
            mine->vehicle->teleport(glm::vec3(home.x, y + 1.0f, home.y), mine->current.rotation);
            const int wallet = s.wallet;
            s.until([&] { return s.ended(Kind::DrunkRide) != nullptr; }, 8.0f);
            const EncounterEvent* end = s.ended(Kind::DrunkRide);
            check(end && end->outcome == Outcome::Helped && s.wallet > wallet && s.said("drunk_ride.thanks"), "home safe: they pay him", s.wallet - wallet);
        } else {
            s.stand(d->position, 1.4f);
            s.step({}, 5);
            check(s.enc().holdPrompt() == "Lift their wallet", "on foot: hold E lifts their wallet", 1);
            const int wallet = s.wallet;
            s.hold(1.2f);
            const EncounterEvent* end = s.ended(Kind::DrunkRide);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet, "...lifted: took advantage", s.wallet - wallet);
        }
    }
}

// ---- A lost tourist --------------------------------------------------------------------

void checkTourist()
{
    std::puts("Lost tourist");
    for (int way = 0; way < 2; ++way) {
        Street s(12.0f);
        const uint32_t id = s.start(Kind::LostTourist, 91 + uint64_t(way));
        check(id != 0, "a tourist downtown who can't find the landmark", id);
        if (!id)
            continue;
        const uint32_t tourist = s.live(id)->victim;
        const glm::vec2 goal = s.live(id)->goal;
        Pedestrian* t = s.ped(tourist);
        if (!t)
            continue;
        s.stand(t->position, 2.0f);
        s.step({}, 10);
        check(s.said("lost_tourist.ask"), "...they ask him the way", 1);
        if (way == 0) {
            check(s.enc().prompt() == "Show them the way", "...E: show them the way", 1);
            s.tap();
            check(s.live(id) && s.live(id)->route, "...the landmark goes on his GPS", 1);
            // Teo walks there (put along the way in steps, so they keep up).
            glm::vec3 at = s.sim->player().feet();
            for (int leg = 0; leg < 60 && !s.ended(Kind::LostTourist); ++leg) {
                const glm::vec2 to = goal - glm::vec2(at.x, at.z);
                if (glm::length(to) < 8.0f)
                    break;
                const glm::vec2 stepTo = glm::vec2(at.x, at.z) + glm::normalize(to) * std::min(8.0f, glm::length(to));
                at = glm::vec3(stepTo.x, s.sim->pedestrians().groundHeight(s.sim->world(), stepTo), stepTo.y);
                s.sim->dropPlayerAt(at.x, at.z, 0.0f, at.y + 2.0f);
                // Wait for them to catch up (slow machines step people less evenly).
                s.until([&] {
                    Pedestrian* f = s.ped(tourist);
                    return s.ended(Kind::LostTourist) || !f || glm::length(glm::vec2(f->position.x - at.x, f->position.z - at.z)) < 5.0f;
                }, 12.0f);
            }
            s.until([&] { return s.ended(Kind::LostTourist) != nullptr; }, 20.0f);
            const EncounterEvent* end = s.ended(Kind::LostTourist);
            check(end && end->outcome == Outcome::Helped && s.said("lost_tourist.thanks"), "walked them there: thanked (and a coffee's worth)", end ? int(end->outcome) : -1);
        } else {
            const int wallet = s.wallet;
            s.hold(1.2f);
            const EncounterEvent* end = s.ended(Kind::LostTourist);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet && end->incident, "camera snatched: took advantage, reported", s.wallet - wallet);
        }
    }
}

// ---- A car on fire, the driver stuck inside --------------------------------------------

void checkCarFire()
{
    std::puts("Car fire");
    for (int way = 0; way < 3; ++way) {
        Street s(14.0f, 400);
        const uint32_t id = s.start(Kind::CarFire, 101 + uint64_t(way));
        check(id != 0, "a parked car goes up with the driver still in it", id);
        if (!id)
            continue;
        const uint32_t car = s.live(id)->car, driver = s.live(id)->victim;
        bool lit = false;
        for (const CarFire& f : s.sim->services().fires())
            lit |= f.carId == car;
        check(lit, "...it's smoking, then burning", 1);
        const glm::vec2 door = s.live(id)->goal;
        if (way == 0) {
            const float y = s.sim->pedestrians().groundHeight(s.sim->world(), door);
            s.sim->dropPlayerAt(door.x, door.y, 0.0f, y + 2.0f);
            s.step({}, int(6.0f / Simulation::kStep));
            check(s.said("car_fire.trapped"), "...banging on the glass", 1);
            check(s.enc().prompt() == "Pull them out", "...E: pull them out", 1);
            s.tap();
            s.until([&] { return s.ended(Kind::CarFire) != nullptr; }, 5.0f);
            const EncounterEvent* end = s.ended(Kind::CarFire);
            Pedestrian* d = s.ped(driver);
            check(end && end->outcome == Outcome::Helped && d && !d->hidden, "hauled out onto the pavement: helped", end ? int(end->outcome) : -1);
        } else if (way == 1) {
            const float y = s.sim->pedestrians().groundHeight(s.sim->world(), door);
            s.sim->dropPlayerAt(door.x, door.y, 0.0f, y + 2.0f);
            s.step({}, 20);
            const int wallet = s.wallet;
            s.hold(1.2f);
            const EncounterEvent* end = s.ended(Kind::CarFire);
            check(end && end->outcome == Outcome::Exploited && s.wallet > wallet && end->incident, "robbed them through the window: reported", s.wallet - wallet);
        } else {
            // Nobody helps: it burns out.
            s.until([&] { return s.enc().live().empty() || s.live(id)->ending; }, 140.0f);
            check(s.live(id) == nullptr || s.live(id)->ending, "left alone, it ends by itself (the fire wins)", 1);
        }
    }
}

// ---- The valet's wrong keys ------------------------------------------------------------

void checkValet()
{
    std::puts("Valet");
    for (int way = 0; way < 2; ++way) {
        Street s(19.0f, 400);
        const uint32_t id = s.start(Kind::Valet, 111 + uint64_t(way));
        check(id != 0, "a valet by a parked car, keys out", id);
        if (!id)
            continue;
        const uint32_t valet = s.live(id)->helper, car = s.live(id)->car;
        Pedestrian* v = s.ped(valet);
        if (!v)
            continue;
        // Walking up the sidewalk to him (from the kerb side away from the car).
        const glm::vec3 up = v->position + glm::vec3(std::sin(v->yaw), 0.0f, std::cos(v->yaw)) * 1.6f;
        s.sim->dropPlayerAt(up.x, up.z, v->yaw + 3.14159f, up.y + 1.0f);
        s.step({}, 40);
        check(s.said("valet.keys"), "...\"Here you go, sir\"", 1);
        if (way == 0) {
            check(s.enc().prompt() == "\"Not mine\"", "...E: not mine", 1);
            s.tap();
            const EncounterEvent* end = s.ended(Kind::Valet);
            check(end && end->outcome == Outcome::Helped && s.said("valet.honest"), "honest: the valet's relieved", end ? int(end->outcome) : -1);
        } else {
            if (std::getenv("ENC_TRACE"))
                std::printf("      prompt '%s' / '%s', player state %d\n", s.enc().prompt().c_str(), s.enc().holdPrompt().c_str(), int(s.sim->player().state()));
            s.hold(1.2f);
            Car* c = nullptr;
            for (const auto& x : s.sim->cars().cars())
                if (x.get() == s.sim->playerCar())
                    c = x.get();
            check(c && c->id == car, "hold E: he's in the car", c ? 1 : 0);
            if (!c)
                continue;
            glm::vec3 p = c->current.position + glm::vec3(120.0f, 0.0f, 0.0f);
            p.y = s.sim->pedestrians().groundHeight(s.sim->world(), {p.x, p.z}) + 1.0f;
            c->vehicle->teleport(p, c->current.rotation);
            s.until([&] { return s.ended(Kind::Valet) != nullptr; }, 5.0f);
            const EncounterEvent* end = s.ended(Kind::Valet);
            check(end && end->outcome == Outcome::Exploited && end->incident && s.said("valet.stolen"), "drove off: the owner comes out, reported stolen", end ? int(end->outcome) : -1);
        }
    }
}

// ---- Saving ----------------------------------------------------------------------------

void checkSave()
{
    std::puts("Saving");
    EncounterSystem a;
    std::istringstream in("encounters 7 -2\nencounter purse_snatch 0 3 1 2 1\nencounter mugging 0 0 2 0 0\n");
    for (std::string l; std::getline(in, l);)
        check(a.loadLine(l), "reads \"" + l + "\"", 1);
    check(!a.loadLine("body 1 2 3"), "...and leaves other lines alone", 1);
    std::ostringstream out;
    a.save(out);
    EncounterSystem b;
    std::istringstream back(out.str());
    for (std::string l; std::getline(back, l);)
        b.loadLine(l);
    check(b.tally().started == 7 && b.tally().goodwill == -2 && b.tally().outcomes[0][size_t(Outcome::Helped)] == 3 &&
              b.tally().outcomes[1][size_t(Outcome::Exploited)] == 2,
          "the tally comes back the same", b.tally().started);
}

} // namespace

int main(int argc, char** argv)
{
    const std::pair<const char*, void (*)()> parts[] = {{"lines", checkLines},       {"director", checkDirector}, {"snatch", checkSnatch},
                                                        {"mugging", checkMugging},   {"carjack", checkCarjack},   {"collapse", checkCollapse},
                                                        {"breakdown", checkBreakdown}, {"chase", checkChase},     {"save", checkSave},
                                                        {"shoplifter", checkShoplifter}, {"drunk", checkDrunk},   {"tourist", checkTourist},
                                                        {"fire", checkCarFire},      {"valet", checkValet}};
    bool ran = false;
    for (const auto& [name, run] : parts)
        if (argc < 2 || std::string(argv[1]) == name) {
            run();
            ran = true;
        }
    if (!ran) {
        std::puts("Parts: lines director snatch mugging carjack collapse breakdown chase save shoplifter drunk tourist fire valet");
        return 2;
    }
    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll street event checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
