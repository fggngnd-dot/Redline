#pragma once
// Motion matching: movement picked frame by frame from a pile of real motion
// capture instead of a hand-built graph of walk/run/turn/stop states.
//
// The database holds every frame of a set of clips (unstructured takes of
// someone walking about, starting, stopping, veering, turning on the spot,
// stepping backwards and sideways, jogging, running, plus loops). Each frame
// is described by a short feature vector: where the feet are and how fast
// they move, how fast the hips move, and where the body will be (and which
// way it will face) a third, two thirds and a whole second later. A few
// times a second the matcher builds the same vector for "the pose we're in
// now + where the game wants this person to go" and jumps to the database
// frame that fits best. Jumps are hidden by inertialization (PoseBlend.h),
// so there is no blend window and no foot sliding from cross-fades.
//
// The game keeps driving where the character goes (code-driven
// displacement, so controls stay responsive); the animation follows:
//  * playback-rate warping stretches the step to the speed actually moved;
//  * foot locking pins a planted foot where it landed (two-bone leg IK),
//    so feet don't skate when the clip and the game disagree a little.
//
// After Clavet's "Motion Matching and The Road to Next-Gen Animation"
// (GDC 2016) and Holden's "Code vs Data Driven Displacement" / "Dead
// Blending" write-ups.

#include "redline/anim/MotionClip.h"
#include "redline/anim/PoseBlend.h"
#include "redline/physics/Humanoid.h"

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace redline::anim {

// The feature vector, in the character's frame (+z ahead, +x to its left
// as yaw rotates +z toward +x; metres and m/s).
struct MatchFeatures {
    static constexpr int kFootPos = 0;     // left x,y,z, right x,y,z
    static constexpr int kFootVel = 6;     // left, right
    static constexpr int kHipVel = 12;     // x,y,z
    static constexpr int kTrajPos = 15;    // (x,z) at each future sample
    static constexpr int kTrajDir = 21;    // facing (x,z) at each future sample
    static constexpr int kDims = 27;
    static constexpr int kFutureFrames[3] = {10, 20, 30}; // at 30 fps: 1/3, 2/3, 1 s
};

// Where the game wants someone to be over the next second: positions and
// facings at the three future samples, in the character's frame.
struct DesiredTrajectory {
    std::array<glm::vec2, 3> position{};  // (x, z)
    std::array<glm::vec2, 3> direction{}; // unit (x, z); (0, 1) = keep facing ahead
};

// How much each group of features counts in the search.
struct MatchWeights {
    float footPos = 0.75f, footVel = 1.0f, hipVel = 1.0f, trajPos = 1.0f, trajDir = 1.5f;
};

class MotionDatabase {
public:
    using Weights = MatchWeights;

    // Adds every frame of a clip. `loops`: the clip wraps (cycles), so every
    // frame can look a second ahead; otherwise the last second only looks as
    // far as the end and the last few frames are never jumped to.
    // `tag`: anything the game wants to know about the clip (gait group...).
    void add(const MotionClip& clip, int tag = 0);
    // Works out every frame's features, the normalization and the search
    // bounds, with a rig of the reference size (1.78 m).
    void build(const physics::HumanoidRig& rig, const MatchWeights& w = MatchWeights{});

    int size() const { return int(m_entries.size()); }
    // How high an ankle sits when the foot is flat on the ground (metres, 1.78 m body).
    float ankleGround() const { return m_ankleGround; }
    bool empty() const { return m_entries.empty(); }
    int clipCount() const { return int(m_clips.size()); }
    const MotionClip& clip(int c) const { return *m_clips[size_t(c)].clip; }
    int clipTag(int c) const { return m_clips[size_t(c)].tag; }

    struct Entry {
        int clip = 0;
        int frame = 0;
        bool searchable = true;
        bool contact[2] = {false, false}; // left, right foot planted
    };
    const Entry& entry(int i) const { return m_entries[size_t(i)]; }
    // Database index of a clip's frame (frames clamped / wrapped).
    int index(int clip, int frame) const;
    // The frame after `i` within its clip (wrapping loops; the last frame of
    // a one-shot stays put). Returns -1 at the end of a one-shot clip.
    int next(int i) const;

    // Normalized features of frame i (kDims floats).
    const float* features(int i) const { return &m_features[size_t(i) * MatchFeatures::kDims]; }
    // Raw (un-normalized) features of frame i.
    void rawFeatures(int i, float* out) const;
    // Raw -> normalized in place.
    void normalize(float* f) const;

    // The best frame for a normalized query. Frames of `avoidClip` within
    // [avoidFrom, avoidTo] are skipped (the stretch already playing).
    // `tagMask`: only clips whose (1 << tag) is in the mask. Returns -1 if none.
    int search(const float* query, float& bestCost, int avoidClip = -1, int avoidFrom = 0, int avoidTo = -1,
               uint32_t tagMask = ~0u) const;
    float cost(const float* query, int i) const;

private:
    struct ClipRef {
        const MotionClip* clip;
        int tag;
        int first; // first database index
    };
    std::vector<ClipRef> m_clips;
    std::vector<Entry> m_entries;
    std::vector<float> m_features;
    std::array<float, MatchFeatures::kDims> m_offset{}, m_scale{};
    float m_ankleGround = 0.1f;
    // Search acceleration: bounds of every block of kBlock frames.
    static constexpr int kBlock = 16;
    std::vector<float> m_blockMin, m_blockMax;
};

// One character's motion matching playback.
class MotionMatcher {
public:
    float searchInterval = 0.1f;   // seconds between searches
    float switchMargin = 0.05f;    // a new frame must beat the current one by this much (cost units)
    float maxRate = 1.3f, minRate = 0.75f; // playback-rate warping bounds
    uint32_t tagMask = ~0u;        // which clips may be used
    PoseInertializer inertia;

    void reset() { m_index = -1; inertia.reset(); m_lock[0].active = m_lock[1].active = false; }
    bool started() const { return m_index >= 0; }

    // Moves on by dt and returns the pose to show. `desired`: where the game
    // wants the character over the next second (character frame);
    // `velocity`: how fast it is really moving (character frame, m/s), used
    // for rate warping. `force`: search now (a sudden change of plan).
    void update(const MotionDatabase& db, const DesiredTrajectory& desired, const glm::vec3& velocity, float dt,
                physics::HumanoidPose& out, bool force = false, float scale = 1.0f);

    // Foot locking (call after update with the pose about to be drawn,
    // standing at `feet` turned by `facing`): a foot the clip says is planted
    // stays where it touched down, within `maxSlip` metres, by leg IK.
    void lockFeet(const MotionDatabase& db, const physics::HumanoidRig& rig, physics::HumanoidPose& pose,
                  const glm::vec3& feet, const glm::quat& facing, float dt, float maxSlip = 0.2f);

    int current() const { return m_index; }
    // How fast the capture itself is moving its root right now, in the
    // character's frame (m/s, at the current playback rate). For data-driven
    // displacement: a stop can carry on as far as the real person did.
    glm::vec3 rootVelocity(const MotionDatabase& db) const;
    int lastSearchResult() const { return m_lastBest; }
    int switches() const { return m_switches; }
    float playRate() const { return m_rate; }

private:
    int m_index = -1;
    float m_frac = 0.0f;      // fraction of a frame past m_index
    float m_sinceSearch = 1e9f;
    float m_rate = 1.0f;
    int m_lastBest = -1;
    int m_switches = 0;
    struct Lock {
        bool active = false;
        glm::vec3 at{0.0f};
        float weight = 0.0f;
    } m_lock[2];
};

// Desired trajectory from a simple movement model: velocity eases from
// `velocity` toward `targetVelocity` at `accel` m/s² (the same law the game
// moves the character by), facing turns from `yaw` toward `targetYaw` at
// `turnRate` (fraction per second, like Player's turn; or, with
// `linearTurn`, radians per second at most, like people's turnToward).
// World-space inputs; output in the character's frame at `yaw`.
DesiredTrajectory predictTrajectory(const glm::vec3& velocity, const glm::vec3& targetVelocity, float accel, float yaw,
                                    float targetYaw, float turnRate, bool linearTurn = false);

} // namespace redline::anim
