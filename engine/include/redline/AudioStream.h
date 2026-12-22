#pragma once
// A long recording played straight from disk: a radio song is minutes long,
// far too big to keep decoded in memory the way SoundBank keeps a gunshot.
// One worker thread decodes every open stream a couple of seconds ahead into
// its own ring buffer; the audio thread only copies samples out (no locks, no
// file access, no allocation). Same FLAC files and decoder (miniaudio) as SoundBank.
//
// Open a stream on the game thread (it returns at once; the worker opens the
// file and seeks), hand it to a voice, and let the game thread drop it when
// the voice is done with it, so the file is closed off the audio thread.

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace redline::audio {

class AudioStream {
public:
    // `path`: the full file path. `startSeconds`: where to start (a station's
    // song already playing when you tune in).
    static std::shared_ptr<AudioStream> open(const std::string& path, float sampleRate, double startSeconds = 0.0);
    ~AudioStream();
    AudioStream(const AudioStream&) = delete;
    AudioStream& operator=(const AudioStream&) = delete;

    // Audio thread: writes `frames` stereo frames into `out` (overwriting),
    // silence past the end or while the worker is behind. Returns how many
    // frames were real audio.
    int read(float* out, int frames);
    // Skips ahead without playing (a receiver catching up with its station).
    void skip(int frames);

    bool opened() const { return m_opened.load(std::memory_order_acquire); }
    bool failed() const { return m_failed.load(std::memory_order_acquire); }
    // Decoded to the end and every sample read (or failed).
    bool ended() const;
    double lengthSeconds() const { return m_length.load(std::memory_order_relaxed); }
    double positionSeconds() const;
    int underruns() const { return m_underruns.load(std::memory_order_relaxed); }
    const std::string& path() const { return m_path; }

    // Offline rendering (checks, demos, the mixdown tools): read() decodes on
    // the calling thread instead of waiting for the worker. Set before opening.
    static void setSynchronous(bool on);
    static bool synchronous();
    // How many streams are open right now (for the dev overlay and checks).
    static int openCount();

    // The worker: decode until the ring is full (or the file ends). Safe to
    // call from any thread; only one fill runs at a time per stream.
    void fill();

private:
    AudioStream(std::string path, float sampleRate, double startSeconds);
    bool openDecoder();
    size_t buffered() const;

    std::string m_path;
    float m_rate;
    double m_start;
    void* m_decoder = nullptr; // ma_decoder*, owned
    std::vector<float> m_ring; // stereo frames
    size_t m_capacity = 0;     // frames
    std::atomic<uint64_t> m_written{0}, m_read{0}; // frames, ever
    std::atomic<bool> m_opened{false}, m_failed{false}, m_eof{false};
    std::atomic<double> m_length{0.0};
    std::atomic<int> m_underruns{0};
    std::mutex m_fillMutex;
    std::vector<float> m_scratch;
};

// The length of a recording in seconds, without decoding it (0 if it isn't there).
double recordingSeconds(const std::string& path);

} // namespace redline::audio
