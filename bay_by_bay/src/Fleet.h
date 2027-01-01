#pragma once
#include <cmath>
// The vehicles: every car and truck of the Redline-Vehicles set the engine has a pack for, one of each.
#include <CarModels.h>
#include <OneOffCars.h>
#include <bikes/BikePackView.h>
#include <bikes/Bikes.h>
#include <redline/Renderer.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace bay {

// Which kind of section a vehicle belongs in.
struct Group {
    const char* name;
    const char* line; // the smaller line under it on the sign
    glm::vec3 color;  // sRGB
};
const std::vector<Group>& groups();

// How a trailer is pulled: by a ball, a fifth wheel in a pickup's bed, a tractor's fifth wheel, or a pin.
enum class Hitch { None, Ball, Bed, Wheel, Pin };
const char* hitchName(Hitch h);

struct Model {
    sandbox::CarModelData data; // its meshes are emptied once they are on the card
    int catalogue = -1;
    int order = 0;
    std::string own; // one of ours that the crime game doesn't have yet: its folder (tools/make_packs.py)
    int bike = -1; // a motorbike: its number in the bike catalogue (and then `catalogue` and `data` are empty)
    int group = -1;
    std::string slug, name;
    std::string engine; // the recordings its engine plays
    bool electric = false;
    glm::vec3 half{1.0f}; // half width, height, length of the body box
    glm::vec4 paint{1.0f};
    JPH::RefConst<JPH::Shape> shape; // standing still, it is solid
    // Trailers stay out of the tidy-up game; in the arena they are towed (`towed` is how they roll then).
    bool trailer = false;
    Hitch takes = Hitch::None, pulls = Hitch::None; // (a ball or a bed hitch is fitted to whatever can carry one: towPoint)
    glm::vec3 takesAt{0.0f}, pullsAt{0.0f};
    redline::physics::VehicleSettings towed;
    // A working machine's moving gear, solid (each a piece of data.parts), and its body without it.
    struct Tool {
        int part;
        glm::vec3 middle; // at rest
        JPH::RefConst<JPH::Shape> shape;
    };
    std::vector<Tool> tools;
    std::vector<std::pair<glm::vec3, glm::vec3>> frame; // boxes: middle, half size
    std::shared_ptr<redline::Mesh> body, glass, mid, wheel[2], wheelFar[2];
    // Close up it is drawn from `body`, `glass` and the level 1 pieces. They are read when you come near, and let go
    // again when forty others have been nearer since: all of them at once would not fit on an 8 GB card.
    struct Near {
        int state = 0; // 0 away, 1 being read, 2 here
        double used = 0;
    };
    mutable Near near;
    // Wheels that stand elsewhere than the four the physics rolls on (a trailer's, a third axle's, a bogie's).
    struct Spot {
        int kind;       // which of `spotWheel`
        glm::vec3 at;   // its middle, in the vehicle's frame
        bool left;
        int corner;     // the physics wheel it turns and rides with
        bool steers;
        float radius;
    };
    std::vector<Spot> spots;
    std::vector<std::array<std::shared_ptr<redline::Mesh>, 2>> spotWheel; // (near, far)
    std::vector<std::array<redline::MeshData, 2>> spotData;
    // A track that runs: one shoe (near only), the closed line it goes round (z, y) and how far out it is.
    std::shared_ptr<redline::Mesh> shoe;
    redline::MeshData shoeData;
    std::vector<glm::vec2> tread;
    int shoes = 0;
    float treadX = 0, treadLong = 0;
    struct Piece {
        int part;
        int level;
        std::shared_ptr<redline::Mesh> mesh;
        glm::mat3 turn;
        glm::vec3 shift;
    };
    std::vector<Piece> pieces;
    const sandbox::CarDesign& design() const { return sandbox::carCatalogue()[size_t(catalogue)]; }
};

class Fleet {
public:
    Fleet();
    ~Fleet();
    // Main thread, while loading: puts what the workers read on the card. True when every model is in.
    bool load();
    float progress() const { return m_count ? float(m_taken) / float(m_count) : 1.0f; }
    const std::string& loadingName() const { return m_loadingName; }
    void update(float dt); // once a frame, after drawing
    std::vector<Model>& models() { return m_models; } // (in catalogue order, once loaded)
    int find(const std::string& slug) const;
    size_t tidy() const { return m_tidy; } // the first so many are the tidy-up game's; the trailers come after them
    // Where `by` would hold `trailer` (by's frame). False if it can't pull it.
    static bool towPoint(const Model& by, const Model& trailer, glm::vec3& at);

    struct Moved { glm::mat3 turn{1.0f}; glm::vec3 shift{0.0f}; }; // (on the vehicle)
    // `wheelsOnly`: its body is drawn by someone else just now (Show.h); `moved`: where each of `spots` has gone.
    void draw(std::vector<redline::MeshInstance>& out, const Model& m, const glm::vec3& at, const glm::quat& turn, int lights,
              const glm::vec3& eye, const std::array<redline::physics::WheelState, 4>* wheels = nullptr, bool isNear = false,
              const sandbox::OneOffPose* work = nullptr, bool wheelsOnly = false, const std::vector<Moved>* moved = nullptr) const;
    void drawBike(std::vector<redline::MeshInstance>& out, const Model& m, const glm::vec3& at, const glm::quat& turn,
                  const sandbox::bikes::BikePackPose& pose, int lights, const glm::vec3& eye) const;

    int forceLevel = 0; // for tests: 1..3, this detail whatever the distance

private:
    void work();
    void read(Model& m, int wanted);
    void readOwn(Model& m);
    void keepNear(Model& m, Model& from);
    void finish(Model& m);
    void readCar(Model& m);
    void readBike(Model& m);
    static void readTools(Model& m);
    mutable sandbox::bikes::BikePackView m_bikes;
    std::vector<int> m_wanted; // (a motorbike: kBikes + its number)
    std::vector<Model> m_models;
    std::vector<std::thread> m_threads;
    mutable std::mutex m_lock;
    std::condition_variable m_room;
    std::deque<std::unique_ptr<Model>> m_done;
    mutable std::deque<int> m_ask;            // models wanted close up (m_lock)
    std::deque<std::pair<int, std::unique_ptr<Model>>> m_came; // and read (m_lock)
    mutable std::condition_variable m_asked;
    std::vector<std::string> m_own;
    double m_clock = 0;
    std::atomic<size_t> m_next{0};
    std::atomic<bool> m_stop{false};
    int m_rides = 0;
    size_t m_count = 0, m_taken = 0, m_tidy = 0;
    std::string m_loadingName;
};

inline float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

} // namespace bay
