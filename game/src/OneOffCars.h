#pragma once
// The one-off cars of The Collection (buildings/Collection.h), modelled in Blender from Python scripts
// (tools/cars/oneoffs): 500,000 to 870,000 triangles each, every door, lid, wheel and the steering wheel
// a separate piece on its own hinge.
//
// Each has two packs in assets/cars/<slug>/:
//   <slug>.carpack       light: a ~58k body with its cabin, glass, a far body, light wheels. Always loaded;
//                        what's drawn past ~14 m, what casts the shadow and what crashes bend.
//   <slug>.near.carpack  the full car, piece by piece. Read on a worker thread when you come near one, and
//                        let go once you've been away from it a while (OneOffDetail). At most eight are held,
//                        so 24 of them cost next to nothing until you're standing beside one.

#include "CarModels.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <algorithm>
#include <array>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sandbox {

// Their catalogue entries, after everything else in the catalogue (OneOffCars.inc, written by catalogue.py).
void addOneOffCars(std::vector<CarDesign>& list);
// The custom cars (CustomCars.inc, written by tools/cars/custom/catalogue.py): names and driving only. Their sizes
// come from their models, so call applyReworkedCars on them after.
void addCustomCars(std::vector<CarDesign>& list);

// An RLCARPK3 pack (tools/cars/oneoffs/pack.py has the layout). Empty if missing or damaged.
std::vector<std::pair<std::string, redline::MeshData>> readOneOffPack(const std::string& path);
std::string oneOffPackPath(const std::string& slug, bool near);

// The everyday and service vehicles whose models are built outside the game (tools/cars/reworked): sets the
// measured sizes, seats and hinges on their catalogue entries (ReworkedCars.inc, written by fit.py).
void applyReworkedCars(std::vector<CarDesign>& list);

// Marks what is inside the cabin, so the dirt and rust of a neglected car stay outside (after addGrime).
void shelterCabin(redline::MeshData& m, const CarShape& shape);

// The light pack into the model (body, glass, far body, wheels, brakes), its seats and tailpipes. False if there is none.
bool loadOneOffModel(const CarDesign& design, CarModelData& model);

// The working parts the game moves, besides doors and lids: a piece "part_<name>" in the near pack.
enum class WorkPart { None = -1, LandingLegs, LandingCrank, AxleFront, AxleRear, SolidAxle, SolidAxleFront, BedTilt, BedSlide, BedRam, BedRod, Count };

// How far a service vehicle's back doors, front doors and equipment are out (0 shut .. 1), and a clock for what spins.
struct GearPose {
    std::array<float, size_t(GearControl::Count)> open{};
    float time = 0.0f;
    float load = 0.0f; // how full a dump truck or a mixer is, 0 .. 1
    // (Not the wipers: past the full car's own distance nobody sees them move.)
    bool any() const { return std::any_of(open.begin(), open.begin() + size_t(GearControl::Wipers), [](float v) { return v > 0.0f; }); }
};

// How far each hinged piece stands open (0 shut .. 1 wide).
struct OneOffPose {
    std::array<float, 4> doors{}; // front left, front right, rear left, rear right
    float hood = 0.0f, trunk = 0.0f;
    float steer = 0.0f; // the front wheels' angle, radians, + left
    std::array<float, size_t(WorkPart::Count)> work{}; // 0 .. 1; an axle: how far its wheels have risen (m)
    float axleTilt = 0.0f, frontAxleTilt = 0.0f; // a solid axle, seen from behind: radians, + left wheel up
    float bed = 0.0f; // a rollback's bed: 0 stowed .. 1 slid back, its tail on the road
    GearPose gear;
};

// Where a rollback's bed carries things (a car on its deck): the move from stowed, in the truck's frame.
struct BedMove {
    glm::mat3 turn{1.0f};
    glm::vec3 shift{0.0f}; // a point p goes to turn * p + shift
};
BedMove bedMove(const CarModelData& data, float bed);
// Where a piece of its equipment stands, from where it is shut.
BedMove gearMove(const std::vector<GearPiece>& gear, size_t piece, const GearPose& pose);
// Whether it is there at all: a dump truck's load, until it has slid out.
bool gearShown(const GearPiece& piece, const GearPose& pose);

// The full-detail cars that are near enough to matter, as meshes.
class OneOffDetail {
public:
    ~OneOffDetail();
    // Once a frame, before any car is drawn: finishes loads, lets go of cars nobody has been near for a while.
    void beginFrame(double now);
    // Load on the spot, when the next frame begins, instead of on a worker (screenshots, checks).
    bool waitForLoads = false;

    struct Wheels {
        const redline::Mesh* wheel[2]{}; // front, rear
        const redline::Mesh* brake[2]{};
    };
    // Within kLoad: starts reading it. Within the model's fullDistance: draws the full body at this place, every hinged piece where
    // the pose has it. False when it's too far or isn't loaded yet (the light one draws). shadow: the light body, which casts this car's shadow.
    static constexpr float kLoad = 35.0f;
    static constexpr size_t kMost = 8; // only the nearest few are ever held (~30 MB each on the card)
    bool draw(int model, const CarModelData& data, float dist, const glm::vec3& pos, const glm::mat3& rot, const glm::vec4& params, const OneOffPose& pose,
              const redline::Mesh* shadow, std::vector<redline::MeshInstance>& out);
    // Its wheels and brakes, if it is loaded (null pointers if not).
    Wheels wheels(int model) const;
    // A line truck's full boom, if it is loaded (null if not).
    const redline::Mesh* boomPiece(int model, BoomPiece piece) const;
    // How many cars' full meshes are held just now.
    size_t loaded() const;

private:
    using Pack = std::vector<std::pair<std::string, redline::MeshData>>;
    struct Piece {
        std::unique_ptr<redline::Mesh> mesh;
        bool glass = false;
        int door = -1; // 0..3; 4 hood, 5 trunk, 6 the steering wheel; -1 fixed
        glm::vec3 pivot{0.0f}, axis{0.0f, 1.0f, 0.0f};
        float degrees = 0.0f, slide = 0.0f;
        WorkPart work = WorkPart::None;
        int gear = -1; // which of the model's `gear`
    };
    struct Entry {
        std::future<Pack> loading;
        Pack waiting; // read, not all on the card yet: a piece or two a frame, so no hitch
        std::vector<Piece> pieces;
        std::unique_ptr<redline::Mesh> wheel[2], brake[2];
        std::array<std::unique_ptr<redline::Mesh>, size_t(BoomPiece::Count)> boom;
        bool ready = false, failed = false;
        double used = 0.0;
    };
    void upload(Entry& e, const CarModelData& data, bool all);
    std::unordered_map<int, Entry> m_cars;
    struct Wanted {
        const CarModelData* data = nullptr;
        float dist = 0.0f;
    };
    std::unordered_map<int, Wanted> m_wanted; // the models near enough this frame
    std::unordered_map<int, const CarModelData*> m_data;
    double m_now = 0.0;
};

} // namespace sandbox
