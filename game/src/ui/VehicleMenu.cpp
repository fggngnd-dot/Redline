#include "ui/VehicleMenu.h"

#include <redline/Textures.h>
#include <redline/Window.h>

#include <algorithm>
#include <cmath>

namespace sandbox::ui {

using redline::Rgba;
using redline::TextAlign;
using vehicles::Command;
using vehicles::VehicleClass;
namespace in = redline::input;

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kPadHold = 0.30f;   // D-pad left held this long: the menu (a tap is the left signal)
const Rgba kAccent{0.86f, 0.13f, 0.16f, 1.0f};
const Rgba kAmber{1.0f, 0.68f, 0.18f, 1.0f};
const Rgba kLit{0.55f, 0.86f, 1.0f, 1.0f};

// Slice i of n, slice 0 at the top, going clockwise (screen y down).
float sliceAngle(int i, int n) { return -kPi * 0.5f + float(i) * 2.0f * kPi / float(std::max(n, 1)); }
int sliceAt(glm::vec2 v, int n)
{
    float a = std::atan2(v.y, v.x) + kPi * 0.5f;
    a = std::fmod(a + 2.0f * kPi + kPi / float(n), 2.0f * kPi);
    return std::clamp(int(a / (2.0f * kPi / float(n))), 0, n - 1);
}
} // namespace

const char* pageName(VehicleMenu::Page page, VehicleClass cls)
{
    switch (page) {
    case VehicleMenu::Page::Radio: return "Radio";
    case VehicleMenu::Page::Drive: return cls == VehicleClass::Car || cls == VehicleClass::Bike ? "Drive" : "Pilot";
    case VehicleMenu::Page::Vehicle:
        switch (cls) {
        case VehicleClass::Boat: return "Boat";
        case VehicleClass::Plane: return "Aircraft";
        case VehicleClass::Helicopter: return "Helicopter";
        case VehicleClass::Airship: return "Airship";
        case VehicleClass::Bike: return "Bike";
        case VehicleClass::Car: break;
        }
        return "Vehicle";
    }
    return "";
}

void VehicleMenu::loadHud()
{
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

std::vector<VehicleMenu::Page> VehicleMenu::pages(const VehicleMenuFrame& f) const
{
    std::vector<Page> out;
    if (f.radio)
        out.push_back(Page::Radio);
    if (f.controls && !f.controls->tiles(0, f.now).empty())
        out.push_back(Page::Vehicle);
    out.push_back(Page::Drive); // the camera tiles are always there
    return out;
}

std::vector<VehicleMenu::Item> VehicleMenu::items(Page page, const VehicleMenuFrame& f) const
{
    std::vector<Item> out;
    if (page == Page::Radio) {
        if (!f.radio)
            return out;
        Item off;
        off.label = "Off";
        off.state = f.radio->current() < 0 ? "Off" : "";
        off.action = "TURN OFF";
        off.station = -1;
        off.icon = "power";
        off.on = f.radio->current() < 0;
        out.push_back(off);
        for (int s = 0; s < f.radio->stations(); ++s) {
            Item it;
            it.label = f.radio->name(s);
            it.state = f.radio->dial(s);
            it.action = "TUNE IN";
            it.station = s;
            it.on = f.radio->current() == s;
            out.push_back(it);
        }
        return out;
    }
    const int ctlPage = page == Page::Vehicle ? 0 : 1;
    if (page == Page::Drive) {
        Item cam;
        static const char* const kDist[] = {"Close", "Normal", "Far"};
        cam.label = "Camera";
        cam.state = kDist[std::clamp(f.cameraDistance, 0, 2)];
        cam.action = "NEXT VIEW";
        cam.icon = "camera";
        cam.drive = DriveAction::CameraDistance;
        out.push_back(cam);
        Item cine;
        cine.label = "Cinematic camera";
        cine.state = f.cinematic ? "On" : "Off";
        cine.action = f.cinematic ? "TURN OFF" : "TURN ON";
        cine.icon = "cinematic";
        cine.on = f.cinematic;
        cine.drive = DriveAction::CinematicCamera;
        out.push_back(cine);
        if (f.autoDriveAvailable) {
            Item ad;
            ad.label = "Auto-drive";
            ad.state = f.autoDriving ? "Driving to the waypoint" : f.hasWaypoint ? "Off" : "No waypoint";
            ad.action = f.autoDriving ? "TAKE THE WHEEL" : "DRIVE ME THERE";
            ad.enabled = f.autoDriving || f.hasWaypoint;
            ad.reason = ad.enabled ? "" : "Set a waypoint on the map";
            ad.icon = "autodrive";
            ad.on = f.autoDriving;
            ad.drive = DriveAction::AutoDrive;
            out.push_back(ad);
            Item st;
            st.label = "Driving style";
            st.state = f.autoDriveFast ? "In a hurry" : "Careful";
            st.action = f.autoDriveFast ? "TAKE IT EASY" : "HURRY UP";
            st.icon = "style";
            st.drive = DriveAction::AutoDriveStyle;
            out.push_back(st);
        }
    }
    if (f.controls)
        for (const vehicles::TileState& t : f.controls->tiles(ctlPage, f.now)) {
            Item it;
            it.label = t.label;
            it.state = t.state;
            it.action = t.action;
            it.reason = t.reason;
            it.icon = t.icon;
            it.enabled = t.enabled;
            it.on = t.on;
            it.command = t.command;
            out.push_back(it);
        }
    return out;
}

void VehicleMenu::forceOpen(Page page, int tile)
{
    m_open = true;
    m_page = page;
    m_hover = tile;
    m_cursor = glm::vec2(0.0f);
}

void VehicleMenu::stepPage(int dir, const VehicleMenuFrame& frame)
{
    const std::vector<Page> list = pages(frame);
    if (list.empty())
        return;
    int at = 0;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == m_page)
            at = int(i);
    const int n = int(list.size());
    const int next = ((at + dir) % n + n) % n;
    if (next == at)
        return;
    m_page = list[size_t(next)];
    m_cursor = glm::vec2(0.0f);
    m_slide = float(dir);
    // On the radio page start on the station playing; elsewhere on the first tile.
    m_hover = 0;
    if (m_page == Page::Radio && frame.radio)
        m_hover = frame.radio->current() + 1;
}

void VehicleMenu::activate(const Item& item, const VehicleMenuFrame& frame, VehicleMenuOutput& out)
{
    if (!item.enabled) {
        m_note = item.reason.empty() ? "Not now" : item.reason;
        m_noteTime = 2.2f;
        return;
    }
    m_pulse = 1.0f;
    if (item.station >= -1 && frame.radio) {
        frame.radio->tune(item.station);
        return;
    }
    if (item.drive != DriveAction::None) {
        out.drive = item.drive;
        return;
    }
    if (item.command != Command::Count)
        out.commands.push_back(item.command);
}

void VehicleMenu::readInput(redline::Window& window, const VehicleMenuFrame& frame, bool allowed, bool menuKeyDown, float dt,
                            VehicleMenuOutput& out)
{
    m_tapped = m_padTapped = false;
    m_pulse = std::max(0.0f, m_pulse - dt * 3.0f);
    m_noteTime = std::max(0.0f, m_noteTime - dt);
    m_slide *= std::exp(-dt * 14.0f);
    if (!allowed || !frame.inVehicle) {
        m_open = false;
        m_keyWasDown = m_padWasDown = false;
        m_held = m_padHeld = 0.0f;
        return;
    }
    // Opening: hold U, or hold D-pad left. A quick tap of either is someone else's (the radio, the signal).
    const bool padDown = window.rawDown(in::pad(in::PadLeft));
    if (menuKeyDown) {
        m_held = m_keyWasDown ? m_held + dt : 0.0f;
        if (!m_open && m_held >= kHoldToOpen) {
            const std::vector<Page> list = pages(frame);
            if (std::find(list.begin(), list.end(), m_page) == list.end() && !list.empty())
                m_page = list.front();
            m_open = true;
            m_openedByPad = false;
            m_cursor = glm::vec2(0.0f);
            m_hover = m_page == Page::Radio && frame.radio ? frame.radio->current() + 1 : -1;
        }
    }
    if (padDown) {
        m_padHeld = m_padWasDown ? m_padHeld + dt : 0.0f;
        if (!m_open && m_padHeld >= kPadHold) {
            const std::vector<Page> list = pages(frame);
            if (std::find(list.begin(), list.end(), m_page) == list.end() && !list.empty())
                m_page = list.front();
            m_open = true;
            m_openedByPad = true;
            m_hover = m_page == Page::Radio && frame.radio ? frame.radio->current() + 1 : 0;
        }
    }
    const bool keyReleased = m_keyWasDown && !menuKeyDown;
    const bool padReleased = m_padWasDown && !padDown;
    m_keyWasDown = menuKeyDown;
    m_padWasDown = padDown;

    if (!m_open) {
        if (keyReleased)
            m_tapped = true;
        if (padReleased)
            m_padTapped = true;
        return;
    }

    std::vector<Item> list = items(m_page, frame);
    const int n = int(list.size());
    // Pages: the mouse wheel, Page Up / Page Down, or the right stick flicked up or down.
    const float scroll = window.rawScroll();
    if (scroll > 0.0f || window.rawPressed(in::key(redline::Key::PageUp)))
        stepPage(-1, frame);
    else if (scroll < 0.0f || window.rawPressed(in::key(redline::Key::PageDown)))
        stepPage(+1, frame);
    const glm::vec2 rs = window.padStick(true);
    if (!m_stickFlicked && std::abs(rs.y) > 0.75f && std::abs(rs.y) > std::abs(rs.x) * 1.5f) {
        stepPage(rs.y < 0.0f ? -1 : +1, frame); // stick up (negative y) is the page above
        m_stickFlicked = true;
    } else if (std::abs(rs.y) < 0.35f) {
        m_stickFlicked = false;
    }
    list = items(m_page, frame);
    const int count = int(list.size());
    (void)n;
    if (count == 0)
        return;
    // Picking: point with the mouse; or step with Q / E, LB / RB.
    const glm::vec2 md = window.mouseDelta();
    if (md != glm::vec2(0.0f)) {
        m_cursor += md;
        const float len = glm::length(m_cursor);
        if (len > 140.0f)
            m_cursor *= 140.0f / len;
        if (len > 22.0f)
            m_hover = sliceAt(m_cursor, count);
    }
    const int step = int(window.rawPressed(in::key(redline::Key::E)) || window.rawPressed(in::pad(in::PadRB))) -
                     int(window.rawPressed(in::key(redline::Key::Q)) || window.rawPressed(in::pad(in::PadLB)));
    if (step != 0) {
        m_hover = m_hover < 0 ? (step > 0 ? 0 : count - 1) : ((m_hover + step) % count + count) % count;
        m_cursor = glm::vec2(0.0f);
    }
    m_hover = std::min(m_hover, count - 1);
    const bool act = window.rawPressed(in::mouse(redline::MouseButton::Left)) || window.rawPressed(in::key(redline::Key::Enter)) ||
                     window.rawPressed(in::pad(in::PadA));
    if (act && m_hover >= 0)
        activate(list[size_t(m_hover)], frame, out);

    // Letting go closes it (on the Radio page, tuning in to the station picked).
    const bool letGo = m_openedByPad ? padReleased : keyReleased;
    if (letGo) {
        if (m_page == Page::Radio && m_hover >= 0 && frame.radio && list[size_t(m_hover)].station != frame.radio->current())
            frame.radio->tune(list[size_t(m_hover)].station);
        m_open = false;
    }
}

// ---- Drawing ---------------------------------------------------------------------

void VehicleMenu::drawIcon(const std::string& icon, glm::vec2 c, float r, Rgba col)
{
    const float w = std::max(1.5f, r * 0.13f);
    auto L = [&](float x0, float y0, float x1, float y1) { m_hud.line(c + glm::vec2(x0, y0) * r, c + glm::vec2(x1, y1) * r, w, col); };
    auto box = [&](float x0, float y0, float x1, float y1) {
        L(x0, y0, x1, y0);
        L(x1, y0, x1, y1);
        L(x1, y1, x0, y1);
        L(x0, y1, x0, y0);
    };
    if (icon == "engine") { // an engine block: the block, the head, the manifold stubs
        box(-0.75f, -0.35f, 0.55f, 0.55f);
        box(-0.55f, -0.65f, 0.35f, -0.35f);
        L(0.55f, 0.0f, 0.85f, 0.0f);
        L(0.85f, -0.25f, 0.85f, 0.25f);
        L(-0.75f, 0.1f, -0.95f, 0.1f);
    } else if (icon == "headlights" || icon == "highbeam" || icon == "landing") {
        // A lamp (the D shape) and its beams: dipped beams slope down, high beams go straight.
        m_hud.arc(c + glm::vec2(-0.3f, 0.0f) * r, 0.42f * r, 0.42f * r + w, kPi * 0.5f, kPi * 1.5f, col);
        L(-0.3f, -0.42f, -0.3f, 0.42f);
        const bool high = icon != "headlights";
        for (int k = -1; k <= 1; ++k)
            L(0.05f, float(k) * 0.32f, 0.85f, float(k) * 0.32f + (high ? 0.0f : 0.22f));
    } else if (icon == "hazards") { // the hazard button: a triangle in a triangle
        auto tri = [&](float s) {
            L(0.0f, -0.8f * s, 0.78f * s, 0.6f * s);
            L(0.78f * s, 0.6f * s, -0.78f * s, 0.6f * s);
            L(-0.78f * s, 0.6f * s, 0.0f, -0.8f * s);
        };
        tri(1.0f);
        tri(0.45f);
    } else if (icon == "siren" || icon == "beacon") { // a light bar's dome with rays
        m_hud.arc(c + glm::vec2(0.0f, 0.3f) * r, 0.42f * r, 0.42f * r + w, kPi, 2.0f * kPi, col);
        L(-0.6f, 0.3f, 0.6f, 0.3f);
        L(-0.7f, 0.55f, 0.7f, 0.55f);
        L(0.0f, -0.35f, 0.0f, -0.8f);
        L(-0.55f, -0.1f, -0.85f, -0.4f);
        L(0.55f, -0.1f, 0.85f, -0.4f);
    } else if (icon == "tone") { // sound waves
        for (int k = 0; k < 3; ++k)
            m_hud.arc(c + glm::vec2(-0.6f, 0.0f) * r, (0.35f + 0.3f * float(k)) * r, (0.35f + 0.3f * float(k)) * r + w, -0.7f, 0.7f, col);
        m_hud.disc(c + glm::vec2(-0.6f, 0.0f) * r, 0.16f * r, col);
    } else if (icon == "windows") { // a side window and an arrow down it
        L(-0.8f, 0.5f, 0.8f, 0.5f);
        L(0.8f, 0.5f, 0.8f, -0.2f);
        L(0.8f, -0.2f, 0.2f, -0.65f);
        L(0.2f, -0.65f, -0.8f, -0.65f);
        L(-0.8f, -0.65f, -0.8f, 0.5f);
        L(0.0f, -0.4f, 0.0f, 0.3f);
        L(-0.2f, 0.1f, 0.0f, 0.3f);
        L(0.2f, 0.1f, 0.0f, 0.3f);
    } else if (icon == "roof") { // a convertible's profile with the hood folding back
        L(-0.95f, 0.35f, 0.95f, 0.35f);
        L(-0.95f, 0.35f, -0.85f, 0.0f);
        L(0.95f, 0.35f, 0.85f, 0.05f);
        L(-0.85f, 0.0f, 0.85f, 0.05f);
        m_hud.arc(c + glm::vec2(0.1f, 0.0f) * r, 0.55f * r, 0.55f * r + w, kPi * 1.05f, kPi * 1.6f, col);
    } else if (icon == "trunk" || icon == "tailgate" || icon == "hood") {
        // A car from the side, with the lid at its end lifted.
        const float s = icon == "hood" ? -1.0f : 1.0f;
        L(-0.9f, 0.4f, 0.9f, 0.4f);
        L(-0.5f, 0.0f, 0.5f, 0.0f);
        L(-0.5f, 0.0f, -0.25f, -0.4f);
        L(-0.25f, -0.4f, 0.25f, -0.4f);
        L(0.25f, -0.4f, 0.5f, 0.0f);
        L(0.5f * s, 0.0f, 0.95f * s, -0.45f);
        L(-0.5f * s, 0.0f, -0.9f * s, 0.05f);
    } else if (icon == "dome") { // a dome light
        m_hud.arc(c + glm::vec2(0.0f, -0.2f) * r, 0.5f * r, 0.5f * r + w, 0.0f, kPi, col);
        L(-0.7f, -0.2f, 0.7f, -0.2f);
        L(0.0f, 0.45f, 0.0f, 0.8f);
        L(-0.5f, 0.4f, -0.75f, 0.65f);
        L(0.5f, 0.4f, 0.75f, 0.65f);
    } else if (icon == "lock") {
        box(-0.55f, -0.05f, 0.55f, 0.75f);
        m_hud.arc(c + glm::vec2(0.0f, -0.05f) * r, 0.33f * r, 0.33f * r + w, kPi, 2.0f * kPi, col);
        m_hud.disc(c + glm::vec2(0.0f, 0.33f) * r, 0.1f * r, col);
    } else if (icon == "cruise") { // a speedo dial with the needle
        m_hud.arc(c, 0.75f * r, 0.75f * r + w, kPi * 0.8f, kPi * 2.2f, col);
        L(0.0f, 0.0f, 0.45f, -0.45f);
        m_hud.disc(c, 0.12f * r, col);
    } else if (icon == "nitrous") { // a bottle
        box(-0.3f, -0.45f, 0.3f, 0.85f);
        L(-0.12f, -0.45f, -0.12f, -0.7f);
        L(0.12f, -0.45f, 0.12f, -0.7f);
        L(-0.3f, -0.85f, 0.3f, -0.85f);
    } else if (icon == "brake") { // (P)
        m_hud.ring(c, 0.75f * r, w, col);
        m_hud.text("P", c + glm::vec2(0.0f, 0.36f * r), r * 1.1f, col, TextAlign::Center);
    } else if (icon == "anchor") {
        L(0.0f, -0.6f, 0.0f, 0.75f);
        L(-0.35f, -0.35f, 0.35f, -0.35f);
        m_hud.ring(c + glm::vec2(0.0f, -0.75f) * r, 0.15f * r, w, col);
        m_hud.arc(c, 0.75f * r, 0.75f * r + w, kPi * 0.1f, kPi * 0.9f, col);
    } else if (icon == "nav" || icon == "strobe") { // red and green running lights
        m_hud.disc(c + glm::vec2(-0.45f, 0.0f) * r, 0.28f * r, icon == "nav" ? Rgba{0.95f, 0.15f, 0.12f, col.a} : col);
        m_hud.disc(c + glm::vec2(0.45f, 0.0f) * r, 0.28f * r, icon == "nav" ? Rgba{0.15f, 0.9f, 0.3f, col.a} : col);
    } else if (icon == "underglow") {
        L(-0.9f, -0.1f, 0.9f, -0.1f);
        for (int k = -2; k <= 2; ++k)
            L(float(k) * 0.35f, 0.15f, float(k) * 0.42f, 0.6f);
    } else if (icon == "trimup" || icon == "trimdown" || icon == "flapsdown" || icon == "flapsup") {
        const float s = (icon == "trimup" || icon == "flapsup") ? -1.0f : 1.0f;
        L(0.0f, -0.7f * s, 0.0f, 0.7f * s);
        L(-0.4f, 0.3f * s, 0.0f, 0.7f * s);
        L(0.4f, 0.3f * s, 0.0f, 0.7f * s);
    } else if (icon == "gear") { // a wheel on its leg
        L(0.0f, -0.8f, 0.0f, 0.1f);
        m_hud.ring(c + glm::vec2(0.0f, 0.45f) * r, 0.35f * r, w, col);
    } else if (icon == "camera") {
        box(-0.8f, -0.4f, 0.4f, 0.45f);
        L(0.4f, 0.0f, 0.85f, -0.35f);
        L(0.85f, -0.35f, 0.85f, 0.4f);
        L(0.85f, 0.4f, 0.4f, 0.05f);
    } else if (icon == "cinematic") { // a film frame
        box(-0.85f, -0.55f, 0.85f, 0.55f);
        for (int k = -2; k <= 2; ++k) {
            m_hud.rect(c + glm::vec2(float(k) * 0.33f - 0.06f, -0.48f) * r, glm::vec2(0.12f, 0.12f) * r, col);
            m_hud.rect(c + glm::vec2(float(k) * 0.33f - 0.06f, 0.36f) * r, glm::vec2(0.12f, 0.12f) * r, col);
        }
    } else if (icon == "autodrive" || icon == "autopilot") { // a steering wheel
        m_hud.ring(c, 0.75f * r, w, col);
        m_hud.disc(c, 0.18f * r, col);
        L(-0.72f, 0.0f, -0.18f, 0.0f);
        L(0.72f, 0.0f, 0.18f, 0.0f);
        L(0.0f, 0.18f, 0.0f, 0.72f);
    } else if (icon == "power") {
        m_hud.arc(c, 0.6f * r, 0.6f * r + w, -kPi * 0.3f, kPi * 1.3f, col);
        L(0.0f, -0.85f, 0.0f, -0.1f);
    } else if (!icon.empty()) {
        m_hud.ring(c, 0.7f * r, w, col);
        m_hud.text(std::string(1, char(std::toupper(icon[0]))), c + glm::vec2(0.0f, 0.36f * r), r * 1.05f, col, TextAlign::Center);
    }
}

void VehicleMenu::drawHud(redline::Renderer& renderer, glm::ivec2 size, const VehicleMenuFrame& frame)
{
    if (!m_ready || size.x <= 0)
        return;
    const float s = float(size.y) / 1080.0f;
    const glm::vec2 centre(float(size.x) * 0.5f, float(size.y) * 0.5f);
    if (!m_open) {
        if (m_noteTime > 0.0f && frame.inVehicle) {
            m_hud.append(renderer.overlay);
            m_hud.shadowedText(m_note, centre + glm::vec2(0.0f, 300.0f * s), 26.0f * s, kAmber.withAlpha(std::min(1.0f, m_noteTime)),
                               TextAlign::Center);
        }
        return;
    }
    m_hud.append(renderer.overlay);
    const std::vector<Item> list = items(m_page, frame);
    const int n = int(list.size());
    const float r0 = 110.0f * s, r1 = 300.0f * s;
    const glm::vec2 ringCentre = centre + glm::vec2(0.0f, m_slide * 60.0f * s);
    const float fade = 1.0f - std::min(std::abs(m_slide), 1.0f) * 0.6f;
    m_hud.disc(ringCentre, r1 + 16.0f * s, Rgba::black(0.35f * fade));

    // The ring of tiles.
    if (n > 0) {
        const float seg = 2.0f * kPi / float(n);
        for (int i = 0; i < n; ++i) {
            const Item& it = list[size_t(i)];
            const float mid = sliceAngle(i, n);
            const bool hover = i == m_hover;
            Rgba fill = hover ? kAccent.withAlpha(0.85f + 0.15f * m_pulse) : Rgba::black(0.55f);
            if (!it.enabled && !hover)
                fill = Rgba::black(0.42f);
            m_hud.arc(ringCentre, r0, r1, mid - seg * 0.5f + 0.01f, mid + seg * 0.5f - 0.01f, fill.withAlpha(fill.a * fade));
            if (it.on) // a lit strip on the outer edge: this one is on (open, armed, playing)
                m_hud.arc(ringCentre, r1 - 7.0f * s, r1, mid - seg * 0.5f + 0.02f, mid + seg * 0.5f - 0.02f, kLit.withAlpha(0.9f * fade));
            const glm::vec2 at = ringCentre + glm::vec2(std::cos(mid), std::sin(mid)) * ((r0 + r1) * 0.5f);
            const Rgba ink = it.enabled ? Rgba::white(fade) : Rgba::white(0.4f * fade);
            const bool many = n > 12;
            const float label = (many ? 17.0f : 20.0f) * s;
            if (it.station >= 0 || it.icon.empty()) {
                // Radio stations: the name in two lines where it doesn't fit, the dial under it.
                std::string a = it.label, b;
                const size_t sp = a.find(' ', a.size() / 2 > 3 ? a.size() / 2 - 3 : 0);
                if (sp != std::string::npos && m_hud.textWidth(a, label) > (r1 - r0) * 0.85f) {
                    b = a.substr(sp + 1);
                    a = a.substr(0, sp);
                }
                m_hud.text(a, at + glm::vec2(0.0f, b.empty() ? -2.0f * s : -10.0f * s), label, ink, TextAlign::Center);
                if (!b.empty())
                    m_hud.text(b, at + glm::vec2(0.0f, 10.0f * s), label, ink, TextAlign::Center);
                m_hud.text(it.state, at + glm::vec2(0.0f, b.empty() ? 18.0f * s : 30.0f * s), 16.0f * s, Rgba::white(0.7f * fade),
                           TextAlign::Center);
                continue;
            }
            drawIcon(it.icon, at + glm::vec2(0.0f, -16.0f * s), (many ? 14.0f : 17.0f) * s, it.on ? kLit.withAlpha(fade) : ink);
            std::string name = it.label;
            if (m_hud.textWidth(name, label) > (r1 - r0) * 0.92f) {
                const size_t sp = name.rfind(' ');
                if (sp != std::string::npos)
                    name = name.substr(0, sp);
            }
            m_hud.text(name, at + glm::vec2(0.0f, 16.0f * s), label, ink, TextAlign::Center);
            m_hud.text(it.state, at + glm::vec2(0.0f, 34.0f * s), 15.0f * s, Rgba::white(0.62f * fade), TextAlign::Center);
        }
    }

    // The middle: what's picked, its state and what the button does.
    m_hud.disc(ringCentre, r0 - 6.0f * s, Rgba::black(0.68f));
    if (m_hover >= 0 && m_hover < n) {
        const Item& it = list[size_t(m_hover)];
        std::string title = it.label;
        if (m_hud.textWidth(title, 24.0f * s) > r0 * 1.8f)
            title = title.substr(0, 16) + "...";
        m_hud.text(title, ringCentre + glm::vec2(0.0f, -22.0f * s), 24.0f * s, Rgba::white(), TextAlign::Center);
        std::string sub = it.state;
        if (m_page == Page::Radio && frame.radio && it.station >= 0) {
            sub = frame.radio->genre(it.station);
            std::string now = frame.radio->onAir(it.station);
            if (m_hud.textWidth(now, 15.0f * s) > r0 * 1.8f)
                now = now.substr(0, 22) + "...";
            m_hud.text(now, ringCentre + glm::vec2(0.0f, 42.0f * s), 15.0f * s, Rgba::white(0.6f), TextAlign::Center);
        }
        m_hud.text(sub, ringCentre + glm::vec2(0.0f, 2.0f * s), 17.0f * s, Rgba::white(0.75f), TextAlign::Center);
        if (!it.enabled)
            m_hud.text(it.reason, ringCentre + glm::vec2(0.0f, 26.0f * s), 16.0f * s, kAmber, TextAlign::Center);
        else if (m_page != Page::Radio) {
            const std::string button = m_openedByPad ? "A" : "CLICK";
            m_hud.text(button + "  " + it.action, ringCentre + glm::vec2(0.0f, 26.0f * s), 17.0f * s, kAccent, TextAlign::Center);
        }
    } else {
        m_hud.text(pageName(m_page, frame.cls), ringCentre + glm::vec2(0.0f, 9.0f * s), 28.0f * s, Rgba::white(), TextAlign::Center);
    }

    // The pages, stacked on the left of the wheel: the one open is lit, up and down arrows either side.
    const std::vector<Page> list2 = pages(frame);
    const float px = centre.x - r1 - 120.0f * s;
    const float rowH = 40.0f * s;
    const float top = centre.y - rowH * float(list2.size()) * 0.5f;
    auto chevron = [&](glm::vec2 at, bool up, Rgba col) {
        const float k = 9.0f * s, d = up ? -1.0f : 1.0f;
        m_hud.triangle(at + glm::vec2(-k, -d * k * 0.5f), at + glm::vec2(k, -d * k * 0.5f), at + glm::vec2(0.0f, d * k * 0.6f), col);
    };
    chevron({px, top - 16.0f * s}, true, Rgba::white(0.7f));
    for (size_t i = 0; i < list2.size(); ++i) {
        const bool here = list2[i] == m_page;
        const glm::vec2 at(px, top + rowH * (float(i) + 0.5f));
        if (here) {
            m_hud.rect(at + glm::vec2(-70.0f * s, -rowH * 0.45f), glm::vec2(140.0f * s, rowH * 0.9f), Rgba::black(0.6f));
            m_hud.rect(at + glm::vec2(-70.0f * s, -rowH * 0.45f), glm::vec2(5.0f * s, rowH * 0.9f), kAccent);
        }
        m_hud.text(pageName(list2[i], frame.cls), at + glm::vec2(0.0f, 10.0f * s), (here ? 28.0f : 22.0f) * s,
                   Rgba::white(here ? 1.0f : 0.55f), TextAlign::Center);
    }
    chevron({px, top + rowH * float(list2.size()) + 16.0f * s}, false, Rgba::white(0.7f));

    // Under the wheel: the vehicle, then how to work it.
    if (!frame.vehicleName.empty())
        m_hud.shadowedText(frame.vehicleName, centre + glm::vec2(0.0f, r1 + 40.0f * s), 26.0f * s, Rgba::white(0.92f), TextAlign::Center);
    const char* hint = m_openedByPad
                           ? (m_page == Page::Radio ? "Right stick up / down: page.  LB / RB: station.  Let go to tune in."
                                                    : "Right stick up / down: page.  LB / RB: pick.  A: do it.")
                           : (m_page == Page::Radio ? "Mouse wheel: page.  Point at a station, let go to tune in."
                                                    : "Mouse wheel: page.  Point (or Q / E), click to do it.");
    m_hud.shadowedText(hint, centre + glm::vec2(0.0f, r1 + 70.0f * s), 20.0f * s, Rgba::white(0.75f), TextAlign::Center);
    if (m_noteTime > 0.0f)
        m_hud.shadowedText(m_note, centre + glm::vec2(0.0f, -r1 - 36.0f * s), 26.0f * s, kAmber.withAlpha(std::min(1.0f, m_noteTime)),
                           TextAlign::Center);
}

} // namespace sandbox::ui
