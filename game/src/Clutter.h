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
        m_leaves.clear();
        m_leafWarm = false;
    }
    // Autumn S11: what the season is doing here. `falling` 0..1 how hard the
    // leaves are coming off the trees (WeatherSystem::leafFall), `onTrees` the
    // share still up there, `trees` how treed this spot is (0..1), `onGround`
    // the cover underfoot, `fresh` its colour (1 gold/red .. 0 brown), `wet`.
    void setAutumn(float falling, float onTrees, float trees, float onGround, float fresh, float wet)
    {
        m_autumn = {falling, onTrees, trees, onGround, fresh, wet};
    }
    size_t leafCount() const { return m_leaves.size(); }
    // Falling (in the air) leaves now, and the ground leaves the wind has moved
    // how far in all (tests).
    int leavesInAir() const;
    float leafTravel() const { return m_leafTravel; }
    // Where the leaves still in the air are (tests, debugging).
    std::vector<glm::vec3> airLeafPositions() const;
    static constexpr int kMaxLeaves = 180;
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
    // A single leaf: fluttering down (a falling leaf swings side to side like a
    // pendulum and tumbles now and then), then lying or skittering in the wind.
    struct Leaf {
        glm::vec3 position{0.0f};
        glm::vec3 velocity{0.0f};
        glm::vec2 swingDir{1.0f, 0.0f};
        float phase = 0.0f, rate = 4.5f, amp = 0.4f, sink = 1.0f;
        float yaw = 0.0f, tilt = 0.0f, tumble = 0.0f, tumbleRate = 0.0f;
        float hop = 0.0f, hopSpeed = 0.0f;
        float life = 0.0f; // s left once it's on the ground and still
        bool down = false;
        int colour = 0;
        uint32_t seed = 0;
    };
    struct Autumn {
        float falling = 0.0f, onTrees = 0.0f, trees = 0.0f, onGround = 0.0f, fresh = 0.0f, wet = 0.0f;
    };
    void updateLeaves(const World& world, const glm::vec3& view, float time, float dt);
    std::vector<Leaf> m_leaves;
    Autumn m_autumn;
    float m_leafSpawn = 0.0f, m_blowSpawn = 0.0f, m_leafTravel = 0.0f;
    bool m_leafWarm = false; // the air already full of leaves when the camera arrives
    glm::vec2 m_leafView{0.0f};
    std::unique_ptr<redline::Mesh> m_leafMesh[5];
    std::map<std::pair<int, int>, Cell> m_cells;
    std::vector<Loose> m_loose;
    std::unique_ptr<redline::Mesh> m_sheet, m_cup;
    bool m_meshes = true;
    uint32_t m_nextSeed = 1;
    float m_spawnClock = 0.0f;
    float m_travel = 0.0f;
};

} // namespace sandbox
