#pragma once
#include <redline/Mesh.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace redline {

// A solid box that hides what's behind it (a building's main block, a little
// smaller than the real walls so it never hides anything that shows).
struct OccluderBox {
    glm::vec3 min{0.0f}, max{0.0f};
    // Only its far walls count: hides what's behind it but not what's in it
    // (a shop you can see into through its window).
    bool farSide = false;
};

// Occlusion culling, the way GTA V does it: a small software depth buffer
// that the big solid shapes near the camera (buildings) are drawn into on the
// CPU each frame, then a hierarchy of "farthest depth" levels (Hi-Z) over it.
// A mesh whose bounding box lies entirely behind the occluders on screen is
// skipped. Works the same for both renderers; costs about a millisecond.
//
// Conservative: occluders cover only pixels whose centres they cover, and
// tests look one pixel further out, so a mesh is only culled when it is well
// hidden. The camera must not be inside an occluder (callers skip those).
class OcclusionBuffer {
public:
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 176;

    // viewProj: OpenGL-style (clip z in -w..w), as CameraView gives it.
    void begin(const glm::mat4& viewProj, const glm::vec3& cameraPos);
    void addBox(const OccluderBox& box);
    void finish(); // builds the Hi-Z levels; call before occluded()
    // True if the box is certainly hidden behind what was drawn.
    bool occluded(const Bounds& bounds) const;
    // The same for a sphere (tested as the box round it).
    bool occludedSphere(const glm::vec3& center, float radius) const
    {
        Bounds b;
        b.min = center - glm::vec3(radius);
        b.max = center + glm::vec3(radius);
        return occluded(b);
    }
    // finish() has been called since begin(): tests mean something.
    bool ready() const { return m_ready; }

    size_t trianglesDrawn() const { return m_triangles; }
    // Level 0 as 8-bit grey (near = bright), for debugging.
    std::vector<uint8_t> debugImage() const;

private:
    void drawQuad(const glm::vec4 c[4]);
    void drawTriangle(glm::vec3 a, glm::vec3 b, glm::vec3 c);
    glm::vec3 toScreen(const glm::vec4& clip) const;

    glm::mat4 m_viewProj{1.0f};
    glm::vec3 m_camera{0.0f};
    // Depth stored as 1 / w (w = distance along the view direction): it is
    // linear across the screen, bigger = nearer, 0 = nothing there.
    std::vector<std::vector<float>> m_levels; // level 0 full size, then halves (min = farthest)
    std::vector<glm::ivec2> m_sizes;
    size_t m_triangles = 0;
    bool m_ready = false;
};

} // namespace redline
