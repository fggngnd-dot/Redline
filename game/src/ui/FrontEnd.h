#pragma once
// Redline's front end: the logo sting, the title screen over a live view of
// Shy Town, the main menu, the pause menu, every settings screen, the
// subtitles and sound captions, and the dev menu. It reads its own input
// (keyboard, mouse or gamepad) and keeps the game's input switched off
// while a menu is open.
//
// Each frame (see main.cpp):
//   frontEnd.update(dt);                  // before the game reads input
//   if (frontEnd.pausesGame()) ...         // don't step the simulation
//   if (frontEnd.showsTitle()) ...         // film the title backdrop instead of the player
//   frontEnd.draw(renderer, size, hudDrawn); // after the HUD

#include "ui/Captions.h"
#include "ui/DevMenu.h"
#include "ui/MenuAudio.h"
#include "ui/Settings.h"
#include "ui/TitleScene.h"
#include "ui/Widgets.h"

#include <redline/Audio.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <redline/Speech.h>
#include <redline/Window.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::ui {

// The game's side of saving, loading and starting the story (main.cpp fills
// these in; story/SaveGame.h does the work).
struct SaveSlotView {
    std::string title;  // "AUTOSAVE", "SLOT 1"
    std::string detail; // "Kowal Park  |  Story: Out (Act 1)  |  12-18 06:10  |  1 h 4 min", or "Empty"
    bool exists = false;
    bool readOnly = false; // the game's own (autosaves, quicksave): loads, but you can't save over it
    std::string picture;   // a JPEG of the moment it was saved ("" or missing: none)
};
// A gig job on Teo's phone (pause menu > JOBS).
struct JobView {
    std::string id;
    std::string title;  // "DOORDOSH  |  Hot food run"
    std::string detail; // the blurb, and how often it's been done
};
struct GameHooks {
    std::function<std::vector<SaveSlotView>()> slots; // every slot, autosave first
    std::function<bool(int slot)> save;
    std::function<bool(int slot)> load;
    std::function<bool(int slot)> deleteSave;         // the slot list's Delete (file and backup)
    std::function<void()> picturesTaken;              // the menu replaced the overlay's picture image (the phone redraws its own)
    std::function<std::string()> saveBlocked;         // why you can't save right now ("" = you can)
    std::function<void()> newStory;                   // from the opening mission
    std::function<int()> continueSlot;                // the newest save (-1: none)
    std::function<std::vector<JobView>()> jobs;       // gig jobs the phone offers now
    std::function<std::string()> jobsBlocked;         // why no job can start right now ("" = they can)
    std::function<bool(const std::string&)> startJob;
};

class FrontEnd {
public:
    enum class Screen { Intro, Title, MainMenu, Settings, Credits, Confirm, Playing, Pause, Saves };

    // showMenus = false: straight into the game (test runs, --skip-menu).
    FrontEnd(redline::Window& window, redline::audio::AudioDevice& audio, GameSettings& settings, const World& world,
             bool showMenus);
    ~FrontEnd();

    // Bakes the menu fonts into the overlay image and hands it to the
    // renderer. Call after the HUDs have loaded theirs (it shares their image).
    void loadFonts(redline::Renderer& renderer);
    void setWorld(const World& world);

    void update(float dt);
    void draw(redline::Renderer& renderer, glm::ivec2 size, bool hudDrawn);

    Screen screen() const { return m_screen; }
    bool playing() const { return m_screen == Screen::Playing; }
    bool inGame() const { return m_inGame; } // a game is running (the pause menu, not the title)
    bool usingPad() const { return m_in.usingPad; } // the gamepad was the last thing touched
    // The game's clock stands still (pause menu, settings from it).
    bool pausesGame() const;
    // 0..1: how blurred the world behind the in-game menus is (Renderer ScreenEffects::backdrop):
    // in over 0.25 s on pausing, out over 0.5 s on resuming.
    float backdrop() const { return m_backdrop; }
    // The pause menu's MAP: true once, the frame the player picked it (the game opens its map).
    bool takeOpenMap()
    {
        const bool v = m_openMap;
        m_openMap = false;
        return v;
    }
    // A full-screen game overlay (the map) is up: Esc and clicks are its own,
    // not the pause menu's.
    void setGameOverlay(bool open) { m_gameOverlay = open; }
    // The title backdrop is on screen: film it with titleScene() instead of the game camera.
    bool showsTitle() const { return !m_inGame || m_screen == Screen::Intro; }
    const TitleScene& titleScene() const { return *m_title; }
    TitleScene& titleScene() { return *m_title; }

    // Settings were changed: apply them (all at once; cheap ones every time).
    bool takeSettingsChanged();
    // The display settings (window mode, resolution) should be applied now.
    bool takeDisplayChanged();
    bool quitRequested() const { return m_quit; }

    // Saving, loading and the story (STORY MODE, CONTINUE, the pause menu's SAVE / LOAD GAME).
    void setGameHooks(GameHooks hooks);

    Captions& captions() { return m_captions; }
    DevMenu& dev() { return m_dev; }
    // Where the player is (for the pause screen), set by the game.
    void setLocation(const std::string& place) { m_location = place; }
    // The mission in progress, for the pause screen's top-right card (empty title: none).
    // `restart` (may be empty) backs its RESTART MISSION button.
    struct PauseMission {
        std::string heading, title, objective;
        std::function<void()> restart;
    };
    void setPauseMission(PauseMission m) { m_mission = std::move(m); }
    // A short message in the corner (e.g. "Settings saved").
    void toast(const std::string& text) { m_toast = text; m_toastTime = 2.5f; }
    // Screenshots and tests: show one screen and hold it (`menu`: intro, title, main, settings, pause, pausegame, credits, dev).
    void debugShow(const std::string& menu, int settingsTab, int row, float introTime);

    // UI scale for the current window size (1 at 1080p, times the UI scale setting).
    float scale(glm::ivec2 size) const;
    int textFont() const;

private:
    struct Entry {
        std::string label, tag;
        bool enabled = true;
        std::function<void()> action;
    };
    void go(Screen s);
    void fadeTo(std::function<void()> then);
    void openSettings(int tab);
    void buildSettingsTab();
    void closeSettings();
    void leaveSettings();
    void applyDisplay();
    void confirm(const std::string& question, const std::string& detail, std::function<void()> yes);
    void startGame();
    void quitToTitle();
    void say(const std::string& text, bool force = false);
    void sayEntry();
    void updateMenu(const MenuInput& in, std::vector<Entry>& entries, size_t& selected);
    void applyAudio();

    void drawBackdropShade(redline::OverlayCanvas& c, glm::vec2 size, float s) const;
    void drawIntro(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void drawLogoAndTitle(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void drawMenu(redline::OverlayCanvas& c, glm::vec2 size, float s, const std::vector<Entry>& entries, size_t selected,
                  glm::vec2 at, float itemPx);
    void drawSettings(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void drawPreview(redline::OverlayCanvas& c, glm::vec2 at, float width, float s);
    void drawCredits(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void drawConfirm(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void drawPause(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void drawSaves(redline::OverlayCanvas& c, glm::vec2 size, float s);
    void buildMainMenu();
    void openSaves(bool saving);
    void openJobs();
    // Mouse over a column of menu entries: moves the selection, clicks pick (true: something was picked).
    bool pointerMenu(std::vector<Entry>& entries, size_t& selected, float top, float itemPx, float s);
    void drawFooter(redline::OverlayCanvas& c, glm::vec2 size, float s, const std::vector<std::pair<std::string, std::string>>& hints);

    redline::Window& m_window;
    redline::audio::AudioDevice& m_audio;
    GameSettings& m_settings;
    std::unique_ptr<TitleScene> m_title;
    redline::OverlayCanvas m_canvas;
    bool m_fontsReady = false;
    bool m_gameOverlay = false;
    bool m_readableBaked = false;
    MenuAudio m_sound;
    redline::Speech m_speech;
    MenuInputReader m_reader;
    MenuInput m_in;
    Captions m_captions;
    DevMenu m_dev;

    Screen m_screen = Screen::Intro;
    Screen m_settingsReturn = Screen::MainMenu, m_confirmReturn = Screen::MainMenu;
    bool m_inGame = false;
    bool m_pauseOnFocusLoss = true;
    float m_time = 0.0f;       // seconds on this screen
    float m_clock = 0.0f;      // seconds since the start
    float m_fade = 0.0f;       // black over everything
    float m_fadeDir = 0.0f;
    std::function<void()> m_afterFade;
    bool m_stingPlayed = false;
    glm::vec2 m_logoPos{0.0f};
    float m_logoH = 0.0f;
    bool m_logoPlaced = false;

    std::vector<Entry> m_mainEntries, m_pauseEntries, m_confirmEntries, m_saveEntries;
    size_t m_mainSel = 1, m_pauseSel = 0, m_confirmSel = 1, m_saveSel = 0;
    size_t m_saveFirst = 0; // the save list's first row on screen (it scrolls)
    std::vector<std::function<void()>> m_saveDelete; // per save row: asks to delete it (empty: can't)
    std::vector<std::string> m_savePictures;         // per save row: its picture file
    std::string m_pictureShown;                      // the one in the overlay's picture image now
    bool m_hasPicture = false;
    void uploadSavePicture(redline::Renderer& renderer);
    // The pause sidebar's GAME row opens a second list in its place (save, load, quit).
    std::vector<Entry> m_pauseGameEntries;
    size_t m_pauseGameSel = 0;
    bool m_pauseGame = false;
    PauseMission m_mission;
    GameHooks m_hooks;
    bool m_saving = false;          // the saves screen: saving (or loading)
    Screen m_savesReturn = Screen::Pause;
    float m_backdrop = 0.0f;
    bool m_openMap = false;
    bool m_jobsList = false; // the saves screen is showing the phone's jobs
    float m_selAnim = 0.0f; // the highlight bar sliding to the selection
    std::string m_confirmQuestion, m_confirmDetail;

    // Settings.
    int m_tab = 0;
    ListView m_list;
    int m_capturing = -1;      // binding column waiting for a key
    float m_captureTime = 0.0f;
    std::vector<redline::DisplayMode> m_modes;
    int m_pendingMode = 0, m_pendingRes = 0;
    bool m_displayPending = false;
    float m_creditsScroll = 0.0f;

    bool m_settingsChanged = true, m_displayChanged = false;
    bool m_settingsDirty = false; // something changed since the settings screen opened
    bool m_quit = false;
    std::string m_location;
    std::string m_toast;
    float m_toastTime = 0.0f;
    std::string m_lastSpoken;
    float m_frozenTime = -1.0f; // debugShow("intro"): hold the intro at this moment
};

} // namespace sandbox::ui
