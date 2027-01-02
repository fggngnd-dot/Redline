#include "CrowdMeshes.h"
#include "Random.h"
#include "Weather.h"
#include "HumanBody.h"

#include <redline/Log.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <future>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "timetravel/PeriodClothes.h"

namespace sandbox {

using namespace redline::physics;

namespace {
// What a look is built from, as text: equal keys build the same bodies (a redress keeps those).
std::string lookKey(const PedLook& l)
{
    const CharacterLook& c = l.look;
    std::string k;
    char b[64];
    auto f = [&](float x) { std::snprintf(b, sizeof b, "%.5g,", double(x)); k += b; };
    auto v = [&](const glm::vec3& x) { f(x.x), f(x.y), f(x.z); };
    k += std::to_string(l.rig) + "|" + c.pack + "|" + c.wardrobe + "|";
    for (const glm::vec3& x : {c.skin, c.hair, c.iris, c.shirt, c.jacket, c.pants, c.shoes, c.soles, c.denimTint, c.coat, c.hatColor, c.scarfColor, c.gloveColor})
        v(x);
    for (const auto& [name, w] : c.body)
        k += name, f(w);
    for (const std::string& g : c.outfit)
        k += g + ",";
    for (const glm::vec3& t : c.outfitTint)
        v(t);
    for (float x : {c.hairLength, c.coatLength})
        f(x);
    for (int x : {int(c.wearsJacket), int(c.shortSleeves), int(c.shorts), int(c.denim), int(c.coatClosed), c.hat, int(c.scarf), int(c.gloves),
                  int(c.boots), int(c.female), int(c.stubble), int(c.groom), c.strands})
        k += std::to_string(x) + ",";
    return k;
}
} // namespace

// One look's bodies (no GPU work: safe on a worker thread, CrowdMeshes::load).
bool CrowdMeshes::buildLook(const HumanoidRig& rig, const PedLook& l, Look& look, bool& clothed, std::string& error)
{
    redline::SkinnedMeshData lightHair;
    if (!loadHumanBody(rig, l.look, look.full, &error, &lightHair, &look.hair, &look.cloth))
        return false;
    clothed = bakeClothBones(look.cloth, look.full, look.clothBones);
    look.light = simplifyBody(look.full, rig.height(), 0.045f);
    appendSkinned(look.light, lightHair);
    return true;
}

CrowdMeshes::~CrowdMeshes()
{
    if (m_building.valid())
        m_building.wait(); // (its look is let go with it)
}

bool CrowdMeshes::load(const PedestrianSystem& people, DressTier tier)
{
    // Dressed already: only the looks whose clothes change are built again, one at a time on a worker thread, each
    // swapped in when ready (stepRedress, from draw). Rebuilding all of them on the frame froze the game 6 s each time
    // the weather turned (New Year playtest). REDLINE_OLD_REDRESS=1: all again, at once.
    static const bool oldRedress = std::getenv("REDLINE_OLD_REDRESS") != nullptr;
    if (!m_looks.empty() && !oldRedress) {
        m_tier = tier;
        m_year = dressYear();
        m_pending = dressedLooks(tier);
        m_pendingAt = 0;
        m_redressChanged = 0;
        m_redressStart = std::chrono::steady_clock::now();
        m_people = &people;
        int changing = 0;
        for (size_t i = 0; i < m_pending.size() && i < m_keys.size(); ++i)
            changing += lookKey(m_pending[i]) != m_keys[i] ? 1 : 0;
        redline::log::info("People: " + std::to_string(changing) + " of " + std::to_string(m_looks.size()) + " looks change clothes (built in the background)");
        return true;
    }
    if (m_building.valid())
        m_building.wait();
    m_building = {};
    m_pending.clear();
    const auto t0 = std::chrono::steady_clock::now();
    m_looks.clear();
    m_keys.clear();
    m_slots.clear();
    m_tier = tier;
    m_year = dressYear();
    size_t full = 0, light = 0;
    int clothed = 0;
    for (const PedLook& l : dressedLooks(tier)) {
        Look look;
        std::string error;
        bool moving = false;
        if (!buildLook(people.rig(l.rig), l, look, moving, error)) {
            redline::log::warn("People not loaded: " + error);
            m_looks.clear();
            m_keys.clear();
            return false;
        }
        clothed += moving ? 1 : 0;
        full += look.full.bindPose.indices.size() / 3;
        light += look.light.bindPose.indices.size() / 3;
        m_looks.push_back(std::move(look));
        m_keys.push_back(lookKey(l));
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "People: %zu looks (%d with moving clothes), %zuk triangles up close, %zuk further away, ready in %.1f s",
                  m_looks.size(), clothed, full / m_looks.size() / 1000, light / m_looks.size() / 1000,
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
    return true;
}

void CrowdMeshes::stepRedress()
{
    if (m_pending.empty() || !m_people)
        return;
    const auto started = std::chrono::steady_clock::now();
    if (m_building.valid()) {
        if (m_building.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        Built b = m_building.get();
        if (b.ok && b.index < m_looks.size()) {
            Look& old = m_looks[b.index];
            for (auto& [id, slot] : m_slots) // (their own copies were made from the old clothes)
                if (slot.skin == &old.full || slot.skin == &old.light)
                    slot = Slot{};
            old = std::move(b.look); // (the shared GPU copies go with the old look: the new one's are made on first use)
            m_keys[b.index] = lookKey(m_pending[b.index]);
            ++m_redressChanged;
        } else if (!b.ok) {
            redline::log::warn("People: a look not redressed: " + b.error);
        }
        m_redressWorstMs = std::max(m_redressWorstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    }
    // The next look whose clothes change.
    while (m_pendingAt < m_pending.size() && m_pendingAt < m_keys.size() && lookKey(m_pending[m_pendingAt]) == m_keys[m_pendingAt])
        ++m_pendingAt;
    if (m_pendingAt >= m_pending.size() || m_pendingAt >= m_keys.size()) {
        char msg[200];
        std::snprintf(msg, sizeof msg, "People redressed for the weather: %d of %zu looks changed, over %.1f s, at most %.1f ms of a frame",
                      m_redressChanged, m_looks.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - m_redressStart).count(), m_redressWorstMs);
        redline::log::info(msg);
        m_pending.clear();
        m_redressWorstMs = 0.0;
        return;
    }
    const size_t i = m_pendingAt++;
    const PedLook l = m_pending[i];
    const HumanoidRig* rig = &m_people->rig(l.rig);
    m_building = std::async(std::launch::async, [rig, l, i] {
        Built b;
        b.index = i;
        bool moving = false;
        b.ok = buildLook(*rig, l, b.look, moving, b.error);
        return b;
    });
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
    stepRedress();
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
        if (!view.intersects(b) || (hidden && hidden(p->bones[Pelvis].position)))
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
