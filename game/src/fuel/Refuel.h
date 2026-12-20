#pragma once
// Filling up at Kaskaw's gas stations (shops S1), the way it really goes
// (AAA's 11 steps; shops plan doc, "Real refuelling"):
//
//   1. Park with the car's filler on the pump's side (the hose reaches about
//      3.5 m from its post: the wrong side won't reach).
//   2. Walk up to the pump: E. The pump's screen asks how you pay: the card
//      at the pump, or "see cashier" (prepay at the kiosk counter: $10, $20,
//      $40, $60 or fill it up). Gas & Go, the independent, takes cash only,
//      inside, after you pump: drive off without paying and that's a theft.
//   3. Pick the grade (87 Regular, 89 Plus, 93 Premium, Diesel): N / M, E.
//      Each priced to the tenth of a cent, as the board by the street shows.
//   4. Lift the nozzle and carry it to the filler: the hose follows.
//   5. At the filler the cap comes off. Hold E to squeeze the trigger; tap E
//      twice to latch it and stand back. Real flow: up to 10 gal/min (the
//      federal cap for car nozzles), sped up for play (timeScale).
//   6. When the fuel reaches the nozzle's tip its venturi trips the valve:
//      the clunk. A few more squeezes top it off a tenth of a gallon at a time.
//      A prepay stops at its amount the same way.
//   7. E hangs the nozzle back up, the cap goes on, the pump asks about a
//      receipt. The sale goes on the card (or comes off the prepay, with the
//      change back).
//
// A diesel nozzle won't go into a petrol car's filler (it's wider); petrol
// goes into a diesel's tank and wrecks its running (fuel/Tanks.h). Get in and
// drive off with the nozzle still in: the hose's breakaway coupling parts.
//
// Pure game logic: RefuelView draws the pump screen, the gauge and the hose;
// WorldAudio plays the events.

#include "fuel/Tanks.h"

#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
class PlaceSystem;
struct Car;
struct FuelSite;
class World;
} // namespace sandbox

namespace sandbox::fuel {

// The brands' looks and prices (map draft's brand list).
struct BrandInfo {
    const char* name = "Fuel";
    glm::vec3 main{0.08f, 0.22f, 0.62f}, accent{0.9f, 0.9f, 0.88f};
    float offset = 0.0f;   // $/gal against the city's average
    bool cashOnly = false; // pay inside, after
};
BrandInfo brandInfo(const std::string& siteName);

// The price of a gallon of `grade` at a station on game day `day`, to a tenth
// of a cent (the 9/10 every US board shows): e.g. 3.939.
// From AAA's City of Chicago averages on 2026-12-19 (regular $3.933, mid
// $4.671, premium $5.278, diesel $5.922), plus the brand's offset and a
// small daily wander.
float pricePerGallon(const std::string& siteName, Grade grade, int day);
// "$3.93⁹" style: "3.93" and the tenth digit apart (for the big boards).
std::string priceText(float price);

enum class PumpStage : uint8_t {
    None,
    Payment,    // the screen: pay at pump / see cashier
    SeeCashier, // waiting for a prepay at the counter
    Grade,      // pick the grade
    Carry,      // the nozzle is out of its holster, on its way to the filler
    Pumping,    // the nozzle is in the filler
    Receipt,    // hung up: receipt yes / no
};

enum class PayKind : uint8_t { Card, Prepaid, CashAfter };

struct PumpSession {
    PumpStage stage = PumpStage::None;
    int site = -1;     // World::fuelSites()
    int pump = -1;     // dispenser
    int side = 1;      // which face of the dispenser (+1 / -1 along the forecourt's x)
    int pick = 0;      // the screen's cursor
    PayKind pay = PayKind::Card;
    float limit = 0.0f; // prepaid dollars (0: none)
    Grade grade = Grade::Regular;
    float price = 0.0f; // $/gal of the grade picked
    float gallons = 0.0f, sale = 0.0f;
    uint32_t car = 0;  // the car being filled
    bool latched = false, capOff = false, nozzleIn = false;
    bool full = false; // the nozzle has clicked off
    float squeeze = 0.0f; // seconds the trigger has been held (the flow ramps up)
    float lastTap = -10.0f; // game time of the last E press (double tap latches)
    std::string message; // the screen's line ("Lift nozzle", "Remove nozzle: wrong fuel")
};

struct RefuelInput {
    bool interact = false;     // E pressed
    bool interactHeld = false; // E held
    int browse = 0;            // N -1 / M +1
    bool back = false;         // Backspace: walk away from the screen
};

struct RefuelEvent {
    enum class Kind : uint8_t {
        Beep,      // a key on the pump's pad
        Lift,      // the nozzle out of its holster
        CapOff, CapOn,
        Start,     // the trigger squeezed: flow
        Shutoff,   // the clunk: full (or the prepay reached)
        Hang,      // the nozzle back in its holster
        Receipt,   // the printer
        Breakaway, // driven off with the nozzle in: the hose's coupling parts
        DriveOff,  // drove off without paying (Gas & Go)
        Paid       // money changed hands at the counter
    };
    Kind kind = Kind::Beep;
    glm::vec3 at{0.0f};
};

class Refuel {
public:
    FuelTanks tanks;

    // Once a frame, before the simulation steps: what the player's car can
    // give (multiply the drive throttle by it).
    float throttleFactor(const Simulation& sim) const;
    // After the simulation steps: the player's car burns what it used; the
    // pump does its work; the counter takes prepays. dt in game seconds.
    void update(Simulation& sim, PlaceSystem& places, const RefuelInput& in, float dt);

    // E, N/M and Backspace are ours (near a pump or its screen, or at a counter with something to sell).
    bool keysTaken() const { return m_keys; }
    const std::string& prompt() const { return m_prompt; }
    const PumpSession& session() const { return m_s; }
    // The pump's flow and what it says on its screen, for the view.
    float flowGpm() const { return m_flow; }
    int day() const { return m_day; }

    // The hose while it's out of its holster: from its post on the dispenser to the nozzle (world).
    bool hoseOut() const { return m_s.stage == PumpStage::Carry || m_s.stage == PumpStage::Pumping; }
    glm::vec3 hosePost() const { return m_post; }
    glm::vec3 nozzle() const { return m_nozzle; }
    glm::vec3 nozzleDir() const { return m_nozzleDir; } // which way the spout points
    // The player's car's tank (for the gauge), or nullptr.
    const Tank* playerTank(const Simulation& sim) const;
    // The last car's tank while on foot (the pump's screen shows it), or nullptr.
    const Tank* carTank(const Simulation& sim, uint32_t* id = nullptr) const;
    // The kiosk counter (the mini-mart, shops/MiniMart, runs it): where the
    // customer stands; a prepay waiting for pump N here (-1: none), a Gas & Go
    // bill owed here; paying them.
    static glm::vec3 counterPoint(const World& world, const FuelSite& site);
    int prepayPump(int site) const;
    float owedAt(int site) const;
    bool payOwed(PlaceSystem& places, const glm::vec3& at);
    bool prepay(PlaceSystem& places, float amount, const glm::vec3& at); // amount 0 = fill (a $100 hold)
    // Gas cans: each holds this many gallons of regular (bought filled at the counter).
    void addCan(float gallons) { m_cans.push_back(gallons); }
    const std::vector<float>& cans() const { return m_cans; }
    bool pouring() const { return m_pouring; }
    static constexpr int kPrepayChoices = 5; // $10 $20 $40 $60 Fill
    static float prepayAmount(int pick);     // 0 = fill (a $100 hold)
    // Brief text the HUD shows for a moment ("Filled: 9.412 gal  $37.07").
    const std::string& toast() const { return m_toast; }
    float toastAge() const { return m_toastAge; }

    std::vector<RefuelEvent> takeEvents()
    {
        std::vector<RefuelEvent> out;
        out.swap(m_events);
        return out;
    }

    // The pump runs this many times faster than real (1 = real time: a 12-gallon fill takes 72 s).
    float timeScale = 4.0f;
    // Saving: the last car's tank and the day counter.
    void save(std::ostream& out, const Simulation& sim) const;
    bool loadLine(const std::string& line);

    // Tests and the dev menu: put the player's last car's tank at `fraction`.
    void setLastCarFuel(Simulation& sim, float fraction);
    // Where a hose would reach to on a pump's face (world) and where you stand at it.
    static glm::vec3 hosePostOf(const World& world, const FuelSite& site, int pump, int side);
    static glm::vec3 standPointOf(const World& world, const FuelSite& site, int pump, int side);
    static glm::vec3 fillerOf(const Car& car, const TankSpec& spec);
    static constexpr float kHoseReach = 3.6f;
    // Tests and shots: park a car of `model` in the lane on `side` of a pump, its
    // filler toward the pump, the player on foot at the pump's face (it becomes
    // their last car). Returns the car, or nullptr.
    static Car* parkAtPump(Simulation& sim, int site, int pump, int side, int model);

private:
    void stepDriving(Simulation& sim, float dt);
    void stepPump(Simulation& sim, PlaceSystem& places, const RefuelInput& in, float dt);
    void stepCan(Simulation& sim, const RefuelInput& in, float dt);
    void finishSale(Simulation& sim, PlaceSystem& places);
    void charge(PlaceSystem& places, float dollars);
    void refund(PlaceSystem& places, float dollars);
    void say(const std::string& toast);
    Car* lastCar(Simulation& sim) const;
    void event(RefuelEvent::Kind k, const glm::vec3& at) { m_events.push_back({k, at}); }

    PumpSession m_s;
    std::vector<RefuelEvent> m_events;
    std::string m_prompt, m_toast;
    float m_toastAge = 100.0f;
    bool m_keys = false;
    float m_flow = 0.0f;
    float m_cents = 0.0f; // what's owed but not yet a whole dollar (the wallet keeps whole dollars)
    glm::vec3 m_post{0.0f}, m_nozzle{0.0f}, m_nozzleDir{0.0f, -1.0f, 0.0f};
    // A prepay waiting at a pump (made at the counter).
    int m_prepaidSite = -1, m_prepaidPump = -1;
    float m_prepaid = 0.0f;
    // The counter's menu.
    std::vector<float> m_cans;
    float m_voidRefund = 0.0f;
    bool m_pouring = false;
    // Gas & Go: owed after pumping.
    float m_owed = 0.0f;
    int m_owedSite = -1;
    // The calendar: days roll over when the hour wraps.
    int m_day = 0;
    float m_lastHour = -1.0f;
    uint32_t m_drivenCar = 0; // the car the player was in last frame (the breakaway)
};

} // namespace sandbox::fuel
