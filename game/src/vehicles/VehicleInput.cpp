#include "vehicles/VehicleInput.h"

#include "ui/Controls.h"

#include <redline/Window.h>

namespace sandbox::vehicles {

namespace in = redline::input;
using redline::Key;

namespace {
Key action(int n) { return Key(ui::kVehicleActionBase + n); }
constexpr int kSignalLeft = 0, kSignalRight = 1, kHazards = 2, kDuck = 3, kBoost = 4;
} // namespace

void VehicleInput::reset() { *this = VehicleInput{}; }

VehicleKeys VehicleInput::read(redline::Window& window, const VehicleControls& controls, bool menuOpen, bool padMenuTap, float dt)
{
    VehicleKeys out;
    auto age = [&](Tap& t) { t.sinceTap += dt; };
    age(m_lightsKey);
    age(m_lightsPad);
    age(m_padLeft);
    age(m_horn);

    // A key that taps, double-taps and holds: returns 1 single tap (once the double-tap
    // window has passed), 2 double tap, and sets `held` while it's held past kHold.
    auto taps = [&](Tap& t, bool down, bool* held) -> int {
        int result = 0;
        if (down) {
            t.held = t.wasDown ? t.held + dt : 0.0f;
            if (held && t.held >= kHold)
                *held = true;
        } else if (t.wasDown) {
            if (t.held < kHold) {
                if (t.waiting && t.sinceTap < kDoubleTap) {
                    result = 2;
                    t.waiting = false;
                } else {
                    t.waiting = true;
                    t.sinceTap = 0.0f;
                }
            }
            t.held = 0.0f;
        }
        if (t.waiting && t.sinceTap >= kDoubleTap && !down) {
            t.waiting = false;
            result = 1;
        }
        t.wasDown = down;
        return result;
    };

    // The pad's D-pad left: the menu says when it was only tapped.
    if (padMenuTap) {
        if (m_padLeft.waiting && m_padLeft.sinceTap < kDoubleTap) {
            m_padLeft.waiting = false;
            out.radioToggle = true;
        } else {
            m_padLeft.waiting = true;
            m_padLeft.sinceTap = 0.0f;
        }
        out.padLeftUsed = true;
    }
    if (m_padLeft.waiting && m_padLeft.sinceTap >= kDoubleTap) {
        m_padLeft.waiting = false;
        out.commands.push_back(Command::SignalLeft);
    }
    if (window.rawDown(in::pad(in::PadLeft)))
        out.padLeftUsed = true;
    if (window.rawPressed(in::pad(in::PadRight))) {
        out.commands.push_back(Command::SignalRight);
        out.padRightUsed = true;
    }
    if (menuOpen) {
        m_signalDown[0] = m_signalDown[1] = false;
        return out;
    }

    // Keyboard signals. Both together: the hazards.
    const bool zl = window.isKeyDown(action(kSignalLeft)), zr = window.isKeyDown(action(kSignalRight));
    if (zl && zr) {
        if (!m_chord)
            out.commands.push_back(Command::HazardsToggle);
        m_chord = true;
        m_signalDown[0] = m_signalDown[1] = false;
        m_signalLong[0] = m_signalLong[1] = false;
    } else {
        if (!zl && !zr)
            m_chord = false;
        for (int side = 0; side < 2; ++side) {
            const bool down = (side == 0 ? zl : zr) && !m_chord;
            if (down && !m_signalDown[side]) {
                m_signalHeld[side] = 0.0f;
                m_signalLong[side] = false;
            }
            if (down) {
                m_signalHeld[side] += dt;
                // Held past a moment: the stalk held at its light-touch point. It blinks
                // while held, and three more after (a lane change) once let go.
                if (!m_signalLong[side] && m_signalHeld[side] > 0.28f) {
                    m_signalLong[side] = true;
                    if (controls.signal() != (side == 0 ? -1 : 1))
                        out.commands.push_back(side == 0 ? Command::SignalLeft : Command::SignalRight);
                }
            } else if (m_signalDown[side]) {
                if (m_signalLong[side])
                    out.commands.push_back(side == 0 ? Command::LaneChangeLeft : Command::LaneChangeRight);
                else
                    out.commands.push_back(side == 0 ? Command::SignalLeft : Command::SignalRight);
            }
            m_signalDown[side] = down;
        }
    }
    if (window.wasKeyPressed(action(kHazards)))
        out.commands.push_back(Command::HazardsToggle);

    // Lights: L on the keyboard (a press from the D-pad's right is the right signal, not the lights).
    const bool lDown = window.isKeyDown(Key::L) && !window.rawDown(in::pad(in::PadRight));
    bool lHeld = false;
    switch (taps(m_lightsKey, lDown, &lHeld)) {
    case 1: out.commands.push_back(Command::LightsCycle); break;
    case 2: out.commands.push_back(Command::HighBeamToggle); break;
    default: break;
    }
    // The pad's B: tap lights, double-tap high beams, hold duck.
    bool bHeld = false;
    switch (taps(m_lightsPad, window.rawDown(in::pad(in::PadB)), &bHeld)) {
    case 1: out.commands.push_back(Command::LightsCycle); break;
    case 2: out.commands.push_back(Command::HighBeamToggle); break;
    default: break;
    }
    out.flashHigh = lHeld;
    // Ctrl (the duck action) on the keyboard; B held on the pad.
    out.duck = (window.isKeyDown(action(kDuck)) && !window.rawDown(in::pad(in::PadB))) || bHeld;
    out.boostHeld = window.isKeyDown(action(kBoost));
    out.boostTapped = window.wasKeyPressed(action(kBoost));

    // Emergency vehicles: the horn key also works the siren.
    if (controls.has(kSiren)) {
        const int t = taps(m_horn, window.isKeyDown(Key::H), nullptr);
        if (t == 2)
            out.commands.push_back(Command::SirenToggle);
        else if (t == 1 && controls.sirenSounding())
            out.commands.push_back(Command::SirenNextTone);
    }
    return out;
}

} // namespace sandbox::vehicles
