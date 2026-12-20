// Headless checks of how sound travels in Redline (audio milestone A1):
//
//   * ISO 9613-1 air absorption matches the standard's own table (20 C, 70 %)
//     and dry, cold air takes more of the top off than damp, mild air;
//   * the speed of sound by temperature, Doppler for a car coming and going;
//   * direction in the head: right is right, behind is behind, above is above;
//   * the head model (Brown and Duda): an ear facing the sound gets +6 dB of
//     highs, the far ear -20 dB, and the far ear hears it ~0.65 ms later;
//     rendered noise from the right really is louder and earlier in the right ear;
//   * speakers: a sound behind you is darker than the same sound in front;
//   * walls: a wall between you and a sound blocks it (quieter, duller), a
//     corner only obstructs it, a clear line leaves it alone; the city's
//     blocks and the hills do the same far away.
//
// Run RedlineAcousticsChecks; non-zero exit if any check failed.

#include "World.h"
#include "acoustics/SceneAcoustics.h"

#include <redline/Acoustics.h>
#include <redline/SoundBank.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
int g_failed = 0;
void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("[%s] %s (%g)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failed;
}

constexpr float kPi = 3.14159265f;

// A test signal for the filters (never played: checks only measure it).
std::vector<float> noise(int n)
{
    std::vector<float> x(static_cast<size_t>(n));
    uint32_t s = 12345;
    for (float& v : x) {
        s = s * 1664525u + 1013904223u;
        v = float(s >> 8) / float(1u << 24) * 2.0f - 1.0f;
    }
    return x;
}

double energy(const std::vector<float>& x, size_t from = 0)
{
    double e = 0.0;
    for (size_t i = from; i < x.size(); ++i)
        e += double(x[i]) * x[i];
    return e;
}

// Energy above ~5 kHz: a first difference is a crude high-pass.
double highEnergy(const std::vector<float>& x)
{
    double e = 0.0;
    for (size_t i = 1; i < x.size(); ++i) {
        const double d = double(x[i]) - x[i - 1];
        e += d * d;
    }
    return e;
}

struct Ears {
    std::vector<float> left, right;
};

Ears render(float azimuth, float elevation, bool phones, int frames = 48000)
{
    redline::audio::setHeadphones(phones);
    redline::audio::SpatialPanner p;
    const std::vector<float> in = noise(frames);
    Ears e;
    e.left.resize(size_t(frames));
    e.right.resize(size_t(frames));
    for (int start = 0; start < frames; start += 480) {
        const int n = std::min(480, frames - start);
        p.begin(azimuth, elevation, 48000.0f, n);
        for (int i = 0; i < n; ++i)
            p.process(in[size_t(start + i)], e.left[size_t(start + i)], e.right[size_t(start + i)]);
    }
    return e;
}

// The lag (samples) of b behind a with the strongest correlation, within +-60.
int lag(const std::vector<float>& a, const std::vector<float>& b)
{
    int best = 0;
    double bestC = -1e30;
    for (int k = -60; k <= 60; ++k) {
        double c = 0.0;
        for (size_t i = 100; i + 100 < a.size(); ++i)
            c += double(a[i]) * b[size_t(int(i) + k)];
        if (c > bestC) {
            bestC = c;
            best = k;
        }
    }
    return best;
}
} // namespace

int main()
{
    using namespace redline::audio;
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    // ---- Air ----------------------------------------------------------------
    {
        // ISO 9613-1:1993 Table 1 values at 20 C, 70 % RH, 101.325 kPa (dB/km).
        const AirConditions air{20.0f, 70.0f, 101.325f};
        const float table[][2] = {{125.0f, 0.339f}, {250.0f, 1.13f}, {500.0f, 2.80f}, {1000.0f, 4.98f},
                                  {2000.0f, 9.02f}, {4000.0f, 22.9f}, {8000.0f, 76.6f}};
        for (const auto& row : table) {
            const float got = airAbsorptionDbPerMetre(row[0], air) * 1000.0f;
            check(std::abs(got - row[1]) / row[1] < 0.06f, "ISO 9613-1 at " + std::to_string(int(row[0])) + " Hz matches the table (dB/km)", got);
        }
        const AirConditions dryCold{-5.0f, 25.0f, 101.325f};
        check(airAbsorptionDbPerMetre(4000.0f, dryCold) > airAbsorptionDbPerMetre(4000.0f, air),
              "dry winter air takes more highs off than a mild damp day (dB/km at 4 kHz)",
              airAbsorptionDbPerMetre(4000.0f, dryCold) * 1000.0f);
        Listener l;
        l.air = air;
        l.updateAir();
        const float near = l.airCutoffHz(10.0f), mid = l.airCutoffHz(300.0f), far = l.airCutoffHz(1500.0f);
        check(near > 15000.0f, "10 m away: the air leaves it nearly alone (Hz)", near);
        check(mid < 6000.0f && mid > 1500.0f, "300 m away: dulled (Hz)", mid);
        check(far < mid && far < 3000.0f, "1.5 km away: a thud (Hz)", far);
        check(std::abs(speedOfSound(20.0f) - 343.2f) < 0.5f, "speed of sound at 20 C (m/s)", speedOfSound(20.0f));
        check(std::abs(speedOfSound(0.0f) - 331.3f) < 0.2f, "speed of sound at 0 C (m/s)", speedOfSound(0.0f));
    }

    // ---- Doppler ------------------------------------------------------------
    {
        const float c = 343.0f;
        const float coming = dopplerFactor({100, 0, 0}, {-30, 0, 0}, {0, 0, 0}, {0, 0, 0}, c);
        const float going = dopplerFactor({-100, 0, 0}, {-30, 0, 0}, {0, 0, 0}, {0, 0, 0}, c);
        check(std::abs(coming - 343.0f / 313.0f) < 0.002f, "a car coming at 30 m/s pitches up 9.6%", coming);
        check(std::abs(going - 343.0f / 373.0f) < 0.002f, "the same car going away pitches down 8%", going);
        const float across = dopplerFactor({0, 0, -100}, {30, 0, 0}, {0, 0, 0}, {0, 0, 0}, c);
        check(std::abs(across - 1.0f) < 0.002f, "crossing in front at its closest: no shift", across);
        const float runToward = dopplerFactor({100, 0, 0}, {0, 0, 0}, {0, 0, 0}, {10, 0, 0}, c);
        check(runToward > 1.02f, "running toward a still sound pitches it up", runToward);
    }

    // ---- Direction ----------------------------------------------------------
    {
        Listener l; // at the origin looking down -Z, right = +X
        const Placement right = place(l, {10, 0, 0}, {0, 0, 0});
        const Placement behind = place(l, {0, 0, 10}, {0, 0, 0});
        const Placement above = place(l, {0, 10, -0.01f}, {0, 0, 0});
        const Placement front = place(l, {0, 0, -10}, {0, 0, 0});
        check(std::abs(right.azimuth - kPi / 2) < 0.01f, "a sound to the right is at +90 degrees (rad)", right.azimuth);
        check(std::abs(std::abs(behind.azimuth) - kPi) < 0.01f, "a sound behind is at 180 degrees (rad)", behind.azimuth);
        check(std::abs(front.azimuth) < 0.01f, "a sound in front is at 0 (rad)", front.azimuth);
        check(above.elevation > 1.5f, "a sound overhead is up (rad)", above.elevation);
        check(std::abs(right.delay - 10.0f / speedOfSound(15.0f)) < 1e-4f, "it arrives after distance / speed of sound (s)", right.delay);
        const Placement blocked = place(l, {0, 0, -10}, {0, 0, 0}, Blocking{1.0f, 0.0f});
        const Placement corner = place(l, {0, 0, -10}, {0, 0, 0}, Blocking{0.0f, 1.0f});
        check(blocked.gainScale < 0.25f && blocked.cutoffHz < 800.0f, "through a wall: about -15 dB, little above 650 Hz", blocked.cutoffHz);
        check(corner.gainScale > 0.45f && corner.gainScale < 0.7f && corner.cutoffHz < 3000.0f,
              "round a corner: a few dB down, dull above ~2.5 kHz", corner.gainScale);
    }

    // ---- Head model ---------------------------------------------------------
    {
        check(std::abs(headShadowAlpha(0.0f) - 2.0f) < 0.01f, "ear facing the sound: +6 dB of highs (alpha)", headShadowAlpha(0.0f));
        check(std::abs(headShadowAlpha(150.0f / 180.0f * kPi) - 0.1f) < 0.01f, "ear in the shadow: -20 dB (alpha)",
              headShadowAlpha(150.0f / 180.0f * kPi));
        const float itd = interauralDelay(kPi / 2, 0.0f);
        check(itd < -0.0006f && itd > -0.0007f, "from the right, the left ear hears it ~0.65 ms later (s, left - right < 0)", -itd);
        check(std::abs(interauralDelay(0.0f, 0.0f)) < 1e-6f, "straight ahead: both ears at once (s)", interauralDelay(0.0f, 0.0f));

        const Ears r = render(kPi / 2, 0.0f, true);
        const int l = lag(r.right, r.left);
        check(l >= 28 && l <= 34, "headphones: the left ear's copy of a sound from the right is ~31 samples late", l);
        check(highEnergy(r.right) > 4.0 * highEnergy(r.left), "headphones: the head shades the far ear's highs (right/left)",
              highEnergy(r.right) / std::max(highEnergy(r.left), 1e-9));
        const Ears front = render(0.0f, 0.0f, true);
        check(std::abs(energy(front.left) - energy(front.right)) / energy(front.left) < 0.01, "headphones: dead ahead is centred", 0);

        const Ears sf = render(0.0f, 0.0f, false), sb = render(kPi, 0.0f, false);
        const double frontBright = highEnergy(sf.left) / energy(sf.left), backBright = highEnergy(sb.left) / energy(sb.left);
        check(backBright < 0.8 * frontBright, "speakers: behind you sounds darker than in front (bright ratio)", backBright / frontBright);
        const Ears sr = render(kPi / 2, 0.0f, false);
        check(energy(sr.right) > 20.0 * energy(sr.left), "speakers: hard right is mostly in the right speaker", energy(sr.right) / energy(sr.left));
        setHeadphones(false);
    }

    // ---- A spatial voice through the mixer ---------------------------------
    {
        auto clip = std::make_shared<Clip>();
        clip->samples = noise(24000);
        clip->rate = 48000.0f;
        AudioDevice device(false);
        Listener l;
        OneShotVoice::Params p = OneShotVoice::placed(place(l, {20, 0, 0}, {0, 0, 0}), 0.5f);
        device.add(std::make_shared<OneShotVoice>(clip, p));
        std::vector<float> out(48000 * 2, 0.0f);
        device.mix(out.data(), 48000);
        double el = 0.0, er = 0.0;
        for (size_t i = 0; i < out.size(); i += 2) {
            el += double(out[i]) * out[i];
            er += double(out[i + 1]) * out[i + 1];
        }
        check(er > 20.0 * el && er > 0.0, "a placed one-shot to the right plays in the right speaker", er / std::max(el, 1e-12));
        int first = -1;
        for (size_t i = 0; i < out.size(); i += 2)
            if (std::abs(out[i + 1]) > 1e-4f) {
                first = int(i / 2);
                break;
            }
        const int expect = int(20.0f / speedOfSound(15.0f) * 48000.0f);
        check(std::abs(first - expect) < 30, "and starts when the sound gets there (samples)", first);
    }

    // ---- Walls --------------------------------------------------------------
    {
        redline::physics::PhysicsWorld world;
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(200, 1, 200));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        // A long, tall wall 10 m in front of the listener (z = -10), 40 m wide, 12 m tall.
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(20, 6, 0.3f));
        world.addStatic(wall.GetPtr(), {0, 6, -10});
        // A short wall to the right: a corner you can hear round.
        JPH::RefConst<JPH::Shape> stub = new JPH::BoxShape(JPH::Vec3(0.9f, 6, 0.3f));
        world.addStatic(stub.GetPtr(), {60, 6, -10});
        world.step(1.0f / 60.0f);

        sandbox::SceneAcoustics acoustics;
        acoustics.makeCurrent();
        acoustics.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        const Placement through = acoustics.place({0, 1.0f, -25});
        check(through.gainScale < 0.25f && through.cutoffHz < 1000.0f, "a sound behind a wall: quiet and muffled (gain)", through.gainScale);
        const Placement clear = acoustics.place({-40, 1.0f, 15});
        check(clear.gainScale > 0.99f, "a sound with nothing in the way: untouched (gain)", clear.gainScale);
        const Placement round = acoustics.place({90, 1.0f, -15}); // straight behind the stub
        check(round.gainScale > 0.3f && round.gainScale < 0.9f && round.cutoffHz < 4000.0f,
              "a sound just behind a short wall: heard round it, a little dull (gain)", round.gainScale);
        check(acoustics.raysThisFrame() > 0 && acoustics.raysThisFrame() <= 120, "rays stay within the frame budget", acoustics.raysThisFrame());

        // A lasting sound glides into the shadow instead of jumping.
        const Placement first = acoustics.placeLasting(7, {-15, 1.0f, -25});
        float g = first.gainScale;
        acoustics.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        for (int i = 0; i < 40; ++i) {
            acoustics.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
            g = acoustics.placeLasting(7, {-15, 1.0f, -25}).gainScale;
        }
        check(g < 0.25f, "a lasting sound behind the wall settles muffled (gain)", g);
        float jump = 0.0f, last = g;
        for (int i = 0; i < 40; ++i) { // it drives out from behind the wall
            acoustics.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
            const float now = acoustics.placeLasting(7, {-15.0f - float(i), 1.0f, -25.0f + float(i) * 1.5f}).gainScale;
            jump = std::max(jump, std::abs(now - last));
            last = now;
        }
        check(last > 0.9f, "and comes clear when it drives out (gain)", last);
        check(jump < 0.2f, "without jumping (largest step a frame)", jump);

        // Without acoustics a one-shot still plays, panned the old way.
        redline::audio::OneShotVoice::Params p = sandbox::placedOneShot({10, 0, 0}, {0, 0, 0}, {1, 0, 0}, 1.0f, 1.0f, 9000.0f);
        check(p.spatial, "with acoustics, one-shots are placed in 3D", 0);
    }

    // ---- The city and the hills, far away ----------------------------------
    {
        const sandbox::WorldSettings settings;
        const sandbox::World world(settings);
        sandbox::SceneAcoustics acoustics;
        // Downtown: find a dense block and stand in the street on one side of it, the sound on the other.
        glm::vec2 best(0.0f);
        float bestDensity = 0.0f;
        for (float x = -3000.0f; x <= 3000.0f; x += 156.0f)
            for (float z = -3000.0f; z <= 3000.0f; z += 156.0f) {
                const glm::vec2 q(x, z);
                const int bx = world.blockX(q.x), bz = world.blockZ(q.y);
                if (world.blockKind(bx, bz) == sandbox::BlockKind::Urban && world.density(q) > bestDensity) {
                    bestDensity = world.density(q);
                    best = world.blockMin(bx, bz);
                }
            }
        check(bestDensity > 0.5f, "found a dense downtown block", bestDensity);
        const float size = settings.blockSize;
        const float gx = best.x - 7.0f, gz = best.y + size * 0.5f; // in the street west of the block
        const float g0 = world.groundHeight({gx, gz});
        acoustics.update({gx, g0 + 1.7f, gz}, {1, 0, 0}, {0, 1, 0}, 20.0f, 60.0f, nullptr, &world, 1.0f / 60.0f);
        const float g1 = world.groundHeight({best.x + size + 7.0f, gz});
        const Placement across = acoustics.place({best.x + size + 7.0f, g1 + 1.0f, gz});
        check(across.gainScale < 0.4f, "a sound on the far side of a downtown block is heard through/over it (gain)", across.gainScale);
        const Placement street = acoustics.place({gx, g0 + 1.0f, gz + 120.0f});
        check(street.gainScale > 0.99f, "down the same street: clear (gain)", street.gainScale);
        const Placement above = acoustics.place({best.x + size * 0.5f, g0 + 400.0f, gz});
        check(above.gainScale > 0.99f, "a helicopter above the towers: clear (gain)", above.gainScale);
    }

    std::printf(g_failed ? "%d acoustics check(s) FAILED\n" : "All acoustics checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
