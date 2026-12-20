#pragma once
// The cast's voices on missions: each line of dialogue spoken out loud by
// the same offline neural voices as the police radio (Piper; Windows' own
// voices or espeak-ng without it), one voice per character, with a light
// phone-line filter for calls. AI voices are fine for dialogue (vvslov's
// rule: every *sound effect* must be a real recording; voices may be TTS).
//
// Lines are made on a worker thread. A mission's lines can be made ahead of
// time (prefetch) so a conversation doesn't wait on the voice.

#include "story/Missions.h"
#include "voice/LipSync.h"

#include <redline/Audio.h>

#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sandbox {
class SpeechEngine;
}

namespace sandbox::story {

// A gentle telephone sound on speech: 300-3400 Hz, a little compression.
std::vector<float> phoneLine(const std::vector<float>& speech, float sampleRate);

class MissionVoice {
public:
    explicit MissionVoice(redline::audio::AudioDevice* device);
    ~MissionVoice();
    MissionVoice(const MissionVoice&) = delete;
    MissionVoice& operator=(const MissionVoice&) = delete;

    void say(const SpokenLine& line);
    // Makes these lines' voices now (in the background), for later.
    void prefetch(const std::vector<SpokenLine>& lines);
    // Still saying (or about to say) something.
    bool speaking() const;
    void stop(); // a mission ended or failed: drop what's left
    // Lip sync: true while `cast` (a cast id, SpokenLine::cast) is saying a
    // line out loud, with the mouth shapes for this moment of it. The shapes
    // come from a recorded take's .lip file when there is one
    // (assets/voice/<cast>/<lipName(text)>.lip, made by tools/voice/make_lips.py
    // with Rhubarb Lip Sync), else from the sound itself (voice::analyseSpeech).
    bool lips(const std::string& cast, voice::VisemeWeights& out) const;
    // Who is saying something right now ("" = nobody).
    std::string speakingCast() const;
    // The file name (without .lip) for a line's text: a short hash, so a
    // script edit that changes the words needs a new take.
    static std::string lipName(const std::string& text);
    void update(float dt);
    float volume = 1.0f;

private:
    struct Clip {
        std::vector<float> samples;
        float rate = 22050.0f;
        voice::LipTrack lips;
    };
    class ClipVoice;
    void worker();
    static std::string key(const SpokenLine& l);
    void ensureStarted();

    redline::audio::AudioDevice* m_device;
    std::unique_ptr<SpeechEngine> m_engine;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<SpokenLine> m_todo;     // to make
    std::deque<std::string> m_queue;   // to play, in order (keys into m_made)
    std::deque<std::string> m_queueCast; // who says each of them
    std::string m_playingCast;
    voice::LipTrack m_playingLips;
    std::map<std::string, Clip> m_made;
    std::string m_making;
    bool m_quit = false;
    std::shared_ptr<ClipVoice> m_playing;
};

} // namespace sandbox::story
