#pragma once
// Loading 3D models made in other tools (Blender, Poly Haven, ...) from
// glTF 2.0 files, the open standard for game-ready models.

#include "redline/Mesh.h"
#include "redline/Textures.h"

#include <map>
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
    // Read the red channel of COLOR_0 as baked ambient occlusion (linear, 1 = open)
    // and multiply it into the colour: for shared, tiling textures, whose ARM map
    // can't hold one model's own shade.
    bool vertexOcclusion = false;
    // New colours for materials, by glTF material name (sRGB, 0..1), instead of the file's own base colour factor.
    std::map<std::string, glm::vec3> tints;
    // Another shading than `material` for some of them, by glTF material name.
    std::map<std::string, Material> materials;
    // Name each texture set by its image files instead of by model and material, so every model whose
    // materials point at the same images (a kit's shared sets, ../../_shared/<set>/...) uses one layer.
    bool shareTexturesByImage = false;
};

// Loads every mesh of a glTF 2.0 file (.gltf with its .bin and textures, or
// a single .glb) into one MeshData, with each part placed where the file
// puts it. Each glTF material becomes a texture set in `textures` (colour,
// normal and metal/roughness/occlusion maps), so call this before
// TextureLibrary::build(). Returns false (with a reason) if it can't be read.
bool loadGltfModel(const std::string& path, TextureLibrary& textures, MeshData& out,
                   const ModelLoadOptions& options = {}, std::string* error = nullptr);

// The same, but each node of the file (by name) as its own MeshData, placed
// where the file puts it: `names[i]` is the node that `out[i]` came from.
// One read of the file, for kits that hold many separate parts. The options'
// `nodes` filter is ignored; groundAtZero / centerXZ apply to each part alone.
bool loadGltfParts(const std::string& path, TextureLibrary& textures, std::vector<std::string>& names,
                   std::vector<MeshData>& out, const ModelLoadOptions& options = {}, std::string* error = nullptr);

// Just where each node with a mesh is, and how big, from the file's header: nothing else is read, so it is quick.
bool gltfNodeBounds(const std::string& path, std::vector<std::string>& names, std::vector<Bounds>& out);

} // namespace redline
