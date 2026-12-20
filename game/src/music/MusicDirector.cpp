#include "music/MusicDirector.h"

#include <algorithm>

namespace sandbox::music {

const char* intensityName(Intensity i)
{
    switch (i) {
    case Intensity::Out: return "out";
    case Intensity::Calm: return "calm";
    case Intensity::Tension: return "tension";
    case Intensity::Action: return "action";
    case Intensity::Chase: return "chase";
    case Intensity::Heat: return "heat";
    }
    return "?";
}

Intensity MusicDirector::wanted(const MusicInput& in, float combatWindow)
{
    if (in.wasted || in.busted)
        return Intensity::Out;
    int level = 0;
    if (in.stars > 0)
        level = !in.seen ? 1 : in.stars >= 4 ? 4 : in.stars >= 2 ? 3 : 2;
    if (in.fighting || in.sinceCombat < combatWindow)
        level = std::max(level, 2);
    return level == 0 ? Intensity::Out : Intensity(level);
}

std::vector<std::string> MusicDirector::update(const MusicInput& in, float dt)
{
    std::vector<std::string> stingers;
    // The big moments first.
    if (in.wasted && !m_wasted)
        stingers.push_back("wasted");
    else if (in.stars > m_stars && !in.wasted && !in.busted)
        stingers.push_back("star_up");
    else if (in.stars == 0 && m_stars > 0 && !in.wasted && !in.busted && !m_busted)
        stingers.push_back("evaded"); // lost them (not caught, not dead)
    m_stars = in.stars;
    m_wasted = in.wasted;
    m_busted = in.busted;

    const Intensity want = wanted(in, combatWindow);
    if (want == Intensity::Out && (in.wasted || in.busted)) {
        m_level = Intensity::Out; // it's over: no hanging on
        m_lowerFor = 0.0f;
    } else if (int(want) >= int(m_level)) {
        m_level = want;
        m_lowerFor = 0.0f;
    } else {
        m_lowerFor += dt;
        if (m_lowerFor >= holdDown) {
            // Down one step at a time (a chase cools to action, then tension, then out).
            const int next = int(m_level) - 1;
            m_level = Intensity(std::max(int(want), next <= 0 ? -1 : next));
            m_lowerFor = 0.0f;
        }
    }
    return stingers;
}

} // namespace sandbox::music
