#include "CrowdMeshes.h"
#include "HumanBody.h"

#include <redline/Log.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

bool CrowdMeshes::load(const PedestrianSystem& people)
{
    const auto t0 = std::chrono::steady_clock::now();
    m_looks.clear();
    size_t full = 0, light = 0;
    for (const PedLook& l : pedLooks()) {
        Look look;
        std::string error;
        const HumanoidRig& rig = people.rig(l.rig);
        if (!loadHumanBody(rig, l.look, look.full, &error)) {
            redline::log::warn("People not loaded: " + error);
            m_looks.clear();
            return false;
        }
        look.light = simplifyBody(look.full, rig.height(), 0.045f);
        full += look.full.bindPose.indices.size() / 3;
        light += look.light.bindPose.indices.size() / 3;
        m_looks.push_back(std::move(look));
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "People: %zu looks, %zuk triangles up close, %zuk further away, ready in %.1f s",
                  m_looks.size(), full / m_looks.size() / 1000, light / m_looks.size() / 1000,
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
    return true;
}

size_t CrowdMeshes::triangles(bool detailed) const
{
    if (m_looks.empty())
        return 0;
    return (detailed ? m_looks[0].full : m_looks[0].light).bindPose.indices.size() / 3;
}

void CrowdMeshes::draw(const PedestrianSystem& people, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
                       std::vector<redline::MeshInstance>& out)
{
    if (m_looks.empty())
        return;
    for (auto& kv : m_slots)
        kv.second.seen = false;

    // Nearest first, so the detailed bodies go to the people closest to the camera.
    struct Item {
        const Pedestrian* p;
        float dist;
    };
    std::vector<Item> items;
    items.reserve(people.people().size());
    for (const auto& p : people.people()) {
        if (p->hidden)
            continue; // inside a vehicle
        const float d = glm::length(p->bones[Pelvis].position - viewPos);
        if (d > drawDistance)
            continue;
        redline::Bounds b;
        b.include(p->bones[Pelvis].position - glm::vec3(1.1f));
        b.include(p->bones[Pelvis].position + glm::vec3(1.1f));
        if (!view.intersects(b))
            continue;
        items.push_back({p.get(), d});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.dist < b.dist; });

    m_bones.resize(BoneCount);
    int detailedUsed = 0;
    for (const Item& it : items) {
        const Pedestrian& p = *it.p;
        const bool detailed = it.dist < nearDistance && detailedUsed < nearBodies;
        detailedUsed += detailed ? 1 : 0;
        const Look& look = m_looks[size_t(p.look) % m_looks.size()];
        const redline::SkinnedMeshData& skin = detailed ? look.full : look.light;
        Slot& slot = m_slots[p.id];
        slot.seen = true;
        const bool lyingStill = p.state == Pedestrian::State::Down;
        if (!slot.mesh || slot.detailed != detailed) {
            slot.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            slot.detailed = detailed;
            slot.still = false;
        }
        // Skin the body around the pelvis (small numbers keep it precise far from the origin).
        auto at = [&](int b) {
            const BoneTransform& a = p.previousBones[size_t(b)];
            const BoneTransform& c = p.bones[size_t(b)];
            return BoneTransform{glm::mix(a.position, c.position, blend), glm::slerp(a.rotation, c.rotation, blend)};
        };
        const glm::vec3 anchor = at(Pelvis).position;
        if (!(lyingStill && slot.still)) {
            for (int b = 0; b < BoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            redline::Bounds bounds;
            redline::skinVertices(skin, m_bones, m_vertices, bounds);
            slot.mesh->updateVertices(m_vertices, bounds);
            slot.still = lyingStill;
        }
        out.push_back({slot.mesh.get(), glm::mat3(1.0f), anchor});
    }
    // Forget the people who are gone (or off screen for now).
    for (auto it = m_slots.begin(); it != m_slots.end();)
        it = it->second.seen ? std::next(it) : m_slots.erase(it);
}

} // namespace sandbox
