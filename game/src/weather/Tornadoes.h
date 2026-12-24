#pragma once
// Tornadoes, the warnings that come before them and the sirens (storm damage SD2).
//
// A tornado grows under a strong supercell's mesocyclone, on its rear flank,
// and runs with the storm. Its wind is a modified Rankine vortex: inside the
// core the air turns like a solid wheel (speed rising with the radius), outside
// it falls off as (R/r)^0.6, with air spiralling in near the ground and the
// storm's own motion added (so the right of the track, looking along it, is
// the worst). It turns counter-clockwise, like nearly every tornado in the
// northern hemisphere.
//
// How strong and how big comes from the record (NWS Chicago, 1950-2020): of
// every 100 tornadoes 37 are EF0, 38 EF1, 18 EF2, 4 or 5 EF3, 2 EF4 and one
// in five hundred EF5. Path lengths and widths follow the same record (EF0
// about 1.1 mi by 43 yd, EF4 about 29 mi by 680 yd, the average 4.3 mi by
// 106 yd); the game shortens long tracks a little so they fit the island.
//
// Warnings: the weather service (the National Weather Disservice) puts a
// polygon ahead of a storm that shows rotation, valid for the next 30-45
// minutes of its track. As in real life most warned storms never put a
// tornado down (about seven in ten are false alarms), the lead time when they
// do is around 8-10 minutes, and now and then a tornado drops with no warning
// at all (one is issued as soon as it is seen). Phones in the polygon get a
// Wireless Emergency Alert; outdoor sirens inside it sound for three minutes
// (Chicago's are tested on the first Tuesday of the month at 10 AM: so are
// Shy Town's).

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::weather {

class WeatherSystem;
struct Cell;

// The Enhanced Fujita scale, as ground-relative 3-second gusts (m/s).
struct EfRange {
    float lo, hi;
};
EfRange efRange(int ef);              // EF0 29-38 .. EF5 89-120
int efOf(float windSpeed);            // -1 below EF0
// Mean path length (m) and width (m) of an EF-n tornado (NWS Chicago).
float efPathLength(int ef);
float efPathWidth(int ef);
// The share of tornadoes of each rating (NWS Chicago climatology, sums to 1).
float efShare(int ef);

struct Tornado {
    uint32_t id = 0;
    uint32_t cell = 0;          // the supercell it hangs from (0: none, placed by hand)
    uint64_t seed = 0;
    glm::vec2 pos{0.0f};        // the vortex at the ground (world x, z)
    glm::vec2 vel{0.0f};        // its motion over the ground (m/s)
    int ef = 1;                 // what it will peak at
    float vmax = 45.0f;         // m/s: the strongest ground-relative wind it reaches (at peak)
    float coreRadius = 25.0f;   // m: radius of maximum wind
    float damageRadius = 50.0f; // m: out to where the wind is EF0 (29 m/s) at peak
    float age = 0.0f;           // s on the ground (game seconds)
    float life = 300.0f;        // s it will spend on the ground
    float travelled = 0.0f;     // m of track so far
    float ground = 0.0f;        // the ground's height under it (m)
    float lean = 0.0f;          // rad: how far the funnel trails behind aloft (roping out leans it hard over)
    // 0..1 how strong it is now: spinning up as the funnel comes down, peaking
    // through the middle of its life, weakening and roping out at the end.
    float strength() const;
    // 0..1 how far down the condensation funnel reaches (1: to the ground).
    float funnel() const;
    bool roping() const { return age > life * 0.78f; }
    // The wind (m/s, horizontal) it blows at `p` now, motion included.
    glm::vec2 windAt(glm::vec2 p) const;
    // The rotational speed alone at radius r at full strength (m/s).
    float spinAt(float r) const;
    // Upward wind (m/s) at `p` near the ground: the inflow lifting into the core.
    float liftAt(glm::vec2 p) const;
};

// A stretch of a tornado's damage track (for blocks the game only loads after it passed).
struct TrackStep {
    uint32_t tornado = 0;
    glm::vec2 a{0.0f}, b{0.0f}; // from, to (one segment every ~25 m)
    float radius = 50.0f;       // damage radius along it
    float vmax = 45.0f;         // peak ground-relative wind along it
    float coreRadius = 25.0f;
    glm::vec2 vel{0.0f};
    float time = 0.0f;
};

struct TornadoWarning {
    uint32_t id = 0;
    uint32_t cell = 0;          // the storm it is for
    glm::vec2 corner[4];        // the polygon (counter-clockwise), world x, z
    float issued = 0.0f;        // game seconds (StormDamage's clock)
    float expires = 0.0f;
    bool observed = false;      // a tornado is on the ground (confirmed), not only radar-indicated
    float issuedHour = 0.0f;    // hour of day it went out (for the "til" time)
    float untilHour = 0.0f;
    bool contains(glm::vec2 p) const;
    // The Wireless Emergency Alert text (90 characters or fewer, as real ones): "NWDS: TORNADO WARNING in this area til 4:45 PM CDT. Take shelter now. Check media."
    std::string alertText() const;
    // The full warning, as read on the radio / TV (the news thread's crawl, the phone's alert details).
    std::string bulletin(const std::string& place) const;
};

struct Siren {
    glm::vec2 pos{0.0f};
    float ground = 0.0f;        // y of its pole's foot
    int zone = 0;
    float sounding = 0.0f;      // seconds of wail left (0: quiet)
    bool test = false;          // the monthly test (not a real warning)
    float yaw = 0.0f;           // the horn's heading now (rotating siren heads: about one turn every 8-10 s)
};

struct TornadoEvent {
    enum class Kind : uint8_t {
        Warning,      // a new warning (id = the warning)
        WarningUpgraded, // a tornado seen: radar-indicated -> observed
        WarningEnded,
        Touchdown,    // id = the tornado
        Lifted,       // it ropes out and goes back up
        SirensOn,     // id = zone (test: strength 0)
        SirensOff,
    };
    Kind kind = Kind::Warning;
    uint32_t id = 0;
    glm::vec3 position{0.0f};
    float strength = 1.0f;
};

class TornadoSystem {
public:
    explicit TornadoSystem(std::shared_ptr<const World> world);
    ~TornadoSystem();

    // One game-time step. `clockHours` is the game clock (body::Body::clock: hours since day 1, a Monday,
    // 0 = midnight); `dayOfYear` from the weather (for the monthly siren test).
    void step(float dt, const WeatherSystem& weather, double clockHours);

    const std::vector<Tornado>& tornadoes() const { return m_tornadoes; }
    const std::vector<TornadoWarning>& warnings() const { return m_warnings; }
    const std::vector<Siren>& sirens() const { return m_sirens; }
    const std::vector<TrackStep>& track() const { return m_track; }
    std::vector<TornadoEvent> takeEvents();

    // The wind (m/s, horizontal) every tornado adds at `p`.
    glm::vec2 windAt(glm::vec2 p) const;
    // The strongest tornado wind seen at `p` over the whole recorded track (for blocks loaded later), and
    // how long it blew above `threshold` m/s there (seconds).
    float trackPeakAt(glm::vec2 p, float threshold, float* seconds) const;
    // Warnings covering `p` now.
    std::vector<const TornadoWarning*> warningsAt(glm::vec2 p) const;
    // The siren the listener hears loudest, as (siren, distance); null if none is sounding.
    const Siren* loudestSiren(glm::vec3 listener, float* distance) const;

    // Dev menu, flags, tests: put a tornado down at `p` now (EF `ef`, heading `vel`), with a warning
    // already out for it (or none: an unwarned tornado gets one as soon as it touches down).
    uint32_t spawn(glm::vec2 p, int ef, glm::vec2 vel, bool warnedAhead = true, float life = -1.0f);
    // A warning for the storm over `p` moving `vel`, issued now (tests, missions).
    uint32_t warn(glm::vec2 p, glm::vec2 vel, uint32_t cell = 0);
    // False until the first step(): warnings issued before then get their clock times on it.
    bool clockKnown() const { return m_clockKnown; }
    // Sound the sirens (zone -1: all) for `seconds` (the dev menu's siren test).
    void soundSirens(int zone, float seconds, bool test);
    // Screenshots: every tornado on the ground `seconds` older (funnel down, debris cloud up), where it is.
    void age(float seconds);
    void clear();
    // A rating drawn from the record (efShare), from the system's own dice.
    int rollEf();

    // How fast (game seconds) a warned cell must wait before it can drop one: about 8-10
    // real minutes of lead time, scaled down with the rest of the weather (see the .cpp).
    float leadTime = 75.0f;
    // The share of warned storms that put a tornado down (the rest are false alarms).
    float hitRate = 0.3f;
    // Chance a strong supercell nobody warned for drops one anyway (each time it is checked, per minute).
    float surprisePerMinute = 0.015f;
    bool enabled = true;
    static constexpr float kSirenSeconds = 180.0f; // one three-minute activation
    static constexpr float kSirenReach = 1600.0f;  // m: an outdoor siren's design reach (70 dB at about a mile)

    // Save lines: "tor id cell seed x z vx vz ef vmax core dmg age life travelled",
    // "twarn id cell x0 z0 x1 z1 x2 z2 x3 z3 issued expires observed issuedHour untilHour",
    // "ttrack tornado ax az bx bz radius vmax core vx vz time", "tstate time nextId".
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    float time() const { return m_time; }

private:
    struct CellState {
        uint32_t cell = 0;
        uint32_t warning = 0;
        float warnedAt = -1.0f;
        bool willProduce = false;
        float dropAt = 0.0f;     // game seconds
        bool dropped = false;
        float checkedAt = 0.0f;
    };
    void placeSirens();
    void sirenZones(const TornadoWarning& w, bool test);
    Tornado make(glm::vec2 p, int ef, glm::vec2 vel, uint32_t cell, float life);
    void spawnFromCell(glm::vec2 at, const Cell& c, bool warned);
    uint32_t rand();
    float unit() { return float(rand() >> 8) * (1.0f / 16777216.0f); }

    std::shared_ptr<const World> m_world;
    std::vector<Tornado> m_tornadoes;
    std::vector<TornadoWarning> m_warnings;
    std::vector<Siren> m_sirens;
    std::vector<TrackStep> m_track;
    std::vector<CellState> m_cells;
    std::vector<TornadoEvent> m_events;
    std::vector<glm::vec2> m_lastMark; // per tornado: where its last track step ended
    float m_time = 0.0f;
    double m_clockHours = 8.0;
    float m_hour = 8.0f;
    bool m_clockKnown = false; // set by the first step()
    float m_hoursPerSecond = 1.0f / 120.0f; // the game clock's pace (measured: game hours per game second)
    uint32_t m_nextId = 1;
    uint64_t m_rng = 0x70DA5EEDull;
    int m_lastTestDay = -1;
};

} // namespace sandbox::weather
