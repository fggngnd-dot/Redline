#include "Sound.h"

#include <redline/Log.h>
#include <redline/Mesh.h>
#include <redline/Textures.h>

#include <algorithm>

namespace deck {
using namespace redline::audio;

namespace {
// Small things that must answer at once: read at the start, never let go.
constexpr const char* kAlways[] = {"cards/deal", "cards/flip", "cards/shuffle", "cards/slide", "chips/pile_push", "chips/single", "chips/slide", "chips/stack", "coins/cascade", "coins/drop_coins",
                                   "coins/drop_metal", "roulette/ball_deflector", "roulette/ball_drop", "roulette/ball_launch", "roulette/ball_pocket", "slots/bell", "slots/coin_payout", "slots/jackpot",
                                   "slots/lever_pull", "slots/reel_spin", "slots/reel_stop", "room/glass_clink", "room/step_carpet", "room/step_steel", "steps/concrete_walk", "steps/concrete_run", "metal/bang",
                                   "ship/valve_crank", "ship/hull_creak"};
float fall(float distance, float near) { return near / std::max(near, near + (distance - near) * 1.0f); }
} // namespace

Sound::Sound(bool speakers) : m_device(speakers)
{
    m_device.environment().load(SoundBank::shared());
    m_ear.air.humidity = 88.0f;
    m_ear.air.temperatureC = 22.0f;
    m_ear.updateAir();
    m_loader = std::thread([this] { loader(); });
    for (const char* n : kAlways) {
        want(n, true);
        const std::lock_guard lock(m_mutex);
        m_loads[n].keep = true;
    }
}

Sound::~Sound()
{
    {
        const std::lock_guard lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    m_loader.join();
}

Sound::Clips Sound::read(const std::string& name, bool takes, float rate)
{
    // A bank of its own each time, so what's no longer used really goes.
    const bool ours = name.rfind("steps/", 0) != 0; // footsteps on concrete are Redline's
    SoundBank bank(ours ? redline::assetPath("deck/sounds") : redline::assetPath("sounds"), rate);
    if (takes)
        return bank.takes(name);
    if (ClipPtr c = bank.get(name))
        return {c};
    return {};
}

void Sound::loader()
{
    for (;;) {
        std::pair<std::string, bool> job;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stop || !m_todo.empty(); });
            if (m_stop)
                return;
            job = m_todo.front();
            m_todo.pop_front();
        }
        Clips clips = read(job.first, job.second, m_device.sampleRate());
        if (clips.empty())
            redline::log::error("No such sound: " + job.first);
        const std::lock_guard lock(m_mutex);
        Load& l = m_loads[job.first];
        l.clips = std::move(clips);
        l.ready = true;
    }
}

const Sound::Clips* Sound::want(const std::string& name, bool takes)
{
    std::unique_lock lock(m_mutex);
    const auto [it, fresh] = m_loads.try_emplace(name);
    it->second.unused = 0.0f;
    if (fresh) {
        if (m_device.running()) {
            m_todo.emplace_back(name, takes);
            lock.unlock();
            m_wake.notify_one();
            return nullptr;
        }
        it->second.clips = read(name, takes, m_device.sampleRate()); // no speakers: nobody minds the wait
        it->second.ready = true;
        if (it->second.clips.empty())
            redline::log::error("No such sound: " + name);
    }
    return it->second.ready && !it->second.clips.empty() ? &it->second.clips : nullptr;
}

void Sound::begin(float dt, const glm::vec3& ear, const glm::vec3& forward, const glm::vec3& up, bool cut)
{
    m_dt = dt;
    m_ear.velocity = cut || dt <= 0.0f ? glm::vec3(0.0f) : glm::clamp((ear - m_was) / dt, glm::vec3(-40.0f), glm::vec3(40.0f));
    m_was = ear;
    m_ear.position = ear;
    m_ear.forward = forward;
    m_ear.right = glm::normalize(glm::cross(forward, up));
    m_ear.up = glm::cross(m_ear.right, forward);
    m_space = {};
    for (auto& [key, l] : m_loops)
        l.said = false;
}

void Sound::end()
{
    for (auto it = m_loops.begin(); it != m_loops.end();) {
        Loop& l = it->second;
        l.quiet = l.said ? 0.0f : l.quiet + m_dt;
        if (!l.said)
            l.voice->gain = 0.0f;
        if (l.quiet > 1.5f) {
            m_device.remove(l.voice.get());
            it = m_loops.erase(it);
        } else
            ++it;
    }
    m_device.environment().set(m_space);
    // Long recordings nobody has asked for in a while make room.
    const std::lock_guard lock(m_mutex);
    for (auto it = m_loads.begin(); it != m_loads.end();) {
        it->second.unused += m_dt;
        it = !it->second.keep && it->second.ready && it->second.unused > 60.0f ? m_loads.erase(it) : std::next(it);
    }
}

Sound::Loop* Sound::loop(const std::string& name, uint32_t id)
{
    const Clips* c = want(name, false);
    if (!c)
        return nullptr;
    Loop& l = m_loops[{name, id}];
    if (!l.voice) { // everyone starts somewhere else in it
        l.voice = std::make_shared<LoopVoice>(c->front(), Bus::Effects, m_rng.unit() * c->front()->seconds());
        m_device.add(l.voice);
    }
    l.said = true;
    return &l;
}

void Sound::bed(const std::string& name, float gain, float cutoff, float pitch)
{
    if (gain < 0.002f)
        return;
    if (Loop* l = loop(name, 0)) {
        l->voice->gain = gain;
        l->voice->cutoffHz = cutoff;
        l->voice->pitch = pitch;
        l->voice->send = 0.05f;
    }
}

void Sound::from(const std::string& name, uint32_t id, const glm::vec3& at, float gain, float near, float pitch, const glm::vec3& velocity, float cutoff)
{
    const Placement p = place(m_ear, at, velocity);
    const float g = gain * fall(p.distance, near);
    if (g < 0.004f)
        return;
    if (Loop* l = loop(name, id + 1)) {
        l->voice->spatial = true;
        l->voice->place(p, g, pitch, cutoff);
    }
}

void Sound::once(const std::string& name, const glm::vec3& at, float gain, float near, float pitch, float cutoff)
{
    const Placement p = place(m_ear, at, glm::vec3(0.0f));
    const float g = gain * fall(p.distance, near);
    const Clips* c = want(name, true);
    if (g < 0.004f || !c)
        return;
    m_device.add(std::make_shared<OneShotVoice>((*c)[m_rng.below(uint32_t(c->size()))], OneShotVoice::placed(p, g, pitch, cutoff)));
}

void Sound::onceHere(const std::string& name, float gain, float pitch, float cutoff)
{
    const Clips* c = want(name, true);
    if (!c)
        return;
    OneShotVoice::Params p;
    p.gain = gain;
    p.pitch = pitch;
    p.cutoffHz = cutoff;
    p.send = 0.12f;
    m_device.add(std::make_shared<OneShotVoice>((*c)[m_rng.below(uint32_t(c->size()))], p));
}

void Sound::music(const std::vector<std::string>& records, const glm::vec3& at, float gain, float near, float cutoff)
{
    if (m_record.empty() || std::find(records.begin(), records.end(), m_record) == records.end() || m_recordLeft <= 0.0f) {
        m_record = records[m_turn++ % records.size()];
        m_recordLeft = 1e9f; // until it's been read
    }
    const auto it = m_loops.find({m_record, 1u});
    const bool fresh = it == m_loops.end();
    const Placement p = place(m_ear, at, glm::vec3(0.0f));
    const Clips* c = want(m_record, false);
    if (!c)
        return;
    if (fresh) {
        Loop l;
        l.voice = std::make_shared<LoopVoice>(c->front(), Bus::Music, 0.0f);
        m_device.add(l.voice);
        m_loops[{m_record, 1u}] = l;
        m_recordLeft = c->front()->seconds() - 0.3f;
    }
    m_recordLeft -= m_dt;
    Loop& l = m_loops[{m_record, 1u}];
    l.said = true;
    l.voice->spatial = true;
    l.voice->place(p, gain * fall(p.distance, near), 1.0f, cutoff);
}

void Sound::space(Space s, float weight, float wet)
{
    m_space.weight[size_t(s)] = weight;
    m_space.wet = std::max(m_space.wet, wet);
}

float Sound::hear(float seconds)
{
    const int frames = int(seconds * m_device.sampleRate());
    const size_t from = m_heard.size();
    m_heard.resize(from + size_t(frames) * 2);
    m_device.mix(m_heard.data() + from, frames);
    double sum = 0.0;
    for (size_t i = from; i < m_heard.size(); ++i)
        sum += double(m_heard[i]) * m_heard[i];
    return float(std::sqrt(sum / std::max<size_t>(1, m_heard.size() - from)));
}

bool Sound::save(const std::string& wav) const { return writeWav(wav, m_heard, int(m_device.sampleRate())); }

} // namespace deck
