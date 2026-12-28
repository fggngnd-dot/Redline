#pragma once
// What the aircraft sound like, all from real recordings of real jet airliners (assets/sounds/CREDITS.md,
// cut by tools/sounds/build_aircraft_sounds.py):
//   * outside: a 737's turbofans whining at idle and taxi thrust, and an airliner's roar at take-off
//     thrust, crossfaded and retuned by the engines' spool (N1): the whine from the nearest intake, the
//     roar from behind each side's engines, louder the more engines it has, loudest behind them, with
//     the same roar slowed and filtered to its low rumble carrying furthest; Doppler-shifted going by
//   * inside the cabin (the walkable cabin or a seat): a 767's cabin taxiing, at take-off thrust and in
//     the climb, a 747-400's cabin in cruise; mixed by phase and thrust, with the engines' low rumble
//     coming through the floor and the outside heard through the hull. A touchdown (an A321's, tyres and reversers) when the wheels come down
//   * helicopters: a real recorded helicopter's rotor and turbines, by rotor speed and collective
//   * propeller airships: a light aircraft's flat-six idling and run up outside (crossfaded by the engines'
//     power, from the gondola's propellers), its cabin in flight at low and cruise power inside the gondola

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <cstdint>
#include <map>
#include <memory>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::aircraft {

struct Aircraft;
class AircraftSystem;

class AircraftAudio {
public:
    explicit AircraftAudio(redline::audio::AudioDevice& device);
    ~AircraftAudio();
    AircraftAudio(const AircraftAudio&) = delete;
    AircraftAudio& operator=(const AircraftAudio&) = delete;

    // Once a frame, after the simulation step. `listener` is the camera, `right` its right.
    void update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused);
    // The same from its parts (the checks drive this): `aboard` is the aircraft the player is inside (0: none).
    void update(const AircraftSystem& fleet, uint32_t aboard, const glm::vec3& listener, const glm::vec3& right,
                bool paused);

    // Whether an aircraft's engines are turning (a parked one with nobody at the controls is quiet).
    static bool enginesRunning(const Aircraft& a);
    // The engines' mean spool, 0 idle .. 1 take-off.
    static float meanN1(const Aircraft& a);

    // How loud each cabin recording plays for this phase (before the master level).
    struct CabinMix {
        float taxi = 0.0f, thrust = 0.0f, climb = 0.0f, cruise = 0.0f;
    };
    static CabinMix cabinMix(float n1, bool onGround, float sinceGround, float groundSpeed, float reverse);
    // The outside idle whine and take-off roar, as shares (0..1) for this spool.
    static float roarShare(float n1);
    // The Doppler pitch factor for a source closing on the listener at `closing` m/s (> 0 nearer).
    static float doppler(float closing);

    // For the checks: what's heard right now.
    int outsidePlaying() const;
    float cabinGain() const { return m_cabinGain; }
    const CabinMix& lastMix() const { return m_mix; }
    int touchdownsPlayed() const { return m_touchdowns; }
    // How many engines' worth of loudness a jet with `engines` engines makes (by sound power: two of
    // them +3 dB over one, four +6 dB).
    static float engineLoudness(int engines);

private:
    struct Slot {
        std::shared_ptr<redline::audio::LoopVoice> idle, roar;
        // A jet's: the roar of the engines on the other side, and the low rumble that carries furthest.
        std::shared_ptr<redline::audio::LoopVoice> roar2, rumble;
        bool seen = false;
    };
    redline::audio::AudioDevice& m_device;
    std::map<uint32_t, Slot> m_slots;
    std::shared_ptr<redline::audio::LoopVoice> m_taxi, m_thrust, m_climb, m_cruise;
    std::shared_ptr<redline::audio::LoopVoice> m_gondolaLow, m_gondolaCruise; // a propeller airship's cabin
    std::shared_ptr<redline::audio::LoopVoice> m_cabinRumble; // the engines' low rumble through a jet's floor
    redline::audio::ClipPtr m_touchdown;
    std::map<uint32_t, float> m_airborne; // each aircraft's seconds off the ground last frame (-1 on it)
    CabinMix m_mix;
    float m_cabinGain = 0.0f;
    int m_touchdowns = 0;

    void dropSlot(Slot& s);
};

} // namespace sandbox::aircraft
