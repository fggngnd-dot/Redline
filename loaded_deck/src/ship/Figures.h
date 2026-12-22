#pragma once
// The six people aboard you get to know: the five rivals and the Captain. Unlike the crowd they
// have faces that move (Redline's expression units, worn by any body), hands that close round
// things, and whatever they wear on their heads and round their necks.
#include "Stage.h"

#include "FaceSim.h"
#include "HumanBody.h"

#include <redline/Skinning.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <memory>
#include <vector>

namespace deck {

enum class Who { Heir, Sharp, Star, Cook, Widow, Captain, Count };
constexpr int kRivals = 5; // the first five

struct Figure {
    Who who = Who::Heir;
    glm::vec3 at{0.0f};  // the feet; sitting: on the floor under the middle of the seat
    float yaw = 0.0f;    // faces (sin, cos) of this
    bool sitting = false;
    float seat = 0.46f;  // how high the chair is
    float speed = 0.0f, phase = 0.0f;
    uint32_t seed = 1;
    float lean = 0.0f;             // toward the table, radians
    float turn = 0.0f, nod = 0.0f; // the head from the body
    // A hand doing something: left then right. how: 0 at rest .. 1 there.
    struct Hand {
        glm::vec3 at{0.0f};                              // where the grip closes, stage frame
        glm::vec3 palm{0, -1, 0}, fingers{0, 0, 1};      // which way they face, in the body's own frame
        redline::anim::Grip grip = redline::anim::Grip::Relaxed;
        float how = 0.0f;
    } hand[2];
    // What the face is going through, 0..1 each.
    struct Mood { float strain = 0.0f, smile = 0.0f, talk = 0.0f, anger = 0.0f; } mood;
    void (*act)(redline::physics::HumanoidPose&, float seconds, float how) = nullptr; // standing: over the walk
    float how = 0.0f;
    mutable glm::vec3 holds[2]{};      // where each hand's grip was last drawn
    mutable glm::vec3 head{0.0f};      // and the middle of the head
    void walk(float metres, float mps);
};

class Figures {
public:
    bool load();   // after the textures are registered; a couple of seconds, on all cores
    void upload();
    void draw(const Stage& s, const Figure& f, const glm::vec3& eye, float seconds, const glm::vec3& down = {0, -1, 0}) const;
    float height(Who w) const { return m_bodies[size_t(w)].rig->height(); }

private:
    struct Worn { int bone; redline::MeshData data; bool glass; std::unique_ptr<redline::Mesh> mesh; };
    struct Body {
        std::unique_ptr<redline::physics::HumanoidRig> rig;
        redline::SkinnedMeshData rest, face, light; // all but the face; the face; everything, simpler
        sandbox::FaceRig moves;                     // offsets of `face`'s vertices
        std::unique_ptr<redline::Mesh> restMesh, faceMesh, lightMesh;
        std::vector<Worn> worn;
        mutable sandbox::FaceState state;
        mutable std::vector<redline::Vertex> shown;
        mutable float drawn = -1.0f;                // when, for the face's own clock
    };
    void split(Body& b, redline::SkinnedMeshData& full);
    void dress(Who w, Body& b, const redline::SkinnedMeshData& full);
    std::vector<Body> m_bodies;
    mutable std::vector<glm::mat4> m_bones;
};

} // namespace deck
