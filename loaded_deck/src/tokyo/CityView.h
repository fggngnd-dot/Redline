#pragma once
// The city as the player sees it: chunks streamed round the camera, street
// lamps, the bay.
#include "City.h"
#include "Hoardings.h"

#include <redline/Renderer.h>
#include <redline/WorldStreamer.h>
#include <redline/physics/CollisionStreamer.h>

#include <memory>

namespace deck::tokyo {

class CityView {
public:
    CityView(const City& city, redline::physics::PhysicsWorld& physics);
    // Everything near a place, before showing it.
    void preload(const glm::vec3& at);
    void update(const glm::vec3& eye, const glm::vec3& forward, const std::vector<glm::vec3>& solidAround);
    void draw(const glm::vec3& eye, float hour, float seconds, float nightLights, std::vector<const redline::Mesh*>& meshes, std::vector<redline::MeshInstance>& instances,
              std::vector<redline::LocalLight>& lights) const;
    SignLights& signs() { return m_signs; }
    redline::StreamerStats stats() const { return m_streamer.stats(); }

private:
    const City& m_city;
    redline::WorldStreamer m_streamer;
    redline::physics::CollisionStreamer m_solid;
    std::unique_ptr<redline::Mesh> m_sea;
    SignLights m_signs;
};

} // namespace deck::tokyo
