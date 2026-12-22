#include "redline/AudioStream.h"

#include "redline/Log.h"

#include "miniaudio.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <thread>

namespace redline::audio {

namespace {

std::atomic<bool> g_synchronous{false};
std::atomic<int> g_open{0};

// The one decoding thread: tops every open stream up, then naps.
class StreamWorker {
public:
    static StreamWorker& get()
    {
        static StreamWorker worker;
        return worker;
    }

    void add(const std::shared_ptr<AudioStream>& s)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_streams.push_back(s);
            if (!m_thread.joinable())
                m_thread = std::thread([this] { run(); });
        }
        m_wake.notify_one();
    }

    ~StreamWorker()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_one();
        if (m_thread.joinable())
            m_thread.join();
    }

private:
    void run()
    {
        std::vector<std::shared_ptr<AudioStream>> live;
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_wake.wait_for(lock, std::chrono::milliseconds(8));
                if (m_stop)
                    return;
                live.clear();
                // Streams nobody holds any more are dropped here.
                auto end = std::remove_if(m_streams.begin(), m_streams.end(),
                                          [](const std::weak_ptr<AudioStream>& w) { return w.expired(); });
                m_streams.erase(end, m_streams.end());
                for (const auto& w : m_streams)
                    if (auto s = w.lock())
                        live.push_back(std::move(s));
            }
            for (const auto& s : live)
                s->fill();
            // Dropping the last hold on a stream closes its file here, on the worker.
            live.clear();
        }
    }

    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::vector<std::weak_ptr<AudioStream>> m_streams;
    std::thread m_thread;
    bool m_stop = false;
};

} // namespace

void AudioStream::setSynchronous(bool on) { g_synchronous = on; }
bool AudioStream::synchronous() { return g_synchronous.load(); }
int AudioStream::openCount() { return g_open.load(); }

std::shared_ptr<AudioStream> AudioStream::open(const std::string& path, float sampleRate, double startSeconds)
{
    std::shared_ptr<AudioStream> s(new AudioStream(path, sampleRate, std::max(0.0, startSeconds)));
    if (!g_synchronous)
        StreamWorker::get().add(s);
    return s;
}

AudioStream::AudioStream(std::string path, float sampleRate, double startSeconds)
    : m_path(std::move(path)), m_rate(sampleRate), m_start(startSeconds)
{
    m_capacity = size_t(std::max(1.0f, sampleRate) * 2.5f); // 2.5 s ahead
    m_ring.assign(m_capacity * 2, 0.0f);
    m_scratch.assign(4096 * 2, 0.0f);
    ++g_open;
}

AudioStream::~AudioStream()
{
    if (m_decoder) {
        ma_decoder_uninit(static_cast<ma_decoder*>(m_decoder));
        delete static_cast<ma_decoder*>(m_decoder);
    }
    --g_open;
}

bool AudioStream::openDecoder()
{
    auto* dec = new ma_decoder;
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 2, ma_uint32(m_rate));
    if (ma_decoder_init_file(m_path.c_str(), &config, dec) != MA_SUCCESS) {
        delete dec;
        static std::mutex once;
        std::lock_guard<std::mutex> lock(once);
        log::warn("Radio: couldn't open " + m_path);
        return false;
    }
    m_decoder = dec;
    ma_uint64 frames = 0;
    if (ma_decoder_get_length_in_pcm_frames(dec, &frames) == MA_SUCCESS)
        m_length = double(frames) / double(m_rate);
    if (m_start > 0.0) {
        const ma_uint64 at = ma_uint64(m_start * double(m_rate));
        if (frames > 0 && at >= frames)
            m_eof = true;
        else if (ma_decoder_seek_to_pcm_frame(dec, at) != MA_SUCCESS)
            m_eof = true;
    }
    return true;
}

size_t AudioStream::buffered() const
{
    return size_t(m_written.load(std::memory_order_acquire) - m_read.load(std::memory_order_acquire));
}

void AudioStream::fill()
{
    std::lock_guard<std::mutex> lock(m_fillMutex);
    if (m_failed.load())
        return;
    if (!m_opened.load()) {
        if (!openDecoder()) {
            m_eof = true;
            m_failed.store(true, std::memory_order_release);
            m_opened.store(true, std::memory_order_release);
            return;
        }
        m_opened.store(true, std::memory_order_release);
    }
    auto* dec = static_cast<ma_decoder*>(m_decoder);
    while (!m_eof.load(std::memory_order_relaxed)) {
        const size_t space = m_capacity - buffered();
        if (space < 1024)
            break;
        const size_t want = std::min<size_t>(space, 4096);
        ma_uint64 got = 0;
        const ma_result r = ma_decoder_read_pcm_frames(dec, m_scratch.data(), want, &got);
        const uint64_t w = m_written.load(std::memory_order_relaxed);
        for (size_t i = 0; i < size_t(got);) {
            const size_t at = size_t((w + i) % m_capacity);
            const size_t run = std::min(size_t(got) - i, m_capacity - at);
            std::memcpy(&m_ring[at * 2], &m_scratch[i * 2], run * 2 * sizeof(float));
            i += run;
        }
        m_written.store(w + got, std::memory_order_release);
        if (got < want || (r != MA_SUCCESS && got == 0))
            m_eof.store(true, std::memory_order_release);
    }
}

int AudioStream::read(float* out, int frames)
{
    if (frames <= 0)
        return 0;
    size_t avail = buffered();
    if (g_synchronous.load(std::memory_order_relaxed) && avail < size_t(frames) && !m_eof.load()) {
        fill();
        avail = buffered();
    }
    const size_t n = std::min(avail, size_t(frames));
    const uint64_t r = m_read.load(std::memory_order_relaxed);
    for (size_t i = 0; i < n;) {
        const size_t at = size_t((r + i) % m_capacity);
        const size_t run = std::min(n - i, m_capacity - at);
        std::memcpy(out + i * 2, &m_ring[at * 2], run * 2 * sizeof(float));
        i += run;
    }
    if (n < size_t(frames)) {
        std::memset(out + n * 2, 0, (size_t(frames) - n) * 2 * sizeof(float));
        if (m_opened.load(std::memory_order_acquire) && !m_eof.load(std::memory_order_acquire))
            m_underruns.fetch_add(1, std::memory_order_relaxed);
    }
    m_read.store(r + n, std::memory_order_release);
    return int(n);
}

void AudioStream::skip(int frames)
{
    if (frames <= 0)
        return;
    if (g_synchronous.load(std::memory_order_relaxed)) {
        float tmp[512 * 2];
        while (frames > 0) {
            const int n = std::min(frames, 512);
            if (read(tmp, n) < n)
                return;
            frames -= n;
        }
        return;
    }
    const size_t n = std::min(buffered(), size_t(frames));
    m_read.fetch_add(n, std::memory_order_release);
}

bool AudioStream::ended() const
{
    if (m_failed.load(std::memory_order_acquire))
        return true;
    return m_eof.load(std::memory_order_acquire) && buffered() == 0;
}

double AudioStream::positionSeconds() const
{
    return m_start + double(m_read.load(std::memory_order_relaxed)) / double(m_rate);
}

double recordingSeconds(const std::string& path)
{
    ma_decoder dec;
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_file(path.c_str(), &config, &dec) != MA_SUCCESS)
        return 0.0;
    ma_uint64 frames = 0;
    double seconds = 0.0;
    if (ma_decoder_get_length_in_pcm_frames(&dec, &frames) == MA_SUCCESS && dec.outputSampleRate > 0)
        seconds = double(frames) / double(dec.outputSampleRate);
    ma_decoder_uninit(&dec);
    return seconds;
}

} // namespace redline::audio
