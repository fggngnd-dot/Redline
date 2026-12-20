#pragma once
// What the city crews sound like, all from real recordings (assets/sounds/city/,
// credits in assets/sounds/CREDITS.md):
//   * a garbage truck: air brakes at each stop, carts banging as they're tipped
//     into the hopper, the packer blade grinding the load in after them
//   * a street sweeper's brooms scrubbing the gutter
//   * a flatbed tow truck backing up to the car (its beeper), the bed tilting
//     down and back, the winch hauling the car up
//   * a pothole crew shovelling hot patch out of the hot box and raking it in
//   * your own wheels thumping into a pothole (heard inside the car)
//   * a line truck's hydraulic pump whining as the boom and outriggers move
//   * rats squeaking as they bolt for their holes
//   * building sites: a ready-mix drum turning, an excavator's (and a boom truck's)
//     hydraulics, buckets of debris crashing into a dump truck's body
//   * a school bus's air brakes and its doors folding open at each stop
//   * landscapers: a walk-behind mower, a string trimmer and a backpack leaf blower
//   * after a storm: chainsaws limbing and bucking a fallen tree, the brush chipper chewing
//     through what's fed it, rounds of trunk thudding down, a pump truck's diesel trash pump,
//     a manhole lid dropped back into its frame
//   * TV news: a live truck's generator, the air compressor running its mast up, the
//     news helicopter's blades high overhead (the police helicopter's recording)
// The trucks' engines are the traffic's (CarAudio::traffic).
#include <redline/SoundBank.h>
#include <glm/vec3.hpp>
#include <memory>
#include <unordered_map>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::city {

class CityAudio {
public:
    explicit CityAudio(redline::audio::AudioDevice& device);
    // Once per frame, after the simulation.
    void update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& listenerRight, bool paused, float dt);

    // Since the start (for the checks).
    int tips() const { return m_tips; }
    int brakes() const { return m_brakes; }
    int bedMoves() const { return m_bedMoves; }
    int potholeThumps() const { return m_thumps; }
    int shovels() const { return m_shovels; }
    int ratSqueaks() const { return m_squeaks; }
    float nearestSqueak() const { return m_nearestSqueak; } // flat metres, closest squeak so far (tests)
    int rubbleDumps() const { return m_rubbleDumps; }
    int shutters() const { return m_shutters; }     // the medical examiner's camera
    int zips() const { return m_zips; }             // a body bag zipped shut
    int mailboxLids() const { return m_lids; }      // a mailbox lid clacking shut
    int busDoors() const { return m_busDoorsHeard; } // a school bus's doors (and brakes) at a stop
    // How loud each working loop is right now (0..1).
    float packerGain() const;
    float broomGain() const;
    float winchGain() const;
    float beeperGain() const;
    float rakeGain() const;
    float hydraulicGain() const;
    float mixerGain() const;
    float mowerGain() const;
    float trimmerGain() const;
    float blowerGain() const;
    float iceCreamTuneGain() const;
    float cartWheelsGain() const;
    float generatorGain() const;   // a news live truck's generator
    float compressorGain() const;  // its mast going up or down
    float newsRotorGain() const;
    float excavatorEngineGain() const { return m_exEngine.level; }
    float excavatorTracksGain() const { return m_exTracks.level; }
    float excavatorDigGain() const { return m_exDig.level; }
    int cabDoorsHeard() const { return m_cabDoorsHeard; }   // the news helicopter
    int vendorBells() const { return m_bellsHeard; } // a paletero's handlebar bells
    float chainsawGain() const { return m_chainsaw.level; }
    float chipperGain() const { return m_chipper.level; }
    float pumpGain() const { return m_pump.level; }
    int lidClanksHeard() const { return m_clanks; }
    int logDropsHeard() const { return m_logThuds; }

private:
    struct Seen {
        bool atStop = false;
        int phase = 0;
        bool hooking = false, loaded = false;
        float packing = 0.0f; // seconds the packer blade still runs
        float lift = 0.0f, outriggers = 0.0f; // line truck: where the boom and legs were
        std::vector<int> steps; // each laborer's job step
    };
    struct Loop {
        std::shared_ptr<redline::audio::LoopVoice> voice;
        float level = 0.0f; // smoothed
    };
    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                 const glm::vec3& right, float reach);
    void loop(Loop& l, float target, const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right, float reach, float dt);

    redline::audio::AudioDevice& m_device;
    std::vector<redline::audio::ClipPtr> m_tip, m_brake, m_bed, m_pothole, m_shovel, m_rat, m_rubble, m_shutter, m_zip, m_lid, m_busDoor, m_bells, m_doorOpen, m_doorShut;
    Loop m_packer, m_brooms, m_winch, m_beeper, m_rake, m_hydraulic, m_mixer, m_mower, m_trimmer, m_blower, m_tune, m_wheels;
    Loop m_generator, m_compressor, m_newsRotor, m_exEngine, m_exDig, m_exTracks;
    Loop m_chainsaw, m_chainsaw2, m_chipper, m_pump;
    std::vector<redline::audio::ClipPtr> m_manholeLid, m_logDrop;
    int m_clankCount = -1, m_clanks = 0, m_logCount = -1, m_logThuds = 0;
    std::unordered_map<uint32_t, float> m_exDoors; // each excavator's cab door, last time
    int m_cabDoorsHeard = 0;
    std::unordered_map<uint32_t, Seen> m_seen; // by crew id
    uint32_t m_seed = 0xc17e;
    int m_tips = 0, m_brakes = 0, m_bedMoves = 0, m_thumps = 0, m_shovels = 0;
    int m_potholeHits = -1; // the simulation's count last time (-1: not looked yet)
    int m_ratCount = -1, m_squeaks = 0;
    float m_nearestSqueak = 1e9f;
    int m_bucketCount = -1, m_rubbleDumps = 0;
    int m_photoCount = -1, m_shutters = 0, m_zipCount = -1, m_zips = 0, m_lidCount = -1, m_lids = 0;
    int m_busDoorCount = -1, m_busDoorsHeard = 0;
    int m_bellCount = -1, m_bellsHeard = 0;
};

} // namespace sandbox::city
