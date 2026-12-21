#pragma once
// Chess for the park hustlers (gigs J8): the full rules and a player to sit
// across from.
//
//   * Rules: every move legal, castling both ways (not out of, through or into
//     check), en passant, promotion (to any piece), check, mate, stalemate, the
//     fifty-move rule, threefold repetition, and dead positions (K v K, K+minor
//     v K).
//   * The hustler: an alpha-beta search with iterative deepening, quiescence on
//     captures, move ordering (captures by victim/attacker, killer moves) and
//     piece-square tables; how deep it looks and how often it lets a move slip
//     sets how good it is. Hustlers play blitz (five minutes a side on the
//     clock) and talk the whole time.
//
// Squares are 0..63, a1 = 0, h1 = 7, a8 = 56.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

enum ChessPiece : int8_t { Empty = 0, Pawn = 1, Knight = 2, Bishop = 3, Rook = 4, Queen = 5, King = 6 };

struct ChessMove {
    int8_t from = 0, to = 0;
    int8_t promo = 0; // piece type promoted to
    bool operator==(const ChessMove& o) const { return from == o.from && to == o.to && promo == o.promo; }
};

class ChessPosition {
public:
    ChessPosition() { reset(); }
    void reset();
    bool fromFen(const std::string& fen);
    std::string fen() const;

    // Board: >0 white, <0 black, magnitude = ChessPiece.
    int8_t at(int sq) const { return m_board[size_t(sq)]; }
    int side() const { return m_side; } // +1 white to move, -1 black
    std::vector<ChessMove> legalMoves() const;
    bool inCheck(int side) const;
    bool attacked(int sq, int bySide) const;
    // Plays a legal move (not checked here: take it from legalMoves()).
    void play(const ChessMove& m);
    std::string san(const ChessMove& m) const; // "Nf3", "exd5", "O-O", "e8=Q+", "Qh7#"
    uint64_t key() const;                      // position hash (repetition)
    int halfmoves() const { return m_halfmove; }
    int fullmoves() const { return m_fullmove; }

    enum class Result { Playing, WhiteMates, BlackMates, Stalemate, FiftyMoves, Repetition, DeadPosition };
    Result result() const; // (needs the game's history for repetition: see ChessGame)

private:
    void pseudoMoves(std::vector<ChessMove>& out) const;
    std::array<int8_t, 64> m_board{};
    int m_side = 1;
    int m_castle = 15; // 1 K, 2 Q, 4 k, 8 q
    int m_ep = -1;
    int m_halfmove = 0, m_fullmove = 1;
    friend class ChessAI;
};

class ChessGame {
public:
    void start() { m_pos.reset(), m_history = {m_pos.key()}, m_moves.clear(); }
    const ChessPosition& position() const { return m_pos; }
    bool play(const ChessMove& m); // false if illegal
    ChessPosition::Result result() const;
    const std::vector<std::string>& moves() const { return m_moves; }

private:
    ChessPosition m_pos;
    std::vector<uint64_t> m_history;
    std::vector<std::string> m_moves;
};

class ChessAI {
public:
    // depth: plies to look (1 a beginner .. 5 a strong club player); slip: the chance of playing a
    // worse-looking move (a hustler three beers in, or toying with a mark).
    static ChessMove choose(const ChessPosition& p, int depth, float slip, uint32_t seed, int* evalOut = nullptr);
    static int evaluate(const ChessPosition& p); // centipawns, for the side to move
};

} // namespace sandbox::activities
