#pragma once
// Street clutter close to the camera: the small, lived-in mess that makes a
// city street read as real at walking height (GTA and RDR2 scatter it the
// same way, procedurally, only near the player).
//
//   - Litter in the gutters: crumpled paper, flattened cups, cans, bottles,
//     newspaper, cigarette butts and drifts of dead leaves against the kerb.
//   - A little on the sidewalks (they get swept), more downtown and in the
//     industrial south, almost none in quiet suburbs.
//   - Loose sheets of paper and empty cups that the wind (Weather.h windAt)
//     picks up and skitters along the street, hopping over the kerb.
//
// Like the wild grass (Grass.h), it's built in 8 m cells around the camera
// and forgotten as the camera moves on, so the whole city has it without
// storing any of it. Every cell comes out the same each time (seeded by its
// position).

#include "World.h"

#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

namespace sandbox {

// How littered the street is at p (0 spotless .. 1 a neglected downtown gutter).
float litterAmount(const World& world, glm::vec2 p);

// The clutter of one 8 m cell (cell (cx, cz) covers origin + [cx, cx + 1) * 8 m).
// `pieces` counts what was put down (for tests).
redline::MeshData clutterCell(const World& world, int cx, int cz, int* pieces = nullptr);

class ClutterField {
public:
    static constexpr float kCell = 8.0f;
    static constexpr float kRange = 48.0f;      // static clutter out to here
    static constexpr float kLooseRange = 30.0f; // wind-blown pieces live within this
    static constexpr int kMaxLoose = 14;

    // meshes = false: the layout and the wind only, no graphics (headless tests).
    explicit ClutterField(bool meshes = true);

    // Builds up to `budget` missing cells near `view` (nearest first), drops
    // cells left behind, and blows the loose pieces along with the wind.
    void update(const World& world, const glm::vec3& view, float time, float dt, int budget);
    // Adds the cells and loose pieces near `view` to a frame's draws.
    void draw(std::vector<redline::MeshInstance>& instances, const glm::vec3& view) const;
    void clear()
    {
        m_cells.clear();
        m_loose.clear();
    }
    size_t cellCount() const { return m_cells.size(); }
    size_t looseCount() const { return m_loose.size(); }
    // How far the loose pieces have travelled in all (for tests: the wind moves them).
    float looseTravel() const { return m_travel; }
    std::vector<glm::vec3> loosePositions() const;

private:
    struct Cell {
        std::unique_ptr<redline::Mesh> mesh;
    };
    struct Loose {
        glm::vec3 position{0.0f};
        glm::vec3 velocity{0.0f};
        float yaw = 0.0f, roll = 0.0f, spin = 0.0f;
        float hop = 0.0f;     // height above the ground
        float hopSpeed = 0.0f;
        int kind = 0;         // 0 a sheet of paper, 1 a cup
        uint32_t seed = 0;
    };
    std::map<std::pair<int, int>, Cell> m_cells;
    std::vector<Loose> m_loose;
    std::unique_ptr<redline::Mesh> m_sheet, m_cup;
    bool m_meshes = true;
    uint32_t m_nextSeed = 1;
    float m_spawnClock = 0.0f;
    float m_travel = 0.0f;
};

} // namespace sandbox
