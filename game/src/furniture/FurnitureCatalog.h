#pragma once
// The hand-built furniture catalogue: every piece modelled for Redline in
// Blender (assets/furniture/<group>/<piece>/), with its detail levels, its
// moving parts (doors, drawers, lids), the boxes it is solid in, its seats
// and its colour and wood variants. Read from disk once; nothing here draws
// or loads a model (FurnitureStream.h does), so the catalogue can be as long
// as we like. The format: docs/FURNITURE.md.

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox::furniture {

// A part that moves by itself: its node's name, and how.
struct MovingPart {
    enum class Kind { Hinge, Slide };
    std::string node;
    Kind kind = Kind::Hinge;
    glm::vec3 pivot{0.0f};            // hinge: a point on the axis (metres, the piece's own space)
    glm::vec3 axis{0.0f, 1.0f, 0.0f}; // hinge: the axis; slide: the way it travels (unit)
    float closed = 0.0f, open = 0.0f; // hinge: radians; slide: metres (closed = 0)
    int parent = -1;                  // the moving part it rides on (glass in a door), -1: none
    int behind = -1;                  // the part it is behind (a drawer inside a sliding door): shut before that one shuts
    int either = -1;                  // the part it takes turns with (two sliding doors): opening one shuts the other
    int with = -1;                    // the part it moves together with (a recliner's footrest with its back)
    std::string openWords, shutWords; // what E does to it, if its file says ("open the vise", "close the vise")
    int seat = -1;                    // a soft cushion: the seat that presses it down (`open` = how far); -1: not one
    glm::vec3 lo{0.0f}, hi{0.0f};     // its box, shut (from the model file; lo == hi: not known)
    static constexpr int kAnySeat = 1000; // `seat` of a cushion (or a bed's duvet) under every seat

    int tips = -1;                    // a tip-up seat (cinema): it stands up (open) unless someone sits on this seat
    float lumens = 0.0f, kelvin = 2700.0f; // over 0: a lamp or a screen (glow_...), lit when `open`; its light sits at `pivot`

    // What E does to it ("open the door", "turn the tap"), from its name; null: nothing by hand (a cushion, a
    // chair that swivels under you, a part that only rides on another).
    const char* action(bool opened) const;
    // A desk chair's top: it turns under whoever sits on it, and when it is brushed past.
    bool swivels() const { return kind == Kind::Hinge && node.find("swivel") != std::string::npos && std::abs(axis.y) > 0.9f; }

    // Where the part goes when it is `t` open (0 shut .. 1 wide open): p -> rotation * p + offset.
    void pose(float t, glm::mat3& rotation, glm::vec3& offset) const;
};

struct SolidBox {
    glm::vec3 centre{0.0f}, half{0.1f};
};

struct Seat {
    glm::vec3 position{0.0f}; // on the seat's surface
    float yaw = 0.0f;         // radians, the way someone sitting faces (0 = +Z)
};

struct SoftPart {
    std::string node;
    float press = 0.05f; // how far it gives under someone (metres)
};

// One material changed by a variant: a new tint, or a shared texture set instead of its own.
struct MaterialSwap {
    std::string material;
    bool tinted = false;
    glm::vec3 tint{1.0f};  // linear
    std::string sharedSet; // a folder under furniture/_shared, or empty
};
struct Variant {
    std::string name;
    std::vector<MaterialSwap> swaps;
    std::string gltf; // a finish with its own model file, <piece>_<finish>.gltf beside the piece's (full path), or empty
};

struct Piece {
    std::string id;     // "chesterfield_sofa": unique
    std::string group;  // "seating"
    std::string folder; // full path, no trailing slash
    std::string gltf;   // full path
    std::string shared; // full path of the _shared folder
    std::vector<MovingPart> moving;
    std::vector<float> resting() const; // how far open each moving part is left alone: shut, but its lamps lit and its tip-up seats up
    std::vector<float> rest;            // (the same, worked out once: scanCatalogue)
    std::vector<SolidBox> boxes;
    std::vector<Seat> seats;
    std::vector<SoftPart> soft;
    std::vector<Variant> variants; // besides the one as modelled
    std::string name; // as the shop lists it (a `name` line; else made from the id)
    // Where it goes: on the floor, on a wall with its underside `wallHeight` up, hung from the ceiling, or on
    // top of what is under it (a table lamp).
    enum class Stands { Floor, Wall, Ceiling, Top };
    Stands stands = Stands::Floor;
    float wallHeight = 1.4f;
    // A rocking chair: it rolls on runners of this radius (0: it doesn't rock), so far back and forward (radians).
    float rockRadius = 0.0f, rockBack = 0.0f, rockForward = 0.0f;
    // The whole piece, rocked back by `angle`: p -> rotation * p + offset.
    void rockPose(float angle, glm::mat3& rotation, glm::vec3& offset) const;
    int price = 0;    // dollars (a `price` line; else worked out from its kind and size)

    bool opens() const; // has it a door, a drawer or a lid (not just cushions)?
    // Its box, from the solid boxes (the piece's own space; a small cube if it has none).
    void extent(glm::vec3& lo, glm::vec3& hi) const;
    // Sends part `k` open or shut, and with it whatever is in its way (`goal`: per moving part).
    void work(size_t k, bool wide, std::vector<bool>& goal) const;
    // Must part `k` still wait on its way to `goal` for something in front of or behind it to get clear?
    bool waits(size_t k, const std::vector<bool>& goal, const std::vector<float>& open) const;
    // Where part `k` is when each part is `open` that far, with whatever it rides on.
    void partPose(size_t k, const std::vector<float>& open, glm::mat3& rotation, glm::vec3& offset) const;
    // The part a ray meets first (the piece's own space), of those E can move; none met: the one nearest to its
    // line if `nearest`. -1: none.
    int partAt(const glm::vec3& from, const glm::vec3& dir, const std::vector<float>& open, bool nearest) const;
    int variantIndex(const std::string& variant) const; // -1: as modelled (or no such variant)
};

// Reads one piece's <piece>.parts.txt. Bad lines are left out and named in `problems`.
void readParts(const std::string& text, Piece& out, std::vector<std::string>& problems);

// Gives a piece without a `name` or `price` line sensible ones.
void fillShopLines(Piece& piece);

// Every piece under `root` (assets/furniture), sorted by group, then name.
// Folders starting with "_" are not pieces. Empty if the folder doesn't exist.
std::vector<Piece> scanCatalogue(const std::string& root);

// What a node of a piece's file is, from its name.
struct NodeRole {
    enum class Surface { Solid, Glass, Glow, Mirror }; // glass_, glow_, and a mirror's glass (glass_mirror)
    int lod = -1;     // 0..2: only in that detail level; -1: in all of them
    Surface surface = Surface::Solid;
    std::string base; // the name without its _LODn ending
};
// `piece`: its id, as the fixed mesh is named after it ("glass_brass_coffee_table" is not a pane).
NodeRole nodeRole(const std::string& node, const std::string& piece = {});

} // namespace sandbox::furniture
