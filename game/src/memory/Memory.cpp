#include "memory/Memory.h"

#include "services/Wanted.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace sandbox::memory {

namespace {
// One ordinary meeting is remembered for about a day (recall 1/e after 20 game hours);
// each further meeting makes it last longer (spacing effect), up to a couple of years.
constexpr float kFirstMeeting = 20.0f;
constexpr float kMaxStrength = 24.0f * 1500.0f;

// How many hours of staying power a deed adds to the memory: a hello hardly any, an insult a
// week or so, being robbed or hurt or seeing a killing years (flashbulb memories).
float deedHours(Deed d)
{
    switch (d) {
    case Deed::Greeted: case Deed::Bought: return 30.0f;
    case Deed::Needled: return 200.0f;
    case Deed::Helped: return 400.0f;
    case Deed::SawCrime: return 2500.0f;
    case Deed::Threatened: return 15000.0f;
    case Deed::Robbed: case Deed::Hurt: return 20000.0f;
    case Deed::SawKilling: return 30000.0f;
    case Deed::KinKilled: return 40000.0f;
    case Deed::KinHurt: return 12000.0f;
    case Deed::FriendKilled: return 25000.0f;
    default: return 0.0f;
    }
}
} // namespace

const char* deedName(Deed d)
{
    switch (d) {
    case Deed::Met: return "met";
    case Deed::Greeted: return "greeted";
    case Deed::Needled: return "needled";
    case Deed::Helped: return "helped";
    case Deed::Bought: return "bought";
    case Deed::Threatened: return "threatened";
    case Deed::Hurt: return "hurt";
    case Deed::Robbed: return "robbed";
    case Deed::SawCrime: return "saw-crime";
    case Deed::SawKilling: return "saw-killing";
    case Deed::KinKilled: return "kin-killed";
    case Deed::KinHurt: return "kin-hurt";
    case Deed::FriendKilled: return "friend-killed";
    default: return "?";
    }
}

float deedWeight(Deed d)
{
    switch (d) {
    case Deed::Met: return 1.0f;
    case Deed::Greeted: return 1.5f;
    case Deed::Bought: return 1.5f;
    case Deed::Needled: return 3.0f;
    case Deed::Helped: return 4.0f;
    case Deed::SawCrime: return 8.0f;
    case Deed::Threatened: return 25.0f;
    case Deed::Robbed: return 30.0f;
    case Deed::Hurt: return 30.0f;
    case Deed::SawKilling: return 40.0f;
    case Deed::KinKilled: return 50.0f;
    case Deed::KinHurt: return 20.0f;
    case Deed::FriendKilled: return 35.0f;
    default: return 1.0f;
    }
}

float deedAttitude(Deed d)
{
    switch (d) {
    case Deed::Greeted: return 0.12f;
    case Deed::Bought: return 0.08f;
    case Deed::Helped: return 0.4f;
    case Deed::Needled: return -0.35f;
    case Deed::SawCrime: return -0.25f;
    case Deed::Threatened: return -0.7f;
    case Deed::Hurt: return -0.9f;
    case Deed::Robbed: return -0.9f;
    case Deed::SawKilling: return -0.6f;
    case Deed::KinKilled: return -1.0f;
    case Deed::KinHurt: return -0.6f;
    case Deed::FriendKilled: return -0.8f;
    default: return 0.0f;
    }
}

float deedFear(Deed d)
{
    switch (d) {
    case Deed::Needled: return 0.1f;
    case Deed::SawCrime: return 0.3f;
    case Deed::Threatened: return 0.7f;
    case Deed::Hurt: return 0.6f;
    case Deed::Robbed: return 0.7f;
    case Deed::SawKilling: return 0.9f;
    case Deed::KinKilled: return 0.2f;
    case Deed::KinHurt: return 0.1f;
    case Deed::FriendKilled: return 0.15f;
    default: return 0.0f;
    }
}

float PersonMemory::recall(double now) const
{
    if (meetings == 0 && deeds.empty())
        return 0.0f;
    const double since = std::max(0.0, now - lastSeen);
    return float(std::exp(-since / std::max(1.0, double(strength))));
}

bool PersonMemory::has(Deed d) const
{
    return std::any_of(deeds.begin(), deeds.end(), [&](const Impression& i) { return i.deed == d; });
}

const PersonMemory* MemoryStore::find(ResidentId id) const
{
    const auto it = m_people.find(id);
    return it == m_people.end() ? nullptr : &it->second;
}

PersonMemory* MemoryStore::find(ResidentId id)
{
    const auto it = m_people.find(id);
    return it == m_people.end() ? nullptr : &it->second;
}

PersonMemory& MemoryStore::saw(ResidentId id, double now, glm::vec2 where, uint32_t outfit, uint32_t meetingKey)
{
    PersonMemory& m = m_people[id];
    if (m.id == 0) {
        m.id = id;
        m.firstSeen = now;
    }
    auto& last = m_lastMeeting[id];
    if (last != meetingKey && now - m.lastSeen <= 0.5)
        last = meetingKey; // (the same meeting: they went round the corner and came back)
    if ((last != meetingKey && now - m.lastSeen > 0.5) || m.meetings == 0) {
        last = meetingKey;
        // A new meeting: what's left of the old memory, refreshed and made sturdier. Meeting
        // again while they still half remember him strengthens it the most (the spacing effect).
        const float r = m.recall(now);
        const float gain = 1.0f + 1.6f * (1.0f - r * 0.5f);
        m.strength = m.meetings == 0 ? std::max(m.strength, kFirstMeeting) : std::min(kMaxStrength, std::max(m.strength, kFirstMeeting) * gain);
        m.meetings = uint16_t(std::min(65535, m.meetings + 1));
    }
    m.lastSeen = now;
    m.lastWhere = where;
    m.outfit = outfit;
    return m;
}

PersonMemory& MemoryStore::note(ResidentId id, Deed deed, double now, glm::vec2 where, uint32_t incident)
{
    PersonMemory& m = m_people[id];
    if (m.id == 0) {
        m.id = id;
        m.firstSeen = now;
    }
    const bool heard = deed == Deed::KinKilled || deed == Deed::KinHurt || deed == Deed::FriendKilled;
    if (m.meetings == 0 && !heard) {
        m.meetings = 1;
        m.hearsay = false;
    } else if (m.meetings == 0)
        m.hearsay = true;
    m.lastSeen = now;
    m.lastWhere = where;
    // How it sticks: a frightening thing is a flashbulb memory, good for years.
    m.strength = std::min(kMaxStrength, std::max(m.strength, kFirstMeeting) + deedHours(deed));
    m.attitude = std::clamp(m.attitude + deedAttitude(deed), -1.0f, 1.0f);
    m.fear = std::clamp(m.fear + deedFear(deed) * (1.0f - m.fear), 0.0f, 1.0f);
    // Keep the ones that matter: an ordinary hello replaces the oldest ordinary one.
    Impression i{deed, now, where, incident};
    if (m.deeds.size() >= PersonMemory::kMaxDeeds) {
        auto weakest = std::min_element(m.deeds.begin(), m.deeds.end(),
                                        [](const Impression& a, const Impression& b) { return deedWeight(a.deed) < deedWeight(b.deed); });
        if (deedWeight(weakest->deed) > deedWeight(deed))
            return m;
        m.deeds.erase(weakest);
    }
    m.deeds.push_back(i);
    return m;
}

float MemoryStore::recognition(ResidentId id, double now, uint32_t outfit) const
{
    const PersonMemory* m = find(id);
    if (!m)
        return 0.0f;
    float r = m->recall(now);
    if (m->meetings == 0)
        return outfit == m->outfit ? std::min(r, 0.75f) : 0.0f; // never met: only by the description they were given
    // Someone who's seen him once or twice goes by his clothes; someone who knows him, by his face.
    if (outfit != m->outfit && m->meetings < 6 && !m->knowsName)
        r *= 0.35f + 0.1f * float(m->meetings);
    return std::clamp(r, 0.0f, 1.0f);
}

void MemoryStore::forget(double now)
{
    for (auto it = m_people.begin(); it != m_people.end();) {
        const PersonMemory& m = it->second;
        const bool remarkable = !m.deeds.empty() || m.knowsName || std::abs(m.attitude) > 0.15f;
        if (!remarkable && m.recall(now) < 0.02f) {
            m_lastMeeting.erase(it->first);
            it = m_people.erase(it);
        } else
            ++it;
    }
}

void MemoryStore::save(std::ostream& f) const
{
    // memory id firstSeen lastSeen x z meetings attitude fear strength knowsName outfit nDeeds [deed when x z incident]...
    for (const auto& [id, m] : m_people) {
        char buf[256];
        std::snprintf(buf, sizeof buf, "memory %u %.4f %.4f %.1f %.1f %u %.3f %.3f %.2f %d %u %zu", id, m.firstSeen, m.lastSeen,
                      double(m.lastWhere.x), double(m.lastWhere.y), unsigned(m.meetings), double(m.attitude), double(m.fear),
                      double(m.strength), m.knowsName ? 1 : 0, m.outfit, m.deeds.size());
        f << buf;
        for (const Impression& i : m.deeds) {
            std::snprintf(buf, sizeof buf, " %d %.4f %.1f %.1f %u", int(i.deed), i.when, double(i.where.x), double(i.where.y), i.incident);
            f << buf;
        }
        f << " f" << (m.hearsay ? 1 : 0) << (m.told ? 1 : 0) << (m.grudge ? 1 : 0);
        if (m.revengeTries > 0 || m.lost) {
            std::snprintf(buf, sizeof buf, " r%u:%.3f:%u:%u", unsigned(m.revengeTries), m.revengeAt, m.lost, unsigned(m.lostTie));
            f << buf;
        }
        f << '\n';
    }
}

bool MemoryStore::loadLine(const std::string& line)
{
    if (line.rfind("memory ", 0) != 0)
        return false;
    std::istringstream in(line.substr(7));
    PersonMemory m;
    unsigned meetings = 0;
    int knows = 0;
    size_t n = 0;
    if (!(in >> m.id >> m.firstSeen >> m.lastSeen >> m.lastWhere.x >> m.lastWhere.y >> meetings >> m.attitude >> m.fear >> m.strength >>
          knows >> m.outfit >> n))
        return true; // (ours, but damaged: skipped)
    m.meetings = uint16_t(meetings);
    m.knowsName = knows != 0;
    for (size_t k = 0; k < n && k < PersonMemory::kMaxDeeds; ++k) {
        Impression i;
        int deed = 0;
        if (!(in >> deed >> i.when >> i.where.x >> i.where.y >> i.incident))
            break;
        i.deed = Deed(std::clamp(deed, 0, int(Deed::Count) - 1));
        m.deeds.push_back(i);
    }
    std::string flags;
    if (in >> flags && flags.size() == 4 && flags[0] == 'f') {
        m.hearsay = flags[1] == '1';
        m.told = flags[2] == '1';
        m.grudge = flags[3] == '1';
    }
    std::string rev;
    if (in >> rev && rev.size() > 2 && rev[0] == 'r') {
        unsigned tries = 0, lost = 0, tie = 0;
        double at = 0.0;
        if (std::sscanf(rev.c_str() + 1, "%u:%lf:%u:%u", &tries, &at, &lost, &tie) >= 2) {
            m.revengeTries = uint8_t(std::min(tries, 255u));
            m.revengeAt = at;
            m.lost = lost;
            m.lostTie = uint8_t(tie);
        }
    }
    if (m.id)
        m_people[m.id] = m;
    return true;
}

uint32_t outfitHash(const SuspectDescription& d)
{
    uint32_t h = 2166136261u; // FNV-1a over the clothes and the hair
    for (Trait t : {Trait::Top, Trait::Shirt, Trait::Bottoms, Trait::Shoes, Trait::Hair, Trait::Carrying}) {
        for (char c : d.get(t))
            h = (h ^ uint8_t(c)) * 16777619u;
        h = (h ^ 0x1Fu) * 16777619u;
    }
    return h ? h : 1u;
}

} // namespace sandbox::memory
