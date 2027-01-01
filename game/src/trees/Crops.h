#pragma once
// The crops on Kaskaw's fields (trees/Fields.h says where and how far
// through the year each field is), drawn the way the woods are: copies of
// a small prepared library instead of every plant baked into the chunks.
//
//   Near (to ~45 m): row pieces, 2 m of a row (or of 8 drilled rows) each,
//   a real plant for every plant in the field: corn stalks with their
//   arching, two-ranked leaves turned across the row, tassels and husked
//   ears; soybeans' trifoliate leaves on bushy stems, gold in September,
//   bare brown pods after; wheat and alfalfa as dense cards painted with
//   their stems, heads and flowers. After the harvest, the stubble: corn's
//   cut stalks and the husks and leaves the combine threw over the ground,
//   wheat's golden straw, the alfalfa's cut rows drying in windrows and
//   its round bales. Two levels of detail, each piece sheared to the ground
//   under it (stalks stay upright on a slope), bending in its own wind.
//
//   Far (to ~1.5 km): one mesh a field block: each row a strip at the
//   crop's height (seen from above, young corn is green stripes on brown;
//   grown, a closed canopy), walls round the field's edge, coloured by the
//   crop's state. It steps aside (dithered) where the near pieces are.
//
// The ground under it all is turned soil (the terrain shader, GroundMeshes).

#include "trees/Fields.h"

#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>
#include <redline/Textures.h>

namespace sandbox {
class World;
}

namespace sandbox::trees {

// The crops' card atlas (wheat green, gold, young and stubble; alfalfa
// leafy, in bloom, cut and dormant), drawn when the game starts like the
// grass atlas; registerSurfaces adds it to the texture library.
redline::TextureLayerDesc cropAtlas();
void setCropAtlasLayer(int layer);
int cropAtlasLayer();

constexpr float kPieceLength = 2.0f; // m of row in one piece
constexpr int kCropVariants = 4;

// How many rows one piece holds, for a crop and row spacing.
int rowsPerPiece(Crop crop, float rowSpacing);

// A prepared piece: rows along +x from the origin, row k at z = k x spacing,
// feet on y = 0, built for a crop's look. `lod` 0 full detail, 1 lighter.
// `grow` (0..1) how far through the look (scaled again per instance).
redline::MeshData buildCropPiece(CropLook look, float rowSpacing, int rows, int variant, int lod);
// A windrow of cut hay (2 m of it) and a round bale (1.5 m across, 1.2 m wide, lying on its side).
redline::MeshData buildWindrow(int variant);
redline::MeshData buildBale(int variant);

// The far canopy of one field block (and its ploughed-through lanes on its
// low sides) on a day, in world space. Empty if nothing stands on it.
redline::MeshData buildCropSheet(const World& world, int bx, int bz, float dayOfYear);

class CropField {
public:
    static constexpr float kRange = 46.0f;      // near pieces out to here
    static constexpr float kFadeBand = 10.0f;   // the far sheet takes over over this
    static constexpr float kDetailRange = 13.0f; // full-detail pieces within this
    static constexpr float kSheetRange = 1600.0f;

    // The day (0..365) the fields are drawn at; rebuilt when it moves on.
    void setDay(float dayOfYear);
    void update(const World& world, const glm::vec3& view, int budget);
    void draw(const glm::vec3& view, std::vector<redline::MeshInstance>& instances, float time = 0.0f,
              const glm::vec3* forcedWind = nullptr) const;
    void clear();

    struct Stats {
        size_t tiles = 0, pieces = 0, drawn = 0, sheets = 0, sheetTriangles = 0, bales = 0;
    };
    const Stats& stats() const { return m_stats; }

    // A piece's place: where its row starts and how it sits on the ground.
    struct Piece {
        glm::vec3 origin{0.0f};
        glm::mat3 basis{1.0f};
        CropLook look = CropLook::Bare;
        uint8_t variant = 0;
        uint8_t key = 0;   // which spacing set (index into the library)
        float scale = 1.0f; // height scale
        bool windrow = false;
    };
    // The pieces of one 16 m tile of field (tests use it too).
    static void tilePieces(const World& world, int tx, int tz, float dayOfYear, std::vector<Piece>& out,
                           std::vector<glm::mat4>* bales = nullptr);
    static constexpr float kTile = 16.0f;

private:
    const redline::Mesh* mesh(const Piece& p, int lod) const;

    struct Tile {
        std::vector<Piece> pieces;
        std::vector<glm::mat4> bales;
        glm::vec2 lo{0.0f};
        int stamp = -1;
        uint32_t harvest = 0; // the harvest versions of the farm cells it touches, summed
    };
    struct Sheet {
        std::unique_ptr<redline::Mesh> mesh;
        glm::vec2 lo{0.0f}, hi{0.0f};
        int stamp = -1;
        uint32_t harvest = 0;
        float rows = 0.0f; // the shader's row stripes: spacing, + along X, - along Z
    };
    struct LibKey {
        CropLook look;
        int spacingKey;
    };
    // look x spacing set (0 corn/soy 30", 1 soy 15", 2 drilled) x variant x lod.
    std::vector<std::shared_ptr<redline::Mesh>> m_lib;
    std::vector<bool> m_libTried;
    std::array<std::shared_ptr<redline::Mesh>, kCropVariants> m_windrows, m_bales;
    std::unordered_map<uint64_t, Tile> m_tiles;
    std::unordered_map<uint64_t, Sheet> m_sheets;
    float m_day = 200.0f;
    int m_stamp = 0; // bumped when the day moves on enough to show
    uint32_t m_harvestSeen = 0; // harvestVersion() when the tiles were last checked against it
    mutable Stats m_stats;
    mutable std::vector<std::pair<int, int>> m_needed; // library slots asked for while drawing
};

} // namespace sandbox::trees
