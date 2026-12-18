#pragma once
// Gas station fires and explosions, as they really go (destruction research
// doc, part 3): an escalation ladder, not a movie fireball on the first shot.
//
//   * Shooting a pump does nothing much: no spark, no bang. A bullet through
//     a dispenser's cabinet may start a drip while it's pumping, no more.
//   * A car knocking a dispenser over, or a blast at one, breaks it. The
//     shear valve under it shuts the line (usually); then only what was in
//     the dispenser spills. If the valve fails, the pump keeps pushing fuel
//     out (~0.8 L/s) until the clerk hits the emergency stop.
//   * Spilled gasoline spreads ~3 mm thick. Lit (a spark, a burning car, a
//     blast), it is a pool fire: heat release from the burning rate
//     (0.055 kg/m²/s, 43.7 MJ/kg), flame height from Heskestad's formula,
//     radiant heat falling off with distance. Water spreads it; foam smothers it.
//   * The buried tanks don't explode: no air in them, a metre of earth and
//     concrete over them. Vent pipes may burn like torches.
//   * The propane exchange cylinders in their cage heat in the fire. Their
//     relief valves open (a hiss, then a jet of flame); some rupture and
//     rocket off with a small fireball.
//   * The big one needs a bulk propane tank (about a third of stations):
//     flame on its shell for ~8-20 minutes, no cooling water, and it BLEVEs:
//     a fireball of diameter 5.8 m^(1/3) (CCPS; ~66 m across for 1,500 kg) lasting
//     0.45 m^(1/3) s, a blast, and pieces of tank thrown hundreds of metres.
//     Explosives right on the tank fail it at once. Hose streams on it keep
//     it cool and stop it.
//
// The simulation only wakes the stations something happened at.

#include "World.h"
#include "fuel/Forecourt.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::fuel {

struct Dispenser {
    bool broken = false;    // knocked over / blown apart
    bool burnt = false;
    float leak = 0.0f;      // L/s still coming out (shear valve failed, pump running)
    float exposure = 0.0f;  // seconds in the flames
    float drip = 0.0f;      // L/s from bullet holes while pumping
};

struct Pool {
    glm::vec3 centre{0.0f}; // local, on the concrete
    float litres = 0.0f;
    bool burning = false;
    float foam = 0.0f;      // 0 .. 1 of its surface blanketed
    float area() const;     // m²
    float radius() const;
    float flameHeight() const; // m (0 unlit)
};

struct Cylinder {           // a 20 lb exchange cylinder
    glm::vec3 local{0.0f};
    float temp = 20.0f;     // °C of the liquid
    float fill = 1.0f;      // fraction of its 9 kg left
    float contact = 0.0f;   // seconds of flame on its shell
    bool venting = false;   // relief valve open
    bool lit = false;       // ... and the jet is burning
    bool gone = false;      // ruptured and flew off (or burnt empty and fell over)
    float fateAt = 1e9f;    // seconds of flame contact it ruptures at (1e9: it just vents)
};

struct BulkTank {
    float temp = 20.0f;
    float kg = 1500.0f;
    float contact = 0.0f;   // seconds of flame on its shell (cooling water takes it back down)
    float fateAt = 900.0f;  // contact seconds until it BLEVEs
    bool venting = false;
    bool lit = false;       // the relief valve's plume is burning (a torch 10 m up)
    bool holed = false;     // a rifle round through the shell: liquid propane out low down, burning under the tank once lit
    bool gone = false;
    float cooled = 0.0f;    // seconds of water on it lately
};

struct Station {
    int site = -1;          // World::fuelSites() index
    ForecourtLayout layout;
    std::vector<Dispenser> dispensers;
    std::vector<Pool> pools;
    std::vector<Cylinder> cylinders;
    BulkTank bulk;
    bool estop = false;     // emergency stop pressed: the pumps are off
    float estopIn = -1.0f;  // seconds until the clerk presses it
    float canopyHeat = 0.0f;
    bool canopyDown = false;
    float kioskHeat = 0.0f;
    bool kioskBurning = false, kioskBurnt = false;
    bool ventsLit = false;
    float flameOnTank = 0.0f; // seconds left of something burning right against the bulk tank (a car on fire)
    float flameOnCage = 0.0f; // ... against the propane cage
    float since = 0.0f;     // seconds since anything happened here
    float burningFor = 0.0f;
    bool everBurned = false;
    int alarm = 0;          // for the fire department: 0..4
    bool bleve = false;     // the bulk tank went
    uint32_t version = 1;   // bumps when what's drawn changes
};

struct FuelEvent {
    enum class Kind : uint8_t {
        PumpBroken,    // a dispenser knocked over or blown apart (shear valve shut or not)
        Leak,          // fuel pouring out
        Ignite,        // a spill caught: whoomp
        Shutoff,       // emergency stop pressed
        Venting,       // a relief valve opened (hiss)
        JetFire,       // ... and its jet lit
        CylinderRocket,// a 20 lb cylinder ruptured and flew
        Bleve,         // the bulk tank
        CanopyDown,    // the canopy fell in
        Out            // the last flame at this station went out
    };
    Kind kind;
    int station;
    glm::vec3 position{0.0f}; // world
    float size = 1.0f;
};

// A blast the rest of the game should feel (Simulation::blastAt).
struct FuelBlast {
    glm::vec3 centre{0.0f};
    float radius = 0.0f, strength = 0.0f;
};

// A fireball (BLEVE or a cylinder), for drawing and burning people.
struct Fireball {
    glm::vec3 centre{0.0f};   // where it started (world)
    float radius = 10.0f;     // its full size
    float duration = 1.0f;    // seconds of fire
    float age = 0.0f;
    float rise() const { return age * radius * 0.35f; }
};

// A piece flying (a cylinder, a chunk of tank shell).
struct Flyer {
    glm::vec3 position{0.0f}, velocity{0.0f};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 spin{0.0f};
    float age = 0.0f;
    bool cylinder = true;     // else a piece of the bulk tank
    bool landed = false;
    bool burning = true;
};

// A burning station, for the fire department.
struct FuelFireSite {
    int station = -1;
    std::string name;
    glm::vec3 centre{0.0f};   // world, on the forecourt
    glm::vec3 hottest{0.0f};  // where the water/foam goes
    glm::vec2 halfSize{10.0f};
    int alarm = 0;
    bool burning = false;
    bool bulkExposed = false; // flame on the bulk tank: cool it or clear out
};

class FuelSystem {
public:
    explicit FuelSystem(const World& world);

    // Damage from the rest of the game.
    void blast(const glm::vec3& centre, float radius, float strength);
    void bulletHit(const glm::vec3& point, float damage);
    void carImpact(const glm::vec3& point, float speed);
    // Something burning there (a car on fire, a flare): lights any spill it's in or next to.
    void flameAt(const glm::vec3& point, float reach);
    // Dev menu / flags: knock over the dispenser nearest `point` (within `reach`) with its
    // shear valve failed and set the spill alight. Station index or -1.
    int pumpFireNear(const glm::vec3& point, float reach);
    // Firefighters: foam on the fire nearest `point`, cooling water on the tanks.
    void hose(int station, const glm::vec3& point, float dt);

    void step(float dt);

    std::vector<FuelEvent> takeEvents();
    std::vector<FuelBlast> takeBlasts();
    const std::vector<Fireball>& fireballs() const { return m_fireballs; }
    const std::vector<Flyer>& flyers() const { return m_flyers; }
    const std::vector<Station>& stations() const { return m_stations; }
    std::vector<FuelFireSite> fireSites() const;
    const World& world() const { return m_world; }

    // Heat on a point (kW/m²) from every pool fire, jet and fireball: about 5
    // hurts in seconds, 12.5 sets wood alight, 35+ kills in a minute, inside
    // the flames 100+.
    float heatAt(const glm::vec3& p) const;
    // Spilled fuel (lit or not) under a point (local pool radius), for cars to catch.
    bool burningSpillAt(const glm::vec3& p, float margin) const;

    // Saves: one line per damaged station: "fuel site bits..." (burnt-out
    // pumps, canopy down, kiosk burnt, cylinders gone, tank gone).
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear();

    // Construction (construction/): a station that's done burning but left
    // wrecked, its rebuild's stage (construction::Stage, -1 none: FuelView
    // draws only the slab from the cleared lot to the frame), and the rebuild
    // finished: the station as new.
    bool wrecked(const Station& s) const;
    void setRebuildStage(int site, int stage);
    int rebuildStage(int site) const;
    void restore(int site);

    // Time scale for every fire here (tests, screenshots). 1 = real.
    float timeScale = 1.0f;

private:
    Station& station(int site);
    int siteNear(const glm::vec3& p, float margin) const;
    glm::vec3 toWorld(const Station& s, const glm::vec3& local) const;
    glm::vec3 toLocal(const Station& s, const glm::vec3& world) const;
    void spill(Station& s, const glm::vec3& local, float litres, bool lit);
    void breakDispenser(Station& s, int i, bool lit, uint64_t salt);
    void stepStation(Station& s, float dt);
    void bleve(Station& s);
    void rupture(Station& s, Cylinder& c);
    float stationHeat(const Station& s, const glm::vec3& local) const;
    std::vector<int8_t> m_rebuild; // per fuel site: construction stage, -1 none

    const World& m_world;
    std::vector<Station> m_stations; // only stations where something happened
    std::vector<FuelEvent> m_events;
    std::vector<FuelBlast> m_blasts;
    std::vector<Fireball> m_fireballs;
    std::vector<Flyer> m_flyers;
    uint64_t m_seed = 1;
};

} // namespace sandbox::fuel
