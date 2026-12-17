#include "redline/Speech.h"
#include "redline/Log.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#if defined(_WIN32) && __has_include(<sapi.h>)
#define REDLINE_SAPI 1
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sapi.h>
#endif

namespace redline {

#if defined(REDLINE_SAPI)

// The voice lives on its own thread (COM likes that), fed one line at a time.
struct Speech::Impl {
    std::thread thread;
    std::mutex mutex;
    std::condition_variable wake;
    std::wstring pending;
    bool hasPending = false, quit = false, stopNow = false;
    int rate = 0;
    float volume = 1.0f;
    bool settingsChanged = true;
    std::atomic<bool> ready{false}, failed{false};

    Impl() { thread = std::thread([this] { run(); }); }
    ~Impl()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            quit = true;
        }
        wake.notify_one();
        thread.join();
    }

    void run()
    {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            failed = true;
            return;
        }
        // SpVoice and ISpVoice, spelled out so no extra library has to be linked.
        static const GUID kClsidSpVoice = {0x96749377, 0x3391, 0x11D2, {0x9E, 0xE3, 0x00, 0xC0, 0x4F, 0x79, 0x73, 0x96}};
        static const GUID kIidISpVoice = {0x6C44DF74, 0x72B9, 0x4992, {0xA1, 0xEC, 0xEF, 0x99, 0x6E, 0x04, 0x22, 0xD4}};
        ISpVoice* voice = nullptr;
        if (FAILED(CoCreateInstance(kClsidSpVoice, nullptr, CLSCTX_ALL, kIidISpVoice, reinterpret_cast<void**>(&voice))) ||
            !voice) {
            log::warn("Menu narration: no Windows speech voice available");
            failed = true;
            CoUninitialize();
            return;
        }
        ready = true;
        for (;;) {
            std::wstring text;
            bool speak = false, stop = false, apply = false;
            int r = 0;
            float v = 1.0f;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [&] { return quit || hasPending || stopNow || settingsChanged; });
                if (quit)
                    break;
                speak = hasPending;
                text = std::move(pending);
                hasPending = false;
                stop = stopNow;
                stopNow = false;
                apply = settingsChanged;
                settingsChanged = false;
                r = rate;
                v = volume;
            }
            if (apply) {
                voice->SetRate(std::clamp(r, -10, 10));
                voice->SetVolume(USHORT(std::clamp(v, 0.0f, 1.0f) * 100.0f));
            }
            if (stop)
                voice->Speak(L"", SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
            if (speak)
                voice->Speak(text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, nullptr);
        }
        voice->Speak(L"", SPF_PURGEBEFORESPEAK, nullptr);
        voice->Release();
        CoUninitialize();
    }
};

Speech::Speech() : m_impl(std::make_unique<Impl>()) {}
Speech::~Speech() = default;
bool Speech::available() const { return !m_impl->failed; }

void Speech::say(const std::string& text)
{
    if (m_impl->failed)
        return;
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), int(text.size()), nullptr, 0);
    std::wstring w(size_t(std::max(n, 0)), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), int(text.size()), w.data(), n);
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->pending = std::move(w);
        m_impl->hasPending = true;
    }
    m_impl->wake.notify_one();
}

void Speech::stop()
{
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->stopNow = true;
        m_impl->hasPending = false;
    }
    m_impl->wake.notify_one();
}

void Speech::setRate(int rate)
{
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        if (m_impl->rate == rate)
            return;
        m_impl->rate = rate;
        m_impl->settingsChanged = true;
    }
    m_impl->wake.notify_one();
}

void Speech::setVolume(float volume)
{
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        if (m_impl->volume == volume)
            return;
        m_impl->volume = volume;
        m_impl->settingsChanged = true;
    }
    m_impl->wake.notify_one();
}

#else

// No speech engine on this system: everything is silent.
struct Speech::Impl {};
Speech::Speech() : m_impl(std::make_unique<Impl>()) {}
Speech::~Speech() = default;
bool Speech::available() const { return false; }
void Speech::say(const std::string&) {}
void Speech::stop() {}
void Speech::setRate(int) {}
void Speech::setVolume(float) {}

#endif

} // namespace redline
