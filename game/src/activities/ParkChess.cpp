#include "activities/ParkChess.h"

#include "Pedestrians.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <chrono>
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
std::string dollars(int n) { return "$" + std::to_string(n); }

const Hustler kHustlers[] = {
    {"The Deacon", 3, 0.06f, {20, 50, 100}, "Sit, sit. Five minutes a side. Twenty to play, or are we just praying?", 1.0f},
    {"Pockets", 2, 0.18f, {5, 10, 20}, "You play? Course you play. Everybody plays. Ten bucks, five minutes.", 1.3f},
    {"Slow Walt", 3, 0.12f, {10, 20, 50}, "They call me Slow Walt. You'll find out why. Actually, you won't.", 1.7f},
    {"Two-Bit", 1, 0.30f, {2, 5, 10}, "Two bucks? Five? I'm not picky. I'm still learning, honest.", 0.8f},
    {"Professor Lakeshore", 4, 0.03f, {50, 100, 200}, "Fifty a game. No checks, no take-backs, no crying at my table.", 0.9f},
    {"Tap-Tap", 2, 0.10f, {5, 20, 50}, "(taps the clock twice) Tap-tap. That's the name and that's the game.", 1.4f},
};

const char* const kBlunder[] = {"Ooh. You sure about that?", "That's a donation. Thank you kindly.", "I'll put that on the mantel.",
                                "You see what you did? No? You will.", "Christmas came early down here."};
const char* const kCheckGiven[] = {"Check. Mind your king.", "Check! Where you going?", "Knock knock. Check.", "Check, and it's getting cold out."};
const char* const kCheckTaken[] = {"Check, huh? I see it.", "Cute.", "That's a spite check.", "Oh, now we're fighting."};
const char* const kTake[] = {"Mine.", "Lunch.", "I'll take that.", "Don't need it? I'll hold it for you.", "Thank you."};
const char* const kLost[] = {"Hm.", "Okay. Okay, you play.", "Lucky.", "Didn't see that one. Won't see it again, either."};
const char* const kLowTime[] = {"Clock's ticking, chief.", "Tick tock. Flag's hanging.", "You got time to think? I don't think you do.",
                                "Hurry up, the pigeons are waiting."};
const char* const kIdle[] = {"Seen this exact position. Lakefront, summer of '88.", "Nice day out on the lake, huh?",
                             "You gonna move, or you gonna pray?", "Don't touch what you won't move.",
                             "I've been at this table longer than you've been alive.", "Knights before bishops. Everybody knows that.",
                             "This is where I'd resign, but you're not me."};
const char* const kWinning[] = {"It's over, you just don't know it yet.", "Look at that king. Lonely.", "Tell your friends you played me."};

bool insufficient(const ChessPosition& p, int side)
{
    // Can `side` still mate at all (king alone, or a lone minor piece)?
    int minors = 0;
    for (int sq = 0; sq < 64; ++sq) {
        const int v = p.at(sq) * side;
        if (v == Pawn || v == Rook || v == Queen)
            return false;
        if (v == Knight || v == Bishop)
            ++minors;
    }
    return minors <= 1;
}
} // namespace

const Hustler& hustler(int index) { return kHustlers[size_t(((index % hustlerCount()) + hustlerCount()) % hustlerCount())]; }
int hustlerCount() { return int(sizeof(kHustlers) / sizeof(kHustlers[0])); }

ParkChess::ParkChess() { m_game.start(); }
ParkChess::~ParkChess()
{
    if (m_search.valid())
        m_search.wait();
}

int ParkChess::stake() const { return opponent().stakes[std::clamp(m_pick, 0, 2)]; }

int ParkChess::takeCash()
{
    const int c = m_cashOut;
    m_cashOut = 0;
    return c;
}

std::vector<ChessSound> ParkChess::takeSounds()
{
    std::vector<ChessSound> s;
    s.swap(m_sounds);
    return s;
}

glm::vec3 ParkChess::squareAt(int sq) const
{
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 wf = m_teoWhite ? m_forward : -m_forward, wr = glm::cross(wf, up);
    return m_centre + wr * ((float(sq & 7) - 3.5f) * kSquare) + wf * ((float(sq >> 3) - 3.5f) * kSquare);
}

void ParkChess::say(const std::string& who, const std::string& text, float now)
{
    m_line = who.empty() ? text : who + ": " + text;
    m_lineTime = now;
}

void ParkChess::chatter(const char* const* lines, int count, float now, float chance)
{
    m_seed = hash(m_seed + 77u);
    if (float(m_seed % 1000u) / 1000.0f >= chance)
        return;
    say(opponent().name, lines[(m_seed >> 10) % uint32_t(count)], now);
    m_talkIn = 9.0f + float((m_seed >> 4) % 9u);
}

void ParkChess::startGame(Simulation& sim)
{
    const float now = float(sim.time());
    m_game.start();
    m_clock = {300.0f, 300.0f};
    m_held = -1;
    m_hasLast = false;
    m_lastEval = 0;
    m_phase = Phase::Playing;
    // Colours: Teo takes white in the first game, then they swap each game.
    m_teoWhite = m_gamesWith % 2 == 0;
    m_cursor = m_teoWhite ? 12 : 52; // the king's pawn
    m_think = 0.0f;
    m_thinkFor = 0.0f;
    m_talkIn = 10.0f;
    m_outcome.clear();
    say(opponent().name, m_gamesWith == 0 ? "White moves first. Clock's running." : m_teoWhite ? "Your white. Go." : "I got white. Here we go.",
        now);
}

void ParkChess::endGame(Simulation& sim, int teoScore2, const std::string& why)
{
    const float now = float(sim.time());
    if (m_search.valid())
        m_search.wait(), m_search = {}, m_searching = false;
    const bool hook = m_gamesWith == 0;
    ++m_gamesWith;
    m_phase = Phase::Result;
    m_held = -1;
    m_demoGame = false;
    if (teoScore2 == 2) {
        m_cashOut += m_stakeNow;
        m_outcome = "Teo wins " + dollars(m_stakeNow) + " (" + why + ")";
        say(opponent().name, hook ? "Ah, you got me. Beginner's luck. Double or nothing?" : "Take it. Take it and go, before I get mad.", now);
    } else if (teoScore2 == 0) {
        m_cashOut -= m_stakeNow;
        m_outcome = std::string(opponent().name) + " wins " + dollars(m_stakeNow) + " (" + why + ")";
        say(opponent().name, "Good game. Run it back?", now);
    } else {
        m_outcome = "Draw (" + why + "): the money stays put";
        say(opponent().name, "Even. Again?", now);
    }
    // Double or nothing only right after the hook game Teo won; otherwise back to the stake picked.
    m_stakeNow = teoScore2 == 2 && hook ? m_stakeNow * 2 : stake();
}

void ParkChess::afterMove(Simulation& sim, bool byTeo, const ChessMove& m, bool capture)
{
    const float now = float(sim.time());
    m_last = m;
    m_hasLast = true;
    m_sounds.push_back({capture ? ChessSound::Kind::Capture : ChessSound::Kind::Place, squareAt(m.to)});
    m_sounds.push_back({ChessSound::Kind::Clock, m_centre + glm::cross(m_forward, glm::vec3(0.0f, 1.0f, 0.0f)) * 0.3f});
    const ChessPosition& p = m_game.position();
    const ChessPosition::Result r = m_game.result();
    using R = ChessPosition::Result;
    if (r != R::Playing) {
        const bool teoMated = (r == R::WhiteMates && !m_teoWhite) || (r == R::BlackMates && m_teoWhite);
        const bool hustlerMated = (r == R::WhiteMates && m_teoWhite) || (r == R::BlackMates && !m_teoWhite);
        if (hustlerMated)
            endGame(sim, 2, "checkmate");
        else if (teoMated)
            endGame(sim, 0, "checkmate");
        else
            endGame(sim, 1, r == R::Stalemate ? "stalemate" : r == R::Repetition ? "repetition" : r == R::FiftyMoves ? "fifty moves" : "no mating material");
        return;
    }
    if (p.inCheck(p.side()))
        chatter(byTeo ? kCheckTaken : kCheckGiven, 4, now, byTeo ? 0.6f : 0.8f);
    else if (!byTeo && capture)
        chatter(kTake, 5, now, 0.45f);
}

void ParkChess::teoMove(Simulation& sim, const ChessMove& m)
{
    const bool capture = m_game.position().at(m.to) != 0 || (std::abs(m_game.position().at(m.from)) == Pawn && (m.from & 7) != (m.to & 7));
    m_game.play(m);
    m_held = -1;
    afterMove(sim, true, m, capture);
}

void ParkChess::demo(Simulation& sim, const PlaceSystem& places)
{
    m_phase = Phase::Away;
    m_anywhere = true; // the demo finds the place from anywhere in town
    update(sim, places, ParkChessInput{}, 1000, 0.0f);
    m_anywhere = false;
    if (!m_hasTable)
        return;
    m_demoGame = true;
    m_pick = 1;
    m_stakeNow = stake();
    m_gamesWith = 0;
    startGame(sim);
    for (const char* san : {"e4", "e5", "Nf3", "Nc6", "Bc4", "Nf6"})
        for (const ChessMove& mv : m_game.position().legalMoves())
            if (m_game.position().san(mv) == san) {
                m_game.play(mv);
                m_last = mv;
                m_hasLast = true;
                break;
            }
    m_clock = {271.0f, 284.0f};
    m_held = 21; // the knight on f3, picked up (Ng5 next: the Fried Liver's road)
    m_cursor = 38;
    say(opponent().name, "Two Knights. You know this one? Most folks don't know it all the way.", float(sim.time()));
    const glm::vec3 seat = m_centre - m_forward * 0.55f;
    sim.dropPlayerAt(seat.x, seat.z, std::atan2(m_forward.x, m_forward.z));
}

void ParkChess::update(Simulation& sim, const PlaceSystem& places, const ParkChessInput& in, int cash, float dt)
{
    m_prompt.clear();
    if (m_sounds.size() > 16)
        m_sounds.clear();
    const glm::vec3 me = sim.player().feet();
    if (m_phase == Phase::Away) {
        m_hasTable = false;
        float bestD = m_anywhere ? 1e9f : 30.0f;
        for (const PlaceState& p : places.places())
            for (const Spot& s : p.design.spots)
                if (s.kind == SpotKind::ChessTable) {
                    const float d = glm::length(glm::vec2(s.position.x - me.x, s.position.z - me.z));
                    if (d < bestD && (m_anywhere || std::abs(s.position.y - me.y) < 2.5f)) {
                        bestD = d;
                        m_hasTable = true;
                        m_forward = glm::vec3(std::sin(s.yaw), 0.0f, std::cos(s.yaw));
                        m_centre = s.position + glm::vec3(0.0f, kTableTop, 0.0f);
                        m_hustler = s.index;
                    }
                }
        if (!m_hasTable)
            return;
    }
    const float now = float(sim.time());
    const glm::vec3 seat = m_centre - m_forward * 0.55f;
    const bool near = glm::length(glm::vec2(me.x - seat.x, me.z - seat.z)) < 1.3f && !sim.playerCar() &&
                      sim.player().state() == Player::State::OnFoot;
    // The hustler: the regular on the far stool.
    bool there = m_demoGame;
    const glm::vec3 theirs = m_centre + m_forward * 0.55f;
    for (const auto& pp : sim.pedestrians().people())
        if (pp->stationed && !pp->wounds.dead && glm::length(glm::vec2(pp->position.x - theirs.x, pp->position.z - theirs.z)) < 1.2f)
            there = true;

    switch (m_phase) {
    case Phase::Away:
        if (near && there) {
            m_prompt = std::string("E: sit down with ") + opponent().name + " (blitz, " + dollars(opponent().stakes[0]) + "+)";
            if (in.act) {
                m_phase = Phase::Offer;
                m_gamesWith = 0;
                say(opponent().name, opponent().opener, now);
            }
        }
        break;
    case Phase::Offer:
        if (!near || !there || in.leave) {
            m_phase = Phase::Away;
            break;
        }
        m_pick = std::clamp(m_pick + in.pick, 0, 2);
        while (m_pick > 0 && stake() > cash)
            --m_pick;
        m_prompt = stake() > cash ? "You can't cover " + dollars(stake()) + ".   F: get up"
                                  : "W/S: play for " + dollars(stake()) + "   E: start the clock   F: get up";
        if (in.act && stake() <= cash) {
            m_stakeNow = stake();
            startGame(sim);
        }
        break;
    case Phase::Playing: {
        if (in.leave || (!near && !m_demoGame)) {
            endGame(sim, 0, "resigned");
            break;
        }
        const bool teoTurn = teoToMove();
        float& running = m_clock[teoTurn ? 0 : 1];
        running = std::max(0.0f, running - dt);
        if (running <= 0.0f) {
            // Flag fall: lost on time, unless the other side couldn't mate with anything.
            const int otherSide = teoTurn ? (m_teoWhite ? -1 : 1) : (m_teoWhite ? 1 : -1);
            if (insufficient(m_game.position(), otherSide))
                endGame(sim, 1, "flag, but no mating material");
            else
                endGame(sim, teoTurn ? 0 : 2, "on time");
            break;
        }
        // The cursor, as Teo sees the board.
        const int f = (m_cursor & 7) + (m_teoWhite ? in.dx : -in.dx), r = (m_cursor >> 3) + (m_teoWhite ? in.dy : -in.dy);
        m_cursor = std::clamp(r, 0, 7) * 8 + std::clamp(f, 0, 7);
        if (in.promo)
            m_promo = m_promo == Queen ? Knight : m_promo == Knight ? Rook : m_promo == Rook ? Bishop : Queen;
        m_talkIn -= dt;
        if (m_talkIn <= 0.0f) {
            if (m_clock[0] < 30.0f)
                chatter(kLowTime, 4, now);
            else if (m_lastEval > 300)
                chatter(kWinning, 3, now);
            else
                chatter(kIdle, 7, now, 0.7f);
            m_talkIn = std::max(m_talkIn, 7.0f);
        }
        if (teoTurn) {
            const ChessPosition& p = m_game.position();
            const std::vector<ChessMove> legal = p.legalMoves();
            auto movesFrom = [&](int from) {
                int n = 0;
                for (const ChessMove& m : legal)
                    n += m.from == from;
                return n;
            };
            if (m_held < 0) {
                m_prompt = "Arrows/WASD: square   E: pick up   F: resign";
                if (in.act) {
                    const int v = p.at(m_cursor);
                    if (v * p.side() > 0 && movesFrom(m_cursor) > 0)
                        m_held = m_cursor;
                    else if (v * p.side() > 0)
                        say(opponent().name, "That one's not going anywhere.", now);
                }
            } else {
                m_prompt = "E: put it down here   Backspace: put it back   Q: promote to " +
                           std::string(m_promo == Queen ? "queen" : m_promo == Knight ? "knight" : m_promo == Rook ? "rook" : "bishop");
                if (in.back) {
                    m_held = -1;
                    say(opponent().name, "Touch-move, friend! ...Fine. Once.", now);
                } else if (in.act) {
                    bool done = false;
                    for (const ChessMove& m : legal)
                        if (m.from == m_held && m.to == m_cursor && (m.promo == 0 || m.promo == m_promo)) {
                            teoMove(sim, m);
                            done = true;
                            break;
                        }
                    if (!done && m_cursor != m_held && p.at(m_cursor) * p.side() > 0)
                        say(opponent().name, "Uh-uh. Touch-move. That one.", now);
                }
            }
            break;
        }
        // The hustler's turn: search on a worker, then take the time a hustler takes.
        if (!m_searching) {
            const Hustler& h = opponent();
            const bool hook = m_gamesWith == 0;
            const int depth = hook ? std::max(1, h.depth - 1) : h.depth;
            const float slip = hook ? std::min(0.6f, h.slip + 0.35f) : h.slip;
            m_seed = hash(m_seed + uint32_t(m_game.moves().size()) * 31u);
            const uint32_t seed = m_seed;
            const ChessPosition pos = m_game.position();
            m_search = std::async(std::launch::async, [pos, depth, slip, seed]() {
                int eval = 0;
                const ChessMove m = ChessAI::choose(pos, depth, slip, seed, &eval);
                return std::make_pair(m, eval);
            });
            m_searching = true;
            m_think = 0.0f;
            // How long a blitz player sits on a move: quick in the opening and when short of time.
            const float plies = float(m_game.moves().size());
            float t = 1.0f + float((m_seed >> 8) % 1000u) / 1000.0f * 4.5f;
            if (plies < 12.0f)
                t *= 0.35f;
            if (m_clock[1] < 30.0f)
                t = 0.4f + float((m_seed >> 3) % 100u) / 100.0f * 0.8f;
            m_thinkFor = t / h.speed;
        }
        m_think += dt;
        if (m_think >= m_thinkFor && m_search.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const auto [m, eval] = m_search.get();
            m_searching = false;
            if (eval - m_lastEval > 220 && m_game.moves().size() > 2)
                chatter(kBlunder, 5, now, 0.8f);
            else if (m_lastEval - eval > 220)
                chatter(kLost, 4, now, 0.7f);
            m_lastEval = eval;
            const ChessPosition& p = m_game.position();
            const bool capture = p.at(m.to) != 0 || (std::abs(p.at(m.from)) == Pawn && (m.from & 7) != (m.to & 7));
            m_game.play(m);
            afterMove(sim, false, m, capture);
        }
        break;
    }
    case Phase::Result:
        m_prompt = (m_stakeNow <= cash ? "E: again for " + dollars(m_stakeNow) + "   " : std::string()) + "F: get up";
        if (in.leave || !near) {
            m_phase = Phase::Away;
            m_demoGame = false;
        } else if (in.act && m_stakeNow <= cash) {
            startGame(sim);
        }
        break;
    }
}

} // namespace sandbox::activities
