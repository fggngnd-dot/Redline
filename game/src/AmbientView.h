#pragma once
// Drawing everyday life (Ambient.cpp): what people hold (phones with lit
// screens, coffee cups, cans, a beer in a paper bag, cigarettes with a glowing
// tip and a wisp of smoke, sandwiches, takeout), the tools of people at work
// (brooms, mops, squeegees, rakes, hammers, a crossing guard's wands), the
// buskers' gear (a violin and bow, sticks and a drum on a stand, a tip bucket
// or an open case), the things people carry (shopping bags, boxes,
// suitcases), the dogs people walk on a lead, and things dropped in a panic.
//
// The props are small procedural meshes placed at the hands every frame:
// liquids are held upright until they're raised to the mouth, a phone's screen
// faces its owner's eyes, long tools run through both hands to the ground.

#include "Pedestrians.h"
#include "wildlife/AnimalBody.h"

#include <functional>
#include <redline/Frustum.h>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox {

class AmbientView {
public:
    AmbientView();
    ~AmbientView();

    void draw(const PedestrianSystem& people, float blend, float time, const glm::vec3& viewPos,
              const redline::Frustum& view, std::vector<redline::MeshInstance>& out);
    std::function<bool(const glm::vec3&)> hidden; // as CrowdMeshes::hidden: props of people the portals hide

    float drawDistance = 70.0f; // props in hands
    float dogDistance = 90.0f;

private:
    struct Dog {
        wildlife::AnimalSkeleton skeleton;
        redline::SkinnedMeshData full, light;
    };
    struct DogSlot {
        std::unique_ptr<redline::Mesh> mesh;
        bool detailed = false;
        bool seen = false;
    };
    std::unique_ptr<redline::Mesh> m_props[size_t(motion::Prop::Count)];
    std::unique_ptr<redline::Mesh> m_broomHead, m_mopHead, m_rakeHead, m_handle, m_bow, m_drumKit, m_tipBucket,
        m_violinCase, m_leash, m_smoke, m_sticks;
    std::unique_ptr<redline::Mesh> m_umbrellas[5]; // canopy colours (picked per person)
    std::vector<Dog> m_dogs;
    std::unordered_map<uint32_t, DogSlot> m_dogSlots;
    std::vector<redline::Vertex> m_vertices;
    std::vector<glm::mat4> m_bones;
};

} // namespace sandbox
