#include "gear/GearSystem.h"

#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::gear {

namespace {
constexpr float kRaiseSeconds = 0.35f;    // binoculars / camera up to the eye
constexpr float kDoubleClick = 0.35f;     // flashlight: two clicks this close = strobe
constexpr float kStrobeHz = 12.0f;        // tactical strobes run ~10-15 Hz
constexpr float kRangefinderMax = 1500.0f; // metres (a 10x42 LRF reads ~1,400-1,800 m on hard targets)
constexpr float kTagSeconds = 120.0f;
constexpr float kTreatSeconds = 4.0f;
constexpr float kLighterSeconds = 1800.0f; // a full lighter: about half an hour of flame

float approach(float v, float target, float rate)
{
    return v < target ? std::min(target, v + rate) : std::max(target, v - rate);
}
} // namespace

void GearSystem::say(const std::string& text, float seconds)
{
    m_notice = text;
    m_noticeLeft = seconds;
}

float GearSystem::opticFov() const
{
    if (m_raise < 0.5f)
        return 0.0f;
    switch (m_kit.held()) {
    case GearId::Binoculars:
        // 10x: a 6.5 degree true field across; on a 16:9 screen that's ~3.7 degrees tall.
        return 3.7f;
    case GearId::Camera:
        // Full frame (24 mm tall sensor): vertical angle of view = 2 atan(12 / f).
        return glm::degrees(2.0f * std::atan(12.0f / m_focal));
    default:
        return 0.0f;
    }
}

void GearSystem::step(const GearInput& in, const GearWorld& w, float dt)
{
    m_events.clear();
    m_photo = false;
    m_clock += dt;
    m_noticeLeft = std::max(0.0f, m_noticeLeft - dt);
    m_shutterCool = std::max(0.0f, m_shutterCool - dt);

    // The wheel.
    if (in.pick >= 0 && in.pick < kGearCount) {
        const GearId id = GearId(in.pick);
        const GearInfo& g = gearInfo(id);
        if (!m_kit.owns(id)) {
            say(std::string("You don't have a ") + g.name + " (" + g.brand + ", $" + std::to_string(g.price) + ")");
        } else {
            const bool wasOn = m_kit.worn(id);
            const GearId wasHeld = m_kit.held();
            m_kit.select(id);
            switch (g.carry) {
            case Carry::Hand:
                emit(m_kit.held() == id ? GearSound::Equip : GearSound::Stow, w.eye);
                if (wasHeld != GearId::Count && wasHeld != id)
                    emit(GearSound::Stow, w.eye);
                break;
            case Carry::Worn: {
                const bool on = m_kit.worn(id);
                GearSound s = on ? GearSound::BagOn : GearSound::BagOff;
                if (id == GearId::Mask)
                    s = on ? GearSound::MaskOn : GearSound::MaskOff;
                else if (id == GearId::Headphones || id == GearId::NightVision)
                    s = on ? GearSound::HeadphonesOn : GearSound::HeadphonesOff;
                emit(s, w.eye);
                if (id == GearId::Duffel && on != wasOn)
                    emit(GearSound::Zipper, w.eye);
                break;
            }
            case Carry::Switch:
                emit(m_kit.worn(id) ? GearSound::SwitchOn : GearSound::SwitchOff, w.eye);
                say(std::string(g.name) + (m_kit.worn(id) ? " on" : " off"), 1.5f);
                break;
            }
        }
    }
    if (in.maskCycle) {
        for (int k = 1; k <= kMaskCount; ++k) {
            const MaskKind next = MaskKind((int(m_kit.mask()) + k) % kMaskCount);
            if (m_kit.ownsMask(next)) {
                m_kit.setMask(next);
                break;
            }
        }
        say(maskInfo(m_kit.mask()).name, 1.5f);
        if (m_kit.masked())
            emit(GearSound::MaskOn, w.eye);
    }
    if (in.holster && m_kit.held() != GearId::Count) {
        m_kit.holster();
        emit(GearSound::Stow, w.eye);
    }
    if (m_kit.held() != m_lastHeld) {
        // Switching tools: the flashlight and lighter go off, the eye comes away.
        m_lightOn = m_strobe = false;
        m_flame = false;
        m_treat = -1.0f;
        m_raise = 0.0f;
        m_raisedSound = false;
        m_lastHeld = m_kit.held();
    }
    stepWorn(in, w, dt);
    stepHeld(in, w, dt);

    // Tags follow their person or car until they run out or vanish.
    for (Tag& t : m_tags) {
        glm::vec3 p;
        if (w.locate && w.locate(t.id, t.kind, p))
            t.lastSeen = p;
        else if (w.locate)
            t.until = std::min(t.until, w.time); // gone
    }
    m_tags.erase(std::remove_if(m_tags.begin(), m_tags.end(), [&](const Tag& t) { return t.until <= w.time; }), m_tags.end());
}

void GearSystem::stepWorn(const GearInput&, const GearWorld& w, float dt)
{
    // Headphones: active noise cancelling pulls the street down ~20-25 dB; dead, the cups
    // alone still take ~10 dB off.
    float hush = 0.0f;
    if (m_kit.worn(GearId::Headphones)) {
        m_kit.drain(GearId::Headphones, dt);
        hush = m_kit.state(GearId::Headphones).charge > 0.0f ? 0.85f : 0.4f;
    }
    m_hush = approach(m_hush, hush, dt / 0.6f);
    m_maskBlend = approach(m_maskBlend, m_kit.masked() ? 1.0f : 0.0f, dt / 0.5f);
    if (m_kit.worn(GearId::Scanner))
        m_kit.drain(GearId::Scanner, dt);
    if (m_kit.worn(GearId::NightVision))
        m_kit.drain(GearId::NightVision, dt);
    if (m_kit.worn(GearId::Scuba) && w.underwater)
        m_kit.drain(GearId::Scuba, dt);
}

void GearSystem::stepHeld(const GearInput& in, const GearWorld& w, float dt)
{
    const GearId held = m_kit.held();
    const bool able = w.onFoot && w.canUse;
    const bool eyepiece = held == GearId::Binoculars || held == GearId::Camera;
    const float raiseTarget = able && in.aim && (eyepiece || held == GearId::Flashlight) ? 1.0f : 0.0f;
    m_raise = approach(m_raise, raiseTarget, dt / kRaiseSeconds);
    if (eyepiece && m_raise > 0.5f && !m_raisedSound) {
        emit(GearSound::Raise, w.eye);
        m_raisedSound = true;
    } else if (m_raise < 0.2f) {
        m_raisedSound = false;
    }
    m_range = lookingThrough() ? m_range : -1.0f;
    m_reticle = {};

    switch (held) {
    case GearId::Binoculars: {
        if (!lookingThrough())
            break;
        // The laser fires a few times a second while you look; the LRF's coin cell lasts ages.
        m_kit.drain(held, dt);
        m_rangeTimer -= dt;
        if (m_rangeTimer <= 0.0f && w.rayDistance) {
            m_range = w.rayDistance(w.viewPos, w.viewDir, kRangefinderMax);
            m_rangeTimer = 0.25f;
        }
        // Whoever's under the reticle (a 1.2 degree circle at 10x).
        if (w.targets) {
            float best = std::cos(glm::radians(1.2f));
            for (const GearWorld::Target& t : w.targets()) {
                const glm::vec3 d = t.position - w.viewPos;
                const float len = glm::length(d);
                if (len < 1.0f || len > kRangefinderMax)
                    continue;
                const float c = glm::dot(d / len, w.viewDir);
                if (c > best) {
                    best = c;
                    m_reticle = t;
                }
            }
        }
        if (in.usePressed) {
            emit(GearSound::RangeBeep, w.eye);
            if (m_reticle.id) {
                auto it = std::find_if(m_tags.begin(), m_tags.end(),
                                       [&](const Tag& t) { return t.id == m_reticle.id && t.kind == m_reticle.kind; });
                if (it == m_tags.end()) {
                    m_tags.push_back({m_reticle.id, m_reticle.kind, m_reticle.position, m_reticle.label, w.time + kTagSeconds});
                    if (m_tags.size() > 8)
                        m_tags.erase(m_tags.begin());
                } else {
                    it->until = w.time + kTagSeconds;
                }
                say("Tagged: " + m_reticle.label, 2.0f);
            } else if (m_range > 0.0f) {
                say(std::to_string(int(std::round(m_range))) + " m", 1.5f);
            } else {
                say("No return", 1.2f);
            }
        }
        break;
    }
    case GearId::Camera: {
        if (m_raise > 0.5f) {
            m_kit.drain(held, dt); // the viewfinder and sensor
            if (std::abs(in.zoom) > 0.01f) {
                const float before = m_focal;
                m_focal = std::clamp(m_focal * std::pow(1.15f, in.zoom), 24.0f, 105.0f);
                if (std::abs(m_focal - before) > 0.1f)
                    emit(GearSound::ZoomStep, w.eye);
            }
        }
        if (in.usePressed && lookingThrough() && m_shutterCool <= 0.0f) {
            if (!m_kit.usable(held)) {
                emit(GearSound::Empty, w.eye);
                say("Camera battery dead");
            } else {
                m_photo = true;
                ++m_shots;
                m_shutterCool = 0.12f; // ~8 frames a second, like a real burst
                emit(GearSound::Shutter, w.eye);
                m_kit.drain(held, gearInfo(held).runtimeSeconds / 450.0f); // ~450 shots a charge (CIPA)
            }
        }
        break;
    }
    case GearId::Flashlight: {
        if (in.usePressed && able) {
            if (!m_kit.usable(held)) {
                emit(GearSound::Empty, w.eye);
                say("Flashlight battery dead");
                m_lightOn = false;
            } else if (m_clock - m_lastClick < kDoubleClick) {
                // Second click straight after the first: strobe (lit) instead of off.
                m_lightOn = true;
                m_strobe = true;
                emit(GearSound::ClickOn, w.eye);
            } else {
                m_lightOn = !m_lightOn;
                m_strobe = false;
                emit(m_lightOn ? GearSound::ClickOn : GearSound::ClickOff, w.eye);
            }
            m_lastClick = m_clock;
        }
        if (m_lightOn) {
            m_kit.drain(held, dt);
            if (!m_kit.usable(held)) {
                m_lightOn = m_strobe = false;
                say("Flashlight battery dead");
            }
        }
        m_strobeClock += dt;
        m_strobeLit = std::fmod(m_strobeClock * kStrobeHz, 1.0f) < 0.5f;
        break;
    }
    case GearId::Lighter: {
        if (in.usePressed && able) {
            if (!m_flame && m_kit.state(held).charge <= 0.0f) {
                emit(GearSound::Empty, w.eye);
                say("Lighter's out of fuel");
            } else {
                m_flame = !m_flame;
                emit(m_flame ? GearSound::LighterOpen : GearSound::LighterClose, w.eye);
            }
        }
        if (m_flame) {
            GearState& s = m_kit.state(held);
            s.charge = std::max(0.0f, s.charge - dt / kLighterSeconds);
            if (s.charge <= 0.0f || w.underwater)
                m_flame = false;
        }
        break;
    }
    case GearId::FirstAid: {
        if (in.use && able && m_kit.usable(held)) {
            if (m_treat < 0.0f) {
                m_treat = 0.0f;
                emit(GearSound::Tear, w.eye);
            }
            m_treat += dt / kTreatSeconds;
            if (m_treat >= 1.0f) {
                if (w.heal && w.heal(35.0f)) {
                    m_kit.useCount(held);
                    say("Patched up (" + m_kit.statusText(held) + " left)");
                } else {
                    say("Nothing to patch up");
                }
                m_treat = -1.0f;
            }
        } else {
            m_treat = -1.0f;
            if (in.usePressed && !m_kit.usable(held))
                say("The kit's empty");
        }
        break;
    }
    case GearId::Count:
        break;
    default:
        if (in.usePressed && able) {
            const GearInfo& g = gearInfo(held);
            say(std::string(g.name) + ": " + g.blurb, 3.0f);
        }
        break;
    }
}

std::string GearSystem::maskDescription() const
{
    return m_kit.masked() ? maskInfo(m_kit.mask()).description : std::string();
}

std::string GearSystem::carryingDescription() const
{
    if (m_kit.worn(GearId::Duffel))
        return "black duffel bag";
    if (m_kit.worn(GearId::Scuba))
        return "scuba tank";
    return {};
}

std::string GearSystem::toolDescription() const
{
    switch (m_kit.held()) {
    case GearId::PryBar: return "crowbar";
    case GearId::BoltCutters: return "bolt cutters";
    case GearId::CutOffTool: return "power saw";
    case GearId::MetalDetector: return "metal detector";
    case GearId::FishingRod: return "fishing rod";
    case GearId::Camera: return "camera";
    case GearId::Binoculars: return "binoculars";
    case GearId::Laptop: return "laptop";
    case GearId::JerryCan: return "gas can";
    case GearId::Flashlight: return lightOn() ? "flashlight" : "";
    case GearId::Drone: return "drone controller";
    default: return {};
    }
}

} // namespace sandbox::gear
