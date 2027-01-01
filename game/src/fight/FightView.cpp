#include "fight/FightView.h"
#include "ui/Captions.h"

#include "Simulation.h"
#include "combat/WeaponMeshes.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::fight {

using namespace redline::physics;
using redline::Rgba;
using combat::WeaponId;

namespace {
glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }
std::string upper(std::string s)
{
    for (char& c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

FightView::FightView()
{
    for (int i = 1; i < 9; ++i) {
        const combat::WeaponModel m = combat::buildWeaponModel(WeaponId(i));
        if (!m.mesh.vertices.empty())
            m_weapons[size_t(i)] = std::make_unique<redline::Mesh>(m.mesh);
        m_muzzles[size_t(i)] = m.muzzle;
    }
    m_flash = std::make_unique<redline::Mesh>(combat::buildMuzzleFlashMesh(false));
}

FightView::~FightView() = default;

void FightView::loadHud() { m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

void FightView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    const FightSystem& fs = sim.fight();
    // Weapons on the ground (lying flat, or tumbling as they fall).
    for (const Pickup& k : fs.pickups()) {
        if (k.weapon >= m_weapons.size() || !m_weapons[k.weapon] || glm::length(k.position - viewPos) > 120.0f)
            continue;
        const glm::quat r = glm::angleAxis(k.yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(glm::radians(90.0f) + k.tilt, glm::vec3(0, 0, 1));
        out.push_back({m_weapons[k.weapon].get(), glm::mat3_cast(r), k.position + glm::vec3(0.0f, 0.02f, 0.0f)});
    }
    // In brawlers' hands.
    for (const auto& pp : sim.pedestrians().people()) {
        const Pedestrian& p = *pp;
        if (p.carried == 0 || p.carried >= m_weapons.size() || !m_weapons[p.carried] || p.hidden)
            continue;
        if (glm::length(p.position - viewPos) > 120.0f)
            continue;
        const BoneTransform fore{glm::mix(p.previousBones[ForeArmR].position, p.bones[ForeArmR].position, blend),
                                 glm::slerp(p.previousBones[ForeArmR].rotation, p.bones[ForeArmR].rotation, blend)};
        const float len = sim.pedestrians().rigOf(p).boneLength(ForeArmR);
        // The weapon's +Z down the forearm (a pistol pointing, a knife held out), its +Y along the bone's +Z.
        glm::mat3 toWeapon(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));
        if (WeaponId(p.carried) == WeaponId::Bat) // a bat sticks up out of the fist
            toWeapon = glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, -0.5f, 0.87f), glm::vec3(0, 0.87f, 0.5f));
        const glm::mat3 r = glm::mat3_cast(fore.rotation) * toWeapon;
        const glm::vec3 grip = fore.position + fore.rotation * glm::vec3(0.0f, -len * 0.82f, 0.02f);
        out.push_back({m_weapons[p.carried].get(), r, grip});
        if (WeaponId(p.carried) == WeaponId::Pistol && sim.time() - p.orders.lastShot < 0.06f)
            out.push_back({m_flash.get(), r, grip + r * m_muzzles[p.carried]});
    }
    (void)yawMat;
}

void FightView::drawCurtain(const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, const std::string& wakeKey)
{
    if (size.x <= 0)
        return;
    const float fade = sim.wastedFade();
    if (fade <= 0.0f && !sim.wastedWaiting())
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    if (fade > 0.0f)
        m_hud.rect({0.0f, 0.0f}, {W, H}, Rgba::black(std::clamp(fade, 0.0f, 1.0f)));
    if (sim.wastedWaiting() && m_hudReady) {
        const std::string line = wakeKey + "  Wake up at the hospital";
        const float tw = m_hud.textWidth(line, 34.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 18.0f * u, H - 196.0f * u}, {tw + 36.0f * u, 50.0f * u}, Rgba::black(0.55f));
        m_hud.shadowedText(line, {W * 0.5f, H - 160.0f * u}, 34.0f * u, Rgba{1.0f, 1.0f, 1.0f, 0.95f}, redline::TextAlign::Center);
    }
}

void FightView::drawBlack(redline::Renderer& renderer, glm::ivec2 size, float alpha, const std::string& word)
{
    if (size.x <= 0 || alpha <= 0.0f)
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    m_hud.rect({0.0f, 0.0f}, {W, H}, Rgba::black(std::clamp(alpha, 0.0f, 1.0f)));
    if (!word.empty() && m_hudReady)
        m_hud.shadowedText(word, {W * 0.5f, H - 120.0f * u}, 30.0f * u, Rgba{1.0f, 1.0f, 1.0f, 0.8f * alpha}, redline::TextAlign::Center);
}

void FightView::drawHud(Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& /*viewProj*/, bool hidden)
{
    FightSystem& fs = sim.fight();
    const float now = sim.time();
    for (const Bark& b : fs.takeBarks())
        m_shouts.push_back({b.who, b.line, b.time});
    // Remarks about what's going on, greetings and replies (Shocks.cpp).
    for (const PedestrianSystem::Bark& b : sim.pedestrians().takeBarks())
        m_shouts.push_back({b.who, b.line, b.time});
    m_shouts.erase(std::remove_if(m_shouts.begin(), m_shouts.end(), [&](const Shout& s) { return now - s.time > 3.2f; }),
                   m_shouts.end());
    // Into the shared subtitle stack: who's close enough to hear, while they're saying it.
    if (captions && !hidden)
        for (const Shout& sh : m_shouts) {
            if (now < sh.time)
                continue;
            const Pedestrian* p = sh.who ? sim.pedestrians().find(sh.who) : nullptr;
            if (sh.who && (!p || glm::length(p->position - sim.player().feet()) > 30.0f))
                continue;
            const std::string who = !sh.who ? "Teo" : (p && pedLooks()[size_t(p->look)].female ? "Woman" : "Stranger");
            const Rgba col = !sh.who ? Rgba{0.93f, 0.30f, 0.36f, 1.0f} : Rgba{0.85f, 0.85f, 0.82f, 1.0f};
            captions->subtitle(who, sh.line, 3.2f - (now - sh.time), col);
        }
    if (hidden || size.x <= 0 || !m_hudReady)
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const Rgba amber{1.0f, 0.78f, 0.25f, 1.0f};

    // (No marker over the head of who you're squared up to: nothing floats over
    // people. The camera and Teo's facing show the target.)

    // What people shout: a subtitle line with who said it (unless the shared stack has them).
    if (!captions) {
        float y = H - 205.0f * u;
        int shown = 0;
        for (auto it = m_shouts.rbegin(); it != m_shouts.rend() && shown < 3; ++it) {
            const Pedestrian* p = it->who ? sim.pedestrians().find(it->who) : nullptr;
            if (it->who && (!p || glm::length(p->position - sim.player().feet()) > 30.0f))
                continue;
            if (now < it->time)
                continue;
            const float a = std::clamp((3.2f - (now - it->time)) / 0.5f, 0.0f, 1.0f);
            const std::string who = !it->who ? "Teo: " : (p && pedLooks()[size_t(p->look)].female ? "Woman: " : "Stranger: ");
            const std::string line = who + it->line;
            m_hud.shadowedText(line, {W * 0.5f, y}, 26.0f * u, Rgba::white(0.95f * a), redline::TextAlign::Center);
            y -= 30.0f * u;
            ++shown;
        }
    }

    // A combo or finisher's name, big for a moment.
    if (now - fs.lastComboTime() < 1.4f && !fs.lastCombo().empty()) {
        const float t = now - fs.lastComboTime();
        const float a = std::clamp((1.4f - t) / 0.4f, 0.0f, 1.0f);
        const float grow = 1.0f + 0.25f * std::max(0.0f, 1.0f - t * 6.0f);
        m_hud.shadowedText(upper(fs.lastCombo()) + "!", {W * 0.5f, H * 0.3f}, 50.0f * u * grow, amber.withAlpha(a),
                           redline::TextAlign::Center);
        if (fs.hitStreak() >= 3)
            m_hud.shadowedText(std::to_string(fs.hitStreak()) + " HITS", {W * 0.5f, H * 0.3f + 40.0f * u}, 28.0f * u,
                               Rgba::white(0.85f * a), redline::TextAlign::Center);
    }

    // A fight over a gun: hold on (mash).
    const float st = fs.struggle();
    if (st >= 0.0f) {
        const glm::vec2 at{W * 0.5f - 160.0f * u, H * 0.62f};
        m_hud.rect(at - glm::vec2(4.0f * u), glm::vec2(328.0f * u, 26.0f * u), Rgba::black(0.55f));
        m_hud.rect(at, glm::vec2(320.0f * u * st, 18.0f * u), Rgba{0.95f, 0.35f, 0.2f, 0.95f});
        m_hud.shadowedText("MASH LMB  KEEP YOUR GUN", {W * 0.5f, at.y - 12.0f * u}, 26.0f * u, Rgba::white(), redline::TextAlign::Center);
    }

    // Someone has hold of him: how close he is to getting out (green) or to them finishing it.
    if (fs.playerHold() != FightSystem::Hold::None) {
        const bool choked = fs.playerHold() == FightSystem::Hold::Choked;
        const float out = choked ? 1.0f - fs.chokeDepth() : std::clamp((100.0f - fs.holdPosition()) / 200.0f, 0.0f, 1.0f);
        const char* what = choked ? "CHOKED" : fs.playerHold() == FightSystem::Hold::Mounted ? "MOUNTED"
                         : fs.playerHold() == FightSystem::Hold::Guard                      ? "GUARD"
                         : fs.playerHold() == FightSystem::Hold::Pinned                     ? "PINNED"
                                                                                            : "TIED UP";
        const glm::vec2 at{W * 0.5f - 160.0f * u, H * 0.62f};
        m_hud.rect(at - glm::vec2(4.0f * u), glm::vec2(328.0f * u, 26.0f * u), Rgba::black(0.55f));
        const Rgba col = out > 0.5f ? Rgba{0.35f, 0.85f, 0.4f, 0.95f} : out > 0.25f ? Rgba{0.95f, 0.75f, 0.2f, 0.95f}
                                                                                    : Rgba{0.95f, 0.3f, 0.2f, 0.95f};
        m_hud.rect(at, glm::vec2(320.0f * u * out, 18.0f * u), col);
        m_hud.shadowedText(what, {W * 0.5f, at.y - 12.0f * u}, 26.0f * u, Rgba::white(), redline::TextAlign::Center);
    }
    // On top of someone: the rung he's on, and how far through the next pass.
    if (fs.teoOnTop()) {
        const glm::vec2 at{W * 0.5f - 160.0f * u, H * 0.62f};
        m_hud.rect(at - glm::vec2(4.0f * u), glm::vec2(328.0f * u, 26.0f * u), Rgba::black(0.55f));
        m_hud.rect(at, glm::vec2(320.0f * u * std::clamp(fs.teoPass() / 100.0f, 0.0f, 1.0f), 18.0f * u), amber.withAlpha(0.95f));
        m_hud.shadowedText(upper(FightSystem::groundName(fs.teoGround())), {W * 0.5f, at.y - 12.0f * u}, 26.0f * u, Rgba::white(),
                           redline::TextAlign::Center);
    }
    // His eyes: one swelling shut or full of blood darkens that side of the screen (until it heals).
    if (const FightBody* tb = fs.bodyOf(0)) {
        for (int side = 0; side < 2; ++side) {
            const float dark = 1.0f - tb->sight(side);
            if (dark < 0.05f)
                continue;
            const bool blood = tb->bleed[side] > 0.0f;
            // A soft shade from the screen's edge, fading out a third of the way in (no hard steps:
            // a band edge reads as a broken screen). As dark at the edge as five 18% layers were.
            const float a = (blood ? 0.16f : 0.18f) * dark;
            const float edgeAlpha = 1.0f - std::pow(1.0f - a, 5.0f);
            const Rgba tint = blood ? Rgba{0.35f, 0.0f, 0.0f, 1.0f} : Rgba::black(1.0f);
            const float w = W * 0.32f;
            constexpr int kSteps = 6;
            for (int i = 0; i < kSteps; ++i) {
                const float k0 = float(i) / kSteps, k1 = float(i + 1) / kSteps;
                const Rgba c0 = tint.withAlpha(edgeAlpha * (1.0f - k0) * (1.0f - k0));
                const Rgba c1 = tint.withAlpha(edgeAlpha * (1.0f - k1) * (1.0f - k1));
                // x0 nearer the edge, x1 further in.
                const float x0 = side == 0 ? w * k0 : W - w * k0, x1 = side == 0 ? w * k1 : W - w * k1;
                m_hud.quad({x0, 0.0f}, {x1, 0.0f}, {x1, H}, {x0, H}, c0, c1, c1, c0);
            }
        }
    }
    // A choke sinking in (or choked out): the edges close in, then black.
    if (const float b = fs.blackout(); b > 0.01f) {
        for (int i = 0; i < 6; ++i) {
            const float k = float(i + 1) / 6.0f;
            const float bw = W * 0.5f * b * k, bh = H * 0.5f * b * k;
            const Rgba c = Rgba::black(std::min(1.0f, 0.22f * b));
            m_hud.rect({0.0f, 0.0f}, {bw, H}, c);
            m_hud.rect({W - bw, 0.0f}, {bw, H}, c);
            m_hud.rect({0.0f, 0.0f}, {W, bh}, c);
            m_hud.rect({0.0f, H - bh}, {W, bh}, c);
        }
        if (b >= 0.99f)
            m_hud.rect({0.0f, 0.0f}, {W, H}, Rgba::black(0.92f));
    }

    // The prompt, and the style + stamina while fighting.
    if (!fs.prompt().empty())
        m_hud.shadowedText(fs.prompt(), {W * 0.5f, H - 150.0f * u}, 25.0f * u, Rgba::white(0.95f), redline::TextAlign::Center);
    if (fs.playerFighting() && sim.player().state() == Player::State::OnFoot) {
        const StyleInfo& si = styleInfo(fs.style());
        const float y = H - 112.0f * u;
        m_hud.shadowedText(upper(si.name), {W * 0.5f, y}, 22.0f * u, amber.withAlpha(0.9f), redline::TextAlign::Center);
        const float w = 180.0f * u;
        m_hud.rect({W * 0.5f - w * 0.5f, y + 8.0f * u}, {w, 5.0f * u}, Rgba::black(0.5f));
        const float s = std::clamp(fs.stamina() / 100.0f, 0.0f, 1.0f);
        const Rgba col = s < 0.2f ? Rgba{0.95f, 0.3f, 0.2f, 0.95f} : Rgba{0.95f, 0.92f, 0.85f, 0.9f};
        m_hud.rect({W * 0.5f - w * 0.5f, y + 8.0f * u}, {w * s, 5.0f * u}, col);
    }
}

} // namespace sandbox::fight
