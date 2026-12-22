#pragma once
// Which sign hangs where. The same lot always wears the same signs: only
// question is how close you stand.
#include "City.h"
#include "Signs.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <map>
#include <memory>

namespace deck::tokyo {

struct Hung {
    int sign = 0;    // index into signCatalogue()
    int variant = 0; // its colours and wear, 0 .. kSignVariants - 1
    glm::mat4 place{1.0f};
};
inline constexpr int kSignVariants = 2;
std::vector<Hung> signsOn(const Lot& lot);

// Every sign near the camera, glass, case and light. Each design is built once, on
// worker threads at the start, and drawn wherever it hangs.
class SignLights {
public:
    explicit SignLights(const City& city);
    void upload(); // main thread, once the renderer exists
    void draw(const glm::vec3& eye, float hour, float seconds, float nightLights, std::vector<redline::MeshInstance>& instances,
              std::vector<redline::LocalLight>& lights) const;
    size_t count() const { return m_total; }

    // Signs the wind has got at (Tear.h), by the one that hung there: where they are now, and
    // how much of their light is left; below 0 somebody else draws them.
    struct Moved { glm::mat4 place{1.0f}; float lit = 1.0f; };
    std::map<const Hung*, Moved> moved;
    const std::vector<Hung>* hungIn(int x, int z) const // a chunk's; they stay where they are in memory
    {
        const auto it = m_hung.find({x, z});
        return it == m_hung.end() ? nullptr : &it->second;
    }

private:
    struct Design {
        redline::MeshData near, mid, far, body;
        std::unique_ptr<redline::Mesh> mesh[4]; // glass and all; glow ribbons; fewer; the case alone, for shadows
        std::vector<redline::neon::TubeLight> lights;
        redline::neon::Sign hours; // when it's lit; no tubes
        float reach = 1.0f;        // radius
    };
    std::vector<Design> m_designs; // sign * kSignVariants + variant
    std::map<std::pair<int, int>, std::vector<Hung>> m_hung; // by chunk
    size_t m_total = 0;
};

} // namespace deck::tokyo
