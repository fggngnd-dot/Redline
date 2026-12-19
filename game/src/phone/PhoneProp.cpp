#include "phone/PhoneProp.h"

#include "phone/Phone.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::phone {

using redline::Material;
using redline::MeshBuilder;
using redline::physics::BoneTransform;

namespace {
// A basis whose Z is `z`, Y as close to `hintY` as it can be.
glm::mat3 basisZ(glm::vec3 z, glm::vec3 hintY)
{
    z = glm::normalize(z);
    glm::vec3 x = glm::cross(hintY, z);
    if (glm::length(x) < 1e-4f)
        x = glm::cross(glm::vec3(1, 0, 0), z);
    x = glm::normalize(x);
    return glm::mat3(x, glm::cross(z, x), z);
}
} // namespace

void PhoneProp::build()
{
    // Origin at the grip, screen on +Z, long side along +Y. 71 x 147 x 8 mm.
    {
        MeshBuilder mb;
        const glm::vec3 frame{0.36f, 0.36f, 0.38f}, glass{0.02f, 0.02f, 0.025f};
        mb.box({-0.0355f, -0.0735f, -0.004f}, {0.0355f, 0.0735f, 0.004f}, frame, Material::Metal, false);
        mb.box({-0.034f, -0.072f, 0.004f}, {0.034f, 0.072f, 0.0046f}, glass, Material::CarGlass, true);
        mb.box({-0.034f, -0.072f, -0.0046f}, {0.034f, 0.072f, -0.004f}, {0.12f, 0.1f, 0.14f}, Material::Plain, true); // back glass
        mb.box({-0.026f, 0.042f, -0.0075f}, {-0.004f, 0.066f, -0.0046f}, {0.2f, 0.2f, 0.22f}, Material::Metal, true);  // camera bump
        mb.box({-0.022f, 0.056f, -0.0082f}, {-0.014f, 0.064f, -0.0075f}, {0.01f, 0.01f, 0.012f}, Material::CarGlass, true); // lens
        mb.box({-0.016f, 0.045f, -0.0082f}, {-0.008f, 0.053f, -0.0075f}, {0.01f, 0.01f, 0.012f}, Material::CarGlass, true);
        m_body = std::make_unique<redline::Mesh>(mb.data());
    }
    auto screen = [](glm::vec3 color, Material mat) {
        MeshBuilder mb;
        mb.box({-0.0325f, -0.069f, 0.0046f}, {0.0325f, 0.069f, 0.0050f}, color, mat, true);
        return std::make_unique<redline::Mesh>(mb.data());
    };
    for (const Wallpaper& w : wallpapers()) {
        const glm::vec3 c = glm::vec3(float((w.top >> 16) & 0xff), float((w.top >> 8) & 0xff), float(w.top & 0xff)) / 255.0f;
        m_screens.push_back(screen(c * 0.8f + glm::vec3(0.2f), Material::Emissive));
    }
    m_off = screen({0.01f, 0.01f, 0.012f}, Material::CarGlass);
}

void PhoneProp::draw(const std::array<BoneTransform, redline::physics::BoneCount>& bones, const redline::anim::DetailPose& hands,
                     const redline::anim::DetailRig& rig, float raise, bool atEar, int wallpaper,
                     std::vector<redline::MeshInstance>& out) const
{
    using namespace redline::physics;
    if (!m_body || raise < 0.05f)
        return;
    std::array<BoneTransform, redline::anim::DetailCount> detail;
    redline::anim::detailTransforms(bones, hands, rig, detail);
    const BoneTransform grip = redline::anim::gripSocket(detail, redline::anim::Side::Right, rig);
    const BoneTransform& head = bones[Head];
    const glm::vec3 eyes = head.position + head.rotation * glm::vec3(0.0f, 0.15f, 0.08f);
    glm::mat3 m;
    if (atEar) {
        // Flat against the side of the head: screen to the cheek, top up behind the ear.
        const glm::vec3 toHead = head.position + head.rotation * glm::vec3(0.0f, 0.12f, 0.0f) - grip.position;
        m = basisZ(toHead, head.rotation * glm::vec3(0.0f, 1.0f, -0.3f));
    } else {
        m = basisZ(eyes - grip.position, grip.rotation * glm::vec3(0.0f, -1.0f, 0.0f));
    }
    const glm::vec3 at = grip.position + grip.rotation * glm::vec3(0.0f, 0.0f, 0.012f);
    out.push_back({m_body.get(), m, at});
    // The lit screen, tinted like the wallpaper (dark at the ear: the screen turns off).
    const redline::Mesh* lit = m_screens.empty() ? nullptr : m_screens[size_t(std::clamp(wallpaper, 0, int(m_screens.size()) - 1))].get();
    out.push_back({atEar || !lit ? m_off.get() : lit, m, at});
}

} // namespace sandbox::phone
