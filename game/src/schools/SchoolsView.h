#pragma once
// Draws the shut schools, the children's museum and the scrapyards (schools/ShutSchools.h): each
// site's mesh is built the first time the player comes near it, a simple far shape past 260 m.
// None of them has a light on.

#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::schools {

class SchoolsView {
public:
    void draw(const World& world, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void clear()
    {
        m_schools.clear();
        m_scrap.clear();
    }

    struct Site {
        std::unique_ptr<redline::Mesh> near, far;
    };

private:
    std::vector<Site> m_schools, m_scrap;
};

} // namespace sandbox::schools
