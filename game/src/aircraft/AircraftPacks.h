#pragma once
// vvslov's handed-over aircraft (aircraft-models-*.zip), converted by tools/aircraft/convert_aircraft.py into packs
// that live in private storage (Redline-Vehicles, folder packs/) and reach the game through
// cmake/VehiclePacks.cmake, in bin/assets/vehicles/<slug>/:
//
//   <slug>.air              how the pieces move (pivot, axis, limits, parent), the named points (seats, lamps,
//                           hubs), the ground data, the painted skins and the walkable cabin's box (text)
//   <slug>.airpack          LOD1-3, every moving piece on its own ("<piece>@<lod>")
//   <slug>.near.airpack     the full model ("<piece>@0"), the lounge's dance floor by colour ("dance_<tile>@0" lit,
//                           "dance_<tile>_off@0" dark) and the cabin's walkable inside ("collide@0")
//   skin_<x>_color.jpg, skin_<x>_normal.png, skin_<x>_orm.jpg: the drawn paint (texture layers)
//
// Aircraft frame: +Z the nose, +Y up, +X the left wing, origin on the thrust line with the aircraft level (as
// the files have it). A painted vertex carries material 200 + k (skin k) in the pack; reading turns it into
// a plain surface on the skin's texture layer.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace redline {
class TextureLibrary;
}

namespace sandbox::aircraft {

struct AirPiece {
    enum class Kind { Fixed, Turn, Spin, Slide, Path };
    std::string name, parent;
    int parentIndex = -1;  // into AirPackInfo::pieces (-1: the body)
    Kind kind = Kind::Fixed;
    glm::vec3 pivot{0.0f}, axis{1.0f, 0.0f, 0.0f};
    float lo = 0.0f, hi = 0.0f;      // a turn's travel (degrees)
    glm::vec3 slide{0.0f};           // a slide's whole travel (metres)
    std::vector<glm::vec3> path;     // a path's points (offsets from rest, metres)
};

struct AirPackInfo {
    std::string slug, name, key;
    glm::vec3 boundsLo{0.0f}, boundsHi{0.0f};
    float noseUpDeg = 0.0f, wheelRadius = 0.5f;
    glm::vec3 mainWheel{0.0f}; // the main wheels' centre (one side, +X)
    std::vector<AirPiece> pieces;
    std::map<std::string, glm::vec3> points; // seat_*, light_*, hub_*
    struct Skin {
        std::string color, normal, orm; // file names in the pack's folder ("-": none)
        int layer = -1;                 // its texture layer once registered
    };
    Skin skins[3];
    bool hasCabin = false;
    float cabinHalfWidth = 0.0f, cabinLoY = 0.0f, cabinHiY = 0.0f, cabinLoZ = 0.0f, cabinHiZ = 0.0f;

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
    // Height of the aircraft-frame origin above the ground standing on its wheels (gear down, at rest).
    float originAboveGround() const { return -(mainWheel.y - wheelRadius); }
    float length() const { return boundsHi.z - boundsLo.z; }
    float height() const { return boundsHi.y - boundsLo.y; }
};

// The pack's .air file, read once (null when the pack isn't there: a clone without access).
const AirPackInfo* airPackInfo(const std::string& slug);
// Puts every aircraft's painted skins in the texture library (before TextureLibrary::build).
void registerAircraftTextures(redline::TextureLibrary& lib);
// The pack's meshes, "<piece>@<lod>" (near = the full model), skins on their texture layers. Empty if missing.
std::vector<std::pair<std::string, redline::MeshData>> readAirPack(const std::string& slug, bool near);

} // namespace sandbox::aircraft
