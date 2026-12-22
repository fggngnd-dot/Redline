#include "WaveBook.h"

#include "../Night.h"
#include "../Ship.h"

#include <algorithm>

namespace deck {

namespace {
constexpr float kCount = 75.0f; // a quarter of an hour of the night, in seconds of play
struct Odds { int pays, to; };
constexpr Odds kOdds[] = {{1, 10}, {1, 5}, {1, 4}, {1, 3}, {2, 5}, {1, 2}, {3, 5}, {4, 5}, {1, 1}, {6, 5}, {7, 5}, {8, 5}, {2, 1}, {5, 2}, {3, 1}, {7, 2}, {4, 1}, {5, 1}, {6, 1},
                          {7, 1}, {8, 1}, {10, 1}, {12, 1}, {15, 1}, {20, 1}};
} // namespace

WaveBook::WaveBook(uint64_t) : m_reckoning(std::async(std::launch::async, [] { return reckon(160); })) {}

std::vector<float> WaveBook::reckon(int ships)
{
    // Forty years at sea, in a fifth of a second. Her lean goes with the height of the sea.
    std::vector<float> worst;
    for (int i = 0; i < ships; ++i) {
        Ship s(uint64_t(i) * 7717u + 31u);
        s.jumpSea(1.0f);
        constexpr float dt = 1.0f / 20.0f;
        for (float t = 0.0f; t < 90.0f; t += dt)
            s.step(dt);
        for (int k = 0; k < 4; ++k) {
            float most = 0.0f;
            for (float t = 0.0f; t < kCount; t += dt) {
                s.step(dt);
                most = std::max(most, std::abs(s.roll()));
            }
            worst.push_back(degrees(most));
        }
    }
    std::sort(worst.begin(), worst.end());
    return worst;
}

float WaveBook::chanceOf(float deg, float sea) const
{
    const float per = deg / std::max(sea, 0.05f);
    const auto past = m_reckoned.end() - std::upper_bound(m_reckoned.begin(), m_reckoned.end(), per);
    return float(past) / float(std::max<size_t>(1, m_reckoned.size()));
}

void WaveBook::open(float hour, float sea)
{
    m_stage = hour < m_shutUntil || m_bank <= 0 ? Stage::Shut : Stage::Taking;
    m_limit = hour < 21.0f ? 50 : hour < 24.0f ? 100 : 250;
    // He has the forecast, and the bay takes a while to follow the wind: this is the sea she'll be counted in.
    const float now = weatherAt(hour, 0.0f).sea;
    if (now > 0.01f)
        sea *= weatherAt(hour + 0.18f, 0.0f).sea / now;
    float last = 0.0f;
    constexpr float kWant[] = {0.60f, 0.30f, 0.10f};
    for (size_t i = 0; i < m_marks.size(); ++i) {
        Mark& m = m_marks[i];
        m = {};
        const float at = m_reckoned[size_t(float(m_reckoned.size() - 1) * (1.0f - kWant[i]))] * sea, step = at > 3.0f ? 0.5f : 0.25f;
        m.degrees = std::max(last + step, std::round(at / step) * step);
        last = m.degrees;
        m.chance = std::max(chanceOf(m.degrees, sea), 0.02f);
        // Like any bookmaker he shades the long shots most: a rising sea has a longer tail than his memory.
        const float unlikely = 1.0f - m.chance, edge = 0.02f + 0.26f * unlikely * unlikely * unlikely;
        const float fair = (1.0f - edge) / m.chance - 1.0f;
        m.pays = kOdds[0].pays;
        m.to = kOdds[0].to;
        for (const Odds& o : kOdds)
            if (float(o.pays) / float(o.to) <= fair) {
                m.pays = o.pays;
                m.to = o.to;
            }
    }
}

int WaveBook::riding() const
{
    int n = 0;
    for (const Mark& m : m_marks)
        n += m.bet;
    return n;
}

std::string WaveBook::refuses(int mark, int amount) const
{
    if (m_stage == Stage::Shut)
        return m_bank <= 0 ? "\"You've had all I've got, sir. The book's shut.\"" : "\"No book just now, sir.\"";
    if (m_stage == Stage::Counting)
        return "\"She's being counted, sir. Next book at the bell.\"";
    if (std::abs(m_ballast) > 0.15f)
        return "\"She's not coming back upright, sir. No bets till she does.\"";
    const Mark& m = m_marks[size_t(mark)];
    if (m.bet + amount > m_limit)
        return "\"" + std::string("$") + std::to_string(m_limit) + " a mark is my limit, sir.\"";
    return {};
}

WaveBook::News WaveBook::step(float hour, float sea, float roll, float ballast)
{
    if (m_reckoned.empty()) {
        if (m_reckoning.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return News::None;
        m_reckoned = m_reckoning.get();
    }
    m_ballast = ballast;
    const int bell = int(std::floor(hour * 2.0f + 1e-4f));
    const float into = hour * 2.0f - float(bell);
    News news = News::None;
    const bool away = m_hour >= 0.0f && (hour - m_hour > 0.06f || hour < m_hour - 0.01f); // you've been ashore
    if (away && riding() > 0) {
        m_paid = m_staked = riding();
        news = News::Refunded;
    }
    if (bell != m_bell || away) {
        if (m_stage == Stage::Counting && !away) {
            m_reached = std::max(m_port, m_starboard);
            m_staked = riding();
            m_paid = 0;
            for (const Mark& m : m_marks)
                if (m.bet > 0 && m_reached >= m.degrees)
                    m_paid += m.bet + m.bet * m.pays / m.to;
            m_bank -= m_paid - m_staked;
            m_smelled = m_pumped > 0.25f && m_paid > m_staked;
            if (m_smelled)
                m_shutUntil = hour + 1.0f;
            news = News::Settled;
        }
        m_bell = bell;
        open(hour, sea);
        if (away && into >= 0.5f && m_stage == Stage::Taking) // too late for this one
            m_stage = Stage::Counting;
    } else if (m_stage == Stage::Taking && into >= 0.5f) {
        m_stage = Stage::Counting;
        m_port = m_starboard = m_pumped = 0.0f;
        news = News::Closed;
    }
    m_hour = hour;
    if (m_stage == Stage::Counting)
        m_pumped = std::max(m_pumped, std::abs(ballast));
    m_starboard = std::max(m_starboard, degrees(roll));
    m_port = std::max(m_port, degrees(-roll));
    return news;
}

} // namespace deck
