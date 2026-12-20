#pragma once
// Drawing fishing (wildlife W8): the fish under the water (bodies in segments
// that swing with the tail beat, like the snakes), the rod in Teo's hands
// bending under the load, the line from its tip, the bobber and the lure, and
// a landed fish held up to look at.

#include "Fishing.h"
#include "wildlife/Fish.h"

#include <redline/Frustum.h>
#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::hunting {

class FishingView {
public:
    FishingView();
    ~FishingView();
    void draw(const wildlife::FishSystem& fish, const Fishing& rod, float time, float blend, const glm::vec3& viewPos,
              const redline::Frustum& view, std::vector<redline::MeshInstance>& out);

    static constexpr int kSegments = 6;  // body pieces per fish, nose to tail
    float drawDistance = 70.0f;

private:
    void drawFish(wildlife::FishKind kind, float cm, const glm::vec3& at, float yaw, float pitch, float roll, float phase,
                  float beat, std::vector<redline::MeshInstance>& out) const;

    // Per kind: kSegments body pieces (the last carries the tail fin), built 1 m long.
    std::vector<std::unique_ptr<redline::Mesh>> m_fishParts;
    std::unique_ptr<redline::Mesh> m_blank, m_handle, m_reel, m_line, m_bobber;
    std::vector<std::unique_ptr<redline::Mesh>> m_lures;
    // Frogs (sitting, leaping) and turtles, per kind; a bullfrog's throat when it calls.
    std::vector<std::unique_ptr<redline::Mesh>> m_herpSit, m_herpLeap;
    std::unique_ptr<redline::Mesh> m_throat;
};

} // namespace sandbox::hunting
