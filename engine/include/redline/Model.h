#pragma once
// Loading 3D models made in other tools (Blender, Poly Haven, ...) from
// glTF 2.0 files, the open standard for game-ready models.

#include "redline/Mesh.h"
#include "redline/Textures.h"

#include <string>
#include <vector>

namespace redline {

struct ModelLoadOptions {
    Material material = Material::Plain; // shading for the whole model
    float scale = 1.0f;                  // glTF is in metres; scale if the model isn't
    bool groundAtZero = false;           // move it so its lowest point sits at y = 0
    bool centerXZ = false;               // move it so it's centred on x = z = 0
    // Only these parts (glTF node names); empty = all. Many asset files hold
    // several variants side by side (clean and rusty, say): pick one.
    std::vector<std::string> nodes;
};

// Loads every mesh of a glTF 2.0 file (.gltf with its .bin and textures, or
// a single .glb) into one MeshData, with each part placed where the file
// puts it. Each glTF material becomes a texture set in `textures` (colour,
// normal and metal/roughness/occlusion maps), so call this before
// TextureLibrary::build(). Returns false (with a reason) if it can't be read.
bool loadGltfModel(const std::string& path, TextureLibrary& textures, MeshData& out,
                   const ModelLoadOptions& options = {}, std::string* error = nullptr);

} // namespace redline
