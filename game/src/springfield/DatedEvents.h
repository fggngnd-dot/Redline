#pragma once
// The calendar's days (Calendar.h), out in the streets: who is standing where, what they say, what they hear,
// and what's crawling in the grass. main.cpp gives it the date every step; it puts people and things there when
// Teo comes near and takes them away again when he goes or the day is over.
//
//   Cobras     15 August to 25 October 1953, in the front yards of the 1400 blocks of East Olive, Trafficway and
//              St. Louis: a real snake, neighbors with hoes, the police and their gas, the loudspeaker car.
//   TV night   Saturdays from 2 July 1955 to 24 September 1960, at the theater on South Jefferson: the truck and
//              its cables from the morning, the line on the pavement from half past five, on the air from 6:30
//              to 8. Walk on stage and the whole nation sees it.

#include "../Simulation.h"
#include "../acoustics/SceneAcoustics.h"
#include "../story/StoryState.h"
#include "Calendar.h"
#include "Downtown.h"

#include <redline/Audio.h>
#include <redline/Mesh.h>
#include <redline/Neon.h>
#include <redline/Renderer.h>
#include <redline/SoundBank.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::springfield {

// Where a cobra is on its day (`hiding`: before it), on the ground, and the way it faces: the street.
struct CobraSpot {
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
    Frame house; // whose yard it is
};
std::optional<CobraSpot> cobraSpot(const World& world, int cobra, bool hiding);

class DatedEvents {
public:
    DatedEvents() = default;
    ~DatedEvents();

    // Takes everything it put in the world out of it (before the world changes, and at midnight).
    void leave(Simulation& sim);
    // One step of play.
    void update(Simulation& sim, const Date& now, story::StoryState& flags, float dt);
    // This frame's sounds (none while paused).
    void sounds(redline::audio::AudioDevice* device, const glm::vec3& listener, bool paused);

    void draw(const Simulation& sim, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
              std::vector<redline::IndoorVolume>& rooms);
    // The signs of this year's theater and shop, hung again when the town changes.
    void hangNeon(const World& world, redline::neon::SignSet& signs);

    // Today's event, for the map and the compass.
    struct Mark {
        glm::vec3 at{0.0f};
        std::string label;
    };
    const std::optional<Mark>& mark() const { return m_mark; }
    std::string takeNews() { return std::exchange(m_news, {}); } // a line for the top of the screen ("" for none)

    // For the checks.
    int people() const { return int(m_people.size()); }
    int snakes() const;
    bool onAir() const { return m_onAir; }
    bool doorsOpen() const { return m_doorsOpen; }
    bool truckHere() const { return m_truck; }

private:
    struct Actor {
        uint32_t id = 0;
        int part = 0;          // which scene they belong to
        std::string sign;      // held up in front of them
    };
    struct Scene { // one cobra
        uint32_t snake = 0;
        bool ours = false;     // somebody else dealt with it
        bool done = false;     // caught or dead
        bool peopled = false;
        float watched = 0.0f;  // seconds Teo has been near enough to see
        float sayIn = 1.5f;
        int line = 0;
        uint32_t lead = 0;     // whoever has it cornered
    };
    enum Part { kCobraPart = 0, kWatchPart = 20, kQueuePart = 30, kStagePart, kHousePart, kCrewPart };

    Pedestrian* person(Simulation& sim, int part, const glm::vec3& feet, float yaw, int look, motion::Activity act = motion::Activity::None,
                       motion::Prop carry = motion::Prop::None, float seat = -1.0f, std::string sign = {});
    void sendHome(Simulation& sim, int part);
    void cobraDay(Simulation& sim, story::StoryState& flags, float dt);
    void cobraPeople(Simulation& sim, int cobra);
    void musicCar(Simulation& sim);
    void theaterDay(Simulation& sim, story::StoryState& flags, float dt);
    void showPeople(Simulation& sim);
    void buildMeshes();
    const redline::Mesh* textMesh(const std::string& key, const std::function<void(redline::MeshBuilder&)>& build);

    Date m_now;
    int m_day = 0;                  // stamp() of the day it's set up for
    const World* m_world = nullptr; // and the town
    std::optional<Mark> m_mark;
    std::string m_news;
    std::vector<Actor> m_people;
    float m_clock = 0.0f;

    std::vector<Scene> m_scenes;    // one per cobra
    uint32_t m_musicCar = 0;
    std::optional<glm::vec3> m_musicAt; // its loudspeakers, while they're playing
    float m_musicFrom = 0.0f, m_musicTo = 0.0f, m_musicLane = 0.0f;
    std::vector<uint32_t> m_cars;   // the others it parked

    std::optional<Lot> m_theater;
    Frame m_house;
    bool m_run = false, m_truck = false, m_doorsOpen = false, m_onAir = false, m_onStage = false;
    float m_door = 0.0f;            // 0 shut .. 1 open, as drawn
    float m_show = 0.0f;            // seconds into the running order
    std::vector<JPH::BodyID> m_doorBodies, m_truckBodies;

    int m_hungYear = -1;
    std::vector<redline::neon::SignHandle> m_neon;
    bool m_built = false;
    std::unique_ptr<redline::Mesh> m_truckMesh, m_cables, m_camera, m_barn, m_screen, m_leaf, m_horns, m_onAirSign, m_onAirLit, m_gas, m_placard, m_mirror;
    std::map<std::string, std::unique_ptr<redline::Mesh>> m_text;

    std::shared_ptr<redline::audio::LoopVoice> m_tune, m_band, m_murmur, m_applause;
    std::string m_bandClip;
    redline::audio::AudioDevice* m_device = nullptr;
};

} // namespace sandbox::springfield
