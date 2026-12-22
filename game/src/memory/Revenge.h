#pragma once
// Living city L7: people who come after Teo themselves, and how the city mourns.
//
// Revenge builds by steps, as it does in life: most people who hate him only shun him
// (won't serve him, glare, cross the street); some threaten him when they see him; a few
// come at him with a friend or two behind them; fewer still wait for him where he's been
// seen; and for the worst wrongs, with nerve enough, a relative comes armed. Each try that
// fails (he walks away, or puts them down) makes the next likelier to be worse. Fear holds
// people back, and so does time. Personal only: nobody is promoted, nobody runs a crew of
// rivals (the Nemesis patent, US 10,926,179, covers hierarchies of that kind).
//
// Where someone is killed, a memorial goes up: candles, flowers, a photo, a few notes; the
// evening after, the family and friends hold a vigil there.
#include "memory/Memory.h"
#include "memory/Ties.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::life {
class Census;
}

namespace sandbox::memory {

enum class RevengeStage : uint8_t { None, Shun, Threaten, Confront, Ambush, Armed };
const char* revengeStageName(RevengeStage s);

// How badly they want to settle it (0..1) and what that comes to now.
float revengeResolve(const PersonMemory& m, float nerve, double now);
RevengeStage revengeStage(float resolve);

struct RevengePlan {
    ResidentId avenger = 0;
    std::vector<ResidentId> crew; // friends or family who come with them
    RevengeStage stage = RevengeStage::None;
    uint8_t weapon = 0;           // combat::WeaponId (0 fists, 1 knife, 2 bat, 3 pistol)
    std::string line;             // what they shout when they see him ("You killed my brother!")
    float resolve = 0.0f;
};

class RevengeDirector {
public:
    // Who comes after him next, if anyone: the most determined of those with a grudge whose
    // home, work or last sight of him is near `teo`, and whose last try was long enough ago.
    bool next(const MemoryStore& store, const life::Census& census, double now, glm::vec2 teo, RevengePlan& out) const;
    // A try was made (it heats up the next one, and holds them back a while).
    static void tried(MemoryStore& store, ResidentId avenger, double now);
    // Game hours between tries (they gather themselves, find out where he goes).
    static constexpr double kCooldownHours = 20.0;
    float reach = 900.0f; // metres from their home, work or where they last saw him
};

struct Memorial {
    ResidentId who = 0;
    std::string name;      // their name, on the photo and the notes
    glm::vec3 at{0.0f};
    float yaw = 0.0f;      // which way it faces (towards the street)
    double since = 0.0;    // game hours
    bool vigilHeld = false;
    int candles = 6, flowers = 3; // grows as people come by
};

class Memorials {
public:
    Memorial& add(ResidentId who, const std::string& name, const glm::vec3& at, float yaw, double now);
    // Old ones cleared away (two weeks), people adding to the fresh ones.
    void step(double now);
    // A memorial whose vigil is due now (the evening after: 7 to 9:30 PM), or null.
    Memorial* vigilDue(double now, double hourOfDay);
    const std::vector<Memorial>& all() const { return m_all; }
    std::vector<Memorial>& all() { return m_all; }
    void clear() { m_all.clear(); }
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);
    static constexpr double kKeepHours = 24.0 * 14.0;

private:
    std::vector<Memorial> m_all;
};

} // namespace sandbox::memory
