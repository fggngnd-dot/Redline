#pragma once

// Seasons S12: what houses put up for the holidays, near the camera.
//
// Each suburban house rolls its own habits from its lot (does it decorate for
// Christmas at all, how keen it is: first up and last down, colour or warm
// white bulbs, a wreath, an inflatable snowman; pumpkins, carved
// jack-o'-lanterns, orange and purple lights; marigolds and papel picado for
// Dia de Muertos in Pilsner and La Villita; an electric candle in every
// front window at Christmas; a menorah in the window lit one more bulb each
// night of Hanukkah; mums, a hay bale and corn stalks on autumn porches; red
// lanterns under the eaves for Lunar New Year in the Lantern Quarter). The calendar (weather/Holidays)
// says what's up today. Bulbs and jack-o'-lanterns light at dusk and go off
// at bedtime; a few stay on all night.
//
// Built per block, like the street clutter, for blocks within ~160 m, and
// rebuilt when the day changes.

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <vector>

namespace sandbox {

class World;

class HolidayDecor {
public:
    static constexpr float kRange = 160.0f;

    explicit HolidayDecor(bool meshes = true) : m_meshes(meshes) {}

    // Builds up to `budget` missing blocks near `view` for the day (0-based day
    // of the year), drops far ones, and rebuilds everything when the day turns.
    void update(const World& world, const glm::vec3& view, float dayOfYear, int budget);
    // The lights follow the clock: `hour` of the day, today's sunset.
    void draw(std::vector<redline::MeshInstance>& out, const glm::vec3& view, float hour, float sunsetHour) const;
    void clear() { m_blocks.clear(); }

    // What's up in the blocks built so far (tests).
    struct Counts {
        int houses = 0, lightStrings = 0, bulbs = 0, wreaths = 0, snowmen = 0, pumpkins = 0, lanterns = 0, ofrendas = 0;
        int candles = 0, menorahs = 0, menorahLit = 0, autumnPorches = 0, redLanterns = 0;
    };
    Counts counts() const;
    // How many bulbs would glow at `hour` (tests: on at dusk, off at bedtime).
    int bulbsLit(float hour, float sunsetHour) const;

    // One house's decorations, standalone (tests, the lineup shot).
    static void decorateHouse(const World& world, int bx, int bz, size_t lot, int day, int year, redline::MeshData* base,
                              redline::MeshData* bulbsOff, redline::MeshData* bulbsOn[3], Counts& counts);

    // The Lantern Quarter's shopfronts (Lunar New Year lanterns), for one block.
    static void decorateShopfronts(const World& world, const struct BlockPlan& plan, int day, int year, redline::MeshData* base, Counts& counts);

private:
    struct Block {
        std::unique_ptr<redline::Mesh> base;       // wreaths, pumpkins, inflatables (always drawn)
        std::unique_ptr<redline::Mesh> off;        // every bulb, unlit (day, or after bedtime)
        std::unique_ptr<redline::Mesh> on[3];      // lit bulbs by keenness: on early/off late as the house goes
        int bulbs[3] = {0, 0, 0};
        Counts counts;
        glm::vec2 centre{0.0f};
    };
    std::map<std::pair<int, int>, Block> m_blocks;
    int m_day = -1;
    bool m_meshes = true;
};

} // namespace sandbox
