#pragma once
// Drawing Lead Foot Raceway (activities/Raceway.h): the rental karts (tube
// frame, moulded seat, wrap-around bumpers, pods and nose in each kart's
// colour, a pull-start four-stroke on the right, front wheels that steer),
// the regulars in their open-face helmets, the five start lights on the
// gantry, the chase camera, and the HUD (place, lap, times, the lights, the
// results board).

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::activities {

class Raceway;

class KartView {
public:
    KartView();
    ~KartView();
    // The karts in the pit when nobody's racing; in a race, the field and the lights.
    void draw(const Raceway& raceway, std::vector<redline::MeshInstance>& out) const;
    bool camera(const Raceway& raceway, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY);
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Raceway& raceway, float now, bool hidden) const;

private:
    std::unique_ptr<redline::Mesh> m_kart, m_frontWheel, m_driver, m_lampOn, m_lampOff;
    glm::vec3 m_camAt{0.0f}, m_camLook{0.0f};
    bool m_camInit = false;
};

} // namespace sandbox::activities
