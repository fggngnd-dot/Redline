#include "CpuBody.h"
#include "SkinDetail.h"
#include <redline/anim/Skeleton.h>
#include <chrono>

namespace sandbox {

void CpuBody::start(const CpuBodyParts& parts, CpuBodyFrame&& frame)
{
    wait();
    m_parts = parts;
    m_frame = std::move(frame);
    m_running = true;
    m_tasks.run([this] { run(); });
}

void CpuBody::wait()
{
    if (!m_running)
        return;
    m_running = false;
    m_tasks.wait();
}

std::vector<float> headPinch(const redline::SkinnedMeshData& skin)
{
    const size_t head = size_t(redline::physics::Head);
    std::vector<float> out(skin.bindPose.vertices.size(), 0.0f);
    if (skin.inverseBind.size() <= head || skin.weights.size() != out.size())
        return out;
    const glm::mat4& toHead = skin.inverseBind[head];
    for (size_t i = 0; i < out.size(); ++i) {
        float w = 0.0f;
        for (int k = 0; k < 4; ++k)
            if (skin.weights[i].weight[k] > 0.0f && redline::anim::coreBoneOf(skin.weights[i].bone[k]) == int(head))
                w += skin.weights[i].weight[k];
        if (w <= 0.0f)
            continue;
        // (Head space: +y up the skull from the joint at its base, +z out of the face.)
        const glm::vec3 local(toHead * glm::vec4(skin.bindPose.vertices[i].position, 1.0f));
        const float up = glm::smoothstep(-0.08f, -0.02f, local.y);
        out[i] = glm::smoothstep(0.35f, 0.8f, w) * up;
    }
    return out;
}

void CpuBody::run()
{
    const auto t0 = std::chrono::steady_clock::now();
    const CpuBodyParts& p = m_parts;
    const CpuBodyFrame& f = m_frame;
    if (!p.skin || !p.rigSkin)
        return;
    redline::skinVertices(*p.skin, f.bones, skinned, bounds);
    // His clothes swing, settle and blow about (jacket fronts, hems), and fold where a pose bunches them.
    if (p.clothRig && p.cloth) {
        updateCloth(*p.cloth, *p.clothRig, *p.rigSkin, f.bones, f.anchor, f.dt, f.weather, skinned);
        updateFolds(*p.clothRig, skinned);
    }
    // His face: the expression the main thread worked out, then the eyes.
    if (f.face && p.faceRig && p.face && p.faceRig->valid()) {
        applyFace(*p.faceRig, *p.face, *p.rigSkin, f.bones, skinned);
        if (p.gaze)
            applyGaze(*p.gaze, *p.face, *p.rigSkin, f.bones, f.gazeStill, f.dt, skinned);
    }
    // Rain, sweat, dirt and blood, then wrinkles and blood flow where his face moves (after the grime set its wetness).
    if (p.grime) {
        if (f.grime)
            p.grime->step(f.grimeIn, skinned, f.anchor);
        p.grime->paint(skinned);
    }
    if (p.faceRig && p.face && p.faceRig->valid())
        applySkinDetail(*p.faceRig, *p.face, f.flush, skinned);
    packed.resize(skinned.size());
    redline::packVerticesParallel(skinned.data(), skinned.size(), packed.data());
    packedHeadless.clear();
    if (f.headless && p.headPinch && p.headPinch->size() == skinned.size() && f.bones.size() > size_t(redline::physics::Head)) {
        // First person: the head pulled into its joint (skinning space, as the anchor leaves it), so its triangles
        // close up to nothing. Only those vertices are packed again.
        const glm::vec3 joint(f.bones[size_t(redline::physics::Head)][3]);
        packedHeadless = packed;
        std::vector<redline::Vertex> moved;
        std::vector<uint32_t> which;
        for (size_t i = 0; i < skinned.size(); ++i) {
            const float w = (*p.headPinch)[i];
            if (w <= 0.0f)
                continue;
            redline::Vertex v = skinned[i];
            v.position = glm::mix(v.position, joint, w);
            moved.push_back(v);
            which.push_back(uint32_t(i));
        }
        std::vector<redline::GpuVertex> movedPacked(moved.size());
        redline::packVerticesParallel(moved.data(), moved.size(), movedPacked.data());
        for (size_t k = 0; k < which.size(); ++k)
            packedHeadless[which[k]] = movedPacked[k];
    }
    if (p.standIn && !p.standIn->mesh.indices.empty())
        poseShadowStandIn(*p.standIn, skinned, standInVertices);
    if (p.tattoos && !p.tattoos->empty())
        tattooBounds = poseTattoos(*p.tattoos, skinned);
    ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

} // namespace sandbox
