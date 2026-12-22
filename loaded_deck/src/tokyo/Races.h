#pragma once
// The night's two races as you meet them: the gathering, the man with the
// slate, the lantern, the race itself, and the money. Bet on one, or be in it:
// on a borrowed twin up on the unopened expressway, or in whatever you are
// driving, three times round Ginza once the trams have stopped.
// docs/RACES.md has the rules and the numbers.
#include "../Timetable.h"
#include "Race.h"
#include "Traffic.h"
#include "Twins.h"
#include "Wheel.h"
#include "../ship/Stage.h"

#include <string>

namespace deck {
struct Night;
class Hud;
class Sound;
}

namespace deck::tokyo {

class Races {
public:
    Races(const City& city, const Network& net, const Expressway& road, const Garage& garage, const Twins& twins, redline::physics::PhysicsWorld& physics);
    ~Races();
    void upload(); // drums, slate, lantern
    void begin(uint64_t seed); // a new night

    // Riding, watching or at the slate: you aren't walking or driving, and eye() is where you look from.
    bool away() const { return m_mode != Mode::None; }
    Eye eye(const redline::Window& w, float dt);
    glm::vec3 feet() const; // where you are meanwhile
    // Before the physics step, and after it. wheel: what you drive, if you do.
    void drive(float dt, const redline::Window& w, const glm::vec3& feet, const Wheel* wheel, float hour, float wet, Tonight& tonight, Night& night, const Traffic& traffic);
    void settle(float dt, const Wheel* wheel, Tonight& tonight, Night& night);
    // Once, when you are back on your own feet: where, and which way you look (walker's yaw).
    bool ashore(glm::vec3& at, float& yaw);

    // Something to do here: "" = nothing. On foot it hangs on E, at the wheel on F.
    std::string offer(const glm::vec3& feet, const Wheel* wheel) const;
    void use(const glm::vec3& feet, const Wheel* wheel, Night& night);

    // For the traffic, and for the streets that have to be solid under them.
    void inTheRoad(std::vector<Traffic::Obstacle>& out) const;
    void solidAround(std::vector<glm::vec3>& out) const;
    float dark() const { return std::min(1.0f, m_dark); }

    void draw(const People& people, const glm::vec3& eye, float seconds, float nightLights, float rain, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    void hud(Hud& hud, const Night& night) const;
    void sound(Sound& s, const glm::vec3& ear);

    struct Mark { std::string name; glm::vec2 at; };
    std::vector<Mark> marks() const;
    glm::vec3 slate(int which) const { return m_meets[which].slate; } // 0 the bikes, 1 the cars
    glm::vec3 stand(int which) const { return slate(which) + glm::vec3(std::sin(m_meets[which].slateYaw), 0.0f, std::cos(m_meets[which].slateYaw)) * 2.0f; } // to talk to him
    std::string roll() const; // one line for the log

    static constexpr int kMostPaid = 2500; // he can't cover more than this on one bet
    static constexpr int stake(int step) { constexpr int s[] = {5, 10, 20, 50, 100, 200, 500, 1000}; return s[step]; }
    static constexpr int kSteps = 8;
    // What he offers on one of them, to one: his share is taken out, and it is rounded down as he would.
    static float odds(const Racer& r);

private:
    enum class Mode : uint8_t { None, Slate, Ride, Watch };
    enum class Phase : uint8_t { Quiet, Gathered, Counting, Running, Done };
    static constexpr float kCount = 5.0f; // seconds the lantern hangs
    struct Bet { int racer = -1, stake = 0; float odds = 0.0f; };
    struct Watcher { Person who; float cheer = 0.0f; bool warm = false; };
    struct Meet {
        const char* event;
        const char* title;
        int entry, prize;     // dollars to be in it, and for winning it
        Course course;
        std::vector<int> field;
        Phase stage = Phase::Quiet;
        std::unique_ptr<Race> race;
        std::unique_ptr<Motorbike> yours; // the borrowed twin
        bool youIn = false, paid = false;
        std::vector<Bet> bets;
        std::vector<Watcher> crowd;
        std::vector<glm::vec3> fires;
        glm::vec3 slate{0.0f}, starter{0.0f};
        float slateYaw = 0.0f, starterYaw = 0.0f, count = 0.0f, over = 0.0f, shout = 0.0f;
        Twins::Pose left; // the twin, where you got off it
        bool stands = false;
    };
    static std::string timeText(float t);
    static std::string toOne(float odds);
    static int favourite(const Meet& m);
    void clock(Meet& m, const glm::vec3& feet, float dt, float hour, Tonight& tonight, Night& night);
    void watch(bool roadside);
    void stepBack(); // to where you stood
    void drawGathering(const Meet& m, const People& people, const glm::vec3& eye, float seconds, float rain, const deck::Stage& s) const;
    void assemble(Meet& m, bool you); // the machines, on the grid
    void disperse(Meet& m);
    void ready(Meet& m, bool you, Night& night, Tonight* tonight, float hour);
    void finish(Meet& m, Tonight& tonight, Night& night);
    void unseen(Meet& m, Tonight& tonight, Night& night); // run with nobody of yours there
    void payOut(Meet& m, int winner, Night& night, bool there);
    void slateKeys(const redline::Window& w, float hour, Tonight& tonight, Night& night);
    void rideKeys(Meet& m, float dt, const redline::Window& w, float wet, Night& night);
    void getOff(Meet& m);
    int nearestMeet(const glm::vec3& feet, float reach) const;
    const char* nameOf(const Meet& m, int runner) const;

    const City& m_city;
    const Expressway& m_road;
    const Garage& m_garage;
    const Twins& m_twins;
    redline::physics::PhysicsWorld& m_physics;
    Meet m_meets[2];
    Mode m_mode = Mode::None;
    int m_at = 0; // the meet you are at
    Rng m_rng;
    // The slate.
    int m_pick = 0, m_step = 2;
    glm::vec3 m_from{0.0f}; // where you stood
    std::string m_said;     // what he says to that
    // Riding and watching.
    int m_whom = 0;
    float m_behind = 0.0f, m_orbit = 0.0f, m_tilt = 0.0f, m_idle = 9.0f, m_dark = 0.0f, m_roll = 0.0f;
    bool m_other = false; // C, the other camera: over the bars, or beside the road
    float m_post = -1.0f; // metres along where the roadside one stands
    glm::vec3 m_side{0.0f};
    bool m_off = false; // you've just got off
    glm::vec3 m_offAt{0.0f};
    float m_offYaw = 0.0f;
    struct Noise { std::string name; glm::vec3 at; float gain, near, pitch; };
    std::vector<Noise> m_noises;
    std::unique_ptr<redline::Mesh> m_drum, m_coals, m_flame, m_slate, m_table, m_lantern, m_glass, m_clear; // the starter's glass is red, the bookmaker's clear
};

} // namespace deck::tokyo
