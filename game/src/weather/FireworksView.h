#pragma once

// Seasons S12: draws the fireworks. Each star is a glowing streak along the
// way it flies (the eye and a camera both smear a bright moving point), sized
// so a star 300 m off still reads; crackle stars blink. The bursts flash the
// water and the towers through the renderer's local lights, and their smoke
// hangs in grey clouds lit by the next bursts.

#include "Fireworks.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::weather {

class FireworksView {
public:
    FireworksView();
    void draw(const Fireworks& fw, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>* lights) const;

private:
    std::unique_ptr<redline::Mesh> m_streak[7]; // one per star colour, along +z, 1 m long
    std::unique_ptr<redline::Mesh> m_shell;     // the climbing shell's comet tail
    std::unique_ptr<redline::Mesh> m_smoke;
};

} // namespace sandbox::weather
