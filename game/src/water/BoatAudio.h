#pragma once
// What boats and the water sound like, all from real recordings (assets/sounds/CREDITS.md):
//   * engines: a river boat's outboard heard from the bank, one heard from aboard at
//     full chat, a fishing boat ticking over, a marine diesel, a jet ski. Each boat's
//     own revs retune its recording; below ~2000 rpm the idle takes over
//   * the water against the hull: laps and knocks at rest, the rush past the bow under way
//   * splashes (going into the water, a hull slamming down off a wave), the gulp of a
//     boat going under, the bubbling of water pouring in through holes
//   * a swimmer's strokes, and the lake heard from under the surface

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::water {

struct Boat;
class BoatSystem;

enum class BoatEngineSound : int { None, Outboard, OutboardAboard, Diesel, JetSki };

class BoatAudio {
public:
    explicit BoatAudio(redline::audio::AudioDevice& device);
    ~BoatAudio();

    // The player in the water, as the sound hears it.
    struct InWater {
        bool swimming = false, under = false;
        float pace = 0.0f;
        glm::vec3 feet{0.0f};
    };
    // Once a frame, after the simulation step. `listener` is the camera, `right` its right.
    void update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused, float dt);
    // The same from its parts (the checks drive this): `mine` is the boat the player is aboard.
    void update(const BoatSystem& boats, const Boat* mine, const InWater& player, const glm::vec3& listener,
                const glm::vec3& right, bool paused);

    // How a boat's engine sounds (none for a canoe), and whether it is the one you're aboard.
    static BoatEngineSound engineSound(int model, bool aboard);
    // The recording's pitch for this many revs (1 = as recorded).
    static float enginePitch(BoatEngineSound s, float rpm, float maxRpm);

    // For the checks: engines being heard right now, and one-shots played so far.
    int enginesPlaying() const;
    int splashesPlayed() const { return m_splashes; }
    int gulpsPlayed() const { return m_gulps; }
    float bowRushGain() const { return m_bowRushGain; }
    float underwaterGain() const { return m_underGain; }

private:
    struct Slot {
        uint32_t boat = 0;
        BoatEngineSound sound = BoatEngineSound::None;
        std::shared_ptr<redline::audio::LoopVoice> engine, idle;
        bool seen = false;
    };
    redline::audio::AudioDevice& m_device;
    std::map<uint32_t, Slot> m_slots;
    std::shared_ptr<redline::audio::LoopVoice> m_hullSlap, m_bowRush, m_swim, m_underwater, m_bubbles;
    std::vector<redline::audio::ClipPtr> m_splashBig, m_splashSmall, m_gulp;
    std::map<uint32_t, float> m_lastSlam;
    std::map<uint32_t, bool> m_wasSunk;
    bool m_wasSwimming = false;
    uint32_t m_seed = 0x5eaf00du;
    int m_splashes = 0, m_gulps = 0;
    float m_bowRushGain = 0.0f, m_underGain = 0.0f;

    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain,
                 const glm::vec3& listener, const glm::vec3& right, float pitch = 1.0f);
    void dropSlot(Slot& s);
};

} // namespace sandbox::water
