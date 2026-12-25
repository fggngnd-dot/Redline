#pragma once
// The living city (L1): who is out on the street around Teo right now, and
// how busy each street is, worked out from the residents' own days.
//
//   * The clock: game hours since day 1 (a Monday) at midnight, the date
//     (weather/Seasons.h) and the weather. A day's plans use that day's
//     normal temperature and a wet-or-dry roll, so they stay put all day;
//     rain falling now sends people indoors on top of that.
//   * Ballgames and football: Lakeview Field hosts about 81 home games from
//     late March to late September (mostly 1:20 PM starts, some 7:05 PM
//     night games on weekdays), Lakefront Stadium a home game every other
//     Sunday from September to December. Fans plan their day round them.
//   * Crowds: how many people are outdoors on the blocks round a point,
//     from a sample of the people who live and work there (their own day
//     plans) plus visitors to what's there (the beach in season, the park,
//     the ballpark before and after a game, bars at closing time).
//   * Walkers: when the street needs another person, a resident whose plan
//     puts them outdoors right there right now, with where they're going.
//     Failing that, someone from further off passing through, still a real
//     resident with a name and a home.
//
// Everything is worked out on demand and cached for 10 game minutes; nothing
// is saved, so the same street at the same time has the same people.

#include "Calendar.h"
#include "Census.h"
#include "Changes.h"
#include "Routine.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::life {

struct Walker {
    Resident who;
    Whereabouts where;
    bool hasDest = false;  // heading somewhere on foot (else: strolling, jogging, walking the dog...)
    glm::vec2 dest{0.0f};  // the door (or El stop, or park spot) they're walking to
    int destBx = 0, destBz = 0;
    bool passerBy = false; // not from round here: passing through
};

struct GameDay {
    bool on = false;
    float start = 0.0f, end = 0.0f; // hours
    int bx = 0, bz = 0;             // the stadium's block
    bool football = false;
};

class LifeSystem {
public:
    explicit LifeSystem(const World& world);
    ~LifeSystem();

    const Census& census() const { return *m_census; }
    // How lives have moved on since the game began (life/Changes.h): saved, and applied by
    // census().resident().
    LifeChanges& changes() { return m_changes; }
    const LifeChanges& changes() const { return m_changes; }
    const World& world() const { return m_world; }

    // The clock and the weather (call every step; cheap when nothing changes).
    void setTime(double clockHours, float dayOfYear, float rainRate);
    double clock() const { return m_clock; }
    int day() const;
    float hour() const;
    int weekday() const { return day() % 7; }
    float dayOfYear() const { return m_dayOfYear; }
    bool raining() const { return m_rain > 0.4f; }

    DayContext context(int day) const;
    GameDay gameOn(int day) const;
    // What's on that day (life/Calendar.h), and what's on at a block right now.
    const std::vector<Happening>& happenings(int day) const;
    const Happening* happeningAt(int bx, int bz) const;
    // Where someone is now.
    Whereabouts whereNow(const Resident& r) const;

    // How many people are outdoors round a point (people per block, smoothed
    // over the blocks around), and that as a sidewalk fullness (1 = a busy
    // downtown lunch hour), for the pedestrian spawner.
    float outdoorsAt(glm::vec2 p);
    float crowdAt(glm::vec2 p);

    // A resident to put on the street at `at` (not one of `active`). `seed`
    // varies the pick. False if nobody fits (the spawner then makes no one).
    bool pickWalker(glm::vec2 at, uint64_t seed, const std::vector<ResidentId>& active, Walker& out);

    // People coming out of a door near `at` (within `radius` m) right now: setting off from
    // home, out of work for lunch or at the end of the shift, out of the bar. Each Walker's
    // `where.from` is the door. Looks at up to `budget` people a call (round the 3x3 blocks).
    int departures(glm::vec2 at, float radius, const std::vector<ResidentId>& active, int budget, std::vector<Walker>& out);

    // Someone walking along with them: a partner or housemate, else a workmate (kNobody if none).
    ResidentId companionFor(const Resident& r, uint64_t seed) const;

    // Stats (dev menu, tests).
    struct Stats {
        int picks = 0, locals = 0, passersBy = 0, misses = 0, evaluations = 0;
    };
    const Stats& stats() const { return m_stats; }
    void resetStats() { m_stats = {}; }

    // Tuning: people outdoors on a block that makes the sidewalk "full" (1.0).
    float fullBlock = 55.0f;

private:
    const World& m_world;
    std::unique_ptr<Census> m_census;
    LifeChanges m_changes;
    double m_clock = 8.0;
    float m_dayOfYear = 172.0f;
    float m_rain = 0.0f;
    int m_wrigglyBx = -1, m_wrigglyBz = -1, m_shoulderBx = -1, m_shoulderBz = -1;
    Stats m_stats;
    struct Cached {
        int slot = -1;
        float outdoors = 0.0f;
    };
    std::unordered_map<uint64_t, Cached> m_blockCache;
    float blockOutdoors(int bx, int bz);
    float visitors(int bx, int bz) const;
    uint32_t m_departureCursor = 0;
    // The calendar's places, found once: Millennial Park, Grant-ed Park, the lakefront, the neighbourhood parks.
    glm::ivec2 m_legume{-1}, m_grantPark{-1};
    std::vector<glm::ivec2> m_beaches, m_parks, m_homeBlocks;
    mutable int m_happeningsDay = -1, m_happeningsDoy = -1;
    mutable std::vector<Happening> m_happenings;
    bool walkerFrom(const Resident& r, const Whereabouts& w, bool passer, Walker& out);
};

} // namespace sandbox::life
