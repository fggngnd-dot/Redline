#pragma once
// A race: a course with a racing line down it, and drivers in simulated cars
// who brake for its corners, look for gaps and sometimes get it wrong. Who wins
// is whatever the driving makes of it; nobody is helped along or held back.
//
// Nothing here draws or knows about money (Races.h does): the checks run
// hundreds of these to find what each driver's chances are.
#include "Expressway.h"
#include "Garage.h"
#include "Motorbike.h"
#include "Network.h"

namespace deck::tokyo {

struct Course {
    std::string id;
    Way mid;                        // the whole race end to end; laps are laid out one after another
    std::vector<float> left, right; // metres of room either side of it for the sides of a car
    std::vector<float> line, bend;  // the racing line: metres right of the middle; and how tight it is there (1/m)
    float start = 0.0f, finish = 0.0f, lap = 0.0f; // metres along; lap: 0 = there is only one
    float ground = 0.0f;
    bool bikes = false; // what is raced on it
    size_t index(float s) const;
    float room(float s, float side) const; // side -1 left, 1 right
    glm::vec2 at(float s, float off, glm::vec2* dir = nullptr) const;
    float distance() const { return finish - start; }
    // Metres along for something near s0, looking only thereabouts.
    float locate(glm::vec2 p, float s0, float* off, float behind = 25.0f, float ahead = 60.0f) const;
    float find(glm::vec2 p, float* off) const; // anywhere
    void prepare(); // works out line and bend, once mid, left and right are there
    // Where the nth car waits: two and two, the first pair nearest the line.
    glm::vec3 grid(int place, float* yaw) const;
};
// Up on the closed expressway: north to the end, round the last of the barrier, and home.
Course shibaCourse(const Expressway& road);
// Laps of Ginza: down Harumi Street, along Showa Street, back up the main street.
Course ginzaCourse(const City& city, const Network& net, int laps);

struct Racer {
    const char* name;
    const char* who;    // what the bookmaker says of them
    bool rides;         // the twins at Shiba; the rest drive, in Ginza
    Model model;        // (drivers)
    int scheme;
    float power, grip;  // over the car as it left the factory
    float skill;        // how much of the grip they dare to use
    float wild;         // how far a night, and a corner, can go either way
    int dress;          // Dress, for the drawing
    float chance;       // of winning, all five starting: measured (tests/RaceChecks.cpp)
};
const std::vector<Racer>& racers();

class Race {
public:
    struct Other { glm::vec2 at, velocity{0.0f}; float radius = 1.0f; }; // traffic, people
    struct Runner {
        int racer = -1; // -1: you
        std::unique_ptr<redline::physics::Vehicle> car;
        std::unique_ptr<Motorbike> bike;
        const redline::physics::VehicleState& state() const { return car ? car->state() : bike->state(); }
        glm::vec3 at{0.0f}, velocity{0.0f};
        glm::quat turn{1, 0, 0, 0};
        float s = 0.0f, off = 0.0f, speed = 0.0f; // along the course
        float steer = 0.0f, spin = 0.0f, lean = 0.0f;
        float length = 4.0f, width = 1.6f;
        float time = -1.0f;  // when they finished, -1 not yet
        int place = 0;       // 1 = in front
        bool out = false, braking = false;
        int falls = 0;
        // The driver.
        float dare = 1.0f, want = 0.0f, stuck = 0.0f, backing = 0.0f, slip = 0.0f, asleep = 0.0f;
        std::vector<float> limit; // m/s all along the course
    };
    enum class Phase : uint8_t { Grid, Running, Over };

    // Places 0.. on the grid go to `field`; yours, if you're in it, is the last.
    Race(redline::physics::PhysicsWorld& physics, const Garage& garage, const Course& course, const std::vector<int>& field, bool you, uint64_t seed, float wet);
    ~Race();
    Race(const Race&) = delete;
    Race& operator=(const Race&) = delete;

    void go(); // the lantern drops
    // Round the physics step. `you`: where your car is, when you're in the race.
    void drive(float dt, float wet, const std::vector<Other>& others);
    void settle(float dt, const redline::physics::VehicleState* you);
    void giveUp(); // you, out of it

    Phase phase() const { return m_phase; }
    float clock() const { return m_clock; }
    const Course& course() const { return m_course; }
    const std::vector<Runner>& runners() const { return m_runners; }
    const Runner* you() const { return m_you ? &m_runners.back() : nullptr; }
    int winner() const { return m_winner; } // index into runners, -1 = nobody yet
    bool wrongWay() const { return m_wrong > 1.2f; }

private:
    void think(size_t i, float dt, float wet, const std::vector<Other>& others);
    void rank();
    redline::physics::PhysicsWorld& m_physics;
    const Course& m_course;
    std::vector<Runner> m_runners;
    Rng m_rng;
    Phase m_phase = Phase::Grid;
    bool m_you = false;
    float m_clock = 0.0f, m_grid = 0.0f, m_wrong = 0.0f;
    int m_winner = -1;
};

} // namespace deck::tokyo
