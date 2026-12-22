#pragma once
// The people of the night, dressed for September 1964: the Fathom Club's crew
// and guests, and Tokyo out in the rain. Bodies, hair and movement are
// Redline's; the clothes and the company are this game's.
#include "ship/Stage.h"

#include "Animation.h"
#include "HumanBody.h"

#include <redline/Skinning.h>

#include <memory>
#include <vector>

namespace deck {

enum class Dress {
    Croupier, CroupierLady, Barman, Guard,            // the house
    SuitGrey, SuitNavy, SuitBrown, SuitOld, DinnerJacket, LadyWine, LadyTeal, LadyIvory, // its guests
    Salaryman, SalarymanCoat, Officer, Labourer, OldMan, OfficeLady, LadyCoat, Student,  // ashore
    MatShirt, MatWork, MatSuit, MatGrey, MatOld, MatBare, // on rush mats, so without their shoes
    Count
};
enum class Stance { Move, Deal, Sit, Talk, Serve };

struct Person {
    Dress dress = Dress::SuitGrey;
    Stance stance = Stance::Move;
    glm::vec3 at{0.0f};  // feet; sitting: under the seat
    float yaw = 0.0f;    // faces (sin, cos) of this
    float seat = 0.76f;  // how high they sit
    float speed = 0.0f, phase = 0.0f;
    uint32_t seed = 0;
    bool umbrella = false;
    float glance = 0.0f, nod = 0.0f; // the head turned from the body, and bowed (radians)
    // What the arms are up to, over the stance: how is 0..1 of it.
    void (*act)(redline::physics::HumanoidPose&, float seconds, float how) = nullptr;
    float how = 0.0f;
    mutable glm::vec3 hand{0.0f}; // where the right hand was last drawn, to put something in it
    void walk(float metres, float mps); // along; keeps the feet in step
};

class People {
public:
    // Before TextureLibrary::build.
    static void registerTextures(redline::TextureLibrary& lib);
    bool load(); // builds every body, a few seconds on all cores
    void upload();
    // down: which way things fall in the stage's frame (people stand up against it).
    void draw(const Stage& s, const Person& p, const glm::vec3& eye, float seconds, const glm::vec3& down = {0, -1, 0}) const;
    float height(Dress d) const { return m_bodies[size_t(d)].rig->height(); }

private:
    struct Body {
        std::unique_ptr<redline::physics::HumanoidRig> rig;
        redline::SkinnedMeshData full, light;
        std::unique_ptr<redline::Mesh> fullMesh, lightMesh;
    };
    std::vector<Body> m_bodies;
    std::unique_ptr<redline::Mesh> m_umbrella[4]; // oiled paper, two; black cloth; a lady's
    mutable std::vector<glm::mat4> m_bones;
};

} // namespace deck
