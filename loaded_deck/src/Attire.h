#pragma once
// What you stand up in. A quarter of an hour in Wilda's rain and the club's launch won't
// take you: dry off at the bathhouse, or hire a dinner jacket. docs/ROOM.md.
#include "Core.h"

#include <algorithm>
#include <cmath>

namespace deck {

struct Attire {
    float wet = 0.0f;    // 0 pressed .. 1 wrung out
    bool jacket = false; // hired for the night, in oiled paper till you're aboard

    static constexpr float kRefused = 0.5f; // wetter than this and you don't get on the launch
    bool welcome() const { return jacket || wet <= kRefused; }
    // rain in mm/h on you: 0 in a car, on the launch or aboard.
    void step(float dt, float rain)
    {
        if (rain > 0.5f)
            wet = std::min(1.0f, wet + dt * rain / 26.0f / 75.0f); // soaked in 75 s of a real downpour
        else
            wet = std::max(0.0f, wet - dt / 420.0f);
    }
    // For the corner of the screen; "" while there's nothing to say.
    const char* line() const
    {
        return jacket ? "Dinner jacket, dry in its paper" : wet > kRefused ? "Soaked: the launch won't take you like this" : wet > 0.2f ? "Your suit is getting wet" : "";
    }
};

// Drink spoils your aim: how far the pointer strays, in -1..1 across the screen.
inline glm::vec2 unsteady(float drunk, float t)
{
    const float a = 0.035f * glm::smoothstep(0.2f, 1.0f, drunk);
    return {a * 0.6f * (std::sin(t * 1.31f) + 0.5f * std::sin(t * 2.77f + 1.0f)), a * (std::sin(t * 1.07f + 2.0f) + 0.5f * std::sin(t * 2.31f))};
}

} // namespace deck
