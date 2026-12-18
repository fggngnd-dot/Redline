#include "DispatchRadio.h"

#include <redline/SoundBank.h>

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sapi.h>
#else
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace sandbox {

namespace fs = std::filesystem;

namespace {

constexpr float kPi = 3.14159265358979f;

// A two-pole filter (RBJ cookbook).
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    static Biquad lowPass(float hz, float rate, float q = 0.707f)
    {
        const float w = 2.0f * kPi * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        Biquad f;
        f.b0 = (1.0f - c) * 0.5f / a0;
        f.b1 = (1.0f - c) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0f * c / a0;
        f.a2 = (1.0f - alpha) / a0;
        return f;
    }
    static Biquad highPass(float hz, float rate, float q = 0.707f)
    {
        const float w = 2.0f * kPi * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        Biquad f;
        f.b0 = (1.0f + c) * 0.5f / a0;
        f.b1 = -(1.0f + c) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0f * c / a0;
        f.a2 = (1.0f - alpha) / a0;
        return f;
    }
    static Biquad peak(float hz, float rate, float gainDb, float q)
    {
        const float A = std::pow(10.0f, gainDb / 40.0f), w = 2.0f * kPi * hz / rate, c = std::cos(w);
        const float alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha / A;
        Biquad f;
        f.b0 = (1.0f + alpha * A) / a0;
        f.b1 = -2.0f * c / a0;
        f.b2 = (1.0f - alpha * A) / a0;
        f.a1 = -2.0f * c / a0;
        f.a2 = (1.0f - alpha / A) / a0;
        return f;
    }
    float operator()(float x)
    {
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

// Plain words only, for the speech engines that read raw text.
std::string clean(const std::string& said)
{
    const std::string text = radio::sayable(said);
    std::string out;
    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c == ' ' || c == ',' || c == '.' || c == '-' || c == '\'' || c == '!' || c == '?')
            out += ch;
        else if (c == ';' || c == ':' || c == '(' || c == ')')
            out += ',';
        else
            out += ' ';
    }
    return out;
}

std::string jsonString(const std::string& text)
{
    std::string out = "\"";
    for (char ch : text) {
        if (ch == '"' || ch == '\\')
            out += '\\';
        if (static_cast<unsigned char>(ch) < 0x20)
            ch = ' ';
        out += ch;
    }
    return out + "\"";
}

// A WAV file's 16-bit samples (mono, or the first channel), and its rate.
bool parseWav(const std::vector<unsigned char>& wav, std::vector<float>& samples, float& rate)
{
    if (wav.size() < 44 || std::memcmp(wav.data(), "RIFF", 4) != 0)
        return false;
    uint32_t sr = 22050;
    uint16_t channels = 1, bits = 16;
    size_t pos = 12, dataAt = 0, dataSize = 0;
    while (pos + 8 <= wav.size()) {
        uint32_t size = 0;
        std::memcpy(&size, &wav[pos + 4], 4);
        if (std::memcmp(&wav[pos], "fmt ", 4) == 0 && pos + 24 <= wav.size()) {
            std::memcpy(&channels, &wav[pos + 10], 2);
            std::memcpy(&sr, &wav[pos + 12], 4);
            std::memcpy(&bits, &wav[pos + 22], 2);
        }
        if (std::memcmp(&wav[pos], "data", 4) == 0) {
            dataAt = pos + 8;
            // Some writers stream with a 0 or bogus size: take what's there.
            dataSize = (size == 0 || dataAt + size > wav.size()) ? wav.size() - dataAt : size;
            break;
        }
        pos += 8 + size + (size & 1u);
    }
    if (!dataAt || bits != 16 || channels == 0)
        return false;
    const size_t count = dataSize / (2u * channels);
    samples.resize(count);
    for (size_t i = 0; i < count; ++i) {
        int16_t s = 0;
        std::memcpy(&s, &wav[dataAt + i * 2u * channels], 2);
        samples[i] = float(s) / 32768.0f;
    }
    rate = float(sr);
    return !samples.empty();
}

bool readFile(const fs::path& path, std::vector<unsigned char>& bytes)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

fs::path utf8Path(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }

// ---- Piper, kept running in the background ------------------------------------------
//
// One process per voice model, fed one line of JSON per thing to say
// ({"text": ..., "output_file": ...}); it writes the WAV and prints its path.

class PiperProcess {
public:
    PiperProcess(const fs::path& exe, const fs::path& model, float lengthScale, float noiseScale, float noiseW, float sentenceSilence)
    {
        std::vector<std::string> args = {exe.string(), "-q", "-m", model.string(), "--json-input",
                                         "--length_scale", std::to_string(lengthScale), "--noise_scale", std::to_string(noiseScale),
                                         "--noise_w", std::to_string(noiseW), "--sentence_silence", std::to_string(sentenceSilence)};
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE inRead = nullptr, outWrite = nullptr;
        if (!CreatePipe(&inRead, &m_in, &sa, 0))
            return;
        if (!CreatePipe(&m_out, &outWrite, &sa, 0)) {
            CloseHandle(inRead);
            return;
        }
        SetHandleInformation(m_in, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(m_out, HANDLE_FLAG_INHERIT, 0);
        std::wstring cmd = L"\"" + exe.wstring() + L"\" -q -m \"" + model.wstring() +
                           L"\" --json-input --length_scale " + std::to_wstring(lengthScale) + L" --noise_scale " +
                           std::to_wstring(noiseScale) + L" --noise_w " + std::to_wstring(noiseW) + L" --sentence_silence " +
                           std::to_wstring(sentenceSilence);
        STARTUPINFOW si{};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = inRead;
        si.hStdOutput = outWrite;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION pi{};
        const std::wstring dir = exe.parent_path().wstring();
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi)) {
            m_process = pi.hProcess;
            CloseHandle(pi.hThread);
            m_ok = true;
        }
        CloseHandle(inRead);
        CloseHandle(outWrite);
        (void)args;
#else
        int toChild[2], fromChild[2];
        if (pipe(toChild) != 0)
            return;
        if (pipe(fromChild) != 0) {
            close(toChild[0]);
            close(toChild[1]);
            return;
        }
        m_pid = fork();
        if (m_pid == 0) {
            dup2(toChild[0], 0);
            dup2(fromChild[1], 1);
            close(toChild[0]);
            close(toChild[1]);
            close(fromChild[0]);
            close(fromChild[1]);
            std::vector<char*> argv;
            for (std::string& a : args)
                argv.push_back(a.data());
            argv.push_back(nullptr);
            execv(argv[0], argv.data());
            _exit(127);
        }
        close(toChild[0]);
        close(fromChild[1]);
        if (m_pid < 0) {
            close(toChild[1]);
            close(fromChild[0]);
            return;
        }
        m_in = toChild[1];
        m_out = fromChild[0];
        m_ok = true;
#endif
    }

    ~PiperProcess()
    {
#ifdef _WIN32
        if (m_in)
            CloseHandle(m_in); // end of input: Piper finishes and exits
        if (m_process) {
            if (WaitForSingleObject(m_process, 2000) != WAIT_OBJECT_0)
                TerminateProcess(m_process, 0);
            CloseHandle(m_process);
        }
        if (m_out)
            CloseHandle(m_out);
#else
        if (m_in >= 0)
            close(m_in);
        if (m_pid > 0) {
            int status = 0;
            bool gone = false;
            for (int i = 0; i < 40 && !gone; ++i) {
                gone = waitpid(m_pid, &status, WNOHANG) != 0;
                if (!gone)
                    usleep(50000);
            }
            if (!gone) {
                kill(m_pid, SIGTERM);
                waitpid(m_pid, &status, 0);
            }
        }
        if (m_out >= 0)
            close(m_out);
#endif
    }

    bool ok() const { return m_ok; }

    // Says `text` into `wavPath`. False if Piper has died (it's not restarted).
    bool synthesize(const std::string& text, const fs::path& wavPath)
    {
        if (!m_ok)
            return false;
        const std::string line =
            "{\"text\": " + jsonString(clean(text)) + ", \"output_file\": " + jsonString(wavPath.string()) + "}\n";
        std::string reply;
        if (!writeAll(line) || !readLine(reply)) {
            m_ok = false;
            return false;
        }
        return true;
    }

private:
    bool writeAll(const std::string& s)
    {
#ifdef _WIN32
        DWORD done = 0;
        return WriteFile(m_in, s.data(), DWORD(s.size()), &done, nullptr) && done == s.size();
#else
        size_t at = 0;
        while (at < s.size()) {
            const ssize_t n = write(m_in, s.data() + at, s.size() - at);
            if (n <= 0)
                return false;
            at += size_t(n);
        }
        return true;
#endif
    }
    bool readLine(std::string& out)
    {
        char c = 0;
        for (;;) {
#ifdef _WIN32
            DWORD n = 0;
            if (!ReadFile(m_out, &c, 1, &n, nullptr) || n == 0)
                return false;
#else
            if (read(m_out, &c, 1) != 1)
                return false;
#endif
            if (c == '\n')
                return true;
            if (c != '\r')
                out += c;
        }
    }

    bool m_ok = false;
#ifdef _WIN32
    HANDLE m_in = nullptr, m_out = nullptr, m_process = nullptr;
#else
    int m_in = -1, m_out = -1;
    pid_t m_pid = -1;
#endif
};

// The voices (all from public-domain recordings): a clear, steady woman's
// voice for dispatch; men's voices and a woman's for the units.
struct VoiceModel {
    const char* file;
    float lengthScale; // < 1: a little quicker than the recording
    float noiseScale;  // how much the voice's tone varies
    float noiseW;      // how much the rhythm varies (ljspeech ships at 0.333: flat, like reading aloud)
    float sentenceSilence = 0.22f; // the pause between sentences, in seconds
};
// More variation than the voices ship with, so they sound like people talking
// rather than reading (checked with a speech recogniser: still word-perfect). Dispatch
// keeps its rhythm varied but its tone steadier and a touch slower: sharper words.
// Dispatch reads a callout the way scanner dispatchers do: unhurried (about two
// words a second), in short clipped sentences with a real beat between them.
constexpr VoiceModel kDispatcher[] = {{"en_US-ljspeech-high", 1.03f, 0.75f, 1.0f, 0.5f}, {"en_US-kristin-medium", 1.03f, 0.7f, 1.0f, 0.5f}};
constexpr VoiceModel kUnits[] = {
    {"en_US-john-medium", 0.95f, 0.8f, 1.0f, 0.3f}, {"en_US-bryce-medium", 0.95f, 0.8f, 1.0f, 0.3f}, {"en_US-kristin-medium", 0.95f, 0.8f, 1.0f, 0.3f}};

#ifdef _WIN32

// SPDFID_WaveFormatEx, spelled out here so no import library has to supply it.
const GUID kWaveFormatExId = {0xC31ADBAE, 0x527F, 0x4ff5, {0xA2, 0x30, 0xF6, 0x2B, 0xB6, 0x1F, 0xF7, 0x0C}};

// Windows' own voices, by gender (US English first).
struct SapiVoices {
    bool com = false;
    std::vector<ISpObjectToken*> female, male;
    SapiVoices() = default;
    SapiVoices(const SapiVoices&) = delete;
    SapiVoices& operator=(const SapiVoices&) = delete;
    ~SapiVoices()
    {
        for (ISpObjectToken* t : female)
            t->Release();
        for (ISpObjectToken* t : male)
            t->Release();
        if (com)
            CoUninitialize();
    }
    void load()
    {
        com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        auto find = [](const wchar_t* attributes, std::vector<ISpObjectToken*>& into) {
            ISpObjectTokenCategory* category = nullptr;
            if (FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_ISpObjectTokenCategory,
                                        reinterpret_cast<void**>(&category))) ||
                !category)
                return;
            IEnumSpObjectTokens* tokens = nullptr;
            if (SUCCEEDED(category->SetId(SPCAT_VOICES, FALSE)) &&
                SUCCEEDED(category->EnumTokens(attributes, nullptr, &tokens)) && tokens) {
                ISpObjectToken* token = nullptr;
                ULONG got = 0;
                while (tokens->Next(1, &token, &got) == S_OK && token)
                    into.push_back(token);
                tokens->Release();
            }
            category->Release();
        };
        find(L"Gender=Female;Language=409", female);
        find(L"Gender=Male;Language=409", male);
        if (female.empty())
            find(L"Gender=Female", female);
        if (male.empty())
            find(L"Gender=Male", male);
    }
};

bool sapiSpeak(SapiVoices& voices, const RadioLine& line, std::vector<float>& samples, float& rate)
{
    ISpVoice* voice = nullptr;
    if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(&voice))) || !voice)
        return false;
    // Dispatch: a woman's voice; units: a man's mostly, by their number.
    const bool dispatcher = line.voice == RadioVoice::Dispatcher || line.voice == RadioVoice::County;
    const bool female = dispatcher || (line.speaker % 4u == 3u);
    const std::vector<ISpObjectToken*>& pool = female && !voices.female.empty() ? voices.female
                                             : !voices.male.empty() ? voices.male : voices.female;
    if (!pool.empty())
        voice->SetVoice(pool[dispatcher ? (line.voice == RadioVoice::County ? pool.size() - 1 : 0) : line.speaker % pool.size()]);
    voice->SetRate(dispatcher ? 0 : 1);

    IStream* memory = nullptr;
    ISpStream* stream = nullptr;
    bool ok = false;
    if (SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &memory)) &&
        SUCCEEDED(CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_ALL, IID_ISpStream, reinterpret_cast<void**>(&stream)))) {
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = 22050;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2;
        format.nAvgBytesPerSec = 44100;
        if (SUCCEEDED(stream->SetBaseStream(memory, kWaveFormatExId, &format)) && SUCCEEDED(voice->SetOutput(stream, TRUE))) {
            const std::string plain = clean(line.text);
            const int n = MultiByteToWideChar(CP_UTF8, 0, plain.c_str(), -1, nullptr, 0);
            std::wstring wide(size_t(std::max(n, 1)), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, plain.c_str(), -1, wide.data(), n);
            if (SUCCEEDED(voice->Speak(wide.c_str(), SPF_DEFAULT | SPF_IS_NOT_XML, nullptr))) {
                STATSTG stat{};
                memory->Stat(&stat, STATFLAG_NONAME);
                std::vector<int16_t> pcm(size_t(stat.cbSize.QuadPart) / 2);
                LARGE_INTEGER start{};
                memory->Seek(start, STREAM_SEEK_SET, nullptr);
                ULONG read = 0;
                if (!pcm.empty())
                    memory->Read(pcm.data(), ULONG(pcm.size() * 2), &read);
                pcm.resize(read / 2);
                samples.resize(pcm.size());
                for (size_t i = 0; i < pcm.size(); ++i)
                    samples[i] = float(pcm[i]) / 32768.0f;
                rate = 22050.0f;
                ok = !samples.empty();
            }
            voice->SetOutput(nullptr, FALSE);
        }
    }
    if (stream)
        stream->Release();
    if (memory)
        memory->Release();
    voice->Release();
    return ok;
}

#else

// espeak-ng, if installed, as a separate program writing a WAV to its output.
bool espeakSpeak(const RadioLine& line, std::vector<float>& samples, float& rate)
{
    static const char* kUnitVoices[] = {"en-us+m3", "en-us+m1", "en-us+m4", "en-us+f2"};
    const bool dispatcher = line.voice == RadioVoice::Dispatcher || line.voice == RadioVoice::County;
    const std::string voice = line.voice == RadioVoice::County ? "en-us+f4" : dispatcher ? "en-us+f3" : kUnitVoices[line.speaker % 4u];
    const std::string command = "espeak-ng -v " + voice + " -s " + (dispatcher ? "155" : "165") + " --stdout '" +
                                clean(line.text) + "' 2>/dev/null";
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe)
        return false;
    std::vector<unsigned char> wav;
    unsigned char buffer[8192];
    size_t got = 0;
    while ((got = fread(buffer, 1, sizeof buffer, pipe)) > 0)
        wav.insert(wav.end(), buffer, buffer + got);
    pclose(pipe);
    return parseWav(wav, samples, rate);
}

#endif

} // namespace

// ---- The speech engine ---------------------------------------------------------------

struct SpeechEngine::Impl {
    fs::path piperExe;
    fs::path voiceDir;
    fs::path scratch;
    std::vector<VoiceModel> dispatcher, units;            // the ones that are installed
    std::vector<std::unique_ptr<PiperProcess>> processes; // started on first use, one per model
    std::vector<std::string> processModels;
    uint32_t counter = 0;
#ifdef _WIN32
    std::unique_ptr<SapiVoices> sapi; // made on the thread that speaks (COM is per thread)
#endif
    std::string backend = "no speech engine";
    bool loggedFallback = false;

    PiperProcess* piperFor(const VoiceModel& v)
    {
        // One process per model and settings (dispatch and a unit can share a model at different paces).
        const std::string key = std::string(v.file) + "|" + std::to_string(v.lengthScale) + "|" + std::to_string(v.noiseScale) + "|" +
                                std::to_string(v.sentenceSilence);
        for (size_t i = 0; i < processModels.size(); ++i)
            if (processModels[i] == key)
                return processes[i]->ok() ? processes[i].get() : nullptr;
        processModels.push_back(key);
        processes.push_back(std::make_unique<PiperProcess>(piperExe, voiceDir / (std::string(v.file) + ".onnx"), v.lengthScale, v.noiseScale,
                                                           v.noiseW, v.sentenceSilence));
        return processes.back()->ok() ? processes.back().get() : nullptr;
    }
};

SpeechEngine::SpeechEngine() : m(std::make_unique<Impl>())
{
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN); // a voice process that dies mustn't take the game with it
#endif
    m->voiceDir = utf8Path(redline::assetPath("voices"));
#ifdef _WIN32
    m->piperExe = m->voiceDir / "piper" / "piper.exe";
#else
    m->piperExe = m->voiceDir / "piper" / "piper";
#endif
    std::error_code ec;
    if (fs::is_regular_file(m->piperExe, ec)) {
        auto have = [&](const VoiceModel& v) {
            return fs::is_regular_file(m->voiceDir / (std::string(v.file) + ".onnx"), ec) &&
                   fs::is_regular_file(m->voiceDir / (std::string(v.file) + ".onnx.json"), ec);
        };
        for (const VoiceModel& v : kDispatcher)
            if (have(v))
                m->dispatcher.push_back(v);
        for (const VoiceModel& v : kUnits)
            if (have(v))
                m->units.push_back(v);
    }
    if (!m->dispatcher.empty() || !m->units.empty()) {
        m->backend = "Piper neural voices";
        m->scratch = fs::temp_directory_path(ec) / ("redline-radio-" + std::to_string(uintptr_t(this) & 0xFFFFFFu));
        fs::create_directories(m->scratch, ec);
    } else {
#ifdef _WIN32
        m->backend = "Windows speech";
#else
        m->backend = "espeak-ng";
#endif
    }
}

SpeechEngine::~SpeechEngine()
{
    m->processes.clear();
    std::error_code ec;
    if (!m->scratch.empty())
        fs::remove_all(m->scratch, ec);
}

std::string SpeechEngine::backend() const { return m->backend; }

bool SpeechEngine::speak(const RadioLine& line, std::vector<float>& samples, float& rate)
{
    samples.clear();
    if (line.text.empty())
        return false;
    // Piper first.
    const bool dispatcher = line.voice == RadioVoice::Dispatcher || line.voice == RadioVoice::County;
    const std::vector<VoiceModel>& pool = dispatcher && !m->dispatcher.empty() ? m->dispatcher
                                        : !m->units.empty() ? m->units : m->dispatcher;
    if (!pool.empty()) {
        // Dispatch keeps her voice; each unit always gets the same one of the others.
        // The county's dispatcher is the other woman's voice.
        const VoiceModel& v = dispatcher ? pool[line.voice == RadioVoice::County ? pool.size() - 1 : 0] : pool[line.speaker % pool.size()];
        if (PiperProcess* p = m->piperFor(v)) {
            const fs::path wav = m->scratch / ("line" + std::to_string(m->counter++ % 8u) + ".wav");
            std::vector<unsigned char> bytes;
            if (p->synthesize(line.text, wav) && readFile(wav, bytes) && parseWav(bytes, samples, rate))
                return true;
        }
        if (!m->loggedFallback) {
            redline::log::warn("Police radio: the Piper voice didn't answer; using the system voice");
            m->loggedFallback = true;
        }
    }
#ifdef _WIN32
    if (!m->sapi) {
        m->sapi = std::make_unique<SapiVoices>();
        m->sapi->load();
    }
    return sapiSpeak(*m->sapi, line, samples, rate);
#else
    return espeakSpeak(line, samples, rate);
#endif
}

// ---- The radio effect ---------------------------------------------------------------

std::vector<float> radioTransmission(const std::vector<float>& speech, float rate, uint32_t seed, RadioVoice voice)
{
    // The radio's own noises are real recordings (a walkie-talkie keying up,
    // its squelch tail, static between stations); only the voice is TTS.
    auto& bank = redline::audio::SoundBank::shared();
    const auto tails = bank.takes("radio/squelch_tail");
    const redline::audio::ClipPtr keyUp = bank.get("radio/key_up"), hissClip = bank.get("radio/static");
    const bool field = voice != RadioVoice::Dispatcher; // a car radio or a shoulder mic: a touch rougher
    std::vector<float> out;
    auto at = [&](float seconds) { return size_t(seconds * rate); };
    auto append = [&](const redline::audio::ClipPtr& clip, float gain) {
        if (!clip)
            return;
        const double step = double(clip->rate) / double(rate);
        for (double f = 0.0; f < double(clip->frames()); f += step)
            out.push_back(clip->mono(f) * gain);
    };

    // Keying up.
    append(keyUp, field ? 0.22f : 0.15f);
    for (size_t i = 0; i < at(0.06f); ++i)
        out.push_back(0.0f);

    // The voice, levelled by its loudness (not its loudest peak), so every speaker sits at the same volume.
    double energy = 0.0;
    size_t voiced = 0;
    for (float s : speech)
        if (std::abs(s) > 0.01f) {
            energy += double(s) * s;
            ++voiced;
        }
    const float rms = voiced ? float(std::sqrt(energy / double(voiced))) : 0.1f;
    const float gain = std::min(0.2f / std::max(rms, 1e-4f), 12.0f);
    const size_t voiceStart = out.size();
    for (float s : speech)
        out.push_back(s * gain);
    for (size_t i = 0; i < at(0.08f); ++i)
        out.push_back(0.0f);
    const size_t voiceEnd = out.size();
    // Letting go: the squelch tail.
    if (!tails.empty())
        append(tails[seed % tails.size()], field ? 0.3f : 0.2f);

    // The radio: the band speech is understood in, opened up to where consonants
    // live (s, t, k, f sit at 3-7 kHz; dispatch's console line is cleaner than a car
    // radio), the boxy low-mids cut so vowels don't smear, a lift for presence,
    // gentle compression, and faint recorded static under the voice. Nothing that covers words.
    const float low = field ? 260.0f : 190.0f, high = std::min(field ? 4400.0f : 6000.0f, rate * 0.45f);
    Biquad hp1 = Biquad::highPass(low, rate), hp2 = Biquad::highPass(low, rate);
    Biquad lp1 = Biquad::lowPass(high, rate), lp2 = Biquad::lowPass(high, rate);
    Biquad mud = Biquad::peak(380.0f, rate, field ? -4.0f : -5.0f, 0.8f);
    Biquad presence = Biquad::peak(2900.0f, rate, field ? 4.0f : 4.5f, 0.8f);
    Biquad air = Biquad::peak(field ? 3900.0f : 5200.0f, rate, field ? 1.5f : 2.0f, 1.0f);
    const float drive = field ? 1.5f : 1.15f, norm = std::tanh(drive);
    double hissPos = hissClip ? double(seed % 9973u) / 9973.0 * double(hissClip->frames()) : 0.0;
    const double hissStep = hissClip ? double(hissClip->rate) / double(rate) : 0.0;
    for (size_t i = 0; i < out.size(); ++i) {
        float s = out[i];
        if (i >= voiceStart && i < voiceEnd) {
            s = std::tanh(s * drive) / norm * 0.75f; // quiet syllables come up, peaks stay put
            if (hissClip) {
                s += hissClip->mono(hissPos) * (field ? 0.06f : 0.03f);
                hissPos += hissStep;
                if (hissPos >= double(hissClip->frames() - 1))
                    hissPos = 0.0;
            }
        }
        s = air(presence(mud(lp2(lp1(hp2(hp1(s)))))));
        out[i] = std::clamp(s, -0.98f, 0.98f);
    }
    return out;
}

// ---- Playing it ---------------------------------------------------------------------

class DispatchRadio::ClipVoice final : public redline::audio::Voice {
public:
    ClipVoice(std::vector<float> samples, float rate, float volume) : m_samples(std::move(samples)), m_rate(rate), m_volume(volume) {}
    void render(float* out, int frames, float sampleRate) override
    {
        const double step = double(m_rate) / double(sampleRate);
        for (int f = 0; f < frames; ++f) {
            const size_t i = size_t(m_pos);
            if (i + 1 >= m_samples.size()) {
                m_done = true;
                return;
            }
            const float t = float(m_pos - double(i));
            const float s = (m_samples[i] * (1.0f - t) + m_samples[i + 1] * t) * m_volume;
            out[f * 2] += s;
            out[f * 2 + 1] += s;
            m_pos += step;
        }
    }
    bool finished() const override { return m_done; }

private:
    std::vector<float> m_samples;
    float m_rate;
    float m_volume;
    double m_pos = 0.0;
    std::atomic<bool> m_done{false};
};

DispatchRadio::DispatchRadio(redline::audio::AudioDevice* device) : m_device(device)
{
    if (m_device && m_device->running()) {
        m_engine = std::make_unique<SpeechEngine>();
        redline::log::info("Police radio voice: " + m_engine->backend());
        m_thread = std::thread([this] { worker(); });
    }
}

DispatchRadio::~DispatchRadio()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    if (m_device) {
        if (m_playing)
            m_device->remove(m_playing.get());
        if (m_playingOverlap)
            m_device->remove(m_playingOverlap.get());
    }
}

std::string DispatchRadio::backend() const { return m_engine ? m_engine->backend() : "off"; }

void DispatchRadio::say(const RadioLine& line)
{
    if (!enabled || !m_thread.joinable() || line.text.empty())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (line.urgent)
            m_todo.push_front(line);
        else
            m_todo.push_back(line);
        // Backed up: background chatter goes first, then the oldest news.
        while (m_todo.size() + m_ready.size() > 8 && !m_todo.empty()) {
            auto chatter = std::find_if(m_todo.begin(), m_todo.end(), [](const RadioLine& l) { return l.overlap; });
            if (chatter != m_todo.end())
                m_todo.erase(chatter);
            else
                m_todo.pop_front();
        }
    }
    m_wake.notify_one();
}

void DispatchRadio::worker()
{
    // Load the voices now (a second or two each), so the first call isn't late.
    {
        std::vector<float> scratch;
        float rate = 0.0f;
        RadioLine warm;
        warm.text = "Ready.";
        m_engine->speak(warm, scratch, rate);
        warm.voice = RadioVoice::Officer;
        for (uint32_t k = 0; k < 3; ++k) {
            warm.speaker = k;
            m_engine->speak(warm, scratch, rate);
        }
    }
    for (;;) {
        RadioLine line;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_quit || !m_todo.empty(); });
            if (m_quit)
                return;
            line = std::move(m_todo.front());
            m_todo.pop_front();
        }
        std::vector<float> speech;
        float rate = 22050.0f;
        if (!m_engine->speak(line, speech, rate))
            speech.assign(size_t(rate * 0.3f), 0.0f); // no voice at all: just the key-up
        Clip clip;
        clip.rate = rate;
        clip.overlap = line.overlap;
        clip.samples = radioTransmission(speech, rate, uint32_t(line.text.size()) * 2654435761u ^ m_seed++, line.voice);
        std::lock_guard<std::mutex> lock(m_mutex);
        (line.overlap ? m_readyOverlap : m_ready).push_back(std::move(clip));
    }
}

void DispatchRadio::update(float dt)
{
    if (!m_device)
        return;
    if (m_playing && m_playing->finished()) {
        m_device->remove(m_playing.get());
        m_playing.reset();
        m_gap = 0.35f; // a breath between transmissions
    }
    if (m_playingOverlap && m_playingOverlap->finished()) {
        m_device->remove(m_playingOverlap.get());
        m_playingOverlap.reset();
        m_gap = 0.5f;
    }
    m_gap = std::max(0.0f, m_gap - dt);
    Clip main, side;
    bool startMain = false, startSide = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        // One voice on the air at a time: the main traffic first, background traffic
        // only in the quiet between (it never talks over a call).
        if (!m_playing && !m_playingOverlap && m_gap <= 0.0f && !m_ready.empty()) {
            main = std::move(m_ready.front());
            m_ready.pop_front();
            startMain = true;
        } else if (!m_playing && !m_playingOverlap && m_gap <= 0.0f && m_ready.empty() && !m_readyOverlap.empty() &&
                   std::none_of(m_todo.begin(), m_todo.end(), [](const RadioLine& l) { return !l.overlap; })) {
            side = std::move(m_readyOverlap.front());
            m_readyOverlap.pop_front();
            startSide = true;
        }
    }
    if (!enabled)
        return;
    if (startMain) {
        m_playing = std::make_shared<ClipVoice>(std::move(main.samples), main.rate, volume.load());
        m_device->add(m_playing);
    }
    if (startSide) {
        m_playingOverlap = std::make_shared<ClipVoice>(std::move(side.samples), side.rate, volume.load() * 0.7f);
        m_device->add(m_playingOverlap);
    }
}

} // namespace sandbox
