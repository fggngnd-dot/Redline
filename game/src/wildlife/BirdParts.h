#pragma once
// Birds up close (wildlife W9): each kind built as parts that move like a real
// bird's. The body; the head on its neck (turning to look about, bobbing as it
// walks, stabbing down to peck); each wing in two pieces, the arm with its
// coverts and secondaries and the hand with its fanned primaries (slotted
// "fingers" on soaring birds), folding back along the body at rest with the
// primaries crossing over the tail, sweeping and twisting through the
// wingbeat; a tail of rectrices that fans out to brake and steer; legs with
// scaled toes, talons on the raptors and webs on the waterfowl.

#include "Critters.h"
#include "Wildlife.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::wildlife {

// Where things sit on a bird of this kind, in its body frame (z forward, y up, metres).
struct BirdFrame {
    glm::vec3 shoulder{0.0f};   // the right shoulder (mirror x for the left)
    glm::vec3 neckTop{0.0f};    // where the head part hangs
    glm::vec3 hip{0.0f};        // the right hip
    glm::vec3 rump{0.0f};       // the root of the tail
    float armSpan = 0.0f;       // shoulder to wrist
    float handSpan = 0.0f;      // wrist to the tip of the longest primary
};
BirdFrame birdFrame(const BirdInfo& b);

// Extra traits worked out from the table (talons on hook-billed birds, webs on waterfowl...).
struct BirdTraits {
    bool talons = false, webbed = false, slotted = false, bobs = false, hops = false;
    glm::vec3 iris{0.1f};
    int primaries = 9;
};
BirdTraits birdTraits(const BirdInfo& b);

class BirdParts {
public:
    enum Part { Body, Head, ArmR, ArmL, HandR, HandL, Leg, Tail, Fan, Count };
    BirdParts();
    // Adds the bird's parts to `out`.
    void draw(const Bird& b, float blend, float time, std::vector<redline::MeshInstance>& out) const;

private:
    const redline::Mesh* part(BirdKind kind, Part p) const { return m_parts[size_t(int(kind) * Count + p)].get(); }
    std::vector<std::unique_ptr<redline::Mesh>> m_parts;
    std::unique_ptr<redline::Mesh> m_preyFish; // a fish 1 m long (scaled to the catch), nose +z
};

} // namespace sandbox::wildlife
