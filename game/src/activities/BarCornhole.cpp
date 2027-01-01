#include "activities/BarCornhole.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
const char* kNames[] = {"Airmail", "Slider", "Bags Bianca", "Four-Bagger", "Dirty Dave", "Cornstar", "The Blocker", "Woody"};
std::string dollars(int n) { return "$" + std::to_string(n); }
} // namespace

int BarCornhole::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<CornholeSound> BarCornhole::takeSounds()
{
    std::vector<CornholeSound> s;
    s.swap(m_sounds);
    return s;
}

glm::vec3 BarCornhole::toWorld(const glm::vec3& p) const
{
    const float D = m_game.board().spec().distance;
    return m_centre + axis() * (p.z - D * 0.5f) + across() * p.x + glm::vec3(0.0f, p.y, 0.0f);
}

void BarCornhole::say(const std::string& who, const std::string& text, float now)
{
    m_line = who.empty() ? text : who + ": " + text;
    m_lineTime = now;
}

void BarCornhole::endGame(Simulation& sim, int winner, bool walked)
{
    m_demoGame = false;
    m_cashOut += winner == 0 ? stake() : -stake();
    say(m_opponentName, winner == 0 ? "Twenty-one. You can throw, I'll give you that." : walked ? "Walking off mid-game? Pay up." : "That's game. Run it back?",
        float(sim.time()));
    m_phase = walked ? Phase::Away : Phase::Result;
    m_wait = 2.5f;
}

void BarCornhole::fire(int player, const CornholeThrow& t)
{
    CornholeThrow c = t;
    c.release = (player == 0 ? 0.45f : -0.45f); // the pitcher's boxes either side of the board
    m_game.board().toss(player, c);
    m_flight = 0.0f;
    m_phase = Phase::Flying;
}

void BarCornhole::settled(Simulation& sim)
{
    const float now = float(sim.time());
    const std::string said = m_game.afterThrow();
    if (m_game.inningDone()) {
        say("", said + "     Teo " + std::to_string(m_game.score(0)) + " - " + std::to_string(m_game.score(1)) + " " + m_opponentName, now);
        if (m_game.over()) {
            endGame(sim, m_game.winner(), false);
            return;
        }
        m_phase = Phase::Tally;
        m_wait = 3.0f;
        return;
    }
    m_phase = m_game.turn() == 0 ? Phase::Aim : Phase::Opponent;
    m_wait = m_game.turn() == 0 ? 0.4f : 1.4f;
}

void BarCornhole::demo(Simulation& sim, const PlaceSystem& places)
{
    m_phase = Phase::Away;
    update(sim, places, CornholeInput{}, 1000, 0.0f);
    if (!m_hasLane)
        return;
    if (m_opponentName.empty())
        m_opponentName = kNames[0];
    m_demoGame = true;
    m_pick = 1;
    m_skill = 0.6f;
    m_game.start(1);
    // The regular's first bag sits a foot short of the hole: a blocker. Teo to throw.
    Bag b;
    b.player = 1;
    b.deck = m_game.board().hole() - glm::vec2(0.03f, 0.3f);
    b.state = Bag::State::Resting;
    m_game.board().bags().push_back(b);
    m_game.afterThrow();
    m_aim = {0.0f, m_game.board().hole().y - 0.35f, 0.62f, true};
    m_phase = Phase::Aim;
    const glm::vec3 at = toWorld({0.6f, 0.0f, -0.3f});
    sim.dropPlayerAt(at.x, at.z, std::atan2(axis().x, axis().z));
}

void BarCornhole::update(Simulation& sim, const PlaceSystem& places, const CornholeInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 32)
        m_sounds.clear();
    const glm::vec3 me = sim.player().feet();
    const CornholeSpec& sp = m_game.board().spec();
    if (m_phase == Phase::Away) {
        m_hasLane = false;
        float bestD = 30.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::Cornhole) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && std::abs(s.position.y - me.y) < 2.5f) {
                        bestD = d;
                        m_hasLane = true;
                        m_centre = s.position;
                        m_axis = glm::vec3(std::sin(s.yaw), 0.0f, std::cos(s.yaw));
                        m_right = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), m_axis); // (so across, up, along is a true rotation)
                    }
                }
        if (!m_hasLane)
            return;
    }
    const float now = float(sim.time());
    const float half = sp.distance * 0.5f + sp.boardLength;
    const glm::vec3 rel = me - m_centre;
    const float along = std::abs(glm::dot(rel, m_axis)), side = std::abs(glm::dot(rel, m_right));
    const bool onFoot = !sim.playerCar() && sim.player().state() == Player::State::OnFoot;
    // At the near end of the lane (either end before a game), or anywhere by it during one.
    const bool near = onFoot && side < 2.0f && (playing() ? along < half + 2.0f : along > sp.distance * 0.5f - 1.0f && along < half + 1.5f);
    Pedestrian* opp = sim.pedestrians().find(m_opponentPed);
    if (!opp || glm::length(opp->position - m_centre) > half + 4.0f) {
        m_opponentPed = 0;
        opp = nullptr;
        float bestD = half + 3.0f;
        for (const auto& pp : sim.pedestrians().people())
            if (pp->stationed && !pp->wounds.dead) {
                const glm::vec3 r = pp->position - m_centre;
                if (std::abs(glm::dot(r, m_right)) > 1.5f)
                    continue;
                const float d = std::abs(glm::dot(r, m_axis));
                if (d < bestD) {
                    bestD = d;
                    m_opponentPed = pp->id;
                    opp = pp.get();
                }
            }
        if (opp)
            m_opponentName = kNames[hash(opp->id * 2246822519u) % (sizeof kNames / sizeof kNames[0])];
    }

    if (m_phase == Phase::Flying) {
        m_flight += dt;
        m_events.clear();
        m_game.board().step(dt, &m_events);
        for (const CornholeEvent& e : m_events) {
            const glm::vec3 at = toWorld(e.at);
            switch (e.kind) {
            case CornholeEvent::Land:
            case CornholeEvent::Thud: m_sounds.push_back({CornholeSound::Kind::Board, at, std::clamp(e.strength / 4.0f, 0.15f, 1.0f)}); break;
            case CornholeEvent::Hole: m_sounds.push_back({CornholeSound::Kind::Hole, at, 1.0f}); break;
            case CornholeEvent::Ground: m_sounds.push_back({CornholeSound::Kind::Ground, at, std::clamp(e.strength / 6.0f, 0.2f, 1.0f)}); break;
            }
        }
        if (!m_game.board().moving()) {
            m_wait -= dt;
            if (m_wait <= -0.8f)
                settled(sim);
        } else {
            m_wait = 0.0f;
        }
        return;
    }

    switch (m_phase) {
    case Phase::Away:
        if (near && opp) {
            m_prompt = "E: play " + m_opponentName + " at bags (to 21)";
            if (in.act) {
                m_phase = Phase::Offer;
                say(m_opponentName, "Singles, cancellation, twenty-one. What's it worth?", now);
            }
        }
        break;
    case Phase::Offer:
        if (!near || (!opp && !m_demoGame) || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_pick = std::clamp(m_pick + in.pick, 0, int(m_stakes.size()) - 1);
        while (m_pick > 0 && stake() > cash)
            --m_pick;
        m_prompt = stake() > cash ? "You can't cover " + dollars(stake()) + ".   F: no thanks"
                                  : "W/S: stake " + dollars(stake()) + "   E: flip for first toss   F: no thanks";
        if (in.act && stake() <= cash) {
            const float skills[] = {0.35f, 0.55f, 0.75f, 0.9f};
            m_skill = skills[size_t(m_pick)];
            m_seed = hash(m_seed + uint32_t(now * 10.0f));
            m_game.start(int(m_seed & 1u));
            m_aim = {0.0f, m_game.board().hole().y - 0.35f, 0.62f, true};
            m_phase = m_game.turn() == 0 ? Phase::Aim : Phase::Opponent;
            m_wait = 1.5f;
            say(m_opponentName, m_game.turn() == 0 ? "Heads. You're up." : "Tails. Mine.", now);
        }
        break;
    case Phase::Aim: {
        if (in.leave || (!opp && !m_demoGame)) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        m_aim.x = std::clamp(m_aim.x + in.move.x * 0.4f * dt, -sp.boardWidth * 0.5f, sp.boardWidth * 0.5f);
        m_aim.s = std::clamp(m_aim.s + in.move.y * 0.6f * dt, -0.3f, sp.boardLength + 0.3f);
        if (in.lob)
            m_aim.arc = m_aim.arc < 0.8f ? 1.05f : 0.62f;
        if (in.flip)
            m_aim.slick = !m_aim.slick;
        m_prompt = std::string("A/D/W/S aim   Q: ") + (m_aim.arc < 0.8f ? "slide" : "airmail") + "   R: " + (m_aim.slick ? "slick" : "sticky") +
                   " side down   hold Space: swing, let go at the top   F: walk away";
        if (in.toss && m_wait <= 0.0f) {
            m_charging = true;
            m_powerTime += dt;
            const float ph = std::fmod(m_powerTime, 1.6f) / 0.8f;
            m_power = ph <= 1.0f ? ph : 2.0f - ph;
        } else if (m_charging) {
            m_charging = false;
            // Let go at the top and it goes where it's aimed; early is short, and late (past the top, the meter on its
            // way down) too: the arm is already through.
            CornholeThrow t = m_aim;
            t.s -= (1.0f - m_power) * 1.4f;
            fire(0, CornholeGame::wobble(t, 0.85f, m_seed = hash(m_seed)));
            m_power = m_powerTime = 0.0f;
        }
        break;
    }
    case Phase::Opponent:
        if (in.leave) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_wait <= 0.0f) {
            m_seed = hash(m_seed);
            const CornholeThrow plan = m_game.plan(m_skill, m_seed);
            fire(1, CornholeGame::wobble(plan, m_skill, hash(m_seed ^ 0x77u)));
        }
        break;
    case Phase::Tally:
        if (in.leave) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_wait <= 0.0f) {
            m_game.nextInning(); // pick up the bags, walk down, throw back the other way
            m_phase = m_game.turn() == 0 ? Phase::Aim : Phase::Opponent;
            m_wait = 1.5f;
            m_aim = {0.0f, m_game.board().hole().y - 0.35f, m_aim.arc, m_aim.slick};
            say(m_opponentName, "Your bags. Other end.", now);
        }
        break;
    case Phase::Result:
        m_wait -= dt;
        if (!near || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_prompt = "E: another game   F: done";
        if (in.act && m_wait <= 0.0f)
            m_phase = Phase::Offer;
        break;
    case Phase::Flying: break;
    }
}

} // namespace sandbox::activities
