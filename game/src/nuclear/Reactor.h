#pragma once
// Unit 0 at Kaskaw Point melting down: a systems event, modelled on what
// really happened at Fukushima Daiichi 1 (2011) and Three Mile Island 2
// (1979), and graded the way the NRC would grade it (NUREG-0654 / NEI 99-01).
//
//   * Running: Unit 0, unsealed by the Blackout Sequence, is at power with
//     nobody in its control room.
//   * Loss of offsite power: the reactor scrams (fission stops, decay heat
//     doesn't: ~6 % of full power at once, ~1 % after an hour). The diesels
//     start. -> UNUSUAL EVENT.
//   * The diesels fail (as Fukushima's did): station blackout. Nothing pumps
//     water in; the decay heat boils it off. -> ALERT, then SITE AREA
//     EMERGENCY after 15 minutes without AC power.
//   * The water falls below the top of the fuel; the fuel heats up. Past
//     ~1,200 C the zirconium cladding burns in the steam, adding heat and
//     making hydrogen; the cladding fails and the fuel starts to melt.
//     -> GENERAL EMERGENCY: evacuate 2 miles round and 5 miles downwind.
//   * Hydrogen leaks into the reactor building; at ~4 % of its air it finds a
//     spark: the building's top is blown off (Fukushima units 1 and 3).
//   * Radioactivity leaks out (iodine and caesium): a plume drifts with the
//     wind (Gaussian plume, Pasquill-Gifford class D), and what falls out of
//     it stays on the ground. Dose (Sv) from the cloud and from the ground.
//   * Water back in stops it: the player opening the emergency cooling valve
//     in Unit 0's annex (before the fuel melts, a hero; after, it limits the
//     damage), or the fire department pumping lake water once on scene.
//
// Times are real (decay heat, boil-off, heat-up), sped up by timeScale
// (default 12: the ~4 hours from the scram to fuel damage play out in ~20
// minutes). Doses use real seconds.

#include "World.h"
#include "nuclear/Plant.h"

#include <iosfwd>
#include <string>
#include <algorithm>
#include <vector>

namespace sandbox::nuclear {

// NRC emergency classification levels.
enum class Ecl { None, UnusualEvent, Alert, SiteAreaEmergency, GeneralEmergency };
const char* eclName(Ecl e);

enum class Phase {
    Sealed,        // Unit 0 as nobody knows it: cold
    Running,       // awake, at power
    OffsitePowerLost, // scrammed, diesels running
    StationBlackout,  // no AC power at all: boiling off
    CoreUncovering,   // water below the top of the fuel
    CoreDamage,       // cladding failed, fuel melting: releases
    Stabilised,       // water back in: cooling, releases tailing off
};
const char* phaseName(Phase p);

struct ReactorEvent {
    enum class Kind : uint8_t {
        Awake,          // Unit 0 started up
        Scram,          // offsite power lost, rods in
        DieselsFailed,  // station blackout
        Classification, // the emergency level went up (value = Ecl)
        CoreUncovered,
        CoreDamage,
        HydrogenExplosion,
        Sirens,         // the outdoor warning sirens start (3 minutes)
        PhoneAlert,     // Wireless Emergency Alert (text = the message)
        Injection,      // water going back in (value 1: the player, 2: fire department)
        Stabilised,
    };
    Kind kind;
    int value = 0;
    std::string text;
    glm::vec3 position{0.0f};
};

class Reactor {
public:
    explicit Reactor(const World& world);

    const PlantLayout& plant() const { return m_plant; }
    Phase phase() const { return m_phase; }
    Ecl ecl() const { return m_ecl; }

    // The Blackout Sequence unsealed it: it starts itself up, and the grid it
    // was cut off from can't take it (offsite power lost ~2 minutes later).
    void unseal();
    // Dev menu / --meltdown: straight to the loss of offsite power.
    void startAccident();
    // A blast at the plant (diesel building or switchyard): may cause or worsen it.
    void blast(const glm::vec3& centre, float radius, float strength);
    // Water in: 1 the player at the emergency cooling valve, 2 the fire department.
    void inject(int who);

    // Run the reactor this many of its own seconds forward at once (dev menu, --meltdown-skip).
    void advance(float reactorSeconds);
    // dt: real seconds (the reactor itself runs timeScale faster).
    void step(float dt, const glm::vec3& wind);

    std::vector<ReactorEvent> takeEvents();

    // ---- What it's doing --------------------------------------------------
    float decayHeatMW() const;
    float waterAboveCore() const { return m_water; } // tonnes above the top of the fuel (negative: below)
    float fuelTemperature() const { return m_fuelT; } // C
    float coreDamage() const { return m_damage; }    // 0..1 of the fuel melted
    float hydrogenKg() const { return m_h2Building; }
    bool buildingBlown() const { return m_blown; }
    // Real seconds since the hydrogen explosion (huge when it went off before a load, or never).
    float sinceBlast() const { return m_blastClock < 0.0f ? 1e9f : (m_clock - m_blastClock) / std::max(timeScale, 1e-3f); }
    bool injecting() const { return m_injecting > 0; }
    float releaseRate() const { return m_release; }  // Bq/s (dose-weighted iodine/caesium mix) leaving now
    float releasedTotal() const { return m_releasedTotal; }
    float sinceStart() const { return m_clock; }     // reactor seconds since the accident began (-1 before)
    float sirensFor() const { return m_sirens; }     // seconds of siren left
    glm::vec3 unit0Position() const;
    glm::vec3 windNow() const { return m_wind; }

    // ---- Radiation ------------------------------------------------------------
    // Dose rate (Sv/h) at a point: the plume overhead plus the ground's fallout.
    float doseRate(const glm::vec3& p) const;
    // Fallout on the ground (Bq/m2).
    float groundActivity(glm::vec2 p) const;
    // In the zone the authorities ordered evacuated (2-mile ring + 5 miles downwind).
    bool inEvacuationZone(glm::vec2 p) const;
    float evacuationRadius() const { return 3219.0f; }     // 2 miles
    float evacuationDownwind() const { return 8047.0f; }   // 5 miles

    // Background (Sv/h): ~0.1 uSv/h.
    static constexpr float kBackground = 1.0e-7f;

    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear();

    float timeScale = 12.0f;

private:
    void setPhase(Phase p);
    void raise(Ecl e, const std::string& why);
    void deposit(float dt);

    const World& m_world;
    PlantLayout m_plant;
    Phase m_phase = Phase::Sealed;
    Ecl m_ecl = Ecl::None;
    float m_clock = -1.0f;      // reactor seconds since the accident began
    float m_sinceScram = 0.0f;  // reactor seconds since the scram
    float m_toLoop = -1.0f;     // after unseal: reactor seconds until offsite power goes
    float m_dieselsFor = 0.0f;  // reactor seconds the diesels have left
    float m_sboFor = 0.0f;
    float m_water = 40.0f;      // tonnes above the top of the core
    float m_fuelT = 290.0f;
    float m_damage = 0.0f;
    float m_oxidised = 0.0f;    // 0..1 of the cladding's zirconium
    float m_h2Vessel = 0.0f, m_h2Building = 0.0f; // kg
    float m_boomAt = 0.0f;      // building H2 (kg) it ignites at
    bool m_blown = false;
    float m_blastClock = -1.0f; // m_clock when it blew (-1: not seen this session)
    int m_injecting = 0;
    float m_release = 0.0f, m_releasedTotal = 0.0f, m_puff = 0.0f, m_stableFor = 0.0f;
    float m_sirens = 0.0f;
    bool m_sirensDone[2] = {false, false};
    glm::vec3 m_wind{3.0f, 0.0f, 0.0f};
    glm::vec2 m_evacDir{1.0f, 0.0f}; // downwind when the General Emergency was declared
    float m_depositTimer = 0.0f;
    // Fallout: a coarse grid over the island (Bq/m2).
    static constexpr int kGrid = 96;
    static constexpr float kCell = 160.0f;
    glm::vec2 m_gridOrigin{0.0f};
    std::vector<float> m_ground;
    std::vector<ReactorEvent> m_events;
    uint64_t m_seed = 7;
};

} // namespace sandbox::nuclear
