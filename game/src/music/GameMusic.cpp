#include "music/GameMusic.h"

#include "Simulation.h"
#include "fight/FightSystem.h"
#include "services/Services.h"
#include "stealth/Stealth.h"
#include "weather/WeatherSystem.h"

#include <redline/Audio.h>
#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox {

using redline::audio::ScoreVoice;

namespace {
const char* const kCueNames[] = {"heat", "wheelman", "knuckles", "low_profile", "lake_effect", "sodium_lights", "squall"};
bool actionCue(const std::string& n) { return n == "wheelman" || n == "knuckles"; }
} // namespace

ScoreCues::ScoreCues(redline::audio::SoundBank& bank)
{
    for (const char* name : kCueNames)
        if (auto c = redline::audio::ScoreCue::load(bank, name))
            m_cues.push_back(std::move(c));
    m_stings = redline::audio::ScoreCue::load(bank, "stings");
}

std::shared_ptr<const redline::audio::ScoreCue> ScoreCues::find(const std::string& name) const
{
    for (const auto& c : m_cues)
        if (c->name == name)
            return c;
    return nullptr;
}

void ScoreCues::apply(const music::MusicDirector& director, const std::vector<std::string>& stingers, ScoreVoice& voice,
                      bool enabled)
{
    std::string name = director.cue();
    music::Intensity level = enabled ? director.intensity() : music::Intensity::Out;
    std::shared_ptr<const redline::audio::ScoreCue> cue = find(name);
    if (!cue && actionCue(name))
        cue = find("heat"); // (until its own cue is there)
    if (!cue && level != music::Intensity::Out)
        level = music::Intensity::Out; // nothing to play for that: the city carries it
    const std::string resolved = cue ? cue->name : std::string();
    if (level != music::Intensity::Out && cue && (resolved != m_sentCue || !voice.playing())) {
        voice.play(cue, int(level), director.urgent() ? ScoreVoice::Quantize::Beat : ScoreVoice::Quantize::Bar);
        m_sentCue = resolved;
        m_sent = level;
    } else if (level != m_sent) {
        voice.setIntensity(int(level));
        m_sent = level;
    }
    if (!enabled)
        return;
    for (const std::string& s : stingers) {
        // A star or a wasted lands on the next beat of a playing score (or at once without one).
        voice.stinger(s, s == "wasted" ? ScoreVoice::Quantize::Now : ScoreVoice::Quantize::Beat);
    }
}

GameMusic::GameMusic(redline::audio::AudioDevice& device) : m_device(device), m_cues(redline::audio::SoundBank::shared())
{
    m_voice = std::make_shared<ScoreVoice>(&device);
    m_voice->setStingerBank(m_cues.stings());
    m_device.add(m_voice);
}

GameMusic::~GameMusic()
{
    m_device.remove(m_voice.get());
}

void GameMusic::update(const Simulation& sim, bool paused, float dt)
{
    m_voice->dim = paused ? 0.3f : 1.0f;
    if (!loaded())
        return;
    music::MusicInput in;
    const WantedLevel& wanted = sim.services().wanted();
    in.stars = wanted.stars();
    in.seen = wanted.hot(sim.time());
    in.sinceShot = sim.sincePlayerShot();
    in.sinceCombat = std::min(sim.sincePlayerShot(), sim.sinceHurt());
    in.fighting = sim.fight().playerFighting();
    in.wasted = sim.wasted();
    in.busted = sim.busted();
    in.inCar = sim.playerCar() != nullptr;
    in.radioOn = radioOn;
    in.sneaking = sim.player().crouched() || sim.stealth().hidden();
    in.detection = sim.stealth().highestMeter();
    in.daylight = sim.daylight();
    {
        const auto here = sim.weather().at(sim.player().feet());
        in.storm = std::clamp(std::max({here.severity, here.rainRate / 12.0f, here.snowRate / 6.0f,
                                        here.lightningRate > 0.5f ? 0.7f : 0.0f}),
                              0.0f, 1.0f);
    }
    in.storyCue = storyCue;
    in.storyLevel = storyLevel;
    m_director.exploreMusic = exploreMusic;
    std::vector<std::string> stingers = m_director.update(in, paused ? 0.0f : dt);
    for (std::string& s : m_storyStingers)
        stingers.push_back(std::move(s));
    m_storyStingers.clear();
    m_cues.apply(m_director, stingers, *m_voice, enabled);
}

bool renderMusicDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    ScoreCues cues(redline::audio::SoundBank::shared());
    if (!cues.find("heat"))
        return false;
    auto voice = std::make_shared<ScoreVoice>(&mixer);
    voice->setStingerBank(cues.stings());
    mixer.add(voice);
    music::MusicDirector director;
    director.exploreMusic = true; // (the demo shows the exploring pieces too; off in play by default)
    director.firstQuiet = 1.0f; // (a demo can't wait 45 s for the first piece)
    std::vector<float> all, block(size_t(512 * 2));
    music::MusicInput in;
    // A stand-in for the dispatcher talking (a real recording on the radio bus), to hear the ducking.
    redline::audio::ClipPtr talk = redline::audio::SoundBank::shared().get("radio/static");
    std::string said;
    std::vector<std::string> story;
    auto step = [&](float seconds) {
        const float dt = 512.0f / float(sr);
        for (int b = 0; b < int(seconds * float(sr) / 512.0f); ++b) {
            in.sinceCombat += dt;
            in.sinceShot += dt;
            std::vector<std::string> st = director.update(in, dt);
            st.insert(st.end(), story.begin(), story.end()); // a mission's stingers, like GameMusic::storyStinger
            story.clear();
            cues.apply(director, st, *voice, true);
            const std::string now = std::string(music::moodName(director.mood())) + " / " + director.cue() + " " +
                                    std::to_string(int(director.intensity()));
            if (now != said) { // the demo's running log: when the director changes its mind
                std::printf("[music] %6.1f s  %s\n", double(all.size()) / 2.0 / double(sr), now.c_str());
                said = now;
            }
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    step(24.0f);                      // exploring by day: a piece comes in
    story.push_back("mission_start"); // a mission starts
    step(6.0f);
    in.sneaking = true;               // crouch toward a back door
    step(6.0f);
    in.detection = 0.4f;              // someone grows suspicious
    step(8.0f);
    in.detection = 1.0f;              // seen!
    step(2.0f);
    in.detection = 0.0f;
    in.sneaking = false;
    in.fighting = true;               // a fist fight
    in.sinceCombat = 0.0f;
    step(14.0f);
    in.fighting = false;
    in.stars = 1;                     // a witness called it in: tension
    step(6.0f);
    in.inCar = true;                  // into a car, a cop spots you
    in.seen = true;
    in.stars = 2;
    step(18.0f);
    if (talk) {                       // the dispatcher (here: radio static on the radio bus) ducks the score
        redline::audio::OneShotVoice::Params p;
        p.gain = 0.5f;
        p.bus = redline::audio::Bus::Radio;
        mixer.add(std::make_shared<redline::audio::OneShotVoice>(talk, p));
    }
    step(6.0f);
    in.stars = 4;                     // heat
    step(16.0f);
    in.inCar = false;                 // bail out on foot
    step(12.0f);
    in.seen = false;                  // you lose them: searching
    step(16.0f);
    in.stars = 0;                     // evaded
    step(12.0f);
    in.sinceCombat = 0.0f;            // a gunfight
    in.sinceShot = 0.0f;
    step(12.0f);
    director.gapMin = director.gapMax = 2.0f; // (and can't wait minutes for the next piece)
    in.wasted = true;                 // wasted
    step(8.0f);
    in = music::MusicInput{};         // later: night, then a storm rolls in
    in.daylight = 0.0f;
    step(36.0f);
    in.storm = 0.9f;
    step(22.0f);
    story.push_back("mission_passed"); // and a job done
    step(8.0f);
    return redline::audio::writeWav(path, all, sr);
}

} // namespace sandbox
