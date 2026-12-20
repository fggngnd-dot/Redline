#pragma once
// The vehicle menu: one wheel in the middle of the screen, where the radio's
// station wheel opens, with pages stacked one above the other: Radio, then
// the vehicle's own switches (Vehicle, Boat or Aircraft), then Drive. Up and
// down move between pages; pointing picks a tile; the button works it.
//
//   Keyboard and mouse: hold U to open. Mouse wheel (or Page Up / Page
//   Down) changes page, point with the mouse or step with Q / E, left click
//   or Enter works the tile. On the Radio page letting go tunes in.
//   Gamepad: hold D-pad left. Flick the right stick up or down for the page,
//   point with it (or LB / RB), A works the tile.
//
// While it's open the world runs slowly (main.cpp: the wheels' 30% speed)
// and you keep driving: it never pauses. Each tile shows its state and what
// the button will do now ("ROLL UP"); a tile that can't work says why.

#include "vehicles/VehicleControls.h"

#include <glm/vec2.hpp>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <string>
#include <vector>

namespace redline {
class Window;
}

namespace sandbox::ui {

// What the Radio page shows and tunes (the radio stations, radio/GameRadio.h).
class RadioPageSource {
public:
    virtual ~RadioPageSource() = default;
    virtual int stations() const = 0;
    virtual std::string name(int station) const = 0;
    virtual std::string dial(int station) const = 0;    // "88.5 FM"
    virtual std::string genre(int station) const = 0;
    virtual std::string onAir(int station) const = 0;   // the song, the DJ or "Commercial break"
    virtual int current() const = 0;                    // -1: off
    virtual void tune(int station) = 0;                 // -1: off
};

// What one of the Drive page's own tiles (not a vehicle switch) does.
enum class DriveAction { None, CameraDistance, CinematicCamera, AutoDrive, AutoDriveStyle };

struct VehicleMenuFrame {
    bool inVehicle = false;
    vehicles::VehicleClass cls = vehicles::VehicleClass::Car;
    const vehicles::VehicleControls* controls = nullptr;
    vehicles::ControlStepInput now;
    std::string vehicleName;          // "Fraud Crown Vic" (shown under the wheel)
    RadioPageSource* radio = nullptr; // null: no radio fitted
    // The Drive page's camera and auto-drive tiles.
    int cameraDistance = 1;           // 0 near, 1 normal, 2 far
    bool cinematic = false;
    bool hasWaypoint = false;
    bool autoDriveAvailable = false;  // the AI driving core can take the wheel (VC3)
    bool autoDriving = false;
    bool autoDriveFast = false;
};

struct VehicleMenuOutput {
    std::vector<vehicles::Command> commands; // switches to work this frame
    DriveAction drive = DriveAction::None;
};

class VehicleMenu {
public:
    enum class Page { Radio, Vehicle, Drive };
    static constexpr float kHoldToOpen = 0.22f; // seconds (a tap of U is the radio's "next station")

    void loadHud();
    // Once a frame (real seconds). `allowed`: in a vehicle, playing, nothing else open.
    // `menuKeyDown`: the keyboard's menu key (U); the gamepad's D-pad left is read here.
    void readInput(redline::Window& window, const VehicleMenuFrame& frame, bool allowed, bool menuKeyDown, float dt,
                   VehicleMenuOutput& out);
    bool open() const { return m_open; }
    // The key or D-pad was let go before the menu opened (a tap): the caller's to use.
    bool tapped() const { return m_tapped; }
    bool padTapped() const { return m_padTapped; }
    Page page() const { return m_page; }
    void drawHud(redline::Renderer& renderer, glm::ivec2 size, const VehicleMenuFrame& frame);

    // Tests and screenshots: open it on a page with a tile picked.
    void forceOpen(Page page, int tile);
    void close() { m_open = false; }
    // A switch said no ("Stop first"): shown a moment over the wheel, or under the HUD when closed.
    void note(const std::string& text)
    {
        m_note = text;
        m_noteTime = 2.2f;
    }
    // The tiles on a page right now (for tests and the HUD).
    struct Item {
        std::string label, state, action, reason, icon;
        bool enabled = true, on = false;
        vehicles::Command command = vehicles::Command::Count;
        DriveAction drive = DriveAction::None;
        int station = -2; // Radio page: the station (-1 = off)
    };
    std::vector<Item> items(Page page, const VehicleMenuFrame& frame) const;
    std::vector<Page> pages(const VehicleMenuFrame& frame) const;
    int hover() const { return m_hover; }

private:
    void activate(const Item& item, const VehicleMenuFrame& frame, VehicleMenuOutput& out);
    void stepPage(int dir, const VehicleMenuFrame& frame);
    void drawIcon(const std::string& icon, glm::vec2 at, float size, redline::Rgba color);

    redline::OverlayCanvas m_hud;
    bool m_ready = false, m_open = false, m_tapped = false, m_padTapped = false;
    bool m_keyWasDown = false, m_padWasDown = false, m_openedByPad = false;
    float m_held = 0.0f, m_padHeld = 0.0f;
    Page m_page = Page::Vehicle;
    int m_hover = 0;
    glm::vec2 m_cursor{0.0f};
    bool m_stickFlicked = false;
    float m_pulse = 0.0f;       // a picked tile's glow
    std::string m_note;         // the last refusal ("Stop first"), shown a moment
    float m_noteTime = 0.0f;
    float m_slide = 0.0f;       // page change: the new ring slides in (-1..1 -> 0)
};

const char* pageName(VehicleMenu::Page page, vehicles::VehicleClass cls);

} // namespace sandbox::ui
