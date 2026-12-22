#pragma once
// The game: who you are, where you are, what you carry, and everything that
// happens. Split over Game.cpp (starting, travelling, on foot), Flight.cpp
// (ships), Folk.cpp (people, pirates, weather and moods), Screen.cpp (what is
// drawn), Hud.cpp (instruments and menus) and SaveFile.cpp.
#include "Fauna.h"
#include "Keys.h"
#include "Sites.h"
#include "Sounds.h"

#include <redline/Overlay.h>

#include <array>
#include <map>
#include <set>

namespace farwake {

constexpr int kItems = int(Item::Count);
using Bag = std::array<int, size_t(kItems)>;

struct PlacedPiece { int piece = 0; glm::vec3 at{0.0f}; int turns = 0; float health = 100, timer = 0; };
struct BaseRecord { // a base or a landmark: what is saved about it
    uint64_t id = 0;
    std::string name;
    glm::dvec3 at{0.0};
    glm::dmat3 axes{1.0};
    std::vector<PlacedPiece> pieces;
    std::string state; // which chunks stand
    int structural() const;
};
struct PlanetRecord { // everything that stays true of a planet once somebody has been there
    Planet planet;
    std::string finder;
    std::vector<Edit> edits;
    std::unordered_set<uint64_t> gone, sites, looted; // taken plants and rocks; sites whose ground is made; emptied crates
    std::map<uint64_t, std::string> ruins;            // broken buildings
    std::vector<BaseRecord> bases;
    std::set<int> flora, fauna;
};

enum class Tool { Cutter, Bolt, Scatter, Thumper, Charge, Count };
struct ToolInfo { const char* name; const char* about; float damage, interval; int item; };
const ToolInfo& toolInfo(Tool t);

struct Bolt {
    glm::dvec3 at{0.0}, velocity{0.0};
    float life = 2, damage = 10, blast = 0, size = 0.08f; // blast: kg of TNT
    bool mine = true, falls = false;
    glm::vec3 color{1.0f, 0.5f, 0.2f};
};
struct Puff { // a bit of smoke, dust, fire or a spark
    enum Kind { Smoke, Dust, Fire, Spark } kind = Smoke;
    glm::dvec3 at{0.0};
    glm::vec3 velocity{0.0f}; // in the system's axes
    float size = 1, grow = 1, life = 1, age = 0, strength = 0.5f;
};
struct Person {
    uint64_t id = 0, site = 0;
    enum Role { Settler, Trader, Survivor, Raider, Crew } role = Settler;
    std::string name, line;
    glm::dvec3 at{0.0}, home{0.0}, ahead{0, 0, 1}; // from the planet's centre (Crew: aboard, metres)
    float health = 60, pace = 0, stride = 0, cool = 1, think = 0, dead = -1, talk = 0;
    bool angry = false;
};
struct Craft { // somebody else's ship
    uint64_t id = 0;
    int type = 0;
    Faction side = Faction::Traders;
    std::string name;
    glm::dvec3 at{0.0}, velocity{0.0}, goal{0.0};
    glm::dmat3 axes{1.0};
    float hull = 100, cool = 0, think = 0, landed = -1;
    bool hostile = false;
};
struct Rock { // an asteroid
    glm::dvec3 at{0.0};
    float radius = 20, health = 100;
    int mesh = 0, item = 0;
    uint64_t id = 0;
    glm::dvec3 axis{0, 1, 0};
};
struct Meteor { glm::dvec3 at{0.0}, velocity{0.0}; float size = 1; };
struct Recipe { Item makes; int count; std::array<std::pair<Item, int>, 3> needs; const char* about; };
const std::vector<Recipe>& recipes();
int priceOf(Item i);

enum class Mode { OnFoot, Aboard, Flying, Station, Eva, Dead };
enum class Panel { None, Pause, Bag, Craft, Map, Catalogue, Trade, Yard, Ship, Read, Build, Help };

struct Options { // from the command line
    std::string savePath, shot, script;
    int frames = 0;
    bool fresh = false, mute = false;
};

class Game {
public:
    Game(redline::Window& window, redline::Renderer& renderer, const Look& look, const Options& o);
    ~Game();
    void frame(float dt);
    bool quitting() const { return m_quit; }
    void saveNow();
    bool settled() const;
    bool command(const std::string& words); // for tests and pictures

private:
    // ---- Starting and travelling (Game.cpp) ----
    void newGame();
    void enterSystem(const SystemAddress& at);
    void nearPlanet();         // keeps the land, life and solids of the planet we are at
    void leavePlanet();
    void anchor(bool force = false);
    void useSites();
    void placeBase(BaseRecord& b);
    PlanetRecord& record(int planet);
    const Planet& world() const { return m_system.planets[size_t(m_near)]; }
    glm::dvec3 fromCentre(const glm::dvec3& p) const { return p - world().center; }
    glm::dvec3 upHere() const;
    double groundAt(const glm::dvec3& p) const; // metres from the planet's centre, sea or land
    void storeBuildings();
    // ---- On foot ----
    void onFoot(float dt);
    void aboard(float dt);
    void inStation(float dt);
    void eva(float dt);
    void look(float dt);
    void tools(float dt);
    void shoot(float dt);
    void scan(float dt);
    void useNearby();
    void blast(const glm::dvec3& at, float kg, bool mine);
    void hurt(float damage, const char* why);
    void die();
    void respawn();
    void building(float dt);
    bool place(BaseRecord* base, Piece p, const glm::dvec3& at, int turns);
    BaseRecord* baseNear(const glm::dvec3& at, double reach);
    void bases(float dt);
    // ---- Goods ----
    void give(Item i, int n, bool quiet = false);
    int have(Item i) const;    // on you, and in the ship if it is by you
    bool take(Item i, int n);
    bool craft(const Recipe& r);
    int holdSpace() const { return m_types[size_t(m_ship.type)].slots * 25; }
    int held(const Bag& b) const;
    bool shipClose() const;
    void refuel();
    void install(Item part);
    // ---- Ships (Flight.cpp) ----
    void fly(float dt, bool steering);
    void autopilot(float dt);
    void land();
    void takeOff();
    void settleShip();          // hull solid where it stands
    void shipHit(float damage, const glm::dvec3& from);
    void shipTroubles(float dt); // fires, leaks, engines
    void jump(const SystemAddress& to, int kind);
    void dock();
    void undock();
    void asteroids(float dt);
    glm::dvec3 engineAt(size_t i) const;
    const ShipType& type() const { return m_types[size_t(m_ship.type)]; }
    float topSpeed() const;
    // ---- Others (Folk.cpp) ----
    void folk(float dt);
    void crafts(float dt);
    void moods(float dt);
    void bolts(float dt);
    void puffs(float dt);
    void addPuffs(Puff::Kind k, const glm::dvec3& at, int n, float size, float speed, float life, float strength = 0.5f);
    void talkTo(Person& p);
    // ---- Seen and heard ----
    void draw(float dt);
    void drawShip(const ShipType& t, const glm::dvec3& at, const glm::dmat3& axes, const glm::vec3& paint, float thrust, bool gear, bool inside);
    void drawPeople();
    void drawTool();
    void drawPerson(const redline::Mesh& mesh, const glm::vec3& at, const glm::mat3& turn, float stride, float pace, float dead, bool aiming);
    void light(const glm::vec3& at, const glm::vec3& color, float radius);
    void hud(float dt);
    void menus();
    void say(const std::string& s, float seconds = 5.0f);
    void sounds(float dt);
    void sound(const char* name, const glm::dvec3& at, float gain = 1.0f, float pitch = 1.0f);
    struct Mark { std::string name; glm::dvec3 at; glm::vec3 color; bool target = false; };
    std::vector<Mark> marks() const;
    std::string objective() const;
    // ---- Saving ----
    bool load();
    void keepOldSave();
    std::string saveText() ;

    Keys m_window;
    redline::Renderer& m_renderer;
    Look m_look;
    Options m_options;
    bool m_quit = false;
    std::vector<ShipType> m_types;
    Interior m_hall;           // every station's hall
    std::shared_ptr<redline::Mesh> m_stationMesh, m_figure, m_puffMesh[4], m_boltMesh, m_raider, m_toolMesh[int(Tool::Count)], m_crateMesh, m_relicMesh, m_logMesh, m_chargeMesh, m_cloudMesh;
    std::map<int, std::shared_ptr<redline::Mesh>> m_ringMeshes; // by planet
    std::vector<std::shared_ptr<redline::Mesh>> m_rockMeshes, m_pieceMeshes;
    std::vector<glm::vec3> m_figureJoints;

    // Where
    Workers m_workers{std::max(2, int(std::thread::hardware_concurrency()) / 2)};
    Universe m_universe;
    Galaxy m_galaxy;
    StarSystem m_system;
    std::vector<std::unique_ptr<Globe>> m_globes;
    std::map<std::pair<uint64_t, int>, PlanetRecord> m_records; // by star and planet
    int m_near = -1;           // the planet whose surroundings are loaded
    std::unique_ptr<Flora> m_flora;
    std::unique_ptr<Fauna> m_fauna;
    std::unique_ptr<Solids> m_solids;
    std::vector<Site> m_sites;
    glm::dvec3 m_sitesAt{1e18};
    Frame m_frame;
    double m_time = 400.0;     // seconds since the beginning
    std::set<uint64_t> m_visited; // systems

    // Who
    Mode m_mode = Mode::OnFoot;
    glm::dvec3 m_at{0.0};      // feet, system metres (on foot, eva)
    glm::vec3 m_velocity{0.0f};
    glm::dvec3 m_headAhead{0, 0, -1}; // level heading when on foot, in system axes
    float m_yaw = 0, m_pitch = 0, m_bob = 0, m_lean = 0;
    glm::vec3 m_inside{0.0f};  // feet, aboard or in a station
    float m_health = 100, m_shield = 100, m_guard = 100, m_jet = 1, m_hurtFlash = 0, m_airborne = 0, m_deadFor = 0;
    int64_t m_credits = 350;
    Bag m_bag{}, m_hold{};
    Tool m_tool = Tool::Cutter;
    bool m_owned[int(Tool::Count)] = {true, true, false, false, true};
    float m_cool = 0, m_kick = 0, m_heat = 0;
    bool m_torch = false, m_beaming = false;
    glm::dvec3 m_beamTo{0.0};
    double m_step = 0;
    std::string m_wakeAt;      // where a bed was last slept in
    int m_wakePlanet = -1;
    SystemAddress m_startSystem; // where it all began, and the wreck laid there
    int m_startPlanet = -1;
    glm::dvec3 m_startPlace{0.0}, m_startAhead{0, 0, 1};
    glm::dvec3 m_wakePlace{0.0};
    SystemAddress m_wakeSystem;
    float m_reach[3] = {0, 0, 0}; // standing with traders, pirates, settlers (-1..1)
    std::vector<Person> m_crew;
    int m_kills = 0;

    // Your ship
    ShipState m_ship;
    glm::dvec3 m_shipAt{0.0}, m_shipVelocity{0.0};
    glm::dmat3 m_shipAxes{1.0};
    enum class Landing { Landed, Rising, Air, Descending, Docked } m_landing = Landing::Landed;
    glm::dvec3 m_landAt{0.0}, m_landFrom{0.0};
    glm::dmat3 m_landAxes{1.0}, m_landFromAxes{1.0};
    float m_landT = 0, m_throttle = 0, m_thrust = 0, m_boosting = 0;
    glm::vec2 m_stick{0.0f};
    float m_roll = 0;
    bool m_pulse = false, m_auto = false, m_outside = false;
    int m_target = -1;         // index into marks()
    std::string m_targetName;
    bool m_clearShip = false; // nothing may grow through it: checked once the plants are there
    float m_shipCool = 0, m_shake = 0, m_landDelay = 0;
    float m_warp = -1;         // seconds into a jump
    SystemAddress m_warpTo;
    int m_warpKind = 0;

    // Others
    std::vector<Person> m_people;
    std::vector<Craft> m_crafts;
    std::vector<Bolt> m_bolts;
    std::vector<Puff> m_puffs;
    std::vector<Rock> m_rocks;
    std::vector<Meteor> m_meteors;
    std::vector<std::pair<glm::dvec3, int>> m_fallen; // star iron on the ground, from the planet's centre
    std::unordered_set<uint64_t> m_rocksGone;
    int m_belt = -1;
    Rng m_rng{1};
    SkyState m_sky;
    float m_quake = 0, m_moodIn = 120, m_shower = 0, m_craftIn = 25, m_raidIn = 240, m_flashIn = 5;
    std::string m_moodName;

    // Scanning and building
    float m_scan = 0, m_ping = -1;
    std::string m_scanName, m_scanAbout;
    bool m_scanKnown = false;
    std::vector<Mark> m_pinged;
    bool m_buildMode = false;
    Piece m_piece = Piece::Floor;
    int m_turns = 0;
    struct Charge { glm::dvec3 at; };
    std::vector<Charge> m_charges;

    // Screens
    Panel m_panel = Panel::None;
    std::string m_readTitle, m_readText;
    redline::OverlayCanvas m_canvas;
    float m_ui = 1;
    glm::vec2 m_screen{1600, 900};
    bool m_click = false;
    float m_fade = 1, m_fadeTo = 0;
    std::vector<std::pair<std::string, float>> m_messages;
    std::string m_prompt;
    glm::vec2 m_mapTurn{0.5f, 0.45f};
    float m_mapZoom = 1;
    int m_mapPick = -1;
    std::vector<StarPin> m_pins;
    SystemAddress m_pinsFor;
    int m_page = 0;
    float m_volume = 0.8f;
    double m_lastSave = 0;
    bool m_guide = true;

    std::vector<redline::MeshInstance> m_instances;
    redline::CameraView m_camera;
    redline::Environment m_env;
    redline::MeshInstance m_ghost;
    bool m_ghostOn = false;
    glm::dvec3 m_eye{0.0};
    glm::vec3 m_ahead{0, 0, -1}; // the way the camera looks, frame axes
    std::unique_ptr<Sounds> m_sounds;
    double m_wall = 0;
    float m_frameMs = 0;
    std::map<std::string, float> m_spent; // ms, smoothed
    double m_mark = 0;
    void spent(const char* what);
};

} // namespace farwake
