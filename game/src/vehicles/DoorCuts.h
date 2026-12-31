#pragma once
// Which triangles of a handed-over car's lighter bodies are its real doors, hood and trunk.
//
// A handed-over car (tools/cars/newset) has its doors, hood and trunk as pieces of their own only in its full
// pack, which is read when one is within 20 m (OneOffDetail). Its light body (the one drawn past 9 m, and the
// one a dented or crashed car is drawn and bent from, softbody/DamageView) is one shell. DamageView used to cut
// door-shaped boxes out of it (CarStructure's panels) and swing them on a guessed hinge, so a door took bits of
// fender, sill and seat with it, and a door seen across the 9 m line jumped between the two (vvslov's 12-26
// playtest: "some take other chunks of the car with them, and some just tweak out").
//
// When the full pack is read, each triangle of the light body, its glass and its far body is matched to the
// nearest surface of the full pack: a door's, the hood's, the trunk's, or the rest. DamageView then cuts exactly
// those triangles out, and swings them on the pack's own hinges (posePieces).

#include "../CarModels.h"

#include <redline/Mesh.h>

#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {

struct DoorCut {
    int packVersion = -1;   // the light copy's CarModelData::packVersion it was matched against
    int generation = 0;     // a new one for each cut made (so a split cut before it is cut again)
    // Per variant (0 light body, 1 its glass, 2 far body), per triangle: the panel it belongs to, as a
    // softbody::PartKind (0 hood, 1 trunk, 2..5 doors front left, front right, rear left, rear right), or -1.
    std::array<std::vector<int8_t>, 3> panel;
    std::array<int, 6> part{{-1, -1, -1, -1, -1, -1}}; // per panel: its piece in CarModelData::parts (the hinge)
    // A Collection one-off (tools/cars/oneoffs) has no .parts: its panels turn on CarModelData::hinges, mirrored
    // for the right side, as OneOffDetail swings them up close. Each panel's hinge, for both kinds of car.
    bool collection = false;
    std::array<PieceHinge, 6> hinge{};
};

// The light meshes a cut is matched for, copied when the full pack is sent for (positions and triangles only).
struct DoorCutSource {
    int model = -1, packVersion = -1;
    std::array<std::vector<glm::vec3>, 3> points; // per triangle corner, car frame (origin added)
    std::vector<std::string> partNames;
    std::vector<int> partParent;
    std::vector<PieceDriver> partDriver;
    std::vector<int> partWhich;
    bool collection = false;          // a Collection one-off: the parts above stand for its named panels
    std::array<PieceHinge, 6> hinge{}; // per panel (the right side's already mirrored)
};
DoorCutSource doorCutSource(int model, const CarModelData& md);

// Whether the model has real panels to match: a handed-over car with .parts, or a Collection one-off with hinges.
bool doorCutWanted(const CarModelData& md);

// The panel (as DoorCut::panel) a piece of the full pack belongs to, glass included, or -1.
int doorPanelOf(const DoorCutSource& src, const std::string& piece);

// On any thread: matches the full pack's meshes (name, mesh) against the source and publishes the result.
void makeDoorCut(const DoorCutSource& src, const std::vector<std::pair<std::string, redline::MeshData>>& full);

// Reads the model's full pack on a thread of its own and makes its cut, unless one is made or on its way for that
// light copy (a car seen with a door open, or dented, before anyone came within 20 m of one: main thread).
void requestDoorCut(int model, const CarModelData& md);

// The model's cut, or null if none has been made (any thread).
std::shared_ptr<const DoorCut> doorCut(int model);

} // namespace sandbox
