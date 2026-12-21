#include "encounters/EncounterView.h"

#include "Simulation.h"
#include "encounters/Encounters.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox::encounters {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {

std::unique_ptr<Mesh> upload(const redline::MeshData& d) { return std::make_unique<Mesh>(d); }

// A leather shoulder bag lying on its side: a soft body (a tube of rounded
// sections), a flap, a brass clasp and the strap in a loose loop beside it.
redline::MeshData handbagMesh()
{
    MeshBuilder mb;
    const glm::vec3 leather{0.20f, 0.075f, 0.05f}, flap{0.16f, 0.06f, 0.04f}, brass{0.72f, 0.56f, 0.26f};
    // Body: 30 cm wide (x), 22 cm tall (z, lying down it's along the ground), 10 cm deep (y).
    std::vector<redline::LoftRing> rings;
    for (int i = 0; i <= 6; ++i) {
        const float t = float(i) / 6.0f, x = -0.15f + 0.30f * t;
        const float bulge = 0.75f + 0.25f * std::sin(t * 3.14159f);
        rings.push_back({{x, 0.05f, 0.0f}, 0.05f * bulge, 0.11f * bulge, leather});
    }
    mb.loft(rings, {0, 1, 0}, {0, 0, 1}, 12, Material::Plain);
    // The flap over the top and the clasp.
    mb.box({-0.135f, 0.095f, -0.105f}, {0.135f, 0.104f, 0.02f}, flap, Material::Plain);
    mb.box({-0.018f, 0.104f, -0.004f}, {0.018f, 0.112f, 0.020f}, brass, Material::Metal);
    // The strap: a thin band in a loop on the ground.
    const int n = 18;
    for (int i = 0; i < n; ++i) {
        const float a0 = 6.2832f * float(i) / float(n), a1 = 6.2832f * float(i + 1) / float(n);
        auto at = [](float a) { return glm::vec3(0.02f + 0.22f * std::cos(a), 0.006f, 0.20f + 0.12f * std::sin(a)); };
        const glm::vec3 p0 = at(a0), p1 = at(a1), side = glm::normalize(glm::cross(p1 - p0, glm::vec3(0, 1, 0))) * 0.012f;
        mb.quad(p0 - side, p0 + side, p1 + side, p1 - side, flap, Material::Plain);
    }
    return mb.data();
}

// A brown bifold wallet, folded, a bill's edge showing.
redline::MeshData walletMesh()
{
    MeshBuilder mb;
    mb.box({-0.055f, 0.0f, -0.045f}, {0.055f, 0.016f, 0.045f}, {0.22f, 0.12f, 0.07f}, Material::Plain);
    mb.box({-0.045f, 0.016f, -0.040f}, {0.045f, 0.0175f, 0.040f}, {0.50f, 0.62f, 0.48f}, Material::Plain); // a bill
    return mb.data();
}

// A phone, face up: the black glass and the case's edge.
redline::MeshData phoneMesh()
{
    MeshBuilder mb;
    mb.box({-0.036f, 0.0f, -0.075f}, {0.036f, 0.008f, 0.075f}, {0.10f, 0.12f, 0.16f}, Material::Plain);
    mb.box({-0.033f, 0.008f, -0.071f}, {0.033f, 0.0085f, 0.071f}, {0.02f, 0.02f, 0.025f}, Material::CarGlass);
    return mb.data();
}

} // namespace

EncounterView::EncounterView()
{
    m_handbag = upload(handbagMesh());
    m_wallet = upload(walletMesh());
    m_phone = upload(phoneMesh());
}

EncounterView::~EncounterView() = default;

void EncounterView::draw(const Simulation& sim, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out) const
{
    for (const Loot& l : sim.encounters().loot()) {
        if (l.gone || glm::distance(l.position, viewPos) > 60.0f)
            continue;
        const Mesh* mesh = l.item == Loot::Item::Handbag ? m_handbag.get() : l.item == Loot::Item::Wallet ? m_wallet.get() : m_phone.get();
        // In someone's hand (or Teo's): hung at the hip, upright. On the ground: lying where it fell.
        const bool carried = l.held || l.position.y > sim.pedestrians().groundHeight(sim.world(), {l.position.x, l.position.z}) + 0.5f;
        glm::mat3 turn = glm::mat3(glm::rotate(glm::mat4(1.0f), l.yaw, glm::vec3(0, 1, 0)));
        glm::vec3 at = l.position;
        if (carried) {
            turn = turn * glm::mat3(glm::rotate(glm::mat4(1.0f), 1.5708f, glm::vec3(1, 0, 0)));
            at += glm::vec3(0.0f, -0.12f, 0.0f);
        }
        redline::MeshInstance mi;
        mi.mesh = mesh;
        mi.rotation = turn;
        mi.position = at;
        out.push_back(mi);
    }
}

void EncounterView::heard(const std::vector<Spoken>& lines, const glm::vec3& listener)
{
    for (const Spoken& s : lines) {
        const float d = glm::distance(s.position, listener);
        if (d > hearing * (s.shout ? 2.0f : 1.0f))
            continue;
        m_lines.push_back({s.name, s.text, s.time, s.shout});
    }
    if (m_lines.size() > 12)
        m_lines.erase(m_lines.begin(), m_lines.end() - 12);
}

void EncounterView::notice(const std::string& text, float time)
{
    m_notice = text;
    m_noticeTime = time;
}

void EncounterView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, bool pad, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const EncounterSystem& enc = sim.encounters();
    const float s = float(size.y) / 1080.0f, now = sim.time(), mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f}, dark{1.0f, 0.42f, 0.36f, 1.0f};

    // Subtitles: the last two lines, 4 s each (a shout in capitals' weight: slightly larger).
    if (subtitles) {
        float y = float(size.y) - 300.0f * s;
        int shown = 0;
        for (auto l = m_lines.rbegin(); l != m_lines.rend() && shown < 2; ++l) {
            if (now < l->time || now > l->time + 4.0f)
                continue;
            const float a = std::clamp((l->time + 4.0f - now) * 2.0f, 0.0f, 1.0f) * (shown ? 0.6f : 1.0f);
            const float px = (l->shout ? 29.0f : 27.0f) * s;
            hud.shadowedText(l->who + ":  " + l->text, {mid, y}, px, Rgba::white(a), TextAlign::Center);
            y -= 34.0f * s;
            ++shown;
        }
    }
    // What came of it.
    if (const float age = now - m_noticeTime; !m_notice.empty() && age >= 0.0f && age < 4.5f) {
        const float a = std::clamp(age * 4.0f, 0.0f, 1.0f) * std::clamp(4.5f - age, 0.0f, 1.0f);
        const float px = 34.0f * s, w = hud.textWidth(m_notice, px) + 56.0f * s;
        hud.rect({mid - w * 0.5f, 208.0f * s}, {w, 52.0f * s}, Rgba::black(0.55f * a));
        hud.shadowedText(m_notice, {mid, 246.0f * s}, px, gold.withAlpha(a), TextAlign::Center);
    }
    // E: tap for one thing, hold for the other.
    if (!enc.takesKeys())
        return;
    const std::string key = pad ? "RB" : "E";
    std::string line;
    if (!enc.prompt().empty())
        line = key + ": " + enc.prompt();
    if (!enc.holdPrompt().empty())
        line += (line.empty() ? "" : "     ") + std::string("Hold ") + key + ": " + enc.holdPrompt();
    const float px = 30.0f * s, w = hud.textWidth(line, px) + 40.0f * s, y = float(size.y) - 236.0f * s;
    hud.rect({mid - w * 0.5f, y - 33.0f * s}, {w, 46.0f * s}, Rgba::black(0.5f));
    if (const float p = enc.holdProgress(); p > 0.0f && !enc.holdPrompt().empty())
        hud.rect({mid - w * 0.5f, y + 9.0f * s}, {w * std::min(p, 1.0f), 4.0f * s}, dark.withAlpha(0.9f));
    hud.shadowedText(line, {mid, y}, px, Rgba::white(), TextAlign::Center);
}

} // namespace sandbox::encounters
