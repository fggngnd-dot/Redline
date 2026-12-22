#pragma once
// The casino's furniture. Each piece comes from the modelled kit
// (assets/deck/models/fathom_kit.gltf, made by tools/blender) when it is there; otherwise
// from a plainer shape built here to the same sizes.
//
// Metres, +y up, the front faces +z, the origin on the floor under the middle
// unless said otherwise in docs/DESIGN.md.
#include "Look.h"

#include <redline/Mesh.h>

#include <map>
#include <memory>
#include <string>

namespace deck {

class Kit {
public:
    // Before TextureLibrary::build: reads the kit's parts and their textures.
    void load(redline::TextureLibrary& lib);
    // After the renderer exists and registerLook has run: puts every part on the card.
    void upload();
    const redline::Mesh* mesh(const std::string& name) const;
    // The part as data, for building it into the room.
    const redline::MeshData& data(const std::string& name) const;
    bool modelled(const std::string& name) const { return m_fromFile.contains(name); }

private:
    std::map<std::string, redline::MeshData> m_data;
    std::map<std::string, bool> m_fromFile;
    std::map<std::string, std::unique_ptr<redline::Mesh>> m_mesh;
};

// Where the moving parts of a machine sit, from its origin.
namespace machine {
inline constexpr float kReelR = 0.13f, kReelW = 0.092f;
inline constexpr glm::vec3 kReel{0.0f, 1.08f, 0.065f}; // the middle reel's axle
inline constexpr float kReelPitch = 0.104f;
inline constexpr glm::vec3 kLever{0.262f, 0.98f, 0.02f};
inline constexpr glm::vec3 kPusherBed{0.0f, 0.98f, 0.30f}; // the coin bed's own origin
inline constexpr glm::vec3 kNeedle{0.0f, 0.0f, 0.045f};
} // namespace machine

} // namespace deck
