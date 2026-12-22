#pragma once
// Neon that doesn't last the night. Every sign hangs by its own bolts (aero::fixingsFor), and
// about one in a hundred and fifty has rust enough in them to go. Near you it happens in front of
// you: it groans and works, the bolts let go one at a time, it swings by the last, shorts, and
// comes down as a real body in the same air as everything else. The ones that went while you were
// elsewhere are lying in the road when you get there.
#include "Gale.h"
#include "Hoardings.h"

#include <Jolt/Physics/Constraints/PointConstraint.h>

#include <atomic>
#include <future>
#include <memory>

namespace deck::tokyo {

class Tear {
public:
    Tear(const City& city, redline::physics::PhysicsWorld& physics, SignLights& signs, Gale& gale);
    ~Tear();
    Tear(const Tear&) = delete;
    Tear& operator=(const Tear&) = delete;
    void again(); // a new night: everything back up

    // Each step, after Gale::update and before the physics step.
    void update(float dt, const glm::vec3& feet, const glm::vec3& eye, float hour, float seconds);
    // The timetable's own: brings down the biggest sign by a place, or leaves it hanging by its cable.
    // justNow: false if it happened while nobody was looking. Asked again, it does nothing.
    void order(glm::vec2 at, bool cable, bool justNow);
    // For pictures and tests: the nearest sign of a shape goes now. Gives where it hung.
    glm::vec3 drop(const glm::vec3& near, SignShape shape);

    void draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const;
    void sound(Sound& s);
    // What lies in the road, for the traffic to stop for: where, how fast, how big round.
    struct InTheWay { glm::vec2 at, velocity; float radius; };
    const std::vector<InTheWay>& inTheWay() const { return m_inTheWay; }
    // One of them has met you, on your feet there: its weight times its speed, newton seconds, or zero.
    glm::vec3 struck(const glm::vec3& feet) const;
    // Something to say about the one that has just come down near you, once; "" if none.
    std::string news();
    std::string roll() const;

    // For the checks: how the one that hung at a place is getting on, and false to do without a graphics card.
    struct Look { glm::vec3 at{0.0f}, speed{0.0f}; float mass = 0.0f; bool down = false; };
    Look look(const glm::vec3& hung) const;
    bool pictures = true;

private:
    enum class State : uint8_t { Up, Hanging, Falling, Down };
    struct Wreck { // made on its own thread while the bolts are going
        std::atomic<bool> ready{false};
        redline::MeshData data;
        std::unique_ptr<redline::Mesh> mesh;
    };
    struct One {
        const Hung* hung = nullptr;
        aero::Fixings bolts;
        uint32_t seed = 0;
        float share = 0.0f, due = 99.0f; // how much of the wind it feels; the hour it would go
        State state = State::Up;
        bool seen = false, cable = false, ordered = false, smashed = false, told = false, swept = false;
        glm::mat4 now{1.0f};      // where its own origin is
        glm::vec3 middle{0.0f}, half{0.5f}; // of the box round it, from its origin
        float mass = 30.0f;
        float shake = 0.0f, rate = 0.0f, since = 0.0f, quiet = 0.0f, strain = 0.0f, lit = 1.0f, still = 0.0f;
        glm::vec3 was{0.0f}, pushed{0.0f};
        JPH::BodyID body;
        JPH::Ref<JPH::PointConstraint> joint;
        float jointHolds = 0.0f;
        std::shared_ptr<Wreck> wreck;
        bool wanted = false;
    };
    One make(const Hung& h, float hour) const;
    void live(One& o, float dt);
    void cutLoose(One& o, int last);
    void solid(One& o, bool awake);
    void unsolid(One& o);
    void letGo(One& o);
    void smash(One& o, float hard);
    void lay(One& o); // where it would have ended up, unseen
    void prepare(One& o) { o.wanted = true; }
    void wrecks(float dt);
    void show(One& o);
    glm::vec3 centre(const One& o) const { return glm::vec3(o.now * glm::vec4(o.middle, 1.0f)); }

    const City& m_city;
    redline::physics::PhysicsWorld& m_physics;
    SignLights& m_signs;
    Gale& m_gale;
    std::vector<One> m_all; // only the ones that could go
    std::future<void> m_making; // one wreck at a time, off to the side
    float m_sent = 0.0f;        // since the last one went to the graphics card
    double m_slowSend = 0.0;
    size_t m_most = 0;
    std::vector<InTheWay> m_inTheWay;
    Rng m_rng{25};
    glm::vec3 m_feet{0.0f}, m_eye{0.0f};
    float m_hour = 18.0f, m_seconds = 0.0f;
    bool m_ordered = false;
    std::string m_news;
    int m_down = 0;
};

} // namespace deck::tokyo
