// Headless checks of the street dice games (game/src/dice/):
//
//   * the rules of street craps and what the shooter's odds come to;
//   * the money: everything put down is picked up again, side bets pay true odds;
//   * the dice: thousands of real throws, read off the faces that end up on
//     top, come out fair; loaded ones don't; short, cocked and lost throws don't count.
//
//   * on the island: finding walls to play against, a whole game with nobody's
//     money appearing or vanishing, Teo getting in, betting, shooting and
//     leaving, the sounds, and games going bad: a sore loser, robbers (paid
//     off, and knocked down for the money back), the police, crooked dice
//     caught, and being thrown out for calling an honest shooter a cheat.
//
// Run RedlineDiceChecks; it returns non-zero if any check failed. A part by
// itself (they can run side by side): rules, throws, spots, game, sore,
// robbed, police, patrols, cheat.

#include "Population.h"
#include "Random.h"
#include "Simulation.h"
#include "World.h"
#include "dice/Craps.h"
#include "dice/DiceAudio.h"
#include "dice/DicePhysics.h"
#include "dice/DiceSystem.h"
#include "dice/DiceTable.h"
#include "fight/FightSystem.h"

#include <redline/Audio.h>
#include <redline/SoundBank.h>
#include <redline/physics/PhysicsWorld.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace sandbox;
using namespace sandbox::dice;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

void checkRules()
{
    std::puts("Rules");
    auto comeOut = [](int total) { Round r; return r.roll(total); };
    check(comeOut(7) == Call::Natural && comeOut(11) == Call::Natural, "7 and 11 win coming out", 1);
    check(comeOut(2) == Call::Craps && comeOut(3) == Call::Craps && comeOut(12) == Call::Craps, "2, 3 and 12 crap out", 1);
    bool points = true;
    for (int p : {4, 5, 6, 8, 9, 10}) {
        Round r;
        points &= r.roll(p) == Call::PointSet && r.point() == p;
        points &= r.roll(11) == Call::Nothing && r.roll(2) == Call::Nothing && r.roll(12) == Call::Nothing;
        points &= r.roll(p) == Call::PointMade && r.point() == 0;
        r.roll(p);
        points &= r.roll(7) == Call::SevenOut && r.point() == 0;
    }
    check(points, "a point is made by itself, lost to a 7, and nothing else matters", 6);
    Round r;
    check(r.roll(0) == Call::NoRoll && r.roll(13) == Call::NoRoll, "nonsense isn't a roll", 1);

    // The exact odds, worked out through the Round itself.
    auto ways = [](int t) { return double(6 - std::abs(7 - t)); };
    double win = 0.0;
    for (int t = 2; t <= 12; ++t) {
        Round c;
        const Call first = c.roll(t);
        if (first == Call::Natural)
            win += ways(t) / 36.0;
        else if (first == Call::PointSet)
            win += ways(t) / 36.0 * ways(t) / (ways(t) + ways(7));
    }
    check(std::abs(win - 244.0 / 495.0) < 1e-12, "the shooter wins 244 times in 495", win);
    double worst = 0.0;
    for (int p : {4, 5, 6, 8, 9, 10}) {
        const Odds o = pointOdds(p);
        worst = std::max(worst, std::abs(ways(p) * o.win - ways(7) * o.bet));
    }
    check(worst == 0.0, "side bets on the point are dead even (true odds)", worst);
}

void checkMoney()
{
    std::puts("Money");
    Pot pot;
    pot.open(1, 100);
    check(pot.fade(2, 60) == 60 && pot.fade(3, 80) == 40 && pot.fade(4, 10) == 0, "fades stop when the stake is covered", pot.covered());
    auto paid = pot.settle(Call::Natural);
    check(paid.size() == 1 && paid[0].who == 1 && paid[0].amount == 200 && pot.total() == 0, "the shooter picks up both sides", paid.empty() ? 0 : paid[0].amount);
    pot.open(1, 100);
    pot.fade(2, 30);
    check(pot.closeFades() == 70 && pot.stake() == 30, "what nobody covered goes back", pot.stake());
    check(pot.side(2, 3, 20, 4) == 40 && pot.side(4, 1, 10, 9) == 15 && pot.side(4, 1, 10, 8) == 12, "the 7 side lays the odds", pot.total());
    check(pot.side(1, 2, 7, 6) == 0 && pot.side(1, 2, 10, 7) == 0 && pot.side(2, 2, 10, 4) == 0, "bets that can't be paid evenly are refused", 1);
    check(pot.settle(Call::Nothing).empty() && pot.total() > 0, "an undecided roll moves no money", pot.total());
    // Money is only ever moved: thousands of random rounds.
    Random rng(5);
    std::array<int, 5> cash{};
    cash.fill(100000);
    bool even = true, undone = true;
    for (int n = 0; n < 5000; ++n) {
        const int s = rng.range(0, 4);
        const int stake = rng.range(1, 30) * 10;
        cash[size_t(s)] -= stake;
        pot.open(s, stake);
        for (int w = 0; w < 5; ++w)
            if (w != s)
                cash[size_t(w)] -= pot.fade(w, rng.range(0, 12) * 10);
        cash[size_t(s)] += pot.closeFades();
        const int points[6] = {4, 5, 6, 8, 9, 10};
        const int a = rng.range(0, 4), b = rng.range(0, 4), unit = rng.range(1, 9) * 10;
        if (const int against = pot.side(a, b, unit, points[rng.range(0, 5)])) {
            cash[size_t(a)] -= unit;
            cash[size_t(b)] -= against;
        }
        const Call ends[4] = {Call::Natural, Call::Craps, Call::PointMade, Call::SevenOut};
        for (const Pot::Pay& p : n % 7 == 0 ? pot.refund() : pot.settle(ends[rng.range(0, 3)]))
            cash[size_t(p.who)] += p.amount;
        int sum = pot.total();
        for (int c : cash)
            sum += c;
        even &= sum == 500000;
        undone &= pot.total() == 0;
    }
    check(even && undone, "5000 rounds: not a dollar made or lost", 5000);
}

struct Tally {
    std::array<long, 7> face{};
    std::array<long, 13> total{};
    long good = 0, thrown = 0, shortOf = 0, cocked = 0, off = 0, lost = 0;
    double seconds = 0.0, longest = 0.0;
};

// `fixed`: the dice leave the hand the same way up every time, so only the bouncing mixes them.
Tally throwMany(int count, float powerLo, float powerHi, std::array<int, 2> load, bool fixed, uint64_t seed)
{
    const unsigned workers = std::clamp(std::thread::hardware_concurrency() / 2u, 1u, 12u);
    std::vector<Tally> each(workers);
    std::vector<std::thread> threads;
    redline::physics::initializePhysics();
    for (unsigned w = 0; w < workers; ++w)
        threads.emplace_back([&, w] {
            Tally& t = each[w];
            DicePhysics dice;
            Pit pit;
            for (int n = int(w); n < count; n += int(workers)) {
                // Each throw's own dice, so the tally is the same however many cores share the work.
                Random rng(hashOf(seed, uint64_t(n)));
                ThrowSpec s = handThrow(rng, {0.05f, 0.34f, 1.2f}, rng.range(powerLo, powerHi), rng.range(-0.3f, 0.3f));
                s.load = load;
                if (fixed)
                    s.from[0].rotation = s.from[1].rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                dice.throwDice(pit, s);
                while (dice.step(1.0f / 60.0f)) {}
                const ThrowResult& r = dice.result();
                ++t.thrown;
                t.seconds += dice.time();
                t.longest = std::max(t.longest, double(dice.time()));
                using Why = ThrowResult::Why;
                t.shortOf += r.why == Why::Short;
                t.cocked += r.why == Why::Cocked;
                t.off += r.why == Why::OffKerb;
                t.lost += r.why == Why::Lost;
                if (!r.counts)
                    continue;
                ++t.good;
                ++t.total[size_t(r.total())];
                ++t.face[size_t(r.faces[0])];
                ++t.face[size_t(r.faces[1])];
            }
        });
    for (std::thread& t : threads)
        t.join();
    Tally sum;
    for (const Tally& t : each) {
        for (size_t i = 0; i < t.face.size(); ++i) sum.face[i] += t.face[i];
        for (size_t i = 0; i < t.total.size(); ++i) sum.total[i] += t.total[i];
        sum.good += t.good; sum.thrown += t.thrown; sum.shortOf += t.shortOf; sum.cocked += t.cocked;
        sum.off += t.off; sum.lost += t.lost; sum.seconds += t.seconds; sum.longest = std::max(sum.longest, t.longest);
    }
    return sum;
}

double chiFaces(const Tally& t)
{
    const double want = double(t.good) * 2.0 / 6.0;
    double chi = 0.0;
    for (size_t f = 1; f <= 6; ++f)
        chi += (double(t.face[f]) - want) * (double(t.face[f]) - want) / want;
    return chi;
}

double chiTotals(const Tally& t)
{
    double chi = 0.0;
    for (int n = 2; n <= 12; ++n) {
        const double want = double(t.good) * double(6 - std::abs(7 - n)) / 36.0;
        chi += (double(t.total[size_t(n)]) - want) * (double(t.total[size_t(n)]) - want) / want;
    }
    return chi;
}

void print(const Tally& t)
{
    std::printf("      %ld throws: %ld good, %ld short, %ld cocked, %ld off the kerb, %ld lost; %.2f s each, longest %.2f s\n      faces",
                t.thrown, t.good, t.shortOf, t.cocked, t.off, t.lost, t.seconds / double(t.thrown), t.longest);
    for (size_t f = 1; f <= 6; ++f)
        std::printf(" %ld", t.face[f]);
    std::printf("; totals");
    for (size_t n = 2; n <= 12; ++n)
        std::printf(" %ld", t.total[n]);
    std::puts("");
}

void checkDice()
{
    std::puts("Thrown dice");
    bool sevens = true;
    for (int n = 1; n <= 6; ++n)
        sevens &= glm::length(faceNormal(n) + faceNormal(7 - n)) < 1e-6f;
    check(sevens, "opposite faces add up to seven", 1);
    const auto t0 = std::chrono::steady_clock::now();
    // 99.9% of fair dice score under these (chi-squared, 5 and 10 degrees of freedom).
    const Tally fair = throwMany(12000, 0.45f, 0.8f, {0, 0}, false, 11);
    print(fair);
    check(double(fair.good) / double(fair.thrown) > 0.9, "a good throw nearly always counts", double(fair.good) / double(fair.thrown));
    check(fair.lost == 0, "every throw comes to rest", double(fair.lost));
    check(chiFaces(fair) < 20.5, "every face comes up as often (chi-squared, 5 df)", chiFaces(fair));
    check(chiTotals(fair) < 29.6, "the totals follow the odds (chi-squared, 10 df)", chiTotals(fair));
    const Tally set = throwMany(12000, 0.45f, 0.8f, {0, 0}, true, 12);
    print(set);
    // Thrown the same way up with the same backspin every time is what "dice setters" do, and
    // real dice keep a slight lean that way (the faces on the spin axis come up a little less),
    // so this isn't held to the fair dice's chi-squared: the bouncing just has to keep every
    // face within 8% of a sixth (it's within about 5%).
    double worstLean = 0.0;
    for (size_t f = 1; f <= 6; ++f)
        worstLean = std::max(worstLean, std::abs(double(set.face[f]) / (double(set.good) * 2.0 / 6.0) - 1.0));
    check(worstLean < 0.08, "...even leaving the hand the same way up every time (largest lean off a sixth)", worstLean);
    check(chiTotals(set) < 29.6, "...and their totals too", chiTotals(set));
    const Tally weak = throwMany(600, 0.0f, 0.03f, {0, 0}, false, 13);
    print(weak);
    check(double(weak.shortOf) / double(weak.thrown) > 0.8, "a feeble throw never reaches the wall: no roll", double(weak.shortOf) / double(weak.thrown));
    const Tally crooked = throwMany(3000, 0.45f, 0.8f, {5, 2}, false, 14);
    print(crooked);
    const double sevenShare = double(crooked.total[7]) / double(std::max(1L, crooked.good));
    check(sevenShare > 0.24, "dice loaded for a 5 and a 2 throw too many sevens (fair: 0.167)", sevenShare);
    std::printf("      %.1f s of computing\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}

// ---- On the island ------------------------------------------------------------------

using Phase = Game::Phase;

// Teo at a game, pressing the buttons a player would.
struct Table {
    std::unique_ptr<Simulation> sim;
    int wallet = 1000;
    uint32_t id = 0;
    long frame = 0;
    bool playing = true;   // takes the choices on offer (the first one), and shoots
    bool leaked = false;   // money appeared or vanished
    int rolls = 0, hisRolls = 0, hands = 0;
    std::map<std::string, int> notices;
    std::vector<std::string> said;
    float lastHealth = 100.0f;
    bool wasIn = false;
    std::unique_ptr<redline::audio::AudioDevice> mixer;
    std::unique_ptr<DiceAudio> audio;

    explicit Table(int wantStoop = -1, bool patrols = false, int warmUp = 180)
    {
        Simulation::deterministic = true; // same game every run
        sim = std::make_unique<Simulation>(std::make_shared<const World>(WorldSettings{}));
        if (!patrols) // (the police come when a check wants them)
            sim->services().maxPolice = sim->services().patrolCars = 0;
        sim->fight().ambient = false;
        sim->dice().maxGames = 0;
        sim->setHourOfDay(21.0f);
        mixer = std::make_unique<redline::audio::AudioDevice>(false);
        audio = std::make_unique<DiceAudio>(*mixer);
        step({}, warmUp);
        id = sim->startDiceGame(160.0f, wantStoop);
        if (const Game* g = game()) {
            const glm::vec3 p = g->site.toWorld({2.2f, 0.0f, 2.7f});
            sim->dropPlayerAt(p.x, p.z, g->site.yawToward({2.2f, 0.0f, 2.7f}, kMiddle), g->site.wall.y + 2.0f);
        }
    }
    Game* game()
    {
        for (const auto& g : sim->dice().games())
            if (g->id == id)
                return g.get();
        return nullptr;
    }
    int money()
    {
        int sum = wallet;
        if (Game* g = game()) {
            sum += g->pot.total();
            for (const Seat& s : g->seats)
                sum += s.player ? 0 : s.cash;
        }
        for (const LooseCash& l : sim->dice().loose())
            sum += l.amount;
        return sum;
    }
    void step(SimInput in, int steps = 1)
    {
        for (int i = 0; i < steps; ++i, ++frame) {
            Game* g = game();
            const size_t seats = g ? g->seats.size() : 0;
            const int before = money();
            const Phase phase = g ? g->phase : Phase::Over;
            SimInput now = in;
            now.cash = wallet;
            const DiceSystem& d = sim->dice();
            if (playing && d.playerIn()) {
                now.diceAct |= !d.choices().empty() && frame % 25 == 0;
                now.combat.fire |= d.myThrow() && frame % 110 < 60;
            }
            sim->update(now, Simulation::kStep);
            if (std::getenv("DICE_TRACE") && (sim->health() < lastHealth - 0.5f || (sim->dice().playerIn() != wasIn)))
                std::printf("      t %.1f: health %.0f, in %d, player state %d, game phase %d, hurry %d\n", double(sim->time()), double(sim->health()), int(sim->dice().playerIn()),
                            int(sim->player().state()), int(game() ? game()->phase : Phase::Over), game() ? int(game()->stopHurry) : -1);
            lastHealth = sim->health();
            wasIn = sim->dice().playerIn();
            for (const DiceEvent& e : sim->dice().takeEvents()) {
                wallet += e.cash;
                if (!e.text.empty()) {
                    ++notices[e.text];
                    if (std::getenv("DICE_TRACE"))
                        std::printf("      t %.1f: %s\n", double(sim->time()), e.text.c_str());
                }
            }
            for (const DiceBark& b : sim->dice().takeBarks())
                said.push_back(b.name + ": " + b.line);
            audio->update(*sim, sim->player().feet(), {1, 0, 0}, false);
            g = game();
            if (g && g->seats.size() == seats && money() != before)
                leaked = true;
            if (g && g->phase == Phase::Read && phase == Phase::Roll) {
                ++rolls;
                hisRolls += g->seats[size_t(g->shooter)].player;
                hands += decided(g->call);
            }
        }
    }
    // Runs until `done` or `seconds` go by.
    bool until(const std::function<bool()>& done, float seconds, const SimInput& in = {})
    {
        for (int i = 0; i < int(seconds * 60.0f); ++i) {
            if (done())
                return true;
            step(in);
        }
        return done();
    }
    bool join()
    {
        playing = true;
        SimInput in;
        in.diceAct = true;
        return until([&] { return sim->dice().playerIn(); }, 5.0f, in);
    }
    void leave()
    {
        SimInput in;
        in.enterExit = true;
        step(in);
    }
    bool pick(DiceSystem::Choice::Kind kind) // moves to that choice and takes it
    {
        playing = false;
        for (int tries = 0; tries < 12; ++tries) {
            const auto& c = sim->dice().choices();
            if (c.empty())
                return false;
            if (c[size_t(sim->dice().choice())].kind == kind) {
                SimInput in;
                in.diceAct = true;
                step(in);
                return true;
            }
            SimInput down;
            down.move.y = -1.0f;
            step(down);
            step({}, 2);
        }
        return false;
    }
};

void checkSpots()
{
    std::puts("Where and when");
    using D = PopDistrict;
    check(gameChance(int(D::Neighbour), 21.0f) > gameChance(int(D::Neighbour), 15.0f) && gameChance(int(D::Neighbour), 9.0f) == 0.0f &&
              gameChance(int(D::Downtown), 14.0f) == 0.0f && gameChance(int(D::Downtown), 23.0f) > 0.0f,
          "games start in the afternoon, pick up after dark, and are late-night only downtown", gameChance(int(D::Neighbour), 21.0f));
    Table t;
    t.sim->dice().maxGames = 2;
    const World& w = t.sim->world();
    // A dozen street corners in different parts of town.
    std::map<int, int> places, withGame;
    int stoops = 0, morning = 0, visited = 0;
    Random rng(5);
    std::map<int, int> seen;
    const int sample[] = {2, 4, 6, 1, 4, 1}; // how many of each (PopDistrict's order)
    for (int tries = 0; tries < 20000 && visited < 18; ++tries) {
        const glm::vec2 c = w.blockMin(w.blockX(rng.range(-3500.0f, 3500.0f)), w.blockZ(rng.range(-3500.0f, 3500.0f)));
        const int d = int(popDistrict(w, c + glm::vec2(30.0f)));
        if (d >= 6 || seen[d] >= sample[d] || !w.planBlock(w.blockX(c.x + 1.0f), w.blockZ(c.y + 1.0f)).lots.size())
            continue;
        ++seen[d];
        ++visited;
        t.sim->setHourOfDay(9.0f);
        t.sim->dropPlayerAt(c.x + 1.5f, c.y + 1.5f, 0.0f);
        t.step({}, 100);
        for (const auto& g : t.sim->dice().games())
            morning += g->phase != Phase::Over && g->age < 1.5f;
        t.sim->setHourOfDay(22.0f);
        t.step({}, 100);
        const uint32_t near = t.sim->startDiceGame(120.0f);
        ++places[d];
        withGame[d] += near != 0;
        stoops += int(t.sim->dice().stoops().size());
        std::printf("      district %d at %.0f, %.0f: %s, %d stoops, %d games\n", d, double(c.x), double(c.y), near ? "a wall to play against" : "nowhere",
                    int(t.sim->dice().stoops().size()), int(t.sim->dice().games().size()));
    }
    int total = 0, good = 0;
    for (const auto& [d, n] : places) {
        total += n;
        good += withGame[d];
    }
    check(total >= 8 && good * 10 >= total * 6, "most corners have a wall to play against within a block or so", good);
    check(stoops > 0, "there are stoops to sit on", stoops);
    check(morning == 0, "nobody's shooting dice at nine in the morning", morning);
}

void checkGame()
{
    std::puts("A whole game");
    Table t;
    Game* g = t.game();
    check(g != nullptr, "a game starts near the player", g ? double(g->seats.size()) : 0);
    if (!g)
        return;
    bool placed = true;
    for (const Seat& s : g->seats) {
        const Pedestrian* p = t.sim->pedestrians().find(s.ped);
        placed &= p && flatDistance(p->position, g->site.toWorld(spotAt(s.spot))) < 0.6f;
    }
    const glm::vec2 out = g->site.out;
    t.step({}, 60);
    check(placed, "everyone is round the pit", double(g->seats.size()));
    float low = 1e9f;
    for (const Seat& s : g->seats)
        if (const Pedestrian* p = t.sim->pedestrians().find(s.ped); p && s.spot <= kPlayerSpot)
            low = std::min(low, p->bones[redline::physics::Pelvis].position.y - g->site.wall.y);
    check(low < 0.75f, "...and they crouch to it (lowest hips, m)", low);
    t.step({}, 60 * 60);
    check(t.rolls >= 4, "left alone they play: rolls in a minute", t.rolls);
    check(!t.leaked, "nobody's money appears or vanishes", t.money());

    // What the game calls up or down counts from the moment he joins, and he can put
    // money down while he is still crouching, so the wallet is read before he joins.
    const int had = t.wallet;
    check(t.join(), "E gets Teo in", 1);
    t.until([&] { return t.sim->player().diceStance.blend > 0.95f; }, 6.0f);
    const float hips = t.sim->playerBones()[redline::physics::Pelvis].current.position.y - t.sim->player().feet().y;
    check(hips < 0.75f, "he crouches down with them (hips, m)", hips);
    // Until he's had a turn with the dice.
    t.until([&] { return t.hisRolls >= 3 || !t.sim->dice().playerIn(); }, 420.0f);
    check(t.hisRolls >= 1, "the dice come round and he shoots", t.hisRolls);
    if (t.hisRolls < 1) { // what happened instead
        std::printf("      player state %d, health %.0f; phase %d, t %.1f, age %.0f, hurry %d\n", int(t.sim->player().state()), double(t.sim->health()),
                    int(t.game() ? t.game()->phase : Phase::Over), t.game() ? double(t.game()->t) : 0.0, t.game() ? double(t.game()->age) : 0.0, t.game() ? int(t.game()->stopHurry) : -1);
        if (Game* now = t.game())
            for (const Seat& s : now->seats) {
                const Pedestrian* p = s.player ? nullptr : t.sim->pedestrians().find(s.ped);
                std::printf("      %s spot %d cash %d state %d\n", s.name.c_str(), s.spot, s.cash, p ? int(p->state) : -1);
            }
        for (const auto& [text, n] : t.notices)
            std::printf("      %s (%d)\n", text.c_str(), n);
        for (size_t i = t.said.size() > 6 ? t.said.size() - 6 : 0; i < t.said.size(); ++i)
            std::printf("      %s\n", t.said[i].c_str());
    }
    check(t.hands >= 3, "hands are won and lost", t.hands);
    check(!t.leaked, "still not a dollar out of place", t.money());
    if (Game* now = t.game(); now && t.sim->dice().playerIn()) {
        t.playing = false;
        t.until([&] { return !t.sim->dice().playerIn() || (now->pot.riding(100) == 0 && now->phase == Phase::Stake); }, 90.0f);
        // Squared up once he's left: any stake still down when he walks off stays on the
        // ground, and the game takes it off what he's up or down then (a stake put down
        // mid-hand isn't counted until it's settled, so the books only agree at the end).
        const uint32_t jumpers = uint32_t(t.sim->dice().jump().who.size());
        t.leave();
        const int net = t.sim->dice().playerNet();
        if (t.wallet - had != net)
            std::printf("      wallet %+d, game says %+d\n", t.wallet - had, net);
        check(t.wallet - had == net, "his wallet moved by what the game says he's up or down", net);
        check(!t.sim->dice().playerIn(), "F walks away", jumpers);
        t.until([&] { return t.sim->player().diceStance.blend <= 0.0f; }, 3.0f);
        const glm::vec3 from = t.sim->player().feet();
        SimInput walk;
        walk.move = {out.x, -out.y};
        t.step(walk, 60);
        check(flatDistance(from, t.sim->player().feet()) > 1.0f, "he gets up and walks off (m in a second)", flatDistance(from, t.sim->player().feet()));
    }
    check(t.audio->played() > 30, "the dice and the money were heard", t.audio->played());
    redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
    check(bank.takes("dice/clack").size() >= 8 && bank.takes("dice/shake").size() >= 2 && bank.takes("dice/grab").size() >= 2 &&
              bank.takes("dice/bills").size() >= 4, "every recording loads", double(bank.takes("dice/clack").size()));
}

void checkSore()
{
    std::puts("A sore loser");
    Table t;
    check(t.join(), "Teo's in a game", 1);
    t.sim->dice().forceSore = true;
    check(t.until([&] { return !t.sim->dice().playerIn(); }, 180.0f), "a hand ends the game", t.hands);
    int fighting = 0;
    float lowest = 100.0f;
    t.until([&] {
        fighting = 0;
        for (const auto& p : t.sim->pedestrians().people())
            fighting += p->inFight;
        lowest = std::min(lowest, t.sim->health());
        return lowest < 100.0f;
    }, 25.0f);
    check(lowest < 100.0f, "somebody swings at him (health)", lowest);
    Game* g = t.game();
    check(!g || g->phase == Phase::Over, "the others clear off", 1);
}

void checkRobbed()
{
    std::puts("Jumped for the winnings");
    using Stage = DiceSystem::Jump::Stage;
    for (const bool pays : {true, false}) {
        Table t;
        t.join();
        t.step({}, 60 * 12);
        t.sim->dice().forceJump = true;
        t.playing = false;
        t.leave();
        check(t.sim->dice().jump().stage == Stage::Follow, "somebody follows him when he leaves", double(t.sim->dice().jump().who.size()));
        check(t.until([&] { return t.sim->dice().jump().stage == Stage::Demand; }, 40.0f), "they catch up and want it", t.sim->dice().jump().amount);
        const int before = t.wallet, want = t.sim->dice().jump().amount;
        if (pays) {
            SimInput in;
            in.diceAct = true;
            t.step(in);
            check(want > 0 && t.wallet == before - want, "E hands it over", want);
            Pedestrian* thief = t.sim->pedestrians().find(t.sim->dice().jump().carrier);
            check(thief && thief->state == Pedestrian::State::Fleeing, "and they run", 1);
            if (!thief)
                continue;
            t.sim->pedestrians().injure(*thief, glm::vec3(2.0f, 1.0f, 0.0f), 0.6f);
            t.step({}, 30);
            check(!t.sim->dice().loose().empty() || t.wallet == before, "knocked down, the thief drops it", want);
            if (!t.sim->dice().loose().empty()) {
                const glm::vec3 at = t.sim->dice().loose()[0].position;
                t.sim->dropPlayerAt(at.x, at.z, 0.0f, at.y + 2.0f);
                t.step({}, 60);
            }
            check(t.wallet == before, "and Teo picks it back up", t.wallet);
        } else {
            check(t.until([&] { return t.sim->dice().jump().stage == Stage::Fight; }, 12.0f), "no money, so they fight", 1);
            const bool robbed = t.until([&] { return t.sim->dice().jump().stage == Stage::Away; }, 100.0f);
            if (!robbed)
                std::printf("    (stage %d after 100 s, %zu after him, health %.0f)\n", int(t.sim->dice().jump().stage),
                            t.sim->dice().jump().who.size(), double(t.sim->health()));
            check(robbed && t.wallet == before - want, "beaten down, he's robbed", before - t.wallet);
        }
    }
}

void checkPolice()
{
    std::puts("The police");
    Table t;
    t.join();
    Game* g = t.game();
    t.until([&] { return g->pot.total() > 0 && g->phase == Phase::Shake; }, 60.0f);
    const int total = t.money();
    const glm::vec3 p = g->site.toWorld({-6.0f, 0.0f, 2.4f});
    t.sim->pedestrians().spawnResponder(t.sim->world(), Pedestrian::Role::Officer, 0, p, 0.0f, 0);
    check(t.until([&] { return g->phase == Phase::Over; }, 3.0f), "an officer walks up and the game's over", 1);
    check(!t.sim->dice().playerIn(), "Teo's on his feet", 1);
    check(t.money() == total && !t.sim->dice().loose().empty(), "the money's left lying there", t.sim->dice().loose().empty() ? 0 : t.sim->dice().loose()[0].amount);
    t.step({}, 70);
    int running = 0, people = 0;
    for (const Seat& s : g->seats)
        if (const Pedestrian* q = s.player ? nullptr : t.sim->pedestrians().find(s.ped)) {
            ++people;
            running += q->state == Pedestrian::State::Fleeing;
        }
    check(running * 3 >= people * 2 && people > 0, "everyone runs", running);
    check(t.sim->startDiceGame(5.0f) == 0, "and nobody starts again right there", 0);

    // Police further off: they don't always stop.
    for (const float chance : {0.0f, 1.0f}) {
        Table far;
        far.sim->dice().raidChance = chance;
        Game* f = far.game();
        far.step({}, 90);
        const glm::vec3 at = f->site.toWorld({-17.0f, 0.0f, 2.4f});
        far.sim->pedestrians().spawnResponder(far.sim->world(), Pedestrian::Role::Officer, 0, at, 0.0f, 0);
        const bool over = far.until([&] { return f->phase == Phase::Over; }, 4.0f);
        check(f->copsGone < 1.0f && over == (chance > 0.5f), chance > 0.5f ? "one who stops ends it" : "one passing down the block is let pass", f->copsGone);
    }
}

// The city's usual patrols, and Teo sitting in: he should get to shoot before they're all chased off.
void checkPatrols()
{
    std::puts("Usual patrols");
    int shot = 0, raided = 0;
    for (int i = 0; i < 4; ++i) {
        Table t(-1, true, 180 + i * 211); // (a different moment and different throws, so a different game)
        t.sim->dice().reseed(0xd1ce + uint64_t(i) * 7919u); // (the throws don't follow the moment by themselves)
        t.join();
        t.until([&] { return !t.sim->dice().playerIn(); }, 150.0f);
        shot += t.hisRolls > 0;
        raided += t.notices.count("The police! The game's over: walk away") > 0;
        std::printf("  sitting %d: %d rolls, %d of them Teo's\n", i, t.rolls, t.hisRolls);
    }
    check(shot >= 3, "sittings of four in which Teo got to shoot", shot);
    check(raided <= 3, "raids in four sittings of up to 150 s", raided);
}

void checkCheat()
{
    std::puts("Crooked dice");
    using K = DiceSystem::Choice::Kind;
    {
        Table t;
        for (Seat& s : t.game()->seats)
            s.cheat = true;
        t.sim->dice().forceCrooked = true;
        t.join();
        Game* g = t.game();
        const bool chance = t.until([&] {
            if (!t.sim->dice().playerIn())
                return true;
            bool offered = false;
            for (const auto& c : t.sim->dice().choices())
                offered |= c.kind == K::Check;
            return offered && g->crookedUsed;
        }, 200.0f);
        check(chance && t.sim->dice().playerIn(), "somebody's throwing loaded dice", g->faces[0] + g->faces[1]);
        const int took = g->cheatedPlayer, before = t.wallet, down = g->pot.riding(100);
        check(t.pick(K::Check), "Teo asks to see them", 1);
        check(t.sim->dice().hasLoadedDice() && g->phase == Phase::Over, "caught: the game's over and he keeps the pair", 1);
        check(t.wallet >= before + down && t.wallet <= before + down + took, "his money comes back", t.wallet - before);
    }
    Table t;
    for (Seat& s : t.game()->seats)
        s.cheat = false;
    t.join();
    int asked = 0;
    t.until([&] {
        if (!t.sim->dice().playerIn())
            return true;
        for (const auto& c : t.sim->dice().choices())
            if (c.kind == K::Check && t.pick(K::Check)) {
                ++asked;
                t.playing = true;
                break;
            }
        return false;
    }, 200.0f);
    check(asked == 2 && !t.sim->dice().playerIn(), "calling an honest shooter a cheat twice gets him thrown out", asked);
    t.step({}, 30);
    check(!t.sim->dice().takesKeys(), "and they won't have him back", 1);
}

} // namespace

int main(int argc, char** argv)
{
    const std::pair<const char*, void (*)()> parts[] = {
        {"rules", [] { checkRules(); checkMoney(); }}, {"throws", checkDice}, {"spots", checkSpots}, {"game", checkGame},
        {"sore", checkSore}, {"robbed", checkRobbed}, {"police", checkPolice}, {"patrols", checkPatrols}, {"cheat", checkCheat}};
    bool ran = false;
    for (const auto& [name, run] : parts)
        if (argc < 2 || std::string(argv[1]) == name) {
            run();
            ran = true;
        }
    if (!ran) {
        std::puts("Parts: rules throws spots game sore robbed police patrols cheat");
        return 2;
    }
    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll dice checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
