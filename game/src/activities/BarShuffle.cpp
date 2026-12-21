#include "activities/BarShuffle.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kSlowest = 0.9f, kRange = 1.9f; // the meter: 0.9 m/s (barely past the foul line) .. 2.8 (off the end)
uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
const char* kNames[] = {"Hammer", "Biscuit", "Big Lou", "Lefty Two", "Hanger", "Sawdust", "The Professor", "Wax"};
std::string dollars(int n) { return "$" + std::to_string(n); }
} // namespace

int BarShuffle::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<ShuffleSound> BarShuffle::takeSounds()
{
    std::vector<ShuffleSound> s;
    s.swap(m_sounds);
    return s;
}

float BarShuffle::powerFor3s() const
{
    return std::clamp((m_game.board().speedFor(m_game.board().spec().length - 0.08f) - kSlowest) / kRange, 0.0f, 1.0f);
}

glm::vec3 BarShuffle::toWorld(glm::vec2 p, float above) const
{
    const float L = m_game.board().spec().length;
    return m_centre + glm::vec3(0.0f, kSurface + above, 0.0f) + axis() * (p.y - L * 0.5f) + across() * p.x;
}

glm::vec3 BarShuffle::shooterSpot() const
{
    const float L = m_game.board().spec().length;
    return m_centre - axis() * (L * 0.5f + 0.45f) - across() * 0.45f;
}

void BarShuffle::say(const std::string& who, const std::string& text, float now)
{
    m_line = who.empty() ? text : who + ": " + text;
    m_lineTime = now;
}

void BarShuffle::endGame(Simulation& sim, int winner, bool walked)
{
    m_demoGame = false;
    m_cashOut += winner == 0 ? stake() : -stake();
    say(m_opponentName, winner == 0 ? "Hung it on me. Fair's fair." : walked ? "Walking out on a game? Pay up." : "Board's mine. Again?",
        float(sim.time()));
    m_phase = walked ? Phase::Away : Phase::Result;
    m_wait = 2.5f;
}

void BarShuffle::fire(Simulation& sim, int player, const ShuffleShot& s)
{
    m_game.board().shoot(player, s);
    m_events.clear();
    m_sounds.push_back({ShuffleSound::Kind::Slide, toWorld({s.x, m_game.board().spec().releaseY}, 0.01f), std::min(1.0f, s.speed / 2.4f)});
    m_phase = Phase::Sliding;
    (void)sim;
}

void BarShuffle::settled(Simulation& sim)
{
    const float now = float(sim.time());
    const int shooter = m_game.turn();
    const std::string said = m_game.afterShot();
    if (m_game.roundDone()) {
        say("", said + "     Teo " + std::to_string(m_game.score(0)) + " - " + std::to_string(m_game.score(1)) + " " + m_opponentName, now);
        if (m_game.over()) {
            endGame(sim, m_game.winner(), false);
            return;
        }
        m_phase = Phase::Tally;
        m_wait = 3.0f;
        return;
    }
    (void)shooter;
    m_phase = m_game.turn() == 0 ? Phase::Aim : Phase::Opponent;
    m_wait = m_game.turn() == 0 ? 0.4f : 1.6f;
}

void BarShuffle::demo(Simulation& sim, const PlaceSystem& places)
{
    m_phase = Phase::Away;
    update(sim, places, ShuffleInput{}, 1000, 0.0f);
    if (!m_hasBoard)
        return;
    if (m_opponentName.empty())
        m_opponentName = kNames[0];
    m_demoGame = true;
    m_pick = 1;
    m_skill = 0.6f;
    m_game.start(1);
    // The house has two down already: one in the 2s, one short in the 1s, and Teo to shoot.
    const float L = m_game.board().spec().length;
    m_game.board().weights() = {{{0.06f, L - 0.22f}, {}, 1, true, false}, {{-0.1f, L - 0.9f}, {}, 0, true, false},
                                {{-0.04f, L - 0.5f}, {}, 1, true, false}};
    // (as if three shots are gone: house, Teo, house)
    m_game.afterShot();
    m_game.afterShot();
    m_game.afterShot();
    m_aim = {0.0f, 0.0f, 0.0f};
    m_phase = Phase::Aim;
    const glm::vec3 at = shooterSpot();
    const glm::vec3 a = axis();
    sim.dropPlayerAt(at.x, at.z, std::atan2(a.x, a.z));
}

void BarShuffle::update(Simulation& sim, const PlaceSystem& places, const ShuffleInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 32)
        m_sounds.clear();
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasBoard = false;
        float bestD = 30.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::Shuffleboard) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && std::abs(s.position.y - me.y) < 2.5f) {
                        bestD = d;
                        m_hasBoard = true;
                        m_centre = s.position;
                        m_axis = glm::vec3(std::sin(s.yaw), 0.0f, std::cos(s.yaw));
                        m_right = glm::cross(m_axis, glm::vec3(0.0f, 1.0f, 0.0f));
                    }
                }
        if (!m_hasBoard)
            return;
    }
    const float now = float(sim.time());
    const float L = m_game.board().spec().length;
    // Near either end of the board (or anywhere along it while a game's on).
    const glm::vec3 rel = me - m_centre;
    const float along = std::abs(glm::dot(rel, m_axis)), side = std::abs(glm::dot(rel, m_right));
    const bool near = !sim.playerCar() && sim.player().state() == Player::State::OnFoot &&
                      (playing() ? along < L * 0.5f + 2.0f && side < 2.5f : along > L * 0.5f - 1.0f && along < L * 0.5f + 1.6f && side < 1.6f);
    Pedestrian* opp = sim.pedestrians().find(m_opponentPed);
    if (!opp || glm::length(opp->position - m_centre) > L * 0.5f + 3.0f) {
        m_opponentPed = 0;
        opp = nullptr;
        float bestD = L * 0.5f + 2.5f;
        for (const auto& pp : sim.pedestrians().people())
            if (pp->stationed && !pp->wounds.dead) {
                const glm::vec3 r = pp->position - m_centre;
                if (std::abs(glm::dot(r, m_right)) > 1.6f)
                    continue;
                const float d = std::abs(glm::dot(r, m_axis));
                if (d < bestD) {
                    bestD = d;
                    m_opponentPed = pp->id;
                    opp = pp.get();
                }
            }
        if (opp)
            m_opponentName = kNames[hash(opp->id * 7919u) % (sizeof kNames / sizeof kNames[0])];
    }

    if (m_phase == Phase::Sliding) {
        m_events.clear();
        m_game.board().step(dt, &m_events);
        for (const ShuffleEvent& e : m_events) {
            if (e.kind == ShuffleEvent::Clack)
                m_sounds.push_back({ShuffleSound::Kind::Clack, toWorld(e.at, 0.01f), std::clamp(e.strength / 1.5f, 0.1f, 1.0f)});
            else if (e.kind == ShuffleEvent::Drop)
                m_sounds.push_back({ShuffleSound::Kind::Gutter, toWorld(e.at, -0.06f), 0.8f});
        }
        if (!m_game.board().moving()) {
            m_wait -= dt;
            if (m_wait <= -0.6f)
                settled(sim);
        } else {
            m_wait = 0.0f;
        }
        return;
    }

    switch (m_phase) {
    case Phase::Away:
        if (near && opp) {
            m_prompt = "E: play " + m_opponentName + " at shuffleboard (to 15)";
            if (in.act) {
                m_phase = Phase::Offer;
                say(m_opponentName, "Four weights, first to fifteen. What are we playing for?", now);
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
                                  : "W/S: stake " + dollars(stake()) + "   E: lag for the hammer   F: no thanks";
        if (in.act && stake() <= cash) {
            const float skills[] = {0.3f, 0.5f, 0.7f, 0.9f};
            m_skill = skills[size_t(m_pick)];
            m_seed = hash(m_seed + uint32_t(now * 10.0f));
            // The lag: the one who lags shorter shoots first, the other has the hammer.
            m_game.start(int(m_seed & 1u));
            m_aim = {0.0f, 0.0f, 0.0f};
            m_phase = m_game.turn() == 0 ? Phase::Aim : Phase::Opponent;
            m_wait = 1.5f;
            say(m_opponentName, m_game.turn() == 0 ? "You're short. You're up, I've got the hammer." : "I'm short. I'll go.", now);
        }
        break;
    case Phase::Aim: {
        if (in.leave || (!opp && !m_demoGame)) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        const ShuffleSpec& sp = m_game.board().spec();
        const float lane = sp.width * 0.5f - sp.radius;
        m_aim.x = std::clamp(m_aim.x + in.move.x * 0.12f * dt, -lane, lane);
        m_aim.angle = std::clamp(m_aim.angle - in.move.y * 0.02f * dt, -0.03f, 0.03f);
        m_prompt = "A/D lane   W/S line   hold Space: swing, let go to slide   F: walk away";
        if (in.shoot && m_wait <= 0.0f) {
            // The arm swings back and through: the meter runs up and down over 2 s.
            m_charging = true;
            m_powerTime += dt;
            const float ph = std::fmod(m_powerTime, 2.0f);
            m_power = ph <= 1.0f ? ph : 2.0f - ph;
        } else if (m_charging) {
            m_charging = false;
            ShuffleShot s = m_aim;
            s.speed = kSlowest + m_power * kRange;
            fire(sim, 0, ShuffleGame::wobble(s, 0.85f, m_seed = hash(m_seed)));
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
            const ShuffleShot plan = m_game.plan(m_skill, m_seed);
            fire(sim, 1, ShuffleGame::wobble(plan, m_skill, hash(m_seed ^ 0x51u)));
        }
        break;
    case Phase::Tally:
        if (in.leave) {
            endGame(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_wait <= 0.0f) {
            m_game.nextRound(); // the weights come back; down to the other end
            m_phase = m_game.turn() == 0 ? Phase::Aim : Phase::Opponent;
            m_wait = 1.5f;
            m_aim = {0.0f, 0.0f, 0.0f};
            say(m_opponentName, "Other end.", now);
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
    case Phase::Sliding: break;
    }
}

} // namespace sandbox::activities
