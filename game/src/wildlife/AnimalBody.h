#pragma once
// Four-legged animals: their skeleton, their skinned body (built in code
// from the species' real proportions: no blocks, every body a smooth loft
// of fur over muscle), and how they move (walk, trot, gallop or hop, graze,
// look round, raise a tail in alarm), all worked out procedurally.
//
// Model space: the animal faces +Z, up is +Y, its left is +X, and the
// origin is on the ground under its middle. Bone transforms follow the same
// convention as people (redline::physics::BoneTransform): a joint position
// and a rotation from the bind pose, where every bone's frame is the
// model's.

#include "Species.h"

#include <redline/Skinning.h>
#include <redline/physics/Humanoid.h>

#include <array>
#include <functional>
#include <string>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace sandbox::wildlife {

enum AnimalBone : int {
    Pelvis, Chest, Neck, Head, Tail,
    FrontUpperL, FrontLowerL, FrontFootL,
    FrontUpperR, FrontLowerR, FrontFootR,
    HindUpperL, HindLowerL, HindFootL,
    HindUpperR, HindLowerR, HindFootR,
    AnimalBoneCount
};

using BoneTransform = redline::physics::BoneTransform;
using AnimalBones = std::array<BoneTransform, AnimalBoneCount>;

int animalBoneParent(int bone);
bool isLegBone(int bone);

// One animal's build: its species, sex and size. Legendary animals are
// bigger, scarred or oddly coloured.
struct AnimalLook {
    SpeciesId species = SpeciesId::Whitetail;
    bool male = false;
    float scale = 1.0f;          // on top of the species' (and male) size
    glm::vec3 tint{1.0f};        // multiplies the coat
    bool albino = false;         // a white coat (the Kessick Ghost)
    int antlerPoints = 4;        // tines per side, for antlered males
    uint32_t seed = 1;
    float young = 0.0f;          // W4: 0 grown .. a fawn, cub or piglet (no antlers yet, baby markings)
    float antlerGrowth = 1.0f;   // W4: 0 cast .. 1 full grown (antlers regrow every summer)
    bool velvet = false;         // W4: still growing, in their velvet skin
};

class AnimalSkeleton {
public:
    AnimalSkeleton() = default;
    explicit AnimalSkeleton(const AnimalLook& look);

    const AnimalLook& look() const { return m_look; }
    const SpeciesInfo& info() const { return species(m_look.species); }
    float size() const { return m_size; }        // overall scale applied to the species' numbers
    float height() const { return m_height; }    // shoulder height, metres
    float length() const { return m_length; }    // rump to chest
    float mass() const { return m_mass; }        // kg

    glm::vec3 joint(int b) const { return m_joint[size_t(b)]; }  // rest position (model space)
    glm::vec3 end(int b) const { return m_end[size_t(b)]; }      // where the bone ends (its child's joint, a hoof, the snout)
    float radius(int b) const { return m_radius[size_t(b)]; }    // how thick it is (hits, ragdoll)

private:
    AnimalLook m_look;
    float m_size = 1.0f, m_height = 1.0f, m_length = 1.0f, m_mass = 50.0f;
    std::array<glm::vec3, AnimalBoneCount> m_joint{}, m_end{};
    std::array<float, AnimalBoneCount> m_radius{};
};

// What the body is doing this moment (filled by the AI, read by animate()).
struct AnimalMotion {
    float phase = 0.0f;   // gait cycle, 0..1 repeating
    float speed = 0.0f;   // m/s over the ground
    float turn = 0.0f;    // rad/s (leans and bends into turns)
    float graze = 0.0f;   // 0 head up .. 1 nose in the grass
    float alert = 0.0f;   // 0 relaxed .. 1 head high, ears up, staring
    float headYaw = 0.0f; // where it looks, relative to the body (radians, + = left)
    float tailUp = 0.0f;  // 0 down .. 1 raised (a whitetail's white flag)
    float lunge = 0.0f;   // 0..1 an attack: a bite or a swipe
    float rear = 0.0f;    // 0..1 standing up on the hind legs (bears)
    float time = 0.0f;    // seconds, for idle movement
    float rest = 0.0f;    // 0 standing .. 1 bedded down, legs folded under (W3)
    float shake = 0.0f;   // 0..1 a shake of the head (flies) or, wet, the whole body
    float wet = 0.0f;     // a shake throws the whole coat about when wet
    float spar = 0.0f;    // 0..1 head down, braced: antlers locked with a rival (W4)
};

struct AnimalPose {
    std::array<glm::quat, AnimalBoneCount> local;
    glm::vec3 rootOffset{0.0f}; // moves the pelvis (bobbing)
    AnimalPose() { local.fill(glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); }
};

Gait gaitFor(const SpeciesInfo& s, float speed);
void animate(const AnimalSkeleton& skeleton, const AnimalMotion& motion, AnimalPose& out);
// A natural death pose for an animal that died out of ragdoll range: lying on its side.
void deathPose(const AnimalSkeleton& skeleton, float side, AnimalPose& out);

// Bones in the world. `feet`: the ground under the animal; `facing`:
// its heading and tilt to the ground's slope.
void poseToWorld(const AnimalSkeleton& skeleton, const AnimalPose& pose, const glm::vec3& feet, const glm::quat& facing,
                 AnimalBones& out);

// Feet on the ground (wildlife W3): after poseToWorld, each leg is bent (two-bone IK on
// its upper and lower bones) so its foot meets the real ground under it, not the flat
// plane the body was tilted to: a hoof up on a rock, one down in a rut. Steps keep their
// lift; reach is capped so a leg never stretches past straight. `ground` gives the
// height at a point (x, z). Returns how far the body was lowered so the lowest foot
// still reaches (metres, >= 0).
float plantFeet(const AnimalSkeleton& skeleton, const glm::vec3& feet, const glm::quat& facing,
                const std::function<float(float, float)>& ground, AnimalBones& bones);

// The skinned body. `detailed`: the near version (about 6-9k triangles), else a light one for distance.
redline::SkinnedMeshData buildAnimalMesh(const AnimalSkeleton& skeleton, bool detailed);
// The code-built parts as text, for the Blender pipeline (tools/wildlife/build_animal.py).
std::string animalGuide(const AnimalSkeleton& skeleton);
// Skinning matrices for `bones`, relative to `anchor` (the instance's position).
void animalSkinMatrices(const AnimalSkeleton& skeleton, const AnimalBones& bones, const glm::vec3& anchor,
                        std::vector<glm::mat4>& out);

// Where a ray first hits the animal's body (bones as capsules). Returns the bone or -1.
int raycastAnimal(const AnimalSkeleton& skeleton, const AnimalBones& bones, const glm::vec3& from, const glm::vec3& dir,
                  float maxDistance, float& distance, glm::vec3& normal);
// The heart and lungs: just behind the front legs, low in the chest.
glm::vec3 vitalsPoint(const AnimalSkeleton& skeleton, const AnimalBones& bones);

} // namespace sandbox::wildlife
