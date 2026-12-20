#pragma once
// Shy Town at night (crowds C2): every bar, tavern, lounge and club on the
// map, open to its real hours, as full as the night makes it, with the life
// outside its door.
//
// Hours follow Chicago's liquor licences: a tavern licence pours until 2 AM
// (3 AM on Saturday night); a late-hour licence until 4 AM (5 AM on
// Saturday night). Dance clubs open at 10 PM Thursday to Sunday and run on
// the late licence; corner taverns open in the morning for the regulars;
// beer gardens only from May to mid-October.
//
// How full a place is comes from the hour (after-work drinks, the late
// rush, last call), the night of the week (Friday and Saturday, a quiet
// Monday), the season and the weather (rain keeps people home; clubs care
// less), and game days (the sports bars near Wriggly Field fill before
// first pitch and again after the last out).
//
// Outside, close to Teo, the door has its people, all real pedestrians
// (residents over 21 where the living city has one to give): smokers a
// legal 15 feet (4.6 m) from the door (Illinois' Smoke Free Act), friends
// talking on the sidewalk, a doorman checking IDs on weekend nights, and at
// the clubs a line down the wall with a bouncer letting a few in at a time.
// People walk up and go in, and come out and head off, a few of them none
// too steady late on; at closing time the place empties onto the sidewalk.
//
// The venue list is public for the radio (GameRadio::venueRadios plays each
// open place's music through its walls) and anything else that needs it.

#include "places/PlaceCatalog.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
class World;
class PedestrianSystem;
struct Pedestrian;
namespace life {
class LifeSystem;
}
} // namespace sandbox

namespace sandbox::crowds {

struct NightVenue {
    enum class Kind : uint8_t { Club, Bar, Lounge, Tavern, Dive };
    uint32_t id = 0;
    Kind kind = Kind::Bar;
    std::string name, type; // "Leland Tap", "Bar"
    glm::vec3 door{0.0f};   // the street door, on the building line
    glm::vec3 floor{0.0f};  // the middle of the bar room or dance floor, behind the door
    glm::vec2 halfSize{5.0f, 9.0f}; // the room: half width (along the street), half depth
    float yaw = 0.0f;       // facing out of the door (0 = +Z, as Pedestrian::yaw)
    glm::vec2 out{0.0f, 1.0f};   // from the door toward the kerb
    glm::vec2 along{1.0f, 0.0f}; // along the building line
    float opens = 16.0f, closes = 26.0f; // tonight's hours (closes past 24 = after midnight)
    float crowd = 0.0f;     // 0..1 how full right now
    bool open = false;
    int capacity = 80;      // people inside when full
    bool sports = false;    // a sports bar: game days
    bool outdoor = false;   // a beer garden: summer only, outside
    bool lateLicence = false;
    bool street = false;    // has a sidewalk at its door (the life outside is drawn)
    PlaceId place = PlaceId::None; // a hand-built place (places/PlaceDesign.cpp) it is: its door, its room
    int bx = 0, bz = 0;
};

const char* nightKindName(NightVenue::Kind k);

// Who's outside one venue right now (pedestrian ids).
struct DoorLife {
    std::vector<uint32_t> smokers, talkers, line, staff;
    float nextAdmit = 0.0f, nextLeave = 0.0f, nextArrive = 0.0f;
    float spill = 0.0f;       // people still to come out at closing time
    float wasOpenAt = -1.0f;  // the last time it was seen open (for the closing spill)
    float scaredUntil = 0.0f; // trouble here: nobody new until then
    bool active = false;
    bool fresh = false; // just come into range: fill the spots in place
};

class Nightlife {
public:
    Nightlife(const World& world, life::LifeSystem* life);

    // Hours and crowds (cheap; every step). `clockHours` hours since day 1 at midnight.
    void update(double clockHours);
    // The people at the doors near `viewer` (call after the pedestrians step).
    void stepStreet(const World& world, PedestrianSystem& people, const glm::vec3& viewer, float dt);
    // Tidy every door's people away (when the pedestrians are cleared).
    void clearStreet(PedestrianSystem& people);

    const std::vector<NightVenue>& venues() const { return m_venues; }
    std::vector<NightVenue>& venues() { return m_venues; }
    void venuesNear(const glm::vec3& at, float radius, std::vector<const NightVenue*>& out) const;
    const NightVenue* nearest(const glm::vec3& at, float radius) const;
    const DoorLife* doorLife(size_t venue) const { return venue < m_doors.size() ? &m_doors[venue] : nullptr; }

    // A venue's crowd at any hour of a given day (tests, the dev menu): `hour` 0..24+.
    float crowdAt(const NightVenue& v, int day, float hour) const;
    // Its hours for the night that starts on `day` (opens, closes; closes <= opens: shut that night).
    void hoursFor(const NightVenue& v, int day, float& opens, float& closes) const;

    // Outside: only the venues within this distance of the viewer get people.
    float streetRange = 110.0f;
    int maxActive = 5;     // venues with people outside at once
    int maxPeople = 36;    // people outside all of them together
    bool enabled = true;
    // Dev / tests: every venue this busy whatever the hour (< 0: off).
    float forceCrowd = -1.0f;

    struct Stats {
        int open = 0, active = 0, outside = 0, admitted = 0, arrived = 0, left = 0, drunk = 0, spilled = 0;
    };
    const Stats& stats() const { return m_stats; }

private:
    const World& m_world;
    life::LifeSystem* m_life;
    std::vector<NightVenue> m_venues;
    std::vector<DoorLife> m_doors;
    double m_clock = 0.0;
    float m_time = 0.0f;
    Stats m_stats;
    uint32_t m_seed = 0x4E16u;

    void build();
    void place(NightVenue& v, glm::vec2 where, float shift);
    float rand01();
    Pedestrian* spawnPatron(const World& world, PedestrianSystem& people, glm::vec2 at, float yaw, uint64_t seed,
                            bool staff);
    void sendTo(Pedestrian& p, uint32_t key, glm::vec2 at, float yaw, int act, float stay);
    void stepDoor(const World& world, PedestrianSystem& people, size_t index, float dt);
    void releaseAll(PedestrianSystem& people, DoorLife& d, bool remove);
};

} // namespace sandbox::crowds
