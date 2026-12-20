#include "redline/Reverb.h"

#include "redline/Log.h"
#include "redline/SoundBank.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace redline::audio {

using cf = std::complex<float>;

const char* spaceName(Space s)
{
    switch (s) {
    case Space::Street: return "street";
    case Space::Alley: return "alley";
    case Space::Room: return "room";
    case Space::Stairwell: return "stairwell";
    case Space::Underpass: return "underpass";
    case Space::Tunnel: return "tunnel";
    case Space::Garage: return "garage";
    case Space::Hall: return "hall";
    case Space::Woods: return "woods";
    case Space::Car: return "car";
    default: return "";
    }
}

const char* spaceRecording(Space s)
{
    static const char* names[kSpaces] = {"reverb/street", "reverb/alley",  "reverb/room",   "reverb/stairwell", "reverb/underpass",
                                         "reverb/tunnel", "reverb/garage", "reverb/hall",   "reverb/woods",     "reverb/car"};
    const int i = int(s);
    return i >= 0 && i < kSpaces ? names[i] : "";
}

// ---- FFT ------------------------------------------------------------------------

Fft::Fft(int size) : m_n(size), m_rev(size_t(size)), m_tw(size_t(size / 2))
{
    int bits = 0;
    while ((1 << bits) < size)
        ++bits;
    for (int i = 0; i < size; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            r |= ((i >> b) & 1) << (bits - 1 - b);
        m_rev[size_t(i)] = r;
    }
    for (int i = 0; i < size / 2; ++i) {
        const double a = -2.0 * 3.14159265358979323846 * double(i) / double(size);
        m_tw[size_t(i)] = cf(float(std::cos(a)), float(std::sin(a)));
    }
}

void Fft::run(cf* d, bool inverse) const
{
    const int n = m_n;
    for (int i = 0; i < n; ++i) {
        const int r = m_rev[size_t(i)];
        if (r > i)
            std::swap(d[i], d[r]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const int half = len >> 1, step = n / len;
        for (int i = 0; i < n; i += len)
            for (int j = 0; j < half; ++j) {
                const cf w = m_tw[size_t(j * step)];
                const float wr = w.real(), wi = inverse ? -w.imag() : w.imag();
                const cf b = d[i + j + half];
                const float vr = b.real() * wr - b.imag() * wi, vi = b.real() * wi + b.imag() * wr;
                const cf u = d[i + j];
                d[i + j] = cf(u.real() + vr, u.imag() + vi);
                d[i + j + half] = cf(u.real() - vr, u.imag() - vi);
            }
    }
    if (inverse) {
        const float s = 1.0f / float(n);
        for (int i = 0; i < n; ++i)
            d[i] *= s;
    }
}

void Fft::forward(cf* data) const { run(data, false); }
void Fft::inverse(cf* data) const { run(data, true); }

// ---- Partitioned convolution ------------------------------------------------------

PartitionedConvolver::PartitionedConvolver(const float* irL, const float* irR, int length, int block,
                                           std::shared_ptr<const Fft> fft)
    : m_block(block), m_bins(block + 1), m_parts(std::max(1, (length + block - 1) / block)), m_fft(std::move(fft))
{
    const int n = 2 * block, K = m_bins;
    m_h.assign(size_t(m_parts * 4 * K), 0.0f);
    m_work.assign(size_t(n), cf(0.0f, 0.0f));
    for (int p = 0; p < m_parts; ++p) {
        std::fill(m_work.begin(), m_work.end(), cf(0.0f, 0.0f));
        for (int i = 0; i < block; ++i) {
            const int k = p * block + i;
            if (k < length)
                m_work[size_t(i)] = cf(irL[k], irR[k]);
        }
        m_fft->forward(m_work.data());
        float* h = &m_h[size_t(p * 4 * K)];
        split(m_work.data(), h, h + K, h + 2 * K, h + 3 * K);
    }
    m_fdl.assign(size_t(m_parts * 4 * K), 0.0f);
    m_prevL.assign(size_t(block), 0.0f);
    m_prevR.assign(size_t(block), 0.0f);
    m_acc.assign(size_t(4 * K), 0.0f);
}

void PartitionedConvolver::split(const cf* z, float* lr, float* li, float* rr, float* ri) const
{
    const int n = 2 * m_block;
    for (int k = 0; k < m_bins; ++k) {
        const cf a = z[k], b = z[(n - k) % n]; // b is conj-mirrored below
        // L = (Z[k] + conj(Z[n-k])) / 2,  R = (Z[k] - conj(Z[n-k])) / 2i
        lr[k] = 0.5f * (a.real() + b.real());
        li[k] = 0.5f * (a.imag() - b.imag());
        const float dr = a.real() - b.real(), di = a.imag() + b.imag();
        rr[k] = 0.5f * di;
        ri[k] = -0.5f * dr;
    }
}

void PartitionedConvolver::reset()
{
    std::fill(m_fdl.begin(), m_fdl.end(), 0.0f);
    std::fill(m_prevL.begin(), m_prevL.end(), 0.0f);
    std::fill(m_prevR.begin(), m_prevR.end(), 0.0f);
}

void PartitionedConvolver::process(const float* inL, const float* inR, float* outL, float* outR)
{
    const int B = m_block, n = 2 * B, K = m_bins;
    // Overlap-save: [previous block | this block], both channels in one FFT.
    for (int i = 0; i < B; ++i) {
        m_work[size_t(i)] = cf(m_prevL[size_t(i)], m_prevR[size_t(i)]);
        m_work[size_t(B + i)] = cf(inL[i], inR[i]);
        m_prevL[size_t(i)] = inL[i];
        m_prevR[size_t(i)] = inR[i];
    }
    m_fft->forward(m_work.data());
    m_head = (m_head + m_parts - 1) % m_parts;
    float* x = &m_fdl[size_t(m_head * 4 * K)];
    split(m_work.data(), x, x + K, x + 2 * K, x + 3 * K);
    // Multiply-accumulate every partition (the hot loop: plain floats, no complex calls).
    std::fill(m_acc.begin(), m_acc.end(), 0.0f);
    float* yLr = m_acc.data();
    float* yLi = yLr + K;
    float* yRr = yLr + 2 * K;
    float* yRi = yLr + 3 * K;
    for (int p = 0; p < m_parts; ++p) {
        const float* xs = &m_fdl[size_t(((m_head + p) % m_parts) * 4 * K)];
        const float* h = &m_h[size_t(p * 4 * K)];
        const float *xLr = xs, *xLi = xs + K, *xRr = xs + 2 * K, *xRi = xs + 3 * K;
        const float *hLr = h, *hLi = h + K, *hRr = h + 2 * K, *hRi = h + 3 * K;
        for (int k = 0; k < K; ++k) {
            yLr[k] += xLr[k] * hLr[k] - xLi[k] * hLi[k];
            yLi[k] += xLr[k] * hLi[k] + xLi[k] * hLr[k];
            yRr[k] += xRr[k] * hRr[k] - xRi[k] * hRi[k];
            yRi[k] += xRr[k] * hRi[k] + xRi[k] * hRr[k];
        }
    }
    // Back to time: W = YL + i YR over the full spectrum (the upper half mirrored).
    for (int k = 0; k < K; ++k)
        m_work[size_t(k)] = cf(yLr[k] - yRi[k], yLi[k] + yRr[k]);
    for (int k = K; k < n; ++k) {
        const int m = n - k; // conj(YL[m]) + i conj(YR[m])
        m_work[size_t(k)] = cf(yLr[m] + yRi[m], -yLi[m] + yRr[m]);
    }
    m_fft->inverse(m_work.data());
    for (int i = 0; i < B; ++i) {
        outL[i] = m_work[size_t(B + i)].real();
        outR[i] = m_work[size_t(B + i)].imag();
    }
}

// ---- One recorded space ------------------------------------------------------------

namespace {
std::shared_ptr<const Fft> sharedFft(int size)
{
    static std::mutex mutex;
    static std::vector<std::shared_ptr<const Fft>> made;
    std::lock_guard<std::mutex> lock(mutex);
    for (const auto& f : made)
        if (f->size() == size)
            return f;
    made.push_back(std::make_shared<const Fft>(size));
    return made.back();
}
} // namespace

SpaceReverb::SpaceReverb(const std::vector<float>& ir, int channels)
{
    channels = std::clamp(channels, 1, 2);
    m_length = int(ir.size()) / channels;
    std::vector<float> ch[2];
    double energy = 0.0;
    for (int c = 0; c < 2; ++c) {
        ch[c].resize(size_t(m_length));
        for (int i = 0; i < m_length; ++i) {
            const float v = ir[size_t(i * channels + std::min(c, channels - 1))];
            ch[c][size_t(i)] = v;
            energy += double(v) * v;
        }
    }
    // Level: a unit-energy response per channel, so the wet level means the same in every space.
    const float scale = energy > 1e-12 ? float(1.0 / std::sqrt(energy / 2.0)) : 0.0f;
    for (auto& c : ch)
        for (float& v : c)
            v *= scale;
    const int headLen = std::min(m_length, kTailBlock);
    m_head = std::make_unique<PartitionedConvolver>(ch[0].data(), ch[1].data(), headLen, kTick, sharedFft(2 * kTick));
    if (m_length > kTailBlock) {
        m_hasTail = true;
        m_tail = std::make_unique<PartitionedConvolver>(ch[0].data() + kTailBlock, ch[1].data() + kTailBlock, m_length - kTailBlock,
                                                        kTailBlock, sharedFft(2 * kTailBlock));
        for (int c = 0; c < 2; ++c) {
            m_tailIn[c].assign(size_t(kTailBlock), 0.0f);
            m_tailOut[c].assign(size_t(kTailBlock), 0.0f);
        }
    }
}

void SpaceReverb::reset()
{
    m_head->reset();
    if (m_hasTail) {
        m_tail->reset();
        for (int c = 0; c < 2; ++c) {
            std::fill(m_tailIn[c].begin(), m_tailIn[c].end(), 0.0f);
            std::fill(m_tailOut[c].begin(), m_tailOut[c].end(), 0.0f);
        }
    }
    m_tailFill = 0;
    m_tailRead = 0;
}

void SpaceReverb::process(const float* in, float* out, float gain)
{
    float xl[kTick], xr[kTick], yl[kTick], yr[kTick];
    for (int i = 0; i < kTick; ++i) {
        xl[i] = in[i * 2];
        xr[i] = in[i * 2 + 1];
    }
    m_head->process(xl, xr, yl, yr);
    if (m_hasTail) {
        // The tail block computed last time plays out over these 16 ticks.
        for (int i = 0; i < kTick; ++i) {
            yl[i] += m_tailOut[0][size_t(m_tailRead + i)];
            yr[i] += m_tailOut[1][size_t(m_tailRead + i)];
        }
        std::copy(xl, xl + kTick, m_tailIn[0].begin() + m_tailFill);
        std::copy(xr, xr + kTick, m_tailIn[1].begin() + m_tailFill);
        m_tailFill += kTick;
        m_tailRead += kTick;
        if (m_tailFill >= kTailBlock) {
            m_tail->process(m_tailIn[0].data(), m_tailIn[1].data(), m_tailOut[0].data(), m_tailOut[1].data());
            m_tailFill = 0;
            m_tailRead = 0;
        }
    }
    for (int i = 0; i < kTick; ++i) {
        out[i * 2] += yl[i] * gain;
        out[i * 2 + 1] += yr[i] * gain;
    }
}

// ---- The bus --------------------------------------------------------------------

struct Environment::State {
    float rate = 48000.0f;
    std::array<std::unique_ptr<SpaceReverb>, kSpaces> spaces;
    std::array<float, kSpaces> gain{};      // what's playing (per tick glide)
    std::array<bool, kSpaces> active{};
    std::mutex paramMutex;
    EnvironmentParams target, pending;
    std::atomic<bool> fresh{false};
    std::atomic<float> shown[kSpaces];
    // Early reflections: a mono delay line, taps with their own gain and pan.
    static constexpr int kLine = 1 << 16;
    std::vector<float> line = std::vector<float>(size_t(kLine), 0.0f);
    int write = 0;
    struct Tap {
        float delay = 0.0f, gain = 0.0f, gl = 0.0f, gr = 0.0f;
    };
    std::array<Tap, kMaxReflections> taps{};
    float early = 0.0f;
    // FIFO in and out (one tick of latency on the wet sound).
    float in[SpaceReverb::kTick * 2] = {}, out[SpaceReverb::kTick * 2] = {};
    int fill = 0;
};

Environment::Environment(float sampleRate) : m(std::make_unique<State>())
{
    m->rate = sampleRate;
    for (auto& s : m->shown)
        s.store(0.0f);
}

Environment::~Environment() = default;

void Environment::load(SoundBank& bank)
{
    int n = 0;
    for (int s = 0; s < kSpaces; ++s) {
        ClipPtr clip = bank.get(spaceRecording(Space(s)));
        if (!clip)
            continue;
        m->spaces[size_t(s)] = std::make_unique<SpaceReverb>(clip->samples, clip->channels);
        ++n;
    }
    m_loaded = n > 0;
    if (!m_loaded)
        log::warn("Reverb: no recorded spaces found (assets/sounds/reverb): the world plays dry");
}

void Environment::set(const EnvironmentParams& p)
{
    std::lock_guard<std::mutex> lock(m->paramMutex);
    m->pending = p;
    m->fresh.store(true, std::memory_order_release);
}

std::array<float, kSpaces> Environment::playing() const
{
    std::array<float, kSpaces> out{};
    for (int i = 0; i < kSpaces; ++i)
        out[size_t(i)] = m->shown[i].load(std::memory_order_relaxed);
    return out;
}

void Environment::process(const float* send, float* out, int frames)
{
    State& s = *m;
    constexpr int T = SpaceReverb::kTick;
    for (int f = 0; f < frames; ++f) {
        s.in[s.fill * 2] = send[f * 2];
        s.in[s.fill * 2 + 1] = send[f * 2 + 1];
        out[f * 2] += s.out[s.fill * 2];
        out[f * 2 + 1] += s.out[s.fill * 2 + 1];
        if (++s.fill == T) {
            std::fill(s.out, s.out + T * 2, 0.0f);
            tick(s.in, s.out);
            s.fill = 0;
        }
    }
}

void Environment::tick(const float* in, float* out)
{
    State& s = *m;
    constexpr int T = SpaceReverb::kTick;
    if (s.fresh.load(std::memory_order_acquire)) {
        std::unique_lock<std::mutex> lock(s.paramMutex, std::try_to_lock);
        if (lock.owns_lock()) {
            s.target = s.pending;
            s.fresh.store(false, std::memory_order_relaxed);
        }
    }
    const EnvironmentParams& p = s.target;
    // The late reverb: the three strongest spaces, equal-power blended.
    std::array<float, kSpaces> want{};
    {
        std::array<int, kSpaces> order{};
        for (int i = 0; i < kSpaces; ++i)
            order[size_t(i)] = i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return p.weight[size_t(a)] > p.weight[size_t(b)]; });
        float sum = 0.0f;
        for (int k = 0; k < 3; ++k)
            if (s.spaces[size_t(order[size_t(k)])])
                sum += std::max(0.0f, p.weight[size_t(order[size_t(k)])]);
        if (sum > 1e-6f)
            for (int k = 0; k < 3; ++k) {
                const int i = order[size_t(k)];
                if (s.spaces[size_t(i)])
                    want[size_t(i)] = std::clamp(p.wet, 0.0f, 2.0f) * std::sqrt(std::max(0.0f, p.weight[size_t(i)]) / sum);
            }
    }
    const float glide = 1.0f - std::exp(-float(T) / (0.4f * s.rate)); // ~0.4 s to settle
    for (int i = 0; i < kSpaces; ++i) {
        float& g = s.gain[size_t(i)];
        const float g0 = g;
        g += (want[size_t(i)] - g) * glide;
        if (want[size_t(i)] == 0.0f && g < 2e-4f)
            g = 0.0f;
        s.shown[i].store(g, std::memory_order_relaxed);
        SpaceReverb* sp = s.spaces[size_t(i)].get();
        if (!sp)
            continue;
        if (g <= 0.0f && g0 <= 0.0f) {
            if (s.active[size_t(i)]) { // gone quiet: start clean next time
                sp->reset();
                s.active[size_t(i)] = false;
            }
            continue;
        }
        s.active[size_t(i)] = true;
        sp->process(in, out, 0.5f * (g0 + g));
    }
    // Early reflections off the walls the probe found.
    const float earlyGlide = 1.0f - std::exp(-float(T) / (0.12f * s.rate));
    s.early += (std::clamp(p.early, 0.0f, 2.0f) - s.early) * earlyGlide;
    for (int k = 0; k < kMaxReflections; ++k) {
        State::Tap& t = s.taps[size_t(k)];
        const bool on = k < p.reflectionCount;
        const Reflection& r = p.reflections[size_t(k)];
        const float wantDelay = on ? std::clamp(r.delay, 0.0005f, 0.9f) * s.rate : t.delay;
        if (t.gain < 1e-4f && on)
            t.delay = wantDelay; // silent: jump straight there
        else
            t.delay += std::clamp(wantDelay - t.delay, -24.0f, 24.0f); // moving: slide (no zipper)
        const float a = (std::clamp(on ? r.pan : 0.0f, -1.0f, 1.0f) * 0.8f + 1.0f) * 0.25f * 3.14159265f;
        const float wantGain = on ? r.gain : 0.0f;
        t.gain += (wantGain - t.gain) * earlyGlide;
        t.gl = std::cos(a);
        t.gr = std::sin(a);
    }
    const int mask = State::kLine - 1;
    for (int i = 0; i < T; ++i) {
        s.line[size_t(s.write)] = 0.5f * (in[i * 2] + in[i * 2 + 1]);
        float l = 0.0f, r = 0.0f;
        if (s.early > 1e-4f)
            for (const State::Tap& t : s.taps) {
                if (t.gain < 1e-4f)
                    continue;
                const float pos = float(s.write) - t.delay;
                const float fl = std::floor(pos);
                const int i0 = int(fl) & mask, i1 = (i0 + 1) & mask;
                const float fr = pos - fl;
                const float v = (s.line[size_t(i0)] * (1.0f - fr) + s.line[size_t(i1)] * fr) * t.gain;
                l += v * t.gl;
                r += v * t.gr;
            }
        out[i * 2] += l * s.early;
        out[i * 2 + 1] += r * s.early;
        s.write = (s.write + 1) & mask;
    }
}

} // namespace redline::audio
