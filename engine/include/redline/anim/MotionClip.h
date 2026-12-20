#pragma once
// Motion-captured movement for the 14-bone humanoid (physics/Humanoid.h).
//
// Clips come from real motion capture (the CMU Graphics Lab Motion Capture
// Database), retargeted offline onto Redline's skeleton by
// tools/mocap/retarget.py and stored as small .rmc files in assets/motion.
// Each frame holds every bone's rotation (relative to its parent), how far
// the pelvis sits from its rest position (relative to the character's
// heading), and where the character's root (feet, heading) has moved to.
//
// Cycles (walks, runs) loop seamlessly and all start at the moment the left
// heel strikes the ground, so two cycles can be blended at the same phase.

#include "redline/physics/Humanoid.h"

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <string>
#include <vector>

namespace redline::anim {

struct MotionClip {
    std::string name;
    float fps = 30.0f;
    bool loops = false;   // plays round and round
    bool cycle = false;   // a walk/run cycle, phase 0 = left heel strike
    float speed = 0.0f;   // m/s along the heading (cycles: the pace it was captured at)
    float distance = 0.0f; // metres covered by one play-through (cycles: one full stride, two steps)

    struct Frame {
        std::array<glm::quat, physics::BoneCount> local;
        glm::vec3 pelvis{0.0f}; // offset from the rest pelvis, heading space, metres (1.78 m person)
        glm::vec3 root{0.0f};   // x, z (metres) and yaw (radians) relative to the first frame
    };
    std::vector<Frame> frames;

    float duration() const { return frames.empty() ? 0.0f : float(frames.size() - (loops ? 0 : 1)) / fps; }
    // The pose at `seconds` (wrapped for looping clips, clamped otherwise).
    // `scale`: the character's size relative to 1.78 m (pelvis offsets scale with it).
    void sample(float seconds, physics::HumanoidPose& out, float scale = 1.0f) const;
    // Same, at a fraction 0..1 of the way through.
    void samplePhase(float phase, physics::HumanoidPose& out, float scale = 1.0f) const;
    // Root (x, z, yaw) at a time.
    glm::vec3 rootAt(float seconds) const;
};

// Reads one .rmc file. Returns false (and logs why) on failure.
bool loadMotionClip(const std::string& path, MotionClip& out);
// Holds a clip's head to a real neck's range and mends mocap flips (done by
// loadMotionClip; exposed for clips built in code and for the checks).
void keepHeadOnNeck(MotionClip& clip);

// Every clip in a folder, by name (the file name without .rmc).
class MotionLibrary {
public:
    // Loads every .rmc in `folder`. Returns how many loaded.
    int load(const std::string& folder);
    const MotionClip* find(const std::string& name) const;
    const std::vector<std::unique_ptr<MotionClip>>& clips() const { return m_clips; }
    bool empty() const { return m_clips.empty(); }

private:
    std::vector<std::unique_ptr<MotionClip>> m_clips;
};

} // namespace redline::anim
