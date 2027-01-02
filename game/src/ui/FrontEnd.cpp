#include "ui/FrontEnd.h"
#include "ui/Controls.h"
#include "ui/Logo.h"
#include "ui/Theme.h"
#include "World.h"

#include <redline/Acoustics.h>
#include <redline/Image.h>
#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::ui {

using redline::Key;
using redline::Rgba;
using redline::TextAlign;
namespace in = redline::input;

namespace {

constexpr float kIntroLength = 4.6f;
constexpr float kStingAt = 0.35f; // the sting starts here; its hit lands kStingHit later

const char* kTabNames[] = {"DISPLAY", "GRAPHICS", "AUDIO", "CONTROLS", "GAMEPAD", "GAMEPLAY", "ACCESSIBILITY"};
constexpr int kTabCount = 7;

float ease(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return 1.0f - std::pow(1.0f - x, 3.0f);
}

std::string fixed(float v, const char* fmt)
{
    char b[32];
    std::snprintf(b, sizeof b, fmt, double(v));
    return b;
}

} // namespace

FrontEnd::FrontEnd(redline::Window& window, redline::audio::AudioDevice& audio, GameSettings& settings, const World& world,
                   bool showMenus)
    : m_window(window), m_audio(audio), m_settings(settings), m_title(std::make_unique<TitleScene>(world)), m_sound(audio)
{
    m_mainEntries = {
        {"STORY MODE", "COMING SOON", false, {}},
        {"FREE ROAM", "", true, [this] { startGame(); }},
        {"ONLINE", "COMING SOON", false, {}},
        {"SETTINGS", "", true, [this] { openSettings(0); }},
        {"CREDITS", "", true, [this] { go(Screen::Credits); }},
        {"QUIT GAME", "", true, [this] { confirm("QUIT REDLINE?", "See you back in Shy Town.", [this] { m_quit = true; }); }},
    };
    // The pause sidebar: the main rows, and GAME's own list (save, load, quit).
    m_pauseEntries = {
        {"RESUME", "", true, [this] { go(Screen::Playing); }},
        {"MAP", "", true, [this] { m_openMap = true; go(Screen::Playing); }},
        {"GAME", "", true, [this] {
             m_pauseGame = true;
             m_pauseGameSel = 0;
             m_selAnim = 0.0f;
             say("Game. " + m_pauseGameEntries[0].label);
         }},
        {"JOBS", "PHONE", true, [this] { openJobs(); }},
        {"HELP", "", true, [this] { openSettings(3); }},
        {"SETTINGS", "", true, [this] { openSettings(0); }},
        {"ACCESSIBILITY", "", true, [this] { openSettings(6); }},
    };
    m_pauseGameEntries = {
        {"SAVE GAME", "", true, [this] { openSaves(true); }},
        {"LOAD GAME", "", true, [this] { openSaves(false); }},
        {"QUIT TO TITLE", "", true, [this] { confirm("QUIT TO THE TITLE SCREEN?", "The world keeps its state until you quit the game.", [this] { quitToTitle(); }); }},
        {"QUIT TO DESKTOP", "", true, [this] { confirm("QUIT REDLINE?", "See you back in Shy Town.", [this] { m_quit = true; }); }},
    };
    m_pauseOnFocusLoss = showMenus;
    if (!showMenus) {
        m_inGame = true;
        m_screen = Screen::Playing;
    } else {
        m_window.setInputSuspended(true);
    }
    m_modes = m_window.displayModes();
    applyAudio();
}

FrontEnd::~FrontEnd() = default;

void FrontEnd::setGameHooks(GameHooks hooks)
{
    m_hooks = std::move(hooks);
    buildMainMenu();
}

void FrontEnd::buildMainMenu()
{
    const std::string selected = m_mainSel < m_mainEntries.size() ? m_mainEntries[m_mainSel].label : "FREE ROAM";
    m_mainEntries.clear();
    const int cont = m_hooks.continueSlot ? m_hooks.continueSlot() : -1;
    if (cont >= 0 && m_hooks.load)
        m_mainEntries.push_back({"CONTINUE", "", true, [this, cont] {
                                     m_sound.play(UiSound::Confirm);
                                     fadeTo([this, cont] {
                                         m_inGame = true;
                                         if (!m_hooks.load(cont))
                                             toast("COULDN'T LOAD THAT SAVE");
                                         go(Screen::Playing);
                                     });
                                 }});
    if (m_hooks.newStory)
        m_mainEntries.push_back({"STORY MODE", "NEW STORY", true, [this] {
                                     auto begin = [this] {
                                         m_sound.play(UiSound::Confirm);
                                         fadeTo([this] {
                                             m_inGame = true;
                                             m_hooks.newStory();
                                             go(Screen::Playing);
                                         });
                                     };
                                     if (m_hooks.continueSlot && m_hooks.continueSlot() >= 0)
                                         confirm("START A NEW STORY?", "Your saves stay; the autosave is replaced as you play.", begin);
                                     else
                                         begin();
                                 }});
    else
        m_mainEntries.push_back({"STORY MODE", "COMING SOON", false, {}});
    m_mainEntries.push_back({"FREE ROAM", "", true, [this] { startGame(); }});
    if (m_hooks.load)
        m_mainEntries.push_back({"LOAD GAME", "", true, [this] { openSaves(false); }});
    m_mainEntries.push_back({"ONLINE", "COMING SOON", false, {}});
    m_mainEntries.push_back({"SETTINGS", "", true, [this] { openSettings(0); }});
    m_mainEntries.push_back({"CREDITS", "", true, [this] { go(Screen::Credits); }});
    m_mainEntries.push_back({"QUIT GAME", "", true, [this] { confirm("QUIT REDLINE?", "See you back in Shy Town.", [this] { m_quit = true; }); }});
    m_mainSel = 0;
    for (size_t i = 0; i < m_mainEntries.size(); ++i)
        if (m_mainEntries[i].label == selected)
            m_mainSel = i;
    if (!m_mainEntries[m_mainSel].enabled)
        m_mainSel = cont >= 0 ? 0 : 1;
}

void FrontEnd::openSaves(bool saving)
{
    if (saving && m_hooks.saveBlocked) {
        const std::string why = m_hooks.saveBlocked();
        if (!why.empty()) {
            m_sound.play(UiSound::Error);
            toast(why);
            say(why, true);
            return;
        }
    }
    if (!m_hooks.slots || (saving && !m_hooks.save) || (!saving && !m_hooks.load)) {
        m_sound.play(UiSound::Error);
        return;
    }
    m_saving = saving;
    m_jobsList = false;
    m_savesReturn = m_screen == Screen::Confirm ? m_confirmReturn : m_screen;
    m_saveEntries.clear();
    m_saveDelete.clear();
    m_savePictures.clear();
    m_pictureShown.clear(); // (the phone may have used the picture image since; a save may have a new one)
    m_hasPicture = false;
    const std::vector<SaveSlotView> slots = m_hooks.slots();
    for (size_t i = 0; i < slots.size(); ++i) {
        const SaveSlotView& v = slots[i];
        const int slot = int(i);
        if (saving && v.readOnly)
            continue; // the autosaves and the quicksave are the game's own
        Entry e{v.title, v.exists ? v.detail : "EMPTY", saving || v.exists, {}};
        if (saving) {
            e.action = [this, slot, exists = v.exists, title = v.title] {
                auto write = [this, slot] {
                    if (m_hooks.save(slot)) {
                        toast("GAME SAVED");
                        say("Game saved.", true);
                    } else {
                        toast("COULDN'T SAVE");
                    }
                    go(Screen::Pause);
                };
                if (exists)
                    confirm("OVERWRITE " + title + "?", "The save that's there now is replaced.", write);
                else
                    write();
            };
        } else {
            e.action = [this, slot] {
                confirm("LOAD THIS SAVE?", m_inGame ? "Anything since you last saved is lost." : "Back to Shy Town.", [this, slot] {
                    fadeTo([this, slot] {
                        m_inGame = true;
                        if (!m_hooks.load(slot))
                            toast("COULDN'T LOAD THAT SAVE");
                        go(Screen::Playing);
                    });
                });
            };
        }
        m_saveEntries.push_back(std::move(e));
        std::function<void()> del;
        if (v.exists && m_hooks.deleteSave)
            del = [this, slot, title = v.title] {
                const size_t row = m_saveSel;
                confirm("DELETE " + title + "?", "It's gone for good, backup and all.", [this, slot, row] {
                    const Screen back = m_savesReturn;
                    const bool ok = m_hooks.deleteSave(slot);
                    toast(ok ? "SAVE DELETED" : "COULDN'T DELETE THAT SAVE");
                    say(ok ? "Save deleted." : "Couldn't delete that save.", true);
                    openSaves(m_saving);
                    m_savesReturn = back;
                    if (row < m_saveEntries.size() && m_saveEntries[row].enabled)
                        m_saveSel = row;
                });
            };
        m_saveDelete.push_back(std::move(del));
        m_savePictures.push_back(v.exists ? v.picture : std::string());
    }
    m_saveSel = 0;
    for (size_t i = 0; i < m_saveEntries.size(); ++i)
        if (m_saveEntries[i].enabled) {
            m_saveSel = i;
            break;
        }
    go(Screen::Saves);
    say(std::string(saving ? "Save game. " : "Load game. ") + m_saveEntries[m_saveSel].label + ", " + m_saveEntries[m_saveSel].tag, true);
}

void FrontEnd::openJobs()
{
    if (!m_hooks.jobs || !m_hooks.startJob) {
        m_sound.play(UiSound::Error);
        return;
    }
    if (m_hooks.jobsBlocked) {
        const std::string why = m_hooks.jobsBlocked();
        if (!why.empty()) {
            m_sound.play(UiSound::Error);
            toast(why);
            say(why, true);
            return;
        }
    }
    m_jobsList = true;
    m_savesReturn = Screen::Pause;
    m_saveEntries.clear();
    for (const JobView& j : m_hooks.jobs())
        m_saveEntries.push_back({j.title, j.detail, true, [this, id = j.id] {
                                     m_hooks.startJob(id);
                                     go(Screen::Playing);
                                 }});
    if (m_saveEntries.empty())
        m_saveEntries.push_back({"NO JOBS RIGHT NOW", "", false, {}});
    m_saveSel = 0;
    go(Screen::Saves);
    say("Jobs. " + m_saveEntries[0].label, true);
}

bool FrontEnd::pointerMenu(std::vector<Entry>& entries, size_t& selected, float top, float itemPx, float s)
{
    const float rowH = itemPx * 1.38f;
    for (size_t i = 0; i < entries.size(); ++i) {
        const float y = top + float(i) * rowH;
        if (m_in.pointer.x > 100.0f * s && m_in.pointer.x < 1500.0f * s && m_in.pointer.y > y - itemPx && m_in.pointer.y < y + rowH - itemPx) {
            if (m_in.pointerMoved && selected != i) {
                selected = i;
                m_selAnim = 0.0f;
                m_sound.play(UiSound::Move);
                say(entries[i].label);
            }
            if (m_in.click && m_fadeDir == 0.0f) {
                selected = i;
                if (entries[i].enabled && entries[i].action) {
                    m_sound.play(UiSound::Confirm);
                    entries[i].action();
                    return true;
                }
                m_sound.play(UiSound::Error);
            }
        }
    }
    return false;
}

void FrontEnd::setWorld(const World& world) { m_title = std::make_unique<TitleScene>(world); }

void FrontEnd::loadFonts(redline::Renderer& renderer)
{
    // The HUD's font first, in exactly the same place (the HUDs share this image).
    if (!m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"))) {
        redline::log::warn("Menu fonts missing (configure again to download them): menus will have no text");
        return;
    }
    const int body = m_canvas.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
    const int readable = m_canvas.addFont(redline::assetPath("fonts/atkinsonhyperlegible/AtkinsonHyperlegible-Regular.ttf"), {24.0f, 44.0f});
    if (body != theme::kTextFont)
        redline::log::warn("Menu text font missing: using the title font for everything");
    m_readableBaked = readable == theme::kReadableFont;
    // The death screen's brush lettering (hud/DeathScreen.h), capitals only.
    if (m_readableBaked && m_canvas.addFont(redline::assetPath("fonts/permanentmarker/PermanentMarker-Regular.ttf"),
                                            {theme::kBrushSize}, theme::kBrushLetters) != theme::kBrushFont)
        redline::log::warn("Brush font missing (configure again to download it): the death screen falls back to the title font");
    m_fontsReady = true;
    renderer.setOverlayImage(m_canvas.imageWidth(), m_canvas.imageHeight(), m_canvas.image());
}

int FrontEnd::textFont() const
{
    if (m_settings.readableFont && m_readableBaked)
        return theme::kReadableFont;
    return theme::kTextFont;
}

float FrontEnd::scale(glm::ivec2 size) const { return float(std::max(size.y, 240)) / 1080.0f * m_settings.uiScale; }

bool FrontEnd::pausesGame() const
{
    if (!m_inGame)
        return false; // the title backdrop: traffic keeps moving
    return m_screen != Screen::Playing;
}

bool FrontEnd::takeSettingsChanged()
{
    const bool c = m_settingsChanged;
    m_settingsChanged = false;
    return c;
}

bool FrontEnd::takeDisplayChanged()
{
    const bool c = m_displayChanged;
    m_displayChanged = false;
    return c;
}

void FrontEnd::say(const std::string& text, bool force)
{
    if (!m_settings.narration || text.empty() || (!force && text == m_lastSpoken))
        return;
    m_lastSpoken = text;
    m_speech.setRate(m_settings.narrationRate * 2);
    m_speech.setVolume(std::clamp(m_settings.masterVolume * m_settings.interfaceVolume * 1.4f, 0.0f, 1.0f));
    m_speech.say(text);
}

void FrontEnd::go(Screen s)
{
    const Screen old = m_screen;
    m_screen = s;
    m_time = 0.0f;
    m_selAnim = 0.0f;
    if (s == Screen::Playing) {
        m_window.setInputSuspended(m_dev.isOpen());
        if (!m_dev.isOpen())
            m_window.setCursorCaptured(true);
        m_window.swallowPresses();
        m_speech.stop();
    } else {
        m_window.setInputSuspended(true);
        if (m_window.isCursorCaptured())
            m_window.setCursorCaptured(false);
    }
    if (s == Screen::Pause && old == Screen::Playing) {
        m_pauseSel = 0;
        m_pauseGame = false;
    }
    if (s == Screen::MainMenu && old != Screen::MainMenu && m_hooks.slots)
        buildMainMenu(); // a save may have appeared (CONTINUE)
    switch (s) {
    case Screen::Title: say("Redline. Press any key.", true); break;
    case Screen::MainMenu: say("Main menu. " + m_mainEntries[m_mainSel].label, true); break;
    case Screen::Pause: say("Paused. " + m_pauseEntries[m_pauseSel].label, true); break;
    case Screen::Credits: say("Credits. Press escape to go back.", true); break;
    default: break;
    }
}

void FrontEnd::fadeTo(std::function<void()> then)
{
    m_afterFade = std::move(then);
    m_fadeDir = 1.0f;
}

void FrontEnd::startGame()
{
    m_sound.play(UiSound::Confirm);
    fadeTo([this] {
        m_inGame = true;
        go(Screen::Playing);
    });
}

void FrontEnd::quitToTitle()
{
    fadeTo([this] {
        m_inGame = false;
        m_title->restart();
        m_captions.clear();
        m_dev.setOpen(false);
        go(Screen::MainMenu);
    });
}

void FrontEnd::confirm(const std::string& question, const std::string& detail, std::function<void()> yes)
{
    m_confirmQuestion = question;
    m_confirmDetail = detail;
    m_confirmReturn = m_screen;
    m_confirmEntries = {{"YES", "", true, std::move(yes)}, {"NO", "", true, [this] { go(m_confirmReturn); }}};
    m_confirmSel = 1;
    go(Screen::Confirm);
    say(question + " " + detail + " No.", true);
}

void FrontEnd::applyAudio()
{
    using redline::audio::Bus;
    m_audio.masterVolume = m_settings.masterVolume;
    const bool ducked = m_inGame && m_screen != Screen::Playing;
    m_audio.busVolume[int(Bus::Effects)] = m_settings.effectsVolume * (ducked ? 0.25f : 1.0f);
    m_audio.busVolume[int(Bus::Music)] = m_settings.musicVolume;
    m_audio.busVolume[int(Bus::Dialogue)] = m_settings.dialogueVolume;
    m_audio.busVolume[int(Bus::Radio)] = m_settings.radioVolume * (ducked ? 0.4f : 1.0f);
    m_audio.busVolume[int(Bus::Interface)] = m_settings.interfaceVolume;
    m_audio.busVolume[int(Bus::Stations)] = m_settings.stationsVolume * (ducked ? 0.3f : 1.0f);
    m_audio.mono = m_settings.monoAudio;
    redline::audio::setHeadphones(m_settings.headphones3D && !m_settings.monoAudio);
    m_audio.reverbVolume = m_settings.reverbAmount;
}

void FrontEnd::updateMenu(const MenuInput& in, std::vector<Entry>& entries, size_t& selected)
{
    const size_t before = selected;
    if (in.up)
        selected = (selected + entries.size() - 1) % entries.size();
    if (in.down)
        selected = (selected + 1) % entries.size();
    if (selected != before) {
        m_sound.play(UiSound::Move);
        m_selAnim = 0.0f;
        say(entries[selected].label + (entries[selected].enabled ? "" : ", " + entries[selected].tag));
    }
    if (in.confirm && selected < entries.size()) {
        Entry& e = entries[selected];
        if (e.enabled && e.action) {
            if (e.label != "FREE ROAM")
                m_sound.play(UiSound::Confirm);
            e.action();
        } else {
            m_sound.play(UiSound::Error);
        }
    }
}

// --- Settings ------------------------------------------------------------------

void FrontEnd::openSettings(int tab)
{
    m_settingsReturn = m_screen;
    m_tab = tab;
    m_capturing = -1;
    m_modes = m_window.displayModes();
    m_pendingMode = m_settings.windowMode;
    m_pendingRes = int(m_modes.size()) - 1;
    for (size_t i = 0; i < m_modes.size(); ++i)
        if (m_modes[i].width == m_settings.width && m_modes[i].height == m_settings.height)
            m_pendingRes = int(i);
    m_displayPending = false;
    m_settingsDirty = false;
    buildSettingsTab();
    go(Screen::Settings);
    say(std::string("Settings. ") + kTabNames[m_tab] + ". " + (m_list.current() ? m_list.current()->label : ""), true);
}

void FrontEnd::closeSettings()
{
    m_capturing = -1;
    if (m_displayPending) {
        // A window mode or resolution was picked but never applied: ask, rather than
        // leave the menu saying "saved" with the old size still on screen (Sunday playtest).
        m_confirmQuestion = "APPLY DISPLAY CHANGES?";
        m_confirmDetail = "The window mode or resolution you picked hasn't been applied yet.";
        m_confirmReturn = Screen::Settings;
        m_confirmEntries = {{"APPLY", "", true, [this] { applyDisplay(); leaveSettings(); }},
                            {"DISCARD", "", true, [this] { m_displayPending = false; leaveSettings(); }}};
        m_confirmSel = 0;
        go(Screen::Confirm);
        say(m_confirmQuestion + " " + m_confirmDetail + " Apply.", true);
        return;
    }
    leaveSettings();
}

void FrontEnd::leaveSettings()
{
    m_capturing = -1;
    if (m_settingsDirty) {
        saveSettings(m_settings);
        toast("SETTINGS SAVED");
    }
    m_settingsDirty = false;
    m_displayPending = false;
    go(m_settingsReturn);
}

void FrontEnd::applyDisplay()
{
    m_settings.windowMode = m_pendingMode;
    if (m_pendingRes >= 0 && size_t(m_pendingRes) < m_modes.size()) {
        m_settings.width = m_modes[size_t(m_pendingRes)].width;
        m_settings.height = m_modes[size_t(m_pendingRes)].height;
    }
    m_displayChanged = true;
    m_displayPending = false;
    m_settingsDirty = true;
    toast("DISPLAY CHANGED");
}

void FrontEnd::buildSettingsTab()
{
    GameSettings& s = m_settings;
    std::vector<MenuItem> items;
    auto custom = [&s](MenuItem m) {
        // Changing any one graphics option makes the preset "Custom".
        auto set = m.setBool;
        auto setI = m.setInt;
        if (set)
            m.setBool = [set, &s](bool v) { set(v); s.preset = 4; };
        if (setI)
            m.setInt = [setI, &s](int v) { setI(v); s.preset = 4; };
        return m;
    };
    auto withReset = [](MenuItem m, auto value) {
        if (m.setFloat)
            m.reset = [set = m.setFloat, value] { set(float(value)); };
        else if (m.setBool)
            m.reset = [set = m.setBool, value] { set(bool(value)); };
        else if (m.setInt)
            m.reset = [set = m.setInt, value] { set(int(value)); };
        return m;
    };
    const GameSettings def;
    switch (m_tab) {
    case 0: { // Display
        std::vector<std::string> res;
        for (const redline::DisplayMode& m : m_modes)
            res.push_back(std::to_string(m.width) + " x " + std::to_string(m.height) +
                          (m.refreshRate > 0 ? "  (" + std::to_string(m.refreshRate) + " Hz)" : ""));
        items.push_back(header("SCREEN"));
        {
            MenuItem m = choice("Window mode", "Borderless fills the screen and lets you switch windows instantly. Full screen uses the resolution below. Press Apply to use it.",
                                &m_pendingMode, {"Windowed", "Borderless", "Full screen"});
            m.setInt = [this](int v) { m_pendingMode = v; m_displayPending = true; };
            items.push_back(m);
        }
        {
            MenuItem m = choice("Resolution", "Full screen resolution (windowed: the window's size). Press Apply to use it.", &m_pendingRes, res);
            m.setInt = [this](int v) { m_pendingRes = v; m_displayPending = true; };
            items.push_back(m);
        }
        {
            MenuItem m = button("Apply display changes", "Switches to the window mode and resolution above.", [this] { applyDisplay(); });
            m.enabled = [this] { return m_displayPending; };
            items.push_back(m);
        }
        items.push_back(withReset(toggle("V-sync", "Waits for the monitor between frames: no tearing. Turn it off to see the real frame rate.", &s.vsync), def.vsync));
        items.push_back(withReset(choice("Frame rate limit", "Caps how fast frames are drawn (saves power and heat).", &s.frameCap, {}), 0));
        {
            static const int caps[] = {0, 30, 60, 90, 120, 144, 165, 240};
            MenuItem& m = items.back();
            m.choices = {"Off", "30", "60", "90", "120", "144", "165", "240"};
            m.getInt = [&s] {
                for (int i = 0; i < 8; ++i)
                    if (caps[i] == s.frameCap)
                        return i;
                return 0;
            };
            m.setInt = [&s](int i) { s.frameCap = caps[std::clamp(i, 0, 7)]; };
            m.reset = [&s] { s.frameCap = 0; };
        }
        items.push_back(header("PICTURE"));
        items.push_back(withReset(slider("Field of view", "How wide the camera sees on foot (vertical degrees). Wider can help with motion sickness.", &s.fov, 50.0f, 90.0f, 1.0f,
                                         [](float v) { return std::to_string(int(v)); }), def.fov));
        items.push_back(withReset(slider("Brightness", "How bright the picture is overall.", &s.brightness, 0.5f, 1.5f, 0.05f, percent), def.brightness));
        items.push_back(withReset(slider("Gamma", "Above 1 lifts dark areas, below 1 deepens them.", &s.gamma, 0.6f, 1.6f, 0.05f,
                                         [](float v) { return fixed(v, "%.2f"); }), def.gamma));
        break;
    }
    case 1: { // Graphics
        {
            MenuItem m = choice("Quality preset", "Sets every option below at once.", &s.preset, {"Low", "Medium", "High", "Ultra", "Custom"});
            m.setInt = [&s](int v) {
                if (v < 4)
                    s.applyPreset(v);
                else
                    s.preset = 4;
            };
            items.push_back(m);
        }
        items.push_back(header("DETAIL"));
        items.push_back(custom(choice("Texture quality", "Size of surface textures (Low 512, Medium 1024, High 2048 pixels). Changing it rebuilds them: a few seconds.", &s.textureQuality, {"Low", "Medium", "High"})));
        items.push_back(custom(choice("World detail", "How far buildings keep every window frame and ledge modelled: Low 100 m, Medium 130 m, High 160 m, Ultra 220 m. Further out the windows are painted on (much faster).", &s.worldDetail, {"Low", "Medium", "High", "Ultra"})));
        items.push_back(custom(choice("Clouds", "The 3D clouds you can fly through. Low is quickest (coarser edges, a little grain), Medium is the usual look, High is smoothest with extra wisps; on an 8 GB card Medium is the safe choice.", &s.clouds, {"Low", "Medium", "High"})));
        items.push_back(custom(choice("Shadows", "How far sun shadows reach: Low 300 m, Medium 600 m, High 900 m, Ultra 1.4 km.", &s.shadows, {"Off", "Low", "Medium", "High", "Ultra"})));
        items.push_back(custom(toggle("Ambient occlusion", "Soft shade in corners, under cars and where walls meet the ground.", &s.ambientOcclusion)));
        {
            MenuItem m = custom(toggle("Ray-traced shading (experimental)", "Ambient occlusion from real rays against the world nearby: correct shade under cars and in doorways, even for things off screen. Direct3D 12 with a ray tracing card (RTX, RX 6000 or newer) only; costs frame rate.", &s.rayTracing));
            m.enabled = [] { return gpuInfo().rayTracing; }; // greyed out on cards that can't run it (GTX 1060 and the like)
            items.push_back(m);
        }
        {
            MenuItem v = custom(toggle("Variable rate shading", "Shades plain, even-toned surfaces (a flat wall, the road, the sky in glass) and fast-moving parts of the picture once per 2 pixels instead of every pixel, where you can't see the difference: a few frames a second more. People, leaves and fences are always shaded in full. GeForce RTX 20 or newer, Radeon RX 6000 or newer, or Arc, with Direct3D 12; other cards draw as before.", &s.variableRateShading));
            v.enabled = [] { return gpuInfo().rayTracing; }; // (the same cards: DXR 1.1 ones all have VRS Tier 2; greyed on a GTX 1060)
            items.push_back(v);
        }
        items.push_back(custom(toggle("Reflections", "Screen-space reflections in glass, paint and puddles (Direct 3D 12).", &s.reflections)));
        items.push_back(custom(choice("Local exposure", "Like your eye: each part of the picture gets its own exposure, so a bright sky, lit signs and a dark alley stay readable together. Off, Subtle, Normal, Strong.", &s.localExposure, {"Off", "Subtle", "Normal", "Strong"})));
        items.push_back(withReset(slider("Reflection strength", "How strongly windows, water, car paint and wet streets mirror the world and catch lights. 100% is true to life; lower is softer.", &s.reflectionStrength, 0.25f, 1.5f, 0.05f, percent), def.reflectionStrength));
        items.push_back(custom(toggle("Bloom", "Glow around bright lights.", &s.bloom)));
        {
            MenuItem m = custom(choice("NVIDIA DLSS", "NVIDIA's AI upscaler, on GeForce RTX cards with Direct3D 12: draws fewer pixels and rebuilds a sharper, steadier full-size picture than temporal AA. DLAA keeps the full size for the sharpest picture, but draws about 2.25 times the pixels of Quality, so expect it to take roughly 60-70% more GPU time (an estimate: up Sentinel Tower about 14 ms a frame on Quality would become about 23 ms). Quality 67%, Balanced 58%, Performance 50%, Ultra Performance 33%. Replaces temporal AA and the resolution scale while on; other cards use those instead.", &s.dlss, {"Off", "DLAA", "Quality", "Balanced", "Performance", "Ultra Performance"}));
            m.enabled = [] { return gpuInfo().dlss; }; // greyed out on cards that can't run it (GTX 1060 and the like)
            items.push_back(m);
        }
        {
            MenuItem m = custom(choice("DLSS Frame Generation", "NVIDIA's AI frame generation, on GeForce RTX 40 and 50 cards with Direct3D 12: shows 1 to 3 made-up frames between each pair the game draws, for much smoother motion. 3x and 4x need an RTX 50. Adds a little input lag (Reflex is switched on to win most of it back), so it works best from about 60 fps up. Paused in menus.", &s.frameGeneration, {"Off", "2x", "3x", "4x"}));
            m.enabled = [] { return gpuInfo().frameGen; }; // greyed out on cards that can't run it (GTX 1060 and the like)
            items.push_back(m);
        }
        items.push_back(custom(choice("NVIDIA Reflex", "Keeps the processor from running ahead of the graphics card, so what you press shows on screen sooner. Boost also keeps the card's clocks up when it isn't busy. Always on while Frame Generation runs.", &s.reflex, {"Off", "On", "On + Boost"})));
        items.push_back(custom(choice("Resolution scale", "Draw the 3D world at fewer pixels and rebuild the full picture with temporal AA and sharpening: Native, Quality 77%, Balanced 67%, Performance 50%. Big frame-rate gains at 1440p and 4K. Not used while DLSS runs.", &s.renderScale, {"Native", "Quality", "Balanced", "Performance"})));
        items.push_back(custom(toggle("Volumetric light", "Sun shafts through the haze between buildings and trees, and halos round street lamps, headlights and signs.", &s.volumetricLight)));
        items.push_back(custom(toggle("Temporal anti-aliasing", "Smooths edges, shimmering windows, wires and grass by blending frames (TAA). Replaces FXAA while on.", &s.temporalAA)));
        items.push_back(custom(toggle("Anti-aliasing", "Smooths jagged edges (FXAA), when temporal anti-aliasing is off.", &s.antiAliasing)));
        items.push_back(header("CAMERA"));
        items.push_back(withReset(slider("Film grain", "A fine film-like grain over the picture.", &s.filmGrain, 0.0f, 1.0f, 0.05f, percent), 0.0f));
        items.push_back(withReset(slider("Film highlights", "Bright coloured lights (neon, sodium lamps, tail lights, a sunset) fade toward white like film instead of clipping to flat colour. 0 = the old curve.", &s.filmHighlights, 0.0f, 1.0f, 0.05f, percent), def.filmHighlights));
        items.push_back(withReset(slider("Motion blur", "Off by default. Moving things and quick turns smear like a film camera's shutter.", &s.motionBlur, 0.0f, 1.0f, 0.05f, percent), def.motionBlur));
        items.push_back(custom(toggle("Depth of field", "Aiming focuses on what's under the crosshair, and cutscene close-ups on faces, softening the background.", &s.depthOfField)));
        items.push_back(custom(toggle("Lens effects", "Lens dirt lit by bright lights, slight colour fringing at the edges, faint ghosts of bright lights.", &s.lensEffects)));
        break;
    }
    case 2: { // Audio
        items.push_back(header("VOLUME"));
        items.push_back(withReset(slider("Master volume", "Everything.", &s.masterVolume, 0.0f, 1.0f, 0.05f, percent), def.masterVolume));
        items.push_back(withReset(slider("Music", "The menu theme and the score in chases and fights.", &s.musicVolume, 0.0f, 1.0f, 0.05f, percent), def.musicVolume));
        items.push_back(withReset(slider("Sound effects", "Engines, guns, crashes, the city.", &s.effectsVolume, 0.0f, 1.0f, 0.05f, percent), def.effectsVolume));
        items.push_back(withReset(slider("Dialogue", "People talking.", &s.dialogueVolume, 0.0f, 1.0f, 0.05f, percent), def.dialogueVolume));
        items.push_back(withReset(slider("Police radio", "Dispatch calls on the police scanner.", &s.radioVolume, 0.0f, 1.0f, 0.05f, percent), def.radioVolume));
        items.push_back(withReset(slider("Radio stations", "Car radios, shop and bar radios, boomboxes: the music stations and their DJs.", &s.stationsVolume, 0.0f, 1.0f, 0.05f, percent), def.stationsVolume));
        items.push_back(withReset(slider("Interface", "Menu clicks and HUD sounds.", &s.interfaceVolume, 0.0f, 1.0f, 0.05f, percent), def.interfaceVolume));
        items.push_back(withReset(slider("Echo and reverb", "How much tunnels, alleys, garages and rooms ring (real recorded spaces).", &s.reverbAmount, 0.0f, 1.0f, 0.05f, percent), def.reverbAmount));
        items.push_back(header("OUTPUT"));
        items.push_back(withReset(toggle("Headphones (3D sound)", "Sounds sit in front of you, behind you and above you, the way your two ears hear them. Use with headphones; leave off for speakers.", &s.headphones3D), false));
        items.push_back(withReset(toggle("Mono audio", "Both speakers play the same sound: nothing is lost with one ear or one speaker.", &s.monoAudio), false));
        break;
    }
    case 3: { // Controls
        items.push_back(header("MOUSE"));
        items.push_back(withReset(slider("Mouse sensitivity", "How far the camera turns for a move of the mouse.", &s.mouseSensitivity, 0.1f, 3.0f, 0.05f,
                                         [](float v) { return fixed(v, "x%.2f"); }), 1.0f));
        items.push_back(withReset(toggle("Invert mouse Y", "Push the mouse forward to look down.", &s.invertMouseY), false));
        items.push_back(header("HOLD OR TOGGLE"));
        auto holdToggle = [&](const char* id, const char* label) {
            MenuItem m;
            m.kind = MenuItem::Kind::Choice;
            m.label = label;
            m.help = "Hold: keep the button down. Toggle: press once to start, again to stop (easier on the hands).";
            m.choices = {"Hold", "Toggle"};
            m.getInt = [&s, id] { return s.toggle(id) ? 1 : 0; };
            m.setInt = [&s, id](int v) { s.setToggle(id, v == 1); };
            m.reset = [&s, id] { s.setToggle(id, false); };
            items.push_back(m);
        };
        holdToggle("aim", "Aim");
        holdToggle("sprint", "Sprint");
        holdToggle("walk", "Walk");
        holdToggle("sense", "Hunter's eye");
        holdToggle("fire", "Fire (automatic weapons)");
        const char* group = "";
        for (size_t i = 0; i < actions().size(); ++i) {
            if (std::string(actions()[i].group) != group) {
                group = actions()[i].group;
                std::string h = group;
                for (char& ch : h)
                    ch = char(std::toupper(static_cast<unsigned char>(ch)));
                items.push_back(header(h + "   -   KEY  /  SECOND KEY  /  GAMEPAD"));
            }
            MenuItem m;
            m.kind = MenuItem::Kind::Binding;
            m.label = actions()[i].label;
            m.binding = i;
            m.help = "Enter or click a box, then press the new key or button. Backspace clears it, Esc cancels. Red: used by another action too.";
            m.reset = [&s, i] {
                const auto d = defaultBindings();
                const bool t = s.bindings[i].toggle;
                s.bindings[i] = d[i];
                s.bindings[i].toggle = t;
            };
            items.push_back(m);
        }
        items.push_back(header("LAYOUTS"));
        items.push_back(button("Reset all controls", "Every key and button back to how the game shipped.", [this] {
            m_settings.bindings = defaultBindings();
            m_settingsChanged = m_settingsDirty = true;
            toast("CONTROLS RESET");
        }));
        items.push_back(button("Left-handed layout", "Move with the arrow keys and use the keys round them and the numpad, mouse in the left hand.", [this] {
            m_settings.bindings = leftHandedBindings();
            m_settingsChanged = m_settingsDirty = true;
            toast("LEFT-HANDED LAYOUT");
        }));
        break;
    }
    case 4: { // Gamepad
        items.push_back(header(m_window.gamepadConnected() ? "CONNECTED: " + m_window.gamepadName() : "NO GAMEPAD FOUND (PLUG ONE IN ANY TIME)"));
        items.push_back(withReset(slider("Look sensitivity", "How fast the right stick turns the camera.", &s.padSensitivity, 0.1f, 3.0f, 0.05f,
                                         [](float v) { return fixed(v, "x%.2f"); }), 1.0f));
        items.push_back(withReset(toggle("Invert look Y", "Push the stick up to look down.", &s.invertPadY), false));
        items.push_back(withReset(slider("Stick dead zone", "How far a stick must move before it counts. Raise it if the camera drifts.", &s.padDeadzone, 0.0f, 0.5f, 0.01f, percent), def.padDeadzone));
        items.push_back(header("VIBRATION"));
        items.push_back(withReset(toggle("Vibration", "The gamepad shakes with gunshots, crashes and blasts (Xbox-style pads on Windows).", &s.vibration), true));
        items.push_back(withReset(slider("Vibration strength", "", &s.vibrationStrength, 0.0f, 1.0f, 0.05f, percent), 1.0f));
        items.push_back(button("Test vibration", "A short shake, at the strength above.", [this] {
            if (m_settings.vibration)
                m_window.rumble(0.8f * m_settings.vibrationStrength, 0.8f * m_settings.vibrationStrength, 0.45f);
        }));
        items.push_back(header("BUTTONS"));
        items.push_back(button("Change gamepad buttons", "Gamepad buttons are set in the Controls tab, in the third column.", [this] {
            m_tab = 3;
            buildSettingsTab();
        }));
        break;
    }
    case 5: { // Gameplay
        items.push_back(header("SCREEN"));
        items.push_back(withReset(toggle("HUD", "Health bars, wanted stars, cash, compass, minimap, crosshair, ammo and the rest of the on-screen display.", &s.hud), true));
        items.push_back(withReset(toggle("Minimap 3D buildings", "Buildings stand up off the minimap, seen from above and behind you. Comma switches it while you play.", &s.minimap3d), false));
        items.push_back(withReset(choice("Map colours", "The pause map's look: a bright street map, a paler one, or deep violet for night owls.", &s.mapColours, {"Day", "Pale", "Night"}), 0));
        items.push_back(withReset(toggle("Open map in 3D", "The pause map opens tilted, with every building standing at its real height. V switches it on the map.", &s.map3dOpen), false));
        {
            int units = s.units == Units::Metric ? 0 : 1;
            MenuItem m = choice("Units", "Speeds and distances.", &units, {"Metric (km/h, m)", "Imperial (mph, ft)"});
            m.getInt = [&s] { return s.units == Units::Metric ? 0 : 1; };
            m.setInt = [&s](int v) { s.units = v == 0 ? Units::Metric : Units::Imperial; };
            items.push_back(m);
        }
        items.push_back(header("CAMERA"));
        items.push_back(withReset(slider("Camera shake", "How much the camera kicks when you fire or get hit, and how much cutscene cameras sway. Turn down if it makes you feel sick.", &s.cameraShake, 0.0f, 1.0f, 0.05f, percent), 1.0f));
        items.push_back(withReset(slider("Field of view", "How wide the camera sees on foot.", &s.fov, 50.0f, 90.0f, 1.0f,
                                         [](float v) { return std::to_string(int(v)); }), def.fov));
        items.push_back(withReset(choice("Camera view", "On foot: behind him, or first person from Teo's own eyes (his arms, legs and shadow still there). The camera view key (V) switches it in the game.", &s.cameraView,
                                         {"Behind him", "First person"}), 0));
        items.push_back(withReset(slider("First-person field of view", "How wide you see from his eyes.", &s.firstPersonFov, 50.0f, 100.0f, 1.0f,
                                         [](float v) { return std::to_string(int(v)); }), def.firstPersonFov));
        items.push_back(header("ASSISTS"));
        items.push_back(withReset(toggle("Slow motion while aiming", "Time slows down while you aim a weapon, so you have longer to line up a shot.", &s.aimSlowMotion), false));
        items.push_back(withReset(slider("Game speed", "Slows the whole game down: more time to react, everywhere.", &s.gameSpeed, 0.5f, 1.0f, 0.05f, percent), 1.0f));
        items.push_back(header("SEASONS"));
        items.push_back(withReset(choice("Seasons", "Your computer's date: it is winter in Shy Town when it is winter where you are. Fast: a whole season passes in a few in-game days. One month: always the same time of year.", &s.seasonMode,
                                         {"Your computer's date", "Fast seasons", "One month always"}), 0));
        items.push_back(withReset(slider("Fast season length", "In-game days each season lasts with fast seasons (an in-game day is 48 minutes).", &s.seasonDays, 1.0f, 30.0f, 1.0f,
                                         [](float v) { return std::to_string(int(v + 0.5f)) + " days"; }), 7.0f));
        items.push_back(withReset(choice("Month", "The month with \"One month always\".", &s.seasonMonth,
                                         {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"}), 0));
        items.push_back(header("CONTENT"));
        items.push_back(withReset(choice("Action cameras", "When a building comes down, a tank blows or you ram a car, the camera cuts to it for a second or two (sometimes in slow motion), then hands back. You keep control; anything you press ends it.", &s.actionCameras, {"Off", "Rare", "On"}), 2));
        items.push_back(withReset(choice("Blood and gore", "Full: blood pools, severed limbs, crushed heads, exposed bone. Reduced: smaller sprays and pools, no severed limbs or crushed heads. Off: no blood at all.", &s.goreLevel, {"Off", "Reduced", "Full"}), 2));
        break;
    }
    default: { // Accessibility
        items.push_back(header("SUBTITLES"));
        items.push_back(withReset(toggle("Subtitles", "Shows what people say.", &s.subtitles), true));
        items.push_back(withReset(choice("Subtitle size", "", &s.subtitleSize, {"Small", "Medium", "Large", "Extra large"}), 1));
        items.push_back(withReset(slider("Subtitle background", "A dark box behind subtitles makes them easier to read.", &s.subtitleBackground, 0.0f, 1.0f, 0.05f, percent), def.subtitleBackground));
        items.push_back(withReset(toggle("Speaker names", "Who is talking, before each line.", &s.speakerNames), true));
        items.push_back(withReset(toggle("Speaker colours", "Each speaker and kind of sound in its own colour.", &s.speakerColors), true));
        items.push_back(header("SOUNDS YOU CAN SEE"));
        items.push_back(withReset(toggle("Sound captions", "Writes out important sounds and where they come from: [Gunfire, behind you], [Siren, to the left].", &s.soundCaptions), false));
        items.push_back(withReset(toggle("Sound direction markers", "Marks round the middle of the screen point toward gunfire, sirens, horns, crashes and blasts.", &s.soundIndicators), false));
        items.push_back(withReset(toggle("Mono audio", "Both speakers play the same sound.", &s.monoAudio), false));
        items.push_back(header("VISION"));
        items.push_back(withReset(choice("Colour-blind filter", "Shifts the colours your eyes confuse into ones they can tell apart. Look past this menu to see it on the city.", &s.colorblind,
                                         {"Off", "Protanopia (red)", "Deuteranopia (green)", "Tritanopia (blue)"}), 0));
        items.push_back(withReset(slider("Filter strength", "", &s.colorblindStrength, 0.0f, 1.0f, 0.05f, percent), 1.0f));
        items.push_back(withReset(slider("Menu and text size", "Scales menus, subtitles and captions.", &s.uiScale, 0.75f, 1.5f, 0.05f, percent), 1.0f));
        items.push_back(withReset(toggle("High-contrast menus", "Solid dark panels, brighter text and outlines round the selected row.", &s.highContrast), false));
        items.push_back(withReset(toggle("Easy-to-read font", "Atkinson Hyperlegible, a typeface designed for low vision, for menus and subtitles.", &s.readableFont), false));
        items.push_back(withReset(toggle("Reduce motion", "No drifting camera on the title screen, no animated menus, no white flashes, no camera shake or action cameras.", &s.reduceMotion), false));
        items.push_back(header("MENU NARRATION"));
        {
            MenuItem m = withReset(toggle("Read menus aloud", m_speech.available() ? "The Windows voice reads out each menu item as you move to it."
                                                                                   : "Uses the voice built into Windows (not available on this system).",
                                          &s.narration), false);
            m.enabled = [this] { return m_speech.available(); };
            items.push_back(m);
        }
        {
            MenuItem m = slider("Speech rate", "", nullptr, -5.0f, 5.0f, 1.0f, [](float v) { return v == 0.0f ? std::string("Normal") : fixed(v, "%+.0f"); });
            m.getFloat = [&s] { return float(s.narrationRate); };
            m.setFloat = [&s](float v) { s.narrationRate = int(std::lround(v)); };
            m.reset = [&s] { s.narrationRate = 0; };
            m.enabled = [this] { return m_speech.available() && m_settings.narration; };
            items.push_back(m);
        }
        items.push_back(header("CONTROLS"));
        items.push_back(withReset(toggle("Slow motion while aiming", "Time slows down while you aim.", &s.aimSlowMotion), false));
        items.push_back(withReset(slider("Game speed", "Slows the whole game down.", &s.gameSpeed, 0.5f, 1.0f, 0.05f, percent), 1.0f));
        items.push_back(button("Hold or toggle buttons", "Aim, sprint, walk, hunter's eye and fire can each be held or toggled: Controls tab.", [this] {
            m_tab = 3;
            buildSettingsTab();
        }));
        items.push_back(button("Remap every key", "Every action can be moved to any key, mouse button or gamepad button, including a left-handed layout: Controls tab.", [this] {
            m_tab = 3;
            buildSettingsTab();
        }));
        break;
    }
    }
    m_list.setItems(std::move(items));
}

void FrontEnd::debugShow(const std::string& menu, int settingsTab, int row, float introTime)
{
    MenuInput down;
    down.down = true;
    if (menu == "intro") {
        m_frozenTime = introTime;
        m_stingPlayed = true;
    } else if (menu == "title") {
        m_inGame = false; // (--skip-menu put us in the game: the backdrop is the title montage)
        go(Screen::Title);
        m_time = 2.0f;
    } else if (menu == "main") {
        m_inGame = false;
        go(Screen::MainMenu);
        m_mainSel = size_t(std::clamp(1 + row, 0, int(m_mainEntries.size()) - 1));
    } else if (menu == "settings") {
        go(Screen::MainMenu);
        openSettings(std::clamp(settingsTab, 0, kTabCount - 1));
        for (int i = 0; i < row; ++i)
            m_list.handle(down);
    } else if (menu == "credits") {
        go(Screen::Credits);
        m_creditsScroll = float(row) * 40.0f;
    } else if (menu == "pause") {
        m_inGame = true;
        go(Screen::Pause);
        m_pauseSel = size_t(std::clamp(row, 0, int(m_pauseEntries.size()) - 1));
    } else if (menu == "pausegame") { // the pause sidebar's GAME list
        m_inGame = true;
        go(Screen::Pause);
        m_pauseSel = 2;
        m_pauseGame = true;
        m_pauseGameSel = size_t(std::clamp(row, 0, int(m_pauseGameEntries.size()) - 1));
    } else if (menu == "save" || menu == "load") {
        m_inGame = true;
        go(Screen::Pause);
        openSaves(menu == "save");
        if (m_screen == Screen::Saves && !m_saveEntries.empty())
            m_saveSel = size_t(std::clamp(row, 0, int(m_saveEntries.size()) - 1));
    } else if (menu == "jobs") {
        m_inGame = true;
        go(Screen::Pause);
        openJobs();
        if (m_screen == Screen::Saves && !m_saveEntries.empty())
            m_saveSel = size_t(std::clamp(row, 0, int(m_saveEntries.size()) - 1));
    } else if (menu == "dev") {
        m_inGame = true;
        go(Screen::Playing);
        m_dev.setOpen(true);
        m_window.setInputSuspended(true);
        m_window.setCursorCaptured(false);
        MenuInput tab;
        tab.tabNext = true;
        for (int i = 0; i < settingsTab; ++i)
            m_dev.handle(tab, 0.0f);
        for (int i = 0; i < row; ++i)
            m_dev.handle(down, 0.0f);
        m_dev.showStats = true;
    }
}

// --- Per frame -----------------------------------------------------------------------

void FrontEnd::update(float dt)
{
    // The world behind the in-game menus blurs in quickly and clears more slowly.
    const bool overGame = m_inGame && m_screen != Screen::Playing && m_screen != Screen::Intro && m_screen != Screen::Title &&
                          m_screen != Screen::MainMenu;
    if (overGame)
        m_backdrop = m_settings.reduceMotion ? 1.0f : std::min(1.0f, m_backdrop + dt / 0.25f);
    else
        m_backdrop = m_settings.reduceMotion ? 0.0f : std::max(0.0f, m_backdrop - dt / 0.5f);
    m_clock += dt;
    m_time += dt;
    if (m_frozenTime >= 0.0f && m_screen == Screen::Intro)
        m_time = m_frozenTime;
    m_toastTime = std::max(0.0f, m_toastTime - dt);
    m_in = m_reader.read(m_window, dt);
    const MenuInput& in = m_in;
    const bool still = m_settings.reduceMotion;

    // Fades between screens.
    if (m_fadeDir > 0.0f) {
        m_fade = std::min(1.0f, m_fade + dt / 0.45f);
        if (m_fade >= 1.0f) {
            m_fadeDir = -1.0f;
            if (m_afterFade) {
                auto f = std::move(m_afterFade);
                m_afterFade = nullptr;
                f();
            }
        }
    } else if (m_fadeDir < 0.0f) {
        m_fade = std::max(0.0f, m_fade - dt / 0.5f);
        if (m_fade <= 0.0f)
            m_fadeDir = 0.0f;
    }
    const bool fading = m_fadeDir > 0.0f;

    if (showsTitle())
        m_title->update(dt, still);

    // Music: the theme plays on the title and main menu, quietly in the pause menu.
    float music = 0.0f;
    bool muffled = false;
    if (!m_inGame && m_screen != Screen::Intro)
        music = 1.0f;
    else if (m_screen == Screen::Intro && m_time > kStingAt + MenuAudio::kStingHit + 1.2f)
        music = 1.0f;
    else if (m_inGame && m_screen != Screen::Playing) {
        music = 0.55f;
        muffled = true;
    }
    m_sound.setMusic(music, muffled);
    applyAudio();

    // Left the window (Alt+Tab, Ctrl+Alt+Del...) mid-game: pause, so nothing
    // happens to Teo while the player is away. Test runs (no menus) keep going.
    if (m_pauseOnFocusLoss && m_window.focusLost() && m_screen == Screen::Playing && m_inGame && !m_dev.isOpen() &&
        !m_gameOverlay) {
        go(Screen::Pause);
        return;
    }

    // The dev menu (in game): ` (the key under Esc) or pad Back + Start. Not
    // F12: Windows turns F12 into a debugger break when Visual Studio runs the
    // game, which froze the whole screen once.
    if (m_screen == Screen::Playing &&
        (m_window.rawPressed(in::key(Key::GraveAccent)) || (m_window.rawDown(in::pad(in::PadBack)) && m_window.rawPressed(in::pad(in::PadStart))))) {
        m_dev.setOpen(!m_dev.isOpen());
        m_window.setInputSuspended(m_dev.isOpen());
        m_window.setCursorCaptured(!m_dev.isOpen());
        m_sound.play(m_dev.isOpen() ? UiSound::Confirm : UiSound::Back);
        say(m_dev.isOpen() ? "Dev menu. " + m_dev.spoken() : "", true);
        return;
    }
    if (m_dev.isOpen() && m_screen == Screen::Playing) {
        if (in.back) {
            m_dev.setOpen(false);
            m_window.setInputSuspended(false);
            m_window.setCursorCaptured(true);
            m_sound.play(UiSound::Back);
            return;
        }
        m_dev.handle(in, dt);
        if (m_dev.selectionMoved()) {
            m_sound.play(UiSound::Move);
            say(m_dev.spoken());
        }
        return;
    }
    if (fading)
        return;

    switch (m_screen) {
    case Screen::Intro: {
        if (!m_stingPlayed && m_time >= kStingAt) {
            m_sound.playSting();
            m_stingPlayed = true;
        }
        if (m_time >= kIntroLength || (in.any && m_time > 0.3f)) {
            go(Screen::Title);
            m_time = m_clock > kIntroLength ? 1.0f : 0.0f;
        }
        break;
    }
    case Screen::Title:
        if (in.any && m_time > 0.4f) {
            m_sound.play(UiSound::Confirm);
            go(Screen::MainMenu);
        }
        break;
    case Screen::MainMenu:
        updateMenu(in, m_mainEntries, m_mainSel);
        if (in.back && m_screen == Screen::MainMenu) {
            m_sound.play(UiSound::Back);
            go(Screen::Title);
        }
        break;
    case Screen::Pause:
        if (m_pauseGame) {
            updateMenu(in, m_pauseGameEntries, m_pauseGameSel);
            if (in.back && m_screen == Screen::Pause && m_pauseGame) { // back out to the sidebar
                m_sound.play(UiSound::Back);
                m_pauseGame = false;
                m_selAnim = 0.0f;
                say("Paused. " + m_pauseEntries[m_pauseSel].label);
                break;
            }
        } else {
            updateMenu(in, m_pauseEntries, m_pauseSel);
        }
        // R (pad Y): restart the mission in progress, after a confirm.
        if (m_screen == Screen::Pause && m_mission.restart && !m_mission.title.empty() &&
            (m_window.rawPressed(in::key(redline::Key::R)) || m_window.rawPressed(in::pad(in::PadY)))) {
            m_sound.play(UiSound::Confirm);
            auto restart = m_mission.restart;
            confirm("RESTART MISSION?", "Back to the start of " + m_mission.title + ".", [this, restart] {
                go(Screen::Playing);
                restart();
            });
            break;
        }
        if ((in.back || m_window.rawPressed(in::pad(in::PadStart))) && m_screen == Screen::Pause && !m_pauseGame) {
            m_sound.play(UiSound::Back);
            go(Screen::Playing);
        }
        break;
    case Screen::Saves:
        updateMenu(in, m_saveEntries, m_saveSel);
        if (!m_jobsList && m_screen == Screen::Saves && m_saveSel < m_saveDelete.size() && m_saveDelete[m_saveSel] &&
            (m_window.rawPressed(in::key(Key::Delete)) || m_window.rawPressed(in::pad(in::PadX)))) {
            m_sound.play(UiSound::Confirm);
            m_saveDelete[m_saveSel]();
            break;
        }
        if (in.back && m_screen == Screen::Saves) {
            m_sound.play(UiSound::Back);
            go(m_savesReturn);
        }
        break;
    case Screen::Confirm:
        if (in.left || in.right || in.up || in.down) {
            m_confirmSel = 1 - m_confirmSel;
            m_sound.play(UiSound::Move);
            say(m_confirmEntries[m_confirmSel].label);
        }
        if (in.confirm) {
            m_sound.play(UiSound::Confirm);
            m_confirmEntries[m_confirmSel].action();
        } else if (in.back) {
            m_sound.play(UiSound::Back);
            go(m_confirmReturn);
        }
        break;
    case Screen::Credits:
        m_creditsScroll += dt * (still ? 0.0f : 34.0f) + in.scroll * -60.0f + (in.down ? 40.0f : 0.0f) - (in.up ? 40.0f : 0.0f);
        m_creditsScroll = std::max(0.0f, m_creditsScroll);
        if (in.back || in.confirm || in.click) {
            m_sound.play(UiSound::Back);
            m_creditsScroll = 0.0f;
            go(Screen::MainMenu);
        }
        break;
    case Screen::Settings: {
        if (m_capturing >= 0) {
            // Waiting for the new key: anything but Esc (cancel) or Backspace (clear).
            m_captureTime += dt;
            const int code = m_window.rawPressedAny();
            if (code != in::kNone && m_captureTime > 0.15f) {
                const MenuItem* it = m_list.current();
                if (it && it->kind == MenuItem::Kind::Binding) {
                    redline::InputBinding& b = m_settings.bindings[it->binding];
                    int* slot = m_capturing == 0 ? &b.keys[0] : m_capturing == 1 ? &b.keys[1] : &b.pad;
                    if (code == in::key(Key::Escape) || code == in::pad(in::PadStart)) {
                        m_sound.play(UiSound::Back);
                    } else if (code == in::key(Key::Backspace)) {
                        *slot = in::kNone;
                        m_settingsChanged = m_settingsDirty = true;
                        m_sound.play(UiSound::Confirm);
                    } else if ((m_capturing == 2) != in::isPad(code)) {
                        m_sound.play(UiSound::Error);
                        toast(m_capturing == 2 ? "PRESS A GAMEPAD BUTTON" : "PRESS A KEY OR MOUSE BUTTON");
                        break;
                    } else {
                        *slot = code;
                        m_settingsChanged = m_settingsDirty = true;
                        m_sound.play(UiSound::Confirm);
                        const std::string clash = clashes(m_settings.bindings, it->binding, code);
                        say(redline::input::codeName(code) + (clash.empty() ? "" : ". Also used by " + clash), true);
                        if (!clash.empty())
                            toast("ALSO USED BY: " + clash);
                    }
                }
                m_capturing = -1;
                m_window.swallowPresses();
                m_reader = MenuInputReader();
            }
            break;
        }
        if (in.tabPrev || in.tabNext) {
            m_tab = (m_tab + (in.tabNext ? 1 : kTabCount - 1)) % kTabCount;
            buildSettingsTab();
            m_sound.play(UiSound::Move);
            say(std::string(kTabNames[m_tab]) + ". " + (m_list.current() ? m_list.current()->label : ""));
            break;
        }
        // Clicking a tab.
        if (in.click) {
            const glm::ivec2 sz = m_window.framebufferSize();
            const float s = scale(sz);
            float x = 120.0f * s;
            redline::OverlayCanvas& c = m_canvas;
            c.setFont(theme::kTitleFont);
            for (int t = 0; t < kTabCount; ++t) {
                const float w = c.textWidth(kTabNames[t], 30.0f * s);
                if (in.pointer.x >= x - 10.0f * s && in.pointer.x <= x + w + 10.0f * s && in.pointer.y >= 150.0f * s && in.pointer.y <= 200.0f * s) {
                    m_tab = t;
                    buildSettingsTab();
                    m_sound.play(UiSound::Move);
                }
                x += w + 40.0f * s;
            }
        }
        if (in.back) {
            m_sound.play(UiSound::Back);
            closeSettings();
            break;
        }
        // Backspace in a binding row clears the key rather than leaving the menu.
        m_list.handle(in);
        if (m_list.captureColumn >= 0) {
            m_capturing = m_list.captureColumn;
            m_captureTime = 0.0f;
            m_sound.play(UiSound::Confirm);
            say(m_capturing == 2 ? "Press a gamepad button" : "Press a key", true);
        }
        if (m_list.changed) {
            m_settingsChanged = m_settingsDirty = true;
            m_sound.play(UiSound::Slider);
            if (const MenuItem* it = m_list.current())
                say(it->valueText(), true);
        }
        if (m_list.rejected > 0)
            m_sound.play(UiSound::Error);
        if (m_list.moved) {
            m_sound.play(UiSound::Move);
            if (const MenuItem* it = m_list.current()) {
                std::string v = it->valueText();
                if (it->kind == MenuItem::Kind::Binding) {
                    const redline::InputBinding& b = m_settings.bindings[it->binding];
                    const int code = m_list.column == 0 ? b.keys[0] : m_list.column == 1 ? b.keys[1] : b.pad;
                    v = (m_list.column == 2 ? "gamepad " : m_list.column == 1 ? "second key " : "key ") + redline::input::codeName(code);
                }
                say(it->label + (v.empty() ? "" : ", " + v));
            }
        }
        if (m_list.activated)
            m_settingsChanged = m_settingsDirty = true;
        break;
    }
    case Screen::Playing:
        if (m_gameOverlay)
            break; // the map has the keys and the mouse
        if (m_window.rawPressed(in::key(Key::Escape)) || m_window.rawPressed(in::pad(in::PadStart))) {
            m_sound.play(UiSound::Confirm);
            go(Screen::Pause);
            break;
        }
        // Click in the window to grab the mouse again (after alt-tab).
        if (!m_window.isCursorCaptured() && m_window.rawPressed(in::mouse(redline::MouseButton::Left))) {
            m_window.setCursorCaptured(true);
            m_window.swallowPresses();
        }
        break;
    }
}

// --- Drawing ------------------------------------------------------------------------------

void FrontEnd::drawBackdropShade(redline::OverlayCanvas& c, glm::vec2 size, float s) const
{
    (void)s;
    // Darken the left side (where the menu is) and the bottom, so text reads over any shot.
    const float hc = m_settings.highContrast ? 1.25f : 1.0f;
    c.horizontalGradient({0, 0}, {size.x * 0.62f, size.y}, Rgba::black(std::min(1.0f, 0.82f * hc)), Rgba::black(0.0f));
    c.verticalGradient({0, size.y * 0.62f}, {size.x, size.y * 0.38f}, Rgba::black(0.0f), Rgba::black(0.7f));
    c.verticalGradient({0, 0}, {size.x, size.y * 0.18f}, Rgba::black(0.45f), Rgba::black(0.0f));
}

void FrontEnd::drawIntro(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    const float t = m_time;
    const float hit = kStingAt + MenuAudio::kStingHit;
    const bool still = m_settings.reduceMotion;
    // Black, opening onto the live city as the logo settles.
    const float open = std::clamp((t - 3.4f) / 1.2f, 0.0f, 1.0f);
    c.rect({0, 0}, size, Rgba::black(1.0f - open));
    const glm::vec2 centre = size * 0.5f;
    // The rev counter, needle climbing with the engine.
    if (t < hit + 0.45f) {
        const float x = std::clamp((t - kStingAt) / MenuAudio::kStingHit, 0.0f, 1.0f);
        const float needle = std::pow(x, 1.7f) * 1.03f;
        const float gone = std::clamp((t - hit) / 0.45f, 0.0f, 1.0f);
        const float a = std::clamp((t - 0.1f) / 0.3f, 0.0f, 1.0f) * (1.0f - gone);
        const float r = size.y * 0.17f * (1.0f + gone * 0.25f);
        drawTachometer(c, centre, r, needle, a, std::clamp((t - 0.1f) / 0.6f, 0.0f, 1.0f));
        if (x > 0.78f && !still) {
            // The red line: a shiver as the needle bounces off the limiter.
            const float shake = std::sin(t * 90.0f) * (x - 0.78f) * 6.0f * s;
            c.ring(centre + glm::vec2(shake, 0.0f), r * 1.08f, 3.0f * s, theme::red((x - 0.78f) * 3.0f * (1.0f - gone)));
        }
    }
    // The hit: a flash, then the wordmark slams in and the red line runs out under it.
    if (t >= hit) {
        const float k = t - hit;
        if (!still)
            c.rect({0, 0}, size, Rgba{1.0f, 0.95f, 0.9f, std::max(0.0f, 0.55f - k * 2.2f)});
        LogoStyle ls;
        ls.height = size.y * 0.15f;
        ls.position = {centre.x - logoWidth(ls.height) * 0.5f, centre.y - ls.height * 0.62f};
        ls.reveal = still ? 1.0f : std::clamp(k / 0.75f, 0.0f, 1.0f);
        ls.stripe = still ? 1.0f : ease((k - 0.35f) / 0.7f);
        ls.glow = still ? 0.0f : std::max(0.0f, 1.0f - k * 3.0f);
        drawLogo(c, ls);
        m_logoPos = ls.position;
        m_logoH = ls.height;
        m_logoPlaced = true;
    }
}

void FrontEnd::drawMenu(redline::OverlayCanvas& c, glm::vec2 size, float s, const std::vector<Entry>& entries, size_t selected,
                        glm::vec2 at, float itemPx)
{
    (void)size;
    const float rowH = itemPx * 1.38f;
    const float appear = m_settings.reduceMotion ? 1.0f : ease(m_time / 0.45f);
    m_selAnim = m_settings.reduceMotion ? 1.0f : std::min(1.0f, m_selAnim + 0.12f);
    c.setFont(theme::kTitleFont);
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& e = entries[i];
        const float stagger = m_settings.reduceMotion ? 1.0f : ease((m_time - float(i) * 0.05f) / 0.4f);
        const float y = at.y + float(i) * rowH;
        const float x = at.x - (1.0f - stagger) * 60.0f * s;
        const bool sel = i == selected;
        if (sel) {
            const float w = (420.0f * s) * ease(m_selAnim);
            c.horizontalGradient({x - 28.0f * s, y - itemPx * 0.95f}, {w + 160.0f * s, rowH * 0.92f},
                                 theme::red(m_settings.highContrast ? 0.7f : 0.45f), theme::red(0.0f));
            c.rect({x - 28.0f * s, y - itemPx * 0.95f}, {6.0f * s, rowH * 0.92f}, theme::red());
        }
        Rgba col = !e.enabled ? theme::muted(0.38f) : sel ? theme::text() : theme::text(m_settings.highContrast ? 0.95f : 0.72f);
        col.a *= appear * stagger;
        const float px = sel ? itemPx * 1.06f : itemPx;
        const float w = c.shadowedText(e.label, {x, y}, px, col);
        if (!e.tag.empty()) {
            c.setFont(textFont());
            c.text(e.tag, {x + w + 16.0f * s, y - itemPx * 0.12f}, itemPx * 0.36f, theme::gold(0.8f * appear * stagger));
            c.setFont(theme::kTitleFont);
        }
    }
}

void FrontEnd::drawFooter(redline::OverlayCanvas& c, glm::vec2 size, float s, const std::vector<std::pair<std::string, std::string>>& hints)
{
    float x = 120.0f * s;
    const float y = size.y - 52.0f * s;
    c.setFont(textFont());
    for (const auto& [key, what] : hints) {
        x += theme::keyCap(c, key, {x, y}, 20.0f * s, 0.9f) + 10.0f * s;
        c.setFont(textFont());
        x += c.text(what, {x, y}, 19.0f * s, theme::text(0.85f)) + 34.0f * s;
    }
    c.setFont(theme::kTitleFont);
}

void FrontEnd::drawLogoAndTitle(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    // Where the logo wants to be on this screen; it glides there.
    glm::vec2 target;
    float targetH;
    if (m_screen == Screen::Title) {
        targetH = size.y * 0.15f;
        target = {size.x * 0.5f - logoWidth(targetH) * 0.5f, size.y * 0.5f - targetH * 0.62f};
    } else {
        targetH = 74.0f * s;
        target = {120.0f * s, 120.0f * s};
    }
    if (!m_logoPlaced || m_settings.reduceMotion) {
        m_logoPos = target;
        m_logoH = targetH;
        m_logoPlaced = true;
    } else {
        const float k = 1.0f - std::exp(-9.0f * (1.0f / 60.0f));
        m_logoPos += (target - m_logoPos) * k;
        m_logoH += (targetH - m_logoH) * k;
    }
    LogoStyle ls;
    ls.position = m_logoPos;
    ls.height = m_logoH;
    drawLogo(c, ls);
}

void FrontEnd::drawPreview(redline::OverlayCanvas& c, glm::vec2 at, float width, float s)
{
    const MenuItem* it = m_list.current();
    if (!it)
        return;
    c.setFont(theme::kTitleFont);
    float y = at.y + 44.0f * s;
    for (const std::string& line : theme::wrap(c, it->label, 44.0f * s, width)) {
        std::string up = line;
        for (char& ch : up)
            ch = char(std::toupper(static_cast<unsigned char>(ch)));
        c.text(up, {at.x, y}, 44.0f * s, theme::text());
        y += 46.0f * s;
    }
    c.rect({at.x, y - 26.0f * s}, {60.0f * s, 4.0f * s}, theme::red());
    y += 16.0f * s;
    c.setFont(textFont());
    std::string help = it->help;
    if (it->kind == MenuItem::Kind::Binding) {
        const redline::InputBinding& b = m_settings.bindings[it->binding];
        std::string clash;
        for (int code : {b.keys[0], b.keys[1], b.pad}) {
            const std::string cl = clashes(m_settings.bindings, it->binding, code);
            if (!cl.empty())
                clash += (clash.empty() ? "" : ", ") + cl;
        }
        if (!clash.empty())
            help += "\n\nAlso used by: " + clash + ".";
    }
    for (const std::string& line : theme::wrap(c, help, 21.0f * s, width)) {
        c.text(line, {at.x, y}, 21.0f * s, theme::text(0.82f));
        y += 30.0f * s;
    }
    // Live previews.
    y += 24.0f * s;
    const std::string& l = it->label;
    if (l.rfind("Subtitle", 0) == 0 || l.rfind("Speaker", 0) == 0 || l == "Subtitles" || l == "Easy-to-read font" ||
        l == "Menu and text size" || l == "Sound captions") {
        static const float sizes[4] = {24.0f, 30.0f, 38.0f, 48.0f};
        const float px = sizes[std::clamp(m_settings.subtitleSize, 0, 3)] * s;
        c.setFont(textFont());
        const std::string speaker = m_settings.speakerNames ? "Dispatch: " : "";
        const std::string line = "Shots fired, Wacker-Upper Drive.";
        const float w = c.textWidth(speaker + line, px);
        c.rect({at.x, y}, {width, px * 4.2f}, Rgba{0.15f, 0.2f, 0.28f, 0.6f});
        const float x = at.x + width * 0.5f - w * 0.5f;
        const float by = y + px * 1.9f;
        if (m_settings.subtitleBackground > 0.0f)
            c.rect({x - px * 0.45f, by - px}, {w + px * 0.9f, px * 1.35f}, Rgba::black(m_settings.subtitleBackground));
        if (m_settings.subtitles) {
            float sx = x;
            if (!speaker.empty())
                sx += c.shadowedText(speaker, {sx, by}, px, m_settings.speakerColors ? Rgba{0.5f, 0.72f, 1.0f, 1.0f} : theme::text());
            c.shadowedText(line, {sx, by}, px, theme::text());
        }
        if (m_settings.soundCaptions)
            c.shadowedText("[Siren, to the left]", {at.x + width * 0.5f, by + px * 1.5f}, px * 0.85f,
                           m_settings.speakerColors ? Rgba{0.35f, 0.6f, 1.0f, 1.0f} : theme::text(), TextAlign::Center);
    } else if (l == "Sound direction markers") {
        const glm::vec2 centre{at.x + width * 0.5f, y + 110.0f * s};
        c.disc(centre, 100.0f * s, Rgba{0.15f, 0.2f, 0.28f, 0.6f});
        c.ring(centre, 4.0f * s, 2.0f * s, theme::text(0.8f));
        const float r = 60.0f * s;
        const float angs[3] = {-2.4f, -0.3f, 1.9f};
        const Rgba cols[3] = {{1.0f, 0.3f, 0.28f, 0.9f}, {0.35f, 0.6f, 1.0f, 0.9f}, {1.0f, 0.86f, 0.3f, 0.9f}};
        for (int i = 0; i < 3; ++i) {
            c.arc(centre, r, r + 6.0f * s, angs[i] - 0.28f, angs[i] + 0.28f, cols[i]);
            const glm::vec2 d{std::cos(angs[i]), std::sin(angs[i])}, n{-d.y, d.x};
            c.triangle(centre + d * (r + 24.0f * s), centre + d * (r + 10.0f * s) + n * 8.0f * s, centre + d * (r + 10.0f * s) - n * 8.0f * s, cols[i]);
        }
    } else if (l == "Colour-blind filter" || l == "Filter strength") {
        c.text("The filter works on the game picture (behind this menu).", {at.x, y}, 19.0f * s, theme::gold(0.85f));
    }
    c.setFont(theme::kTitleFont);
}

void FrontEnd::drawSettings(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    c.rect({0, 0}, size, Rgba::black(m_settings.highContrast ? 0.88f : 0.66f));
    c.horizontalGradient({0, 0}, {size.x * 0.7f, size.y}, Rgba::black(0.5f), Rgba::black(0.0f));
    c.setFont(theme::kTitleFont);
    c.text("SETTINGS", {120.0f * s, 110.0f * s}, 64.0f * s, theme::text());
    c.rect({120.0f * s, 124.0f * s}, {80.0f * s, 5.0f * s}, theme::red());
    // Tabs.
    float x = 120.0f * s;
    for (int t = 0; t < kTabCount; ++t) {
        const float w = c.textWidth(kTabNames[t], 30.0f * s);
        const bool on = t == m_tab;
        if (on)
            c.rect({x - 10.0f * s, 196.0f * s}, {w + 20.0f * s, 4.0f * s}, theme::red());
        c.text(kTabNames[t], {x, 186.0f * s}, 30.0f * s, on ? theme::text() : theme::text(m_settings.highContrast ? 0.85f : 0.5f));
        x += w + 40.0f * s;
    }
    c.setFont(textFont());
    c.text(m_in.usingPad ? "LB / RB" : "Q / E", {x + 10.0f * s, 184.0f * s}, 18.0f * s, theme::muted(0.7f));
    c.rect({120.0f * s, 200.0f * s}, {size.x - 240.0f * s, 1.0f}, theme::text(0.15f));
    // The list on the left, the explanation on the right.
    const float listW = std::min(size.x * 0.52f, 1000.0f * s);
    const glm::vec2 listTop{120.0f * s, 228.0f * s};
    const glm::vec2 listSize{listW, size.y - listTop.y - 110.0f * s};
    if (m_settings.highContrast)
        c.rect(listTop - glm::vec2(8.0f * s), listSize + glm::vec2(16.0f * s), theme::panel(0.95f));
    ListStyle st;
    st.scale = s;
    st.highContrast = m_settings.highContrast;
    st.textFont = textFont();
    st.valueColumn = m_tab == 3 ? 0.42f : 0.55f;
    m_list.draw(c, listTop, listSize, st, &m_settings.bindings, m_capturing, m_in.usingPad);
    const float px0 = listTop.x + listW + 70.0f * s;
    const float pw = std::min(size.x - px0 - 100.0f * s, 560.0f * s);
    if (pw > 160.0f * s) {
        c.rect({px0 - 30.0f * s, listTop.y}, {1.0f, listSize.y}, theme::text(0.12f));
        drawPreview(c, {px0, listTop.y}, pw, s);
    }
    if (m_capturing >= 0) {
        c.setFont(textFont());
        c.text(m_capturing == 2 ? "Press a gamepad button...   Esc / Start cancels, Backspace clears"
                                : "Press a key or mouse button...   Esc cancels, Backspace clears",
               {size.x * 0.5f, size.y - 100.0f * s}, 22.0f * s, theme::gold(0.6f + 0.4f * std::sin(m_clock * 6.0f)), TextAlign::Center);
    }
    if (m_in.usingPad)
        drawFooter(c, size, s, {{"A", "Select"}, {"B", "Back"}, {"LB RB", "Tab"}, {"Y", "Default"}});
    else
        drawFooter(c, size, s, {{"ENTER", "Select"}, {"ESC", "Back & save"}, {"Q E", "Tab"}, {"R", "Default"}, {"ARROWS", "Change"}});
}

void FrontEnd::drawCredits(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    c.rect({0, 0}, size, Rgba::black(0.72f));
    struct L {
        int kind; // 0 heading, 1 line, 2 gap, 3 big
        const char* text;
    };
    static const L lines[] = {
        {3, "REDLINE"},
        {1, "An original open-world game set in the State of Kaskaw."},
        {1, "Every brand, place and person is a parody or made up."},
        {2, ""},
        {0, "ENGINE AND GAME"},
        {1, "The Redline engine: C++20, Direct3D 12 and OpenGL, built from scratch"},
        {1, "Menu theme and every sound: made in code, no recordings"},
        {2, ""},
        {0, "BUILT WITH"},
        {1, "Jolt Physics by Jorrit Rouwe (MIT)"},
        {1, "GLFW (zlib)   GLM (MIT)   miniaudio (public domain)"},
        {1, "stb_image, stb_truetype, stb_dxt by Sean Barrett (public domain)"},
        {1, "cgltf by Johannes Kuhlmann (MIT)"},
        {2, ""},
        {0, "ART"},
        {1, "Textures and street props: Poly Haven (CC0)"},
        {1, "People: MakeHuman base mesh, skeleton and targets (CC0)"},
        {2, ""},
        {0, "TYPE"},
        {1, "Bebas Neue by Dharma Type   Barlow by Jeremy Tribby"},
        {1, "Atkinson Hyperlegible by the Braille Institute"},
        {1, "Signs: Oswald by Vernon Adams"},
        {1, "Anton, Archivo Black, Lobster, Abril Fatface (SIL Open Font License)"},
        {2, ""},
        {0, "SPECIAL THANKS"},
        {1, "Everyone who ever waited for the El in January"},
        {2, ""},
        {3, "SEE YOU IN SHY TOWN"},
    };
    float y = size.y * 0.9f - m_creditsScroll * s;
    for (const L& l : lines) {
        const float cx = size.x * 0.5f;
        switch (l.kind) {
        case 3:
            c.setFont(theme::kTitleFont);
            c.shadowedText(l.text, {cx, y + 60.0f * s}, 80.0f * s, theme::text(), TextAlign::Center);
            y += 110.0f * s;
            break;
        case 0:
            c.setFont(theme::kTitleFont);
            c.text(l.text, {cx, y + 30.0f * s}, 34.0f * s, theme::red(), TextAlign::Center);
            y += 48.0f * s;
            break;
        case 1:
            c.setFont(textFont());
            c.text(l.text, {cx, y + 24.0f * s}, 23.0f * s, theme::text(0.88f), TextAlign::Center);
            y += 36.0f * s;
            break;
        default: y += 36.0f * s; break;
        }
    }
    if (y < 0.0f)
        m_creditsScroll = 0.0f; // round again
    drawFooter(c, size, s, {{m_in.usingPad ? "B" : "ESC", "Back"}});
}

void FrontEnd::drawConfirm(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    c.rect({0, 0}, size, Rgba::black(0.6f));
    const glm::vec2 box{760.0f * s, 300.0f * s};
    const glm::vec2 top = size * 0.5f - box * 0.5f;
    c.rect(top, box, theme::panel(0.95f));
    c.rect(top, {box.x, 5.0f * s}, theme::red());
    c.setFont(theme::kTitleFont);
    c.text(m_confirmQuestion, {size.x * 0.5f, top.y + 90.0f * s}, 52.0f * s, theme::text(), TextAlign::Center);
    c.setFont(textFont());
    c.text(m_confirmDetail, {size.x * 0.5f, top.y + 140.0f * s}, 22.0f * s, theme::text(0.75f), TextAlign::Center);
    c.setFont(theme::kTitleFont);
    for (int i = 0; i < 2; ++i) {
        const glm::vec2 b{size.x * 0.5f + (i == 0 ? -200.0f : 40.0f) * s, top.y + 190.0f * s};
        const glm::vec2 bs{160.0f * s, 62.0f * s};
        const bool sel = size_t(i) == m_confirmSel;
        // Mouse.
        if (m_in.pointer.x >= b.x && m_in.pointer.x <= b.x + bs.x && m_in.pointer.y >= b.y && m_in.pointer.y <= b.y + bs.y) {
            if (m_in.pointerMoved && size_t(i) != m_confirmSel)
                m_confirmSel = size_t(i);
            if (m_in.click) {
                m_confirmSel = size_t(i);
                m_confirmEntries[size_t(i)].action();
                return;
            }
        }
        c.rect(b, bs, sel ? theme::red() : Rgba{1, 1, 1, 0.08f});
        if (!sel)
            c.frame(b, bs, 2.0f * s, theme::text(0.4f));
        c.text(m_confirmEntries[size_t(i)].label, {b.x + bs.x * 0.5f, b.y + bs.y * 0.5f + c.capHeight(36.0f * s) * 0.5f}, 36.0f * s,
               theme::text(), TextAlign::Center);
    }
}

namespace {
// Small line icons for the pause menu's entries (drawn from shapes).
void pauseIcon(redline::OverlayCanvas& c, const std::string& label, glm::vec2 m, float r, Rgba col)
{
    const float w = r * 0.2f;
    if (label == "RESUME") {
        c.triangle(m + glm::vec2(-r * 0.6f, -r * 0.8f), m + glm::vec2(r * 0.8f, 0.0f), m + glm::vec2(-r * 0.6f, r * 0.8f), col);
    } else if (label == "MAP") { // a folded map
        const glm::vec2 p[4] = {m + glm::vec2(-r, -r * 0.7f), m + glm::vec2(-r * 0.33f, -r * 0.9f), m + glm::vec2(r * 0.33f, -r * 0.7f),
                                m + glm::vec2(r, -r * 0.9f)};
        for (int i = 0; i < 4; ++i)
            c.line(p[i], p[i] + glm::vec2(0.0f, r * 1.6f), w, col);
        for (int i = 0; i < 3; ++i) {
            c.line(p[i], p[i + 1], w, col);
            c.line(p[i] + glm::vec2(0.0f, r * 1.6f), p[i + 1] + glm::vec2(0.0f, r * 1.6f), w, col);
        }
    } else if (label == "JOBS") { // a phone
        c.frame(m + glm::vec2(-r * 0.5f, -r), {r, r * 2.0f}, w, col);
        c.rect(m + glm::vec2(-r * 0.15f, r * 0.62f), {r * 0.3f, w}, col);
    } else if (label == "SAVE GAME" || label == "LOAD GAME") { // a disk with an arrow
        c.frame(m + glm::vec2(-r * 0.85f, -r * 0.85f), {r * 1.7f, r * 1.7f}, w, col);
        c.rect(m + glm::vec2(-r * 0.45f, -r * 0.85f), {r * 0.9f, r * 0.55f}, col);
        const float dir = label == "SAVE GAME" ? 1.0f : -1.0f;
        c.triangle(m + glm::vec2(-r * 0.4f, r * 0.15f * dir), m + glm::vec2(r * 0.4f, r * 0.15f * dir), m + glm::vec2(0.0f, r * 0.6f * dir), col);
    } else if (label == "GAME") { // stacked save slots
        for (int i = 0; i < 3; ++i)
            c.frame(m + glm::vec2(-r * 0.9f + float(i) * r * 0.2f, -r * 0.9f + float(i) * r * 0.45f), {r * 1.4f, r * 0.95f}, w, col);
    } else if (label == "HELP") { // a question mark in a ring
        c.ring(m, r * 0.95f, w, col);
        c.arc(m + glm::vec2(0.0f, -r * 0.2f), r * 0.3f, r * 0.3f + w, -3.1415927f, 0.6f, col, 10);
        c.line(m + glm::vec2(r * 0.25f, -r * 0.05f), m + glm::vec2(0.0f, r * 0.2f), w, col);
        c.line(m + glm::vec2(0.0f, r * 0.2f), m + glm::vec2(0.0f, r * 0.35f), w, col);
        c.disc(m + glm::vec2(0.0f, r * 0.6f), w * 0.8f, col);
    } else if (label == "SETTINGS") { // a cog
        c.ring(m, r * 0.55f, w * 1.4f, col);
        for (int i = 0; i < 8; ++i) {
            const float a = float(i) * 0.7853982f;
            const glm::vec2 d(std::cos(a), std::sin(a));
            c.line(m + d * r * 0.62f, m + d * r * 0.98f, w * 1.6f, col);
        }
    } else if (label == "CONTROLS") { // a pad
        c.frame(m + glm::vec2(-r, -r * 0.5f), {r * 2.0f, r * 1.1f}, w, col);
        c.rect(m + glm::vec2(-r * 0.7f, -r * 0.08f), {r * 0.5f, w}, col);
        c.rect(m + glm::vec2(-r * 0.54f, -r * 0.25f), {w, r * 0.5f}, col);
        c.disc(m + glm::vec2(r * 0.5f, -r * 0.1f), w * 0.9f, col);
        c.disc(m + glm::vec2(r * 0.25f, r * 0.15f), w * 0.9f, col);
    } else if (label == "ACCESSIBILITY") { // a figure in a circle
        c.ring(m, r * 0.95f, w, col);
        c.disc(m + glm::vec2(0.0f, -r * 0.45f), w * 1.2f, col);
        c.line(m + glm::vec2(-r * 0.5f, -r * 0.15f), m + glm::vec2(r * 0.5f, -r * 0.15f), w, col);
        c.line(m + glm::vec2(0.0f, -r * 0.15f), m + glm::vec2(0.0f, r * 0.2f), w, col);
        c.line(m + glm::vec2(0.0f, r * 0.2f), m + glm::vec2(-r * 0.3f, r * 0.62f), w, col);
        c.line(m + glm::vec2(0.0f, r * 0.2f), m + glm::vec2(r * 0.3f, r * 0.62f), w, col);
    } else { // quit: a door with an arrow out
        c.frame(m + glm::vec2(-r * 0.9f, -r), {r * 1.1f, r * 2.0f}, w, col);
        c.line(m + glm::vec2(-r * 0.1f, 0.0f), m + glm::vec2(r, 0.0f), w, col);
        c.triangle(m + glm::vec2(r * 1.05f, 0.0f), m + glm::vec2(r * 0.6f, -r * 0.35f), m + glm::vec2(r * 0.6f, r * 0.35f), col);
    }
}
} // namespace

void FrontEnd::drawPause(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    // Over the live world, heavily blurred (the renderer's backdrop): a dark
    // column down the left holds everything, the rest of the world shows through.
    const bool hc = m_settings.highContrast;
    const float appear = m_settings.reduceMotion ? 1.0f : ease(m_time / 0.3f);
    c.rect({0, 0}, size, Rgba::black(hc ? 0.6f : 0.12f));
    drawBackdropShade(c, size, s);
    const float colW = 560.0f * s;
    const float slideIn = (1.0f - appear) * 40.0f * s;
    c.rect({0, 0}, {colW - slideIn, size.y}, Rgba{0.05f, 0.055f, 0.075f, (hc ? 0.95f : 0.80f) * appear});
    c.horizontalGradient({colW - slideIn, 0}, {140.0f * s, size.y}, Rgba{0.05f, 0.055f, 0.075f, (hc ? 0.95f : 0.80f) * appear},
                         Rgba{0.05f, 0.055f, 0.075f, 0.0f});

    // The wordmark, then where you are.
    LogoStyle ls;
    ls.height = 58.0f * s;
    ls.position = {72.0f * s - slideIn, 112.0f * s};
    ls.tagline = false;
    drawLogo(c, ls);
    if (!m_location.empty()) {
        c.setFont(textFont());
        c.text(m_location, {76.0f * s - slideIn, 176.0f * s}, 20.0f * s, theme::text(0.7f * appear));
    }

    // The rows: title case with an icon; the selected one sits on a white bar fading to the right.
    const std::vector<Entry>& list = m_pauseGame ? m_pauseGameEntries : m_pauseEntries;
    size_t& sel = m_pauseGame ? m_pauseGameSel : m_pauseSel;
    const float top = 268.0f * s, rowH = 64.0f * s, x0 = 56.0f * s - slideIn;
    const auto titleCase = [](const std::string& up) {
        std::string t = up;
        bool start = true;
        for (char& ch : t) {
            ch = start ? ch : char(std::tolower(static_cast<unsigned char>(ch)));
            start = ch == ' ';
        }
        return t;
    };
    c.setFont(textFont());
    if (m_pauseGame) {
        // Where you came from, above the list.
        c.text("GAME", {x0 + 20.0f * s, top - 26.0f * s}, 16.0f * s, theme::text(0.55f * appear));
        c.rect({x0 + 20.0f * s, top - 18.0f * s}, {colW - 140.0f * s, 1.0f * s}, theme::text(0.2f * appear));
    }
    const float barGrow = m_settings.reduceMotion ? 1.0f : ease(std::min(1.0f, m_selAnim * 1.6f));
    for (size_t i = 0; i < list.size(); ++i) {
        const Entry& e = list[i];
        const float stagger = m_settings.reduceMotion ? 1.0f : ease((m_time - float(i) * 0.035f) / 0.3f);
        const float y = top + float(i) * rowH;
        const float x = x0 - (1.0f - stagger) * 30.0f * s;
        const bool on = i == sel;
        if (on) {
            const float w = (colW + 60.0f * s) * (0.35f + 0.65f * barGrow);
            c.horizontalGradient({x, y}, {w, rowH - 8.0f * s}, Rgba::white((hc ? 1.0f : 0.95f) * stagger), Rgba::white(0.0f));
        }
        const Rgba ink = on ? Rgba{0.07f, 0.07f, 0.09f, stagger} : theme::text((hc ? 1.0f : 0.86f) * stagger);
        pauseIcon(c, e.label, {x + 40.0f * s, y + (rowH - 8.0f * s) * 0.5f}, 12.0f * s, on ? ink : ink.withAlpha(0.7f * stagger));
        const float textY = y + (rowH - 8.0f * s) * 0.5f + c.capHeight(30.0f * s) * 0.5f;
        const float w = c.text(titleCase(e.label), {x + 76.0f * s, textY}, 30.0f * s, ink);
        if (!e.tag.empty())
            c.text(e.tag, {x + 76.0f * s + w + 14.0f * s, textY - 2.0f * s}, 13.0f * s,
                   on ? Rgba{0.6f, 0.08f, 0.1f, stagger} : theme::gold(0.8f * stagger));
        // A chevron on rows that open more.
        if (e.label == "GAME" && !m_pauseGame) {
            const glm::vec2 ch(colW - 86.0f * s, y + (rowH - 8.0f * s) * 0.5f);
            c.line(ch + glm::vec2(-4.0f, -7.0f) * s, ch + glm::vec2(3.0f, 0.0f) * s, 2.5f * s, ink);
            c.line(ch + glm::vec2(3.0f, 0.0f) * s, ch + glm::vec2(-4.0f, 7.0f) * s, 2.5f * s, ink);
        }
    }

    // Top right: the mission in progress.
    if (!m_mission.title.empty()) {
        const float r = size.x - 72.0f * s;
        float y = 104.0f * s;
        c.setFont(textFont());
        if (!m_mission.heading.empty()) {
            c.shadowedText(m_mission.heading, {r, y}, 17.0f * s, theme::text(0.65f * appear), TextAlign::Right);
            y += 46.0f * s;
        }
        c.setFont(theme::kTitleFont);
        c.shadowedText(m_mission.title, {r, y}, 46.0f * s, theme::text(appear), TextAlign::Right);
        y += 32.0f * s;
        c.setFont(textFont());
        if (!m_mission.objective.empty()) {
            c.shadowedText(m_mission.objective, {r, y}, 19.0f * s, theme::text(0.8f * appear), TextAlign::Right);
            y += 40.0f * s;
        }
        if (m_mission.restart) {
            const std::string key = m_in.usingPad ? "Y" : "R";
            const float lw = c.textWidth("Restart Mission", 19.0f * s);
            c.shadowedText("Restart Mission", {r, y}, 19.0f * s, theme::text(0.9f * appear), TextAlign::Right);
            const float kw = std::max(26.0f * s, c.textWidth(key, 14.0f * s) + 14.0f * s);
            const glm::vec2 kp(r - lw - 12.0f * s - kw, y - 18.0f * s);
            c.frame(kp, {kw, 24.0f * s}, 1.5f * s, theme::text(0.75f * appear));
            c.text(key, kp + glm::vec2(kw * 0.5f, 17.0f * s), 14.0f * s, theme::text(appear), TextAlign::Center);
        }
    }

    // Mouse.
    for (size_t i = 0; i < list.size(); ++i) {
        const float y = top + float(i) * rowH;
        if (m_in.pointer.x > 0.0f && m_in.pointer.x < colW && m_in.pointer.y > y && m_in.pointer.y < y + rowH) {
            if (m_in.pointerMoved && sel != i) {
                sel = i;
                m_selAnim = 0.0f;
                m_sound.play(UiSound::Move);
                say(list[i].label);
            }
            if (m_in.click) {
                sel = i;
                m_sound.play(UiSound::Confirm);
                // Copy: GAME swaps the list being drawn.
                auto action = list[i].action;
                if (action)
                    action();
                return;
            }
        }
    }
    if (m_in.usingPad)
        drawFooter(c, size, s, {{"A", "Select"}, {"B", m_pauseGame ? "Back" : "Resume"}});
    else
        drawFooter(c, size, s, {{"ENTER", "Select"}, {"ESC", m_pauseGame ? "Back" : "Resume"}, {"~", "Dev menu (in game)"}});
}

void FrontEnd::uploadSavePicture(redline::Renderer& renderer)
{
    // One picture at a time in the overlay's picture image (the phone's photos
    // use it too: it rebuilds its own when it next shows them).
    const std::string want = !m_jobsList && m_saveSel < m_savePictures.size() ? m_savePictures[m_saveSel] : std::string();
    if (want.empty() || want == m_pictureShown)
        return;
    m_pictureShown = want;
    const redline::image::Rgba pic = redline::image::read(want);
    m_hasPicture = !pic.empty();
    if (!m_hasPicture)
        return;
    const redline::image::Rgba fitted = redline::image::fit(pic, 512, 288);
    renderer.setOverlayPictures(fitted.width, fitted.height, fitted.pixels);
    if (m_hooks.picturesTaken)
        m_hooks.picturesTaken();
}

void FrontEnd::drawSaves(redline::OverlayCanvas& c, glm::vec2 size, float s)
{
    c.rect({0, 0}, size, Rgba::black(m_settings.highContrast ? 0.8f : 0.5f));
    c.setFont(theme::kTitleFont);
    c.shadowedText(m_jobsList ? "JOBS" : m_saving ? "SAVE GAME" : "LOAD GAME", {120.0f * s, 200.0f * s}, 96.0f * s, theme::text());
    c.rect({124.0f * s, 222.0f * s}, {110.0f * s, 6.0f * s}, theme::red());
    c.setFont(textFont());
    c.shadowedText(m_jobsList ? "Gig apps on Teo's phone. Pick one and the job starts right away."
                   : m_saving ? "Pick a slot. The autosaves keep themselves up to date; F11 quicksaves anywhere you can save."
                            : "Pick a save to carry on from.",
                   {124.0f * s, 268.0f * s}, 22.0f * s, theme::text(0.85f));
    // Autosaves, quicksave and twelve slots don't fit on one screen: show a
    // window of rows that follows the selection.
    const float rowH = 44.0f * s * 1.38f;
    const size_t fits = size_t(std::max(3.0f, std::floor((size.y - 400.0f * s - 140.0f * s) / rowH) + 1.0f));
    const size_t count = m_saveEntries.size();
    if (count <= fits) {
        m_saveFirst = 0;
    } else {
        if (m_saveSel < m_saveFirst)
            m_saveFirst = m_saveSel;
        if (m_saveSel >= m_saveFirst + fits)
            m_saveFirst = m_saveSel + 1 - fits;
        m_saveFirst = std::min(m_saveFirst, count - fits);
    }
    const size_t shown = std::min(fits, count - std::min(m_saveFirst, count));
    std::vector<Entry> window(m_saveEntries.begin() + long(m_saveFirst), m_saveEntries.begin() + long(m_saveFirst + shown));
    size_t sel = m_saveSel - std::min(m_saveSel, m_saveFirst);
    drawMenu(c, size, s, window, sel, {150.0f * s, 400.0f * s}, 44.0f * s);
    if (pointerMenu(window, sel, 400.0f * s, 44.0f * s, s))
        return; // a row was clicked: its action may have rebuilt the list
    m_saveSel = m_saveFirst + std::min(sel, shown ? shown - 1 : 0);
    c.setFont(textFont());
    if (m_saveFirst > 0)
        c.shadowedText("MORE ABOVE", {150.0f * s, 400.0f * s - rowH * 0.95f}, 17.0f * s, theme::text(0.55f));
    if (m_saveFirst + shown < count)
        c.shadowedText(std::to_string(count - m_saveFirst - shown) + " MORE BELOW", {150.0f * s, 400.0f * s + rowH * float(shown) - 6.0f * s},
                       17.0f * s, theme::text(0.55f));
    // The selected save's picture: the moment it was saved.
    if (!m_jobsList && m_hasPicture && m_saveSel < m_savePictures.size() && m_savePictures[m_saveSel] == m_pictureShown) {
        const float w = std::min(size.x * 0.36f, 760.0f * s), h = w * 9.0f / 16.0f;
        const glm::vec2 at(size.x - 110.0f * s - w, 330.0f * s);
        c.rect(at - glm::vec2(4.0f * s), glm::vec2(w, h) + glm::vec2(8.0f * s), Rgba::black(0.55f));
        c.picture(at, {w, h}, {0.0f, 0.0f}, {1.0f, 1.0f});
        c.rect({at.x, at.y + h + 4.0f * s}, {w, 5.0f * s}, theme::red());
        c.setFont(theme::kTitleFont);
        c.shadowedText(m_saveEntries[m_saveSel].label, {at.x, at.y + h + 56.0f * s}, 44.0f * s, theme::text());
        c.setFont(textFont());
        c.shadowedText(m_saveEntries[m_saveSel].tag, {at.x, at.y + h + 88.0f * s}, 19.0f * s, theme::text(0.8f));
    }
    const bool canDelete = !m_jobsList && m_saveSel < m_saveDelete.size() && m_saveDelete[m_saveSel];
    if (m_in.usingPad)
        drawFooter(c, size, s, canDelete ? std::vector<std::pair<std::string, std::string>>{{"A", "Select"}, {"X", "Delete"}, {"B", "Back"}}
                                         : std::vector<std::pair<std::string, std::string>>{{"A", "Select"}, {"B", "Back"}});
    else
        drawFooter(c, size, s, canDelete ? std::vector<std::pair<std::string, std::string>>{{"ENTER", "Select"}, {"DEL", "Delete"}, {"ESC", "Back"}}
                                         : std::vector<std::pair<std::string, std::string>>{{"ENTER", "Select"}, {"ESC", "Back"}});
}

void FrontEnd::draw(redline::Renderer& renderer, glm::ivec2 isize, bool hudDrawn)
{
    if (!m_fontsReady)
        return;
    redline::OverlayCanvas& c = m_canvas;
    if (hudDrawn)
        c.append(renderer.overlay);
    else
        c.begin(renderer.overlay);
    const glm::vec2 size(isize);
    const float s = scale(isize);
    c.setFont(theme::kTitleFont);

    // In game: subtitles, captions, the stats corner, the dev menu.
    if (m_inGame) {
        if (m_screen == Screen::Playing || m_screen == Screen::Pause)
            m_captions.draw(c, isize, m_settings, s);
        m_dev.drawStats(c, isize, s, textFont());
        if (m_screen == Screen::Playing)
            m_dev.draw(c, isize, s, textFont());
    }
    // Title backdrop fade at its cuts.
    if (showsTitle() && m_screen != Screen::Intro)
        c.rect({0, 0}, size, Rgba::black(m_title->fade()));

    switch (m_screen) {
    case Screen::Intro: drawIntro(c, size, s); break;
    case Screen::Title: {
        drawBackdropShade(c, size, s);
        c.verticalGradient({0, size.y * 0.3f}, {size.x, size.y * 0.4f}, Rgba::black(0.0f), Rgba::black(0.0f));
        drawLogoAndTitle(c, size, s);
        const float pulse = m_settings.reduceMotion ? 1.0f : 0.55f + 0.45f * std::sin(m_clock * 3.0f);
        c.setFont(theme::kTitleFont);
        c.shadowedText(m_in.usingPad ? "PRESS ANY BUTTON" : "PRESS ANY KEY", {size.x * 0.5f, size.y * 0.78f}, 34.0f * s,
                       theme::text(pulse * std::min(1.0f, m_time / 0.8f)), TextAlign::Center);
        c.setFont(textFont());
        c.shadowedText(m_title->shotName(), {size.x - 60.0f * s, size.y - 46.0f * s}, 19.0f * s, theme::text(0.7f), TextAlign::Right);
        c.shadowedText("EARLY BUILD - NOT FINAL", {60.0f * s, size.y - 46.0f * s}, 17.0f * s, theme::text(0.45f));
        break;
    }
    case Screen::MainMenu: {
        drawBackdropShade(c, size, s);
        drawLogoAndTitle(c, size, s);
        drawMenu(c, size, s, m_mainEntries, m_mainSel, {150.0f * s, 420.0f * s}, 50.0f * s);
        // Mouse.
        const float rowH = 50.0f * s * 1.38f;
        for (size_t i = 0; i < m_mainEntries.size(); ++i) {
            const float y = 420.0f * s + float(i) * rowH;
            if (m_in.pointer.x > 100.0f * s && m_in.pointer.x < 700.0f * s && m_in.pointer.y > y - 50.0f * s && m_in.pointer.y < y + rowH - 50.0f * s) {
                if (m_in.pointerMoved && m_mainSel != i) {
                    m_mainSel = i;
                    m_selAnim = 0.0f;
                    m_sound.play(UiSound::Move);
                    say(m_mainEntries[i].label);
                }
                if (m_in.click && m_fadeDir == 0.0f) {
                    m_mainSel = i;
                    if (m_mainEntries[i].enabled) {
                        if (m_mainEntries[i].label != "FREE ROAM")
                            m_sound.play(UiSound::Confirm);
                        m_mainEntries[i].action();
                    } else {
                        m_sound.play(UiSound::Error);
                    }
                    break;
                }
            }
        }
        c.setFont(textFont());
        c.shadowedText(m_title->shotName(), {size.x - 60.0f * s, size.y - 46.0f * s}, 19.0f * s, theme::text(0.7f), TextAlign::Right);
        if (m_in.usingPad)
            drawFooter(c, size, s, {{"A", "Select"}, {"B", "Back"}});
        else
            drawFooter(c, size, s, {{"ENTER", "Select"}, {"ESC", "Back"}});
        break;
    }
    case Screen::Settings: drawSettings(c, size, s); break;
    case Screen::Credits: drawCredits(c, size, s); break;
    case Screen::Confirm:
        if (!m_inGame) {
            drawBackdropShade(c, size, s);
            drawLogoAndTitle(c, size, s);
        }
        drawConfirm(c, size, s);
        break;
    case Screen::Pause: drawPause(c, size, s); break;
    case Screen::Saves:
        if (!m_inGame) {
            drawBackdropShade(c, size, s);
        }
        uploadSavePicture(renderer);
        drawSaves(c, size, s);
        break;
    case Screen::Playing: break;
    }
    // A note in the corner.
    if (m_toastTime > 0.0f) {
        c.setFont(theme::kTitleFont);
        const float a = std::min(1.0f, m_toastTime / 0.4f);
        const float w = c.textWidth(m_toast, 26.0f * s) + 40.0f * s;
        const glm::vec2 p{size.x - w - 40.0f * s, 40.0f * s};
        c.rect(p, {w, 46.0f * s}, theme::panel(0.9f * a));
        c.rect(p, {5.0f * s, 46.0f * s}, theme::red(a));
        c.text(m_toast, {p.x + 22.0f * s, p.y + 33.0f * s}, 26.0f * s, theme::text(a));
    }
    if (m_fade > 0.0f)
        c.rect({0, 0}, size, Rgba::black(m_fade));
    c.setFont(theme::kTitleFont);
}

} // namespace sandbox::ui
