// Flight assist: what the player's keys do at a winged aircraft's controls.
//
// On a keyboard a key is either full deflection or none, so flown raw an airliner's wheel snaps to full
// aileron and back and its column to full up or down: a tap rolls it into a steep bank it then falls out of,
// nose dropping, the turn barely started. Real airliners from the A320 on (and the 777, 787) fly the pilot's
// stick through flight control laws instead, and so does this:
//  - roll: the key asks for a roll rate (about 15 deg/s in an airliner, quicker in a light aircraft); let go,
//    and the bank it reached is held, up to 33 deg (more is held only while the key is down, 67 at most);
//  - pitch: the key asks for the flight path to climb or dive; let go, and the flight path is held, the column
//    pulled back by itself in a turn as much as the turn needs (1/cos(bank) g), so a bank turns the aircraft
//    without losing height, trimmed as it goes;
//  - yaw: the rudder keeps the turn coordinated (no sideslip), the pedals on top of it;
//  - protections: it won't pull past the wing's stall, or hold the nose up below 1.25 times stall speed.
// The physics are untouched: the assist only moves the same controls a pilot would. On the ground, below
// flying speed and in helicopters and airships the keys stay as they are. K turns it off (raw controls).
#pragma once

#include "aircraft/FlightModel.h"

namespace sandbox::aircraft {

struct Aircraft;

class FlightAssist {
public:
    bool on = true;
    // The pilot's keys in, the controls the aircraft flies by out.
    FlightInput apply(const Aircraft& a, const FlightSpec& spec, const FlightInput& keys, float dt);
    static float rollRate(const FlightSpec& spec); // rad/s the key rolls it at
    void reset() { m_engaged = false; }
    float bankHeld() const { return m_bank; }
    float pathHeld() const { return m_path; }

private:
    bool m_engaged = false;
    bool m_rolling = false;
    float m_bank = 0.0f;      // rad, + right wing down
    float m_path = 0.0f;      // rad, the flight path held (+ climbing)
    float m_pitchI = 0.0f;    // the column's trim (integral)
    float m_rollI = 0.0f;
};

} // namespace sandbox::aircraft
