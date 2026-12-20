#pragma once
// The HUD's pop-ups: small pieces that appear only when they have something
// to say and go away again on their own (measured from the reference footage;
// Redline's own look: dark glass panels with the red tick, our own colours).
//
//   Above the minimap, stacked from the map up:
//     * the vehicle card while you're in one: maker line, model line, and
//       status icons (lights, engine health), fading in with the minimap
//       and out the moment you get out;
//     * the GPS turn panel while a route is up and you're driving: an arrow
//       tile, "Turn left", and the distance counting down;
//     * location pills: the street each time you turn onto a new one (green
//       accent), the district, town or county at each border (dark, 3.5 s),
//       and the water you're on or in (blue, 3 s).
//   Right side: event text ("Engine damaged", "Crime reported"), 3.5 s.
//   Bottom right: status toasts (an icon, a title and one grey line, and a
//   progress ring for workouts), about 5 s each, up to three stacked.
//
// Anything in the game can raise a toast or an event:
//   popups.toast(hud::ToastIcon::Food, "Hungry", "Health recovers slowly until you eat");
//   popups.event("Engine damaged");
//
// The logic (LocationPills, nextTurn, ToastQueue) is pure and checked in
// tests/HudChecks.cpp; PopupView draws.

#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::hud {

// --- Location pills ---

enum class PillKind { Street, Area, Water };

class LocationPills {
public:
    // How long each kind stays up (seconds; the last 0.4 s fade).
    static constexpr float kStreetLife = 4.0f;
    static constexpr float kAreaLife = 3.5f;
    static constexpr float kWaterLife = 3.0f;
    // A name must hold this long before it shows (crossing a junction doesn't flash the cross street).
    static constexpr float kSettle = 0.6f;
    // Gone from a name for this long, coming back to it shows it again.
    static constexpr float kForget = 20.0f;

    struct Pill {
        PillKind kind = PillKind::Street;
        std::string text;
        float age = 0.0f, life = 4.0f;
        float alpha() const; // fades in over 0.25 s and out over the last 0.4 s
    };

    // Each frame: what's here now (any may be empty).
    void update(const std::string& street, const std::string& area, const std::string& water, float dt);
    // Shows all three again (getting out of a menu, a load, a teleport).
    void again();
    const std::vector<Pill>& pills() const { return m_pills; }

private:
    struct Track {
        std::string shown, candidate;
        float held = 0.0f;   // how long the candidate has been there
        float absent = 0.0f; // how long since `shown` was last here
    };
    void track(Track& t, PillKind kind, const std::string& now, float life, float dt);
    Track m_street, m_area, m_water;
    std::vector<Pill> m_pills; // newest last
};

// What water `p` (world x/z) is on or in, by name ("Lake Kaskaw", "Kessick
// River", a mountain lake's own name, "The Big Drink" for the open sea), or "".
std::string waterNameAt(const World& world, glm::vec2 p);

// --- GPS turn panel ---

enum class TurnKind { None, Continue, Left, Right, SharpLeft, SharpRight, TurnAround, Arrive };

struct TurnInstruction {
    TurnKind kind = TurnKind::None;
    float metres = 0.0f; // along the route to it
};

// The next instruction along a route (`route` starts where you are), given
// the way you're heading. Bends gentler than 30 degrees don't count; going
// the wrong way (route behind you) asks you to turn round.
TurnInstruction nextTurn(const std::vector<glm::vec2>& route, glm::vec2 heading);
const char* turnText(TurnKind k); // "Turn left"...
// "450 ft", "0.3 mi" (imperial) or "140 m", "1.2 km": rounded the way a satnav reads them.
std::string satnavDistance(float metres, bool metric);

// --- Toasts and event text ---

enum class ToastIcon { Info, Cardio, Strength, Swim, Food, Sleep, Health, Phone, Money, Unlock, Count };

class ToastQueue {
public:
    static constexpr float kToastLife = 5.0f;
    static constexpr float kEventLife = 3.5f;
    static constexpr size_t kMaxToasts = 3;
    static constexpr size_t kMaxEvents = 3;

    struct Toast {
        ToastIcon icon = ToastIcon::Info;
        std::string title, line;
        float progress = -1.0f; // 0..1: a ring round the icon (workouts); < 0 none
        float age = 0.0f, life = kToastLife;
        bool bad = false; // gains lost, a level gone: the ring goes red
        float alpha() const;
    };
    struct Event {
        std::string text;
        float age = 0.0f, life = kEventLife;
        float alpha() const;
    };

    // A toast with the same title already up is refreshed in place (its line and ring move on).
    void toast(ToastIcon icon, const std::string& title, const std::string& line, float progress = -1.0f,
               float seconds = kToastLife, bool bad = false);
    // The same text already up just restarts.
    void event(const std::string& text, float seconds = kEventLife);
    void step(float dt);
    void clear();
    const std::vector<Toast>& toasts() const { return m_toasts; }
    const std::vector<Event>& events() const { return m_events; }

private:
    std::vector<Toast> m_toasts; // oldest first
    std::vector<Event> m_events;
};

// --- Drawing ---

struct VehicleCard {
    bool show = false;
    std::string make, model;
    bool lights = false;   // headlights on
    float damage = 0.0f;   // 0 new .. 1 wrecked (the engine icon goes amber, then red)
    bool boat = false;
};

// What the pop-ups show this frame (main.cpp fills it in).
struct PopupFrame {
    VehicleCard vehicle;
    TurnInstruction turn;      // kind None: no panel
    bool metric = false;
    bool minimap = true;       // the minimap is up (the stack sits above it; else bottom left on its own)
};

class PopupView {
public:
    PopupView();
    void loadFont();

    LocationPills location;
    ToastQueue toasts;

    // Real seconds (pop-ups time out even while the world is slowed).
    void step(float dt);
    // Appends to renderer.overlay.
    void draw(const PopupFrame& f, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

private:
    void icon(ToastIcon which, glm::vec2 c, float r, redline::Rgba col);
    void turnArrow(TurnKind k, glm::vec2 c, float r, redline::Rgba col);

    redline::OverlayCanvas m_canvas;
    bool m_ready = false;
    float m_vehicleShown = 0.0f; // eased 0..1
    float m_turnShown = 0.0f;
    float m_dt = 0.0f;
    VehicleCard m_lastCard;      // kept to fade out the card after getting out
    TurnInstruction m_lastTurn;
};

} // namespace sandbox::hud
