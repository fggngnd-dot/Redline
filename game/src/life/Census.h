#pragma once
// The people of Kaskaw (living city L1): everyone who lives on the island,
// worked out from the world plan, the same on every run and never saved.
//
// Every city block holds homes by what kind of district it is (towers
// downtown, two-flats in the neighbourhoods, bungalows with yards, a few
// lofts among the warehouses), towns and farms hold houses, and each home
// holds a household: adults who share a family name (grown sons and daughters too; no children),
// sometimes a grandparent. A resident's id is their block and unit, and
// everything else about them (name, age, heritage, look, chronotype,
// hobbies, car, dog) comes from that id's seed.
//
// Jobs are places too: offices downtown, shops and diners on the
// neighbourhood streets, warehouses and mills in the industrial blocks, the
// ballparks, hospitals, schools, city depots, and bars at night. Working
// residents are matched to job slots once, when the census is made, with a
// gravity model (a bigger workplace nearer home is likelier; offices draw
// from across the city by the El, corner shops from the neighbourhood), so
// "who works on this block" and "where does this person work" always agree.
// That costs 5 bytes a resident; everything else is worked out when needed.
//
// What people do with their day is in Routine.h; who is out on a street
// right now is in Life.h.

#include "Names.h"
#include "../Population.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::life {

// The year the game is set in (ages and the names people were given).
constexpr int kGameYear = 2026;

using ResidentId = uint32_t; // block x (9 bits) | block z (9 bits) | unit (14 bits); 0 = nobody
constexpr ResidentId kNobody = 0;
class LifeChanges;

enum class Occupation : uint8_t {
    Child,      // (none any more: Redline has no children; kept so the numbering stays)
    Student,    // high school and college: classes, then out
    Retired,
    Unemployed,
    Homemaker,
    Office,     // desks downtown: 8-9 to 5-6, some work from home on Fridays
    Retail,     // shops: 9 to 6, or noon to 9
    Food,       // diners and restaurants: the 6 AM opening shift or the evening one
    Bar,        // bars and clubs: 6 PM to closing at 2 (4 at the late bars)
    Warehouse,  // warehouses, mills, the rail yards: three shifts round the clock
    Trades,     // building trades: 7 to 3:30, out to the job site
    Health,     // hospitals and clinics: 7 to 7, day or night
    Teacher,    // schools: 7:30 to 3:30, weekdays
    Public,     // city crews, transit, the post office: early starts
    Driver,     // delivery and rideshare drivers: out on the roads
    Security,   // guards: evenings and nights
    Stadium,    // the ballpark and the stadium on game days
    Count
};
const char* occupationName(Occupation o);
bool worksOutside(Occupation o); // has a workplace (not a child, student, retiree...)

// Things people like to do when they're not working (a bit mask).
enum Hobby : uint16_t {
    Gym = 1 << 0,
    BarRegular = 1 << 1,  // a few nights a week at the corner tavern
    Churchgoer = 1 << 2,
    ParkGoer = 1 << 3,
    BeachGoer = 1 << 4,
    BallFan = 1 << 5,     // goes to the ballgame
    Clubber = 1 << 6,     // late nights out downtown and in the midrise districts
    DogOwner = 1 << 7,    // walks the dog morning and evening
    Jogger = 1 << 8,
    Shopper = 1 << 9,
    EatsOut = 1 << 10,    // lunch and dinner out
    NightOwl = 1 << 11,   // up late, sleeps late
};

// What there is on a block for people to go to (a bit mask; worked out from
// the block's district and seed, so it's the same every run).
enum Amenity : uint16_t {
    AmBar = 1 << 0,
    AmDiner = 1 << 1,      // diners, cafes, restaurants
    AmGym = 1 << 2,
    AmChurch = 1 << 3,
    AmGrocery = 1 << 4,    // shops and the corner store
    AmClub = 1 << 5,       // a nightclub (downtown and midrise)
    AmPark = 1 << 6,       // a city park block
    AmBeach = 1 << 7,      // the lakefront
    AmStadium = 1 << 8,    // Lakeview Field or Lakefront Stadium
    AmLateBar = 1 << 9,    // a 4 AM licence
    AmSchool = 1 << 10,
    AmHospital = 1 << 11,
};

struct Resident {
    ResidentId id = kNobody;
    int homeBx = 0, homeBz = 0, unit = 0;
    glm::vec2 home{0.0f};      // their front door, on the block's sidewalk
    uint64_t seed = 0;         // their own random stream
    uint64_t family = 0;       // the household's (everyone at home shares a family name)
    int household = 0;         // which home on the block
    int inHousehold = 0;       // 0, 1: the adults; 2+: children or a grandparent
    Heritage heritage = Heritage::Irish;
    bool female = false;
    int age = 30;
    int look = 0;              // index into pedLooks() (a civilian look of their sex and age)
    Occupation job = Occupation::Unemployed;
    int workBx = -1, workBz = -1; // their workplace's block (-1: none)
    glm::vec2 work{0.0f};      // its door
    float shiftStart = 9.0f;   // hour (may be past 24: a night shift starting at 23 ends next morning)
    float shiftLength = 8.0f;  // hours
    uint8_t workDays = 0x1F;   // bit 0 Monday .. bit 6 Sunday
    float chrono = 0.0f;       // -1 early bird .. +1 night owl (shifts their free time up to 2 h)
    uint16_t hobbies = 0;
    bool car = false;          // drives (else walks and takes the El)
    // Living city L12 (life/Changes.h): how their life has moved on since the game began.
    uint8_t gone = 0;          // 1 died, 2 left town (never out on the street again)
    bool moved = false;        // lives somewhere else now (homeBx/homeBz/home are the new place)
    bool newJob = false;       // works somewhere else now (or lost the job, or retired)
    bool workFromHomeFridays = false;
    std::string first, last, nick;

    std::string name() const { return first + " " + last; }
    bool has(Hobby h) const { return (hobbies & h) != 0; }
    bool worksOn(int weekday) const { return (workDays >> weekday) & 1; }
    bool employed() const { return workBx >= 0; }
};

struct BlockCensus {
    PopDistrict kind = PopDistrict::Country;
    uint32_t firstResident = 0; // index into the census's per-resident arrays
    uint16_t homes = 0;         // residents living here
    uint16_t jobs = 0;          // job slots
    uint16_t amenities = 0;     // Amenity bits
    uint8_t householdSize = 2;
    int8_t district = -1;       // Shy Town district (heritage mix), -1 outside the city
};

class Census {
public:
    explicit Census(const World& world);

    const World& world() const { return m_world; }
    int side() const { return m_side; }
    bool inside(int bx, int bz) const { return bx >= 0 && bz >= 0 && bx < m_side && bz < m_side; }
    const BlockCensus& block(int bx, int bz) const;

    // Everyone, and everyone with a job.
    int residents() const { return int(m_work.size()); }
    int jobs() const { return m_totalJobs; }
    int employed() const { return m_employed; }

    // The people living on a block (units 0 .. homes-1) and who works there.
    ResidentId residentOn(int bx, int bz, int unit) const;
    std::pair<const ResidentId*, int> workersOn(int bx, int bz) const;
    // Everything about one person (worked out from their id), as they are now: with the
    // changes in their life since the game began (setChanges). Invalid id: id == kNobody.
    Resident resident(ResidentId id) const;
    // As they were when the game began (the census alone).
    Resident baseResident(ResidentId id) const;
    void setChanges(const LifeChanges* changes) { m_changes = changes; }
    bool valid(ResidentId id) const;
    static int unitOf(ResidentId id) { return int(id & 0x3FFF); }
    static int blockXOf(ResidentId id) { return int(id >> 23); }
    static int blockZOf(ResidentId id) { return int((id >> 14) & 0x1FF); }

    // A door on a block's sidewalk (homes and workplaces), from a seed.
    glm::vec2 doorOn(int bx, int bz, uint64_t seed) const;
    // The nearest block within `radius` blocks of (bx, bz) with any of these amenities
    // (picked among the nearest few by `seed`, so neighbours don't all go to one bar). False if none.
    bool nearest(int bx, int bz, uint16_t amenity, int radius, uint64_t seed, int& outBx, int& outBz) const;
    // Every block with a stadium (for game days).
    const std::vector<std::pair<int, int>>& stadiums() const { return m_stadiums; }

    // How long building the census took (milliseconds).
    double buildMs() const { return m_buildMs; }

private:
    const World& m_world;
    const LifeChanges* m_changes = nullptr;
    int m_side = 0;
    std::vector<BlockCensus> m_blocks;
    // Per resident (in block order): their workplace block (index, or kNoWork) and occupation.
    std::vector<uint32_t> m_work;
    std::vector<uint8_t> m_job;
    // Who works on each block: CSR (offsets per block into m_workers).
    std::vector<uint32_t> m_workerStart;
    std::vector<ResidentId> m_workers;
    std::vector<std::pair<int, int>> m_stadiums;
    int m_totalJobs = 0, m_employed = 0;
    double m_buildMs = 0.0;

    void buildBlocks();
    void matchJobs();
    uint32_t indexOf(ResidentId id) const;
};

} // namespace sandbox::life
