#pragma once
// Wild grass and wildflowers on the open country, close to the camera.
//
// Each tuft is a few crossed "cards" carrying a picture of grass blades (or
// weeds with orange, yellow and white flowers), cut out along the blades'
// outlines like the trees' leaves. The pictures are drawn by the game when
// it starts, in a 2 x 2 atlas.
//
// The tufts are built in 8 m cells around the camera (dense within ~28 m,
// sparser and smaller out to ~64 m) and forgotten as the camera moves on,
// so the whole countryside can be covered without storing it. Grass grows
// only where the ground is grass: not on roads, beaches, rock, water,
// trails or the yards of places, and not in towns.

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
#include <redline/Textures.h>

namespace sandbox {

// The grass atlas (colour, normal and outline maps): registerSurfaces adds
// it to the texture library as Surfaces::grassCards.
redline::TextureLayerDesc grassAtlas();

// How much wild grass grows at p (0 none .. 1 a full meadow), and the
// ground's height there as the terrain mesh draws it.
float grassAmount(const World& world, glm::vec2 p, float& groundHeight);

// One tuft standing on `base`: picture 0 green grass, 1 dry grass, 2 orange
// wildflowers, 3 tall weeds; `cards` crossed cards (2 or 3).
void grassTuft(redline::MeshBuilder& mb, glm::vec3 base, uint64_t seed, int picture, float height, int cards = 3);

// The tufts of one 8 m cell (cell (cx, cz) covers origin + [cx, cx + 1) * 8 m).
// sparse: the outer ring, fewer and smaller tufts.
redline::MeshData grassCell(const World& world, int cx, int cz, bool sparse);

class GrassField {
public:
    static constexpr float kCell = 8.0f;
    static constexpr float kDenseRange = 28.0f; // dense tufts out to here
    static constexpr float kRange = 64.0f;      // sparse ones out to here

    // Builds up to `budget` missing cells near `view` (nearest first) and
    // drops cells left far behind.
    void update(const World& world, const glm::vec3& view, int budget);
    // Adds the cells near `view` to a frame's draws (flag 128: fades out with
    // distance; flag 1024: each cell bends in the wind where it is, from
    // trees::localWindAt at `time`, or `forcedWind` everywhere).
    void draw(std::vector<redline::MeshInstance>& instances, const glm::vec3& view, float time = 0.0f,
              const glm::vec3* forcedWind = nullptr) const;
    void clear() { m_cells.clear(); }
    size_t cellCount() const { return m_cells.size(); }

private:
    struct Cell {
        std::unique_ptr<redline::Mesh> mesh; // null: no grass here
        bool sparse = false;
    };
    std::map<std::pair<int, int>, Cell> m_cells;
    uint32_t m_craterVersion = 0; // World::craterVersion the cells were grown for
};

} // namespace sandbox
