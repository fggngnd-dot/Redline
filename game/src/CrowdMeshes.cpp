#include "CrowdMeshes.h"
#include "Random.h"
#include "Weather.h"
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
        redline::SkinnedMeshData lightHair;
        if (!loadHumanBody(rig, l.look, look.full, &error, &lightHair, &look.hair)) {
            redline::log::warn("People not loaded: " + error);
            m_looks.clear();
            return false;
        }
        look.light = simplifyBody(look.full, rig.height(), 0.045f);
        appendSkinned(look.light, lightHair);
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

void CrowdMeshes::drawLineup(const PedestrianSystem& people, const std::vector<int>& looks, const glm::vec3& start,
                             float yaw, float spacing, std::vector<redline::MeshInstance>& out)
{
    if (m_looks.empty())
        return;
    // Standing in their rest pose, but with their hair in the wind (skinned every frame).
    const glm::quat turn = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    if (m_lineup.empty())
        m_lineupHair.assign(looks.size(), HairState{});
    const float dt = m_lineupClock < 0.0f ? 0.0f : hairClock - m_lineupClock;
    m_lineupClock = hairClock;
    for (size_t i = 0; i < looks.size(); ++i) {
        const int li = std::clamp(looks[i], 0, int(m_looks.size()) - 1);
        const HumanoidRig& rig = people.rig(pedLooks()[size_t(li)].rig);
        const Look& look = m_looks[size_t(li)];
        const redline::SkinnedMeshData& skin = look.full;
        const glm::vec3 feet = start + turn * glm::vec3(float(i) * spacing, 0.0f, 0.0f);
        const glm::vec3 anchor = feet + turn * rig.restJoint(Pelvis);
        std::vector<glm::mat4> bones(BoneCount);
        for (int b = 0; b < BoneCount; ++b)
            bones[size_t(b)] = glm::translate(glm::mat4(1.0f), feet + turn * rig.restJoint(b) - anchor) * glm::mat4_cast(turn);
        const glm::vec3 head = feet + turn * rig.restJoint(Head);
        updateHair(m_lineupHair[i], look.hair, skin, bones, anchor, dt, {hairWind ? *hairWind : windAt(head, hairClock), hairWetness},
                   hashOf(0x11e, i));
        redline::Bounds bounds;
        std::vector<redline::Vertex> verts;
        redline::skinVertices(skin, bones, verts, bounds);
        if (m_lineup.size() <= i) {
            m_lineup.push_back(std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic));
            m_lineupAt.push_back(anchor);
        }
        m_lineup[i]->updateVertices(verts, bounds);
    }
    for (size_t i = 0; i < m_lineup.size(); ++i)
        out.push_back({m_lineup[i].get(), glm::mat3(1.0f), m_lineupAt[i]});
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

    // Hair: simulated for the people near enough to see it move, resting on the head further out.
    // Either way m_bones ends up holding the guide bones too, for CPU and GPU skinning alike.
    auto simulateHair = [&](Slot& slot, const Look& look, const redline::SkinnedMeshData& skin, const glm::vec3& anchor,
                            float dist, uint32_t id, const glm::vec3& head) {
        const float hairDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock;
        slot.hairClock = hairClock;
        if (dist < hairDistance && look.hair.valid())
            updateHair(slot.hair, look.hair, skin, m_bones, anchor, hairDt,
                       {hairWind ? *hairWind : windAt(head, hairClock), hairWetness}, hashOf(0x4a1e, id));
        else
            restHair(skin, m_bones);
    };
    m_bones.resize(BoneCount);
    int detailedUsed = 0;
    for (const Item& it : items) {
        const Pedestrian& p = *it.p;
        const bool detailed = it.dist < nearDistance && detailedUsed < nearBodies;
        detailedUsed += detailed ? 1 : 0;
        const Look& look = m_looks[size_t(p.look) % m_looks.size()];
        const redline::SkinnedMeshData& baseSkin = detailed ? look.full : look.light;
        const bool wounded = gore && p.wounds.hurt();
        const redline::SkinnedMeshData& skin = wounded ? gore->skinFor(p, baseSkin, detailed) : baseSkin;
        Slot& slot = m_slots[p.id];
        slot.seen = true;
        const bool lyingStill = p.state == Pedestrian::State::Down && !p.crawling;
        const uint64_t goreStamp = wounded ? gore->stamp(p) : 0;
        auto at = [&](int b) {
            const BoneTransform& a = p.previousBones[size_t(b)];
            const BoneTransform& c = p.bones[size_t(b)];
            return BoneTransform{glm::mix(a.position, c.position, blend), glm::slerp(a.rotation, c.rotation, blend)};
        };
        if (!wounded && bonePalette && gpuSkinning) {
            // GPU skinning: the look's shared mesh, bent by this person's bones.
            Look& shared = m_looks[size_t(p.look) % m_looks.size()];
            std::unique_ptr<redline::Mesh>& gpuMesh = detailed ? shared.fullGpu : shared.lightGpu;
            if (!gpuMesh)
                gpuMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(skin));
            const glm::vec3 anchor = at(Pelvis).position;
            for (int b = 0; b < BoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            simulateHair(slot, look, skin, anchor, it.dist, p.id, at(Head).position);
            redline::MeshInstance inst{gpuMesh.get(), glm::mat3(1.0f), anchor};
            inst.bones = redline::appendBonePalette(skin, m_bones, *bonePalette);
            inst.bounds = redline::poseBounds(m_bones, anchor, 0.45f);
            if (detailed && look.light.inverseBind.size() == skin.inverseBind.size()) {
                // Far shadow cascades: the light model, bent by the same bones.
                if (!shared.lightGpu)
                    shared.lightGpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(look.light));
                inst.shadowMesh = shared.lightGpu.get();
            }
            out.push_back(inst);
            slot.mesh.reset(); // a CPU copy isn't needed while they're unhurt
            continue;
        }
        if (!slot.mesh || slot.detailed != detailed || slot.skin != &skin) {
            slot.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            slot.detailed = detailed;
            slot.skin = &skin;
            slot.still = false;
        }
        if (slot.goreStamp != goreStamp)
            slot.still = false; // the blood has spread: paint it again
        // Skin the body around the pelvis (small numbers keep it precise far from the origin).
        const glm::vec3 anchor = at(Pelvis).position;
        if (!(lyingStill && slot.still)) {
            for (int b = 0; b < BoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            simulateHair(slot, look, skin, anchor, it.dist, p.id, at(Head).position);
            redline::Bounds bounds;
            redline::skinVertices(skin, m_bones, m_vertices, bounds);
            if (wounded) {
                const float ground = std::min({p.bones[Pelvis].position.y, p.bones[Chest].position.y, p.bones[Head].position.y}) - 0.13f;
                gore->paint(p, people.rigOf(p), skin, detailed, anchor, ground, m_vertices);
            }
            slot.mesh->updateVertices(m_vertices, bounds);
            slot.still = lyingStill;
            slot.goreStamp = goreStamp;
        }
        out.push_back({slot.mesh.get(), glm::mat3(1.0f), anchor});
    }
    if (gore)
        gore->endFrame();
    // Forget the people who are gone (or off screen for now).
    for (auto it = m_slots.begin(); it != m_slots.end();)
        it = it->second.seen ? std::next(it) : m_slots.erase(it);
}

} // namespace sandbox
