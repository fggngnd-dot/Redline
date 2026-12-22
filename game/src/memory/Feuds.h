#pragma once

// Living city L13: residents' own feuds. Not everything in Shy Town is about Teo:
// neighbours fall out over noise, parking spots and dogs, exes and old friends over
// money, brothers over Ma, workmates over who took the credit. When the two of them
// meet in the street it comes out: words across the sidewalk, or fists.
//
// Feuds come from the census ties (memory/Ties.h), the same every run and the same
// from either side (a pair feuds or doesn't by a hash of the pair). Only what has
// happened since (clashes, heat, made up) is saved.
//
// Grudges stay personal and between the two people: nobody ranks up or recruits
// (see the note on the Nemesis patent in the plan doc).

#include "memory/Memory.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::life {
class Census;
}

namespace sandbox::memory {

enum class FeudCause : uint8_t { Noise, Parking, Dog, Ex, Money, Family, Work, Count };
const char* feudCauseName(FeudCause c);

// What happens when the two of them run into each other.
enum class Clash : uint8_t { None, Words, Blows };

struct Feud {
    ResidentId a = 0, b = 0; // a < b
    FeudCause cause = FeudCause::Noise;
    float heat = 0.0f;       // 0 let it go .. 1 out for blood (as of `since`)
    float baseHeat = 0.0f;   // how they've always felt: heat drifts back to it
    double since = 0.0;      // game hours when `heat` was last set
    double lastClash = -1e9; // game hours
    uint16_t clashes = 0;
    bool settled = false;    // made it up, or one of them moved away or died
};

class FeudBook {
public:
    // Of ties of these kinds, about this many in a thousand pairs are at odds.
    static constexpr int kNeighbourPerMille = 16, kWorkPerMille = 10, kKinPerMille = 12, kFriendPerMille = 8;
    static constexpr double kCooldownHours = 18.0; // they don't go at it twice in one day
    static constexpr double kFadeHours = 240.0;    // heat drifts back to where it was over ~10 days

    explicit FeudBook(const life::Census& census) : m_census(&census) {}
    // A new world (another year, another seed: Simulation::setWorld) comes with its own census.
    // What's happened between people is kept (back home, the same census, the same ids); the
    // ties are worked out afresh from the new one.
    void setCensus(const life::Census& census)
    {
        m_census = &census;
        m_cache.clear();
    }

    // The feuds `id` is in (usually none, sometimes one or two), with their state now.
    std::vector<Feud> feudsOf(ResidentId id, double now) const;
    // The pair's feud as of `now` (cause Count and heat 0 if they aren't feuding).
    Feud feud(ResidentId a, ResidentId b, double now) const;
    bool feuding(ResidentId a, ResidentId b, double now) const;
    // What happens if they meet now: nothing (cooled off, or met today), words, or blows.
    Clash clashKind(const Feud& f, double now) const;
    // They met and it came out: heat goes up, and after a few fights one of them lets it go.
    void record(ResidentId a, ResidentId b, Clash kind, double now);
    // Over: one moved away or died, or they made up.
    void settle(ResidentId a, ResidentId b, double now);
    // Dev menu and tests: these two are at odds now, whatever the census says.
    void start(ResidentId a, ResidentId b, FeudCause cause, float heat, double now);

    // What they shout: the one who starts it, then the reply. `name` is the other's first name.
    static std::string opener(FeudCause c, const std::string& name, uint64_t seed);
    static std::string reply(FeudCause c, uint64_t seed);

    int touched() const { return int(m_state.size()); }
    // "feud a b cause heat since lastClash clashes settled" lines.
    void save(std::string& out) const;
    template <class F>
    void save(F& f) const
    {
        std::string s;
        save(s);
        f << s;
    }
    bool loadLine(const std::string& line);
    void clear()
    {
        m_state.clear();
        m_cache.clear();
    }

private:
    const life::Census* m_census;
    std::unordered_map<uint64_t, Feud> m_state;                       // pairs something has happened to
    mutable std::unordered_map<ResidentId, std::vector<Feud>> m_cache; // census feuds by resident (base state)
    static uint64_t key(ResidentId a, ResidentId b);
    const std::vector<Feud>& baseFeuds(ResidentId id) const;
    Feud now(const Feud& base, double t) const;
};

} // namespace sandbox::memory
