#pragma once
// The ships: five sizes, from a skiff with one seat and a cot to a cruiser
// with streets inside. Every one can be lived in. Ships face -Z, Y up; y = 0
// is the main deck's floor.
#include "Interior.h"

namespace farwake {

enum class ShipClass { Wren, Packhorse, Meridian, Anvil, Cathedral, Count };
constexpr int kShipCount = int(ShipClass::Count);

struct ShipType {
    std::string name, role, about;
    int crew = 1, slots = 12;       // how many aboard, stacks of cargo
    int price = 0;
    float length = 9, width = 8, height = 3.4f;
    float hull = 200, tank = 100;   // hit points, fuel
    float agility = 1.0f, speed = 160, pulse = 60000; // turning; m/s in air; m/s between planets
    float jump = 25;                // light years
    float legs = 1.3f;              // the deck's height over the ground when landed
    glm::vec3 paint{0.7f}, accent{0.9f, 0.4f, 0.1f};
    std::shared_ptr<redline::Mesh> hullMesh, gearMesh, flameMesh, wreckMesh;
    std::vector<glm::vec4> engines; // where the fire comes out, and its radius
    std::vector<glm::vec3> guns;
    std::vector<glm::vec4> lamps;   // white lights: place, reach
    std::vector<Block> solid;       // what you bump into outside
    glm::vec3 ramp{0.0f};           // where you stand outside to board
    Interior inside;
};

std::vector<ShipType> makeShips(const Look& look);

// A person's own ship: what state it is in.
struct ShipState {
    int type = 0;
    std::string name = "Wren";
    float hull = 200, fuel = 0, shield = 0;
    // Parts: 0 missing, 1.. quality
    int thruster = 1, pulse = 1, jump = 0, gulf = 0, veil = 0, shieldPart = 0, gun = 1, scanner = 0;
    std::vector<std::pair<int, int>> cargo; // Item, count
    std::vector<glm::vec4> breaches;        // inside: place, 0..1 how bad
    std::vector<glm::vec4> fires;
    float engineHurt = 0.0f;                // 0 sound .. 1 dead
    glm::vec3 paint{0.0f};
};

} // namespace farwake
