#pragma once
// The testing arena: a racetrack, ramps, obstacles, a work yard and a truck yard, and every vehicle to try on them.
// Everything that stands there was modelled in Blender (tools/make_arena.py) and is only read, drawn and moved here.
#include "Fleet.h"
#include "Game.h"
#include "Show.h"

#include <redline/physics/Coupling.h>

#include <Jolt/Physics/Constraints/FixedConstraint.h>

#include <map>
#include <unordered_map>

namespace bay {

// The textures its models use, added before the library is built. The layer each got, in the map's order.
std::vector<int> arenaTextures(redline::TextureLibrary& lib);

class Arena {
public:
    Arena(redline::Window& window, redline::Renderer& renderer, const std::vector<int>& layers, Fleet& fleet, const Options& options);
    ~Arena();
    void frame(float dt);
    bool quitting() const { return m_quit; }
    bool toMenu() const { return m_toMenu; }
    void save();
    bool command(const std::string& line); // for tests

private:
    struct Place { glm::vec3 at; float yaw; std::string name; };
    struct Thing {
        enum Kind { Look, Fixed, Prop, Mover } kind = Look;
        float mass = 0, friction = 0.6f;
        std::shared_ptr<redline::Mesh> mesh;
        JPH::RefConst<JPH::Shape> shape, hull;
        float reach = 1; // how far from its origin it goes
    };
    struct Standing { int thing; glm::vec3 at; glm::quat turn; float scale; };
    struct Prop { int thing; JPH::BodyID body; glm::vec3 at; glm::quat turn; glm::vec3 home; glm::quat homeTurn; bool awake = true; };
    struct Mover { enum Kind { Spin, Swing, Slide, Seesaw } kind; int thing; glm::vec3 at; float yaw; glm::vec3 way; float amount, period, phase; JPH::BodyID body; glm::vec3 nowAt; glm::quat now; };
    struct Unit {
        int model = -1;
        std::unique_ptr<redline::physics::Vehicle> vehicle;
        sandbox::bikes::Bike* bike = nullptr;
        sandbox::OneOffPose pose;
        std::array<float, 8> wanted{};
        std::vector<JPH::BodyID> tools;
        Unit* pulls = nullptr; // the trailer on its hitch
        Unit* pulledBy = nullptr;
        std::unique_ptr<redline::physics::FifthWheel> joint; // (a trailer's: to what pulls it)
        JPH::Ref<JPH::Constraint> grip; // what its arm is holding
        int held = -1;
        bool atWork = false; // the bed up, the drum turning
    };
    struct Motion { glm::vec3 at{0.0f}, velocity{0.0f}; glm::quat turn{1, 0, 0, 0}; float ahead = 0; };
    struct Ask { // this frame's controls
        float ahead = 0, side = 0;
        glm::vec2 look{0.0f};
        float zoom = 0, up = 0;
        std::array<float, 6> levers{};
        bool handbrake = false, boost = false, horn = false, fast = false;
        bool show = false, hitch = false, grab = false, work = false, swap = false, reset = false, free = false, freeze = false, view = false, pick = false, map = false, help = false, back = false, clock = false, tidy = false, next = false, previous = false, press = false;
    };
    enum class Panel { None, Pick, Map, Pause, Help };
    struct Note { std::string text; redline::Rgba color; float age = 0; };

    void read(const std::vector<int>& layers);
    void tidyUp();
    Model& model(const Unit& u) const { return m_fleet.models()[size_t(u.model)]; }
    Motion motion(const Unit& u) const;
    Unit* spawn(int model, const glm::vec3& at, float yaw);
    void remove(Unit* u);
    void choose(int model, bool beside); // drive this one instead (or: as well, the other stays here)
    void put(Unit& u, const glm::vec3& at, float yaw); // and its trailers with it
    void putAlone(Unit& u, const glm::vec3& at, const glm::quat& turn);
    bool couple(Unit& by, Unit& trailer, bool bring);
    void uncouple(Unit& by);
    Unit* nearestTrailer(float within, bool fits) const;
    void hitchKey();
    void stepHitch();
    void grabKey(Unit& u);
    void drive(Unit& u);
    void stepWork(Unit& u, float dt, bool snap);
    float pressing(const Unit& u) const;
    void stepMovers(float dt);
    void stepLap(float dt);
    void surfaces(Unit& u);
    void step(float dt);
    Ask ask(float dt);
    void camera(float dt);
    void sounds();
    void play(const std::string& clip, float gain = 0.6f, float pitch = 1.0f);
    void draw(float dt);
    void drawUnit(const Unit& u, bool night);
    void showKey(); // the demonstration: start it, or stop it
    void stepShow(float dt);
    Show* showing(const Unit& u) const;
    void note(const std::string& text, redline::Rgba color);
    void hud();
    void pickPanel();
    void mapPanel();
    void menuPanel();
    bool button(glm::vec2 at, glm::vec2 size, const std::string& text, redline::Rgba color, float letters = 0.5f, bool left = false);
    void setPanel(Panel p);
    std::vector<glm::vec3> exhausts(const Model& m) const;

    redline::Window& m_window;
    redline::Renderer& m_renderer;
    Fleet& m_fleet;
    Options m_options;
    std::string m_savePath;

    std::unique_ptr<redline::physics::PhysicsWorld> m_world;
    std::unique_ptr<sandbox::bikes::BikeSystem> m_bikes;
    std::vector<std::unique_ptr<Unit>> m_units;
    Unit* m_me = nullptr;
    std::unordered_map<uint32_t, const Unit*> m_owner; // whose body is this
    std::unordered_map<uint32_t, const Unit*> m_holds; // and which loose thing an arm is holding

    std::vector<std::shared_ptr<redline::Mesh>> m_static;
    std::unordered_map<uint32_t, redline::physics::WheelSurface> m_ground;
    std::vector<Thing> m_things;
    std::map<std::string, int> m_named;
    std::vector<Standing> m_standing;
    std::vector<Prop> m_props;
    std::vector<Mover> m_movers;
    std::vector<Place> m_places;
    std::vector<std::pair<std::string, glm::vec3>> m_trailerSpots;
    std::vector<glm::vec3> m_lamps, m_course;
    float m_courseLength = 0;
    JPH::Ref<JPH::Constraint> m_hinges[2];

    std::vector<std::pair<Unit*, std::unique_ptr<Show>>> m_shows; // what is demonstrated now, then what it pulls
    sandbox::OneOffDetail m_detail;
    Ask m_ask, m_scripted;
    Panel m_panel = Panel::None;
    bool m_quit = false, m_toMenu = false, m_click = false, m_rightClick = false;
    float m_left = 0, m_bars = 0, m_boost = 0, m_airTime = 0, m_thudIn = 0, m_surfaceRoll = 0;
    glm::vec3 m_airFrom{0.0f};
    bool m_working = false;
    Unit* m_passing = nullptr; // a trailer we are backing under, or have just let go of
    bool m_letGo = false;
    int m_lap = -1; // how far round, in course points; -1 = no lap running
    double m_lapTime = 0, m_time = 0;
    std::map<std::string, double> m_best; // by vehicle
    bool m_cleanLap = true;
    int m_lapsDone = 0;
    double m_lastLap = 0;

    bool m_free = false, m_frozen = false, m_above = false;
    glm::vec3 m_freeAt{0.0f};
    float m_freeSpeed = 14;
    float m_yaw = 0, m_pitch = 0, m_orbit = 0, m_orbitPitch = 0.28f, m_orbitIdle = 9, m_zoom = 1, m_fov = 65;
    redline::CameraView m_camera;
    glm::vec3 m_eye{0.0f};
    redline::Environment m_env;
    int m_clock = 0;

    std::vector<const redline::Mesh*> m_meshes;
    std::vector<redline::MeshInstance> m_instances;
    redline::OverlayCanvas m_hud;
    int m_bold = 0, m_group = 0, m_scroll = 0;
    glm::vec2 m_size{1600, 900};
    float m_ui = 1;
    std::vector<Note> m_notes;
    int m_hide = 0, m_from = 0, m_to = 9999; // (tests: leaves some of the picture out)
    float m_hints = 14; // s the keys stay up

    std::unique_ptr<redline::audio::AudioDevice> m_audio;
    std::unique_ptr<sandbox::EnginePlayer> m_engine;
    std::unique_ptr<sandbox::bikes::BikeAudio> m_bikeSound;
    std::vector<sandbox::bikes::BikeEvent> m_bikeEvents;
    std::shared_ptr<redline::audio::LoopVoice> m_road, m_squeal, m_horn, m_wind, m_jet, m_oil, m_beeper;
};

} // namespace bay
