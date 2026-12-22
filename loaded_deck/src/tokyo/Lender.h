#pragma once
// Asayake Trading, Shimbashi: the man you owe. His door on the lender's
// street, his sign over it and his doorman in front.
#include "../People.h"
#include "City.h"

#include <redline/Neon.h>

namespace deck::tokyo {

class Lender {
public:
    explicit Lender(City& city); // picks his house; before anything is built
    void clearFront(City& city) const; // after the streets are furnished
    void build();                // once the textures are in
    bool atDoor(const glm::vec3& feet) const;
    glm::vec3 door() const { return m_door; }
    glm::vec3 out() const { return m_out; } // away from his wall
    void draw(const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;

private:
    glm::vec3 m_door{0.0f}, m_right{1, 0, 0}, m_out{0, 0, 1}; // on the pavement, the wall behind
    glm::mat4 m_sign{1.0f};
    std::unique_ptr<redline::Mesh> m_front, m_lit, m_tubes;
    std::vector<redline::neon::TubeLight> m_glow;
};

} // namespace deck::tokyo
