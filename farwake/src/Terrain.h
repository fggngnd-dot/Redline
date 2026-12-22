#pragma once
// A planet's ground: a height for every direction from its centre, worked out
// from the planet's numbers, less whatever has been blown out of it or dug.
// Pure maths, safe on any thread.
#include "Cosmos.h"

#include <memory>
#include <unordered_map>

namespace farwake {

// A change to the ground. Craters and digging take ground away (with a rim),
// levelling makes a flat pad at one height for a base.
struct Edit {
    enum Kind { Crater, Dig, Level, Raise };
    int kind = Crater;
    glm::dvec3 at{0.0};  // from the planet's centre, metres
    float radius = 3.0f; // Level: the flat part; it blends out over the same again
    float depth = 1.0f;  // Level: the height (over sea level) it is flat at
};
// Every edit of one planet, by where it is. Copied whole when one is added:
// workers keep the copy they started with.
class Edits {
public:
    void add(const Edit& e);
    float apply(const glm::dvec3& p, float height) const; // p from the planet's centre
    float scorch(const glm::dvec3& p) const;              // 0..1, how burnt the ground looks
    const std::vector<Edit>& all() const { return m_all; }

private:
    static constexpr double kCell = 48.0;
    std::vector<Edit> m_all;
    std::unordered_map<uint64_t, std::vector<int>> m_cells;
};
using EditsPtr = std::shared_ptr<const Edits>;

struct GroundLook {
    glm::vec3 color{0.5f}; // sRGB
    float rocky = 0.0f, glow = 0.0f;
};

class Terrain {
public:
    explicit Terrain(const Planet& p);
    const Planet& planet() const { return m_p; }
    // Height over sea level in a direction (unit, from the centre). detail < 1 skips the fine bumps (far patches).
    float height(const glm::dvec3& dir, const Edits* edits = nullptr, float smallest = 0.0f) const;
    // slope: 0 flat .. 1 a cliff.
    GroundLook look(const glm::dvec3& dir, float height, float slope, const Edits* edits = nullptr) const;
    // The ground's own up at a point.
    glm::dvec3 normal(const glm::dvec3& dir, const Edits* edits = nullptr, double step = 1.0) const;
    // How wet and warm a place is (what grows there), 0..1 each.
    glm::vec2 climate(const glm::dvec3& dir) const;

private:
    float craters(const glm::dvec3& p, double cell, uint32_t salt) const;
    Planet m_p;
    uint32_t m_seed;
};

} // namespace farwake
