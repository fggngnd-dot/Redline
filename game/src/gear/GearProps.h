#pragma once
// The equipment's 3D models: every tool from assets/models/gear/gear_kit.gltf
// (Blender, tools/blender/make_gear_kit.py), one mesh per item and per moving
// part (the cut-off wheel, the snap gun's trigger, the reel's spool, the
// drone's rotors). Colours, roughness and metal come from each part's
// material; ambient occlusion is baked into the vertex colours, so the kit
// takes no texture sets. A stand-in box at the real size if the file is missing.

#include "gear/Gear.h"

#include <redline/Mesh.h>

#include <memory>
#include <string>
#include <unordered_map>

namespace sandbox::gear {

class GearProps {
public:
    // Loads the kit (needs the graphics device). False (and stand-ins) if it can't be read.
    bool build(const std::string& path);
    // A node's mesh ("cutoff", "cutoff.wheel"); nullptr if there is none.
    const redline::Mesh* mesh(const std::string& node) const;
    const redline::Mesh* item(GearId id) const { return mesh(gearInfo(id).node); }
    const redline::Mesh* mask(MaskKind k) const { return mesh(maskInfo(k).node); }
    bool loaded() const { return m_loaded; }
    int parts() const { return int(m_meshes.size()); }

    // CPU-side mesh data (tests read the kit without a graphics device).
    static bool loadKit(const std::string& path, std::unordered_map<std::string, redline::MeshData>& out, std::string* error = nullptr);

private:
    std::unordered_map<std::string, std::unique_ptr<redline::Mesh>> m_meshes;
    bool m_loaded = false;
};

} // namespace sandbox::gear
