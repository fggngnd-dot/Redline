// When a dice game goes bad: the police, sore losers, crooked dice, and the
// ones who follow a winner home.

#include "dice/DiceSystem.h"

#include "Traffic.h"
#include "World.h"
#include "combat/Weapons.h"
#include "dice/DiceTable.h"
#include "fight/FightSystem.h"
#include "services/Services.h"

#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>

namespace sandbox::dice {

using S = Pedestrian::State;
using Phase = Game::Phase;

namespace {
const char* const kSore[] = {"Nah. Nah! Gimme my money back!", "You been cheating all night!", "You ain't leaving with that!"};
const char* const kCops[] = {"Five-oh! Five-oh!", "Cops! Walk, walk, walk!", "Heat! Get off the block!"};
} // namespace

DiceSystem::Police DiceSystem::policeNear(const Game& g, DiceContext& ctx, glm::vec3& where) const
{
    const glm::vec3 pit = g.site.toWorld({0.0f, 1.3f, 1.8f});
    auto sees = [&](const glm::vec3& at, float reach) {
        return flatDistance(at, pit) <= reach && !ctx.physics.castRay(pit, at + glm::vec3(0.0f, 1.4f, 0.0f)).hit;
    };
    Police seen = Police::None;
    for (const auto& u : ctx.services.units())
        if (u->kind == UnitKind::Police && u->agent)
            if (const TrafficAgent* a = ctx.traffic.findAgent(u->agent)) {
                const glm::vec3 at = a->car ? a->car->current.position : a->position;
                if (sees(at, 34.0f)) {
                    where = at;
                    seen = Police::InSight;
                }
            }
    for (const auto& p : ctx.peds.people())
        if (p->role == Pedestrian::Role::Officer && !p->hidden && sees(p->position, 24.0f)) {
            where = p->position;
            if (flatDistance(p->position, pit) < 12.0f)
                return Police::OnThem;
            seen = Police::InSight;
        }
    return seen;
}

void DiceSystem::callCops(Game& g)
{
    for (const Seat& s : g.seats)
        if (!s.player) {
            say(s, pick(kCops, m_rng));
            return;
        }
}

void DiceSystem::breakUp(Game& g, End why, const glm::vec3& from, const std::vector<uint32_t>& spare)
{
    if (g.phase == Phase::Over)
        return;
    const bool playerHere = m_playerGame == g.id;
    const bool hurry = why == End::Police || why == End::Panic;
    if (hurry || why == End::Fight) {
        // Nobody stops for what's down, and running, somebody always drops some more.
        int left = g.pot.total();
        for (Seat& s : g.seats)
            if (hurry && !s.player && !s.watcher && m_rng.chance(0.4f)) {
                const int lost = std::min(s.cash, 10 * m_rng.range(1, 4));
                s.cash -= lost;
                left += lost;
            }
        if (playerHere)
            m_net -= g.pot.riding(m_seatId);
        g.pot.clear();
        drop(g.site.toWorld({0.1f, 0.0f, 1.0f}), left);
    } else {
        for (const Pot::Pay& p : g.pot.refund())
            if (Seat* s = g.byId(p.who)) {
                if (s->player)
                    payPlayer(p.amount, "You take your " + money(p.amount) + " back");
                else
                    s->cash += p.amount;
            }
    }
    for (Seat& s : g.seats)
        if (!s.player && std::find(spare.begin(), spare.end(), s.ped) == spare.end())
            s.runIn = hurry ? m_rng.range(0.1f, 0.9f) : m_rng.range(0.3f, 3.0f);
    if (why == End::Police && (playerHere || flatDistance(g.site.wall, m_playerAt) < 30.0f))
        notice(playerHere ? "The police! The game's over: walk away" : "The police break up a dice game");
    if (playerHere) {
        m_playerGame = 0;
        m_walk = {};
        m_power = -1.0f;
        m_choices.clear();
    }
    g.stopFrom = from;
    g.stopHurry = hurry;
    enter(g, Phase::Over);
    m_quietUntil[g.site.key] = m_time + (hurry ? 900.0f : 500.0f);
}

void DiceSystem::stepBreakUp(Game& g, DiceContext& ctx, float dt)
{
    for (Seat& s : g.seats) {
        if (s.player || s.runIn < 0.0f)
            continue;
        Pedestrian* p = ctx.peds.find(s.ped);
        s.runIn -= dt;
        if (!p) {
            s.runIn = -1.0f;
            continue;
        }
        toward(s.stance.blend, 0.0f, dt * 3.0f);
        p->dice = s.stance;
        if (s.runIn >= 0.0f)
            continue;
        s.runIn = -1.0f;
        if (g.stopHurry && p->state == S::Responding) {
            p->dice = {};
            p->orders = {};
            p->keep = false;
            ctx.peds.flee(ctx.world, *p, g.stopFrom);
        } else {
            sendOff(ctx, s.ped);
        }
    }
}

bool DiceSystem::scatter()
{
    Game* best = nullptr; // the one he's in, or the nearest
    for (auto& g : m_games)
        if (g->phase != Phase::Over && (!best || g->id == m_playerGame ||
                                        (best->id != m_playerGame && flatDistance(g->site.wall, m_playerAt) < flatDistance(best->site.wall, m_playerAt))))
            best = g.get();
    if (!best)
        return false;
    callCops(*best);
    breakUp(*best, End::Police, best->site.toWorld({0.0f, 0.0f, 8.0f}));
    return true;
}

// After a hand: somebody who's lost too much to the player has had enough.
void DiceSystem::trouble(Game& g, const DiceInput& in, DiceContext& ctx)
{
    if (m_playerGame != g.id)
        return;
    Seat* sore = nullptr;
    for (Seat& s : g.seats) {
        const Pedestrian* p = s.player || s.watcher ? nullptr : ctx.peds.find(s.ped);
        if (!p)
            continue;
        float chance = 0.0f;
        if (m_net >= 60 && s.cash < s.startCash * 2 / 5 && m_time - m_joinedAt > 40.0f)
            switch (ctx.fights.temper(*p)) {
            case fight::Temper::Hothead: chance = 0.35f; break;
            case fight::Temper::Trained: chance = 0.16f; break;
            case fight::Temper::Average: chance = 0.08f; break;
            case fight::Temper::Coward: break;
            }
        if (forceSore || m_rng.chance(chance)) {
            sore = &s;
            break;
        }
    }
    // Or they've noticed whose dice are crooked.
    bool caught = false;
    if (!sore && g.crookedUsed && g.seats[size_t(g.shooter)].player && m_rng.chance(0.22f))
        for (Seat& s : g.seats)
            if (!s.player && !s.watcher) {
                sore = &s;
                caught = true;
            }
    if (!sore)
        return;
    forceSore = false;
    const uint32_t ped = sore->ped;
    say(*sore, caught ? "Them dice are LOADED!" : pick(kSore, m_rng));
    notice(caught ? "They've spotted your dice" : sore->name + " wants the money back");
    if (caught)
        m_ownLoaded = m_useLoaded = false;
    breakUp(g, End::Fight, in.feet, {ped});
    if (Pedestrian* p = ctx.peds.find(ped)) {
        p->dice = {};
        ctx.fights.engage(*p, 0, true, true);
    }
}

// "Let me see them dice."
void DiceSystem::checkDice(Game& g, const DiceInput& in, DiceContext& ctx)
{
    Seat& shooter = g.seats[size_t(g.shooter)];
    sayAs(0, "Teo", "Hold up. Let me see them dice.");
    if (!g.crookedUsed || !shooter.cheat) {
        ++m_strikes;
        say(shooter, m_strikes > 1 ? "That's it. You're done here." : "You calling me a cheat? Dice are good.", 0.8f);
        if (m_strikes > 1) {
            notice("They don't want you in the game");
            m_bannedUntil[g.site.key] = m_time + 300.0f;
            leaveGame(ctx, in, true);
        }
        return;
    }
    // Caught. Whatever's down goes back, he pays up what he took, and he's gone: swinging, if he's that sort.
    const int back = std::min(g.cheatedPlayer, shooter.cash);
    shooter.cash -= back;
    if (back > 0)
        payPlayer(back);
    m_net += back;
    m_ownLoaded = true;
    say(shooter, "Alright, alright! Take it!", 0.8f);
    notice("Loaded dice! " + (back > 0 ? shooter.name + " pays back " + money(back) + ". " : std::string()) + "You keep the crooked pair");
    const uint32_t ped = shooter.ped;
    breakUp(g, End::Quiet, in.feet, {ped});
    if (Pedestrian* p = ctx.peds.find(ped)) {
        p->dice = {};
        p->orders = {};
        if (int(ctx.fights.temper(*p)) >= int(fight::Temper::Hothead))
            ctx.fights.engage(*p, 0, true, true);
        else
            ctx.peds.flee(ctx.world, *p, in.feet);
    }
}

void DiceSystem::startJump(Game& g, const DiceInput& in, DiceContext& ctx)
{
    if (m_jump.stage != Jump::Stage::None || m_net < 150)
        if (!forceJump)
            return;
    const bool night = in.hour >= 20.0f || in.hour < 5.0f;
    const float chance = std::clamp(float(m_net) / 1600.0f + (night ? 0.16f : 0.02f), 0.05f, 0.6f);
    if (!forceJump && !m_rng.chance(chance))
        return;
    forceJump = false;
    // One or two of the ones who lost it, the hard ones first.
    std::vector<std::pair<int, uint32_t>> who;
    for (const Seat& s : g.seats)
        if (!s.player)
            if (const Pedestrian* p = ctx.peds.find(s.ped); p && p->state == S::Responding)
                who.push_back({-int(ctx.fights.temper(*p)) * 100000 + s.cash - s.startCash, s.ped});
    std::sort(who.begin(), who.end());
    if (who.empty())
        return;
    Jump j;
    j.stage = Jump::Stage::Follow;
    j.amount = m_net;
    const size_t count = size_t(m_rng.range(1, 2));
    for (size_t i = 0; i < count && i < who.size(); ++i)
        j.who.push_back(who[i].second);
    // They slip out after him; that's the end of the game.
    breakUp(g, End::Quiet, in.feet, j.who);
    for (uint32_t id : j.who)
        if (Pedestrian* p = ctx.peds.find(id)) {
            p->dice = {};
            p->keep = true;
            p->orders = {};
        }
    m_jump = j;
}

void DiceSystem::stepJump(const DiceInput& in, DiceContext& ctx, float dt)
{
    using Stage = Jump::Stage;
    Jump& j = m_jump;
    if (j.stage == Stage::None)
        return;
    j.t += dt;
    auto finish = [&] {
        for (uint32_t id : j.who)
            sendOff(ctx, id);
        j = {};
    };
    auto next = [&](Stage s) {
        j.stage = s;
        j.t = j.downFor = 0.0f;
    };
    std::vector<Pedestrian*> up; // the ones still after it
    for (uint32_t id : j.who)
        if (Pedestrian* p = ctx.peds.find(id))
            if (p->state == S::Responding || p->state == S::Fighting || ((p->state == S::Ragdoll || p->state == S::GettingUp) && p->inFight))
                up.push_back(p);

    switch (j.stage) {
    case Stage::Follow: {
        if (up.empty() || !in.onFoot || j.t > 75.0f || in.stars > 0) {
            finish();
            return;
        }
        const bool closing = j.t > 6.0f; // hanging back for a bit first
        float nearest = 1e9f;
        for (size_t i = 0; i < up.size(); ++i) {
            Pedestrian& p = *up[i];
            const float d = flatDistance(p.position, in.feet);
            nearest = std::min(nearest, d);
            // Up close but not on top of him, from wherever they came, a little apart.
            const float from = std::atan2(p.position.x - in.feet.x, p.position.z - in.feet.z) + (i == 0 ? 0.3f : -0.3f);
            p.orders.hasGoal = true;
            p.orders.goal = {in.feet.x + std::sin(from) * 1.25f, in.feet.z + std::cos(from) * 1.25f};
            p.orders.speed = !closing ? 1.5f : d > 8.0f ? 4.6f : 2.6f;
            p.orders.arriveWithin = closing ? 0.15f : 8.0f;
            p.orders.hasFace = true;
            p.orders.face = in.feet + glm::vec3(0.0f, 1.5f, 0.0f);
        }
        if (nearest > 70.0f) { // lost him
            finish();
            return;
        }
        if (closing && nearest < 2.3f) {
            j.amount = std::min(std::max(j.amount, 50), std::max(0, wallet(in)));
            sayAs(up[0]->id, "Stranger", "Hey, high roller. That money ain't yours.");
            if (up.size() > 1)
                sayAs(up[1]->id, "Stranger", "Run them pockets.", 1.3f);
            for (Pedestrian* p : up)
                p->orders.action = Pedestrian::Action::Talk;
            next(Stage::Demand);
        }
        break;
    }
    case Stage::Demand: {
        if (up.empty()) {
            finish();
            return;
        }
        for (Pedestrian* p : up)
            p->orders.face = in.feet + glm::vec3(0.0f, 1.5f, 0.0f);
        if (in.act && in.onFoot) { // not worth it
            payPlayer(-j.amount, "You hand over " + money(j.amount));
            cue(DiceCue::Kind::Bills, in.feet + glm::vec3(0.0f, 1.0f, 0.0f), 0.8f);
            j.carrier = up[0]->id;
            sayAs(j.carrier, "Stranger", "Pleasure doing business.", 0.4f);
            for (Pedestrian* p : up) {
                p->orders = {};
                ctx.peds.flee(ctx.world, *p, in.feet);
            }
            next(Stage::Away);
            return;
        }
        const bool hit = std::any_of(up.begin(), up.end(), [](const Pedestrian* p) { return p->state != S::Responding; });
        if (hit || j.t > 6.0f || flatDistance(up[0]->position, in.feet) > 5.0f) {
            for (size_t i = 0; i < up.size(); ++i) {
                Pedestrian& p = *up[i];
                p.orders = {};
                if (i == 0 && p.carried == 0 && p.seed % 4 == 0)
                    p.carried = uint8_t(combat::WeaponId::Knife);
                ctx.fights.engage(p, 0, true, false);
            }
            sayAs(up[0]->id, "Stranger", "Should've just paid up!");
            next(Stage::Fight);
        }
        break;
    }
    case Stage::Fight: {
        if (up.empty() || j.t > 120.0f) {
            if (up.empty())
                notice("You kept your money");
            finish();
            return;
        }
        j.downFor = in.down ? j.downFor + dt : 0.0f;
        Pedestrian* robber = nullptr;
        for (Pedestrian* p : up)
            if (p->state == S::Fighting && flatDistance(p->position, in.feet) < 4.5f)
                robber = p;
        // They want the money, not a body: once he's on the ground, or beaten nearly senseless
        // (a knife in it can get there fast), they go through his pockets and stop.
        const bool beaten = j.downFor > 0.7f || (in.health < 30.0f && in.health > 0.0f);
        if (beaten && robber) {
            // On the ground: they go through his pockets and they're gone.
            const int got = std::min(j.amount, std::max(0, wallet(in)));
            payPlayer(-got, "They took " + money(got) + " off you. Get it back!");
            cue(DiceCue::Kind::Bills, in.feet + glm::vec3(0.0f, 0.3f, 0.0f), 0.8f);
            j.amount = got;
            j.carrier = robber->id;
            for (Pedestrian* p : up) {
                p->inFight = p->held = false;
                p->stance = {};
                ctx.peds.flee(ctx.world, *p, in.feet);
            }
            next(Stage::Away);
        }
        break;
    }
    case Stage::Away: {
        const Pedestrian* p = ctx.peds.find(j.carrier);
        if (!p || j.t > 120.0f || flatDistance(p->position, in.feet) > 110.0f) {
            finish();
            return;
        }
        if (p->state == S::Ragdoll || p->state == S::Down || p->wounds.dead) {
            drop(p->position, j.amount);
            notice("Your " + money(j.amount) + " is on the ground");
            finish();
        }
        break;
    }
    case Stage::None: break;
    }
}

void DiceSystem::stepLoose(const DiceInput& in, float dt)
{
    for (size_t i = 0; i < m_loose.size();) {
        LooseCash& l = m_loose[i];
        l.age += dt;
        const float d = flatDistance(l.position, in.feet);
        const bool got = in.onFoot && !in.down && !playerIn() && l.age > 0.5f && d < 0.95f && std::abs(l.position.y - in.feet.y) < 1.5f;
        if (got) {
            payPlayer(l.amount, "Picked up " + money(l.amount));
            cue(DiceCue::Kind::Bills, l.position, 0.8f);
        }
        if (got || l.age > 240.0f || d > 200.0f) {
            m_loose.erase(m_loose.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}

} // namespace sandbox::dice
