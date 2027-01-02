#pragma once
// Portals P4: rooms and openings for hand-built interiors (a Blender model, a
// landmark's insides), which have no generated FloorPlan to work them out from.
// A small text file beside the model says what InteriorSystem's portal culling
// needs, in the model's own space (metres, +Y up, the same axes as the model):
//
//   # redline portals 1
//   cell lobby   -6 0 -4   6 4.2 4      # a box: min x y z, max x y z (several lines
//   cell lobby    6 0 -1   9 4.2 1      #   with one name: the union of those boxes)
//   cell stair   -8 0 -4  -6 12 -1
//   court yard   10 0 -4  18 20 4       # open to the sky: seen into, it counts as outside
//   portal lobby outside  -1 0 -4  1 0 -4  1 2.4 -4  -1 2.4 -4  door front   # 4 corners round the opening
//   portal lobby outside   3 1 4   5 1 4   5 2.6 4   3 2.6 4   window
//   portal lobby stair    -6 0 -3 -6 0 -2 -6 2.1 -2 -6 2.1 -3
//
// `portal A B x y z (x4) [door NAME] [window]`: B may be `outside`. A portal
// named `door NAME` is shut when the game says that leaf is (a shut door blocks
// the view; a glazed one should be left without a door name). Lines starting
// with # and the rest of a line after # are comments. Cells are axis-aligned
// boxes in model space; the placement (PortalSet::place) may turn them any way.
// Full guide: docs/wiki/The-World.md, "Portal files".

#include "interiors/Portals.h"

#include <glm/mat4x4.hpp>
#include <string>
#include <vector>

namespace sandbox::interiors {

struct PortalFile {
    struct Cell {
        std::string name;
        std::vector<redline::Bounds> boxes; // model space
        bool court = false;
    };
    struct Opening {
        int a = -1, b = -1;   // cells (b = -1: outside)
        glm::vec3 corner[4]{}; // model space
        int door = -1;        // index into doors (-1: none)
        bool window = false;
    };
    std::vector<Cell> cells;
    std::vector<Opening> portals;
    std::vector<std::string> doors; // the door names used, in order
};

// Reads a portal file's text. On a bad line: false, with `error` naming the line and what's wrong.
bool parsePortalFile(const std::string& text, PortalFile& out, std::string& error);

// A file placed in the world: the graph the visibility functions take (seeFrom, seeInFrom,
// reachOutside with any PlacedPlan, which they don't read), and the cell a point is in.
struct PortalSet {
    PortalFile file;
    glm::mat4 toWorld{1.0f}, toModel{1.0f};
    PortalGraph graph; // world space

    void place(const glm::mat4& modelToWorld);
    int cellContaining(const glm::vec3& world) const;
};

} // namespace sandbox::interiors
