#include "dice/DiceSystem.h"

#include "Population.h"
#include "Traffic.h"
#include "World.h"
#include "combat/Weapons.h"
#include "dice/DiceTable.h"
#include "fight/FightSystem.h"
#include "services/Services.h"

#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

// The game itself: opening one, the hands, where everyone is. Teo's side of it
// is DicePlayer.cpp, what goes wrong DiceTrouble.cpp, the places DiceSites.cpp.

namespace sandbox::dice {

using S = Pedestrian::State;
using Phase = Game::Phase;
using Mode = DiceStance::Mode;

namespace {

const char* const kNames[] = {"Nickels", "Moose", "Deuce", "Lucky", "Pockets", "Church", "Two-Tone", "Mouse", "Bishop", "Peaches",
                              "Slim", "Half-Pint", "Cadillac", "Smokey", "Biscuit", "Dutch", "Radio", "Sunday", "Tip", "Gravy"};
const char* const kCome[] = {"Come out, baby!", "New money, who's got me?", "Money on the curb!", "Baby needs a furnace!", "Let's get this rent!"};
const char* const kFade[] = {"You're faded.", "I got that.", "Bet. Shoot.", "I'll take some of that.", "Covered."};
const char* const kShaking[] = {"Talk to me, talk to me...", "Come on, dice!", "Be nice to me now.", "Hit that wall!", "One time!"};
const char* const kWon[] = {"Pay the curb!", "Run me my money!", "That's dinner!", "Too easy!", "Read 'em and weep!"};
const char* const kLost[] = {"Aw, come ON!", "That's my bus fare!", "Man, these dice hate me.", "I had that!", "There goes the light bill."};
const char* const kTapped[] = {"That's me. I'm tapped.", "I'm out. Got nothing left.", "Can't win for losing. Later."};

} // namespace

const Seat* Game::byId(int who) const
{
    for (const Seat& s : seats)
        if (s.id == who)
            return &s;
    return nullptr;
}

DiceSystem::DiceSystem() = default;
DiceSystem::~DiceSystem() = default;

Game* DiceSystem::game(uint32_t id)
{
    for (auto& g : m_games)
        if (id && g->id == id)
            return g.get();
    return nullptr;
}

void DiceSystem::clear(PedestrianSystem* peds, redline::physics::PhysicsWorld* physics)
{
    if (peds)
        for (auto& g : m_games)
            for (Seat& s : g->seats)
                if (Pedestrian* p = s.player ? nullptr : peds->find(s.ped); p && p->state == S::Responding)
                    peds->remove(p->id);
    m_games.clear();
    if (physics)
        for (auto& [key, ids] : m_stoopBodies)
            for (const JPH::BodyID& id : ids)
                physics->removeAndDestroy(id);
    m_stoopBodies.clear();
    m_stoops.clear();
    m_checked.clear();
    m_quietUntil.clear();
    m_loose.clear();
    m_events.clear();
    m_unsettled = 0;
    m_cues.clear();
    m_barks.clear();
    m_jump = {};
    m_playerGame = m_offer = 0;
    m_stance = {};
    m_walk = {};
    m_choices.clear();
    m_prompt.clear();
    m_power = -1.0f;
    m_nextLook = 0.0f;
}

// ---- Small things ---------------------------------------------------------------

void DiceSystem::payPlayer(int amount, const std::string& text)
{
    m_unsettled += amount;
    m_events.push_back({amount, text});
}

void DiceSystem::sayAs(uint32_t who, const std::string& name, const std::string& line, float delay)
{
    if (m_barks.size() < 32)
        m_barks.push_back({who, name, line, m_time + delay});
}

void DiceSystem::say(const Seat& s, const std::string& line, float delay)
{
    if (!s.player)
        sayAs(s.ped, s.name, line, delay);
}

void DiceSystem::cue(DiceCue::Kind k, const glm::vec3& at, float strength)
{
    if (m_cues.size() < 64)
        m_cues.push_back({k, at, std::clamp(strength, 0.0f, 1.0f)});
}

void DiceSystem::drop(const glm::vec3& at, int amount)
{
    if (amount <= 0)
        return;
    m_loose.push_back({at, amount, 0.0f});
    if (m_loose.size() > 12)
        m_loose.erase(m_loose.begin());
}

void DiceSystem::enter(Game& g, Phase p)
{
    g.phase = p;
    g.t = 0.0f;
    g.settled = false;
    for (Seat& s : g.seats)
        s.decided = false;
    m_choice = 0;
}

// Back to being an ordinary passer-by.
void DiceSystem::sendOff(DiceContext& ctx, uint32_t ped)
{
    Pedestrian* p = ctx.peds.find(ped);
    if (!p)
        return;
    p->dice = {};
    p->keep = false;
    if (p->state != S::Responding)
        return; // busy with something else (running, fighting, on the ground)
    p->orders = {};
    p->state = S::Walking;
    p->stateTime = 0.0f;
    p->inset = 1.4f;
    int best = 0;
    float bestD = 1e9f;
    for (int c = 0; c < 4; ++c) {
        const glm::vec2 q = streets::sidewalkCorner(ctx.world, p->bx, p->bz, c, p->inset);
        const float d = glm::length(q - glm::vec2(p->position.x, p->position.z));
        if (d < bestD) {
            bestD = d;
            best = c;
        }
    }
    p->corner = best;
    p->fromCorner = (best + 1) % 4;
    p->fromBx = p->bx;
    p->fromBz = p->bz;
    p->crossingNext = false;
}

// ---- Opening a game ---------------------------------------------------------------

uint32_t DiceSystem::open(DiceContext& ctx, const Site& site, uint64_t seed, bool asked)
{
    Random rng(seed);
    auto made = std::make_unique<Game>();
    Game& g = *made;
    g.id = m_nextGame++;
    g.site = site;
    g.asked = asked;
    g.pit.kerb = site.kerb;
    g.pit.kerbDrop = ctx.world.settings().kerbHeight;
    // What people have on them, by neighbourhood (PopDistrict's order).
    const int table[] = {1000, 500, 200, 100, 200, 100, 100, 100};
    g.limit = table[std::clamp(site.district, 0, 7)];
    g.closing = rng.range(420.0f, 900.0f);

    const int players = 4; // the fifth place round the pit stays open
    const int watchers = rng.range(1, 2) + (site.stoop ? 1 : 0);
    std::array<int, 20> names;
    for (int i = 0; i < 20; ++i)
        names[size_t(i)] = i;
    for (int i = 19; i > 0; --i)
        std::swap(names[size_t(i)], names[size_t(rng.range(0, i))]);
    const PopRow row = ctx.peds.populationAt(ctx.world, {site.wall.x, site.wall.z});
    std::vector<int> looks;
    for (int i = 0; i < players + watchers; ++i) {
        Seat s;
        s.id = i + 1;
        s.watcher = i >= players;
        s.spot = i < players ? i : i - players + 5;
        if (s.watcher && site.stoop && i == players + watchers - 1)
            s.spot = kStoopSpot;
        int look = 0;
        for (int tries = 0; tries < 8; ++tries) { // no twins
            look = pickLook(row, hashOf(seed, i, tries), kCivilianLooks);
            if (std::find(looks.begin(), looks.end(), look) == looks.end())
                break;
        }
        looks.push_back(look);
        const glm::vec3 pit = spotAt(s.spot);
        Pedestrian* p = ctx.peds.spawnResponder(ctx.world, Pedestrian::Role::Civilian, look, site.toWorld(pit),
                                                site.yawToward(pit, faceFrom(s.spot)), 0);
        p->keep = false; // (they're ordinary people: left behind like anyone else)
        p->position.y = site.wall.y;
        s.ped = p->id;
        s.name = kNames[names[size_t(i)]];
        s.cash = s.startCash = tens(rng.range(0.7f, 3.2f) * float(g.limit)) + 40;
        s.stance.seed = uint32_t(p->seed);
        s.stance.blend = 1.0f;
        g.seats.push_back(std::move(s));
    }
    if (rng.chance(0.18f)) // somebody's dice aren't right
        g.seats[size_t(rng.range(0, players - 1))].cheat = true;
    g.faces = {rng.range(1, 6), rng.range(1, 6)};
    enter(g, Phase::Gather);
    m_games.push_back(std::move(made));
    return m_games.back()->id;
}

void DiceSystem::removeSeat(Game& g, size_t index)
{
    g.seats.erase(g.seats.begin() + std::ptrdiff_t(index));
    if (int(index) < g.shooter)
        --g.shooter;
    if (g.shooter >= int(g.seats.size()))
        g.shooter = 0;
}

// ---- Dice ---------------------------------------------------------------------------

void DiceSystem::toss(Game& g, float power, float aim, std::array<int, 2> load)
{
    // Shoes round the pit (and the stoop) are in the way of the dice.
    g.pit.boxes.clear();
    for (const Seat& s : g.seats) {
        if (s.spot == kShooterSpot || s.spot > kPlayerSpot)
            continue;
        const glm::vec2 at = kSpots[s.spot];
        const glm::vec2 f = glm::normalize(glm::vec2(kMiddle.x, kMiddle.z) - at);
        const glm::vec2 side{f.y, -f.x};
        for (const float lr : {-1.0f, 1.0f}) {
            const glm::vec2 c = at + side * (0.17f * lr) + f * 0.06f;
            g.pit.boxes.push_back({{c.x, 0.05f, c.y}, {0.05f, 0.05f, 0.14f}, std::atan2(f.x, f.y)});
        }
    }
    if (g.site.stoop)
        for (const Pit::Box& b : stoopBoxes())
            g.pit.boxes.push_back(b);
    ThrowSpec spec = handThrow(m_rng, kHand, power, aim);
    spec.load = load;
    g.crookedNow = load[0] != 0 || load[1] != 0;
    g.crookedUsed |= g.crookedNow;
    g.dice.throwDice(g.pit, spec);
    g.shown = g.previous = g.dice.dice();
    g.diceOut = true;
    g.thrown = true;
}

// Looks at what landed and moves the round on.
void DiceSystem::readDice(Game& g)
{
    using Why = ThrowResult::Why;
    const ThrowResult& r = g.dice.result();
    g.faces = r.faces;
    g.why = r.why;
    g.call = r.counts ? g.round.roll(r.total()) : Call::NoRoll;
    if (r.counts) {
        g.history.push_back({r.total(), g.call});
        if (g.history.size() > 12)
            g.history.erase(g.history.begin());
    }
    g.shout = r.counts ? slang(r.faces[0], r.faces[1], g.call)
            : r.why == Why::Short ? "No wall, no roll!" : r.why == Why::OffKerb ? "In the gutter! No roll!" : "Cocked dice! No roll!";
    // Somebody calls it: not the shooter.
    for (size_t k = 1; k < g.seats.size(); ++k) {
        const Seat& s = g.seats[(size_t(g.shooter) + k) % g.seats.size()];
        if (!s.player) {
            say(s, g.shout);
            break;
        }
    }
}

// The money moves.
void DiceSystem::settle(Game& g)
{
    if (g.pot.total() <= 0)
        return;
    cue(DiceCue::Kind::Bills, g.site.toWorld({0.2f, 0.05f, 1.0f}), 0.9f);
    std::unordered_map<int, int> had, got;
    for (const Seat& s : g.seats)
        had[s.id] = g.pot.riding(s.id);
    for (const Pot::Pay& p : g.pot.settle(g.call)) {
        got[p.who] += p.amount;
        Seat* s = g.byId(p.who);
        if (!s) // they've gone: it stays on the ground
            drop(g.site.toWorld({0.3f, 0.0f, 1.0f}), p.amount);
        else if (s->player)
            payPlayer(p.amount);
        else
            s->cash += p.amount;
    }
    bool spoke = false;
    for (Seat& s : g.seats) {
        if (had[s.id] == 0 && got[s.id] == 0)
            continue;
        const int change = got[s.id] - had[s.id];
        if (change > 0) {
            s.cheerFor = 1.5f;
            s.reachFor = 1.0f;
        } else if (change < 0) {
            s.groanFor = 1.8f;
        }
        if (!spoke && !s.player && change != 0 && m_rng.chance(change > 0 ? 0.6f : 0.35f)) {
            say(s, change > 0 ? pick(kWon, m_rng) : pick(kLost, m_rng), 1.0f);
            spoke = true;
        }
        if (s.player) {
            m_net += change;
            if (change < 0 && g.crookedUsed && !g.seats[size_t(g.shooter)].player)
                g.cheatedPlayer -= change;
            notice(change > 0 ? "You won " + money(change) : change < 0 ? "You lost " + money(-change) : std::string("You broke even"));
        }
    }
}

// ---- The hands --------------------------------------------------------------------------

// When the others make up their minds about a new stake, one after another.
void DiceSystem::askRound(Game& g)
{
    float at = 0.6f;
    for (Seat& s : g.seats)
        if (!s.watcher && !s.player && s.id != g.pot.shooter()) {
            s.coverAt = at + m_rng.range(0.0f, 0.4f);
            at += 0.55f;
        }
}

void DiceSystem::npcBets(Game& g)
{
    const Seat& shooter = g.seats[size_t(g.shooter)];
    const Seat* me = g.byId(m_seatId);
    const bool waiting = me && !me->decided && !shooter.player && g.t < 7.0f;
    for (Seat& s : g.seats) {
        if (s.player || s.watcher || s.decided || s.id == shooter.id || g.t < s.coverAt)
            continue;
        int want = s.cash < 10 ? 0 : std::clamp(tens(float(s.cash) * m_rng.range(0.10f, 0.30f)), 10, g.limit);
        if (waiting) { // leave the player some of it
            const int room = tens(float(g.pot.stake()) * 0.5f) - g.pot.covered();
            if (room < 10)
                continue; // (asks again once he's made up his mind)
            want = std::min(want, room);
        }
        s.decided = true;
        const int took = g.pot.fade(s.id, want);
        if (took > 0) {
            s.cash -= took;
            s.reachFor = 0.8f;
            cue(DiceCue::Kind::Bills, g.site.toWorld({kSpots[s.spot].x * 0.6f, 0.05f, 1.0f}), 0.6f);
            if (m_rng.chance(0.4f))
                say(s, pick(kFade, m_rng));
        }
    }
}

// Off to another place round the pit, keeping right so two people trading places don't walk into each other.
void DiceSystem::moveTo(Seat& s, int spot)
{
    const glm::vec3 a = spotAt(s.spot), b = spotAt(spot), d = b - a;
    s.spot = spot;
    const float far = glm::length(d);
    s.viaFor = far > 0.4f ? 3.0f : 0.0f;
    if (far > 0.4f)
        s.via = (a + b) * 0.5f + glm::vec3(-d.z, 0.0f, d.x) / far * 0.42f;
}

void DiceSystem::nextShooter(Game& g)
{
    const int was = g.shooter;
    for (size_t k = 1; k <= g.seats.size(); ++k) {
        const size_t i = (size_t(was) + k) % g.seats.size();
        if (!g.seats[i].watcher) {
            g.shooter = int(i);
            break;
        }
    }
    Seat& next = g.seats[size_t(g.shooter)];
    for (Seat& s : g.seats)
        if (s.spot == kShooterSpot && s.id != next.id)
            moveTo(s, next.spot); // trade places
    if (next.spot != kShooterSpot)
        moveTo(next, kShooterSpot);
    g.round.reset();
    g.history.clear();
    g.crookedUsed = false;
    m_useLoaded = m_useLoaded && next.player;
    enter(g, Phase::Swap);
}

void DiceSystem::stepGame(Game& g, const DiceInput& in, DiceContext& ctx, float dt)
{
    g.t += dt;
    g.age += dt;
    g.previous = g.shown;
    if (g.phase == Phase::Over)
        return;

    // Anybody gone, knocked over or scared off?
    for (size_t i = 0; i < g.seats.size();) {
        Seat& s = g.seats[i];
        const Pedestrian* p = s.player ? nullptr : ctx.peds.find(s.ped);
        if (s.player || (p && p->state == S::Responding)) {
            ++i;
            continue;
        }
        if (p) { // a shot, a car, a fight: that's the end of it
            breakUp(g, End::Panic, p->state == S::Fleeing ? p->threat : p->position);
            return;
        }
        if (g.pot.riding(s.id) > 0 || int(i) == g.shooter) {
            breakUp(g, End::Quiet, g.site.wall);
            return;
        }
        removeSeat(g, i);
    }
    if (std::count_if(g.seats.begin(), g.seats.end(), [](const Seat& s) { return !s.watcher; }) < 2) {
        breakUp(g, End::Quiet, g.site.wall);
        return;
    }
    glm::vec3 cop;
    g.copsGone += dt;
    if (const Police law = g.age > 1.0f ? policeNear(g, ctx, cop) : Police::None; law != Police::None) {
        const bool fresh = g.copsGone > 20.0f; // not the same car still crawling past
        g.copsGone = 0.0f;
        if (law == Police::OnThem || (fresh && m_rng.chance(raidChance))) {
            callCops(g);
            breakUp(g, End::Police, cop);
            return;
        }
        if (fresh)
            for (const Seat& s : g.seats)
                if (!s.player && !s.watcher) {
                    say(s, "Patrol. Be cool, be cool...");
                    break;
                }
    }

    const bool first = g.t < dt * 1.5f; // the phase's first step
    Seat& shooter = g.seats[size_t(g.shooter)];
    const Seat* me = m_playerGame == g.id ? g.byId(m_seatId) : nullptr;
    switch (g.phase) {
    case Phase::Gather:
        if (g.t > 1.2f)
            enter(g, Phase::Stake);
        break;

    case Phase::Stake:
        // Time to pack up? Only between hands, and not on Teo.
        if (first && !me && (g.age > g.closing || in.rain > 1.0f || (!g.asked && gameChance(g.site.district, in.hour) <= 0.0f))) {
            breakUp(g, End::Quiet, g.site.wall);
            return;
        }
        if (shooter.player) {
            if (g.t > 30.0f || wallet(in) < 10) {
                notice(wallet(in) < 10 ? "You're broke: the dice pass on" : "Too slow: the dice pass on");
                nextShooter(g);
            }
        } else if (shooter.cash < 10) { // broke: the dice go on without them
            say(shooter, pick(kTapped, m_rng));
            const uint32_t ped = shooter.ped;
            const size_t gone = size_t(g.shooter);
            nextShooter(g);
            removeSeat(g, gone);
            sendOff(ctx, ped);
        } else if (g.t > 1.1f) {
            const int stake = std::clamp(tens(float(shooter.cash) * m_rng.range(0.08f, 0.22f)), 10, std::min(g.limit, tens(float(shooter.cash))));
            shooter.cash -= stake;
            g.pot.open(shooter.id, stake);
            shooter.reachFor = 0.9f;
            cue(DiceCue::Kind::Bills, g.site.toWorld({0.1f, 0.05f, 1.2f}), 0.8f);
            if (m_rng.chance(0.5f))
                say(shooter, pick(kCome, m_rng));
            askRound(g);
            enter(g, Phase::Cover);
        }
        break;

    case Phase::Cover: {
        npcBets(g);
        const bool waiting = me && !me->decided && !shooter.player && g.t < 10.0f;
        const bool all = std::all_of(g.seats.begin(), g.seats.end(), [&](const Seat& s) {
            return s.player || s.watcher || s.decided || s.id == shooter.id;
        });
        if (g.t < 1.0f || waiting ? g.pot.uncovered() > 0 || g.t < 1.5f : !all && g.pot.uncovered() > 0)
            break;
        if (g.pot.covered() == 0) {
            // Nobody wants it: the shooter takes it back and the dice move on.
            for (const Pot::Pay& p : g.pot.refund()) {
                if (shooter.player)
                    payPlayer(p.amount, "Nobody covered you");
                else
                    shooter.cash += p.amount;
            }
            if (me)
                nextShooter(g);
            else
                breakUp(g, End::Quiet, g.site.wall);
            break;
        }
        if (const int back = g.pot.closeFades(); back > 0) {
            if (shooter.player)
                payPlayer(back, money(back) + " nobody covered comes back");
            else
                shooter.cash += back;
        }
        enter(g, Phase::Shake);
        break;
    }

    case Phase::Sides: {
        // A bet between two of the others now and then; Teo gets time to think.
        if (g.t > 0.6f && !g.settled) {
            g.settled = true;
            std::vector<Seat*> rich;
            for (Seat& s : g.seats)
                if (!s.player && !s.watcher && s.cash >= 120)
                    rich.push_back(&s);
            if (rich.size() >= 2 && m_rng.chance(0.3f)) {
                Seat &a = *rich[0], &b = *rich[1];
                const int unit = 10 * m_rng.range(1, 3);
                if (const int against = g.pot.side(a.id, b.id, unit, g.round.point())) {
                    a.cash -= unit;
                    b.cash -= against;
                    a.reachFor = b.reachFor = 0.8f;
                    say(a, money(unit) + " says it hits!");
                }
            }
        }
        const bool justSet = !g.history.empty() && g.history.back().second == Call::PointSet;
        if (g.t > (me && !me->decided ? (justSet ? 7.0f : 3.0f) : 1.3f))
            enter(g, Phase::Shake);
        break;
    }

    case Phase::Shake:
        if (first) {
            g.thrown = false;
            shooter.reachFor = 0.45f;
            g.shakeFor = m_rng.range(1.5f, 2.8f);
            if (!shooter.player && m_rng.chance(0.45f))
                say(shooter, pick(kShaking, m_rng), 0.4f);
        }
        if (g.diceOut && g.t > 0.4f) {
            g.diceOut = false; // scooped up
            cue(DiceCue::Kind::Grab, g.site.toWorld({0.0f, 0.05f, 0.9f}), 0.7f);
        }
        if (!shooter.player) {
            if (g.t > g.shakeFor && shooter.stance.throwT < 0.0f && shooter.stance.blend > 0.9f)
                shooter.stance.throwT = 0.0f;
            if (shooter.stance.throwT >= kReleaseAt) {
                std::array<int, 2> load{0, 0};
                if (shooter.cheat && (forceCrooked || m_rng.chance(g.round.point() ? 0.6f : 0.8f)))
                    switch (g.round.point()) { // sevens coming out, then whatever the point is
                    case 0: load = {5, 2}; break;
                    case 4: load = {3, 1}; break;
                    case 5: load = {4, 1}; break;
                    case 6: load = {5, 1}; break;
                    case 8: load = {6, 2}; break;
                    case 9: load = {5, 4}; break;
                    default: load = {6, 4}; break;
                    }
                toss(g, m_rng.range(0.5f, 0.78f), m_rng.range(-0.25f, 0.25f), load);
            }
        } else if (shooter.stance.throwT >= kReleaseAt) {
            std::array<int, 2> load{0, 0};
            if (m_useLoaded)
                load = g.round.point() ? std::array<int, 2>{6, 4} : std::array<int, 2>{5, 2};
            toss(g, m_throwPower, std::clamp(in.stick.x, -1.0f, 1.0f) * 0.6f, load);
        }
        if (g.thrown)
            enter(g, Phase::Roll);
        break;

    case Phase::Roll:
        g.dice.step(dt);
        g.shown = g.dice.dice();
        for (const Knock& k : g.dice.takeKnocks()) {
            using On = Knock::On;
            using K = DiceCue::Kind;
            cue(k.on == On::Wall ? K::Wall : k.on == On::Die ? K::Die : k.on == On::Shoe ? K::Shoe : K::Ground, g.site.toWorld(k.position),
                k.speed / 3.5f);
        }
        if (!g.dice.rolling()) {
            readDice(g);
            enter(g, Phase::Read);
        }
        break;

    case Phase::Read: {
        const bool done = decided(g.call);
        if (g.t > 0.7f && !g.settled) {
            g.settled = true;
            if (done)
                settle(g);
            else if (g.call == Call::PointSet && !shooter.player)
                say(shooter, "Point's " + std::to_string(g.round.point()) + ".", 0.5f);
        }
        if (g.t < (done ? 3.0f : 1.7f))
            break;
        if (done) {
            trouble(g, in, ctx);
            if (g.phase == Phase::Over)
                return;
        }
        if (g.call == Call::SevenOut)
            nextShooter(g);
        else if (g.call == Call::NoRoll)
            enter(g, Phase::Shake);
        else
            enter(g, done ? Phase::Stake : Phase::Sides);
        break;
    }

    case Phase::Swap: {
        const bool set = std::all_of(g.seats.begin(), g.seats.end(), [](const Seat& s) { return s.stance.blend > 0.85f; });
        if ((set && g.t > 0.8f) || g.t > 6.0f)
            enter(g, Phase::Stake);
        break;
    }
    case Phase::Over: break;
    }
    if (g.phase != Phase::Over)
        stepSeats(g, in, ctx, dt);
}

// Where everyone stands and what their hands are doing.
void DiceSystem::stepSeats(Game& g, const DiceInput& in, DiceContext& ctx, float dt)
{
    const glm::vec3 watch = g.diceOut ? (g.shown[0].position + g.shown[1].position) * 0.5f : kMiddle;
    for (size_t i = 0; i < g.seats.size(); ++i) {
        Seat& s = g.seats[i];
        DiceStance& st = s.stance;
        const bool shooting = int(i) == g.shooter;
        const glm::vec3 at = spotAt(s.spot);
        Pedestrian* p = s.player ? nullptr : ctx.peds.find(s.ped);
        if (!s.player && !p)
            continue;
        const glm::vec3 here = g.site.toPit(p ? p->position : in.feet);
        const float yaw = p ? p->yaw : in.yaw;
        const bool there = glm::length(glm::vec2(here.x - at.x, here.z - at.z)) < (st.blend > 0.3f ? 0.45f : 0.16f);
        st.time += dt;
        toward(st.blend, there ? 1.0f : 0.0f, dt * 2.4f);
        st.mode = s.spot == kStoopSpot ? Mode::Sit : s.spot > kPlayerSpot ? Mode::Stand : st.seed % 3 == 0 && !s.player ? Mode::Kneel : Mode::Squat;
        s.cheerFor = std::max(0.0f, s.cheerFor - dt);
        s.groanFor = std::max(0.0f, s.groanFor - dt);
        s.reachFor = std::max(0.0f, s.reachFor - dt);
        if (st.throwT >= 0.0f) {
            st.throwT += dt;
            if (st.throwT > kThrowSeconds)
                st.throwT = -1.0f;
        }
        const bool rattling = shooting && g.phase == Phase::Shake && !g.diceOut && st.throwT < 0.0f && (s.player ? m_power >= 0.0f : g.t > 0.7f);
        s.sinceRattle += dt;
        if (rattling && s.sinceRattle > 0.55f) {
            s.sinceRattle = 0.0f;
            cue(DiceCue::Kind::Shake, g.site.toWorld(at + glm::vec3(0.2f, 1.0f, 0.0f)), s.player ? 0.6f + 0.4f * m_power : 0.7f);
        }
        toward(st.shake, rattling ? 1.0f : 0.0f, dt * 5.0f);
        toward(st.reach, s.reachFor > 0.0f && st.throwT < 0.0f ? 1.0f : 0.0f, dt * 4.5f);
        toward(st.cheer, s.cheerFor > 0.0f && s.reachFor < 0.2f ? 1.0f : 0.0f, dt * 5.0f);
        toward(st.groan, s.groanFor > 0.0f ? 1.0f : 0.0f, dt * 4.0f);
        toward(st.cash, !s.watcher && !s.player && (g.phase == Phase::Cover || g.phase == Phase::Stake) && st.seed % 2 == 0 ? 1.0f : 0.0f, dt * 2.5f);
        // Eyes on the dice.
        const glm::vec3 d = g.site.toWorld(watch) - g.site.toWorld(here);
        const float rel = std::remainder(std::atan2(d.x, d.z) - yaw, 6.2831853f);
        toward(st.look, std::clamp(rel, -0.9f, 0.9f), dt * (g.phase == Phase::Roll ? 4.0f : 2.0f));
        const float eyes = st.mode == Mode::Stand ? 1.35f : st.mode == Mode::Sit ? 1.1f : 0.95f;
        toward(st.lookDown, std::clamp(std::atan2(eyes, std::max(0.4f, glm::length(glm::vec2(d.x, d.z)))), 0.2f, 1.1f), dt * 2.0f);

        if (!p) {
            m_stance = st;
            continue;
        }
        if (s.viaFor > 0.0f)
            s.viaFor = glm::length(glm::vec2(here.x - s.via.x, here.z - s.via.z)) < 0.25f ? 0.0f : s.viaFor - dt;
        const glm::vec3 goal = g.site.toWorld(s.viaFor > 0.0f ? s.via : at);
        p->orders.hasGoal = true;
        p->orders.goal = {goal.x, goal.z};
        p->orders.speed = 0.75f;
        p->orders.arriveWithin = 0.07f;
        p->orders.hasFace = true;
        p->orders.face = g.site.toWorld(faceFrom(s.spot));
        p->orders.action = Pedestrian::Action::Dice;
        p->dice = st;
    }
    // Walkers on this stretch keep to the kerb side rather than through the game.
    for (auto& pp : ctx.peds.people())
        if (pp->state == S::Walking && pp->role == Pedestrian::Role::Civilian && pp->inset > 1.0f && flatDistance(pp->position, g.site.wall) < 14.0f)
            pp->inset = 0.8f;
}

// ---- Every step ---------------------------------------------------------------------------------

void DiceSystem::step(const DiceInput& in, DiceContext& ctx, float dt, float time)
{
    m_time = time;
    m_playerAt = in.feet;
    if (!enabled || !ctx.people) {
        if (!m_games.empty() || !m_stoopBodies.empty())
            clear(&ctx.peds, &ctx.physics);
        m_playerGame = m_offer = 0;
        m_stance = {};
        m_prompt.clear();
        return;
    }
    if (time >= m_nextLook || time < m_nextLook - 10.0f) {
        m_nextLook = time + 1.5f;
        spawnGames(in, ctx);
    }
    stepPlayer(in, ctx, dt);
    for (auto& g : m_games)
        stepGame(*g, in, ctx, dt);
    // Broken-up games: everyone goes their own way; the dice lie there a while.
    for (size_t i = 0; i < m_games.size();) {
        Game& g = *m_games[i];
        if (g.phase == Phase::Over) {
            stepBreakUp(g, ctx, dt);
            if (g.t > 25.0f) {
                m_games.erase(m_games.begin() + std::ptrdiff_t(i));
                continue;
            }
        }
        ++i;
    }
    stepJump(in, ctx, dt);
    stepLoose(in, dt);
    if (m_events.size() > 256) { // nobody's collecting (tests): keep the money right
        int sum = 0;
        for (const DiceEvent& e : m_events)
            sum += e.cash;
        m_events = {{sum, ""}};
    }
}

} // namespace sandbox::dice
