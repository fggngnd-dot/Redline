#pragma once
// One person posed on the CPU (the player; later anyone close enough to need
// it): skinning, clothes, face, eyes, rain/dirt/blood, skin detail, and the
// vertices packed for the graphics card, all as one job that runs on a task
// thread while the main thread builds the rest of the frame. The main thread
// only hands the packed vertices over (Mesh::updatePackedVertices).
//
//   body.start(parts, std::move(frame));  // as early in the frame as the bones are known
//   ...                                    // the rest of the draw list
//   body.wait();                           // then upload body.packed
//
// While a job runs, nothing else may touch what `parts` points at.
#include "CharacterGrime.h"
#include "ClothSim.h"
#include "FaceSim.h"
#include "HumanBody.h"
#include "Tattoos.h"
#include <redline/Mesh.h>
#include <redline/Parallel.h>
#include <redline/Skinning.h>
#include <glm/glm.hpp>
#include <vector>

namespace sandbox {

struct CpuBodyParts {
    const redline::SkinnedMeshData* skin = nullptr;    // the body drawn this frame (all of it, or its light copy)
    const redline::SkinnedMeshData* rigSkin = nullptr; // the full body the rigs below were made for
    const ClothRig* clothRig = nullptr;
    ClothState* cloth = nullptr;
    const FaceRig* faceRig = nullptr;
    FaceState* face = nullptr;
    GazeState* gaze = nullptr;
    CharacterGrime* grime = nullptr;
    const ShadowStandIn* standIn = nullptr; // his shadow past the nearest cascade (its vertices are the body's)
    TattooMesh* tattoos = nullptr;          // his ink on this body
};

struct CpuBodyFrame {
    std::vector<glm::mat4> bones; // as for redline::skinVertices
    glm::vec3 anchor{0.0f};       // where the skinned vertices are relative to
    float dt = 0.0f;
    ClothWeather weather;
    bool face = false;       // move the face (FaceState as updateFace left it)
    bool gazeStill = false;  // the eyes rest ahead
    float flush = 0.0f;      // SkinDetail's blood flow
    bool grime = false;      // step the grime with grimeIn
    GrimeInputs grimeIn;
};

class CpuBody {
public:
    ~CpuBody() { wait(); }
    // Waits for any job still running, then starts this one (on a task thread; inline with REDLINE_NO_PARALLEL=1).
    void start(const CpuBodyParts& parts, CpuBodyFrame&& frame);
    void wait();
    bool running() const { return m_running; }

    // After wait(): this frame's body.
    std::vector<redline::Vertex> skinned;   // posed, relative to the frame's anchor
    std::vector<redline::GpuVertex> packed; // the same, packed for the graphics card
    redline::Bounds bounds;
    std::vector<redline::Vertex> standInVertices;
    redline::Bounds tattooBounds;
    double ms = 0.0; // how long the job took (on its thread)

private:
    void run();
    CpuBodyParts m_parts;
    CpuBodyFrame m_frame;
    redline::TaskGroup m_tasks;
    bool m_running = false;
};

} // namespace sandbox
