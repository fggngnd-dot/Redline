#pragma once
// The things Teo can change in Springfield, standing in its streets: the boot
// shop's sparking sign and the switch that stops it, the state nursery's crate
// of oak seedlings and the bed nobody planted, the square's landmarks (should
// any of them fall), and the racks that sell the paper. What he does goes in
// the TownRecord, with the day; what it leads to is the town of every later
// year: World builds the buildings (springfield/Square.cpp), this the rest.

#include "Simulation.h"
#include "timetravel/TownRecord.h"

#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::timetravel {

// What holding T would do here.
enum class DeedAct : uint8_t { None, SwitchOff, TakeSeedling, Plant, TakePaper };
enum class DeedSound : uint8_t { Spark, Switch, Dig, Leaves, Paper };

glm::vec2 squareCentre(const World& w); // the middle of the crossing
glm::vec2 treeBed(const World& w);      // on the southwest corner, meant for a tree
// Whether an oak could go in the ground here: a yard, a park, a wood, the bed. Not a street, a floor or a car park.
bool plantable(const World& w, glm::vec2 at);

class TownDeeds {
public:
    ~TownDeeds();
    TownRecord record;
    std::function<void(DeedSound, float gain)> sound;
    bool drawing = false; // there is a renderer to make meshes for (not in the headless checks)

    // He's in this town now, on this day (a new game, a load, a jump). `sim` already has its world.
    void enter(Simulation& sim, const Date& today);
    // Takes what it put in the physics out again.
    void leave(Simulation& sim);
    // Once a frame. True if something fell that the record didn't know of.
    bool update(Simulation& sim, const Date& today, float dt);

    // What he could do where he stands ("" and None: nothing). Some prompts have nothing to hold for.
    DeedAct offer(const Simulation& sim, const Date& today, std::string& prompt) const;
    // He did it. TakePaper is the caller's.
    void act(DeedAct what, Simulation& sim, const Date& today);

    void draw(const Simulation& sim, const glm::vec3& eye, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const;
    bool carryingSeedling() const { return m_seedling; }
    // What just came down, for the note on screen ("" once read).
    std::string takeNews() { return std::exchange(m_news, {}); }
    // The trees a town has on a day: those planted by then and not built over since.
    std::vector<PlantedTree> standing(const World& w, const Date& today) const;

    void save(story::StoryState& flags) const;
    void restore(const story::StoryState& flags);

private:
    enum class Sign : uint8_t { None, Lit, Dark, Faulty };
    Sign sign(const Date& today) const;
    std::unique_ptr<redline::Mesh> make(redline::MeshBuilder& mb) const;
    void growTrees(Simulation& sim, const Date& today);
    void sparkBurst(int count);

    struct Oak {
        glm::vec3 foot{0.0f};
        float height = 0.0f;
        std::unique_ptr<redline::Mesh> lod[3];
        JPH::BodyID trunk;
    };
    struct Rack {
        glm::vec3 at{0.0f};
        float yaw = 0.0f;
    };
    struct Spark {
        glm::vec3 at{0.0f}, v{0.0f};
        float life = 0.0f, whole = 1.0f;
    };
    struct Named { // a building of the square, watched
        Front front = Front::None;
        uint64_t seed = 0;
    };

    std::vector<Oak> m_oaks;
    std::vector<Rack> m_racks;
    std::vector<Named> m_named;
    std::unique_ptr<redline::Mesh> m_neonLit, m_neonDark, m_leverUp, m_leverDown, m_bed, m_crate, m_seedlingMesh, m_rack, m_spark;
    glm::vec3 m_signAt{0.0f}, m_wires{0.0f}, m_lever{0.0f}, m_signOut{0.0f};
    glm::vec3 m_bedAt{0.0f}, m_crateAt{0.0f};
    bool m_springfield = false, m_bedHere = false, m_crateHere = false;
    Sign m_sign = Sign::None;
    std::vector<Spark> m_sparks;
    float m_nextBurst = 1.0f, m_glow = 1.0f, m_watch = 0.0f, m_clock = 0.0f, m_arc = 0.0f;
    uint32_t m_roll = 0x51F15Eu;
    int m_grown = 0; // the day the trees were built for
    bool m_seedling = false;
    std::string m_news;
};

} // namespace sandbox::timetravel
