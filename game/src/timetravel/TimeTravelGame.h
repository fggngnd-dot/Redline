#pragma once
// The time travel game on top of Redline's city: the time car and its dash,
// the keypad, looking through bins for fuel, and what a jump looks and sounds
// like. main.cpp owns the world and swaps it when update() says so (its own
// program, RedlineTimeTravel).
//
// One key does it all (T): in the car it opens the keypad, on foot it is held
// to take trash or a core, and held again by the car to load it.

#include "Simulation.h"
#include "StreetProps.h"
#include "World.h"
#include "story/StoryState.h"
#include "timetravel/HoverDrive.h"
#include "timetravel/Purse.h"
#include "timetravel/TimeCarParts.h"
#include "timetravel/Newspaper.h"
#include "timetravel/TimeCircuits.h"
#include "timetravel/TownDeeds.h"

#include <redline/Audio.h>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <redline/SoundBank.h>
#include <redline/Window.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::timetravel {

// Where a car that left from `from` comes out: the same spot, unless in that
// year something is built there; then the nearest lane of the nearest street,
// facing as close to `yaw` as the lane goes.
glm::vec3 arrivalSpot(const World& there, const glm::vec3& from, float& yaw);

// The kilos of trash in one of these when it's full (0: not a bin).
float trashIn(StreetPropKind kind);

class TimeTravelGame {
public:
    explicit TimeTravelGame(redline::audio::AudioDevice* audio); // null: silent
    void load(); // fonts and meshes (needs the renderer)

    TimeCircuits circuits;
    HoverDrive hover;
    Purse purse; // which year each of his dollars is from
    // The day a crowd first took the car for a flying saucer (YYYYMMDD; 0: not yet). The town remembers.
    int saucerDay = 0;
    HoverInput hoverInput; // the driver's hands, set every frame
    // Up on the thrusters or down onto the wheels (X), with the sound of it.
    void toggleHover();
    // Before each physics step.
    void step(Simulation& sim, float dt);
    uint32_t carId = 0;
    Date home; // the day a new game starts on
    void setAudio(redline::audio::AudioDevice* audio) { m_audio = audio; }
    // What he has changed in the town, and the paper that reports it (N).
    TownDeeds deeds;
    NewspaperView paper;
    FlagLookup flags; // the story's (set by main.cpp): events and sightings make the paper too
    // Before anything has happened: nothing changed, and this morning's paper in his pocket.
    void begin(const Date& start);
    // The world is this date's now, streets and all.
    void enterTown(Simulation& sim) { deeds.enter(sim, circuits.present); }
    // The dates, the fuel and what Teo is carrying, kept with the story's flags in a save.
    void save(story::StoryState& out) const;
    void restore(const story::StoryState& saved);
    static int carModel(); // its own (AEON), or a supercar standing in where that isn't in the catalogue

    int today() const; // YYYYMMDD, as Simulation::today has it

    // Puts the time car at the kerb near `near`.
    void placeCar(Simulation& sim, const glm::vec3& near);

    // The dash keypad takes the keyboard while it's up.
    bool keypadOpen() const { return m_keypad; }
    void openKeypad(bool open);
    void readKeypad(const redline::Window& window);
    // One key of the panel, from the keyboard or under the mouse ("key_7", "key_enter", "key_ampm", "key_up", "lever_jump").
    void tap(const std::string& key);
    // Leaning in to the panel while the keypad is up: where the eye is, and what it looks at.
    bool panelCamera(const Simulation& sim, glm::vec3& eye, glm::vec3& at) const;
    // The mouse on the panel: a line from the eye through the cursor.
    void clickPanel(const Simulation& sim, const glm::vec3& from, const glm::vec3& along);

    // One frame of play. `held`: the T key. True when the car jumps.
    bool update(Simulation& sim, float dt, bool held);
    // The world has changed round the car.
    void arrived(bool newCity);

    void draw(const Simulation& sim, const glm::vec3& eye, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const;
    void drawHud(const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

    // The car as it is this frame, without its body (main.cpp draws that like any car's). False: it has no
    // model of its own here, so its wheels need drawing too.
    bool drawParts(const Car& car, const glm::vec3& position, const glm::quat& rotation, const glm::vec4& paint, float blend,
                   float distance, std::vector<redline::MeshInstance>& out, bool open = false) const;

    float carriedKg() const { return m_carriedKg; }
    bool carryingCore() const { return m_carryingCore; }
    const std::string& prompt() const { return m_prompt; }
    // 1 = the screen is white (the moment of the jump), fading after it.
    float flash() const { return m_flash; }

private:
    void play(const char* name, float gain, float pitch = 1.0f);
    void playOneOf(const char* name, int takes, float gain);
    void sounds(const Car* car, float dt);
    void forage(Simulation& sim, float dt, bool held);
    void beSeen(Simulation& sim, const Car* car, float dt); // what the street makes of the car
    float m_arriving = 0.0f; // seconds the thunderclap of an arrival is still news
    int m_gapersBefore = 0;  // people who had reacted to it in the air when it last left the ground

    redline::audio::AudioDevice* m_audio = nullptr;
    redline::OverlayCanvas m_canvas;
    bool m_ready = false;
    TimeCarParts m_parts;
    float m_hatch = 0.0f; // the fuel lid: up while he's loading it
    glm::vec3 fuelPort(const Car& car) const; // where to stand to load it, world
    std::vector<std::unique_ptr<redline::Mesh>> m_bolts;
    std::unique_ptr<redline::Mesh> m_plume, m_core, m_nozzle; // flames 1 m long down -Z; the booster's bell
    std::shared_ptr<redline::audio::LoopVoice> m_burner, m_coils;

    bool m_keypad = false;
    float m_lean = 0.0f;  // 0 in his seat .. 1 leaning in to the panel
    float m_lever = 0.0f; // the priming handle, 0 back .. 1 thrown
    float m_carriedKg = 0.0f;
    bool m_carryingCore = false;
    std::string m_prompt, m_note;
    float m_noteTime = 0.0f;
    std::string m_bulletin;      // what has just changed, across the top of the screen
    float m_bulletinTime = 0.0f, m_readAgain = 0.0f;
    float m_hold = 0.0f;      // 0..1 of the way through taking or loading
    bool m_holdDone = false;  // let go before the next
    std::unordered_map<uint64_t, float> m_taken; // bin -> kilos gone from it, in this year
    float m_flash = 0.0f;
    float m_clock = 0.0f, m_sparkIn = 0.0f;
    uint32_t m_roll = 1;
};

} // namespace sandbox::timetravel
