#pragma once
// Loose valuables in the world and what Teo carries (GemProject G1).
//
// Anything from the catalogue (valuables/Valuables.h) can lie somewhere: a
// tray of loose stones on a jeweller's bench, gold bars on vault shelves, a
// necklace draped over a jewellery box, banknotes that flutter down when a
// strap is cut. Near the player every one is a real body in the loot physics
// (LootPhysics.h), copying the real world's shapes; far off it just keeps its
// pose. Look at one and press E to take it (hold E to sweep up everything
// small in front of you), G to drop the last thing taken.
//
// What you take goes in your pockets (2 litres, 4 kg: stones, rings, coins,
// a strap or two) or, once you've picked up a duffel bag, in the bag (55
// litres, 30 kg). Cash goes straight into your money. The rest is the haul:
// it's worth its street value only to a fence, who pays a share of it.

#include "valuables/LootPhysics.h"
#include "valuables/Valuables.h"

#include <functional>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::valuables {

struct LootItem {
    uint32_t id = 0;
    int kind = -1;
    Pose pose;
    std::vector<Pose> links; // chains: every link
    int body = -1;           // in LootPhysics, while it's near
    std::string where;       // who it belongs to ("Union Lake Bank HQ vault"), for crime
    std::string key;         // set by whoever placed it: once taken, saved, so it isn't put back
    bool alive = true;
};

struct LootInput {
    bool onFoot = false;
    glm::vec3 feet{0.0f};      // the player's
    glm::vec3 viewPos{0.0f}, viewDir{0.0f, 0.0f, -1.0f};
    bool take = false;         // E pressed
    bool takeHeld = false;     // E held (sweep)
    bool drop = false;         // G
};

class LootSystem {
public:
    explicit LootSystem(Catalogue& catalogue);

    void setWorld(redline::physics::PhysicsWorld* world) { m_physics.setWorld(world); }
    LootPhysics& physics() { return m_physics; }

    // Puts a thing down (or throws it, with a velocity). Returns its id.
    uint32_t spawn(int kind, const Pose& pose, const glm::vec3& velocity = glm::vec3(0.0f), const std::string& where = {},
                   const glm::vec3& spin = glm::vec3(0.0f));
    uint32_t spawn(const std::string& kindId, const Pose& pose, const std::string& where = {});
    // A scatter of things on a surface: `count` of `kind` dropped from just above `centre`
    // within `half` (x, z), each turned at random. Settles under the physics.
    void scatter(int kind, int count, const glm::vec3& centre, const glm::vec2& half, uint32_t seed, const std::string& where = {});
    // Lays things out in rows on a flat surface, as on a display table or a heist's
    // count-up: each row's kinds side by side (spaced by their own size), rows one behind
    // the other going `forward` from `front` (the near edge's middle, on the surface).
    // Returns the ids, row by row.
    std::vector<uint32_t> layOut(const std::vector<std::vector<int>>& rows, const glm::vec3& front, const glm::vec3& forward,
                                 const std::string& where = {});
    void remove(uint32_t id);
    void clear();
    // A new game: nothing lying about, nothing taken, nothing carried.
    void reset();
    // Marks a placed thing so taking it is remembered (see wasTaken).
    void setKey(uint32_t id, const std::string& key);

    void update(float dt, const LootInput& in);

    const std::vector<LootItem>& items() const { return m_items; }
    const LootItem* item(uint32_t id) const;
    // The one you're looking at (within reach), if any.
    const LootItem* aimed() const { return m_aimed >= 0 ? &m_items[size_t(m_aimed)] : nullptr; }

    // ---- What Teo carries
    struct Carried {
        int kind = -1;
        std::string where;
    };
    const std::vector<Carried>& haul() const { return m_haul; }
    bool hasBag() const { return m_bag >= 0; }
    float carriedKg() const;
    float carriedLitres(bool inPockets) const;
    long long haulValue() const;    // street value
    long long fenceValue() const;   // what a fence pays
    // Takes it into the haul (or the bag) if it fits. False (with why) if not.
    bool take(int kind, const std::string& where, std::string* why = nullptr);
    // Puts the last thing taken back down in front of the player.
    bool dropLast(const glm::vec3& at, const glm::vec3& forward);
    // A fence buys the lot (or one family): returns the dollars, empties it.
    long long sellToFence(int family = -1);

    // Cash taken goes here (the game's money: PlaceSystem::addCash).
    std::function<void(int dollars)> onCash;
    // Something was taken from somewhere that belongs to someone (for crime).
    std::function<void(const LootItem&)> onTaken;

    const std::string& prompt() const { return m_prompt; }
    const std::string& detail() const { return m_detail; } // the aimed thing's second line
    const std::string& message() const { return m_message; }
    float messageAge() const { return m_messageAge; }
    std::vector<Clink> takeClinks() { return m_physics.takeClinks(); }
    // Things picked up since last asked (for the sound of it): where, and what.
    struct PickUp {
        glm::vec3 position{0.0f};
        int kind = -1;
    };
    std::vector<PickUp> takePickUps()
    {
        std::vector<PickUp> out;
        out.swap(m_pickUps);
        return out;
    }

    // Save lines: what's been taken (per place) and the haul.
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    bool wasTaken(const std::string& key) const;

    // Hull points of a kind's outline (centred, metres), cached.
    const std::vector<glm::vec3>& hullOf(int kind);

    float reach = 1.7f;           // m from the eye
    float activeRadius = 40.0f;   // bodies within this of the player

private:
    void say(const std::string& m);
    int findAimed(const LootInput& in) const;
    void takeItem(size_t index);
    std::string describe(const Kind& k) const;

    Catalogue& m_catalogue;
    LootPhysics m_physics;
    std::vector<LootItem> m_items;
    std::vector<Carried> m_haul;
    std::vector<std::string> m_taken; // place keys taken from (save)
    std::vector<std::vector<glm::vec3>> m_hulls;
    std::vector<PickUp> m_pickUps;
    int m_bag = -1;                   // the duffel's kind, while carrying one
    uint32_t m_nextId = 1;
    int m_aimed = -1;
    float m_sweepClock = 0.0f;
    std::string m_prompt, m_detail, m_message;
    float m_messageAge = 1e9f;
};

} // namespace sandbox::valuables
