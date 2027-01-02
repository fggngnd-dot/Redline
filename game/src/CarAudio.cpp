#include "CarAudio.h"

#include "acoustics/SceneAcoustics.h"

#include <redline/Audio.h>
#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <glm/geometric.hpp>

namespace sandbox {

using redline::audio::Bus;
using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;
using redline::audio::Voice;

namespace {

constexpr float kPi = 3.14159265f;

uint32_t hashStep(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(hashStep(s) >> 8) * (1.0f / 16777216.0f); }

// Seconds into a recording where it's loudest (the moment a pass-by is level with the mic).
float loudestAt(const redline::audio::Clip& c)
{
    const size_t win = size_t(c.rate * 0.1f), n = c.frames();
    double best = -1.0;
    size_t at = 0;
    for (size_t f0 = 0; f0 + win <= n; f0 += win / 2) {
        double e = 0.0;
        for (size_t f = f0; f < f0 + win; f += 4) {
            const float x = c.mono(double(f));
            e += double(x) * x;
        }
        if (e > best) {
            best = e;
            at = f0 + win / 2;
        }
    }
    return float(at) / c.rate;
}

const char* engineName(EngineSound s)
{
    switch (s) {
    case EngineSound::Inline4: return "inline4";
    case EngineSound::V6: return "v6";
    case EngineSound::V8: return "v8";
    case EngineSound::Flat6: return "flat6";
    case EngineSound::Inline6: return "inline6";
    case EngineSound::Electric: return "electric";
    case EngineSound::Diesel: return "diesel";
    case EngineSound::V10: return "v10";
    case EngineSound::V12: return "v12";
    case EngineSound::Steam: return "steam";
    }
    return "inline4";
}

std::shared_ptr<EngineTable> loadTable(const std::string& name, int depth = 0)
{
    auto table = std::make_shared<EngineTable>();
    std::ifstream f(redline::assetPath("sounds/engines/" + name + ".txt"));
    if (!f) {
        redline::log::warn("Sound: missing engine table sounds/engines/" + name + ".txt");
        return table;
    }
    SoundBank& bank = SoundBank::shared();
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream in(line);
        std::string word;
        in >> word;
        if (word == "idle") {
            in >> table->idleRpm;
            table->idle = bank.get("engines/" + name + "_idle");
        } else if (word == "borrow" && depth == 0) {
            std::string from;
            float retune = 1.0f;
            in >> from >> retune;
            auto src = loadTable(from, 1);
            table->grains = src->grains;
            table->onLoad = src->onLoad;
            table->offLoad = src->offLoad;
            table->retune = retune;
        } else if (word == "body") {
            in >> table->lowDb >> table->highDb >> table->drive >> table->idleLoud;
        } else if (word == "point") {
            EngineTable::Point p;
            int load = 1;
            in >> p.start >> p.length >> p.rpm >> load;
            (load ? table->onLoad : table->offLoad).push_back(p);
        }
    }
    if (!table->grains && (!table->onLoad.empty() || !table->offLoad.empty()))
        table->grains = bank.get("engines/" + name);
    auto byRpm = [](const EngineTable::Point& a, const EngineTable::Point& b) { return a.rpm < b.rpm; };
    std::sort(table->onLoad.begin(), table->onLoad.end(), byRpm);
    std::sort(table->offLoad.begin(), table->offLoad.end(), byRpm);
    return table;
}

// Plays overlapping grains (Hann-windowed slices, half overlapped) from one window of an engine
// recording, retuned by `rate`. Each grain carries on from where the last one was reading, so
// overlapping grains hold the same stretch of sound in step and sum back to the recording itself;
// only when the reading reaches the window's end does a grain jump back to a random place in it
// (one smooth crossfade, never a repeating pattern). Random starts on every grain made the grains
// beat against each other: the engine sounded choppy.
struct GrainStream {
    // Overlapping windows (Hann, half overlap) that read the take one after another, so together they play
    // it straight through. All of a stream's windows read at the same, current rate: one that kept the rate
    // it started with would drift against its neighbour as the revs change, and the two would cancel and
    // add in turn (a flutter at the window rate). At the end of the take's window the stream steps back a
    // whole number of engine cycles (two turns), so the firing pulses carry on in time instead of restarting
    // somewhere random.
    struct Grain {
        double pos = 0.0;
        int age = 0, length = 0;
    };
    std::array<Grain, 4> grains{};
    int untilNext = 0;
    uint32_t rng = 1;
    const EngineTable::Point* last = nullptr;
    double next = 0.0; // where the next grain reads from, in clip frames

    float run(const redline::audio::Clip& clip, const EngineTable::Point* point, double rate, float gain, float sr)
    {
        const double step = rate * clip.rate / sr; // clip frames per output sample
        if (--untilNext <= 0 && point && gain > 1e-4f) {
            const int length = int(std::min(0.12, point->length * 0.5) * sr);
            untilNext = std::max(length / 2, 8);
            for (Grain& g : grains)
                if (g.age >= g.length) {
                    const double from = point->start * clip.rate;
                    const double read = double(length) * step; // clip frames this grain reads
                    const double span = std::max(0.0, point->length * clip.rate - read);
                    if (point != last || next < from) {
                        next = from + span * double(unit(rng));
                    } else if (next > from + span) {
                        const double cycle = 120.0 / double(std::max(point->rpm, 100.0f)) * clip.rate;
                        const double back = cycle * std::max(1.0, std::floor((next - from) / cycle));
                        next = next - back >= from ? next - back : from + span * double(unit(rng));
                    }
                    last = point;
                    g.pos = next;
                    g.age = 0;
                    g.length = length;
                    break;
                }
        }
        next += step; // the next window starts where this one is reading then: the two play the same sound
        float out = 0.0f;
        for (Grain& g : grains) {
            if (g.age >= g.length)
                continue;
            const float w = 0.5f - 0.5f * std::cos(2.0f * kPi * float(g.age) / float(g.length));
            out += clip.mono(g.pos) * w;
            g.pos += step;
            ++g.age;
        }
        return out * gain;
    }
};

// The two points around `rpm` and how much of each (equal-power crossfade in log rpm).
void bracket(const std::vector<EngineTable::Point>& pts, float rpm, const EngineTable::Point*& a,
             const EngineTable::Point*& b, float& wa, float& wb)
{
    a = b = nullptr;
    wa = wb = 0.0f;
    if (pts.empty())
        return;
    if (rpm <= pts.front().rpm) {
        a = &pts.front();
        wa = 1.0f;
        return;
    }
    if (rpm >= pts.back().rpm) {
        a = &pts.back();
        wa = 1.0f;
        return;
    }
    size_t i = 1;
    while (i < pts.size() && pts[i].rpm < rpm)
        ++i;
    a = &pts[i - 1];
    b = &pts[i];
    // Across the whole gap (a quick handover between two takes was rougher: tested 12-24).
    const float x = std::log(rpm / a->rpm) / std::log(std::max(b->rpm / a->rpm, 1.0001f));
    wa = std::cos(x * kPi * 0.5f);
    wb = std::sin(x * kPi * 0.5f);
}

} // namespace

std::shared_ptr<const EngineTable> engineTable(EngineSound sound)
{
    static std::mutex mutex;
    static std::map<int, std::shared_ptr<const EngineTable>> cache;
    std::lock_guard<std::mutex> lock(mutex);
    auto& slot = cache[int(sound)];
    if (!slot)
        slot = loadTable(engineName(sound));
    return slot;
}

std::shared_ptr<const EngineTable> engineTable(const std::string& name)
{
    static std::mutex mutex;
    static std::map<std::string, std::shared_ptr<const EngineTable>> cache;
    std::lock_guard<std::mutex> lock(mutex);
    auto& slot = cache[name];
    if (!slot)
        slot = loadTable(name);
    return slot;
}

// A model's own engine recordings where it names them (CarDesign::engineTable), else its kind's.
static std::shared_ptr<const EngineTable> engineTableOf(const CarDesign& d)
{
    return d.engineTable.empty() ? engineTable(d.sound) : engineTable(d.engineTable);
}

// ---------------------------------------------------------------------------
// Engine

class EngineVoice final : public Voice {
public:
    std::atomic<float> rpm{800.0f}, load{0.0f}, volume{0.0f}, pan{0.0f}, redline{6500.0f};
    // 3D (SceneAcoustics): direction instead of pan, Doppler on the playback, air/walls as a low-pass.
    std::atomic<bool> spatial{false};
    std::atomic<float> azimuth{0.0f}, elevation{0.0f}, doppler{1.0f}, cutoffHz{20000.0f}, send{0.0f};
    float reverbSend() const override { return send.load(std::memory_order_relaxed); }

    EngineVoice(std::shared_ptr<const EngineTable> table, bool electric, uint32_t seed)
        : m_table(std::move(table)), m_electric(electric)
    {
        for (int i = 0; i < 4; ++i)
            m_streams[i].rng = seed * 2654435761u + uint32_t(i) * 97u + 1u;
        m_idleRate = m_table->idle ? double(m_table->idle->rate) : 48000.0;
        m_body = m_table->lowDb != 0.0f || m_table->highDb != 0.0f || m_table->drive > 0.0f;
        m_lowGain = std::pow(10.0f, m_table->lowDb / 20.0f);
        m_highGain = std::pow(10.0f, m_table->highDb / 20.0f);
        m_drive = m_table->drive;
    }

    void render(float* out, int frames, float sr) override
    {
        if (!m_table->valid() && !m_table->idle)
            return;
        const float smooth = 1.0f - std::exp(-1.0f / (0.02f * sr));
        const bool spatialNow = spatial.load(std::memory_order_relaxed);
        if (spatialNow)
            m_panner.begin(azimuth.load(std::memory_order_relaxed), elevation.load(std::memory_order_relaxed), sr, frames);
        const float cut = cutoffHz.load(std::memory_order_relaxed);
        const float dop = doppler.load(std::memory_order_relaxed);
        for (int n = 0; n < frames; ++n) {
            m_cut += (cut - m_cut) * smooth;
            m_doppler += (dop - m_doppler) * smooth * 0.25f;
            m_rpm += (rpm.load(std::memory_order_relaxed) - m_rpm) * smooth;
            m_load += (load.load(std::memory_order_relaxed) - m_load) * smooth * 0.15f; // ~0.15 s, as a throttle
            m_vol += (volume.load(std::memory_order_relaxed) - m_vol) * smooth;
            m_pan += (pan.load(std::memory_order_relaxed) - m_pan) * smooth;
            if (--m_untilPick <= 0) { // re-pick the windows every few ms (cheap, and smooth enough)
                pick();
                m_untilPick = 64;
            }
            float s = 0.0f;
            if (m_table->grains) {
                const redline::audio::Clip& clip = *m_table->grains;
                const float look = std::max(m_rpm, 100.0f) * m_table->retune;
                const float lOn = std::sqrt(std::clamp(m_load, 0.0f, 1.0f));
                const float lOff = std::sqrt(1.0f - std::clamp(m_load, 0.0f, 1.0f)) * 0.8f; // coasting: quieter
                const EngineTable::Point* pts[4] = {m_on[0], m_on[1], m_off[0], m_off[1]};
                float w[4] = {m_onW[0] * lOn, m_onW[1] * lOn, m_offW[0] * lOff, m_offW[1] * lOff};
                // A window keeps the stream that is already playing it as the revs move past it (the
                // lower point of one pair is the upper one of the next): switching streams would make
                // both jump at once, a stutter every few percent of a rev sweep.
                for (int pair = 0; pair < 4; pair += 2)
                    if (m_streams[pair].last == pts[pair + 1] || m_streams[pair + 1].last == pts[pair]) {
                        std::swap(pts[pair], pts[pair + 1]);
                        std::swap(w[pair], w[pair + 1]);
                    }
                float grains = 0.0f;
                for (int i = 0; i < 4; ++i)
                    if (pts[i])
                        grains += m_streams[i].run(clip, pts[i], double(look / pts[i]->rpm * m_doppler), w[i], sr);
                    else
                        m_streams[i].run(clip, nullptr, 1.0, 0.0f, sr);
                s = grains * (1.0f - m_idleMix);
            }
            if (m_table->idle && m_idleMix > 0.0f) {
                const redline::audio::Clip& idle = *m_table->idle;
                s += idle.mono(m_idlePos) * m_idleMix;
                m_idlePos += m_idleRate / sr * double(std::max(m_rpm, 200.0f) / m_table->idleRpm * m_doppler);
                if (m_idlePos >= double(idle.frames() - 1))
                    m_idlePos -= double(idle.frames() - 1);
            }
            if (m_electric) // a motor's whine only grows as it spins up
                s *= std::clamp(m_rpm / 2500.0f, 0.0f, 1.0f);
            // The recordings are levelled to one loudness; a real engine gets
            // louder with revs and throttle.
            const float rev = std::clamp(m_rpm / std::max(redline.load(std::memory_order_relaxed), 1000.0f), 0.0f, 1.1f);
            const float floor = m_table->idleLoud;
            s *= (floor + (1.0f - floor) * rev) * (0.8f + 0.2f * std::clamp(m_load, 0.0f, 1.0f));
            if (m_body) {
                // The chest of a big engine: lift the lows, ease the top, then a soft clip (tanh) that
                // rounds the loudest pulses into growl. Unity gain for quiet passages.
                m_lowLp += (s - m_lowLp) * (1.0f - std::exp(-6.2831853f * 170.0f / sr));
                m_highLp += (s - m_highLp) * (1.0f - std::exp(-6.2831853f * 3000.0f / sr));
                s += m_lowLp * (m_lowGain - 1.0f) + (s - m_highLp) * (m_highGain - 1.0f);
                if (m_drive > 0.0f)
                    s = std::tanh(s * m_drive) / m_drive;
            }
            if (m_cut < 19000.0f) { // far off or behind a wall: the air and the bricks take the top off
                m_lp += (s - m_lp) * (1.0f - std::exp(-6.2831853f * m_cut / sr));
                s = m_lp;
            } else {
                m_lp = s;
            }
            if (spatialNow) {
                float l, r;
                m_panner.process(s, l, r);
                out[n * 2] += l * m_vol;
                out[n * 2 + 1] += r * m_vol;
                continue;
            }
            float gl, gr;
            redline::audio::panGains(m_pan, gl, gr);
            out[n * 2] += s * m_vol * gl;
            out[n * 2 + 1] += s * m_vol * gr;
        }
    }

private:
    void pick()
    {
        const float look = std::max(m_rpm, 100.0f) * m_table->retune;
        bracket(m_table->onLoad, look, m_on[0], m_on[1], m_onW[0], m_onW[1]);
        bracket(m_table->offLoad, look, m_off[0], m_off[1], m_offW[0], m_offW[1]);
        if (m_table->onLoad.empty()) // only one load recorded: use it for both
            bracket(m_table->offLoad, look, m_on[0], m_on[1], m_onW[0], m_onW[1]);
        if (m_table->offLoad.empty())
            bracket(m_table->onLoad, look, m_off[0], m_off[1], m_offW[0], m_offW[1]);
        // Near idle the car's own idle recording takes over.
        float idle = 0.0f;
        if (m_table->idle) {
            const float above = (m_rpm - m_table->idleRpm) / (0.7f * m_table->idleRpm);
            idle = m_table->valid() ? std::clamp(1.0f - above, 0.0f, 1.0f) : 1.0f;
            idle *= 1.0f - 0.5f * std::clamp(m_load, 0.0f, 1.0f); // blipping the throttle at a light
        }
        m_idleMix = idle;
    }

    std::shared_ptr<const EngineTable> m_table;
    bool m_electric;
    GrainStream m_streams[4];
    const EngineTable::Point* m_on[2] = {nullptr, nullptr};
    const EngineTable::Point* m_off[2] = {nullptr, nullptr};
    float m_onW[2] = {0, 0}, m_offW[2] = {0, 0};
    float m_rpm = 800.0f, m_load = 0.0f, m_vol = 0.0f, m_pan = 0.0f, m_idleMix = 1.0f;
    float m_cut = 20000.0f, m_doppler = 1.0f, m_lp = 0.0f;
    bool m_body = false;
    float m_lowGain = 1.0f, m_highGain = 1.0f, m_drive = 0.0f, m_lowLp = 0.0f, m_highLp = 0.0f;
    redline::audio::SpatialPanner m_panner;
    int m_untilPick = 0;
    double m_idlePos = 0.0, m_idleRate = 48000.0;
};

EnginePlayer::EnginePlayer(redline::audio::AudioDevice& device, const std::string& table, bool electric, float redlineRpm, uint32_t seed)
    : m_device(device), m_voice(std::make_shared<EngineVoice>(engineTable(table), electric, seed))
{
    m_voice->redline = redlineRpm;
    m_voice->volume = 0.0f;
    m_device.add(m_voice);
}

EnginePlayer::~EnginePlayer() { m_device.remove(m_voice.get()); }

void EnginePlayer::set(float rpm, float load, float volume, float pan, float cutoffHz)
{
    m_voice->rpm = rpm;
    m_voice->load = load;
    m_voice->volume = volume;
    m_voice->pan = pan;
    m_voice->cutoffHz = cutoffHz;
}

// ---------------------------------------------------------------------------

CarAudio::CarAudio(redline::audio::AudioDevice& device) : m_device(device), m_bank(SoundBank::shared())
{
    m_road = std::make_shared<LoopVoice>(m_bank.get("cars/road"));
    m_roadWet = std::make_shared<LoopVoice>(m_bank.get("cars/road_wet"), Bus::Effects, 3.0f);
    m_roadWet->gain = 0.0f;
    m_device.add(m_roadWet);
    if (ClipPtr snow = m_bank.get("cars/road_snow")) {
        m_roadSnow = std::make_shared<LoopVoice>(snow, Bus::Effects, 1.0f);
        m_roadSnow->gain = 0.0f;
        m_device.add(m_roadSnow);
    }
    m_wetPass = m_bank.takes("cars/wet_pass");
    for (const ClipPtr& c : m_wetPass)
        m_wetPassPeak.push_back(c ? loudestAt(*c) : 0.0f);
    m_squeal = std::make_shared<LoopVoice>(m_bank.get("cars/tyre_squeal"));
    m_horn = std::make_shared<LoopVoice>(m_bank.get("cars/horn_hold"));
    m_whistle = std::make_shared<LoopVoice>(m_bank.get("cars/whistle_hold"));
    m_device.add(m_road);
    m_device.add(m_squeal);
    m_device.add(m_horn);
    m_device.add(m_whistle);
    m_helicopter = std::make_shared<LoopVoice>(m_bank.get("cars/helicopter"));
    m_device.add(m_helicopter);
    m_flap = std::make_shared<LoopVoice>(m_bank.get("cars/tyre_flap"));
    m_rim = std::make_shared<LoopVoice>(m_bank.get("cars/rim_scrape"));
    m_device.add(m_flap);
    m_device.add(m_rim);
    m_tyrePops = m_bank.takes("guns/tyre_pop");
    if (m_tyrePops.empty())
        if (redline::audio::ClipPtr one = m_bank.get("guns/tyre_pop"))
            m_tyrePops.push_back(one);
    const char* sirenNames[3] = {"cars/siren_police", "cars/siren_ambulance", "cars/siren_fire"};
    for (int slot = 0; slot < 2; ++slot)
        for (int k = 0; k < 3; ++k) {
            m_sirens[slot][k] = std::make_shared<LoopVoice>(m_bank.get(sirenNames[k]), Bus::Effects, 3.7f * float(slot));
            m_device.add(m_sirens[slot][k]);
        }
    m_crashHeavy = m_bank.takes("cars/crash_heavy");
    m_crashLight = m_bank.takes("cars/crash_light");
    m_crashGlass = m_bank.takes("cars/crash_glass");
    m_airBrakes = m_bank.takes("city/air_brake"); // the same real recordings the city trucks use
    m_honks = m_bank.takes("cars/honk");
    m_shotsNear = m_bank.takes("guns/pistol");
    m_shotsFar = m_bank.takes("guns/distant");
}

CarAudio::~CarAudio()
{
    if (m_engine)
        m_device.remove(m_engine.get());
    m_device.remove(m_road.get());
    m_device.remove(m_roadWet.get());
    if (m_roadSnow)
        m_device.remove(m_roadSnow.get());
    m_device.remove(m_squeal.get());
    m_device.remove(m_horn.get());
    m_device.remove(m_whistle.get());
    m_device.remove(m_flap.get());
    m_device.remove(m_rim.get());
    for (auto& slot : m_sirens)
        for (auto& v : slot)
            m_device.remove(v.get());
    for (TrafficVoice& t : m_traffic) {
        if (t.engine)
            m_device.remove(t.engine.get());
        if (t.road)
            m_device.remove(t.road.get());
    }
}

int CarAudio::trafficVoices() const
{
    int n = 0;
    for (const TrafficVoice& t : m_traffic)
        n += t.agent != 0 ? 1 : 0;
    return n;
}

void CarAudio::traffic(const TrafficSystem& traffic, const Car* own, const glm::vec3& listener,
                       const glm::vec3& listenerRight, float dt)
{
    // The nearest moving (or idling) cars within earshot.
    constexpr float kReach = 70.0f;
    std::vector<std::pair<float, const TrafficAgent*>> near;
    for (const auto& a : traffic.agents()) {
        if (a->mode == TrafficAgent::Mode::Abandoned || (own && a->car == own))
            continue;
        const float d = glm::length(a->position - listener);
        if (d < kReach)
            near.emplace_back(d, a.get());
    }
    std::sort(near.begin(), near.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    if (near.size() > size_t(kTrafficVoices))
        near.resize(size_t(kTrafficVoices));

    auto isNear = [&](uint32_t id) {
        for (const auto& n : near)
            if (n.second->id == id)
                return true;
        return false;
    };
    // Free the voices of cars that drove off; then give the newcomers a voice.
    for (TrafficVoice& t : m_traffic)
        if (t.agent && !isNear(t.agent)) {
            m_device.remove(t.engine.get());
            m_device.remove(t.road.get());
            m_device.remove(t.roadWet.get());
            t = TrafficVoice{};
        }
    for (const auto& [d, a] : near) {
        TrafficVoice* v = nullptr;
        for (TrafficVoice& t : m_traffic)
            if (t.agent == a->id)
                v = &t;
        if (!v) {
            for (TrafficVoice& t : m_traffic)
                if (!t.agent) {
                    v = &t;
                    break;
                }
            if (!v)
                continue;
            const CarDesign& design = carCatalogue()[size_t(a->model) % carCatalogue().size()];
            v->agent = a->id;
            v->engine = std::make_shared<EngineVoice>(engineTableOf(design), design.sound == EngineSound::Electric,
                                                      a->id * 7919u + 3u);
            v->engine->redline = design.physics.redlineRpm;
            v->road = std::make_shared<LoopVoice>(m_bank.get("cars/road"), Bus::Effects, float(a->id % 7));
            v->roadWet = std::make_shared<LoopVoice>(m_bank.get("cars/road_wet"), Bus::Effects, float(a->id % 11));
            v->roadWet->gain = 0.0f;
            v->rpm = 800.0f;
            v->lastDistance = d;
            m_device.add(v->engine);
            m_device.add(v->road);
            m_device.add(v->roadWet);
        }
        // The revs: a physics car knows them; a far-off ghost gets them from its
        // speed through a plain five-speed box (shifting at ~2,900 rpm).
        float rpm, load;
        if (a->car && a->car->vehicle) {
            const auto& s = a->car->vehicle->state();
            rpm = s.rpm;
            load = s.throttle;
        } else {
            const float speed = std::max(0.0f, a->speed);
            const float gearWidth = 7.0f; // m/s per gear
            const int gear = std::min(4, int(speed / gearWidth));
            const float inGear = (speed - float(gear) * gearWidth) / gearWidth;
            rpm = speed < 0.8f ? 800.0f : 1300.0f + 1600.0f * std::min(1.0f, inGear) + 150.0f * float(gear);
            load = a->braking || speed < 0.8f ? 0.05f : 0.45f;
        }
        v->rpm += (rpm - v->rpm) * std::min(1.0f, dt * 6.0f);
        const glm::vec3 off = a->position - listener;
        const float pan = d > 0.5f ? glm::dot(off / d, listenerRight) * 0.7f : 0.0f;
        const float near01 = 1.0f / (1.0f + (d / 9.0f) * (d / 9.0f));
        const float fade = std::clamp((kReach - d) / 15.0f, 0.0f, 1.0f); // no pop at the edge of earshot
        v->engine->rpm = v->rpm;
        v->engine->load = load;
        v->engine->volume = 0.55f * near01 * fade;
        v->engine->pan = pan;
        const float speed = std::abs(a->speed);
        const float wet = std::clamp(roadWet, 0.0f, 1.0f);
        const float rollGain = std::min(1.0f, speed / 18.0f) * 0.5f * near01 * fade;
        const float roadGain = rollGain * (1.0f - 0.5f * wet);
        const float wetGain = rollGain * wet * 1.1f;
        const float roadPitch = 0.8f + std::min(0.5f, speed / 60.0f);
        const glm::vec3 vel = glm::vec3(std::sin(a->yaw), 0.0f, std::cos(a->yaw)) * a->speed;
        // Audio A3: on a wet road a car coming by throws up a hiss of spray. The
        // recording is a real wet pass-by, started so its loudest moment lands as
        // the car draws level.
        if (dt > 1e-4f) {
            const float closing = (v->lastDistance - d) / dt;
            v->lastDistance = d;
            if (closing < -1.0f && d > 25.0f)
                v->sprayed = false;
            if (!v->sprayed && wet > 0.25f && speed > 8.0f && closing > 4.0f && !m_wetPass.empty()) {
                const size_t k = size_t(a->id * 2654435761u) % m_wetPass.size();
                const float arrive = d / closing;
                if (arrive <= m_wetPassPeak[k] + 0.1f) {
                    v->sprayed = true;
                    // Where it'll be when it's level with you, and how close it passes.
                    const glm::vec3 level = a->position + vel * arrive;
                    const float miss = std::max(2.0f, glm::length(level - listener));
                    const float g = wet * std::min(1.0f, speed / 20.0f) * 1.2f / (1.0f + (miss / 8.0f) * (miss / 8.0f));
                    if (g > 0.01f) {
                        OneShotVoice::Params p = placedOneShot(level, listener, listenerRight, g,
                                                               0.9f + 0.2f * std::min(1.0f, speed / 30.0f), 12000.0f, vel);
                        p.spread = 0.5f; // the spray comes from the whole car going by
                        if (p.gain > 0.002f)
                            m_device.add(std::make_shared<OneShotVoice>(m_wetPass[k], p));
                        ++m_wetPasses;
                    }
                }
            }
        }
        if (SceneAcoustics* acoustics = SceneAcoustics::current()) {
            // Passing by: Doppler, the walls between, and which way it is in your head.
            const redline::audio::Placement where = acoustics->placeLasting(0x7a0000000ull + a->id, a->position, vel);
            v->engine->spatial = true;
            v->engine->azimuth = where.azimuth;
            v->engine->elevation = where.elevation;
            v->engine->doppler = where.doppler;
            v->engine->cutoffHz = where.cutoffHz;
            v->engine->send = where.send;
            v->engine->volume = 0.55f * near01 * fade * where.gainScale;
            v->road->place(where, roadGain, roadPitch);
            v->roadWet->place(where, wetGain, roadPitch * 1.05f);
        } else {
            v->road->gain = roadGain;
            v->road->pitch = roadPitch;
            v->road->pan = pan;
            v->roadWet->gain = wetGain;
            v->roadWet->pitch = roadPitch * 1.05f;
            v->roadWet->pan = pan;
        }
    }
}

void CarAudio::playOneShot(const std::vector<ClipPtr>& takes, float gain, float pan, float pitch, float cutoff, float delay)
{
    if (takes.empty() || gain < 0.003f)
        return;
    OneShotVoice::Params p;
    p.gain = gain;
    p.pan = pan;
    p.pitch = pitch;
    p.cutoffHz = cutoff;
    p.delay = delay;
    m_device.add(std::make_shared<OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
}

void CarAudio::playAt(const std::vector<ClipPtr>& takes, const glm::vec3& at, const glm::vec3& listener,
                      const glm::vec3& listenerRight, float gain, float pitch, float fallbackCutoff, float extraDelay)
{
    if (takes.empty() || gain < 0.003f)
        return;
    OneShotVoice::Params p = placedOneShot(at, listener, listenerRight, gain, pitch, fallbackCutoff);
    p.delay += extraDelay;
    if (p.gain < 0.002f)
        return;
    m_device.add(std::make_shared<OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
}

void CarAudio::sirens(const std::vector<SirenSource>& sources, const glm::vec3& listener, const glm::vec3& listenerRight)
{
    struct Remember { // where each siren was, for its speed next frame
        CarAudio& self;
        const std::vector<SirenSource>& sources;
        ~Remember()
        {
            self.m_sirenLast.clear();
            for (const SirenSource& s : sources)
                self.m_sirenLast[s.id] = s.position;
        }
    } remember{*this, sources};
    const SirenSource* best[2] = {nullptr, nullptr};
    float dist[2] = {1e30f, 1e30f};
    for (const SirenSource& s : sources) {
        const float d = glm::length(s.position - listener);
        if (d < dist[0]) {
            best[1] = best[0];
            dist[1] = dist[0];
            best[0] = &s;
            dist[0] = d;
        } else if (d < dist[1]) {
            best[1] = &s;
            dist[1] = d;
        }
    }
    for (int i = 0; i < 2; ++i) {
        float pan = 0.0f, gain = 0.0f, cutoff = 20000.0f;
        int kind = -1;
        if (best[i]) {
            const glm::vec3 d = best[i]->position - listener;
            const float len = glm::length(d);
            kind = std::clamp(best[i]->kind, 0, 2);
            pan = len > 0.5f ? glm::dot(d / len, listenerRight) * 0.7f : 0.0f;
            gain = 0.55f / (1.0f + (len / 45.0f) * (len / 45.0f)); // sirens carry
            cutoff = 16000.0f / (1.0f + len / 120.0f);
        }
        SceneAcoustics* acoustics = SceneAcoustics::current();
        if (best[i] && acoustics) {
            // How fast it's coming (from where it was last frame): the wail drops as it passes.
            glm::vec3 vel(0.0f);
            auto it = m_sirenLast.find(best[i]->id);
            if (it != m_sirenLast.end() && m_sirenDt > 1e-4f) {
                vel = (best[i]->position - it->second) / m_sirenDt;
                if (glm::length(vel) > 70.0f)
                    vel = glm::vec3(0.0f);
            }
            const redline::audio::Placement where = acoustics->placeLasting(0x5100000000ull + best[i]->id, best[i]->position, vel);
            const float len = where.distance;
            for (int k = 0; k < 3; ++k)
                m_sirens[i][k]->place(where, k == kind ? 0.55f / (1.0f + (len / 45.0f) * (len / 45.0f)) : 0.0f);
            continue;
        }
        for (int k = 0; k < 3; ++k) {
            LoopVoice& v = *m_sirens[i][k];
            v.gain = k == kind ? gain : 0.0f;
            v.pan = pan;
            v.cutoffHz = cutoff;
            v.spatial = false;
            v.pitch = 1.0f;
        }
    }
}

void CarAudio::helicopter(const glm::vec3& position, float rotor, float closing, bool paused, const glm::vec3& listener,
                          const glm::vec3& listenerRight)
{
    const glm::vec3 d = position - listener;
    const float len = glm::length(d);
    LoopVoice& v = *m_helicopter;
    // Heard blocks away, as a thud: the air takes the top off it first.
    v.gain = paused || rotor < 0.05f ? 0.0f : 0.85f * rotor / (1.0f + (len / 130.0f) * (len / 130.0f));
    v.pan = len > 0.5f ? glm::dot(d / len, listenerRight) * 0.6f : 0.0f;
    v.cutoffHz = 14000.0f / (1.0f + len / 110.0f);
    v.pitch = std::max(0.3f, rotor) * 343.0f / (343.0f - std::clamp(closing, -80.0f, 80.0f));
    if (SceneAcoustics* acoustics = SceneAcoustics::current()) {
        // Overhead, behind the towers, the air thinning out its top: where it is, not just left or right.
        const redline::audio::Placement where = acoustics->placeLasting(0x4e11ull, position);
        const float pitch = v.pitch.load();
        v.place(where, v.gain.load(), pitch);
    }
}

void CarAudio::events(const std::vector<HornEvent>& horns, const std::vector<glm::vec3>& shots, const glm::vec3& listener,
                      const glm::vec3& listenerRight)
{
    for (const HornEvent& h : horns) {
        const float d = glm::length(h.position - listener);
        const float gain = 0.7f / (1.0f + (d / 14.0f) * (d / 14.0f));
        if (gain < 0.02f || m_honks.empty())
            continue;
        // Short toots use the short takes, long blasts the long ones.
        const size_t half = std::max<size_t>(1, m_honks.size() / 2);
        const size_t rest = m_honks.size() - half;
        const size_t pick = h.seconds < 0.4f || rest == 0 ? hashStep(m_seed) % half : half + hashStep(m_seed) % rest;
        OneShotVoice::Params p = placedOneShot(h.position, listener, listenerRight, gain, std::clamp(h.pitch, 0.8f, 1.2f),
                                               16000.0f / (1.0f + d / 80.0f));
        p.length = std::max(h.seconds, 0.15f) + 0.15f;
        m_device.add(std::make_shared<OneShotVoice>(m_honks[std::min(pick, m_honks.size() - 1)], p));
    }
    for (const glm::vec3& p : shots) {
        const float d = glm::length(p - listener);
        const bool far = d > 70.0f;
        playAt(far ? m_shotsFar : m_shotsNear, p, listener, listenerRight, (far ? 1.4f : 0.9f) / (1.0f + d / 25.0f),
               0.97f + 0.06f * unit(m_seed), 18000.0f / (1.0f + d / 90.0f));
        if (const char* space = tailAt ? tailAt(p) : nullptr; space && !far) // the street rings with it
            playAt(m_bank.takes(space), p, listener, listenerRight, 0.5f / (1.0f + d / 40.0f), 1.0f,
                   12000.0f / (1.0f + d / 150.0f), 0.004f);
    }
}

void CarAudio::update(const Car* car, const std::vector<CrashEvent>& crashes, const glm::vec3& listener,
                      const glm::vec3& listenerRight, bool horn, float dt)
{
    if (dt > 1e-4f)
        m_sirenDt = dt;
    auto distanceGain = [&](const glm::vec3& p) {
        const float d = glm::length(p - listener);
        return 1.0f / (1.0f + (d / 12.0f) * (d / 12.0f));
    };
    auto panOf = [&](const glm::vec3& p) {
        const glm::vec3 d = p - listener;
        const float len = glm::length(d);
        return len > 0.5f ? glm::dot(d / len, listenerRight) * 0.7f : 0.0f;
    };

    const uint32_t id = car ? car->id : 0;
    if (id != m_engineCar) {
        if (m_engine) {
            m_device.remove(m_engine.get());
            m_engine.reset();
        }
        if (car) {
            const CarDesign& d = carCatalogue()[size_t(car->model)];
            m_engine = std::make_shared<EngineVoice>(engineTableOf(d), d.sound == EngineSound::Electric, ++m_seed);
            m_engine->redline = d.physics.redlineRpm;
            m_device.add(m_engine);
            m_engineLevel = car->controls.engineRunning() ? 1.0f : 0.0f;
        }
        m_engineCar = id;
        m_airArmed = false;
    }
    if (car && m_engine) {
        const auto& s = car->vehicle->state();
        // A big rig's air brakes: pulled up to a stop, the brake valve dumps with a psst.
        if (carCatalogue()[size_t(car->model)].sound == EngineSound::Diesel) {
            const float v = glm::length(s.velocity);
            if (v > 4.0f)
                m_airArmed = true;
            else if (m_airArmed && v < 0.3f) {
                m_airArmed = false;
                playOneShot(m_airBrakes, 0.8f * distanceGain(car->current.position), panOf(car->current.position) * 0.5f,
                            0.96f + 0.08f * unit(m_seed), 16000.0f, 0.35f);
            }
        }
        m_engine->rpm = s.rpm;
        m_engine->load = s.throttle;
        // The engine only sounds while it runs (VehicleControls): it fires up
        // fast when the starter catches and dies away as the key comes out.
        const bool running = car->controls.engineRunning();
        const float rate = running ? 7.0f : 2.5f;
        m_engineLevel = running ? std::min(1.0f, m_engineLevel + rate * dt) : std::max(0.0f, m_engineLevel - rate * dt);
        m_engine->volume = 0.9f * m_engineLevel * std::min(1.0f, distanceGain(car->current.position) * 1.5f);
        m_engine->pan = panOf(car->current.position) * 0.4f;

        float skid = 0.0f;
        const float speed = glm::length(s.velocity);
        float hush = 0.0f; // winter S2: snow under the tyres muffles the road roar
        float wet = 0.0f;  // audio A3: standing water hisses under the tyres
        float snowy = 0.0f; // winter S8: packed snow and ice crunch and rumble under the tyres
        float spin = 0.0f;  // a wheel spinning on it
        for (size_t i = 0; i < std::min(car->wheels.size(), car->road.size()); ++i) { // (the four corners: their road)
            const auto& w = car->wheels[i];
            if (!w.onGround)
                continue;
            const float lateral = std::max(0.0f, glm::degrees(w.lateralSlip) - 7.0f) / 18.0f;
            const float longitudinal = std::max(0.0f, w.longitudinalSlip - 0.18f) * 1.6f;
            // Rubber only squeals on a surface it grips hard: on wet roads it
            // hisses, on snow and ice it slides almost silently.
            const WheelRoad& road = car->road[i];
            const float t = std::clamp((road.grip - 0.35f) / 0.6f, 0.0f, 1.0f);
            const float squealy = t * t * (3.0f - 2.0f * t) * (1.0f - 0.5f * road.wet);
            skid = std::max(skid, (std::min(lateral, 1.0f) * std::min(speed / 4.0f, 1.0f) + std::min(longitudinal, 1.0f)) * squealy);
            hush = std::max(hush, std::max(road.snow, road.ice ? 0.3f : 0.0f));
            snowy = std::max(snowy, std::max(road.snow, road.ice ? 0.6f : 0.0f));
            spin = std::max(spin, std::min(1.0f, longitudinal) * std::max(road.snow, road.ice ? 0.7f : 0.0f));
            wet = std::max(wet, road.wet * (1.0f - road.snow) * (road.offRoad ? 0.4f : 1.0f));
        }
        skid = std::min(skid, 1.0f);
        const float rolling = s.wheelsOnGround > 0 ? speed : 0.0f;
        const float v = std::clamp(rolling / 30.0f, 0.0f, 1.6f);
        const float roll = 0.55f * std::min(v * 1.4f, 1.3f) * (1.0f - 0.35f * hush);
        // Wet: the dry roar gives way to the hiss and spray of water under the tyres
        // (louder than dry at speed, as on a real wet road).
        m_road->gain = roll * (1.0f - 0.55f * wet);
        m_road->pitch = 0.75f + 0.45f * std::min(v, 1.2f);
        m_road->cutoffHz = (2500.0f + 9000.0f * std::min(v, 1.0f)) * (1.0f - 0.55f * hush);
        m_roadWet->gain = roll * wet * (0.9f + 0.4f * std::min(v, 1.0f));
        m_roadWet->pitch = 0.85f + 0.3f * std::min(v, 1.2f);
        m_roadWet->cutoffHz = 4000.0f + 14000.0f * std::min(v, 1.0f);
        // Real tyres on packed snow and ice: a crunchy rumble that rises with
        // speed, and a whirr when a wheel spins on it.
        if (m_roadSnow) {
            m_roadSnow->gain = std::max(roll * snowy * 1.6f, 0.5f * spin * (s.wheelsOnGround > 0 ? 1.0f : 0.0f));
            m_roadSnow->pitch = 0.8f + 0.4f * std::min(v, 1.2f) + 0.35f * spin;
            m_roadSnow->cutoffHz = 3000.0f + 12000.0f * std::min(v + spin, 1.0f);
        }
        m_squeal->gain = 0.5f * std::pow(skid, 1.3f);
        m_squeal->pitch = 0.94f + 0.1f * skid;
    } else {
        m_road->gain = 0.0f;
        m_roadWet->gain = 0.0f;
        if (m_roadSnow)
            m_roadSnow->gain = 0.0f;
        m_squeal->gain = 0.0f;
    }
    const bool hornOn = horn && car != nullptr;
    // A steam engine's horn is its whistle: the rising note on the pull, then the held note.
    const bool whistle = hornOn && carCatalogue()[size_t(car->model)].whistle;
    if (whistle && !m_hornWasOn)
        playOneShot({m_bank.get("cars/whistle_start")}, 0.4f, 0.0f, 1.0f, 20000.0f, 0.0f);
    m_whistleHeld = whistle ? m_whistleHeld + dt : 0.0f;
    m_horn->gain = hornOn && !whistle ? 0.45f : 0.0f;
    // (the held note takes over as the pull's own rise ends, 1.15 s in)
    m_whistle->gain = 0.4f * std::clamp((m_whistleHeld - 0.95f) / 0.2f, 0.0f, 1.0f);
    m_hornWasOn = hornOn;

    for (const CrashEvent& e : crashes) {
        const float gain = distanceGain(e.position) * (e.involvesPlayer ? 1.6f : 1.0f);
        if (gain < 0.02f)
            continue;
        const float strength = std::clamp(e.speed / 20.0f, 0.0f, 1.0f);
        const float cutoff = 18000.0f / (1.0f + glm::length(e.position - listener) / 60.0f);
        playAt(strength > 0.45f ? m_crashHeavy : m_crashLight, e.position, listener, listenerRight,
               gain * (0.35f + 0.65f * strength), 0.92f + 0.16f * unit(m_seed), cutoff);
        if (e.glass)
            playAt(m_crashGlass, e.position, listener, listenerRight, gain * 0.7f, 0.95f + 0.1f * unit(m_seed), cutoff, 0.02f);
    }
}

void CarAudio::tyres(const std::vector<CarTyreEvent>& events, const Car* own, const glm::vec3& listener,
                     const glm::vec3& listenerRight)
{
    auto distanceGain = [&](const glm::vec3& p) {
        const float d = glm::length(p - listener);
        return 1.0f / (1.0f + (d / 14.0f) * (d / 14.0f));
    };
    auto panOf = [&](const glm::vec3& p) {
        const glm::vec3 d = p - listener;
        const float len = glm::length(d);
        return len > 0.5f ? glm::dot(d / len, listenerRight) * 0.7f : 0.0f;
    };
    using redline::physics::TyreEventKind;
    for (const CarTyreEvent& ce : events) {
        const redline::physics::TyreEvent& e = ce.event;
        const float gain = distanceGain(e.position) * (own && ce.car == own->id ? 1.4f : 1.0f);
        if (gain < 0.02f)
            continue;
        const float cutoff = 18000.0f / (1.0f + glm::length(e.position - listener) / 60.0f);
        switch (e.kind) {
        case TyreEventKind::Burst: // the bang of a blowout
            playAt(m_tyrePops, e.position, listener, listenerRight, gain * 1.1f, 0.9f + 0.15f * unit(m_seed), cutoff);
            break;
        case TyreEventKind::KerbTrip: // the wheel slamming into the kerb
            playAt(std::clamp(e.strength / 12.0f, 0.0f, 1.0f) > 0.5f ? m_crashHeavy : m_crashLight, e.position, listener,
                   listenerRight, gain * std::clamp(e.strength / 10.0f, 0.3f, 1.0f), 0.85f + 0.1f * unit(m_seed), cutoff);
            break;
        case TyreEventKind::RimDown: // the last of the rubber goes: metal hits the road
            playAt(m_crashLight, e.position, listener, listenerRight, gain * 0.35f, 1.25f, cutoff);
            break;
        case TyreEventKind::Shed: break; // heard in the flap loop below
        }
    }
    // The player's car: a flat flaps and thumps; a bare rim screams on the asphalt.
    float flap = 0.0f, rim = 0.0f;
    if (own) {
        const float speed = std::abs(own->vehicle->state().forwardSpeed);
        for (const auto& w : own->wheels) {
            using redline::physics::TyreCondition;
            if (!w.onGround || w.detached)
                continue;
            if (w.tyre.condition == TyreCondition::Flat || w.tyre.condition == TyreCondition::Shredding ||
                (w.tyre.condition == TyreCondition::Leaking && w.tyre.pressure < 0.6f))
                flap += std::clamp(speed / 12.0f, 0.0f, 1.2f) * (w.tyre.condition == TyreCondition::Shredding ? 1.3f : 1.0f);
            if (w.tyre.sparking)
                rim += std::clamp(speed / 15.0f, 0.2f, 1.2f) * (w.tyre.digging ? 1.4f : 1.0f);
        }
        const float g = distanceGain(own->current.position) * 1.5f;
        m_flap->gain = 0.8f * std::min(flap, 1.6f) * std::min(g, 1.0f);
        // The recording thumps once a turn at ~13.4 m/s: played faster or slower,
        // the flapping keeps time with the wheel.
        m_flap->pitch = std::clamp(speed / 13.4f, 0.35f, 2.2f);
        m_rim->gain = 0.55f * std::min(rim, 1.6f) * std::min(g, 1.0f);
        m_rim->pitch = 0.85f + 0.01f * speed;
        m_flap->pan = m_rim->pan = panOf(own->current.position) * 0.4f;
    } else {
        m_flap->gain = 0.0f;
        m_rim->gain = 0.0f;
    }
}

bool renderCarAudioDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    std::vector<float> all;
    std::vector<float> block(size_t(512 * 2));
    auto run = [&](float seconds, const auto& setParams) {
        const int blocks = int(seconds * float(sr) / 512.0f);
        for (int b = 0; b < blocks; ++b) {
            setParams(float(b) / float(blocks));
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    // REDLINE_AUDIO_DEMO_CARS=slug,slug,... plays only those cars, in that order (before/after clips);
    // an entry @v6 (any engine sound's name) plays the first car with that engine.
    std::vector<const CarDesign*> cars;
    if (const char* only = std::getenv("REDLINE_AUDIO_DEMO_CARS")) {
        std::istringstream list(only);
        std::string slug;
        while (std::getline(list, slug, ','))
            for (const CarDesign& d : carCatalogue())
                if (d.slug == slug || (slug.size() > 1 && slug[0] == '@' && slug.substr(1) == engineName(d.sound))) {
                    std::printf("[redline] audio demo: %s (%s, idle %.0f, up to %.0f rpm)\n", d.slug.c_str(),
                                engineName(d.sound), d.physics.idleRpm, d.physics.shiftUpRpm);
                    cars.push_back(&d);
                    break;
                }
    } else {
        for (const CarDesign& d : carCatalogue())
            if (d.make != "Sorano" && d.make != "Rhenwald") // same sound as another model; keep the file short
                cars.push_back(&d);
    }
    for (const CarDesign* car : cars) {
        const CarDesign& d = *car;
        auto engine = std::make_shared<EngineVoice>(engineTableOf(d), d.sound == EngineSound::Electric, 11u);
        engine->redline = d.physics.redlineRpm;
        engine->volume = 0.9f;
        mixer.add(engine);
        const float idle = d.physics.idleRpm, top = d.physics.shiftUpRpm;
        if (const char* ramps = std::getenv("REDLINE_AUDIO_DEMO_RAMPS")) { // from:to:seconds:load,... (tuning)
            std::istringstream list(ramps);
            std::string r;
            while (std::getline(list, r, ',')) {
                float a = idle, b = idle, sec = 1.0f, load = 1.0f;
                std::sscanf(r.c_str(), "%f:%f:%f:%f", &a, &b, &sec, &load);
                run(sec, [&](float u) { engine->rpm = a + (b - a) * u; engine->load = load; });
            }
            mixer.remove(engine.get());
            run(0.6f, [](float) {});
            continue;
        }
        if (std::getenv("REDLINE_AUDIO_DEMO_CARS")) { // idle, one long pull through the revs, a long lift-off
            run(3.0f, [&](float) { engine->rpm = idle; engine->load = 0.0f; });
            run(7.0f, [&](float u) { engine->rpm = idle + (top - idle) * u; engine->load = 1.0f; });
            run(7.0f, [&](float u) { engine->rpm = top - (top - idle) * u; engine->load = 0.0f; });
            run(2.0f, [&](float) { engine->rpm = idle; engine->load = 0.0f; });
            mixer.remove(engine.get());
            run(0.6f, [](float) {});
            continue;
        }
        run(1.5f, [&](float) { engine->rpm = idle; engine->load = 0.0f; });
        for (int gear = 0; gear < 3; ++gear)
            run(1.6f + 0.5f * float(gear), [&](float u) {
                const float from = gear == 0 ? idle * 1.6f : top * 0.62f;
                engine->rpm = from + (top - from) * u;
                engine->load = 1.0f;
            });
        run(1.6f, [&](float u) { engine->rpm = top - (top - idle * 1.3f) * u; engine->load = 0.0f; });
        mixer.remove(engine.get());
        run(0.4f, [](float) {});
    }
    SoundBank& bank = SoundBank::shared();
    auto squeal = std::make_shared<LoopVoice>(bank.get("cars/tyre_squeal"));
    auto road = std::make_shared<LoopVoice>(bank.get("cars/road"));
    mixer.add(squeal);
    mixer.add(road);
    run(2.5f, [&](float u) {
        road->gain = 0.5f * (1.0f - u);
        squeal->gain = u < 0.15f ? u / 0.15f * 0.5f : 0.5f * (1.0f - 0.7f * u);
    });
    squeal->gain = 0.0f;
    road->gain = 0.0f;
    OneShotVoice::Params p;
    p.gain = 1.0f;
    mixer.add(std::make_shared<OneShotVoice>(bank.get("cars/crash_heavy"), p));
    mixer.add(std::make_shared<OneShotVoice>(bank.get("cars/crash_glass"), p));
    run(2.5f, [](float) {});
    auto horn = std::make_shared<LoopVoice>(bank.get("cars/horn_hold"));
    mixer.add(horn);
    run(1.0f, [&](float u) { horn->gain = u < 0.7f ? 0.45f : 0.0f; });
    const char* sirens[3] = {"cars/siren_police", "cars/siren_ambulance", "cars/siren_fire"};
    for (const char* s : sirens) {
        auto v = std::make_shared<LoopVoice>(bank.get(s));
        mixer.add(v);
        run(4.0f, [&](float u) { v->gain = 0.55f * std::sin(u * kPi); });
        mixer.remove(v.get());
    }
    return redline::audio::writeWav(path, all, sr);
}

} // namespace sandbox
