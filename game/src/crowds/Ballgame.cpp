#include "crowds/Ballgame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::crowds {

namespace {

const char* kPlayNames[] = {"strikeout", "walk", "hit by pitch", "single", "double", "triple", "home run",
                            "ground out", "fly out", "double play", "close call", "pitching change",
                            "inning over", "seventh-inning stretch", "game over"};
static_assert(sizeof(kPlayNames) / sizeof(kPlayNames[0]) == size_t(PlayKind::Count), "a name per play");

// The visitors: other cities' clubs, by their Redline names (life/redline-geography).
const char* kVisitors[] = {"Gnashville", "Mil-walk-me", "St. Lose", "Debtroit", "Filthadelphia", "New Yawn",
                           "Los Angst", "Denial", "Seattled", "San Fiasco", "Hustleton", "Dollars", "Mittengan City"};

uint64_t splitmix(uint64_t& s)
{
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

int runnersOn(int bases) { return (bases & 1) + ((bases >> 1) & 1) + ((bases >> 2) & 1); }

} // namespace

const char* playName(PlayKind k) { return kPlayNames[std::clamp(int(k), 0, int(PlayKind::Count) - 1)]; }

double Ballgame::unit() { return double(splitmix(m_rng) >> 11) * (1.0 / 9007199254740992.0); }

void Ballgame::begin(uint64_t seed, float startHour, float endHour)
{
    *this = Ballgame{};
    m_rng = seed * 0x2545F4914F6CDD1Dull + 0x1234567ull;
    m_start = startHour;
    m_end = std::max(endHour, startHour + 2.0f);
    m_visitors = kVisitors[splitmix(m_rng) % (sizeof(kVisitors) / sizeof(kVisitors[0]))];
    m_homeEdge = float(unit() - 0.5) * 0.06f;
    m_started = true;
}

float Ballgame::progress() const { return (float(m_inning - 1) * 2.0f + (m_bottom ? 1.0f : 0.0f)) / 18.0f; }

float Ballgame::tension() const
{
    if (!m_started || m_over)
        return 0.0f;
    const float late = std::clamp((float(m_inning) - 5.0f) / 4.0f, 0.0f, 1.0f);
    const int diff = std::abs(m_home - m_away);
    const float close = diff == 0 ? 1.0f : diff == 1 ? 0.8f : diff == 2 ? 0.5f : diff <= 4 ? 0.2f : 0.05f;
    const float traffic = float(runnersOn(m_bases)) / 3.0f * 0.5f + (m_outs == 2 ? 0.15f : 0.0f);
    return std::clamp(late * close * (0.6f + traffic), 0.0f, 1.0f);
}

std::string Ballgame::scoreLine() const
{
    char buf[160];
    if (!m_started)
        return "No game";
    if (m_over) {
        std::snprintf(buf, sizeof buf, "Final: Grubs %d, %s %d", m_home, m_visitors.c_str(), m_away);
        return buf;
    }
    const char* suffix = m_inning == 1 ? "st" : m_inning == 2 ? "nd" : m_inning == 3 ? "rd" : "th";
    std::snprintf(buf, sizeof buf, "Grubs %d, %s %d, %s %d%s, %d out%s", m_home, m_visitors.c_str(), m_away,
                  m_bottom ? "bottom" : "top", m_inning, suffix, m_outs, m_outs == 1 ? "" : "s");
    return buf;
}

void Ballgame::endHalf(bool report, std::vector<Play>& out)
{
    m_outs = 0;
    m_bases = 0;
    if (report)
        out.push_back({PlayKind::InningOver, m_bottom, 0, m_inning, m_home, m_away});
    // The home team doesn't bat in the 9th (or later) when it's already ahead.
    if (!m_bottom && m_inning >= 9 && m_home > m_away) {
        m_over = true;
        if (report)
            out.push_back({PlayKind::GameOver, false, 0, m_inning, m_home, m_away});
        return;
    }
    if (m_bottom && m_inning >= 9 && m_home != m_away) {
        m_over = true;
        if (report)
            out.push_back({PlayKind::GameOver, true, 0, m_inning, m_home, m_away});
        return;
    }
    if (m_bottom)
        ++m_inning;
    m_bottom = !m_bottom;
    if (m_inning == 7 && m_bottom && !m_stretchDone) {
        // Between the top and the bottom of the 7th.
        m_stretchDone = true;
        if (report)
            out.push_back({PlayKind::Stretch, false, 0, m_inning, m_home, m_away});
        m_wait = std::max(m_wait, 50.0f); // the song and settling back in
    }
}

void Ballgame::plateAppearance(bool report, std::vector<Play>& out)
{
    if (m_over)
        return;
    const bool home = m_bottom;
    const float edge = home ? m_homeEdge : -m_homeEdge;
    // Per plate appearance (MLB 2023-24).
    const double r = unit();
    double k = 0.227 - edge, bb = 0.086, hbp = 0.011, s1 = 0.140 + edge * 0.6, s2 = 0.044 + edge * 0.2, s3 = 0.004,
           hr = 0.031 + edge * 0.2;
    Play p{PlayKind::GroundOut, home, 0, m_inning, 0, 0};
    p.bigMoment = tension() > 0.55f;
    auto score = [&](int n) {
        if (home)
            m_home += n;
        else
            m_away += n;
        p.runs += n;
    };
    double acc = 0.0;
    auto hit = [&](double pr) { acc += pr; return r < acc; };
    if (hit(k)) {
        p.kind = PlayKind::Strikeout;
        ++m_outs;
    } else if (hit(bb + hbp)) {
        p.kind = r < acc - hbp ? PlayKind::Walk : PlayKind::HitByPitch;
        // Forced runners move up.
        if ((m_bases & 1) == 0)
            m_bases |= 1;
        else if ((m_bases & 2) == 0)
            m_bases |= 3;
        else if ((m_bases & 4) == 0)
            m_bases = 7;
        else
            score(1);
    } else if (hit(s1)) {
        p.kind = PlayKind::Single;
        int n = (m_bases & 4) ? 1 : 0;
        int next = 1;
        if (m_bases & 2) {
            if (unit() < 0.6)
                ++n; // scores from second
            else
                next |= 4;
        }
        if (m_bases & 1)
            next |= (next & 4) ? 2 : (unit() < 0.28 ? 4 : 2);
        score(n);
        m_bases = next;
    } else if (hit(s2)) {
        p.kind = PlayKind::Double;
        int n = ((m_bases >> 2) & 1) + ((m_bases >> 1) & 1);
        int next = 2;
        if (m_bases & 1) {
            if (unit() < 0.42)
                ++n;
            else
                next |= 4;
        }
        score(n);
        m_bases = next;
    } else if (hit(s3)) {
        p.kind = PlayKind::Triple;
        score(runnersOn(m_bases));
        m_bases = 4;
    } else if (hit(hr)) {
        p.kind = PlayKind::HomeRun;
        score(runnersOn(m_bases) + 1);
        m_bases = 0;
    } else {
        // Out in play: about one in eight with a runner on first and fewer than two out is a double play.
        if ((m_bases & 1) && m_outs < 2 && unit() < 0.125) {
            p.kind = PlayKind::DoublePlay;
            m_outs += 2;
            m_bases &= ~1;
        } else {
            p.kind = unit() < 0.45 ? PlayKind::FlyOut : PlayKind::GroundOut;
            ++m_outs;
            // A runner on third scores on a fly ball with fewer than two out (a sacrifice fly).
            if (p.kind == PlayKind::FlyOut && (m_bases & 4) && m_outs < 3 && unit() < 0.55) {
                m_bases &= ~4;
                score(1);
            } else if (m_outs < 3 && unit() < 0.3) {
                m_bases = (m_bases << 1) & 7; // runners move up on the ground ball
            }
        }
    }
    if (m_outs >= 3 && p.runs > 0 && (p.kind == PlayKind::FlyOut || p.kind == PlayKind::GroundOut)) {
        // The third out came before the run crossed: it doesn't count.
        if (home)
            m_home -= p.runs;
        else
            m_away -= p.runs;
        p.runs = 0;
    }
    if (home && m_inning >= 9 && m_home > m_away) {
        p.walkOff = true;
        m_over = true;
    }
    p.homeScore = m_home;
    p.awayScore = m_away;
    if (report) {
        out.push_back(p);
        if (p.walkOff)
            out.push_back({PlayKind::GameOver, true, 0, m_inning, m_home, m_away});
    }
    if (!m_over && m_outs >= 3)
        endHalf(report, out);
    // A pitching change for the visitors when they're getting hit late.
    if (report && !m_over && !m_changeDone && m_bottom && m_inning >= 6 && runnersOn(m_bases) >= 2 && unit() < 0.25) {
        m_changeDone = true;
        out.push_back({PlayKind::PitchingChange, true, 0, m_inning, m_home, m_away});
        m_wait = std::max(m_wait, 20.0f);
    }
}

void Ballgame::step(float hour, float dt, bool live, std::vector<Play>& out)
{
    if (!m_started || m_over || hour < m_start)
        return;
    // Where the game should be by now: 18 half-innings over the slot (extra innings run on past it).
    const float target = std::clamp((hour - m_start) / (m_end - m_start), 0.0f, 1.2f);
    // Far behind (time skipped, nobody watching): play it out silently.
    const bool behind = progress() + 1.0f / 18.0f < target;
    if (!live || behind) {
        int guard = 0;
        while (!m_over && progress() + (live ? 0.5f / 18.0f : 0.0f) < target && guard++ < 400)
            plateAppearance(false, out);
        if (target >= 1.2f) // ran long: call it (extra innings settled by the next run)
            while (!m_over && guard++ < 600)
                plateAppearance(false, out);
        m_wait = 0.0f;
        if (!live)
            return;
    }
    m_wait -= dt;
    if (m_wait > 0.0f)
        return;
    // Ahead of the clock: hold the next pitch (a mound visit, a foul ball streak).
    if (target < 1.2f && progress() > target + 0.5f / 18.0f) {
        m_wait = 1.0f;
        return;
    }
    plateAppearance(true, out);
    // A close call now and then: the crowd lets the umpire hear it.
    if (!m_over && unit() < 0.05)
        out.push_back({PlayKind::CloseCall, m_bottom, 0, m_inning, m_home, m_away});
    m_wait = std::max(m_wait, paceSeconds * float(0.7 + 0.6 * unit()));
}

} // namespace sandbox::crowds
