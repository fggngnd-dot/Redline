#pragma once
// Shy Town's crowds (crowds C1): the places people gather in their thousands
// and what they do there, on top of the living city's residents (life/).
//
// C1 is game day. Wriggly Field (the Shy Town Grubs, baseball) and Shoulder
// Field (the Shy Town Bores, football) fill seat by seat from about 90
// minutes before the first pitch, to how many tickets the day sold (a sunny
// summer Saturday sells out; a cold April Tuesday night doesn't), and empty
// after the last out. Every fan sits on a real seat of the landmark's own
// seating banks (Landmarks.h) and reacts to the game being played
// (Ballgame.h, FootballGame): on their feet for a home run, hands on heads
// when the visitors go deep, clapping along with two strikes, booing a call,
// the wave going round, everyone up for the seventh-inning stretch.
//
// Fans are cheap: a seat, a look, a pose and when it began. CrowdView draws
// them from shared baked poses; nothing here touches physics or the
// pedestrians, so a full bowl costs a fraction of a millisecond a step.

#include "crowds/Ballgame.h"
#include "crowds/CrowdPoses.h"
#include "crowds/Nightlife.h"
#include "ShyTown.h"
#include "World.h"

#include <cstdint>
#include <memory>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <string>
#include <vector>

namespace sandbox {
class World;
namespace life {
class LifeSystem;
}
} // namespace sandbox

namespace sandbox::crowds {

class Clubs;

// A seat: where the fan's feet go (the step in front of it) and which way they face.
struct Seat {
    glm::vec3 feet{0.0f};
    float yaw = 0.0f;         // facing the field (0 = +Z, as Pedestrian::yaw)
    float seatHeight = 0.45f; // the seat above the feet
    float around = 0.0f;      // metres round the bowl, clockwise seen from above (the wave runs along it)
    uint16_t section = 0;
    uint8_t deck = 0;         // SeatingBank::deck
};

struct Fan {
    uint32_t seat = 0;
    uint8_t look = 0;
    uint8_t variant = 0;
    bool visitor = false; // a road fan (cheers the other way)
    Pose pose = Pose::Sit;
    Pose idle = Pose::Sit; // what they go back to
    float poseStart = 0.0f; // CrowdSystem::time() it began
    float until = 0.0f;     // when it ends (back to idle)
    float phase = 0.0f;     // seconds into the loop at poseStart (no two fans in step)
    uint32_t seed = 0;
};

// A run of seats drawn and culled together (about 12 m of one bank).
struct Section {
    uint32_t first = 0, count = 0; // seats
    redline::Bounds bounds;
    uint8_t deck = 0;
};

// Something the crowd heard or did, for the sound (CrowdAudio) and the HUD.
struct CrowdMoment {
    enum class Kind : uint8_t { Cheer, Roar, Groan, Boo, Clap, Stretch, WaveStart, Organ, Final, Count };
    Kind kind = Kind::Cheer;
    float strength = 0.5f; // 0..1
    int venue = 0;
    std::string text;      // what happened ("Home run! Grubs 3, St. Lose 2")
};

// One fixed series of plays for a football Sunday (crowds C1): drives every
// few real seconds, touchdowns, field goals, sacks, turnovers, punts.
class FootballGame {
public:
    struct Play {
        enum class Kind : uint8_t { Run, Pass, BigPlay, Sack, Turnover, Punt, FieldGoal, Touchdown, Missed, Quarter, Final };
        Kind kind = Kind::Run;
        bool homeBall = false;
        int homeScore = 0, awayScore = 0;
        int quarter = 1;
    };
    void begin(uint64_t seed, float startHour, float endHour);
    void step(float hour, float dt, bool live, std::vector<Play>& out);
    bool over() const { return m_over; }
    std::string scoreLine() const;
    const std::string& visitors() const { return m_visitors; }
    float tension() const;
    float paceSeconds = 6.0f;

private:
    uint64_t m_rng = 1;
    bool m_started = false, m_over = false, m_homeBall = false;
    float m_start = 12.0f, m_end = 15.25f, m_wait = 0.0f;
    int m_quarter = 1, m_home = 0, m_away = 0, m_drive = 0, m_drives = 0;
    std::string m_visitors;
    double unit();
    void drivePlay(bool report, std::vector<Play>& out);
};

struct Venue {
    LandmarkId landmark = LandmarkId::None;
    std::string name, team; // "Wriggly Field", "Grubs"
    bool football = false;
    glm::vec2 min{0.0f}, max{0.0f}; // the ground it stands on
    glm::vec3 focus{0.0f};         // home plate / the 50-yard line
    float ringLength = 1.0f;       // metres round the bowl (Seat::around wraps here)
    std::vector<Seat> seats;
    std::vector<Section> sections;
    std::vector<uint32_t> order; // seats in the order they fill (today's)
    std::vector<Fan> fans;       // in their seats now

    // Today.
    int day = -1;
    bool gameDay = false;
    float gameStart = 0.0f, gameEnd = 0.0f; // hours
    float attendance = 0.0f;                // share of seats sold today
    float overAt = -1.0f;                   // hour the game ended (-1 still on)
    Ballgame ballgame;
    FootballGame footballGame;
    float excitement = 0.0f; // 0 quiet .. 1 on their feet (smoothed)
    // The wave.
    bool waveOn = false;
    float waveFront = 0.0f, waveJoin = 0.0f;
    int waveLaps = 0;
    float waveStarted = 0.0f, nextWaveCheck = 0.0f;
    float stretchUntil = 0.0f;
    // Clubs (Club.h): the dance loop's speed (1 = as baked; the set's tempo / 120 BPM).
    float danceRate = 1.0f;
};

class CrowdSystem {
public:
    CrowdSystem(const World& world, life::LifeSystem* life);
    ~CrowdSystem();

    // One step: `clockHours` hours since day 1 at midnight (LifeSystem::clock),
    // `dt` real seconds, `viewer` the camera (or Teo): fans react live within
    // `liveDistance` of a venue; further off the game is played silently.
    void step(double clockHours, float dt, const glm::vec3& viewer);

    const std::vector<Venue>& venues() const { return m_venues; }
    std::vector<Venue>& venues() { return m_venues; }
    float time() const { return m_time; }
    std::vector<CrowdMoment> takeMoments();

    // Dev menu / tests: a game at venue v today whatever the calendar says
    // (`hour` = first pitch), the wave started now.
    void forceGame(int v, float startHour);
    void startWave(int v);
    // Dev menu / tests: the crowd answers a play now (homeGood +1 the Grubs' / Bores' big play,
    // -1 the visitors'; `boo`: at the umpire), and everyone up for the stretch.
    void reactNow(int v, float homeGood, float strength, bool boo, const std::string& text);
    void stretchNow(int v);
    // The bars, taverns, lounges and clubs (Nightlife.h): their hours, how full, the life at their doors.
    Nightlife& nightlife() { return m_night; }
    const Nightlife& nightlife() const { return m_night; }
    // The night venues whose door is within `radius` of `at` (the radio plays their music through the walls).
    void nightVenuesNear(const glm::vec3& at, float radius, std::vector<const NightVenue*>& out) const
    {
        m_night.venuesNear(at, radius, out);
    }
    // Inside the hand-built clubs (Club.h): the dance floors and the DJ's set.
    Clubs& clubs() { return *m_clubs; }
    const Clubs& clubs() const { return *m_clubs; }
    // Fans in all venues right now.
    size_t fanCount() const;

    float liveDistance = 450.0f;
    bool enabled = true;
    // The wave: speed (m/s) and width (m), from Farkas, Helbing & Vicsek (Nature 2002):
    // ~12 m/s (about 20 seats a second), 6-12 m wide (about 15 seats).
    float waveSpeed = 12.0f, waveWidth = 8.0f;

private:
    const World& m_world;
    const life::LifeSystem* m_life;
    std::vector<Venue> m_venues;
    Nightlife m_night;
    std::unique_ptr<Clubs> m_clubs;
    std::vector<CrowdMoment> m_moments;
    float m_time = 0.0f;
    uint32_t m_seed = 0x5EA75u;
    int m_forcedDay = -1;
    std::vector<float> m_forcedStart;

    void buildVenue(const LandmarkPlacement& l, Venue& v);
    void planDay(Venue& v, int day);
    void fill(Venue& v, float hour);
    void react(Venue& v, float homeGood, float strength, bool boo, const std::string& text, int index);
    void stepFans(Venue& v, float hour, bool live, float dt);
    void stepWave(Venue& v, float dt, bool live, int index);
    float rand01();
};

} // namespace sandbox::crowds
