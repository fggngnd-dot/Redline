#pragma once
// How smooth Teo drives on a gig run. Riders and food feel the car the way
// people do: sideways and fore-aft acceleration, and jerk (how suddenly it
// changes). Comfortable city driving stays under about 0.3 g; braking or
// cornering past ~0.45 g is felt as harsh, past ~0.7 g drinks tip over and a
// rider grabs the handle; a bump over ~2.5 g is a crash.
//
// Fed the car's velocity every physics step; nothing here knows about cars.

#include <glm/vec3.hpp>

namespace sandbox::gigs {

class GigRide {
public:
    void reset();
    // A different car (or Teo got out and back in): the next sample starts afresh.
    void rebase() { m_have = m_haveP = false; m_pending = 0.0f; }
    // The car's velocity (m/s, world) after a step of `dt` seconds. `carrying`:
    // food, parcels or a rider aboard (spills and discomfort only count then).
    void sample(const glm::vec3& velocity, float dt, bool carrying);
    // ... with where the car is: a car moved further than it could drive (put
    // somewhere by the game) starts afresh instead of reading as a crash.
    void sample(const glm::vec3& position, const glm::vec3& velocity, float dt, bool carrying);

    float comfort() const { return m_comfort; }   // 0..1, starts at 1
    int spills() const { return m_spills; }       // drinks over / parcels thrown about
    int harsh() const { return m_harsh; }         // harsh brakes and corners
    int crashes() const { return m_crashes; }
    float g() const { return m_g; }               // the felt acceleration now, in g (smoothed)
    float worst() const { return m_worst; }
    // Seconds since the last harsh moment (riders comment on it).
    float sinceHarsh() const { return m_sinceHarsh; }
    bool justSpilled() const { return m_justSpilled; }
    bool justHarsh() const { return m_justHarsh; }

private:
    glm::vec3 m_lastV{0.0f}, m_lastP{0.0f};
    bool m_haveP = false;
    bool m_have = false;
    float m_pending = 0.0f; // seconds since the velocity last changed
    float m_g = 0.0f, m_worst = 0.0f;
    float m_comfort = 1.0f;
    int m_spills = 0, m_harsh = 0, m_crashes = 0;
    float m_spillCooldown = 0.0f, m_harshCooldown = 0.0f, m_crashCooldown = 0.0f;
    float m_sinceHarsh = 1e9f;
    bool m_justSpilled = false, m_justHarsh = false;
};

} // namespace sandbox::gigs
