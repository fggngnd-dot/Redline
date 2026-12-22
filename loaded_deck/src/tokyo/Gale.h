#pragma once
// The typhoon let loose on the streets: it leans on you and on everybody else, takes their
// umbrellas, rocks the traffic, swings the lanterns, bowls bins and bicycles over, and fills
// the air with paper, leaves, roof tiles and tin. The sums are in Aero.h; the signs in Tear.h.
#include "../Kit.h"
#include "../Sound.h"
#include "Aero.h"
#include "Cloth.h"
#include "Cast.h"
#include "Crowd.h"
#include "Furniture.h"
#include "Garage.h"

#include <redline/physics/PhysicsWorld.h>

#include <map>

namespace deck::tokyo {

class Gale {
public:
    Gale(const City& city, redline::physics::PhysicsWorld& physics, const Kit& streetKit);
    ~Gale();
    void upload(); // once the renderer exists; after StreetLife::registerTextures and the texture build
    void again();  // a new night

    // Each step, before the crowd and the traffic. outside: false aboard and indoors, where nothing blows.
    void update(float dt, const glm::vec3& feet, const glm::vec3& eye, float hour, float seconds, bool outside, StreetThings& things);
    const WindField& wind() const { return m_wind; }

    glm::vec3 walk(float dt, const glm::vec3& feet, const glm::vec3& go); // you, on foot: where you get to go
    void sway(glm::vec3& eye, glm::vec3& up) const;                       // and how steady you stand
    void push(JPH::BodyID vehicle, Model m);                              // your car, before the physics step
    Crowd::Blown carry(Person& p, float dt);                              // for Crowd::wind
    // For Traffic: roll (radians) and drift (metres to its left).
    glm::vec2 rock(uint32_t id, Model m, const glm::vec3& at, const glm::mat3& turn, float speed);
    glm::mat3 swing(const City::Set& lantern); // for StreetThings::swing

    void carry(Actor& a, float dt); // the street's own characters: their umbrellas, for StreetLife::wind

    // For anything else that hangs cloth outdoors, such as the sheeting on a building site: ask each
    // frame you draw it, with an id of your own. Cloth.h says what the numbers mean. The plain wind
    // at a place is wind().at(p), metres a second, and what a loose board feels is aero::plate.
    const Cloth& sheet(uint32_t id, const glm::vec3& middle, const glm::vec3& faces, float weight = 1.0f, float give = 0.16f);

    // Something heavy out of the air met you since the last ask: how hard, in newton seconds, and
    // which way. A roof tile is 20 to 40. Zero if you were lucky.
    glm::vec3 struck();

    enum class Bit : uint8_t { News, Crushed, Bill, Leaf, Brolly, Tile, TilePiece, Tin, Glass, Spark, Count };
    void toss(Bit kind, const glm::vec3& at, const glm::vec3& speed, int look = 0);
    // Heard once, when sound() is next asked. Only recordings (assets/sounds).
    void cue(const char* name, const glm::vec3& at, float gain, float near, float pitch = 1.0f);

    void draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const;
    void sound(Sound& s);
    std::string roll() const; // for the log

    double slowest() const { return m_slowest; }

private:
    double m_slowest = 0.0;
    glm::vec2 m_hands{0.0f}; // the side push and twist your driving already allows for
    struct Flying {
        Bit kind = Bit::News;
        aero::Flyer f;
        float age = 0.0f, ground = 0.0f, hold = 10.0f, still = 0.0f;
        bool down = false;
        uint8_t look = 0;
        glm::vec3 wall{0.0f}; // pinned against one: its normal
    };
    struct Thing { // knocked off its feet: a real body now
        JPH::BodyID body;
        std::string name;
        glm::vec3 middle{0.0f}, half{0.2f}; // of the model, from its own origin
        float mass = 3.0f;
        glm::vec3 was{0.0f};
        float quiet = 0.0f;
    };
    struct Held { // one walker
        aero::Footing feet;
        aero::Umbrella umbrella;
        bool furled = false;
        float seen = 0.0f, broken = 0.0f;
    };
    struct Sheet { Cloth cloth; float seen = -1.0f; };
    void hold(Held& h, uint32_t seed, int kind, const glm::vec3& at, const glm::vec3& hand, const glm::vec3& moving, float dt, bool& umbrella, glm::vec3& shaft, uint8_t& brolly);
    std::map<uint32_t, Sheet> m_sheets;
    glm::vec3 m_struck{0.0f};
    struct Rocking { float roll = 0.0f, rate = 0.0f, drift = 0.0f, seen = -1.0f; };
    struct Swinging { glm::vec2 a{0.0f}, v{0.0f}; float seen = -1.0f; };

    void litter(float dt);
    void fly(Flying& b, float dt);
    void knock(StreetThings& things);
    const std::pair<glm::vec3, glm::vec3>& bounds(const std::string& name); // middle and half size

    const City& m_city;
    redline::physics::PhysicsWorld& m_physics;
    const Kit& m_kit;
    WindField m_wind;
    Rng m_rng{1964};
    std::vector<Flying> m_bits;
    std::vector<Thing> m_things;
    std::map<uint32_t, Held> m_held;
    std::map<uint32_t, Rocking> m_rock;
    std::map<const City::Set*, Swinging> m_swing;
    std::map<std::string, std::pair<glm::vec3, glm::vec3>> m_bounds;
    std::vector<std::unique_ptr<redline::Mesh>> m_mesh[size_t(Bit::Count)];
    struct Cue { const char* name; glm::vec3 at; float gain, near, pitch; };
    std::vector<Cue> m_cues;
    aero::Footing m_you;
    glm::vec3 m_feet{0.0f}, m_eye{0.0f};
    float m_seconds = 0.0f, m_dt = 0.0f, m_knock = 0.0f, m_tile = 0.0f;
    bool m_outside = false, m_filled = false;
    int m_lost = 0, m_turned = 0, m_knocked = 0;
};

} // namespace deck::tokyo
