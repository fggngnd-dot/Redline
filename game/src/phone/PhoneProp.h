#pragma once
// The Plumm Ego in Teo's hand: a 3D phone (aluminium frame, black glass, a
// lit screen tinted like his wallpaper, the camera bump) placed at his right
// hand's grip, its screen turned toward his eyes, or flat to his ear on a call.

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace sandbox::phone {

class PhoneProp {
public:
    // Builds the meshes (needs the graphics device to exist).
    void build();
    // Adds the phone at the hand. `bones`: Teo's physics bones (world),
    // `hands`/`rig`: his finger pose and hand sizes. `raise`: 0..1 (nothing
    // drawn while it's in the pocket). `atEar`: on a call.
    void draw(const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones,
              const redline::anim::DetailPose& hands, const redline::anim::DetailRig& rig, float raise, bool atEar,
              int wallpaper, std::vector<redline::MeshInstance>& out) const;

private:
    std::unique_ptr<redline::Mesh> m_body, m_off;
    std::vector<std::unique_ptr<redline::Mesh>> m_screens; // lit, one per wallpaper
};

} // namespace sandbox::phone
