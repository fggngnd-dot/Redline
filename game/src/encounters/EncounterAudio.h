#pragma once
// What the street events sound like, all from real recordings already in
// assets/sounds (credits in assets/sounds/CREDITS.md): screams, a body hitting
// the pavement, a crowd scattering, a bag snatched. And the lines people say:
// once vvslov records a slot (assets/voice/encounters/<slot>.flac, see
// docs/voice/encounters.md) it plays here; until then it's a subtitle only.
// No AI voices.

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::encounters {

struct Spoken;

class EncounterAudio {
public:
    explicit EncounterAudio(redline::audio::AudioDevice& device);
    ~EncounterAudio();
    // Once per frame, after the simulation: plays its cues, and the recorded takes of `lines`.
    void update(Simulation& sim, const std::vector<Spoken>& lines, const glm::vec3& listener, const glm::vec3& listenerRight, bool paused);
    int played() const { return m_played; }
    int voiced() const { return m_voiced; } // lines that had a recording

private:
    void play(const redline::audio::ClipPtr& clip, const glm::vec3& at, float gain, float pitch, float cutoff, float reach,
              const glm::vec3& listener, const glm::vec3& right);
    void playAny(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, float cutoff,
                 float reach, const glm::vec3& listener, const glm::vec3& right);

    redline::audio::AudioDevice& m_device;
    std::unique_ptr<redline::audio::SoundBank> m_voices; // assets/voice
    std::set<std::string> m_recorded;                    // slot names with a take in assets/voice/encounters
    std::vector<redline::audio::ClipPtr> m_scream, m_fall, m_panic, m_grab, m_whoosh;
    uint32_t m_seed = 0xe7c0;
    int m_played = 0, m_voiced = 0;
};

} // namespace sandbox::encounters
