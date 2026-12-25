#include "body/Workouts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace sandbox::body {

namespace {

std::string percent(float fraction)
{
    char b[16];
    std::snprintf(b, sizeof b, "+%d%%", int(std::lround(fraction * 100.0f)));
    return b;
}

} // namespace

void Workouts::gain(WorkoutKind k, float amount)
{
    Stat& s = m_s[int(k)];
    if (s.today >= kSessionsPerDay) {
        if (!s.cappedSaid) {
            s.cappedSaid = true;
            m_notes.push_back({k, name(k), "You've trained enough for today.", 1.0f, false});
        }
        return;
    }
    if (s.windowLeft <= 0.0f) { // the first chunk opens a session
        s.windowLeft = kWindowHours;
        s.warned = false;
        s.session = 0.0f;
    }
    s.session = std::min(kSessionGoal, s.session + amount);
    if (s.session >= kSessionGoal - 1e-5f) {
        finish(k);
    } else {
        m_notes.push_back({k, name(k), percent(amount), s.session / kSessionGoal, false});
    }
}

void Workouts::finish(WorkoutKind k)
{
    Stat& s = m_s[int(k)];
    s.session = 0.0f;
    s.windowLeft = 0.0f;
    s.idle = 0.0f;
    ++s.today;
    m_fitness += 0.012f;
    if (s.level >= kMaxLevel) {
        s.progress = 0.0f;
        m_notes.push_back({k, name(k), "Workout complete. You're at your peak.", 1.0f, false});
        return;
    }
    s.progress += kSessionGoal;
    if (s.progress >= 1.0f - 1e-4f) {
        s.progress = 0.0f;
        ++s.level;
        m_fitness += 0.03f;
        m_notes.push_back({k, name(k), "Level up! Now level " + std::to_string(s.level) + ".", 1.0f, false});
    } else {
        m_notes.push_back({k, name(k), "Workout complete. " + percent(kSessionGoal) + " toward level " + std::to_string(s.level + 1) + ".",
                           1.0f, false});
    }
}

void Workouts::hours(WorkoutKind k, float h)
{
    Stat& s = m_s[int(k)];
    if (h <= 0.0f)
        return;
    // The day's session count resets every 24 game hours.
    s.dayClock += h;
    if (s.dayClock >= 24.0f) {
        s.dayClock = std::fmod(s.dayClock, 24.0f);
        s.today = 0;
        s.cappedSaid = false;
    }
    // The session window.
    if (s.windowLeft > 0.0f) {
        s.windowLeft -= h;
        if (!s.warned && s.windowLeft <= kWindowHours * 0.25f && s.windowLeft > 0.0f) {
            s.warned = true;
            m_notes.push_back({k, name(k), "Workout window closing...", s.session / kSessionGoal, false});
        }
        if (s.windowLeft <= 0.0f) {
            s.windowLeft = 0.0f;
            if (s.session > 0.0f)
                m_notes.push_back({k, "Workout incomplete", "Gains lost.", 0.0f, true});
            s.session = 0.0f;
            s.chunk = 0.0f;
        }
    }
    // Neglect.
    s.idle += h;
    if (s.idle >= kNeglectHours) {
        s.idle -= kNeglectHours;
        if (s.level > 1) {
            --s.level;
            s.progress = 0.0f;
            m_fitness -= 0.03f;
            m_notes.push_back({k, name(k), "You lost a level.", 0.0f, true});
        }
    }
}

void Workouts::step(const Doing& d, float realDt, float h)
{
    // Cardio: swimming counts for more, a chunk at a time.
    if (d.swimming || d.running || d.cycling) {
        Stat& c = m_s[int(WorkoutKind::Cardio)];
        c.chunk += realDt;
        const float chunkLen = d.swimming ? kSwimChunkSeconds : kRunChunkSeconds;
        if (c.chunk >= chunkLen) {
            c.chunk -= chunkLen;
            gain(WorkoutKind::Cardio, d.swimming ? 0.04f : 0.02f);
        }
    }
    // Strength: each blow that lands.
    if (d.blowsLanded > 0) {
        Stat& st = m_s[int(WorkoutKind::Strength)];
        st.chunk += float(d.blowsLanded);
        while (st.chunk >= 2.0f) { // a toast every two blows (+2%)
            st.chunk -= 2.0f;
            gain(WorkoutKind::Strength, 0.02f);
        }
    }
    for (int k = 0; k < kWorkoutKinds; ++k)
        hours(WorkoutKind(k), h);
}

void Workouts::passHours(float h)
{
    for (int k = 0; k < kWorkoutKinds; ++k)
        hours(WorkoutKind(k), h);
}

void Workouts::gymSession()
{
    Stat& s = m_s[int(WorkoutKind::Strength)];
    if (s.today >= kSessionsPerDay) {
        gain(WorkoutKind::Strength, kSessionGoal); // says "enough for today"
        return;
    }
    s.windowLeft = std::max(s.windowLeft, kWindowHours);
    s.session = 0.0f;
    gain(WorkoutKind::Strength, kSessionGoal);
}

float Workouts::takeFitness()
{
    const float f = m_fitness;
    m_fitness = 0.0f;
    return f;
}

std::vector<WorkoutNote> Workouts::takeNotes()
{
    std::vector<WorkoutNote> n;
    n.swap(m_notes);
    return n;
}

void Workouts::setLevel(WorkoutKind k, int level)
{
    m_s[int(k)].level = std::clamp(level, 1, kMaxLevel);
    m_s[int(k)].progress = 0.0f;
}

void Workouts::save(std::ostream& out) const
{
    for (int k = 0; k < kWorkoutKinds; ++k) {
        const Stat& s = m_s[k];
        out << "body workout " << k << " " << s.level << " " << s.progress << " " << s.idle << " " << s.today << " " << s.dayClock << "\n";
    }
}

bool Workouts::loadLine(const std::string& rest)
{
    std::istringstream in(rest);
    int k = -1;
    Stat s;
    if (!(in >> k >> s.level >> s.progress >> s.idle >> s.today >> s.dayClock) || k < 0 || k >= kWorkoutKinds)
        return false;
    s.level = std::clamp(s.level, 1, kMaxLevel);
    s.progress = std::clamp(s.progress, 0.0f, 1.0f);
    m_s[k] = s;
    return true;
}

std::vector<NeedNote> needNotes(const std::vector<std::string>& before, const std::vector<std::string>& now)
{
    const auto had = [&](const char* s) { return std::find(before.begin(), before.end(), s) != before.end(); };
    const auto has = [&](const char* s) { return std::find(now.begin(), now.end(), s) != now.end(); };
    std::vector<NeedNote> out;
    // Only on the way down: getting hungrier, more tired.
    if (has("Starving") && !had("Starving"))
        out.push_back({"Starving", "Health is draining. Eat something now.", 0});
    else if (has("Hungry") && !had("Hungry") && !had("Starving"))
        out.push_back({"Hungry", "Health recovery is affected until fed.", 0});
    if (has("Exhausted") && !had("Exhausted"))
        out.push_back({"Exhausted", "Aim and focus suffer until you sleep.", 1});
    else if (has("Tired") && !had("Tired") && !had("Exhausted"))
        out.push_back({"Tired", "Focus drains faster until you sleep.", 1});
    return out;
}

} // namespace sandbox::body
