#pragma once
// Construction: what the player wrecks doesn't come back by itself. A house
// or walk-up that collapsed or burnt, or a gas station that went up, becomes a
// site that goes through the whole job over in-game days:
//
//   Debris     excavator + dump trucks take the ruin away
//   Cleared    a bare lot (permits, survey)
//   Fenced     the site fenced off, a dumpster and a porta-john
//   Foundation footings dug, concrete poured
//   Frame      timber studs and joists (a house) or a concrete/steel frame
//   Enclosed   sheathing, wrap, roof, windows in
//   Finishing  the building back as it was, scaffolding still up
//   Done       open again (and breakable again)
//
// A building that's damaged but still standing (a blast hole, a charred
// room) gets the short way: Fenced -> Enclosed (scaffolding) -> Finishing.
//
// Durations follow the stages of a real build (NAHB 2026 survey: site work +
// foundation ~2 weeks, framing 3.7, rough-ins 3.7, exterior 3.4, interior
// finishes 6.4, final 3.6; 25 weeks in all), squeezed so a house takes about
// 100 working hours (7 AM to 5 PM: ~10 in-game days). Work only happens in
// working hours, so sleeping past a night doesn't move it.
//
// The city builds on its own too: a few renovations (scaffolding on a
// building that's fine), new buildings going up on lots cleared for them, and
// bridge repairs, kept going near wherever the player is.
//
// City services (city/) brings the trucks and the workers: it reads sites()
// and calls markWorkDone() for each need a stage has. Until it does
// (selfServe), a stage covers its own needs after a short delay.

#include <cstdint>
#include <glm/glm.hpp>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

namespace sandbox { class World; }

namespace sandbox::construction {

enum class Stage : uint8_t { Debris, Cleared, Fenced, Foundation, Frame, Enclosed, Finishing, Done };
const char* stageName(Stage s);

enum class SiteKind : uint8_t {
    Rebuild,     // a building the player destroyed: from its ruin
    Repair,      // damaged but standing: scaffolding and patching
    GasStation,  // a gas station that burnt or blew up
    Renovation,  // the city's own: scaffolding on a building that's fine
    NewBuild,    // the city's own: a building going up on a cleared lot
    Bridge,      // the city's own: a bridge deck under repair
    Hero,        // a cooling tower, stack, chimney or water tower brought down: rebuilt in the round
    Span,        // a bridge deck or El span brought down (destruction::SpanSystem): wreck hauled out, steel set again
};
const char* kindName(SiteKind k);

// What a stage wants brought to it (a bitmask).
enum Need : uint8_t {
    Haul = 1,  // dump truck: debris out, fill in
    Dig = 2,   // excavator
    Pour = 4,  // concrete mixer
    Lift = 8,  // mobile crane
    Crew = 16, // workers on foot
};

struct Site {
    uint32_t id = 0;
    SiteKind kind = SiteKind::Rebuild;
    Stage stage = Stage::Fenced;
    uint64_t building = 0;      // the lot's seed (Rebuild/Repair/Renovation/NewBuild) or the gas station (site index)
    glm::vec2 centre{0.0f};
    glm::vec2 halfSize{5.0f};   // axis-aligned (lots are)
    float yaw = 0.0f;           // a gas station's street side; 0 for lots
    float baseY = 0.0f, topY = 6.0f;
    int floors = 1;
    bool house = true;          // a wood-frame house (else masonry walk-up / steel)
    bool big = false;           // needs the crane for the frame
    glm::vec2 gate{0.0f};       // where trucks pull in, on the street
    std::vector<glm::vec3> workSpots; // where workers stand
    float hours = 0.0f;         // working hours done on this stage
    float stageHours = 1.0f;    // working hours this stage takes
    uint8_t needs = 0;          // what this stage wants
    uint8_t worked = 0;         // what's been brought (bits of needs)
    float waiting = 0.0f;       // self-serve: working hours waited for the needs
    bool crewed = false;        // city services is acting this one out with real crews (no self-serve)
    uint32_t version = 1;       // bumps on a stage change (redraw)
    float progress() const { return stageHours > 0.0f ? std::min(1.0f, hours / stageHours) : 1.0f; }
};

struct ConstructionEvent {
    uint32_t site = 0;
    Stage stage = Stage::Debris; // the stage just started
    SiteKind kind = SiteKind::Rebuild;
    uint64_t building = 0;
    glm::vec3 position{0.0f};
};

class ConstructionSystem {
public:
    explicit ConstructionSystem(const World& world);

    // ---- Sites from destruction (Simulation finds them) ---------------------
    // A wrecked building: from its ruin (debris first) or, still standing, repaired.
    uint32_t addBuilding(uint64_t lot, glm::vec2 lo, glm::vec2 hi, float baseY, float topY, int floors, bool house, bool standing);
    uint32_t addGasStation(int station, glm::vec2 centre, glm::vec2 half, float yaw);
    // A fallen hero structure (destruction::HeroSystem id): from its heap, rebuilt
    // as a round shell `radius` wide and `height` tall.
    uint32_t addHero(uint64_t id, glm::vec2 centre, float baseY, float radius, float height);
    // A fallen bridge deck or El span (destruction::SpanSystem id) over the strip lo..hi, its
    // deck/track `topY` up. el: an El span (lighter steel, faster job).
    uint32_t addSpan(uint64_t id, glm::vec2 lo, glm::vec2 hi, float baseY, float topY, bool el);
    const Site* siteFor(uint64_t building, bool gasStation) const;

    // ---- The city's own work -------------------------------------------------
    // Keeps a few renovations, new builds and bridge repairs going near `around`.
    void keepCityBusy(const glm::vec3& around, double clockHours);
    bool cityWork = true;
    int renovations = 3, newBuilds = 1, bridgeRepairs = 1;

    // clockHours: the game clock (body::Body::clock(), hours since the start).
    void step(double clockHours);
    std::vector<ConstructionEvent> takeEvents();

    const std::vector<Site>& sites() const { return m_sites; }
    // Dev menu / tests: a site's current stage is done now. False if no such site.
    bool advance(uint32_t site);
    // City services: a need of a site's current stage has been seen to.
    void markWorkDone(uint32_t site, Need need);
    // No crews yet: every stage covers its own needs after a short wait. City services turns
    // that off site by site (setCrewed) while its trucks and workers are there in sight; a site
    // out of sight goes on serving itself.
    bool selfServe = true;
    void setCrewed(uint32_t site, bool crewed);
    // Work speed (dev / tests): 1 = the times above.
    float speed = 1.0f;

    // Working hours (7 AM - 5 PM) between two clock readings.
    static float workingHoursBetween(double from, double to);
    static constexpr float kWorkStart = 7.0f, kWorkEnd = 17.0f;

    // Is a point inside a site's fence (+margin)?
    const Site* siteAt(glm::vec2 p, float margin = 0.0f) const;

    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear();

private:
    void enter(Site& s, Stage st);
    void finish(Site& s);
    Stage nextStage(const Site& s) const;
    float hoursFor(const Site& s, Stage st) const;
    uint8_t needsFor(const Site& s, Stage st) const;
    void placeSpots(Site& s) const;
    glm::vec2 streetGate(glm::vec2 lo, glm::vec2 hi) const;
    bool lotFree(uint64_t lot) const;

    const World& m_world;
    std::vector<Site> m_sites;
    std::vector<ConstructionEvent> m_events;
    uint32_t m_nextId = 1;
    double m_clock = -1.0;
    double m_nextCityCheck = 0.0;
    uint64_t m_seed = 0x9E3779B97F4A7C15ull;
};

} // namespace sandbox::construction
