#pragma once
// Redline Customs (shops S3): drive up to a bay door, press E, and the shop
// takes the car in. The roll-up door goes up, the car rolls onto the lift,
// the door comes down and the menu opens:
//   Repair  - everything a crash did, undone (dents, the crumpled body and its
//             hull, the engine, drivetrain, bent wheels, tyres). Priced by
//             how bad it is, parts taxed, labour not (Illinois taxes parts,
//             not the labour on a car repair).
//   Respray - a colour off the shop's chart (solid or metallic), shown on the
//             car while you browse, put back if you walk away.
//   Leave   - the door goes up and the car rolls out onto the apron.
// The shop won't open its door to a car with the police after it (wanted
// stars): lose them first. The car keeps its id, so the plate and anything
// keyed by it (the fuel tank, a stash in the trunk) stay with it.

#include "World.h"
#include "customs/Garage.h"

#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
struct Car;
} // namespace sandbox

namespace sandbox::shops {
class Till;
}

namespace sandbox::customs {

struct CustomsInput {
    bool interact = false; // E
    int browse = 0;        // N -1 / M +1
    bool back = false;     // Backspace
};

enum class CustomsStage : unsigned char {
    None,
    DoorUp,   // the door rolling up, the car waiting on the apron
    RollIn,   // the car rolling onto the lift
    DoorDown,
    Menu,     // the shop's menu
    Working,  // a job under way (the lift up, sparks, the booth)
    RollOut   // door up, car out
};

struct PaintChip {
    const char* name;
    glm::vec3 srgb;
    bool metallic;
    int cents;
};
const std::vector<PaintChip>& paintChart();

// What fixing `car` would cost (cents before tax: parts, labour) from its damage.
void repairQuote(const Car& car, int& partsCents, int& labourCents);

struct BayState {
    float door = 0.0f; // 0 shut .. 1 up
    float lift = 0.0f; // 0 down .. 1 up (kLiftRise)
    uint32_t car = 0;  // in the bay
};

struct CustomsEvent {
    enum class Kind : unsigned char { DoorMotor, DoorShut, LiftUp, LiftDown, Impact, Spray, Paid, Refused };
    Kind kind = Kind::DoorMotor;
    glm::vec3 at{0.0f};
};

class RedlineCustoms {
public:
    explicit RedlineCustoms(const World& world);

    void update(Simulation& sim, PlaceSystem& places, shops::Till& till, const CustomsInput& in, float dt);

    // Straight into a bay with the menu open (tests and README shots): the player's car,
    // no door and no roll. False if the player isn't in a car or the bay's taken.
    bool takeIn(Simulation& sim, int site, int bay);

    // The menu and the driver's keys belong to the shop.
    bool keysTaken() const { return m_stage != CustomsStage::None; }
    // The car can't be driven (it's being moved by the shop).
    bool holdsCar() const { return m_stage != CustomsStage::None; }
    CustomsStage stage() const { return m_stage; }
    int site() const { return m_site; }
    int bay() const { return m_bay; }

    // The HUD: a prompt line (empty: none), the menu (rows, the picked one, a title).
    const std::string& prompt() const { return m_prompt; }
    const std::string& toast() const { return m_toast; }
    float toastTime() const { return m_toastTime; }
    struct Row {
        std::string label, price;
        bool enabled = true;
    };
    const std::vector<Row>& rows() const { return m_rows; }
    int pick() const { return m_pick; }
    const std::string& title() const { return m_title; }
    float workProgress() const { return m_stage == CustomsStage::Working ? std::min(1.0f, m_timer / m_workTime) : 0.0f; }

    const std::vector<GarageLayout>& layouts() const { return m_layouts; }
    const BayState& bayState(size_t site, size_t bay) const { return m_bays[site][bay]; }
    // Where the shop camera sits while the menu's open (world), and what it looks at.
    bool shopCamera(const World& world, glm::vec3& eye, glm::vec3& target) const;

    std::vector<CustomsEvent> takeEvents() { return std::move(m_events); }

    // Stats for tests and the menu.
    int repairs() const { return m_repairs; }
    int resprays() const { return m_resprays; }

private:
    enum class Menu : unsigned char { Main, Paint };
    void openMenu(Simulation& sim);
    void buildRows(const Simulation& sim, const PlaceSystem& places, const shops::Till& till);
    void finishJob(Simulation& sim);
    void say(const std::string& s);
    Car* car(Simulation& sim) const;
    void place(Simulation& sim, Car& c, const glm::vec3& local, float yawLocal);

    const World& m_world;
    std::vector<GarageLayout> m_layouts;
    std::vector<std::vector<BayState>> m_bays;
    CustomsStage m_stage = CustomsStage::None;
    Menu m_menu = Menu::Main;
    int m_site = -1, m_bay = -1;
    uint32_t m_carId = 0;
    float m_timer = 0.0f, m_workTime = 1.0f;
    enum class Job : unsigned char { None, Repair, Respray } m_job = Job::None;
    int m_jobChip = -1;
    // The car's own colour while browsing the chart (put back on Backspace).
    glm::vec3 m_ownPaint{1.0f};
    float m_ride = 0.5f; // the car body's height over the ground when it came in
    bool m_ownMetallic = false;
    std::vector<Row> m_rows;
    int m_pick = 0;
    std::string m_title, m_prompt, m_toast;
    float m_toastTime = 0.0f;
    std::vector<CustomsEvent> m_events;
    int m_repairs = 0, m_resprays = 0;
};

} // namespace sandbox::customs
