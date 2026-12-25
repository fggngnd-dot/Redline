#include "CrowdMeshes.h"
#include "Random.h"
#include "Weather.h"
#include "HumanBody.h"
#include "OwnBody.h"
#include "HumanDetail.h"
#include "BodyLod.h"

#include <redline/Log.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "timetravel/PeriodClothes.h"

namespace sandbox {

using namespace redline::physics;

bool CrowdMeshes::load(const PedestrianSystem& people, DressTier tier)
{
    const auto t0 = std::chrono::steady_clock::now();
    m_looks.clear();
    m_tier = tier;
    m_year = dressYear();
    size_t full = 0, light = 0;
    int clothed = 0;
    for (const PedLook& l : dressedLooks(tier)) {
        Look look;
        std::string error;
        const HumanoidRig& rig = people.rig(l.rig);
        redline::SkinnedMeshData lightHair;
        if (!loadHumanBody(rig, l.look, look.full, &error, &lightHair, &look.hair, &look.cloth)) {
            redline::log::warn("People not loaded: " + error);
            m_looks.clear();
            return false;
        }
        if (const redline::MeshData* lens = l.look.pack.empty() ? nullptr : ownLenses(l.look.pack))
            look.lensGpu = std::make_unique<redline::Mesh>(*lens);
        if (bakeClothBones(look.cloth, look.full, look.clothBones))
            ++clothed;
        // The sculpted street people keep more of their shape further out (their cloth has folds worth keeping).
        const bool sculpted = isStreetPack(l.look.pack);
        if (sculpted) { // (reorders the full body and its cloth rig: its middle copy is its first vertices)
            BodyLod mid = makeBodyLod(look.full, &look.cloth, nullptr, rig.height(), 0.25f, 0.003f, ("Street person " + l.look.pack).c_str());
            if (mid.valid()) {
                look.midIndices = std::move(mid.skin.bindPose.indices);
                look.midVertices = mid.vertices;
            }
        }
        look.light = simplifyBody(look.full, rig.height(), sculpted ? 0.032f : 0.045f);
        if (sculpted)
            redline::log::info("Street person " + l.look.pack + ": " + std::to_string(look.full.bindPose.indices.size() / 3) + " triangles up close, " +
                               std::to_string((look.light.bindPose.indices.size() + lightHair.bindPose.indices.size()) / 3) + " further away");
        appendSkinned(look.light, lightHair);
        full += look.full.bindPose.indices.size() / 3;
        light += look.light.bindPose.indices.size() / 3;
        m_looks.push_back(std::move(look));
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "People: %zu looks (%d with moving clothes), %zuk triangles up close, %zuk further away, ready in %.1f s",
                  m_looks.size(), clothed, full / m_looks.size() / 1000, light / m_looks.size() / 1000,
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
        redline::anim::DetailPose hands;
        if (lineupGrips >= 0) {
            // Forearms up in front of the chest, palms in, showing a grip each.
            namespace A = redline::anim;
            const auto grip = A::Grip((lineupGrips + int(i)) % int(A::Grip::Count));
            HumanoidPose pose;
            pose.local[UpperArmL] = glm::angleAxis(-0.35f, glm::vec3(1, 0, 0)) * glm::angleAxis(0.12f, glm::vec3(0, 0, 1));
            pose.local[UpperArmR] = glm::angleAxis(-0.35f, glm::vec3(1, 0, 0)) * glm::angleAxis(-0.12f, glm::vec3(0, 0, 1));
            pose.local[ForeArmL] = glm::angleAxis(-1.45f, glm::vec3(1, 0, 0));
            pose.local[ForeArmR] = glm::angleAxis(-1.45f, glm::vec3(1, 0, 0));
            std::array<BoneTransform, BoneCount> world;
            rig.poseToWorld(pose, feet, turn, world);
            for (int b = 0; b < BoneCount; ++b)
                bones[size_t(b)] = glm::translate(glm::mat4(1.0f), world[size_t(b)].position - anchor) * glm::mat4_cast(world[size_t(b)].rotation);
            const A::DetailRig& dr = skin.detailRig ? *skin.detailRig : A::defaultDetailRig();
            hands.left = A::gripPose(grip, A::Side::Left, dr);
            hands.right = A::gripPose(grip, A::Side::Right, dr);
            if (i == 0)
                redline::log::info(std::string("Lineup grips from ") + A::gripName(grip));
        } else {
            for (int b = 0; b < BoneCount; ++b)
                bones[size_t(b)] = glm::translate(glm::mat4(1.0f), feet + turn * rig.restJoint(b) - anchor) * glm::mat4_cast(turn);
        }
        const glm::vec3 head = feet + turn * rig.restJoint(Head);
        updateHair(m_lineupHair[i], look.hair, skin, bones, anchor, dt, {hairWind ? *hairWind : windAt(head, hairClock), hairWetness},
                   hashOf(0x11e, i), &hands);
        if (m_lineupCloth.size() != looks.size())
            m_lineupCloth.assign(looks.size(), ClothState{});
        poseClothBones(m_lineupCloth[i], look.cloth, look.clothBones, skin, bones, anchor, dt,
                       {hairWind ? *hairWind : windAt(head, hairClock), hairWetness}, clothSim);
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
        if (p->hidden && !p->seatedIn)
            continue; // inside a vehicle (unless sitting where the windows show them)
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
                            float dist, uint32_t id, const glm::vec3& head, const redline::anim::HandGrips* grips) {
        const float hairDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock;
        slot.hairClock = hairClock;
        // Fingers: only near enough to see them (further out the hands stay as they are at rest).
        redline::anim::DetailPose hands;
        const redline::anim::DetailPose* handsPtr = nullptr;
        if (grips && dist < handDistance && skin.detailRig) {
            hands = grips->pose(*skin.detailRig);
            handsPtr = &hands;
        }
        if (dist < hairDistance && look.hair.valid())
            updateHair(slot.hair, look.hair, skin, m_bones, anchor, hairDt,
                       {hairWind ? *hairWind : windAt(head, hairClock), hairWetness}, hashOf(0x4a1e, id), handsPtr);
        else
            restHair(skin, m_bones, handsPtr);
    };
    // Clothes: the guides step for the people near enough to see them swing.
    auto simulateCloth = [&](Slot& slot, const Look& look, const redline::SkinnedMeshData& skin, const glm::vec3& anchor,
                             float dist, const glm::vec3& chest, float dt) {
        if (!look.clothBones.valid())
            return;
        const bool near = clothSim && dist < clothDistance;
        poseClothBones(slot.cloth, look.cloth, look.clothBones, skin, m_bones, anchor, dt,
                       {hairWind ? *hairWind : windAt(chest, hairClock), hairWetness}, near);
    };
    m_bones.resize(BoneCount);
    int detailedUsed = 0;
    for (const Item& it : items) {
        const Pedestrian& p = *it.p;
        const bool detailed = it.dist < nearDistance && detailedUsed < nearBodies;
        detailedUsed += detailed ? 1 : 0;
        const Look& look = m_looks[size_t(p.look) % m_looks.size()];
        // Short of really close, the middle copy (the sculpted people): their cloth and folds, at a quarter of the triangles.
        const bool close = !detailed || look.midIndices.empty() ||
                           pixelsPerMetreAt1m / std::max(glm::length(p.drawBones()[size_t(Head)].position - viewPos), 0.05f) >= kLightPixelsPerMetre * 0.85f;
        const redline::SkinnedMeshData& baseSkin = detailed ? look.full : look.light;
        const bool wounded = gore && p.wounds.hurt();
        const redline::SkinnedMeshData& skin = wounded ? gore->skinFor(p, baseSkin, detailed, look.clothBones.valid() ? &look.clothBones : nullptr) : baseSkin;
        Slot& slot = m_slots[p.id];
        slot.seen = true;
        const bool lyingStill = p.state == Pedestrian::State::Down && !p.crawling;
        const uint64_t goreStamp = wounded ? gore->stamp(p) : 0;
        auto at = [&](int b) {
            const BoneTransform& a = p.drawPreviousBones()[size_t(b)];
            const BoneTransform& c = p.drawBones()[size_t(b)];
            return BoneTransform{glm::mix(a.position, c.position, blend), glm::slerp(a.rotation, c.rotation, blend)};
        };
        if (const Look& worn = m_looks[size_t(p.look) % m_looks.size()]; worn.lensGpu && it.dist < lensDistance) {
            const glm::vec3 anchor = at(Pelvis).position;
            const BoneTransform head = at(Head);
            out.push_back(lensInstance(*worn.lensGpu, glm::translate(glm::mat4(1.0f), head.position - anchor) * glm::mat4_cast(head.rotation), anchor));
        }
        if (!wounded && bonePalette && gpuSkinning) {
            // GPU skinning: the look's shared mesh, bent by this person's bones.
            Look& shared = m_looks[size_t(p.look) % m_looks.size()];
            std::unique_ptr<redline::Mesh>& gpuMesh = !detailed ? shared.lightGpu : close ? shared.fullGpu : shared.midGpu;
            if (!gpuMesh && &gpuMesh == &shared.midGpu) {
                redline::SkinnedMeshData mid = skin; // the full body's first vertices, the middle copy's triangles
                const size_t n = shared.midVertices;
                mid.bindPose.vertices.resize(n);
                if (mid.bindPose.skin.size() > n)
                    mid.bindPose.skin.resize(n);
                if (mid.weights.size() > n)
                    mid.weights.resize(n);
                mid.bindPose.indices = shared.midIndices;
                mid.bindPose.clusters = {};
                gpuMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(mid));
            }
            if (!gpuMesh)
                gpuMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(skin));
            const glm::vec3 anchor = at(Pelvis).position;
            for (int b = 0; b < BoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            const float clothDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock; // (before the hair moves the clock on)
            simulateHair(slot, look, skin, anchor, it.dist, p.id, at(Head).position, &p.hands);
            simulateCloth(slot, look, skin, anchor, it.dist, at(Chest).position, clothDt);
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
        // A second limb coming off re-cuts the same skin in place (same address,
        // fewer triangles): the mesh is made again for its new triangle list,
        // or the old one keeps the triangles across the new cut and they
        // stretch into long tubes out to the flying limb (12-23 tower playtest).
        const uint32_t cutKey = wounded ? gore::BodyGore::cutKey(p) : 0;
        if (!slot.mesh || slot.detailed != detailed || slot.skin != &skin || slot.cutKey != cutKey) {
            slot.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            slot.detailed = detailed;
            slot.skin = &skin;
            slot.cutKey = cutKey;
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
            const float clothDt = slot.hairClock < 0.0f ? 0.0f : hairClock - slot.hairClock; // (before the hair moves the clock on)
            simulateHair(slot, look, skin, anchor, it.dist, p.id, at(Head).position, &p.hands);
            simulateCloth(slot, look, skin, anchor, it.dist, at(Chest).position, clothDt);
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
