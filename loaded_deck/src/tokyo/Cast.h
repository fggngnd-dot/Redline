#pragma once
// The street's characters: who they are, how they stand and move, and what's
// in their hands. Hands are put where the thing is (Cast.cpp, reach), so a
// guitar neck lies in a palm and a pedal under a foot. Straps, a headscarf and
// a towel are wrapped round the finished body, so they lie on it.
//
// Where they go and what they say is StreetLife's business.
#include "../ship/Stage.h"

#include "Animation.h"
#include "HumanBody.h"

#include <redline/Skinning.h>
#include <redline/Textures.h>
#include <redline/anim/Skeleton.h>

#include <memory>
#include <vector>

namespace deck::tokyo {

enum class Role : uint8_t {
    Guitarist, FlowerSeller, WatchClappers, WatchLantern, NoodleRider, TouristMan, TouristLady,
    DrunkOne, DrunkTwo, IvyNavy, IvyKhaki, IvyOlive, IvyGirl, IvyScarf, Policeman, Count
};
enum class Act : uint8_t {
    Idle,    // stands or walks, by its speed, with whatever it carries
    Perform, // plays, claps, sings: its own thing
    Talk, Listen,
    Offer,   // holds something out (flowers, a hand for the coin)
    Look,    // reads the map; looks round corners
    Point,
    Bow,
    Cower,   // caught in the open by the storm, or the police
    Count
};

struct Actor {
    Role role = Role::Guitarist;
    Act act = Act::Idle;
    glm::vec3 at{0.0f};
    float yaw = 0.0f; // faces (sin, cos)
    float speed = 0.0f, phase = 0.0f;
    float lookYaw = 0.0f, lookPitch = 0.0f; // the head, against the body
    float soaked = 0.0f;  // 0..1: hunched against the rain
    bool umbrella = false;
    glm::vec3 shaft{0.0f}; // which way the wind has it pointing; zero, straight up
    uint8_t brolly = 0;    // 0 whole, 1 inside out, 2 broken (Brolly.h)
    float strike = 9.0f;  // the clappers: seconds since the last blow
    float lean = 0.0f;    // the bicycle, into a turn; + = left
    float steer = 0.0f;
    bool empty = false;   // what he carried is gone: the rider's trays, the drunk's sushi
    uint32_t seed = 0;
    // One moment on, metres covered at that many metres a second.
    void step(float dt, float metres, float mps);
    // Eases into the act.
    float blend = 1.0f;
    Act last = Act::Idle;
    void become(Act a);
};

inline bool lady(Role r) { return r == Role::FlowerSeller || r == Role::TouristLady || r == Role::IvyGirl || r == Role::IvyScarf; }
inline int umbrellaKind(const Actor& a) // as props::umbrella counts them
{
    return a.role == Role::WatchLantern || a.role == Role::FlowerSeller ? 0 : lady(a.role) ? 3 : a.seed % 4 == 0 ? 1 : 2;
}

// When the clappers meet, seconds after strike is set to 0: spaced as the real fire watch does it.
inline constexpr float kStrikes[2] = {0.26f, 1.16f};

class Cast {
public:
    static void registerTextures(redline::TextureLibrary& lib); // before TextureLibrary::build
    bool load();                                                // on all cores
    void upload();
    void draw(const Stage& s, const Actor& a, const glm::vec3& eye, float seconds, float night, float close = 9.0f) const;
    void dish(const Stage& s, const glm::vec3& at) const; // the cat's
    void spill(const Stage& s, const glm::vec3& at, float yaw) const; // the noodles, all over the road
    // The furthest any hand was from what it should hold, metres, since the last ask (a check for the pictures).
    float worstMiss() const;

private:
    struct Body {
        std::unique_ptr<redline::physics::HumanoidRig> rig;
        redline::SkinnedMeshData full, light;
        std::unique_ptr<redline::Mesh> fullMesh, lightMesh;
        // Wrapped round this body: each rides one bone (positions in that bone's space).
        struct Worn { int bone; redline::MeshData data; std::unique_ptr<redline::Mesh> mesh; };
        std::vector<Worn> worn;
        float front = 0.13f; // how far the belly comes forward of the chest's joint, resting
    };
    void dress(Role r, Body& b);
    std::vector<Body> m_bodies;
    enum Prop { Guitar, Basket, Flowers, Clapper, Lantern, Paper, Pole, Trays, Fallen, Frame, Fork, Wheel, Cranks, Pedal, BagA, BagB, Sushi, Camera, Map, UmbrellaA, UmbrellaB, UmbrellaC, UmbrellaD, TurnedA, TurnedB, TurnedC, TurnedD, BrokenA, BrokenB, BrokenC, BrokenD, Dish, kProps };
    std::array<std::unique_ptr<redline::Mesh>, kProps> m_props;
    mutable std::vector<glm::mat4> m_bones;
    mutable float m_miss = 0.0f;
};

} // namespace deck::tokyo
