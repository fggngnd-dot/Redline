#pragma once
// The underground sites as you play them (underground/Underground.h has their
// layouts): doors that open and shut (solid when shut), the lantern you light
// and the generator you start, the escape ladder, the valuables down there,
// the rooms' light, and what being down there means: sheltered from a
// tornado with the cellar shut, hidden from the police with the blast door
// shut. Saved with the game.

#include "underground/Underground.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline {
struct IndoorVolume;
struct LocalLight;
} // namespace redline

namespace sandbox {
class Simulation;
class World;
namespace valuables {
class LootSystem;
}
} // namespace sandbox

namespace sandbox::underground {

struct UndergroundInput {
    bool interact = false; // E pressed this frame
    bool onFoot = true;
};

// Something to hear (WorldAudio::underground).
struct UgSound {
    enum Kind : uint8_t {
        DoorOpen,
        DoorShut,
        BlastSwing, // the heavy door starting to move
        BlastSeal,  // ... and its dogs going home
        HatchOpen,
        HatchShut,
        Match,      // lighting the lantern
        GenStart,   // the diesel cranking and catching
        GenStop,
        Climb,
    } kind = DoorOpen;
    glm::vec3 at{0.0f};
};

class UndergroundSystem {
public:
    explicit UndergroundSystem(const World& world);
    ~UndergroundSystem();

    void setLoot(valuables::LootSystem* loot) { m_loot = loot; }
    void update(Simulation& sim, const UndergroundInput& in, float dt);
    // Removes the doors' bodies and the valuables put out (before the simulation goes).
    void shutdown(Simulation& sim);

    // ---- What the player sees and does
    const std::string& prompt() const { return m_prompt; }
    bool interactKeyTaken() const { return !m_prompt.empty(); }
    const std::string& message() const { return m_message; }
    float messageAge() const { return m_messageAge; }
    // The site and room the player is in (nullptr / -1: not underground).
    const Site* playerSite() const { return m_inside; }
    int playerRoom() const { return m_room; }
    const std::string& whereText() const { return m_where; }
    // In a site with every door to the outside shut.
    bool sealed() const { return m_sealed; }
    // Tornadoes, hail, debris can't reach you (a shut storm cellar or bunker).
    bool sheltered() const { return m_inside && m_sealed; }
    // Out of every officer's and helicopter's sight, and no trail to follow
    // (Simulation::setPlayerConcealed): a shut bunker, or deep in one.
    bool concealed() const { return m_concealed; }
    // `p` is in a room with a roof over it (not a stair well open to the sky): no rain,
    // snow or falling leaves are drawn round a camera there.
    bool underRoof(const glm::vec3& p) const;

    // ---- The sites near the player, as they are now (for UndergroundView)
    struct Live {
        const Site* site = nullptr;
        std::vector<float> open;              // per door, 0 shut .. 1 open
        std::vector<JPH::BodyID> blockers;    // per door: solid while shut
        std::vector<bool> unlocked;           // per door: opened from inside once (the hatch)
        bool generator = false;               // running
        float power = 0.0f;                   // the tubes: 0 dark .. 1 lit (they flicker on)
        bool lantern = false;
        std::vector<uint32_t> lootIds;        // valuables put out (0: taken or not out)
    };
    const std::vector<Live>& live() const { return m_live; }
    // A door leaf's world transform (rotation, then the hinge's position).
    static void doorTransform(const Site& s, const Door& d, float open, glm::mat3& rotation, glm::vec3& position);

    // ---- Light: the rooms near `view` as indoor volumes (at most `maxVolumes`), and their lamps.
    void lighting(const glm::vec3& view, float time, float daylight, size_t maxVolumes, std::vector<redline::IndoorVolume>& volumes,
                  std::vector<redline::LocalLight>& lights) const;

    std::vector<UgSound> takeSounds()
    {
        std::vector<UgSound> out;
        out.swap(m_sounds);
        return out;
    }

    // ---- Saving: doors left open or shut, lanterns lit, generators running, hatches opened.
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear(); // a new game

    // For the checks: work a door / the generator / the lantern of the site at once.
    void setDoor(const Site& s, int door, bool open);
    void setGenerator(const Site& s, bool on);
    void setLantern(const Site& s, bool lit);
    // Snaps a live site's doors and power to what is wanted now, with no swing (after a load, for shots).
    void settle(const Site& s);
    // The nearest live generator to `view` with any power: where it stands and how far it has run up (0 none).
    float nearestGenerator(const glm::vec3& view, glm::vec3& at) const;

private:
    struct Saved {
        std::vector<int8_t> door; // -1 as built, 0 shut, 1 open
        std::vector<bool> unlocked;
        bool generator = false, lantern = false;
    };
    Live* liveFor(const Site& s);
    Saved& saved(const Site& s);
    void sync(Simulation& sim, Live& l, float dt);
    bool doorWanted(const Live& l, int door) const;

    const World& m_world;
    valuables::LootSystem* m_loot = nullptr;
    std::vector<Live> m_live;
    bool m_hadHazards = false; // last frame put an open manhole in the traffic's way
    std::unordered_map<uint64_t, Saved> m_saved;
    const Site* m_inside = nullptr;
    int m_room = -1;
    bool m_sealed = false, m_concealed = false;
    std::string m_prompt, m_message, m_where;
    float m_messageAge = 1e9f;
    float m_time = 0.0f;
    std::vector<UgSound> m_sounds;
    std::vector<const Site*> m_scratch;
};

} // namespace sandbox::underground
