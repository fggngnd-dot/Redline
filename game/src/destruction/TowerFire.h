#pragma once
// A fire in a framed building that stays standing: office towers, shop
// blocks, the big masonry loft and apartment blocks (destruction milestone
// D11). The breakable houses and walk-ups burn room by room through
// BuildingFire; these burn zone by zone, floor by floor, over the same bay
// grid that blasts blow out (Facades.h).
//
// The model, from fire engineering and the record of real high-rise fires
// (One Meridian Plaza 1991, the Cook County Administration Building 2003,
// Windsor Tower 2005, Grenfell 2017, Plasco 2017):
//
//   * Zones: each storey's perimeter, a stretch of facade ~3 bays wide and as
//     deep as the rooms behind it. Each zone goes through BuildingFire's
//     stages (incipient, growth as t^2, flashover, fully developed, decay).
//   * Fuel load from Eurocode 1-1-2's design values: offices ~420 MJ per m²
//     of floor, homes ~780, shops ~600. Fully developed burning is limited by
//     the air the broken windows let in: Kawagoe's ~1.5 Av sqrt(Hv) MW, so a
//     zone burns ~15-30 minutes and the fire travels on across the floor.
//   * Sprinklers (Chicago has required them in new high-rises since 1975,
//     commercial ones retrofitted after the 2003 Cook County fire): heads
//     open ~1-2 minutes into growth and hold a fire to its first room in all
//     but a few percent of real fires. A blast that rips the bay out breaks
//     the branch lines; one that takes the street-level bays can break the
//     riser and put the whole system out.
//   * Spread: to the next zone on the floor in a few minutes (a travelling
//     fire), to the far side of the floor in ~10-15; up the outside, flames
//     out of one window lapping in at the one above, in ~5-20 minutes
//     ("autoexposure", faster up a curtain wall's slab-edge gap); up the
//     shafts and stairs much more slowly.
//   * Structure: what's fully alight heats the floor over it. Protected steel
//     and concrete are rated for 2-3 hours of a standard fire; the slab over
//     a zone that burns past that sags and drops (Windsor Tower's upper
//     floors, Plasco's collapse after 3.5 h). A blast that strips the
//     fireproofing (WTC) cuts that to a fraction.
//   * Firefighters: the hose lines from the street reach a few storeys; above
//     that it's an interior attack off the standpipes, which takes ~10 minutes
//     to get going, floor by floor from the lowest one burning.

#include "World.h"
#include "WorldMeshes.h"
#include "destruction/BuildingFire.h"

#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox::destruction {

struct TowerWindow {
    glm::vec3 centre{0.0f};
    glm::vec3 out{0.0f, 0.0f, 1.0f};
    glm::vec2 size{1.2f, 1.6f};
    int pane = 0;
};

struct TowerZone {
    FireRoom room;                     // the zone's air, stage, fuel, heat (neighbours/above: zone indices)
    std::vector<int> bays;             // the bays (pane indices) along its stretch of facade
    std::vector<TowerWindow> windows;
    std::vector<int> farSide;          // other zones on the floor (through the corridors and the core)
    glm::vec3 face{0.0f};              // the middle of its stretch of facade
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    float area = 0.0f;                 // m² of floor
    float ventilation = 0.0f;          // Av sqrt(Hv), its windows (m^2.5)
    bool sprinklers = false;           // working heads over it
    bool stripped = false;             // fireproofing blown off (a blast)
    bool slabDown = false;             // the floor over it has fallen in
    float leapTimer = 0.0f, farTimer = 0.0f, shaftTimer = 0.0f;
};

// The floor over a zone gave way (the facade code draws the hole; the
// destruction system throws the debris and the dust).
struct SlabFailure {
    int zone = 0;
    glm::vec3 position{0.0f};
};

class TowerFire {
public:
    // The building on `lot`: its bays and windows. sprinklered: the building
    // has a working system (age and use decide; see sprinklered()).
    TowerFire(const BlockPlan& block, const Lot& lot, float baseY);

    // Does the building on this lot have sprinklers? Towers, offices and
    // hotels yes; newer apartment towers; older flats over shops, lofts
    // and walk-ups mostly not.
    static bool sprinklered(const BlockPlan& block, const Lot& lot);

    uint64_t lot() const { return m_lot; }
    int bx() const { return m_bx; }
    int bz() const { return m_bz; }
    glm::vec3 centre() const { return m_centre; }
    glm::vec2 halfSize() const { return m_half; }
    int floors() const { return m_floors; }
    bool valid() const { return !m_zones.empty(); }

    // Sets the zone around `point` alight (the nearest within 4 m of its
    // facade, on the floor at that height). accelerant: petrol, a blast, a
    // burning car (straight to late growth). False when nothing's there.
    bool ignite(const glm::vec3& point, bool accelerant);
    void igniteZone(int zone, bool accelerant);
    // A blast tore bays out: their branch lines and fireproofing are gone;
    // enough of the street-level ones and the riser goes too.
    void blastDamage(const std::vector<int>& panes);
    void step(float dt);
    // A hose stream reaching `point` from the street for `dt` seconds; every
    // stream on the building also counts toward getting the standpipe attack going.
    void hose(const glm::vec3& point, float dt);

    std::vector<FireEvent> takeEvents();
    std::vector<SlabFailure> takeSlabFailures();

    const std::vector<TowerZone>& zones() const { return m_zones; }
    bool burning() const;
    int zonesInvolved() const;
    int zonesAlight() const;
    int floorsAlight() const;
    float heat() const;
    bool hottest(glm::vec3& at) const;
    int alarm() const;
    bool sprinklersWorking() const { return m_sprinklers && !m_riserOut; }
    float attack() const { return m_attack; }

    // "towerfire lot riserOut attack zone:stage,stageTime,fuel%,exposure,flags;..."
    std::string save() const;
    bool load(const std::string& text);

    float timeScale = 1.0f; // as BuildingFire's: > 1 runs the fire faster (tests, screenshots)

    // Standard fire exposure (s at full fire) the frame over a zone is rated for.
    static constexpr float kRatingSteel = 7200.0f, kRatingConcrete = 10800.0f;
    static constexpr float kStandpipeSetup = 600.0f; // seconds of crews on scene before water reaches an upper floor

    // Seconds of full fire the frame over this zone takes before it gives way.
    float rating(const TowerZone& z) const;

private:
    void setStage(int zone, FireStage stage);

    uint64_t m_lot = 0;
    int m_bx = 0, m_bz = 0;
    glm::vec3 m_centre{0.0f};
    glm::vec2 m_half{5.0f};
    int m_floors = 0;
    bool m_glass = false, m_sprinklers = false, m_riserOut = false;
    float m_attack = 0.0f; // crew-seconds of hose work on the building
    std::vector<TowerZone> m_zones;
    std::vector<FireEvent> m_events;
    std::vector<SlabFailure> m_slabs;
    uint32_t m_seed = 1;
};

} // namespace sandbox::destruction
