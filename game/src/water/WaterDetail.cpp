#include "WaterDetail.h"

#include "Waves.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <random>

namespace sandbox::water {

namespace {

using cfloat = std::complex<float>;
constexpr float kPi = 3.14159265358979f;

// In-place radix-2 FFT (inverse when `inverse`), length a power of two, with a stride.
void fft1(cfloat* a, int n, int stride, bool inverse)
{
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i * stride], a[j * stride]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = 2.0f * kPi / float(len) * (inverse ? 1.0f : -1.0f);
        const cfloat wl(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            cfloat w(1.0f, 0.0f);
            for (int j = 0; j < len / 2; ++j) {
                const cfloat u = a[(i + j) * stride], v = a[(i + j + len / 2) * stride] * w;
                a[(i + j) * stride] = u + v;
                a[(i + j + len / 2) * stride] = u - v;
                w *= wl;
            }
        }
    }
}

void ifft2(std::vector<cfloat>& g, int n)
{
    for (int r = 0; r < n; ++r)
        fft1(g.data() + r * n, n, 1, true);
    for (int c = 0; c < n; ++c)
        fft1(g.data() + c, n, n, true);
}

// The patch's starting amplitudes h0(k) (Phillips spectrum, wind along +x), fixed by the seed.
struct Spectrum {
    std::vector<cfloat> h0;     // h0(k)
    std::vector<cfloat> h0mc;   // conj(h0(-k))
    std::vector<float> omega;   // looped dispersion
};

const Spectrum& spectrum(uint32_t seed)
{
    static uint32_t cachedSeed = ~0u;
    static Spectrum s;
    if (cachedSeed == seed)
        return s;
    cachedSeed = seed;
    const int n = kDetailN;
    s.h0.assign(size_t(n * n), {});
    s.h0mc.assign(size_t(n * n), {});
    s.omega.assign(size_t(n * n), 0.0f);
    std::mt19937 rng(seed);
    std::normal_distribution<float> gauss(0.0f, 1.0f);
    const float L = kDetailWind * kDetailWind / kGravity; // largest wave the wind makes
    const float small = 0.08f;                            // m: ripples shorter than this die (capillary damping)
    const float longest = 7.0f;                           // m: longer waves are the Gerstner slots' job
    const float A = 4.5e-4f; // set so the short waves carry Cox-Munk-sized slopes at 8 m/s
    const float w0 = 2.0f * kPi / kDetailLoop;
    std::vector<cfloat> h0(size_t(n * n));
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const float kx = 2.0f * kPi * float(i - n / 2) / kDetailPatch, kz = 2.0f * kPi * float(j - n / 2) / kDetailPatch;
            const float k = std::sqrt(kx * kx + kz * kz);
            float p = 0.0f;
            if (k > 1e-6f) {
                const float c = kx / k;   // along the wind
                p = A * std::exp(-1.0f / (k * L * k * L)) / (k * k * k * k) * c * c;
                if (c < 0.0f)
                    p *= 0.07f;           // little runs against the wind
                p *= std::exp(-k * k * small * small);
                const float kl = 2.0f * kPi / longest;
                p *= 1.0f - std::exp(-(k / kl) * (k / kl) * (k / kl) * (k / kl));
            }
            const float a = std::sqrt(p * 0.5f);
            h0[size_t(j * n + i)] = cfloat(gauss(rng) * a, gauss(rng) * a);
            s.omega[size_t(j * n + i)] = std::floor(std::sqrt(kGravity * k) / w0) * w0;
        }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const int mi = (n - i) % n, mj = (n - j) % n;
            s.h0[size_t(j * n + i)] = h0[size_t(j * n + i)];
            s.h0mc[size_t(j * n + i)] = std::conj(h0[size_t(mj * n + mi)]);
        }
    return s;
}

} // namespace

DetailFrame detailFrame(float t, uint32_t seed)
{
    const int n = kDetailN;
    const Spectrum& s = spectrum(seed);
    // Two real fields per complex transform: (slope x + i slope z), (dDx/dx + i dDz/dz), (dDx/dz + i height).
    std::vector<cfloat> a(size_t(n * n)), b(size_t(n * n)), c(size_t(n * n));
    const float choppy = 1.0f;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const size_t q = size_t(j * n + i);
            const float kx = 2.0f * kPi * float(i - n / 2) / kDetailPatch, kz = 2.0f * kPi * float(j - n / 2) / kDetailPatch;
            const float k = std::sqrt(kx * kx + kz * kz);
            const float w = s.omega[q] * t;
            const cfloat e(std::cos(w), std::sin(w));
            const cfloat h = s.h0[q] * e + s.h0mc[q] * std::conj(e);
            const cfloat I(0.0f, 1.0f);
            const cfloat hx = I * kx * h, hz = I * kz * h;
            const float ik = k > 1e-6f ? 1.0f / k : 0.0f;
            // choppy displacement D = -i k/|k| h: its derivatives are k_a k_b / |k| h
            const cfloat dxx = kx * kx * ik * h * choppy, dzz = kz * kz * ik * h * choppy, dxz = kx * kz * ik * h * choppy;
            a[q] = hx + I * hz;
            b[q] = dxx + I * dzz;
            c[q] = dxz + I * h;
        }
    // Move the spectrum's centre to index 0 (the sign flip that shifts by n/2 in space).
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const float sign = ((i + j) & 1) ? -1.0f : 1.0f;
            const size_t q = size_t(j * n + i);
            a[q] *= sign;
            b[q] *= sign;
            c[q] *= sign;
        }
    ifft2(a, n);
    ifft2(b, n);
    ifft2(c, n);
    DetailFrame f;
    f.sx.resize(size_t(n * n));
    f.sz.resize(size_t(n * n));
    f.jacobian.resize(size_t(n * n));
    f.height.resize(size_t(n * n));
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const size_t q = size_t(j * n + i);
            const float sign = ((i + j) & 1) ? -1.0f : 1.0f;
            const cfloat va = a[q] * sign, vb = b[q] * sign, vc = c[q] * sign;
            f.sx[q] = va.real();
            f.sz[q] = va.imag();
            const float jxx = 1.0f - vb.real(), jzz = 1.0f - vb.imag(), jxz = -vc.real();
            f.jacobian[q] = jxx * jzz - jxz * jxz;
            f.height[q] = vc.imag();
        }
    return f;
}

DetailAtlas buildDetailAtlas(uint32_t seed)
{
    const int n = kDetailN, tile = n + 2;
    DetailAtlas out;
    out.size = uint32_t(tile * 4);
    out.rgba.assign(size_t(out.size) * out.size * 4, 0);
    auto byte = [](float v) { return uint8_t(std::clamp(int(std::lround(v * 255.0f)), 0, 255)); };
    for (int fr = 0; fr < kDetailFrames; ++fr) {
        const DetailFrame f = detailFrame(kDetailLoop * float(fr) / float(kDetailFrames), seed);
        const int ox = (fr % 4) * tile, oy = (fr / 4) * tile;
        for (int y = 0; y < tile; ++y)
            for (int x = 0; x < tile; ++x) {
                const int sx = (x - 1 + n) % n, sy = (y - 1 + n) % n; // wrapped border
                const size_t q = size_t(sy * n + sx);
                uint8_t* p = &out.rgba[(size_t(oy + y) * out.size + size_t(ox + x)) * 4];
                p[0] = byte(0.5f + 0.5f * std::clamp(f.sx[q], -1.0f, 1.0f));
                p[1] = byte(0.5f + 0.5f * std::clamp(f.sz[q], -1.0f, 1.0f));
                p[2] = byte(0.5f + 0.5f * std::clamp(1.0f - f.jacobian[q], -1.0f, 1.0f));
                p[3] = byte(0.5f + std::clamp(f.height[q] * 2.0f, -0.49f, 0.49f)); // never 0: a null texture reads 0
            }
    }
    return out;
}

float detailStrength(float u10)
{
    // Calm (glassy) water barely ripples; the short waves build to full by ~8 m/s and keep roughening.
    const float u = std::max(u10, 0.0f);
    return std::clamp(0.12f + 0.88f * (1.0f - std::exp(-u / 4.0f)) + 0.02f * std::max(u - 8.0f, 0.0f), 0.12f, 1.4f);
}

} // namespace sandbox::water
