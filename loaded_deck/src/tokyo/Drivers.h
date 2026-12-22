#pragma once
// Where a driver's hands go: on the rim at ten to two, or on the handlebars.
#include "People.h"
#include "tokyo/Garage.h"

#include <algorithm>

namespace deck {

// steer: the front wheels' angle, as Motion has it.
inline Hold atTheWheel(Model m, float steer)
{
    const Garage::Spec& s = Garage::spec(m);
    Hold h;
    if (s.axis == glm::vec3(0.0f)) // the tram has a controller
        return h;
    h.on = true;
    const glm::vec3 n = glm::normalize(s.axis);
    for (int i = 0; i < 2; ++i) {
        const float side = i ? -1.0f : 1.0f;
        if (const bool scooter = m == Model::Scooter; scooter || m == Model::Launch) {
            const glm::mat3 turn = scooter ? glm::mat3_cast(glm::angleAxis(steer, n)) : glm::mat3(1.0f);
            h.at[i] = s.steering + turn * (scooter ? glm::vec3(side * 0.295f, 0.070f, -0.090f) : glm::vec3(side * 0.365f, 0, 0)); // (the launch: by two of its spokes)
            h.palm[i] = turn * glm::vec3(0, -1.0f, 0.25f);
            h.fingers[i] = turn * glm::vec3(-side * 0.10f, -0.2f, 1.0f);
            continue;
        }
        // The rim's middle line, measured from tokyo_vehicles.gltf.
        const float rim = m == Model::KeiVan ? 0.189f : m == Model::Taxi ? 0.204f : m == Model::Sedan ? 0.214f : m == Model::ThreeWheeler ? 0.209f
                        : m == Model::Lorry ? 0.234f : 0.254f;
        // The wheel goes round nine times as far as the road wheels; hands go with it a little, then shuffle.
        const float angle = 0.40f - side * std::clamp(steer * 9.0f, -0.55f, 0.55f);
        const glm::vec3 up = glm::normalize(glm::cross(n, glm::vec3(1, 0, 0))) * (glm::cross(n, glm::vec3(1, 0, 0)).y < 0.0f ? -1.0f : 1.0f);
        const glm::vec3 r = glm::vec3(side * std::cos(angle), 0, 0) + up * std::sin(angle);
        h.at[i] = s.steering + r * rim;
        h.palm[i] = -r * 0.95f - n * 0.30f;
        h.fingers[i] = -n * 0.95f + r * 0.30f;
    }
    return h;
}

} // namespace deck
