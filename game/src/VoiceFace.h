#pragma once
// A recorded line on a face. A take (assets/voice/<name>.flac) has a small text file beside it (<name>.mouth, written by
// tools/voice/mouths.py) saying when each sound of the line is made; this works out the mouth for any moment of it.
//
// Sounds aren't posed one after another: each reaches a little before and after itself and gives way to its neighbours in
// what it doesn't care about (the t of "too" is already round), while a few get their way whatever is next to them: m, b
// and p shut the lips, f and v put the lower lip under the teeth, s and sh keep the teeth together.
//
// No made-up voices: only takes by real people.

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace redline::audio {
class AudioDevice;
class SoundBank;
}

namespace sandbox {

struct MouthShape {
    float open = 0.0f, part = 0.0f, wide = 0.0f, raise = 0.0f, purse = 0.0f, press = 0.0f, tuck = 0.0f, tongueUp = 0.0f, tongueOut = 0.0f;
    float stress = 0.0f; // 0..1: a loud vowel (brows, cheeks and a small nod go with it)
    int word = 0;        // which loud vowel it is: no two get quite the same face
    bool pause = false;  // between phrases: when people blink
};

struct SpeechTrack {
    struct Sound {
        float start = 0.0f, end = 0.0f;
        std::string name;    // as mouths.py writes them: "ah", "m", "pau"
        float loud = 0.0f;
    };
    std::vector<Sound> sounds;
    std::string text;
    float length() const { return sounds.empty() ? 0.0f : sounds.back().end; }
    bool parse(const std::string& file); // the .mouth file's contents
    MouthShape at(float seconds) const;
};

// Teo's own takes: assets/voice/teo/<slot>.flac, the slot being the line itself (see slotOf).
class TeoVoice {
public:
    explicit TeoVoice(redline::audio::AudioDevice* device);
    ~TeoVoice();
    // "Your price, my son..." -> "your_price_my_son"
    static std::string slotOf(const std::string& line);
    // Says it if there is a take of it (after whatever he is saying now); false if there isn't one.
    bool say(const std::string& line);
    bool speaking() const { return m_now != nullptr || !m_next.empty(); }
    void stop();
    // Once a frame. `counted`: the game's own frames keep the time (captures), not the clock.
    void update(float dt, bool counted);
    // The mouth to show, while he speaks (else nullptr).
    const MouthShape* mouth() const { return m_now ? &m_shape : nullptr; }

private:
    void start(const std::string& slot);
    redline::audio::AudioDevice* m_device;
    std::unique_ptr<redline::audio::SoundBank> m_bank;
    std::map<std::string, SpeechTrack> m_tracks; // by slot: every line that has a take
    std::vector<std::string> m_next;
    const SpeechTrack* m_now = nullptr;
    std::shared_ptr<void> m_voice; // the OneShotVoice playing
    const void* m_playing = nullptr;
    std::chrono::steady_clock::time_point m_began;
    float m_t = 0.0f;
    MouthShape m_shape;
};

} // namespace sandbox
