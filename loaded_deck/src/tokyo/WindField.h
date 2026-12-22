#pragma once
// The typhoon among the buildings. Night.h says how hard it blows in the open; this
// says what reaches a spot in the streets: sheltered behind a block, funnelled along a
// street, turned back on itself across one, quicker round corners and over the roofs.
// Sources and the numbers that are only tuned: docs/WIND.md.
#include "../Night.h"
#include "City.h"

#include <array>
#include <unordered_map>

namespace deck::tokyo {

inline constexpr float kAir = 1.2f; // kg/m3

class WindField {
public:
    explicit WindField(const City& city); // before anything asks; about 60 ms
    // Each frame. Gusts roll downwind past `ear` in step with what weatherAt says (and
    // so with what is heard): upwind of it they have already come.
    void now(float hour, float seconds, const glm::vec3& ear);

    // m/s, gust and eddies and all; y is up.
    glm::vec3 at(const glm::vec3& p) const;
    // The same without the gusts: what a spot gets of `open` m/s in the open, blowing `toward`.
    glm::vec3 share(const glm::vec3& p, glm::vec2 toward) const;
    float gust(const glm::vec3& p) const; // over the mean, there and now
    float mean() const { return m_mean; }
    glm::vec2 toward() const { return m_toward; }
    // The roof over a spot, 0 in the open: quick enough for every leaf in the air.
    float roof(glm::vec2 p) const;
    // The push out of a wall near p (unit, or zero in the open).
    glm::vec2 outOf(glm::vec2 p) const;

private:
    static constexpr float kTile = 4.0f;
    static constexpr int kWays = 16, kFar = 25; // tiles looked along each way
    struct Spot { // what stands round a tile: it never changes, so it's worked out once
        std::array<uint8_t, kWays> clear{}; // tiles to the first wall
        std::array<uint8_t, kWays> tall{};  // and how high it is, half metres
        glm::vec2 along{1.0f, 0.0f};        // the street's own line
        float canyon = 0.0f;                // 0 a square .. 1 a slot between walls
        float walls = 0.0f;                 // mean height of what lines it, m
    };
    const Spot& spot(glm::vec2 p) const;
    float tile(int x, int z) const { return x < 0 || z < 0 || x >= m_wide || z >= m_deep ? 0.0f : float(m_roof[size_t(z) * size_t(m_wide) + size_t(x)]) * 0.5f; }

    std::vector<uint8_t> m_roof; // half metres
    glm::vec2 m_from{0.0f};
    int m_wide = 0, m_deep = 0;
    mutable std::unordered_map<uint32_t, Spot> m_spots;
    static constexpr int kPast = 40;
    std::array<float, kPast * 2 + 1> m_gusts{}; // every 8 m along the wind
    glm::vec3 m_ear{0.0f};
    glm::vec2 m_toward{0.0f, -1.0f};
    float m_mean = 0.0f, m_seconds = 0.0f;
};

} // namespace deck::tokyo
