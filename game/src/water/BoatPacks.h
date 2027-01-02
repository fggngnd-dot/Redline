#pragma once
// vvslov's handed-over boats (boats-ships-*-models-*.zip), converted by tools/boats/convert_boat.py into packs that
// live in private storage (Redline-Vehicles, folder packs/) and reach the game through cmake/VehiclePacks.cmake, in
// bin/assets/vehicles/<slug>/:
//
//   <slug>.boat             how the pieces move (pivot, axis, limits, parent), the named points (helm, seats,
//                           engines, propellers), the model's size and its hull below the waterline (text)
//   <slug>.boatpack         LOD1-3, every moving piece on its own ("<piece>@<lod>"), windows apart ("_glass")
//   <slug>.near.boatpack    the full model ("<piece>@0")
//
// Pack frame: +Z the bow, +Y up, +X port, the waterline at y = 0 (as the files have it). The physics' hull frame
// (BoatHull.h) has its keel at the transom at y = 0 and the hull centred on z = 0: packToHull() moves one onto the
// other. Without the pack (a clone with no access to the private storage) a boat is drawn as it was, from code.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::water {

struct BoatPiece {
    enum class Kind { Fixed, Turn, Spin, Slide };
    std::string name, parent;
    int parentIndex = -1; // into BoatPackInfo::pieces (-1: the body)
    Kind kind = Kind::Fixed;
    glm::vec3 pivot{0.0f}, axis{0.0f, 1.0f, 0.0f};
    float lo = 0.0f, hi = 0.0f; // a turn's travel (degrees)
    glm::vec3 slide{0.0f};      // a slide's whole travel (metres)
};

struct BoatPackInfo {
    std::string slug, name, key;
    glm::vec3 boundsLo{0.0f}, boundsHi{0.0f}; // the whole model (pack frame)
    glm::vec3 hullLo{0.0f}, hullHi{0.0f};     // its fixed body: hull, deck and what's built on
    glm::vec3 wetLo{0.0f}, wetHi{0.0f};       // the body below the waterline
    std::vector<BoatPiece> pieces;
    std::map<std::string, glm::vec3> points; // helm, seat_*, engine*, propeller*, waterline

    int piece(const std::string& n) const
    {
        for (size_t i = 0; i < pieces.size(); ++i)
            if (pieces[i].name == n)
                return int(i);
        return -1;
    }
    const glm::vec3* point(const std::string& n) const
    {
        auto it = points.find(n);
        return it == points.end() ? nullptr : &it->second;
    }
    // The pack frame's origin in the hull frame: the model's keel on the hull's keel, centred along its length.
    glm::vec3 packToHull(float keel = 0.0f) const { return {0.0f, -wetLo.y - keel, -0.5f * (hullLo.z + hullHi.z)}; }
    // The model's draft as built (its waterline above its keel, m); with a fin keel `keel` deep, above the canoe body.
    float draft(float keel = 0.0f) const { return -wetLo.y - keel; }
};

// The pack's .boat file, read once (null when the pack isn't there).
const BoatPackInfo* boatPackInfo(const std::string& slug);
// The pack's meshes, "<piece>@<lod>" (near = the full model). Empty if missing.
std::vector<std::pair<std::string, redline::MeshData>> readBoatPack(const std::string& slug, bool near);
// The helm's steering wheel rim radius where hands hold it (m), measured off the full model once it's been read;
// 0 until then, or with no wheel.
float helmWheelRim(const std::string& slug);

} // namespace sandbox::water
