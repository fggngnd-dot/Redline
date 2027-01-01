#pragma once
#include <string>
#include <chrono>
#include <future>
// Drawing the people on the streets: every look in pedLooks() gets the
// realistic MakeHuman body (HumanBody.h) with its own shape and clothes,
// plus a lighter copy for people further away. Each person on screen gets
// their own copy skinned to their skeleton every frame (on the CPU, like
// the player's body): the detailed body for the few nearest, the light one
// for everyone else.

#include "motion/CasinoMoves.h"
#include "Pedestrians.h"
#include "gore/BodyGore.h"
#include "ClothSim.h"
#include "HairSim.h"

#include <array>
#include <redline/Frustum.h>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox {

// A plain casino table for one of motion/CasinoMoves' moves, for pictures (lineups, REDLINE_TEO_CASINO): where its
// things are for the person, and a mesh of it with the chips, cards, dice and ball the frame says (world space, the
// person's feet at `feet` facing `face` * +z).
motion::CasinoSpot casinoTableSpot(motion::CasinoMove m);
std::unique_ptr<redline::Mesh> casinoTableProps(motion::CasinoMove m, const motion::CasinoSpot& s, const motion::CasinoFrame& f,
                                                const redline::physics::HumanoidPose& pose, const redline::physics::HumanoidRig& rig,
                                                const glm::vec3& feet, const glm::quat& face);

class CrowdMeshes {
public:
    // Builds every look's bodies (a second or two). False if the body files are missing.
    // `tier`: the weather they dress for (winter S6); load again when it changes.
    // Dressed already, it only sets the new clothes going: the looks that change are built one at a time on a worker
    // thread and swapped in from draw (stepRedress), so the frame never waits on them.
    bool load(const PedestrianSystem& people, DressTier tier = DressTier::Mild);
    bool redressing() const { return !m_pending.empty(); }
    ~CrowdMeshes();
    bool loaded() const { return !m_looks.empty(); }
    DressTier tier() const { return m_tier; }
    int year() const { return m_year; } // the dressYear() they were built for

    // Adds an instance for everyone in view. `blend`: how far between the
    // last two simulation steps this frame is.
    void draw(const PedestrianSystem& people, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
              std::vector<redline::MeshInstance>& out);

    // The weather for everyone's hair: set each frame (seconds of game clock,
    // 0..1 rain). The wind comes from windAt() where each person stands.
    float hairClock = 0.0f;
    float hairWetness = 0.0f;
    float hairDistance = 45.0f;
    // Clothes (C10): jacket fronts, hems and jeans swing and blow about this
    // close (ClothSim.h guides as skin bones); further out they ride the body.
    float clothDistance = 45.0f;
    bool clothSim = true;
    const glm::vec3* hairWind = nullptr; // if set: this wind everywhere instead (--wind) // hair is simulated this close; further, it just follows the head

    // Wounds drawn on the bodies (blood, holes, severed limbs); null for none.
    gore::BodyGore* gore = nullptr;
    // GPU skinning: the renderer's bone palette. Set, everyone unhurt shares
    // one mesh per look and is bent by their bones on the GPU (and people of
    // the same look are drawn together). Null = skin every body on the CPU.
    std::vector<glm::vec4>* bonePalette = nullptr;
    bool gpuSkinning = true;

    int nearBodies = 8;            // the detailed body for at most this many
    float nearDistance = 16.0f;    // metres
    float sculptedNearDistance = 10.0f; // the sculpted street people: their light copy past this (it keeps their folds)
    float sculptedFarDistance = 30.0f;  // ...and a coarser one past this
    float drawDistance = 140.0f;
    float lensDistance = 14.0f;    // the clear lenses of glasses are drawn this close
    // The near bodies of the sculpted street people are their middle copies unless the head is over
    // kLightPixelsPerMetre on screen (as Teo's): set each frame to projection[1][1] * screen height / 2.
    float pixelsPerMetreAt1m = 780.0f;
    float handDistance = 30.0f;    // fingers posed (grips) this close; further out, hands at rest

    size_t triangles(bool detailed) const;

    // Screenshot helper (--lineup): the given looks standing in a row in
    // their rest pose, `spacing` metres apart along +X (turned by `yaw`),
    // detailed bodies, built once.
    // lineupGrips >= 0 (--lineup-grips G): their forearms raised in front of
    // them showing hand shapes, person i grip G + i (anim::Grip).
    void drawLineup(const PedestrianSystem& people, const std::vector<int>& looks, const glm::vec3& start, float yaw,
                    float spacing, std::vector<redline::MeshInstance>& out);
    int lineupGrips = -1;

private:
    DressTier m_tier = DressTier::Mild;
    int m_year = 0;
    struct Look {
        redline::SkinnedMeshData full, light;
        // The near body short of really close (BodyLod.h): the full body's first midVertices vertices with these
        // triangles; none for the older looks. Kept as triangles only: its mesh is made on first use.
        std::vector<uint32_t> midIndices;
        size_t midVertices = 0;
        HairRig hair; // the guides both bodies' hair is bound to
        ClothRig cloth;         // the loose parts of their garments
        ClothBones clothBones;  // ...as skin bones of both bodies
        redline::SkinnedMeshData far; // the sculpted people past sculptedFarDistance (empty for the older looks)
        std::unique_ptr<redline::Mesh> fullGpu, lightGpu, midGpu, farGpu; // shared GPU-skinned copies (made on first use)
        float fullUsed = 0.0f, lightUsed = 0.0f, midUsed = 0.0f; // when each was last drawn (hair clock): unused ones are let go
        std::unique_ptr<redline::Mesh> lensGpu; // the clear lenses of their glasses (OwnBody.h), or null
    };
    struct Tier {
        size_t people = 0, triangles = 0;
        void add(size_t t) { ++people; triangles += t; }
    };
    struct Tally {
        uint64_t frames = 0;
        std::array<Tier, 5> sculpted{}, older{};
    };
    struct Slot {
        bool detailed = false;
        std::unique_ptr<redline::Mesh> mesh;
        bool seen = false;
        bool still = false; // lying still: skinned once, kept
        const redline::SkinnedMeshData* skin = nullptr; // what the mesh was made from
        uint32_t cutKey = 0; // ...and which limbs were off then (BodyGore::cutKey)
        uint64_t goreStamp = 0;
        int charStamp = 0; // how charred they were when last painted (CrowdMeshes.cpp paintChar)
        HairState hair;
        float hairClock = -1.0f;
        ClothState cloth;
    };
    std::vector<Look> m_looks;
    std::vector<std::string> m_keys; // what each look was built from (lookKey)
    // A redress under way (load when dressed already): the looks for the new weather, the next to look at, the one
    // being built.
    struct Built {
        size_t index = 0;
        bool ok = false;
        std::string error;
        Look look;
    };
    std::vector<PedLook> m_pending;
    size_t m_pendingAt = 0;
    std::future<Built> m_building;
    const PedestrianSystem* m_people = nullptr;
    int m_redressChanged = 0;
    double m_redressWorstMs = 0.0;
    std::chrono::steady_clock::time_point m_redressStart{};
    static bool buildLook(const redline::physics::HumanoidRig& rig, const PedLook& l, Look& look, bool& clothed, std::string& error);
    void stepRedress();
    std::unordered_map<uint32_t, Slot> m_slots;
    std::vector<std::unique_ptr<redline::Mesh>> m_lineup;
    std::vector<glm::vec3> m_lineupAt;
    std::vector<std::unique_ptr<redline::Mesh>> m_lineupProps; // (REDLINE_LINEUP_MOTION=casino:...: each one's table)
    std::vector<HairState> m_lineupHair;
    std::vector<ClothState> m_lineupCloth;
    float m_lineupClock = -1.0f;
    std::vector<redline::Vertex> m_vertices;
    std::vector<glm::mat4> m_bones;
};

} // namespace sandbox
