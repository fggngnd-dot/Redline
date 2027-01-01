#pragma once
// Flames on people whose clothes are alight (PedestrianSystem::stepBurning: Pedestrian::burning), drawn with the
// same baked fire as the burning cars: Blender Mantaflow simulations rendered into flipbooks (fx/FireFlipbooks.h,
// tools/fire/). A few upright cards ride each burning person's body (chest, hips, back, the arms and legs), turned
// to the camera and leaning with how they move, bigger while the fire is at its height; with a warm light on
// what is round them.

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <array>
#include <memory>
#include <vector>

namespace sandbox {

class PedestrianSystem;

class BurningPeopleView {
public:
    BurningPeopleView();
    void draw(const PedestrianSystem& people, float blend, const glm::vec3& viewPos, float time, const glm::vec3& wind,
              std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights);

private:
    std::array<std::unique_ptr<redline::Mesh>, 4> m_cards; // FireSim Engine, Licks, Small, Wisps
};

} // namespace sandbox
