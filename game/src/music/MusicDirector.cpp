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

const char* moodName(Mood m)
{
    switch (m) {
    case Mood::None: return "none";
    case Mood::Explore: return "explore";
    case Mood::Stealth: return "stealth";
    case Mood::Fight: return "fight";
    case Mood::Gunfight: return "gunfight";
    case Mood::Chase: return "chase";
    case Mood::CarChase: return "car chase";
    case Mood::Story: return "story";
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

float MusicDirector::random01()
{
    m_rng = m_rng * 1664525u + 1013904223u;
    return float(m_rng >> 8) / float(1u << 24);
}

std::string MusicDirector::exploreCue(const MusicInput& in) const
{
    if (in.storm > 0.55f)
        return "squall";
    return in.daylight > 0.3f ? "lake_effect" : "sodium_lights";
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

    // The action's intensity (heat, chases, fights): up at once, down slowly.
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

    // Car or foot: the chase cue follows after a few seconds in the new state.
    if (in.inCar != m_carChase) {
        m_carFor += dt;
        if (m_carFor >= switchHold || (m_mood != Mood::Chase && m_mood != Mood::CarChase)) { // (no chase yet: at once)
            m_carChase = in.inCar;
            m_carFor = 0.0f;
        }
    } else {
        m_carFor = 0.0f;
    }
    // Sneaking: a few seconds crouched before the stealth cue; it lingers a little after.
    m_sneakFor = in.sneaking ? m_sneakFor + dt : 0.0f;
    const bool stealthNow = in.sneaking && (in.detection > 0.02f || m_sneakFor > 3.0f);
    if (stealthNow) {
        m_stealthHold = 6.0f;
        m_stealthLevel = in.detection > 0.6f ? Intensity::Action : in.detection > 0.15f ? Intensity::Tension : Intensity::Calm;
    } else {
        m_stealthHold = std::max(0.0f, m_stealthHold - dt);
    }

    const Mood was = m_mood;
    const std::string wasCue = m_cue;
    std::string cue;
    Intensity level = Intensity::Out;
    Mood mood = Mood::None;
    if (in.wasted || in.busted) {
        mood = m_mood; // the cue stays for its last bars and the stinger
        cue = m_cue;
        level = Intensity::Out;
    } else if (!in.storyCue.empty()) {
        mood = Mood::Story;
        cue = in.storyCue;
        level = Intensity(std::clamp(in.storyLevel, -1, 4));
    } else if (m_level != Intensity::Out && (in.stars > 0 || m_mood == Mood::Chase || m_mood == Mood::CarChase)) {
        // (after losing them the chase cue cools on its own, step by step, to out)
        // The police: a chase (car or foot); not seen, it holds at tension (the escape).
        // In a car with the radio on, the radio carries one or two stars on its own.
        const bool radioCarries = m_carChase && in.radioOn && in.stars < 3;
        mood = m_carChase ? Mood::CarChase : Mood::Chase;
        cue = radioCarries ? std::string() : m_carChase ? "wheelman" : "heat";
        level = radioCarries ? Intensity::Out : m_level;
    } else if (m_level != Intensity::Out) {
        // A fight: shots make it a gunfight; fists alone, a brawl.
        const bool guns = in.sinceShot < combatWindow;
        mood = guns ? Mood::Gunfight : Mood::Fight;
        cue = guns ? "heat" : "knuckles";
        level = m_level == Intensity::Tension ? Intensity::Tension : Intensity::Action;
        if (!guns && in.fighting && in.sinceCombat < 3.0f)
            level = Intensity::Chase; // trading blows right now
    } else if (stealthNow || m_stealthHold > 0.0f) {
        mood = Mood::Stealth;
        cue = "low_profile";
        level = m_stealthLevel;
    } else {
        mood = Mood::Explore;
    }

    // Exploring: a piece now and then, never over the car radio.
    const bool action = mood != Mood::Explore && mood != Mood::None;
    if (action || (in.wasted || in.busted)) {
        m_pieceLeft = 0.0f;
        m_quiet = 0.0f;
        if (m_gap < 0.0f || action)
            m_gap = gapMin + (gapMax - gapMin) * 0.5f; // a breather after the action before any exploring piece
    } else {
        const bool radio = in.inCar && in.radioOn;
        if (m_pieceLeft > 0.0f) {
            m_pieceLeft -= dt;
            if (radio || !exploreMusic)
                m_pieceLeft = 0.0f; // the radio came on (or the setting went off): the piece bows out
            // A storm rolling in (or clearing) turns the piece toward it.
            const std::string now = exploreCue(in);
            if ((now == "squall") != (m_exploreCue == "squall"))
                m_exploreCue = now;
            if (m_pieceLeft <= 0.0f) {
                m_pieceLeft = 0.0f;
                m_quiet = 0.0f;
                m_gap = gapMin + (gapMax - gapMin) * random01();
            }
        } else {
            m_quiet += dt;
            if (m_gap < 0.0f)
                m_gap = firstQuiet;
            if (exploreMusic && !radio && m_quiet >= m_gap) {
                m_pieceLeft = pieceSeconds * (0.8f + 0.4f * random01());
                m_exploreCue = exploreCue(in);
            }
        }
        if (m_pieceLeft > 0.0f) {
            cue = m_exploreCue;
            // Moving through the city (driving with the radio off) lifts it a step.
            level = in.inCar ? Intensity::Tension : Intensity::Calm;
        } else {
            mood = Mood::None;
            cue = m_cue;
            level = Intensity::Out;
        }
    }

    // Spotted while sneaking: a meter fills (someone has seen Teo) and the stealth
    // cue gives a cold stab, once until the meters fall back.
    if (mood == Mood::Stealth && in.detection >= 0.95f && m_detection < 0.95f && stingers.empty())
        stingers.push_back("spotted");
    m_detection = in.detection;

    m_mood = mood;
    if (level == Intensity::Out && cue.empty())
        cue = m_cue; // fade the cue that's playing
    // A sudden turn (a fight or chase breaking into calm) cuts in on the beat.
    m_urgent = cue != wasCue && (mood == Mood::Fight || mood == Mood::Gunfight || mood == Mood::Chase || mood == Mood::CarChase) &&
               (was == Mood::None || was == Mood::Explore || was == Mood::Stealth);
    m_cue = cue;
    m_out = level;
    return stingers;
}

} // namespace sandbox::music
