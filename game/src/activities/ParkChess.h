#pragma once
// Park chess hustlers (gigs J8): blitz for money at the stone tables of the
// Check Point Chess Pavilion on the lakefront.
//
// Every table has its regular: sit down across from them (E), put money on
// the table (W/S, E) and play five-minute blitz, no increment, on a real
// chess clock: the full rules (activities/Chess.h), touch-move (once Teo
// picks up a piece that can move, it moves), flag fall loses (unless the
// other side can't possibly mate: a draw). Hustlers hustle: the first game
// with a stranger they play loose and let it go, then it's double or
// nothing, and then they play for real; they talk the whole game, faster
// when they're winning, and they make their moves in a second or two when
// the clock's low.
//
// Keys: arrows/WASD move the square, E or Enter picks a piece up and puts it
// down, Backspace puts it back (only if it can't move: touch-move), Q turns
// what a pawn promotes to, F resigns and walks off, E again after a game for
// double or nothing.

#include "activities/Chess.h"

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {
class PlaceSystem;
class Simulation;
} // namespace sandbox

namespace sandbox::activities {

struct Hustler {
    const char* name;
    int depth;            // plies the search looks
    float slip;           // chance of the second-best move
    int stakes[3];
    const char* opener;   // what they say as Teo sits down
    float speed;          // how fast they move (1 = normal blitz)
};
const Hustler& hustler(int index); // the table's regular (index from the ChessTable spot, wraps)
int hustlerCount();

struct ParkChessInput {
    bool act = false, leave = false, back = false, promo = false;
    int dx = 0, dy = 0; // the square under the cursor, as Teo sees the board (+y away from Teo)
    int pick = 0;       // W/S on the offer: the stake
};

struct ChessSound {
    enum class Kind { Place, Capture, Clock } kind;
    glm::vec3 at;
};

class ParkChess {
public:
    enum class Phase { Away, Offer, Playing, Result };
    ParkChess();
    ~ParkChess();

    void update(Simulation& sim, const PlaceSystem& places, const ParkChessInput& in, int cash, float dt);
    // --chess-demo: sits Teo down at the nearest table, a few moves in, a piece in hand.
    void demo(Simulation& sim, const PlaceSystem& places);

    Phase phase() const { return m_phase; }
    bool atTable() const { return m_phase != Phase::Away; }
    bool playing() const { return m_phase == Phase::Playing; }
    bool hasTable() const { return m_hasTable; }
    const ChessGame& game() const { return m_game; }
    bool teoWhite() const { return m_teoWhite; }
    bool teoToMove() const { return m_phase == Phase::Playing && (m_game.position().side() > 0) == m_teoWhite; }
    int cursor() const { return m_cursor; }
    int held() const { return m_held; } // the square of the piece in Teo's hand (-1 none)
    const ChessMove* lastMove() const { return m_hasLast ? &m_last : nullptr; }
    float clock(bool teo) const { return m_clock[teo ? 0 : 1]; }
    int stake() const;
    int stakeNow() const { return m_stakeNow; } // this game's (double or nothing doubles it)
    int promoPiece() const { return m_promo; }
    const Hustler& opponent() const { return hustler(m_hustler); }
    const std::string& prompt() const { return m_prompt; }
    const std::string& line() const { return m_line; }
    float lineTime() const { return m_lineTime; }
    const std::string& outcome() const { return m_outcome; }
    int takeCash();
    std::vector<ChessSound> takeSounds();

    // The board's frame: the centre of the playing surface and white's forward and right.
    glm::vec3 boardCentre() const { return m_centre; }
    glm::vec3 teoForward() const { return m_forward; } // from Teo's stool across to the hustler
    glm::vec3 squareAt(int sq) const;                  // the middle of a square, on the board
    static constexpr float kSquare = 0.05f;            // 5 cm squares, a 40 cm board (park tables)
    static constexpr float kTableTop = 0.74f;

private:
    bool m_anywhere = false;
    void say(const std::string& who, const std::string& text, float now);
    void chatter(const char* const* lines, int count, float now, float chance = 1.0f);
    void startGame(Simulation& sim);
    void endGame(Simulation& sim, int teoScore2, const std::string& why); // 2 Teo wins, 1 draw, 0 hustler
    void teoMove(Simulation& sim, const ChessMove& m);
    void afterMove(Simulation& sim, bool byTeo, const ChessMove& m, bool capture);

    Phase m_phase = Phase::Away;
    bool m_hasTable = false;
    glm::vec3 m_centre{0.0f}, m_forward{0.0f, 0.0f, 1.0f};
    int m_hustler = 0;
    ChessGame m_game;
    bool m_teoWhite = true;
    int m_cursor = 12, m_held = -1;
    ChessMove m_last{};
    bool m_hasLast = false;
    std::array<float, 2> m_clock{300.0f, 300.0f}; // Teo, hustler
    int m_pick = 0, m_cashOut = 0, m_promo = Queen;
    int m_stakeNow = 0;       // this game's stake (double or nothing doubles it)
    int m_gamesWith = 0;      // games with this hustler this sitting (the first is the hook)
    float m_think = 0.0f, m_thinkFor = 0.0f, m_talkIn = 8.0f, m_wait = 0.0f;
    std::future<std::pair<ChessMove, int>> m_search; // the hustler's move and how it sees the position
    int m_lastEval = 0;
    bool m_searching = false;
    bool m_demoGame = false;
    std::string m_prompt, m_line, m_outcome;
    float m_lineTime = -100.0f;
    uint32_t m_seed = 4321;
    std::vector<ChessSound> m_sounds;
};

} // namespace sandbox::activities
