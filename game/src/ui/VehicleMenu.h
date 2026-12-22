#pragma once
// The vehicle menu: a row of five square tiles across the top of the screen,
// the picked one in the middle, with a list of pages down the left: the
// vehicle's own switches (Vehicle, Boat, Aircraft...), the Radio, then Drive.
// Under the row: the name, its state and what the button does right now
// ("ROLL DOWN"), greyed with the reason when it can't; a card in the corner
// says whose vehicle it is (registered, or taken: unlocked, no tracker).
//
//   Keyboard and mouse: hold U to open. Mouse wheel (or Page Up / Page
//   Down) changes page; Q / E (or slide the mouse sideways) moves along the
//   row; left click or Enter works the tile. On the Radio page letting go tunes in.
//   Gamepad: hold D-pad left. Right stick up / down: page. LB / RB: along
//   the row. A works the tile.
//
// A row longer than five wraps round; a shorter one shows empty places and
// stops at its ends. While it's open the world slows right down (main.cpp:
// to a tenth, easing in over a third of a second) and you keep driving: it
// never pauses. The tiles fade in, and a page change cross-fades.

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
    std::string vehicleName;          // "Garland Crown Vic" (shown under the wheel)
    RadioPageSource* radio = nullptr; // null: no radio fitted
    // The Drive page's camera and auto-drive tiles.
    int cameraDistance = 1;           // 0 near, 1 normal, 2 far
    bool cinematic = false;
    bool hasWaypoint = false;
    bool autoDriveAvailable = false;  // the AI driving core can take the wheel (VC3)
    bool autoDriving = false;
    bool autoDriveFast = false;
    // The card in the corner: the player's own (registered, what it would sell for) or taken.
    bool owned = false;
    std::string sellValue; // "$18,400" (empty: not shown)
};

struct VehicleMenuOutput {
    std::vector<vehicles::Command> commands; // switches to work this frame
    DriveAction drive = DriveAction::None;
};

class VehicleMenu {
public:
    enum class Page { Radio, Vehicle, Drive };
    static constexpr float kHoldToOpen = 0.22f; // seconds (a tap of U is the radio's "next station")
    static constexpr int kVisibleTiles = 5;     // the row across the top, the picked one in the middle
    static constexpr float kFadeIn = 0.25f;     // seconds for the tiles to come up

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
    static redline::Rgba iconColour(const Item& item);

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
    float m_slide = 0.0f;       // page change: the new row fades in (-1..1 -> 0)
    float m_openTime = 0.0f;    // seconds since it opened (the fade in)
};

const char* pageName(VehicleMenu::Page page, vehicles::VehicleClass cls);

} // namespace sandbox::ui
