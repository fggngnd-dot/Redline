#pragma once
// Stages the night's timetable (docs/TIMETABLE.md) in the streets: the people
// each event brings, and the districts that lose their power in the storm. The
// guitarist, the Ivy kids and others with a part of their own are StreetLife's. Only what is near you is ever put together.
#include "../People.h"
#include "../Timetable.h"
#include "Network.h"

#include <redline/Renderer.h>
#include <redline/physics/PhysicsWorld.h>

#include <map>
#include <memory>
#include <string>
#include <utility>

namespace deck::tokyo {

class Happenings {
public:
    Happenings(const City& city, const Network& net, const redline::physics::PhysicsWorld& physics) : m_city(city), m_net(net), m_physics(physics) {}
    bool load(const std::string& file);
    void begin(uint64_t seed, float hour); // a new night
    Tonight& tonight() { return *m_tonight; } // the night's plan, kept up to the hour by update()
    float lastBoat() const;                // when the last launch sails; 0 = none does

    void update(float dt, const glm::vec3& eye, float hour, float seconds, float rain);
    void draw(const People& people, const glm::vec3& eye, const glm::vec3& ahead, float seconds, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    // Something worth telling you, once each; "" = nothing.
    std::string news() { return std::exchange(m_news, {}); }
    const std::vector<glm::vec2>& inTheRoad() const { return m_inRoad; }
    size_t people() const;

    // The grid: 1 normal .. 0 dark. Signs, windows and street lamps hang on it.
    float power(const glm::vec3& at) const;
    float sign(const glm::vec3& at) const; // neon: they go one by one
    std::vector<redline::BlackoutArea> dark() const;
    // For pictures: where to stand to look at an event, and when. False if it isn't on tonight.
    bool view(const std::string& id, glm::vec3& at, float& yaw, float& hour);

    struct Mark {
        std::string name;
        glm::vec2 at;
    };
    std::vector<Mark> marks(float hour) const; // what is on that people talk about

private:
    enum class Mode : uint8_t { Stand, Ring, Cross, Spread };
    struct Look {
        Mode mode;
        std::vector<Dress> who;
        void (*act)(redline::physics::HumanoidPose&, float, float);
        const char* news;
        const char* label; // on the map while it is on
    };
    static const std::map<std::string, Look>& looks();
    struct Path {
        std::vector<glm::vec2> points;
        std::vector<float> along;
        float length() const { return along.empty() ? 0.0f : along.back(); }
        glm::vec2 at(float s, glm::vec2* dir = nullptr) const;
    };
    struct Actor {
        Person who;
        glm::vec2 home{0.0f}, from{0.0f};
        float face = 0.0f, pace = 1.3f, wait = 0.0f;
        bool out = false; // Cross: on the way back to where they came from
    };
    struct Scene {
        int entry = -1;
        const Look* look = nullptr;
        glm::vec2 at{0.0f};
        bool leaving = false;
        std::vector<Actor> actors;
    };
    bool covered(glm::vec2 p) const;
    bool paved(glm::vec2 p) const;
    bool open(glm::vec2 p) const;               // somewhere to stand or walk
    bool clear(glm::vec2 a, glm::vec2 b) const; // a straight way between
    static float roomFor(Mode m);
    glm::vec2 pavementNear(glm::vec2 p, float room = 0.0f) const; // with that much clear all round
    const Path& path(int event);
    glm::vec2 whereabouts(int entry, float hour);
    void stage(int entry, float hour, bool arriving);
    void walk(Actor& a, glm::vec2 to, float dt, float pace);

    const City& m_city;
    const Network& m_net;
    const redline::physics::PhysicsWorld& m_physics;
    Timetable m_table;
    std::unique_ptr<Tonight> m_tonight;
    std::map<int, Path> m_paths; // by event
    std::vector<Scene> m_scenes;
    std::vector<int> m_told; // entries you have had news of
    std::vector<glm::vec2> m_inRoad;
    std::string m_news;
    float m_level[4] = {0, 0, 0, 0}; // how dark the docks, Tsukiji, Shimbashi and Ginza are
};

} // namespace deck::tokyo
