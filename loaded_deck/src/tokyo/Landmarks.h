#pragma once
// The places everyone knows: the tower, the clock store, the theatres, the
// temple and the lifting bridge. Models and places: docs/LANDMARKS.md.
#include "City.h"

#include <redline/Renderer.h>
#include <redline/physics/PhysicsWorld.h>

#include <memory>

namespace deck::tokyo {

class Landmarks {
public:
    static void clearGround(City& city); // before anything looks at the city's buildings
    static bool grounds(glm::vec2 p); // on the plot of one of them, built on or not
    bool load(redline::TextureLibrary& lib);
    void upload(redline::physics::PhysicsWorld& physics);
    void draw(const glm::vec3& eye, float hour, float seconds, float nightLights, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const;

private:
    struct Part {
        redline::MeshData data;
        std::unique_ptr<redline::Mesh> mesh;
        float flags = 0.0f;
    };
    struct Thing {
        std::vector<Part> near, far;
        Part hour, minute;
    };
    std::vector<Thing> m_things;
};

} // namespace deck::tokyo
