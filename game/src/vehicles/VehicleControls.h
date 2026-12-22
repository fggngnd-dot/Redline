#pragma once
// What a driver can switch and work in a vehicle (the vehicle controls menu,
// ui/VehicleMenu.h, and the direct keys): the engine, the lights, signals and
// hazards, the windows, trunk, hood and roof, the interior light, the locks,
// sirens, cruise control, and on other kinds of vehicle the anchor, the
// landing gear, flaps, rotors and the rest.
//
// Pure simulation like Cars.h: no drawing, no sound. Every switch behaves the
// way the real one does: signals blink at 85 a minute and cancel themselves
// when the wheel comes back from a turn, a tap gives a three-blink lane
// change, a convertible's roof only moves with the engine running at walking
// pace or less, a window takes a few seconds to roll, automatic headlights
// wait out a tree's shadow before switching. What the vehicle can do comes
// from its Capabilities (a sedan has no siren, a pickup has a tailgate).
//
// Each step reports what happened (relay ticks, motor runs, latches) as
// ControlEvents for the sound and the HUD.

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::vehicles {

// What a vehicle has (bits). The vehicle's design fills these in.
enum Capability : uint64_t {
    kHasEngine = 1ull << 0,      // an engine to start and stop (not a bicycle, not a canoe)
    kHeadlights = 1ull << 1,
    kHighBeams = 1ull << 2,
    kSignals = 1ull << 3,        // turn signals and hazards
    kWindows = 1ull << 4,        // power windows
    kTrunk = 1ull << 5,          // a trunk lid or a hatch
    kTailgate = 1ull << 6,       // a pickup's tailgate (in place of the trunk)
    kHood = 1ull << 7,
    kConvertible = 1ull << 8,    // a folding roof
    kInteriorLight = 1ull << 9,
    kLocks = 1ull << 10,         // central locking and an alarm
    kSiren = 1ull << 11,         // lights and siren (police, ambulance, fire)
    kBeacons = 1ull << 12,       // amber beacons (tow trucks, city trucks): no siren
    kNitrous = 1ull << 13,
    kTowWheelLift = 1ull << 14,  // a wrecker's wheel-lift yoke
    kTowFlatbed = 1ull << 15,    // a rollback's tilting bed and winch
    kWinch = 1ull << 16,         // a front winch (4x4s, recovery trucks)
    kCruise = 1ull << 17,
    kElectric = 1ull << 18,      // no engine noise, "ready" instead of cranking, a charge port
    kAnchor = 1ull << 19,        // boats
    kNavLights = 1ull << 20,     // boats and aircraft: red, green and white running lights
    kUnderglow = 1ull << 21,
    kBilgePump = 1ull << 22,
    kTrim = 1ull << 23,          // a boat's trim tabs / outboard trim
    kLandingGear = 1ull << 24,   // retractable gear
    kFlaps = 1ull << 25,
    kRotor = 1ull << 26,         // helicopters: rotor run-up and rotor brake
    kAutopilot = 1ull << 27,
    kStrobes = 1ull << 28,       // aircraft strobes and beacon
    kLandingLights = 1ull << 29,
    kSearchlight = 1ull << 30,
    kCargoRamp = 1ull << 31,     // a rear ramp (heavy-lift helicopters, cargo planes)
    kBallast = 1ull << 32,       // an airship's ballonets and ballast
    kKickstand = 1ull << 33,     // two wheels
    kHoist = 1ull << 34,         // a rescue hoist (helicopters)
    kParkingBrake = 1ull << 35,
    kAirHorn = 1ull << 36,       // trucks and fire engines
    kRearDoors = 1ull << 37,     // a van's back doors, a hopper, a load's covers (in place of the trunk; Workings)
    kEquipment = 1ull << 38,     // what a service vehicle works: a mast, a plow, an awning (Workings)
};
using Capabilities = uint64_t;

// What a service vehicle's back doors and equipment are called, and how long they take (kRearDoors, kEquipment).
struct Workings {
    const char* rear = "Rear doors";
    float rearSeconds = 2.0f;
    const char* gear = "Equipment";
    const char* in = "Stowed";     // its state in ...
    const char* out = "Out";       // ... and out
    const char* putOut = "PUT OUT"; // what the tile does then
    const char* putIn = "STOW";
    float gearSeconds = 4.0f;
    bool powered = true;           // runs off the engine
    bool moving = false;           // may be worked on the move (a plow, a sweeper's brooms)
};

// The kinds of vehicle the menu knows how to lay out.
enum class VehicleClass { Car, Bike, Boat, Plane, Helicopter, Airship };

enum class EngineState { Off, Cranking, Running, Stalled };
enum class LightMode { Auto, On, Off };
enum class SirenMode { Off, LightsOnly, Wail, Yelp, Phaser };
enum class InteriorMode { Door, On, Off };

// A switch someone works (menu tile, key, or an AI driver).
enum class Command {
    EngineToggle,
    EngineStart,
    EngineStop,
    LightsCycle,       // Auto -> On -> Off -> Auto
    HighBeamToggle,
    SignalLeft,        // a full click of the stalk: on until the wheel comes back (or pressed again)
    SignalRight,
    LaneChangeLeft,    // a light tap: three blinks
    LaneChangeRight,
    SignalCancel,
    HazardsToggle,
    WindowsToggle,     // all of them
    WindowDriverToggle,
    TrunkToggle,       // trunk, hatch or tailgate
    HoodToggle,
    RoofToggle,
    InteriorCycle,     // Door -> On -> Off
    LocksToggle,
    SirenToggle,       // Off <-> the last tone (lights and siren)
    SirenLightsOnly,   // lights without the siren
    SirenNextTone,     // Wail -> Yelp -> Phaser
    CruiseToggle,
    NitrousToggle,     // arm / disarm the bottle
    LeaveRunning,      // getting out: keep the engine on
    // Boats
    AnchorToggle,
    NavLightsToggle,
    UnderglowToggle,
    BilgeToggle,
    TrimUp,
    TrimDown,
    // Aircraft
    GearToggle,
    FlapsDown,         // one stage
    FlapsUp,
    AutopilotToggle,
    StrobesToggle,
    LandingLightsToggle,
    SearchlightToggle,
    CargoRampToggle,
    RotorBrakeToggle,
    BallastDrop,
    ParkingBrakeToggle,
    BedToggle,         // a rollback's bed: slides back and tips its tail to the road, or stows
    EquipmentToggle,   // a service vehicle's equipment out, or stowed
    Count
};

// Things that happened this step (sounds, the HUD's notes).
enum class EventKind {
    RelayOn, RelayOff,          // the flasher's tick and tock
    StalkClick, StalkCancel,    // the stalk clicked into place / sprang back
    SwitchClick,                // a dash button
    StarterStart, StarterCatch, StarterFail, EngineOff, ElectricReady,
    WindowMotor, WindowStop,    // a window started / reached its stop (value = which)
    LatchOpen, LatchClose,      // trunk, hood or tailgate (value: 0 trunk, 1 hood)
    RoofMotor, RoofLatched,
    LockClunk, UnlockClunk, AlarmChirp,
    SirenTone,                  // value = the new SirenMode
    Refused,                    // a switch that can't work now (text says why)
    AnchorDown, AnchorUp,
    GearMotor, GearLocked,
    FlapMotor,
    RampMotor,
};

struct ControlEvent {
    EventKind kind;
    int value = 0;
    std::string text; // for Refused: why
};

// What the vehicle is doing this step (filled in by whoever owns it).
struct ControlStepInput {
    float dt = 1.0f / 60.0f;
    float speed = 0.0f;        // m/s, the vehicle's speed over the ground
    float steer = 0.0f;        // -1..1, the wheel (for self-cancelling signals)
    bool reversing = false;
    bool driverIn = false;     // someone at the wheel
    bool playerDriving = false;
    float ambientLight = 1.0f; // 0 night .. 1 noon (the sun on the sensor)
    bool covered = false;      // under a roof: a tunnel, a garage, an overpass
    bool heavyRain = false;
    float engineHealth = 1.0f; // 0 wrecked .. 1 new: a damaged engine cranks long and may not catch
    bool fuel = true;          // there is fuel (or charge)
    bool coldStart = false;    // the engine hasn't run for a while in the cold
    float waterDepth = 0.0f;   // boats: the water under the keel (m)
    bool onGround = true;      // aircraft: weight on the wheels
    uint32_t seed = 1;         // for the engine's luck when starting
};

// The status of one switch, for the menu.
struct TileState {
    Command command = Command::Count;
    const char* icon = "";     // a short icon name (VehicleMenu draws it)
    std::string label;         // "Windows"
    std::string state;         // "Open", "Auto", "2 of 4 open"
    std::string action;        // what pressing it does now: "ROLL UP"
    bool enabled = true;
    std::string reason;        // why not, when not enabled: "Stop the car first"
    bool on = false;           // lit up (on, open, armed)
};

class VehicleControls {
public:
    static constexpr float kFlashPeriod = 60.0f / 85.0f; // 85 flashes a minute (FMVSS 108 allows 60-120)
    static constexpr float kWindowSeconds = 3.4f;         // one window, top to bottom
    static constexpr float kTrunkSeconds = 1.2f;
    static constexpr float kHoodSeconds = 1.0f;
    static constexpr float kBedSeconds = 14.0f; // (a real one takes about 20)
    static constexpr float kRoofMaxSpeed = 10.0f / 3.6f;  // 10 km/h, the way real power tops are limited
    static constexpr float kLidMaxSpeed = 5.0f / 3.6f;    // trunk and hood: only nearly stopped
    static constexpr float kSelfCancelSteer = 0.35f;      // about 30 degrees of wheel, then back toward centre
    static constexpr int kMaxFlapStage = 4;

    VehicleControls() = default;
    VehicleControls(VehicleClass cls, Capabilities caps, int windows = 4, float roofSeconds = 14.0f);

    void setWorkings(const Workings& w) { m_workings = w; }

    VehicleClass vehicleClass() const { return m_class; }
    Capabilities capabilities() const { return m_caps; }
    bool has(Capability c) const { return (m_caps & c) != 0; }

    // Works a switch. Returns false (and reports a Refused event) when it can't work now.
    bool command(Command c);
    // Moves everything on by one step; motors run, the flasher ticks, the engine catches.
    void step(const ControlStepInput& in);
    // What happened since the last call.
    std::vector<ControlEvent> takeEvents();
    const std::vector<ControlEvent>& events() const { return m_events; }

    // Engine.
    EngineState engine() const { return m_engine; }
    bool engineRunning() const { return m_engine == EngineState::Running; }
    bool leaveRunning() const { return m_leaveRunning; }
    // Getting out: the engine goes off unless LeaveRunning was asked for (call once as they leave).
    void driverLeft();
    // Someone gets in (the engine of a car left running keeps running).
    void driverEntered();
    // Starts it at once (a traffic car, a car someone was already driving).
    void setRunning(bool on);

    // Lights.
    LightMode lightMode() const { return m_lightMode; }
    bool headlightsOn() const { return m_headlightsLit; } // what the lamps are doing now (auto worked out)
    bool highBeam() const { return m_highBeam && m_headlightsLit; }
    void setHighBeamFlash(bool held) { m_flashHeld = held; } // hold to flash the high beams (works with them off)
    bool flashing() const { return m_flashHeld; }
    bool parkingLamps() const;                            // engine off, lights on: just the parking lamps
    // Signals: is each side's lamp lit right now (they blink).
    bool leftLit() const { return m_flasherOn && (m_signal < 0 || m_hazards); }
    bool rightLit() const { return m_flasherOn && (m_signal > 0 || m_hazards); }
    int signal() const { return m_signal; } // -1 left, 0 none, +1 right
    bool hazards() const { return m_hazards; }
    bool interiorLit() const { return m_interiorLit; }
    InteriorMode interiorMode() const { return m_interior; }
    // A door opened or closed (for the interior light's door mode).
    void setDoorOpen(bool open) { m_doorOpen = open; }

    // Body.
    // Each window 0 = shut .. 1 = all the way down.
    float window(int i) const { return (i >= 0 && i < int(m_windows.size())) ? m_windows[size_t(i)] : 0.0f; }
    int windowCount() const { return int(m_windows.size()); }
    float windowsOpen() const; // the share open, 0..1
    float trunk() const { return m_trunk; } // 0 shut .. 1 open (or the tailgate down)
    float hood() const { return m_hood; }
    float bed() const { return m_bed; } // a rollback's: 0 stowed .. 1 slid back, its tail on the road
    float equipment() const { return m_equipment; } // 0 stowed .. 1 out
    float roof() const { return m_roof; }   // 0 up .. 1 folded away
    // Electric motors running right now: windows on their way, the roof moving (for the sound).
    int windowMotorsRunning() const;
    bool roofMotorRunning() const { return m_roofRunning; }
    bool locked() const { return m_locked; }

    // Emergency vehicles.
    SirenMode siren() const { return m_siren; }
    bool emergencyLights() const { return m_siren != SirenMode::Off; }
    bool sirenSounding() const { return m_siren == SirenMode::Wail || m_siren == SirenMode::Yelp || m_siren == SirenMode::Phaser; }
    bool beacons() const { return m_beacons; }

    // Cruise control: holding this speed (m/s), 0 = off.
    float cruiseSpeed() const { return m_cruise; }
    // The driver braked or the car hit something: cruise lets go.
    void cancelCruise() { m_cruise = 0.0f; }
    bool nitrousArmed() const { return m_nitrousArmed; }

    // Boats.
    bool anchored() const { return m_anchored; }
    bool navLights() const { return m_navLights; }
    bool underglow() const { return m_underglow; }
    bool bilge() const { return m_bilge; }
    int trim() const { return m_trim; } // -2 bow down .. +3 bow up
    // Aircraft.
    float gear() const { return m_gear; } // 0 up .. 1 down and locked
    bool gearDown() const { return m_gearTarget; }
    int flaps() const { return m_flapTarget; } // stage asked for
    float flapPosition() const { return m_flaps; } // 0..kMaxFlapStage, where they are (they move)
    bool autopilot() const { return m_autopilot; }
    bool strobes() const { return m_strobes; }
    bool landingLights() const { return m_landingLights; }
    bool searchlight() const { return m_searchlight; }
    float cargoRamp() const { return m_ramp; }
    bool rotorBrake() const { return m_rotorBrake; }
    int ballastLeft() const { return m_ballast; }
    bool parkingBrake() const { return m_parkingBrake; }

    // The switches this vehicle has for a menu page, in the order shown.
    // page: 0 the vehicle's own page (Vehicle, Boat or Aircraft), 1 Drive.
    std::vector<TileState> tiles(int page, const ControlStepInput& now) const;
    // Whether a switch can work right now; `why` gets the reason when not.
    bool allowed(Command c, const ControlStepInput& now, std::string* why = nullptr) const;

    // Save / load ("vc ..." line fields).
    std::string save() const;
    void load(const std::string& line);

private:
    void refuse(const std::string& why);
    bool m_roofRunning = false;
    void emit(EventKind k, int value = 0) { m_events.push_back({k, value, {}}); }

    VehicleClass m_class = VehicleClass::Car;
    Capabilities m_caps = 0;
    ControlStepInput m_last; // the last step's input (commands check speed against it)
    std::vector<ControlEvent> m_events;

    EngineState m_engine = EngineState::Off;
    float m_crank = 0.0f, m_crankNeeds = 0.8f;
    bool m_crankFails = false;
    bool m_leaveRunning = false;
    float m_engineOffDelay = -1.0f;

    LightMode m_lightMode = LightMode::Auto;
    bool m_highBeam = false, m_flashHeld = false, m_headlightsLit = false;
    float m_autoTimer = 0.0f; // how long the light has been past the switching level
    int m_signal = 0;
    int m_laneBlinks = 0;     // lane change: blinks left (0 = a full signal)
    bool m_signalArmed = false; // the wheel has turned far enough to cancel on the way back
    bool m_hazards = false;
    bool m_flasherOn = false;
    float m_flasher = 0.0f;   // time into the flash cycle
    InteriorMode m_interior = InteriorMode::Door;
    bool m_interiorLit = false, m_doorOpen = false;

    std::vector<float> m_windows;
    std::vector<int> m_windowTarget; // 0 up, 1 down
    float m_trunk = 0.0f, m_hood = 0.0f, m_roof = 0.0f, m_bed = 0.0f, m_equipment = 0.0f;
    bool m_trunkOpen = false, m_hoodOpen = false, m_roofDown = false, m_bedOut = false, m_equipmentOut = false;
    Workings m_workings;
    float m_roofSeconds = 14.0f;
    bool m_roofMoving = false;
    bool m_locked = false;

    SirenMode m_siren = SirenMode::Off, m_lastTone = SirenMode::Wail;
    bool m_beacons = false;
    float m_cruise = 0.0f;
    bool m_nitrousArmed = false;

    bool m_anchored = false, m_navLights = false, m_underglow = false, m_bilge = false;
    int m_trim = 0;
    float m_gear = 1.0f;
    bool m_gearTarget = true;
    float m_flaps = 0.0f;
    int m_flapTarget = 0;
    bool m_autopilot = false, m_strobes = false, m_landingLights = false, m_searchlight = false;
    float m_ramp = 0.0f;
    bool m_rampOpen = false, m_rotorBrake = true, m_parkingBrake = false;
    int m_ballast = 4;
};

// Where a vehicle's signals, hazards and lamps show on its lamp flags (the car
// shader's instance bits; see main.cpp's car drawing).
// (cars use 1, 2, 4, 8, 4096 and bits 13-15 already: these start at bit 16.)
constexpr int kLampSignalLeft = 65536, kLampSignalRight = 131072, kLampHighBeam = 262144, kLampInterior = 524288;
constexpr int kLampSignallingLeft = 1048576, kLampSignallingRight = 2097152; // signalling at all (lit or dark this moment)
int lampBits(const VehicleControls& c);

const char* commandName(Command c);
const char* engineStateName(EngineState s);
const char* sirenName(SirenMode m);

} // namespace sandbox::vehicles
