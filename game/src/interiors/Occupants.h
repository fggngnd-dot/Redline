#pragma once
// The people inside the generated buildings round the player (I10b).
//
// Tenants.h says who lives in each flat and who works at each desk and
// counter; the living city's routines (life/Routine.h) say what each of them
// is doing right now. Whoever that puts at home is in their flat: asleep in
// their own bed at night, on the sofa, at the kitchen table or the stove in
// the evening. Whoever is on shift is at their post: behind the counter, at a
// desk, on the warehouse floor. As the clock goes round they come and go (the
// living city walks them out of the street door; this takes them out of the
// room), and the street crowd never doubles anyone who is indoors.
//
// They are ordinary people to the rest of the game (PedestrianSystem staff):
// they see a gun, cower behind the counter, call the police, get hurt. Anyone
// who has had a fright is let go to the street crowd's rules and never put
// back at a spot this session.

#include "interiors/InteriorSystem.h"
#include "interiors/Tenants.h"
#include "life/Census.h"

#include <glm/mat3x3.hpp>
#include <redline/Mesh.h>

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace sandbox {
class PedestrianSystem;
namespace life {
class LifeSystem;
}
} // namespace sandbox

namespace sandbox::interiors {

class Occupants {
public:
    // Ids with this bit are people minding an open shop whom the census doesn't know.
    static constexpr life::ResidentId kStandIn = 0x80000000u;
    // Someone at a spot right now.
    struct Person {
        life::ResidentId id = life::kNobody;
        glm::vec3 feet{0.0f};
        float yaw = 0.0f;
        Spot::Kind kind = Spot::Kind::Stand;
        float seat = -1.0f;
        bool lounge = false;   // on a sofa or an armchair (sat back), not a chair at a table (sat up)
        float footrest = -1.0f; // a stool's ring (Spot::footrest)
        int look = 0;
        bool asleep = false;
        bool together = false; // sitting with someone else in the room (they talk)
        glm::vec3 bed{0.0f};   // asleep: the bed's centre on the mattress top
        glm::vec2 bedSize{0.0f}; // its width and length
        std::string what;      // "asleep in 2R", "on shift at Kelly's Tap"...
        bool customer = false; // out at a bar, a diner, the laundromat
        int business = -1;     // where (a Business)
    };

    // Who should be where: the homes and posts within `radius` of `centre`
    // (and on floors near it), at most `cap` people, nearest first.
    void refresh(const InteriorSystem& interiors, const life::LifeSystem& life, const glm::vec3& centre);
    const std::vector<Person>& present() const { return m_present; }
    // Where people are asleep (for InteriorSystem::setSleepers: their lights go out).
    std::vector<glm::vec3> sleepers() const;
    // The covers pulled up over whoever's asleep: one duvet per bed in use.
    struct Duvet {
        glm::mat3 basis{1.0f}; // the unit duvet (duvetMesh) turned and stretched to the bed
        glm::vec3 position{0.0f};
        int style = 0;         // which of the duvet covers (0 .. kDuvetStyles-1)
        int shape = 0;         // who's under it (DuvetShape): the bodies it rises over
        glm::vec3 bed{0.0f};   // the middle of the mattress
    };
    // Who's under the covers: one down the middle of a single bed, or one or both sides of a double.
    enum DuvetShape { Single = 0, Left, Right, Both, kDuvetShapes };
    std::vector<Duvet> duvets() const;
    static constexpr int kDuvetStyles = 4;
    // A duvet a metre square, draped: x across -0.5..0.5, z from the sleepers' chests (0)
    // to the foot of the bed (1), falling over the mattress's sides and foot; y in metres, rising
    // over the bodies under it (`shape`) in soft folds.
    static redline::MeshData duvetMesh(int style, int shape);

    // Puts them in the world (spawning, moving on, letting go) and poses the sleepers;
    // call after the pedestrians' step every frame.
    void sync(PedestrianSystem& people);
    // Everyone out (teleports, tests).
    void clear(PedestrianSystem& people);

    // The tenancy of a block (cached; tests).
    const Tenancy& tenancy(const life::Census& census, const InteriorSystem::PeoplePlaces& places);

    float radius = 24.0f;    // metres round the player
    float floorsAround = 7.5f; // metres up or down
    int cap = 22;
    bool customers = true;   // fill bars, diners and laundromats with the public
    float refreshEvery = 1.5f; // seconds between refreshes (sync every frame)

    struct Stats {
        int asleep = 0, home = 0, working = 0, customers = 0, spawned = 0, letGo = 0;
        double refreshMs = 0.0;
    };
    const Stats& stats() const { return m_stats; }
    int inWorld() const { return int(m_peds.size()); }
    // The pedestrian standing in for a resident (0: not in the world).
    uint32_t pedestrianOf(life::ResidentId id) const;

private:
    std::map<std::pair<int, int>, std::pair<std::shared_ptr<const InteriorSystem::PeoplePlaces>, Tenancy>> m_tenancy;
    std::vector<Person> m_present;
    struct InWorld {
        uint32_t ped = 0;
        Person at;
    };
    std::map<life::ResidentId, InWorld> m_peds;
    std::set<life::ResidentId> m_shaken; // had a fright: not put back at a spot
    Stats m_stats;
};

} // namespace sandbox::interiors
