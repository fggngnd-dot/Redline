#pragma once
// What you keep in your car (GemProject stash bags + loadout).
//
// Any car you've driven is yours to keep things in: walk round to its back and
// open the trunk (E), and a short list comes up beside it, as at the back of a
// getaway car: stow the stash bag in your hand or take one out (each shows
// what's in it), put a long gun away or take one out, close. Long guns live
// in the car, not on your back (you walk off with one in your hands). The
// trunk shuts when you walk away. A car with anything in it isn't tidied away.
//
// How much fits goes by the car's size: a coupe's trunk takes two duffels and
// two long guns, a pickup's bed or a van's back four of each. Armored trucks
// keep cash in their hold instead (heists/ArmoredTrucks.h).
//
// The list is drawn by LootView (valuables/LootView.h) for now; the vehicle
// menu can show the same rows (rows(), choose()) its own way.

#include "valuables/LootSystem.h"

#include <cstdint>
#include <functional>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
struct Car;
struct CarModelData;
} // namespace sandbox

namespace sandbox::valuables {

struct StoredGun {
    int weapon = -1; // combat::WeaponId
    int rounds = 0;  // magazine + spare, as it was put away
};

struct Trunk {
    uint32_t car = 0;
    std::vector<StashBag> bags;
    std::vector<StoredGun> guns;
};

struct StashInput {
    bool onFoot = false;
    glm::vec3 feet{0.0f};
    glm::vec3 facing{0.0f, 0.0f, 1.0f}; // flat
    bool use = false;   // E pressed (and nothing nearer wanted it)
    bool up = false, down = false;
};

class VehicleStash {
public:
    VehicleStash(LootSystem& loot, const std::vector<CarModelData>& models);

    // Long guns go to and from the player's weapons through these (main wires them to
    // combat::Combat): which long guns he has, and his rounds for one; take one off him
    // (returns its rounds); give one (with rounds) and put it in his hands.
    std::function<std::vector<int>()> ownedLongGuns;
    std::function<int(int weapon)> takeGun;
    std::function<void(int weapon, int rounds)> giveGun;
    std::function<std::string(int weapon)> gunName;

    // The player was at this car's wheel: it's one of his.
    void noteDriven(const Car& car);
    bool isYours(uint32_t carId) const;

    // Every frame (the cars as they are now).
    void update(float dt, const StashInput& in, const std::vector<Car*>& cars);

    // ---- The open trunk
    bool open() const { return m_open != 0; }
    uint32_t openCar() const { return m_open; }
    struct Row {
        enum class Kind { StowBag, TakeBag, StowGun, TakeGun, Close } kind;
        int index = -1; // which bag / gun
        std::string label;
        std::string detail;
    };
    const std::vector<Row>& rows() const { return m_rows; }
    int selected() const { return m_selected; }
    void choose(int row);
    // How many bags and guns the open (or any) car takes.
    int bagSlots(uint32_t carId) const;
    int gunSlots(uint32_t carId) const;
    const Trunk* trunk(uint32_t carId) const;
    Trunk& trunkFor(uint32_t carId);
    // Where to stand to open it (world), for a car of `model`.
    glm::vec3 trunkPoint(const Car& car) const;

    // The prompt when you're at a shut trunk (empty: none), the header over the list, a message.
    const std::string& prompt() const { return m_prompt; }
    const std::string& header() const { return m_header; }
    const std::string& message() const { return m_message; }
    float messageAge() const { return m_messageAge; }

    // A car that's gone for good (scrapped, sunk): what was in it goes too.
    void forget(uint32_t carId);
    void reset();

    // (Not saved yet: cars themselves aren't. Once saved vehicles exist, a trunk goes with its car.)

private:
    void buildRows(const Car& car);
    void say(const std::string& m);
    bool bigCar(uint32_t carId) const;

    LootSystem& m_loot;
    const std::vector<CarModelData>& m_models;
    std::vector<Trunk> m_trunks;
    std::vector<uint32_t> m_yours;
    std::vector<std::pair<uint32_t, int>> m_carModels; // id -> model, for the slots
    uint32_t m_open = 0;
    int m_selected = 0;
    std::vector<Row> m_rows;
    std::string m_prompt, m_header, m_message;
    float m_messageAge = 1e9f;
};

} // namespace sandbox::valuables
