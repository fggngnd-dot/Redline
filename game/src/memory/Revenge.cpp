#include "memory/Revenge.h"

#include "life/Census.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace sandbox::memory {

namespace {

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

// How much a wrong calls for settling (the worst one they hold).
float wrongOf(const PersonMemory& m)
{
    float w = 0.0f;
    for (const Impression& i : m.deeds)
        switch (i.deed) {
        case Deed::KinKilled: w = std::max(w, 1.0f); break;
        case Deed::FriendKilled: w = std::max(w, 0.62f); break;
        case Deed::Hurt: case Deed::Robbed: w = std::max(w, 0.55f); break;
        case Deed::KinHurt: w = std::max(w, 0.42f); break;
        case Deed::Threatened: w = std::max(w, 0.3f); break;
        case Deed::Needled: w = std::max(w, 0.12f); break;
        default: break;
        }
    return w;
}

} // namespace

const char* revengeStageName(RevengeStage s)
{
    switch (s) {
    case RevengeStage::None: return "none";
    case RevengeStage::Shun: return "shun";
    case RevengeStage::Threaten: return "threaten";
    case RevengeStage::Confront: return "confront";
    case RevengeStage::Ambush: return "ambush";
    case RevengeStage::Armed: return "armed";
    }
    return "?";
}

float revengeResolve(const PersonMemory& m, float nerve, double now)
{
    if (!m.grudge && m.attitude > -0.5f)
        return 0.0f;
    float r = wrongOf(m) * (0.35f + nerve) * (1.0f - 0.65f * m.fear);
    // Each try that came to nothing makes the next one harder (up to three steps).
    r += 0.14f * float(std::min<int>(m.revengeTries, 3));
    // Time: the first weeks burn hottest; after a season most let it go (not family).
    double newest = 0.0;
    for (const Impression& i : m.deeds)
        newest = std::max(newest, i.when);
    const double days = (now - newest) / 24.0;
    const double halfLife = m.has(Deed::KinKilled) ? 365.0 : 60.0;
    r *= float(std::pow(0.5, std::max(0.0, days - 7.0) / halfLife));
    return std::clamp(r, 0.0f, 1.0f);
}

RevengeStage revengeStage(float resolve)
{
    if (resolve <= 0.05f)
        return RevengeStage::None;
    if (resolve < 0.25f)
        return RevengeStage::Shun;
    if (resolve < 0.42f)
        return RevengeStage::Threaten;
    if (resolve < 0.62f)
        return RevengeStage::Confront;
    if (resolve < 0.82f)
        return RevengeStage::Ambush;
    return RevengeStage::Armed;
}

bool RevengeDirector::next(const MemoryStore& store, const life::Census& census, double now, glm::vec2 teo, RevengePlan& out) const
{
    const PersonMemory* best = nullptr;
    float bestResolve = 0.0f;
    for (const auto& [id, m] : store.all()) {
        if (!m.grudge || now - m.revengeAt < kCooldownHours)
            continue;
        const life::Resident r = census.resident(id);
        if (r.id == life::kNobody || r.gone || r.age < 16 || r.age > 75)
            continue;
        // Do they know where he goes? Near their home or work, or where they last saw him.
        const float near = std::min({glm::length(r.home - teo), r.workBx >= 0 ? glm::length(r.work - teo) : 1e9f,
                                     glm::length(m.lastWhere - teo)});
        if (near > reach)
            continue;
        const float res = revengeResolve(m, nerveOf(census, id), now);
        if (revengeStage(res) < RevengeStage::Confront || res <= bestResolve)
            continue;
        best = &m;
        bestResolve = res;
    }
    if (!best)
        return false;
    out = {};
    out.avenger = best->id;
    out.resolve = bestResolve;
    out.stage = revengeStage(bestResolve);
    // Who comes with them: family and close friends with the nerve for it.
    const int want = out.stage == RevengeStage::Confront ? 1 : 2;
    for (const Tie& t : tiesOf(census, best->id)) {
        if (int(out.crew.size()) >= want)
            break;
        if (t.id == best->lost || (t.kind != TieKind::Household && t.kind != TieKind::Kin && t.kind != TieKind::Friend))
            continue;
        const life::Resident c = census.resident(t.id);
        if (c.gone || c.age < 17 || c.age > 65 || nerveOf(census, t.id) < 0.45f)
            continue;
        out.crew.push_back(t.id);
    }
    const uint64_t h = mix(uint64_t(best->id) * 0x2545F491ull + uint64_t(best->revengeTries));
    switch (out.stage) {
    case RevengeStage::Confront: out.weapon = (h % 4 == 0) ? 2 : 0; break;      // fists, or a bat
    case RevengeStage::Ambush: out.weapon = (h % 3 == 0) ? 1 : 2; break;        // a knife or a bat
    case RevengeStage::Armed: out.weapon = 3; break;                             // a pistol
    default: break;
    }
    // What they shout.
    const std::string who = best->lost ? relationWord(census, best->id, best->lost, TieKind(best->lostTie)) : std::string();
    if (best->has(Deed::KinKilled) && !who.empty()) {
        static const char* const k[] = {"You killed %s! You're dead!", "That's for %s!", "Remember %s? I do!"};
        char buf[160];
        std::snprintf(buf, sizeof buf, k[h % 3], who.c_str());
        out.line = buf;
    } else if (best->has(Deed::FriendKilled) && !who.empty()) {
        char buf[160];
        std::snprintf(buf, sizeof buf, (h & 1) ? "This is for %s." : "You took %s from us.", who.c_str());
        out.line = buf;
    } else if (best->has(Deed::KinHurt) && !who.empty()) {
        char buf[160];
        std::snprintf(buf, sizeof buf, (h & 1) ? "You put hands on %s? Huh?" : "You did that to %s. Now it's you.", who.c_str());
        out.line = buf;
    } else {
        static const char* const k[] = {"Remember me? I remember you.", "Been looking for you.", "Thought you'd get away with it?"};
        out.line = k[h % 3];
    }
    return true;
}

void RevengeDirector::tried(MemoryStore& store, ResidentId avenger, double now)
{
    if (PersonMemory* m = store.find(avenger)) {
        m->revengeTries = uint8_t(std::min<int>(m->revengeTries + 1, 255));
        m->revengeAt = now;
    }
}

Memorial& Memorials::add(ResidentId who, const std::string& name, const glm::vec3& at, float yaw, double now)
{
    for (Memorial& m : m_all)
        if (glm::length(m.at - at) < 3.0f) {
            // Another death on the same spot: one memorial for them all.
            if (m.name.find(name) == std::string::npos)
                m.name += " & " + name;
            m.since = now;
            m.vigilHeld = false;
            return m;
        }
    Memorial m;
    m.who = who;
    m.name = name;
    m.at = at;
    m.yaw = yaw;
    m.since = now;
    m_all.push_back(m);
    return m_all.back();
}

void Memorials::step(double now)
{
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [&](const Memorial& m) { return now - m.since > kKeepHours; }),
                m_all.end());
    for (Memorial& m : m_all) {
        // People leave candles and flowers over the first days (up to a full spread).
        const double days = (now - m.since) / 24.0;
        m.candles = std::clamp(6 + int(days * 4.0), 6, 18);
        m.flowers = std::clamp(3 + int(days * 3.0), 3, 12);
    }
}

Memorial* Memorials::vigilDue(double now, double hourOfDay)
{
    if (hourOfDay < 19.0 || hourOfDay > 21.5)
        return nullptr;
    for (Memorial& m : m_all) {
        const double age = now - m.since;
        if (!m.vigilHeld && age > 12.0 && age < 48.0)
            return &m;
    }
    return nullptr;
}

void Memorials::save(std::ostream& f) const
{
    char buf[256];
    for (const Memorial& m : m_all) {
        std::string name = m.name;
        std::replace(name.begin(), name.end(), '|', '/');
        std::snprintf(buf, sizeof buf, "memorial %u %.2f %.2f %.2f %.3f %.4f %d |%s\n", m.who, double(m.at.x), double(m.at.y), double(m.at.z),
                      double(m.yaw), m.since, m.vigilHeld ? 1 : 0, name.c_str());
        f << buf;
    }
}

bool Memorials::loadLine(const std::string& line)
{
    if (line.rfind("memorial ", 0) != 0)
        return false;
    const auto bar = line.find('|');
    std::istringstream in(line.substr(9, bar == std::string::npos ? std::string::npos : bar - 9));
    Memorial m;
    int held = 0;
    if (in >> m.who >> m.at.x >> m.at.y >> m.at.z >> m.yaw >> m.since >> held) {
        m.vigilHeld = held != 0;
        m.name = bar == std::string::npos ? std::string() : line.substr(bar + 1);
        m_all.push_back(m);
    }
    return true;
}

} // namespace sandbox::memory
