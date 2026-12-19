// Teo in a dice game: getting in, betting, shooting, walking away.

#include "dice/DiceSystem.h"

#include "dice/DiceTable.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sandbox::dice {

using Phase = Game::Phase;
using Mode = DiceStance::Mode;

const Game* DiceSystem::playerGame() const { return const_cast<DiceSystem*>(this)->game(m_playerGame); }

const Seat* DiceSystem::playerSeat() const
{
    const Game* g = playerGame();
    return g ? g->byId(m_seatId) : nullptr;
}

bool DiceSystem::myThrow() const
{
    const Game* g = playerGame();
    return g && g->phase == Phase::Shake && !g->thrown && g->seats[size_t(g->shooter)].player;
}

void DiceSystem::joinGame(Game& g, const DiceInput& in)
{
    Seat s;
    s.id = m_seatId = 100;
    s.player = true;
    s.name = "Teo";
    s.spot = kPlayerSpot;
    s.decided = true; // (he watches whatever's already going on)
    s.stance.seed = 7;
    s.cash = s.startCash = wallet(in);
    // Somebody may have drifted into the open place: back to the first empty one.
    for (Seat& o : g.seats)
        if (o.spot == kPlayerSpot)
            for (int spot = 0; spot < kPlayerSpot; ++spot)
                if (std::none_of(g.seats.begin(), g.seats.end(), [&](const Seat& q) { return q.spot == spot; })) {
                    o.spot = spot;
                    break;
                }
    // The dice go round in the order people sit, and he's down beside the shooter: his turn's next.
    g.seats.insert(g.seats.begin() + g.shooter + 1, s);
    m_playerGame = g.id;
    m_offer = 0;
    m_net = m_strikes = 0;
    m_joinedAt = m_time;
    m_walkFor = 0.0f;
    m_power = -1.0f;
    m_fireFresh = false;
    m_useLoaded = false;
    g.cheatedPlayer = 0;
    for (const Seat& o : g.seats)
        if (!o.player && !o.watcher) {
            say(o, "Got room. Money on the ground, no IOUs.", 0.3f);
            break;
        }
}

void DiceSystem::leaveGame(DiceContext& ctx, const DiceInput& in, bool quietly)
{
    Game* g = game(m_playerGame);
    m_playerGame = 0;
    m_walk = {};
    m_power = -1.0f;
    m_choices.clear();
    if (!g)
        return;
    const int down = g->pot.riding(m_seatId);
    m_net -= down;
    if (down > 0) // walking off with money down: it stays down
        notice("You leave " + money(down) + " on the ground");
    else if (!quietly)
        notice(m_net > 0 ? "You walk away " + money(m_net) + " up" : m_net < 0 ? "You walk away " + money(-m_net) + " down" : std::string("You walk away even"));

    const auto mine = std::find_if(g->seats.begin(), g->seats.end(), [](const Seat& s) { return s.player; });
    if (mine != g->seats.end()) {
        const size_t index = size_t(mine - g->seats.begin());
        const bool shooting = int(index) == g->shooter;
        const int spot = mine->spot;
        if (shooting) {
            // The dice stay with the game. If he was covered, the hand's lost: the faders split it.
            if (g->pot.covered() > 0) {
                for (const Pot::Pay& p : g->pot.settle(Call::SevenOut))
                    if (Seat* o = g->byId(p.who); o && !o->player)
                        o->cash += p.amount;
            } else {
                g->pot.clear();
            }
            g->round.reset();
            g->history.clear();
            g->diceOut = g->diceOut && g->phase != Phase::Roll;
            nextShooter(*g); // (trades places with him)
        } else if (spot != kPlayerSpot) {
            // Whoever ended up in the open place takes his, so it's open again.
            for (Seat& o : g->seats)
                if (o.spot == kPlayerSpot)
                    o.spot = spot;
        }
        removeSeat(*g, index);
    }
    startJump(*g, in, ctx);
}

void DiceSystem::offerChoices(Game& g, const DiceInput& in)
{
    using K = Choice::Kind;
    m_choices.clear();
    const Seat* me = g.byId(m_seatId);
    if (!me || me->decided)
        return;
    const Seat& shooter = g.seats[size_t(g.shooter)];
    const int cash = wallet(in);
    const bool mine = shooter.player;
    if (g.phase == Phase::Stake && mine) {
        m_choices.push_back({K::PutDown, "Put down " + money(m_amount) + " and shoot", true});
        m_choices.push_back({K::Pass, "Pass the dice", false});
        if (m_ownLoaded)
            m_choices.push_back({K::LoadedDice, m_useLoaded ? "Loaded dice: IN YOUR HAND" : "Loaded dice: in your pocket", false});
    } else if (g.phase == Phase::Cover && !mine) {
        if (cash >= 10 && g.pot.uncovered() >= 10)
            m_choices.push_back({K::Fade, "Fade " + shooter.name + " for " + money(std::min(m_amount, g.pot.uncovered())), true});
        m_choices.push_back({K::SitOut, "Sit this one out", false});
        m_choices.push_back({K::Check, "\"Let me see them dice\"", false});
    } else if (g.phase == Phase::Sides) {
        const int point = g.round.point();
        const Odds o = pointOdds(point);
        const int lay = m_amount * o.win / o.bet;
        if (cash >= m_amount)
            m_choices.push_back({K::Hits, "Bet " + money(m_amount) + " the " + std::to_string(point) + " comes, to win " + money(lay), true});
        if (!mine && cash >= lay)
            m_choices.push_back({K::Misses, "Bet " + money(lay) + " a seven comes first, to win " + money(m_amount), true});
        m_choices.push_back({K::SitOut, "No side bet", false});
        if (!mine)
            m_choices.push_back({K::Check, "\"Let me see them dice\"", false});
    }
    if (m_choice >= int(m_choices.size()))
        m_choice = 0;
}

// Does what's picked.
void DiceSystem::take(Game& g, const DiceInput& in, DiceContext& ctx)
{
    using K = Choice::Kind;
    Seat* me = g.byId(m_seatId);
    if (!me || m_choices.empty())
        return;
    const int cash = wallet(in);
    auto putDown = [&](int amount) {
        payPlayer(-amount);
        me->reachFor = 0.9f;
        cue(DiceCue::Kind::Bills, g.site.toWorld({kSpots[me->spot].x * 0.6f, 0.05f, 1.0f}), 0.8f);
    };
    const K kind = m_choices[size_t(std::clamp(m_choice, 0, int(m_choices.size()) - 1))].kind;
    switch (kind) {
    case K::PutDown: {
        const int stake = std::min(m_amount, tens(float(cash)));
        if (stake < 10)
            return;
        putDown(stake);
        g.pot.open(me->id, stake);
        askRound(g);
        enter(g, Phase::Cover);
        break;
    }
    case K::Pass: nextShooter(g); break;
    case K::Fade:
        if (const int took = g.pot.fade(me->id, std::min(m_amount, tens(float(cash)))); took > 0)
            putDown(took);
        me->decided = true;
        break;
    case K::SitOut: me->decided = true; break;
    case K::Hits:
    case K::Misses: {
        const bool hits = kind == K::Hits;
        const Odds o = pointOdds(g.round.point());
        const int lay = m_amount * o.win / o.bet;
        const int down = hits ? m_amount : lay, theirs = hits ? lay : m_amount;
        Seat* other = nullptr; // whoever can best afford it
        for (Seat& s : g.seats)
            if (!s.player && !s.watcher && s.cash >= theirs && (!other || s.cash > other->cash))
                other = &s;
        if (!other || down > cash) {
            notice("Nobody will take that much: go lower");
            return;
        }
        if (g.pot.side(hits ? me->id : other->id, hits ? other->id : me->id, m_amount, g.round.point()) > 0) {
            other->cash -= theirs;
            other->reachFor = 0.8f;
            putDown(down);
            say(*other, "Bet.");
        }
        me->decided = true;
        break;
    }
    case K::Check:
        me->decided = true;
        checkDice(g, in, ctx); // (may end the game)
        break;
    case K::LoadedDice: m_useLoaded = !m_useLoaded; break;
    }
}

void DiceSystem::stepPlayer(const DiceInput& in, DiceContext& ctx, float dt)
{
    m_prompt.clear();
    m_offer = 0;
    m_walk = {};
    Game* g = game(m_playerGame);
    if (!g) {
        m_playerGame = 0;
        m_choices.clear();
        toward(m_stance.blend, 0.0f, dt * 3.5f); // getting up
        m_stance.shake = m_stance.reach = m_stance.cheer = m_stance.groan = 0.0f;
        m_stance.throwT = -1.0f;
        if (m_stance.blend <= 0.0f)
            m_stance.mode = Mode::Off;
        if (m_jump.stage == Jump::Stage::Demand) {
            m_prompt = "Hand over " + money(m_jump.amount) + ", or fight";
            return;
        }
        if (!in.onFoot || in.down)
            return;
        for (auto& o : m_games) {
            if (o->phase == Phase::Over || flatDistance(o->site.toWorld({0.0f, 0.0f, 1.2f}), in.feet) > 3.6f)
                continue;
            if (const auto q = m_bannedUntil.find(o->site.key); q != m_bannedUntil.end() && m_time < q->second)
                continue;
            if (wallet(in) < 10) {
                m_prompt = "Dice game: come back with money";
                return;
            }
            m_offer = o->id;
            m_prompt = "Get in the dice game";
            if (in.act)
                joinGame(*o, in);
            return;
        }
        return;
    }
    if (!in.onFoot || in.down) { // knocked over, dragged off
        breakUp(*g, End::Panic, in.feet);
        return;
    }
    if (in.leave) {
        leaveGame(ctx, in, false);
        return;
    }
    Seat* me = g->byId(m_seatId);
    if (!me) {
        m_playerGame = 0;
        return;
    }
    me->cash = wallet(in);

    // Over to his place round the pit, facing the dice.
    const glm::vec3 at = spotAt(me->spot);
    if (me->viaFor > 0.0f) {
        const glm::vec3 via = g->site.toWorld(me->via);
        me->viaFor = flatDistance(via, in.feet) < 0.25f ? 0.0f : me->viaFor - dt;
    }
    const glm::vec3 goal = g->site.toWorld(me->viaFor > 0.0f ? me->via : at);
    const glm::vec2 d{goal.x - in.feet.x, goal.z - in.feet.z};
    const float far = glm::length(d);
    const bool walk = far > (me->viaFor <= 0.0f && me->stance.blend > 0.3f ? 0.45f : 0.12f);
    m_walkFor = walk ? m_walkFor + dt : 0.0f;
    if (walk && m_walkFor < 8.0f)
        m_walk = d / far * std::clamp(far * 1.6f, 0.35f, 0.55f); // (gently: nobody likes being barged)
    else if (walk) { // can't get there (shoved off, something in the way): he's had enough
        leaveGame(ctx, in, false);
        return;
    }
    m_playerYaw = g->site.yawToward(at, kMiddle);

    // Picking: up/down the choice, left/right the amount (held: it runs).
    auto push = [](float x) { return std::abs(x) > 0.5f ? (x > 0.0f ? 1.0f : -1.0f) : 0.0f; };
    const glm::vec2 stick{push(in.stick.x), push(in.stick.y)};
    bool moved = stick != m_stickWas;
    m_repeat = moved ? 0.0f : m_repeat + dt;
    if (m_repeat > 0.32f && stick != glm::vec2(0.0f)) {
        moved = true;
        m_repeat = 0.16f;
    }
    m_stickWas = stick;
    m_amount = std::clamp(m_amount, 10, std::max(10, std::min(g->limit, tens(float(wallet(in))))));
    offerChoices(*g, in);
    if (!m_choices.empty() && moved) {
        const int n = int(m_choices.size());
        if (stick.y != 0.0f)
            m_choice = (m_choice + (stick.y < 0.0f ? 1 : n - 1)) % n;
        if (stick.x != 0.0f && m_choices[size_t(m_choice)].amount) {
            const int* end = std::end(kLadder);
            if (stick.x > 0.0f) {
                const int* up = std::upper_bound(std::begin(kLadder), end, m_amount);
                m_amount = up == end ? end[-1] : *up;
            } else {
                const int* low = std::lower_bound(std::begin(kLadder), end, m_amount);
                m_amount = low == std::begin(kLadder) ? *low : low[-1];
            }
            m_amount = std::clamp(m_amount, 10, std::max(10, std::min(g->limit, tens(float(wallet(in))))));
        }
        offerChoices(*g, in); // (the labels, with the new amount)
    }
    if (in.act && !m_choices.empty()) {
        take(*g, in, ctx);
        g = game(m_playerGame);
        if (!g)
            return;
        me = g->byId(m_seatId);
        offerChoices(*g, in);
    }
    if (!me)
        return;

    // Shooting: hold to shake, let go to throw. The swing builds and falls back while it's held.
    if (myThrow() && me->stance.throwT < 0.0f) {
        if (!in.fireHeld && m_power < 0.0f)
            m_fireFresh = true;
        if (in.fireHeld && m_fireFresh && !g->diceOut && me->stance.blend > 0.6f) {
            m_shakeT = m_power < 0.0f ? 0.0f : m_shakeT + dt;
            const float cycle = std::fmod(m_shakeT / 1.3f, 2.0f);
            m_power = cycle < 1.0f ? cycle : 2.0f - cycle;
        } else if ((m_power >= 0.0f && !in.fireHeld) || g->t > 25.0f) {
            m_throwPower = m_power >= 0.0f ? m_power : 0.6f;
            m_power = -1.0f;
            m_fireFresh = false;
            me->stance.throwT = 0.0f;
        }
    } else {
        m_power = -1.0f;
        m_fireFresh = false;
    }
}

} // namespace sandbox::dice
