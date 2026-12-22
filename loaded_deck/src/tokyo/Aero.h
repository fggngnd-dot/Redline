#pragma once
// What moving air does to things: flat plates that tumble, people who lean, cars that
// are shoved sideways, umbrellas that go inside out, and the bolts that hold a sign up.
// Plain sums with no world in them, so tests/WindChecks.cpp can hold them against the
// published measurements. Sources: docs/WIND.md.
#include "WindField.h"

#include <glm/gtc/quaternion.hpp>

namespace deck::tokyo::aero {

struct Push { glm::vec3 force{0.0f}, torque{0.0f}; }; // N, N m, about the middle

// A flat plate `size` metres (x by y, facing z) turned by `turn`: the air passes it at `air`
// (the wind less the plate's own speed) while it spins at `spin`.
Push plate(const glm::vec3& air, const glm::mat3& turn, const glm::vec3& spin, glm::vec2 size);

// One that nothing else touches, carried by its own sums. For what is too light for a rigid body.
struct Flyer {
    glm::vec3 at{0.0f}, speed{0.0f}, spin{0.0f};
    glm::quat turn{1, 0, 0, 0};
    glm::vec3 size{0.3f, 0.3f, 0.01f}; // the thin way is z
    float mass = 1.0f;
    void step(float dt, const glm::vec3& wind); // splits the step itself as finely as it needs
};

// --- People ---
inline constexpr float kPersonArea = 0.44f; // drag area, m2, from the 60 N felt walking into 15 m/s
inline float dragOnPerson(float wind) { return 0.5f * kAir * kPersonArea * wind * std::abs(wind); }

// Keeping your feet: you lean into what you have got used to, and a gust gets in before you do.
struct Footing {
    glm::vec2 brace{0.0f}, slide{0.0f}; // N; m/s
    // Where the wind carries somebody who wants to go at `go` (m/s): the velocity they get.
    glm::vec2 step(float dt, glm::vec2 wind, glm::vec2 go, float extraArea = 0.0f);
    glm::vec2 lean() const { return brace * (-1.0f / (75.0f * kG)); } // from upright, as a slope
};

// --- Vehicles ---
// The wind's own share of the force on a body `size` (width, height, length; nose +z) that is
// already given its drag through still air by the engine. In the world, at the middle.
Push vehicle(const glm::vec3& wind, const glm::vec3& velocity, const glm::mat3& turn, const glm::vec3& size, float dragArea);

// --- Umbrellas ---
struct Umbrella {
    enum class Shape : uint8_t { Whole, InsideOut, Wrecked, Gone };
    Shape shape = Shape::Whole;
    glm::vec3 shaft{0, 1, 0}; // the way its point points
    glm::vec3 shaftSpeed{0.0f};
    float strain = 0.0f;      // 0..1 of what turns it
    float struggle = 0.0f;    // seconds since it turned
    // wind: where it is, less the walk. Returns the shape it has just changed to, or Whole.
    Shape step(float dt, const glm::vec3& wind, uint32_t seed, bool paper);
    float area() const; // drag area it adds to whoever holds it, m2
};
inline float umbrellaTurnsAt(uint32_t seed, bool paper) // m/s squarely into its open side
{
    return (paper ? 9.0f : 10.0f) + (paper ? 4.0f : 7.0f) * (float((seed * 2654435761u) >> 16) / 65535.0f);
}

// --- What holds a sign up ---
struct Fixings {
    struct One { glm::vec2 at{0.0f}; float holds = 0.0f; bool gone = false; }; // where, in the sign's x and y; N
    std::vector<One> all;
    float area = 1.0f, arm = 0.0f; // m2; how far its middle stands off what it hangs from
    float tired = 0.0f;            // 0..1 of its strength already spent by gusts
    int left() const;
    float load(float across) const; // N on the worst of them, wind square on at `across` m/s
    float breaksAt() const;         // the wind, m/s, that starts it
    // The gusts of dt; the index of one that lets go, or -1.
    int step(float dt, float across);
};
// The same sign always gets the same ones: most are sound, a few are rust under the paint.
Fixings fixingsFor(int shape, glm::vec2 size, uint32_t seed);

} // namespace deck::tokyo::aero
