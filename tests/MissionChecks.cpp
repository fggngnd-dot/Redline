// Headless checks of missions, the story's flags and saving (no window).
//
//   * the mission file format: branches, choices named by option, labels,
//     errors for mistakes;
//   * story conditions (and, or, comparisons, missing flags);
//   * every .mission in assets/missions reads cleanly and its places are on
//     the island, at a street's kerb where asked, with a GPS route between them;
//   * the opening mission ("Out") played start to finish three times on the
//     real island, once for each answer to the teller choice: the crew gets in
//     and out, the police come and go, the right flags, loyalty and reward;
//   * failing (the getaway car wrecked) and retrying from the checkpoint;
//   * a save written and read back (money, homes, story flags, weapons, where you were).
//
// Run RedlineMissionChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "gigs/Bounty.h"
#include "city/CityServices.h"
#include "weather/WeatherSystem.h"
#include "gigs/Repo.h"
#include "CarModels.h"
#include "gigs/GigBoard.h"
#include "map/MapRoute.h"
#include "places/PlaceSystem.h"
#include "story/Missions.h"
#include "story/SaveGame.h"
#include "story/StoryState.h"
#include "HumanDetail.h"
#include "Pedestrians.h"

#include <redline/Textures.h>

#include <cmath>
#include <cctype>
#include <map>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <glm/geometric.hpp>
#include <memory>
#include <set>
#include <sstream>
#include <string>

using namespace sandbox;
using namespace sandbox::story;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

Car* findCar(Simulation& sim, uint32_t id)
{
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}

void stepFrames(Simulation& sim, MissionSystem& ms, StoryState& story, MissionInput in, int frames)
{
    for (int i = 0; i < frames; ++i) {
        sim.update(SimInput{}, Simulation::kStep);
        ms.update(sim, story, in, Simulation::kStep);
        in = MissionInput{};
        sim.takeMessages();
        sim.takeRadio();
    }
}

struct PlayResult {
    bool passed = false;
    int frames = 0;
    int linesSaid = 0;
    bool sawPolice = false;
    bool crewBoarded = false;
    std::string stuckAt;
};

// Plays the mission in progress like a (very fast) player: teleports the car
// where the objective is, answers the choice, loses the cops.
PlayResult play(Simulation& sim, MissionSystem& ms, StoryState& story, int answer, int maxFrames = 60 * 60 * 20,
                const std::string& id = "out")
{
    PlayResult r;
    int lastLine = -1, sameFor = 0;
    for (int f = 0; f < maxFrames; ++f) {
        r.frames = f;
        if (!ms.active())
            break;
        if (ms.failed()) {
            r.stuckAt = "failed: " + ms.failReason();
            break;
        }
        const Mission& m = *ms.current();
        MissionInput in;
        if (ms.step() < int(m.steps.size())) {
            const Step& s = m.steps[size_t(ms.step())];
            ms.autopilot(sim, in, answer);
            if (s.op == Op::LoseCops && sim.services().wanted().stars() > 0)
                r.sawPolice = true;
            if (ms.step() == lastLine) {
                if (++sameFor > 60 * 90) {
                    r.stuckAt = "stuck on line " + std::to_string(s.line);
                    break;
                }
            } else {
                sameFor = 0;
                lastLine = ms.step();
            }
        }
        sim.update(SimInput{}, Simulation::kStep);
        ms.update(sim, story, in, Simulation::kStep);
        r.linesSaid += int(ms.takeLines().size());
        if (ms.actorInCar("roz"))
            r.crewBoarded = true;
        sim.takeMessages();
        sim.takeRadio();
    }
    r.passed = !ms.active() && story.get("done." + id) == 1;
    return r;
}

} // namespace

int main()
{
    const std::string missionDir = redline::assetPath("missions");

    // --- The file format ---
    std::printf("Mission file format\n");
    {
        const char* text = R"(
mission demo
title "Demo"
kind stranger
requires done.out and loyalty.roz >= 40
cast a "Ann" voice 2
marker here at 10 20
marker there near here 5 0
say a "Hello"   # a comment
choice pick "Which?" 5 2
  option left "Go left"
  option right "Go right"
if choice.pick == right
  set went.right 1
elif loyalty.roz < 10
  set went.nowhere 1
else
  set went.left 1
end
label again
jump done
set never 1
label done
pass
)";
        Mission m;
        std::vector<std::string> errors;
        const bool ok = parseMission(text, "demo.mission", m, errors);
        check(ok && errors.empty(), "a well-written mission reads with no errors", double(errors.size()));
        for (const std::string& e : errors)
            std::printf("      %s\n", e.c_str());
        check(m.kind == MissionKind::Stranger && m.title == "Demo", "header: kind and title");
        check(m.marker("there") && m.marker("there")->near == "here", "markers: near another one");
        int ifStep = -1;
        for (size_t i = 0; i < m.steps.size(); ++i)
            if (m.steps[i].op == Op::JumpIfNot && ifStep < 0)
                ifStep = int(i);
        check(ifStep >= 0 && m.steps[size_t(ifStep)].text == "choice.demo.pick == 2", "choice options by name become numbers");
        bool jumpsOk = true;
        for (const Step& s : m.steps)
            if ((s.op == Op::Jump || s.op == Op::JumpIfNot) && (s.target < 0 || s.target > int(m.steps.size())))
                jumpsOk = false;
        check(jumpsOk, "every branch and jump lands inside the mission");

        Mission bad;
        std::vector<std::string> badErrors;
        parseMission("mission bad\nsay nobody \"hi\"\nif done.x\nfly away\nreach nowhere\n", "bad.mission", bad, badErrors);
        check(badErrors.size() >= 4, "mistakes are reported (unknown cast, step, marker, missing end)", double(badErrors.size()));
    }

    // --- Conditions ---
    std::printf("Story conditions\n");
    {
        StoryState s;
        s.set("done.out", 1);
        s.add("loyalty.roz", 150); // clamps to 100
        s.set("standing.combine", -20);
        check(s.get("loyalty.roz") == 100, "loyalty stays within 0..100", s.get("loyalty.roz"));
        check(s.test("done.out"), "a set flag is true");
        check(s.test("!done.chase"), "a missing flag is false");
        check(s.test("loyalty.roz >= 60 and standing.combine < 0"), "and + comparisons");
        check(s.test("done.chase or done.out"), "or");
        check(!s.test("done.out and done.chase"), "and is false if either is");
        check(s.alive("roz") && s.test("alive.roz"), "companions are alive unless a flag says not");
        std::stringstream io;
        s.log("Out: left the money and ran.");
        s.save(io);
        StoryState t;
        std::string line;
        while (std::getline(io, line))
            t.loadLine(line);
        check(t.get("standing.combine") == -20 && t.history().size() == 1, "flags and the run log save and load");
    }

    // --- Who plays whom: a part with a fixed face gets one of the right sex. The street people (crowd.txt) took over the
    // everyday looks with their own sex and age, so a number that once meant a man can mean a woman now.
    {
        std::printf("Casting\n");
        std::map<int, bool> sculptedFemale;
        for (const StreetPerson& p : streetPeople())
            sculptedFemale[p.look] = p.female;
        int fixed = 0, wrong = 0;
        for (const auto& entry : std::filesystem::directory_iterator(missionDir)) {
            if (entry.path().extension() != ".mission")
                continue;
            std::ifstream in(entry.path());
            std::map<std::string, int> voice;
            std::vector<std::pair<std::string, int>> actors;
            std::string line;
            while (std::getline(in, line)) {
                std::istringstream ls(line);
                std::string op, who;
                if (!(ls >> op >> who))
                    continue;
                if (op == "cast") {
                    std::string w;
                    while (ls >> w)
                        if (w == "voice" && (ls >> w) && std::isdigit(static_cast<unsigned char>(w[0])))
                            voice[who] = std::stoi(w);
                } else if (op == "actor") {
                    int look = -1;
                    if (ls >> look && look >= 0)
                        actors.emplace_back(who, look);
                }
            }
            for (const auto& [who, look] : actors) {
                const auto v = voice.find(who);
                // (a child's part is voiced by a woman; there are no children to play them yet, so a young man stands in)
                if (v == voice.end() || look >= kCivilianLooks || who == "kid")
                    continue;
                ++fixed;
                const bool woman = v->second == 2 || v->second == 3 || v->second == 6;
                const auto s = sculptedFemale.find(look);
                const bool female = s != sculptedFemale.end() ? s->second : pedLooks()[size_t(look)].female;
                if (female != woman) {
                    ++wrong;
                    std::printf("      %s: %s (look %d) has a %s voice\n", entry.path().filename().string().c_str(), who.c_str(), look,
                                woman ? "woman's" : "man's");
                }
            }
        }
        check(fixed > 10 && wrong == 0, "every part with a fixed face is played by someone of the voice's sex", double(wrong));
        int described = 0;
        for (const StreetPerson& p : streetPeople())
            described += p.described ? 1 : 0;
        check(described == int(streetPeople().size()), "every street person is described in words (crowd-looks.txt)",
              double(int(streetPeople().size()) - described));
    }

    // --- The mission files ---
    std::printf("Mission files in %s\n", missionDir.c_str());
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    {
        MissionSystem ms(*world);
        ms.load(missionDir);
        for (const std::string& e : ms.errors())
            std::printf("      %s\n", e.c_str());
        check(ms.errors().empty(), "every mission file reads cleanly", double(ms.errors().size()));
        check(ms.find("out") >= 0, "the opening mission is there", double(ms.missions().size()));
        const float half = float(world->blocksPerSide()) * world->pitch() * 0.5f;
        for (const Mission& m : ms.missions()) {
            bool inside = true;
            for (const Marker& k : m.markers) {
                // Random markers (and markers placed near them) wait for the mission to start.
                const Marker* base = &k;
                for (int hops = 0; base && base->category < 0 && !base->near.empty() && hops < 8; ++hops)
                    base = m.marker(base->near);
                if (base && base->category >= 0)
                    continue;
                const glm::vec2 c = world->origin() + glm::vec2(half);
                if (!k.resolved || std::abs(k.at.x - c.x) > half || std::abs(k.at.y - c.y) > half)
                    inside = false;
            }
            check(inside, m.id + ": every fixed marker is on the island");
        }
        if (const int i = ms.find("out"); i >= 0) {
            const Mission& m = ms.missions()[size_t(i)];
            std::vector<glm::vec2> route;
            const bool r1 = map::GpsRoute::plan(*world, ms.markerPosition(m, "jail"), ms.markerPosition(m, "garage"), route);
            check(r1 && route.size() > 2, "out: a road route from the jail to the garages", double(route.size()));
            const bool r2 = map::GpsRoute::plan(*world, ms.markerPosition(m, "market"), ms.markerPosition(m, "bank"), route);
            check(r2, "out: a road route from Kowalski's to the bank", double(route.size()));
            const Marker* bank = m.marker("bank");
            check(bank && bank->hasKerb, "out: the bank's marker is at a kerb");
            StoryState fresh;
            const std::vector<int> offered = ms.available(fresh);
            check(offered.size() == 1 && ms.missions()[size_t(offered[0])].id == "out", "a new story offers only the opening mission",
                  double(offered.size()));
            fresh.set("done.out", 1);
            bool outGone = true;
            for (int k : ms.available(fresh))
                if (ms.missions()[size_t(k)].id == "out")
                    outGone = false;
            check(outGone, "once it's done it's not offered again");
        }
    }

    // --- Playing "Out", once per answer ---
    Simulation::deterministic = true;
    const char* answers[] = {"", "shoot", "hostage", "run"};
    const bool jobsOnly = std::getenv("MISSION_JOBS_ONLY") != nullptr; // (quicker runs while writing jobs)
    for (int answer = 1; answer <= (jobsOnly ? 0 : 3); ++answer) {
        std::printf("Playing \"Out\" (answer: %s)\n", answers[answer]);
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.godMode = true; // the police shoot back: this checks the mission, not Teo's aim
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        StoryState story;
        int cash = 0, autosaves = 0, timeSet = -1;
        ms.giveCash = [&](int d) { cash += d; };
        ms.autosave = [&] { ++autosaves; };
        ms.setTimeOfDay = [&](int t) { timeSet = t; };
        check(ms.start(sim, story, "out"), "started");
        const PlayResult r = play(sim, ms, story, answer);
        if (!r.stuckAt.empty())
            std::printf("      %s (line %d)\n", r.stuckAt.c_str(), ms.stepLine());
        check(r.passed, "passed", r.frames / 60.0);
        check(r.crewBoarded, "Roz got in the car");
        check(r.sawPolice, "the police came after the job");
        check(r.linesSaid >= 20, "the dialogue was said", r.linesSaid);
        check(story.get("choice.out.teller") == answer, "the choice was kept", story.get("choice.out.teller"));
        check(autosaves == 1, "the game autosaved after it", autosaves);
        check(timeSet == 1, "the morning light was set (golden hour)", timeSet);
        if (answer == 1) {
            check(story.get("teller.alive", 1) == 0 && story.get("loyalty.roz") == 30, "shoot: teller dead, Roz's loyalty down",
                  story.get("loyalty.roz"));
            check(cash == 6000, "shoot: paid $6,000", cash);
        } else if (answer == 2) {
            check(story.get("teller.released") == 1 && story.get("loyalty.roz") == 45, "hostage: let go, Roz a bit put off",
                  story.get("loyalty.roz"));
            check(cash == 6000, "hostage: paid $6,000", cash);
        } else {
            check(story.get("teller.ally") == 1 && story.get("loyalty.roz") == 60, "run: teller an ally later, Roz likes it",
                  story.get("loyalty.roz"));
            check(cash == 500, "run: only gas money", cash);
        }
        check(story.get("done.out") == 1 && !story.has("reward.pending"), "done.out set, nothing left pending");
        check(!story.history().empty(), "the run log has the choice", double(story.history().size()));
    }

    // --- Act 1 goes on: "Calle 26", then the "Loose Ends" variant that fits how "Out" went ---
    const char* variants[] = {"", "loose_ends_shot", "loose_ends_hostage", "loose_ends_ally"};
    for (int teller = 1; teller <= (jobsOnly ? 0 : 3); ++teller) {
        std::printf("Act 1 after \"Out\" (teller answer %d)\n", teller);
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.godMode = true;
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        ms.seed(7 + teller);
        StoryState story;
        story.set("done.out", 1);
        story.set("choice.out.teller", teller);
        story.set("loyalty.roz", 50);
        int cash = 0;
        ms.giveCash = [&](int d) { cash += d; };
        bool calleOffered = false;
        for (int i : ms.available(story))
            calleOffered = calleOffered || ms.missions()[size_t(i)].id == "calle26";
        check(calleOffered, "\"Calle 26\" is offered after \"Out\"");
        const int crew = teller; // 1 join, 2 not yet, 3 never
        check(ms.start(sim, story, "calle26"), "Calle 26 started");
        PlayResult r = play(sim, ms, story, crew, 60 * 60 * 15, "calle26");
        if (!r.stuckAt.empty())
            std::printf("      %s (line %d)\n", r.stuckAt.c_str(), ms.stepLine());
        check(r.passed, "Calle 26 passed", r.frames / 60.0);
        check(r.sawPolice, "Calle 26: the police came after the lowrider");
        check(story.get("choice.calle26.crew") == crew, "Calle 26: Chuy's question answered", story.get("choice.calle26.crew"));
        const int chuy = story.get("loyalty.chuy");
        check(crew == 1 ? (chuy == 75 && story.get("joined.chuy") == 1) : crew == 2 ? chuy == 45 : chuy == 15,
              "Calle 26: Chuy's loyalty follows the answer", chuy);
        // Exactly one "Loose Ends" is offered: the one for this teller.
        std::vector<std::string> loose;
        for (int i : ms.available(story))
            if (ms.missions()[size_t(i)].variantOf == "loose_ends")
                loose.push_back(ms.missions()[size_t(i)].id);
        check(loose.size() == 1 && loose[0] == variants[teller], std::string("one Loose Ends offered: ") + variants[teller],
              double(loose.size()));
        if (loose.size() == 1) {
            ms.start(sim, story, loose[0]);
            r = play(sim, ms, story, 2, 60 * 60 * 15, loose[0]);
            if (!r.stuckAt.empty())
                std::printf("      %s (line %d)\n", r.stuckAt.c_str(), ms.stepLine());
            check(r.passed, loose[0] + " passed", r.frames / 60.0);
            check(ms.carId("getaway") == 0, loose[0] + ": the getaway car went in the crusher");
            bool still = false;
            for (int i : ms.available(story))
                still = still || ms.missions()[size_t(i)].variantOf == "loose_ends";
            check(!still, "Loose Ends isn't offered again in any form");
            if (teller == 3)
                check(story.get("teller.contact") == 1, "the teller is now a contact");
            if (teller == 2)
                check(story.get("lena.lied") == 1, "Lena got the Ashby Boys story");
        }
    }

    // --- The end of Act 1 and Act 2 "The Climb": both sides of "Lantern Night" ---
    // run 1: the Combine, Teo watches his mirrors (spots every tail: Roz lives, turns informant)
    // run 2: the Lantern Quarter (Chuy dies)
    // run 3: the Combine, Teo never looks back (Roz is shot)
    for (int run = 1; run <= (jobsOnly ? 0 : 3); ++run) {
        const int side = run == 2 ? 2 : 1;
        std::printf("Act 1 finale and Act 2, %s path%s\n", side == 1 ? "Combine" : "Lantern Quarter",
                    run == 3 ? " (no looking back)" : "");
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.godMode = true;
        sim.fight().ambient = false;
        sim.destruction().fireTimeScale = 4.0f;
        MissionSystem ms(*world);
        ms.load(missionDir);
        ms.seed(20 + run);
        StoryState story;
        story.set("done.out", 1);
        story.set("done.calle26", 1);
        story.set("done.loose_ends_ally", 1); // (an old save: no done.loose_ends yet)
        story.set("loyalty.roz", 50);
        story.set("loyalty.chuy", 45);
        int cash = 0;
        ms.giveCash = [&](int d) { cash += d; };
        ms.update(sim, story, MissionInput{}, 1.0f / 60.0f); // free roam fills in done.loose_ends
        check(story.get("done.loose_ends") == 1, "an old save's Loose Ends counts for the beat");
        const char* chain[] = {"pops_truck", "two_flat", "the_regulars", "paper_trail", "lantern_night", "fallout", "tank_farm"};
        // pops, two-flat (1 Chuy, 2 cops, 3 let go), regulars (1 lean, 2 buy, 3 tip), paper (1 keep, 2 sell),
        // lantern (1 burn, 2 warn), fallout (1 = looks back), tank farm (1 now, 2 clear the street)
        const int answers[3][7] = {{1, 1, 1, 1, 1, 1, 1}, {2, 3, 3, 2, 2, 2, 2}, {2, 2, 2, 2, 1, 2, 2}};
        bool ok = true;
        for (int k = 0; k < 7 && ok; ++k) {
            std::string id = chain[k];
            if (id == "fallout")
                id = side == 1 ? "fallout_combine" : "fallout_lantern";
            bool offered = false;
            for (int i : ms.available(story))
                offered = offered || ms.missions()[size_t(i)].id == id;
            check(offered, id + " is offered");
            ms.start(sim, story, id);
            PlayResult r = play(sim, ms, story, answers[run - 1][k], 60 * 60 * 15, id);
            if (!r.stuckAt.empty())
                std::printf("      %s (line %d)\n", r.stuckAt.c_str(), ms.stepLine());
            check(r.passed, id + " passed", r.frames / 60.0);
            ok = r.passed;
            if (!ok)
                break;
            if (id == "pops_truck")
                check(story.get("ashby.seen") == (run == 1 ? 1 : 0), "Pop's Truck: the Ashby car spotted only by a watchful Teo");
            if (id == "two_flat") {
                check(story.get("pop.homeless") == 1, "Two-Flat: Pop's building is gone");
                check(!sim.destruction().fireSites().empty() || !sim.destruction().structures().empty(), "Two-Flat: the building burned");
            }
            if (id == "paper_trail")
                check(story.get("unit9.seen") == (run == 1 ? 1 : 0), "Paper Trail: Unit 9's car spotted only by a watchful Teo");
            if (id == "lantern_night") {
                check(!sim.destruction().fireSites().empty(), "lantern_night: the hall is burning");
                check(story.get("path.act2") == side, "Lantern Night set the Act 2 path", story.get("path.act2"));
            }
            if (id == "tank_farm")
                check(story.get("tank_farm.cleared") == (answers[run - 1][k] == 2 ? 1 : 0), "Tank Farm: the street cleared (or not)");
        }
        if (!ok)
            continue;
        if (run == 1)
            check(story.alive("roz") && story.get("roz.informant") == 1, "Combine path, tail spotted: Roz lives and goes to the FBI");
        else if (run == 3)
            check(!story.alive("roz") && story.alive("chuy"), "Combine path, tail missed: Roz is dead, Chuy lives");
        else
            check(!story.alive("chuy") && story.alive("roz"), "Lantern path: Chuy is dead, Roz lives");
        check(story.get("done.fallout") == 1 && story.get("done.tank_farm") == 1, "Act 2's Fallout and finale are done");
        if (side == 1)
            check(story.get("standing.combine") > 0 && story.get("standing.lantern") < 0, "Combine path: the Combine likes Teo, the Quarter doesn't");
        else
            check(story.get("standing.combine") < 0 && story.get("standing.lantern") > 0, "Lantern path: standings flipped");
    }

    // --- Side jobs: gig apps, the bounty house, a stranger ---
    const char* jobs[] = {"dash_food",         "lyft_ride",       "amazoom_route",   "bail_skip",     "mabel",
                          // RideLine's riders (13_lyfted_*): twice each, once per answer
                          "lyft_last_call",    "lyft_drive_thru", "lyft_wait_here",  "lyft_labour",   "lyft_tourist",
                          "lyft_followed",     "lyft_hitchhiker", "lyft_theories",   "lyft_blues",    "lyft_backseat",
                          "lyft_eater",        "lyft_underage",   "lyft_stakeout",   "lyft_fan",      "lyft_granny",
                          "lyft_off_duty",
                          // DoorDosh and ParcelRun variations (14_*)
                          "dash_double",       "dash_wrong_door", "amazoom_pirate",
                          // Hook & Crook Recovery (22_repo): once per answer to an owner who objects
                          "repo",
                          // a valet shift (23_valet): once per answer to the supercar's temptation
                          "valet",
                          // The Operator's payphone contracts (24_operator): shot, then run over ("an accident")
                          "operator",
                          // Kowal Towing's snow route (25_snow_route): a plow on a snowy morning
                          "snow_route",
                          // a Mister Melty truck on a hot afternoon (26_ice_cream): the line comes to the window
                          "ice_cream"};
    const char* onlyJob = std::getenv("MISSION_JOB"); // (one job while writing it)
    for (const char* job : jobs) {
        if (onlyJob && std::string(job) != onlyJob)
            continue;
        const bool rider = (std::string(job).rfind("lyft_", 0) == 0 && std::string(job) != "lyft_ride") ||
                           std::string(job).rfind("dash_", 0) == 0 && std::string(job) != "dash_food" ||
                           std::string(job) == "amazoom_pirate" || std::string(job) == "operator"; // once per answer
        const bool repo = std::string(job) == "repo";
        const bool valet = std::string(job) == "valet";
        std::printf("Playing \"%s\" a few times\n", job);
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.godMode = true;
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        ms.seed(1234);
        StoryState story;
        story.set("done.out", 1);
        story.set("gig.night", 1); // the night-only riders (the gig session sets it in the game)
        if (std::string(job) == "lyft_granny")
            story.set("stranger.mabel", 1); // Mabel books rides once Teo's met her
        if (std::string(job) == "operator")
            story.set("jobs.bail_skip", 3); // the payphone rings once Teo's brought in a few skips
        const bool snow = std::string(job) == "snow_route";
        const bool iceCream = std::string(job) == "ice_cream";
        if (iceCream) {
            story.set("gig.hour", 15);
            story.set("gig.hot", 1);
        }
        if (snow) { // a January morning after a storm: ~2.5 inches packed on the streets
            sim.weather().setDayOfYear(20.0f);
            sim.weather().pushAnomaly(-4.0f);
            sim.weather().frozen = true;
            sim.weather().settleSnow(0.15f);
            sim.weather().setRoadSnow(6.0f);
            story.set("gig.road_snow", 60); // (the gig session reads it off the streets in the game)
        }
        int cash = 0;
        ms.giveCash = [&](int d) { cash += d; };
        // Gig jobs are paid by their app (gigs/GigBoard.h), the rest by the mission.
        gigs::GigBoard board;
        board.pay = [&](int d) { cash += d; };
        gigs::GigContext gctx;
        int fees = 0, cashTips = 0;
        ms.finished = [&](const Mission&, bool passed) {
            gigs::RunQuality q; // as GigSession::finished reads the mission's say
            q.mood = story.get("gig.mood");
            q.fee = float(story.get("gig.fee"));
            q.extraTip = float(story.get("gig.cash_tip"));
            fees += story.get("gig.fee");
            cashTips += story.get("gig.cash_tip");
            for (const char* k : {"gig.mood", "gig.fee", "gig.cash_tip"})
                story.erase(k);
            board.finish(passed, q, gctx);
        };
        const int runs = std::string(job) == "bail_skip" ? 9 : repo ? 6 : valet ? 3 : snow ? 1 : std::string(job) == "mabel" || rider ? 2 : 3;
        std::vector<glm::vec2> firstMarkers;
        std::set<int> nerves;
        bool allPassed = true, braces = false, placesDiffer = false, operatorOk = true, snowOk = true, iceOk = true;
        for (int run = 0; run < runs; ++run) {
            if (std::string(job) == "mabel")
                story.erase("done.mabel");
            story.set("gig.comfort", run == 0 ? 95 : 40); // a smooth ride, then a rough one
            if (repo)
                story.set("gig.night", run % 2); // by day the owners come out; at night only the angry ones
            story.set("gig.spills", run == 0 ? 0 : 1);
            const int cashBefore = cash;
            if (!ms.start(sim, story, job)) {
                allPassed = false;
                break;
            }
            const Mission& m = *ms.current();
            if (gigs::App app; gigs::appFromName(m.app, app)) {
                RolledRun r;
                r.mission = m.id;
                r.markers = m.markers;
                board.startedDirectly(app, r, gctx);
            }
            std::vector<glm::vec2> markers;
            for (const Marker& k : m.markers)
                markers.push_back(k.at);
            if (run == 0)
                firstMarkers = markers;
            else if (markers != firstMarkers)
                placesDiffer = true;
            bool unresolved = false;
            for (const Marker& k : m.markers)
                unresolved = unresolved || !k.resolved;
            if (unresolved)
                std::printf("      run %d: a marker wasn't placed\n", run);
            int frames = 0;
            std::string stuck;
            // Play, watching the text for {names} left unfilled.
            for (; frames < 60 * 60 * 12 && ms.active(); ++frames) {
                if (ms.failed()) {
                    stuck = "failed: " + ms.failReason();
                    break;
                }
                MissionInput in;
                ms.autopilot(sim, in, run % 2 + 1);
                sim.update(SimInput{}, Simulation::kStep);
                ms.update(sim, story, in, Simulation::kStep);
                for (const SpokenLine& l : ms.takeLines())
                    braces = braces || l.text.find('{') != std::string::npos || l.who.find('{') != std::string::npos;
                braces = braces || ms.objective().find('{') != std::string::npos;
                sim.takeMessages();
                sim.takeRadio();
            }
            const bool passed = !ms.active() && story.get("done." + std::string(job)) == 1;
            if (!passed)
                std::printf("      run %d didn't pass: %s (line %d)\n", run, stuck.empty() ? "out of time" : stuck.c_str(),
                            ms.stepLine());
            allPassed = allPassed && passed && !unresolved && (cash > cashBefore || valet); // (a valet fired for joyriding earns nothing)
            if (ms.active())
                ms.abandon(sim, story);
            nerves.insert(story.get("roll.bail_skip.nerve"));
            if (snow) {
                int plowedFaces = 0;
                for (const auto& [key, fw] : sim.city().facesWinter())
                    plowedFaces += fw.plowedFallen >= 0.0f && fw.berm > 0.0f;
                std::printf("      %d faces plowed by Teo, %d with a blade's ridge at the kerb, %.0f m blade down\n",
                            sim.city().playerFacesPlowed(), plowedFaces, sim.city().playerPlowMetres());
                snowOk = snowOk && sim.city().playerFacesPlowed() >= 8 && plowedFaces >= 8 && cash - cashBefore == 400;
            }
            if (iceCream) {
                std::printf("      sold %d from the truck, $%d through the window\n", sim.city().playerIceCreamSold(),
                            sim.city().playerIceCreamTakings());
                iceOk = iceOk && sim.city().playerIceCreamSold() >= 20 * (run + 1) && sim.city().playerIceCreamTakings() >= 60 * (run + 1);
            }
            if (std::string(job) == "operator")
                operatorOk = operatorOk && story.get("hit.operator.mark") == (run % 2 == 0 ? 1 : 3) && cash - cashBefore >= 3000;
            std::printf("      run %d: %.0f s, +$%d (fees so far $%d, cash tips $%d)\n", run, frames / 60.0,
                        cash - cashBefore, fees, cashTips);
        }
        check(allPassed, std::string(job) + ": passed every run, paid each time", cash);
        if (iceCream)
            check(iceOk, "Mister Melty: twenty sold to people who walked up to the window, the takings counted");
        if (snow)
            check(snowOk, "Snow route: 8 blocks really plowed, paid with the storm rate", sim.city().playerFacesPlowed());
        if (std::string(job) == "operator")
            check(operatorOk, "The Operator: a shot mark is a plain hit, a run-over one an accident with the bonus");
        check(!braces, std::string(job) + ": every {name} in the text was filled in");
        // (riders from rare places, a club or a cemetery gate, can come from the same one twice)
        if (runs > 1 && std::string(job) != "bail_skip" && std::string(job) != "mabel" &&
            std::string(job) != "lyft_followed" && !iceCream && !snow && std::string(job) != "lyft_hitchhiker" &&
            std::string(job) != "lyft_stakeout")
            check(placesDiffer, std::string(job) + ": new places each run");
        if (std::string(job) != "mabel")
            check(story.get("jobs." + std::string(job)) == runs, std::string(job) + ": the phone counts the runs",
                  story.get("jobs." + std::string(job)));
        if (std::string(job) == "bail_skip") {
            check(nerves.count(1) && nerves.count(2) && nerves.count(3), "bail_skip: skips gave up, ran and fought",
                  double(nerves.size()));
            check(story.get("standing.bail") > 0, "bail_skip: Brandt likes Teo", story.get("standing.bail"));
        }
        if (std::string(job) == "mabel")
            check(story.get("stranger.mabel") == 1, "mabel: she's seen Teo drive");
    }

    // --- Brandt Bail Bonds' board of skip files (gigs/Bounty.h) ---
    if (!onlyJob || std::string(onlyJob) == "bounty_board") {
        std::printf("The bounty board\n");
        Simulation sim(world);
        sim.godMode = true;
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        ms.seed(77);
        StoryState story;
        story.set("done.out", 1);
        int cash = 0;
        ms.giveCash = [&](int d) { cash += d; };
        int opened = 0;
        ms.openBoard = [&](const Mission& m) { opened += m.id == "bail_skip"; };
        gigs::BountyBoard board;
        board.seed(9);
        board.refresh(ms, sim, 1);
        check(int(board.files().size()) == gigs::BountyBoard::kFiles, "four skip files on the board",
              double(board.files().size()));
        bool feesFair = true, looksFit = true, placesNamed = true, described = true;
        for (const gigs::SkipFile& f : board.files()) {
            const int pct = f.fee * 100 / std::max(f.bond, 1) / (f.danger >= 3 ? 2 : 1);
            feesFair = feesFair && (pct >= 9 || f.fee == 300) && (pct <= 21 || f.fee == 15000) && f.deadFee < f.fee;
            looksFit = looksFit && pedLooks()[size_t(f.look)].female == f.female;
            placesNamed = placesNamed && !f.home.empty() && !f.work.empty() && !f.hangout.empty();
            described = described && !f.looks.empty() && f.habit.find('{') == std::string::npos;
            std::printf("      %s, %d: %s, bond $%d, fee $%d, danger %d, at %d (%s / %s / %s)\n      looks: %s\n", f.name.c_str(),
                        f.age, gigs::charges()[size_t(f.charge)].name, f.bond, f.fee, f.danger, f.where, f.home.c_str(),
                        f.work.c_str(), f.hangout.c_str(), f.looks.c_str());
        }
        check(feesFair, "fees are 10-20% of the bond (doubled for dangerous skips), a body pays less");
        check(looksFit, "each photo fits the skip (a woman's name, a woman's face)");
        check(placesNamed, "every file has a home, a work place and a hangout");
        check(described, "every file describes the photo and fills in its habits");
        // Walking up to Brandt's door opens the board instead of starting a hunt.
        {
            ms.goToStart(sim, "bail_skip");
            {
                for (int i = 0; i < 30 && !ms.active(); ++i) {
                    MissionInput in;
                    sim.update(SimInput{}, Simulation::kStep);
                    ms.update(sim, story, in, Simulation::kStep);
                }
            }
            check(opened > 0 && !ms.active(), "Brandt's door opens the board (no hunt starts by itself)", opened);
        }
        // Play files through: each starts exactly as the file says, pays its fee.
        std::set<int> wheres;
        bool pinned = true, paid = true, passedAll = true, braces = false;
        for (int run = 0; run < 6; ++run) {
            if (board.files().empty())
                board.refresh(ms, sim, 1 + run);
            gigs::SkipFile f;
            if (!board.take(0, f)) {
                passedAll = false;
                break;
            }
            const int before = cash;
            if (!ms.start(sim, story, f.run)) {
                passedAll = false;
                break;
            }
            pinned = pinned && story.get("roll.bail_skip.where") == f.where && story.get("skip.fee") == f.fee &&
                     ms.castName("skip") == f.name;
            wheres.insert(f.where);
            int frames = 0;
            for (; frames < 60 * 60 * 12 && ms.active() && !ms.failed(); ++frames) {
                MissionInput in;
                ms.autopilot(sim, in, run % 3 + 1);
                sim.update(SimInput{}, Simulation::kStep);
                ms.update(sim, story, in, Simulation::kStep);
                for (const SpokenLine& l : ms.takeLines())
                    braces = braces || l.text.find('{') != std::string::npos;
                braces = braces || ms.objective().find('{') != std::string::npos;
                sim.takeMessages();
                sim.takeRadio();
                if (sim.services().wanted().stars() > 0 && frames % 600 == 0)
                    sim.setWanted(0); // (the checks don't drive away from police)
            }
            const bool passed = !ms.active() && !ms.failed();
            if (!passed) {
                std::printf("      file %d didn't pass (line %d)%s\n", f.id, ms.stepLine(),
                            ms.failed() ? (": " + ms.failReason()).c_str() : "");
                if (ms.active())
                    ms.abandon(sim, story);
            }
            passedAll = passedAll && passed;
            const int got = cash - before;
            const bool dead = story.get("caught.bail_skip.skip") == 2;
            paid = paid && (dead ? got >= f.deadFee - 50 && got <= f.deadFee : got >= f.fee - 50 && got <= f.fee);
            std::printf("      file %d (at %d, nerve %d, friends %d): %.0f s, +$%d%s\n", f.id, f.where, f.nerve, f.friends,
                        frames / 60.0, got, dead ? " (dead)" : "");
        }
        check(pinned, "a taken file starts its own run: the name, the place, the fee");
        check(passedAll, "every hunt from the board passed");
        check(paid, "Brandt paid each file's fee (less any fifty paid for a tip)");
        check(wheres.size() >= 2, "skips were found in different places", double(wheres.size()));
        check(!braces, "every {word} in the hunts was filled in");
        // Files come down at their deadline.
        board.refresh(ms, sim, 1);
        const int oldest = board.files().empty() ? 0 : board.files().front().id;
        board.refresh(ms, sim, 40);
        bool fresh = int(board.files().size()) == gigs::BountyBoard::kFiles;
        for (const gigs::SkipFile& f : board.files())
            fresh = fresh && f.id != oldest && f.postedDay == 40;
        check(fresh, "past their deadline, files come down and new ones go up");
    }

    // --- Hook & Crook Recovery's repo orders (gigs/Repo.h) ---
    if (!onlyJob || std::string(onlyJob) == "repo_board") {
        std::printf("The repo orders\n");
        Simulation sim(world);
        sim.godMode = true;
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        ms.seed(31);
        StoryState story;
        story.set("done.out", 1);
        int cash = 0;
        ms.giveCash = [&](int d) { cash += d; };
        gigs::RepoBoard board;
        board.seed(5);
        board.refresh(ms, sim);
        check(int(board.orders().size()) == gigs::RepoBoard::kOrders, "four repo orders on the clipboard",
              double(board.orders().size()));
        bool fair = true, civilian = true;
        for (const gigs::RepoOrder& o : board.orders()) {
            fair = fair && o.pay >= 150 && o.pay <= 400 && o.owed > 0 && !o.home.empty() && !o.work.empty();
            civilian = civilian && carCatalogue()[size_t(o.model)].livery == Livery::None;
            std::printf("      %s: %s, %d months behind with %s, pays $%d (temper %d, at %d)\n", o.owner.c_str(), o.car.c_str(),
                        o.monthsBehind, o.lender.c_str(), o.pay, o.temper, o.where);
        }
        check(fair, "each order pays $150-$400 and names the home, the work and what's owed");
        check(civilian, "the cars are everyday cars (no liveries)");
        bool passedAll = true, onDeck = true, delivered = true, braces = false;
        for (int run = 0; run < 4; ++run) {
            gigs::RepoOrder o;
            if (!board.take(0, o) || !ms.start(sim, story, o.run)) {
                passedAll = false;
                break;
            }
            const int before = cash;
            bool sawDeck = false;
            int frames = 0;
            for (; frames < 60 * 60 * 12 && ms.active() && !ms.failed(); ++frames) {
                MissionInput in;
                ms.autopilot(sim, in, run % 3 + 1);
                sim.update(SimInput{}, Simulation::kStep);
                ms.update(sim, story, in, Simulation::kStep);
                for (const SpokenLine& l : ms.takeLines())
                    braces = braces || l.text.find('{') != std::string::npos;
                braces = braces || ms.objective().find('{') != std::string::npos;
                if (const Car* c = sim.playerCar(); c && c->deckModel == o.model)
                    sawDeck = true;
                sim.takeMessages();
                sim.takeRadio();
            }
            const bool passed = !ms.active() && !ms.failed();
            if (!passed) {
                std::printf("      order %d didn't pass (line %d)\n", o.id, ms.stepLine());
                if (ms.active())
                    ms.abandon(sim, story);
            }
            const bool paidUp = story.get("choice.repo.peace") == 2 && cash - before == 125; // talked into paying
            passedAll = passedAll && passed;
            onDeck = onDeck && (sawDeck || paidUp);
            delivered = delivered && (cash - before == o.pay || paidUp);
            std::printf("      order %d (%s, temper %d): %.0f s, +$%d%s\n", o.id, o.car.c_str(), o.temper, frames / 60.0,
                        cash - before, sawDeck ? ", rode the deck" : "");
        }
        // By day, a calm owner who comes out can be talked into paying: half pay, no tow.
        {
            board.refresh(ms, sim);
            gigs::RepoOrder o;
            bool ok = board.take(0, o);
            o.run.flags["roll.repo.temper"] = 2; // comes out by day...
            story.set("gig.night", 0);
            story.set("repo.seen", 0); // (last order's)
            const int before = cash;
            ok = ok && ms.start(sim, story, o.run);
            for (int f = 0; ok && f < 60 * 60 * 6 && ms.active() && !ms.failed(); ++f) {
                MissionInput in;
                ms.autopilot(sim, in, 2); // talk it through
                if (story.get("repo.seen") == 1)
                    story.set("roll.repo.temper", 1); // ...and turns out to be reasonable
                sim.update(SimInput{}, Simulation::kStep);
                ms.update(sim, story, in, Simulation::kStep);
                ms.takeLines();
                sim.takeMessages();
                sim.takeRadio();
            }
            check(ok && !ms.active() && cash - before == 125, "an owner talked into paying: half pay, nothing towed",
                  cash - before);
        }
        check(passedAll, "every repo order passed");
        check(onDeck, "each car rode the rollback's deck to the yard (unless the owner paid up)");
        check(delivered, "Hook & Crook paid each order");
        check(!braces, "every {word} in the repo text was filled in");
    }

    // A delivery left too long goes cold.
    std::printf("A delivery that's too slow\n");
    {
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.godMode = true;
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        ms.seed(99);
        StoryState story;
        story.set("done.out", 1);
        ms.start(sim, story, "dash_food");
        int frames = 0;
        while (ms.active() && !ms.failed() && ms.timerLeft() < 0.0f && frames < 60 * 300) {
            MissionInput in;
            ms.autopilot(sim, in, 1);
            stepFrames(sim, ms, story, in, 1);
            ++frames;
        }
        const float total = ms.timerLeft();
        check(total > 20.0f && total < 400.0f, "the clock starts once the food's picked up (s)", total);
        stepFrames(sim, ms, story, {}, int((total + 2.0f) * 60.0f));
        check(ms.failed() && ms.failReason().find("cold") != std::string::npos, "it fails when the clock runs out");
        ms.abandon(sim, story);
    }

    // The phone offers gig jobs only once Teo's out.
    {
        MissionSystem ms(*world);
        ms.load(missionDir);
        StoryState story;
        check(ms.phoneJobs(story).empty(), "no gig jobs before the opening mission");
        story.set("done.out", 1);
        std::set<std::string> apps;
        for (int j : ms.phoneJobs(story))
            apps.insert(ms.missions()[size_t(j)].app);
        check(apps.size() == 3 && ms.phoneJobs(story).size() >= 10, "then DoorDosh, ParcelRun and RideLine, several jobs each",
              double(ms.phoneJobs(story).size()));
        const size_t byDay = ms.phoneJobs(story).size();
        story.set("gig.night", 1);
        check(ms.phoneJobs(story).size() > byDay, "more riders at night (last call, the cemetery gate...)",
              double(ms.phoneJobs(story).size()));
    }

    // --- Failing and retrying ---
    std::printf("Failing \"Out\" and retrying\n");
    {
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.godMode = true;
        sim.fight().ambient = false;
        MissionSystem ms(*world);
        ms.load(missionDir);
        StoryState story;
        story.set("before", 7);
        ms.start(sim, story, "out");
        // Play up to the escape checkpoint, then wreck the car.
        int frames = 0;
        while (ms.active() && !ms.failed() && frames < 60 * 600) {
            const Mission& m = *ms.current();
            const Step& s = m.steps[size_t(ms.step())];
            if (s.op == Op::LoseCops)
                break;
            play(sim, ms, story, 3, 1);
            ++frames;
        }
        const uint32_t getaway = ms.carId("getaway");
        Car* car = findCar(sim, getaway);
        check(car != nullptr, "got as far as the escape with the getaway car");
        if (car) {
            car->damage = 1.0f;
            stepFrames(sim, ms, story, {}, 3);
            check(ms.failed(), "a wrecked getaway car fails the mission");
            check(ms.failReason().find("wrecked") != std::string::npos, "and says why", 0);
            MissionInput retry;
            retry.retry = true;
            stepFrames(sim, ms, story, retry, 2);
            check(ms.active() && !ms.failed(), "Enter retries");
            Car* again = findCar(sim, ms.carId("getaway"));
            check(again && again != car && again->damage < 0.5f && sim.playerCar() == again,
                  "from the checkpoint: a fresh car, Teo at the wheel");
            check(ms.actorInCar("roz"), "with the crew aboard");
            check(story.get("choice.out.teller") == 3, "and the choice made before it", story.get("choice.out.teller"));
            // Give up: the story goes back to before the mission.
            ms.current();
            Car* again2 = findCar(sim, ms.carId("getaway"));
            if (again2)
                again2->damage = 1.0f;
            stepFrames(sim, ms, story, {}, 2);
            MissionInput giveUp;
            giveUp.giveUp = true;
            stepFrames(sim, ms, story, giveUp, 2);
            check(!ms.active(), "Backspace gives up");
            check(story.get("before") == 7 && !story.has("choice.out.teller") && !story.has("done.out"),
                  "giving up puts the story back how it was");
        }
    }

    // --- Saving and loading ---
    std::printf("Saving and loading\n");
    {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "redline-save-checks";
        fs::remove_all(dir);
#if defined(_WIN32)
        _putenv_s("REDLINE_SAVE_DIR", dir.string().c_str());
#else
        setenv("REDLINE_SAVE_DIR", dir.string().c_str(), 1);
#endif
        Simulation sim(world);
        sim.city().scheduledRuns = false; // (street vendors, buses, landscapers: not part of the story; they changed the drives)
        sim.fight().ambient = false;
        PlaceSystem places(*world);
        StoryState story;
        stepFrames(sim, *std::make_unique<MissionSystem>(*world), story, {}, 30);
        places.addCash(1234);
        const int cashBefore = places.cash();
        story.set("done.out", 1);
        story.set("loyalty.roz", 60);
        sim.combat().give(combat::WeaponId::Pistol, 40);
        const glm::vec3 where = sim.player().feet();
        SaveExtras extras;
        extras.timeOfDay = 2;
        extras.playSeconds = 4000.0f;
        extras.place = "Kowal Park";
        extras.progress = "Story: Out (Act 1)";
        check(writeSave(slotPath(2), sim, places, story, extras), "wrote slot 2", 0);
        const SlotSummary sum = readSummary(2);
        check(sum.exists && sum.place == "Kowal Park" && sum.cash == cashBefore, "the load screen can read its header", sum.cash);
        check(newestSlot() == 2, "it's the newest save", newestSlot());
        check(playTimeText(4000.0f) == "1 h 6 min", "play time reads well");

        // Change everything, then load.
        places.spend(1000);
        story.set("done.out", 0);
        story.set("junk", 3);
        sim.combat().take(combat::WeaponId::Pistol);
        sim.dropPlayerAt(where.x + 200.0f, where.z + 200.0f, 0.0f);
        SaveExtras back;
        check(readSave(slotPath(2), sim, places, story, back), "read slot 2 back");
        check(places.cash() == cashBefore, "money back", places.cash());
        check(story.get("done.out") == 1 && story.get("loyalty.roz") == 60 && !story.has("junk"), "story flags back exactly");
        check(sim.combat().owned(combat::WeaponId::Pistol), "the pistol back");
        const float off = glm::length(glm::vec2(sim.player().feet().x - where.x, sim.player().feet().z - where.z));
        check(off < 3.0f, "Teo back where he saved (m off)", off);
        check(back.timeOfDay == 2 && back.playSeconds > 3999.0f, "time of day and play time back", back.timeOfDay);
        check(!readSave(slotPath(4), sim, places, story, back), "an empty slot doesn't load");
        check(places.cash() == cashBefore, "and changes nothing", places.cash());
        fs::remove_all(dir);
    }

    if (g_failures)
        std::printf("\n%d check(s) FAILED\n", g_failures);
    else
        std::printf("\nAll mission checks passed\n");
    return g_failures ? 1 : 0;
}
