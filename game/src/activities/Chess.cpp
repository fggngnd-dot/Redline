#include "activities/Chess.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace sandbox::activities {

namespace {
const int kKnight[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
const int kKing[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
const int kDiag[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
const int kLine[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
int fileOf(int sq) { return sq & 7; }
int rankOf(int sq) { return sq >> 3; }
bool onBoard(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }
const char kLetters[] = " PNBRQK";
const int kValue[7] = {0, 100, 320, 330, 500, 900, 20000};

// Piece-square tables (white's view, a1 = 0): the usual simplified ones.
const int kPst[7][64] = {
    {},
    {0, 0, 0, 0, 0, 0, 0, 0, 5, 10, 10, -20, -20, 10, 10, 5, 5, -5, -10, 0, 0, -10, -5, 5, 0, 0, 0, 20, 20, 0, 0, 0,
     5, 5, 10, 25, 25, 10, 5, 5, 10, 10, 20, 30, 30, 20, 10, 10, 50, 50, 50, 50, 50, 50, 50, 50, 0, 0, 0, 0, 0, 0, 0, 0},
    {-50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0, 5, 5, 0, -20, -40, -30, 5, 10, 15, 15, 10, 5, -30, -30, 0, 15, 20, 20, 15, 0, -30,
     -30, 5, 15, 20, 20, 15, 5, -30, -30, 0, 10, 15, 15, 10, 0, -30, -40, -20, 0, 0, 0, 0, -20, -40, -50, -40, -30, -30, -30, -30, -40, -50},
    {-20, -10, -10, -10, -10, -10, -10, -20, -10, 5, 0, 0, 0, 0, 5, -10, -10, 10, 10, 10, 10, 10, 10, -10, -10, 0, 10, 10, 10, 10, 0, -10,
     -10, 5, 5, 10, 10, 5, 5, -10, -10, 0, 5, 10, 10, 5, 0, -10, -10, 0, 0, 0, 0, 0, 0, -10, -20, -10, -10, -10, -10, -10, -10, -20},
    {0, 0, 0, 5, 5, 0, 0, 0, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5,
     -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, 5, 10, 10, 10, 10, 10, 10, 5, 0, 0, 0, 0, 0, 0, 0, 0},
    {-20, -10, -10, -5, -5, -10, -10, -20, -10, 0, 5, 0, 0, 0, 0, -10, -10, 5, 5, 5, 5, 5, 0, -10, 0, 0, 5, 5, 5, 5, 0, -5,
     -5, 0, 5, 5, 5, 5, 0, -5, -10, 0, 5, 5, 5, 5, 0, -10, -10, 0, 0, 0, 0, 0, 0, -10, -20, -10, -10, -5, -5, -10, -10, -20},
    {20, 30, 10, 0, 0, 10, 30, 20, 20, 20, 0, 0, 0, 0, 20, 20, -10, -20, -20, -20, -20, -20, -20, -10, -20, -30, -30, -40, -40, -30, -30, -20,
     -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30},
};

uint64_t zob(int sq, int piece)
{
    uint64_t x = uint64_t(sq * 13 + piece + 7) * 0x9E3779B97F4A7C15ull;
    x ^= x >> 31;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 29;
    return x;
}
} // namespace

void ChessPosition::reset() { fromFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

bool ChessPosition::fromFen(const std::string& fen)
{
    std::istringstream in(fen);
    std::string board, side, castle, ep;
    in >> board >> side >> castle >> ep >> m_halfmove >> m_fullmove;
    m_board.fill(0);
    int r = 7, f = 0;
    for (char c : board) {
        if (c == '/') {
            --r, f = 0;
        } else if (c >= '1' && c <= '8') {
            f += c - '0';
        } else {
            const char* p = std::strchr(kLetters, std::toupper(c));
            if (!p || !onBoard(f, r))
                return false;
            const int t = int(p - kLetters);
            m_board[size_t(r * 8 + f)] = int8_t(std::isupper(c) ? t : -t);
            ++f;
        }
    }
    m_side = side == "b" ? -1 : 1;
    m_castle = 0;
    for (char c : castle)
        m_castle |= c == 'K' ? 1 : c == 'Q' ? 2 : c == 'k' ? 4 : c == 'q' ? 8 : 0;
    m_ep = ep.size() == 2 ? (ep[1] - '1') * 8 + (ep[0] - 'a') : -1;
    return true;
}

std::string ChessPosition::fen() const
{
    std::string s;
    for (int r = 7; r >= 0; --r) {
        int gap = 0;
        for (int f = 0; f < 8; ++f) {
            const int p = m_board[size_t(r * 8 + f)];
            if (!p) {
                ++gap;
                continue;
            }
            if (gap)
                s += char('0' + gap), gap = 0;
            const char c = kLetters[std::abs(p)];
            s += p > 0 ? c : char(std::tolower(c));
        }
        if (gap)
            s += char('0' + gap);
        if (r)
            s += '/';
    }
    s += m_side > 0 ? " w " : " b ";
    std::string c;
    if (m_castle & 1) c += 'K';
    if (m_castle & 2) c += 'Q';
    if (m_castle & 4) c += 'k';
    if (m_castle & 8) c += 'q';
    s += c.empty() ? "-" : c;
    s += m_ep < 0 ? " -" : std::string(" ") + char('a' + fileOf(m_ep)) + char('1' + rankOf(m_ep));
    return s + " " + std::to_string(m_halfmove) + " " + std::to_string(m_fullmove);
}

bool ChessPosition::attacked(int sq, int by) const
{
    const int f = fileOf(sq), r = rankOf(sq);
    // Pawns
    const int pr = r - by;
    for (int df : {-1, 1})
        if (onBoard(f + df, pr) && m_board[size_t(pr * 8 + f + df)] == by * Pawn)
            return true;
    for (const auto& d : kKnight)
        if (onBoard(f + d[0], r + d[1]) && m_board[size_t((r + d[1]) * 8 + f + d[0])] == by * Knight)
            return true;
    for (const auto& d : kKing)
        if (onBoard(f + d[0], r + d[1]) && m_board[size_t((r + d[1]) * 8 + f + d[0])] == by * King)
            return true;
    for (const auto& d : kDiag)
        for (int k = 1;; ++k) {
            const int nf = f + d[0] * k, nr = r + d[1] * k;
            if (!onBoard(nf, nr))
                break;
            const int p = m_board[size_t(nr * 8 + nf)];
            if (p) {
                if (p == by * Bishop || p == by * Queen)
                    return true;
                break;
            }
        }
    for (const auto& d : kLine)
        for (int k = 1;; ++k) {
            const int nf = f + d[0] * k, nr = r + d[1] * k;
            if (!onBoard(nf, nr))
                break;
            const int p = m_board[size_t(nr * 8 + nf)];
            if (p) {
                if (p == by * Rook || p == by * Queen)
                    return true;
                break;
            }
        }
    return false;
}

bool ChessPosition::inCheck(int side) const
{
    for (int sq = 0; sq < 64; ++sq)
        if (m_board[size_t(sq)] == side * King)
            return attacked(sq, -side);
    return false;
}

void ChessPosition::pseudoMoves(std::vector<ChessMove>& out) const
{
    const int s = m_side;
    for (int sq = 0; sq < 64; ++sq) {
        const int p = m_board[size_t(sq)];
        if (p * s <= 0)
            continue;
        const int t = std::abs(p), f = fileOf(sq), r = rankOf(sq);
        auto add = [&](int to) {
            if (t == Pawn && (rankOf(to) == 7 || rankOf(to) == 0)) {
                for (int8_t pr : {int8_t(Queen), int8_t(Rook), int8_t(Bishop), int8_t(Knight)})
                    out.push_back({int8_t(sq), int8_t(to), pr});
            } else {
                out.push_back({int8_t(sq), int8_t(to), 0});
            }
        };
        if (t == Pawn) {
            const int r1 = r + s;
            if (onBoard(f, r1) && !m_board[size_t(r1 * 8 + f)]) {
                add(r1 * 8 + f);
                const int start = s > 0 ? 1 : 6;
                if (r == start && !m_board[size_t((r + 2 * s) * 8 + f)])
                    add((r + 2 * s) * 8 + f);
            }
            for (int df : {-1, 1}) {
                if (!onBoard(f + df, r1))
                    continue;
                const int to = r1 * 8 + f + df, q = m_board[size_t(to)];
                if (q * s < 0 || to == m_ep)
                    add(to);
            }
        } else if (t == Knight || t == King) {
            for (const auto& d : (t == Knight ? kKnight : kKing)) {
                const int nf = f + d[0], nr = r + d[1];
                if (onBoard(nf, nr) && m_board[size_t(nr * 8 + nf)] * s <= 0)
                    add(nr * 8 + nf);
            }
            if (t == King) {
                // Castling: rights, empty between, not out of / through check (into is caught by the legality test).
                const int home = s > 0 ? 0 : 56, kr = s > 0 ? 1 : 4, qr = s > 0 ? 2 : 8;
                if (sq == home + 4 && !attacked(sq, -s)) {
                    if ((m_castle & kr) && !m_board[size_t(home + 5)] && !m_board[size_t(home + 6)] && m_board[size_t(home + 7)] == s * Rook &&
                        !attacked(home + 5, -s))
                        add(home + 6);
                    if ((m_castle & qr) && !m_board[size_t(home + 3)] && !m_board[size_t(home + 2)] && !m_board[size_t(home + 1)] &&
                        m_board[size_t(home)] == s * Rook && !attacked(home + 3, -s))
                        add(home + 2);
                }
            }
        } else {
            const bool diag = t == Bishop || t == Queen, line = t == Rook || t == Queen;
            for (int set = 0; set < 2; ++set) {
                if ((set == 0 && !diag) || (set == 1 && !line))
                    continue;
                for (const auto& d : (set == 0 ? kDiag : kLine))
                    for (int k = 1;; ++k) {
                        const int nf = f + d[0] * k, nr = r + d[1] * k;
                        if (!onBoard(nf, nr))
                            break;
                        const int q = m_board[size_t(nr * 8 + nf)];
                        if (q * s > 0)
                            break;
                        add(nr * 8 + nf);
                        if (q)
                            break;
                    }
            }
        }
    }
}

std::vector<ChessMove> ChessPosition::legalMoves() const
{
    std::vector<ChessMove> pseudo, out;
    pseudo.reserve(64);
    pseudoMoves(pseudo);
    for (const ChessMove& m : pseudo) {
        ChessPosition c = *this;
        c.play(m);
        if (!c.inCheck(m_side))
            out.push_back(m);
    }
    return out;
}

void ChessPosition::play(const ChessMove& m)
{
    const int s = m_side, p = m_board[size_t(m.from)], t = std::abs(p);
    const bool capture = m_board[size_t(m.to)] != 0 || (t == Pawn && m.to == m_ep);
    if (t == Pawn && m.to == m_ep)
        m_board[size_t(m.to - 8 * s)] = 0; // en passant: the pawn that passed
    if (t == King && std::abs(m.to - m.from) == 2) { // castling: the rook jumps over
        const int home = s > 0 ? 0 : 56;
        if (m.to == home + 6)
            m_board[size_t(home + 5)] = m_board[size_t(home + 7)], m_board[size_t(home + 7)] = 0;
        else
            m_board[size_t(home + 3)] = m_board[size_t(home)], m_board[size_t(home)] = 0;
    }
    m_board[size_t(m.to)] = m.promo ? int8_t(s * m.promo) : int8_t(p);
    m_board[size_t(m.from)] = 0;
    m_ep = t == Pawn && std::abs(m.to - m.from) == 16 ? (m.from + m.to) / 2 : -1;
    auto lose = [&](int sq) {
        if (sq == 0) m_castle &= ~2;
        if (sq == 7) m_castle &= ~1;
        if (sq == 56) m_castle &= ~8;
        if (sq == 63) m_castle &= ~4;
        if (sq == 4) m_castle &= ~3;
        if (sq == 60) m_castle &= ~12;
    };
    lose(m.from);
    lose(m.to);
    m_halfmove = (t == Pawn || capture) ? 0 : m_halfmove + 1;
    if (s < 0)
        ++m_fullmove;
    m_side = -s;
}

uint64_t ChessPosition::key() const
{
    uint64_t k = m_side > 0 ? 0x1234567ull : 0x7654321ull;
    for (int sq = 0; sq < 64; ++sq)
        if (m_board[size_t(sq)])
            k ^= zob(sq, m_board[size_t(sq)] + 6);
    return k ^ zob(64, m_castle) ^ zob(65, m_ep + 1);
}

std::string ChessPosition::san(const ChessMove& m) const
{
    const int p = std::abs(m_board[size_t(m.from)]);
    std::string s;
    if (p == King && std::abs(m.to - m.from) == 2) {
        s = m.to > m.from ? "O-O" : "O-O-O";
    } else {
        const bool capture = m_board[size_t(m.to)] != 0 || (p == Pawn && m.to == m_ep);
        if (p == Pawn) {
            if (capture)
                s += char('a' + fileOf(m.from));
        } else {
            s += kLetters[p];
            // Disambiguate between two of the same piece that could go there.
            bool sameFile = false, sameRank = false, other = false;
            for (const ChessMove& o : legalMoves())
                if (o.to == m.to && o.from != m.from && std::abs(m_board[size_t(o.from)]) == p) {
                    other = true;
                    sameFile |= fileOf(o.from) == fileOf(m.from);
                    sameRank |= rankOf(o.from) == rankOf(m.from);
                }
            if (other) {
                if (!sameFile)
                    s += char('a' + fileOf(m.from));
                else if (!sameRank)
                    s += char('1' + rankOf(m.from));
                else
                    s += std::string(1, char('a' + fileOf(m.from))) + char('1' + rankOf(m.from));
            }
        }
        if (capture)
            s += 'x';
        s += char('a' + fileOf(m.to));
        s += char('1' + rankOf(m.to));
        if (m.promo)
            s += std::string("=") + kLetters[m.promo];
    }
    ChessPosition after = *this;
    after.play(m);
    if (after.inCheck(after.m_side))
        s += after.legalMoves().empty() ? "#" : "+";
    return s;
}

ChessPosition::Result ChessPosition::result() const
{
    if (legalMoves().empty())
        return inCheck(m_side) ? (m_side > 0 ? Result::BlackMates : Result::WhiteMates) : Result::Stalemate;
    if (m_halfmove >= 100)
        return Result::FiftyMoves;
    int minors = 0, others = 0;
    for (int8_t p : m_board) {
        const int t = std::abs(p);
        if (t == Knight || t == Bishop)
            ++minors;
        else if (t && t != King)
            ++others;
    }
    if (others == 0 && minors <= 1)
        return Result::DeadPosition;
    return Result::Playing;
}

bool ChessGame::play(const ChessMove& m)
{
    const std::vector<ChessMove> legal = m_pos.legalMoves();
    if (std::find(legal.begin(), legal.end(), m) == legal.end())
        return false;
    m_moves.push_back(m_pos.san(m));
    m_pos.play(m);
    m_history.push_back(m_pos.key());
    return true;
}

ChessPosition::Result ChessGame::result() const
{
    const ChessPosition::Result r = m_pos.result();
    if (r != ChessPosition::Result::Playing)
        return r;
    if (std::count(m_history.begin(), m_history.end(), m_pos.key()) >= 3)
        return ChessPosition::Result::Repetition;
    return r;
}

int ChessAI::evaluate(const ChessPosition& p)
{
    int score = 0;
    for (int sq = 0; sq < 64; ++sq) {
        const int v = p.m_board[size_t(sq)];
        if (!v)
            continue;
        const int t = std::abs(v);
        const int pst = v > 0 ? kPst[t][sq] : kPst[t][(7 - rankOf(sq)) * 8 + fileOf(sq)];
        score += (v > 0 ? 1 : -1) * (kValue[t] + pst);
    }
    return score * p.m_side;
}

namespace {
struct Search {
    std::array<std::array<ChessMove, 2>, 64> killers{};
    long nodes = 0;
    long budget = 400000;

    static int victimScore(const ChessPosition& p, const ChessMove& m)
    {
        const int victim = std::abs(p.at(m.to)), attacker = std::abs(p.at(m.from));
        return victim ? 10 * kValue[victim] - kValue[attacker] : 0;
    }
    void order(const ChessPosition& p, std::vector<ChessMove>& moves, int ply) const
    {
        std::stable_sort(moves.begin(), moves.end(), [&](const ChessMove& a, const ChessMove& b) {
            auto score = [&](const ChessMove& m) {
                int s = victimScore(p, m) + (m.promo ? 8000 : 0);
                if (ply < 64 && (m == killers[size_t(ply)][0] || m == killers[size_t(ply)][1]))
                    s += 500;
                return s;
            };
            return score(a) > score(b);
        });
    }
    int quiesce(const ChessPosition& p, int alpha, int beta, int qdepth)
    {
        ++nodes;
        const int stand = ChessAI::evaluate(p);
        if (stand >= beta || qdepth > 6)
            return stand;
        alpha = std::max(alpha, stand);
        std::vector<ChessMove> moves = p.legalMoves();
        moves.erase(std::remove_if(moves.begin(), moves.end(), [&](const ChessMove& m) { return !p.at(m.to) && !m.promo; }), moves.end());
        order(p, moves, 63);
        for (const ChessMove& m : moves) {
            ChessPosition c = p;
            c.play(m);
            const int v = -quiesce(c, -beta, -alpha, qdepth + 1);
            if (v >= beta)
                return v;
            alpha = std::max(alpha, v);
        }
        return alpha;
    }
    int negamax(const ChessPosition& p, int depth, int alpha, int beta, int ply)
    {
        ++nodes;
        std::vector<ChessMove> moves = p.legalMoves();
        if (moves.empty())
            return p.inCheck(p.side()) ? -100000 + ply : 0;
        if (p.halfmoves() >= 100)
            return 0;
        if (depth <= 0 || nodes > budget)
            return quiesce(p, alpha, beta, 0);
        order(p, moves, ply);
        int best = -1000000;
        for (const ChessMove& m : moves) {
            ChessPosition c = p;
            c.play(m);
            const int v = -negamax(c, depth - 1 + (c.inCheck(c.side()) && ply < 8 ? 1 : 0), -beta, -alpha, ply + 1);
            if (v > best)
                best = v;
            if (v > alpha)
                alpha = v;
            if (alpha >= beta) {
                if (!p.at(m.to) && ply < 64) {
                    killers[size_t(ply)][1] = killers[size_t(ply)][0];
                    killers[size_t(ply)][0] = m;
                }
                break;
            }
        }
        return best;
    }
};
} // namespace

ChessMove ChessAI::choose(const ChessPosition& p, int depth, float slip, uint32_t seed, int* evalOut)
{
    std::vector<ChessMove> moves = p.legalMoves();
    if (moves.empty())
        return {};
    Search s;
    std::vector<std::pair<int, ChessMove>> scored;
    for (int d = 1; d <= std::max(1, depth); ++d) {
        scored.clear();
        s.order(p, moves, 0);
        int alpha = -1000000;
        for (const ChessMove& m : moves) {
            ChessPosition c = p;
            c.play(m);
            const int v = -s.negamax(c, d - 1, -1000000, -alpha + 1, 1);
            scored.push_back({v, m});
            alpha = std::max(alpha, v);
        }
        std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        moves.clear();
        for (const auto& sm : scored)
            moves.push_back(sm.second);
        if (s.nodes > s.budget)
            break;
    }
    // A slip: now and then the second or third best (never one that hangs mate, though).
    uint32_t x = seed * 2654435761u + 12345u;
    x ^= x >> 13;
    const float roll = float(x % 10000u) / 10000.0f;
    size_t pick = 0;
    if (roll < slip && scored.size() > 1) {
        pick = 1 + (x >> 16) % std::min<size_t>(2, scored.size() - 1);
        if (scored[pick].first < -50000)
            pick = 0;
    }
    if (evalOut)
        *evalOut = scored[pick].first;
    return scored[pick].second;
}

} // namespace sandbox::activities
