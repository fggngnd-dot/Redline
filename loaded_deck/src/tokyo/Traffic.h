#pragma once
// Tokyo's traffic round the player: cars, lorries, buses, scooters and trams
// that keep left, follow each other, wait at the signals and give way. And the
// parked ones, which are there to be taken.
#include "../People.h"
#include "Garage.h"
#include "Network.h"

#include <redline/physics/PhysicsWorld.h>

#include <functional>

namespace deck::tokyo {

struct Parked {
    Model model = Model::Sedan;
    int scheme = 0;
    glm::vec3 at{0.0f};
    glm::quat turn{1, 0, 0, 0};
    bool yours = false;
};

class Traffic {
public:
    Traffic(const City& city, const Network& net, redline::physics::PhysicsWorld& physics, uint64_t seed);
    ~Traffic();

    // walkers: things in the road to stop for (you, your car): where, how fast, how big round.
    struct Obstacle { glm::vec2 at, velocity{0.0f}; float radius = 0.5f; glm::vec2 nose{0.0f}; }; // nose: which way it points, if it is a car
    void update(float dt, const glm::vec3& eye, float hour, float seconds, const std::vector<Obstacle>& obstacles);
    void draw(const Garage& garage, const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;

    // The parked vehicle within reach, -1 if none.
    int parkedNear(const glm::vec3& p, float reach) const;
    const Parked& parked(int i) const { return m_parked[size_t(i)]; }
    Parked take(int i);
    void leave(const Parked& p);
    // Parks the van you came in at the kerb nearest a place.
    glm::vec3 yourVan(const glm::vec3& near);
    const Parked* van() const; // where you left it; null while you drive it

    size_t moving() const { return m_cars.size(); }
    // The wind on each: how far it has rolled (radians) and drifted (metres to its left). Gale.h.
    std::function<glm::vec2(uint32_t id, Model, const glm::vec3& at, const glm::mat3& turn, float speed)> wind;
    // Who has stood still longer than that, and why; for the log.
    std::string stuck(float seconds, const glm::vec3& near = glm::vec3(0.0f), float within = 1e9f) const;
    // For sound: what is passing and how hard it's working.
    struct Passing { Model model; glm::vec3 at, velocity; float speed, throttle; uint32_t id; };
    std::vector<Passing> passing(const glm::vec3& ear, float within) const;

private:
    struct Car {
        Model model = Model::Taxi;
        int scheme = 0;
        int before = -1, arc = 0, after = -1;
        float s = 0.0f, speed = 0.0f, want = 1.0f; // want: how fast this driver likes to go
        float push = 0.0f;                         // acceleration now
        float aside = 0.0f;                        // metres it has pulled in to the left for you
        float waited = 0.0f, steer = 0.0f, spin = 0.0f, halt = 0.0f;
        glm::vec3 at{0.0f};
        glm::mat3 turn{1.0f};
        glm::vec2 dir{0.0f, 1.0f};
        uint32_t id = 0;
        Dress driver = Dress::Salaryman;
        const char* why = ""; // what it has stopped for
        glm::vec2 whom{0.0f};
        JPH::BodyID body;
        float length = 4.0f, width = 1.6f;
        bool tram() const { return model == Model::Tram; }
    };
    int follow(const Car& c, Rng& rng) const; // an arc to take after this one
    float side(const Car& c, int arc) const;  // metres right of the middle it runs at
    glm::vec2 path(const Car& c, float d) const; // where it is d metres on from s
    void place(Car& c) const;
    void populate(const glm::vec3& eye, float hour, bool first);
    void solid(float dt, const glm::vec3& eye);

    const City& m_city;
    const Network& m_net;
    redline::physics::PhysicsWorld& m_physics;
    Rng m_rng;
    std::vector<Car> m_cars;
    std::vector<Parked> m_parked;
    std::vector<JPH::BodyID> m_parkedBody; // where it is near enough to bump into
    uint32_t m_next = 1;
    bool m_started = false;
    float m_room = 0.0f; // metres of lane about you wide enough to share, counted at m_counted
    glm::vec2 m_counted{1e9f};
};

} // namespace deck::tokyo
