#pragma once
// The people of the night, dressed for September 1964: the Fathom Club's crew
// and guests, and Tokyo out in the rain. Bodies, hair and movement are
// Redline's; the clothes and the company are this game's.
#include "ship/Stage.h"

#include "Animation.h"
#include "HumanBody.h"

#include <redline/Skinning.h>
#include <redline/anim/Skeleton.h>

#include <memory>
#include <vector>

namespace deck {

// The seed picks how someone stands, of seven captured ways (motion::idle). Two
// of those walk about by 0.7 m on the spot: whoever draws one gets its neighbour.
inline uint32_t steady(uint32_t seed)
{
    const uint32_t way = seed / 2u % 7u;
    return way == 3 || way == 6 ? seed - 2u : seed;
}

enum class Dress {
    Croupier, CroupierLady, Barman, Guard,            // the house
    SuitGrey, SuitNavy, SuitBrown, SuitOld, DinnerJacket, LadyWine, LadyTeal, LadyIvory, // its guests
    Salaryman, SalarymanCoat, Officer, Labourer, OldMan, OfficeLady, LadyCoat, Student,  // ashore
    MatShirt, MatWork, MatSuit, MatGrey, MatOld, MatBare, // on rush mats, so without their shoes
    Count
};
enum class Stance { Move, Deal, Sit, Talk, Serve };

// Something to take hold of, in the stage's space: where each hand (left, right)
// closes, and which way its palm and its fingers point.
struct Hold {
    bool on = false;
    glm::vec3 at[2]{}, palm[2]{}, fingers[2]{};
};

struct Person {
    Dress dress = Dress::SuitGrey;
    Stance stance = Stance::Move;
    glm::vec3 at{0.0f};  // feet; sitting: under the seat
    float yaw = 0.0f;    // faces (sin, cos) of this
    float seat = 0.76f;  // how high they sit
    float speed = 0.0f, phase = 0.0f;
    uint32_t seed = 0;
    bool umbrella = false;
    // What the wind does to them (tokyo/Gale.h): the way the umbrella points (0: as usual), its
    // state (0 whole, 1 inside out, 2 broken), a lean from upright, and how hunched they walk.
    glm::vec3 shaft{0.0f};
    uint8_t brolly = 0;
    glm::vec2 lean{0.0f};
    float hunch = 0.0f;
    float glance = 0.0f, nod = 0.0f; // the head turned from the body, and bowed (radians)
    // What the arms are up to, over the stance: how is 0..1 of it.
    void (*act)(redline::physics::HumanoidPose&, float seconds, float how) = nullptr;
    float how = 0.0f;
    redline::anim::HandGrips hands;   // what each hand is closed round; whoever sets it steps it
    Hold hold;                        // a wheel or handlebars
    const glm::quat* wrist = nullptr; // left and right, in place of the grip's own; for the one drawing
    mutable glm::vec3 hand{0.0f}; // where the right hand was last drawn, to put something in it
    void walk(float metres, float mps); // along; keeps the feet in step
    int umbrellaKind() const; // 0 and 1 oiled paper, 2 black cloth, 3 a lady's
};

class People {
public:
    // Before TextureLibrary::build.
    static void registerTextures(redline::TextureLibrary& lib);
    float lighterFrom = 4.0f; // metres: clothes with fewer triangles from here to 12
    bool load(); // builds every body, a few seconds on all cores
    void upload();
    // down: which way things fall in the stage's frame (people stand up against it).
    void draw(const Stage& s, const Person& p, const glm::vec3& eye, float seconds, const glm::vec3& down = {0, -1, 0}) const;
    float height(Dress d) const { return m_bodies[size_t(d)].rig->height(); }

private:
    struct Body {
        std::unique_ptr<redline::physics::HumanoidRig> rig;
        redline::SkinnedMeshData full, middle, light;
        std::unique_ptr<redline::Mesh> fullMesh, middleMesh, lightMesh;
    };
    std::vector<Body> m_bodies;
    std::unique_ptr<redline::Mesh> m_umbrella[3][4]; // whole, inside out, broken; oiled paper, two; black cloth; a lady's
    mutable std::vector<glm::mat4> m_bones;
};

} // namespace deck
