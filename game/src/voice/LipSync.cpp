#include "voice/LipSync.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace sandbox::voice {

const char* toString(Viseme v)
{
    static const char* names[] = {"X", "A", "B", "C", "D", "E", "F", "G", "H"};
    return size_t(v) < kVisemeCount ? names[size_t(v)] : "X";
}

Viseme visemeFromLetter(char c)
{
    if (c >= 'A' && c <= 'H')
        return Viseme(1 + (c - 'A'));
    return Viseme::X;
}

namespace {

constexpr float kHop = 0.01f;    // s between frames
constexpr float kWindow = 0.025f; // s per frame
constexpr float kMinRun = 0.04f;  // shapes shorter than this merge into the one before
constexpr float kLead = 0.03f;    // the lips move this far ahead of the sound
constexpr float kBlend = 0.07f;   // crossfade into the next shape over this long

// One-pole low-pass over the whole line.
std::vector<float> lowPass(const float* x, size_t n, float rate, float cutoff)
{
    std::vector<float> y(n);
    const float a = 1.0f - std::exp(-2.0f * 3.14159265f * cutoff / rate);
    float s = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        s += a * (x[i] - s);
        y[i] = s;
    }
    return y;
}

} // namespace

LipTrack analyseSpeech(const float* samples, size_t count, float sampleRate)
{
    LipTrack track;
    if (!samples || count == 0 || sampleRate <= 0.0f)
        return track;
    track.length = float(count) / sampleRate;
    const std::vector<float> low = lowPass(samples, count, sampleRate, 900.0f);
    const std::vector<float> mid = lowPass(samples, count, sampleRate, 3000.0f);
    const size_t hop = std::max<size_t>(1, size_t(kHop * sampleRate));
    const size_t win = std::max<size_t>(hop, size_t(kWindow * sampleRate));

    struct Frame {
        float rms, lowRatio, highRatio, zcr;
    };
    std::vector<Frame> frames;
    for (size_t start = 0; start < count; start += hop) {
        const size_t end = std::min(count, start + win);
        double all = 0.0, lo = 0.0, hi = 0.0;
        int crossings = 0;
        for (size_t i = start; i < end; ++i) {
            const double x = samples[i];
            all += x * x;
            lo += double(low[i]) * low[i];
            const double h = x - mid[i];
            hi += h * h;
            if (i > start && (samples[i] >= 0.0f) != (samples[i - 1] >= 0.0f))
                ++crossings;
        }
        const double len = double(std::max<size_t>(1, end - start));
        Frame f;
        f.rms = float(std::sqrt(all / len));
        f.lowRatio = all > 1e-12 ? float(lo / all) : 0.0f;
        f.highRatio = all > 1e-12 ? float(hi / all) : 0.0f;
        f.zcr = float(crossings) / float(len);
        frames.push_back(f);
    }
    // Loudness against the line's own loud parts (a whisper and a shout both use the whole range).
    std::vector<float> levels;
    for (const Frame& f : frames)
        levels.push_back(f.rms);
    std::vector<float> sorted = levels;
    std::sort(sorted.begin(), sorted.end());
    const float peak = std::max(1e-4f, sorted[size_t(float(sorted.size() - 1) * 0.95f)]);
    const float floor = std::max(peak * 0.1f, 2e-4f);

    std::vector<Viseme> shape(frames.size(), Viseme::X);
    for (size_t i = 0; i < frames.size(); ++i) {
        const Frame& f = frames[i];
        if (f.rms < floor)
            continue; // X for now (closures sorted out below)
        const float level = std::min(1.0f, f.rms / peak);
        // Hiss crosses zero far more often than a voice does (a voice: a few
        // per cent of samples at 22 kHz; an S: over a third).
        if (f.zcr > 0.3f) {
            shape[i] = f.highRatio > 0.25f ? Viseme::B : Viseme::G; // S, SH, T: teeth together / a flat F
        } else if (f.zcr > 0.15f) {
            shape[i] = level < 0.3f ? Viseme::G : Viseme::B; // half voice, half hiss: V, Z
        } else if (level > 0.72f) {
            shape[i] = f.lowRatio > 0.85f ? Viseme::E : Viseme::D;
        } else if (level > 0.42f) {
            shape[i] = f.lowRatio > 0.85f ? Viseme::E : Viseme::C;
        } else {
            shape[i] = f.lowRatio > 0.9f ? Viseme::F : Viseme::B;
        }
    }
    // A short drop to silence between sounds is the lips closing (P, B, M), not a rest.
    const size_t closure = size_t(0.09f / kHop);
    for (size_t i = 0; i < shape.size();) {
        if (shape[i] != Viseme::X) {
            ++i;
            continue;
        }
        size_t j = i;
        while (j < shape.size() && shape[j] == Viseme::X)
            ++j;
        if (i > 0 && j < shape.size() && j - i <= closure)
            std::fill(shape.begin() + long(i), shape.begin() + long(j), Viseme::A);
        i = j;
    }
    // Runs: merge the flickers.
    const size_t minRun = std::max<size_t>(1, size_t(kMinRun / kHop + 0.5f));
    for (size_t i = 0; i < shape.size();) {
        size_t j = i;
        while (j < shape.size() && shape[j] == shape[i])
            ++j;
        if (j - i < minRun && i > 0 && shape[i] != Viseme::A)
            std::fill(shape.begin() + long(i), shape.begin() + long(j), shape[i - 1]);
        i = j;
    }
    for (size_t i = 0; i < shape.size(); ++i)
        if (i == 0 || shape[i] != shape[i - 1])
            track.keys.push_back({float(i) * kHop, shape[i]});
    if (track.keys.empty() || track.keys.back().shape != Viseme::X)
        track.keys.push_back({track.length, Viseme::X});
    return track;
}

LipTrack parseLipText(const std::string& text)
{
    LipTrack track;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        float t = 0.0f;
        std::string letter;
        if (!(row >> t >> letter) || letter.empty())
            continue;
        if (!track.keys.empty() && t < track.keys.back().time)
            continue; // out of order: skip
        track.keys.push_back({t, visemeFromLetter(letter[0])});
    }
    if (!track.keys.empty())
        track.length = track.keys.back().time;
    return track;
}

LipTrack loadLipFile(const std::string& path)
{
    std::ifstream f(path);
    if (!f)
        return {};
    std::stringstream ss;
    ss << f.rdbuf();
    return parseLipText(ss.str());
}

VisemeWeights sampleLips(const LipTrack& track, float time)
{
    VisemeWeights w{};
    if (track.keys.empty()) {
        w[size_t(Viseme::X)] = 1.0f;
        return w;
    }
    const float t = time + kLead;
    size_t k = 0;
    while (k + 1 < track.keys.size() && track.keys[k + 1].time <= t)
        ++k;
    const Viseme now = t < track.keys[0].time ? Viseme::X : track.keys[k].shape;
    w[size_t(now)] = 1.0f;
    const VisemeKey* next = t < track.keys[0].time ? &track.keys[0] : k + 1 < track.keys.size() ? &track.keys[k + 1] : nullptr;
    if (next && next->shape != now) {
        const float into = t - (next->time - kBlend);
        if (into > 0.0f) {
            float u = std::clamp(into / kBlend, 0.0f, 1.0f);
            u = u * u * (3.0f - 2.0f * u);
            w[size_t(now)] = 1.0f - u;
            w[size_t(next->shape)] += u;
        }
    }
    return w;
}

const std::array<VisemeUnit, 4>& visemeUnits(Viseme v)
{
    static const std::array<std::array<VisemeUnit, 4>, kVisemeCount> table = {{
        {{{"", 0.0f}, {"", 0.0f}, {"", 0.0f}, {"", 0.0f}}},                                                          // X
        {{{"mouth-compression", 0.75f}, {"mouth-pursing", 0.1f}, {"", 0.0f}, {"", 0.0f}}},                           // A
        {{{"mouth-open", 0.12f}, {"mouth-part-later", 0.35f}, {"mouth-retraction", 0.18f}, {"", 0.0f}}},             // B
        {{{"mouth-open", 0.42f}, {"mouth-retraction", 0.2f}, {"mouth-part-later", 0.2f}, {"", 0.0f}}},               // C
        {{{"mouth-open", 0.85f}, {"mouth-part-later", 0.2f}, {"", 0.0f}, {"", 0.0f}}},                               // D
        {{{"mouth-open", 0.35f}, {"mouth-pursing", 0.35f}, {"", 0.0f}, {"", 0.0f}}},                                 // E
        {{{"mouth-pursing", 0.85f}, {"mouth-open", 0.12f}, {"", 0.0f}, {"", 0.0f}}},                                 // F
        {{{"mouth-elevation", 0.4f}, {"mouth-upward-retraction", 0.3f}, {"mouth-open", 0.08f}, {"", 0.0f}}},         // G
        {{{"mouth-open", 0.35f}, {"mouth-part-later", 0.25f}, {"mouth-retraction", 0.1f}, {"", 0.0f}}},              // H
    }};
    return table[std::min(size_t(v), kVisemeCount - 1)];
}

} // namespace sandbox::voice
