#pragma once
// What weather, work and trouble leave on a character (C6), vertex by vertex
// on their skinned body, like hair and cloth (HairSim, ClothSim):
//
//   * rain: wets what faces it (the head and shoulders first, the windward
//     side in a blow, the shins from splashes), soaking skin in seconds, hair
//     in under a minute, cloth over a couple of minutes, water creeping
//     through the weave; under cover it stops. A swim soaks everything
//     below the waterline at once.
//   * drying: skin first, hair, then cloth (jeans last), faster when it's
//     warm, windy or sunny, crawling below freezing.
//   * sweat: a body heat that climbs with effort (sprinting, fighting) and
//     hot weather; past a point sweat beads on the forehead, temples, upper
//     lip, neck and chest, then darkens the shirt under the arms, down the
//     breastbone and the spine; it dries off as he cools down.
//   * dirt: what the ground leaves (dust on pavements, grass stains, sand,
//     mud when wet) on whatever touches it when he's knocked down, and
//     splashed up the shoes and trouser cuffs as he walks through it;
//     rain and water rinse the skin.
//   * blood: each wound soaks the clothes and skin round it, spreading and
//     running down while it bleeds; fresh it's bright and wet, then dries
//     dark and matt. Water and rain wash it off the skin; clothes keep a stain.
//     Punches to the face redden, then bruise.
//
// It all goes into the vertices: colour for dirt, blood and bruises, and the
// character's own wetness (Mesh.h withOwnWetness) for the shaders, which make
// wet skin glisten, wet cloth darker and wet hair glossy.

#include <redline/Mesh.h>
#include <redline/Skinning.h>

#include <glm/vec3.hpp>

#include <cstdint>
#include <array>
#include <vector>

namespace sandbox {

struct GrimeInputs {
    float dt = 0.0f;
    float rainRate = 0.0f;      // mm/h of rain falling on him (0 under cover)
    glm::vec3 wind{0.0f};       // m/s
    float temperature = 18.0f;  // C
    float sun = 0.0f;           // 0..1: in direct sun (dries faster, warms him)
    float waterLevel = -1e9f;   // the water he is in (world y of its surface); -1e9: none
    float effort = 0.0f;        // 0..1: sprinting, fighting, swimming hard
    float groundY = -1e9f;      // the ground under him (world y)
    float groundWet = 0.0f;     // 0..1: wet pavement, puddles, mud
    float groundDirt = 0.0f;    // 0..1: how much the ground dirties (clean floor .. loose soil)
    glm::vec3 groundTint{0.3f, 0.26f, 0.2f}; // what it leaves (sRGB): dust, grass stain, sand
    float speed = 0.0f;         // m/s on foot
    bool lying = false;         // knocked down / ragdoll: the parts touching the ground pick it up
    bool bleeding = false;      // an open wound still bleeding (it keeps spreading)
};

class CharacterGrime {
public:
    // Reads the body's layout (which vertices are skin, cloth, hair, where the
    // sweat comes through). Called again when the mesh changes: starts clean.
    void bind(const redline::SkinnedMeshData& skin);
    bool bound() const { return !m_kind.empty(); }

    // Advances the weather on him. `skinned`: this frame's skinned vertices
    // (same order as the bind pose), at `anchor` in the world; may be empty
    // (in a car, hidden): only drying and cooling down then.
    void step(const GrimeInputs& in, const std::vector<redline::Vertex>& skinned, const glm::vec3& anchor);
    // Step the vertices in this many turns (1: all every step; at most 8): cheaper for a body drawn
    // every frame, where the slow changes don't need every frame.
    void setSlices(int slices) { m_slices = slices; }
    int slices() const { return m_slices; }

    // A hit at `worldPoint`. `bullet`: a wound that bleeds (and a hole); else a
    // blow: reddens, then bruises (and bleeds a little if hard).
    void hit(const glm::vec3& worldPoint, float severity, bool bullet, const std::vector<redline::Vertex>& skinned,
             const glm::vec3& anchor);

    // Paints this frame's skinned vertices (call after the face and cloth have moved them).
    void paint(std::vector<redline::Vertex>& vertices) const;

    // Washed and changed (a shower, the hospital): everything off. Stains too.
    // The light body (BodyLod.h) stepped only vertices [0, from): give each of the rest the
    // grime of its nearest one of those (nearest[i]), before the full body is drawn again.
    void inherit(const std::vector<uint32_t>& nearest, size_t from);
    void clean();
    // For screenshots and checks: soaks (0..1), sweats (0..1), dirties (0..1) him at once.
    void force(float wet, float sweat, float dirt, const glm::vec3& dirtTint = {0.3f, 0.24f, 0.17f});

    // Readouts (0..1): average over each kind of surface.
    enum Kind : uint8_t { Skin, Cloth, Hair, Eye, Other };
    float meanWet(Kind k) const;
    float meanDirt(Kind k) const;
    float meanBlood(Kind k) const;
    float sweat() const { return m_sweat; }
    float heat() const { return m_heat; }
    // What paint() gives vertex i as its own wetness (0..1), sweat included.
    float shownWet(size_t i) const;

private:
    struct Wound {
        std::vector<uint32_t> vertex;
        std::vector<float> reach; // 0..1: how much bleeding it takes to get here (0 = the wound itself)
        float amount = 0.0f;      // grows while it bleeds
        float target = 0.4f;
        float age = 0.0f;         // seconds
        bool bullet = true;
        float severity = 0.5f;
    };
    void wick(float dt);

    std::vector<uint8_t> m_kind;
    std::vector<float> m_height;     // 0 feet .. 1 top of the head
    std::vector<float> m_sweatZone;  // 0..1: how much sweat comes through here
    std::vector<float> m_absorb;     // how dark it goes wet (shoes less than cotton)
    std::vector<glm::vec3> m_rest;   // bind pose positions
    glm::vec3 m_upDir{0, 1, 0}, m_rightDir{1, 0, 0}; // the rest pose's up and right
    std::vector<std::vector<uint32_t>> m_neighbours; // cloth: the vertices next to each (wicking)
    std::vector<float> m_wet, m_dirt, m_blood, m_bloodPeak, m_bloodAge, m_bruise, m_red, m_hole;
    std::vector<glm::vec3> m_dirtTint;
    std::vector<Wound> m_wounds;
    float m_heat = 0.0f, m_sweat = 0.0f;
    float m_wickTimer = 0.0f;
    int m_slices = 1;
    uint32_t m_slice = 0;
    std::array<float, 8> m_sliceDt{};
};

} // namespace sandbox
