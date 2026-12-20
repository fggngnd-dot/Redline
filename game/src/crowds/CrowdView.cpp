#include "crowds/CrowdView.h"
#include "crowds/Club.h"

#include "CrowdMeshes.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "Pedestrians.h"

#include <redline/Log.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::crowds {

using namespace redline::physics;

namespace {

constexpr int kCore = int(BoneCount); // 14

// The same body, every vertex re-weighted onto the 14 main bones: fingers go
// with their forearm, toes with the foot, hair with the head.
redline::SkinnedMeshData onCoreBones(const redline::SkinnedMeshData& in)
{
    redline::SkinnedMeshData out;
    out.bindPose = in.bindPose;
    out.bindPose.skin.clear();
    out.inverseBind.assign(in.inverseBind.begin(), in.inverseBind.begin() + std::min<size_t>(in.inverseBind.size(), kCore));
    out.weights = in.weights;
    for (redline::SkinWeights& w : out.weights) {
        std::array<float, kCore> sum{};
        for (int k = 0; k < 4; ++k) {
            const int b = w.bone[size_t(k)];
            int core = b;
            if (b >= kCore) {
                if (in.firstDetailBone >= 0 && b >= in.firstDetailBone && b < in.firstDetailBone + int(redline::anim::DetailCount))
                    core = redline::anim::coreBoneOf(kCore + (b - in.firstDetailBone));
                else
                    core = Head;
            }
            sum[size_t(std::clamp(core, 0, kCore - 1))] += w.weight[size_t(k)];
        }
        // The four heaviest.
        redline::SkinWeights n;
        for (int k = 0; k < 4; ++k) {
            int best = 0;
            for (int b = 1; b < kCore; ++b)
                if (sum[size_t(b)] > sum[size_t(best)])
                    best = b;
            n.bone[size_t(k)] = uint8_t(best);
            n.weight[size_t(k)] = sum[size_t(best)];
            sum[size_t(best)] = -1.0f;
        }
        float total = 0.0f;
        for (int k = 0; k < 4; ++k)
            total += std::max(0.0f, n.weight[size_t(k)]);
        for (int k = 0; k < 4; ++k)
            n.weight[size_t(k)] = total > 0.0f ? std::max(0.0f, n.weight[size_t(k)]) / total : (k == 0 ? 1.0f : 0.0f);
        w = n;
    }
    out.firstDetailBone = -1;
    return out;
}

glm::mat3 yawRotation(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

} // namespace

uint32_t CrowdView::poseIndex(Pose p, int variant, int frame) const
{
    const PoseInfo& info = poseInfo(p);
    return m_poseFirst[size_t(p)] + uint32_t(variant) * uint32_t(info.frames) + uint32_t(frame);
}

size_t CrowdView::triangles(int tier) const
{
    if (m_looks.empty())
        return 0;
    const Look& l = m_looks[0];
    const redline::SkinnedMeshData& s = tier == 0 ? *l.full : tier == 1 ? l.mid : l.far;
    return s.bindPose.indices.size() / 3;
}

bool CrowdView::load(const CrowdMeshes& meshes, const PedestrianSystem& people)
{
    const auto t0 = std::chrono::steady_clock::now();
    m_looks.clear();
    m_baked.clear();
    if (!meshes.loaded())
        return false;
    // One look's block of poses: pose by pose, variant by variant, frame by frame.
    m_poseFirst.assign(size_t(Pose::Count), 0);
    uint32_t n = 0;
    for (int p = 0; p < int(Pose::Count); ++p) {
        m_poseFirst[size_t(p)] = n;
        n += uint32_t(poseInfo(Pose(p)).frames * kPoseVariants);
    }
    m_posesPerLook = n;
    const int looks = std::min(meshes.lookCount(), kCivilianLooks);
    const std::vector<PedLook>& all = pedLooks();
    std::vector<BoneTransform> world(kCore);
    std::array<BoneTransform, BoneCount> posed;
    for (int i = 0; i < looks; ++i) {
        Look look;
        look.full = meshes.fullBody(i);
        look.rig = all[size_t(i)].rig;
        const HumanoidRig& rig = people.rig(look.rig);
        look.scale = rig.scale();
        look.mid = onCoreBones(*meshes.lightBody(i));
        look.far = onCoreBones(simplifyBody(*look.full, rig.height(), 0.11f));
        look.firstPose = uint32_t(m_baked.size() / 42);
        // Bake.
        for (int p = 0; p < int(Pose::Count); ++p) {
            const PoseInfo& info = poseInfo(Pose(p));
            for (int v = 0; v < kPoseVariants; ++v)
                for (int f = 0; f < info.frames; ++f) {
                    HumanoidPose hp;
                    crowdPose(Pose(p), info.seconds * float(f) / float(info.frames), v, 0.45f, look.scale, hp);
                    rig.poseToWorld(hp, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), posed);
                    for (int b = 0; b < kCore; ++b) {
                        const glm::mat4 m = glm::translate(glm::mat4(1.0f), posed[size_t(b)].position) *
                                            glm::mat4_cast(posed[size_t(b)].rotation) * look.mid.inverseBind[size_t(b)];
                        for (int r = 0; r < 3; ++r)
                            m_baked.push_back({m[0][r], m[1][r], m[2][r], m[3][r]});
                    }
                }
        }
        m_looks.push_back(std::move(look));
    }
    m_placed.assign(m_baked.size() / 42, -1);
    m_placedStamp.assign(m_baked.size() / 42, 0);
    char msg[200];
    std::snprintf(msg, sizeof msg, "Crowds: %zu looks, %zu baked poses, bodies %zu / %zu / %zu triangles, ready in %.1f s",
                  m_looks.size(), m_baked.size() / 42, triangles(0), triangles(1), triangles(2),
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
    m_rigs = &people;
    return true;
}

void CrowdView::draw(const CrowdSystem& crowds, const glm::vec3& viewPos, const redline::Frustum& view,
                     std::vector<redline::MeshInstance>& out, std::vector<glm::vec4>& palette)
{
    m_stats = {};
    if (m_looks.empty())
        return;
    ++m_stamp;
    const float now = crowds.time();
    struct Near {
        const Fan* fan;
        const Seat* seat;
        float dist;
        float rate;
    };
    std::vector<Near> nearOnes;
    std::vector<uint8_t> visible;
    std::vector<const Venue*> all;
    for (const Venue& v : crowds.venues())
        all.push_back(&v);
    for (const ClubFloor& c : crowds.clubs().floors())
        all.push_back(&c.crowd);
    for (const Venue* vp : all) {
        const Venue& v = *vp;
        if (v.fans.empty())
            continue;
        // The whole venue out of reach?
        const glm::vec2 p{viewPos.x, viewPos.z};
        const glm::vec2 outside = glm::max(glm::max(v.min - p, p - v.max), glm::vec2(0.0f));
        if (glm::length(outside) > drawDistance)
            continue;
        visible.assign(v.sections.size(), 0);
        for (size_t s = 0; s < v.sections.size(); ++s) {
            const Section& sec = v.sections[s];
            const glm::vec3 c = (sec.bounds.min + sec.bounds.max) * 0.5f;
            if (glm::length(c - viewPos) > drawDistance + 20.0f)
                continue;
            visible[s] = view.intersects(sec.bounds) ? 1 : 0;
        }
        for (const Fan& f : v.fans) {
            const Seat& seat = v.seats[f.seat];
            if (!visible[seat.section]) {
                ++m_stats.culled;
                continue;
            }
            const float d = glm::length(seat.feet - viewPos);
            if (d > drawDistance)
                continue;
            if (d < nearDistance) {
                nearOnes.push_back({&f, &seat, d, v.danceRate});
                continue;
            }
            Look& look = m_looks[size_t(f.look) % m_looks.size()];
            const bool far = d > midDistance;
            std::unique_ptr<redline::Mesh>& gpu = far ? look.farGpu : look.midGpu;
            if (!gpu)
                gpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(far ? look.far : look.mid));
            if (far && !look.midGpu)
                look.midGpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(look.mid));
            if (!far && !look.farGpu)
                look.farGpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(look.far));
            // Which baked frame.
            Pose pose = f.pose;
            float t = now - f.poseStart + f.phase;
            if (now < f.poseStart) {
                pose = f.idle;
                t = now + f.phase;
            }
            if (pose == Pose::Dance) // (to the club's tempo)
                t = (pose == f.pose ? now - f.poseStart : now) * v.danceRate + f.phase;
            const PoseInfo& info = poseInfo(pose);
            int frame = int(std::floor(t / info.seconds * float(info.frames)));
            if (pose == Pose::StandWave)
                frame = std::clamp(frame, 0, info.frames - 1);
            else
                frame = ((frame % info.frames) + info.frames) % info.frames;
            const uint32_t idx = look.firstPose + poseIndex(pose, f.variant % kPoseVariants, frame);
            if (m_placedStamp[idx] != m_stamp) {
                m_placedStamp[idx] = m_stamp;
                m_placed[idx] = int32_t(palette.size() / 3);
                palette.insert(palette.end(), m_baked.begin() + std::ptrdiff_t(idx) * 42, m_baked.begin() + std::ptrdiff_t(idx + 1) * 42);
                ++m_stats.poses;
            }
            redline::MeshInstance inst{gpu.get(), yawRotation(seat.yaw), seat.feet};
            inst.bones = m_placed[idx];
            inst.bounds.min = seat.feet + glm::vec3(-1.0f, -0.1f, -1.0f);
            inst.bounds.max = seat.feet + glm::vec3(1.0f, 2.3f, 1.0f);
            if (far) {
                // A few pixels under a stand roof: no shadow of its own (a fading-in copy casts none).
                if (!farShadows)
                    inst.fade = 0.999f;
                ++m_stats.far;
            } else {
                inst.shadowMesh = look.farGpu.get();
                ++m_stats.mid;
            }
            out.push_back(inst);
        }
    }
    // The nearest few: the detailed body with its own bones (hands, hair).
    std::sort(nearOnes.begin(), nearOnes.end(), [](const Near& a, const Near& b) { return a.dist < b.dist; });
    for (size_t i = 0; i < nearOnes.size(); ++i) {
        const Fan& f = *nearOnes[i].fan;
        const Seat& seat = *nearOnes[i].seat;
        Look& look = m_looks[size_t(f.look) % m_looks.size()];
        Pose pose = f.pose;
        float t = now - f.poseStart + f.phase;
        if (now < f.poseStart) {
            pose = f.idle;
            t = now + f.phase;
        }
        if (pose == Pose::Dance)
            t = (pose == f.pose && now >= f.poseStart ? now - f.poseStart : now) * nearOnes[i].rate + f.phase;
        const bool detailed = int(i) < nearBodies && m_rigs;
        if (detailed) {
            if (!look.fullGpu)
                look.fullGpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(*look.full));
            HumanoidPose hp;
            crowdPose(pose, pose == Pose::StandWave ? std::min(t, poseInfo(pose).seconds * 0.999f) : t, f.variant % kPoseVariants, 0.45f,
                      look.scale, hp);
            std::array<BoneTransform, BoneCount> posed;
            m_rigs->rig(look.rig).poseToWorld(hp, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), posed);
            m_bones.resize(BoneCount);
            for (int b = 0; b < kCore; ++b)
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), posed[size_t(b)].position) * glm::mat4_cast(posed[size_t(b)].rotation);
            restHair(*look.full, m_bones);
            redline::MeshInstance inst{look.fullGpu.get(), yawRotation(seat.yaw), seat.feet};
            inst.bones = redline::appendBonePalette(*look.full, m_bones, palette);
            inst.bounds.min = seat.feet + glm::vec3(-1.0f, -0.1f, -1.0f);
            inst.bounds.max = seat.feet + glm::vec3(1.0f, 2.3f, 1.0f);
            if (!look.midGpu)
                look.midGpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(look.mid));
            out.push_back(inst);
            ++m_stats.near;
        } else {
            // Past the budget: the mid body (baked) even this close.
            const PoseInfo& info = poseInfo(pose);
            int frame = int(std::floor(t / info.seconds * float(info.frames)));
            frame = pose == Pose::StandWave ? std::clamp(frame, 0, info.frames - 1) : ((frame % info.frames) + info.frames) % info.frames;
            const uint32_t idx = look.firstPose + poseIndex(pose, f.variant % kPoseVariants, frame);
            if (m_placedStamp[idx] != m_stamp) {
                m_placedStamp[idx] = m_stamp;
                m_placed[idx] = int32_t(palette.size() / 3);
                palette.insert(palette.end(), m_baked.begin() + std::ptrdiff_t(idx) * 42, m_baked.begin() + std::ptrdiff_t(idx + 1) * 42);
                ++m_stats.poses;
            }
            if (!look.midGpu)
                look.midGpu = std::make_unique<redline::Mesh>(redline::skinnedMeshData(look.mid));
            redline::MeshInstance inst{look.midGpu.get(), yawRotation(seat.yaw), seat.feet};
            inst.bones = m_placed[idx];
            inst.bounds.min = seat.feet + glm::vec3(-1.0f, -0.1f, -1.0f);
            inst.bounds.max = seat.feet + glm::vec3(1.0f, 2.3f, 1.0f);
            out.push_back(inst);
            ++m_stats.mid;
        }
    }
    m_stats.paletteRows = palette.size();
}

} // namespace sandbox::crowds
