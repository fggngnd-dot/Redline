#include "activities/BarDarts.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kOche = 2.37f;   // 7' 9.25" from the face
constexpr float kHeight = 1.73f; // 5' 8" to the bull
uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
const char* kNames[] = {"Arrows", "Tungsten", "Double Top", "Oche", "Shanghai", "Bed-and-Breakfast", "Madhouse", "Robin Hood"};
std::string dollars(int n) { return "$" + std::to_string(n); }
} // namespace

int BarDarts::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<glm::vec3> BarDarts::takeThuds()
{
    std::vector<glm::vec3> t;
    t.swap(m_thuds);
    return t;
}

void BarDarts::say(const std::string& who, const std::string& text, float now)
{
    m_line = who.empty() ? text : who + ": " + text;
    m_lineTime = now;
}

void BarDarts::endGame(Simulation& sim, int winner, bool walked)
{
    m_demoGame = false;
    m_cashOut += winner == 0 ? stake() : -stake();
    say(m_opponentName, winner == 0 ? "Good darts. Here." : walked ? "Leaving? You owe me." : "Unlucky. Again?", float(sim.time()));
    m_phase = walked ? Phase::Away : Phase::Result;
    m_wait = 2.5f;
}

void BarDarts::land(Simulation& sim, glm::vec2 at)
{
    const int thrower = m_game.turn();
    if (m_game.dartInVisit() == 0) // a new visit: last visit's darts come out
        m_darts.clear();
    m_darts.push_back({at, thrower, 0.0f});
    m_thuds.push_back(onBoard(at));
    const std::string said = m_game.throwDart(scoreAt(at));
    say(thrower == 0 ? "" : m_opponentName, said + "   " + std::to_string(m_game.remaining(thrower)) + " left", float(sim.time()));
    if (m_game.over()) {
        endGame(sim, m_game.winner(), false);
        return;
    }
    m_phase = m_game.turn() == 0 ? Phase::Throw : Phase::Opponent;
    m_wait = m_game.turn() == thrower ? 0.9f : 2.0f; // pulling the darts out before the next visit
}

void BarDarts::demo(Simulation& sim, const PlaceSystem& places)
{
    m_phase = Phase::Away;
    update(sim, places, DartsInput{}, 1000, 0.0f);
    if (!m_hasBoard)
        return;
    if (m_opponentName.empty())
        m_opponentName = kNames[0];
    m_demoGame = true;
    m_pick = 1;
    m_game.start(0);
    m_darts.clear();
    m_phase = Phase::Throw;
    m_aim = aimPoint(20, 3);
    sim.dropPlayerAt(m_oche.x, m_oche.z, std::atan2(m_frame[2].x * -1.0f, m_frame[2].z * -1.0f));
}

void BarDarts::update(Simulation& sim, const PlaceSystem& places, const DartsInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_thuds.size() > 32)
        m_thuds.clear();
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasBoard = false;
        float bestD = 30.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::Dartboard) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && std::abs(s.position.y - me.y) < 2.5f) {
                        bestD = d;
                        m_hasBoard = true;
                        const glm::vec3 toBoard(std::sin(s.yaw), 0.0f, std::cos(s.yaw)), up(0.0f, 1.0f, 0.0f);
                        m_oche = s.position;
                        m_board = s.position + toBoard * kOche + up * kHeight;
                        // The face: right, up, and out toward the thrower.
                        m_frame = glm::mat3(glm::cross(toBoard, up), up, -toBoard);
                    }
                }
        if (!m_hasBoard)
            return;
    }
    const float now = float(sim.time());
    const bool near = glm::length(glm::vec2(me.x - m_oche.x, me.z - m_oche.z)) < 1.6f && !sim.playerCar() &&
                      sim.player().state() == Player::State::OnFoot;
    Pedestrian* opp = sim.pedestrians().find(m_opponentPed);
    if (!opp || glm::length(opp->position - m_oche) > 3.5f) {
        m_opponentPed = 0;
        opp = nullptr;
        float bestD = 3.0f;
        for (const auto& pp : sim.pedestrians().people())
            if (pp->stationed && !pp->wounds.dead) {
                const float d = glm::length(glm::vec2(pp->position.x - m_oche.x, pp->position.z - m_oche.z));
                if (d < bestD) {
                    bestD = d;
                    m_opponentPed = pp->id;
                    opp = pp.get();
                }
            }
        if (opp)
            m_opponentName = kNames[hash(opp->id * 40503u) % (sizeof kNames / sizeof kNames[0])];
    }
    for (StuckDart& d : m_darts)
        d.flight += dt;

    switch (m_phase) {
    case Phase::Away:
        if (near && opp) {
            m_prompt = "E: play " + m_opponentName + " at darts (301)";
            if (in.act) {
                m_phase = Phase::Offer;
                say(m_opponentName, "Three-oh-one, double out. For how much?", now);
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
                                  : "W/S: stake " + dollars(stake()) + "   E: throw for the middle   F: no thanks";
        if (in.act && stake() <= cash) {
            const float scatters[] = {0.032f, 0.024f, 0.016f, 0.011f};
            m_oppScatter = scatters[size_t(m_pick)];
            m_seed = hash(m_seed + uint32_t(now * 10.0f));
            m_game.start(int(m_seed & 1u));
            m_darts.clear();
            m_aim = aimPoint(20, 3);
            m_phase = m_game.turn() == 0 ? Phase::Throw : Phase::Opponent;
            m_wait = 1.5f;
            say(m_opponentName, m_game.turn() == 0 ? "You're closer to the bull. You throw first." : "Mine's closer. I'm off.", now);
        }
        break;
    case Phase::Throw: {
        if (in.leave || (!opp && !m_demoGame)) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        // The hand drifts: a slow figure of eight (the pulse and the breath), held still a moment with Shift.
        m_swayTime += dt;
        m_steady = in.steady ? std::min(m_steady + dt, 2.5f) : std::max(m_steady - dt * 2.0f, 0.0f);
        const float hold = in.steady && m_steady < 1.8f ? 0.3f : 1.0f; // (held too long, it starts to shake)
        const float amp = (0.010f + 0.004f * float(m_pick)) * hold * (m_steady >= 1.8f ? 1.8f : 1.0f);
        m_sway = amp * glm::vec2(std::sin(m_swayTime * 1.3f), std::sin(m_swayTime * 2.1f + 0.7f));
        m_aim = glm::clamp(m_aim + in.move * (0.12f * dt), glm::vec2(-0.2f), glm::vec2(0.2f));
        m_prompt = "A/D/W/S aim   hold Shift: steady   Space: throw   F: walk away";
        if (in.throwDart && m_wait <= 0.0f) {
            // Release: the reticle plus a little scatter from the release itself (~8 mm, a decent pub thrower).
            land(sim, DartsGame::scatterThrow(reticle(), 0.008f, m_seed = hash(m_seed)));
        }
        break;
    }
    case Phase::Opponent: {
        if (in.leave) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_wait <= 0.0f) {
            DartHit target;
            const glm::vec2 aim = DartsGame::plan(m_game.remaining(1), m_game.dartInVisit(), target);
            land(sim, DartsGame::scatterThrow(aim, m_oppScatter, m_seed = hash(m_seed)));
        }
        break;
    }
    case Phase::Result:
        m_wait -= dt;
        if (!near || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_prompt = "E: another leg   F: done";
        if (in.act && m_wait <= 0.0f)
            m_phase = Phase::Offer;
        break;
    }
}

} // namespace sandbox::activities
