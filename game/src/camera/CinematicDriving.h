#pragma once
// The cinematic driving camera (hold the key while driving): an
// auto-directed run of angles on Teo's car, the way GTA's cinematic camera
// and a car chase's second unit would shoot it. Every 4-8 seconds it cuts to
// another angle: a tracking car alongside, a long lens waiting up the road as
// the car comes at it, a chase from behind and above, the hood or the bumper.
// The car keeps crossing the screen the same way: a side angle only follows
// another on the same side, or a neutral one (hood, bumper, behind).

#include "camera/Shot.h"

#include <cstdint>

namespace sandbox {

class CinematicDriving {
public:
    // held: the key is down; car: Teo's car (invalid when on foot).
    void update(float dt, bool held, const cam::Subject& car);
    const cam::ShotFrame* shot() const { return m_on ? &m_frame : nullptr; }
    bool on() const { return m_on; }
    int shotsShown() const { return m_count; }

    enum class Angle { Tracking, Waiting, Chase, Hood, Bumper, Behind };
    Angle angle() const { return m_angle; }
    float side() const { return m_side; }

private:
    void next(const cam::Subject& car);

    bool m_on = false;
    Angle m_angle = Angle::Chase;
    float m_side = 1.0f;     // which side of the car the side angles are on
    float m_age = 0.0f, m_length = 5.0f;
    float m_lastDist = 0.0f;
    uint32_t m_serial = 0, m_rng = 0x9e3779b9u;
    int m_count = 0;
    cam::ShotFrame m_frame;
};

} // namespace sandbox
