#pragma once
// Two of the building sites Tokyo worked through the night before the Games:
//   * Shiba: a steel frame going up, hot rivets thrown across it to be caught in
//     a bucket, and a gang driving piles who will take a bet on how many blows.
//   * Gaslight Street: the road gang's yard, with spoil to be driven to Harumi.
// When the gale stops the work the men go, and the frame is yours to climb.
// docs/RACES.md has the rules and the numbers.
#include "../Timetable.h"
#include "../ship/Stage.h"
#include "Sites.h"
#include "Traffic.h"
#include "Wheel.h"

#include <string>

namespace deck {
struct Night;
struct Weather;
class Hud;
class Sound;
}

namespace deck::tokyo {

class Works {
public:
    static void clear(City& city); // pulls down what stood on the two plots. Before any CityView.
    Works(const City& city, redline::physics::PhysicsWorld& physics);
    static void registerTextures(redline::TextureLibrary& lib);
    void upload();
    void begin(uint64_t seed, Traffic& traffic); // a new night; a lorry in the yard

    bool away() const { return m_mode != Mode::None; } // at the bucket or the book
    Eye eye(const redline::Window& w, float dt);
    glm::vec3 feet() const { return m_from; }
    // Before the physics step. wheel: what you drive, if you do.
    void update(float dt, const redline::Window& w, const glm::vec3& feet, const Wheel* wheel, float hour, float seconds, const Weather& weather, const Tonight& tonight, Night& night);
    glm::vec3 shove(const glm::vec3& feet) const; // the wind on you, up on the steel, m/s

    // Something to do here: "" = nothing. On foot it hangs on E, at the wheel on F.
    std::string offer(const glm::vec3& feet, const Wheel* wheel) const;
    void use(const glm::vec3& feet, const Wheel* wheel, Night& night);

    void draw(const People& people, const Wheel* wheel, const glm::vec3& eye, float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
              std::vector<glm::vec4>& bones) const;
    void hud(Hud& hud, const Night& night) const;
    void sound(Sound& s, const glm::vec3& ear);

    struct Mark { std::string name; glm::vec2 at; };
    std::vector<Mark> marks() const;
    // For the pictures and the checks: 0 the gate, 1 the rivet catcher's place, 2 the pile book, 3 the top of the frame, 4 the yard.
    glm::vec3 spot(int which, float* yaw) const;
    std::string roll() const; // one line for the log

    static constexpr int kShift = 20;     // rivets in one
    static constexpr int kPerRivet = 2, kFive = 5, kDrops = 4;
    static constexpr int kPiles = 7;      // in the row
    static constexpr int kMostStake = 200;
    static constexpr int stake(int step) { constexpr int s[] = {5, 10, 20, 50, 100, 200}; return s[step]; }

private:
    enum class Mode : uint8_t { None, Rivets, Book };
    enum class Drive : uint8_t { Lift, Open, Driving, Home, Shift, Finished };
    glm::vec3 shiba(const glm::vec3& p) const { return m_turn * p + m_at; }
    glm::vec3 yard(const glm::vec3& p) const { return m_yardTurn * p + m_yard; }
    glm::vec3 local(const glm::vec3& p) const { return glm::transpose(m_turn) * (p - m_at); }
    float pileX() const;
    void pileDriving(float dt, Night& night, float near);
    void rivets(float dt, const redline::Window& w, const Weather& weather, Night& night);
    void haul(float dt, const Wheel* wheel, float wet, Night& night);
    void stepBack();
    void noise(const std::string& name, const glm::vec3& at, float gain, float near, float pitch = 1.0f) { m_noises.push_back({name, at, gain, near, pitch}); }
    void makeFrame();
    void makeRig();
    void makeSmall();
    void makeYard();
    void drawShiba(const People& people, const Stage& s, const glm::vec3& eye, float seconds) const;
    void drawYard(const People& people, const Stage& s, const glm::vec3& eye, float seconds) const;

    const City& m_city;
    redline::physics::PhysicsWorld& m_physics;
    glm::mat3 m_turn{1.0f}, m_yardTurn{1.0f};
    glm::vec3 m_at{0.0f}, m_yard{0.0f}, m_tip{0.0f};
    JPH::BodyID m_rig;
    Rng m_rng;
    Mode m_mode = Mode::None;
    bool m_on[2] = {false, false}; // is there work: Shiba, the yard
    float m_wind = 0.0f, m_gust = 0.0f, m_wet = 0.0f;
    glm::vec2 m_toward{0.0f, 1.0f};
    glm::vec3 m_from{0.0f};
    float m_orbit = 0.0f, m_tilt = 0.0f, m_flash = 0.0f, m_arc = 0.0f;
    std::string m_said;

    // The piles.
    PileBook m_book;
    Ground m_ground;
    Pile m_pile{Ground{}};
    Drive m_drive = Drive::Lift;
    float m_t = 0.0f, m_stroke = 0.0f; // into the phase; into the blow
    int m_row = 0;
    std::vector<int> m_counts;
    int m_pick = 0, m_step = 1, m_bet = 0, m_line = -1;

    // The rivets.
    struct Hot { Rivet r; bool past = false; };
    std::vector<Hot> m_hot;
    glm::vec2 m_bucket{0.0f, 1.3f}; // across, up; in the catcher's plane
    float m_next = 0.0f, m_swing = 0.0f, m_ring = 9.0f, m_gun = -1.0f, m_glowing = 0.0f;
    int m_thrown = 0, m_caught = 0, m_run = 0, m_dropped = 0, m_shifts = 0, m_earned = 0, m_joint = 0;
    bool m_tin = false, m_empty = false; // the pay tin's been had

    // The haulage.
    Load m_load;
    bool m_hauling = false, m_loading = false, m_toTip = false;
    int m_fare = 0, m_loads = 0;
    glm::vec3 m_was{0.0f};
    float m_side = 0.0f, m_along = 0.0f, m_up = 0.0f, m_loose = 0.0f;
    struct Clod { glm::vec3 at, v; float yaw, size; };
    std::vector<Clod> m_clods;
    size_t m_clod = 0;

    struct Noise { std::string name; glm::vec3 at; float gain, near, pitch; };
    std::vector<Noise> m_noises;
    std::unique_ptr<redline::Mesh> m_steel, m_detail, m_lamps, m_rigMesh, m_hammer, m_ram, m_pileMesh, m_forge, m_embers, m_bucketMesh, m_rivetMesh[4], m_board, m_tinMesh, m_yardMesh, m_yardLamps, m_heap, m_clodMesh;
};

} // namespace deck::tokyo
