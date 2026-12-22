// Headless checks of the vehicle controls (VC1):
//
//   * signals: 85 flashes a minute at half duty, the relay ticks on each
//     change, a turn past ~30 degrees and back cancels them (a small wiggle
//     doesn't), a lane change blinks exactly three times, hazards override;
//   * headlights: Auto comes on at dusk after its wait and not on a passing
//     shadow, goes off only well above (hysteresis), faster into a tunnel;
//     On stays lit with the engine off; high beams need the lamps on, the
//     flash works with them off;
//   * the engine: the starter cranks then catches, a wreck can fail, no
//     fuel stalls, electric cars are just ready; leaving it running only on
//     the second press, otherwise it goes off as the driver leaves;
//   * the body: windows take their time and stop one by one, the roof only
//     moves stopped with the engine on and pauses when you drive off, the
//     trunk only opens stopped and slams shut;
//   * the menu: the right tiles for a sedan, a pickup, a police car, a tow
//     truck, a convertible; refusals say why; the pages; save and load;
//   * keys: a shared key only clashes where both actions are used;
//   * the sounds: every switch sound is a real recording that loads, and
//     the switches are muffled from outside.
//
// Run RedlineVehicleControlsChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "Cars.h"
#include "ui/Controls.h"
#include "ui/VehicleMenu.h"
#include "vehicles/VehicleAudio.h"
#include "vehicles/VehicleControls.h"

#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
int g_failed = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("[%s] %s (%g)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failed;
}

using namespace sandbox::vehicles;

constexpr float kDt = 1.0f / 60.0f;

ControlStepInput driving(float speed = 0.0f, float steer = 0.0f)
{
    ControlStepInput in;
    in.dt = kDt;
    in.speed = speed;
    in.steer = steer;
    in.driverIn = true;
    in.playerDriving = true;
    in.ambientLight = 1.0f;
    return in;
}

int countEvents(VehicleControls& vc, EventKind k)
{
    int n = 0;
    for (const auto& e : vc.takeEvents())
        n += e.kind == k ? 1 : 0;
    return n;
}

// Steps `seconds` with the same input; counts how often the left lamp lights.
struct Run {
    int relayOn = 0, relayOff = 0, leftOnsets = 0, rightOnsets = 0;
    float leftLitSeconds = 0.0f;
    std::vector<ControlEvent> events;
};
Run step(VehicleControls& vc, const ControlStepInput& in, float seconds)
{
    Run r;
    bool wasL = vc.leftLit(), wasR = vc.rightLit();
    for (float t = 0.0f; t < seconds - 1e-4f; t += in.dt) {
        vc.step(in);
        for (const auto& e : vc.takeEvents()) {
            r.relayOn += e.kind == EventKind::RelayOn;
            r.relayOff += e.kind == EventKind::RelayOff;
            r.events.push_back(e);
        }
        r.leftOnsets += vc.leftLit() && !wasL;
        r.rightOnsets += vc.rightLit() && !wasR;
        r.leftLitSeconds += vc.leftLit() ? in.dt : 0.0f;
        wasL = vc.leftLit();
        wasR = vc.rightLit();
    }
    return r;
}

bool has(const std::vector<ControlEvent>& ev, EventKind k)
{
    return std::any_of(ev.begin(), ev.end(), [&](const ControlEvent& e) { return e.kind == k; });
}

VehicleControls sedan()
{
    VehicleControls vc(VehicleClass::Car,
                       kHasEngine | kHeadlights | kHighBeams | kSignals | kWindows | kTrunk | kHood | kInteriorLight | kLocks | kCruise | kParkingBrake,
                       4);
    vc.setRunning(true);
    vc.step(driving());
    vc.takeEvents();
    return vc;
}

const TileState* tile(const std::vector<TileState>& tiles, Command c)
{
    for (const auto& t : tiles)
        if (t.command == c)
            return &t;
    return nullptr;
}

void signals()
{
    VehicleControls vc = sedan();
    vc.command(Command::SignalLeft);
    vc.takeEvents();
    Run r = step(vc, driving(8.0f), 60.0f);
    check(std::abs(r.leftOnsets - 85) <= 1, "left signal flashes 85 times a minute", r.leftOnsets);
    check(r.rightOnsets == 0, "only the left side flashes", r.rightOnsets);
    check(std::abs(r.leftLitSeconds / 60.0f - 0.5f) < 0.02f, "half on, half off (FMVSS 108: 30-75%)", r.leftLitSeconds / 60.0f);
    check(std::abs(r.relayOn - r.leftOnsets) <= 1 && std::abs(r.relayOff - r.relayOn) <= 1, "the relay ticks and tocks with each flash", r.relayOn);

    // A small wiggle of the wheel keeps it on; a real turn and back cancels it.
    step(vc, driving(8.0f, -0.2f), 1.0f);
    step(vc, driving(8.0f, 0.0f), 1.0f);
    check(vc.signal() == -1, "a small wiggle doesn't cancel the signal", vc.signal());
    step(vc, driving(8.0f, 0.3f), 1.0f); // turning the other way doesn't arm it either
    step(vc, driving(8.0f, 0.0f), 0.5f);
    check(vc.signal() == -1, "steering the other way doesn't cancel it", vc.signal());
    step(vc, driving(6.0f, -0.6f), 2.0f);
    check(vc.signal() == -1, "still on through the turn", vc.signal());
    r = step(vc, driving(6.0f, -0.02f), 0.5f);
    check(vc.signal() == 0 && has(r.events, EventKind::StalkCancel), "the stalk springs off as the wheel comes back", vc.signal());

    // Pressing the same side again turns it off; the other side swaps.
    vc.command(Command::SignalRight);
    vc.command(Command::SignalLeft);
    check(vc.signal() == -1, "the other side swaps the signal over", vc.signal());
    vc.command(Command::SignalLeft);
    check(vc.signal() == 0, "the same side again turns it off", vc.signal());

    // Lane change: exactly three blinks then off, with the wheel never turned.
    vc.command(Command::LaneChangeRight);
    vc.takeEvents();
    r = step(vc, driving(20.0f), 5.0f);
    check(r.rightOnsets == 3, "a lane change blinks three times", r.rightOnsets);
    check(vc.signal() == 0, "then stops by itself", vc.signal());

    // Hazards: both sides together, in step, and the signal waits underneath.
    vc.command(Command::HazardsToggle);
    r = step(vc, driving(0.0f), 10.0f);
    check(r.leftOnsets == r.rightOnsets && r.leftOnsets >= 13, "hazards flash both sides together", r.leftOnsets);
    vc.command(Command::HazardsToggle);
    step(vc, driving(0.0f), 1.0f);
    check(!vc.leftLit() && !vc.rightLit(), "hazards off: dark", 0);
}

void headlights()
{
    VehicleControls vc = sedan();
    check(vc.lightMode() == LightMode::Auto, "lights start on Auto", int(vc.lightMode()));
    ControlStepInput in = driving(10.0f);
    in.ambientLight = 0.9f;
    step(vc, in, 5.0f);
    check(!vc.headlightsOn(), "Auto: off in daylight", 0);
    in.ambientLight = 0.1f; // a bridge's shadow for one second: they stay off
    step(vc, in, 1.0f);
    in.ambientLight = 0.9f;
    step(vc, in, 1.0f);
    check(!vc.headlightsOn(), "Auto: a passing shadow doesn't switch them on", 0);
    in.ambientLight = 0.15f;
    step(vc, in, 2.0f);
    check(!vc.headlightsOn(), "Auto: dusk waits a moment first", 0);
    step(vc, in, 1.5f);
    check(vc.headlightsOn(), "Auto: on at dusk after the wait", 0);
    in.ambientLight = 0.26f; // between the two levels: stays on
    step(vc, in, 10.0f);
    check(vc.headlightsOn(), "Auto: stays on in between (hysteresis)", 0);
    in.ambientLight = 0.6f;
    step(vc, in, 4.0f);
    check(!vc.headlightsOn(), "Auto: off again in daylight", 0);
    in.covered = true;
    step(vc, in, 1.0f);
    check(vc.headlightsOn(), "Auto: on within a second into a tunnel", 0);
    in.covered = false;

    // The switch's positions in turn: Automatic, Off, Low, High, Automatic.
    vc.command(Command::LightsCycle); // Off
    step(vc, in, 0.1f);
    check(vc.lightMode() == LightMode::Off && !vc.headlightsOn(), "Automatic -> Off: dark", 0);
    vc.setHighBeamFlash(true);
    step(vc, in, 0.1f);
    check((lampBits(vc) & kLampHighBeam) != 0, "flashing the high beams works with the lights off", int(lampBits(vc)));
    vc.setHighBeamFlash(false);
    vc.command(Command::LightsCycle); // Low
    step(vc, in, 0.1f);
    check(vc.lightMode() == LightMode::On && vc.headlightsOn() && !vc.highBeam(), "Off -> Low: lit in daylight", 0);
    const auto lightTiles = vc.tiles(0, in); // kept: tile() points into it
    const TileState* lt = tile(lightTiles, Command::LightsCycle);
    check(lt && lt->state == "Low" && lt->action == "TURN ON - HIGH", "the tile says Low, next TURN ON - HIGH", 0);
    vc.command(Command::LightsCycle); // High
    step(vc, in, 0.1f);
    check(vc.highBeam() && (lampBits(vc) & kLampHighBeam), "Low -> High: high beams", int(lampBits(vc)));
    vc.command(Command::HighBeamToggle); // the stalk pulled back: low again
    step(vc, in, 0.1f);
    check(!vc.highBeam() && vc.headlightsOn(), "the high-beam stalk drops back to low", 0);
    vc.command(Command::HighBeamToggle);
    vc.command(Command::LightsCycle); // Automatic
    step(vc, in, 0.1f);
    check(vc.lightMode() == LightMode::Auto && !vc.highBeam(), "High -> Automatic", int(vc.lightMode()));
    vc.command(Command::LightsCycle); // Off
    vc.command(Command::LightsCycle); // Low
    vc.command(Command::EngineStop);
    in.speed = 0.0f;
    step(vc, in, 1.0f);
    check(vc.headlightsOn(), "lights left On stay lit with the engine off", 0);

    // The lamp bits stay clear of the cars' own (head, brake, reverse, grime...).
    check((kLampSignalLeft | kLampSignalRight | kLampHighBeam | kLampInterior | kLampSignallingLeft | kLampSignallingRight) >= 65536 &&
              ((kLampSignalLeft | kLampSignalRight | kLampHighBeam | kLampInterior | kLampSignallingLeft | kLampSignallingRight) & 0xFFFF) == 0,
          "lamp flags live above bit 15", kLampSignalLeft);
}

void engine()
{
    VehicleControls vc(VehicleClass::Car, kHasEngine | kHeadlights | kSignals, 2);
    ControlStepInput in = driving();
    in.seed = 11;
    vc.step(in);
    check(!vc.engineRunning(), "a parked car starts off", int(vc.engine()));
    vc.command(Command::EngineStart);
    Run r = step(vc, in, 0.2f);
    check(vc.engine() == EngineState::Cranking, "the starter turns it over first", int(vc.engine()));
    r = step(vc, in, 2.5f);
    check(vc.engineRunning() && has(r.events, EventKind::StarterCatch), "a healthy engine catches within 2.5 s", int(vc.engine()));

    // A wreck: long cranks, and some never catch.
    int fails = 0;
    float longest = 0.0f;
    for (uint32_t seed = 1; seed <= 40; ++seed) {
        VehicleControls w(VehicleClass::Car, kHasEngine, 2);
        ControlStepInput wi = driving();
        wi.engineHealth = 0.1f;
        wi.seed = seed;
        w.step(wi);
        w.command(Command::EngineStart);
        float t = 0.0f;
        while (w.engine() == EngineState::Cranking && t < 10.0f) {
            w.step(wi);
            t += kDt;
        }
        fails += w.engine() == EngineState::Stalled;
        longest = std::max(longest, t);
    }
    check(fails > 0 && fails < 40, "a wrecked engine sometimes won't catch", fails);
    check(longest > 1.6f, "and cranks longer", longest);

    // No fuel: it cranks and dies.
    VehicleControls dry(VehicleClass::Car, kHasEngine, 2);
    ControlStepInput di = driving();
    di.fuel = false;
    dry.step(di);
    dry.command(Command::EngineStart);
    r = step(dry, di, 4.0f);
    check(!dry.engineRunning() && has(r.events, EventKind::StarterFail), "no fuel: the starter can't catch", int(dry.engine()));

    // Electric: just ready, no starter.
    VehicleControls ev(VehicleClass::Car, kHasEngine | kElectric, 4);
    ev.step(driving());
    ev.command(Command::EngineStart);
    check(ev.engineRunning() && has(ev.takeEvents(), EventKind::ElectricReady), "an electric car is simply ready", int(ev.engine()));

    // Getting out: off by default, left running with the second press.
    ControlStepInput out = driving();
    out.driverIn = false;
    out.playerDriving = false;
    vc.driverLeft();
    r = step(vc, out, 1.0f);
    check(!vc.engineRunning() && has(r.events, EventKind::EngineOff), "getting out turns the engine off", int(vc.engine()));
    vc.setRunning(true);
    vc.driverLeft();
    step(vc, out, 0.2f);
    vc.command(Command::LeaveRunning);
    step(vc, out, 30.0f);
    check(vc.engineRunning() && vc.leaveRunning(), "double-tap exit leaves it running", int(vc.engine()));
    vc.driverEntered();
    vc.driverLeft();
    step(vc, out, 0.7f);
    vc.command(Command::LeaveRunning); // too late: the key's already out
    step(vc, out, 0.5f);
    check(!vc.engineRunning(), "a second press after the window is too late", int(vc.engine()));
}

void body()
{
    VehicleControls vc = sedan();
    vc.command(Command::WindowsToggle);
    Run r = step(vc, driving(), 1.0f);
    check(vc.windowMotorsRunning() == 4 && vc.windowsOpen() > 0.2f && vc.windowsOpen() < 0.4f, "windows take their time", vc.windowsOpen());
    r = step(vc, driving(), 3.0f);
    int stops = 0;
    for (const auto& e : r.events)
        stops += e.kind == EventKind::WindowStop;
    check(vc.windowsOpen() > 0.99f && stops == 4 && vc.windowMotorsRunning() == 0, "all four down, each stopping on its own", stops);
    vc.command(Command::WindowDriverToggle);
    step(vc, driving(), 4.0f);
    check(vc.window(0) < 0.01f && vc.window(1) > 0.99f, "the driver's window alone", vc.window(0));
    vc.command(Command::WindowsToggle);
    step(vc, driving(), 4.0f);
    check(vc.windowsOpen() < 0.01f, "any down: the button puts them all up", vc.windowsOpen());

    // Trunk: only nearly stopped; it slams.
    vc.step(driving(12.0f));
    check(!vc.command(Command::TrunkToggle) && has(vc.takeEvents(), EventKind::Refused), "trunk won't open on the move", 0);
    vc.step(driving(0.0f));
    check(vc.command(Command::TrunkToggle), "trunk opens stopped", 0);
    step(vc, driving(), 1.5f);
    check(vc.trunk() > 0.99f, "trunk swings up", vc.trunk());
    vc.command(Command::TrunkToggle);
    r = step(vc, driving(), 1.5f);
    bool slam = false;
    for (const auto& e : r.events)
        slam = slam || (e.kind == EventKind::LatchClose && e.value == 10);
    check(vc.trunk() < 0.01f && slam, "trunk shuts with a slam", vc.trunk());

    // Convertible roof.
    VehicleControls cab(VehicleClass::Car, kHasEngine | kConvertible | kWindows | kTrunk, 2, 12.0f);
    cab.step(driving());
    std::string why;
    check(!cab.allowed(Command::RoofToggle, driving(), &why) && !why.empty(), "roof: needs the engine on (" + why + ")", 0);
    cab.setRunning(true);
    check(!cab.allowed(Command::RoofToggle, driving(15.0f), &why), "roof: not above 10 km/h (" + why + ")", 0);
    cab.step(driving());
    check(cab.command(Command::RoofToggle), "roof: starts stopped with the engine on", 0);
    step(cab, driving(), 4.0f);
    const float part = cab.roof();
    check(part > 0.25f && part < 0.4f && cab.roofMotorRunning(), "roof folds over about 12 s", part);
    step(cab, driving(8.0f), 2.0f); // driving off at 29 km/h: it stops where it is
    check(std::abs(cab.roof() - part) < 1e-4f && !cab.roofMotorRunning(), "roof pauses when you drive off", cab.roof());
    r = step(cab, driving(), 10.0f);
    check(cab.roof() > 0.999f && has(r.events, EventKind::RoofLatched), "then carries on when stopped and latches", cab.roof());
    VehicleControls sed = sedan();
    check(!sed.allowed(Command::RoofToggle, driving()), "a sedan has no roof switch", 0);
}

void tiles()
{
    const auto& cat = sandbox::carCatalogue();
    bool sawPolice = false, sawTow = false, sawPickup = false, sawCab = false, sawSedan = false;
    for (const sandbox::CarDesign& d : cat) {
        VehicleControls vc = sandbox::carControls(d);
        const auto page = vc.tiles(0, driving());
        const bool siren = tile(page, Command::SirenToggle) != nullptr;
        const bool trunk = tile(page, Command::TrunkToggle) != nullptr;
        if (d.livery == sandbox::Livery::Police && !sawPolice) {
            sawPolice = true;
            check(siren, "police car: siren tile (" + d.model + ")", 0);
        }
        if (vc.has(kTowFlatbed) && !sawTow) {
            sawTow = true;
            check(!trunk, "tow truck: no trunk tile (" + d.model + ")", 0);
            check(tile(page, Command::BedToggle) != nullptr, "tow truck: a tile for its bed", 0);
            vc.setRunning(true);
            vc.step(driving(12.0f));
            check(!vc.command(Command::BedToggle), "the bed won't move on the move", vc.bed());
            vc.step(driving());
            check(vc.command(Command::BedToggle), "the bed goes out stopped", 0);
            step(vc, driving(), VehicleControls::kBedSeconds * 0.5f);
            check(vc.bed() > 0.4f && vc.bed() < 0.6f, "it takes its time", vc.bed());
            step(vc, driving(), VehicleControls::kBedSeconds * 0.6f);
            check(vc.bed() == 1.0f, "all the way out", vc.bed());
            vc.command(Command::BedToggle);
            step(vc, driving(), VehicleControls::kBedSeconds * 1.1f);
            check(vc.bed() == 0.0f, "and stowed again", vc.bed());
        }
        if (vc.has(kEquipment)) {
            const TileState* gear = tile(page, Command::EquipmentToggle);
            check(gear && (tile(page, Command::TrunkToggle) != nullptr) == vc.has(kRearDoors), "service vehicle: tiles for its back doors and its equipment (" + d.model + ")", 0); // (a dump truck or a mixer has no back doors)
            vc.setRunning(true);
            vc.step(driving());
            check(vc.command(Command::EquipmentToggle), "its equipment goes out stopped (" + d.model + ")", 0);
            step(vc, driving(), 45.0f); // (a boom truck sets its legs and raises its crane in 40 s)
            check(vc.equipment() == 1.0f, "all the way (" + d.model + ")", vc.equipment());
            vc.command(Command::EquipmentToggle);
            step(vc, driving(), 45.0f);
            check(vc.equipment() == 0.0f, "and away again (" + d.model + ")", vc.equipment());
        }
        if (d.bed && !sawPickup) {
            sawPickup = true;
            const TileState* t = tile(page, Command::TrunkToggle);
            check(t && t->label.find("ailgate") != std::string::npos, "pickup: a tailgate (" + d.model + ")", 0);
        }
        if (d.convertible && !sawCab) {
            sawCab = true;
            check(tile(page, Command::RoofToggle) != nullptr, "convertible: roof tile (" + d.model + ")", 0);
        }
        if (!d.bed && !d.convertible && d.livery == sandbox::Livery::None && !sawSedan) {
            sawSedan = true;
            check(tile(page, Command::WindowsToggle) && tile(page, Command::HazardsToggle) && tile(page, Command::EngineToggle) && !siren,
                  "an ordinary car: windows, hazards, engine, no siren (" + d.model + ")", double(page.size()));
        }
        for (const auto& t : page)
            if (t.label.empty() || t.icon == nullptr || !*t.icon) {
                check(false, "every tile has a label and an icon (" + d.model + ")", 0);
                break;
            }
    }
    check(sawSedan && sawPolice && sawTow && sawPickup, "the catalogue has every kind checked", double(cat.size()));
    if (!sawCab)
        std::printf("[note] no convertible in the catalogue yet: roof tile checked on a made-up car only\n");

    // A refused tile says why, and the menu keeps it greyed.
    VehicleControls vc = sedan();
    const auto moving = vc.tiles(0, driving(15.0f));
    const TileState* t = tile(moving, Command::TrunkToggle);
    check(t && !t->enabled && !t->reason.empty(), "trunk tile greyed at speed with a reason (" + (t ? t->reason : "") + ")", 0);
    const auto drive = vc.tiles(1, driving(15.0f));
    check(tile(drive, Command::CruiseToggle) != nullptr, "Drive page: cruise control", double(drive.size()));

    // The menu's pages and items.
    sandbox::ui::VehicleMenu menu;
    sandbox::ui::VehicleMenuFrame f;
    f.inVehicle = true;
    f.controls = &vc;
    f.now = driving(10.0f);
    f.vehicleName = "Test car";
    const auto pages = menu.pages(f);
    check(pages.size() == 2 && pages[0] == sandbox::ui::VehicleMenu::Page::Vehicle, "no radio fitted: Vehicle and Drive pages", double(pages.size()));
    struct FakeRadio : sandbox::ui::RadioPageSource {
        int cur = 2;
        int stations() const override { return 12; }
        std::string name(int i) const override { return "Station " + std::to_string(i); }
        std::string dial(int) const override { return "88.5 FM"; }
        std::string genre(int) const override { return "Blues"; }
        std::string onAir(int) const override { return "A song"; }
        int current() const override { return cur; }
        void tune(int s) override { cur = s; }
    } radio;
    f.radio = &radio;
    const auto withRadio = menu.pages(f);
    check(withRadio.size() == 3 && withRadio[1] == sandbox::ui::VehicleMenu::Page::Radio, "with a radio: Vehicle, Radio, Drive", double(withRadio.size()));
    const auto stations = menu.items(sandbox::ui::VehicleMenu::Page::Radio, f);
    check(stations.size() == 13, "Radio page: every station and Off", double(stations.size()));
    const auto vehicleItems = menu.items(sandbox::ui::VehicleMenu::Page::Vehicle, f);
    check(vehicleItems.size() == vc.tiles(0, f.now).size(), "Vehicle page: one item per switch", double(vehicleItems.size()));
    const auto driveItems = menu.items(sandbox::ui::VehicleMenu::Page::Drive, f);
    bool camera = false, cinematic = false, auto_ = false;
    for (const auto& i : driveItems) {
        camera = camera || i.drive == sandbox::ui::DriveAction::CameraDistance;
        cinematic = cinematic || i.drive == sandbox::ui::DriveAction::CinematicCamera;
        auto_ = auto_ || i.drive == sandbox::ui::DriveAction::AutoDrive;
    }
    check(camera && cinematic && !auto_, "Drive page: camera + cinematic, no auto-drive until it exists", double(driveItems.size()));
    menu.forceOpen(sandbox::ui::VehicleMenu::Page::Vehicle, 2);
    check(menu.open() && menu.hover() == 2, "forceOpen opens on a tile", menu.hover());

    // Save and load.
    vc.command(Command::LightsCycle);
    vc.command(Command::LocksToggle);
    vc.command(Command::WindowsToggle);
    step(vc, driving(), 4.0f);
    VehicleControls back = sedan();
    back.load(vc.save());
    check(back.lightMode() == vc.lightMode() && back.locked() == vc.locked() && std::abs(back.windowsOpen() - vc.windowsOpen()) < 0.01f,
          "save and load keep the switches", back.windowsOpen());
}

void keys()
{
    using namespace sandbox::ui;
    const auto bindings = defaultBindings();
    const auto& acts = actions();
    auto index = [&](const char* id) {
        for (size_t i = 0; i < acts.size(); ++i)
            if (acts[i].id == std::string(id))
                return i;
        return acts.size();
    };
    const size_t left = index("signal_left"), duck = index("duck"), crouch = index("crouch"), hazards = index("hazards");
    check(left < acts.size() && duck < acts.size() && hazards < acts.size(), "vehicle actions are rebindable", double(acts.size()));
    if (duck < acts.size() && crouch < acts.size()) {
        // Ctrl crouches on foot and ducks at the wheel: not a clash.
        const std::string c = clashes(bindings, duck, bindings[crouch].keys[0]);
        check(c.find(acts[crouch].label) == std::string::npos, "duck and crouch share Ctrl without clashing", 0);
    }
    if (left < acts.size()) {
        const std::string c = clashes(bindings, left, bindings[left].keys[0]);
        check(c.empty(), "Z for the left signal clashes with nothing used in a car (" + c + ")", 0);
    }
    // Every vehicle action has its own logical code.
    std::vector<int> codes;
    for (const auto& b : bindings)
        codes.push_back(b.action);
    std::sort(codes.begin(), codes.end());
    check(std::adjacent_find(codes.begin(), codes.end()) == codes.end(), "every action has its own code", double(codes.size()));
}

void sounds()
{
    auto& bank = redline::audio::SoundBank::shared();
    const char* names[] = {"vehicle/relay_on", "vehicle/relay_off", "vehicle/switch", "vehicle/window_motor", "vehicle/window_stop",
                           "vehicle/trunk_open", "vehicle/trunk_close", "vehicle/key", "vehicle/crank"};
    for (const char* n : names) {
        const auto t = bank.takes(n);
        float shortest = 1e9f;
        for (const auto& c : t)
            shortest = std::min(shortest, c->seconds());
        check(!t.empty() && shortest > 0.08f, std::string("real recording loads: ") + n, double(t.size()));
    }
    const char* single[] = {"vehicle/hazard_button", "vehicle/lock", "vehicle/unlock", "vehicle/hood_open", "vehicle/hood_close",
                            "vehicle/catch", "vehicle/crank_fail", "vehicle/engine_off"};
    for (const char* n : single)
        check(bank.get(n) != nullptr, std::string("real recording loads: ") + n, 0);
    const auto in = VehicleAudio::heard({0, 0, 0}, true, {0, 0, 0}, {1, 0, 0});
    const auto near = VehicleAudio::heard({3, 0, 0}, false, {0, 0, 0}, {1, 0, 0});
    const auto far = VehicleAudio::heard({30, 0, 0}, false, {0, 0, 0}, {1, 0, 0});
    check(in.gain > near.gain * 2.0f && near.cutoff < 3000.0f, "outside the car the switches are quieter and dull", near.gain);
    check(far.gain < near.gain * 0.1f && near.pan > 0.3f, "and fade with distance, placed to the side", far.gain);
}

} // namespace

int main()
{
    signals();
    headlights();
    engine();
    body();
    tiles();
    keys();
    sounds();
    std::printf("%s: %d failed\n", g_failed ? "FAILED" : "passed", g_failed);
    return g_failed ? 1 : 0;
}
