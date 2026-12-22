#pragma once
// The inside of a ship or a station: rooms joined by doorways, with windows,
// furniture and things to use. It is walked in its own still space, whatever
// the ship round it is doing.
#include "Look.h"

#include <redline/MeshBuilder.h>

namespace farwake {

enum class Use { None, Pilot, Map, Storage, Workbench, Refiner, Bed, Engine, Hatch, Airlock, Lift, Trader, Shipyard, Missions, Talk };

struct Room {
    std::string name;
    glm::vec3 lo{0.0f}, hi{0.0f};    // floor corner, ceiling corner
    glm::vec3 wall{0.55f, 0.57f, 0.6f}, trim{0.8f, 0.45f, 0.15f};
};
struct Doorway { // a hole through the wall between two rooms (or a window, which nobody walks through)
    glm::vec3 lo{0.0f}, hi{0.0f};
    bool window = false;
};
struct Station { // something to use
    Use use = Use::None;
    glm::vec3 at{0.0f};
    std::string label;
    int arg = 0;           // Lift: which station it comes out at
};
struct Block { glm::vec3 lo{0.0f}, hi{0.0f}; }; // furniture you walk round

class Interior {
public:
    std::vector<Room> rooms;
    std::vector<Doorway> doors;
    std::vector<Station> stations;
    std::vector<Block> blocks;
    glm::vec3 seat{0.0f}, entry{0.0f}; // eye when flying; feet when stepping in
    float entryYaw = 0.0f;

    // Furniture (adds geometry, a block, and what it is used for). Facing yaw in quarter turns.
    void console(const glm::vec3& at, int turns, Use use, const std::string& label, float width = 1.4f);
    void chair(const glm::vec3& at, int turns);
    void bunk(const glm::vec3& at, int turns, const std::string& label = "Rest");
    void crate(const glm::vec3& at, float size, const glm::vec3& color);
    void shelf(const glm::vec3& at, int turns, const std::string& label);
    void planter(const glm::vec3& at, const glm::vec3& size, const glm::vec3& leaf);
    void engine(const glm::vec3& at, const glm::vec3& size, const std::string& label);
    void lift(const glm::vec3& at, int to, const std::string& label);
    void hatch(const glm::vec3& at, int turns, Use use, const std::string& label);
    void build(const Look& look); // rooms, walls and furniture into one mesh

    // Moves someone (feet) by a step, stopped by walls and furniture.
    glm::vec3 walk(const glm::vec3& feet, const glm::vec3& step, float radius = 0.27f) const;
    int roomAt(const glm::vec3& feet) const;
    int stationNear(const glm::vec3& feet, const glm::vec3& look, float reach = 1.9f) const;

    std::shared_ptr<redline::Mesh> mesh;

private:
    bool open(const glm::vec3& p, float radius) const;
    redline::MeshBuilder m_furniture;
    Look m_look;
    struct Later { std::function<void(redline::MeshBuilder&, const Look&)> draw; };
    std::vector<Later> m_later;
};

} // namespace farwake
