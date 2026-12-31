#pragma once
// Drawing what HeliDamage.h does to the code-drawn helicopters (Air One, Guard Six, the news helicopter):
// the rotor with its torn-off blades missing, the pieces lying about, the wreck scorched and burning.

#include "HeliDamage.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <memory>
#include <vector>

namespace sandbox::heli {

class WreckView {
public:
    // The main rotor with the blades still on (its hub and grips always).
    const redline::Mesh* rotor(unsigned blades);
    const redline::Mesh* tailRotor();
    // The body's params: its paint tint as given, with the wreck's soot laid on (see the scene shader's ownSoot).
    static glm::vec4 bodyParams(const Hurt& h, float time, const glm::vec4& tint = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f));
    // Torn-off blades and tail rotors.
    void drawDebris(const Debris& d, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // Fire and smoke: a helicopter going down burning (its fuel went up in the air), or the wreck where it came down.
    void drawFire(const Hurt& h, const glm::vec3& pos, const glm::mat3& r, float groundY, float time, const glm::vec3& wind,
                  const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights);

private:
    std::unique_ptr<redline::Mesh> m_rotors[8], m_blade, m_tail;
};

} // namespace sandbox::heli
