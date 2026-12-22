#pragma once
// Redline's radio in play (radio R1): every station's clock running, your
// car's radio, and the radios out in the world.
//
//   * Car radio: each car remembers its station (a new car comes on to its
//     owner's favourite, now and then switched off). Tap the radio key (U) for the
//     next station, hold it for the vehicle menu's Radio page; a burst of real static
//     between stations, the station's name and what's on at the top of the
//     screen. Get out and the radio keeps playing in the parked car, muffled
//     behind the closed doors, for a while.
//   * World radios: shops, gas station kiosks and anything else that asks
//     (bars, boomboxes, a parked car with its doors open) play in 3D through
//     the acoustics (distance, walls, the room's echo). The nearest few are
//     heard; everything on the same station plays the same moment.
//
//   * The dial: setDial() swaps every station for another town's or year's.
//
// The "now playing" banner draws with the HUD's canvas.

#include "radio/RadioVoice.h"
#include "radio/Station.h"
#include "ui/VehicleMenu.h"

#include <algorithm>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <redline/Overlay.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline {
class Renderer;
namespace audio {
class AudioDevice;
}
} // namespace redline

namespace sandbox {
class World;
class TrafficSystem;
struct Car;
}

namespace sandbox::radio {

// A radio somewhere in the world.
struct RadioEmitter {
    uint64_t key = 0;          // stays the same from frame to frame (which radio it is)
    glm::vec3 position{0.0f};
    int station = 0;           // index in the library
    Speaker speaker = Speaker::Shop;
    float volume = 1.0f;       // at 2 m
    float range = 30.0f;       // heard up to here (metres)
    float muffle = 20000.0f;   // its own muffling (a closed car: ~1800 Hz)
};

struct RadioInput {
    bool inCar = false;
    uint32_t carId = 0;
    glm::vec3 carPosition{0.0f};
    glm::vec3 listener{0.0f}, right{1.0f, 0.0f, 0.0f};
    bool paused = false;
    RadioContext context;
};

class GameRadio : public ui::RadioPageSource {
public:
    explicit GameRadio(redline::audio::AudioDevice& device, const RadioLibrary& library = RadioLibrary::shared().dial(""));
    ~GameRadio() override;
    // Another town or another year: every station stops, and the new ones are on the air already
    // (the car radio crackles over to them). The same stations again: nothing happens.
    void setDial(RadioLibrary library);
    GameRadio(const GameRadio&) = delete;
    GameRadio& operator=(const GameRadio&) = delete;

    // Once a frame. `emitters`: the world's radios near the listener this frame.
    // dt: real seconds (0 while paused: the broadcast holds).
    void update(const RadioInput& in, const std::vector<RadioEmitter>& emitters, float dt);

    // Car radio. -1: off.
    void setCarStation(int station);
    void stepCarStation(int direction); // through the stations and "off"
    int carStation() const { return m_carStation; }
    bool carRadioOn() const { return m_inCar && m_carStation >= 0; }
    // The car radio is on and can be heard (not paused, not dipped right out):
    // the score fades itself out under it unless the moment needs the score.
    bool audible() const { return carRadioOn() && !m_paused && m_duckNow > 0.05f; }
    // The score asks the car radio to dip (1 = full, 0.25 = well under the score).
    void setDuck(float gain) { m_duck = std::clamp(gain, 0.0f, 1.0f); }
    // The station a car comes on to (the same car always picks the same).
    int presetFor(uint32_t carId) const;

    int stationCount() const { return int(m_clocks.size()); }
    const StationClock& clock(int i) const { return *m_clocks[size_t(i)]; }
    const RadioLibrary& library() const { return m_library; }
    // World radios heard right now (checks, dev overlay).
    int worldVoicesPlaying() const;

    // The vehicle menu's Radio page.
    int stations() const override { return stationCount(); }
    std::string name(int station) const override { return clock(station).info().name; }
    std::string dial(int station) const override { return clock(station).info().dial; }
    std::string genre(int station) const override { return clock(station).info().genre; }
    std::string onAir(int station) const override;
    int current() const override { return m_carStation; }
    void tune(int station) override { setCarStation(station); }

    void loadHud();
    void drawHud(redline::Renderer& renderer, glm::ivec2 size);

    // The radios standing in the world: shop counters, gas station kiosks.
    static std::vector<RadioEmitter> worldRadios(const World& world, const glm::vec3& listener, int stations);
    // Radios in passing traffic (radio R6): about a third of drivers have one on, heard muffled
    // through the glass as they pass; a few (more at night) drive windows down, bass up.
    // Emergency vehicles keep theirs off. `own`: the player's car (its radio is the car radio).
    static std::vector<RadioEmitter> trafficRadios(const TrafficSystem& traffic, const Car* own, const glm::vec3& listener,
                                                   const RadioLibrary& dial, float hour);

private:
    struct Receiver {
        std::shared_ptr<RadioVoice> voice;
        int station = -1;
        uint64_t serial = 0;
        uint64_t key = 0;   // the emitter it serves (world receivers)
        bool used = false;
    };
    void sync(Receiver& r, int station, bool force);
    void banner(int station, bool songOnly);
    void startClocks();

    redline::audio::AudioDevice& m_device;
    RadioLibrary m_library;
    std::vector<std::unique_ptr<StationClock>> m_clocks;
    Receiver m_car;
    std::vector<Receiver> m_world;
    std::unordered_map<uint32_t, int> m_carStations; // per car: what it was left on
    int m_carStation = -1;
    uint32_t m_carId = 0;
    bool m_inCar = false;
    bool m_paused = false;
    bool m_nothingOn = false; // your set is on, in a year with no stations
    float m_duck = 1.0f, m_duckNow = 1.0f;
    // The car you got out of, still playing.
    struct Parked {
        uint32_t carId = 0;
        glm::vec3 position{0.0f};
        int station = -1;
        float left = 0.0f; // seconds it keeps playing
    } m_parked;

    // HUD.
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::string m_bannerTitle, m_bannerLine;
    float m_bannerTime = 0.0f;
    uint64_t m_bannerSerial = 0;
};

// Writes a listening demo: the car radio tuned across stations (static
// between), a DJ over a song intro, an ad break, then walking past a shop
// radio and a parked car's radio, to a WAV file.
bool renderRadioDemo(const std::string& path);

} // namespace sandbox::radio
