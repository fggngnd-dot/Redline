#pragma once
// What Shy Town remembers about Teo (living city L3). Only people he has actually
// met get a record: the residents of life/Census.h are worked out from their ids
// and never saved, but a person's memory of Teo is, in the save file.
//
// Each record holds how often they've seen him and when last, how they feel about
// him (attitude -1..+1), how afraid they are, whether they know his name, and the
// few things he did that stuck (greeted them, needled them, hurt them, robbed them,
// did a crime in front of them...). Memory fades the way people's does: a
// forgetting curve whose strength grows with each meeting (spaced repetition), and
// that hardly fades at all for the frightening things (flashbulb memories). So the
// barista who sees him every morning knows him in a week; a stranger he passed once
// has forgotten his face by tomorrow; the man he robbed at gunpoint won't forget.
#include <glm/vec2.hpp>

#include <cstdint>
#include <iosfwd>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::memory {

using ResidentId = uint32_t;

enum class Deed : uint8_t {
    Met,         // just crossed paths (counted per meeting)
    Greeted,     // said hello
    Needled,     // insulted, squared up to
    Helped,      // gave them something, did them a turn
    Bought,      // a customer
    Threatened,  // a gun pointed their way
    Hurt,        // hit, shot, run down
    Robbed,      // took their money
    SawCrime,    // saw him do something
    SawKilling,  // saw him kill someone
    KinKilled,   // he killed someone of theirs (they heard; they know what he wore)
    KinHurt,     // he hurt or robbed someone of theirs (living city L7: family and close friends)
    FriendKilled, // he killed a friend of theirs, a workmate, a neighbour
    Count
};
const char* deedName(Deed d);
// How strongly a deed sticks (1 = an ordinary meeting; flashbulb memories far more).
float deedWeight(Deed d);
// How a deed moves their attitude to Teo (+ warmer, - colder).
float deedAttitude(Deed d);
// How afraid it leaves them (0..1).
float deedFear(Deed d);

struct Impression {
    Deed deed = Deed::Met;
    double when = 0.0;     // game hours (the body clock)
    glm::vec2 where{0.0f};
    uint32_t incident = 0; // the crime's incident id, if any
};

struct PersonMemory {
    ResidentId id = 0;
    double firstSeen = 0.0, lastSeen = 0.0; // game hours
    glm::vec2 lastWhere{0.0f};
    uint16_t meetings = 0;   // separate times they've seen him
    float attitude = 0.0f;   // -1 hates him .. +1 likes him
    float fear = 0.0f;       // 0..1
    float strength = 0.0f;   // the memory's stability: hours for recall to fall to 1/e
    bool knowsName = false;  // he told them, or they heard it
    bool hearsay = false;    // never met him: only heard about him (gossip, the news, a death in the family)
    bool told = false;       // has passed on what happened (gossip, life/../Social.h)
    bool grudge = false;     // wants to settle it with him personally
    uint32_t outfit = 0;     // what he wore when they last saw him (outfitHash)
    // Revenge (living city L7, memory/Revenge.h): how many times they've come after him, and when last.
    uint8_t revengeTries = 0;
    double revengeAt = -1e9;
    ResidentId lost = 0;     // the person close to them he killed or hurt (0: it was them)
    uint8_t lostTie = 0;     // how they were close (memory/Ties.h TieKind)
    std::vector<Impression> deeds; // the few that stuck (newest last, at most kMaxDeeds)
    static constexpr size_t kMaxDeeds = 8;

    // 0..1: how well they'd know him again now (the forgetting curve).
    float recall(double now) const;
    bool has(Deed d) const;
};

class MemoryStore {
public:
    const PersonMemory* find(ResidentId id) const;
    PersonMemory* find(ResidentId id);

    // A meeting: they saw him, at `where`, now. Repeated calls within one meeting
    // (the same `meetingKey`) count once.
    PersonMemory& saw(ResidentId id, double now, glm::vec2 where, uint32_t outfit, uint32_t meetingKey);
    // Something he did that they'll remember (also counts as seeing him).
    PersonMemory& note(ResidentId id, Deed deed, double now, glm::vec2 where, uint32_t incident = 0);

    // How well they'd recognise him now, in `outfit` (a change of clothes makes a
    // casual acquaintance hesitate; it doesn't fool someone who knows him).
    float recognition(ResidentId id, double now, uint32_t outfit) const;

    // Drop the faded, unremarkable records (a stranger he passed once, weeks ago).
    void forget(double now);
    size_t size() const { return m_people.size(); }
    void clear() { m_people.clear(); m_lastMeeting.clear(); }
    const std::unordered_map<ResidentId, PersonMemory>& all() const { return m_people; }
    std::unordered_map<ResidentId, PersonMemory>& all() { return m_people; }

    // Save lines "memory ..." (one per person) in the save file.
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

private:
    std::unordered_map<ResidentId, PersonMemory> m_people;
    std::unordered_map<ResidentId, uint32_t> m_lastMeeting;
};

} // namespace sandbox::memory

namespace sandbox {
struct SuspectDescription;
}
namespace sandbox::memory {
// What he's wearing, as one number: top, shirt, bottoms, shoes, hair, what he carries
// (the details a witness or a selfie picks out). Same clothes, same hash.
uint32_t outfitHash(const SuspectDescription& d);
} // namespace sandbox::memory
