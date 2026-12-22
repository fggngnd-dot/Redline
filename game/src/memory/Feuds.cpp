#include "memory/Feuds.h"

#include "life/Census.h"
#include "memory/Ties.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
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

float unit(uint64_t x) { return float(mix(x) >> 40) / float(1ull << 24); }

template <size_t N>
const char* pickLine(const char* const (&lines)[N], uint64_t seed)
{
    return lines[mix(seed) % N];
}

} // namespace

const char* feudCauseName(FeudCause c)
{
    switch (c) {
    case FeudCause::Noise: return "noise";
    case FeudCause::Parking: return "a parking spot";
    case FeudCause::Dog: return "a dog";
    case FeudCause::Ex: return "a break-up";
    case FeudCause::Money: return "money owed";
    case FeudCause::Family: return "family";
    case FeudCause::Work: return "work";
    default: return "nothing";
    }
}

uint64_t FeudBook::key(ResidentId a, ResidentId b)
{
    if (a > b)
        std::swap(a, b);
    return (uint64_t(a) << 32) | b;
}

const std::vector<Feud>& FeudBook::baseFeuds(ResidentId id) const
{
    if (auto it = m_cache.find(id); it != m_cache.end())
        return it->second;
    if (m_cache.size() > 20000)
        m_cache.clear(); // (only the people about matter: start again rather than grow)
    std::vector<Feud>& out = m_cache[id];
    for (const Tie& t : tiesOf(*m_census, id)) {
        int perMille = 0;
        switch (t.kind) {
        case TieKind::Neighbour: perMille = kNeighbourPerMille; break;
        case TieKind::Workmate: perMille = kWorkPerMille; break;
        case TieKind::Kin: perMille = kKinPerMille; break;
        case TieKind::Friend: perMille = kFriendPerMille; break;
        default: break; // (the people they live with: another story)
        }
        const uint64_t k = key(id, t.id);
        if (perMille == 0 || mix(k ^ 0xFE0D0001ull) % 1000 >= uint64_t(perMille))
            continue;
        Feud f;
        f.a = std::min(id, t.id);
        f.b = std::max(id, t.id);
        const float u = unit(k ^ 0xFE0D0002ull);
        switch (t.kind) {
        case TieKind::Neighbour: f.cause = u < 0.45f ? FeudCause::Noise : u < 0.8f ? FeudCause::Parking : FeudCause::Dog; break;
        case TieKind::Workmate: f.cause = u < 0.7f ? FeudCause::Work : FeudCause::Money; break;
        case TieKind::Kin: f.cause = u < 0.7f ? FeudCause::Family : FeudCause::Money; break;
        default: f.cause = u < 0.55f ? FeudCause::Ex : FeudCause::Money; break;
        }
        // Most feuds simmer; a few are bad.
        const float h = unit(k ^ 0xFE0D0003ull);
        f.heat = 0.12f + 0.7f * h * h;
        f.baseHeat = f.heat;
        out.push_back(f);
        if (out.size() >= 2)
            break;
    }
    return out;
}

Feud FeudBook::now(const Feud& base, double t) const
{
    auto it = m_state.find(key(base.a, base.b));
    if (it == m_state.end())
        return base;
    Feud f = it->second;
    // Heat drifts back toward how they've always felt about each other.
    const float k = float(std::exp(-std::max(0.0, t - f.since) / kFadeHours));
    f.heat = f.baseHeat + (f.heat - f.baseHeat) * k;
    return f;
}

std::vector<Feud> FeudBook::feudsOf(ResidentId id, double t) const
{
    std::vector<Feud> out;
    for (const Feud& f : baseFeuds(id))
        out.push_back(now(f, t));
    // Ones started by hand (the dev menu) that the census doesn't give.
    for (const auto& [k, f] : m_state)
        if ((f.a == id || f.b == id) && std::none_of(out.begin(), out.end(), [&](const Feud& o) { return o.a == f.a && o.b == f.b; }))
            out.push_back(now(f, t));
    return out;
}

Feud FeudBook::feud(ResidentId a, ResidentId b, double t) const
{
    const uint64_t k = key(a, b);
    for (ResidentId side : {a, b})
        for (const Feud& f : baseFeuds(side))
            if (key(f.a, f.b) == k)
                return now(f, t);
    if (auto it = m_state.find(k); it != m_state.end())
        return now(it->second, t);
    Feud none;
    none.a = std::min(a, b);
    none.b = std::max(a, b);
    none.cause = FeudCause::Count;
    return none;
}

bool FeudBook::feuding(ResidentId a, ResidentId b, double t) const
{
    const Feud f = feud(a, b, t);
    return f.cause != FeudCause::Count && !f.settled;
}

Clash FeudBook::clashKind(const Feud& f, double t) const
{
    if (f.cause == FeudCause::Count || f.settled || f.heat < 0.15f || t - f.lastClash < kCooldownHours)
        return Clash::None;
    // Words, mostly; it comes to blows when it's bad, more often each time they've met.
    return f.heat + 0.05f * float(std::min<int>(f.clashes, 4)) >= 0.62f ? Clash::Blows : Clash::Words;
}

void FeudBook::record(ResidentId a, ResidentId b, Clash kind, double t)
{
    Feud f = feud(a, b, t);
    if (f.cause == FeudCause::Count)
        return;
    f.since = t;
    f.lastClash = t;
    ++f.clashes;
    f.heat = std::min(1.0f, f.heat + (kind == Clash::Blows ? 0.12f : 0.06f));
    // After a fight or two, some let it go (or are made to: a night in a cell, a word from family).
    if (kind == Clash::Blows && f.clashes >= 2 && unit(key(a, b) ^ (0xFE0D0010ull + f.clashes)) < 0.35f)
        f.settled = true;
    m_state[key(a, b)] = f;
}

void FeudBook::settle(ResidentId a, ResidentId b, double t)
{
    Feud f = feud(a, b, t);
    if (f.cause == FeudCause::Count)
        return;
    f.settled = true;
    f.since = t;
    m_state[key(a, b)] = f;
}

void FeudBook::start(ResidentId a, ResidentId b, FeudCause cause, float heat, double t)
{
    Feud f;
    f.a = std::min(a, b);
    f.b = std::max(a, b);
    f.cause = cause;
    f.heat = heat;
    f.baseHeat = heat;
    f.since = t;
    const Feud base = feud(a, b, t);
    if (base.cause != FeudCause::Count) {
        f.cause = base.cause;
        f.clashes = base.clashes;
    }
    m_state[key(a, b)] = f;
    // (a hand-made feud keeps its heat: it's the base for the census too)
    for (ResidentId side : {a, b})
        if (auto it = m_cache.find(side); it != m_cache.end())
            for (Feud& c : it->second)
                if (key(c.a, c.b) == key(a, b))
                    c.heat = heat;
}

std::string FeudBook::opener(FeudCause c, const std::string& name, uint64_t seed)
{
    static const char* const noise[] = {"three in the morning, again! Turn it down!", "some of us work for a living, you know that?",
                                        "I can hear your TV through the wall. Every. Night.", "you and your parties. I called the city on you."};
    static const char* const parking[] = {"that's my spot. I shovelled that spot!", "you moved my chairs again, didn't you?",
                                          "you blocked my garage. Third time this week.", "my spot, my chairs. Learn the rules."};
    static const char* const dog[] = {"your dog did its business on my lawn again.", "keep that dog on a leash or I'm calling Animal Control.",
                                      "that mutt barked all night!", "you gonna pick that up, or what?"};
    static const char* const ex[] = {"you've got some nerve showing your face round here.", "you kept my records. All of 'em.",
                                     "tell your new friend he can have you.", "three years, and you walk out with a text?"};
    static const char* const money[] = {"where's my four hundred bucks?", "you said Friday. It's been six Fridays.",
                                        "you owe me, and everybody knows it.", "you still got my drill too, don't you?"};
    static const char* const family[] = {"Ma's been asking why you never call.", "you didn't even come to Thanksgiving.",
                                         "you sold Pop's car. His car!", "don't you walk away from me, I'm your brother!"};
    static const char* const work[] = {"you took the credit for my numbers.", "you got me written up, you rat.",
                                       "you told the boss I was late. I was NOT late.", "you took my shift and my tips."};
    const char* line = "";
    switch (c) {
    case FeudCause::Noise: line = pickLine(noise, seed); break;
    case FeudCause::Parking: line = pickLine(parking, seed); break;
    case FeudCause::Dog: line = pickLine(dog, seed); break;
    case FeudCause::Ex: line = pickLine(ex, seed); break;
    case FeudCause::Money: line = pickLine(money, seed); break;
    case FeudCause::Family: line = pickLine(family, seed); break;
    case FeudCause::Work: line = pickLine(work, seed); break;
    default: break;
    }
    std::string s = name.empty() ? std::string("Hey! ") : "Hey, " + name + "! ";
    std::string l = line;
    if (!l.empty())
        l[0] = char(std::toupper(static_cast<unsigned char>(l[0])));
    return s + l;
}

std::string FeudBook::reply(FeudCause c, uint64_t seed)
{
    static const char* const neighbour[] = {"It's called a life. Get one.", "Call whoever you want.", "You don't own the street!",
                                            "Mind your own business for once."};
    static const char* const ex[] = {"Not here. Not now.", "Keep walking.", "You're still doing this?", "I'm not having this again."};
    static const char* const money[] = {"I said I'd pay you!", "Keep your voice down!", "You'll get it, relax.", "Like you never borrowed nothing."};
    static const char* const family[] = {"Don't you bring Ma into this.", "You don't know the half of it.", "Same old you.",
                                         "Go home. You're embarrassing yourself."};
    static const char* const work[] = {"Take it up with HR.", "Maybe show up on time.", "Not my fault you're slow.", "You want the job, earn it."};
    switch (c) {
    case FeudCause::Noise:
    case FeudCause::Parking:
    case FeudCause::Dog: return pickLine(neighbour, seed);
    case FeudCause::Ex: return pickLine(ex, seed);
    case FeudCause::Money: return pickLine(money, seed);
    case FeudCause::Family: return pickLine(family, seed);
    case FeudCause::Work: return pickLine(work, seed);
    default: return "What?";
    }
}

void FeudBook::save(std::string& out) const
{
    char buf[160];
    for (const auto& [k, f] : m_state) {
        std::snprintf(buf, sizeof buf, "feud %u %u %d %.4f %.4f %.3f %.3f %u %d\n", f.a, f.b, int(f.cause), double(f.heat), double(f.baseHeat),
                      f.since, f.lastClash, unsigned(f.clashes), f.settled ? 1 : 0);
        out += buf;
    }
}

bool FeudBook::loadLine(const std::string& line)
{
    if (line.rfind("feud ", 0) != 0)
        return false;
    std::istringstream in(line.substr(5));
    Feud f;
    int cause = 0, settled = 0;
    unsigned clashes = 0;
    if (!(in >> f.a >> f.b >> cause >> f.heat >> f.baseHeat >> f.since >> f.lastClash >> clashes >> settled))
        return true; // (ours, but broken: skip it)
    f.cause = FeudCause(std::clamp(cause, 0, int(FeudCause::Count) - 1));
    f.clashes = uint16_t(clashes);
    f.settled = settled != 0;
    m_state[key(f.a, f.b)] = f;
    return true;
}

} // namespace sandbox::memory
