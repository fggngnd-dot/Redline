#pragma once
// A planet's animals: each kind is a body put together from the planet's
// seed (walkers, hoppers, flyers), moved by bones worked out as it walks.
// They graze, wander in herds, run from noise, or hunt you.
#include "Flora.h"

namespace farwake {

enum class Body { Walker, Biped, Hopper, Crawler, Flyer };
enum class Temper { Shy, Calm, Fierce };

struct Beast { // a kind of animal
    std::string name, about, voice; // voice: a recording's name in assets/sounds
    float voicePitch = 1.0f;
    uint64_t seed = 0;
    Body body = Body::Walker;
    Temper temper = Temper::Calm;
    float size = 1.0f;   // hip height, metres
    float speed = 2.0f;  // walking, m/s
    float health = 60.0f, bite = 0.0f;
    int herd = 3;
    // Its shape, in hip heights
    float length = 1.4f, girth = 0.42f, neck = 0.7f, neckUp = 0.7f, head = 0.3f, tail = 0.8f, thick = 0.09f, wing = 0.0f;
    int legs = 4;        // counted both sides
    std::shared_ptr<redline::Mesh> mesh;
    std::vector<glm::vec3> joints; // bind place of each bone
};

struct Animal {
    uint64_t id = 0;
    int kind = 0;
    glm::dvec3 at{0.0}; // from the planet's centre, on the ground
    glm::dvec3 ahead{0, 0, 1};
    glm::dvec3 goal{0.0};
    float pace = 0.0f;   // m/s now
    float stride = 0.0f; // where it is in its walk
    float health = 1.0f, think = 0.0f, alarm = 0.0f, attack = 0.0f, call = 5.0f, scale = 1.0f, high = 0.0f;
    float dead = -1.0f;  // seconds since it died
    glm::dvec3 up{0, 1, 0};
};

struct FaunaEvents {
    std::vector<std::pair<int, glm::dvec3>> calls; // kind, where (system metres)
    float bitten = 0.0f;
    std::vector<int> killed; // kinds
};

class Fauna {
public:
    Fauna(const Globe& globe, const Universe& u);
    const std::vector<Beast>& kinds() const { return m_kinds; }
    std::vector<Animal>& animals() { return m_animals; }
    // night: 0..1. Loud noises: scare(). prey: where the player stands (system metres).
    FaunaEvents update(float dt, const glm::dvec3& prey, bool onFoot, float night);
    void scare(const glm::dvec3& at, float radius);
    void hurt(size_t animal, float damage, const glm::dvec3& from);
    void rockfall(const glm::dvec3& at, float radius, float damage); // a cave coming down, a blast
    void draw(const glm::dvec3& eye, const Frame& f, std::vector<redline::MeshInstance>& out, std::vector<glm::vec4>& bones) const;
    // The animal a ray meets first (system metres), -1 none.
    int hit(const glm::dvec3& from, const glm::dvec3& dir, double reach, double* distance = nullptr) const;

private:
    void populate(const glm::dvec3& around);
    const Globe& m_globe;
    std::vector<Beast> m_kinds;
    std::vector<Animal> m_animals;
    std::unordered_set<uint64_t> m_herds; // herds already met (they don't come back at once)
    glm::dvec3 m_last{1e18};
    Rng m_rng{1};
    float m_hostility = 1.0f;
};

} // namespace farwake
