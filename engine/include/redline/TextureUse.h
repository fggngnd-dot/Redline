#pragma once
// Which texture sets the camera comes close enough to for their top mip to show, worked out on the CPU from what
// is drawn (like a texture streamer's "wanted mip"): for each drawn mesh, each set it uses, how finely
// (Mesh::layerDensity), the set's tiling and size, and how far the mesh is from the camera, give the finest mip
// a pixel there would read. Meshes off screen count only within a few metres (the camera can turn).
//
// The measuring half of loading the top mips by distance: it logs how many sets want their top mip now and over
// the run, and what holding only those would save.
#include "redline/Mesh.h"
#include "redline/Renderer.h"

#include <cstdint>
#include <string>
#include <vector>

namespace redline {

class TextureUseMeter {
public:
    // The sets: uv scale (1 / tile metres) of each, their names (for the report) and the size of their top mip.
    void setLayers(std::vector<float> uvScale, std::vector<std::string> names, uint32_t size);
    // Measure as if the picture were this many pixels tall (0: the viewport's own), e.g. 1440 for a 2560 x 1440
    // screen while the run itself draws small.
    void setScreenHeight(int pixels) { m_height = pixels; }
    bool ready() const { return m_size > 0 && !m_uvScale.empty(); }
    // One frame's draws. `mipBias` as the renderer samples (negative = sharper, e.g. under upscaling).
    void note(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances, const CameraView& camera,
              glm::ivec2 viewport, float mipBias, double now);

    struct Summary {
        int sets = 0;
        int topNow = 0;        // sets whose top mip shows in the last noted frame
        int topRecent = 0;     // ... at any time in the last 10 s (what a streamer would hold)
        int topEver = 0;       // ... at any time in the run
        int secondNow = 0;     // sets that want mip 1 (but not 0) now
        double allMB = 0.0;    // every set with all its mips
        double recentMB = 0.0; // top mips only for the sets of the last 10 s, the rest from mip 1
    };
    Summary summary() const;
    // The finest mip each set wanted in the last noted frame (99 = not drawn near), looking ahead along the camera's
    // speed (a set the camera will be next to in ~1.5 s already counts): for Renderer::wantTextureMips.
    const std::vector<float>& wanted() const { return m_now; }
    // "N of M sets want their top mip now (K in 10 s, J in the run): X MB instead of Y"
    std::string line() const;
    // Every set seen, finest mip it wanted and for how long its top mip did, finest first.
    std::string report(int top = 60) const;

private:
    std::vector<float> m_uvScale;
    std::vector<std::string> m_names;
    uint32_t m_size = 0;
    int m_height = 0;
    std::vector<float> m_now;      // finest mip wanted in the last noted frame
    std::vector<float> m_finest;   // ... over the run
    std::vector<double> m_topLast; // when its top mip last showed (-1e9 never)
    std::vector<double> m_topSeconds;
    std::vector<uint8_t> m_seen;
    double m_last = -1.0, m_now_t = 0.0;
    glm::vec3 m_lastPos{0.0f};
    float m_speed = 0.0f; // the camera's, m/s (smoothed)
};

} // namespace redline
