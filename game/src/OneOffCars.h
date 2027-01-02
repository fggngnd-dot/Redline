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

#include <array>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sandbox {

struct DoorCutSource; // vehicles/DoorCuts.h

// Their catalogue entries, after everything else in the catalogue (OneOffCars.inc, written by catalogue.py).
void addOneOffCars(std::vector<CarDesign>& list);

// Where a car's wheels sit, for marking its inside (markCarInside): arches keep their road dirt.
struct CarInsideRule {
    bool on = false;            // the car has seats (a trailer's box doesn't need it)
    float frontAxleZ = 0.0f, rearAxleZ = 0.0f;   // both 0: unknown, no arch test
    float frontRadius = 0.34f, rearRadius = 0.34f;
    float frontHalfTrack = 0.0f, rearHalfTrack = 0.0f; // wheel centres out from the middle (0: from the body's outline)
};
// An RLCARPK3 pack (tools/cars/oneoffs/pack.py has the layout). Empty if missing or damaged. With a rule that is on, a
// pack whose cabin carries no inside mark gets it on load (markCarInside).
std::vector<std::pair<std::string, redline::MeshData>> readOneOffPack(const std::string& path, CarInsideRule rule = {});
// The inside mark (uv.y -1) on a handed-over car's cabin, for packs made before convert.py set it: the shaders cake
// road mud on dark plain plastic unless it is marked, which put brown blotches over seats, dashboards, door cards and
// engine bays. The same rule as tools/cars/newset/convert.py mark_inside: plain and metal above the sill line, inside
// the body's outline less 5 cm and away from the wheel arches; painted faces turned inward (a lid's underside, a door's
// inner skin). Does nothing to a pack that already carries the mark anywhere on its body. Returns vertices marked.
size_t markCarInside(std::vector<std::pair<std::string, redline::MeshData>>& meshes, const CarInsideRule& rule);
// The texture layers of the cabin trim scans by trim code (Surfaces::carTrim): Surfaces.cpp hands them over once
// it has loaded them, so the packs read after that give their trim its scan (the checks never call it: plain trim).
void setCarTrimLayers(const int (&layers)[8]);
std::string oneOffPackPath(const std::string& slug, bool near);
// A file of a car's folder ("<slug>/<slug>.parts"): from assets/vehicles/ where it is there (the handed-over
// vehicles, downloaded from Redline-Vehicles by cmake/VehiclePacks.cmake), else from assets/cars/ in the repo.
std::string vehicleAssetPath(const std::string& rel);

// The light pack into the model (body, glass, far body, wheels, brakes), its seats and tailpipes. False if there is none.
bool loadOneOffModel(const CarDesign& design, CarModelData& model);
// The same, but leaves the meshes to be read later (CarPacks.h): false if the car has no pack.
bool lazyOneOffModel(const CarDesign& design, CarModelData& model);

// How far each hinged piece stands open (0 shut .. 1 wide).
struct OneOffPose {
    std::array<float, 4> doors{}; // front left, front right, rear left, rear right
    float hood = 0.0f, trunk = 0.0f;
    float steer = 0.0f; // the front wheels' angle, radians, + left
    // The handed-over cars' other pieces (CarModelData::parts), each 0..1 of its travel unless said:
    std::array<float, 4> windows{};      // down
    std::array<float, 4> travel{};       // each wheel above its resting height, metres (the arms follow)
    std::array<float, 2> needles{};      // speedometer, rev counter
    std::array<float, 2> pedals{};       // throttle, brake
    float gear = 0.0f;                   // the lever, 0 Park .. 0.35 Reverse .. 0.65 Neutral .. 1 Drive
    float wiper = 0.0f;                  // the wipers' sweep
    float spoiler = 0.0f, flap = 0.0f;
    float popup = 0.0f;                  // pop-up headlamps: 0 down .. 1 up
    // The heavy trucks and trailers:
    std::array<float, 8> work{};         // their job controls (CarModelData::workNames), 0..1 (-1..1 for a fifth wheel's rock)
    float engineTurn = 0.0f;             // degrees the engine has turned (a fan), wrapped
    float driveTurn = 0.0f;              // degrees the prop shafts have turned, wrapped
    float wheelTurn = 0.0f;              // degrees the road wheels have turned (a lift axle's own), wrapped
    double wheelRun = 0.0;               // the same, never wrapped: a track shoe's place round its loop (a wrap would jump it)
    // A walk-in vehicle's pieces opened by hand (Car::use; null: all shut).
    const std::vector<float>* use = nullptr;
    // Its hooks (PieceDriver::Dangle, by `which`): the way each hangs from its pivot, a unit vector in the car's
    // frame (Car::sway; null or short: plumb down the car's own frame).
    const std::vector<glm::vec3>* sway = nullptr;
};

// Where each of a handed-over car's pieces stands for this pose, in the car's frame: turn[i] then shift[i]
// (a point p of piece i goes to turn[i] * p + shift[i]). Parents first.
void posePieces(const CarModelData& data, const OneOffPose& pose, std::vector<glm::mat3>& turn, std::vector<glm::vec3>& shift);

// A machine's hooks swinging on their ropes, for callers that keep their own vehicles (Bay by Bay's lot and its
// move demo; the game's CarSystem::stepSway does the same with the world's collision): each hook is a weight on a
// rope that doesn't stretch, hung from where the pose puts its pivot, so it swings with every jolt, turn and boom
// move, like a tetherball, and settles slowly. Feed pose.sway = &swing.sway before drawing.
struct HookSwing {
    std::vector<glm::vec3> at, was, sway; // world place now and a step ago, and the way it hangs (car frame)
};
// One step: pos/rot = the vehicle's world place this frame; groundY = the ground under it (the hook stops there).
void swingHooks(const CarModelData& data, const OneOffPose& pose, const glm::vec3& pos, const glm::quat& rot, float dt,
                HookSwing& swing, float groundY = -1.0e9f);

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
    // Within kLoad: starts reading it. Within kShow: draws the full body at this place, every hinged piece where
    // the pose has it. False when it's too far or isn't loaded yet (the light one draws). shadow: the light body, which casts this car's shadow.
    static constexpr float kLoad = 35.0f, kShow = 15.0f;
    // vvslov's handed-over cars carry far more (~750k triangles each, the whole cabin, engine bay and running
    // gear): measured in a street with the police on us, three of them within 15 m came to 2.2 M of the 4.4 M car
    // triangles. Their full model shows only this close (the player's own car from the chase camera, the one
    // you stand beside); the 110k light body takes over beyond, and it already has the cabin.
    static constexpr float kLoadPieces = 20.0f, kShowPieces = 9.0f;
    static constexpr size_t kMost = 8; // only the nearest few are ever held (~30 MB each on the card)
    // ...and no more than this on the card all together (the nearest one always): cabins at the detail raise's
    // level take ~65 MB a car. Four of those, or eight older ones.
    static constexpr size_t kBudgetBytes = size_t(280) << 20;
    // Main-thread time a frame for putting a car's read pieces on the card (at least one piece a frame).
    static constexpr double kUploadMs = 2.0;
    // A held car nobody has been near this long goes even with room to spare; before that it goes only when
    // nearer ones need the room, the longest unused first (12-28 on vvslov's PC: dropped 20 s after it went by,
    // or the moment room was short, the same parked model's full set was read again 7 times in one drive).
    static constexpr double kIdleSeconds = 120.0;
    // What the held cars take on the card just now (vertices and indices).
    size_t heldBytes() const;
    bool draw(int model, const CarModelData& data, float dist, const glm::vec3& pos, const glm::mat3& rot, const glm::vec4& params, const OneOffPose& pose,
              const redline::Mesh* shadow, std::vector<redline::MeshInstance>& out);
    // A wreck's own engine bay (the fixed body under its hood, cut when the full model is read), for DamageView to
    // draw when the hood has sprung or torn off. Asks for the full model like draw() does (within kLoadPieces);
    // null until it is loaded, or when the model has no separate hood.
    const redline::Mesh* bay(int model, const CarModelData& data, float dist);
    // Its wheels and brakes, if it is loaded (null pointers if not).
    Wheels wheels(int model) const;
    // How many cars' full meshes are held just now.
    size_t loaded() const;

private:
    using Pack = std::vector<std::pair<std::string, redline::MeshData>>;
    struct Piece {
        std::unique_ptr<redline::Mesh> mesh;
        bool glass = false;
        int door = -1; // 0..3; 4 hood, 5 trunk, 6 the steering wheel; -1 fixed
        int part = -1; // a handed-over car's piece (CarModelData::parts): moved by its driver instead
        glm::vec3 pivot{0.0f}, axis{0.0f, 1.0f, 0.0f};
        float degrees = 0.0f;
        glm::vec3 slide{0.0f}; // a sliding door: its full travel (left side; x mirrored on the right)
    };
    // A piece read and made ready off the main thread: grime and lamp sides laid on, packed into upload memory
    // (redline::prepareMeshUpload; null where the renderer can't, then it's packed on the main thread).
    struct Ready {
        std::string name;
        redline::MeshData mesh;
        std::unique_ptr<redline::PreparedUpload> prepared;
    };
    using ReadyPack = std::vector<Ready>;
    // (cut: also matches the light bodies' triangles to the pack's real doors, hood and trunk, DoorCuts.h;
    //  walkIn: a room to walk about in, its pale cabin toned)
    static ReadyPack readAndPrepare(const std::string& path, const CarShape& shape, float wheelRadius, const CarInsideRule& inside,
                                    const DoorCutSource* cut = nullptr, bool baked = false, bool walkIn = false);
    struct Entry {
        std::future<ReadyPack> loading;
        ReadyPack waiting; // read, not all on the card yet: a few pieces a frame (kUploadMs), so no hitch
        std::vector<Piece> pieces;
        std::unique_ptr<redline::Mesh> wheel[2], brake[2];
        std::unique_ptr<redline::Mesh> bay; // cutBay's
        bool ready = false, failed = false;
        double used = 0.0; // the last time it was near (drawn or wanted)
        size_t bytes = 0; // on the card so far
        int uploadFrames = 0, uploadPieces = 0; // for the log line once it's all on
        double uploadMs = 0.0, slowestUploadMs = 0.0;
    };
    void upload(Entry& e, const CarModelData& data, bool all);
    // The reads run on one loader thread of its own, fed from a queue: starting one is a push. (12-28 on vvslov's
    // PC: std::async took 95-130 ms of the main thread to start each car's read, every time a car came near.)
    struct Job {
        std::string path;
        CarShape shape;
        float wheelRadius = 0.0f;
        std::shared_ptr<const DoorCutSource> cut; // null: no door cut wanted with this read
        CarInsideRule inside;
        bool baked = false; // CarModelData::bakedGrime
        bool walkIn = false; // a room to walk about in: its pale cabin toned (tonePaleCabin)
        std::promise<ReadyPack> done;
    };
    std::future<ReadyPack> startRead(const CarModelData& data, std::shared_ptr<const DoorCutSource> cut = nullptr);
    void stopLoader();
    std::deque<Job> m_jobs;
    std::mutex m_jobLock;
    std::condition_variable m_jobWake;
    std::thread m_loader;
    bool m_stopLoader = false;
    std::unordered_map<int, Entry> m_cars;
    struct Wanted {
        const CarModelData* data = nullptr;
        float dist = 0.0f;
    };
    std::unordered_map<int, Wanted> m_wanted; // the models near enough this frame
    std::unordered_map<int, const CarModelData*> m_data;
    std::unordered_map<int, size_t> m_bytes; // each model's full car on the card (a guess until it has loaded once)
    double m_now = 0.0;
};

} // namespace sandbox
