#include "redline/Music.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace redline::audio {

ClipPtr ScoreCue::stinger(const std::string& name) const
{
    for (const auto& [n, clip] : stingers)
        if (n == name)
            return clip;
    return nullptr;
}

std::shared_ptr<const ScoreCue> ScoreCue::load(SoundBank& bank, const std::string& name)
{
    std::ifstream f(bank.folder() + "/score/" + name + "/cue.txt");
    if (!f)
        return nullptr;
    auto cue = std::make_shared<ScoreCue>();
    cue->name = name;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream in(line);
        std::string key;
        in >> key;
        if (key == "bpm") {
            in >> cue->bpm;
        } else if (key == "beats") {
            in >> cue->beatsPerBar;
        } else if (key == "bars") {
            in >> cue->bars;
        } else if (key == "stem") {
            ScoreCue::Stem s;
            in >> s.name;
            for (float& g : s.level)
                in >> g;
            s.clip = bank.get("score/" + name + "/" + s.name);
            if (s.clip && cue->stems.size() < 16)
                cue->stems.push_back(std::move(s));
        } else if (key == "stinger") {
            std::string n;
            in >> n;
            if (ClipPtr c = bank.get("score/" + name + "/stinger_" + n))
                cue->stingers.emplace_back(n, c);
        }
    }
    // (a bank of stingers alone, like "stings", has no stems)
    if ((cue->stems.empty() && cue->stingers.empty()) || cue->bpm <= 0.0f || cue->beatsPerBar <= 0 || cue->bars <= 0)
        return nullptr;
    return cue;
}

void ScoreVoice::play(std::shared_ptr<const ScoreCue> cue, int level, Quantize when)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_wantCue = std::move(cue);
    m_wantCueLevel = level;
    m_wantWhen = when;
    m_cueDirty = true;
    if (level >= -1) {
        m_wantLevel = std::clamp(level, -1, kIntensityLevels - 1);
        m_levelDirty = false; // the level travels with the cue
    }
}

void ScoreVoice::setStingerBank(std::shared_ptr<const ScoreCue> bank)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_bank = std::move(bank);
}

std::string ScoreVoice::cueName() const
{
    std::lock_guard<std::mutex> lock(m_nameMutex);
    return m_cueName;
}

void ScoreVoice::setIntensity(int level)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_wantLevel = std::clamp(level, -1, kIntensityLevels - 1);
    m_levelDirty = true;
}

void ScoreVoice::stinger(const std::string& name, Quantize when)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_wantStingers.emplace_back(name, when);
}

namespace {

float stereoAt(const Clip& c, size_t frame, int ch)
{
    const size_t n = c.frames();
    if (n == 0)
        return 0.0f;
    frame %= n;
    return c.channels == 2 ? c.samples[frame * 2 + size_t(ch)] : c.samples[frame];
}

} // namespace

void ScoreVoice::render(float* out, int frames, float sampleRate)
{
    // The game's requests (never wait on the game thread: try again next block).
    if (m_mutex.try_lock()) {
        m_bankNow = m_bank;
        if (m_cueDirty) {
            m_cueDirty = false;
            if (m_wantCue && (!m_cue || !m_playing.load())) {
                m_cue = m_wantCue; // nothing playing: from the top, now
                m_frame = 0.0;
                m_totalBeats = 0.0;
                m_gain.fill(0.0f);
                m_target.fill(0.0f);
                m_stopping = false;
                m_levelPending = true;
                m_pendingLevel = m_wantCueLevel >= -1 ? m_wantCueLevel : std::max(0, m_level);
                m_nextCue.reset();
                m_cueChanges.fetch_add(1);
                if (ClipPtr in = m_cue->stinger("in"))
                    m_stingers.push_back({in, 0.0, 0.0});
            } else if (m_wantCue && m_wantCue != m_cue) {
                m_nextCue = m_wantCue; // hands over on the next bar line (or beat)
                m_nextLevel = m_wantCueLevel;
                m_nextWhen = m_wantWhen;
            } else if (m_wantCue == m_cue) {
                m_nextCue.reset(); // changed its mind: stay
                if (m_wantCueLevel >= -1) {
                    m_pendingLevel = m_wantCueLevel;
                    m_levelPending = true;
                }
            }
        }
        if (m_levelDirty) {
            m_levelDirty = false;
            m_pendingLevel = m_wantLevel;
            m_levelPending = true;
        }
        const std::shared_ptr<const ScoreCue>& ref = m_cue ? m_cue : m_wantCue;
        for (const auto& [name, when] : m_wantStingers) {
            ClipPtr clip = ref ? ref->stinger(name) : nullptr;
            if (!clip && m_bankNow)
                clip = m_bankNow->stinger(name);
            if (!clip)
                continue;
            double at = 0.0;
            if (m_cue && m_playing.load() && when != Quantize::Now) {
                const double fpb = m_cue->framesPerBeat(sampleRate);
                const double unit = when == Quantize::Bar ? fpb * m_cue->beatsPerBar : fpb;
                at = unit - std::fmod(m_frame, unit);
                if (at >= unit - 0.5)
                    at = 0.0;
            }
            m_stingers.push_back({clip, at, 0.0});
        }
        m_wantStingers.clear();
        m_mutex.unlock();
    }

    // Ducking: under speech on the dialogue or radio bus, and under a stinger.
    const float block = float(frames) / sampleRate;
    float speech = 0.0f;
    if (m_device)
        speech = std::max(m_device->busLevel(Bus::Dialogue), m_device->busLevel(Bus::Radio));
    const float duckTo = speech > 0.004f ? 0.42f : 1.0f;
    m_duck += (duckTo - m_duck) * (1.0f - std::exp(-block / (duckTo < m_duck ? 0.08f : 0.8f)));
    const float dimTo = std::clamp(dim.load(), 0.0f, 1.0f);
    m_dim += (dimTo - m_dim) * (1.0f - std::exp(-block / 0.3f));
    // Dimmed (paused): darker as well as quieter, as if from another room.
    const float cutoff = 1200.0f + (20000.0f - 1200.0f) * m_dim;
    const float lpA = 1.0f - std::exp(-2.0f * 3.14159265f * cutoff / sampleRate);

    const bool stingerOn = std::any_of(m_stingers.begin(), m_stingers.end(), [](const Stinger& s) { return s.at <= 0.0; });
    const float stingerTo = stingerOn ? 0.55f : 1.0f;
    const float stingerA = 1.0f - std::exp(-1.0f / ((stingerOn ? 0.02f : 1.0f) * sampleRate));

    const ScoreCue* cue = m_playing.load() || m_cue ? m_cue.get() : nullptr;
    auto setTargets = [&](int level, double fpb) {
        // A stem coming in: over one beat. Going out or down: over two bars.
        for (size_t i = 0; i < cue->stems.size(); ++i) {
            m_target[i] = level < 0 ? 0.0f : cue->stems[i].level[size_t(level)];
            const double glide = m_target[i] > m_gain[i] ? fpb : fpb * cue->beatsPerBar * 2.0;
            m_rate[i] = float(1.0 / std::max(glide, 1.0));
        }
    };
    auto boundary = [&](bool barLine, double fpb) {
        if (m_nextCue && (barLine || m_nextWhen != Quantize::Bar)) {
            // Hand over: this cue fades out over a bar (half a bar on a beat
            // cut) on its own playhead; the next comes in from its top.
            m_out.cue = m_cue;
            m_out.frame = m_frame;
            m_out.gain = m_gain;
            m_out.fade = 1.0f;
            m_out.step = float(1.0 / std::max(1.0, fpb * cue->beatsPerBar * (barLine ? 1.0 : 0.5)));
            m_cue = std::move(m_nextCue);
            cue = m_cue.get();
            m_frame = 0.0;
            m_gain.fill(0.0f);
            if (m_nextLevel >= -1) {
                m_level = m_nextLevel;
                m_levelPending = false;
            }
            m_stopping = m_level < 0;
            const double newFpb = cue->framesPerBeat(sampleRate);
            setTargets(m_level, newFpb);
            m_cueChanges.fetch_add(1);
            if (ClipPtr in = cue->stinger("in"))
                m_stingers.push_back({in, 0.0, 0.0});
            return;
        }
        if (!m_levelPending)
            return;
        const bool rising = m_pendingLevel > m_level || (m_stopping && m_pendingLevel >= 0);
        if (!rising && !barLine)
            return; // coming down waits for the bar line
        m_levelPending = false;
        m_level = m_pendingLevel;
        m_stopping = m_level < 0;
        setTargets(m_level, fpb);
    };

    for (int i = 0; i < frames; ++i) {
        float l = 0.0f, r = 0.0f;
        if (cue) {
            const double fpb = cue->framesPerBeat(sampleRate);
            const double loop = cue->loopFrames(sampleRate);
            // On a beat (the playhead's whole frame crossed one): changes land here.
            const double beatPos = m_frame / fpb;
            const double frac = beatPos - std::floor(beatPos);
            if (frac * fpb < 1.0) {
                const int beatInBar = int(std::floor(beatPos + 1e-9)) % cue->beatsPerBar;
                boundary(beatInBar == 0, fpb);
            }
            const size_t at = size_t(m_frame);
            for (size_t s = 0; s < cue->stems.size(); ++s) {
                float& g = m_gain[s];
                const float t = m_target[s];
                g = g < t ? std::min(t, g + m_rate[s]) : std::max(t, g - m_rate[s]);
                if (g <= 1e-5f)
                    continue;
                const Clip& c = *cue->stems[s].clip;
                l += stereoAt(c, at, 0) * g;
                r += stereoAt(c, at, 1) * g;
            }
            m_stingerDuck += (stingerTo - m_stingerDuck) * stingerA;
            l *= m_stingerDuck;
            r *= m_stingerDuck;
            m_frame += 1.0;
            m_totalBeats += 1.0 / fpb;
            if (m_frame >= loop)
                m_frame -= loop;
        }
        if (m_out.cue && m_out.fade > 0.0f) {
            const ScoreCue& oc = *m_out.cue;
            const size_t at = size_t(m_out.frame);
            // An equal-power fade so the hand-over doesn't dip.
            const float f = std::sin(m_out.fade * 1.5707963f);
            float ol = 0.0f, orr = 0.0f;
            for (size_t s = 0; s < oc.stems.size(); ++s) {
                const float g = m_out.gain[s] * f;
                if (g <= 1e-5f)
                    continue;
                ol += stereoAt(*oc.stems[s].clip, at, 0) * g;
                orr += stereoAt(*oc.stems[s].clip, at, 1) * g;
            }
            l += ol * m_stingerDuck;
            r += orr * m_stingerDuck;
            m_out.frame += 1.0;
            if (m_out.frame >= oc.loopFrames(sampleRate))
                m_out.frame -= oc.loopFrames(sampleRate);
            m_out.fade -= m_out.step;
            if (m_out.fade <= 0.0f)
                m_out.cue.reset();
        }
        for (Stinger& s : m_stingers) {
            if (s.at > 0.0) {
                s.at -= 1.0;
                continue;
            }
            const size_t p = size_t(s.pos);
            if (p == 0)
                m_stingersStarted.fetch_add(1);
            if (p < s.clip->frames()) {
                l += stereoAt(*s.clip, p, 0) * 0.9f;
                r += stereoAt(*s.clip, p, 1) * 0.9f;
            }
            s.pos += 1.0;
        }
        l *= m_duck * m_dim;
        r *= m_duck * m_dim;
        m_lpL += (l - m_lpL) * lpA;
        m_lpR += (r - m_lpR) * lpA;
        out[i * 2] += m_lpL;
        out[i * 2 + 1] += m_lpR;
    }
    m_stingers.erase(std::remove_if(m_stingers.begin(), m_stingers.end(),
                                    [](const Stinger& s) { return s.at <= 0.0 && size_t(s.pos) >= s.clip->frames(); }),
                     m_stingers.end());

    // Out: once every stem has faded, the score stops (the next play() starts from the top).
    bool silent = true;
    if (cue)
        for (size_t s = 0; s < cue->stems.size(); ++s)
            silent = silent && m_gain[s] <= 1e-4f && m_target[s] <= 0.0f;
    const bool running = cue && !(m_stopping && silent && !m_levelPending);
    if (!running && cue) {
        m_cue.reset();
        m_nextCue.reset();
        m_frame = 0.0;
    }
    m_playing.store(running);
    m_shownLevel.store(m_level);
    m_beatNow.store(m_totalBeats);
    if (cue)
        for (size_t s = 0; s < m_stemShown.size(); ++s)
            m_stemShown[s].store(s < m_gain.size() ? m_gain[s] : 0.0f);
    m_duckShown.store(m_duck * m_stingerDuck);
    m_outShown.store(m_out.cue ? std::max(0.0f, m_out.fade) : 0.0f);
    if (m_nameMutex.try_lock()) { // (never wait on the game thread)
        const std::string& now = running && m_cue ? m_cue->name : std::string();
        if (m_cueName != now)
            m_cueName = now;
        m_nameMutex.unlock();
    }
}

} // namespace redline::audio
