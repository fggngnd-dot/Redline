#pragma once
// The sound of the world around you, all from real recordings (see
// assets/sounds/CREDITS.md):
//   * ambience beds that crossfade with where you are and the hour: a New
//     York street by day, a quiet city at night, park birds, Illinois summer
//     woods, crickets at night, mountain wind, waves on a Midwest lake shore
//   * the El rumbling overhead when you're near its tracks
//   * footsteps, yours and the people's around you, on concrete, wood,
//     gravel, grass and sand, walking or running
//   * the animals: wolves howling, coyotes, bugling elk, hogs, bears, foxes,
//     and the wider roster (grizzlies, bison, wild horses, burros, gators,
//     the safari park's escaped lions, tigers, elephants...), birds calling
//     from their flocks, rattlesnakes rattling and snakes hissing
//   * explosions (real ones: land mines, a railway cutting, black powder; a
//     quarry blast far off) and burning cars, crackling, then roaring
//   * streams babbling in the hills, the river along its natural banks
//   * people: a body hitting the ground, screams when someone runs for it, a
//     whole crowd panicking; doors opening and shutting, a shop's door bell;
//     sparks off broken power gear and the hum of a substation's transformers
//   * the weather (weather overhaul W4): rain by how hard it falls (a gentle
//     residential rain, a city downpour), rain on the leaves among trees, on
//     the roof while you're in a car, at the window indoors; storm wind by the
//     wind speed; thunder from each lightning flash, arriving at the speed of
//     sound (a sharp crack close by, a long roll far off)
//   * how a gunshot rings where it's fired: gunTailAt picks the recorded
//     reflections of a street, an alley, a room or a stairwell
// Traffic engines are CarAudio's (CarAudio::traffic).

#include <redline/SoundBank.h>
#include <redline/Neon.h>
#include "fuel/FuelSystem.h"
#include "construction/Construction.h"
#include "weather/StormDamage.h"
#include "weather/LakeIce.h"
#include "weather/Fireworks.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {

class Simulation;
class World;
class PlaceSystem;
struct PlaceSound;
class Island;

// Metres to the nearest mountain stream's bank (1e9 when there are none).
float streamDistance(const Island& island, const glm::vec2& p);

// What the ground under someone's feet sounds like.
enum class StepSurface : uint8_t { Concrete, Wood, Gravel, Grass, Sand, Snow, Mud, Leaves, Count };
const char* stepSurfaceName(StepSurface s);
// The ground at a point: streets and pavements are concrete, parks and fields
// grass, beaches sand, the mountains gravel and rock; indoors wood; snow
// wherever enough of it lies (winter S8: shovelled pavements and plowed roads
// only once it has built up); spring S9: mud on unpaved ground in mud season.
StepSurface stepSurfaceAt(const World& world, const glm::vec3& feet, bool indoors);

// The ambience beds, in the order WorldAudio mixes them.
// Spring S9: IceRun (a river's floes grinding down past), MeltDrip (the thaw
// dripping off roofs, gutters and trees, trickling down the downspouts).
// Summer S10: Cicadas (dog-day cicadas in the trees on hot July-September
// afternoons), AcUnits (window air conditioners humming along the two-flat
// streets in the heat), SummerNight (late-summer crickets and katydids).
enum class AmbienceBed : uint8_t { CityDay, CityNight, Park, Woods, Night, Wind, Lake, Stream, River, LakeIce, IceRun, MeltDrip,
                                   Cicadas, AcUnits, SummerNight, Count };
constexpr int kAmbienceBeds = int(AmbienceBed::Count);
const char* ambienceName(AmbienceBed b); // the recording: "amb/city_day"...

// How loud each bed is at a place and hour (0..1 each). Pure: tested.
struct AmbienceMix {
    std::array<float, kAmbienceBeds> gain{};
    float muffle = 1.0f; // < 1 indoors or in a car: the outside sounds through walls
};
// lakeIce: how much of the water by the listener is frozen over (0..1): the
// waves fall quiet and the shore ice creaks and squeaks instead (winter S8).
// Spring S9: what the thaw adds where you are.
struct ThawSounds {
    float iceRun = 0.0f; // 0..1 moving river floes nearby (and how many)
    float melt = 0.0f;   // 0..1 how hard snow and ice are melting off things round about
};
// Summer S10: what the season and the heat add (and take away: no crickets
// in winter). Defaults are a warm summer night's insects and nothing else.
struct SeasonSounds {
    float insects = 1.0f;  // 0..1 the night's crickets (0 from the first hard frost to May, and on cold nights)
    float katydids = 0.0f; // 0..1 the late-summer katydid chorus
    float cicadas = 0.0f;  // 0..1 a hot summer afternoon's cicadas
    float ac = 0.0f;       // 0..1 how hard the city's air conditioners run
};
// The season's sounds for a day of the year (0-365) and air temperature (C), at this hour and rain rate.
SeasonSounds seasonSoundsFor(float dayOfYear, float airC, float hour, float rainMmh);
AmbienceMix ambienceAt(const World& world, const glm::vec3& listener, float hour, bool indoors, bool inCar, float lakeIce = 0.0f,
                       ThawSounds thaw = {}, SeasonSounds season = {});

// The recorded reflections a gunshot fired here rings with ("guns/tail_street",
// "guns/tail_alley", "guns/tail_room", "guns/tail_stairwell"), or nullptr out in
// the open (parks, fields, the mountains: far-off rolling gunfire instead).
const char* gunTailAt(const World& world, const glm::vec3& at);

// The recordings each animal and bird calls with (nullptr: it keeps quiet). Indexes
// are wildlife::SpeciesId and wildlife::BirdKind.
const char* animalCallRecording(int species);
const char* birdCallRecording(int kind);

class WorldAudio {
public:
    explicit WorldAudio(redline::audio::AudioDevice& device);
    ~WorldAudio();

    // Once per frame. hour: 0..24 (the hour people live by).
    void update(const Simulation& sim, const World& world, const glm::vec3& listener, const glm::vec3& listenerRight,
                float hour, bool paused, float dt);

    // Blasts since last frame (Simulation::takeExplosions): position, radius, strength.
    struct Blast {
        glm::vec3 position{0.0f};
        float radius = 0.0f, strength = 0.0f;
    };
    // Each blast's bang, then the clatter of the pieces coming down around it (`dt`: real seconds since the last call).
    void explosions(const std::vector<Blast>& blasts, const glm::vec3& listener, const glm::vec3& listenerRight, float dt);

    // Seasons S12: the fireworks' bangs (each once, by serial; they reach you at the
    // speed of sound), and the far-off popping all over town on the busy nights
    // (`busy`: Fireworks::neighbourhoodBusy, `muffle` 0..1 indoors or in a car).
    void fireworks(const weather::Fireworks& fw, float busy, float muffle, const glm::vec3& listener, const glm::vec3& right,
                   bool paused);

    // Buildings coming apart (destruction/): one per DestructionEvent.
    // kind: 0 creak, 1 snap, 2 chunk knocked out, 3 piece landed (size = kg),
    // 4 a whole building down (size = metres across), 5 a window failing in a fire.
    // wood: timber, not masonry.
    struct Crumble {
        int kind = 0;
        glm::vec3 position{0.0f};
        float size = 0.0f;
        bool wood = false;
    };
    void destruction(const std::vector<Crumble>& events, const glm::vec3& listener, const glm::vec3& listenerRight, float dt);

    // Storm damage (weather/StormDamage): a trunk splitting, the tree crashing
    // down (a pole: its butt snapping and the thud of it landing), live wires
    // on the ground cracking and spitting.
    void stormDamage(const std::vector<weather::StormEvent>& events, const glm::vec3& listener, const glm::vec3& listenerRight);
    // Tornado events: a siren winding down at the end of its three minutes.
    void tornadoEvents(const std::vector<weather::TornadoEvent>& events, const glm::vec3& listener, const glm::vec3& listenerRight);
    // The phone's emergency alert tone (a Wireless Emergency Alert arriving), close by the ear.
    void phoneAlert();
    int sirensHeard() const { return m_sirensHeard; }
    int treeFalls() const { return m_treeFalls; } // since the start (for the checks)

    // Gas stations (fuel/): the whoomp of a spill lighting, the canopy coming down.
    // The blasts themselves come through explosions(); the fires and relief valves
    // are loops kept up in update().
    void fuel(const std::vector<fuel::FuelEvent>& events, const glm::vec3& listener, const glm::vec3& listenerRight);

    // Kaskaw Point (nuclear/): the outdoor warning sirens while they sound (a
    // pole every ~1.6 km out to 10 miles, like a real emergency planning
    // zone) and the dosimeter's Geiger clicks at doseRate (Sv/h) when shown.
    void nuclear(const Simulation& sim, const glm::vec3& listener, const glm::vec3& listenerRight, bool dosimeter,
                 float doseRate, bool paused, float dt);

    // Building sites (construction/): the nearest one at work (7 AM - 5 PM)
    // within ~150 m: the site itself, the excavator while digging, nail guns
    // and hammers while framing and finishing.
    void construction(const construction::ConstructionSystem& sites, double clockHours, const glm::vec3& listener,
                      const glm::vec3& listenerRight, bool paused);

    // The places' doors swinging open and shut (after PlaceSystem::update); roller
    // shutters and garage doors running up and down; the bank vault: its time lock
    // giving, the heavy door swinging, the drill on the lock and the alarm bell
    // (audio A3). dt: real seconds (0 while paused: the loops go quiet).
    void doors(const PlaceSystem& places, const glm::vec3& listener, const glm::vec3& listenerRight, float dt = 0.0f);

    // Neon signs (redline/Neon.h): buzzing transformers on the nearest noisy tubes
    // (a real transformer hum, pitched up to a neon sign's thin 120 Hz buzz) and the
    // fizz and tick of a failing tube as it struggles on. From SignSet::noisyTubes.
    void neon(const std::vector<redline::neon::NoisyTube>& tubes, const glm::vec3& listener, const glm::vec3& listenerRight,
              bool paused);
    // Tills and safes (PlaceSystem::takeSounds): the scanner's beep, the drawer, the receipt.
    void placeSounds(const std::vector<PlaceSound>& sounds, const glm::vec3& listener, const glm::vec3& listenerRight);

    // Footsteps heard this frame (for the checks).
    int stepsPlayed() const { return m_stepsPlayed; }
    int callsPlayed() const { return m_callsPlayed; }
    // Since the start (for the checks).
    int bodyFalls() const { return m_bodyFalls; }
    int screams() const { return m_screams; }
    int crowdPanics() const { return m_crowdPanics; }
    int doorSounds() const { return m_doorSounds; }
    int tillSounds() const { return m_tillSounds; }
    float rollerGain() const;    // the loudest roller door running now (for the checks)
    float drillGain() const;
    float alarmBellGain() const;
    int sparks() const { return m_sparks; }
    int thunderPlayed() const { return m_thunderPlayed; }
    float rainGain() const; // the loudest rain bed now (for the checks)
    float humGain() const;

private:
    struct Feet {
        float phase = 0.0f;
        bool known = false;
    };
    void footstep(const glm::vec3& at, StepSurface surface, bool running, float gain, const glm::vec3& listener,
                  const glm::vec3& right);
    void people(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, float dt);
    void powerGear(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right);
    void weatherSounds(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, const AmbienceMix& mix,
                       bool indoors, bool inCar);
    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch,
                 const glm::vec3& listener, const glm::vec3& right, float reach);

    redline::audio::AudioDevice& m_device;
    std::array<std::shared_ptr<redline::audio::LoopVoice>, kAmbienceBeds> m_beds;
    // steps[surface][0 walk, 1 run]
    std::array<std::array<std::vector<redline::audio::ClipPtr>, 2>, int(StepSurface::Count)> m_steps;
    std::vector<weather::LakeIce::RiverIce> m_runNear; // spring S9 (scratch)
    std::vector<redline::audio::ClipPtr> m_el;
    std::vector<std::vector<redline::audio::ClipPtr>> m_calls; // per species
    std::vector<std::vector<redline::audio::ClipPtr>> m_birdCalls; // per bird kind
    std::vector<redline::audio::ClipPtr> m_rattle, m_hiss;
    std::unordered_map<int, float> m_nextBirdCall;       // by flock
    std::unordered_map<uint32_t, float> m_nextSnakeSound; // by snake id
    std::unordered_map<uint32_t, Feet> m_feet;                  // by person id (0: the player)
    std::unordered_map<uint32_t, float> m_nextCall;              // by animal id: seconds to its next call
    std::unordered_map<uint32_t, int> m_lastState;               // by animal id
    struct FireVoice {
        std::shared_ptr<redline::audio::LoopVoice> crackle, roar;
        uint32_t car = 0;
    };
    FireVoice m_fires[2];
    FireVoice m_buildingFires[2];                          // the nearest burning buildings
    FireVoice m_fuelFires[2];                              // the nearest burning gas stations
    std::shared_ptr<redline::audio::LoopVoice> m_reliefValve, m_jetFire; // propane blowing off / its jet alight
    std::shared_ptr<redline::audio::LoopVoice> m_siren, m_sirenFar; // nearest siren pole / the rest across town
    std::shared_ptr<redline::audio::LoopVoice> m_siteBed, m_excavator, m_framing; // the nearest working building site
    std::shared_ptr<redline::audio::LoopVoice> m_geigerStorm;         // a counter too fast to hear single clicks
    std::vector<redline::audio::ClipPtr> m_geigerClick;
    float m_nextClick = 0.0f;
    std::shared_ptr<redline::audio::LoopVoice> m_smokeAlarm; // a house's detectors, heard from outside
    std::vector<redline::audio::ClipPtr> m_windowOut;
    std::vector<redline::audio::ClipPtr> m_glassBreak, m_glassShards;
    // Winter S8: lake ice cracking and booming as it shifts (more as it chills at night).
    std::vector<redline::audio::ClipPtr> m_iceBoom;
    std::vector<redline::audio::ClipPtr> m_fwShell, m_fwBurst, m_fwRocket, m_fwCrackle, m_fwCracker;
    std::shared_ptr<redline::audio::LoopVoice> m_fwFar;
    uint32_t m_fwHeard = 0;
    float m_iceBoomIn = 15.0f;
    int m_iceBooms = 0;
    std::vector<redline::audio::ClipPtr> m_propKnock, m_propClatter; // street furniture knocked over
    std::vector<redline::audio::ClipPtr> m_steelGroan, m_steelSnap, m_steelLand; // bridges and the El coming down
    float m_steelGroanQuiet = 0.0f;
    std::shared_ptr<redline::audio::LoopVoice> m_hydrantGush;          // the nearest sheared hydrant pouring
    std::vector<redline::audio::ClipPtr> m_bang, m_bangFar, m_clatter;
    struct Clatter {
        glm::vec3 at{0.0f};
        float in = 0.0f, gain = 1.0f;
    };
    std::vector<Clatter> m_clatters; // debris landing after a blast, waiting to be heard
    std::vector<redline::audio::ClipPtr> m_collapseHouse, m_collapseMasonry, m_collapseFar, m_waterDump, m_creak, m_snap, m_debrisBrick, m_debrisWood,
        m_rubbleSlide;
    float m_creakQuiet = 0.0f; // a short gap between groans
    std::vector<redline::audio::ClipPtr> m_bodyFall, m_scream, m_crowdPanic, m_doorOpen, m_doorClose, m_shopBell, m_spark;
    std::vector<redline::audio::ClipPtr> m_treeCrack, m_treeFall, m_sirenWinddown, m_phoneAlert;
    std::shared_ptr<redline::audio::LoopVoice> m_twSirenNear, m_twSirenFar, m_tornadoRush, m_tornadoRoar;
    int m_sirensHeard = 0;
    void tornadoSounds(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, float through, float cutoff);
    // Flash floods (SD4): water running in the street, a torrent, gutters, manholes, cars ploughing through.
    void floodSounds(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, float through, float cutoff, float rate);
    int m_treeFalls = 0;
    // Audio A3: roller doors, the vault, tills.
    std::vector<redline::audio::ClipPtr> m_rollerStart, m_rollerStop, m_vaultLock, m_vaultSwing, m_scan, m_tillOpen, m_receipt;
    std::array<std::shared_ptr<redline::audio::LoopVoice>, 2> m_rollerRun; // the two nearest doors running
    std::shared_ptr<redline::audio::LoopVoice> m_drill, m_alarmBell;
    std::unordered_map<uint32_t, float> m_doorLast;     // by place * 64 + door: how open last frame
    std::unordered_map<uint32_t, bool> m_doorMoving;    // by place * 64 + door
    std::unordered_map<uint32_t, bool> m_vaultWasOpen;  // by place
    std::unordered_map<uint32_t, float> m_bellFor;      // by place: seconds the bell has rung
    int m_tillSounds = 0;
    std::shared_ptr<redline::audio::LoopVoice> m_hum;
    std::array<std::shared_ptr<redline::audio::LoopVoice>, 3> m_neonBuzz;
    std::array<float, 8> m_neonLast{}; // last level of the nearest failing tubes (a jump up = a strike)
    // Weather: rain beds, rain on leaves / a car roof / a window, storm wind; thunder.
    std::shared_ptr<redline::audio::LoopVoice> m_rainLight, m_rainHeavy, m_rainLeaves, m_rainRoof, m_rainWindow, m_stormWind;
    std::shared_ptr<redline::audio::LoopVoice> m_hailCar, m_hailGround, m_hailWindow;
    std::shared_ptr<redline::audio::LoopVoice> m_floodStreet, m_floodTorrent, m_floodGutter, m_manholeSurge;
    std::vector<redline::audio::ClipPtr> m_floodSplash;
    float m_floodSplashIn = 0.0f;
    std::vector<redline::audio::ClipPtr> m_thunderNear, m_thunderFar;
    float m_thunderClock = -1.0f;
    // Clouds C4: the air rushing by inside a cloud (0..1), and where the listener was last frame.
    float m_cloudRush = 0.0f;
    glm::vec3 m_lastListener{0.0f};
    bool m_hasLastListener = false;
    int m_thunderPlayed = 0;
    std::unordered_map<uint32_t, int> m_pedState;     // by person id (0: the player): last state
    struct Pending {
        glm::vec3 at{0.0f};
        float in = 0.0f;
        float gain = 1.0f;
    };
    std::vector<Pending> m_falls;                      // bodies on their way down
    std::vector<std::pair<float, glm::vec3>> m_flights; // when and where people broke and ran
    float m_screamWait = 0.0f, m_panicWait = 0.0f;
    float m_lastSpark = -1.0f;                         // sim time of the newest spark heard
    std::unordered_map<uint32_t, bool> m_doorOpenNow;  // by place * 64 + door
    float m_elTimer = 20.0f;
    float m_time = 0.0f;
    uint32_t m_seed = 0x5eed;
    int m_stepsPlayed = 0, m_callsPlayed = 0;
    int m_bodyFalls = 0, m_screams = 0, m_crowdPanics = 0, m_doorSounds = 0, m_sparks = 0;
};

// Writes a minute of the world's sound (each ambience bed in turn, footsteps on
// each surface, the El and every animal) to a WAV file.
bool renderWorldAudioDemo(const std::string& path);
// Audio A3's sound gaps one after another (wet road, spray, flat tyre, roller
// shutter, the bank vault job, a sale, the new animal voices) to a WAV file.
bool renderSoundGapsDemo(const std::string& path);

} // namespace sandbox
