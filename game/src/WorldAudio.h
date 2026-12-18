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
//   * how a gunshot rings where it's fired: gunTailAt picks the recorded
//     reflections of a street, an alley, a room or a stairwell
// Traffic engines are CarAudio's (CarAudio::traffic).

#include <redline/SoundBank.h>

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

// What the ground under someone's feet sounds like.
enum class StepSurface : uint8_t { Concrete, Wood, Gravel, Grass, Sand, Count };
const char* stepSurfaceName(StepSurface s);
// The ground at a point: streets and pavements are concrete, parks and fields
// grass, beaches sand, the mountains gravel and rock; indoors wood.
StepSurface stepSurfaceAt(const World& world, const glm::vec3& feet, bool indoors);

// The ambience beds, in the order WorldAudio mixes them.
enum class AmbienceBed : uint8_t { CityDay, CityNight, Park, Woods, Night, Wind, Lake, Count };
constexpr int kAmbienceBeds = int(AmbienceBed::Count);
const char* ambienceName(AmbienceBed b); // the recording: "amb/city_day"...

// How loud each bed is at a place and hour (0..1 each). Pure: tested.
struct AmbienceMix {
    std::array<float, kAmbienceBeds> gain{};
    float muffle = 1.0f; // < 1 indoors or in a car: the outside sounds through walls
};
AmbienceMix ambienceAt(const World& world, const glm::vec3& listener, float hour, bool indoors, bool inCar);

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
    void explosions(const std::vector<Blast>& blasts, const glm::vec3& listener, const glm::vec3& listenerRight);

    // Footsteps heard this frame (for the checks).
    int stepsPlayed() const { return m_stepsPlayed; }
    int callsPlayed() const { return m_callsPlayed; }

private:
    struct Feet {
        float phase = 0.0f;
        bool known = false;
    };
    void footstep(const glm::vec3& at, StepSurface surface, bool running, float gain, const glm::vec3& listener,
                  const glm::vec3& right);
    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch,
                 const glm::vec3& listener, const glm::vec3& right, float reach);

    redline::audio::AudioDevice& m_device;
    std::array<std::shared_ptr<redline::audio::LoopVoice>, kAmbienceBeds> m_beds;
    // steps[surface][0 walk, 1 run]
    std::array<std::array<std::vector<redline::audio::ClipPtr>, 2>, int(StepSurface::Count)> m_steps;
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
    std::vector<redline::audio::ClipPtr> m_bang, m_bangFar;
    float m_elTimer = 20.0f;
    float m_time = 0.0f;
    uint32_t m_seed = 0x5eed;
    int m_stepsPlayed = 0, m_callsPlayed = 0;
};

// Writes a minute of the world's sound (each ambience bed in turn, footsteps on
// each surface, the El and every animal) to a WAV file.
bool renderWorldAudioDemo(const std::string& path);

} // namespace sandbox
