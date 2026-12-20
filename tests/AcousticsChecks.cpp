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
#include <redline/Reverb.h>
#include <redline/SoundBank.h>
#include <redline/Textures.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <chrono>
#include <complex>
#include <memory>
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
        useMeasuredHead(false); // the spherical head (the measured one is checked below)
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

    // ---- Measured head (audio A6: MIT KEMAR) -------------------------------
    {
        useMeasuredHead(true);
        const bool loaded = loadHrtf((redline::assetPath("sounds") + "/hrtf/kemar.hrtf").c_str());
        check(loaded && hrtf() && hrtf()->directions() == 710, "the measured KEMAR head loads (directions)", loaded && hrtf() ? hrtf()->directions() : 0);
        if (loaded) {
            const Ears r = render(kPi / 2, 0.0f, true);
            const int l = lag(r.right, r.left);
            check(l >= 26 && l <= 33, "measured head: from the right, the left ear ~0.62 ms later (samples)", l);
            check(energy(r.right) > 3.0 * energy(r.left), "measured head: the right ear hears it louder (right/left)",
                  energy(r.right) / energy(r.left));
            const Ears f = render(0.0f, 0.0f, true);
            const double lr = 10.0 * std::log10(energy(f.left) / energy(f.right));
            check(std::abs(lr) < 1.5, "measured head: dead ahead is centred (dB)", lr);
            check(std::abs(lag(f.right, f.left)) <= 1, "measured head: dead ahead reaches both ears at once (samples)", lag(f.right, f.left));
            const Ears b = render(kPi, 0.0f, true);
            const double fb = highEnergy(f.left) / energy(f.left), bb = highEnergy(b.left) / energy(b.left);
            check(bb < 0.85 * fb, "measured head: the outer ear darkens what's behind you (bright ratio)", bb / fb);
            float a[Hrtf::kMaxTaps], c[Hrtf::kMaxTaps], d[Hrtf::kMaxTaps], e[Hrtf::kMaxTaps], itd = 0.0f;
            hrtf()->lookup(0.0f, 0.0f, a, c, itd);
            hrtf()->lookup(0.0f, 1.0f, d, e, itd);
            double diff = 0.0, norm = 0.0;
            for (int t = 0; t < hrtf()->taps(); ++t) {
                diff += (a[t] - d[t]) * (a[t] - d[t]);
                norm += a[t] * a[t];
            }
            check(diff > 0.1 * norm, "measured head: above you sounds different from ahead (filter change)", diff / norm);
            // A sound swinging round you never clicks: the output's curvature
            // (second difference, where a click shows) stays like a still sound's.
            setHeadphones(true);
            auto curvature = [&](bool move) {
                SpatialPanner p;
                std::vector<float> y;
                for (int start = 0; start < 48000; start += 480) {
                    p.begin(move ? -kPi + 2.0f * kPi * float(start) / 48000.0f : kPi / 2, 0.0f, 48000.0f, 480);
                    for (int i = 0; i < 480; ++i) {
                        const float x = 0.5f * std::sin(2.0f * kPi * 500.0f * float(start + i) / 48000.0f);
                        float l, r;
                        p.process(x, l, r);
                        y.push_back(r);
                    }
                }
                float peak = 0.0f, bend = 0.0f;
                for (size_t i = 2400; i < y.size(); ++i) {
                    peak = std::max(peak, std::abs(y[i]));
                    bend = std::max(bend, std::abs(y[i] - 2.0f * y[i - 1] + y[i - 2]));
                }
                return bend / std::max(peak, 1e-6f);
            };
            const float still = curvature(false), moving = curvature(true);
            check(moving < 1.5f * still, "measured head: a sound circling you glides, no clicks (curvature ratio)", moving / still);
            // What it costs: 64 voices for one second of sound, every block a new direction.
            {
                std::vector<SpatialPanner> voices(64);
                float sink = 0.0f;
                const auto t0 = std::chrono::steady_clock::now();
                for (int start = 0; start < 48000; start += 512) {
                    for (size_t v = 0; v < voices.size(); ++v) {
                        voices[v].begin(float(v) * 0.1f + float(start) * 1e-4f, 0.0f, 48000.0f, 512);
                        for (int i = 0; i < 512; ++i) {
                            float l, r;
                            voices[v].process(float((i * 7 + int(v)) % 13) * 0.01f, l, r);
                            sink += l + r;
                        }
                    }
                }
                const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("      64 measured-head voices, 1 s of sound: %.1f ms (%g)\n", secs * 1000.0, double(sink) * 0.0);
                check(secs < 0.35, "measured head: 64 moving voices take a fraction of one core (s per s of sound)", secs);
            }
            setHeadphones(false);
        }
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
        // (12 m tall: some comes over the top, the long way: A6 pathing.)
        check(through.gainScale < 0.25f && through.cutoffHz < 1500.0f, "a sound behind a tall wall: quiet and muffled (gain)", through.gainScale);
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

    }

    // ---- Pathing round a building (audio A6) --------------------------------
    {
        redline::physics::PhysicsWorld world;
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(200, 1, 200));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        // A 20 m tall building filling x 2..30, z -30..-2: you stand at its corner, a car idles behind it.
        JPH::RefConst<JPH::Shape> building = new JPH::BoxShape(JPH::Vec3(14, 10, 14));
        world.addStatic(building.GetPtr(), {16, 10, -16});
        world.step(1.0f / 60.0f);
        sandbox::SceneAcoustics acoustics;
        acoustics.makeCurrent();
        acoustics.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        const glm::vec3 car(20, 1.0f, -40);
        const Placement straight = redline::audio::place(acoustics.listener(), car, {0, 0, 0});
        const Placement round = acoustics.place(car);
        check(round.gainScale > 0.2f && round.gainScale < 0.9f, "behind a building with a way round: heard round it, louder than through it (gain)",
              round.gainScale);
        check(round.azimuth < straight.azimuth - 0.25f, "and from the corner it bends round, not through the bricks (rad)",
              round.azimuth);
        check(round.delay > straight.delay + 0.002f, "a little later: the long way round (s)", round.delay - straight.delay);
        // Shut in a box with no way round: through the wall, as before A6.
        JPH::RefConst<JPH::Shape> boxWall = new JPH::BoxShape(JPH::Vec3(30, 30, 0.3f));
        redline::physics::PhysicsWorld sealedWorld;
        sealedWorld.addStatic(floor.GetPtr(), {0, -1, 0});
        sealedWorld.addStatic(boxWall.GetPtr(), {0, 30, -10});
        sealedWorld.step(1.0f / 60.0f);
        sandbox::SceneAcoustics sealed;
        sealed.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &sealedWorld, nullptr, 1.0f / 60.0f);
        const Placement shut = sealed.place({0, 1.0f, -20});
        check(shut.gainScale < 0.2f && shut.cutoffHz < 700.0f, "a wall too wide and tall to go round: through it (gain)", shut.gainScale);
        acoustics.makeCurrent();
        // Walk out past the corner (x < 0): it swings smoothly back to the straight line.
        float az = acoustics.placeLasting(9, car).azimuth, swing = 0.0f;
        for (int i = 0; i < 90; ++i) {
            const glm::vec3 me(-float(i) * 0.12f, 1.7f, -float(i) * 0.35f);
            acoustics.update(me, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
            const float now = acoustics.placeLasting(9, car).azimuth;
            swing = std::max(swing, std::abs(now - az));
            az = now;
        }
        const Placement line = redline::audio::place(acoustics.listener(), car, {0, 0, 0});
        check(std::abs(az - line.azimuth) < 0.08f, "in sight again: heard straight from the car (rad off)", std::abs(az - line.azimuth));
        check(swing < 0.12f, "the direction never jumps (largest step a frame, rad)", swing);
    }
    // ---- Through a doorway (audio A6 portals) -------------------------------
    {
        // A 10 x 10 m room, 4 m tall with a roof, its door in the south wall
        // (x -0.6..0.6, 2.2 m tall). You stand in the middle; a siren outside to the south-east.
        redline::physics::PhysicsWorld world;
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(200, 1, 200));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        JPH::RefConst<JPH::Shape> ns = new JPH::BoxShape(JPH::Vec3(5.3f, 2, 0.15f));
        JPH::RefConst<JPH::Shape> ew = new JPH::BoxShape(JPH::Vec3(0.15f, 2, 5.3f));
        JPH::RefConst<JPH::Shape> roof = new JPH::BoxShape(JPH::Vec3(5.3f, 0.15f, 5.3f));
        JPH::RefConst<JPH::Shape> jamb = new JPH::BoxShape(JPH::Vec3(2.2f, 2, 0.15f));
        JPH::RefConst<JPH::Shape> lintel = new JPH::BoxShape(JPH::Vec3(0.6f, 0.9f, 0.15f));
        world.addStatic(ns.GetPtr(), {0, 2, -5});
        world.addStatic(ew.GetPtr(), {5, 2, 0});
        world.addStatic(ew.GetPtr(), {-5, 2, 0});
        world.addStatic(roof.GetPtr(), {0, 4.15f, 0});
        world.addStatic(jamb.GetPtr(), {-2.8f, 2, 5});
        world.addStatic(jamb.GetPtr(), {2.8f, 2, 5});
        world.addStatic(lintel.GetPtr(), {0, 3.1f, 5});
        world.step(1.0f / 60.0f);
        const glm::vec3 siren(15, 1.0f, 25);
        sandbox::SceneAcoustics room;
        room.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        const Placement walled = room.place(siren);
        check(walled.gainScale < 0.2f, "shut in a room, no doorway known: through the wall (gain)", walled.gainScale);
        room.setPortals({sandbox::SoundPortal{{0, 1.1f, 5}, 1.0f, 0.6f}});
        room.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        const Placement open = room.place(siren);
        const Placement straight = redline::audio::place(room.listener(), siren, {0, 0, 0});
        check(open.gainScale > 2.0f * walled.gainScale, "the door open: it comes in through the doorway, louder (gain)", open.gainScale);
        check(std::abs(open.azimuth) > std::abs(straight.azimuth) + 0.3f, "and from the doorway behind you, not the wall (rad)", open.azimuth);
        room.setPortals({sandbox::SoundPortal{{0, 1.1f, 5}, 0.0f, 0.6f}});
        room.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        const Placement shut = room.place(siren);
        check(shut.gainScale < 0.8f * open.gainScale && shut.gainScale > walled.gainScale && shut.cutoffHz < open.cutoffHz,
              "the door shut: muffled, but still more than through the wall (gain)", shut.gainScale);
        std::printf("      open %.0f Hz, shut %.0f Hz\n", open.cutoffHz, shut.cutoffHz);
        // Standing right in line with the shut door (no collision on it): the door still muffles it.
        sandbox::SceneAcoustics porch;
        porch.setPortals({sandbox::SoundPortal{{0, 1.1f, 5}, 0.0f, 0.6f}});
        porch.update({0, 1.2f, 0}, {0, 0, 1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
        const Placement inLine = porch.place({0, 0.6f, 20});
        check(inLine.gainScale < 0.6f, "straight through the shut door's opening: the door muffles it (gain)", inLine.gainScale);
    }

    {
        redline::physics::PhysicsWorld world;
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(200, 1, 200));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(20, 6, 0.3f));
        world.addStatic(wall.GetPtr(), {0, 6, -10});
        world.step(1.0f / 60.0f);
        sandbox::SceneAcoustics acoustics;
        acoustics.makeCurrent();
        acoustics.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 20.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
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

    // ==== A2: the space you're in ==========================================
    // ---- Convolution is exact ----------------------------------------------
    {
        Fft fft(512);
        std::vector<std::complex<float>> x(512), y(512);
        const std::vector<float> n = noise(512);
        for (int i = 0; i < 512; ++i)
            x[size_t(i)] = y[size_t(i)] = {n[size_t(i)], 0.0f};
        fft.forward(y.data());
        fft.inverse(y.data());
        double err = 0.0;
        for (int i = 0; i < 512; ++i)
            err = std::max(err, double(std::abs(x[size_t(i)] - y[size_t(i)])));
        check(err < 1e-5, "FFT there and back is the identity (max error)", err);

        // A 10,000-sample stereo response, two-stage partitioned, against a direct sum.
        const int L = 10000, N = 24 * SpaceReverb::kTick * 4;
        std::vector<float> irL = noise(L), irR = noise(L + 7);
        std::vector<float> ir(size_t(L) * 2);
        double e = 0.0;
        for (int i = 0; i < L; ++i) {
            const float decay = std::exp(-float(i) / 2500.0f);
            ir[size_t(i * 2)] = irL[size_t(i)] * decay;
            ir[size_t(i * 2 + 1)] = irR[size_t(i + 7)] * decay;
            e += double(ir[size_t(i * 2)]) * ir[size_t(i * 2)] + double(ir[size_t(i * 2 + 1)]) * ir[size_t(i * 2 + 1)];
        }
        const float scale = float(1.0 / std::sqrt(e / 2.0)); // SpaceReverb levels to unit energy per channel
        SpaceReverb rev(ir, 2);
        const std::vector<float> sig = noise(N);
        std::vector<float> in(size_t(N) * 2), out(size_t(N) * 2, 0.0f);
        for (int i = 0; i < N; ++i)
            in[size_t(i * 2)] = sig[size_t(i)], in[size_t(i * 2 + 1)] = -0.5f * sig[size_t(i)];
        for (int t = 0; t < N; t += SpaceReverb::kTick)
            rev.process(&in[size_t(t) * 2], &out[size_t(t) * 2], 1.0f);
        double worst = 0.0, peak = 0.0;
        for (int i = N - 3000; i < N; i += 37)
            for (int c = 0; c < 2; ++c) {
                double want = 0.0;
                for (int k = 0; k < L && k <= i; ++k)
                    want += double(in[size_t((i - k) * 2 + c)]) * ir[size_t(k * 2 + c)] * scale;
                worst = std::max(worst, std::abs(want - double(out[size_t(i * 2 + c)])));
                peak = std::max(peak, std::abs(want));
            }
        check(worst < 1e-3 * peak, "partitioned convolution (256 head + 4096 tail) matches the direct sum (rel. error)", worst / peak);
    }

    // ---- The recorded spaces -----------------------------------------------
    {
        SoundBank& bank = SoundBank::shared();
        int found = 0;
        for (int s = 0; s < kSpaces; ++s) {
            ClipPtr c = bank.get(spaceRecording(Space(s)));
            const float secs = c ? c->seconds() : 0.0f;
            check(c && secs > 0.1f && secs <= 3.05f, std::string("recorded space ") + spaceName(Space(s)) + " is there, under 3 s (s)", secs);
            found += c ? 1 : 0;
        }
        Environment env(48000.0f);
        env.load(bank);
        check(env.loaded() && found == kSpaces, "the reverb loads every space", found);
        // An impulse into a tunnel: nothing for one tick, then a tail that lasts.
        EnvironmentParams p;
        p.weight[size_t(Space::Tunnel)] = 1.0f;
        p.wet = 1.0f;
        env.set(p);
        std::vector<float> send(48000 * 2 * 3, 0.0f), out(send.size(), 0.0f);
        for (int warm = 0; warm < 200; ++warm) { // let the level glide up first
            std::vector<float> z(512 * 2, 0.0f), o(512 * 2, 0.0f);
            env.process(z.data(), o.data(), 512);
        }
        send[0] = send[1] = 1.0f;
        for (size_t f = 0; f < send.size() / 2; f += 480)
            env.process(&send[f * 2], &out[f * 2], int(std::min<size_t>(480, send.size() / 2 - f)));
        double early = 0.0, ring = 0.0;
        for (size_t f = 0; f < 200; ++f)
            early += std::abs(out[f * 2]);
        for (size_t f = 48000; f < 96000; ++f)
            ring += double(out[f * 2]) * out[f * 2];
        check(early == 0.0, "the wet sound starts after one 256-sample tick (5 ms)", early);
        check(ring > 1e-6, "a tunnel still rings a second later (energy)", ring);
        const auto playing = env.playing();
        check(playing[size_t(Space::Tunnel)] > 0.9f, "the tunnel is what's playing (gain)", playing[size_t(Space::Tunnel)]);

        // Cost: three spaces at once plus 16 reflections, ten seconds of sound.
        EnvironmentParams three;
        three.weight[size_t(Space::Garage)] = 1.0f;
        three.weight[size_t(Space::Stairwell)] = 0.8f;
        three.weight[size_t(Space::Alley)] = 0.6f;
        three.wet = 0.6f;
        three.early = 0.8f;
        three.reflectionCount = kMaxReflections;
        for (int i = 0; i < kMaxReflections; ++i)
            three.reflections[size_t(i)] = {0.01f + 0.01f * float(i), 0.3f, 0.1f * float(i % 5) - 0.2f};
        env.set(three);
        const std::vector<float> nz = noise(480 * 2);
        std::vector<float> o(480 * 2);
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < 1000; ++b)
            env.process(nz.data(), o.data(), 480);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(secs < 2.5, "10 s of reverb (3 spaces + 16 echoes) renders in well under real time (s)", secs);
        std::printf("      (reverb cost: %.1f%% of one core)\n", secs / 10.0 * 100.0);
    }

    // ---- Through the mixer: a voice's send rings on after it ---------------
    {
        AudioDevice device(false);
        device.environment().load(SoundBank::shared());
        EnvironmentParams p;
        p.weight[size_t(Space::Garage)] = 1.0f;
        p.wet = 0.8f;
        device.environment().set(p);
        auto clip = std::make_shared<Clip>();
        clip->samples = noise(4800); // 0.1 s
        clip->rate = 48000.0f;
        std::vector<float> buf(48000 * 2, 0.0f);
        device.mix(buf.data(), 48000); // settle the glide
        OneShotVoice::Params dry;
        dry.gain = 0.3f;
        device.add(std::make_shared<OneShotVoice>(clip, dry));
        std::fill(buf.begin(), buf.end(), 0.0f);
        device.mix(buf.data(), 48000);
        double tailDry = 0.0;
        for (size_t f = 9600; f < 48000; ++f)
            tailDry += double(buf[f * 2]) * buf[f * 2];
        OneShotVoice::Params wet = dry;
        wet.send = 1.0f;
        device.add(std::make_shared<OneShotVoice>(clip, wet));
        std::fill(buf.begin(), buf.end(), 0.0f);
        device.mix(buf.data(), 48000);
        double tailWet = 0.0;
        for (size_t f = 9600; f < 48000; ++f)
            tailWet += double(buf[f * 2]) * buf[f * 2];
        check(tailDry < 1e-9, "a dry voice stops when its recording does", tailDry);
        check(tailWet > 1e-4, "a voice sent to a garage rings on after it (energy)", tailWet);
        device.reverbVolume = 0.0f;
        device.add(std::make_shared<OneShotVoice>(clip, wet));
        std::vector<float> later(48000 * 2 * 4, 0.0f);
        device.mix(later.data(), 48000 * 4);
        double off = 0.0;
        for (size_t f = 48000 * 3; f < size_t(48000 * 4); ++f)
            off += double(later[f * 2]) * later[f * 2];
        check(off < 1e-9, "the Echo and reverb setting at 0 leaves it dry", off);
    }

    // ---- The probe reads the space ------------------------------------------
    {
        struct Scene {
            const char* name;
            std::vector<std::pair<glm::vec3, glm::vec3>> boxes; // centre, half size
        };
        const std::vector<Scene> scenes = {
            {"alley", {{{-3.3f, 10, 0}, {0.3f, 10, 60}}, {{3.3f, 10, 0}, {0.3f, 10, 60}}}},
            {"tunnel", {{{-4.3f, 3, 0}, {0.3f, 3, 150}}, {{4.3f, 3, 0}, {0.3f, 3, 150}}, {{0, 6.3f, 0}, {4.6f, 0.3f, 150}}}},
            {"garage", {{{0, 3.0f, 0}, {45, 0.3f, 45}}, {{-45, 1.5f, 0}, {0.3f, 1.5f, 45}}, {{45, 1.5f, 0}, {0.3f, 1.5f, 45}},
                        {{0, 1.5f, -45}, {45, 1.5f, 0.3f}}, {{0, 1.5f, 45}, {45, 1.5f, 0.3f}}}},
            {"field", {}},
        };
        for (const Scene& sc : scenes) {
            redline::physics::PhysicsWorld world;
            JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(400, 1, 400));
            world.addStatic(floor.GetPtr(), {0, -1, 0});
            std::vector<JPH::RefConst<JPH::Shape>> keep;
            for (const auto& [c, h] : sc.boxes) {
                keep.push_back(new JPH::BoxShape(JPH::Vec3(h.x, h.y, h.z)));
                world.addStatic(keep.back().GetPtr(), c);
            }
            world.step(1.0f / 60.0f);
            sandbox::SceneAcoustics a;
            for (int i = 0; i < 8; ++i)
                a.update({0, 1.7f, 0}, {0, 0, -1}, {0, 1, 0}, 15.0f, 60.0f, &world, nullptr, 1.0f / 60.0f);
            const EnvironmentParams& e = a.environment();
            int top = 0;
            for (int s = 1; s < kSpaces; ++s)
                if (e.weight[size_t(s)] > e.weight[size_t(top)])
                    top = s;
            const std::string name = sc.name;
            if (name == "field") {
                check(e.wet < 0.25f, "an open field is nearly dry (wet)", e.wet);
                check(e.reflectionCount == 0, "and has no walls to echo off", e.reflectionCount);
                continue;
            }
            check(name == spaceName(Space(top)), "the probe hears a " + name + " (it picked " + spaceName(Space(top)) + ")", e.weight[size_t(top)]);
            if (name == "alley") {
                float first = 1e9f;
                for (int i = 0; i < e.reflectionCount; ++i)
                    first = std::min(first, e.reflections[size_t(i)].delay);
                check(std::abs(first - 6.0f / speedOfSound(15.0f)) < 0.002f, "the alley wall 3 m away answers after the 6 m round trip (s)", first);
                bool flutter = false;
                for (int i = 0; i < e.reflectionCount; ++i)
                    flutter |= std::abs(e.reflections[size_t(i)].delay - 2.0f * 6.0f / speedOfSound(15.0f)) < 0.002f;
                check(flutter, "and the two walls flutter (wall to wall and back)", 0);
                check(e.wet > 0.25f, "an alley rings more than a field (wet)", e.wet);
            }
            if (name == "tunnel")
                check(a.probe().ceiling < 6.0f && a.probe().sky < 0.2f, "a roof overhead, no sky (ceiling m)", a.probe().ceiling);
        }
    }

    std::printf(g_failed ? "%d acoustics check(s) FAILED\n" : "All acoustics checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
