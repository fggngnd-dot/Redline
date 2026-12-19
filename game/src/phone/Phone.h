#pragma once
// Teo's phone, a Plumm Ego running PlummOS: the rules, with no drawing (that
// is PhoneView). Plan and research: the "Teo's phone" doc.
//
//   * Up arrow (D-pad up) takes it out of his pocket; Backspace (B) on the home
//     screen puts it back. He holds it while walking, running or driving, but
//     not while sprinting, jumping, aiming or fighting: any of those puts it away.
//   * Phone app: contacts unlock as Teo meets people (story flags); calls in
//     and out, with lines spoken by the cast's voices through a phone filter.
//     Every call can be declined. A call never rings during a cutscene, a
//     conversation, a fight or a chase: it waits. A contact calls at most once
//     every few game hours.
//   * Emergency: 911 for police, an ambulance or the fire department. Real
//     units come (EmergencyServices::phoneCall). Teo's number is traced, unlike
//     a payphone: crying wolf from it gets you a star.
//   * Yapp: text threads; replies picked from two or three options.
//   * Settings: ringtone, notification sound, silent (vibrate), wallpaper, text
//     size, do not disturb.
//   * Signal bars from where Teo is: full in town, weak in the mountains, out on
//     the lake or underground. No signal: calls fail.
//
// Stepped once a frame with the game clock. Everything that needs the rest of
// the game (sounds, voices, 911, saves) goes out through PhoneOutput.

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::phone {

enum class Screen : uint8_t { Home, Contacts, Call, Emergency, Messages, Thread, Settings, App, Count };

// A row on a page of an app another part of the game runs (PhoneApp).
struct AppRow {
    std::string title;   // the big line
    std::string detail;  // a small line under it ("" none)
    std::string right;   // right-aligned on the title line (a price, a count)
    uint32_t color = 0;  // a dot on the left, 0xRRGGBB (0: none)
    bool header = false; // a section heading: drawn small, skipped by the cursor
};

// An app the rest of the game runs (the empire's Zellout and Chased Bank, the
// heists' crew app...): the phone puts its icon on the home screen, draws its
// pages as lists and hands it the keys. Register with Phone::addApp.
class PhoneApp {
public:
    virtual ~PhoneApp() = default;
    virtual const char* name() const = 0;   // under the icon
    virtual uint32_t color() const = 0;     // icon colour, 0xRRGGBB
    virtual const char* glyph() const = 0;  // one or two letters on the icon
    virtual int badge() const { return 0; } // a red count on the icon
    virtual std::string title() const = 0;  // the page's heading
    virtual void rows(std::vector<AppRow>& out) const = 0;
    virtual std::string footer() const { return {}; } // a line pinned to the bottom (balances)
    virtual void opened() {}                     // brought up from the home screen
    virtual void select(int row) = 0;            // Enter / A on a row
    virtual void side(int /*row*/, int /*dir*/) {} // left / right on a row
    virtual bool back() = 0;                     // true: handled (went up a page); false: close the app
};

// One app on the home screen.
struct AppInfo {
    const char* name;   // shown under the icon
    Screen screen;      // where it opens
    uint32_t color;     // icon colour, 0xRRGGBB
    const char* glyph;  // one or two letters drawn on the icon
};
const std::vector<AppInfo>& apps();

// Something said on a call: who (contact id, or "teo") and the words.
struct CallLine {
    std::string who;
    std::string text;
};

// A person (or a service) in the contacts.
struct Contact {
    std::string id;       // "roz", "ma", "911"
    std::string name;     // as shown
    std::string number;   // a Shy Town number, (312) 555-xxxx style but our own exchange
    int voice = 0;        // MissionVoice voice
    std::string unlock;   // story flag that adds them ("" = always there)
    bool service = false; // 911, a tow truck: no small talk, can't be texted
    uint32_t color = 0x808080;
};

struct Message {
    bool fromTeo = false;
    std::string text;
    float time = 0.0f; // game seconds
};

struct Thread {
    std::string contact;
    std::vector<Message> messages;
    std::vector<std::string> replies; // what Teo can answer now ([] = nothing to answer)
    int unread = 0;
};

// A banner at the top of the screen (even with the phone away).
// A text that arrives a little later (a reply being typed).
struct QueuedText {
    std::string contact, text;
    std::vector<std::string> replies;
    float at = 0.0f; // game seconds
};

struct Notification {
    std::string title, text;
    float at = 0.0f; // real seconds it appeared (PhoneView fades it)
};

enum class CallState : uint8_t { None, Ringing, Dialing, Talking, Ended };

struct Call {
    CallState state = CallState::None;
    bool incoming = false;
    std::string contact;
    std::vector<CallLine> lines; // the conversation, in order
    size_t next = 0;             // next line to say
    float timer = 0.0f;          // seconds in this state / until the next line
    std::string endText;         // shown once it's over ("Call ended", "No answer")
    int emergency = 0;           // 911: 1 police, 2 ambulance, 3 fire (0: not 911)
};

struct PhoneSettings {
    int ringtone = 0;       // ringtones()
    int notifySound = 0;    // notifySounds()
    bool silent = false;    // vibrate instead of ringing
    int wallpaper = 0;      // wallpapers()
    int textSize = 0;       // 0 normal, 1 large
    bool doNotDisturb = false;
};
struct SoundChoice {
    const char* name;
    const char* sound;  // assets/sounds name
    float period;       // ringtones: seconds between the starts of two rings
};
const std::vector<SoundChoice>& ringtones();
const std::vector<SoundChoice>& notifySounds();
struct Wallpaper {
    const char* name;
    uint32_t top, bottom; // 0xRRGGBB gradient
};
const std::vector<Wallpaper>& wallpapers();

// What the game tells the phone each frame.
struct PhoneContext {
    float time = 0.0f;       // game seconds (any clock that only moves forward)
    float hour = 12.0f;      // time of day 0..24
    std::string date;        // "Oct 17", for the lock screen (empty: not shown)
    bool onFoot = true;
    bool driving = false;
    bool canHold = true;     // false: sprinting, jumping, aiming, fighting, ragdoll, swimming...
    bool busy = false;       // a cutscene, mission talk, a menu: calls wait, nothing rings
    bool danger = false;     // a fight, a chase, shots: calls wait
    int wanted = 0;          // stars
    int signal = 4;          // bars 0..4 (signalBars in PhoneWorld.h)
    bool voiceBusy = false;  // a voice line is still being said (the next waits)
    std::function<bool(const std::string&)> storyFlag; // unlocks (null: none set)
};

// What the player pressed (PhoneView reads the keys and pad).
struct PhoneInput {
    bool toggle = false;     // take it out (Up arrow / D-pad up)
    bool up = false, down = false, left = false, right = false;
    bool select = false;     // Enter / A: open, answer, send
    bool back = false;       // Backspace / B: back, decline, hang up, put away
    bool forceAway = false;  // combat or a fall: straight into the pocket
};

// Sounds the phone makes this frame (PhoneView plays them).
enum class PhoneSound : uint8_t { Ring, Vibrate, Notify, Tap, Pocket, Lock };

struct PhoneOutput {
    std::vector<PhoneSound> sounds;
    std::vector<CallLine> say;   // lines to speak now (in order)
    int call911 = 0;             // 1 police, 2 ambulance, 3 fire: ring EmergencyServices now
    bool stopVoice = false;      // a call was cut off: stop what's being said
};

class Phone {
public:
    Phone();

    // ---- In the hand ----
    bool out() const { return m_raise > 0.0f || m_up; } // in the hand (or on its way)
    bool up() const { return m_up; }                    // wanted out (raising or held)
    float raise() const { return m_raise; }             // 0 pocket .. 1 held up to the face
    bool onCall() const { return m_call.state == CallState::Talking || m_call.state == CallState::Dialing; }
    bool ringing() const { return m_call.state == CallState::Ringing; }
    // While the phone is up, the arrows, Enter and Backspace belong to it.
    bool takesInput() const { return m_up; }

    // ---- Screens ----
    Screen screen() const { return m_screen; }
    // Apps the rest of the game runs (after the built-in ones on the home screen).
    void addApp(PhoneApp* app) { m_extraApps.push_back(app); }
    const std::vector<PhoneApp*>& extraApps() const { return m_extraApps; }
    PhoneApp* openApp() const { return m_screen == Screen::App && m_app < m_extraApps.size() ? m_extraApps[m_app] : nullptr; }
    // Opens an app by name (checks, screenshots, a notification's tap).
    bool openAppByName(const std::string& name);
    int cursor() const { return m_cursor; }
    const std::string& openThread() const { return m_thread; }
    const Call& call() const { return m_call; }

    // ---- People and messages ----
    const std::vector<Contact>& contacts() const { return m_contacts; }
    std::vector<const Contact*> knownContacts(const PhoneContext& ctx) const; // in the contacts list (unlocked)
    const Contact* contact(const std::string& id) const;
    const std::vector<Thread>& threads() const { return m_threads; }
    const Thread* thread(const std::string& contact) const;
    int unreadTexts() const;
    int missedCalls() const { return m_missed; }
    const std::vector<Notification>& notifications() const { return m_notes; }

    PhoneSettings settings;

    // Battery, 0..1: the screen drains it, a car charger fills it. It never quite dies
    // (a warning at 20%), so a call for help always goes through.
    float battery() const { return m_battery; }
    bool charging() const { return m_charging; }
    void setBatteryForTest(float b) { m_battery = b; }

    // ---- From the game ----
    // A text arrives (notification, sound, badge). `replies`: what Teo can say back.
    void receiveText(const std::string& contact, const std::string& text, const std::vector<std::string>& replies = {});
    // Someone calls (held while Teo is busy). False if a call is already waiting.
    bool incomingCall(const std::string& contact, const std::vector<CallLine>& lines);
    // Shows a banner (with the notification sound unless `quiet`).
    void notify(const std::string& title, const std::string& text, bool quiet = false);
    // A text that arrives at game time `at`.
    void queueText(const std::string& contact, const std::string& text, const std::vector<std::string>& replies, float at)
    {
        m_queued.push_back({contact, text, replies, at});
    }
    // What 911 answered (EmergencyServices::phoneCall's text), said by the operator.
    void emergencyAnswer(const std::string& text);

    void step(const PhoneInput& input, const PhoneContext& ctx, float dt, PhoneOutput& out);

    // Calls from contacts every so often (off: only what the game sends).
    bool ambientCalls = true;
    // Seconds of game time between two calls from the same contact (3 game hours at 120 s an hour).
    float callCooldown = 360.0f;

    // ---- Saving (lines in the places' save file: "phone ...") ----
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

    // For checks and screenshot runs: opens a screen by name (home, contacts, 911,
    // yapp, thread = the first thread, settings), or dials 911 (1 police, 2 ambulance, 3 fire).
    void showForTest(const std::string& name);
    void dialForTest911(int kind, const PhoneContext& ctx);
    // For checks and the dev menu: the next call happens now.
    void forceAmbientCall() { m_nextAmbient = 0.0f; }
    float realTime() const { return m_clock; }

private:
    void stepCall(const PhoneInput& input, const PhoneContext& ctx, float dt, PhoneOutput& out);
    void stepScreens(const PhoneInput& input, const PhoneContext& ctx, PhoneOutput& out);
    void stepAmbient(const PhoneContext& ctx, PhoneOutput& out);
    void stepBattery(const PhoneContext& ctx, float dt);
    void watchWorld(const PhoneContext& ctx);
    void dial(const Contact& c, const PhoneContext& ctx, PhoneOutput& out);
    void dial911(int kind, const PhoneContext& ctx, PhoneOutput& out);
    void endCall(const std::string& text, PhoneOutput& out);
    void putAway(PhoneOutput& out);
    void open(Screen s);
    Thread& threadFor(const std::string& contact);
    int itemCount(const PhoneContext& ctx) const;

    std::vector<Contact> m_contacts;
    std::vector<Thread> m_threads;
    std::vector<Notification> m_notes;
    Call m_call;
    Call m_held;              // an incoming call waiting for Teo to be free
    bool m_heldWaiting = false;
    bool m_up = false;
    float m_raise = 0.0f;
    Screen m_screen = Screen::Home;
    int m_cursor = 0;
    std::vector<int> m_backCursor; // cursor to restore on Back
    std::string m_thread;          // open Yapp thread
    int m_missed = 0;
    float m_clock = 0.0f;          // real seconds (banners)
    float m_battery = 0.86f;
    bool m_charging = false;
    bool m_warnedLow = false;
    float m_nextRing = 0.0f;
    float m_nextAmbient = 600.0f;  // game seconds
    float m_lastTime = -1.0f;
    std::vector<std::pair<std::string, float>> m_lastCalled; // contact -> game time of its last call
    uint32_t m_seed = 0x91e2u;
    int m_lastWanted = 0;
    float m_wantedSince = 0.0f;
    std::vector<QueuedText> m_queued;
    std::vector<PhoneApp*> m_extraApps;
    size_t m_app = 0;
};

// Seconds a line takes to say (for pacing calls when there's no voice).
float lineSeconds(const std::string& text);

} // namespace sandbox::phone
