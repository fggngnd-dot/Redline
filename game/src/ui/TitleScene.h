#pragma once
// The title screen's backdrop: the real, live game world (traffic moving,
// lights coming on) filmed by a slow camera, in a few shots of Shy Town at
// dusk that cut through black.

#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::ui {

class TitleScene {
public:
    explicit TitleScene(const World& world);

    // still = true: each shot holds still (the "reduce motion" option).
    void update(float dt, bool still);
    void restart();

    glm::vec3 position() const { return m_position; }
    glm::vec3 target() const { return m_target; }
    // How much the picture is faded to black (at the cuts), 0..1.
    float fade() const { return m_fade; }
    // True on the frame a new shot starts (load what's around it then).
    bool cut() const { return m_cut; }
    const std::string& shotName() const { return m_shots.empty() ? m_none : m_shots[m_shot].name; }

private:
    struct Shot {
        std::string name;
        glm::vec3 from, to;             // camera, start and end
        glm::vec3 lookFrom, lookTo;     // what it looks at, start and end
        float seconds = 14.0f;
    };
    std::vector<Shot> m_shots;
    size_t m_shot = 0;
    float m_time = 0.0f;
    float m_fade = 1.0f;
    bool m_cut = true;
    glm::vec3 m_position{0.0f}, m_target{0.0f, 0.0f, -1.0f};
    std::string m_none;
};

} // namespace sandbox::ui
