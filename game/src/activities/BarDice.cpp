#include "activities/BarDice.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
constexpr float kBarTop = 1.1f;      // the tavern's counter top
constexpr float kDayLength = 2880.0f; // a game day (120 s a game hour)
uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
std::string dollars(int n) { return "$" + std::to_string(n); }
const char* kCount[] = {"no", "one", "two", "three", "four", "five"};
} // namespace

std::string DiceRank::name() const
{
    if (count <= 1)
        return "nothing";
    const std::string what = face == 7 ? "aces" : std::to_string(face) + "s";
    return std::string(kCount[std::clamp(count, 0, 5)]) + " " + what;
}

DiceRank rankHand(const DiceHand& d)
{
    int n[8] = {};
    for (int v : d)
        ++n[v];
    DiceRank best{n[1], 7}; // natural aces
    for (int f = 2; f <= 6; ++f) {
        const DiceRank r{n[f] + n[1], f};
        if (best < r)
            best = r;
    }
    return best;
}

uint8_t diceKeep(const DiceHand& d)
{
    // Go for the number with the most (aces counted in), the higher on a tie; keep those and the aces.
    const DiceRank r = rankHand(d);
    uint8_t keep = 0;
    for (int k = 0; k < 5; ++k)
        if (d[size_t(k)] == 1 || (r.face != 7 && d[size_t(k)] == r.face))
            keep |= uint8_t(1u << k);
    if (r.count <= 1) { // nothing at all: keep the highest die and go again
        int hi = 0;
        for (int k = 1; k < 5; ++k)
            if (d[size_t(k)] > d[size_t(hi)])
                hi = k;
        keep = uint8_t(1u << hi);
    }
    return keep;
}

bool diceStand(const DiceHand& d, int shakes, int limit, const DiceRank& beat, int beatShakes)
{
    if (shakes >= limit)
        return true;
    const DiceRank r = rankHand(d);
    if (beat.count > 0) // shooting second: stand once it's won
        return beat < r || (r == beat && shakes < beatShakes);
    // Shooting first: a big hand early is worth keeping the other to fewer shakes.
    return r.count >= 4 || (r.count == 3 && r.face >= 5 && shakes >= 2);
}

int BarDice::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<DiceSound> BarDice::takeSounds()
{
    std::vector<DiceSound> s;
    s.swap(m_sounds);
    return s;
}

glm::vec3 BarDice::diePosition(int k) const
{
    return m_counter + glm::vec3(0.0f, kBarTop, 0.0f) + m_across * (float(k - 2) * 0.03f) + m_out * 0.05f;
}

int BarDice::dayOf(const Simulation& sim) const { return int(sim.time() / kDayLength); }

void BarDice::say(const std::string& who, const std::string& text, float now)
{
    m_line = who.empty() ? text : who + ": " + text;
    m_lineTime = now;
}

void BarDice::shakeCup(Simulation& sim)
{
    // Shaken, slammed mouth-down on the bar, lifted: what's under it is whatever it is.
    for (int k = 0; k < 5; ++k)
        if (!(m_held & (1u << k)))
            m_dice[size_t(k)] = int((m_seed = hash(m_seed + uint32_t(k) * 977u)) % 6u) + 1;
    m_locked = m_held;
    ++m_shakes;
    m_cupTime = 0.9f;
    m_sounds.push_back({DiceSound::Kind::Shake, diePosition(2) + glm::vec3(0.0f, 0.25f, 0.0f)});
    m_sounds.push_back({DiceSound::Kind::Slam, diePosition(2)});
    (void)sim;
}

void BarDice::startHand(Simulation& sim)
{
    m_shooter = m_firstShooter;
    m_target = {};
    m_targetShakes = 0;
    m_limit = 3;
    m_shakes = 0;
    m_held = m_locked = 0;
    m_phase = m_shooter == 0 ? Phase::Teo : Phase::House;
    m_wait = 1.2f;
    say("Bartender", m_shooter == 0 ? "You're up. Three shakes." : "I'll go first.", float(sim.time()));
}

void BarDice::endTurn(Simulation& sim)
{
    const float now = float(sim.time());
    const DiceRank r = rankHand(m_dice);
    if (m_shooter == m_firstShooter) {
        m_target = r;
        m_targetShakes = m_shakes;
        m_limit = m_shakes; // the first shooter's shakes are the limit
        say(m_shooter == 0 ? "Teo" : "Bartender", r.name() + " in " + std::to_string(m_shakes), now);
        m_shooter = 1 - m_shooter;
        m_shakes = 0;
        m_held = m_locked = 0;
        m_phase = m_shooter == 0 ? Phase::Teo : Phase::House;
        m_wait = 1.6f;
        return;
    }
    // The second shooter's done: who takes the hand.
    int winner = -1;
    if (m_target < r || (r == m_target && m_shakes < m_targetShakes))
        winner = m_shooter;
    else if (r < m_target || m_shakes > m_targetShakes)
        winner = 1 - m_shooter;
    if (winner >= 0) {
        ++m_hands[size_t(winner)];
        say("", r.name() + " in " + std::to_string(m_shakes) + ". " + (winner == 0 ? "Teo takes the hand." : "The house takes the hand."), now);
        m_firstShooter = 1 - winner; // the loser of a hand leads the next
    } else {
        say("Bartender", "Same hand, same shakes. Shoot it again.", now);
    }
    if (m_hands[0] >= 2 || m_hands[1] >= 2) {
        endMatch(sim, m_hands[0] >= 2 ? 0 : 1, false);
        return;
    }
    m_phase = Phase::HandOver;
    m_wait = 2.5f;
}

void BarDice::endMatch(Simulation& sim, int winner, bool walked)
{
    m_demoGame = false;
    m_cashOut += winner == 0 ? stake() : -stake();
    say("Bartender", winner == 0 ? "Two out of three. It's yours." : walked ? "Walking off? That's mine, then." : "House wins. Another?",
        float(sim.time()));
    m_phase = walked ? Phase::Away : Phase::Result;
    m_wait = 2.0f;
}

void BarDice::demo(Simulation& sim, const PlaceSystem& places)
{
    m_phase = Phase::Away;
    update(sim, places, BarDiceInput{}, 1000, 0.0f);
    if (!m_hasCounter)
        return;
    m_demoGame = true;
    m_pick = 1;
    m_hands = {0, 0};
    m_firstShooter = 0;
    startHand(sim);
    m_dice = {6, 1, 6, 3, 2};
    m_shakes = 1;
    m_held = m_locked = 0;
    const glm::vec3 seat = m_counter + m_out * 0.65f;
    sim.dropPlayerAt(seat.x, seat.z, std::atan2(-m_out.x, -m_out.z));
}

void BarDice::update(Simulation& sim, const PlaceSystem& places, const BarDiceInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 16)
        m_sounds.clear();
    m_cupTime = std::max(0.0f, m_cupTime - dt);
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        // The till on the bar: the bartender behind it, the counter between.
        m_hasCounter = false;
        float bestD = 30.0f;
        for (const PlaceState& p : places.places()) {
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::BarDice) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && std::abs(s.position.y - me.y) < 2.5f) {
                        bestD = d;
                        m_hasCounter = true;
                        // The spot is the stool's place, facing the bar: the dice go on the top in front of it.
                        m_out = glm::vec3(-std::sin(s.yaw), 0.0f, -std::cos(s.yaw));
                        m_counter = s.position - m_out * 0.65f;
                        m_across = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), m_out); // Teo's right, so die 1 is on his left
                    }
                }
        }
        if (!m_hasCounter)
            return;
    }
    const float now = float(sim.time());
    const bool near = glm::length(glm::vec2(me.x - m_counter.x, me.z - m_counter.z)) < 1.6f && !sim.playerCar() &&
                      sim.player().state() == Player::State::OnFoot;
    // The bartender: the staff member behind the counter here.
    bool barkeep = m_demoGame;
    for (const auto& pp : sim.pedestrians().people())
        if (pp->stationed && !pp->wounds.dead && glm::length(glm::vec2(pp->position.x - m_counter.x, pp->position.z - m_counter.z)) < 3.0f)
            barkeep = true;
    if (m_potDay < 0) {
        // The pot: what's built up since somebody last hit it (seeded by the day, grows a few dollars an hour).
        m_potDay = dayOf(sim);
        m_pot = 100 + int(hash(uint32_t(m_potDay) * 2654435761u) % 400u);
    } else if (dayOf(sim) != m_potDay) {
        m_pot += 20 + int(hash(uint32_t(m_potDay)) % 30u) * (dayOf(sim) - m_potDay); // the regulars' losing shakes
        m_potDay = dayOf(sim);
    }

    switch (m_phase) {
    case Phase::Away:
        if (near && barkeep) {
            m_prompt = "E: bar dice with the bartender   Q: Shake of the Day (" + dollars(m_pot) + " pot)";
            if (in.act) {
                m_phase = Phase::Offer;
                say("Bartender", "Horses? Best two of three. What for?", now);
            } else if (in.shakeOfDay) {
                if (m_lastShakeDay == dayOf(sim)) {
                    say("Bartender", "One shake a day, pal. Come back tomorrow.", now);
                } else if (cash < 1) {
                    say("Bartender", "It's a buck.", now);
                } else {
                    m_lastShakeDay = dayOf(sim);
                    m_cashOut -= 1;
                    m_held = m_locked = 0;
                    m_shakes = 0;
                    shakeCup(sim);
                    int n[7] = {};
                    for (int v : m_dice)
                        ++n[v];
                    bool five = false;
                    for (int f = 1; f <= 6; ++f)
                        five = five || n[f] == 5;
                    if (five) {
                        m_cashOut += m_pot;
                        say("Bartender", "FIVE OF A KIND! Ring the bell! " + dollars(m_pot) + "!", now);
                        m_pot = 100;
                    } else {
                        m_pot += 1;
                        say("Bartender", "Nope. Pot's " + dollars(m_pot) + " now.", now);
                    }
                    m_phase = Phase::ShakeOfDay;
                    m_wait = 3.0f;
                }
            }
        }
        break;
    case Phase::ShakeOfDay:
        m_wait -= dt;
        if (m_wait <= 0.0f || !near)
            m_phase = Phase::Away;
        break;
    case Phase::Offer:
        if (!near || (!barkeep && !m_demoGame) || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_pick = std::clamp(m_pick + in.pick, 0, int(m_stakes.size()) - 1);
        while (m_pick > 0 && stake() > cash)
            --m_pick;
        m_prompt = stake() > cash ? "You can't cover " + dollars(stake()) + ".   F: no thanks"
                                  : "W/S: stake " + dollars(stake()) + "   E: shake for who goes first   F: no thanks";
        if (in.act && stake() <= cash) {
            m_hands = {0, 0};
            m_seed = hash(m_seed + uint32_t(now * 10.0f));
            m_firstShooter = int(m_seed & 1u);
            startHand(sim);
        }
        break;
    case Phase::Teo: {
        if (in.leave) {
            endMatch(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_shakes > 0 && in.toggle >= 0 && in.toggle < 5 && !(m_locked & (1u << in.toggle)))
            m_held ^= uint8_t(1u << in.toggle);
        m_prompt = m_shakes == 0 ? "Space: shake" : "1-5: set dice aside   Space: shake again (" + std::to_string(m_limit - m_shakes) + " left)   Enter: stand";
        if (m_wait > 0.0f || cupDown())
            break;
        if (in.shake && m_shakes < m_limit && m_held != 0x1F)
            shakeCup(sim);
        else if ((in.stand && m_shakes > 0) || (m_shakes >= m_limit && m_cupTime <= 0.0f))
            endTurn(sim);
        break;
    }
    case Phase::House:
        if (in.leave) {
            endMatch(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_wait > 0.0f || cupDown())
            break;
        if (m_shakes > 0 && diceStand(m_dice, m_shakes, m_limit, m_target, m_targetShakes)) {
            endTurn(sim);
        } else {
            m_held = m_shakes > 0 ? diceKeep(m_dice) : 0;
            shakeCup(sim);
            m_wait = 1.1f;
        }
        break;
    case Phase::HandOver:
        if (in.leave) {
            endMatch(sim, 1, true);
            break;
        }
        m_wait -= dt;
        if (m_wait <= 0.0f)
            startHand(sim);
        break;
    case Phase::Result:
        m_wait -= dt;
        if (!near || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_prompt = "E: another round   F: done";
        if (in.act && m_wait <= 0.0f)
            m_phase = Phase::Offer;
        break;
    }
}

} // namespace sandbox::activities
