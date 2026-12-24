#pragma once
// A car's windshield wipers: when they run, and where in their sweep they are. The pieces and their poses come with
// the model (GearControl::Wipers, tools/cars/reworked/wipers.py).

#include <algorithm>
#include <cmath>

namespace sandbox {

struct Wipers {
    float stroke = 0.0f; // how far through a stroke, over and back: 0 .. 1
    float rest = 0.0f;   // seconds until the next one

    // on: someone has them switched on (the engine runs). rain: mm/h on the glass (snow as melted water).
    // Returns how far over they are, 0 parked .. 1. Switched off halfway, they finish the stroke and park.
    float step(bool on, float rain, float dt)
    {
        const bool wanted = on && rain > 0.15f;
        const bool drizzle = rain < 1.5f;
        if (stroke <= 0.0f) {
            rest = std::max(0.0f, rest - dt);
            if (!wanted || rest > 0.0f)
                return 0.0f;
        }
        // Low is 45 strokes a minute, high 65; in a drizzle one low stroke every 4 seconds.
        stroke += dt * (rain > 8.0f ? 65.0f : 45.0f) / 60.0f;
        if (stroke >= 1.0f) {
            rest = drizzle ? 4.0f - 60.0f / 45.0f : 0.0f;
            stroke = wanted && !drizzle ? stroke - std::floor(stroke) : 0.0f;
        }
        return 0.5f - 0.5f * std::cos(stroke * 6.2831853f);
    }
};

} // namespace sandbox
