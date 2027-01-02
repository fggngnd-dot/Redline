#pragma once
// The direct vehicle keys (no menu): signals, hazards, lights and high
// beams, duck, the siren on the horn key, and the gamepad's in-vehicle
// layout. The keyboard keys are rebindable actions (ui/Controls.h, "In
// vehicles"); the gamepad layout in a vehicle is fixed, the way GTA-style
// pads lay it out:
//
//   Keyboard                          Gamepad
//   Z / C        signal left / right  D-pad left / right (tap)
//                (tap: on until the wheel comes back; hold: blinks, then three more)
//   Z + C, or .  hazards              (vehicle menu)
//   L            lights: auto, on, off (tap), high beams (double-tap), flash (hold)
//                                     B: lights (tap), high beams (double-tap)
//   Ctrl (hold)  duck                 B (hold)
//   Left Alt     boost (testing: only with the dev menu's "Boost for cars" on; tap: a burst, hold: keeps going)
//   H            horn; in emergency vehicles double-tap: lights and siren,
//                tap while it's on: next tone       left stick click
//   (the menu's Radio page: Off)     radio on / off: D-pad left (double-tap)
//
// A press that might be the first of a double-tap waits a moment (0.3 s)
// before it counts as a single one.

#include "vehicles/VehicleControls.h"

#include <vector>

namespace redline {
class Window;
}

namespace sandbox::vehicles {

struct VehicleKeys {
    std::vector<Command> commands;
    bool duck = false;       // held
    bool boostHeld = false, boostTapped = false; // the dev boost key (main.cpp: a tap is a burst, held it keeps going)
    bool flashHigh = false;  // held: flashing the high beams
    bool radioToggle = false;
    bool padLeftUsed = false, padRightUsed = false; // the D-pad went to the signals (not the weapons)
};

class VehicleInput {
public:
    static constexpr float kDoubleTap = 0.30f;
    static constexpr float kHold = 0.30f;

    // Once a frame (real seconds). `menuOpen`: the vehicle menu has the keys.
    // padMenuTap: the menu's D-pad left was tapped (not held).
    VehicleKeys read(redline::Window& window, const VehicleControls& controls, bool menuOpen, bool padMenuTap, float dt);
    void reset();

private:
    struct Tap {
        float sinceTap = 99.0f; // since the last tap
        bool waiting = false;   // a tap that might still be the first of two
        float held = 0.0f;
        bool wasDown = false;
    };
    Tap m_lightsKey, m_lightsPad, m_padLeft, m_horn;
    float m_signalHeld[2] = {0.0f, 0.0f};
    bool m_signalDown[2] = {false, false};
    bool m_signalLong[2] = {false, false};
    bool m_chord = false;
};

} // namespace sandbox::vehicles
