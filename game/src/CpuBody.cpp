#include "CpuBody.h"
#include "SkinDetail.h"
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
        keepHem(*p.clothRig, skinned);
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
    if (p.standIn && !p.standIn->mesh.indices.empty())
        poseShadowStandIn(*p.standIn, skinned, standInVertices);
    if (p.tattoos && !p.tattoos->empty())
        tattooBounds = poseTattoos(*p.tattoos, skinned);
    ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

} // namespace sandbox
