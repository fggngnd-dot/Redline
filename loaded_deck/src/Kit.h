#pragma once
// Modelled things by name. The casino's furniture and machines are made by
// tools/blender/make_fathom_kit.py: assets/models/fathom_kit.gltf, with every size and
// pivot in fathom_kit.json beside it. The streets have a kit too: docs/STREET-KIT.md.
//
// Metres, +y up, the front faces +z, the origin on the floor under the middle
// unless the json says otherwise.
#include "Look.h"

#include <redline/Mesh.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace deck {

class Kit {
public:
    struct Piece {
        const redline::Mesh* mesh;
        bool glass; // drawn see-through
    };
    // Before TextureLibrary::build: reads the kit's parts and their textures.
    bool load(redline::TextureLibrary& lib, const std::string& file = "fathom_kit.gltf");
    // After the renderer exists and registerLook has run: puts every part on the card.
    void upload();
    // A thing with the lamps and panes that never leave it. Parts that move
    // ("ballast_valve.wheel") are asked for by their own names.
    const std::vector<Piece>& whole(const std::string& name) const;
    // The part as data, for building it into the room.
    const redline::MeshData& data(const std::string& name) const;

private:
    std::map<std::string, redline::MeshData> m_data;
    std::map<std::string, std::unique_ptr<redline::Mesh>> m_mesh;
    std::map<std::string, std::vector<Piece>> m_whole;
};

// Where the moving parts of a machine sit, from its origin.
namespace machine {
inline constexpr glm::vec3 kReel{0.0f, 1.16f, -0.005f}; // the middle reel's axle
inline constexpr float kReelPitch = 0.075f;
inline constexpr glm::vec3 kLever{0.236f, 1.10f, -0.02f};
inline constexpr float kLeverPull = 1.2217f;               // 70 degrees about x
inline constexpr glm::vec3 kPusherBed{0.0f, 0.90f, 0.06f}; // the coin bed's own origin
inline constexpr glm::vec3 kPusherShelf{0.0f, 0.911f, -0.105f}; // the shelf's middle when it's in
} // namespace machine

} // namespace deck
