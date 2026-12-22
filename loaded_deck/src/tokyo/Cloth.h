#pragma once
// A sheet of cloth fixed along its top edge or at its corners, as three numbers: how far its middle
// is pushed out, how far its free edge has swung, and how hard it flaps. Awnings, door curtains,
// and whatever is tied over a scaffold (Gale::sheet).
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace deck::tokyo {

struct Cloth {
    float belly = 0.0f, bellyRate = 0.0f; // metres, out along its face
    float hang = 0.0f, hangRate = 0.0f;   // radians from straight down, out along its face
    float flap = 0.0f;                    // radians of flutter at the free edge
    float phase = 0.0f;                   // of the flutter

    // face: the wind's part square to it, m/s, + pushing it out; wind: all of it. weight: kg/m2, wet
    // canvas about 1. give: metres its middle can be pushed.
    void step(float dt, float face, float wind, float weight = 1.0f, float give = 0.16f)
    {
        dt = std::min(dt, 0.034f);
        const float push = 0.5f * 1.2f * 1.2f * wind * face; // Pa
        const float outTo = give * push / (std::abs(push) + 70.0f), hangTo = std::atan(push / (weight * 9.81f));
        bellyRate += ((outTo - belly) * 420.0f - bellyRate * 9.0f) * dt; // taut: a drum
        belly += bellyRate * dt;
        hangRate += ((hangTo - hang) * 45.0f - hangRate * 3.5f) * dt; // loose: a slow pendulum
        hang += hangRate * dt;
        // A flag's flutter grows with the wind and quickens with it.
        flap += (std::min(0.028f * std::max(wind - 2.0f, 0.0f), 0.55f) - flap) * std::min(dt * 3.0f, 1.0f);
        phase = std::fmod(phase + dt * (3.0f + 1.15f * wind), 6.2831853f * 64.0f);
    }
    // The flutter `down` of the way to the free edge (0..1), `along` metres sideways.
    float wave(float down, float along, float seed) const
    {
        return flap * down * (0.7f * std::sin(phase - 4.0f * down + 1.9f * along + seed) + 0.3f * std::sin(2.0f * phase - 7.0f * down - 3.1f * along + 2.0f * seed));
    }
};

} // namespace deck::tokyo
