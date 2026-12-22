#include "Regard.h"

#include <algorithm>
#include <cmath>

namespace deck {

Regard::Moment Regard::result(int gain, int limit)
{
    if (gain == 0)
        return Moment::Nothing;
    // A quarter of the table's limit is a bet worth watching.
    const float size = std::clamp(std::sqrt(std::abs(float(gain)) / (0.25f * float(std::max(limit, 1)))), 0.1f, 1.6f);
    if (gain > 0) {
        m_streak = std::max(m_streak, 0) + 1;
        // Out of a hole people warm to you slowly.
        m_buzz = std::min(1.0f, m_buzz + (0.05f + 0.24f * size) * (1.0f + 0.12f * float(std::min(m_streak - 1, 5))));
        return size > 1.4f ? Moment::BigWin : size > 0.75f || m_streak >= 4 ? Moment::GoodWin : Moment::Win;
    }
    m_streak = std::min(m_streak, 0) - 1;
    m_buzz = std::max(-1.0f, m_buzz - (0.04f + 0.17f * size));
    return size > 0.9f ? Moment::BadLoss : Moment::Loss;
}

void Regard::step(float dt, bool playing)
{
    m_buzz *= std::exp(-dt / (playing ? 240.0f : 110.0f)); // talk dies down, faster when you stop
    if (!playing && std::abs(m_buzz) < 0.1f)
        m_streak = 0;
}

int Regard::onlookers(int most) const
{
    return m_buzz < 0.18f ? 0 : std::clamp(1 + int((m_buzz - 0.18f) / 0.72f * float(most)), 1, most);
}

} // namespace deck
