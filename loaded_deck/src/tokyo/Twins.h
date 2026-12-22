#pragma once
// Draws the thunder tribe's twin (assets/models/tokyo_twin.gltf) and whoever is
// on it: down on the tank with both hands on the bars and their feet on the
// pegs, leaning with it, or going down the road after it.
#include "../People.h"
#include "Motorbike.h"

#include <redline/Textures.h>

#include <memory>

namespace deck::tokyo {

class Twins {
public:
    bool load(redline::TextureLibrary& lib); // before TextureLibrary::build
    void upload();

    struct Pose {
        glm::vec3 at{0.0f};    // on the road, between the wheels
        glm::mat3 turn{1.0f};  // leaning and all
        float steer = 0.0f;    // + = to its left
        float spin = 0.0f;     // radians the wheels have rolled
        int scheme = 0;        // 0 red, 1 black, 2 blue
        bool lamps = true, braking = false;
    };
    // On its stand, leaning a little to its left.
    static Pose parked(const glm::vec3& at, float yaw, int scheme);

    void draw(const Pose& p, const glm::vec3& eye, float nightLights, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const;
    // tuck: 0 sitting up .. 1 chin on the tank. look: the head turned, + = left.
    void rider(const People& people, const Pose& p, Dress dress, bool helmet, float tuck, float look, uint32_t seed, const glm::vec3& eye, float seconds,
               std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    // Off it: sliding on their back, their hips there; still: they've come to rest, and sit up.
    void thrown(const People& people, const glm::vec3& hips, const glm::vec3& going, float still, Dress dress, bool helmet, uint32_t seed, const glm::vec3& eye,
                float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;

private:
    struct Part {
        redline::MeshData data;
        std::unique_ptr<redline::Mesh> near, far;
    };
    void hat(const Stage& s) const;
    Part m_body[3], m_fork[3], m_front, m_rear, m_tail, m_lamp;
    std::unique_ptr<redline::Mesh> m_helmet;
};

} // namespace deck::tokyo
