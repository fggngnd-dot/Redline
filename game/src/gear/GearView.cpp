#include "gear/GearView.h"

#include <redline/Audio.h>
#include <redline/Log.h>
#include <redline/Textures.h>
#include <redline/Window.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::gear {

using redline::Rgba;
using redline::TextAlign;
using redline::physics::BoneTransform;
using namespace redline::physics; // bone names

namespace {

constexpr float kPi = 3.14159265f;
// Equipment is teal on the wheels (the footage study: weapons white, equipment teal).
const Rgba kTeal{0.22f, 0.83f, 0.78f, 1.0f};
const Rgba kAmber{1.0f, 0.72f, 0.18f, 1.0f};
const Rgba kRed{0.93f, 0.2f, 0.18f, 1.0f};

// The stand-in wheel: a 6 x 5 grid of tiles (29 items), sized for 1080p.
constexpr int kCols = 6;
constexpr float kTileW = 176.0f, kTileH = 104.0f, kGap = 10.0f;

std::string fmt(const char* f, double v)
{
    char b[64];
    std::snprintf(b, sizeof b, f, v);
    return b;
}

// A basis whose +Z is `fwd` and +Y is as close to `up` as it can be (+X = left).
glm::mat3 basis(glm::vec3 fwd, glm::vec3 up)
{
    fwd = glm::normalize(fwd);
    glm::vec3 x = glm::cross(up, fwd);
    if (glm::dot(x, x) < 1e-8f)
        x = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), fwd);
    x = glm::normalize(x);
    const glm::vec3 y = glm::cross(fwd, x);
    return glm::mat3(x, y, fwd);
}

float hash01(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s & 0xffffff) / float(0x1000000);
}

const char* compassPoint(float deg)
{
    static const char* names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return names[int(std::fmod(deg + 382.5f, 360.0f) / 45.0f) % 8];
}

} // namespace

GearView::GearView(redline::audio::AudioDevice* audio) : m_audio(audio)
{
    redline::audio::SoundBank& b = redline::audio::SoundBank::shared();
    m_s.click = b.takes("gear/click");
    m_s.shutter = b.takes("gear/shutter");
    m_s.zoom = b.takes("gear/zoom");
    m_s.zipper = b.takes("gear/zipper");
    m_s.cloth = b.takes("gear/cloth");
    m_s.latex = b.takes("gear/latex");
    m_s.phones = b.takes("gear/phones");
    m_s.lighterOpen = b.takes("gear/lighter_open");
    m_s.lighterClose = b.takes("gear/lighter_close");
    m_s.equip = b.takes("gear/equip");
    m_s.raise = b.takes("gear/raise");
    m_s.beep = b.takes("gear/beep");
    m_s.sw = b.takes("gear/switch");
    m_s.velcro = b.takes("gear/velcro");
    m_s.wrapper = b.takes("gear/wrapper");
    m_s.bag = b.takes("gear/bag");
    m_s.detector = b.takes("gear/detector");
    m_s.digSand = b.takes("gear/dig_sand");
    m_s.digSoil = b.takes("gear/dig_soil");
}

void GearView::loadHud()
{
    m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void GearView::build()
{
    m_props.build(redline::assetPath("models/gear/gear_kit.gltf"));
}

void GearView::fitHead(const redline::SkinnedMeshData& skin)
{
    if (skin.inverseBind.size() <= size_t(Head) || skin.weights.size() != skin.bindPose.vertices.size())
        return;
    const glm::mat4& toHead = skin.inverseBind[size_t(Head)];
    glm::vec3 eyeSum(0.0f);
    int eyes = 0;
    for (const redline::Vertex& v : skin.bindPose.vertices)
        if (int(v.material + 0.5f) == int(redline::Material::Eye)) {
            eyeSum += glm::vec3(toHead * glm::vec4(v.position, 1.0f));
            ++eyes;
        }
    if (eyes == 0)
        return;
    const float eyeY = eyeSum.y / float(eyes);
    // The skull from the cheekbones up (not the jaw, neck or ears' lobes: the mask's own
    // fabric hangs loose there), hair left out.
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (size_t i = 0; i < skin.bindPose.vertices.size(); ++i) {
        const redline::Vertex& v = skin.bindPose.vertices[i];
        const glm::vec3 p = glm::vec3(toHead * glm::vec4(v.position, 1.0f));
        const int mat = int(v.material + 0.5f);
        if (p.y < eyeY - 0.04f || p.y > eyeY + 0.1f || mat == int(redline::Material::Eye))
            continue;
        if (mat == int(redline::Material::Hair))
            continue;
        float w = 0.0f;
        for (int k = 0; k < 4; ++k)
            if (skin.weights[i].bone[size_t(k)] == Head)
                w += skin.weights[i].weight[size_t(k)];
        if (w < 0.6f)
            continue;
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    if (hi.x < lo.x)
        return;
    m_eyeLocal = eyeSum / float(eyes);
    // The kit's masks are modelled round a head 0.174 m wide (x +-0.087) and 0.211 m deep
    // (z -0.181..+0.03 about the point between the eyes): grow them to clear this one.
    const float halfWidth = std::max(std::abs(lo.x), std::abs(hi.x));
    const float depth = hi.z - lo.z;
    m_maskScale = std::clamp(std::max((depth + 0.012f) / 0.211f, (halfWidth + 0.006f) / 0.087f), 0.9f, 1.25f);
    m_wearScale = std::clamp((halfWidth + 0.004f) / 0.087f, 0.9f, 1.2f); // headphones, goggles: by width
    const float centreZ = (hi.z + lo.z) * 0.5f;
    m_maskLocal = {0.0f, m_eyeLocal.y, centreZ + 0.0755f * m_maskScale};
    char b[240];
    std::snprintf(b, sizeof b, "[gear] head fit: eyes %.3f %.3f %.3f, head %.3f wide %.3f deep (z %.3f..%.3f), masks x%.2f", m_eyeLocal.x, m_eyeLocal.y,
                  m_eyeLocal.z, halfWidth * 2.0f, depth, lo.z, hi.z, m_maskScale);
    redline::log::info(b);
}

// --- Input -------------------------------------------------------------------

GearInput GearView::readInput(const redline::Window& window, const GearSystem& gear, bool allowed)
{
    GearInput in;
    if (!allowed) {
        m_wheelOpen = false;
        return in;
    }
    // The wheel: hold J (ui/Controls "gear_wheel"), move the mouse over a tile, let go to pick it.
    if (window.isKeyDown(redline::Key::J) || holdWheel) {
        if (!m_wheelOpen) {
            m_wheelOpen = true;
            m_cursor = glm::vec2(0.0f);
            m_hover = -1;
            // Start on what's in his hands, so letting go at once changes nothing odd.
            const GearId held = gear.kit().held();
            if (held != GearId::Count) {
                const int i = int(held);
                const int rows = (kGearCount + kCols - 1) / kCols;
                m_cursor = {(float(i % kCols) - (kCols - 1) * 0.5f) * (kTileW + kGap),
                            (float(i / kCols) - (rows - 1) * 0.5f) * (kTileH + kGap)};
            }
        }
        m_cursor += window.mouseDelta() * 1.4f;
        const int rows = (kGearCount + kCols - 1) / kCols;
        const glm::vec2 half{kCols * (kTileW + kGap) * 0.5f, rows * (kTileH + kGap) * 0.5f};
        m_cursor = glm::clamp(m_cursor, -half + 1.0f, half - 1.0f);
        const int col = std::clamp(int((m_cursor.x + half.x) / (kTileW + kGap)), 0, kCols - 1);
        const int row = std::clamp(int((m_cursor.y + half.y) / (kTileH + kGap)), 0, rows - 1);
        const int idx = row * kCols + col;
        m_hover = idx < kGearCount ? idx : -1;
        // The mouse wheel on the mask tile: the next mask he owns.
        const float scroll = window.scrollDelta();
        if (m_hover == int(GearId::Mask) && std::abs(scroll) > 0.01f)
            in.maskCycle = true;
        return in;
    }
    if (m_wheelOpen) {
        m_wheelOpen = false;
        if (m_hover >= 0 && gear.kit().owns(GearId(m_hover)))
            in.pick = m_hover;
        return in;
    }
    // The tool in his hands: the mouse is the tool's (not the rod's while fishing works it).
    if (gear.kit().held() != GearId::Count && !gear.handledElsewhere()) {
        in.aim = window.isMouseDown(redline::MouseButton::Right);
        in.use = window.isMouseDown(redline::MouseButton::Left);
        in.usePressed = window.wasMousePressed(redline::MouseButton::Left);
        in.zoom = window.scrollDelta();
        in.holster = window.wasKeyPressed(redline::Key::X);
    }
    return in;
}

// --- Sound -------------------------------------------------------------------

void GearView::playSound(GearSound s, const glm::vec3& at, const glm::vec3& ear, const glm::vec3& right, float evPitch, float evGain)
{
    if (!m_audio)
        return;
    const std::vector<redline::audio::ClipPtr>* bank = nullptr;
    float gain = 0.6f, pitch = 1.0f;
    const MaskKind mask = m_lastMask;
    switch (s) {
    case GearSound::Equip: bank = &m_s.equip; gain = 0.45f; break;
    case GearSound::Stow: bank = &m_s.equip; gain = 0.38f; pitch = 0.94f; break;
    case GearSound::Raise: bank = &m_s.raise; gain = 0.42f; break;
    case GearSound::ClickOn: bank = &m_s.click; gain = 0.55f; break;
    case GearSound::ClickOff: bank = &m_s.click; gain = 0.5f; pitch = 0.96f; break;
    case GearSound::Shutter: bank = &m_s.shutter; gain = 0.7f; break;
    case GearSound::ZoomStep: bank = &m_s.zoom; gain = 0.32f; break;
    case GearSound::RangeBeep: bank = &m_s.beep; gain = 0.22f; break;
    case GearSound::MaskOn:
    case GearSound::MaskOff:
        // A latex clown face squeaks; knit, cotton and a plastic shell rustle.
        bank = mask == MaskKind::Clown ? &m_s.latex : &m_s.cloth;
        gain = 0.55f;
        pitch = s == GearSound::MaskOff ? 1.05f : 1.0f;
        break;
    case GearSound::HeadphonesOn:
    case GearSound::HeadphonesOff: bank = &m_s.phones; gain = 0.5f; pitch = s == GearSound::HeadphonesOff ? 1.06f : 1.0f; break;
    case GearSound::BagOn:
    case GearSound::BagOff: bank = &m_s.bag; gain = 0.6f; break;
    case GearSound::Zipper: bank = &m_s.zipper; gain = 0.5f; break;
    case GearSound::LighterOpen: bank = &m_s.lighterOpen; gain = 0.6f; break;
    case GearSound::LighterClose: bank = &m_s.lighterClose; gain = 0.6f; break;
    case GearSound::Tear: bank = (m_seed & 1) ? &m_s.wrapper : &m_s.velcro; gain = 0.55f; break;
    case GearSound::SwitchOn: bank = &m_s.sw; gain = 0.45f; break;
    case GearSound::SwitchOff: bank = &m_s.sw; gain = 0.42f; pitch = 0.95f; break;
    case GearSound::Empty: bank = &m_s.click; gain = 0.35f; pitch = 0.82f; break;
    // The detector's tone is a recorded detector beep, pitched to the target's ID (low iron-ish
    // foil, middling gold, high silver/copper) like a real multi-tone machine.
    case GearSound::DetectTone: bank = &m_s.detector; gain = 0.42f; break;
    case GearSound::DigSand: bank = &m_s.digSand; gain = 0.55f; break;
    case GearSound::DigSoil: bank = &m_s.digSoil; gain = 0.55f; break;
    }
    if (!bank || bank->empty())
        return;
    const redline::audio::ClipPtr& clip = (*bank)[size_t(hash01(m_seed) * float(bank->size())) % bank->size()];
    redline::audio::OneShotVoice::Params p;
    const glm::vec3 d = at - ear;
    const float dist = glm::length(d);
    p.gain = gain / std::max(1.0f, dist * 1.2f);
    p.pan = dist > 0.05f ? std::clamp(glm::dot(d / dist, right), -1.0f, 1.0f) * 0.6f : 0.0f;
    p.gain *= evGain;
    p.pitch = s == GearSound::DetectTone ? evPitch : pitch * evPitch * (0.97f + 0.06f * hash01(m_seed)); // no two takes the same
    p.bus = redline::audio::Bus::Effects;
    m_audio->add(std::make_shared<redline::audio::OneShotVoice>(clip, p));
}

void GearView::update(const GearSystem& gear, float dt, const glm::vec3& ear, const glm::vec3& right, bool paused)
{
    m_lastMask = gear.kit().mask();
    if (!paused) {
        for (const GearEvent& e : gear.events())
            playSound(e.sound, e.at, ear, right, e.pitch, e.gain);
        // The lighter's flame: a fast, uneven flicker.
        m_flicker += (hash01(m_seed) - 0.5f) * 0.6f - m_flicker * std::min(1.0f, dt * 14.0f);
        m_shutterFlash = std::max(0.0f, m_shutterFlash - dt);
        if (gear.takePhoto())
            m_shutterFlash = 0.16f;
    }
}

// --- Drawing in the world ----------------------------------------------------

void GearView::draw(const GearSystem& gear, const std::array<BoneTransform, BoneCount>& bones, const GearHold& hold,
                    const glm::vec3& feet, const glm::quat& facing, float scale, bool inCar, float time,
                    std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights)
{
    const GearKit& kit = gear.kit();
    auto push = [&](const redline::Mesh* m, const glm::mat3& rot, const glm::vec3& pos) {
        if (!m)
            return;
        redline::MeshInstance mi;
        mi.mesh = m;
        mi.rotation = rot * scale;
        mi.position = pos;
        out.push_back(mi);
    };
    // Between the eyes, turned with the head (the worn things' origin).
    const BoneTransform& head = bones[Head];
    const glm::mat3 headRot = glm::mat3_cast(head.rotation);
    const glm::vec3 eyes = head.position + headRot * (m_maskLocal * scale);
    const glm::mat3 maskRot = headRot * m_maskScale; // (push multiplies by `scale` too)
    const glm::mat3 wornRot = headRot * m_wearScale;
    const glm::vec3 eyePoint = head.position + headRot * (m_eyeLocal * scale);

    // The tool in his hands.
    const GearId held = kit.held();
    if (!inCar && held != GearId::Count && hold.posed && !gear.handledElsewhere()) {
        const glm::mat3 rot = basis(facing * hold.forwardModel, facing * hold.upModel);
        const glm::vec3 grip = feet + facing * hold.gripModel;
        const std::string& node = gearInfo(held).node;
        push(m_props.item(held), rot, grip);
        // Moving parts: the cut-off wheel spins while it cuts, the reel's spool turns on a cast,
        // the snap gun's trigger pulls with each snap. (Each part's own origin is its pivot.)
        static const char* parts[] = {"wheel", "spool", "trigger", "rotors"};
        for (const char* part : parts)
            if (const redline::Mesh* m = m_props.mesh(node + "." + part)) {
                glm::mat3 r = rot;
                if (std::string(part) == "wheel" && hold.work >= 0.0f)
                    r = rot * glm::mat3_cast(glm::angleAxis(time * 2100.0f, glm::vec3(1.0f, 0.0f, 0.0f)));
                push(m, r, grip);
            }

        // The flashlight's beam: a tight hot spot inside a wide spill, from the lens.
        if (held == GearId::Flashlight && gear.lightLit()) {
            const glm::vec3 fwd = rot[2];
            const glm::vec3 lens = grip + fwd * (0.105f * scale);
            const float battery = kit.state(GearId::Flashlight).charge;
            // A real torch dims a little at the bottom of the battery, then falls off fast.
            const float level = battery > 0.1f ? 0.88f + 0.12f * battery : battery * 9.0f;
            redline::LocalLight spot;
            spot.position = lens;
            spot.direction = fwd;
            spot.color = glm::vec3(1.0f, 0.96f, 0.9f) * (68.0f * level);
            spot.radius = 48.0f;
            spot.cosOuter = 0.978f; // 12 degrees
            spot.cosInner = 0.9972f;
            lights.push_back(spot);
            redline::LocalLight spill = spot;
            spill.color = glm::vec3(1.0f, 0.95f, 0.88f) * (7.0f * level);
            spill.radius = 20.0f;
            spill.cosOuter = 0.82f; // 35 degrees
            spill.cosInner = 0.96f;
            lights.push_back(spill);
        }
        // The lighter's flame: warm, small and never still.
        if (held == GearId::Lighter && gear.flame()) {
            redline::LocalLight flame;
            flame.position = grip + rot[1] * (0.07f * scale) + rot[2] * (0.01f * scale);
            flame.color = glm::vec3(1.0f, 0.55f, 0.2f) * (1.6f * (1.0f + m_flicker * 0.35f));
            flame.radius = 4.5f;
            lights.push_back(flame);
        }
    }

    // A mask, pulled down over the face as it goes on.
    if (gear.maskBlend() > 0.01f) {
        const float drop = (1.0f - gear.maskBlend()) * 0.09f * scale;
        push(m_props.mask(kit.mask()), maskRot, eyes + headRot * glm::vec3(0.0f, drop, 0.0f));
    }
    if (kit.worn(GearId::Headphones))
        push(m_props.item(GearId::Headphones), wornRot, eyePoint);
    if (kit.worn(GearId::NightVision))
        push(m_props.item(GearId::NightVision), wornRot, eyePoint);
    // The tank sits on his back: hung from the chest, not the head.
    const glm::mat3 chestRot = glm::mat3_cast(bones[Chest].rotation);
    if (kit.worn(GearId::Scuba) && !inCar)
        push(m_props.item(GearId::Scuba), chestRot, head.position + chestRot * (m_maskLocal * scale));
    // The duffel worn backpack-style (its handles as shoulder straps): lying across his back,
    // just under the shoulder blades, tilted a little with the lean of the chest.
    if (kit.worn(GearId::Duffel) && !inCar) {
        const glm::mat3 bagRot = chestRot * glm::mat3_cast(glm::angleAxis(-0.12f, glm::vec3(1.0f, 0.0f, 0.0f)));
        push(m_props.item(GearId::Duffel), bagRot, bones[Chest].position + chestRot * (glm::vec3(0.0f, 0.2f, -0.29f) * scale));
    }
}

void GearView::drawHandBag(const std::array<BoneTransform, BoneCount>& bones, const redline::anim::DetailPose& hands,
                           const redline::anim::DetailRig& rig, int side, float swing, std::vector<redline::MeshInstance>& out) const
{
    const redline::Mesh* bag = m_props.item(GearId::Duffel);
    if (!bag)
        return;
    std::array<BoneTransform, redline::anim::DetailCount> detail;
    redline::anim::detailTransforms(bones, hands, rig, detail);
    const BoneTransform grip = redline::anim::gripSocket(detail, side > 0 ? redline::anim::Side::Right : redline::anim::Side::Left, rig);
    // His facing on the flat (from the hips), the bag's long side (its x) along it.
    glm::vec3 fwd = bones[Pelvis].rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 across = glm::normalize(glm::cross(up, fwd));
    // Hanging from the handles: swung about the hand, fore and aft.
    const glm::quat sw = glm::angleAxis(swing, across);
    const glm::vec3 x = sw * fwd, y = sw * up, z = glm::cross(x, y);
    const glm::mat3 rot(x, y, z);
    // The kit's duffel has its origin at the handles' grip; the bag hangs below it.
    out.push_back({bag, rot, grip.position});
}

float GearView::nightVision(const GearSystem& gear) const
{
    const GearKit& k = gear.kit();
    return k.worn(GearId::NightVision) && k.state(GearId::NightVision).charge > 0.0f ? 1.0f : 0.0f;
}

// --- HUD ---------------------------------------------------------------------

void GearView::drawHud(const GearSystem& gear, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj,
                       const glm::vec3& viewPos, float heading, bool hidden)
{
    if (!m_hudReady || size.x <= 0 || size.y <= 0)
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), s = H / 1080.0f;

    if (!hidden) {
        if (gear.lookingThrough()) {
            if (gear.kit().held() == GearId::Binoculars)
                drawBinoculars(gear, size, heading);
            else
                drawViewfinder(gear, size);
        }

        // Tags: a teal diamond over each tagged person or car, with how far away.
        auto project = [&](const glm::vec3& p, glm::vec2& o) {
            const glm::vec4 c = viewProj * glm::vec4(p, 1.0f);
            if (c.w < 0.1f)
                return false;
            o = {(c.x / c.w * 0.5f + 0.5f) * W, (1.0f - (c.y / c.w * 0.5f + 0.5f)) * H};
            return o.x > -50.0f && o.x < W + 50.0f && o.y > -50.0f && o.y < H + 50.0f;
        };
        for (const Tag& t : gear.tags()) {
            glm::vec2 at;
            const glm::vec3 over = t.lastSeen + glm::vec3(0.0f, t.kind == 1 ? 2.0f : 2.1f, 0.0f);
            if (!project(over, at))
                continue;
            const float r = 9.0f * s;
            m_hud.quad(at + glm::vec2(0, -r), at + glm::vec2(r, 0), at + glm::vec2(0, r), at + glm::vec2(-r, 0), Rgba::black(0.45f));
            const float q = r * 0.66f;
            m_hud.quad(at + glm::vec2(0, -q), at + glm::vec2(q, 0), at + glm::vec2(0, q), at + glm::vec2(-q, 0), kTeal);
            const float d = glm::length(t.lastSeen - viewPos);
            m_hud.shadowedText(fmt("%.0f m", d), at + glm::vec2(0.0f, -r - 6.0f * s), 18.0f * s, kTeal, TextAlign::Center);
        }

        // What's in his hands, its state, and the keys.
        const GearId held = gear.kit().held();
        if (held != GearId::Count && !gear.lookingThrough() && !gear.handledElsewhere()) {
            const GearInfo& g = gearInfo(held);
            const glm::vec2 at{W - 40.0f * s, H - 150.0f * s};
            std::string status = gear.kit().statusText(held);
            if (held == GearId::Flashlight)
                status = (gear.lightOn() ? (gear.strobing() ? "STROBE  " : "ON  ") : "OFF  ") + status;
            m_hud.shadowedText(g.name, at, 30.0f * s, kTeal, TextAlign::Right);
            m_hud.shadowedText(std::string(g.brand) + (status.empty() ? "" : "   " + status), at + glm::vec2(0.0f, 24.0f * s), 20.0f * s,
                               Rgba::white(0.85f), TextAlign::Right);
            const char* keys = "LMB use   X put away";
            if (held == GearId::Binoculars || held == GearId::Camera)
                keys = "RMB raise   LMB tag / shoot   Wheel zoom   X put away";
            else if (held == GearId::Flashlight)
                keys = "LMB click   double-click strobe   RMB point   X put away";
            else if (held == GearId::FirstAid)
                keys = "Hold LMB patch up   X put away";
            else if (held == GearId::MetalDetector)
                keys = "Sweep slowly   Hold LMB dig on a strong signal   X put away";
            m_hud.shadowedText(keys, at + glm::vec2(0.0f, 48.0f * s), 18.0f * s, Rgba::white(0.6f), TextAlign::Right);
        }

        // The metal detector's screen: target ID on a 0-99 scale with the usual bands (iron, foil,
        // gold-ish, pull tab, coin), the signal, a depth estimate and the ground mode.
        if (held == GearId::MetalDetector && !gear.handledElsewhere())
            drawDetector(gear, size);

        // First aid: a ring filling as he wraps.
        if (gear.treating() >= 0.0f) {
            const glm::vec2 c{W * 0.5f, H * 0.62f};
            m_hud.ring(c, 34.0f * s, 7.0f * s, Rgba::black(0.45f));
            m_hud.arc(c, 30.5f * s, 37.5f * s, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * gear.treating(), kTeal);
            m_hud.shadowedText("PATCHING UP", c + glm::vec2(0.0f, 62.0f * s), 22.0f * s, Rgba::white(), TextAlign::Center);
        }

        if (gear.noticeLeft() > 0.0f && !gear.notice().empty()) {
            const float a = std::min(1.0f, gear.noticeLeft() * 3.0f);
            m_hud.shadowedText(gear.notice(), {W * 0.5f, H - 210.0f * s}, 26.0f * s, Rgba::white(a), TextAlign::Center);
        }
    }

    if (m_wheelOpen)
        drawWheel(gear, size);
}

void GearView::drawDetector(const GearSystem& gear, glm::ivec2 size)
{
    const float W = float(size.x), H = float(size.y), s = H / 1080.0f;
    const DetectorReading& r = gear.reading();
    const glm::vec2 box{360.0f * s, 150.0f * s};
    const glm::vec2 at{W - 40.0f * s - box.x, H - 340.0f * s}; // above the tool's name, bottom right
    m_hud.rect(at, box, Rgba{0.07f, 0.09f, 0.07f, 0.78f});
    m_hud.frame(at, box, 2.0f * s, kTeal.withAlpha(0.5f));
    // The ID scale with its bands.
    const glm::vec2 scale0 = at + glm::vec2(18.0f * s, 30.0f * s);
    const float sw = box.x - 36.0f * s;
    const char* bands[] = {"IRON", "FOIL", "GOLD", "ZINC", "SILVER"};
    const float edges[] = {0.0f, 35.0f, 47.0f, 66.0f, 79.0f, 100.0f};
    for (int b = 0; b < 5; ++b) {
        const float x0 = scale0.x + sw * edges[b] / 100.0f, x1 = scale0.x + sw * edges[b + 1] / 100.0f;
        m_hud.rect({x0 + 1.0f * s, scale0.y}, {x1 - x0 - 2.0f * s, 6.0f * s}, b == 0 ? kRed.withAlpha(0.6f) : kTeal.withAlpha(0.35f));
        m_hud.text(bands[b], {(x0 + x1) * 0.5f, scale0.y - 6.0f * s}, 14.0f * s, Rgba::white(0.55f), TextAlign::Center);
    }
    const bool on = r.signal > 0.06f;
    if (on) {
        const float x = scale0.x + sw * float(std::clamp(r.targetId, 0, 99)) / 100.0f;
        m_hud.rect({x - 3.0f * s, scale0.y - 2.0f * s}, {6.0f * s, 12.0f * s}, r.iron ? kRed : Rgba::white());
    }
    // Target ID and depth.
    m_hud.text(on ? fmt("%02d", r.targetId) : "--", at + glm::vec2(18.0f * s, 96.0f * s), 56.0f * s, on ? kTeal : Rgba::white(0.35f));
    m_hud.text("ID", at + glm::vec2(18.0f * s, 112.0f * s), 14.0f * s, Rgba::white(0.5f));
    m_hud.text(on ? fmt("%.0f cm", r.depth * 100.0f) : "", at + glm::vec2(box.x * 0.5f, 84.0f * s), 28.0f * s, Rgba::white(0.9f),
               TextAlign::Center);
    m_hud.text("DEPTH", at + glm::vec2(box.x * 0.5f, 104.0f * s), 14.0f * s, Rgba::white(0.5f), TextAlign::Center);
    // Signal strength: ten segments.
    for (int i = 0; i < 10; ++i) {
        const float lit = r.signal * 10.0f > float(i) ? 1.0f : 0.15f;
        const glm::vec2 p = at + glm::vec2(box.x - 120.0f * s + float(i) * 10.0f * s, 110.0f * s - float(i) * 5.0f * s);
        m_hud.rect(p, {7.0f * s, 8.0f * s + float(i) * 5.0f * s}, (r.iron ? kRed : kTeal).withAlpha(lit));
    }
    const char* ground = "NO GROUND";
    switch (gear.groundUnderCoil()) {
    case Ground::Sand: ground = "BEACH"; break;
    case Ground::Soil: ground = "SOIL"; break;
    case Ground::LakeBed: ground = "LAKE BED"; break;
    case Ground::RiverBed: ground = "RIVER BED"; break;
    default: break;
    }
    m_hud.text(std::string("FATHOM DEEPDIVER   ") + ground, at + glm::vec2(18.0f * s, box.y - 12.0f * s), 14.0f * s, Rgba::white(0.55f));
    // Digging: a bar under the screen.
    if (gear.digging() >= 0.0f) {
        const glm::vec2 bar = at + glm::vec2(0.0f, box.y + 12.0f * s);
        m_hud.rect(bar, {box.x, 8.0f * s}, Rgba::black(0.5f));
        m_hud.rect(bar, {box.x * std::clamp(gear.digging(), 0.0f, 1.0f), 8.0f * s}, kTeal);
        m_hud.shadowedText("DIGGING", bar + glm::vec2(box.x * 0.5f, 34.0f * s), 22.0f * s, Rgba::white(), TextAlign::Center);
    }
}

void GearView::drawWheel(const GearSystem& gear, glm::ivec2 size)
{
    const float W = float(size.x), H = float(size.y), s = H / 1080.0f;
    const std::vector<WheelEntry> entries = gear.kit().wheelEntries();
    const int rows = (kGearCount + kCols - 1) / kCols;
    const glm::vec2 centre{W * 0.5f, H * 0.5f};
    const glm::vec2 grid{kCols * (kTileW + kGap) - kGap, rows * (kTileH + kGap) - kGap};
    const glm::vec2 origin = centre - grid * 0.5f * s;

    m_hud.rect({0.0f, 0.0f}, {W, H}, Rgba::black(0.35f));
    m_hud.shadowedText("EQUIPMENT", origin + glm::vec2(0.0f, -20.0f * s), 40.0f * s, kTeal);
    char kg[64];
    std::snprintf(kg, sizeof kg, "CARRYING %.1f KG   DUFFEL %.0f / %.0f L", gear.kit().carriedKg(), gear.kit().duffelLitresUsed(),
                  GearKit::kDuffelLitres);
    m_hud.shadowedText(kg, origin + glm::vec2(grid.x * s, -20.0f * s), 22.0f * s, Rgba::white(0.75f), TextAlign::Right);

    for (int i = 0; i < int(entries.size()); ++i) {
        const WheelEntry& e = entries[size_t(i)];
        const glm::vec2 at = origin + glm::vec2(float(i % kCols) * (kTileW + kGap), float(i / kCols) * (kTileH + kGap)) * s;
        const glm::vec2 tile{kTileW * s, kTileH * s};
        const bool hover = i == m_hover;
        m_hud.rect(at, tile, hover ? Rgba{0.05f, 0.22f, 0.21f, 0.92f} : Rgba::black(e.owned ? 0.7f : 0.45f));
        if (hover)
            m_hud.frame(at, tile, 2.0f * s, kTeal);
        else if (e.active)
            m_hud.frame(at, tile, 2.0f * s, kTeal.withAlpha(0.6f));
        const float a = e.owned ? 1.0f : 0.38f;
        m_hud.text(e.category, at + glm::vec2(10.0f * s, 22.0f * s), 16.0f * s, Rgba::white(0.55f * a));
        if (e.active)
            m_hud.text(e.id == GearId::Duffel || e.id == GearId::Mask || e.id == GearId::Headphones || e.id == GearId::NightVision ||
                               e.id == GearId::Scuba
                           ? "WORN"
                           : (gearInfo(e.id).carry == Carry::Switch ? "ON" : "IN HAND"),
                       at + glm::vec2(tile.x - 10.0f * s, 22.0f * s), 16.0f * s, kTeal, TextAlign::Right);
        m_hud.text(e.name, at + glm::vec2(10.0f * s, 52.0f * s), 26.0f * s, kTeal.withAlpha(a));
        m_hud.text(e.owned ? e.status : "$" + std::to_string(gearInfo(e.id).price), at + glm::vec2(10.0f * s, 76.0f * s), 18.0f * s,
                   Rgba::white(0.8f * a));
        if (e.level >= 0.0f) {
            const glm::vec2 bar{at.x + 10.0f * s, at.y + tile.y - 14.0f * s};
            const float bw = tile.x - 20.0f * s;
            m_hud.rect(bar, {bw, 4.0f * s}, Rgba::white(0.15f));
            m_hud.rect(bar, {bw * std::clamp(e.level, 0.0f, 1.0f), 4.0f * s}, e.level < 0.2f ? kRed : kTeal);
        }
    }

    // The hovered item: what it is and how to use it.
    if (m_hover >= 0 && m_hover < int(entries.size())) {
        const WheelEntry& e = entries[size_t(m_hover)];
        const glm::vec2 at{centre.x, origin.y + grid.y * s + 44.0f * s};
        m_hud.shadowedText(e.brand + "  -  " + e.blurb, at, 22.0f * s, Rgba::white(0.9f), TextAlign::Center);
        std::string hint = e.owned ? "Let go to pick it" : "Not owned: buy it at a " +
                                                               std::string(gearInfo(e.id).shop == Shop::Hardware   ? "hardware store"
                                                                           : gearInfo(e.id).shop == Shop::Outdoors ? "outdoors store"
                                                                           : gearInfo(e.id).shop == Shop::Electronics ? "electronics store"
                                                                           : gearInfo(e.id).shop == Shop::Pawn       ? "pawn shop"
                                                                           : gearInfo(e.id).shop == Shop::Pharmacy   ? "pharmacy"
                                                                                                                     : "fence");
        if (e.id == GearId::Mask && e.owned)
            hint += "   Mouse wheel: next mask";
        m_hud.shadowedText(hint, at + glm::vec2(0.0f, 28.0f * s), 20.0f * s, kTeal.withAlpha(0.85f), TextAlign::Center);
    }
}

void GearView::drawBinoculars(const GearSystem& gear, glm::ivec2 size, float heading)
{
    const float W = float(size.x), H = float(size.y), s = H / 1080.0f;
    // Two overlapping eyepiece circles; everything outside them is black.
    const float r = H * 0.47f;
    const glm::vec2 cl{W * 0.5f - r * 0.52f, H * 0.5f}, cr{W * 0.5f + r * 0.52f, H * 0.5f};
    const Rgba black = Rgba::black(1.0f);
    const float strip = std::max(2.0f, 2.0f * s);
    for (float y = 0.0f; y < H; y += strip) {
        const float yc = y + strip * 0.5f - H * 0.5f;
        if (std::abs(yc) >= r) {
            m_hud.rect({0.0f, y}, {W, strip}, black);
            continue;
        }
        const float hw = std::sqrt(r * r - yc * yc);
        const float x0 = cl.x - hw, x1 = cr.x + hw;
        m_hud.rect({0.0f, y}, {std::max(0.0f, x0), strip}, black);
        m_hud.rect({x1, y}, {std::max(0.0f, W - x1), strip}, black);
        // Where the circles don't overlap (top and bottom of the middle): a dark notch.
        if (cl.x + hw < cr.x - hw)
            m_hud.rect({cl.x + hw, y}, {(cr.x - hw) - (cl.x + hw), strip}, black);
    }
    // A soft dark edge inside each eyepiece, on its outer side only.
    for (int i = 0; i < 6; ++i) {
        const float w = 7.0f * s;
        const float rr = r - float(i) * w;
        const Rgba c = Rgba::black(0.5f * (1.0f - float(i) / 6.0f));
        m_hud.arc(cl, rr - w, rr, kPi * 0.5f, kPi * 1.5f, c);
        m_hud.arc(cr, rr - w, rr, -kPi * 0.5f, kPi * 0.5f, c);
    }

    // The reticle: a thin cross with a gap, stadia ticks, and the rangefinder's box.
    const glm::vec2 c{W * 0.5f, H * 0.5f};
    const Rgba ink = Rgba{0.05f, 0.05f, 0.05f, 0.85f};
    const float gap = 26.0f * s, arm = 240.0f * s, t = 1.5f * s;
    m_hud.line(c + glm::vec2(-arm, 0), c + glm::vec2(-gap, 0), t, ink);
    m_hud.line(c + glm::vec2(gap, 0), c + glm::vec2(arm, 0), t, ink);
    m_hud.line(c + glm::vec2(0, gap), c + glm::vec2(0, arm), t, ink);
    for (int i = 1; i <= 5; ++i) {
        const float x = gap + float(i) * 36.0f * s, h = (i % 5 == 0 ? 12.0f : 6.0f) * s;
        m_hud.line(c + glm::vec2(x, -h), c + glm::vec2(x, h), t, ink);
        m_hud.line(c + glm::vec2(-x, -h), c + glm::vec2(-x, h), t, ink);
    }
    const GearWorld::Target* target = gear.inReticle();
    const Rgba box = target ? kTeal : Rgba{0.85f, 0.1f, 0.08f, 0.9f};
    m_hud.frame(c - glm::vec2(14.0f * s), glm::vec2(28.0f * s), 1.5f * s, box);

    // Range, bearing, magnification (the readout a real LRF shows inside the view, in red).
    const Rgba led{0.95f, 0.16f, 0.1f, 0.95f};
    const float range = gear.range();
    m_hud.text(range > 0.0f ? fmt("%.0f M", range) : "- - - M", c + glm::vec2(0.0f, 70.0f * s), 30.0f * s, led, TextAlign::Center);
    const float hdg = std::fmod(heading + 360.0f, 360.0f);
    m_hud.text(fmt("%03.0f", hdg) + std::string("  ") + compassPoint(hdg), c + glm::vec2(0.0f, -64.0f * s), 24.0f * s, led,
               TextAlign::Center);
    m_hud.text("10X", c + glm::vec2(r * 0.7f, r * 0.62f), 22.0f * s, Rgba::white(0.6f), TextAlign::Center);
    if (target) {
        m_hud.shadowedText(target->label, c + glm::vec2(0.0f, 120.0f * s), 26.0f * s, kTeal, TextAlign::Center);
        const bool tagged = std::any_of(gear.tags().begin(), gear.tags().end(),
                                        [&](const Tag& tg) { return tg.id == target->id && tg.kind == target->kind; });
        m_hud.shadowedText(tagged ? "TAGGED" : "LMB  TAG", c + glm::vec2(0.0f, 146.0f * s), 20.0f * s, Rgba::white(0.8f),
                           TextAlign::Center);
    }
    // Battery, bottom of the right eyepiece.
    const float batt = gear.kit().state(GearId::Binoculars).charge;
    if (batt < 0.15f)
        m_hud.text("LOW BATT", c + glm::vec2(-r * 0.7f, r * 0.62f), 20.0f * s, led, TextAlign::Center);
}

void GearView::drawViewfinder(const GearSystem& gear, glm::ivec2 size)
{
    const float W = float(size.x), H = float(size.y), s = H / 1080.0f;
    // A 3:2 frame inside the screen, darkened outside it.
    const float fh = H * 0.86f, fw = std::min(W * 0.92f, fh * 1.5f);
    const glm::vec2 o{(W - fw) * 0.5f, (H - fh) * 0.5f};
    const Rgba dim = Rgba::black(0.55f);
    m_hud.rect({0, 0}, {W, o.y}, dim);
    m_hud.rect({0, o.y + fh}, {W, H - o.y - fh}, dim);
    m_hud.rect({0, o.y}, {o.x, fh}, dim);
    m_hud.rect({o.x + fw, o.y}, {W - o.x - fw, fh}, dim);
    // Thirds grid, corner brackets, the focus point.
    const Rgba grid = Rgba::white(0.18f);
    for (int i = 1; i < 3; ++i) {
        m_hud.line({o.x + fw * float(i) / 3.0f, o.y}, {o.x + fw * float(i) / 3.0f, o.y + fh}, 1.0f * s, grid);
        m_hud.line({o.x, o.y + fh * float(i) / 3.0f}, {o.x + fw, o.y + fh * float(i) / 3.0f}, 1.0f * s, grid);
    }
    const float L = 46.0f * s, t = 2.0f * s;
    const Rgba w = Rgba::white(0.9f);
    for (int k = 0; k < 4; ++k) {
        const float sx = (k & 1) ? -1.0f : 1.0f, sy = (k & 2) ? -1.0f : 1.0f;
        const glm::vec2 p{(k & 1) ? o.x + fw : o.x, (k & 2) ? o.y + fh : o.y};
        m_hud.line(p, p + glm::vec2(sx * L, 0.0f), t, w);
        m_hud.line(p, p + glm::vec2(0.0f, sy * L), t, w);
    }
    const glm::vec2 c{W * 0.5f, H * 0.5f};
    m_hud.frame(c - glm::vec2(34.0f, 24.0f) * s, glm::vec2(68.0f, 48.0f) * s, 2.0f * s,
                gear.inReticle() ? Rgba{0.3f, 0.95f, 0.35f, 0.95f} : w);
    // The info line under the picture, the way a mirrorless body shows it.
    const float y = o.y + fh - 18.0f * s;
    m_hud.text(fmt("%.0f MM", gear.focalLength()), {o.x + 24.0f * s, y}, 26.0f * s, w);
    m_hud.text("1/250   F5.6   ISO AUTO", {c.x, y}, 26.0f * s, w, TextAlign::Center);
    const GearState& st = gear.kit().state(GearId::Camera);
    const int left = std::max(0, int(st.charge * 450.0f));
    m_hud.text("[" + std::to_string(left) + "]", {o.x + fw - 24.0f * s, y}, 26.0f * s, w, TextAlign::Right);
    // Battery icon, top right.
    const glm::vec2 b{o.x + fw - 70.0f * s, o.y + 22.0f * s};
    m_hud.frame(b, glm::vec2(40.0f, 18.0f) * s, 2.0f * s, w);
    m_hud.rect(b + glm::vec2(40.0f, 5.0f) * s, glm::vec2(4.0f, 8.0f) * s, w);
    m_hud.rect(b + glm::vec2(4.0f) * s, glm::vec2(32.0f * std::clamp(st.charge, 0.0f, 1.0f), 10.0f) * s,
               st.charge < 0.15f ? kRed : w);
    m_hud.text("PHOTO", {o.x + 24.0f * s, o.y + 40.0f * s}, 22.0f * s, kAmber);
    // The shutter: a blink of black.
    if (m_shutterFlash > 0.0f)
        m_hud.rect({0, 0}, {W, H}, Rgba::black(std::min(1.0f, m_shutterFlash / 0.08f)));
}

} // namespace sandbox::gear
