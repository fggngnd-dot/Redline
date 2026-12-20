// Headless checks of the adaptive score (audio A4 + A5):
//
//   * the director: free roam is silent; a star brings tension, the police on
//     you a chase, four stars heat, a gunfight action; it comes down only
//     after 8 s lower and one step at a time; stingers for a star gained,
//     the police shaken off (not when caught or killed) and wasted;
//   * the cue: "heat" loads (tempo, bars, every stem and stinger a real
//     recording, stems exactly a loop long, levels rising with intensity);
//   * the player: stems stay in lock-step; a level change lands on the beat
//     going up and the bar line coming down; "out" fades and stops; a
//     stinger lands on the next beat; dialogue and the radio duck the score;
//     the pause menu sinks it.
//
// Run RedlineMusicChecks; non-zero exit if any check failed.

#include "music/GameMusic.h"
#include "music/MusicDirector.h"

#include <redline/Audio.h>
#include <redline/Music.h>
#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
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

using sandbox::music::Intensity;
using sandbox::music::MusicDirector;
using sandbox::music::MusicInput;

// Runs the director for `seconds` with the same input; returns every stinger.
std::vector<std::string> run(MusicDirector& d, const MusicInput& in, float seconds)
{
    std::vector<std::string> all;
    for (float t = 0.0f; t < seconds; t += 0.1f)
        for (const std::string& s : d.update(in, 0.1f))
            all.push_back(s);
    return all;
}

float rms(const std::vector<float>& x, size_t from, size_t to)
{
    double e = 0.0;
    to = std::min(to, x.size());
    for (size_t i = from; i < to; ++i)
        e += double(x[i]) * x[i];
    return to > from ? float(std::sqrt(e / double(to - from))) : 0.0f;
}

} // namespace

int main()
{
    // ---- The director ----
    {
        MusicDirector d;
        MusicInput in;
        run(d, in, 3.0f);
        check(d.intensity() == Intensity::Out, "free roam: no score (the city only)");
        in.stars = 1;
        auto st = run(d, in, 1.0f);
        check(d.intensity() == Intensity::Tension, "a star, nobody on you: tension", int(d.intensity()));
        check(st.size() == 1 && st[0] == "star_up", "a star gained: the star stinger", double(st.size()));
        in.seen = true;
        in.stars = 2;
        st = run(d, in, 1.0f);
        check(d.intensity() == Intensity::Chase, "two stars with the police on you: chase", int(d.intensity()));
        in.stars = 4;
        run(d, in, 1.0f);
        check(d.intensity() == Intensity::Heat, "four stars: heat", int(d.intensity()));
        in.seen = false; // lost sight for a moment
        run(d, in, 5.0f);
        check(d.intensity() == Intensity::Heat, "a moment out of sight doesn't drop the music", int(d.intensity()));
        run(d, in, 4.0f);
        check(d.intensity() == Intensity::Chase, "8 s out of sight: down one step (heat -> chase)", int(d.intensity()));
        run(d, in, 8.5f);
        check(d.intensity() == Intensity::Action, "then one more step after another 8 s", int(d.intensity()));
        run(d, in, 8.5f);
        check(d.intensity() == Intensity::Tension, "still searching: tension", int(d.intensity()));
        in.stars = 0;
        st = run(d, in, 0.5f);
        check(st.size() == 1 && st[0] == "evaded", "shook them off: the evaded stinger", double(st.size()));
        run(d, in, 9.0f);
        check(d.intensity() == Intensity::Out, "and the score goes out", int(d.intensity()));
        in.sinceCombat = 0.0f;
        run(d, in, 0.2f);
        check(d.intensity() == Intensity::Action, "a gunfight: action", int(d.intensity()));
        in.sinceCombat = 30.0f;
        run(d, in, 7.0f);
        check(d.intensity() == Intensity::Action, "action holds a while after the last shot", int(d.intensity()));
        in.wasted = true;
        st = run(d, in, 0.2f);
        check(d.intensity() == Intensity::Out && st.size() == 1 && st[0] == "wasted", "wasted: the stinger, and out at once",
              double(st.size()));

        MusicDirector caught;
        MusicInput c;
        c.stars = 2;
        c.seen = true;
        run(caught, c, 2.0f);
        c.busted = true;
        run(caught, c, 0.5f);
        c.stars = 0;
        st = run(caught, c, 1.0f);
        check(std::find(st.begin(), st.end(), "evaded") == st.end() && caught.intensity() == Intensity::Out,
              "busted: no 'evaded' stinger, the score stops", double(st.size()));
    }

    // ---- The cue ----
    redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
    auto cue = redline::audio::ScoreCue::load(bank, "heat");
    check(cue != nullptr, "the 'heat' cue loads (assets/sounds/score/heat)");
    if (!cue) {
        std::printf("%d check(s) failed\n", g_failed);
        return 1;
    }
    // The other pieces (A8, A9): each loads, every stem is exactly one loop long, and
    // calm (on foot) and moving (driving, or squaring up for a fight) have something playing.
    for (const char* name : {"lake_effect", "sodium_lights", "squall", "low_profile", "knuckles", "wheelman"}) {
        auto other = redline::audio::ScoreCue::load(bank, name);
        bool ok = other != nullptr && other->stems.size() >= 6 && other->bars >= 8;
        float calm = 0.0f, moving = 0.0f;
        if (ok) {
            const double frames = other->loopFrames(48000.0f);
            for (const auto& s : other->stems) {
                ok = ok && std::abs(double(s.clip->frames()) - frames) <= 1.0 && s.clip->channels == 2;
                calm += s.level[0];
                moving += s.level[1];
            }
        }
        // (a fight cue has no calm: it starts at tension)
        check(ok && std::max(calm, moving) > 2.0f && moving > calm * 0.9f, (std::string("the '") + name + "' cue loads, in step, calm and moving").c_str(),
              double(calm));
    }
    // The story stingers (A10): a bank of one-shots with no stems.
    auto stings = redline::audio::ScoreCue::load(bank, "stings");
    check(stings && stings->stems.empty() && stings->stinger("mission_start") && stings->stinger("mission_passed") &&
              stings->stinger("mission_failed") && stings->stinger("reveal"),
          "the story stingers load (assets/sounds/score/stings)");
    check(cue->bpm > 60.0f && cue->bpm < 200.0f && cue->beatsPerBar == 4 && cue->bars >= 8, "tempo and bars", cue->bpm);
    check(cue->stems.size() >= 8, "it has its stems", double(cue->stems.size()));
    const double loop = cue->loopFrames(48000.0f);
    bool exact = true, stereo = true, rising = true;
    for (const auto& s : cue->stems) {
        exact = exact && std::abs(double(s.clip->frames()) - loop) <= 1.0;
        stereo = stereo && s.clip->channels == 2;
        for (int l = 1; l < redline::audio::kIntensityLevels; ++l)
            rising = rising && (s.level[size_t(l)] >= s.level[size_t(l - 1)] || s.name == "piano" || s.name == "tremolo" ||
                                s.name == "drone");
    }
    check(exact, "every stem is exactly one loop long (they stay in time)", loop);
    check(stereo, "the stems are stereo recordings");
    check(rising, "stems only build up with intensity (bar the quiet ones that make way)");
    float calm = 0.0f, heat = 0.0f;
    for (const auto& s : cue->stems) {
        calm += s.level[0];
        heat += s.level[4];
    }
    check(calm == 0.0f && heat > 5.0f, "calm is silent, heat is everything", heat);
    for (const char* st : {"star_up", "evaded", "wasted"})
        check(cue->stinger(st) != nullptr, std::string("stinger ") + st);

    // ---- The player ----
    {
        redline::audio::AudioDevice mixer(false);
        auto voice = std::make_shared<redline::audio::ScoreVoice>(&mixer);
        mixer.add(voice);
        std::vector<float> out;
        std::vector<float> block(1024);
        auto play = [&](double seconds) {
            for (int b = 0; b < int(seconds * 48000.0 / 512.0); ++b) {
                std::fill(block.begin(), block.end(), 0.0f);
                mixer.mix(block.data(), 512);
                out.insert(out.end(), block.begin(), block.end());
            }
        };
        const double beatS = 60.0 / double(cue->bpm), barS = beatS * cue->beatsPerBar;
        voice->play(cue);
        voice->setIntensity(1);
        play(barS * 2.0);
        check(voice->playing() && voice->intensity() == 1, "the score plays at tension", voice->intensity());
        const size_t tensionEnd = out.size();
        const float tension = rms(out, tensionEnd - size_t(barS * 48000.0) * 2, tensionEnd);
        check(tension > 0.005f, "tension is heard", tension);
        // Up to heat: lands within a beat.
        const double beat0 = voice->beat();
        voice->setIntensity(4);
        play(beatS * 1.2);
        check(voice->intensity() == 4, "going up lands on the next beat", voice->beat() - beat0);
        play(barS * 2.0);
        const float heatRms = rms(out, out.size() - size_t(barS * 48000.0) * 2, out.size());
        check(heatRms > tension * 1.8f, "heat is much bigger than tension", heatRms / std::max(tension, 1e-6f));
        // Down to tension: waits for the bar line.
        const double beforeDown = voice->beat();
        const double toBar = cue->beatsPerBar - std::fmod(beforeDown, double(cue->beatsPerBar));
        voice->setIntensity(1);
        if (toBar > 1.2) {
            play(beatS * 0.8);
            check(voice->intensity() == 4, "coming down waits for the bar line", voice->beat());
        }
        play(barS * 1.1);
        check(voice->intensity() == 1, "and then comes down", voice->intensity());
        // A stinger lands on the next beat.
        const int before = voice->stingersStarted();
        voice->stinger("star_up");
        play(beatS * 1.1);
        check(voice->stingersStarted() == before + 1, "a stinger lands on the next beat", voice->stingersStarted());
        play(barS * 2.0);
        // Ducking under the radio.
        redline::audio::ClipPtr talk = bank.get("radio/static");
        check(talk != nullptr, "a recording to talk over the score");
        if (talk) {
            redline::audio::OneShotVoice::Params p;
            p.gain = 0.5f;
            p.bus = redline::audio::Bus::Radio;
            mixer.add(std::make_shared<redline::audio::OneShotVoice>(talk, p));
            play(0.6);
            check(voice->duck() < 0.6f, "the radio ducks the score", voice->duck());
            play(talk->seconds() + 3.0);
            check(voice->duck() > 0.9f, "and lets it back up after", voice->duck());
        }
        // The pause menu sinks it.
        const float undimmed = rms(out, out.size() - 48000 * 2 * 2, out.size());
        voice->dim = 0.3f;
        play(1.0);
        const size_t dimFrom = out.size();
        play(2.0);
        const float dimmed = rms(out, dimFrom, out.size());
        check(dimmed < undimmed * 0.6f, "paused: the score sinks back", dimmed / std::max(undimmed, 1e-6f));
        voice->dim = 1.0f;
        // Out: fades over two bars and stops.
        voice->setIntensity(-1);
        play(barS * 3.5);
        check(!voice->playing(), "out: the score fades and stops", voice->beat());
        const float after = rms(out, out.size() - 48000 * 2 / 2, out.size());
        check(after < 1e-4f, "silence after", after);
        // And starts again from the top.
        voice->play(cue);
        voice->setIntensity(2);
        play(0.5);
        check(voice->playing() && voice->beat() < 1.2, "a new chase starts the cue from the top", voice->beat());
    }

    // ---- Many cues: the director picks by mood (audio A7) ----
    {
        using sandbox::music::Mood;
        // By default free roam has no music at all (vvslov's playtest 12-20).
        MusicDirector plain;
        MusicInput roam;
        run(plain, roam, 600.0f);
        check(plain.cue().empty() && plain.intensity() == Intensity::Out, "free roam by default: no music, ten minutes on");
        MusicDirector d;
        d.exploreMusic = true; // the "Music while exploring" setting
        MusicInput in;
        run(d, in, 10.0f);
        check(d.cue().empty() && d.intensity() == Intensity::Out, "exploring: quiet at first (the city only)");
        run(d, in, 40.0f);
        check(d.cue() == "lake_effect" && d.intensity() == Intensity::Calm, "after a while out exploring by day, a piece comes in",
              d.quiet());
        run(d, in, 200.0f);
        check(d.intensity() == Intensity::Out && d.pieceLeft() <= 0.0f, "and bows out after a couple of minutes", d.pieceLeft());
        MusicDirector night;
        night.exploreMusic = true;
        MusicInput dark;
        dark.daylight = 0.0f;
        run(night, dark, 50.0f);
        check(night.cue() == "sodium_lights", "at night: the night piece");
        MusicDirector storm;
        storm.exploreMusic = true;
        MusicInput wet;
        wet.storm = 0.9f;
        run(storm, wet, 50.0f);
        check(storm.cue() == "squall", "in a storm: the storm piece");
        MusicDirector radio;
        radio.exploreMusic = true;
        MusicInput drive;
        drive.inCar = true;
        drive.radioOn = true;
        run(radio, drive, 400.0f);
        check(radio.intensity() == Intensity::Out, "driving with the radio on: no exploring score over it");

        MusicDirector chase;
        MusicInput c;
        c.stars = 2;
        c.seen = true;
        c.inCar = true;
        run(chase, c, 1.0f);
        check(chase.cue() == "wheelman" && chase.intensity() == Intensity::Chase, "a car chase: the car chase cue", int(chase.intensity()));
        check(chase.mood() == Mood::CarChase, "(mood: car chase)");
        c.inCar = false; // bail out on foot
        run(chase, c, 2.0f);
        check(chase.cue() == "wheelman", "out of the car a moment: the cue holds");
        run(chase, c, 5.0f);
        check(chase.cue() == "heat", "on foot for good: the foot chase cue");
        MusicDirector radioChase;
        c.inCar = true;
        c.radioOn = true;
        run(radioChase, c, 1.0f);
        check(radioChase.intensity() == Intensity::Out, "two stars with the radio on: the radio carries the chase");
        c.stars = 3;
        run(radioChase, c, 1.0f);
        check(radioChase.cue() == "wheelman" && radioChase.intensity() >= Intensity::Chase, "three stars: the score takes over");

        MusicDirector fight;
        MusicInput f;
        f.fighting = true;
        f.sinceCombat = 0.0f;
        fight.update(f, 0.1f);
        check(fight.cue() == "knuckles" && fight.urgent(), "a fist fight breaks out: the fight cue, cut in on the beat");
        check(fight.intensity() == Intensity::Chase, "trading blows: up a step", int(fight.intensity()));
        f.fighting = false;
        f.sinceShot = 0.0f;
        fight.update(f, 0.1f);
        check(fight.cue() == "heat" && fight.mood() == Mood::Gunfight, "a shot: it's a gunfight");

        MusicDirector sneak;
        MusicInput k;
        k.sneaking = true;
        run(sneak, k, 2.0f);
        check(sneak.cue().empty(), "crouching a moment: nothing yet");
        run(sneak, k, 2.0f);
        check(sneak.cue() == "low_profile" && sneak.intensity() == Intensity::Calm, "sneaking: the stealth cue, low");
        k.detection = 0.4f;
        run(sneak, k, 0.5f);
        check(sneak.intensity() == Intensity::Tension, "someone grows suspicious: tension", int(sneak.intensity()));
        k.detection = 0.8f;
        run(sneak, k, 0.5f);
        check(sneak.intensity() == Intensity::Action, "nearly seen: action", int(sneak.intensity()));
        k.detection = 1.0f;
        auto seen = run(sneak, k, 0.5f);
        auto again = run(sneak, k, 1.0f);
        check(std::count(seen.begin(), seen.end(), "spotted") == 1 && std::count(again.begin(), again.end(), "spotted") == 0,
              "a meter fills: one 'spotted' stinger", double(seen.size()));
        k = MusicInput{};
        run(sneak, k, 3.0f);
        check(sneak.cue() == "low_profile", "standing up: it lingers a moment");
        run(sneak, k, 5.0f);
        check(sneak.intensity() == Intensity::Out, "then goes");

        MusicDirector story;
        MusicInput st;
        st.storyCue = "heat";
        st.storyLevel = 3;
        story.update(st, 0.1f);
        check(story.cue() == "heat" && story.intensity() == Intensity::Chase && story.mood() == Mood::Story,
              "a mission asks for a cue: it gets it");
    }

    // ---- Hand-over between cues (audio A7) ----
    {
        auto other = std::make_shared<redline::audio::ScoreCue>(*cue);
        other->name = "other";
        other->bpm = 96.0f;
        redline::audio::AudioDevice mixer(false);
        auto voice = std::make_shared<redline::audio::ScoreVoice>(&mixer);
        mixer.add(voice);
        std::vector<float> out, block(1024);
        auto play = [&](double seconds) {
            for (int b = 0; b < int(seconds * 48000.0 / 512.0); ++b) {
                std::fill(block.begin(), block.end(), 0.0f);
                mixer.mix(block.data(), 512);
                out.insert(out.end(), block.begin(), block.end());
            }
        };
        const double barS = 60.0 / double(cue->bpm) * cue->beatsPerBar;
        voice->play(cue, 3);
        play(barS * 1.3);
        check(voice->cueName() == "heat" && voice->intensity() == 3, "plays the first cue at its level", voice->intensity());
        const int changes = voice->cueChanges();
        voice->play(other, 2);
        play(0.1);
        check(voice->cueName() == "heat", "a new cue waits for the bar line");
        play(barS * 1.0);
        check(voice->cueName() == "other" && voice->intensity() == 2 && voice->cueChanges() == changes + 1,
              "and takes over on it, at its own level", voice->intensity());
        check(voice->outgoing() > 0.0f, "while the last one is still fading out", voice->outgoing());
        // The level never drops out between them: no gap in the sound.
        float quietest = 1e9f;
        for (size_t i = out.size() - size_t(barS * 48000.0) * 2; i + 4800 < out.size(); i += 4800)
            quietest = std::min(quietest, rms(out, i, i + 4800));
        check(quietest > 0.004f, "no hole in the hand-over (quietest 50 ms)", quietest);
        play(barS * 1.5);
        check(voice->outgoing() <= 0.0f, "the old cue is gone a bar later");
        // A sudden turn cuts in on the beat.
        voice->play(cue, 4, redline::audio::ScoreVoice::Quantize::Beat);
        play(60.0 / 96.0 * 1.1);
        check(voice->cueName() == "heat" && voice->intensity() == 4, "a sudden turn cuts in on the next beat");
        // The shared stingers (a mission's) come from the bank.
        auto bank2 = std::make_shared<redline::audio::ScoreCue>();
        bank2->name = "stings";
        bank2->stingers.emplace_back("mission_passed", cue->stinger("evaded"));
        voice->setStingerBank(bank2);
        const int st = voice->stingersStarted();
        voice->stinger("mission_passed");
        play(1.0);
        check(voice->stingersStarted() == st + 1, "a shared stinger plays over any cue", voice->stingersStarted());
    }
    // A story stinger with no score playing (the director between pieces) still sounds.
    if (stings) {
        redline::audio::AudioDevice mixer(false);
        auto voice = std::make_shared<redline::audio::ScoreVoice>(&mixer);
        mixer.add(voice);
        voice->setStingerBank(stings);
        voice->stinger("mission_passed");
        std::vector<float> out, block(1024);
        float loud = 0.0f;
        for (int b = 0; b < int(2.0 * 48000.0 / 512.0); ++b) {
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            for (float v : block)
                loud = std::max(loud, std::abs(v));
        }
        check(voice->stingersStarted() == 1 && loud > 0.05f, "a story stinger plays over silence", loud);
    }

    // ---- The demo renders ----
    {
        const std::string path = "music_check.wav";
        check(sandbox::renderMusicDemo(path), "the score demo renders");
        std::remove(path.c_str());
    }

    if (g_failed) {
        std::printf("%d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("All music checks passed\n");
    return 0;
}
