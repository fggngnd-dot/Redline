#pragma once
// Teo's piercings and jewelry on his body (LB4), with real physics: chains
// are particle chains (Verlet, fixed link lengths) that hang round his neck,
// rest on his chest and collar (or on the shirt over it), swing when he runs,
// turns or jumps, blow in the wind and settle; hoops are pendulums through
// the hole in the skin; a bracelet is a loose ring that slides round the
// wrist under gravity. Studs, bars, the watch and rings ride rigidly on the
// skin or bone they sit on. Every piece is built in code (torus links, balls,
// a watch case) as Material::Metal tinted gold, silver or black steel.
//
// Built once from the bind pose of the body it's worn on; posed each frame
// from the skinned body (after hair, cloth and face have moved it).

#include "body/Jewels.h"

#include <redline/Mesh.h>
#include <redline/Skinning.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace sandbox {

// One simulated chain: particles round the neck.
struct JewelChain {
    body::JewelPiece piece = body::JewelPiece::CubanChain;
    body::JewelMetal metal = body::JewelMetal::Gold;
    std::vector<glm::vec3> rest;          // bind pose, metres (settled once at build)
    std::vector<glm::vec3> at, previous;  // this frame / last frame, world metres
    std::vector<float> hold;              // per particle: how hard it's held to its place on him (friction on the nape)
    std::vector<std::vector<uint32_t>> near; // per particle: the surface vertices it can touch from where it rests (skin indices)
    std::vector<std::vector<uint32_t>> nearNow; // ...and from where it is now (refreshed a few particles a frame)
    std::vector<uint32_t> surface;        // every surface vertex a chain could ever touch (neck, chest, back, jaw)
    std::vector<glm::vec3> surfaceBind;   // their bind-pose positions (metres)
    size_t refresh = 0;                   // round robin over the particles for nearNow
    float calm = 0.0f;                    // 0..1: how still he's been (a still man's chain eases back into place)
    float link = 0.01f;                   // metres between particles
    float radius = 0.003f;                // half the chain's thickness
    int bone = 2;                         // what carries it (the chest)
    glm::vec3 centreBind{0.0f};           // the neck's centre at the chain's height (bind, metres)
    // Dog tags: a pendulum hanging off the lowest particle.
    int tagFrom = -1;
    glm::vec3 tagAt{0.0f}, tagPrev{0.0f};
    glm::vec3 tagNormal{0.0f};            // the surface the tags lie on (zero: hanging free)
    // The body's motion: particles ride along with it and feel only its changes in speed (inertia).
    glm::mat4 lastBody{1.0f};
    std::vector<glm::vec3> bodyVel; // per particle: how fast the body under it moved last frame
    glm::vec3 tagBodyVel{0.0f};
};

// A ring through the skin that hangs and swings (lobe/helix hoops, nose, septum, lip rings).
struct JewelHoop {
    body::JewelPiece piece = body::JewelPiece::LobeHoopL;
    body::JewelMetal metal = body::JewelMetal::Gold;
    uint32_t vertex = 0;        // the skin vertex the hole is in
    int bone = 3;               // the head
    glm::vec3 holeBind{1, 0, 0};// the hole's direction at rest (bind, unit)
    glm::vec3 hangBind{0, -1, 0};// where the ring hangs from the hole at rest (bind, unit)
    glm::vec3 surfaceBind{1, 0, 0};// the skin's outward normal there at rest
    float sink = 0.0f;          // how far the hole is under the vertex (metres, into the flesh)
    float major = 0.008f, wire = 0.0011f;
    float gravity = 1.0f;       // 0 = hugs its rest direction, 1 = hangs free
    glm::vec3 centre{0.0f}, previous{0.0f};
    glm::mat4 lastHead{1.0f};
    glm::vec3 bodyVel{0.0f};
};

// A piece fixed to the skin or a bone: studs, the eyebrow bar, the watch, rings, the bracelet.
struct JewelRigid {
    body::JewelPiece piece = body::JewelPiece::LobeStudL;
    body::JewelMetal metal = body::JewelMetal::Gold;
    int vertex = -1;            // rides on this skin vertex (studs, bar); -1 = on the bone
    int bone = 0;               // the bone it turns with
    glm::vec3 atBind{0.0f};     // bind, metres: the centre (bone pieces)
    glm::vec3 axisBind{0, 1, 0};// along the limb / out of the skin
    glm::vec3 upBind{0, 0, 1};  // the watch face's way / the signet's top
    float radius = 0.01f;       // round the limb (watch band, ring, bracelet)
    // The bracelet slides: its centre's offset from the wrist's, in the wrist's cross-section.
    glm::vec3 slide{0.0f}, slidePrev{0.0f};
    glm::vec3 lastCentre{0.0f}, bodyVel{0.0f};
    bool started = false;
};

struct JewelryRig {
    std::vector<body::Jewel> worn;   // what it was built from
    size_t skinVertices = 0;         // the body it fits
    float unit = 1.0f;               // bind units -> metres
    std::vector<JewelChain> chains;
    std::vector<JewelHoop> hoops;
    std::vector<JewelRigid> rigids;
    redline::MeshData mesh;          // rebuilt by poseJewelry (relative to the anchor)
    bool started = false;
    int placed = 0;                  // pieces that found a place on him
    bool empty() const { return chains.empty() && hoops.empty() && rigids.empty(); }
};

// Fits `jewels` to this body (its bind pose; any skin works, a pack or the runtime body).
JewelryRig buildJewelry(const redline::SkinnedMeshData& skin, const std::vector<body::Jewel>& jewels);
bool sameJewels(const std::vector<body::Jewel>& a, const std::vector<body::Jewel>& b);

struct JewelryWeather {
    glm::vec3 wind{0.0f}; // metres per second
    glm::vec3 gravity{0.0f, -9.81f, 0.0f};
};

// Steps the physics by dt and rebuilds rig.mesh round this frame's body.
// boneMatrices as for skinVertices (after updateHair has filled the hands),
// `skinned` relative to `anchor` (the world position everything is drawn from).
redline::Bounds poseJewelry(JewelryRig& rig, const redline::SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices,
                            const std::vector<redline::Vertex>& skinned, const glm::vec3& anchor, float dt,
                            const JewelryWeather& weather);

// Where a piece sits this frame (world metres), for checks: chains give their
// lowest particle, hoops their centre, rigid pieces their centre. False if not worn.
bool jewelAt(const JewelryRig& rig, body::JewelPiece piece, glm::vec3& out);

} // namespace sandbox
