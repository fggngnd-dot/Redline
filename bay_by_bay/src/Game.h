#pragma once
// Bay by Bay: a lot full of cars, all in the wrong place. Walk, find one, drive it home.
#include "Fleet.h"
#include "Lot.h"

#include <CarAudio.h>
#include <bikes/BikeAudio.h>
#include <redline/Overlay.h>
#include <redline/SoundBank.h>
#include <redline/Window.h>
#include <redline/physics/CharacterController.h>

#include <map>
#include <unordered_map>

namespace bay {

struct Options {
    bool fresh = false, mute = false, script = false;
    std::string savePath;
};

struct SignSheet {
    int layer = -1, asphalt = -1, concrete = -1, grass = -1;
    static SignSheet add(redline::TextureLibrary& t);
    static void cell(int i, glm::vec2& uv0, glm::vec2& uv1);
};

// What the player asks for this frame, from the keyboard, a gamepad or a test script.
struct Controls {
    float ahead = 0, side = 0; // -1..1 (side: + right)
    glm::vec2 look{0.0f};      // radians: x right, y up
    bool sprint = false, jump = false, handbrake = false, horn = false;
    bool use = false, teleport = false, highlight = false, valet = false;
    bool upgrades = false, map = false, view = false, flip = false, clock = false, back = false, help = false;
    float zoom = 0;
};

class Game {
public:
    Game(redline::Window& window, redline::Renderer& renderer, const SignSheet& sheet, Fleet& fleet, const Options& options);
    ~Game();
    void frame(float dt);
    bool quitting() const { return m_quit; }
    void save();
    bool command(const std::string& line); // for tests
    void hold(const Controls& c) { m_scripted = c; }

private:
    struct Car {
        int model = -1, section = -1;
        glm::vec3 at{0.0f};
        float yaw = 0.0f;
        int bay = -1; // parked there for good
        JPH::BodyID body;
    };
    enum class Mode { Walk, Drive, Valet };
    enum class Panel { None, Upgrades, Map, Pause, Help, Won };
    enum class Fit { None, Wrong, Locked, Outside, Inside };
    struct Note { std::string text; redline::Rgba color; float age = 0; };

    Model& model(const Car& c) { return m_fleet.models()[size_t(c.model)]; }
    Section& section(const Car& c) { return m_lot.sections[size_t(c.section)]; }
    bool open(int section) const { return m_lot.sections[size_t(section)].opensAt <= m_parked || m_lot.sections[size_t(section)].parked > 0; }
    Box boxOf(const Car& c) const;
    int parkedGoal() const { return int(m_cars.size()); }

    void newLot();
    bool load();
    void buildWorld();
    void solid(int car);
    void unsolid(int car);
    Controls read(float dt);
    void step(float dt);
    void walk(const Controls& c, float dt);
    void drive(const Controls& c, float dt);
    // What is being driven or ridden, whichever it is.
    struct Motion {
        glm::vec3 at{0.0f}, velocity{0.0f};
        glm::quat turn{1, 0, 0, 0};
        float ahead = 0; // m/s along its nose
    };
    Motion motion() const;
    void putDown(const glm::vec3& at, float yaw); // the ridden one, upright and still
    void endRide();
    void ride(const Controls& c, float dt);
    void afterDriving(const Controls& c, float dt);
    void drawRidden(const Model& m, bool night);
    void enter(int car);
    void leave(bool parkedNow);
    glm::vec3 besideCar(const Car& c) const;
    Fit fitOf(const Box& car, int section, int& bay) const;
    void park(int car, int bay, bool byHand);
    int nearestUnparked(int section, const glm::vec3& from) const;
    void teleport();
    void highlight();
    void valet();
    void buy(int what);
    int price(int what) const;
    bool allMaxed() const { return m_speed == 10 && m_jumpTo == 10 && m_glowUp == 10; }
    float speedLimit() const { return 25.0f + 5.0f * float(m_speed); } // km/h
    float teleportWait() const { return 60.0f - 5.0f * float(m_jumpTo); }
    float glowWait() const { return 60.0f - 4.0f * float(m_glowUp); }
    float glowTime() const { return 5.0f + 1.5f * float(m_glowUp); }
    void note(const std::string& text, redline::Rgba color);
    void camera(const Controls& c, float dt);
    void sounds(const Controls& c, float dt);
    void play(const std::string& clip, float gain = 0.6f, float pitch = 1.0f);

    void draw(float dt);
    void hud();
    void upgradesPanel();
    void mapPanel();
    void menuPanel();
    bool button(glm::vec2 at, glm::vec2 size, const std::string& text, redline::Rgba color, bool enabled = true);
    bool onScreen(const glm::vec3& p, glm::vec2& px) const;
    void setPanel(Panel p);

    redline::Window& m_window;
    redline::Renderer& m_renderer;
    SignSheet m_sheet;
    Fleet& m_fleet;
    Options m_options;
    Controls m_scripted;

    Lot m_lot;
    std::vector<Car> m_cars;
    std::unordered_map<uint32_t, int> m_byBody;
    std::unique_ptr<redline::physics::PhysicsWorld> m_world;
    std::unique_ptr<redline::physics::CharacterController> m_feet;
    std::unique_ptr<redline::physics::Vehicle> m_vehicle;
    std::unique_ptr<sandbox::bikes::BikeSystem> m_bikes;
    sandbox::bikes::Bike* m_bike = nullptr; // the motorbike being ridden
    float m_bars = 0;  // where its bars are turned to, -1..1
    float m_leaned = 0; // (for tests: the farthest it has leaned)
    int m_rescues = 0; // times one was stood back up after a hit

    Mode m_mode = Mode::Walk;
    Panel m_panel = Panel::None;
    bool m_quit = false, m_asked = false, m_click = false;
    int m_parked = 0, m_points = 0;
    int m_speed = 0, m_jumpTo = 0, m_glowUp = 0;
    bool m_sprint = false, m_jump = false;
    int m_driving = -1, m_looking = -1, m_focus = -1;
    Fit m_fit = Fit::None;
    int m_fitBay = -1;
    float m_still = 0, m_valetTime = 0;
    glm::vec3 m_valetFrom{0.0f};
    float m_valetYaw = 0;
    int m_valetBay = -1;
    float m_teleportIn = 0, m_glowIn = 0, m_valetIn = 0, m_glowLeft = 0;
    int m_glowSection = -1;
    float m_left = 0; // physics time not stepped yet
    double m_time = 0, m_played = 0;
    float m_saveIn = 30;
    int m_clock = 0;
    int m_hide = 0; // for tests: parts of the picture left out
    float m_fall = 0;
    bool m_wantJump = false;

    float m_yaw = 0, m_pitch = 0, m_orbit = 0, m_orbitPitch = 0.32f, m_zoom = 1, m_orbitIdle = 0, m_bob = 0, m_fov = 70;
    bool m_above = false;
    redline::CameraView m_camera;
    glm::vec3 m_eye{0.0f};
    redline::Environment m_env;

    std::vector<std::shared_ptr<redline::Mesh>> m_static;
    std::shared_ptr<redline::Mesh> m_padMesh[5], m_barMesh[5];
    std::vector<glm::vec3> m_lamps;
    std::vector<const redline::Mesh*> m_meshes;
    std::vector<redline::MeshInstance> m_instances;
    redline::OverlayCanvas m_hud;
    int m_bold = 0, m_text = 0;
    int m_lightsOn = 0; // brake and reversing lamps of the one being driven
    glm::vec2 m_size{1600, 900};
    float m_ui = 1;
    std::vector<Note> m_notes;

    std::unique_ptr<redline::audio::AudioDevice> m_audio;
    std::unique_ptr<sandbox::EnginePlayer> m_engine;
    std::unique_ptr<sandbox::bikes::BikeAudio> m_bikeSound;
    std::vector<sandbox::bikes::BikeEvent> m_bikeEvents;
    std::shared_ptr<redline::audio::LoopVoice> m_road, m_squeal, m_horn, m_wind;
    float m_stepIn = 0, m_thudIn = 0;
    int m_stepNo = 0;
};

} // namespace bay
