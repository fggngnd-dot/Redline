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
//     With a lip-sync track (voice/LipSync.h) the mouth makes the shapes of
//     the words actually being said instead.
//   - A little life at rest: brows and mouth drift, a half smile now and then.
//
// Each unit eases to its target (fast for blinks, slower for moods), and
// the offsets are added after skinning, turned by each vertex's own bones,
// so they follow the head wherever it looks.

#include "HumanBody.h"
#include "voice/LipSync.h"

#include <cstdint>
#include <glm/mat4x4.hpp>
#include <redline/Mesh.h>
#include <redline/Skinning.h>
#include <vector>

namespace sandbox {

struct FaceInputs {
    float effort = 0.0f; // 0 rest .. 1 flat-out sprint
    float pain = 0.0f;   // 0 .. 1 just hit
    float anger = 0.0f;  // 0 .. 1 fighting / aiming
    float fear = 0.0f;   // 0 .. 1 hunted
    float talk = 0.0f;   // 0 .. 1 talking
    float smile = 0.0f;  // 0 .. 1 a real smile (a selfie): cheeks up, eyes narrowed
    bool lipSync = false; // the mouth follows `visemes` (a line being said) instead of the made-up talking
    voice::VisemeWeights visemes{};
    bool out = false;    // knocked out or dead: eyes closed, jaw slack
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
};

// Works out every unit's weight for this frame.
void updateFace(FaceState& state, const FaceRig& rig, const FaceInputs& in, float dt);

// Adds the weighted offsets to skinned vertices (as skinVertices wrote them).
void applyFace(const FaceRig& rig, const FaceState& state, const redline::SkinnedMeshData& skin,
               const std::vector<glm::mat4>& boneMatrices, std::vector<redline::Vertex>& skinned);

} // namespace sandbox
