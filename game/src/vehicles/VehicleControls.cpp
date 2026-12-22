#include "vehicles/VehicleControls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace sandbox::vehicles {

namespace {
uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
float unit(uint32_t h) { return float(hash32(h) & 0xffffff) / float(0x1000000); }

// Light levels for the automatic headlights (the sun on the sensor, 0..1):
// on below dusk, off again only when it's properly light (no flicker at the edge).
constexpr float kAutoOnBelow = 0.22f, kAutoOffAbove = 0.30f;
constexpr float kAutoDelay = 3.0f;   // seconds past the level before switching (a tree's shadow doesn't count)
constexpr float kTunnelDelay = 0.8f; // into a tunnel: on almost at once
constexpr float kGearSeconds = 8.0f;
constexpr float kFlapSecondsPerStage = 2.5f;
constexpr float kRampSeconds = 9.0f;
constexpr float kLeaveRunningWindow = 0.45f; // a second press of exit this soon: keep it running
} // namespace

VehicleControls::VehicleControls(VehicleClass cls, Capabilities caps, int windows, float roofSeconds)
    : m_class(cls), m_caps(caps), m_roofSeconds(std::max(roofSeconds, 4.0f))
{
    if (has(kWindows)) {
        m_windows.assign(size_t(std::clamp(windows, 1, 6)), 0.0f);
        m_windowTarget.assign(m_windows.size(), 0);
    }
    if (!has(kHasEngine))
        m_engine = EngineState::Running; // nothing to start: a bicycle "runs" when you pedal
    if (cls == VehicleClass::Plane || cls == VehicleClass::Helicopter || cls == VehicleClass::Airship) {
        m_gear = has(kLandingGear) ? 1.0f : 1.0f;
        m_parkingBrake = true;
    }
    if (cls == VehicleClass::Boat)
        m_navLights = false;
}

void VehicleControls::refuse(const std::string& why) { m_events.push_back({EventKind::Refused, 0, why}); }

std::vector<ControlEvent> VehicleControls::takeEvents()
{
    std::vector<ControlEvent> out;
    out.swap(m_events);
    return out;
}

bool VehicleControls::parkingLamps() const
{
    return false; // (headlights switched on stay on with the engine off, as in a real car)
}

int VehicleControls::windowMotorsRunning() const
{
    int n = 0;
    for (size_t i = 0; i < m_windows.size(); ++i)
        n += m_windows[i] != float(m_windowTarget[i]) ? 1 : 0;
    return n;
}

float VehicleControls::windowsOpen() const
{
    if (m_windows.empty())
        return 0.0f;
    float s = 0.0f;
    for (float w : m_windows)
        s += w;
    return s / float(m_windows.size());
}

void VehicleControls::setRunning(bool on)
{
    if (!has(kHasEngine))
        return;
    m_engine = on ? EngineState::Running : EngineState::Off;
    m_crank = 0.0f;
}

void VehicleControls::driverEntered()
{
    m_engineOffDelay = -1.0f;
    m_leaveRunning = false;
}

void VehicleControls::driverLeft()
{
    // The engine stays on for a moment: a second press of the exit key in that
    // time means "leave it running"; otherwise Teo turns the key as he goes.
    if (m_engine == EngineState::Running || m_engine == EngineState::Cranking)
        m_engineOffDelay = kLeaveRunningWindow;
    m_flashHeld = false;
    m_cruise = 0.0f;
    m_nitrousArmed = false;
    if (m_signal != 0 && !m_hazards) {
        m_signal = 0;
        m_laneBlinks = 0;
    }
}

bool VehicleControls::allowed(Command c, const ControlStepInput& now, std::string* why) const
{
    auto no = [&](const char* reason) {
        if (why)
            *why = reason;
        return false;
    };
    const float speed = std::abs(now.speed);
    switch (c) {
    case Command::EngineToggle:
    case Command::EngineStart:
    case Command::EngineStop:
        if (!has(kHasEngine))
            return no("No engine");
        // A flat battery won't wake an electric car; a dry tank still cranks (and never catches).
        if (c != Command::EngineStop && !now.fuel && has(kElectric) && m_engine != EngineState::Running)
            return no("Battery flat");
        if (m_class == VehicleClass::Helicopter && c != Command::EngineStart && m_engine == EngineState::Running && !now.onGround)
            return no("Land first");
        if ((m_class == VehicleClass::Plane || m_class == VehicleClass::Airship) && c != Command::EngineStart &&
            m_engine == EngineState::Running && !now.onGround)
            return no("Not in the air");
        return true;
    case Command::LightsCycle:
        return has(kHeadlights) ? true : no("No headlights");
    case Command::HighBeamToggle:
        return has(kHighBeams) ? true : no("No high beams");
    case Command::SignalLeft:
    case Command::SignalRight:
    case Command::LaneChangeLeft:
    case Command::LaneChangeRight:
    case Command::SignalCancel:
    case Command::HazardsToggle:
        return has(kSignals) ? true : no("No signals");
    case Command::WindowsToggle:
    case Command::WindowDriverToggle:
        if (!has(kWindows))
            return no("No windows");
        if (m_engine != EngineState::Running && !has(kElectric) && m_engine != EngineState::Cranking && now.driverIn &&
            !m_leaveRunning && false)
            return no("Engine off");
        return true;
    case Command::TrunkToggle:
        if (!has(kTrunk) && !has(kTailgate) && !has(kRearDoors))
            return no(has(kTowFlatbed) ? "No trunk" : "No trunk");
        if (speed > kLidMaxSpeed)
            return no("Stop first");
        if (m_roofMoving)
            return no("Roof moving");
        return true;
    case Command::BedToggle:
        if (!has(kTowFlatbed))
            return no("No tilt bed");
        if (speed > kLidMaxSpeed)
            return no("Stop first");
        if (m_engine != EngineState::Running)
            return no("Start the engine first"); // its pump runs off the gearbox
        return true;
    case Command::EquipmentToggle:
        if (!has(kEquipment))
            return no("No equipment");
        if (speed > kLidMaxSpeed && !m_workings.moving)
            return no("Stop first");
        if (m_workings.powered && m_engine != EngineState::Running)
            return no("Start the engine first");
        return true;
    case Command::HoodToggle:
        if (!has(kHood))
            return no("No hood");
        if (speed > kLidMaxSpeed)
            return no("Stop first");
        return true;
    case Command::RoofToggle:
        if (!has(kConvertible))
            return no("Fixed roof");
        if (m_engine != EngineState::Running)
            return no("Start the engine first");
        if (speed > kRoofMaxSpeed)
            return no("Slow to walking pace");
        if (now.reversing)
            return no("Not in reverse");
        if (m_trunk > 0.02f)
            return no("Close the trunk first");
        return true;
    case Command::InteriorCycle:
        return has(kInteriorLight) ? true : no("No interior light");
    case Command::LocksToggle:
        return has(kLocks) ? true : no("No locks");
    case Command::SirenToggle:
    case Command::SirenLightsOnly:
    case Command::SirenNextTone:
        if (has(kSiren))
            return true;
        if (has(kBeacons) && c == Command::SirenToggle)
            return true;
        return no("No siren");
    case Command::CruiseToggle:
        if (!has(kCruise))
            return no("No cruise control");
        if (m_cruise <= 0.0f && now.speed < 30.0f / 3.6f)
            return no("Over 30 km/h first");
        if (m_engine != EngineState::Running)
            return no("Engine off");
        return true;
    case Command::NitrousToggle:
        return has(kNitrous) ? true : no("No nitrous fitted");
    case Command::LeaveRunning:
        return has(kHasEngine) ? true : no("No engine");
    case Command::AnchorToggle:
        if (!has(kAnchor))
            return no("No anchor");
        if (!m_anchored && speed > 1.5f)
            return no("Slow down first");
        if (!m_anchored && now.waterDepth > 60.0f)
            return no("Too deep to anchor");
        return true;
    case Command::NavLightsToggle:
        return has(kNavLights) ? true : no("No nav lights");
    case Command::UnderglowToggle:
        return has(kUnderglow) ? true : no("No underglow");
    case Command::BilgeToggle:
        return has(kBilgePump) ? true : no("No bilge pump");
    case Command::TrimUp:
        if (!has(kTrim))
            return no("No trim");
        return m_trim < 3 ? true : no("Trimmed all the way up");
    case Command::TrimDown:
        if (!has(kTrim))
            return no("No trim");
        return m_trim > -2 ? true : no("Trimmed all the way down");
    case Command::GearToggle:
        if (!has(kLandingGear))
            return no("Fixed gear");
        if (m_gearTarget && now.onGround)
            return no("On the ground");
        return true;
    case Command::FlapsDown:
        if (!has(kFlaps))
            return no("No flaps");
        return m_flapTarget < kMaxFlapStage ? true : no("Full flaps");
    case Command::FlapsUp:
        if (!has(kFlaps))
            return no("No flaps");
        return m_flapTarget > 0 ? true : no("Flaps up");
    case Command::AutopilotToggle:
        if (!has(kAutopilot))
            return no("No autopilot");
        if (!m_autopilot && now.onGround)
            return no("In the air first");
        return true;
    case Command::StrobesToggle:
        return has(kStrobes) ? true : no("No strobes");
    case Command::LandingLightsToggle:
        return has(kLandingLights) ? true : no("No landing lights");
    case Command::SearchlightToggle:
        return has(kSearchlight) ? true : no("No searchlight");
    case Command::CargoRampToggle:
        if (!has(kCargoRamp))
            return no("No ramp");
        if (m_class == VehicleClass::Plane && !now.onGround && !m_rampOpen && speed > 70.0f)
            return no("Too fast");
        return true;
    case Command::RotorBrakeToggle:
        if (!has(kRotor))
            return no("No rotor");
        if (!m_rotorBrake && m_engine == EngineState::Running)
            return no("Shut down first");
        return true;
    case Command::BallastDrop:
        if (!has(kBallast))
            return no("No ballast");
        return m_ballast > 0 ? true : no("Ballast gone");
    case Command::ParkingBrakeToggle:
        return has(kParkingBrake) ? true : no("No parking brake");
    case Command::Count:
        break;
    }
    return no("");
}

bool VehicleControls::command(Command c)
{
    std::string why;
    if (!allowed(c, m_last, &why)) {
        refuse(why);
        return false;
    }
    switch (c) {
    case Command::EngineToggle:
        return command(m_engine == EngineState::Running || m_engine == EngineState::Cranking ? Command::EngineStop
                                                                                              : Command::EngineStart);
    case Command::EngineStart:
        if (m_engine == EngineState::Running || m_engine == EngineState::Cranking)
            return true;
        m_engineOffDelay = -1.0f;
        if (has(kElectric)) {
            m_engine = EngineState::Running;
            emit(EventKind::ElectricReady);
            return true;
        }
        {
            // How long the starter turns it over: a warm healthy engine catches in about
            // 0.6 s, a cold or battered one takes longer, a wreck may not catch at all.
            const uint32_t h = m_last.seed * 2654435761u + uint32_t(m_crankNeeds * 1000.0f);
            const float health = std::clamp(m_last.engineHealth, 0.0f, 1.0f);
            m_crankNeeds = 0.55f + 0.35f * unit(h) + (m_last.coldStart ? 0.6f : 0.0f) + (1.0f - health) * 1.6f;
            m_crankFails = health < 0.35f && unit(h ^ 0x9e3779b9u) > health * 2.2f;
            if (m_class == VehicleClass::Plane || m_class == VehicleClass::Helicopter)
                m_crankNeeds += 2.5f; // a turbine spools up
        }
        m_crank = 0.0f;
        m_engine = EngineState::Cranking;
        emit(EventKind::StarterStart);
        return true;
    case Command::EngineStop:
        if (m_engine == EngineState::Off)
            return true;
        m_engine = EngineState::Off;
        m_cruise = 0.0f;
        m_leaveRunning = false;
        m_engineOffDelay = -1.0f;
        emit(EventKind::EngineOff);
        return true;
    case Command::LightsCycle:
        // The stalk's positions in turn: automatic, off, low beams, high beams, back to automatic.
        if (m_lightMode == LightMode::Auto) {
            m_lightMode = LightMode::Off;
            m_highBeam = false;
        } else if (m_lightMode == LightMode::Off) {
            m_lightMode = LightMode::On;
            m_highBeam = false;
        } else if (!m_highBeam && has(kHighBeams)) {
            m_highBeam = true;
        } else {
            m_lightMode = LightMode::Auto;
            m_highBeam = false;
        }
        emit(EventKind::SwitchClick);
        return true;
    case Command::HighBeamToggle:
        m_highBeam = !m_highBeam;
        emit(EventKind::StalkClick);
        return true;
    case Command::SignalLeft:
    case Command::SignalRight: {
        const int side = c == Command::SignalLeft ? -1 : 1;
        if (m_signal == side && m_laneBlinks == 0) {
            m_signal = 0; // pressed again: off
            emit(EventKind::StalkCancel);
            return true;
        }
        const bool wasOff = m_signal == 0 && !m_hazards;
        m_signal = side;
        m_laneBlinks = 0;
        m_signalArmed = false;
        if (wasOff)
            m_flasher = 0.0f, m_flasherOn = false;
        emit(EventKind::StalkClick);
        return true;
    }
    case Command::LaneChangeLeft:
    case Command::LaneChangeRight: {
        const int side = c == Command::LaneChangeLeft ? -1 : 1;
        const bool wasOff = m_signal == 0 && !m_hazards;
        m_signal = side;
        m_laneBlinks = 3;
        m_signalArmed = false;
        if (wasOff)
            m_flasher = 0.0f, m_flasherOn = false;
        emit(EventKind::StalkClick);
        return true;
    }
    case Command::SignalCancel:
        if (m_signal != 0)
            emit(EventKind::StalkCancel);
        m_signal = 0;
        m_laneBlinks = 0;
        return true;
    case Command::HazardsToggle:
        m_hazards = !m_hazards;
        if (m_hazards && m_signal == 0)
            m_flasher = 0.0f, m_flasherOn = false;
        emit(EventKind::SwitchClick, 1); // the big red button
        return true;
    case Command::WindowsToggle: {
        // Any of them down: all up. All up: all down.
        bool anyDown = false;
        for (int t : m_windowTarget)
            anyDown = anyDown || t == 1;
        for (size_t i = 0; i < m_windowTarget.size(); ++i)
            m_windowTarget[i] = anyDown ? 0 : 1;
        emit(EventKind::SwitchClick);
        emit(EventKind::WindowMotor, -1);
        return true;
    }
    case Command::WindowDriverToggle:
        if (!m_windowTarget.empty()) {
            m_windowTarget[0] = m_windowTarget[0] ? 0 : 1;
            emit(EventKind::SwitchClick);
            emit(EventKind::WindowMotor, 0);
        }
        return true;
    case Command::TrunkToggle:
        m_trunkOpen = !m_trunkOpen;
        emit(m_trunkOpen ? EventKind::LatchOpen : EventKind::LatchClose, 0);
        return true;
    case Command::BedToggle:
        m_bedOut = !m_bedOut;
        emit(EventKind::SwitchClick);
        return true;
    case Command::EquipmentToggle:
        m_equipmentOut = !m_equipmentOut;
        emit(EventKind::SwitchClick);
        return true;
    case Command::HoodToggle:
        m_hoodOpen = !m_hoodOpen;
        emit(m_hoodOpen ? EventKind::LatchOpen : EventKind::LatchClose, 1);
        return true;
    case Command::RoofToggle:
        m_roofDown = !m_roofDown;
        m_roofMoving = true;
        emit(EventKind::SwitchClick);
        emit(EventKind::RoofMotor);
        return true;
    case Command::InteriorCycle:
        m_interior = m_interior == InteriorMode::Door ? InteriorMode::On : m_interior == InteriorMode::On ? InteriorMode::Off : InteriorMode::Door;
        emit(EventKind::SwitchClick);
        return true;
    case Command::LocksToggle:
        m_locked = !m_locked;
        emit(m_locked ? EventKind::LockClunk : EventKind::UnlockClunk);
        return true;
    case Command::SirenToggle:
        if (!has(kSiren)) {
            m_beacons = !m_beacons;
            emit(EventKind::SwitchClick);
            return true;
        }
        m_siren = m_siren == SirenMode::Off ? m_lastTone : SirenMode::Off;
        emit(EventKind::SirenTone, int(m_siren));
        return true;
    case Command::SirenLightsOnly:
        m_siren = m_siren == SirenMode::LightsOnly ? SirenMode::Off : SirenMode::LightsOnly;
        emit(EventKind::SirenTone, int(m_siren));
        return true;
    case Command::SirenNextTone:
        m_siren = m_siren == SirenMode::Wail ? SirenMode::Yelp : m_siren == SirenMode::Yelp ? SirenMode::Phaser : SirenMode::Wail;
        m_lastTone = m_siren;
        emit(EventKind::SirenTone, int(m_siren));
        return true;
    case Command::CruiseToggle:
        m_cruise = m_cruise > 0.0f ? 0.0f : std::max(m_last.speed, 0.0f);
        emit(EventKind::SwitchClick);
        return true;
    case Command::NitrousToggle:
        m_nitrousArmed = !m_nitrousArmed;
        emit(EventKind::SwitchClick);
        return true;
    case Command::LeaveRunning:
        if (m_engineOffDelay >= 0.0f || m_engine == EngineState::Running) {
            m_leaveRunning = true;
            m_engineOffDelay = -1.0f;
        }
        return true;
    case Command::AnchorToggle:
        m_anchored = !m_anchored;
        emit(m_anchored ? EventKind::AnchorDown : EventKind::AnchorUp);
        return true;
    case Command::NavLightsToggle:
        m_navLights = !m_navLights;
        emit(EventKind::SwitchClick);
        return true;
    case Command::UnderglowToggle:
        m_underglow = !m_underglow;
        emit(EventKind::SwitchClick);
        return true;
    case Command::BilgeToggle:
        m_bilge = !m_bilge;
        emit(EventKind::SwitchClick);
        return true;
    case Command::TrimUp:
        ++m_trim;
        emit(EventKind::SwitchClick);
        return true;
    case Command::TrimDown:
        --m_trim;
        emit(EventKind::SwitchClick);
        return true;
    case Command::GearToggle:
        m_gearTarget = !m_gearTarget;
        emit(EventKind::GearMotor);
        return true;
    case Command::FlapsDown:
        ++m_flapTarget;
        emit(EventKind::FlapMotor);
        return true;
    case Command::FlapsUp:
        --m_flapTarget;
        emit(EventKind::FlapMotor);
        return true;
    case Command::AutopilotToggle:
        m_autopilot = !m_autopilot;
        emit(EventKind::SwitchClick);
        return true;
    case Command::StrobesToggle:
        m_strobes = !m_strobes;
        emit(EventKind::SwitchClick);
        return true;
    case Command::LandingLightsToggle:
        m_landingLights = !m_landingLights;
        emit(EventKind::SwitchClick);
        return true;
    case Command::SearchlightToggle:
        m_searchlight = !m_searchlight;
        emit(EventKind::SwitchClick);
        return true;
    case Command::CargoRampToggle:
        m_rampOpen = !m_rampOpen;
        emit(EventKind::RampMotor);
        return true;
    case Command::RotorBrakeToggle:
        m_rotorBrake = !m_rotorBrake;
        emit(EventKind::SwitchClick);
        return true;
    case Command::BallastDrop:
        --m_ballast;
        emit(EventKind::SwitchClick);
        return true;
    case Command::ParkingBrakeToggle:
        m_parkingBrake = !m_parkingBrake;
        emit(EventKind::SwitchClick);
        return true;
    case Command::Count:
        break;
    }
    return false;
}

void VehicleControls::step(const ControlStepInput& in)
{
    m_last = in;
    const float dt = std::max(in.dt, 0.0f);

    // Engine.
    if (m_engine == EngineState::Cranking) {
        m_crank += dt;
        if (m_crank >= m_crankNeeds) {
            if (m_crankFails || !in.fuel) {
                m_engine = EngineState::Stalled;
                emit(EventKind::StarterFail);
            } else {
                m_engine = EngineState::Running;
                emit(EventKind::StarterCatch);
            }
            m_crank = 0.0f;
        }
    } else if (m_engine == EngineState::Running && has(kHasEngine) && !in.fuel) {
        m_engine = EngineState::Stalled; // ran dry
        m_cruise = 0.0f;
        emit(EventKind::EngineOff);
    }
    if (m_engine == EngineState::Stalled && in.driverIn == false)
        m_engine = EngineState::Off;
    if (m_engineOffDelay >= 0.0f) {
        m_engineOffDelay -= dt;
        if (m_engineOffDelay < 0.0f && !m_leaveRunning && !in.driverIn && m_engine != EngineState::Off) {
            m_engine = EngineState::Off;
            emit(EventKind::EngineOff);
        }
    }
    if (in.driverIn)
        m_leaveRunning = false;

    // Headlights: automatic ones switch on below dusk light (or in a tunnel, or heavy
    // rain), off again above a higher level, each after a few seconds' wait.
    if (has(kHeadlights)) {
        const bool engineOn = m_engine == EngineState::Running || !has(kHasEngine);
        if (m_lightMode == LightMode::Auto) {
            if (!engineOn) {
                m_headlightsLit = false;
                m_autoTimer = 0.0f;
            } else {
                const bool dark = in.ambientLight < kAutoOnBelow || in.covered || in.heavyRain;
                const bool light = in.ambientLight > kAutoOffAbove && !in.covered && !in.heavyRain;
                const bool wantChange = m_headlightsLit ? light : dark;
                if (wantChange) {
                    m_autoTimer += dt;
                    const float wait = (!m_headlightsLit && in.covered) ? kTunnelDelay : kAutoDelay;
                    if (m_autoTimer >= wait) {
                        m_headlightsLit = !m_headlightsLit;
                        m_autoTimer = 0.0f;
                    }
                } else {
                    m_autoTimer = 0.0f;
                }
            }
        } else {
            // On: lit, engine or not (left on, they run the battery down, as in a real car).
            m_headlightsLit = m_lightMode == LightMode::On;
            m_autoTimer = 0.0f;
        }
    }

    // Signals: the flasher, the lane-change blinks, and cancelling as the wheel comes back.
    if (m_signal != 0 || m_hazards) {
        const bool before = m_flasherOn;
        m_flasher += dt;
        const float phase = std::fmod(m_flasher, kFlashPeriod);
        m_flasherOn = phase < kFlashPeriod * 0.5f; // 50% on (the rules ask 30-75%)
        if (m_flasherOn != before) {
            emit(m_flasherOn ? EventKind::RelayOn : EventKind::RelayOff);
            if (!m_flasherOn && m_laneBlinks > 0 && !m_hazards && --m_laneBlinks == 0)
                m_signal = 0;
        }
        if (m_signal != 0 && m_laneBlinks == 0) {
            // Turned past ~30 degrees toward the signal's side, then back: the stalk springs off.
            const float toward = in.steer * float(m_signal);
            if (toward > kSelfCancelSteer)
                m_signalArmed = true;
            else if (m_signalArmed && toward < kSelfCancelSteer * 0.3f) {
                m_signal = 0;
                m_signalArmed = false;
                emit(EventKind::StalkCancel);
            }
        }
    } else {
        if (m_flasherOn)
            emit(EventKind::RelayOff);
        m_flasherOn = false;
        m_flasher = 0.0f;
    }

    // Interior light: door mode lights it while a door is open (and fades a few seconds after).
    m_interiorLit = m_interior == InteriorMode::On || (m_interior == InteriorMode::Door && m_doorOpen);

    // Windows: each motor runs at its own pace toward where it was sent.
    for (size_t i = 0; i < m_windows.size(); ++i) {
        const float target = float(m_windowTarget[i]);
        float& w = m_windows[i];
        if (w == target)
            continue;
        const float rate = dt / kWindowSeconds * (1.0f + 0.04f * float(i)); // they never quite run together
        w = target > w ? std::min(w + rate, target) : std::max(w - rate, target);
        if (w == target)
            emit(EventKind::WindowStop, int(i));
    }
    // Trunk, hood (a lid swings fast and a strut eases it), and the roof.
    auto swing = [&](float& v, bool open, float seconds, int which) {
        const float t = open ? 1.0f : 0.0f;
        if (v == t)
            return;
        const float r = dt / seconds;
        v = open ? std::min(v + r, 1.0f) : std::max(v - r, 0.0f);
        if (v == t && !open)
            emit(EventKind::LatchClose, which + 10); // the slam at the end
    };
    swing(m_trunk, m_trunkOpen, has(kRearDoors) ? m_workings.rearSeconds : kTrunkSeconds, 0);
    swing(m_hood, m_hoodOpen, kHoodSeconds, 1);
    if (m_engine == EngineState::Running) { // (hydraulic: with the engine off it stays where it is)
        const float step = dt / kBedSeconds;
        m_bed = m_bedOut ? std::min(m_bed + step, 1.0f) : std::max(m_bed - step, 0.0f);
    }
    if (m_engine == EngineState::Running || !m_workings.powered) {
        const float step = dt / m_workings.gearSeconds;
        m_equipment = m_equipmentOut ? std::min(m_equipment + step, 1.0f) : std::max(m_equipment - step, 0.0f);
    }
    m_roofRunning = false;
    if (has(kConvertible) && m_roofMoving) {
        // The roof only moves while it's allowed to (engine on, slow): speed up past 10 km/h and it stops where it is.
        const bool ok = m_engine == EngineState::Running && std::abs(in.speed) <= kRoofMaxSpeed && !in.reversing;
        if (ok) {
            m_roofRunning = true;
            const float target = m_roofDown ? 1.0f : 0.0f;
            const float r = dt / m_roofSeconds;
            m_roof = m_roofDown ? std::min(m_roof + r, 1.0f) : std::max(m_roof - r, 0.0f);
            if (m_roof == target) {
                m_roofMoving = false;
                emit(EventKind::RoofLatched);
            }
        }
    }

    // Cruise control lets go when the engine dies.
    if (m_engine != EngineState::Running)
        m_cruise = 0.0f;

    // Aircraft: gear, flaps and ramp motors.
    if (has(kLandingGear)) {
        const float t = m_gearTarget ? 1.0f : 0.0f;
        if (m_gear != t) {
            const float r = dt / kGearSeconds;
            m_gear = m_gearTarget ? std::min(m_gear + r, 1.0f) : std::max(m_gear - r, 0.0f);
            if (m_gear == t)
                emit(EventKind::GearLocked);
        }
    }
    if (has(kFlaps)) {
        const float t = float(m_flapTarget);
        const float r = dt / kFlapSecondsPerStage;
        m_flaps = m_flaps < t ? std::min(m_flaps + r, t) : std::max(m_flaps - r, t);
    }
    if (has(kCargoRamp)) {
        const float t = m_rampOpen ? 1.0f : 0.0f;
        const float r = dt / kRampSeconds;
        m_ramp = m_rampOpen ? std::min(m_ramp + r, t) : std::max(m_ramp - r, t);
    }
    if (m_autopilot && in.onGround)
        m_autopilot = false;
}

namespace {
TileState tile(Command c, const char* icon, std::string label, std::string state, std::string action, bool on)
{
    TileState t;
    t.command = c;
    t.icon = icon;
    t.label = std::move(label);
    t.state = std::move(state);
    t.action = std::move(action);
    t.on = on;
    return t;
}
const char* onOff(bool on) { return on ? "On" : "Off"; }
} // namespace

std::vector<TileState> VehicleControls::tiles(int page, const ControlStepInput& now) const
{
    std::vector<TileState> out;
    auto add = [&](TileState t) {
        std::string why;
        t.enabled = allowed(t.command, now, &why);
        t.reason = why;
        out.push_back(std::move(t));
    };
    if (page == 1) {
        // The Drive page: what isn't a switch on the car itself.
        if (has(kCruise))
            add(tile(Command::CruiseToggle, "cruise", "Cruise control",
                     m_cruise > 0.0f ? std::to_string(int(std::lround(m_cruise * 2.23694f))) + " mph" : "Off",
                     m_cruise > 0.0f ? "CANCEL" : "SET", m_cruise > 0.0f));
        if (has(kNitrous))
            add(tile(Command::NitrousToggle, "nitrous", "Nitrous", m_nitrousArmed ? "Armed" : "Safe",
                     m_nitrousArmed ? "MAKE SAFE" : "ARM", m_nitrousArmed));
        if (has(kParkingBrake))
            add(tile(Command::ParkingBrakeToggle, "brake", "Parking brake", m_parkingBrake ? "Set" : "Off",
                     m_parkingBrake ? "RELEASE" : "SET", m_parkingBrake));
        return out;
    }
    // In the order the row shows them: the glass, the lamps, the warnings, the engine, then the body.
    if (has(kWindows)) {
        int open = 0;
        for (size_t i = 0; i < m_windows.size(); ++i)
            open += m_windowTarget[i];
        const std::string st = open == 0 ? "Up" : open == int(m_windows.size()) ? "Down" : std::to_string(open) + " of " + std::to_string(m_windows.size()) + " down";
        add(tile(Command::WindowsToggle, "windows", "Windows", st, open > 0 ? "ROLL UP" : "ROLL DOWN", open > 0));
    }
    if (has(kConvertible)) {
        const std::string st = m_roofMoving ? (m_roofDown ? "Opening..." : "Closing...") : m_roofDown ? "Open" : "Closed";
        add(tile(Command::RoofToggle, "roof", "Roof", st, m_roofDown ? "CLOSE ROOF" : "OPEN ROOF", m_roofDown));
    }
    if (has(kHeadlights)) {
        // One switch through its positions: Automatic, Off, Low, High (the verb says where it goes next).
        const bool high = m_lightMode == LightMode::On && m_highBeam;
        const char* st = m_lightMode == LightMode::Auto ? (m_headlightsLit ? "Automatic (on)" : "Automatic")
                         : m_lightMode == LightMode::Off ? "Off" : high ? "High" : "Low";
        const char* next = m_lightMode == LightMode::Auto ? "TURN OFF"
                           : m_lightMode == LightMode::Off ? "TURN ON - LOW"
                           : (!high && has(kHighBeams)) ? "TURN ON - HIGH" : "AUTOMATIC";
        add(tile(Command::LightsCycle, high ? "highbeam" : "headlights",
                 m_class == VehicleClass::Car || m_class == VehicleClass::Bike ? "Headlights" : "Lights", st, next, m_headlightsLit));
    }
    if (has(kSignals))
        add(tile(Command::HazardsToggle, "hazards", "Hazards", onOff(m_hazards), m_hazards ? "TURN OFF" : "TURN ON", m_hazards));
    if (has(kSiren))
        add(tile(Command::SirenToggle, "siren", "Lights and siren",
                 sirenName(m_siren), m_siren == SirenMode::Off ? "TURN ON" : "TURN OFF", emergencyLights()));
    if (has(kSiren))
        add(tile(Command::SirenNextTone, "tone", "Siren tone", sirenName(m_siren == SirenMode::Off || m_siren == SirenMode::LightsOnly ? m_lastTone : m_siren),
                 "NEXT TONE", sirenSounding()));
    else if (has(kBeacons))
        add(tile(Command::SirenToggle, "beacon", "Beacons", onOff(m_beacons), m_beacons ? "TURN OFF" : "TURN ON", m_beacons));
    if (has(kUnderglow))
        add(tile(Command::UnderglowToggle, "underglow", "Underglow", onOff(m_underglow), m_underglow ? "TURN OFF" : "TURN ON", m_underglow));
    if (has(kHasEngine)) {
        const char* st = m_engine == EngineState::Running ? (has(kElectric) ? "Ready" : "Running")
                         : m_engine == EngineState::Cranking ? "Starting..."
                         : m_engine == EngineState::Stalled ? "Stalled" : "Off";
        add(tile(Command::EngineToggle, "engine", has(kElectric) ? "Power" : "Engine", st,
                 m_engine == EngineState::Running || m_engine == EngineState::Cranking ? "TURN OFF" : "TURN ON", engineRunning()));
    }
    if (has(kTrunk) || has(kTailgate))
        add(tile(Command::TrunkToggle, has(kTailgate) ? "tailgate" : "trunk", has(kTailgate) ? "Tailgate" : "Trunk",
                 m_trunkOpen ? (has(kTailgate) ? "Down" : "Open") : (has(kTailgate) ? "Up" : "Closed"),
                 m_trunkOpen ? "CLOSE" : "OPEN", m_trunkOpen));
    if (has(kRearDoors))
        add(tile(Command::TrunkToggle, "tailgate", m_workings.rear, m_trunkOpen ? "Open" : "Closed", m_trunkOpen ? "CLOSE" : "OPEN", m_trunkOpen));
    if (has(kEquipment))
        add(tile(Command::EquipmentToggle, "equipment", m_workings.gear, m_equipmentOut ? m_workings.out : m_workings.in,
                 m_equipmentOut ? m_workings.putIn : m_workings.putOut, m_equipmentOut));
    if (has(kTowFlatbed))
        add(tile(Command::BedToggle, "bed", "Bed", m_bedOut ? "Down" : "Stowed", m_bedOut ? "STOW" : "LOWER", m_bedOut));
    if (has(kHood))
        add(tile(Command::HoodToggle, "hood", "Hood", m_hoodOpen ? "Open" : "Closed", m_hoodOpen ? "CLOSE" : "OPEN", m_hoodOpen));
    if (has(kInteriorLight)) {
        const char* st = m_interior == InteriorMode::Door ? "Door" : m_interior == InteriorMode::On ? "On" : "Off";
        const char* next = m_interior == InteriorMode::Door ? "TURN ON" : m_interior == InteriorMode::On ? "TURN OFF" : "DOOR";
        add(tile(Command::InteriorCycle, "dome", "Interior light", st, next, m_interiorLit));
    }
    if (has(kLocks))
        add(tile(Command::LocksToggle, "lock", "Doors", m_locked ? "Locked" : "Unlocked", m_locked ? "UNLOCK" : "LOCK", m_locked));
    // Boats.
    if (has(kAnchor))
        add(tile(Command::AnchorToggle, "anchor", "Anchor", m_anchored ? "Lowered" : "Raised", m_anchored ? "RAISE" : "LOWER", m_anchored));
    if (has(kNavLights))
        add(tile(Command::NavLightsToggle, "nav", "Nav lights", onOff(m_navLights), m_navLights ? "TURN OFF" : "TURN ON", m_navLights));
    if (has(kTrim)) {
        add(tile(Command::TrimUp, "trimup", "Trim up", std::to_string(m_trim), "BOW UP", m_trim > 0));
        add(tile(Command::TrimDown, "trimdown", "Trim down", std::to_string(m_trim), "BOW DOWN", m_trim < 0));
    }
    if (has(kBilgePump))
        add(tile(Command::BilgeToggle, "bilge", "Bilge pump", onOff(m_bilge), m_bilge ? "TURN OFF" : "TURN ON", m_bilge));
    // Aircraft.
    if (has(kLandingGear)) {
        const std::string st = m_gear >= 1.0f ? "Down" : m_gear <= 0.0f ? "Up" : (m_gearTarget ? "Lowering..." : "Raising...");
        add(tile(Command::GearToggle, "gear", "Landing gear", st, m_gearTarget ? "RAISE" : "LOWER", m_gearTarget));
    }
    if (has(kFlaps)) {
        static const char* const kStage[] = {"Up", "1", "2", "3", "Full"};
        add(tile(Command::FlapsDown, "flapsdown", "Flaps down", kStage[std::clamp(m_flapTarget, 0, 4)], "ONE MORE", m_flapTarget > 0));
        add(tile(Command::FlapsUp, "flapsup", "Flaps up", kStage[std::clamp(m_flapTarget, 0, 4)], "ONE LESS", false));
    }
    if (has(kAutopilot))
        add(tile(Command::AutopilotToggle, "autopilot", "Autopilot", m_autopilot ? "Holding heading and height" : "Off",
                 m_autopilot ? "DISENGAGE" : "ENGAGE", m_autopilot));
    if (has(kStrobes))
        add(tile(Command::StrobesToggle, "strobe", "Strobes and beacon", onOff(m_strobes), m_strobes ? "TURN OFF" : "TURN ON", m_strobes));
    if (has(kLandingLights))
        add(tile(Command::LandingLightsToggle, "landing", "Landing lights", onOff(m_landingLights), m_landingLights ? "TURN OFF" : "TURN ON",
                 m_landingLights));
    if (has(kSearchlight))
        add(tile(Command::SearchlightToggle, "search", "Searchlight", onOff(m_searchlight), m_searchlight ? "TURN OFF" : "TURN ON", m_searchlight));
    if (has(kCargoRamp))
        add(tile(Command::CargoRampToggle, "ramp", "Cargo ramp", m_ramp >= 1.0f ? "Open" : m_ramp <= 0.0f ? "Closed" : "Moving...",
                 m_rampOpen ? "CLOSE" : "OPEN", m_rampOpen));
    if (has(kRotor))
        add(tile(Command::RotorBrakeToggle, "rotor", "Rotor brake", m_rotorBrake ? "Set" : "Off", m_rotorBrake ? "RELEASE" : "SET", m_rotorBrake));
    if (has(kBallast))
        add(tile(Command::BallastDrop, "ballast", "Drop ballast", std::to_string(m_ballast) + " bags left", "DROP ONE", false));
    if (m_class != VehicleClass::Car && has(kParkingBrake))
        add(tile(Command::ParkingBrakeToggle, "brake", "Parking brake", m_parkingBrake ? "Set" : "Off", m_parkingBrake ? "RELEASE" : "SET",
                 m_parkingBrake));
    return out;
}

std::string VehicleControls::save() const
{
    std::ostringstream o;
    o << int(m_engine == EngineState::Running && m_leaveRunning) << ' ' << int(m_lightMode) << ' ' << int(m_highBeam) << ' '
      << int(m_hazards) << ' ' << int(m_interior) << ' ' << int(m_locked) << ' ' << int(m_trunkOpen) << ' ' << int(m_hoodOpen)
      << ' ' << int(m_roofDown) << ' ' << int(m_anchored) << ' ' << m_windowTarget.size();
    for (int t : m_windowTarget)
        o << ' ' << t;
    return o.str();
}

void VehicleControls::load(const std::string& line)
{
    std::istringstream i(line);
    int running = 0, mode = 0, hb = 0, hz = 0, inter = 0, lock = 0, trunk = 0, hood = 0, roof = 0, anchor = 0;
    size_t n = 0;
    if (!(i >> running >> mode >> hb >> hz >> inter >> lock >> trunk >> hood >> roof >> anchor >> n))
        return;
    if (running && has(kHasEngine)) {
        m_engine = EngineState::Running;
        m_leaveRunning = true;
    }
    m_lightMode = LightMode(std::clamp(mode, 0, 2));
    m_highBeam = hb != 0;
    m_hazards = hz != 0 && has(kSignals);
    m_interior = InteriorMode(std::clamp(inter, 0, 2));
    m_locked = lock != 0 && has(kLocks);
    m_trunkOpen = trunk != 0 && (has(kTrunk) || has(kTailgate));
    m_trunk = m_trunkOpen ? 1.0f : 0.0f;
    m_hoodOpen = hood != 0 && has(kHood);
    m_hood = m_hoodOpen ? 1.0f : 0.0f;
    m_roofDown = roof != 0 && has(kConvertible);
    m_roof = m_roofDown ? 1.0f : 0.0f;
    m_anchored = anchor != 0 && has(kAnchor);
    for (size_t k = 0; k < n; ++k) {
        int t = 0;
        i >> t;
        if (k < m_windowTarget.size()) {
            m_windowTarget[k] = t ? 1 : 0;
            m_windows[k] = float(m_windowTarget[k]);
        }
    }
}

int lampBits(const VehicleControls& c)
{
    int bits = 0;
    if (c.leftLit())
        bits |= kLampSignalLeft;
    if (c.rightLit())
        bits |= kLampSignalRight;
    if (c.highBeam() || (c.flashing() && c.engineRunning()))
        bits |= kLampHighBeam;
    if (c.interiorLit())
        bits |= kLampInterior;
    if (c.signal() < 0 || c.hazards())
        bits |= kLampSignallingLeft;
    if (c.signal() > 0 || c.hazards())
        bits |= kLampSignallingRight;
    return bits;
}

const char* commandName(Command c)
{
    static const char* const names[] = {
        "engine",        "engine_start",  "engine_stop",   "lights",       "high_beams",   "signal_left",  "signal_right",
        "lane_left",     "lane_right",    "signal_cancel", "hazards",      "windows",      "window_driver", "trunk",
        "hood",          "roof",          "interior",      "locks",        "siren",        "siren_lights", "siren_tone",
        "cruise",        "nitrous",       "leave_running", "anchor",       "nav_lights",   "underglow",    "bilge",
        "trim_up",       "trim_down",     "gear",          "flaps_down",   "flaps_up",     "autopilot",    "strobes",
        "landing_lights", "searchlight",  "ramp",          "rotor_brake",  "ballast",      "parking_brake", "bed",
        "equipment"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(Command::Count), "a name for every command");
    return int(c) >= 0 && c < Command::Count ? names[int(c)] : "?";
}

const char* engineStateName(EngineState s)
{
    switch (s) {
    case EngineState::Off: return "off";
    case EngineState::Cranking: return "cranking";
    case EngineState::Running: return "running";
    case EngineState::Stalled: return "stalled";
    }
    return "?";
}

const char* sirenName(SirenMode m)
{
    switch (m) {
    case SirenMode::Off: return "Off";
    case SirenMode::LightsOnly: return "Lights only";
    case SirenMode::Wail: return "Wail";
    case SirenMode::Yelp: return "Yelp";
    case SirenMode::Phaser: return "Phaser";
    }
    return "?";
}

} // namespace sandbox::vehicles
