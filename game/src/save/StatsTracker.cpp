#include "save/StatsTracker.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::save {

void StatsTracker::update(const StatsFrame& f, Stats& s)
{
    if (!m_primed) {
        m_last = f;
        m_primed = true;
        m_driveRun = 0.0;
        m_counted = false;
        m_peakThisChase = f.stars;
        return;
    }
    const StatsFrame& was = m_last;
    const float dt = f.dt;
    if (dt > 0.0f) {
        s.add("general.play_time", dt);
        // Distance: horizontal for feet and water, full for driving (hills count).
        const glm::vec3 d = f.position - was.position;
        const float flat = std::sqrt(d.x * d.x + d.z * d.z);
        const float dist = glm::length(d);
        const float speed = flat / dt; // m/s
        // A teleport, a load or a respawn isn't travel.
        const bool jump = dist > std::max(8.0f, 120.0f * dt) || f.flying || was.flying || f.inCar != was.inCar ||
                          f.onBoat != was.onBoat;
        if (!jump) {
            if (f.inCar) {
                s.add("travel.driven", dist);
                s.add("travel.drive_time", dt);
                s.max("travel.top_speed", (dist / dt) * 3.6);
                if (!f.vehicle.empty())
                    s.favourite("fav.vehicle", f.vehicle, dt);
                m_driveRun += dist;
                if (!m_counted && m_driveRun > 50.0) {
                    m_counted = true;
                    s.add("vehicles.entered");
                }
            } else if (f.onBoat) {
                s.add("travel.boated", flat);
            } else if (f.swimming) {
                s.add("travel.swum", flat);
            } else if (!f.flatlined && std::abs(d.y) < 3.0f) {
                s.add(speed > 3.2f ? "travel.ran" : "travel.walked", flat);
                if (speed < 12.5f) // faster is a fall or a shove, not running
                    s.max("travel.fastest_on_foot", speed * 3.6f);
            }
        }
        if (f.stars > 0)
            s.add("crime.wanted_time", dt);
    }
    if (!f.inCar || (was.inCar && !f.vehicle.empty() && f.vehicle != was.vehicle)) {
        m_driveRun = 0.0;
        m_counted = false;
    }

    // Wanted: a chase starts, peaks, and ends evaded or cuffed.
    if (f.stars > 0 && was.stars == 0) {
        s.add("crime.times_wanted");
        m_peakThisChase = 0;
    }
    m_peakThisChase = std::max(m_peakThisChase, f.stars);
    s.max("crime.highest_stars", f.stars);
    if (f.stars == 0 && was.stars > 0 && !f.cuffed && !f.flatlined && !was.cuffed && !was.flatlined)
        s.add("crime.stars_evaded", m_peakThisChase);
    if (f.flatlined && !was.flatlined)
        s.add("general.flatlined");
    if (f.cuffed && !was.cuffed)
        s.add("general.cuffed");

    // Money in and out (a load resets the tracker, so it never counts).
    const int dc = f.cash - was.cash;
    if (dc > 0 && dc < 50'000'000)
        s.add("money.earned", dc);
    else if (dc < 0 && dc > -50'000'000)
        s.add("money.spent", -dc);

    // Days passed in Kaskaw (the body clock).
    if (f.gameHours > was.gameHours && f.gameHours - was.gameHours < 48.0) {
        const long long d0 = (long long)std::floor(was.gameHours / 24.0), d1 = (long long)std::floor(f.gameHours / 24.0);
        if (d1 > d0)
            s.add("general.days", double(d1 - d0));
    }
    m_last = f;
}

} // namespace sandbox::save
