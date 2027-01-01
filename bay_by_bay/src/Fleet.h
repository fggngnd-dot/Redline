#pragma once
#include <cmath>
// The vehicles: every car and truck of the Redline-Vehicles set the engine has a pack for, one of each.
#include <CarModels.h>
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
    bool always = false; // open from the start
};
const std::vector<Group>& groups();

struct Model {
    sandbox::CarModelData data; // its meshes are emptied once they are on the card
    int catalogue = -1;
    int bike = -1; // a motorbike: its number in the bike catalogue (and then `catalogue` and `data` are empty)
    int group = -1;
    std::string slug, name;
    std::string engine; // the recordings its engine plays
    bool electric = false;
    glm::vec3 half{1.0f}; // half width, height, length of the body box
    glm::vec4 paint{1.0f};
    JPH::RefConst<JPH::Shape> shape; // standing still, it is solid
    std::shared_ptr<redline::Mesh> body, glass, mid, far, wheel[2], wheelFar[2], shadow, glow;
    struct Piece {
        int level;
        std::shared_ptr<redline::Mesh> mesh;
        glm::mat3 turn;
        glm::vec3 shift;
    };
    std::vector<Piece> pieces;
    const sandbox::CarDesign& design() const { return sandbox::carCatalogue()[size_t(catalogue)]; }
};

enum class Look { Normal, Shadow, Glow };

class Fleet {
public:
    Fleet();
    ~Fleet();
    // Main thread, while loading: puts what the workers read on the card. True when every model is in.
    bool load();
    float progress() const { return m_count ? float(m_taken) / float(m_count) : 1.0f; }
    const std::string& loadingName() const { return m_loadingName; }
    void update(float dt) { m_bikes.update(dt); } // once a frame, after drawing
    std::vector<Model>& models() { return m_models; } // (in catalogue order, once loaded)
    int find(const std::string& slug) const;

    void draw(std::vector<redline::MeshInstance>& out, const Model& m, const glm::vec3& at, const glm::quat& turn, Look look, int lights,
              const glm::vec3& eye, const std::array<redline::physics::WheelState, 4>* wheels = nullptr) const;
    void drawBike(std::vector<redline::MeshInstance>& out, const Model& m, const glm::vec3& at, const glm::quat& turn,
                  const sandbox::bikes::BikePackPose& pose, int lights, const glm::vec3& eye) const;

private:
    void work();
    void finish(Model& m);
    void readCar(Model& m);
    void readBike(Model& m);
    mutable sandbox::bikes::BikePackView m_bikes;
    std::vector<int> m_wanted; // (a motorbike: kBikes + its number)
    std::vector<Model> m_models;
    std::vector<std::thread> m_threads;
    std::mutex m_lock;
    std::condition_variable m_room;
    std::deque<std::unique_ptr<Model>> m_done;
    std::atomic<size_t> m_next{0};
    std::atomic<bool> m_stop{false};
    int m_rides = 0;
    size_t m_count = 0, m_taken = 0;
    std::string m_loadingName;
};

inline float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

} // namespace bay
