#include "activities/Pool.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kCloth = 0.79f;  // 31": the bed's height
constexpr float kReach = 2.4f;   // from the table's centre line, to be "at the table"

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Bar nicknames (nobody gives their real name over a pool table).
const char* kNames[] = {"Corners", "Lefty", "Chalky", "Two-Rail", "Sticks", "Bank Shot", "Kitchen", "Nine-Ball"};

std::string dollars(int n) { return "$" + std::to_string(n); }
} // namespace

glm::vec3 BarPool::toWorld(glm::vec2 t, float above) const
{
    return m_centre + m_frame[0] * t.x + m_frame[1] * t.y + m_frame[2] * above;
}
glm::vec3 BarPool::dirToWorld(glm::vec2 d) const { return m_frame[0] * d.x + m_frame[1] * d.y; }

int BarPool::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<PoolSound> BarPool::takeSounds()
{
    std::vector<PoolSound> s;
    s.swap(m_sounds);
    return s;
}

void BarPool::say(const std::string& who, const std::string& text, float time)
{
    m_line = who.empty() ? text : who + ": " + text;
    m_lineTime = time;
}

void BarPool::placeTeo(Simulation& sim) const
{
    // Behind the cue ball along the aim, as far back as the cue needs.
    const glm::vec2 cue = m_game.table().balls()[0].pos;
    const glm::vec2 d(-std::sin(m_aim), std::cos(m_aim));
    const glm::vec3 at = toWorld(cue - d * 0.95f);
    const glm::vec3 fwd = dirToWorld(d);
    sim.dropPlayerAt(at.x, at.z, std::atan2(fwd.x, fwd.z));
}

void BarPool::moveOpponent(Simulation& sim, float angle) const
{
    Pedestrian* p = sim.pedestrians().find(m_opponentPed);
    if (!p)
        return;
    const glm::vec2 d(-std::sin(angle), std::cos(angle));
    const glm::vec3 at = toWorld(m_game.table().balls()[0].pos - d * 0.95f, -kCloth);
    p->position.x = at.x;
    p->position.z = at.z;
    const glm::vec3 fwd = dirToWorld(d);
    p->yaw = std::atan2(fwd.x, fwd.z);
}

void BarPool::begin(Simulation& sim)
{
    m_seed = hash(m_seed + uint32_t(sim.time() * 10.0));
    const int breaker = m_demo ? 0 : int(hash(m_seed) & 1u);
    m_game.start(m_seed, breaker);
    m_lastEvent = 0;
    // Higher stakes, better players. A hustler plays the first game down.
    const float skills[] = {0.55f, 0.7f, 0.82f, 0.93f};
    m_skill = skills[size_t(m_stakePick)];
    if (m_hustler && m_gamesWithThem == 0)
        m_skill = std::min(m_skill, 0.5f);
    m_sounds.push_back({PoolSound::Kind::Rack, toWorld(m_game.table().footSpot()), 0.8f});
    m_aim = 0.0f;
    m_english = glm::vec2(0.0f);
    if (breaker == 0) {
        m_phase = Phase::Aim;
        m_aim = std::atan2(-(m_game.table().footSpot().x - m_game.table().balls()[0].pos.x),
                           m_game.table().footSpot().y - m_game.table().balls()[0].pos.y);
        placeTeo(sim);
        say(m_opponentName, "Coin says you break. " + dollars(stake()) + " on it.", float(sim.time()));
    } else {
        m_phase = Phase::Opponent;
        m_wait = 1.5f;
        m_oppPlanned = false;
        say(m_opponentName, "I'll break. " + dollars(stake()) + ", loser racks.", float(sim.time()));
    }
}

void BarPool::endGame(Simulation& sim, int winner, bool walked)
{
    m_demoGame = false;
    ++m_gamesWithThem;
    if (winner == 0) {
        m_cashOut += stake();
        ++m_wins;
        say(m_opponentName, m_hustler && m_gamesWithThem == 1 ? "Lucky. Double or nothing? I'm just getting warm."
                                                              : "Yeah, yeah. Take it.",
            float(sim.time()));
    } else {
        m_cashOut -= stake();
        ++m_losses;
        say(m_opponentName, walked ? "Walking out on a game? That's my money." : "Rack 'em. Unless you're done.", float(sim.time()));
    }
    m_phase = walked ? Phase::Away : Phase::Result;
    m_wait = 3.0f;
}

void BarPool::finishShot(Simulation& sim)
{
    const int shooter = m_game.turn();
    const PoolOutcome o = m_game.finishShot();
    if (!o.call.empty())
        say("", o.call, float(sim.time()));
    if (m_game.over()) {
        endGame(sim, m_game.winner(), false);
        return;
    }
    (void)shooter;
    if (m_game.turn() == 0) {
        m_phase = Phase::Aim;
        // Aim at the nearest ball we may hit, to start from.
        const PoolTable& t = m_game.table();
        float best = 1e9f;
        for (int b = 1; b < PoolTable::kBalls; ++b)
            if (m_game.legalTarget(0, b)) {
                const glm::vec2 d = t.balls()[size_t(b)].pos - t.balls()[0].pos;
                if (glm::length(d) < best) {
                    best = glm::length(d);
                    m_aim = std::atan2(-d.x, d.y);
                }
            }
        m_english = glm::vec2(0.0f);
        placeTeo(sim);
    } else {
        m_phase = Phase::Opponent;
        m_wait = 1.2f + float(hash(m_seed++) % 100u) * 0.01f;
        m_oppPlanned = false;
    }
}

void BarPool::demo(Simulation& sim, const PlaceSystem& places)
{
    m_phase = Phase::Away;
    update(sim, places, PoolInput{}, 1000, 0.0f);
    if (!m_hasTable)
        return;
    if (m_opponentName.empty())
        m_opponentName = kNames[0];
    m_demo = m_demoGame = true;
    m_stakePick = 1;
    begin(sim);
    m_demo = false;
}

void BarPool::update(Simulation& sim, const PlaceSystem& places, const PoolInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 64) // (nobody listening: muted)
        m_sounds.erase(m_sounds.begin(), m_sounds.end() - 32);
    // The table nearest Teo (a place's game room).
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasTable = false;
        float bestD = 40.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::PoolTable) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && std::abs(s.position.y - me.y) < 2.5f) {
                        bestD = d;
                        m_hasTable = true;
                        m_centre = s.position + glm::vec3(0.0f, kCloth, 0.0f);
                        const glm::vec3 fwd(std::sin(s.yaw), 0.0f, std::cos(s.yaw)), up(0.0f, 1.0f, 0.0f);
                        m_frame = glm::mat3(glm::cross(fwd, up), fwd, up);
                    }
                }
        if (!m_hasTable)
            return;
        // A fresh rack sitting there until someone plays.
        if (m_game.table().balls()[1].pos == glm::vec2(0.0f))
            m_game.start(7, 0);
    }
    const glm::vec2 local(glm::dot(me - m_centre, m_frame[0]), glm::dot(me - m_centre, m_frame[1]));
    const PoolSpec& spec = m_game.table().spec();
    const bool near = std::abs(local.x) < spec.width * 0.5f + kReach && std::abs(local.y) < spec.length * 0.5f + kReach &&
                      !sim.playerCar() && sim.player().state() == Player::State::OnFoot;
    // Who'll play: the regular standing by the table.
    Pedestrian* opp = sim.pedestrians().find(m_opponentPed);
    if (!opp || glm::length(opp->position - m_centre) > 4.0f) {
        m_opponentPed = 0;
        opp = nullptr;
        float bestD = 3.5f;
        for (const auto& pp : sim.pedestrians().people())
            if (pp->stationed && pp->state != Pedestrian::State::Down && !pp->wounds.dead) {
                const float d = glm::length(glm::vec2(pp->position.x - m_centre.x, pp->position.z - m_centre.z));
                if (d < bestD) {
                    bestD = d;
                    m_opponentPed = pp->id;
                    opp = pp.get();
                }
            }
        if (opp) {
            const uint32_t h = hash(opp->id * 2654435761u);
            m_opponentName = kNames[h % (sizeof kNames / sizeof kNames[0])];
            m_hustler = (h >> 8) % 3 == 0;
            m_gamesWithThem = 0;
        }
    }
    const float now = float(sim.time());

    switch (m_phase) {
    case Phase::Away:
        if (near && opp) {
            m_prompt = "E: play " + m_opponentName + " at pool";
            if (in.act) {
                m_phase = Phase::Offer;
                say(m_opponentName, "You want a game? What are we playing for?", now);
            }
        }
        break;
    case Phase::Offer: {
        if (!near || (!opp && !m_demoGame) || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        const int n = int(m_stakes.size());
        m_stakePick = std::clamp(m_stakePick + in.pick, 0, n - 1);
        while (m_stakePick > 0 && stake() > cash)
            --m_stakePick;
        m_prompt = "W/S: stake " + dollars(stake()) + "   E: rack 'em   F: no thanks";
        if (stake() > cash)
            m_prompt = "You can't cover " + dollars(stake()) + ".   F: no thanks";
        else if (in.act)
            begin(sim);
        break;
    }
    case Phase::Aim: {
        if (in.leave || (!opp && !m_demoGame)) {
            endGame(sim, 1, true);
            break;
        }
        PoolTable& t = m_game.table();
        if (m_game.ballInHand()) {
            // Ball in hand: WASD slides the cue ball (it can't sit on another ball), E sets it.
            glm::vec2 p = t.balls()[0].pos;
            const glm::vec2 move = in.english * (0.6f * dt);
            const glm::vec2 right = glm::vec2(std::cos(m_aim), std::sin(m_aim)), fwd(-std::sin(m_aim), std::cos(m_aim));
            const glm::vec2 to = p + right * move.x + fwd * move.y;
            if (t.clearSpot(to, 0))
                t.balls()[0].pos = to;
            m_aim += in.aim * (in.fine ? 0.12f : 1.1f) * dt;
            m_prompt = "Ball in hand: I/J/K/L move it   A/D aim   E: set it down";
            if (in.act) {
                m_game.placeCueBall(t.balls()[0].pos);
                placeTeo(sim);
            }
            break;
        }
        m_aim += in.aim * (in.fine ? 0.12f : 1.1f) * dt;
        m_english = glm::clamp(m_english + in.english * (1.2f * dt), glm::vec2(-1.0f), glm::vec2(1.0f));
        if (in.shootHeld) {
            // The bridge hand set, the stroke drawn back: power swings 0 -> 1 -> 0 over 2.4 s.
            m_charging = true;
            m_powerTime += dt;
            const float ph = std::fmod(m_powerTime, 2.4f) / 1.2f;
            m_power = ph <= 1.0f ? ph : 2.0f - ph;
        } else if (m_charging) {
            m_charging = false;
            PoolShot s;
            s.angle = m_aim;
            s.speed = 0.35f + m_power * (m_game.breaking() ? 8.0f : 6.5f);
            s.side = m_english.x;
            s.height = m_english.y;
            m_game.shoot(s);
            m_sounds.push_back({PoolSound::Kind::Cue, toWorld(t.balls()[0].pos, 0.03f), std::min(1.0f, s.speed / 6.0f)});
            m_lastEvent = 0;
            m_power = 0.0f;
            m_powerTime = 0.0f;
            m_phase = Phase::Rolling;
        } else {
            m_prompt = "A/D aim (Shift fine)   I/J/K/L english   hold Space: power   F: walk away";
        }
        break;
    }
    case Phase::Rolling: {
        const bool moving = m_game.step(dt);
        // The table's sounds: the click of the balls, the thump of a cushion, the drop and the rattle down the return.
        const PoolTable& t = m_game.table();
        for (; m_lastEvent < t.eventCount(); ++m_lastEvent) {
            const PoolEvent& e = t.events()[m_lastEvent];
            const glm::vec3 at = toWorld(t.balls()[e.a].pos, 0.03f);
            const PoolSound::Kind k = e.kind == PoolEvent::Kind::BallBall ? PoolSound::Kind::Balls
                                      : e.kind == PoolEvent::Kind::Cushion ? PoolSound::Kind::Cushion
                                                                           : PoolSound::Kind::Pocket;
            if (e.speed > 0.05f || k == PoolSound::Kind::Pocket)
                m_sounds.push_back({k, at, std::clamp(e.speed / 4.0f, 0.1f, 1.0f)});
        }
        if (!moving)
            finishShot(sim);
        break;
    }
    case Phase::Opponent: {
        if (in.leave) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (!m_oppPlanned && m_wait < 0.8f) {
            m_oppShot = m_game.plan(m_skill, m_seed = hash(m_seed));
            m_oppPlanned = true;
            moveOpponent(sim, m_oppShot.angle);
        }
        if (m_wait <= 0.0f && m_oppPlanned) {
            m_game.shoot(m_oppShot);
            m_sounds.push_back({PoolSound::Kind::Cue, toWorld(m_game.table().balls()[0].pos, 0.03f), std::min(1.0f, m_oppShot.speed / 6.0f)});
            m_lastEvent = 0;
            m_phase = Phase::Rolling;
        }
        break;
    }
    case Phase::Result:
        m_wait -= dt;
        if (!near || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_prompt = "E: another game   F: done";
        if (in.act && m_wait < 2.5f) {
            if (m_hustler && m_gamesWithThem == 1 && m_wins > 0)
                m_stakePick = std::min(m_stakePick + 1, int(m_stakes.size()) - 1); // double or nothing, near enough
            m_phase = Phase::Offer;
        }
        break;
    }
}

} // namespace sandbox::activities
