#pragma once
// A face that lives: the character pack's expression units (HumanBody.h,
// FaceRig; MakeHuman's 34 FACS-like blendshapes) blended every frame from
// what the character is going through.
//
//   - Blinks every 2-6 s (now and then a double blink), quicker when
//     stressed; eyes shut when knocked out or dead.
//   - Breathing: nostrils flare with each breath; after a sprint the mouth
//     opens and the breaths come fast and deep, easing off over seconds.
//   - Pain: a grimace (squint, lips pulled back, neck tight) when hit,
//     fading over a couple of seconds.
//   - Anger: brows down, lips pressed, a slight sneer (fists up, gun out).
//   - Fear: brows lifted in the middle, eyes wide (police after him).
//   - Talking: the jaw and lips moving (a phone call, a line of dialogue).
//   - A little life at rest: brows and mouth drift, a half smile now and then.
//
// Each unit eases to its target (fast for blinks, slower for moods), and
// the offsets are added after skinning, turned by each vertex's own bones,
// so they follow the head wherever it looks.

#include "HumanBody.h"

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>
#include <redline/Mesh.h>
#include <redline/Skinning.h>
#include <vector>

namespace sandbox {

struct MouthShape;

struct FaceInputs {
    float effort = 0.0f; // 0 rest .. 1 flat-out sprint
    float pain = 0.0f;   // 0 .. 1 just hit
    float anger = 0.0f;  // 0 .. 1 fighting / aiming
    float fear = 0.0f;   // 0 .. 1 hunted
    float talk = 0.0f;   // 0 .. 1 talking
    const MouthShape* line = nullptr; // saying a recorded line: the mouth it makes right now (VoiceFace.h); `talk` is made up without one
    float smile = 0.0f;  // 0 .. 1 a real smile (a selfie): cheeks up, eyes narrowed
    bool out = false;    // knocked out or dead: eyes closed, jaw slack
    float lids = 0.0f;    // how far the upper lids rest down on this person (CharacterBuild::lids)
    float content = 0.0f; // the corners of the mouth at rest on this person (CharacterBuild::content)
    bool noBlink = false; // hold the eyes still (screenshots)
};

struct FaceState {
    std::vector<float> weight;     // per unit, as shown
    float time = 0.0f;
    float nextBlink = 1.5f, blinkT = -1.0f;
    bool doubleBlink = false;
    float puff = 0.0f;             // breathlessness: rises while sprinting, fades after
    float breath = 0.0f;           // breathing phase
    float pain = 0.0f;             // held pain (fades)
    uint32_t seed = 1;
    float lidsDown = 0.0f;         // 0..1: the upper lids following eyes that look down (applyGaze)
};

// Eyes that look: each holds a point in the world while the head moves under it, then jumps (a saccade) to the next,
// a little ahead of where the head is turning, so the eyes lead and the head follows.
struct GazeState {
    bool started = false;
    std::array<std::vector<uint32_t>, 2> ball; // the eyeballs' vertices, left and right
    std::array<glm::vec3, 2> centre{};         // where each turns, in the bind pose
    glm::vec3 lastForward{0.0f, 0.0f, 1.0f};
    glm::vec3 turning{0.0f};                   // how fast the head's forward is moving (per second, smoothed)
    glm::vec3 held{0.0f, 0.0f, 1.0f};          // the direction being looked in (world)
    glm::vec2 eye{0.0f};                       // yaw and pitch in the head, as shown (radians)
    float next = 0.0f;                         // seconds to the next glance
    uint32_t glances = 0;
};

// Works out every unit's weight for this frame.
void updateFace(FaceState& state, const FaceRig& rig, const FaceInputs& in, float dt);

// Adds the weighted offsets to skinned vertices (as skinVertices wrote them).
void applyFace(const FaceRig& rig, const FaceState& state, const redline::SkinnedMeshData& skin,
               const std::vector<glm::mat4>& boneMatrices, std::vector<redline::Vertex>& skinned);

// Turns the eyeballs (after applyFace). `still`: eyes front (knocked out, held faces).
void applyGaze(GazeState& gaze, FaceState& face, const redline::SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices,
               bool still, float dt, std::vector<redline::Vertex>& skinned);

} // namespace sandbox
