#pragma once
// Walking about inside a road vehicle: the RVs and campers, the coaches, the double-decker (vvslov 12-25:
// "everything needs to work on everything"; any vehicle with an inside can be walked through).
//
// The same pattern as an aircraft's walkable cabin (aircraft/Aircraft.h insideCabin, aircraft/AircraftSim.cpp),
// copied for road vehicles until the aircraft move onto this (agreed with the aircraft thread):
//   * each walk-in vehicle near the walker gets a cabin: its light body and glass as one mesh shape, the doorway
//     (and any door inside it that opens) cut out, on Layers::PeopleOnly so only a walking character feels it;
//     a kinematic body set onto the vehicle after every physics step;
//   * a blocker in the doorway while the door is shut, and a ramp up to its threshold where that is too high a stride;
//   * inside its box (or stepping into its open doorway) the walker passes through the vehicle's own collision
//     shape (CharacterController::setIgnored), his rigid copy in a collision group clear of it;
//   * after the physics step he is carried by the vehicle's move and turn, parked or on the road.
// What a vehicle's inside offers (seats, the bed, what opens, where its door is) is a plan in
// assets/walk-in/<slug>.walk, worked out from its packs by tools/cars/walkin.py.

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {

struct Car;
class CarFences;
struct CarModelData;
struct PiecePart;
class Player;

// A model's inside (car frame, metres; +X the left, +Y up, +Z the nose).
struct WalkInPlan {
    glm::vec3 lo{0.0f}, hi{0.0f}; // the box you walk in (its floor a little below the lowest floor)
    bool low = false;             // too low to stand up in (a pop-top van shut): in and out of its seats only
    int door = -1;                // the way in: its Car::door slot (0 front left, 1 front right, 2 rear left, 3 rear right)
    float floor = 0.0f;           // its main floor's height (read: `floor`; else 0.75 m over the door's bottom)
    bool noWheel = false;         // its cab is apart from where you walk (a pickup's camper): no wheel from inside
    bool duck = false;            // its door is too low to walk through upright: F ducks him in or out through it
    bool camp = false;            // set up for camp on its `camp` job control (a folding camper): walked only set up
    bool opening = false;         // no door at all (an open-platform bus's back platform): `door` and its box are the opening
    float headroom = 0.0f;        // under his height inside (a double-decker's decks): he stoops (Player::setHeadroom); 0 = room
    float doorway = 0.0f;         // the top of a doorway lower than he is (a caravan's, its door piece the whole opening): he
                                  // stoops through it; 0 = room
    std::vector<float> decks;     // floors over the main one (a double-decker's top deck)
    std::vector<glm::vec3> stairs; // the way up to them, foot to top (the line up the middle of the treads)
    std::vector<glm::vec3> ladder; // the way up to its door from the ground, where that's a ladder up its side (a land
                                   // fortress's stern): foot (outside, at `outside`) to top (inside, by the door)
    std::vector<std::string> doorPieces;        // its piece, when that isn't already worked by the slot (a coach's door on the
                                  // boot's control, a pickup camper's back door): handed over to the slot
    glm::vec3 doorLo{0.0f}, doorHi{0.0f}; // the doorway (the shut door's own box)
    glm::vec3 outside{0.0f};      // where to stand outside the door (on the ground)
    // Up to the doorway's threshold from the ground outside, where that is more than a stride: a ramp felt only by
    // walkers, while the door is open (its foot and its top, along the middle, and its width).
    bool ramp = false;
    glm::vec3 rampLo{0.0f}, rampHi{0.0f};
    float rampWidth = 0.6f;
    glm::vec3 wheel{0.0f};        // where to stand to take the wheel (and where getting up from it leaves you)
    struct Spot {
        enum class Kind : uint8_t { Sit, Bed } kind = Kind::Sit;
        std::string name;
        glm::vec3 at{0.0f}; // the hips, sitting or lying
        float yaw = 0.0f;   // the way the body faces sitting, or the way the head points lying (0 = +Z)
    };
    std::vector<Spot> spots;
    // Pieces that open by hand (a locker, the fridge, a drawer, the bed lift, a door inside): PieceDriver::Use,
    // `which` their index here. A door inside is cut out of the cabin and opens as the walker comes to it.
    struct Use {
        std::string piece;
        std::string words; // "the wardrobe"
        bool door = false;
        glm::vec3 lo{0.0f}, hi{0.0f}; // its box, shut
        int part = -1;                // index in CarModelData::parts
    };
    std::vector<Use> uses;

    bool contains(const glm::vec3& local, float margin) const
    {
        return local.x > lo.x - margin && local.x < hi.x + margin && local.y > lo.y - margin && local.y < hi.y + margin &&
               local.z > lo.z - margin && local.z < hi.z + margin;
    }
};

// The plan for a model (null: none, or it isn't a vehicle you walk in). Read once per slug.
std::shared_ptr<WalkInPlan> readWalkInPlan(const std::string& slug);
// Hands the plan's pieces over to the walker (PieceDriver::Use) and finds their indices.
void applyWalkInPlan(WalkInPlan& plan, std::vector<PiecePart>& parts);

class WalkIn {
public:
    explicit WalkIn(redline::physics::PhysicsWorld& physics);
    ~WalkIn();
    WalkIn(const WalkIn&) = delete;
    WalkIn& operator=(const WalkIn&) = delete;

    static constexpr float kRange = 25.0f; // m from the walker: nearer walk-in vehicles have their cabin made

    // Before the physics step, after the aircraft's (both set the walker's ignore list): cabins for the walk-in
    // vehicles near `walker`; which one he's in or stepping into; doors held open while he's in the doorway, doors
    // inside opening as he comes to them. `driving`: the car the player is at the wheel of (or null).
    void before(const std::vector<std::unique_ptr<Car>>& cars, const std::vector<CarModelData>& models, Player& player,
                const Car* driving, const CarFences* fences, float dt);
    // After it: every cabin set onto its vehicle; on foot he's carried by the one he's in. The move (world -> world)
    // and turn of vehicle `rider` (the one he walks or sits in) come back for the camera; false if it has no cabin.
    bool after(const std::vector<std::unique_ptr<Car>>& cars, Player& player, uint32_t rider, glm::mat4& move, float& yaw);
    void clear();

    // The vehicle he's walking in or stepping into (0: none).
    uint32_t inside() const { return m_inside; }
    // A world point inside the vehicle's walkable box (margin: m round it).
    static bool insideBox(const Car& car, const WalkInPlan& plan, const glm::vec3& world, float margin);
    // How far along from..to (0..1) a ray gets before it meets this vehicle's cabin (1: clear, or no cabin): keeps
    // the camera inside.
    float cabinRay(uint32_t car, const glm::vec3& from, const glm::vec3& to) const;
    // Cabin made for this vehicle (and how many there are now, for the checks).
    bool hasCabin(uint32_t car) const { return m_cabins.count(car) != 0; }
    size_t cabins() const { return m_cabins.size(); }
    JPH::BodyID cabinBody(uint32_t car) const;
    // The collision group for whoever rides inside this vehicle (the walking capsule's rigid copy).
    static JPH::CollisionGroup riderGroup(uint32_t car);

private:
    struct Shapes {
        int packVersion = -1;
        std::shared_future<JPH::RefConst<JPH::Shape>> cabin;
    };
    struct Cabin {
        int model = -1;
        std::shared_ptr<const WalkInPlan> plan;
        JPH::BodyID body, door, step;
        glm::quat rampTurn{1.0f, 0.0f, 0.0f, 0.0f}; // the ramp's turn in the car frame (its box lies along +X)
        glm::vec3 position{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };
    std::shared_future<JPH::RefConst<JPH::Shape>> cabinShape(int model, const CarModelData& md);
    void place(Cabin& c, const Car& car, const WalkInPlan& plan);
    void drop(Cabin& c);

    redline::physics::PhysicsWorld& m_physics;
    std::unordered_map<int, Shapes> m_shapes;     // per model
    std::unordered_map<uint32_t, Cabin> m_cabins; // per car id
    uint32_t m_inside = 0;
};

} // namespace sandbox
